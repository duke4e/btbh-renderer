/* Round 10 (diagnostic build, branch diag/start-prewarm-round10): the threaded prewarm (BTBH_GPU_DIAG_PREWARM_THREADS)
 * and the pipeline cache (BTBH_GPU_DIAG_PIPELINE_CACHE, which takes an SDL built with
 * patches/sdl-vk-pipeline-cache.patch), on a scene like Be The Bullet Hell v2's title prewarm: the lean tier with the
 * kaiju spot's share (_lean_spot), FSR 1 from half the size, and v2's prewarm extension (gpu.rs prewarm_extend): its
 * 24 pipeline kinds (PREWARM_KINDS and PREWARM_EXTRA) on a plain, a world-detail table, a world-detail and a depth
 * prepass template (the static kinds) and a skinned model (the skinned ones), the Height terrain's 6 lifted kinds on
 * the plain and the table template with both lifts, the soft smoke, still ice, the lit particles (with the particle
 * shadow's copy) and the beams' KEEP_CASCADES_LOOK copies; the post's prewarm_flags PREPASS_BOTH_VARIANTS.
 *
 * The smoke (CTest; hidden windows):
 * - Threads: one window per value of the switch (unset, 1, 2, 4, 6; set in the process before each prewarm), after a
 *   first window that bakes the lean surface detail and stays open (so every window's prewarm makes the same): each
 *   prewarm's prewarm_created_count, the pipelines and shaders it made (btbh_gpu_creation_stats) and its listed
 *   pipelines (BTBH_GPU_LOG_LAZY_CREATION=1's BTBH_GPU_PREWARM_MADE lines, their names without their times: sorted,
 *   and the queued ones in order) are the unset window's; a second prewarm makes nothing; 3 frames after it make no
 *   shader or pipeline and their pictures are the unset window's, byte for byte. Then the same through
 *   btbh_gpu_window_scene_prewarm_views (two views split down the middle, as v2's co-op) and the prewarm in parts (8
 *   batches a call, as v2's prewarm_part), unset and at 4 threads, with a present of views after the views' prewarm.
 *   The switch's value "x" is refused (a single-threaded prewarm, the same counts).
 * - The cache (only with the patched SDL; otherwise one line says it was skipped): a file in BTBH_R10_SMOKE_DIR (default
 *   r10-cache-smoke beside the executable), a device each step: no file (cold: the cache starts empty, the prewarm
 *   makes everything, a save after it); the file (accepted by SDL, the driver's cache non-empty at the start, the same
 *   counts and pictures); the file cut short (20 bytes), cut (half its data), corrupt (one byte of the driver's data
 *   flipped), another vendor's and another driver's (the driver's header changed, the file's hash made again): each
 *   refused, by the renderer or by SDL as it says, the cache empty, the prewarm and the frames as cold, the file saved
 *   good again; then the file with 4 threads (the cache's concurrent creations): accepted, the same counts and pictures.
 *
 * BTBH_R10_MODE=bench: one prewarm of the scene in a fresh process, timed, for Round 10's desktop numbers: a line
 * "R10_BENCH device_ms=... prewarm_ms=... created=... graphics=... compute=... shaders=... threads=<switch>
 * cache=<switch>" (with the switches the process has), then 2 frames that must make nothing.
 * It needs a GPU and the production shaders; with no device it is skipped (77). */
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

#define SMOKE_SKIP 77
#define WINDOW_WIDTH 320u
#define WINDOW_HEIGHT 180u
#define RENDER_WIDTH (WINDOW_WIDTH / 2u)
#define RENDER_HEIGHT (WINDOW_HEIGHT / 2u)
#define MAX_BATCHES 256u
#define MAX_LISTED 1024u
#define NAME_CAPACITY 192u
/* v2's prewarm_part: batches a call. */
#define PART_SLICE 8u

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

/* ------------------------------------------------------------------------------------ the listing */

/* The pipelines the prewarm listed (BTBH_GPU_PREWARM_MADE lines through SDL's log), their names without the time. */
typedef struct Listed {
    char names[MAX_LISTED][NAME_CAPACITY];
    uint32_t count;
} Listed;

static Listed *listing;
static SDL_LogOutputFunction default_log;
static void *default_log_data;

static void SDLCALL capture_log(void *userdata, int category, SDL_LogPriority priority, const char *message) {
    (void)userdata;
    static const char made[] = "BTBH_GPU_PREWARM_MADE kind=";
    if (message != NULL && strncmp(message, made, sizeof(made) - 1u) == 0) {
        const char *kind = message + sizeof(made) - 1u;
        const bool pipeline = strncmp(kind, "graphics_pipeline ", 18u) == 0 || strncmp(kind, "compute_pipeline ", 17u) == 0;
        if (pipeline && listing != NULL && listing->count < MAX_LISTED) {
            const char *ms = strstr(kind, " ms=");
            const char *rest = ms != NULL ? strchr(ms + 4, ' ') : NULL;
            char *out = listing->names[listing->count++];
            const size_t kind_length = ms != NULL ? (size_t)(ms - kind) : strlen(kind);
            (void)snprintf(out, NAME_CAPACITY, "%.*s%s", (int)kind_length, kind, rest != NULL ? rest : "");
        }
        return;
    }
    if (message != NULL && strncmp(message, "BTBH_GPU_LAZY ", 14u) == 0) {
        return;
    }
    if (default_log != NULL) {
        default_log(default_log_data, category, priority, message);
    }
}

static int compare_names(const void *a, const void *b) {
    return strcmp((const char *)a, (const char *)b);
}

/* Whether a listed pipeline is one the threaded prewarm queues (by the function its name ends with). */
static bool queued_name(const char *name) {
    return strstr(name, "(scene_create_model_pipeline)") != NULL ||
        strstr(name, "(scene_create_fullscreen_pipeline_staged)") != NULL ||
        strstr(name, "(scene_ensure_post_pipeline)") != NULL ||
        strstr(name, "(scene_create_shadow_pipelines)") != NULL ||
        strstr(name, "(scene_ensure_prepass_pipeline)") != NULL ||
        strncmp(name, "compute_pipeline cs=production_fsr3", 35u) == 0;
}

/* `got` against `want`: the same names, sorted; and the queued ones in the same order. */
static void expect_same_listing(const char *what, const Listed *want, const Listed *got) {
    if (got->count != want->count) {
        fprintf(stderr, "%s: %u pipelines listed, the unset run %u\n", what, (unsigned)got->count, (unsigned)want->count);
    }
    assert(got->count == want->count);
    Listed *a = (Listed *)malloc(sizeof(Listed));
    Listed *b = (Listed *)malloc(sizeof(Listed));
    assert(a != NULL && b != NULL);
    *a = *want;
    *b = *got;
    qsort(a->names, a->count, NAME_CAPACITY, compare_names);
    qsort(b->names, b->count, NAME_CAPACITY, compare_names);
    for (uint32_t index = 0u; index < a->count; ++index) {
        if (strcmp(a->names[index], b->names[index]) != 0) {
            fprintf(stderr, "%s: listed %s, the unset run %s\n", what, b->names[index], a->names[index]);
        }
        assert(strcmp(a->names[index], b->names[index]) == 0);
    }
    uint32_t at_want = 0u;
    uint32_t at_got = 0u;
    uint32_t queued = 0u;
    for (;;) {
        while (at_want < want->count && !queued_name(want->names[at_want])) {
            at_want += 1u;
        }
        while (at_got < got->count && !queued_name(got->names[at_got])) {
            at_got += 1u;
        }
        if (at_want == want->count || at_got == got->count) {
            break;
        }
        if (strcmp(want->names[at_want], got->names[at_got]) != 0) {
            fprintf(stderr, "%s: queued pipeline %u is %s, the unset run's %s\n", what, (unsigned)queued,
                got->names[at_got], want->names[at_want]);
        }
        assert(strcmp(want->names[at_want], got->names[at_got]) == 0);
        at_want += 1u;
        at_got += 1u;
        queued += 1u;
    }
    assert(at_want == want->count && at_got == got->count);
    free(a);
    free(b);
}

/* ------------------------------------------------------------------------------------ the scene */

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

/* The lighting: a flat ambient and a sun, the sun's shadow off, and v2's kaiju spot (the lean tier's (f) frame): its
   orthographic map along the sun round the diorama's middle, the occluder's share sun only. */
static BTBHGPUSceneLighting r10_lighting(void) {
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

static BTBHGPUScenePost r10_post(void) {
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

typedef struct R10Scene {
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
} R10Scene;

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

static void add(R10Scene *scene, BTBHGPUSceneGeometryBatch batch, float x, float y, float z, float s, const float rgba[4]) {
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

/* Builds the scene in place (its batches point into it). */
static void build_scene(const SmokeWindow *smoke, R10Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    const float eye[3] = {-2.4f, 6.0f, 6.2f};
    const float centre[3] = {-1.0f, 0.0f, 0.0f};
    scene->camera = look_at(eye, centre, 0.8f, NULL);
    scene->lighting = r10_lighting();
    scene->post = r10_post();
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
    BTBHGPUSceneGeometryBatch lifted = cube_batch(smoke);
    lifted.height_lift = &scene->lifts[0];
    lifted.flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
    lifted.spot_shadow_visible = 0u;
    add(scene, lifted, -1.0f, 0.0f, -2.5f, 0.8f, white);
    BTBHGPUSceneGeometryBatch prepassed = cube_batch(smoke);
    prepassed.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
    add(scene, prepassed, -3.0f, 0.4f, 2.0f, 0.8f, slate);
    BTBHGPUSceneGeometryBatch glass = cube_batch(smoke);
    glass.transparency_enabled = 1u;
    glass.albedo_alpha = 140u;
    glass.spot_shadow_visible = 0u;
    add(scene, glass, 1.5f, 1.0f, 2.5f, 1.0f, gold);
    scene->frame_count = scene->count;
    /* v2's extension: each kind on its templates (full_templates: the plain one, the table's, the world detail's, and
       here a prepassed plain one, as a city's first batch carries the prepass bit; the skinned model for the skinned
       kinds). */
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
    /* The soft smoke (the scene shader's transparent pipeline and the distance pass). */
    BTBHGPUSceneGeometryBatch soft = applied(&soft_smoke_kind, templates[0]);
    soft.surface_variant = BTBH_GPU_SCENE_SURFACE_SOFT_PARTICLE;
    soft.surface_parameters0[0] = 0.6f;
    add(scene, soft, 0.0f, 0.0f, 0.0f, 1.0f, white);
    /* The lifted kinds on the plain and the table template, with each lift. */
    for (uint32_t kind = 0u; kind < SDL_arraysize(lifted_kinds); ++kind) {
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
    /* Still ice. */
    BTBHGPUSceneGeometryBatch ice = templates[0];
    ice.surface_variant = BTBH_GPU_SCENE_SURFACE_ICE;
    add(scene, ice, 0.0f, 0.0f, 0.0f, 1.0f, white);
    /* The beams' copies with KEEP_CASCADES_LOOK. */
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
    /* The lit smoke's particles and their particle shadow's copy. */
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

/* ------------------------------------------------------------------------------------ windows */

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

/* ------------------------------------------------------------------------------------ prewarms and frames */

static void set_threads(const char *value) {
    if (value == NULL) {
        (void)SDL_unsetenv_unsafe("BTBH_GPU_DIAG_PREWARM_THREADS");
    } else {
        (void)SDL_setenv_unsafe("BTBH_GPU_DIAG_PREWARM_THREADS", value, 1);
    }
}

static BTBHGPUScenePost prewarm_post(const R10Scene *scene) {
    BTBHGPUScenePost post = scene->post;
    post.prewarm_flags = (uint8_t)BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS;
    return post;
}

/* The views of the co-op split: the camera twice, the frame's halves (render pixels). */
static void split_views(const R10Scene *scene, BTBHGPUSceneView views[2]) {
    memset(views, 0, 2u * sizeof(views[0]));
    for (uint32_t index = 0u; index < 2u; ++index) {
        memcpy(views[index].view_projection, scene->camera.view_projection, sizeof(views[index].view_projection));
        memcpy(views[index].right, scene->camera.right, sizeof(views[index].right));
        memcpy(views[index].up, scene->camera.up, sizeof(views[index].up));
        memcpy(views[index].position, scene->camera.position, sizeof(views[index].position));
    }
    views[0].clip[0] = -1.0f;
    views[0].clip[2] = (float)RENDER_WIDTH * 0.5f;
    views[1].clip[0] = 1.0f;
    views[1].clip[2] = -(float)RENDER_WIDTH * 0.5f;
}

typedef enum PrewarmWay {
    PREWARM_WINDOW = 0,
    PREWARM_VIEWS,
    PREWARM_PARTS,
} PrewarmWay;

typedef struct PrewarmResult {
    uint32_t created;
    uint64_t pipelines;
    uint64_t shaders;
    double milliseconds;
    Listed listed;
} PrewarmResult;

static void prewarm_scene(SmokeWindow *smoke, const R10Scene *scene, PrewarmWay way, PrewarmResult *out) {
    memset(out, 0, sizeof(*out));
    const BTBHGPUScenePost post = prewarm_post(scene);
    BTBHGPUCreationStats before;
    btbh_gpu_creation_stats(&before);
    listing = &out->listed;
    const uint64_t started = SDL_GetTicksNS();
    if (way == PREWARM_PARTS) {
        for (uint32_t from = 0u; from < scene->count; from += PART_SLICE) {
            BTBHGPUSceneReport report;
            memset(&report, 0, sizeof(report));
            const uint32_t count = SDL_min(PART_SLICE, scene->count - from);
            const BTBHGPUResult result = btbh_gpu_window_scene_prewarm(smoke->window, shader_paths[0], shader_paths[1],
                shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
                shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT,
                &scene->lighting, &post, &scene->batches[from], count, &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "prewarm part at %u: %s\n", (unsigned)from, report.message);
            }
            assert(result == BTBH_GPU_OK);
            out->created += report.prewarm_created_count;
        }
    } else {
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        BTBHGPUResult result;
        if (way == PREWARM_VIEWS) {
            BTBHGPUSceneView views[2];
            split_views(scene, views);
            result = btbh_gpu_window_scene_prewarm_views(smoke->window, shader_paths[0], shader_paths[1],
                shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
                shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT,
                views, 2u, &scene->lighting, &post, scene->batches, scene->count, &report);
        } else {
            result = btbh_gpu_window_scene_prewarm(smoke->window, shader_paths[0], shader_paths[1], shader_paths[2],
                shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7], shader_paths[8],
                shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT,
                &scene->lighting, &post, scene->batches, scene->count, &report);
        }
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "prewarm: %s\n", report.message);
        }
        assert(result == BTBH_GPU_OK);
        out->created = report.prewarm_created_count;
    }
    out->milliseconds = (double)(SDL_GetTicksNS() - started) / 1000000.0;
    listing = NULL;
    BTBHGPUCreationStats after;
    btbh_gpu_creation_stats(&after);
    out->pipelines = pipelines_of(&after) - pipelines_of(&before);
    out->shaders = after.shaders - before.shaders;
}

/* A frame of the scene's own draws (the window's present, or the views'), copied out and read back; it must make
   nothing (the prewarm covered it). */
static uint8_t *frame(SmokeWindow *smoke, const R10Scene *scene, bool views_frame) {
    BTBHGPUCreationStats before;
    btbh_gpu_creation_stats(&before);
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUResult result;
    if (views_frame) {
        BTBHGPUSceneView views[2];
        BTBHGPUSceneViewReport view_reports[2];
        memset(view_reports, 0, sizeof(view_reports));
        split_views(scene, views);
        result = btbh_gpu_window_scene_present_views(smoke->window, shader_paths[0], shader_paths[1], shader_paths[2],
            shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7], shader_paths[8],
            shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT, views, 2u,
            &scene->lighting, &scene->post, &scene->instances[0][0], scene->frame_count, scene->frame_count,
            scene->batches, NULL, NULL, scene->frame_count, 20u, 24u, 30u, 255u, view_reports, &report);
    } else {
        result = smoke_present_instances(smoke->window, shader_paths[0], shader_paths[1], shader_paths[2],
            shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7], shader_paths[8],
            shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT,
            scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
            &scene->lighting, &scene->post, &scene->instances[0][0], scene->frame_count, scene->frame_count,
            scene->batches, scene->frame_count, 20u, 24u, 30u, 255u, &report);
    }
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "frame: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    BTBHGPUTextureReport copied;
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    uint8_t *pixels = read_texture(smoke->window, smoke->frame);
    BTBHGPUCreationStats after;
    btbh_gpu_creation_stats(&after);
    if (after.shaders != before.shaders || pipelines_of(&after) != pipelines_of(&before)) {
        fprintf(stderr, "a frame after the prewarm made %llu shaders and %llu pipelines\n",
            (unsigned long long)(after.shaders - before.shaders),
            (unsigned long long)(pipelines_of(&after) - pipelines_of(&before)));
    }
    assert(after.shaders == before.shaders && pipelines_of(&after) == pipelines_of(&before));
    return pixels;
}

static void expect_same_pixels(const char *what, const uint8_t *a, const uint8_t *b) {
    const size_t size = (size_t)WINDOW_WIDTH * WINDOW_HEIGHT * 4u;
    size_t differ = 0u;
    for (size_t index = 0u; index < size; index += 4u) {
        differ += memcmp(a + index, b + index, 4u) != 0 ? 1u : 0u;
    }
    if (differ != 0u) {
        fprintf(stderr, "%s: %zu pixels differ from the unset run's\n", what, differ);
    }
    assert(differ == 0u);
}

/* Counts the lit pixels (any channel past the clear's by 8 levels): the frame drew. */
static uint32_t drawn_pixels(const uint8_t *pixels) {
    uint32_t drawn = 0u;
    for (size_t index = 0u; index < (size_t)WINDOW_WIDTH * WINDOW_HEIGHT; ++index) {
        const uint8_t *p = pixels + index * 4u;
        drawn += (abs((int)p[0] - 20) > 8 || abs((int)p[1] - 24) > 8 || abs((int)p[2] - 30) > 8) ? 1u : 0u;
    }
    return drawn;
}

typedef struct Run {
    PrewarmResult prewarm;
    uint8_t *frames[3];
} Run;

/* One window's run: the prewarm (`way`), a second one (makes nothing), 3 frames (make nothing). */
static void run_window(BTBHGPUDevice *device, const char *threads, PrewarmWay way, Run *run) {
    set_threads(threads);
    SmokeWindow smoke = open_window(device, "btbh_gpu_prewarm_r10_smoke");
    R10Scene *scene = (R10Scene *)malloc(sizeof(R10Scene));
    assert(scene != NULL);
    build_scene(&smoke, scene);
    prewarm_scene(&smoke, scene, way, &run->prewarm);
    PrewarmResult again;
    prewarm_scene(&smoke, scene, way, &again);
    assert(again.created == 0u && again.pipelines == 0u && again.shaders == 0u && again.listed.count == 0u);
    for (uint32_t index = 0u; index < 3u; ++index) {
        run->frames[index] = frame(&smoke, scene, way == PREWARM_VIEWS);
        assert(drawn_pixels(run->frames[index]) > 1000u);
    }
    printf("r10 smoke: %-6s threads=%-5s batches %u (frame %u): prewarm made %u objects, %llu pipelines, %llu shaders, "
           "%u pipelines listed, %.1f ms; a second prewarm and 3 frames made nothing\n",
        way == PREWARM_WINDOW ? "window" : (way == PREWARM_VIEWS ? "views" : "parts"),
        threads != NULL ? threads : "unset", (unsigned)scene->count, (unsigned)scene->frame_count,
        (unsigned)run->prewarm.created, (unsigned long long)run->prewarm.pipelines,
        (unsigned long long)run->prewarm.shaders, (unsigned)run->prewarm.listed.count, run->prewarm.milliseconds);
    (void)fflush(stdout);
    free(scene);
    close_window(&smoke);
    set_threads(NULL);
}

static void free_run(Run *run) {
    for (uint32_t index = 0u; index < 3u; ++index) {
        free(run->frames[index]);
    }
}

static void expect_same_run(const char *what, const Run *want, const Run *got) {
    assert(got->prewarm.created == want->prewarm.created);
    assert(got->prewarm.pipelines == want->prewarm.pipelines);
    assert(got->prewarm.shaders == want->prewarm.shaders);
    expect_same_listing(what, &want->prewarm.listed, &got->prewarm.listed);
    for (uint32_t index = 0u; index < 3u; ++index) {
        expect_same_pixels(what, want->frames[index], got->frames[index]);
    }
}

static void check_threads(BTBHGPUDevice *device) {
    /* (The lean surface detail is baked once a device, by its first lean pipeline, and released with the last runtime
       that holds it: this window keeps it, so every window below makes the same.) */
    SmokeWindow keeper = open_window(device, "btbh_gpu_prewarm_r10_smoke keeper");
    R10Scene *scene = (R10Scene *)malloc(sizeof(R10Scene));
    assert(scene != NULL);
    build_scene(&keeper, scene);
    PrewarmResult warm;
    prewarm_scene(&keeper, scene, PREWARM_WINDOW, &warm);
    free(scene);
    static const PrewarmWay ways[3] = {PREWARM_WINDOW, PREWARM_VIEWS, PREWARM_PARTS};
    static const char *const values[] = {"1", "2", "4", "6", " 3 \r\n"};
    for (uint32_t way_index = 0u; way_index < 3u; ++way_index) {
        const PrewarmWay way = ways[way_index];
        Run *unset = (Run *)calloc(1u, sizeof(Run));
        assert(unset != NULL);
        run_window(device, NULL, way, unset);
        assert(unset->prewarm.pipelines >= 1u && unset->prewarm.listed.count == unset->prewarm.pipelines);
        const uint32_t value_count = way == PREWARM_WINDOW ? (uint32_t)SDL_arraysize(values) : 1u;
        for (uint32_t value = 0u; value < value_count; ++value) {
            const char *threads = way == PREWARM_WINDOW ? values[value] : "4";
            Run *run = (Run *)calloc(1u, sizeof(Run));
            assert(run != NULL);
            run_window(device, threads, way, run);
            char what[64];
            (void)snprintf(what, sizeof(what), "threads %s (%s)", threads,
                way == PREWARM_WINDOW ? "window" : (way == PREWARM_VIEWS ? "views" : "parts"));
            expect_same_run(what, unset, run);
            free_run(run);
            free(run);
        }
        if (way == PREWARM_WINDOW) {
            /* A value the switch refuses runs single-threaded: the same. */
            Run *refused = (Run *)calloc(1u, sizeof(Run));
            assert(refused != NULL);
            run_window(device, "x", way, refused);
            expect_same_run("threads x (refused)", unset, refused);
            free_run(refused);
            free(refused);
        }
        free_run(unset);
        free(unset);
    }
    close_window(&keeper);
    printf("r10 smoke: threads: every value made what the unset prewarm made (counts, listed pipelines, the queued ones "
           "in order), nothing after its prewarm, the same pictures\n");
    (void)fflush(stdout);
}

/* ------------------------------------------------------------------------------------ the cache */

static char cache_path[1024];

static BTBHGPUDevice *create_device(void) {
    BTBHGPUDeviceDescriptor descriptor;
    memset(&descriptor, 0, sizeof(descriptor));
    descriptor.backend = SMOKE_BACKEND;
    BTBHGPUDeviceReport report;
    return btbh_gpu_device_create(&descriptor, &report);
}

static uint8_t *read_file(const char *path, size_t *size) {
    *size = 0u;
    return (uint8_t *)SDL_LoadFile(path, size);
}

static void write_file(const char *path, const uint8_t *bytes, size_t size) {
    SDL_IOStream *stream = SDL_IOFromFile(path, "wb");
    assert(stream != NULL);
    assert(SDL_WriteIO(stream, bytes, size) == size);
    assert(SDL_CloseIO(stream));
}

static uint64_t fnv64(const uint8_t *bytes, size_t size) {
    uint64_t hash = 14695981039346656037ull;
    for (size_t index = 0u; index < size; ++index) {
        hash ^= bytes[index];
        hash *= 1099511628211ull;
    }
    return hash;
}

/* The file's hash (bytes 24..31, little-endian) made again over its data. */
static void rehash(uint8_t *bytes, size_t size) {
    const uint64_t hash = fnv64(bytes + 32u, size - 32u);
    for (uint32_t index = 0u; index < 8u; ++index) {
        bytes[24u + index] = (uint8_t)(hash >> (8u * index));
    }
}

typedef struct CacheRun {
    BTBHGPUPipelineCacheTestState state;
    char load[160];
    long long start_size;
    Run run;
} CacheRun;

/* A device made with the switch set to the file, then a window's prewarm and frames, then the device destroyed. */
static void cache_run(const char *threads, CacheRun *out) {
    memset(out, 0, sizeof(*out));
    (void)SDL_setenv_unsafe("BTBH_GPU_DIAG_PIPELINE_CACHE", cache_path, 1);
    BTBHGPUDevice *device = create_device();
    assert(device != NULL);
    btbh_gpu_pipeline_cache_test_state(&out->state);
    const SDL_PropertiesID props = SDL_GetGPUDeviceProperties(device->gpu);
    (void)snprintf(out->load, sizeof(out->load), "%s",
        SDL_GetStringProperty(props, "SDL.gpu.device.vulkan.btbh_pipeline_cache_load", "(none)"));
    out->start_size = (long long)SDL_GetNumberProperty(props, "SDL.gpu.device.vulkan.btbh_pipeline_cache_start_size", -1);
    run_window(device, threads, PREWARM_WINDOW, &out->run);
    BTBHGPUPipelineCacheTestState after;
    btbh_gpu_pipeline_cache_test_state(&after);
    out->state.saves = after.saves;
    btbh_gpu_device_destroy(device);
    (void)SDL_unsetenv_unsafe("BTBH_GPU_DIAG_PIPELINE_CACHE");
    printf("r10 smoke: cache: threads=%s: renderer %s, SDL %s, the driver's cache %lld bytes at the start; %u saves so far\n",
        threads != NULL ? threads : "unset", out->state.verdict != NULL ? out->state.verdict : "passed", out->load,
        out->start_size, (unsigned)out->state.saves);
    (void)fflush(stdout);
}

static void expect_cold_after(const char *what, const CacheRun *run, const CacheRun *cold) {
    assert(strcmp(run->load, "accepted") != 0);
    assert(run->start_size >= 0 && run->start_size == cold->start_size);
    expect_same_run(what, &cold->run, &run->run);
}

static void check_cache(void) {
    const char *dir_value = SDL_getenv("BTBH_R10_SMOKE_DIR");
    char dir[900];
    if (dir_value != NULL && dir_value[0] != '\0') {
        (void)snprintf(dir, sizeof(dir), "%s", dir_value);
    } else {
        const char *base = SDL_GetBasePath();
        (void)snprintf(dir, sizeof(dir), "%sr10-cache-smoke", base != NULL ? base : "");
    }
    (void)SDL_CreateDirectory(dir);
    (void)snprintf(cache_path, sizeof(cache_path), "%s/pipelines.bin", dir);
    (void)SDL_RemovePath(cache_path);
    /* 1. No file: cold. */
    CacheRun *cold = (CacheRun *)calloc(1u, sizeof(CacheRun));
    assert(cold != NULL);
    cache_run(NULL, cold);
    if (!cold->state.hooked) {
        printf("r10 smoke: cache: this SDL has no pipeline cache (build it with patches/sdl-vk-pipeline-cache.patch): "
               "skipped\n");
        free_run(&cold->run);
        free(cold);
        return;
    }
    assert(cold->state.requested);
    assert(cold->state.verdict != NULL && strncmp(cold->state.verdict, "no file", 7u) == 0);
    assert(strcmp(cold->load, "empty") == 0);
    assert(cold->state.saves >= 1u);
    size_t size = 0u;
    uint8_t *good = read_file(cache_path, &size);
    assert(good != NULL && size > 64u && memcmp(good, "BTBHVKPC", 8u) == 0);
    const size_t good_size = size;
    printf("r10 smoke: cache: saved %zu bytes after the cold prewarm\n", good_size);
    /* 2. The file: accepted. */
    CacheRun *warm = (CacheRun *)calloc(1u, sizeof(CacheRun));
    assert(warm != NULL);
    cache_run(NULL, warm);
    assert(warm->state.verdict == NULL);
    assert(strcmp(warm->load, "accepted") == 0);
    assert(warm->start_size > cold->start_size);
    expect_same_run("the cache, warm", &cold->run, &warm->run);
    /* 3. Refused files, each followed by a good file saved again. */
    typedef struct Broken {
        const char *what;
        const char *renderer;  /* the renderer's verdict's start, or NULL (SDL's) */
        const char *sdl;       /* SDL's load's start */
    } Broken;
    static const Broken broken[] = {
        {"short (20 bytes)", "rejected by the renderer: shorter", "empty"},
        {"cut (half its data)", "rejected by the renderer: its size", "empty"},
        {"corrupt (a byte of the driver's data)", "rejected by the renderer: its hash", "empty"},
        {"another vendor's", NULL, "rejected: another GPU vendor's"},
        {"another driver's", NULL, "rejected: another driver's"},
    };
    for (uint32_t index = 0u; index < SDL_arraysize(broken); ++index) {
        uint8_t *bytes = read_file(cache_path, &size);
        assert(bytes != NULL && size == good_size);
        size_t written = size;
        switch (index) {
            case 0u: written = 20u; break;
            case 1u: written = 32u + (size - 32u) / 2u; break;
            case 2u: bytes[32u + (size - 32u) / 2u] ^= 0x5au; break;
            case 3u: bytes[32u + 8u] ^= 0x01u; rehash(bytes, size); break; /* VkPipelineCacheHeaderVersionOne.vendorID */
            default: bytes[32u + 16u] ^= 0x01u; rehash(bytes, size); break; /* .pipelineCacheUUID[0] */
        }
        write_file(cache_path, bytes, written);
        SDL_free(bytes);
        CacheRun *run = (CacheRun *)calloc(1u, sizeof(CacheRun));
        assert(run != NULL);
        cache_run(NULL, run);
        if (broken[index].renderer != NULL) {
            assert(run->state.verdict != NULL &&
                strncmp(run->state.verdict, broken[index].renderer, strlen(broken[index].renderer)) == 0);
        } else {
            assert(run->state.verdict == NULL);
        }
        assert(strncmp(run->load, broken[index].sdl, strlen(broken[index].sdl)) == 0);
        expect_cold_after(broken[index].what, run, cold);
        uint8_t *again = read_file(cache_path, &size);
        assert(again != NULL && size > 64u && memcmp(again, "BTBHVKPC", 8u) == 0);
        SDL_free(again);
        printf("r10 smoke: cache: %s refused (%s), drawn as cold, saved good again\n", broken[index].what,
            run->state.verdict != NULL ? run->state.verdict : run->load);
        free_run(&run->run);
        free(run);
    }
    /* 4. The file with 4 threads: the cache's creations from the workers. */
    CacheRun *threaded = (CacheRun *)calloc(1u, sizeof(CacheRun));
    assert(threaded != NULL);
    cache_run("4", threaded);
    assert(threaded->state.verdict == NULL && strcmp(threaded->load, "accepted") == 0 &&
        threaded->start_size > cold->start_size);
    expect_same_run("the cache, warm, 4 threads", &cold->run, &threaded->run);
    free_run(&threaded->run);
    free(threaded);
    SDL_free(good);
    free_run(&warm->run);
    free(warm);
    free_run(&cold->run);
    free(cold);
    printf("r10 smoke: cache: load, save, reload, 5 refused files and a threaded warm start as asked\n");
    (void)fflush(stdout);
}

/* ------------------------------------------------------------------------------------ main */

static bool load_shader_paths(void) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR,
            shader_names[index], SMOKE_SHADER_EXTENSION);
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

static int run_bench(void) {
    const uint64_t started = SDL_GetTicksNS();
    BTBHGPUDevice *device = create_device();
    if (device == NULL) {
        return SMOKE_SKIP;
    }
    const double device_ms = (double)(SDL_GetTicksNS() - started) / 1000000.0;
    SmokeWindow smoke = open_window(device, "btbh_gpu_prewarm_r10_smoke bench");
    R10Scene *scene = (R10Scene *)malloc(sizeof(R10Scene));
    assert(scene != NULL);
    build_scene(&smoke, scene);
    PrewarmResult result;
    prewarm_scene(&smoke, scene, PREWARM_WINDOW, &result);
    for (uint32_t index = 0u; index < 2u; ++index) {
        free(frame(&smoke, scene, false));
    }
    const char *threads = SDL_getenv("BTBH_GPU_DIAG_PREWARM_THREADS");
    const char *cache = SDL_getenv("BTBH_GPU_DIAG_PIPELINE_CACHE");
    printf("R10_BENCH device_ms=%.1f prewarm_ms=%.1f created=%u pipelines=%llu shaders=%llu listed=%u batches=%u "
           "threads=%s cache=%s\n",
        device_ms, result.milliseconds, (unsigned)result.created, (unsigned long long)result.pipelines,
        (unsigned long long)result.shaders, (unsigned)result.listed.count, (unsigned)scene->count,
        threads != NULL && threads[0] != '\0' ? threads : "unset", cache != NULL && cache[0] != '\0' ? "set" : "unset");
    (void)fflush(stdout);
    free(scene);
    close_window(&smoke);
    btbh_gpu_device_destroy(device);
    return 0;
}

int main(void) {
    /* The prewarms' listing (read once a process): its BTBH_GPU_PREWARM_MADE lines are captured below. */
    (void)SDL_setenv_unsafe("BTBH_GPU_LOG_LAZY_CREATION", "1", 1);
    SDL_GetLogOutputFunction(&default_log, &default_log_data);
    SDL_SetLogOutputFunction(capture_log, NULL);
    if (!load_shader_paths()) {
        return 1;
    }
    const char *mode = SDL_getenv("BTBH_R10_MODE");
    if (mode != NULL && strcmp(mode, "bench") == 0) {
        /* (The bench keeps SDL's own log output: its BTBH_GPU_PREWARM_MADE lines give each creation's time.) */
        SDL_SetLogOutputFunction(default_log, default_log_data);
        return run_bench();
    }
    /* (The switches this smoke sets itself start unset.) */
    (void)SDL_unsetenv_unsafe("BTBH_GPU_DIAG_PREWARM_THREADS");
    (void)SDL_unsetenv_unsafe("BTBH_GPU_DIAG_PIPELINE_CACHE");
    BTBHGPUDevice *device = create_device();
    if (device == NULL) {
        printf("btbh_gpu_prewarm_r10_smoke: no GPU device, skipped\n");
        return SMOKE_SKIP;
    }
    check_threads(device);
    btbh_gpu_device_destroy(device);
    check_cache();
    printf("btbh_gpu_prewarm_r10_smoke: passed\n");
    return 0;
}
