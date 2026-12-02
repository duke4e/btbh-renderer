/* DIAGNOSTIC Round 9 (BTBH_GPU_DIAG_TAAU with BTBH_GPU_DIAG_UPSCALE=taau_depth, branch diag/phone-upscale-round9; not a
 * release test): the cheaper temporal upscales and the moving pass Be The Bullet Hell v2 measures on its phone, against
 * Round 8's taau_depth, FSR 3 and LINEAR, on hidden windows of 480 x 270 rendered at 240 x 135 (50 %). Both switches are
 * set inside the process before each present (they are read per frame).
 * - Every knob value draws (each configuration below reports FSR 3 as its upscale), and after a prewarm with its post
 *   its frames make nothing (shaders and pipelines; the creation counters and the lazy creation log). The prewarm's scene
 *   has a moving box (transient instances with motions) and a skinned quad bobbing through an animation pose, and the
 *   moving configurations' frames redraw both in the moving pass: its draws, and the texels it wrote (read back).
 * - The lean frame (Be The Bullet Hell v2's (f)) draws its lit batches with production_model_lean_spot.frag under
 *   moving=velocity and moving=mask too (the lazy creation log names it, and no _lean_unshadowed).
 * - The knob's lines: an unknown key or value says error: and Round 8's taau_depth runs; Round 8's own values say so.
 * - The pictures, as Round 8's smoke: a still scene converges within CONVERGED_LEVELS of the native 4-sample frame; a
 *   pan; Round 8's ghost (an orange box at 4.6 output pixels a frame, then stopping: trail and smear outside it); a
 *   body (the same box striped, so the clamp can't hide a wrong history: its inside against the native 4-sample frame
 *   of the same moment, and the trail and smear outside it); the thin red line's red and the rows it covers, still and
 *   in the pan, against the native 4-sample frame's.
 * BTBH_R9_SMOKE_COST_LOG=1 (CTest's btbh_gpu_scene_upscale_r9_smoke_cost_log; the cost log and its pass frames on): the
 * lean frames of moving=velocity, moving=mask and size=render,sharpen=none print tier=lean on every line, and their pass
 * lines time taau_moving, taau_resolve and taau_rcas (or taau_output for sharpen=none), each only where it ran.
 * DIAGNOSTIC Round 9b (same branch): size=render with the moving pass (mask, silhouette, box); output=direct, each
 * against its output=copy twin frame by frame (check_direct: bit for bit, or how far apart); moving=box (no moving pass:
 * its boxes' sources and cover instead of the pass's draws and texels) and moving=silhouette; moving_draws. The ghost
 * and body lines add the background round the box (what moving=box's box covers besides it).
 * BTBH_R9_SMOKE_DUMP=<dir> writes the pictures as PNGs; BTBH_R9_SMOKE_ONLY=<name> runs the pictures of one
 * configuration. It needs a GPU and the production shaders; with no device, or no Round 9 shader, it is skipped (77). */
#undef NDEBUG
#if defined(__linux__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_meshes.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#define SMOKE_SKIP 77
#define OUTPUT_WIDTH 480u
#define OUTPUT_HEIGHT 270u
#define RENDER_WIDTH 240u
#define RENDER_HEIGHT 135u
#define PIXELS (OUTPUT_WIDTH * OUTPUT_HEIGHT)
/* A still scene's converged frame against the native 4-sample one: the mean over RGB at most this many levels (Round
   8's bound). */
#define CONVERGED_LEVELS 8.0
#define TRAIL_LEVELS 24
#define MAX_BATCHES 16u
#define CAMERA_NEAR 0.1f
#define CAMERA_FAR 60.0f
#define CAMERA_FOV 0.8f

#if defined(__APPLE__)
#define SMOKE_SHADER_EXTENSION ".metallib"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_METALLIB
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_SHADER_EXTENSION ".spv"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_SPIRV
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

static const char *const shader_names[11] = {
    "production_model.vert",
    "production_animated_model.vert",
    "production_shadow_fast.vert",
    "production_shadow_fast.frag",
    "production_shadow.vert",
    "production_animated_shadow.vert",
    "production_shadow.frag",
    "production_model.frag",
    "production_model_unshadowed.frag",
    "production_post.vert",
    "production_post.frag",
};
static char shader_paths[11][1024];
static char canvas_paths[3][1024];

/* ------------------------------------------------------------------------------------ the configurations */

typedef enum Post {
    POST_NATIVE = 0,    /* LINEAR at the output size (the reference) */
    POST_LINEAR,        /* LINEAR from 50 % (the phone's baseline) */
    POST_TEMPORAL       /* FSR 3 asked for (with the switches: what runs in its place) */
} Post;

typedef struct Config {
    const char *name;
    Post post;
    /* BTBH_GPU_DIAG_UPSCALE and BTBH_GPU_DIAG_TAAU (NULL: unset). */
    const char *upscale;
    const char *knob;
    /* What the knob runs: a moving pass (1 velocity, 2 mask; Round 9b: 3 box, no pass; 4 silhouette); the composite at
       the render size (LINEAR, and size=render with sharpen=none: the window's present scales it). */
    int moving;
    bool render_composite;
    /* (Round 9b) moving_draws: 0 all, 1 skinned, 2 transient; whether the pictures (still, pan, ghost, body) measure it
       (output=direct twins are checked against their copy twins instead: check_direct). */
    int moving_draws;
    bool pictures;
} Config;

#define CHEAP "history=rgba8,history_taps=1,neighbours=5"
#define CHEAP_FRAGMENT "history=rgba8,history_taps=1,neighbours=5,pass=fragment"
/* (Round 9b: the cheapest render-size resolve, and its moving=mask, without sharpening.) */
#define RENDER_CHEAP "size=render,sharpen=none," CHEAP_FRAGMENT
#define MOVING_BOX 3
#define MOVING_SILHOUETTE 4

static const Config configs[] = {
    {"native", POST_NATIVE, NULL, NULL, 0, false, 0, true},
    {"linear", POST_LINEAR, NULL, NULL, 0, true, 0, true},
    {"fsr3", POST_TEMPORAL, NULL, NULL, 0, false, 0, true},
    {"taau_depth", POST_TEMPORAL, "taau_depth", NULL, 0, false, 0, true},
    {"rgba8", POST_TEMPORAL, "taau_depth", "history=rgba8", 0, false, 0, true},
    {"taps1", POST_TEMPORAL, "taau_depth", "history_taps=1", 0, false, 0, true},
    {"cross", POST_TEMPORAL, "taau_depth", "neighbours=5", 0, false, 0, true},
    {"cheap", POST_TEMPORAL, "taau_depth", CHEAP, 0, false, 0, true},
    {"fragment", POST_TEMPORAL, "taau_depth", "pass=fragment", 0, false, 0, true},
    {"cheap_fragment", POST_TEMPORAL, "taau_depth", CHEAP_FRAGMENT, 0, false, 0, true},
    {"no_sharpen", POST_TEMPORAL, "taau_depth", "sharpen=none", 0, false, 0, true},
    {"render_none", POST_TEMPORAL, "taau_depth", "size=render,sharpen=none", 0, true, 0, true},
    {"render_rcas", POST_TEMPORAL, "taau_depth", "size=render", 0, false, 0, true},
    {"render_cheap_rcas", POST_TEMPORAL, "taau_depth", "size=render," CHEAP, 0, false, 0, true},
    {"velocity", POST_TEMPORAL, "taau_depth", "moving=velocity", 1, false, 0, true},
    {"mask", POST_TEMPORAL, "taau_depth", "moving=mask", 2, false, 0, true},
    {"cheap_velocity", POST_TEMPORAL, "taau_depth", CHEAP ",moving=velocity", 1, false, 0, true},
    {"cheap_mask", POST_TEMPORAL, "taau_depth", CHEAP ",moving=mask", 2, false, 0, true},
    {"cheap_fragment_velocity", POST_TEMPORAL, "taau_depth", CHEAP_FRAGMENT ",moving=velocity", 1, false, 0, true},
    {"cheap_fragment_mask", POST_TEMPORAL, "taau_depth", CHEAP_FRAGMENT ",moving=mask", 2, false, 0, true},
    {"render_velocity", POST_TEMPORAL, "taau_depth", "size=render,sharpen=none,moving=velocity", 1, true, 0, true},
    /* DIAGNOSTIC Round 9b: size=render with the moving pass; output=direct; moving=box and silhouette; moving_draws. */
    {"render_none_mask", POST_TEMPORAL, "taau_depth", "size=render,sharpen=none,moving=mask", 2, true, 0, true},
    {"render_rcas_mask", POST_TEMPORAL, "taau_depth", "size=render,moving=mask", 2, false, 0, true},
    {"render_cheap", POST_TEMPORAL, "taau_depth", RENDER_CHEAP, 0, true, 0, true},
    {"render_cheap_mask", POST_TEMPORAL, "taau_depth", RENDER_CHEAP ",moving=mask", 2, true, 0, true},
    {"render_cheap_box", POST_TEMPORAL, "taau_depth", RENDER_CHEAP ",moving=box", MOVING_BOX, true, 0, true},
    {"render_cheap_silhouette", POST_TEMPORAL, "taau_depth", RENDER_CHEAP ",moving=silhouette", MOVING_SILHOUETTE,
        true, 0, true},
    {"box", POST_TEMPORAL, "taau_depth", "moving=box", MOVING_BOX, false, 0, true},
    {"silhouette", POST_TEMPORAL, "taau_depth", "moving=silhouette", MOVING_SILHOUETTE, false, 0, true},
    {"mask_skinned", POST_TEMPORAL, "taau_depth", "moving=mask,moving_draws=skinned", 2, false, 1, false},
    {"mask_transient", POST_TEMPORAL, "taau_depth", "moving=mask,moving_draws=transient", 2, false, 2, false},
    {"mask_largest", POST_TEMPORAL, "taau_depth", "moving=mask,moving_draws=largest", 2, false, 3, false},
    {"box_skinned", POST_TEMPORAL, "taau_depth", "moving=box,moving_draws=skinned", MOVING_BOX, false, 1, false},
    {"render_fragment_none", POST_TEMPORAL, "taau_depth", "size=render,sharpen=none,pass=fragment", 0, true, 0, false},
    {"no_sharpen_fragment", POST_TEMPORAL, "taau_depth", "sharpen=none,pass=fragment", 0, false, 0, false},
    {"render_cheap_direct", POST_TEMPORAL, "taau_depth", RENDER_CHEAP ",output=direct", 0, true, 0, false},
    {"render_fragment_none_direct", POST_TEMPORAL, "taau_depth", "size=render,sharpen=none,pass=fragment,output=direct",
        0, true, 0, false},
    {"no_sharpen_fragment_direct", POST_TEMPORAL, "taau_depth", "sharpen=none,pass=fragment,output=direct", 0, false, 0,
        false},
    {"render_rcas_direct", POST_TEMPORAL, "taau_depth", "size=render,output=direct", 0, false, 0, false},
    {"render_rcas_mask_direct", POST_TEMPORAL, "taau_depth", "size=render,moving=mask,output=direct", 2, false, 0,
        false},
    {"render_cheap_mask_direct", POST_TEMPORAL, "taau_depth", RENDER_CHEAP ",moving=mask,output=direct", 2, true, 0,
        false},
    {"render_cheap_box_direct", POST_TEMPORAL, "taau_depth", RENDER_CHEAP ",moving=box,output=direct", MOVING_BOX, true,
        0, false},
    {"render_cheap_silhouette_direct", POST_TEMPORAL, "taau_depth", RENDER_CHEAP ",moving=silhouette,output=direct",
        MOVING_SILHOUETTE, true, 0, false},
};
#define CONFIG_COUNT (sizeof(configs) / sizeof(configs[0]))
#define NATIVE (&configs[0])

/* (Round 9b) Whether the configuration runs a moving pass (moving=box has none), and whether its knob holds `text`. */
static bool has_pass(const Config *config) {
    return config->moving != 0 && config->moving != MOVING_BOX;
}

static bool knob_has(const Config *config, const char *text) {
    return config->knob != NULL && strstr(config->knob, text) != NULL;
}

static void set_switches(const Config *config) {
    if (config->upscale != NULL) {
        assert(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_UPSCALE", config->upscale, true));
    } else {
        (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_UPSCALE");
    }
    if (config->knob != NULL) {
        assert(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_TAAU", config->knob, true));
    } else {
        (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_TAAU");
    }
}

/* ------------------------------------------------------------------------------------ cameras */

static void multiply(const float a[16], const float b[16], float out[16]) {
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += a[k * 4 + row] * b[column * 4 + k];
            }
            out[column * 4 + row] = sum;
        }
    }
}

static void normalize3(float v[3]) {
    const float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    v[0] /= length;
    v[1] /= length;
    v[2] /= length;
}

static void cross3(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static float dot3(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

typedef struct SmokeCamera {
    float view_projection[16];
    float right[3];
    float up[3];
    float position[3];
} SmokeCamera;

static SmokeCamera look_at(const float eye[3], const float centre[3], float aspect, const float projection[16]) {
    SmokeCamera camera;
    memset(&camera, 0, sizeof(camera));
    float forward[3] = {centre[0] - eye[0], centre[1] - eye[1], centre[2] - eye[2]};
    normalize3(forward);
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    float side[3];
    cross3(forward, world_up, side);
    normalize3(side);
    float up[3];
    cross3(side, forward, up);
    const float view[16] = {
        side[0], up[0], -forward[0], 0.0f,
        side[1], up[1], -forward[1], 0.0f,
        side[2], up[2], -forward[2], 0.0f,
        -dot3(eye, side), -dot3(eye, up), dot3(eye, forward), 1.0f,
    };
    const float h = 1.0f / tanf(0.5f * CAMERA_FOV);
    const float r = CAMERA_FAR / (CAMERA_NEAR - CAMERA_FAR);
    const float perspective[16] = {
        h / aspect, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * CAMERA_NEAR, 0.0f,
    };
    multiply(projection != NULL ? projection : perspective, view, camera.view_projection);
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(camera.position));
    return camera;
}

static SmokeCamera scene_camera(float pan) {
    const float eye[3] = {pan, 3.2f, 7.5f};
    const float centre[3] = {pan, 0.6f, -1.5f};
    return look_at(eye, centre, (float)OUTPUT_WIDTH / (float)OUTPUT_HEIGHT, NULL);
}

/* ------------------------------------------------------------------------------------ meshes */

typedef struct MeshBuilder {
    float *vertices;
    uint32_t *indices;
    uint32_t vertex_count;
    uint32_t index_count;
    uint32_t vertex_capacity;
    uint32_t index_capacity;
} MeshBuilder;

static uint32_t mesh_vertex(MeshBuilder *mesh, const float p[3], const float n[3], const float c[3]) {
    if (mesh->vertex_count == mesh->vertex_capacity) {
        mesh->vertex_capacity = mesh->vertex_capacity == 0u ? 1024u : mesh->vertex_capacity * 2u;
        mesh->vertices = realloc(mesh->vertices, (size_t)mesh->vertex_capacity * 24u * sizeof(float));
        assert(mesh->vertices != NULL);
    }
    float *v = &mesh->vertices[(size_t)mesh->vertex_count * 24u];
    memset(v, 0, 24u * sizeof(float));
    memcpy(v, p, 3u * sizeof(float));
    memcpy(v + 3, n, 3u * sizeof(float));
    v[6] = p[0] * 0.25f;
    v[7] = p[2] * 0.25f + p[1] * 0.25f;
    if (fabsf(n[1]) > 0.5f) {
        v[8] = 1.0f;
    } else {
        v[8] = -n[2];
        v[10] = n[0];
    }
    v[11] = 1.0f;
    memcpy(v + 12, c, 3u * sizeof(float));
    v[15] = 1.0f;
    v[20] = 1.0f;
    return mesh->vertex_count++;
}

static void mesh_index(MeshBuilder *mesh, uint32_t index) {
    if (mesh->index_count == mesh->index_capacity) {
        mesh->index_capacity = mesh->index_capacity == 0u ? 2048u : mesh->index_capacity * 2u;
        mesh->indices = realloc(mesh->indices, (size_t)mesh->index_capacity * sizeof(uint32_t));
        assert(mesh->indices != NULL);
    }
    mesh->indices[mesh->index_count++] = index;
}

static void mesh_quad(MeshBuilder *mesh, const float a[3], const float b[3], const float c[3], const float d[3],
    const float n[3], const float colour[3]) {
    const uint32_t ia = mesh_vertex(mesh, a, n, colour);
    const uint32_t ib = mesh_vertex(mesh, b, n, colour);
    const uint32_t ic = mesh_vertex(mesh, c, n, colour);
    const uint32_t id = mesh_vertex(mesh, d, n, colour);
    mesh_index(mesh, ia);
    mesh_index(mesh, ic);
    mesh_index(mesh, ib);
    mesh_index(mesh, ia);
    mesh_index(mesh, id);
    mesh_index(mesh, ic);
}

static void mesh_box(MeshBuilder *mesh, float x0, float x1, float y0, float y1, float z0, float z1,
    const float colour[3]) {
    const float top[3] = {0.0f, 1.0f, 0.0f};
    const float front[3] = {0.0f, 0.0f, 1.0f};
    const float back[3] = {0.0f, 0.0f, -1.0f};
    const float left[3] = {-1.0f, 0.0f, 0.0f};
    const float right[3] = {1.0f, 0.0f, 0.0f};
    mesh_quad(mesh, (float[3]){x0, y1, z1}, (float[3]){x1, y1, z1}, (float[3]){x1, y1, z0}, (float[3]){x0, y1, z0},
        top, colour);
    mesh_quad(mesh, (float[3]){x0, y0, z1}, (float[3]){x1, y0, z1}, (float[3]){x1, y1, z1}, (float[3]){x0, y1, z1},
        front, colour);
    mesh_quad(mesh, (float[3]){x1, y0, z0}, (float[3]){x0, y0, z0}, (float[3]){x0, y1, z0}, (float[3]){x1, y1, z0},
        back, colour);
    mesh_quad(mesh, (float[3]){x0, y0, z0}, (float[3]){x0, y0, z1}, (float[3]){x0, y1, z1}, (float[3]){x0, y1, z0},
        left, colour);
    mesh_quad(mesh, (float[3]){x1, y0, z1}, (float[3]){x1, y0, z0}, (float[3]){x1, y1, z0}, (float[3]){x1, y1, z1},
        right, colour);
}

/* A unit cube round the origin in 10 vertical stripes across x, orange and dark (a body with an inside of its own, like
   the kaiju's, which no clamp of a box of neighbours can rebuild). */
static void mesh_striped_cube(MeshBuilder *mesh) {
    for (int stripe = 0; stripe < 10; ++stripe) {
        const float x0 = -0.5f + 0.1f * (float)stripe;
        const float colour[3] = {
            (stripe & 1) == 0 ? 1.0f : 0.35f, (stripe & 1) == 0 ? 0.55f : 0.1f, (stripe & 1) == 0 ? 0.1f : 0.02f
        };
        mesh_box(mesh, x0, x0 + 0.1f, -0.5f, 0.5f, -0.5f, 0.5f, colour);
    }
}

static BTBHGPUCustomMesh *mesh_create(BTBHGPUWindow *window, MeshBuilder *mesh) {
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *created = smoke_custom_mesh_create(window, mesh->vertices,
        mesh->vertex_count * 24u * (uint32_t)sizeof(float), mesh->vertex_count, mesh->indices, mesh->index_count,
        &report);
    if (created == NULL) {
        fprintf(stderr, "mesh: %s\n", report.message);
    }
    assert(created != NULL);
    free(mesh->vertices);
    free(mesh->indices);
    memset(mesh, 0, sizeof(*mesh));
    return created;
}

/* ------------------------------------------------------------------------------------ windows */

typedef enum SceneMesh {
    MESH_FLOOR = 0,     /* the checker, 0.3-unit cells */
    MESH_WALL,          /* the stripes, a sine 0.6 units long */
    MESH_LINE,          /* red, 0.02 units wide */
    MESH_BOXES,         /* a blue and a green one */
    MESH_CUBE,          /* a unit cube round the origin (the moving box; the lean frame's caster) */
    MESH_SLAB,          /* the lean frame's ground */
    MESH_STRIPED,       /* the striped unit cube (the body) */
    MESH_COUNT
} SceneMesh;

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUTexture *frame;
    /* For a composite at the render size (size=render with sharpen=none). */
    BTBHGPUTexture *render_frame;
    uint32_t width;
    uint32_t height;
    BTBHGPUCustomMesh *meshes[MESH_COUNT];
    BTBHGPUModel *skinned;
    BTBHGPUAnimationLibrary *animation;
    BTBHGPUAnimationPose *pose;
} SmokeWindow;

static void build_meshes(SmokeWindow *smoke) {
    const float up[3] = {0.0f, 1.0f, 0.0f};
    const float front[3] = {0.0f, 0.0f, 1.0f};
    MeshBuilder floor_mesh = {0};
    const float cell = 0.3f;
    for (int j = 0; j < 46; ++j) {
        for (int i = 0; i < 60; ++i) {
            const float x0 = -9.0f + cell * (float)i;
            const float z0 = -6.0f + cell * (float)j;
            const bool light = ((i + j) & 1) == 0;
            const float colour[3] = {light ? 0.8f : 0.15f, light ? 0.8f : 0.15f, light ? 0.8f : 0.15f};
            mesh_quad(&floor_mesh, (float[3]){x0, 0.0f, z0 + cell}, (float[3]){x0 + cell, 0.0f, z0 + cell},
                (float[3]){x0 + cell, 0.0f, z0}, (float[3]){x0, 0.0f, z0}, up, colour);
        }
    }
    smoke->meshes[MESH_FLOOR] = mesh_create(smoke->window, &floor_mesh);
    MeshBuilder wall = {0};
    for (int column = 0; column < 360; ++column) {
        const float x0 = -9.0f + 0.05f * (float)column;
        const float s = 0.5f + 0.45f * sinf(6.2831853f * (x0 + 0.025f) / 0.6f);
        const float colour[3] = {0.15f + 0.7f * s, 0.2f + 0.5f * s, 0.3f + 0.4f * s};
        mesh_quad(&wall, (float[3]){x0, 0.0f, -6.0f}, (float[3]){x0 + 0.05f, 0.0f, -6.0f},
            (float[3]){x0 + 0.05f, 5.0f, -6.0f}, (float[3]){x0, 5.0f, -6.0f}, front, colour);
    }
    smoke->meshes[MESH_WALL] = mesh_create(smoke->window, &wall);
    MeshBuilder line = {0};
    const float red[3] = {0.9f, 0.08f, 0.06f};
    mesh_quad(&line, (float[3]){1.19f, 0.004f, 6.5f}, (float[3]){1.21f, 0.004f, 6.5f},
        (float[3]){1.21f, 0.004f, -5.5f}, (float[3]){1.19f, 0.004f, -5.5f}, up, red);
    smoke->meshes[MESH_LINE] = mesh_create(smoke->window, &line);
    MeshBuilder boxes = {0};
    mesh_box(&boxes, -3.2f, -2.2f, 0.0f, 1.5f, -3.0f, -2.0f, (float[3]){0.2f, 0.4f, 0.9f});
    mesh_box(&boxes, 2.5f, 3.3f, 0.0f, 0.9f, 0.0f, 0.8f, (float[3]){0.25f, 0.8f, 0.3f});
    smoke->meshes[MESH_BOXES] = mesh_create(smoke->window, &boxes);
    MeshBuilder cube = {0};
    mesh_box(&cube, -0.5f, 0.5f, -0.5f, 0.5f, -0.5f, 0.5f, (float[3]){1.0f, 1.0f, 1.0f});
    smoke->meshes[MESH_CUBE] = mesh_create(smoke->window, &cube);
    MeshBuilder slab = {0};
    mesh_quad(&slab, (float[3]){-5.0f, 0.0f, 5.0f}, (float[3]){5.0f, 0.0f, 5.0f}, (float[3]){5.0f, 0.0f, -5.0f},
        (float[3]){-5.0f, 0.0f, -5.0f}, up, (float[3]){0.8f, 0.8f, 0.8f});
    smoke->meshes[MESH_SLAB] = mesh_create(smoke->window, &slab);
    MeshBuilder striped = {0};
    mesh_striped_cube(&striped);
    smoke->meshes[MESH_STRIPED] = mesh_create(smoke->window, &striped);
}

static SmokeWindow open_window(BTBHGPUDevice *device, const char *title, uint32_t width, uint32_t height) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    smoke.width = width;
    smoke.height = height;
    const BTBHGPUWindowDescriptor descriptor = {
        .title = title,
        .width = (int)width,
        .height = (int)height,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    smoke.window = btbh_gpu_window_create(&descriptor, &report);
    assert(smoke.window != NULL);
    assert(btbh_gpu_window_claim(device, smoke.window, &report) == BTBH_GPU_OK);
    build_meshes(&smoke);
    BTBHGPUModelReport model_report;
    memset(&model_report, 0, sizeof(model_report));
    smoke.skinned = btbh_gpu_window_model_load(smoke.window, BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-quad.gltf",
        &model_report);
    if (smoke.skinned == NULL) {
        fprintf(stderr, "skinned-quad.gltf: %s\n", model_report.message);
    }
    assert(smoke.skinned != NULL);
    BTBHGPUAnimationLibraryReport animation_report;
    memset(&animation_report, 0, sizeof(animation_report));
    smoke.animation = btbh_gpu_animation_library_load(BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-quad.gltf",
        &animation_report);
    assert(smoke.animation != NULL);
    smoke.pose = btbh_gpu_animation_pose_create(smoke.animation);
    assert(smoke.pose != NULL);
    BTBHGPUTextureReport texture_report;
    smoke.frame = btbh_gpu_window_render_target_create(smoke.window, width, height, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    assert(smoke.frame != NULL);
    smoke.render_frame = btbh_gpu_window_render_target_create(smoke.window, RENDER_WIDTH, RENDER_HEIGHT,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.render_frame != NULL);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->frame);
    btbh_gpu_texture_destroy(smoke->render_frame);
    for (uint32_t index = 0u; index < MESH_COUNT; ++index) {
        btbh_gpu_custom_mesh_destroy(smoke->meshes[index]);
    }
    btbh_gpu_animation_pose_destroy(smoke->pose);
    btbh_gpu_animation_library_destroy(smoke->animation);
    btbh_gpu_model_destroy(smoke->skinned);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

/* ------------------------------------------------------------------------------------ the scenes */

typedef struct Scene {
    SmokeCamera camera;
    float instances[MAX_BATCHES][24];
    float motions[MAX_BATCHES][4];
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    uint32_t count;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
} Scene;

static BTBHGPUSceneGeometryBatch batch_of(BTBHGPUCustomMesh *mesh, bool unlit) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = mesh;
    batch.material_slot = -1;
    batch.albedo_red = 255u;
    batch.albedo_green = 255u;
    batch.albedo_blue = 255u;
    batch.albedo_alpha = 255u;
    batch.uv_scale_x = 1.0f;
    batch.uv_scale_y = 1.0f;
    batch.roughness = 0.7f;
    batch.occlusion = 1.0f;
    batch.unlit_enabled = unlit ? 1u : 0u;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    batch.spot_shadow_visible = 1u;
    return batch;
}

static void scene_add(Scene *scene, BTBHGPUSceneGeometryBatch batch, const float at[3], float scale,
    const float colour[4], const float motion[3]) {
    assert(scene->count < MAX_BATCHES);
    const uint32_t index = scene->count;
    float *out = scene->instances[index];
    memset(out, 0, 24u * sizeof(float));
    out[0] = scale;
    out[5] = scale;
    out[10] = scale;
    out[12] = at[0];
    out[13] = at[1];
    out[14] = at[2];
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4u * sizeof(float));
    scene->motions[index][0] = motion != NULL ? motion[0] : 0.0f;
    scene->motions[index][1] = motion != NULL ? motion[1] : 0.0f;
    scene->motions[index][2] = motion != NULL ? motion[2] : 0.0f;
    scene->motions[index][3] = 0.0f;
    batch.first_instance = index;
    batch.instance_count = 1u;
    scene->batches[index] = batch;
    scene->count += 1u;
}

static BTBHGPUScenePost base_post(Post post_kind) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
    post.upscale_mode = post_kind == POST_TEMPORAL ? BTBH_GPU_SCENE_UPSCALE_FSR3 : BTBH_GPU_SCENE_UPSCALE_LINEAR;
    post.temporal_camera_near = CAMERA_NEAR;
    post.temporal_camera_far = CAMERA_FAR;
    post.temporal_vertical_fov = CAMERA_FOV;
    post.temporal_frame_seconds = 1.0f / 60.0f;
    post.temporal_meters_per_unit = 1.0f;
    post.temporal_reactive_scale = 1.0f;
    return post;
}

/* What a frame of the test scene shows: the camera's pan; the moving box (striped or plain; where, its motion since the
   last frame); the skinned quad (its pose's time). */
typedef struct Shot {
    float pan;
    bool box;
    float box_x;
    float box_dx;
    bool reset;
    bool striped;
    bool skinned;
    float skin_time;
} Shot;

#define BOX_Z 2.0f
#define BOX_SIZE 0.7f

static void test_scene(SmokeWindow *smoke, const Config *config, const Shot *shot, Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    scene->camera = scene_camera(shot->pan);
    scene->lighting.ambient_red = 1.0f;
    scene->lighting.ambient_green = 1.0f;
    scene->lighting.ambient_blue = 1.0f;
    scene->lighting.ambient_energy = 0.4f;
    scene->lighting.spot_range = 8.0f;
    scene->lighting.spot_falloff = 1.0f;
    scene->lighting.spot_inner_cutoff = 1.0f;
    scene->post = base_post(config->post);
    scene->post.temporal_reset = shot->reset ? 1u : 0u;
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    scene_add(scene, batch_of(smoke->meshes[MESH_FLOOR], true), origin, 1.0f, white, NULL);
    scene_add(scene, batch_of(smoke->meshes[MESH_WALL], true), origin, 1.0f, white, NULL);
    scene_add(scene, batch_of(smoke->meshes[MESH_LINE], true), origin, 1.0f, white, NULL);
    scene_add(scene, batch_of(smoke->meshes[MESH_BOXES], true), origin, 1.0f, white, NULL);
    if (shot->box) {
        const float at[3] = {shot->box_x, 0.5f * BOX_SIZE + 0.001f, BOX_Z};
        const float warm[4] = {1.0f, 0.3f, 0.04f, 1.0f};
        const float motion[3] = {shot->box_dx, 0.0f, 0.0f};
        scene_add(scene, batch_of(smoke->meshes[shot->striped ? MESH_STRIPED : MESH_CUBE], true), at, BOX_SIZE,
            shot->striped ? white : warm, motion);
    }
    if (shot->skinned) {
        /* The quad bobs through its pose (0.5 units a second of its time). */
        const uint32_t index = 0u;
        const float weight = 1.0f;
        assert(btbh_gpu_animation_pose_set_samples(smoke->pose, &index, &shot->skin_time, &weight, 1u) != 0u);
        BTBHGPUSceneGeometryBatch body = batch_of(NULL, true);
        body.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
        body.custom_mesh = NULL;
        body.model = smoke->skinned;
        body.animation_library = smoke->animation;
        body.animation_pose = smoke->pose;
        body.animation_index = 0u;
        body.animation_time = shot->skin_time;
        const float at[3] = {-2.0f, 0.05f, 1.0f};
        const float teal[4] = {0.2f, 0.8f, 0.75f, 1.0f};
        scene_add(scene, body, at, 1.2f, teal, NULL);
    }
    if (config->post == POST_TEMPORAL) {
        scene->post.temporal_instance_motions = &scene->motions[0][0];
        scene->post.temporal_instance_motion_count = scene->count;
    }
}

static uint32_t render_width_of(const SmokeWindow *smoke, const Config *config) {
    return config->post == POST_NATIVE ? smoke->width : RENDER_WIDTH;
}

static uint32_t render_height_of(const SmokeWindow *smoke, const Config *config) {
    return config->post == POST_NATIVE ? smoke->height : RENDER_HEIGHT;
}

static BTBHGPUResult present_scene(SmokeWindow *smoke, const Config *config, const Scene *scene,
    BTBHGPUSceneReport *report) {
    set_switches(config);
    memset(report, 0, sizeof(*report));
    return btbh_gpu_window_scene_present_instances(smoke->window, shader_paths[0], shader_paths[1], shader_paths[2],
        shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7], shader_paths[8],
        shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, render_width_of(smoke, config),
        render_height_of(smoke, config), scene->camera.view_projection, scene->camera.right, scene->camera.up,
        scene->camera.position, &scene->lighting, &scene->post, &scene->instances[0][0], scene->count, scene->count,
        scene->batches, scene->count, 30u, 34u, 40u, 255u, report);
}

static BTBHGPUResult prewarm_scene(SmokeWindow *smoke, const Config *config, const Scene *scene,
    BTBHGPUSceneReport *report) {
    set_switches(config);
    memset(report, 0, sizeof(*report));
    return btbh_gpu_window_scene_prewarm(smoke->window, shader_paths[0], shader_paths[1], shader_paths[2],
        shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7], shader_paths[8],
        shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, render_width_of(smoke, config),
        render_height_of(smoke, config), &scene->lighting, &scene->post, scene->batches, scene->count, report);
}

/* ------------------------------------------------------------------------------------ read-backs */

/* A texture's texels, `bytes` a texel, read back. */
static uint8_t *read_texture(BTBHGPUWindow *window, SDL_GPUTexture *texture, uint32_t width, uint32_t height,
    uint32_t bytes) {
    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t size = width * height * bytes;
    SDL_GPUTransferBufferCreateInfo info;
    SDL_zero(info);
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = size;
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &info);
    assert(transfer != NULL);
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    assert(command != NULL);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
    SDL_GPUTextureRegion region;
    SDL_zero(region);
    region.texture = texture;
    region.w = width;
    region.h = height;
    region.d = 1u;
    SDL_GPUTextureTransferInfo destination;
    SDL_zero(destination);
    destination.transfer_buffer = transfer;
    SDL_DownloadFromGPUTexture(copy, &region, &destination);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    assert(fence != NULL);
    assert(SDL_WaitForGPUFences(device, true, &fence, 1u));
    SDL_ReleaseGPUFence(device, fence);
    uint8_t *texels = malloc(size);
    assert(texels != NULL);
    const void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(mapped != NULL);
    memcpy(texels, mapped, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    return texels;
}

static uint8_t *read_texture_rgba8(BTBHGPUWindow *window, BTBHGPUTexture *texture) {
    assert(SDL_GPUTextureFormatTexelBlockSize(texture->format) == 4u);
    uint8_t *pixels = read_texture(window, texture->texture, texture->width, texture->height, 4u);
    if (texture->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM ||
        texture->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB) {
        for (uint32_t index = 0u; index < texture->width * texture->height * 4u; index += 4u) {
            const uint8_t blue = pixels[index];
            pixels[index] = pixels[index + 2u];
            pixels[index + 2u] = blue;
        }
    }
    return pixels;
}

/* The render-size frame scaled to the output as the window's present scales it (a LINEAR blit: each output texel's
   centre sampled bilinearly, the edges clamped). */
static uint8_t *linear_upscale(const uint8_t *small, uint32_t width, uint32_t height) {
    uint8_t *large = malloc((size_t)PIXELS * 4u);
    assert(large != NULL);
    for (uint32_t y = 0u; y < OUTPUT_HEIGHT; ++y) {
        const float sy = ((float)y + 0.5f) * (float)height / (float)OUTPUT_HEIGHT - 0.5f;
        const int y0 = (int)floorf(sy);
        const float fy = sy - (float)y0;
        for (uint32_t x = 0u; x < OUTPUT_WIDTH; ++x) {
            const float sx = ((float)x + 0.5f) * (float)width / (float)OUTPUT_WIDTH - 0.5f;
            const int x0 = (int)floorf(sx);
            const float fx = sx - (float)x0;
            for (uint32_t channel = 0u; channel < 4u; ++channel) {
                float value = 0.0f;
                for (int dy = 0; dy < 2; ++dy) {
                    for (int dx = 0; dx < 2; ++dx) {
                        int px = x0 + dx;
                        int py = y0 + dy;
                        px = px < 0 ? 0 : (px >= (int)width ? (int)width - 1 : px);
                        py = py < 0 ? 0 : (py >= (int)height ? (int)height - 1 : py);
                        const float w = (dx == 0 ? 1.0f - fx : fx) * (dy == 0 ? 1.0f - fy : fy);
                        value += w * (float)small[((uint32_t)py * width + (uint32_t)px) * 4u + channel];
                    }
                }
                large[(y * OUTPUT_WIDTH + x) * 4u + channel] = (uint8_t)(value + 0.5f);
            }
        }
    }
    return large;
}

/* Presents (which must succeed and report FSR 3 for a temporal configuration), copies the frame out and reads it back
   when `read`. */
static uint8_t *frame_pixels(SmokeWindow *smoke, const Config *config, const Shot *shot, bool read) {
    Scene scene;
    test_scene(smoke, config, shot, &scene);
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = present_scene(smoke, config, &scene, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "present (%s): %s\n", config->name, report.message);
    }
    assert(result == BTBH_GPU_OK);
    if (config->post == POST_TEMPORAL) {
        assert(report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3);
    }
    BTBHGPUTexture *target = config->render_composite && smoke->width == OUTPUT_WIDTH ? smoke->render_frame
                                                                                        : smoke->frame;
    BTBHGPUTextureReport copied;
    const BTBHGPUResult copy_result = btbh_gpu_window_copy_pending_scene_texture(smoke->window, target, &copied);
    if (copy_result != BTBH_GPU_OK) {
        fprintf(stderr, "copy (%s): %s\n", config->name, copied.message);
    }
    assert(copy_result == BTBH_GPU_OK);
    if (!read) {
        return NULL;
    }
    uint8_t *pixels = read_texture_rgba8(smoke->window, target);
    if (target == smoke->render_frame) {
        uint8_t *large = linear_upscale(pixels, RENDER_WIDTH, RENDER_HEIGHT);
        free(pixels);
        pixels = large;
    }
    return pixels;
}

static float half_to_float(uint16_t half) {
    const uint32_t sign = (uint32_t)(half >> 15) & 1u;
    const uint32_t exponent = (uint32_t)(half >> 10) & 31u;
    const uint32_t mantissa = (uint32_t)half & 1023u;
    float value;
    if (exponent == 0u) {
        value = ldexpf((float)mantissa, -24);
    } else if (exponent == 31u) {
        value = mantissa == 0u ? INFINITY : NAN;
    } else {
        value = ldexpf((float)(mantissa | 1024u), (int)exponent - 25);
    }
    return sign != 0u ? -value : value;
}

/* The moving pass's target after the window's last frame: the texels it wrote (velocity under the unset 32, or a mask
   past half), and of them how many moved more than a tenth of a render texel (velocity). */
static uint32_t moving_written(SmokeWindow *smoke, uint32_t *moved) {
    uint32_t width = 0u;
    uint32_t height = 0u;
    SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTexture *texture = btbh_gpu_window_scene_taau_moving_texture(smoke->window, &width, &height, &format);
    *moved = 0u;
    if (texture == NULL) {
        return 0u;
    }
    const bool mask = format == SDL_GPU_TEXTUREFORMAT_R8_UNORM;
    uint8_t *texels = read_texture(smoke->window, texture, width, height, mask ? 1u : 4u);
    uint32_t written = 0u;
    for (uint32_t index = 0u; index < width * height; ++index) {
        if (mask) {
            written += texels[index] > 127u ? 1u : 0u;
            continue;
        }
        uint16_t halves[2];
        memcpy(halves, &texels[index * 4u], sizeof(halves));
        const float vx = half_to_float(halves[0]);
        const float vy = half_to_float(halves[1]);
        if (vx < 32.0f) {
            written += 1u;
            *moved += fabsf(vx) * (float)width > 0.1f || fabsf(vy) * (float)height > 0.1f ? 1u : 0u;
        }
    }
    free(texels);
    return written;
}

/* (Round 9b, moving=box) The render texels the window's last frame's boxes cover (their rectangles' areas summed), how
   many boxes, and how many moving instances they came from. */
static uint32_t box_texels(SmokeWindow *smoke, uint32_t *count, uint32_t *sources) {
    float boxes[16u * 8u];
    *count = btbh_gpu_window_scene_taau_boxes(smoke->window, boxes, sources);
    double area = 0.0;
    for (uint32_t index = 0u; index < *count; ++index) {
        const float *box = &boxes[index * 8u];
        area += (double)(box[2] - box[0]) * RENDER_WIDTH * (double)(box[3] - box[1]) * RENDER_HEIGHT;
    }
    return (uint32_t)(area + 0.5);
}

/* What the moving pass marked (or moving=box's boxes cover) after the window's last frame, in render texels. */
static uint32_t moving_marked(SmokeWindow *smoke, const Config *config) {
    uint32_t moved = 0u;
    if (config->moving == MOVING_BOX) {
        uint32_t count = 0u;
        uint32_t sources = 0u;
        return box_texels(smoke, &count, &sources);
    }
    return moving_written(smoke, &moved);
}

static void dump(const char *prefix, const char *name, const uint8_t *pixels) {
    const char *directory = SDL_getenv("BTBH_R9_SMOKE_DUMP");
    if (directory == NULL || directory[0] == '\0') {
        return;
    }
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s_%s.png", directory, prefix, name);
    (void)btbh_gpu_write_png_rgba8(path, OUTPUT_WIDTH, OUTPUT_HEIGHT, pixels);
}

static int channel_difference(const uint8_t *a, const uint8_t *b, uint32_t index, int channel) {
    return abs((int)a[index * 4u + (uint32_t)channel] - (int)b[index * 4u + (uint32_t)channel]);
}

static int max_difference(const uint8_t *a, const uint8_t *b, uint32_t index) {
    int largest = 0;
    for (int channel = 0; channel < 3; ++channel) {
        const int difference = channel_difference(a, b, index, channel);
        largest = difference > largest ? difference : largest;
    }
    return largest;
}

typedef struct Difference {
    double mean;
    int p99;
    double over8;
} Difference;

static Difference compare(const uint8_t *a, const uint8_t *b) {
    uint32_t histogram[256];
    memset(histogram, 0, sizeof(histogram));
    double sum = 0.0;
    uint32_t count = 0u;
    uint32_t over = 0u;
    for (uint32_t y = 2u; y < OUTPUT_HEIGHT - 2u; ++y) {
        for (uint32_t x = 2u; x < OUTPUT_WIDTH - 2u; ++x) {
            const uint32_t index = y * OUTPUT_WIDTH + x;
            for (int channel = 0; channel < 3; ++channel) {
                sum += (double)channel_difference(a, b, index, channel);
            }
            const int largest = max_difference(a, b, index);
            histogram[largest] += 1u;
            over += largest > 8 ? 1u : 0u;
            count += 1u;
        }
    }
    Difference result;
    result.mean = sum / (3.0 * (double)count);
    result.over8 = 100.0 * (double)over / (double)count;
    uint32_t seen = 0u;
    int percentile = 0;
    while (percentile < 255 && seen + histogram[percentile] < (uint32_t)(0.99 * (double)count)) {
        seen += histogram[percentile++];
    }
    result.p99 = percentile;
    return result;
}

static uint8_t *native_supersampled(SmokeWindow *big, const Shot *shot) {
    uint8_t *large = frame_pixels(big, NATIVE, shot, true);
    uint8_t *small = malloc((size_t)PIXELS * 4u);
    assert(small != NULL);
    for (uint32_t y = 0u; y < OUTPUT_HEIGHT; ++y) {
        for (uint32_t x = 0u; x < OUTPUT_WIDTH; ++x) {
            for (uint32_t channel = 0u; channel < 4u; ++channel) {
                uint32_t sum = 0u;
                for (uint32_t dy = 0u; dy < 2u; ++dy) {
                    for (uint32_t dx = 0u; dx < 2u; ++dx) {
                        sum += large[((2u * y + dy) * 2u * OUTPUT_WIDTH + 2u * x + dx) * 4u + channel];
                    }
                }
                small[(y * OUTPUT_WIDTH + x) * 4u + channel] = (uint8_t)((sum + 2u) / 4u);
            }
        }
    }
    free(large);
    return small;
}

/* The thin red line: the red it keeps on the floor's rows (the sum of R - (G + B) / 2 where that is past 24 levels:
   Round 8's thin_line.py), and the floor rows it covers (a row with such a texel): a line broken into dots covers
   fewer. */
typedef struct LineMeasure {
    uint64_t red;
    uint32_t rows;
} LineMeasure;

static LineMeasure thin_line(const uint8_t *pixels) {
    LineMeasure measure;
    memset(&measure, 0, sizeof(measure));
    for (uint32_t y = 150u; y < OUTPUT_HEIGHT; ++y) {
        bool row = false;
        for (uint32_t x = 0u; x < OUTPUT_WIDTH; ++x) {
            const uint8_t *p = &pixels[(y * OUTPUT_WIDTH + x) * 4u];
            const int excess = (int)p[0] - ((int)p[1] + (int)p[2]) / 2;
            if (excess > 24) {
                measure.red += (uint64_t)excess;
                row = true;
            }
        }
        measure.rows += row ? 1u : 0u;
    }
    return measure;
}

/* ------------------------------------------------------------------------------------ stdout, captured */

typedef struct Capture {
    int saved;
    char path[1024];
} Capture;

static Capture capture_begin(void) {
    Capture capture;
    memset(&capture, 0, sizeof(capture));
    (void)snprintf(capture.path, sizeof(capture.path), "%s/../btbh_upscale_r9_smoke_stdout.txt",
        BTBH_GPU_SMOKE_SHADER_DIR);
    (void)fflush(stdout);
#if defined(_WIN32)
    capture.saved = _dup(_fileno(stdout));
    int file = -1;
    (void)_sopen_s(&file, capture.path, _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY, _SH_DENYNO, _S_IREAD | _S_IWRITE);
    assert(file >= 0 && capture.saved >= 0);
    assert(_dup2(file, _fileno(stdout)) == 0);
    (void)_close(file);
#else
    capture.saved = dup(fileno(stdout));
    const int file = open(capture.path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    assert(file >= 0 && capture.saved >= 0);
    assert(dup2(file, fileno(stdout)) >= 0);
    (void)close(file);
#endif
    return capture;
}

static char *capture_end(Capture *capture) {
    (void)fflush(stdout);
#if defined(_WIN32)
    assert(_dup2(capture->saved, _fileno(stdout)) == 0);
    (void)_close(capture->saved);
#else
    assert(dup2(capture->saved, fileno(stdout)) >= 0);
    (void)close(capture->saved);
#endif
    size_t size = 0u;
    char *text = (char *)SDL_LoadFile(capture->path, &size);
    if (text == NULL) {
        text = (char *)SDL_malloc(1u);
        assert(text != NULL);
        text[0] = '\0';
    }
    (void)SDL_RemovePath(capture->path);
    fputs(text, stdout);
    (void)fflush(stdout);
    return text;
}

/* ------------------------------------------------------------------------------------ the lazy creation log */

static BTBHGPUCreationStats creation_stats(void) {
    BTBHGPUCreationStats stats;
    btbh_gpu_creation_stats(&stats);
    return stats;
}

static uint64_t made_since(const BTBHGPUCreationStats *before) {
    const BTBHGPUCreationStats now = creation_stats();
    return (now.shaders - before->shaders) + (now.graphics_pipelines - before->graphics_pipelines) +
        (now.compute_pipelines - before->compute_pipelines);
}

/* The window's lazy creation log since its last report: its shader and pipeline entries, and of its graphics
   pipelines how many name `_lean_spot`, `_lean_unshadowed` and the moving pass's shaders (named may be NULL). */
static uint32_t lazy_take(BTBHGPUWindow *window, uint32_t named[3]) {
    static BTBHGPULazyCreationEntry entries[BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY];
    static const char *const needles[3] = {
        "production_model_lean_spot.frag", "production_model_lean_unshadowed.frag", "production_taau_r9_moving_"
    };
    uint32_t made = 0u;
    uint32_t count = 0u;
    if (named != NULL) {
        named[0] = 0u;
        named[1] = 0u;
        named[2] = 0u;
    }
    do {
        assert(btbh_gpu_window_lazy_creation_report(window, entries, BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY, &count) ==
            BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            const uint8_t kind = entries[index].kind;
            if (kind == BTBH_GPU_LAZY_CREATION_SHADER || kind == BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE ||
                kind == BTBH_GPU_LAZY_CREATION_COMPUTE_PIPELINE) {
                made += 1u;
                for (uint32_t needle = 0u; named != NULL && needle < 3u; ++needle) {
                    if (kind == BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE &&
                        strstr(entries[index].name, needles[needle]) != NULL) {
                        named[needle] += 1u;
                    }
                }
            }
        }
    } while (count == BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY);
    return made;
}

/* ------------------------------------------------------------------------------------ the checks */

static const Config *config_named(const char *name) {
    for (uint32_t index = 0u; index < CONFIG_COUNT; ++index) {
        if (strcmp(configs[index].name, name) == 0) {
            return &configs[index];
        }
    }
    assert(false);
    return NULL;
}

/* Each temporal configuration draws, and after a prewarm with its post makes nothing; a moving one's pass redraws the
   moving box and the skinned quad (its draws and the texels it wrote), and the quad alone when the box stands still. */
static void check_prewarm(BTBHGPUDevice *device) {
    for (uint32_t which = 0u; which < CONFIG_COUNT; ++which) {
        const Config *config = &configs[which];
        if (config->post != POST_TEMPORAL) {
            continue;
        }
        SmokeWindow smoke = open_window(device, "BTBH upscale r9 smoke (prewarm)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        const Shot moving = {0.0f, true, -1.0f, 0.05f, true, false, true, 0.0f};
        Scene scene;
        test_scene(&smoke, config, &moving, &scene);
        BTBHGPUSceneReport report;
        const BTBHGPUResult result = prewarm_scene(&smoke, config, &scene, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "prewarm (%s): %s\n", config->name, report.message);
        }
        assert(result == BTBH_GPU_OK);
        assert(report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3);
        const uint32_t prewarmed = report.prewarm_created_count;
        /* (A prewarm's creations aren't in the window's lazy log: its count is the report's.) */
        (void)lazy_take(smoke.window, NULL);
        const BTBHGPUCreationStats before = creation_stats();
        uint8_t *last = NULL;
        uint32_t draws_both = 0u;
        uint32_t written_both = 0u;
        uint32_t moved_both = 0u;
        for (uint32_t frame = 0u; frame < 6u; ++frame) {
            const Shot shot = {0.0f, true, -1.0f + 0.05f * (float)frame, 0.05f, frame == 0u, false, true,
                0.1f * (float)frame};
            free(last);
            last = frame_pixels(&smoke, config, &shot, frame == 5u);
            if (frame == 4u && has_pass(config)) {
                draws_both = btbh_gpu_window_scene_taau_moving_draws(smoke.window);
                written_both = moving_written(&smoke, &moved_both);
            } else if (frame == 4u && config->moving == MOVING_BOX) {
                /* (Round 9b: the boxes' sources are its draws; the texels they cover its marks.) */
                uint32_t count = 0u;
                written_both = box_texels(&smoke, &count, &draws_both);
            }
        }
        /* The box standing still (no motion), the quad's pose still moving: the moving pass draws the quad alone. */
        uint32_t draws_skinned = 0u;
        uint32_t written_skinned = 0u;
        uint32_t moved_skinned = 0u;
        for (uint32_t frame = 0u; frame < 2u; ++frame) {
            const Shot shot = {0.0f, true, -0.75f, 0.0f, false, false, true, 0.6f + 0.1f * (float)frame};
            free(frame_pixels(&smoke, config, &shot, false));
        }
        if (has_pass(config)) {
            draws_skinned = btbh_gpu_window_scene_taau_moving_draws(smoke.window);
            written_skinned = moving_written(&smoke, &moved_skinned);
        } else if (config->moving == MOVING_BOX) {
            uint32_t count = 0u;
            written_skinned = box_texels(&smoke, &count, &draws_skinned);
        }
        const uint64_t made = made_since(&before);
        const uint32_t logged = lazy_take(smoke.window, NULL);
        uint32_t light = 0u;
        uint32_t dark = 0u;
        for (uint32_t index = 0u; index < PIXELS; ++index) {
            light += last[index * 4u] > 180u ? 1u : 0u;
            dark += last[index * 4u] < 140u ? 1u : 0u;
        }
        dump("prewarm", config->name, last);
        printf("prewarm, %s: the prewarm made %u objects; 8 frames after it made %llu (lazy log: %u); light %u, dark %u "
            "texels", config->name, prewarmed, (unsigned long long)made, logged, light, dark);
        if (config->moving == 1) {
            printf("; moving pass, box and quad: %u draws, %u texels written (%u moved); the quad alone: %u draws, %u "
                "texels (%u moved)", draws_both, written_both, moved_both, draws_skinned, written_skinned,
                moved_skinned);
        } else if (config->moving == 2 || config->moving == MOVING_SILHOUETTE) {
            printf("; moving pass, box and quad: %u draws, %u texels marked; the quad alone: %u draws, %u texels",
                draws_both, written_both, draws_skinned, written_skinned);
        } else if (config->moving == MOVING_BOX) {
            printf("; boxes, box and quad: %u moving instances, %u render texels in their boxes; the quad alone: %u, %u "
                "texels", draws_both, written_both, draws_skinned, written_skinned);
        }
        printf("\n");
        assert(prewarmed > 0u && made == 0u && logged == 0u);
        assert(light > PIXELS / 10u && dark > PIXELS / 10u);
        if (config->moving != 0) {
            /* (Round 9b: moving_draws=skinned takes the quad alone, transient the box alone, largest one of the two.) */
            const uint32_t want_both = config->moving_draws == 0 ? 2u : 1u;
            const uint32_t want_skinned = config->moving_draws == 2 ? 0u : 1u;
            assert(draws_both == want_both && draws_skinned == want_skinned);
            assert(written_both > 20u);
            if (config->moving_draws == 0) {
                assert(written_both > written_skinned && written_skinned > 20u);
            } else if (config->moving_draws == 2) {
                assert(written_skinned == 0u);
            } else {
                assert(written_skinned > 20u);
            }
            if (config->moving == 1) {
                assert(moved_skinned > 20u);
            }
        }
        free(last);
        close_window(&smoke);
    }
}

/* Be The Bullet Hell v2's (f): the sun's shadow off, the spot's own orthographic map along the sun with the occluder's
   share, no spot light; a lit cube on a lit slab, the cube moving (so the moving pass draws it). */
static void lean_scene(const SmokeWindow *smoke, uint32_t frame, Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    const float eye[3] = {0.0f, 6.0f, 7.0f};
    const float centre[3] = {0.0f, 0.5f, 0.0f};
    scene->camera = look_at(eye, centre, (float)OUTPUT_WIDTH / (float)OUTPUT_HEIGHT, NULL);
    float to_sun[3] = {8.0f, 6.0f, 3.0f};
    normalize3(to_sun);
    BTBHGPUSceneLighting *lighting = &scene->lighting;
    lighting->ambient_red = 0.8f;
    lighting->ambient_green = 0.85f;
    lighting->ambient_blue = 1.0f;
    lighting->ambient_energy = 0.3f;
    lighting->directional_energy = 2.0f;
    lighting->directional_red = 1.0f;
    lighting->directional_green = 0.9f;
    lighting->directional_blue = 0.8f;
    lighting->directional_x = -to_sun[0];
    lighting->directional_y = -to_sun[1];
    lighting->directional_z = -to_sun[2];
    const float middle[3] = {0.0f, 1.0f, 0.0f};
    const float spot_eye[3] = {middle[0] + to_sun[0] * 8.0f, middle[1] + to_sun[1] * 8.0f, middle[2] + to_sun[2] * 8.0f};
    const float range = 1.0f / (1.0f - 30.0f);
    const float projection[16] = {
        0.5f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.5f, 0.0f, 0.0f,
        0.0f, 0.0f, range, 0.0f,
        0.0f, 0.0f, range, 1.0f,
    };
    const SmokeCamera light = look_at(spot_eye, middle, 1.0f, projection);
    memcpy(lighting->spot_shadow_view_projection, light.view_projection, sizeof(lighting->spot_shadow_view_projection));
    lighting->spot_position_x = spot_eye[0];
    lighting->spot_position_y = spot_eye[1];
    lighting->spot_position_z = spot_eye[2];
    lighting->spot_direction_x = -to_sun[0];
    lighting->spot_direction_y = -to_sun[1];
    lighting->spot_direction_z = -to_sun[2];
    lighting->spot_range = 8.0f;
    lighting->spot_falloff = 1.0f;
    lighting->spot_inner_cutoff = 1.0f;
    lighting->spot_energy = 0.0f;
    lighting->spot_shadow_enabled = 1u;
    lighting->spot_shadow_softness = 1.0f;
    lighting->spot_occluder_shadow_strength = 0.8f;
    lighting->spot_occluder_shadow_reach = 10000.0f;
    lighting->spot_occluder_flags =
        (uint8_t)(BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY | BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC);
    scene->post = base_post(POST_TEMPORAL);
    scene->post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    const float grey[4] = {0.8f, 0.8f, 0.8f, 1.0f};
    const float gold[4] = {1.0f, 0.8f, 0.3f, 1.0f};
    scene_add(scene, batch_of(smoke->meshes[MESH_SLAB], false), origin, 1.0f, grey, NULL);
    const float cube_at[3] = {-0.6f + 0.04f * (float)frame, 2.1f, 0.0f};
    const float cube_motion[3] = {frame == 0u ? 0.0f : 0.04f, 0.0f, 0.0f};
    scene_add(scene, batch_of(smoke->meshes[MESH_CUBE], false), cube_at, 1.4f, gold, cube_motion);
    scene->post.temporal_instance_motions = &scene->motions[0][0];
    scene->post.temporal_instance_motion_count = scene->count;
}

/* The lean frame keeps _lean_spot under every Round 9 configuration (taau_depth's one colour target), the moving pass
   too; FSR 3's six targets degrade it. */
static void check_lean(BTBHGPUDevice *device) {
    static const char *const names[] = {
        "fsr3", "taau_depth", "velocity", "mask", "cheap_velocity", "cheap_fragment_mask", "render_none",
        /* (Round 9b.) */
        "render_none_mask", "render_cheap_mask_direct", "render_cheap_box_direct", "render_cheap_silhouette_direct",
        "render_rcas_mask_direct", "box", "silhouette", "mask_skinned"
    };
    for (uint32_t which = 0u; which < sizeof(names) / sizeof(names[0]); ++which) {
        const Config *config = config_named(names[which]);
        SmokeWindow smoke = open_window(device, "BTBH upscale r9 smoke (lean)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        BTBHGPUSceneReport report;
        uint32_t draws = 0u;
        for (uint32_t frame = 0u; frame < 3u; ++frame) {
            Scene scene;
            lean_scene(&smoke, frame, &scene);
            const BTBHGPUResult result = present_scene(&smoke, config, &scene, &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "lean present (%s): %s\n", config->name, report.message);
            }
            assert(result == BTBH_GPU_OK);
            assert(report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3);
            BTBHGPUTextureReport copied;
            BTBHGPUTexture *target = config->render_composite ? smoke.render_frame : smoke.frame;
            assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, target, &copied) == BTBH_GPU_OK);
            if (frame == 0u) {
                uint32_t named[3] = {0u, 0u, 0u};
                (void)lazy_take(smoke.window, named);
                printf("lean (f), %s: its first frame made %u pipelines with production_model_lean_spot.frag, %u with "
                    "production_model_lean_unshadowed.frag and %u moving-pass pipelines", config->name, named[0],
                    named[1], named[2]);
                if (config->upscale == NULL) {
                    assert(named[0] == 0u && named[1] > 0u);
                } else {
                    assert(named[0] > 0u && named[1] == 0u);
                }
                /* (Round 9b: moving=box makes no moving-pass pipeline, and moving_draws=skinned none for the cube.) */
                assert((named[2] > 0u) == (has_pass(config) && config->moving_draws != 1));
            }
            if (frame == 2u) {
                if (config->moving == MOVING_BOX) {
                    uint32_t count = 0u;
                    (void)box_texels(&smoke, &count, &draws);
                    printf("; its third frame's boxes came from %u moving instances\n", draws);
                } else {
                    draws = btbh_gpu_window_scene_taau_moving_draws(smoke.window);
                    printf("; its third frame's moving pass drew %u\n", draws);
                }
            }
        }
        if (config->moving != 0) {
            assert(draws == (config->moving_draws == 1 ? 0u : 1u));
        }
        BTBHGPUTexture *target = config->render_composite ? smoke.render_frame : smoke.frame;
        uint8_t *pixels = read_texture_rgba8(smoke.window, target);
        if (config->render_composite) {
            uint8_t *large = linear_upscale(pixels, RENDER_WIDTH, RENDER_HEIGHT);
            free(pixels);
            pixels = large;
        }
        dump("lean", config->name, pixels);
        free(pixels);
        close_window(&smoke);
    }
}

/* The knob's lines: an unknown key, an unknown value, a missing value and Round 8's own values each say so once, and
   the frame runs Round 8's taau_depth; a change of value says it again. */
static void check_knob_lines(BTBHGPUDevice *device) {
    static const struct {
        const char *knob;
        const char *said;
    } cases[] = {
        {"bogus=1", "BTBH_GPU_DIAG_TAAU=bogus=1: error: no such key 'bogus'"},
        {"history=rgba32", "BTBH_GPU_DIAG_TAAU=history=rgba32: error: history=rgba32: no such value (rgba16f, rgba8)"},
        {"moving", "BTBH_GPU_DIAG_TAAU=moving: error: 'moving' is no key=value"},
        {"history=rgba16f, pass=compute ,", "BTBH_GPU_DIAG_TAAU=history=rgba16f, pass=compute ,: taau_depth with "
            "history=rgba16f,history_taps=5,neighbours=9,pass=compute,size=output,sharpen=rcas,moving=none,output=copy,"
            "moving_draws=all -> Round 8's taau_depth as it is"},
        {" moving = mask ,history=rgba8\r\n", "BTBH_GPU_DIAG_TAAU= moving = mask ,history=rgba8: taau_depth with "
            "history=rgba8,history_taps=5,neighbours=9,pass=compute,size=output,sharpen=rcas,moving=mask,output=copy,"
            "moving_draws=all -> "},
        /* (Round 9b: the new keys' values and the combinations that can't run.) */
        {"moving=boxes", "BTBH_GPU_DIAG_TAAU=moving=boxes: error: moving=boxes: no such value (none, velocity, mask, box, "
            "silhouette)"},
        {"output=direct", "BTBH_GPU_DIAG_TAAU=output=direct: error: output=direct needs sharpen=none or size=render"},
        {"sharpen=none,output=direct", "BTBH_GPU_DIAG_TAAU=sharpen=none,output=direct: error: output=direct with "
            "sharpen=none needs pass=fragment"},
        {"moving_draws=skinned", "BTBH_GPU_DIAG_TAAU=moving_draws=skinned: error: moving_draws=skinned needs "
            "moving=velocity, mask, box or silhouette"},
        {"moving=box,moving_draws=largest", "BTBH_GPU_DIAG_TAAU=moving=box,moving_draws=largest: error: "
            "moving_draws=largest needs a moving pass"},
        /* (A value past 128 characters is shown whole, and its last key wins.) */
        {"size=render,sharpen=none,history=rgba8,history_taps=1,neighbours=5,pass=fragment,moving=mask,output=direct,"
            "moving_draws=largest,moving_draws=transient",
            "BTBH_GPU_DIAG_TAAU=size=render,sharpen=none,history=rgba8,history_taps=1,neighbours=5,pass=fragment,"
            "moving=mask,output=direct,moving_draws=largest,moving_draws=transient: taau_depth with history=rgba8,"
            "history_taps=1,neighbours=5,pass=fragment,size=render,sharpen=none,moving=mask,output=direct,"
            "moving_draws=transient -> "},
        {"size=render,sharpen=none,pass=fragment,moving=box,output=direct,moving_draws=transient",
            "BTBH_GPU_DIAG_TAAU=size=render,sharpen=none,pass=fragment,moving=box,output=direct,moving_draws=transient: "
            "taau_depth with history=rgba16f,history_taps=5,neighbours=9,pass=fragment,size=render,sharpen=none,"
            "moving=box,output=direct,moving_draws=transient -> "},
    };
    SmokeWindow smoke = open_window(device, "BTBH upscale r9 smoke (knob)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
    for (uint32_t which = 0u; which < sizeof(cases) / sizeof(cases[0]); ++which) {
        /* (A render-size composite for size=render with sharpen=none, as it runs.) */
        const bool render_composite = strstr(cases[which].knob, "size=render") != NULL &&
            strstr(cases[which].knob, "sharpen=none") != NULL;
        const Config config = {"knob", POST_TEMPORAL, "taau_depth", cases[which].knob, 0, render_composite, 0, false};
        Capture capture = capture_begin();
        for (uint32_t frame = 0u; frame < 3u; ++frame) {
            const Shot shot = {0.0f, true, -1.0f + 0.05f * (float)frame, 0.05f, frame == 0u, false, false, 0.0f};
            free(frame_pixels(&smoke, &config, &shot, false));
        }
        char *said = capture_end(&capture);
        const char *found = strstr(said, cases[which].said);
        uint32_t lines = 0u;
        for (const char *at = strstr(said, "BTBH_GPU_DIAG_TAAU="); at != NULL; at = strstr(at + 1, "BTBH_GPU_DIAG_TAAU=")) {
            lines += 1u;
        }
        printf("knob '%s': said once (%u line%s), %s\n", cases[which].knob, lines, lines == 1u ? "" : "s",
            found != NULL ? "as expected" : "NOT AS EXPECTED");
        assert(found != NULL && lines == 1u);
        SDL_free(said);
    }
    close_window(&smoke);
}

typedef struct StillResult {
    Difference supersampled;
    Difference native;
    /* size=render: against the native 4-sample frame at the render size, scaled LINEAR to the output. */
    Difference render;
    double shimmer;
    LineMeasure line;
} StillResult;

static StillResult still(SmokeWindow *smoke, const Config *config, const uint8_t *reference4,
    const uint8_t *reference1, const uint8_t *reference_render) {
    StillResult result;
    memset(&result, 0, sizeof(result));
    uint8_t *previous = NULL;
    double change = 0.0;
    for (uint32_t frame = 0u; frame < 96u; ++frame) {
        const Shot shot = {0.0f, false, 0.0f, 0.0f, frame == 0u, false, false, 0.0f};
        uint8_t *pixels = frame_pixels(smoke, config, &shot, frame >= 88u);
        if (previous != NULL && pixels != NULL) {
            change += compare(pixels, previous).mean / 7.0;
        }
        free(previous);
        previous = pixels;
    }
    result.supersampled = compare(previous, reference4);
    result.native = compare(previous, reference1);
    result.render = compare(previous, reference_render);
    result.shimmer = change;
    result.line = thin_line(previous);
    dump("still", config->name, previous);
    free(previous);
    return result;
}

typedef struct PanResult {
    Difference difference;
    LineMeasure line;
    LineMeasure line_reference;
} PanResult;

static PanResult pan(SmokeWindow *smoke, SmokeWindow *big, const Config *config) {
    for (uint32_t frame = 0u; frame < 48u; ++frame) {
        const Shot shot = {0.0f, false, 0.0f, 0.0f, frame == 0u, false, false, 0.0f};
        (void)frame_pixels(smoke, config, &shot, false);
    }
    PanResult total;
    memset(&total, 0, sizeof(total));
    for (uint32_t frame = 1u; frame <= 24u; ++frame) {
        const Shot shot = {0.06f * (float)frame, false, 0.0f, 0.0f, false, false, false, 0.0f};
        uint8_t *pixels = frame_pixels(smoke, config, &shot, frame > 16u);
        if (pixels != NULL) {
            uint8_t *reference = native_supersampled(big, &shot);
            const Difference difference = compare(pixels, reference);
            total.difference.mean += difference.mean / 8.0;
            total.difference.p99 = difference.p99 > total.difference.p99 ? difference.p99 : total.difference.p99;
            total.difference.over8 += difference.over8 / 8.0;
            const LineMeasure line = thin_line(pixels);
            const LineMeasure line_reference = thin_line(reference);
            total.line.red += line.red;
            total.line.rows += line.rows;
            total.line_reference.red += line_reference.red;
            total.line_reference.rows += line_reference.rows;
            if (frame == 24u) {
                dump("pan", config->name, pixels);
            }
            free(reference);
        }
        free(pixels);
    }
    return total;
}

#define GHOST_START (-2.4f)
#define GHOST_STEP 0.08f
#define GHOST_FRAMES 24u

typedef struct GhostResult {
    uint32_t region;
    uint32_t inside;
    /* The trail (the box's colour left behind) and the smear (texels not yet back to the frame without the box), on
       the last moving frame and 1, 4 and 8 frames after it stopped. */
    uint32_t moving;
    uint32_t after[3];
    uint32_t moving_unsettled;
    uint32_t after_unsettled[3];
    /* Inside the box (its footprint less 2 pixels) on the last moving frame and 1 frame after it stopped, against the
       native 4-sample frame of the same moment: the mean over RGB, and the texels past TRAIL_LEVELS. */
    double inside_mean;
    uint32_t inside_off;
    double inside_mean_stopped;
    uint32_t inside_off_stopped;
    /* The moving pass on the last moving frame: the render texels it wrote (Round 9b, moving=box: its boxes cover). */
    uint32_t moving_written;
    /* (Round 9b) The background round the box on the last moving frame (the end footprint's bounding rectangle grown by
       3 pixels, less the footprint grown by 2: what a box of its bounds covers besides it) against the native 4-sample
       frame of the same moment: its texels, the mean over RGB and the texels past TRAIL_LEVELS. */
    uint32_t background;
    double background_mean;
    uint32_t background_off;
} GhostResult;

static uint32_t trail(const uint8_t *frame, const uint8_t *background, const bool *region) {
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < PIXELS; ++index) {
        const int chroma = (int)frame[index * 4u] - (int)frame[index * 4u + 2u];
        const int background_chroma = (int)background[index * 4u] - (int)background[index * 4u + 2u];
        count += region[index] && chroma - background_chroma > TRAIL_LEVELS ? 1u : 0u;
    }
    return count;
}

static uint32_t unsettled(const uint8_t *frame, const uint8_t *background, const bool *region) {
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < PIXELS; ++index) {
        count += region[index] && max_difference(frame, background, index) > TRAIL_LEVELS ? 1u : 0u;
    }
    return count;
}

static void inside_error(const uint8_t *frame, const uint8_t *reference, const bool *inside, double *mean,
    uint32_t *off) {
    double sum = 0.0;
    uint32_t count = 0u;
    *off = 0u;
    for (uint32_t index = 0u; index < PIXELS; ++index) {
        if (!inside[index]) {
            continue;
        }
        for (int channel = 0; channel < 3; ++channel) {
            sum += (double)channel_difference(frame, reference, index, channel);
        }
        *off += max_difference(frame, reference, index) > TRAIL_LEVELS ? 1u : 0u;
        count += 1u;
    }
    *mean = count > 0u ? sum / (3.0 * (double)count) : 0.0;
}

/* The box's footprint at x (the native frame with it against without it): dilated by `grow` pixels, or (shrink) less
   the pixels within `grow` of its outside. */
static bool *footprint(SmokeWindow *native, const uint8_t *without, float x, int grow, bool striped, bool shrink) {
    const Shot shot = {0.0f, true, x, 0.0f, false, striped, false, 0.0f};
    uint8_t *with = frame_pixels(native, NATIVE, &shot, true);
    bool *covered = calloc(PIXELS, sizeof(bool));
    bool *mask = calloc(PIXELS, sizeof(bool));
    assert(covered != NULL && mask != NULL);
    for (uint32_t index = 0u; index < PIXELS; ++index) {
        covered[index] = max_difference(with, without, index) > TRAIL_LEVELS;
    }
    for (int y = 0; y < (int)OUTPUT_HEIGHT; ++y) {
        for (int x0 = 0; x0 < (int)OUTPUT_WIDTH; ++x0) {
            const uint32_t index = (uint32_t)y * OUTPUT_WIDTH + (uint32_t)x0;
            if (shrink) {
                bool all = covered[index];
                for (int dy = -grow; dy <= grow && all; ++dy) {
                    for (int dx = -grow; dx <= grow && all; ++dx) {
                        const int px = x0 + dx;
                        const int py = y + dy;
                        all = px >= 0 && py >= 0 && px < (int)OUTPUT_WIDTH && py < (int)OUTPUT_HEIGHT &&
                            covered[(uint32_t)py * OUTPUT_WIDTH + (uint32_t)px];
                    }
                }
                mask[index] = all;
                continue;
            }
            if (!covered[index]) {
                continue;
            }
            for (int dy = -grow; dy <= grow; ++dy) {
                for (int dx = -grow; dx <= grow; ++dx) {
                    const int px = x0 + dx;
                    const int py = y + dy;
                    if (px >= 0 && py >= 0 && px < (int)OUTPUT_WIDTH && py < (int)OUTPUT_HEIGHT) {
                        mask[(uint32_t)py * OUTPUT_WIDTH + (uint32_t)px] = true;
                    }
                }
            }
        }
    }
    free(with);
    free(covered);
    return mask;
}

/* The ghost (Round 8's plain box) or the body (striped): the box crosses the checker for 23 frames, then stops. */
static GhostResult ghost(SmokeWindow *smoke, const Config *config, const bool *region, const bool *inside,
    const bool *box_background, const uint8_t *moving_reference, const uint8_t *stopped_reference, bool striped) {
    GhostResult result;
    memset(&result, 0, sizeof(result));
    for (uint32_t index = 0u; index < PIXELS; ++index) {
        result.region += region[index] ? 1u : 0u;
        result.inside += inside[index] ? 1u : 0u;
        result.background += box_background[index] ? 1u : 0u;
    }
    uint8_t *background = NULL;
    for (uint32_t frame = 0u; frame < 64u; ++frame) {
        const Shot shot = {0.0f, false, 0.0f, 0.0f, frame == 0u, false, false, 0.0f};
        free(background);
        background = frame_pixels(smoke, config, &shot, frame == 63u);
    }
    const float end = GHOST_START + GHOST_STEP * (float)(GHOST_FRAMES - 1u);
    for (uint32_t frame = 0u; frame < GHOST_FRAMES; ++frame) {
        const Shot shot = {0.0f, true, GHOST_START + GHOST_STEP * (float)frame, frame == 0u ? 0.0f : GHOST_STEP, false,
            striped, false, 0.0f};
        uint8_t *pixels = frame_pixels(smoke, config, &shot, frame == GHOST_FRAMES - 1u);
        if (pixels != NULL) {
            result.moving = trail(pixels, background, region);
            result.moving_unsettled = unsettled(pixels, background, region);
            inside_error(pixels, moving_reference, inside, &result.inside_mean, &result.inside_off);
            inside_error(pixels, moving_reference, box_background, &result.background_mean, &result.background_off);
            if (config->moving != 0) {
                result.moving_written = moving_marked(smoke, config);
            }
            dump(striped ? "body_moving" : "ghost_moving", config->name, pixels);
        }
        free(pixels);
    }
    static const uint32_t afters[3] = {1u, 4u, 8u};
    uint32_t taken = 0u;
    for (uint32_t frame = 1u; frame <= 8u; ++frame) {
        const Shot shot = {0.0f, true, end, 0.0f, false, striped, false, 0.0f};
        const bool read = frame == afters[taken];
        uint8_t *pixels = frame_pixels(smoke, config, &shot, read);
        if (read) {
            result.after[taken] = trail(pixels, background, region);
            result.after_unsettled[taken] = unsettled(pixels, background, region);
            if (frame == 1u) {
                inside_error(pixels, stopped_reference, inside, &result.inside_mean_stopped,
                    &result.inside_off_stopped);
                dump(striped ? "body_stopped" : "ghost_stopped", config->name, pixels);
            }
            taken += 1u;
        }
        free(pixels);
    }
    free(background);
    return result;
}

static void print_ghost(const char *what, const Config *config, const GhostResult *ghost_result) {
    printf("%s, %s: trail texels (of %u in the strip) on the last moving frame %u; 1, 4, 8 frames after it stopped %u, "
        "%u, %u (texels not yet back to the frame without the box: %u; %u, %u, %u); inside (%u texels) against native "
        "4 samples: mean %.2f, %u past %d levels while moving; %.2f, %u 1 frame after it stopped", what, config->name,
        ghost_result->region, ghost_result->moving, ghost_result->after[0], ghost_result->after[1],
        ghost_result->after[2], ghost_result->moving_unsettled, ghost_result->after_unsettled[0],
        ghost_result->after_unsettled[1], ghost_result->after_unsettled[2], ghost_result->inside,
        ghost_result->inside_mean, ghost_result->inside_off, TRAIL_LEVELS, ghost_result->inside_mean_stopped,
        ghost_result->inside_off_stopped);
    printf("; the background round it (%u texels) while moving: mean %.2f, %u past %d levels", ghost_result->background,
        ghost_result->background_mean, ghost_result->background_off, TRAIL_LEVELS);
    if (config->moving == MOVING_BOX) {
        printf("; its boxes covered %u render texels", ghost_result->moving_written);
    } else if (config->moving != 0) {
        printf("; the moving pass wrote %u render texels", ghost_result->moving_written);
    }
    printf("\n");
}

static void check_pictures(BTBHGPUDevice *device) {
    const char *only = SDL_getenv("BTBH_R9_SMOKE_ONLY");
    SmokeWindow native = open_window(device, "BTBH upscale r9 smoke (native)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
    SmokeWindow big = open_window(device, "BTBH upscale r9 smoke (native x2)", 2u * OUTPUT_WIDTH, 2u * OUTPUT_HEIGHT);
    const Shot still_shot = {0.0f, false, 0.0f, 0.0f, true, false, false, 0.0f};
    uint8_t *reference4 = native_supersampled(&big, &still_shot);
    uint8_t *reference1 = frame_pixels(&native, NATIVE, &still_shot, true);
    /* size=render's TAA converges to a supersampled frame at the render size, which the present scales LINEAR: the
       native frame at the output size (4 samples a render texel) box-filtered to the render size, then scaled so. */
    uint8_t *render4 = malloc((size_t)RENDER_WIDTH * RENDER_HEIGHT * 4u);
    assert(render4 != NULL);
    for (uint32_t y = 0u; y < RENDER_HEIGHT; ++y) {
        for (uint32_t x = 0u; x < RENDER_WIDTH; ++x) {
            for (uint32_t channel = 0u; channel < 4u; ++channel) {
                uint32_t sum = 0u;
                for (uint32_t dy = 0u; dy < 2u; ++dy) {
                    for (uint32_t dx = 0u; dx < 2u; ++dx) {
                        sum += reference1[((2u * y + dy) * OUTPUT_WIDTH + 2u * x + dx) * 4u + channel];
                    }
                }
                render4[(y * RENDER_WIDTH + x) * 4u + channel] = (uint8_t)((sum + 2u) / 4u);
            }
        }
    }
    uint8_t *reference_render = linear_upscale(render4, RENDER_WIDTH, RENDER_HEIGHT);
    free(render4);
    dump("still", "native_4spp_render_size_linear", reference_render);
    dump("still", "native_4spp", reference4);
    dump("still", "native_1spp", reference1);
    const Difference native_gap = compare(reference1, reference4);
    const LineMeasure line4 = thin_line(reference4);
    const LineMeasure line1 = thin_line(reference1);
    printf("still: the native frame at 1 sample against 4: mean %.2f, p99 %d, %.2f %% past 8 levels; the thin line: "
        "native 4 samples red %llu over %u rows, native 1 sample %.0f %% and %u rows\n", native_gap.mean, native_gap.p99,
        native_gap.over8, (unsigned long long)line4.red, line4.rows, 100.0 * (double)line1.red / (double)line4.red,
        line1.rows);
    /* The strip (Round 8's): the box's footprints at its start and end and what lies between; the region outside it the
       strip less the end footprint grown by 2 pixels; inside, the end footprint less 2 pixels. */
    const float end = GHOST_START + GHOST_STEP * (float)(GHOST_FRAMES - 1u);
    bool *start_mask = footprint(&native, reference1, GHOST_START, 0, false, false);
    bool *end_mask = footprint(&native, reference1, end, 0, false, false);
    bool *end_grown = footprint(&native, reference1, end, 2, false, false);
    bool *end_inside = footprint(&native, reference1, end, 2, false, true);
    bool *end_inside_striped = footprint(&native, reference1, end, 2, true, true);
    int min_x = (int)OUTPUT_WIDTH;
    int max_x = -1;
    int min_y = (int)OUTPUT_HEIGHT;
    int max_y = -1;
    int start_left = (int)OUTPUT_WIDTH;
    int end_left = (int)OUTPUT_WIDTH;
    for (int y = 0; y < (int)OUTPUT_HEIGHT; ++y) {
        for (int x = 0; x < (int)OUTPUT_WIDTH; ++x) {
            const uint32_t index = (uint32_t)y * OUTPUT_WIDTH + (uint32_t)x;
            if (start_mask[index] || end_mask[index]) {
                min_x = x < min_x ? x : min_x;
                max_x = x > max_x ? x : max_x;
                min_y = y < min_y ? y : min_y;
                max_y = y > max_y ? y : max_y;
            }
            start_left = start_mask[index] && x < start_left ? x : start_left;
            end_left = end_mask[index] && x < end_left ? x : end_left;
        }
    }
    assert(max_x > min_x && max_y > min_y);
    bool *region = calloc(PIXELS, sizeof(bool));
    assert(region != NULL);
    for (int y = min_y; y <= max_y; ++y) {
        for (int x = min_x; x <= max_x; ++x) {
            const uint32_t index = (uint32_t)y * OUTPUT_WIDTH + (uint32_t)x;
            region[index] = !end_grown[index];
        }
    }
    /* (Round 9b) The background round the box at its end: its footprint's bounding rectangle grown by 3 pixels (a box
       of its bounds and moving=box's margin of 1.5 render texels), less the footprint grown by 2. */
    int end_x0 = (int)OUTPUT_WIDTH;
    int end_x1 = -1;
    int end_y0 = (int)OUTPUT_HEIGHT;
    int end_y1 = -1;
    for (int y = 0; y < (int)OUTPUT_HEIGHT; ++y) {
        for (int x = 0; x < (int)OUTPUT_WIDTH; ++x) {
            if (end_mask[(uint32_t)y * OUTPUT_WIDTH + (uint32_t)x]) {
                end_x0 = x < end_x0 ? x : end_x0;
                end_x1 = x > end_x1 ? x : end_x1;
                end_y0 = y < end_y0 ? y : end_y0;
                end_y1 = y > end_y1 ? y : end_y1;
            }
        }
    }
    bool *box_background = calloc(PIXELS, sizeof(bool));
    assert(box_background != NULL && end_x1 > end_x0);
    for (int y = end_y0 - 3; y <= end_y1 + 3; ++y) {
        for (int x = end_x0 - 3; x <= end_x1 + 3; ++x) {
            if (x >= 0 && y >= 0 && x < (int)OUTPUT_WIDTH && y < (int)OUTPUT_HEIGHT) {
                const uint32_t index = (uint32_t)y * OUTPUT_WIDTH + (uint32_t)x;
                box_background[index] = !end_grown[index];
            }
        }
    }
    /* The native 4-sample frames of the last moving and the stopped moments (the box at `end`). */
    const Shot plain_end = {0.0f, true, end, 0.0f, false, false, false, 0.0f};
    const Shot striped_end = {0.0f, true, end, 0.0f, false, true, false, 0.0f};
    uint8_t *plain_reference = native_supersampled(&big, &plain_end);
    uint8_t *striped_reference = native_supersampled(&big, &striped_end);
    dump("body", "native_4spp", striped_reference);
    printf("ghost: the box's left edge crosses %d output pixels in %u frames (%.1f a frame); the strip %d x %d\n",
        end_left - start_left, GHOST_FRAMES - 1u, (double)(end_left - start_left) / (double)(GHOST_FRAMES - 1u),
        max_x - min_x + 1, max_y - min_y + 1);
    for (uint32_t which = 1u; which < CONFIG_COUNT; ++which) {
        const Config *config = &configs[which];
        if (only != NULL && only[0] != '\0' ? strcmp(only, config->name) != 0 : !config->pictures) {
            continue;
        }
        SmokeWindow smoke = open_window(device, "BTBH upscale r9 smoke", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        const StillResult still_result = still(&smoke, config, reference4, reference1, reference_render);
        const bool render_size = config->knob != NULL && strstr(config->knob, "size=render") != NULL;
        printf("still, %s: against native 4 samples mean %.2f, p99 %d, %.2f %% past 8; against native 1 sample mean "
            "%.2f, p99 %d, %.2f %%; against native 4 samples at the render size scaled LINEAR mean %.2f, p99 %d, %.2f %%; "
            "frame-to-frame change over the last 8 frames %.3f; the thin line's red %.0f %% of native 4 samples', %u "
            "rows of its %u\n", config->name, still_result.supersampled.mean,
            still_result.supersampled.p99, still_result.supersampled.over8, still_result.native.mean,
            still_result.native.p99, still_result.native.over8, still_result.render.mean, still_result.render.p99,
            still_result.render.over8, still_result.shimmer, 100.0 * (double)still_result.line.red / (double)line4.red,
            still_result.line.rows, line4.rows);
        /* (A temporal configuration converges within CONVERGED_LEVELS of its target: the native 4-sample frame, or for
           size=render that frame at the render size scaled LINEAR, what TAA at the render size can reach.) */
        if (config->post == POST_TEMPORAL && SDL_getenv("BTBH_R9_SMOKE_NO_BOUNDS") == NULL) {
            assert((render_size ? still_result.render.mean : still_result.supersampled.mean) <= CONVERGED_LEVELS);
        }
        const PanResult pan_result = pan(&smoke, &big, config);
        printf("pan, %s: the last 8 frames against native 4 samples: mean %.2f, worst p99 %d, %.2f %% past 8; the thin "
            "line's red %.0f %% of native 4 samples', %.1f rows a frame of its %.1f\n", config->name,
            pan_result.difference.mean, pan_result.difference.p99, pan_result.difference.over8,
            100.0 * (double)pan_result.line.red / (double)pan_result.line_reference.red,
            (double)pan_result.line.rows / 8.0, (double)pan_result.line_reference.rows / 8.0);
        const GhostResult ghost_result = ghost(&smoke, config, region, end_inside, box_background, plain_reference,
            plain_reference, false);
        print_ghost("ghost", config, &ghost_result);
        const GhostResult body_result = ghost(&smoke, config, region, end_inside_striped, box_background,
            striped_reference, striped_reference, true);
        print_ghost("body", config, &body_result);
        if (config->moving != 0) {
            assert(ghost_result.moving_written > 20u && body_result.moving_written > 20u);
        }
        close_window(&smoke);
    }
    free(start_mask);
    free(end_mask);
    free(end_grown);
    free(end_inside);
    free(end_inside_striped);
    free(box_background);
    free(region);
    free(plain_reference);
    free(striped_reference);
    free(reference_render);
    free(reference4);
    free(reference1);
    close_window(&native);
    close_window(&big);
}

/* ------------------------------------------------------------------------------------ output=direct (Round 9b) */

/* The composite after a present (FSR 3 reported), read back at its own size: the render size for a render-size one. */
static uint8_t *frame_raw(SmokeWindow *smoke, const Config *config, const Shot *shot, uint32_t *texels) {
    Scene scene;
    test_scene(smoke, config, shot, &scene);
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = present_scene(smoke, config, &scene, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "present (%s): %s\n", config->name, report.message);
    }
    assert(result == BTBH_GPU_OK && report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3);
    BTBHGPUTexture *target = config->render_composite ? smoke->render_frame : smoke->frame;
    BTBHGPUTextureReport copied;
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, target, &copied) == BTBH_GPU_OK);
    *texels = target->width * target->height;
    return read_texture_rgba8(smoke->window, target);
}

/* Each output=direct configuration against its output=copy twin, frame by frame from the same start: 16 still frames,
   the striped body crossing for 24 and standing for 8, then 8 of the pan. Their composites, at their own size, are
   compared texel for texel. */
static void check_direct(BTBHGPUDevice *device) {
    static const char *const pairs[][2] = {
        {"render_cheap", "render_cheap_direct"},
        {"render_cheap_mask", "render_cheap_mask_direct"},
        {"render_cheap_box", "render_cheap_box_direct"},
        {"render_cheap_silhouette", "render_cheap_silhouette_direct"},
        {"render_fragment_none", "render_fragment_none_direct"},
        {"no_sharpen_fragment", "no_sharpen_fragment_direct"},
        {"render_rcas", "render_rcas_direct"},
        {"render_rcas_mask", "render_rcas_mask_direct"},
    };
    for (uint32_t which = 0u; which < sizeof(pairs) / sizeof(pairs[0]); ++which) {
        const Config *copy = config_named(pairs[which][0]);
        const Config *direct = config_named(pairs[which][1]);
        SmokeWindow copy_window = open_window(device, "BTBH upscale r9 smoke (copy)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        SmokeWindow direct_window = open_window(device, "BTBH upscale r9 smoke (direct)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        uint32_t frames = 0u;
        uint32_t identical = 0u;
        uint64_t differing = 0u;
        uint64_t compared = 0u;
        uint32_t most = 0u;
        int largest = 0;
        uint64_t sum = 0u;
        uint32_t histogram[4] = {0u, 0u, 0u, 0u};
        const float end = GHOST_START + GHOST_STEP * (float)(GHOST_FRAMES - 1u);
        for (uint32_t frame = 0u; frame < 56u; ++frame) {
            Shot shot = {0.0f, false, 0.0f, 0.0f, frame == 0u, false, false, 0.0f};
            if (frame >= 16u && frame < 40u) {
                const uint32_t step = frame - 16u;
                shot.box = true;
                shot.striped = true;
                shot.box_x = GHOST_START + GHOST_STEP * (float)step;
                shot.box_dx = step == 0u ? 0.0f : GHOST_STEP;
            } else if (frame >= 40u && frame < 48u) {
                shot.box = true;
                shot.striped = true;
                shot.box_x = end;
            } else if (frame >= 48u) {
                shot.pan = 0.06f * (float)(frame - 47u);
            }
            uint32_t texels = 0u;
            uint32_t direct_texels = 0u;
            uint8_t *a = frame_raw(&copy_window, copy, &shot, &texels);
            uint8_t *b = frame_raw(&direct_window, direct, &shot, &direct_texels);
            assert(texels == direct_texels);
            uint32_t frame_differing = 0u;
            for (uint32_t index = 0u; index < texels; ++index) {
                int worst = 0;
                for (uint32_t channel = 0u; channel < 3u; ++channel) {
                    const int difference = abs((int)a[index * 4u + channel] - (int)b[index * 4u + channel]);
                    worst = difference > worst ? difference : worst;
                    sum += (uint64_t)difference;
                }
                frame_differing += worst > 0 ? 1u : 0u;
                histogram[worst >= 3 ? 3 : worst] += 1u;
                largest = worst > largest ? worst : largest;
            }
            frames += 1u;
            identical += frame_differing == 0u ? 1u : 0u;
            differing += frame_differing;
            compared += texels;
            most = frame_differing > most ? frame_differing : most;
            free(a);
            free(b);
        }
        printf("direct, %s against %s: %u frames, %u bit-identical; texels differing %llu of %llu (%.3f %%; at most %u "
            "in a frame); by their largest channel difference: 1 level %u, 2 levels %u, 3 or more %u; the largest %d "
            "levels, the mean over all texels and channels %.4f\n", direct->name, copy->name, frames, identical,
            (unsigned long long)differing, (unsigned long long)compared, 100.0 * (double)differing / (double)compared,
            most, histogram[1], histogram[2], histogram[3], largest, (double)sum / (3.0 * (double)compared));
        close_window(&copy_window);
        close_window(&direct_window);
    }
}

/* ------------------------------------------------------------------------------------ the cost log */

static void canvas_present(SmokeWindow *smoke) {
    BTBHGPUCanvasPass pass;
    memset(&pass, 0, sizeof(pass));
    BTBHGPUCanvasReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_canvas_present(smoke->window, canvas_paths[0], canvas_paths[1],
        canvas_paths[2], SMOKE_SHADER_FORMAT, NULL, 0u, NULL, 0u, &pass, 1u, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "canvas: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
}

/* The lines of `text` starting with `prefix`: how many, how many end with tier=lean, how many hold `needle`. */
static void cost_lines(const char *text, const char *prefix, const char *needle, uint32_t *lines, uint32_t *lean,
    uint32_t *holding) {
    static const char tag[] = " tier=lean";
    const size_t tag_length = sizeof(tag) - 1u;
    *lines = 0u;
    *lean = 0u;
    *holding = 0u;
    const size_t prefix_length = strlen(prefix);
    const char *line = text;
    while (line != NULL && *line != '\0') {
        const char *end = strchr(line, '\n');
        const size_t length = end != NULL ? (size_t)(end - line) : strlen(line);
        if (length >= prefix_length && strncmp(line, prefix, prefix_length) == 0) {
            *lines += 1u;
            size_t trimmed = length;
            while (trimmed > 0u && line[trimmed - 1u] == '\r') {
                trimmed -= 1u;
            }
            *lean += trimmed >= tag_length && strncmp(line + trimmed - tag_length, tag, tag_length) == 0 ? 1u : 0u;
            char copy[2048];
            (void)snprintf(copy, sizeof(copy), "%.*s", (int)(length < sizeof(copy) - 1u ? length : sizeof(copy) - 1u),
                line);
            *holding += strstr(copy, needle) != NULL ? 1u : 0u;
        }
        line = end != NULL ? end + 1 : NULL;
    }
}

static int check_cost_log(BTBHGPUDevice *device) {
    static const char *const names[] = {
        "taau_depth", "velocity", "mask", "render_none", "cheap_fragment_velocity",
        /* (Round 9b.) */
        "render_none_mask", "render_cheap_mask_direct", "render_rcas_mask_direct", "render_cheap_box_direct", "box",
        "render_cheap_silhouette_direct", "no_sharpen_fragment_direct"
    };
    static const char *const steps[4] = {"taau_moving_ms=", "taau_resolve_ms=", "taau_rcas_ms=", "taau_output_ms="};
    for (uint32_t which = 0u; which < sizeof(names) / sizeof(names[0]); ++which) {
        const Config *config = config_named(names[which]);
        SmokeWindow smoke = open_window(device, "BTBH upscale r9 smoke (cost log)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        Capture capture = capture_begin();
        for (uint32_t frame = 0u; frame < 32u; ++frame) {
            Scene scene;
            lean_scene(&smoke, frame, &scene);
            BTBHGPUSceneReport report;
            assert(present_scene(&smoke, config, &scene, &report) == BTBH_GPU_OK);
            canvas_present(&smoke);
        }
        char *said = capture_end(&capture);
        uint32_t frames = 0u;
        uint32_t frames_lean = 0u;
        uint32_t frames_taau = 0u;
        cost_lines(said, "BTBH_GPU_COST gpu_ms", "taau_", &frames, &frames_lean, &frames_taau);
        uint32_t passes = 0u;
        uint32_t passes_lean = 0u;
        uint32_t with[4] = {0u, 0u, 0u, 0u};
        for (uint32_t step = 0u; step < 4u; ++step) {
            cost_lines(said, "BTBH_GPU_COST_PASSES", steps[step], &passes, &passes_lean, &with[step]);
        }
        /* (Round 9b: moving=box runs no moving pass; output=direct no output pass.) */
        const bool expected[4] = {
            has_pass(config), true, !knob_has(config, "sharpen=none"),
            (knob_has(config, "sharpen=none") || knob_has(config, "size=render")) && !knob_has(config, "output=direct")
        };
        printf("cost log, %s's lean frames: %u frame lines (%u tier=lean), %u pass lines (%u tier=lean; with "
            "taau_moving_ms %u, taau_resolve_ms %u, taau_rcas_ms %u, taau_output_ms %u)\n", config->name, frames,
            frames_lean, passes, passes_lean, with[0], with[1], with[2], with[3]);
        assert(frames + passes == 32u && frames == frames_lean && passes == passes_lean && passes > 0u);
        assert(frames_taau == 0u);
        for (uint32_t step = 0u; step < 4u; ++step) {
            assert(with[step] == (expected[step] ? passes : 0u));
        }
        /* (Round 8's line is said once a process, by the first window.) */
        assert(which > 0u || strstr(said, "BTBH_GPU_DIAG_UPSCALE=taau_depth: FSR 3 -> ") != NULL);
        assert(strstr(said, "error:") == NULL);
        /* (No lean degrade line: one colour target.) */
        assert(strstr(said, " colour targets (") == NULL);
        if (config->knob != NULL) {
            char line[256];
            (void)snprintf(line, sizeof(line), "BTBH_GPU_DIAG_TAAU=%s: taau_depth with ", config->knob);
            assert(strstr(said, line) != NULL);
        }
        SDL_free(said);
        close_window(&smoke);
    }
    return 0;
}

/* ------------------------------------------------------------------------------------ main */

int main(void) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR,
            shader_names[index], SMOKE_SHADER_EXTENSION);
        if (!SDL_GetPathInfo(shader_paths[index], NULL)) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return SMOKE_SKIP;
        }
    }
    static const char *const round9_names[6] = {
        "production_taau_resolve.comp", "production_taau_r9_resolve_8_t1_n5_vel.comp",
        "production_taau_r9_resolve_t1_n5_mask.frag", "production_taau_r9_moving_velocity.frag",
        /* (Round 9b.) */
        "production_taau_r9_resolve_t1_n5_box_direct.frag", "production_taau_r9_rcas_linear.frag"
    };
    for (int index = 0; index < 6; ++index) {
        char path[1024];
        (void)snprintf(path, sizeof(path), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR, round9_names[index],
            SMOKE_SHADER_EXTENSION);
        if (!SDL_GetPathInfo(path, NULL)) {
            fprintf(stderr, "skipped: no Round 9 shader %s (Metal builds none)\n", path);
            return SMOKE_SKIP;
        }
    }
    static const char *const canvas_names[3] = {
        "production_canvas.vert", "production_canvas.frag", "production_canvas_textured.frag"
    };
    for (int index = 0; index < 3; ++index) {
        (void)snprintf(canvas_paths[index], sizeof(canvas_paths[index]), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR,
            canvas_names[index], SMOKE_SHADER_EXTENSION);
    }
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_UPSCALE");
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_TAAU");
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_LEAN");
    const char *cost_log = SDL_getenv("BTBH_R9_SMOKE_COST_LOG");
    const bool cost_log_mode = cost_log != NULL && cost_log[0] == '1';
    if (cost_log_mode) {
        assert(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_COST_LOG", "1", true));
        assert(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_COST_PASSES", "1", true));
    }
    const BTBHGPUDeviceDescriptor device_descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = 1,
    };
    BTBHGPUDeviceReport device_report;
    memset(&device_report, 0, sizeof(device_report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&device_descriptor, &device_report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", device_report.message);
        return SMOKE_SKIP;
    }
    int result = 0;
    if (cost_log_mode) {
        result = check_cost_log(device);
        printf("upscale r9 smoke (cost log) passed\n");
    } else {
        check_knob_lines(device);
        check_lean(device);
        check_prewarm(device);
        check_direct(device);
        check_pictures(device);
        printf("upscale r9 smoke passed\n");
    }
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_UPSCALE");
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_TAAU");
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    return result;
}
