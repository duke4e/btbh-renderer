/* The volumes' heightfield anchor (btbh_gpu_window_scene_set_volume_anchor, BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT,
 * RFC 0019 phase 2, since 0.29.0). Hidden windows of 640 x 360; the HDR picture read back through the core's
 * btbh_gpu_window_scene_color_texture, the frames through a render target.
 *
 * The scene: a terrain of two levels, y = 0 for x up to -1 and y = 2.5 from x 1 on with a ramp between, drawn as an
 * unlit white mesh on the lattice of its heightfield (a sample every 0.25 units over x -12..12, z -24..8; the mesh is
 * then the heightfield's bilinear surface exactly), under a camera 10 units up looking down at 45 degrees along -z. A
 * fog of war over it: two unlit black fields (CHIMERA's two, one channel each of one texture, here the same channel at
 * two densities) read along the view, BY_HEIGHT, a slab from -1 to 6, fog for z below -2 and clear above, the edge a
 * texel boundary (6.25 cm texels).
 *
 * - A ridge in front of a valley (review 1's S1), first: a heightfield of two steep ridges on a rolling floor that is
 *   NOT the ground drawn (a flat plane under it), so a ray over a crest crosses it three times and every pixel's own
 *   point is far from its crossing; two fields of smooth waves at different anchor heights (the second misses the
 *   first's search). Every ANALYTIC pixel against btbh_volume_analytic_anchored and every MEDIUM froxel's extinction
 *   against the anchored read, a thousandth of the values outside 1 % + 2e-3 at most (69 and 36 here). A march of one
 *   step, without refinement, taking the last crossing or none fails it (118,933, 56,542, 98,857 and 531,255 outliers
 *   of 567,042 at ANALYTIC on this PC). And (review 2) the march itself against an independent one of 2,000 fine
 *   steps: at least 99 % of the sampled rays' anchored points within 1 cm of the first crossing (99.2 and 99.3 %; a
 *   last-crossing fault in both the shader and the C copy gives 85 %).
 * - The sight edge: at ANALYTIC (per pixel), MEDIUM and MEDIUM with the global medium's own cap (the froxel pass's
 *   global-cap anchor variant), each column's crossing of the fog's half (half its optical depth at ANALYTIC, half its
 *   transmittance in the grid) on both levels against the CPU's projection of the line z = -2 on that level: within a
 *   quarter pixel at ANALYTIC, half a froxel (3.4 px) in the grid. The same fields read on the plane y = 0 put level
 *   0's edge where the anchor does (to a twentieth of a pixel) and level 2's 3 units nearer the camera (55 px), where
 *   the CPU puts it, within the same tolerances (columns with no contrast, by the ramp, have no edge and are
 *   skipped).
 * - Two views (btbh_gpu_window_scene_present_views, two cameras split down the middle, one over each level): each
 *   half's edge against its own camera's projection, at ANALYTIC and MEDIUM.
 * - ANALYTIC: every pixel against btbh_volume_analytic_anchored (the heightfield read as the GPU does, the surface hit
 *   on the CPU).
 * - The plane, to the byte: without an anchor the bit draws the frame without it; an anchor no field takes, a cleared
 *   anchor, a lift without a heightfield, and a destroyed heightfield draw the plane's frame; at ANALYTIC and MEDIUM.
 *   An anchor with a flat heightfield draws the plane's picture within a hundredth.
 * - The refusals (the heightfield's kind and window, the lift's checks; the bit without ALONG_VIEW), the anchor kept.
 * - Prewarm: with the anchor set, the first frames make nothing (ANALYTIC and MEDIUM, one view and two); without it,
 *   the lazy creation log names the anchor variant.
 * - A shader directory without an anchor variant fails a frame that needs it, naming it; the plane's frame draws.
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

#if !defined(BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR)
#error "BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR"
#endif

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

/* ---- The terrain, its heightfield and the fog of war ---- */

/* The upper level's height; the ramp between x -1 and 1. */
#define LEVEL 2.5f
/* The heightfield's lattice (and the mesh's): a sample every STEP from (X0, Z0), COLUMNS x ROWS of them. */
#define STEP 0.25f
#define X0 -12.0f
#define Z0 -24.0f
#define COLUMNS 97u
#define ROWS 129u
/* The fog's texture: FIELD_WIDTH x FIELD_HEIGHT over the heightfield's rectangle, fog (255) in its rows before
   EDGE_ROW (z below EDGE_Z), clear after. */
#define FIELD_WIDTH 8u
#define FIELD_HEIGHT 512u
#define EDGE_ROW 352u
#define EDGE_Z -2.0f
#define RECT_X1 12.0f
#define RECT_Z1 8.0f
/* The fields' slab and densities (BY_HEIGHT: a ray down to level h takes density * (SLAB_TOP - h) through fog). */
#define SLAB_BOTTOM -1.0f
#define SLAB_TOP 6.0f
#define DENSITY0 0.3f
#define DENSITY1 0.15f

static float terrain_height(float x) {
    if (x <= -1.0f) {
        return 0.0f;
    }
    if (x >= 1.0f) {
        return LEVEL;
    }
    return 0.5f * LEVEL * (x + 1.0f);
}

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *ground;
    BTBHGPUTexture *frame;
    BTBHGPUTexture *heightfield;
    BTBHGPUTexture *field;
} SmokeWindow;

static float heights[COLUMNS * ROWS];
static uint8_t field_pixels[FIELD_WIDTH * FIELD_HEIGHT * 4u];

static void terrain_fill(void) {
    for (uint32_t j = 0u; j < ROWS; ++j) {
        for (uint32_t i = 0u; i < COLUMNS; ++i) {
            heights[j * COLUMNS + i] = terrain_height(X0 + STEP * (float)i);
        }
    }
    for (uint32_t row = 0u; row < FIELD_HEIGHT; ++row) {
        for (uint32_t column = 0u; column < FIELD_WIDTH; ++column) {
            uint8_t *texel = &field_pixels[(row * FIELD_WIDTH + column) * 4u];
            texel[0] = row < EDGE_ROW ? 255u : 0u;
            texel[1] = 0u;
            texel[2] = 0u;
            texel[3] = 255u;
        }
    }
}

/* The ground: the lattice's quads, white, unlit (its vertices btbh_gpu_smoke's custom mesh layout). */
static BTBHGPUCustomMesh *ground_create(BTBHGPUWindow *window) {
    float *vertices = calloc((size_t)COLUMNS * ROWS * 24u, sizeof(float));
    uint32_t *indices = calloc((size_t)(COLUMNS - 1u) * (ROWS - 1u) * 6u, sizeof(uint32_t));
    assert(vertices != NULL && indices != NULL);
    for (uint32_t j = 0u; j < ROWS; ++j) {
        for (uint32_t i = 0u; i < COLUMNS; ++i) {
            float *vertex = &vertices[((size_t)j * COLUMNS + i) * 24u];
            vertex[0] = X0 + STEP * (float)i;
            vertex[1] = heights[j * COLUMNS + i];
            vertex[2] = Z0 + STEP * (float)j;
            vertex[4] = 1.0f;
            vertex[6] = (float)i / (float)(COLUMNS - 1u);
            vertex[7] = (float)j / (float)(ROWS - 1u);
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
    for (uint32_t j = 0u; j + 1u < ROWS; ++j) {
        for (uint32_t i = 0u; i + 1u < COLUMNS; ++i) {
            const uint32_t a = j * COLUMNS + i;
            const uint32_t b = a + 1u;
            const uint32_t c = a + COLUMNS;
            const uint32_t d = c + 1u;
            const uint32_t quad[6] = {a, c, b, b, c, d};
            memcpy(index, quad, sizeof(quad));
            index += 6;
        }
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create(window, vertices,
        (uint32_t)((size_t)COLUMNS * ROWS * 24u * sizeof(float)), COLUMNS * ROWS, indices,
        (COLUMNS - 1u) * (ROWS - 1u) * 6u, &report);
    if (mesh == NULL) {
        fprintf(stderr, "mesh: %s\n", report.message);
    }
    assert(mesh != NULL);
    free(vertices);
    free(indices);
    return mesh;
}

static BTBHGPUTexture *heightfield_create(BTBHGPUWindow *window, const float *samples) {
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_heightfield_create(window, samples, COLUMNS, ROWS, &report);
    if (texture == NULL) {
        fprintf(stderr, "heightfield: %s\n", report.message);
    }
    assert(texture != NULL);
    return texture;
}

/* The lift that maps the lattice (btbh_gpu.h's btbh_gpu_window_heightfield_create): heights as they are. */
static BTBHGPUSceneHeightLift anchor_of(BTBHGPUTexture *heightfield) {
    BTBHGPUSceneHeightLift lift;
    memset(&lift, 0, sizeof(lift));
    lift.heightfield = heightfield;
    lift.world_to_uv[0] = 1.0f / ((float)COLUMNS * STEP);
    lift.world_to_uv[1] = 1.0f / ((float)ROWS * STEP);
    lift.world_to_uv[2] = 0.5f / (float)COLUMNS - X0 / ((float)COLUMNS * STEP);
    lift.world_to_uv[3] = 0.5f / (float)ROWS - Z0 / ((float)ROWS * STEP);
    lift.height_scale = 1.0f;
    return lift;
}

static void set_anchor(SmokeWindow *smoke, const BTBHGPUSceneHeightLift *anchor) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_volume_anchor(smoke->window, anchor, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "set_volume_anchor: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK && report.result == BTBH_GPU_OK);
}

/* The fog of war: two fields read along the view from one texture, unlit and black, BY_HEIGHT; ANCHOR_LIFT on both
   when `lifted`, each anchored at `anchor` (on the plane y = anchor without it). */
static BTBHGPUSceneVolumes fog_of_war(const SmokeWindow *smoke, uint8_t quality, bool lifted, float anchor) {
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    volumes.quality = quality;
    volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL;
    volumes.near_distance = 0.5f;
    volumes.far_distance = 60.0f;
    volumes.slice_curve = 0.5f;
    for (uint32_t index = 0u; index < 2u; ++index) {
        BTBHGPUSceneVolumeField *field = &volumes.fields[index];
        field->texture = smoke->field;
        field->world_rect[0] = X0;
        field->world_rect[1] = Z0;
        field->world_rect[2] = RECT_X1;
        field->world_rect[3] = RECT_Z1;
        field->bottom = SLAB_BOTTOM;
        field->top = SLAB_TOP;
        field->density = index == 0u ? DENSITY0 : DENSITY1;
        field->anchor_height = anchor;
        field->channel = 0u;
        field->flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT |
            BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT | (lifted ? BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT : 0u);
    }
    return volumes;
}

static void set_volumes(SmokeWindow *smoke, const BTBHGPUSceneVolumes *volumes) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_volumes(smoke->window, volumes, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "set_volumes: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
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

/* A camera 10 units up at (eye_x, 10, 10), looking down at 45 degrees along -z; perspective. */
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

/* The row (pixel units, centres at + 0.5) where the camera sees the world point (any x, y, z): the line z = const on
   a level is a row, the camera having no yaw or roll. */
static float project_row(const SmokeCamera *camera, float y, float z) {
    float clip[4];
    btbh_volume_transform(camera->view_projection, 0.0f, y, z, 1.0f, clip);
    return (1.0f - clip[1] / clip[3]) * 0.5f * (float)HEIGHT;
}

/* Where the ray through pixel point (x, y) meets the terrain (its three planes, exactly), and that point's view
   depth. */
static bool terrain_hit(const SmokeCamera *camera, float x, float y, float point[3], float *z) {
    const float ndc_x = 2.0f * x / (float)WIDTH - 1.0f;
    const float ndc_y = 1.0f - 2.0f * y / (float)HEIGHT;
    BTBHVolumeRay ray;
    if (!btbh_volume_ray(camera->inverse, camera->view_projection, ndc_x, ndc_y, &ray) || ray.direction[1] >= 0.0f) {
        return false;
    }
    const float *o = ray.origin;
    const float *d = ray.direction;
    float best = INFINITY;
    /* Level 0 (x up to -1), level 2 (from x 1), the ramp y = LEVEL / 2 (x + 1) between. */
    const float t_low = -o[1] / d[1];
    if (o[0] + d[0] * t_low <= -1.0f) {
        best = fminf(best, t_low);
    }
    const float t_high = (LEVEL - o[1]) / d[1];
    if (t_high > 0.0f && o[0] + d[0] * t_high >= 1.0f) {
        best = fminf(best, t_high);
    }
    const float k = 0.5f * LEVEL;
    const float denominator = d[1] - k * d[0];
    if (fabsf(denominator) > 1.0e-6f) {
        const float t_ramp = (k * (o[0] + 1.0f) - o[1]) / denominator;
        const float x_ramp = o[0] + d[0] * t_ramp;
        if (t_ramp > 0.0f && x_ramp >= -1.0f && x_ramp <= 1.0f) {
            best = fminf(best, t_ramp);
        }
    }
    if (!(best < INFINITY)) {
        return false;
    }
    point[0] = o[0] + d[0] * best;
    point[1] = o[1] + d[1] * best;
    point[2] = o[2] + d[2] * best;
    if (point[0] < X0 || point[0] > RECT_X1 || point[2] < Z0 || point[2] > RECT_Z1) {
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

/* A frame: one camera at eye_x (views 0), or two split down the middle, view 0 over the left half from eye_x and view
   1 over the right from eye_x1. */
typedef struct Shot {
    const ShaderSet *shaders;
    float eye_x;
    uint32_t views;
    float eye_x1;
} Shot;

static Shot shot_one(float eye_x) {
    Shot shot = {&shaders, eye_x, 0u, 0.0f};
    return shot;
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
    const SmokeCamera camera = camera_at(shot->eye_x);
    if (shot->views < 2u) {
        return btbh_gpu_window_scene_present_instances(smoke->window, set->paths[0], set->paths[1], set->paths[2],
            set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
            set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, camera.view_projection, camera.right, camera.up,
            camera.position, &lighting, &post, instance, 1u, 1u, &batch, 1u, 23u, 41u, 67u, 255u, report);
    }
    BTBHGPUSceneView views[2];
    memset(views, 0, sizeof(views));
    const SmokeCamera second = camera_at(shot->eye_x1);
    for (uint32_t index = 0u; index < 2u; ++index) {
        const SmokeCamera *view_camera = index == 0u ? &camera : &second;
        memcpy(views[index].view_projection, view_camera->view_projection, sizeof(views[index].view_projection));
        memcpy(views[index].right, view_camera->right, sizeof(views[index].right));
        memcpy(views[index].up, view_camera->up, sizeof(views[index].up));
        memcpy(views[index].position, view_camera->position, sizeof(views[index].position));
        /* (Kept where c0 x + c1 y + c2 >= 0, output pixels: view 0 the left half.) */
        views[index].clip[0] = index == 0u ? -1.0f : 1.0f;
        views[index].clip[2] = (index == 0u ? 0.5f : -0.5f) * (float)WIDTH;
    }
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

/* The HDR picture (the scene colour target) after the last frame, four floats a pixel. */
static float *read_hdr(SmokeWindow *smoke) {
    SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTexture *texture = btbh_gpu_window_scene_color_texture(smoke->window, &format);
    assert(texture != NULL && format == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);
    uint8_t *bytes = read_gpu_texture(smoke->window, texture, WIDTH, HEIGHT, 1u, 8u);
    const size_t count = (size_t)WIDTH * HEIGHT * 4u;
    float *values = malloc(count * sizeof(float));
    assert(values != NULL);
    for (size_t index = 0u; index < count; ++index) {
        uint16_t half = 0u;
        memcpy(&half, bytes + index * 2u, 2u);
        values[index] = btbh_volume_half_to_float(half);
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
    /* (The HDR picture after the copy, which submits the frame.) */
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
    smoke.ground = ground_create(smoke.window);
    smoke.heightfield = heightfield_create(smoke.window, heights);
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    smoke.field = btbh_gpu_window_texture_create_rgba8_ex(smoke.window, field_pixels, FIELD_WIDTH, FIELD_HEIGHT, 0u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
        &texture_report);
    assert(smoke.field != NULL);
    smoke.frame = btbh_gpu_window_render_target_create(smoke.window, WIDTH, HEIGHT, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    assert(smoke.frame != NULL);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->frame);
    if (smoke->heightfield != NULL) {
        btbh_gpu_texture_destroy(smoke->heightfield);
    }
    btbh_gpu_texture_destroy(smoke->field);
    btbh_gpu_custom_mesh_destroy(smoke->ground);
    btbh_gpu_window_destroy(smoke->window);
}

/* ---- The sight edge ---- */

typedef struct EdgeStats {
    uint32_t columns;
    float worst;      /* the largest |measured - expected| (pixels) */
    float mean;       /* the mean measured - expected (pixels; negative: toward the screen's top, away from the eye) */
} EdgeStats;

/* Each column of [x0, x1) whose ground round the expected edge row lies on `level`'s flat part: the row where the fog
   (the picture over the opaque picture, T) crosses its half, against the row where `camera` sees the line z = EDGE_Z
   on that level. by_depth: half the optical depth -ln T (exact per pixel at ANALYTIC, the field's value crossing 0.5 on
   the texel boundary); otherwise half the transmittance between its plateaus (the grid's trilinear read of T, half way
   between the two froxels either side of the edge). The crossing taken is the one nearest the expected row, moved by
   `shift` px (where the plane puts level 2's edge). A column with no contrast (its fog and clear less than half the
   larger apart: by the ramp, where no rows near the edge lie on the flat part) has no edge and is skipped (review 2:
   three such columns took a noise crossing 54 px off). */
static EdgeStats edge_stats(const float *opaque, const float *picture, const SmokeCamera *camera, float level,
    float shift, uint32_t x0, uint32_t x1, bool by_depth) {
    EdgeStats stats = {0u, 0.0f, 0.0f};
    const float expected = project_row(camera, level, EDGE_Z) + shift;
    double sum = 0.0;
    for (uint32_t x = x0; x < x1; ++x) {
        /* The column's rows on the level's flat part (a margin from the ramp and the rectangle's edges). */
        float values[HEIGHT];
        bool on_level[HEIGHT];
        float fog = INFINITY;
        float clear = -INFINITY;
        for (uint32_t y = 0u; y < HEIGHT; ++y) {
            float point[3];
            float z = 0.0f;
            on_level[y] = terrain_hit(camera, (float)x + 0.5f, (float)y + 0.5f, point, &z) &&
                fabsf(point[1] - level) < 1.0e-3f && fabsf(point[0]) > 1.5f && point[0] > X0 + 0.5f &&
                point[0] < RECT_X1 - 0.5f && point[2] > Z0 + 0.5f && point[2] < RECT_Z1 - 0.5f;
            const size_t at = ((size_t)y * WIDTH + x) * 4u + 1u;
            const float transmittance = opaque[at] > 0.01f ? picture[at] / opaque[at] : 1.0f;
            values[y] = by_depth ? -logf(fmaxf(transmittance, 1.0e-6f)) : transmittance;
            if (on_level[y]) {
                fog = by_depth ? fmaxf(fog == INFINITY ? 0.0f : fog, values[y]) : fminf(fog, values[y]);
                clear = by_depth ? (clear == -INFINITY ? values[y] : fminf(clear, values[y])) : fmaxf(clear, values[y]);
            }
        }
        const int row = (int)floorf(expected);
        if (row < 30 || row + 30 >= (int)HEIGHT || !on_level[row - 30] || !on_level[row + 30] ||
            fog == INFINITY || clear == -INFINITY || fabsf(fog - clear) < 0.5f * fmaxf(fabsf(fog), fabsf(clear))) {
            continue;
        }
        const float half = 0.5f * (fog + clear);
        /* (Fog above the edge, clear below: by depth falling through half, by transmittance rising through it.) */
        float best = INFINITY;
        for (uint32_t y = 0u; y + 1u < HEIGHT; ++y) {
            if (!on_level[y] || !on_level[y + 1u]) {
                continue;
            }
            const float a = by_depth ? values[y] - half : half - values[y];
            const float b = by_depth ? values[y + 1u] - half : half - values[y + 1u];
            if (a >= 0.0f && b < 0.0f) {
                const float crossing = (float)y + 0.5f + a / (a - b);
                if (fabsf(crossing - expected) < fabsf(best - expected)) {
                    best = crossing;
                }
            }
        }
        if (best == INFINITY) {
            continue;
        }
        const float error = best - expected;
        stats.worst = fmaxf(stats.worst, fabsf(error));
        sum += (double)error;
        stats.columns += 1u;
    }
    stats.mean = stats.columns > 0u ? (float)(sum / (double)stats.columns) : 0.0f;
    return stats;
}

/* The sight edge at a quality: the opaque picture, the fog read on the heightfield, and on the plane y = 0; both
   levels' edges against the projection. cap: the global medium's own cap (the froxel pass's global-cap anchor
   variant; no global medium, so the fields draw as without it). */
static void check_edges(SmokeWindow *smoke, uint8_t quality, bool cap, float tolerance, const char *name) {
    const Shot shot = shot_one(0.0f);
    const SmokeCamera camera = camera_at(0.0f);
    set_volumes(smoke, NULL);
    float *opaque = NULL;
    free(frame_pixels(smoke, &shot, &opaque));
    const BTBHGPUSceneHeightLift anchor = anchor_of(smoke->heightfield);
    set_anchor(smoke, &anchor);
    float *pictures[2];
    for (uint32_t lifted = 0u; lifted < 2u; ++lifted) {
        BTBHGPUSceneVolumes volumes = fog_of_war(smoke, quality, lifted == 1u, 0.0f);
        if (cap) {
            volumes.flags |= BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
            volumes.maximum_opacity = 0.5f;
        }
        set_volumes(smoke, &volumes);
        free(frame_pixels(smoke, &shot, &pictures[lifted]));
        assert(btbh_gpu_window_scene_volume_passes(smoke->window) > 0u);
    }
    const bool by_depth = quality == BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
    /* (Where the CPU puts the plane's edge on level 2: the ground point whose ray from the eye reaches y = 0 at
       z = EDGE_Z, nearer the camera by (c.z - EDGE_Z) LEVEL / c.y, 3 units here, lower on the screen: on the same rays
       as level 0's edge.) */
    const float plane_z = camera.position[2] + (EDGE_Z - camera.position[2]) * (camera.position[1] - LEVEL) /
        camera.position[1];
    const float plane_shift = project_row(&camera, LEVEL, plane_z) - project_row(&camera, LEVEL, EDGE_Z);
    const EdgeStats lifted0 = edge_stats(opaque, pictures[1], &camera, 0.0f, 0.0f, 0u, WIDTH, by_depth);
    const EdgeStats lifted2 = edge_stats(opaque, pictures[1], &camera, LEVEL, 0.0f, 0u, WIDTH, by_depth);
    const EdgeStats plane0 = edge_stats(opaque, pictures[0], &camera, 0.0f, 0.0f, 0u, WIDTH, by_depth);
    const EdgeStats plane2 = edge_stats(opaque, pictures[0], &camera, LEVEL, plane_shift, 0u, WIDTH, by_depth);
    printf("%s: the sight edge on the heightfield: level 0 %u columns, worst %.2f px (mean %+.2f); level 2 %u columns, "
           "worst %.2f px (mean %+.2f); on the plane y = 0: level 0 worst %.2f px (mean %+.2f); level 2 %u columns, "
           "worst %.2f px from where the CPU puts it (%.2f units nearer the camera, %.2f px lower)\n", name,
        lifted0.columns, (double)lifted0.worst, (double)lifted0.mean, lifted2.columns, (double)lifted2.worst,
        (double)lifted2.mean, (double)plane0.worst, (double)plane0.mean, plane2.columns, (double)plane2.worst,
        (double)(plane_z - EDGE_Z), (double)plane_shift);
    assert(lifted0.columns > 150u && lifted2.columns > 150u && plane0.columns > 150u && plane2.columns > 150u);
    assert(lifted0.worst <= tolerance && lifted2.worst <= tolerance);
    /* (The plane is right on level 0 and wrong on level 2, each where the CPU puts it, as exactly as the anchor's (the
       plane's own place on level 2 is the test's check that it measures what it should). On level 0 the plane and
       the anchor read the same: their edges agree to a twentieth of a pixel.) */
    assert(plane0.worst <= tolerance && plane2.worst <= tolerance);
    assert(fabsf(lifted0.mean - plane0.mean) <= 0.05f);
    free(opaque);
    free(pictures[0]);
    free(pictures[1]);
    set_volumes(smoke, NULL);
    set_anchor(smoke, NULL);
}

/* Two views split down the middle, view 0 from x -4 over level 0, view 1 from x 4 over level 2: each half's edge
   against its own camera. */
static void check_views(SmokeWindow *smoke, uint8_t quality, float tolerance, const char *name) {
    Shot shot = shot_one(-4.0f);
    shot.views = 2u;
    shot.eye_x1 = 4.0f;
    set_volumes(smoke, NULL);
    float *opaque = NULL;
    free(frame_pixels(smoke, &shot, &opaque));
    const BTBHGPUSceneHeightLift anchor = anchor_of(smoke->heightfield);
    set_anchor(smoke, &anchor);
    const BTBHGPUSceneVolumes volumes = fog_of_war(smoke, quality, true, 0.0f);
    set_volumes(smoke, &volumes);
    float *picture = NULL;
    free(frame_pixels(smoke, &shot, &picture));
    BTBHGPUSceneVolumeReport report;
    assert(btbh_gpu_window_scene_volume_report(smoke->window, &report) == BTBH_GPU_OK && report.view_count == 2u);
    const bool by_depth = quality == BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
    const SmokeCamera left = camera_at(-4.0f);
    const SmokeCamera right = camera_at(4.0f);
    /* (A few columns' margin from the split.) */
    const EdgeStats view0 = edge_stats(opaque, picture, &left, 0.0f, 0.0f, 0u, WIDTH / 2u - 2u, by_depth);
    const EdgeStats view1 = edge_stats(opaque, picture, &right, LEVEL, 0.0f, WIDTH / 2u + 2u, WIDTH, by_depth);
    printf("%s, two views: view 0 (level 0) %u columns, worst %.2f px; view 1 (level 2) %u columns, worst %.2f px\n",
        name, view0.columns, (double)view0.worst, view1.columns, (double)view1.worst);
    assert(view0.columns > 150u && view1.columns > 150u);
    assert(view0.worst <= tolerance && view1.worst <= tolerance);
    free(opaque);
    free(picture);
    set_volumes(smoke, NULL);
    set_anchor(smoke, NULL);
}

/* ---- ANALYTIC, every pixel against the CPU ---- */

static float field_read(void *context, uint32_t field, uint32_t which, float u, float v) {
    (void)context;
    (void)field;
    (void)which;
    const float x = u * (float)FIELD_WIDTH - 0.5f;
    const float y = v * (float)FIELD_HEIGHT - 0.5f;
    const float fx = floorf(x);
    const float fy = floorf(y);
    const float tx = x - fx;
    const float ty = y - fy;
    float corners[4];
    for (int corner = 0; corner < 4; ++corner) {
        int cx = (int)fx + (corner & 1);
        int cy = (int)fy + ((corner >> 1) & 1);
        cx = cx < 0 ? 0 : (cx >= (int)FIELD_WIDTH ? (int)FIELD_WIDTH - 1 : cx);
        cy = cy < 0 ? 0 : (cy >= (int)FIELD_HEIGHT ? (int)FIELD_HEIGHT - 1 : cy);
        corners[corner] = (float)field_pixels[((uint32_t)cy * FIELD_WIDTH + (uint32_t)cx) * 4u] / 255.0f;
    }
    const float top = corners[0] + (corners[1] - corners[0]) * tx;
    const float bottom = corners[2] + (corners[3] - corners[2]) * tx;
    return top + (bottom - top) * ty;
}

/* The heightfield as the GPU holds it (the heights are halves exactly: multiples of 1/32 under 4), bilinear,
   clamped. */
static float height_read(void *context, float u, float v) {
    (void)context;
    const float x = u * (float)COLUMNS - 0.5f;
    const float y = v * (float)ROWS - 0.5f;
    const float fx = floorf(x);
    const float fy = floorf(y);
    const float tx = x - fx;
    const float ty = y - fy;
    float corners[4];
    for (int corner = 0; corner < 4; ++corner) {
        int cx = (int)fx + (corner & 1);
        int cy = (int)fy + ((corner >> 1) & 1);
        cx = cx < 0 ? 0 : (cx >= (int)COLUMNS ? (int)COLUMNS - 1 : cx);
        cy = cy < 0 ? 0 : (cy >= (int)ROWS ? (int)ROWS - 1 : cy);
        corners[corner] = heights[(uint32_t)cy * COLUMNS + (uint32_t)cx];
    }
    const float top = corners[0] + (corners[1] - corners[0]) * tx;
    const float bottom = corners[2] + (corners[3] - corners[2]) * tx;
    return top + (bottom - top) * ty;
}

static void check_reference(SmokeWindow *smoke) {
    const Shot shot = shot_one(0.0f);
    const SmokeCamera camera = camera_at(0.0f);
    set_volumes(smoke, NULL);
    float *opaque = NULL;
    free(frame_pixels(smoke, &shot, &opaque));
    const BTBHGPUSceneHeightLift anchor = anchor_of(smoke->heightfield);
    set_anchor(smoke, &anchor);
    const BTBHGPUSceneVolumes volumes = fog_of_war(smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, true, 0.0f);
    set_volumes(smoke, &volumes);
    float *picture = NULL;
    free(frame_pixels(smoke, &shot, &picture));
    const BTBHVolumeFroxelUniforms *froxel = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *records = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &froxel, &integrate, &apply, &analytic, &records);
    assert(analytic != NULL);
    assert(smoke->heightfield->height_low == 0.0f && smoke->heightfield->height_high == LEVEL);
    BTBHVolumeAnchorUniforms block;
    btbh_volume_pack_anchor(&anchor, 0.0f, LEVEL, &block);
    uint32_t compared = 0u;
    uint32_t outliers = 0u;
    double worst = 0.0;
    float strongest = 0.0f;
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            float point[3];
            float z = 0.0f;
            if (!terrain_hit(&camera, (float)x + 0.5f, (float)y + 0.5f, point, &z) || point[0] < X0 + 0.25f ||
                point[0] > RECT_X1 - 0.25f || point[2] < Z0 + 0.25f || point[2] > RECT_Z1 - 0.25f) {
                continue;
            }
            float result[4];
            btbh_volume_analytic_anchored(analytic, &block, height_read, NULL, point, z, field_read, NULL, result);
            const size_t at = ((size_t)y * WIDTH + x) * 4u;
            for (int channel = 0; channel < 3; ++channel) {
                const float expected = opaque[at + (size_t)channel] * result[3] + result[channel];
                const float error = fabsf(picture[at + (size_t)channel] - expected);
                const float allowed = 0.01f * fmaxf(fabsf(expected), 0.05f) + 2.0e-3f;
                worst = fmax(worst, (double)(error / allowed));
                compared += 1u;
                outliers += error > allowed ? 1u : 0u;
            }
            strongest = fmaxf(strongest, 1.0f - result[3]);
        }
    }
    printf("analytic: %u pixel values against btbh_volume_analytic_anchored, worst %.2f of the tolerance, %u outliers; "
           "opacity up to %.3f\n", compared, worst, outliers, (double)strongest);
    assert(compared > 400000u && outliers <= compared / 1000u && strongest > 0.5f);
    free(opaque);
    free(picture);
    set_volumes(smoke, NULL);
    set_anchor(smoke, NULL);
}

/* ---- A ridge in front of a valley, over a ground that isn't the heightfield (review 1's S1) ---- */

/* The ridge's lattice: a sample every RIDGE_STEP over the fields' rectangle. */
#define RIDGE_STEP 0.125f
#define RIDGE_COLUMNS 193u
#define RIDGE_ROWS 257u
/* The ground drawn under it: flat, below every height of the heightfield, so that at ANALYTIC a pixel's own point is
   never the crossing. */
#define RIDGE_GROUND -2.0f
/* The fields' texture: smooth waves in r (field 0) and g (field 1), a wave every 1.7 to 3.1 units, so that a read
   point a few centimetres off changes the fog. */
#define RIDGE_TEXTURE_WIDTH 256u
#define RIDGE_TEXTURE_HEIGHT 512u
/* The two fields' anchor heights: different, so that the second misses the first's search and runs its own. */
#define RIDGE_ANCHOR0 0.0f
#define RIDGE_ANCHOR1 0.75f

static float ridge_held[RIDGE_COLUMNS * RIDGE_ROWS];
static uint8_t ridge_pixels[RIDGE_TEXTURE_WIDTH * RIDGE_TEXTURE_HEIGHT * 4u];

/* Two ridges across the view (at z -1 and -9, about 3 and 2.4 high, their sides up to 2.6 a unit: steeper than the
   camera's lines of sight, so a ray over a crest goes into the ridge, out of its far side and down to the floor, three
   crossings) on a rolling floor; both vary along x. */
static float ridge_height(float x, float z) {
    const float floor_height = 0.4f * sinf(0.7f * x) * cosf(0.5f * z);
    const float near = 3.0f * (1.0f + 0.25f * sinf(0.6f * x)) * expf(-(z + 1.0f) * (z + 1.0f) / (2.0f * 0.7f * 0.7f));
    const float far = 2.4f * (1.0f + 0.3f * cosf(0.45f * x)) * expf(-(z + 9.0f) * (z + 9.0f) / (2.0f * 0.6f * 0.6f));
    return floor_height + near + far;
}

/* The heightfield as given (into `given`) and as the GPU holds it (halves), and the fields' texture. */
static void ridge_fill(float *given) {
    for (uint32_t j = 0u; j < RIDGE_ROWS; ++j) {
        for (uint32_t i = 0u; i < RIDGE_COLUMNS; ++i) {
            const float h = ridge_height(X0 + RIDGE_STEP * (float)i, Z0 + RIDGE_STEP * (float)j);
            given[j * RIDGE_COLUMNS + i] = h;
            ridge_held[j * RIDGE_COLUMNS + i] = btbh_volume_round_half(h);
        }
    }
    const float pi2 = 6.2831853f;
    for (uint32_t row = 0u; row < RIDGE_TEXTURE_HEIGHT; ++row) {
        for (uint32_t column = 0u; column < RIDGE_TEXTURE_WIDTH; ++column) {
            const float x = X0 + ((float)column + 0.5f) * (RECT_X1 - X0) / (float)RIDGE_TEXTURE_WIDTH;
            const float z = Z0 + ((float)row + 0.5f) * (RECT_Z1 - Z0) / (float)RIDGE_TEXTURE_HEIGHT;
            const float r = 0.5f + 0.5f * sinf(pi2 * z / 2.2f) * cosf(pi2 * x / 3.1f);
            const float g = 0.5f + 0.5f * cosf(pi2 * (x + z) / 1.7f);
            uint8_t *texel = &ridge_pixels[(row * RIDGE_TEXTURE_WIDTH + column) * 4u];
            texel[0] = (uint8_t)(r * 255.0f + 0.5f);
            texel[1] = (uint8_t)(g * 255.0f + 0.5f);
            texel[2] = 0u;
            texel[3] = 255u;
        }
    }
}

static BTBHGPUSceneHeightLift ridge_anchor_of(BTBHGPUTexture *heightfield) {
    BTBHGPUSceneHeightLift lift;
    memset(&lift, 0, sizeof(lift));
    lift.heightfield = heightfield;
    lift.world_to_uv[0] = 1.0f / ((float)RIDGE_COLUMNS * RIDGE_STEP);
    lift.world_to_uv[1] = 1.0f / ((float)RIDGE_ROWS * RIDGE_STEP);
    lift.world_to_uv[2] = 0.5f / (float)RIDGE_COLUMNS - X0 / ((float)RIDGE_COLUMNS * RIDGE_STEP);
    lift.world_to_uv[3] = 0.5f / (float)RIDGE_ROWS - Z0 / ((float)RIDGE_ROWS * RIDGE_STEP);
    lift.height_scale = 1.0f;
    return lift;
}

/* The ridge's heightfield as the GPU holds it, bilinear, clamped (the reference's BTBHVolumeHeightReader). */
static float ridge_height_read(void *context, float u, float v) {
    (void)context;
    const float x = u * (float)RIDGE_COLUMNS - 0.5f;
    const float y = v * (float)RIDGE_ROWS - 0.5f;
    const float fx = floorf(x);
    const float fy = floorf(y);
    const float tx = x - fx;
    const float ty = y - fy;
    float corners[4];
    for (int corner = 0; corner < 4; ++corner) {
        int cx = (int)fx + (corner & 1);
        int cy = (int)fy + ((corner >> 1) & 1);
        cx = cx < 0 ? 0 : (cx >= (int)RIDGE_COLUMNS ? (int)RIDGE_COLUMNS - 1 : cx);
        cy = cy < 0 ? 0 : (cy >= (int)RIDGE_ROWS ? (int)RIDGE_ROWS - 1 : cy);
        corners[corner] = ridge_held[(uint32_t)cy * RIDGE_COLUMNS + (uint32_t)cx];
    }
    const float top = corners[0] + (corners[1] - corners[0]) * tx;
    const float bottom = corners[2] + (corners[3] - corners[2]) * tx;
    return top + (bottom - top) * ty;
}

/* The fields' texture, field 0 its r and field 1 its g, bilinear, clamped (the reference's BTBHVolumeFieldReader). */
static float ridge_field_read(void *context, uint32_t field, uint32_t which, float u, float v) {
    (void)context;
    (void)which;
    const float x = u * (float)RIDGE_TEXTURE_WIDTH - 0.5f;
    const float y = v * (float)RIDGE_TEXTURE_HEIGHT - 0.5f;
    const float fx = floorf(x);
    const float fy = floorf(y);
    const float tx = x - fx;
    const float ty = y - fy;
    float corners[4];
    for (int corner = 0; corner < 4; ++corner) {
        int cx = (int)fx + (corner & 1);
        int cy = (int)fy + ((corner >> 1) & 1);
        cx = cx < 0 ? 0 : (cx >= (int)RIDGE_TEXTURE_WIDTH ? (int)RIDGE_TEXTURE_WIDTH - 1 : cx);
        cy = cy < 0 ? 0 : (cy >= (int)RIDGE_TEXTURE_HEIGHT ? (int)RIDGE_TEXTURE_HEIGHT - 1 : cy);
        corners[corner] =
            (float)ridge_pixels[((uint32_t)cy * RIDGE_TEXTURE_WIDTH + (uint32_t)cx) * 4u + field] / 255.0f;
    }
    const float top = corners[0] + (corners[1] - corners[0]) * tx;
    const float bottom = corners[2] + (corners[3] - corners[2]) * tx;
    return top + (bottom - top) * ty;
}

/* A flat white ground at height y over the fields' rectangle, unlit. */
static BTBHGPUCustomMesh *flat_ground_create(BTBHGPUWindow *window, float y) {
    enum { SIDE = 33 };
    float *vertices = calloc((size_t)SIDE * SIDE * 24u, sizeof(float));
    uint32_t *indices = calloc((size_t)(SIDE - 1) * (SIDE - 1) * 6u, sizeof(uint32_t));
    assert(vertices != NULL && indices != NULL);
    for (uint32_t j = 0u; j < (uint32_t)SIDE; ++j) {
        for (uint32_t i = 0u; i < (uint32_t)SIDE; ++i) {
            float *vertex = &vertices[((size_t)j * SIDE + i) * 24u];
            vertex[0] = X0 + (RECT_X1 - X0) * (float)i / (float)(SIDE - 1);
            vertex[1] = y;
            vertex[2] = Z0 + (RECT_Z1 - Z0) * (float)j / (float)(SIDE - 1);
            vertex[4] = 1.0f;
            vertex[6] = (float)i / (float)(SIDE - 1);
            vertex[7] = (float)j / (float)(SIDE - 1);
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
    for (uint32_t j = 0u; j + 1u < (uint32_t)SIDE; ++j) {
        for (uint32_t i = 0u; i + 1u < (uint32_t)SIDE; ++i) {
            const uint32_t a = j * SIDE + i;
            const uint32_t b = a + 1u;
            const uint32_t c = a + SIDE;
            const uint32_t d = c + 1u;
            const uint32_t quad[6] = {a, c, b, b, c, d};
            memcpy(index, quad, sizeof(quad));
            index += 6;
        }
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create(window, vertices,
        (uint32_t)((size_t)SIDE * SIDE * 24u * sizeof(float)), SIDE * SIDE, indices, (SIDE - 1) * (SIDE - 1) * 6u,
        &report);
    assert(mesh != NULL);
    free(vertices);
    free(indices);
    return mesh;
}

/* The ridge's two fields: field 0 r at anchor height RIDGE_ANCHOR0, field 1 g at RIDGE_ANCHOR1 and BY_HEIGHT; both
   along the view, unlit, anchored, through a slab from under the ground to 6. */
static BTBHGPUSceneVolumes ridge_fog(BTBHGPUTexture *field_texture, uint8_t quality) {
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    volumes.quality = quality;
    volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL;
    volumes.near_distance = 0.5f;
    volumes.far_distance = 60.0f;
    volumes.slice_curve = 0.5f;
    static const float emissions[2][3] = {{0.30f, 0.15f, 0.05f}, {0.05f, 0.12f, 0.35f}};
    for (uint32_t index = 0u; index < 2u; ++index) {
        BTBHGPUSceneVolumeField *field = &volumes.fields[index];
        field->texture = field_texture;
        field->world_rect[0] = X0;
        field->world_rect[1] = Z0;
        field->world_rect[2] = RECT_X1;
        field->world_rect[3] = RECT_Z1;
        field->bottom = RIDGE_GROUND - 1.0f;
        field->top = SLAB_TOP;
        field->top_softness = index == 1u ? 1.0f : 0.0f;
        field->density = index == 0u ? 0.45f : 0.3f;
        memcpy(field->emission, emissions[index], sizeof(field->emission));
        field->anchor_height = index == 0u ? RIDGE_ANCHOR0 : RIDGE_ANCHOR1;
        field->channel = (uint8_t)index;
        field->flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT |
            BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT | (index == 1u ? BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT : 0u);
    }
    return volumes;
}

/* Where the ray through pixel point (x, y) meets the flat ground. */
static bool flat_hit(const SmokeCamera *camera, float x, float y, float point[3], float *z) {
    const float ndc_x = 2.0f * x / (float)WIDTH - 1.0f;
    const float ndc_y = 1.0f - 2.0f * y / (float)HEIGHT;
    BTBHVolumeRay ray;
    if (!btbh_volume_ray(camera->inverse, camera->view_projection, ndc_x, ndc_y, &ray) || ray.direction[1] >= 0.0f) {
        return false;
    }
    const float t = (RIDGE_GROUND - ray.origin[1]) / ray.direction[1];
    point[0] = ray.origin[0] + ray.direction[0] * t;
    point[1] = RIDGE_GROUND;
    point[2] = ray.origin[2] + ray.direction[2] * t;
    if (point[0] < X0 + 0.25f || point[0] > RECT_X1 - 0.25f || point[2] < Z0 + 0.25f || point[2] > RECT_Z1 - 0.25f) {
        return false;
    }
    *z = btbh_volume_view_depth(camera->view_projection, point);
    return true;
}

/* The ridge's lowest and highest held height (the fine march's span). */
static void ridge_span(float *low, float *high) {
    *low = ridge_held[0];
    *high = ridge_held[0];
    for (uint32_t index = 1u; index < RIDGE_COLUMNS * RIDGE_ROWS; ++index) {
        *low = fminf(*low, ridge_held[index]);
        *high = fmaxf(*high, ridge_held[index]);
    }
}

/* Review 2's independent check: the ray from c through p marched over the surface's heights (anchor plus low..high)
   in 2,000 even steps (about 2 mm of height here, against the search's 16 and 4), with no false position: how often it
   crosses the surface downward, and in *first the t of its first crossing (the last step's line; -1: none). */
static uint32_t ridge_fine(float anchor, float low, float high, const float c[3], const float p[3], float *first) {
    const float d[3] = {p[0] - c[0], p[1] - c[1], p[2] - c[2]};
    const float u_scale = 1.0f / ((float)RIDGE_COLUMNS * RIDGE_STEP);
    const float v_scale = 1.0f / ((float)RIDGE_ROWS * RIDGE_STEP);
    const float t0 = fmaxf((anchor + high - c[1]) / d[1], 0.0f);
    const float t1 = (anchor + low - c[1]) / d[1];
    *first = -1.0f;
    uint32_t crossings = 0u;
    float previous = 0.0f;
    for (uint32_t step = 0u; step <= 2000u; ++step) {
        const float t = t0 + (t1 - t0) * ((float)step / 2000.0f);
        const float x = c[0] + d[0] * t;
        const float z = c[2] + d[2] * t;
        const float h = anchor + ridge_height_read(NULL, (x - X0) * u_scale + 0.5f / (float)RIDGE_COLUMNS,
            (z - Z0) * v_scale + 0.5f / (float)RIDGE_ROWS);
        const float above = c[1] + d[1] * t - h;
        if (step > 0u && previous > 0.0f && above <= 0.0f) {
            crossings += 1u;
            if (*first < 0.0f) {
                const float step_t = (t1 - t0) / 2000.0f;
                *first = t - step_t + step_t * previous / (previous - above);
            }
        }
        previous = above;
    }
    return crossings;
}

/* The ridge at ANALYTIC: every pixel against btbh_volume_analytic_anchored, the ground's point far from the crossing.
   A march that takes one step, doesn't refine, takes the last crossing or none fails it (review 1's controls). */
static void check_ridge_analytic(SmokeWindow *smoke, BTBHGPUTexture *field_texture, BTBHGPUTexture *heightfield) {
    const Shot shot = shot_one(0.0f);
    const SmokeCamera camera = camera_at(0.0f);
    set_volumes(smoke, NULL);
    float *opaque = NULL;
    free(frame_pixels(smoke, &shot, &opaque));
    const BTBHGPUSceneHeightLift anchor = ridge_anchor_of(heightfield);
    set_anchor(smoke, &anchor);
    const BTBHGPUSceneVolumes volumes = ridge_fog(field_texture, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC);
    set_volumes(smoke, &volumes);
    float *picture = NULL;
    free(frame_pixels(smoke, &shot, &picture));
    const BTBHVolumeFroxelUniforms *froxel = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *records = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &froxel, &integrate, &apply, &analytic, &records);
    assert(analytic != NULL);
    BTBHVolumeAnchorUniforms block;
    btbh_volume_pack_anchor(&anchor, heightfield->height_low, heightfield->height_high, &block);
    uint32_t compared = 0u;
    uint32_t outliers = 0u;
    uint32_t pixels = 0u;
    uint32_t sampled = 0u;
    uint32_t multiple = 0u;
    uint32_t within_cm[2] = {0u, 0u};
    uint32_t crossed[2] = {0u, 0u};
    float low = 0.0f;
    float high = 0.0f;
    ridge_span(&low, &high);
    uint32_t far_from_ground = 0u;
    double worst = 0.0;
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            float point[3];
            float z = 0.0f;
            if (!flat_hit(&camera, (float)x + 0.5f, (float)y + 0.5f, point, &z)) {
                continue;
            }
            pixels += 1u;
            float result[4];
            btbh_volume_analytic_anchored(analytic, &block, ridge_height_read, NULL, point, z, ridge_field_read, NULL,
                result);
            const size_t at = ((size_t)y * WIDTH + x) * 4u;
            for (int channel = 0; channel < 3; ++channel) {
                const float expected = opaque[at + (size_t)channel] * result[3] + result[channel];
                const float error = fabsf(picture[at + (size_t)channel] - expected);
                const float allowed = 0.01f * fmaxf(fabsf(expected), 0.05f) + 2.0e-3f;
                worst = fmax(worst, (double)(error / allowed));
                compared += 1u;
                outliers += error > allowed ? 1u : 0u;
            }
            /* (The scene's own measures, every other pixel: rays that cross the surface more than once, and field 0's
               read point more than half a unit from the pixel's own.) */
            if ((x & 1u) == 0u && (y & 1u) == 0u) {
                sampled += 1u;
                for (uint32_t field = 0u; field < 2u; ++field) {
                    float first = -1.0f;
                    const uint32_t crossings = ridge_fine(analytic->fields[field].misc[1], low, high, camera.position,
                        point, &first);
                    multiple += field == 0u && crossings > 1u ? 1u : 0u;
                    float xz[2];
                    btbh_volume_anchor_field_point(&analytic->fields[field], &block, ridge_height_read, NULL,
                        camera.position, point, xz);
                    if (field == 0u) {
                        far_from_ground += fabsf(xz[0] - point[0]) + fabsf(xz[1] - point[2]) > 0.5f ? 1u : 0u;
                    }
                    if (first >= 0.0f) {
                        const float fx = camera.position[0] + (point[0] - camera.position[0]) * first;
                        const float fz = camera.position[2] + (point[2] - camera.position[2]) * first;
                        within_cm[field] += hypotf(xz[0] - fx, xz[1] - fz) <= 0.01f ? 1u : 0u;
                        crossed[field] += 1u;
                    }
                }
            }
        }
    }
    printf("ridge, ANALYTIC: %u pixels; of %u sampled rays %u cross the surface more than once and %u read field 0 "
           "more than half a unit from the ground's point; %u values against btbh_volume_analytic_anchored, worst %.2f "
           "of the tolerance, %u outliers\n", pixels, sampled, multiple, far_from_ground, compared, worst, outliers);
    /* (Every ray is read away from its ground point; thousands cross a ridge twice or more. Outliers: a thousandth of
       the values, as the volumes smoke allows (rays grazing a crest, where the GPU's and the CPU's filtering may part
       on whether the ray touches it); the controls' broken marches give far more.) */
    /* (Review 2: the reference's search is the shader's own, line for line, so the comparison above can't see a fault
       both share. The fine march is independent: at least 99 % of the sampled rays' anchored points lie within 1 cm
       of its first crossing, for each field's anchor height (99.2 % measured by review 2 at 0.5 mm steps; the rest
       are crests thinner than one of the 16 steps, the documented limit). A last-crossing fault in both copies puts
       the 15 % of rays that cross more than once out.) */
    printf("ridge, the march against 2,000 fine steps: field 0's anchored point within 1 cm of the first crossing on "
           "%u of %u rays, field 1's on %u of %u\n", within_cm[0], crossed[0], within_cm[1], crossed[1]);
    assert(crossed[0] > sampled * 9u / 10u && crossed[1] > sampled * 9u / 10u);
    assert(within_cm[0] * 100u >= crossed[0] * 99u && within_cm[1] * 100u >= crossed[1] * 99u);
    assert(pixels > 150000u && far_from_ground == sampled && multiple > 1000u);
    assert(outliers <= compared / 1000u);
    free(opaque);
    free(picture);
    set_volumes(smoke, NULL);
    set_anchor(smoke, NULL);
}

/* The ridge in MEDIUM's grid: every froxel's extinction against the fields' density at its centre, read where its
   column's ray meets the anchor's surface (btbh_volume_anchor_field_point), per field at its own anchor height. */
static void check_ridge_grid(SmokeWindow *smoke, BTBHGPUTexture *field_texture, BTBHGPUTexture *heightfield) {
    const Shot shot = shot_one(0.0f);
    const BTBHGPUSceneHeightLift anchor = ridge_anchor_of(heightfield);
    set_anchor(smoke, &anchor);
    const BTBHGPUSceneVolumes volumes = ridge_fog(field_texture, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM);
    set_volumes(smoke, &volumes);
    free(frame_pixels(smoke, &shot, NULL));
    SDL_GPUTexture *scatter = NULL;
    SDL_GPUTexture *emission = NULL;
    SDL_GPUTexture *integrated = NULL;
    SDL_GPUTexture *local = NULL;
    uint32_t size[3] = {0u, 0u, 0u};
    btbh_gpu_window_scene_volume_textures(smoke->window, 0u, &scatter, &emission, &integrated, &local, size);
    assert(scatter != NULL && size[0] > 0u);
    uint8_t *bytes = read_gpu_texture(smoke->window, scatter, size[0], size[1], size[2], 8u);
    const BTBHVolumeFroxelUniforms *u = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *records = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &u, &integrate, &apply, &analytic, &records);
    assert(u != NULL);
    BTBHVolumeAnchorUniforms block;
    btbh_volume_pack_anchor(&anchor, heightfield->height_low, heightfield->height_high, &block);
    const float camera[3] = {u->camera_position[0], u->camera_position[1], u->camera_position[2]};
    uint32_t compared = 0u;
    uint32_t outliers = 0u;
    uint32_t dense = 0u;
    double worst = 0.0;
    for (uint32_t k = 0u; k < size[2]; ++k) {
        for (uint32_t j = 0u; j < size[1]; ++j) {
            for (uint32_t i = 0u; i < size[0]; ++i) {
                float p[3];
                if (!btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, size, u->depth,
                        (float)i + 0.5f, (float)j + 0.5f, (float)k + 0.5f, p)) {
                    continue;
                }
                float expected = 0.0f;
                for (uint32_t index = 0u; index < 2u; ++index) {
                    const BTBHVolumeFieldUniforms *field = &u->fields[index];
                    const float profile = btbh_volume_profile(field, p[1]);
                    if (profile <= 0.0f) {
                        continue;
                    }
                    float xz[2];
                    float uv[2];
                    btbh_volume_anchor_field_point(field, &block, ridge_height_read, NULL, camera, p, xz);
                    if (!btbh_volume_field_uv(field, xz, uv)) {
                        continue;
                    }
                    const float value = btbh_volume_field_value(field, index, uv, ridge_field_read, NULL);
                    if (value <= 0.0f) {
                        continue;
                    }
                    float sigma = field->albedo_density[3] * value * profile;
                    if ((field->info[1] & BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT) != 0u) {
                        sigma *= btbh_volume_by_height(camera, p);
                    }
                    expected += sigma;
                }
                const size_t at = ((((size_t)k * size[1] + j) * size[0] + i) * 4u + 3u) * 2u;
                uint16_t half = 0u;
                memcpy(&half, bytes + at, 2u);
                const float gpu = btbh_volume_half_to_float(half);
                const float error = fabsf(gpu - expected);
                const float allowed = 0.01f * fabsf(expected) + 2.0e-3f;
                worst = fmax(worst, (double)(error / allowed));
                compared += 1u;
                outliers += error > allowed ? 1u : 0u;
                dense += expected > 0.05f ? 1u : 0u;
            }
        }
    }
    printf("ridge, MEDIUM: %u froxels (%u with a density) against the anchored read, worst %.2f of the tolerance, %u "
           "outliers\n", compared, dense, worst, outliers);
    assert(compared == size[0] * size[1] * size[2] && dense > compared / 10u);
    assert(outliers <= compared / 1000u);
    free(bytes);
    set_volumes(smoke, NULL);
    set_anchor(smoke, NULL);
}

static void check_ridge(SmokeWindow *smoke) {
    float *given = calloc((size_t)RIDGE_COLUMNS * RIDGE_ROWS, sizeof(float));
    assert(given != NULL);
    ridge_fill(given);
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *heightfield = btbh_gpu_window_heightfield_create(smoke->window, given, RIDGE_COLUMNS, RIDGE_ROWS,
        &report);
    assert(heightfield != NULL);
    BTBHGPUTexture *field_texture = btbh_gpu_window_texture_create_rgba8_ex(smoke->window, ridge_pixels,
        RIDGE_TEXTURE_WIDTH, RIDGE_TEXTURE_HEIGHT, 0u, BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP,
        BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    assert(field_texture != NULL);
    BTBHGPUCustomMesh *terrain = smoke->ground;
    smoke->ground = flat_ground_create(smoke->window, RIDGE_GROUND);
    check_ridge_analytic(smoke, field_texture, heightfield);
    check_ridge_grid(smoke, field_texture, heightfield);
    btbh_gpu_custom_mesh_destroy(smoke->ground);
    smoke->ground = terrain;
    btbh_gpu_texture_destroy(field_texture);
    btbh_gpu_texture_destroy(heightfield);
    free(given);
}

/* ---- The plane, to the byte ---- */

static void check_plane(SmokeWindow *smoke, BTBHGPUDevice *device) {
    static const uint8_t qualities[2] = {BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM};
    const Shot shot = shot_one(0.0f);
    for (uint32_t which = 0u; which < 2u; ++which) {
        const uint8_t quality = qualities[which];
        const char *name = which == 0u ? "ANALYTIC" : "MEDIUM";
        set_anchor(smoke, NULL);
        const BTBHGPUSceneVolumes plane = fog_of_war(smoke, quality, false, 0.35f);
        const BTBHGPUSceneVolumes lifted = fog_of_war(smoke, quality, true, 0.35f);
        set_volumes(smoke, &plane);
        uint8_t *reference = frame_pixels(smoke, &shot, NULL);
        const uint32_t passes = btbh_gpu_window_scene_volume_passes(smoke->window);
        /* The bit without an anchor. */
        set_volumes(smoke, &lifted);
        uint8_t *frame = frame_pixels(smoke, &shot, NULL);
        const uint32_t without_anchor = differing_pixels(reference, frame);
        free(frame);
        /* An anchor no field takes. */
        const BTBHGPUSceneHeightLift anchor = anchor_of(smoke->heightfield);
        set_anchor(smoke, &anchor);
        set_volumes(smoke, &plane);
        frame = frame_pixels(smoke, &shot, NULL);
        const uint32_t unused_anchor = differing_pixels(reference, frame);
        free(frame);
        /* The anchor taken: the picture changes. */
        set_volumes(smoke, &lifted);
        frame = frame_pixels(smoke, &shot, NULL);
        const uint32_t taken = differing_pixels(reference, frame);
        assert(btbh_gpu_window_scene_volume_passes(smoke->window) == passes);
        free(frame);
        /* Cleared; a lift without a heightfield. */
        set_anchor(smoke, NULL);
        frame = frame_pixels(smoke, &shot, NULL);
        const uint32_t cleared = differing_pixels(reference, frame);
        free(frame);
        BTBHGPUSceneHeightLift empty = anchor;
        empty.heightfield = NULL;
        set_anchor(smoke, &empty);
        frame = frame_pixels(smoke, &shot, NULL);
        const uint32_t no_heightfield = differing_pixels(reference, frame);
        free(frame);
        /* A destroyed heightfield clears the anchor. */
        set_anchor(smoke, &anchor);
        btbh_gpu_texture_destroy(smoke->heightfield);
        smoke->heightfield = NULL;
        assert(smoke->window->volume_anchor.heightfield == NULL);
        frame = frame_pixels(smoke, &shot, NULL);
        const uint32_t destroyed = differing_pixels(reference, frame);
        free(frame);
        smoke->heightfield = heightfield_create(smoke->window, heights);
        printf("plane, %s: against the frame without the bit (anchor_height 0.35), the bit without an anchor %u px, an "
               "anchor no field takes %u, cleared %u, a lift without a heightfield %u, a destroyed heightfield %u; the "
               "anchor taken %u\n", name, without_anchor, unused_anchor, cleared, no_heightfield, destroyed, taken);
        assert(without_anchor == 0u && unused_anchor == 0u && cleared == 0u && no_heightfield == 0u &&
            destroyed == 0u);
        assert(taken > 1000u);
        free(reference);
    }
    /* A flat heightfield at 0 under anchor_height 0.35 reads the plane y = 0.35 within a hundredth of the picture. */
    {
        float *flat = calloc((size_t)COLUMNS * ROWS, sizeof(float));
        assert(flat != NULL);
        SmokeWindow other = open_window(device, "BTBH volume anchor smoke (flat)");
        BTBHGPUTexture *flat_field = heightfield_create(other.window, flat);
        const BTBHGPUSceneVolumes plane = fog_of_war(&other, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, false, 0.35f);
        const BTBHGPUSceneVolumes lifted = fog_of_war(&other, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, true, 0.35f);
        set_volumes(&other, &plane);
        float *reference = NULL;
        free(frame_pixels(&other, &shot, &reference));
        const BTBHGPUSceneHeightLift anchor = anchor_of(flat_field);
        set_anchor(&other, &anchor);
        set_volumes(&other, &lifted);
        float *picture = NULL;
        free(frame_pixels(&other, &shot, &picture));
        float worst = 0.0f;
        uint32_t over = 0u;
        for (size_t index = 0u; index < (size_t)WIDTH * HEIGHT * 4u; ++index) {
            const float difference = fabsf(picture[index] - reference[index]);
            worst = fmaxf(worst, difference);
            over += difference > 0.01f ? 1u : 0u;
        }
        printf("plane: a flat heightfield reads the plane's picture, %u values more than 0.01 off (worst %.4f)\n", over,
            (double)worst);
        assert(over <= 64u);
        free(reference);
        free(picture);
        btbh_gpu_texture_destroy(flat_field);
        close_window(&other);
        free(flat);
    }
}

/* ---- Refusals ---- */

static void refuse(SmokeWindow *smoke, const BTBHGPUSceneHeightLift *anchor, const char *needle) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_volume_anchor(smoke->window, anchor, &report);
    if (result != BTBH_GPU_INVALID_ARGUMENT || strstr(report.message, needle) == NULL) {
        fprintf(stderr, "expected a refusal naming \"%s\", got %d \"%s\"\n", needle, (int)result, report.message);
        assert(false);
    }
}

static void check_refusals(SmokeWindow *smoke, BTBHGPUDevice *device) {
    const Shot shot = shot_one(0.0f);
    const BTBHGPUSceneHeightLift anchor = anchor_of(smoke->heightfield);
    set_anchor(smoke, &anchor);
    const BTBHGPUSceneVolumes lifted = fog_of_war(smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, true, 0.0f);
    set_volumes(smoke, &lifted);
    uint8_t *reference = frame_pixels(smoke, &shot, NULL);
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volume_anchor(NULL, &anchor, &report) == BTBH_GPU_INVALID_ARGUMENT);
    BTBHGPUSceneHeightLift bad = anchor;
    bad.heightfield = smoke->field;
    refuse(smoke, &bad, "heightfield isn't one");
    SmokeWindow other = open_window(device, "BTBH volume anchor smoke (another window)");
    bad = anchor;
    bad.heightfield = other.heightfield;
    refuse(smoke, &bad, "another window");
    bad = anchor;
    bad.world_to_uv[0] = 0.0f;
    refuse(smoke, &bad, "world_to_uv's scales");
    bad = anchor;
    bad.height_offset = NAN;
    refuse(smoke, &bad, "height_offset must be finite");
    bad = anchor;
    bad.flags = 2u;
    refuse(smoke, &bad, "flags has a bit");
    bad = anchor;
    bad.reserved = 1u;
    refuse(smoke, &bad, "reserved must be 0");
    /* (The anchor it had is kept: the same frame.) */
    uint8_t *frame = frame_pixels(smoke, &shot, NULL);
    assert(differing_pixels(reference, frame) == 0u);
    free(frame);
    /* KEEP_NORMALS changes nothing here: accepted, the same frame. */
    BTBHGPUSceneHeightLift keep = anchor;
    keep.flags = BTBH_GPU_SCENE_HEIGHT_LIFT_KEEP_NORMALS;
    set_anchor(smoke, &keep);
    frame = frame_pixels(smoke, &shot, NULL);
    assert(differing_pixels(reference, frame) == 0u);
    free(frame);
    /* The bit without ALONG_VIEW. */
    BTBHGPUSceneVolumes wrong = lifted;
    wrong.fields[1].flags = BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT | BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volumes(smoke->window, &wrong, &report) == BTBH_GPU_INVALID_ARGUMENT &&
        strstr(report.message, "Volume field 1: flags has ANCHOR_LIFT without ALONG_VIEW") != NULL);
    close_window(&other);
    free(reference);
    set_volumes(smoke, NULL);
    set_anchor(smoke, NULL);
    printf("refusals: a texture that isn't a heightfield, another window's, a scale of 0, an offset not finite, an "
           "unknown flag, reserved, the bit without ALONG_VIEW; the anchor kept; KEEP_NORMALS taken\n");
}

/* ---- Prewarm ---- */

/* The lazy creation log's entries of the volumes since the last call; *anchor those of an anchor variant. */
static uint32_t volume_entries(BTBHGPUWindow *window, uint32_t *anchor, bool print) {
    BTBHGPULazyCreationEntry entries[64];
    uint32_t found = 0u;
    *anchor = 0u;
    for (;;) {
        uint32_t count = 0u;
        assert(btbh_gpu_window_lazy_creation_report(window, entries, 64u, &count) == BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            if (strstr(entries[index].name, "volume") != NULL) {
                found += 1u;
                *anchor += strstr(entries[index].name, "anchor") != NULL ? 1u : 0u;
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
    static const uint8_t qualities[2] = {BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM};
    for (uint32_t which = 0u; which < 2u; ++which) {
        for (uint32_t prewarmed = 0u; prewarmed < 2u; ++prewarmed) {
            SmokeWindow smoke = open_window(device, "BTBH volume anchor smoke (prewarm)");
            const BTBHGPUSceneHeightLift anchor = anchor_of(smoke.heightfield);
            set_anchor(&smoke, &anchor);
            const BTBHGPUSceneVolumes volumes = fog_of_war(&smoke, qualities[which], true, 0.0f);
            set_volumes(&smoke, &volumes);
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
                memset(views, 0, sizeof(views));
                const SmokeCamera camera = camera_at(0.0f);
                for (uint32_t index = 0u; index < 2u; ++index) {
                    memcpy(views[index].view_projection, camera.view_projection, sizeof(camera.view_projection));
                    memcpy(views[index].right, camera.right, sizeof(camera.right));
                    memcpy(views[index].up, camera.up, sizeof(camera.up));
                    memcpy(views[index].position, camera.position, sizeof(camera.position));
                    views[index].clip[0] = index == 0u ? -1.0f : 1.0f;
                    views[index].clip[2] = (index == 0u ? 0.5f : -0.5f) * (float)WIDTH;
                }
                result = btbh_gpu_window_scene_prewarm_views(smoke.window, set->paths[0], set->paths[1],
                    set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7],
                    set->paths[8], set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, views, 2u,
                    &lighting, &post, &batch, 1u, &report);
                assert(result == BTBH_GPU_OK);
            }
            uint32_t anchored = 0u;
            (void)volume_entries(smoke.window, &anchored, false);
            Shot shot = shot_one(0.0f);
            free(frame_pixels(&smoke, &shot, NULL));
            shot.views = 2u;
            shot.eye_x1 = 0.0f;
            free(frame_pixels(&smoke, &shot, NULL));
            const uint32_t made = volume_entries(smoke.window, &anchored, prewarmed == 0u);
            printf("prewarm, %s, %s: the first frames (one view, two) made %u things of the volumes', %u of them an "
                   "anchor variant\n", which == 0u ? "ANALYTIC" : "MEDIUM",
                prewarmed == 1u ? "prewarmed" : "not prewarmed", made, anchored);
            if (prewarmed == 1u) {
                assert(made == 0u);
            } else {
                assert(anchored >= 1u);
            }
            btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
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
    static const char *const skipped[2] = {"production_volume_analytic_anchor.frag",
        "production_volume_froxel_anchor.comp"};
    static const uint8_t qualities[2] = {BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM};
    for (uint32_t which = 0u; which < 2u; ++which) {
        ShaderCopy copy;
        memset(&copy, 0, sizeof(copy));
        char skip[128];
        (void)snprintf(skip, sizeof(skip), "%s.", skipped[which]);
        copy.skip = skip;
        (void)snprintf(copy.from, sizeof(copy.from), "%s", BTBH_GPU_SMOKE_SHADER_DIR);
        const char *base = SDL_GetPrefPath("btbh", "volume-anchor-smoke");
        assert(base != NULL);
        (void)snprintf(copy.to, sizeof(copy.to), "%sshaders%u", base, which);
        SDL_free((void *)base);
        (void)SDL_CreateDirectory(copy.to);
        assert(SDL_EnumerateDirectory(copy.from, copy_shader_file, &copy));
        assert(copy.copied > 20u);
        ShaderSet missing;
        shader_set_in(&missing, copy.to);
        SmokeWindow smoke = open_window(device, "BTBH volume anchor smoke (missing variant)");
        Shot shot = shot_one(0.0f);
        shot.shaders = &missing;
        /* The plane's frame draws without it ... */
        BTBHGPUSceneVolumes volumes = fog_of_war(&smoke, qualities[which], false, 0.0f);
        set_volumes(&smoke, &volumes);
        const BTBHGPUSceneHeightLift anchor = anchor_of(smoke.heightfield);
        set_anchor(&smoke, &anchor);
        free(frame_pixels(&smoke, &shot, NULL));
        /* ... the anchored one fails, naming it. */
        volumes = fog_of_war(&smoke, qualities[which], true, 0.0f);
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
        close_window(&smoke);
    }
    printf("missing variant: without production_volume_analytic_anchor.frag (ANALYTIC) or "
           "production_volume_froxel_anchor.comp (MEDIUM) an anchored frame fails naming it; the plane's draws\n");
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
    terrain_fill();
    SmokeWindow smoke = open_window(device, "BTBH volume anchor smoke");

    /* (First, the check a broken march fails: one step, no refinement, the last crossing, none.) */
    check_ridge(&smoke);
    /* (The tolerances, review 1: at ANALYTIC the crossing of half the optical depth is exact but for the field's
       6.25 cm texel ramp sampled at pixel centres and the GPU's 8-bit filter weights, measured 0.06-0.09 px: a quarter
       pixel. In MEDIUM's grid the field is read at froxel centres and the half transmittance falls midway between the
       two either side of the edge, at most half a froxel off (360 / 54 / 2 = 3.33 px; measured 1.77 and 2.84, the
       plane's on level 0 the same): 3.4 px.) */
    check_edges(&smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, false, 0.25f, "ANALYTIC");
    check_edges(&smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, false, 3.4f, "MEDIUM");
    check_edges(&smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, true, 3.4f, "MEDIUM, the global medium's own cap");
    check_views(&smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, 0.25f, "ANALYTIC");
    check_views(&smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, 3.4f, "MEDIUM");
    check_reference(&smoke);
    check_plane(&smoke, device);
    check_refusals(&smoke, device);
    check_prewarm(device);
    check_missing(device);

    close_window(&smoke);
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("volume anchor smoke passed\n");
    return 0;
}
