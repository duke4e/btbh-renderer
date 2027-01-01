/* Lit volumes (btbh_gpu_window_scene_set_volumes, RFC 0019 phase 1). Hidden windows; each grid is read back through the
 * core's btbh_gpu_window_scene_volume_textures, the blocks the frame packed through btbh_gpu_window_scene_volume_blocks,
 * the HDR picture through btbh_gpu_window_scene_color_texture, and every value is checked against the CPU reference
 * (btbh_gpu_volumes.h).
 *
 * The scene: an unlit ground under a camera looking down at 45 degrees (its colours a smooth pattern), nothing in the
 * post chain but the tone map, so the scene colour target holds the opaque picture with the volumes laid over it.
 *
 * - Identity: never set, set to QUALITY_OFF, set and then cleared (NULL), and set but drawn into a target: each frame is
 *   byte for byte the frame without volumes.
 * - The grid (QUALITY_LOW, NO_TEMPORAL): the global medium and height fog, a field read along the view from a texture
 *   blended between its two writes (CHIMERA's decision), a textureless world field, an ellipsoid with noise, a turned
 *   box, an emissive Gaussian, an UNLIT, a NO_LOCAL_LIGHTS and a CLEARS volume, lit by the sun, the sky, three lamps and
 *   two point lights: every froxel's scattered light per extinction and extinction, and its emission and local
 *   extinction against btbh_volume_froxel on the blocks the frame packed (whose fields are checked against the setting),
 *   every column's integration against btbh_volume_integrate_column on the froxels read back, and every pixel of the
 *   picture against the opaque picture times T plus S read from the read-back grid as the apply pass reads it.
 * - The field's blend: write_blend 0, 0.5 and 1 move the extinction from the previous write's to the current's.
 * - QUALITY_MEDIUM and HIGH grids' sizes, and a HIGH grid's froxels (four shadow taps, three octaves) against the CPU.
 * - (0.51.0) BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS: the same case at LOW, HIGH and with the global medium's own cap against
 *   the reference, the slices' profile in the visibility's g, b and a too; and a sheet of mist thinner than the slices
 *   over the ground against quadrature, without the option (its bands) and with it.
 * - QUALITY_ANALYTIC: every pixel against btbh_volume_analytic.
 * - The sun's shadow: a plate over the ground; under it the froxels' light is the sky's alone, beside it the sun's too.
 * - Scene views: two cameras split down the middle, each view's grid against its own CPU reference, each half of the
 *   picture against its view's grid.
 * - Temporal: the sun's shadow read at jittered points and blended over frames settles to the reference's; a moving
 *   volume's extinction and light are this frame's (no trail); the report's history_reset.
 * - FSR 3's reactive mask (where the device has FSR 3): the local volumes' opacity times reactive_scale, per pixel.
 * - The setter: the texture refusals (an array, a render target, another window's, an sRGB texture, a previous write of
 *   another size), the setting kept after a refusal; a destroyed field texture drops the field.
 * - The report: quality, grid, views, drawn and culled; the fallbacks (BTBH_DEBUG_VOLUMES_NO_STORAGE=1: ANALYTIC; an
 *   orthographic camera).
 * - Prewarm: after a prewarm with the volumes set, the first frame makes nothing; without it, the lazy creation log
 *   names the volumes' pipelines and grids, each one a prewarm makes.
 * - A shader directory without production_volume_froxel.comp fails a frame with a grid, naming the file.
 * - Empty frames (0.19.1): a setting with nothing that shows, at LOW, MEDIUM, HIGH and ANALYTIC, one view, with
 *   IN_VOLUMES quads and split, is the frame without volumes to the byte, reported EMPTY, with no volume pass (the
 *   core's btbh_gpu_window_scene_volume_passes); volumes all outside the grid (with a clearing inside it) are empty,
 *   height fog alone, global fog alone, a slab and a volume in view are not, nor at ANALYTIC an along-view field, while
 *   its volumes and other fields are empty. After a prewarm that draws, frames toggling empty and drawn make nothing,
 *   the first drawn frame after an empty one starts its history afresh and the next keeps it; after a prewarm with an
 *   empty setting the first drawn frame makes nothing.
 * - The grids written without cycling (0.19.1): the same frames of a moving camera with the history, on two prewarmed
 *   windows, waited on one by one and submitted back to back (in flight together), are the same to the byte, and the
 *   back-to-back window makes nothing after its first frame.
 * - The history over empty frames (0.19.1): drawn, empty and drawn frames keep it, close to 0.19.0's path
 *   (BTBH_DEBUG_VOLUMES_NO_EMPTY_SKIP=1) and far closer than a reset; 60 empty frames keep it, 61 or a cut drop it.
 *   Without storage textures, local volumes alone keep DEVICE in the report. Views with no slices and only local
 *   volumes are empty.
 * - Be The Bullet Hell v2's asks (0.19.1): the global medium's start and ramp at LOW (froxels, picture) and ANALYTIC,
 *   with IN_VOLUMES quads; a fog of war BY_HEIGHT against a stack of sheets per tenth of the screen; a field's light
 *   scale byte for byte against its albedo; PREWARM_IN_VOLUMES; with BTBH_VOLUMES_SMOKE_REFERENCE_SHADERS, the new
 *   fields at 0 against older volume shaders, to the byte. After the review: the light's limit keeps a picture lit
 *   past half float's range finite.
 * - The global medium's own cap (0.20.0, BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL): the grid case with it at LOW
 *   and HIGH (the variants' froxels, shares and capped columns against the CPU reference, the picture), ANALYTIC and
 *   the IN_VOLUMES quads; the global medium alone capped as maximum_opacity alone caps it, a field alone not capped to
 *   the byte, the flag at 0 and 1 drawing the plain frames; the composite's capped fog at the screen's centre at LOW,
 *   HIGH and ANALYTIC; its prewarm; a shader directory without a variant fails a frame that needs it, naming it.
 * - CHIMERA's ground layers (0.21.x, BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES; see check_before_volumes): without
 *   volumes drawn (none, OFF, EMPTY, ORTHOGRAPHIC, split, a render into a target) flagged layers draw as unflagged to
 *   the byte, in their order; with them (LOW, HIGH, ANALYTIC) the layered frame is fogged at the ground's depth, every
 *   pixel against the CPU reference, where the same layers unflagged miss it; the order among flagged layers and before
 *   unflagged ones; a soft unlit veil over the floor (its fade read from its own frame's distance pass); split views
 *   (an angled line, two cameras, a view without volumes beside one with them); FSR 3's reactive mask the same as
 *   unflagged; the refusals and the prewarm dropping the bit; runs under BTBH_GPU_SCENE_RUNS=verify; a prewarm without
 *   the bit covering frames with it.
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

#if !defined(BTBH_GPU_SCENE_HAS_VOLUMES)
#error "BTBH_GPU_SCENE_HAS_VOLUMES"
#endif

#define SMOKE_SKIP 77
/* The core's BTBH_GPU_SCENE_VOLUME_EMPTY_HISTORY_FRAMES (btbh_gpu_scene.c, 0.19.1): the empty frames a history
   outlives. */
#define BTBH_GPU_SCENE_VOLUME_EMPTY_HISTORY_FRAMES_SMOKE 60u
#define WIDTH 320u
#define HEIGHT 180u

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

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *ground;
    BTBHGPUCustomMesh *plate;
    BTBHGPUTexture *frame;
    BTBHGPUTexture *portrait;
} SmokeWindow;

/* ---- Cameras ---- */

typedef struct SmokeCamera {
    float view_projection[16];
    float inverse[16];
    float right[3];
    float up[3];
    float position[3];
} SmokeCamera;

#define CAMERA_NEAR 0.1f
#define CAMERA_FAR 60.0f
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

static void cross3(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static void normalize3(float v[3]) {
    const float length = sqrtf(btbh_volume_dot3(v, v));
    v[0] /= length;
    v[1] /= length;
    v[2] /= length;
}

/* Looking down at 45 degrees on (eye_x, 0, 0) from 8 up and 8 back; orthographic: an orthographic one of the same. */
/* (The pan case's: the camera moved along z.) */
static float camera_eye_z_shift = 0.0f;

static SmokeCamera camera_of(float eye_x, uint32_t width, uint32_t height, bool orthographic) {
    SmokeCamera camera;
    memset(&camera, 0, sizeof(camera));
    const float eye[3] = {eye_x, 8.0f, 8.0f + camera_eye_z_shift};
    float forward[3] = {0.0f, -8.0f, -8.0f};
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
        -btbh_volume_dot3(eye, side), -btbh_volume_dot3(eye, up), btbh_volume_dot3(eye, forward), 1.0f,
    };
    const float aspect = (float)width / (float)height;
    if (orthographic) {
        const float half = 8.0f;
        const float projection[16] = {
            1.0f / (half * aspect), 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f / half, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f / (CAMERA_NEAR - CAMERA_FAR), 0.0f,
            0.0f, 0.0f, CAMERA_NEAR / (CAMERA_NEAR - CAMERA_FAR), 1.0f,
        };
        multiply(projection, view, camera.view_projection);
    } else {
        const float h = 1.0f / tanf(0.5f * CAMERA_FOV);
        const float r = CAMERA_FAR / (CAMERA_NEAR - CAMERA_FAR);
        const float projection[16] = {
            h / aspect, 0.0f, 0.0f, 0.0f,
            0.0f, h, 0.0f, 0.0f,
            0.0f, 0.0f, r, -1.0f,
            0.0f, 0.0f, r * CAMERA_NEAR, 0.0f,
        };
        multiply(projection, view, camera.view_projection);
    }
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

/* The lamps and point lights of the grid's case. */
static void add_local_lights(BTBHGPUSceneLighting *lighting) {
    lighting->lamp_count = 3u;
    lighting->lamp_core_radius = 0.8f;
    const float lamps[3][8] = {
        {-2.0f, 1.5f, -1.0f, 4.0f, 1.0f, 0.7f, 0.4f, 3.0f},
        {2.5f, 1.0f, -3.0f, 5.0f, 0.4f, 0.6f, 1.0f, 2.0f},
        {0.0f, 2.0f, -6.0f, 3.0f, 1.0f, 1.0f, 1.0f, 4.0f},
    };
    for (uint32_t index = 0u; index < 3u; ++index) {
        memcpy(lighting->lamp_position_reach[index], &lamps[index][0], 4u * sizeof(float));
        memcpy(lighting->lamp_color_energy[index], &lamps[index][4], 4u * sizeof(float));
    }
    lighting->point_light_count = 2u;
    const float points[2][8] = {
        {0.0f, 1.5f, -4.0f, 4.0f, 1.0f, 0.5f, 0.2f, 3.0f},
        {-3.0f, 0.5f, 1.0f, 3.0f, 0.2f, 0.4f, 1.0f, 1.5f},
    };
    memcpy(lighting->point_lights, points, sizeof(points));
    lighting->point_light_ceiling = 1.5f;
}

static BTBHGPUScenePost post_plain(uint8_t upscale_mode) {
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
    return post;
}

static void ground_colour(float x, float z, float out[3]) {
    out[0] = 0.45f + 0.33f * sinf(0.9f * x + 0.3f * z);
    out[1] = 0.45f + 0.33f * sinf(0.75f * z - 0.2f * x + 1.0f);
    out[2] = 0.45f + 0.33f * sinf(0.55f * (x + z) + 2.0f);
}

#define GRID 96u
#define GROUND_EXTENT 30.0f

/* A grid over x, z in -extent..extent at height y, facing up, its vertex colours ground_colour (or white). */
static BTBHGPUCustomMesh *create_quad_grid(BTBHGPUWindow *window, float x0, float z0, float x1, float z1, float y,
    uint32_t cells, bool coloured) {
    const uint32_t side = cells + 1u;
    float *vertices = calloc((size_t)side * side * 24u, sizeof(float));
    uint32_t *indices = calloc((size_t)cells * cells * 6u, sizeof(uint32_t));
    assert(vertices != NULL && indices != NULL);
    for (uint32_t row = 0u; row < side; ++row) {
        for (uint32_t column = 0u; column < side; ++column) {
            float *vertex = &vertices[((size_t)row * side + column) * 24u];
            const float x = x0 + (x1 - x0) * (float)column / (float)cells;
            const float z = z0 + (z1 - z0) * (float)row / (float)cells;
            vertex[0] = x;
            vertex[1] = y;
            vertex[2] = z;
            vertex[4] = 1.0f;
            vertex[6] = (float)column / (float)cells;
            vertex[7] = (float)row / (float)cells;
            vertex[8] = 1.0f;
            vertex[11] = 1.0f;
            float colour[3] = {1.0f, 1.0f, 1.0f};
            if (coloured) {
                ground_colour(x, z, colour);
            }
            vertex[12] = colour[0];
            vertex[13] = colour[1];
            vertex[14] = colour[2];
            vertex[15] = 1.0f;
            vertex[20] = 1.0f;
        }
    }
    uint32_t *index = indices;
    for (uint32_t row = 0u; row < cells; ++row) {
        for (uint32_t column = 0u; column < cells; ++column) {
            const uint32_t a = row * side + column;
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

static void instance(float out[24], const float colour[4]) {
    memset(out, 0, 24 * sizeof(float));
    out[0] = 1.0f;
    out[5] = 1.0f;
    out[10] = 1.0f;
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4 * sizeof(float));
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

typedef struct Params {
    const ShaderSet *shaders;
    uint8_t upscale_mode;
    uint32_t render_width;
    uint32_t render_height;
    float eye_x;
    /* Two views split down the middle, view 1's camera this far along x (0: one view). */
    bool split;
    float view1_offset;
    bool orthographic;
    /* With the plate (the shadow's case): the sun straight down through a map over the scene. */
    bool plate;
    bool local_lights;
    /* post->temporal_reset. */
    bool reset;
    /* Transparent batches drawn after the ground (RFC 0019's IN_VOLUMES cases), each with its instance (24 floats). */
    const BTBHGPUSceneGeometryBatch *extra_batches;
    const float *extra_instances;
    uint32_t extra_count;
    /* With split: the line between the views at this angle from vertical (radians; 0: vertical). */
    float split_angle;
    /* With split: the second view's clip near, not exactly, the first's negation (turned by 1e-4 rad and moved by 0.3
       px). */
    bool split_skew;
} Params;

#define MAX_EXTRA 12u

/* The split's first view's half (output pixels: kept where c[0] x + c[1] y + c[2] >= 0); the second view's is its
   negation. */
static void split_clip(const Params *params, float clip[3]) {
    const float nx = cosf(params->split_angle);
    const float ny = sinf(params->split_angle);
    clip[0] = -nx;
    clip[1] = -ny;
    clip[2] = nx * 0.5f * (float)WIDTH + ny * 0.5f * (float)HEIGHT;
}

static Params params_default(void) {
    Params params;
    memset(&params, 0, sizeof(params));
    params.shaders = &shaders;
    params.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    params.render_width = WIDTH;
    params.render_height = HEIGHT;
    return params;
}

static BTBHGPUSceneLighting lighting_of(const Params *params) {
    BTBHGPUSceneLighting lighting = lighting_plain();
    if (params->local_lights) {
        add_local_lights(&lighting);
    }
    if (params->plate) {
        lighting.directional_x = 0.0f;
        lighting.directional_y = -1.0f;
        lighting.directional_z = 0.0f;
        lighting.ambient_energy = 0.0f;
        lighting.directional_shadow_enabled = 1u;
        /* Orthographic, straight down: x and z over -10..10, depth 0 at y = 10 to 1 at y = -2. */
        const float shadow[16] = {
            0.1f, 0.0f, 0.0f, 0.0f,
            0.0f, 0.0f, -1.0f / 12.0f, 0.0f,
            0.0f, -0.1f, 0.0f, 0.0f,
            0.0f, 0.0f, 10.0f / 12.0f, 1.0f,
        };
        memcpy(lighting.directional_shadow_view_projection, shadow, sizeof(shadow));
    }
    return lighting;
}

static BTBHGPUResult present(SmokeWindow *smoke, const Params *params, BTBHGPUSceneReport *report) {
    float instances[2u + MAX_EXTRA][24];
    const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    instance(instances[0], white);
    instance(instances[1], white);
    BTBHGPUSceneGeometryBatch batches[2u + MAX_EXTRA];
    batches[0] = mesh_batch(smoke->ground, 0u);
    batches[1] = mesh_batch(smoke->plate, 1u);
    uint32_t batch_count = params->plate ? 2u : 1u;
    assert(params->extra_count <= MAX_EXTRA);
    for (uint32_t index = 0u; index < params->extra_count; ++index) {
        memcpy(instances[2u + index], &params->extra_instances[index * 24u], sizeof(instances[0]));
        batches[batch_count] = params->extra_batches[index];
        batches[batch_count].first_instance = 2u + index;
        batch_count += 1u;
    }
    const uint32_t instance_count = 2u + params->extra_count;
    const BTBHGPUSceneLighting lighting = lighting_of(params);
    BTBHGPUScenePost post = post_plain(params->upscale_mode);
    post.temporal_reset = params->reset ? 1u : 0u;
    const SmokeCamera camera = camera_of(params->eye_x, WIDTH, HEIGHT, params->orthographic);
    const ShaderSet *set = params->shaders;
    if (!params->split) {
        return btbh_gpu_window_scene_present_instances(smoke->window, set->paths[0], set->paths[1], set->paths[2],
            set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
            set->paths[10], SMOKE_SHADER_FORMAT, params->render_width, params->render_height, camera.view_projection,
            camera.right, camera.up, camera.position, &lighting, &post, &instances[0][0], instance_count,
            instance_count, batches, batch_count, 23u, 41u, 67u, 255u, report);
    }
    BTBHGPUSceneView views[2];
    memset(views, 0, sizeof(views));
    const SmokeCamera second = camera_of(params->eye_x + params->view1_offset, WIDTH, HEIGHT, false);
    for (uint32_t index = 0u; index < 2u; ++index) {
        const SmokeCamera *view_camera = index == 0u ? &camera : &second;
        memcpy(views[index].view_projection, view_camera->view_projection, sizeof(views[index].view_projection));
        memcpy(views[index].right, view_camera->right, sizeof(views[index].right));
        memcpy(views[index].up, view_camera->up, sizeof(views[index].up));
        memcpy(views[index].position, view_camera->position, sizeof(views[index].position));
        float clip[3];
        split_clip(params, clip);
        const float sign = index == 0u ? 1.0f : -1.0f;
        views[index].clip[0] = sign * clip[0];
        views[index].clip[1] = sign * clip[1];
        views[index].clip[2] = sign * clip[2];
        if (index == 1u && params->split_skew) {
            const float turn = 1.0e-4f;
            const float x = views[1].clip[0];
            const float y = views[1].clip[1];
            views[1].clip[0] = x * cosf(turn) - y * sinf(turn);
            views[1].clip[1] = x * sinf(turn) + y * cosf(turn);
            views[1].clip[2] += 0.3f;
        }
    }
    BTBHGPUSceneViewReport view_reports[2];
    return btbh_gpu_window_scene_present_views(smoke->window, set->paths[0], set->paths[1], set->paths[2],
        set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
        set->paths[10], SMOKE_SHADER_FORMAT, params->render_width, params->render_height, views, 2u, &lighting, &post,
        &instances[0][0], instance_count, instance_count, batches, NULL, NULL, batch_count, 23u, 41u, 67u, 255u,
        view_reports, report);
}

/* ---- Read-backs ---- */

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

/* An RGBA16F texture read back as floats. */
static float *read_halves(BTBHGPUWindow *window, SDL_GPUTexture *texture, uint32_t width, uint32_t height,
    uint32_t depth) {
    uint8_t *bytes = read_gpu_texture(window, texture, width, height, depth, 8u);
    const size_t count = (size_t)width * height * depth * 4u;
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

/* An RGBA8 3D texture read back as floats (0..1). */
static float *read_unorm(BTBHGPUWindow *window, SDL_GPUTexture *texture, uint32_t width, uint32_t height,
    uint32_t depth) {
    uint8_t *bytes = read_gpu_texture(window, texture, width, height, depth, 4u);
    const size_t count = (size_t)width * height * depth * 4u;
    float *values = malloc(count * sizeof(float));
    assert(values != NULL);
    for (size_t index = 0u; index < count; ++index) {
        values[index] = (float)bytes[index] / 255.0f;
    }
    free(bytes);
    return values;
}

/* The HDR picture (the scene colour target) after the last frame, as floats (four a pixel). */
static float *read_hdr(SmokeWindow *smoke) {
    SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTexture *texture = btbh_gpu_window_scene_color_texture(smoke->window, &format);
    assert(texture != NULL && format == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);
    return read_halves(smoke->window, texture, WIDTH, HEIGHT, 1u);
}

static uint8_t *read_frame(SmokeWindow *smoke) {
    BTBHGPUTexture *texture = smoke->frame;
    return read_gpu_texture(smoke->window, texture->texture, texture->width, texture->height, 1u, 4u);
}

/* Presents (which must succeed) and copies the frame out; returns the frame's pixels. */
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

static void set_volumes(SmokeWindow *smoke, const BTBHGPUSceneVolumes *volumes) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_volumes(smoke->window, volumes, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "set_volumes: %s\n", report.message);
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

/* ---- The fields' textures, on the GPU and on the CPU ---- */

#define FIELD_SIZE 64u

typedef struct FieldTexture {
    BTBHGPUTexture *texture;
    uint8_t pixels[FIELD_SIZE * FIELD_SIZE * 4u];
} FieldTexture;

/* A texture whose alpha is 255 (fog) outside a disc round (cx, cy) texels of radius r, 0 inside it with a soft rim; red a
   gradient. */
static void field_pixels(uint8_t *pixels, float cx, float cy, float r) {
    for (uint32_t y = 0u; y < FIELD_SIZE; ++y) {
        for (uint32_t x = 0u; x < FIELD_SIZE; ++x) {
            uint8_t *texel = &pixels[(y * FIELD_SIZE + x) * 4u];
            const float d = sqrtf(((float)x - cx) * ((float)x - cx) + ((float)y - cy) * ((float)y - cy));
            const float fog = btbh_volume_smoothstep(r - 3.0f, r + 3.0f, d);
            texel[0] = (uint8_t)(x * 4u);
            texel[1] = (uint8_t)(y * 4u);
            texel[2] = 128u;
            texel[3] = (uint8_t)(fog * 255.0f + 0.5f);
        }
    }
}

static void field_create(SmokeWindow *smoke, FieldTexture *field, float cx, float cy, float r) {
    field_pixels(field->pixels, cx, cy, r);
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    field->texture = btbh_gpu_window_texture_create_rgba8_ex(smoke->window, field->pixels, FIELD_SIZE, FIELD_SIZE, 0u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    if (field->texture == NULL) {
        fprintf(stderr, "field texture: %s\n", report.message);
    }
    assert(field->texture != NULL);
}

/* The CPU's read of a field (bilinear, clamped), its channel: the reference's BTBHVolumeFieldReader. */
typedef struct FieldContext {
    const FieldTexture *textures[BTBH_GPU_SCENE_VOLUME_FIELD_COUNT][2];
    const BTBHVolumeFieldUniforms *fields;
} FieldContext;

static float field_read(void *context, uint32_t field, uint32_t which, float u, float v) {
    const FieldContext *fields = (const FieldContext *)context;
    const FieldTexture *texture = fields->textures[field][which];
    assert(texture != NULL);
    const uint32_t channel = fields->fields[field].info[0];
    const float x = u * (float)FIELD_SIZE - 0.5f;
    const float y = v * (float)FIELD_SIZE - 0.5f;
    const float fx = floorf(x);
    const float fy = floorf(y);
    const float tx = x - fx;
    const float ty = y - fy;
    float corners[4];
    for (int corner = 0; corner < 4; ++corner) {
        int cx = (int)fx + (corner & 1);
        int cy = (int)fy + ((corner >> 1) & 1);
        cx = cx < 0 ? 0 : (cx >= (int)FIELD_SIZE ? (int)FIELD_SIZE - 1 : cx);
        cy = cy < 0 ? 0 : (cy >= (int)FIELD_SIZE ? (int)FIELD_SIZE - 1 : cy);
        corners[corner] = (float)texture->pixels[((uint32_t)cy * FIELD_SIZE + (uint32_t)cx) * 4u + channel] / 255.0f;
    }
    const float top = corners[0] + (corners[1] - corners[0]) * tx;
    const float bottom = corners[2] + (corners[3] - corners[2]) * tx;
    return top + (bottom - top) * ty;
}

/* ---- The grid's case ---- */

static BTBHGPUSceneVolume volume_of(uint8_t shape, float x, float y, float z, float size) {
    BTBHGPUSceneVolume volume;
    memset(&volume, 0, sizeof(volume));
    volume.shape = shape;
    volume.center[0] = x;
    volume.center[1] = y;
    volume.center[2] = z;
    volume.density = 0.9f;
    volume.axis_x[0] = size;
    volume.axis_y[1] = size * 0.7f;
    volume.axis_z[2] = size;
    volume.albedo[0] = 0.7f;
    volume.albedo[1] = 0.65f;
    volume.albedo[2] = 0.6f;
    volume.phase_g = 0.3f;
    return volume;
}

#define CASE_VOLUMES 7u
/* (0.19.1) the global medium's start and ramp every grid_case takes (0: none, as before). */
static uint8_t case_global_start = 0u;
static uint8_t case_global_ramp = 0u;
/* (0.20.0) more volumes flags (BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL) and the maximum_opacity every grid_case
   takes (0: none, as before). */
static uint8_t case_extra_flags = 0u;
static float case_maximum_opacity = 0.0f;

typedef struct GridCase {
    BTBHGPUSceneVolume list[CASE_VOLUMES];
    BTBHGPUSceneVolumes volumes;
} GridCase;

static void grid_case(GridCase *grid, const FieldTexture *current, const FieldTexture *previous, uint8_t quality,
    bool no_temporal) {
    memset(grid, 0, sizeof(*grid));
    BTBHGPUSceneVolume *list = grid->list;
    list[0] = volume_of(BTBH_GPU_SCENE_VOLUME_ELLIPSOID, -2.0f, 1.0f, -2.0f, 1.4f);
    list[0].edge_softness = 0.6f;
    list[0].noise_strength = 0.6f;
    list[0].noise_frequency = 1.3f;
    list[0].noise_offset[1] = 0.37f;
    list[1] = volume_of(BTBH_GPU_SCENE_VOLUME_BOX, 2.0f, 0.8f, -1.0f, 1.0f);
    list[1].axis_x[0] = 1.2f * cosf(0.5f);
    list[1].axis_x[2] = 1.2f * sinf(0.5f);
    list[1].axis_z[0] = -0.9f * sinf(0.5f);
    list[1].axis_z[2] = 0.9f * cosf(0.5f);
    list[1].edge_softness = 0.3f;
    list[2] = volume_of(BTBH_GPU_SCENE_VOLUME_GAUSSIAN, 0.0f, 1.5f, -4.0f, 1.6f);
    list[2].density = 2.0f;
    list[2].emission[0] = 4.0f;
    list[2].emission[1] = 1.6f;
    list[2].emission[2] = 0.4f;
    list[2].emission_falloff = 1.0f;
    list[3] = volume_of(BTBH_GPU_SCENE_VOLUME_ELLIPSOID, -3.5f, 0.6f, 0.5f, 0.8f);
    list[3].flags = BTBH_GPU_SCENE_VOLUME_UNLIT;
    list[3].emission[1] = 0.6f;
    list[4] = volume_of(BTBH_GPU_SCENE_VOLUME_ELLIPSOID, 3.0f, 1.2f, -5.0f, 1.2f);
    list[4].flags = BTBH_GPU_SCENE_VOLUME_NO_LOCAL_LIGHTS;
    list[4].light_scale = 0.5f;
    list[5] = volume_of(BTBH_GPU_SCENE_VOLUME_ELLIPSOID, 0.5f, 0.5f, -0.5f, 1.3f);
    list[5].flags = BTBH_GPU_SCENE_VOLUME_CLEARS;
    list[5].density = 0.0f;
    list[5].edge_softness = 0.5f;
    /* Off in the distance, out of every grid (culled). */
    list[6] = volume_of(BTBH_GPU_SCENE_VOLUME_ELLIPSOID, 40.0f, 1.0f, 40.0f, 1.0f);
    BTBHGPUSceneVolumes *volumes = &grid->volumes;
    volumes->quality = quality;
    volumes->flags = (uint8_t)((no_temporal ? BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL : 0u) | case_extra_flags);
    volumes->maximum_opacity = case_maximum_opacity;
    volumes->near_distance = 2.0f;
    volumes->far_distance = 24.0f;
    volumes->slice_curve = 0.5f;
    volumes->global_albedo[0] = 0.8f;
    volumes->global_albedo[1] = 0.85f;
    volumes->global_albedo[2] = 0.9f;
    volumes->global_density = 0.02f;
    volumes->global_phase_g = 0.2f;
    volumes->height_density = 0.15f;
    volumes->height_base = 0.5f;
    volumes->height_falloff = 1.2f;
    volumes->reactive_scale = 0.6f;
    volumes->volume_count = CASE_VOLUMES;
    volumes->volumes = list;
    volumes->global_start = case_global_start;
    volumes->global_ramp = case_global_ramp;
    /* Field 0: the fog of war, read along the view, blended between its two writes. */
    BTBHGPUSceneVolumeField *fog = &volumes->fields[0];
    fog->texture = current != NULL ? current->texture : NULL;
    fog->previous_texture = previous != NULL ? previous->texture : NULL;
    fog->world_rect[0] = -8.0f;
    fog->world_rect[1] = -12.0f;
    fog->world_rect[2] = 8.0f;
    fog->world_rect[3] = 4.0f;
    fog->bottom = -1.0f;
    fog->top = 2.0f;
    fog->top_softness = 0.5f;
    fog->density = 0.4f;
    fog->profile_exponent = 1.0f;
    fog->emission[0] = 0.02f;
    fog->emission[1] = 0.03f;
    fog->emission[2] = 0.05f;
    fog->noise_strength = 0.3f;
    fog->noise_frequency = 0.8f;
    fog->write_blend = 0.3f;
    fog->channel = 3u;
    fog->flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT;
    /* Field 1: a textureless slab inside a rectangle, at each point's own x, z, lit. */
    BTBHGPUSceneVolumeField *slab = &volumes->fields[1];
    slab->world_rect[0] = -3.0f;
    slab->world_rect[1] = -6.0f;
    slab->world_rect[2] = 3.0f;
    slab->world_rect[3] = 0.0f;
    slab->bottom = 0.0f;
    slab->top = 1.0f;
    slab->top_softness = 0.3f;
    slab->density = 0.3f;
    slab->albedo[0] = 0.9f;
    slab->albedo[1] = 0.8f;
    slab->albedo[2] = 0.5f;
    slab->phase_g = -0.2f;
    slab->noise_strength = 0.5f;
    slab->noise_frequency = 1.1f;
}

/* ---- Comparisons ---- */

typedef struct Errors {
    double worst;
    uint32_t outliers;
    uint32_t compared;
} Errors;

/* |gpu - cpu| within relative * max(|cpu|, floor) + absolute; a miss is an outlier. */
static void compare_value(Errors *errors, float gpu, float cpu, float relative, float absolute, float floor_value) {
    const float scale = fabsf(cpu) > floor_value ? fabsf(cpu) : floor_value;
    const float error = fabsf(gpu - cpu);
    const double normalised = (double)error / (double)(relative * scale + absolute);
    errors->worst = normalised > errors->worst ? normalised : errors->worst;
    errors->compared += 1u;
    if (error > relative * scale + absolute) {
        errors->outliers += 1u;
    }
}

typedef struct Grid {
    uint32_t size[3];
    float *scatter;
    float *emission;
    float *integrated;
    float *local;
    float *visibility;   /* (0.51.0) the sun's share, and the slices' profile with THIN_LAYERS */
} Grid;

static Grid read_grid(SmokeWindow *smoke, uint32_t view) {
    Grid grid;
    memset(&grid, 0, sizeof(grid));
    SDL_GPUTexture *scatter = NULL;
    SDL_GPUTexture *emission = NULL;
    SDL_GPUTexture *integrated = NULL;
    SDL_GPUTexture *local = NULL;
    btbh_gpu_window_scene_volume_textures(smoke->window, view, &scatter, &emission, &integrated, &local, grid.size);
    assert(scatter != NULL && emission != NULL && integrated != NULL && local != NULL && grid.size[0] > 0u);
    grid.scatter = read_halves(smoke->window, scatter, grid.size[0], grid.size[1], grid.size[2]);
    grid.emission = read_halves(smoke->window, emission, grid.size[0], grid.size[1], grid.size[2]);
    grid.integrated = read_halves(smoke->window, integrated, grid.size[0], grid.size[1], grid.size[2]);
    grid.local = read_unorm(smoke->window, local, grid.size[0], grid.size[1], grid.size[2]);
    grid.visibility = read_unorm(smoke->window, btbh_gpu_window_scene_volume_visibility(smoke->window, view),
        grid.size[0], grid.size[1], grid.size[2]);
    return grid;
}

static void free_grid(Grid *grid) {
    free(grid->scatter);
    free(grid->emission);
    free(grid->integrated);
    free(grid->local);
    free(grid->visibility);
}

static size_t texel_index(const uint32_t size[3], uint32_t i, uint32_t j, uint32_t k) {
    return (((size_t)k * size[1] + j) * size[0] + i) * 4u;
}

/* A sun visibility for the reference (1, or the plate's shadow: 0 under it, 1 clear of it, -1 near its edge). */
typedef float (*SunVisibility)(const float p[3]);

static float sun_clear(const float p[3]) {
    (void)p;
    return 1.0f;
}

/* Every froxel of view `view` against btbh_volume_froxel on the blocks the frame packed; then every column's integration
   against btbh_volume_integrate_column on the froxels read back. Returns the grid (read back). (0.20.0) With the
   global medium capping on its own the frame ran the variants: the froxels against btbh_volume_froxel_global_cap, the
   visibility's g and b (the local volumes' share where b says the froxel holds the global medium) against it too, the
   columns against btbh_volume_integrate_column_global_cap. */
static Grid check_grid(SmokeWindow *smoke, uint32_t view, FieldContext *fields, SunVisibility visibility,
    const char *name) {
    const BTBHVolumeFroxelUniforms *u = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *records = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, view, &u, &integrate, &apply, &analytic, &records);
    assert(u != NULL && records != NULL);
    fields->fields = u->fields;
    Grid grid = read_grid(smoke, view);
    assert(grid.size[0] == u->grid[0] && grid.size[1] == u->grid[1] && grid.size[2] == u->grid[2]);
    const bool global_cap = btbh_volume_global_cap(&smoke->window->volumes) > 0.0f;
    float *shares_read = NULL;
    if (global_cap) {
        SDL_GPUTexture *texture = btbh_gpu_window_scene_volume_visibility(smoke->window, view);
        assert(texture != NULL);
        shares_read = read_unorm(smoke->window, texture, grid.size[0], grid.size[1], grid.size[2]);
    }
    const bool thin_layers = (u->controls[2] & BTBH_VOLUME_CONTROL_THIN) != 0u;
    Errors profile = {0.0, 0u, 0u};
    Errors shares = {0.0, 0u, 0u};
    uint32_t shared = 0u;
    Errors light = {0.0, 0u, 0u};
    Errors extinction = {0.0, 0u, 0u};
    Errors emission = {0.0, 0u, 0u};
    uint32_t skipped = 0u;
    uint32_t nonempty = 0u;
    for (uint32_t k = 0u; k < grid.size[2]; ++k) {
        for (uint32_t j = 0u; j < grid.size[1]; ++j) {
            for (uint32_t i = 0u; i < grid.size[0]; ++i) {
                float p[3];
                assert(btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, grid.size, u->depth,
                    (float)i + 0.5f, (float)j + 0.5f, (float)k + 0.5f, p));
                const float sun = visibility(p);
                if (sun < 0.0f) {
                    skipped += 1u;
                    continue;
                }
                float history[4];
                float emitted[4];
                const size_t at = texel_index(grid.size, i, j, k);
                if (global_cap) {
                    float stored[2] = {0.0f, 0.0f};
                    btbh_volume_froxel_global_cap(u, records, i, j, k, sun, field_read, fields, history, emitted,
                        stored);
                    compare_value(&shares, shares_read[at + 1u], stored[0], 0.0f, 0.6f / 255.0f, 1.0f);
                    compare_value(&shares, shares_read[at + 2u], stored[1], 0.0f, 0.6f / 255.0f, 1.0f);
                    shared += stored[1] > 0.0f ? 1u : 0u;
                } else {
                    btbh_volume_froxel(u, records, i, j, k, sun, field_read, fields, history, emitted);
                }
                for (int channel = 0; channel < 3; ++channel) {
                    compare_value(&light, grid.scatter[at + (size_t)channel], history[channel], 0.02f, 3.0e-4f, 0.05f);
                    compare_value(&emission, grid.emission[at + (size_t)channel], emitted[channel], 0.02f, 3.0e-4f,
                        0.01f);
                }
                compare_value(&extinction, grid.scatter[at + 3u], history[3], 0.02f, 2.0e-4f, 0.02f);
                compare_value(&extinction, grid.emission[at + 3u], emitted[3], 0.02f, 2.0e-4f, 0.02f);
                nonempty += history[3] > 0.0f ? 1u : 0u;
                /* (0.51.0: the slices' profile, by the quarters, or by the half in a with the global cap; without the
                   option what the passes before it wrote.) */
                float knots[3] = {0.0f, 0.0f, 1.0f};
                if (thin_layers) {
                    BTBHVolumeMedium medium;
                    btbh_volume_medium_at(u, records, i, j, k, p, field_read, fields, &medium);
                    btbh_volume_thin_knots(&medium, knots);
                }
                for (size_t knot = global_cap ? 2u : 0u; knot < 3u; ++knot) {
                    const float expected = global_cap && thin_layers ? knots[1] : knots[knot];
                    compare_value(&profile, grid.visibility[at + 1u + knot], expected, 0.0f,
                        thin_layers ? 2.5f / 255.0f : 0.0f, 1.0f);
                }
            }
        }
    }
    /* The integration on the froxels read back: the column's own inputs, so only the pass's arithmetic counts. */
    Errors integrated = {0.0, 0u, 0u};
    const size_t column_size = (size_t)grid.size[2] * 4u;
    float *history_column = malloc(column_size * sizeof(float));
    float *emission_column = malloc(column_size * sizeof(float));
    float *integrated_column = malloc(column_size * sizeof(float));
    float *local_column = malloc(column_size * sizeof(float));
    float *visibility_column = malloc(column_size * sizeof(float));
    assert(history_column != NULL && emission_column != NULL && integrated_column != NULL && local_column != NULL &&
        visibility_column != NULL);
    for (uint32_t j = 0u; j < grid.size[1]; ++j) {
        for (uint32_t i = 0u; i < grid.size[0]; ++i) {
            for (uint32_t k = 0u; k < grid.size[2]; ++k) {
                memcpy(&history_column[k * 4u], &grid.scatter[texel_index(grid.size, i, j, k)], 4u * sizeof(float));
                memcpy(&emission_column[k * 4u], &grid.emission[texel_index(grid.size, i, j, k)], 4u * sizeof(float));
                if (global_cap) {
                    memcpy(&visibility_column[k * 4u], &shares_read[texel_index(grid.size, i, j, k)],
                        4u * sizeof(float));
                }
            }
            if (global_cap) {
                btbh_volume_integrate_column_global_cap(integrate, i, j, history_column, emission_column,
                    visibility_column, 4u, integrated_column, local_column);
            } else {
                btbh_volume_integrate_column(integrate, i, j, history_column, emission_column, 4u, integrated_column,
                    local_column);
            }
            for (uint32_t k = 0u; k < grid.size[2]; ++k) {
                const size_t at = texel_index(grid.size, i, j, k);
                for (int channel = 0; channel < 4; ++channel) {
                    compare_value(&integrated, grid.integrated[at + (size_t)channel],
                        integrated_column[k * 4u + (uint32_t)channel], 0.004f, 2.0e-4f, 0.05f);
                }
                compare_value(&integrated, grid.local[at], local_column[k * 4u], 0.0f, 2.5f / 255.0f, 1.0f);
            }
        }
    }
    free(history_column);
    free(emission_column);
    free(integrated_column);
    free(local_column);
    free(visibility_column);
    free(shares_read);
    if (global_cap) {
        printf("%s: %u froxels hold the global medium; the visibility's g and b worst %.2f of a level (%u outliers "
               "of %u)\n", name, shared, shares.worst, shares.outliers, shares.compared);
        assert(shared > 0u && shares.outliers <= shares.compared / 500u);
    }
    printf("%s: grid %ux%ux%u, %u records, %u froxels with a medium; froxels' light worst %.2f of the tolerance (%u "
           "outliers of %u), extinction %.2f (%u), emission %.2f (%u); integration %.2f (%u of %u); %u near the "
           "shadow's edge skipped\n",
        name, grid.size[0], grid.size[1], grid.size[2], u->grid[3], nonempty, light.worst, light.outliers,
        light.compared, extinction.worst, extinction.outliers, emission.worst, emission.outliers, integrated.worst,
        integrated.outliers, integrated.compared, skipped);
    /* (A froxel on a noise cell's or a shape's edge may land a hair the other way on the GPU.) */
    assert(light.outliers <= light.compared / 500u);
    assert(extinction.outliers <= extinction.compared / 500u);
    assert(emission.outliers <= emission.compared / 500u);
    assert(integrated.outliers == 0u);
    assert(nonempty > 0u);
    if (thin_layers) {
        printf("%s: the slices' profile worst %.2f of 2.5 levels (%u outliers of %u)\n", name, profile.worst,
            profile.outliers, profile.compared);
    }
    assert(profile.outliers <= (thin_layers ? profile.compared / 200u : 0u));
    return grid;
}

/* The integrated grid read as the apply pass reads it (trilinear at the pixel's uv and slice coordinate). */
static void sample_grid(const Grid *grid, const float *values, float u, float v, float w, float out[4]) {
    const float coordinate[3] = {u * (float)grid->size[0] - 0.5f, v * (float)grid->size[1] - 0.5f,
        w * (float)grid->size[2] - 0.5f};
    int base[3];
    float t[3];
    for (int axis = 0; axis < 3; ++axis) {
        const float f = floorf(coordinate[axis]);
        base[axis] = (int)f;
        t[axis] = coordinate[axis] - f;
    }
    memset(out, 0, 4u * sizeof(float));
    for (int corner = 0; corner < 8; ++corner) {
        float weight = 1.0f;
        uint32_t index[3];
        for (int axis = 0; axis < 3; ++axis) {
            const int offset = (corner >> axis) & 1;
            int c = base[axis] + offset;
            c = c < 0 ? 0 : (c >= (int)grid->size[axis] ? (int)grid->size[axis] - 1 : c);
            index[axis] = (uint32_t)c;
            weight *= offset != 0 ? t[axis] : 1.0f - t[axis];
        }
        const float *texel = &values[texel_index(grid->size, index[0], index[1], index[2])];
        for (int channel = 0; channel < 4; ++channel) {
            out[channel] += weight * texel[channel];
        }
    }
}

/* Where the pixel (x, y) (centres at +0.5) of a camera meets the ground (y = 0): the point and its view depth. */
static bool ground_hit(const SmokeCamera *camera, float x, float y, float point[3], float *z) {
    const float ndc_x = 2.0f * x / (float)WIDTH - 1.0f;
    const float ndc_y = 1.0f - 2.0f * y / (float)HEIGHT;
    BTBHVolumeRay ray;
    if (!btbh_volume_ray(camera->inverse, camera->view_projection, ndc_x, ndc_y, &ray) || ray.direction[1] >= 0.0f) {
        return false;
    }
    const float t = -ray.origin[1] / ray.direction[1];
    point[0] = ray.origin[0] + ray.direction[0] * t;
    point[1] = 0.0f;
    point[2] = ray.origin[2] + ray.direction[2] * t;
    *z = btbh_volume_view_depth(camera->view_projection, point);
    return true;
}

/* Each pixel of the picture (columns x0..x1) against the opaque picture times T plus S, (S, T) from view `view`'s
   read-back grid where its apply pass reads it (or the analytic tier's per pixel). */
static void check_apply(SmokeWindow *smoke, const float *opaque, const float *picture, const Grid *grid,
    const SmokeCamera *camera, uint32_t view, uint32_t x0, uint32_t x1, FieldContext *fields, const char *name) {
    const BTBHVolumeFroxelUniforms *u = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *records = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, view, &u, &integrate, &apply, &analytic, &records);
    fields->fields = grid != NULL ? u->fields : analytic->fields;
    Errors errors = {0.0, 0u, 0u};
    double strongest = 0.0;
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = x0; x < x1; ++x) {
            float point[3];
            float z = 0.0f;
            assert(ground_hit(camera, (float)x + 0.5f, (float)y + 0.5f, point, &z));
            float result[4];
            if (grid != NULL) {
                float w = 0.0f;
                float share = 0.0f;
                if (apply->controls[1] > 0.5f) {
                    float stored[4];
                    const uint32_t slice = btbh_volume_thin_slice(apply->depth, grid->size[2], z);
                    sample_grid(grid, grid->visibility, ((float)x + 0.5f) / (float)WIDTH,
                        ((float)y + 0.5f) / (float)HEIGHT, ((float)slice + 0.5f) / (float)grid->size[2], stored);
                    btbh_volume_lookup_thin(apply->depth, grid->size[2], z, apply->controls[1], &stored[1], &w, &share);
                } else {
                    btbh_volume_lookup(apply->depth, grid->size[2], z, &w, &share);
                }
                float fetched[4];
                sample_grid(grid, grid->integrated, ((float)x + 0.5f) / (float)WIDTH, ((float)y + 0.5f) / (float)HEIGHT,
                    w, fetched);
                result[0] = fetched[0] * share;
                result[1] = fetched[1] * share;
                result[2] = fetched[2] * share;
                result[3] = 1.0f + (fetched[3] - 1.0f) * share;
                btbh_volume_cap(apply->depth[3], result);
            } else {
                btbh_volume_analytic(analytic, point, z, field_read, fields, result);
            }
            const size_t at = ((size_t)y * WIDTH + x) * 4u;
            for (int channel = 0; channel < 3; ++channel) {
                const float expected = opaque[at + (size_t)channel] * result[3] + result[channel];
                compare_value(&errors, picture[at + (size_t)channel], expected, 0.01f, 2.0e-3f, 0.05f);
            }
            strongest = 1.0 - result[3] > strongest ? 1.0 - result[3] : strongest;
        }
    }
    printf("%s: %u pixel values against the opaque picture times T plus S, worst %.2f of the tolerance, %u outliers; "
           "opacity up to %.3f\n", name, errors.compared, errors.worst, errors.outliers, strongest);
    assert(errors.outliers <= errors.compared / 1000u);
    assert(strongest > 0.05);
}

/* ---- The checks ---- */

static void check_identity(SmokeWindow *smoke, FieldTexture *current, FieldTexture *previous) {
    Params params = params_default();
    params.local_lights = true;
    BTBHGPUSceneReport report;
    uint8_t *reference = frame_pixels(smoke, &params, &report);
    /* QUALITY_OFF, with everything else set. */
    GridCase grid;
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_OFF, true);
    set_volumes(smoke, &grid.volumes);
    uint8_t *off = frame_pixels(smoke, &params, &report);
    assert(differing_pixels(reference, off) == 0u);
    BTBHGPUSceneVolumeReport volume_report;
    assert(btbh_gpu_window_scene_volume_report(smoke->window, &volume_report) == BTBH_GPU_OK);
    assert(volume_report.quality == BTBH_GPU_SCENE_VOLUME_QUALITY_OFF);
    /* Set, then cleared. */
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &grid.volumes);
    uint8_t *on = frame_pixels(smoke, &params, &report);
    assert(differing_pixels(reference, on) > WIDTH * HEIGHT / 4u);
    set_volumes(smoke, NULL);
    uint8_t *cleared = frame_pixels(smoke, &params, &report);
    assert(differing_pixels(reference, cleared) == 0u);
    /* Set, but a render into a target: no volumes there. */
    BTBHGPUSceneReport target_report;
    const BTBHGPUSceneLighting lighting = lighting_of(&params);
    const BTBHGPUScenePost post = post_plain(BTBH_GPU_SCENE_UPSCALE_LINEAR);
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    float instances[24];
    const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    instance(instances, white);
    const BTBHGPUSceneGeometryBatch batch = mesh_batch(smoke->ground, 0u);
    const ShaderSet *set = &shaders;
    BTBHGPUResult result = btbh_gpu_window_scene_render_to_target(smoke->window, smoke->portrait, set->paths[0],
        set->paths[1], set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7],
        set->paths[8], set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, 160u, 90u, camera.view_projection,
        camera.right, camera.up, camera.position, &lighting, &post, instances, 1u, 1u, &batch, NULL, NULL, 1u, 23u, 41u,
        67u, 255u, &target_report);
    assert(result == BTBH_GPU_OK);
    uint8_t *portrait_without = read_gpu_texture(smoke->window, smoke->portrait->texture, 160u, 90u, 1u, 4u);
    set_volumes(smoke, &grid.volumes);
    result = btbh_gpu_window_scene_render_to_target(smoke->window, smoke->portrait, set->paths[0], set->paths[1],
        set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8],
        set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, 160u, 90u, camera.view_projection, camera.right, camera.up,
        camera.position, &lighting, &post, instances, 1u, 1u, &batch, NULL, NULL, 1u, 23u, 41u, 67u, 255u,
        &target_report);
    assert(result == BTBH_GPU_OK);
    uint8_t *portrait_with = read_gpu_texture(smoke->window, smoke->portrait->texture, 160u, 90u, 1u, 4u);
    assert(memcmp(portrait_without, portrait_with, 160u * 90u * 4u) == 0);
    set_volumes(smoke, NULL);
    free(reference);
    free(off);
    free(on);
    free(cleared);
    free(portrait_without);
    free(portrait_with);
    printf("identity: never set, QUALITY_OFF, set then cleared, and a render into a target are the frame without "
           "volumes, byte for byte\n");
}

static void check_grid_case(SmokeWindow *smoke, FieldTexture *current, FieldTexture *previous) {
    Params params = params_default();
    params.local_lights = true;
    BTBHGPUSceneReport report;
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    float *opaque = read_hdr(smoke);
    free(frame);
    GridCase grid;
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &grid.volumes);
    frame = frame_pixels(smoke, &params, &report);
    float *picture = read_hdr(smoke);
    free(frame);
    /* The blocks the frame packed, against the setting. */
    const BTBHVolumeFroxelUniforms *u = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *records = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &u, &integrate, &apply, &analytic, &records);
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    assert(u->grid[0] == 64u && u->grid[1] == 36u && u->grid[2] == 32u);
    assert(u->depth[0] == 2.0f && u->depth[1] == 24.0f &&
        fabsf(u->depth[2] - btbh_volume_curve(2.0f, 24.0f, 0.5f)) < 1.0e-6f);
    assert(memcmp(u->view_projection, camera.view_projection, sizeof(camera.view_projection)) == 0);
    assert(u->camera_position[0] == camera.position[0] && u->camera_position[3] == 0.0f);
    assert(u->jitter[0] == 0.0f && u->jitter[1] == 0.0f && u->jitter[2] == 0.0f);
    assert((u->controls[2] & BTBH_VOLUME_CONTROL_NO_TEMPORAL) != 0u && u->controls[1] == 1u);
    assert(u->lamp_controls[0] == 3.0f && u->point_controls[0] == 2.0f && u->scales[2] == 1.5f);
    assert(u->fields[0].info[2] == 1u && u->fields[0].info[3] == 1u && u->fields[0].misc[2] == 0.3f);
    assert(u->fields[1].info[2] == 0u && u->fields[1].albedo_density[3] == 0.3f);
    assert(u->grid[3] == CASE_VOLUMES - 1u);   /* the distant one culled */
    BTBHGPUSceneVolumeReport volume_report;
    assert(btbh_gpu_window_scene_volume_report(smoke->window, &volume_report) == BTBH_GPU_OK);
    assert(volume_report.quality == BTBH_GPU_SCENE_VOLUME_QUALITY_LOW && volume_report.grid_width == 64u &&
        volume_report.grid_height == 36u && volume_report.grid_depth == 32u && volume_report.view_count == 1u &&
        volume_report.volumes_drawn == CASE_VOLUMES - 1u && volume_report.volumes_culled == 1u &&
        volume_report.fallback_reason == BTBH_GPU_SCENE_VOLUME_FALLBACK_NONE && volume_report.history_reset == 1u);
    FieldContext fields;
    memset(&fields, 0, sizeof(fields));
    fields.textures[0][0] = current;
    fields.textures[0][1] = previous;
    Grid read = check_grid(smoke, 0u, &fields, sun_clear, "grid (LOW)");
    check_apply(smoke, opaque, picture, &read, &camera, 0u, 0u, WIDTH, &fields, "apply (LOW)");
    free_grid(&read);
    /* The field's blend between its writes: the extinction where only the fog of war lies moves from the previous
       write's to the current's. */
    const float blends[3] = {0.0f, 0.5f, 1.0f};
    for (uint32_t index = 0u; index < 3u; ++index) {
        grid.volumes.fields[0].write_blend = blends[index];
        set_volumes(smoke, &grid.volumes);
        frame = frame_pixels(smoke, &params, &report);
        free(frame);
        Grid blended = check_grid(smoke, 0u, &fields, sun_clear, index == 0u ? "blend 0" : (index == 1u ? "blend 0.5" :
            "blend 1"));
        free_grid(&blended);
    }
    free(opaque);
    free(picture);
    /* MEDIUM's and HIGH's sizes, and HIGH's froxels (its four shadow taps have no map here, its three octaves). */
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, true);
    set_volumes(smoke, &grid.volumes);
    frame = frame_pixels(smoke, &params, &report);
    free(frame);
    assert(btbh_gpu_window_scene_volume_report(smoke->window, &volume_report) == BTBH_GPU_OK);
    assert(volume_report.grid_width == 96u && volume_report.grid_height == 54u && volume_report.grid_depth == 48u);
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH, true);
    set_volumes(smoke, &grid.volumes);
    frame = frame_pixels(smoke, &params, &report);
    free(frame);
    assert(btbh_gpu_window_scene_volume_report(smoke->window, &volume_report) == BTBH_GPU_OK);
    assert(volume_report.grid_width == 160u && volume_report.grid_height == 90u && volume_report.grid_depth == 64u);
    Grid high = check_grid(smoke, 0u, &fields, sun_clear, "grid (HIGH)");
    free_grid(&high);
    set_volumes(smoke, NULL);
}

/* ---- RFC 0019's second pass: QUALITY_ANALYTIC in the composite, IN_VOLUMES, the split's owner, the history ---- */

static void check_analytic(SmokeWindow *smoke, FieldTexture *current, FieldTexture *previous) {
    Params params = params_default();
    BTBHGPUSceneReport report;
    set_volumes(smoke, NULL);
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    float *opaque = read_hdr(smoke);
    free(frame);
    GridCase grid;
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, true);
    grid.volumes.maximum_opacity = 0.9f;
    set_volumes(smoke, &grid.volumes);
    frame = frame_pixels(smoke, &params, &report);
    float *picture = read_hdr(smoke);
    free(frame);
    BTBHGPUSceneVolumeReport volume_report;
    assert(btbh_gpu_window_scene_volume_report(smoke->window, &volume_report) == BTBH_GPU_OK);
    assert(volume_report.quality == BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC && volume_report.grid_width == 0u &&
        volume_report.volumes_culled == CASE_VOLUMES && volume_report.history_reset == 0u);
    FieldContext fields;
    memset(&fields, 0, sizeof(fields));
    fields.textures[0][0] = current;
    fields.textures[0][1] = previous;
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    check_apply(smoke, opaque, picture, NULL, &camera, 0u, 0u, WIDTH, &fields, "analytic");
    free(opaque);
    free(picture);
    /* The flags' bit 2 (the first build's composite fold, removed) is refused. */
    grid.volumes.flags |= 1u << 2;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volumes(smoke->window, &grid.volumes, &report) == BTBH_GPU_INVALID_ARGUMENT);
    set_volumes(smoke, NULL);
}

/* IN_VOLUMES's quads: horizontal, over the ground, in three columns of height (in front of the case's box volume,
   inside it, behind it as the camera sees it) and four rows of kind (0 the fast unlit shader with straight alpha, 1 a
   lit particle, 2 the fast unlit shader added, 3 the fast unlit shader multiplied). */
typedef struct InQuad {
    float x0;
    float z0;
    float x1;
    float z1;
    float y;
    uint32_t kind;
} InQuad;

#define IN_QUADS 12u
static const float in_heights[3] = {2.7f, 1.05f, 0.12f};
static const char *const in_places[3] = {"in front", "inside", "behind"};
static const float in_alpha[4] = {0.6f, 0.6f, 1.0f, 1.0f};

static InQuad in_quad(uint32_t index) {
    const uint32_t column = index % 3u;
    const uint32_t row = index / 3u;
    InQuad quad;
    quad.x0 = -5.2f + 2.4f * (float)column;
    quad.x1 = quad.x0 + 1.5f;
    quad.z0 = -1.4f - 1.5f * (float)row;
    quad.z1 = quad.z0 + 1.0f;
    quad.y = in_heights[column];
    quad.kind = row;
    return quad;
}

/* Where the pixel (x, y) of a camera meets the plane at height h: the point and its view depth. */
static bool plane_hit(const SmokeCamera *camera, float x, float y, float h, float point[3], float *z) {
    const float ndc_x = 2.0f * x / (float)WIDTH - 1.0f;
    const float ndc_y = 1.0f - 2.0f * y / (float)HEIGHT;
    BTBHVolumeRay ray;
    if (!btbh_volume_ray(camera->inverse, camera->view_projection, ndc_x, ndc_y, &ray) || ray.direction[1] >= 0.0f) {
        return false;
    }
    const float t = (h - ray.origin[1]) / ray.direction[1];
    point[0] = ray.origin[0] + ray.direction[0] * t;
    point[1] = h;
    point[2] = ray.origin[2] + ray.direction[2] * t;
    *z = btbh_volume_view_depth(camera->view_projection, point);
    return t > 0.0f;
}

/* The quad a pixel shows alone, well inside it and clear of every other quad's edge (-1: none). */
static int in_pixel_quad(const SmokeCamera *camera, uint32_t x, uint32_t y, float point[3], float *z) {
    int found = -1;
    for (uint32_t index = 0u; index < IN_QUADS; ++index) {
        const InQuad quad = in_quad(index);
        float p[3];
        float depth = 0.0f;
        if (!plane_hit(camera, (float)x + 0.5f, (float)y + 0.5f, quad.y, p, &depth)) {
            continue;
        }
        const float outer = 0.12f;
        if (p[0] < quad.x0 - outer || p[0] > quad.x1 + outer || p[2] < quad.z0 - outer || p[2] > quad.z1 + outer) {
            continue;
        }
        const float inner = 0.12f;
        if (found >= 0 || p[0] < quad.x0 + inner || p[0] > quad.x1 - inner || p[2] < quad.z0 + inner ||
            p[2] > quad.z1 - inner) {
            return -1;
        }
        found = (int)index;
        memcpy(point, p, sizeof(p));
        *z = depth;
    }
    return found;
}

typedef struct InScene {
    BTBHGPUCustomMesh *meshes[IN_QUADS];
    BTBHGPUSceneGeometryBatch batches[IN_QUADS];
    float instances[IN_QUADS][24];
} InScene;

static void in_scene_create(SmokeWindow *smoke, InScene *scene) {
    static const float colours[4][4] = {
        {0.9f, 0.5f, 0.2f, 0.6f},
        {0.8f, 0.8f, 0.8f, 0.6f},
        {0.3f, 0.4f, 0.6f, 1.0f},
        {0.5f, 0.7f, 0.9f, 1.0f},
    };
    for (uint32_t index = 0u; index < IN_QUADS; ++index) {
        const InQuad quad = in_quad(index);
        scene->meshes[index] = create_quad_grid(smoke->window, quad.x0, quad.z0, quad.x1, quad.z1, quad.y, 1u, false);
        BTBHGPUSceneGeometryBatch batch = mesh_batch(scene->meshes[index], 0u);
        batch.transparency_enabled = 1u;
        batch.flags2 = BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES;
        if (quad.kind == 1u) {
            batch.unlit_enabled = 0u;
            batch.surface_variant = BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE;
        } else if (quad.kind == 2u) {
            batch.blend_mode = BTBH_GPU_SCENE_BLEND_ADDITIVE;
        } else if (quad.kind == 3u) {
            batch.blend_mode = BTBH_GPU_SCENE_BLEND_MULTIPLIED;
        }
        scene->batches[index] = batch;
        instance(scene->instances[index], colours[quad.kind]);
    }
}

static void in_scene_destroy(InScene *scene) {
    for (uint32_t index = 0u; index < IN_QUADS; ++index) {
        btbh_gpu_custom_mesh_destroy(scene->meshes[index]);
    }
}

/* One quality's IN_VOLUMES frame against the reference: each covered pixel's colour (measured from the frame without
   volumes over the opaque one) seen through the media in front of it at its own depth, by its blend. */
static void check_in_quality(SmokeWindow *smoke, InScene *scene, FieldTexture *current, FieldTexture *previous,
    uint8_t quality, const char *name) {
    Params plain = params_default();
    Params with = params_default();
    with.extra_batches = scene->batches;
    with.extra_instances = &scene->instances[0][0];
    with.extra_count = IN_QUADS;
    BTBHGPUSceneReport report;
    set_volumes(smoke, NULL);
    uint8_t *frame = frame_pixels(smoke, &plain, &report);
    float *opaque = read_hdr(smoke);
    free(frame);
    frame = frame_pixels(smoke, &with, &report);
    float *particles = read_hdr(smoke);
    free(frame);
    GridCase grid;
    grid_case(&grid, current, previous, quality, true);
    /* The case's box: in front of the first column, round the second, over the third. */
    grid.list[0] = volume_of(BTBH_GPU_SCENE_VOLUME_BOX, -1.75f, 1.05f, -2.4f, 1.0f);
    grid.list[0].axis_x[0] = 4.2f;
    grid.list[0].axis_y[1] = 0.75f;
    grid.list[0].axis_z[2] = 2.4f;
    grid.list[0].edge_softness = 0.15f;
    grid.list[0].density = 0.7f;
    set_volumes(smoke, &grid.volumes);
    frame = frame_pixels(smoke, &plain, &report);
    float *dst = read_hdr(smoke);
    free(frame);
    frame = frame_pixels(smoke, &with, &report);
    float *picture = read_hdr(smoke);
    free(frame);
    const BTBHVolumeFroxelUniforms *u = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *records = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &u, &integrate, &apply, &analytic, &records);
    FieldContext fields;
    memset(&fields, 0, sizeof(fields));
    fields.textures[0][0] = current;
    fields.textures[0][1] = previous;
    fields.fields = analytic->fields;
    Grid read = {{0u, 0u, 0u}, NULL, NULL, NULL, NULL, NULL};
    const bool grid_tier = quality >= BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    if (grid_tier) {
        read = read_grid(smoke, 0u);
    }
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    Errors errors[3] = {{0.0, 0u, 0u}, {0.0, 0u, 0u}, {0.0, 0u, 0u}};
    float thickest[3] = {0.0f, 0.0f, 0.0f};
    uint32_t pixels = 0u;
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            float point[3];
            float z = 0.0f;
            const int index = in_pixel_quad(&camera, x, y, point, &z);
            if (index < 0) {
                continue;
            }
            const InQuad quad = in_quad((uint32_t)index);
            const uint32_t column = (uint32_t)index % 3u;
            float own[4];
            if (grid_tier) {
                float w = 0.0f;
                float share = 0.0f;
                btbh_volume_lookup(apply->depth, read.size[2], z, &w, &share);
                float fetched[4];
                sample_grid(&read, read.integrated, ((float)x + 0.5f) / (float)WIDTH,
                    ((float)y + 0.5f) / (float)HEIGHT, w, fetched);
                own[0] = fetched[0] * share;
                own[1] = fetched[1] * share;
                own[2] = fetched[2] * share;
                own[3] = 1.0f + (fetched[3] - 1.0f) * share;
                btbh_volume_cap(apply->depth[3], own);
            } else {
                btbh_volume_analytic(analytic, point, z, field_read, &fields, own);
            }
            const float alpha = in_alpha[quad.kind];
            const size_t at = ((size_t)y * WIDTH + x) * 4u;
            for (int channel = 0; channel < 3; ++channel) {
                const float o = opaque[at + (size_t)channel];
                const float p0 = particles[at + (size_t)channel];
                /* The fragment's colour, as the frame without volumes shows it over the opaque picture. */
                const float colour = quad.kind == 2u
                    ? p0 - o
                    : (quad.kind == 3u ? p0 / (o > 1.0e-3f ? o : 1.0e-3f) : (p0 - o * (1.0f - alpha)) / alpha);
                const float under = dst[at + (size_t)channel];
                float expected;
                if (quad.kind == 2u) {
                    expected = under + colour * own[3];
                } else if (quad.kind == 3u) {
                    /* (A filter fades into the fog in front of it: lerp(1, colour, T).) */
                    expected = under * (1.0f - own[3] * (1.0f - colour));
                } else {
                    expected = under * (1.0f - alpha) + (colour * own[3] + own[channel]) * alpha;
                }
                compare_value(&errors[column], picture[at + (size_t)channel], expected, 0.02f, 4.0e-3f, 0.05f);
            }
            thickest[column] = 1.0f - own[3] > thickest[column] ? 1.0f - own[3] : thickest[column];
            pixels += 1u;
        }
    }
    printf("%s: %u pixels of 12 quads against the reference;", name, pixels);
    for (uint32_t column = 0u; column < 3u; ++column) {
        printf(" %s worst %.2f (%u outliers, opacity up to %.2f)%s", in_places[column], errors[column].worst,
            errors[column].outliers, thickest[column], column < 2u ? "," : "\n");
        assert(errors[column].compared > 300u);
        assert(errors[column].outliers <= errors[column].compared / 1000u);
    }
    /* The media in front of the far quads are thicker than in front of the near ones. */
    assert(thickest[2] > thickest[0] + 0.05f);
    if (grid_tier) {
        free_grid(&read);
    }
    free(opaque);
    free(particles);
    free(dst);
    free(picture);
    set_volumes(smoke, NULL);
}

static void check_in_volumes(SmokeWindow *smoke, FieldTexture *current, FieldTexture *previous) {
    InScene scene;
    in_scene_create(smoke, &scene);
    /* Without volumes the bit changes nothing, to the byte. */
    Params with = params_default();
    with.extra_batches = scene.batches;
    with.extra_instances = &scene.instances[0][0];
    with.extra_count = IN_QUADS;
    BTBHGPUSceneReport report;
    set_volumes(smoke, NULL);
    uint8_t *flagged = frame_pixels(smoke, &with, &report);
    InScene unflagged = scene;
    for (uint32_t index = 0u; index < IN_QUADS; ++index) {
        unflagged.batches[index].flags2 = 0u;
    }
    with.extra_batches = unflagged.batches;
    uint8_t *plain = frame_pixels(smoke, &with, &report);
    assert(differing_pixels(flagged, plain) == 0u);
    free(flagged);
    free(plain);
    check_in_quality(smoke, &scene, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, "in volumes (LOW)");
    check_in_quality(smoke, &scene, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, "in volumes (MEDIUM)");
    check_in_quality(smoke, &scene, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH, "in volumes (HIGH)");
    check_in_quality(smoke, &scene, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, "in volumes (ANALYTIC)");
    /* An opaque batch with the bit is refused, naming it. */
    BTBHGPUSceneGeometryBatch opaque = scene.batches[0];
    opaque.transparency_enabled = 0u;
    with.extra_batches = &opaque;
    with.extra_count = 1u;
    assert(present(smoke, &with, &report) == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(report.message, "IN_VOLUMES") != NULL);
    in_scene_destroy(&scene);
    printf("in volumes: without volumes the bit changes nothing; an opaque batch with it refused\n");
}

/* Two identical cameras split by a line at 0.5 radians: every pixel takes one view's volumes, also by the line (the
   widened clip alone fogged a pixel there twice). */
static void check_split_owner(SmokeWindow *smoke, FieldTexture *current, FieldTexture *previous, bool skew) {
    Params params = params_default();
    params.split = true;
    params.view1_offset = 0.0f;
    params.split_angle = 0.5f;
    params.split_skew = skew;
    BTBHGPUSceneReport report;
    set_volumes(smoke, NULL);
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    float *opaque = read_hdr(smoke);
    free(frame);
    GridCase grid;
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &grid.volumes);
    frame = frame_pixels(smoke, &params, &report);
    float *picture = read_hdr(smoke);
    free(frame);
    const BTBHVolumeFroxelUniforms *u = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *records = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &u, &integrate, &apply, &analytic, &records);
    Grid read = read_grid(smoke, 0u);
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    float clip[3];
    split_clip(&params, clip);
    Errors all = {0.0, 0u, 0u};
    Errors band = {0.0, 0u, 0u};
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            float point[3];
            float z = 0.0f;
            assert(ground_hit(&camera, (float)x + 0.5f, (float)y + 0.5f, point, &z));
            float w = 0.0f;
            float share = 0.0f;
            btbh_volume_lookup(apply->depth, read.size[2], z, &w, &share);
            float fetched[4];
            sample_grid(&read, read.integrated, ((float)x + 0.5f) / (float)WIDTH, ((float)y + 0.5f) / (float)HEIGHT, w,
                fetched);
            float result[4] = {fetched[0] * share, fetched[1] * share, fetched[2] * share,
                1.0f + (fetched[3] - 1.0f) * share};
            btbh_volume_cap(apply->depth[3], result);
            const double d = (double)clip[0] * ((double)x + 0.5) + (double)clip[1] * ((double)y + 0.5) +
                (double)clip[2];
            const size_t at = ((size_t)y * WIDTH + x) * 4u;
            for (int channel = 0; channel < 3; ++channel) {
                const float expected = opaque[at + (size_t)channel] * result[3] + result[channel];
                compare_value(fabs(d) < 1.0 ? &band : &all, picture[at + (size_t)channel], expected, 0.01f, 2.0e-3f,
                    0.05f);
            }
        }
    }
    printf("split by an angled line%s: %u pixel values away from it worst %.2f of the tolerance (%u outliers), %u within a "
           "pixel of it worst %.2f (%u outliers)\n", skew ? " (the second view's half near, not exactly, the first's "
           "negation)" : "", all.compared, all.worst, all.outliers, band.compared, band.worst, band.outliers);
    assert(band.compared > 300u && band.outliers == 0u);
    assert(all.outliers <= all.compared / 1000u);
    free_grid(&read);
    free(opaque);
    free(picture);
    set_volumes(smoke, NULL);
}

/* A transparent batch with a world-detail table (A), an IN_VOLUMES puff (B), then another batch with the same table (C):
   B's block in fragment slot 2 must not stand for C's table entries (the table cache is dropped after it), so C's pixels
   are the frame's without B's bit. Run-verify can't see it: it checks only runs' continuations. */
static void check_table_after_puff(SmokeWindow *smoke) {
    uint8_t layer[16u * 16u * 4u];
    for (uint32_t index = 0u; index < 16u * 16u; ++index) {
        layer[index * 4u + 0u] = 255u;
        layer[index * 4u + 1u] = 200u;
        layer[index * 4u + 2u] = (uint8_t)(40u + (index % 16u) * 12u);
        layer[index * 4u + 3u] = 255u;
    }
    const uint8_t *layers[1] = {layer};
    BTBHGPUTextureReport texture_report;
    BTBHGPUTexture *array = btbh_gpu_window_texture_array_create_rgba8_ex(smoke->window, layers, 16u, 16u, 1u, 0u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
        &texture_report);
    assert(array != NULL);
    BTBHGPUSceneWorldDetailTableEntry entries[2];
    memset(entries, 0, sizeof(entries));
    for (uint32_t index = 0u; index < 2u; ++index) {
        entries[index].level_tile[0] = 0.7f + 0.6f * (float)index;
        entries[index].level_tile[1] = 0.7f + 0.6f * (float)index;
        entries[index].wall_tile[0] = 1.0f;
        entries[index].wall_tile[1] = 1.0f;
        entries[index].albedo_scale = 2.0f;
        entries[index].normal_layer = (uint8_t)BTBH_GPU_SCENE_WORLD_DETAIL_NO_LAYER;
        entries[index].orm_layer = 0u;
    }
    BTBHGPUSceneWorldDetailTable table;
    memset(&table, 0, sizeof(table));
    table.map_layers = array;
    table.entries = entries;
    table.entry_count = 2u;
    BTBHGPUCustomMesh *meshes[3] = {
        create_quad_grid(smoke->window, -2.0f, -4.4f, 2.0f, -3.4f, 0.4f, 4u, false),
        create_quad_grid(smoke->window, -2.0f, -2.9f, 2.0f, -1.9f, 0.4f, 1u, false),
        create_quad_grid(smoke->window, -2.0f, -1.4f, 2.0f, -0.4f, 0.4f, 4u, false),
    };
    BTBHGPUSceneGeometryBatch batches[3];
    float instances[3][24];
    const float colours[3][4] = {{0.9f, 0.9f, 0.9f, 0.7f}, {0.3f, 0.5f, 0.8f, 0.6f}, {0.9f, 0.9f, 0.9f, 0.7f}};
    for (uint32_t index = 0u; index < 3u; ++index) {
        batches[index] = mesh_batch(meshes[index], 0u);
        batches[index].transparency_enabled = 1u;
        if (index != 1u) {
            batches[index].world_detail_table = &table;
        }
        instance(instances[index], colours[index]);
    }
    batches[1].flags2 = BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES;
    GridCase grid;
    grid_case(&grid, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    grid.volumes.fields[0].density = 0.0f;
    set_volumes(smoke, &grid.volumes);
    Params params = params_default();
    params.extra_batches = batches;
    params.extra_instances = &instances[0][0];
    params.extra_count = 3u;
    BTBHGPUSceneReport report;
    uint8_t *flagged = frame_pixels(smoke, &params, &report);
    batches[1].flags2 = 0u;
    uint8_t *plain = frame_pixels(smoke, &params, &report);
    /* C's rows (the nearest quad, the bottom of the frame) and A's: the same; B's own rows differ (it takes the volumes
       or not). */
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    uint32_t compared = 0u;
    uint32_t differ = 0u;
    uint32_t puff_differ = 0u;
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            float point[3];
            float z = 0.0f;
            if (!plane_hit(&camera, (float)x + 0.5f, (float)y + 0.5f, 0.4f, point, &z) || point[0] < -1.9f ||
                point[0] > 1.9f) {
                continue;
            }
            const size_t at = ((size_t)y * WIDTH + x) * 4u;
            const bool same = memcmp(&flagged[at], &plain[at], 4u) == 0;
            if ((point[2] > -4.3f && point[2] < -3.5f) || (point[2] > -1.3f && point[2] < -0.5f)) {
                compared += 1u;
                differ += same ? 0u : 1u;
            } else if (point[2] > -2.8f && point[2] < -2.0f) {
                puff_differ += same ? 0u : 1u;
            }
        }
    }
    printf("a table batch after an IN_VOLUMES puff: %u pixels of the two table batches, %u differ from the frame without "
           "the puff's bit (the puff itself: %u differ)\n", compared, differ, puff_differ);
    assert(compared > 500u && differ == 0u && puff_differ > 100u);
    free(flagged);
    free(plain);
    for (uint32_t index = 0u; index < 3u; ++index) {
        btbh_gpu_custom_mesh_destroy(meshes[index]);
    }
    btbh_gpu_texture_destroy(array);
    set_volumes(smoke, NULL);
}

/* near_distance 0 (the camera's near plane) under a camera panning 311 units out: the history is kept frame to frame,
   although the near plane's last bits drift there (they must, for the case to count). */
static void check_pan_history(SmokeWindow *smoke) {
    GridCase grid;
    grid_case(&grid, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, false);
    grid.volumes.near_distance = 0.0f;
    grid.volumes.fields[0].density = 0.0f;
    Params params = params_default();
    params.plate = true;
    BTBHGPUSceneReport report;
    BTBHGPUSceneVolumeReport volume_report;
    set_volumes(smoke, NULL);
    uint8_t *cleared = frame_pixels(smoke, &params, &report);
    free(cleared);
    set_volumes(smoke, &grid.volumes);
    float nears[12];
    uint32_t distinct = 0u;
    for (uint32_t frame_index = 0u; frame_index < 12u; ++frame_index) {
        camera_eye_z_shift = 311.0f + 0.137f * (float)frame_index;
        uint8_t *frame = frame_pixels(smoke, &params, &report);
        free(frame);
        assert(btbh_gpu_window_scene_volume_report(smoke->window, &volume_report) == BTBH_GPU_OK);
        assert(volume_report.history_reset == (frame_index == 0u ? 1u : 0u));
        const BTBHVolumeFroxelUniforms *u = NULL;
        const BTBHVolumeIntegrateUniforms *integrate = NULL;
        const BTBHVolumeApplyUniforms *apply = NULL;
        const BTBHVolumeAnalyticUniforms *analytic = NULL;
        const BTBHVolumeRecord *records = NULL;
        btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &u, &integrate, &apply, &analytic, &records);
        nears[frame_index] = u->depth[0];
        bool seen = false;
        for (uint32_t earlier = 0u; earlier < frame_index; ++earlier) {
            seen = seen || nears[earlier] == nears[frame_index];
        }
        distinct += seen ? 0u : 1u;
    }
    printf("pan with near_distance 0: the history kept over 11 moving frames (the near plane took %u distinct values)\n",
        distinct);
    assert(distinct > 1u);
    camera_eye_z_shift = 0.0f;
    set_volumes(smoke, NULL);
}

/* The plate: x in -1.5..1.5, z in -5..-2 at y = 3. Under it (inside by a margin, below it) the sun is gone; clear of it
   (outside by a margin, or above it) it shines; near its edge the reference makes no claim (-1). */
static float sun_plate(const float p[3]) {
    const float margin = 0.35f;
    /* Below the ground (beyond it along the view) the ground itself shades the sun: no claim there. */
    if (p[1] < margin) {
        return -1.0f;
    }
    const bool inside = p[0] > -1.5f + margin && p[0] < 1.5f - margin && p[2] > -5.0f + margin && p[2] < -2.0f - margin;
    const bool outside = p[0] < -1.5f - margin || p[0] > 1.5f + margin || p[2] < -5.0f - margin ||
        p[2] > -2.0f + margin;
    if (p[1] > 3.0f + margin || outside) {
        return 1.0f;
    }
    if (inside && p[1] < 3.0f - margin) {
        return 0.0f;
    }
    return -1.0f;
}

static void check_shadow(SmokeWindow *smoke) {
    Params params = params_default();
    params.plate = true;
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    volumes.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL;
    volumes.near_distance = 2.0f;
    volumes.far_distance = 24.0f;
    volumes.global_albedo[0] = 1.0f;
    volumes.global_albedo[1] = 1.0f;
    volumes.global_albedo[2] = 1.0f;
    volumes.global_density = 0.1f;
    set_volumes(smoke, &volumes);
    BTBHGPUSceneReport report;
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    free(frame);
    const BTBHVolumeFroxelUniforms *u = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *records = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &u, &integrate, &apply, &analytic, &records);
    assert((u->controls[2] & BTBH_VOLUME_CONTROL_SHADOW) != 0u);
    FieldContext fields;
    memset(&fields, 0, sizeof(fields));
    Grid grid = check_grid(smoke, 0u, &fields, sun_plate, "sun's shadow");
    /* Both sides are there: froxels under the plate are dark, froxels clear of it lit. */
    uint32_t dark = 0u;
    uint32_t lit = 0u;
    for (uint32_t k = 0u; k < grid.size[2]; ++k) {
        for (uint32_t j = 0u; j < grid.size[1]; ++j) {
            for (uint32_t i = 0u; i < grid.size[0]; ++i) {
                float p[3];
                (void)btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, grid.size, u->depth,
                    (float)i + 0.5f, (float)j + 0.5f, (float)k + 0.5f, p);
                const float sun = sun_plate(p);
                const float value = grid.scatter[texel_index(grid.size, i, j, k)];
                if (sun == 0.0f) {
                    dark += 1u;
                    assert(value < 1.0e-3f);
                } else if (sun == 1.0f && p[1] < 3.0f) {
                    lit += value > 0.1f ? 1u : 0u;
                }
            }
        }
    }
    printf("sun's shadow: %u froxels under the plate unlit, %u beside it lit\n", dark, lit);
    assert(dark > 20u && lit > 200u);
    free_grid(&grid);
    /* With the history: the visibility read at jittered points and blended over 16 frames, the same away from the edge. */
    volumes.flags = 0u;
    set_volumes(smoke, &volumes);
    for (uint32_t frame_index = 0u; frame_index < 16u; ++frame_index) {
        frame = frame_pixels(smoke, &params, &report);
        free(frame);
    }
    btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &u, &integrate, &apply, &analytic, &records);
    assert(u->camera_position[3] == 1.0f);
    Grid settled = check_grid(smoke, 0u, &fields, sun_plate, "sun's shadow over 16 frames");
    free_grid(&settled);
    set_volumes(smoke, NULL);
}

static void check_views(SmokeWindow *smoke, FieldTexture *current, FieldTexture *previous) {
    Params params = params_default();
    params.split = true;
    params.view1_offset = 3.0f;
    params.local_lights = true;
    BTBHGPUSceneReport report;
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    float *opaque = read_hdr(smoke);
    free(frame);
    GridCase grid;
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &grid.volumes);
    frame = frame_pixels(smoke, &params, &report);
    float *picture = read_hdr(smoke);
    free(frame);
    BTBHGPUSceneVolumeReport volume_report;
    assert(btbh_gpu_window_scene_volume_report(smoke->window, &volume_report) == BTBH_GPU_OK);
    assert(volume_report.view_count == 2u);
    FieldContext fields;
    memset(&fields, 0, sizeof(fields));
    fields.textures[0][0] = current;
    fields.textures[0][1] = previous;
    Grid first = check_grid(smoke, 0u, &fields, sun_clear, "view 0's grid");
    Grid second = check_grid(smoke, 1u, &fields, sun_clear, "view 1's grid");
    const SmokeCamera camera0 = camera_of(0.0f, WIDTH, HEIGHT, false);
    const SmokeCamera camera1 = camera_of(3.0f, WIDTH, HEIGHT, false);
    check_apply(smoke, opaque, picture, &first, &camera0, 0u, 0u, WIDTH / 2u - 1u, &fields, "view 0's half");
    check_apply(smoke, opaque, picture, &second, &camera1, 1u, WIDTH / 2u + 1u, WIDTH, &fields, "view 1's half");
    free_grid(&first);
    free_grid(&second);
    free(opaque);
    free(picture);
    set_volumes(smoke, NULL);
}

static void check_temporal(SmokeWindow *smoke) {
    /* A light that doesn't vary in space (the sun without a shadow, the sky): the history keeps the reference's light. */
    Params params = params_default();
    GridCase grid;
    grid_case(&grid, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, false);
    grid.volumes.fields[0].density = 0.0f;
    grid.volumes.height_density = 0.0f;
    /* (Isotropic, so that the jittered sample's view of the eye changes nothing.) */
    grid.volumes.global_phase_g = 0.0f;
    grid.volumes.fields[1].phase_g = 0.0f;
    for (uint32_t index = 0u; index < CASE_VOLUMES; ++index) {
        grid.list[index].phase_g = 0.0f;
    }
    BTBHGPUSceneReport report;
    BTBHGPUSceneVolumeReport volume_report;
    /* A frame without volumes drops every history (the last check's grid would otherwise be this one's). */
    set_volumes(smoke, NULL);
    uint8_t *cleared = frame_pixels(smoke, &params, &report);
    free(cleared);
    set_volumes(smoke, &grid.volumes);
    for (uint32_t frame_index = 0u; frame_index < 12u; ++frame_index) {
        uint8_t *frame = frame_pixels(smoke, &params, &report);
        free(frame);
        assert(btbh_gpu_window_scene_volume_report(smoke->window, &volume_report) == BTBH_GPU_OK);
        assert(volume_report.history_reset == (frame_index == 0u ? 1u : 0u));
    }
    const BTBHVolumeFroxelUniforms *u = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *records = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &u, &integrate, &apply, &analytic, &records);
    assert(u->camera_position[3] == 1.0f && (u->jitter[0] != 0.0f || u->jitter[1] != 0.0f));
    FieldContext fields;
    memset(&fields, 0, sizeof(fields));
    Grid kept = check_grid(smoke, 0u, &fields, sun_clear, "temporal (a still camera)");
    free_grid(&kept);
    /* A volume moved: its extinction is this frame's alone. */
    grid.list[0].center[0] += 1.5f;
    grid.list[1].center[2] -= 1.0f;
    set_volumes(smoke, &grid.volumes);
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    free(frame);
    Grid moved = check_grid(smoke, 0u, &fields, sun_clear, "temporal (two volumes moved)");
    free_grid(&moved);
    /* A camera cut starts the history afresh. */
    params.reset = true;
    frame = frame_pixels(smoke, &params, &report);
    free(frame);
    assert(btbh_gpu_window_scene_volume_report(smoke->window, &volume_report) == BTBH_GPU_OK);
    assert(volume_report.history_reset == 1u);
    printf("temporal: the history kept the reference's light over 12 frames, a moved volume left no trail, a cut "
           "started afresh\n");
    set_volumes(smoke, NULL);
}

static void check_reactive(SmokeWindow *smoke) {
    Params params = params_default();
    params.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR3;
    GridCase grid;
    grid_case(&grid, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    grid.volumes.fields[0].density = 0.0f;
    set_volumes(smoke, &grid.volumes);
    BTBHGPUSceneReport report;
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    free(frame);
    if (report.upscale_mode != BTBH_GPU_SCENE_UPSCALE_FSR3) {
        printf("reactive mask: skipped (no FSR 3 on this device)\n");
        set_volumes(smoke, NULL);
        return;
    }
    SDL_GPUTexture *field = NULL;
    SDL_GPUTexture *reactive = NULL;
    uint32_t field_width = 0u;
    uint32_t field_height = 0u;
    btbh_gpu_window_scene_distortion_textures(smoke->window, &field, &field_width, &field_height, &reactive);
    assert(reactive != NULL);
    uint8_t *mask = read_gpu_texture(smoke->window, reactive, WIDTH, HEIGHT, 1u, 1u);
    Grid read = read_grid(smoke, 0u);
    const BTBHVolumeFroxelUniforms *u = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *records = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &u, &integrate, &apply, &analytic, &records);
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    uint32_t marked = 0u;
    uint32_t wrong = 0u;
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            float point[3];
            float z = 0.0f;
            assert(ground_hit(&camera, (float)x + 0.5f, (float)y + 0.5f, point, &z));
            float w = 0.0f;
            float share = 0.0f;
            btbh_volume_lookup(apply->depth, read.size[2], z, &w, &share);
            float local[4];
            sample_grid(&read, read.local, ((float)x + 0.5f) / (float)WIDTH, ((float)y + 0.5f) / (float)HEIGHT, w,
                local);
            const float transmittance = 1.0f + (local[0] - 1.0f) * share;
            const float expected = btbh_volume_saturate((1.0f - transmittance) * 0.6f);
            const float got = (float)mask[y * WIDTH + x] / 255.0f;
            /* (The jittered picture's pixel sits up to half a pixel off the grid's.) */
            if (fabsf(got - expected) > 0.04f) {
                wrong += 1u;
            }
            marked += got > 0.02f ? 1u : 0u;
        }
    }
    printf("reactive mask: %u pixels marked, %u off the local volumes' opacity times 0.6 by more than 0.04\n", marked,
        wrong);
    assert(marked > 500u && wrong <= WIDTH * HEIGHT / 200u);
    free(mask);
    free_grid(&read);
    set_volumes(smoke, NULL);
}

static void check_setter(SmokeWindow *smoke, SmokeWindow *other, FieldTexture *current) {
    GridCase grid;
    grid_case(&grid, current, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &grid.volumes);
    Params params = params_default();
    BTBHGPUSceneReport report;
    uint8_t *kept = frame_pixels(smoke, &params, &report);
    /* The textures it refuses. */
    BTBHGPUTextureReport texture_report;
    const uint8_t *layers[2] = {current->pixels, current->pixels};
    BTBHGPUTexture *array = btbh_gpu_window_texture_array_create_rgba8_ex(smoke->window, layers, FIELD_SIZE,
        FIELD_SIZE, 2u, 0u, BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP,
        BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &texture_report);
    BTBHGPUTexture *srgb = btbh_gpu_window_texture_create_rgba8_ex(smoke->window, current->pixels, FIELD_SIZE,
        FIELD_SIZE, 0u, BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB,
        &texture_report);
    BTBHGPUTexture *foreign = btbh_gpu_window_texture_create_rgba8_ex(other->window, current->pixels, FIELD_SIZE,
        FIELD_SIZE, 0u, BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP,
        BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &texture_report);
    uint8_t small_pixels[16u * 16u * 4u];
    memset(small_pixels, 255, sizeof(small_pixels));
    BTBHGPUTexture *small = btbh_gpu_window_texture_create_rgba8_ex(smoke->window, small_pixels, 16u, 16u, 0u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
        &texture_report);
    assert(array != NULL && srgb != NULL && foreign != NULL && small != NULL);
    struct {
        BTBHGPUTexture *texture;
        BTBHGPUTexture *previous;
        const char *expected;
    } cases[5] = {
        {array, NULL, "Volume field 0: texture is not a linear RGBA8 2D texture"},
        {smoke->frame, NULL, "Volume field 0: texture is not a linear RGBA8 2D texture"},
        {foreign, NULL, "Volume field 0: texture is not this window's"},
        {srgb, NULL, "Volume field 0: texture is not a linear RGBA8 2D texture"},
        {current->texture, small, "Volume field 0: previous_texture is not of texture's size"},
    };
    for (uint32_t index = 0u; index < 5u; ++index) {
        GridCase bad;
        grid_case(&bad, current, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
        bad.volumes.fields[0].texture = cases[index].texture;
        bad.volumes.fields[0].previous_texture = cases[index].previous;
        memset(&report, 0, sizeof(report));
        assert(btbh_gpu_window_scene_set_volumes(smoke->window, &bad.volumes, &report) == BTBH_GPU_INVALID_ARGUMENT);
        if (strstr(report.message, cases[index].expected) == NULL) {
            fprintf(stderr, "refusal %u: \"%s\"\n", index, report.message);
            assert(false);
        }
    }
    /* A number refused too (the setter runs btbh_volume_check). */
    GridCase bad;
    grid_case(&bad, current, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    bad.list[2].phase_g = 2.0f;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volumes(smoke->window, &bad.volumes, &report) == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(report.message, "Volume 2: phase_g") != NULL);
    /* The setting it had stays. */
    uint8_t *after = frame_pixels(smoke, &params, &report);
    assert(differing_pixels(kept, after) == 0u);
    /* A destroyed field texture drops the field: the frame is the setting's without it. */
    FieldTexture doomed;
    field_create(smoke, &doomed, 20.0f, 30.0f, 12.0f);
    GridCase without_field;
    grid_case(&without_field, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    without_field.volumes.fields[0].density = 0.0f;
    set_volumes(smoke, &without_field.volumes);
    uint8_t *reference = frame_pixels(smoke, &params, &report);
    GridCase with_field;
    grid_case(&with_field, &doomed, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &with_field.volumes);
    uint8_t *fogged = frame_pixels(smoke, &params, &report);
    assert(differing_pixels(reference, fogged) > 0u);
    btbh_gpu_texture_destroy(doomed.texture);
    uint8_t *dropped = frame_pixels(smoke, &params, &report);
    assert(differing_pixels(reference, dropped) == 0u);
    /* A destroyed previous_texture leaves the field reading its texture alone (not dropped). */
    FieldTexture older;
    field_create(smoke, &older, 25.0f, 30.0f, 9.0f);
    GridCase alone;
    grid_case(&alone, current, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &alone.volumes);
    uint8_t *alone_frame = frame_pixels(smoke, &params, &report);
    GridCase blended;
    grid_case(&blended, current, &older, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &blended.volumes);
    uint8_t *blended_frame = frame_pixels(smoke, &params, &report);
    assert(differing_pixels(alone_frame, blended_frame) > 0u);
    btbh_gpu_texture_destroy(older.texture);
    uint8_t *older_gone = frame_pixels(smoke, &params, &report);
    assert(differing_pixels(alone_frame, older_gone) == 0u);
    free(alone_frame);
    free(blended_frame);
    free(older_gone);
    btbh_gpu_texture_destroy(array);
    btbh_gpu_texture_destroy(srgb);
    btbh_gpu_texture_destroy(foreign);
    btbh_gpu_texture_destroy(small);
    free(kept);
    free(after);
    free(reference);
    free(fogged);
    free(dropped);
    set_volumes(smoke, NULL);
    printf("setter: an array, a render target, another window's, an sRGB texture and a previous write of another size "
           "refused, naming the field; the setting kept; a destroyed texture drops its field, a destroyed previous "
           "write leaves the field on its texture alone\n");
}

static void check_fallbacks(BTBHGPUDevice *device, SmokeWindow *smoke);
static BTBHGPUSceneVolumes empty_setting(uint8_t quality);
static void expect_empty(SmokeWindow *smoke, uint32_t volume_count, const char *what);

/* The lazy creation log's entries that name the volumes ("volume": their shaders, pipelines and grids). */
static uint32_t volume_entries(BTBHGPUWindow *window, uint32_t *covered, bool print) {
    BTBHGPULazyCreationEntry entries[64];
    uint32_t found = 0u;
    *covered = 0u;
    for (;;) {
        uint32_t count = 0u;
        assert(btbh_gpu_window_lazy_creation_report(window, entries, 64u, &count) == BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            if (strstr(entries[index].name, "volume") != NULL) {
                found += 1u;
                if (print) {
                    printf("  made: %s%s\n", entries[index].name, entries[index].prewarm_covers != 0u ? "" :
                        " (no prewarm makes it)");
                }
                *covered += entries[index].prewarm_covers != 0u ? 1u : 0u;
            }
        }
        if (count < 64u) {
            break;
        }
    }
    return found;
}

static void check_prewarm(SmokeWindow *with, SmokeWindow *without, FieldTexture *with_field,
    FieldTexture *without_field) {
    SmokeWindow *windows[2] = {with, without};
    FieldTexture *fields[2] = {with_field, without_field};
    const ShaderSet *set = &shaders;
    for (uint32_t which = 0u; which < 2u; ++which) {
        SmokeWindow *smoke = windows[which];
        GridCase grid;
        grid_case(&grid, fields[which], NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, false);
        set_volumes(smoke, &grid.volumes);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke->window, 1u);
        Params params = params_default();
        params.local_lights = true;
        const BTBHGPUSceneLighting lighting = lighting_of(&params);
        const BTBHGPUScenePost post = post_plain(BTBH_GPU_SCENE_UPSCALE_LINEAR);
        const BTBHGPUSceneGeometryBatch batch = mesh_batch(smoke->ground, 0u);
        BTBHGPUSceneReport report;
        if (which == 0u) {
            /* One view and two views. */
            BTBHGPUResult prewarmed = btbh_gpu_window_scene_prewarm(smoke->window, set->paths[0], set->paths[1],
                set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7],
                set->paths[8], set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, &lighting, &post,
                &batch, 1u, &report);
            if (prewarmed != BTBH_GPU_OK) {
                fprintf(stderr, "prewarm: %s\n", report.message);
            }
            assert(prewarmed == BTBH_GPU_OK);
            BTBHGPUSceneView views[2];
            memset(views, 0, sizeof(views));
            const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
            for (uint32_t index = 0u; index < 2u; ++index) {
                memcpy(views[index].view_projection, camera.view_projection, sizeof(camera.view_projection));
                memcpy(views[index].right, camera.right, sizeof(camera.right));
                memcpy(views[index].up, camera.up, sizeof(camera.up));
                memcpy(views[index].position, camera.position, sizeof(camera.position));
                views[index].clip[0] = index == 0u ? -1.0f : 1.0f;
                views[index].clip[2] = (index == 0u ? 0.5f : -0.5f) * (float)WIDTH;
            }
            prewarmed = btbh_gpu_window_scene_prewarm_views(smoke->window, set->paths[0], set->paths[1],
                set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7],
                set->paths[8], set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, views, 2u,
                &lighting, &post, &batch, 1u, &report);
            if (prewarmed != BTBH_GPU_OK) {
                fprintf(stderr, "prewarm views: %s\n", report.message);
            }
            assert(prewarmed == BTBH_GPU_OK);
        }
        uint32_t covered = 0u;
        (void)volume_entries(smoke->window, &covered, false);
        uint8_t *frame = frame_pixels(smoke, &params, &report);
        free(frame);
        params.split = true;
        params.view1_offset = 2.0f;
        frame = frame_pixels(smoke, &params, &report);
        free(frame);
        const uint32_t made = volume_entries(smoke->window, &covered, which == 1u);
        printf("prewarm %s the volumes: the first frames (one view, two views) made %u things of the volumes' (%u a "
               "prewarm makes)\n", which == 0u ? "with" : "without", made, covered);
        if (which == 0u) {
            assert(made == 0u);
        } else {
            assert(made >= 6u && covered == made);
        }
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke->window, 0u);
        set_volumes(smoke, NULL);
    }
}

/* The prewarm with QUALITY_ANALYTIC and IN_VOLUMES batches (the fast unlit shader straight, added and multiplied, a lit
   particle): it makes the analytic pass (one view, two views) and the batches' _volumes variants, so that the first
   frames make nothing of them. */
static void check_prewarm_in(SmokeWindow *with, SmokeWindow *without, FieldTexture *with_field,
    FieldTexture *without_field) {
    SmokeWindow *windows[2] = {with, without};
    FieldTexture *fields[2] = {with_field, without_field};
    const ShaderSet *set = &shaders;
    for (uint32_t which = 0u; which < 2u; ++which) {
        SmokeWindow *smoke = windows[which];
        InScene scene;
        in_scene_create(smoke, &scene);
        GridCase grid;
        grid_case(&grid, fields[which], NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, false);
        set_volumes(smoke, &grid.volumes);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke->window, 1u);
        Params params = params_default();
        params.extra_batches = scene.batches;
        params.extra_instances = &scene.instances[0][0];
        params.extra_count = IN_QUADS;
        const BTBHGPUSceneLighting lighting = lighting_of(&params);
        const BTBHGPUScenePost post = post_plain(BTBH_GPU_SCENE_UPSCALE_LINEAR);
        BTBHGPUSceneGeometryBatch batches[1u + IN_QUADS];
        batches[0] = mesh_batch(smoke->ground, 0u);
        for (uint32_t index = 0u; index < IN_QUADS; ++index) {
            batches[1u + index] = scene.batches[index];
            batches[1u + index].first_instance = 2u + index;
        }
        BTBHGPUSceneReport report;
        if (which == 0u) {
            BTBHGPUResult prewarmed = btbh_gpu_window_scene_prewarm(smoke->window, set->paths[0], set->paths[1],
                set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7],
                set->paths[8], set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, &lighting, &post,
                batches, 1u + IN_QUADS, &report);
            if (prewarmed != BTBH_GPU_OK) {
                fprintf(stderr, "prewarm: %s\n", report.message);
            }
            assert(prewarmed == BTBH_GPU_OK);
            BTBHGPUSceneView views[2];
            memset(views, 0, sizeof(views));
            const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
            for (uint32_t index = 0u; index < 2u; ++index) {
                memcpy(views[index].view_projection, camera.view_projection, sizeof(camera.view_projection));
                memcpy(views[index].right, camera.right, sizeof(camera.right));
                memcpy(views[index].up, camera.up, sizeof(camera.up));
                memcpy(views[index].position, camera.position, sizeof(camera.position));
                views[index].clip[0] = index == 0u ? -1.0f : 1.0f;
                views[index].clip[2] = (index == 0u ? 0.5f : -0.5f) * (float)WIDTH;
            }
            prewarmed = btbh_gpu_window_scene_prewarm_views(smoke->window, set->paths[0], set->paths[1],
                set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7],
                set->paths[8], set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, views, 2u,
                &lighting, &post, batches, 1u + IN_QUADS, &report);
            if (prewarmed != BTBH_GPU_OK) {
                fprintf(stderr, "prewarm views: %s\n", report.message);
            }
            assert(prewarmed == BTBH_GPU_OK);
        }
        uint32_t covered = 0u;
        (void)volume_entries(smoke->window, &covered, false);
        uint8_t *frame = frame_pixels(smoke, &params, &report);
        free(frame);
        params.split = true;
        params.view1_offset = 2.0f;
        frame = frame_pixels(smoke, &params, &report);
        free(frame);
        const uint32_t made = volume_entries(smoke->window, &covered, which == 1u);
        printf("prewarm %s the volumes (ANALYTIC, IN_VOLUMES batches): the first frames (one view, two views) made %u "
               "things of the volumes' (%u a prewarm makes)\n", which == 0u ? "with" : "without", made, covered);
        if (which == 0u) {
            assert(made == 0u);
        } else {
            assert(made >= 4u && covered == made);
        }
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke->window, 0u);
        set_volumes(smoke, NULL);
        in_scene_destroy(&scene);
    }
}

/* ---- 0.19.1: empty frames (btbh_gpu.h, btbh_gpu_window_scene_set_volumes) ---- */

static SmokeWindow open_window(BTBHGPUDevice *device, const char *title);
static void close_window(SmokeWindow *smoke);

/* A setting with nothing that shows: the quality, near and far alone. */
static BTBHGPUSceneVolumes empty_setting(uint8_t quality) {
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    volumes.quality = quality;
    volumes.near_distance = 2.0f;
    volumes.far_distance = 24.0f;
    volumes.slice_curve = 0.5f;
    volumes.reactive_scale = 0.6f;
    return volumes;
}

/* The longest CPU encode an empty frame reported. */
static double empty_encode_worst = 0.0;

/* The last frame was an empty one: its report says so (EMPTY, nothing drawn, every volume culled, no history reset, the
   encode about 0) and it encoded no volume pass. */
static void expect_empty(SmokeWindow *smoke, uint32_t volume_count, const char *what) {
    BTBHGPUSceneVolumeReport r;
    assert(btbh_gpu_window_scene_volume_report(smoke->window, &r) == BTBH_GPU_OK);
    const uint32_t passes = btbh_gpu_window_scene_volume_passes(smoke->window);
    if (r.fallback_reason != BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY || r.quality != BTBH_GPU_SCENE_VOLUME_QUALITY_OFF ||
        r.view_count != 0u || r.grid_width != 0u || r.grid_height != 0u || r.grid_depth != 0u ||
        r.volumes_drawn != 0u || r.volumes_culled != volume_count || r.history_reset != 0u || passes != 0u ||
        !(r.cpu_encode_milliseconds >= 0.0 && r.cpu_encode_milliseconds < 0.25)) {
        fprintf(stderr, "%s: not an empty frame (fallback %u, quality %u, views %u, grid %u, drawn %u, culled %u, "
            "history_reset %u, passes %u, encode %.4f ms)\n", what, r.fallback_reason, r.quality, r.view_count,
            r.grid_width, r.volumes_drawn, r.volumes_culled, r.history_reset, passes, r.cpu_encode_milliseconds);
        assert(false);
    }
    if (r.cpu_encode_milliseconds > empty_encode_worst) {
        empty_encode_worst = r.cpu_encode_milliseconds;
    }
}

/* The last frame drew its volumes at `quality` in `views` views: the froxel and integrate passes a view and the apply
   (a grid), or the analytic pass. */
static void expect_drawn(SmokeWindow *smoke, uint8_t quality, uint32_t views, const char *what) {
    BTBHGPUSceneVolumeReport r;
    assert(btbh_gpu_window_scene_volume_report(smoke->window, &r) == BTBH_GPU_OK);
    const uint32_t passes = btbh_gpu_window_scene_volume_passes(smoke->window);
    const uint32_t expected = quality >= BTBH_GPU_SCENE_VOLUME_QUALITY_LOW ? 2u * views + 1u : 1u;
    if (r.fallback_reason != BTBH_GPU_SCENE_VOLUME_FALLBACK_NONE || r.quality != quality || r.view_count != views ||
        passes != expected) {
        fprintf(stderr, "%s: not drawn (fallback %u, quality %u, views %u, passes %u, %u expected)\n", what,
            r.fallback_reason, r.quality, r.view_count, passes, expected);
        assert(false);
    }
}

/* An empty setting at every quality, one view, with IN_VOLUMES quads (lit particles and the fast unlit shader straight,
   added and multiplied) and split: each frame is the frame without volumes to the byte, said so, with no pass. Then
   what counts: local volumes all outside the grid (and a CLEARS one inside it, a field with a texture but no density,
   global emission without density) are empty; height fog alone, global fog alone, a textureless field (a slab) or a
   volume in view are not; at ANALYTIC a volume in view, or a field that isn't ALONG_VIEW, is empty, an ALONG_VIEW
   field is not. */
static void check_empty(SmokeWindow *smoke, FieldTexture *current) {
    InScene scene;
    in_scene_create(smoke, &scene);
    Params plain = params_default();
    Params with = params_default();
    with.extra_batches = scene.batches;
    with.extra_instances = &scene.instances[0][0];
    with.extra_count = IN_QUADS;
    Params split = params_default();
    split.split = true;
    split.view1_offset = 3.0f;
    split.extra_batches = scene.batches;
    split.extra_instances = &scene.instances[0][0];
    split.extra_count = IN_QUADS;
    BTBHGPUSceneReport report;
    set_volumes(smoke, NULL);
    uint8_t *off_plain = frame_pixels(smoke, &plain, &report);
    uint8_t *off_with = frame_pixels(smoke, &with, &report);
    uint8_t *off_split = frame_pixels(smoke, &split, &report);
    static const uint8_t qualities[4] = {
        BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH,
        BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC,
    };
    static const char *const quality_names[4] = {"LOW", "MEDIUM", "HIGH", "ANALYTIC"};
    for (uint32_t index = 0u; index < 4u; ++index) {
        const BTBHGPUSceneVolumes empty = empty_setting(qualities[index]);
        set_volumes(smoke, &empty);
        char what[64];
        uint8_t *frame = frame_pixels(smoke, &plain, &report);
        (void)snprintf(what, sizeof(what), "empty %s", quality_names[index]);
        assert(differing_pixels(off_plain, frame) == 0u);
        expect_empty(smoke, 0u, what);
        free(frame);
        frame = frame_pixels(smoke, &with, &report);
        (void)snprintf(what, sizeof(what), "empty %s, IN_VOLUMES quads", quality_names[index]);
        assert(differing_pixels(off_with, frame) == 0u);
        expect_empty(smoke, 0u, what);
        free(frame);
        frame = frame_pixels(smoke, &split, &report);
        (void)snprintf(what, sizeof(what), "empty %s, split, IN_VOLUMES quads", quality_names[index]);
        assert(differing_pixels(off_split, frame) == 0u);
        expect_empty(smoke, 0u, what);
        free(frame);
    }
    /* All the volumes outside every grid, a CLEARS one inside it, a field with a texture and no density, emission
       without density: nothing shows. */
    BTBHGPUSceneVolume list[3];
    list[0] = volume_of(BTBH_GPU_SCENE_VOLUME_ELLIPSOID, 40.0f, 1.0f, 40.0f, 1.0f);
    list[1] = volume_of(BTBH_GPU_SCENE_VOLUME_GAUSSIAN, -30.0f, 1.0f, 2.0f, 1.0f);
    list[1].emission[0] = 3.0f;
    list[2] = volume_of(BTBH_GPU_SCENE_VOLUME_ELLIPSOID, 0.5f, 0.5f, -2.0f, 1.3f);
    list[2].flags = BTBH_GPU_SCENE_VOLUME_CLEARS;
    list[2].density = 0.0f;
    BTBHGPUSceneVolumes culled = empty_setting(BTBH_GPU_SCENE_VOLUME_QUALITY_LOW);
    culled.volumes = list;
    culled.volume_count = 3u;
    culled.global_emission[0] = 0.5f;
    culled.fields[0].texture = current->texture;
    culled.fields[0].world_rect[0] = -8.0f;
    culled.fields[0].world_rect[1] = -12.0f;
    culled.fields[0].world_rect[2] = 8.0f;
    culled.fields[0].world_rect[3] = 4.0f;
    culled.fields[0].bottom = -1.0f;
    culled.fields[0].top = 2.0f;
    culled.fields[0].emission[1] = 0.5f;
    culled.fields[0].channel = 3u;
    set_volumes(smoke, &culled);
    uint8_t *frame = frame_pixels(smoke, &with, &report);
    assert(differing_pixels(off_with, frame) == 0u);
    expect_empty(smoke, 3u, "volumes culled, a clearing, a field without density, emission");
    free(frame);
    frame = frame_pixels(smoke, &split, &report);
    assert(differing_pixels(off_split, frame) == 0u);
    expect_empty(smoke, 3u, "volumes culled (split)");
    free(frame);
    /* Views with no slices (near from the camera, 0.1, past a far of 0.05) and only local volumes: empty too. */
    BTBHGPUSceneVolumes sliceless = culled;
    sliceless.near_distance = 0.0f;
    sliceless.far_distance = 0.05f;
    list[0].center[0] = -1.0f;
    list[0].center[2] = -3.0f;
    set_volumes(smoke, &sliceless);
    frame = frame_pixels(smoke, &with, &report);
    assert(differing_pixels(off_with, frame) == 0u);
    expect_empty(smoke, 3u, "a volume in view, but no view with slices");
    free(frame);
    list[0].center[0] = 40.0f;
    list[0].center[2] = 40.0f;
    /* Each of these shows: the frame draws and differs from the frame without volumes. */
    for (uint32_t which = 0u; which < 5u; ++which) {
        BTBHGPUSceneVolumes shown = culled;
        const char *what = "";
        uint8_t quality = BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
        if (which == 0u) {
            what = "height fog alone";
            shown.volume_count = 0u;
            shown.height_density = 0.15f;
            shown.height_base = 0.5f;
            shown.height_falloff = 1.2f;
        } else if (which == 1u) {
            what = "global fog alone";
            shown.volume_count = 0u;
            shown.global_density = 0.05f;
        } else if (which == 2u) {
            what = "a slab (a field without a texture)";
            shown.fields[0].texture = NULL;
            shown.fields[0].density = 0.3f;
        } else if (which == 3u) {
            what = "a volume in view";
            list[0].center[0] = -1.0f;
            list[0].center[2] = -3.0f;
        } else {
            what = "an ALONG_VIEW field at ANALYTIC";
            quality = BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
            shown.quality = quality;
            shown.fields[0].density = 0.4f;
            shown.fields[0].flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW;
        }
        set_volumes(smoke, &shown);
        frame = frame_pixels(smoke, &plain, &report);
        const uint32_t differ = differing_pixels(off_plain, frame);
        if (differ < 100u) {
            fprintf(stderr, "%s: %u pixels differ from the frame without volumes\n", what, differ);
            assert(false);
        }
        expect_drawn(smoke, quality, 1u, what);
        free(frame);
    }
    /* At ANALYTIC a local volume in view (list[0], moved in above) and a field that isn't ALONG_VIEW show nothing. */
    BTBHGPUSceneVolumes analytic = culled;
    analytic.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
    analytic.fields[0].density = 0.4f;
    set_volumes(smoke, &analytic);
    frame = frame_pixels(smoke, &with, &report);
    assert(differing_pixels(off_with, frame) == 0u);
    expect_empty(smoke, 3u, "ANALYTIC: a volume in view, a field not along the view");
    free(frame);
    set_volumes(smoke, NULL);
    free(off_plain);
    free(off_with);
    free(off_split);
    in_scene_destroy(&scene);
    printf("empty: LOW, MEDIUM, HIGH and ANALYTIC with nothing that shows (one view, IN_VOLUMES quads, split), volumes "
           "outside the grids with a clearing, and ANALYTIC's volume and field off the view are the frame without "
           "volumes to the byte, reported EMPTY with no pass (encode at most %.4f ms); height fog, global fog, a slab, "
           "a volume in view and ANALYTIC's along-view field draw\n", empty_encode_worst);
}

/* The lazy creation log's entries of what a prewarm can make (shaders, pipelines, samplers, textures, buffers; not the
   slow calls), and of those the ones a prewarm covers; with print, each one. */
static uint32_t made_entries(BTBHGPUWindow *window, uint32_t *covered, bool print) {
    BTBHGPULazyCreationEntry entries[64];
    uint32_t found = 0u;
    *covered = 0u;
    for (;;) {
        uint32_t count = 0u;
        assert(btbh_gpu_window_lazy_creation_report(window, entries, 64u, &count) == BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            if (entries[index].kind == BTBH_GPU_LAZY_CREATION_SLOW_CALL) {
                continue;
            }
            found += 1u;
            *covered += entries[index].prewarm_covers != 0u ? 1u : 0u;
            if (print) {
                printf("  made: %s%s\n", entries[index].name, entries[index].prewarm_covers != 0u ? "" :
                    " (no prewarm makes it)");
            }
        }
        if (count < 64u) {
            break;
        }
    }
    return found;
}

/* On fresh windows, with IN_VOLUMES quads and a camera that moves every frame: after a prewarm with a setting that
   draws (LOW, the grid case), frames that go empty, drawn, empty, drawn, drawn, empty make nothing a prewarm covers
   (and after the first, which may grow the instance buffers, nothing at all); the window's first drawn frame starts its
   history afresh (the froxel pass reads no history), and the drawn frames after it keep it, across the empty one too.
   After a prewarm with an empty setting of the same quality, the first drawn frame makes nothing either. */
static void check_empty_toggle(BTBHGPUDevice *device) {
    const ShaderSet *set = &shaders;
    for (uint32_t which = 0u; which < 2u; ++which) {
        SmokeWindow smoke = open_window(device, which == 0u ? "BTBH volumes smoke (empty toggle)" :
            "BTBH volumes smoke (empty prewarm)");
        FieldTexture field;
        field_create(&smoke, &field, 40.0f, 44.0f, 14.0f);
        InScene scene;
        in_scene_create(&smoke, &scene);
        GridCase grid;
        grid_case(&grid, &field, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, false);
        const BTBHGPUSceneVolumes empty = empty_setting(BTBH_GPU_SCENE_VOLUME_QUALITY_LOW);
        set_volumes(&smoke, which == 0u ? &grid.volumes : &empty);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        Params params = params_default();
        params.local_lights = true;
        params.extra_batches = scene.batches;
        params.extra_instances = &scene.instances[0][0];
        params.extra_count = IN_QUADS;
        const BTBHGPUSceneLighting lighting = lighting_of(&params);
        const BTBHGPUScenePost post = post_plain(BTBH_GPU_SCENE_UPSCALE_LINEAR);
        BTBHGPUSceneGeometryBatch batches[1u + IN_QUADS];
        batches[0] = mesh_batch(smoke.ground, 0u);
        for (uint32_t index = 0u; index < IN_QUADS; ++index) {
            batches[1u + index] = scene.batches[index];
            batches[1u + index].first_instance = 2u + index;
        }
        BTBHGPUSceneReport report;
        const BTBHGPUResult prewarmed = btbh_gpu_window_scene_prewarm(smoke.window, set->paths[0], set->paths[1],
            set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8],
            set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, &lighting, &post, batches,
            1u + IN_QUADS, &report);
        if (prewarmed != BTBH_GPU_OK) {
            fprintf(stderr, "prewarm: %s\n", report.message);
        }
        assert(prewarmed == BTBH_GPU_OK);
        uint32_t covered = 0u;
        (void)made_entries(smoke.window, &covered, false);
        static const bool toggle[6] = {false, true, false, true, true, false};
        static const bool after_empty_prewarm[2] = {false, true};
        const bool *drawn = which == 0u ? toggle : after_empty_prewarm;
        const uint32_t steps = which == 0u ? 6u : 2u;
        uint32_t made_later = 0u;
        uint32_t covered_all = 0u;
        bool drawn_before = false;
        for (uint32_t step = 0u; step < steps; ++step) {
            set_volumes(&smoke, drawn[step] ? &grid.volumes : &empty);
            camera_eye_z_shift = 0.2f * (float)step;
            uint8_t *frame = frame_pixels(&smoke, &params, &report);
            free(frame);
            char what[64];
            (void)snprintf(what, sizeof(what), "%s, frame %u", which == 0u ? "toggle" : "empty prewarm", step);
            if (drawn[step]) {
                expect_drawn(&smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, 1u, what);
                /* (Since the review: an empty stretch keeps the history, so only the window's first drawn frame
                   starts afresh.) */
                const bool fresh = !drawn_before;
                drawn_before = true;
                BTBHGPUSceneVolumeReport r;
                assert(btbh_gpu_window_scene_volume_report(smoke.window, &r) == BTBH_GPU_OK);
                const BTBHVolumeFroxelUniforms *u = NULL;
                const BTBHVolumeIntegrateUniforms *integrate = NULL;
                const BTBHVolumeApplyUniforms *apply = NULL;
                const BTBHVolumeAnalyticUniforms *analytic = NULL;
                const BTBHVolumeRecord *records = NULL;
                btbh_gpu_window_scene_volume_blocks(smoke.window, 0u, &u, &integrate, &apply, &analytic, &records);
                if (r.history_reset != (fresh ? 1u : 0u) || u->camera_position[3] != (fresh ? 0.0f : 1.0f)) {
                    fprintf(stderr, "%s: history_reset %u, history read %.0f (fresh %d)\n", what, r.history_reset,
                        (double)u->camera_position[3], fresh ? 1 : 0);
                    assert(false);
                }
            } else {
                expect_empty(&smoke, 0u, what);
            }
            uint32_t step_covered = 0u;
            const uint32_t made = made_entries(smoke.window, &step_covered, true);
            covered_all += step_covered;
            made_later += step > 0u ? made : 0u;
        }
        printf("empty %s: frames %s made %u things a prewarm covers, %u things at all after the first\n",
            which == 0u ? "toggle after a prewarm that draws" : "prewarm, then a frame that draws",
            which == 0u ? "empty, drawn, empty, drawn, drawn, empty" : "empty, drawn", covered_all, made_later);
        assert(covered_all == 0u && made_later == 0u);
        camera_eye_z_shift = 0.0f;
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
        set_volumes(&smoke, NULL);
        in_scene_destroy(&scene);
        btbh_gpu_texture_destroy(field.texture);
        close_window(&smoke);
    }
}

/* ---- 0.19.1: the grids written without cycling ---- */

#define B2B_FRAMES 6u

/* Two fresh windows, each prewarmed, draw the same 6 frames of a moving camera with the grid's history (HIGH, the
   case's media and volumes, the IN_VOLUMES quads): one waits for every frame, the other submits all 6 back to back and
   reads them at the end, so its frames are in flight together and each frame's grid writes follow the last frame's
   reads only by SDL's ordering (nothing is written with cycle true any more). Every frame is the same to the byte, and
   after the prewarm the back-to-back window makes nothing. (What SDL itself allocates can't be seen through its API;
   the bench's BTBH_VOLUMES_BENCH_FIRST measures it.) */
static void check_back_to_back(BTBHGPUDevice *device) {
    const ShaderSet *set = &shaders;
    uint8_t *pixels[2][B2B_FRAMES];
    uint32_t made_after_prewarm = 0u;
    for (uint32_t which = 0u; which < 2u; ++which) {
        SmokeWindow smoke = open_window(device, which == 0u ? "BTBH volumes smoke (frames waited)" :
            "BTBH volumes smoke (frames back to back)");
        InScene scene;
        in_scene_create(&smoke, &scene);
        GridCase grid;
        grid_case(&grid, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH, false);
        grid.volumes.fields[0].density = 0.0f;
        set_volumes(&smoke, &grid.volumes);
        BTBHGPUTexture *targets[B2B_FRAMES];
        for (uint32_t frame = 0u; frame < B2B_FRAMES; ++frame) {
            BTBHGPUTextureReport texture_report;
            targets[frame] = btbh_gpu_window_render_target_create(smoke.window, WIDTH, HEIGHT,
                BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
            assert(targets[frame] != NULL);
        }
        Params params = params_default();
        params.local_lights = true;
        params.extra_batches = scene.batches;
        params.extra_instances = &scene.instances[0][0];
        params.extra_count = IN_QUADS;
        const BTBHGPUSceneLighting lighting = lighting_of(&params);
        const BTBHGPUScenePost post = post_plain(BTBH_GPU_SCENE_UPSCALE_LINEAR);
        BTBHGPUSceneGeometryBatch batches[1u + IN_QUADS];
        batches[0] = mesh_batch(smoke.ground, 0u);
        for (uint32_t index = 0u; index < IN_QUADS; ++index) {
            batches[1u + index] = scene.batches[index];
            batches[1u + index].first_instance = 2u + index;
        }
        BTBHGPUSceneReport report;
        assert(btbh_gpu_window_scene_prewarm(smoke.window, set->paths[0], set->paths[1], set->paths[2],
            set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
            set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, &lighting, &post, batches, 1u + IN_QUADS, &report) ==
            BTBH_GPU_OK);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        uint32_t covered = 0u;
        (void)made_entries(smoke.window, &covered, false);
        for (uint32_t frame = 0u; frame < B2B_FRAMES; ++frame) {
            camera_eye_z_shift = 0.3f * (float)frame;
            assert(present(&smoke, &params, &report) == BTBH_GPU_OK);
            BTBHGPUTextureReport copied;
            assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, targets[frame], &copied) == BTBH_GPU_OK);
            if (which == 0u) {
                pixels[0][frame] = read_gpu_texture(smoke.window, targets[frame]->texture, WIDTH, HEIGHT, 1u, 4u);
            }
            if (which == 1u && frame == 0u) {
                /* (The first frame may grow the instance buffers, which no prewarm makes.) */
                (void)made_entries(smoke.window, &covered, false);
            }
        }
        if (which == 1u) {
            made_after_prewarm = made_entries(smoke.window, &covered, true);
            for (uint32_t frame = 0u; frame < B2B_FRAMES; ++frame) {
                pixels[1][frame] = read_gpu_texture(smoke.window, targets[frame]->texture, WIDTH, HEIGHT, 1u, 4u);
            }
        }
        BTBHGPUSceneVolumeReport volume_report;
        assert(btbh_gpu_window_scene_volume_report(smoke.window, &volume_report) == BTBH_GPU_OK);
        assert(volume_report.quality == BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH && volume_report.history_reset == 0u);
        camera_eye_z_shift = 0.0f;
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
        set_volumes(&smoke, NULL);
        for (uint32_t frame = 0u; frame < B2B_FRAMES; ++frame) {
            btbh_gpu_texture_destroy(targets[frame]);
        }
        in_scene_destroy(&scene);
        close_window(&smoke);
    }
    uint32_t differ = 0u;
    for (uint32_t frame = 0u; frame < B2B_FRAMES; ++frame) {
        differ += differing_pixels(pixels[0][frame], pixels[1][frame]);
        free(pixels[0][frame]);
        free(pixels[1][frame]);
    }
    printf("back to back: 6 frames of a moving camera with the grid's history (HIGH, IN_VOLUMES quads) in flight "
           "together are the frames waited on one by one, %u pixels differing; frames 2-6 after the prewarm made %u "
           "things\n", differ, made_after_prewarm);
    assert(differ == 0u && made_after_prewarm == 0u);
}

/* ---- 0.19.1 (the review's): the history over empty frames ---- */

/* One drawn-or-empty frame of the history case; returns its HDR picture when keep is set. */
static float *history_frame(SmokeWindow *smoke, const BTBHGPUSceneVolumes *setting, bool reset, bool keep) {
    Params params = params_default();
    params.plate = true;
    params.reset = reset;
    set_volumes(smoke, setting);
    BTBHGPUSceneReport report;
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    free(frame);
    return keep ? read_hdr(smoke) : NULL;
}

/* drawn frames, then empties, then one drawn frame (its history reset with reset_last): that frame's picture and its
   report's history_reset. */
static float *history_sequence(SmokeWindow *smoke, const BTBHGPUSceneVolumes *shown, const BTBHGPUSceneVolumes *empty,
    uint32_t drawn, uint32_t empties, bool reset_last, uint32_t *history_reset) {
    for (uint32_t frame = 0u; frame < drawn; ++frame) {
        (void)history_frame(smoke, shown, false, false);
    }
    for (uint32_t frame = 0u; frame < empties; ++frame) {
        (void)history_frame(smoke, empty, false, false);
    }
    float *picture = history_frame(smoke, shown, reset_last, true);
    BTBHGPUSceneVolumeReport r;
    assert(btbh_gpu_window_scene_volume_report(smoke->window, &r) == BTBH_GPU_OK);
    *history_reset = r.history_reset;
    return picture;
}

/* The mean and the largest difference of two HDR pictures' colour channels. */
static double mean_difference(const float *a, const float *b, double *largest) {
    double sum = 0.0;
    *largest = 0.0;
    for (size_t index = 0u; index < (size_t)WIDTH * HEIGHT * 4u; index += 4u) {
        for (size_t channel = 0u; channel < 3u; ++channel) {
            const double difference = fabs((double)a[index + channel] - (double)b[index + channel]);
            sum += difference;
            *largest = difference > *largest ? difference : *largest;
        }
    }
    return sum / ((double)WIDTH * HEIGHT * 3.0);
}

/* The sun straight down through the plate onto a box of local volume (no global medium, so moving the box out of every
   grid empties the frame): the plate's shadow edges cross the box, so its god rays are what the history settles. Two
   fresh windows draw the same frames: 16 drawn, 10 empty, 1 drawn. On one the empty frames skip their passes and keep
   the history; the other runs 0.19.0's path (BTBH_DEBUG_VOLUMES_NO_EMPTY_SKIP=1: the empty frames run the grid, its
   visibility history converging on). Their last frames differ far less than the same frame with its history reset
   (the 0.19.1 branch before the review) differs from 0.19.0's. Then the cap: 60 empty frames keep the history, 61
   drop it, and a cut on an empty frame drops it. */
static void check_empty_history(BTBHGPUDevice *device) {
    BTBHGPUSceneVolume box = volume_of(BTBH_GPU_SCENE_VOLUME_BOX, 0.0f, 1.6f, -3.5f, 1.0f);
    box.axis_x[0] = 3.0f;
    box.axis_y[1] = 1.4f;
    box.axis_z[2] = 2.6f;
    box.density = 0.5f;
    box.edge_softness = 0.2f;
    box.albedo[0] = 0.9f;
    box.albedo[1] = 0.9f;
    box.albedo[2] = 0.9f;
    BTBHGPUSceneVolume away = box;
    away.center[0] = 40.0f;
    away.center[2] = 40.0f;
    BTBHGPUSceneVolumes shown = empty_setting(BTBH_GPU_SCENE_VOLUME_QUALITY_LOW);
    shown.volume_count = 1u;
    shown.volumes = &box;
    BTBHGPUSceneVolumes empty = shown;
    empty.volumes = &away;
    SmokeWindow kept = open_window(device, "BTBH volumes smoke (history kept)");
    SmokeWindow path = open_window(device, "BTBH volumes smoke (0.19.0's path)");
    /* The window that keeps the history decides with the skip on (its first frame asks once)... */
    uint32_t kept_reset = 0u;
    float *kept_picture = history_sequence(&kept, &shown, &empty, 16u, 10u, false, &kept_reset);
    expect_drawn(&kept, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, 1u, "history kept, the last frame");
    /* ... and the other with it off. */
    (void)SDL_setenv_unsafe("BTBH_DEBUG_VOLUMES_NO_EMPTY_SKIP", "1", 1);
    (void)history_frame(&path, &shown, false, false);
    (void)SDL_unsetenv_unsafe("BTBH_DEBUG_VOLUMES_NO_EMPTY_SKIP");
    (void)history_frame(&path, &empty, false, false);
    expect_drawn(&path, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, 1u, "0.19.0's path, an empty frame");
    uint32_t path_reset = 0u;
    float *path_picture = history_sequence(&path, &shown, &empty, 15u, 9u, false, &path_reset);
    /* The same again, the kept window's last frame with its history reset. */
    uint32_t reset_reset = 0u;
    float *reset_picture = history_sequence(&kept, &shown, &empty, 16u, 10u, true, &reset_reset);
    uint32_t path_reset_2 = 0u;
    float *path_picture_2 = history_sequence(&path, &shown, &empty, 16u, 10u, false, &path_reset_2);
    double kept_largest = 0.0;
    double reset_largest = 0.0;
    const double kept_difference = mean_difference(kept_picture, path_picture, &kept_largest);
    const double reset_difference = mean_difference(reset_picture, path_picture_2, &reset_largest);
    printf("history over 10 empty frames: kept (history_reset %u) against 0.19.0's path (%u), mean difference %.6f "
           "(largest %.4f); reset (%u) against 0.19.0's path (%u), %.6f (largest %.4f)\n", kept_reset, path_reset,
        kept_difference, kept_largest, reset_reset, path_reset_2, reset_difference, reset_largest);
    assert(kept_reset == 0u && path_reset == 0u && reset_reset == 1u && path_reset_2 == 0u);
    assert(reset_difference > 1.0e-4 && kept_difference < 0.5 * reset_difference && kept_largest < 0.5 * reset_largest);
    free(kept_picture);
    free(path_picture);
    free(reset_picture);
    free(path_picture_2);
    /* The cap: 60 empty frames keep it, 61 drop it; a cut on an empty frame drops it. */
    const uint32_t stretches[2] = {BTBH_GPU_SCENE_VOLUME_EMPTY_HISTORY_FRAMES_SMOKE,
        BTBH_GPU_SCENE_VOLUME_EMPTY_HISTORY_FRAMES_SMOKE + 1u};
    for (uint32_t which = 0u; which < 3u; ++which) {
        (void)history_frame(&kept, &shown, false, false);
        const uint32_t empties = which < 2u ? stretches[which] : 1u;
        for (uint32_t frame = 0u; frame < empties; ++frame) {
            (void)history_frame(&kept, &empty, which == 2u, false);
        }
        (void)history_frame(&kept, &shown, false, false);
        BTBHGPUSceneVolumeReport r;
        assert(btbh_gpu_window_scene_volume_report(kept.window, &r) == BTBH_GPU_OK);
        const BTBHVolumeFroxelUniforms *u = NULL;
        const BTBHVolumeIntegrateUniforms *integrate = NULL;
        const BTBHVolumeApplyUniforms *apply = NULL;
        const BTBHVolumeAnalyticUniforms *analytic = NULL;
        const BTBHVolumeRecord *records = NULL;
        btbh_gpu_window_scene_volume_blocks(kept.window, 0u, &u, &integrate, &apply, &analytic, &records);
        const uint32_t expected = which == 0u ? 0u : 1u;
        if (r.history_reset != expected || u->camera_position[3] != (expected != 0u ? 0.0f : 1.0f)) {
            fprintf(stderr, "history cap case %u: history_reset %u, history read %.0f\n", which, r.history_reset,
                (double)u->camera_position[3]);
            assert(false);
        }
    }
    printf("history cap: %u empty frames keep it, %u drop it, a cut on an empty frame drops it\n",
        BTBH_GPU_SCENE_VOLUME_EMPTY_HISTORY_FRAMES_SMOKE, BTBH_GPU_SCENE_VOLUME_EMPTY_HISTORY_FRAMES_SMOKE + 1u);
    set_volumes(&kept, NULL);
    set_volumes(&path, NULL);
    close_window(&kept);
    close_window(&path);
}

/* ---- 0.19.1: Be The Bullet Hell v2's asks ---- */

/* The global medium's start and ramp (global_start 64, global_ramp 51 of 255: from 6.0 to 10.8 deep of far 24): the
   grid's froxels and its picture at LOW, the analytic tier's picture, and the IN_VOLUMES quads at LOW and ANALYTIC,
   against the CPU reference (which takes them from the packed blocks); the near ground clears of the global fog. */
static void check_asks_start(SmokeWindow *smoke, FieldTexture *current, FieldTexture *previous) {
    Params params = params_default();
    params.local_lights = true;
    BTBHGPUSceneReport report;
    set_volumes(smoke, NULL);
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    float *opaque = read_hdr(smoke);
    free(frame);
    GridCase grid;
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &grid.volumes);
    frame = frame_pixels(smoke, &params, &report);
    float *without = read_hdr(smoke);
    free(frame);
    case_global_start = 64u;
    case_global_ramp = 51u;
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &grid.volumes);
    frame = frame_pixels(smoke, &params, &report);
    float *picture = read_hdr(smoke);
    free(frame);
    const BTBHVolumeFroxelUniforms *u = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *records = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &u, &integrate, &apply, &analytic, &records);
    assert(fabsf(u->height[3] - 24.0f * 64.0f / 255.0f) < 1.0e-5f &&
        fabsf(u->scales[3] - 24.0f * 51.0f / 255.0f) < 1.0e-5f);
    FieldContext fields;
    memset(&fields, 0, sizeof(fields));
    fields.textures[0][0] = current;
    fields.textures[0][1] = previous;
    Grid read = check_grid(smoke, 0u, &fields, sun_clear, "start and ramp, grid (LOW)");
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    check_apply(smoke, opaque, picture, &read, &camera, 0u, 0u, WIDTH, &fields, "start and ramp, apply (LOW)");
    free_grid(&read);
    /* The bottom rows (the near ground, under the start) are clearer than without it. */
    double clearer = 0.0;
    double before = 0.0;
    for (uint32_t y = HEIGHT - 20u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            const size_t at = ((size_t)y * WIDTH + x) * 4u;
            clearer += fabs((double)picture[at + 1u] - (double)opaque[at + 1u]);
            before += fabs((double)without[at + 1u] - (double)opaque[at + 1u]);
        }
    }
    assert(clearer < 0.9 * before);
    free(picture);
    free(without);
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, true);
    set_volumes(smoke, &grid.volumes);
    frame = frame_pixels(smoke, &params, &report);
    picture = read_hdr(smoke);
    free(frame);
    btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &u, &integrate, &apply, &analytic, &records);
    assert(analytic->depth[2] > 6.0f && analytic->depth[3] > 4.7f);
    check_apply(smoke, opaque, picture, NULL, &camera, 0u, 0u, WIDTH, &fields, "start and ramp, analytic");
    free(picture);
    free(opaque);
    InScene scene;
    in_scene_create(smoke, &scene);
    check_in_quality(smoke, &scene, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW,
        "start and ramp, in volumes (LOW)");
    check_in_quality(smoke, &scene, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC,
        "start and ramp, in volumes (ANALYTIC)");
    in_scene_destroy(&scene);
    case_global_start = 0u;
    case_global_ramp = 0u;
    set_volumes(smoke, NULL);
    printf("start and ramp: the near ground clearer (%.1f %% of the fog without them), grid, picture, analytic and "
           "IN_VOLUMES quads against the reference\n", 100.0 * clearer / before);
}

/* The fog of war by height against sheets: v2's field (unlit and black, so T is the picture over the opaque one; bottom
   -1, top 4.6, h^1.5, 3 soft above, density 0.32, ALONG_VIEW at the ground), the fogged share (1 - T) per tenth of
   the screen, top down, against a stack of 2000 horizontal sheets of the same profile (each dy thick, density *
   profile * dy of optical depth from any ray crossing it; those the ray crosses from view depth near down to the
   ground). With BY_HEIGHT the field matches the sheets at ANALYTIC and LOW; by length it fogs the top more. */
static void by_height_shares(SmokeWindow *smoke, uint8_t quality, bool by_height, const float *opaque, double out[10]) {
    BTBHGPUSceneVolumes volumes = empty_setting(quality);
    volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL;
    volumes.near_distance = 0.5f;
    volumes.far_distance = 40.0f;
    BTBHGPUSceneVolumeField *fog = &volumes.fields[0];
    fog->bottom = -1.0f;
    fog->top = 4.6f;
    fog->top_softness = 3.0f;
    fog->density = 0.32f;
    fog->profile_exponent = 1.5f;
    fog->flags = (uint8_t)(BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT |
        (by_height ? BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT : 0u));
    set_volumes(smoke, &volumes);
    Params params = params_default();
    BTBHGPUSceneReport report;
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    float *picture = read_hdr(smoke);
    free(frame);
    for (uint32_t band = 0u; band < 10u; ++band) {
        double sum = 0.0;
        uint32_t count = 0u;
        for (uint32_t y = band * HEIGHT / 10u; y < (band + 1u) * HEIGHT / 10u; ++y) {
            for (uint32_t x = 0u; x < WIDTH; ++x) {
                const size_t at = ((size_t)y * WIDTH + x) * 4u;
                for (size_t channel = 0u; channel < 3u; ++channel) {
                    sum += 1.0 - (double)picture[at + channel] / (double)opaque[at + channel];
                    count += 1u;
                }
            }
        }
        out[band] = sum / (double)count;
    }
    free(picture);
}

static void check_asks_by_height(SmokeWindow *smoke) {
    Params params = params_default();
    BTBHGPUSceneReport report;
    set_volumes(smoke, NULL);
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    float *opaque = read_hdr(smoke);
    free(frame);
    /* The sheets: each pixel's ray from the camera, from view depth near (0.5) down to the ground (y 0). */
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    BTBHVolumeFieldUniforms profile;
    BTBHGPUSceneVolumeField fog;
    memset(&fog, 0, sizeof(fog));
    fog.bottom = -1.0f;
    fog.top = 4.6f;
    fog.top_softness = 3.0f;
    fog.density = 0.32f;
    fog.profile_exponent = 1.5f;
    btbh_volume_pack_field(&fog, &profile);
    double sheets[10];
    for (uint32_t band = 0u; band < 10u; ++band) {
        double sum = 0.0;
        uint32_t count = 0u;
        for (uint32_t y = band * HEIGHT / 10u; y < (band + 1u) * HEIGHT / 10u; ++y) {
            for (uint32_t x = 0u; x < WIDTH; x += 4u) {
                float point[3];
                float z = 0.0f;
                assert(ground_hit(&camera, (float)x + 0.5f, (float)y + 0.5f, point, &z));
                const float d[3] = {point[0] - camera.position[0], point[1] - camera.position[1],
                    point[2] - camera.position[2]};
                const float distance = sqrtf(btbh_volume_dot3(d, d));
                const float y_start = camera.position[1] + d[1] / distance * (0.5f * distance / z);
                double optical = 0.0;
                const uint32_t layers = 2000u;
                const float span = fog.top + fog.top_softness - fog.bottom;
                for (uint32_t layer = 0u; layer < layers; ++layer) {
                    const float h = fog.bottom + ((float)layer + 0.5f) * span / (float)layers;
                    if (h >= 0.0f && h <= y_start) {
                        optical += (double)(fog.density * btbh_volume_profile(&profile, h) * span / (float)layers);
                    }
                }
                sum += 1.0 - exp(-optical);
                count += 1u;
            }
        }
        sheets[band] = sum / (double)count;
    }
    double analytic[10];
    double grid[10];
    double by_length[10];
    by_height_shares(smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, true, opaque, analytic);
    by_height_shares(smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true, opaque, grid);
    by_height_shares(smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, false, opaque, by_length);
    printf("by height, fogged share per tenth of the screen, top down (sheets / ANALYTIC by height / LOW by height / "
           "ANALYTIC by length):");
    double worst_analytic = 0.0;
    double worst_grid = 0.0;
    for (uint32_t band = 0u; band < 10u; ++band) {
        printf(" %.3f/%.3f/%.3f/%.3f", sheets[band], analytic[band], grid[band], by_length[band]);
        worst_analytic = fmax(worst_analytic, fabs(analytic[band] - sheets[band]));
        worst_grid = fmax(worst_grid, fabs(grid[band] - sheets[band]));
    }
    printf("; worst %.4f (ANALYTIC), %.4f (LOW)\n", worst_analytic, worst_grid);
    assert(worst_analytic < 0.005 && worst_grid < 0.03);
    /* By length the top tenth (the flattest rays) fogs well past the sheets. */
    assert(by_length[0] > sheets[0] + 0.05);
    free(opaque);
    set_volumes(smoke, NULL);
}

/* The field's light scale: a lit field along the view with albedo 0.4 and light_scale_256 512 draws its albedo 0.8
   without one, to the byte; 256 draws as 0; 512 brightens; at LOW and ANALYTIC. */
static void check_asks_light_scale(SmokeWindow *smoke) {
    static const uint8_t qualities[2] = {BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC};
    Params params = params_default();
    BTBHGPUSceneReport report;
    for (uint32_t index = 0u; index < 2u; ++index) {
        BTBHGPUSceneVolumes volumes = empty_setting(qualities[index]);
        volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL;
        BTBHGPUSceneVolumeField *mist = &volumes.fields[0];
        mist->bottom = -1.0f;
        mist->top = 1.5f;
        mist->top_softness = 1.0f;
        mist->density = 0.3f;
        mist->albedo[0] = 0.4f;
        mist->albedo[1] = 0.4f;
        mist->albedo[2] = 0.4f;
        mist->flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW;
        set_volumes(smoke, &volumes);
        uint8_t *plain = frame_pixels(smoke, &params, &report);
        mist->light_scale_256 = 256u;
        set_volumes(smoke, &volumes);
        uint8_t *unit = frame_pixels(smoke, &params, &report);
        mist->light_scale_256 = 512u;
        set_volumes(smoke, &volumes);
        uint8_t *doubled = frame_pixels(smoke, &params, &report);
        mist->light_scale_256 = 0u;
        mist->albedo[0] = 0.8f;
        mist->albedo[1] = 0.8f;
        mist->albedo[2] = 0.8f;
        set_volumes(smoke, &volumes);
        uint8_t *albedo = frame_pixels(smoke, &params, &report);
        const uint32_t brighter = differing_pixels(plain, doubled);
        assert(differing_pixels(plain, unit) == 0u && differing_pixels(doubled, albedo) == 0u && brighter > 1000u);
        free(plain);
        free(unit);
        free(doubled);
        free(albedo);
    }
    set_volumes(smoke, NULL);
    printf("light scale: 512 draws the albedo doubled to the byte, 256 draws as 0, at LOW and ANALYTIC\n");
}

/* (The review of the asks) the light's limit: a lit slab with light_scale_256 65535 under sky_scale 1000 scatters
   about 77000 a unit of opacity, past half float's 65504, and under sky_scale 1e38 past float's range (the light itself
   infinite). The HDR picture stays finite at LOW and ANALYTIC, the slab near the limit. With
   BTBH_VOLUMES_SMOKE_REFERENCE_SHADERS a fresh window draws the same with the shaders before the limit and counts the
   values its picture holds that aren't finite (reported, not required: on the RTX 3070 Ti the 0.19.1 work was
   measured on, the stores to half float saturate, infinities included, so the old shaders' picture stays finite too;
   Vulkan doesn't promise it). The volumes test checks the CPU reference's limit. */
static uint32_t picture_not_finite(const float *values, float *largest) {
    uint32_t count = 0u;
    for (size_t index = 0u; index < (size_t)WIDTH * HEIGHT; ++index) {
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const float value = values[index * 4u + channel];
            if (!isfinite(value)) {
                count += 1u;
            } else if (value > *largest) {
                *largest = value;
            }
        }
    }
    return count;
}

static void check_asks_light_limit(BTBHGPUDevice *device, SmokeWindow *smoke) {
    static const uint8_t qualities[2] = {BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC};
    static const float sky_scales[2] = {1000.0f, 1.0e38f};
    const char *directory = SDL_getenv("BTBH_VOLUMES_SMOKE_REFERENCE_SHADERS");
    const bool with_reference = directory != NULL && directory[0] != '\0';
    ShaderSet reference;
    if (with_reference) {
        shader_set_in(&reference, directory);
    }
    /* [shaders: now, before][the sky scale][the quality] */
    uint32_t infinite[2][2][2];
    float largest[2][2][2];
    memset(infinite, 0, sizeof(infinite));
    memset(largest, 0, sizeof(largest));
    for (uint32_t which = 0u; which < (with_reference ? 2u : 1u); ++which) {
        SmokeWindow before;
        SmokeWindow *window = smoke;
        if (which == 1u) {
            before = open_window(device, "BTBH volumes smoke (the light's limit, shaders before it)");
            window = &before;
        }
        for (uint32_t sky = 0u; sky < 2u; ++sky) {
            for (uint32_t index = 0u; index < 2u; ++index) {
                BTBHGPUSceneVolumes volumes = empty_setting(qualities[index]);
                volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL;
                volumes.sky_scale = sky_scales[sky];
                BTBHGPUSceneVolumeField *mist = &volumes.fields[0];
                mist->bottom = -1.0f;
                mist->top = 1.5f;
                mist->top_softness = 1.0f;
                mist->density = 2.0f;
                mist->albedo[0] = 1.0f;
                mist->albedo[1] = 1.0f;
                mist->albedo[2] = 1.0f;
                mist->flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW;
                mist->light_scale_256 = 65535u;
                set_volumes(window, &volumes);
                Params params = params_default();
                params.shaders = which == 0u ? &shaders : &reference;
                BTBHGPUSceneReport report;
                uint8_t *frame = frame_pixels(window, &params, &report);
                free(frame);
                float *picture = read_hdr(window);
                infinite[which][sky][index] = picture_not_finite(picture, &largest[which][sky][index]);
                free(picture);
            }
        }
        set_volumes(window, NULL);
        if (which == 1u) {
            close_window(&before);
        }
    }
    printf("light limit: light_scale_256 65535 under sky_scale 1000 (about 77000 a unit of opacity) and 1e38 draws a "
           "finite picture at LOW (largest %.0f, %.0f) and ANALYTIC (%.0f, %.0f)", (double)largest[0][0][0],
        (double)largest[0][1][0], (double)largest[0][0][1], (double)largest[0][1][1]);
    if (with_reference) {
        printf("; the shaders before the limit: %u, %u values not finite at LOW and %u, %u at ANALYTIC (largest "
               "finite %.0f)\n", infinite[1][0][0], infinite[1][1][0], infinite[1][0][1], infinite[1][1][1],
            (double)largest[1][0][0]);
    } else {
        printf("\n");
    }
    for (uint32_t sky = 0u; sky < 2u; ++sky) {
        for (uint32_t index = 0u; index < 2u; ++index) {
            assert(infinite[0][sky][index] == 0u && largest[0][sky][index] > 60000.0f);
        }
    }
}

/* PREWARM_IN_VOLUMES: on fresh windows, a prewarm of batches without the IN_VOLUMES bit (the fast unlit shader
   straight, added and multiplied, and a lit particle) with the flag makes their _volumes variants, so frames with the
   bit on them make nothing; without the flag those frames make them; a prewarm of the batches with the bit (0.19.0's
   way) makes the same. The prewarm's count says how many it added. Without the auxiliary outputs (LINEAR) and with them
   (FSR 3: temporal), which the transparent pass doesn't write: since the review the flag adds as many pipelines either
   way (it made the fast unlit kinds' twice, with the outputs too, before). */
static void prewarm_in_case(BTBHGPUDevice *device, uint8_t upscale_mode, uint32_t mode, uint32_t *created,
    uint32_t *made, uint8_t *upscaled) {
    static const char *const titles[3] = {
        "BTBH volumes smoke (prewarm all)", "BTBH volumes smoke (prewarm without)",
        "BTBH volumes smoke (prewarm the bits)",
    };
    const ShaderSet *set = &shaders;
    SmokeWindow smoke = open_window(device, titles[mode]);
    InScene scene;
    in_scene_create(&smoke, &scene);
    BTBHGPUSceneVolumes volumes = empty_setting(BTBH_GPU_SCENE_VOLUME_QUALITY_LOW);
    volumes.global_density = 0.03f;
    volumes.flags = mode == 0u ? BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES : 0u;
    set_volumes(&smoke, &volumes);
    Params params = params_default();
    params.upscale_mode = upscale_mode;
    params.extra_batches = scene.batches;
    params.extra_instances = &scene.instances[0][0];
    params.extra_count = IN_QUADS;
    const BTBHGPUSceneLighting lighting = lighting_of(&params);
    const BTBHGPUScenePost post = post_plain(upscale_mode);
    BTBHGPUSceneGeometryBatch batches[1u + IN_QUADS];
    batches[0] = mesh_batch(smoke.ground, 0u);
    for (uint32_t index = 0u; index < IN_QUADS; ++index) {
        batches[1u + index] = scene.batches[index];
        batches[1u + index].first_instance = 2u + index;
        batches[1u + index].flags2 = mode == 2u ? BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES : 0u;
    }
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_prewarm(smoke.window, set->paths[0], set->paths[1], set->paths[2],
        set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
        set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, &lighting, &post, batches, 1u + IN_QUADS, &report) ==
        BTBH_GPU_OK);
    *created = report.prewarm_created_count;
    btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
    uint32_t covered = 0u;
    /* (The first frame without bits flushes what no prewarm makes: the instance buffers.) */
    for (uint32_t index = 0u; index < IN_QUADS; ++index) {
        scene.batches[index].flags2 = 0u;
    }
    uint8_t *frame = frame_pixels(&smoke, &params, &report);
    free(frame);
    *upscaled = report.upscale_mode;
    (void)made_entries(smoke.window, &covered, false);
    for (uint32_t index = 0u; index < IN_QUADS; ++index) {
        scene.batches[index].flags2 = BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES;
    }
    frame = frame_pixels(&smoke, &params, &report);
    free(frame);
    *made = made_entries(smoke.window, &covered, false);
    btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
    set_volumes(&smoke, NULL);
    in_scene_destroy(&scene);
    close_window(&smoke);
}

static void check_asks_prewarm(BTBHGPUDevice *device) {
    static const uint8_t upscales[2] = {BTBH_GPU_SCENE_UPSCALE_LINEAR, BTBH_GPU_SCENE_UPSCALE_FSR3};
    /* [without, with the auxiliary outputs][the flag, neither, the bits] */
    uint32_t created[2][3];
    uint32_t made[2][3];
    uint8_t upscaled[2][3];
    for (uint32_t outputs = 0u; outputs < 2u; ++outputs) {
        for (uint32_t mode = 0u; mode < 3u; ++mode) {
            prewarm_in_case(device, upscales[outputs], mode, &created[outputs][mode], &made[outputs][mode],
                &upscaled[outputs][mode]);
        }
    }
    const bool fsr3 = upscaled[1][0] == BTBH_GPU_SCENE_UPSCALE_FSR3;
    for (uint32_t outputs = 0u; outputs < (fsr3 ? 2u : 1u); ++outputs) {
        printf("prewarm IN_VOLUMES (%s): the flag's prewarm made %u things (%u without it: %u more, the _volumes "
               "pipelines; the bits' prewarm %u more); frames with the bit made %u after it, %u after the bits' and %u "
               "after neither\n", outputs == 0u ? "no auxiliary outputs" : "auxiliary outputs, FSR 3",
            created[outputs][0], created[outputs][1], created[outputs][0] - created[outputs][1],
            created[outputs][2] - created[outputs][1], made[outputs][0], made[outputs][2], made[outputs][1]);
        assert(made[outputs][0] == 0u && made[outputs][2] == 0u && made[outputs][1] > 0u &&
            created[outputs][0] > created[outputs][1] &&
            created[outputs][0] - created[outputs][1] == created[outputs][2] - created[outputs][1]);
    }
    if (fsr3) {
        /* The transparent pass writes no auxiliary output, so its variants are the same pipelines either way. */
        assert(created[1][0] - created[1][1] == created[0][0] - created[0][1]);
    } else {
        printf("prewarm IN_VOLUMES (auxiliary outputs): skipped (no FSR 3 on this device)\n");
    }
}

/* (BTBH_VOLUMES_SMOKE_REFERENCE_SHADERS=<a shader directory of 0.19.0's volume shaders>: the new fields at 0 draw the
   frames those shaders draw, to the byte: the grid case at LOW and HIGH, ANALYTIC, and the IN_VOLUMES quads at LOW and
   ANALYTIC, each on two fresh windows, one per shader set. Since 0.20.0 the same five again with maximum_opacity 0.25
   (capping every medium: no BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL), against an older build's shaders. Not run
   otherwise.) */
static void check_asks_reference_shaders(BTBHGPUDevice *device) {
    const char *directory = SDL_getenv("BTBH_VOLUMES_SMOKE_REFERENCE_SHADERS");
    if (directory == NULL || directory[0] == '\0') {
        printf("reference shaders: skipped (BTBH_VOLUMES_SMOKE_REFERENCE_SHADERS not set)\n");
        return;
    }
    ShaderSet reference;
    shader_set_in(&reference, directory);
    static const uint8_t qualities[5] = {
        BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC,
        BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC,
    };
    uint8_t *frames[2][10];
    for (uint32_t which = 0u; which < 2u; ++which) {
        SmokeWindow smoke = open_window(device, which == 0u ? "BTBH volumes smoke (shaders)" :
            "BTBH volumes smoke (reference shaders)");
        FieldTexture field;
        field_create(&smoke, &field, 40.0f, 44.0f, 14.0f);
        InScene scene;
        in_scene_create(&smoke, &scene);
        for (uint32_t index = 0u; index < 10u; ++index) {
            GridCase grid;
            case_maximum_opacity = index >= 5u ? 0.25f : 0.0f;
            grid_case(&grid, &field, NULL, qualities[index % 5u], true);
            case_maximum_opacity = 0.0f;
            set_volumes(&smoke, &grid.volumes);
            Params params = params_default();
            params.shaders = which == 0u ? &shaders : &reference;
            params.local_lights = true;
            if (index % 5u >= 3u) {
                params.extra_batches = scene.batches;
                params.extra_instances = &scene.instances[0][0];
                params.extra_count = IN_QUADS;
            }
            BTBHGPUSceneReport report;
            frames[which][index] = frame_pixels(&smoke, &params, &report);
        }
        set_volumes(&smoke, NULL);
        in_scene_destroy(&scene);
        btbh_gpu_texture_destroy(field.texture);
        close_window(&smoke);
    }
    uint32_t differ = 0u;
    uint32_t capped_differ = 0u;
    for (uint32_t index = 0u; index < 10u; ++index) {
        const uint32_t count = differing_pixels(frames[0][index], frames[1][index]);
        differ += index < 5u ? count : 0u;
        capped_differ += index >= 5u ? count : 0u;
        free(frames[0][index]);
        free(frames[1][index]);
    }
    printf("reference shaders: 5 frames (grid LOW and HIGH, ANALYTIC, IN_VOLUMES quads at LOW and ANALYTIC) with the "
           "new fields at 0 against %s's shaders: %u pixels differ; the same 5 with maximum_opacity 0.25: %u\n",
        directory, differ, capped_differ);
    assert(differ == 0u && capped_differ == 0u);
}

/* ---- 0.20.0: the global medium's own cap (BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL) ---- */

#define SMOKE_GLOBAL_CAP 0.25f

/* A setting of the global medium (uniform and height fog, lit) and, or, a textureless field everywhere read along the
   view (lit, warm: it passes the cap where it is thick), with the volumes' flags and maximum_opacity given. */
static BTBHGPUSceneVolumes cap_setting(uint8_t quality, bool global, bool field, uint8_t flags, float maximum_opacity) {
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    volumes.quality = quality;
    volumes.flags = (uint8_t)(BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL | flags);
    volumes.near_distance = 2.0f;
    volumes.far_distance = 24.0f;
    volumes.slice_curve = 0.5f;
    volumes.maximum_opacity = maximum_opacity;
    if (global) {
        volumes.global_albedo[0] = 0.8f;
        volumes.global_albedo[1] = 0.85f;
        volumes.global_albedo[2] = 0.9f;
        volumes.global_density = 0.06f;
        volumes.global_phase_g = 0.2f;
        volumes.height_density = 0.15f;
        volumes.height_base = 0.5f;
        volumes.height_falloff = 1.2f;
    }
    if (field) {
        BTBHGPUSceneVolumeField *slab = &volumes.fields[0];
        slab->bottom = -1.0f;
        slab->top = 1.0f;
        slab->top_softness = 0.6f;
        slab->density = 0.9f;
        slab->profile_exponent = 1.0f;
        slab->albedo[0] = 0.9f;
        slab->albedo[1] = 0.5f;
        slab->albedo[2] = 0.3f;
        slab->phase_g = -0.2f;
        slab->emission[0] = 0.05f;
        slab->emission[1] = 0.02f;
        slab->emission[2] = 0.01f;
        slab->flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW;
    }
    return volumes;
}

/* One frame of a setting: its 8-bit frame and its HDR picture. */
static uint8_t *cap_frame(SmokeWindow *smoke, const BTBHGPUSceneVolumes *volumes, float **picture) {
    set_volumes(smoke, volumes);
    Params params = params_default();
    params.local_lights = true;
    BTBHGPUSceneReport report;
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    *picture = read_hdr(smoke);
    return frame;
}

/* The largest difference between two HDR pictures, and how many values differ by more than a tolerance. */
static float picture_difference(const float *a, const float *b, float tolerance, uint32_t *beyond) {
    float largest = 0.0f;
    *beyond = 0u;
    for (size_t index = 0u; index < (size_t)WIDTH * HEIGHT * 4u; index += 4u) {
        for (size_t channel = 0u; channel < 3u; ++channel) {
            const float difference = fabsf(a[index + channel] - b[index + channel]);
            largest = difference > largest ? difference : largest;
            *beyond += difference > tolerance ? 1u : 0u;
        }
    }
    return largest;
}

/* The lazy creation log's entries (read once: the read drains it) naming the volumes, those a prewarm covers, and
   those naming the global-cap variants (their shaders and pipelines). */
static uint32_t global_cap_entries(BTBHGPUWindow *window, uint32_t *volume_made, uint32_t *volume_covered) {
    BTBHGPULazyCreationEntry entries[64];
    uint32_t found = 0u;
    uint32_t made = 0u;
    uint32_t covered = 0u;
    for (;;) {
        uint32_t count = 0u;
        assert(btbh_gpu_window_lazy_creation_report(window, entries, 64u, &count) == BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            found += strstr(entries[index].name, "global_cap") != NULL ? 1u : 0u;
            if (strstr(entries[index].name, "volume") != NULL) {
                made += 1u;
                covered += entries[index].prewarm_covers != 0u ? 1u : 0u;
            }
        }
        if (count < 64u) {
            break;
        }
    }
    if (volume_made != NULL) {
        *volume_made = made;
    }
    if (volume_covered != NULL) {
        *volume_covered = covered;
    }
    return found;
}

/* The grid case with the flag and maximum_opacity 0.25 (its global medium passes the cap, its fog of war, slab and
   volumes do too, uncapped): at LOW and HIGH every froxel of the variant (the visibility's g and b, the folded source,
   the global medium's colour and extinction) and every column's capped integration against the CPU reference, and the
   picture against the grid read as the apply reads it (cap 1); the analytic tier's picture; the IN_VOLUMES quads at LOW
   and ANALYTIC. Then the global medium capped and a field not, at LOW and ANALYTIC: the global medium alone with the
   flag draws what maximum_opacity alone draws of it, and is capped; a field alone with the flag draws the frame of
   maximum_opacity 0 to the byte, where maximum_opacity alone would cap it; the flag with maximum_opacity 0 or 1 draws
   the plain frames on the plain passes. */
static void check_global_cap(BTBHGPUDevice *device, SmokeWindow *smoke, FieldTexture *current,
    FieldTexture *previous) {
    Params params = params_default();
    params.local_lights = true;
    BTBHGPUSceneReport report;
    set_volumes(smoke, NULL);
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    float *opaque = read_hdr(smoke);
    free(frame);
    FieldContext fields;
    memset(&fields, 0, sizeof(fields));
    fields.textures[0][0] = current;
    fields.textures[0][1] = previous;
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    case_extra_flags = BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
    case_maximum_opacity = SMOKE_GLOBAL_CAP;
    static const uint8_t grid_qualities[2] = {BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH};
    static const char *const grid_names[2][2] = {
        {"global cap, grid (LOW)", "global cap, apply (LOW)"}, {"global cap, grid (HIGH)", "global cap, apply (HIGH)"},
    };
    for (uint32_t index = 0u; index < 2u; ++index) {
        GridCase grid;
        grid_case(&grid, current, previous, grid_qualities[index], true);
        set_volumes(smoke, &grid.volumes);
        frame = frame_pixels(smoke, &params, &report);
        float *picture = read_hdr(smoke);
        free(frame);
        const BTBHVolumeFroxelUniforms *u = NULL;
        const BTBHVolumeIntegrateUniforms *integrate = NULL;
        const BTBHVolumeApplyUniforms *apply = NULL;
        const BTBHVolumeAnalyticUniforms *analytic = NULL;
        const BTBHVolumeRecord *records = NULL;
        btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &u, &integrate, &apply, &analytic, &records);
        assert(apply->depth[3] == 1.0f && integrate->depth[3] == SMOKE_GLOBAL_CAP);
        Grid read = check_grid(smoke, 0u, &fields, sun_clear, grid_names[index][0]);
        check_apply(smoke, opaque, picture, &read, &camera, 0u, 0u, WIDTH, &fields, grid_names[index][1]);
        free_grid(&read);
        free(picture);
    }
    {
        GridCase grid;
        grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, true);
        set_volumes(smoke, &grid.volumes);
        frame = frame_pixels(smoke, &params, &report);
        float *picture = read_hdr(smoke);
        free(frame);
        const BTBHVolumeFroxelUniforms *u = NULL;
        const BTBHVolumeIntegrateUniforms *integrate = NULL;
        const BTBHVolumeApplyUniforms *apply = NULL;
        const BTBHVolumeAnalyticUniforms *analytic = NULL;
        const BTBHVolumeRecord *records = NULL;
        btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &u, &integrate, &apply, &analytic, &records);
        assert(analytic->scales[1] == SMOKE_GLOBAL_CAP && analytic->camera_position[3] == 1.0f);
        check_apply(smoke, opaque, picture, NULL, &camera, 0u, 0u, WIDTH, &fields, "global cap, analytic");
        free(picture);
    }
    InScene scene;
    in_scene_create(smoke, &scene);
    check_in_quality(smoke, &scene, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW,
        "global cap, in volumes (LOW)");
    check_in_quality(smoke, &scene, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC,
        "global cap, in volumes (ANALYTIC)");
    in_scene_destroy(&scene);
    case_extra_flags = 0u;
    case_maximum_opacity = 0.0f;
    free(opaque);

    /* The global medium capped, a field not. */
    static const uint8_t qualities[2] = {BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC};
    static const char *const quality_names[2] = {"LOW", "ANALYTIC"};
    const uint8_t flag = BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
    for (uint32_t q = 0u; q < 2u; ++q) {
        const uint8_t quality = qualities[q];
        /* The global medium alone: with the flag as maximum_opacity alone (the old cap on everything); capped. */
        BTBHGPUSceneVolumes setting = cap_setting(quality, true, false, flag, SMOKE_GLOBAL_CAP);
        float *with = NULL;
        free(cap_frame(smoke, &setting, &with));
        setting = cap_setting(quality, true, false, 0u, SMOKE_GLOBAL_CAP);
        float *old_cap = NULL;
        free(cap_frame(smoke, &setting, &old_cap));
        setting = cap_setting(quality, true, false, 0u, 0.0f);
        float *uncapped = NULL;
        free(cap_frame(smoke, &setting, &uncapped));
        uint32_t beyond = 0u;
        const float alone_difference = picture_difference(with, old_cap, 0.004f, &beyond);
        assert(beyond == 0u);
        uint32_t engaged = 0u;
        const float alone_cut = picture_difference(with, uncapped, 0.02f, &engaged);
        assert(engaged > (WIDTH * HEIGHT) / 20u);
        free(with);
        free(old_cap);
        free(uncapped);
        /* A field alone: with the flag the frame of maximum_opacity 0, to the byte; maximum_opacity alone caps it. */
        setting = cap_setting(quality, false, true, flag, SMOKE_GLOBAL_CAP);
        uint8_t *field_with = cap_frame(smoke, &setting, &with);
        setting = cap_setting(quality, false, true, 0u, 0.0f);
        uint8_t *field_uncapped = cap_frame(smoke, &setting, &uncapped);
        setting = cap_setting(quality, false, true, 0u, SMOKE_GLOBAL_CAP);
        uint8_t *field_old_cap = cap_frame(smoke, &setting, &old_cap);
        /* (To the byte on the RTX 3070 Ti, the HDR picture too; the variant repeats the plain pass's light in another
           module, so another driver may fuse it differently and land a level away: allowed, and counted.) */
        const uint32_t field_differ = differing_pixels(field_with, field_uncapped);
        const bool field_same = memcmp(with, uncapped, (size_t)WIDTH * HEIGHT * 4u * sizeof(float)) == 0;
        const uint32_t field_cut = differing_pixels(field_with, field_old_cap);
        int field_level = 0;
        for (size_t index = 0u; index < (size_t)WIDTH * HEIGHT * 4u; ++index) {
            const int level = abs((int)field_with[index] - (int)field_uncapped[index]);
            field_level = level > field_level ? level : field_level;
        }
        assert(field_level <= 1);
        assert(field_cut > (WIDTH * HEIGHT) / 20u);
        free(field_with);
        free(field_uncapped);
        free(field_old_cap);
        free(with);
        free(uncapped);
        free(old_cap);
        /* The flag with maximum_opacity 0 or 1 caps nothing: the plain frames, to the byte, on the plain passes (on a
           fresh window, its log on: no variant made). */
        SmokeWindow fresh = open_window(device, "BTBH volumes smoke (global cap at 0 and 1)");
        btbh_gpu_window_set_lazy_creation_log_enabled(fresh.window, 1u);
        uint32_t plain_differ = 0u;
        for (uint32_t which = 0u; which < 2u; ++which) {
            const float maximum = which == 0u ? 0.0f : 1.0f;
            setting = cap_setting(quality, true, true, flag, maximum);
            uint8_t *a = cap_frame(&fresh, &setting, &with);
            setting = cap_setting(quality, true, true, 0u, maximum);
            uint8_t *b = cap_frame(&fresh, &setting, &uncapped);
            plain_differ += differing_pixels(a, b);
            assert(memcmp(with, uncapped, (size_t)WIDTH * HEIGHT * 4u * sizeof(float)) == 0);
            free(a);
            free(b);
            free(with);
            free(uncapped);
        }
        assert(plain_differ == 0u);
        const uint32_t variants = global_cap_entries(fresh.window, NULL, NULL);
        set_volumes(&fresh, NULL);
        close_window(&fresh);
        printf("global cap (%s): the global medium alone draws as maximum_opacity alone (largest difference %.4f), "
               "capped (%u values cut by over 0.02, by up to %.3f); a field alone draws as maximum_opacity 0 (%u "
               "pixels differ, by up to %d, the picture %s), where maximum_opacity alone cuts %u pixels; the flag at 0 "
               "and 1 draws "
               "the plain frames (%u pixels differ) and made %u variants\n",
            quality_names[q], (double)alone_difference, engaged, (double)alone_cut, field_differ, field_level,
            field_same ? "the same" : "different", field_cut, plain_differ, variants);
        assert(variants == 0u);
    }
    set_volumes(smoke, NULL);
}

/* (The review's finding 1) the global medium's light never falls with depth down a column of the grid, where haze
   a field hides used to dim the haze in front of the field: white unlit haze and a black field at LOW, cap 0.25, in the
   reviewer's two shapes: thin haze, then a dense slab across every column (y 3 to 4), then the haze again, reaching the
   cap behind the slab; and haze and field evenly mixed at equal densities. Each grid against the CPU reference, and
   every column's light (the integrated grid's rgb) slice to slice. */
static void check_global_cap_monotone(SmokeWindow *smoke) {
    static const char *const names[2] = {
        "global cap, haze behind a slab (LOW)", "global cap, haze and field mixed (LOW)",
    };
    for (uint32_t which = 0u; which < 2u; ++which) {
        BTBHGPUSceneVolumes volumes;
        memset(&volumes, 0, sizeof(volumes));
        volumes.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
        volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL | BTBH_GPU_SCENE_VOLUMES_GLOBAL_UNLIT |
            BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
        volumes.near_distance = 2.0f;
        volumes.far_distance = 24.0f;
        volumes.slice_curve = 0.5f;
        volumes.maximum_opacity = SMOKE_GLOBAL_CAP;
        volumes.global_density = which == 0u ? 0.03f : 0.1f;
        volumes.global_emission[0] = 1.0f;
        volumes.global_emission[1] = 1.0f;
        volumes.global_emission[2] = 1.0f;
        BTBHGPUSceneVolumeField *field = &volumes.fields[0];
        field->bottom = which == 0u ? 3.0f : -100.0f;
        field->top = which == 0u ? 4.0f : 100.0f;
        field->density = which == 0u ? 3.0f : 0.1f;
        field->flags = BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT;
        set_volumes(smoke, &volumes);
        Params params = params_default();
        BTBHGPUSceneReport report;
        uint8_t *frame = frame_pixels(smoke, &params, &report);
        free(frame);
        FieldContext fields;
        memset(&fields, 0, sizeof(fields));
        Grid read = check_grid(smoke, 0u, &fields, sun_clear, names[which]);
        uint32_t falls = 0u;
        uint32_t capped_columns = 0u;
        double largest = 0.0;
        for (uint32_t j = 0u; j < read.size[1]; ++j) {
            for (uint32_t i = 0u; i < read.size[0]; ++i) {
                for (uint32_t k = 1u; k < read.size[2]; ++k) {
                    const float before = read.integrated[texel_index(read.size, i, j, k - 1u)];
                    const float after = read.integrated[texel_index(read.size, i, j, k)];
                    /* (Each value is a half float: a fall within two of its ulps is rounding.) */
                    const double fall = (double)before - (double)after;
                    largest = fall > largest ? fall : largest;
                    falls += fall > 2.0 * 0.0009765625 * (double)before + 1.0e-6 ? 1u : 0u;
                }
                const float end = read.integrated[texel_index(read.size, i, j, read.size[2] - 1u) + 3u];
                capped_columns += end < 1.0f - SMOKE_GLOBAL_CAP - 0.01f ? 1u : 0u;
            }
        }
        printf("%s: the haze's light down %u columns (%u past the cap) never falls beyond rounding (%u falls, the "
               "largest %.5f)\n", names[which], read.size[0] * read.size[1], capped_columns, falls, largest);
        assert(falls == 0u && capped_columns > (read.size[0] * read.size[1]) / 2u);
        free_grid(&read);
    }
    set_volumes(smoke, NULL);
}

/* Composite parity on the GPU: the 0.19.1 recipe (start 32 of 255 of far 24, the ramp reaching far, global_density
   2 ramp density^2) with the flag and maximum_opacity = fog_maximum_opacity 0.45, unlit in the fog's colour, even
   slices, at fog densities 0.04, 0.08, 0.12 and 0.2 (the last two capped at the ground the axis meets): the four
   pixels round the screen's centre (on the view's axis, 11.3 deep) against the composite's capped fog over the opaque
   picture, at LOW, HIGH and ANALYTIC. */
static void check_global_cap_parity(SmokeWindow *smoke) {
    Params params = params_default();
    BTBHGPUSceneReport report;
    set_volumes(smoke, NULL);
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    float *opaque = read_hdr(smoke);
    free(frame);
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    const float fog_colour[3] = {0.6f, 0.65f, 0.72f};
    const float fog_cap = 0.45f;
    const uint8_t start_byte = 32u;
    const float far_distance = 24.0f;
    const float start = far_distance * (float)start_byte / 255.0f;
    const float ramp = far_distance * (float)(255u - start_byte) / 255.0f;
    static const float densities[4] = {0.04f, 0.08f, 0.12f, 0.2f};
    static const uint8_t qualities[3] = {
        BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC,
    };
    double worst[3] = {0.0, 0.0, 0.0};
    uint32_t capped = 0u;
    for (uint32_t q = 0u; q < 3u; ++q) {
        for (uint32_t d = 0u; d < 4u; ++d) {
            BTBHGPUSceneVolumes volumes;
            memset(&volumes, 0, sizeof(volumes));
            volumes.quality = qualities[q];
            volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL | BTBH_GPU_SCENE_VOLUMES_GLOBAL_UNLIT |
                BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
            volumes.near_distance = 0.5f;
            volumes.far_distance = far_distance;
            volumes.maximum_opacity = fog_cap;
            volumes.global_start = start_byte;
            volumes.global_ramp = (uint8_t)(255u - start_byte);
            volumes.global_density = 2.0f * ramp * densities[d] * densities[d];
            memcpy(volumes.global_emission, fog_colour, sizeof(fog_colour));
            set_volumes(smoke, &volumes);
            frame = frame_pixels(smoke, &params, &report);
            float *picture = read_hdr(smoke);
            free(frame);
            for (uint32_t y = HEIGHT / 2u - 1u; y <= HEIGHT / 2u; ++y) {
                for (uint32_t x = WIDTH / 2u - 1u; x <= WIDTH / 2u; ++x) {
                    float point[3];
                    float z = 0.0f;
                    assert(ground_hit(&camera, (float)x + 0.5f, (float)y + 0.5f, point, &z));
                    const double t = (z - start) * densities[d];
                    double amount = 1.0 - exp(-t * t);
                    if (amount >= fog_cap) {
                        amount = fog_cap;
                        capped += q == 0u ? 1u : 0u;
                    }
                    const size_t at = ((size_t)y * WIDTH + x) * 4u;
                    for (size_t channel = 0u; channel < 3u; ++channel) {
                        const double expected = opaque[at + channel] * (1.0 - amount) + fog_colour[channel] * amount;
                        const double error = fabs((double)picture[at + channel] - expected);
                        worst[q] = error > worst[q] ? error : worst[q];
                    }
                }
            }
            free(picture);
        }
    }
    printf("global cap, composite parity: the screen's centre against the composite's capped fog at 4 densities (%u of "
           "16 pixels capped): LOW worst %.4f, HIGH %.4f, ANALYTIC %.4f\n", capped, worst[0], worst[1], worst[2]);
    assert(capped == 8u);
    assert(worst[0] < 0.004 && worst[1] < 0.004 && worst[2] < 0.002);
    free(opaque);
    set_volumes(smoke, NULL);
}

/* The prewarm of a global medium capping on its own: with the flag (LOW, the grid case at 0.25), after a prewarm the
   first frames (one view, two views) make nothing of the volumes'; without one they make them, the two variants among
   them, each one a prewarm covers. */
static void check_global_cap_prewarm(BTBHGPUDevice *device) {
    case_extra_flags = BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
    case_maximum_opacity = SMOKE_GLOBAL_CAP;
    uint32_t variants[2] = {0u, 0u};
    uint32_t made[2] = {0u, 0u};
    uint32_t covered[2] = {0u, 0u};
    for (uint32_t which = 0u; which < 2u; ++which) {
        SmokeWindow smoke = open_window(device, which == 0u ? "BTBH volumes smoke (global cap, prewarm)" :
            "BTBH volumes smoke (global cap, no prewarm)");
        FieldTexture field;
        field_create(&smoke, &field, 40.0f, 44.0f, 14.0f);
        GridCase grid;
        grid_case(&grid, &field, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
        set_volumes(&smoke, &grid.volumes);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        Params params = params_default();
        params.local_lights = true;
        const ShaderSet *set = &shaders;
        if (which == 0u) {
            const BTBHGPUSceneLighting lighting = lighting_of(&params);
            const BTBHGPUScenePost post = post_plain(BTBH_GPU_SCENE_UPSCALE_LINEAR);
            const BTBHGPUSceneGeometryBatch batch = mesh_batch(smoke.ground, 0u);
            BTBHGPUSceneReport report;
            BTBHGPUSceneView views[2];
            memset(views, 0, sizeof(views));
            const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
            for (uint32_t index = 0u; index < 2u; ++index) {
                memcpy(views[index].view_projection, camera.view_projection, sizeof(camera.view_projection));
                memcpy(views[index].right, camera.right, sizeof(camera.right));
                memcpy(views[index].up, camera.up, sizeof(camera.up));
                memcpy(views[index].position, camera.position, sizeof(camera.position));
                views[index].clip[0] = index == 0u ? -1.0f : 1.0f;
                views[index].clip[2] = (index == 0u ? 0.5f : -0.5f) * (float)WIDTH;
            }
            assert(btbh_gpu_window_scene_prewarm(smoke.window, set->paths[0], set->paths[1], set->paths[2],
                set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8],
                set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, &lighting, &post, &batch, 1u,
                &report) == BTBH_GPU_OK);
            assert(btbh_gpu_window_scene_prewarm_views(smoke.window, set->paths[0], set->paths[1], set->paths[2],
                set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8],
                set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, views, 2u, &lighting, &post,
                &batch, 1u, &report) == BTBH_GPU_OK);
            (void)global_cap_entries(smoke.window, NULL, NULL);
        }
        BTBHGPUSceneReport report;
        uint8_t *frame = frame_pixels(&smoke, &params, &report);
        free(frame);
        params.split = true;
        params.view1_offset = 2.0f;
        frame = frame_pixels(&smoke, &params, &report);
        free(frame);
        variants[which] = global_cap_entries(smoke.window, &made[which], &covered[which]);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
        set_volumes(&smoke, NULL);
        btbh_gpu_texture_destroy(field.texture);
        close_window(&smoke);
    }
    case_extra_flags = 0u;
    case_maximum_opacity = 0.0f;
    printf("global cap, prewarm: the first frames after it made %u things of the volumes'; without it %u (%u a "
           "prewarm covers), %u of them the variants\n", made[0], made[1], covered[1], variants[1]);
    assert(made[0] == 0u && variants[0] == 0u && made[1] >= 6u && covered[1] == made[1] && variants[1] >= 2u);
}

/* ---- 0.21.x: BEFORE_VOLUMES, CHIMERA's ground layers (BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES) ---- */

/* The layers: horizontal quads over the ground, drawn by the transparent pass (depth LESS, no depth writes). 2 cm up:
   0 sand (the fast unlit shader, straight alpha), 1 grass (lit: the full scene shader, straight alpha), 2 a scorch mark
   (the fast unlit shader, multiplied), 3 foam (the fast unlit shader, added), each with the bit; 4 an unlit see-through
   quad at alpha 0.5 exactly, without it (the order's unflagged batch). Half a unit up: 5 the veil (CHIMERA's abyss
   veil), an unlit soft particle with the bit, fading over 1.5 units against the floor behind it. 0 and 1, 1 and 2, 0
   and 3, 4 and 0 and 1, 5 and 1 overlap; the smoke's plate (3 up) hides part of 5's floor from the camera. */
#define LAYERS 6u
#define LAYER_HEIGHT 0.02f
#define LAYER_UNFLAGGED 4u
#define LAYER_VEIL 5u
static const float layer_heights[LAYERS] = {LAYER_HEIGHT, LAYER_HEIGHT, LAYER_HEIGHT, LAYER_HEIGHT, LAYER_HEIGHT, 0.5f};
static const float layer_rects[LAYERS][4] = {
    {-4.5f, -8.0f, -0.5f, -1.0f},
    {-1.5f, -10.0f, 3.0f, -3.0f},
    {1.0f, -6.0f, 4.0f, -1.5f},
    {-3.0f, -2.5f, 2.0f, -0.5f},
    {-2.0f, -7.0f, 2.0f, -4.0f},
    {-2.0f, -10.5f, 2.5f, -6.5f},
};
static const float layer_colours[LAYERS][4] = {
    {0.95f, 0.85f, 0.45f, 0.6f},
    {0.35f, 0.75f, 0.3f, 0.7f},
    {0.45f, 0.4f, 0.35f, 1.0f},
    {0.25f, 0.3f, 0.35f, 1.0f},
    {0.2f, 0.3f, 0.9f, 0.5f},
    {0.75f, 0.8f, 0.95f, 0.8f},
};
/* The flagged layers (all but the unflagged quad), in the order the frames give them; with the unflagged quad first. */
#define FLAGGED_LAYERS 5u
static const uint32_t flagged_layers[FLAGGED_LAYERS] = {0u, 1u, 2u, 3u, LAYER_VEIL};
static const uint32_t all_layers[LAYERS] = {LAYER_UNFLAGGED, 0u, 1u, 2u, 3u, LAYER_VEIL};

typedef struct LayerScene {
    BTBHGPUCustomMesh *meshes[LAYERS];
    BTBHGPUSceneGeometryBatch batches[LAYERS];
    float instances[LAYERS][24];
} LayerScene;

static void layer_scene_create(SmokeWindow *smoke, LayerScene *scene) {
    for (uint32_t index = 0u; index < LAYERS; ++index) {
        const float *rect = layer_rects[index];
        scene->meshes[index] =
            create_quad_grid(smoke->window, rect[0], rect[1], rect[2], rect[3], layer_heights[index], 2u, false);
        BTBHGPUSceneGeometryBatch batch = mesh_batch(scene->meshes[index], 0u);
        batch.transparency_enabled = 1u;
        if (index == 1u) {
            batch.unlit_enabled = 0u;
        } else if (index == 2u) {
            batch.blend_mode = BTBH_GPU_SCENE_BLEND_MULTIPLIED;
        } else if (index == 3u) {
            batch.blend_mode = BTBH_GPU_SCENE_BLEND_ADDITIVE;
        } else if (index == LAYER_VEIL) {
            batch.surface_variant = BTBH_GPU_SCENE_SURFACE_SOFT_PARTICLE;
            batch.surface_parameters0[0] = 1.5f;
        }
        batch.flags2 = index == LAYER_UNFLAGGED ? 0u : (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES;
        scene->batches[index] = batch;
        instance(scene->instances[index], layer_colours[index]);
    }
}

static void layer_scene_destroy(LayerScene *scene) {
    for (uint32_t index = 0u; index < LAYERS; ++index) {
        btbh_gpu_custom_mesh_destroy(scene->meshes[index]);
    }
}

/* The extra batches of a frame: the scene's layers in `order`, with their bits (keep_bits) or all without the bit. */
typedef struct LayerDraw {
    BTBHGPUSceneGeometryBatch batches[MAX_EXTRA];
    float instances[MAX_EXTRA][24];
} LayerDraw;

static void layer_params(const LayerScene *scene, const uint32_t *order, uint32_t count, bool keep_bits,
    LayerDraw *draw, Params *params) {
    assert(count <= MAX_EXTRA);
    for (uint32_t index = 0u; index < count; ++index) {
        draw->batches[index] = scene->batches[order[index]];
        if (!keep_bits) {
            draw->batches[index].flags2 &= (uint8_t)~(uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES;
        }
        memcpy(draw->instances[index], scene->instances[order[index]], sizeof(draw->instances[index]));
    }
    params->extra_batches = draw->batches;
    params->extra_instances = &draw->instances[0][0];
    params->extra_count = count;
}

/* Presents (which must succeed) and returns the HDR picture; the frame's pixels in *pixels when not NULL. */
static float *present_hdr(SmokeWindow *smoke, const Params *params, uint8_t **pixels) {
    BTBHGPUSceneReport report;
    uint8_t *frame = frame_pixels(smoke, params, &report);
    float *picture = read_hdr(smoke);
    if (pixels != NULL) {
        *pixels = frame;
    } else {
        free(frame);
    }
    return picture;
}

/* The pixels whose HDR values differ, in columns x0..x1. */
static uint32_t hdr_differing(const float *a, const float *b, uint32_t x0, uint32_t x1) {
    uint32_t count = 0u;
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = x0; x < x1; ++x) {
            const size_t at = ((size_t)y * WIDTH + x) * 4u;
            count += memcmp(&a[at], &b[at], 4u * sizeof(float)) != 0 ? 1u : 0u;
        }
    }
    return count;
}

/* (S, T) where the apply pass lays the volumes over each pixel of a camera's view of the ground, as check_apply takes
   them: from view `view`'s read-back grid (the pixel's uv and the ground's depth), or with grid NULL the analytic
   tier's closed form. Four floats a pixel. */
static float *ground_media(SmokeWindow *smoke, const Grid *grid, const SmokeCamera *camera, uint32_t view,
    FieldContext *fields) {
    const BTBHVolumeFroxelUniforms *u = NULL;
    const BTBHVolumeIntegrateUniforms *integrate = NULL;
    const BTBHVolumeApplyUniforms *apply = NULL;
    const BTBHVolumeAnalyticUniforms *analytic = NULL;
    const BTBHVolumeRecord *records = NULL;
    btbh_gpu_window_scene_volume_blocks(smoke->window, view, &u, &integrate, &apply, &analytic, &records);
    fields->fields = grid != NULL ? u->fields : analytic->fields;
    float *media = malloc((size_t)WIDTH * HEIGHT * 4u * sizeof(float));
    assert(media != NULL);
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            float point[3];
            float z = 0.0f;
            assert(ground_hit(camera, (float)x + 0.5f, (float)y + 0.5f, point, &z));
            float *result = &media[((size_t)y * WIDTH + x) * 4u];
            if (grid != NULL) {
                float w = 0.0f;
                float share = 0.0f;
                if (apply->controls[1] > 0.5f) {
                    float stored[4];
                    const uint32_t slice = btbh_volume_thin_slice(apply->depth, grid->size[2], z);
                    sample_grid(grid, grid->visibility, ((float)x + 0.5f) / (float)WIDTH,
                        ((float)y + 0.5f) / (float)HEIGHT, ((float)slice + 0.5f) / (float)grid->size[2], stored);
                    btbh_volume_lookup_thin(apply->depth, grid->size[2], z, apply->controls[1], &stored[1], &w, &share);
                } else {
                    btbh_volume_lookup(apply->depth, grid->size[2], z, &w, &share);
                }
                float fetched[4];
                sample_grid(grid, grid->integrated, ((float)x + 0.5f) / (float)WIDTH, ((float)y + 0.5f) / (float)HEIGHT,
                    w, fetched);
                result[0] = fetched[0] * share;
                result[1] = fetched[1] * share;
                result[2] = fetched[2] * share;
                result[3] = 1.0f + (fetched[3] - 1.0f) * share;
                btbh_volume_cap(apply->depth[3], result);
            } else {
                btbh_volume_analytic(analytic, point, z, field_read, fields, result);
            }
        }
    }
    return media;
}

/* Each value of `picture` (columns x0..x1) against `under` times T plus S, with check_apply's tolerance; `band`, when
   not NULL, takes the pixels within a pixel of the split line `clip` instead. */
static Errors fogged_errors(const float *under, const float *picture, const float *media, uint32_t x0, uint32_t x1,
    const float *clip, Errors *band) {
    Errors errors = {0.0, 0u, 0u};
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = x0; x < x1; ++x) {
            const size_t at = ((size_t)y * WIDTH + x) * 4u;
            Errors *into = &errors;
            if (band != NULL) {
                const double d = (double)clip[0] * ((double)x + 0.5) + (double)clip[1] * ((double)y + 0.5) +
                    (double)clip[2];
                into = fabs(d) < 1.0 ? band : &errors;
            }
            for (int channel = 0; channel < 3; ++channel) {
                const float expected = under[at + (size_t)channel] * media[at + 3u] + media[at + (size_t)channel];
                compare_value(into, picture[at + (size_t)channel], expected, 0.01f, 2.0e-3f, 0.05f);
            }
        }
    }
    return errors;
}

/* The pixels a layer covers (its rectangle, shrunk by margin, where a camera's ray meets its height). */
static bool layer_covers(const SmokeCamera *camera, uint32_t layer, uint32_t x, uint32_t y, float margin) {
    float point[3];
    float z = 0.0f;
    if (!plane_hit(camera, (float)x + 0.5f, (float)y + 0.5f, layer_heights[layer], point, &z)) {
        return false;
    }
    const float *rect = layer_rects[layer];
    return point[0] > rect[0] + margin && point[0] < rect[2] - margin && point[2] > rect[1] + margin &&
        point[2] < rect[3] - margin;
}

/* Without volumes drawn the bit changes nothing, to the byte, in the order given: the layers (the unflagged quad first,
   then the five flagged ones) against the same without their bits, with no volumes set, QUALITY_OFF, an empty setting
   (EMPTY), an orthographic camera (ORTHOGRAPHIC), two split views without volumes, and a render into a target with the
   volumes set; each frame's pixels and HDR picture. */
static void check_before_identity(SmokeWindow *smoke, LayerScene *scene, FieldTexture *current,
    FieldTexture *previous) {
    GridCase grid;
    BTBHGPUSceneVolumes empty = empty_setting(BTBH_GPU_SCENE_VOLUME_QUALITY_LOW);
    uint32_t cases = 0u;
    for (uint32_t which = 0u; which < 5u; ++which) {
        Params params = params_default();
        params.local_lights = true;
        switch (which) {
            case 0u:
                set_volumes(smoke, NULL);
                break;
            case 1u:
                grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_OFF, true);
                set_volumes(smoke, &grid.volumes);
                break;
            case 2u:
                set_volumes(smoke, &empty);
                break;
            case 3u:
                grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
                set_volumes(smoke, &grid.volumes);
                params.orthographic = true;
                break;
            default:
                set_volumes(smoke, NULL);
                params.split = true;
                params.view1_offset = 2.0f;
                break;
        }
        LayerDraw draw;
        layer_params(scene, all_layers, LAYERS, true, &draw, &params);
        uint8_t *flagged_pixels = NULL;
        float *flagged = present_hdr(smoke, &params, &flagged_pixels);
        if (which == 2u) {
            expect_empty(smoke, 0u, "before volumes, an empty setting");
        } else if (which == 3u) {
            BTBHGPUSceneVolumeReport volume_report;
            assert(btbh_gpu_window_scene_volume_report(smoke->window, &volume_report) == BTBH_GPU_OK);
            assert(volume_report.fallback_reason == BTBH_GPU_SCENE_VOLUME_FALLBACK_ORTHOGRAPHIC);
        }
        layer_params(scene, all_layers, LAYERS, false, &draw, &params);
        uint8_t *plain_pixels = NULL;
        float *plain = present_hdr(smoke, &params, &plain_pixels);
        if (differing_pixels(flagged_pixels, plain_pixels) != 0u || hdr_differing(flagged, plain, 0u, WIDTH) != 0u) {
            fprintf(stderr, "before volumes, identity case %u: %u pixels differ (%u in HDR)\n", which,
                differing_pixels(flagged_pixels, plain_pixels), hdr_differing(flagged, plain, 0u, WIDTH));
        }
        assert(differing_pixels(flagged_pixels, plain_pixels) == 0u);
        assert(hdr_differing(flagged, plain, 0u, WIDTH) == 0u);
        free(flagged_pixels);
        free(plain_pixels);
        free(flagged);
        free(plain);
        cases += 1u;
    }
    /* A render into a target with the volumes set (targets never draw them). */
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &grid.volumes);
    const Params plain_params = params_default();
    const BTBHGPUSceneLighting lighting = lighting_of(&plain_params);
    const BTBHGPUScenePost post = post_plain(BTBH_GPU_SCENE_UPSCALE_LINEAR);
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    const ShaderSet *set = &shaders;
    uint8_t *portraits[2] = {NULL, NULL};
    for (uint32_t keep = 0u; keep < 2u; ++keep) {
        BTBHGPUSceneGeometryBatch batches[1u + LAYERS];
        float instances[1u + LAYERS][24];
        const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        batches[0] = mesh_batch(smoke->ground, 0u);
        instance(instances[0], white);
        for (uint32_t index = 0u; index < LAYERS; ++index) {
            batches[1u + index] = scene->batches[all_layers[index]];
            batches[1u + index].first_instance = 1u + index;
            if (keep == 0u) {
                batches[1u + index].flags2 = 0u;
            }
            memcpy(instances[1u + index], scene->instances[all_layers[index]], sizeof(instances[0]));
        }
        BTBHGPUSceneReport target_report;
        const BTBHGPUResult result = btbh_gpu_window_scene_render_to_target(smoke->window, smoke->portrait,
            set->paths[0], set->paths[1], set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6],
            set->paths[7], set->paths[8], set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, 160u, 90u,
            camera.view_projection, camera.right, camera.up, camera.position, &lighting, &post, &instances[0][0],
            1u + LAYERS, 1u + LAYERS, batches, NULL, NULL, 1u + LAYERS, 23u, 41u, 67u, 255u, &target_report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "before volumes, render into a target: %s\n", target_report.message);
        }
        assert(result == BTBH_GPU_OK);
        portraits[keep] = read_gpu_texture(smoke->window, smoke->portrait->texture, 160u, 90u, 1u, 4u);
    }
    assert(memcmp(portraits[0], portraits[1], 160u * 90u * 4u) == 0);
    free(portraits[0]);
    free(portraits[1]);
    set_volumes(smoke, NULL);
    printf("before volumes: without volumes drawn (%u frames: none set, OFF, EMPTY, ORTHOGRAPHIC, split; and a render "
           "into a target) the flagged layers draw as unflagged, in their order, byte for byte\n", cases);
}

/* A quality's frame: the five flagged layers over the ground with the volumes on are the frame without volumes (the
   layers drawn over the ground) with the volumes laid over it at the ground's depth, every pixel; with the same layers
   unflagged (drawn over the volumes, as before) the layers' pixels miss it. */
static void check_before_fogged(SmokeWindow *smoke, LayerScene *scene, FieldTexture *current, FieldTexture *previous,
    uint8_t quality, const char *name) {
    Params params = params_default();
    params.local_lights = true;
    LayerDraw draw;
    layer_params(scene, flagged_layers, FLAGGED_LAYERS, true, &draw, &params);
    set_volumes(smoke, NULL);
    float *layered = present_hdr(smoke, &params, NULL);
    GridCase grid;
    grid_case(&grid, current, previous, quality, true);
    if (quality == BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC) {
        grid.volumes.maximum_opacity = 0.9f;
    }
    set_volumes(smoke, &grid.volumes);
    float *picture = present_hdr(smoke, &params, NULL);
    expect_drawn(smoke, quality, 1u, name);
    FieldContext fields;
    memset(&fields, 0, sizeof(fields));
    fields.textures[0][0] = current;
    fields.textures[0][1] = previous;
    const bool grid_tier = quality >= BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    Grid read = {{0u, 0u, 0u}, NULL, NULL, NULL, NULL, NULL};
    if (grid_tier) {
        read = read_grid(smoke, 0u);
    }
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    float *media = ground_media(smoke, grid_tier ? &read : NULL, &camera, 0u, &fields);
    const Errors flagged = fogged_errors(layered, picture, media, 0u, WIDTH, NULL, NULL);
    /* The control: the layers unflagged, over the volumes. */
    layer_params(scene, flagged_layers, FLAGGED_LAYERS, false, &draw, &params);
    float *over = present_hdr(smoke, &params, NULL);
    const Errors unflagged = fogged_errors(layered, over, media, 0u, WIDTH, NULL, NULL);
    /* The layers' pixels are fogged, and the fog reads on them (they differ from the unflagged frame's). */
    uint32_t layer_pixels = 0u;
    uint32_t layer_differ = 0u;
    double opacity = 0.0;
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            bool covered = false;
            for (uint32_t layer = 0u; layer < FLAGGED_LAYERS; ++layer) {
                covered = covered || layer_covers(&camera, flagged_layers[layer], x, y, 0.1f);
            }
            if (!covered) {
                continue;
            }
            const size_t at = ((size_t)y * WIDTH + x) * 4u;
            layer_pixels += 1u;
            layer_differ += memcmp(&picture[at], &over[at], 3u * sizeof(float)) != 0 ? 1u : 0u;
            opacity = 1.0 - media[at + 3u] > opacity ? 1.0 - media[at + 3u] : opacity;
        }
    }
    printf("%s: %u pixel values against the layered frame times T plus S, worst %.2f of the tolerance, %u outliers "
           "(the layers unflagged: %u outliers, worst %.1f); %u layer pixels, %u differ from the unflagged frame, "
           "opacity up to %.3f over them\n", name, flagged.compared, flagged.worst, flagged.outliers,
        unflagged.outliers, unflagged.worst, layer_pixels, layer_differ, opacity);
    assert(flagged.outliers <= flagged.compared / 1000u);
    assert(unflagged.outliers > 1000u);
    assert(layer_pixels > 3000u && layer_differ > layer_pixels / 2u && opacity > 0.2);
    if (grid_tier) {
        free_grid(&read);
    }
    free(media);
    free(layered);
    free(picture);
    free(over);
    set_volumes(smoke, NULL);
}

/* The order: the flagged layers keep theirs among themselves and draw before every unflagged batch, wherever it stands.
   With the volumes on, [unflagged 4, sand 0, grass 1] and [sand, grass, 4] are the same frame to the byte, and it is
   the layered frame of sand and grass fogged, with 4 drawn over it (its colour times its alpha measured without
   volumes); without volumes [4, 0, 1] is its unflagged twin to the byte and differs from [0, 1, 4]. */
static void check_before_order(SmokeWindow *smoke, LayerScene *scene, FieldTexture *current, FieldTexture *previous) {
    const uint32_t unflagged_first[3] = {LAYER_UNFLAGGED, 0u, 1u};
    const uint32_t unflagged_last[3] = {0u, 1u, LAYER_UNFLAGGED};
    const uint32_t flagged_only[2] = {0u, 1u};
    const uint32_t over_only[1] = {LAYER_UNFLAGGED};
    Params params = params_default();
    params.local_lights = true;
    LayerDraw draw;
    set_volumes(smoke, NULL);
    /* Without volumes. */
    float *ground = present_hdr(smoke, &params, NULL);
    layer_params(scene, over_only, 1u, true, &draw, &params);
    float *ground_over = present_hdr(smoke, &params, NULL);
    layer_params(scene, flagged_only, 2u, true, &draw, &params);
    float *layered = present_hdr(smoke, &params, NULL);
    layer_params(scene, unflagged_first, 3u, true, &draw, &params);
    float *off_first = present_hdr(smoke, &params, NULL);
    layer_params(scene, unflagged_first, 3u, false, &draw, &params);
    float *off_first_plain = present_hdr(smoke, &params, NULL);
    layer_params(scene, unflagged_last, 3u, false, &draw, &params);
    float *off_last_plain = present_hdr(smoke, &params, NULL);
    assert(hdr_differing(off_first, off_first_plain, 0u, WIDTH) == 0u);
    const uint32_t reordered = hdr_differing(off_first_plain, off_last_plain, 0u, WIDTH);
    assert(reordered > 500u);
    /* With the volumes on. */
    GridCase grid;
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &grid.volumes);
    layer_params(scene, unflagged_first, 3u, true, &draw, &params);
    float *on_first = present_hdr(smoke, &params, NULL);
    layer_params(scene, unflagged_last, 3u, true, &draw, &params);
    float *on_last = present_hdr(smoke, &params, NULL);
    layer_params(scene, unflagged_first, 3u, false, &draw, &params);
    float *on_plain = present_hdr(smoke, &params, NULL);
    FieldContext fields;
    memset(&fields, 0, sizeof(fields));
    fields.textures[0][0] = current;
    fields.textures[0][1] = previous;
    Grid read = read_grid(smoke, 0u);
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    float *media = ground_media(smoke, &read, &camera, 0u, &fields);
    const float alpha = layer_colours[LAYER_UNFLAGGED][3];
    Errors errors = {0.0, 0u, 0u};
    Errors plain_errors = {0.0, 0u, 0u};
    for (uint32_t y = 0u; y < HEIGHT; ++y) {
        for (uint32_t x = 0u; x < WIDTH; ++x) {
            const size_t at = ((size_t)y * WIDTH + x) * 4u;
            const bool over = layer_covers(&camera, LAYER_UNFLAGGED, x, y, 0.02f);
            /* (The pixels on 4's edge, whose coverage the CPU can't tell, aside.) */
            if (!over && layer_covers(&camera, LAYER_UNFLAGGED, x, y, -0.02f)) {
                continue;
            }
            for (int channel = 0; channel < 3; ++channel) {
                const size_t c = at + (size_t)channel;
                /* The sand and grass fogged at the ground's depth, then 4 over them by its alpha. */
                const float fogged = layered[c] * media[at + 3u] + media[c];
                const float expected = over
                    ? fogged * (1.0f - alpha) + (ground_over[c] - ground[c] * (1.0f - alpha))
                    : fogged;
                compare_value(&errors, on_first[c], expected, 0.01f, 2.0e-3f, 0.05f);
                if (over) {
                    compare_value(&plain_errors, on_plain[c], expected, 0.01f, 2.0e-3f, 0.05f);
                }
            }
        }
    }
    const uint32_t first_last = hdr_differing(on_first, on_last, 0u, WIDTH);
    printf("before volumes, order: without volumes [4, 0, 1] is its unflagged twin to the byte (%u pixels differ from "
           "[0, 1, 4]); with them [4, 0, 1] and [0, 1, 4] differ in %u pixels, and against sand and grass fogged "
           "with 4 over them: %u values, worst %.2f of the tolerance, %u outliers (all unflagged: %u outliers under "
           "4)\n",
        reordered, first_last, errors.compared, errors.worst, errors.outliers, plain_errors.outliers);
    assert(first_last == 0u);
    assert(errors.outliers <= errors.compared / 1000u);
    assert(plain_errors.outliers > 500u);
    /* The other way round: [grass, sand] in their order too, which differs from [sand, grass] where they overlap. */
    const uint32_t swapped_order[2] = {1u, 0u};
    set_volumes(smoke, NULL);
    layer_params(scene, swapped_order, 2u, true, &draw, &params);
    float *swapped = present_hdr(smoke, &params, NULL);
    set_volumes(smoke, &grid.volumes);
    float *on_swapped = present_hdr(smoke, &params, NULL);
    const Errors swapped_errors = fogged_errors(swapped, on_swapped, media, 0u, WIDTH, NULL, NULL);
    const uint32_t swap_differs = hdr_differing(layered, swapped, 0u, WIDTH);
    printf("before volumes, order: [1, 0] against its own layered frame fogged: worst %.2f of the tolerance, %u "
           "outliers (it differs from [0, 1] in %u pixels without volumes)\n", swapped_errors.worst,
        swapped_errors.outliers, swap_differs);
    assert(swapped_errors.outliers <= swapped_errors.compared / 1000u);
    assert(swap_differs > 200u);
    free(swapped);
    free(on_swapped);
    free_grid(&read);
    free(media);
    free(ground);
    free(ground_over);
    free(layered);
    free(off_first);
    free(off_first_plain);
    free(off_last_plain);
    free(on_first);
    free(on_last);
    free(on_plain);
    set_volumes(smoke, NULL);
}

/* The veil (CHIMERA's abyss veil: an unlit soft particle half a unit over the floor, which it wants fogged at the
   floor's depth): before the volumes it fades against the floor's distance exactly as after them, from its own frame's
   distance pass, which runs before both passes. Each frame with the volumes is drawn right after one with the plate
   over the veil's floor (which leaves the plate's distance in the texture), and every pixel is the frame without
   volumes (the soft fade in it) fogged at the floor's depth: one view and two cameras split down the middle, at LOW and
   ANALYTIC. The fade acts: the veil drawn without SOFT_PARTICLE differs, and so does the frame where it reads the
   plate's distance. */
static void check_before_soft(SmokeWindow *smoke, LayerScene *scene, FieldTexture *current, FieldTexture *previous) {
    const uint32_t veil[1] = {LAYER_VEIL};
    FieldContext fields;
    memset(&fields, 0, sizeof(fields));
    fields.textures[0][0] = current;
    fields.textures[0][1] = previous;
    const uint8_t qualities[2] = {BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC};
    for (uint32_t quality_index = 0u; quality_index < 2u; ++quality_index) {
        const uint8_t quality = qualities[quality_index];
        GridCase grid;
        grid_case(&grid, current, previous, quality, true);
        for (uint32_t split = 0u; split < 2u; ++split) {
            Params params = params_default();
            params.local_lights = true;
            params.split = split == 1u;
            params.view1_offset = 1.0f;
            LayerDraw draw;
            layer_params(scene, veil, 1u, true, &draw, &params);
            set_volumes(smoke, NULL);
            float *layered = present_hdr(smoke, &params, NULL);
            draw.batches[0].surface_variant = BTBH_GPU_SCENE_SURFACE_NONE;
            float *hard = present_hdr(smoke, &params, NULL);
            const uint32_t fading = hdr_differing(layered, hard, 0u, WIDTH);
            layer_params(scene, veil, 1u, true, &draw, &params);
            /* A frame that leaves the plate's distance in the texture, then the frame with the volumes. */
            params.plate = true;
            float *stale = present_hdr(smoke, &params, NULL);
            params.plate = false;
            set_volumes(smoke, &grid.volumes);
            float *picture = present_hdr(smoke, &params, NULL);
            expect_drawn(smoke, quality, split + 1u, "before volumes, the veil");
            Errors errors[2] = {{0.0, 0u, 0u}, {0.0, 0u, 0u}};
            Errors control[2] = {{0.0, 0u, 0u}, {0.0, 0u, 0u}};
            float *media[2] = {NULL, NULL};
            for (uint32_t view = 0u; view <= split; ++view) {
                Grid read = {{0u, 0u, 0u}, NULL, NULL, NULL, NULL, NULL};
                if (quality >= BTBH_GPU_SCENE_VOLUME_QUALITY_LOW) {
                    read = read_grid(smoke, view);
                }
                const SmokeCamera camera = camera_of(view == 0u ? 0.0f : 1.0f, WIDTH, HEIGHT, false);
                media[view] = ground_media(smoke, quality >= BTBH_GPU_SCENE_VOLUME_QUALITY_LOW ? &read : NULL,
                    &camera, view, &fields);
                if (quality >= BTBH_GPU_SCENE_VOLUME_QUALITY_LOW) {
                    free_grid(&read);
                }
            }
            const uint32_t x0[2] = {0u, WIDTH / 2u + 1u};
            const uint32_t x1[2] = {split == 1u ? WIDTH / 2u - 1u : WIDTH, WIDTH};
            for (uint32_t view = 0u; view <= split; ++view) {
                errors[view] = fogged_errors(layered, picture, media[view], x0[view], x1[view], NULL, NULL);
            }
            layer_params(scene, veil, 1u, false, &draw, &params);
            float *over = present_hdr(smoke, &params, NULL);
            for (uint32_t view = 0u; view <= split; ++view) {
                control[view] = fogged_errors(layered, over, media[view], x0[view], x1[view], NULL, NULL);
            }
            printf("before volumes, the soft veil (quality %u, %s): %u pixels fade; against the faded frame fogged at "
                   "the floor's depth worst %.2f / %.2f of the tolerance (%u + %u outliers of %u + %u); unflagged %u + "
                   "%u outliers\n", quality, split == 1u ? "split" : "one view", fading, errors[0].worst,
                errors[1].worst, errors[0].outliers, errors[1].outliers, errors[0].compared, errors[1].compared,
                control[0].outliers, control[1].outliers);
            assert(fading > 500u);
            for (uint32_t view = 0u; view <= split; ++view) {
                assert(errors[view].outliers <= errors[view].compared / 1000u);
            }
            assert(control[0].outliers + control[1].outliers > 500u);
            free(media[0]);
            free(media[1]);
            free(layered);
            free(hard);
            free(stale);
            free(picture);
            free(over);
            set_volumes(smoke, NULL);
        }
    }
}

/* Refraction on a frame that parts its transparent batches: it copies the picture after both passes, so an identity
   refraction (no bend, white, alpha 1) over the layers shows what lies under it, the flagged layers fogged and the
   unflagged quad over them, as the frame without it does; one view and two. A tinted one differs, so it reads the
   copy. */
static void check_before_refraction(SmokeWindow *smoke, LayerScene *scene, FieldTexture *current,
    FieldTexture *previous) {
    GridCase grid;
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &grid.volumes);
    BTBHGPUCustomMesh *mesh = create_quad_grid(smoke->window, -1.5f, -6.0f, 1.5f, -3.0f, 0.6f, 2u, false);
    const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    for (uint32_t split = 0u; split < 2u; ++split) {
        Params params = params_default();
        params.local_lights = true;
        params.split = split == 1u;
        params.view1_offset = 1.0f;
        LayerDraw draw;
        layer_params(scene, all_layers, LAYERS, true, &draw, &params);
        float *under = present_hdr(smoke, &params, NULL);
        BTBHGPUSceneGeometryBatch glass = mesh_batch(mesh, 0u);
        glass.transparency_enabled = 1u;
        glass.surface_variant = BTBH_GPU_SCENE_SURFACE_REFRACT;
        draw.batches[LAYERS] = glass;
        instance(draw.instances[LAYERS], white);
        params.extra_count = LAYERS + 1u;
        float *through = present_hdr(smoke, &params, NULL);
        draw.batches[LAYERS].albedo_red = 128u;
        float *tinted = present_hdr(smoke, &params, NULL);
        Errors errors = {0.0, 0u, 0u};
        for (size_t value = 0u; value < (size_t)WIDTH * HEIGHT * 4u; ++value) {
            if (value % 4u != 3u) {
                compare_value(&errors, through[value], under[value], 0.002f, 5.0e-4f, 0.05f);
            }
        }
        const uint32_t tint_differs = hdr_differing(through, tinted, 0u, WIDTH);
        printf("before volumes, refraction (%s): an identity refraction over the layers against the frame without it: "
               "worst %.2f of the tolerance, %u outliers of %u; tinted it differs in %u pixels\n",
            split == 1u ? "split" : "one view", errors.worst, errors.outliers, errors.compared, tint_differs);
        assert(errors.outliers == 0u);
        assert(tint_differs > 500u);
        free(under);
        free(through);
        free(tinted);
    }
    btbh_gpu_custom_mesh_destroy(mesh);
    set_volumes(smoke, NULL);
}

/* Split views: each view's apply fogs its half with the layers under it, and no pixel by the line takes both views'
   volumes or neither. Two identical cameras split by a line at 0.5 radians (every pixel against view 0's grid, those
   within a pixel of the line apart), and two cameras 3 apart split down the middle (each half against its own view's
   grid). Then one view that draws no volumes (orthographic) beside one that does: its half is the frame with the layers
   unflagged, to the byte, while the other half's flagged layers are fogged. */
static void check_before_views(SmokeWindow *smoke, LayerScene *scene, FieldTexture *current, FieldTexture *previous) {
    FieldContext fields;
    memset(&fields, 0, sizeof(fields));
    fields.textures[0][0] = current;
    fields.textures[0][1] = previous;
    GridCase grid;
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    for (uint32_t shape = 0u; shape < 2u; ++shape) {
        Params params = params_default();
        params.split = true;
        params.local_lights = true;
        params.view1_offset = shape == 0u ? 0.0f : 3.0f;
        params.split_angle = shape == 0u ? 0.5f : 0.0f;
        LayerDraw draw;
        layer_params(scene, flagged_layers, FLAGGED_LAYERS, true, &draw, &params);
        set_volumes(smoke, NULL);
        float *layered = present_hdr(smoke, &params, NULL);
        set_volumes(smoke, &grid.volumes);
        float *picture = present_hdr(smoke, &params, NULL);
        expect_drawn(smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, 2u, "before volumes, split");
        layer_params(scene, flagged_layers, FLAGGED_LAYERS, false, &draw, &params);
        float *over = present_hdr(smoke, &params, NULL);
        if (shape == 0u) {
            Grid read = read_grid(smoke, 0u);
            const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
            float *media = ground_media(smoke, &read, &camera, 0u, &fields);
            float clip[3];
            split_clip(&params, clip);
            Errors band = {0.0, 0u, 0u};
            const Errors all = fogged_errors(layered, picture, media, 0u, WIDTH, clip, &band);
            Errors control_band = {0.0, 0u, 0u};
            const Errors control = fogged_errors(layered, over, media, 0u, WIDTH, clip, &control_band);
            printf("before volumes, split by an angled line: %u values away from it worst %.2f (%u outliers), %u "
                   "within a pixel of it worst %.2f (%u outliers); the layers unflagged: %u outliers\n", all.compared,
                all.worst, all.outliers, band.compared, band.worst, band.outliers, control.outliers +
                control_band.outliers);
            assert(band.compared > 300u && band.outliers == 0u);
            assert(all.outliers <= all.compared / 1000u);
            assert(control.outliers > 1000u);
            free(media);
            free_grid(&read);
        } else {
            Errors halves[2];
            uint32_t control_outliers = 0u;
            for (uint32_t view = 0u; view < 2u; ++view) {
                Grid read = read_grid(smoke, view);
                const SmokeCamera camera = camera_of(view == 0u ? 0.0f : 3.0f, WIDTH, HEIGHT, false);
                float *media = ground_media(smoke, &read, &camera, view, &fields);
                const uint32_t x0 = view == 0u ? 0u : WIDTH / 2u + 1u;
                const uint32_t x1 = view == 0u ? WIDTH / 2u - 1u : WIDTH;
                halves[view] = fogged_errors(layered, picture, media, x0, x1, NULL, NULL);
                control_outliers += fogged_errors(layered, over, media, x0, x1, NULL, NULL).outliers;
                free(media);
                free_grid(&read);
            }
            printf("before volumes, two cameras split down the middle: view 0's half worst %.2f (%u outliers of %u), "
                   "view 1's worst %.2f (%u of %u); the layers unflagged: %u outliers\n", halves[0].worst,
                halves[0].outliers, halves[0].compared, halves[1].worst, halves[1].outliers, halves[1].compared,
                control_outliers);
            for (uint32_t view = 0u; view < 2u; ++view) {
                assert(halves[view].outliers <= halves[view].compared / 1000u);
            }
            assert(control_outliers > 1000u);
        }
        free(layered);
        free(picture);
        free(over);
    }
    /* View 0 orthographic (it draws no volumes), view 1 perspective. */
    Params params = params_default();
    params.split = true;
    params.local_lights = true;
    params.orthographic = true;
    LayerDraw draw;
    set_volumes(smoke, &grid.volumes);
    layer_params(scene, all_layers, LAYERS, true, &draw, &params);
    float *flagged = present_hdr(smoke, &params, NULL);
    BTBHGPUSceneVolumeReport volume_report;
    assert(btbh_gpu_window_scene_volume_report(smoke->window, &volume_report) == BTBH_GPU_OK);
    assert(volume_report.view_count == 1u);
    layer_params(scene, all_layers, LAYERS, false, &draw, &params);
    float *plain = present_hdr(smoke, &params, NULL);
    const uint32_t orthographic_half = hdr_differing(flagged, plain, 0u, WIDTH / 2u - 2u);
    const uint32_t perspective_half = hdr_differing(flagged, plain, WIDTH / 2u + 2u, WIDTH);
    printf("before volumes, a view without volumes beside one with them: %u pixels of its half differ from the "
           "unflagged frame, %u of the other's\n", orthographic_half, perspective_half);
    assert(orthographic_half == 0u && perspective_half > 500u);
    free(flagged);
    free(plain);
    set_volumes(smoke, NULL);
}

/* FSR 3's reactive mask (where the device has FSR 3; jitter off, in a window of its own, so that two frames rasterise
   alike): the flagged layers' pass clears it and marks it, the apply adds the local volumes' marks to it (loaded, not
   cleared), and the transparent pass the rest; each keeps the strongest, so the mask is the frame's with the layers
   unflagged, to the byte, while the picture differs. */
static void check_before_reactive(BTBHGPUDevice *device) {
    (void)SDL_setenv_unsafe("BTBH_FSR3_JITTER", "off", 1);
    SmokeWindow smoke = open_window(device, "BTBH volumes smoke (before volumes, reactive)");
    LayerScene scene;
    layer_scene_create(&smoke, &scene);
    Params params = params_default();
    params.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR3;
    GridCase grid;
    grid_case(&grid, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    grid.volumes.fields[0].density = 0.0f;
    set_volumes(&smoke, &grid.volumes);
    LayerDraw draw;
    layer_params(&scene, all_layers, LAYERS, true, &draw, &params);
    BTBHGPUSceneReport report;
    uint8_t *frame = frame_pixels(&smoke, &params, &report);
    free(frame);
    if (report.upscale_mode != BTBH_GPU_SCENE_UPSCALE_FSR3) {
        printf("before volumes, reactive mask: skipped (no FSR 3 on this device)\n");
    } else {
        uint8_t *masks[2] = {NULL, NULL};
        float *pictures[2] = {NULL, NULL};
        for (uint32_t keep = 0u; keep < 2u; ++keep) {
            layer_params(&scene, all_layers, LAYERS, keep == 0u, &draw, &params);
            pictures[keep] = present_hdr(&smoke, &params, NULL);
            SDL_GPUTexture *field = NULL;
            SDL_GPUTexture *reactive = NULL;
            uint32_t field_width = 0u;
            uint32_t field_height = 0u;
            btbh_gpu_window_scene_distortion_textures(smoke.window, &field, &field_width, &field_height, &reactive);
            assert(reactive != NULL);
            masks[keep] = read_gpu_texture(smoke.window, reactive, WIDTH, HEIGHT, 1u, 1u);
        }
        const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
        uint32_t differ = 0u;
        uint32_t layer_marks = 0u;
        uint32_t volume_marks = 0u;
        for (uint32_t y = 0u; y < HEIGHT; ++y) {
            for (uint32_t x = 0u; x < WIDTH; ++x) {
                const uint8_t value = masks[0][y * WIDTH + x];
                differ += value != masks[1][y * WIDTH + x] ? 1u : 0u;
                bool covered = false;
                for (uint32_t layer = 0u; layer < FLAGGED_LAYERS; ++layer) {
                    covered = covered || layer_covers(&camera, flagged_layers[layer], x, y, 0.1f);
                }
                layer_marks += covered && value > 0u ? 1u : 0u;
                volume_marks += !covered && !layer_covers(&camera, LAYER_UNFLAGGED, x, y, -0.2f) && value > 0u
                    ? 1u : 0u;
            }
        }
        const uint32_t picture_differ = hdr_differing(pictures[0], pictures[1], 0u, WIDTH);
        printf("before volumes, reactive mask: %u of its pixels differ from the frame with the layers unflagged (%u "
               "marked under the flagged layers, %u by the local volumes alone); the pictures differ in %u pixels\n",
            differ, layer_marks, volume_marks, picture_differ);
        assert(differ == 0u && layer_marks > 1000u && volume_marks > 200u && picture_differ > 500u);
        free(masks[0]);
        free(masks[1]);
        free(pictures[0]);
        free(pictures[1]);
    }
    set_volumes(&smoke, NULL);
    layer_scene_destroy(&scene);
    close_window(&smoke);
    (void)SDL_unsetenv_unsafe("BTBH_FSR3_JITTER");
}

/* The refusals: the bit on an opaque batch, on a refracting one and with IN_VOLUMES fails the present (with volumes set
   or not), naming the batch; the prewarm of the same batches passes (the bit dropped); the next present draws. */
static void check_before_refusals(SmokeWindow *smoke, LayerScene *scene) {
    const ShaderSet *set = &shaders;
    uint32_t refused = 0u;
    for (uint32_t with_volumes = 0u; with_volumes < 2u; ++with_volumes) {
        GridCase grid;
        grid_case(&grid, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
        set_volumes(smoke, with_volumes == 1u ? &grid.volumes : NULL);
        for (uint32_t kind = 0u; kind < 3u; ++kind) {
            const uint32_t order[2] = {0u, 3u};
            Params params = params_default();
            LayerDraw draw;
            layer_params(scene, order, 2u, true, &draw, &params);
            BTBHGPUSceneGeometryBatch *batch = &draw.batches[1];
            const char *expected = NULL;
            if (kind == 0u) {
                batch->transparency_enabled = 0u;
                batch->blend_mode = BTBH_GPU_SCENE_BLEND_ALPHA;
                expected = "the opaque pass draws this batch";
            } else if (kind == 1u) {
                batch->surface_variant = BTBH_GPU_SCENE_SURFACE_REFRACT;
                batch->blend_mode = BTBH_GPU_SCENE_BLEND_ALPHA;
                expected = "refracting";
            } else {
                batch->flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES;
                expected = "IN_VOLUMES";
            }
            BTBHGPUSceneReport report;
            BTBHGPUResult result = present(smoke, &params, &report);
            /* (The ground is batch 0 and the sand batch 1: the refused one is batch 2.) */
            if (result != BTBH_GPU_INVALID_ARGUMENT ||
                strstr(report.message, "GPU scene batch 2: flags2 BEFORE_VOLUMES") == NULL ||
                strstr(report.message, expected) == NULL) {
                fprintf(stderr, "before volumes, refusal %u: %d %s\n", kind, (int)result, report.message);
            }
            assert(result == BTBH_GPU_INVALID_ARGUMENT);
            assert(strstr(report.message, "GPU scene batch 2: flags2 BEFORE_VOLUMES") != NULL);
            assert(strstr(report.message, expected) != NULL);
            if (with_volumes == 0u && kind == 0u) {
                printf("before volumes, refused: %s\n", report.message);
            }
            refused += 1u;
            /* The prewarm drops the bit from it. */
            BTBHGPUSceneGeometryBatch batches[3];
            batches[0] = mesh_batch(smoke->ground, 0u);
            batches[1] = draw.batches[0];
            batches[2] = draw.batches[1];
            const BTBHGPUSceneLighting lighting = lighting_of(&params);
            const BTBHGPUScenePost post = post_plain(BTBH_GPU_SCENE_UPSCALE_LINEAR);
            result = btbh_gpu_window_scene_prewarm(smoke->window, set->paths[0], set->paths[1], set->paths[2],
                set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8],
                set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, &lighting, &post, batches, 3u,
                &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "before volumes, the refused kind's prewarm: %s\n", report.message);
            }
            assert(result == BTBH_GPU_OK);
            /* The next present draws (without the bit there). */
            batch->flags2 &= (uint8_t)~(uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES;
            uint8_t *frame = frame_pixels(smoke, &params, &report);
            free(frame);
        }
    }
    set_volumes(smoke, NULL);
    printf("before volumes: %u presents refused (opaque, refracting, with IN_VOLUMES; volumes set or not), naming the "
           "batch; their prewarms passed (the bit dropped); each next present drew\n", refused);
}

/* The lazy creation log's entries since the last report of what a prewarm makes (shaders, pipelines, samplers and
   textures, printed when print); the buffers that grow with a frame's data and the slow calls aren't counted. */
static uint32_t lazy_entries(BTBHGPUWindow *window, bool print) {
    static BTBHGPULazyCreationEntry entries[BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY];
    uint32_t found = 0u;
    uint32_t count = 0u;
    do {
        assert(btbh_gpu_window_lazy_creation_report(window, entries, BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY, &count) ==
            BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            if (entries[index].kind >= BTBH_GPU_LAZY_CREATION_BUFFER) {
                continue;
            }
            if (print) {
                printf("  made: %s\n", entries[index].name);
            }
            found += 1u;
        }
    } while (count == BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY);
    return found;
}

/* The prewarm: no new pipeline. In two fresh windows with the volumes set (LOW), the scene's kinds (the five layers
   with the bit, the soft veil among them, the unflagged quad, an opaque plate, a refracting quad and an IN_VOLUMES
   puff) are prewarmed, one view and two, in the first without the bit and in the second with it on the layers and on
   the three kinds that can't take it (the prewarm drops it there; the puff keeps IN_VOLUMES): both prewarms make the
   same count. Then in each window frames that draw the layers flagged (and the others as they can be drawn), one view
   and two, make nothing. */
static void check_before_prewarm(BTBHGPUDevice *device) {
    const ShaderSet *set = &shaders;
    uint32_t prewarmed[2] = {0u, 0u};
    uint32_t made[2] = {0u, 0u};
    for (uint32_t which = 0u; which < 2u; ++which) {
        SmokeWindow smoke = open_window(device, which == 0u ? "BTBH volumes smoke (before volumes, plain prewarm)" :
            "BTBH volumes smoke (before volumes, flagged prewarm)");
        LayerScene scene;
        layer_scene_create(&smoke, &scene);
        BTBHGPUCustomMesh *extra_meshes[3] = {
            create_quad_grid(smoke.window, 3.0f, -9.0f, 5.0f, -7.0f, 0.6f, 1u, false),
            create_quad_grid(smoke.window, -5.0f, -11.0f, -3.0f, -9.0f, 0.8f, 1u, false),
            create_quad_grid(smoke.window, -1.0f, -12.0f, 1.0f, -10.5f, 1.2f, 1u, false),
        };
        const float extra_colours[3][4] = {
            {0.7f, 0.7f, 0.7f, 1.0f}, {0.9f, 0.9f, 1.0f, 0.5f}, {0.8f, 0.6f, 0.4f, 0.6f},
        };
        GridCase grid;
        grid_case(&grid, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
        set_volumes(&smoke, &grid.volumes);
        /* The frames' batches (the ground, the five quads, the plate, the refracting quad, the puff) and the prewarm's
           (the same, with the bit where `which` says). */
        BTBHGPUSceneGeometryBatch frame_batches[1u + LAYERS + 3u];
        float frame_instances[1u + LAYERS + 3u][24];
        const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        frame_batches[0] = mesh_batch(smoke.ground, 0u);
        instance(frame_instances[0], white);
        for (uint32_t index = 0u; index < LAYERS; ++index) {
            frame_batches[1u + index] = scene.batches[index];
            memcpy(frame_instances[1u + index], scene.instances[index], sizeof(frame_instances[0]));
        }
        for (uint32_t index = 0u; index < 3u; ++index) {
            BTBHGPUSceneGeometryBatch batch = mesh_batch(extra_meshes[index], 0u);
            if (index == 1u) {
                batch.transparency_enabled = 1u;
                batch.surface_variant = BTBH_GPU_SCENE_SURFACE_REFRACT;
            } else if (index == 2u) {
                batch.transparency_enabled = 1u;
                batch.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES;
            }
            frame_batches[1u + LAYERS + index] = batch;
            instance(frame_instances[1u + LAYERS + index], extra_colours[index]);
        }
        const uint32_t batch_count = 1u + LAYERS + 3u;
        for (uint32_t index = 0u; index < batch_count; ++index) {
            frame_batches[index].first_instance = index;
        }
        BTBHGPUSceneGeometryBatch prewarm_batches[1u + LAYERS + 3u];
        memcpy(prewarm_batches, frame_batches, sizeof(prewarm_batches));
        for (uint32_t index = 0u; index < batch_count; ++index) {
            if (which == 0u) {
                prewarm_batches[index].flags2 &= (uint8_t)~(uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES;
            } else if (index > LAYERS) {
                prewarm_batches[index].flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES;
            }
        }
        Params params = params_default();
        params.local_lights = true;
        const BTBHGPUSceneLighting lighting = lighting_of(&params);
        const BTBHGPUScenePost post = post_plain(BTBH_GPU_SCENE_UPSCALE_LINEAR);
        BTBHGPUSceneReport report;
        BTBHGPUResult result = btbh_gpu_window_scene_prewarm(smoke.window, set->paths[0], set->paths[1],
            set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8],
            set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, &lighting, &post, prewarm_batches,
            batch_count, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "before volumes, prewarm: %s\n", report.message);
        }
        assert(result == BTBH_GPU_OK);
        prewarmed[which] = report.prewarm_created_count;
        BTBHGPUSceneView views[2];
        memset(views, 0, sizeof(views));
        const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
        const SmokeCamera second = camera_of(2.0f, WIDTH, HEIGHT, false);
        for (uint32_t index = 0u; index < 2u; ++index) {
            const SmokeCamera *view_camera = index == 0u ? &camera : &second;
            memcpy(views[index].view_projection, view_camera->view_projection, sizeof(views[index].view_projection));
            memcpy(views[index].right, view_camera->right, sizeof(views[index].right));
            memcpy(views[index].up, view_camera->up, sizeof(views[index].up));
            memcpy(views[index].position, view_camera->position, sizeof(views[index].position));
            views[index].clip[0] = index == 0u ? -1.0f : 1.0f;
            views[index].clip[2] = (index == 0u ? 0.5f : -0.5f) * (float)WIDTH;
        }
        result = btbh_gpu_window_scene_prewarm_views(smoke.window, set->paths[0], set->paths[1], set->paths[2],
            set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
            set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, views, 2u, &lighting, &post, prewarm_batches,
            batch_count, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "before volumes, prewarm views: %s\n", report.message);
        }
        assert(result == BTBH_GPU_OK);
        prewarmed[which] += report.prewarm_created_count;
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        (void)lazy_entries(smoke.window, false);
        /* The frames: one view, then two. */
        for (uint32_t split = 0u; split < 2u; ++split) {
            if (split == 0u) {
                result = btbh_gpu_window_scene_present_instances(smoke.window, set->paths[0], set->paths[1],
                    set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7],
                    set->paths[8], set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT,
                    camera.view_projection, camera.right, camera.up, camera.position, &lighting, &post,
                    &frame_instances[0][0], batch_count, batch_count, frame_batches, batch_count, 23u, 41u, 67u, 255u,
                    &report);
            } else {
                BTBHGPUSceneViewReport view_reports[2];
                result = btbh_gpu_window_scene_present_views(smoke.window, set->paths[0], set->paths[1],
                    set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7],
                    set->paths[8], set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, WIDTH, HEIGHT, views, 2u,
                    &lighting, &post, &frame_instances[0][0], batch_count, batch_count, frame_batches, NULL, NULL,
                    batch_count, 23u, 41u, 67u, 255u, view_reports, &report);
            }
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "before volumes, prewarmed frame: %s\n", report.message);
            }
            assert(result == BTBH_GPU_OK);
            expect_drawn(&smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, split + 1u, "before volumes, prewarmed frame");
            BTBHGPUTextureReport copied;
            assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, smoke.frame, &copied) == BTBH_GPU_OK);
        }
        made[which] = lazy_entries(smoke.window, true);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
        set_volumes(&smoke, NULL);
        for (uint32_t index = 0u; index < 3u; ++index) {
            btbh_gpu_custom_mesh_destroy(extra_meshes[index]);
        }
        layer_scene_destroy(&scene);
        close_window(&smoke);
    }
    printf("before volumes, prewarm: without the bit it made %u GPU objects, with it (on the layers, and dropped from "
           "an opaque, a refracting and an IN_VOLUMES batch) %u; the flagged frames after them made %u and %u\n",
        prewarmed[0], prewarmed[1], made[0], made[1]);
    assert(prewarmed[0] > 0u && prewarmed[1] == prewarmed[0]);
    assert(made[0] == 0u && made[1] == 0u);
}

/* Runs: the bit is out of the shared run key, so without volumes drawn a flagged layer continues its unflagged twin's
   run as the twin would (the frame's run draws are its unflagged twin's); with them the two passes keep their own runs
   and the flagged layers before the volumes continue each other's across the unflagged one between them. Every
   continuation is checked under BTBH_GPU_SCENE_RUNS=verify: no mismatch. */
static void check_before_runs(SmokeWindow *smoke) {
    BTBHGPUCustomMesh *meshes[3] = {
        create_quad_grid(smoke->window, -4.0f, -8.0f, -2.0f, -6.0f, LAYER_HEIGHT, 2u, false),
        create_quad_grid(smoke->window, -1.0f, -8.0f, 1.0f, -6.0f, LAYER_HEIGHT, 2u, false),
        create_quad_grid(smoke->window, 2.0f, -8.0f, 4.0f, -6.0f, LAYER_HEIGHT, 2u, false),
    };
    BTBHGPUSceneGeometryBatch batches[3];
    float instances[3][24];
    const float colour[4] = {0.6f, 0.8f, 0.4f, 0.6f};
    for (uint32_t index = 0u; index < 3u; ++index) {
        batches[index] = mesh_batch(meshes[index], 0u);
        batches[index].transparency_enabled = 1u;
        batches[index].flags2 = index == 1u ? 0u : (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES;
        instance(instances[index], colour);
    }
    BTBHGPUSceneGeometryBatch twins[3];
    memcpy(twins, batches, sizeof(twins));
    for (uint32_t index = 0u; index < 3u; ++index) {
        twins[index].flags2 = 0u;
    }
    /* (The smoke's own mode, put back after.) */
    const char *runs_mode = SDL_getenv("BTBH_GPU_SCENE_RUNS");
    char saved_mode[32] = {0};
    const bool had_mode = runs_mode != NULL;
    if (had_mode) {
        (void)snprintf(saved_mode, sizeof(saved_mode), "%s", runs_mode);
    }
    (void)SDL_setenv_unsafe("BTBH_GPU_SCENE_RUNS", "verify", 1);
    BTBHGPUSceneRunVerifyReport before;
    assert(btbh_gpu_window_scene_read_run_verify(smoke->window, &before) != 0u);
    GridCase grid;
    grid_case(&grid, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    uint32_t runs[2][2];
    for (uint32_t volumes = 0u; volumes < 2u; ++volumes) {
        set_volumes(smoke, volumes == 1u ? &grid.volumes : NULL);
        for (uint32_t flagged = 0u; flagged < 2u; ++flagged) {
            for (uint32_t split = 0u; split < 2u; ++split) {
                Params params = params_default();
                params.extra_batches = flagged == 1u ? batches : twins;
                params.extra_instances = &instances[0][0];
                params.extra_count = 3u;
                params.split = split == 1u;
                params.view1_offset = 1.0f;
                BTBHGPUSceneReport report;
                uint8_t *frame = frame_pixels(smoke, &params, &report);
                free(frame);
                BTBHGPUSceneTelemetryReport telemetry;
                assert(btbh_gpu_window_scene_read_telemetry(smoke->window, &telemetry) != 0u);
                if (split == 0u) {
                    runs[volumes][flagged] = telemetry.geometry_run_draw_count;
                }
            }
        }
    }
    BTBHGPUSceneRunVerifyReport after;
    assert(btbh_gpu_window_scene_read_run_verify(smoke->window, &after) != 0u);
    if (had_mode) {
        (void)SDL_setenv_unsafe("BTBH_GPU_SCENE_RUNS", saved_mode, 1);
    } else {
        (void)SDL_unsetenv_unsafe("BTBH_GPU_SCENE_RUNS");
    }
    const uint64_t checked = after.checked_draw_count - before.checked_draw_count;
    const uint64_t mismatches = after.mismatch_count - before.mismatch_count;
    printf("before volumes, runs: one view's run draws without volumes %u flagged, %u unflagged; with them %u flagged "
           "(the flagged pair apart from the unflagged one), %u unflagged; BTBH_GPU_SCENE_RUNS=verify checked %llu run "
           "draws, %llu mismatches\n", runs[0][1], runs[0][0], runs[1][1], runs[1][0], (unsigned long long)checked,
        (unsigned long long)mismatches);
    assert(runs[0][1] == runs[0][0] && runs[0][0] == 2u);
    assert(runs[1][0] == 2u && runs[1][1] == 1u);
    assert(checked > 0u && mismatches == 0u);
    set_volumes(smoke, NULL);
    for (uint32_t index = 0u; index < 3u; ++index) {
        btbh_gpu_custom_mesh_destroy(meshes[index]);
    }
}

static void check_before_volumes(BTBHGPUDevice *device, SmokeWindow *smoke, FieldTexture *current,
    FieldTexture *previous) {
    LayerScene scene;
    layer_scene_create(smoke, &scene);
    check_before_identity(smoke, &scene, current, previous);
    check_before_fogged(smoke, &scene, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, "before volumes (LOW)");
    check_before_fogged(smoke, &scene, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH, "before volumes (HIGH)");
    check_before_fogged(smoke, &scene, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC,
        "before volumes (ANALYTIC)");
    check_before_order(smoke, &scene, current, previous);
    check_before_soft(smoke, &scene, current, previous);
    check_before_refraction(smoke, &scene, current, previous);
    check_before_views(smoke, &scene, current, previous);
    check_before_refusals(smoke, &scene);
    check_before_runs(smoke);
    layer_scene_destroy(&scene);
    check_before_reactive(device);
    check_before_prewarm(device);
}

typedef struct ShaderCopy {
    char from[1100];
    char to[1100];
    uint32_t copied;
    /* (0.20.0) the file left out (its name up to the extension). */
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
    smoke.ground = create_quad_grid(smoke.window, -GROUND_EXTENT, -GROUND_EXTENT, GROUND_EXTENT, GROUND_EXTENT, 0.0f,
        GRID, true);
    smoke.plate = create_quad_grid(smoke.window, -1.5f, -5.0f, 1.5f, -2.0f, 3.0f, 4u, false);
    BTBHGPUTextureReport texture_report;
    smoke.frame = btbh_gpu_window_render_target_create(smoke.window, WIDTH, HEIGHT, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    assert(smoke.frame != NULL);
    smoke.portrait = btbh_gpu_window_render_target_create(smoke.window, 160u, 90u, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    assert(smoke.portrait != NULL);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->frame);
    btbh_gpu_texture_destroy(smoke->portrait);
    btbh_gpu_custom_mesh_destroy(smoke->ground);
    btbh_gpu_custom_mesh_destroy(smoke->plate);
    btbh_gpu_window_destroy(smoke->window);
}

/* Since 0.45.1: a frame whose volume passes would bind a missing object (BTBH_GPU_DEBUG_VOLUME_MISSING=1 pretends one)
   draws as the frame without volumes to the byte, with no pass, says FALLBACK_MISSING with quality OFF, and the present
   succeeds; the next frame without the switch draws them again. At LOW (the grid) and ANALYTIC. */
static void check_missing_fallback(SmokeWindow *smoke, FieldTexture *current, FieldTexture *previous) {
    Params params = params_default();
    BTBHGPUSceneReport report;
    set_volumes(smoke, NULL);
    uint8_t *off = frame_pixels(smoke, &params, &report);
    static const uint8_t qualities[2] = {BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC};
    for (uint32_t index = 0u; index < 2u; ++index) {
        GridCase grid;
        grid_case(&grid, current, previous, qualities[index], true);
        set_volumes(smoke, &grid.volumes);
        uint8_t *frame = frame_pixels(smoke, &params, &report);
        expect_drawn(smoke, qualities[index], 1u, "missing fallback: before");
        assert(differing_pixels(off, frame) > 0u);
        free(frame);
        (void)SDL_setenv_unsafe("BTBH_GPU_DEBUG_VOLUME_MISSING", "1", 1);
        frame = frame_pixels(smoke, &params, &report);
        (void)SDL_unsetenv_unsafe("BTBH_GPU_DEBUG_VOLUME_MISSING");
        BTBHGPUSceneVolumeReport r;
        assert(btbh_gpu_window_scene_volume_report(smoke->window, &r) == BTBH_GPU_OK);
        const uint32_t passes = btbh_gpu_window_scene_volume_passes(smoke->window);
        if (r.fallback_reason != BTBH_GPU_SCENE_VOLUME_FALLBACK_MISSING ||
            r.quality != BTBH_GPU_SCENE_VOLUME_QUALITY_OFF || r.view_count != 0u || passes != 0u ||
            differing_pixels(off, frame) != 0u) {
            fprintf(stderr, "missing fallback (quality %u): fallback %u, quality %u, views %u, passes %u, %u pixels "
                "differ from the frame without volumes\n", qualities[index], r.fallback_reason, r.quality, r.view_count,
                passes, differing_pixels(off, frame));
            assert(false);
        }
        free(frame);
        frame = frame_pixels(smoke, &params, &report);
        expect_drawn(smoke, qualities[index], 1u, "missing fallback: after");
        free(frame);
    }
    set_volumes(smoke, NULL);
    free(off);
    /* SDL's texture create info reads back here, so the check that every sampled texture has SAMPLER usage runs. */
    assert(btbh_gpu_window_scene_volume_info_peek(smoke->window) == 1);
    printf("missing fallback: LOW and ANALYTIC draw as the frame without volumes, FALLBACK_MISSING, no pass\n");
}

/* Since 0.45.1: BTBH_GPU_DEBUG_VOLUME_SLOTS. Set to 0 (the bindings' log alone), every froxel slot on its fallback
   (0x7f) and both passes without their dispatches (0x180), a grid frame still draws its volumes with every pass
   encoded, the present succeeding. (No pixel check: the volumes' history makes consecutive frames differ.) */
static void check_debug_slots(SmokeWindow *smoke, FieldTexture *current, FieldTexture *previous) {
    Params params = params_default();
    BTBHGPUSceneReport report;
    GridCase grid;
    grid_case(&grid, current, previous, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &grid.volumes);
    free(frame_pixels(smoke, &params, &report));
    expect_drawn(smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, 1u, "debug slots: without");
    static const char *const masks[3] = {"0", "0x7f", "0x180"};
    for (uint32_t index = 0u; index < 3u; ++index) {
        (void)SDL_setenv_unsafe("BTBH_GPU_DEBUG_VOLUME_SLOTS", masks[index], 1);
        uint8_t *frame = frame_pixels(smoke, &params, &report);
        (void)SDL_unsetenv_unsafe("BTBH_GPU_DEBUG_VOLUME_SLOTS");
        char what[64];
        (void)snprintf(what, sizeof(what), "debug slots %s", masks[index]);
        expect_drawn(smoke, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, 1u, what);
        free(frame);
    }
    set_volumes(smoke, NULL);
    printf("debug slots: 0, 0x7f and 0x180 draw with every pass encoded\n");
}

static void check_missing_shader(BTBHGPUDevice *device) {
    ShaderCopy copy;
    memset(&copy, 0, sizeof(copy));
    copy.skip = "production_volume_froxel.comp.";
    (void)snprintf(copy.from, sizeof(copy.from), "%s", BTBH_GPU_SMOKE_SHADER_DIR);
    const char *base = SDL_GetPrefPath("btbh", "volumes-smoke");
    assert(base != NULL);
    (void)snprintf(copy.to, sizeof(copy.to), "%sshaders", base);
    SDL_free((void *)base);
    (void)SDL_CreateDirectory(copy.to);
    assert(SDL_EnumerateDirectory(copy.from, copy_shader_file, &copy));
    assert(copy.copied > 20u);
    ShaderSet missing;
    shader_set_in(&missing, copy.to);
    SmokeWindow smoke = open_window(device, "BTBH volumes smoke (missing shader)");
    Params params = params_default();
    params.shaders = &missing;
    BTBHGPUSceneReport report;
    uint8_t *frame = frame_pixels(&smoke, &params, &report);
    free(frame);
    GridCase grid;
    grid_case(&grid, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(&smoke, &grid.volumes);
    const BTBHGPUResult result = present(&smoke, &params, &report);
    /* (The path ends the message: whole, or as much as the report's 255 characters hold.) */
    char froxel_path[1200];
    (void)snprintf(froxel_path, sizeof(froxel_path), "%s/production_volume_froxel.comp", copy.to);
    assert(result == BTBH_GPU_INVALID_ARGUMENT &&
        smoke_message_names(report.message, sizeof(report.message), froxel_path));
    /* The analytic tier needs no compute shader. */
    grid_case(&grid, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, true);
    set_volumes(&smoke, &grid.volumes);
    frame = frame_pixels(&smoke, &params, &report);
    free(frame);
    /* (0.20.0) A global medium capping on its own runs the variants alone: it draws without the plain froxel pass. */
    case_extra_flags = BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
    case_maximum_opacity = 0.25f;
    grid_case(&grid, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(&smoke, &grid.volumes);
    frame = frame_pixels(&smoke, &params, &report);
    free(frame);
    close_window(&smoke);
    /* ... and fails without its integrate variant, naming it; the plain grid draws there. */
    ShaderCopy variant;
    memset(&variant, 0, sizeof(variant));
    variant.skip = "production_volume_integrate_global_cap.comp.";
    (void)snprintf(variant.from, sizeof(variant.from), "%s", BTBH_GPU_SMOKE_SHADER_DIR);
    const char *variant_base = SDL_GetPrefPath("btbh", "volumes-smoke-global-cap");
    assert(variant_base != NULL);
    (void)snprintf(variant.to, sizeof(variant.to), "%sshaders", variant_base);
    SDL_free((void *)variant_base);
    (void)SDL_CreateDirectory(variant.to);
    assert(SDL_EnumerateDirectory(variant.from, copy_shader_file, &variant));
    assert(variant.copied > 20u);
    ShaderSet without_variant;
    shader_set_in(&without_variant, variant.to);
    SmokeWindow other = open_window(device, "BTBH volumes smoke (missing variant)");
    params.shaders = &without_variant;
    set_volumes(&other, &grid.volumes);
    const BTBHGPUResult variant_result = present(&other, &params, &report);
    char variant_path[1200];
    (void)snprintf(variant_path, sizeof(variant_path), "%s/production_volume_integrate_global_cap.comp", variant.to);
    assert(variant_result == BTBH_GPU_INVALID_ARGUMENT &&
        smoke_message_names(report.message, sizeof(report.message), variant_path));
    case_extra_flags = 0u;
    case_maximum_opacity = 0.0f;
    grid_case(&grid, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(&other, &grid.volumes);
    frame = frame_pixels(&other, &params, &report);
    free(frame);
    close_window(&other);
    printf("missing shader: a frame with a grid fails naming production_volume_froxel.comp; ANALYTIC draws; a global "
           "medium capping on its own draws without it and fails without production_volume_integrate_global_cap.comp, "
           "naming it, where the plain grid draws\n");
}

static void check_fallbacks(BTBHGPUDevice *device, SmokeWindow *smoke) {
    /* An orthographic camera draws none. */
    GridCase grid;
    grid_case(&grid, NULL, NULL, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
    set_volumes(smoke, &grid.volumes);
    Params params = params_default();
    params.orthographic = true;
    BTBHGPUSceneReport report;
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    free(frame);
    BTBHGPUSceneVolumeReport volume_report;
    assert(btbh_gpu_window_scene_volume_report(smoke->window, &volume_report) == BTBH_GPU_OK);
    assert(volume_report.quality == BTBH_GPU_SCENE_VOLUME_QUALITY_OFF &&
        volume_report.fallback_reason == BTBH_GPU_SCENE_VOLUME_FALLBACK_ORTHOGRAPHIC);
    set_volumes(smoke, NULL);
    /* No storage textures: ANALYTIC, said so. */
    (void)SDL_setenv_unsafe("BTBH_DEBUG_VOLUMES_NO_STORAGE", "1", 1);
    SmokeWindow fresh = open_window(device, "BTBH volumes smoke (no storage)");
    set_volumes(&fresh, &grid.volumes);
    params = params_default();
    frame = frame_pixels(&fresh, &params, &report);
    free(frame);
    assert(btbh_gpu_window_scene_volume_report(fresh.window, &volume_report) == BTBH_GPU_OK);
    assert(volume_report.quality == BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC &&
        volume_report.fallback_reason == BTBH_GPU_SCENE_VOLUME_FALLBACK_DEVICE);
    /* Local volumes alone, which ANALYTIC can't draw: no pass, but the report keeps DEVICE and ANALYTIC (the setting
       would show at LOW); a setting with nothing says EMPTY. */
    BTBHGPUSceneVolumes local = empty_setting(BTBH_GPU_SCENE_VOLUME_QUALITY_LOW);
    local.volume_count = grid.volumes.volume_count;
    local.volumes = grid.volumes.volumes;
    set_volumes(&fresh, &local);
    frame = frame_pixels(&fresh, &params, &report);
    free(frame);
    assert(btbh_gpu_window_scene_volume_report(fresh.window, &volume_report) == BTBH_GPU_OK);
    assert(volume_report.quality == BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC &&
        volume_report.fallback_reason == BTBH_GPU_SCENE_VOLUME_FALLBACK_DEVICE && volume_report.view_count == 0u &&
        btbh_gpu_window_scene_volume_passes(fresh.window) == 0u);
    const BTBHGPUSceneVolumes nothing = empty_setting(BTBH_GPU_SCENE_VOLUME_QUALITY_LOW);
    set_volumes(&fresh, &nothing);
    frame = frame_pixels(&fresh, &params, &report);
    free(frame);
    expect_empty(&fresh, 0u, "no storage, nothing set");
    (void)SDL_unsetenv_unsafe("BTBH_DEBUG_VOLUMES_NO_STORAGE");
    close_window(&fresh);
    printf("fallbacks: an orthographic camera draws none; without storage textures ANALYTIC runs, said so; local "
           "volumes alone there run no pass and still say DEVICE, nothing at all says EMPTY\n");
}

/* (0.51.0, BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS) the grid case with the option against the reference, at LOW, at HIGH and
   with the global medium capping on its own; and a sheet of mist over the ground, thinner than the slices: down the
   screen its opacity must run without stripes. */
static void check_thin_layers(SmokeWindow *smoke, FieldTexture *current, FieldTexture *previous) {
    Params params = params_default();
    params.local_lights = true;
    BTBHGPUSceneReport report;
    set_volumes(smoke, NULL);
    uint8_t *frame = frame_pixels(smoke, &params, &report);
    float *opaque = read_hdr(smoke);
    free(frame);
    const SmokeCamera camera = camera_of(0.0f, WIDTH, HEIGHT, false);
    FieldContext fields;
    memset(&fields, 0, sizeof(fields));
    fields.textures[0][0] = current;
    fields.textures[0][1] = previous;
    static const char *const names[3] = {"thin layers (LOW)", "thin layers (HIGH)", "thin layers (global cap)"};
    for (uint32_t index = 0u; index < 3u; ++index) {
        case_extra_flags = (uint8_t)(BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS |
            (index == 2u ? BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL : 0u));
        case_maximum_opacity = index == 2u ? 0.25f : 0.0f;
        GridCase grid;
        grid_case(&grid, current, previous,
            index == 1u ? BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH : BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, true);
        set_volumes(smoke, &grid.volumes);
        frame = frame_pixels(smoke, &params, &report);
        float *picture = read_hdr(smoke);
        free(frame);
        Grid read = check_grid(smoke, 0u, &fields, sun_clear, names[index]);
        check_apply(smoke, opaque, picture, &read, &camera, 0u, 0u, WIDTH, &fields, names[index]);
        free_grid(&read);
        free(picture);
    }
    case_extra_flags = 0u;
    case_maximum_opacity = 0.0f;
    /* The mist: a box 0.5 thick over the ground, black, so that the picture is the ground times T. */
    double worst[2] = {0.0, 0.0};
    for (uint32_t option = 0u; option < 2u; ++option) {
        BTBHGPUSceneVolume mist;
        memset(&mist, 0, sizeof(mist));
        mist.shape = BTBH_GPU_SCENE_VOLUME_BOX;
        mist.flags = BTBH_GPU_SCENE_VOLUME_UNLIT;
        mist.center[1] = 0.25f;
        mist.axis_x[0] = 200.0f;
        mist.axis_y[1] = 0.25f;
        mist.axis_z[2] = 200.0f;
        mist.density = 0.5f;
        mist.edge_softness = 0.4f;
        BTBHGPUSceneVolumes volumes;
        memset(&volumes, 0, sizeof(volumes));
        volumes.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
        volumes.flags = (uint8_t)(BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL |
            (option != 0u ? BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS : 0u));
        volumes.near_distance = 1.0f;
        volumes.far_distance = 40.0f;
        volumes.volume_count = 1u;
        volumes.volumes = &mist;
        set_volumes(smoke, &volumes);
        frame = frame_pixels(smoke, &params, &report);
        float *picture = read_hdr(smoke);
        free(frame);
        BTBHVolumeRecord record;
        btbh_volume_pack_record(&mist, &record);
        for (uint32_t y = 0u; y < HEIGHT; ++y) {
            const uint32_t x = WIDTH / 2u;
            float point[3];
            float z = 0.0f;
            assert(ground_hit(&camera, (float)x + 0.5f, (float)y + 0.5f, point, &z));
            double depth = 0.0;
            float way[3] = {point[0] - camera.position[0], point[1] - camera.position[1],
                point[2] - camera.position[2]};
            const double length = sqrt((double)btbh_volume_dot3(way, way));
            for (uint32_t step = 0u; step < 2000u; ++step) {
                const float t = ((float)step + 0.5f) / 2000.0f;
                const float p[3] = {camera.position[0] + way[0] * t, camera.position[1] + way[1] * t,
                    camera.position[2] + way[2] * t};
                float r = 0.0f;
                depth += (double)btbh_volume_shape_weight(&record, p, &r) * 0.5 * length / 2000.0;
            }
            const size_t at = ((size_t)y * WIDTH + x) * 4u;
            assert(opaque[at] > 0.01f);
            const double drawn = 1.0 - (double)picture[at] / (double)opaque[at];
            const double exact = 1.0 - exp(-depth);
            const double error = fabs(drawn - exact) / exact;
            worst[option] = error > worst[option] ? error : worst[option];
        }
        free(picture);
    }
    printf("thin layers: mist 0.5 thick over the ground, down the screen's middle: its opacity is off by up to %.0f %% "
           "without the option, %.1f %% with it\n", 100.0 * worst[0], 100.0 * worst[1]);
    /* (What is left with it is the grid's rows: the ground under the sheet runs 0.7 of a slice from one to the next.) */
    assert(worst[0] > 0.9 && worst[1] < 0.2);
    free(opaque);
    set_volumes(smoke, NULL);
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
    SmokeWindow a = open_window(device, "BTBH volumes smoke A");
    SmokeWindow b = open_window(device, "BTBH volumes smoke B");
    SmokeWindow c = open_window(device, "BTBH volumes smoke C");
    FieldTexture current;
    FieldTexture previous;
    field_create(&a, &current, 40.0f, 44.0f, 14.0f);
    field_create(&a, &previous, 30.0f, 40.0f, 10.0f);
    FieldTexture field_b;
    FieldTexture field_c;
    field_create(&b, &field_b, 40.0f, 44.0f, 14.0f);
    field_create(&c, &field_c, 40.0f, 44.0f, 14.0f);

    check_identity(&a, &current, &previous);
    check_prewarm(&b, &c, &field_b, &field_c);
    check_prewarm_in(&b, &c, &field_b, &field_c);
    check_grid_case(&a, &current, &previous);
    check_thin_layers(&a, &current, &previous);
    check_analytic(&a, &current, &previous);
    check_shadow(&a);
    check_views(&a, &current, &previous);
    check_split_owner(&a, &current, &previous, false);
    check_split_owner(&a, &current, &previous, true);
    check_table_after_puff(&a);
    check_temporal(&a);
    check_pan_history(&a);
    check_in_volumes(&a, &current, &previous);
    check_empty(&a, &current);
    check_empty_toggle(device);
    check_back_to_back(device);
    check_empty_history(device);
    check_asks_start(&a, &current, &previous);
    check_asks_by_height(&a);
    check_asks_light_scale(&a);
    check_asks_light_limit(device, &a);
    check_asks_prewarm(device);
    check_asks_reference_shaders(device);
    check_global_cap(device, &a, &current, &previous);
    check_global_cap_monotone(&a);
    check_global_cap_parity(&a);
    check_global_cap_prewarm(device);
    check_reactive(&b);
    check_setter(&a, &b, &current);
    check_fallbacks(device, &a);
    check_missing_fallback(&a, &current, &previous);
    check_debug_slots(&a, &current, &previous);
    check_missing_shader(device);
    check_before_volumes(device, &a, &current, &previous);

    btbh_gpu_texture_destroy(current.texture);
    btbh_gpu_texture_destroy(previous.texture);
    btbh_gpu_texture_destroy(field_b.texture);
    btbh_gpu_texture_destroy(field_c.texture);
    close_window(&a);
    close_window(&b);
    close_window(&c);
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("volumes smoke passed\n");
    return 0;
}
