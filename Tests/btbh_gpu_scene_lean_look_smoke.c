/* The lean look (RFC 0022 phase 2, since 0.25.0): the three lean files (production_model_lean.frag, _lean_spot and
 * _lean_unshadowed) draw the L2 SH ambient, an L1 SH reflection with the specular occlusion, the surface wetness, and
 * the procedural surface detail from an array the renderer bakes at load (production_detail_bake.frag), the paving's
 * tile varied block by block; and BTBHGPUSceneLighting.spot_occluder_ambient_share. Pictures are 128 x 128 (512 x 512
 * for the paving's blocks) renders into a target, read back, a lean frame against the full shaders' or another one.
 * Each lean file draws on a window of its own, whose lazy creation log names it alone among the lean files:
 * _lean_spot with Be The Bullet Hell v2's (f) (the sun's shadow off, the spot's own map on with its share, nothing in
 * it), _lean with the sun's shadow on, _lean_unshadowed without a shadow.
 *
 * - The bake, once a device: a window that never sets the bit makes nothing of the bake's (its lazy creation log, the
 *   runtimes' hook, the device) and stdout has no bake line; the first lean frame bakes the device's array (its
 *   texture, sampler, pipeline and shader in the log) and stdout says so once a process (3 layers of 512 x 512 RGBA8,
 *   10 mips each, 4,194,300 bytes); the frames after it bake nothing; another window's runtime takes the device's
 *   array (none of the bake's objects) and draws the same picture; the last runtime that held it releases it; in a
 *   shader folder without production_detail_bake.frag a lean frame draws while the device holds the array, and once
 *   it holds none a lean frame and a lean prewarm fail with BTBH_GPU_INVALID_ARGUMENT naming the file, a full frame
 *   drawing there; a stale lean file (one that doesn't sample the baked detail) beside the bake shader fails naming
 *   it (SPIR-V); in a folder without production_post.vert, the call's post vertex shader from elsewhere, the bake
 *   draws with the call's; a lean prewarm on a device without the array bakes it in its step, its frames after
 *   don't.
 * - The runtimes: a scene with the paving, glass, ground and facade patterns presented in a window (its own runtime),
 *   rendered into a target (the aside runtime) and through target view 1: the same bytes, one bake for the three,
 *   each runtime giving the array back as it goes.
 * - In each lean file, against the full shaders' frame of the same light:
 *   - the L2 ambient: a cube face on at the six normals, the SH's L0 and L1 set so that the L1 reflection clamps to 0
 *     and L2 lights the face (roughness 0, the sky 0, so the full shader reflects nothing either): KEPT_LEVELS, and
 *     lit (0.24.0's L1 alone would draw it black);
 *   - the L1 reflection: a rough cube (roughness 1, the SH's L0 and L1) from two corners at occlusion 1 and 0.5:
 *     KEPT_LEVELS; a smooth metal cube lit by its reflection alone;
 *   - the wetness: level ground (pattern 1 without grain) dry and wet under the sun: WET_LEVELS; wet paving darker
 *     under the ambient alone and its highlight further above it under the sun; the rain's ripples not drawn (wet in
 *     the rain is the wet frame to the byte, where the full shader's differ);
 *   - the bake up close (Round 7's close-ups: each pattern at v2's parameters, orthographic, a texel a pixel and two
 *     pixels a texel, near the origin, inside the paving's block (0, 0), which draws the tile as baked, and 200 units
 *     off): within CLOSE_LEVELS, CLOSE_MEAN_1X and _2X near the origin.
 * - In _lean_spot: the means over large surfaces at 16 places (Round 7's) within PALETTE_LEVELS of the full shader's;
 *   the shimmer under a sub-pixel jitter (Round 7's plaza and glass wall) below the full shader's, texel by texel and
 *   in 4 x 4 blocks.
 * - The paving's blocks (_lean_spot, 512 x 512, straight down): with x 0 (the joints alone, which every block's
 *   transform keeps where they are) at 64, 16 and 4 pixels a cell (a pixel off the cells, so that the borders cross
 *   2 x 2 quads), the lean frame within CLOSE_LEVELS of the full shader's, its texels on the blocks' borders no
 *   further than the others (no joint moved, no coarse level there); with x 0.2 at 16 pixels a cell, each slab's two
 *   halves as alike as the full shader's (a border across a slab would give its halves two shades); with x 0.2 and
 *   0.05 at 8 pixels a cell, the autocorrelation at the tile's lag (8 cells, 4 of v2's units) above the lattice's own
 *   lags (2, 4 and 6 cells), and that of the slabs' own part (the picture less its joints) at the tile's lag, each no
 *   more than the full shader's and its margin (one tile repeating puts the second near 1 at either x).
 * - The ambient share, the kaiju's shadow on a grey slab under the SH ambient (PBR Neutral's affine range, decoded
 *   to linear light): in the full shader and _lean_spot, with SUN_ONLY, share 0.5 and 1 keep 1 - 0.8 x the share of
 *   the ambient in the shadow (0.6, 0.2), outside it the share-0 frame to the byte; with the sun on, the share takes
 *   the ambient alone (the sun's darkening is the share-0 frame's); without SUN_ONLY the share changes nothing (to the
 *   byte); share 1 with SUN_ONLY against no SUN_ONLY: within a level without the fill, and with the fill apart by the
 *   fill's 0.8 in the shadow (SUN_ONLY leaves the fill out); the full shader with HBAO (its resolve takes the
 *   ambient's own targets) keeps 0.2 in the shadow too. _lean and _lean_unshadowed draw no occluder share (_lean's
 *   kaiju casts into the sun's map; _lean_unshadowed has no shadow): the share changes nothing there (to the byte).
 *
 * BTBH_LEAN_LOOK_SMOKE_DUMP=<dir> writes the pictures as PNGs; BTBH_LEAN_LOOK_SMOKE_ONLY=bake, look, paving or share
 * runs that part alone. It needs a GPU and the production shaders; with no
 * device it is skipped (77). On Metal two lean files that draw the same light may differ by 1 level (its fast math). */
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

#if !defined(BTBH_GPU_SCENE_HAS_SPOT_OCCLUDER_AMBIENT_SHARE)
#error "BTBH_GPU_SCENE_HAS_SPOT_OCCLUDER_AMBIENT_SHARE is defined with BTBHGPUSceneLighting.spot_occluder_ambient_share"
#endif

#define SMOKE_SKIP 77
#define PICTURE_SIZE 128u
#define BIG_SIZE 512u
#define MAX_BATCHES 4u
/* Each mean surface is drawn at this many places, 200 units apart (Round 7's). */
#define PALETTE_TILES 16u
/* The jittered frames of a shimmer scene. */
#define JITTERS 8u
/* The bake's array: 3 layers of 512 x 512 RGBA8 and their mips, in bytes. */
#define BAKED_BYTES 4194300u
/* A lean frame against the full one where their light is the same, in 8-bit levels: the largest difference of a
   channel (Round 6's bounds). */
#define KEPT_LEVELS 1
#define WET_LEVELS 2
/* Near the origin, the bake against the full shader: the largest difference of a channel (levels; the glass's frames
   magnified, bilinear between texels baked at a texel's footprint), and the mean at a texel a pixel and at two pixels
   a texel (Round 7's bounds). */
#define CLOSE_LEVELS 12
#define CLOSE_MEAN_1X 0.5
#define CLOSE_MEAN_2X 1.5
/* A surface's mean colour (a channel, in levels) against the full shader's (Round 6's bound). */
#define PALETTE_LEVELS 3.0
/* The paving's joints (x 0) on the blocks' borders against elsewhere: the mean difference from the full shader there
   may exceed the rest's by this much (levels), and the largest by SEAM_LARGEST. */
#define SEAM_MEAN 0.5
#define SEAM_LARGEST 4
/* The paving's slabs whole: the largest step between a slab's halves (the three channels' levels summed) may exceed the
   full shader's by this much (the relief's grain differs). */
#define SLAB_STEP 24.0
/* The autocorrelation at the tile's lag above the lattice's own lags: the lean frame's no more than the full shader's
   and this. */
#define PERIOD_MARGIN 0.1
/* The slabs' own part's autocorrelation at the tile's lag: the lean frame's no more than the full shader's and this. */
#define PERIOD_SLAB_MARGIN 0.15
/* The ambient share's ratios in the shadow (linear light), and the differences (linear) its checks allow. */
#define SHARE_RATIO 0.03
#define SHARE_LINEAR 0.02
/* HBAO's darkening that counts as a bite: the part of the share-0 light it takes off (linear, the channels summed). */
#define HBAO_BITE 0.1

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

static void set_shader_dir(const char *directory) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", directory, shader_names[index],
            SMOKE_SHADER_EXTENSION);
    }
}

/* The lean files and the lighting that picks each: (f) (the sun's shadow off, the spot's own map on with its share),
   the sun's shadow on, no shadow. */
enum { SET_SPOT = 0, SET_SUN = 1, SET_NONE = 2, SETS = 3 };
static const char *const set_files[SETS] = {
    "production_model_lean_spot.frag",
    "production_model_lean.frag",
    "production_model_lean_unshadowed.frag",
};

/* ------------------------------------------------------------------------------------ cameras and scenes */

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

/* A camera at `eye` looking at `centre` with `world_up` up: a perspective one of `fov_y` radians (its image moved by
   `jitter` pixels of a PICTURE_SIZE picture, x and y), or `projection` when given. */
static SmokeCamera look_at_jittered(
    const float eye[3],
    const float centre[3],
    const float world_up[3],
    float fov_y,
    const float projection[16],
    const float jitter[2]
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
    const float far_plane = 80.0f;
    const float h = 1.0f / tanf(0.5f * fov_y);
    const float r = far_plane / (near_plane - far_plane);
    /* (A jitter moves clip x and y by its share of w: the view's z column, as w is -z.) */
    const float dx = jitter != NULL ? 2.0f * jitter[0] / (float)PICTURE_SIZE : 0.0f;
    const float dy = jitter != NULL ? 2.0f * jitter[1] / (float)PICTURE_SIZE : 0.0f;
    const float perspective[16] = {
        h, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        -dx, -dy, r, -1.0f,
        0.0f, 0.0f, r * near_plane, 0.0f,
    };
    multiply(projection != NULL ? projection : perspective, view, camera.view_projection);
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(camera.position));
    return camera;
}

static SmokeCamera look_at_up(const float eye[3], const float centre[3], const float world_up[3], float fov_y,
    const float projection[16]) {
    return look_at_jittered(eye, centre, world_up, fov_y, projection, NULL);
}

static SmokeCamera look_at(const float eye[3], const float centre[3], float fov_y) {
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    return look_at_up(eye, centre, world_up, fov_y, NULL);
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

/* Straight down on the level ground round (cx, cz), `half` units each way: the image's x along +x, its y down along
   +z. */
static SmokeCamera top_down(float cx, float cz, float half) {
    float projection[16];
    orthographic(half, projection);
    const float eye[3] = {cx, 5.0f, cz};
    const float centre[3] = {cx, 0.0f, cz};
    const float world_up[3] = {0.0f, 0.0f, -1.0f};
    return look_at_up(eye, centre, world_up, 1.0f, projection);
}

static const float to_sun_dusk[3] = {4.0f, 10.0f, 3.0f};

/* (f)'s lighting (Round 6's and 7's): a flat ambient, the sun from to_sun_dusk at `sun_energy` without its shadow, and
   the kaiju's own orthographic spot map along the sun round (0, 0.5, 0), 4 x 4 units, with its share (0.8), sun only:
   _lean_spot's frame. */
static BTBHGPUSceneLighting f_lighting(float sun_energy, float ambient_energy) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    float to_sun[3] = {to_sun_dusk[0], to_sun_dusk[1], to_sun_dusk[2]};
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
    const float centre[3] = {0.0f, 0.5f, 0.0f};
    const float eye[3] = {centre[0] + to_sun[0] * 8.0f, centre[1] + to_sun[1] * 8.0f, centre[2] + to_sun[2] * 8.0f};
    float projection[16];
    orthographic(2.0f, projection);
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    const SmokeCamera light = look_at_up(eye, centre, world_up, 1.0f, projection);
    memcpy(lighting.spot_shadow_view_projection, light.view_projection, sizeof(lighting.spot_shadow_view_projection));
    lighting.spot_position_x = eye[0];
    lighting.spot_position_y = eye[1];
    lighting.spot_position_z = eye[2];
    lighting.spot_direction_x = -to_sun[0];
    lighting.spot_direction_y = -to_sun[1];
    lighting.spot_direction_z = -to_sun[2];
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    lighting.spot_outer_cutoff = 0.0f;
    lighting.spot_energy = 0.0f;
    lighting.spot_shadow_enabled = 1u;
    lighting.spot_shadow_is_omni = 0u;
    lighting.spot_shadow_softness = 1.0f;
    lighting.spot_occluder_shadow_strength = 0.8f;
    lighting.spot_occluder_shadow_reach = 10000.0f;
    lighting.spot_occluder_flags =
        (uint8_t)(BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY | BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC);
    return lighting;
}

/* The lighting `set` picks its lean file with: (f) as given; the sun's shadow on (its map 16 x 16 units round the
   origin along the sun, TENT_PCF, which the lean taps draw) and the spot's off; or neither. */
static void apply_set(BTBHGPUSceneLighting *lighting, uint32_t set) {
    if (set == SET_SPOT) {
        return;
    }
    lighting->spot_shadow_enabled = 0u;
    lighting->spot_occluder_shadow_strength = 0.0f;
    lighting->spot_occluder_shadow_reach = 0.0f;
    if (set == SET_SUN) {
        const float sun[3] = {-lighting->directional_x * 10.0f, -lighting->directional_y * 10.0f,
            -lighting->directional_z * 10.0f};
        const float centre[3] = {0.0f, 0.0f, 0.0f};
        const float world_up[3] = {0.0f, 1.0f, 0.0f};
        float projection[16];
        orthographic(8.0f, projection);
        const SmokeCamera light = look_at_up(sun, centre, world_up, 1.0f, projection);
        memcpy(lighting->directional_shadow_view_projection, light.view_projection,
            sizeof(lighting->directional_shadow_view_projection));
        lighting->directional_shadow_enabled = 1u;
        lighting->directional_shadow_softness = 1.0f;
        lighting->directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF;
    }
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

typedef struct LookScene {
    SmokeCamera camera;
    float instances[MAX_BATCHES][24];
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    uint8_t scene_visibility[MAX_BATCHES];
    uint8_t shadow_visibility[MAX_BATCHES];
    uint32_t count;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
} LookScene;

static void scene_begin(LookScene *scene, const SmokeCamera *camera, const BTBHGPUSceneLighting *lighting) {
    memset(scene, 0, sizeof(*scene));
    scene->camera = *camera;
    scene->lighting = *lighting;
    scene->post = base_post();
}

/* A cube (the window's) at (x, y, z), scaled (sx, sy, sz), of `colour`: lit, white, roughness 0.6, out of the
   kaiju's map. */
static uint32_t scene_add(LookScene *scene, BTBHGPUCustomMesh *cube, float x, float y, float z, float sx, float sy,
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
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = cube;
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
    batch.spot_shadow_visible = 0u;
    batch.first_instance = index;
    batch.instance_count = 1u;
    scene->batches[index] = batch;
    scene->scene_visibility[index] = 1u;
    scene->shadow_visibility[index] = 1u;
    scene->count += 1u;
    return index;
}

/* ------------------------------------------------------------------------------------ windows and pictures */

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *cube;
    BTBHGPUTexture *picture;
    BTBHGPUTexture *big;
} SmokeWindow;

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
    BTBHGPUCustomMesh *mesh =
        smoke_custom_mesh_create(window, vertices, (uint32_t)sizeof(vertices), 24u, indices, 36u, &report);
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
        .width = 160,
        .height = 90,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    smoke.window = btbh_gpu_window_create(&descriptor, &report);
    assert(smoke.window != NULL);
    assert(btbh_gpu_window_claim(device, smoke.window, &report) == BTBH_GPU_OK);
    smoke.cube = create_cube(smoke.window);
    BTBHGPUTextureReport texture_report;
    smoke.picture = btbh_gpu_window_render_target_create(
        smoke.window, PICTURE_SIZE, PICTURE_SIZE, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.picture != NULL);
    smoke.big = btbh_gpu_window_render_target_create(
        smoke.window, BIG_SIZE, BIG_SIZE, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.big != NULL);
    btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->big);
    btbh_gpu_texture_destroy(smoke->picture);
    btbh_gpu_custom_mesh_destroy(smoke->cube);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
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

/* The scene rendered into `target` (`size` a side) lean (the post's bit) or with the full shaders: the result and its
   report. */
static BTBHGPUResult render_into(SmokeWindow *smoke, BTBHGPUTexture *target, uint32_t size, const LookScene *scene,
    bool lean, BTBHGPUSceneReport *report) {
    BTBHGPUScenePost post = scene->post;
    if (lean) {
        post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    }
    memset(report, 0, sizeof(*report));
    return btbh_gpu_window_scene_render_to_target(
        smoke->window,
        target,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT,
        size,
        size,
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

static uint8_t *picture_into(SmokeWindow *smoke, BTBHGPUTexture *target, uint32_t size, const LookScene *scene,
    bool lean) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = render_into(smoke, target, size, scene, lean, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "picture (%s): %s\n", lean ? "lean" : "full", report.message);
    }
    assert(result == BTBH_GPU_OK);
    return read_texture(smoke->window, target);
}

static uint8_t *picture(SmokeWindow *smoke, const LookScene *scene, bool lean) {
    return picture_into(smoke, smoke->picture, PICTURE_SIZE, scene, lean);
}

static uint8_t *big_picture(SmokeWindow *smoke, const LookScene *scene, bool lean) {
    return picture_into(smoke, smoke->big, BIG_SIZE, scene, lean);
}

/* The post's encoding (production_post.frag.hlsl linear_to_srgb) and its inverse. */
static double encode_level(double linear) {
    return 255.0 * (1.055 * pow(linear > 0.0 ? linear : 0.0, 1.0 / 2.4) - 0.055);
}

static double decode_level(double level) {
    return pow((level / 255.0 + 0.055) / 1.055, 2.4);
}

/* A level of a PBR Neutral frame in its affine range (the tone map there takes 0.04 off every channel) as the light
   before the tone map. */
static double neutral_light(uint8_t level) {
    return decode_level((double)level) + 0.04;
}

static void dump_sized(const char *name, const uint8_t *pixels, uint32_t size) {
    const char *directory = SDL_getenv("BTBH_LEAN_LOOK_SMOKE_DUMP");
    if (directory == NULL || directory[0] == '\0' || pixels == NULL) {
        return;
    }
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s.png", directory, name);
    (void)btbh_gpu_write_png_rgba8(path, size, size, pixels);
}

static void dump(const char *name, const uint8_t *pixels) {
    dump_sized(name, pixels, PICTURE_SIZE);
}

typedef struct Difference {
    int largest;
    uint32_t texels;
    double mean;
} Difference;

/* Two pictures of `count` texels apart: the largest channel difference in levels, the texels apart, the mean over
   every channel of the texels `mask` keeps (all with NULL). */
static Difference difference_masked_count(const uint8_t *a, const uint8_t *b, const uint8_t *mask, uint32_t count) {
    Difference result;
    memset(&result, 0, sizeof(result));
    uint64_t sum = 0u;
    uint32_t counted = 0u;
    for (uint32_t index = 0u; index < count; ++index) {
        if (mask != NULL && mask[index] == 0u) {
            continue;
        }
        bool differs = false;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const int d = abs((int)a[index * 4u + channel] - (int)b[index * 4u + channel]);
            sum += (uint64_t)d;
            result.largest = d > result.largest ? d : result.largest;
            differs = differs || d != 0;
        }
        result.texels += differs ? 1u : 0u;
        counted += 1u;
    }
    result.mean = counted > 0u ? (double)sum / (double)(counted * 3u) : 0.0;
    return result;
}

static Difference difference_masked(const uint8_t *a, const uint8_t *b, const uint8_t *mask) {
    return difference_masked_count(a, b, mask, PICTURE_SIZE * PICTURE_SIZE);
}

static Difference difference(const uint8_t *a, const uint8_t *b) {
    return difference_masked(a, b, NULL);
}

static Difference expect_close(const char *what, const uint8_t *a, const uint8_t *b, int levels) {
    const Difference d = difference(a, b);
    printf("%s: largest %d, mean %.5f levels, %u texels differ (at most %d)\n", what, d.largest, d.mean, d.texels,
        levels);
    (void)fflush(stdout);
    assert(d.largest <= levels);
    return d;
}

/* Two frames of one lean file that draw the same light: the same bytes. */
static void expect_same(const char *what, const uint8_t *a, const uint8_t *b) {
    const Difference d = difference(a, b);
    printf("%s: %s (largest %d, %u texels differ)\n", what,
        memcmp(a, b, (size_t)PICTURE_SIZE * PICTURE_SIZE * 4u) == 0 ? "the same bytes" : "not the same bytes",
        d.largest, d.texels);
    (void)fflush(stdout);
    assert(memcmp(a, b, (size_t)PICTURE_SIZE * PICTURE_SIZE * 4u) == 0);
}

/* Texels where `b` is brighter than `a` by more than `levels` (summed over the channels), and where it is darker by
   more than that. */
static void brighter_darker(const uint8_t *a, const uint8_t *b, int levels, uint32_t *brighter, uint32_t *darker) {
    *brighter = 0u;
    *darker = 0u;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        int sa = 0;
        int sb = 0;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            sa += a[index * 4u + channel];
            sb += b[index * 4u + channel];
        }
        *brighter += sb > sa + levels ? 1u : 0u;
        *darker += sb < sa - levels ? 1u : 0u;
    }
}

/* The brightest texel (summed over the channels). */
static int brightest(const uint8_t *pixels) {
    int best = 0;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        const int sum = pixels[index * 4u] + pixels[index * 4u + 1u] + pixels[index * 4u + 2u];
        best = sum > best ? sum : best;
    }
    return best;
}

/* The median texel (summed over the channels) of those the scene drew (apart from the corner texel's clear colour by
   more than 6 levels). */
static int median_drawn(const uint8_t *pixels) {
    static uint32_t histogram[766];
    memset(histogram, 0, sizeof(histogram));
    const int background = pixels[0] + pixels[1] + pixels[2];
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        const int sum = pixels[index * 4u] + pixels[index * 4u + 1u] + pixels[index * 4u + 2u];
        if (abs(sum - background) > 6) {
            histogram[sum] += 1u;
            count += 1u;
        }
    }
    uint32_t seen = 0u;
    for (int sum = 0; sum < 766; ++sum) {
        seen += histogram[sum];
        if (count > 0u && seen * 2u >= count) {
            return sum;
        }
    }
    return 0;
}

/* Texels brighter than the clear colour (the corner texel, after the post) by more than 24 levels (summed). */
static uint32_t lit_texels(const uint8_t *pixels) {
    const int background = pixels[0] + pixels[1] + pixels[2];
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        const int sum = pixels[index * 4u] + pixels[index * 4u + 1u] + pixels[index * 4u + 2u];
        count += sum > background + 24 ? 1u : 0u;
    }
    return count;
}

/* Texels apart from the clear colour (the corner texel, after the post) by more than 6 levels (summed). */
static uint32_t drawn_texels(const uint8_t *pixels) {
    const int background = pixels[0] + pixels[1] + pixels[2];
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        const int sum = pixels[index * 4u] + pixels[index * 4u + 1u] + pixels[index * 4u + 2u];
        count += abs(sum - background) > 6 ? 1u : 0u;
    }
    return count;
}

/* ------------------------------------------------------------------------------------ stdout, captured */

typedef struct Capture {
    int saved;
    char path[1024];
} Capture;

static Capture capture_begin(void) {
    Capture capture;
    memset(&capture, 0, sizeof(capture));
    (void)snprintf(capture.path, sizeof(capture.path), "%s/../btbh_lean_look_smoke_stdout.txt",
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

/* The text printed since capture_begin (free it with SDL_free), stdout back as it was. */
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

/* ------------------------------------------------------------------------------------ the lazy creation log */

#define LAZY_CAPACITY 2048u
typedef struct LazyLog {
    BTBHGPULazyCreationEntry entries[LAZY_CAPACITY];
    uint32_t count;
} LazyLog;

/* What the window's log recorded since its last report, of every kind (taken: the log forgets them). */
static void lazy_take(BTBHGPUWindow *window, LazyLog *out) {
    static BTBHGPULazyCreationEntry entries[BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY];
    out->count = 0u;
    uint32_t count = 0u;
    do {
        assert(btbh_gpu_window_lazy_creation_report(window, entries, BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY, &count) ==
            BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            if (out->count < LAZY_CAPACITY) {
                out->entries[out->count] = entries[index];
                out->count += 1u;
            }
        }
    } while (count == BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY);
}

static uint32_t lazy_named(const LazyLog *lazy, uint8_t kind, const char *needle) {
    uint32_t found = 0u;
    for (uint32_t index = 0u; index < lazy->count; ++index) {
        found += lazy->entries[index].kind == kind && strstr(lazy->entries[index].name, needle) != NULL ? 1u : 0u;
    }
    return found;
}

/* What the bake made in the log: its texture, sampler and pipeline (by its function), and its shader (by name); and
   of them those a prewarm's step made (prewarm_covers 1). */
static uint32_t lazy_bake_objects(const LazyLog *lazy, uint32_t *covered) {
    uint32_t found = 0u;
    uint32_t in_prewarm = 0u;
    for (uint32_t index = 0u; index < lazy->count; ++index) {
        const char *name = lazy->entries[index].name;
        /* (The log names the function without its btbh_gpu_ prefix.) */
        if (strstr(name, "(scene_lean_detail_bake)") != NULL || strstr(name, "production_detail_bake") != NULL) {
            found += 1u;
            in_prewarm += lazy->entries[index].prewarm_covers != 0u ? 1u : 0u;
        }
    }
    if (covered != NULL) {
        *covered = in_prewarm;
    }
    return found;
}

/* The window's lit pipelines since its last report: some made with `expected`, none with another lean file (full lit
   ones may be there: the window draws the full frames too). Returns the bake's objects in the same log. */
static uint32_t expect_lean_file(BTBHGPUWindow *window, const char *what, const char *expected) {
    static LazyLog lazy;
    lazy_take(window, &lazy);
    const uint8_t pipeline = (uint8_t)BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE;
    uint32_t others = 0u;
    for (uint32_t set = 0u; set < SETS; ++set) {
        /* (_lean's name is a prefix of the other two: their names end its search.) */
        char needle[96];
        (void)snprintf(needle, sizeof(needle), "%s%s", set_files[set], SMOKE_SHADER_EXTENSION);
        if (strcmp(set_files[set], expected) != 0) {
            others += lazy_named(&lazy, pipeline, needle);
        }
    }
    char needle[96];
    (void)snprintf(needle, sizeof(needle), "%s%s", expected, SMOKE_SHADER_EXTENSION);
    const uint32_t found = lazy_named(&lazy, pipeline, needle);
    const uint32_t bake = lazy_bake_objects(&lazy, NULL);
    printf("%s: the lazy creation log names %u pipelines %s's, %u another lean file's; %u of its %u entries are the "
        "bake's\n", what, found, expected, others, bake, lazy.count);
    (void)fflush(stdout);
    assert(found > 0u && others == 0u);
    return bake;
}

/* ------------------------------------------------------------------------------------ the scenes */

static const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float grey[4] = {0.6f, 0.6f, 0.6f, 1.0f};
static const float slate[4] = {0.6f, 0.65f, 0.7f, 1.0f};
static const float stone[4] = {0.75f, 0.7f, 0.62f, 1.0f};

static const float face_normals[6][3] = {
    {1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f},
    {0.0f, 0.0f, -1.0f},
};
/* Two cameras that see three faces of a cube each, at an angle: from above and from below (Round 6's). */
static const float corner_eyes[2][3] = {{5.0f, 4.0f, 6.5f}, {-6.0f, -4.5f, -5.0f}};

/* The first four SH coefficients (rgb each), L0 and L1 (y, z, x) (Round 6's). */
static const float sh_l1[4][3] = {
    {0.9f, 0.8f, 0.7f}, {0.3f, 0.2f, 0.1f}, {-0.2f, 0.1f, 0.25f}, {0.15f, -0.1f, 0.05f},
};

/* The L2 scene's SH for a face whose normal is `n` (an axis): L0 0 and L1 against the normal, so the L1 at the
   reflection (the normal, nearly, face on) is below 0 and clamps; an L2 coefficient that lights the normal (the 9th for
   x and y, the 7th for z). */
static void sh_for_face(const float n[3], float sh[27]) {
    memset(sh, 0, 27u * sizeof(float));
    static const float tint[3] = {1.0f, 0.9f, 0.8f};
    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        const float a = 0.4f * tint[channel];
        sh[1u * 3u + channel] = -a * n[1];
        sh[2u * 3u + channel] = -a * n[2];
        sh[3u * 3u + channel] = -a * n[0];
        const float k = 1.2f * tint[channel];
        if (fabsf(n[2]) > 0.5f) {
            sh[6u * 3u + channel] = k;
        } else {
            /* (The 9th's basis is x^2 - y^2: positive on x, negative on y.) */
            sh[8u * 3u + channel] = fabsf(n[0]) > 0.5f ? k : -k;
        }
    }
}

/* A cube face on at `n`, lit by the SH ambient alone (`sh`), roughness 0, the sky 0. */
static void l2_scene(const SmokeWindow *smoke, uint32_t set, const float n[3], LookScene *scene) {
    const float eye[3] = {n[0] * 9.0f, n[1] * 9.0f, n[2] * 9.0f};
    const float centre[3] = {0.0f, 0.0f, 0.0f};
    const float up_y[3] = {0.0f, 1.0f, 0.0f};
    const float up_z[3] = {0.0f, 0.0f, 1.0f};
    const SmokeCamera camera = look_at_up(eye, centre, fabsf(n[1]) > 0.5f ? up_z : up_y, 0.5f, NULL);
    BTBHGPUSceneLighting lighting = f_lighting(0.0f, 0.9f);
    apply_set(&lighting, set);
    lighting.ibl_enabled = 1u;
    sh_for_face(n, lighting.irradiance_sh);
    scene_begin(scene, &camera, &lighting);
    const uint32_t cube = scene_add(scene, smoke->cube, 0.0f, 0.0f, 0.0f, 3.0f, 3.0f, 3.0f, white);
    scene->batches[cube].roughness = 0.0f;
}

/* A cube from a corner under the SH's L0 and L1 (the sky 0): rough (roughness 1, occlusion 1 or 0.5) or smooth metal
   (roughness 0.05). */
static void reflection_scene(const SmokeWindow *smoke, uint32_t set, uint32_t corner, bool smooth, float occlusion,
    LookScene *scene) {
    const float centre[3] = {0.0f, 0.0f, 0.0f};
    const SmokeCamera camera = look_at(corner_eyes[corner], centre, 0.7f);
    BTBHGPUSceneLighting lighting = f_lighting(0.0f, 0.9f);
    apply_set(&lighting, set);
    lighting.ibl_enabled = 1u;
    memcpy(lighting.irradiance_sh, sh_l1, sizeof(sh_l1));
    scene_begin(scene, &camera, &lighting);
    const uint32_t cube = scene_add(scene, smoke->cube, 0.0f, 0.0f, 0.0f, 3.0f, 3.0f, 3.0f, white);
    if (smooth) {
        scene->batches[cube].roughness = 0.05f;
        scene->batches[cube].metalness = 1.0f;
    } else {
        scene->batches[cube].roughness = 1.0f;
        scene->batches[cube].occlusion = occlusion;
    }
}

/* A slab of ground, 8 x 8, its top at y = 0, with `pattern` (1 without grain: the full shader draws its wetness
   alone; 4 with its slabs, x 0.2), seen from the sun's mirror angle (Round 6's). */
static void ground_scene(const SmokeWindow *smoke, uint32_t set, uint32_t pattern, bool sun, float wetness, float rain,
    LookScene *scene) {
    float to_sun[3] = {to_sun_dusk[0], to_sun_dusk[1], to_sun_dusk[2]};
    normalize3(to_sun);
    const float eye[3] = {-to_sun[0] * 7.0f, to_sun[1] * 7.0f, -to_sun[2] * 7.0f};
    const float centre[3] = {0.0f, 0.0f, 0.0f};
    const SmokeCamera camera = look_at(eye, centre, 0.8f);
    BTBHGPUSceneLighting lighting = f_lighting(sun ? 0.8f : 0.0f, sun ? 0.25f : 0.6f);
    apply_set(&lighting, set);
    lighting.surface_wetness = wetness;
    lighting.rain = rain;
    scene_begin(scene, &camera, &lighting);
    const uint32_t slab = scene_add(scene, smoke->cube, 0.0f, -0.05f, 0.0f, 8.0f, 0.1f, 8.0f, pattern == 4u ? stone :
        slate);
    BTBHGPUSceneGeometryBatch *batch = &scene->batches[slab];
    batch->surface_time = 1.25f;
    batch->detail_parameters[0] = pattern == 4u ? 0.2f : 0.0f;
    batch->detail_parameters[1] = 0.0f;
    batch->detail_parameters[2] = 2.0f;
    batch->detail_parameters[3] =
        pattern == 4u ? (float)BTBH_GPU_SCENE_DETAIL_PAVING : (float)BTBH_GPU_SCENE_DETAIL_GROUND;
}

/* Close-ups: each pattern at Be The Bullet Hell v2's parameters (scene.rs SurfaceLook::detailed), its bump at 0
   (Round 7's). */
enum { CLOSE_GROUND = 0, CLOSE_GRASS, CLOSE_FACADE, CLOSE_PAVING, CLOSE_GLASS, CLOSE_WEATHER, CLOSE_KINDS };
static const char *const close_names[CLOSE_KINDS] = {"ground", "grass", "facade", "paving", "glass", "weather"};
static const float close_detail[CLOSE_KINDS][4] = {
    {0.10f, 0.0f, 3.0f, 1.0f}, {0.16f, 0.0f, 3.0f, 2.0f}, {0.07f, 0.0f, 6.0f, 3.0f},
    {0.05f, 0.0f, 2.0f, 4.0f}, {0.18f, 0.06f, 3.0f, 5.0f}, {0.0f, 0.0f, 0.0f, 7.0f},
};

/* A close-up: orthographic, straight down on a level slab or face on to a wall facing +z, 128 pixels across two of the
   pattern's units at magnification 0 (one texel of the bake a pixel: 64 texels a unit), one unit at 1 (two pixels a
   texel); near the origin (inside the first tile of every layer, and the paving's block (0, 0): the full shader's
   lattice there is the bake's) or 200 units off along x. */
static void close_scene(const SmokeWindow *smoke, uint32_t set, uint32_t kind, uint32_t magnification, uint32_t place,
    LookScene *scene) {
    const float *detail = close_detail[kind];
    const float cells = kind == CLOSE_WEATHER ? 8.0f : detail[2];
    const float half = (magnification == 0u ? 1.0f : 0.5f) / cells;
    const float off = place == 0u ? 0.0f : 200.0f;
    float projection[16];
    orthographic(half, projection);
    const bool wall = kind == CLOSE_FACADE || kind == CLOSE_GLASS || kind == CLOSE_WEATHER;
    const float cx = off + 2.3f / cells;
    const float cy = kind == CLOSE_WEATHER ? 0.15f : 3.1f / cells;
    BTBHGPUSceneLighting lighting = f_lighting(1.0f, wall ? 1.0f : 0.35f);
    apply_set(&lighting, set);
    if (wall) {
        const float eye[3] = {cx, cy, 5.0f};
        const float centre[3] = {cx, cy, 0.0f};
        const float world_up[3] = {0.0f, 1.0f, 0.0f};
        const SmokeCamera camera = look_at_up(eye, centre, world_up, 1.0f, projection);
        scene_begin(scene, &camera, &lighting);
        const uint32_t surface = scene_add(scene, smoke->cube, cx, cy + 1.0f, -0.1f, 8.0f, 8.0f, 0.2f,
            kind == CLOSE_GLASS ? slate : stone);
        memcpy(scene->batches[surface].detail_parameters, detail, sizeof(close_detail[0]));
    } else {
        const float cz = 3.1f / cells;
        const SmokeCamera camera = top_down(cx, cz, half);
        scene_begin(scene, &camera, &lighting);
        const uint32_t surface = scene_add(scene, smoke->cube, cx, -0.05f, cz, 8.0f, 0.1f, 8.0f, stone);
        memcpy(scene->batches[surface].detail_parameters, detail, sizeof(close_detail[0]));
    }
    scene->post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
}

/* The mean surfaces (Round 7's): Round 6's eight step-5 kinds (x 0.2) and v2's paving and glass. */
enum {
    PALETTE_GROUND = 0, PALETTE_GRASS, PALETTE_PAVING, PALETTE_PAVING_SMALL, PALETTE_GLASS, PALETTE_GLASS_ROOF,
    PALETTE_FACADE, PALETTE_WEATHER, PALETTE_PAVING_V2, PALETTE_GLASS_V2, PALETTE_KINDS
};
static const char *const palette_names[PALETTE_KINDS] = {
    "ground x 0.2", "grass x 0.3", "paving x 0.2, 0.5 cells a unit", "paving x 0.2, 2 cells a unit",
    "glass wall x 0.2", "level glass", "facade x 0.2", "facade weather", "paving v2 (x 0.05, 2 cells a unit)",
    "glass wall v2 (x 0.18, 3 panes a unit)",
};

/* Round 6's step-5 surfaces (a 40 x 40 slab seen across from 7 units up, a 40 x 16 wall at an angle, a block; the sun
   on, the flat ambient; the bump 0), the scene moved (x, z) by (200, 130) units a place. */
static void palette_scene(const SmokeWindow *smoke, uint32_t kind, uint32_t place, LookScene *scene) {
    const float dx = 200.0f * (float)place;
    const float dz = 130.0f * (float)place;
    const bool glass_wall = kind == PALETTE_GLASS || kind == PALETTE_GLASS_V2;
    BTBHGPUSceneLighting lighting = f_lighting(1.0f, glass_wall ? 1.0f : 0.35f);
    uint32_t surface = 0u;
    if (glass_wall) {
        const float eye[3] = {dx + 4.0f, 3.0f, dz + 5.0f};
        const float look[3] = {dx, 3.0f, dz - 3.0f};
        const SmokeCamera camera = look_at(eye, look, 0.8f);
        scene_begin(scene, &camera, &lighting);
        surface = scene_add(scene, smoke->cube, dx, 4.0f, dz - 3.1f, 40.0f, 16.0f, 0.2f, slate);
    } else if (kind == PALETTE_FACADE || kind == PALETTE_WEATHER) {
        const float eye[3] = {dx + 6.0f, 4.0f, dz + 5.0f};
        const float look[3] = {dx, 1.0f, dz};
        const SmokeCamera camera = look_at(eye, look, 0.8f);
        scene_begin(scene, &camera, &lighting);
        surface = scene_add(scene, smoke->cube, dx, 1.25f, dz, 2.0f, 2.5f, 2.0f, stone);
    } else {
        const float eye[3] = {dx, 7.0f, dz + 6.0f};
        const float look[3] = {dx, 0.0f, dz - 2.0f};
        const SmokeCamera camera = look_at(eye, look, 0.8f);
        scene_begin(scene, &camera, &lighting);
        surface = scene_add(scene, smoke->cube, dx, -0.05f, dz, 40.0f, 0.1f, 40.0f,
            kind == PALETTE_GLASS_ROOF ? slate : stone);
    }
    scene->post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
    float *detail = scene->batches[surface].detail_parameters;
    switch (kind) {
    case PALETTE_GROUND: detail[0] = 0.2f; detail[2] = 2.0f; detail[3] = 1.0f; break;
    case PALETTE_GRASS: detail[0] = 0.3f; detail[2] = 2.0f; detail[3] = 2.0f; break;
    case PALETTE_PAVING: detail[0] = 0.2f; detail[2] = 0.5f; detail[3] = 4.0f; break;
    case PALETTE_PAVING_SMALL: detail[0] = 0.2f; detail[2] = 2.0f; detail[3] = 4.0f; break;
    case PALETTE_GLASS:
    case PALETTE_GLASS_ROOF: detail[0] = 0.2f; detail[2] = 1.0f; detail[3] = 5.0f; break;
    case PALETTE_FACADE: detail[0] = 0.2f; detail[2] = 2.0f; detail[3] = 3.0f; break;
    case PALETTE_PAVING_V2: detail[0] = 0.05f; detail[2] = 2.0f; detail[3] = 4.0f; break;
    case PALETTE_GLASS_V2: detail[0] = 0.18f; detail[1] = 0.06f; detail[2] = 3.0f; detail[3] = 5.0f; break;
    default: detail[3] = (float)BTBH_GPU_SCENE_DETAIL_FACADE_WEATHER; break;
    }
}

/* The shimmer scenes (Round 7's): v2's paving (a plaza far off), v2's glass (a wall far off), the plaza without a
   pattern. */
enum { SHIMMER_PAVING = 0, SHIMMER_GLASS, SHIMMER_PLAIN, SHIMMER_KINDS };
static const char *const shimmer_names[SHIMMER_KINDS] = {"paving (v2)", "glass wall (v2)", "plain (no pattern)"};
/* The camera's sub-pixel jitter, frame by frame (a temporal upscaler's kind: up to a pixel apart). */
static const float jitters[JITTERS][2] = {
    {0.0f, 0.0f}, {0.5f, 0.25f}, {0.25f, 0.75f}, {0.75f, 0.5f},
    {0.125f, 0.375f}, {0.625f, 0.875f}, {0.375f, 0.125f}, {0.875f, 0.625f},
};

/* A shimmer scene, far off, the camera moved a sub-pixel `jitter` a frame: a 400 x 400 plaza of v2's paving (or none)
   seen from 8 units up looking 27 degrees down, or a 160 x 50 wall of v2's glass 30 units off at an angle. */
static void shimmer_scene(const SmokeWindow *smoke, uint32_t kind, uint32_t jitter, LookScene *scene) {
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    if (kind == SHIMMER_GLASS) {
        const float eye[3] = {6.0f, 6.0f, 6.0f};
        const float look[3] = {-14.0f, 9.0f, -30.0f};
        const SmokeCamera camera = look_at_jittered(eye, look, world_up, 0.8f, NULL, jitters[jitter]);
        BTBHGPUSceneLighting lighting = f_lighting(1.0f, 1.0f);
        scene_begin(scene, &camera, &lighting);
        const uint32_t wall = scene_add(scene, smoke->cube, 0.0f, 25.0f, -30.1f, 160.0f, 50.0f, 0.2f, slate);
        const float detail[4] = {0.18f, 0.06f, 3.0f, 5.0f};
        memcpy(scene->batches[wall].detail_parameters, detail, sizeof(detail));
    } else {
        const float eye[3] = {0.0f, 8.0f, 10.0f};
        const float look[3] = {0.0f, 0.0f, -6.0f};
        const SmokeCamera camera = look_at_jittered(eye, look, world_up, 0.8f, NULL, jitters[jitter]);
        BTBHGPUSceneLighting lighting = f_lighting(1.0f, 0.35f);
        scene_begin(scene, &camera, &lighting);
        const uint32_t plaza = scene_add(scene, smoke->cube, 0.0f, -0.05f, -150.0f, 400.0f, 0.1f, 400.0f, stone);
        if (kind == SHIMMER_PAVING) {
            const float detail[4] = {0.05f, 0.0f, 2.0f, 4.0f};
            memcpy(scene->batches[plaza].detail_parameters, detail, sizeof(detail));
        }
    }
    scene->post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
}

/* The paving straight down (2 cells a unit, the bump 0, albedo variation `x`): `pixels_per_cell` of the big picture a
   cell, round the cell (centre_cell, centre_cell); the flat ambient alone. */
static void paving_scene(const SmokeWindow *smoke, float x, float pixels_per_cell, float centre_cell,
    LookScene *scene) {
    const float half = (float)BIG_SIZE / pixels_per_cell * 0.25f;
    const float centre = centre_cell * 0.5f;
    const SmokeCamera camera = top_down(centre, centre, half);
    BTBHGPUSceneLighting lighting = f_lighting(0.0f, 1.0f);
    scene_begin(scene, &camera, &lighting);
    const uint32_t slab = scene_add(scene, smoke->cube, centre, -0.05f, centre, 2.0f * half + 4.0f, 0.1f,
        2.0f * half + 4.0f, stone);
    const float detail[4] = {x, 0.0f, 2.0f, (float)BTBH_GPU_SCENE_DETAIL_PAVING};
    memcpy(scene->batches[slab].detail_parameters, detail, sizeof(detail));
    scene->post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
}

/* ------------------------------------------------------------------------------------ the bake */

/* The bake's line in `said`: its bytes and milliseconds (false when there is none). */
static bool bake_line(const char *said, unsigned long long *bytes, double *milliseconds) {
    const char *line = strstr(said, "BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: baked the lean surface detail: ");
    if (line == NULL) {
        return false;
    }
    const char *at = strstr(line, " mips each, ");
    assert(at != NULL);
    *bytes = strtoull(at + strlen(" mips each, "), NULL, 10);
    at = strstr(line, "), in ");
    assert(at != NULL);
    *milliseconds = strtod(at + strlen("), in "), NULL);
    return true;
}

typedef struct FolderCopy {
    const char *to;
    const char *skipped;
    uint32_t copied;
} FolderCopy;

static SDL_EnumerationResult SDLCALL copy_entry(void *user, const char *directory, const char *file) {
    FolderCopy *copy = (FolderCopy *)user;
    char from[1024];
    char to[1024];
    const size_t length = strlen(directory);
    const bool separated = length > 0u && (directory[length - 1u] == '/' || directory[length - 1u] == '\\');
    (void)snprintf(from, sizeof(from), separated ? "%s%s" : "%s/%s", directory, file);
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(from, &info) || info.type != SDL_PATHTYPE_FILE ||
        strncmp(file, copy->skipped, strlen(copy->skipped)) == 0) {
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

static void remove_folder(const char *path) {
    (void)SDL_EnumerateDirectory(path, remove_entry, NULL);
    (void)SDL_RemovePath(path);
}

/* A lean prewarm (into the picture target): its result and report. */
static BTBHGPUResult prewarm_lean_result(SmokeWindow *smoke, const LookScene *scene, BTBHGPUSceneReport *report) {
    BTBHGPUScenePost post = scene->post;
    post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    memset(report, 0, sizeof(*report));
    return btbh_gpu_window_scene_prewarm_render_to_target(
        smoke->window,
        smoke->picture,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, PICTURE_SIZE, PICTURE_SIZE, &scene->lighting, &post, scene->batches, scene->count,
        report);
}

/* A lean prewarm (into the picture target): the objects it made. */
static uint32_t prewarm_lean(SmokeWindow *smoke, const LookScene *scene) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = prewarm_lean_result(smoke, scene, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "prewarm: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    return report.prewarm_created_count;
}

#if !defined(__APPLE__)
/* The SPIR-V module `from` written to `to` without its names (every OpName and OpMemberName: what spirv-opt
   --strip-debug drops of them), which must name none of `needle` after. */
static void strip_names(const char *from, const char *to, const char *needle) {
    size_t size = 0u;
    uint8_t *bytes = (uint8_t *)SDL_LoadFile(from, &size);
    assert(bytes != NULL && size % 4u == 0u && size >= 20u);
    uint8_t *out = (uint8_t *)malloc(size);
    assert(out != NULL);
    memcpy(out, bytes, 20u);
    size_t written = 20u;
    uint32_t names = 0u;
    for (size_t index = 20u; index < size;) {
        uint32_t word = 0u;
        memcpy(&word, bytes + index, sizeof(word));
        const size_t length = (size_t)(word >> 16u) * 4u;
        const uint32_t opcode = word & 0xffffu;
        assert(length > 0u && index + length <= size);
        if (opcode == 5u || opcode == 6u) {
            names += 1u;
        } else {
            memcpy(out + written, bytes + index, length);
            written += length;
        }
        index += length;
    }
    const size_t needle_length = strlen(needle);
    bool named = false;
    for (size_t at = 0u; at + needle_length <= written && !named; ++at) {
        named = memcmp(out + at, needle, needle_length) == 0;
    }
    assert(names > 0u && !named);
    assert(SDL_SaveFile(to, out, written));
    free(out);
    SDL_free(bytes);
}
#endif

/* A copy of the shader folder beside it, `name`, without the files whose names start with `skipped`; the path in
   `folder`. */
static void folder_without(const char *name, const char *skipped, char folder[1024]) {
    (void)snprintf(folder, 1024, "%s/../%s", BTBH_GPU_SMOKE_SHADER_DIR, name);
    remove_folder(folder);
    assert(SDL_CreateDirectory(folder));
    FolderCopy copy = {folder, skipped, 0u};
    assert(SDL_EnumerateDirectory(BTBH_GPU_SMOKE_SHADER_DIR, copy_entry, &copy));
    assert(copy.copied > 300u);
}

/* The device's bake (BTBHGPUDevice.lean_detail_texture and _sampler) and the runtimes that hold it. */
static void device_bake(const BTBHGPUDevice *device, bool *baked, uint32_t *users) {
    *baked = device->lean_detail_texture != NULL && device->lean_detail_sampler != NULL;
    *users = device->lean_detail_users;
    /* (An array with no runtime holding it, or a runtime holding none, is a leak or a dangling binding.) */
    assert(*baked == (*users > 0u));
}

static void check_bake(BTBHGPUDevice *device) {
    static LazyLog lazy;
    LookScene paving;
    LookScene glass;
    bool baked = false;
    uint32_t users = 0u;
    device_bake(device, &baked, &users);
    assert(!baked);
    /* A window that never sets the bit: full frames with every pattern (the paving and the glass close up): nothing of
       the bake's, and no line. */
    SmokeWindow full = open_window(device, "BTBH lean look smoke: full only");
    close_scene(&full, SET_SPOT, CLOSE_PAVING, 0u, 0u, &paving);
    close_scene(&full, SET_SPOT, CLOSE_GLASS, 0u, 0u, &glass);
    Capture capture = capture_begin();
    free(picture(&full, &paving, false));
    free(picture(&full, &glass, false));
    char *said = capture_end(&capture);
    lazy_take(full.window, &lazy);
    device_bake(device, &baked, &users);
    printf("the bake, a full-only window: %u bake lines; %u of the bake's objects among %u entries; lean set runtimes "
        "%u, holding the bake %u; the device baked %d\n", count_lines_with(said, "baked the lean surface detail"),
        lazy_bake_objects(&lazy, NULL), lazy.count, btbh_gpu_scene_lean_pipeline_runtimes(full.window),
        btbh_gpu_scene_lean_detail_runtimes(full.window), (int)baked);
    (void)fflush(stdout);
    assert(count_lines_with(said, "baked the lean surface detail") == 0u && lazy_bake_objects(&lazy, NULL) == 0u);
    assert(btbh_gpu_scene_lean_pipeline_runtimes(full.window) == 0u && btbh_gpu_scene_lean_detail_runtimes(full.window)
        == 0u && !baked);
    SDL_free(said);

    /* The first lean frame in the process bakes the device's array and says so; the frames after it bake nothing. */
    SmokeWindow lean = open_window(device, "BTBH lean look smoke: the bake");
    close_scene(&lean, SET_SPOT, CLOSE_PAVING, 0u, 0u, &paving);
    capture = capture_begin();
    free(picture(&lean, &paving, true));
    said = capture_end(&capture);
    lazy_take(lean.window, &lazy);
    unsigned long long bytes = 0u;
    double milliseconds = 0.0;
    const bool lined = bake_line(said, &bytes, &milliseconds);
    const uint32_t first_objects = lazy_bake_objects(&lazy, NULL);
    device_bake(device, &baked, &users);
    printf("the bake, the first lean frame: %u bake lines (%llu bytes, %.2f ms); %u of the bake's objects; holding "
        "runtimes %u; the device's users %u\n", count_lines_with(said, "baked the lean surface detail"), bytes,
        milliseconds, first_objects, btbh_gpu_scene_lean_detail_runtimes(lean.window), users);
    (void)fflush(stdout);
    assert(lined && count_lines_with(said, "baked the lean surface detail") == 1u && bytes == BAKED_BYTES);
    assert(strstr(said, "baked the lean surface detail: 3 layers of 512 x 512 RGBA8, 10 mips each, 4194300 bytes "
        "(4.19 MB), in ") != NULL);
    assert(strstr(said, "draws, waited for, ") != NULL && strstr(said, "sampled trilinear (said once a process)") !=
        NULL);
    /* (The array, its sampler, its pipeline and its fragment shader.) */
    assert(first_objects >= 4u);
    /* (A render into a target draws with the window's aside runtime: bit 2.) */
    assert(btbh_gpu_scene_lean_detail_runtimes(lean.window) == 2u && baked && users == 1u);
    SDL_free(said);
    close_scene(&lean, SET_SPOT, CLOSE_GLASS, 0u, 0u, &glass);
    capture = capture_begin();
    free(picture(&lean, &paving, true));
    free(picture(&lean, &glass, true));
    said = capture_end(&capture);
    lazy_take(lean.window, &lazy);
    printf("the bake, two lean frames after it: %u bake lines; %u of the bake's objects\n",
        count_lines_with(said, "baked the lean surface detail"), lazy_bake_objects(&lazy, NULL));
    (void)fflush(stdout);
    assert(count_lines_with(said, "baked the lean surface detail") == 0u && lazy_bake_objects(&lazy, NULL) == 0u);
    SDL_free(said);

    /* Another window's runtime takes the device's array: no line and none of the bake's objects; closing it gives it
       back, the array kept for the first. */
    SmokeWindow other = open_window(device, "BTBH lean look smoke: another window");
    close_scene(&lean, SET_SPOT, CLOSE_PAVING, 0u, 0u, &paving);
    uint8_t *first = picture(&lean, &paving, true);
    /* (Each window's scene draws its own cube.) */
    close_scene(&other, SET_SPOT, CLOSE_PAVING, 0u, 0u, &paving);
    capture = capture_begin();
    uint8_t *second = picture(&other, &paving, true);
    said = capture_end(&capture);
    lazy_take(other.window, &lazy);
    device_bake(device, &baked, &users);
    printf("the bake, another window's first lean frame: %u bake lines; %u of the bake's objects; the device's users "
        "%u\n", count_lines_with(said, "baked the lean surface detail"), lazy_bake_objects(&lazy, NULL), users);
    (void)fflush(stdout);
    assert(count_lines_with(said, "baked the lean surface detail") == 0u && lazy_bake_objects(&lazy, NULL) == 0u);
    assert(btbh_gpu_scene_lean_detail_runtimes(other.window) == 2u && baked && users == 2u);
    expect_same("the bake, another window's lean frame against the first window's", second, first);
    free(first);
    free(second);
    SDL_free(said);
    close_window(&other);
    device_bake(device, &baked, &users);
    assert(baked && users == 1u);

    /* A shader folder without the bake's shader while the device holds its array: a lean frame draws there (it needs no
       bake shader), taking the array. */
    char folder[1024];
    folder_without("btbh_lean_look_smoke_shaders", "production_detail_bake.frag.", folder);
    set_shader_dir(folder);
    SmokeWindow shared = open_window(device, "BTBH lean look smoke: no bake shader, the device's array");
    close_scene(&shared, SET_SPOT, CLOSE_PAVING, 0u, 0u, &paving);
    free(picture(&shared, &paving, true));
    lazy_take(shared.window, &lazy);
    device_bake(device, &baked, &users);
    printf("the bake, a folder without production_detail_bake.frag, the device holding its array: a lean frame draws "
        "(%u of the bake's objects; the device's users %u)\n", lazy_bake_objects(&lazy, NULL), users);
    (void)fflush(stdout);
    assert(lazy_bake_objects(&lazy, NULL) == 0u && users == 2u);
    close_window(&shared);

    /* The last runtime gives the array back: the device releases it. */
    close_window(&lean);
    device_bake(device, &baked, &users);
    printf("the bake, the last window that held it closed: the device baked %d, its users %u\n", (int)baked, users);
    (void)fflush(stdout);
    assert(!baked && users == 0u);

    /* The same folder, the device holding none: a lean frame and a lean prewarm fail, naming the bake's shader; a full
       frame draws there. */
    SmokeWindow missing = open_window(device, "BTBH lean look smoke: no bake shader");
    close_scene(&missing, SET_SPOT, CLOSE_PAVING, 0u, 0u, &paving);
    BTBHGPUSceneReport report;
    BTBHGPUResult refused = render_into(&missing, missing.picture, PICTURE_SIZE, &paving, true, &report);
    printf("the bake, a folder without production_detail_bake.frag, the device holding none: a lean frame: %d (%s)\n",
        (int)refused, report.message);
    (void)fflush(stdout);
    assert(refused == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(report.message, "production_detail_bake.frag") != NULL);
    refused = prewarm_lean_result(&missing, &paving, &report);
    printf("the bake, there: a lean prewarm: %d (%s)\n", (int)refused, report.message);
    (void)fflush(stdout);
    assert(refused == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(report.message, "production_detail_bake.frag") != NULL);
    free(picture(&missing, &paving, false));
    lazy_take(missing.window, &lazy);
    device_bake(device, &baked, &users);
    assert(lazy_bake_objects(&lazy, NULL) == 0u && btbh_gpu_scene_lean_detail_runtimes(missing.window) == 0u &&
        !baked);
    close_window(&missing);
    set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    remove_folder(folder);

#if !defined(__APPLE__)
    /* A stale lean file (0.24.0's, which doesn't sample the baked surface detail; here another scene shader under its
       name) beside the bake's shader: a lean frame fails naming it, rather than draw the old look. (SPIR-V keeps its
       resources' names; a metallib is taken by its name alone, so Metal draws whatever file is there.) */
    folder_without("btbh_lean_look_smoke_stale", "production_model_lean_spot.frag.", folder);
    char from[1024];
    char to[1024];
    (void)snprintf(from, sizeof(from), "%s/production_model_unshadowed.frag%s", BTBH_GPU_SMOKE_SHADER_DIR,
        SMOKE_SHADER_EXTENSION);
    (void)snprintf(to, sizeof(to), "%s/production_model_lean_spot.frag%s", folder, SMOKE_SHADER_EXTENSION);
    assert(SDL_CopyFile(from, to));
    set_shader_dir(folder);
    SmokeWindow stale = open_window(device, "BTBH lean look smoke: a stale lean file");
    close_scene(&stale, SET_SPOT, CLOSE_PAVING, 0u, 0u, &paving);
    refused = render_into(&stale, stale.picture, PICTURE_SIZE, &paving, true, &report);
    printf("the bake, a stale production_model_lean_spot.frag beside the bake's shader: a lean frame: %d (%s)\n",
        (int)refused, report.message);
    (void)fflush(stdout);
    assert(refused == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(report.message, "doesn't sample the baked surface detail (build the shaders from 0.25.0") != NULL);
    assert(strstr(report.message, "production_model_lean_spot.frag") != NULL);
    close_window(&stale);
    /* The real lean file stripped of every name can't be told from a stale one, so it isn't refused: it draws (a window
       of its own, whose shader checks read the file afresh). */
    (void)snprintf(from, sizeof(from), "%s/production_model_lean_spot.frag%s", BTBH_GPU_SMOKE_SHADER_DIR,
        SMOKE_SHADER_EXTENSION);
    strip_names(from, to, "lean_detail_texture");
    SmokeWindow stripped = open_window(device, "BTBH lean look smoke: a lean file without names");
    close_scene(&stripped, SET_SPOT, CLOSE_PAVING, 0u, 0u, &paving);
    const BTBHGPUResult nameless = render_into(&stripped, stripped.picture, PICTURE_SIZE, &paving, true, &report);
    printf("the bake, production_model_lean_spot.frag stripped of its names beside the bake's shader: a lean frame: %d "
        "(%s)\n", (int)nameless, report.message);
    (void)fflush(stdout);
    assert(nameless == BTBH_GPU_OK);
    close_window(&stripped);
    set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    remove_folder(folder);
#endif
    device_bake(device, &baked, &users);
    assert(!baked);

    /* A folder without production_post.vert, the call's post vertex shader passed from elsewhere: the bake draws with
       the call's (it isn't looked for beside the lean file). */
    folder_without("btbh_lean_look_smoke_post", "production_post.vert.", folder);
    set_shader_dir(folder);
    (void)snprintf(shader_paths[9], sizeof(shader_paths[9]), "%s/production_post.vert%s", BTBH_GPU_SMOKE_SHADER_DIR,
        SMOKE_SHADER_EXTENSION);
    SmokeWindow elsewhere = open_window(device, "BTBH lean look smoke: the post vertex shader elsewhere");
    close_scene(&elsewhere, SET_SPOT, CLOSE_PAVING, 0u, 0u, &paving);
    const BTBHGPUResult drawn = render_into(&elsewhere, elsewhere.picture, PICTURE_SIZE, &paving, true, &report);
    device_bake(device, &baked, &users);
    printf("the bake, a folder without production_post.vert, the call's from elsewhere: a lean frame: %d (%s); the "
        "device baked %d\n", (int)drawn, report.message, (int)baked);
    (void)fflush(stdout);
    assert(drawn == BTBH_GPU_OK && baked && users == 1u);
    close_window(&elsewhere);
    set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    remove_folder(folder);
    device_bake(device, &baked, &users);
    assert(!baked);

    /* A lean prewarm on a device without the array bakes it in its step (the lazy creation log keeps what frames make,
       not a prewarm's: the runtimes' hook and the device say it), without a line (once a process); the frames after it
       make none of the bake's objects. */
    SmokeWindow warmed = open_window(device, "BTBH lean look smoke: a lean prewarm");
    close_scene(&warmed, SET_SPOT, CLOSE_PAVING, 0u, 0u, &paving);
    capture = capture_begin();
    const uint32_t made = prewarm_lean(&warmed, &paving);
    said = capture_end(&capture);
    const uint32_t prewarm_baked = btbh_gpu_scene_lean_detail_runtimes(warmed.window);
    device_bake(device, &baked, &users);
    lazy_take(warmed.window, &lazy);
    free(picture(&warmed, &paving, true));
    free(picture(&warmed, &paving, true));
    lazy_take(warmed.window, &lazy);
    printf("the bake, a lean prewarm: made %u objects, holding runtimes %u, the device baked %d (%u bake lines); the "
        "two frames after it made %u of the bake's objects among %u entries\n", made, prewarm_baked, (int)baked,
        count_lines_with(said, "baked the lean surface detail"), lazy_bake_objects(&lazy, NULL), lazy.count);
    (void)fflush(stdout);
    assert(prewarm_baked == 2u && baked && users == 1u && lazy_bake_objects(&lazy, NULL) == 0u);
    assert(count_lines_with(said, "baked the lean surface detail") == 0u);
    SDL_free(said);
    close_window(&warmed);
    close_window(&full);
    device_bake(device, &baked, &users);
    assert(!baked);
}

/* The bake once a device, through each kind of runtime: a scene with the patterns (paving, glass, ground and a facade)
   presented in a window (its own runtime, the frame copied out), rendered into a target of the window's size (the
   aside runtime) and through target view 1 (its own runtime): the same bytes, apart from the scene without its
   patterns; one bake for all three (the present's lazy creation log has the bake's objects, the two renders' none, and
   the device keeps one array, which each runtime holds: the hook), given back as each runtime goes. Each runtime first
   draws the scene with the full shaders, so that the lean frame's log holds the lean objects alone (the window's log
   keeps its last BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY entries). */
static void runtimes_scene(const SmokeWindow *smoke, LookScene *scene, bool patterns) {
    const float eye[3] = {3.0f, 4.0f, 7.0f};
    const float centre[3] = {0.0f, 0.5f, 0.0f};
    const SmokeCamera camera = look_at(eye, centre, 0.9f);
    BTBHGPUSceneLighting lighting = f_lighting(1.0f, 0.6f);
    apply_set(&lighting, SET_SPOT);
    scene_begin(scene, &camera, &lighting);
    static const float details[4][4] = {
        {0.2f, 0.0f, 2.0f, 4.0f}, {0.2f, 0.0f, 1.0f, 5.0f}, {0.2f, 0.0f, 2.0f, 1.0f}, {0.2f, 0.0f, 2.0f, 3.0f},
    };
    const uint32_t surfaces[4] = {
        scene_add(scene, smoke->cube, 0.0f, -0.05f, 0.0f, 12.0f, 0.1f, 12.0f, stone),
        scene_add(scene, smoke->cube, -2.0f, 1.5f, -2.0f, 3.0f, 3.0f, 0.4f, slate),
        scene_add(scene, smoke->cube, 2.5f, 0.1f, 1.5f, 2.0f, 0.2f, 2.0f, stone),
        scene_add(scene, smoke->cube, 1.5f, 1.0f, -1.5f, 1.5f, 2.0f, 1.5f, stone),
    };
    for (uint32_t index = 0u; index < 4u; ++index) {
        if (patterns) {
            memcpy(scene->batches[surfaces[index]].detail_parameters, details[index], sizeof(details[index]));
        }
    }
    scene->post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
}

/* The scene presented in the window at 160 x 90 (its size), lean or full, its frame copied out into `copied` and read
   back. */
static uint8_t *runtime_present(SmokeWindow *smoke, BTBHGPUTexture *copied, const LookScene *scene, bool lean) {
    BTBHGPUScenePost post = scene->post;
    if (lean) {
        post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    }
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_present_instances(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, 160u, 90u,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &post, &scene->instances[0][0], scene->count, scene->count, scene->batches, scene->count,
        20u, 24u, 30u, 255u, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "present: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    BTBHGPUTextureReport texture_report;
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, copied, &texture_report) == BTBH_GPU_OK);
    return read_texture(smoke->window, copied);
}

/* The scene rendered into `target` at 160 x 90 (the window's size), lean or full, through `view` (NULL: the aside
   runtime), and read back. */
static uint8_t *runtime_picture(SmokeWindow *smoke, BTBHGPUTexture *target, const LookScene *scene,
    const BTBHGPUSceneTargetView *view, bool lean) {
    BTBHGPUScenePost post = scene->post;
    if (lean) {
        post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    }
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_render_to_target_view(
        smoke->window, target,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, 160u, 90u,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &post, &scene->instances[0][0], scene->count, scene->count, scene->batches,
        scene->scene_visibility, scene->shadow_visibility, scene->count, 20u, 24u, 30u, 255u, view, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "render into a target (view %u): %s\n", view != NULL ? view->view_id : 0u, report.message);
    }
    assert(result == BTBH_GPU_OK);
    return read_texture(smoke->window, target);
}

static void check_runtimes(BTBHGPUDevice *device) {
    static LazyLog lazy;
    bool baked = false;
    uint32_t users = 0u;
    device_bake(device, &baked, &users);
    assert(!baked);
    SmokeWindow smoke = open_window(device, "BTBH lean look smoke: the runtimes");
    BTBHGPUTextureReport texture_report;
    BTBHGPUTexture *copied = btbh_gpu_window_render_target_create(
        smoke.window, 160u, 90u, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    BTBHGPUTexture *target = btbh_gpu_window_render_target_create(
        smoke.window, 160u, 90u, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(copied != NULL && target != NULL);
    LookScene scene;
    runtimes_scene(&smoke, &scene, true);
    BTBHGPUSceneTargetView view;
    memset(&view, 0, sizeof(view));
    view.view_id = 1u;
    /* (The window's own runtime: a full present, then the lean one, which bakes.) */
    free(runtime_present(&smoke, copied, &scene, false));
    lazy_take(smoke.window, &lazy);
    uint8_t *presented = runtime_present(&smoke, copied, &scene, true);
    lazy_take(smoke.window, &lazy);
    const uint32_t present_objects = lazy_bake_objects(&lazy, NULL);
    const SDL_GPUTexture *array = device->lean_detail_texture;
    /* (The aside runtime and target view 1's, each first full, then lean: they take the device's array.) */
    free(runtime_picture(&smoke, target, &scene, NULL, false));
    free(runtime_picture(&smoke, target, &scene, &view, false));
    lazy_take(smoke.window, &lazy);
    uint8_t *rendered = runtime_picture(&smoke, target, &scene, NULL, true);
    uint8_t *viewed = runtime_picture(&smoke, target, &scene, &view, true);
    lazy_take(smoke.window, &lazy);
    const uint32_t render_objects = lazy_bake_objects(&lazy, NULL);
    const uint32_t holding = btbh_gpu_scene_lean_detail_runtimes(smoke.window);
    device_bake(device, &baked, &users);
    LookScene plain;
    runtimes_scene(&smoke, &plain, false);
    uint8_t *unpatterned = runtime_picture(&smoke, target, &plain, NULL, true);
    const Difference apart = difference_masked_count(rendered, unpatterned, NULL, 160u * 90u);
    const Difference view_apart = difference_masked_count(viewed, presented, NULL, 160u * 90u);
    const Difference target_apart = difference_masked_count(rendered, presented, NULL, 160u * 90u);
    printf("the runtimes: a lean scene with the patterns presented in the window (its runtime), rendered into a target "
        "(the aside runtime) and through target view 1: %u and %u of %u texels apart from the present; %u apart from "
        "the scene without its patterns; the bake's objects: %u in the present's lazy log, %u in the two renders'; "
        "holding runtimes %u, the device's users %u, its array the present's %d\n", target_apart.texels,
        view_apart.texels, 160u * 90u, apart.texels, present_objects, render_objects, holding, users,
        (int)(device->lean_detail_texture == array));
    (void)fflush(stdout);
    assert(target_apart.texels == 0u && view_apart.texels == 0u);
    assert(memcmp(presented, rendered, 160u * 90u * 4u) == 0 && memcmp(presented, viewed, 160u * 90u * 4u) == 0);
    assert(apart.texels >= 1000u);
    /* (One bake: the array, its sampler, its pipeline and its fragment shader, once, in the present.) */
    assert(present_objects >= 4u && render_objects == 0u && holding == 7u && baked && users == 3u);
    assert(array != NULL && device->lean_detail_texture == array);
    free(presented);
    free(rendered);
    free(viewed);
    free(unpatterned);
    /* (Each runtime gives the array back as it goes: the view's, then the window's two.) */
    assert(btbh_gpu_window_scene_release_target_view(smoke.window, 1u) == BTBH_GPU_OK);
    device_bake(device, &baked, &users);
    assert(baked && users == 2u && btbh_gpu_scene_lean_detail_runtimes(smoke.window) == 3u);
    btbh_gpu_texture_destroy(copied);
    btbh_gpu_texture_destroy(target);
    close_window(&smoke);
    device_bake(device, &baked, &users);
    printf("the runtimes: the view released, then the window: the device's users 2, then %u (baked %d)\n", users,
        (int)baked);
    (void)fflush(stdout);
    assert(!baked && users == 0u);
}

/* ------------------------------------------------------------------------------------ the look, file by file */

static void check_l2(SmokeWindow *smoke, uint32_t set) {
    int largest = 0;
    for (uint32_t face = 0u; face < 6u; ++face) {
        LookScene scene;
        l2_scene(smoke, set, face_normals[face], &scene);
        uint8_t *lean = picture(smoke, &scene, true);
        uint8_t *full = picture(smoke, &scene, false);
        char what[160];
        (void)snprintf(what, sizeof(what), "%s: the L2 ambient, normal (%.0f, %.0f, %.0f), against the full shader's",
            set_files[set], (double)face_normals[face][0], (double)face_normals[face][1],
            (double)face_normals[face][2]);
        const Difference d = expect_close(what, lean, full, KEPT_LEVELS);
        /* (The L1 band alone is below 0 at the normal: the face is lit by L2.) */
        const uint32_t lit = lit_texels(lean);
        printf("%s: %u texels lit by L2\n", what, lit);
        (void)fflush(stdout);
        assert(lit >= 4000u);
        largest = d.largest > largest ? d.largest : largest;
        char name[64];
        (void)snprintf(name, sizeof(name), "l2-%u-%u", set, face);
        dump(name, lean);
        free(lean);
        free(full);
    }
    printf("%s: the L2 ambient at six normals within %d levels of the full shader's\n", set_files[set], largest);
    (void)fflush(stdout);
}

static void check_reflection(SmokeWindow *smoke, uint32_t set) {
    for (uint32_t index = 0u; index < 4u; ++index) {
        LookScene scene;
        const float occlusion = index >= 2u ? 0.5f : 1.0f;
        reflection_scene(smoke, set, index % 2u, false, occlusion, &scene);
        uint8_t *lean = picture(smoke, &scene, true);
        uint8_t *full = picture(smoke, &scene, false);
        char what[192];
        (void)snprintf(what, sizeof(what), "%s: the L1 reflection, a rough cube from corner %u, occlusion %.1f, "
            "against the full shader's (the SH's at the reflection times the specular occlusion)", set_files[set],
            index % 2u, (double)occlusion);
        (void)expect_close(what, lean, full, KEPT_LEVELS);
        assert(drawn_texels(lean) >= 3000u);
        free(lean);
        free(full);
    }
    for (uint32_t corner = 0u; corner < 2u; ++corner) {
        LookScene scene;
        reflection_scene(smoke, set, corner, true, 1.0f, &scene);
        uint8_t *lean = picture(smoke, &scene, true);
        const uint32_t lit = lit_texels(lean);
        printf("%s: a smooth metal cube from corner %u (no diffuse): %u texels lit by its reflection\n",
            set_files[set], corner, lit);
        (void)fflush(stdout);
        assert(lit >= 3000u);
        char name[64];
        (void)snprintf(name, sizeof(name), "metal-%u-%u", set, corner);
        dump(name, lean);
        free(lean);
    }
}

static void check_wetness(SmokeWindow *smoke, uint32_t set) {
    LookScene scene;
    uint8_t *frames[2][2];
    for (uint32_t wet = 0u; wet < 2u; ++wet) {
        ground_scene(smoke, set, 1u, true, wet != 0u ? 1.0f : 0.0f, 0.0f, &scene);
        frames[wet][0] = picture(smoke, &scene, true);
        frames[wet][1] = picture(smoke, &scene, false);
        char what[160];
        (void)snprintf(what, sizeof(what), "%s: the ground (pattern 1 without grain) %s against the full shader's",
            set_files[set], wet != 0u ? "wet" : "dry");
        (void)expect_close(what, frames[wet][0], frames[wet][1], WET_LEVELS);
    }
    const Difference shown = difference(frames[1][1], frames[0][1]);
    printf("%s: the full shader's wet ground is %u texels apart from its dry ground\n", set_files[set], shown.texels);
    (void)fflush(stdout);
    assert(shown.texels >= 4000u);
    /* The rain's ripples aren't drawn: wet in the rain is the wet frame (the full shader's isn't). */
    ground_scene(smoke, set, 1u, true, 1.0f, 1.0f, &scene);
    uint8_t *rain = picture(smoke, &scene, true);
    uint8_t *rain_full = picture(smoke, &scene, false);
    char what[128];
    (void)snprintf(what, sizeof(what), "%s: the ground wet in the rain against wet (no ripples)", set_files[set]);
    expect_same(what, rain, frames[1][0]);
    assert(difference(rain_full, frames[1][1]).texels >= 1000u);
    free(rain);
    free(rain_full);
    for (uint32_t wet = 0u; wet < 2u; ++wet) {
        free(frames[wet][0]);
        free(frames[wet][1]);
    }
    /* The paving (pattern 4, x 0.2): darker wet under the ambient alone; glossier under the sun. */
    ground_scene(smoke, set, 4u, false, 0.0f, 0.0f, &scene);
    uint8_t *dry_dark = picture(smoke, &scene, true);
    ground_scene(smoke, set, 4u, false, 1.0f, 0.0f, &scene);
    uint8_t *wet_dark = picture(smoke, &scene, true);
    ground_scene(smoke, set, 4u, true, 0.0f, 0.0f, &scene);
    uint8_t *dry_sun = picture(smoke, &scene, true);
    ground_scene(smoke, set, 4u, true, 1.0f, 0.0f, &scene);
    uint8_t *wet_sun = picture(smoke, &scene, true);
    uint32_t brighter = 0u;
    uint32_t darker = 0u;
    brighter_darker(dry_dark, wet_dark, 6, &brighter, &darker);
    const uint32_t lit = lit_texels(dry_dark);
    const int dry_peak = brightest(dry_sun);
    const int wet_peak = brightest(wet_sun);
    const int dry_median = median_drawn(dry_sun);
    const int wet_median = median_drawn(wet_sun);
    /* (The full shader's, for the record.) */
    ground_scene(smoke, set, 4u, true, 0.0f, 0.0f, &scene);
    uint8_t *dry_full = picture(smoke, &scene, false);
    ground_scene(smoke, set, 4u, true, 1.0f, 0.0f, &scene);
    uint8_t *wet_full = picture(smoke, &scene, false);
    printf("%s: the paving under the ambient alone, wet darker than dry in %u of %u lit texels (brighter in %u); under "
        "the sun its brightest texel %d levels above the median wet against %d dry (brightest %d against %d; the full "
        "shader's %d against %d, brightest %d against %d)\n",
        set_files[set], darker, lit, brighter, wet_peak - wet_median, dry_peak - dry_median, wet_peak, dry_peak,
        brightest(wet_full) - median_drawn(wet_full), brightest(dry_full) - median_drawn(dry_full),
        brightest(wet_full), brightest(dry_full));
    (void)fflush(stdout);
    assert(lit >= 8000u && darker * 10u >= lit * 9u && brighter == 0u);
    /* (Glossier: the sun's highlight further above the surface, though the wet surface is darker. Not brighter than
       the dry paving's brightest texel: its light slabs in the sun reach the tone map's shoulder too. The slabs' baked
       shades already spread the dry paving: Round 6's flat step 3 stood 3 levels.) */
    assert(wet_peak - wet_median >= dry_peak - dry_median + 24);
    free(dry_full);
    free(wet_full);
    char name[64];
    (void)snprintf(name, sizeof(name), "paving-wet-%u", set);
    dump(name, wet_sun);
    free(dry_dark);
    free(wet_dark);
    free(dry_sun);
    free(wet_sun);
}

static void check_close(SmokeWindow *smoke, uint32_t set) {
    printf("%s: the bake up close (orthographic; against the full shader without its bump; levels of 255):\n",
        set_files[set]);
    for (uint32_t kind = 0u; kind < CLOSE_KINDS; ++kind) {
        for (uint32_t magnification = 0u; magnification < 2u; ++magnification) {
            for (uint32_t place = 0u; place < 2u; ++place) {
                LookScene scene;
                close_scene(smoke, set, kind, magnification, place, &scene);
                uint8_t *lean = picture(smoke, &scene, true);
                uint8_t *full = picture(smoke, &scene, false);
                const Difference d = difference(lean, full);
                printf("  %-7s %s %-6s: largest %3d mean %6.3f (%5u texels apart)\n", close_names[kind],
                    magnification == 0u ? "1 texel a pixel " : "2 pixels a texel", place == 0u ? "origin" : "far",
                    d.largest, d.mean, d.texels);
                if (kind == CLOSE_WEATHER) {
                    /* (No baked pattern: the street darkening.) */
                    assert(d.largest <= 1);
                } else if (place == 0u) {
                    assert(d.largest <= CLOSE_LEVELS);
                    assert(d.mean <= (magnification == 0u ? CLOSE_MEAN_1X : CLOSE_MEAN_2X));
                }
                char name[64];
                (void)snprintf(name, sizeof(name), "close-%s-%u-%u-%u", close_names[kind], set, magnification, place);
                dump(name, lean);
                free(lean);
                free(full);
            }
        }
    }
    (void)fflush(stdout);
}

/* ------------------------------------------------------------------------------------ _lean_spot: means, shimmer */

/* The mean colour of the texels of a surface's PALETTE_TILES frames in each one's mask (all of them, or where the mask
   is apart from its corner texel by more than 6 levels summed), taken in linear light and given as the level that
   light encodes to (Round 6's). */
static void mean_colour(uint8_t *const *frames, uint8_t *const *masks, bool all, double mean[3], uint32_t *texels) {
    double sum[3] = {0.0, 0.0, 0.0};
    uint32_t count = 0u;
    for (uint32_t tile = 0u; tile < PALETTE_TILES; ++tile) {
        const uint8_t *pixels = frames[tile];
        const uint8_t *mask = masks[tile];
        const int background = mask[0] + mask[1] + mask[2];
        for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
            const int m = mask[index * 4u] + mask[index * 4u + 1u] + mask[index * 4u + 2u];
            if (!all && abs(m - background) <= 6) {
                continue;
            }
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                sum[channel] += decode_level((double)pixels[index * 4u + channel]);
            }
            count += 1u;
        }
    }
    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        mean[channel] = count > 0u ? encode_level(sum[channel] / (double)count) : 0.0;
    }
    *texels = count;
}

static double mean_apart(const double a[3], const double b[3]) {
    double largest = 0.0;
    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        const double d = fabs(a[channel] - b[channel]);
        largest = d > largest ? d : largest;
    }
    return largest;
}

static void check_means(SmokeWindow *smoke) {
    printf("the means over large surfaces (_lean_spot; linear light, as levels; each over %u places):\n",
        PALETTE_TILES);
    for (uint32_t kind = 0u; kind < PALETTE_KINDS; ++kind) {
        uint8_t *lean[PALETTE_TILES];
        uint8_t *full[PALETTE_TILES];
        for (uint32_t place = 0u; place < PALETTE_TILES; ++place) {
            LookScene scene;
            palette_scene(smoke, kind, place, &scene);
            lean[place] = picture(smoke, &scene, true);
            full[place] = picture(smoke, &scene, false);
        }
        const bool all = kind != PALETTE_FACADE && kind != PALETTE_WEATHER;
        double full_mean[3];
        double lean_mean[3];
        uint32_t texels = 0u;
        mean_colour(full, lean, all, full_mean, &texels);
        mean_colour(lean, lean, all, lean_mean, &texels);
        printf("  %-38s full (%.1f, %.1f, %.1f); lean (%.1f, %.1f, %.1f), %.2f apart (%u texels)\n",
            palette_names[kind],
            full_mean[0], full_mean[1], full_mean[2], lean_mean[0], lean_mean[1], lean_mean[2],
            mean_apart(lean_mean, full_mean), texels);
        (void)fflush(stdout);
        assert(texels >= 2000u * PALETTE_TILES);
        assert(mean_apart(lean_mean, full_mean) <= PALETTE_LEVELS);
        for (uint32_t place = 0u; place < PALETTE_TILES; ++place) {
            free(lean[place]);
            free(full[place]);
        }
    }
}

/* Over a shimmer scene's frames, the texels drawn in all of them: the mean change of a channel from one frame to the
   next (levels), the share of texels that change by more than 8 levels (summed), and the mean change of 4 x 4 blocks'
   means (the blocks wholly drawn) (Round 7's). */
#define SHIMMER_BLOCK 4u
static double block_change(const uint8_t *a, const uint8_t *b, const uint8_t *mask) {
    double sum = 0.0;
    uint32_t blocks = 0u;
    for (uint32_t by = 0u; by < PICTURE_SIZE; by += SHIMMER_BLOCK) {
        for (uint32_t bx = 0u; bx < PICTURE_SIZE; bx += SHIMMER_BLOCK) {
            bool whole = true;
            double mean_a[3] = {0.0, 0.0, 0.0};
            double mean_b[3] = {0.0, 0.0, 0.0};
            for (uint32_t y = by; y < by + SHIMMER_BLOCK; ++y) {
                for (uint32_t x = bx; x < bx + SHIMMER_BLOCK; ++x) {
                    const uint32_t index = y * PICTURE_SIZE + x;
                    whole = whole && mask[index] != 0u;
                    for (uint32_t channel = 0u; channel < 3u; ++channel) {
                        mean_a[channel] += a[index * 4u + channel];
                        mean_b[channel] += b[index * 4u + channel];
                    }
                }
            }
            if (!whole) {
                continue;
            }
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                sum += fabs(mean_a[channel] - mean_b[channel]) / (double)(SHIMMER_BLOCK * SHIMMER_BLOCK);
            }
            blocks += 1u;
        }
    }
    return blocks > 0u ? sum / (double)(blocks * 3u) : 0.0;
}

typedef struct Shimmer {
    double change;   /* the mean change of a channel from frame to frame, levels */
    double flicker;  /* the share of texels changing by more than 8 levels (summed) from frame to frame */
    double blocks;   /* the mean change of 4 x 4 blocks' means from frame to frame: the coarser flicker, moire */
} Shimmer;

/* Over the texels the surface covers in every frame of `masks` (apart from `background` by more than 6 levels summed)
   and not next to one it doesn't (its edges left out). */
static Shimmer shimmer(uint8_t *const *frames, uint8_t *const *masks, const uint8_t *background) {
    static uint8_t drawn[PICTURE_SIZE * PICTURE_SIZE];
    static uint8_t mask[PICTURE_SIZE * PICTURE_SIZE];
    memset(drawn, 1, sizeof(drawn));
    for (uint32_t frame = 0u; frame < JITTERS; ++frame) {
        const uint8_t *m = masks[frame];
        for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
            int apart = 0;
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                apart += abs((int)m[index * 4u + channel] - (int)background[index * 4u + channel]);
            }
            drawn[index] = drawn[index] != 0u && apart > 6 ? 1u : 0u;
        }
    }
    for (uint32_t y = 0u; y < PICTURE_SIZE; ++y) {
        for (uint32_t x = 0u; x < PICTURE_SIZE; ++x) {
            bool inside = y > 0u && x > 0u && y + 1u < PICTURE_SIZE && x + 1u < PICTURE_SIZE;
            for (int dy = -1; inside && dy <= 1; ++dy) {
                for (int dx = -1; inside && dx <= 1; ++dx) {
                    inside = drawn[(uint32_t)((int)y + dy) * PICTURE_SIZE + (uint32_t)((int)x + dx)] != 0u;
                }
            }
            mask[y * PICTURE_SIZE + x] = inside ? 1u : 0u;
        }
    }
    Shimmer result;
    memset(&result, 0, sizeof(result));
    uint64_t changed = 0u;
    uint64_t counted = 0u;
    for (uint32_t frame = 0u; frame + 1u < JITTERS; ++frame) {
        const uint8_t *now = frames[frame];
        const uint8_t *next = frames[frame + 1u];
        const Difference d = difference_masked(now, next, mask);
        result.change += d.mean;
        result.blocks += block_change(now, next, mask);
        for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
            if (mask[index] == 0u) {
                continue;
            }
            int sum = 0;
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                const uint32_t at = index * 4u + channel;
                sum += abs((int)now[at] - (int)next[at]);
            }
            changed += sum > 8 ? 1u : 0u;
            counted += 1u;
        }
    }
    result.change /= (double)(JITTERS - 1u);
    result.blocks /= (double)(JITTERS - 1u);
    result.flicker = counted > 0u ? (double)changed / (double)counted : 0.0;
    return result;
}

static void check_shimmer(SmokeWindow *smoke) {
    printf("shimmer (_lean_spot; %u frames a sub-pixel jitter apart, levels of 255: a texel's mean change from frame "
        "to frame and the share changing by more than 8 summed; a 4 x 4 block's mean change):\n", JITTERS);
    for (uint32_t kind = 0u; kind < SHIMMER_KINDS; ++kind) {
        uint8_t *lean[JITTERS];
        uint8_t *full[JITTERS];
        for (uint32_t jitter = 0u; jitter < JITTERS; ++jitter) {
            LookScene scene;
            shimmer_scene(smoke, kind, jitter, &scene);
            lean[jitter] = picture(smoke, &scene, true);
            full[jitter] = picture(smoke, &scene, false);
        }
        LookScene empty;
        shimmer_scene(smoke, kind, 0u, &empty);
        memset(empty.scene_visibility, 0, sizeof(empty.scene_visibility));
        uint8_t *background = picture(smoke, &empty, false);
        const Shimmer full_measure = shimmer(full, full, background);
        const Shimmer lean_measure = shimmer(lean, full, background);
        printf("  %s (%u texels): full change %.3f, %5.2f %% over 8, blocks %.3f; lean change %.3f, %5.2f %% over 8, "
            "blocks %.3f\n", shimmer_names[kind], drawn_texels(full[0]), full_measure.change,
            100.0 * full_measure.flicker, full_measure.blocks, lean_measure.change, 100.0 * lean_measure.flicker,
            lean_measure.blocks);
        (void)fflush(stdout);
        if (kind != SHIMMER_PLAIN) {
            /* (The mips settle part of what the full shader's point samples don't, the paving's blocks included.) */
            assert(lean_measure.change < full_measure.change);
            assert(lean_measure.blocks < full_measure.blocks);
        }
        char name[64];
        (void)snprintf(name, sizeof(name), "shimmer-%u", kind);
        dump(name, lean[0]);
        for (uint32_t jitter = 0u; jitter < JITTERS; ++jitter) {
            free(lean[jitter]);
            free(full[jitter]);
        }
        free(background);
    }
}

/* ------------------------------------------------------------------------------------ the paving's blocks */

/* The paving's block (production_model.frag.hlsl btbh_lean_paving_sample) a cell position lies in: 8 x 8 cells, its
   odd rows a cell to the left. */
static void paving_block(double cell_x, double cell_z, int32_t *bx, int32_t *bz) {
    const double row = floor(cell_z);
    const double odd = row - 2.0 * floor(row * 0.5);
    *bx = (int32_t)floor((cell_x + odd) / 8.0);
    *bz = (int32_t)floor(cell_z / 8.0);
}

/* The cell a big picture's texel centre shows (paving_scene's camera). */
static void texel_cell(float pixels_per_cell, float centre_cell, uint32_t px, uint32_t pz, double *cell_x,
    double *cell_z) {
    const double first = (double)centre_cell - (double)BIG_SIZE * 0.5 / (double)pixels_per_cell;
    *cell_x = first + ((double)px + 0.5) / (double)pixels_per_cell;
    *cell_z = first + ((double)pz + 0.5) / (double)pixels_per_cell;
}

/* Seams: with x 0 the paving is its joints alone, which each block's transform keeps where they are: the lean frame
   matches the full shader's, on the blocks' borders as elsewhere. Each view is a pixel off the cells, so that the
   borders run through 2 x 2 quads, where a level taken from the transformed position's own derivatives would jump. */
static void check_seams(SmokeWindow *smoke) {
    static const float views[3][2] = {
        {64.0f, 8.0f + 1.0f / 64.0f}, {16.0f, 16.0f + 1.0f / 16.0f}, {4.0f, 64.0f + 1.0f / 4.0f},
    };
    static uint8_t border[BIG_SIZE * BIG_SIZE];
    static uint8_t inner[BIG_SIZE * BIG_SIZE];
    for (uint32_t view = 0u; view < 3u; ++view) {
        const float pixels_per_cell = views[view][0];
        const float centre_cell = views[view][1];
        LookScene scene;
        paving_scene(smoke, 0.0f, pixels_per_cell, centre_cell, &scene);
        uint8_t *lean = big_picture(smoke, &scene, true);
        uint8_t *full = big_picture(smoke, &scene, false);
        uint32_t borders = 0u;
        int32_t first_x = 0;
        int32_t first_z = 0;
        int32_t last_x = 0;
        int32_t last_z = 0;
        for (uint32_t pz = 0u; pz < BIG_SIZE; ++pz) {
            for (uint32_t px = 0u; px < BIG_SIZE; ++px) {
                double cx = 0.0;
                double cz = 0.0;
                texel_cell(pixels_per_cell, centre_cell, px, pz, &cx, &cz);
                int32_t bx = 0;
                int32_t bz = 0;
                paving_block(cx, cz, &bx, &bz);
                if (px == 0u && pz == 0u) {
                    first_x = bx;
                    first_z = bz;
                }
                last_x = bx;
                last_z = bz;
                bool on_border = false;
                static const int32_t steps[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (uint32_t step = 0u; step < 4u && !on_border; ++step) {
                    const int32_t nx = (int32_t)px + steps[step][0];
                    const int32_t nz = (int32_t)pz + steps[step][1];
                    if (nx < 0 || nz < 0 || nx >= (int32_t)BIG_SIZE || nz >= (int32_t)BIG_SIZE) {
                        continue;
                    }
                    double ncx = 0.0;
                    double ncz = 0.0;
                    texel_cell(pixels_per_cell, centre_cell, (uint32_t)nx, (uint32_t)nz, &ncx, &ncz);
                    int32_t nbx = 0;
                    int32_t nbz = 0;
                    paving_block(ncx, ncz, &nbx, &nbz);
                    on_border = nbx != bx || nbz != bz;
                }
                border[pz * BIG_SIZE + px] = on_border ? 1u : 0u;
                inner[pz * BIG_SIZE + px] = on_border ? 0u : 1u;
                borders += on_border ? 1u : 0u;
            }
        }
        const Difference all = difference_masked_count(lean, full, NULL, BIG_SIZE * BIG_SIZE);
        const Difference on = difference_masked_count(lean, full, border, BIG_SIZE * BIG_SIZE);
        const Difference off = difference_masked_count(lean, full, inner, BIG_SIZE * BIG_SIZE);
        printf("the paving's blocks, x 0 (the joints alone), %.0f pixels a cell (blocks %d..%d by %d..%d): against the "
            "full shader largest %d, mean %.3f; on the %u border texels largest %d, mean %.3f; elsewhere largest %d, "
            "mean %.3f\n", (double)pixels_per_cell, first_x, last_x, first_z, last_z, all.largest, all.mean, borders,
            on.largest, on.mean, off.largest, off.mean);
        (void)fflush(stdout);
        assert(last_x - first_x >= 1 && last_z - first_z >= 1 && borders > 0u);
        assert(all.largest <= CLOSE_LEVELS);
        assert(on.mean <= off.mean + SEAM_MEAN && on.largest <= off.largest + SEAM_LARGEST);
        char name[64];
        (void)snprintf(name, sizeof(name), "seams-%u-lean", view);
        dump_sized(name, lean, BIG_SIZE);
        (void)snprintf(name, sizeof(name), "seams-%u-full", view);
        dump_sized(name, full, BIG_SIZE);
        free(lean);
        free(full);
    }
}

/* Whole slabs: with x 0.2 (the slabs' shades on) at SLAB_PIXELS a cell, the two halves of each slab in view (its
   interior a cell each side of its middle, 3 pixels in from its joints and 1.5 from the middle) have the same mean but
   for the relief's grain, the full shader's as the lean frame's: a block border across a slab would give its halves two
   slabs' shades. The lean frame's largest step between a slab's halves no more than the full shader's and SLAB_STEP;
   also given for the slabs a straight border (odd rows not a cell to the left) would cut, odd rows' at x = 8k. */
#define SLAB_PIXELS 16u
#define SLAB_ROWS (BIG_SIZE / SLAB_PIXELS + 2u)
#define SLAB_COLUMNS (BIG_SIZE / SLAB_PIXELS / 2u + 3u)

static void check_slabs(SmokeWindow *smoke) {
    LookScene scene;
    paving_scene(smoke, 0.2f, (float)SLAB_PIXELS, 16.0f, &scene);
    uint8_t *pictures[2] = {big_picture(smoke, &scene, true), big_picture(smoke, &scene, false)};
    double first_x = 0.0;
    double first_z = 0.0;
    texel_cell((float)SLAB_PIXELS, 16.0f, 0u, 0u, &first_x, &first_z);
    const double first_row = floor(first_z);
    const double first_column = floor(first_x * 0.5) - 1.0;
    /* [picture][half] sums of the three channels, and the texels. */
    static double sums[2][2][SLAB_ROWS][SLAB_COLUMNS];
    static uint32_t counts[2][SLAB_ROWS][SLAB_COLUMNS];
    memset(sums, 0, sizeof(sums));
    memset(counts, 0, sizeof(counts));
    const double margin = 3.0 / (double)SLAB_PIXELS;
    const double middle = 1.5 / (double)SLAB_PIXELS;
    for (uint32_t pz = 0u; pz < BIG_SIZE; ++pz) {
        for (uint32_t px = 0u; px < BIG_SIZE; ++px) {
            double cx = 0.0;
            double cz = 0.0;
            texel_cell((float)SLAB_PIXELS, 16.0f, px, pz, &cx, &cz);
            /* (btbh_paving_slab: a slab is 2 cells along the rows, the odd rows half a slab on.) */
            const double row = floor(cz);
            const double odd = row - 2.0 * floor(row * 0.5);
            const double along = cx * 0.5 + 0.5 * odd;
            const double column = floor(along);
            const double local_x = (along - column) * 2.0;
            const double local_z = cz - row;
            if (local_z < margin || local_z > 1.0 - margin || local_x < margin || local_x > 2.0 - margin ||
                fabs(local_x - 1.0) < middle) {
                continue;
            }
            const int32_t r = (int32_t)(row - first_row);
            const int32_t c = (int32_t)(column - first_column);
            assert(r >= 0 && r < (int32_t)SLAB_ROWS && c >= 0 && c < (int32_t)SLAB_COLUMNS);
            const uint32_t half = local_x < 1.0 ? 0u : 1u;
            for (uint32_t which = 0u; which < 2u; ++which) {
                const uint8_t *at = &pictures[which][(pz * BIG_SIZE + px) * 4u];
                sums[which][half][r][c] += (double)at[0] + at[1] + at[2];
            }
            counts[half][r][c] += 1u;
        }
    }
    double largest[2] = {0.0, 0.0};
    double cut_largest = 0.0;
    uint32_t slabs = 0u;
    uint32_t cut = 0u;
    for (uint32_t r = 0u; r < SLAB_ROWS; ++r) {
        for (uint32_t c = 0u; c < SLAB_COLUMNS; ++c) {
            /* (Whole slabs in view alone: both halves near their full count.) */
            if (counts[0][r][c] < 80u || counts[1][r][c] < 80u) {
                continue;
            }
            slabs += 1u;
            const double row = first_row + (double)r;
            const bool odd = row - 2.0 * floor(row * 0.5) != 0.0;
            /* (An odd row's slab `column` spans cells 2 column - 1 to 2 column + 1: its middle at 2 column.) */
            const double column = first_column + (double)c;
            const bool straight_cut = odd && fmod(fabs(2.0 * column), 8.0) == 0.0;
            cut += straight_cut ? 1u : 0u;
            for (uint32_t which = 0u; which < 2u; ++which) {
                const double step = fabs(sums[which][0][r][c] / (double)counts[0][r][c] -
                    sums[which][1][r][c] / (double)counts[1][r][c]);
                largest[which] = step > largest[which] ? step : largest[which];
                if (which == 0u && straight_cut) {
                    cut_largest = step > cut_largest ? step : cut_largest;
                }
            }
        }
    }
    printf("the paving's slabs whole, x 0.2, %u pixels a cell: %u slabs in view, the largest step between a slab's "
        "halves (the three channels' levels summed) lean %.1f, the full shader %.1f; on the %u a straight border would "
        "cut, lean %.1f\n", SLAB_PIXELS, slabs, largest[0], largest[1], cut, cut_largest);
    (void)fflush(stdout);
    assert(slabs >= 300u && cut >= 30u);
    assert(largest[0] <= largest[1] + SLAB_STEP);
    dump_sized("slabs-lean", pictures[0], BIG_SIZE);
    dump_sized("slabs-full", pictures[1], BIG_SIZE);
    free(pictures[0]);
    free(pictures[1]);
}

/* The normalised autocorrelation of a big picture's luminance at a lag of (lx, lz) texels: 1 - E[(Y(p) - Y(p + l))^2] /
   (2 var Y). */
static double autocorrelation(const uint8_t *pixels, uint32_t lx, uint32_t lz) {
    double sum = 0.0;
    double squares = 0.0;
    const uint32_t count = BIG_SIZE * BIG_SIZE;
    for (uint32_t index = 0u; index < count; ++index) {
        const double y = (double)pixels[index * 4u] + pixels[index * 4u + 1u] + pixels[index * 4u + 2u];
        sum += y;
        squares += y * y;
    }
    const double mean = sum / (double)count;
    const double variance = squares / (double)count - mean * mean;
    double structure = 0.0;
    uint32_t pairs = 0u;
    for (uint32_t z = 0u; z + lz < BIG_SIZE; ++z) {
        for (uint32_t x = 0u; x + lx < BIG_SIZE; ++x) {
            const uint32_t a = (z * BIG_SIZE + x) * 4u;
            const uint32_t b = ((z + lz) * BIG_SIZE + x + lx) * 4u;
            const double d = ((double)pixels[a] + pixels[a + 1u] + pixels[a + 2u]) -
                ((double)pixels[b] + pixels[b + 1u] + pixels[b + 2u]);
            structure += d * d;
            pairs += 1u;
        }
    }
    return 1.0 - structure / (double)pairs / (2.0 * variance);
}

/* The autocorrelation at the tile's lag (8 cells) above the mean of the lattice's own lags (2, 4 and 6 cells): along
   the rows (`across` false) or across them. The joints repeat at every one of these lags; a tile repeating its slabs'
   shades adds at its own. */
static double tile_excess(const uint8_t *pixels, uint32_t pixels_per_cell, bool across) {
    double lattice = 0.0;
    for (uint32_t cells = 2u; cells <= 6u; cells += 2u) {
        const uint32_t lag = cells * pixels_per_cell;
        lattice += autocorrelation(pixels, across ? 0u : lag, across ? lag : 0u) / 3.0;
    }
    const uint32_t tile = 8u * pixels_per_cell;
    return autocorrelation(pixels, across ? 0u : tile, across ? tile : 0u) - lattice;
}

/* The normalised autocorrelation of the slabs' own part of a big picture (its luminance less that of the joints alone,
   the same scene at x 0) at a lag of (lx, lz) texels, as autocorrelation's. The joints, the same in every tile and
   every block, leave it: what is left is the slabs' shades and relief and the broad stains, which a tile repeating
   repeats at its lag whatever x is. */
static double slab_autocorrelation(const uint8_t *pixels, const uint8_t *joints, uint32_t lx, uint32_t lz) {
    static double residual[BIG_SIZE * BIG_SIZE];
    const uint32_t count = BIG_SIZE * BIG_SIZE;
    double sum = 0.0;
    double squares = 0.0;
    for (uint32_t index = 0u; index < count; ++index) {
        const double y = ((double)pixels[index * 4u] + pixels[index * 4u + 1u] + pixels[index * 4u + 2u]) -
            ((double)joints[index * 4u] + joints[index * 4u + 1u] + joints[index * 4u + 2u]);
        residual[index] = y;
        sum += y;
        squares += y * y;
    }
    const double mean = sum / (double)count;
    const double variance = squares / (double)count - mean * mean;
    double structure = 0.0;
    uint32_t pairs = 0u;
    for (uint32_t z = 0u; z + lz < BIG_SIZE; ++z) {
        for (uint32_t x = 0u; x + lx < BIG_SIZE; ++x) {
            const double d = residual[z * BIG_SIZE + x] - residual[(z + lz) * BIG_SIZE + x + lx];
            structure += d * d;
            pairs += 1u;
        }
    }
    return 1.0 - structure / (double)pairs / (2.0 * variance);
}

/* The tile's period (8 pixels a cell from cell 0: 64 x 64 cells, 8 x 8 blocks) at x 0.2 and at v2's 0.05: the
   autocorrelation at the tile's lag (8 cells) above the lattice's own lags (tile_excess), and the slabs' own part's
   autocorrelation at the tile's lag (slab_autocorrelation), along the rows and across them, each no more than the full
   shader's and its margin. The first is the joints' lattice's at x 0.05 (the slabs' shades are a sixteenth of x 0.2's
   there), so the second carries that x; one tile repeating puts it near 1. Every number is given before the asserts,
   so that a mutant shows both x. */
static void check_period(SmokeWindow *smoke) {
    static const float xs[2] = {0.2f, 0.05f};
    double values[2][8];
    for (uint32_t index = 0u; index < 2u; ++index) {
        LookScene scene;
        paving_scene(smoke, 0.0f, 8.0f, 32.0f, &scene);
        uint8_t *lean_joints = big_picture(smoke, &scene, true);
        uint8_t *full_joints = big_picture(smoke, &scene, false);
        paving_scene(smoke, xs[index], 8.0f, 32.0f, &scene);
        uint8_t *lean = big_picture(smoke, &scene, true);
        uint8_t *full = big_picture(smoke, &scene, false);
        double *v = values[index];
        v[0] = tile_excess(lean, 8u, false);
        v[1] = tile_excess(lean, 8u, true);
        v[2] = tile_excess(full, 8u, false);
        v[3] = tile_excess(full, 8u, true);
        v[4] = slab_autocorrelation(lean, lean_joints, 64u, 0u);
        v[5] = slab_autocorrelation(lean, lean_joints, 0u, 64u);
        v[6] = slab_autocorrelation(full, full_joints, 64u, 0u);
        v[7] = slab_autocorrelation(full, full_joints, 0u, 64u);
        printf("the paving's period, x %.2f, 8 pixels a cell, along the rows and across them: the autocorrelation at "
            "the tile's lag (8 cells, 4 of v2's units) above the lattice's lags (2, 4, 6 cells): lean %+.3f, %+.3f; "
            "the full shader %+.3f, %+.3f (lean at 8 cells %.3f along, %.3f across); the slabs' own part at 8 cells: "
            "lean %+.3f, %+.3f; the full shader %+.3f, %+.3f\n", (double)xs[index], v[0], v[1], v[2], v[3],
            autocorrelation(lean, 64u, 0u), autocorrelation(lean, 0u, 64u), v[4], v[5], v[6], v[7]);
        (void)fflush(stdout);
        char name[64];
        (void)snprintf(name, sizeof(name), "period-%u-lean", index);
        dump_sized(name, lean, BIG_SIZE);
        (void)snprintf(name, sizeof(name), "period-%u-full", index);
        dump_sized(name, full, BIG_SIZE);
        free(lean);
        free(full);
        free(lean_joints);
        free(full_joints);
    }
    for (uint32_t index = 0u; index < 2u; ++index) {
        const double *v = values[index];
        assert(v[0] <= v[2] + PERIOD_MARGIN && v[1] <= v[3] + PERIOD_MARGIN);
        assert(v[4] <= v[6] + PERIOD_SLAB_MARGIN && v[5] <= v[7] + PERIOD_SLAB_MARGIN);
    }
}

/* ------------------------------------------------------------------------------------ the ambient share */

/* The kaiju's shadow: a grey slab 8 x 8, a box standing on it drawn into the spot's own map alone (not seen), seen
   from above at an angle; the SH ambient (grey, from above), the sun (`sun_energy`) and the fill (`fill_energy`), the
   occluder's share 0.8 with `flags`, the ambient share `share`; PBR Neutral. `set` picks the lean file. */
static void share_scene(const SmokeWindow *smoke, uint32_t set, float sun_energy, float fill_energy, uint8_t flags,
    float share, LookScene *scene) {
    const float eye[3] = {0.0f, 9.0f, 6.0f};
    const float centre[3] = {0.0f, 0.0f, -0.5f};
    const SmokeCamera camera = look_at(eye, centre, 0.8f);
    BTBHGPUSceneLighting lighting = f_lighting(sun_energy, 1.1f);
    lighting.ibl_enabled = 1u;
    memset(lighting.irradiance_sh, 0, sizeof(lighting.irradiance_sh));
    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        lighting.irradiance_sh[channel] = 2.0f;
        lighting.irradiance_sh[3u + channel] = 0.5f;
    }
    lighting.secondary_directional_energy = fill_energy;
    lighting.secondary_directional_x = 0.4f;
    lighting.secondary_directional_y = -1.0f;
    lighting.secondary_directional_z = -0.3f;
    lighting.secondary_directional_red = 1.0f;
    lighting.secondary_directional_green = 1.0f;
    lighting.secondary_directional_blue = 1.0f;
    lighting.spot_occluder_flags = flags;
    lighting.spot_occluder_ambient_share = share;
    if (set == SET_SUN) {
        /* (_lean: the sun's shadow on too; the kaiju then casts into the sun's map, which this scene leaves out.) */
        const float sun[3] = {-lighting.directional_x * 10.0f, -lighting.directional_y * 10.0f,
            -lighting.directional_z * 10.0f};
        const float origin[3] = {0.0f, 0.0f, 0.0f};
        const float world_up[3] = {0.0f, 1.0f, 0.0f};
        float projection[16];
        orthographic(8.0f, projection);
        const SmokeCamera light = look_at_up(sun, origin, world_up, 1.0f, projection);
        memcpy(lighting.directional_shadow_view_projection, light.view_projection,
            sizeof(lighting.directional_shadow_view_projection));
        lighting.directional_shadow_enabled = 1u;
        lighting.directional_shadow_softness = 1.0f;
        lighting.directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF;
    }
    scene_begin(scene, &camera, &lighting);
    (void)scene_add(scene, smoke->cube, 0.0f, -0.05f, 0.0f, 8.0f, 0.1f, 8.0f, grey);
    const uint32_t kaiju = scene_add(scene, smoke->cube, 0.0f, 0.8f, 0.0f, 1.0f, 1.6f, 1.0f, white);
    scene->batches[kaiju].spot_shadow_visible = 1u;
    scene->scene_visibility[kaiju] = 0u;
    scene->shadow_visibility[kaiju] = 0u;
    scene->post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
    if (set == SET_NONE) {
        /* (_lean_unshadowed: the spot's shadow off. Until 0.36.0 this frame turned the horizon-based occlusion on
           instead, whose five targets degraded (f) to it, decision 19; RFC 0032's phase 1b keeps the spot's shadow
           there in _lean_spot_targets.) */
        scene->lighting.spot_shadow_enabled = 0u;
    }
}

/* The shadow's inside: texels where `dark` (share 1, the ambient alone) is darker than `light` (share 0) by more than
   30 levels summed, with every texel within 2 of them so too (the occluder fully over them). */
static uint32_t shadow_inside(const uint8_t *light, const uint8_t *dark, uint8_t *mask) {
    static uint8_t shadow[PICTURE_SIZE * PICTURE_SIZE];
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        int a = 0;
        int b = 0;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            a += light[index * 4u + channel];
            b += dark[index * 4u + channel];
        }
        shadow[index] = b < a - 30 ? 1u : 0u;
    }
    uint32_t count = 0u;
    for (uint32_t y = 0u; y < PICTURE_SIZE; ++y) {
        for (uint32_t x = 0u; x < PICTURE_SIZE; ++x) {
            bool inside = y >= 2u && x >= 2u && y + 2u < PICTURE_SIZE && x + 2u < PICTURE_SIZE;
            for (int dy = -2; inside && dy <= 2; ++dy) {
                for (int dx = -2; inside && dx <= 2; ++dx) {
                    inside = shadow[(uint32_t)((int)y + dy) * PICTURE_SIZE + (uint32_t)((int)x + dx)] != 0u;
                }
            }
            mask[y * PICTURE_SIZE + x] = inside ? 1u : 0u;
            count += inside ? 1u : 0u;
        }
    }
    return count;
}

/* The mean over `mask`'s texels and the channels of `a`'s light (PBR Neutral's affine range) less `b`'s, or of a's over
   b's when `ratio`. Asserts that every texel of both is in the affine range. */
static double mean_light(const uint8_t *a, const uint8_t *b, const uint8_t *mask, bool ratio) {
    double sum = 0.0;
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        if (mask[index] == 0u) {
            continue;
        }
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const double la = neutral_light(a[index * 4u + channel]);
            const double lb = neutral_light(b[index * 4u + channel]);
            assert(la >= 0.08 && la <= 0.76 && lb >= 0.08 && lb <= 0.76);
            sum += ratio ? la / lb : la - lb;
            count += 1u;
        }
    }
    assert(count > 0u);
    return sum / (double)count;
}

static void check_share(BTBHGPUDevice *device) {
    const uint8_t sun_only =
        (uint8_t)(BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY | BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC);
    const uint8_t whole = (uint8_t)BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC;
    static uint8_t inside[PICTURE_SIZE * PICTURE_SIZE];
    static uint8_t outside[PICTURE_SIZE * PICTURE_SIZE];
    /* The full shader (production_model_2d_shadows.frag) and _lean_spot. */
    SmokeWindow smoke = open_window(device, "BTBH lean look smoke: the ambient share");
    for (uint32_t lean_frame = 0u; lean_frame < 2u; ++lean_frame) {
        const bool lean = lean_frame != 0u;
        const char *who = lean ? "_lean_spot" : "the full shader";
        LookScene scene;
        uint8_t *ambient[3];
        static const float shares[3] = {0.0f, 0.5f, 1.0f};
        for (uint32_t index = 0u; index < 3u; ++index) {
            share_scene(&smoke, SET_SPOT, 0.0f, 0.0f, sun_only, shares[index], &scene);
            ambient[index] = picture(&smoke, &scene, lean);
        }
        const uint32_t count = shadow_inside(ambient[0], ambient[2], inside);
        uint32_t untouched = 0u;
        uint32_t equal = 0u;
        for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
            int apart = 0;
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                apart += abs((int)ambient[0][index * 4u + channel] - (int)ambient[2][index * 4u + channel]);
            }
            outside[index] = apart == 0 ? 1u : 0u;
            untouched += apart == 0 ? 1u : 0u;
            int half_apart = 0;
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                half_apart += abs((int)ambient[0][index * 4u + channel] - (int)ambient[1][index * 4u + channel]);
            }
            equal += apart == 0 && half_apart == 0 ? 1u : 0u;
        }
        const double half = mean_light(ambient[1], ambient[0], inside, true);
        const double full_share = mean_light(ambient[2], ambient[0], inside, true);
        printf("the ambient share, %s, the ambient alone (SUN_ONLY, the occluder's share 0.8): %u texels inside the "
            "shadow keep %.3f of the ambient at share 0.5 (1 - 0.8 x 0.5 = 0.6) and %.3f at 1 (0.2); %u texels the "
            "share doesn't reach, %u of them the share-0 frame's at 0.5 too\n", who, count, half, full_share,
            untouched, equal);
        (void)fflush(stdout);
        /* (The shadow's inside: 194 texels on Vulkan.) */
        assert(count >= 150u && untouched >= 4000u && equal == untouched);
        assert(fabs(half - 0.6) <= SHARE_RATIO && fabs(full_share - 0.2) <= SHARE_RATIO);
        /* With the sun: the share takes the ambient alone; the sun's darkening is the share-0 frame's. */
        uint8_t *sun[2];
        share_scene(&smoke, SET_SPOT, 0.6f, 0.0f, sun_only, 0.0f, &scene);
        sun[0] = picture(&smoke, &scene, lean);
        share_scene(&smoke, SET_SPOT, 0.6f, 0.0f, sun_only, 1.0f, &scene);
        sun[1] = picture(&smoke, &scene, lean);
        const double taken = mean_light(sun[0], sun[1], inside, false);
        /* (The ambient alone, share 0 less share 1: its 0.8.) */
        const double expected = mean_light(ambient[0], ambient[2], inside, false);
        printf("the ambient share, %s, with the sun: share 1 takes %.4f of the light inside the shadow, the ambient's "
            "0.8 (%.4f)\n", who, taken, expected);
        (void)fflush(stdout);
        assert(fabs(taken - expected) <= SHARE_LINEAR);
        /* Without SUN_ONLY the share changes nothing. */
        uint8_t *plain[2];
        share_scene(&smoke, SET_SPOT, 0.6f, 0.0f, whole, 0.0f, &scene);
        plain[0] = picture(&smoke, &scene, lean);
        share_scene(&smoke, SET_SPOT, 0.6f, 0.0f, whole, 1.0f, &scene);
        plain[1] = picture(&smoke, &scene, lean);
        char what[160];
        (void)snprintf(what, sizeof(what), "the ambient share, %s, without SUN_ONLY: share 1 against 0", who);
        expect_same(what, plain[1], plain[0]);
        /* Share 1 with SUN_ONLY against no SUN_ONLY: without the fill, within a level (the sun and the ambient alike
           take the occluder's share); with the fill, apart by its 0.8 inside the shadow (SUN_ONLY leaves it out). */
        (void)snprintf(what, sizeof(what), "the ambient share, %s, share 1 with SUN_ONLY against no SUN_ONLY, no fill",
            who);
        (void)expect_close(what, sun[1], plain[0], KEPT_LEVELS);
        uint8_t *filled[4];
        share_scene(&smoke, SET_SPOT, 0.6f, 0.3f, sun_only, 1.0f, &scene);
        filled[0] = picture(&smoke, &scene, lean);
        share_scene(&smoke, SET_SPOT, 0.6f, 0.3f, whole, 1.0f, &scene);
        filled[1] = picture(&smoke, &scene, lean);
        if (lean) {
            (void)expect_lean_file(smoke.window, "the ambient share's window", set_files[SET_SPOT]);
        }
        /* (The fill's light without the shadow: the spot's shadow off, so a lean frame draws _lean_unshadowed.) */
        share_scene(&smoke, SET_SPOT, 0.0f, 0.3f, whole, 0.0f, &scene);
        scene.lighting.spot_shadow_enabled = 0u;
        filled[2] = picture(&smoke, &scene, lean);
        share_scene(&smoke, SET_SPOT, 0.0f, 0.0f, whole, 0.0f, &scene);
        scene.lighting.spot_shadow_enabled = 0u;
        filled[3] = picture(&smoke, &scene, lean);
        if (lean) {
            (void)expect_lean_file(smoke.window, "the ambient share's fill alone (the spot's shadow off)",
                set_files[SET_NONE]);
        }
        const double apart = mean_light(filled[0], filled[1], inside, false);
        const double fill = mean_light(filled[2], filled[3], inside, false);
        printf("the ambient share, %s, with the fill: share 1 with SUN_ONLY brighter than without it by %.4f inside "
            "the shadow, the fill's 0.8 (%.4f); outside the same within %d\n", who, apart, 0.8 * fill,
            difference_masked(filled[0], filled[1], outside).largest);
        (void)fflush(stdout);
        assert(fill > 0.02 && fabs(apart - 0.8 * fill) <= SHARE_LINEAR);
        assert(difference_masked(filled[0], filled[1], outside).largest <= KEPT_LEVELS);
        char name[64];
        for (uint32_t index = 0u; index < 3u; ++index) {
            (void)snprintf(name, sizeof(name), "share-%s-%u", lean ? "lean" : "full", index);
            dump(name, ambient[index]);
            free(ambient[index]);
        }
        for (uint32_t index = 0u; index < 4u; ++index) {
            free(filled[index]);
        }
        free(sun[0]);
        free(sun[1]);
        free(plain[0]);
        free(plain[1]);
    }
    /* The full shader with HBAO on, whose resolve takes the ambient from targets of its own (which must hold the
       dimmed ambient): the kaiju's box drawn this time, so that HBAO darkens the slab round its foot, in its shadow.
       Over the texels fully in the shadow (share 0.5 keeps 0.6 of the light there without HBAO) that HBAO darkens by
       HBAO_BITE or more (share 0), share 0.5 with HBAO keeps 0.6 of the share-0 light with HBAO too, and HBAO takes the
       same part of the light at share 0.5 as at share 0. A resolve fed the ambient from before the share takes the
       whole ambient's occlusion off the dimmed light, so it keeps less. Outside the shadow (where share 0.5 changes
       nothing without HBAO) the share-0 frame's bytes. Only texels in PBR Neutral's affine range in all four frames
       count. (A lean frame with HBAO draws _lean_spot_targets since RFC 0032's phase 1b; the lean smoke and the mid
       tier smoke hold it to the full shader.) */
    {
        static uint8_t hbao_outside[PICTURE_SIZE * PICTURE_SIZE];
        LookScene scene;
        /* [0] HBAO off, share 0; [1] off, share 0.5; [2] HBAO on, share 0; [3] on, share 0.5. */
        uint8_t *frames[4];
        for (uint32_t index = 0u; index < 4u; ++index) {
            share_scene(&smoke, SET_SPOT, 0.0f, 0.0f, sun_only, index % 2u == 0u ? 0.0f : 0.5f, &scene);
            /* (The kaiju's box, index 1, drawn: HBAO's occluder.) */
            scene.scene_visibility[1] = 1u;
            if (index >= 2u) {
                scene.post.ssao_enabled = 2u;
                scene.post.ssao_radius = 2.0f;
                scene.post.ssao_intensity = 6.0f;
                scene.post.ssao_power = 2.0f;
                scene.post.ssao_bias = 0.02f;
            }
            frames[index] = picture(&smoke, &scene, false);
        }
        uint32_t shadowed = 0u;
        uint32_t bitten = 0u;
        uint32_t untouched = 0u;
        double kept = 0.0;
        double taken_plain = 0.0;
        double taken_share = 0.0;
        for (uint32_t texel = 0u; texel < PICTURE_SIZE * PICTURE_SIZE; ++texel) {
            double light[4] = {0.0, 0.0, 0.0, 0.0};
            bool affine = true;
            bool same = true;
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                for (uint32_t frame = 0u; frame < 4u; ++frame) {
                    const double value = neutral_light(frames[frame][texel * 4u + channel]);
                    affine = affine && value >= 0.08 && value <= 0.76;
                    light[frame] += value;
                }
                same = same && frames[0][texel * 4u + channel] == frames[1][texel * 4u + channel];
            }
            hbao_outside[texel] = same ? 1u : 0u;
            untouched += same ? 1u : 0u;
            /* (Fully in the shadow: share 0.5 keeps 0.6 of the light without HBAO, to the levels' precision.) */
            const bool full_shadow = affine && light[1] >= 0.58 * light[0] && light[1] <= 0.62 * light[0];
            shadowed += full_shadow ? 1u : 0u;
            if (full_shadow && light[2] <= (1.0 - HBAO_BITE) * light[0]) {
                bitten += 1u;
                kept += light[3] / light[2];
                taken_plain += light[2] / light[0];
                taken_share += light[3] / light[1];
            }
        }
        if (bitten > 0u) {
            kept /= (double)bitten;
            taken_plain /= (double)bitten;
            taken_share /= (double)bitten;
        }
        const Difference outside_apart = difference_masked(frames[3], frames[2], hbao_outside);
        printf("the ambient share, the full shader with HBAO (the kaiju's box drawn): %u texels fully in the shadow, "
            "%u of them where HBAO takes %.1f %% of the share-0 light (at least %.0f %%); there share 0.5 keeps %.3f "
            "of it with HBAO (0.6), and HBAO takes %.1f %% of the share-0.5 light; outside the shadow (%u texels) "
            "largest %d against share 0\n", shadowed, bitten, 100.0 * (1.0 - taken_plain), 100.0 * HBAO_BITE, kept,
            100.0 * (1.0 - taken_share), untouched, outside_apart.largest);
        (void)fflush(stdout);
        for (uint32_t index = 0u; index < 4u; ++index) {
            char name[64];
            (void)snprintf(name, sizeof(name), "share-hbao-%u", index);
            dump(name, frames[index]);
            free(frames[index]);
        }
        assert(bitten >= 20u && untouched >= 4000u);
        assert(fabs(kept - 0.6) <= SHARE_RATIO && fabs(taken_share - taken_plain) <= SHARE_LINEAR);
        assert(outside_apart.largest == 0);
    }
    close_window(&smoke);
    /* _lean and _lean_unshadowed draw no occluder share: the share changes nothing there (_lean's kaiju casts into the
       sun's map, RFC 0022; _lean_unshadowed has no shadow at all), to the byte. */
    for (uint32_t set = SET_SUN; set <= SET_NONE; ++set) {
        SmokeWindow other = open_window(device, "BTBH lean look smoke: the ambient share elsewhere");
        LookScene scene;
        share_scene(&other, set, 0.6f, 0.0f, sun_only, 0.0f, &scene);
        uint8_t *none = picture(&other, &scene, true);
        share_scene(&other, set, 0.6f, 0.0f, sun_only, 1.0f, &scene);
        uint8_t *all = picture(&other, &scene, true);
        char what[128];
        (void)snprintf(what, sizeof(what), "the ambient share, %s: share 1 against 0", set_files[set]);
        expect_same(what, all, none);
        (void)expect_lean_file(other.window, what, set_files[set]);
        free(none);
        free(all);
        close_window(&other);
    }
}

int main(void) {
    set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    for (int index = 0; index < 11; ++index) {
        if (!SDL_GetPathInfo(shader_paths[index], NULL)) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return SMOKE_SKIP;
        }
    }
    /* (Unbuffered: a failed assert keeps the lines before it.) */
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_LEAN");
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_SHADOW_PCF");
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

    /* (BTBH_LEAN_LOOK_SMOKE_ONLY=bake, look, paving or share runs that part alone.) */
    const char *only = SDL_getenv("BTBH_LEAN_LOOK_SMOKE_ONLY");
    const bool all = only == NULL || only[0] == '\0';
    /* (First: the bake's line is once a process.) */
    if (all || strcmp(only, "bake") == 0) {
        check_bake(device);
        check_runtimes(device);
    }
    for (uint32_t set = 0u; set < SETS; ++set) {
        const bool look = all || strcmp(only, "look") == 0;
        const bool paving = set == SET_SPOT && (all || strcmp(only, "paving") == 0);
        if (!look && !paving) {
            continue;
        }
        SmokeWindow smoke = open_window(device, "BTBH lean look smoke: a lean file");
        if (look) {
            check_l2(&smoke, set);
            check_reflection(&smoke, set);
            check_wetness(&smoke, set);
            check_close(&smoke, set);
            if (set == SET_SPOT) {
                check_means(&smoke);
                check_shimmer(&smoke);
            }
        }
        if (paving) {
            check_seams(&smoke);
            check_slabs(&smoke);
            check_period(&smoke);
        }
        char what[96];
        (void)snprintf(what, sizeof(what), "the look's window for %s", set_files[set]);
        (void)expect_lean_file(smoke.window, what, set_files[set]);
        close_window(&smoke);
    }
    if (all || strcmp(only, "share") == 0) {
        check_share(device);
    }

    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("lean look smoke passed\n");
    return 0;
}
