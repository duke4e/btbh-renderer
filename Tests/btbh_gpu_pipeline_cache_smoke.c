/* btbh_gpu_pipeline_cache_smoke (since 0.27.0): the Vulkan pipeline cache (btbh_gpu.h's BTBHGPUDeviceOptions,
 * btbh_gpu_pipeline_cache.c) on Round 10's scene like Be The Bullet Hell v2's title prewarm (the lean tier with the
 * kaiju spot's share, FSR 1 from half the size, v2's 24 pipeline kinds on its templates, the lifted kinds, smoke, ice,
 * lit particles), a device each step, hidden windows.
 *
 * Every build (no cache needed): a device without a file (OFF, nothing logged, its save a no-op); options with a
 * reserved word set (refused); BTBH_GPU_PIPELINE_CACHE=0 over the host's file (OFF, TURNED_OFF, nothing written); a path
 * past BTBH_GPU_PIPELINE_CACHE_PATH_CAPACITY (UNAVAILABLE, PATH_TOO_LONG); a second live device on a file another holds
 * (UNAVAILABLE, FILE_IN_USE, or the first's own reason when its cache is unusable; the file free again once the first is
 * gone); BTBH_GPU_PIPELINE_CACHE set to a switch's value ("1", "On", " true ", ...: OFF, ENVIRONMENT_INVALID, no such
 * file); the status and save calls' refusals.
 *
 * With an SDL built with patches/sdl-vk-pipeline-cache.patch (on Vulkan), the cache itself, each step a device made
 * with the file, a window, the prewarm, a frame read back, then the device destroyed:
 * - cold (no file): EMPTY, NO_FILE; the prewarm makes the scene's pipelines and saves the file after it (no ".tmp"
 *   left); a second window's prewarm on the same device makes the same pipelines again, which the driver's data
 *   already holds: unchanged, not written; an explicit save with nothing made since: unchanged; whatever the frame
 *   put in the driver's cache unseen (SDL's own blit pipelines) saved at the shutdown;
 * - warm: LOADED, the driver's cache holding about the file's data after the load (the data reached the driver), the
 *   patch's load property "accepted"; the prewarm makes as many pipelines as cold and the frame is cold's, byte for
 *   byte; its save after the prewarm finds the driver's data as the file holds: unchanged, not written (the file's
 *   bytes as before);
 * - the explicit save: a frame with FXAA (pipelines the prewarm didn't make, made lazily), then
 *   btbh_gpu_device_pipeline_cache_save: written, the file larger, no ".tmp"; again: unchanged;
 * - the shutdown's save: a frame with Lanczos (more lazy pipelines), the device destroyed without a save call: the
 *   file larger again;
 * - 13 refused files, each made from the good one: 20 bytes, half its data, 16 bytes appended, another magic, format
 *   version 1 (Round 10's), an older renderer version, a flipped byte of the driver's data, another vendorID, deviceID,
 *   pipelineCacheUUID (a driver update) or Vulkan header version (each with its hash made again), larger than
 *   BTBH_GPU_PIPELINE_CACHE_MAX_BYTES; each REJECTED with its reason, the patch's load property still "empty" (nothing
 *   was handed over), the driver's cache its empty size, the prewarm and the frame as cold, and the file saved good
 *   again after the prewarm; and a folder where the file should be: REJECTED, READ_FAILED, every save failing (the
 *   explicit one BTBH_GPU_DEVICE_FAILURE), a prewarm that makes nothing right after a failure not trying again, no
 *   ".tmp" left;
 * - temporaries ("<file>.<process id>.tmp"): this process's own left behind (written over and renamed: none left),
 *   another process's (untouched);
 * - BTBH_GPU_PIPELINE_CACHE=<file> over the host's other file: the environment's file is used and written, the host's
 *   untouched;
 * - a last warm start: LOADED;
 * - a driver cache that moves while it is read (review M1), through a get_data the test puts in
 *   (btbh_gpu_pipeline_cache_test_get_data): a cache that keeps growing (the prewarm's save and the host's: read twice,
 *   not written), a size past the buffer, a read shorter than the driver's header, a failed read (refused, nothing
 *   written), a cache that grew once (read again, written whole), then LOADED;
 * - concurrent saves with the real driver: 3 cold prewarms while another thread saves all along; every file whole and
 *   LOADED next.
 * Each device's creation logs exactly one "BTBH_GPU_PIPELINE_CACHE ..." line when a file is named, none without.
 * With an unpatched SDL every device with a file is UNAVAILABLE (SDL_UNPATCHED) and writes nothing: the cache part is
 * skipped with a line; on Metal, UNAVAILABLE (NOT_VULKAN).
 *
 * BTBH_CACHE_SMOKE_MODE=bench: one device (the file from BTBH_GPU_PIPELINE_CACHE, if set), a window and one timed
 * prewarm, then a line "CACHE_BENCH state=... device_ms=... load_ms=... prewarm_ms=... pipelines=... creation_ms=...
 * driver_bytes_at_load=... file_bytes=..." (the desktop's cold and warm numbers; a fresh process each).
 * BTBH_CACHE_BENCH (the bench alone, words separated by commas; unset: the bench as before) changes its scene for
 * the cold prewarm of the cel sets (RFC 0036 decision 23, 0.45.0): "desktop" v2's desktop High (the full scene shaders,
 * the sun's shadow map besides the kaiju spot's, HBAO, SMAA), "rc" the radiance cascades on, "flat" no lifted batch
 * (flat ground; the hills otherwise), "fade" v2's height fade warm (the landings' faded copies), "look" the window's
 * cel look on (btbh_gpu_scene_cel_look_defaults) before the prewarm, "cel" the prewarm with
 * BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS, "split" with cel the prewarm without the bit first, then with it (a second
 * line, "CACHE_BENCH_CEL": the other set alone). BTBH_GPU_LOG_LAZY_CREATION=1 lists each creation with its time;
 * BTBH_CACHE_BENCH_SHADER_DIR takes the shaders from another folder (another build's, for an A/B of their files).
 * The files go in BTBH_CACHE_SMOKE_DIR (default pipeline-cache-smoke beside the executable). It needs a GPU and the
 * production shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_present.h"
#include "btbh_gpu_smoke_meshes.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <process.h>
static unsigned long process_id(void) {
    return (unsigned long)_getpid();
}
#else
#include <unistd.h>
static unsigned long process_id(void) {
    return (unsigned long)getpid();
}
#endif

#define SMOKE_SKIP 77
#define WINDOW_WIDTH 320u
#define WINDOW_HEIGHT 180u
#define RENDER_WIDTH (WINDOW_WIDTH / 2u)
#define RENDER_HEIGHT (WINDOW_HEIGHT / 2u)
#define MAX_BATCHES 256u
#define PATCH_LOAD_PROPERTY "SDL.gpu.device.vulkan.btbh_pipeline_cache_load"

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

/* ------------------------------------------------------------------------------------ the log */

/* The cache's lines (BTBH_GPU_PIPELINE_CACHE ...) since the last reset: the load lines and every line. */
static uint32_t load_lines;
static uint32_t cache_lines;
static char last_load_line[1600];
static SDL_LogOutputFunction default_log;
static void *default_log_data;

static void SDLCALL capture_log(void *userdata, int category, SDL_LogPriority priority, const char *message) {
    (void)userdata;
    if (message != NULL && strncmp(message, "BTBH_GPU_PIPELINE_CACHE", 23u) == 0) {
        cache_lines += 1u;
        if (strstr(message, "): loaded:") != NULL || strstr(message, "): empty (") != NULL ||
            strstr(message, "): rejected (") != NULL || strstr(message, "): unavailable (") != NULL ||
            strstr(message, "): off (") != NULL) {
            load_lines += 1u;
            (void)snprintf(last_load_line, sizeof(last_load_line), "%s", message);
        }
    }
    if (message != NULL && strncmp(message, "BTBH_GPU_LAZY ", 14u) == 0) {
        return;
    }
    if (default_log != NULL) {
        default_log(default_log_data, category, priority, message);
    }
}

/* ------------------------------------------------------------------------------------ the scene (Round 10's) */

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *cube;
    BTBHGPUModel *skinned;
    BTBHGPUAnimationLibrary *animation;
    BTBHGPUTexture *frame;
    BTBHGPUTexture *detail_albedo;
    BTBHGPUTexture *table_layers;
    BTBHGPUTexture *heightfield;
} SmokeWindow;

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

static SmokeCamera look_at(const float eye[3], const float centre[3], float fov_y, const float projection[16]) {
    SmokeCamera camera;
    memset(&camera, 0, sizeof(camera));
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    float forward[3] = {centre[0] - eye[0], centre[1] - eye[1], centre[2] - eye[2]};
    normalize3(forward);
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
    const float near_plane = 0.1f;
    const float far_plane = 50.0f;
    const float h = 1.0f / tanf(0.5f * fov_y);
    const float r = far_plane / (near_plane - far_plane);
    const float perspective[16] = {
        h * ((float)WINDOW_HEIGHT / (float)WINDOW_WIDTH), 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * near_plane, 0.0f,
    };
    multiply(projection != NULL ? projection : perspective, view, camera.view_projection);
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(camera.position));
    return camera;
}

static void orthographic(float half, float out[16]) {
    const float rcp = 1.0f / half;
    const float range = 1.0f / (1.0f - 30.0f);
    const float matrix[16] = {
        rcp, 0.0f, 0.0f, 0.0f,
        0.0f, rcp, 0.0f, 0.0f,
        0.0f, 0.0f, range, 0.0f,
        0.0f, 0.0f, range * 1.0f, 1.0f,
    };
    memcpy(out, matrix, sizeof(matrix));
}

/* A flat ambient and a sun, the sun's shadow off, and v2's kaiju spot (the lean tier's (f) frame). */
static BTBHGPUSceneLighting scene_lighting(void) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    float to_sun[3] = {8.0f, 6.0f, 3.0f};
    normalize3(to_sun);
    lighting.ambient_red = 0.8f;
    lighting.ambient_green = 0.85f;
    lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = 0.3f;
    lighting.directional_energy = 2.0f;
    lighting.directional_red = 1.0f;
    lighting.directional_green = 0.9f;
    lighting.directional_blue = 0.8f;
    lighting.directional_x = -to_sun[0];
    lighting.directional_y = -to_sun[1];
    lighting.directional_z = -to_sun[2];
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    lighting.spot_outer_cutoff = 0.0f;
    const float centre[3] = {0.0f, 1.0f, 0.0f};
    const float eye[3] = {centre[0] + to_sun[0] * 8.0f, centre[1] + to_sun[1] * 8.0f, centre[2] + to_sun[2] * 8.0f};
    float projection[16];
    orthographic(2.0f, projection);
    const SmokeCamera light = look_at(eye, centre, 1.0f, projection);
    memcpy(lighting.spot_shadow_view_projection, light.view_projection, sizeof(lighting.spot_shadow_view_projection));
    lighting.spot_position_x = eye[0];
    lighting.spot_position_y = eye[1];
    lighting.spot_position_z = eye[2];
    lighting.spot_direction_x = -to_sun[0];
    lighting.spot_direction_y = -to_sun[1];
    lighting.spot_direction_z = -to_sun[2];
    lighting.spot_range = 8.0f;
    lighting.spot_energy = 0.0f;
    lighting.spot_shadow_enabled = 1u;
    lighting.spot_shadow_softness = 1.0f;
    lighting.spot_occluder_shadow_strength = 0.8f;
    lighting.spot_occluder_shadow_reach = 10000.0f;
    lighting.spot_occluder_flags =
        (uint8_t)(BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY | BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC);
    return lighting;
}

static BTBHGPUScenePost scene_post(void) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_ACES;
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR1;
    post.flags = (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    return post;
}

/* v2's PipelineKind (gpu.rs): skinned, blend, depth, transparent, cull, the stencil (compare, fail, depth fail, pass,
   reference, mask), unlit. */
typedef struct Kind {
    uint8_t animated;
    uint8_t blend;
    uint8_t depth;
    uint8_t transparent;
    uint8_t cull;
    uint8_t stencil[6];
    uint8_t unlit;
} Kind;

/* PREWARM_KINDS, then PREWARM_EXTRA (v2 gpu.rs, 2026-11-30). */
static const Kind v2_kinds[] = {
    {0, 0, 1, 1, 0, {0, 0, 0, 2, 0, 255}, 1},
    {0, 0, 1, 1, 2, {0, 0, 0, 2, 0, 255}, 1},
    {0, 0, 1, 1, 2, {0, 0, 0, 2, 0, 255}, 2},
    {0, 0, 4, 0, 2, {0, 0, 0, 2, 0, 255}, 0},
    {0, 0, 4, 0, 2, {0, 0, 0, 2, 0, 255}, 1},
    {0, 0, 4, 0, 2, {0, 0, 0, 2, 1, 255}, 1},
    {0, 1, 1, 1, 0, {0, 0, 0, 2, 0, 255}, 1},
    {1, 0, 2, 1, 0, {3, 0, 0, 0, 1, 255}, 1},
    {1, 0, 2, 1, 2, {0, 0, 0, 2, 0, 255}, 1},
    {1, 0, 2, 1, 2, {3, 0, 0, 0, 1, 255}, 1},
    {1, 0, 4, 0, 0, {0, 0, 0, 2, 1, 255}, 0},
    {1, 0, 4, 0, 2, {0, 0, 0, 2, 0, 255}, 0},
    {1, 0, 4, 0, 2, {0, 0, 0, 2, 1, 255}, 0},
    {1, 1, 2, 1, 0, {0, 0, 0, 2, 1, 255}, 1},
    {1, 1, 2, 1, 2, {0, 0, 0, 2, 1, 255}, 1},
    {0, 0, 1, 1, 0, {0, 0, 0, 2, 0, 255}, 0},
    {0, 1, 2, 1, 0, {3, 0, 0, 0, 1, 255}, 1},
    {0, 0, 4, 0, 0, {0, 0, 0, 2, 0, 255}, 0},
    {1, 0, 4, 0, 0, {0, 0, 0, 2, 0, 255}, 0},
    {0, 0, 2, 1, 0, {0, 0, 0, 2, 0, 255}, 1},
    {1, 0, 1, 1, 2, {0, 0, 0, 2, 2, 255}, 1},
    {1, 0, 1, 1, 2, {3, 0, 0, 0, 2, 255}, 1},
    {0, 0, 1, 1, 2, {0, 0, 0, 2, 0, 255}, 0},
    {1, 0, 1, 1, 0, {3, 0, 0, 0, 2, 255}, 1},
};

/* LIFTED_KINDS (the Height terrain's). */
static const Kind lifted_kinds[] = {
    {0, 0, 4, 0, 2, {0, 0, 0, 2, 0, 255}, 0},
    {0, 1, 1, 1, 0, {0, 0, 0, 2, 0, 255}, 1},
    {0, 0, 1, 1, 0, {0, 0, 0, 2, 0, 255}, 1},
    {0, 0, 1, 1, 2, {0, 0, 0, 2, 0, 255}, 1},
    {0, 0, 1, 1, 0, {0, 0, 0, 2, 0, 255}, 0},
    {0, 1, 2, 1, 0, {3, 0, 0, 0, 1, 255}, 1},
};

static const Kind soft_smoke_kind = {0, 0, 1, 1, 0, {0, 0, 0, 2, 0, 255}, 3};

static BTBHGPUSceneGeometryBatch applied(const Kind *kind, BTBHGPUSceneGeometryBatch batch) {
    batch.blend_mode = (BTBHGPUSceneBlendMode)kind->blend;
    batch.depth_compare = (BTBHGPUSceneDepthCompare)kind->depth;
    batch.transparency_enabled = kind->transparent;
    batch.cull_mode = (BTBHGPUSceneCullMode)kind->cull;
    batch.stencil_compare = (BTBHGPUSceneDepthCompare)kind->stencil[0];
    batch.stencil_fail = (BTBHGPUSceneStencilOperation)kind->stencil[1];
    batch.stencil_depth_fail = (BTBHGPUSceneStencilOperation)kind->stencil[2];
    batch.stencil_pass = (BTBHGPUSceneStencilOperation)kind->stencil[3];
    batch.stencil_reference = kind->stencil[4];
    batch.stencil_mask = kind->stencil[5];
    batch.unlit_enabled = kind->unlit;
    return batch;
}

typedef struct CacheScene {
    SmokeCamera camera;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
    BTBHGPUSceneWorldDetail detail;
    BTBHGPUSceneWorldDetailTableEntry entry;
    BTBHGPUSceneWorldDetailTable table;
    BTBHGPUSceneHeightLift lifts[2];
    float instances[MAX_BATCHES][24];
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    /* The frame's own draws first (frame_count of them), then the prewarm's extension. */
    uint32_t frame_count;
    uint32_t count;
} CacheScene;

static BTBHGPUSceneGeometryBatch base_batch(void) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.material_slot = -1;
    batch.albedo_red = 255u;
    batch.albedo_green = 255u;
    batch.albedo_blue = 255u;
    batch.albedo_alpha = 255u;
    batch.uv_scale_x = 1.0f;
    batch.uv_scale_y = 1.0f;
    batch.roughness = 0.6f;
    batch.occlusion = 1.0f;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    batch.stencil_mask = 255u;
    batch.spot_shadow_visible = 1u;
    return batch;
}

static BTBHGPUSceneGeometryBatch cube_batch(const SmokeWindow *smoke) {
    BTBHGPUSceneGeometryBatch batch = base_batch();
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = smoke->cube;
    return batch;
}

static BTBHGPUSceneGeometryBatch skinned_batch(const SmokeWindow *smoke) {
    BTBHGPUSceneGeometryBatch batch = base_batch();
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
    batch.model = smoke->skinned;
    batch.animation_library = smoke->animation;
    batch.animation_index = 0u;
    batch.animation_time = 0.1f;
    return batch;
}

static void add(CacheScene *scene, BTBHGPUSceneGeometryBatch batch, float x, float y, float z, float s,
    const float rgba[4]) {
    assert(scene->count < MAX_BATCHES);
    const uint32_t index = scene->count;
    float *out = scene->instances[index];
    memset(out, 0, 24 * sizeof(float));
    out[0] = s;
    out[5] = s;
    out[10] = s;
    out[12] = x;
    out[13] = y;
    out[14] = z;
    out[15] = 1.0f;
    memcpy(&out[16], rgba, 4 * sizeof(float));
    batch.first_instance = index;
    batch.instance_count = 1u;
    scene->batches[index] = batch;
    scene->count += 1u;
}

/* The bench's BTBH_CACHE_BENCH "flat" (run_bench): no lifted batch, as v2 on flat ground. Off in the smoke. */
static bool bench_flat;

/* Builds the scene in place (its batches point into it). */
static void build_scene(const SmokeWindow *smoke, CacheScene *scene) {
    memset(scene, 0, sizeof(*scene));
    const float eye[3] = {-2.4f, 6.0f, 6.2f};
    const float centre[3] = {-1.0f, 0.0f, 0.0f};
    scene->camera = look_at(eye, centre, 0.8f, NULL);
    scene->lighting = scene_lighting();
    scene->post = scene_post();
    scene->detail.albedo_texture = smoke->detail_albedo;
    scene->detail.level_tile[0] = 1.0f;
    scene->detail.level_tile[1] = 1.0f;
    scene->detail.wall_tile[0] = 1.0f;
    scene->detail.wall_tile[1] = 1.0f;
    scene->entry.level_tile[0] = 1.0f;
    scene->entry.level_tile[1] = 1.0f;
    scene->entry.wall_tile[0] = 1.0f;
    scene->entry.wall_tile[1] = 1.0f;
    scene->table.map_layers = smoke->table_layers;
    scene->table.entries = &scene->entry;
    scene->table.entry_count = 1u;
    for (uint32_t index = 0u; index < 2u; ++index) {
        scene->lifts[index].heightfield = smoke->heightfield;
        scene->lifts[index].world_to_uv[0] = 0.1f;
        scene->lifts[index].world_to_uv[1] = 0.1f;
        scene->lifts[index].world_to_uv[2] = 0.5f;
        scene->lifts[index].world_to_uv[3] = 0.5f;
        scene->lifts[index].height_scale = 1.0f;
        scene->lifts[index].flags = index == 1u ? (uint32_t)BTBH_GPU_SCENE_HEIGHT_LIFT_KEEP_NORMALS : 0u;
    }
    static const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    static const float slate[4] = {0.6f, 0.65f, 0.7f, 1.0f};
    static const float gold[4] = {1.0f, 0.8f, 0.3f, 1.0f};
    /* The frame's draws: a ground slab, a gold box, the skinned quad, a see-through unlit disc, a box with the table,
       one with the world detail, a lifted box, a prepassed box and a glass box. */
    BTBHGPUSceneGeometryBatch slab = cube_batch(smoke);
    slab.spot_shadow_visible = 0u;
    add(scene, slab, 0.0f, -0.05f, 0.0f, 8.0f, slate);
    scene->instances[scene->count - 1u][5] = 0.1f;
    add(scene, cube_batch(smoke), 0.0f, 1.1f, 0.0f, 1.4f, gold);
    add(scene, skinned_batch(smoke), -2.0f, 0.0f, 1.0f, 1.2f, white);
    BTBHGPUSceneGeometryBatch disc = cube_batch(smoke);
    disc.unlit_enabled = 1u;
    disc.transparency_enabled = 1u;
    disc.albedo_alpha = 102u;
    disc.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
    disc.spot_shadow_visible = 0u;
    disc.flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
    add(scene, disc, -1.5f, 0.02f, 1.0f, 1.2f, white);
    BTBHGPUSceneGeometryBatch tabled = cube_batch(smoke);
    tabled.world_detail_table = &scene->table;
    add(scene, tabled, -3.5f, 0.5f, -2.0f, 1.0f, white);
    BTBHGPUSceneGeometryBatch detailed = cube_batch(smoke);
    detailed.world_detail = &scene->detail;
    add(scene, detailed, 2.5f, 0.5f, -2.0f, 1.0f, white);
    if (!bench_flat) {
        BTBHGPUSceneGeometryBatch lifted = cube_batch(smoke);
        lifted.height_lift = &scene->lifts[0];
        lifted.flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
        lifted.spot_shadow_visible = 0u;
        add(scene, lifted, -1.0f, 0.0f, -2.5f, 0.8f, white);
    }
    BTBHGPUSceneGeometryBatch prepassed = cube_batch(smoke);
    prepassed.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
    add(scene, prepassed, -3.0f, 0.4f, 2.0f, 0.8f, slate);
    BTBHGPUSceneGeometryBatch glass = cube_batch(smoke);
    glass.transparency_enabled = 1u;
    glass.albedo_alpha = 140u;
    glass.spot_shadow_visible = 0u;
    add(scene, glass, 1.5f, 1.0f, 2.5f, 1.0f, gold);
    scene->frame_count = scene->count;
    /* v2's extension: each kind on its templates (the plain one, the table's, the world detail's, a prepassed one; the
       skinned model for the skinned kinds). */
    BTBHGPUSceneGeometryBatch templates[5];
    uint8_t animated[5];
    templates[0] = cube_batch(smoke);
    templates[1] = tabled;
    templates[2] = detailed;
    templates[3] = prepassed;
    templates[4] = skinned_batch(smoke);
    animated[0] = animated[1] = animated[2] = animated[3] = 0u;
    animated[4] = 1u;
    for (uint32_t kind = 0u; kind < SDL_arraysize(v2_kinds); ++kind) {
        for (uint32_t template_index = 0u; template_index < 5u; ++template_index) {
            if (animated[template_index] == v2_kinds[kind].animated) {
                add(scene, applied(&v2_kinds[kind], templates[template_index]), 0.0f, 0.0f, 0.0f, 1.0f, white);
            }
        }
    }
    BTBHGPUSceneGeometryBatch soft = applied(&soft_smoke_kind, templates[0]);
    soft.surface_variant = BTBH_GPU_SCENE_SURFACE_SOFT_PARTICLE;
    soft.surface_parameters0[0] = 0.6f;
    add(scene, soft, 0.0f, 0.0f, 0.0f, 1.0f, white);
    for (uint32_t kind = 0u; kind < (bench_flat ? 0u : (uint32_t)SDL_arraysize(lifted_kinds)); ++kind) {
        for (uint32_t base = 0u; base < 2u; ++base) {
            for (uint32_t lift = 0u; lift < 2u; ++lift) {
                BTBHGPUSceneGeometryBatch batch = applied(&lifted_kinds[kind], templates[base]);
                batch.height_lift = &scene->lifts[lift];
                batch.billboard_mode = 0u;
                batch.flags |= (uint8_t)BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
                batch.spot_shadow_visible = 0u;
                add(scene, batch, 0.0f, 0.0f, 0.0f, 1.0f, white);
            }
        }
    }
    BTBHGPUSceneGeometryBatch ice = templates[0];
    ice.surface_variant = BTBH_GPU_SCENE_SURFACE_ICE;
    add(scene, ice, 0.0f, 0.0f, 0.0f, 1.0f, white);
    const uint32_t before_copies = scene->count;
    for (uint32_t index = 0u; index < before_copies; ++index) {
        const BTBHGPUSceneGeometryBatch b = scene->batches[index];
        if (b.transparency_enabled != 0u && b.unlit_enabled != 0u && b.flags2 == 0u &&
            b.surface_variant != BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE) {
            BTBHGPUSceneGeometryBatch copy = b;
            copy.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK;
            add(scene, copy, 0.0f, 0.0f, 0.0f, 1.0f, white);
        }
    }
    BTBHGPUSceneGeometryBatch particle = applied(&soft_smoke_kind, templates[0]);
    particle.unlit_enabled = 0u;
    particle.surface_variant = BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE;
    particle.surface_parameters0[0] = 0.6f;
    particle.surface_parameters0[3] = 0.5f;
    particle.surface_parameters1[0] = 0.6f;
    particle.surface_parameters1[1] = 0.35f;
    particle.surface_parameters1[2] = 1.5f;
    particle.flags |= (uint8_t)BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT;
    add(scene, particle, 0.0f, 0.0f, 0.0f, 1.0f, white);
    particle.flags |= (uint8_t)BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW;
    particle.surface_parameters1[3] = 1.0f;
    add(scene, particle, 0.0f, 0.0f, 0.0f, 1.0f, white);
}

static BTBHGPUCustomMesh *create_cube(BTBHGPUWindow *window) {
    static const float faces[6][3] = {
        {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1},
    };
    float vertices[24][24];
    uint32_t indices[36];
    memset(vertices, 0, sizeof(vertices));
    for (uint32_t face = 0u; face < 6u; ++face) {
        const float *n = faces[face];
        const float u[3] = {n[1], n[2], n[0]};
        float v[3];
        cross3(n, u, v);
        for (uint32_t corner = 0u; corner < 4u; ++corner) {
            const float su = (corner == 1u || corner == 2u) ? 0.5f : -0.5f;
            const float sv = corner >= 2u ? 0.5f : -0.5f;
            float *vertex = vertices[face * 4u + corner];
            for (int axis = 0; axis < 3; ++axis) {
                vertex[axis] = 0.5f * n[axis] + su * u[axis] + sv * v[axis];
                vertex[3 + axis] = n[axis];
                vertex[8 + axis] = u[axis];
            }
            vertex[6] = su + 0.5f;
            vertex[7] = sv + 0.5f;
            vertex[11] = 1.0f;
            for (int channel = 12; channel < 16; ++channel) {
                vertex[channel] = 1.0f;
            }
            vertex[20] = 1.0f;
        }
        const uint32_t base = face * 4u;
        const uint32_t reversed[6] = {base, base + 2u, base + 1u, base, base + 3u, base + 2u};
        memcpy(&indices[face * 6u], reversed, sizeof(reversed));
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = smoke_custom_mesh_create(window, vertices, (uint32_t)sizeof(vertices), 24u, indices, 36u,
        &report);
    if (mesh == NULL) {
        fprintf(stderr, "cube: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
}

static SmokeWindow open_window(BTBHGPUDevice *device, const char *title) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    const BTBHGPUWindowDescriptor descriptor = {
        .title = title,
        .width = WINDOW_WIDTH,
        .height = WINDOW_HEIGHT,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    smoke.window = btbh_gpu_window_create(&descriptor, &report);
    assert(smoke.window != NULL);
    assert(btbh_gpu_window_claim(device, smoke.window, &report) == BTBH_GPU_OK);
    smoke.cube = create_cube(smoke.window);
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
    smoke.animation = btbh_gpu_animation_library_load(BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-quad.gltf", &animation_report);
    assert(smoke.animation != NULL);
    BTBHGPUTextureReport texture_report;
    smoke.frame = btbh_gpu_window_render_target_create(smoke.window, WINDOW_WIDTH, WINDOW_HEIGHT,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.frame != NULL);
    uint8_t albedo[4 * 4 * 4];
    uint8_t layer[4 * 4 * 4];
    for (uint32_t index = 0u; index < 16u; ++index) {
        albedo[index * 4u + 0u] = (uint8_t)(120u + 60u * (index % 2u));
        albedo[index * 4u + 1u] = (uint8_t)(160u - 40u * (index % 3u));
        albedo[index * 4u + 2u] = (uint8_t)(90u + 80u * (index % 4u));
        albedo[index * 4u + 3u] = 255u;
        layer[index * 4u + 0u] = (uint8_t)(100u + 50u * (index % 2u));
        layer[index * 4u + 1u] = (uint8_t)(150u - 40u * (index % 3u));
        layer[index * 4u + 2u] = (uint8_t)(140u + 30u * (index % 4u));
        layer[index * 4u + 3u] = 255u;
    }
    smoke.detail_albedo = btbh_gpu_window_texture_create_rgba8_ex(smoke.window, albedo, 4u, 4u, 0u,
        BTBH_GPU_TEXTURE_FILTER_NEAREST, BTBH_GPU_TEXTURE_WRAP_REPEAT, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB, &texture_report);
    assert(smoke.detail_albedo != NULL);
    const uint8_t *layers[1] = {layer};
    smoke.table_layers = btbh_gpu_window_texture_array_create_rgba8_ex(smoke.window, layers, 4u, 4u, 1u, 0u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &texture_report);
    assert(smoke.table_layers != NULL);
    const float heights[4] = {0.4f, 0.6f, 0.5f, 0.7f};
    smoke.heightfield = btbh_gpu_window_heightfield_create(smoke.window, heights, 2u, 2u, &texture_report);
    assert(smoke.heightfield != NULL);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->frame);
    btbh_gpu_texture_destroy(smoke->detail_albedo);
    btbh_gpu_texture_destroy(smoke->table_layers);
    btbh_gpu_texture_destroy(smoke->heightfield);
    btbh_gpu_custom_mesh_destroy(smoke->cube);
    btbh_gpu_model_destroy(smoke->skinned);
    btbh_gpu_animation_library_destroy(smoke->animation);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

static uint8_t *read_texture(BTBHGPUWindow *window, BTBHGPUTexture *texture) {
    SDL_GPUDevice *device = window->device->gpu;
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
    uint8_t *pixels = (uint8_t *)malloc(size);
    assert(pixels != NULL);
    const void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(mapped != NULL);
    memcpy(pixels, mapped, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    return pixels;
}

static uint64_t pipelines_of(const BTBHGPUCreationStats *stats) {
    return stats->graphics_pipelines + stats->compute_pipelines;
}

typedef struct PrewarmResult {
    uint32_t created;
    uint64_t pipelines;
    uint64_t creation_nanoseconds;
    double milliseconds;
} PrewarmResult;

static void prewarm_scene_flags(SmokeWindow *smoke, const CacheScene *scene, uint8_t flags, PrewarmResult *out) {
    memset(out, 0, sizeof(*out));
    BTBHGPUScenePost post = scene->post;
    post.prewarm_flags = flags;
    BTBHGPUCreationStats before;
    btbh_gpu_creation_stats(&before);
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const uint64_t started = SDL_GetTicksNS();
    const BTBHGPUResult result = btbh_gpu_window_scene_prewarm(smoke->window, shader_paths[0], shader_paths[1],
        shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT,
        &scene->lighting, &post, scene->batches, scene->count, &report);
    out->milliseconds = (double)(SDL_GetTicksNS() - started) / 1000000.0;
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "prewarm: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    out->created = report.prewarm_created_count;
    BTBHGPUCreationStats after;
    btbh_gpu_creation_stats(&after);
    out->pipelines = pipelines_of(&after) - pipelines_of(&before);
    out->creation_nanoseconds = after.nanoseconds - before.nanoseconds;
}

static void prewarm_scene(SmokeWindow *smoke, const CacheScene *scene, PrewarmResult *out) {
    prewarm_scene_flags(smoke, scene, (uint8_t)BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS, out);
}

/* A frame of the scene's own draws with `post` (NULL: the scene's), copied out and read back; *made gets the
   pipelines it made (the scene's own post after its prewarm: none). */
static uint8_t *frame(SmokeWindow *smoke, const CacheScene *scene, const BTBHGPUScenePost *post, uint64_t *made) {
    BTBHGPUCreationStats before;
    btbh_gpu_creation_stats(&before);
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = smoke_present_instances(smoke->window, shader_paths[0], shader_paths[1],
        shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, post != NULL ? post : &scene->post, &scene->instances[0][0], scene->frame_count,
        scene->frame_count, scene->batches, scene->frame_count, 20u, 24u, 30u, 255u, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "frame: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    BTBHGPUTextureReport copied;
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    uint8_t *pixels = read_texture(smoke->window, smoke->frame);
    BTBHGPUCreationStats after;
    btbh_gpu_creation_stats(&after);
    *made = pipelines_of(&after) - pipelines_of(&before);
    return pixels;
}

static void expect_same_pixels(const char *what, const uint8_t *a, const uint8_t *b) {
    const size_t size = (size_t)WINDOW_WIDTH * WINDOW_HEIGHT * 4u;
    size_t differ = 0u;
    for (size_t index = 0u; index < size; index += 4u) {
        differ += memcmp(a + index, b + index, 4u) != 0 ? 1u : 0u;
    }
    if (differ != 0u) {
        fprintf(stderr, "%s: %zu pixels differ from the cold run's\n", what, differ);
    }
    assert(differ == 0u);
}

static uint32_t drawn_pixels(const uint8_t *pixels) {
    uint32_t drawn = 0u;
    for (size_t index = 0u; index < (size_t)WINDOW_WIDTH * WINDOW_HEIGHT; ++index) {
        const uint8_t *p = pixels + index * 4u;
        drawn += (abs((int)p[0] - 20) > 8 || abs((int)p[1] - 24) > 8 || abs((int)p[2] - 30) > 8) ? 1u : 0u;
    }
    return drawn;
}

static bool load_shader_paths(void) {
    /* (The bench alone: BTBH_CACHE_BENCH_SHADER_DIR, another build's shaders, for an A/B of their files.) */
    const char *bench = SDL_getenv("BTBH_CACHE_SMOKE_MODE");
    const char *other =
        bench != NULL && strcmp(bench, "bench") == 0 ? SDL_getenv("BTBH_CACHE_BENCH_SHADER_DIR") : NULL;
    const char *dir = other != NULL && other[0] != '\0' ? other : BTBH_GPU_SMOKE_SHADER_DIR;
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", dir, shader_names[index],
            SMOKE_SHADER_EXTENSION);
        size_t size = 0u;
        void *bytes = SDL_LoadFile(shader_paths[index], &size);
        if (bytes == NULL) {
            fprintf(stderr, "missing shader %s\n", shader_paths[index]);
            return false;
        }
        SDL_free(bytes);
    }
    return true;
}

/* ------------------------------------------------------------------------------------ files */

static char smoke_dir[900];

static void path_in_dir(char *out, size_t capacity, const char *name) {
    (void)snprintf(out, capacity, "%s/%s", smoke_dir, name);
}

static bool exists(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info);
}

/* This process's temporary beside `path` ("<file>.<process id>.tmp"). */
static void temporary_of(const char *path, char *out, size_t capacity) {
    (void)snprintf(out, capacity, "%s.%lu.tmp", path, process_id());
}

static bool temporary_exists(const char *path) {
    char temporary[1200];
    temporary_of(path, temporary, sizeof(temporary));
    return exists(temporary);
}

static uint8_t *read_file(const char *path, size_t *size) {
    *size = 0u;
    return (uint8_t *)SDL_LoadFile(path, size);
}

static void write_file(const char *path, const uint8_t *bytes, size_t size) {
    SDL_IOStream *stream = SDL_IOFromFile(path, "wb");
    assert(stream != NULL);
    assert(size == 0u || SDL_WriteIO(stream, bytes, size) == size);
    assert(SDL_CloseIO(stream));
}

static void put32(uint8_t *at, uint32_t value) {
    for (uint32_t index = 0u; index < 4u; ++index) {
        at[index] = (uint8_t)(value >> (8u * index));
    }
}

static uint64_t get64(const uint8_t *at) {
    uint64_t value = 0u;
    for (uint32_t index = 0u; index < 8u; ++index) {
        value |= (uint64_t)at[index] << (8u * index);
    }
    return value;
}

/* The file's hash (bytes 40..47) made again over its driver data. */
static void rehash(uint8_t *bytes, size_t size) {
    const uint64_t hash = btbh_gpu_pipeline_cache_hash(bytes + 48u, size - 48u);
    for (uint32_t index = 0u; index < 8u; ++index) {
        bytes[40u + index] = (uint8_t)(hash >> (8u * index));
    }
}

/* A good file: the renderer's header, its sizes and hash, the driver's header with the device's ids. */
static void expect_good_file(const char *path) {
    size_t size = 0u;
    uint8_t *bytes = read_file(path, &size);
    assert(bytes != NULL && size > 48u + 32u);
    assert(memcmp(bytes, "BTBHVKPC", 8u) == 0);
    assert(bytes[8] == 2u && bytes[12] == 48u);
    assert(bytes[16] == BTBH_GPU_VERSION_MAJOR && bytes[20] == BTBH_GPU_VERSION_MINOR &&
        bytes[24] == BTBH_GPU_VERSION_PATCH);
    assert(get64(bytes + 32u) == (uint64_t)(size - 48u));
    assert(get64(bytes + 40u) == btbh_gpu_pipeline_cache_hash(bytes + 48u, size - 48u));
    SDL_free(bytes);
    assert(!temporary_exists(path));
}

/* ------------------------------------------------------------------------------------ steps */

static BTBHGPUDevice *make_device(const char *host_path, const uint64_t *reserved, BTBHGPUDeviceReport *report) {
    BTBHGPUDeviceDescriptor descriptor;
    memset(&descriptor, 0, sizeof(descriptor));
    descriptor.backend = SMOKE_BACKEND;
    BTBHGPUDeviceOptions options;
    memset(&options, 0, sizeof(options));
    options.pipeline_cache_path = host_path;
    if (reserved != NULL) {
        options.reserved[3] = *reserved;
    }
    memset(report, 0, sizeof(*report));
    return btbh_gpu_device_create_ex(&descriptor, &options, report);
}

static void read_status(BTBHGPUDevice *device, BTBHGPUPipelineCacheStatus *status) {
    memset(status, 0xcd, sizeof(*status));
    assert(btbh_gpu_device_pipeline_cache_status(device, status) == BTBH_GPU_OK);
}

/* The cache's 2 s (the prewarms' save throttle and size look) on the smoke's own clock
   (btbh_gpu_pipeline_cache_test_clock): it stands still unless the smoke moves it on, so a check that a prewarm comes
   within 2 s of a save or a look holds however slowly a loaded machine runs (the release check's failure: a second
   window's prewarm saved, 2 s after the first one's save). The concurrent saves keep SDL_GetTicksNS (another thread
   saves there). */
static uint64_t smoke_clock_now;

static uint64_t SDLCALL smoke_clock(void) {
    return smoke_clock_now;
}

/* From now on `device`'s 2 s read the smoke's clock, stopped at SDL_GetTicksNS's now (never below the times the
   cache took before, its load's). Nothing without a usable cache. */
static void stop_cache_clock(BTBHGPUDevice *device) {
    smoke_clock_now = SDL_GetTicksNS();
    (void)btbh_gpu_pipeline_cache_test_clock(device, smoke_clock);
}

static void move_cache_clock(uint64_t nanoseconds) {
    smoke_clock_now += nanoseconds;
}

typedef struct Step {
    BTBHGPUPipelineCacheStatus at_create;
    BTBHGPUPipelineCacheStatus after_prewarm;
    BTBHGPUPipelineCacheStatus after;
    char patch_load[160];
    uint32_t load_lines;
    PrewarmResult prewarm;
    uint8_t *pixels;
} Step;

/* A step: a device made with `host_path` (its cache's 2 s on the smoke's stopped clock), its status, a window's prewarm
   (its status), a frame (no creation), the status, the window closed, the device destroyed. `extra`, when given, runs
   before the window closes. */
typedef void (*StepExtra)(BTBHGPUDevice *device, SmokeWindow *smoke, const CacheScene *scene, Step *step);

static void run_step(const char *label, const char *host_path, StepExtra extra, Step *out) {
    memset(out, 0, sizeof(*out));
    load_lines = 0u;
    BTBHGPUDeviceReport report;
    BTBHGPUDevice *device = make_device(host_path, NULL, &report);
    if (device == NULL) {
        fprintf(stderr, "%s: no device: %s\n", label, report.message);
    }
    assert(device != NULL);
    stop_cache_clock(device);
    out->load_lines = load_lines;
    read_status(device, &out->at_create);
    (void)snprintf(out->patch_load, sizeof(out->patch_load), "%s",
        SDL_GetStringProperty(SDL_GetGPUDeviceProperties(device->gpu), PATCH_LOAD_PROPERTY, "(none)"));
    SmokeWindow smoke = open_window(device, "btbh_gpu_pipeline_cache_smoke");
    CacheScene *scene = (CacheScene *)malloc(sizeof(CacheScene));
    assert(scene != NULL);
    build_scene(&smoke, scene);
    prewarm_scene(&smoke, scene, &out->prewarm);
    read_status(device, &out->after_prewarm);
    uint64_t made = 0u;
    out->pixels = frame(&smoke, scene, NULL, &made);
    assert(made == 0u);
    assert(drawn_pixels(out->pixels) > 1000u);
    if (extra != NULL) {
        extra(device, &smoke, scene, out);
    }
    read_status(device, &out->after);
    free(scene);
    close_window(&smoke);
    btbh_gpu_device_destroy(device);
    printf("cache smoke: %-34s %-11s reason %2u, file %llu, the driver's cache at the load %llu; prewarm %u objects, "
           "%llu pipelines, %.1f ms (creations %.1f ms); saves %u, unchanged %u, failed %u\n",
        label, out->at_create.state == BTBH_GPU_PIPELINE_CACHE_LOADED ? "LOADED" :
        out->at_create.state == BTBH_GPU_PIPELINE_CACHE_EMPTY ? "EMPTY" :
        out->at_create.state == BTBH_GPU_PIPELINE_CACHE_REJECTED ? "REJECTED" :
        out->at_create.state == BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE ? "UNAVAILABLE" : "OFF",
        (unsigned)out->at_create.reason, (unsigned long long)out->at_create.file_bytes,
        (unsigned long long)out->at_create.driver_bytes_at_load, (unsigned)out->prewarm.created,
        (unsigned long long)out->prewarm.pipelines, out->prewarm.milliseconds,
        (double)out->prewarm.creation_nanoseconds / 1000000.0, (unsigned)out->after.saves,
        (unsigned)out->after.unchanged_saves, (unsigned)out->after.failed_saves);
    (void)fflush(stdout);
}

static void free_step(Step *step) {
    free(step->pixels);
    step->pixels = NULL;
}

/* ------------------------------------------------------------------------------------ every build */

static void check_without_cache(void) {
    BTBHGPUDeviceReport report;
    char path[1100];
    path_in_dir(path, sizeof(path), "pipelines-off.bin");
    (void)SDL_RemovePath(path);

    /* No file named: OFF, no line, the save a no-op. */
    load_lines = 0u;
    cache_lines = 0u;
    BTBHGPUDevice *device = make_device(NULL, NULL, &report);
    assert(device != NULL);
    BTBHGPUPipelineCacheStatus status;
    read_status(device, &status);
    assert(status.state == BTBH_GPU_PIPELINE_CACHE_OFF && status.reason == BTBH_GPU_PIPELINE_CACHE_REASON_NONE);
    assert(status.file_bytes == 0u && status.driver_bytes_at_load == 0u && status.saves == 0u);
    assert(status.message[0] == '\0' && status.save_message[0] == '\0');
    assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
    assert(btbh_gpu_device_pipeline_cache_status(device, NULL) == BTBH_GPU_INVALID_ARGUMENT);
    assert(btbh_gpu_device_pipeline_cache_status(NULL, &status) == BTBH_GPU_INVALID_ARGUMENT);
    assert(btbh_gpu_device_pipeline_cache_save(NULL) == BTBH_GPU_INVALID_ARGUMENT);
    /* (btbh_gpu_device_create is create_ex without options.) */
    BTBHGPUDeviceDescriptor descriptor;
    memset(&descriptor, 0, sizeof(descriptor));
    descriptor.backend = SMOKE_BACKEND;
    BTBHGPUDevice *plain = btbh_gpu_device_create(&descriptor, &report);
    assert(plain != NULL);
    read_status(plain, &status);
    assert(status.state == BTBH_GPU_PIPELINE_CACHE_OFF);
    btbh_gpu_device_destroy(plain);
    btbh_gpu_device_shutdown(device);
    assert(btbh_gpu_device_pipeline_cache_status(device, &status) == BTBH_GPU_INVALID_ARGUMENT);
    assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_INVALID_ARGUMENT);
    btbh_gpu_device_destroy(device);
    assert(load_lines == 0u && cache_lines == 0u);

    /* A reserved word: refused. */
    const uint64_t reserved = 1u;
    device = make_device(path, &reserved, &report);
    assert(device == NULL && report.result == BTBH_GPU_INVALID_ARGUMENT &&
        report.error_stage == BTBH_GPU_ERROR_STAGE_DEVICE_PROPERTIES);
    printf("cache smoke: no file: OFF, no line, the save a no-op; a reserved word refused (%s)\n", report.message);

    /* BTBH_GPU_PIPELINE_CACHE=0 over the host's file: OFF, nothing written. */
    (void)SDL_setenv_unsafe("BTBH_GPU_PIPELINE_CACHE", "0", 1);
    Step step;
    run_step("BTBH_GPU_PIPELINE_CACHE=0", path, NULL, &step);
    (void)SDL_unsetenv_unsafe("BTBH_GPU_PIPELINE_CACHE");
    assert(step.at_create.state == BTBH_GPU_PIPELINE_CACHE_OFF &&
        step.at_create.reason == BTBH_GPU_PIPELINE_CACHE_TURNED_OFF);
    assert(step.load_lines == 1u && strstr(last_load_line, "off (turned off by BTBH_GPU_PIPELINE_CACHE=0)") != NULL);
    assert(strcmp(step.patch_load, "(none)") == 0);
    assert(step.after.saves == 0u && !exists(path) && !temporary_exists(path));
    free_step(&step);

    /* A path past the capacity: UNAVAILABLE. */
    char *long_path = (char *)malloc(BTBH_GPU_PIPELINE_CACHE_PATH_CAPACITY + 64u);
    assert(long_path != NULL);
    (void)snprintf(long_path, 64u, "%s", smoke_dir);
    size_t at = strlen(long_path);
    while (at < BTBH_GPU_PIPELINE_CACHE_PATH_CAPACITY + 8u) {
        long_path[at++] = 'x';
    }
    long_path[at] = '\0';
    load_lines = 0u;
    device = make_device(long_path, NULL, &report);
    assert(device != NULL);
    read_status(device, &status);
    assert(status.state == BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE &&
        status.reason == BTBH_GPU_PIPELINE_CACHE_PATH_TOO_LONG && load_lines == 1u);
    assert(strcmp(SDL_GetStringProperty(SDL_GetGPUDeviceProperties(device->gpu), PATCH_LOAD_PROPERTY, "(none)"),
        "(none)") == 0);
    assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
    btbh_gpu_device_destroy(device);
    free(long_path);
    printf("cache smoke: BTBH_GPU_PIPELINE_CACHE=0: OFF, TURNED_OFF, nothing written; a path too long: UNAVAILABLE\n");

    /* A switch's value in the environment: refused, the cache off, no file of that name (review nit 6). */
    static const char *const switches[] = {"1", "On", " true ", "YES", "off", "False", "no"};
    /* (What the current folder already holds under those names, and "0", stays as it was: nothing is made.) */
    bool had[SDL_arraysize(switches) + 1u];
    for (uint32_t index = 0u; index < SDL_arraysize(switches); ++index) {
        had[index] = exists(switches[index]);
    }
    had[SDL_arraysize(switches)] = exists("0");
    for (uint32_t index = 0u; index < SDL_arraysize(switches); ++index) {
        (void)SDL_setenv_unsafe("BTBH_GPU_PIPELINE_CACHE", switches[index], 1);
        load_lines = 0u;
        device = make_device(index % 2u == 0u ? NULL : path, NULL, &report);
        (void)SDL_unsetenv_unsafe("BTBH_GPU_PIPELINE_CACHE");
        assert(device != NULL);
        read_status(device, &status);
        assert(status.state == BTBH_GPU_PIPELINE_CACHE_OFF &&
            status.reason == BTBH_GPU_PIPELINE_CACHE_ENVIRONMENT_INVALID);
        assert(load_lines == 1u && strstr(last_load_line, "is a switch's value, not a file") != NULL);
        assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
        btbh_gpu_device_destroy(device);
        assert(exists(switches[index]) == had[index] && exists("1") == had[0] && !exists(path));
    }
    printf("cache smoke: BTBH_GPU_PIPELINE_CACHE=1, On, true, YES, off, False, no: refused, OFF, no file (%s)\n",
        status.message);

    /* The value trimmed the same way for "0" (delta review S2): "0 " with a tab is off over the host's file, no file
       "0" made; only spaces and line ends is unset (no host file: no cache, no line). */
    (void)SDL_setenv_unsafe("BTBH_GPU_PIPELINE_CACHE", " 0 \t", 1);
    load_lines = 0u;
    device = make_device(path, NULL, &report);
    assert(device != NULL);
    read_status(device, &status);
    assert(status.state == BTBH_GPU_PIPELINE_CACHE_OFF && status.reason == BTBH_GPU_PIPELINE_CACHE_TURNED_OFF &&
        load_lines == 1u);
    btbh_gpu_device_destroy(device);
    (void)SDL_setenv_unsafe("BTBH_GPU_PIPELINE_CACHE", " \t\r\n", 1);
    load_lines = 0u;
    cache_lines = 0u;
    device = make_device(NULL, NULL, &report);
    assert(device != NULL);
    read_status(device, &status);
    assert(status.state == BTBH_GPU_PIPELINE_CACHE_OFF && status.reason == BTBH_GPU_PIPELINE_CACHE_REASON_NONE &&
        load_lines == 0u && cache_lines == 0u);
    btbh_gpu_device_destroy(device);
    (void)SDL_unsetenv_unsafe("BTBH_GPU_PIPELINE_CACHE");
    assert(exists("0") == had[SDL_arraysize(switches)] && !exists(" 0 \t") && !exists(path));
    printf("cache smoke: BTBH_GPU_PIPELINE_CACHE=\" 0 \\t\": TURNED_OFF over the host's file; only spaces: unset\n");

    /* One live device a file: a second gets FILE_IN_USE while the first's cache is usable; a first whose cache turns
       out unusable (an unpatched SDL) lets the file go, and the second then says why itself (review nit 10). */
    BTBHGPUDevice *first = make_device(path, NULL, &report);
    assert(first != NULL);
    BTBHGPUPipelineCacheStatus first_status;
    read_status(first, &first_status);
    BTBHGPUDevice *second = make_device(path, NULL, &report);
    assert(second != NULL);
    read_status(second, &status);
    assert(status.state == BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE);
    if (first_status.state == BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE) {
        assert(status.reason == first_status.reason);
    } else {
        assert(status.reason == BTBH_GPU_PIPELINE_CACHE_FILE_IN_USE);
    }
    btbh_gpu_device_destroy(second);
    btbh_gpu_device_destroy(first);
    BTBHGPUDevice *third = make_device(path, NULL, &report);
    assert(third != NULL);
    read_status(third, &status);
    assert(status.reason != BTBH_GPU_PIPELINE_CACHE_FILE_IN_USE);
    btbh_gpu_device_destroy(third);
    /* (Devices that made no pipeline write nothing: an empty cache.) */
    assert(!exists(path));
    printf("cache smoke: a second live device on the same file: UNAVAILABLE, %s; free again after\n",
        first_status.state == BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE ? "the first's own reason (it let the file go)" :
        "FILE_IN_USE");
    (void)fflush(stdout);
}

/* ------------------------------------------------------------------------------------ the cache */

static uint8_t *cold_pixels;
static PrewarmResult cold_prewarm;
static uint64_t empty_driver_bytes;
static char cache_path[1100];

/* The cold step's extra: a second window's prewarm (the same pipelines again, within 2 s of the save on the smoke's
   stopped clock: not saved), its second prewarm (makes nothing: saves the rest, which the driver's data already held:
   unchanged), then an explicit save with nothing made since. */
static void cold_extra(BTBHGPUDevice *device, SmokeWindow *smoke, const CacheScene *scene, Step *step) {
    (void)smoke;
    (void)scene;
    (void)step;
    BTBHGPUPipelineCacheStatus before;
    read_status(device, &before);
    if (before.state == BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE) {
        /* (No cache here: an explicit save is a no-op.) */
        assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
        return;
    }
    SmokeWindow second = open_window(device, "btbh_gpu_pipeline_cache_smoke second");
    CacheScene *again = (CacheScene *)malloc(sizeof(CacheScene));
    assert(again != NULL);
    build_scene(&second, again);
    PrewarmResult result;
    prewarm_scene(&second, again, &result);
    BTBHGPUPipelineCacheStatus after;
    read_status(device, &after);
    /* (The second window made its own pipelines; the throttle held their save back.) */
    assert(result.pipelines > 0u);
    assert(after.saves == before.saves && after.unchanged_saves == before.unchanged_saves);
    PrewarmResult nothing;
    prewarm_scene(&second, again, &nothing);
    assert(nothing.pipelines == 0u);
    free(again);
    close_window(&second);
    read_status(device, &after);
    /* (The driver's cache already held every one.) */
    assert(after.saves == before.saves && after.unchanged_saves == before.unchanged_saves + 1u);
    assert(strncmp(after.save_message, "unchanged (after a prewarm): ", 29u) == 0);
    before = after;
    assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
    read_status(device, &after);
    assert(after.saves == before.saves && after.unchanged_saves == before.unchanged_saves + 1u);
    assert(strncmp(after.save_message, "unchanged (the host's save): no pipeline made", 45u) == 0);
}

static uint64_t file_size_of(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) ? info.size : 0u;
}

/* The warm step's extra: a frame with FXAA (lazy pipelines), the explicit save: written; again: unchanged. */
static void explicit_save_extra(BTBHGPUDevice *device, SmokeWindow *smoke, const CacheScene *scene, Step *step) {
    (void)step;
    const uint64_t before_size = file_size_of(cache_path);
    BTBHGPUPipelineCacheStatus before;
    read_status(device, &before);
    BTBHGPUScenePost post = scene->post;
    post.anti_aliasing = 3u;
    uint64_t made = 0u;
    free(frame(smoke, scene, &post, &made));
    assert(made > 0u);
    assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
    BTBHGPUPipelineCacheStatus after;
    read_status(device, &after);
    assert(after.saves == before.saves + 1u && after.saved_bytes == file_size_of(cache_path));
    assert(file_size_of(cache_path) > before_size);
    assert(strncmp(after.save_message, "saved ", 6u) == 0 && strstr(after.save_message, "the host's save") != NULL);
    expect_good_file(cache_path);
    assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
    read_status(device, &after);
    assert(after.saves == before.saves + 1u && after.unchanged_saves == before.unchanged_saves + 1u);
    printf("cache smoke: explicit save: an FXAA frame made %llu pipelines; saved %llu -> %llu bytes; again: unchanged\n",
        (unsigned long long)made, (unsigned long long)before_size, (unsigned long long)file_size_of(cache_path));
}

/* A frame with Lanczos (lazy pipelines), no save call: the shutdown saves. */
static uint64_t lazy_made;
static void shutdown_save_extra(BTBHGPUDevice *device, SmokeWindow *smoke, const CacheScene *scene, Step *step) {
    (void)device;
    (void)step;
    BTBHGPUScenePost post = scene->post;
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LANCZOS;
    free(frame(smoke, scene, &post, &lazy_made));
    assert(lazy_made > 0u);
}

/* The folder step's extra: a second prewarm right after the failed save (it makes nothing, within 2 s on the smoke's
   stopped clock: no new try), then the explicit save (tries, fails). */
static void folder_extra(BTBHGPUDevice *device, SmokeWindow *smoke, const CacheScene *scene, Step *step) {
    (void)step;
    BTBHGPUPipelineCacheStatus before;
    read_status(device, &before);
    PrewarmResult nothing;
    prewarm_scene(smoke, scene, &nothing);
    assert(nothing.pipelines == 0u);
    BTBHGPUPipelineCacheStatus after;
    read_status(device, &after);
    assert(after.failed_saves == before.failed_saves && strcmp(after.save_message, before.save_message) == 0);
    assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_DEVICE_FAILURE);
}

/* ---- a driver cache that moves while it is read (review M1), through get_data put in by the test ---- */

typedef enum Twist {
    TWIST_NONE = 0,
    /* Every size asked after a data call is 64 bytes larger again: never the same twice (a cache that keeps growing). */
    TWIST_GROWS,
    /* The size grows by 64 bytes once, after the first data call (a cache that grew once). */
    TWIST_GROWS_ONCE,
    /* A data call says it wrote 4 KiB more than the buffer (a driver against the spec). */
    TWIST_OVERREPORTS,
    /* A data call gives 16 bytes (less than the driver's header). */
    TWIST_SHORT,
    /* A data call fails (as the patch's get_data does on VK_INCOMPLETE), the size unmoved. */
    TWIST_FAILS,
    /* Every size query says 128 bytes more than the data call writes, steadily (the query is a maximum: delta review
       S1). */
    TWIST_QUERY_ABOVE,
    /* A data call gives only an empty cache's bytes (delta review S10). */
    TWIST_EMPTY_BYTES,
    /* The patch's own get_data, every call counted. */
    TWIST_COUNT,
} Twist;

static BTBHGPUPipelineCacheGetData real_get_data;
static Twist twist;
static size_t twist_offset;
static uint32_t twist_data_calls;
static uint32_t twist_size_calls;

static bool SDLCALL twisted_get_data(SDL_GPUDevice *device, void *data, size_t *size) {
    if (data == NULL) {
        twist_size_calls += 1u;
        const bool ok = real_get_data(device, NULL, size);
        if (ok) {
            *size += twist_offset;
        }
        return ok;
    }
    twist_data_calls += 1u;
    const size_t capacity = *size;
    if (twist == TWIST_FAILS) {
        return SDL_SetError("vkGetPipelineCacheData VK_INCOMPLETE: the cache grew while it was read (test)");
    }
    const bool ok = real_get_data(device, data, size);
    if (twist == TWIST_GROWS || (twist == TWIST_GROWS_ONCE && twist_data_calls == 1u)) {
        twist_offset += 64u;
    }
    if (ok && twist == TWIST_OVERREPORTS) {
        *size = capacity + 4096u;
    }
    if (ok && twist == TWIST_SHORT) {
        *size = 16u;
    }
    if (ok && twist == TWIST_EMPTY_BYTES) {
        *size = (size_t)empty_driver_bytes;
    }
    return ok;
}

static void set_twist(BTBHGPUDevice *device, Twist value) {
    twist = value;
    twist_offset = value == TWIST_QUERY_ABOVE ? 128u : 0u;
    twist_data_calls = 0u;
    twist_size_calls = 0u;
    BTBHGPUPipelineCacheGetData original = NULL;
    assert(btbh_gpu_pipeline_cache_test_get_data(device, value == TWIST_NONE ? NULL : twisted_get_data, &original));
    real_get_data = original;
}

static void check_moving_cache(void) {
    char path[1100];
    path_in_dir(path, sizeof(path), "pipelines-moving.bin");
    (void)SDL_RemovePath(path);
    BTBHGPUDeviceReport report;
    BTBHGPUDevice *device = make_device(path, NULL, &report);
    assert(device != NULL);
    stop_cache_clock(device);
    SmokeWindow smoke = open_window(device, "btbh_gpu_pipeline_cache_smoke moving");
    CacheScene *scene = (CacheScene *)malloc(sizeof(CacheScene));
    assert(scene != NULL);
    build_scene(&smoke, scene);
    /* The prewarm's save meets a cache that keeps growing: read twice, not written, a later save tries again. */
    set_twist(device, TWIST_GROWS);
    PrewarmResult result;
    prewarm_scene(&smoke, scene, &result);
    assert(result.pipelines > 0u);
    BTBHGPUPipelineCacheStatus status;
    read_status(device, &status);
    assert(status.saves == 0u && status.failed_saves == 1u && twist_data_calls == 2u);
    assert(strstr(status.save_message, "the driver's cache changed while it was read") != NULL);
    assert(!exists(path) && !temporary_exists(path));
    /* (A prewarm that makes nothing right after, the smoke's clock stopped: no new try.) */
    prewarm_scene(&smoke, scene, &result);
    assert(result.pipelines == 0u);
    read_status(device, &status);
    assert(status.failed_saves == 1u && twist_data_calls == 2u);
    /* A driver that says it wrote past the buffer, one that gives less than its header, one that fails: refused, no
       byte past the buffer read, nothing written. */
    static const struct {
        Twist twist;
        const char *says;
    } refused[] = {
        {TWIST_OVERREPORTS, "bytes for a buffer of"},
        {TWIST_SHORT, "the driver gave 16 bytes for a buffer of"},
        {TWIST_FAILS, "the driver gave no data (vkGetPipelineCacheData VK_INCOMPLETE"},
        {TWIST_GROWS, "the driver's cache changed while it was read"},
    };
    uint32_t failed = status.failed_saves;
    for (uint32_t index = 0u; index < SDL_arraysize(refused); ++index) {
        set_twist(device, refused[index].twist);
        assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_DEVICE_FAILURE);
        read_status(device, &status);
        failed += 1u;
        if (strstr(status.save_message, refused[index].says) == NULL) {
            fprintf(stderr, "twist %u: %s\n", (unsigned)refused[index].twist, status.save_message);
        }
        assert(status.saves == 0u && status.failed_saves == failed && strstr(status.save_message, refused[index].says));
        assert(!exists(path) && !temporary_exists(path));
    }
    /* A cache that grew once: read again at its new size, then written whole. */
    set_twist(device, TWIST_GROWS_ONCE);
    assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
    read_status(device, &status);
    assert(status.saves == 1u && twist_data_calls == 2u && strncmp(status.save_message, "saved ", 6u) == 0);
    expect_good_file(path);
    set_twist(device, TWIST_NONE);
    assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
    read_status(device, &status);
    assert(status.saves == 1u && strncmp(status.save_message, "unchanged (the host's save)", 27u) == 0);
    size_t file_size = 0u;
    uint8_t *file = read_file(path, &file_size);
    assert(file != NULL);
    /* A size query steadily above what the data call writes (delta review S1): read once, unchanged, and from then
       on the query's own answer goes with the file: the next save reads no data. */
    set_twist(device, TWIST_QUERY_ABOVE);
    assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
    read_status(device, &status);
    assert(status.saves == 1u && twist_data_calls == 1u && strstr(status.save_message, "as the file holds") != NULL);
    twist_data_calls = 0u;
    assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
    read_status(device, &status);
    assert(twist_data_calls == 0u && strstr(status.save_message, "no pipeline made since") != NULL);
    /* A data call that gives only an empty cache's bytes (delta review S10): nothing written. */
    set_twist(device, TWIST_EMPTY_BYTES);
    assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
    read_status(device, &status);
    assert(status.saves == 1u && twist_data_calls == 1u && strstr(status.save_message, "the driver's cache is empty"));
    {
        size_t size = 0u;
        uint8_t *now = read_file(path, &size);
        assert(now != NULL && size == file_size && memcmp(now, file, size) == 0);
        SDL_free(now);
    }
    SDL_free(file);
    /* Prewarms that make nothing (delta review S1), on the smoke's clock: no driver call within 2 s of the last look
       (the save's); the clock moved on 2.1 s, one size query, no data, and none again right after. */
    set_twist(device, TWIST_NONE);
    assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
    set_twist(device, TWIST_COUNT);
    for (uint32_t index = 0u; index < 3u; ++index) {
        prewarm_scene(&smoke, scene, &result);
        assert(result.pipelines == 0u);
    }
    assert(twist_size_calls == 0u && twist_data_calls == 0u);
    move_cache_clock(2100000000ull);
    prewarm_scene(&smoke, scene, &result);
    assert(twist_size_calls == 1u && twist_data_calls == 0u);
    prewarm_scene(&smoke, scene, &result);
    assert(twist_size_calls == 1u && twist_data_calls == 0u);
    /* The same 2 s on SDL_GetTicksNS (the clock a host's cache reads): 2.1 s after a save, a prewarm that makes nothing
       asks the size once. (Only the side a slow machine can't break: more time passing only makes it surer.) */
    set_twist(device, TWIST_NONE);
    assert(btbh_gpu_pipeline_cache_test_clock(device, NULL));
    assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
    set_twist(device, TWIST_COUNT);
    SDL_Delay(2100u);
    prewarm_scene(&smoke, scene, &result);
    assert(result.pipelines == 0u && twist_size_calls == 1u && twist_data_calls == 0u);
    set_twist(device, TWIST_NONE);
    free(scene);
    close_window(&smoke);
    btbh_gpu_device_destroy(device);
    BTBHGPUDevice *again = make_device(path, NULL, &report);
    assert(again != NULL);
    read_status(again, &status);
    assert(status.state == BTBH_GPU_PIPELINE_CACHE_LOADED);
    btbh_gpu_device_destroy(again);
    (void)SDL_RemovePath(path);
    printf("cache smoke: a moving cache (get_data put in): growing while read, refused twice then left (the prewarm's "
           "and the host's); a prewarm right after a failure doesn't try again; a size past the buffer, a short read and "
           "a failed read refused; grown once: read again and written whole; a size query above the bytes: read once, "
           "then no data read; an empty cache's bytes: not written; prewarms that make nothing: no driver call within "
           "2 s, then one size query (the smoke's clock), and one 2.1 s after a save on SDL_GetTicksNS; the next load "
           "LOADED\n");
    (void)fflush(stdout);
}

/* ---- saves on another thread while the device's thread makes pipelines (review M1, the real driver) ---- */

typedef struct Saver {
    BTBHGPUDevice *device;
    SDL_AtomicInt stop;
    uint32_t calls;
    uint32_t ok;
    uint32_t failed;
} Saver;

static int SDLCALL saver_thread(void *data) {
    Saver *saver = (Saver *)data;
    while (SDL_GetAtomicInt(&saver->stop) == 0) {
        const BTBHGPUResult result = btbh_gpu_device_pipeline_cache_save(saver->device);
        saver->calls += 1u;
        if (result == BTBH_GPU_OK) {
            saver->ok += 1u;
        } else {
            assert(result == BTBH_GPU_DEVICE_FAILURE);
            saver->failed += 1u;
        }
    }
    return 0;
}

static void check_concurrent_saves(void) {
    char path[1100];
    path_in_dir(path, sizeof(path), "pipelines-concurrent.bin");
    uint32_t calls = 0u;
    uint32_t written = 0u;
    uint32_t moved = 0u;
    uint32_t failed = 0u;
    for (uint32_t round = 0u; round < 3u; ++round) {
        (void)SDL_RemovePath(path);
        BTBHGPUDeviceReport report;
        BTBHGPUDevice *device = make_device(path, NULL, &report);
        assert(device != NULL);
        SmokeWindow smoke = open_window(device, "btbh_gpu_pipeline_cache_smoke concurrent");
        CacheScene *scene = (CacheScene *)malloc(sizeof(CacheScene));
        assert(scene != NULL);
        build_scene(&smoke, scene);
        Saver *saver = (Saver *)calloc(1u, sizeof(Saver));
        assert(saver != NULL);
        saver->device = device;
        SDL_Thread *thread = SDL_CreateThread(saver_thread, "btbh cache saver", saver);
        assert(thread != NULL);
        PrewarmResult result;
        prewarm_scene(&smoke, scene, &result);
        uint64_t made = 0u;
        free(frame(&smoke, scene, NULL, &made));
        SDL_SetAtomicInt(&saver->stop, 1);
        SDL_WaitThread(thread, NULL);
        BTBHGPUPipelineCacheStatus status;
        read_status(device, &status);
        assert(btbh_gpu_device_pipeline_cache_save(device) == BTBH_GPU_OK);
        calls += saver->calls;
        written += status.saves;
        failed += status.failed_saves;
        moved += saver->failed;
        free(saver);
        free(scene);
        close_window(&smoke);
        btbh_gpu_device_destroy(device);
        expect_good_file(path);
        BTBHGPUDevice *again = make_device(path, NULL, &report);
        assert(again != NULL);
        read_status(again, &status);
        assert(status.state == BTBH_GPU_PIPELINE_CACHE_LOADED);
        btbh_gpu_device_destroy(again);
    }
    (void)SDL_RemovePath(path);
    printf("cache smoke: concurrent saves (3 cold prewarms, another thread saving all along): %u saves called, %u files "
           "written, %u refused as the cache moved (%u failed saves in all); every file whole, every next load LOADED\n",
        (unsigned)calls, (unsigned)written, (unsigned)moved, (unsigned)failed);
    (void)fflush(stdout);
}

/* A refused file's step: as cold, the file saved good again after the prewarm. */
static void expect_rejected(const char *what, const Step *step, BTBHGPUPipelineCacheReason reason) {
    if (step->at_create.state != BTBH_GPU_PIPELINE_CACHE_REJECTED || step->at_create.reason != reason) {
        fprintf(stderr, "%s: state %u reason %u (%s), expected REJECTED reason %u\n", what,
            (unsigned)step->at_create.state, (unsigned)step->at_create.reason, step->at_create.message,
            (unsigned)reason);
    }
    assert(step->at_create.state == BTBH_GPU_PIPELINE_CACHE_REJECTED && step->at_create.reason == reason);
    assert(step->load_lines == 1u && strstr(last_load_line, "): rejected (") != NULL);
    assert(strncmp(step->at_create.message, "rejected (", 10u) == 0);
    assert(strstr(last_load_line, step->at_create.message) != NULL);
    assert(strcmp(step->patch_load, "empty") == 0);
    assert(step->at_create.driver_bytes_at_load == empty_driver_bytes && step->at_create.loaded_bytes == 0u);
    assert(step->prewarm.pipelines == cold_prewarm.pipelines && step->prewarm.created == cold_prewarm.created);
    expect_same_pixels(what, cold_pixels, step->pixels);
    assert(step->after_prewarm.saves == 1u);
    expect_good_file(cache_path);
    printf("cache smoke: %-40s %s; drawn as cold, saved good again\n", what, step->at_create.message);
    (void)fflush(stdout);
}

static void check_cache(void) {
    path_in_dir(cache_path, sizeof(cache_path), "pipelines.bin");
    char temporary[1200];
    temporary_of(cache_path, temporary, sizeof(temporary));
    (void)SDL_RemovePath(cache_path);
    (void)SDL_RemovePath(temporary);

    /* 1. Cold: no file. */
    Step cold;
    run_step("cold (no file)", cache_path, cold_extra, &cold);
    if (cold.at_create.state == BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE) {
#if defined(__APPLE__)
        const bool metal = true;
#else
        const bool metal = false;
#endif
        assert(cold.at_create.reason ==
            (metal ? BTBH_GPU_PIPELINE_CACHE_NOT_VULKAN : BTBH_GPU_PIPELINE_CACHE_SDL_UNPATCHED));
        assert(cold.load_lines == 1u && strstr(last_load_line, "): unavailable (") != NULL);
        assert(strncmp(cold.at_create.message, "unavailable (", 13u) == 0);
        assert(cold.at_create.driver_bytes_at_load == 0u && cold.after.saves == 0u && cold.after.failed_saves == 0u);
        assert(cold.after.unchanged_saves == 0u && !exists(cache_path) && !temporary_exists(cache_path));
        assert(strcmp(cold.patch_load, "(none)") == 0);
        printf("cache smoke: %s: the cache is UNAVAILABLE (%s), nothing written; its checks skipped\n",
            metal ? "Metal" : "this SDL has no pipeline cache (build it with patches/sdl-vk-pipeline-cache.patch)",
            cold.at_create.message);
        free_step(&cold);
        return;
    }
    assert(cold.at_create.state == BTBH_GPU_PIPELINE_CACHE_EMPTY &&
        cold.at_create.reason == BTBH_GPU_PIPELINE_CACHE_NO_FILE);
    assert(cold.load_lines == 1u && strstr(last_load_line, "): empty (no file yet") != NULL);
    assert(strncmp(cold.at_create.message, "empty (no file yet", 18u) == 0);
    assert(strcmp(cold.patch_load, "empty") == 0);
    assert(cold.at_create.driver_bytes_at_load >= 32u && cold.at_create.driver_bytes_at_load < 4096u);
    assert(cold.prewarm.pipelines > 10u);
    assert(cold.after_prewarm.saves == 1u && cold.after_prewarm.failed_saves == 0u);
    assert(strncmp(cold.after_prewarm.save_message, "saved ", 6u) == 0);
    assert(cold.after.saves == 1u);
    empty_driver_bytes = cold.at_create.driver_bytes_at_load;
    cold_prewarm = cold.prewarm;
    cold_pixels = cold.pixels;
    expect_good_file(cache_path);
    size_t good_size = 0u;
    uint8_t *good = read_file(cache_path, &good_size);
    /* (The frame after the prewarm counted no pipeline; whatever it put in the driver's cache unseen, SDL's own blit
       pipelines, the shutdown saved: review nit 2. The warm step below then finds nothing new.) */
    assert(good != NULL && good_size >= cold.after_prewarm.saved_bytes);
    printf("cache smoke: cold: saved %llu bytes after the prewarm, %zu at the shutdown (%s; the empty cache %llu)\n",
        (unsigned long long)cold.after_prewarm.saved_bytes, good_size,
        good_size > cold.after_prewarm.saved_bytes ? "uncounted pipelines saved" : "nothing uncounted",
        (unsigned long long)empty_driver_bytes);

    /* 2. Warm: loaded, the driver holding the data, unchanged after the prewarm. */
    Step warm;
    run_step("warm", cache_path, NULL, &warm);
    assert(warm.at_create.state == BTBH_GPU_PIPELINE_CACHE_LOADED &&
        warm.at_create.reason == BTBH_GPU_PIPELINE_CACHE_REASON_NONE);
    assert(warm.load_lines == 1u && strstr(last_load_line, "): loaded: ") != NULL);
    assert(strncmp(warm.at_create.message, "loaded: ", 8u) == 0 && strstr(last_load_line, warm.at_create.message) != NULL);
    assert(strcmp(warm.patch_load, "accepted") == 0);
    assert(warm.at_create.file_bytes == good_size && warm.at_create.loaded_bytes == good_size - 48u);
    /* (The data reached the driver: its cache holds about the file's data, not the empty cache's few bytes.) */
    assert(warm.at_create.driver_bytes_at_load > empty_driver_bytes);
    assert(warm.at_create.driver_bytes_at_load * 10u >= warm.at_create.loaded_bytes * 9u);
    assert(warm.prewarm.pipelines == cold.prewarm.pipelines && warm.prewarm.created == cold.prewarm.created);
    expect_same_pixels("warm", cold_pixels, warm.pixels);
    assert(warm.after.saves == 0u && warm.after.unchanged_saves >= 1u && warm.after.failed_saves == 0u);
    assert(strncmp(warm.after.save_message, "unchanged (after a prewarm): ", 29u) == 0);
    {
        size_t size = 0u;
        uint8_t *now = read_file(cache_path, &size);
        assert(now != NULL && size == good_size && memcmp(now, good, size) == 0);
        SDL_free(now);
    }
    printf("cache smoke: warm: the driver's cache %llu bytes after the load (%llu handed over); prewarm %.1f ms "
           "(cold %.1f), creations %.1f ms (cold %.1f); unchanged, the file's bytes as they were\n",
        (unsigned long long)warm.at_create.driver_bytes_at_load, (unsigned long long)warm.at_create.loaded_bytes,
        warm.prewarm.milliseconds, cold.prewarm.milliseconds, (double)warm.prewarm.creation_nanoseconds / 1000000.0,
        (double)cold.prewarm.creation_nanoseconds / 1000000.0);
    free_step(&warm);

    /* 3. The explicit save. */
    Step explicit_step;
    run_step("warm, then an FXAA frame and a save", cache_path, explicit_save_extra, &explicit_step);
    assert(explicit_step.at_create.state == BTBH_GPU_PIPELINE_CACHE_LOADED);
    free_step(&explicit_step);

    /* 4. The shutdown's save. */
    const uint64_t before_shutdown = file_size_of(cache_path);
    Step shutdown_step;
    run_step("warm, then a Lanczos frame", cache_path, shutdown_save_extra, &shutdown_step);
    assert(shutdown_step.at_create.state == BTBH_GPU_PIPELINE_CACHE_LOADED);
    assert(shutdown_step.after.saves == 0u);
    assert(file_size_of(cache_path) > before_shutdown);
    expect_good_file(cache_path);
    printf("cache smoke: shutdown: a Lanczos frame made %llu pipelines; the shutdown saved %llu -> %llu bytes\n",
        (unsigned long long)lazy_made, (unsigned long long)before_shutdown,
        (unsigned long long)file_size_of(cache_path));
    free_step(&shutdown_step);

    /* 5. Refused files, each made from the cold run's file. */
    typedef struct Broken {
        const char *what;
        BTBHGPUPipelineCacheReason reason;
    } Broken;
    static const Broken broken[] = {
        {"short (20 bytes)", BTBH_GPU_PIPELINE_CACHE_TRUNCATED},
        {"cut (half its data)", BTBH_GPU_PIPELINE_CACHE_TRUNCATED},
        {"appended to (16 bytes)", BTBH_GPU_PIPELINE_CACHE_SIZE_MISMATCH},
        {"another magic", BTBH_GPU_PIPELINE_CACHE_BAD_MAGIC},
        {"format version 1 (Round 10's)", BTBH_GPU_PIPELINE_CACHE_FORMAT_VERSION},
        {"an older renderer version", BTBH_GPU_PIPELINE_CACHE_RENDERER_VERSION},
        {"corrupt (a byte of the driver's data)", BTBH_GPU_PIPELINE_CACHE_HASH_MISMATCH},
        {"another vendor's (vendorID)", BTBH_GPU_PIPELINE_CACHE_OTHER_VENDOR},
        {"another GPU's (deviceID)", BTBH_GPU_PIPELINE_CACHE_OTHER_DEVICE},
        {"a driver update (pipelineCacheUUID)", BTBH_GPU_PIPELINE_CACHE_OTHER_DRIVER},
        {"another Vulkan header version", BTBH_GPU_PIPELINE_CACHE_VULKAN_HEADER},
        {"another Vulkan header size", BTBH_GPU_PIPELINE_CACHE_VULKAN_HEADER},
        {"larger than the cap", BTBH_GPU_PIPELINE_CACHE_TOO_LARGE},
    };
    for (uint32_t index = 0u; index < SDL_arraysize(broken); ++index) {
        uint8_t *bytes = (uint8_t *)malloc(good_size + 16u);
        assert(bytes != NULL);
        memcpy(bytes, good, good_size);
        memset(bytes + good_size, 0x5a, 16u);
        size_t written = good_size;
        uint8_t *data = bytes + 48u;
        switch (index) {
            case 0u: written = 20u; break;
            case 1u: written = 48u + (good_size - 48u) / 2u; break;
            case 2u: written = good_size + 16u; break;
            case 3u: bytes[0] = (uint8_t)'X'; break;
            case 4u: put32(bytes + 8u, 1u); break;
            case 5u:
#if BTBH_GPU_VERSION_PATCH > 0
                put32(bytes + 24u, (uint32_t)BTBH_GPU_VERSION_PATCH - 1u);
#else
                put32(bytes + 20u, (uint32_t)BTBH_GPU_VERSION_MINOR - 1u);
#endif
                break;
            case 6u: data[(good_size - 48u) / 2u] ^= 0x5au; break;
            case 7u: data[8] ^= 0x01u; rehash(bytes, good_size); break;  /* vendorID */
            case 8u: data[12] ^= 0x01u; rehash(bytes, good_size); break; /* deviceID */
            case 9u: data[16] ^= 0x01u; rehash(bytes, good_size); break; /* pipelineCacheUUID[0] */
            case 10u: data[4] ^= 0x02u; rehash(bytes, good_size); break; /* headerVersion */
            case 11u: data[0] = 31u; rehash(bytes, good_size); break;    /* headerSize */
            default: break;
        }
        if (index == 12u) {
            /* A file one byte past the cap (zeros after the good header: it is never read). */
            SDL_IOStream *stream = SDL_IOFromFile(cache_path, "wb");
            assert(stream != NULL);
            uint8_t *chunk = (uint8_t *)calloc(1u, 1024u * 1024u);
            assert(chunk != NULL);
            memcpy(chunk, good, 48u);
            for (uint32_t mib = 0u; mib < BTBH_GPU_PIPELINE_CACHE_MAX_BYTES / (1024u * 1024u); ++mib) {
                assert(SDL_WriteIO(stream, chunk, 1024u * 1024u) == 1024u * 1024u);
                memset(chunk, 0, 48u);
            }
            assert(SDL_WriteIO(stream, chunk, 1u) == 1u);
            assert(SDL_CloseIO(stream));
            free(chunk);
            assert(file_size_of(cache_path) == (uint64_t)BTBH_GPU_PIPELINE_CACHE_MAX_BYTES + 1u);
        } else {
            write_file(cache_path, bytes, written);
        }
        free(bytes);
        Step step;
        run_step(broken[index].what, cache_path, NULL, &step);
        expect_rejected(broken[index].what, &step, broken[index].reason);
        if (index == 12u) {
            assert(step.at_create.file_bytes == (uint64_t)BTBH_GPU_PIPELINE_CACHE_MAX_BYTES + 1u);
        }
        free_step(&step);
    }

    /* 6. A folder where the file should be: rejected, every save failing, no ".tmp" left; a prewarm that makes
       nothing right after a failed save doesn't try again (review nit 1); the explicit save does. */
    char folder[1100];
    path_in_dir(folder, sizeof(folder), "a-folder.bin");
    (void)SDL_CreateDirectory(folder);
    Step failing;
    run_step("a folder where the file should be", folder, folder_extra, &failing);
    assert(failing.at_create.state == BTBH_GPU_PIPELINE_CACHE_REJECTED &&
        failing.at_create.reason == BTBH_GPU_PIPELINE_CACHE_READ_FAILED);
    assert(failing.after_prewarm.saves == 0u && failing.after_prewarm.failed_saves == 1u);
    assert(strncmp(failing.after_prewarm.save_message, "error: not saved (after a prewarm)", 34u) == 0);
    assert(failing.after.failed_saves == 2u &&
        strncmp(failing.after.save_message, "error: not saved (the host's save)", 34u) == 0);
    assert(!temporary_exists(folder));
    expect_same_pixels("a folder", cold_pixels, failing.pixels);
    free_step(&failing);
    (void)SDL_RemovePath(folder);
    printf("cache smoke: a folder at the path: REJECTED, READ_FAILED; the prewarm's save failed, a prewarm that made "
           "nothing right after didn't try again, the explicit one failed (BTBH_GPU_DEVICE_FAILURE), no .tmp left\n");

    /* 7. Temporaries: this process's own, left by a save that died (written over and renamed: none left), and another
       process's (never touched: review nit 4). */
    char own[1200];
    temporary_of(cache_path, own, sizeof(own));
    char foreign[1200];
    (void)snprintf(foreign, sizeof(foreign), "%s.4000000001.tmp", cache_path);
    write_file(own, (const uint8_t *)"torn", 4u);
    write_file(foreign, (const uint8_t *)"another process's", 17u);
    (void)SDL_RemovePath(cache_path);
    Step torn;
    run_step("a .tmp left behind, no file", cache_path, NULL, &torn);
    assert(torn.at_create.state == BTBH_GPU_PIPELINE_CACHE_EMPTY && torn.after_prewarm.saves == 1u);
    assert(!temporary_exists(cache_path));
    expect_good_file(cache_path);
    {
        size_t size = 0u;
        uint8_t *bytes = read_file(foreign, &size);
        assert(bytes != NULL && size == 17u && memcmp(bytes, "another process's", 17u) == 0);
        SDL_free(bytes);
    }
    (void)SDL_RemovePath(foreign);
    free_step(&torn);
    printf("cache smoke: temporaries: this process's left behind, written over and renamed (none left); another "
           "process's untouched\n");

    /* 8. The environment's file over the host's. */
    char host_file[1100];
    path_in_dir(host_file, sizeof(host_file), "pipelines-host.bin");
    (void)SDL_RemovePath(host_file);
    (void)SDL_setenv_unsafe("BTBH_GPU_PIPELINE_CACHE", cache_path, 1);
    Step over;
    run_step("BTBH_GPU_PIPELINE_CACHE over the host's", host_file, NULL, &over);
    (void)SDL_unsetenv_unsafe("BTBH_GPU_PIPELINE_CACHE");
    assert(over.at_create.state == BTBH_GPU_PIPELINE_CACHE_LOADED);
    assert(strstr(last_load_line, "(BTBH_GPU_PIPELINE_CACHE's, over the host's)") != NULL);
    assert(strstr(last_load_line, cache_path) != NULL);
    assert(!exists(host_file));
    free_step(&over);
    printf("cache smoke: BTBH_GPU_PIPELINE_CACHE over the host's file: the environment's loaded, the host's untouched\n");

    /* 9. A last warm start. */
    Step last;
    run_step("warm again", cache_path, NULL, &last);
    assert(last.at_create.state == BTBH_GPU_PIPELINE_CACHE_LOADED && strcmp(last.patch_load, "accepted") == 0);
    expect_same_pixels("warm again", cold_pixels, last.pixels);
    free_step(&last);

    SDL_free(good);
    free_step(&cold);
    cold_pixels = NULL;

    /* 10. A driver cache that moves while it is read, then saves from another thread (review M1). */
    check_moving_cache();
    check_concurrent_saves();
    printf("cache smoke: cold, warm, unchanged, the explicit and the shutdown's saves, 13 refused files, failing saves, "
           "temporaries, the environment's file, a moving cache and concurrent saves as asked\n");
    (void)fflush(stdout);
}

/* ------------------------------------------------------------------------------------ the bench */

/* BTBH_CACHE_BENCH's words (the header). */
typedef struct BenchOptions {
    bool desktop;
    bool rc;
    bool flat;
    bool fade;
    bool look;
    bool cel;
    bool split;
} BenchOptions;

static bool bench_word(const char *value, const char *word) {
    const size_t length = strlen(word);
    for (const char *at = value; at != NULL && *at != '\0';) {
        while (*at == ',' || *at == ' ') {
            ++at;
        }
        const size_t token = strcspn(at, ", ");
        if (token == length && strncmp(at, word, length) == 0) {
            return true;
        }
        at += token;
    }
    return false;
}

/* v2's desktop High (v2-game graphics.rs): the full scene shaders, the sun's shadow map besides the kaiju spot's, HBAO,
   SMAA; "rc" the radiance cascades on, the gold box an emitter; "fade" the landings' faded copies (v2 gpu.rs
   fade_copies, FadeWarm::Landings: the frame's prepassed city shapes unlifted; here the prepassed box, plain and with
   the table). */
static void bench_scene(const BenchOptions *options, CacheScene *scene) {
    if (options->desktop) {
        scene->post.flags = (uint8_t)(scene->post.flags & ~(uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS);
        scene->post.ssao_enabled = 2u;
        scene->post.ao_radius = 1.0f;
        scene->post.ao_intensity = 1.0f;
        scene->post.anti_aliasing = 1u;
        memcpy(scene->lighting.directional_shadow_view_projection, scene->lighting.spot_shadow_view_projection,
            sizeof(scene->lighting.directional_shadow_view_projection));
        scene->lighting.directional_shadow_enabled = 1u;
        scene->lighting.directional_shadow_softness = 1.0f;
    }
    if (options->rc) {
        scene->post.radiance_cascades.tier = BTBH_GPU_SCENE_RC_LOW;
        scene->post.radiance_cascades.auto_frame_budget_milliseconds = 16.0f;
        scene->post.radiance_cascades.indirect_intensity = 1.0f;
        scene->post.radiance_cascades.hero_omni_emitter_index = -1;
        scene->post.radiance_cascades.invalidate = 1u;
        scene->batches[1].emission_red = 255u;
        scene->batches[1].emission_green = 160u;
        scene->batches[1].emission_blue = 80u;
        scene->batches[1].emission_energy = 2.5f;
    }
    if (options->fade) {
        const uint32_t count = scene->count;
        for (uint32_t index = 0u; index < count; ++index) {
            const BTBHGPUSceneGeometryBatch b = scene->batches[index];
            const bool prepassed = b.flags2 == (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
            if (prepassed && b.unlit_enabled == 0u && b.transparency_enabled == 0u && b.height_lift == NULL &&
                b.kind == BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH && b.depth_compare == BTBH_GPU_SCENE_DEPTH_LESS &&
                b.world_detail == NULL) {
                for (int table = 0; table < 2; ++table) {
                    BTBHGPUSceneGeometryBatch copy = b;
                    copy.flags2 = (uint8_t)(copy.flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE);
                    copy.world_detail_table = table == 1 ? &scene->table : NULL;
                    copy.surface_parameters1[2] = 1.0f;
                    copy.surface_parameters1[3] = 0.3f;
                    static const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
                    add(scene, copy, 0.0f, 0.0f, 0.0f, 1.0f, white);
                }
                break;
            }
        }
    }
}

static void print_bench_line(const char *label, const BTBHGPUPipelineCacheStatus *status, double device_ms,
    const PrewarmResult *result, const BTBHGPUPipelineCacheStatus *after, uint32_t batches, uint64_t frame_made) {
    printf("%s state=%u reason=%u device_ms=%.1f load_ms=%.2f prewarm_ms=%.1f created=%u pipelines=%llu "
           "creation_ms=%.1f driver_bytes_at_load=%llu file_bytes=%llu saves=%u unchanged=%u save_ms=%.2f batches=%u "
           "frame_made=%llu\n",
        label, (unsigned)status->state, (unsigned)status->reason, device_ms, status->load_milliseconds,
        result->milliseconds, (unsigned)result->created, (unsigned long long)result->pipelines,
        (double)result->creation_nanoseconds / 1000000.0, (unsigned long long)status->driver_bytes_at_load,
        (unsigned long long)status->file_bytes, (unsigned)after->saves, (unsigned)after->unchanged_saves,
        after->save_milliseconds, (unsigned)batches, (unsigned long long)frame_made);
}

static int run_bench(void) {
    BenchOptions options;
    memset(&options, 0, sizeof(options));
    const char *words = SDL_getenv("BTBH_CACHE_BENCH");
    if (words != NULL) {
        options.desktop = bench_word(words, "desktop");
        options.rc = bench_word(words, "rc");
        options.flat = bench_word(words, "flat");
        options.fade = bench_word(words, "fade");
        options.look = bench_word(words, "look");
        options.cel = bench_word(words, "cel");
        options.split = bench_word(words, "split");
    }
    bench_flat = options.flat;
    const uint64_t started = SDL_GetTicksNS();
    BTBHGPUDeviceReport report;
    BTBHGPUDevice *device = make_device(NULL, NULL, &report);
    if (device == NULL) {
        return SMOKE_SKIP;
    }
    const double device_ms = (double)(SDL_GetTicksNS() - started) / 1000000.0;
    BTBHGPUPipelineCacheStatus status;
    read_status(device, &status);
    SmokeWindow smoke = open_window(device, "btbh_gpu_pipeline_cache_smoke bench");
    CacheScene *scene = (CacheScene *)malloc(sizeof(CacheScene));
    assert(scene != NULL);
    build_scene(&smoke, scene);
    bench_scene(&options, scene);
    if (options.look) {
        /* (v2 with its "Cel look" experiment on: the starting set, set before the load screen's prewarm.) */
        BTBHGPUSceneCelLook look;
        btbh_gpu_scene_cel_look_defaults(&look);
        BTBHGPUSceneReport look_report;
        const BTBHGPUResult look_result = btbh_gpu_window_scene_set_cel_look(smoke.window, &look, &look_report);
        assert(look_result == BTBH_GPU_OK);
        (void)look_result;
    }
    uint8_t flags = (uint8_t)BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS;
    if (options.fade) {
        flags = (uint8_t)(flags | BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS);
    }
    const uint8_t cel = (uint8_t)BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS;
    PrewarmResult result;
    PrewarmResult twins;
    memset(&twins, 0, sizeof(twins));
    if (options.cel && options.split) {
        prewarm_scene_flags(&smoke, scene, flags, &result);
        prewarm_scene_flags(&smoke, scene, (uint8_t)(flags | cel), &twins);
    } else {
        prewarm_scene_flags(&smoke, scene, options.cel ? (uint8_t)(flags | cel) : flags, &result);
    }
    uint64_t made = 0u;
    free(frame(&smoke, scene, NULL, &made));
    BTBHGPUPipelineCacheStatus after;
    read_status(device, &after);
    print_bench_line("CACHE_BENCH", &status, device_ms, &result, &after, scene->count, made);
    if (options.cel && options.split) {
        print_bench_line("CACHE_BENCH_CEL", &status, device_ms, &twins, &after, scene->count, made);
    }
    (void)fflush(stdout);
    free(scene);
    close_window(&smoke);
    btbh_gpu_device_destroy(device);
    return 0;
}

/* ------------------------------------------------------------------------------------ main */

int main(void) {
    SDL_GetLogOutputFunction(&default_log, &default_log_data);
    SDL_SetLogOutputFunction(capture_log, NULL);
    if (!load_shader_paths()) {
        return 1;
    }
    const char *mode = SDL_getenv("BTBH_CACHE_SMOKE_MODE");
    if (mode != NULL && strcmp(mode, "bench") == 0) {
        return run_bench();
    }
    /* (The switch this smoke sets itself starts unset.) */
    (void)SDL_unsetenv_unsafe("BTBH_GPU_PIPELINE_CACHE");
    const char *dir_value = SDL_getenv("BTBH_CACHE_SMOKE_DIR");
    if (dir_value != NULL && dir_value[0] != '\0') {
        (void)snprintf(smoke_dir, sizeof(smoke_dir), "%s", dir_value);
    } else {
        const char *base = SDL_GetBasePath();
        (void)snprintf(smoke_dir, sizeof(smoke_dir), "%spipeline-cache-smoke", base != NULL ? base : "");
    }
    (void)SDL_CreateDirectory(smoke_dir);
    BTBHGPUDeviceReport report;
    BTBHGPUDevice *probe = make_device(NULL, NULL, &report);
    if (probe == NULL) {
        printf("btbh_gpu_pipeline_cache_smoke: no GPU device, skipped\n");
        return SMOKE_SKIP;
    }
    /* (The probe, its cache off, stays alive to the end: this smoke makes and destroys some 40 devices, a host one. With
       no other device alive the NVIDIA driver (32.0.16.2114) stops its worker threads at each device's end and starts
       them again with the next; under a heavy CPU load one started late called through its freed data, an access
       violation in nvoglv64.dll's own thread, in 3 of the release check fix's loaded runs. A device alive throughout
       keeps them.) */
    check_without_cache();
    check_cache();
    btbh_gpu_device_destroy(probe);
    printf("btbh_gpu_pipeline_cache_smoke: passed\n");
    return 0;
}
