/* DIAGNOSTIC Round 8 (BTBH_GPU_DIAG_UPSCALE, branch diag/phone-upscale-round8; not a release test): the temporal
 * upscales Be The Bullet Hell v2 measures on its phone, against FSR 3 and FSR 1, on hidden windows of 480 x 270 rendered
 * at 240 x 135 (50 %). The switch is set inside the process before each present (it is read per frame).
 * - Each of FSR 3, fsr3_lite, taau_depth and taau_mv draws, reports FSR 3 as its upscale, and after a prewarm with its
 *   post its frames make nothing (shaders and pipelines; the creation counters and the lazy creation log).
 * - taau_depth's lean frame (Be The Bullet Hell v2's (f): the sun's shadow off, the spot's own map with its occluder
 *   share) draws its lit batches with production_model_lean_spot.frag (the lazy creation log names it, and no
 *   _lean_unshadowed), where FSR 3's and taau_mv's six colour targets degrade it to production_model_lean_unshadowed.
 * - A still scene of unlit vertex colours (a grey checker floor, a striped wall, two boxes, a red line 0.02 units wide)
 *   converges over 96 frames to within CONVERGED_LEVELS (the mean over RGB, in levels) of the native frame rendered at
 *   480 x 270 with 4 samples a pixel (960 x 540, box-filtered); printed with the native frame at 1 sample, the 99th
 *   percentile and the share past 8 levels, and the frame-to-frame change over the last 8 frames (shimmer).
 * - A camera pan (about 3 output pixels a frame): the frames against the native 4-sample frame of the same camera (the
 *   reprojection of taau_depth's depth against the motion vectors').
 * - A ghost: an orange box crossing the checker at 4.6 output pixels a frame for 23 frames, then stopping. In the strip
 *   it swept, outside its footprint dilated by 2 pixels: the trail texels, where its colour stays (red minus blue more
 *   than 24 levels above the same upscale's frame without the box: the grey floor, converging or not, has none), and
 *   the texels not yet back to that frame (any channel more than 24 levels off: the trail and the uncovered floor still
 *   converging, a smear), on its last moving frame and 1, 4 and 8 frames after it stopped. FSR 3, fsr3_lite and taau_mv
 *   get the box's motion; taau_depth only the camera's (none).
 * BTBH_R8_SMOKE_COST_LOG=1 (CTest's btbh_gpu_scene_upscale_r8_smoke_cost_log; the cost log and its pass frames on):
 * taau_depth's lean frames print tier=lean on every frame and pass line, and their pass lines time taau_resolve and
 * taau_rcas; FSR 3's lean frames (degraded) print tier=lean and no taau step.
 * BTBH_R8_SMOKE_DUMP=<dir> writes the pictures as PNGs. It needs a GPU and the production shaders; with no device, or
 * no Round 8 shader, it is skipped (77). */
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
/* A still scene's converged frame against the native 4-sample one: the mean over RGB at most this many levels (the
   native frame at 1 sample is 5.3 from it, FSR 3 6.4, on Vulkan). */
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

/* ------------------------------------------------------------------------------------ the upscales */

typedef enum Upscale {
    UPSCALE_NATIVE = 0,     /* LINEAR at the output size (the reference) */
    UPSCALE_FSR1,
    UPSCALE_FSR3,
    UPSCALE_FSR3_LITE,
    UPSCALE_TAAU_DEPTH,
    UPSCALE_TAAU_MV,
    UPSCALE_COUNT
} Upscale;

static const char *const upscale_names[UPSCALE_COUNT] = {
    "native", "FSR 1", "FSR 3", "fsr3_lite", "taau_depth", "taau_mv"
};

/* BTBH_GPU_DIAG_UPSCALE for an upscale (unset for the others). */
static void set_switch(Upscale upscale) {
    const char *value = upscale == UPSCALE_FSR3_LITE ? "fsr3_lite"
        : (upscale == UPSCALE_TAAU_DEPTH ? "taau_depth" : (upscale == UPSCALE_TAAU_MV ? "taau_mv" : NULL));
    if (value != NULL) {
        assert(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_UPSCALE", value, true));
    } else {
        (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_UPSCALE");
    }
}

static bool temporal(Upscale upscale) {
    return upscale >= UPSCALE_FSR3;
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

/* A camera at `eye` looking at `centre`: a perspective of CAMERA_FOV at `aspect`, or `projection` when given. */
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

/* The scene's camera, moved `pan` units along x. */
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

/* A quad a, b, c, d (counter-clockwise seen from its normal's side) of one normal and colour. */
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
    MESH_LINE,          /* red, 0.02 units wide: a tenth of a render pixel at the boxes */
    MESH_BOXES,         /* a blue and a green one */
    MESH_CUBE,          /* a unit cube round the origin (the moving box; the lean frame's caster) */
    MESH_SLAB,          /* the lean frame's ground */
    MESH_COUNT
} SceneMesh;

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUTexture *frame;
    uint32_t width;
    uint32_t height;
    BTBHGPUCustomMesh *meshes[MESH_COUNT];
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
            /* (Grey: a mix of the two, a cell not yet converged, holds no colour; the moving box's shows.) */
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
    BTBHGPUTextureReport texture_report;
    smoke.frame = btbh_gpu_window_render_target_create(smoke.window, width, height, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    assert(smoke.frame != NULL);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->frame);
    for (uint32_t index = 0u; index < MESH_COUNT; ++index) {
        btbh_gpu_custom_mesh_destroy(smoke->meshes[index]);
    }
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

/* Adds `batch` with one instance at (x, y, z) scaled `scale`, of `colour`, moving by `motion` since the last frame. */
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

static BTBHGPUScenePost base_post(Upscale upscale) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
    post.upscale_mode = upscale == UPSCALE_NATIVE ? BTBH_GPU_SCENE_UPSCALE_LINEAR
        : (upscale == UPSCALE_FSR1 ? BTBH_GPU_SCENE_UPSCALE_FSR1 : BTBH_GPU_SCENE_UPSCALE_FSR3);
    post.temporal_camera_near = CAMERA_NEAR;
    post.temporal_camera_far = CAMERA_FAR;
    post.temporal_vertical_fov = CAMERA_FOV;
    post.temporal_frame_seconds = 1.0f / 60.0f;
    post.temporal_meters_per_unit = 1.0f;
    post.temporal_reactive_scale = 1.0f;
    return post;
}

/* What a frame of the test scene shows: the camera's pan, and the moving box (where, its motion since the last
   frame). */
typedef struct Shot {
    float pan;
    bool box;
    float box_x;
    float box_dx;
    bool reset;
} Shot;

#define BOX_Z 2.0f
#define BOX_SIZE 0.7f

static void test_scene(const SmokeWindow *smoke, Upscale upscale, const Shot *shot, Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    scene->camera = scene_camera(shot->pan);
    scene->lighting.ambient_red = 1.0f;
    scene->lighting.ambient_green = 1.0f;
    scene->lighting.ambient_blue = 1.0f;
    scene->lighting.ambient_energy = 0.4f;
    scene->lighting.spot_range = 8.0f;
    scene->lighting.spot_falloff = 1.0f;
    scene->lighting.spot_inner_cutoff = 1.0f;
    scene->post = base_post(upscale);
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
        scene_add(scene, batch_of(smoke->meshes[MESH_CUBE], true), at, BOX_SIZE, warm, motion);
    }
    if (temporal(upscale)) {
        scene->post.temporal_instance_motions = &scene->motions[0][0];
        scene->post.temporal_instance_motion_count = scene->count;
    }
}

static uint32_t render_width_of(const SmokeWindow *smoke, Upscale upscale) {
    return upscale == UPSCALE_NATIVE ? smoke->width : RENDER_WIDTH;
}

static uint32_t render_height_of(const SmokeWindow *smoke, Upscale upscale) {
    return upscale == UPSCALE_NATIVE ? smoke->height : RENDER_HEIGHT;
}

static BTBHGPUResult present_scene(SmokeWindow *smoke, Upscale upscale, const Scene *scene,
    BTBHGPUSceneReport *report) {
    set_switch(upscale);
    memset(report, 0, sizeof(*report));
    return btbh_gpu_window_scene_present_instances(smoke->window, shader_paths[0], shader_paths[1], shader_paths[2],
        shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7], shader_paths[8],
        shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, render_width_of(smoke, upscale),
        render_height_of(smoke, upscale), scene->camera.view_projection, scene->camera.right, scene->camera.up,
        scene->camera.position, &scene->lighting, &scene->post, &scene->instances[0][0], scene->count, scene->count,
        scene->batches, scene->count, 30u, 34u, 40u, 255u, report);
}

static BTBHGPUResult prewarm_scene(SmokeWindow *smoke, Upscale upscale, const Scene *scene,
    BTBHGPUSceneReport *report) {
    set_switch(upscale);
    memset(report, 0, sizeof(*report));
    return btbh_gpu_window_scene_prewarm(smoke->window, shader_paths[0], shader_paths[1], shader_paths[2],
        shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7], shader_paths[8],
        shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, render_width_of(smoke, upscale),
        render_height_of(smoke, upscale), &scene->lighting, &scene->post, scene->batches, scene->count, report);
}

/* ------------------------------------------------------------------------------------ read-backs */

static uint8_t *read_texture_rgba8(BTBHGPUWindow *window, BTBHGPUTexture *texture) {
    SDL_GPUDevice *device = window->device->gpu;
    assert(SDL_GPUTextureFormatTexelBlockSize(texture->format) == 4u);
    const uint32_t size = texture->width * texture->height * 4u;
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
    region.texture = texture->texture;
    region.w = texture->width;
    region.h = texture->height;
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
    uint8_t *pixels = malloc(size);
    assert(pixels != NULL);
    const void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(mapped != NULL);
    memcpy(pixels, mapped, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    if (texture->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM ||
        texture->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB) {
        for (uint32_t index = 0u; index < size; index += 4u) {
            const uint8_t blue = pixels[index];
            pixels[index] = pixels[index + 2u];
            pixels[index + 2u] = blue;
        }
    }
    return pixels;
}

/* Presents (which must succeed and run `upscale`), copies the frame out and reads it back when `read`. */
static uint8_t *frame_pixels(SmokeWindow *smoke, Upscale upscale, const Shot *shot, bool read) {
    Scene scene;
    test_scene(smoke, upscale, shot, &scene);
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = present_scene(smoke, upscale, &scene, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "present (%s): %s\n", upscale_names[upscale], report.message);
    }
    assert(result == BTBH_GPU_OK);
    if (temporal(upscale)) {
        assert(report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3);
    }
    BTBHGPUTextureReport copied;
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    return read ? read_texture_rgba8(smoke->window, smoke->frame) : NULL;
}

static void dump(const char *name, const uint8_t *pixels, uint32_t width, uint32_t height) {
    const char *directory = SDL_getenv("BTBH_R8_SMOKE_DUMP");
    if (directory == NULL || directory[0] == '\0') {
        return;
    }
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s.png", directory, name);
    (void)btbh_gpu_write_png_rgba8(path, width, height, pixels);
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
    double mean;        /* over RGB, levels */
    int p99;            /* of the largest channel's */
    double over8;       /* the share of texels whose largest channel is past 8 levels, % */
} Difference;

/* a against b over the frame less a 2-pixel border. */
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

/* The native frame at 4 samples a pixel: the 2x window's frame, box-filtered. */
static uint8_t *native_supersampled(SmokeWindow *big, const Shot *shot) {
    uint8_t *large = frame_pixels(big, UPSCALE_NATIVE, shot, true);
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
    (void)snprintf(capture.path, sizeof(capture.path), "%s/../btbh_upscale_r8_smoke_stdout.txt",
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

/* The window's lazy creation log since its last report (taken: the log forgets it): its shader and pipeline entries,
   and of its graphics pipelines how many name the lean files `_lean_spot` and `_lean_unshadowed` (named may be NULL). */
static uint32_t lazy_take(BTBHGPUWindow *window, uint32_t named[2]) {
    static BTBHGPULazyCreationEntry entries[BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY];
    static const char *const needles[2] = {
        "production_model_lean_spot.frag", "production_model_lean_unshadowed.frag"
    };
    uint32_t made = 0u;
    uint32_t count = 0u;
    if (named != NULL) {
        named[0] = 0u;
        named[1] = 0u;
    }
    do {
        assert(btbh_gpu_window_lazy_creation_report(window, entries, BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY, &count) ==
            BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            const uint8_t kind = entries[index].kind;
            if (kind == BTBH_GPU_LAZY_CREATION_SHADER || kind == BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE ||
                kind == BTBH_GPU_LAZY_CREATION_COMPUTE_PIPELINE) {
                made += 1u;
                for (uint32_t needle = 0u; named != NULL && needle < 2u; ++needle) {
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

static const Upscale measured[5] = {UPSCALE_FSR1, UPSCALE_FSR3, UPSCALE_FSR3_LITE, UPSCALE_TAAU_DEPTH, UPSCALE_TAAU_MV};

/* Each temporal upscale draws, and after a prewarm with its post makes nothing. */
static void check_prewarm(BTBHGPUDevice *device) {
    for (uint32_t which = 1u; which < 5u; ++which) {
        const Upscale upscale = measured[which];
        SmokeWindow smoke = open_window(device, "BTBH upscale r8 smoke (prewarm)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        const Shot moving = {0.0f, true, -1.0f, 0.05f, true};
        Scene scene;
        test_scene(&smoke, upscale, &moving, &scene);
        BTBHGPUSceneReport report;
        const BTBHGPUResult result = prewarm_scene(&smoke, upscale, &scene, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "prewarm (%s): %s\n", upscale_names[upscale], report.message);
        }
        assert(result == BTBH_GPU_OK);
        assert(report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3);
        const uint32_t prewarmed = report.prewarm_created_count;
        (void)lazy_take(smoke.window, NULL);
        const BTBHGPUCreationStats before = creation_stats();
        uint8_t *last = NULL;
        for (uint32_t frame = 0u; frame < 6u; ++frame) {
            const Shot shot = {0.0f, true, -1.0f + 0.05f * (float)frame, 0.05f, frame == 0u};
            free(last);
            last = frame_pixels(&smoke, upscale, &shot, frame == 5u);
        }
        const uint64_t made = made_since(&before);
        const uint32_t logged = lazy_take(smoke.window, NULL);
        /* (Not blank: the checker's two colours both drawn, sRGB-encoded.) */
        uint32_t light = 0u;
        uint32_t dark = 0u;
        for (uint32_t index = 0u; index < PIXELS; ++index) {
            light += last[index * 4u] > 180u ? 1u : 0u;
            dark += last[index * 4u] < 140u ? 1u : 0u;
        }
        char name[64];
        (void)snprintf(name, sizeof(name), "prewarm_%s", upscale_names[upscale]);
        for (char *c = name; *c != '\0'; ++c) {
            *c = *c == ' ' ? '_' : *c;
        }
        dump(name, last, OUTPUT_WIDTH, OUTPUT_HEIGHT);
        printf("prewarm, %s: the prewarm made %u objects; 6 frames after it made %llu (lazy log: %u); light %u, dark "
            "%u texels\n", upscale_names[upscale], prewarmed, (unsigned long long)made, logged, light, dark);
        assert(prewarmed > 0u && made == 0u && logged == 0u);
        assert(light > PIXELS / 10u && dark > PIXELS / 10u);
        free(last);
        close_window(&smoke);
    }
}

/* Be The Bullet Hell v2's (f): the sun's shadow off, the spot's own orthographic map along the sun with the occluder's
   share, no spot light; a lit cube on a lit slab. */
static void lean_scene(const SmokeWindow *smoke, Scene *scene) {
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
    scene->post = base_post(UPSCALE_FSR3);
    scene->post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    const float grey[4] = {0.8f, 0.8f, 0.8f, 1.0f};
    const float gold[4] = {1.0f, 0.8f, 0.3f, 1.0f};
    scene_add(scene, batch_of(smoke->meshes[MESH_SLAB], false), origin, 1.0f, grey, NULL);
    const float cube_at[3] = {0.0f, 2.1f, 0.0f};
    scene_add(scene, batch_of(smoke->meshes[MESH_CUBE], false), cube_at, 1.4f, gold, NULL);
    scene->post.temporal_instance_motions = &scene->motions[0][0];
    scene->post.temporal_instance_motion_count = scene->count;
}

/* taau_depth's lean frame draws with _lean_spot; FSR 3's and taau_mv's degrade to _lean_unshadowed. */
static void check_lean(BTBHGPUDevice *device) {
    for (uint32_t which = 1u; which < 5u; ++which) {
        const Upscale upscale = measured[which];
        SmokeWindow smoke = open_window(device, "BTBH upscale r8 smoke (lean)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        Scene scene;
        lean_scene(&smoke, &scene);
        BTBHGPUSceneReport report;
        for (uint32_t frame = 0u; frame < 2u; ++frame) {
            const BTBHGPUResult result = present_scene(&smoke, upscale, &scene, &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "lean present (%s): %s\n", upscale_names[upscale], report.message);
            }
            assert(result == BTBH_GPU_OK);
            assert(report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3);
            BTBHGPUTextureReport copied;
            assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, smoke.frame, &copied) == BTBH_GPU_OK);
            if (frame == 0u) {
                uint32_t named[2] = {0u, 0u};
                (void)lazy_take(smoke.window, named);
                printf("lean (f), %s: its first frame made %u pipelines with production_model_lean_spot.frag and %u with "
                    "production_model_lean_unshadowed.frag\n", upscale_names[upscale], named[0], named[1]);
                /* (fsr3_lite and taau_mv keep FSR 3's six targets, so they degrade as FSR 3 does.) */
                if (upscale == UPSCALE_TAAU_DEPTH) {
                    assert(named[0] > 0u && named[1] == 0u);
                } else {
                    assert(named[0] == 0u && named[1] > 0u);
                }
            }
        }
        uint8_t *pixels = read_texture_rgba8(smoke.window, smoke.frame);
        char name[64];
        (void)snprintf(name, sizeof(name), "lean_%s", upscale_names[upscale]);
        for (char *c = name; *c != '\0'; ++c) {
            *c = *c == ' ' ? '_' : *c;
        }
        dump(name, pixels, OUTPUT_WIDTH, OUTPUT_HEIGHT);
        free(pixels);
        close_window(&smoke);
    }
}

typedef struct StillResult {
    Difference supersampled;
    Difference native;
    double shimmer;
} StillResult;

/* A still scene: 96 frames from a new history; the last against the native frames, and the frame-to-frame change of the
   last 8. */
static StillResult still(SmokeWindow *smoke, Upscale upscale, const uint8_t *reference4, const uint8_t *reference1) {
    StillResult result;
    memset(&result, 0, sizeof(result));
    uint8_t *previous = NULL;
    double change = 0.0;
    for (uint32_t frame = 0u; frame < 96u; ++frame) {
        const Shot shot = {0.0f, false, 0.0f, 0.0f, frame == 0u};
        uint8_t *pixels = frame_pixels(smoke, upscale, &shot, frame >= 88u);
        if (previous != NULL && pixels != NULL) {
            change += compare(pixels, previous).mean / 7.0;
        }
        free(previous);
        previous = pixels;
    }
    result.supersampled = compare(previous, reference4);
    result.native = compare(previous, reference1);
    result.shimmer = change;
    char name[64];
    (void)snprintf(name, sizeof(name), "still_%s", upscale_names[upscale]);
    for (char *c = name; *c != '\0'; ++c) {
        *c = *c == ' ' ? '_' : *c;
    }
    dump(name, previous, OUTPUT_WIDTH, OUTPUT_HEIGHT);
    free(previous);
    return result;
}

/* A pan of 24 frames (0.06 units a frame: about 3 output pixels at the boxes) after 48 still frames; the last 8
   against the native 4-sample frame of each camera. */
static Difference pan(SmokeWindow *smoke, SmokeWindow *big, Upscale upscale) {
    for (uint32_t frame = 0u; frame < 48u; ++frame) {
        const Shot shot = {0.0f, false, 0.0f, 0.0f, frame == 0u};
        (void)frame_pixels(smoke, upscale, &shot, false);
    }
    Difference total;
    memset(&total, 0, sizeof(total));
    for (uint32_t frame = 1u; frame <= 24u; ++frame) {
        const Shot shot = {0.06f * (float)frame, false, 0.0f, 0.0f, false};
        uint8_t *pixels = frame_pixels(smoke, upscale, &shot, frame > 16u);
        if (pixels != NULL) {
            uint8_t *reference = native_supersampled(big, &shot);
            const Difference difference = compare(pixels, reference);
            total.mean += difference.mean / 8.0;
            total.p99 = difference.p99 > total.p99 ? difference.p99 : total.p99;
            total.over8 += difference.over8 / 8.0;
            if (frame == 24u) {
                char name[64];
                (void)snprintf(name, sizeof(name), "pan_%s", upscale_names[upscale]);
                for (char *c = name; *c != '\0'; ++c) {
                    *c = *c == ' ' ? '_' : *c;
                }
                dump(name, pixels, OUTPUT_WIDTH, OUTPUT_HEIGHT);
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
    /* The trail: the box's colour left behind. */
    uint32_t moving;
    uint32_t after[3];   /* 1, 4 and 8 frames after it stopped */
    /* Texels not yet back to the frame without the box (any change past TRAIL_LEVELS: the trail and the uncovered
       floor still converging). */
    uint32_t moving_unsettled;
    uint32_t after_unsettled[3];
} GhostResult;

/* The trail texels of the strip: the box's orange (red high, blue low) where the frame without it has the grey floor,
   red minus blue raised by more than TRAIL_LEVELS. A grey cell between its two greys, converging, keeps red = blue. */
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

/* The box's footprint at x (the native frame with it against without it), dilated by `grow` pixels. */
static bool *footprint(SmokeWindow *native, const uint8_t *without, float x, int grow) {
    const Shot shot = {0.0f, true, x, 0.0f, false};
    uint8_t *with = frame_pixels(native, UPSCALE_NATIVE, &shot, true);
    bool *mask = calloc(PIXELS, sizeof(bool));
    assert(mask != NULL);
    for (int y = 0; y < (int)OUTPUT_HEIGHT; ++y) {
        for (int x0 = 0; x0 < (int)OUTPUT_WIDTH; ++x0) {
            if (max_difference(with, without, (uint32_t)y * OUTPUT_WIDTH + (uint32_t)x0) <= TRAIL_LEVELS) {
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
    return mask;
}

static GhostResult ghost(SmokeWindow *smoke, Upscale upscale, const bool *region) {
    GhostResult result;
    memset(&result, 0, sizeof(result));
    for (uint32_t index = 0u; index < PIXELS; ++index) {
        result.region += region[index] ? 1u : 0u;
    }
    /* The same upscale's frame without the box, converged. */
    uint8_t *background = NULL;
    for (uint32_t frame = 0u; frame < 64u; ++frame) {
        const Shot shot = {0.0f, false, 0.0f, 0.0f, frame == 0u};
        free(background);
        background = frame_pixels(smoke, upscale, &shot, frame == 63u);
    }
    const float end = GHOST_START + GHOST_STEP * (float)(GHOST_FRAMES - 1u);
    for (uint32_t frame = 0u; frame < GHOST_FRAMES; ++frame) {
        const Shot shot = {0.0f, true, GHOST_START + GHOST_STEP * (float)frame, frame == 0u ? 0.0f : GHOST_STEP, false};
        uint8_t *pixels = frame_pixels(smoke, upscale, &shot, frame == GHOST_FRAMES - 1u);
        if (pixels != NULL) {
            result.moving = trail(pixels, background, region);
            result.moving_unsettled = unsettled(pixels, background, region);
            char name[64];
            (void)snprintf(name, sizeof(name), "ghost_moving_%s", upscale_names[upscale]);
            for (char *c = name; *c != '\0'; ++c) {
                *c = *c == ' ' ? '_' : *c;
            }
            dump(name, pixels, OUTPUT_WIDTH, OUTPUT_HEIGHT);
        }
        free(pixels);
    }
    static const uint32_t afters[3] = {1u, 4u, 8u};
    uint32_t taken = 0u;
    for (uint32_t frame = 1u; frame <= 8u; ++frame) {
        const Shot shot = {0.0f, true, end, 0.0f, false};
        const bool read = frame == afters[taken];
        uint8_t *pixels = frame_pixels(smoke, upscale, &shot, read);
        if (read) {
            result.after[taken] = trail(pixels, background, region);
            result.after_unsettled[taken] = unsettled(pixels, background, region);
            if (frame == 1u) {
                char name[64];
                (void)snprintf(name, sizeof(name), "ghost_stopped_%s", upscale_names[upscale]);
                for (char *c = name; *c != '\0'; ++c) {
                    *c = *c == ' ' ? '_' : *c;
                }
                dump(name, pixels, OUTPUT_WIDTH, OUTPUT_HEIGHT);
            }
            taken += 1u;
        }
        free(pixels);
    }
    free(background);
    return result;
}

static void check_pictures(BTBHGPUDevice *device) {
    SmokeWindow native = open_window(device, "BTBH upscale r8 smoke (native)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
    SmokeWindow big = open_window(device, "BTBH upscale r8 smoke (native x2)", 2u * OUTPUT_WIDTH, 2u * OUTPUT_HEIGHT);
    const Shot still_shot = {0.0f, false, 0.0f, 0.0f, true};
    uint8_t *reference4 = native_supersampled(&big, &still_shot);
    uint8_t *reference1 = frame_pixels(&native, UPSCALE_NATIVE, &still_shot, true);
    dump("still_native_4spp", reference4, OUTPUT_WIDTH, OUTPUT_HEIGHT);
    dump("still_native_1spp", reference1, OUTPUT_WIDTH, OUTPUT_HEIGHT);
    const Difference native_gap = compare(reference1, reference4);
    printf("still: the native frame at 1 sample against 4: mean %.2f, p99 %d, %.2f %% past 8 levels\n",
        native_gap.mean, native_gap.p99, native_gap.over8);
    /* The ghost's strip: the box's footprints at its start and end, and the rows and columns between them; its trail
       region the strip less the footprint where it stopped, dilated by 2 pixels. */
    const float end = GHOST_START + GHOST_STEP * (float)(GHOST_FRAMES - 1u);
    bool *start_mask = footprint(&native, reference1, GHOST_START, 0);
    bool *end_mask = footprint(&native, reference1, end, 0);
    bool *end_grown = footprint(&native, reference1, end, 2);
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
    printf("ghost: the box's left edge crosses %d output pixels in %u frames (%.1f a frame); the strip %d x %d\n",
        end_left - start_left, GHOST_FRAMES - 1u, (double)(end_left - start_left) / (double)(GHOST_FRAMES - 1u),
        max_x - min_x + 1, max_y - min_y + 1);
    for (uint32_t which = 0u; which < 5u; ++which) {
        const Upscale upscale = measured[which];
        SmokeWindow smoke = open_window(device, "BTBH upscale r8 smoke", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        const StillResult still_result = still(&smoke, upscale, reference4, reference1);
        printf("still, %s: against native 4 samples mean %.2f, p99 %d, %.2f %% past 8; against native 1 sample mean "
            "%.2f, p99 %d, %.2f %%; frame-to-frame change over the last 8 frames %.3f\n", upscale_names[upscale],
            still_result.supersampled.mean, still_result.supersampled.p99, still_result.supersampled.over8,
            still_result.native.mean, still_result.native.p99, still_result.native.over8, still_result.shimmer);
        if (upscale != UPSCALE_FSR1 && SDL_getenv("BTBH_R8_SMOKE_NO_BOUNDS") == NULL) {
            assert(still_result.supersampled.mean <= CONVERGED_LEVELS);
        }
        const Difference pan_result = pan(&smoke, &big, upscale);
        printf("pan, %s: the last 8 frames against native 4 samples: mean %.2f, worst p99 %d, %.2f %% past 8\n",
            upscale_names[upscale], pan_result.mean, pan_result.p99, pan_result.over8);
        const GhostResult ghost_result = ghost(&smoke, upscale, region);
        printf("ghost, %s: trail texels (of %u in the strip) on the last moving frame %u; 1, 4, 8 frames after it "
            "stopped %u, %u, %u (texels not yet back to the frame without the box: %u; %u, %u, %u)\n",
            upscale_names[upscale], ghost_result.region, ghost_result.moving, ghost_result.after[0],
            ghost_result.after[1], ghost_result.after[2], ghost_result.moving_unsettled,
            ghost_result.after_unsettled[0], ghost_result.after_unsettled[1], ghost_result.after_unsettled[2]);
        close_window(&smoke);
    }
    free(start_mask);
    free(end_mask);
    free(end_grown);
    free(region);
    free(reference4);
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

static int check_cost_log(BTBHGPUDevice *device) {
    for (uint32_t which = 0u; which < 2u; ++which) {
        const Upscale upscale = which == 0u ? UPSCALE_TAAU_DEPTH : UPSCALE_FSR3;
        SmokeWindow smoke = open_window(device, "BTBH upscale r8 smoke (cost log)", OUTPUT_WIDTH, OUTPUT_HEIGHT);
        Scene scene;
        lean_scene(&smoke, &scene);
        Capture capture = capture_begin();
        for (uint32_t frame = 0u; frame < 32u; ++frame) {
            BTBHGPUSceneReport report;
            assert(present_scene(&smoke, upscale, &scene, &report) == BTBH_GPU_OK);
            canvas_present(&smoke);
        }
        char *said = capture_end(&capture);
        uint32_t frames = 0u;
        uint32_t frames_lean = 0u;
        uint32_t frames_taau = 0u;
        uint32_t passes = 0u;
        uint32_t passes_lean = 0u;
        uint32_t passes_taau = 0u;
        cost_lines(said, "BTBH_GPU_COST gpu_ms", "taau_", &frames, &frames_lean, &frames_taau);
        cost_lines(said, "BTBH_GPU_COST_PASSES", "taau_resolve_ms=", &passes, &passes_lean, &passes_taau);
        uint32_t rcas_lines = 0u;
        uint32_t ignored_lines = 0u;
        uint32_t ignored_lean = 0u;
        cost_lines(said, "BTBH_GPU_COST_PASSES", "taau_rcas_ms=", &ignored_lines, &ignored_lean, &rcas_lines);
        printf("cost log, %s's lean frames: %u frame lines (%u tier=lean), %u pass lines (%u tier=lean, %u with "
            "taau_resolve_ms, %u with taau_rcas_ms)\n", upscale_names[upscale], frames, frames_lean, passes,
            passes_lean, passes_taau, rcas_lines);
        assert(frames + passes == 32u && frames == frames_lean && passes == passes_lean && passes > 0u);
        assert(frames_taau == 0u);
        if (upscale == UPSCALE_TAAU_DEPTH) {
            assert(passes_taau == passes && rcas_lines == passes);
            assert(strstr(said, "BTBH_GPU_DIAG_UPSCALE=taau_depth: FSR 3 -> ") != NULL);
        } else {
            assert(passes_taau == 0u && rcas_lines == 0u);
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
    static const char *const round8_names[3] = {
        "production_fsr3_accumulate_lite.comp", "production_taau_resolve.comp", "production_taau_resolve_mv.comp"
    };
    for (int index = 0; index < 3; ++index) {
        char path[1024];
        (void)snprintf(path, sizeof(path), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR, round8_names[index],
            SMOKE_SHADER_EXTENSION);
        if (!SDL_GetPathInfo(path, NULL)) {
            fprintf(stderr, "skipped: no Round 8 shader %s (Metal builds none)\n", path);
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
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_LEAN");
    const char *cost_log = SDL_getenv("BTBH_R8_SMOKE_COST_LOG");
    const bool cost_log_mode = cost_log != NULL && cost_log[0] == '1';
    if (cost_log_mode) {
        /* (Read once a process: set before the device.) */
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
        printf("upscale r8 smoke (cost log) passed\n");
    } else {
        check_lean(device);
        check_prewarm(device);
        check_pictures(device);
        printf("upscale r8 smoke passed\n");
    }
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_UPSCALE");
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    return result;
}
