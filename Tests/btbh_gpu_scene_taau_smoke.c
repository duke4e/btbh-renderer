/* The phone TAAU (BTBHGPUScenePost.upscale_mode BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE, since 0.27.0) in its four variants
 * (taau_flags: the silhouette pass or BTBH_GPU_SCENE_TAAU_MOVING_BOXES; the largest moving body or
 * BTBH_GPU_SCENE_TAAU_MOVING_ALL), on hidden windows of 480 x 270 rendered at 240 x 135 (50 %):
 * - check_prewarm: a prewarm with the mode's post, in a window already prewarmed for LINEAR, makes exactly the mode's
 *   resources (the resolve's pipeline of its variant alone, the history's two textures and samplers, the composite;
 *   with the silhouette pass the mask and its pipelines for the static and the skinned vertex kinds), the report says
 *   the mode, and its frames make nothing after it (the creation counters and the lazy creation log). Its scene has a
 *   moving box (a transient instance with its motion) and a skinned quad bobbing through an animation pose: the CPU
 *   finds both moving and keeps the larger body on the screen (the quad) or both; with the box standing, the quad alone;
 *   with nothing moving, none. The silhouette pass draws what is kept and marks its texels (the mask read back); the
 *   boxes come from the kept instances. Every frame reports the mode.
 * - check_largest: that pick against all on the same frames, and each body moving alone.
 * - check_bodies: a two-primitive skinned body (Tests/Fixtures/skinned-two-part.gltf as two batches of one pose) against
 *   a crowd of 12 small moving cubes whose indices x instances are 300 times the body's: the body wins, both its
 *   primitives kept (marked, or boxed) and no member of the crowd; big movers wholly behind the camera or off the screen
 *   don't count; with the body still, the crowd's nearest member alone is kept (one instance of its batch).
 * - check_near_plane: a moving box from in front of the camera to behind it gets its box clipped at the near plane, not
 *   the whole screen at every depth.
 * - check_dropped: a frame dropped before it was copied leaves no history: the next frame starts one.
 * - check_hysteresis: the body kept last frame by its pose stays kept against a box up to 1.25 times its size; a
 *   rigid body kept has none (the quad a little larger is kept at once).
 * - check_hysteresis_posed: two posed bodies, each kept against the other up to 1.25 times its size.
 * - check_unbounded: a moving body without bounds yields to a tiny moving cube; alone, it is kept (the boxes: the whole
 *   screen).
 * - check_pick_cost: v2's perf gate (2,000 moving shots, 500 moving enemies, the world bent at 1/160) and a
 *   kaiju-sized body: the body kept, no rigid instance looked at whole; the body still, an enemy kept, enemies looked
 *   at whole but no shot; each variant's pick time printed. (The bound itself against the box:
 *   Tests/btbh_gpu_taau_bound_test.c.)
 * - check_lean: the lean frame (Be The Bullet Hell v2's (f)) keeps production_model_lean_spot.frag under the mode (one
 *   colour target; no _lean_unshadowed), and its moving cube is kept (drawn by the silhouette pass, or boxed).
 * - check_fallbacks: a render into a target and a present of two clipped views run as LINEAR and say so; an unknown
 *   taau_flags bit is refused by the present and the prewarm, and by a render into a target and its prewarm; another
 *   mode ignores taau_flags (LINEAR with every bit set draws LINEAR's frames, byte for byte).
 * - check_determinism: each variant's frames (still, the striped body crossing and stopping with the quad bobbing, a
 *   pan), twice in fresh windows, byte for byte.
 * - check_pictures: a still scene converges within CONVERGED_LEVELS of what TAA at the render size can reach (the native
 *   4-sample frame at the render size, scaled LINEAR); the striped body's inside, while it moves and after it stops,
 *   against the native 4-sample frame of the same moment, stays within BODY_LEVELS (Round 9's unmasked history smeared
 *   it to 36.6 levels; Round 9b's mask 17.3).
 * BTBH_TAAU_SMOKE_COST_LOG=1 (CTest's btbh_gpu_scene_taau_smoke_cost_log; the cost log and its pass frames on): the lean
 * frames of each variant print tier=lean on every line, and their pass lines time taau_resolve, and taau_moving with the
 * silhouette pass alone. BTBH_TAAU_SMOKE_DUMP=<dir> writes the pictures as PNGs. It needs a GPU and the production
 * shaders; with no device, or no TAAU shader (Metal builds none), it is skipped (77). */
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
/* A still scene's converged frame against TAA at the render size's target: the mean over RGB at most this many levels
   (Round 9b's cheapest render-size resolve: 5.68). */
#define CONVERGED_LEVELS 8.0
/* The moving body's inside against the native 4-sample frame: at most this many levels (Round 9b: 17.27 with the mask
   and the boxes; 36.7 without them). */
#define BODY_LEVELS 24.0
#define TRAIL_LEVELS 24
#define MAX_BATCHES 16u
#define MAX_INSTANCES 32u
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
    POST_TAAU           /* the phone TAAU from 50 % */
} Post;

typedef struct Config {
    const char *name;
    Post post;
    uint8_t taau_flags;
} Config;

static const Config configs[] = {
    {"native", POST_NATIVE, 0u},
    {"linear", POST_LINEAR, 0u},
    {"silhouette_largest", POST_TAAU, 0u},
    {"silhouette_all", POST_TAAU, (uint8_t)BTBH_GPU_SCENE_TAAU_MOVING_ALL},
    {"boxes_largest", POST_TAAU, (uint8_t)BTBH_GPU_SCENE_TAAU_MOVING_BOXES},
    {"boxes_all", POST_TAAU, (uint8_t)(BTBH_GPU_SCENE_TAAU_MOVING_BOXES | BTBH_GPU_SCENE_TAAU_MOVING_ALL)},
};
#define CONFIG_COUNT (sizeof(configs) / sizeof(configs[0]))
#define NATIVE (&configs[0])
#define LINEAR (&configs[1])

static bool boxes_of(const Config *config) {
    return (config->taau_flags & BTBH_GPU_SCENE_TAAU_MOVING_BOXES) != 0u;
}

static bool all_of(const Config *config) {
    return (config->taau_flags & BTBH_GPU_SCENE_TAAU_MOVING_ALL) != 0u;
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
    MESH_CUBE,          /* a unit cube round the origin (the moving box: 30 indices; the lean frame's caster) */
    MESH_SLAB,          /* the lean frame's ground */
    MESH_STRIPED,       /* the striped unit cube (the body) */
    MESH_COUNT
} SceneMesh;

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUTexture *frame;
    /* For a composite at the render size (LINEAR and the TAAU from 50 %). */
    BTBHGPUTexture *render_frame;
    uint32_t width;
    uint32_t height;
    BTBHGPUCustomMesh *meshes[MESH_COUNT];
    /* Tests/Fixtures/skinned-quad.gltf: 6 indices. */
    BTBHGPUModel *skinned;
    BTBHGPUAnimationLibrary *animation;
    BTBHGPUAnimationPose *pose;
    /* Tests/Fixtures/skinned-two-part.gltf: two quads (material slots 1 and 2, 6 indices each) on two joints. */
    BTBHGPUModel *two_part;
    BTBHGPUAnimationLibrary *two_part_animation;
    BTBHGPUAnimationPose *two_part_pose;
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
    smoke.two_part = btbh_gpu_window_model_load(smoke.window, BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-two-part.gltf",
        &model_report);
    if (smoke.two_part == NULL) {
        fprintf(stderr, "skinned-two-part.gltf: %s\n", model_report.message);
    }
    assert(smoke.two_part != NULL);
    smoke.two_part_animation = btbh_gpu_animation_library_load(BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-two-part.gltf",
        &animation_report);
    assert(smoke.two_part_animation != NULL);
    smoke.two_part_pose = btbh_gpu_animation_pose_create(smoke.two_part_animation);
    assert(smoke.two_part_pose != NULL);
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
    btbh_gpu_animation_pose_destroy(smoke->two_part_pose);
    btbh_gpu_animation_library_destroy(smoke->two_part_animation);
    btbh_gpu_model_destroy(smoke->two_part);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

/* ------------------------------------------------------------------------------------ the scenes */

typedef struct Scene {
    SmokeCamera camera;
    float instances[MAX_INSTANCES][24];
    float motions[MAX_INSTANCES][4];
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    /* Batches, and instances (one a batch but a crowd's). */
    uint32_t count;
    uint32_t instance_count;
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

/* An instance (scaled by `scale` on each axis, at `at`, with its colour and its motion since the last frame). */
static void scene_instance(Scene *scene, const float at[3], const float scale[3], const float colour[4],
    const float motion[3]) {
    assert(scene->instance_count < MAX_INSTANCES);
    const uint32_t index = scene->instance_count;
    float *out = scene->instances[index];
    memset(out, 0, 24u * sizeof(float));
    out[0] = scale[0];
    out[5] = scale[1];
    out[10] = scale[2];
    out[12] = at[0];
    out[13] = at[1];
    out[14] = at[2];
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4u * sizeof(float));
    scene->motions[index][0] = motion != NULL ? motion[0] : 0.0f;
    scene->motions[index][1] = motion != NULL ? motion[1] : 0.0f;
    scene->motions[index][2] = motion != NULL ? motion[2] : 0.0f;
    scene->motions[index][3] = 0.0f;
    scene->instance_count += 1u;
}

/* A batch of `count` instances at `at` (count points), each scaled by `scale`. */
static void scene_add_many(Scene *scene, BTBHGPUSceneGeometryBatch batch, uint32_t count, const float (*at)[3],
    const float scale[3], const float colour[4], const float motion[3]) {
    assert(scene->count < MAX_BATCHES);
    batch.first_instance = scene->instance_count;
    batch.instance_count = count;
    for (uint32_t index = 0u; index < count; ++index) {
        scene_instance(scene, at[index], scale, colour, motion);
    }
    scene->batches[scene->count] = batch;
    scene->count += 1u;
}

static void scene_add(Scene *scene, BTBHGPUSceneGeometryBatch batch, const float at[3], float scale,
    const float colour[4], const float motion[3]) {
    const float scales[3] = {scale, scale, scale};
    scene_add_many(scene, batch, 1u, (const float (*)[3])at, scales, colour, motion);
}

/* The post of a configuration: LINEAR (at the output size, or from 50 %) or the phone TAAU with its flags. */
static BTBHGPUScenePost base_post(const Config *config) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
    post.upscale_mode = config->post == POST_TAAU ? BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE : BTBH_GPU_SCENE_UPSCALE_LINEAR;
    post.taau_flags = config->taau_flags;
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

/* The box's size in test_scene: 0 for BOX_SIZE (check_hysteresis sets it). */
static float box_size_override = 0.0f;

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
    scene->post = base_post(config);
    scene->post.temporal_reset = shot->reset ? 1u : 0u;
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    scene_add(scene, batch_of(smoke->meshes[MESH_FLOOR], true), origin, 1.0f, white, NULL);
    scene_add(scene, batch_of(smoke->meshes[MESH_WALL], true), origin, 1.0f, white, NULL);
    scene_add(scene, batch_of(smoke->meshes[MESH_LINE], true), origin, 1.0f, white, NULL);
    scene_add(scene, batch_of(smoke->meshes[MESH_BOXES], true), origin, 1.0f, white, NULL);
    if (shot->box) {
        const float size = box_size_override > 0.0f ? box_size_override : BOX_SIZE;
        const float at[3] = {shot->box_x, 0.5f * size + 0.001f, BOX_Z};
        const float warm[4] = {1.0f, 0.3f, 0.04f, 1.0f};
        const float motion[3] = {shot->box_dx, 0.0f, 0.0f};
        scene_add(scene, batch_of(smoke->meshes[shot->striped ? MESH_STRIPED : MESH_CUBE], true), at, size,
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
    if (config->post == POST_TAAU) {
        scene->post.temporal_instance_motions = &scene->motions[0][0];
        scene->post.temporal_instance_motion_count = scene->instance_count;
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
    memset(report, 0, sizeof(*report));
    return btbh_gpu_window_scene_present_instances(smoke->window, shader_paths[0], shader_paths[1], shader_paths[2],
        shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7], shader_paths[8],
        shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, render_width_of(smoke, config),
        render_height_of(smoke, config), scene->camera.view_projection, scene->camera.right, scene->camera.up,
        scene->camera.position, &scene->lighting, &scene->post, &scene->instances[0][0], scene->instance_count,
        scene->instance_count, scene->batches, scene->count, 30u, 34u, 40u, 255u, report);
}

static BTBHGPUResult prewarm_scene(SmokeWindow *smoke, const Config *config, const Scene *scene,
    BTBHGPUSceneReport *report) {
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

/* Presents (which must succeed and report the configuration's mode), copies the composite out at its own size and,
   when `read`, reads it back: `raw` keeps it at that size (the render size for LINEAR and the TAAU from 50 %, which the
   present scales); otherwise it comes back scaled to the output as the present scales it. */
static uint8_t *frame_read(SmokeWindow *smoke, const Config *config, const Shot *shot, bool read, bool raw) {
    Scene scene;
    test_scene(smoke, config, shot, &scene);
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = present_scene(smoke, config, &scene, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "present (%s): %s\n", config->name, report.message);
    }
    assert(result == BTBH_GPU_OK);
    assert(report.upscale_mode == (config->post == POST_TAAU ? (uint8_t)BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE
        : (uint8_t)BTBH_GPU_SCENE_UPSCALE_LINEAR));
    BTBHGPUTexture *target = config->post != POST_NATIVE && smoke->width == OUTPUT_WIDTH ? smoke->render_frame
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
    if (target == smoke->render_frame && !raw) {
        uint8_t *large = linear_upscale(pixels, RENDER_WIDTH, RENDER_HEIGHT);
        free(pixels);
        pixels = large;
    }
    return pixels;
}

static uint8_t *frame_pixels(SmokeWindow *smoke, const Config *config, const Shot *shot, bool read) {
    return frame_read(smoke, config, shot, read, false);
}

/* The silhouette mask after the window's last frame: the render texels it marked. */
static uint32_t mask_marked(SmokeWindow *smoke) {
    uint32_t width = 0u;
    uint32_t height = 0u;
    SDL_GPUTexture *mask = btbh_gpu_window_scene_taau_mask(smoke->window, &width, &height);
    if (mask == NULL) {
        return 0u;
    }
    uint8_t *texels = read_texture(smoke->window, mask, width, height, 1u);
    uint32_t marked = 0u;
    for (uint32_t index = 0u; index < width * height; ++index) {
        marked += texels[index] > 127u ? 1u : 0u;
    }
    free(texels);
    return marked;
}

/* The render texels the window's last frame's boxes cover (their rectangles' areas summed). */
static uint32_t box_texels(const BTBHGPUTAAUState *state) {
    double area = 0.0;
    for (uint32_t index = 0u; index < state->box_count; ++index) {
        const float *box = &state->boxes[index * 8u];
        area += (double)(box[2] - box[0]) * RENDER_WIDTH * (double)(box[3] - box[1]) * RENDER_HEIGHT;
    }
    return (uint32_t)(area + 0.5);
}

static void dump(const char *prefix, const char *name, const uint8_t *pixels) {
    const char *directory = SDL_getenv("BTBH_TAAU_SMOKE_DUMP");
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

/* The mean over RGB in 8-bit levels, away from the frame's 2-pixel border. */
static double mean_difference(const uint8_t *a, const uint8_t *b) {
    double sum = 0.0;
    uint32_t count = 0u;
    for (uint32_t y = 2u; y < OUTPUT_HEIGHT - 2u; ++y) {
        for (uint32_t x = 2u; x < OUTPUT_WIDTH - 2u; ++x) {
            const uint32_t index = y * OUTPUT_WIDTH + x;
            for (int channel = 0; channel < 3; ++channel) {
                sum += (double)channel_difference(a, b, index, channel);
            }
            count += 1u;
        }
    }
    return sum / (3.0 * (double)count);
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

/* ------------------------------------------------------------------------------------ stdout, captured */

typedef struct Capture {
    int saved;
    char path[1024];
} Capture;

static Capture capture_begin(void) {
    Capture capture;
    memset(&capture, 0, sizeof(capture));
    (void)snprintf(capture.path, sizeof(capture.path), "%s/../btbh_taau_smoke_stdout.txt", BTBH_GPU_SMOKE_SHADER_DIR);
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
   pipelines how many name `_lean_spot`, `_lean_unshadowed` and the silhouette pass's shader (named may be NULL). */
static uint32_t lazy_take(BTBHGPUWindow *window, uint32_t named[3]) {
    static BTBHGPULazyCreationEntry entries[BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY];
    static const char *const needles[3] = {
        "production_model_lean_spot.frag", "production_model_lean_unshadowed.frag", "production_taau_silhouette.frag"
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

/* Each variant's prewarm makes exactly its resources, in a window already prewarmed for LINEAR (so the rest is made):
   the resolve's pipeline of its variant, the history's two textures, its two samplers and the composite, and with the
   silhouette pass the mask and its two pipelines (the static and the skinned vertex kinds). Its frames make nothing
   after it, and the CPU keeps what the variant says. */
static void check_prewarm(BTBHGPUDevice *device) {
    for (uint32_t which = 0u; which < CONFIG_COUNT; ++which) {
        const Config *config = &configs[which];
        if (config->post != POST_TAAU) {
            continue;
        }
        const bool boxes = boxes_of(config);
        const bool all = all_of(config);
        SmokeWindow smoke = open_window(device, "BTBH TAAU smoke (prewarm)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        const Shot moving = {0.0f, true, -1.0f, 0.05f, true, false, true, 0.0f};
        Scene scene;
        test_scene(&smoke, LINEAR, &moving, &scene);
        BTBHGPUSceneReport report;
        assert(prewarm_scene(&smoke, LINEAR, &scene, &report) == BTBH_GPU_OK);
        assert(report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_LINEAR);
        const uint32_t linear_made = report.prewarm_created_count;
        BTBHGPUTAAUState state;
        btbh_gpu_window_scene_taau_state(smoke.window, &state);
        assert(!state.resolve_made[0] && !state.resolve_made[1] && state.silhouette_kinds == 0u &&
            state.history_width == 0u && state.composite_width == 0u && state.mask_width == 0u);
        test_scene(&smoke, config, &moving, &scene);
        const BTBHGPUResult result = prewarm_scene(&smoke, config, &scene, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "prewarm (%s): %s\n", config->name, report.message);
        }
        assert(result == BTBH_GPU_OK);
        assert(report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE);
        const uint32_t prewarmed = report.prewarm_created_count;
        btbh_gpu_window_scene_taau_state(smoke.window, &state);
        printf("prewarm, %s: LINEAR's prewarm made %u objects, then the mode's %u: the resolves made %d (mask) %d "
            "(boxes), silhouette pipelines by kind 0x%x, history %u x %u, composite %u x %u, mask %u x %u\n",
            config->name, linear_made, prewarmed, state.resolve_made[0] ? 1 : 0, state.resolve_made[1] ? 1 : 0,
            state.silhouette_kinds, state.history_width, state.history_height, state.composite_width,
            state.composite_height, state.mask_width, state.mask_height);
        /* (The resolve's pipeline, 2 history textures, 2 samplers, the composite; the mask and 2 silhouette pipelines.) */
        assert(prewarmed == (boxes ? 6u : 9u));
        assert(state.resolve_made[0] == !boxes && state.resolve_made[1] == boxes);
        assert(state.silhouette_kinds == (boxes ? 0u : 3u));
        assert(state.history_width == RENDER_WIDTH && state.history_height == RENDER_HEIGHT);
        assert(state.composite_width == RENDER_WIDTH && state.composite_height == RENDER_HEIGHT);
        assert(boxes ? state.mask_width == 0u : (state.mask_width == RENDER_WIDTH && state.mask_height == RENDER_HEIGHT));
        /* A second prewarm with the same post covers nothing new. */
        assert(prewarm_scene(&smoke, config, &scene, &report) == BTBH_GPU_OK && report.prewarm_created_count == 0u);
        (void)lazy_take(smoke.window, NULL);
        const BTBHGPUCreationStats before = creation_stats();
        /* Both moving (the box at 0.05 units a frame, the quad's pose), then the box standing and the quad moving, then
           nothing moving. */
        uint8_t *last = NULL;
        BTBHGPUTAAUState both;
        BTBHGPUTAAUState quad;
        BTBHGPUTAAUState still;
        SDL_zero(both);
        SDL_zero(quad);
        SDL_zero(still);
        uint32_t marked_both = 0u;
        uint32_t marked_quad = 0u;
        uint32_t marked_still = 0u;
        for (uint32_t frame = 0u; frame < 10u; ++frame) {
            Shot shot = {0.0f, true, -1.0f + 0.05f * (float)frame, 0.05f, frame == 0u, false, true, 0.1f * (float)frame};
            if (frame >= 6u) {
                shot.box_x = -0.7f;
                shot.box_dx = 0.0f;
            }
            if (frame >= 8u) {
                shot.skin_time = 0.5f;
            }
            uint8_t *pixels = frame_pixels(&smoke, config, &shot, frame == 5u);
            if (pixels != NULL) {
                free(last);
                last = pixels;
            }
            if (frame == 4u) {
                btbh_gpu_window_scene_taau_state(smoke.window, &both);
                marked_both = boxes ? box_texels(&both) : mask_marked(&smoke);
            } else if (frame == 7u) {
                btbh_gpu_window_scene_taau_state(smoke.window, &quad);
                marked_quad = boxes ? box_texels(&quad) : mask_marked(&smoke);
            } else if (frame == 9u) {
                btbh_gpu_window_scene_taau_state(smoke.window, &still);
                marked_still = boxes ? box_texels(&still) : mask_marked(&smoke);
            }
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
        printf("prewarm, %s: 10 frames after it made %llu (lazy log: %u); light %u, dark %u texels; box and quad moving: "
            "%u moving, %u kept, %u silhouette draws, %u boxes from %u instances, %u render texels %s; the quad alone: "
            "%u, %u, %u, %u from %u, %u; nothing moving: %u, %u, %u, %u from %u, %u\n", config->name,
            (unsigned long long)made, logged, light, dark, both.moving_geometries, both.kept_geometries,
            both.silhouette_draws, both.box_count, both.box_sources, marked_both, boxes ? "in the boxes" : "marked",
            quad.moving_geometries, quad.kept_geometries, quad.silhouette_draws, quad.box_count, quad.box_sources,
            marked_quad, still.moving_geometries, still.kept_geometries, still.silhouette_draws, still.box_count,
            still.box_sources, marked_still);
        assert(made == 0u && logged == 0u);
        assert(light > PIXELS / 10u && dark > PIXELS / 10u);
        assert(both.ran && quad.ran && still.ran);
        /* Both found moving; kept: both, or the larger body on the screen (the quad: 1.2 units square against the box's
           0.7-unit cube). */
        assert(both.moving_geometries == 2u && both.kept_geometries == (all ? 2u : 1u));
        assert(both.moving_bodies == (all ? 0u : 2u) && quad.moving_bodies == (all ? 0u : 1u));
        assert(quad.moving_geometries == 1u && quad.kept_geometries == 1u);
        assert(still.moving_geometries == 0u && still.kept_geometries == 0u && marked_still == 0u);
        if (boxes) {
            assert(both.silhouette_draws == 0u && both.box_sources == (all ? 2u : 1u) && both.box_count >= 1u);
            assert(quad.box_sources == 1u && still.box_count == 0u);
        } else {
            assert(both.silhouette_draws == (all ? 2u : 1u) && quad.silhouette_draws == 1u &&
                still.silhouette_draws == 0u && both.box_count == 0u);
        }
        assert(marked_both > 20u && marked_quad > 20u);
        if (all) {
            assert(marked_both > marked_quad);
        }
        free(last);
        close_window(&smoke);
    }
}

/* The largest pick against all, on the same frames: with both moving, the largest keeps the larger body on the screen
   (the quad, 1.2 units square, against the box's 0.7-unit cube), its texels as when it moves alone; all keeps both. The
   quad alone moving (the box standing) and the box alone moving (the quad's pose still) are kept by both, the same
   texels. */
static void check_largest(BTBHGPUDevice *device) {
    for (uint32_t boxes = 0u; boxes < 2u; ++boxes) {
        uint32_t marked[2] = {0u, 0u};
        uint32_t marked_quad_alone[2] = {0u, 0u};
        uint32_t marked_box_alone[2] = {0u, 0u};
        float area = 0.0f;
        for (uint32_t all = 0u; all < 2u; ++all) {
            const Config config = {all ? "all" : "largest", POST_TAAU,
                (uint8_t)((boxes ? BTBH_GPU_SCENE_TAAU_MOVING_BOXES : 0u) | (all ? BTBH_GPU_SCENE_TAAU_MOVING_ALL : 0u))};
            SmokeWindow smoke = open_window(device, "BTBH TAAU smoke (largest)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
            BTBHGPUTAAUState state;
            for (uint32_t frame = 0u; frame < 3u; ++frame) {
                const Shot shot = {0.0f, true, -1.0f + 0.05f * (float)frame, 0.05f, frame == 0u, false, true,
                    0.1f * (float)frame};
                free(frame_pixels(&smoke, &config, &shot, false));
            }
            btbh_gpu_window_scene_taau_state(smoke.window, &state);
            marked[all] = boxes ? box_texels(&state) : mask_marked(&smoke);
            assert(state.moving_geometries == 2u && state.kept_geometries == (all ? 2u : 1u));
            if (!all) {
                assert(state.moving_bodies == 2u && state.kept_area > 0.0f);
                area = state.kept_area;
            }
            const Shot quad_alone = {0.0f, true, -0.9f, 0.0f, false, false, true, 0.3f};
            free(frame_pixels(&smoke, &config, &quad_alone, false));
            btbh_gpu_window_scene_taau_state(smoke.window, &state);
            assert(state.moving_geometries == 1u && state.kept_geometries == 1u);
            marked_quad_alone[all] = boxes ? box_texels(&state) : mask_marked(&smoke);
            const Shot box_alone = {0.0f, true, -0.85f, 0.05f, false, false, true, 0.3f};
            free(frame_pixels(&smoke, &config, &box_alone, false));
            btbh_gpu_window_scene_taau_state(smoke.window, &state);
            assert(state.moving_geometries == 1u && state.kept_geometries == 1u);
            marked_box_alone[all] = boxes ? box_texels(&state) : mask_marked(&smoke);
            close_window(&smoke);
        }
        printf("largest, %s: box and quad moving, the largest body alone %u render texels (its box %.0f), all %u; the "
            "quad alone moving: %u and %u; the box alone moving: %u and %u\n", boxes ? "boxes" : "silhouette",
            marked[0], (double)area, marked[1], marked_quad_alone[0], marked_quad_alone[1], marked_box_alone[0],
            marked_box_alone[1]);
        assert(marked[0] > 20u && marked[1] > marked[0]);
        assert(marked_quad_alone[0] == marked_quad_alone[1] && marked_box_alone[0] == marked_box_alone[1]);
        assert(marked_quad_alone[0] > marked_box_alone[0]);
        /* The largest is the quad: its texels as when it moves alone (its pose a frame on). */
        assert(marked[0] <= marked_quad_alone[0] + marked_quad_alone[0] / 4u &&
            marked_quad_alone[0] <= marked[0] + marked[0] / 4u);
    }
}

/* A point's render texel under a camera (false behind it or off the render). */
static bool render_texel(const SmokeCamera *camera, const float point[3], uint32_t *x, uint32_t *y) {
    const float *m = camera->view_projection;
    const float clip_x = m[0] * point[0] + m[4] * point[1] + m[8] * point[2] + m[12];
    const float clip_y = m[1] * point[0] + m[5] * point[1] + m[9] * point[2] + m[13];
    const float clip_w = m[3] * point[0] + m[7] * point[1] + m[11] * point[2] + m[15];
    if (!(clip_w > 1e-4f)) {
        return false;
    }
    const float u = clip_x / clip_w * 0.5f + 0.5f;
    const float v = 0.5f - clip_y / clip_w * 0.5f;
    if (!(u >= 0.0f && u < 1.0f && v >= 0.0f && v < 1.0f)) {
        return false;
    }
    *x = (uint32_t)(u * (float)RENDER_WIDTH);
    *y = (uint32_t)(v * (float)RENDER_HEIGHT);
    return true;
}

/* The marked texels of `mask` in the 5 x 5 round a texel. */
static uint32_t marked_round(const uint8_t *mask, uint32_t x, uint32_t y) {
    uint32_t marked = 0u;
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            const int px = (int)x + dx;
            const int py = (int)y + dy;
            if (px >= 0 && py >= 0 && px < (int)RENDER_WIDTH && py < (int)RENDER_HEIGHT) {
                marked += mask[(uint32_t)py * RENDER_WIDTH + (uint32_t)px] > 127u ? 1u : 0u;
            }
        }
    }
    return marked;
}

/* Whether one of the window's last boxes holds a render texel. */
static bool boxed(const BTBHGPUTAAUState *state, uint32_t x, uint32_t y) {
    const float u = ((float)x + 0.5f) / (float)RENDER_WIDTH;
    const float v = ((float)y + 0.5f) / (float)RENDER_HEIGHT;
    for (uint32_t index = 0u; index < state->box_count; ++index) {
        const float *box = &state->boxes[index * 8u];
        if (u >= box[0] && u <= box[2] && v >= box[1] && v <= box[3]) {
            return true;
        }
    }
    return false;
}

/* The bodies scene: the floor and the wall; the two-part body (Tests/Fixtures/skinned-two-part.gltf, its two quads two
   batches of one pose and one transform) at BODY_AT, its pose at `body_time`; a crowd of CROWD small striped cubes
   (300 indices each, one batch) moving right by `crowd_dx`; with `away`, a striped cube 3 units across behind the
   camera and one far off to the left, both moving. */
#define CROWD 12u
#define CROWD_SIZE 0.15f
static const float BODY_AT[3] = {-1.5f, 0.05f, 1.0f};

static float crowd_x(uint32_t index, float shift) {
    return 0.5f + 0.2f * (float)index + shift;
}

/* (With `near_member`, the crowd's NEAR_MEMBER floats 2 units nearer the camera: the largest member on the screen.) */
#define NEAR_MEMBER 7u
#define NEAR_Y 1.0f
#define NEAR_Z 4.0f

static void bodies_scene(SmokeWindow *smoke, const Config *config, float body_time, float crowd_shift, float crowd_dx,
    bool away, bool near_member, bool reset, Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    scene->camera = scene_camera(0.0f);
    scene->lighting.ambient_red = 1.0f;
    scene->lighting.ambient_green = 1.0f;
    scene->lighting.ambient_blue = 1.0f;
    scene->lighting.ambient_energy = 0.4f;
    scene->lighting.spot_range = 8.0f;
    scene->lighting.spot_falloff = 1.0f;
    scene->lighting.spot_inner_cutoff = 1.0f;
    scene->post = base_post(config);
    scene->post.temporal_reset = reset ? 1u : 0u;
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    scene_add(scene, batch_of(smoke->meshes[MESH_FLOOR], true), origin, 1.0f, white, NULL);
    scene_add(scene, batch_of(smoke->meshes[MESH_WALL], true), origin, 1.0f, white, NULL);
    const uint32_t index = 0u;
    const float weight = 1.0f;
    assert(btbh_gpu_animation_pose_set_samples(smoke->two_part_pose, &index, &body_time, &weight, 1u) != 0u);
    const float teal[4] = {0.2f, 0.8f, 0.75f, 1.0f};
    /* (A glTF material's slot is its index + 1: slot 0 is the default material's.) */
    for (int32_t slot = 1; slot <= 2; ++slot) {
        BTBHGPUSceneGeometryBatch part = batch_of(NULL, true);
        part.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
        part.custom_mesh = NULL;
        part.model = smoke->two_part;
        part.material_slot = slot;
        part.animation_library = smoke->two_part_animation;
        part.animation_pose = smoke->two_part_pose;
        part.animation_index = 0u;
        part.animation_time = body_time;
        scene_add(scene, part, BODY_AT, 1.0f, teal, NULL);
    }
    float crowd[CROWD][3];
    for (uint32_t member = 0u; member < CROWD; ++member) {
        crowd[member][0] = crowd_x(member, crowd_shift);
        const bool near = near_member && member == NEAR_MEMBER;
        crowd[member][1] = near ? NEAR_Y : 0.5f * CROWD_SIZE + 0.001f;
        crowd[member][2] = near ? NEAR_Z : 2.0f;
    }
    const float crowd_scale[3] = {CROWD_SIZE, CROWD_SIZE, CROWD_SIZE};
    const float crowd_motion[3] = {crowd_dx, 0.0f, 0.0f};
    scene_add_many(scene, batch_of(smoke->meshes[MESH_STRIPED], true), CROWD, (const float (*)[3])crowd, crowd_scale,
        white, crowd_motion);
    if (away) {
        const float behind[3] = {0.0f, 2.0f, 11.0f};
        const float left[3] = {-60.0f, 1.0f, 0.0f};
        const float away_motion[3] = {0.1f, 0.0f, 0.0f};
        scene_add(scene, batch_of(smoke->meshes[MESH_STRIPED], true), behind, 3.0f, white, away_motion);
        scene_add(scene, batch_of(smoke->meshes[MESH_STRIPED], true), left, 3.0f, white, away_motion);
    }
    scene->post.temporal_instance_motions = &scene->motions[0][0];
    scene->post.temporal_instance_motion_count = scene->instance_count;
}

/* A multi-primitive body against a crowd heavier by the old measure (indices x instances: 12 small cubes of 300 indices,
   3600, against the body's two quads, 12): with the largest pick the body wins, every one of its primitives kept (both
   silhouette draws marking both quads, or both boxed) and no member of the crowd, which isn't even looked at (each
   cube's bound can't beat the body); two big movers wholly behind the camera and wholly off the screen don't count at
   all. With all, the crowd is kept too. Then, the body's pose still, the largest pick keeps the crowd's member nearest
   the camera alone (its batch's one instance drawn, or boxed). */
static void check_bodies(BTBHGPUDevice *device) {
    const uint32_t body_indices = 12u;
    const uint32_t crowd_indices = CROWD * 300u;
    assert(crowd_indices > body_indices);
    for (uint32_t which = 0u; which < CONFIG_COUNT; ++which) {
        const Config *config = &configs[which];
        if (config->post != POST_TAAU) {
            continue;
        }
        const bool boxes = boxes_of(config);
        const bool all = all_of(config);
        SmokeWindow smoke = open_window(device, "BTBH TAAU smoke (bodies)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        Scene scene;
        BTBHGPUSceneReport report;
        for (uint32_t frame = 0u; frame < 3u; ++frame) {
            bodies_scene(&smoke, config, 0.1f * (float)frame, 0.05f * (float)frame, frame == 0u ? 0.0f : 0.05f, true,
                false, frame == 0u, &scene);
            const BTBHGPUResult result = present_scene(&smoke, config, &scene, &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "bodies present (%s): %s\n", config->name, report.message);
            }
            assert(result == BTBH_GPU_OK && report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE);
            BTBHGPUTextureReport copied;
            assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, smoke.render_frame, &copied) == BTBH_GPU_OK);
        }
        BTBHGPUTAAUState state;
        btbh_gpu_window_scene_taau_state(smoke.window, &state);
        uint8_t *mask = NULL;
        if (!boxes) {
            uint32_t width = 0u;
            uint32_t height = 0u;
            SDL_GPUTexture *texture = btbh_gpu_window_scene_taau_mask(smoke.window, &width, &height);
            assert(texture != NULL && width == RENDER_WIDTH && height == RENDER_HEIGHT);
            mask = read_texture(smoke.window, texture, width, height, 1u);
        }
        /* The body's two quads at their middles (the left one 0.1 up at the pose's 0.2 s, the right one 0.1 down), and
           the crowd's cubes. */
        const float parts[2][3] = {
            {BODY_AT[0] - 0.6f, BODY_AT[1] + 0.5f + 0.1f, BODY_AT[2]},
            {BODY_AT[0] + 0.6f, BODY_AT[1] + 0.5f - 0.1f, BODY_AT[2]},
        };
        uint32_t parts_kept = 0u;
        for (uint32_t part = 0u; part < 2u; ++part) {
            uint32_t x = 0u;
            uint32_t y = 0u;
            assert(render_texel(&scene.camera, parts[part], &x, &y));
            parts_kept += (boxes ? boxed(&state, x, y) : marked_round(mask, x, y) >= 20u) ? 1u : 0u;
        }
        uint32_t crowd_kept = 0u;
        for (uint32_t member = 0u; member < CROWD; ++member) {
            const float centre[3] = {crowd_x(member, 0.1f), 0.5f * CROWD_SIZE, 2.0f};
            uint32_t x = 0u;
            uint32_t y = 0u;
            assert(render_texel(&scene.camera, centre, &x, &y));
            crowd_kept += (boxes ? boxed(&state, x, y) : marked_round(mask, x, y) > 0u) ? 1u : 0u;
        }
        printf("bodies, %s: %u geometries moving in %u bodies, %u kept (%.0f render texels of box), %u silhouette "
            "draws, %u boxes from %u instances; the body's parts kept %u of 2, the crowd's members %u of %u; the pick "
            "%.1f us\n", config->name, state.moving_geometries, state.moving_bodies, state.kept_geometries,
            (double)state.kept_area, state.silhouette_draws, state.box_count, state.box_sources, parts_kept,
            crowd_kept, CROWD, (double)state.pick_nanoseconds / 1000.0);
        /* (The two away: not moving at all, as the pick sees them; with the largest body, nor the crowd, bounded and
           skipped.) */
        assert(state.moving_geometries == (all ? 3u : 2u));
        assert(parts_kept == 2u);
        if (all) {
            assert(state.kept_geometries == 3u && state.moving_bodies == 0u && crowd_kept == CROWD);
        } else {
            assert(state.moving_bodies == 1u && state.kept_geometries == 2u && crowd_kept == 0u);
            assert(boxes ? state.box_sources == 2u : state.silhouette_draws == 2u);
        }
        free(mask);
        mask = NULL;
        if (!all) {
            /* The body's pose still and the crowd moving, its member NEAR_MEMBER nearer the camera than the rest: that
               member alone is kept, drawn as its batch's one instance (or boxed), and no other member. */
            for (uint32_t frame = 3u; frame < 5u; ++frame) {
                bodies_scene(&smoke, config, 0.2f, 0.05f * (float)frame, 0.05f, true, true, false, &scene);
                assert(present_scene(&smoke, config, &scene, &report) == BTBH_GPU_OK);
                BTBHGPUTextureReport copied;
                assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, smoke.render_frame, &copied) ==
                    BTBH_GPU_OK);
            }
            btbh_gpu_window_scene_taau_state(smoke.window, &state);
            if (!boxes) {
                uint32_t width = 0u;
                uint32_t height = 0u;
                SDL_GPUTexture *texture = btbh_gpu_window_scene_taau_mask(smoke.window, &width, &height);
                mask = read_texture(smoke.window, texture, width, height, 1u);
            }
            const float near_centre[3] = {crowd_x(NEAR_MEMBER, 0.2f), NEAR_Y, NEAR_Z};
            const float first_centre[3] = {crowd_x(0u, 0.2f), 0.5f * CROWD_SIZE, 2.0f};
            uint32_t x = 0u;
            uint32_t y = 0u;
            assert(render_texel(&scene.camera, near_centre, &x, &y));
            const uint32_t near_marked = boxes ? (boxed(&state, x, y) ? 25u : 0u) : marked_round(mask, x, y);
            assert(render_texel(&scene.camera, first_centre, &x, &y));
            const uint32_t first_marked = boxes ? (boxed(&state, x, y) ? 25u : 0u) : marked_round(mask, x, y);
            printf("bodies, %s, the crowd alone moving: %u geometries moving in %u bodies, %u kept, %u silhouette "
                "draws, %u boxes from %u instances; texels marked or boxed round the nearest member %u of 25, round the "
                "first %u\n", config->name, state.moving_geometries, state.moving_bodies, state.kept_geometries,
                state.silhouette_draws, state.box_count, state.box_sources, near_marked, first_marked);
            /* (The members looked at: those whose bound could still beat the largest so far.) */
            assert(state.moving_geometries == 1u && state.moving_bodies >= 1u && state.moving_bodies <= CROWD &&
                state.kept_geometries == 1u);
            assert(boxes ? state.box_sources == 1u : state.silhouette_draws == 1u);
            assert(near_marked >= 10u && first_marked == 0u);
            free(mask);
        }
        close_window(&smoke);
    }
}

/* A moving box from in front of the camera to behind it, on the screen's right: its box is clipped at the near plane
   (its left edge where its far corners are, its depth below 1), not the whole screen at every depth. */
static void check_near_plane(BTBHGPUDevice *device) {
    for (uint32_t which = 0u; which < CONFIG_COUNT; ++which) {
        const Config *config = &configs[which];
        if (config->post != POST_TAAU || !boxes_of(config)) {
            continue;
        }
        SmokeWindow smoke = open_window(device, "BTBH TAAU smoke (near plane)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        BTBHGPUTAAUState state;
        for (uint32_t frame = 0u; frame < 2u; ++frame) {
            Scene scene;
            memset(&scene, 0, sizeof(scene));
            scene.camera = scene_camera(0.0f);
            scene.lighting.ambient_red = 1.0f;
            scene.lighting.ambient_green = 1.0f;
            scene.lighting.ambient_blue = 1.0f;
            scene.lighting.ambient_energy = 0.4f;
            scene.lighting.spot_range = 8.0f;
            scene.lighting.spot_falloff = 1.0f;
            scene.lighting.spot_inner_cutoff = 1.0f;
            scene.post = base_post(config);
            scene.post.temporal_reset = frame == 0u ? 1u : 0u;
            const float origin[3] = {0.0f, 0.0f, 0.0f};
            const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
            scene_add(&scene, batch_of(smoke.meshes[MESH_FLOOR], true), origin, 1.0f, white, NULL);
            /* x 0.6 to 3.0, y 0.5 to 2.5, z 4 to 9 (the camera at z 7.5). */
            const float at[3] = {1.8f + 0.05f * (float)frame, 1.5f, 6.5f};
            const float scale[3] = {2.4f, 2.0f, 5.0f};
            const float motion[3] = {frame == 0u ? 0.0f : 0.05f, 0.0f, 0.0f};
            const float warm[4] = {1.0f, 0.3f, 0.04f, 1.0f};
            scene_add_many(&scene, batch_of(smoke.meshes[MESH_CUBE], true), 1u, (const float (*)[3])at, scale, warm,
                motion);
            scene.post.temporal_instance_motions = &scene.motions[0][0];
            scene.post.temporal_instance_motion_count = scene.instance_count;
            BTBHGPUSceneReport report;
            const BTBHGPUResult result = present_scene(&smoke, config, &scene, &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "near plane present (%s): %s\n", config->name, report.message);
            }
            assert(result == BTBH_GPU_OK);
            BTBHGPUTextureReport copied;
            assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, smoke.render_frame, &copied) == BTBH_GPU_OK);
        }
        btbh_gpu_window_scene_taau_state(smoke.window, &state);
        printf("near plane, %s: %u moving, %u boxes; the box u %.3f to %.3f, v %.3f to %.3f, depth %.4f to %.4f\n",
            config->name, state.moving_geometries, state.box_count, (double)state.boxes[0], (double)state.boxes[2],
            (double)state.boxes[1], (double)state.boxes[3], (double)state.boxes[4], (double)state.boxes[5]);
        assert(state.moving_geometries == 1u && state.box_count == 1u);
        /* (Its far corners at u 0.60 and 0.61; the whole screen at every depth would be 0 to 1.) */
        assert(state.boxes[0] > 0.45f && state.boxes[2] == 1.0f);
        assert(state.boxes[4] == 0.0f && state.boxes[5] < 0.99f);
        close_window(&smoke);
    }
}

/* A dropped frame (presented, then refused by the next present before it was copied) leaves no history: the next frame
   starts one (its resolve doesn't blend), as a frame after a reset; the frame after it continues. */
static void check_dropped(BTBHGPUDevice *device) {
    const Config *config = &configs[2];
    SmokeWindow smoke = open_window(device, "BTBH TAAU smoke (dropped)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
    BTBHGPUTAAUState state;
    bool continued[4] = {false, false, false, false};
    for (uint32_t frame = 0u; frame < 3u; ++frame) {
        const Shot shot = {0.0f, true, -1.0f + 0.05f * (float)frame, 0.05f, frame == 0u, false, true,
            0.1f * (float)frame};
        free(frame_pixels(&smoke, config, &shot, false));
    }
    btbh_gpu_window_scene_taau_state(smoke.window, &state);
    continued[0] = state.continued;
    /* Frame 3 presented, never copied; frame 4 refused, which drops it. */
    Scene scene;
    BTBHGPUSceneReport report;
    const Shot dropped = {0.0f, true, -0.85f, 0.05f, false, false, true, 0.3f};
    test_scene(&smoke, config, &dropped, &scene);
    assert(present_scene(&smoke, config, &scene, &report) == BTBH_GPU_OK);
    btbh_gpu_window_scene_taau_state(smoke.window, &state);
    continued[1] = state.continued;
    const Shot refused = {0.0f, true, -0.8f, 0.05f, false, false, true, 0.4f};
    test_scene(&smoke, config, &refused, &scene);
    assert(present_scene(&smoke, config, &scene, &report) == BTBH_GPU_INVALID_ARGUMENT);
    for (uint32_t frame = 0u; frame < 2u; ++frame) {
        const Shot shot = {0.0f, true, -0.75f + 0.05f * (float)frame, 0.05f, false, false, true,
            0.5f + 0.1f * (float)frame};
        free(frame_pixels(&smoke, config, &shot, false));
        btbh_gpu_window_scene_taau_state(smoke.window, &state);
        continued[2u + frame] = state.continued;
    }
    printf("dropped: the resolve blended the history %d before, %d on the dropped frame, %d on the frame after it, "
        "%d on the next\n", continued[0] ? 1 : 0, continued[1] ? 1 : 0, continued[2] ? 1 : 0, continued[3] ? 1 : 0);
    assert(continued[0] && continued[1] && !continued[2] && continued[3]);
    close_window(&smoke);
}

/* Whether the window's last frame kept the texel at a world point: marked in its mask, or in one of its boxes. */
static bool kept_at(SmokeWindow *smoke, bool boxes, const BTBHGPUTAAUState *state, const SmokeCamera *camera,
    const float point[3]) {
    uint32_t x = 0u;
    uint32_t y = 0u;
    assert(render_texel(camera, point, &x, &y));
    if (boxes) {
        return boxed(state, x, y);
    }
    uint32_t width = 0u;
    uint32_t height = 0u;
    SDL_GPUTexture *texture = btbh_gpu_window_scene_taau_mask(smoke->window, &width, &height);
    assert(texture != NULL);
    uint8_t *mask = read_texture(smoke->window, texture, width, height, 1u);
    const bool marked = marked_round(mask, x, y) >= 10u;
    free(mask);
    return marked;
}

/* The largest pick's hysteresis against a rigid body: the body kept last frame by its pose (the skinned quad) stays
   kept while a moving box covers more texels than it but less than BTBH_GPU_SCENE_TAAU_HYSTERESIS (1.25) times as many
   (a fresh window, with no body kept before, keeps that box); a box clearly larger is kept instead; and a rigid body
   has no hysteresis: kept, then shrunk to a little under the quad (more than 1 / 1.25 of it, measured with the quad
   still), the quad is kept at once. */
#define SMALL_BOX 0.5f
#define MID_BOX 0.86f
#define BIG_BOX 1.2f
#define UNDER_BOX 0.8f

static void check_hysteresis(BTBHGPUDevice *device) {
    for (uint32_t which = 0u; which < CONFIG_COUNT; ++which) {
        const Config *config = &configs[which];
        if (config->post != POST_TAAU || all_of(config)) {
            continue;
        }
        const bool boxes = boxes_of(config);
        SmokeWindow smoke = open_window(device, "BTBH TAAU smoke (hysteresis)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        SmokeWindow fresh = open_window(device, "BTBH TAAU smoke (hysteresis, fresh)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        const SmokeCamera camera = scene_camera(0.0f);
        BTBHGPUTAAUState state;
        /* frame: box size, then (in the kept window) which is kept. */
        const float sizes[7] = {SMALL_BOX, SMALL_BOX, SMALL_BOX, MID_BOX, BIG_BOX, UNDER_BOX, SMALL_BOX};
        bool quad_kept[7];
        bool box_kept[7];
        float areas[7];
        for (uint32_t frame = 0u; frame < 7u; ++frame) {
            const float box_x = -1.0f + 0.05f * (float)frame;
            const float skin_time = 0.1f * (float)frame;
            const Shot shot = {0.0f, true, box_x, 0.05f, frame == 0u, false, true, skin_time};
            box_size_override = sizes[frame];
            free(frame_pixels(&smoke, config, &shot, false));
            btbh_gpu_window_scene_taau_state(smoke.window, &state);
            const float quad_centre[3] = {-2.0f, 0.05f + 1.2f * (0.5f + 0.5f * skin_time), 1.0f};
            const float box_centre[3] = {box_x, 0.5f * sizes[frame], BOX_Z};
            quad_kept[frame] = kept_at(&smoke, boxes, &state, &camera, quad_centre);
            box_kept[frame] = kept_at(&smoke, boxes, &state, &camera, box_centre);
            areas[frame] = state.kept_area;
        }
        /* The fresh window: the mid box with the quad moving, no body kept before (the box wins its first frame, when
           the quad's pose has no previous one to move from). */
        float fresh_box_area = 0.0f;
        bool fresh_box_kept = false;
        bool fresh_quad_kept = true;
        for (uint32_t frame = 2u; frame < 4u; ++frame) {
            const float box_x = -1.0f + 0.05f * (float)frame;
            const float skin_time = 0.1f * (float)frame;
            const Shot shot = {0.0f, true, box_x, 0.05f, frame == 2u, false, true, skin_time};
            box_size_override = MID_BOX;
            free(frame_pixels(&fresh, config, &shot, false));
            btbh_gpu_window_scene_taau_state(fresh.window, &state);
            const float quad_centre[3] = {-2.0f, 0.05f + 1.2f * (0.5f + 0.5f * skin_time), 1.0f};
            const float box_centre[3] = {box_x, 0.5f * MID_BOX, BOX_Z};
            fresh_box_kept = kept_at(&fresh, boxes, &state, &camera, box_centre);
            fresh_quad_kept = kept_at(&fresh, boxes, &state, &camera, quad_centre);
            fresh_box_area = state.kept_area;
        }
        /* The box under the quad, alone moving (the quad's pose still): its texels. */
        SmokeWindow under = open_window(device, "BTBH TAAU smoke (hysteresis, under)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        float under_area = 0.0f;
        for (uint32_t frame = 4u; frame < 6u; ++frame) {
            const Shot shot = {0.0f, true, -1.0f + 0.05f * (float)frame, 0.05f, frame == 4u, false, true, 0.5f};
            box_size_override = UNDER_BOX;
            free(frame_pixels(&under, config, &shot, false));
            btbh_gpu_window_scene_taau_state(under.window, &state);
            under_area = state.kept_area;
        }
        close_window(&under);
        box_size_override = 0.0f;
        printf("hysteresis, %s: kept (quad/box) by frame:", config->name);
        for (uint32_t frame = 0u; frame < 7u; ++frame) {
            printf(" %s%s %.0f", quad_kept[frame] ? "Q" : "-", box_kept[frame] ? "B" : "-", (double)areas[frame]);
        }
        printf("; a fresh window keeps the mid box (%.0f texels, %.2f times the quad's %.0f): %d; the box under it "
            "covers %.0f, %.2f of the quad's %.0f\n", (double)fresh_box_area, (double)(fresh_box_area / areas[3]),
            (double)areas[3], fresh_box_kept ? 1 : 0, (double)under_area, (double)(under_area / areas[5]),
            (double)areas[5]);
        /* (Frame 0: the quad's pose has no previous one to move from; the small box alone moves.) */
        assert(box_kept[0] && !quad_kept[0]);
        for (uint32_t frame = 1u; frame < 3u; ++frame) {
            assert(quad_kept[frame] && !box_kept[frame]);
        }
        /* The mid box larger than the quad, but under 1.25 times: the quad stays. */
        assert(fresh_box_kept && !fresh_quad_kept);
        assert(fresh_box_area > areas[3] && fresh_box_area < 1.25f * areas[3]);
        assert(quad_kept[3] && !box_kept[3]);
        /* The big box: kept; shrunk under the quad, though over 1 / 1.25 of it: the quad at once (no hysteresis for a
           rigid body); the small one: the quad. */
        assert(box_kept[4] && !quad_kept[4]);
        assert(under_area < areas[5] && 1.25f * under_area > areas[5]);
        assert(quad_kept[5] && !box_kept[5]);
        assert(quad_kept[6] && !box_kept[6]);
        close_window(&smoke);
        close_window(&fresh);
    }
}

/* The largest pick's hysteresis between two posed bodies (the skinned quad and the two-part body, each its own
   BTBHGPUAnimationPose, their poses rocking): the body kept last frame stays kept against the other while the other
   covers more texels but less than 1.25 times as many, the one way and the other (fresh windows, with no body kept
   before, keep the larger); the other clearly larger is kept instead. */
static const float DUEL_AT[3] = {1.0f, 0.05f, 1.0f};
#define DUEL_SMALL 0.5f
#define DUEL_UP 0.85f
#define DUEL_BIG 1.0f
#define DUEL_DOWN 0.76f

static void duel_scene(SmokeWindow *smoke, const Config *config, uint32_t frame, float scale, bool reset,
    Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    scene->camera = scene_camera(0.0f);
    scene->lighting.ambient_red = 1.0f;
    scene->lighting.ambient_green = 1.0f;
    scene->lighting.ambient_blue = 1.0f;
    scene->lighting.ambient_energy = 0.4f;
    scene->lighting.spot_range = 8.0f;
    scene->lighting.spot_falloff = 1.0f;
    scene->lighting.spot_inner_cutoff = 1.0f;
    scene->post = base_post(config);
    scene->post.temporal_reset = reset ? 1u : 0u;
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    scene_add(scene, batch_of(smoke->meshes[MESH_FLOOR], true), origin, 1.0f, white, NULL);
    scene_add(scene, batch_of(smoke->meshes[MESH_WALL], true), origin, 1.0f, white, NULL);
    /* (Both poses rock between two times, so both move and keep their size.) */
    const float time = 0.3f + ((frame & 1u) != 0u ? 0.04f : 0.0f);
    const uint32_t index = 0u;
    const float weight = 1.0f;
    assert(btbh_gpu_animation_pose_set_samples(smoke->pose, &index, &time, &weight, 1u) != 0u);
    assert(btbh_gpu_animation_pose_set_samples(smoke->two_part_pose, &index, &time, &weight, 1u) != 0u);
    BTBHGPUSceneGeometryBatch quad = batch_of(NULL, true);
    quad.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
    quad.model = smoke->skinned;
    quad.animation_library = smoke->animation;
    quad.animation_pose = smoke->pose;
    quad.animation_time = time;
    const float quad_at[3] = {-2.0f, 0.05f, 1.0f};
    const float teal[4] = {0.2f, 0.8f, 0.75f, 1.0f};
    scene_add(scene, quad, quad_at, 1.2f, teal, NULL);
    for (int32_t slot = 1; slot <= 2; ++slot) {
        BTBHGPUSceneGeometryBatch part = batch_of(NULL, true);
        part.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
        part.model = smoke->two_part;
        part.material_slot = slot;
        part.animation_library = smoke->two_part_animation;
        part.animation_pose = smoke->two_part_pose;
        part.animation_time = time;
        scene_add(scene, part, DUEL_AT, scale, teal, NULL);
    }
    scene->post.temporal_instance_motions = &scene->motions[0][0];
    scene->post.temporal_instance_motion_count = scene->instance_count;
}

/* Presents a duel frame and says which body it kept: the quad (bit 1), the two-part body (bit 2); *area its texels. */
static uint32_t duel_frame(SmokeWindow *smoke, const Config *config, uint32_t frame, float scale, bool reset,
    float *area) {
    Scene scene;
    duel_scene(smoke, config, frame, scale, reset, &scene);
    BTBHGPUSceneReport report;
    assert(present_scene(smoke, config, &scene, &report) == BTBH_GPU_OK);
    BTBHGPUTextureReport copied;
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->render_frame, &copied) == BTBH_GPU_OK);
    BTBHGPUTAAUState state;
    btbh_gpu_window_scene_taau_state(smoke->window, &state);
    const float time = 0.3f + ((frame & 1u) != 0u ? 0.04f : 0.0f);
    const float quad_centre[3] = {-2.0f, 0.05f + 1.2f * (0.5f + 0.5f * time), 1.0f};
    const float part_centre[3] = {DUEL_AT[0] - 0.6f * scale, DUEL_AT[1] + scale * (0.5f + 0.5f * time), DUEL_AT[2]};
    const bool boxes = boxes_of(config);
    *area = state.kept_area;
    return (kept_at(smoke, boxes, &state, &scene.camera, quad_centre) ? 1u : 0u) |
        (kept_at(smoke, boxes, &state, &scene.camera, part_centre) ? 2u : 0u);
}

static void check_hysteresis_posed(BTBHGPUDevice *device) {
    for (uint32_t which = 0u; which < CONFIG_COUNT; ++which) {
        const Config *config = &configs[which];
        if (config->post != POST_TAAU || all_of(config)) {
            continue;
        }
        SmokeWindow smoke = open_window(device, "BTBH TAAU smoke (hysteresis, posed)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        const float scales[6] = {DUEL_SMALL, DUEL_SMALL, DUEL_UP, DUEL_BIG, DUEL_DOWN, DUEL_SMALL};
        uint32_t kept[6];
        float areas[6];
        for (uint32_t frame = 0u; frame < 6u; ++frame) {
            kept[frame] = duel_frame(&smoke, config, frame, scales[frame], frame == 0u, &areas[frame]);
        }
        close_window(&smoke);
        /* Fresh windows: each close duel with no body kept before (its second frame, both poses moving). */
        float fresh_areas[2] = {0.0f, 0.0f};
        uint32_t fresh_kept[2] = {0u, 0u};
        const float fresh_scales[2] = {DUEL_UP, DUEL_DOWN};
        for (uint32_t duel = 0u; duel < 2u; ++duel) {
            SmokeWindow fresh = open_window(device, "BTBH TAAU smoke (hysteresis, posed, fresh)", OUTPUT_WIDTH,
                OUTPUT_HEIGHT);
            for (uint32_t frame = 0u; frame < 2u; ++frame) {
                fresh_kept[duel] = duel_frame(&fresh, config, frame, fresh_scales[duel], frame == 0u,
                    &fresh_areas[duel]);
            }
            close_window(&fresh);
        }
        printf("hysteresis, posed, %s: kept (1 the quad, 2 the two-part body) by frame:", config->name);
        for (uint32_t frame = 0u; frame < 6u; ++frame) {
            printf(" %u (%.0f)", kept[frame], (double)areas[frame]);
        }
        printf("; fresh, the body up: %u (%.0f, %.2f of the quad's %.0f); the body down: %u (%.0f, %.2f of the body's "
            "%.0f)\n", fresh_kept[0], (double)fresh_areas[0], (double)(fresh_areas[0] / areas[2]), (double)areas[2],
            fresh_kept[1], (double)fresh_areas[1], (double)(fresh_areas[1] / areas[4]), (double)areas[4]);
        /* (Frame 0: neither pose has a previous one to move from.) */
        assert(kept[0] == 0u);
        assert(kept[1] == 1u);
        /* The body up: larger than the quad, under 1.25 times; a fresh window keeps it; here the quad stays. */
        assert(fresh_kept[0] == 2u && fresh_areas[0] > areas[2] && fresh_areas[0] < 1.25f * areas[2]);
        assert(kept[2] == 1u);
        /* The body clearly larger: kept. */
        assert(kept[3] == 2u && areas[3] >= 1.25f * areas[2]);
        /* The body down: the quad larger, under 1.25 times; a fresh window keeps the quad; here the body stays. */
        assert(fresh_kept[1] == 1u && fresh_areas[1] > areas[4] && fresh_areas[1] < 1.25f * areas[4]);
        assert(kept[4] == 2u);
        /* The body small: the quad. */
        assert(kept[5] == 1u);
    }
}

/* A moving body without bounds (a custom mesh with a non-finite vertex no index draws: no box can hold it) ranks below
   every moving body with bounds, tiny ones included: with a tiny moving cube beside it the cube is kept (boxed alone,
   not the whole screen); alone moving, it is kept (with the boxes, the whole screen at every depth). */
static void check_unbounded(BTBHGPUDevice *device) {
    for (uint32_t which = 0u; which < CONFIG_COUNT; ++which) {
        const Config *config = &configs[which];
        if (config->post != POST_TAAU || all_of(config)) {
            continue;
        }
        const bool boxes = boxes_of(config);
        SmokeWindow smoke = open_window(device, "BTBH TAAU smoke (unbounded)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        MeshBuilder unbounded_mesh = {0};
        mesh_box(&unbounded_mesh, -0.5f, 0.5f, -0.5f, 0.5f, -0.5f, 0.5f, (float[3]){0.9f, 0.4f, 0.1f});
        const float nowhere[3] = {nanf(""), 0.0f, 0.0f};
        const float up[3] = {0.0f, 1.0f, 0.0f};
        (void)mesh_vertex(&unbounded_mesh, nowhere, up, (float[3]){1.0f, 1.0f, 1.0f});
        BTBHGPUCustomMesh *unbounded = mesh_create(smoke.window, &unbounded_mesh);
        BTBHGPUTAAUState state;
        bool tiny_kept[2] = {false, false};
        bool unbounded_kept[2] = {false, false};
        uint32_t box_counts[2] = {0u, 0u};
        float box_areas[2] = {0.0f, 0.0f};
        for (uint32_t frame = 0u; frame < 5u; ++frame) {
            /* Frames 0-2 both move; 3-4 the tiny cube stands. */
            const bool tiny_moves = frame < 3u;
            Scene scene;
            memset(&scene, 0, sizeof(scene));
            scene.camera = scene_camera(0.0f);
            scene.lighting.ambient_red = 1.0f;
            scene.lighting.ambient_green = 1.0f;
            scene.lighting.ambient_blue = 1.0f;
            scene.lighting.ambient_energy = 0.4f;
            scene.lighting.spot_range = 8.0f;
            scene.lighting.spot_falloff = 1.0f;
            scene.lighting.spot_inner_cutoff = 1.0f;
            scene.post = base_post(config);
            scene.post.temporal_reset = frame == 0u ? 1u : 0u;
            const float origin[3] = {0.0f, 0.0f, 0.0f};
            const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
            scene_add(&scene, batch_of(smoke.meshes[MESH_FLOOR], true), origin, 1.0f, white, NULL);
            const float big_at[3] = {-1.0f + 0.05f * (float)frame, 0.351f, 2.0f};
            const float big_motion[3] = {frame == 0u ? 0.0f : 0.05f, 0.0f, 0.0f};
            scene_add(&scene, batch_of(unbounded, true), big_at, 0.7f, white, big_motion);
            const float tiny_x = 1.5f + (tiny_moves ? 0.05f * (float)frame : 0.1f);
            const float tiny_at[3] = {tiny_x, 0.021f, 2.0f};
            const float tiny_motion[3] = {frame == 0u || !tiny_moves ? 0.0f : 0.05f, 0.0f, 0.0f};
            scene_add(&scene, batch_of(smoke.meshes[MESH_CUBE], true), tiny_at, 0.04f, white, tiny_motion);
            scene.post.temporal_instance_motions = &scene.motions[0][0];
            scene.post.temporal_instance_motion_count = scene.instance_count;
            BTBHGPUSceneReport report;
            assert(present_scene(&smoke, config, &scene, &report) == BTBH_GPU_OK);
            BTBHGPUTextureReport copied;
            assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, smoke.render_frame, &copied) ==
                BTBH_GPU_OK);
            if (frame != 2u && frame != 4u) {
                continue;
            }
            const uint32_t phase = frame == 2u ? 0u : 1u;
            btbh_gpu_window_scene_taau_state(smoke.window, &state);
            box_counts[phase] = state.box_count;
            box_areas[phase] = (float)box_texels(&state);
            uint32_t x = 0u;
            uint32_t y = 0u;
            assert(render_texel(&scene.camera, tiny_at, &x, &y));
            uint8_t *mask = NULL;
            if (!boxes) {
                uint32_t width = 0u;
                uint32_t height = 0u;
                SDL_GPUTexture *texture = btbh_gpu_window_scene_taau_mask(smoke.window, &width, &height);
                mask = read_texture(smoke.window, texture, width, height, 1u);
            }
            tiny_kept[phase] = boxes ? boxed(&state, x, y) : marked_round(mask, x, y) > 0u;
            assert(render_texel(&scene.camera, big_at, &x, &y));
            unbounded_kept[phase] = boxes ? boxed(&state, x, y) : marked_round(mask, x, y) >= 10u;
            free(mask);
        }
        printf("unbounded, %s: with a tiny cube moving, the tiny cube kept %d, the body without bounds %d (%u boxes, "
            "%.0f texels); alone moving, %d and %d (%u boxes, %.0f texels)\n", config->name, tiny_kept[0] ? 1 : 0,
            unbounded_kept[0] ? 1 : 0, box_counts[0], (double)box_areas[0], tiny_kept[1] ? 1 : 0,
            unbounded_kept[1] ? 1 : 0, box_counts[1], (double)box_areas[1]);
        assert(tiny_kept[0] && !unbounded_kept[0]);
        assert(!boxes || (box_counts[0] == 1u && box_areas[0] < 200.0f));
        assert(unbounded_kept[1]);
        assert(!boxes || (box_counts[1] == 1u && box_areas[1] == (float)(RENDER_WIDTH * RENDER_HEIGHT)));
        btbh_gpu_custom_mesh_destroy(unbounded);
        close_window(&smoke);
    }
}

/* The largest pick's cost against a crowd (Be The Bullet Hell v2's perf gate, 2,000 shots and 500 enemies, all moving,
   under a top-down camera with the world bent at 1/160) with a kaiju-sized body (the two-part body 8 times its size),
   in a window of 1200 x 540 rendered at 600 x 270: the body kept and the crowd not looked at past its bounds; then,
   the body still, the largest enemy kept and the shots (tiny) not looked at. Each variant's pick time is printed (the
   median of 16 frames; the smoke doesn't time it under the machine's perf lock). */
#define CROWD_SHOTS 2000u
#define CROWD_ENEMIES 500u
#define CROWD_WIDTH 1200u
#define CROWD_HEIGHT 540u

/* (The cost log's, below: a canvas present ends the window's frame.) */
static void canvas_present(SmokeWindow *smoke);

static uint32_t crowd_random(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8;
}

static int compare_ticks(const void *a, const void *b) {
    const uint64_t x = *(const uint64_t *)a;
    const uint64_t y = *(const uint64_t *)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

static void check_pick_cost(BTBHGPUDevice *device) {
    const uint32_t count = 2u + CROWD_ENEMIES + CROWD_SHOTS;
    float *instances = calloc((size_t)count * 24u, sizeof(float));
    float *motions = calloc((size_t)count * 4u, sizeof(float));
    float (*places)[3] = calloc(count, sizeof(*places));
    assert(instances != NULL && motions != NULL && places != NULL);
    uint32_t seed = 7u;
    for (uint32_t index = 2u; index < count; ++index) {
        places[index][0] = ((float)(crowd_random(&seed) % 10000u) / 10000.0f - 0.5f) * 50.0f;
        places[index][2] = ((float)(crowd_random(&seed) % 10000u) / 10000.0f - 0.5f) * 30.0f;
    }
    const float h = 1.0f / tanf(0.5f * CAMERA_FOV);
    const float aspect = (float)CROWD_WIDTH / (float)CROWD_HEIGHT;
    const float r = 400.0f / (0.5f - 400.0f);
    const float projection[16] = {h / aspect, 0, 0, 0, 0, h, 0, 0, 0, 0, r, -1.0f, 0, 0, r * 0.5f, 0};
    const float eye[3] = {0.0f, 40.0f, 30.0f};
    const float target[3] = {0.0f, 0.0f, 0.0f};
    const SmokeCamera camera = look_at(eye, target, aspect, projection);
    for (uint32_t which = 0u; which < CONFIG_COUNT; ++which) {
        const Config *config = &configs[which];
        if (config->post != POST_TAAU) {
            continue;
        }
        const bool all = all_of(config);
        SmokeWindow smoke = open_window(device, "BTBH TAAU smoke (pick cost)", CROWD_WIDTH, CROWD_HEIGHT);
        uint64_t ticks[2][16];
        BTBHGPUTAAUState states[2];
        for (uint32_t frame = 0u; frame < 40u; ++frame) {
            /* Frames 0-19 the body walking; 20-39 it stands. */
            const bool walking = frame < 20u;
            const float body_time = walking ? 0.05f * (float)frame : 0.05f * 19.0f;
            const uint32_t index = 0u;
            const float weight = 1.0f;
            assert(btbh_gpu_animation_pose_set_samples(smoke.two_part_pose, &index, &body_time, &weight, 1u) != 0u);
            BTBHGPUSceneGeometryBatch batches[2u + 5u + 2u];
            uint32_t batch_count = 0u;
            for (int32_t slot = 1; slot <= 2; ++slot) {
                BTBHGPUSceneGeometryBatch part = batch_of(NULL, true);
                part.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
                part.model = smoke.two_part;
                part.material_slot = slot;
                part.animation_library = smoke.two_part_animation;
                part.animation_pose = smoke.two_part_pose;
                part.animation_time = body_time;
                part.first_instance = (uint32_t)(slot - 1);
                part.instance_count = 1u;
                batches[batch_count++] = part;
            }
            for (uint32_t group = 0u; group < 5u; ++group) {
                BTBHGPUSceneGeometryBatch enemies = batch_of(smoke.meshes[MESH_STRIPED], true);
                enemies.first_instance = 2u + group * (CROWD_ENEMIES / 5u);
                enemies.instance_count = CROWD_ENEMIES / 5u;
                batches[batch_count++] = enemies;
            }
            for (uint32_t group = 0u; group < 2u; ++group) {
                BTBHGPUSceneGeometryBatch shots = batch_of(smoke.meshes[MESH_CUBE], true);
                shots.first_instance = 2u + CROWD_ENEMIES + group * (CROWD_SHOTS / 2u);
                shots.instance_count = CROWD_SHOTS / 2u;
                batches[batch_count++] = shots;
            }
            for (uint32_t instance = 0u; instance < count; ++instance) {
                float *out = &instances[(size_t)instance * 24u];
                const bool body = instance < 2u;
                const bool enemy = !body && instance < 2u + CROWD_ENEMIES;
                const float scale = body ? 8.0f : (enemy ? 0.8f : 0.15f);
                const float step[3] = {body ? 0.0f : (enemy ? 0.05f : 0.3f), 0.0f, body ? 0.0f : (enemy ? 0.0f : 0.1f)};
                memset(out, 0, 24u * sizeof(float));
                out[0] = scale;
                out[5] = scale;
                out[10] = scale;
                out[12] = places[instance][0] + step[0] * (float)frame;
                out[13] = body ? 0.0f : (enemy ? 0.4f : 0.5f);
                out[14] = places[instance][2] + step[2] * (float)frame;
                out[15] = 1.0f;
                out[16] = 1.0f;
                out[17] = body ? 0.6f : 1.0f;
                out[18] = enemy ? 0.3f : 1.0f;
                out[19] = 1.0f;
                motions[(size_t)instance * 4u + 0u] = frame == 0u ? 0.0f : step[0];
                motions[(size_t)instance * 4u + 2u] = frame == 0u ? 0.0f : step[2];
            }
            BTBHGPUSceneLighting lighting;
            memset(&lighting, 0, sizeof(lighting));
            lighting.ambient_red = 1.0f;
            lighting.ambient_green = 1.0f;
            lighting.ambient_blue = 1.0f;
            lighting.ambient_energy = 0.4f;
            lighting.spot_range = 8.0f;
            lighting.spot_falloff = 1.0f;
            lighting.spot_inner_cutoff = 1.0f;
            BTBHGPUScenePost post = base_post(config);
            post.temporal_reset = frame == 0u ? 1u : 0u;
            post.world_curvature[0] = 1.0f / 160.0f;
            post.temporal_instance_motions = motions;
            post.temporal_instance_motion_count = count;
            BTBHGPUSceneReport report;
            memset(&report, 0, sizeof(report));
            const BTBHGPUResult result = btbh_gpu_window_scene_present_instances(smoke.window, shader_paths[0],
                shader_paths[1], shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6],
                shader_paths[7], shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT,
                CROWD_WIDTH / 2u, CROWD_HEIGHT / 2u, camera.view_projection, camera.right, camera.up, camera.position,
                &lighting, &post, instances, count, count, batches, batch_count, 30u, 34u, 40u, 255u, &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "pick cost present (%s): %s\n", config->name, report.message);
            }
            assert(result == BTBH_GPU_OK && report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE);
            canvas_present(&smoke);
            BTBHGPUTAAUState state;
            btbh_gpu_window_scene_taau_state(smoke.window, &state);
            const uint32_t phase = walking ? 0u : 1u;
            const uint32_t first = walking ? 4u : 24u;
            if (frame >= first && frame < first + 16u) {
                ticks[phase][frame - first] = state.pick_nanoseconds;
            }
            if (frame == 19u || frame == 39u) {
                states[phase] = state;
            }
        }
        qsort(ticks[0], 16u, sizeof(uint64_t), compare_ticks);
        qsort(ticks[1], 16u, sizeof(uint64_t), compare_ticks);
        printf("pick cost, %s: the body walking, %u geometries moving in %u bodies, %u kept (%.0f texels), %u rigid "
            "instances looked at whole: %.1f us; the body still, %u in %u, %u kept (%.0f texels), %u looked at whole: "
            "%.1f us\n", config->name, states[0].moving_geometries, states[0].moving_bodies,
            states[0].kept_geometries, (double)states[0].kept_area, states[0].rigid_looked,
            (double)ticks[0][8] / 1000.0, states[1].moving_geometries, states[1].moving_bodies,
            states[1].kept_geometries, (double)states[1].kept_area, states[1].rigid_looked,
            (double)ticks[1][8] / 1000.0);
        if (!all) {
            /* The body: both its primitives, the crowd never looked at whole. */
            assert(states[0].kept_geometries == 2u && states[0].moving_bodies == 1u &&
                states[0].moving_geometries == 2u && states[0].rigid_looked == 0u);
            /* An enemy (one primitive); enemies looked at whole, in all 5 of their batches, and no shot: a shot's batch
               would count a sixth geometry moving. */
            assert(states[1].kept_geometries == 1u && states[1].rigid_looked >= 1u &&
                states[1].rigid_looked <= CROWD_ENEMIES && states[1].moving_geometries == 5u);
        } else {
            assert(states[0].moving_geometries == 2u + 5u + 2u && states[1].moving_geometries == 5u + 2u);
        }
        close_window(&smoke);
    }
    free(instances);
    free(motions);
    free(places);
}

/* Be The Bullet Hell v2's (f): the sun's shadow off, the spot's own orthographic map along the sun with the occluder's
   share, no spot light; a lit cube on a lit slab, the cube moving. */
static void lean_scene(const SmokeWindow *smoke, const Config *config, uint32_t frame, Scene *scene) {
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
    scene->post = base_post(config);
    scene->post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    const float grey[4] = {0.8f, 0.8f, 0.8f, 1.0f};
    const float gold[4] = {1.0f, 0.8f, 0.3f, 1.0f};
    scene_add(scene, batch_of(smoke->meshes[MESH_SLAB], false), origin, 1.0f, grey, NULL);
    const float cube_at[3] = {-0.6f + 0.04f * (float)frame, 2.1f, 0.0f};
    const float cube_motion[3] = {frame == 0u ? 0.0f : 0.04f, 0.0f, 0.0f};
    scene_add(scene, batch_of(smoke->meshes[MESH_CUBE], false), cube_at, 1.4f, gold, cube_motion);
    scene->post.temporal_instance_motions = &scene->motions[0][0];
    scene->post.temporal_instance_motion_count = scene->instance_count;
}

/* The lean frame keeps _lean_spot under the mode (one colour target), and its moving cube is kept. */
static void check_lean(BTBHGPUDevice *device) {
    for (uint32_t which = 0u; which < CONFIG_COUNT; ++which) {
        const Config *config = &configs[which];
        if (config->post != POST_TAAU) {
            continue;
        }
        SmokeWindow smoke = open_window(device, "BTBH TAAU smoke (lean)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        BTBHGPUSceneReport report;
        BTBHGPUTAAUState state;
        SDL_zero(state);
        for (uint32_t frame = 0u; frame < 3u; ++frame) {
            Scene scene;
            lean_scene(&smoke, config, frame, &scene);
            const BTBHGPUResult result = present_scene(&smoke, config, &scene, &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "lean present (%s): %s\n", config->name, report.message);
            }
            assert(result == BTBH_GPU_OK);
            assert(report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE);
            BTBHGPUTextureReport copied;
            assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, smoke.render_frame, &copied) == BTBH_GPU_OK);
            if (frame == 0u) {
                uint32_t named[3] = {0u, 0u, 0u};
                (void)lazy_take(smoke.window, named);
                printf("lean (f), %s: its first frame made %u pipelines with production_model_lean_spot.frag, %u with "
                    "production_model_lean_unshadowed.frag and %u silhouette pipelines", config->name, named[0],
                    named[1], named[2]);
                assert(named[0] > 0u && named[1] == 0u);
                assert((named[2] > 0u) == !boxes_of(config));
            }
            if (frame == 2u) {
                btbh_gpu_window_scene_taau_state(smoke.window, &state);
                printf("; its third frame kept %u of %u moving, drew %u silhouettes, %u boxes from %u instances\n",
                    state.kept_geometries, state.moving_geometries, state.silhouette_draws, state.box_count,
                    state.box_sources);
            }
        }
        assert(state.moving_geometries == 1u && state.kept_geometries == 1u);
        assert(boxes_of(config) ? state.box_sources == 1u : state.silhouette_draws == 1u);
        uint8_t *pixels = read_texture_rgba8(smoke.window, smoke.render_frame);
        uint8_t *large = linear_upscale(pixels, RENDER_WIDTH, RENDER_HEIGHT);
        dump("lean", config->name, large);
        free(large);
        free(pixels);
        close_window(&smoke);
    }
}

/* Where the mode doesn't run, the frame is LINEAR's (and says so); an unknown bit is refused; another mode ignores the
   byte. */
static void check_fallbacks(BTBHGPUDevice *device) {
    const Config *taau = &configs[2];
    SmokeWindow smoke = open_window(device, "BTBH TAAU smoke (fallbacks)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
    const Shot moving = {0.0f, true, -1.0f, 0.05f, true, false, true, 0.0f};
    Scene scene;
    test_scene(&smoke, taau, &moving, &scene);
    BTBHGPUSceneReport report;
    /* A render into a target: LINEAR, as FSR 3's renders into targets run FSR 1. */
    BTBHGPUTextureReport texture_report;
    BTBHGPUTexture *target = btbh_gpu_window_render_target_create(smoke.window, OUTPUT_WIDTH, OUTPUT_HEIGHT,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(target != NULL);
    memset(&report, 0, sizeof(report));
    BTBHGPUResult result = btbh_gpu_window_scene_render_to_target(smoke.window, target, shader_paths[0],
        shader_paths[1], shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6],
        shader_paths[7], shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, RENDER_WIDTH,
        RENDER_HEIGHT, scene.camera.view_projection, scene.camera.right, scene.camera.up, scene.camera.position,
        &scene.lighting, &scene.post, &scene.instances[0][0], scene.instance_count, scene.instance_count,
        scene.batches, NULL, NULL, scene.count, 30u, 34u, 40u, 255u, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "render to target: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK && report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_LINEAR);
    BTBHGPUTAAUState state;
    btbh_gpu_window_scene_taau_state(smoke.window, &state);
    assert(!state.ran && !state.resolve_made[0] && state.history_width == 0u);
    printf("fallbacks: a render into a target reports LINEAR and makes nothing of the mode\n");
    /* Two clipped views: LINEAR. */
    BTBHGPUSceneView views[2];
    memset(views, 0, sizeof(views));
    for (uint32_t view = 0u; view < 2u; ++view) {
        memcpy(views[view].view_projection, scene.camera.view_projection, sizeof(views[view].view_projection));
        memcpy(views[view].right, scene.camera.right, sizeof(views[view].right));
        memcpy(views[view].up, scene.camera.up, sizeof(views[view].up));
        memcpy(views[view].position, scene.camera.position, sizeof(views[view].position));
        views[view].clip[0] = view == 0u ? -1.0f : 1.0f;
        views[view].clip[2] = view == 0u ? (float)OUTPUT_WIDTH * 0.5f : -(float)OUTPUT_WIDTH * 0.5f;
    }
    memset(&report, 0, sizeof(report));
    result = btbh_gpu_window_scene_present_views(smoke.window, shader_paths[0], shader_paths[1], shader_paths[2],
        shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7], shader_paths[8],
        shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT, views, 2u,
        &scene.lighting, &scene.post, &scene.instances[0][0], scene.instance_count, scene.instance_count,
        scene.batches, NULL, NULL, scene.count, 30u, 34u, 40u, 255u, NULL, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "present views: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK && report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_LINEAR);
    btbh_gpu_window_scene_taau_state(smoke.window, &state);
    assert(!state.ran);
    BTBHGPUTextureReport copied;
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, smoke.render_frame, &copied) == BTBH_GPU_OK);
    printf("fallbacks: two clipped views report LINEAR\n");
    /* The window's own frame then runs the mode (its history starts anew). */
    free(frame_pixels(&smoke, taau, &moving, false));
    btbh_gpu_window_scene_taau_state(smoke.window, &state);
    assert(state.ran);
    /* An unknown bit: refused by the present and the prewarm. */
    test_scene(&smoke, taau, &moving, &scene);
    scene.post.taau_flags = (uint8_t)(1u << 2);
    assert(present_scene(&smoke, taau, &scene, &report) == BTBH_GPU_INVALID_ARGUMENT);
    assert(prewarm_scene(&smoke, taau, &scene, &report) == BTBH_GPU_INVALID_ARGUMENT);
    printf("fallbacks: taau_flags 0x4 is refused (%s)\n", report.message);
    /* And by a render into a target and its prewarm, which run the mode as LINEAR. */
    memset(&report, 0, sizeof(report));
    result = btbh_gpu_window_scene_render_to_target(smoke.window, target, shader_paths[0],
        shader_paths[1], shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6],
        shader_paths[7], shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, RENDER_WIDTH,
        RENDER_HEIGHT, scene.camera.view_projection, scene.camera.right, scene.camera.up, scene.camera.position,
        &scene.lighting, &scene.post, &scene.instances[0][0], scene.instance_count, scene.instance_count,
        scene.batches, NULL, NULL, scene.count, 30u, 34u, 40u, 255u, &report);
    assert(result == BTBH_GPU_INVALID_ARGUMENT);
    memset(&report, 0, sizeof(report));
    result = btbh_gpu_window_scene_prewarm_render_to_target(smoke.window, target, shader_paths[0], shader_paths[1],
        shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT,
        &scene.lighting, &scene.post, scene.batches, scene.count, &report);
    assert(result == BTBH_GPU_INVALID_ARGUMENT);
    printf("fallbacks: taau_flags 0x4 is refused into a target too (%s)\n", report.message);
    btbh_gpu_texture_destroy(target);
    close_window(&smoke);
    /* LINEAR ignores the byte: every bit set draws LINEAR's frames, byte for byte. */
    SmokeWindow plain = open_window(device, "BTBH TAAU smoke (LINEAR)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
    SmokeWindow flagged = open_window(device, "BTBH TAAU smoke (LINEAR, taau_flags 0xff)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
    const Config flagged_linear = {"linear_flagged", POST_LINEAR, 0xffu};
    uint32_t identical = 0u;
    for (uint32_t frame = 0u; frame < 4u; ++frame) {
        const Shot shot = {0.03f * (float)frame, true, -1.0f + 0.05f * (float)frame, 0.05f, frame == 0u, false, true,
            0.1f * (float)frame};
        uint8_t *a = frame_read(&plain, LINEAR, &shot, true, true);
        uint8_t *b = frame_read(&flagged, &flagged_linear, &shot, true, true);
        identical += memcmp(a, b, (size_t)RENDER_WIDTH * RENDER_HEIGHT * 4u) == 0 ? 1u : 0u;
        free(a);
        free(b);
    }
    printf("fallbacks: LINEAR with taau_flags 0xff: %u of 4 frames byte for byte LINEAR's\n", identical);
    assert(identical == 4u);
    close_window(&plain);
    close_window(&flagged);
}

/* The sequence the determinism check runs: 16 still frames, the striped body crossing for 24 frames and standing for 8
   with the quad bobbing, then 8 frames of a pan. */
static Shot sequence_shot(uint32_t frame) {
    Shot shot = {0.0f, false, 0.0f, 0.0f, frame == 0u, false, true, 0.0f};
    if (frame >= 16u && frame < 40u) {
        const uint32_t step = frame - 16u;
        shot.box = true;
        shot.striped = true;
        shot.box_x = -2.4f + 0.08f * (float)step;
        shot.box_dx = step == 0u ? 0.0f : 0.08f;
        shot.skin_time = 0.05f * (float)step;
    } else if (frame >= 40u && frame < 48u) {
        shot.box = true;
        shot.striped = true;
        shot.box_x = -2.4f + 0.08f * 23.0f;
        shot.skin_time = 1.2f;
    } else if (frame >= 48u) {
        shot.pan = 0.06f * (float)(frame - 47u);
        shot.skin_time = 1.2f;
    }
    return shot;
}

#define SEQUENCE_FRAMES 56u

/* Each variant twice, in fresh windows: every frame byte for byte. */
static void check_determinism(BTBHGPUDevice *device) {
    for (uint32_t which = 0u; which < CONFIG_COUNT; ++which) {
        const Config *config = &configs[which];
        if (config->post != POST_TAAU) {
            continue;
        }
        SmokeWindow first = open_window(device, "BTBH TAAU smoke (determinism 1)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        SmokeWindow second = open_window(device, "BTBH TAAU smoke (determinism 2)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        uint32_t identical = 0u;
        for (uint32_t frame = 0u; frame < SEQUENCE_FRAMES; ++frame) {
            const Shot shot = sequence_shot(frame);
            uint8_t *a = frame_read(&first, config, &shot, true, true);
            uint8_t *b = frame_read(&second, config, &shot, true, true);
            identical += memcmp(a, b, (size_t)RENDER_WIDTH * RENDER_HEIGHT * 4u) == 0 ? 1u : 0u;
            free(a);
            free(b);
        }
        printf("determinism, %s: %u of %u frames byte for byte the same in two windows\n", config->name, identical,
            SEQUENCE_FRAMES);
        assert(identical == SEQUENCE_FRAMES);
        close_window(&first);
        close_window(&second);
    }
}

/* The box's footprint at x (the native frame with the striped box against without it), less the pixels within `grow`
   of its outside: its inside. */
static bool *inside_footprint(SmokeWindow *native, const uint8_t *without, float x, int grow) {
    const Shot shot = {0.0f, true, x, 0.0f, false, true, false, 0.0f};
    uint8_t *with = frame_pixels(native, NATIVE, &shot, true);
    bool *covered = calloc(PIXELS, sizeof(bool));
    bool *mask = calloc(PIXELS, sizeof(bool));
    assert(covered != NULL && mask != NULL);
    for (uint32_t index = 0u; index < PIXELS; ++index) {
        covered[index] = max_difference(with, without, index) > TRAIL_LEVELS;
    }
    for (int y = 0; y < (int)OUTPUT_HEIGHT; ++y) {
        for (int x0 = 0; x0 < (int)OUTPUT_WIDTH; ++x0) {
            bool all = covered[(uint32_t)y * OUTPUT_WIDTH + (uint32_t)x0];
            for (int dy = -grow; dy <= grow && all; ++dy) {
                for (int dx = -grow; dx <= grow && all; ++dx) {
                    const int px = x0 + dx;
                    const int py = y + dy;
                    all = px >= 0 && py >= 0 && px < (int)OUTPUT_WIDTH && py < (int)OUTPUT_HEIGHT &&
                        covered[(uint32_t)py * OUTPUT_WIDTH + (uint32_t)px];
                }
            }
            mask[(uint32_t)y * OUTPUT_WIDTH + (uint32_t)x0] = all;
        }
    }
    free(with);
    free(covered);
    return mask;
}

static double inside_error(const uint8_t *frame, const uint8_t *reference, const bool *inside) {
    double sum = 0.0;
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < PIXELS; ++index) {
        if (inside[index]) {
            for (int channel = 0; channel < 3; ++channel) {
                sum += (double)channel_difference(frame, reference, index, channel);
            }
            count += 1u;
        }
    }
    return count > 0u ? sum / (3.0 * (double)count) : 0.0;
}

/* A still scene converges; the striped body's inside stays solid while it moves and after it stops. */
static void check_pictures(BTBHGPUDevice *device) {
    SmokeWindow native = open_window(device, "BTBH TAAU smoke (native)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
    SmokeWindow big = open_window(device, "BTBH TAAU smoke (native x2)", 2u * OUTPUT_WIDTH, 2u * OUTPUT_HEIGHT);
    const Shot still_shot = {0.0f, false, 0.0f, 0.0f, true, false, false, 0.0f};
    uint8_t *reference1 = frame_pixels(&native, NATIVE, &still_shot, true);
    /* TAA at the render size converges to a supersampled frame at the render size, which the present scales LINEAR:
       the native frame at the output size (4 samples a render texel) box-filtered to the render size, then scaled so. */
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
    const float end = -2.4f + 0.08f * 23.0f;
    bool *inside = inside_footprint(&native, reference1, end, 2);
    const Shot body_end = {0.0f, true, end, 0.0f, false, true, false, 0.0f};
    uint8_t *body_reference = native_supersampled(&big, &body_end);
    dump("still", "native_4spp_render_size_linear", reference_render);
    dump("body", "native_4spp", body_reference);
    for (uint32_t which = 1u; which < CONFIG_COUNT; ++which) {
        const Config *config = &configs[which];
        SmokeWindow smoke = open_window(device, "BTBH TAAU smoke (pictures)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        uint8_t *still = NULL;
        for (uint32_t frame = 0u; frame < 64u; ++frame) {
            const Shot shot = {0.0f, false, 0.0f, 0.0f, frame == 0u, false, false, 0.0f};
            free(still);
            still = frame_pixels(&smoke, config, &shot, frame == 63u);
        }
        const double still_error = mean_difference(still, reference_render);
        dump("still", config->name, still);
        uint8_t *moving = NULL;
        for (uint32_t frame = 0u; frame < 24u; ++frame) {
            const Shot shot = {0.0f, true, -2.4f + 0.08f * (float)frame, frame == 0u ? 0.0f : 0.08f, false, true, false,
                0.0f};
            free(moving);
            moving = frame_pixels(&smoke, config, &shot, frame == 23u);
        }
        const double moving_error = inside_error(moving, body_reference, inside);
        dump("body_moving", config->name, moving);
        uint8_t *stopped = NULL;
        for (uint32_t frame = 0u; frame < 4u; ++frame) {
            free(stopped);
            stopped = frame_pixels(&smoke, config, &body_end, frame == 3u);
        }
        const double stopped_error = inside_error(stopped, body_reference, inside);
        printf("pictures, %s: still against native 4 samples at the render size scaled LINEAR, mean %.2f levels; the "
            "striped body's inside against native 4 samples, moving %.2f, 4 frames after it stopped %.2f\n",
            config->name, still_error, moving_error, stopped_error);
        if (config->post == POST_TAAU) {
            assert(still_error <= CONVERGED_LEVELS);
            assert(moving_error <= BODY_LEVELS && stopped_error <= BODY_LEVELS);
        }
        free(still);
        free(moving);
        free(stopped);
        close_window(&smoke);
    }
    free(inside);
    free(body_reference);
    free(reference_render);
    free(reference1);
    close_window(&native);
    close_window(&big);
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

/* Each variant's lean frames: every cost line tier=lean; every pass line times taau_resolve, and taau_moving with the
   silhouette pass alone; no frame line names a step. */
static int check_cost_log(BTBHGPUDevice *device) {
    for (uint32_t which = 0u; which < CONFIG_COUNT; ++which) {
        const Config *config = &configs[which];
        if (config->post != POST_TAAU) {
            continue;
        }
        SmokeWindow smoke = open_window(device, "BTBH TAAU smoke (cost log)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        Capture capture = capture_begin();
        for (uint32_t frame = 0u; frame < 32u; ++frame) {
            Scene scene;
            lean_scene(&smoke, config, frame, &scene);
            BTBHGPUSceneReport report;
            assert(present_scene(&smoke, config, &scene, &report) == BTBH_GPU_OK);
            assert(report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE);
            canvas_present(&smoke);
        }
        char *said = capture_end(&capture);
        uint32_t frames = 0u;
        uint32_t frames_lean = 0u;
        uint32_t frames_taau = 0u;
        cost_lines(said, "BTBH_GPU_COST gpu_ms", "taau_", &frames, &frames_lean, &frames_taau);
        uint32_t passes = 0u;
        uint32_t passes_lean = 0u;
        uint32_t with_moving = 0u;
        uint32_t with_resolve = 0u;
        cost_lines(said, "BTBH_GPU_COST_PASSES", "taau_moving_ms=", &passes, &passes_lean, &with_moving);
        cost_lines(said, "BTBH_GPU_COST_PASSES", "taau_resolve_ms=", &passes, &passes_lean, &with_resolve);
        printf("cost log, %s's lean frames: %u frame lines (%u tier=lean), %u pass lines (%u tier=lean; with "
            "taau_moving_ms %u, taau_resolve_ms %u)\n", config->name, frames, frames_lean, passes, passes_lean,
            with_moving, with_resolve);
        assert(frames + passes == 32u && frames == frames_lean && passes == passes_lean && passes > 0u);
        assert(frames_taau == 0u);
        assert(with_resolve == passes && with_moving == (boxes_of(config) ? 0u : passes));
        /* (No lean degrade line: one colour target.) */
        assert(strstr(said, " colour targets (") == NULL);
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
    static const char *const taau_names[3] = {
        "production_taau_resolve_mask.frag", "production_taau_resolve_boxes.frag", "production_taau_silhouette.frag"
    };
    for (int index = 0; index < 3; ++index) {
        char path[1024];
        (void)snprintf(path, sizeof(path), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR, taau_names[index],
            SMOKE_SHADER_EXTENSION);
        if (!SDL_GetPathInfo(path, NULL)) {
            fprintf(stderr, "skipped: no TAAU shader %s (Metal builds none)\n", path);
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
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_LEAN");
    const char *cost_log = SDL_getenv("BTBH_TAAU_SMOKE_COST_LOG");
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
        printf("TAAU smoke (cost log) passed\n");
    } else {
        check_prewarm(device);
        check_largest(device);
        check_bodies(device);
        check_near_plane(device);
        check_dropped(device);
        check_hysteresis(device);
        check_hysteresis_posed(device);
        check_unbounded(device);
        check_pick_cost(device);
        check_lean(device);
        check_fallbacks(device);
        check_determinism(device);
        check_pictures(device);
        printf("TAAU smoke passed\n");
    }
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    return result;
}
