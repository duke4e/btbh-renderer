/* The lean scene shaders (RFC 0022, since 0.24.0, BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS): a lean frame draws every
 * lit batch with production_model_lean.frag (the sun's shadow on), production_model_lean_spot.frag (the sun's off, the
 * spot's on, one colour target) or production_model_lean_unshadowed.frag, compile-time cuts of production_model.frag.
 * Pictures are 128 x 128 renders into a target, read back, the lean frame against the full one or another lean one.
 *
 * - Kept means kept: in scenes lit by emission alone (every light's energy 0) a grid of the readability features (rim
 *   ranks, a boss tell, two hit flashes, shatter at three stages, dissolve at two, masked emission, unlit 1-3, the
 *   light factor on lit and unlit bodies) draws within KEPT_LEVELS of the full shader's frame, with no shadow, the
 *   sun's and the spot's, on a window of its own whose lazy creation log names the lean file each drew with.
 * - The body shadows (the owner's requirement):
 *   (c) a skinned caster standing on a slab, drawn into the sun's map: within SHADOW_LEVELS of the full shader's
 *       TENT_PCF frame, and its shadow there;
 *   (f) a box alone in the spot's own orthographic map with Be The Bullet Hell v2's occluder flags (sun only,
 *       orthographic) and share, the sun's shadow off: within SHADOW_LEVELS of the full shader's frame (its tent and
 *       occluder gather), and its shadow there. The same with the box out of the spot's map, or the slab with
 *       RECEIVES_NO_SPOT_SHADOW, is the spot-off frame to the byte, and so is a frame with the sun's shadow on too
 *       (_lean draws no spot shadow). Into five colour targets (HBAO) the (f) frame draws with
 *       production_model_lean_spot_targets.frag (RFC 0032, since 0.36.0): its shadow there, nothing on stdout, and
 *       no _lean_spot or _lean_unshadowed pipeline (the lazy creation log); with BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0
 *       (as the identity runs set it) it degrades to _lean_unshadowed as in 0.35.0, the spot-off frame to the byte,
 *       says so once on stdout, and makes no _lean_spot pipeline. A spot
 *       whose occluder share can't act (its strength or its reach 0) draws with _lean_unshadowed (the lazy creation
 *       log), the spot-off frame. Through present_views the share is the lightings the views draw with: views with
 *       their own share draw _lean_spot under a call's lighting without one, views without one draw _lean_unshadowed
 *       under a call's with one, a view without it in a _lean_spot frame draws the spot-off frame's half, and the
 *       views' prewarm picks as their present.
 * - Lit scenes: the sun's PCF on a lit and an unlit-shadowed slab (softness 1 and 2) within SHADOW_LEVELS of the full
 *   shader's TENT_PCF and TENT frames, a lean frame the same bytes whatever the filter (TENT, SOFT, TENT_PCF), and with
 *   the test's zero comparison map the fully shadowed frame (the taps drew, at both call sites). The dig mask's hole
 *   and the alpha cut-off's holes at the same pixels as the full shader's. (Since 0.25.0 the lean look's ambient, its
 *   reflection, the wetness and the baked surface detail have a smoke of their own: btbh_gpu_scene_lean_look_smoke.)
 * - Degraded means drawn, not broken: water, pixel water, glints, glitter, static glitter, a world detail, a
 *   world-detail table, the patterns' bump, the rain on wet ground, the lit windows and the lamp lens's glow, clouds, a
 *   cover layer, lamps and point lights, the spot light, the fill's shadow and the omni shadow each draw as the same
 *   frame without them, to the byte, where the full shaders' frames with and without them differ (the check can
 *   tell); flat ice as the batch without it with its lift and roughness given as colour and factor; a REFRACT batch
 *   draws nothing, and a lean prewarm with it makes what one without it makes (no refraction copy), where a full one
 *   makes more.
 * - A window's lean present (copied out with btbh_gpu_window_copy_pending_scene_texture) is the same scene rendered
 *   into a target of its size, to the byte, with the sun's shadow and with the spot's.
 * - Pipelines: a lean prewarm (window, views, render into a target) then lean frames (presents, views, renders) make 0
 *   objects, every vertex kind among them (static, skinned, lifted, with a table, lifted with a table, prepassed);
 *   a window that never sets the bit holds no lean set (btbh_gpu_scene_lean_pipeline_runtimes); a lean frame in a
 *   folder without the full lit scene shaders draws (it opens none), a full frame there fails; a full frame in a folder
 *   without the lean files draws; a lean frame there fails naming its lean file, and the next good one draws; a full
 *   frame after a lean prewarm makes its pipelines lazily, and the lazy creation log names them, as it names a lean
 *   frame's made without a prewarm.
 * - Refusals: the bit with the radiance cascades on fails the present, the present of views, the render into a target
 *   and the three prewarms with BTBH_GPU_INVALID_ARGUMENT (naming the cascades), a lean present draws after them, and
 *   BTBH_GPU_SCENE_LEAN=0 lets that post draw with the full shaders.
 * - The debug switch BTBH_GPU_SCENE_LEAN: "1" draws a frame as with the bit, "0" as without, another value as asked, a
 *   trailing CR and LF ignored (each frame to the byte the one it stands for); its line on stdout as each state
 *   changes, 8 at most.
 *
 * BTBH_GPU_SCENE_RUNS=verify (CTest's btbh_gpu_scene_lean_smoke_runs_verify): the runs are checked as the other
 * passes' (btbh_gpu_smoke_runs_verify.h). BTBH_LEAN_SMOKE_COST_LOG=1 (CTest's btbh_gpu_scene_lean_smoke_cost_log): only
 * the cost log's check (check_cost_log), its lines read back from stdout: a lean present's frame line ends with
 * tier=lean, a full one's doesn't; a lean present dropped (its scene copied out, submitted outside the canvas) or
 * failed (no lean file), then a canvas-only frame: no tier=lean; a frozen frame (the present captured with
 * btbh_gpu_window_capture_pending_scene_texture, then the canvas, since 0.25.0): tier=lean from a lean present, none
 * from a full one, none on the canvas-only frame after; FSR 3's lean frames (the sun's and (f), with
 * _lean_spot_targets, or degraded with BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0), after a lean prewarm with FSR 3, draw,
 * make nothing, and say tier=lean (on Metal, which keeps FSR 1, the same frames through FSR 1, (f) not degraded); a
 * render into a target's line says it for a lean render alone. On Metal two lean
 * files that draw the same light may differ by 1 level (its fast math); Vulkan draws them to the byte.
 *
 * BTBH_LEAN_SMOKE_DUMP=<dir> writes the pictures as PNGs. It needs a GPU and the production shaders; with no device it
 * is skipped (77). */
#undef NDEBUG
#if defined(__linux__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu/btbh_gpu_sdf_terrain.h"
#include "btbh_gpu_smoke_present.h"
#include "btbh_gpu_smoke_meshes.h"
#include "btbh_gpu_smoke_message.h"
#include "btbh_gpu_smoke_runs_verify.h"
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

#if !defined(BTBH_GPU_SCENE_HAS_LEAN_SCENE_SHADERS)
#error "BTBH_GPU_SCENE_HAS_LEAN_SCENE_SHADERS is defined with BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS"
#endif

#define SMOKE_SKIP 77
#define WINDOW_WIDTH 160u
#define WINDOW_HEIGHT 90u
#define PICTURE_SIZE 128u
/* The lean frame against the full one where their light is the same, in 8-bit levels: the largest difference of a
   channel. */
#define KEPT_LEVELS 1
#define SHADOW_LEVELS 2
/* Texels a shadow darkens by more than 24 levels (summed over the channels), at the least. */
#define MIN_SHADOW_TEXELS 300u
#define MAX_BATCHES 24u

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

/* The full lit scene shaders, which a lean frame never reads, and the lean files. */
static const char *const full_lit_names[12] = {
    "production_model.frag",
    "production_model_2d_shadows.frag",
    "production_model_unshadowed.frag",
    "production_model_rc.frag",
    "production_model_rc_2d_shadows.frag",
    "production_model_rc_unshadowed.frag",
    "production_model_cover.frag",
    "production_model_cover_2d_shadows.frag",
    "production_model_cover_unshadowed.frag",
    "production_model_cover_rc.frag",
    "production_model_cover_rc_2d_shadows.frag",
    "production_model_cover_rc_unshadowed.frag",
};
static const char *const lean_names[3] = {
    "production_model_lean.frag",
    "production_model_lean_spot.frag",
    "production_model_lean_unshadowed.frag",
};

static void set_shader_dir(const char *directory) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(
            shader_paths[index],
            sizeof(shader_paths[index]),
            "%s/%s%s",
            directory,
            shader_names[index],
            SMOKE_SHADER_EXTENSION
        );
    }
}

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    /* A unit cube wound to be lit on the outside. */
    BTBHGPUCustomMesh *cube;
    /* skinned-quad.gltf: a unit quad in local x and y, its one joint bobbing. */
    BTBHGPUModel *skinned;
    BTBHGPUAnimationLibrary *animation;
    /* Where each window frame is copied (the frame's scene is finished by the copy, not a canvas). */
    BTBHGPUTexture *frame;
    /* The pictures' target. */
    BTBHGPUTexture *picture;
    /* A checker of emission (the plates' masked emission), a checker of alpha (the cut-off), a world detail's albedo,
       a one-layer table and a 2 x 2 heightfield. */
    BTBHGPUTexture *emission_checker;
    BTBHGPUTexture *alpha_checker;
    BTBHGPUTexture *detail_albedo;
    BTBHGPUTexture *table_layers;
    BTBHGPUTexture *heightfield;
} SmokeWindow;

/* Column-major 4x4 helpers in the renderer's convention (right-handed, depth 0..1). */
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

/* A camera at `eye` looking at `centre` with `world_up` up: a perspective one of `fov_y` radians, or `projection` when
   given. */
static SmokeCamera look_at_up(
    const float eye[3],
    const float centre[3],
    const float world_up[3],
    float fov_y,
    const float projection[16]
) {
    SmokeCamera camera;
    memset(&camera, 0, sizeof(camera));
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
        h, 0.0f, 0.0f, 0.0f,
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

static SmokeCamera look_at(const float eye[3], const float centre[3], float fov_y, const float projection[16]) {
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    return look_at_up(eye, centre, world_up, fov_y, projection);
}

/* An orthographic box `half` wide each way round its eye's axis, 1 to 30 units deep. */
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

/* A flat ambient (no image-based light), the sun from `to_sun` (normalised here) at `sun_energy`, no shadow. */
static BTBHGPUSceneLighting base_lighting(const float to_sun_given[3], float sun_energy, float ambient_energy) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    float to_sun[3] = {to_sun_given[0], to_sun_given[1], to_sun_given[2]};
    normalize3(to_sun);
    lighting.ambient_red = 0.8f;
    lighting.ambient_green = 0.85f;
    lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = ambient_energy;
    lighting.directional_energy = sun_energy;
    lighting.directional_red = 1.0f;
    lighting.directional_green = 0.9f;
    lighting.directional_blue = 0.8f;
    lighting.directional_x = -to_sun[0];
    lighting.directional_y = -to_sun[1];
    lighting.directional_z = -to_sun[2];
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    lighting.spot_outer_cutoff = 0.0f;
    return lighting;
}

/* The sun's shadow on: its map's box 16 x 16 units round the origin, 29 deep, along the lighting's sun. */
static void sun_shadow(BTBHGPUSceneLighting *lighting, uint8_t filter, float softness) {
    const float sun[3] = {-lighting->directional_x * 10.0f, -lighting->directional_y * 10.0f,
        -lighting->directional_z * 10.0f};
    const float centre[3] = {0.0f, 0.0f, 0.0f};
    float projection[16];
    orthographic(8.0f, projection);
    const SmokeCamera light = look_at(sun, centre, 1.0f, projection);
    memcpy(lighting->directional_shadow_view_projection, light.view_projection,
        sizeof(lighting->directional_shadow_view_projection));
    lighting->directional_shadow_enabled = 1u;
    lighting->directional_shadow_softness = softness;
    lighting->directional_shadow_filter = filter;
}

/* Be The Bullet Hell v2's kaiju shadow: the spot's map an orthographic one along the sun, 4 x 4 units round `centre`
   (its near plane 1 unit from the eye, 8 units sunward of `centre`; far plane 30), the occluder taking `strength` of
   the sun where it shadows, sun only and orthographic; no spot light. */
static void kaiju_spot(BTBHGPUSceneLighting *lighting, const float centre[3], float strength) {
    const float to_sun[3] = {-lighting->directional_x, -lighting->directional_y, -lighting->directional_z};
    const float eye[3] = {centre[0] + to_sun[0] * 8.0f, centre[1] + to_sun[1] * 8.0f, centre[2] + to_sun[2] * 8.0f};
    float projection[16];
    orthographic(2.0f, projection);
    const SmokeCamera light = look_at(eye, centre, 1.0f, projection);
    memcpy(lighting->spot_shadow_view_projection, light.view_projection, sizeof(lighting->spot_shadow_view_projection));
    lighting->spot_position_x = eye[0];
    lighting->spot_position_y = eye[1];
    lighting->spot_position_z = eye[2];
    lighting->spot_direction_x = -to_sun[0];
    lighting->spot_direction_y = -to_sun[1];
    lighting->spot_direction_z = -to_sun[2];
    lighting->spot_range = 8.0f;
    lighting->spot_energy = 0.0f;
    lighting->spot_shadow_enabled = 1u;
    lighting->spot_shadow_is_omni = 0u;
    lighting->spot_shadow_softness = 1.0f;
    lighting->spot_occluder_shadow_strength = strength;
    lighting->spot_occluder_shadow_reach = 10000.0f;
    lighting->spot_occluder_flags =
        (uint8_t)(BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY | BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC);
}

static BTBHGPUScenePost base_post(bool lean) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_ACES;
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    post.flags = lean ? (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS : 0u;
    return post;
}

/* The horizon-based occlusion on (its mode 1): the opaque pass draws into five colour targets, since 0.36.0 (RFC 0032
   phase 2) four, the ones it reads (five with BTBH_GPU_SCENE_READ_TARGETS=0). */
static void hbao_on(BTBHGPUScenePost *post) {
    post->ssao_enabled = 2u;
    post->ssao_radius = 1.0f;
    post->ssao_intensity = 1.0f;
    post->ssao_power = 1.0f;
    post->ssao_bias = 0.02f;
}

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
    /* No stencil: compare always, replace with reference 0. */
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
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

/* A scene: one instance a batch (16 floats of transform, column-major, then colour and custom), its batches' scene
   and sun-map visibility, the camera, the lighting and the post. */
typedef struct LeanScene {
    SmokeCamera camera;
    float instances[MAX_BATCHES][24];
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    uint8_t scene_visibility[MAX_BATCHES];
    uint8_t shadow_visibility[MAX_BATCHES];
    uint32_t count;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
    uint8_t clear[4];
} LeanScene;

static void scene_begin(LeanScene *scene, const SmokeCamera *camera, const BTBHGPUSceneLighting *lighting) {
    memset(scene, 0, sizeof(*scene));
    scene->camera = *camera;
    scene->lighting = *lighting;
    scene->post = base_post(false);
    scene->clear[0] = 20u;
    scene->clear[1] = 24u;
    scene->clear[2] = 30u;
    scene->clear[3] = 255u;
}

/* Adds `batch` with an instance at (x, y, z), scaled (sx, sy, sz), of `colour`; its custom floats 0. */
static uint32_t scene_add(
    LeanScene *scene,
    BTBHGPUSceneGeometryBatch batch,
    float x,
    float y,
    float z,
    float sx,
    float sy,
    float sz,
    const float colour[4]
) {
    assert(scene->count < MAX_BATCHES);
    const uint32_t index = scene->count;
    float *out = scene->instances[index];
    memset(out, 0, 24 * sizeof(float));
    out[0] = sx;
    out[5] = sy;
    out[10] = sz;
    out[12] = x;
    out[13] = y;
    out[14] = z;
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4 * sizeof(float));
    batch.first_instance = index;
    batch.instance_count = 1u;
    scene->batches[index] = batch;
    scene->scene_visibility[index] = 1u;
    scene->shadow_visibility[index] = 1u;
    scene->count += 1u;
    return index;
}

static void set_custom(LeanScene *scene, uint32_t index, float x, float y, float z, float w) {
    scene->instances[index][20] = x;
    scene->instances[index][21] = y;
    scene->instances[index][22] = z;
    scene->instances[index][23] = w;
}

/* A unit cube (-0.5..0.5), 24 floats a vertex: position, normal, uv, tangent, colour, joints, weights; wound so that
   the renderer lights its outsides. */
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
    BTBHGPUCustomMesh *mesh = smoke_custom_mesh_create(
        window,
        vertices,
        (uint32_t)sizeof(vertices),
        24u,
        indices,
        36u,
        &report
    );
    if (mesh == NULL) {
        fprintf(stderr, "cube: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
}

/* A width x height RGBA8 texture filled by `fill`. */
static BTBHGPUTexture *make_texture(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureColorSpace color_space,
    void (*fill)(uint32_t x, uint32_t y, uint8_t texel[4])
) {
    uint8_t *pixels = malloc((size_t)width * height * 4u);
    assert(pixels != NULL);
    for (uint32_t y = 0u; y < height; ++y) {
        for (uint32_t x = 0u; x < width; ++x) {
            fill(x, y, &pixels[(y * width + x) * 4u]);
        }
    }
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(
        window, pixels, width, height, 0u, BTBH_GPU_TEXTURE_FILTER_NEAREST, BTBH_GPU_TEXTURE_WRAP_REPEAT, color_space,
        &report);
    free(pixels);
    assert(texture != NULL);
    return texture;
}

static void fill_emission_checker(uint32_t x, uint32_t y, uint8_t texel[4]) {
    const uint8_t on = ((x / 2u) + (y / 2u)) % 2u == 0u ? 255u : 0u;
    texel[0] = on;
    texel[1] = on;
    texel[2] = on;
    texel[3] = 255u;
}

static void fill_alpha_checker(uint32_t x, uint32_t y, uint8_t texel[4]) {
    texel[0] = 230u;
    texel[1] = 220u;
    texel[2] = 200u;
    texel[3] = (x + y) % 2u == 0u ? 255u : 0u;
}

static void fill_detail_albedo(uint32_t x, uint32_t y, uint8_t texel[4]) {
    texel[0] = (uint8_t)(120u + 60u * ((x + y) % 2u));
    texel[1] = (uint8_t)(160u - 40u * (x % 2u));
    texel[2] = (uint8_t)(90u + 80u * (y % 2u));
    texel[3] = 255u;
}

/* The texture's bytes (4 a texel), read back through SDL_GPU. */
static uint8_t *read_texture(BTBHGPUWindow *window, BTBHGPUTexture *texture) {
    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t texel = SDL_GPUTextureFormatTexelBlockSize(texture->format);
    assert(texel == 4u);
    const uint32_t size = texture->width * texture->height * texel;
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
    return pixels;
}

static BTBHGPUCreationStats creation_stats(void) {
    BTBHGPUCreationStats stats;
    btbh_gpu_creation_stats(&stats);
    return stats;
}

/* Shaders and pipelines made since `before`. */
static uint64_t made_since(const BTBHGPUCreationStats *before) {
    const BTBHGPUCreationStats now = creation_stats();
    return (now.shaders - before->shaders) + (now.graphics_pipelines - before->graphics_pipelines) +
        (now.compute_pipelines - before->compute_pipelines);
}

/* Pipelines made since `before` (a prewarm's count takes them, not their shaders). */
static uint64_t pipelines_since(const BTBHGPUCreationStats *before) {
    const BTBHGPUCreationStats now = creation_stats();
    return (now.graphics_pipelines - before->graphics_pipelines) + (now.compute_pipelines - before->compute_pipelines);
}

static BTBHGPUResult render_scene(SmokeWindow *smoke, const LeanScene *scene, bool lean, BTBHGPUSceneReport *report) {
    BTBHGPUScenePost post = scene->post;
    if (lean) {
        post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    }
    memset(report, 0, sizeof(*report));
    return btbh_gpu_window_scene_render_to_target(
        smoke->window,
        smoke->picture,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT,
        PICTURE_SIZE,
        PICTURE_SIZE,
        scene->camera.view_projection,
        scene->camera.right,
        scene->camera.up,
        scene->camera.position,
        &scene->lighting,
        &post,
        &scene->instances[0][0],
        scene->count,
        scene->count,
        scene->batches,
        scene->scene_visibility,
        scene->shadow_visibility,
        scene->count,
        scene->clear[0], scene->clear[1], scene->clear[2], scene->clear[3],
        report
    );
}

static uint8_t *picture(SmokeWindow *smoke, const LeanScene *scene, bool lean) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = render_scene(smoke, scene, lean, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "picture (%s): %s\n", lean ? "lean" : "full", report.message);
    }
    assert(result == BTBH_GPU_OK);
    return read_texture(smoke->window, smoke->picture);
}

static void dump(const char *name, const uint8_t *pixels) {
    const char *directory = SDL_getenv("BTBH_LEAN_SMOKE_DUMP");
    if (directory == NULL || directory[0] == '\0') {
        return;
    }
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s.png", directory, name);
    (void)btbh_gpu_write_png_rgba8(path, PICTURE_SIZE, PICTURE_SIZE, pixels);
}

#define PICTURE_BYTES ((size_t)PICTURE_SIZE * PICTURE_SIZE * 4u)

typedef struct Difference {
    int largest;
    uint32_t texels;
    double mean;
} Difference;

static Difference difference(const uint8_t *a, const uint8_t *b) {
    Difference result;
    memset(&result, 0, sizeof(result));
    uint64_t sum = 0u;
    const uint32_t texels = PICTURE_SIZE * PICTURE_SIZE;
    for (uint32_t index = 0u; index < texels; ++index) {
        bool differs = false;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const int d = abs((int)a[index * 4u + channel] - (int)b[index * 4u + channel]);
            sum += (uint64_t)d;
            result.largest = d > result.largest ? d : result.largest;
            differs = differs || d != 0;
        }
        result.texels += differs ? 1u : 0u;
    }
    result.mean = (double)sum / (double)(texels * 3u);
    return result;
}

/* Texels `shaded` is darker than `lit` by more than 24 levels (summed over the channels). */
static uint32_t darker_texels(const uint8_t *lit, const uint8_t *shaded) {
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        int a = 0;
        int b = 0;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            a += lit[index * 4u + channel];
            b += shaded[index * 4u + channel];
        }
        count += a > b + 24 ? 1u : 0u;
    }
    return count;
}

/* Texels brighter than the background (the corner texel, the clear colour after the post) by more than 24 levels
   (summed): what the scene lit. */
static uint32_t lit_texels(const uint8_t *pixels) {
    const int background = pixels[0] + pixels[1] + pixels[2];
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        const int sum = pixels[index * 4u] + pixels[index * 4u + 1u] + pixels[index * 4u + 2u];
        count += sum > background + 24 ? 1u : 0u;
    }
    return count;
}

/* Asserts `lean` within `levels` of `full` (and prints the comparison). */
static void expect_close(const char *what, const uint8_t *lean, const uint8_t *full, int levels) {
    const Difference d = difference(lean, full);
    printf("%s: lean against full: largest %d, mean %.5f levels, %u texels differ\n", what, d.largest, d.mean,
        d.texels);
    (void)fflush(stdout);
    assert(d.largest <= levels);
}

static void expect_same(const char *what, const uint8_t *a, const uint8_t *b) {
    const Difference d = difference(a, b);
    if (d.largest != 0 || memcmp(a, b, PICTURE_BYTES) != 0) {
        printf("%s: NOT the same bytes (largest %d, %u texels)\n", what, d.largest, d.texels);
        (void)fflush(stdout);
    }
    assert(memcmp(a, b, PICTURE_BYTES) == 0);
}

/* Two lean files that draw the same light: to the byte on Vulkan; within 1 level on Metal, whose fast math contracts
   two different shaders differently (_lean_spot with nothing in its map against _lean_unshadowed: 1 level in 1 texel
   on an M4 Pro). */
static void expect_same_across_files(const char *what, const uint8_t *a, const uint8_t *b) {
#if defined(__APPLE__)
    const Difference d = difference(a, b);
    printf("%s: two lean files, largest %d, %u texels differ (Metal: at most 1 level)\n", what, d.largest, d.texels);
    (void)fflush(stdout);
    assert(d.largest <= 1);
#else
    expect_same(what, a, b);
#endif
}

/* ------------------------------------------------------------------------------------ stdout, captured */

/* What the renderer prints on stdout between capture_begin and capture_end (its lines to a file meanwhile). */
typedef struct Capture {
    int saved;
    char path[1024];
} Capture;

static Capture capture_begin(void) {
    Capture capture;
    memset(&capture, 0, sizeof(capture));
    (void)snprintf(capture.path, sizeof(capture.path), "%s/../btbh_lean_smoke_stdout.txt", BTBH_GPU_SMOKE_SHADER_DIR);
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

/* The text printed since capture_begin (free it), stdout back as it was. */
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
    /* (Echoed, so the test's own log keeps it.) */
    fputs(text, stdout);
    (void)fflush(stdout);
    return text;
}

static uint32_t count_lines_with(const char *text, const char *needle) {
    uint32_t count = 0u;
    const char *at = text;
    while ((at = strstr(at, needle)) != NULL) {
        count += 1u;
        at += strlen(needle);
    }
    return count;
}

/* ------------------------------------------------------------------------------------ windows */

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
    smoke.skinned = btbh_gpu_window_model_load(
        smoke.window, BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-quad.gltf", &model_report);
    if (smoke.skinned == NULL) {
        fprintf(stderr, "skinned-quad.gltf: %s\n", model_report.message);
    }
    assert(smoke.skinned != NULL);
    BTBHGPUAnimationLibraryReport animation_report;
    memset(&animation_report, 0, sizeof(animation_report));
    smoke.animation = btbh_gpu_animation_library_load(
        BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-quad.gltf", &animation_report);
    assert(smoke.animation != NULL);
    BTBHGPUTextureReport texture_report;
    smoke.frame = btbh_gpu_window_render_target_create(
        smoke.window, WINDOW_WIDTH, WINDOW_HEIGHT, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.frame != NULL);
    smoke.picture = btbh_gpu_window_render_target_create(
        smoke.window, PICTURE_SIZE, PICTURE_SIZE, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.picture != NULL);
    smoke.emission_checker =
        make_texture(smoke.window, 8u, 8u, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB, fill_emission_checker);
    smoke.alpha_checker = make_texture(smoke.window, 8u, 8u, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB, fill_alpha_checker);
    smoke.detail_albedo = make_texture(smoke.window, 4u, 4u, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB, fill_detail_albedo);
    uint8_t layer[4 * 4 * 4];
    for (uint32_t index = 0u; index < 16u; ++index) {
        /* (A packed table layer: a tilted normal in rg, the ORM's roughness factor in g, the grey albedo in b.) */
        layer[index * 4u + 0u] = (uint8_t)(100u + 50u * (index % 2u));
        layer[index * 4u + 1u] = (uint8_t)(150u - 40u * (index % 3u));
        layer[index * 4u + 2u] = (uint8_t)(140u + 30u * (index % 4u));
        layer[index * 4u + 3u] = 255u;
    }
    const uint8_t *layers[1] = {layer};
    smoke.table_layers = btbh_gpu_window_texture_array_create_rgba8_ex(
        smoke.window, layers, 4u, 4u, 1u, 0u, BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT,
        BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &texture_report);
    assert(smoke.table_layers != NULL);
    const float heights[4] = {0.4f, 0.6f, 0.5f, 0.7f};
    smoke.heightfield = btbh_gpu_window_heightfield_create(smoke.window, heights, 2u, 2u, &texture_report);
    assert(smoke.heightfield != NULL);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->frame);
    btbh_gpu_texture_destroy(smoke->picture);
    btbh_gpu_texture_destroy(smoke->emission_checker);
    btbh_gpu_texture_destroy(smoke->alpha_checker);
    btbh_gpu_texture_destroy(smoke->detail_albedo);
    btbh_gpu_texture_destroy(smoke->table_layers);
    btbh_gpu_texture_destroy(smoke->heightfield);
    btbh_gpu_custom_mesh_destroy(smoke->cube);
    btbh_gpu_model_destroy(smoke->skinned);
    btbh_gpu_animation_library_destroy(smoke->animation);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

/* ------------------------------------------------------------------------------------ the scenes */

static const float to_sun_side[3] = {8.0f, 6.0f, 3.0f};
static const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float slate[4] = {0.6f, 0.65f, 0.7f, 1.0f};
static const float gold[4] = {1.0f, 0.8f, 0.3f, 1.0f};

/* An oblique camera over the slab round the origin. */
static SmokeCamera slab_camera(void) {
    const float eye[3] = {-2.4f, 6.0f, 2.2f};
    const float centre[3] = {-2.6f, 0.0f, -1.0f};
    return look_at(eye, centre, 0.7f, NULL);
}

/* An 8 x 8 slab, its top at y = 0. */
static uint32_t add_slab(LeanScene *scene, const SmokeWindow *smoke, bool unlit) {
    BTBHGPUSceneGeometryBatch slab = cube_batch(smoke);
    slab.spot_shadow_visible = 0u;
    if (unlit) {
        slab.unlit_enabled = 2u;
    }
    return scene_add(scene, slab, 0.0f, -0.05f, 0.0f, 8.0f, 0.1f, 8.0f, slate);
}

/* The enemies' ground disc: a dark, see-through, unlit flat box (the fast unlit shader). */
static uint32_t add_disc(LeanScene *scene, const SmokeWindow *smoke, float x, float z) {
    BTBHGPUSceneGeometryBatch disc = cube_batch(smoke);
    disc.unlit_enabled = 1u;
    disc.transparency_enabled = 1u;
    disc.albedo_alpha = 102u;
    disc.albedo_red = 20u;
    disc.albedo_green = 24u;
    disc.albedo_blue = 40u;
    disc.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
    disc.spot_shadow_visible = 0u;
    disc.flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
    return scene_add(scene, disc, x, 0.01f, z, 1.2f, 0.01f, 1.2f, white);
}

/* The graphics pipelines the window's lazy creation log recorded since its last report (taken: the log forgets
   them). */
#define LAZY_CAPACITY 512u
typedef struct LazyPipelines {
    BTBHGPULazyCreationEntry entries[LAZY_CAPACITY];
    uint32_t count;
} LazyPipelines;

static void lazy_take(BTBHGPUWindow *window, LazyPipelines *out) {
    static BTBHGPULazyCreationEntry entries[BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY];
    out->count = 0u;
    uint32_t count = 0u;
    do {
        assert(btbh_gpu_window_lazy_creation_report(window, entries, BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY, &count) ==
            BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            if (entries[index].kind == BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE && out->count < LAZY_CAPACITY) {
                out->entries[out->count] = entries[index];
                out->count += 1u;
            }
        }
    } while (count == BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY);
}

/* Of those, the ones named with `needle`; *covered false when one of them no prewarm makes. */
static uint32_t lazy_named(const LazyPipelines *lazy, const char *needle, bool *covered) {
    uint32_t found = 0u;
    if (covered != NULL) {
        *covered = true;
    }
    for (uint32_t index = 0u; index < lazy->count; ++index) {
        if (strstr(lazy->entries[index].name, needle) != NULL) {
            found += 1u;
            if (covered != NULL && lazy->entries[index].prewarm_covers == 0u) {
                *covered = false;
            }
        }
    }
    return found;
}

/* ------------------------------------------------------------------------------------ kept means kept */

static void kept_scene(const SmokeWindow *smoke, uint32_t shadows, LeanScene *scene) {
    const float eye[3] = {0.0f, 13.0f, 3.5f};
    const float centre[3] = {0.0f, 0.0f, 0.0f};
    const SmokeCamera camera = look_at(eye, centre, 0.85f, NULL);
    /* Every light off: the frame is lit by emission and the unlit colours alone. */
    BTBHGPUSceneLighting lighting = base_lighting(to_sun_side, 0.0f, 0.0f);
    if (shadows == 1u) {
        sun_shadow(&lighting, BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, 1.0f);
    } else if (shadows == 2u) {
        const float middle[3] = {0.0f, 0.5f, 0.0f};
        kaiju_spot(&lighting, middle, 0.8f);
    }
    scene_begin(scene, &camera, &lighting);
    const float grey[4] = {0.35f, 0.35f, 0.38f, 1.0f};
    const float orange[4] = {0.9f, 0.45f, 0.15f, 1.0f};
    for (uint32_t index = 0u; index < 16u; ++index) {
        BTBHGPUSceneGeometryBatch batch = cube_batch(smoke);
        const float x = -3.3f + 2.2f * (float)(index % 4u);
        const float z = -3.3f + 2.2f * (float)(index / 4u);
        const float *colour = grey;
        float custom[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        switch (index) {
            case 0: case 1: case 2: case 3: {
                /* Ranks and a boss tell, and the strong and soft hit flashes: SURFACE_RIM. */
                static const float rims[4][5] = {
                    {1.0f, 0.25f, 0.2f, 1.5f, 0.25f},
                    {1.0f, 0.85f, 0.2f, 3.0f, 0.6f},
                    {1.0f, 1.0f, 1.0f, 4.0f, 1.5f},
                    {1.0f, 0.6f, 0.6f, 1.0f, 0.4f},
                };
                batch.surface_variant = BTBH_GPU_SCENE_SURFACE_RIM;
                memcpy(batch.surface_parameters0, rims[index], 4u * sizeof(float));
                batch.surface_parameters1[0] = rims[index][4];
                break;
            }
            case 4: case 5: case 6:
                /* A wreck's shatter at three stages. */
                batch.surface_variant = BTBH_GPU_SCENE_SURFACE_SHATTER;
                batch.surface_parameters0[0] = 1.0f;
                batch.surface_parameters0[1] = 0.4f;
                batch.surface_parameters0[2] = 0.3f;
                batch.surface_parameters0[3] = 1.0f;
                custom[1] = index == 4u ? 0.08f : (index == 5u ? 0.5f : 0.92f);
                custom[2] = 3.0f;
                custom[3] = 1.0f;
                break;
            case 7: case 8:
                /* A death's dissolve at two stages. */
                batch.surface_variant = BTBH_GPU_SCENE_SURFACE_DISSOLVE;
                batch.alpha_cutoff = 0.5f;
                custom[0] = index == 7u ? 0.3f : 0.7f;
                custom[1] = (float)index;
                custom[2] = 1.0f;
                break;
            case 9:
                /* The plates: the masked emission. */
                batch.emission_texture = smoke->emission_checker;
                batch.emission_red = 255u;
                batch.emission_green = 160u;
                batch.emission_blue = 40u;
                batch.emission_energy = 3.0f;
                break;
            case 10: case 11: case 12:
                /* Unlit 1, 2 (shadowed) and 3 (the plain lookup). */
                batch.unlit_enabled = (uint8_t)(index - 9u);
                colour = orange;
                break;
            case 13:
                /* The instance's light factor on a lit, glowing body. */
                batch.flags = BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR;
                batch.emission_red = 80u;
                batch.emission_green = 200u;
                batch.emission_blue = 255u;
                batch.emission_energy = 2.0f;
                custom[0] = 0.5f;
                break;
            case 14:
                /* And on an unlit one. */
                batch.flags = BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR;
                batch.unlit_enabled = 1u;
                colour = orange;
                custom[0] = 2.0f;
                break;
            default:
                /* A plain glowing body. */
                batch.emission_red = 255u;
                batch.emission_green = 255u;
                batch.emission_blue = 200u;
                batch.emission_energy = 1.0f;
                break;
        }
        const uint32_t added = scene_add(scene, batch, x, 0.8f, z, 1.6f, 1.6f, 1.6f, colour);
        set_custom(scene, added, custom[0], custom[1], custom[2], custom[3]);
    }
}

/* The pipelines a lean frame made, by file: it made some with `expected` and none with another lean file or a full lit
   one (the lazy creation log, taken). */
static void expect_drawn_with(BTBHGPUWindow *window, const char *what, const char *expected) {
    static LazyPipelines lazy;
    lazy_take(window, &lazy);
    uint32_t lean_counts[3];
    for (uint32_t index = 0u; index < 3u; ++index) {
        lean_counts[index] = lazy_named(&lazy, lean_names[index], NULL);
    }
    uint32_t full_count = 0u;
    for (uint32_t index = 0u; index < 12u; ++index) {
        full_count += lazy_named(&lazy, full_lit_names[index], NULL);
    }
    const uint32_t expected_count = lazy_named(&lazy, expected, NULL);
    printf("%s: the lazy creation log names %u of the %u pipelines made %s's (_lean %u, _lean_spot %u, "
        "_lean_unshadowed %u, full lit %u)\n", what, expected_count, lazy.count, expected, lean_counts[0],
        lean_counts[1], lean_counts[2], full_count);
    assert(expected_count > 0u);
    assert(lean_counts[0] + lean_counts[1] + lean_counts[2] == expected_count && full_count == 0u);
}

/* On a window of its own (the device's), so that each lean file's pipelines are made, and named, by its first frame. */
static void check_kept(BTBHGPUDevice *device) {
    static const char *const names[3] = {
        "no shadow (_lean_unshadowed)", "the sun's (_lean)", "the spot's (_lean_spot)"
    };
    static const char *const files[3] = {
        "production_model_lean_unshadowed.frag", "production_model_lean.frag", "production_model_lean_spot.frag"
    };
    SmokeWindow own = open_window(device, "BTBH lean smoke: kept");
    SmokeWindow *smoke = &own;
    btbh_gpu_window_set_lazy_creation_log_enabled(smoke->window, 1u);
    for (uint32_t shadows = 0u; shadows < 3u; ++shadows) {
        LeanScene scene;
        kept_scene(smoke, shadows, &scene);
        uint8_t *full = picture(smoke, &scene, false);
        static LazyPipelines drained;
        lazy_take(smoke->window, &drained);
        uint8_t *lean = picture(smoke, &scene, true);
        char what[96];
        (void)snprintf(what, sizeof(what), "kept, %s", names[shadows]);
        expect_drawn_with(smoke->window, what, files[shadows]);
        char name[64];
        (void)snprintf(name, sizeof(name), "kept-%u-full", shadows);
        dump(name, full);
        (void)snprintf(name, sizeof(name), "kept-%u-lean", shadows);
        dump(name, lean);
        const uint32_t lit = lit_texels(lean);
        printf("kept, %s: %u texels lit by emission and unlit colours\n", names[shadows], lit);
        assert(lit >= 2000u);
        expect_close("kept", lean, full, KEPT_LEVELS);
        free(full);
        free(lean);
    }
    close_window(&own);
}

/* ------------------------------------------------------------------------------------ the sun's shadow */

static void sun_scene(const SmokeWindow *smoke, bool unlit_slab, uint8_t filter, float softness, bool with_cube,
    LeanScene *scene) {
    const SmokeCamera camera = slab_camera();
    BTBHGPUSceneLighting lighting = base_lighting(to_sun_side, 2.5f, 0.2f);
    sun_shadow(&lighting, filter, softness);
    scene_begin(scene, &camera, &lighting);
    add_slab(scene, smoke, unlit_slab);
    add_disc(scene, smoke, -1.0f, 1.0f);
    if (with_cube) {
        scene_add(scene, cube_batch(smoke), 0.0f, 2.1f, 0.0f, 1.4f, 1.4f, 1.4f, gold);
    }
}

/* The scene with a 40 x 40 slab at y = 4, between it and the sun, drawn into the sun's map only: every receiver in view
   lies in its shadow. */
static void block_sun(const SmokeWindow *smoke, LeanScene *scene) {
    const uint32_t blocker = scene_add(scene, cube_batch(smoke), 0.0f, 4.0f, 0.0f, 40.0f, 0.1f, 40.0f, slate);
    scene->scene_visibility[blocker] = 0u;
}

static void check_sun(SmokeWindow *smoke) {
    static const float softnesses[2] = {1.0f, 2.0f};
    for (uint32_t unlit = 0u; unlit <= 1u; ++unlit) {
        for (uint32_t index = 0u; index < 2u; ++index) {
            const float softness = softnesses[index];
            LeanScene pcf_scene;
            LeanScene tent_scene;
            LeanScene soft_scene;
            LeanScene open_scene;
            sun_scene(smoke, unlit != 0u, BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, softness, true, &pcf_scene);
            sun_scene(smoke, unlit != 0u, BTBH_GPU_SCENE_SHADOW_FILTER_TENT, softness, true, &tent_scene);
            sun_scene(smoke, unlit != 0u, BTBH_GPU_SCENE_SHADOW_FILTER_SOFT, softness, true, &soft_scene);
            sun_scene(smoke, unlit != 0u, BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, softness, false, &open_scene);
            uint8_t *full_pcf = picture(smoke, &pcf_scene, false);
            uint8_t *full_tent = picture(smoke, &tent_scene, false);
            uint8_t *lean_pcf = picture(smoke, &pcf_scene, true);
            uint8_t *lean_tent = picture(smoke, &tent_scene, true);
            uint8_t *lean_soft = picture(smoke, &soft_scene, true);
            uint8_t *lean_open = picture(smoke, &open_scene, true);
            char name[64];
            (void)snprintf(name, sizeof(name), "sun-%s-soft%u-lean", unlit ? "unlit" : "lit", index + 1u);
            dump(name, lean_pcf);
            (void)snprintf(name, sizeof(name), "sun-%s-soft%u-full-pcf", unlit ? "unlit" : "lit", index + 1u);
            dump(name, full_pcf);
            const uint32_t shadow = darker_texels(lean_open, lean_pcf);
            printf("sun, %s slab, softness %.0f: %u shadow texels in the lean frame\n", unlit ? "unlit" : "lit",
                (double)softness, shadow);
            assert(shadow >= MIN_SHADOW_TEXELS);
            expect_close("sun (TENT_PCF)", lean_pcf, full_pcf, SHADOW_LEVELS);
            expect_close("sun (the full shader's TENT)", lean_pcf, full_tent, SHADOW_LEVELS);
            /* (The lean file takes the taps whatever the filter.) */
            expect_same("sun, lean TENT against TENT_PCF", lean_tent, lean_pcf);
            expect_same("sun, lean SOFT against TENT_PCF", lean_soft, lean_pcf);
            /* Which path draws: with every comparison failing (the test's zero map at the lean files' slot 5) the
               lean frame is the fully shadowed one. */
            LeanScene blocked_scene = pcf_scene;
            block_sun(smoke, &blocked_scene);
            uint8_t *blocked = picture(smoke, &blocked_scene, true);
            assert(darker_texels(lean_pcf, blocked) >= 2000u);
            assert(btbh_gpu_scene_set_shadow_compare_test(smoke->window, true));
            uint8_t *zero = picture(smoke, &pcf_scene, true);
            assert(btbh_gpu_scene_set_shadow_compare_test(smoke->window, false));
            expect_same("sun, lean with every comparison failing against the blocked sun", zero, blocked);
            free(full_pcf);
            free(full_tent);
            free(lean_pcf);
            free(lean_tent);
            free(lean_soft);
            free(lean_open);
            free(blocked);
            free(zero);
        }
    }
}

/* (c): a skinned body standing on the slab casts into the sun's map. */
static void check_skinned_sun(SmokeWindow *smoke) {
    LeanScene scene;
    sun_scene(smoke, false, BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, 1.0f, false, &scene);
    BTBHGPUSceneGeometryBatch body = skinned_batch(smoke);
    const uint32_t caster = scene_add(&scene, body, -1.0f, 0.0f, 0.0f, 2.0f, 2.6f, 2.0f, gold);
    /* (The quad turned a quarter about y, so that it faces the sun's x.) */
    float *matrix = scene.instances[caster];
    matrix[0] = 0.0f;
    matrix[2] = -2.0f;
    matrix[8] = 2.0f;
    matrix[10] = 0.0f;
    uint8_t *full = picture(smoke, &scene, false);
    uint8_t *lean = picture(smoke, &scene, true);
    scene.shadow_visibility[caster] = 0u;
    uint8_t *lean_unshadowed_body = picture(smoke, &scene, true);
    dump("c-skinned-full", full);
    dump("c-skinned-lean", lean);
    const uint32_t shadow = darker_texels(lean_unshadowed_body, lean);
    printf("(c) a skinned body in the sun's map: %u shadow texels in the lean frame\n", shadow);
    assert(shadow >= MIN_SHADOW_TEXELS / 2u);
    expect_close("(c) the skinned body's shadow", lean, full, SHADOW_LEVELS);
    free(full);
    free(lean);
    free(lean_unshadowed_body);
}

/* ------------------------------------------------------------------------------------ the spot's own map: (f) */

static const float to_sun_dusk[3] = {4.0f, 10.0f, 3.0f};

static void spot_scene(const SmokeWindow *smoke, bool spot, bool sun_shadow_on, LeanScene *scene, uint32_t *caster) {
    /* (From the shadow's side: the sun casts it towards -x and -z.) */
    const float eye[3] = {-3.5f, 7.0f, 4.0f};
    const float centre[3] = {0.4f, 0.0f, 0.8f};
    const SmokeCamera camera = look_at(eye, centre, 0.75f, NULL);
    BTBHGPUSceneLighting lighting = base_lighting(to_sun_dusk, 1.3f, 0.35f);
    const float middle[3] = {1.0f, 1.1f, 1.3f};
    kaiju_spot(&lighting, middle, 0.8f);
    lighting.spot_shadow_enabled = spot ? 1u : 0u;
    if (sun_shadow_on) {
        sun_shadow(&lighting, BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, 1.0f);
    }
    scene_begin(scene, &camera, &lighting);
    add_slab(scene, smoke, false);
    add_disc(scene, smoke, 1.0f, 1.3f);
    BTBHGPUSceneGeometryBatch body = cube_batch(smoke);
    /* (The kaiju casts into its own map only, v2's default.) */
    *caster = scene_add(scene, body, middle[0], middle[1], middle[2], 1.2f, 2.2f, 1.2f, gold);
    scene->shadow_visibility[*caster] = 0u;
}

static void check_spot(SmokeWindow *smoke) {
    LeanScene scene;
    LeanScene off;
    uint32_t caster = 0u;
    spot_scene(smoke, true, false, &scene, &caster);
    spot_scene(smoke, false, false, &off, &caster);
    uint8_t *full = picture(smoke, &scene, false);
    uint8_t *lean = picture(smoke, &scene, true);
    uint8_t *full_off = picture(smoke, &off, false);
    uint8_t *lean_off = picture(smoke, &off, true);
    dump("f-full", full);
    dump("f-lean", lean);
    dump("f-lean-spot-off", lean_off);
    const uint32_t shadow = darker_texels(lean_off, lean);
    printf("(f) the kaiju's own map, the sun's shadow off: %u shadow texels in the lean frame (_lean_spot)\n", shadow);
    assert(shadow >= MIN_SHADOW_TEXELS / 2u);
    expect_close("(f) the kaiju's shadow", lean, full, SHADOW_LEVELS);
    expect_close("(f) the spot off", lean_off, full_off, KEPT_LEVELS);
    /* The compiled-in spot with nothing in its map, or on a receiver that takes no spot shadow: the spot-off frame. */
    LeanScene hidden = scene;
    hidden.batches[caster].spot_shadow_visible = 0u;
    uint8_t *lean_hidden = picture(smoke, &hidden, true);
    expect_same_across_files("(f) the kaiju out of its map against the spot off", lean_hidden, lean_off);
    LeanScene no_receive = scene;
    for (uint32_t index = 0u; index < no_receive.count; ++index) {
        no_receive.batches[index].flags |= BTBH_GPU_SCENE_BATCH_RECEIVES_NO_SPOT_SHADOW;
    }
    uint8_t *lean_no_receive = picture(smoke, &no_receive, true);
    expect_same_across_files("(f) every batch with RECEIVES_NO_SPOT_SHADOW against the spot off", lean_no_receive,
        lean_off);
    /* A: with the sun's shadow on too, _lean draws no spot shadow (the kaiju would take (c)). */
    LeanScene with_sun;
    LeanScene with_sun_off;
    spot_scene(smoke, true, true, &with_sun, &caster);
    spot_scene(smoke, false, true, &with_sun_off, &caster);
    uint8_t *lean_a = picture(smoke, &with_sun, true);
    uint8_t *lean_a_off = picture(smoke, &with_sun_off, true);
    expect_same("A: the sun's and the spot's shadow on against the spot off (_lean)", lean_a, lean_a_off);
    free(full);
    free(lean);
    free(full_off);
    free(lean_off);
    free(lean_hidden);
    free(lean_no_receive);
    free(lean_a);
    free(lean_a_off);
}

/* (f) with no share its occluder can take (its strength 0, then its reach 0): _lean_spot would darken nothing (the
   lean tier draws no spot light), so the frame draws with _lean_unshadowed, the spot-off frame to the byte; with the
   share, _lean_spot. On a window of its own, whose lazy creation log names the files. */
static void check_spot_share(BTBHGPUDevice *device) {
    SmokeWindow own = open_window(device, "BTBH lean smoke: the spot's share");
    btbh_gpu_window_set_lazy_creation_log_enabled(own.window, 1u);
    LeanScene off;
    LeanScene no_strength;
    uint32_t caster = 0u;
    spot_scene(&own, false, false, &off, &caster);
    spot_scene(&own, true, false, &no_strength, &caster);
    no_strength.lighting.spot_occluder_shadow_strength = 0.0f;
    LeanScene no_reach = no_strength;
    no_reach.lighting.spot_occluder_shadow_strength = 0.8f;
    no_reach.lighting.spot_occluder_shadow_reach = 0.0f;
    /* (The window's first lean frame: its lit pipelines are made, and named, now.) */
    uint8_t *lean_no_strength = picture(&own, &no_strength, true);
    expect_drawn_with(own.window, "(f) with strength 0", "production_model_lean_unshadowed.frag");
    uint8_t *lean_no_reach = picture(&own, &no_reach, true);
    static LazyPipelines lazy;
    lazy_take(own.window, &lazy);
    const uint32_t spot_made_no_reach = lazy_named(&lazy, "production_model_lean_spot", NULL);
    printf("(f) with reach 0: %u _lean_spot pipelines made\n", spot_made_no_reach);
    assert(spot_made_no_reach == 0u);
    uint8_t *lean_off = picture(&own, &off, true);
    expect_same("(f) with strength 0 against the spot off", lean_no_strength, lean_off);
    expect_same("(f) with reach 0 against the spot off", lean_no_reach, lean_off);
    /* (With the share: _lean_spot, its pipelines made now.) */
    LeanScene with_share;
    spot_scene(&own, true, false, &with_share, &caster);
    uint8_t *lean_share = picture(&own, &with_share, true);
    expect_drawn_with(own.window, "(f) with the share", "production_model_lean_spot.frag");
    assert(memcmp(lean_share, lean_off, PICTURE_BYTES) != 0);
    free(lean_off);
    free(lean_no_strength);
    free(lean_no_reach);
    free(lean_share);
    close_window(&own);
}

/* Two views of `scene`, the window's left and right halves (x below or above 80 of its 160 pixels), each with its own
   lighting (`lightings`; NULL: the view takes the call's). */
static void halves(const LeanScene *scene, const BTBHGPUSceneLighting *const lightings[2], BTBHGPUSceneView views[2]) {
    memset(views, 0, 2u * sizeof(BTBHGPUSceneView));
    for (uint32_t index = 0u; index < 2u; ++index) {
        memcpy(views[index].view_projection, scene->camera.view_projection, sizeof(views[index].view_projection));
        memcpy(views[index].right, scene->camera.right, sizeof(views[index].right));
        memcpy(views[index].up, scene->camera.up, sizeof(views[index].up));
        memcpy(views[index].position, scene->camera.position, sizeof(views[index].position));
        views[index].lighting = lightings[index];
    }
    views[0].clip[0] = -1.0f;
    views[0].clip[2] = (float)(WINDOW_WIDTH / 2u);
    views[1].clip[0] = 1.0f;
    views[1].clip[2] = -(float)(WINDOW_WIDTH / 2u);
}

/* Those views presented lean at the window's size (the call's lighting the scene's), copied out and read back. */
static uint8_t *views_picture(SmokeWindow *smoke, const LeanScene *scene,
    const BTBHGPUSceneLighting *const lightings[2]) {
    BTBHGPUSceneView views[2];
    halves(scene, lightings, views);
    BTBHGPUScenePost post = scene->post;
    post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    BTBHGPUSceneViewReport view_reports[2];
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_present_views(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, WINDOW_WIDTH, WINDOW_HEIGHT, views, 2u, &scene->lighting, &post,
        &scene->instances[0][0], scene->count, scene->count, scene->batches, NULL, NULL, scene->count,
        scene->clear[0], scene->clear[1], scene->clear[2], scene->clear[3], view_reports, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "views: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    BTBHGPUTextureReport copied;
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    return read_texture(smoke->window, smoke->frame);
}

/* Texels of the half `right` (or the left one) where `a` and `b` differ, two columns either side of the seam left
   out. */
static uint32_t half_apart(const uint8_t *a, const uint8_t *b, bool right) {
    uint32_t apart = 0u;
    for (uint32_t y = 0u; y < WINDOW_HEIGHT; ++y) {
        for (uint32_t x = right ? WINDOW_WIDTH / 2u + 2u : 0u; x < (right ? WINDOW_WIDTH : WINDOW_WIDTH / 2u - 2u);
             ++x) {
            const size_t at = ((size_t)y * WINDOW_WIDTH + x) * 4u;
            apart += memcmp(a + at, b + at, 3u) != 0 ? 1u : 0u;
        }
    }
    return apart;
}

/* Two window-size pictures the same bytes. */
static void expect_same_frame(const char *what, const uint8_t *a, const uint8_t *b) {
    const uint32_t apart = half_apart(a, b, false) + half_apart(a, b, true);
    const bool same = memcmp(a, b, (size_t)WINDOW_WIDTH * WINDOW_HEIGHT * 4u) == 0;
    printf("%s: %s (%u texels apart outside the seam)\n", what, same ? "the same bytes" : "NOT the same bytes", apart);
    (void)fflush(stdout);
    assert(same);
}

/* (f) through present_views, whose views carry their own lightings: the spot's share is the views' (as the shader
   takes it), so a frame draws _lean_spot when a lighting a view draws with has one, whatever the call's says. On a
   window of its own, whose lazy creation log names the files:
   - the call's share 0.8, the views' 0: _lean_unshadowed (no _lean_spot made), the spot-off frame;
   - the call's 0, the views' 0.8 (the delta review's case): _lean_spot, apart from the spot-off frame;
   - the call's 0, view 0's 0.8, view 1's 0: _lean_spot; view 1's half the spot-off frame's (its share 0 in the
     shader), view 0's apart (both halves of the views' 0.8 frame are apart from it);
   - on a window of its own, view 0 without a lighting of its own (the call's 0.8), view 1's own 0: _lean_spot drawn
     (the lazy creation log), view 0's half the views' 0.8 frame's, view 1's the spot-off frame's;
   - a lean prewarm of views with the call's 0 and the views' 0.8 covers that frame: a fresh window makes nothing
     after it. */
static void check_views_share(BTBHGPUDevice *device) {
    SmokeWindow own = open_window(device, "BTBH lean smoke: the views' share");
    btbh_gpu_window_set_lazy_creation_log_enabled(own.window, 1u);
    LeanScene off;
    LeanScene on;
    uint32_t caster = 0u;
    spot_scene(&own, false, false, &off, &caster);
    spot_scene(&own, true, false, &on, &caster);
    BTBHGPUSceneLighting none = on.lighting;
    none.spot_occluder_shadow_strength = 0.0f;
    BTBHGPUSceneLighting kaiju = on.lighting;
    kaiju.spot_occluder_shadow_strength = 0.8f;
    const BTBHGPUSceneLighting *const off_views[2] = {&off.lighting, &off.lighting};
    uint8_t *spot_off = views_picture(&own, &off, off_views);
    static LazyPipelines drained;
    lazy_take(own.window, &drained);
    /* The call's share on, the views' off. */
    LeanScene call_on = on;
    call_on.lighting = kaiju;
    const BTBHGPUSceneLighting *const views_off[2] = {&none, &none};
    uint8_t *reverse = views_picture(&own, &call_on, views_off);
    static LazyPipelines lazy;
    lazy_take(own.window, &lazy);
    const uint32_t spot_reverse = lazy_named(&lazy, "production_model_lean_spot", NULL);
    printf("views: the call's share 0.8, the views' 0: %u _lean_spot pipelines made\n", spot_reverse);
    assert(spot_reverse == 0u);
    expect_same_frame("views: the call's share 0.8, the views' 0, against the spot off", reverse, spot_off);
    /* The call's share off, the views' on. */
    LeanScene call_off = on;
    call_off.lighting = none;
    const BTBHGPUSceneLighting *const views_on[2] = {&kaiju, &kaiju};
    uint8_t *own_share = views_picture(&own, &call_off, views_on);
    expect_drawn_with(own.window, "views: the call's share 0, the views' 0.8", "production_model_lean_spot.frag");
    const uint32_t own_left = half_apart(own_share, spot_off, false);
    const uint32_t own_right = half_apart(own_share, spot_off, true);
    printf("views: the call's share 0, the views' 0.8: %u texels apart from the spot off (the left half %u, the right "
        "half %u)\n", own_left + own_right, own_left, own_right);
    /* (The kaiju's shadow falls in both halves: a half that matches the spot-off frame below took no share.) */
    assert(own_left > 0u && own_right > 0u);
    /* One view with the share, one without: the shader draws none in the second. */
    const BTBHGPUSceneLighting *const mixed_views[2] = {&kaiju, &none};
    uint8_t *mixed = views_picture(&own, &call_off, mixed_views);
    lazy_take(own.window, &lazy);
    const uint32_t left_apart = half_apart(mixed, spot_off, false);
    const uint32_t right_apart = half_apart(mixed, spot_off, true);
    const uint32_t left_own = half_apart(mixed, own_share, false);
    printf("views: view 0's share 0.8, view 1's 0: the left half %u texels apart from the spot off (%u from both "
        "views' share), the right half %u; %u pipelines made\n", left_apart, left_own, right_apart, lazy.count);
    assert(left_apart > 0u && left_own == 0u && right_apart == 0u);
    free(reverse);
    free(mixed);
    close_window(&own);
    /* A view on the call's lighting (its share 0.8) beside a view whose own share is 0, on a window of its own: the
       first view's lighting is the call's, so the frame draws _lean_spot, the shadow in the first half alone. */
    SmokeWindow call_view = open_window(device, "BTBH lean smoke: a view on the call's lighting");
    btbh_gpu_window_set_lazy_creation_log_enabled(call_view.window, 1u);
    LeanScene view_off;
    LeanScene view_on;
    spot_scene(&call_view, false, false, &view_off, &caster);
    spot_scene(&call_view, true, false, &view_on, &caster);
    view_on.lighting = kaiju;
    const BTBHGPUSceneLighting *const view_off_lightings[2] = {&view_off.lighting, &view_off.lighting};
    uint8_t *call_view_off = views_picture(&call_view, &view_off, view_off_lightings);
    lazy_take(call_view.window, &drained);
    const BTBHGPUSceneLighting *const call_and_none[2] = {NULL, &none};
    uint8_t *on_call = views_picture(&call_view, &view_on, call_and_none);
    expect_drawn_with(call_view.window, "views: view 0 on the call's share 0.8, view 1's own 0",
        "production_model_lean_spot.frag");
    const uint32_t call_left = half_apart(on_call, call_view_off, false);
    const uint32_t call_left_own = half_apart(on_call, own_share, false);
    const uint32_t call_right = half_apart(on_call, call_view_off, true);
    printf("views: view 0 on the call's share 0.8, view 1's own 0: the left half %u texels apart from the spot off "
        "(%u from the views' 0.8 frame), the right half %u\n", call_left, call_left_own, call_right);
    assert(call_left > 0u && call_left_own == 0u && call_right == 0u);
    free(call_view_off);
    free(on_call);
    free(spot_off);
    free(own_share);
    close_window(&call_view);
    /* The views' prewarm picks as their present. */
    SmokeWindow warm = open_window(device, "BTBH lean smoke: the views' share, prewarmed");
    LeanScene warm_scene;
    spot_scene(&warm, true, false, &warm_scene, &caster);
    warm_scene.lighting = none;
    BTBHGPUSceneView views[2];
    halves(&warm_scene, views_on, views);
    BTBHGPUScenePost post = warm_scene.post;
    post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_prewarm_views(
        warm.window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, WINDOW_WIDTH, WINDOW_HEIGHT, views, 2u, &warm_scene.lighting, &post,
        warm_scene.batches, warm_scene.count, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "views' prewarm: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    const BTBHGPUCreationStats before = creation_stats();
    uint8_t *warm_picture = views_picture(&warm, &warm_scene, views_on);
    const uint64_t made = made_since(&before);
    printf("views: a lean prewarm of views with the call's share 0 and the views' 0.8 made %u; the frame after it "
        "%llu\n", report.prewarm_created_count, (unsigned long long)made);
    assert(report.prewarm_created_count > 0u && made == 0u);
    free(warm_picture);
    close_window(&warm);
}

/* BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0 (read as the renderer reads it, a trailing CR or LF ignored): (f) into more than
   one colour target degrades to _lean_unshadowed as before 0.36.0 (RFC 0032's switch, which the identity runs set). */
static bool spot_targets_old_fall(void) {
    const char *value = SDL_getenv("BTBH_GPU_SCENE_LEAN_SPOT_TARGETS");
    return value != NULL && value[0] == '0' && (value[1] == '\0' || value[1] == '\r' || value[1] == '\n');
}

/* (f) into five colour targets (HBAO). Since 0.36.0 (RFC 0032) it draws with production_model_lean_spot_targets.frag:
   its shadow there, within SHADOW_LEVELS of the full shaders' frame, nothing said, and no _lean_spot or
   _lean_unshadowed pipeline made. With BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0 the frame degrades to _lean_unshadowed (v2's
   decision 19), the spot-off frame to the byte; a line on stdout says so, once a process; no _lean_spot pipeline is
   made. On a window of its own, the first such frame of the process. */
static void check_spot_targets(BTBHGPUDevice *device) {
    const bool old_fall = spot_targets_old_fall();
    SmokeWindow fresh = open_window(device, "BTBH lean smoke: (f) into five targets");
    btbh_gpu_window_set_lazy_creation_log_enabled(fresh.window, 1u);
    LeanScene scene;
    LeanScene off;
    uint32_t caster = 0u;
    spot_scene(&fresh, true, false, &scene, &caster);
    spot_scene(&fresh, false, false, &off, &caster);
    hbao_on(&scene.post);
    hbao_on(&off.post);
    Capture capture = capture_begin();
    uint8_t *lean = picture(&fresh, &scene, true);
    uint8_t *lean_again = picture(&fresh, &scene, true);
    char *said = capture_end(&capture);
    dump("f-hbao-lean", lean);
    const uint32_t lines = count_lines_with(said, "without the spot's own-map shadow");
    printf("(f) into five targets: the degrade line printed %u time(s)\n", lines);
    /* (The pipelines the frames with the spot's shadow made, before the spot-off frame makes _lean_unshadowed's.) */
    static LazyPipelines lazy;
    lazy_take(fresh.window, &lazy);
    uint8_t *lean_off = picture(&fresh, &off, true);
    const uint32_t spot = lazy_named(&lazy, "production_model_lean_spot.frag", NULL);
    const uint32_t targets = lazy_named(&lazy, "production_model_lean_spot_targets.frag", NULL);
    const uint32_t unshadowed = lazy_named(&lazy, "production_model_lean_unshadowed.frag", NULL);
    printf("(f) into five targets: of %u pipelines made, %u _lean_spot's, %u _lean_spot_targets's and %u "
        "_lean_unshadowed's\n", lazy.count, spot, targets, unshadowed);
    if (old_fall) {
        expect_same("(f) into five targets against the spot off", lean, lean_off);
        expect_same("(f) into five targets, again", lean_again, lean_off);
        assert(lines == 1u);
        /* (RFC 0032 phase 2: the opaque pass's own count, four for the HBAO's mode 1, five with
           BTBH_GPU_SCENE_READ_TARGETS=0.) */
        const char *read_targets = SDL_getenv("BTBH_GPU_SCENE_READ_TARGETS");
        const bool all_targets = read_targets != NULL && read_targets[0] == '0' &&
            (read_targets[1] == '\0' || read_targets[1] == '\r' || read_targets[1] == '\n');
        assert(strstr(said, all_targets
            ? "a render into a target with the sun's shadow off and the spot's on draws into 5 colour"
            : "a render into a target with the sun's shadow off and the spot's on draws into 4 colour") != NULL);
        assert(strstr(said, "(HBAO)") != NULL);
        assert(spot == 0u && targets == 0u && unshadowed > 0u);
    } else {
        uint8_t *full = picture(&fresh, &scene, false);
        expect_close("(f) into five targets: _lean_spot_targets against the full shaders", lean, full, SHADOW_LEVELS);
        expect_same("(f) into five targets, again", lean_again, lean);
        const uint32_t shadow = darker_texels(lean_off, lean);
        printf("(f) into five targets: its shadow, %u texels (at least %u)\n", shadow, MIN_SHADOW_TEXELS);
        assert(shadow >= MIN_SHADOW_TEXELS);
        assert(lines == 0u);
        assert(spot == 0u && targets > 0u && unshadowed == 0u);
        free(full);
    }
    SDL_free(said);
    free(lean);
    free(lean_again);
    free(lean_off);
    close_window(&fresh);
}

/* ------------------------------------------------------------------------------------ the dig mask and the cut-off */

/* Whether a texel shows the magenta clear colour (after the post's tone map), which no surface here has. */
static bool magenta(const uint8_t *texel) {
    return texel[0] > 120u && texel[2] > 120u && texel[1] < 80u;
}

/* The texels showing the clear colour in a and b: how many in a, and how many in one alone. */
static void holes(const uint8_t *a, const uint8_t *b, uint32_t *count, uint32_t *apart) {
    *count = 0u;
    *apart = 0u;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        const bool in_a = magenta(&a[index * 4u]);
        const bool in_b = magenta(&b[index * 4u]);
        *count += in_a ? 1u : 0u;
        *apart += in_a != in_b ? 1u : 0u;
    }
}

static void check_cutouts(SmokeWindow *smoke) {
    const float eye[3] = {0.0f, 8.0f, 0.01f};
    const float centre[3] = {0.0f, 0.0f, 0.0f};
    const SmokeCamera camera = look_at(eye, centre, 0.9f, NULL);
    BTBHGPUSceneLighting lighting = base_lighting(to_sun_side, 2.0f, 0.3f);
    sun_shadow(&lighting, BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, 1.0f);
    /* The alpha cut-off: a slab whose albedo's alpha is a checker, cut at a half. */
    LeanScene scene;
    scene_begin(&scene, &camera, &lighting);
    scene.clear[0] = 255u;
    scene.clear[1] = 0u;
    scene.clear[2] = 255u;
    BTBHGPUSceneGeometryBatch cut = cube_batch(smoke);
    cut.albedo_texture = smoke->alpha_checker;
    cut.alpha_cutoff = 0.5f;
    /* (Its far side culled: through a hole the clear colour shows.) */
    cut.cull_mode = BTBH_GPU_SCENE_CULL_BACK;
    scene_add(&scene, cut, 0.0f, 0.0f, 0.0f, 5.0f, 0.1f, 5.0f, white);
    uint8_t *full = picture(smoke, &scene, false);
    uint8_t *lean = picture(smoke, &scene, true);
    uint32_t count = 0u;
    uint32_t apart = 0u;
    holes(lean, full, &count, &apart);
    printf("alpha cut-off: %u texels cut in the lean frame, %u where the full frame's differ\n", count, apart);
    assert(count >= 2000u && apart == 0u);
    expect_close("alpha cut-off", lean, full, SHADOW_LEVELS);
    dump("cutoff-lean", lean);
    free(full);
    free(lean);

    /* The dig mask: a slab dug by a terrain whose patch (not drawn here) takes a sphere out of the ground. */
    float heights[17 * 17];
    for (uint32_t index = 0u; index < 17u * 17u; ++index) {
        heights[index] = 0.05f;
    }
    BTBHGPUSdfTerrainDesc desc;
    memset(&desc, 0, sizeof(desc));
    desc.bounds_min[0] = -8.0f;
    desc.bounds_min[1] = -8.0f;
    desc.bounds_min[2] = -8.0f;
    desc.bounds_max[0] = 8.0f;
    desc.bounds_max[1] = 8.0f;
    desc.bounds_max[2] = 8.0f;
    desc.cell_size = 0.5f;
    desc.chunk_cells = 32u;
    desc.base_heights = heights;
    desc.base_width = 16u;
    desc.base_depth = 16u;
    desc.base_cell = 1.0f;
    desc.base_subsurface_material = 1u;
    desc.base_subsurface_depth = 0.3f;
    BTBHGPUSdfTerrainReport terrain_report;
    memset(&terrain_report, 0, sizeof(terrain_report));
    BTBHGPUSdfTerrain *terrain = btbh_gpu_sdf_terrain_create(&desc, &terrain_report);
    assert(terrain != NULL);
    assert(btbh_gpu_window_sdf_terrain_attach(smoke->window, terrain, &terrain_report) == BTBH_GPU_OK);
    BTBHGPUSdfEdit bowl;
    memset(&bowl, 0, sizeof(bowl));
    bowl.shape = BTBH_GPU_SDF_SHAPE_SPHERE;
    bowl.operation = BTBH_GPU_SDF_OPERATION_SUBTRACT;
    bowl.size[0] = 1.6f;
    bowl.material = 1u;
    assert(btbh_gpu_sdf_terrain_add_edit(terrain, &bowl) != 0u);
    do {
        assert(btbh_gpu_sdf_terrain_update(terrain, 0u, &terrain_report) == BTBH_GPU_OK);
    } while (terrain_report.bricks_evaluated != 0u || terrain_report.chunks_meshed != 0u);
    assert(terrain_report.mask_bytes > 0u);
    LeanScene dug;
    scene_begin(&dug, &camera, &lighting);
    dug.clear[0] = 255u;
    dug.clear[1] = 0u;
    dug.clear[2] = 255u;
    BTBHGPUSceneGeometryBatch ground = cube_batch(smoke);
    ground.dug_by = terrain;
    ground.cull_mode = BTBH_GPU_SCENE_CULL_BACK;
    scene_add(&dug, ground, 0.0f, 0.0f, 0.0f, 6.0f, 0.1f, 6.0f, slate);
    uint8_t *dug_full = picture(smoke, &dug, false);
    uint8_t *dug_lean = picture(smoke, &dug, true);
    holes(dug_lean, dug_full, &count, &apart);
    printf("dig mask: %u texels dug in the lean frame, %u where the full frame's differ\n", count, apart);
    assert(count >= 200u && apart == 0u);
    expect_close("dig mask", dug_lean, dug_full, SHADOW_LEVELS);
    dump("dig-lean", dug_lean);
    free(dug_full);
    free(dug_lean);
    btbh_gpu_sdf_terrain_destroy(terrain);
}

/* ------------------------------------------------------------------------------------ degraded means drawn */

/* The degrade scene: a lit slab with a cube on it under the sun (its shadow on), the feature on the cube (or the
   slab) where `feature` says. */
static void degrade_scene(const SmokeWindow *smoke, LeanScene *scene) {
    const SmokeCamera camera = slab_camera();
    BTBHGPUSceneLighting lighting = base_lighting(to_sun_side, 2.2f, 0.3f);
    sun_shadow(&lighting, BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, 1.0f);
    scene_begin(scene, &camera, &lighting);
    add_slab(scene, smoke, false);
    BTBHGPUSceneGeometryBatch body = cube_batch(smoke);
    body.roughness = 0.35f;
    scene_add(scene, body, -2.0f, 0.7f, -1.0f, 1.4f, 1.4f, 1.4f, gold);
}

/* The lean frame `with` the feature is the lean frame `without` it, to the byte; and the check can tell: the full
   shaders draw `with` apart from `full_without` (`without` when NULL), in some texels. */
static void expect_degraded(SmokeWindow *smoke, const char *what, const LeanScene *with, const LeanScene *without,
    const LeanScene *full_without) {
    uint8_t *full_a = picture(smoke, with, false);
    uint8_t *full_b = picture(smoke, full_without != NULL ? full_without : without, false);
    const Difference shown = difference(full_a, full_b);
    uint8_t *a = picture(smoke, with, true);
    uint8_t *b = picture(smoke, without, true);
    char name[96];
    (void)snprintf(name, sizeof(name), "degrade-%s", what);
    for (char *c = name; *c != '\0'; ++c) {
        *c = (*c == ' ' || *c == ',') ? '-' : *c;
    }
    dump(name, a);
    char full_name[112];
    (void)snprintf(full_name, sizeof(full_name), "%s-full", name);
    dump(full_name, full_a);
    printf("degraded: %s: the full shaders draw it in %u texels (largest %d levels)\n", what, shown.texels,
        shown.largest);
    (void)fflush(stdout);
    assert(shown.texels > 0u);
    expect_same(what, a, b);
    printf("degraded: %s draws as without it\n", what);
    (void)fflush(stdout);
    free(full_a);
    free(full_b);
    free(a);
    free(b);
}

/* btbh_gpu_window_scene_prewarm_render_to_target for the scene's renders into the picture target: the objects it made
   (its report's count, checked against btbh_gpu_creation_stats). */
static uint32_t prewarm_scene(SmokeWindow *smoke, const LeanScene *scene, bool lean) {
    BTBHGPUScenePost post = scene->post;
    if (lean) {
        post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    }
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUCreationStats before = creation_stats();
    const BTBHGPUResult result = btbh_gpu_window_scene_prewarm_render_to_target(
        smoke->window,
        smoke->picture,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, PICTURE_SIZE, PICTURE_SIZE, &scene->lighting, &post, scene->batches, scene->count,
        &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "prewarm: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    assert((uint64_t)report.prewarm_created_count >= pipelines_since(&before));
    return report.prewarm_created_count;
}

static void check_degrade(SmokeWindow *smoke) {
    LeanScene plain;
    degrade_scene(smoke, &plain);
    const uint32_t body = 1u;
    /* The surfaces the lean tier draws as SURFACE_NONE. */
    static const struct {
        uint8_t variant;
        const char *name;
    } surfaces[5] = {
        {BTBH_GPU_SCENE_SURFACE_WATER, "water"},
        {BTBH_GPU_SCENE_SURFACE_PIXEL_WATER, "pixel water"},
        {BTBH_GPU_SCENE_SURFACE_GLINTS, "glints"},
        {BTBH_GPU_SCENE_SURFACE_GLITTER, "glitter"},
        {BTBH_GPU_SCENE_SURFACE_GLITTER_STATIC, "static glitter"},
    };
    for (uint32_t index = 0u; index < 5u; ++index) {
        LeanScene with = plain;
        for (uint32_t batch = 0u; batch < 2u; ++batch) {
            with.batches[batch].surface_variant = surfaces[index].variant;
            with.batches[batch].surface_time = 1.25f;
            with.batches[batch].surface_parameters0[0] = 1.0f;
            with.batches[batch].surface_parameters0[1] = 1.0f;
            with.batches[batch].surface_parameters0[2] = 40.0f;
            with.batches[batch].surface_parameters0[3] = 1.0f;
            with.batches[batch].surface_parameters1[0] = 0.1f;
            with.batches[batch].surface_parameters1[1] = 0.3f;
            with.batches[batch].surface_parameters1[2] = 0.4f;
            with.batches[batch].surface_parameters1[3] = 0.5f;
            if (surfaces[index].variant == BTBH_GPU_SCENE_SURFACE_GLITTER) {
                /* (Glitter's disc: its centre (x, z) on the cube, its radius 3; the instance's level, custom x 2,
                   above parameters1.y.) */
                with.batches[batch].surface_parameters0[0] = -2.0f;
                with.batches[batch].surface_parameters0[1] = 0.0f;
                with.batches[batch].surface_parameters0[2] = -1.0f;
                with.batches[batch].surface_parameters0[3] = 3.0f;
            }
        }
        set_custom(&with, body, 2.0f, 0.0f, 0.0f, 0.0f);
        LeanScene without = with;
        for (uint32_t batch = 0u; batch < 2u; ++batch) {
            without.batches[batch].surface_variant = BTBH_GPU_SCENE_SURFACE_NONE;
        }
        expect_degraded(smoke, surfaces[index].name, &with, &without, NULL);
    }
    /* A world detail. */
    BTBHGPUSceneWorldDetail detail;
    memset(&detail, 0, sizeof(detail));
    detail.albedo_texture = smoke->detail_albedo;
    detail.level_tile[0] = 1.0f;
    detail.level_tile[1] = 1.0f;
    detail.wall_tile[0] = 1.0f;
    detail.wall_tile[1] = 1.0f;
    LeanScene with = plain;
    with.batches[0].world_detail = &detail;
    with.batches[body].world_detail = &detail;
    expect_degraded(smoke, "a world detail", &with, &plain, NULL);
    /* A world-detail table (production_model_detail_table.vert draws it: the table's vertex kind). */
    BTBHGPUSceneWorldDetailTableEntry entry;
    memset(&entry, 0, sizeof(entry));
    entry.level_tile[0] = 1.0f;
    entry.level_tile[1] = 1.0f;
    entry.wall_tile[0] = 1.0f;
    entry.wall_tile[1] = 1.0f;
    BTBHGPUSceneWorldDetailTable table;
    memset(&table, 0, sizeof(table));
    table.map_layers = smoke->table_layers;
    table.entries = &entry;
    table.entry_count = 1u;
    with = plain;
    with.batches[0].world_detail_table = &table;
    with.batches[body].world_detail_table = &table;
    expect_degraded(smoke, "a world-detail table", &with, &plain, NULL);
    /* The ground and paving patterns' bump (since 0.25.0 their albedo draws, from the baked array: the lean look's
       smoke), and the rain's ripples on the wet ground (its wetness draws). */
    for (uint32_t pattern = 0u; pattern < 2u; ++pattern) {
        LeanScene flat = plain;
        flat.batches[0].detail_parameters[0] = 0.2f;
        flat.batches[0].detail_parameters[2] = 2.0f;
        flat.batches[0].detail_parameters[3] = pattern == 0u ? (float)BTBH_GPU_SCENE_DETAIL_GROUND
            : (float)BTBH_GPU_SCENE_DETAIL_PAVING;
        with = flat;
        with.batches[0].detail_parameters[1] = 0.05f;
        expect_degraded(smoke, pattern == 0u ? "the ground pattern's bump" : "the paving pattern's bump", &with,
            &flat, NULL);
    }
    LeanScene ground = plain;
    ground.batches[0].detail_parameters[0] = 0.2f;
    ground.batches[0].detail_parameters[2] = 2.0f;
    ground.batches[0].detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_GROUND;
    ground.batches[0].surface_time = 1.25f;
    ground.lighting.surface_wetness = 1.0f;
    with = ground;
    with.lighting.rain = 1.0f;
    expect_degraded(smoke, "the rain on wet ground", &with, &ground, NULL);
    /* The glass's lit windows and the lamp lens's glow at night (window_glow), on the cube. */
    for (uint32_t pattern = 0u; pattern < 2u; ++pattern) {
        LeanScene dark = plain;
        dark.batches[body].detail_parameters[1] = pattern == 0u ? 0.6f : 0.0f;
        dark.batches[body].detail_parameters[2] = 3.0f;
        dark.batches[body].detail_parameters[3] = pattern == 0u ? (float)BTBH_GPU_SCENE_DETAIL_GLASS
            : (float)BTBH_GPU_SCENE_DETAIL_LAMP_LENS;
        with = dark;
        with.lighting.window_glow = 2.0f;
        expect_degraded(smoke, pattern == 0u ? "the lit windows" : "the lamp lens's glow", &with, &dark, NULL);
    }
    /* Clouds. */
    with = plain;
    with.lighting.cloud_strength = 0.8f;
    with.lighting.cloud_coverage = 0.5f;
    with.lighting.cloud_softness = 0.2f;
    with.lighting.cloud_frequency = 0.3f;
    with.lighting.cloud_height = 20.0f;
    expect_degraded(smoke, "clouds", &with, &plain, NULL);
    /* A cover layer. */
    BTBHGPUSceneCover cover;
    memset(&cover, 0, sizeof(cover));
    cover.layers[0].color[0] = 0.95f;
    cover.layers[0].color[1] = 0.97f;
    cover.layers[0].color[2] = 1.0f;
    cover.layers[0].amount = 0.6f;
    cover.layers[0].pattern = BTBH_GPU_SCENE_COVER_SNOW;
    BTBHGPUSceneReport cover_report;
    assert(btbh_gpu_window_scene_set_cover(smoke->window, &cover, &cover_report) == BTBH_GPU_OK);
    with = plain;
    with.batches[0].flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0;
    with.batches[body].flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0;
    expect_degraded(smoke, "a cover layer", &with, &plain, NULL);
    assert(btbh_gpu_window_scene_set_cover(smoke->window, NULL, &cover_report) == BTBH_GPU_OK);
    /* Lamps and point lights. */
    with = plain;
    with.lighting.lamp_count = 2u;
    with.lighting.lamp_core_radius = 0.5f;
    for (uint32_t lamp = 0u; lamp < 2u; ++lamp) {
        with.lighting.lamp_position_reach[lamp][0] = -2.0f + 1.5f * (float)lamp;
        with.lighting.lamp_position_reach[lamp][1] = 1.5f;
        with.lighting.lamp_position_reach[lamp][2] = 0.0f;
        with.lighting.lamp_position_reach[lamp][3] = 4.0f;
        with.lighting.lamp_color_energy[lamp][0] = 1.0f;
        with.lighting.lamp_color_energy[lamp][1] = 0.7f;
        with.lighting.lamp_color_energy[lamp][2] = 0.4f;
        with.lighting.lamp_color_energy[lamp][3] = 3.0f;
    }
    with.lighting.point_light_count = 1u;
    with.lighting.point_lights[0][0] = -2.5f;
    with.lighting.point_lights[0][1] = 1.0f;
    with.lighting.point_lights[0][2] = -1.5f;
    with.lighting.point_lights[0][3] = 3.0f;
    with.lighting.point_lights[0][4] = 1.0f;
    with.lighting.point_lights[0][5] = 0.4f;
    with.lighting.point_lights[0][6] = 0.2f;
    with.lighting.point_lights[0][7] = 2.0f;
    expect_degraded(smoke, "lamps and point lights", &with, &plain, NULL);
    /* The fill's shadow (the fill lights unshadowed). */
    LeanScene fill = plain;
    fill.lighting.secondary_directional_energy = 0.6f;
    fill.lighting.secondary_directional_x = 0.4f;
    fill.lighting.secondary_directional_y = -1.0f;
    fill.lighting.secondary_directional_z = -0.3f;
    fill.lighting.secondary_directional_red = 0.5f;
    fill.lighting.secondary_directional_green = 0.6f;
    fill.lighting.secondary_directional_blue = 1.0f;
    with = fill;
    memcpy(with.lighting.secondary_directional_shadow_view_projection,
        with.lighting.directional_shadow_view_projection, sizeof(with.lighting.directional_shadow_view_projection));
    with.lighting.secondary_directional_shadow_enabled = 1u;
    expect_degraded(smoke, "the fill's shadow", &with, &fill, NULL);
    /* The spot light (the lean files draw none): a warm spot behind the cube, shining past it towards the camera,
       unshadowed. */
    LeanScene spot_lit = plain;
    spot_lit.lighting.spot_position_x = -2.0f;
    spot_lit.lighting.spot_position_y = 2.2f;
    spot_lit.lighting.spot_position_z = -3.0f;
    spot_lit.lighting.spot_direction_x = 0.0f;
    spot_lit.lighting.spot_direction_y = -0.6f;
    spot_lit.lighting.spot_direction_z = 0.8f;
    spot_lit.lighting.spot_range = 6.0f;
    spot_lit.lighting.spot_energy = 4.0f;
    spot_lit.lighting.spot_red = 1.0f;
    spot_lit.lighting.spot_green = 0.7f;
    spot_lit.lighting.spot_blue = 0.4f;
    expect_degraded(smoke, "the spot light", &spot_lit, &plain, NULL);
    /* The omni shadow of that spot (a lean frame with the sun's on draws _lean, without the cube): the full shaders
       shadow the spot's light on the slab in front of the cube. */
    with = spot_lit;
    with.lighting.spot_shadow_enabled = 1u;
    with.lighting.spot_shadow_is_omni = 1u;
    with.lighting.spot_shadow_near = 0.1f;
    with.lighting.spot_shadow_softness = 1.0f;
    {
        /* (The cube's six faces round the spot, 90 degrees each.) */
        static const float faces[6][3] = {
            {1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f},
            {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f},
        };
        const float eye[3] = {with.lighting.spot_position_x, with.lighting.spot_position_y,
            with.lighting.spot_position_z};
        for (uint32_t face = 0u; face < 6u; ++face) {
            float target[3] = {eye[0] + faces[face][0], eye[1] + faces[face][1], eye[2] + faces[face][2]};
            if (face == 2u || face == 3u) {
                target[0] += 0.001f;
                target[2] += 0.001f;
            }
            const SmokeCamera view = look_at(eye, target, 1.5707964f, NULL);
            memcpy(with.lighting.omni_shadow_view_projection[face], view.view_projection,
                sizeof(view.view_projection));
        }
    }
    expect_degraded(smoke, "the omni shadow", &with, &spot_lit, NULL);
    /* Flat ice: the albedo lifted by parameters0.z, the roughness parameters1.z, the normal flat, occlusion 1,
       metalness 0, as a plain batch of that colour and factors. */
    const float ice_colour[4] = {0.5f, 0.5f, 0.5f, 1.0f};
    const float lifted_colour[4] = {0.75f, 0.75f, 0.75f, 1.0f};
    LeanScene ice = plain;
    ice.batches[body].surface_variant = BTBH_GPU_SCENE_SURFACE_ICE;
    ice.batches[body].surface_parameters0[2] = 0.5f;
    ice.batches[body].surface_parameters1[2] = 0.25f;
    ice.batches[body].roughness = 0.9f;
    ice.batches[body].metalness = 0.5f;
    memcpy(&ice.instances[body][16], ice_colour, sizeof(ice_colour));
    LeanScene as_ice = plain;
    as_ice.batches[body].roughness = 0.25f;
    as_ice.batches[body].metalness = 0.0f;
    as_ice.batches[body].occlusion = 1.0f;
    memcpy(&as_ice.instances[body][16], lifted_colour, sizeof(lifted_colour));
    LeanScene unlifted = ice;
    unlifted.batches[body].surface_variant = BTBH_GPU_SCENE_SURFACE_NONE;
    uint8_t *ice_picture = picture(smoke, &ice, true);
    uint8_t *unlifted_picture = picture(smoke, &unlifted, true);
    assert(memcmp(ice_picture, unlifted_picture, PICTURE_BYTES) != 0);
    free(ice_picture);
    free(unlifted_picture);
    /* (The full shaders draw the ice apart from the same batch without it: against the unlifted batch.) */
    expect_degraded(smoke, "flat ice (as its lift and roughness)", &ice, &as_ice, &unlifted);
    /* A REFRACT batch draws nothing. */
    with = plain;
    BTBHGPUSceneGeometryBatch shimmer = cube_batch(smoke);
    shimmer.surface_variant = BTBH_GPU_SCENE_SURFACE_REFRACT;
    shimmer.transparency_enabled = 1u;
    shimmer.surface_parameters0[0] = 12.0f;
    shimmer.surface_parameters0[2] = 1.0f;
    shimmer.surface_parameters0[3] = 1.0f;
    shimmer.spot_shadow_visible = 0u;
    shimmer.flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
    scene_add(&with, shimmer, -2.5f, 1.0f, -1.0f, 3.0f, 3.0f, 3.0f, white);
    uint8_t *refract_full = picture(smoke, &with, false);
    uint8_t *plain_full = picture(smoke, &plain, false);
    assert(memcmp(refract_full, plain_full, PICTURE_BYTES) != 0);
    free(refract_full);
    free(plain_full);
    expect_degraded(smoke, "a REFRACT batch", &with, &plain, NULL);
    /* No refraction copy: on a fresh window a lean prewarm with the REFRACT batch makes nothing more than one without
       it; a full one makes its copy and pipelines. */
    SmokeWindow fresh = open_window(smoke->window->device, "BTBH lean smoke: REFRACT");
    LeanScene fresh_plain;
    degrade_scene(&fresh, &fresh_plain);
    LeanScene fresh_with = fresh_plain;
    shimmer.custom_mesh = fresh.cube;
    scene_add(&fresh_with, shimmer, -2.5f, 1.0f, -1.0f, 3.0f, 3.0f, 3.0f, white);
    const uint32_t lean_plain = prewarm_scene(&fresh, &fresh_plain, true);
    const uint32_t lean_refract = prewarm_scene(&fresh, &fresh_with, true);
    const uint32_t full_plain = prewarm_scene(&fresh, &fresh_plain, false);
    const uint32_t full_refract = prewarm_scene(&fresh, &fresh_with, false);
    printf("degraded: REFRACT: a lean prewarm made %u, then %u more with the batch; a full one %u, then %u more\n",
        lean_plain, lean_refract, full_plain, full_refract);
    assert(lean_plain > 0u && lean_refract == 0u && full_refract > 0u);
    close_window(&fresh);
}

/* ------------------------------------------------------------------------------------ a window's present */

/* `scene` presented to the window at its full size (no upscale), the scene copied into the window's frame texture
   (btbh_gpu_window_copy_pending_scene_texture) and read back. */
static uint8_t *present_picture(SmokeWindow *smoke, const LeanScene *scene, bool lean) {
    BTBHGPUScenePost post = scene->post;
    if (lean) {
        post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    }
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = smoke_present_instances(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, WINDOW_WIDTH, WINDOW_HEIGHT,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &post, &scene->instances[0][0], scene->count, scene->count, scene->batches, scene->count,
        scene->clear[0], scene->clear[1], scene->clear[2], scene->clear[3], &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "present: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    BTBHGPUTextureReport copied;
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    return read_texture(smoke->window, smoke->frame);
}

/* The same scene rendered into `target` (the window's size) and read back. Every batch in the scene's views (its
   visibility arrays aren't passed, as a present has none). */
static uint8_t *target_picture(SmokeWindow *smoke, BTBHGPUTexture *target, const LeanScene *scene, bool lean) {
    BTBHGPUScenePost post = scene->post;
    if (lean) {
        post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    }
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_render_to_target(
        smoke->window, target,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, WINDOW_WIDTH, WINDOW_HEIGHT,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &post, &scene->instances[0][0], scene->count, scene->count, scene->batches, NULL, NULL,
        scene->count, scene->clear[0], scene->clear[1], scene->clear[2], scene->clear[3], &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "render into a target: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    return read_texture(smoke->window, target);
}

/* A lean present of the window (its own runtime: the window's pipelines, maps and targets) against the same scene
   rendered into a target of its size (the aside runtime's), with the sun's shadow (_lean) and with the kaiju's own map
   (_lean_spot): the same bytes. */
static void check_present_against_target(SmokeWindow *smoke) {
    BTBHGPUTextureReport texture_report;
    BTBHGPUTexture *target = btbh_gpu_window_render_target_create(
        smoke->window, WINDOW_WIDTH, WINDOW_HEIGHT, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(target != NULL);
    LeanScene scenes[2];
    degrade_scene(smoke, &scenes[0]);
    uint32_t caster = 0u;
    spot_scene(smoke, true, false, &scenes[1], &caster);
    /* (Every batch casts into the maps in both: a present takes no visibility arrays.) */
    memset(scenes[1].shadow_visibility, 1, sizeof(scenes[1].shadow_visibility));
    /* (The image-based ambient with L2, which the full shaders draw apart: the L1 term against L2 and the
       reflections.) */
    static const float sh[9][3] = {
        {0.9f, 0.8f, 0.7f}, {0.3f, 0.2f, 0.1f}, {-0.2f, 0.1f, 0.25f}, {0.15f, -0.1f, 0.05f},
        {0.2f, -0.3f, 0.4f}, {-0.1f, 0.2f, 0.1f}, {0.3f, 0.1f, -0.2f}, {0.05f, 0.15f, 0.2f}, {-0.25f, 0.1f, 0.3f},
    };
    for (uint32_t index = 0u; index < 2u; ++index) {
        scenes[index].lighting.ibl_enabled = 1u;
        memcpy(scenes[index].lighting.irradiance_sh, sh, sizeof(sh));
    }
    static const char *const names[2] = {"the sun's shadow (_lean)", "the kaiju's own map (_lean_spot)"};
    const uint32_t texels = WINDOW_WIDTH * WINDOW_HEIGHT;
    for (uint32_t index = 0u; index < 2u; ++index) {
        uint8_t *presented = present_picture(smoke, &scenes[index], true);
        uint8_t *rendered = target_picture(smoke, target, &scenes[index], true);
        uint8_t *full = present_picture(smoke, &scenes[index], false);
        uint32_t differ = 0u;
        uint32_t lit_apart = 0u;
        int largest = 0;
        for (uint32_t texel = 0u; texel < texels; ++texel) {
            bool apart = false;
            bool lit = false;
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                const int d = abs((int)presented[texel * 4u + channel] - (int)rendered[texel * 4u + channel]);
                largest = d > largest ? d : largest;
                apart = apart || d != 0;
                lit = lit || presented[texel * 4u + channel] != full[texel * 4u + channel];
            }
            differ += apart ? 1u : 0u;
            lit_apart += lit ? 1u : 0u;
        }
        printf("a lean present, %s: against the render into a target %u of %u texels differ (largest %d); against "
            "the full present %u\n", names[index], differ, texels, largest, lit_apart);
        (void)fflush(stdout);
        /* (The full present differs: the window drew the lean files.) */
        assert(lit_apart > 0u);
        assert(differ == 0u && memcmp(presented, rendered, (size_t)texels * 4u) == 0);
        free(presented);
        free(rendered);
        free(full);
    }
    btbh_gpu_texture_destroy(target);
}

/* ------------------------------------------------------------------------------------ pipelines */

/* The window frame of the pipelines' scene: every vertex kind (static, skinned, lifted, with a table, lifted with a
   table), a prepassed batch, a see-through one, the fast unlit disc; the sun's shadow on. */
typedef struct FrameScene {
    LeanScene scene;
    BTBHGPUSceneWorldDetailTableEntry entry;
    BTBHGPUSceneWorldDetailTable table;
    BTBHGPUSceneHeightLift lift;
} FrameScene;

static void frame_scene(const SmokeWindow *smoke, bool sun, FrameScene *frame) {
    memset(frame, 0, sizeof(*frame));
    BTBHGPUSceneLighting lighting = base_lighting(to_sun_side, 2.0f, 0.3f);
    if (sun) {
        sun_shadow(&lighting, BTBH_GPU_SCENE_SHADOW_FILTER_TENT, 1.0f);
    } else {
        const float middle[3] = {0.0f, 1.0f, 0.0f};
        kaiju_spot(&lighting, middle, 0.8f);
    }
    const SmokeCamera camera = slab_camera();
    scene_begin(&frame->scene, &camera, &lighting);
    frame->scene.post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR1;
    LeanScene *scene = &frame->scene;
    add_slab(scene, smoke, false);
    add_disc(scene, smoke, -1.5f, 1.0f);
    scene_add(scene, cube_batch(smoke), 0.0f, 2.1f, 0.0f, 1.4f, 1.4f, 1.4f, gold);
    scene_add(scene, skinned_batch(smoke), -2.0f, 0.0f, 1.0f, 1.0f, 1.5f, 1.0f, white);
    frame->entry.level_tile[0] = 1.0f;
    frame->entry.level_tile[1] = 1.0f;
    frame->entry.wall_tile[0] = 1.0f;
    frame->entry.wall_tile[1] = 1.0f;
    frame->table.map_layers = smoke->table_layers;
    frame->table.entries = &frame->entry;
    frame->table.entry_count = 1u;
    frame->lift.heightfield = smoke->heightfield;
    frame->lift.world_to_uv[0] = 0.1f;
    frame->lift.world_to_uv[1] = 0.1f;
    frame->lift.world_to_uv[2] = 0.5f;
    frame->lift.world_to_uv[3] = 0.5f;
    frame->lift.height_scale = 1.0f;
    BTBHGPUSceneGeometryBatch tabled = cube_batch(smoke);
    tabled.world_detail_table = &frame->table;
    scene_add(scene, tabled, -3.5f, 0.5f, -2.0f, 1.0f, 1.0f, 1.0f, white);
    BTBHGPUSceneGeometryBatch lifted = cube_batch(smoke);
    lifted.height_lift = &frame->lift;
    lifted.flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
    lifted.spot_shadow_visible = 0u;
    scene_add(scene, lifted, -1.0f, 0.0f, -2.5f, 0.8f, 0.8f, 0.8f, white);
    BTBHGPUSceneGeometryBatch lifted_table = lifted;
    lifted_table.world_detail_table = &frame->table;
    scene_add(scene, lifted_table, -4.0f, 0.0f, 0.5f, 0.8f, 0.8f, 0.8f, white);
    BTBHGPUSceneGeometryBatch prepassed = cube_batch(smoke);
    prepassed.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
    scene_add(scene, prepassed, -3.0f, 0.4f, 2.0f, 0.8f, 0.8f, 0.8f, slate);
    BTBHGPUSceneGeometryBatch glass = cube_batch(smoke);
    glass.transparency_enabled = 1u;
    glass.albedo_alpha = 140u;
    glass.spot_shadow_visible = 0u;
    scene_add(scene, glass, -1.5f, 1.0f, 2.5f, 1.0f, 1.0f, 1.0f, gold);
}

static BTBHGPUScenePost frame_post(const FrameScene *frame, bool lean) {
    BTBHGPUScenePost post = frame->scene.post;
    if (lean) {
        post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    }
    return post;
}

/* A window frame, finished by a copy into the window's frame texture. */
static BTBHGPUResult present_frame(SmokeWindow *smoke, const FrameScene *frame, bool lean, BTBHGPUSceneReport *report) {
    const LeanScene *scene = &frame->scene;
    const BTBHGPUScenePost post = frame_post(frame, lean);
    memset(report, 0, sizeof(*report));
    const BTBHGPUResult result = smoke_present_instances(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT,
        WINDOW_WIDTH / 2u,
        WINDOW_HEIGHT / 2u,
        scene->camera.view_projection,
        scene->camera.right,
        scene->camera.up,
        scene->camera.position,
        &scene->lighting,
        &post,
        &scene->instances[0][0],
        scene->count,
        scene->count,
        scene->batches,
        scene->count,
        20u, 24u, 30u, 255u,
        report
    );
    if (result == BTBH_GPU_OK) {
        BTBHGPUTextureReport copied;
        assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    }
    return result;
}

/* Two views, the left and right halves of the window's render. */
static void two_views(const FrameScene *frame, BTBHGPUSceneView views[2]) {
    memset(views, 0, 2u * sizeof(BTBHGPUSceneView));
    for (uint32_t index = 0u; index < 2u; ++index) {
        memcpy(views[index].view_projection, frame->scene.camera.view_projection, sizeof(views[index].view_projection));
        memcpy(views[index].right, frame->scene.camera.right, sizeof(views[index].right));
        memcpy(views[index].up, frame->scene.camera.up, sizeof(views[index].up));
        memcpy(views[index].position, frame->scene.camera.position, sizeof(views[index].position));
    }
    views[0].clip[0] = -1.0f;
    views[0].clip[2] = (float)(WINDOW_WIDTH / 4u);
    views[1].clip[0] = 1.0f;
    views[1].clip[2] = -(float)(WINDOW_WIDTH / 4u);
}

static BTBHGPUResult present_views(SmokeWindow *smoke, const FrameScene *frame, bool lean) {
    const LeanScene *scene = &frame->scene;
    const BTBHGPUScenePost post = frame_post(frame, lean);
    BTBHGPUSceneView views[2];
    two_views(frame, views);
    BTBHGPUSceneViewReport view_reports[2];
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = btbh_gpu_window_scene_present_views(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT,
        WINDOW_WIDTH / 2u,
        WINDOW_HEIGHT / 2u,
        views,
        2u,
        &scene->lighting,
        &post,
        &scene->instances[0][0],
        scene->count,
        scene->count,
        scene->batches,
        NULL,
        NULL,
        scene->count,
        20u, 24u, 30u, 255u,
        view_reports,
        &report
    );
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "views: %s\n", report.message);
    } else {
        BTBHGPUTextureReport copied;
        assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    }
    return result;
}

/* The prewarms for the frames above: the window's, its views', and its renders into the picture target (the frame's
   batches, its render size and lighting). Each returns the objects it made (its report's count). */
typedef enum PrewarmKind { PREWARM_WINDOW = 0, PREWARM_VIEWS = 1, PREWARM_TARGET = 2 } PrewarmKind;

static uint32_t prewarm(SmokeWindow *smoke, const FrameScene *frame, bool lean, PrewarmKind kind, BTBHGPUResult *result,
    BTBHGPUSceneReport *report_out) {
    const LeanScene *scene = &frame->scene;
    BTBHGPUScenePost post = frame_post(frame, lean);
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUCreationStats before = creation_stats();
    if (kind == PREWARM_WINDOW) {
        *result = btbh_gpu_window_scene_prewarm(
            smoke->window,
            shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
            shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
            shader_paths[8], shader_paths[9], shader_paths[10],
            SMOKE_SHADER_FORMAT, WINDOW_WIDTH / 2u, WINDOW_HEIGHT / 2u, &scene->lighting, &post, scene->batches,
            scene->count, &report);
    } else if (kind == PREWARM_VIEWS) {
        BTBHGPUSceneView views[2];
        two_views(frame, views);
        *result = btbh_gpu_window_scene_prewarm_views(
            smoke->window,
            shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
            shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
            shader_paths[8], shader_paths[9], shader_paths[10],
            SMOKE_SHADER_FORMAT, WINDOW_WIDTH / 2u, WINDOW_HEIGHT / 2u, views, 2u, &scene->lighting, &post,
            scene->batches, scene->count, &report);
    } else {
        post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
        *result = btbh_gpu_window_scene_prewarm_render_to_target(
            smoke->window,
            smoke->picture,
            shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
            shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
            shader_paths[8], shader_paths[9], shader_paths[10],
            SMOKE_SHADER_FORMAT, PICTURE_SIZE, PICTURE_SIZE, &scene->lighting, &post, scene->batches, scene->count,
            &report);
    }
    if (report_out != NULL) {
        *report_out = report;
    }
    if (*result != BTBH_GPU_OK) {
        return 0u;
    }
    assert((uint64_t)report.prewarm_created_count >= pipelines_since(&before));
    return report.prewarm_created_count;
}

/* A render of the frame's scene into the picture target (LINEAR, at the picture's size). */
static BTBHGPUResult render_frame_picture(SmokeWindow *smoke, const FrameScene *frame, bool lean,
    BTBHGPUSceneReport *report) {
    LeanScene scene = frame->scene;
    scene.post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    return render_scene(smoke, &scene, lean, report);
}

/* A copy of the shader folder without some files, beside it (removed by remove_folder). */
typedef struct FolderCopy {
    const char *from;
    const char *to;
    const char *const *skipped;
    uint32_t skipped_count;
    uint32_t copied;
} FolderCopy;

static bool skipped_file(const FolderCopy *copy, const char *file) {
    for (uint32_t index = 0u; index < copy->skipped_count; ++index) {
        const size_t length = strlen(copy->skipped[index]);
        if (strncmp(file, copy->skipped[index], length) == 0 && file[length] == '.' &&
            (strcmp(file + length, ".spv") == 0 || strcmp(file + length, ".msl") == 0 ||
             strcmp(file + length, ".json") == 0 || strcmp(file + length, ".metallib") == 0)) {
            return true;
        }
    }
    return false;
}

static SDL_EnumerationResult SDLCALL copy_entry(void *user, const char *directory, const char *file) {
    FolderCopy *copy = (FolderCopy *)user;
    char from[1024];
    char to[1024];
    const size_t length = strlen(directory);
    const bool separated = length > 0u && (directory[length - 1u] == '/' || directory[length - 1u] == '\\');
    (void)snprintf(from, sizeof(from), separated ? "%s%s" : "%s/%s", directory, file);
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(from, &info) || info.type != SDL_PATHTYPE_FILE || skipped_file(copy, file)) {
        return SDL_ENUM_CONTINUE;
    }
    (void)snprintf(to, sizeof(to), "%s/%s", copy->to, file);
    assert(SDL_CopyFile(from, to));
    copy->copied += 1u;
    return SDL_ENUM_CONTINUE;
}

static SDL_EnumerationResult SDLCALL remove_entry(void *user, const char *directory, const char *file) {
    (void)user;
    char path[1024];
    const size_t length = strlen(directory);
    const bool separated = length > 0u && (directory[length - 1u] == '/' || directory[length - 1u] == '\\');
    (void)snprintf(path, sizeof(path), separated ? "%s%s" : "%s/%s", directory, file);
    (void)SDL_RemovePath(path);
    return SDL_ENUM_CONTINUE;
}

static uint32_t copy_folder(const char *to, const char *const *skipped, uint32_t skipped_count) {
    (void)SDL_EnumerateDirectory(to, remove_entry, NULL);
    (void)SDL_RemovePath(to);
    assert(SDL_CreateDirectory(to));
    FolderCopy copy = {BTBH_GPU_SMOKE_SHADER_DIR, to, skipped, skipped_count, 0u};
    assert(SDL_EnumerateDirectory(BTBH_GPU_SMOKE_SHADER_DIR, copy_entry, &copy));
    return copy.copied;
}

static void remove_folder(const char *path) {
    (void)SDL_EnumerateDirectory(path, remove_entry, NULL);
    (void)SDL_RemovePath(path);
}

static void check_pipelines(BTBHGPUDevice *device) {
    FrameScene sun_frame;
    FrameScene spot_frame;
    BTBHGPUResult result = BTBH_GPU_OK;
    BTBHGPUSceneReport report;

    /* (A first window takes what a process makes once, so that the windows below start alike.) */
    SmokeWindow first = open_window(device, "BTBH lean smoke: first");
    frame_scene(&first, true, &sun_frame);
    (void)prewarm(&first, &sun_frame, false, PREWARM_WINDOW, &result, NULL);
    assert(result == BTBH_GPU_OK);
    (void)prewarm(&first, &sun_frame, false, PREWARM_TARGET, &result, NULL);
    assert(result == BTBH_GPU_OK);
    close_window(&first);

    /* A window that never sets the bit holds no lean set. */
    SmokeWindow full = open_window(device, "BTBH lean smoke: full only");
    frame_scene(&full, true, &sun_frame);
    (void)prewarm(&full, &sun_frame, false, PREWARM_WINDOW, &result, NULL);
    assert(result == BTBH_GPU_OK);
    assert(present_frame(&full, &sun_frame, false, &report) == BTBH_GPU_OK);
    assert(render_frame_picture(&full, &sun_frame, false, &report) == BTBH_GPU_OK);
    assert(present_views(&full, &sun_frame, false) == BTBH_GPU_OK);
    assert(btbh_gpu_scene_lean_pipeline_runtimes(full.window) == 0u);
    close_window(&full);

    /* Lean prewarms, then lean frames of every kind: nothing made. The sun's shadow (_lean) and the spot's (f). */
    SmokeWindow warm = open_window(device, "BTBH lean smoke: lean prewarm");
    frame_scene(&warm, true, &sun_frame);
    frame_scene(&warm, false, &spot_frame);
    assert(btbh_gpu_scene_lean_pipeline_runtimes(warm.window) == 0u);
    uint32_t made[6];
    made[0] = prewarm(&warm, &sun_frame, true, PREWARM_WINDOW, &result, NULL);
    assert(result == BTBH_GPU_OK && made[0] > 0u);
    made[1] = prewarm(&warm, &sun_frame, true, PREWARM_VIEWS, &result, NULL);
    assert(result == BTBH_GPU_OK);
    made[2] = prewarm(&warm, &sun_frame, true, PREWARM_TARGET, &result, NULL);
    assert(result == BTBH_GPU_OK && made[2] > 0u);
    made[3] = prewarm(&warm, &spot_frame, true, PREWARM_WINDOW, &result, NULL);
    assert(result == BTBH_GPU_OK && made[3] > 0u);
    made[4] = prewarm(&warm, &spot_frame, true, PREWARM_TARGET, &result, NULL);
    assert(result == BTBH_GPU_OK);
    made[5] = prewarm(&warm, &sun_frame, true, PREWARM_WINDOW, &result, NULL);
    assert(result == BTBH_GPU_OK && made[5] == 0u);
    assert(btbh_gpu_scene_lean_pipeline_runtimes(warm.window) == 3u);
    BTBHGPUCreationStats before = creation_stats();
    for (uint32_t frame = 0u; frame < 2u; ++frame) {
        assert(present_frame(&warm, &sun_frame, true, &report) == BTBH_GPU_OK);
        assert(present_frame(&warm, &spot_frame, true, &report) == BTBH_GPU_OK);
        assert(render_frame_picture(&warm, &sun_frame, true, &report) == BTBH_GPU_OK);
        assert(render_frame_picture(&warm, &spot_frame, true, &report) == BTBH_GPU_OK);
        assert(present_views(&warm, &sun_frame, true) == BTBH_GPU_OK);
    }
    const uint64_t lean_frames_made = made_since(&before);
    printf(
        "pipelines: lean prewarms made %u (window), %u (views), %u (renders), %u and %u (the spot's window and "
        "renders), %u (again); then lean presents, views and renders made %llu\n",
        made[0], made[1], made[2], made[3], made[4], made[5], (unsigned long long)lean_frames_made
    );
    assert(lean_frames_made == 0u);
    /* A full frame after the lean prewarm makes its pipelines then, and the lazy creation log names them. */
    btbh_gpu_window_set_lazy_creation_log_enabled(warm.window, 1u);
    before = creation_stats();
    assert(present_frame(&warm, &sun_frame, false, &report) == BTBH_GPU_OK);
    const uint64_t full_made = made_since(&before);
    static LazyPipelines lazy;
    lazy_take(warm.window, &lazy);
    bool covered = false;
    const uint32_t named = lazy_named(&lazy, "production_model_2d_shadows.frag", &covered);
    printf("pipelines: a full frame after the lean prewarm made %llu shaders and pipelines; the lazy creation log "
        "names %u pipelines, %u of them production_model_2d_shadows.frag's (a prewarm covers them: %s), %u lean\n",
        (unsigned long long)full_made, lazy.count, named, covered ? "yes" : "no",
        lazy_named(&lazy, "production_model_lean", NULL));
    assert(full_made > 0u && named > 0u && covered);
    assert(lazy_named(&lazy, "production_model_lean", NULL) == 0u);
    close_window(&warm);

    /* A lean frame made without a prewarm: the lazy creation log names the lean file. */
    SmokeWindow cold = open_window(device, "BTBH lean smoke: lean, cold");
    frame_scene(&cold, true, &sun_frame);
    btbh_gpu_window_set_lazy_creation_log_enabled(cold.window, 1u);
    assert(present_frame(&cold, &sun_frame, true, &report) == BTBH_GPU_OK);
    lazy_take(cold.window, &lazy);
    const uint32_t lean_named = lazy_named(&lazy, "production_model_lean.frag", &covered);
    printf("pipelines: a lean frame without a prewarm: the lazy creation log names %u of %u pipelines "
        "production_model_lean.frag's (a prewarm covers them: %s), %u full lit ones\n", lean_named, lazy.count,
        covered ? "yes" : "no", lazy_named(&lazy, "production_model_2d_shadows", NULL));
    assert(lean_named > 0u && covered);
    assert(lazy_named(&lazy, "production_model_2d_shadows", NULL) == 0u);
    close_window(&cold);

    /* Folders without the full lit scene shaders, and without the lean files. */
    char folder[1024];
    (void)snprintf(folder, sizeof(folder), "%s/../btbh_lean_smoke_shaders", BTBH_GPU_SMOKE_SHADER_DIR);
    const uint32_t copied = copy_folder(folder, full_lit_names, 12u);
    set_shader_dir(folder);
    SmokeWindow bare = open_window(device, "BTBH lean smoke: no full lit shader");
    frame_scene(&bare, true, &sun_frame);
    frame_scene(&bare, false, &spot_frame);
    (void)prewarm(&bare, &sun_frame, true, PREWARM_WINDOW, &result, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "lean prewarm without the full shaders: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    assert(present_frame(&bare, &sun_frame, true, &report) == BTBH_GPU_OK);
    assert(present_frame(&bare, &spot_frame, true, &report) == BTBH_GPU_OK);
    assert(render_frame_picture(&bare, &spot_frame, true, &report) == BTBH_GPU_OK);
    assert(present_views(&bare, &sun_frame, true) == BTBH_GPU_OK);
    const BTBHGPUResult full_there = present_frame(&bare, &sun_frame, false, &report);
    printf("pipelines: in a folder of %u files without the full lit scene shaders, lean frames draw; a full one: %s\n",
        copied, report.message);
    assert(full_there != BTBH_GPU_OK);
    close_window(&bare);
    (void)copy_folder(folder, lean_names, 3u);
    /* The refusal names the missing file first, then its path: whole, or as much as the report's 255 characters
       hold (a long build folder cuts it, macOS's TMPDIR among them). */
    static const char lean_missing[] =
        ": production_model_lean.frag" SMOKE_SHADER_EXTENSION ", the lean scene shader, is missing";
    static const char lean_spot_missing[] =
        ": production_model_lean_spot.frag" SMOKE_SHADER_EXTENSION ", the lean scene shader, is missing";
    char lean_path[1100];
    char lean_spot_path[1100];
    (void)snprintf(lean_path, sizeof(lean_path), "%s/production_model_lean.frag%s", folder, SMOKE_SHADER_EXTENSION);
    (void)snprintf(lean_spot_path, sizeof(lean_spot_path), "%s/production_model_lean_spot.frag%s", folder,
        SMOKE_SHADER_EXTENSION);
    SmokeWindow without_lean = open_window(device, "BTBH lean smoke: no lean file");
    frame_scene(&without_lean, true, &sun_frame);
    frame_scene(&without_lean, false, &spot_frame);
    assert(present_frame(&without_lean, &sun_frame, false, &report) == BTBH_GPU_OK);
    assert(present_frame(&without_lean, &sun_frame, true, &report) == BTBH_GPU_INVALID_ARGUMENT);
    printf("pipelines: without the lean files, a lean frame: %s\n", report.message);
    assert(strstr(report.message, lean_missing) != NULL);
    assert(smoke_message_names(report.message, sizeof(report.message), lean_path));
    assert(present_frame(&without_lean, &spot_frame, true, &report) == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(report.message, lean_spot_missing) != NULL);
    assert(smoke_message_names(report.message, sizeof(report.message), lean_spot_path));
    (void)prewarm(&without_lean, &sun_frame, true, PREWARM_WINDOW, &result, &report);
    assert(result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, lean_missing) != NULL);
    assert(smoke_message_names(report.message, sizeof(report.message), lean_path));
    assert(present_frame(&without_lean, &sun_frame, false, &report) == BTBH_GPU_OK);
    assert(btbh_gpu_scene_lean_pipeline_runtimes(without_lean.window) == 0u);
    close_window(&without_lean);
    set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    remove_folder(folder);
    SmokeWindow back = open_window(device, "BTBH lean smoke: the lean files back");
    frame_scene(&back, false, &spot_frame);
    assert(present_frame(&back, &spot_frame, true, &report) == BTBH_GPU_OK);
    close_window(&back);
}

/* The refusal: the bit with the radiance cascades on fails the present, the present of views, the render into a target
   and the three prewarms;
   a lean present draws after them; BTBH_GPU_SCENE_LEAN=0 draws that post with the full shaders. */
static void check_refusals(SmokeWindow *smoke) {
    FrameScene frame;
    frame_scene(smoke, true, &frame);
    frame.scene.post.radiance_cascades.tier = BTBH_GPU_SCENE_RC_LOW;
    frame.scene.post.radiance_cascades.auto_frame_budget_milliseconds = 16.0f;
    frame.scene.post.radiance_cascades.indirect_intensity = 1.0f;
    frame.scene.post.radiance_cascades.hero_omni_emitter_index = -1;
    frame.scene.post.radiance_cascades.invalidate = 1u;
    BTBHGPUSceneReport report;
    BTBHGPUResult result = BTBH_GPU_OK;
    assert(present_frame(smoke, &frame, true, &report) == BTBH_GPU_INVALID_ARGUMENT);
    printf("refused: %s\n", report.message);
    assert(strstr(report.message, "radiance cascades") != NULL);
    assert(render_frame_picture(smoke, &frame, true, &report) == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(report.message, "radiance cascades") != NULL);
    assert(present_views(smoke, &frame, true) == BTBH_GPU_INVALID_ARGUMENT);
    (void)prewarm(smoke, &frame, true, PREWARM_WINDOW, &result, &report);
    assert(result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, "radiance cascades") != NULL);
    (void)prewarm(smoke, &frame, true, PREWARM_TARGET, &result, &report);
    assert(result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, "radiance cascades") != NULL);
    (void)prewarm(smoke, &frame, true, PREWARM_VIEWS, &result, &report);
    assert(result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, "radiance cascades") != NULL);
    FrameScene good;
    frame_scene(smoke, true, &good);
    assert(present_frame(smoke, &good, true, &report) == BTBH_GPU_OK);
    SDL_Environment *environment = SDL_GetEnvironment();
    assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_LEAN", "0", true));
    result = present_frame(smoke, &frame, true, &report);
    assert(SDL_UnsetEnvironmentVariable(environment, "BTBH_GPU_SCENE_LEAN"));
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "BTBH_GPU_SCENE_LEAN=0 with the cascades: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    assert(present_frame(smoke, &good, true, &report) == BTBH_GPU_OK);
    printf("refused: the bit with the radiance cascades (present, views, render, three prewarms); a lean present draws "
        "after; "
        "BTBH_GPU_SCENE_LEAN=0 draws that post\n");
    (void)fflush(stdout);
}

/* The debug switch: "1" a frame as with the bit, "0" as without, another value as asked, a trailing CR and LF ignored;
   its line as each state changes, at most 8. */
static void check_switch(SmokeWindow *smoke) {
    /* A scene the lean tier draws otherwise: the image-based ambient with L2, a ground pattern, clouds. */
    LeanScene scene;
    degrade_scene(smoke, &scene);
    scene.lighting.ibl_enabled = 1u;
    static const float sh[9][3] = {
        {0.9f, 0.8f, 0.7f}, {0.3f, 0.2f, 0.1f}, {-0.2f, 0.1f, 0.25f}, {0.15f, -0.1f, 0.05f},
        {0.2f, -0.3f, 0.4f}, {-0.1f, 0.2f, 0.1f}, {0.3f, 0.1f, -0.2f}, {0.05f, 0.15f, 0.2f}, {-0.25f, 0.1f, 0.3f},
    };
    memcpy(scene.lighting.irradiance_sh, sh, sizeof(sh));
    scene.lighting.cloud_strength = 0.8f;
    scene.lighting.cloud_coverage = 0.5f;
    scene.lighting.cloud_softness = 0.2f;
    scene.lighting.cloud_frequency = 0.3f;
    scene.lighting.cloud_height = 20.0f;
    scene.batches[0].detail_parameters[0] = 0.2f;
    scene.batches[0].detail_parameters[1] = 0.05f;
    scene.batches[0].detail_parameters[2] = 2.0f;
    scene.batches[0].detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_GROUND;
    uint8_t *full = picture(smoke, &scene, false);
    uint8_t *lean = picture(smoke, &scene, true);
    assert(memcmp(full, lean, PICTURE_BYTES) != 0);
    SDL_Environment *environment = SDL_GetEnvironment();
    Capture capture = capture_begin();
    assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_LEAN", "1", true));
    uint8_t *full_on = picture(smoke, &scene, false);
    assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_LEAN", "0", true));
    uint8_t *lean_off = picture(smoke, &scene, true);
    assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_LEAN", "yes", true));
    uint8_t *full_other = picture(smoke, &scene, false);
    uint8_t *lean_other = picture(smoke, &scene, true);
    /* (A value from an environment file written with CRLF: the trailing CR and LF don't count.) */
    assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_LEAN", "1\r\n", true));
    uint8_t *full_crlf = picture(smoke, &scene, false);
    /* (More changes than the line's cap.) */
    for (uint32_t index = 0u; index < 6u; ++index) {
        assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_LEAN", index % 2u == 0u ? "0" : "1", true));
        free(picture(smoke, &scene, true));
    }
    assert(SDL_UnsetEnvironmentVariable(environment, "BTBH_GPU_SCENE_LEAN"));
    free(picture(smoke, &scene, true));
    char *said = capture_end(&capture);
    expect_same("BTBH_GPU_SCENE_LEAN=1: the full frame drawn lean", full_on, lean);
    expect_same("BTBH_GPU_SCENE_LEAN=0: the lean frame drawn full", lean_off, full);
    expect_same("BTBH_GPU_SCENE_LEAN=yes: the full frame", full_other, full);
    expect_same("BTBH_GPU_SCENE_LEAN=yes: the lean frame", lean_other, lean);
    expect_same("BTBH_GPU_SCENE_LEAN=1 with CR LF", full_crlf, lean);
    const uint32_t lines = count_lines_with(said, "BTBH_GPU_SCENE_LEAN=");
    printf("BTBH_GPU_SCENE_LEAN: 1, 0, another value and 1 with CR LF draw the frames they stand for; %u lines said "
        "over 11 changes\n", lines);
    assert(lines == 8u);
    assert(strstr(said, "BTBH_GPU_SCENE_LEAN=1: recognised (the lean tier); the post hasn't") != NULL);
    assert(strstr(said, "BTBH_GPU_SCENE_LEAN=0: recognised (the full shaders); the post has") != NULL);
    assert(strstr(said, "BTBH_GPU_SCENE_LEAN=yes: not 0 or 1, ignored") != NULL);
    SDL_free(said);
    free(full);
    free(lean);
    free(full_on);
    free(lean_off);
    free(full_other);
    free(lean_other);
    free(full_crlf);
}

/* ------------------------------------------------------------------------------------ the cost log */

static char canvas_paths[3][1024];

/* The canvas's present of the window's frame (no UI): it submits the pending scene, if any, and the cost log prints
   the frame's line. */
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

/* FSR 3's frames render at 128 x 72 (it takes at least 64 pixels a side, the window's 160 x 90 at most); the
   others at half the window's size. */
#define FSR3_RENDER_WIDTH 128u
#define FSR3_RENDER_HEIGHT 72u

static bool fsr3_frame(const FrameScene *frame) {
    return frame->scene.post.upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3;
}

/* A window frame of `frame` without the copy (the canvas submits it). */
static BTBHGPUResult present_only(SmokeWindow *smoke, const FrameScene *frame, bool lean, BTBHGPUSceneReport *report) {
    const LeanScene *scene = &frame->scene;
    const BTBHGPUScenePost post = frame_post(frame, lean);
    memset(report, 0, sizeof(*report));
    return smoke_present_instances(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT,
        fsr3_frame(frame) ? FSR3_RENDER_WIDTH : WINDOW_WIDTH / 2u,
        fsr3_frame(frame) ? FSR3_RENDER_HEIGHT : WINDOW_HEIGHT / 2u,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &post, &scene->instances[0][0], scene->count, scene->count, scene->batches, scene->count,
        20u, 24u, 30u, 255u, report);
}

/* The cost log's lines in `text` that start with `prefix` (the frame's "BTBH_GPU_COST gpu_ms", a render into a
   target's "BTBH_GPU_COST_TARGET"), and of them those ending with tier=lean. */
static void cost_lines(const char *text, const char *prefix, uint32_t *lines, uint32_t *lean) {
    static const char tag[] = " tier=lean";
    const size_t tag_length = sizeof(tag) - 1u;
    *lines = 0u;
    *lean = 0u;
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
        }
        line = end != NULL ? end + 1 : NULL;
    }
}

/* The frame lines (BTBH_GPU_COST gpu_ms) a step printed: how many, and how many say tier=lean. */
static void expect_frame_lines(const char *what, const char *said, uint32_t lines, uint32_t lean) {
    uint32_t got = 0u;
    uint32_t got_lean = 0u;
    cost_lines(said, "BTBH_GPU_COST gpu_ms", &got, &got_lean);
    printf("cost log, %s: %u frame lines, %u with tier=lean\n", what, got, got_lean);
    (void)fflush(stdout);
    assert(got == lines && got_lean == lean);
}

/* BTBH_LEAN_SMOKE_COST_LOG=1 (main sets BTBH_GPU_COST_LOG=1 before the device): tier=lean on the lines of the frames
   that drew the lean tier, and on no other. */
static int check_cost_log(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "BTBH lean smoke (cost log)");
    FrameScene sun_frame;
    frame_scene(&smoke, true, &sun_frame);
    BTBHGPUSceneReport report;
    /* A lean frame and a full one, each through the canvas: one line each, the lean one's with the tag. */
    Capture capture = capture_begin();
    assert(present_only(&smoke, &sun_frame, true, &report) == BTBH_GPU_OK);
    canvas_present(&smoke);
    char *said = capture_end(&capture);
    expect_frame_lines("a lean frame", said, 1u, 1u);
    SDL_free(said);
    capture = capture_begin();
    assert(present_only(&smoke, &sun_frame, false, &report) == BTBH_GPU_OK);
    canvas_present(&smoke);
    said = capture_end(&capture);
    expect_frame_lines("a full frame", said, 1u, 0u);
    SDL_free(said);
    /* A lean frame dropped from the cost log (its scene copied out: submitted outside the canvas), then the canvas
       alone: its line isn't the lean frame's. */
    capture = capture_begin();
    assert(present_only(&smoke, &sun_frame, true, &report) == BTBH_GPU_OK);
    BTBHGPUTextureReport copied;
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, smoke.frame, &copied) == BTBH_GPU_OK);
    canvas_present(&smoke);
    said = capture_end(&capture);
    expect_frame_lines("a lean frame copied out, then a canvas-only frame", said, 1u, 0u);
    SDL_free(said);
    /* A frozen frame (Be The Bullet Hell v2's present_frozen with a fresh scene): the present captured
       (btbh_gpu_window_capture_pending_scene_texture: submitted outside the canvas, the scene still the window's
       pending frame), then the canvas: since 0.25.0 its line says the tier the scene drew, a full one's none; and the
       canvas-only frame after them none. */
    for (uint32_t lean = 0u; lean < 2u; ++lean) {
        capture = capture_begin();
        assert(present_only(&smoke, &sun_frame, lean != 0u, &report) == BTBH_GPU_OK);
        BTBHGPUTextureReport captured_report;
        memset(&captured_report, 0, sizeof(captured_report));
        BTBHGPUTexture *captured = btbh_gpu_window_capture_pending_scene_texture(smoke.window, &captured_report);
        if (captured == NULL) {
            fprintf(stderr, "capture: %s\n", captured_report.message);
        }
        assert(captured != NULL);
        canvas_present(&smoke);
        said = capture_end(&capture);
        expect_frame_lines(lean != 0u ? "a frozen frame from a lean present" : "a frozen frame from a full present",
            said, 1u, lean);
        SDL_free(said);
        btbh_gpu_texture_destroy(captured);
    }
    capture = capture_begin();
    canvas_present(&smoke);
    said = capture_end(&capture);
    expect_frame_lines("a canvas-only frame after the frozen one", said, 1u, 0u);
    SDL_free(said);
    /* A lean frame that fails (its lean file missing), then the canvas alone. */
    char folder[1024];
    (void)snprintf(folder, sizeof(folder), "%s/../btbh_lean_smoke_cost_shaders", BTBH_GPU_SMOKE_SHADER_DIR);
    (void)copy_folder(folder, lean_names, 3u);
    set_shader_dir(folder);
    capture = capture_begin();
    assert(present_only(&smoke, &sun_frame, true, &report) == BTBH_GPU_INVALID_ARGUMENT);
    canvas_present(&smoke);
    said = capture_end(&capture);
    printf("cost log: the failed lean frame: %s\n", report.message);
    expect_frame_lines("a failed lean frame, then a canvas-only frame", said, 1u, 0u);
    SDL_free(said);
    set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    remove_folder(folder);
    /* A render into a target: its own line says the tier for a lean render alone. */
    capture = capture_begin();
    assert(render_frame_picture(&smoke, &sun_frame, true, &report) == BTBH_GPU_OK);
    assert(render_frame_picture(&smoke, &sun_frame, false, &report) == BTBH_GPU_OK);
    said = capture_end(&capture);
    uint32_t target_lines = 0u;
    uint32_t target_lean = 0u;
    cost_lines(said, "BTBH_GPU_COST_TARGET", &target_lines, &target_lean);
    printf("cost log, a lean and a full render into a target: %u lines, %u with tier=lean\n", target_lines,
        target_lean);
    assert(target_lines == 2u && target_lean == 1u);
    SDL_free(said);
    /* FSR 3: lean frames into its six opaque and two see-through targets, the sun's (_lean) and (f) (degraded to
       _lean_unshadowed: FSR 3's targets), after a lean prewarm with FSR 3's post: they draw, make nothing, and say
       tier=lean. */
    FrameScene fsr3[2];
    frame_scene(&smoke, true, &fsr3[0]);
    frame_scene(&smoke, false, &fsr3[1]);
    /* The upscaling the prewarms report: FSR 3, or FSR 1 where FSR 3 isn't available (Metal keeps FSR 1, so (f) keeps
       one target there and isn't degraded). Vulkan here runs FSR 3. */
    uint8_t fsr3_upscale = 0xffu;
    capture = capture_begin();
    for (uint32_t index = 0u; index < 2u; ++index) {
        BTBHGPUScenePost *post = &fsr3[index].scene.post;
        post->upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR3;
        post->temporal_camera_near = 0.1f;
        post->temporal_camera_far = 100.0f;
        post->temporal_vertical_fov = 0.7f;
        post->temporal_frame_seconds = 1.0f / 60.0f;
        post->temporal_meters_per_unit = 1.0f;
        post->temporal_reactive_scale = 0.3f;
        const BTBHGPUScenePost lean_post = frame_post(&fsr3[index], true);
        memset(&report, 0, sizeof(report));
        const BTBHGPUCreationStats prewarm_before = creation_stats();
        const BTBHGPUResult result = btbh_gpu_window_scene_prewarm(
            smoke.window,
            shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
            shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
            shader_paths[8], shader_paths[9], shader_paths[10],
            SMOKE_SHADER_FORMAT, FSR3_RENDER_WIDTH, FSR3_RENDER_HEIGHT, &fsr3[index].scene.lighting, &lean_post,
            fsr3[index].scene.batches, fsr3[index].scene.count, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "FSR 3 lean prewarm: %s\n", report.message);
        }
        assert(result == BTBH_GPU_OK);
        printf("cost log, FSR 3 (%s): the lean prewarm made %u objects (%llu pipelines)\n",
            index == 0u ? "the sun's" : "(f)", report.prewarm_created_count,
            (unsigned long long)pipelines_since(&prewarm_before));
        assert(report.prewarm_created_count > 0u);
        assert(report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3 ||
            report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR1);
        assert(fsr3_upscale == 0xffu || fsr3_upscale == report.upscale_mode);
        fsr3_upscale = report.upscale_mode;
    }
    said = capture_end(&capture);
    const bool fsr3_runs = fsr3_upscale == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3;
    printf("cost log, FSR 3: the prewarms report %s\n", fsr3_runs ? "FSR 3" : "FSR 1 (FSR 3 unavailable)");
#if !defined(__APPLE__)
    assert(fsr3_runs);
#endif
    /* ((f) with FSR 3's targets: since 0.36.0 _lean_spot_targets, nothing said; with BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0
       degraded, said once a process, here its first time. With FSR 1 in its place, (f) keeps one target and nothing is
       said.) */
    const char *const degrade_line =
        "a prewarm with the sun's shadow off and the spot's on draws into 6 colour targets (FSR 3)";
    const bool degrade_said = strstr(said, degrade_line) != NULL;
    assert(degrade_said == (fsr3_runs && spot_targets_old_fall()));
    SDL_free(said);
    const BTBHGPUCreationStats before = creation_stats();
    uint32_t fsr3_presents = 0u;
    capture = capture_begin();
    for (uint32_t frame = 0u; frame < 4u; ++frame) {
        const BTBHGPUResult result = present_only(&smoke, &fsr3[frame % 2u], true, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "FSR 3 lean present: %s\n", report.message);
        }
        assert(result == BTBH_GPU_OK);
        /* (The present ran what the prewarm did, FSR 3 on Vulkan here: the report says the upscaling it ran.) */
        assert(report.upscale_mode == fsr3_upscale);
        fsr3_presents += report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3 ? 1u : 0u;
        canvas_present(&smoke);
    }
    said = capture_end(&capture);
    const uint64_t made_after = made_since(&before);
    printf("cost log, FSR 3: 4 lean frames after the prewarm made %llu; %u reported FSR 3 as their upscaling\n",
        (unsigned long long)made_after, fsr3_presents);
    expect_frame_lines("FSR 3's lean frames", said, 4u, 4u);
    assert(made_after == 0u);
    SDL_free(said);
    close_window(&smoke);
    return 0;
}

int main(void) {
    set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    for (int index = 0; index < 11; ++index) {
        if (!SDL_GetPathInfo(shader_paths[index], NULL)) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return SMOKE_SKIP;
        }
    }
    for (int index = 0; index < 3; ++index) {
        char path[1024];
        (void)snprintf(path, sizeof(path), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR, lean_names[index],
            SMOKE_SHADER_EXTENSION);
        if (!SDL_GetPathInfo(path, NULL)) {
            fprintf(stderr, "skipped: no lean shader %s\n", path);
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
    /* (Unbuffered: a failed assert keeps the lines before it.) */
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    /* Hidden windows never take the focus; nothing here presents to a swapchain. */
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    /* (The debug switches only where the checks set them.) */
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_LEAN");
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_SHADOW_PCF");
    /* (RFC 0032: BTBH_GPU_SCENE_LEAN_LAMPS too; BTBH_GPU_SCENE_LEAN_SPOT_TARGETS is kept, the identity runs' "0".) */
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_LEAN_LAMPS");
    const bool verify_requested = smoke_runs_verify_requested();
    const char *cost_log = SDL_getenv("BTBH_LEAN_SMOKE_COST_LOG");
    const bool cost_log_mode = cost_log != NULL && cost_log[0] == '1';
    if (cost_log_mode) {
        /* (Read once a process, at the first frame: set before the device.) */
        assert(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_COST_LOG", "1", true));
        (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_COST_PASSES");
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

    if (cost_log_mode) {
        const int result = check_cost_log(device);
        btbh_gpu_device_shutdown(device);
        btbh_gpu_device_destroy(device);
        printf("lean smoke (cost log) passed\n");
        return result;
    }

    /* (f) into five targets first: its line is said once a process. Then the pipelines, the spot's share and the kept
       features, in windows of their own. */
    check_spot_targets(device);
    check_pipelines(device);
    check_spot_share(device);
    check_views_share(device);
    check_kept(device);

    SmokeWindow smoke = open_window(device, "BTBH lean smoke");
    check_sun(&smoke);
    check_skinned_sun(&smoke);
    check_spot(&smoke);
    check_cutouts(&smoke);
    check_degrade(&smoke);
    check_present_against_target(&smoke);
    /* (The switch's lines first: the refusals' =0 is one more, past the cap.) */
    check_switch(&smoke);
    check_refusals(&smoke);
    smoke_check_runs_verify(smoke.window, "btbh_gpu_scene_lean_smoke", verify_requested);
    close_window(&smoke);

    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("lean smoke passed\n");
    return 0;
}
