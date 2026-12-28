/* The fog's asks, phase 1 (RFC 0030, since 0.33.0): the device fallback's slabs
 * (BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS), the lamps' share per field (btbh_gpu_window_scene_set_volume_lights) and
 * a clearing's share (BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE). Hidden windows of 640 x 360, NO_TEMPORAL; the grid read
 * back through btbh_gpu_window_scene_volume_textures, the HDR picture through btbh_gpu_window_scene_color_texture, the
 * frames through a render target.
 *
 * - Slabs at ANALYTIC, asked and on the DEVICE fallback (BTBH_DEBUG_VOLUMES_NO_STORAGE=1):
 *   - an unlit textureless slab with the bit: every pixel against the smoke's own closed form of the level slab, and
 *     reported drawn; without the bit the frame is the frame without volumes to the byte, reported EMPTY (DEVICE on
 *     the fallback), and the closed form misses it (the control);
 *   - a lit, noisy, top-heavy slab and a BY_HEIGHT rect slab beside a haze: every pixel against btbh_volume_analytic
 *     on the frame's block; the block is the twin's (ALONG_VIEW, anchor_height the middle) and the frame is the twin's
 *     to the byte (the output and the HDR picture); without the bit, the haze's frame to the byte;
 *   - a setting of ALONG_VIEW fields only (the twin) with the bit: the frame and the analytic block without it, to the
 *     byte;
 *   - the slab churning without an anchor (the churn naming it): with the bit the churn variant, every pixel against
 *     btbh_volume_analytic_churned with the churn (the unchurned reference misses); without it the haze's frame;
 *   - an IN_VOLUMES quad inside the slab is fogged by it with the bit (it differs from the quad without IN_VOLUMES),
 *     and without the bit it isn't;
 *   - the DEVICE fallback draws the asked ANALYTIC frame to the byte.
 * - An anchored slab at ANALYTIC (ANCHOR_SLAB, the ridge's heightfield as the anchor): the churn variant runs, the
 *   frame is the twin's (ALONG_VIEW and ANCHOR_LIFT at the middle) to the byte; every pixel against
 *   btbh_volume_analytic_churned, and against the smoke's own search of the ground (a march along the ray to where it
 *   meets the lift plus the middle) and the plane tilted there; the controls, read where the ray meets the level
 *   middle (the reference without the internal ANCHOR_LIFT, and the smoke's own), miss it.
 * - The lamps' share (LOW, MEDIUM): with lamps and point lights, field 0 at share 3 beside field 1, a lit haze and a
 *   lit local volume:
 *   - the slabs' bit changes nothing from QUALITY_LOW up: with it the frame, the grid and the fields' blocks without
 *     it, to the byte, with the shares and without them; a frame without the shares packs 0 in misc[3];
 *   - every froxel against btbh_volume_froxel_churned with the shares read (the control without them misses);
 *   - only field 0's lamp light changes: every froxel outside field 0, and every one in it out of every light's reach,
 *     is the frame without the call's to the byte; many in it and in reach differ;
 *   - share 3 under local_light_scale 1 is share 1 under 3, within a half float's step;
 *   - no call, the call cleared, shares of 0 and of 1, a share on a NO_LOCAL_LIGHTS field: the passes without the
 *     variants, 0 px; the variant running with shares of 1 (a half clearing outside every grid) draws the frame
 *     without it to the byte (the output, the HDR picture and the grid);
 *   - at MEDIUM with a churn (the churn variant's shares variant) and with the global medium's own cap, every froxel
 *     against the reference, and the same identity.
 * - An anchored field's share (MEDIUM, no churn): the anchor and an ALONG_VIEW, ANCHOR_LIFT rect field at share 3 run
 *   the churn variant's shares variant; every froxel against btbh_volume_froxel_churned with the anchor read (the
 *   controls, without the anchor or without the shares, miss); shares of 1 there draw the anchor variant's frame.
 * - A clearing's share (LOW; MEDIUM churned): at 0 the frame without the clearing, at 1 the frame of CLEARS alone,
 *   to the byte; without the bit a clearing's density changes nothing (0 px); at 0.25, 0.5 and 0.75 every froxel
 *   against the reference (the control, the whole clearing, misses), its core's extinction (1 - s) of the field's, and
 *   the core's extinction falling as the share rises; a CLEARS clearing beside it in the variant thins whole; CLEARS
 *   clearings alone inside the grid, the variant running (a half clearing outside every grid), the base pass's frame.
 * - The refusals (the setter's, the new bits'), the shares and the setting kept.
 * - Prewarm: with the shares and a half clearing set nothing is made after it (LOW, MEDIUM one view and two, MEDIUM
 *   with the global cap, MEDIUM churned, MEDIUM with an anchored field at share 3, ANALYTIC with an anchored slab);
 *   without it the lazy creation log names the variant. A shader directory without a shares variant fails the frame
 *   that needs it, naming it; the frame without the shares draws.
 * - Prewarming the shares twin (0.34.0, RFC 0030 phase 1b: BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES), on seven settings
 *   (plain at LOW with a clearing's share; at MEDIUM the global cap with a field's share, churned, anchored with a
 *   clearing's share, an anchored field's share, the global cap churned and anchored with a clearing's share), each
 *   way round (the ordinary setting prewarmed, then frames with the shares; the shares' setting prewarmed, then frames
 *   without), a window with the bit against one without:
 *   - with the bit the other state's frames (one view, two) make nothing; without it they make its variant, named;
 *   - the bit's prewarms make exactly one GPU object more;
 *   - every frame is the frame without the bit to the byte (the output, the HDR picture, the grid, the froxel block);
 *     the two states' frames differ.
 *   _prewarm_views alone (no prewarm of one view): the frames of two views make no pipeline with the bit, the twin
 *   without it. The bit set after a prewarm without it: the prewarms make exactly one object, then none. Presents
 *   never make the twin: with the bit and no prewarm, every setting's first frames in its own state make what they
 *   make without it, entry for entry, and draw the same. At ANALYTIC asked and on the DEVICE fallback the bit makes
 *   nothing (as many objects, nothing made by the frames with the shares, 0 px), where the same setting at LOW makes
 *   one more (the control). Without a shares variant's file, the ordinary setting's prewarm with the bit fails naming
 *   it, having made all a prewarm without the bit makes (the first frames without a share make nothing after it);
 *   without the bit, or at ANALYTIC (asked, the fallback), it succeeds.
 *
 * It needs a GPU and the production shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_message.h"
#include "btbh_gpu_internal.h"
#include "btbh_gpu_volumes.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>

#include <assert.h>
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(BTBH_GPU_SCENE_HAS_VOLUME_LIGHTS) || !defined(BTBH_GPU_SCENE_HAS_VOLUME_ANALYTIC_SLABS) || \
    !defined(BTBH_GPU_SCENE_HAS_VOLUME_CLEARS_SHARE)
#error "BTBH_GPU_SCENE_HAS_VOLUME_LIGHTS, _ANALYTIC_SLABS and _CLEARS_SHARE"
#endif
_Static_assert(sizeof(BTBHGPUSceneVolumeLights) == 32u, "BTBHGPUSceneVolumeLights is 32 bytes");
_Static_assert(offsetof(BTBHGPUSceneVolumeLights, field_local_light_scale) == 0u &&
    offsetof(BTBHGPUSceneVolumeLights, reserved) == 8u, "BTBHGPUSceneVolumeLights's layout");
_Static_assert(BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS == 32 && BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE == 64, "the new bits");
#if !defined(BTBH_GPU_SCENE_HAS_VOLUME_PREWARM_SHARES)
#error "BTBH_GPU_SCENE_HAS_VOLUME_PREWARM_SHARES"
#endif
_Static_assert(BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES == 64, "the shares twin's prewarm, volumes flags bit 6 (0.34.0)");
_Static_assert(sizeof(BTBHVolumeFieldUniforms) == 112u, "the field block keeps its size (the share rides in misc[3])");

#define SMOKE_SKIP 77
#define WIDTH 640u
#define HEIGHT 360u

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

typedef struct ShaderSet {
    char paths[11][1200];
} ShaderSet;

static ShaderSet shaders;

static void shader_set_in(ShaderSet *set, const char *directory) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(set->paths[index], sizeof(set->paths[index]), "%s/%s%s", directory, shader_names[index],
            SMOKE_SHADER_EXTENSION);
    }
}

/* ---- The ridge (the churn smoke's): a heightfield over x -12..12, z -24..8, a sample every STEP ---- */

#define STEP 0.125f
#define X0 -12.0f
#define Z0 -24.0f
#define X1 12.0f
#define Z1 8.0f
#define COLUMNS 193u
#define ROWS 257u
#define SAMPLES (COLUMNS * ROWS)
/* The flat ground of most cases, and the one under the ridge at ANALYTIC (below every height of it). */
#define FLOOR_Y -3.0f
#define RIDGE_GROUND -2.0f

typedef struct Terrain {
    uint32_t columns;
    uint32_t rows;
    float step_x;
    float step_z;
    float given[SAMPLES];     /* as btbh_gpu_window_heightfield_create takes them */
    float held[SAMPLES];      /* as the GPU holds them (halves) */
    float slope_u[SAMPLES];   /* the slopes along u and v as the texels hold them (heights a sample, halves) */
    float slope_v[SAMPLES];
    float low;                /* the lowest and highest held height */
    float high;
} Terrain;

static Terrain ridge;

static float ridge_height(float x, float z) {
    const float floor_height = 0.4f * sinf(0.7f * x) * cosf(0.5f * z);
    const float near = 3.0f * (1.0f + 0.25f * sinf(0.6f * x)) * expf(-(z + 1.0f) * (z + 1.0f) / (2.0f * 0.7f * 0.7f));
    const float far = 2.4f * (1.0f + 0.3f * cosf(0.45f * x)) * expf(-(z + 9.0f) * (z + 9.0f) / (2.0f * 0.6f * 0.6f));
    return floor_height + near + far;
}

static void terrain_fill(Terrain *terrain, float (*height)(float, float)) {
    terrain->columns = COLUMNS;
    terrain->rows = ROWS;
    terrain->step_x = (X1 - X0) / (float)(COLUMNS - 1u);
    terrain->step_z = (Z1 - Z0) / (float)(ROWS - 1u);
    terrain->low = INFINITY;
    terrain->high = -INFINITY;
    for (uint32_t j = 0u; j < ROWS; ++j) {
        for (uint32_t i = 0u; i < COLUMNS; ++i) {
            const float h = height(X0 + terrain->step_x * (float)i, Z0 + terrain->step_z * (float)j);
            terrain->given[j * COLUMNS + i] = h;
            terrain->held[j * COLUMNS + i] = btbh_volume_round_half(h);
            terrain->low = fminf(terrain->low, terrain->held[j * COLUMNS + i]);
            terrain->high = fmaxf(terrain->high, terrain->held[j * COLUMNS + i]);
        }
    }
    for (uint32_t j = 0u; j < ROWS; ++j) {
        for (uint32_t i = 0u; i < COLUMNS; ++i) {
            const uint32_t i0 = i > 0u ? i - 1u : 0u;
            const uint32_t i1 = i + 1u < COLUMNS ? i + 1u : COLUMNS - 1u;
            const uint32_t j0 = j > 0u ? j - 1u : 0u;
            const uint32_t j1 = j + 1u < ROWS ? j + 1u : ROWS - 1u;
            const float du = terrain->given[j * COLUMNS + i1] - terrain->given[j * COLUMNS + i0];
            const float dv = terrain->given[j1 * COLUMNS + i] - terrain->given[j0 * COLUMNS + i];
            terrain->slope_u[j * COLUMNS + i] = btbh_volume_round_half(i1 - i0 == 2u ? 0.5f * du : du);
            terrain->slope_v[j * COLUMNS + i] = btbh_volume_round_half(j1 - j0 == 2u ? 0.5f * dv : dv);
        }
    }
}

/* The terrain's texel at lattice coordinates (fx, fy), bilinear, clamped: height, slope u, slope v. */
static void terrain_sample(const Terrain *terrain, float fx, float fy, float texel[3]) {
    const float ix = floorf(fx);
    const float iy = floorf(fy);
    const float tx = fx - ix;
    const float ty = fy - iy;
    uint32_t corner_index[4];
    for (int corner = 0; corner < 4; ++corner) {
        int cx = (int)ix + (corner & 1);
        int cy = (int)iy + ((corner >> 1) & 1);
        cx = cx < 0 ? 0 : (cx >= (int)terrain->columns ? (int)terrain->columns - 1 : cx);
        cy = cy < 0 ? 0 : (cy >= (int)terrain->rows ? (int)terrain->rows - 1 : cy);
        corner_index[corner] = (uint32_t)cy * terrain->columns + (uint32_t)cx;
    }
    const float *channels[3] = {terrain->held, terrain->slope_u, terrain->slope_v};
    for (int channel = 0; channel < 3; ++channel) {
        const float *values = channels[channel];
        const float top = values[corner_index[0]] + (values[corner_index[1]] - values[corner_index[0]]) * tx;
        const float bottom = values[corner_index[2]] + (values[corner_index[3]] - values[corner_index[2]]) * tx;
        texel[channel] = top + (bottom - top) * ty;
    }
}

/* The reference's BTBHVolumeAnchorTexelReader over a terrain (uv as the lift maps it). */
static void terrain_texel(void *context, float u, float v, float texel[3]) {
    const Terrain *terrain = (const Terrain *)context;
    terrain_sample(terrain, u * (float)terrain->columns - 0.5f, v * (float)terrain->rows - 0.5f, texel);
}

/* The smoke's own lift at a world (x, z): the height, dL/dx and dL/dz (0 along an axis off the lattice). */
static void terrain_lift(const Terrain *terrain, float x, float z, float out[3]) {
    float texel[3];
    terrain_sample(terrain, (x - X0) / terrain->step_x, (z - Z0) / terrain->step_z, texel);
    out[0] = texel[0];
    out[1] = x >= X0 && x <= X1 ? texel[1] / terrain->step_x : 0.0f;
    out[2] = z >= Z0 && z <= Z1 ? texel[2] / terrain->step_z : 0.0f;
}

/* ---- Meshes and windows ---- */

/* A white unlit quad grid of `cells` x `cells` at height y over the rectangle. */
static BTBHGPUCustomMesh *quad_create(BTBHGPUWindow *window, float x0, float z0, float x1, float z1, float y,
    uint32_t cells) {
    const uint32_t side = cells + 1u;
    float *vertices = calloc((size_t)side * side * 24u, sizeof(float));
    uint32_t *indices = calloc((size_t)cells * cells * 6u, sizeof(uint32_t));
    assert(vertices != NULL && indices != NULL);
    for (uint32_t j = 0u; j < side; ++j) {
        for (uint32_t i = 0u; i < side; ++i) {
            float *vertex = &vertices[((size_t)j * side + i) * 24u];
            vertex[0] = x0 + (x1 - x0) * (float)i / (float)cells;
            vertex[1] = y;
            vertex[2] = z0 + (z1 - z0) * (float)j / (float)cells;
            vertex[4] = 1.0f;
            vertex[6] = (float)i / (float)cells;
            vertex[7] = (float)j / (float)cells;
            vertex[8] = 1.0f;
            vertex[11] = 1.0f;
            vertex[12] = 1.0f;
            vertex[13] = 1.0f;
            vertex[14] = 1.0f;
            vertex[15] = 1.0f;
            vertex[20] = 1.0f;
        }
    }
    uint32_t *index = indices;
    for (uint32_t j = 0u; j < cells; ++j) {
        for (uint32_t i = 0u; i < cells; ++i) {
            const uint32_t a = j * side + i;
            const uint32_t b = a + 1u;
            const uint32_t c = a + side;
            const uint32_t d = c + 1u;
            const uint32_t quad[6] = {a, c, b, b, c, d};
            memcpy(index, quad, sizeof(quad));
            index += 6;
        }
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create(window, vertices,
        (uint32_t)((size_t)side * side * 24u * sizeof(float)), side * side, indices, cells * cells * 6u, &report);
    if (mesh == NULL) {
        fprintf(stderr, "mesh: %s\n", report.message);
    }
    assert(mesh != NULL);
    free(vertices);
    free(indices);
    return mesh;
}

static BTBHGPUCustomMesh *ground_create(BTBHGPUWindow *window, float y) {
    return quad_create(window, X0, Z0, X1, Z1, y, 32u);
}

static BTBHGPUTexture *heightfield_create(BTBHGPUWindow *window, const Terrain *terrain) {
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture =
        btbh_gpu_window_heightfield_create(window, terrain->given, terrain->columns, terrain->rows, &report);
    if (texture == NULL) {
        fprintf(stderr, "heightfield: %s\n", report.message);
    }
    assert(texture != NULL);
    return texture;
}

static BTBHGPUSceneHeightLift anchor_of(BTBHGPUTexture *heightfield) {
    BTBHGPUSceneHeightLift lift;
    memset(&lift, 0, sizeof(lift));
    lift.heightfield = heightfield;
    const float columns = (float)heightfield->width;
    const float rows = (float)heightfield->height;
    const float step_x = (X1 - X0) / (columns - 1.0f);
    const float step_z = (Z1 - Z0) / (rows - 1.0f);
    lift.world_to_uv[0] = 1.0f / (columns * step_x);
    lift.world_to_uv[1] = 1.0f / (rows * step_z);
    lift.world_to_uv[2] = 0.5f / columns - X0 / (columns * step_x);
    lift.world_to_uv[3] = 0.5f / rows - Z0 / (rows * step_z);
    lift.height_scale = 1.0f;
    return lift;
}

/* The IN_VOLUMES quad: inside the slab, at its middle. */
#define QUAD_Y -0.5f

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *ground;
    BTBHGPUCustomMesh *quad;
    BTBHGPUTexture *frame;
} SmokeWindow;

static SmokeWindow open_window(BTBHGPUDevice *device, const char *title) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    const BTBHGPUWindowDescriptor descriptor = {
        .title = title,
        .width = WIDTH,
        .height = HEIGHT,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    smoke.window = btbh_gpu_window_create(&descriptor, &report);
    assert(smoke.window != NULL);
    assert(btbh_gpu_window_claim(device, smoke.window, &report) == BTBH_GPU_OK);
    smoke.ground = ground_create(smoke.window, FLOOR_Y);
    smoke.quad = quad_create(smoke.window, -2.5f, -9.0f, 2.5f, -5.0f, QUAD_Y, 1u);
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    smoke.frame = btbh_gpu_window_render_target_create(smoke.window, WIDTH, HEIGHT, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    assert(smoke.frame != NULL);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->frame);
    btbh_gpu_custom_mesh_destroy(smoke->quad);
    btbh_gpu_custom_mesh_destroy(smoke->ground);
    btbh_gpu_window_destroy(smoke->window);
}

static void ground_swap(SmokeWindow *smoke, float y) {
    btbh_gpu_custom_mesh_destroy(smoke->ground);
    smoke->ground = ground_create(smoke->window, y);
}

/* ---- Settings ---- */

static void set_volumes(SmokeWindow *smoke, const BTBHGPUSceneVolumes *volumes) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_volumes(smoke->window, volumes, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "set_volumes: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
}

static void set_anchor(SmokeWindow *smoke, const BTBHGPUSceneHeightLift *anchor) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volume_anchor(smoke->window, anchor, &report) == BTBH_GPU_OK);
}

static void set_churn(SmokeWindow *smoke, const BTBHGPUSceneVolumeChurn *churn) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volume_churn(smoke->window, churn, &report) == BTBH_GPU_OK);
}

static void set_lights(SmokeWindow *smoke, const BTBHGPUSceneVolumeLights *lights) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_volume_lights(smoke->window, lights, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "set_volume_lights: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK && report.result == BTBH_GPU_OK);
}

static BTBHGPUSceneVolumeLights lights_of(float share0, float share1) {
    BTBHGPUSceneVolumeLights lights;
    memset(&lights, 0, sizeof(lights));
    lights.field_local_light_scale[0] = share0;
    lights.field_local_light_scale[1] = share1;
    return lights;
}

static BTBHGPUSceneVolumeChurn churn_at(float phase, uint8_t fields) {
    BTBHGPUSceneVolumeChurn churn;
    memset(&churn, 0, sizeof(churn));
    churn.phase = phase;
    churn.fields = fields;
    return churn;
}

static BTBHGPUSceneVolumes volumes_base(uint8_t quality) {
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    volumes.quality = quality;
    volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL;
    volumes.near_distance = 0.5f;
    volumes.far_distance = 40.0f;
    volumes.slice_curve = 0.5f;
    return volumes;
}

/* ---- Cameras ---- */

#define CAMERA_NEAR 0.1f
#define CAMERA_FAR 80.0f
#define CAMERA_FOV 0.85f

typedef struct SmokeCamera {
    float view_projection[16];
    float inverse[16];
    float right[3];
    float up[3];
    float position[3];
} SmokeCamera;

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

static void invert(const float m[16], float out[16]) {
    double inv[16];
    const double a[16] = {
        m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15],
    };
    inv[0] = a[5] * a[10] * a[15] - a[5] * a[11] * a[14] - a[9] * a[6] * a[15] + a[9] * a[7] * a[14] +
        a[13] * a[6] * a[11] - a[13] * a[7] * a[10];
    inv[4] = -a[4] * a[10] * a[15] + a[4] * a[11] * a[14] + a[8] * a[6] * a[15] - a[8] * a[7] * a[14] -
        a[12] * a[6] * a[11] + a[12] * a[7] * a[10];
    inv[8] = a[4] * a[9] * a[15] - a[4] * a[11] * a[13] - a[8] * a[5] * a[15] + a[8] * a[7] * a[13] +
        a[12] * a[5] * a[11] - a[12] * a[7] * a[9];
    inv[12] = -a[4] * a[9] * a[14] + a[4] * a[10] * a[13] + a[8] * a[5] * a[14] - a[8] * a[6] * a[13] -
        a[12] * a[5] * a[10] + a[12] * a[6] * a[9];
    inv[1] = -a[1] * a[10] * a[15] + a[1] * a[11] * a[14] + a[9] * a[2] * a[15] - a[9] * a[3] * a[14] -
        a[13] * a[2] * a[11] + a[13] * a[3] * a[10];
    inv[5] = a[0] * a[10] * a[15] - a[0] * a[11] * a[14] - a[8] * a[2] * a[15] + a[8] * a[3] * a[14] +
        a[12] * a[2] * a[11] - a[12] * a[3] * a[10];
    inv[9] = -a[0] * a[9] * a[15] + a[0] * a[11] * a[13] + a[8] * a[1] * a[15] - a[8] * a[3] * a[13] -
        a[12] * a[1] * a[11] + a[12] * a[3] * a[9];
    inv[13] = a[0] * a[9] * a[14] - a[0] * a[10] * a[13] - a[8] * a[1] * a[14] + a[8] * a[2] * a[13] +
        a[12] * a[1] * a[10] - a[12] * a[2] * a[9];
    inv[2] = a[1] * a[6] * a[15] - a[1] * a[7] * a[14] - a[5] * a[2] * a[15] + a[5] * a[3] * a[14] +
        a[13] * a[2] * a[7] - a[13] * a[3] * a[6];
    inv[6] = -a[0] * a[6] * a[15] + a[0] * a[7] * a[14] + a[4] * a[2] * a[15] - a[4] * a[3] * a[14] -
        a[12] * a[2] * a[7] + a[12] * a[3] * a[6];
    inv[10] = a[0] * a[5] * a[15] - a[0] * a[7] * a[13] - a[4] * a[1] * a[15] + a[4] * a[3] * a[13] +
        a[12] * a[1] * a[7] - a[12] * a[3] * a[5];
    inv[14] = -a[0] * a[5] * a[14] + a[0] * a[6] * a[13] + a[4] * a[1] * a[14] - a[4] * a[2] * a[13] -
        a[12] * a[1] * a[6] + a[12] * a[2] * a[5];
    inv[3] = -a[1] * a[6] * a[11] + a[1] * a[7] * a[10] + a[5] * a[2] * a[11] - a[5] * a[3] * a[10] -
        a[9] * a[2] * a[7] + a[9] * a[3] * a[6];
    inv[7] = a[0] * a[6] * a[11] - a[0] * a[7] * a[10] - a[4] * a[2] * a[11] + a[4] * a[3] * a[10] +
        a[8] * a[2] * a[7] - a[8] * a[3] * a[6];
    inv[11] = -a[0] * a[5] * a[11] + a[0] * a[7] * a[9] + a[4] * a[1] * a[11] - a[4] * a[3] * a[9] -
        a[8] * a[1] * a[7] + a[8] * a[3] * a[5];
    inv[15] = a[0] * a[5] * a[10] - a[0] * a[6] * a[9] - a[4] * a[1] * a[10] + a[4] * a[2] * a[9] +
        a[8] * a[1] * a[6] - a[8] * a[2] * a[5];
    const double det = a[0] * inv[0] + a[1] * inv[4] + a[2] * inv[8] + a[3] * inv[12];
    assert(fabs(det) > 1.0e-12);
    for (int index = 0; index < 16; ++index) {
        out[index] = (float)(inv[index] / det);
    }
}

/* A camera at (eye_x, 10, 10), looking down at 45 degrees along -z; perspective. */
static SmokeCamera camera_at(float eye_x) {
    SmokeCamera camera;
    memset(&camera, 0, sizeof(camera));
    const float eye[3] = {eye_x, 10.0f, 10.0f};
    const float s = 0.70710678f;
    const float forward[3] = {0.0f, -s, -s};
    const float side[3] = {1.0f, 0.0f, 0.0f};
    const float up[3] = {0.0f, s, -s};
    const float view[16] = {
        side[0], up[0], -forward[0], 0.0f,
        side[1], up[1], -forward[1], 0.0f,
        side[2], up[2], -forward[2], 0.0f,
        -btbh_volume_dot3(eye, side), -btbh_volume_dot3(eye, up), btbh_volume_dot3(eye, forward), 1.0f,
    };
    const float aspect = (float)WIDTH / (float)HEIGHT;
    const float h = 1.0f / tanf(0.5f * CAMERA_FOV);
    const float r = CAMERA_FAR / (CAMERA_NEAR - CAMERA_FAR);
    const float projection[16] = {
        h / aspect, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * CAMERA_NEAR, 0.0f,
    };
    multiply(projection, view, camera.view_projection);
    invert(camera.view_projection, camera.inverse);
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(eye));
    return camera;
}

/* Where the ray through pixel point (x, y) meets the flat ground at `ground` within the lattice's rectangle (a quarter
   unit in), and that point's view depth. */
static bool flat_hit(const SmokeCamera *camera, float ground, float x, float y, float point[3], float *z) {
    const float ndc_x = 2.0f * x / (float)WIDTH - 1.0f;
    const float ndc_y = 1.0f - 2.0f * y / (float)HEIGHT;
    BTBHVolumeRay ray;
    if (!btbh_volume_ray(camera->inverse, camera->view_projection, ndc_x, ndc_y, &ray) || !(ray.direction[1] < 0.0f)) {
        return false;
    }
    const float t = (ground - ray.origin[1]) / ray.direction[1];
    point[0] = ray.origin[0] + ray.direction[0] * t;
    point[1] = ground;
    point[2] = ray.origin[2] + ray.direction[2] * t;
    if (point[0] < X0 + 0.25f || point[0] > X1 - 0.25f || point[2] < Z0 + 0.25f || point[2] > Z1 - 0.25f) {
        return false;
    }
    *z = btbh_volume_view_depth(camera->view_projection, point);
    return true;
}

/* ---- Presenting and reading back ---- */

/* The lamps and point lights the lamp cases take (with lamps_on). */
static bool lamps_on = false;

#define LAMPS 3u
static const float lamp_list[LAMPS][8] = {
    {-1.5f, -1.5f, -5.0f, 5.0f, 1.0f, 0.75f, 0.45f, 4.0f},
    {2.0f, 2.5f, -7.0f, 4.0f, 0.5f, 0.7f, 1.0f, 3.0f},
    {0.5f, -2.0f, -11.0f, 6.0f, 1.0f, 0.9f, 0.8f, 5.0f},
};
#define POINTS 1u
static const float point_list[POINTS][8] = {
    {1.0f, -1.0f, -3.0f, 4.0f, 1.0f, 0.4f, 0.2f, 3.0f},
};

static BTBHGPUSceneLighting lighting_plain(void) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    lighting.ambient_red = 0.6f;
    lighting.ambient_green = 0.7f;
    lighting.ambient_blue = 0.9f;
    lighting.ambient_energy = 0.35f;
    lighting.directional_energy = 2.0f;
    lighting.directional_red = 1.0f;
    lighting.directional_green = 0.9f;
    lighting.directional_blue = 0.8f;
    lighting.directional_x = 0.3f;
    lighting.directional_y = -1.0f;
    lighting.directional_z = 0.2f;
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    if (lamps_on) {
        lighting.lamp_count = LAMPS;
        lighting.lamp_core_radius = 0.6f;
        for (uint32_t index = 0u; index < LAMPS; ++index) {
            memcpy(lighting.lamp_position_reach[index], &lamp_list[index][0], 4u * sizeof(float));
            memcpy(lighting.lamp_color_energy[index], &lamp_list[index][4], 4u * sizeof(float));
        }
        lighting.point_light_count = POINTS;
        memcpy(lighting.point_lights, point_list, sizeof(point_list));
        lighting.point_light_ceiling = 1.5f;
    }
    return lighting;
}

static BTBHGPUScenePost post_plain(void) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_ACES;
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    post.temporal_camera_near = CAMERA_NEAR;
    post.temporal_camera_far = CAMERA_FAR;
    post.temporal_vertical_fov = CAMERA_FOV;
    post.temporal_frame_seconds = 1.0f / 60.0f;
    post.temporal_meters_per_unit = 1.0f;
    return post;
}

static BTBHGPUSceneGeometryBatch mesh_batch(BTBHGPUCustomMesh *mesh, uint32_t first) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = mesh;
    batch.material_slot = -1;
    batch.first_instance = first;
    batch.instance_count = 1u;
    batch.albedo_red = 255u;
    batch.albedo_green = 255u;
    batch.albedo_blue = 255u;
    batch.albedo_alpha = 255u;
    batch.uv_scale_x = 1.0f;
    batch.uv_scale_y = 1.0f;
    batch.roughness = 0.5f;
    batch.occlusion = 1.0f;
    batch.unlit_enabled = 1u;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    return batch;
}

/* A frame: one camera at x 0, or (views 2) two from x 0 and x 1.5 split down the middle; quad 1 the transparent quad
   without IN_VOLUMES, 2 with it. */
typedef struct Shot {
    const ShaderSet *shaders;
    uint32_t views;
    uint32_t quad;
} Shot;

static void views_fill(BTBHGPUSceneView views[2]) {
    memset(views, 0, 2u * sizeof(BTBHGPUSceneView));
    for (uint32_t index = 0u; index < 2u; ++index) {
        const SmokeCamera camera = camera_at(index == 0u ? 0.0f : 1.5f);
        memcpy(views[index].view_projection, camera.view_projection, sizeof(views[index].view_projection));
        memcpy(views[index].right, camera.right, sizeof(views[index].right));
        memcpy(views[index].up, camera.up, sizeof(views[index].up));
        memcpy(views[index].position, camera.position, sizeof(views[index].position));
        views[index].clip[0] = index == 0u ? -1.0f : 1.0f;
        views[index].clip[2] = (index == 0u ? 0.5f : -0.5f) * (float)WIDTH;
    }
}

static void instance_fill(float out[24], const float colour[4]) {
    memset(out, 0, 24u * sizeof(float));
    out[0] = 1.0f;
    out[5] = 1.0f;
    out[10] = 1.0f;
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4u * sizeof(float));
}

static BTBHGPUResult present(SmokeWindow *smoke, const Shot *shot, BTBHGPUSceneReport *report) {
    float instances[2][24];
    static const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    static const float glass[4] = {0.9f, 0.4f, 0.2f, 0.6f};
    instance_fill(instances[0], white);
    instance_fill(instances[1], glass);
    BTBHGPUSceneGeometryBatch batches[2];
    batches[0] = mesh_batch(smoke->ground, 0u);
    batches[1] = mesh_batch(smoke->quad, 1u);
    batches[1].transparency_enabled = 1u;
    batches[1].flags2 = shot->quad == 2u ? BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES : 0u;
    const uint32_t batch_count = shot->quad != 0u ? 2u : 1u;
    const BTBHGPUSceneLighting lighting = lighting_plain();
    const BTBHGPUScenePost post = post_plain();
    const ShaderSet *set = shot->shaders;
    if (shot->views < 2u) {
        const SmokeCamera camera = camera_at(0.0f);
        return btbh_gpu_window_scene_present_instances(smoke->window, set->paths[0], set->paths[1], set->paths[2],
            set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
            set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, camera.view_projection, camera.right, camera.up,
            camera.position, &lighting, &post, &instances[0][0], batch_count, batch_count, batches, batch_count, 23u,
            41u, 67u, 255u, report);
    }
    BTBHGPUSceneView views[2];
    views_fill(views);
    BTBHGPUSceneViewReport view_reports[2];
    return btbh_gpu_window_scene_present_views(smoke->window, set->paths[0], set->paths[1], set->paths[2],
        set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
        set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, views, 2u, &lighting, &post, &instances[0][0], batch_count,
        batch_count, batches, NULL, NULL, batch_count, 23u, 41u, 67u, 255u, view_reports, report);
}

static uint8_t *read_gpu_texture(BTBHGPUWindow *window, SDL_GPUTexture *texture, uint32_t width, uint32_t height,
    uint32_t depth, uint32_t texel) {
    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t size = width * height * depth * texel;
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
    region.d = depth;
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
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    return bytes;
}

static float half_at(const uint8_t *bytes, size_t texel, uint32_t channel) {
    uint16_t half = 0u;
    memcpy(&half, bytes + (texel * 4u + channel) * 2u, 2u);
    return btbh_volume_half_to_float(half);
}

/* The HDR picture's bytes (the scene colour target, RGBA16F) after the last frame. */
static uint8_t *hdr_bytes(SmokeWindow *smoke) {
    SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTexture *texture = btbh_gpu_window_scene_color_texture(smoke->window, &format);
    assert(texture != NULL && format == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);
    return read_gpu_texture(smoke->window, texture, WIDTH, HEIGHT, 1u, 8u);
}

static float *hdr_values(const uint8_t *bytes) {
    const size_t count = (size_t)WIDTH * HEIGHT;
    float *values = malloc(count * 4u * sizeof(float));
    assert(values != NULL);
    for (size_t pixel = 0u; pixel < count; ++pixel) {
        for (uint32_t channel = 0u; channel < 4u; ++channel) {
            values[pixel * 4u + channel] = half_at(bytes, pixel, channel);
        }
    }
    return values;
}

/* A frame's output (RGBA8, through the render target) and its HDR picture's bytes. */
typedef struct Picture {
    uint8_t *pixels;
    uint8_t *hdr;
} Picture;

static Picture shoot(SmokeWindow *smoke, const Shot *shot) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = present(smoke, shot, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "present: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    BTBHGPUTextureReport copied;
    const BTBHGPUResult copy_result = btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied);
    if (copy_result != BTBH_GPU_OK) {
        fprintf(stderr, "copy: %s\n", copied.message);
    }
    assert(copy_result == BTBH_GPU_OK);
    Picture picture;
    picture.pixels = read_gpu_texture(smoke->window, smoke->frame->texture, WIDTH, HEIGHT, 1u, 4u);
    picture.hdr = hdr_bytes(smoke);
    return picture;
}

static void picture_free(Picture *picture) {
    free(picture->pixels);
    free(picture->hdr);
    picture->pixels = NULL;
    picture->hdr = NULL;
}

/* The pixels whose output differs, added to px[0], and those whose HDR bytes differ, added to px[1]. */
static void picture_differences(const Picture *a, const Picture *b, uint32_t px[2]) {
    for (size_t pixel = 0u; pixel < (size_t)WIDTH * HEIGHT; ++pixel) {
        px[0] += memcmp(a->pixels + pixel * 4u, b->pixels + pixel * 4u, 4u) != 0 ? 1u : 0u;
        px[1] += memcmp(a->hdr + pixel * 8u, b->hdr + pixel * 8u, 8u) != 0 ? 1u : 0u;
    }
}

/* One view's grid after a frame: the froxel pass's scatter and emission textures (RGBA16F). */
typedef struct Grid {
    uint32_t size[3];
    size_t count;
    uint8_t *scatter;
    uint8_t *emission;
} Grid;

static Grid grid_read(SmokeWindow *smoke) {
    Grid grid;
    memset(&grid, 0, sizeof(grid));
    SDL_GPUTexture *scatter = NULL;
    SDL_GPUTexture *emission = NULL;
    SDL_GPUTexture *integrated = NULL;
    SDL_GPUTexture *local = NULL;
    btbh_gpu_window_scene_volume_textures(smoke->window, 0u, &scatter, &emission, &integrated, &local, grid.size);
    assert(scatter != NULL && emission != NULL && grid.size[0] > 0u);
    grid.count = (size_t)grid.size[0] * grid.size[1] * grid.size[2];
    grid.scatter = read_gpu_texture(smoke->window, scatter, grid.size[0], grid.size[1], grid.size[2], 8u);
    grid.emission = read_gpu_texture(smoke->window, emission, grid.size[0], grid.size[1], grid.size[2], 8u);
    return grid;
}

static void grid_free(Grid *grid) {
    free(grid->scatter);
    free(grid->emission);
    memset(grid, 0, sizeof(*grid));
}

static bool texel_differs(const Grid *a, const Grid *b, size_t texel) {
    return memcmp(a->scatter + texel * 8u, b->scatter + texel * 8u, 8u) != 0 ||
        memcmp(a->emission + texel * 8u, b->emission + texel * 8u, 8u) != 0;
}

static uint32_t grid_differences(const Grid *a, const Grid *b) {
    assert(a->count == b->count);
    uint32_t count = 0u;
    for (size_t texel = 0u; texel < a->count; ++texel) {
        count += texel_differs(a, b, texel) ? 1u : 0u;
    }
    return count;
}

/* Sets the volumes and the light shares (NULL: cleared) and draws one view; *grid its grid when asked. */
static Picture draw(SmokeWindow *smoke, const BTBHGPUSceneVolumes *volumes, const BTBHGPUSceneVolumeLights *lights,
    Grid *grid) {
    set_volumes(smoke, volumes);
    set_lights(smoke, lights);
    const Shot shot = {&shaders, 0u, 0u};
    Picture picture = shoot(smoke, &shot);
    if (grid != NULL) {
        *grid = grid_read(smoke);
    }
    return picture;
}

static const BTBHVolumeFroxelUniforms *froxel_block(SmokeWindow *smoke, const BTBHVolumeRecord **records) {
    const BTBHVolumeFroxelUniforms *froxel = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *list = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &froxel, &integrate, &apply, &analytic, &list);
    assert(froxel != NULL);
    if (records != NULL) {
        *records = list;
    }
    return froxel;
}

static const BTBHVolumeAnalyticUniforms *analytic_block(SmokeWindow *smoke) {
    const BTBHVolumeFroxelUniforms *froxel = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *list = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &froxel, &integrate, &apply, &analytic, &list);
    assert(analytic != NULL);
    return analytic;
}

static uint32_t variant(SmokeWindow *smoke) {
    return btbh_gpu_window_scene_volume_variant(smoke->window);
}

static BTBHGPUSceneVolumeReport report_of(SmokeWindow *smoke) {
    BTBHGPUSceneVolumeReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_volume_report(smoke->window, &report) == BTBH_GPU_OK);
    return report;
}

/* A field without a texture is never read (the reference's BTBHVolumeFieldReader). */
static float no_field(void *context, uint32_t field, uint32_t which, float u, float v) {
    (void)context;
    (void)field;
    (void)which;
    (void)u;
    (void)v;
    return 1.0f;
}

/* ---- Per pixel ---- */

typedef struct PixelCheck {
    uint32_t pixels;
    uint32_t compared;
    uint32_t outliers;
    double worst;
    float strongest;
} PixelCheck;

/* A pixel of the HDR picture against the opaque picture under the expected (rgb, transmittance). */
static void pixel_compare(const float *opaque, const float *picture, uint32_t x, uint32_t y, const float result[4],
    PixelCheck *check) {
    const size_t at = ((size_t)y * WIDTH + x) * 4u;
    for (int channel = 0; channel < 3; ++channel) {
        const float expected = opaque[at + (size_t)channel] * result[3] + result[channel];
        const float error = fabsf(picture[at + (size_t)channel] - expected);
        const float allowed = 0.01f * fmaxf(fabsf(expected), 0.05f) + 2.0e-3f;
        check->worst = fmax(check->worst, (double)(error / allowed));
        check->compared += 1u;
        check->outliers += error > allowed ? 1u : 0u;
    }
    check->strongest = fmaxf(check->strongest, 1.0f - result[3]);
    check->pixels += 1u;
}

/* The ray from the camera to a ground point: its start at near_distance, its unit direction and its length to the
   point (or far_distance). */
typedef struct PixelRay {
    float start[3];
    float direction[3];
    float length;
} PixelRay;

static PixelRay pixel_ray_of(const BTBHGPUSceneVolumes *volumes, const SmokeCamera *camera, const float point[3],
    float z) {
    PixelRay ray;
    const float *c = camera->position;
    float d[3] = {point[0] - c[0], point[1] - c[1], point[2] - c[2]};
    const float distance = sqrtf(btbh_volume_dot3(d, d));
    for (int axis = 0; axis < 3; ++axis) {
        ray.direction[axis] = d[axis] / distance;
    }
    const float per_depth = distance / z;
    const float end = z < volumes->far_distance ? z : volumes->far_distance;
    ray.length = (end - volumes->near_distance) * per_depth;
    for (int axis = 0; axis < 3; ++axis) {
        ray.start[axis] = c[axis] + ray.direction[axis] * volumes->near_distance * per_depth;
    }
    return ray;
}

/* The length of the ray within [bottom, top] of a height that starts at h0 and rises `rise` a unit of length. */
static float slab_overlap(float h0, float rise, float length, float bottom, float top) {
    if (fabsf(rise) < 1.0e-6f) {
        return h0 >= bottom && h0 <= top ? length : 0.0f;
    }
    float sa = (bottom - h0) / rise;
    float sb = (top - h0) / rise;
    if (sa > sb) {
        const float swap = sa;
        sa = sb;
        sb = swap;
    }
    return fmaxf(0.0f, fminf(sb, length) - fmaxf(sa, 0.0f));
}

/* ---- The device fallback's slabs ---- */

#define SLAB_BOTTOM -2.5f
#define SLAB_TOP 1.5f

/* An unlit textureless slab everywhere, even through (field 0), with the bit or without. */
static BTBHGPUSceneVolumes plain_slab(uint8_t quality, bool bit) {
    BTBHGPUSceneVolumes volumes = volumes_base(quality);
    volumes.flags = (uint8_t)(volumes.flags | (bit ? BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS : 0u));
    BTBHGPUSceneVolumeField *field = &volumes.fields[0];
    field->bottom = SLAB_BOTTOM;
    field->top = SLAB_TOP;
    field->density = 0.3f;
    field->emission[0] = 0.9f;
    field->emission[1] = 0.6f;
    field->emission[2] = 0.3f;
    field->anchor_height = 40.0f;
    field->flags = BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT;
    return volumes;
}

/* The smoke's own closed form of plain_slab at a pixel: the level slab's overlap with the ray. */
static void plain_pixel(const BTBHGPUSceneVolumes *volumes, const SmokeCamera *camera, const float point[3], float z,
    float result[4]) {
    const PixelRay ray = pixel_ray_of(volumes, camera, point, z);
    const BTBHGPUSceneVolumeField *field = &volumes->fields[0];
    const float optical = field->density * slab_overlap(ray.start[1], ray.direction[1], ray.length, field->bottom,
        field->top);
    result[3] = expf(-optical);
    for (int channel = 0; channel < 3; ++channel) {
        result[channel] = (1.0f - result[3]) * field->emission[channel];
    }
}

/* A lit, noisy, top-heavy slab with a soft top (field 0), a BY_HEIGHT rect slab (field 1), a lit haze. */
static BTBHGPUSceneVolumes lit_slabs(uint8_t quality, bool bit) {
    BTBHGPUSceneVolumes volumes = plain_slab(quality, bit);
    volumes.global_density = 0.01f;
    volumes.global_albedo[0] = 0.6f;
    volumes.global_albedo[1] = 0.65f;
    volumes.global_albedo[2] = 0.7f;
    BTBHGPUSceneVolumeField *field = &volumes.fields[0];
    field->flags = 0u;
    field->albedo[0] = 0.7f;
    field->albedo[1] = 0.72f;
    field->albedo[2] = 0.8f;
    field->phase_g = 0.3f;
    field->emission[0] = 0.05f;
    field->emission[1] = 0.03f;
    field->emission[2] = 0.02f;
    field->profile_exponent = 1.0f;
    field->top_softness = 1.0f;
    field->noise_strength = 0.45f;
    field->noise_frequency = 0.5f;
    field->noise_offset[0] = 0.3f;
    field->noise_offset[2] = 0.7f;
    BTBHGPUSceneVolumeField *rect = &volumes.fields[1];
    rect->world_rect[0] = -4.0f;
    rect->world_rect[1] = -14.0f;
    rect->world_rect[2] = 4.0f;
    rect->world_rect[3] = -4.0f;
    rect->bottom = -3.5f;
    rect->top = 0.0f;
    rect->density = 0.4f;
    rect->emission[0] = 0.2f;
    rect->emission[1] = 0.4f;
    rect->emission[2] = 0.9f;
    rect->flags = BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT | BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT;
    return volumes;
}

/* The twin: each textureless field without ALONG_VIEW as one with it and anchor_height its middle (and ANCHOR_LIFT
   with ANCHOR_SLAB when `lift`), without the bit. */
static BTBHGPUSceneVolumes twin_of(const BTBHGPUSceneVolumes *volumes, bool lift) {
    BTBHGPUSceneVolumes twin = *volumes;
    twin.flags &= (uint8_t)~BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS;
    for (uint32_t index = 0u; index < 2u; ++index) {
        BTBHGPUSceneVolumeField *field = &twin.fields[index];
        if (field->texture != NULL || (field->flags & BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW) != 0u) {
            continue;
        }
        field->flags |= BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW;
        if (lift && (field->flags & BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB) != 0u) {
            field->flags |= BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
        }
        field->anchor_height = (field->bottom + field->top) * 0.5f;
    }
    return twin;
}

static void check_slabs(BTBHGPUDevice *device, bool fallback) {
    if (fallback) {
        (void)SDL_setenv_unsafe("BTBH_DEBUG_VOLUMES_NO_STORAGE", "1", 1);
    }
    SmokeWindow smoke = open_window(device, fallback ? "BTBH volume shares smoke (no storage)"
                                                     : "BTBH volume shares smoke (slabs)");
    const char *name = fallback ? "the DEVICE fallback" : "ANALYTIC asked";
    /* (On the fallback the setting asks for LOW and runs ANALYTIC.) */
    const uint8_t quality = fallback ? BTBH_GPU_SCENE_VOLUME_QUALITY_LOW : BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
    const uint8_t expected_reason = fallback ? (uint8_t)BTBH_GPU_SCENE_VOLUME_FALLBACK_DEVICE : 0u;
    const SmokeCamera camera = camera_at(0.0f);
    const BTBHGPUSceneVolumes off = volumes_base(BTBH_GPU_SCENE_VOLUME_QUALITY_OFF);
    Picture opaque_picture = draw(&smoke, &off, NULL, NULL);
    float *opaque = hdr_values(opaque_picture.hdr);
    /* The plain slab with the bit: drawn, every pixel against the smoke's own closed form. */
    const BTBHGPUSceneVolumes slab = plain_slab(quality, true);
    Picture drawn = draw(&smoke, &slab, NULL, NULL);
    BTBHGPUSceneVolumeReport report = report_of(&smoke);
    assert(report.quality == BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC && report.fallback_reason == expected_reason &&
        report.view_count == 1u && btbh_gpu_window_scene_volume_passes(smoke.window) == 1u && variant(&smoke) == 0u);
    float *picture = hdr_values(drawn.hdr);
    PixelCheck own;
    memset(&own, 0, sizeof(own));
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            float point[3];
            float z = 0.0f;
            if (!flat_hit(&camera, FLOOR_Y, (float)x + 0.5f, (float)y + 0.5f, point, &z)) {
                continue;
            }
            float result[4];
            plain_pixel(&slab, &camera, point, z, result);
            pixel_compare(opaque, picture, x, y, result, &own);
        }
    }
    free(picture);
    /* Without the bit: the frame without volumes to the byte, reported empty (on the fallback DEVICE with no view),
       and the closed form misses it (the control). */
    const BTBHGPUSceneVolumes no_bit = plain_slab(quality, false);
    Picture undrawn = draw(&smoke, &no_bit, NULL, NULL);
    report = report_of(&smoke);
    const bool empty_reported = fallback
        ? report.quality == BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC &&
            report.fallback_reason == BTBH_GPU_SCENE_VOLUME_FALLBACK_DEVICE && report.view_count == 0u
        : report.quality == BTBH_GPU_SCENE_VOLUME_QUALITY_OFF &&
            report.fallback_reason == BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY;
    assert(empty_reported && btbh_gpu_window_scene_volume_passes(smoke.window) == 0u);
    uint32_t undrawn_px[2] = {0u, 0u};
    picture_differences(&opaque_picture, &undrawn, undrawn_px);
    picture = hdr_values(undrawn.hdr);
    PixelCheck control;
    memset(&control, 0, sizeof(control));
    for (uint32_t y = 0u; y < HEIGHT; y += 2u) {
        for (uint32_t x = 0u; x < WIDTH; x += 2u) {
            float point[3];
            float z = 0.0f;
            if (!flat_hit(&camera, FLOOR_Y, (float)x + 0.5f, (float)y + 0.5f, point, &z)) {
                continue;
            }
            float result[4];
            plain_pixel(&slab, &camera, point, z, result);
            pixel_compare(opaque, picture, x, y, result, &control);
        }
    }
    free(picture);
    printf("slabs, %s: the plain slab with the bit, %u pixels (%u values) against the smoke's own closed form, %u "
           "outliers, worst %.2f of the tolerance, opacity up to %.3f; without the bit %u px and %u HDR px from the "
           "frame without volumes, reported %s, the closed form missing %u of %u values\n", name, own.pixels,
        own.compared, own.outliers, own.worst, (double)own.strongest, undrawn_px[0], undrawn_px[1],
        fallback ? "DEVICE with no view" : "EMPTY", control.outliers, control.compared);
    assert(own.pixels > 150000u && own.outliers <= own.compared / 1000u && own.strongest > 0.5f);
    assert(undrawn_px[0] == 0u && undrawn_px[1] == 0u);
    assert(control.outliers > control.compared / 2u);
    /* The lit slabs: every pixel against btbh_volume_analytic on the frame's block; the block is the twin's, and so is
       the frame; without the bit the haze's frame. */
    const BTBHGPUSceneVolumes lit = lit_slabs(quality, true);
    Picture lit_picture = draw(&smoke, &lit, NULL, NULL);
    assert(variant(&smoke) == 0u);
    const BTBHVolumeAnalyticUniforms *analytic = analytic_block(&smoke);
    const BTBHGPUSceneVolumes twin = twin_of(&lit, false);
    uint32_t packed_as_twin = 0u;
    for (uint32_t index = 0u; index < 2u; ++index) {
        BTBHVolumeFieldUniforms expected;
        btbh_volume_pack_field(&twin.fields[index], &expected);
        packed_as_twin += memcmp(&expected, &analytic->fields[index], sizeof(expected)) == 0 ? 1u : 0u;
    }
    picture = hdr_values(lit_picture.hdr);
    PixelCheck reference;
    memset(&reference, 0, sizeof(reference));
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            float point[3];
            float z = 0.0f;
            if (!flat_hit(&camera, FLOOR_Y, (float)x + 0.5f, (float)y + 0.5f, point, &z)) {
                continue;
            }
            float result[4];
            btbh_volume_analytic(analytic, point, z, no_field, NULL, result);
            pixel_compare(opaque, picture, x, y, result, &reference);
        }
    }
    free(picture);
    Picture twin_picture = draw(&smoke, &twin, NULL, NULL);
    const BTBHVolumeAnalyticUniforms twin_block = *analytic_block(&smoke);
    uint32_t twin_px[2] = {0u, 0u};
    picture_differences(&lit_picture, &twin_picture, twin_px);
    BTBHGPUSceneVolumes haze = lit_slabs(quality, false);
    Picture lit_no_bit = draw(&smoke, &haze, NULL, NULL);
    haze.fields[0].density = 0.0f;
    haze.fields[1].density = 0.0f;
    Picture haze_picture = draw(&smoke, &haze, NULL, NULL);
    uint32_t haze_px[2] = {0u, 0u};
    picture_differences(&lit_no_bit, &haze_picture, haze_px);
    uint32_t lit_moved[2] = {0u, 0u};
    picture_differences(&lit_picture, &haze_picture, lit_moved);
    printf("slabs, %s: the lit slabs beside a haze, %u values against btbh_volume_analytic, %u outliers, worst %.2f, "
           "opacity up to %.3f; %u of 2 fields packed as their twins, the twin's frame %u px, %u HDR px off; without "
           "the bit the haze's frame %u px, %u HDR px off (with it %u px differ)\n", name, reference.compared,
        reference.outliers, reference.worst, (double)reference.strongest, packed_as_twin, twin_px[0], twin_px[1],
        haze_px[0], haze_px[1], lit_moved[0]);
    assert(reference.pixels > 150000u && reference.outliers <= reference.compared / 1000u);
    assert(packed_as_twin == 2u && twin_px[0] == 0u && twin_px[1] == 0u);
    assert(haze_px[0] == 0u && haze_px[1] == 0u && lit_moved[0] > 50000u);
    /* A setting of ALONG_VIEW fields only (the twin, each read 1 above its middle: where the slabs' packing writes
       the middle, a packing that took ALONG_VIEW fields would show; the delta review) with the bit: the frame and the
       analytic block without it, to the byte (the bit packs no ALONG_VIEW field anew; review 1). */
    BTBHGPUSceneVolumes along = twin;
    for (uint32_t index = 0u; index < 2u; ++index) {
        along.fields[index].anchor_height = (along.fields[index].bottom + along.fields[index].top) * 0.5f + 1.0f;
    }
    Picture along_plain = draw(&smoke, &along, NULL, NULL);
    const BTBHVolumeAnalyticUniforms along_plain_block = *analytic_block(&smoke);
    bool along_moved = true;
    for (uint32_t index = 0u; index < 2u; ++index) {
        along_moved = along_moved && along_plain_block.fields[index].misc[1] == along.fields[index].anchor_height &&
            along_plain_block.fields[index].misc[1] != twin_block.fields[index].misc[1];
    }
    along.flags = (uint8_t)(along.flags | BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS);
    Picture along_picture = draw(&smoke, &along, NULL, NULL);
    const bool along_block = memcmp(analytic_block(&smoke), &along_plain_block, sizeof(along_plain_block)) == 0;
    const uint32_t along_variant = variant(&smoke);
    uint32_t along_px[2] = {0u, 0u};
    picture_differences(&along_plain, &along_picture, along_px);
    picture_free(&along_picture);
    picture_free(&along_plain);
    printf("slabs, %s: ALONG_VIEW fields only, read 1 above their middles (%s), with the bit against without it: %u "
           "px, %u HDR px, the analytic block %s, variant %u\n", name, along_moved ? "packed so" : "NOT PACKED SO",
        along_px[0], along_px[1], along_block ? "the same" : "DIFFERS", along_variant);
    assert(along_moved && along_px[0] == 0u && along_px[1] == 0u && along_block && along_variant == 0u);
    /* The noisy slab churning without an anchor (the churn naming field 0): with the bit the churn variant, every pixel
       against btbh_volume_analytic_churned with the churn (the unchurned reference misses); without it the passes
       without the variant, the haze's frame (review 1). */
    const BTBHGPUSceneVolumeChurn churn = churn_at(0.3f, 1u);
    set_churn(&smoke, &churn);
    Picture churned_picture = draw(&smoke, &lit, NULL, NULL);
    const uint32_t churned_variant = variant(&smoke);
    const BTBHVolumeAnalyticUniforms churned_block = *analytic_block(&smoke);
    BTBHVolumeChurnUniforms churn_uniforms;
    btbh_volume_pack_churn(&churn, NULL, 0u, 0u, &churn_uniforms);
    const BTBHVolumeChurnRead churn_read = {&churn_uniforms, NULL, NULL, NULL};
    picture = hdr_values(churned_picture.hdr);
    PixelCheck churned;
    PixelCheck unchurned;
    memset(&churned, 0, sizeof(churned));
    memset(&unchurned, 0, sizeof(unchurned));
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            float point[3];
            float z = 0.0f;
            if (!flat_hit(&camera, FLOOR_Y, (float)x + 0.5f, (float)y + 0.5f, point, &z)) {
                continue;
            }
            float result[4];
            btbh_volume_analytic_churned(&churned_block, &churn_read, point, z, no_field, NULL, result);
            pixel_compare(opaque, picture, x, y, result, &churned);
            if ((x & 1u) == 0u && (y & 1u) == 0u) {
                btbh_volume_analytic(&churned_block, point, z, no_field, NULL, result);
                pixel_compare(opaque, picture, x, y, result, &unchurned);
            }
        }
    }
    free(picture);
    const BTBHGPUSceneVolumes churn_no_bit = lit_slabs(quality, false);
    Picture churn_haze = draw(&smoke, &churn_no_bit, NULL, NULL);
    const uint32_t churn_haze_variant = variant(&smoke);
    uint32_t churn_haze_px[2] = {0u, 0u};
    picture_differences(&haze_picture, &churn_haze, churn_haze_px);
    set_churn(&smoke, NULL);
    picture_free(&churned_picture);
    picture_free(&churn_haze);
    printf("slabs, %s: the slab churning (variant %u), %u values against btbh_volume_analytic_churned, %u outliers "
           "(worst %.2f); the unchurned reference misses %u of %u; without the bit variant %u, the haze's frame %u px, "
           "%u HDR px off\n", name, churned_variant, churned.compared, churned.outliers, churned.worst,
        unchurned.outliers, unchurned.compared, churn_haze_variant, churn_haze_px[0], churn_haze_px[1]);
    assert(churned_variant == 2u && churned.pixels > 150000u && churned.outliers <= churned.compared / 1000u);
    assert(unchurned.outliers > unchurned.compared / 50u);
    assert(churn_haze_variant == 0u && churn_haze_px[0] == 0u && churn_haze_px[1] == 0u);
    /* An IN_VOLUMES quad inside the slab: fogged with the bit (it differs from the quad without IN_VOLUMES), not
       without it (an empty frame: the quad's plain pipeline). The twin's quad to the byte. */
    uint32_t fogged[2] = {0u, 0u};
    uint32_t unfogged[2] = {0u, 0u};
    uint32_t quad_twin[2] = {0u, 0u};
    for (uint32_t bit = 0u; bit < 2u; ++bit) {
        const BTBHGPUSceneVolumes quad_setting = plain_slab(quality, bit == 1u);
        set_volumes(&smoke, &quad_setting);
        const Shot over = {&shaders, 0u, 1u};
        const Shot inside = {&shaders, 0u, 2u};
        Picture over_picture = shoot(&smoke, &over);
        Picture inside_picture = shoot(&smoke, &inside);
        picture_differences(&over_picture, &inside_picture, bit == 1u ? fogged : unfogged);
        if (bit == 1u) {
            const BTBHGPUSceneVolumes quad_twin_setting = twin_of(&quad_setting, false);
            set_volumes(&smoke, &quad_twin_setting);
            Picture twin_inside = shoot(&smoke, &inside);
            picture_differences(&inside_picture, &twin_inside, quad_twin);
            picture_free(&twin_inside);
        }
        picture_free(&over_picture);
        picture_free(&inside_picture);
    }
    printf("slabs, %s: an IN_VOLUMES quad inside the slab differs from the quad over the volumes on %u px with the "
           "bit, %u without; the twin's quad %u px, %u HDR px off\n", name, fogged[0], unfogged[0], quad_twin[0],
        quad_twin[1]);
    assert(fogged[0] > 1000u && unfogged[0] == 0u && unfogged[1] == 0u && quad_twin[0] == 0u && quad_twin[1] == 0u);
    if (fallback) {
        /* The fallback draws the asked ANALYTIC frame to the byte (a window of its own). */
        (void)SDL_unsetenv_unsafe("BTBH_DEBUG_VOLUMES_NO_STORAGE");
        SmokeWindow asked = open_window(device, "BTBH volume shares smoke (slabs asked)");
        const BTBHGPUSceneVolumes asked_setting = lit_slabs(BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, true);
        Picture asked_picture = draw(&asked, &asked_setting, NULL, NULL);
        uint32_t asked_px[2] = {0u, 0u};
        picture_differences(&lit_picture, &asked_picture, asked_px);
        printf("slabs, the DEVICE fallback against ANALYTIC asked: %u px, %u HDR px\n", asked_px[0], asked_px[1]);
        assert(asked_px[0] == 0u && asked_px[1] == 0u);
        picture_free(&asked_picture);
        close_window(&asked);
    }
    picture_free(&lit_picture);
    picture_free(&twin_picture);
    picture_free(&lit_no_bit);
    picture_free(&haze_picture);
    picture_free(&drawn);
    picture_free(&undrawn);
    picture_free(&opaque_picture);
    free(opaque);
    close_window(&smoke);
}

/* ---- The anchored slab at ANALYTIC: searched on the ground ---- */

#define RIDGE_BOTTOM -0.25f
#define RIDGE_TOP 0.5f
#define RIDGE_MIDDLE ((RIDGE_BOTTOM + RIDGE_TOP) * 0.5f)

static BTBHGPUSceneVolumes ridge_slab(bool bit) {
    BTBHGPUSceneVolumes volumes = volumes_base(BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC);
    volumes.flags = (uint8_t)(volumes.flags | (bit ? BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS : 0u));
    BTBHGPUSceneVolumeField *field = &volumes.fields[0];
    field->bottom = RIDGE_BOTTOM;
    field->top = RIDGE_TOP;
    field->density = 1.0f;
    /* (Not white: the ground is, and the picture would then hide the slab's opacity.) */
    field->emission[0] = 0.9f;
    field->emission[1] = 0.5f;
    field->emission[2] = 0.2f;
    field->flags = BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB;
    return volumes;
}

/* f(t) = the ray's height over the lift plus the middle, at t along it. */
static float ridge_above(const float c[3], const float d[3], float t) {
    float lift[3];
    terrain_lift(&ridge, c[0] + d[0] * t, c[2] + d[2] * t, lift);
    return c[1] + d[1] * t - (lift[0] + RIDGE_MIDDLE);
}

/* The smoke's own search: where the ray from the camera through the ground point first meets the lift plus the
   middle (a march in hundredths of a unit within the lift's heights, then bisection), or with `level` where it meets
   y = the middle; then the slab over the plane through that point tilted by the smoke's own lift there, in closed
   form. */
static void ridge_pixel(const BTBHGPUSceneVolumes *volumes, const SmokeCamera *camera, const float point[3], float z,
    bool level, float result[4]) {
    const float *c = camera->position;
    float d[3] = {point[0] - c[0], point[1] - c[1], point[2] - c[2]};
    const float distance = sqrtf(btbh_volume_dot3(d, d));
    d[0] /= distance;
    d[1] /= distance;
    d[2] /= distance;
    float read[2] = {point[0], point[2]};
    if (level) {
        const float t = (RIDGE_MIDDLE - c[1]) / d[1];
        read[0] = c[0] + d[0] * t;
        read[1] = c[2] + d[2] * t;
    } else {
        const float t0 = fmaxf((ridge.high + RIDGE_MIDDLE + 0.01f - c[1]) / d[1], 0.0f);
        const float t1 = fminf((ridge.low + RIDGE_MIDDLE - 0.01f - c[1]) / d[1], distance);
        const float f0 = ridge_above(c, d, t0);
        bool found = f0 <= 0.0f;
        float ta = t0;
        float tb = t0;
        for (float t = t0 + 0.01f; !found && t <= t1 + 0.01f; t += 0.01f) {
            const float f = ridge_above(c, d, t);
            if (f <= 0.0f) {
                tb = t;
                found = true;
            } else {
                ta = t;
            }
        }
        if (found) {
            for (int step = 0; step < 40 && tb > ta; ++step) {
                const float middle = 0.5f * (ta + tb);
                if (ridge_above(c, d, middle) > 0.0f) {
                    ta = middle;
                } else {
                    tb = middle;
                }
            }
            read[0] = c[0] + d[0] * tb;
            read[1] = c[2] + d[2] * tb;
        }
    }
    const PixelRay ray = pixel_ray_of(volumes, camera, point, z);
    float lift[3];
    terrain_lift(&ridge, read[0], read[1], lift);
    const float h0 = ray.start[1] - (lift[0] + lift[1] * (ray.start[0] - read[0]) + lift[2] * (ray.start[2] - read[1]));
    const float rise = ray.direction[1] - (lift[1] * ray.direction[0] + lift[2] * ray.direction[2]);
    const BTBHGPUSceneVolumeField *field = &volumes->fields[0];
    const float optical = field->density * slab_overlap(h0, rise, ray.length, field->bottom, field->top);
    result[3] = expf(-optical);
    for (int channel = 0; channel < 3; ++channel) {
        result[channel] = (1.0f - result[3]) * field->emission[channel];
    }
}

static void check_anchored_slab(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "BTBH volume shares smoke (anchored slab)");
    ground_swap(&smoke, RIDGE_GROUND);
    const SmokeCamera camera = camera_at(0.0f);
    const BTBHGPUSceneVolumes off = volumes_base(BTBH_GPU_SCENE_VOLUME_QUALITY_OFF);
    Picture opaque_picture = draw(&smoke, &off, NULL, NULL);
    float *opaque = hdr_values(opaque_picture.hdr);
    BTBHGPUTexture *heightfield = heightfield_create(smoke.window, &ridge);
    const BTBHGPUSceneHeightLift anchor = anchor_of(heightfield);
    set_anchor(&smoke, &anchor);
    const BTBHGPUSceneVolumes slab = ridge_slab(true);
    Picture drawn = draw(&smoke, &slab, NULL, NULL);
    assert(variant(&smoke) == 2u);
    const BTBHVolumeAnalyticUniforms *analytic = analytic_block(&smoke);
    BTBHVolumeAnalyticUniforms block = *analytic;
    const uint32_t lifted = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT |
        BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB;
    assert((block.fields[0].info[1] & lifted) == lifted && block.fields[0].misc[1] == RIDGE_MIDDLE);
    BTBHVolumeAnchorUniforms anchor_block;
    btbh_volume_pack_anchor(&anchor, heightfield->height_low, heightfield->height_high, &anchor_block);
    BTBHVolumeChurnUniforms still;
    btbh_volume_pack_churn(NULL, &anchor, COLUMNS, ROWS, &still);
    const BTBHVolumeChurnRead read = {&still, &anchor_block, terrain_texel, &ridge};
    /* (The control's block: the slab without the internal ANCHOR_LIFT, read where the ray meets the level middle.) */
    BTBHVolumeAnalyticUniforms level_block = block;
    level_block.fields[0].info[1] &= ~(uint32_t)BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
    float *picture = hdr_values(drawn.hdr);
    PixelCheck reference;
    PixelCheck own;
    PixelCheck level_reference;
    PixelCheck level_own;
    memset(&reference, 0, sizeof(reference));
    memset(&own, 0, sizeof(own));
    memset(&level_reference, 0, sizeof(level_reference));
    memset(&level_own, 0, sizeof(level_own));
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            float point[3];
            float z = 0.0f;
            if (!flat_hit(&camera, RIDGE_GROUND, (float)x + 0.5f, (float)y + 0.5f, point, &z)) {
                continue;
            }
            float result[4];
            btbh_volume_analytic_churned(&block, &read, point, z, no_field, NULL, result);
            pixel_compare(opaque, picture, x, y, result, &reference);
            ridge_pixel(&slab, &camera, point, z, false, result);
            pixel_compare(opaque, picture, x, y, result, &own);
            if ((x & 1u) == 0u && (y & 1u) == 0u) {
                btbh_volume_analytic_churned(&level_block, &read, point, z, no_field, NULL, result);
                pixel_compare(opaque, picture, x, y, result, &level_reference);
                ridge_pixel(&slab, &camera, point, z, true, result);
                pixel_compare(opaque, picture, x, y, result, &level_own);
            }
        }
    }
    free(picture);
    /* The twin (ALONG_VIEW, ANCHOR_LIFT, the middle) to the byte; without the bit not drawn (empty). */
    const BTBHGPUSceneVolumes twin = twin_of(&slab, true);
    Picture twin_picture = draw(&smoke, &twin, NULL, NULL);
    assert(variant(&smoke) == 2u);
    uint32_t twin_px[2] = {0u, 0u};
    picture_differences(&drawn, &twin_picture, twin_px);
    const BTBHGPUSceneVolumes no_bit = ridge_slab(false);
    Picture undrawn = draw(&smoke, &no_bit, NULL, NULL);
    uint32_t undrawn_px[2] = {0u, 0u};
    picture_differences(&opaque_picture, &undrawn, undrawn_px);
    const BTBHGPUSceneVolumeReport report = report_of(&smoke);
    printf("anchored slab, ANALYTIC: %u pixels against btbh_volume_analytic_churned, %u outliers of %u values (worst "
           "%.2f); against the smoke's own search of the ground, %u outliers (worst %.2f), opacity up to %.3f; read "
           "where the ray meets the level middle instead, the reference misses %u of %u and the smoke's own %u of %u; "
           "the twin's frame %u px, %u HDR px off; without the bit %u px, %u HDR px from the frame without volumes "
           "(reported EMPTY %u)\n", reference.pixels, reference.outliers, reference.compared, reference.worst,
        own.outliers, own.worst, (double)own.strongest, level_reference.outliers, level_reference.compared,
        level_own.outliers, level_own.compared, twin_px[0], twin_px[1], undrawn_px[0], undrawn_px[1],
        report.fallback_reason == BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY ? 1u : 0u);
    assert(reference.pixels > 150000u && reference.outliers <= reference.compared / 1000u);
    assert(own.outliers <= own.compared / 100u && own.strongest > 0.4f);
    assert(level_reference.outliers > level_reference.compared / 20u && level_own.outliers > level_own.compared / 20u);
    assert(twin_px[0] == 0u && twin_px[1] == 0u && undrawn_px[0] == 0u && undrawn_px[1] == 0u);
    assert(report.fallback_reason == BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY);
    picture_free(&drawn);
    picture_free(&twin_picture);
    picture_free(&undrawn);
    picture_free(&opaque_picture);
    free(opaque);
    set_anchor(&smoke, NULL);
    btbh_gpu_texture_destroy(heightfield);
    close_window(&smoke);
}

/* ---- The grid against the reference ---- */

typedef struct FroxelCheck {
    uint32_t compared;
    uint32_t outliers;
    double worst;
} FroxelCheck;

/* Every froxel's eight values (the light and the extinction; the emission and the local volumes' extinction, or the
   global-cap variant's) against the C reference of the frame's own blocks with `read` and `shares` (NULL and false: the
   passes without a variant), within 1 % + 2e-3. */
static FroxelCheck grid_reference(SmokeWindow *smoke, const Grid *grid, const BTBHVolumeChurnRead *read, bool shares,
    bool global_cap) {
    const BTBHVolumeRecord *records = NULL;
    const BTBHVolumeFroxelUniforms *u = froxel_block(smoke, &records);
    FroxelCheck check = {0u, 0u, 0.0};
    for (uint32_t k = 0u; k < grid->size[2]; ++k) {
        for (uint32_t j = 0u; j < grid->size[1]; ++j) {
            for (uint32_t i = 0u; i < grid->size[0]; ++i) {
                float p[3];
                if (!btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, grid->size, u->depth,
                        (float)i + 0.5f, (float)j + 0.5f, (float)k + 0.5f, p)) {
                    continue;
                }
                float scatter[4];
                float emission[4];
                float gb[2];
                if (global_cap) {
                    btbh_volume_froxel_global_cap_churned(u, records, i, j, k, 1.0f, no_field, NULL, read, shares,
                        scatter, emission, gb);
                } else {
                    btbh_volume_froxel_churned(u, records, i, j, k, 1.0f, no_field, NULL, read, shares, scatter,
                        emission);
                }
                const size_t texel = ((size_t)k * grid->size[1] + j) * grid->size[0] + i;
                bool outlier = false;
                for (uint32_t channel = 0u; channel < 8u; ++channel) {
                    const float expected = channel < 4u ? scatter[channel] : emission[channel - 4u];
                    const float gpu = half_at(channel < 4u ? grid->scatter : grid->emission, texel, channel & 3u);
                    const float error = fabsf(gpu - expected);
                    const float allowed = 0.01f * fabsf(expected) + 2.0e-3f;
                    check.worst = fmax(check.worst, (double)(error / allowed));
                    outlier = outlier || error > allowed;
                }
                check.compared += 1u;
                check.outliers += outlier ? 1u : 0u;
            }
        }
    }
    return check;
}

/* The lamp cases' froxel classes, from a froxel's centre: inside field 0 (between its bottom and top), clearly outside
   it, and within a lamp's or a point light's reach. */
static bool reached(const float p[3]) {
    for (uint32_t index = 0u; index < LAMPS; ++index) {
        const float d[3] = {lamp_list[index][0] - p[0], lamp_list[index][1] - p[1], lamp_list[index][2] - p[2]};
        if (sqrtf(btbh_volume_dot3(d, d)) < lamp_list[index][3] + 0.01f) {
            return true;
        }
    }
    for (uint32_t index = 0u; index < POINTS; ++index) {
        const float d[3] = {point_list[index][0] - p[0], point_list[index][1] - p[1], point_list[index][2] - p[2]};
        if (sqrtf(btbh_volume_dot3(d, d)) < point_list[index][3] + 0.01f) {
            return true;
        }
    }
    return false;
}

/* ---- The lamps' share per field ---- */

#define LAMP_FIELD_BOTTOM -3.0f
#define LAMP_FIELD_TOP -0.5f

static BTBHGPUSceneVolume lamp_volume;

/* Field 0, the slab the share lifts; field 1 above it; a lit haze; a lit local volume beside the lamps. */
static BTBHGPUSceneVolumes lamp_setting(uint8_t quality) {
    BTBHGPUSceneVolumes volumes = volumes_base(quality);
    volumes.global_density = 0.015f;
    volumes.global_albedo[0] = 0.6f;
    volumes.global_albedo[1] = 0.6f;
    volumes.global_albedo[2] = 0.65f;
    BTBHGPUSceneVolumeField *low = &volumes.fields[0];
    low->bottom = LAMP_FIELD_BOTTOM;
    low->top = LAMP_FIELD_TOP;
    low->density = 0.35f;
    low->albedo[0] = 0.8f;
    low->albedo[1] = 0.8f;
    low->albedo[2] = 0.85f;
    low->phase_g = 0.2f;
    BTBHGPUSceneVolumeField *high = &volumes.fields[1];
    high->bottom = 1.0f;
    high->top = 3.5f;
    high->density = 0.2f;
    high->albedo[0] = 0.7f;
    high->albedo[1] = 0.7f;
    high->albedo[2] = 0.7f;
    high->phase_g = -0.1f;
    high->noise_strength = 0.3f;
    high->noise_frequency = 0.6f;
    memset(&lamp_volume, 0, sizeof(lamp_volume));
    lamp_volume.center[0] = 2.5f;
    lamp_volume.center[1] = 2.2f;
    lamp_volume.center[2] = -6.0f;
    lamp_volume.density = 0.8f;
    lamp_volume.axis_x[0] = 1.2f;
    lamp_volume.axis_y[1] = 1.0f;
    lamp_volume.axis_z[2] = 1.2f;
    lamp_volume.edge_softness = 0.3f;
    lamp_volume.albedo[0] = 0.6f;
    lamp_volume.albedo[1] = 0.6f;
    lamp_volume.albedo[2] = 0.6f;
    lamp_volume.phase_g = 0.3f;
    volumes.volumes = &lamp_volume;
    volumes.volume_count = 1u;
    return volumes;
}

/* A half clearing outside every grid (far past far_distance): counted, so the frame runs the shares variant, but
   culled, so nothing packed reads it. */
static BTBHGPUSceneVolume far_clearing(void) {
    BTBHGPUSceneVolume volume;
    memset(&volume, 0, sizeof(volume));
    volume.center[2] = 300.0f;
    volume.density = 0.5f;
    volume.axis_x[0] = 2.0f;
    volume.axis_y[1] = 2.0f;
    volume.axis_z[2] = 2.0f;
    volume.flags = BTBH_GPU_SCENE_VOLUME_CLEARS | BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE;
    return volume;
}

typedef struct ShareRegions {
    uint32_t outside;             /* froxels clearly outside field 0 */
    uint32_t outside_differ;
    uint32_t inside_reached;      /* inside field 0, in a light's reach */
    uint32_t inside_reached_differ;
    uint32_t inside_dark;         /* inside field 0, out of every light's reach */
    uint32_t inside_dark_differ;
} ShareRegions;

static ShareRegions share_regions(SmokeWindow *smoke, const Grid *a, const Grid *b) {
    const BTBHVolumeFroxelUniforms *u = froxel_block(smoke, NULL);
    ShareRegions regions;
    memset(&regions, 0, sizeof(regions));
    for (uint32_t k = 0u; k < a->size[2]; ++k) {
        for (uint32_t j = 0u; j < a->size[1]; ++j) {
            for (uint32_t i = 0u; i < a->size[0]; ++i) {
                float p[3];
                if (!btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, a->size, u->depth,
                        (float)i + 0.5f, (float)j + 0.5f, (float)k + 0.5f, p)) {
                    continue;
                }
                const size_t texel = ((size_t)k * a->size[1] + j) * a->size[0] + i;
                const bool differ = texel_differs(a, b, texel);
                if (p[1] < LAMP_FIELD_BOTTOM - 0.01f || p[1] > LAMP_FIELD_TOP + 0.01f) {
                    regions.outside += 1u;
                    regions.outside_differ += differ ? 1u : 0u;
                    if (differ && regions.outside_differ <= 3u) {
                        printf("  outside field 0, differing: froxel (%u, %u, %u) at (%.4f, %.4f, %.4f): "
                               "(%.9g %.9g %.9g %.9g | %.9g %.9g %.9g %.9g) against "
                               "(%.9g %.9g %.9g %.9g | %.9g %.9g %.9g %.9g)\n", i, j, k,
                            (double)p[0], (double)p[1], (double)p[2], (double)half_at(a->scatter, texel, 0u),
                            (double)half_at(a->scatter, texel, 1u), (double)half_at(a->scatter, texel, 2u),
                            (double)half_at(a->scatter, texel, 3u), (double)half_at(a->emission, texel, 0u),
                            (double)half_at(a->emission, texel, 1u), (double)half_at(a->emission, texel, 2u),
                            (double)half_at(a->emission, texel, 3u), (double)half_at(b->scatter, texel, 0u),
                            (double)half_at(b->scatter, texel, 1u), (double)half_at(b->scatter, texel, 2u),
                            (double)half_at(b->scatter, texel, 3u), (double)half_at(b->emission, texel, 0u),
                            (double)half_at(b->emission, texel, 1u), (double)half_at(b->emission, texel, 2u),
                            (double)half_at(b->emission, texel, 3u));
                    }
                } else if (p[1] > LAMP_FIELD_BOTTOM + 0.01f && p[1] < LAMP_FIELD_TOP - 0.01f) {
                    if (reached(p)) {
                        regions.inside_reached += 1u;
                        regions.inside_reached_differ += differ ? 1u : 0u;
                    } else {
                        regions.inside_dark += 1u;
                        regions.inside_dark_differ += differ ? 1u : 0u;
                    }
                }
            }
        }
    }
    return regions;
}

static void check_lamp_shares(BTBHGPUDevice *device, uint8_t quality, const char *name) {
    SmokeWindow smoke = open_window(device, "BTBH volume shares smoke (lamps)");
    lamps_on = true;
    const BTBHGPUSceneVolumes volumes = lamp_setting(quality);
    const BTBHGPUSceneVolumeLights share = lights_of(3.0f, 0.0f);
    /* The frame without the call, and with field 0 at 3. */
    Grid plain_grid;
    Picture plain = draw(&smoke, &volumes, NULL, &plain_grid);
    assert(variant(&smoke) == 0u);
    /* (A frame without the shares packs 0 in the fields' share slots, misc[3]: review 1.) */
    const BTBHVolumeFroxelUniforms plain_block = *froxel_block(&smoke, NULL);
    assert(plain_block.fields[0].misc[3] == 0.0f && plain_block.fields[1].misc[3] == 0.0f);
    Grid shared_grid;
    Picture shared = draw(&smoke, &volumes, &share, &shared_grid);
    assert(variant(&smoke) == 3u);
    const BTBHVolumeFroxelUniforms shared_block = *froxel_block(&smoke, NULL);
    const BTBHVolumeFroxelUniforms *u = &shared_block;
    assert(u->fields[0].misc[3] == 3.0f && u->fields[1].misc[3] == 1.0f);
    const FroxelCheck against = grid_reference(&smoke, &shared_grid, NULL, true, false);
    const FroxelCheck without = grid_reference(&smoke, &shared_grid, NULL, false, false);
    const ShareRegions regions = share_regions(&smoke, &shared_grid, &plain_grid);
    uint32_t shared_px[2] = {0u, 0u};
    picture_differences(&plain, &shared, shared_px);
    printf("lamp shares, %s (grid %ux%ux%u): field 0 at 3, %u froxels against btbh_volume_froxel_churned with the "
           "shares, %u outliers (worst %.2f); without the shares the reference misses %u; against the frame without "
           "the call, outside field 0 %u of %u froxels differ, inside it out of every light's reach %u of %u, in "
           "reach %u of %u; %u px differ\n", name, shared_grid.size[0], shared_grid.size[1], shared_grid.size[2],
        against.compared, against.outliers, against.worst, without.outliers, regions.outside_differ, regions.outside,
        regions.inside_dark_differ, regions.inside_dark, regions.inside_reached_differ, regions.inside_reached,
        shared_px[0]);
    assert(against.outliers <= against.compared / 1000u && without.outliers > 500u);
    assert(regions.outside > 10000u && regions.outside_differ == 0u);
    assert(regions.inside_dark > 100u && regions.inside_dark_differ == 0u);
    assert(regions.inside_reached > 500u && regions.inside_reached_differ > regions.inside_reached / 4u);
    assert(shared_px[0] > 1000u);
    /* The slabs' bit changes nothing from QUALITY_LOW up (both fields are textureless slabs): with it the frame, the
       grid and the fields' blocks without it, to the byte, without the shares and with them (review 1). */
    BTBHGPUSceneVolumes slabbed = volumes;
    slabbed.flags = (uint8_t)(slabbed.flags | BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS);
    for (uint32_t with_shares = 0u; with_shares < 2u; ++with_shares) {
        Grid slab_grid;
        Picture slab_frame = draw(&smoke, &slabbed, with_shares == 1u ? &share : NULL, &slab_grid);
        const uint32_t slab_variant = variant(&smoke);
        const BTBHVolumeFroxelUniforms *expected = with_shares == 1u ? &shared_block : &plain_block;
        const bool same_fields =
            memcmp(froxel_block(&smoke, NULL)->fields, expected->fields, sizeof(expected->fields)) == 0;
        uint32_t slab_px[2] = {0u, 0u};
        picture_differences(with_shares == 1u ? &shared : &plain, &slab_frame, slab_px);
        const uint32_t slab_texels = grid_differences(with_shares == 1u ? &shared_grid : &plain_grid, &slab_grid);
        picture_free(&slab_frame);
        grid_free(&slab_grid);
        printf("lamp shares, %s: ANALYTIC_SLABS %s the shares against without the bit: %u px, %u HDR px, %u texels, "
               "the fields' blocks %s, variant %u\n", name, with_shares == 1u ? "with" : "without", slab_px[0],
            slab_px[1], slab_texels, same_fields ? "the same" : "DIFFER", slab_variant);
        assert(slab_px[0] == 0u && slab_px[1] == 0u && slab_texels == 0u && same_fields);
        assert(slab_variant == (with_shares == 1u ? 3u : 0u));
    }
    /* The controls, against the frame without the call: the passes without the variants, to the byte. */
    uint32_t controls[5][2];
    memset(controls, 0, sizeof(controls));
    uint32_t control_variants[5];
    static const char *const control_names[5] = {"shares of 1", "shares of 0", "the call cleared", "share 1 and 0",
        "field 0 NO_LOCAL_LIGHTS at 3"};
    const BTBHGPUSceneVolumeLights ones = lights_of(1.0f, 1.0f);
    const BTBHGPUSceneVolumeLights zeros = lights_of(0.0f, 0.0f);
    const BTBHGPUSceneVolumeLights mixed = lights_of(1.0f, 0.0f);
    Picture frame = draw(&smoke, &volumes, &ones, NULL);
    picture_differences(&plain, &frame, controls[0]);
    control_variants[0] = variant(&smoke);
    picture_free(&frame);
    frame = draw(&smoke, &volumes, &zeros, NULL);
    picture_differences(&plain, &frame, controls[1]);
    control_variants[1] = variant(&smoke);
    picture_free(&frame);
    set_lights(&smoke, &share);
    frame = draw(&smoke, &volumes, NULL, NULL);
    picture_differences(&plain, &frame, controls[2]);
    control_variants[2] = variant(&smoke);
    picture_free(&frame);
    frame = draw(&smoke, &volumes, &mixed, NULL);
    picture_differences(&plain, &frame, controls[3]);
    control_variants[3] = variant(&smoke);
    picture_free(&frame);
    BTBHGPUSceneVolumes dark = volumes;
    dark.fields[0].flags = BTBH_GPU_SCENE_VOLUME_FIELD_NO_LOCAL_LIGHTS;
    Picture dark_plain = draw(&smoke, &dark, NULL, NULL);
    frame = draw(&smoke, &dark, &share, NULL);
    picture_differences(&dark_plain, &frame, controls[4]);
    control_variants[4] = variant(&smoke);
    picture_free(&frame);
    picture_free(&dark_plain);
    for (uint32_t index = 0u; index < 5u; ++index) {
        printf("lamp shares, %s: %s %u px, %u HDR px, variant %u\n", name, control_names[index], controls[index][0],
            controls[index][1], control_variants[index]);
        assert(controls[index][0] == 0u && controls[index][1] == 0u && control_variants[index] == 0u);
    }
    /* Inside the variant, shares of 1 (a half clearing outside every grid runs it): the frame without the call. */
    BTBHGPUSceneVolume far_list[2] = {lamp_volume, far_clearing()};
    BTBHGPUSceneVolumes with_far = volumes;
    with_far.volumes = far_list;
    with_far.volume_count = 2u;
    Grid far_grid;
    frame = draw(&smoke, &with_far, &ones, &far_grid);
    assert(variant(&smoke) == 3u);
    const BTBHGPUSceneVolumeReport far_report = report_of(&smoke);
    uint32_t far_px[2] = {0u, 0u};
    picture_differences(&plain, &frame, far_px);
    const uint32_t far_texels = grid_differences(&plain_grid, &far_grid);
    picture_free(&frame);
    grid_free(&far_grid);
    printf("lamp shares, %s: the shares variant with shares of 1 (a half clearing past far, culled %u) draws the frame "
           "without it: %u px, %u HDR px, %u texels\n", name, far_report.volumes_culled, far_px[0], far_px[1],
        far_texels);
    assert(far_report.volumes_culled == 1u && far_px[0] == 0u && far_px[1] == 0u && far_texels == 0u);
    /* Share 3 under local_light_scale 1 against share 1 under 3, field 0 alone taking local lights. */
    BTBHGPUSceneVolumes alone = volumes;
    alone.flags |= BTBH_GPU_SCENE_VOLUMES_GLOBAL_UNLIT;
    alone.fields[1].flags = BTBH_GPU_SCENE_VOLUME_FIELD_NO_LOCAL_LIGHTS;
    alone.volume_count = 0u;
    alone.volumes = NULL;
    Grid share_three;
    frame = draw(&smoke, &alone, &share, &share_three);
    assert(variant(&smoke) == 3u);
    picture_free(&frame);
    alone.local_light_scale = 3.0f;
    Grid scale_three;
    frame = draw(&smoke, &alone, NULL, &scale_three);
    assert(variant(&smoke) == 0u);
    picture_free(&frame);
    double worst_step = 0.0;
    uint32_t beyond = 0u;
    uint32_t lit = 0u;
    for (size_t texel = 0u; texel < share_three.count; ++texel) {
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const float a = half_at(share_three.scatter, texel, channel);
            const float b = half_at(scale_three.scatter, texel, channel);
            const double step = fabs((double)a - (double)b) / fmax(fabs((double)b), 6.0e-5);
            worst_step = fmax(worst_step, step);
            beyond += step > 2.0 / 1024.0 ? 1u : 0u;
            lit += channel == 0u && b > 0.05f ? 1u : 0u;
        }
    }
    printf("lamp shares, %s: share 3 under scale 1 against scale 3, %u lit froxels, the largest step %.2e (a half's "
           "is 9.8e-4), %u beyond two\n", name, lit, worst_step, beyond);
    assert(lit > 1000u && beyond == 0u);
    grid_free(&share_three);
    grid_free(&scale_three);
    if (quality == BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM) {
        /* The churn variant's shares variant: field 1 churning beside field 0 at 3. */
        const BTBHGPUSceneVolumeChurn churn = churn_at(0.3f, 2u);
        set_churn(&smoke, &churn);
        Grid churned;
        frame = draw(&smoke, &volumes, &share, &churned);
        assert(variant(&smoke) == 4u);
        picture_free(&frame);
        BTBHVolumeChurnUniforms block;
        btbh_volume_pack_churn(&churn, NULL, 0u, 0u, &block);
        const BTBHVolumeChurnRead churn_read = {&block, NULL, NULL, NULL};
        const FroxelCheck churn_check = grid_reference(&smoke, &churned, &churn_read, true, false);
        const FroxelCheck churn_control = grid_reference(&smoke, &churned, &churn_read, false, false);
        grid_free(&churned);
        /* (Shares of 1 there: the churn variant's frame.) */
        Grid churn_plain;
        Picture churn_picture = draw(&smoke, &volumes, NULL, &churn_plain);
        assert(variant(&smoke) == 2u);
        frame = draw(&smoke, &with_far, &ones, &far_grid);
        assert(variant(&smoke) == 4u);
        uint32_t churn_px[2] = {0u, 0u};
        picture_differences(&churn_picture, &frame, churn_px);
        const uint32_t churn_texels = grid_differences(&churn_plain, &far_grid);
        picture_free(&frame);
        picture_free(&churn_picture);
        grid_free(&far_grid);
        grid_free(&churn_plain);
        set_churn(&smoke, NULL);
        printf("lamp shares, MEDIUM churned (the churn and shares variant): %u froxels against the reference, %u "
               "outliers (worst %.2f), without the shares %u; shares of 1 there draw the churn variant's frame: %u "
               "px, %u HDR px, %u texels\n", churn_check.compared, churn_check.outliers, churn_check.worst,
            churn_control.outliers, churn_px[0], churn_px[1], churn_texels);
        assert(churn_check.outliers <= churn_check.compared / 1000u && churn_control.outliers > 500u);
        assert(churn_px[0] == 0u && churn_px[1] == 0u && churn_texels == 0u);
        /* The global medium's own cap: its shares variant. */
        BTBHGPUSceneVolumes capped = volumes;
        capped.flags |= BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
        capped.maximum_opacity = 0.4f;
        Grid capped_plain;
        Picture capped_picture = draw(&smoke, &capped, NULL, &capped_plain);
        assert(variant(&smoke) == 0u);
        Grid capped_shared;
        frame = draw(&smoke, &capped, &share, &capped_shared);
        assert(variant(&smoke) == 3u);
        picture_free(&frame);
        const FroxelCheck capped_check = grid_reference(&smoke, &capped_shared, NULL, true, true);
        const FroxelCheck capped_control = grid_reference(&smoke, &capped_shared, NULL, false, true);
        grid_free(&capped_shared);
        BTBHGPUSceneVolumes capped_far = with_far;
        capped_far.flags = capped.flags;
        capped_far.maximum_opacity = capped.maximum_opacity;
        frame = draw(&smoke, &capped_far, &ones, &far_grid);
        assert(variant(&smoke) == 3u);
        uint32_t capped_px[2] = {0u, 0u};
        picture_differences(&capped_picture, &frame, capped_px);
        const uint32_t capped_texels = grid_differences(&capped_plain, &far_grid);
        picture_free(&frame);
        picture_free(&capped_picture);
        grid_free(&far_grid);
        grid_free(&capped_plain);
        printf("lamp shares, MEDIUM with the global cap (its shares variant): %u froxels against the reference, %u "
               "outliers (worst %.2f), without the shares %u; shares of 1 there draw the global-cap frame: %u px, %u "
               "HDR px, %u texels\n", capped_check.compared, capped_check.outliers, capped_check.worst,
            capped_control.outliers, capped_px[0], capped_px[1], capped_texels);
        assert(capped_check.outliers <= capped_check.compared / 1000u && capped_control.outliers > 500u);
        assert(capped_px[0] == 0u && capped_px[1] == 0u && capped_texels == 0u);
    }
    picture_free(&plain);
    picture_free(&shared);
    grid_free(&plain_grid);
    grid_free(&shared_grid);
    lamps_on = false;
    close_window(&smoke);
}

/* ---- An anchored field's share (MEDIUM, no churn; review 1) ---- */

/* lamp_setting at MEDIUM with field 0 read on the anchor's surface (ALONG_VIEW, ANCHOR_LIFT, half a unit over the
   ridge) inside a rect over the far ridge, so the read point decides which froxels it fills. */
static BTBHGPUSceneVolumes anchored_setting(void) {
    BTBHGPUSceneVolumes volumes = lamp_setting(BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM);
    BTBHGPUSceneVolumeField *field = &volumes.fields[0];
    field->flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
    field->world_rect[0] = -3.0f;
    field->world_rect[1] = -12.0f;
    field->world_rect[2] = 3.0f;
    field->world_rect[3] = -5.0f;
    field->anchor_height = 0.5f;
    return volumes;
}

static void check_anchored_shares(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "BTBH volume shares smoke (anchored field)");
    lamps_on = true;
    BTBHGPUTexture *heightfield = heightfield_create(smoke.window, &ridge);
    const BTBHGPUSceneHeightLift anchor = anchor_of(heightfield);
    set_anchor(&smoke, &anchor);
    const BTBHGPUSceneVolumes volumes = anchored_setting();
    /* Without the shares the anchor variant; with field 0 at 3 the churn variant's shares variant (no churn). */
    Grid plain_grid;
    Picture plain = draw(&smoke, &volumes, NULL, &plain_grid);
    const uint32_t plain_variant = variant(&smoke);
    const BTBHGPUSceneVolumeLights share = lights_of(3.0f, 0.0f);
    Grid shared_grid;
    Picture shared = draw(&smoke, &volumes, &share, &shared_grid);
    const uint32_t shared_variant = variant(&smoke);
    const uint32_t lifted = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
    const BTBHVolumeFroxelUniforms *u = froxel_block(&smoke, NULL);
    assert((u->fields[0].info[1] & lifted) == lifted && u->fields[0].misc[3] == 3.0f);
    BTBHVolumeAnchorUniforms anchor_block;
    btbh_volume_pack_anchor(&anchor, heightfield->height_low, heightfield->height_high, &anchor_block);
    BTBHVolumeChurnUniforms still;
    btbh_volume_pack_churn(NULL, &anchor, COLUMNS, ROWS, &still);
    const BTBHVolumeChurnRead read = {&still, &anchor_block, terrain_texel, &ridge};
    const BTBHVolumeChurnRead level = {&still, NULL, NULL, NULL};
    const FroxelCheck against = grid_reference(&smoke, &shared_grid, &read, true, false);
    const FroxelCheck unanchored = grid_reference(&smoke, &shared_grid, &level, true, false);
    const FroxelCheck unshared = grid_reference(&smoke, &shared_grid, &read, false, false);
    uint32_t shared_px[2] = {0u, 0u};
    picture_differences(&plain, &shared, shared_px);
    /* Shares of 1 there (a half clearing outside every grid runs the variant): the anchor variant's frame. */
    BTBHGPUSceneVolume far_list[2] = {lamp_volume, far_clearing()};
    BTBHGPUSceneVolumes with_far = volumes;
    with_far.volumes = far_list;
    with_far.volume_count = 2u;
    const BTBHGPUSceneVolumeLights ones = lights_of(1.0f, 1.0f);
    Grid far_grid;
    Picture far_picture = draw(&smoke, &with_far, &ones, &far_grid);
    const uint32_t far_variant = variant(&smoke);
    uint32_t far_px[2] = {0u, 0u};
    picture_differences(&plain, &far_picture, far_px);
    const uint32_t far_texels = grid_differences(&plain_grid, &far_grid);
    printf("anchored field's share, MEDIUM: variant %u without the shares, %u with field 0 at 3; %u froxels against "
           "btbh_volume_froxel_churned with the anchor read and the shares, %u outliers (worst %.2f); without the "
           "anchor the reference misses %u, without the shares %u; %u px differ from the frame without the call; "
           "shares of 1 there (variant %u) draw the anchor variant's frame: %u px, %u HDR px, %u texels\n",
        plain_variant, shared_variant, against.compared, against.outliers, against.worst, unanchored.outliers,
        unshared.outliers, shared_px[0], far_variant, far_px[0], far_px[1], far_texels);
    assert(plain_variant == 1u && shared_variant == 4u && far_variant == 4u);
    assert(against.outliers <= against.compared / 1000u);
    /* The controls miss more than the pass may (the delta review). */
    assert(unanchored.outliers > against.compared / 1000u && unshared.outliers > against.compared / 1000u);
    assert(shared_px[0] > 500u);
    assert(far_px[0] == 0u && far_px[1] == 0u && far_texels == 0u);
    picture_free(&plain);
    picture_free(&shared);
    picture_free(&far_picture);
    grid_free(&plain_grid);
    grid_free(&shared_grid);
    grid_free(&far_grid);
    set_lights(&smoke, NULL);
    set_anchor(&smoke, NULL);
    btbh_gpu_texture_destroy(heightfield);
    lamps_on = false;
    close_window(&smoke);
}

/* ---- A clearing's share ---- */

#define CLEAR_DENSITY 0.6f

static BTBHGPUSceneVolume clear_list[2];

/* Field 0 an unlit slab everywhere; volume 0 a clearing (CLEARS, with CLEARS_SHARE at `share` when `bit`), volume 1 a
   noisy box clearing without the bit, its density 0.9 (ignored). */
static BTBHGPUSceneVolumes clear_setting(uint8_t quality, bool bit, float share) {
    BTBHGPUSceneVolumes volumes = volumes_base(quality);
    BTBHGPUSceneVolumeField *field = &volumes.fields[0];
    field->bottom = -3.0f;
    field->top = 4.0f;
    field->density = CLEAR_DENSITY;
    field->emission[0] = 0.8f;
    field->emission[1] = 0.8f;
    field->emission[2] = 0.8f;
    field->flags = BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT;
    BTBHGPUSceneVolume *core = &clear_list[0];
    memset(core, 0, sizeof(*core));
    core->center[1] = 0.5f;
    core->center[2] = -7.0f;
    core->axis_x[0] = 3.0f;
    core->axis_y[1] = 2.5f;
    core->axis_z[2] = 3.0f;
    core->edge_softness = 0.3f;
    core->density = share;
    core->flags = (uint8_t)(BTBH_GPU_SCENE_VOLUME_CLEARS | (bit ? BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE : 0u));
    BTBHGPUSceneVolume *box = &clear_list[1];
    memset(box, 0, sizeof(*box));
    box->shape = BTBH_GPU_SCENE_VOLUME_BOX;
    box->center[0] = -5.0f;
    box->center[2] = -12.0f;
    box->axis_x[0] = 1.5f;
    box->axis_y[1] = 1.5f;
    box->axis_z[2] = 1.5f;
    box->edge_softness = 0.2f;
    box->noise_strength = 0.4f;
    box->noise_frequency = 0.8f;
    box->density = 0.9f;
    box->flags = BTBH_GPU_SCENE_VOLUME_CLEARS;
    volumes.volumes = clear_list;
    volumes.volume_count = 2u;
    return volumes;
}

/* The mean extinction over the froxels whose centre lies in the clearing's core (r below 0.6), and their count. */
static double core_extinction(SmokeWindow *smoke, const Grid *grid, uint32_t *count) {
    const BTBHVolumeFroxelUniforms *u = froxel_block(smoke, NULL);
    double sum = 0.0;
    *count = 0u;
    for (uint32_t k = 0u; k < grid->size[2]; ++k) {
        for (uint32_t j = 0u; j < grid->size[1]; ++j) {
            for (uint32_t i = 0u; i < grid->size[0]; ++i) {
                float p[3];
                if (!btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, grid->size, u->depth,
                        (float)i + 0.5f, (float)j + 0.5f, (float)k + 0.5f, p)) {
                    continue;
                }
                const float q[3] = {p[0] / 3.0f, (p[1] - 0.5f) / 2.5f, (p[2] + 7.0f) / 3.0f};
                if (btbh_volume_dot3(q, q) < 0.36f) {
                    sum += half_at(grid->scatter, ((size_t)k * grid->size[1] + j) * grid->size[0] + i, 3u);
                    *count += 1u;
                }
            }
        }
    }
    return *count > 0u ? sum / (double)*count : 0.0;
}

static void check_clear_shares(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "BTBH volume shares smoke (clearings)");
    const uint8_t low = BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    /* At 0: the frame without the clearing (it is skipped and culled). */
    BTBHGPUSceneVolumes setting = clear_setting(low, true, 0.0f);
    Grid zero_grid;
    Picture zero = draw(&smoke, &setting, NULL, &zero_grid);
    const BTBHGPUSceneVolumeReport zero_report = report_of(&smoke);
    const uint32_t zero_variant = variant(&smoke);
    BTBHGPUSceneVolumes without = setting;
    without.volumes = &clear_list[1];
    without.volume_count = 1u;
    Grid none_grid;
    Picture none = draw(&smoke, &without, NULL, &none_grid);
    uint32_t zero_px[2] = {0u, 0u};
    picture_differences(&zero, &none, zero_px);
    /* At 1: CLEARS alone, to the byte; without the bit any density is CLEARS alone. */
    setting = clear_setting(low, true, 1.0f);
    Picture one = draw(&smoke, &setting, NULL, NULL);
    const uint32_t one_variant = variant(&smoke);
    setting = clear_setting(low, false, 0.0f);
    Grid whole_grid;
    Picture whole = draw(&smoke, &setting, NULL, &whole_grid);
    uint32_t one_px[2] = {0u, 0u};
    picture_differences(&one, &whole, one_px);
    uint32_t ignored_px[2] = {0u, 0u};
    setting = clear_setting(low, false, 0.5f);
    Picture ignored = draw(&smoke, &setting, NULL, NULL);
    const uint32_t ignored_variant = variant(&smoke);
    picture_differences(&ignored, &whole, ignored_px);
    printf("clearing shares, LOW: at 0 the frame without the clearing %u px, %u HDR px (variant %u; drawn %u, culled "
           "%u); at 1 CLEARS alone %u px, %u HDR px (variant %u); without the bit a density of 0.5 %u px, %u HDR px "
           "(variant %u)\n", zero_px[0], zero_px[1], zero_variant, zero_report.volumes_drawn,
        zero_report.volumes_culled, one_px[0], one_px[1], one_variant, ignored_px[0], ignored_px[1], ignored_variant);
    assert(zero_px[0] == 0u && zero_px[1] == 0u && zero_variant == 0u && zero_report.volumes_culled == 1u);
    assert(one_px[0] == 0u && one_px[1] == 0u && one_variant == 0u);
    assert(ignored_px[0] == 0u && ignored_px[1] == 0u && ignored_variant == 0u);
    /* CLEARS clearings alone inside the grid, the variant running (a half clearing outside every grid): the base
       pass's frame to the byte, a clearing without CLEARS_SHARE thinning by 1 * saturate(w) there (review 1). */
    BTBHGPUSceneVolume far_list[3] = {clear_list[0], clear_list[1], far_clearing()};
    BTBHGPUSceneVolumes far_setting = setting;
    far_setting.volumes = far_list;
    far_setting.volume_count = 3u;
    Grid far_grid;
    Picture far_picture = draw(&smoke, &far_setting, NULL, &far_grid);
    const uint32_t far_variant = variant(&smoke);
    const BTBHGPUSceneVolumeReport far_report = report_of(&smoke);
    uint32_t far_px[2] = {0u, 0u};
    picture_differences(&whole, &far_picture, far_px);
    const uint32_t far_texels = grid_differences(&whole_grid, &far_grid);
    picture_free(&far_picture);
    grid_free(&far_grid);
    printf("clearing shares, LOW: CLEARS alone in the shares variant (variant %u; drawn %u, culled %u) against the "
           "base pass: %u px, %u HDR px, %u texels\n", far_variant, far_report.volumes_drawn, far_report.volumes_culled,
        far_px[0], far_px[1], far_texels);
    assert(far_variant == 3u && far_report.volumes_drawn == 2u && far_report.volumes_culled == 1u);
    assert(far_px[0] == 0u && far_px[1] == 0u && far_texels == 0u);
    /* The shares between: every froxel against the reference, the core thinned by s, falling as s rises. */
    static const float shares[3] = {0.25f, 0.5f, 0.75f};
    uint32_t core_count = 0u;
    double cores[5];
    cores[0] = core_extinction(&smoke, &none_grid, &core_count);
    cores[4] = core_extinction(&smoke, &whole_grid, &core_count);
    for (uint32_t index = 0u; index < 3u; ++index) {
        setting = clear_setting(low, true, shares[index]);
        Grid grid;
        Picture frame = draw(&smoke, &setting, NULL, &grid);
        assert(variant(&smoke) == 3u);
        const BTBHVolumeRecord *records = NULL;
        const BTBHVolumeFroxelUniforms *u = froxel_block(&smoke, &records);
        uint32_t packed = 0u;
        for (uint32_t record = 0u; record < u->grid[3]; ++record) {
            const float density = records[u->controls[0] + record].center_density[3];
            packed += density == shares[index] || density == 1.0f ? 1u : 0u;
        }
        const FroxelCheck check = grid_reference(&smoke, &grid, NULL, true, false);
        const FroxelCheck control = grid_reference(&smoke, &grid, NULL, false, false);
        cores[index + 1u] = core_extinction(&smoke, &grid, &core_count);
        const double expected = btbh_volume_round_half(CLEAR_DENSITY * (1.0f - shares[index]));
        printf("clearing shares, LOW at %.2f: %u froxels against the reference, %u outliers (worst %.2f); the whole "
               "clearing misses %u; the core's extinction %.4f over %u froxels (expected %.4f); %u of %u records "
               "packed as their shares\n", (double)shares[index], check.compared, check.outliers, check.worst,
            control.outliers, cores[index + 1u], core_count, expected, packed, u->grid[3]);
        assert(check.outliers <= check.compared / 1000u && control.outliers > 100u);
        assert(core_count >= 20u && fabs(cores[index + 1u] - expected) <= 0.01 * CLEAR_DENSITY);
        assert(packed == u->grid[3] && u->grid[3] == 2u);
        picture_free(&frame);
        grid_free(&grid);
    }
    printf("clearing shares, LOW: the core's extinction at 0, 0.25, 0.5, 0.75 and 1: %.4f %.4f %.4f %.4f %.4f\n",
        cores[0], cores[1], cores[2], cores[3], cores[4]);
    for (uint32_t index = 0u; index < 4u; ++index) {
        assert(cores[index] > cores[index + 1u]);
    }
    /* MEDIUM, the clearings churning (the churn and shares variant). */
    setting = clear_setting(BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, true, 0.5f);
    clear_list[0].noise_strength = 0.5f;
    clear_list[0].noise_frequency = 0.7f;
    clear_list[0].flags |= BTBH_GPU_SCENE_VOLUME_CHURN;
    clear_list[1].flags |= BTBH_GPU_SCENE_VOLUME_CHURN;
    const BTBHGPUSceneVolumeChurn churn = churn_at(0.2f, 0u);
    set_churn(&smoke, &churn);
    Grid churned;
    Picture churned_picture = draw(&smoke, &setting, NULL, &churned);
    assert(variant(&smoke) == 4u);
    BTBHVolumeChurnUniforms block;
    btbh_volume_pack_churn(&churn, NULL, 0u, 0u, &block);
    const BTBHVolumeChurnRead churn_read = {&block, NULL, NULL, NULL};
    const FroxelCheck churn_check = grid_reference(&smoke, &churned, &churn_read, true, false);
    const FroxelCheck churn_control = grid_reference(&smoke, &churned, &churn_read, false, false);
    printf("clearing shares, MEDIUM churned at 0.5 (the churn and shares variant): %u froxels against the reference, "
           "%u outliers (worst %.2f); the whole clearing misses %u\n", churn_check.compared, churn_check.outliers,
        churn_check.worst, churn_control.outliers);
    /* The control misses more than the pass may (the delta review). */
    assert(churn_check.outliers <= churn_check.compared / 1000u);
    assert(churn_control.outliers > churn_check.compared / 1000u);
    set_churn(&smoke, NULL);
    picture_free(&churned_picture);
    grid_free(&churned);
    picture_free(&zero);
    picture_free(&none);
    picture_free(&one);
    picture_free(&whole);
    picture_free(&ignored);
    grid_free(&zero_grid);
    grid_free(&none_grid);
    grid_free(&whole_grid);
    close_window(&smoke);
}

/* ---- Refusals ---- */

static void refuse_lights(SmokeWindow *smoke, const BTBHGPUSceneVolumeLights *lights, const char *needle) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_volume_lights(smoke->window, lights, &report);
    if (result != BTBH_GPU_INVALID_ARGUMENT || report.result != BTBH_GPU_INVALID_ARGUMENT ||
        strstr(report.message, needle) == NULL) {
        fprintf(stderr, "expected a refusal naming \"%s\", got %d \"%s\"\n", needle, (int)result, report.message);
        assert(false);
    }
}

static void refuse_volumes(SmokeWindow *smoke, const BTBHGPUSceneVolumes *volumes, const char *needle) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_volumes(smoke->window, volumes, &report);
    if (result != BTBH_GPU_INVALID_ARGUMENT || strstr(report.message, needle) == NULL) {
        fprintf(stderr, "expected a refusal naming \"%s\", got %d \"%s\"\n", needle, (int)result, report.message);
        assert(false);
    }
}

static void check_refusals(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "BTBH volume shares smoke (refusals)");
    lamps_on = true;
    const BTBHGPUSceneVolumes volumes = lamp_setting(BTBH_GPU_SCENE_VOLUME_QUALITY_LOW);
    const BTBHGPUSceneVolumeLights share = lights_of(3.0f, 0.0f);
    Picture reference = draw(&smoke, &volumes, &share, NULL);
    assert(variant(&smoke) == 3u);
    uint32_t refused = 0u;
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volume_lights(NULL, &share, &report) == BTBH_GPU_INVALID_ARGUMENT &&
        report.result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, "NULL") != NULL);
    assert(btbh_gpu_window_scene_set_volume_lights(NULL, NULL, NULL) == BTBH_GPU_INVALID_ARGUMENT);
    refused += 2u;
    /* (Since review 1 also a share above 65504, a half float's largest: a finite FLT_MAX overflowed the scattering.) */
    const float bad[6] = {NAN, INFINITY, -INFINITY, -0.25f, nextafterf(65504.0f, INFINITY), FLT_MAX};
    static const char *const bad_names[6] = {"not finite", "not finite", "not finite", "below 0", "above 65504",
        "above 65504"};
    for (uint32_t index = 0u; index < 2u; ++index) {
        for (uint32_t which = 0u; which < 6u; ++which) {
            BTBHGPUSceneVolumeLights wrong = share;
            wrong.field_local_light_scale[index] = bad[which];
            char needle[64];
            (void)snprintf(needle, sizeof(needle), "field_local_light_scale[%u] is %s", index, bad_names[which]);
            refuse_lights(&smoke, &wrong, needle);
            refused += 1u;
        }
    }
    for (uint32_t index = 0u; index < 6u; ++index) {
        BTBHGPUSceneVolumeLights wrong = share;
        wrong.reserved[index] = 1u;
        char needle[64];
        (void)snprintf(needle, sizeof(needle), "reserved[%u] is not 0", index);
        refuse_lights(&smoke, &wrong, needle);
        refused += 1u;
    }
    /* The new bits: volume bit 6 without CLEARS, with it a density above 1, volume bit 7, volumes bit 2 (on the
       setting's NO_TEMPORAL, and with bits 5 and 6: since 0.34.0 bit 6 is PREWARM_SHARES, since 0.51.0 bit 7
       THIN_LAYERS). */
    BTBHGPUSceneVolumes wrong = clear_setting(BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true, 0.5f);
    clear_list[0].flags = BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE;
    refuse_volumes(&smoke, &wrong, "Volume 0: flags has CLEARS_SHARE without CLEARS");
    clear_list[0].flags = BTBH_GPU_SCENE_VOLUME_CLEARS | BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE;
    clear_list[0].density = 1.5f;
    refuse_volumes(&smoke, &wrong, "Volume 0: density is above 1 with CLEARS_SHARE");
    /* (At 0 it isn't counted, but CLEARS checks its axes whatever its density: review 1.) */
    clear_list[0].density = 0.0f;
    clear_list[0].axis_y[1] = 0.0f;
    refuse_volumes(&smoke, &wrong, "Volume 0: its half-axes don't span space");
    clear_list[0].axis_y[1] = 2.5f;
    clear_list[0].density = 0.5f;
    clear_list[1].flags = 0x80u | BTBH_GPU_SCENE_VOLUME_CLEARS;
    refuse_volumes(&smoke, &wrong, "Volume 1: flags has an unknown bit");
    clear_list[1].flags = BTBH_GPU_SCENE_VOLUME_CLEARS;
    BTBHGPUSceneVolumes flags = wrong;
    flags.flags |= 0x04u;
    refuse_volumes(&smoke, &flags, "Volumes: flags has an unknown bit");
    flags.flags = BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS | BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES | 0x04u;
    refuse_volumes(&smoke, &flags, "Volumes: flags has an unknown bit");
    refused += 6u;
    /* (Each kept the shares and the setting it had: the same frame.) */
    const Shot shot = {&shaders, 0u, 0u};
    Picture frame = shoot(&smoke, &shot);
    uint32_t kept[2] = {0u, 0u};
    picture_differences(&reference, &frame, kept);
    assert(kept[0] == 0u && kept[1] == 0u && variant(&smoke) == 3u);
    picture_free(&frame);
    picture_free(&reference);
    /* Taken: shares of 65504, bit 5 at every quality (since 0.34.0 bit 6 too, alone and with bit 5), CLEARS_SHARE
       with CHURN and at 0 and 1. */
    const BTBHGPUSceneVolumeLights largest = lights_of(65504.0f, 65504.0f);
    set_lights(&smoke, &largest);
    for (uint8_t quality = 0u; quality < (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_COUNT; ++quality) {
        BTBHGPUSceneVolumes right = plain_slab(quality, true);
        set_volumes(&smoke, &right);
        right.flags |= BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES;
        set_volumes(&smoke, &right);
        right.flags &= (uint8_t)~BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS;
        set_volumes(&smoke, &right);
    }
    BTBHGPUSceneVolumes right = clear_setting(BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true, 0.0f);
    clear_list[0].flags |= BTBH_GPU_SCENE_VOLUME_CHURN;
    set_volumes(&smoke, &right);
    clear_list[0].density = 1.0f;
    set_volumes(&smoke, &right);
    set_lights(&smoke, NULL);
    set_volumes(&smoke, NULL);
    lamps_on = false;
    close_window(&smoke);
    printf("refusals: %u (a NULL window, each share NaN, infinite, negative or above 65504, each reserved word; "
           "volume bit 6 without CLEARS, a share above 1, a CLEARS_SHARE clearing at 0 whose half-axes don't span "
           "space, volume bit 7, volumes bit 7 twice, the second with bits 5 and 6), the shares and the setting kept "
           "(%u px); shares of 65504, ANALYTIC_SLABS and PREWARM_SHARES at every quality, CLEARS_SHARE with CHURN, at "
           "0 and at 1, taken\n", refused, kept[0]);
    assert(refused == 26u);
}

/* ---- Prewarm ---- */

/* The lazy creation log's entries of the volumes since the last call; *named those naming `needle`. */
static uint32_t volume_entries(BTBHGPUWindow *window, const char *needle, uint32_t *named, bool print) {
    BTBHGPULazyCreationEntry entries[64];
    uint32_t found = 0u;
    *named = 0u;
    for (;;) {
        uint32_t count = 0u;
        assert(btbh_gpu_window_lazy_creation_report(window, entries, 64u, &count) == BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            if (strstr(entries[index].name, "volume") != NULL) {
                found += 1u;
                *named += strstr(entries[index].name, needle) != NULL ? 1u : 0u;
                if (print) {
                    printf("  made: %s\n", entries[index].name);
                }
            }
        }
        if (count < 64u) {
            break;
        }
    }
    return found;
}

static void check_prewarm(BTBHGPUDevice *device) {
    static const char *const names[6] = {"LOW", "MEDIUM", "MEDIUM with the global cap", "MEDIUM churned",
        "MEDIUM, an anchored field at 3", "ANALYTIC, an anchored slab"};
    static const char *const needles[6] = {"froxel_shares", "froxel_shares", "global_cap_shares",
        "anchor_churn_shares", "anchor_churn_shares", "analytic_anchor_churn"};
    static const uint32_t variants[6] = {3u, 3u, 3u, 4u, 4u, 2u};
    for (uint32_t which = 0u; which < 6u; ++which) {
        for (uint32_t prewarmed = 0u; prewarmed < 2u; ++prewarmed) {
            SmokeWindow smoke = open_window(device, "BTBH volume shares smoke (prewarm)");
            lamps_on = true;
            const bool anchored = which == 4u;
            const bool analytic = which == 5u;
            BTBHGPUTexture *heightfield = NULL;
            BTBHGPUSceneVolumes volumes;
            if (anchored || analytic) {
                heightfield = heightfield_create(smoke.window, &ridge);
                const BTBHGPUSceneHeightLift anchor = anchor_of(heightfield);
                set_anchor(&smoke, &anchor);
            }
            if (analytic) {
                volumes = ridge_slab(true);
            } else if (anchored) {
                /* (Review 1: the anchor and an anchored field at share 3, no churn.) */
                volumes = anchored_setting();
                const BTBHGPUSceneVolumeLights share = lights_of(3.0f, 0.0f);
                set_lights(&smoke, &share);
            } else {
                volumes = clear_setting(which == 0u ? BTBH_GPU_SCENE_VOLUME_QUALITY_LOW
                                                    : BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, true, 0.5f);
                volumes.fields[0].flags = 0u;
                volumes.fields[0].albedo[0] = 0.7f;
                volumes.fields[0].albedo[1] = 0.7f;
                volumes.fields[0].albedo[2] = 0.7f;
                if (which == 2u) {
                    volumes.flags |= BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
                    volumes.maximum_opacity = 0.4f;
                    volumes.global_density = 0.03f;
                }
                if (which == 3u) {
                    volumes.fields[0].noise_strength = 0.4f;
                    const BTBHGPUSceneVolumeChurn churn = churn_at(0.0f, 1u);
                    set_churn(&smoke, &churn);
                }
                const BTBHGPUSceneVolumeLights share = lights_of(2.0f, 0.0f);
                set_lights(&smoke, &share);
            }
            set_volumes(&smoke, &volumes);
            btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
            const BTBHGPUSceneLighting lighting = lighting_plain();
            const BTBHGPUScenePost post = post_plain();
            const BTBHGPUSceneGeometryBatch batch = mesh_batch(smoke.ground, 0u);
            const ShaderSet *set = &shaders;
            BTBHGPUSceneReport report;
            memset(&report, 0, sizeof(report));
            if (prewarmed == 1u) {
                BTBHGPUResult result = btbh_gpu_window_scene_prewarm(smoke.window, set->paths[0], set->paths[1],
                    set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7],
                    set->paths[8], set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, &lighting, &post,
                    &batch, 1u, &report);
                assert(result == BTBH_GPU_OK);
                BTBHGPUSceneView views[2];
                views_fill(views);
                result = btbh_gpu_window_scene_prewarm_views(smoke.window, set->paths[0], set->paths[1],
                    set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7],
                    set->paths[8], set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, views, 2u,
                    &lighting, &post, &batch, 1u, &report);
                assert(result == BTBH_GPU_OK);
            }
            uint32_t named = 0u;
            (void)volume_entries(smoke.window, needles[which], &named, false);
            Shot shot = {&shaders, 0u, 0u};
            Picture frame = shoot(&smoke, &shot);
            assert(variant(&smoke) == variants[which]);
            picture_free(&frame);
            shot.views = 2u;
            frame = shoot(&smoke, &shot);
            picture_free(&frame);
            const uint32_t made = volume_entries(smoke.window, needles[which], &named, prewarmed == 0u);
            printf("prewarm, %s, %s: the first frames (one view, two) made %u things of the volumes', %u of them "
                   "naming %s\n", names[which], prewarmed == 1u ? "prewarmed" : "not prewarmed", made, named,
                needles[which]);
            if (prewarmed == 1u) {
                assert(made == 0u);
            } else {
                assert(named >= 1u);
            }
            btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
            set_churn(&smoke, NULL);
            set_lights(&smoke, NULL);
            set_anchor(&smoke, NULL);
            if (heightfield != NULL) {
                btbh_gpu_texture_destroy(heightfield);
            }
            lamps_on = false;
            close_window(&smoke);
        }
    }
}

/* ---- Prewarming the shares twin (0.34.0, RFC 0030 phase 1b: BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES) ---- */

/* Both prewarms, as check_prewarm runs them (one view, then two) with the shader set `set`; the GPU objects they made
   added in *created. The first failure's result, its report in *report. */
static BTBHGPUResult prewarm_both(SmokeWindow *smoke, const ShaderSet *set, uint32_t *created,
    BTBHGPUSceneReport *report) {
    const BTBHGPUSceneLighting lighting = lighting_plain();
    const BTBHGPUScenePost post = post_plain();
    const BTBHGPUSceneGeometryBatch batch = mesh_batch(smoke->ground, 0u);
    memset(report, 0, sizeof(*report));
    BTBHGPUResult result = btbh_gpu_window_scene_prewarm(smoke->window, set->paths[0], set->paths[1], set->paths[2],
        set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
        set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, &lighting, &post, &batch, 1u, report);
    *created += report->prewarm_created_count;
    if (result != BTBH_GPU_OK) {
        return result;
    }
    BTBHGPUSceneView views[2];
    views_fill(views);
    memset(report, 0, sizeof(*report));
    result = btbh_gpu_window_scene_prewarm_views(smoke->window, set->paths[0], set->paths[1], set->paths[2],
        set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
        set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, views, 2u, &lighting, &post, &batch, 1u, report);
    *created += report->prewarm_created_count;
    return result;
}

/* The seven settings whose froxel variant takes a shares twin, each in the state without the shares (the ordinary
   frame) and with them: */
typedef struct TwinCase {
    const char *name;
    uint8_t quality;
    uint32_t variants[2];        /* btbh_gpu_window_scene_volume_variant without the shares, with them */
    const char *needles[2];      /* the froxel variant's file without the shares, with them */
} TwinCase;

#define TWIN_CASES 7u

static const TwinCase twin_cases[TWIN_CASES] = {
    {"plain (LOW, a clearing's share)", BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, {0u, 3u},
        {"production_volume_froxel.comp", "production_volume_froxel_shares.comp"}},
    {"the global cap (MEDIUM, a field's share)", BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, {0u, 3u},
        {"production_volume_froxel_global_cap.comp", "production_volume_froxel_global_cap_shares.comp"}},
    {"churned (MEDIUM, a clearing's share)", BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, {2u, 4u},
        {"production_volume_froxel_anchor_churn.comp", "production_volume_froxel_anchor_churn_shares.comp"}},
    {"anchored (MEDIUM, a clearing's share)", BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, {1u, 4u},
        {"production_volume_froxel_anchor.comp", "production_volume_froxel_anchor_churn_shares.comp"}},
    {"an anchored field's share (MEDIUM)", BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, {1u, 4u},
        {"production_volume_froxel_anchor.comp", "production_volume_froxel_anchor_churn_shares.comp"}},
    {"the global cap churned (MEDIUM, a clearing's share)", BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, {2u, 4u},
        {"production_volume_froxel_global_cap_anchor_churn.comp",
            "production_volume_froxel_global_cap_anchor_churn_shares.comp"}},
    {"the global cap anchored (MEDIUM, a clearing's share)", BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, {1u, 4u},
        {"production_volume_froxel_global_cap_anchor.comp",
            "production_volume_froxel_global_cap_anchor_churn_shares.comp"}},
};

/* Which cases churn (the field's noise, with a churn set), take the anchor, take the global medium's own cap. */
static bool twin_churned(uint32_t which) {
    return which == 2u || which == 5u;
}

static bool twin_anchored(uint32_t which) {
    return which == 3u || which == 4u || which == 6u;
}

static bool twin_capped(uint32_t which) {
    return which == 1u || which >= 5u;
}

static BTBHGPUSceneVolume twin_list[2];

/* Case `which`'s setting with the shares (`shared`) or without, with PREWARM_SHARES when `flagged`, and the light
   shares it takes in *lights (NULL: none). The shares are a clearing's (at 0.5, 1 without: counted either way, so only
   its share changes) or a lit field's (2 or 3, the call cleared without). The churn, the anchor and the cap are the
   setting's, the same in both states (the churn and the anchor set by twin_open). */
static BTBHGPUSceneVolumes twin_setting(uint32_t which, bool shared, bool flagged,
    const BTBHGPUSceneVolumeLights **lights) {
    static BTBHGPUSceneVolumeLights share;
    BTBHGPUSceneVolumes volumes;
    *lights = NULL;
    if (!twin_anchored(which)) {
        volumes = clear_setting(twin_cases[which].quality, true, which == 1u || !shared ? 1.0f : 0.5f);
        volumes.fields[0].flags = 0u;
        volumes.fields[0].albedo[0] = 0.7f;
        volumes.fields[0].albedo[1] = 0.7f;
        volumes.fields[0].albedo[2] = 0.7f;
        if (which == 1u && shared) {
            share = lights_of(2.0f, 0.0f);
            *lights = &share;
        }
        if (twin_churned(which)) {
            volumes.fields[0].noise_strength = 0.4f;
        }
    } else {
        volumes = anchored_setting();
        if (which != 4u) {
            /* (A half clearing over the anchored field, in view: far_clearing's, moved in.) */
            twin_list[0] = lamp_volume;
            twin_list[1] = far_clearing();
            twin_list[1].center[0] = 0.0f;
            twin_list[1].center[1] = 0.5f;
            twin_list[1].center[2] = -8.0f;
            twin_list[1].axis_x[0] = 2.5f;
            twin_list[1].density = shared ? 0.5f : 1.0f;
            volumes.volumes = twin_list;
            volumes.volume_count = 2u;
        } else if (shared) {
            share = lights_of(3.0f, 0.0f);
            *lights = &share;
        }
    }
    if (twin_capped(which)) {
        volumes.flags |= BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
        volumes.maximum_opacity = 0.4f;
        volumes.global_density = 0.03f;
    }
    if (flagged) {
        volumes.flags |= BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES;
    }
    return volumes;
}

/* A window for case `which`: lamps on, its churn or anchor set; *heightfield the anchor's. */
static SmokeWindow twin_open(BTBHGPUDevice *device, uint32_t which, BTBHGPUTexture **heightfield) {
    SmokeWindow smoke = open_window(device, "BTBH volume shares smoke (prewarm, the shares twin)");
    lamps_on = true;
    *heightfield = NULL;
    if (twin_churned(which)) {
        const BTBHGPUSceneVolumeChurn churn = churn_at(0.3f, 1u);
        set_churn(&smoke, &churn);
    }
    if (twin_anchored(which)) {
        *heightfield = heightfield_create(smoke.window, &ridge);
        const BTBHGPUSceneHeightLift anchor = anchor_of(*heightfield);
        set_anchor(&smoke, &anchor);
    }
    return smoke;
}

static void twin_close(SmokeWindow *smoke, BTBHGPUTexture *heightfield) {
    set_churn(smoke, NULL);
    set_lights(smoke, NULL);
    set_anchor(smoke, NULL);
    set_volumes(smoke, NULL);
    if (heightfield != NULL) {
        btbh_gpu_texture_destroy(heightfield);
    }
    lamps_on = false;
    close_window(smoke);
}

/* Sets case `which`'s state (shares or not) on the window. */
static void twin_state(SmokeWindow *smoke, uint32_t which, bool shared, bool flagged) {
    const BTBHGPUSceneVolumeLights *lights = NULL;
    const BTBHGPUSceneVolumes volumes = twin_setting(which, shared, flagged, &lights);
    set_volumes(smoke, &volumes);
    set_lights(smoke, lights);
}

/* One window's run: prewarmed in one state (`reverse`: with the shares), then a frame in that state, then frames (one
   view, two) in the other. */
typedef struct TwinRun {
    uint32_t created;            /* the prewarms' prewarm_created_count */
    uint32_t made[2];            /* the volumes' things the frames made: the prewarmed state's frame, the other's */
    uint32_t named;              /* of made[1], those naming the other state's froxel variant */
    uint32_t variants[2];
    Picture pictures[2];         /* each state's one-view frame */
    Grid grids[2];
    BTBHVolumeFroxelUniforms blocks[2];
} TwinRun;

static TwinRun twin_run(BTBHGPUDevice *device, uint32_t which, bool flagged, bool reverse) {
    TwinRun run;
    memset(&run, 0, sizeof(run));
    BTBHGPUTexture *heightfield = NULL;
    SmokeWindow smoke = twin_open(device, which, &heightfield);
    twin_state(&smoke, which, reverse, flagged);
    btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = prewarm_both(&smoke, &shaders, &run.created, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "prewarm: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    uint32_t named = 0u;
    (void)volume_entries(smoke.window, "volume", &named, false);
    for (uint32_t state = 0u; state < 2u; ++state) {
        const bool shared = state == 0u ? reverse : !reverse;
        twin_state(&smoke, which, shared, flagged);
        Shot shot = {&shaders, 0u, 0u};
        run.pictures[state] = shoot(&smoke, &shot);
        run.grids[state] = grid_read(&smoke);
        run.blocks[state] = *froxel_block(&smoke, NULL);
        run.variants[state] = variant(&smoke);
        if (state == 1u) {
            shot.views = 2u;
            Picture both = shoot(&smoke, &shot);
            picture_free(&both);
        }
        run.made[state] = volume_entries(smoke.window, twin_cases[which].needles[shared ? 1u : 0u], &named,
            !flagged && state == 1u);
        if (state == 1u) {
            run.named = named;
        }
    }
    btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
    twin_close(&smoke, heightfield);
    return run;
}

static void twin_free(TwinRun *run) {
    for (uint32_t state = 0u; state < 2u; ++state) {
        picture_free(&run->pictures[state]);
        grid_free(&run->grids[state]);
    }
}

/* The window's lazy creation log since its last report, the slow calls aside (their timing varies): how many entries,
   how many of them pipelines, how many naming `needle` (NULL: none), and all their names (at most LAZY_NAMES,
   asserted, so a comparison by name sees every entry); the first entry's sequence and the gaps in the sequence (the
   window's log drops its oldest past BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY, the slow calls counted). */
#define LAZY_NAMES 128u

typedef struct LazyLog {
    uint32_t count;
    uint32_t pipelines;
    uint32_t named;
    uint32_t gaps;
    uint64_t first;
    char names[LAZY_NAMES][BTBH_GPU_LAZY_CREATION_NAME_CAPACITY];
} LazyLog;

static void lazy_log(BTBHGPUWindow *window, const char *needle, LazyLog *log) {
    memset(log, 0, sizeof(*log));
    BTBHGPULazyCreationEntry entries[64];
    bool any = false;
    uint64_t next = 0u;
    for (;;) {
        uint32_t count = 0u;
        assert(btbh_gpu_window_lazy_creation_report(window, entries, 64u, &count) == BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            const BTBHGPULazyCreationEntry *entry = &entries[index];
            if (!any) {
                log->first = entry->sequence;
                any = true;
            } else if (entry->sequence != next) {
                log->gaps += 1u;
            }
            next = entry->sequence + 1u;
            if (entry->kind == BTBH_GPU_LAZY_CREATION_SLOW_CALL) {
                continue;
            }
            assert(log->count < LAZY_NAMES);
            memcpy(log->names[log->count], entry->name, sizeof(entry->name));
            log->count += 1u;
            log->pipelines += entry->kind == BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE ||
                entry->kind == BTBH_GPU_LAZY_CREATION_COMPUTE_PIPELINE ? 1u : 0u;
            log->named += needle != NULL && strstr(entry->name, needle) != NULL ? 1u : 0u;
        }
        if (count < 64u) {
            break;
        }
    }
}

/* Whether two logs hold the same entries, by name, in the same order. */
static bool lazy_logs_equal(const LazyLog *a, const LazyLog *b) {
    if (a->count != b->count || a->pipelines != b->pipelines) {
        return false;
    }
    for (uint32_t index = 0u; index < a->count; ++index) {
        if (strcmp(a->names[index], b->names[index]) != 0) {
            return false;
        }
    }
    return true;
}

/* Both prewarms (one view, then two) each whatever the other's result: results[0] and [1], reports[0] and [1], the
   GPU objects they made added in *created. */
static void prewarm_each(SmokeWindow *smoke, const ShaderSet *set, uint32_t *created, BTBHGPUResult results[2],
    BTBHGPUSceneReport reports[2]) {
    const BTBHGPUSceneLighting lighting = lighting_plain();
    const BTBHGPUScenePost post = post_plain();
    const BTBHGPUSceneGeometryBatch batch = mesh_batch(smoke->ground, 0u);
    memset(reports, 0, 2u * sizeof(BTBHGPUSceneReport));
    results[0] = btbh_gpu_window_scene_prewarm(smoke->window, set->paths[0], set->paths[1], set->paths[2],
        set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
        set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, &lighting, &post, &batch, 1u, &reports[0]);
    *created += reports[0].prewarm_created_count;
    BTBHGPUSceneView views[2];
    views_fill(views);
    results[1] = btbh_gpu_window_scene_prewarm_views(smoke->window, set->paths[0], set->paths[1], set->paths[2],
        set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
        set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, views, 2u, &lighting, &post, &batch, 1u, &reports[1]);
    *created += reports[1].prewarm_created_count;
}

/* For each case and each way round (the ordinary setting prewarmed, then frames with the shares; the shares' setting
   prewarmed, then frames without), a window with PREWARM_SHARES against one without (0.33.0's prewarm):
   - with the bit the frames of the other state make nothing; without it they make the other variant, named (the
     control);
   - the bit's prewarm makes exactly one GPU object more (the twin's compute pipeline);
   - every frame is the frame without the bit to the byte (the output, the HDR picture, the grid and the froxel block),
     and the two states' frames differ (so the comparison sees the shares). */
static void check_prewarm_shares(BTBHGPUDevice *device) {
    for (uint32_t which = 0u; which < TWIN_CASES; ++which) {
        for (uint32_t way = 0u; way < 2u; ++way) {
            const bool reverse = way == 1u;
            TwinRun runs[2];
            runs[0] = twin_run(device, which, false, reverse);
            runs[1] = twin_run(device, which, true, reverse);
            const TwinRun *plain = &runs[0];
            const TwinRun *flagged = &runs[1];
            uint32_t px[2][2] = {{0u, 0u}, {0u, 0u}};
            uint32_t texels[2] = {0u, 0u};
            bool blocks_equal = true;
            for (uint32_t state = 0u; state < 2u; ++state) {
                picture_differences(&plain->pictures[state], &flagged->pictures[state], px[state]);
                texels[state] = grid_differences(&plain->grids[state], &flagged->grids[state]);
                blocks_equal = blocks_equal &&
                    memcmp(&plain->blocks[state], &flagged->blocks[state], sizeof(plain->blocks[state])) == 0;
            }
            uint32_t states_px[2] = {0u, 0u};
            picture_differences(&flagged->pictures[0], &flagged->pictures[1], states_px);
            const uint32_t states_texels = grid_differences(&flagged->grids[0], &flagged->grids[1]);
            const uint32_t first = reverse ? 1u : 0u;
            printf("prewarm with PREWARM_SHARES, %s, %s: variants %u then %u; the prewarms made %u objects with the "
                   "bit, %u without; the %s frame made %u and %u; the %s frames (one view, two) made %u with the bit, "
                   "%u without (%u naming %s); against the frames without the bit %u px, %u HDR px, %u texels (%s), "
                   "%u px, %u HDR px, %u texels (%s), blocks %s; the two states differ by %u px, %u texels\n",
                twin_cases[which].name, reverse ? "the shares' setting prewarmed" : "the ordinary setting prewarmed",
                flagged->variants[0], flagged->variants[1], flagged->created, plain->created,
                reverse ? "shares'" : "ordinary", flagged->made[0], plain->made[0],
                reverse ? "ordinary" : "shares'", flagged->made[1], plain->made[1], plain->named,
                twin_cases[which].needles[reverse ? 0u : 1u], px[first][0], px[first][1], texels[first],
                reverse ? "shares" : "ordinary", px[1u - first][0], px[1u - first][1], texels[1u - first],
                reverse ? "ordinary" : "shares", blocks_equal ? "equal" : "DIFFER", states_px[0], states_texels);
            for (uint32_t index = 0u; index < 2u; ++index) {
                const TwinRun *run = &runs[index];
                assert(run->variants[0] == twin_cases[which].variants[reverse ? 1u : 0u]);
                assert(run->variants[1] == twin_cases[which].variants[reverse ? 0u : 1u]);
                /* (The prewarmed state's own frame makes nothing, with the bit or without.) */
                assert(run->made[0] == 0u);
            }
            assert(flagged->made[1] == 0u);
            assert(plain->made[1] >= 1u && plain->named >= 1u);
            assert(flagged->created == plain->created + 1u);
            assert(px[0][0] == 0u && px[0][1] == 0u && texels[0] == 0u);
            assert(px[1][0] == 0u && px[1][1] == 0u && texels[1] == 0u);
            assert(blocks_equal);
            assert(states_px[0] > 0u && states_texels > 0u);
            twin_free(&runs[0]);
            twin_free(&runs[1]);
        }
    }
}

/* Where the shares can't run, the bit makes nothing: at QUALITY_ANALYTIC asked, and on the DEVICE fallback (a setting
   asking for LOW). Plain's setting with ANALYTIC_SLABS (so the slab draws there): with the bit and without, the
   prewarms make as many objects, the frames with a clearing's and a field's share make nothing and are the frames
   without the bit to the byte. The control: the same setting at LOW on a device with storage makes one more with the
   bit. */
static void check_prewarm_shares_quiet(BTBHGPUDevice *device) {
    static const char *const names[3] = {"LOW (the control)", "ANALYTIC asked", "the DEVICE fallback"};
    for (uint32_t mode = 0u; mode < 3u; ++mode) {
        if (mode == 2u) {
            (void)SDL_setenv_unsafe("BTBH_DEBUG_VOLUMES_NO_STORAGE", "1", 1);
        }
        const uint8_t quality = mode == 1u ? BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC : BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
        uint32_t created[2] = {0u, 0u};
        uint32_t made[2] = {0u, 0u};
        uint32_t reported[2] = {0u, 0u};
        Picture pictures[2][2];
        for (uint32_t flagged = 0u; flagged < 2u; ++flagged) {
            BTBHGPUTexture *heightfield = NULL;
            SmokeWindow smoke = twin_open(device, 0u, &heightfield);
            const BTBHGPUSceneVolumeLights *lights = NULL;
            BTBHGPUSceneVolumes volumes = twin_setting(0u, false, flagged == 1u, &lights);
            volumes.quality = quality;
            volumes.flags |= BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS;
            set_volumes(&smoke, &volumes);
            btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
            BTBHGPUSceneReport report;
            assert(prewarm_both(&smoke, &shaders, &created[flagged], &report) == BTBH_GPU_OK);
            uint32_t named = 0u;
            (void)volume_entries(smoke.window, "volume", &named, false);
            Shot shot = {&shaders, 0u, 0u};
            pictures[flagged][0] = shoot(&smoke, &shot);
            made[flagged] += volume_entries(smoke.window, "froxel", &named, false);
            /* The shares: the clearing at 0.5 and field 0 at 2. */
            clear_list[0].density = 0.5f;
            set_volumes(&smoke, &volumes);
            const BTBHGPUSceneVolumeLights share = lights_of(2.0f, 0.0f);
            set_lights(&smoke, &share);
            pictures[flagged][1] = shoot(&smoke, &shot);
            reported[flagged] = report_of(&smoke).quality;
            shot.views = 2u;
            Picture both = shoot(&smoke, &shot);
            picture_free(&both);
            made[flagged] += volume_entries(smoke.window, "volume", &named, true);
            /* (The setting runs the shares at the quality it asks for, but on the fallback, and only there.) */
            assert(variant(&smoke) == (mode == 0u ? 3u : 0u) &&
                btbh_volume_shares_runs(&volumes, &share, volumes.quality) == (mode != 1u));
            btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
            twin_close(&smoke, heightfield);
        }
        if (mode == 2u) {
            (void)SDL_unsetenv_unsafe("BTBH_DEBUG_VOLUMES_NO_STORAGE");
        }
        uint32_t px[2][2] = {{0u, 0u}, {0u, 0u}};
        picture_differences(&pictures[0][0], &pictures[1][0], px[0]);
        picture_differences(&pictures[0][1], &pictures[1][1], px[1]);
        printf("prewarm with PREWARM_SHARES, %s: the prewarms made %u objects with the bit, %u without; frames at "
               "quality %u; the frames with the shares made %u with the bit, %u without; against the frames without "
               "the bit %u px, %u HDR px (ordinary) and %u px, %u HDR px (the shares)\n", names[mode], created[1],
            created[0], reported[1], made[1], made[0], px[0][0], px[0][1], px[1][0], px[1][1]);
        if (mode == 0u) {
            assert(created[1] == created[0] + 1u && made[1] == 0u && made[0] >= 1u);
            assert(reported[0] == BTBH_GPU_SCENE_VOLUME_QUALITY_LOW &&
                reported[1] == BTBH_GPU_SCENE_VOLUME_QUALITY_LOW);
        } else {
            assert(created[1] == created[0] && made[1] == 0u && made[0] == 0u);
            assert(reported[0] == BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC &&
                reported[1] == BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC);
        }
        assert(px[0][0] == 0u && px[0][1] == 0u && px[1][0] == 0u && px[1][1] == 0u);
        for (uint32_t flagged = 0u; flagged < 2u; ++flagged) {
            picture_free(&pictures[flagged][0]);
            picture_free(&pictures[flagged][1]);
        }
    }
}

/* Only btbh_gpu_window_scene_prewarm_views (two views), no prewarm of one view: plain's setting and the global cap
   anchored, the ordinary setting prewarmed, then frames of two views without the shares and with them. With the bit
   they make no pipeline; without it the frame with the shares makes the twin, named (the control). */
static void check_prewarm_shares_views_only(BTBHGPUDevice *device) {
    static const uint32_t cases[2] = {0u, 6u};
    for (uint32_t index = 0u; index < 2u; ++index) {
        const uint32_t which = cases[index];
        uint32_t pipelines[2] = {0u, 0u};
        uint32_t named[2] = {0u, 0u};
        uint32_t created[2] = {0u, 0u};
        for (uint32_t flagged = 0u; flagged < 2u; ++flagged) {
            BTBHGPUTexture *heightfield = NULL;
            SmokeWindow smoke = twin_open(device, which, &heightfield);
            twin_state(&smoke, which, false, flagged == 1u);
            btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
            const BTBHGPUSceneLighting lighting = lighting_plain();
            const BTBHGPUScenePost post = post_plain();
            const BTBHGPUSceneGeometryBatch batch = mesh_batch(smoke.ground, 0u);
            BTBHGPUSceneView views[2];
            views_fill(views);
            BTBHGPUSceneReport report;
            memset(&report, 0, sizeof(report));
            const ShaderSet *set = &shaders;
            const BTBHGPUResult result = btbh_gpu_window_scene_prewarm_views(smoke.window, set->paths[0],
                set->paths[1], set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6],
                set->paths[7], set->paths[8], set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, views,
                2u, &lighting, &post, &batch, 1u, &report);
            assert(result == BTBH_GPU_OK);
            created[flagged] = report.prewarm_created_count;
            static LazyLog log;
            lazy_log(smoke.window, NULL, &log);
            const Shot shot = {&shaders, 2u, 0u};
            for (uint32_t state = 0u; state < 2u; ++state) {
                twin_state(&smoke, which, state == 1u, flagged == 1u);
                Picture frame = shoot(&smoke, &shot);
                picture_free(&frame);
                assert(variant(&smoke) == twin_cases[which].variants[state]);
                lazy_log(smoke.window, twin_cases[which].needles[1], &log);
                pipelines[flagged] += log.pipelines;
                named[flagged] += log.named;
            }
            btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
            twin_close(&smoke, heightfield);
        }
        printf("prewarm with PREWARM_SHARES, prewarm_views alone, %s: it made %u objects with the bit, %u without; "
               "the frames of two views without the shares and with them made %u pipelines with the bit, %u without "
               "(%u naming %s)\n", twin_cases[which].name, created[1], created[0], pipelines[1], pipelines[0],
            named[0], twin_cases[which].needles[1]);
        assert(created[1] == created[0] + 1u);
        assert(pipelines[1] == 0u && named[1] == 0u);
        assert(pipelines[0] >= 1u && named[0] >= 1u);
    }
}

/* The bit set after a prewarm without it: the prewarms again make exactly one object (the twin), and once more
   nothing; the other state's frames then make nothing. Plain's setting, each way round. */
static void check_prewarm_shares_late(BTBHGPUDevice *device) {
    for (uint32_t way = 0u; way < 2u; ++way) {
        const bool reverse = way == 1u;
        BTBHGPUTexture *heightfield = NULL;
        SmokeWindow smoke = twin_open(device, 0u, &heightfield);
        BTBHGPUSceneReport report;
        uint32_t created[3] = {0u, 0u, 0u};
        for (uint32_t step = 0u; step < 3u; ++step) {
            twin_state(&smoke, 0u, reverse, step > 0u);
            assert(prewarm_both(&smoke, &shaders, &created[step], &report) == BTBH_GPU_OK);
        }
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        twin_state(&smoke, 0u, !reverse, true);
        Shot shot = {&shaders, 0u, 0u};
        Picture frame = shoot(&smoke, &shot);
        picture_free(&frame);
        shot.views = 2u;
        frame = shoot(&smoke, &shot);
        picture_free(&frame);
        static LazyLog log;
        lazy_log(smoke.window, "volume", &log);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
        twin_close(&smoke, heightfield);
        printf("prewarm with PREWARM_SHARES set late, plain, %s: the prewarms without the bit made %u objects, then "
               "with it %u, then again %u; the %s frames (one view, two) made %u pipelines, %u things of the "
               "volumes'\n", reverse ? "the shares' setting" : "the ordinary setting", created[0], created[1],
            created[2], reverse ? "ordinary" : "shares'", log.pipelines, log.named);
        assert(created[0] > 1u && created[1] == 1u && created[2] == 0u);
        assert(log.pipelines == 0u && log.named == 0u);
    }
}

/* Presents never make the twin: with the bit and no prewarm at all, each case's frames in its own state (one view,
   two; the ordinary setting, then the shares' in a window of its own) make what they make without the bit, entry for
   entry by name, none naming the twin, and draw the same frame to the byte. */
static void check_prewarm_shares_presents(BTBHGPUDevice *device) {
    uint32_t entries = 0u;
    uint32_t most = 0u;
    uint32_t settings = 0u;
    for (uint32_t which = 0u; which < TWIN_CASES; ++which) {
        for (uint32_t state = 0u; state < 2u; ++state) {
            static LazyLog logs[2];
            Picture pictures[2];
            for (uint32_t flagged = 0u; flagged < 2u; ++flagged) {
                BTBHGPUTexture *heightfield = NULL;
                SmokeWindow smoke = twin_open(device, which, &heightfield);
                twin_state(&smoke, which, state == 1u, flagged == 1u);
                btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
                Shot shot = {&shaders, 0u, 0u};
                pictures[flagged] = shoot(&smoke, &shot);
                shot.views = 2u;
                Picture both = shoot(&smoke, &shot);
                picture_free(&both);
                assert(variant(&smoke) == twin_cases[which].variants[state]);
                lazy_log(smoke.window, twin_cases[which].needles[1u - state], &logs[flagged]);
                btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
                twin_close(&smoke, heightfield);
            }
            uint32_t px[2] = {0u, 0u};
            picture_differences(&pictures[0], &pictures[1], px);
            /* (Each log whole: from the window's first entry, none dropped.) */
            assert(logs[0].first == 0u && logs[0].gaps == 0u && logs[1].first == 0u && logs[1].gaps == 0u);
            if (!lazy_logs_equal(&logs[0], &logs[1]) || logs[1].named != 0u || px[0] != 0u || px[1] != 0u) {
                fprintf(stderr, "presents with PREWARM_SHARES, %s, %s: %u entries (%u pipelines, %u naming the twin) "
                    "against %u (%u); %u px, %u HDR px\n", twin_cases[which].name, state == 1u ? "shares" : "ordinary",
                    logs[1].count, logs[1].pipelines, logs[1].named, logs[0].count, logs[0].pipelines, px[0], px[1]);
                assert(false);
            }
            assert(logs[0].count > 0u && logs[0].pipelines > 0u);
            entries += logs[1].count;
            most = logs[1].count > most ? logs[1].count : most;
            settings += 1u;
            picture_free(&pictures[0]);
            picture_free(&pictures[1]);
        }
    }
    printf("presents with PREWARM_SHARES and no prewarm: %u settings in their own state, the first frames (one view, "
           "two) made what they make without the bit, %u entries by name (at most %u a window, all compared, none "
           "dropped), none naming the twin, 0 px, 0 HDR px\n", settings, entries, most);
}

/* ---- A missing variant ---- */

typedef struct ShaderCopy {
    char from[1100];
    char to[1100];
    uint32_t copied;
    const char *skip;
} ShaderCopy;

static SDL_EnumerationResult SDLCALL copy_shader_file(void *userdata, const char *dirname, const char *fname) {
    ShaderCopy *copy = (ShaderCopy *)userdata;
    (void)dirname;
    if (strstr(fname, copy->skip) != NULL) {
        return SDL_ENUM_CONTINUE;
    }
    char from[2300];
    char to[2300];
    (void)snprintf(from, sizeof(from), "%s/%s", copy->from, fname);
    (void)snprintf(to, sizeof(to), "%s/%s", copy->to, fname);
    SDL_PathInfo info;
    if (SDL_GetPathInfo(from, &info) && info.type == SDL_PATHTYPE_FILE) {
        assert(SDL_CopyFile(from, to));
        copy->copied += 1u;
    }
    return SDL_ENUM_CONTINUE;
}

static void check_missing(BTBHGPUDevice *device) {
    static const char *const skipped[2] = {"production_volume_froxel_shares.comp",
        "production_volume_froxel_anchor_churn_shares.comp"};
    for (uint32_t which = 0u; which < 2u; ++which) {
        ShaderCopy copy;
        memset(&copy, 0, sizeof(copy));
        char skip[128];
        (void)snprintf(skip, sizeof(skip), "%s.", skipped[which]);
        copy.skip = skip;
        (void)snprintf(copy.from, sizeof(copy.from), "%s", BTBH_GPU_SMOKE_SHADER_DIR);
        const char *base = SDL_GetPrefPath("btbh", "volume-shares-smoke");
        assert(base != NULL);
        (void)snprintf(copy.to, sizeof(copy.to), "%sshaders%u", base, which);
        SDL_free((void *)base);
        (void)SDL_CreateDirectory(copy.to);
        assert(SDL_EnumerateDirectory(copy.from, copy_shader_file, &copy));
        assert(copy.copied > 20u);
        ShaderSet missing;
        shader_set_in(&missing, copy.to);
        SmokeWindow smoke = open_window(device, "BTBH volume shares smoke (missing variant)");
        const Shot shot = {&missing, 0u, 0u};
        if (which == 1u) {
            const BTBHGPUSceneVolumeChurn churn = churn_at(0.3f, 0u);
            set_churn(&smoke, &churn);
        }
        /* The frame without a share draws without it ... */
        BTBHGPUSceneVolumes volumes = clear_setting(BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, true, 1.0f);
        if (which == 1u) {
            clear_list[1].noise_strength = 0.4f;
            clear_list[1].flags |= BTBH_GPU_SCENE_VOLUME_CHURN;
        }
        set_volumes(&smoke, &volumes);
        Picture frame = shoot(&smoke, &shot);
        picture_free(&frame);
        /* ... the half clearing's fails, naming it. */
        clear_list[0].density = 0.5f;
        set_volumes(&smoke, &volumes);
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        const BTBHGPUResult result = present(&smoke, &shot, &report);
        char path[1200];
        (void)snprintf(path, sizeof(path), "%s/%s", copy.to, skipped[which]);
        if (result != BTBH_GPU_INVALID_ARGUMENT || !smoke_message_names(report.message, sizeof(report.message), path)) {
            fprintf(stderr, "missing %s: %d \"%s\"\n", skipped[which], (int)result, report.message);
            assert(false);
        }
        /* (0.34.0) The ordinary setting (the clearing at 1): its prewarm with PREWARM_SHARES reaches for the twin and
           fails naming it; without the bit it makes what 0.33.0's made and succeeds; at ANALYTIC with the bit (asked,
           and on the DEVICE fallback in a window of its own) it reaches for nothing and succeeds. */
        clear_list[0].density = 1.0f;
        BTBHGPUSceneVolumes flagged = volumes;
        flagged.flags |= BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES;
        set_volumes(&smoke, &flagged);
        uint32_t created = 0u;
        const BTBHGPUResult twin = prewarm_both(&smoke, &missing, &created, &report);
        if (twin != BTBH_GPU_INVALID_ARGUMENT || !smoke_message_names(report.message, sizeof(report.message), path)) {
            fprintf(stderr, "missing %s, prewarmed with PREWARM_SHARES: %d \"%s\"\n", skipped[which], (int)twin,
                report.message);
            assert(false);
        }
        set_volumes(&smoke, &volumes);
        assert(prewarm_both(&smoke, &missing, &created, &report) == BTBH_GPU_OK);
        BTBHGPUSceneVolumes analytic = flagged;
        analytic.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
        analytic.flags |= BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS;
        set_volumes(&smoke, &analytic);
        assert(prewarm_both(&smoke, &missing, &created, &report) == BTBH_GPU_OK);
        set_churn(&smoke, NULL);
        close_window(&smoke);
        (void)SDL_setenv_unsafe("BTBH_DEBUG_VOLUMES_NO_STORAGE", "1", 1);
        SmokeWindow fallback = open_window(device, "BTBH volume shares smoke (missing variant, no storage)");
        if (which == 1u) {
            const BTBHGPUSceneVolumeChurn churn = churn_at(0.3f, 0u);
            set_churn(&fallback, &churn);
        }
        /* (It asks for MEDIUM and runs ANALYTIC, where the slab draws.) */
        BTBHGPUSceneVolumes asked = flagged;
        asked.flags |= BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS;
        set_volumes(&fallback, &asked);
        assert(prewarm_both(&fallback, &missing, &created, &report) == BTBH_GPU_OK);
        set_churn(&fallback, NULL);
        close_window(&fallback);
        (void)SDL_unsetenv_unsafe("BTBH_DEBUG_VOLUMES_NO_STORAGE");
        /* (0.34.0) The twin is made last: in windows of their own, the ordinary setting's prewarms with the bit (one
           view, then two, each run) fail naming it, having made as many objects as the prewarms without the bit
           (which succeed), and the first frames without a share after them (one view, two) make what they make after
           those: no pipeline, nothing of the volumes'. The control: a window not prewarmed makes them there. */
        static LazyLog own[3];
        uint32_t own_created[3] = {0u, 0u, 0u};
        for (uint32_t run = 0u; run < 3u; ++run) {
            SmokeWindow alone = open_window(device, "BTBH volume shares smoke (missing variant, the twin last)");
            if (which == 1u) {
                const BTBHGPUSceneVolumeChurn churn = churn_at(0.3f, 0u);
                set_churn(&alone, &churn);
            }
            set_volumes(&alone, run == 1u ? &flagged : &volumes);
            btbh_gpu_window_set_lazy_creation_log_enabled(alone.window, 1u);
            if (run < 2u) {
                BTBHGPUResult results[2];
                BTBHGPUSceneReport reports[2];
                prewarm_each(&alone, &missing, &own_created[run], results, reports);
                for (uint32_t call = 0u; call < 2u; ++call) {
                    const bool failed = results[call] == BTBH_GPU_INVALID_ARGUMENT &&
                        smoke_message_names(reports[call].message, sizeof(reports[call].message), path);
                    if (run == 1u ? !failed : results[call] != BTBH_GPU_OK) {
                        fprintf(stderr, "missing %s, the twin last, prewarm %u %s the bit: %d \"%s\"\n",
                            skipped[which], call, run == 1u ? "with" : "without", (int)results[call],
                            reports[call].message);
                        assert(false);
                    }
                }
            }
            lazy_log(alone.window, NULL, &own[run]);
            Shot alone_shot = {&missing, 0u, 0u};
            frame = shoot(&alone, &alone_shot);
            picture_free(&frame);
            alone_shot.views = 2u;
            frame = shoot(&alone, &alone_shot);
            picture_free(&frame);
            lazy_log(alone.window, "volume", &own[run]);
            btbh_gpu_window_set_lazy_creation_log_enabled(alone.window, 0u);
            set_churn(&alone, NULL);
            close_window(&alone);
        }
        printf("missing %s, the twin last: the prewarms with the bit failed naming it having made %u objects, "
               "without it %u; the first frames without a share after them made %u entries (%u pipelines, %u of the "
               "volumes'), after those without the bit %u (%u, %u), not prewarmed %u (%u, %u)\n", skipped[which],
            own_created[1], own_created[0], own[1].count, own[1].pipelines, own[1].named, own[0].count,
            own[0].pipelines, own[0].named, own[2].count, own[2].pipelines, own[2].named);
        assert(own_created[0] > 0u && own_created[1] == own_created[0]);
        assert(lazy_logs_equal(&own[1], &own[0]) && own[1].pipelines == 0u && own[1].named == 0u);
        assert(own[2].pipelines > 0u && own[2].named > 0u);
    }
    printf("missing variant: without production_volume_froxel_shares.comp (MEDIUM) or "
           "production_volume_froxel_anchor_churn_shares.comp (MEDIUM churned) a frame with a half clearing fails "
           "naming it; the frame with the clearing at 1 draws. With PREWARM_SHARES the prewarm of the setting with "
           "the clearing at 1 fails naming it, without the bit it succeeds, and with the bit at ANALYTIC (asked, and "
           "on the DEVICE fallback) it succeeds; failing, it has made all the rest\n");
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    shader_set_in(&shaders, BTBH_GPU_SMOKE_SHADER_DIR);
    for (int index = 0; index < 11; ++index) {
        FILE *file = fopen(shaders.paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", shaders.paths[index]);
            return SMOKE_SKIP;
        }
        fclose(file);
    }
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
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
    terrain_fill(&ridge, ridge_height);

    check_slabs(device, false);
    check_slabs(device, true);
    check_anchored_slab(device);
    check_lamp_shares(device, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, "LOW");
    check_lamp_shares(device, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, "MEDIUM");
    check_anchored_shares(device);
    check_clear_shares(device);
    check_refusals(device);
    check_prewarm(device);
    check_prewarm_shares(device);
    check_prewarm_shares_quiet(device);
    check_prewarm_shares_views_only(device);
    check_prewarm_shares_late(device);
    check_prewarm_shares_presents(device);
    check_missing(device);

    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("volume shares smoke passed\n");
    return 0;
}
