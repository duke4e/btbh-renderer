/* Distortion sources on the height lift (BTBH_GPU_SCENE_DISTORTION_LIFT, btbh_gpu_window_scene_set_distortion_lift;
 * RFC 0018 phase 2, since 0.32.0). Hidden windows of 320 x 180; each frame is copied out of the window and read back,
 * and so are the offset field and FSR 3's reactive mask (through the core's btbh_gpu_window_scene_distortion_textures).
 *
 * The scene: an unlit ground of smooth colour bands on a lattice of 0.25 units (x -16..16, z -36..12), drawn as two
 * same-material tiles lifted by a heightfield on that lattice (BTBHGPUSceneGeometryBatch.height_lift), under a camera
 * looking down at 45 degrees, tone mapped with ACES and nothing else in the chain. The heightfields: `slope`, a 0.3
 * rise along x and 0.1 toward the camera with a smooth ridge 0.8 high along z at x = -4; `zero`, all 0; `bump`, all 0
 * but one sample by a corner of a ring's bounds, outside its band; `plateau`, 30 units up with a 0.3 rise.
 *
 * - On the surface: on `slope`, a ring on the rise, a ring over the ridge, a ring with chroma, a ring past the fold
 *   clamp, a disc's haze, a level strip and a rising one (its ends 0.15 and 0.6 over the ground), and a lifted ring
 *   beside a facing disc without the flag. The field read back against the CPU's (btbh_gpu_distortion.h: each texel's
 *   ray met with the shape lifted on the lift's own bilinear surface, btbh_distortion_lift_field_at, not the grid's
 *   triangles) within LIFT_FIELD_TOLERANCE of the case's strongest displacement but for LIFT_FIELD_RIM_LIMIT of its
 *   texels, and the frame against the undisplaced one resampled by that field. Negative controls: the same rings
 *   level at their middle's ground plus their height (v2's way before this) and level at their own height (the plane)
 *   are each far off the GPU's field (more than NEGATIVE_SHARE of the covered texels past the tolerance). The ring on
 *   the rise on the same surface given other ways: heights negated under height_scale -1 (the field to the bit) and
 *   mirrored along x under a negative world_to_uv scale (within GRID_LEVEL_TOLERANCE); a ring across the heightfield's
 *   edge (the survey's lowest the edge column's); a ring under a camera turned 35 degrees.
 * - Level ground, to the byte: LIFT on `zero` draws the frame (and the field) of the same ring without the flag; on
 *   `zero` with height_offset 0.5, the frame of the unflagged ring 0.5 higher. On `bump` (level under the ring's band,
 *   not under all of its bounds: drawn on the grid) the clamp the plane's to the bit, past it, and the field within
 *   GRID_LEVEL_TOLERANCE of the plane's.
 * - Without a lift, to the byte: LIFT with no lift set, a lift without a heightfield, a cleared lift and a destroyed
 *   heightfield draw the frame of the same sources without the flag; so does LIFT on a frame without the post flag
 *   (nothing drawn).
 * - Bounds: a lifted ring on `plateau` under a camera over it is drawn (unlifted it is culled there); with the camera
 *   at the street, a HAZE ring (no clamp, so no test of its centre behind the camera) lifted 30 units up and away is
 *   culled, and the frame is the frame without it, where the same ring unflagged is drawn.
 * - Scene views: a vertical split of one camera with a lifted ring on the rise across the line equals the one-view
 *   frame farther than VIEW_BAND render pixels from the line.
 * - FSR 3 (from half the size, where the device has it): the reactive mask under a lifted ring holds min(1, |d| / 6)
 *   times the frame's reactive scale.
 * - Refusals: of the lift (a NULL window, a texture that isn't a heightfield, another window's heightfield, a scale of
 *   0, a height scale or offset not finite, an unknown flag, reserved), keeping the lift it had; KEEP_NORMALS taken;
 *   of a source (LIFT without FLAT, an unknown flag).
 * - Prewarm: after a prewarm with the flag while a lift is set, the first frame with sources on uneven ground makes
 *   nothing; after one with no lift set, the lazy creation log names the lifted pipeline, which a prewarm makes.
 * - A shader directory without production_distortion_lift.vert: a frame with a lifted source on the rise fails naming
 *   it, frames with unflagged sources or lifted ones on level ground draw, and a prewarm with the flag and a lift fails
 *   naming it.
 * - BTBH_GPU_SCENE_RUNS=verify (its _runs_verify test): the ground's two tiles are a run, and the window's run checks
 *   find no difference.
 *
 * BTBH_DISTORTION_LIFT_DUMP=<dir> writes the images. It needs a GPU and the production shaders; with no device it is
 * skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_message.h"
#include "btbh_gpu_smoke_runs_verify.h"
#include "btbh_gpu_distortion.h"
#include "btbh_gpu_hdr.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>

#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(BTBH_GPU_SCENE_HAS_DISTORTION_LIFT)
#error "BTBH_GPU_SCENE_HAS_DISTORTION_LIFT"
#endif

#define SMOKE_SKIP 77
#define WIDTH 320u
#define HEIGHT 180u
/* The heightfields' and the ground's lattice: a sample every STEP from (X0, Z0), COLUMNS along x, ROWS along z. */
#define COLUMNS 129u
#define ROWS 193u
#define STEP 0.25f
#define X0 (-16.0f)
#define Z0 (-36.0f)
/* The field read back against the CPU's lifted shape: per texel, the displacement's error within this share of the
   case's strongest displacement plus LIFT_FIELD_FLOOR render pixels. The GPU draws the shape on a grid of 16 x 16
   cells, flat across each triangle, and takes the outward direction from a pixel's differences; the CPU meets each ray
   with the bilinear surface itself and takes central differences. A texel where the two round apart (a shape's rim, a
   grid line on the ridge's flank) may differ more, at most LIFT_FIELD_RIM_LIMIT of the texels the shape covers. */
#define LIFT_FIELD_TOLERANCE 0.05f
#define LIFT_FIELD_FLOOR 0.05f
#define LIFT_FIELD_RIM_LIMIT 0.02f
/* A negative control is off by more than the tolerance at more than this share of the texels its shape covers. */
#define NEGATIVE_SHARE 0.25f
/* The frame against the undisplaced one resampled by the CPU's field (as the distortion smoke's). */
#define IMAGE_TOLERANCE 4
#define IMAGE_OUTLIERS 0.004f
/* On level ground drawn on the grid: the field within this many render pixels of the plane's at every texel. */
#define GRID_LEVEL_TOLERANCE 0.02f
/* Scene views: render pixels from the line beyond which a split frame equals the one-view frame. */
#define VIEW_BAND 9.5f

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

/* ---- The heightfields ---- */

enum {
    FIELD_SLOPE = 0,
    FIELD_ZERO = 1,
    FIELD_BUMP = 2,
    FIELD_PLATEAU = 3,
    /* `slope` given another way: its heights negated (drawn with height_scale -1), and mirrored along x (drawn with a
       negative world_to_uv scale). */
    FIELD_NEGATED = 4,
    FIELD_MIRRORED = 5,
    FIELD_COUNT = 6
};

static float field_heights[FIELD_COUNT][COLUMNS * ROWS];

/* The ridge on the rise, running along z: 0.8 high at x = -4, smooth to nothing 2.5 either side (its flanks 0.49
   steep at most). */
static float ridge(float x) {
    const float t = (x + 4.0f) / 2.5f;
    return fabsf(t) < 1.0f ? 0.8f * (1.0f - t * t) * (1.0f - t * t) : 0.0f;
}

static void fill_heights(void) {
    for (uint32_t j = 0u; j < ROWS; ++j) {
        for (uint32_t i = 0u; i < COLUMNS; ++i) {
            const float x = X0 + STEP * (float)i;
            const float z = Z0 + STEP * (float)j;
            const size_t at = (size_t)j * COLUMNS + i;
            field_heights[FIELD_SLOPE][at] = 0.3f * x - 0.1f * z + ridge(x);
            field_heights[FIELD_ZERO][at] = 0.0f;
            field_heights[FIELD_BUMP][at] = 0.0f;
            field_heights[FIELD_PLATEAU][at] = 30.0f + 0.3f * x;
        }
    }
    /* The bump: the sample at (2.75, 2.75), inside the bounds of a ring of extent 2.9 at the origin but 3.89 from its
       centre, so that its bilinear reach (0.25 each way) stays 3.54 or more from it: outside the band. */
    const uint32_t i = (uint32_t)((2.75f - X0) / STEP + 0.5f);
    const uint32_t j = (uint32_t)((2.75f - Z0) / STEP + 0.5f);
    field_heights[FIELD_BUMP][(size_t)j * COLUMNS + i] = 1.0f;
    for (uint32_t row = 0u; row < ROWS; ++row) {
        for (uint32_t column = 0u; column < COLUMNS; ++column) {
            const size_t at = (size_t)row * COLUMNS + column;
            field_heights[FIELD_NEGATED][at] = -field_heights[FIELD_SLOPE][at];
            field_heights[FIELD_MIRRORED][at] =
                field_heights[FIELD_SLOPE][(size_t)row * COLUMNS + (COLUMNS - 1u - column)];
        }
    }
}

/* ---- Windows ---- */

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *tiles[2];
    BTBHGPUTexture *fields[FIELD_COUNT];
    BTBHGPUTexture *frame;
} SmokeWindow;

/* The lift of a heightfield on the lattice (btbh_gpu.h's btbh_gpu_window_heightfield_create), heights as they are,
   raised by `offset`. */
static BTBHGPUSceneHeightLift lift_of(BTBHGPUTexture *heightfield, float offset) {
    BTBHGPUSceneHeightLift lift;
    memset(&lift, 0, sizeof(lift));
    lift.heightfield = heightfield;
    lift.world_to_uv[0] = 1.0f / ((float)COLUMNS * STEP);
    lift.world_to_uv[1] = 1.0f / ((float)ROWS * STEP);
    lift.world_to_uv[2] = 0.5f / (float)COLUMNS - X0 / ((float)COLUMNS * STEP);
    lift.world_to_uv[3] = 0.5f / (float)ROWS - Z0 / ((float)ROWS * STEP);
    lift.height_scale = 1.0f;
    lift.height_offset = offset;
    return lift;
}

/* The CPU's reading of a window's lift of heightfield `which` (btbh_gpu_distortion.h). */
static BTBHDistortionLift cpu_lift(const SmokeWindow *smoke, uint32_t which, float offset) {
    const BTBHGPUSceneHeightLift lift = lift_of(smoke->fields[which], offset);
    BTBHDistortionLift out;
    btbh_distortion_lift_of(&lift, field_heights[which], COLUMNS, ROWS, smoke->fields[which]->height_low,
        smoke->fields[which]->height_high, &out);
    return out;
}

/* A ground: the lift its tiles are drawn with, which the window's distortion lift takes too, and the CPU's reading of
   it. SLOPE: `slope`; NEGATED and MIRRORED: the same surface from FIELD_NEGATED with height_scale -1, and from
   FIELD_MIRRORED with world_to_uv[0] negated (and its offset 1 - it); SHIFTED: `slope` moved 15 units along +x and
   raised 4.8, so that its edge (x -1, where its lowest column, at 0 to -1 or so, carries on flat) crosses the frame. */
enum {
    GROUND_SLOPE = 0,
    GROUND_NEGATED = 1,
    GROUND_MIRRORED = 2,
    GROUND_SHIFTED = 3
};

typedef struct Ground {
    BTBHGPUSceneHeightLift lift;
    BTBHDistortionLift cpu;
} Ground;

static Ground ground_of(const SmokeWindow *smoke, int kind) {
    Ground ground;
    memset(&ground, 0, sizeof(ground));
    uint32_t which = FIELD_SLOPE;
    if (kind == GROUND_NEGATED) {
        which = FIELD_NEGATED;
    } else if (kind == GROUND_MIRRORED) {
        which = FIELD_MIRRORED;
    }
    ground.lift = lift_of(smoke->fields[which], 0.0f);
    if (kind == GROUND_NEGATED) {
        ground.lift.height_scale = -1.0f;
    } else if (kind == GROUND_MIRRORED) {
        ground.lift.world_to_uv[0] = -ground.lift.world_to_uv[0];
        ground.lift.world_to_uv[2] = 1.0f - ground.lift.world_to_uv[2];
    } else if (kind == GROUND_SHIFTED) {
        ground.lift.world_to_uv[2] -= 15.0f * ground.lift.world_to_uv[0];
        ground.lift.height_offset = 4.8f;
    }
    btbh_distortion_lift_of(&ground.lift, field_heights[which], COLUMNS, ROWS, smoke->fields[which]->height_low,
        smoke->fields[which]->height_high, &ground.cpu);
    return ground;
}

static void set_lift(SmokeWindow *smoke, const BTBHGPUSceneHeightLift *lift) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_distortion_lift(smoke->window, lift, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "set_distortion_lift: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK && report.result == BTBH_GPU_OK);
}

/* ---- Cameras ---- */

typedef struct SmokeCamera {
    float view_projection[16];
    float inverse[16];
    float right[3];
    float up[3];
    float position[3];
} SmokeCamera;

#define CAMERA_NEAR 0.1f
#define CAMERA_FAR 80.0f
#define CAMERA_FOV 0.85f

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
    double a[4][8];
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            a[row][column] = m[column * 4 + row];
            a[row][column + 4] = row == column ? 1.0 : 0.0;
        }
    }
    for (int pivot = 0; pivot < 4; ++pivot) {
        int best = pivot;
        for (int row = pivot + 1; row < 4; ++row) {
            if (fabs(a[row][pivot]) > fabs(a[best][pivot])) {
                best = row;
            }
        }
        for (int column = 0; column < 8; ++column) {
            const double swap = a[pivot][column];
            a[pivot][column] = a[best][column];
            a[best][column] = swap;
        }
        const double scale = a[pivot][pivot];
        assert(fabs(scale) > 1.0e-12);
        for (int column = 0; column < 8; ++column) {
            a[pivot][column] /= scale;
        }
        for (int row = 0; row < 4; ++row) {
            if (row != pivot) {
                const double factor = a[row][pivot];
                for (int column = 0; column < 8; ++column) {
                    a[row][column] -= factor * a[pivot][column];
                }
            }
        }
    }
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            out[column * 4 + row] = (float)a[row][column + 4];
        }
    }
}

/* Looking down at 45 degrees on (eye_x, base, 0) from 8 up and 8 back, turned `yaw` radians about it (0: from +z). */
static SmokeCamera camera_at(float eye_x, float base, float yaw, uint32_t width, uint32_t height) {
    SmokeCamera camera;
    memset(&camera, 0, sizeof(camera));
    const float side_step = yaw == 0.0f ? 0.0f : 8.0f * sinf(yaw);
    const float back_step = yaw == 0.0f ? 8.0f : 8.0f * cosf(yaw);
    const float eye[3] = {eye_x + side_step, base + 8.0f, back_step};
    float forward[3] = {yaw == 0.0f ? 0.0f : -side_step, -8.0f, -back_step};
    (void)btbh_distortion_normalize3(forward, 0.0f);
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    float side[3];
    btbh_distortion_cross3(forward, world_up, side);
    (void)btbh_distortion_normalize3(side, 0.0f);
    float up[3];
    btbh_distortion_cross3(side, forward, up);
    const float view[16] = {
        side[0], up[0], -forward[0], 0.0f,
        side[1], up[1], -forward[1], 0.0f,
        side[2], up[2], -forward[2], 0.0f,
        -btbh_distortion_dot3(eye, side), -btbh_distortion_dot3(eye, up), btbh_distortion_dot3(eye, forward), 1.0f,
    };
    const float h = 1.0f / tanf(0.5f * CAMERA_FOV);
    const float aspect = (float)width / (float)height;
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

/* ---- The scene ---- */

static BTBHGPUSceneLighting lighting_plain(void) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    lighting.ambient_red = 1.0f;
    lighting.ambient_green = 1.0f;
    lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = 0.35f;
    lighting.directional_energy = 2.0f;
    lighting.directional_red = 1.0f;
    lighting.directional_green = 1.0f;
    lighting.directional_blue = 1.0f;
    lighting.directional_y = -1.0f;
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    return lighting;
}

static BTBHGPUScenePost post_plain(uint8_t upscale_mode, bool flag) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_ACES;
    post.upscale_mode = upscale_mode;
    post.temporal_camera_near = CAMERA_NEAR;
    post.temporal_camera_far = CAMERA_FAR;
    post.temporal_vertical_fov = CAMERA_FOV;
    post.temporal_frame_seconds = 1.0f / 60.0f;
    post.temporal_meters_per_unit = 1.0f;
    post.temporal_reactive_scale = 0.8f;
    post.flags = flag ? (uint8_t)BTBH_GPU_SCENE_POST_DISTORTION : 0u;
    return post;
}

/* The ground's colour: smooth bands, every channel within 0.1..0.8 (the tone map stays nearly linear there). */
static void ground_colour(float x, float z, float out[3]) {
    out[0] = 0.45f + 0.33f * sinf(0.9f * x + 0.3f * z);
    out[1] = 0.45f + 0.33f * sinf(0.75f * z - 0.2f * x + 1.0f);
    out[2] = 0.45f + 0.33f * sinf(0.55f * (x + z) + 2.0f);
}

/* A tile of the ground: the lattice's columns first..last (all its rows) at y 0, facing up, its vertex colours
   ground_colour; 24 floats a vertex. Lifted, its vertices are the heightfield's samples. */
static BTBHGPUCustomMesh *create_tile(BTBHGPUWindow *window, uint32_t first, uint32_t last) {
    const uint32_t columns = last - first + 1u;
    const uint32_t vertex_count = columns * ROWS;
    const uint32_t index_count = (columns - 1u) * (ROWS - 1u) * 6u;
    float *vertices = calloc((size_t)vertex_count * 24u, sizeof(float));
    uint32_t *indices = calloc((size_t)index_count, sizeof(uint32_t));
    assert(vertices != NULL && indices != NULL);
    for (uint32_t row = 0u; row < ROWS; ++row) {
        for (uint32_t column = 0u; column < columns; ++column) {
            float *vertex = &vertices[((size_t)row * columns + column) * 24u];
            const float x = X0 + STEP * (float)(first + column);
            const float z = Z0 + STEP * (float)row;
            vertex[0] = x;
            vertex[1] = 0.0f;
            vertex[2] = z;
            vertex[4] = 1.0f;
            vertex[6] = (float)column / (float)(columns - 1u);
            vertex[7] = (float)row / (float)(ROWS - 1u);
            vertex[8] = 1.0f;
            vertex[11] = 1.0f;
            float colour[3];
            ground_colour(x, z, colour);
            vertex[12] = colour[0];
            vertex[13] = colour[1];
            vertex[14] = colour[2];
            vertex[15] = 1.0f;
            vertex[20] = 1.0f;
        }
    }
    uint32_t *index = indices;
    for (uint32_t row = 0u; row + 1u < ROWS; ++row) {
        for (uint32_t column = 0u; column + 1u < columns; ++column) {
            const uint32_t a = row * columns + column;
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
        (uint32_t)((size_t)vertex_count * 24u * sizeof(float)), vertex_count, indices, index_count, &report);
    if (mesh == NULL) {
        fprintf(stderr, "tile: %s\n", report.message);
    }
    assert(mesh != NULL);
    free(vertices);
    free(indices);
    return mesh;
}

static void instance(float out[24]) {
    memset(out, 0, 24 * sizeof(float));
    out[0] = 1.0f;
    out[5] = 1.0f;
    out[10] = 1.0f;
    out[15] = 1.0f;
    out[16] = 1.0f;
    out[17] = 1.0f;
    out[18] = 1.0f;
    out[19] = 1.0f;
}

/* A tile's batch: unlit, opaque, lifted by `lift` (NULL: flat at 0), casting no shadow (a lifted batch's rule). */
static BTBHGPUSceneGeometryBatch tile_batch(BTBHGPUCustomMesh *tile, const BTBHGPUSceneHeightLift *lift) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = tile;
    batch.material_slot = -1;
    batch.first_instance = 0u;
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
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;   /* (with compare ALWAYS and reference 0: no stencil) */
    batch.flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
    batch.height_lift = lift;
    return batch;
}

typedef struct Params {
    const ShaderSet *shaders;
    bool flag;
    /* The ground's lift (NULL: flat at 0). */
    const BTBHGPUSceneHeightLift *ground;
    /* Two views of one camera, split at the frame's middle (view 0 left). */
    bool split;
    uint8_t upscale_mode;
    uint32_t render_width;
    uint32_t render_height;
    float eye_x;
    float base;
    float yaw;
} Params;

static Params params_default(const BTBHGPUSceneHeightLift *ground) {
    Params params;
    memset(&params, 0, sizeof(params));
    params.shaders = &shaders;
    params.flag = true;
    params.ground = ground;
    params.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    params.render_width = WIDTH;
    params.render_height = HEIGHT;
    return params;
}

static BTBHGPUResult present(SmokeWindow *smoke, const Params *params, BTBHGPUSceneReport *report) {
    float instances[24];
    instance(instances);
    const BTBHGPUSceneGeometryBatch batches[2] = {
        tile_batch(smoke->tiles[0], params->ground), tile_batch(smoke->tiles[1], params->ground),
    };
    const BTBHGPUSceneLighting lighting = lighting_plain();
    const BTBHGPUScenePost post = post_plain(params->upscale_mode, params->flag);
    const SmokeCamera camera = camera_at(params->eye_x, params->base, params->yaw, WIDTH, HEIGHT);
    const ShaderSet *set = params->shaders;
    if (!params->split) {
        return btbh_gpu_window_scene_present_instances(smoke->window, set->paths[0], set->paths[1], set->paths[2],
            set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
            set->paths[10], SMOKE_SHADER_FORMAT, params->render_width, params->render_height, camera.view_projection,
            camera.right, camera.up, camera.position, &lighting, &post, instances, 1u, 1u, batches, 2u, 23u, 41u, 67u,
            255u, report);
    }
    BTBHGPUSceneView views[2];
    memset(views, 0, sizeof(views));
    for (uint32_t index = 0u; index < 2u; ++index) {
        memcpy(views[index].view_projection, camera.view_projection, sizeof(views[index].view_projection));
        memcpy(views[index].right, camera.right, sizeof(views[index].right));
        memcpy(views[index].up, camera.up, sizeof(views[index].up));
        memcpy(views[index].position, camera.position, sizeof(views[index].position));
        const float sign = index == 0u ? -1.0f : 1.0f;
        views[index].clip[0] = sign;
        views[index].clip[1] = 0.0f;
        views[index].clip[2] = -sign * 0.5f * (float)WIDTH;
    }
    BTBHGPUSceneViewReport view_reports[2];
    return btbh_gpu_window_scene_present_views(smoke->window, set->paths[0], set->paths[1], set->paths[2],
        set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
        set->paths[10], SMOKE_SHADER_FORMAT, params->render_width, params->render_height, views, 2u, &lighting, &post,
        instances, 1u, 1u, batches, NULL, NULL, 2u, 23u, 41u, 67u, 255u, view_reports, report);
}

/* ---- Read-backs ---- */

static uint8_t *read_gpu_texture(BTBHGPUWindow *window, SDL_GPUTexture *texture, uint32_t width, uint32_t height,
    uint32_t texel) {
    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t size = width * height * texel;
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
    uint8_t *bytes = malloc(size);
    assert(bytes != NULL);
    const void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(mapped != NULL);
    memcpy(bytes, mapped, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    return bytes;
}

static uint8_t *read_frame(SmokeWindow *smoke) {
    BTBHGPUTexture *texture = smoke->frame;
    assert(SDL_GPUTextureFormatTexelBlockSize(texture->format) == 4u);
    uint8_t *pixels = read_gpu_texture(smoke->window, texture->texture, texture->width, texture->height, 4u);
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

/* The field read back, as floats (four a texel). */
static float *read_field(SmokeWindow *smoke, uint32_t *width, uint32_t *height) {
    SDL_GPUTexture *field = NULL;
    SDL_GPUTexture *reactive = NULL;
    btbh_gpu_window_scene_distortion_textures(smoke->window, &field, width, height, &reactive);
    assert(field != NULL && *width > 0u && *height > 0u);
    uint8_t *bytes = read_gpu_texture(smoke->window, field, *width, *height, 8u);
    const size_t count = (size_t)*width * *height * 4u;
    float *values = malloc(count * sizeof(float));
    assert(values != NULL);
    for (size_t index = 0u; index < count; ++index) {
        uint16_t half = 0u;
        memcpy(&half, bytes + index * 2u, 2u);
        values[index] = btbh_hdr_half_to_float(half);
    }
    free(bytes);
    return values;
}

static void dump(const char *name, const uint8_t *pixels, uint32_t width, uint32_t height) {
    const char *directory = SDL_getenv("BTBH_DISTORTION_LIFT_DUMP");
    if (directory == NULL) {
        return;
    }
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s.png", directory, name);
    (void)btbh_gpu_write_png_rgba8(path, width, height, pixels);
}

/* Presents (which must succeed), copies the frame out and reads it back. */
static uint8_t *frame_pixels(SmokeWindow *smoke, const Params *params, BTBHGPUSceneReport *out_report) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = present(smoke, params, &report);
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
    if (out_report != NULL) {
        *out_report = report;
    }
    return read_frame(smoke);
}

static void set_sources(SmokeWindow *smoke, const BTBHGPUSceneDistortionSource *sources, uint32_t count, float time) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_distortion(smoke->window, sources, count, time, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "set_distortion: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK && report.result == BTBH_GPU_OK);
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

static int level_difference(const uint8_t *a, const uint8_t *b) {
    int largest = 0;
    for (int channel = 0; channel < 3; ++channel) {
        const int difference = abs((int)a[channel] - (int)b[channel]);
        largest = difference > largest ? difference : largest;
    }
    return largest;
}

/* ---- Sources ---- */

/* A flat ring at (x, height, z) of radius 2.2 and width 1.4 (extent 2.9), pushed by 40 px at 1080 lines (several
   pixels in this small frame), lifted when `lifted`. */
static BTBHGPUSceneDistortionSource ring_at(float x, float height, float z, bool lifted) {
    BTBHGPUSceneDistortionSource source;
    memset(&source, 0, sizeof(source));
    source.shape = BTBH_GPU_SCENE_DISTORTION_RING;
    source.mode = BTBH_GPU_SCENE_DISTORTION_PUSH;
    source.flags = BTBH_GPU_SCENE_DISTORTION_FLAT | (lifted ? BTBH_GPU_SCENE_DISTORTION_LIFT : 0u);
    source.position[0] = x;
    source.position[1] = height;
    source.position[2] = z;
    source.radius = 2.2f;
    source.width = 1.4f;
    source.strength = 40.0f;
    return source;
}

/* The CPU's field of `sources` for `camera` at the window's render size (four floats a texel), each source surveyed on
   `lift` (NULL: none) as the renderer surveys it: on level ground packed as without the flag, raised; on uneven ground
   met on the lifted surface (btbh_distortion_lift_field_at). */
static float *reference_field(const BTBHGPUSceneDistortionSource *sources, uint32_t count,
    const BTBHDistortionLift *lift, const SmokeCamera *camera, float time, uint32_t field_width,
    uint32_t field_height) {
    float *field = calloc((size_t)field_width * field_height * 4u, sizeof(float));
    assert(field != NULL);
    for (uint32_t index = 0u; index < count; ++index) {
        BTBHDistortionSurvey survey;
        btbh_distortion_lift_survey(&sources[index], lift, &survey);
        BTBHGPUSceneDistortionSource placed = sources[index];
        btbh_distortion_lift_place(&placed, &survey);
        BTBHDistortionRecord record;
        const bool uneven = survey.form == BTBH_DISTORTION_LIFT_UNEVEN;
        const bool drawn = uneven
            ? btbh_distortion_pack_lifted(&placed, lift, &survey, camera->view_projection, NULL, camera->right,
                camera->up, WIDTH, HEIGHT, (double)time, &record)
            : btbh_distortion_pack(&placed, camera->view_projection, NULL, camera->right, camera->up, WIDTH, HEIGHT,
                (double)time, &record);
        if (!drawn) {
            continue;
        }
        for (uint32_t y = 0u; y < field_height; ++y) {
            for (uint32_t x = 0u; x < field_width; ++x) {
                float out[4];
                if (uneven) {
                    btbh_distortion_lift_field_at(&record, lift, &survey, camera->inverse, field_width, field_height,
                        (float)x + 0.5f, (float)y + 0.5f, out);
                } else {
                    btbh_distortion_field_at(&record, camera->inverse, field_width, field_height, (float)x + 0.5f,
                        (float)y + 0.5f, out);
                }
                float *texel = &field[((size_t)y * field_width + x) * 4u];
                for (int channel = 0; channel < 4; ++channel) {
                    texel[channel] += out[channel];
                }
            }
        }
    }
    return field;
}

/* A field read bilinearly at uv (clamped to its edge texels), as the composite's sampler reads it. */
static void field_sample(const float *field, uint32_t width, uint32_t height, float u, float v, float out[4]) {
    float fx = u * (float)width - 0.5f;
    float fy = v * (float)height - 0.5f;
    fx = fx < 0.0f ? 0.0f : (fx > (float)(width - 1u) ? (float)(width - 1u) : fx);
    fy = fy < 0.0f ? 0.0f : (fy > (float)(height - 1u) ? (float)(height - 1u) : fy);
    const uint32_t x0 = (uint32_t)fx;
    const uint32_t y0 = (uint32_t)fy;
    const uint32_t x1 = x0 + 1u < width ? x0 + 1u : x0;
    const uint32_t y1 = y0 + 1u < height ? y0 + 1u : y0;
    const float tx = fx - (float)x0;
    const float ty = fy - (float)y0;
    for (int channel = 0; channel < 4; ++channel) {
        const float a = field[((size_t)y0 * width + x0) * 4u + (size_t)channel];
        const float b = field[((size_t)y0 * width + x1) * 4u + (size_t)channel];
        const float c = field[((size_t)y1 * width + x0) * 4u + (size_t)channel];
        const float d = field[((size_t)y1 * width + x1) * 4u + (size_t)channel];
        out[channel] = (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
    }
}

/* One channel of an 8-bit frame read bilinearly at pixel coordinates (x, y: a pixel's centre at +0.5), clamped. */
static float frame_sample(const uint8_t *frame, float x, float y, int channel) {
    float fx = x - 0.5f;
    float fy = y - 0.5f;
    fx = fx < 0.0f ? 0.0f : (fx > (float)(WIDTH - 1u) ? (float)(WIDTH - 1u) : fx);
    fy = fy < 0.0f ? 0.0f : (fy > (float)(HEIGHT - 1u) ? (float)(HEIGHT - 1u) : fy);
    const uint32_t x0 = (uint32_t)fx;
    const uint32_t y0 = (uint32_t)fy;
    const uint32_t x1 = x0 + 1u < WIDTH ? x0 + 1u : x0;
    const uint32_t y1 = y0 + 1u < HEIGHT ? y0 + 1u : y0;
    const float tx = fx - (float)x0;
    const float ty = fy - (float)y0;
    const float a = frame[(y0 * WIDTH + x0) * 4u + (uint32_t)channel];
    const float b = frame[(y0 * WIDTH + x1) * 4u + (uint32_t)channel];
    const float c = frame[(y1 * WIDTH + x0) * 4u + (uint32_t)channel];
    const float d = frame[(y1 * WIDTH + x1) * 4u + (uint32_t)channel];
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
}

typedef struct FieldResult {
    uint32_t covered;
    uint32_t outliers;
    float peak;
    float largest_error;
} FieldResult;

/* `gpu` against `reference`: the texels either covers, those past the tolerance (LIFT_FIELD_TOLERANCE of the peak,
   `peak` or, when that is 0, the reference's strongest displacement, plus LIFT_FIELD_FLOOR). */
static FieldResult compare_fields(const float *gpu, const float *reference, uint32_t width, uint32_t height,
    float peak) {
    FieldResult result;
    memset(&result, 0, sizeof(result));
    for (uint32_t index = 0u; index < width * height; ++index) {
        const float length = sqrtf(reference[index * 4u] * reference[index * 4u] +
            reference[index * 4u + 1u] * reference[index * 4u + 1u]);
        result.peak = length > result.peak ? length : result.peak;
    }
    result.peak = peak > 0.0f ? peak : result.peak;
    const float tolerance = LIFT_FIELD_TOLERANCE * result.peak + LIFT_FIELD_FLOOR;
    for (uint32_t index = 0u; index < width * height; ++index) {
        const float *g = &gpu[index * 4u];
        const float *r = &reference[index * 4u];
        if (r[3] > 0.0f || g[3] > 0.0f) {
            result.covered += 1u;
        }
        const float dx = g[0] - r[0];
        const float dy = g[1] - r[1];
        const float error = fmaxf(sqrtf(dx * dx + dy * dy), fmaxf(fabsf(g[2] - r[2]), fabsf(g[3] - r[3])));
        result.largest_error = error > result.largest_error ? error : result.largest_error;
        if (error > tolerance) {
            result.outliers += 1u;
        }
    }
    return result;
}

typedef struct ImageResult {
    uint32_t outliers;
    int largest;
} ImageResult;

/* The undisplaced frame resampled at p - d (the field's d read at p, clamped as the composite clamps it), red and blue
   at their own offsets, against the displaced frame. */
static ImageResult compare_images(const uint8_t *displaced, const uint8_t *plain, const float *field,
    uint32_t field_width, uint32_t field_height) {
    ImageResult result;
    memset(&result, 0, sizeof(result));
    const float limit = BTBH_DISTORTION_SUM_LIMIT * (float)HEIGHT / BTBH_DISTORTION_REFERENCE_LINES;
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            float f[4];
            field_sample(field, field_width, field_height, ((float)x + 0.5f) / (float)WIDTH,
                ((float)y + 0.5f) / (float)HEIGHT, f);
            float dx = f[0];
            float dy = f[1];
            const float length = sqrtf(dx * dx + dy * dy);
            if (length > limit) {
                dx *= limit / length;
                dy *= limit / length;
            }
            const float chroma = f[3] > 1.0e-4f ? fminf(fmaxf(f[2] / f[3], 0.0f), 1.0f) : 0.0f;
            const float scales[3] = {1.0f + BTBH_DISTORTION_CHROMA_SPLIT * chroma, 1.0f,
                1.0f - BTBH_DISTORTION_CHROMA_SPLIT * chroma};
            const uint8_t *got = &displaced[(y * WIDTH + x) * 4u];
            int largest = 0;
            for (int channel = 0; channel < 3; ++channel) {
                const float expected = frame_sample(plain, (float)x + 0.5f - dx * scales[channel],
                    (float)y + 0.5f - dy * scales[channel], channel);
                const int difference = (int)fabsf((float)got[channel] - expected);
                largest = difference > largest ? difference : largest;
            }
            result.largest = largest > result.largest ? largest : result.largest;
            if (largest > IMAGE_TOLERANCE) {
                result.outliers += 1u;
            }
        }
    }
    return result;
}

/* ---- Checks ---- */

/* Without a lift, to the byte: LIFT and no lift, a lift without a heightfield, a cleared lift, a destroyed heightfield;
   LIFT without the post flag. The ground lies on `slope` throughout. */
static void check_without_lift(SmokeWindow *smoke) {
    const BTBHGPUSceneHeightLift ground = lift_of(smoke->fields[FIELD_SLOPE], 0.0f);
    Params params = params_default(&ground);
    BTBHGPUSceneReport report;
    BTBHGPUSceneDistortionSource plain_sources[2] = {
        ring_at(0.0f, 0.15f, 0.0f, false), ring_at(-3.5f, 0.6f, -4.0f, false),
    };
    plain_sources[1].shape = BTBH_GPU_SCENE_DISTORTION_STRIP;
    plain_sources[1].width = 0.0f;
    plain_sources[1].radius = 0.8f;
    plain_sources[1].end[0] = -1.0f;
    plain_sources[1].end[1] = 0.6f;
    plain_sources[1].end[2] = -5.5f;
    BTBHGPUSceneDistortionSource lifted_sources[2] = {plain_sources[0], plain_sources[1]};
    lifted_sources[0].flags |= BTBH_GPU_SCENE_DISTORTION_LIFT;
    lifted_sources[1].flags |= BTBH_GPU_SCENE_DISTORTION_LIFT;
    set_sources(smoke, plain_sources, 2u, 0.0f);
    uint8_t *expected = frame_pixels(smoke, &params, &report);
    assert(report.distortion_sources_drawn == 2u);
    dump("no-lift-unflagged", expected, WIDTH, HEIGHT);
    uint32_t differ[5];
    /* No lift set. */
    set_lift(smoke, NULL);
    set_sources(smoke, lifted_sources, 2u, 0.0f);
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    differ[0] = differing_pixels(expected, frame);
    assert(report.distortion_sources_drawn == 2u);
    free(frame);
    /* A lift without a heightfield. */
    BTBHGPUSceneHeightLift empty = lift_of(NULL, 0.0f);
    set_lift(smoke, &empty);
    assert(smoke->window->distortion_lift.heightfield == NULL);
    set_sources(smoke, lifted_sources, 2u, 0.0f);
    frame = frame_pixels(smoke, &params, &report);
    differ[1] = differing_pixels(expected, frame);
    free(frame);
    /* A lift set, then cleared. */
    const BTBHGPUSceneHeightLift slope = lift_of(smoke->fields[FIELD_SLOPE], 0.0f);
    set_lift(smoke, &slope);
    set_lift(smoke, NULL);
    set_sources(smoke, lifted_sources, 2u, 0.0f);
    frame = frame_pixels(smoke, &params, &report);
    differ[2] = differing_pixels(expected, frame);
    free(frame);
    /* A destroyed heightfield clears the lift. */
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    BTBHGPUTexture *doomed = btbh_gpu_window_heightfield_create(smoke->window, field_heights[FIELD_SLOPE], COLUMNS,
        ROWS, &texture_report);
    assert(doomed != NULL);
    const BTBHGPUSceneHeightLift doomed_lift = lift_of(doomed, 0.0f);
    set_lift(smoke, &doomed_lift);
    btbh_gpu_texture_destroy(doomed);
    assert(smoke->window->distortion_lift.heightfield == NULL);
    set_sources(smoke, lifted_sources, 2u, 0.0f);
    frame = frame_pixels(smoke, &params, &report);
    differ[3] = differing_pixels(expected, frame);
    free(frame);
    /* LIFT with a lift set on a frame without the post flag: dropped, the frame without sources. */
    params.flag = false;
    uint8_t *bare = frame_pixels(smoke, &params, &report);
    set_lift(smoke, &slope);
    set_sources(smoke, lifted_sources, 2u, 0.0f);
    frame = frame_pixels(smoke, &params, &report);
    differ[4] = differing_pixels(bare, frame);
    assert(report.distortion_sources_drawn == 0u);
    free(frame);
    free(bare);
    set_lift(smoke, NULL);
    printf("without a lift: against the unflagged sources' frame, LIFT with no lift %u px, a lift without a "
           "heightfield %u, a cleared lift %u, a destroyed heightfield %u; LIFT without the post flag against the "
           "frame without sources %u\n", differ[0], differ[1], differ[2], differ[3], differ[4]);
    for (int index = 0; index < 5; ++index) {
        assert(differ[index] == 0u);
    }
    free(expected);
}

/* Level ground: on `zero` (and `zero` raised by 0.5) to the byte; on `bump`, drawn on the grid, the plane's field
   within GRID_LEVEL_TOLERANCE. */
static void check_level(SmokeWindow *smoke) {
    const float offsets[2] = {0.0f, 0.5f};
    for (int which = 0; which < 2; ++which) {
        const BTBHGPUSceneHeightLift zero = lift_of(smoke->fields[FIELD_ZERO], offsets[which]);
        Params params = params_default(&zero);
        BTBHGPUSceneReport report;
        set_lift(smoke, NULL);
        const BTBHGPUSceneDistortionSource unflagged = ring_at(0.0f, 0.15f + offsets[which], 0.0f, false);
        set_sources(smoke, &unflagged, 1u, 0.0f);
        uint8_t *expected = frame_pixels(smoke, &params, &report);
        assert(report.distortion_sources_drawn == 1u);
        uint32_t field_width = 0u;
        uint32_t field_height = 0u;
        float *expected_field = read_field(smoke, &field_width, &field_height);
        set_lift(smoke, &zero);
        const BTBHGPUSceneDistortionSource lifted = ring_at(0.0f, 0.15f, 0.0f, true);
        BTBHDistortionSurvey survey;
        const BTBHDistortionLift cpu = cpu_lift(smoke, FIELD_ZERO, offsets[which]);
        btbh_distortion_lift_survey(&lifted, &cpu, &survey);
        assert(survey.form == BTBH_DISTORTION_LIFT_LEVEL && survey.level == offsets[which]);
        set_sources(smoke, &lifted, 1u, 0.0f);
        uint8_t *frame = frame_pixels(smoke, &params, &report);
        assert(report.distortion_sources_drawn == 1u);
        float *field = read_field(smoke, &field_width, &field_height);
        const uint32_t pixels = differing_pixels(expected, frame);
        const int field_bytes = memcmp(expected_field, field, (size_t)field_width * field_height * 4u * sizeof(float));
        printf("level ground (a flat lift at 0, height_offset %.1f): the lifted ring against the unflagged one %.2f "
               "higher: %u pixels and %s field texels differ\n", (double)offsets[which], (double)offsets[which],
            pixels, field_bytes == 0 ? "no" : "some");
        assert(pixels == 0u && field_bytes == 0);
        free(field);
        free(frame);
        free(expected_field);
        free(expected);
    }
    /* On `bump`: uneven within its bounds, so drawn on the grid, but level (0) under its band: past the clamp, the
       grid's clamp is the plane's to the bit (the lifted clamp takes the plane's points, and its other places only
       where the slope makes them thinner). */
    const BTBHGPUSceneHeightLift bump = lift_of(smoke->fields[FIELD_BUMP], 0.0f);
    Params params = params_default(&bump);
    BTBHGPUSceneReport report;
    set_lift(smoke, NULL);
    BTBHGPUSceneDistortionSource unflagged = ring_at(0.0f, 0.15f, 0.0f, false);
    set_sources(smoke, &unflagged, 1u, 0.0f);
    uint8_t *expected = frame_pixels(smoke, &params, &report);
    uint32_t field_width = 0u;
    uint32_t field_height = 0u;
    float *expected_field = read_field(smoke, &field_width, &field_height);
    set_lift(smoke, &bump);
    BTBHGPUSceneDistortionSource lifted = ring_at(0.0f, 0.15f, 0.0f, true);
    BTBHDistortionSurvey survey;
    const BTBHDistortionLift cpu = cpu_lift(smoke, FIELD_BUMP, 0.0f);
    btbh_distortion_lift_survey(&lifted, &cpu, &survey);
    assert(survey.form == BTBH_DISTORTION_LIFT_UNEVEN);
    {
        const SmokeCamera camera = camera_at(0.0f, 0.0f, 0.0f, WIDTH, HEIGHT);
        BTBHDistortionRecord grid_record;
        BTBHDistortionRecord plane_record;
        assert(btbh_distortion_pack_lifted(&lifted, &cpu, &survey, camera.view_projection, NULL, camera.right,
            camera.up, WIDTH, HEIGHT, 0.0, &grid_record));
        assert(btbh_distortion_pack(&unflagged, camera.view_projection, NULL, camera.right, camera.up, WIDTH, HEIGHT,
            0.0, &plane_record));
        printf("level ground on the grid (bump): the clamp %.4f px on the grid's path, %.4f on the plane's (asked "
               "for %.4f)\n", (double)grid_record.strength, (double)plane_record.strength,
            (double)(40.0f * (float)HEIGHT / 1080.0f));
        assert(grid_record.strength == plane_record.strength &&
            grid_record.strength < 40.0f * (float)HEIGHT / 1080.0f);
    }
    set_sources(smoke, &lifted, 1u, 0.0f);
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    assert(report.distortion_sources_drawn == 1u);
    float *field = read_field(smoke, &field_width, &field_height);
    float largest = 0.0f;
    uint32_t covered = 0u;
    uint32_t texels_differ = 0u;
    for (uint32_t texel = 0u; texel < field_width * field_height; ++texel) {
        float texel_largest = 0.0f;
        for (uint32_t channel = 0u; channel < 4u; ++channel) {
            const float difference = fabsf(field[texel * 4u + channel] - expected_field[texel * 4u + channel]);
            texel_largest = difference > texel_largest ? difference : texel_largest;
        }
        largest = texel_largest > largest ? texel_largest : largest;
        texels_differ += texel_largest > 0.0f ? 1u : 0u;
        covered += expected_field[texel * 4u + 3u] > 0.0f || field[texel * 4u + 3u] > 0.0f ? 1u : 0u;
    }
    int largest_level = 0;
    for (uint32_t index = 0u; index < WIDTH * HEIGHT; ++index) {
        const int difference = level_difference(&expected[index * 4u], &frame[index * 4u]);
        largest_level = difference > largest_level ? difference : largest_level;
    }
    const uint32_t pixels = differing_pixels(expected, frame);
    printf("level ground on the grid (bump): the field against the plane's, %u of %u covered texels differ, largest "
           "%.5f px; the frame: %u pixels differ, largest %d levels\n", texels_differ, covered,
        (double)largest, pixels, largest_level);
    dump("level-grid", frame, WIDTH, HEIGHT);
    assert(covered > 100u);
    assert(largest <= GRID_LEVEL_TOLERANCE);
    assert(largest_level <= 1);
    set_lift(smoke, NULL);
    free(field);
    free(frame);
    free(expected_field);
    free(expected);
}

typedef struct Case {
    const char *name;
    BTBHGPUSceneDistortionSource sources[2];
    uint32_t count;
    /* The negative controls apply (one lifted source of the case's first). */
    bool controls;
} Case;

/* One case on a ground under a camera turned `yaw`, against the CPU's surface, and its negative controls: the GPU's
   field against the CPU's with the first source level at its middle's ground plus its height, and level at its own
   height. Returns the GPU's field. */
static float *check_case(SmokeWindow *smoke, const Case *test, const Ground *ground, float yaw) {
    const float time = 12.75f;
    const BTBHDistortionLift cpu = ground->cpu;
    set_lift(smoke, &ground->lift);
    Params params = params_default(&ground->lift);
    params.yaw = yaw;
    uint8_t *plain = frame_pixels(smoke, &params, NULL);
    set_sources(smoke, test->sources, test->count, time);
    BTBHGPUSceneReport report;
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    assert(report.distortion_sources_drawn == test->count);
    uint32_t field_width = 0u;
    uint32_t field_height = 0u;
    float *gpu = read_field(smoke, &field_width, &field_height);
    assert(field_width == (WIDTH + 1u) / 2u && field_height == (HEIGHT + 1u) / 2u);
    const SmokeCamera camera = camera_at(0.0f, 0.0f, yaw, WIDTH, HEIGHT);
    for (uint32_t index = 0u; index < test->count; ++index) {
        BTBHDistortionSurvey survey;
        btbh_distortion_lift_survey(&test->sources[index], &cpu, &survey);
        const bool lifted = (test->sources[index].flags & BTBH_GPU_SCENE_DISTORTION_LIFT) != 0u;
        assert(survey.form == (lifted ? (uint32_t)BTBH_DISTORTION_LIFT_UNEVEN : (uint32_t)BTBH_DISTORTION_LIFT_NONE));
    }
    float *reference = reference_field(test->sources, test->count, &cpu, &camera, time, field_width, field_height);
    const FieldResult field = compare_fields(gpu, reference, field_width, field_height, 0.0f);
    const ImageResult image = compare_images(frame, plain, reference, field_width, field_height);
    char name[96];
    (void)snprintf(name, sizeof(name), "case-%s", test->name);
    dump(name, frame, WIDTH, HEIGHT);
    printf("%-22s field: peak %.2f px, largest error %.3f, %u of %u covered texels past %.3f px; frame: %u pixels past "
           "%d levels (largest %d)\n", test->name, (double)field.peak, (double)field.largest_error, field.outliers,
        field.covered, (double)(LIFT_FIELD_TOLERANCE * field.peak + LIFT_FIELD_FLOOR), image.outliers, IMAGE_TOLERANCE,
        image.largest);
    assert(field.covered > 50u);
    assert(field.peak > 0.5f);
    assert((float)field.outliers <= LIFT_FIELD_RIM_LIMIT * (float)field.covered + 1.0f);
    assert((float)image.outliers <= IMAGE_OUTLIERS * (float)(WIDTH * HEIGHT));
    if (test->controls) {
        /* v2's way before this: level at its middle's ground plus its height. */
        BTBHGPUSceneDistortionSource level = test->sources[0];
        level.flags &= ~(uint32_t)BTBH_GPU_SCENE_DISTORTION_LIFT;
        const float under = btbh_distortion_lift_at(&cpu, level.position[0], level.position[2], true);
        level.position[1] += under;
        level.end[1] += level.shape == BTBH_GPU_SCENE_DISTORTION_STRIP ? under : 0.0f;
        float *middle = reference_field(&level, 1u, NULL, &camera, time, field_width, field_height);
        /* And level at its own height (the plane, as without the flag). */
        level = test->sources[0];
        level.flags &= ~(uint32_t)BTBH_GPU_SCENE_DISTORTION_LIFT;
        float *own = reference_field(&level, 1u, NULL, &camera, time, field_width, field_height);
        const FieldResult at_middle = compare_fields(gpu, middle, field_width, field_height, field.peak);
        const FieldResult at_own = compare_fields(gpu, own, field_width, field_height, field.peak);
        printf("%-22s negative controls: level at the middle's ground %u of %u covered texels past the tolerance, "
               "level at its own height %u of %u\n", "", at_middle.outliers, at_middle.covered, at_own.outliers,
            at_own.covered);
        assert((float)at_middle.outliers > NEGATIVE_SHARE * (float)at_middle.covered);
        assert((float)at_own.outliers > NEGATIVE_SHARE * (float)at_own.covered);
        free(own);
        free(middle);
    }
    free(reference);
    free(frame);
    free(plain);
    return gpu;
}

/* The largest difference of two fields' values, and the texels that differ at all. */
static float field_difference(const float *a, const float *b, uint32_t *texels) {
    const uint32_t count = ((WIDTH + 1u) / 2u) * ((HEIGHT + 1u) / 2u);
    float largest = 0.0f;
    *texels = 0u;
    for (uint32_t texel = 0u; texel < count; ++texel) {
        float texel_largest = 0.0f;
        for (uint32_t channel = 0u; channel < 4u; ++channel) {
            texel_largest = fmaxf(texel_largest, fabsf(a[texel * 4u + channel] - b[texel * 4u + channel]));
        }
        largest = fmaxf(largest, texel_largest);
        *texels += texel_largest > 0.0f ? 1u : 0u;
    }
    return largest;
}

static void check_surface(SmokeWindow *smoke) {
    const Ground slope = ground_of(smoke, GROUND_SLOPE);
    Params params = params_default(&slope.lift);
    set_lift(smoke, &slope.lift);
    uint8_t *plain = frame_pixels(smoke, &params, NULL);
    dump("surface-plain", plain, WIDTH, HEIGHT);
    free(plain);
    Case cases[9];
    memset(cases, 0, sizeof(cases));
    uint32_t count = 0u;
    cases[count].name = "ring-on-the-rise";
    cases[count].sources[0] = ring_at(2.0f, 0.15f, 0.0f, true);
    cases[count].count = 1u;
    cases[count].controls = true;
    count += 1u;
    cases[count].name = "ring-over-the-ridge";
    cases[count].sources[0] = ring_at(-4.0f, 0.15f, -1.0f, true);
    cases[count].count = 1u;
    cases[count].controls = true;
    count += 1u;
    cases[count].name = "ring-with-chroma";
    cases[count].sources[0] = ring_at(-1.0f, 0.15f, -1.0f, true);
    cases[count].sources[0].chroma = 0.6f;
    cases[count].count = 1u;
    count += 1u;
    cases[count].name = "ring-past-the-clamp";
    cases[count].sources[0] = ring_at(0.0f, 0.15f, -2.0f, true);
    cases[count].sources[0].strength = 500.0f;
    cases[count].count = 1u;
    count += 1u;
    cases[count].name = "disc-haze";
    cases[count].sources[0] = ring_at(0.5f, 0.15f, -3.0f, true);
    cases[count].sources[0].shape = BTBH_GPU_SCENE_DISTORTION_DISC;
    cases[count].sources[0].mode = BTBH_GPU_SCENE_DISTORTION_HAZE;
    cases[count].sources[0].width = 0.0f;
    cases[count].sources[0].radius = 2.4f;
    cases[count].sources[0].strength = 20.0f;
    cases[count].sources[0].haze_scale = 1.3f;
    cases[count].sources[0].haze_speed = 0.7f;
    cases[count].count = 1u;
    count += 1u;
    cases[count].name = "strip-level";
    cases[count].sources[0] = ring_at(-2.5f, 0.15f, 0.5f, true);
    cases[count].sources[0].shape = BTBH_GPU_SCENE_DISTORTION_STRIP;
    cases[count].sources[0].width = 0.0f;
    cases[count].sources[0].radius = 0.9f;
    cases[count].sources[0].end[0] = 2.5f;
    cases[count].sources[0].end[1] = 0.15f;
    cases[count].sources[0].end[2] = -1.0f;
    cases[count].count = 1u;
    cases[count].controls = true;
    count += 1u;
    cases[count].name = "strip-rising";
    cases[count].sources[0] = cases[count - 1u].sources[0];
    cases[count].sources[0].end[1] = 0.6f;
    cases[count].sources[0].position[2] = -4.0f;
    cases[count].sources[0].end[2] = -6.5f;
    cases[count].sources[0].radius = 1.3f;
    cases[count].count = 1u;
    count += 1u;
    cases[count].name = "ring-and-facing-disc";
    cases[count].sources[0] = ring_at(-1.5f, 0.15f, -1.0f, true);
    cases[count].sources[1] = ring_at(1.8f, 1.2f, 0.4f, false);
    cases[count].sources[1].shape = BTBH_GPU_SCENE_DISTORTION_DISC;
    cases[count].sources[1].flags = 0u;
    cases[count].sources[1].width = 0.0f;
    cases[count].sources[1].radius = 1.4f;
    cases[count].sources[1].chroma = 0.5f;
    cases[count].count = 2u;
    count += 1u;
    float *rise = NULL;
    for (uint32_t index = 0u; index < count; ++index) {
        float *field = check_case(smoke, &cases[index], &slope, 0.0f);
        if (index == 0u) {
            rise = field;
        } else {
            free(field);
        }
    }
    /* The rise's ring on the same surface given another way: heights negated under height_scale -1 (the field to the
       bit), and mirrored along x under a negative world_to_uv scale (the filter's coordinates mirrored). */
    const Ground negated = ground_of(smoke, GROUND_NEGATED);
    const Ground mirrored = ground_of(smoke, GROUND_MIRRORED);
    Case variant = cases[0];
    variant.controls = false;
    variant.name = "ring-negated-scale";
    float *negated_field = check_case(smoke, &variant, &negated, 0.0f);
    variant.name = "ring-mirrored-uv";
    float *mirrored_field = check_case(smoke, &variant, &mirrored, 0.0f);
    uint32_t negated_texels = 0u;
    uint32_t mirrored_texels = 0u;
    const float negated_largest = field_difference(rise, negated_field, &negated_texels);
    const float mirrored_largest = field_difference(rise, mirrored_field, &mirrored_texels);
    printf("%-22s against the rise's field: negated %u texels differ (largest %.5f), mirrored %u (largest %.5f px)\n",
        "", negated_texels, (double)negated_largest, mirrored_texels, (double)mirrored_largest);
    assert(negated_texels == 0u);
    assert(mirrored_largest <= GRID_LEVEL_TOLERANCE);
    free(mirrored_field);
    free(negated_field);
    free(rise);
    /* Partly off the heightfield: a ring across its edge (x -1, the lowest column carried on flat past it). */
    const Ground shifted = ground_of(smoke, GROUND_SHIFTED);
    variant = cases[0];
    variant.name = "ring-off-the-edge";
    variant.controls = false;
    variant.sources[0].position[0] = -1.0f;
    BTBHDistortionSurvey edge_survey;
    btbh_distortion_lift_survey(&variant.sources[0], &shifted.cpu, &edge_survey);
    /* (Its lowest is the edge column's, -0.1 z within the footprint's z: not the rise carried on past the edge.) */
    printf("%-22s the survey past the edge: %.3f..%.3f\n", "", (double)edge_survey.low, (double)edge_survey.high);
    assert(edge_survey.form == BTBH_DISTORTION_LIFT_UNEVEN && edge_survey.low >= -0.35f && edge_survey.high > 0.9f);
    free(check_case(smoke, &variant, &shifted, 0.0f));
    /* A camera turned 35 degrees: the shape's quad (and its grid) turned against the heightfield's lattice. */
    variant = cases[0];
    variant.name = "ring-yawed-camera";
    variant.sources[0].position[0] = 1.0f;
    variant.sources[0].position[2] = -1.0f;
    free(check_case(smoke, &variant, &slope, 35.0f * 3.14159265f / 180.0f));
    set_lift(smoke, NULL);
}

/* The lifted bounds: on `plateau` under a camera over it the lifted ring is drawn (unlifted, culled); with the camera
   at the street (the ground flat) a HAZE ring lifted 30 units up is culled, the frame the frame without it, where the
   same ring unflagged is drawn. */
static void check_bounds(SmokeWindow *smoke) {
    const BTBHGPUSceneHeightLift plateau = lift_of(smoke->fields[FIELD_PLATEAU], 0.0f);
    BTBHGPUSceneReport report;
    Params high = params_default(&plateau);
    high.base = 30.0f;
    set_lift(smoke, &plateau);
    const BTBHGPUSceneDistortionSource lifted = ring_at(0.0f, 0.15f, 0.0f, true);
    const BTBHGPUSceneDistortionSource unflagged = ring_at(0.0f, 0.15f, 0.0f, false);
    uint8_t *high_plain = frame_pixels(smoke, &high, &report);
    set_sources(smoke, &lifted, 1u, 0.0f);
    uint8_t *frame = frame_pixels(smoke, &high, &report);
    const uint32_t high_lifted_drawn = report.distortion_sources_drawn;
    const uint32_t high_changed = differing_pixels(high_plain, frame);
    dump("bounds-plateau", frame, WIDTH, HEIGHT);
    free(frame);
    set_sources(smoke, &unflagged, 1u, 0.0f);
    frame = frame_pixels(smoke, &high, &report);
    const uint32_t high_unflagged_drawn = report.distortion_sources_drawn;
    free(frame);
    /* (At the street, HAZE rings: they have no clamp, so no test of a centre behind the camera, and only the lifted
       bounds can cull the lifted one, 30 units up over the camera.) */
    BTBHGPUSceneDistortionSource lifted_haze = lifted;
    lifted_haze.mode = BTBH_GPU_SCENE_DISTORTION_HAZE;
    lifted_haze.strength = 20.0f;
    lifted_haze.haze_scale = 1.3f;
    BTBHGPUSceneDistortionSource unflagged_haze = lifted_haze;
    unflagged_haze.flags = BTBH_GPU_SCENE_DISTORTION_FLAT;
    Params street = params_default(NULL);
    uint8_t *street_plain = frame_pixels(smoke, &street, &report);
    set_sources(smoke, &lifted_haze, 1u, 0.0f);
    frame = frame_pixels(smoke, &street, &report);
    const uint32_t street_lifted_drawn = report.distortion_sources_drawn;
    const uint32_t street_changed = differing_pixels(street_plain, frame);
    free(frame);
    set_sources(smoke, &unflagged_haze, 1u, 0.0f);
    frame = frame_pixels(smoke, &street, &report);
    const uint32_t street_unflagged_drawn = report.distortion_sources_drawn;
    free(frame);
    printf("bounds: over the plateau (30 up) the lifted ring drawn %u (%u px changed), the unflagged one %u; at the "
           "street the lifted haze ring drawn %u (%u px changed), the unflagged one %u\n", high_lifted_drawn,
        high_changed,
        high_unflagged_drawn, street_lifted_drawn, street_changed, street_unflagged_drawn);
    assert(high_lifted_drawn == 1u && high_changed > 100u && high_unflagged_drawn == 0u);
    assert(street_lifted_drawn == 0u && street_changed == 0u && street_unflagged_drawn == 1u);
    set_lift(smoke, NULL);
    free(street_plain);
    free(high_plain);
}

/* A vertical split of one camera with a lifted ring on the rise across the line, against the one-view frame. */
static void check_views(SmokeWindow *smoke) {
    const BTBHGPUSceneHeightLift slope = lift_of(smoke->fields[FIELD_SLOPE], 0.0f);
    set_lift(smoke, &slope);
    BTBHGPUSceneDistortionSource ring = ring_at(0.0f, 0.15f, 0.0f, true);
    ring.chroma = 0.4f;
    Params one = params_default(&slope);
    set_sources(smoke, &ring, 1u, 0.0f);
    uint8_t *whole = frame_pixels(smoke, &one, NULL);
    Params split = one;
    split.split = true;
    set_sources(smoke, &ring, 1u, 0.0f);
    BTBHGPUSceneReport report;
    uint8_t *halves = frame_pixels(smoke, &split, &report);
    assert(report.distortion_sources_drawn == 1u);
    dump("views-whole", whole, WIDTH, HEIGHT);
    dump("views-split", halves, WIDTH, HEIGHT);
    int largest_beyond = 0;
    int largest_within = 0;
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            const float from_line = fabsf((float)x + 0.5f - 0.5f * (float)WIDTH);
            const int difference = level_difference(&whole[(y * WIDTH + x) * 4u], &halves[(y * WIDTH + x) * 4u]);
            if (from_line > VIEW_BAND) {
                largest_beyond = difference > largest_beyond ? difference : largest_beyond;
            } else {
                largest_within = difference > largest_within ? difference : largest_within;
            }
        }
    }
    printf("views: a split of one camera with a lifted ring across the line against the whole frame: largest %d levels "
           "beyond %.1f px of the line, %d within\n", largest_beyond, (double)VIEW_BAND, largest_within);
    assert(largest_beyond <= 2);
    assert(largest_within > 0);
    set_lift(smoke, NULL);
    free(whole);
    free(halves);
}

static void check_fsr3(SmokeWindow *smoke) {
    const BTBHGPUSceneHeightLift slope = lift_of(smoke->fields[FIELD_SLOPE], 0.0f);
    Params params = params_default(&slope);
    params.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR3;
    params.render_width = WIDTH / 2u;
    params.render_height = HEIGHT / 2u;
    BTBHGPUSceneReport report;
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    free(frame);
    if (report.upscale_mode != BTBH_GPU_SCENE_UPSCALE_FSR3) {
        printf("fsr3: unavailable on this device (FSR 1 ran): skipped\n");
        return;
    }
    set_lift(smoke, &slope);
    const BTBHGPUSceneDistortionSource ring = ring_at(0.0f, 0.15f, 0.0f, true);
    set_sources(smoke, &ring, 1u, 0.0f);
    frame = frame_pixels(smoke, &params, &report);
    assert(report.distortion_sources_drawn == 1u);
    free(frame);
    uint32_t field_width = 0u;
    uint32_t field_height = 0u;
    float *field = read_field(smoke, &field_width, &field_height);
    SDL_GPUTexture *field_texture = NULL;
    SDL_GPUTexture *reactive_texture = NULL;
    uint32_t w = 0u;
    uint32_t h = 0u;
    btbh_gpu_window_scene_distortion_textures(smoke->window, &field_texture, &w, &h, &reactive_texture);
    assert(reactive_texture != NULL);
    uint8_t *reactive = read_gpu_texture(smoke->window, reactive_texture, params.render_width, params.render_height,
        1u);
    int largest = 0;
    uint32_t marked = 0u;
    for (uint32_t y = 0u; y < params.render_height; ++y) {
        for (uint32_t x = 0u; x < params.render_width; ++x) {
            float f[4];
            field_sample(field, field_width, field_height, ((float)x + 0.5f) / (float)params.render_width,
                ((float)y + 0.5f) / (float)params.render_height, f);
            const float limit = BTBH_DISTORTION_SUM_LIMIT * (float)params.render_height /
                BTBH_DISTORTION_REFERENCE_LINES;
            const float length = fminf(sqrtf(f[0] * f[0] + f[1] * f[1]), limit);
            const float expected = fminf(length / BTBH_DISTORTION_REACTIVE_PIXELS, 1.0f) * 0.8f * 255.0f;
            const int difference = (int)fabsf((float)reactive[y * params.render_width + x] - expected);
            largest = difference > largest ? difference : largest;
            marked += reactive[y * params.render_width + x] > 0u ? 1u : 0u;
        }
    }
    printf("fsr3: the reactive mask under a lifted ring against min(1, |d| / 6) x 0.8: largest %d levels; %u pixels "
           "marked\n", largest, marked);
    assert(largest <= 2);
    assert(marked > 50u);
    set_lift(smoke, NULL);
    free(reactive);
    free(field);
}

static void refuse_lift(BTBHGPUWindow *window, const BTBHGPUSceneHeightLift *lift, const char *needle) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_distortion_lift(window, lift, &report);
    if (result != BTBH_GPU_INVALID_ARGUMENT || strstr(report.message, needle) == NULL ||
        strstr(report.message, "Distortion lift: ") == NULL) {
        fprintf(stderr, "expected a refusal naming \"%s\", got %d \"%s\"\n", needle, (int)result, report.message);
        assert(false);
    }
}

static void refuse_source(SmokeWindow *smoke, const BTBHGPUSceneDistortionSource *source, const char *needle) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_distortion(smoke->window, source, 1u, 0.0f, &report);
    if (result != BTBH_GPU_INVALID_ARGUMENT || strstr(report.message, needle) == NULL) {
        fprintf(stderr, "expected a refusal naming \"%s\", got %d \"%s\"\n", needle, (int)result, report.message);
        assert(false);
    }
}

static SmokeWindow open_window(BTBHGPUDevice *device, const char *title);
static void close_window(SmokeWindow *smoke);

static void check_refusals(SmokeWindow *smoke, BTBHGPUDevice *device) {
    const BTBHGPUSceneHeightLift slope = lift_of(smoke->fields[FIELD_SLOPE], 0.0f);
    set_lift(smoke, &slope);
    Params params = params_default(&slope);
    const BTBHGPUSceneDistortionSource ring = ring_at(0.0f, 0.15f, 0.0f, true);
    set_sources(smoke, &ring, 1u, 0.0f);
    uint8_t *reference = frame_pixels(smoke, &params, NULL);
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_distortion_lift(NULL, &slope, &report) == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(report.message, "the window is NULL") != NULL);
    BTBHGPUSceneHeightLift bad = slope;
    bad.heightfield = smoke->frame;
    refuse_lift(smoke->window, &bad, "heightfield isn't one");
    SmokeWindow other = open_window(device, "BTBH distortion lift smoke (another window)");
    bad = slope;
    bad.heightfield = other.fields[FIELD_SLOPE];
    refuse_lift(smoke->window, &bad, "another window");
    bad = slope;
    bad.world_to_uv[1] = 0.0f;
    refuse_lift(smoke->window, &bad, "world_to_uv's scales");
    bad = slope;
    bad.world_to_uv[2] = INFINITY;
    refuse_lift(smoke->window, &bad, "world_to_uv must be finite");
    bad = slope;
    bad.height_scale = INFINITY;
    refuse_lift(smoke->window, &bad, "height_scale must be finite");
    bad = slope;
    bad.height_offset = NAN;
    refuse_lift(smoke->window, &bad, "height_offset must be finite");
    bad = slope;
    bad.flags = 2u;
    refuse_lift(smoke->window, &bad, "flags has a bit");
    bad = slope;
    bad.reserved = 1u;
    refuse_lift(smoke->window, &bad, "reserved must be 0");
    close_window(&other);
    /* (The lift it had is kept: the same frame.) */
    set_sources(smoke, &ring, 1u, 0.0f);
    uint8_t *frame = frame_pixels(smoke, &params, NULL);
    const uint32_t kept = differing_pixels(reference, frame);
    free(frame);
    /* KEEP_NORMALS changes nothing here: taken, the same frame. */
    BTBHGPUSceneHeightLift keep = slope;
    keep.flags = BTBH_GPU_SCENE_HEIGHT_LIFT_KEEP_NORMALS;
    set_lift(smoke, &keep);
    set_sources(smoke, &ring, 1u, 0.0f);
    frame = frame_pixels(smoke, &params, NULL);
    const uint32_t keep_normals = differing_pixels(reference, frame);
    free(frame);
    /* A source's: LIFT without FLAT, an unknown flag. */
    BTBHGPUSceneDistortionSource facing = ring;
    facing.flags = BTBH_GPU_SCENE_DISTORTION_LIFT;
    refuse_source(smoke, &facing, "Distortion source 0: flags has LIFT without FLAT");
    facing.flags = BTBH_GPU_SCENE_DISTORTION_FLAT | 4u;
    refuse_source(smoke, &facing, "Distortion source 0: flags has an unknown bit");
    printf("refusals: a NULL window, a texture that isn't a heightfield, another window's, a scale of 0, world_to_uv, "
           "height_scale or height_offset not finite, an unknown flag, reserved; the lift kept (%u px); KEEP_NORMALS "
           "taken (%u px); a source's LIFT without FLAT and an unknown flag\n", kept, keep_normals);
    assert(kept == 0u && keep_normals == 0u);
    set_lift(smoke, NULL);
    free(reference);
}

/* The lazy creation log's entries that name the distortion; *lift those of the lifted pipeline's
   (production_distortion_lift); *covered those a prewarm makes. */
static uint32_t distortion_entries(BTBHGPUWindow *window, uint32_t *lift, uint32_t *covered, bool print) {
    BTBHGPULazyCreationEntry entries[64];
    uint32_t found = 0u;
    *lift = 0u;
    *covered = 0u;
    for (;;) {
        uint32_t count = 0u;
        assert(btbh_gpu_window_lazy_creation_report(window, entries, 64u, &count) == BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            if (strstr(entries[index].name, "distort") != NULL) {
                found += 1u;
                *lift += strstr(entries[index].name, "distortion_lift") != NULL ? 1u : 0u;
                *covered += entries[index].prewarm_covers != 0u ? 1u : 0u;
                if (print) {
                    printf("  made: %s%s\n", entries[index].name, entries[index].prewarm_covers != 0u ? "" :
                        " (no prewarm makes it)");
                }
            }
        }
        if (count < 64u) {
            break;
        }
    }
    return found;
}

static BTBHGPUResult prewarm(SmokeWindow *smoke, const ShaderSet *set, const BTBHGPUSceneHeightLift *ground,
    BTBHGPUSceneReport *report) {
    const BTBHGPUSceneLighting lighting = lighting_plain();
    const BTBHGPUScenePost post = post_plain(BTBH_GPU_SCENE_UPSCALE_LINEAR, true);
    const BTBHGPUSceneGeometryBatch batches[2] = {
        tile_batch(smoke->tiles[0], ground), tile_batch(smoke->tiles[1], ground),
    };
    return btbh_gpu_window_scene_prewarm(smoke->window, set->paths[0], set->paths[1], set->paths[2], set->paths[3],
        set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9], set->paths[10],
        SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, &lighting, &post, batches, 2u, report);
}

static void check_prewarm(SmokeWindow *with, SmokeWindow *without) {
    SmokeWindow *windows[2] = {with, without};
    for (uint32_t which = 0u; which < 2u; ++which) {
        SmokeWindow *smoke = windows[which];
        const BTBHGPUSceneHeightLift slope = lift_of(smoke->fields[FIELD_SLOPE], 0.0f);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke->window, 1u);
        if (which == 0u) {
            set_lift(smoke, &slope);
        }
        BTBHGPUSceneReport report;
        const BTBHGPUResult prewarmed = prewarm(smoke, &shaders, &slope, &report);
        if (prewarmed != BTBH_GPU_OK) {
            fprintf(stderr, "prewarm: %s\n", report.message);
        }
        assert(prewarmed == BTBH_GPU_OK);
        uint32_t lift = 0u;
        uint32_t covered = 0u;
        (void)distortion_entries(smoke->window, &lift, &covered, false);
        set_lift(smoke, &slope);
        Params params = params_default(&slope);
        uint32_t made = 0u;
        for (uint32_t frame_index = 0u; frame_index < 2u; ++frame_index) {
            const BTBHGPUSceneDistortionSource sources[2] = {
                ring_at(0.0f, 0.15f, 0.0f, true), ring_at(-2.0f, 0.15f, -6.0f, false),
            };
            set_sources(smoke, sources, 2u, 0.0f);
            uint8_t *frame = frame_pixels(smoke, &params, &report);
            assert(report.distortion_sources_drawn == 2u);
            free(frame);
            made += distortion_entries(smoke->window, &lift, &covered, which == 1u);
            if (which == 1u) {
                break;
            }
        }
        printf("prewarm %s a lift set: the first frames with a lifted source on uneven ground made %u things of the "
               "distortion's (%u of the lifted pipeline's, %u a prewarm makes)\n", which == 0u ? "with" : "without",
            made, lift, covered);
        if (which == 0u) {
            assert(made == 0u);
        } else {
            /* The lifted vertex shader and its pipeline. */
            assert(made >= 2u && lift >= 2u && covered == made);
        }
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke->window, 0u);
        set_lift(smoke, NULL);
    }
}

typedef struct ShaderCopy {
    char from[1100];
    char to[1100];
    uint32_t copied;
} ShaderCopy;

static SDL_EnumerationResult SDLCALL copy_shader_file(void *userdata, const char *dirname, const char *fname) {
    ShaderCopy *copy = (ShaderCopy *)userdata;
    (void)dirname;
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

static void check_missing_shader(BTBHGPUDevice *device) {
    ShaderCopy copy;
    memset(&copy, 0, sizeof(copy));
    (void)snprintf(copy.from, sizeof(copy.from), "%s", BTBH_GPU_SMOKE_SHADER_DIR);
    (void)snprintf(copy.to, sizeof(copy.to), "%s/../distortion_lift_missing", BTBH_GPU_SMOKE_SHADER_DIR);
    (void)SDL_CreateDirectory(copy.to);
    assert(SDL_EnumerateDirectory(copy.from, copy_shader_file, &copy));
    assert(copy.copied > 20u);
    char missing[1200];
    (void)snprintf(missing, sizeof(missing), "%s/production_distortion_lift.vert%s", copy.to, SMOKE_SHADER_EXTENSION);
    assert(SDL_RemovePath(missing));
    ShaderSet partial;
    shader_set_in(&partial, copy.to);
    SmokeWindow smoke = open_window(device, "BTBH distortion lift smoke (missing shader)");
    const BTBHGPUSceneHeightLift slope = lift_of(smoke.fields[FIELD_SLOPE], 0.0f);
    const BTBHGPUSceneHeightLift zero = lift_of(smoke.fields[FIELD_ZERO], 0.0f);
    Params params = params_default(&slope);
    params.shaders = &partial;
    /* Unflagged sources, and lifted ones on level ground, need none of the lifted files. */
    const BTBHGPUSceneDistortionSource unflagged = ring_at(0.0f, 0.15f, 0.0f, false);
    const BTBHGPUSceneDistortionSource lifted = ring_at(0.0f, 0.15f, 0.0f, true);
    set_lift(&smoke, &slope);
    set_sources(&smoke, &unflagged, 1u, 0.0f);
    BTBHGPUSceneReport report;
    free(frame_pixels(&smoke, &params, &report));
    assert(report.distortion_sources_drawn == 1u);
    set_lift(&smoke, &zero);
    set_sources(&smoke, &lifted, 1u, 0.0f);
    free(frame_pixels(&smoke, &params, &report));
    assert(report.distortion_sources_drawn == 1u);
    /* On the rise: refused, naming the file. */
    set_lift(&smoke, &slope);
    set_sources(&smoke, &lifted, 1u, 0.0f);
    BTBHGPUResult result = present(&smoke, &params, &report);
    bool named = smoke_message_names(report.message, sizeof(report.message), missing);
    if (result != BTBH_GPU_INVALID_ARGUMENT || !named) {
        fprintf(stderr, "missing shader, present: %d '%s'\n", (int)result, report.message);
    }
    assert(result == BTBH_GPU_INVALID_ARGUMENT && named);
    assert(!smoke.window->pending_scene_ready && smoke.window->pending_command == NULL);
    /* A prewarm with the flag and a lift set: refused, naming it. */
    result = prewarm(&smoke, &partial, &slope, &report);
    named = smoke_message_names(report.message, sizeof(report.message), missing);
    if (result != BTBH_GPU_INVALID_ARGUMENT || !named) {
        fprintf(stderr, "missing shader, prewarm: %d '%s'\n", (int)result, report.message);
    }
    assert(result == BTBH_GPU_INVALID_ARGUMENT && named);
    close_window(&smoke);
    printf("a shader directory without production_distortion_lift.vert: unflagged and level-ground frames drawn, a "
           "frame on the rise and a prewarm with a lift refused, naming it\n");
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
    smoke.tiles[0] = create_tile(smoke.window, 0u, COLUMNS / 2u);
    smoke.tiles[1] = create_tile(smoke.window, COLUMNS / 2u, COLUMNS - 1u);
    for (uint32_t which = 0u; which < FIELD_COUNT; ++which) {
        BTBHGPUTextureReport texture_report;
        memset(&texture_report, 0, sizeof(texture_report));
        smoke.fields[which] = btbh_gpu_window_heightfield_create(smoke.window, field_heights[which], COLUMNS, ROWS,
            &texture_report);
        if (smoke.fields[which] == NULL) {
            fprintf(stderr, "heightfield: %s\n", texture_report.message);
        }
        assert(smoke.fields[which] != NULL);
    }
    BTBHGPUTextureReport texture_report;
    smoke.frame = btbh_gpu_window_render_target_create(smoke.window, WIDTH, HEIGHT, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    assert(smoke.frame != NULL);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->frame);
    for (uint32_t which = 0u; which < FIELD_COUNT; ++which) {
        btbh_gpu_texture_destroy(smoke->fields[which]);
    }
    btbh_gpu_custom_mesh_destroy(smoke->tiles[0]);
    btbh_gpu_custom_mesh_destroy(smoke->tiles[1]);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    const bool runs_verify = smoke_runs_verify_requested();
    shader_set_in(&shaders, BTBH_GPU_SMOKE_SHADER_DIR);
    for (int index = 0; index < 11; ++index) {
        FILE *file = fopen(shaders.paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", shaders.paths[index]);
            return SMOKE_SKIP;
        }
        fclose(file);
    }
    fill_heights();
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
    SmokeWindow a = open_window(device, "BTBH distortion lift smoke A");
    SmokeWindow b = open_window(device, "BTBH distortion lift smoke B");
    SmokeWindow c = open_window(device, "BTBH distortion lift smoke C");

    check_prewarm(&b, &c);
    check_without_lift(&a);
    check_level(&a);
    check_surface(&a);
    check_bounds(&a);
    check_views(&a);
    check_fsr3(&b);
    check_refusals(&a, device);
    check_missing_shader(device);
    smoke_check_runs_verify(a.window, "distortion lift smoke", runs_verify);

    close_window(&a);
    close_window(&b);
    close_window(&c);
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("distortion lift smoke passed\n");
    return 0;
}
