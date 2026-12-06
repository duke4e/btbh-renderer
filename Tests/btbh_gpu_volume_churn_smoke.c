/* The volumes' churn and the anchored slab (btbh_gpu_window_scene_set_volume_churn, BTBH_GPU_SCENE_VOLUME_CHURN,
 * BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB; RFC 0029, since 0.32.0). Hidden windows of 640 x 360, NO_TEMPORAL; the grid
 * read back through btbh_gpu_window_scene_volume_textures, the HDR picture through
 * btbh_gpu_window_scene_color_texture, the frames through a render target.
 *
 * - The churn changes the pattern without translating it (LOW, MEDIUM, HIGH). One textureless field everywhere, a slab
 *   from -2 to 6 over a floor at -3, unlit, noise 0.5 at 2 cells a unit (its extinction 0.5 (1 + 0.5 n), linear in
 *   the noise):
 *   - every froxel's extinction at phases 0.1, 0.37 and 0.8 against btbh_volume_medium_at_churned, at most a thousandth
 *     outside 1 % + 2e-3;
 *   - the grid at a quarter turn against 81 unchurned grids whose noise_offset moves over a 9 x 9 grid of x and z (plus
 *     or minus a noise cell, in quarter cells): its best Pearson correlation over the slab's froxels at most 0.4. The
 *     controls, unchurned and moved by one of the 81 offsets or between them, find their match (0.999 and more; the
 *     one between them over 0.75 at LOW): a churn that slid would be caught;
 *   - the correlation with phase 0's grid at 1/16, 1/8, 1/4 and 1/2 turn within 0.05 of the RFC's table, and the
 *     grid's mean and standard deviation at 16 phases within 2 % of phase 0's (no pulse);
 *   - consecutive small steps (1/600 turn) stay smooth: a correlation of 0.999 or more and no froxel moving more than
 *     the turn's own bound (a quarter turn moves far more);
 *   - the CPU's 3D search for the best shift (two cells each way, in eighths) finds 0 at 1/16 turn, and finds a pure
 *     drift where there is one (its control).
 * - Identity: whole phases (0, 1, -3, 1000) run the churn variant and draw the frame without a churn, to the byte (the
 *   output, the HDR picture's RGBA16F bytes and the grid), at ANALYTIC, LOW, HIGH and LOW with the global medium's own
 *   cap. Against the frames with neither feature, 0 px in the output and the HDR picture, on the passes without the
 *   variants: the churn cleared, a churn naming a field with no noise or no density, fields 0 beside volumes without
 *   the bit, ANCHOR_SLAB without an anchor, an anchor whose heightfield was destroyed; ANCHOR_LIFT alone runs the
 *   anchor variant. A flat heightfield at 0 under the slab draws the level slab. A local volume without the bit beside
 *   a churning field keeps its own extinction to the byte; with it, it churns. Review 1: in a churn frame whose churn
 *   names no field (volumes with the bit, clearings with it), every froxel whose centre lies outside every volume's
 *   shape (worked out from the volumes as set) is the unchurned frame's to the byte: the noisy field stays unturned.
 * - Off the heightfield, per axis (review 1, the delta review): heights sloping 0.25 a unit to the x edges with 0.05
 *   along z (193 x 33 samples), and 0.1 to the z edges with 0.1 along x (25 x 257), a slab reaching past them: every
 *   BY_HEIGHT froxel of MEDIUM's grid, and every ANALYTIC pixel along the view (without BY_HEIGHT, and with it over a
 *   ground inside the slab), against the smoke's own per-axis lift (level across an edge past it, its slope along the
 *   edge kept), counted past the edges, within a unit inside them (where the half texels in u and v part) and
 *   elsewhere. The controls: the edge texels' slope across an edge, and both slopes zeroed past either edge, would put
 *   most froxels past the edges out; a shader doing either fails it (measured, the file restored after).
 * - The slab hugs a ridge (LOW, MEDIUM): two steep ridges on a rolling floor (world heights), a slab from 0.25 under
 *   the ground to 0.5 over it: every froxel against the smoke's own computation (density x
 *   [bottom <= y - L <= top], L its own bilinear read of the heights as halves), mismatches only within the filter's
 *   reach of the slab's faces, a thousandth at most. The same field without the bit is level (and misses the anchored
 *   slab by thousands of froxels). With a churning field and BY_HEIGHT beside it at MEDIUM, every froxel against
 *   btbh_volume_medium_at_churned.
 * - ANALYTIC: the ridge's slab along the view, every pixel against the smoke's own tilted-plane closed form; the churn,
 *   ANCHOR_LIFT, ANCHOR_SLAB and BY_HEIGHT together, every pixel against btbh_volume_analytic_churned.
 * - BY_HEIGHT over the anchor (a gentle hill): the transmittance down to the ground over the camera-facing face, the
 *   far face and the floor agrees (ANALYTIC within 0.01 of e^-0.5; MEDIUM's grid within the bound below), where world
 *   |y| would part them (reported).
 * - The refusals (the setter's, the new bits'), the churn kept.
 * - Prewarm: with a churn and a slab set nothing is made after it (ANALYTIC, LOW, MEDIUM one view and two, MEDIUM with
 *   the global cap); without it the lazy creation log names the churn variant. A shader directory without the variant
 *   fails the frame that needs it, naming it; the frame without the churn draws.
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
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(BTBH_GPU_SCENE_HAS_VOLUME_CHURN) || !defined(BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR_SLAB)
#error "BTBH_GPU_SCENE_HAS_VOLUME_CHURN and BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR_SLAB"
#endif
_Static_assert(sizeof(BTBHGPUSceneVolumeChurn) == 32u, "BTBHGPUSceneVolumeChurn is 32 bytes");
_Static_assert(offsetof(BTBHGPUSceneVolumeChurn, fields) == 4u && offsetof(BTBHGPUSceneVolumeChurn, flags) == 5u &&
    offsetof(BTBHGPUSceneVolumeChurn, reserved16) == 6u && offsetof(BTBHGPUSceneVolumeChurn, reserved) == 8u,
    "BTBHGPUSceneVolumeChurn's layout");
_Static_assert(BTBH_GPU_SCENE_VOLUME_CHURN == 32 && BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB == 64, "the new bits");
_Static_assert(sizeof(BTBHVolumeChurnUniforms) == 48u, "the churn block is 48 bytes");
_Static_assert(sizeof(BTBHVolumeFroxelChurnUniforms) == sizeof(BTBHVolumeFroxelUniforms) + 80u &&
    sizeof(BTBHVolumeAnalyticChurnUniforms) == sizeof(BTBHVolumeAnalyticUniforms) + 80u,
    "the churn variants' blocks: the pass's, the anchor's (32 bytes), the churn's (48)");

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

/* ---- The terrains: heightfields over x -12..12, z -24..8; most on one lattice, a sample every STEP (COLUMNS x ROWS);
   the edge terrains (delta review) with other counts along x and z ---- */

#define STEP 0.125f
#define X0 -12.0f
#define Z0 -24.0f
#define X1 12.0f
#define Z1 8.0f
#define COLUMNS 193u
#define ROWS 257u
#define SAMPLES (COLUMNS * ROWS)
/* The flat ground under the churn's slab, and under the ridge at ANALYTIC (below every height of it). */
#define FLOOR_Y -3.0f
#define RIDGE_GROUND -2.0f

typedef struct Terrain {
    uint32_t columns;         /* samples along x (X0..X1) and z (Z0..Z1), at most COLUMNS x ROWS in all */
    uint32_t rows;
    float step_x;             /* world units between samples along x and z */
    float step_z;
    float given[SAMPLES];     /* as btbh_gpu_window_heightfield_create takes them */
    float held[SAMPLES];      /* as the GPU holds them (halves) */
    float slope_u[SAMPLES];   /* the slopes along u and v as the texels hold them (heights a sample, halves) */
    float slope_v[SAMPLES];
} Terrain;

static Terrain ridge;
static Terrain hill;
static Terrain flat;

/* The anchor smoke's ridge in front of a valley: two ridges across the view (at z -1 and -9, about 3 and 2.4 high,
   their sides up to 2.6 a unit) on a rolling floor. */
static float ridge_height(float x, float z) {
    const float floor_height = 0.4f * sinf(0.7f * x) * cosf(0.5f * z);
    const float near = 3.0f * (1.0f + 0.25f * sinf(0.6f * x)) * expf(-(z + 1.0f) * (z + 1.0f) / (2.0f * 0.7f * 0.7f));
    const float far = 2.4f * (1.0f + 0.3f * cosf(0.45f * x)) * expf(-(z + 9.0f) * (z + 9.0f) / (2.0f * 0.6f * 0.6f));
    return floor_height + near + far;
}

/* A gentle hill across the view at z -7 (1.5 high, its faces at most about 0.33 a unit, gentler than every ray the
   camera sees it by) with a ripple: every ray's height over it falls monotonically to the ground. */
static float hill_height(float x, float z) {
    return 1.5f * expf(-(z + 7.0f) * (z + 7.0f) / (2.0f * 3.5f * 3.5f)) * (1.0f + 0.15f * sinf(0.35f * x)) +
        0.12f * sinf(0.4f * x) * cosf(0.3f * z);
}

static float zero_height(float x, float z) {
    (void)x;
    (void)z;
    return 0.0f;
}

/* The smoke's own copy of the heightfield's texels: the heights and their central differences (one-sided at the
   edges), each rounded to a half. */
static void terrain_fill(Terrain *terrain, float (*height)(float, float), uint32_t columns, uint32_t rows) {
    assert(columns >= 2u && rows >= 2u && columns * rows <= SAMPLES);
    terrain->columns = columns;
    terrain->rows = rows;
    terrain->step_x = (X1 - X0) / (float)(columns - 1u);
    terrain->step_z = (Z1 - Z0) / (float)(rows - 1u);
    for (uint32_t j = 0u; j < rows; ++j) {
        for (uint32_t i = 0u; i < columns; ++i) {
            const float h = height(X0 + terrain->step_x * (float)i, Z0 + terrain->step_z * (float)j);
            terrain->given[j * columns + i] = h;
            terrain->held[j * columns + i] = btbh_volume_round_half(h);
        }
    }
    for (uint32_t j = 0u; j < rows; ++j) {
        for (uint32_t i = 0u; i < columns; ++i) {
            const uint32_t i0 = i > 0u ? i - 1u : 0u;
            const uint32_t i1 = i + 1u < columns ? i + 1u : columns - 1u;
            const uint32_t j0 = j > 0u ? j - 1u : 0u;
            const uint32_t j1 = j + 1u < rows ? j + 1u : rows - 1u;
            const float du = terrain->given[j * columns + i1] - terrain->given[j * columns + i0];
            const float dv = terrain->given[j1 * columns + i] - terrain->given[j0 * columns + i];
            terrain->slope_u[j * columns + i] = btbh_volume_round_half(i1 - i0 == 2u ? 0.5f * du : du);
            terrain->slope_v[j * columns + i] = btbh_volume_round_half(j1 - j0 == 2u ? 0.5f * dv : dv);
        }
    }
}

/* The terrain's texel at lattice coordinates (fx, fy) (sample (i, j) at (i, j)), bilinear, clamped: height, slope u,
   slope v; *range the four corners' height range. */
static void terrain_sample(const Terrain *terrain, float fx, float fy, float texel[3], float *range) {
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
    if (range != NULL) {
        float low = terrain->held[corner_index[0]];
        float high = low;
        for (int corner = 1; corner < 4; ++corner) {
            low = fminf(low, terrain->held[corner_index[corner]]);
            high = fmaxf(high, terrain->held[corner_index[corner]]);
        }
        *range = high - low;
    }
}

/* The reference's BTBHVolumeAnchorTexelReader over a terrain (uv as the lift maps it). */
static void terrain_texel(void *context, float u, float v, float texel[3]) {
    const Terrain *terrain = (const Terrain *)context;
    terrain_sample(terrain, u * (float)terrain->columns - 0.5f, v * (float)terrain->rows - 0.5f, texel, NULL);
}

/* The smoke's own lift at a world (x, z): out[0] the height, out[1] and out[2] dL/dx and dL/dz (height_scale 1: a
   slope in heights a sample over the step). Off the lattice along an axis (x outside X0..X1, its first and last
   samples; z likewise) the clamped height doesn't change along it: no slope there (review 1). */
static void terrain_lift(const Terrain *terrain, float x, float z, float out[3], float *range) {
    float texel[3];
    terrain_sample(terrain, (x - X0) / terrain->step_x, (z - Z0) / terrain->step_z, texel, range);
    out[0] = texel[0];
    out[1] = x >= X0 && x <= X1 ? texel[1] / terrain->step_x : 0.0f;
    out[2] = z >= Z0 && z <= Z1 ? texel[2] / terrain->step_z : 0.0f;
}

/* ---- Meshes and windows ---- */

/* A white unlit mesh: the lattice's COLUMNS x ROWS vertices at `heights`, or 33 x 33 flat at y over the lattice's
   rectangle widened by `reach` each way. */
static BTBHGPUCustomMesh *mesh_create(BTBHGPUWindow *window, const float *heights, float y, float reach) {
    const uint32_t columns = heights != NULL ? COLUMNS : 33u;
    const uint32_t rows = heights != NULL ? ROWS : 33u;
    float *vertices = calloc((size_t)columns * rows * 24u, sizeof(float));
    uint32_t *indices = calloc((size_t)(columns - 1u) * (rows - 1u) * 6u, sizeof(uint32_t));
    assert(vertices != NULL && indices != NULL);
    for (uint32_t j = 0u; j < rows; ++j) {
        for (uint32_t i = 0u; i < columns; ++i) {
            float *vertex = &vertices[((size_t)j * columns + i) * 24u];
            vertex[0] = X0 - reach + (X1 - X0 + 2.0f * reach) * (float)i / (float)(columns - 1u);
            vertex[1] = heights != NULL ? heights[j * COLUMNS + i] : y;
            vertex[2] = Z0 - reach + (Z1 - Z0 + 2.0f * reach) * (float)j / (float)(rows - 1u);
            vertex[4] = 1.0f;
            vertex[6] = (float)i / (float)(columns - 1u);
            vertex[7] = (float)j / (float)(rows - 1u);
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
    for (uint32_t j = 0u; j + 1u < rows; ++j) {
        for (uint32_t i = 0u; i + 1u < columns; ++i) {
            const uint32_t a = j * columns + i;
            const uint32_t b = a + 1u;
            const uint32_t c = a + columns;
            const uint32_t d = c + 1u;
            const uint32_t quad[6] = {a, c, b, b, c, d};
            memcpy(index, quad, sizeof(quad));
            index += 6;
        }
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create(window, vertices,
        (uint32_t)((size_t)columns * rows * 24u * sizeof(float)), columns * rows, indices,
        (columns - 1u) * (rows - 1u) * 6u, &report);
    if (mesh == NULL) {
        fprintf(stderr, "mesh: %s\n", report.message);
    }
    assert(mesh != NULL);
    free(vertices);
    free(indices);
    return mesh;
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

/* The lift that maps the lattice: heights as they are. */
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

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *ground;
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
    smoke.ground = mesh_create(smoke.window, NULL, FLOOR_Y, 0.0f);
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    smoke.frame = btbh_gpu_window_render_target_create(smoke.window, WIDTH, HEIGHT, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    assert(smoke.frame != NULL);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->frame);
    btbh_gpu_custom_mesh_destroy(smoke->ground);
    btbh_gpu_window_destroy(smoke->window);
}

/* Swaps the window's ground for another mesh (destroying the one it had). */
static void ground_swap(SmokeWindow *smoke, BTBHGPUCustomMesh *ground) {
    btbh_gpu_custom_mesh_destroy(smoke->ground);
    smoke->ground = ground;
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
    const BTBHGPUResult result = btbh_gpu_window_scene_set_volume_anchor(smoke->window, anchor, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "set_volume_anchor: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
}

static void set_churn(SmokeWindow *smoke, const BTBHGPUSceneVolumeChurn *churn) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_volume_churn(smoke->window, churn, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "set_volume_churn: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK && report.result == BTBH_GPU_OK);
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

/* The churn's medium: field 0 everywhere (no texture), a slab from -2 to 6 over the floor, unlit, its noise 0.5 strong
   at 2 cells a unit: the extinction 0.5 (1 + 0.5 n), linear in the noise. Along the view at ANALYTIC (the tier draws no
   other). (Not the RFC's 0.5 cells a unit: there the slab holds about 1,600 cells, and the grid's statistics over them
   (its correlations, its mean and deviation) wander by 5 % from one realisation of the lattice to the next; at 2 cells
   a unit most froxels sample cells of their own.) */
#define CHURN_DENSITY 0.5f
#define CHURN_STRENGTH 0.5f
#define CHURN_FREQUENCY 2.0f
#define CHURN_BOTTOM -2.0f
#define CHURN_TOP 6.0f

static BTBHGPUSceneVolumes churn_setting(uint8_t quality) {
    BTBHGPUSceneVolumes volumes = volumes_base(quality);
    BTBHGPUSceneVolumeField *field = &volumes.fields[0];
    field->bottom = CHURN_BOTTOM;
    field->top = CHURN_TOP;
    field->density = CHURN_DENSITY;
    field->emission[0] = 0.8f;
    field->emission[1] = 0.7f;
    field->emission[2] = 0.5f;
    field->noise_offset[0] = 0.31f;
    field->noise_offset[1] = 0.17f;
    field->noise_offset[2] = 0.53f;
    field->noise_strength = CHURN_STRENGTH;
    field->noise_frequency = CHURN_FREQUENCY;
    field->flags = BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT |
        (quality == BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC ? BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW : 0u);
    return volumes;
}

/* Three local volumes in the slab (none with BTBH_GPU_SCENE_VOLUME_CHURN), noisy, lit. */
static BTBHGPUSceneVolume volume_list[3];

static void volumes_fill(uint8_t flags) {
    for (uint32_t index = 0u; index < 3u; ++index) {
        BTBHGPUSceneVolume *volume = &volume_list[index];
        memset(volume, 0, sizeof(*volume));
        volume->shape = (uint8_t)index;
        volume->center[0] = -3.0f + 3.0f * (float)index;
        volume->center[1] = 1.0f;
        volume->center[2] = -6.0f - 2.0f * (float)index;
        volume->density = 0.9f;
        volume->axis_x[0] = 2.0f;
        volume->axis_y[1] = 1.5f;
        volume->axis_z[2] = 2.0f;
        volume->edge_softness = 0.4f;
        volume->noise_strength = 0.7f;
        volume->noise_frequency = 0.9f;
        volume->albedo[0] = 0.6f;
        volume->albedo[1] = 0.6f;
        volume->albedo[2] = 0.6f;
        volume->emission[0] = 0.3f;
        volume->flags = flags;
    }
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

/* The ray through pixel point (x, y): its origin and unit direction. */
static bool pixel_ray(const SmokeCamera *camera, float x, float y, BTBHVolumeRay *ray) {
    const float ndc_x = 2.0f * x / (float)WIDTH - 1.0f;
    const float ndc_y = 1.0f - 2.0f * y / (float)HEIGHT;
    return btbh_volume_ray(camera->inverse, camera->view_projection, ndc_x, ndc_y, ray) && ray->direction[1] < 0.0f;
}

/* Where the ray through pixel point (x, y) meets the flat ground at height `ground` within the lattice's rectangle (a
   quarter unit in), and that point's view depth. */
static bool flat_hit(const SmokeCamera *camera, float ground, float x, float y, float point[3], float *z) {
    BTBHVolumeRay ray;
    if (!pixel_ray(camera, x, y, &ray)) {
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

static BTBHGPUSceneGeometryBatch ground_batch(const SmokeWindow *smoke) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = smoke->ground;
    batch.material_slot = -1;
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

/* A frame: one camera at x 0, or (views 2) two from x 0 and x 1.5 split down the middle. */
typedef struct Shot {
    const ShaderSet *shaders;
    uint32_t views;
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

static BTBHGPUResult present(SmokeWindow *smoke, const Shot *shot, BTBHGPUSceneReport *report) {
    float instance[24];
    memset(instance, 0, sizeof(instance));
    instance[0] = 1.0f;
    instance[5] = 1.0f;
    instance[10] = 1.0f;
    instance[15] = 1.0f;
    instance[16] = 1.0f;
    instance[17] = 1.0f;
    instance[18] = 1.0f;
    instance[19] = 1.0f;
    const BTBHGPUSceneGeometryBatch batch = ground_batch(smoke);
    const BTBHGPUSceneLighting lighting = lighting_plain();
    const BTBHGPUScenePost post = post_plain();
    const ShaderSet *set = shot->shaders;
    if (shot->views < 2u) {
        const SmokeCamera camera = camera_at(0.0f);
        return btbh_gpu_window_scene_present_instances(smoke->window, set->paths[0], set->paths[1], set->paths[2],
            set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
            set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, camera.view_projection, camera.right, camera.up,
            camera.position, &lighting, &post, instance, 1u, 1u, &batch, 1u, 23u, 41u, 67u, 255u, report);
    }
    BTBHGPUSceneView views[2];
    views_fill(views);
    BTBHGPUSceneViewReport view_reports[2];
    return btbh_gpu_window_scene_present_views(smoke->window, set->paths[0], set->paths[1], set->paths[2],
        set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
        set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, views, 2u, &lighting, &post, instance, 1u, 1u, &batch,
        NULL, NULL, 1u, 23u, 41u, 67u, 255u, view_reports, report);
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

/* The HDR picture (the scene colour target) after the last frame, four floats a pixel. */
static float *read_hdr(SmokeWindow *smoke) {
    SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTexture *texture = btbh_gpu_window_scene_color_texture(smoke->window, &format);
    assert(texture != NULL && format == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);
    uint8_t *bytes = read_gpu_texture(smoke->window, texture, WIDTH, HEIGHT, 1u, 8u);
    const size_t count = (size_t)WIDTH * HEIGHT;
    float *values = malloc(count * 4u * sizeof(float));
    assert(values != NULL);
    for (size_t pixel = 0u; pixel < count; ++pixel) {
        for (uint32_t channel = 0u; channel < 4u; ++channel) {
            values[pixel * 4u + channel] = half_at(bytes, pixel, channel);
        }
    }
    free(bytes);
    return values;
}

/* Presents (which must succeed) and copies the frame out: its pixels; *hdr the HDR picture when asked. */
static uint8_t *frame_pixels(SmokeWindow *smoke, const Shot *shot, float **hdr) {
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
    uint8_t *pixels = read_gpu_texture(smoke->window, smoke->frame->texture, WIDTH, HEIGHT, 1u, 4u);
    if (hdr != NULL) {
        *hdr = read_hdr(smoke);
    }
    return pixels;
}

static uint32_t differing_pixels(const uint8_t *a, const uint8_t *b) {
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < WIDTH * HEIGHT; ++index) {
        if (memcmp(a + index * 4u, b + index * 4u, 4u) != 0) {
            count += 1u;
        }
    }
    return count;
}

/* One view's grid after a frame: the froxel pass's scatter and emission textures (RGBA16F) and their alphas, the
   extinction and the local volumes' extinction. */
typedef struct Grid {
    uint32_t size[3];
    size_t count;
    uint8_t *scatter;
    uint8_t *emission;
    float *extinction;
    float *local;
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
    grid.extinction = malloc(grid.count * sizeof(float));
    grid.local = malloc(grid.count * sizeof(float));
    assert(grid.extinction != NULL && grid.local != NULL);
    for (size_t texel = 0u; texel < grid.count; ++texel) {
        grid.extinction[texel] = half_at(grid.scatter, texel, 3u);
        grid.local[texel] = half_at(grid.emission, texel, 3u);
    }
    return grid;
}

static void grid_free(Grid *grid) {
    free(grid->scatter);
    free(grid->emission);
    free(grid->extinction);
    free(grid->local);
    memset(grid, 0, sizeof(*grid));
}

/* Sets the volumes and the churn (NULL: cleared), draws one view (which must succeed) and returns its pixels; *grid its
   grid when asked, *hdr its HDR picture when asked. */
static uint8_t *draw(SmokeWindow *smoke, const BTBHGPUSceneVolumes *volumes, const BTBHGPUSceneVolumeChurn *churn,
    Grid *grid, float **hdr) {
    set_volumes(smoke, volumes);
    set_churn(smoke, churn);
    const Shot shot = {&shaders, 0u};
    uint8_t *pixels = frame_pixels(smoke, &shot, hdr);
    if (grid != NULL) {
        *grid = grid_read(smoke);
    }
    return pixels;
}

/* The grid frame's view-0 blocks. */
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

/* A field without a texture is never read (the reference's BTBHVolumeFieldReader). */
static float no_field(void *context, uint32_t field, uint32_t which, float u, float v) {
    (void)context;
    (void)field;
    (void)which;
    (void)u;
    (void)v;
    return 1.0f;
}

/* ---- Statistics ---- */

static double pearson(const float *a, const float *b, const uint8_t *mask, size_t count) {
    double sa = 0.0;
    double sb = 0.0;
    double n = 0.0;
    for (size_t index = 0u; index < count; ++index) {
        if (mask[index] != 0u) {
            sa += a[index];
            sb += b[index];
            n += 1.0;
        }
    }
    const double ma = sa / n;
    const double mb = sb / n;
    double saa = 0.0;
    double sbb = 0.0;
    double sab = 0.0;
    for (size_t index = 0u; index < count; ++index) {
        if (mask[index] != 0u) {
            const double da = a[index] - ma;
            const double db = b[index] - mb;
            saa += da * da;
            sbb += db * db;
            sab += da * db;
        }
    }
    return sab / sqrt(saa * sbb);
}

static void mean_deviation(const float *values, const uint8_t *mask, size_t count, double *mean, double *deviation) {
    double sum = 0.0;
    double n = 0.0;
    for (size_t index = 0u; index < count; ++index) {
        if (mask[index] != 0u) {
            sum += values[index];
            n += 1.0;
        }
    }
    *mean = sum / n;
    double squares = 0.0;
    for (size_t index = 0u; index < count; ++index) {
        if (mask[index] != 0u) {
            squares += (values[index] - *mean) * (values[index] - *mean);
        }
    }
    *deviation = sqrt(squares / n);
}

/* The froxels whose centres lie in the churn's slab. */
static uint8_t *slab_mask(SmokeWindow *smoke, const Grid *grid, size_t *inside) {
    const BTBHVolumeFroxelUniforms *u = froxel_block(smoke, NULL);
    uint8_t *mask = calloc(grid->count, 1u);
    assert(mask != NULL);
    *inside = 0u;
    for (uint32_t k = 0u; k < grid->size[2]; ++k) {
        for (uint32_t j = 0u; j < grid->size[1]; ++j) {
            for (uint32_t i = 0u; i < grid->size[0]; ++i) {
                float p[3];
                if (!btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, grid->size, u->depth,
                        (float)i + 0.5f, (float)j + 0.5f, (float)k + 0.5f, p)) {
                    continue;
                }
                if (p[1] > CHURN_BOTTOM + 0.01f && p[1] < CHURN_TOP - 0.01f) {
                    mask[((size_t)k * grid->size[1] + j) * grid->size[0] + i] = 1u;
                    *inside += 1u;
                }
            }
        }
    }
    return mask;
}

/* The RFC's table: the noise at phase x against phase 0's, sum 4^-k cos(2 pi (k + 1) x) / sum 4^-k. */
static double churn_expected(double phase, uint32_t octaves) {
    double sum = 0.0;
    double weight = 0.0;
    double w = 1.0;
    for (uint32_t octave = 0u; octave < octaves; ++octave) {
        sum += w * cos(6.283185307179586 * (double)(octave + 1u) * phase);
        weight += w;
        w *= 0.25;
    }
    return sum / weight;
}

/* ---- The churn against the C reference, over the phase, against translations ---- */

/* Every froxel's extinction against btbh_volume_medium_at_churned with the churn's block; the outliers (beyond 1 % +
   2e-3) and the worst error against that tolerance. */
static uint32_t check_reference_grid(SmokeWindow *smoke, const Grid *grid, const BTBHVolumeChurnRead *read,
    double *worst) {
    const BTBHVolumeRecord *records = NULL;
    const BTBHVolumeFroxelUniforms *u = froxel_block(smoke, &records);
    uint32_t outliers = 0u;
    *worst = 0.0;
    for (uint32_t k = 0u; k < grid->size[2]; ++k) {
        for (uint32_t j = 0u; j < grid->size[1]; ++j) {
            for (uint32_t i = 0u; i < grid->size[0]; ++i) {
                float p[3];
                if (!btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, grid->size, u->depth,
                        (float)i + 0.5f, (float)j + 0.5f, (float)k + 0.5f, p)) {
                    continue;
                }
                BTBHVolumeMedium medium;
                btbh_volume_medium_at_churned(u, records, i, j, k, p, no_field, NULL, read, &medium);
                const float expected = btbh_volume_round_half(medium.extinction);
                const float gpu = grid->extinction[((size_t)k * grid->size[1] + j) * grid->size[0] + i];
                const float error = fabsf(gpu - expected);
                const float allowed = 0.01f * fabsf(expected) + 2.0e-3f;
                *worst = fmax(*worst, (double)(error / allowed));
                outliers += error > allowed ? 1u : 0u;
            }
        }
    }
    return outliers;
}

/* The CPU's 3D search (review of RFC 0029's claim "it evolves, it doesn't drift"): over 768 points of an 8-cell box,
   the shift s (two cells each way, quarters, then eighths about the best) whose unchurned noise n(q + s) correlates
   best with the target, the noise churned by `block` or (block NULL) the unchurned noise drifted by `drift`. */
#define SEARCH_POINTS 768u

static void shift_search(uint32_t octaves, const BTBHVolumeChurnUniforms *block, const float drift[3], float found[3],
    double *best) {
    static float points[SEARCH_POINTS][3];
    static float target[SEARCH_POINTS];
    static float candidate[SEARCH_POINTS];
    static uint8_t all[SEARCH_POINTS];
    uint32_t state = 12345u;
    for (uint32_t index = 0u; index < SEARCH_POINTS; ++index) {
        for (int axis = 0; axis < 3; ++axis) {
            state = state * 1664525u + 1013904223u;
            points[index][axis] = 8.0f * (float)(state >> 8) / 16777216.0f;
        }
        const float *q = points[index];
        target[index] = block != NULL
            ? btbh_volume_noise_turned(q[0], q[1], q[2], octaves, block)
            : btbh_volume_noise(q[0] + drift[0], q[1] + drift[1], q[2] + drift[2], octaves);
        all[index] = 1u;
    }
    *best = -2.0;
    found[0] = found[1] = found[2] = 0.0f;
    for (int pass = 0; pass < 2; ++pass) {
        const float step = pass == 0 ? 0.25f : 0.125f;
        const int reach = pass == 0 ? 8 : 1;
        const float centre[3] = {pass == 0 ? 0.0f : found[0], pass == 0 ? 0.0f : found[1],
            pass == 0 ? 0.0f : found[2]};
        for (int sz = -reach; sz <= reach; ++sz) {
            for (int sy = -reach; sy <= reach; ++sy) {
                for (int sx = -reach; sx <= reach; ++sx) {
                    const float s[3] = {centre[0] + step * (float)sx, centre[1] + step * (float)sy,
                        centre[2] + step * (float)sz};
                    for (uint32_t index = 0u; index < SEARCH_POINTS; ++index) {
                        const float *q = points[index];
                        candidate[index] = btbh_volume_noise(q[0] + s[0], q[1] + s[1], q[2] + s[2], octaves);
                    }
                    const double r = pearson(target, candidate, all, SEARCH_POINTS);
                    if (r > *best) {
                        *best = r;
                        memcpy(found, s, sizeof(s));
                    }
                }
            }
        }
    }
}

static void check_churn_quality(SmokeWindow *smoke, uint8_t quality, const char *name) {
    const uint32_t octaves = btbh_volume_octaves(quality);
    const BTBHGPUSceneVolumes volumes = churn_setting(quality);
    BTBHGPUSceneVolumeChurn churn = churn_at(0.0f, 1u);
    /* Phase 0 (the variant, a whole phase): the reference grid and the slab's froxels. */
    Grid base;
    free(draw(smoke, &volumes, &churn, &base, NULL));
    assert(variant(smoke) == 2u);
    size_t inside = 0u;
    uint8_t *mask = slab_mask(smoke, &base, &inside);
    assert(inside > base.count / 4u);
    double mean0 = 0.0;
    double deviation0 = 0.0;
    mean_deviation(base.extinction, mask, base.count, &mean0, &deviation0);
    /* Over the phase: 16 phases against phase 0's. */
    double worst_mean = 0.0;
    double worst_deviation = 0.0;
    double correlation[16];
    correlation[0] = 1.0;
    for (uint32_t step = 1u; step < 16u; ++step) {
        churn.phase = (float)step / 16.0f;
        Grid grid;
        free(draw(smoke, &volumes, &churn, &grid, NULL));
        double mean = 0.0;
        double deviation = 0.0;
        mean_deviation(grid.extinction, mask, grid.count, &mean, &deviation);
        worst_mean = fmax(worst_mean, fabs(mean - mean0) / mean0);
        worst_deviation = fmax(worst_deviation, fabs(deviation - deviation0) / deviation0);
        correlation[step] = pearson(grid.extinction, base.extinction, mask, grid.count);
        grid_free(&grid);
    }
    printf("churn, %s (%u octaves, grid %ux%ux%u, %zu froxels in the slab): against phase 0, 1/16 %.3f (table %.3f), "
           "1/8 %.3f (%.3f), 1/4 %.3f (%.3f), 1/2 %.3f (%.3f); over 16 phases the mean within %.2f %% and the "
           "deviation within %.2f %% of phase 0's (%.4f, %.4f)\n", name, octaves, base.size[0], base.size[1],
        base.size[2], inside, correlation[1], churn_expected(1.0 / 16.0, octaves), correlation[2],
        churn_expected(0.125, octaves), correlation[4], churn_expected(0.25, octaves), correlation[8],
        churn_expected(0.5, octaves), 100.0 * worst_mean, 100.0 * worst_deviation, mean0, deviation0);
    for (uint32_t step = 1u; step < 16u; ++step) {
        if (step == 1u || step == 2u || step == 4u || step == 8u) {
            assert(fabs(correlation[step] - churn_expected((double)step / 16.0, octaves)) <= 0.05);
        }
    }
    assert(worst_mean <= 0.02 && worst_deviation <= 0.02);
    /* Every froxel against the C reference at three phases, and a small step after each smooth. The bound: the turn
       moves a corner by at most sqrt(2) dtheta, octave k's dtheta 2 pi (k + 1) dphase; the noise is a blend of
       corners. */
    const float fine = 1.0f / 600.0f;
    double rate = 0.0;
    double weight = 0.0;
    double w = 1.0;
    for (uint32_t octave = 0u; octave < octaves; ++octave) {
        rate += w * (double)(octave + 1u);
        weight += w;
        w *= 0.5;
    }
    const double smooth_bound =
        (double)(CHURN_DENSITY * CHURN_STRENGTH) * sqrt(2.0) * 6.283185307179586 * (double)fine * rate / weight +
        2.0e-3;
    static const float phases[3] = {0.1f, 0.37f, 0.8f};
    uint32_t outliers = 0u;
    double worst = 0.0;
    double smallest_step = 1.0;
    double largest_move = 0.0;
    for (uint32_t which = 0u; which < 3u; ++which) {
        churn.phase = phases[which];
        Grid grid;
        free(draw(smoke, &volumes, &churn, &grid, NULL));
        BTBHVolumeChurnUniforms block;
        btbh_volume_pack_churn(&churn, NULL, 0u, 0u, &block);
        const BTBHVolumeChurnRead read = {&block, NULL, NULL, NULL};
        double phase_worst = 0.0;
        outliers += check_reference_grid(smoke, &grid, &read, &phase_worst);
        worst = fmax(worst, phase_worst);
        churn.phase = phases[which] + fine;
        Grid next;
        free(draw(smoke, &volumes, &churn, &next, NULL));
        smallest_step = fmin(smallest_step, pearson(grid.extinction, next.extinction, mask, grid.count));
        for (size_t texel = 0u; texel < grid.count; ++texel) {
            if (mask[texel] != 0u) {
                largest_move = fmax(largest_move, fabs((double)next.extinction[texel] - grid.extinction[texel]));
            }
        }
        grid_free(&grid);
        grid_free(&next);
    }
    printf("churn, %s: every froxel at phases 0.1, 0.37 and 0.8 against btbh_volume_medium_at_churned, %u outliers of "
           "%zu, worst %.2f of the tolerance; a step of 1/600 turn: correlation %.5f at least, a froxel moves %.5f at "
           "most (the turn's bound %.5f)\n", name, outliers, 3u * base.count, worst, smallest_step, largest_move,
        smooth_bound);
    assert(outliers <= (uint32_t)(3u * base.count / 1000u));
    assert(smallest_step >= 0.999 && largest_move <= smooth_bound);
    /* Against a pure translation: the quarter turn against 81 unchurned grids moved in x and z. */
    churn.phase = 0.25f;
    Grid quarter;
    free(draw(smoke, &volumes, &churn, &quarter, NULL));
    double quarter_move = 0.0;
    for (size_t texel = 0u; texel < quarter.count; ++texel) {
        if (mask[texel] != 0u) {
            quarter_move = fmax(quarter_move, fabs((double)quarter.extinction[texel] - base.extinction[texel]));
        }
    }
    /* (The controls: unchurned, moved by one of the 81 offsets, and by one between them.) */
    static const float controls[2][2] = {{0.5f, -0.25f}, {0.37f, -0.62f}};
    Grid control[2];
    for (uint32_t which = 0u; which < 2u; ++which) {
        BTBHGPUSceneVolumes moved = volumes;
        moved.fields[0].noise_offset[0] += controls[which][0];
        moved.fields[0].noise_offset[2] += controls[which][1];
        free(draw(smoke, &moved, NULL, &control[which], NULL));
        assert(variant(smoke) == 0u);
    }
    double best_quarter = -1.0;
    double best_control[2] = {-1.0, -1.0};
    for (int dz = -4; dz <= 4; ++dz) {
        for (int dx = -4; dx <= 4; ++dx) {
            BTBHGPUSceneVolumes moved = volumes;
            moved.fields[0].noise_offset[0] += 0.25f * (float)dx;
            moved.fields[0].noise_offset[2] += 0.25f * (float)dz;
            Grid grid;
            free(draw(smoke, &moved, NULL, &grid, NULL));
            best_quarter = fmax(best_quarter, pearson(quarter.extinction, grid.extinction, mask, grid.count));
            for (uint32_t which = 0u; which < 2u; ++which) {
                best_control[which] =
                    fmax(best_control[which], pearson(control[which].extinction, grid.extinction, mask, grid.count));
            }
            grid_free(&grid);
        }
    }
    printf("churn, %s: the quarter turn's best correlation with 81 translations %.3f; the controls (translated, not "
           "churned) %.4f on the grid's offsets and %.3f between them; a quarter turn moves a froxel up to %.3f\n",
        name, best_quarter, best_control[0], best_control[1], quarter_move);
    assert(best_quarter <= 0.4);
    assert(best_control[0] >= 0.999 && best_control[1] >= 0.6);
    assert(quarter_move > 4.0 * smooth_bound);
    for (uint32_t which = 0u; which < 2u; ++which) {
        grid_free(&control[which]);
    }
    grid_free(&quarter);
    /* The CPU's 3D search at 1/16 turn, and its control, a pure drift. */
    BTBHGPUSceneVolumeChurn sixteenth = churn_at(1.0f / 16.0f, 1u);
    BTBHVolumeChurnUniforms block;
    btbh_volume_pack_churn(&sixteenth, NULL, 0u, 0u, &block);
    float found[3];
    double best = 0.0;
    shift_search(octaves, &block, NULL, found, &best);
    const float drift[3] = {0.5f, 0.125f, -0.375f};
    float found_drift[3];
    double best_drift = 0.0;
    shift_search(octaves, NULL, drift, found_drift, &best_drift);
    printf("churn, %s: the CPU's best shift at 1/16 turn (%.3f, %.3f, %.3f) cells, correlation %.3f; a drift of (0.5, "
           "0.125, -0.375) found at (%.3f, %.3f, %.3f), %.4f\n", name, (double)found[0], (double)found[1],
        (double)found[2], best, (double)found_drift[0], (double)found_drift[1], (double)found_drift[2], best_drift);
    assert(fabsf(found[0]) <= 0.125f && fabsf(found[1]) <= 0.125f && fabsf(found[2]) <= 0.125f);
    assert(fabsf(found_drift[0] - drift[0]) <= 0.125f && fabsf(found_drift[1] - drift[1]) <= 0.125f &&
        fabsf(found_drift[2] - drift[2]) <= 0.125f && best_drift > 0.999);
    free(mask);
    grid_free(&base);
    set_churn(smoke, NULL);
    set_volumes(smoke, NULL);
}

/* ---- Identity and the negative controls ---- */

typedef struct GridDifference {
    uint32_t texels;     /* texels whose scatter or emission bytes differ */
    float extinction;    /* the largest extinction difference */
} GridDifference;

static GridDifference grid_difference(const Grid *a, const Grid *b) {
    GridDifference difference = {0u, 0.0f};
    assert(a->count == b->count);
    for (size_t texel = 0u; texel < a->count; ++texel) {
        if (memcmp(a->scatter + texel * 8u, b->scatter + texel * 8u, 8u) != 0 ||
            memcmp(a->emission + texel * 8u, b->emission + texel * 8u, 8u) != 0) {
            difference.texels += 1u;
        }
        difference.extinction = fmaxf(difference.extinction, fabsf(a->extinction[texel] - b->extinction[texel]));
    }
    return difference;
}

/* The local volumes' own extinction (the emission texture's alpha) byte for byte. */
static uint32_t local_differences(const Grid *a, const Grid *b) {
    uint32_t count = 0u;
    for (size_t texel = 0u; texel < a->count; ++texel) {
        count += memcmp(a->emission + texel * 8u + 6u, b->emission + texel * 8u + 6u, 2u) != 0 ? 1u : 0u;
    }
    return count;
}

/* The HDR picture's bytes (the scene colour target, RGBA16F) after the last frame. */
static uint8_t *hdr_bytes(SmokeWindow *smoke) {
    SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTexture *texture = btbh_gpu_window_scene_color_texture(smoke->window, &format);
    assert(texture != NULL && format == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);
    return read_gpu_texture(smoke->window, texture, WIDTH, HEIGHT, 1u, 8u);
}

/* A frame's output (RGBA8, through the render target) and its HDR picture's bytes: the tonemap to 8 bits can hide a
   difference in the HDR target, where the ANALYTIC pass writes (review 1). */
typedef struct Picture {
    uint8_t *pixels;
    uint8_t *hdr;
} Picture;

static Picture picture_draw(SmokeWindow *smoke, const BTBHGPUSceneVolumes *volumes,
    const BTBHGPUSceneVolumeChurn *churn, Grid *grid) {
    Picture picture;
    picture.pixels = draw(smoke, volumes, churn, grid, NULL);
    picture.hdr = hdr_bytes(smoke);
    return picture;
}

static void picture_free(Picture *picture) {
    free(picture->pixels);
    free(picture->hdr);
    picture->pixels = NULL;
    picture->hdr = NULL;
}

/* The pixels whose output differs, added to *px, and those whose HDR bytes differ, added to *hdr. */
static void picture_differences(const Picture *a, const Picture *b, uint32_t *px, uint32_t *hdr) {
    *px += differing_pixels(a->pixels, b->pixels);
    for (size_t pixel = 0u; pixel < (size_t)WIDTH * HEIGHT; ++pixel) {
        *hdr += memcmp(a->hdr + pixel * 8u, b->hdr + pixel * 8u, 8u) != 0 ? 1u : 0u;
    }
}

/* Whether a point lies outside every volume of volume_list (r above 1.001 in its own frame: past the shell of an
   ellipsoid or a Gaussian, past a box's faces), worked out from the volumes as set (their half-axes along x, y and z,
   as volumes_fill makes them), not from anything the renderer packed (review 1). */
static bool outside_volumes(const float p[3]) {
    for (uint32_t index = 0u; index < 3u; ++index) {
        const BTBHGPUSceneVolume *volume = &volume_list[index];
        assert(volume->axis_x[1] == 0.0f && volume->axis_x[2] == 0.0f && volume->axis_y[0] == 0.0f &&
            volume->axis_y[2] == 0.0f && volume->axis_z[0] == 0.0f && volume->axis_z[1] == 0.0f);
        const float q[3] = {(p[0] - volume->center[0]) / volume->axis_x[0],
            (p[1] - volume->center[1]) / volume->axis_y[1], (p[2] - volume->center[2]) / volume->axis_z[2]};
        const float r = volume->shape == (uint8_t)BTBH_GPU_SCENE_VOLUME_BOX
            ? fmaxf(fabsf(q[0]), fmaxf(fabsf(q[1]), fabsf(q[2])))
            : sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
        if (r <= 1.001f) {
            return false;
        }
    }
    return true;
}

typedef struct RegionDifference {
    uint32_t outside;          /* froxels whose centre lies outside every volume */
    uint32_t outside_differ;   /* of them, those whose scatter or emission bytes differ */
    uint32_t inside_differ;    /* the others that differ */
} RegionDifference;

/* Two grids of the same camera compared froxel by froxel, outside every volume and inside one. */
static RegionDifference region_difference(SmokeWindow *smoke, const Grid *a, const Grid *b) {
    const BTBHVolumeFroxelUniforms *u = froxel_block(smoke, NULL);
    RegionDifference difference = {0u, 0u, 0u};
    for (uint32_t k = 0u; k < a->size[2]; ++k) {
        for (uint32_t j = 0u; j < a->size[1]; ++j) {
            for (uint32_t i = 0u; i < a->size[0]; ++i) {
                float p[3];
                if (!btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, a->size, u->depth,
                        (float)i + 0.5f, (float)j + 0.5f, (float)k + 0.5f, p)) {
                    continue;
                }
                const size_t texel = ((size_t)k * a->size[1] + j) * a->size[0] + i;
                const bool differ = memcmp(a->scatter + texel * 8u, b->scatter + texel * 8u, 8u) != 0 ||
                    memcmp(a->emission + texel * 8u, b->emission + texel * 8u, 8u) != 0;
                if (outside_volumes(p)) {
                    difference.outside += 1u;
                    difference.outside_differ += differ ? 1u : 0u;
                } else {
                    difference.inside_differ += differ ? 1u : 0u;
                }
            }
        }
    }
    return difference;
}

static void check_identity(SmokeWindow *smoke, BTBHGPUDevice *device) {
    BTBHGPUTexture *flat_field = heightfield_create(smoke->window, &flat);
    BTBHGPUTexture *hill_field = heightfield_create(smoke->window, &hill);
    static const uint8_t qualities[4] = {BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW,
        BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW};
    static const char *const names[4] = {"ANALYTIC", "LOW", "HIGH", "LOW with the global cap"};
    for (uint32_t which = 0u; which < 4u; ++which) {
        const uint8_t quality = qualities[which];
        const bool grid = quality >= BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
        BTBHGPUSceneVolumes plain = churn_setting(quality);
        if (which == 3u) {
            /* (The global medium's own cap: the froxel pass's global-cap variants.) */
            plain.flags |= BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
            plain.maximum_opacity = 0.4f;
            plain.global_density = 0.03f;
            plain.global_albedo[0] = 0.7f;
            plain.global_albedo[1] = 0.7f;
            plain.global_albedo[2] = 0.8f;
        }
        set_anchor(smoke, NULL);
        Grid reference_grid;
        memset(&reference_grid, 0, sizeof(reference_grid));
        Picture reference = picture_draw(smoke, &plain, NULL, grid ? &reference_grid : NULL);
        assert(variant(smoke) == 0u);
        /* Whole phases run the churn variant and draw the frame without a churn: its output, its HDR picture and its
           grid. */
        static const float whole[4] = {0.0f, 1.0f, -3.0f, 1000.0f};
        uint32_t whole_px = 0u;
        uint32_t whole_hdr = 0u;
        GridDifference whole_grid = {0u, 0.0f};
        for (uint32_t index = 0u; index < 4u; ++index) {
            const BTBHGPUSceneVolumeChurn churn = churn_at(whole[index], 1u);
            Grid frame_grid;
            Picture frame = picture_draw(smoke, &plain, &churn, grid ? &frame_grid : NULL);
            assert(variant(smoke) == 2u);
            picture_differences(&reference, &frame, &whole_px, &whole_hdr);
            if (grid) {
                const GridDifference difference = grid_difference(&reference_grid, &frame_grid);
                whole_grid.texels += difference.texels;
                whole_grid.extinction = fmaxf(whole_grid.extinction, difference.extinction);
                grid_free(&frame_grid);
            }
            picture_free(&frame);
        }
        /* A phase that turns changes the picture. */
        const BTBHGPUSceneVolumeChurn turning = churn_at(0.3f, 1u);
        uint32_t turned = 0u;
        uint32_t turned_hdr = 0u;
        Picture frame = picture_draw(smoke, &plain, &turning, NULL);
        picture_differences(&reference, &frame, &turned, &turned_hdr);
        picture_free(&frame);
        /* The controls, each against the frame without either feature: px and HDR px. */
        uint32_t cleared[2] = {0u, 0u};
        uint32_t no_noise[2] = {0u, 0u};
        uint32_t no_density[2] = {0u, 0u};
        uint32_t slab_alone[2] = {0u, 0u};
        uint32_t slab_churned[2] = {0u, 0u};
        uint32_t destroyed[2] = {0u, 0u};
        /* The churn cleared. */
        frame = picture_draw(smoke, &plain, NULL, NULL);
        picture_differences(&reference, &frame, &cleared[0], &cleared[1]);
        const uint32_t cleared_variant = variant(smoke);
        picture_free(&frame);
        /* A churn naming a field with no noise, and one naming a field with no density (field 1). */
        BTBHGPUSceneVolumes quiet = plain;
        quiet.fields[0].noise_strength = 0.0f;
        Picture quiet_reference = picture_draw(smoke, &quiet, NULL, NULL);
        frame = picture_draw(smoke, &quiet, &turning, NULL);
        picture_differences(&quiet_reference, &frame, &no_noise[0], &no_noise[1]);
        const uint32_t no_noise_variant = variant(smoke);
        picture_free(&frame);
        picture_free(&quiet_reference);
        const BTBHGPUSceneVolumeChurn second = churn_at(0.3f, 2u);
        frame = picture_draw(smoke, &plain, &second, NULL);
        picture_differences(&reference, &frame, &no_density[0], &no_density[1]);
        const uint32_t no_density_variant = variant(smoke);
        picture_free(&frame);
        /* ANCHOR_SLAB without an anchor: the level slab, the passes without the variants; with a churn, the variant's
           level slab. */
        BTBHGPUSceneVolumes slab = plain;
        slab.fields[0].flags |= BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB;
        frame = picture_draw(smoke, &slab, NULL, NULL);
        picture_differences(&reference, &frame, &slab_alone[0], &slab_alone[1]);
        const uint32_t slab_alone_variant = variant(smoke);
        picture_free(&frame);
        Picture turned_reference = picture_draw(smoke, &plain, &turning, NULL);
        frame = picture_draw(smoke, &slab, &turning, NULL);
        picture_differences(&turned_reference, &frame, &slab_churned[0], &slab_churned[1]);
        assert(variant(smoke) == 2u);
        picture_free(&frame);
        picture_free(&turned_reference);
        /* An anchor whose heightfield was destroyed. */
        BTBHGPUTexture *doomed = heightfield_create(smoke->window, &hill);
        const BTBHGPUSceneHeightLift doomed_anchor = anchor_of(doomed);
        set_anchor(smoke, &doomed_anchor);
        btbh_gpu_texture_destroy(doomed);
        assert(smoke->window->volume_anchor.heightfield == NULL);
        frame = picture_draw(smoke, &slab, NULL, NULL);
        picture_differences(&reference, &frame, &destroyed[0], &destroyed[1]);
        const uint32_t destroyed_variant = variant(smoke);
        picture_free(&frame);
        /* ANCHOR_LIFT alone runs the anchor variant, not the churn's. */
        const BTBHGPUSceneHeightLift hill_anchor = anchor_of(hill_field);
        set_anchor(smoke, &hill_anchor);
        BTBHGPUSceneVolumes lifted = plain;
        lifted.fields[0].flags |= BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
        free(draw(smoke, &lifted, NULL, NULL, NULL));
        const uint32_t lift_variant = variant(smoke);
        /* A flat heightfield at 0 under the slab: the level slab. */
        const BTBHGPUSceneHeightLift flat_anchor = anchor_of(flat_field);
        set_anchor(smoke, &flat_anchor);
        Grid flat_grid;
        frame = picture_draw(smoke, &slab, NULL, grid ? &flat_grid : NULL);
        assert(variant(smoke) == 2u);
        uint32_t flat_px = 0u;
        uint32_t flat_hdr = 0u;
        picture_differences(&reference, &frame, &flat_px, &flat_hdr);
        GridDifference flat_difference = {0u, 0.0f};
        if (grid) {
            flat_difference = grid_difference(&reference_grid, &flat_grid);
            grid_free(&flat_grid);
        }
        picture_free(&frame);
        set_anchor(smoke, NULL);
        printf("identity, %s: whole phases (0, 1, -3, 1000) from the frame without a churn (the churn variant): %u px, "
               "%u HDR px, grid %u texels (extinction up to %g); a flat heightfield at 0 under ANCHOR_SLAB %u px, %u "
               "HDR px, %u texels (%g); a phase of 0.3 %u px, %u HDR px\n", names[which], whole_px, whole_hdr,
            whole_grid.texels, (double)whole_grid.extinction, flat_px, flat_hdr, flat_difference.texels,
            (double)flat_difference.extinction, turned, turned_hdr);
        printf("identity, %s: the passes without the variants, px and HDR px each: the churn cleared %u %u, a field "
               "without noise %u %u, a field without density %u %u, ANCHOR_SLAB without an anchor %u %u (with a churn: "
               "the variant's level slab %u %u), a destroyed heightfield %u %u; variants %u %u %u %u %u; ANCHOR_LIFT "
               "alone runs variant %u\n", names[which], cleared[0], cleared[1], no_noise[0], no_noise[1],
            no_density[0], no_density[1], slab_alone[0], slab_alone[1], slab_churned[0], slab_churned[1],
            destroyed[0], destroyed[1], cleared_variant, no_noise_variant, no_density_variant, slab_alone_variant,
            destroyed_variant, lift_variant);
        assert(whole_px == 0u && whole_hdr == 0u && whole_grid.texels == 0u);
        assert(flat_px == 0u && flat_hdr == 0u && flat_difference.texels == 0u);
        assert(turned > 10000u && turned_hdr > 10000u);
        for (uint32_t kind = 0u; kind < 2u; ++kind) {
            assert(cleared[kind] == 0u && no_noise[kind] == 0u && no_density[kind] == 0u && slab_alone[kind] == 0u &&
                slab_churned[kind] == 0u && destroyed[kind] == 0u);
        }
        assert(cleared_variant == 0u && no_noise_variant == 0u && no_density_variant == 0u &&
            slab_alone_variant == 0u && destroyed_variant == 0u && lift_variant == 1u);
        if (grid && which != 3u) {
            /* Local volumes: without the bit, beside fields 0, the passes without the variants to the byte; beside a
               churning field, their own extinction to the byte; with the bit, they churn. With the bit and fields 0
               (and a clearing with it), the noisy field the churn doesn't name stays unturned: every froxel outside
               every volume's shape the unchurned frame's to the byte (review 1), inside some differ. */
            volumes_fill(0u);
            BTBHGPUSceneVolumes with_volumes = plain;
            with_volumes.volumes = volume_list;
            with_volumes.volume_count = 3u;
            Grid volume_reference;
            Picture volume_frame = picture_draw(smoke, &with_volumes, NULL, &volume_reference);
            const BTBHGPUSceneVolumeChurn none_named = churn_at(0.3f, 0u);
            uint32_t fields_zero[2] = {0u, 0u};
            frame = picture_draw(smoke, &with_volumes, &none_named, NULL);
            picture_differences(&volume_frame, &frame, &fields_zero[0], &fields_zero[1]);
            const uint32_t fields_zero_variant = variant(smoke);
            picture_free(&frame);
            Grid churned;
            free(draw(smoke, &with_volumes, &turning, &churned, NULL));
            const uint32_t own = local_differences(&volume_reference, &churned);
            const uint32_t field_moved = grid_difference(&volume_reference, &churned).texels;
            grid_free(&churned);
            volumes_fill(BTBH_GPU_SCENE_VOLUME_CHURN);
            free(draw(smoke, &with_volumes, &turning, &churned, NULL));
            const uint32_t own_churned = local_differences(&volume_reference, &churned);
            grid_free(&churned);
            /* (Volumes with the bit, the field not named: the field unturned outside them.) */
            free(draw(smoke, &with_volumes, &none_named, &churned, NULL));
            assert(variant(smoke) == 2u);
            const RegionDifference volume_region = region_difference(smoke, &volume_reference, &churned);
            grid_free(&churned);
            /* (The clearings: field 0 not named, so only the clearings' bit turns anything.) */
            volumes_fill(BTBH_GPU_SCENE_VOLUME_CLEARS);
            Grid clearing_reference;
            free(draw(smoke, &with_volumes, &none_named, &clearing_reference, NULL));
            assert(variant(smoke) == 0u);
            volumes_fill(BTBH_GPU_SCENE_VOLUME_CLEARS | BTBH_GPU_SCENE_VOLUME_CHURN);
            free(draw(smoke, &with_volumes, &none_named, &churned, NULL));
            assert(variant(smoke) == 2u);
            const RegionDifference clearing_region = region_difference(smoke, &clearing_reference, &churned);
            grid_free(&churned);
            grid_free(&clearing_reference);
            printf("identity, %s: fields 0 beside volumes without the bit %u px, %u HDR px (variant %u); beside a "
                   "churning field their own extinction %u texels off (the field's %u); with the bit %u. The field "
                   "not named in a churn frame: beside volumes with the bit, %u of %u froxels outside every volume "
                   "differ (%u inside); beside clearings with it, %u of %u (%u inside)\n", names[which],
                fields_zero[0], fields_zero[1], fields_zero_variant, own, field_moved, own_churned,
                volume_region.outside_differ, volume_region.outside, volume_region.inside_differ,
                clearing_region.outside_differ, clearing_region.outside, clearing_region.inside_differ);
            assert(fields_zero[0] == 0u && fields_zero[1] == 0u && fields_zero_variant == 0u && own == 0u &&
                field_moved > 1000u && own_churned > 100u);
            assert(volume_region.outside > volume_region.inside_differ && volume_region.outside_differ == 0u &&
                volume_region.inside_differ > 100u);
            assert(clearing_region.outside > clearing_region.inside_differ && clearing_region.outside_differ == 0u &&
                clearing_region.inside_differ > 100u);
            picture_free(&volume_frame);
            grid_free(&volume_reference);
        }
        picture_free(&reference);
        if (grid) {
            grid_free(&reference_grid);
        }
    }
    btbh_gpu_texture_destroy(flat_field);
    btbh_gpu_texture_destroy(hill_field);
    set_churn(smoke, NULL);
    set_volumes(smoke, NULL);
    (void)device;
}

/* ---- The slab hugs a ridge ---- */

#define RIDGE_BOTTOM -0.25f
#define RIDGE_TOP 0.5f

static BTBHGPUSceneVolumes ridge_slab(uint8_t quality, bool anchored) {
    BTBHGPUSceneVolumes volumes = volumes_base(quality);
    BTBHGPUSceneVolumeField *field = &volumes.fields[0];
    field->bottom = RIDGE_BOTTOM;
    field->top = RIDGE_TOP;
    field->density = 1.0f;
    field->emission[0] = 1.0f;
    field->emission[1] = 1.0f;
    field->emission[2] = 1.0f;
    field->flags = BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT | (anchored ? BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB : 0u);
    return volumes;
}

typedef struct SlabCount {
    uint32_t compared;
    uint32_t inside;      /* froxels the expectation puts in the slab */
    uint32_t edge;        /* mismatches within the filter's reach of a face */
    uint32_t hard;        /* mismatches beyond it */
    uint32_t high;        /* froxels in the slab more than 1.5 over y 0 (on the crests) */
} SlabCount;

/* Every froxel of the grid against density x [bottom <= y - L <= top] (anchored) or [bottom <= y <= top] (level), L
   the smoke's own bilinear read of the heights as halves. A mismatch within 1e-3 plus the GPU filter's reach (its 8-bit
   weights: a 256th of the four corners' range) of a face is an edge's; any other is hard. */
static SlabCount slab_count(SmokeWindow *smoke, const Grid *grid, const Terrain *terrain, bool anchored) {
    const BTBHVolumeFroxelUniforms *u = froxel_block(smoke, NULL);
    SlabCount count;
    memset(&count, 0, sizeof(count));
    for (uint32_t k = 0u; k < grid->size[2]; ++k) {
        for (uint32_t j = 0u; j < grid->size[1]; ++j) {
            for (uint32_t i = 0u; i < grid->size[0]; ++i) {
                float p[3];
                if (!btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, grid->size, u->depth,
                        (float)i + 0.5f, (float)j + 0.5f, (float)k + 0.5f, p)) {
                    continue;
                }
                float lift[3] = {0.0f, 0.0f, 0.0f};
                float range = 0.0f;
                if (anchored) {
                    terrain_lift(terrain, p[0], p[2], lift, &range);
                }
                const float height = p[1] - lift[0];
                const bool expected = height >= RIDGE_BOTTOM && height <= RIDGE_TOP;
                const bool gpu = grid->extinction[((size_t)k * grid->size[1] + j) * grid->size[0] + i] > 0.5f;
                count.compared += 1u;
                count.inside += expected ? 1u : 0u;
                count.high += expected && p[1] > 1.5f ? 1u : 0u;
                if (expected != gpu) {
                    const float band = 1.0e-3f + range / 256.0f;
                    const bool near = fabsf(height - RIDGE_BOTTOM) < band || fabsf(height - RIDGE_TOP) < band;
                    count.edge += near ? 1u : 0u;
                    count.hard += near ? 0u : 1u;
                }
            }
        }
    }
    return count;
}

static void check_ridge_grid(SmokeWindow *smoke, BTBHGPUTexture *heightfield, uint8_t quality, const char *name) {
    const BTBHGPUSceneHeightLift anchor = anchor_of(heightfield);
    set_anchor(smoke, &anchor);
    const BTBHGPUSceneVolumes anchored = ridge_slab(quality, true);
    Grid grid;
    free(draw(smoke, &anchored, NULL, &grid, NULL));
    assert(variant(smoke) == 2u);
    const SlabCount hugging = slab_count(smoke, &grid, &ridge, true);
    grid_free(&grid);
    /* The control: the same field without the bit is level, and the anchored expectation misses it. */
    const BTBHGPUSceneVolumes level = ridge_slab(quality, false);
    free(draw(smoke, &level, NULL, &grid, NULL));
    assert(variant(smoke) == 0u);
    const SlabCount level_count = slab_count(smoke, &grid, &ridge, false);
    const SlabCount level_against_anchored = slab_count(smoke, &grid, &ridge, true);
    grid_free(&grid);
    printf("ridge, %s: %u froxels against the smoke's own slab over the anchor, %u in it (%u on the crests, over 1.5), "
           "%u mismatches by a face (allowed a thousandth), %u beyond; without the bit the level slab %u and %u, and "
           "the anchored expectation misses it by %u froxels\n", name, hugging.compared, hugging.inside, hugging.high,
        hugging.edge, hugging.hard, level_count.edge, level_count.hard,
        level_against_anchored.edge + level_against_anchored.hard);
    assert(hugging.hard == 0u && hugging.edge <= hugging.compared / 1000u);
    assert(hugging.inside > 500u && hugging.high > 100u);
    assert(level_count.hard == 0u && level_count.edge <= level_count.compared / 1000u);
    assert(level_against_anchored.hard > hugging.inside / 4u);
    set_anchor(smoke, NULL);
    set_volumes(smoke, NULL);
}

/* MEDIUM, the slab beside a churning field with BY_HEIGHT over the anchor: every froxel against
   btbh_volume_medium_at_churned (the anchor and the heightfield's texels read by the smoke). */
static void check_ridge_churned(SmokeWindow *smoke, BTBHGPUTexture *heightfield) {
    const BTBHGPUSceneHeightLift anchor = anchor_of(heightfield);
    set_anchor(smoke, &anchor);
    BTBHGPUSceneVolumes volumes = ridge_slab(BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, true);
    BTBHGPUSceneVolumeField *field = &volumes.fields[1];
    field->bottom = -0.5f;
    field->top = 2.0f;
    field->top_softness = 1.0f;
    field->profile_exponent = 1.0f;
    field->density = 0.3f;
    field->emission[2] = 0.6f;
    field->noise_strength = 0.6f;
    field->noise_frequency = 0.7f;
    field->noise_offset[1] = 0.4f;
    field->flags = BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB |
        BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT;
    const BTBHGPUSceneVolumeChurn churn = churn_at(0.43f, 2u);
    Grid grid;
    free(draw(smoke, &volumes, &churn, &grid, NULL));
    assert(variant(smoke) == 2u);
    BTBHVolumeAnchorUniforms anchor_block;
    btbh_volume_pack_anchor(&anchor, heightfield->height_low, heightfield->height_high, &anchor_block);
    BTBHVolumeChurnUniforms block;
    btbh_volume_pack_churn(&churn, &anchor, COLUMNS, ROWS, &block);
    const BTBHVolumeChurnRead read = {&block, &anchor_block, terrain_texel, &ridge};
    double worst = 0.0;
    const uint32_t outliers = check_reference_grid(smoke, &grid, &read, &worst);
    printf("ridge, MEDIUM: the slab beside a churning BY_HEIGHT field over the anchor, %zu froxels against "
           "btbh_volume_medium_at_churned, %u outliers, worst %.2f of the tolerance\n", grid.count, outliers, worst);
    assert(outliers <= (uint32_t)(grid.count / 1000u));
    grid_free(&grid);
    set_churn(smoke, NULL);
    set_anchor(smoke, NULL);
    set_volumes(smoke, NULL);
}

/* ---- ANALYTIC ---- */

/* The ridge's two slabs along the view (read where the ray meets y = 0 and y = 0.5), field 1 BY_HEIGHT. */
static BTBHGPUSceneVolumes ridge_analytic(void) {
    BTBHGPUSceneVolumes volumes = volumes_base(BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC);
    static const float emissions[2][3] = {{0.9f, 0.5f, 0.2f}, {0.1f, 0.3f, 0.8f}};
    for (uint32_t index = 0u; index < 2u; ++index) {
        BTBHGPUSceneVolumeField *field = &volumes.fields[index];
        field->bottom = index == 0u ? RIDGE_BOTTOM : -1.0f;
        field->top = index == 0u ? 0.75f : 1.5f;
        field->density = index == 0u ? 0.8f : 0.4f;
        memcpy(field->emission, emissions[index], sizeof(field->emission));
        field->anchor_height = index == 0u ? 0.0f : 0.5f;
        field->flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT |
            BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB | (index == 1u ? BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT : 0u);
    }
    return volumes;
}

static void slab_pixel(const BTBHGPUSceneVolumes *volumes, const Terrain *terrain, const SmokeCamera *camera,
    const float point[3], float z, float result[4]);

/* The smoke's own closed form for one pixel of ridge_analytic: each field over the plane through its read point (where
   the ray meets y = anchor_height) tilted by the smoke's own lift there; the overlap of the ray's height over it with
   [bottom, top] (BY_HEIGHT: in height). slab_pixel over the ridge. */
static void ridge_pixel(const BTBHGPUSceneVolumes *volumes, const SmokeCamera *camera, const float point[3], float z,
    float result[4]) {
    slab_pixel(volumes, &ridge, camera, point, z, result);
}

typedef struct PixelCheck {
    uint32_t pixels;
    uint32_t compared;
    uint32_t outliers;
    double worst;
    float strongest;
} PixelCheck;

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

static void check_analytic(SmokeWindow *smoke, BTBHGPUTexture *heightfield) {
    ground_swap(smoke, mesh_create(smoke->window, NULL, RIDGE_GROUND, 0.0f));
    const SmokeCamera camera = camera_at(0.0f);
    float *opaque = NULL;
    const BTBHGPUSceneVolumes off = volumes_base(BTBH_GPU_SCENE_VOLUME_QUALITY_OFF);
    free(draw(smoke, &off, NULL, NULL, &opaque));
    const BTBHGPUSceneHeightLift anchor = anchor_of(heightfield);
    set_anchor(smoke, &anchor);
    /* The slabs along the view: every pixel against the smoke's own tilted-plane closed form. */
    const BTBHGPUSceneVolumes slabs = ridge_analytic();
    float *picture = NULL;
    free(draw(smoke, &slabs, NULL, NULL, &picture));
    assert(variant(smoke) == 2u);
    PixelCheck own;
    memset(&own, 0, sizeof(own));
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            float point[3];
            float z = 0.0f;
            if (!flat_hit(&camera, RIDGE_GROUND, (float)x + 0.5f, (float)y + 0.5f, point, &z)) {
                continue;
            }
            float result[4];
            ridge_pixel(&slabs, &camera, point, z, result);
            pixel_compare(opaque, picture, x, y, result, &own);
        }
    }
    free(picture);
    /* The control: the level slabs (without the bit) against the same closed form. */
    BTBHGPUSceneVolumes level = slabs;
    level.fields[0].flags &= (uint8_t)~BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB;
    level.fields[1].flags &= (uint8_t)~BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB;
    free(draw(smoke, &level, NULL, NULL, &picture));
    assert(variant(smoke) == 0u);
    PixelCheck level_check;
    memset(&level_check, 0, sizeof(level_check));
    for (uint32_t y = 0u; y < HEIGHT; y += 2u) {
        for (uint32_t x = 0u; x < WIDTH; x += 2u) {
            float point[3];
            float z = 0.0f;
            if (!flat_hit(&camera, RIDGE_GROUND, (float)x + 0.5f, (float)y + 0.5f, point, &z)) {
                continue;
            }
            float result[4];
            ridge_pixel(&slabs, &camera, point, z, result);
            pixel_compare(opaque, picture, x, y, result, &level_check);
        }
    }
    free(picture);
    printf("analytic: the ridge's slabs along the view, %u pixels (%u values) against the smoke's tilted-plane closed "
           "form, %u outliers, worst %.2f of the tolerance, opacity up to %.3f; the level slabs miss it on %u of %u "
           "values\n", own.pixels, own.compared, own.outliers, own.worst, (double)own.strongest, level_check.outliers,
        level_check.compared);
    assert(own.pixels > 150000u && own.outliers <= own.compared / 1000u && own.strongest > 0.4f);
    assert(level_check.outliers > level_check.compared / 10u);
    /* The churn, ANCHOR_LIFT, ANCHOR_SLAB and BY_HEIGHT together: every pixel against btbh_volume_analytic_churned. */
    BTBHGPUSceneVolumes together = slabs;
    for (uint32_t index = 0u; index < 2u; ++index) {
        BTBHGPUSceneVolumeField *field = &together.fields[index];
        field->flags |= BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
        field->noise_strength = index == 0u ? 0.6f : 0.4f;
        field->noise_frequency = index == 0u ? 0.5f : 0.9f;
        field->noise_offset[0] = 0.2f * (float)index;
    }
    together.fields[0].flags |= BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT;
    const BTBHGPUSceneVolumeChurn churn = churn_at(0.37f, 3u);
    free(draw(smoke, &together, &churn, NULL, &picture));
    assert(variant(smoke) == 2u);
    const BTBHVolumeAnalyticUniforms *analytic = analytic_block(smoke);
    BTBHVolumeAnchorUniforms anchor_block;
    btbh_volume_pack_anchor(&anchor, heightfield->height_low, heightfield->height_high, &anchor_block);
    BTBHVolumeChurnUniforms block;
    btbh_volume_pack_churn(&churn, &anchor, COLUMNS, ROWS, &block);
    const BTBHVolumeChurnRead read = {&block, &anchor_block, terrain_texel, &ridge};
    PixelCheck reference;
    memset(&reference, 0, sizeof(reference));
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            float point[3];
            float z = 0.0f;
            if (!flat_hit(&camera, RIDGE_GROUND, (float)x + 0.5f, (float)y + 0.5f, point, &z)) {
                continue;
            }
            float result[4];
            btbh_volume_analytic_churned(analytic, &read, point, z, no_field, NULL, result);
            pixel_compare(opaque, picture, x, y, result, &reference);
        }
    }
    free(picture);
    /* The control: the reference without the churn misses the churned picture. */
    free(draw(smoke, &together, NULL, NULL, &picture));
    PixelCheck unchurned;
    memset(&unchurned, 0, sizeof(unchurned));
    const BTBHVolumeChurnRead plain_read = {NULL, &anchor_block, terrain_texel, &ridge};
    (void)plain_read;
    free(picture);
    free(draw(smoke, &together, &churn, NULL, &picture));
    {
        BTBHVolumeChurnUniforms still;
        btbh_volume_pack_churn(NULL, &anchor, COLUMNS, ROWS, &still);
        const BTBHVolumeChurnRead still_read = {&still, &anchor_block, terrain_texel, &ridge};
        for (uint32_t y = 0u; y < HEIGHT; y += 2u) {
            for (uint32_t x = 0u; x < WIDTH; x += 2u) {
                float point[3];
                float z = 0.0f;
                if (!flat_hit(&camera, RIDGE_GROUND, (float)x + 0.5f, (float)y + 0.5f, point, &z)) {
                    continue;
                }
                float result[4];
                btbh_volume_analytic_churned(analytic, &still_read, point, z, no_field, NULL, result);
                pixel_compare(opaque, picture, x, y, result, &unchurned);
            }
        }
    }
    free(picture);
    printf("analytic: the churn, ANCHOR_LIFT, ANCHOR_SLAB and BY_HEIGHT together, %u values against "
           "btbh_volume_analytic_churned, %u outliers, worst %.2f of the tolerance; the reference without the turn "
           "misses %u of %u\n", reference.compared, reference.outliers, reference.worst, unchurned.outliers,
        unchurned.compared);
    assert(reference.pixels > 150000u && reference.outliers <= reference.compared / 1000u);
    assert(unchurned.outliers > unchurned.compared / 20u);
    free(opaque);
    set_churn(smoke, NULL);
    set_anchor(smoke, NULL);
    set_volumes(smoke, NULL);
    ground_swap(smoke, mesh_create(smoke->window, NULL, FLOOR_Y, 0.0f));
}

/* ---- The slab off the heightfield (review 1; per axis, the delta review) ---- */

/* Heights that slope to the lattice's edges along one axis and along the other too: 0.25 a unit along x and 0.05
   along z (-6 + 0.05 z at x -12, 0.05 z at x 12), their samples 0.125 apart along x and a unit along z; and 0.1 a unit
   along z and 0.1 along x (-8 + 0.1 x at z -24, -4.8 + 0.1 x at z 8), a unit apart along x and 0.125 along z. Past
   an edge the clamped read is level across it and keeps its slope along it: a BY_HEIGHT slab there takes the slope
   along the edge and none across. A rule that zeroed both slopes past either edge, or read the half texel in u for v's
   and in v for u's (0.5 / 193 against 0.5 / 33, 0.5 / 25 against 0.5 / 257: they part by 0.3 to 0.4 units at the
   edges), gives other froxels and pixels. */
static Terrain edge_x;
static Terrain edge_z;

static float edge_x_height(float x, float z) {
    return 0.25f * x + 0.05f * z - 3.0f;
}

static float edge_z_height(float x, float z) {
    return 0.1f * (z + 24.0f) - 8.0f + 0.1f * x;
}

#define EDGE_BOTTOM -1.0f
#define EDGE_TOP 2.0f
#define EDGE_DENSITY 0.25f

/* The slab over the anchor, unlit, BY_HEIGHT when by_height; along the view at ANALYTIC, read where the ray meets
   y = anchor_height. */
static BTBHGPUSceneVolumes edge_slab(uint8_t quality, bool by_height, float anchor_height) {
    BTBHGPUSceneVolumes volumes = volumes_base(quality);
    volumes.far_distance = 60.0f;
    BTBHGPUSceneVolumeField *field = &volumes.fields[0];
    field->bottom = EDGE_BOTTOM;
    field->top = EDGE_TOP;
    field->density = EDGE_DENSITY;
    field->anchor_height = anchor_height;
    field->emission[0] = 1.0f;
    field->emission[1] = 0.8f;
    field->emission[2] = 0.6f;
    field->flags = BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB |
        (by_height ? BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT : 0u) |
        (quality == BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC ? BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW : 0u);
    return volumes;
}

/* Where a world (x, z) lies along `axis` (0: x, 1: z): 0 past the lattice's edge (a centimetre out), 1 on it within a
   unit of an edge (where a half texel read in the other axis' place would put the edge), 2 elsewhere on it, 3 within a
   centimetre of any edge, along either axis (skipped: the GPU's u and v and the smoke's x and z may round to either
   side there). */
static uint32_t edge_place(uint32_t axis, float x, float z) {
    if (fabsf(x - X0) < 0.01f || fabsf(x - X1) < 0.01f || fabsf(z - Z0) < 0.01f || fabsf(z - Z1) < 0.01f) {
        return 3u;
    }
    const float value = axis == 0u ? x : z;
    const float low = axis == 0u ? X0 : Z0;
    const float high = axis == 0u ? X1 : Z1;
    if (value < low - 0.01f || value > high + 0.01f) {
        return 0u;
    }
    if (value < low + 0.01f || value > high - 0.01f) {
        return 3u;
    }
    return value < low + 1.0f || value > high - 1.0f ? 1u : 2u;
}

/* The slab's extinction at p as the smoke works it out on its own: density x [bottom <= y - L <= top], BY_HEIGHT
   times |d.y - (dL/dx d.x + dL/dz d.z)| / |d|, L and its slopes from terrain_lift (level across a lattice edge past
   it, its slope along the edge kept). *face: p lies within the filter's reach of a face (a 256th of the four corners'
   range, and a millimetre). *across and *both: what the edge texels' slope across the edge (the rule before review
   1), and zeroing both slopes past either edge, would give. */
static float edge_expected(const Terrain *terrain, const float camera[3], const float p[3], bool *face, float *across,
    float *both) {
    float lift[3];
    float range = 0.0f;
    terrain_lift(terrain, p[0], p[2], lift, &range);
    const float height = p[1] - lift[0];
    const float band = 1.0e-3f + range / 256.0f;
    *face = fabsf(height - EDGE_BOTTOM) < band || fabsf(height - EDGE_TOP) < band;
    if (!(height >= EDGE_BOTTOM && height <= EDGE_TOP)) {
        *across = 0.0f;
        *both = 0.0f;
        return 0.0f;
    }
    const float d[3] = {p[0] - camera[0], p[1] - camera[1], p[2] - camera[2]};
    const float length = sqrtf(btbh_volume_dot3(d, d));
    /* (The clamped texel's own slopes, which the rule before review 1 read wherever p lies.) */
    float texel[3];
    terrain_sample(terrain, (p[0] - X0) / terrain->step_x, (p[2] - Z0) / terrain->step_z, texel, NULL);
    const float raw[2] = {texel[1] / terrain->step_x, texel[2] / terrain->step_z};
    const bool past = p[0] < X0 || p[0] > X1 || p[2] < Z0 || p[2] > Z1;
    *across = EDGE_DENSITY * fabsf(d[1] - (raw[0] * d[0] + raw[1] * d[2])) / length;
    *both = EDGE_DENSITY * fabsf(d[1] - (past ? 0.0f : lift[1] * d[0] + lift[2] * d[2])) / length;
    return EDGE_DENSITY * fabsf(d[1] - (lift[1] * d[0] + lift[2] * d[2])) / length;
}

/* One field's pixel along the view (read where its ray meets y = anchor_height) over the plane through the read point
   tilted by the smoke's own lift there, in closed form: each field's overlap with [bottom, top] in height over that
   plane (BY_HEIGHT: in height, else in length), its emission unlit. Field 1 may be empty. */
static void slab_pixel(const BTBHGPUSceneVolumes *volumes, const Terrain *terrain, const SmokeCamera *camera,
    const float point[3], float z, float result[4]) {
    const float *c = camera->position;
    float d[3] = {point[0] - c[0], point[1] - c[1], point[2] - c[2]};
    const float distance = sqrtf(btbh_volume_dot3(d, d));
    d[0] /= distance;
    d[1] /= distance;
    d[2] /= distance;
    const float per_depth = distance / z;
    const float end = z < volumes->far_distance ? z : volumes->far_distance;
    const float length = (end - volumes->near_distance) * per_depth;
    const float start[3] = {c[0] + d[0] * volumes->near_distance * per_depth,
        c[1] + d[1] * volumes->near_distance * per_depth, c[2] + d[2] * volumes->near_distance * per_depth};
    float optical[2] = {0.0f, 0.0f};
    for (uint32_t index = 0u; index < 2u; ++index) {
        const BTBHGPUSceneVolumeField *field = &volumes->fields[index];
        if (!(field->density > 0.0f)) {
            continue;
        }
        const float t = (field->anchor_height - c[1]) / (point[1] - c[1]);
        const float read[2] = {t > 0.0f ? c[0] + (point[0] - c[0]) * t : point[0],
            t > 0.0f ? c[2] + (point[2] - c[2]) * t : point[2]};
        float lift[3];
        terrain_lift(terrain, read[0], read[1], lift, NULL);
        const float h0 = start[1] - (lift[0] + lift[1] * (start[0] - read[0]) + lift[2] * (start[2] - read[1]));
        const float rise = d[1] - (lift[1] * d[0] + lift[2] * d[2]);
        float overlap = 0.0f;
        if (fabsf(rise) < 1.0e-5f) {
            overlap = h0 >= field->bottom && h0 <= field->top ? length : 0.0f;
        } else {
            float sa = (field->bottom - h0) / rise;
            float sb = (field->top - h0) / rise;
            if (sa > sb) {
                const float swap = sa;
                sa = sb;
                sb = swap;
            }
            overlap = fmaxf(0.0f, fminf(sb, length) - fmaxf(sa, 0.0f));
        }
        optical[index] = field->density * overlap;
        if ((field->flags & BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT) != 0u) {
            optical[index] *= fabsf(rise);
        }
    }
    const float total = optical[0] + optical[1];
    result[3] = expf(-total);
    for (int channel = 0; channel < 3; ++channel) {
        result[channel] = total > 0.0f
            ? (1.0f - result[3]) * (optical[0] * volumes->fields[0].emission[channel] +
                optical[1] * volumes->fields[1].emission[channel]) / total
            : 0.0f;
    }
}

typedef struct EdgeCount {
    uint32_t compared[3];    /* by place: past an edge, within a unit inside one, elsewhere on the lattice */
    uint32_t in_slab[3];
    uint32_t face[3];        /* mismatches within the filter's reach of a face */
    uint32_t hard[3];        /* mismatches beyond it */
    uint32_t across;         /* past an edge, froxels the edge texels' slope across it would put out of tolerance */
    uint32_t both;           /* past an edge, froxels zeroing both slopes there would have */
} EdgeCount;

static void check_off_map(SmokeWindow *smoke, uint32_t axis) {
    const Terrain *terrain = axis == 0u ? &edge_x : &edge_z;
    const char *name = axis == 0u ? "x" : "z";
    BTBHGPUTexture *heightfield = heightfield_create(smoke->window, terrain);
    const BTBHGPUSceneHeightLift anchor = anchor_of(heightfield);
    set_anchor(smoke, &anchor);
    /* MEDIUM's grid, BY_HEIGHT: every froxel against the smoke's own computation, by where it lies. */
    const BTBHGPUSceneVolumes slab = edge_slab(BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, true, 0.0f);
    Grid grid;
    free(draw(smoke, &slab, NULL, &grid, NULL));
    assert(variant(smoke) == 2u);
    const BTBHVolumeFroxelUniforms *u = froxel_block(smoke, NULL);
    const float camera[3] = {u->camera_position[0], u->camera_position[1], u->camera_position[2]};
    EdgeCount count;
    memset(&count, 0, sizeof(count));
    for (uint32_t k = 0u; k < grid.size[2]; ++k) {
        for (uint32_t j = 0u; j < grid.size[1]; ++j) {
            for (uint32_t i = 0u; i < grid.size[0]; ++i) {
                float p[3];
                if (!btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, grid.size, u->depth,
                        (float)i + 0.5f, (float)j + 0.5f, (float)k + 0.5f, p)) {
                    continue;
                }
                const uint32_t place = edge_place(axis, p[0], p[2]);
                if (place == 3u) {
                    continue;
                }
                bool face = false;
                float across = 0.0f;
                float both = 0.0f;
                const float expected =
                    btbh_volume_round_half(edge_expected(terrain, camera, p, &face, &across, &both));
                const float gpu = grid.extinction[((size_t)k * grid.size[1] + j) * grid.size[0] + i];
                const float allowed = 3.0e-3f * expected + 2.0e-4f;
                count.compared[place] += 1u;
                count.in_slab[place] += expected > 0.0f ? 1u : 0u;
                if (fabsf(gpu - expected) > allowed) {
                    count.face[place] += face ? 1u : 0u;
                    count.hard[place] += face ? 0u : 1u;
                }
                if (place == 0u && expected > 0.0f && !face) {
                    count.across += fabsf(btbh_volume_round_half(across) - expected) > allowed ? 1u : 0u;
                    count.both += fabsf(btbh_volume_round_half(both) - expected) > allowed ? 1u : 0u;
                }
            }
        }
    }
    grid_free(&grid);
    const uint32_t compared = count.compared[0] + count.compared[1] + count.compared[2];
    const uint32_t faces = count.face[0] + count.face[1] + count.face[2];
    printf("off the heightfield along %s, MEDIUM, BY_HEIGHT, every froxel against the smoke's own per-axis lift: past "
           "the edges %u in the slab (%u compared), within a unit inside them %u (%u), elsewhere %u (%u); mismatches "
           "beyond the faces %u, %u, %u, by a face %u in all; past the edges the edge texels' slope across would have "
           "put %u out, both slopes zeroed %u\n", name, count.in_slab[0], count.compared[0], count.in_slab[1],
        count.compared[1], count.in_slab[2], count.compared[2], count.hard[0], count.hard[1], count.hard[2], faces,
        count.across, count.both);
    assert(count.hard[0] == 0u && count.hard[1] == 0u && count.hard[2] == 0u && faces <= compared / 1000u);
    assert(count.in_slab[0] > 1000u && count.in_slab[1] > 200u && count.in_slab[2] > 1000u);
    assert(count.across > count.in_slab[0] / 2u && count.both > count.in_slab[0] / 3u);
    /* ANALYTIC, along the view, every pixel against the smoke's closed form over its read point's tilted plane, by
       where the read point lies (along x read where the ray meets y = 0; along z, whose far edge no ray reaches at
       y = 0, where it meets y = -10). Grounds wide past the lattice: without BY_HEIGHT under the slab (every ray
       crosses it whole, whose length the tilt changes); with BY_HEIGHT a ground inside the slab past each edge the
       camera reads past (a whole crossing counts the slab's height whatever the tilt: the ray must end inside it). */
    static const uint32_t mode_count[2] = {3u, 2u};
    static const float reads[2] = {0.0f, -10.0f};
    static const bool by_heights[2][3] = {{false, true, true}, {false, true, false}};
    static const float grounds[2][3] = {{-9.0f, 0.5f, -5.5f}, {-11.0f, -7.5f, 0.0f}};
    static const char *const modes[2][3] = {{"without BY_HEIGHT", "BY_HEIGHT over a ground in the high edge's slab",
        "BY_HEIGHT over a ground in the low edge's slab"}, {"without BY_HEIGHT",
        "BY_HEIGHT over a ground in the far edge's slab", ""}};
    const SmokeCamera view = camera_at(0.0f);
    for (uint32_t mode = 0u; mode < mode_count[axis]; ++mode) {
        const float ground = grounds[axis][mode];
        ground_swap(smoke, mesh_create(smoke->window, NULL, ground, 40.0f));
        const BTBHGPUSceneVolumes off = volumes_base(BTBH_GPU_SCENE_VOLUME_QUALITY_OFF);
        float *opaque = NULL;
        free(draw(smoke, &off, NULL, NULL, &opaque));
        const BTBHGPUSceneVolumes along =
            edge_slab(BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, by_heights[axis][mode], reads[axis]);
        float *picture = NULL;
        free(draw(smoke, &along, NULL, NULL, &picture));
        assert(variant(smoke) == 2u);
        PixelCheck checks[3];
        memset(checks, 0, sizeof(checks));
        for (uint32_t y = 0u; y < HEIGHT; ++y) {
            for (uint32_t x = 0u; x < WIDTH; ++x) {
                BTBHVolumeRay ray;
                if (!pixel_ray(&view, (float)x + 0.5f, (float)y + 0.5f, &ray)) {
                    continue;
                }
                /* (The ground's point, within the wide ground, and the read point where the ray meets the read
                   plane.) */
                const float t = (ground - ray.origin[1]) / ray.direction[1];
                const float point[3] = {ray.origin[0] + ray.direction[0] * t, ground,
                    ray.origin[2] + ray.direction[2] * t};
                if (point[0] < X0 - 39.0f || point[0] > X1 + 39.0f || point[2] < Z0 - 39.0f ||
                    point[2] > Z1 + 39.0f) {
                    continue;
                }
                const float z = btbh_volume_view_depth(view.view_projection, point);
                if (!(z < 0.97f * CAMERA_FAR)) {
                    continue;
                }
                const float r = (reads[axis] - ray.origin[1]) / ray.direction[1];
                const uint32_t place = edge_place(axis, ray.origin[0] + ray.direction[0] * r,
                    ray.origin[2] + ray.direction[2] * r);
                if (place == 3u) {
                    continue;
                }
                float result[4];
                slab_pixel(&along, terrain, &view, point, z, result);
                pixel_compare(opaque, picture, x, y, result, &checks[place]);
            }
        }
        printf("off the heightfield along %s, ANALYTIC, %s: every pixel against the smoke's closed form, read past "
               "the edges %u (%u outliers, worst %.2f of the tolerance), within a unit inside them %u (%u, %.2f), "
               "elsewhere %u (%u, %.2f); opacity up to %.3f\n", name, modes[axis][mode], checks[0].pixels,
            checks[0].outliers,
            checks[0].worst, checks[1].pixels, checks[1].outliers, checks[1].worst, checks[2].pixels,
            checks[2].outliers, checks[2].worst,
            (double)fmaxf(checks[0].strongest, fmaxf(checks[1].strongest, checks[2].strongest)));
        for (uint32_t place = 0u; place < 3u; ++place) {
            assert(checks[place].outliers <= checks[place].compared / 1000u);
        }
        assert(checks[0].pixels > 1000u && checks[1].pixels > 300u && checks[0].strongest > 0.2f);
        free(opaque);
        free(picture);
    }
    ground_swap(smoke, mesh_create(smoke->window, NULL, FLOOR_Y, 0.0f));
    set_anchor(smoke, NULL);
    set_volumes(smoke, NULL);
    btbh_gpu_texture_destroy(heightfield);
}

/* ---- BY_HEIGHT over the anchor ---- */

/* Where the ray through pixel point (x, y) meets the hill (the smoke's own lift, marched in steps of 2 cm and refined),
   within the lattice (a unit in); false where it doesn't. */
static bool hill_hit(const SmokeCamera *camera, float x, float y, float point[3], float direction[3]) {
    BTBHVolumeRay ray;
    if (!pixel_ray(camera, x, y, &ray)) {
        return false;
    }
    const float *o = ray.origin;
    const float *d = ray.direction;
    float t = (3.0f - o[1]) / d[1];
    float lift[3];
    terrain_lift(&hill, o[0] + d[0] * t, o[2] + d[2] * t, lift, NULL);
    float previous = o[1] + d[1] * t - lift[0];
    if (!(previous > 0.0f)) {
        return false;
    }
    for (uint32_t step = 0u; step < 4000u; ++step) {
        const float next = t + 0.02f;
        terrain_lift(&hill, o[0] + d[0] * next, o[2] + d[2] * next, lift, NULL);
        const float above = o[1] + d[1] * next - lift[0];
        if (above <= 0.0f) {
            float a = t;
            float b = next;
            for (int refine = 0; refine < 30; ++refine) {
                const float m = 0.5f * (a + b);
                terrain_lift(&hill, o[0] + d[0] * m, o[2] + d[2] * m, lift, NULL);
                if (o[1] + d[1] * m - lift[0] > 0.0f) {
                    a = m;
                } else {
                    b = m;
                }
            }
            point[0] = o[0] + d[0] * b;
            point[1] = o[1] + d[1] * b;
            point[2] = o[2] + d[2] * b;
            memcpy(direction, d, 3u * sizeof(float));
            return point[0] > X0 + 1.0f && point[0] < X1 - 1.0f && point[2] > Z0 + 1.0f && point[2] < Z1 - 1.0f;
        }
        t = next;
        previous = above;
    }
    return false;
}

typedef struct FaceStats {
    double sum[3];          /* the measured transmittance's sum: the camera-facing face, the far face, the floor */
    double world_sum[3];    /* what world |y| would give there (the CPU's) */
    double worst[3];        /* the largest |measured - expected| */
    uint32_t count[3];
} FaceStats;

/* Each sampled pixel's transmittance down to the hill (the picture over the opaque picture: the field unlit and black),
   by the face its ground point lies on (the slope along the view above 0.12, below -0.12, or the slope under 0.03). */
static FaceStats face_stats(const float *opaque, const float *picture, float expected, float density, float depth) {
    const SmokeCamera camera = camera_at(0.0f);
    FaceStats stats;
    memset(&stats, 0, sizeof(stats));
    for (uint32_t y = 1u; y < HEIGHT; y += 3u) {
        for (uint32_t x = 1u; x < WIDTH; x += 3u) {
            float point[3];
            float d[3];
            if (!hill_hit(&camera, (float)x + 0.5f, (float)y + 0.5f, point, d)) {
                continue;
            }
            float lift[3];
            terrain_lift(&hill, point[0], point[2], lift, NULL);
            const float horizontal = sqrtf(d[0] * d[0] + d[2] * d[2]);
            const float along = (lift[1] * d[0] + lift[2] * d[2]) / horizontal;
            const float slope = sqrtf(lift[1] * lift[1] + lift[2] * lift[2]);
            int face = -1;
            if (along > 0.12f) {
                face = 0;
            } else if (along < -0.12f) {
                face = 1;
            } else if (slope < 0.03f) {
                face = 2;
            }
            if (face < 0) {
                continue;
            }
            const size_t at = ((size_t)y * WIDTH + x) * 4u + 1u;
            if (!(opaque[at] > 0.1f)) {
                continue;
            }
            const float measured = picture[at] / opaque[at];
            const float rise = d[1] - (lift[1] * d[0] + lift[2] * d[2]);
            const float world = expf(-density * depth * fabsf(d[1]) / fabsf(rise));
            stats.sum[face] += measured;
            stats.world_sum[face] += world;
            stats.worst[face] = fmax(stats.worst[face], fabs((double)(measured - expected)));
            stats.count[face] += 1u;
        }
    }
    return stats;
}

static void check_by_height(SmokeWindow *smoke, BTBHGPUTexture *heightfield) {
    ground_swap(smoke, mesh_create(smoke->window, hill.held, 0.0f, 0.0f));
    const BTBHGPUSceneHeightLift anchor = anchor_of(heightfield);
    const BTBHGPUSceneVolumes off = volumes_base(BTBH_GPU_SCENE_VOLUME_QUALITY_OFF);
    float *opaque = NULL;
    free(draw(smoke, &off, NULL, NULL, &opaque));
    set_anchor(smoke, &anchor);
    /* ANALYTIC: along the view, read on the ground (ANCHOR_LIFT), the slab from 1 under the ground to 0.5 over it,
       density 1: every ray down to the ground takes 0.5 of optical depth. MEDIUM: the storm's way, not along the
       view, the slab to 2 over the ground at density 0.25. */
    static const uint8_t qualities[2] = {BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM};
    static const float tops[2] = {0.5f, 2.0f};
    static const float densities[2] = {1.0f, 0.25f};
    static const char *const face_names[3] = {"the camera-facing face", "the far face", "the floor"};
    const float expected = expf(-0.5f);
    for (uint32_t which = 0u; which < 2u; ++which) {
        BTBHGPUSceneVolumes volumes = volumes_base(qualities[which]);
        BTBHGPUSceneVolumeField *field = &volumes.fields[0];
        field->bottom = -1.0f;
        field->top = tops[which];
        field->density = densities[which];
        field->flags = BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT | BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT |
            BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB |
            (which == 0u ? BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT : 0u);
        float *picture = NULL;
        free(draw(smoke, &volumes, NULL, NULL, &picture));
        assert(variant(smoke) == 2u);
        const FaceStats stats = face_stats(opaque, picture, expected, densities[which], tops[which]);
        double means[3];
        double world_means[3];
        double lowest = 1.0;
        double highest = 0.0;
        double world_lowest = 1.0;
        double world_highest = 0.0;
        for (int face = 0; face < 3; ++face) {
            assert(stats.count[face] > 200u);
            means[face] = stats.sum[face] / (double)stats.count[face];
            world_means[face] = stats.world_sum[face] / (double)stats.count[face];
            lowest = fmin(lowest, means[face]);
            highest = fmax(highest, means[face]);
            world_lowest = fmin(world_lowest, world_means[face]);
            world_highest = fmax(world_highest, world_means[face]);
        }
        printf("BY_HEIGHT over the anchor, %s: the transmittance down to the ground (e^-0.5 = %.4f) on %s %.4f (%u "
               "pixels, worst %.4f off), %s %.4f (%u, %.4f), %s %.4f (%u, %.4f): a spread of %.4f; world |y| would "
               "give %.4f, %.4f and %.4f (a spread of %.4f)\n", which == 0u ? "ANALYTIC" : "MEDIUM", (double)expected,
            face_names[0], means[0], stats.count[0], stats.worst[0], face_names[1], means[1], stats.count[1],
            stats.worst[1], face_names[2], means[2], stats.count[2], stats.worst[2], highest - lowest,
            world_means[0], world_means[1], world_means[2], world_highest - world_lowest);
        if (which == 0u) {
            for (int face = 0; face < 3; ++face) {
                assert(fabs(means[face] - (double)expected) <= 0.01 && stats.worst[face] <= 0.03);
            }
        } else {
            /* (The grid's bound, set by the first run: its froxels sample the slab's 2-unit depth over the ground at
               their centres, each face within 0.03 of e^-0.5 and the faces within 0.03 of each other.) */
            for (int face = 0; face < 3; ++face) {
                assert(fabs(means[face] - (double)expected) <= 0.03);
            }
            assert(highest - lowest <= 0.03);
        }
        /* (World |y| would part the faces by more than either bound: the check can fail.) */
        assert(world_highest - world_lowest > 0.05);
        free(picture);
    }
    free(opaque);
    set_anchor(smoke, NULL);
    set_volumes(smoke, NULL);
    ground_swap(smoke, mesh_create(smoke->window, NULL, FLOOR_Y, 0.0f));
}

/* ---- Refusals ---- */

static void refuse(SmokeWindow *smoke, const BTBHGPUSceneVolumeChurn *churn, const char *needle) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_volume_churn(smoke->window, churn, &report);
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

static void check_refusals(SmokeWindow *smoke) {
    const BTBHGPUSceneVolumes volumes = churn_setting(BTBH_GPU_SCENE_VOLUME_QUALITY_LOW);
    const BTBHGPUSceneVolumeChurn churn = churn_at(0.3f, 1u);
    uint8_t *reference = draw(smoke, &volumes, &churn, NULL, NULL);
    uint32_t refused = 0u;
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volume_churn(NULL, &churn, &report) == BTBH_GPU_INVALID_ARGUMENT &&
        strstr(report.message, "NULL") != NULL);
    assert(btbh_gpu_window_scene_set_volume_churn(NULL, NULL, NULL) == BTBH_GPU_INVALID_ARGUMENT);
    refused += 2u;
    BTBHGPUSceneVolumeChurn bad = churn;
    static const float not_finite[3] = {NAN, INFINITY, -INFINITY};
    for (uint32_t index = 0u; index < 3u; ++index) {
        bad = churn;
        bad.phase = not_finite[index];
        refuse(smoke, &bad, "phase is not finite");
        refused += 1u;
    }
    static const uint8_t masks[3] = {4u, 0x80u, 0x07u};
    for (uint32_t index = 0u; index < 3u; ++index) {
        bad = churn;
        bad.fields = masks[index];
        refuse(smoke, &bad, "fields has a bit above 1");
        refused += 1u;
    }
    bad = churn;
    bad.flags = 1u;
    refuse(smoke, &bad, "flags is not 0");
    bad = churn;
    bad.reserved16 = 1u;
    refuse(smoke, &bad, "reserved16 is not 0");
    refused += 2u;
    for (uint32_t index = 0u; index < 6u; ++index) {
        bad = churn;
        bad.reserved[index] = 1u;
        refuse(smoke, &bad, "reserved is not 0");
        refused += 1u;
    }
    /* (Each kept the churn it had: the same frame.) */
    const Shot shot = {&shaders, 0u};
    uint8_t *frame = frame_pixels(smoke, &shot, NULL);
    const uint32_t kept = differing_pixels(reference, frame);
    assert(kept == 0u && variant(smoke) == 2u);
    free(frame);
    free(reference);
    /* The new bits: field bit 7 and volume bits 6 and 7 refused (since 0.33.0 bit 6 is CLEARS_SHARE, refused without
       CLEARS); ANCHOR_SLAB alone or with every other bit, and a volume's CHURN, taken. */
    BTBHGPUSceneVolumes wrong = volumes;
    wrong.fields[0].flags = 0x80u;
    refuse_volumes(smoke, &wrong, "Volume field 0: flags has an unknown bit");
    wrong = volumes;
    wrong.fields[1].flags = 0x80u | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB;
    refuse_volumes(smoke, &wrong, "Volume field 1: flags has an unknown bit");
    volumes_fill(0x40u);
    wrong = volumes;
    wrong.volumes = volume_list;
    wrong.volume_count = 3u;
    refuse_volumes(smoke, &wrong, "Volume 0: flags has CLEARS_SHARE without CLEARS");
    volumes_fill(0x80u | BTBH_GPU_SCENE_VOLUME_CHURN);
    refuse_volumes(smoke, &wrong, "Volume 0: flags has an unknown bit");
    refused += 4u;
    BTBHGPUSceneVolumes right = volumes;
    right.fields[0].flags = BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB;
    set_volumes(smoke, &right);
    right.fields[0].flags = 0x7fu;
    set_volumes(smoke, &right);
    volumes_fill(BTBH_GPU_SCENE_VOLUME_CHURN | BTBH_GPU_SCENE_VOLUME_CLEARS | BTBH_GPU_SCENE_VOLUME_HERO);
    right.volumes = volume_list;
    right.volume_count = 3u;
    set_volumes(smoke, &right);
    set_churn(smoke, NULL);
    set_volumes(smoke, NULL);
    printf("refusals: %u (a NULL window, a phase NaN or infinite, field bits above 1, flags, reserved16, each reserved "
           "word, field bit 7, volume bits 6 and 7), the churn kept (%u px); ANCHOR_SLAB alone and with every bit, a "
           "volume's CHURN, taken\n", refused, kept);
}

/* ---- Prewarm ---- */

/* The lazy creation log's entries of the volumes since the last call; *churn those of a churn variant. */
static uint32_t volume_entries(BTBHGPUWindow *window, uint32_t *churn, bool print) {
    BTBHGPULazyCreationEntry entries[64];
    uint32_t found = 0u;
    *churn = 0u;
    for (;;) {
        uint32_t count = 0u;
        assert(btbh_gpu_window_lazy_creation_report(window, entries, 64u, &count) == BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            if (strstr(entries[index].name, "volume") != NULL) {
                found += 1u;
                *churn += strstr(entries[index].name, "anchor_churn") != NULL ? 1u : 0u;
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
    static const uint8_t qualities[4] = {BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW,
        BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM};
    static const char *const names[4] = {"ANALYTIC", "LOW", "MEDIUM", "MEDIUM with the global cap"};
    for (uint32_t which = 0u; which < 4u; ++which) {
        for (uint32_t prewarmed = 0u; prewarmed < 2u; ++prewarmed) {
            SmokeWindow smoke = open_window(device, "BTBH volume churn smoke (prewarm)");
            BTBHGPUTexture *heightfield = heightfield_create(smoke.window, &hill);
            const BTBHGPUSceneHeightLift anchor = anchor_of(heightfield);
            set_anchor(&smoke, &anchor);
            BTBHGPUSceneVolumes volumes = churn_setting(qualities[which]);
            volumes.fields[0].flags |= BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB;
            if (which == 3u) {
                volumes.flags |= BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
                volumes.maximum_opacity = 0.4f;
                volumes.global_density = 0.03f;
            }
            set_volumes(&smoke, &volumes);
            /* (The prewarm at phase 0; the frames after it turn.) */
            BTBHGPUSceneVolumeChurn churn = churn_at(0.0f, 1u);
            set_churn(&smoke, &churn);
            btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
            const BTBHGPUSceneLighting lighting = lighting_plain();
            const BTBHGPUScenePost post = post_plain();
            const BTBHGPUSceneGeometryBatch batch = ground_batch(&smoke);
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
            uint32_t churned = 0u;
            (void)volume_entries(smoke.window, &churned, false);
            churn.phase = 0.21f;
            set_churn(&smoke, &churn);
            Shot shot = {&shaders, 0u};
            free(frame_pixels(&smoke, &shot, NULL));
            assert(variant(&smoke) == 2u);
            shot.views = 2u;
            churn.phase = 0.22f;
            set_churn(&smoke, &churn);
            free(frame_pixels(&smoke, &shot, NULL));
            const uint32_t made = volume_entries(smoke.window, &churned, prewarmed == 0u);
            printf("prewarm, %s, %s: the first frames (one view, two) made %u things of the volumes', %u of them a "
                   "churn variant\n", names[which], prewarmed == 1u ? "prewarmed" : "not prewarmed", made, churned);
            if (prewarmed == 1u) {
                assert(made == 0u);
            } else {
                assert(churned >= 1u);
            }
            btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
            set_anchor(&smoke, NULL);
            btbh_gpu_texture_destroy(heightfield);
            close_window(&smoke);
        }
    }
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
    static const char *const skipped[2] = {"production_volume_analytic_anchor_churn.frag",
        "production_volume_froxel_anchor_churn.comp"};
    static const uint8_t qualities[2] = {BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM};
    for (uint32_t which = 0u; which < 2u; ++which) {
        ShaderCopy copy;
        memset(&copy, 0, sizeof(copy));
        char skip[128];
        (void)snprintf(skip, sizeof(skip), "%s.", skipped[which]);
        copy.skip = skip;
        (void)snprintf(copy.from, sizeof(copy.from), "%s", BTBH_GPU_SMOKE_SHADER_DIR);
        const char *base = SDL_GetPrefPath("btbh", "volume-churn-smoke");
        assert(base != NULL);
        (void)snprintf(copy.to, sizeof(copy.to), "%sshaders%u", base, which);
        SDL_free((void *)base);
        (void)SDL_CreateDirectory(copy.to);
        assert(SDL_EnumerateDirectory(copy.from, copy_shader_file, &copy));
        assert(copy.copied > 20u);
        ShaderSet missing;
        shader_set_in(&missing, copy.to);
        SmokeWindow smoke = open_window(device, "BTBH volume churn smoke (missing variant)");
        const Shot shot = {&missing, 0u};
        /* The frame without a churn draws without it ... */
        const BTBHGPUSceneVolumes volumes = churn_setting(qualities[which]);
        set_volumes(&smoke, &volumes);
        free(frame_pixels(&smoke, &shot, NULL));
        /* ... the churning one fails, naming it. */
        const BTBHGPUSceneVolumeChurn churn = churn_at(0.3f, 1u);
        set_churn(&smoke, &churn);
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        const BTBHGPUResult result = present(&smoke, &shot, &report);
        char path[1200];
        (void)snprintf(path, sizeof(path), "%s/%s", copy.to, skipped[which]);
        if (result != BTBH_GPU_INVALID_ARGUMENT || !smoke_message_names(report.message, sizeof(report.message), path)) {
            fprintf(stderr, "missing %s: %d \"%s\"\n", skipped[which], (int)result, report.message);
            assert(false);
        }
        close_window(&smoke);
    }
    printf("missing variant: without production_volume_analytic_anchor_churn.frag (ANALYTIC) or "
           "production_volume_froxel_anchor_churn.comp (MEDIUM) a churning frame fails naming it; the frame without "
           "the churn draws\n");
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
    terrain_fill(&ridge, ridge_height, COLUMNS, ROWS);
    terrain_fill(&hill, hill_height, COLUMNS, ROWS);
    terrain_fill(&flat, zero_height, COLUMNS, ROWS);
    /* (The edge terrains: their samples a unit apart along the other axis, so that a half texel in u and in v part by
       far: 0.5 / 193 and 0.5 / 33, 0.5 / 25 and 0.5 / 257.) */
    terrain_fill(&edge_x, edge_x_height, COLUMNS, 33u);
    terrain_fill(&edge_z, edge_z_height, 25u, ROWS);
    SmokeWindow smoke = open_window(device, "BTBH volume churn smoke");

    check_identity(&smoke, device);
    check_refusals(&smoke);
    {
        BTBHGPUTexture *ridge_field = heightfield_create(smoke.window, &ridge);
        check_off_map(&smoke, 0u);
        check_off_map(&smoke, 1u);
        check_ridge_grid(&smoke, ridge_field, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, "LOW");
        check_ridge_grid(&smoke, ridge_field, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, "MEDIUM");
        check_ridge_churned(&smoke, ridge_field);
        check_analytic(&smoke, ridge_field);
        btbh_gpu_texture_destroy(ridge_field);
        BTBHGPUTexture *hill_field = heightfield_create(smoke.window, &hill);
        check_by_height(&smoke, hill_field);
        btbh_gpu_texture_destroy(hill_field);
    }
    check_churn_quality(&smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, "LOW");
    check_churn_quality(&smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, "MEDIUM");
    check_churn_quality(&smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH, "HIGH");
    check_prewarm(device);
    check_missing(device);

    close_window(&smoke);
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("volume churn smoke passed\n");
    return 0;
}
