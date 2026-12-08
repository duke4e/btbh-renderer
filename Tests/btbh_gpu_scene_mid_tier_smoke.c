/* The phone mid tier on the lean files (RFC 0032, since 0.36.0): with BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS, the post's
 * BTBH_GPU_SCENE_POST_LEAN_LAMPS draws every lit batch with its lean file's _lamps twin (the street lamps, the point
 * lights and the lamp lens's glow, capped at BTBH_GPU_SCENE_LEAN_MAX_LAMPS and BTBH_GPU_SCENE_LEAN_MAX_POINT_LIGHTS,
 * unshadowed); a lean frame with the sun's shadow off and the spot's share on into more than one colour target draws
 * with production_model_lean_spot_targets.frag, the kaiju's shadow kept with HBAO and SSAO; and (phase 2) the opaque
 * pass writes only the colour targets the frame's passes read, in both tiers. Pictures are 128 x 128 renders into a
 * target, read back.
 *
 * - Phase 2, the target sets: daylight with the sun's shadow (or the kaiju's share), a glowing cube against a lit
 *   one, an unlit glowing cube and a glass cube (the transparent pass), with no AO (1 colour target), the HBAO's
 *   contact mode and its debug view (3), the HBAO's mode 1 and the SSAO (4), the reflections alone and with the
 *   contact HBAO (5), in the full shaders, the lean files and their twins: the frame with the targets the posts read,
 *   the targets it leaves out first cleared to a poison
 *   (btbh_gpu_window_scene_set_target_poison), is the frame with all of them (BTBH_GPU_SCENE_READ_TARGETS=0), to the
 *   byte; the window's opaque target count (btbh_gpu_window_scene_opaque_target_count) is the set's. The contact HBAO
 *   darkens the frame (it isn't idle). Review 1 (N5): the same in a present and a present of two views (the contact
 *   HBAO and mode 1) and with the reflections at half resolution (every target), in both tiers.
 *   BTBH_GPU_SCENE_READ_TARGETS: "0" (a trailing CR and LF ignored) all of them, "1" or another value the set. The
 *   prewarms (window, views, render into a target) of the contact and mode-1 frames in both tiers: the frames after
 *   them make 0 objects.
 * - Be The Bullet Hell v2's gate A (phone_high_night): the same comparison with the SH ambient's reflection on, the
 *   half-float scene colour of 1280 x 720 presents compared texel by texel: three tiers, four lights, no AO, the
 *   contact HBAO, its mode 1 and the SSAO, four views each (check_target_set_reflection says which frames are Known).
 *   With BTBH_MID_TIER_SMOKE_DUMP=<dir> each frame's colour is written there (<name>.half), for comparing builds.
 * - Review 1 (I1, N6), scene shaders older than 0.36.0: a copy of the folder without
 *   production_model_lean_spot_targets.frag (or BTBH_MID_TIER_STALE_SHADERS=<dir>, a 0.35.0 build's shaders, say).
 *   The contact HBAO frame writes every target (5), the frame with all of them to the byte; mode 1 and the SSAO keep
 *   their 4; phase 1b's frame takes the old fall (the spot-off frame to the byte) rather than fail; the line once; the
 *   prewarms of those frames, then 0 objects made.
 *
 * - The lamps at night: lamps and point lights over a lit slab, a lit cube and an opaque unlit cube (a dark scene), no
 *   sun, a faint ambient: the twin within LAMP_LEVELS of the full shaders' frame; the plain lean file draws none of it (the
 *   same frame without lamps or point lights, to the byte). The twins of _lean_unshadowed, _lean (the sun's shadow on)
 *   and _lean_spot (the kaiju's share) all light it.
 * - The bit where it can't act: a lean frame with it and no lamp or point light is the lean frame without it, in each
 *   of the four lean sets (to the byte on Vulkan); a full frame with it is the full frame without it, to the byte.
 * - The caps: a seventeenth lamp and a seventeenth point light, each alone where it shines: drawn by the full shaders,
 *   not by the twins (the frame with sixteen of each, to the byte), and a line on stdout once a process: since 0.38.0
 *   (the review's N1) said by the first frame with the bit and the switch unset whose first sixteen lamps and point
 *   lights are dark (it draws its plain file), and not again.
 * - The lamp lens's glow at night (window_glow on pattern 6): the twin within LAMP_LEVELS of the full shaders' frame;
 *   the plain lean file degrades it (the frame without the glow, to the byte).
 * - Phase 1b: the kaiju's shadow with HBAO and with SSAO: present (its texels against the spot-off frame), close to the
 *   full shaders' frame, and absent with BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0 (the spot-off frame to the byte, the old
 *   line said once); "1" or another value is the new set. The window's opaque targets after a present with HBAO: the
 *   normal target is _lean_unshadowed's (within a level), the ambient target too with the occluder's ambient share at
 *   0, and darker in the kaiju's shadow with a share of 0.5, which _lean_unshadowed ignores. The lazy creation log
 *   names production_model_lean_spot_targets.frag, and no _lean_unshadowed or _lean_spot pipeline.
 * - The _fade twins: a faded tower in a lean frame with the bit in each of the three shadow sets, in phase 1b's frame
 *   and in both, cut (the frame apart from the unfaded tower's), the lazy creation log naming each of the five _fade
 *   files.
 * - The prewarms (window, views, render into a target) with the bit, with phase 1b's frame and with both: the frames
 *   after them make 0 objects, every vertex kind among them; a window that never sets the bit makes no twin.
 * - Missing files: a lean frame with the bit without its twin fails naming the file (from 0.36.0), as does its prewarm,
 *   and a frame without the bit draws there; phase 1b's frame with the bit without
 *   production_model_lean_spot_targets_lamps.frag fails naming it, and draws without the bit.
 * - Refusals: the radiance cascades with the lean flag and the bit (refused, naming the cascades), the bit alone with
 *   the cascades (the full shaders draw); 41 lamps (refused, with the bit too).
 * - The debug switch BTBH_GPU_SCENE_LEAN_LAMPS: "1" draws a lean frame as with the bit (a full frame stays full), "0"
 *   as without, another value as asked, a trailing CR and LF ignored.
 *
 * Those checks run with BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT=0: a frame with the bit draws the twins whatever its
 * lighting, as 0.36.0 drew them. RFC 0033 phase 1a (since 0.38.0), with the switch unset (the lighting picks):
 * - The identity it rests on: a frame with the bit that lights nothing draws its plain file, the same bytes as the
 *   frame without the bit, and the same bytes as its twin's (the switch at "0"): the target sets' daylight frames under
 *   the sun's shadow, the kaiju's share and no shadow, each AO and reflection kind, as renders into a target, presents
 *   and presents of two views; and gate A's SH reflection scenes, the scene colour of 1280 x 720 presents, texel by
 *   texel (each frame apart said). The same frames on a storm's day (the 0.38.0 review's I2: a lamp lens in view and
 *   window_glow 0.3, nothing else lit, and four lenses like v2's shop signs, faded, prepassed, both and transparent):
 *   its lens batches draw the twin and the rest the plain file, the same bytes as the twins' frame, the lens's glow
 *   apart from the frame without the bit.
 * - Which file each frame drew (a target view's runtime released first; the lazy creation log names the pipelines its
 *   render makes): nothing lit, the plain file; one lamp, one point light, a point light of negative energy or at an
 *   infinite x, the sixteenth lamp or point light: the twin; a lamp or a point light of energy 0, a seventeenth lamp
 *   and point light lit beyond sixteen of energy 0, window_glow alone without a lens batch: the plain file;
 *   window_glow with a lens batch (alone, or with a lamp of energy 0): the twin for the lens, the plain file for the
 *   rest, and with a lamp lit the twin alone; a lens like v2's signs (the delta review's N1), faded (the twin's _fade
 *   file at LESS), prepassed (the twin at LESS_EQUAL), both (at EQUAL) or transparent: the twin in that slot, the
 *   plain file for the rest, the twins' frame to the byte, the glow apart from the plain file;
 *   the night in each lean set the twin, without its lamps the plain file; BTBH_GPU_SCENE_LEAN_LAMPS=0 neither; the
 *   switch at "0" (a trailing CR LF, or a space and a tab, ignored) the twin, at "1", another value or unset the plain
 *   file. A lit frame is its twin's to the byte, apart from the plain file's where its light shows; an unlit one the
 *   plain file's without the bit to the byte.
 * - A present of two views, each with its own lighting: one lit draws the twins (the frame at "0" to the byte), neither
 *   the plain file (the frame without the bit).
 * - The prewarms with the bit (window, views, render into a target, target view; _lean, _lean_spot,
 *   _lean_spot_targets and _lean_unshadowed's frames, each with a storm's lenses (storm_day's: the lamp lens and the
 *   four signs); the window's of FSR 3's six targets, the sun's and the kaiju's with HBAO) by day and at night: both
 *   blocks made, then a day of flips (unlit, lit, dusk, a flash, a storm's glow on the lenses) through presents, views,
 *   renders and the target view (FSR 3's: presents) makes 0 objects. The counts on fresh windows: with the bit more
 *   than without and more than at "0", where the twins alone are made (and a frame without the bit then makes the
 *   plain files').
 * - Missing twins: an unlit frame with the bit draws its plain file; a lit one, and the prewarm of an unlit one, fail
 *   naming the twin.
 *
 * RFC 0033 phases 2 and 3 (since 0.39.0; the switch at "0"): the twins' light bodies from the host's tables, the lights
 * before the sun's taps. A night of sixteen lamps and sixteen point lights (the wet slab, the lit cube, the unlit one
 * in relief under a point light, a faded tower; reaches and radii from under a unit to the whole view, a lamp and a
 * point light of energy 0, a point light of negative energy) in each of the four sets: the twin within 1 level of the
 * full shaders' frame at 99.9 % of the texels and COST_LEVELS at the most; the same at dusk (a low sun with the lamps);
 * a present of two views with different lights, the same against the full shaders'; the day, the twin the plain
 * file's bytes. The caps' frame of sixteen dark and a seventeenth lit drawn by the twin: the plain file's. With
 * BTBH_MID_TIER_SMOKE_REFERENCE=<dir> (an earlier build's shaders, 0.38.0's say; set by hand, CTest doesn't) the same
 * frames drawn with that folder's twins too, night, dusk and day, within the same contract (the line says which are
 * the same bytes).
 *
 * BTBH_GPU_SCENE_RUNS=verify (CTest's btbh_gpu_scene_mid_tier_smoke_runs_verify): the runs are checked as the other
 * passes' (btbh_gpu_smoke_runs_verify.h); a night with a run of two unlit cubes (the twin within the lamps' levels of
 * the full shaders there too) gives it draws to check. BTBH_MID_TIER_SMOKE_COST_LOG=1 (CTest's btbh_gpu_scene_mid_tier_smoke_cost_log):
 * only the cost log's check, its lines read back from stdout: a lean present with the bit says tier=lean lamps=lean, one
 * without it tier=lean alone, a full one with it neither; a render into a target the same on its own line; phase 1b's
 * frame tier=lean. RFC 0033 phase 1a's (the switch unset): a lean frame with the bit that lights nothing says
 * tier=lean lamps=idle, one that lights something tier=lean lamps=lean, one lit by the lamp lens's glow alone with a
 * lens batch tier=lean lamps=glow (one its scene_visibility hides too; without one lamps=idle), frame by frame through
 * the lit test's cases, a present of two views (one lit, neither), a frozen frame (the mark kept), renders into a
 * target and the switch's values. On Metal two lean files that draw the same light may differ by 1 level (its fast
 * math); Vulkan draws them to the byte.
 *
 * BTBH_MID_TIER_SMOKE_DUMP=<dir> writes the pictures as PNGs. It needs a GPU and the production shaders; with no device
 * it is skipped (77). */
#undef NDEBUG
#if defined(__linux__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_present.h"
#include "btbh_gpu_smoke_meshes.h"
#include "btbh_gpu_smoke_message.h"
#include "btbh_gpu_smoke_runs_verify.h"
#include "btbh_gpu_hdr.h"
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

#if !defined(BTBH_GPU_SCENE_HAS_LEAN_LAMPS) || !defined(BTBH_GPU_SCENE_HAS_LEAN_SPOT_TARGETS)
#error "BTBH_GPU_SCENE_HAS_LEAN_LAMPS and BTBH_GPU_SCENE_HAS_LEAN_SPOT_TARGETS are defined from 0.36.0"
#endif
#if !defined(BTBH_GPU_SCENE_HAS_LEAN_LAMPS_WHEN_LIT)
#error "BTBH_GPU_SCENE_HAS_LEAN_LAMPS_WHEN_LIT is defined from 0.38.0"
#endif
_Static_assert(BTBH_GPU_SCENE_POST_LEAN_LAMPS == 128u, "the lean lamps are post bit 7");
_Static_assert(BTBH_GPU_SCENE_LEAN_MAX_LAMPS == 16u && BTBH_GPU_SCENE_LEAN_MAX_POINT_LIGHTS == 16u,
    "the lamp twins' caps");

#define SMOKE_SKIP 77
#define WINDOW_WIDTH 160u
#define WINDOW_HEIGHT 90u
/* The window frames' render size: the window's (the copied scene is the render, without an upscale). */
#define RENDER_WIDTH WINDOW_WIDTH
#define RENDER_HEIGHT WINDOW_HEIGHT
#define PICTURE_SIZE 128u
/* The twin against the full shaders where their light is the same (the lamps, the point lights, the lens's glow), in
   8-bit levels: the largest difference of a channel. */
#define LAMP_LEVELS 2
/* The kaiju's shadow against the full shaders' (as btbh_gpu_scene_lean_smoke's SHADOW_LEVELS), with HBAO or SSAO. */
#define SHADOW_LEVELS 3
/* Texels a shadow darkens by more than 24 levels (summed over the channels), at the least. */
#define MIN_SHADOW_TEXELS 150u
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

/* The ten files RFC 0032 adds. */
static const char *const mid_tier_names[10] = {
    "production_model_lean_spot_targets.frag",
    "production_model_lean_lamps.frag",
    "production_model_lean_spot_lamps.frag",
    "production_model_lean_unshadowed_lamps.frag",
    "production_model_lean_spot_targets_lamps.frag",
    "production_model_lean_spot_targets_fade.frag",
    "production_model_lean_lamps_fade.frag",
    "production_model_lean_spot_lamps_fade.frag",
    "production_model_lean_unshadowed_lamps_fade.frag",
    "production_model_lean_spot_targets_lamps_fade.frag",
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
    /* A one-layer table and a 2 x 2 heightfield (the prewarm's vertex kinds). */
    BTBHGPUTexture *table_layers;
    BTBHGPUTexture *heightfield;
} SmokeWindow;

/* ------------------------------------------------------------------------------------ cameras and lights */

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

/* A camera at `eye` looking at `centre` (y up): a perspective one of `fov_y` radians, or `projection` when given. */
static SmokeCamera look_at(const float eye[3], const float centre[3], float fov_y, const float projection[16]) {
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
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
static void sun_shadow(BTBHGPUSceneLighting *lighting) {
    const float sun[3] = {-lighting->directional_x * 10.0f, -lighting->directional_y * 10.0f,
        -lighting->directional_z * 10.0f};
    const float centre[3] = {0.0f, 0.0f, 0.0f};
    float projection[16];
    orthographic(8.0f, projection);
    const SmokeCamera light = look_at(sun, centre, 1.0f, projection);
    memcpy(lighting->directional_shadow_view_projection, light.view_projection,
        sizeof(lighting->directional_shadow_view_projection));
    lighting->directional_shadow_enabled = 1u;
    lighting->directional_shadow_softness = 1.0f;
    lighting->directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF;
}

/* Be The Bullet Hell v2's kaiju shadow (as btbh_gpu_scene_lean_smoke's): the spot's map an orthographic one along the
   sun, 4 x 4 units round `centre`, the occluder taking `strength` of the sun where it shadows, sun only and
   orthographic; no spot light. */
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

/* The street lamps of a night: `count` of them on a grid over the slab's seen corner (x -4 to -1, z -2.5 to 0.5), warm,
   at 1 unit; and `points` point lights at half a unit, coloured, under a ceiling. */
static void night_lights(BTBHGPUSceneLighting *lighting, uint32_t count, uint32_t points) {
    lighting->lamp_count = count;
    lighting->lamp_core_radius = 0.35f;
    for (uint32_t lamp = 0u; lamp < count; ++lamp) {
        lighting->lamp_position_reach[lamp][0] = -4.0f + (float)(lamp % 4u);
        lighting->lamp_position_reach[lamp][1] = 1.0f;
        lighting->lamp_position_reach[lamp][2] = -2.5f + 1.5f * (float)((lamp / 4u) % 3u);
        lighting->lamp_position_reach[lamp][3] = 2.2f;
        lighting->lamp_color_energy[lamp][0] = 1.0f;
        lighting->lamp_color_energy[lamp][1] = 0.75f;
        lighting->lamp_color_energy[lamp][2] = 0.45f;
        lighting->lamp_color_energy[lamp][3] = 3.0f;
    }
    static const float colours[4][3] = {
        {1.0f, 0.4f, 0.2f}, {0.3f, 0.6f, 1.0f}, {0.4f, 1.0f, 0.5f}, {1.0f, 0.9f, 0.6f},
    };
    lighting->point_light_count = points;
    for (uint32_t light = 0u; light < points; ++light) {
        float *p = lighting->point_lights[light];
        p[0] = -4.2f + 0.9f * (float)(light % 5u);
        p[1] = 0.5f;
        p[2] = -2.0f + 1.6f * (float)((light / 5u) % 2u);
        p[3] = 2.0f;
        p[4] = colours[light % 4u][0];
        p[5] = colours[light % 4u][1];
        p[6] = colours[light % 4u][2];
        p[7] = 1.5f;
    }
    lighting->point_light_ceiling = 1.2f;
}

static BTBHGPUScenePost base_post(void) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_ACES;
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    return post;
}

/* The horizon-based occlusion on: the opaque pass draws into five colour targets. */
static void hbao_on(BTBHGPUScenePost *post) {
    post->ssao_enabled = 2u;
    post->ssao_radius = 1.0f;
    post->ssao_intensity = 1.0f;
    post->ssao_power = 1.0f;
    post->ssao_bias = 0.02f;
}

/* The SSAO on (its resolve): five colour targets too. */
static void ssao_on(BTBHGPUScenePost *post) {
    post->ssao_enabled = 1u;
}

/* The frame's tier: the full shaders, the lean files, the lean files with the bit (their twins), the full shaders with
   the bit (which they ignore). */
typedef enum Tier { TIER_FULL = 0, TIER_LEAN = 1, TIER_LAMPS = 2, TIER_FULL_BIT = 3 } Tier;

static uint8_t tier_flags(Tier tier) {
    switch (tier) {
    case TIER_LEAN:
        return (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    case TIER_LAMPS:
        return (uint8_t)(BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS | BTBH_GPU_SCENE_POST_LEAN_LAMPS);
    case TIER_FULL_BIT:
        return (uint8_t)BTBH_GPU_SCENE_POST_LEAN_LAMPS;
    default:
        return 0u;
    }
}

static const char *tier_name(Tier tier) {
    static const char *const names[4] = {"full", "lean", "lean with the bit", "full with the bit"};
    return names[tier];
}

/* ------------------------------------------------------------------------------------ scenes */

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
typedef struct Scene {
    SmokeCamera camera;
    float instances[MAX_BATCHES][24];
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    uint8_t scene_visibility[MAX_BATCHES];
    uint8_t shadow_visibility[MAX_BATCHES];
    uint32_t count;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
    BTBHGPUSceneWorldDetailTableEntry entry;
    BTBHGPUSceneWorldDetailTable table;
    BTBHGPUSceneHeightLift lift;
} Scene;

static void scene_begin(Scene *scene, const SmokeCamera *camera, const BTBHGPUSceneLighting *lighting) {
    memset(scene, 0, sizeof(*scene));
    scene->camera = *camera;
    scene->lighting = *lighting;
    scene->post = base_post();
}

static uint32_t scene_add(Scene *scene, BTBHGPUSceneGeometryBatch batch, float x, float y, float z, float sx, float sy,
    float sz, const float colour[4]) {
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

static const float to_sun_side[3] = {8.0f, 6.0f, 3.0f};
static const float to_sun_dusk[3] = {4.0f, 10.0f, 3.0f};
static const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float grey[4] = {0.55f, 0.55f, 0.55f, 1.0f};
static const float slate[4] = {0.6f, 0.65f, 0.7f, 1.0f};
static const float gold[4] = {1.0f, 0.8f, 0.3f, 1.0f};

/* An oblique camera over the slab round the origin. */
static SmokeCamera slab_camera(void) {
    const float eye[3] = {-2.4f, 6.0f, 2.2f};
    const float centre[3] = {-2.6f, 0.0f, -1.0f};
    return look_at(eye, centre, 0.7f, NULL);
}

/* An 8 x 8 slab, its top at y = 0. */
static uint32_t add_slab(Scene *scene, const SmokeWindow *smoke) {
    BTBHGPUSceneGeometryBatch slab = cube_batch(smoke);
    slab.spot_shadow_visible = 0u;
    return scene_add(scene, slab, 0.0f, -0.05f, 0.0f, 8.0f, 0.1f, 8.0f, slate);
}

/* The night: no sun, a faint ambient, a dark scene for the unlit surfaces; lamps and point lights as given. A lit slab,
   a glossy lit cube on it and an opaque unlit cube (the lit shader's unlit path, which the point lights brighten). (The
   faint ambient keeps the lit path on without lamps: a lighting of no energy at all, the lamp count counted as energy,
   draws the albedo unlit, model.frag's total_energy.) */
static void night_scene(const SmokeWindow *smoke, uint32_t lamps, uint32_t points, Scene *scene) {
    BTBHGPUSceneLighting lighting = base_lighting(to_sun_side, 0.0f, 0.05f);
    lighting.unlit_darkness = 0.6f;
    lighting.unlit_glow_threshold = 0.8f;
    lighting.surface_wetness = 0.5f;
    night_lights(&lighting, lamps, points);
    const SmokeCamera camera = slab_camera();
    scene_begin(scene, &camera, &lighting);
    add_slab(scene, smoke);
    BTBHGPUSceneGeometryBatch body = cube_batch(smoke);
    body.roughness = 0.35f;
    scene_add(scene, body, -2.0f, 0.7f, -1.0f, 1.4f, 1.4f, 1.4f, gold);
    BTBHGPUSceneGeometryBatch unlit = cube_batch(smoke);
    unlit.unlit_enabled = 1u;
    scene_add(scene, unlit, -3.6f, 0.4f, 0.6f, 0.8f, 0.8f, 0.8f, grey);
}

/* The kaiju's scene (btbh_gpu_scene_lean_smoke's spot_scene): a slab, a box in the spot's own map at dusk, the sun's
   shadow off; `spot` false turns the spot's map off (the spot-off frame). */
static void spot_scene(const SmokeWindow *smoke, bool spot, Scene *scene) {
    const float eye[3] = {-3.5f, 7.0f, 4.0f};
    const float centre[3] = {0.4f, 0.0f, 0.8f};
    const SmokeCamera camera = look_at(eye, centre, 0.75f, NULL);
    BTBHGPUSceneLighting lighting = base_lighting(to_sun_dusk, 1.3f, 0.35f);
    const float middle[3] = {1.0f, 1.1f, 1.3f};
    kaiju_spot(&lighting, middle, 0.8f);
    lighting.spot_shadow_enabled = spot ? 1u : 0u;
    scene_begin(scene, &camera, &lighting);
    add_slab(scene, smoke);
    const uint32_t caster = scene_add(scene, cube_batch(smoke), middle[0], middle[1], middle[2], 1.2f, 2.2f, 1.2f,
        gold);
    /* (The kaiju casts into its own map only, v2's default.) */
    scene->shadow_visibility[caster] = 0u;
}

/* A daylight scene without lamps: the sun's shadow on or off (`sun`), or the kaiju's share instead (`kaiju`). */
static void day_scene(const SmokeWindow *smoke, bool sun, bool kaiju, Scene *scene) {
    if (kaiju) {
        spot_scene(smoke, true, scene);
        return;
    }
    BTBHGPUSceneLighting lighting = base_lighting(to_sun_side, 2.0f, 0.3f);
    if (sun) {
        sun_shadow(&lighting);
    }
    const SmokeCamera camera = slab_camera();
    scene_begin(scene, &camera, &lighting);
    add_slab(scene, smoke);
    BTBHGPUSceneGeometryBatch body = cube_batch(smoke);
    body.roughness = 0.35f;
    scene_add(scene, body, -2.0f, 0.7f, -1.0f, 1.4f, 1.4f, 1.4f, gold);
}

/* ------------------------------------------------------------------------------------ meshes, textures, read-backs */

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
    BTBHGPUCustomMesh *mesh = smoke_custom_mesh_create(window, vertices, (uint32_t)sizeof(vertices), 24u, indices, 36u,
        &report);
    if (mesh == NULL) {
        fprintf(stderr, "cube: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
}

/* A download transfer buffer of `size` bytes. */
static SDL_GPUTransferBuffer *download_buffer(BTBHGPUWindow *window, uint32_t size) {
    SDL_GPUTransferBufferCreateInfo info;
    SDL_zero(info);
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = size;
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(window->device->gpu, &info);
    assert(transfer != NULL);
    return transfer;
}

/* A texture's bytes, through `transfer` (download_buffer's, of width x height x texel bytes at least). */
static uint8_t *read_gpu_texture_through(BTBHGPUWindow *window, SDL_GPUTexture *texture, uint32_t width,
    uint32_t height, uint32_t texel, SDL_GPUTransferBuffer *transfer) {
    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t size = width * height * texel;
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
    uint8_t *bytes = malloc(size);
    assert(bytes != NULL);
    const void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(mapped != NULL);
    memcpy(bytes, mapped, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    return bytes;
}

static uint8_t *read_gpu_texture(BTBHGPUWindow *window, SDL_GPUTexture *texture, uint32_t width, uint32_t height,
    uint32_t texel) {
    SDL_GPUTransferBuffer *transfer = download_buffer(window, width * height * texel);
    uint8_t *bytes = read_gpu_texture_through(window, texture, width, height, texel, transfer);
    SDL_ReleaseGPUTransferBuffer(window->device->gpu, transfer);
    return bytes;
}

/* The picture target's bytes (RGBA8). */
static uint8_t *read_texture(BTBHGPUWindow *window, BTBHGPUTexture *texture) {
    assert(SDL_GPUTextureFormatTexelBlockSize(texture->format) == 4u);
    return read_gpu_texture(window, texture->texture, texture->width, texture->height, 4u);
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

static uint64_t pipelines_since(const BTBHGPUCreationStats *before) {
    const BTBHGPUCreationStats now = creation_stats();
    return (now.graphics_pipelines - before->graphics_pipelines) + (now.compute_pipelines - before->compute_pipelines);
}

/* ------------------------------------------------------------------------------------ pictures */

static BTBHGPUResult render_scene(SmokeWindow *smoke, const Scene *scene, Tier tier, BTBHGPUSceneReport *report) {
    BTBHGPUScenePost post = scene->post;
    post.flags |= tier_flags(tier);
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
        20u, 24u, 30u, 255u,
        report
    );
}

static uint8_t *picture(SmokeWindow *smoke, const Scene *scene, Tier tier) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = render_scene(smoke, scene, tier, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "picture (%s): %s\n", tier_name(tier), report.message);
    }
    assert(result == BTBH_GPU_OK);
    return read_texture(smoke->window, smoke->picture);
}

static void dump(const char *name, const uint8_t *pixels) {
    const char *directory = SDL_getenv("BTBH_MID_TIER_SMOKE_DUMP");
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

/* Asserts `lean` within `levels` of `full` (and prints the comparison). */
static void expect_close(const char *what, const uint8_t *lean, const uint8_t *full, int levels) {
    const Difference d = difference(lean, full);
    printf("%s: largest %d, mean %.5f levels, %u texels differ (at most %d)\n", what, d.largest, d.mean, d.texels,
        levels);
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
    printf("%s: the same bytes\n", what);
    (void)fflush(stdout);
}

/* Two lean files that draw the same light: to the byte on Vulkan; within 1 level on Metal, whose fast math contracts
   two different shaders differently. */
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

static void expect_apart(const char *what, const uint8_t *a, const uint8_t *b, uint32_t at_least) {
    const Difference d = difference(a, b);
    printf("%s: %u texels apart (largest %d levels; at least %u)\n", what, d.texels, d.largest, at_least);
    (void)fflush(stdout);
    assert(d.texels >= at_least);
}

/* ------------------------------------------------------------------------------------ stdout, captured */

typedef struct Capture {
    int saved;
    char path[1024];
} Capture;

static Capture capture_begin(void) {
    Capture capture;
    memset(&capture, 0, sizeof(capture));
    (void)snprintf(capture.path, sizeof(capture.path), "%s/../btbh_mid_tier_smoke_stdout.txt",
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
    BTBHGPUTextureReport texture_report;
    smoke.frame = btbh_gpu_window_render_target_create(smoke.window, WINDOW_WIDTH, WINDOW_HEIGHT,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.frame != NULL);
    smoke.picture = btbh_gpu_window_render_target_create(smoke.window, PICTURE_SIZE, PICTURE_SIZE,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.picture != NULL);
    uint8_t layer[4 * 4 * 4];
    for (uint32_t index = 0u; index < 16u; ++index) {
        layer[index * 4u + 0u] = (uint8_t)(100u + 50u * (index % 2u));
        layer[index * 4u + 1u] = (uint8_t)(150u - 40u * (index % 3u));
        layer[index * 4u + 2u] = (uint8_t)(140u + 30u * (index % 4u));
        layer[index * 4u + 3u] = 255u;
    }
    const uint8_t *layers[1] = {layer};
    smoke.table_layers = btbh_gpu_window_texture_array_create_rgba8_ex(smoke.window, layers, 4u, 4u, 1u, 0u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
        &texture_report);
    assert(smoke.table_layers != NULL);
    const float heights[4] = {0.4f, 0.6f, 0.5f, 0.7f};
    smoke.heightfield = btbh_gpu_window_heightfield_create(smoke.window, heights, 2u, 2u, &texture_report);
    assert(smoke.heightfield != NULL);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->frame);
    btbh_gpu_texture_destroy(smoke->picture);
    btbh_gpu_texture_destroy(smoke->table_layers);
    btbh_gpu_texture_destroy(smoke->heightfield);
    btbh_gpu_custom_mesh_destroy(smoke->cube);
    btbh_gpu_model_destroy(smoke->skinned);
    btbh_gpu_animation_library_destroy(smoke->animation);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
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

/* Of those, the ones named with `needle` (a file's whole name, ".frag" included, so that _lean_spot.frag doesn't count
   _lean_spot_targets.frag's). */
static uint32_t lazy_named(const LazyPipelines *lazy, const char *needle) {
    uint32_t found = 0u;
    for (uint32_t index = 0u; index < lazy->count; ++index) {
        found += strstr(lazy->entries[index].name, needle) != NULL ? 1u : 0u;
    }
    return found;
}

static void set_env(const char *name, const char *value) {
    SDL_Environment *environment = SDL_GetEnvironment();
    if (value == NULL) {
        assert(SDL_UnsetEnvironmentVariable(environment, name));
    } else {
        assert(SDL_SetEnvironmentVariable(environment, name, value, true));
    }
}

/* ------------------------------------------------------------------------------------ phase 2: the target sets */

/* A target-set frame's AO and reflections, and the opaque pass's colour targets it needs (RFC 0032 phase 2). */
typedef enum TargetPost {
    TARGET_POST_NONE = 0,
    TARGET_POST_CONTACT = 1,
    TARGET_POST_CONTACT_DEBUG = 2,
    TARGET_POST_HBAO = 3,
    TARGET_POST_SSAO = 4,
    TARGET_POST_SSR = 5,
    TARGET_POST_CONTACT_SSR = 6,
    TARGET_POST_COUNT = 7
} TargetPost;

static const char *const target_post_names[TARGET_POST_COUNT] = {
    "no AO", "the HBAO's contact mode", "its debug view", "the HBAO's mode 1", "the SSAO", "the reflections",
    "the contact HBAO and the reflections",
};
static const uint32_t target_post_counts[TARGET_POST_COUNT] = {1u, 3u, 3u, 4u, 4u, 5u, 5u};

/* Daylight with the sun's shadow on (or the kaiju's share, `kaiju`), a glowing cube against the lit one on the slab
   (where the occlusion darkens, so that the contact HBAO's kept emission counts), and `kind`'s posts. */
static void target_scene(const SmokeWindow *smoke, bool kaiju, TargetPost kind, Scene *scene) {
    day_scene(smoke, !kaiju, kaiju, scene);
    BTBHGPUSceneGeometryBatch glow = cube_batch(smoke);
    glow.emission_red = 255u;
    glow.emission_green = 120u;
    glow.emission_blue = 40u;
    glow.emission_alpha = 255u;
    glow.emission_energy = 1.5f;
    /* (An opaque unlit cube with an emission too: the contact HBAO keeps an unlit surface's emission as a lit one's.) */
    BTBHGPUSceneGeometryBatch unlit = cube_batch(smoke);
    unlit.unlit_enabled = 1u;
    unlit.emission_red = 60u;
    unlit.emission_green = 140u;
    unlit.emission_blue = 255u;
    unlit.emission_alpha = 255u;
    unlit.emission_energy = 1.0f;
    /* (Review 1, N5: a lit glass cube, which the transparent pass draws into the colour target alone, over the
       opaque pass's targets.) */
    BTBHGPUSceneGeometryBatch glass = cube_batch(smoke);
    glass.transparency_enabled = 1u;
    glass.albedo_alpha = 140u;
    glass.spot_shadow_visible = 0u;
    if (kaiju) {
        scene_add(scene, glow, 0.0f, 0.4f, 1.0f, 0.8f, 0.8f, 0.8f, white);
        scene_add(scene, unlit, -0.9f, 0.3f, 1.3f, 0.6f, 0.6f, 0.6f, grey);
        scene_add(scene, glass, -0.3f, 0.5f, 0.2f, 0.6f, 0.6f, 0.6f, gold);
    } else {
        scene_add(scene, glow, -1.0f, 0.3f, -0.4f, 0.6f, 0.6f, 0.6f, white);
        scene_add(scene, unlit, -3.6f, 0.4f, 0.6f, 0.8f, 0.8f, 0.8f, grey);
        scene_add(scene, glass, -2.8f, 0.6f, -0.2f, 0.7f, 0.7f, 0.7f, gold);
    }
    if (kind == TARGET_POST_CONTACT || kind == TARGET_POST_CONTACT_DEBUG || kind == TARGET_POST_CONTACT_SSR) {
        hbao_on(&scene->post);
        scene->post.ssao_contact = 1u;
        scene->post.ssao_radius = 1.5f;
        scene->post.ssao_intensity = 2.0f;
        scene->post.ssao_debug_view = kind == TARGET_POST_CONTACT_DEBUG ? 1u : 0u;
    } else if (kind == TARGET_POST_HBAO) {
        hbao_on(&scene->post);
    } else if (kind == TARGET_POST_SSAO) {
        ssao_on(&scene->post);
    }
    if (kind == TARGET_POST_SSR || kind == TARGET_POST_CONTACT_SSR) {
        scene->post.ssr_intensity = 1.0f;
        scene->post.ssr_max_roughness = 0.5f;
        scene->post.ssr_max_distance = 20.0f;
        scene->post.ssr_thickness = 0.6f;
    }
}

/* A frame's picture and the window's opaque target count after it. */
static uint8_t *target_picture(SmokeWindow *smoke, const Scene *scene, Tier tier, uint32_t *count) {
    uint8_t *pixels = picture(smoke, scene, tier);
    *count = btbh_gpu_window_scene_opaque_target_count(smoke->window);
    return pixels;
}

static BTBHGPUResult present_scene(SmokeWindow *smoke, const Scene *scene, Tier tier, BTBHGPUSceneReport *report);
static BTBHGPUResult present_scene_at(SmokeWindow *smoke, const Scene *scene, Tier tier, uint32_t width,
    uint32_t height, BTBHGPUTexture *frame, BTBHGPUSceneReport *report);
static BTBHGPUResult present_views(SmokeWindow *smoke, const Scene *scene, Tier tier);

/* Review 1 (N5): a window frame's pixels (its copy in smoke->frame, the window's size: a present, or with `views` a
   present of two views) and the window's opaque target count after it. */
static uint8_t *target_window_frame(SmokeWindow *smoke, const Scene *scene, Tier tier, bool views, uint32_t *count) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = views ? present_views(smoke, scene, tier) : present_scene(smoke, scene, tier, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "target sets, a window frame: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    *count = btbh_gpu_window_scene_opaque_target_count(smoke->window);
    return read_texture(smoke->window, smoke->frame);
}

/* Two window frames (target_window_frame's), to the byte. */
static void expect_same_frame(const char *what, const uint8_t *a, const uint8_t *b) {
    const size_t texels = (size_t)WINDOW_WIDTH * WINDOW_HEIGHT;
    uint32_t differ = 0u;
    for (size_t index = 0u; index < texels; ++index) {
        differ += memcmp(a + index * 4u, b + index * 4u, 4u) != 0 ? 1u : 0u;
    }
    if (differ != 0u) {
        printf("%s: NOT the same bytes (%u texels)\n", what, differ);
        (void)fflush(stdout);
    }
    assert(differ == 0u);
    printf("%s: the same bytes\n", what);
    (void)fflush(stdout);
}

/* Review 1 (N5): one target-set frame, its targets alone (the others poisoned) against all of them, to the byte: a
   render into a target, or (`window`) a present, or (`views`) a present of two views. Its counts in `set_count` and
   `all_count`. */
static void check_target_frame(SmokeWindow *smoke, const Scene *scene, Tier tier, bool window, bool views,
    const char *what, uint32_t *set_count, uint32_t *all_count) {
    set_env("BTBH_GPU_SCENE_READ_TARGETS", "0");
    uint8_t *all = window ? target_window_frame(smoke, scene, tier, views, all_count)
                          : target_picture(smoke, scene, tier, all_count);
    set_env("BTBH_GPU_SCENE_READ_TARGETS", NULL);
    btbh_gpu_window_scene_set_target_poison(smoke->window, 1u);
    uint8_t *set = window ? target_window_frame(smoke, scene, tier, views, set_count)
                          : target_picture(smoke, scene, tier, set_count);
    btbh_gpu_window_scene_set_target_poison(smoke->window, 0u);
    char said[224];
    (void)snprintf(said, sizeof(said), "%s: %u targets (poisoned) against %u", what, *set_count, *all_count);
    if (window) {
        expect_same_frame(said, set, all);
    } else {
        expect_same(said, set, all);
    }
    free(all);
    free(set);
}

/* Each frame with the posts' targets alone (those it leaves out poisoned first) against the frame with all of them
   (BTBH_GPU_SCENE_READ_TARGETS=0), to the byte, in each tier; the target counts; the contact HBAO not idle; the switch's
   values. On a window of its own. */
static void check_target_sets(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "BTBH mid tier smoke: the target sets");
    uint32_t frames = 0u;
    for (uint32_t tier = TIER_FULL; tier <= TIER_LAMPS; ++tier) {
        for (uint32_t kaiju = 0u; kaiju < 2u; ++kaiju) {
            for (uint32_t kind = 0u; kind < TARGET_POST_COUNT; ++kind) {
                Scene scene;
                target_scene(&smoke, kaiju != 0u, (TargetPost)kind, &scene);
                uint32_t all_count = 0u;
                uint32_t set_count = 0u;
                set_env("BTBH_GPU_SCENE_READ_TARGETS", "0");
                uint8_t *all = target_picture(&smoke, &scene, (Tier)tier, &all_count);
                set_env("BTBH_GPU_SCENE_READ_TARGETS", NULL);
                btbh_gpu_window_scene_set_target_poison(smoke.window, 1u);
                uint8_t *set = target_picture(&smoke, &scene, (Tier)tier, &set_count);
                btbh_gpu_window_scene_set_target_poison(smoke.window, 0u);
                char what[160];
                (void)snprintf(what, sizeof(what), "target sets, %s, %s, %s: %u targets (poisoned) against %u",
                    tier_name((Tier)tier), kaiju != 0u ? "the kaiju's share" : "the sun's shadow",
                    target_post_names[kind], set_count, all_count);
                expect_same(what, set, all);
                assert(set_count == target_post_counts[kind]);
                assert(all_count == (kind == TARGET_POST_NONE ? 1u : 5u));
                if (tier == TIER_LEAN && kind == TARGET_POST_CONTACT) {
                    char name[64];
                    (void)snprintf(name, sizeof(name), "targets-contact-%s", kaiju != 0u ? "kaiju" : "sun");
                    dump(name, set);
                }
                free(all);
                free(set);
                frames += 2u;
            }
        }
    }
    /* Review 1 (N5): the same in a present and a present of two views (the contact HBAO and its mode 1), and with the
       reflections at half resolution (alone and with the contact HBAO: every target), in both tiers. */
    uint32_t more = 0u;
    for (uint32_t tier = TIER_FULL; tier <= TIER_LEAN; ++tier) {
        for (uint32_t kaiju = 0u; kaiju < 2u; ++kaiju) {
            static const TargetPost window_kinds[2] = {TARGET_POST_CONTACT, TARGET_POST_HBAO};
            for (uint32_t index = 0u; index < 2u; ++index) {
                for (uint32_t views = 0u; views < 2u; ++views) {
                    Scene scene;
                    target_scene(&smoke, kaiju != 0u, window_kinds[index], &scene);
                    char what[160];
                    (void)snprintf(what, sizeof(what), "target sets, %s, %s, %s, %s", tier_name((Tier)tier),
                        kaiju != 0u ? "the kaiju's share" : "the sun's shadow", target_post_names[window_kinds[index]],
                        views != 0u ? "two views" : "a present");
                    uint32_t set_count = 0u;
                    uint32_t all_count = 0u;
                    check_target_frame(&smoke, &scene, (Tier)tier, true, views != 0u, what, &set_count, &all_count);
                    assert(set_count == target_post_counts[window_kinds[index]] && all_count == 5u);
                    more += 2u;
                }
            }
            static const TargetPost half_kinds[2] = {TARGET_POST_SSR, TARGET_POST_CONTACT_SSR};
            for (uint32_t index = 0u; index < 2u; ++index) {
                Scene scene;
                target_scene(&smoke, kaiju != 0u, half_kinds[index], &scene);
                scene.post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION;
                char what[160];
                (void)snprintf(what, sizeof(what), "target sets, %s, %s, %s at half resolution", tier_name((Tier)tier),
                    kaiju != 0u ? "the kaiju's share" : "the sun's shadow", target_post_names[half_kinds[index]]);
                uint32_t set_count = 0u;
                uint32_t all_count = 0u;
                check_target_frame(&smoke, &scene, (Tier)tier, false, false, what, &set_count, &all_count);
                assert(set_count == 5u && all_count == 5u);
                more += 2u;
            }
        }
    }
    printf("target sets: %u frames more (presents, two views, the reflections at half resolution)\n", more);
    /* The contact HBAO darkens the frame: its picture apart from the one without AO. */
    for (uint32_t tier = TIER_FULL; tier <= TIER_LEAN; ++tier) {
        Scene plain;
        Scene contact;
        target_scene(&smoke, false, TARGET_POST_NONE, &plain);
        target_scene(&smoke, false, TARGET_POST_CONTACT, &contact);
        uint8_t *without = picture(&smoke, &plain, (Tier)tier);
        uint8_t *with = picture(&smoke, &contact, (Tier)tier);
        char what[96];
        (void)snprintf(what, sizeof(what), "target sets, %s: the contact HBAO against no AO", tier_name((Tier)tier));
        expect_apart(what, with, without, 100u);
        free(without);
        free(with);
    }
    /* The switch: "0" (with CR LF too) all the targets, "1" and another value the set. */
    static const struct {
        const char *value;
        uint32_t count;
    } values[5] = {{"0", 5u}, {"0\r\n", 5u}, {"1", 3u}, {"yes", 3u}, {NULL, 3u}};
    Scene contact;
    target_scene(&smoke, false, TARGET_POST_CONTACT, &contact);
    for (uint32_t index = 0u; index < 5u; ++index) {
        set_env("BTBH_GPU_SCENE_READ_TARGETS", values[index].value);
        uint32_t count = 0u;
        uint8_t *pixels = target_picture(&smoke, &contact, TIER_LEAN, &count);
        printf("target sets: BTBH_GPU_SCENE_READ_TARGETS=%s: %u colour targets\n",
            values[index].value == NULL ? "(unset)" : (strcmp(values[index].value, "0") == 0 ? "0" :
                (values[index].value[0] == '0' ? "0 with CR LF" : values[index].value)),
            count);
        assert(count == values[index].count);
        free(pixels);
    }
    set_env("BTBH_GPU_SCENE_READ_TARGETS", NULL);
    printf("target sets: %u frames, each set to the byte against all the targets\n", frames);
    (void)fflush(stdout);
    close_window(&smoke);
}

/* Be The Bullet Hell v2's phone_high_night (0.36.0's gate A, 13 pixels a level apart): the SH ambient's reflection,
   which the frames above leave at 0 (no ibl_enabled, so the ambient specular light is 0 x the scattering). target_scene
   with it (a night sky's nine coefficients, brighter by `view`), a metal slab, a dark glossy wall and a metal cube, the
   camera moved a little by `view`, under one of four lights: the sun's shadow (production_model.frag, _lean), no
   shadow (the _unshadowed files), the kaiju's share with its ambient share at 0 (the spot's files, their keep exactly
   1) and at 0.5 (their keep below 1). */
#define REFLECTION_WIDTH 1280u
#define REFLECTION_HEIGHT 720u

typedef enum ReflectionLight {
    REFLECTION_SUN = 0,
    REFLECTION_UNSHADOWED = 1,
    REFLECTION_KAIJU = 2,
    REFLECTION_KAIJU_SHARE = 3,
    REFLECTION_LIGHT_COUNT = 4
} ReflectionLight;

static const char *const reflection_light_names[REFLECTION_LIGHT_COUNT] = {
    "the sun's shadow", "no shadow", "the kaiju's share", "the kaiju's share, its ambient share at 0.5",
};

static void reflection_scene(const SmokeWindow *smoke, ReflectionLight light, TargetPost kind, uint32_t view,
    Scene *scene) {
    static const float sky[9][3] = {
        {0.30f, 0.34f, 0.48f}, {0.10f, 0.12f, 0.20f}, {0.06f, 0.05f, 0.03f}, {-0.04f, -0.03f, 0.02f},
        {0.02f, 0.02f, 0.03f}, {-0.01f, 0.0f, 0.02f}, {0.03f, 0.03f, 0.04f}, {0.0f, -0.01f, 0.01f},
        {0.01f, 0.01f, 0.02f},
    };
    static const float dark[4] = {0.12f, 0.13f, 0.15f, 1.0f};
    const bool kaiju = light == REFLECTION_KAIJU || light == REFLECTION_KAIJU_SHARE;
    target_scene(smoke, kaiju, kind, scene);
    if (light == REFLECTION_UNSHADOWED) {
        scene->lighting.directional_shadow_enabled = 0u;
    }
    if (light == REFLECTION_KAIJU_SHARE) {
        scene->lighting.spot_occluder_ambient_share = 0.5f;
    }
    scene->lighting.ibl_enabled = 1u;
    for (uint32_t coefficient = 0u; coefficient < 9u; ++coefficient) {
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            scene->lighting.irradiance_sh[coefficient * 3u + channel] =
                sky[coefficient][channel] * (1.0f + 0.15f * (float)view);
        }
    }
    /* (The slab metal: the reflection its light, the diffuse little.) */
    scene->batches[0].metalness = 1.0f;
    scene->batches[0].roughness = 0.35f;
    BTBHGPUSceneGeometryBatch wall = cube_batch(smoke);
    wall.roughness = 0.25f;
    wall.spot_shadow_visible = 0u;
    BTBHGPUSceneGeometryBatch metal = cube_batch(smoke);
    metal.roughness = 0.3f;
    metal.metalness = 1.0f;
    const float shift = (float)view;
    if (kaiju) {
        scene_add(scene, wall, 0.5f, 1.2f, -1.6f, 5.0f, 2.4f, 0.3f, dark);
        scene_add(scene, metal, 1.6f, 0.4f, 1.8f, 0.8f, 0.8f, 0.8f, white);
        const float eye[3] = {-3.5f + 0.11f * shift, 7.0f - 0.07f * shift, 4.0f + 0.05f * shift};
        const float centre[3] = {0.4f, 0.0f, 0.8f};
        scene->camera = look_at(eye, centre, 0.75f, NULL);
    } else {
        scene_add(scene, wall, -2.6f, 1.2f, -3.2f, 5.0f, 2.4f, 0.3f, dark);
        scene_add(scene, metal, -4.2f, 0.4f, -1.6f, 0.8f, 0.8f, 0.8f, white);
        const float eye[3] = {-2.4f + 0.11f * shift, 6.0f - 0.07f * shift, 2.2f + 0.05f * shift};
        const float centre[3] = {-2.6f, 0.0f, -1.0f};
        scene->camera = look_at(eye, centre, 0.7f, NULL);
    }
}

/* A present's scene colour target (before the tone map: the opaque pass's arithmetic as written, RGBA16F) read back
   through `transfer`, its texel size in `texel` and the window's opaque target count after it in `count`. */
static uint8_t *scene_colour_bytes(SmokeWindow *smoke, const Scene *scene, Tier tier, BTBHGPUTexture *frame,
    SDL_GPUTransferBuffer *transfer, uint32_t *texel, uint32_t *count) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = present_scene_at(smoke, scene, tier, REFLECTION_WIDTH, REFLECTION_HEIGHT, frame,
        &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "target sets, the reflection: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    *count = btbh_gpu_window_scene_opaque_target_count(smoke->window);
    SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTexture *texture = btbh_gpu_window_scene_color_texture(smoke->window, &format);
    assert(texture != NULL);
    *texel = SDL_GPUTextureFormatTexelBlockSize(format);
    assert(*texel == 8u);
    return read_gpu_texture_through(smoke->window, texture, REFLECTION_WIDTH, REFLECTION_HEIGHT, *texel, transfer);
}

/* With BTBH_MID_TIER_SMOKE_DUMP, a scene colour read-back's bytes as they are (REFLECTION_WIDTH x REFLECTION_HEIGHT
   texels of `texel` bytes, RGBA16F) in <name>.half, for comparing builds' frames. */
static void dump_scene_colour(const char *name, const uint8_t *bytes, uint32_t texel) {
    const char *directory = SDL_getenv("BTBH_MID_TIER_SMOKE_DUMP");
    if (directory == NULL || directory[0] == '\0') {
        return;
    }
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s.half", directory, name);
    FILE *file = fopen(path, "wb");
    assert(file != NULL);
    const size_t size = (size_t)REFLECTION_WIDTH * REFLECTION_HEIGHT * texel;
    assert(fwrite(bytes, 1u, size, file) == size);
    (void)fclose(file);
}

/* The texels of two scene colour read-backs (RGBA16F) that differ, and the largest difference of a channel in units in
   the last place (the halves' bit patterns apart; 0xFFFF for a sign apart). */
static uint32_t scene_colour_apart(const uint8_t *a, const uint8_t *b, uint32_t texel, uint32_t *largest) {
    assert(texel == 8u);
    uint32_t differ = 0u;
    *largest = 0u;
    for (size_t at = 0u; at < (size_t)REFLECTION_WIDTH * REFLECTION_HEIGHT; ++at) {
        if (memcmp(a + at * texel, b + at * texel, texel) == 0) {
            continue;
        }
        differ += 1u;
        for (uint32_t channel = 0u; channel < 4u; ++channel) {
            uint16_t x = 0u;
            uint16_t y = 0u;
            memcpy(&x, a + at * texel + channel * 2u, 2u);
            memcpy(&y, b + at * texel + channel * 2u, 2u);
            const uint32_t ulps = ((x ^ y) & 0x8000u) != 0u ? 0xFFFFu : (uint32_t)abs((int)x - (int)y);
            *largest = ulps > *largest ? ulps : *largest;
        }
    }
    return differ;
}

/* v2's phone_high_night: with the SH ambient's reflection, each set's present (the targets it leaves out poisoned)
   against all the targets' (BTBH_GPU_SCENE_READ_TARGETS=0), the scene colour target compared texel by texel, in each
   tier, under each light, four views a frame kind: to the byte, but the contact set's frames under the kaiju's share
   with its ambient share at 0.5 (the spot's files, the full ones and _lean_spot_targets), within two units in the last
   place of a few texels (the CHANGELOG's Known line; their count said). Before the fix the contact set's _lean,
   _lean_unshadowed and _unshadowed frames were apart too (dozens of texels a view): that pipeline has no
   ambient_specular target, so the driver fused the reflection's radiance x single_scattering into the ambient light's
   sum, where the other sets fuse the diffuse light's product (production_model.frag.hlsl's btbh_unfused_product keeps
   the reflection's rounded in those files). A pair apart is drawn again, up to REFLECTION_TRIES times
   REFLECTION_PAUSE_MS apart, and counts as apart only when every try is: on the RTX 3070 Ti (driver 621.14) a
   pipeline's frame, drawn again with the same calls, is now and then a unit in the last place apart in a few texels
   for a second or so, in the plain files and the twins, with the sets and with every target (0.14.2's Known, and
   0.36.0's); the fused product was apart on every try. Its read-backs go through one transfer buffer: one made and released for each grew the process
   by its 7 MB a read-back (5 GB over the check). On a window of its own. */
#define REFLECTION_TRIES 16u
#define REFLECTION_PAUSE_MS 200u

/* A pair: the frame with all the targets (in `all`) and the set's (in `set`), its count asserted. */
static void reflection_pair(SmokeWindow *smoke, const Scene *scene, Tier tier, TargetPost kind, BTBHGPUTexture *frame,
    SDL_GPUTransferBuffer *transfer, uint8_t **all, uint8_t **set, uint32_t *texel, uint32_t *set_count) {
    uint32_t all_count = 0u;
    set_env("BTBH_GPU_SCENE_READ_TARGETS", "0");
    *all = scene_colour_bytes(smoke, scene, tier, frame, transfer, texel, &all_count);
    set_env("BTBH_GPU_SCENE_READ_TARGETS", NULL);
    btbh_gpu_window_scene_set_target_poison(smoke->window, 1u);
    *set = scene_colour_bytes(smoke, scene, tier, frame, transfer, texel, set_count);
    btbh_gpu_window_scene_set_target_poison(smoke->window, 0u);
    assert(*set_count == target_post_counts[kind]);
    assert(all_count == (kind == TARGET_POST_NONE ? 1u : 5u));
}

static void check_target_set_reflection(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "BTBH mid tier smoke: the target sets with the SH reflection");
    BTBHGPUTextureReport texture_report;
    BTBHGPUTexture *frame = btbh_gpu_window_render_target_create(smoke.window, REFLECTION_WIDTH, REFLECTION_HEIGHT,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(frame != NULL);
    SDL_GPUTransferBuffer *transfer = download_buffer(smoke.window, REFLECTION_WIDTH * REFLECTION_HEIGHT * 8u);
    static const TargetPost kinds[4] = {TARGET_POST_NONE, TARGET_POST_CONTACT, TARGET_POST_HBAO, TARGET_POST_SSAO};
    uint32_t frames = 0u;
    uint32_t unexpected = 0u;
    uint32_t known_frames = 0u;
    uint32_t known_texels = 0u;
    uint32_t known_largest = 0u;
    uint32_t tried_again = 0u;
    for (uint32_t tier = TIER_FULL; tier <= TIER_LAMPS; ++tier) {
        for (uint32_t light = 0u; light < REFLECTION_LIGHT_COUNT; ++light) {
            for (uint32_t index = 0u; index < 4u; ++index) {
                const bool known = light == REFLECTION_KAIJU_SHARE && kinds[index] == TARGET_POST_CONTACT;
                for (uint32_t view = 0u; view < 4u; ++view) {
                    Scene scene;
                    reflection_scene(&smoke, (ReflectionLight)light, kinds[index], view, &scene);
                    uint32_t texel = 0u;
                    uint32_t set_count = 0u;
                    uint8_t *all = NULL;
                    uint8_t *set = NULL;
                    uint32_t largest = 0u;
                    uint32_t differ = 0u;
                    uint32_t tries = 0u;
                    for (;;) {
                        reflection_pair(&smoke, &scene, (Tier)tier, kinds[index], frame, transfer, &all, &set, &texel,
                            &set_count);
                        differ = scene_colour_apart(all, set, texel, &largest);
                        tries += 1u;
                        if (differ == 0u || known || tries == REFLECTION_TRIES) {
                            break;
                        }
                        free(all);
                        free(set);
                        SDL_Delay(REFLECTION_PAUSE_MS);
                    }
                    if (differ != 0u && !known) {
                        printf("target sets, the reflection, %s, %s, %s, view %u: %u targets against 5, NOT the "
                               "same bytes in %u tries (%u texels of the scene colour, up to %u units in the last "
                               "place)\n",
                            tier_name((Tier)tier), reflection_light_names[light], target_post_names[kinds[index]],
                            view, set_count, tries, differ, largest);
                        (void)fflush(stdout);
                    } else if (tries > 1u) {
                        printf("target sets, the reflection, %s, %s, %s, view %u: the same bytes on try %u\n",
                            tier_name((Tier)tier), reflection_light_names[light], target_post_names[kinds[index]],
                            view, tries);
                        (void)fflush(stdout);
                        tried_again += 1u;
                    }
                    unexpected += known ? 0u : differ;
                    if (known) {
                        known_frames += 2u;
                        known_texels += differ;
                        known_largest = largest > known_largest ? largest : known_largest;
                    }
                    char name[96];
                    (void)snprintf(name, sizeof(name), "reflection-%u-%u-%u-%u-all", tier, light, index, view);
                    dump_scene_colour(name, all, texel);
                    (void)snprintf(name, sizeof(name), "reflection-%u-%u-%u-%u-set", tier, light, index, view);
                    dump_scene_colour(name, set, texel);
                    free(all);
                    free(set);
                    frames += 2u;
                }
            }
        }
    }
    printf("target sets, the reflection: %u frames, %u x %u texels of the scene colour each, %u texels apart where "
           "they should be the same bytes (%u pairs the same on a later try); %u frames (the contact set under the "
           "kaiju's ambient share) %u texels apart, up to %u unit in the last place\n",
        frames, REFLECTION_WIDTH, REFLECTION_HEIGHT, unexpected, tried_again, known_frames, known_texels,
        known_largest);
    (void)fflush(stdout);
    assert(unexpected == 0u);
    /* (The Known line: a unit or two in the last place, in fewer than one texel in ten thousand.) */
    assert(known_largest <= 2u);
    assert((uint64_t)known_texels * 10000u <= (uint64_t)(known_frames / 2u) * REFLECTION_WIDTH * REFLECTION_HEIGHT);
    SDL_ReleaseGPUTransferBuffer(smoke.window->device->gpu, transfer);
    btbh_gpu_texture_destroy(frame);
    close_window(&smoke);
}

/* ------------------------------------------------------------------------------------ phase 1a: the lamps */

/* The caps first: their line is said once a process. A seventeenth lamp and point light, each alone where it shines
   (the sixteen before it far off): drawn by the full shaders, not by the twins. */
static void twins_always(bool always);

static void check_caps(SmokeWindow *smoke) {
    Scene seventeen;
    night_scene(smoke, 0u, 0u, &seventeen);
    BTBHGPUSceneLighting *lighting = &seventeen.lighting;
    lighting->lamp_count = 17u;
    lighting->point_light_count = 17u;
    for (uint32_t index = 0u; index < 17u; ++index) {
        const bool last = index == 16u;
        lighting->lamp_position_reach[index][0] = last ? -2.6f : 40.0f + (float)index;
        lighting->lamp_position_reach[index][1] = 1.0f;
        lighting->lamp_position_reach[index][2] = last ? -1.6f : 40.0f;
        lighting->lamp_position_reach[index][3] = 2.5f;
        lighting->lamp_color_energy[index][0] = 1.0f;
        lighting->lamp_color_energy[index][1] = 0.8f;
        lighting->lamp_color_energy[index][2] = 0.5f;
        lighting->lamp_color_energy[index][3] = 3.0f;
        float *p = lighting->point_lights[index];
        p[0] = last ? -3.6f : 40.0f + (float)index;
        p[1] = 0.5f;
        p[2] = last ? 0.6f : -40.0f;
        p[3] = 2.0f;
        p[4] = 0.3f;
        p[5] = 0.6f;
        p[6] = 1.0f;
        p[7] = 2.0f;
    }
    Scene sixteen = seventeen;
    sixteen.lighting.lamp_count = 16u;
    sixteen.lighting.point_light_count = 16u;
    /* (RFC 0033 phase 1a, the 0.38.0 review's N1: the first sixteen of each dark, the seventeenth lit: with the switch
       unset a frame judged unlit, drawn with the plain file; the line is for it too.) */
    Scene hidden = seventeen;
    for (uint32_t index = 0u; index < 16u; ++index) {
        hidden.lighting.lamp_color_energy[index][3] = 0.0f;
        hidden.lighting.point_lights[index][7] = 0.0f;
    }
    uint8_t *full_17 = picture(smoke, &seventeen, TIER_FULL);
    uint8_t *full_16 = picture(smoke, &sixteen, TIER_FULL);
    twins_always(false);
    Capture capture = capture_begin();
    uint8_t *hidden_bit = picture(smoke, &hidden, TIER_LAMPS);
    char *said_hidden = capture_end(&capture);
    uint8_t *hidden_lean = picture(smoke, &hidden, TIER_LEAN);
    twins_always(true);
    capture = capture_begin();
    uint8_t *twin_17 = picture(smoke, &seventeen, TIER_LAMPS);
    uint8_t *twin_17_again = picture(smoke, &seventeen, TIER_LAMPS);
    char *said = capture_end(&capture);
    uint8_t *twin_16 = picture(smoke, &sixteen, TIER_LAMPS);
    /* (RFC 0033 phases 2 and 3, the 0.39.0 review's N1: the same frame drawn by the twin, the switch at 0. The host's
       light table caps first and drops the dark ones after, so it holds none of the seventeenth: the twin lights
       nothing, as the plain file and as the same lights at sixteen of each. A table that dropped first and capped
       after would hold the seventeenth and light it.) */
    Scene hidden_16 = hidden;
    hidden_16.lighting.lamp_count = 16u;
    hidden_16.lighting.point_light_count = 16u;
    uint8_t *hidden_twin = picture(smoke, &hidden, TIER_LAMPS);
    uint8_t *hidden_twin_16 = picture(smoke, &hidden_16, TIER_LAMPS);
    dump("caps-full-17", full_17);
    dump("caps-twin-17", twin_17);
    expect_apart("the caps: the full shaders' seventeenth lamp and point light", full_17, full_16, 200u);
    expect_same("the caps: the twin with seventeen of each against sixteen", twin_17, twin_16);
    expect_same("the caps: the twin with seventeen of each, again", twin_17_again, twin_16);
    expect_same("the caps: sixteen dark, the seventeenth lit, the switch unset: the plain file's frame", hidden_bit,
        hidden_lean);
    expect_same("the caps: sixteen dark, the seventeenth lit, the twin: as sixteen dark", hidden_twin, hidden_twin_16);
    expect_same_across_files("the caps: sixteen dark, the seventeenth lit, the twin: the plain file's frame",
        hidden_twin, hidden_lean);
    const char *const line = "BTBH_GPU_SCENE_POST_LEAN_LAMPS: a lean frame's lighting has";
    const uint32_t lines_hidden = count_lines_with(said_hidden, line);
    const uint32_t lines = count_lines_with(said, line);
    printf("the caps: the line said %u time(s) by the frame with sixteen dark (the plain file), %u time(s) by two lit "
           "frames after it\n", lines_hidden, lines);
    assert(lines_hidden == 1u && lines == 0u);
    assert(strstr(said_hidden, "has 17 lamps and 17 point lights; the lean files' lamp twins draw the first 16 lamps "
        "and 16 point lights") != NULL);
    SDL_free(said_hidden);
    SDL_free(said);
    free(hidden_bit);
    free(hidden_lean);
    free(hidden_twin);
    free(hidden_twin_16);
    free(full_17);
    free(full_16);
    free(twin_17);
    free(twin_17_again);
    free(twin_16);
}

/* The lamps at night: the twin against the full shaders; the plain lean file draws none of them. */
static void check_lamps(SmokeWindow *smoke) {
    Scene night;
    Scene dark;
    night_scene(smoke, 12u, 6u, &night);
    night_scene(smoke, 0u, 0u, &dark);
    uint8_t *full = picture(smoke, &night, TIER_FULL);
    uint8_t *twin = picture(smoke, &night, TIER_LAMPS);
    uint8_t *plain = picture(smoke, &night, TIER_LEAN);
    uint8_t *plain_dark = picture(smoke, &dark, TIER_LEAN);
    dump("night-full", full);
    dump("night-twin", twin);
    dump("night-plain", plain);
    dump("night-dark", plain_dark);
    expect_apart("night: the lamps and point lights the twin draws", twin, plain_dark, 2000u);
    expect_close("night: _lean_unshadowed_lamps against the full shaders", twin, full, LAMP_LEVELS);
    expect_same("night: _lean_unshadowed (no bit) against the frame without lamps", plain, plain_dark);
    /* The point lights alone on the unlit cube (the lamps' reach ends short of it): brighter with the twin. */
    Scene points_only;
    night_scene(smoke, 0u, 6u, &points_only);
    uint8_t *points_full = picture(smoke, &points_only, TIER_FULL);
    uint8_t *points_twin = picture(smoke, &points_only, TIER_LAMPS);
    expect_apart("night: the point lights alone", points_twin, plain_dark, 500u);
    expect_close("night: the point lights alone against the full shaders", points_twin, points_full, LAMP_LEVELS);
    /* The sun's shadow on (_lean_lamps) and the kaiju's share (_lean_spot_lamps), at night: the lamps there too. */
    Scene with_sun = night;
    sun_shadow(&with_sun.lighting);
    Scene dark_sun = dark;
    sun_shadow(&dark_sun.lighting);
    uint8_t *sun_full = picture(smoke, &with_sun, TIER_FULL);
    uint8_t *sun_twin = picture(smoke, &with_sun, TIER_LAMPS);
    uint8_t *sun_dark = picture(smoke, &dark_sun, TIER_LEAN);
    expect_apart("night, the sun's shadow on: _lean_lamps's lamps", sun_twin, sun_dark, 2000u);
    expect_close("night, the sun's shadow on: _lean_lamps against the full shaders", sun_twin, sun_full, LAMP_LEVELS);
    Scene with_kaiju = night;
    const float middle[3] = {-2.0f, 0.7f, -1.0f};
    kaiju_spot(&with_kaiju.lighting, middle, 0.8f);
    Scene dark_kaiju = dark;
    kaiju_spot(&dark_kaiju.lighting, middle, 0.8f);
    uint8_t *kaiju_twin = picture(smoke, &with_kaiju, TIER_LAMPS);
    uint8_t *kaiju_dark = picture(smoke, &dark_kaiju, TIER_LEAN);
    uint8_t *kaiju_full = picture(smoke, &with_kaiju, TIER_FULL);
    expect_apart("night, the kaiju's share: _lean_spot_lamps's lamps", kaiju_twin, kaiju_dark, 2000u);
    expect_close("night, the kaiju's share: _lean_spot_lamps against the full shaders", kaiju_twin, kaiju_full,
        LAMP_LEVELS);
    free(full);
    free(twin);
    free(plain);
    free(plain_dark);
    free(points_full);
    free(points_twin);
    free(sun_full);
    free(sun_twin);
    free(sun_dark);
    free(kaiju_twin);
    free(kaiju_dark);
    free(kaiju_full);
}

/* A run (what BTBH_GPU_SCENE_RUNS=verify checks: a draw that continues the one before it): the night with a second
   unlit cube right after the first, the same batch, drawn by the twin and by the full shaders. */
static void check_runs(SmokeWindow *smoke) {
    Scene night;
    night_scene(smoke, 12u, 6u, &night);
    (void)scene_add(&night, night.batches[night.count - 1u], -3.4f, 0.3f, -0.9f, 0.6f, 0.6f, 0.6f, grey);
    uint8_t *full = picture(smoke, &night, TIER_FULL);
    uint8_t *twin = picture(smoke, &night, TIER_LAMPS);
    expect_close("night, a run of two unlit cubes: the twin against the full shaders", twin, full, LAMP_LEVELS);
    free(full);
    free(twin);
}

/* ------------------------------------------------------------------------------------ RFC 0033 phases 2 and 3 */

/* RFC 0033 phases 2 and 3 (since 0.39.0) redraw the twins' light (the bodies from the host's tables, the lights before
   the sun's taps), its picture within 1 level at 99.9 % of the texels and COST_LEVELS at the most (8-bit). */
#define COST_LEVELS 3
#define COST_OVER_ONE ((PICTURE_SIZE * PICTURE_SIZE) / 1000u)

/* Texels where a channel differs by more than 1 level. */
static uint32_t over_one(const uint8_t *a, const uint8_t *b) {
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        bool over = false;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            over = over || abs((int)a[index * 4u + channel] - (int)b[index * 4u + channel]) > 1;
        }
        count += over ? 1u : 0u;
    }
    return count;
}

static void expect_cost_contract(const char *what, const uint8_t *a, const uint8_t *b) {
    const Difference d = difference(a, b);
    const uint32_t over = over_one(a, b);
    printf("%s: largest %d, mean %.5f levels, %u texels differ, %u by more than 1 (at most %d levels; %u texels)\n",
        what, d.largest, d.mean, d.texels, over, COST_LEVELS, COST_OVER_ONE);
    (void)fflush(stdout);
    assert(d.largest <= COST_LEVELS && over <= COST_OVER_ONE);
}

/* The same contract on two window frames (WINDOW_WIDTH x WINDOW_HEIGHT); the texels apart returned. */
static uint32_t expect_cost_contract_frame(const char *what, const uint8_t *a, const uint8_t *b) {
    const uint32_t texels = WINDOW_WIDTH * WINDOW_HEIGHT;
    int largest = 0;
    uint32_t differ = 0u;
    uint32_t over = 0u;
    for (uint32_t index = 0u; index < texels; ++index) {
        int texel_largest = 0;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const int d = abs((int)a[index * 4u + channel] - (int)b[index * 4u + channel]);
            texel_largest = d > texel_largest ? d : texel_largest;
        }
        largest = texel_largest > largest ? texel_largest : largest;
        differ += texel_largest != 0 ? 1u : 0u;
        over += texel_largest > 1 ? 1u : 0u;
    }
    printf("%s: largest %d, %u texels differ, %u by more than 1 (at most %d levels; %u texels)\n", what, largest,
        differ, over, COST_LEVELS, texels / 1000u);
    (void)fflush(stdout);
    assert(largest <= COST_LEVELS && over <= texels / 1000u);
    return differ;
}

/* Window frame texels apart. */
static uint32_t frame_apart(const uint8_t *a, const uint8_t *b) {
    uint32_t apart = 0u;
    for (size_t index = 0u; index < (size_t)WINDOW_WIDTH * WINDOW_HEIGHT; ++index) {
        apart += memcmp(a + index * 4u, b + index * 4u, 3u) != 0 ? 1u : 0u;
    }
    return apart;
}

/* A 16 x 16 pixel-art albedo, each texel its own shade (nearest, no mips), so that an unlit batch's relief (its
   albedo's slopes, a negative normal scale) tilts its normal at every texel. */
static BTBHGPUTexture *create_relief_texture(BTBHGPUWindow *window) {
    uint8_t texels[16u * 16u * 4u];
    for (uint32_t index = 0u; index < 256u; ++index) {
        const uint32_t shade = (index * 2654435761u) >> 24;
        texels[index * 4u + 0u] = (uint8_t)(70u + shade / 2u);
        texels[index * 4u + 1u] = (uint8_t)(60u + shade / 2u);
        texels[index * 4u + 2u] = (uint8_t)(50u + shade / 3u);
        texels[index * 4u + 3u] = 255u;
    }
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, texels, 16u, 16u, 0u,
        BTBH_GPU_TEXTURE_FILTER_NEAREST, BTBH_GPU_TEXTURE_WRAP_REPEAT, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB, &report);
    if (texture == NULL) {
        fprintf(stderr, "the relief's albedo: %s\n", report.message);
    }
    assert(texture != NULL);
    return texture;
}

/* The lean sets with lamps: no shadow, the sun's, the kaiju's share into one target and with HBAO (phase 1b's). */
#define COST_SETS 4u
static const char *const cost_set_names[COST_SETS] = {
    "_lean_unshadowed_lamps", "_lean_lamps", "_lean_spot_lamps", "_lean_spot_targets_lamps",
};

/* A faded tower beside the cube (the set's _fade twin draws it, the rest its twin). */
static void add_cost_tower(const SmokeWindow *smoke, Scene *scene) {
    BTBHGPUSceneGeometryBatch tower = cube_batch(smoke);
    tower.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE;
    tower.spot_shadow_visible = 0u;
    tower.roughness = 0.6f;
    const uint32_t index = scene_add(scene, tower, -0.9f, 1.2f, -0.2f, 0.9f, 2.4f, 0.9f, white);
    scene->instances[index][21] = 0.6f;
    scene->instances[index][22] = 1.0f;
}

/* The night of the phone's High wet night, at the twins' caps: sixteen street lamps and sixteen point lights over
   night_scene's wet slab, lit cube and unlit cube, the reaches and radii from under a unit to one over the whole view
   (the lamps from 0.3 units over the slab, inside the core radius, to 2.5), a lamp and a point light of energy 0 among
   them (the host drops them, the order kept), a point light of negative energy and one over the unlit cube; in `set`'s
   shadows, with a faded tower. The unlit cube in relief (`relief` its albedo, a normal scale of -2; the 0.39.0
   review's N2): the twins' point lights take its relief's normal there, as the full shaders do; unlit_enabled 2 in
   the sun's set (darkened in its shadow), 1 in the others, so both of the unlit path's ways are drawn. */
static void cost_night(const SmokeWindow *smoke, uint32_t set, BTBHGPUTexture *relief, Scene *scene) {
    night_scene(smoke, 0u, 0u, scene);
    assert(scene->count == 3u && scene->batches[2].unlit_enabled == 1u);
    scene->batches[2].albedo_texture = relief;
    scene->batches[2].normal_scale = -2.0f;
    scene->batches[2].unlit_enabled = set == 1u ? 2u : 1u;
    BTBHGPUSceneLighting *lighting = &scene->lighting;
    lighting->lamp_count = 16u;
    lighting->lamp_core_radius = 0.35f;
    static const float lamp_colours[4][3] = {
        {1.0f, 0.75f, 0.45f}, {1.0f, 0.9f, 0.7f}, {0.7f, 0.8f, 1.0f}, {1.0f, 0.6f, 0.3f},
    };
    for (uint32_t lamp = 0u; lamp < 16u; ++lamp) {
        float *p = lighting->lamp_position_reach[lamp];
        p[0] = -4.6f + 1.25f * (float)(lamp % 4u);
        p[1] = 0.3f + 0.4f * (float)(lamp % 3u);
        p[2] = -3.2f + 1.3f * (float)(lamp / 4u);
        p[3] = 1.0f + 0.45f * (float)(lamp % 5u);
        float *c = lighting->lamp_color_energy[lamp];
        c[0] = lamp_colours[lamp % 4u][0];
        c[1] = lamp_colours[lamp % 4u][1];
        c[2] = lamp_colours[lamp % 4u][2];
        c[3] = 1.0f + 0.5f * (float)(lamp % 4u);
    }
    /* One over the whole view, faint; one dark. */
    lighting->lamp_position_reach[15][0] = -2.4f;
    lighting->lamp_position_reach[15][1] = 2.5f;
    lighting->lamp_position_reach[15][2] = -1.0f;
    lighting->lamp_position_reach[15][3] = 14.0f;
    lighting->lamp_color_energy[15][3] = 0.6f;
    lighting->lamp_color_energy[6][3] = 0.0f;
    static const float point_colours[4][3] = {
        {1.0f, 0.4f, 0.2f}, {0.3f, 0.6f, 1.0f}, {0.4f, 1.0f, 0.5f}, {1.0f, 0.9f, 0.6f},
    };
    lighting->point_light_count = 16u;
    for (uint32_t light = 0u; light < 16u; ++light) {
        float *p = lighting->point_lights[light];
        p[0] = -4.4f + 1.1f * (float)(light % 4u);
        p[1] = 0.25f + 0.35f * (float)(light % 3u);
        p[2] = -2.8f + 1.2f * (float)(light / 4u);
        p[3] = 0.6f + 0.55f * (float)(light % 6u);
        p[4] = point_colours[light % 4u][0];
        p[5] = point_colours[light % 4u][1];
        p[6] = point_colours[light % 4u][2];
        p[7] = 0.8f + 0.4f * (float)(light % 3u);
    }
    /* One over the whole view, faint; one over the unlit cube; one of negative energy; one dark. */
    float *whole = lighting->point_lights[0];
    whole[0] = -2.6f;
    whole[1] = 1.5f;
    whole[2] = -1.0f;
    whole[3] = 12.0f;
    whole[7] = 0.35f;
    float *over_unlit = lighting->point_lights[5];
    over_unlit[0] = -3.6f;
    over_unlit[1] = 1.1f;
    over_unlit[2] = 0.6f;
    over_unlit[3] = 1.6f;
    over_unlit[7] = 2.0f;
    lighting->point_lights[9][7] = -0.5f;
    lighting->point_lights[12][7] = 0.0f;
    if (set == 1u) {
        sun_shadow(lighting);
    } else if (set >= 2u) {
        const float middle[3] = {-2.0f, 0.7f, -1.0f};
        kaiju_spot(lighting, middle, 0.8f);
        if (set == 3u) {
            hbao_on(&scene->post);
        }
    }
    add_cost_tower(smoke, scene);
}

/* The day of each set: no lamps (the twins' loops run none), the sun's shadow in _lean_lamps's, the kaiju's scene in
   the spot sets; with a faded tower. */
static void cost_day(const SmokeWindow *smoke, uint32_t set, Scene *scene) {
    if (set >= 2u) {
        spot_scene(smoke, true, scene);
        if (set == 3u) {
            hbao_on(&scene->post);
        }
    } else {
        day_scene(smoke, set == 1u, false, scene);
    }
    add_cost_tower(smoke, scene);
}

/* The dusk of each set (the 0.39.0 review's N3): the night with a low sun, so the sun's light (through its taps in
   _lean_lamps's set, the kaiju's share in the spot sets) and the lamps' are drawn together. */
static void cost_dusk(const SmokeWindow *smoke, uint32_t set, BTBHGPUTexture *relief, Scene *scene) {
    cost_night(smoke, set, relief, scene);
    scene->lighting.directional_energy = 0.5f;
}

/* Another view's lights (the 0.39.0 review's N4): cost_night's moved 1.1 units along x and 0.7 back, eleven lamps
   and nine point lights. */
static void cost_other_lights(BTBHGPUSceneLighting *lighting) {
    lighting->lamp_count = 11u;
    lighting->point_light_count = 9u;
    for (uint32_t index = 0u; index < 16u; ++index) {
        lighting->lamp_position_reach[index][0] += 1.1f;
        lighting->lamp_position_reach[index][2] -= 0.7f;
        lighting->point_lights[index][0] += 1.1f;
        lighting->point_lights[index][2] -= 0.7f;
    }
}

static BTBHGPUResult present_views_lit(SmokeWindow *smoke, const Scene *scene, Tier tier,
    const BTBHGPUSceneLighting *first, const BTBHGPUSceneLighting *second);

/* A present of two views (two_views's halves) of `scene`, view 0 with its lights, view 1 with `other`'s; the frame. */
static uint8_t *cost_views_frame(SmokeWindow *smoke, const Scene *scene, const BTBHGPUSceneLighting *other,
    Tier tier) {
    assert(present_views_lit(smoke, scene, tier, &scene->lighting, other) == BTBH_GPU_OK);
    return read_texture(smoke->window, smoke->frame);
}

/* RFC 0033 phases 2 and 3: the night of sixteen lamps and sixteen point lights in each set, the twin against the full
   shaders within the contract; the same at dusk (a low sun with the lamps); the day, the twin the plain file's bytes
   (its loops run none); a present of two views with different lights, against the full shaders' within the contract.
   With BTBH_MID_TIER_SMOKE_REFERENCE=<dir> (an earlier build's shaders: 0.38.0's, say; a manual check, CTest doesn't
   set it) the night, dusk and day are drawn with that folder's twins too and the twins compared within the contract
   (the line says when to the byte). */
static void check_lamp_cost(BTBHGPUDevice *device, SmokeWindow *smoke) {
    const char *reference = SDL_getenv("BTBH_MID_TIER_SMOKE_REFERENCE");
    const bool against = reference != NULL && reference[0] != '\0';
    BTBHGPUTexture *relief = create_relief_texture(smoke->window);
    uint8_t *night_twins[COST_SETS];
    uint8_t *dusk_twins[COST_SETS];
    uint8_t *day_twins[COST_SETS];
    for (uint32_t set = 0u; set < COST_SETS; ++set) {
        Scene night;
        Scene dusk;
        Scene day;
        cost_night(smoke, set, relief, &night);
        cost_dusk(smoke, set, relief, &dusk);
        cost_day(smoke, set, &day);
        Scene dark = night;
        dark.lighting.lamp_count = 0u;
        dark.lighting.point_light_count = 0u;
        Scene dusk_dark = dusk;
        dusk_dark.lighting.lamp_count = 0u;
        dusk_dark.lighting.point_light_count = 0u;
        uint8_t *full = picture(smoke, &night, TIER_FULL);
        night_twins[set] = picture(smoke, &night, TIER_LAMPS);
        uint8_t *plain_dark = picture(smoke, &dark, TIER_LEAN);
        uint8_t *dusk_full = picture(smoke, &dusk, TIER_FULL);
        dusk_twins[set] = picture(smoke, &dusk, TIER_LAMPS);
        uint8_t *dusk_plain_dark = picture(smoke, &dusk_dark, TIER_LEAN);
        day_twins[set] = picture(smoke, &day, TIER_LAMPS);
        uint8_t *day_plain = picture(smoke, &day, TIER_LEAN);
        char what[160];
        (void)snprintf(what, sizeof(what), "the lamp cost, 16 + 16 at night, %s: its light", cost_set_names[set]);
        expect_apart(what, night_twins[set], plain_dark, 4000u);
        (void)snprintf(what, sizeof(what), "the lamp cost, 16 + 16 at night, %s against the full shaders",
            cost_set_names[set]);
        expect_cost_contract(what, night_twins[set], full);
        (void)snprintf(what, sizeof(what), "the lamp cost, 16 + 16 at dusk, %s: its light", cost_set_names[set]);
        expect_apart(what, dusk_twins[set], dusk_plain_dark, 4000u);
        (void)snprintf(what, sizeof(what), "the lamp cost, 16 + 16 at dusk, %s: the sun's", cost_set_names[set]);
        expect_apart(what, dusk_twins[set], night_twins[set], 4000u);
        (void)snprintf(what, sizeof(what), "the lamp cost, 16 + 16 at dusk, %s against the full shaders",
            cost_set_names[set]);
        expect_cost_contract(what, dusk_twins[set], dusk_full);
        (void)snprintf(what, sizeof(what), "the lamp cost, the day, %s against its plain file", cost_set_names[set]);
        expect_same_across_files(what, day_twins[set], day_plain);
        /* Two views, each with its own lights: the table is the view's (filled for each view), so view 1 draws its
           own lights, not view 0's. */
        BTBHGPUSceneLighting other = night.lighting;
        cost_other_lights(&other);
        uint8_t *views_full = cost_views_frame(smoke, &night, &other, TIER_FULL);
        uint8_t *views_twin = cost_views_frame(smoke, &night, &other, TIER_LAMPS);
        uint8_t *views_same_full = cost_views_frame(smoke, &night, &night.lighting, TIER_FULL);
        const uint32_t apart = frame_apart(views_full, views_same_full);
        printf("the lamp cost, two views, %s: view 1's own lights against view 0's, %u texels apart (at least 1000)\n",
            cost_set_names[set], apart);
        (void)fflush(stdout);
        assert(apart >= 1000u);
        (void)snprintf(what, sizeof(what), "the lamp cost, two views with their own lights, %s against the full "
            "shaders", cost_set_names[set]);
        (void)expect_cost_contract_frame(what, views_twin, views_full);
        char name[96];
        (void)snprintf(name, sizeof(name), "cost-night-%u-full", set);
        dump(name, full);
        (void)snprintf(name, sizeof(name), "cost-night-%u-twin", set);
        dump(name, night_twins[set]);
        (void)snprintf(name, sizeof(name), "cost-dusk-%u-full", set);
        dump(name, dusk_full);
        (void)snprintf(name, sizeof(name), "cost-dusk-%u-twin", set);
        dump(name, dusk_twins[set]);
        (void)snprintf(name, sizeof(name), "cost-day-%u-twin", set);
        dump(name, day_twins[set]);
        free(full);
        free(plain_dark);
        free(dusk_full);
        free(dusk_plain_dark);
        free(day_plain);
        free(views_full);
        free(views_twin);
        free(views_same_full);
    }
    btbh_gpu_texture_destroy(relief);
    if (against) {
        printf("the lamp cost: BTBH_MID_TIER_SMOKE_REFERENCE=%s\n", reference);
        set_shader_dir(reference);
        SmokeWindow earlier = open_window(device, "BTBH mid tier smoke: the reference twins");
        BTBHGPUTexture *earlier_relief = create_relief_texture(earlier.window);
        for (uint32_t set = 0u; set < COST_SETS; ++set) {
            Scene night;
            Scene dusk;
            Scene day;
            cost_night(&earlier, set, earlier_relief, &night);
            cost_dusk(&earlier, set, earlier_relief, &dusk);
            cost_day(&earlier, set, &day);
            uint8_t *night_before = picture(&earlier, &night, TIER_LAMPS);
            uint8_t *dusk_before = picture(&earlier, &dusk, TIER_LAMPS);
            uint8_t *day_before = picture(&earlier, &day, TIER_LAMPS);
            char what[160];
            (void)snprintf(what, sizeof(what), "the lamp cost, 16 + 16 at night, %s against the reference's",
                cost_set_names[set]);
            expect_cost_contract(what, night_twins[set], night_before);
            (void)snprintf(what, sizeof(what), "the lamp cost, 16 + 16 at dusk, %s against the reference's",
                cost_set_names[set]);
            expect_cost_contract(what, dusk_twins[set], dusk_before);
            (void)snprintf(what, sizeof(what), "the lamp cost, the day, %s against the reference's",
                cost_set_names[set]);
            expect_cost_contract(what, day_twins[set], day_before);
            printf("the lamp cost, %s: night %s, dusk %s, day %s the reference's bytes\n", cost_set_names[set],
                memcmp(night_twins[set], night_before, PICTURE_BYTES) == 0 ? "the same as" : "apart from",
                memcmp(dusk_twins[set], dusk_before, PICTURE_BYTES) == 0 ? "the same as" : "apart from",
                memcmp(day_twins[set], day_before, PICTURE_BYTES) == 0 ? "the same as" : "apart from");
            char name[96];
            (void)snprintf(name, sizeof(name), "cost-night-%u-reference", set);
            dump(name, night_before);
            (void)snprintf(name, sizeof(name), "cost-dusk-%u-reference", set);
            dump(name, dusk_before);
            (void)snprintf(name, sizeof(name), "cost-day-%u-reference", set);
            dump(name, day_before);
            free(night_before);
            free(dusk_before);
            free(day_before);
        }
        btbh_gpu_texture_destroy(earlier_relief);
        close_window(&earlier);
        set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    }
    for (uint32_t set = 0u; set < COST_SETS; ++set) {
        free(night_twins[set]);
        free(dusk_twins[set]);
        free(day_twins[set]);
    }
}

/* The bit where it can't act: no lamp, no point light (the twin's loops run none), in each lean set; and a full
   frame. */
static void check_bit_idle(SmokeWindow *smoke) {
    static const char *const sets[4] = {
        "the sun's shadow (_lean against _lean_lamps)",
        "no shadow (_lean_unshadowed against _lean_unshadowed_lamps)",
        "the kaiju's share into one target (_lean_spot against _lean_spot_lamps)",
        "the kaiju's share with HBAO (_lean_spot_targets against _lean_spot_targets_lamps)",
    };
    for (uint32_t set = 0u; set < 4u; ++set) {
        Scene day;
        day_scene(smoke, set == 0u, set >= 2u, &day);
        if (set == 3u) {
            hbao_on(&day.post);
        }
        uint8_t *plain = picture(smoke, &day, TIER_LEAN);
        uint8_t *twin = picture(smoke, &day, TIER_LAMPS);
        char what[160];
        (void)snprintf(what, sizeof(what), "the bit without lamps, %s", sets[set]);
        expect_same_across_files(what, twin, plain);
        if (set == 0u) {
            uint8_t *full = picture(smoke, &day, TIER_FULL);
            uint8_t *full_bit = picture(smoke, &day, TIER_FULL_BIT);
            expect_same("the bit on a full frame (no lean flag)", full_bit, full);
            free(full);
            free(full_bit);
        }
        free(plain);
        free(twin);
    }
    /* A full frame at night with the bit: the full shaders' lamps, the same bytes. */
    Scene night;
    night_scene(smoke, 12u, 6u, &night);
    uint8_t *full = picture(smoke, &night, TIER_FULL);
    uint8_t *full_bit = picture(smoke, &night, TIER_FULL_BIT);
    expect_same("the bit on a full frame at night", full_bit, full);
    free(full);
    free(full_bit);
}

/* The lamp lens's glow at night (pattern 6 by window_glow, no lamp): the twin against the full shaders; the plain lean
   file degrades it. */
static void check_lens(SmokeWindow *smoke) {
    Scene lens;
    night_scene(smoke, 0u, 0u, &lens);
    BTBHGPUSceneGeometryBatch head = cube_batch(smoke);
    head.detail_parameters[2] = 3.0f;
    head.detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_LAMP_LENS;
    const float bulb[4] = {1.0f, 0.9f, 0.6f, 1.0f};
    scene_add(&lens, head, -1.2f, 1.0f, 0.2f, 0.5f, 0.5f, 0.5f, bulb);
    Scene unlit = lens;
    lens.lighting.window_glow = 2.0f;
    uint8_t *full = picture(smoke, &lens, TIER_FULL);
    uint8_t *twin = picture(smoke, &lens, TIER_LAMPS);
    uint8_t *twin_unlit = picture(smoke, &unlit, TIER_LAMPS);
    uint8_t *plain = picture(smoke, &lens, TIER_LEAN);
    uint8_t *plain_unlit = picture(smoke, &unlit, TIER_LEAN);
    dump("lens-full", full);
    dump("lens-twin", twin);
    expect_apart("the lens's glow: the twin with it against without", twin, twin_unlit, 50u);
    expect_close("the lens's glow: the twin against the full shaders", twin, full, LAMP_LEVELS);
    expect_same("the lens's glow: the plain lean file degrades it", plain, plain_unlit);
    free(full);
    free(twin);
    free(twin_unlit);
    free(plain);
    free(plain_unlit);
}

/* ------------------------------------------------------------------------------------ phase 1b: the kaiju's shadow */

/* The opaque targets after a window present, as floats (four a texel): the ambient target and the normal target, at
   the render size. */
typedef struct Targets {
    float *ambient;
    float *normal;
    uint32_t width;
    uint32_t height;
} Targets;

static float *decode_target(SmokeWindow *smoke, SDL_GPUTexture *texture, SDL_GPUTextureFormat format, uint32_t width,
    uint32_t height) {
    const uint32_t texel = SDL_GPUTextureFormatTexelBlockSize(format);
    uint8_t *bytes = read_gpu_texture(smoke->window, texture, width, height, texel);
    float *values = malloc((size_t)width * height * 4u * sizeof(float));
    assert(values != NULL);
    for (size_t index = 0u; index < (size_t)width * height * 4u; ++index) {
        if (format == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT) {
            uint16_t half = 0u;
            memcpy(&half, bytes + index * 2u, 2u);
            values[index] = btbh_hdr_half_to_float(half);
        } else if (format == SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT) {
            memcpy(&values[index], bytes + index * 4u, 4u);
        } else {
            assert(texel == 4u);
            values[index] = (float)bytes[index] / 255.0f;
        }
    }
    free(bytes);
    return values;
}

/* A present at `width` x `height`, its frame copied into `frame` (a render target of that size). */
static BTBHGPUResult present_scene_at(SmokeWindow *smoke, const Scene *scene, Tier tier, uint32_t width,
    uint32_t height, BTBHGPUTexture *frame, BTBHGPUSceneReport *report) {
    BTBHGPUScenePost post = scene->post;
    post.flags |= tier_flags(tier);
    memset(report, 0, sizeof(*report));
    const BTBHGPUResult result = smoke_present_instances(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT,
        width,
        height,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &post, &scene->instances[0][0], scene->count, scene->count, scene->batches, scene->count,
        20u, 24u, 30u, 255u, report);
    if (result == BTBH_GPU_OK) {
        BTBHGPUTextureReport copied;
        const BTBHGPUResult copy = btbh_gpu_window_copy_pending_scene_texture(smoke->window, frame, &copied);
        if (copy != BTBH_GPU_OK) {
            fprintf(stderr, "copy: %s (ready %d, frame %u x %u)\n", copied.message,
                (int)smoke->window->pending_scene_ready, frame->width, frame->height);
        }
        assert(copy == BTBH_GPU_OK);
    }
    return result;
}

static BTBHGPUResult present_scene(SmokeWindow *smoke, const Scene *scene, Tier tier, BTBHGPUSceneReport *report) {
    return present_scene_at(smoke, scene, tier, RENDER_WIDTH, RENDER_HEIGHT, smoke->frame, report);
}

static Targets present_targets(SmokeWindow *smoke, const Scene *scene) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = present_scene(smoke, scene, TIER_LEAN, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "present: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    SDL_GPUTexture *ambient = NULL;
    SDL_GPUTexture *specular = NULL;
    SDL_GPUTexture *normal = NULL;
    SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
    Targets targets;
    memset(&targets, 0, sizeof(targets));
    btbh_gpu_window_scene_material_targets(smoke->window, &ambient, &specular, &normal, &format, &targets.width,
        &targets.height);
    assert(ambient != NULL && normal != NULL && targets.width == RENDER_WIDTH && targets.height == RENDER_HEIGHT);
    targets.ambient = decode_target(smoke, ambient, format, targets.width, targets.height);
    targets.normal = decode_target(smoke, normal, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, targets.width,
        targets.height);
    return targets;
}

static void free_targets(Targets *targets) {
    free(targets->ambient);
    free(targets->normal);
    memset(targets, 0, sizeof(*targets));
}

/* The largest difference of two targets' rgb (the normal's in 8-bit levels, the ambient's relative to its value). */
static void compare_targets(const Targets *a, const Targets *b, float *normal_levels, float *ambient_relative) {
    *normal_levels = 0.0f;
    *ambient_relative = 0.0f;
    for (uint32_t index = 0u; index < a->width * a->height; ++index) {
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const size_t at = index * 4u + channel;
            *normal_levels = fmaxf(*normal_levels, fabsf(a->normal[at] - b->normal[at]) * 255.0f);
            const float scale = fmaxf(fmaxf(fabsf(a->ambient[at]), fabsf(b->ambient[at])), 0.01f);
            *ambient_relative = fmaxf(*ambient_relative, fabsf(a->ambient[at] - b->ambient[at]) / scale);
        }
    }
}

/* Texels whose ambient (summed rgb) in `shaded` is below 85 % of `lit`'s, where `lit`'s is above 0.01. */
static uint32_t darker_ambient(const Targets *lit, const Targets *shaded) {
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < lit->width * lit->height; ++index) {
        float a = 0.0f;
        float b = 0.0f;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            a += lit->ambient[index * 4u + channel];
            b += shaded->ambient[index * 4u + channel];
        }
        count += a > 0.01f && b < 0.85f * a ? 1u : 0u;
    }
    return count;
}

/* Phase 1b: the kaiju's shadow into five colour targets, with HBAO and with SSAO; the old fall with the switch at 0
   (its line, here its first time in the process); the switch's other values; the window's targets; the lazy creation
   log. On a window of its own. */
static void check_spot_targets(BTBHGPUDevice *device) {
    SmokeWindow fresh = open_window(device, "BTBH mid tier smoke: the kaiju's shadow into five targets");
    btbh_gpu_window_set_lazy_creation_log_enabled(fresh.window, 1u);
    for (uint32_t occlusion = 0u; occlusion < 2u; ++occlusion) {
        const char *name = occlusion == 0u ? "HBAO" : "SSAO";
        Scene scene;
        Scene off;
        spot_scene(&fresh, true, &scene);
        spot_scene(&fresh, false, &off);
        if (occlusion == 0u) {
            hbao_on(&scene.post);
            hbao_on(&off.post);
        } else {
            ssao_on(&scene.post);
            ssao_on(&off.post);
        }
        uint8_t *lean = picture(&fresh, &scene, TIER_LEAN);
        uint8_t *lean_off = picture(&fresh, &off, TIER_LEAN);
        uint8_t *full = picture(&fresh, &scene, TIER_FULL);
        char what[160];
        (void)snprintf(what, sizeof(what), "1b, %s: _lean_spot_targets against the full shaders", name);
        const uint32_t shadow = darker_texels(lean_off, lean);
        printf("1b, %s: the kaiju's shadow, %u texels (at least %u)\n", name, shadow, MIN_SHADOW_TEXELS);
        assert(shadow >= MIN_SHADOW_TEXELS);
        expect_close(what, lean, full, SHADOW_LEVELS);
        char dump_name[64];
        (void)snprintf(dump_name, sizeof(dump_name), "spot-targets-%s", occlusion == 0u ? "hbao" : "ssao");
        dump(dump_name, lean);
        /* The switch: "1" and another value draw the new set, "0" the old fall (its line said once a process: here,
           with HBAO, its first time). */
        set_env("BTBH_GPU_SCENE_LEAN_SPOT_TARGETS", "1");
        uint8_t *lean_one = picture(&fresh, &scene, TIER_LEAN);
        set_env("BTBH_GPU_SCENE_LEAN_SPOT_TARGETS", "yes");
        uint8_t *lean_other = picture(&fresh, &scene, TIER_LEAN);
        set_env("BTBH_GPU_SCENE_LEAN_SPOT_TARGETS", "0");
        Capture capture = capture_begin();
        uint8_t *lean_fall = picture(&fresh, &scene, TIER_LEAN);
        uint8_t *lean_fall_again = picture(&fresh, &scene, TIER_LEAN);
        char *said = capture_end(&capture);
        set_env("BTBH_GPU_SCENE_LEAN_SPOT_TARGETS", NULL);
        (void)snprintf(what, sizeof(what), "1b, %s: BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=1 against unset", name);
        expect_same(what, lean_one, lean);
        (void)snprintf(what, sizeof(what), "1b, %s: BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=yes against unset", name);
        expect_same(what, lean_other, lean);
        (void)snprintf(what, sizeof(what), "1b, %s: BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0 against the spot off", name);
        expect_same(what, lean_fall, lean_off);
        expect_same(what, lean_fall_again, lean_off);
        const uint32_t lines = count_lines_with(said, "without the spot's own-map shadow");
        printf("1b, %s: with the switch at 0 the old line said %u time(s)\n", name, lines);
        assert(lines == (occlusion == 0u ? 1u : 0u));
        SDL_free(said);
        free(lean);
        free(lean_off);
        free(full);
        free(lean_one);
        free(lean_other);
        free(lean_fall);
        free(lean_fall_again);
    }
    static LazyPipelines lazy;
    lazy_take(fresh.window, &lazy);
    const uint32_t targets_made = lazy_named(&lazy, "production_model_lean_spot_targets.frag");
    const uint32_t spot_made = lazy_named(&lazy, "production_model_lean_spot.frag");
    const uint32_t unshadowed_made = lazy_named(&lazy, "production_model_lean_unshadowed.frag");
    printf("1b: of %u pipelines made, %u _lean_spot_targets's, %u _lean_spot's, %u _lean_unshadowed's (the switch "
        "at 0)\n", lazy.count, targets_made, spot_made, unshadowed_made);
    assert(targets_made > 0u && spot_made == 0u && unshadowed_made > 0u);
    /* Without the switch's frames: a window whose lean HBAO frame makes _lean_spot_targets's pipelines alone. */
    SmokeWindow only = open_window(device, "BTBH mid tier smoke: the new set alone");
    btbh_gpu_window_set_lazy_creation_log_enabled(only.window, 1u);
    Scene hbao;
    spot_scene(&only, true, &hbao);
    hbao_on(&hbao.post);
    free(picture(&only, &hbao, TIER_LEAN));
    lazy_take(only.window, &lazy);
    printf("1b: a lean HBAO frame alone made %u pipelines: %u _lean_spot_targets's, %u _lean_unshadowed's, %u "
        "_lean_spot's\n", lazy.count, lazy_named(&lazy, "production_model_lean_spot_targets.frag"),
        lazy_named(&lazy, "production_model_lean_unshadowed.frag"), lazy_named(&lazy, "production_model_lean_spot.frag"));
    assert(lazy_named(&lazy, "production_model_lean_spot_targets.frag") > 0u);
    assert(lazy_named(&lazy, "production_model_lean_unshadowed.frag") == 0u);
    assert(lazy_named(&lazy, "production_model_lean_spot.frag") == 0u);
    /* The window's targets after a lean HBAO present: the new set's against the old fall's (switch 0, its line said
       above), with the occluder's ambient share at 0 and at 0.5. */
    Targets with_share[2];
    Targets fall_share[2];
    for (uint32_t share = 0u; share < 2u; ++share) {
        Scene scene = hbao;
        scene.lighting.spot_occluder_ambient_share = share == 0u ? 0.0f : 0.5f;
        with_share[share] = present_targets(&only, &scene);
        set_env("BTBH_GPU_SCENE_LEAN_SPOT_TARGETS", "0");
        fall_share[share] = present_targets(&only, &scene);
        set_env("BTBH_GPU_SCENE_LEAN_SPOT_TARGETS", NULL);
    }
    float normal_levels = 0.0f;
    float ambient_relative = 0.0f;
    compare_targets(&with_share[0], &fall_share[0], &normal_levels, &ambient_relative);
    printf("1b, the targets, the ambient share 0: the normal target %.2f levels from _lean_unshadowed's at most, the "
        "ambient %.5f of its value\n", (double)normal_levels, (double)ambient_relative);
    assert(normal_levels <= 1.01f && ambient_relative <= 0.01f);
    compare_targets(&fall_share[1], &fall_share[0], &normal_levels, &ambient_relative);
    printf("1b, the targets, _lean_unshadowed with the share 0.5 against 0: %.2f levels, %.5f\n",
        (double)normal_levels, (double)ambient_relative);
    assert(normal_levels <= 0.0f && ambient_relative <= 0.0f);
    const uint32_t darker = darker_ambient(&with_share[0], &with_share[1]);
    const uint32_t darker_fall = darker_ambient(&fall_share[0], &fall_share[1]);
    printf("1b, the targets: the ambient share 0.5 darkens the ambient target in %u of %u texels (the old fall: %u)\n",
        darker, RENDER_WIDTH * RENDER_HEIGHT, darker_fall);
    assert(darker >= 20u && darker_fall == 0u);
    for (uint32_t share = 0u; share < 2u; ++share) {
        free_targets(&with_share[share]);
        free_targets(&fall_share[share]);
    }
    close_window(&only);
    close_window(&fresh);
}

/* ------------------------------------------------------------------------------------ the _fade twins */

/* The _fade twins' scenes: the night (lamps; _lean_unshadowed's set), the night with the sun's shadow on (_lean's), the
   kaiju's into one target (_lean_spot's) and with HBAO (phase 1b's). */
typedef enum FadeScene { FADE_NIGHT = 0, FADE_NIGHT_SUN = 1, FADE_KAIJU = 2, FADE_KAIJU_HBAO = 3 } FadeScene;

/* A tower over the slab, faded from y 0.6 up (custom y the height, z the amount: 1), in `kind`'s scene. */
static void faded_scene(const SmokeWindow *smoke, FadeScene kind, bool faded, Scene *scene) {
    const bool kaiju = kind == FADE_KAIJU || kind == FADE_KAIJU_HBAO;
    if (kaiju) {
        spot_scene(smoke, true, scene);
        if (kind == FADE_KAIJU_HBAO) {
            hbao_on(&scene->post);
        }
    } else {
        night_scene(smoke, 12u, 6u, scene);
        if (kind == FADE_NIGHT_SUN) {
            sun_shadow(&scene->lighting);
        }
    }
    BTBHGPUSceneGeometryBatch tower = cube_batch(smoke);
    tower.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE;
    tower.spot_shadow_visible = 0u;
    const uint32_t index = scene_add(scene, tower, kaiju ? -0.8f : -2.9f, 1.2f, kaiju ? 1.8f : -0.4f, 0.9f, 2.4f, 0.9f,
        white);
    scene->instances[index][21] = 0.6f;
    scene->instances[index][22] = faded ? 1.0f : 0.0f;
}

static void check_fade_twins(BTBHGPUDevice *device) {
    static const struct {
        FadeScene kind;
        Tier tier;
        const char *file;
    } cases[5] = {
        {FADE_NIGHT, TIER_LAMPS, "production_model_lean_unshadowed_lamps_fade.frag"},
        {FADE_NIGHT_SUN, TIER_LAMPS, "production_model_lean_lamps_fade.frag"},
        {FADE_KAIJU, TIER_LAMPS, "production_model_lean_spot_lamps_fade.frag"},
        {FADE_KAIJU_HBAO, TIER_LEAN, "production_model_lean_spot_targets_fade.frag"},
        {FADE_KAIJU_HBAO, TIER_LAMPS, "production_model_lean_spot_targets_lamps_fade.frag"},
    };
    for (uint32_t index = 0u; index < 5u; ++index) {
        SmokeWindow own = open_window(device, "BTBH mid tier smoke: a _fade twin");
        btbh_gpu_window_set_lazy_creation_log_enabled(own.window, 1u);
        Scene faded;
        Scene whole;
        faded_scene(&own, cases[index].kind, true, &faded);
        faded_scene(&own, cases[index].kind, false, &whole);
        uint8_t *cut = picture(&own, &faded, cases[index].tier);
        uint8_t *solid = picture(&own, &whole, cases[index].tier);
        static LazyPipelines lazy;
        lazy_take(own.window, &lazy);
        char what[160];
        (void)snprintf(what, sizeof(what), "the _fade twin %s: the faded tower against the whole one",
            cases[index].file);
        expect_apart(what, cut, solid, 100u);
        const uint32_t named = lazy_named(&lazy, cases[index].file);
        printf("the _fade twin %s: %u pipelines of it made\n", cases[index].file, named);
        assert(named > 0u);
        char dump_name[96];
        (void)snprintf(dump_name, sizeof(dump_name), "fade-%u", index);
        dump(dump_name, cut);
        free(cut);
        free(solid);
        close_window(&own);
    }
}

/* ------------------------------------------------------------------------------------ the prewarms */

/* The prewarm's frame: every vertex kind (static, skinned, a table, lifted, lifted with a table, prepassed, faded) and
   a see-through box and an unlit disc, at night with lamps; the sun's shadow on, or the kaiju's share with HBAO (phase
   1b). */
static void prewarm_scene(const SmokeWindow *smoke, bool kaiju, Scene *scene) {
    BTBHGPUSceneLighting lighting = base_lighting(to_sun_side, 0.4f, 0.1f);
    night_lights(&lighting, 12u, 6u);
    if (kaiju) {
        const float middle[3] = {0.0f, 1.0f, 0.0f};
        kaiju_spot(&lighting, middle, 0.8f);
    } else {
        sun_shadow(&lighting);
    }
    const SmokeCamera camera = slab_camera();
    scene_begin(scene, &camera, &lighting);
    if (kaiju) {
        hbao_on(&scene->post);
    }
    add_slab(scene, smoke);
    scene_add(scene, cube_batch(smoke), 0.0f, 2.1f, 0.0f, 1.4f, 1.4f, 1.4f, gold);
    scene_add(scene, skinned_batch(smoke), -2.0f, 0.0f, 1.0f, 1.0f, 1.5f, 1.0f, white);
    scene->entry.level_tile[0] = 1.0f;
    scene->entry.level_tile[1] = 1.0f;
    scene->entry.wall_tile[0] = 1.0f;
    scene->entry.wall_tile[1] = 1.0f;
    scene->table.map_layers = smoke->table_layers;
    scene->table.entries = &scene->entry;
    scene->table.entry_count = 1u;
    scene->lift.heightfield = smoke->heightfield;
    scene->lift.world_to_uv[0] = 0.1f;
    scene->lift.world_to_uv[1] = 0.1f;
    scene->lift.world_to_uv[2] = 0.5f;
    scene->lift.world_to_uv[3] = 0.5f;
    scene->lift.height_scale = 1.0f;
    BTBHGPUSceneGeometryBatch tabled = cube_batch(smoke);
    tabled.world_detail_table = &scene->table;
    scene_add(scene, tabled, -3.5f, 0.5f, -2.0f, 1.0f, 1.0f, 1.0f, white);
    BTBHGPUSceneGeometryBatch lifted = cube_batch(smoke);
    lifted.height_lift = &scene->lift;
    lifted.flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
    lifted.spot_shadow_visible = 0u;
    scene_add(scene, lifted, -1.0f, 0.0f, -2.5f, 0.8f, 0.8f, 0.8f, white);
    BTBHGPUSceneGeometryBatch lifted_table = lifted;
    lifted_table.world_detail_table = &scene->table;
    scene_add(scene, lifted_table, -4.0f, 0.0f, 0.5f, 0.8f, 0.8f, 0.8f, white);
    BTBHGPUSceneGeometryBatch prepassed = cube_batch(smoke);
    prepassed.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
    scene_add(scene, prepassed, -3.0f, 0.4f, 2.0f, 0.8f, 0.8f, 0.8f, slate);
    BTBHGPUSceneGeometryBatch faded = cube_batch(smoke);
    faded.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE;
    const uint32_t tower = scene_add(scene, faded, -2.8f, 1.0f, -0.6f, 0.7f, 2.0f, 0.7f, white);
    scene->instances[tower][21] = 0.8f;
    scene->instances[tower][22] = 1.0f;
    BTBHGPUSceneGeometryBatch glass = cube_batch(smoke);
    glass.transparency_enabled = 1u;
    glass.albedo_alpha = 140u;
    glass.spot_shadow_visible = 0u;
    scene_add(scene, glass, -1.5f, 1.0f, 2.5f, 1.0f, 1.0f, 1.0f, gold);
    BTBHGPUSceneGeometryBatch disc = cube_batch(smoke);
    disc.unlit_enabled = 1u;
    disc.transparency_enabled = 1u;
    disc.albedo_alpha = 102u;
    disc.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
    disc.spot_shadow_visible = 0u;
    disc.flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
    scene_add(scene, disc, -1.5f, 0.01f, 1.0f, 1.2f, 0.01f, 1.2f, white);
}

static void two_views(const Scene *scene, BTBHGPUSceneView views[2]) {
    memset(views, 0, 2u * sizeof(BTBHGPUSceneView));
    for (uint32_t index = 0u; index < 2u; ++index) {
        memcpy(views[index].view_projection, scene->camera.view_projection, sizeof(views[index].view_projection));
        memcpy(views[index].right, scene->camera.right, sizeof(views[index].right));
        memcpy(views[index].up, scene->camera.up, sizeof(views[index].up));
        memcpy(views[index].position, scene->camera.position, sizeof(views[index].position));
    }
    views[0].clip[0] = -1.0f;
    views[0].clip[2] = (float)(RENDER_WIDTH / 2u);
    views[1].clip[0] = 1.0f;
    views[1].clip[2] = -(float)(RENDER_WIDTH / 2u);
}

static BTBHGPUResult present_views(SmokeWindow *smoke, const Scene *scene, Tier tier) {
    BTBHGPUScenePost post = scene->post;
    post.flags |= tier_flags(tier);
    BTBHGPUSceneView views[2];
    two_views(scene, views);
    BTBHGPUSceneViewReport view_reports[2];
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = btbh_gpu_window_scene_present_views(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT, views, 2u, &scene->lighting, &post,
        &scene->instances[0][0], scene->count, scene->count, scene->batches, NULL, NULL, scene->count,
        20u, 24u, 30u, 255u, view_reports, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "views: %s\n", report.message);
    } else {
        BTBHGPUTextureReport copied;
        assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    }
    return result;
}

typedef enum PrewarmKind { PREWARM_WINDOW = 0, PREWARM_VIEWS = 1, PREWARM_TARGET = 2 } PrewarmKind;

static uint32_t prewarm(SmokeWindow *smoke, const Scene *scene, Tier tier, PrewarmKind kind, BTBHGPUResult *result,
    BTBHGPUSceneReport *report_out) {
    BTBHGPUScenePost post = scene->post;
    post.flags |= tier_flags(tier);
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUCreationStats before = creation_stats();
    if (kind == PREWARM_WINDOW) {
        *result = btbh_gpu_window_scene_prewarm(
            smoke->window,
            shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
            shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
            shader_paths[8], shader_paths[9], shader_paths[10],
            SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT, &scene->lighting, &post, scene->batches, scene->count,
            &report);
    } else if (kind == PREWARM_VIEWS) {
        BTBHGPUSceneView views[2];
        two_views(scene, views);
        *result = btbh_gpu_window_scene_prewarm_views(
            smoke->window,
            shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
            shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
            shader_paths[8], shader_paths[9], shader_paths[10],
            SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT, views, 2u, &scene->lighting, &post, scene->batches,
            scene->count, &report);
    } else {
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
        fprintf(stderr, "prewarm: %s\n", report.message);
        return 0u;
    }
    assert((uint64_t)report.prewarm_created_count >= pipelines_since(&before));
    return report.prewarm_created_count;
}

static void check_prewarms(BTBHGPUDevice *device) {
    BTBHGPUResult result = BTBH_GPU_OK;
    BTBHGPUSceneReport report;
    /* (A first window takes what a process makes once.) */
    SmokeWindow first = open_window(device, "BTBH mid tier smoke: first");
    Scene sun;
    Scene kaiju;
    prewarm_scene(&first, false, &sun);
    (void)prewarm(&first, &sun, TIER_LEAN, PREWARM_WINDOW, &result, NULL);
    assert(result == BTBH_GPU_OK);
    close_window(&first);

    SmokeWindow warm = open_window(device, "BTBH mid tier smoke: prewarms");
    btbh_gpu_window_set_lazy_creation_log_enabled(warm.window, 1u);
    prewarm_scene(&warm, false, &sun);
    prewarm_scene(&warm, true, &kaiju);
    /* The plain lean files first: then the bit makes the twins' block, and phase 1b's set its own. */
    uint32_t made[9];
    made[0] = prewarm(&warm, &sun, TIER_LEAN, PREWARM_WINDOW, &result, NULL);
    assert(result == BTBH_GPU_OK && made[0] > 0u);
    made[1] = prewarm(&warm, &sun, TIER_LAMPS, PREWARM_WINDOW, &result, NULL);
    assert(result == BTBH_GPU_OK && made[1] > 0u);
    made[2] = prewarm(&warm, &sun, TIER_LAMPS, PREWARM_VIEWS, &result, NULL);
    assert(result == BTBH_GPU_OK);
    made[3] = prewarm(&warm, &sun, TIER_LAMPS, PREWARM_TARGET, &result, NULL);
    assert(result == BTBH_GPU_OK && made[3] > 0u);
    made[4] = prewarm(&warm, &kaiju, TIER_LEAN, PREWARM_WINDOW, &result, NULL);
    assert(result == BTBH_GPU_OK && made[4] > 0u);
    made[5] = prewarm(&warm, &kaiju, TIER_LAMPS, PREWARM_WINDOW, &result, NULL);
    assert(result == BTBH_GPU_OK && made[5] > 0u);
    made[6] = prewarm(&warm, &kaiju, TIER_LEAN, PREWARM_TARGET, &result, NULL);
    assert(result == BTBH_GPU_OK && made[6] > 0u);
    made[7] = prewarm(&warm, &kaiju, TIER_LAMPS, PREWARM_TARGET, &result, NULL);
    assert(result == BTBH_GPU_OK && made[7] > 0u);
    made[8] = prewarm(&warm, &sun, TIER_LAMPS, PREWARM_WINDOW, &result, NULL);
    assert(result == BTBH_GPU_OK && made[8] == 0u);
    /* (The plain lean files' renders into a target.) */
    (void)prewarm(&warm, &sun, TIER_LEAN, PREWARM_TARGET, &result, NULL);
    assert(result == BTBH_GPU_OK);
    assert(btbh_gpu_scene_lean_pipeline_runtimes(warm.window) == 3u);
    static LazyPipelines lazy;
    lazy_take(warm.window, &lazy);
    const BTBHGPUCreationStats before = creation_stats();
    for (uint32_t frame = 0u; frame < 2u; ++frame) {
        for (uint32_t tier = TIER_LEAN; tier <= TIER_LAMPS; ++tier) {
            assert(present_scene(&warm, &sun, (Tier)tier, &report) == BTBH_GPU_OK);
            assert(present_scene(&warm, &kaiju, (Tier)tier, &report) == BTBH_GPU_OK);
            assert(render_scene(&warm, &sun, (Tier)tier, &report) == BTBH_GPU_OK);
            assert(render_scene(&warm, &kaiju, (Tier)tier, &report) == BTBH_GPU_OK);
        }
        assert(present_views(&warm, &sun, TIER_LAMPS) == BTBH_GPU_OK);
    }
    const uint64_t frames_made = made_since(&before);
    lazy_take(warm.window, &lazy);
    printf("prewarms: the plain lean files %u; with the bit %u (window), %u (views), %u (renders); phase 1b %u "
        "(window), %u (both), %u and %u (renders); again %u; then presents, views and renders made %llu (the lazy log "
        "%u)\n", made[0], made[1], made[2], made[3], made[4], made[5], made[6], made[7], made[8],
        (unsigned long long)frames_made, lazy.count);
    for (uint32_t index = 0u; index < lazy.count; ++index) {
        printf("prewarms: made after them: %s\n", lazy.entries[index].name);
    }
    assert(frames_made == 0u && lazy.count == 0u);
    close_window(&warm);

    /* A window that never sets the bit makes no twin, and one whose frames have no phase 1b frame no targets' file. */
    SmokeWindow plain = open_window(device, "BTBH mid tier smoke: no bit");
    btbh_gpu_window_set_lazy_creation_log_enabled(plain.window, 1u);
    prewarm_scene(&plain, false, &sun);
    (void)prewarm(&plain, &sun, TIER_LEAN, PREWARM_WINDOW, &result, NULL);
    assert(result == BTBH_GPU_OK);
    assert(present_scene(&plain, &sun, TIER_LEAN, &report) == BTBH_GPU_OK);
    assert(render_scene(&plain, &sun, TIER_LEAN, &report) == BTBH_GPU_OK);
    lazy_take(plain.window, &lazy);
    assert(lazy_named(&lazy, "_lamps") == 0u && lazy_named(&lazy, "_spot_targets") == 0u);
    close_window(&plain);
}

/* Phase 2: the prewarms of the target sets' frames (the contact HBAO, the HBAO's mode 1 and the SSAO; the sun's shadow
   and the kaiju's share; the full shaders, the lean files and their twins; window, views and render into a target):
   the presents, views and renders after them make 0 objects. On a window of its own. */
static void check_target_set_prewarms(BTBHGPUDevice *device) {
    BTBHGPUResult result = BTBH_GPU_OK;
    BTBHGPUSceneReport report;
    SmokeWindow warm = open_window(device, "BTBH mid tier smoke: the target sets' prewarms");
    btbh_gpu_window_set_lazy_creation_log_enabled(warm.window, 1u);
    static const TargetPost kinds[3] = {TARGET_POST_CONTACT, TARGET_POST_HBAO, TARGET_POST_SSAO};
    static Scene scenes[6];
    for (uint32_t index = 0u; index < 6u; ++index) {
        target_scene(&warm, index >= 3u, kinds[index % 3u], &scenes[index]);
    }
    uint32_t made = 0u;
    for (uint32_t index = 0u; index < 6u; ++index) {
        for (uint32_t tier = TIER_FULL; tier <= TIER_LAMPS; ++tier) {
            for (uint32_t kind = PREWARM_WINDOW; kind <= PREWARM_TARGET; ++kind) {
                made += prewarm(&warm, &scenes[index], (Tier)tier, (PrewarmKind)kind, &result, NULL);
                assert(result == BTBH_GPU_OK);
            }
        }
    }
    static LazyPipelines lazy;
    lazy_take(warm.window, &lazy);
    const BTBHGPUCreationStats before = creation_stats();
    for (uint32_t index = 0u; index < 6u; ++index) {
        for (uint32_t tier = TIER_FULL; tier <= TIER_LAMPS; ++tier) {
            assert(present_scene(&warm, &scenes[index], (Tier)tier, &report) == BTBH_GPU_OK);
            assert(btbh_gpu_window_scene_opaque_target_count(warm.window) == (index % 3u == 0u ? 3u : 4u));
            assert(render_scene(&warm, &scenes[index], (Tier)tier, &report) == BTBH_GPU_OK);
            assert(present_views(&warm, &scenes[index], (Tier)tier) == BTBH_GPU_OK);
        }
    }
    const uint64_t frames_made = made_since(&before);
    lazy_take(warm.window, &lazy);
    printf("target sets' prewarms: %u objects made; then presents, views and renders made %llu (the lazy log %u)\n",
        made, (unsigned long long)frames_made, lazy.count);
    for (uint32_t index = 0u; index < lazy.count; ++index) {
        printf("target sets' prewarms: made after them: %s\n", lazy.entries[index].name);
    }
    (void)fflush(stdout);
    assert(made > 0u && frames_made == 0u && lazy.count == 0u);
    close_window(&warm);
}

/* ------------------------------------------------------------------------------------ RFC 0033 phase 1a: when lit */

/* BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT: "0" (`always`) draws the twins on every frame with the bit, as 0.36.0 did, the
   switch the 0.36.0 checks above run with (main sets it); unset, the frame's lighting picks the twin or the plain file
   (phase 1a's checks below, which put it back to "0" when they end). */
static void twins_always(bool always) {
    set_env("BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT", always ? "0" : NULL);
}

/* A picture with the switch unset (`always` false) or at "0"; the switch unset after. */
static uint8_t *picture_switch(SmokeWindow *smoke, const Scene *scene, Tier tier, bool always) {
    twins_always(always);
    uint8_t *pixels = picture(smoke, scene, tier);
    twins_always(false);
    return pixels;
}

/* Which files a frame's lit batches drew: a render into a target through target view FRESH_VIEW, whose runtime is
   released first, so that the render makes every pipeline it draws with and the window's lazy creation log names them.
   The lean pipelines it made with a plain lean file in *plain and with a _lamps twin in *twins (asserted: a lean file
   is among them). Its picture in *pixels when `pixels` isn't NULL. */
#define FRESH_VIEW 3u
static LazyPipelines drawn_lazy;
static void draws_files(SmokeWindow *smoke, const Scene *scene, Tier tier, uint32_t *plain, uint32_t *twins,
    uint8_t **pixels) {
    LazyPipelines *const lazy_log = &drawn_lazy;
    lazy_take(smoke->window, lazy_log);
    assert(btbh_gpu_window_scene_release_target_view(smoke->window, FRESH_VIEW) == BTBH_GPU_OK);
    BTBHGPUScenePost post = scene->post;
    post.flags |= tier_flags(tier);
    BTBHGPUSceneTargetView view;
    memset(&view, 0, sizeof(view));
    view.view_id = FRESH_VIEW;
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_render_to_target_view(
        smoke->window,
        smoke->picture,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, PICTURE_SIZE, PICTURE_SIZE,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &post, &scene->instances[0][0], scene->count, scene->count, scene->batches,
        scene->scene_visibility, scene->shadow_visibility, scene->count,
        20u, 24u, 30u, 255u, &view, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "a fresh view: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    lazy_take(smoke->window, lazy_log);
    const uint32_t lean = lazy_named(lazy_log, "production_model_lean");
    *twins = lazy_named(lazy_log, "_lamps");
    assert(lean > 0u && lean >= *twins);
    *plain = lean - *twins;
    if (pixels != NULL) {
        *pixels = read_texture(smoke->window, smoke->picture);
    }
}

/* Of the pipelines draws_files' last frame made, those named with `first` and with `second` (NULL: any). */
static uint32_t drawn_named(const char *first, const char *second) {
    uint32_t found = 0u;
    for (uint32_t index = 0u; index < drawn_lazy.count; ++index) {
        const char *name = drawn_lazy.entries[index].name;
        found += strstr(name, first) != NULL && (second == NULL || strstr(name, second) != NULL) ? 1u : 0u;
    }
    return found;
}

/* True when a frame's lit batches drew a _lamps twin, false when only plain lean files (draws_files). */
static bool draws_twin(SmokeWindow *smoke, const Scene *scene, Tier tier, uint8_t **pixels) {
    uint32_t plain = 0u;
    uint32_t twins = 0u;
    draws_files(smoke, scene, tier, &plain, &twins, pixels);
    return twins > 0u;
}

/* Asserts the file a frame drew (draws_twin) and says it. */
static void expect_file(const char *what, SmokeWindow *smoke, const Scene *scene, Tier tier, bool twin) {
    const bool drew_twin = draws_twin(smoke, scene, tier, NULL);
    printf("when lit, %s: drew %s (expected %s)\n", what, drew_twin ? "the twin" : "the plain file",
        twin ? "the twin" : "the plain file");
    (void)fflush(stdout);
    assert(drew_twin == twin);
}

/* Asserts that a frame drew both files (draws_files): the twin for its lens batches, the plain file for the rest (RFC
   0033 phase 1a, the 0.38.0 review's I2), and says it. */
static void expect_both_files(const char *what, SmokeWindow *smoke, const Scene *scene, Tier tier) {
    uint32_t plain = 0u;
    uint32_t twins = 0u;
    draws_files(smoke, scene, tier, &plain, &twins, NULL);
    printf("when lit, %s: drew %u pipelines with the plain file and %u with the twin (expected both)\n", what, plain,
        twins);
    (void)fflush(stdout);
    assert(plain > 0u && twins > 0u);
}

/* Three frames of a scene with the bit: the plain lean file's without it (`lean`), the frame the lighting picks
   (`picked`, the switch unset) and the twin's (`twin`, at "0"), each a render into a target. */
typedef struct WhenLitPictures {
    uint8_t *lean;
    uint8_t *picked;
    uint8_t *twin;
} WhenLitPictures;

static WhenLitPictures when_lit_pictures(SmokeWindow *smoke, const Scene *scene) {
    WhenLitPictures pictures;
    pictures.lean = picture(smoke, scene, TIER_LEAN);
    pictures.picked = picture_switch(smoke, scene, TIER_LAMPS, false);
    pictures.twin = picture_switch(smoke, scene, TIER_LAMPS, true);
    return pictures;
}

static void free_when_lit(WhenLitPictures *pictures) {
    free(pictures->lean);
    free(pictures->picked);
    free(pictures->twin);
}

/* Lamp lenses like Be The Bullet Hell v2's shop signs (the delta review's N1: its signs are kit pieces, which take
   the height fade's band and the depth prepass), each a lens batch (detail pattern 6) that a frame lit by window_glow
   alone draws with the twin in another slot: faded (the twin's _fade file at LESS), prepassed (the twin at LESS_EQUAL
   after the prepass), both (the fade's prepass, the twin at EQUAL) and transparent (the twin in the transparent pass).
   The pipeline each takes, by the lazy log's name: its file and its depth test (NULL: any). */
typedef enum SignKind {
    SIGN_FADED = 0,
    SIGN_PREPASSED = 1,
    SIGN_FADED_PREPASSED = 2,
    SIGN_TRANSPARENT = 3,
    SIGN_KIND_COUNT = 4
} SignKind;
static const char *const sign_names[SIGN_KIND_COUNT] = {"faded", "prepassed", "faded and prepassed", "transparent"};
static const char *const sign_files[SIGN_KIND_COUNT] = {
    "_lamps_fade.frag", "_lamps.frag", "_lamps.frag", "_lamps.frag",
};
static const char *const sign_depths[SIGN_KIND_COUNT] = {"depth=lt+w", "depth=le ", "depth=eq ", NULL};

/* Adds a sign of `kind` at (x, y, z), a cube `size` across; a faded one cut above a fifth of its height over its
   middle. */
static uint32_t add_sign(const SmokeWindow *smoke, Scene *scene, SignKind kind, float x, float y, float z, float size) {
    BTBHGPUSceneGeometryBatch sign = cube_batch(smoke);
    sign.detail_parameters[2] = 3.0f;
    sign.detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_LAMP_LENS;
    const bool faded = kind == SIGN_FADED || kind == SIGN_FADED_PREPASSED;
    if (faded) {
        sign.flags2 = (uint8_t)(sign.flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE);
    }
    if (kind == SIGN_PREPASSED || kind == SIGN_FADED_PREPASSED) {
        sign.flags2 = (uint8_t)(sign.flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS);
    }
    if (kind == SIGN_TRANSPARENT) {
        sign.transparency_enabled = 1u;
        sign.albedo_alpha = 170u;
        sign.spot_shadow_visible = 0u;
    }
    static const float neon[4] = {0.4f, 0.9f, 1.0f, 1.0f};
    const uint32_t index = scene_add(scene, sign, x, y, z, size, size, size, neon);
    if (faded) {
        scene->instances[index][21] = y + 0.2f * size;
        scene->instances[index][22] = 1.0f;
    }
    return index;
}

/* A storm's day (the 0.38.0 review's I2: Be The Bullet Hell v2's storm mood keeps its panes, so window_glow, at 0.3 by
   day, as its golden hour does): a lamp lens (detail pattern 6) in view of the slab's camera (`kaiju`: the kaiju's)
   and window_glow 0.3, nothing else lit. With the bit and the switch unset its lens batch draws the twin, the rest the
   plain file. */
static void storm_day(const SmokeWindow *smoke, bool kaiju, Scene *scene) {
    BTBHGPUSceneGeometryBatch head = cube_batch(smoke);
    head.detail_parameters[2] = 3.0f;
    head.detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_LAMP_LENS;
    static const float bulb[4] = {1.0f, 0.9f, 0.6f, 1.0f};
    if (kaiju) {
        scene_add(scene, head, -1.6f, 0.4f, 2.2f, 0.6f, 0.6f, 0.6f, bulb);
    } else {
        scene_add(scene, head, -1.2f, 1.0f, 0.2f, 0.5f, 0.5f, 0.5f, bulb);
    }
    /* (And a lens of each sign kind, round the camera's view.) */
    static const float slab_spots[SIGN_KIND_COUNT][3] = {
        {-0.4f, 0.5f, -1.6f}, {-4.4f, 0.5f, -1.2f}, {-0.4f, 0.5f, 1.4f}, {-4.2f, 0.5f, 1.8f},
    };
    static const float kaiju_spots[SIGN_KIND_COUNT][3] = {
        {1.8f, 0.5f, -0.6f}, {2.6f, 0.5f, 1.8f}, {-0.8f, 0.5f, 2.4f}, {-1.0f, 0.5f, -0.4f},
    };
    for (uint32_t kind = 0u; kind < SIGN_KIND_COUNT; ++kind) {
        const float *spot = kaiju ? kaiju_spots[kind] : slab_spots[kind];
        add_sign(smoke, scene, (SignKind)kind, spot[0], spot[1], spot[2], 0.35f);
    }
    scene->lighting.window_glow = 0.3f;
}

/* The identity phase 1a rests on: a frame with the bit that lights nothing draws its plain file in 0.38.0, the twin in
   0.36.0 (and with the switch at "0"); the two files' frames are the same bytes, or the flip shows. Every frame of
   these is drawn three ways: the plain file without the bit, the frame the lighting picks with it (the plain file: the
   same pipelines, so the same bytes, asserted) and the twin's with it at "0" (the question: the same bytes on Vulkan,
   counted and said frame by frame where not). The frames: the target sets' daylight scenes (the sun's shadow and the
   kaiju's share, each with no AO, the contact HBAO, its debug view, its mode 1, the SSAO, the reflections and the
   contact HBAO with them: _lean, _lean_spot and _lean_spot_targets), no shadow (_lean_unshadowed), as renders into a
   target, presents and presents of two views (8-bit); and gate A's scenes (the SH ambient's reflection, 0.36.0's 13
   pixels), the scene colour of 1280 x 720 presents (RGBA16F, before the tone map) under the four lights and four AO
   kinds, four views each, a pair apart drawn again as check_target_set_reflection does. Then every one of those frames
   on a storm's day (storm_day, the 0.38.0 review's I2): the frame the lighting picks draws its lens batch with the
   twin and the rest with the plain file; against the twins' frame (at "0") the same question, and against the frame
   without the bit the lens's glow shows (at least STORM_GLOW_TEXELS texels apart). */
#define STORM_GLOW_TEXELS 20u
static void check_when_lit_identity(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "BTBH mid tier smoke: nothing lit, the plain file against its twin");
    twins_always(false);
    static const char *const days[2] = {"nothing lit", "a storm's day"};
    uint32_t frames[2] = {0u, 0u};
    uint32_t apart_frames[2] = {0u, 0u};
    uint32_t apart_texels[2] = {0u, 0u};
    uint32_t glow_least = UINT32_MAX;
    /* The 8-bit frames: renders into a target, presents and presents of two views. */
    for (uint32_t storm = 0u; storm < 2u; ++storm) {
        for (uint32_t kaiju = 0u; kaiju < 3u; ++kaiju) {
            for (uint32_t kind = 0u; kind < TARGET_POST_COUNT; ++kind) {
                Scene scene;
                target_scene(&smoke, kaiju == 1u, (TargetPost)kind, &scene);
                if (kaiju == 2u) {
                    /* (No shadow at all: _lean_unshadowed.) */
                    scene.lighting.directional_shadow_enabled = 0u;
                }
                if (storm != 0u) {
                    storm_day(&smoke, kaiju == 1u, &scene);
                }
                static const char *const lights[3] = {"the sun's shadow", "the kaiju's share", "no shadow"};
                for (uint32_t way = 0u; way < 3u; ++way) {
                    static const char *const ways[3] = {"a render into a target", "a present",
                        "a present of two views"};
                    uint8_t *lean = NULL;
                    uint8_t *picked = NULL;
                    uint8_t *twin = NULL;
                    uint32_t count = 0u;
                    size_t texels = (size_t)PICTURE_SIZE * PICTURE_SIZE;
                    if (way == 0u) {
                        lean = picture(&smoke, &scene, TIER_LEAN);
                        picked = picture_switch(&smoke, &scene, TIER_LAMPS, false);
                        twin = picture_switch(&smoke, &scene, TIER_LAMPS, true);
                    } else {
                        texels = (size_t)WINDOW_WIDTH * WINDOW_HEIGHT;
                        lean = target_window_frame(&smoke, &scene, TIER_LEAN, way == 2u, &count);
                        picked = target_window_frame(&smoke, &scene, TIER_LAMPS, way == 2u, &count);
                        twins_always(true);
                        twin = target_window_frame(&smoke, &scene, TIER_LAMPS, way == 2u, &count);
                        twins_always(false);
                    }
                    uint32_t same_file = 0u;
                    uint32_t across = 0u;
                    int largest = 0;
                    for (size_t index = 0u; index < texels; ++index) {
                        same_file += memcmp(lean + index * 4u, picked + index * 4u, 4u) != 0 ? 1u : 0u;
                        if (memcmp(picked + index * 4u, twin + index * 4u, 4u) != 0) {
                            across += 1u;
                            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                                const int d = abs((int)picked[index * 4u + channel] - (int)twin[index * 4u + channel]);
                                largest = d > largest ? d : largest;
                            }
                        }
                    }
                    /* (The HBAO's debug view shows the occlusion, not the colour: no glow to see.) */
                    const bool glow_shown = storm != 0u && kind != TARGET_POST_CONTACT_DEBUG;
                    if ((storm == 0u && same_file != 0u) || (glow_shown && same_file < STORM_GLOW_TEXELS) ||
                        across != 0u) {
                        printf("%s, %s, %s, %s: the frame with the bit against without, %u texels apart; against "
                               "the twins' frame, %u texels apart (largest %d levels)\n",
                            days[storm], lights[kaiju], target_post_names[kind], ways[way], same_file, across,
                            largest);
                        (void)fflush(stdout);
                    }
                    if (storm == 0u) {
                        assert(same_file == 0u);
                    } else if (glow_shown) {
                        assert(same_file >= STORM_GLOW_TEXELS);
                        glow_least = same_file < glow_least ? same_file : glow_least;
                    }
                    frames[storm] += 1u;
                    apart_frames[storm] += across != 0u ? 1u : 0u;
                    apart_texels[storm] += across;
                    free(lean);
                    free(picked);
                    free(twin);
                }
            }
        }
    }
    printf("nothing lit, the 8-bit frames: %u frames, the plain file with the bit the same bytes as without it in "
           "each; against the twin, %u frames apart (%u texels)\n", frames[0], apart_frames[0], apart_texels[0]);
    printf("a storm's day, the 8-bit frames: %u frames, the lens's glow at least %u texels from the frame without the "
           "bit in each but the HBAO's debug view; against the twins' frame, %u frames apart (%u texels)\n", frames[1],
        glow_least, apart_frames[1], apart_texels[1]);
    (void)fflush(stdout);
    /* Gate A's scenes, the scene colour. */
    BTBHGPUTextureReport texture_report;
    BTBHGPUTexture *frame = btbh_gpu_window_render_target_create(smoke.window, REFLECTION_WIDTH, REFLECTION_HEIGHT,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(frame != NULL);
    SDL_GPUTransferBuffer *transfer = download_buffer(smoke.window, REFLECTION_WIDTH * REFLECTION_HEIGHT * 8u);
    static const TargetPost kinds[4] = {TARGET_POST_NONE, TARGET_POST_CONTACT, TARGET_POST_HBAO, TARGET_POST_SSAO};
    uint32_t colour_frames[2] = {0u, 0u};
    uint32_t colour_apart_frames[2] = {0u, 0u};
    uint32_t colour_apart_texels[2] = {0u, 0u};
    uint32_t colour_largest[2] = {0u, 0u};
    uint32_t tried_again[2] = {0u, 0u};
    uint32_t colour_glow_least = UINT32_MAX;
    for (uint32_t storm = 0u; storm < 2u; ++storm) {
        for (uint32_t light = 0u; light < REFLECTION_LIGHT_COUNT; ++light) {
            for (uint32_t index = 0u; index < 4u; ++index) {
                for (uint32_t view = 0u; view < 4u; ++view) {
                    Scene scene;
                    reflection_scene(&smoke, (ReflectionLight)light, kinds[index], view, &scene);
                    if (storm != 0u) {
                        storm_day(&smoke, light == REFLECTION_KAIJU || light == REFLECTION_KAIJU_SHARE, &scene);
                    }
                    uint32_t texel = 0u;
                    uint32_t count = 0u;
                    uint32_t largest = 0u;
                    uint32_t same_file = 0u;
                    uint32_t across = 0u;
                    uint32_t tries = 0u;
                    uint8_t *lean = NULL;
                    uint8_t *picked = NULL;
                    uint8_t *twin = NULL;
                    for (;;) {
                        lean = scene_colour_bytes(&smoke, &scene, TIER_LEAN, frame, transfer, &texel, &count);
                        picked = scene_colour_bytes(&smoke, &scene, TIER_LAMPS, frame, transfer, &texel, &count);
                        twins_always(true);
                        twin = scene_colour_bytes(&smoke, &scene, TIER_LAMPS, frame, transfer, &texel, &count);
                        twins_always(false);
                        uint32_t unused = 0u;
                        same_file = scene_colour_apart(lean, picked, texel, &unused);
                        across = scene_colour_apart(picked, twin, texel, &largest);
                        tries += 1u;
#if defined(__APPLE__)
                        /* (Metal's fast math may contract the two files differently, so the twins' frame isn't held
                           to the plain file's bytes there (below): only the bit's own question waits for a later try.
                           Until 0.40.0 a pair apart there took all 16 tries, about 3 s each.) */
                        const bool settled = storm == 0u ? same_file == 0u : true;
#else
                        const bool settled = storm == 0u ? (same_file == 0u && across == 0u) : across == 0u;
#endif
                        if (settled || tries == REFLECTION_TRIES) {
                            break;
                        }
                        free(lean);
                        free(picked);
                        free(twin);
                        SDL_Delay(REFLECTION_PAUSE_MS);
                    }
                    if ((storm == 0u && same_file != 0u) || (storm != 0u && same_file < STORM_GLOW_TEXELS) ||
                        across != 0u) {
                        printf("%s, the reflection, %s, %s, view %u: the frame with the bit against without, %u "
                               "texels of the scene colour apart; against the twins' frame, %u texels apart (up to %u "
                               "units in the last place), in %u tries\n",
                            days[storm], reflection_light_names[light], target_post_names[kinds[index]], view,
                            same_file, across, largest, tries);
                        (void)fflush(stdout);
                    } else if (tries > 1u) {
                        tried_again[storm] += 1u;
                    }
                    if (storm == 0u) {
                        assert(same_file == 0u);
                    } else {
                        assert(same_file >= STORM_GLOW_TEXELS);
                        colour_glow_least = same_file < colour_glow_least ? same_file : colour_glow_least;
                    }
                    char name[96];
                    (void)snprintf(name, sizeof(name), "whenlit-%s%u-%u-%u-plain", storm != 0u ? "storm-" : "", light,
                        index, view);
                    dump_scene_colour(name, picked, texel);
                    (void)snprintf(name, sizeof(name), "whenlit-%s%u-%u-%u-twin", storm != 0u ? "storm-" : "", light,
                        index, view);
                    dump_scene_colour(name, twin, texel);
                    colour_frames[storm] += 1u;
                    colour_apart_frames[storm] += across != 0u ? 1u : 0u;
                    colour_apart_texels[storm] += across;
                    colour_largest[storm] = largest > colour_largest[storm] ? largest : colour_largest[storm];
                    free(lean);
                    free(picked);
                    free(twin);
                }
            }
        }
    }
    printf("nothing lit, the reflection: %u frames, %u x %u texels of the scene colour each, the plain file with the "
           "bit the same bytes as without it in each; against the twin, %u frames apart (%u texels, up to %u units in "
           "the last place; %u pairs the same on a later try)\n", colour_frames[0], REFLECTION_WIDTH,
        REFLECTION_HEIGHT, colour_apart_frames[0], colour_apart_texels[0], colour_largest[0], tried_again[0]);
    printf("a storm's day, the reflection: %u frames, the lens's glow at least %u texels of the scene colour from the "
           "frame without the bit in each; against the twins' frame, %u frames apart (%u texels, up to %u units in the "
           "last place; %u pairs the same on a later try)\n", colour_frames[1], colour_glow_least,
        colour_apart_frames[1], colour_apart_texels[1], colour_largest[1], tried_again[1]);
    (void)fflush(stdout);
#if defined(__APPLE__)
    /* (Metal's fast math may contract two files differently: said above, not asserted.) */
#else
    assert(apart_frames[0] == 0u && colour_apart_frames[0] == 0u);
    assert(apart_frames[1] == 0u && colour_apart_frames[1] == 0u);
#endif
    SDL_ReleaseGPUTransferBuffer(smoke.window->device->gpu, transfer);
    btbh_gpu_texture_destroy(frame);
    twins_always(true);
    close_window(&smoke);
}

/* The night's dark scene (no lamp, no point light) with `lamps` lamps and `points` point lights of energy 0, far apart
   over the slab. */
static void unlit_night(const SmokeWindow *smoke, uint32_t lamps, uint32_t points, Scene *scene) {
    night_scene(smoke, lamps, points, scene);
    for (uint32_t lamp = 0u; lamp < lamps; ++lamp) {
        scene->lighting.lamp_color_energy[lamp][3] = 0.0f;
    }
    for (uint32_t light = 0u; light < points; ++light) {
        scene->lighting.point_lights[light][7] = 0.0f;
    }
}

/* What the lit test counts, frame by frame: which file each frame drew (draws_twin), and its pixels: a lit frame's the
   twin's to the byte (the same file), and apart from the plain file's where its light shows; an unlit frame's the plain
   file's without the bit to the byte. */
static void check_when_lit_triggers(SmokeWindow *smoke) {
    twins_always(false);
    btbh_gpu_window_set_lazy_creation_log_enabled(smoke->window, 1u);
    Scene dark;
    night_scene(smoke, 0u, 0u, &dark);
    expect_file("no lamp, no point light, no glow", smoke, &dark, TIER_LAMPS, false);
    expect_file("the same with the bit off (no lean flag for the lamps)", smoke, &dark, TIER_LEAN, false);
    {
        WhenLitPictures pictures = when_lit_pictures(smoke, &dark);
        expect_same("when lit, nothing lit: the frame with the bit is the plain file's", pictures.picked,
            pictures.lean);
        free_when_lit(&pictures);
    }
    /* One lamp (energy 3 over the slab's corner); the same lamp at energy 0. */
    Scene lamp;
    night_scene(smoke, 1u, 0u, &lamp);
    expect_file("one lamp", smoke, &lamp, TIER_LAMPS, true);
    {
        WhenLitPictures pictures = when_lit_pictures(smoke, &lamp);
        expect_same("when lit, one lamp: the frame is the twin's", pictures.picked, pictures.twin);
        expect_apart("when lit, one lamp: its pool against the plain file", pictures.picked, pictures.lean, 200u);
        free_when_lit(&pictures);
    }
    Scene lamp_off;
    unlit_night(smoke, 1u, 0u, &lamp_off);
    expect_file("one lamp of energy 0", smoke, &lamp_off, TIER_LAMPS, false);
    /* One point light; at energy 0 (finite); a negative energy (darkening); energy 0 with a position that isn't finite
       (it adds nothing in the twin either: out of reach; the rule counts it). */
    Scene point;
    night_scene(smoke, 0u, 1u, &point);
    expect_file("one point light", smoke, &point, TIER_LAMPS, true);
    {
        WhenLitPictures pictures = when_lit_pictures(smoke, &point);
        expect_same("when lit, one point light: the frame is the twin's", pictures.picked, pictures.twin);
        expect_apart("when lit, one point light: its light against the plain file", pictures.picked, pictures.lean,
            100u);
        free_when_lit(&pictures);
    }
    Scene point_off;
    unlit_night(smoke, 0u, 1u, &point_off);
    expect_file("one point light of energy 0", smoke, &point_off, TIER_LAMPS, false);
    {
        WhenLitPictures pictures = when_lit_pictures(smoke, &point_off);
        expect_same("when lit, a point light of energy 0: the plain file's frame", pictures.picked, pictures.lean);
        free_when_lit(&pictures);
    }
    Scene point_negative = point;
    point_negative.lighting.point_lights[0][7] = -1.5f;
    expect_file("one point light of negative energy", smoke, &point_negative, TIER_LAMPS, true);
    {
        WhenLitPictures pictures = when_lit_pictures(smoke, &point_negative);
        expect_same("when lit, a negative point light: the frame is the twin's", pictures.picked, pictures.twin);
        expect_apart("when lit, a negative point light: its darkening against the plain file", pictures.picked,
            pictures.lean, 100u);
        free_when_lit(&pictures);
    }
    Scene point_infinite = point_off;
    point_infinite.lighting.point_lights[0][0] = INFINITY;
    expect_file("one point light of energy 0 at an infinite x", smoke, &point_infinite, TIER_LAMPS, true);
    /* Beyond the caps: sixteen lamps and point lights of energy 0, a seventeenth of each lit where it would show. */
    Scene beyond;
    unlit_night(smoke, 17u, 17u, &beyond);
    beyond.lighting.lamp_color_energy[16][3] = 3.0f;
    beyond.lighting.point_lights[16][7] = 2.0f;
    expect_file("sixteen lamps and point lights of energy 0, a seventeenth of each lit", smoke, &beyond, TIER_LAMPS,
        false);
    {
        WhenLitPictures pictures = when_lit_pictures(smoke, &beyond);
        expect_same("when lit, a seventeenth lamp and point light: the plain file's frame", pictures.picked,
            pictures.lean);
        free_when_lit(&pictures);
    }
    Scene sixteenth = beyond;
    sixteenth.lighting.lamp_color_energy[15][3] = 3.0f;
    expect_file("the sixteenth lamp lit too", smoke, &sixteenth, TIER_LAMPS, true);
    Scene sixteenth_point = beyond;
    sixteenth_point.lighting.point_lights[15][7] = 2.0f;
    expect_file("the sixteenth point light lit too", smoke, &sixteenth_point, TIER_LAMPS, true);
    /* window_glow alone: without a lens batch (no batch reads it: the plain file), and with one (check_lens's scene:
       the 0.38.0 review's I2, the lens batch draws the twin, the rest the plain file); with a lamp of energy 0 too;
       with a lamp lit, the twin alone. Patterns 5 and 7 beside the lens aren't lenses. */
    Scene glow = dark;
    glow.lighting.window_glow = 2.0f;
    expect_file("window_glow alone, no lens batch", smoke, &glow, TIER_LAMPS, false);
    {
        WhenLitPictures pictures = when_lit_pictures(smoke, &glow);
        expect_same("when lit, window_glow alone, no lens batch: the plain file's frame", pictures.picked,
            pictures.lean);
        expect_same("when lit, window_glow alone, no lens batch: the twin's frame", pictures.picked, pictures.twin);
        free_when_lit(&pictures);
    }
    Scene lens;
    night_scene(smoke, 0u, 0u, &lens);
    BTBHGPUSceneGeometryBatch head = cube_batch(smoke);
    head.detail_parameters[2] = 3.0f;
    head.detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_LAMP_LENS;
    const float bulb[4] = {1.0f, 0.9f, 0.6f, 1.0f};
    scene_add(&lens, head, -1.2f, 1.0f, 0.2f, 0.5f, 0.5f, 0.5f, bulb);
    expect_file("a lens batch, window_glow 0", smoke, &lens, TIER_LAMPS, false);
    lens.lighting.window_glow = 2.0f;
    expect_both_files("a lens batch, window_glow 2", smoke, &lens, TIER_LAMPS);
    {
        WhenLitPictures pictures = when_lit_pictures(smoke, &lens);
        expect_same("when lit, the lens's glow: the frame is the twin's", pictures.picked, pictures.twin);
        expect_apart("when lit, the lens's glow against the plain file", pictures.picked, pictures.lean, 50u);
        free_when_lit(&pictures);
    }
    Scene lens_dark_lamp = lens;
    lens_dark_lamp.lighting.lamp_count = 1u;
    memcpy(lens_dark_lamp.lighting.lamp_position_reach[0], lamp.lighting.lamp_position_reach[0], 4u * sizeof(float));
    memcpy(lens_dark_lamp.lighting.lamp_color_energy[0], lamp.lighting.lamp_color_energy[0], 4u * sizeof(float));
    lens_dark_lamp.lighting.lamp_color_energy[0][3] = 0.0f;
    expect_both_files("a lens batch, window_glow 2, a lamp of energy 0", smoke, &lens_dark_lamp, TIER_LAMPS);
    Scene lens_lamp = lens_dark_lamp;
    lens_lamp.lighting.lamp_color_energy[0][3] = 3.0f;
    {
        uint32_t plain = 0u;
        uint32_t twins = 0u;
        draws_files(smoke, &lens_lamp, TIER_LAMPS, &plain, &twins, NULL);
        printf("when lit, a lens batch, window_glow 2, a lamp lit: %u pipelines with the plain file, %u with the twin "
               "(expected the twin alone)\n", plain, twins);
        (void)fflush(stdout);
        assert(plain == 0u && twins > 0u);
        WhenLitPictures pictures = when_lit_pictures(smoke, &lens_lamp);
        expect_same("when lit, the lens's glow and a lamp: the frame is the twin's", pictures.picked, pictures.twin);
        free_when_lit(&pictures);
    }
    Scene not_lens = lens;
    not_lens.batches[not_lens.count - 1u].detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_GLASS;
    expect_file("window_glow 2, a glass batch (pattern 5)", smoke, &not_lens, TIER_LAMPS, false);
    not_lens.batches[not_lens.count - 1u].detail_parameters[2] = 0.0f;
    not_lens.batches[not_lens.count - 1u].detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_FACADE_WEATHER;
    expect_file("window_glow 2, a facade weather batch (pattern 7)", smoke, &not_lens, TIER_LAMPS, false);
    /* A lens like v2's signs (add_sign), at the lens's place, window_glow 2: the twin in the sign's slot, the plain
       file for the rest; the twins' frame to the byte, the glow apart from the plain file. */
    for (uint32_t kind = 0u; kind < SIGN_KIND_COUNT; ++kind) {
        Scene sign;
        night_scene(smoke, 0u, 0u, &sign);
        add_sign(smoke, &sign, (SignKind)kind, -1.2f, 1.0f, 0.2f, 0.5f);
        sign.lighting.window_glow = 2.0f;
        char what[160];
        (void)snprintf(what, sizeof(what), "a %s lens batch, window_glow 2", sign_names[kind]);
        expect_both_files(what, smoke, &sign, TIER_LAMPS);
        const uint32_t slot = drawn_named(sign_files[kind], sign_depths[kind]);
        const char *const depth = sign_depths[kind] != NULL ? sign_depths[kind] : "";
        printf("when lit, a %s lens batch: %u twin pipelines named %s%s%s\n", sign_names[kind], slot,
            sign_files[kind], sign_depths[kind] != NULL ? " and " : "", depth);
        (void)fflush(stdout);
        assert(slot > 0u);
        WhenLitPictures pictures = when_lit_pictures(smoke, &sign);
        (void)snprintf(what, sizeof(what), "when lit, a %s lens's glow: the frame is the twin's", sign_names[kind]);
        expect_same(what, pictures.picked, pictures.twin);
        (void)snprintf(what, sizeof(what), "when lit, a %s lens's glow against the plain file", sign_names[kind]);
        expect_apart(what, pictures.picked, pictures.lean, 20u);
        free_when_lit(&pictures);
    }
    /* The night of check_lamps (12 lamps, 6 point lights), in each lean set: the twin's frame, 0.36.0's. */
    Scene night;
    night_scene(smoke, 12u, 6u, &night);
    expect_file("the night", smoke, &night, TIER_LAMPS, true);
    {
        WhenLitPictures pictures = when_lit_pictures(smoke, &night);
        expect_same("when lit, the night: the frame is the twin's", pictures.picked, pictures.twin);
        free_when_lit(&pictures);
    }
    Scene night_sun = night;
    sun_shadow(&night_sun.lighting);
    Scene night_kaiju = night;
    const float middle[3] = {-2.0f, 0.7f, -1.0f};
    kaiju_spot(&night_kaiju.lighting, middle, 0.8f);
    Scene night_targets = night_kaiju;
    hbao_on(&night_targets.post);
    const Scene *sets[3] = {&night_sun, &night_kaiju, &night_targets};
    static const char *const set_names[3] = {"_lean_lamps", "_lean_spot_lamps", "_lean_spot_targets_lamps"};
    for (uint32_t set = 0u; set < 3u; ++set) {
        char what[96];
        (void)snprintf(what, sizeof(what), "the night, %s", set_names[set]);
        expect_file(what, smoke, sets[set], TIER_LAMPS, true);
        WhenLitPictures pictures = when_lit_pictures(smoke, sets[set]);
        (void)snprintf(what, sizeof(what), "when lit, the night (%s): the frame is the twin's", set_names[set]);
        expect_same(what, pictures.picked, pictures.twin);
        free_when_lit(&pictures);
        Scene day = *sets[set];
        day.lighting.lamp_count = 0u;
        day.lighting.point_light_count = 0u;
        (void)snprintf(what, sizeof(what), "the same without its lamps (%s's plain file)", set_names[set]);
        expect_file(what, smoke, &day, TIER_LAMPS, false);
    }
    /* The bit off by its own switch: no twin, lit or not. */
    set_env("BTBH_GPU_SCENE_LEAN_LAMPS", "0");
    expect_file("BTBH_GPU_SCENE_LEAN_LAMPS=0, the night", smoke, &night, TIER_LAMPS, false);
    set_env("BTBH_GPU_SCENE_LEAN_LAMPS", NULL);
    /* The switch's values on a frame that lights nothing: "0" (with trailing whitespace too) the twin, "1", another
       value or unset the plain file. */
    static const char *const values[6] = {"0", "0\r\n", "0 \t", "1", "yes", NULL};
    static const char *const shown[6] = {"\"0\"", "\"0\" with CR LF", "\"0\" with a space and a tab", "\"1\"",
        "\"yes\"", "unset"};
    for (uint32_t index = 0u; index < 6u; ++index) {
        set_env("BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT", values[index]);
        char what[96];
        (void)snprintf(what, sizeof(what), "nothing lit, BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT %s", shown[index]);
        expect_file(what, smoke, &dark, TIER_LAMPS, index < 3u);
    }
    btbh_gpu_window_set_lazy_creation_log_enabled(smoke->window, 0u);
    twins_always(true);
}

/* A present of two views (two_views's halves), each with its own lighting. */
static BTBHGPUResult present_views_lit(SmokeWindow *smoke, const Scene *scene, Tier tier,
    const BTBHGPUSceneLighting *first, const BTBHGPUSceneLighting *second) {
    BTBHGPUScenePost post = scene->post;
    post.flags |= tier_flags(tier);
    BTBHGPUSceneView views[2];
    two_views(scene, views);
    views[0].lighting = first;
    views[1].lighting = second;
    BTBHGPUSceneViewReport view_reports[2];
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = btbh_gpu_window_scene_present_views(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT, views, 2u, &scene->lighting, &post,
        &scene->instances[0][0], scene->count, scene->count, scene->batches, NULL, NULL, scene->count,
        20u, 24u, 30u, 255u, view_reports, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "views: %s\n", report.message);
    } else {
        BTBHGPUTextureReport copied;
        assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    }
    return result;
}

/* A present of two views, one lit and one not, draws the twins in both; neither lit, the plain file. Each view's own
   lighting (the call's unlit). */
static void check_when_lit_views(SmokeWindow *smoke) {
    twins_always(false);
    Scene dark;
    night_scene(smoke, 0u, 0u, &dark);
    Scene lit;
    night_scene(smoke, 12u, 6u, &lit);
    uint8_t *frames[5];
    const BTBHGPUSceneLighting *pairs[5][2] = {
        {&lit.lighting, &dark.lighting}, {&lit.lighting, &dark.lighting}, {&dark.lighting, &lit.lighting},
        {&dark.lighting, &dark.lighting}, {&dark.lighting, &dark.lighting},
    };
    static const Tier tiers[5] = {TIER_LAMPS, TIER_LAMPS, TIER_LAMPS, TIER_LAMPS, TIER_LEAN};
    static const bool always[5] = {false, true, false, false, false};
    for (uint32_t index = 0u; index < 5u; ++index) {
        twins_always(always[index]);
        assert(present_views_lit(smoke, &dark, tiers[index], pairs[index][0], pairs[index][1]) == BTBH_GPU_OK);
        twins_always(false);
        frames[index] = read_texture(smoke->window, smoke->frame);
    }
    expect_same_frame("when lit, two views, the first lit: the frame is the twin's", frames[0], frames[1]);
    uint32_t apart = 0u;
    for (size_t index = 0u; index < (size_t)WINDOW_WIDTH * WINDOW_HEIGHT; ++index) {
        apart += memcmp(frames[0] + index * 4u, frames[3] + index * 4u, 4u) != 0 ? 1u : 0u;
    }
    printf("when lit, two views, the first lit: %u texels apart from neither lit\n", apart);
    (void)fflush(stdout);
    assert(apart >= 200u);
    expect_same_frame("when lit, two views, neither lit: the plain file's frame", frames[3], frames[4]);
    for (uint32_t index = 0u; index < 5u; ++index) {
        free(frames[index]);
    }
    twins_always(true);
}

/* Target view 1's render (a runtime of its own). */
static BTBHGPUResult render_view(SmokeWindow *smoke, const Scene *scene, Tier tier) {
    BTBHGPUScenePost post = scene->post;
    post.flags |= tier_flags(tier);
    BTBHGPUSceneTargetView view;
    memset(&view, 0, sizeof(view));
    view.view_id = 1u;
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_render_to_target_view(
        smoke->window, smoke->picture,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, PICTURE_SIZE, PICTURE_SIZE,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &post, &scene->instances[0][0], scene->count, scene->count, scene->batches,
        scene->scene_visibility, scene->shadow_visibility, scene->count,
        20u, 24u, 30u, 255u, &view, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "target view 1: %s\n", report.message);
    }
    return result;
}

static uint32_t prewarm_view(SmokeWindow *smoke, const Scene *scene, Tier tier) {
    BTBHGPUScenePost post = scene->post;
    post.flags |= tier_flags(tier);
    BTBHGPUSceneTargetView view;
    memset(&view, 0, sizeof(view));
    view.view_id = 1u;
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_prewarm_render_to_target_view(
        smoke->window, smoke->picture,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, PICTURE_SIZE, PICTURE_SIZE, &scene->lighting, &post, scene->batches, scene->count,
        &view, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "prewarm, target view 1: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    return report.prewarm_created_count;
}

/* The prewarm's frames (prewarm_scene's, every vertex kind; the sun's shadow, and the kaiju's share with HBAO) by day:
   no lamp, no point light. */
static void prewarm_day(const SmokeWindow *smoke, bool kaiju, Scene *scene) {
    prewarm_scene(smoke, kaiju, scene);
    scene->lighting.lamp_count = 0u;
    scene->lighting.point_light_count = 0u;
}

/* The prewarms' sets with the bit (the 0.38.0 review's N5: every lean file): prewarm_scene's frames under the sun's
   shadow (_lean), the kaiju's share with HBAO (_lean_spot_targets, three targets) and without AO (_lean_spot, one), no
   shadow (_lean_unshadowed); and FSR 3's six targets under the sun's shadow (_lean) and the kaiju's share with HBAO
   (_lean_spot_targets), the window's frames at FSR3_RENDER_WIDTH x FSR3_RENDER_HEIGHT (its presents and prewarm here;
   the views and renders into a target take the other sets). Each with a lamp lens (storm_day's, window_glow 0 until a
   step lights it). */
typedef enum PrewarmSet {
    PREWARM_SET_SUN = 0,
    PREWARM_SET_SPOT_TARGETS = 1,
    PREWARM_SET_SPOT = 2,
    PREWARM_SET_UNSHADOWED = 3,
    PREWARM_SET_FSR3_SUN = 4,
    PREWARM_SET_FSR3_SPOT_TARGETS = 5,
    PREWARM_SET_COUNT = 6
} PrewarmSet;

static const char *const prewarm_set_names[PREWARM_SET_COUNT] = {
    "_lean", "_lean_spot_targets", "_lean_spot", "_lean_unshadowed", "FSR 3's _lean", "FSR 3's _lean_spot_targets",
};

#define FSR3_RENDER_WIDTH 128u
#define FSR3_RENDER_HEIGHT 72u

static bool prewarm_set_fsr3(PrewarmSet set) {
    return set == PREWARM_SET_FSR3_SUN || set == PREWARM_SET_FSR3_SPOT_TARGETS;
}

/* The set's frame at night (prewarm_scene's twelve lamps and six point lights) or by day (none). */
static void prewarm_set_scene(const SmokeWindow *smoke, PrewarmSet set, bool night, Scene *scene) {
    const bool kaiju =
        set == PREWARM_SET_SPOT_TARGETS || set == PREWARM_SET_SPOT || set == PREWARM_SET_FSR3_SPOT_TARGETS;
    prewarm_scene(smoke, kaiju, scene);
    if (set == PREWARM_SET_SPOT) {
        /* (No AO: one colour target.) */
        scene->post = base_post();
    } else if (set == PREWARM_SET_UNSHADOWED) {
        scene->lighting.directional_shadow_enabled = 0u;
    }
    if (prewarm_set_fsr3(set)) {
        BTBHGPUScenePost *post = &scene->post;
        post->upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR3;
        post->temporal_camera_near = 0.1f;
        post->temporal_camera_far = 100.0f;
        post->temporal_vertical_fov = 0.7f;
        post->temporal_frame_seconds = 1.0f / 60.0f;
        post->temporal_meters_per_unit = 1.0f;
        post->temporal_reactive_scale = 0.3f;
    }
    storm_day(smoke, false, scene);
    scene->lighting.window_glow = 0.0f;
    if (!night) {
        scene->lighting.lamp_count = 0u;
        scene->lighting.point_light_count = 0u;
    }
}

/* The window's prewarm of an FSR 3 set (at FSR 3's render size); its objects. */
static uint32_t prewarm_fsr3(SmokeWindow *smoke, const Scene *scene, Tier tier) {
    BTBHGPUScenePost post = scene->post;
    post.flags |= tier_flags(tier);
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_prewarm(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, FSR3_RENDER_WIDTH, FSR3_RENDER_HEIGHT, &scene->lighting, &post, scene->batches,
        scene->count, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "prewarm, FSR 3: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
#if !defined(__APPLE__)
    assert(report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3);
#endif
    return report.prewarm_created_count;
}

static void canvas_present(SmokeWindow *smoke);

/* An FSR 3 set's window frame (at FSR 3's render size), submitted by the canvas. */
static void present_fsr3(SmokeWindow *smoke, const Scene *scene, Tier tier) {
    BTBHGPUScenePost post = scene->post;
    post.flags |= tier_flags(tier);
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = smoke_present_instances(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, FSR3_RENDER_WIDTH, FSR3_RENDER_HEIGHT,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &post, &scene->instances[0][0], scene->count, scene->count, scene->batches, scene->count,
        20u, 24u, 30u, 255u, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "FSR 3 present: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
#if !defined(__APPLE__)
    assert(report.upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3);
#endif
    canvas_present(smoke);
}

/* The prewarms with the bit make both blocks: on a window prewarmed by day (its frames light nothing) and on one
   prewarmed at night, the window's, views', render into a target's and target view's prewarms of each set's frame
   (FSR 3's: the window's); then a day of flips (unlit, lit, unlit, dusk with the lamps' energy rising from 0, a flash,
   a storm's glow on the lens (lens batches the twin, the rest the plain file), unlit again), through presents,
   presents of two views (one view lit, then neither), renders into a target and renders through the target view (FSR
   3's: presents), make 0 objects (the lazy creation log none). The counts: a prewarm with the bit against one without,
   by day, on fresh windows. With the switch at "0", a prewarm with the bit by day makes the twins alone, as 0.36.0 did
   (a later unlit frame without the bit then makes the plain files'). */
static void check_when_lit_prewarms(BTBHGPUDevice *device) {
    twins_always(false);
    BTBHGPUResult result = BTBH_GPU_OK;
    BTBHGPUSceneReport report;
    uint32_t counts[2][2] = {{0u, 0u}, {0u, 0u}};
    /* (Static: twenty-one scenes.) */
    static Scene night[PREWARM_SET_COUNT];
    static Scene day[PREWARM_SET_COUNT];
    static Scene steps[9];
    for (uint32_t at_night = 0u; at_night < 2u; ++at_night) {
        SmokeWindow warm = open_window(device, at_night != 0u ? "BTBH mid tier smoke: when lit, prewarmed at night"
                                                              : "BTBH mid tier smoke: when lit, prewarmed by day");
        btbh_gpu_window_set_lazy_creation_log_enabled(warm.window, 1u);
        for (uint32_t set = 0u; set < PREWARM_SET_COUNT; ++set) {
            prewarm_set_scene(&warm, (PrewarmSet)set, true, &night[set]);
            prewarm_set_scene(&warm, (PrewarmSet)set, false, &day[set]);
        }
        uint32_t made = 0u;
        for (uint32_t set = 0u; set < PREWARM_SET_COUNT; ++set) {
            const Scene *scene = at_night != 0u ? &night[set] : &day[set];
            if (prewarm_set_fsr3((PrewarmSet)set)) {
                made += prewarm_fsr3(&warm, scene, TIER_LAMPS);
                continue;
            }
            for (uint32_t kind = PREWARM_WINDOW; kind <= PREWARM_TARGET; ++kind) {
                made += prewarm(&warm, scene, TIER_LAMPS, (PrewarmKind)kind, &result, NULL);
                assert(result == BTBH_GPU_OK);
            }
            made += prewarm_view(&warm, scene, TIER_LAMPS);
        }
        /* (The lazy log records frames' pipelines, not a prewarm's. The day's lit and unlit frames making none is the
           proof that the prewarm made both blocks; check_when_lit_triggers shows which file each draws.) */
        static LazyPipelines lazy;
        lazy_take(warm.window, &lazy);
        assert(lazy.count == 0u);
        printf("when lit, prewarmed %s with the bit (%u sets, each with a lamp lens): %u objects\n",
            at_night != 0u ? "at night" : "by day", (unsigned)PREWARM_SET_COUNT, made);
        (void)fflush(stdout);
        const BTBHGPUCreationStats before = creation_stats();
        for (uint32_t set = 0u; set < PREWARM_SET_COUNT; ++set) {
            /* The day's lightings, in order. */
            for (uint32_t step = 0u; step < 9u; ++step) {
                steps[step] = day[set];
            }
            steps[1] = night[set];
            /* (Dusk: the twelve lamps' energy 0, then 0.5, then 3.) */
            for (uint32_t step = 3u; step <= 5u; ++step) {
                steps[step] = night[set];
                steps[step].lighting.point_light_count = 0u;
                for (uint32_t lamp = 0u; lamp < steps[step].lighting.lamp_count; ++lamp) {
                    steps[step].lighting.lamp_color_energy[lamp][3] = step == 3u ? 0.0f : (step == 4u ? 0.5f : 3.0f);
                }
            }
            /* (A flash: one point light by day.) */
            steps[6].lighting.point_light_count = 1u;
            memcpy(steps[6].lighting.point_lights[0], night[set].lighting.point_lights[0], 8u * sizeof(float));
            /* (A storm's day: the lens's glow alone, window_glow 0.3; the lens batch draws the twin, the rest the plain
               file.) */
            steps[7].lighting.window_glow = 0.3f;
            for (uint32_t step = 0u; step < 9u; ++step) {
                if (prewarm_set_fsr3((PrewarmSet)set)) {
                    present_fsr3(&warm, &steps[step], TIER_LAMPS);
                    continue;
                }
                assert(present_scene(&warm, &steps[step], TIER_LAMPS, &report) == BTBH_GPU_OK);
                assert(present_views_lit(&warm, &steps[step], TIER_LAMPS, &steps[step].lighting,
                    &day[set].lighting) == BTBH_GPU_OK);
                assert(present_views(&warm, &steps[step], TIER_LAMPS) == BTBH_GPU_OK);
                assert(render_scene(&warm, &steps[step], TIER_LAMPS, &report) == BTBH_GPU_OK);
                assert(render_view(&warm, &steps[step], TIER_LAMPS) == BTBH_GPU_OK);
            }
            lazy_take(warm.window, &lazy);
            printf("when lit, prewarmed %s: a day of flips in %s made %u pipelines (the lazy log)\n",
                at_night != 0u ? "at night" : "by day", prewarm_set_names[set], lazy.count);
            for (uint32_t index = 0u; index < lazy.count; ++index) {
                printf("when lit: made after the prewarms: %s\n", lazy.entries[index].name);
            }
            (void)fflush(stdout);
            assert(lazy.count == 0u);
        }
        const uint64_t frames_made = made_since(&before);
        printf("when lit, prewarmed %s: a day of flips (presents, views, renders, a target view; FSR 3's presents) "
               "made %llu objects\n", at_night != 0u ? "at night" : "by day", (unsigned long long)frames_made);
        (void)fflush(stdout);
        assert(frames_made == 0u);
        close_window(&warm);
    }
    /* The counts, by day, on fresh windows: the window's prewarm of the sun's frame without the bit, with it, and with
       it at "0" (the twins alone). */
    for (uint32_t arm = 0u; arm < 3u; ++arm) {
        SmokeWindow fresh = open_window(device, "BTBH mid tier smoke: when lit, a prewarm's count");
        Scene day_frame;
        prewarm_day(&fresh, false, &day_frame);
        twins_always(arm == 2u);
        const uint32_t made = prewarm(&fresh, &day_frame, arm == 0u ? TIER_LEAN : TIER_LAMPS, PREWARM_WINDOW, &result,
            NULL);
        twins_always(false);
        assert(result == BTBH_GPU_OK);
        static const char *const arms[3] = {"without the bit", "with the bit", "with the bit, the switch at 0"};
        printf("when lit, a window's prewarm of the sun's frame by day %s: %u objects\n", arms[arm], made);
        (void)fflush(stdout);
        if (arm < 2u) {
            counts[0][arm] = made;
        } else {
            counts[1][0] = made;
            /* (0.36.0's prewarm: the twins alone; a frame without the bit then makes the plain files'.) */
            btbh_gpu_window_set_lazy_creation_log_enabled(fresh.window, 1u);
            static LazyPipelines lazy;
            lazy_take(fresh.window, &lazy);
            const BTBHGPUCreationStats before = creation_stats();
            assert(present_scene(&fresh, &day_frame, TIER_LEAN, &report) == BTBH_GPU_OK);
            counts[1][1] = (uint32_t)pipelines_since(&before);
            lazy_take(fresh.window, &lazy);
            printf("when lit, the switch at 0: a frame without the bit after it made %u pipelines\n", counts[1][1]);
            (void)fflush(stdout);
            assert(counts[1][1] > 0u && lazy_named(&lazy, "_lamps") == 0u);
        }
        close_window(&fresh);
    }
    assert(counts[0][1] > counts[0][0] && counts[0][1] > counts[1][0]);
    twins_always(true);
}

/* ------------------------------------------------------------------------------------ missing files, refusals */

typedef struct FolderCopy {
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
    FolderCopy copy = {to, skipped, skipped_count, 0u};
    assert(SDL_EnumerateDirectory(BTBH_GPU_SMOKE_SHADER_DIR, copy_entry, &copy));
    return copy.copied;
}

static void remove_folder(const char *path) {
    (void)SDL_EnumerateDirectory(path, remove_entry, NULL);
    (void)SDL_RemovePath(path);
}

/* Review 1 (I1, N6): scene shaders older than 0.36.0 beside the fragment shader: this folder's copy without
   production_model_lean_spot_targets.frag (the marker), or BTBH_MID_TIER_STALE_SHADERS's folder (a 0.35.0 build's
   shaders, say). The contact HBAO frame writes every target, its picture the same bytes as the frame with all of them
   (BTBH_GPU_SCENE_READ_TARGETS=0); the HBAO's mode 1 and the SSAO keep their four; phase 1b's frame takes the old fall
   (the spot-off frame's bytes) instead of failing; the line is said once; a prewarm makes what the frames draw. */
static void check_stale_shaders(BTBHGPUDevice *device) {
    char folder[1024];
    const char *given = SDL_getenv("BTBH_MID_TIER_STALE_SHADERS");
    const bool copied = given == NULL || given[0] == '\0';
    if (copied) {
        (void)snprintf(folder, sizeof(folder), "%s/../btbh_mid_tier_smoke_stale", BTBH_GPU_SMOKE_SHADER_DIR);
        static const char *const without[1] = {"production_model_lean_spot_targets.frag"};
        const uint32_t files = copy_folder(folder, without, 1u);
        printf("stale shaders: a folder of %u files, without production_model_lean_spot_targets.frag\n", files);
    } else {
        (void)snprintf(folder, sizeof(folder), "%s", given);
        printf("stale shaders: BTBH_MID_TIER_STALE_SHADERS=%s\n", folder);
    }
    set_shader_dir(folder);
    SmokeWindow stale = open_window(device, "BTBH mid tier smoke: stale shaders");
    static const TargetPost kinds[4] = {TARGET_POST_CONTACT, TARGET_POST_CONTACT_DEBUG, TARGET_POST_HBAO,
        TARGET_POST_SSAO};
    static const uint32_t counts[4] = {5u, 5u, 4u, 4u};
    uint32_t frames = 0u;
    Capture capture = capture_begin();
    for (uint32_t tier = TIER_FULL; tier <= TIER_LEAN; ++tier) {
        for (uint32_t kaiju = 0u; kaiju < 2u; ++kaiju) {
            for (uint32_t index = 0u; index < 4u; ++index) {
                Scene scene;
                target_scene(&stale, kaiju != 0u, kinds[index], &scene);
                char what[160];
                (void)snprintf(what, sizeof(what), "stale shaders, %s, %s, %s", tier_name((Tier)tier),
                    kaiju != 0u ? "the kaiju's share" : "the sun's shadow", target_post_names[kinds[index]]);
                uint32_t set_count = 0u;
                uint32_t all_count = 0u;
                check_target_frame(&stale, &scene, (Tier)tier, false, false, what, &set_count, &all_count);
                assert(set_count == counts[index] && all_count == 5u);
                frames += 2u;
            }
        }
    }
    /* Phase 1b's frame: the old fall, the spot-off frame's bytes (its own line was said by check_spot_targets). */
    for (uint32_t occlusion = 0u; occlusion < 2u; ++occlusion) {
        Scene scene;
        Scene off;
        spot_scene(&stale, true, &scene);
        spot_scene(&stale, false, &off);
        if (occlusion == 0u) {
            hbao_on(&scene.post);
            hbao_on(&off.post);
        } else {
            ssao_on(&scene.post);
            ssao_on(&off.post);
        }
        uint8_t *fall = picture(&stale, &scene, TIER_LEAN);
        uint8_t *spot_off = picture(&stale, &off, TIER_LEAN);
        char what[96];
        (void)snprintf(what, sizeof(what), "stale shaders, 1b, %s: the old fall against the spot off",
            occlusion == 0u ? "HBAO" : "SSAO");
        expect_same(what, fall, spot_off);
        free(fall);
        free(spot_off);
    }
    char *said = capture_end(&capture);
    const uint32_t lines = count_lines_with(said, "are older than 0.36.0");
    SDL_free(said);
    printf("stale shaders: %u frames as 0.35.0's targets and fall, the line said %u time(s)\n", frames + 4u, lines);
    assert(lines == 1u);
    close_window(&stale);
    /* The prewarm: in a window of its own, the contact HBAO's frames and phase 1b's; then the presents, views and
       renders make nothing. */
    SmokeWindow warm = open_window(device, "BTBH mid tier smoke: stale shaders, the prewarm");
    btbh_gpu_window_set_lazy_creation_log_enabled(warm.window, 1u);
    static Scene scenes[3];
    target_scene(&warm, false, TARGET_POST_CONTACT, &scenes[0]);
    target_scene(&warm, true, TARGET_POST_CONTACT, &scenes[1]);
    spot_scene(&warm, true, &scenes[2]);
    hbao_on(&scenes[2].post);
    BTBHGPUResult result = BTBH_GPU_OK;
    uint32_t made = 0u;
    for (uint32_t index = 0u; index < 3u; ++index) {
        for (uint32_t tier = TIER_FULL; tier <= TIER_LEAN; ++tier) {
            for (uint32_t kind = PREWARM_WINDOW; kind <= PREWARM_TARGET; ++kind) {
                made += prewarm(&warm, &scenes[index], (Tier)tier, (PrewarmKind)kind, &result, NULL);
                assert(result == BTBH_GPU_OK);
            }
        }
    }
    static LazyPipelines lazy;
    lazy_take(warm.window, &lazy);
    const BTBHGPUCreationStats before = creation_stats();
    BTBHGPUSceneReport report;
    for (uint32_t index = 0u; index < 3u; ++index) {
        for (uint32_t tier = TIER_FULL; tier <= TIER_LEAN; ++tier) {
            assert(present_scene(&warm, &scenes[index], (Tier)tier, &report) == BTBH_GPU_OK);
            assert(btbh_gpu_window_scene_opaque_target_count(warm.window) == (index < 2u ? 5u : 4u));
            assert(render_scene(&warm, &scenes[index], (Tier)tier, &report) == BTBH_GPU_OK);
            assert(present_views(&warm, &scenes[index], (Tier)tier) == BTBH_GPU_OK);
        }
    }
    const uint64_t frames_made = made_since(&before);
    lazy_take(warm.window, &lazy);
    printf("stale shaders: the prewarms made %u objects; then presents, views and renders made %llu (the lazy log "
        "%u)\n", made, (unsigned long long)frames_made, lazy.count);
    for (uint32_t index = 0u; index < lazy.count; ++index) {
        printf("stale shaders: made after the prewarms: %s\n", lazy.entries[index].name);
    }
    (void)fflush(stdout);
    assert(made > 0u && frames_made == 0u && lazy.count == 0u);
    close_window(&warm);
    set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    if (copied) {
        remove_folder(folder);
    }
}

/* A frame that needs a missing new file fails naming it (from 0.36.0); one that doesn't draws there. (Review 1, N6:
   without production_model_lean_spot_targets.frag itself the folder is older than 0.36.0, and phase 1b's frame takes
   the old fall: check_stale_shaders. Its lamp twin missing beside it fails the lamps' frame.) */
static void check_missing(BTBHGPUDevice *device) {
    char folder[1024];
    (void)snprintf(folder, sizeof(folder), "%s/../btbh_mid_tier_smoke_shaders", BTBH_GPU_SMOKE_SHADER_DIR);
    static const char *const without[2] = {
        "production_model_lean_unshadowed_lamps.frag", "production_model_lean_spot_targets_lamps.frag",
    };
    const uint32_t copied = copy_folder(folder, without, 2u);
    set_shader_dir(folder);
    SmokeWindow bare = open_window(device, "BTBH mid tier smoke: missing files");
    Scene night;
    night_scene(&bare, 12u, 6u, &night);
    Scene kaiju;
    spot_scene(&bare, true, &kaiju);
    hbao_on(&kaiju.post);
    BTBHGPUSceneReport report;
    static const char lamps_missing[] = ": production_model_lean_unshadowed_lamps.frag" SMOKE_SHADER_EXTENSION
        ", the lean scene shader, is missing (build the shaders from 0.36.0 or later)";
    static const char targets_missing[] = ": production_model_lean_spot_targets_lamps.frag" SMOKE_SHADER_EXTENSION
        ", the lean scene shader, is missing (build the shaders from 0.36.0 or later)";
    char lamps_path[1100];
    char targets_path[1100];
    (void)snprintf(lamps_path, sizeof(lamps_path), "%s/production_model_lean_unshadowed_lamps.frag%s", folder,
        SMOKE_SHADER_EXTENSION);
    (void)snprintf(targets_path, sizeof(targets_path), "%s/production_model_lean_spot_targets_lamps.frag%s", folder,
        SMOKE_SHADER_EXTENSION);
    assert(render_scene(&bare, &night, TIER_LEAN, &report) == BTBH_GPU_OK);
    assert(render_scene(&bare, &night, TIER_LAMPS, &report) == BTBH_GPU_INVALID_ARGUMENT);
    printf("missing: in a folder of %u files, a lean frame with the bit: %s\n", copied, report.message);
    assert(strstr(report.message, lamps_missing) != NULL);
    assert(smoke_message_names(report.message, sizeof(report.message), lamps_path));
    assert(present_scene(&bare, &night, TIER_LAMPS, &report) == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(report.message, lamps_missing) != NULL);
    BTBHGPUResult result = BTBH_GPU_OK;
    (void)prewarm(&bare, &night, TIER_LAMPS, PREWARM_WINDOW, &result, &report);
    assert(result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, lamps_missing) != NULL);
    assert(render_scene(&bare, &kaiju, TIER_LAMPS, &report) == BTBH_GPU_INVALID_ARGUMENT);
    printf("missing: phase 1b's frame with the bit: %s\n", report.message);
    assert(strstr(report.message, targets_missing) != NULL);
    assert(smoke_message_names(report.message, sizeof(report.message), targets_path));
    /* (With the switch at 0 it falls to _lean_unshadowed_lamps, missing too, and names that.) */
    set_env("BTBH_GPU_SCENE_LEAN_SPOT_TARGETS", "0");
    result = render_scene(&bare, &kaiju, TIER_LAMPS, &report);
    set_env("BTBH_GPU_SCENE_LEAN_SPOT_TARGETS", NULL);
    assert(result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, lamps_missing) != NULL);
    /* (Phase 1b's frame without the bit: its file is there.) */
    assert(render_scene(&bare, &kaiju, TIER_LEAN, &report) == BTBH_GPU_OK);
    /* (The full shaders' frames don't read the lean files.) */
    assert(render_scene(&bare, &night, TIER_FULL_BIT, &report) == BTBH_GPU_OK);
    /* RFC 0033 phase 1a, the switch unset: phase 1b's frame with the bit lights nothing, so it draws its plain file,
       which is there; the night with the bit still fails naming its twin, and so does the prewarm of the unlit frame
       with the bit, which makes the twins too. */
    twins_always(false);
    assert(render_scene(&bare, &kaiju, TIER_LAMPS, &report) == BTBH_GPU_OK);
    assert(render_scene(&bare, &night, TIER_LAMPS, &report) == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(report.message, lamps_missing) != NULL);
    (void)prewarm(&bare, &kaiju, TIER_LAMPS, PREWARM_WINDOW, &result, &report);
    printf("missing, when lit: phase 1b's unlit frame with the bit draws; its prewarm: %s\n", report.message);
    assert(result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, targets_missing) != NULL);
    twins_always(true);
    close_window(&bare);
    set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    remove_folder(folder);
    printf("missing: the frames that need a missing file fail naming it; the others draw\n");
}

static void cascades_on(BTBHGPUScenePost *post) {
    post->radiance_cascades.tier = BTBH_GPU_SCENE_RC_LOW;
    post->radiance_cascades.auto_frame_budget_milliseconds = 16.0f;
    post->radiance_cascades.indirect_intensity = 1.0f;
    post->radiance_cascades.hero_omni_emitter_index = -1;
    post->radiance_cascades.invalidate = 1u;
}

static void check_refusals(SmokeWindow *smoke) {
    Scene night;
    night_scene(smoke, 12u, 6u, &night);
    Scene cascades = night;
    cascades_on(&cascades.post);
    BTBHGPUSceneReport report;
    assert(render_scene(smoke, &cascades, TIER_LAMPS, &report) == BTBH_GPU_INVALID_ARGUMENT);
    printf("refused: the cascades with the lean flag and the bit: %s\n", report.message);
    assert(strstr(report.message, "radiance cascades") != NULL);
    BTBHGPUResult result = render_scene(smoke, &cascades, TIER_FULL_BIT, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "the bit alone with the cascades: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    Scene many = night;
    many.lighting.lamp_count = BTBH_GPU_SCENE_MAX_LAMPS + 1u;
    assert(render_scene(smoke, &many, TIER_LAMPS, &report) == BTBH_GPU_INVALID_ARGUMENT);
    printf("refused: %u lamps with the bit: %s\n", (unsigned)many.lighting.lamp_count, report.message);
    assert(render_scene(smoke, &many, TIER_FULL, &report) == BTBH_GPU_INVALID_ARGUMENT);
    assert(render_scene(smoke, &night, TIER_LAMPS, &report) == BTBH_GPU_OK);
    printf("refused: the cascades with the lean tier and the bit, 41 lamps; the bit alone with the cascades draws\n");
}

/* The debug switch BTBH_GPU_SCENE_LEAN_LAMPS. */
static void check_switch(SmokeWindow *smoke) {
    Scene night;
    night_scene(smoke, 12u, 6u, &night);
    uint8_t *full = picture(smoke, &night, TIER_FULL);
    uint8_t *plain = picture(smoke, &night, TIER_LEAN);
    uint8_t *twin = picture(smoke, &night, TIER_LAMPS);
    assert(memcmp(plain, twin, PICTURE_BYTES) != 0);
    set_env("BTBH_GPU_SCENE_LEAN_LAMPS", "1");
    uint8_t *plain_on = picture(smoke, &night, TIER_LEAN);
    uint8_t *full_on = picture(smoke, &night, TIER_FULL);
    set_env("BTBH_GPU_SCENE_LEAN_LAMPS", "0");
    uint8_t *twin_off = picture(smoke, &night, TIER_LAMPS);
    set_env("BTBH_GPU_SCENE_LEAN_LAMPS", "yes");
    uint8_t *plain_other = picture(smoke, &night, TIER_LEAN);
    uint8_t *twin_other = picture(smoke, &night, TIER_LAMPS);
    set_env("BTBH_GPU_SCENE_LEAN_LAMPS", "1\r\n");
    uint8_t *plain_crlf = picture(smoke, &night, TIER_LEAN);
    set_env("BTBH_GPU_SCENE_LEAN_LAMPS", NULL);
    expect_same("BTBH_GPU_SCENE_LEAN_LAMPS=1: a lean frame drawn with the twins", plain_on, twin);
    expect_same("BTBH_GPU_SCENE_LEAN_LAMPS=1: a full frame stays full", full_on, full);
    expect_same("BTBH_GPU_SCENE_LEAN_LAMPS=0: a lean frame with the bit drawn without", twin_off, plain);
    expect_same("BTBH_GPU_SCENE_LEAN_LAMPS=yes: the lean frame as asked", plain_other, plain);
    expect_same("BTBH_GPU_SCENE_LEAN_LAMPS=yes: the frame with the bit as asked", twin_other, twin);
    expect_same("BTBH_GPU_SCENE_LEAN_LAMPS=1 with CR LF", plain_crlf, twin);
    free(full);
    free(plain);
    free(twin);
    free(plain_on);
    free(full_on);
    free(twin_off);
    free(plain_other);
    free(twin_other);
    free(plain_crlf);
}

/* ------------------------------------------------------------------------------------ the cost log */

static char canvas_paths[3][1024];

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

/* A window frame without the copy (the canvas submits it). */
static BTBHGPUResult present_only(SmokeWindow *smoke, const Scene *scene, Tier tier, BTBHGPUSceneReport *report) {
    BTBHGPUScenePost post = scene->post;
    post.flags |= tier_flags(tier);
    memset(report, 0, sizeof(*report));
    return smoke_present_instances(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &post, &scene->instances[0][0], scene->count, scene->count, scene->batches, scene->count,
        20u, 24u, 30u, 255u, report);
}

/* The lines of `text` that start with `prefix`: how many, how many say tier=lean, how many tier=lean lamps=lean, how
   many tier=lean lamps=idle (RFC 0033 phase 1a: the bit set, nothing lit, the plain file drawn) and how many tier=lean
   lamps=glow (the lamp lens's glow alone with a lens batch among the call's, drawn or not: the lens batches drawn took
   the twin, the rest the plain file). */
static void cost_lines(const char *text, const char *prefix, uint32_t *lines, uint32_t *lean, uint32_t *lamps,
    uint32_t *idle, uint32_t *glow) {
    *lines = 0u;
    *lean = 0u;
    *lamps = 0u;
    *idle = 0u;
    *glow = 0u;
    const size_t prefix_length = strlen(prefix);
    const char *line = text;
    while (line != NULL && *line != '\0') {
        const char *end = strchr(line, '\n');
        const size_t length = end != NULL ? (size_t)(end - line) : strlen(line);
        if (length >= prefix_length && strncmp(line, prefix, prefix_length) == 0) {
            char copy[2048];
            const size_t kept = length < sizeof(copy) - 1u ? length : sizeof(copy) - 1u;
            memcpy(copy, line, kept);
            copy[kept] = '\0';
            *lines += 1u;
            *lean += strstr(copy, " tier=lean") != NULL ? 1u : 0u;
            *lamps += strstr(copy, " tier=lean lamps=lean") != NULL ? 1u : 0u;
            *idle += strstr(copy, " tier=lean lamps=idle") != NULL ? 1u : 0u;
            *glow += strstr(copy, " tier=lean lamps=glow") != NULL ? 1u : 0u;
            assert(strstr(copy, "lamps=lean") == NULL || strstr(copy, " tier=lean lamps=lean") != NULL);
            assert(strstr(copy, "lamps=idle") == NULL || strstr(copy, " tier=lean lamps=idle") != NULL);
            assert(strstr(copy, "lamps=glow") == NULL || strstr(copy, " tier=lean lamps=glow") != NULL);
        }
        line = end != NULL ? end + 1 : NULL;
    }
}

static void expect_lines_glow(const char *what, const char *said, const char *prefix, uint32_t lines, uint32_t lean,
    uint32_t lamps, uint32_t idle, uint32_t glow) {
    uint32_t got = 0u;
    uint32_t got_lean = 0u;
    uint32_t got_lamps = 0u;
    uint32_t got_idle = 0u;
    uint32_t got_glow = 0u;
    cost_lines(said, prefix, &got, &got_lean, &got_lamps, &got_idle, &got_glow);
    printf("cost log, %s: %u lines, %u with tier=lean, %u with lamps=lean, %u with lamps=idle, %u with lamps=glow\n",
        what, got, got_lean, got_lamps, got_idle, got_glow);
    (void)fflush(stdout);
    assert(got == lines && got_lean == lean && got_lamps == lamps && got_idle == idle && got_glow == glow);
}

static void expect_lines(const char *what, const char *said, const char *prefix, uint32_t lines, uint32_t lean,
    uint32_t lamps, uint32_t idle) {
    expect_lines_glow(what, said, prefix, lines, lean, lamps, idle, 0u);
}

/* A present of two views without the copy (the canvas submits it), each with its own lighting. */
static BTBHGPUResult present_views_only(SmokeWindow *smoke, const Scene *scene, Tier tier,
    const BTBHGPUSceneLighting *first, const BTBHGPUSceneLighting *second) {
    BTBHGPUScenePost post = scene->post;
    post.flags |= tier_flags(tier);
    BTBHGPUSceneView views[2];
    two_views(scene, views);
    views[0].lighting = first;
    views[1].lighting = second;
    BTBHGPUSceneViewReport view_reports[2];
    BTBHGPUSceneReport report;
    return btbh_gpu_window_scene_present_views(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, RENDER_WIDTH, RENDER_HEIGHT, views, 2u, &scene->lighting, &post,
        &scene->instances[0][0], scene->count, scene->count, scene->batches, NULL, NULL, scene->count,
        20u, 24u, 30u, 255u, view_reports, &report);
}

/* RFC 0033 phase 1a's lines (the switch unset): a lean frame with the bit says lamps=lean when it lights something the
   twins draw, lamps=idle when it draws the plain file; each trigger alone, and what doesn't count; a present of two
   views, one lit (lamps=lean) or neither (lamps=idle); a frozen frame (a present captured before the canvas) keeps
   lamps=idle or lamps=lean; renders into a target, their own lines; the switch's values. */
static void check_cost_log_when_lit(SmokeWindow *smoke, const Scene *night, const Scene *kaiju) {
    twins_always(false);
    BTBHGPUSceneReport report;
    Scene dark;
    night_scene(smoke, 0u, 0u, &dark);
    Scene lamp;
    night_scene(smoke, 1u, 0u, &lamp);
    Scene lamp_off;
    unlit_night(smoke, 1u, 0u, &lamp_off);
    Scene point;
    night_scene(smoke, 0u, 1u, &point);
    Scene point_off;
    unlit_night(smoke, 0u, 1u, &point_off);
    Scene point_negative = point;
    point_negative.lighting.point_lights[0][7] = -1.5f;
    Scene point_infinite = point_off;
    point_infinite.lighting.point_lights[0][0] = INFINITY;
    Scene beyond;
    unlit_night(smoke, 17u, 17u, &beyond);
    beyond.lighting.lamp_color_energy[16][3] = 3.0f;
    beyond.lighting.point_lights[16][7] = 2.0f;
    Scene glow = dark;
    glow.lighting.window_glow = 2.0f;
    /* (The 0.38.0 review's I2: a storm's day, a lamp lens and window_glow 0.3.) */
    Scene storm;
    day_scene(smoke, true, false, &storm);
    storm_day(smoke, false, &storm);
    /* (The delta review's N2: the lens batches hidden, as a sign off screen; the call's batches still hold them.) */
    Scene storm_hidden = storm;
    uint32_t hidden_lenses = 0u;
    for (uint32_t index = 0u; index < storm_hidden.count; ++index) {
        if (storm_hidden.batches[index].detail_parameters[3] == (float)BTBH_GPU_SCENE_DETAIL_LAMP_LENS) {
            storm_hidden.scene_visibility[index] = 0u;
            ++hidden_lenses;
        }
    }
    assert(hidden_lenses == 1u + SIGN_KIND_COUNT);
    Scene storm_lamp = storm;
    storm_lamp.lighting.lamp_count = 1u;
    memcpy(storm_lamp.lighting.lamp_position_reach[0], lamp.lighting.lamp_position_reach[0], 4u * sizeof(float));
    memcpy(storm_lamp.lighting.lamp_color_energy[0], lamp.lighting.lamp_color_energy[0], 4u * sizeof(float));
    const struct {
        const Scene *scene;
        Tier tier;
        uint32_t lean;
        uint32_t lamps;
        uint32_t idle;
        uint32_t glow;
        const char *what;
    } frames[] = {
        {night, TIER_LAMPS, 1u, 1u, 0u, 0u, "when lit, the night with the bit"},
        {&dark, TIER_LAMPS, 1u, 0u, 1u, 0u, "when lit, nothing lit with the bit"},
        {&dark, TIER_LEAN, 1u, 0u, 0u, 0u, "when lit, nothing lit without the bit"},
        {&dark, TIER_FULL_BIT, 0u, 0u, 0u, 0u, "when lit, nothing lit, a full frame with the bit"},
        {kaiju, TIER_LAMPS, 1u, 0u, 1u, 0u, "when lit, phase 1b's frame with the bit (nothing lit)"},
        {&lamp, TIER_LAMPS, 1u, 1u, 0u, 0u, "when lit, one lamp"},
        {&lamp_off, TIER_LAMPS, 1u, 0u, 1u, 0u, "when lit, one lamp of energy 0"},
        {&point, TIER_LAMPS, 1u, 1u, 0u, 0u, "when lit, one point light"},
        {&point_off, TIER_LAMPS, 1u, 0u, 1u, 0u, "when lit, one point light of energy 0"},
        {&point_negative, TIER_LAMPS, 1u, 1u, 0u, 0u, "when lit, a point light of negative energy"},
        {&point_infinite, TIER_LAMPS, 1u, 1u, 0u, 0u, "when lit, a point light at an infinite x"},
        {&beyond, TIER_LAMPS, 1u, 0u, 1u, 0u, "when lit, a seventeenth lamp and point light lit alone"},
        {&glow, TIER_LAMPS, 1u, 0u, 1u, 0u, "when lit, window_glow alone, no lens batch"},
        {&glow, TIER_LEAN, 1u, 0u, 0u, 0u, "when lit, window_glow alone without the bit"},
        {&storm, TIER_LAMPS, 1u, 0u, 0u, 1u, "when lit, a storm's day (a lens batch, window_glow 0.3)"},
        {&storm, TIER_LEAN, 1u, 0u, 0u, 0u, "when lit, a storm's day without the bit"},
        {&storm_hidden, TIER_LAMPS, 1u, 0u, 0u, 1u, "when lit, a storm's day, its lens batches hidden (still glow)"},
        {&storm_lamp, TIER_LAMPS, 1u, 1u, 0u, 0u, "when lit, a storm's day with a lamp lit"},
    };
    for (uint32_t index = 0u; index < (uint32_t)(sizeof(frames) / sizeof(frames[0])); ++index) {
        Capture capture = capture_begin();
        assert(present_only(smoke, frames[index].scene, frames[index].tier, &report) == BTBH_GPU_OK);
        canvas_present(smoke);
        char *said = capture_end(&capture);
        expect_lines_glow(frames[index].what, said, "BTBH_GPU_COST gpu_ms", 1u, frames[index].lean,
            frames[index].lamps, frames[index].idle, frames[index].glow);
        SDL_free(said);
    }
    /* Two views, each with its own lighting: one lit, then neither. */
    Capture capture = capture_begin();
    assert(present_views_only(smoke, &dark, TIER_LAMPS, &dark.lighting, &lamp.lighting) == BTBH_GPU_OK);
    canvas_present(smoke);
    char *said = capture_end(&capture);
    expect_lines("when lit, two views, the second lit", said, "BTBH_GPU_COST gpu_ms", 1u, 1u, 1u, 0u);
    SDL_free(said);
    capture = capture_begin();
    assert(present_views_only(smoke, &lamp, TIER_LAMPS, &dark.lighting, &lamp_off.lighting) == BTBH_GPU_OK);
    canvas_present(smoke);
    said = capture_end(&capture);
    expect_lines("when lit, two views, neither lit (the call's lighting lit, read by neither)", said,
        "BTBH_GPU_COST gpu_ms", 1u, 1u, 0u, 1u);
    SDL_free(said);
    /* A frozen frame (the present captured with btbh_gpu_window_capture_pending_scene_texture, submitted outside the
       canvas, then the canvas, whose line is that frame's): it keeps lamps=idle, or lamps=lean from a lit present. */
    for (uint32_t lit = 0u; lit < 2u; ++lit) {
        capture = capture_begin();
        assert(present_only(smoke, lit != 0u ? &lamp : &dark, TIER_LAMPS, &report) == BTBH_GPU_OK);
        BTBHGPUTextureReport captured_report;
        memset(&captured_report, 0, sizeof(captured_report));
        BTBHGPUTexture *captured = btbh_gpu_window_capture_pending_scene_texture(smoke->window, &captured_report);
        if (captured == NULL) {
            fprintf(stderr, "capture: %s\n", captured_report.message);
        }
        assert(captured != NULL);
        canvas_present(smoke);
        said = capture_end(&capture);
        expect_lines(lit != 0u ? "when lit, a frozen frame from a lit present" :
            "when lit, a frozen frame from a present with nothing lit", said, "BTBH_GPU_COST gpu_ms", 1u, 1u, lit,
            1u - lit);
        SDL_free(said);
        btbh_gpu_texture_destroy(captured);
    }
    /* Renders into a target: their own lines. */
    capture = capture_begin();
    assert(render_scene(smoke, night, TIER_LAMPS, &report) == BTBH_GPU_OK);
    assert(render_scene(smoke, &dark, TIER_LAMPS, &report) == BTBH_GPU_OK);
    assert(render_scene(smoke, &dark, TIER_LEAN, &report) == BTBH_GPU_OK);
    assert(render_scene(smoke, &storm, TIER_LAMPS, &report) == BTBH_GPU_OK);
    said = capture_end(&capture);
    expect_lines_glow("when lit, renders into a target (lit, nothing lit, nothing lit without the bit, a storm's day)",
        said, "BTBH_GPU_COST_TARGET", 4u, 4u, 1u, 1u, 1u);
    SDL_free(said);
    /* The switch's values on a frame that lights nothing. */
    static const char *const values[5] = {"0", "0\r\n", "1", "yes", NULL};
    static const char *const shown[5] = {"\"0\"", "\"0\" with CR LF", "\"1\"", "\"yes\"", "unset"};
    for (uint32_t index = 0u; index < 5u; ++index) {
        set_env("BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT", values[index]);
        capture = capture_begin();
        assert(present_only(smoke, &dark, TIER_LAMPS, &report) == BTBH_GPU_OK);
        canvas_present(smoke);
        said = capture_end(&capture);
        char what[96];
        (void)snprintf(what, sizeof(what), "nothing lit, BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT %s", shown[index]);
        expect_lines(what, said, "BTBH_GPU_COST gpu_ms", 1u, 1u, index < 2u ? 1u : 0u, index < 2u ? 0u : 1u);
        SDL_free(said);
    }
    twins_always(true);
}

static int check_cost_log(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "BTBH mid tier smoke (cost log)");
    Scene night;
    night_scene(&smoke, 12u, 6u, &night);
    Scene kaiju;
    spot_scene(&smoke, true, &kaiju);
    hbao_on(&kaiju.post);
    BTBHGPUSceneReport report;
    const struct {
        const Scene *scene;
        Tier tier;
        uint32_t lean;
        uint32_t lamps;
        const char *what;
    } frames[5] = {
        {&night, TIER_LAMPS, 1u, 1u, "a lean frame with the bit"},
        {&night, TIER_LEAN, 1u, 0u, "a lean frame without it"},
        {&night, TIER_FULL_BIT, 0u, 0u, "a full frame with the bit"},
        {&kaiju, TIER_LEAN, 1u, 0u, "phase 1b's frame"},
        {&kaiju, TIER_LAMPS, 1u, 1u, "phase 1b's frame with the bit"},
    };
    for (uint32_t index = 0u; index < 5u; ++index) {
        Capture capture = capture_begin();
        assert(present_only(&smoke, frames[index].scene, frames[index].tier, &report) == BTBH_GPU_OK);
        canvas_present(&smoke);
        char *said = capture_end(&capture);
        expect_lines(frames[index].what, said, "BTBH_GPU_COST gpu_ms", 1u, frames[index].lean, frames[index].lamps,
            0u);
        SDL_free(said);
    }
    /* A canvas-only frame after them: none. */
    Capture capture = capture_begin();
    canvas_present(&smoke);
    char *said = capture_end(&capture);
    expect_lines("a canvas-only frame", said, "BTBH_GPU_COST gpu_ms", 1u, 0u, 0u, 0u);
    SDL_free(said);
    /* Renders into a target: their own lines. */
    capture = capture_begin();
    assert(render_scene(&smoke, &night, TIER_LAMPS, &report) == BTBH_GPU_OK);
    assert(render_scene(&smoke, &night, TIER_LEAN, &report) == BTBH_GPU_OK);
    assert(render_scene(&smoke, &night, TIER_FULL_BIT, &report) == BTBH_GPU_OK);
    said = capture_end(&capture);
    expect_lines("renders into a target (with the bit, without, full)", said, "BTBH_GPU_COST_TARGET", 3u, 2u, 1u, 0u);
    SDL_free(said);
    /* (Those with BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT=0, main's: the twins whatever the lighting, as 0.36.0 drew them;
       phase 1a's with it unset.) */
    check_cost_log_when_lit(&smoke, &night, &kaiju);
    close_window(&smoke);
    return 0;
}

/* ------------------------------------------------------------------------------------ main */

int main(void) {
    set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    for (int index = 0; index < 11; ++index) {
        if (!SDL_GetPathInfo(shader_paths[index], NULL)) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return SMOKE_SKIP;
        }
    }
    for (int index = 0; index < 10; ++index) {
        char path[1024];
        (void)snprintf(path, sizeof(path), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR, mid_tier_names[index],
            SMOKE_SHADER_EXTENSION);
        if (!SDL_GetPathInfo(path, NULL)) {
            fprintf(stderr, "skipped: no mid tier shader %s\n", path);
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
    /* (The debug switches only where the checks set them.) */
    static const char *const switches[7] = {
        "BTBH_GPU_SCENE_LEAN", "BTBH_GPU_SCENE_LEAN_LAMPS", "BTBH_GPU_SCENE_LEAN_SPOT_TARGETS",
        "BTBH_GPU_SCENE_HEIGHT_FADE", "BTBH_GPU_SCENE_SHADOW_PCF", "BTBH_GPU_SCENE_READ_TARGETS",
        "BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT",
    };
    for (int index = 0; index < 7; ++index) {
        (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), switches[index]);
    }
    /* (RFC 0033 phase 1a: the 0.36.0 checks run with BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT=0, so that a frame with the bit
       draws the twins whatever its lighting, as they were written: their daylight frames test the twins' target sets,
       files and lines. Phase 1a's checks unset it, and set it back when they end.) */
    twins_always(true);
    const bool verify_requested = smoke_runs_verify_requested();
    const char *cost_log = SDL_getenv("BTBH_MID_TIER_SMOKE_COST_LOG");
    const bool cost_log_mode = cost_log != NULL && cost_log[0] == '1';
    if (cost_log_mode) {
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
        printf("mid tier smoke (cost log) passed\n");
        return result;
    }

    /* (Phase 1b first: its old line, with the switch at 0, is said once a process.) */
    check_spot_targets(device);
    check_prewarms(device);
    check_target_sets(device);
    check_target_set_reflection(device);
    check_target_set_prewarms(device);
    check_fade_twins(device);
    check_stale_shaders(device);
    check_missing(device);
    /* RFC 0033 phase 1a: the plain file against its twin where nothing is lit; the prewarms. */
    check_when_lit_identity(device);
    check_when_lit_prewarms(device);

    SmokeWindow smoke = open_window(device, "BTBH mid tier smoke");
    /* (The caps first here: their line is said once a process.) */
    check_caps(&smoke);
    check_lamps(&smoke);
    check_lamp_cost(device, &smoke);
    check_bit_idle(&smoke);
    check_lens(&smoke);
    check_switch(&smoke);
    check_refusals(&smoke);
    check_runs(&smoke);
    check_when_lit_triggers(&smoke);
    check_when_lit_views(&smoke);
    smoke_check_runs_verify(smoke.window, "btbh_gpu_scene_mid_tier_smoke", verify_requested);
    close_window(&smoke);

    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("mid tier smoke passed\n");
    return 0;
}
