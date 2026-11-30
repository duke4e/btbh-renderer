/* BTBH_GPU_SCENE_SURFACE_HASH_FAST (since 0.23.0): the procedural surface noise's fast hash, chosen by
 * BTBHGPUSceneLighting.surface_hash (production_surface.hlsli btbh_detail_hash_tail: the hash's last step).
 *
 * - One tile a feature, lit so that nothing else can differ (no clouds unless the clouds are the feature, dry and by
 *   day unless the wet ground or the windows are), rendered into a target with the default hash and with the fast one,
 *   with the sun's shadow on (production_model_2d_shadows.frag) and off (production_model_unshadowed.frag): the
 *   ground's, the grass's, the paving's and the facade's grain (patterns 1 to 4), the glass panes' shade (pattern 5 by
 *   day), the lit windows (pattern 5 at night with no albedo variation: only its lights can differ), the wet ground's
 *   puddles (pattern 1 with no variation or bump, wet), and the cloud shadows. The fast frame must differ from the
 *   default's in at least the tile's share of texels, so a call site the switch misses fails its tile; the grain tiles
 *   must also read as the same kind of picture (mean within MEAN_LEVELS, spread within SPREAD_RATIO).
 * - The rain's rings: the ground of the puddles' tile in the rain against without it, with either hash; the texels the
 *   rain changes must lie elsewhere with the other hash (their overlap, intersection over union, under
 *   MAX_RING_OVERLAP), so that a switch that missed the rain's hashes (the rings in their places, only the puddles'
 *   strength changed) fails.
 * - The clouds against the CPU reference (src/gpu/btbh_gpu_volumes.h btbh_volume_cloud_light, which the scene, the lit
 *   particles and the volumes all follow): hard-edged clouds over a plain tile, each texel's shadow predicted from its
 *   point on the ground with the hash the lighting asked for must match the frame in at least MIN_CLOUD_AGREEMENT of the
 *   tile's texels, and with the other hash clearly less (MAX_OTHER_AGREEMENT): an inverted switch, in the core or in the
 *   shader, fails here, where every comparison of two frames would pass.
 * - A lit particle sheet under the clouds (production_particle_lit.frag's cloud shadow) and the volumes' fog under them
 *   (production_volume_froxel.comp, a window present: the froxel block's cloud_shape[3] is 1 with the fast hash and 0
 *   without): each must differ between the two hashes.
 * - The debug switch BTBH_GPU_SCENE_FAST_HASH: "1" draws a default lighting with the fast hash, "0" a fast one with the
 *   default, any other value nothing (each frame to the byte the one it stands for), a value with a trailing CR, LF or
 *   space as without it.
 * - The refusal: a surface_hash of BTBH_GPU_SCENE_SURFACE_HASH_COUNT (2) or 255 fails the present, the render into a
 *   target and both prewarms with BTBH_GPU_INVALID_ARGUMENT, as the lighting's other out-of-range values do, and the
 *   window presents with the fast hash after them.
 * - No new pipeline: a window that prewarmed with the default hash makes nothing when it prewarms again or presents
 *   with the fast one (btbh_gpu_creation_stats, the report's prewarm_created_count); a fresh window's prewarm with the
 *   fast hash makes as many objects as one with the default; the same for renders into a target and their prewarm.
 *
 * BTBH_FAST_HASH_SMOKE_DUMP=<dir> writes each tile's default and fast frames as PNGs. It needs a GPU and the production
 * shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_present.h"
#include "btbh_gpu_smoke_meshes.h"
#include "btbh_gpu_internal.h"
#include "btbh_gpu_volumes.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMOKE_SKIP 77
#define WINDOW_WIDTH 160u
#define WINDOW_HEIGHT 90u
#define PICTURE_SIZE 160u
/* The grain tiles' fast frame against the default's: the largest gap between the two means (8-bit levels, over every
   texel's three channels) and how far the spread may move (fast / default within 1 / SPREAD_RATIO .. SPREAD_RATIO). */
#define MEAN_LEVELS 12.0
#define SPREAD_RATIO 1.5
/* The rain's rings: the most their texels may overlap between the two hashes (intersection over union), and the least
   share of the tile they cover. */
#define MAX_RING_OVERLAP 0.25
#define MIN_RING_SHARE 0.01
/* The clouds against the CPU reference: the agreement with the hash asked for, and the most with the other one. */
#define MIN_CLOUD_AGREEMENT 0.95
#define MAX_OTHER_AGREEMENT 0.85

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

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    /* A unit cube wound to be lit on the outside. */
    BTBHGPUCustomMesh *cube;
    /* Where each window frame is copied (the frame's scene is finished by the copy, not a canvas). */
    BTBHGPUTexture *frame;
    /* The pictures' target. */
    BTBHGPUTexture *picture;
} SmokeWindow;

/* A tile's lighting: the clouds (soft or hard-edged), the wet ground, the rain, the night's lit windows. */
enum {
    LIGHT_CLOUDS = 1u,
    LIGHT_HARD_CLOUDS = 2u,
    LIGHT_WET = 4u,
    LIGHT_RAIN = 8u,
    LIGHT_NIGHT = 16u,
};

/* A tile: what it shows, its pattern (detail_parameters), whether it stands as a wall (else it lies as ground), its
   lighting, the share of its texels the two hashes must differ in, and whether it must read the same (the grain). */
typedef struct SmokeTile {
    const char *name;
    float detail[4];
    bool wall;
    uint32_t light;
    double min_share;
    bool same_look;
} SmokeTile;

#define TILE_COUNT 8u
static const SmokeTile tiles[TILE_COUNT] = {
    {"ground", {0.3f, 0.02f, 3.0f, (float)BTBH_GPU_SCENE_DETAIL_GROUND}, false, 0u, 0.25, true},
    {"grass", {0.3f, 0.02f, 3.0f, (float)BTBH_GPU_SCENE_DETAIL_GRASS}, false, 0u, 0.25, true},
    {"paving", {0.3f, 0.02f, 2.0f, (float)BTBH_GPU_SCENE_DETAIL_PAVING}, false, 0u, 0.25, true},
    {"facade", {0.3f, 0.02f, 3.0f, (float)BTBH_GPU_SCENE_DETAIL_FACADE}, true, 0u, 0.25, true},
    {"panes", {0.3f, 0.0f, 3.0f, (float)BTBH_GPU_SCENE_DETAIL_GLASS}, true, 0u, 0.25, true},
    {"windows", {0.0f, 0.6f, 3.0f, (float)BTBH_GPU_SCENE_DETAIL_GLASS}, true, LIGHT_NIGHT, 0.05, false},
    {"puddles", {0.0f, 0.0f, 3.0f, (float)BTBH_GPU_SCENE_DETAIL_GROUND}, false, LIGHT_WET, 0.05, false},
    {"clouds", {0.0f, 0.0f, 0.0f, (float)BTBH_GPU_SCENE_DETAIL_NONE}, false, LIGHT_CLOUDS, 0.25, false},
};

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
    float forward[3];
    float fov_y;
} SmokeCamera;

/* A camera at `eye` looking at `centre`: a perspective one of `fov_y` radians, or `projection` when given. */
static SmokeCamera look_at(const float eye[3], const float centre[3], float fov_y, const float projection[16]) {
    SmokeCamera camera;
    memset(&camera, 0, sizeof(camera));
    float forward[3] = {centre[0] - eye[0], centre[1] - eye[1], centre[2] - eye[2]};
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
    memcpy(camera.forward, forward, sizeof(forward));
    camera.fov_y = fov_y;
    return camera;
}

/* The sun's direction of travel: from (3, 8, 2). */
static const float sun_from[3] = {3.0f, 8.0f, 2.0f};

/* The sun (its map's box 16 x 16 units round the origin, 29 deep, when `shadows`), the features `light` asks for and
   `hash`. The clouds: a cloud about 2.5 units across, 6 up, half the sky; hard-edged and taking the whole sun with
   LIGHT_HARD_CLOUDS. The wet ground soaked; the rain a downpour; the night's windows at 2. */
static BTBHGPUSceneLighting smoke_lighting(bool shadows, uint32_t light, uint8_t hash) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    lighting.ambient_red = 1.0f;
    lighting.ambient_green = 1.0f;
    lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = 0.3f;
    lighting.directional_energy = 2.5f;
    lighting.directional_red = 1.0f;
    lighting.directional_green = 0.95f;
    lighting.directional_blue = 0.9f;
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    lighting.spot_outer_cutoff = 0.0f;
    lighting.directional_x = -sun_from[0];
    lighting.directional_y = -sun_from[1];
    lighting.directional_z = -sun_from[2];
    if (shadows) {
        const float centre[3] = {0.0f, 0.0f, 0.0f};
        const float rcp = 1.0f / 8.0f;
        const float range = 1.0f / (1.0f - 30.0f);
        const float orthographic[16] = {
            rcp, 0.0f, 0.0f, 0.0f,
            0.0f, rcp, 0.0f, 0.0f,
            0.0f, 0.0f, range, 0.0f,
            0.0f, 0.0f, range * 1.0f, 1.0f,
        };
        const SmokeCamera sun = look_at(sun_from, centre, 1.0f, orthographic);
        memcpy(
            lighting.directional_shadow_view_projection,
            sun.view_projection,
            sizeof(lighting.directional_shadow_view_projection)
        );
        lighting.directional_shadow_enabled = 1u;
        lighting.directional_shadow_softness = 1.0f;
    }
    if ((light & (LIGHT_CLOUDS | LIGHT_HARD_CLOUDS)) != 0u) {
        const bool hard = (light & LIGHT_HARD_CLOUDS) != 0u;
        lighting.cloud_strength = hard ? 1.0f : 0.6f;
        lighting.cloud_coverage = 0.5f;
        lighting.cloud_softness = hard ? 0.01f : 0.08f;
        lighting.cloud_frequency = 0.4f;
        lighting.cloud_height = 6.0f;
        lighting.cloud_offset[0] = 0.3f;
        lighting.cloud_offset[1] = 0.7f;
    }
    if ((light & LIGHT_WET) != 0u) {
        lighting.surface_wetness = 1.0f;
    }
    if ((light & LIGHT_RAIN) != 0u) {
        lighting.rain = 1.0f;
    }
    if ((light & LIGHT_NIGHT) != 0u) {
        lighting.window_glow = 2.0f;
    }
    lighting.surface_hash = hash;
    return lighting;
}

static BTBHGPUScenePost smoke_post(void) {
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

/* Instances: 16 floats of transform (column-major), colour, custom. */
static void instance(float out[24], float x, float y, float z, float sx, float sy, float sz, const float colour[4]) {
    memset(out, 0, 24 * sizeof(float));
    out[0] = sx;
    out[5] = sy;
    out[10] = sz;
    out[12] = x;
    out[13] = y;
    out[14] = z;
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4 * sizeof(float));
}

static BTBHGPUSceneGeometryBatch cube_batch(BTBHGPUCustomMesh *cube, uint32_t first, const float detail[4]) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = cube;
    batch.material_slot = -1;
    batch.first_instance = first;
    batch.instance_count = 1u;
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
    memcpy(batch.detail_parameters, detail, sizeof(batch.detail_parameters));
    /* (The rain's rings mid-cycle.) */
    batch.surface_time = 2.3f;
    return batch;
}

/* A unit cube (-0.5..0.5), 24 floats a vertex: position, normal, uv, tangent, colour, joints, weights; wound so that the
   renderer lights its outsides. */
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

/* Pipelines made since `before` (a prewarm's report counts them, and its samplers, textures and buffers, not the
   shaders it loads). */
static uint64_t pipelines_made_since(const BTBHGPUCreationStats *before) {
    const BTBHGPUCreationStats now = creation_stats();
    return (now.graphics_pipelines - before->graphics_pipelines) + (now.compute_pipelines - before->compute_pipelines);
}

/* One tile's scene: a 6 x 6 tile lying at the origin, its top at y = 0 (seen from (0, 7, 3)), or a wall 6 wide and 4
   high standing on it (seen from (0.5, 2.2, 7)); a lit particle sheet (`particle`) 6 x 6 at y = 0.5 alone. The pipeline
   checks' scene (tile NULL): the paving and the glass wall together. */
typedef struct SmokeScene {
    SmokeCamera camera;
    float instances[2][24];
    BTBHGPUSceneGeometryBatch batches[2];
    uint32_t batch_count;
} SmokeScene;

static const float ground_eye[3] = {0.0f, 7.0f, 3.0f};
static const float ground_fov = 0.75f;

static SmokeScene smoke_scene(const SmokeWindow *smoke, const SmokeTile *tile) {
    SmokeScene scene;
    memset(&scene, 0, sizeof(scene));
    const float stone[4] = {0.62f, 0.6f, 0.56f, 1.0f};
    const float glass[4] = {0.45f, 0.55f, 0.65f, 1.0f};
    if (tile == NULL) {
        const float eye[3] = {0.5f, 6.0f, 9.0f};
        const float centre[3] = {0.0f, 1.0f, 0.0f};
        scene.camera = look_at(eye, centre, 0.8f, NULL);
        instance(scene.instances[0], 0.0f, -0.05f, 0.0f, 6.0f, 0.1f, 6.0f, stone);
        instance(scene.instances[1], 0.0f, 2.0f, -1.0f, 6.0f, 4.0f, 0.2f, glass);
        scene.batches[0] = cube_batch(smoke->cube, 0u, tiles[2].detail);
        scene.batches[1] = cube_batch(smoke->cube, 1u, tiles[4].detail);
        scene.batch_count = 2u;
        return scene;
    }
    if (tile->wall) {
        const float eye[3] = {0.5f, 2.2f, 7.0f};
        const float centre[3] = {0.0f, 2.0f, 0.0f};
        scene.camera = look_at(eye, centre, 0.7f, NULL);
        instance(
            scene.instances[0], 0.0f, 2.0f, 0.0f, 6.0f, 4.0f, 0.2f,
            tile->detail[3] == (float)BTBH_GPU_SCENE_DETAIL_GLASS ? glass : stone
        );
    } else {
        const float centre[3] = {0.0f, 0.0f, 0.0f};
        scene.camera = look_at(ground_eye, centre, ground_fov, NULL);
        instance(scene.instances[0], 0.0f, -0.05f, 0.0f, 6.0f, 0.1f, 6.0f, stone);
    }
    scene.batches[0] = cube_batch(smoke->cube, 0u, tile->detail);
    scene.batch_count = 1u;
    return scene;
}

/* The lit particle sheet: a flat box 6 x 6 at y = 0.5, lit (BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE), opaque in its colour,
   over the background alone. */
static SmokeScene particle_scene(const SmokeWindow *smoke) {
    SmokeScene scene;
    memset(&scene, 0, sizeof(scene));
    const float white[4] = {0.9f, 0.85f, 0.8f, 1.0f};
    const float centre[3] = {0.0f, 0.0f, 0.0f};
    scene.camera = look_at(ground_eye, centre, ground_fov, NULL);
    instance(scene.instances[0], 0.0f, 0.5f, 0.0f, 6.0f, 0.02f, 6.0f, white);
    const float none[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    BTBHGPUSceneGeometryBatch batch = cube_batch(smoke->cube, 0u, none);
    batch.surface_variant = BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE;
    batch.transparency_enabled = 1u;
    batch.blend_mode = BTBH_GPU_SCENE_BLEND_ALPHA;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
    batch.normal_scale = 0.0f;
    batch.spot_shadow_visible = 0u;
    scene.batches[0] = batch;
    scene.batch_count = 1u;
    return scene;
}

static BTBHGPUResult render_picture(
    SmokeWindow *smoke,
    const SmokeScene *scene,
    const BTBHGPUSceneLighting *lighting,
    BTBHGPUSceneReport *report
) {
    const BTBHGPUScenePost post = smoke_post();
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
        lighting,
        &post,
        &scene->instances[0][0],
        scene->batch_count,
        scene->batch_count,
        scene->batches,
        NULL,
        NULL,
        scene->batch_count,
        20u, 24u, 30u, 255u,
        report
    );
}

static uint8_t *picture(SmokeWindow *smoke, const SmokeScene *scene, const BTBHGPUSceneLighting *lighting) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = render_picture(smoke, scene, lighting, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "picture: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    assert(report.drawable_width == PICTURE_SIZE && report.drawable_height == PICTURE_SIZE);
    return read_texture(smoke->window, smoke->picture);
}

static void dump(const char *name, const uint8_t *pixels, uint32_t width, uint32_t height) {
    const char *directory = getenv("BTBH_FAST_HASH_SMOKE_DUMP");
    if (directory == NULL) {
        return;
    }
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s.png", directory, name);
    (void)btbh_gpu_write_png_rgba8(path, width, height, pixels);
}

/* The mean and the standard deviation of a frame's channels (8-bit levels, every texel's three). */
static void frame_statistics(const uint8_t *pixels, double *mean, double *spread) {
    const uint32_t count = PICTURE_SIZE * PICTURE_SIZE * 3u;
    double sum = 0.0;
    double squares = 0.0;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const double value = (double)pixels[index * 4u + channel];
            sum += value;
            squares += value * value;
        }
    }
    *mean = sum / (double)count;
    *spread = sqrt(fmax(squares / (double)count - *mean * *mean, 0.0));
}

/* The texels of `texel_count` (4 bytes each) where two frames differ in a channel by more than `threshold` levels. */
static uint32_t differing_texels(const uint8_t *a, const uint8_t *b, uint32_t texel_count, int threshold) {
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < texel_count; ++index) {
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            if (abs((int)a[index * 4u + channel] - (int)b[index * 4u + channel]) > threshold) {
                count += 1u;
                break;
            }
        }
    }
    return count;
}

/* One tile with the shadow on or off: the default hash's frame and the fast one's, compared. */
static void check_tile(SmokeWindow *smoke, const SmokeTile *tile, bool shadows) {
    const SmokeScene scene = smoke_scene(smoke, tile);
    const BTBHGPUSceneLighting default_lighting =
        smoke_lighting(shadows, tile->light, (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_DEFAULT);
    const BTBHGPUSceneLighting fast_lighting =
        smoke_lighting(shadows, tile->light, (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_FAST);
    uint8_t *standard = picture(smoke, &scene, &default_lighting);
    uint8_t *fast = picture(smoke, &scene, &fast_lighting);
    /* (Both again: the frames are repeatable, so what differs below is the hash.) */
    uint8_t *standard_again = picture(smoke, &scene, &default_lighting);
    uint8_t *fast_again = picture(smoke, &scene, &fast_lighting);
    const uint32_t texels = PICTURE_SIZE * PICTURE_SIZE;
    assert(memcmp(standard, standard_again, (size_t)texels * 4u) == 0);
    assert(memcmp(fast, fast_again, (size_t)texels * 4u) == 0);
    const uint32_t differing = differing_texels(standard, fast, texels, 0);
    double standard_mean;
    double standard_spread;
    double fast_mean;
    double fast_spread;
    frame_statistics(standard, &standard_mean, &standard_spread);
    frame_statistics(fast, &fast_mean, &fast_spread);
    printf(
        "%s, shadow %s: %u of %u texels differ (at least %.0f %%); mean %.2f against %.2f, spread %.2f against %.2f\n",
        tile->name,
        shadows ? "on" : "off",
        differing,
        texels,
        tile->min_share * 100.0,
        fast_mean,
        standard_mean,
        fast_spread,
        standard_spread
    );
    (void)fflush(stdout);
    char name[96];
    (void)snprintf(name, sizeof(name), "%s-%s-default", tile->name, shadows ? "shadow" : "noshadow");
    dump(name, standard, PICTURE_SIZE, PICTURE_SIZE);
    (void)snprintf(name, sizeof(name), "%s-%s-fast", tile->name, shadows ? "shadow" : "noshadow");
    dump(name, fast, PICTURE_SIZE, PICTURE_SIZE);
    assert((double)differing >= tile->min_share * (double)texels);
    if (tile->same_look) {
        assert(fabs(fast_mean - standard_mean) <= MEAN_LEVELS);
        assert(fast_spread <= standard_spread * SPREAD_RATIO && fast_spread * SPREAD_RATIO >= standard_spread);
    }
    free(standard);
    free(fast);
    free(standard_again);
    free(fast_again);
}

/* The rain's rings: the puddles' tile in the rain against without it, with either hash. The texels the rain changes (by
   more than 3 levels) lie elsewhere with the other hash. */
static void check_rain(SmokeWindow *smoke) {
    const SmokeTile *tile = &tiles[6];
    const SmokeScene scene = smoke_scene(smoke, tile);
    const uint32_t texels = PICTURE_SIZE * PICTURE_SIZE;
    uint8_t *masks[2];
    uint32_t covered[2];
    for (uint32_t index = 0u; index < 2u; ++index) {
        const uint8_t hash = index == 0u ? (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_DEFAULT
                                         : (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_FAST;
        const BTBHGPUSceneLighting dry = smoke_lighting(true, LIGHT_WET, hash);
        const BTBHGPUSceneLighting rainy = smoke_lighting(true, LIGHT_WET | LIGHT_RAIN, hash);
        uint8_t *without = picture(smoke, &scene, &dry);
        uint8_t *with = picture(smoke, &scene, &rainy);
        masks[index] = calloc(texels, 1u);
        assert(masks[index] != NULL);
        covered[index] = 0u;
        for (uint32_t texel = 0u; texel < texels; ++texel) {
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                if (abs((int)without[texel * 4u + channel] - (int)with[texel * 4u + channel]) > 3) {
                    masks[index][texel] = 1u;
                    covered[index] += 1u;
                    break;
                }
            }
        }
        dump(index == 0u ? "rain-default" : "rain-fast", with, PICTURE_SIZE, PICTURE_SIZE);
        free(without);
        free(with);
    }
    uint32_t both = 0u;
    uint32_t either = 0u;
    for (uint32_t texel = 0u; texel < texels; ++texel) {
        both += masks[0][texel] & masks[1][texel];
        either += masks[0][texel] | masks[1][texel];
    }
    const double overlap = either > 0u ? (double)both / (double)either : 1.0;
    printf(
        "rain: the rings cover %u (default) and %u (fast) of %u texels, overlapping %.3f (at most %.2f)\n",
        covered[0],
        covered[1],
        texels,
        overlap,
        MAX_RING_OVERLAP
    );
    (void)fflush(stdout);
    assert((double)covered[0] >= MIN_RING_SHARE * (double)texels);
    assert((double)covered[1] >= MIN_RING_SHARE * (double)texels);
    assert(overlap <= MAX_RING_OVERLAP);
    free(masks[0]);
    free(masks[1]);
}

/* A texel's ray from the ground tile's camera onto y = 0: false when it misses the tile (or `flip`: the rows counted
   from the bottom). */
static bool ground_point(const SmokeCamera *camera, uint32_t x, uint32_t y, bool flip, float point[3]) {
    const float scale = tanf(0.5f * camera->fov_y);
    const float u = (((float)x + 0.5f) / (float)PICTURE_SIZE * 2.0f - 1.0f) * scale;
    float v = (1.0f - ((float)y + 0.5f) / (float)PICTURE_SIZE * 2.0f) * scale;
    if (flip) {
        v = -v;
    }
    float direction[3];
    for (int axis = 0; axis < 3; ++axis) {
        direction[axis] = camera->forward[axis] + u * camera->right[axis] + v * camera->up[axis];
    }
    if (direction[1] >= -1.0e-4f) {
        return false;
    }
    const float t = -camera->position[1] / direction[1];
    point[0] = camera->position[0] + t * direction[0];
    point[1] = 0.0f;
    point[2] = camera->position[2] + t * direction[2];
    /* (A margin inside the tile's 3-unit half-width.) */
    return fabsf(point[0]) < 2.8f && fabsf(point[2]) < 2.8f;
}

/* The clouds against the CPU reference: hard-edged clouds taking the whole sun over a plain tile; per texel on the
   tile, shaded (darker than halfway between the tile's darkest and brightest) against the reference's prediction with
   either hash. */
static void check_clouds_reference(SmokeWindow *smoke) {
    const SmokeTile *tile = &tiles[7];
    const SmokeScene scene = smoke_scene(smoke, tile);
    const uint32_t texels = PICTURE_SIZE * PICTURE_SIZE;
    for (uint32_t asked = 0u; asked < 2u; ++asked) {
        const BTBHGPUSceneLighting lighting = smoke_lighting(
            false,
            LIGHT_HARD_CLOUDS,
            asked == 0u ? (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_DEFAULT : (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_FAST
        );
        uint8_t *frame = picture(smoke, &scene, &lighting);
        dump(asked == 0u ? "clouds-reference-default" : "clouds-reference-fast", frame, PICTURE_SIZE, PICTURE_SIZE);
        int darkest = 255 * 3;
        int brightest = 0;
        for (uint32_t texel = 0u; texel < texels; ++texel) {
            const int sum = frame[texel * 4u] + frame[texel * 4u + 1u] + frame[texel * 4u + 2u];
            darkest = sum < darkest ? sum : darkest;
            brightest = sum > brightest ? sum : brightest;
        }
        const int middle = (darkest + brightest) / 2;
        /* The reference's block, as the core packs it for the froxel pass. */
        BTBHVolumeFroxelUniforms u;
        memset(&u, 0, sizeof(u));
        u.sun_direction_energy[0] = lighting.directional_x;
        u.sun_direction_energy[1] = lighting.directional_y;
        u.sun_direction_energy[2] = lighting.directional_z;
        u.cloud_controls[0] = lighting.cloud_offset[0];
        u.cloud_controls[1] = lighting.cloud_offset[1];
        u.cloud_controls[2] = lighting.cloud_frequency;
        u.cloud_controls[3] = lighting.cloud_strength;
        u.cloud_shape[0] = lighting.cloud_coverage;
        u.cloud_shape[1] = lighting.cloud_softness;
        u.cloud_shape[2] = lighting.cloud_height;
        double agreement[2][2] = {{0.0, 0.0}, {0.0, 0.0}};
        uint32_t counted[2] = {0u, 0u};
        for (uint32_t flip = 0u; flip < 2u; ++flip) {
            for (uint32_t y = 0u; y < PICTURE_SIZE; ++y) {
                for (uint32_t x = 0u; x < PICTURE_SIZE; ++x) {
                    float point[3];
                    if (!ground_point(&scene.camera, x, y, flip != 0u, point)) {
                        continue;
                    }
                    const uint8_t *texel = &frame[(y * PICTURE_SIZE + x) * 4u];
                    const bool shaded = texel[0] + texel[1] + texel[2] < middle;
                    counted[flip] += 1u;
                    for (uint32_t hash = 0u; hash < 2u; ++hash) {
                        u.cloud_shape[3] = (float)hash;
                        const bool predicted = btbh_volume_cloud_light(&u, point) < 0.5f;
                        agreement[flip][hash] += predicted == shaded ? 1.0 : 0.0;
                    }
                }
            }
            for (uint32_t hash = 0u; hash < 2u; ++hash) {
                agreement[flip][hash] /= (double)(counted[flip] > 0u ? counted[flip] : 1u);
            }
        }
        /* (The rows' order on screen: the one in which the hash asked for agrees best.) */
        const uint32_t flip = agreement[1][asked] > agreement[0][asked] ? 1u : 0u;
        printf(
            "clouds against the CPU reference, %s hash asked: %u texels on the tile, %.4f agree with the default hash's "
            "prediction, %.4f with the fast one's (rows %s)\n",
            asked == 0u ? "default" : "fast",
            counted[flip],
            agreement[flip][0],
            agreement[flip][1],
            flip != 0u ? "bottom up" : "top down"
        );
        (void)fflush(stdout);
        assert(counted[flip] > texels / 4u);
        assert(agreement[flip][asked] >= MIN_CLOUD_AGREEMENT);
        assert(agreement[flip][1u - asked] <= MAX_OTHER_AGREEMENT);
        free(frame);
    }
}

/* A lit particle sheet under the clouds: its sun's share takes the hash too (production_particle_lit.frag). */
static void check_particle(SmokeWindow *smoke) {
    const SmokeScene scene = particle_scene(smoke);
    const BTBHGPUSceneLighting standard_lighting =
        smoke_lighting(true, LIGHT_CLOUDS, (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_DEFAULT);
    const BTBHGPUSceneLighting fast_lighting =
        smoke_lighting(true, LIGHT_CLOUDS, (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_FAST);
    uint8_t *standard = picture(smoke, &scene, &standard_lighting);
    uint8_t *fast = picture(smoke, &scene, &fast_lighting);
    const uint32_t texels = PICTURE_SIZE * PICTURE_SIZE;
    const uint32_t differing = differing_texels(standard, fast, texels, 0);
    printf("lit particle sheet under the clouds: %u of %u texels differ between the hashes\n", differing, texels);
    (void)fflush(stdout);
    dump("particle-default", standard, PICTURE_SIZE, PICTURE_SIZE);
    dump("particle-fast", fast, PICTURE_SIZE, PICTURE_SIZE);
    assert((double)differing >= 0.2 * (double)texels);
    free(standard);
    free(fast);
}

/* A window frame of `scene` with `lighting` (post FSR 1 at half the window), finished by a copy into the window's frame
   texture. */
static BTBHGPUResult present_scene(SmokeWindow *smoke, const SmokeScene *scene, const BTBHGPUSceneLighting *lighting) {
    BTBHGPUScenePost post = smoke_post();
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR1;
    BTBHGPUSceneReport report;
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
        lighting,
        &post,
        &scene->instances[0][0],
        scene->batch_count,
        scene->batch_count,
        scene->batches,
        scene->batch_count,
        20u, 24u, 30u, 255u,
        &report
    );
    if (result == BTBH_GPU_OK) {
        BTBHGPUTextureReport copied;
        assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    } else {
        fprintf(stderr, "present: %s\n", report.message);
    }
    return result;
}

/* The volumes' fog under the clouds (the froxel pass's sun share): a camera looking level into a uniform medium with
   nothing but the sky behind it, so that only the fog can differ between the hashes; the froxel block's word is 1 with
   the fast hash and 0 without. */
static void check_volumes(SmokeWindow *smoke) {
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    volumes.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL;
    volumes.near_distance = 0.5f;
    volumes.far_distance = 30.0f;
    volumes.global_albedo[0] = 1.0f;
    volumes.global_albedo[1] = 1.0f;
    volumes.global_albedo[2] = 1.0f;
    volumes.global_density = 0.15f;
    volumes.global_phase_g = 0.3f;
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volumes(smoke->window, &volumes, &report) == BTBH_GPU_OK);
    SmokeScene scene;
    memset(&scene, 0, sizeof(scene));
    const float eye[3] = {0.0f, 2.0f, 8.0f};
    const float centre[3] = {0.0f, 1.5f, -10.0f};
    scene.camera = look_at(eye, centre, 0.9f, NULL);
    const float grey[4] = {0.5f, 0.5f, 0.5f, 1.0f};
    /* (A batch out of sight: the frame needs one.) */
    instance(scene.instances[0], 0.0f, -60.0f, 0.0f, 1.0f, 1.0f, 1.0f, grey);
    const float none[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    scene.batches[0] = cube_batch(smoke->cube, 0u, none);
    scene.batch_count = 1u;
    const uint32_t texels = WINDOW_WIDTH * WINDOW_HEIGHT;
    uint8_t *frames[2];
    float words[2];
    for (uint32_t index = 0u; index < 2u; ++index) {
        const BTBHGPUSceneLighting lighting = smoke_lighting(
            false,
            LIGHT_CLOUDS,
            index == 0u ? (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_DEFAULT : (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_FAST
        );
        assert(present_scene(smoke, &scene, &lighting) == BTBH_GPU_OK);
        assert(present_scene(smoke, &scene, &lighting) == BTBH_GPU_OK);
        frames[index] = read_texture(smoke->window, smoke->frame);
        const BTBHVolumeFroxelUniforms *froxel = NULL;
        const BTBHVolumeIntegrateUniforms *integrate = NULL;
        const BTBHVolumeApplyUniforms *apply = NULL;
        const BTBHVolumeAnalyticUniforms *analytic = NULL;
        const BTBHVolumeRecord *records = NULL;
        btbh_gpu_window_scene_volume_blocks(smoke->window, 0u, &froxel, &integrate, &apply, &analytic, &records);
        assert(froxel != NULL);
        words[index] = froxel->cloud_shape[3];
    }
    const uint32_t differing = differing_texels(frames[0], frames[1], texels, 0);
    printf(
        "volumes under the clouds: the froxel block's word %.0f (default) and %.0f (fast); %u of %u pixels differ\n",
        (double)words[0],
        (double)words[1],
        differing,
        texels
    );
    (void)fflush(stdout);
    dump("volumes-default", frames[0], WINDOW_WIDTH, WINDOW_HEIGHT);
    dump("volumes-fast", frames[1], WINDOW_WIDTH, WINDOW_HEIGHT);
    assert(words[0] == 0.0f && words[1] == 1.0f);
    assert((double)differing >= 0.05 * (double)texels);
    free(frames[0]);
    free(frames[1]);
    memset(&volumes, 0, sizeof(volumes));
    assert(btbh_gpu_window_scene_set_volumes(smoke->window, &volumes, &report) == BTBH_GPU_OK);
}

/* The debug switch BTBH_GPU_SCENE_FAST_HASH: "1" draws a default lighting with the fast hash, "0" a fast one with the
   default, to the byte, also with a trailing CR, LF or space; a value other than "0" and "1" leaves the lighting's. */
static void check_switch(SmokeWindow *smoke) {
    SDL_Environment *environment = SDL_GetEnvironment();
    const SmokeScene scene = smoke_scene(smoke, &tiles[2]);
    const BTBHGPUSceneLighting default_lighting = smoke_lighting(true, 0u, (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_DEFAULT);
    const BTBHGPUSceneLighting fast_lighting = smoke_lighting(true, 0u, (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_FAST);
    uint8_t *standard = picture(smoke, &scene, &default_lighting);
    uint8_t *fast = picture(smoke, &scene, &fast_lighting);
    const size_t bytes = (size_t)PICTURE_SIZE * PICTURE_SIZE * 4u;
    assert(memcmp(standard, fast, bytes) != 0);
    static const struct {
        const char *value;
        int expect;   /* 1 the fast hash whatever the lighting asks, 0 the default, -1 the lighting's */
    } cases[] = {
        {"1", 1}, {"1\r\n", 1}, {"1 ", 1}, {"0", 0}, {"0\r", 0}, {"yes", -1}, {"10", -1},
    };
    for (uint32_t index = 0u; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_FAST_HASH", cases[index].value, true));
        uint8_t *from_default = picture(smoke, &scene, &default_lighting);
        uint8_t *from_fast = picture(smoke, &scene, &fast_lighting);
        const uint8_t *expect_default = cases[index].expect == 1 ? fast : standard;
        const uint8_t *expect_fast = cases[index].expect == 0 ? standard : fast;
        assert(memcmp(from_default, expect_default, bytes) == 0);
        assert(memcmp(from_fast, expect_fast, bytes) == 0);
        free(from_default);
        free(from_fast);
    }
    assert(SDL_UnsetEnvironmentVariable(environment, "BTBH_GPU_SCENE_FAST_HASH"));
    printf("BTBH_GPU_SCENE_FAST_HASH: 1 draws the default as the fast hash, 0 the fast as the default (also with a "
           "trailing CR, LF or space), another value nothing (to the byte)\n");
    (void)fflush(stdout);
    free(standard);
    free(fast);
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
    BTBHGPUTextureReport texture_report;
    smoke.frame = btbh_gpu_window_render_target_create(
        smoke.window, WINDOW_WIDTH, WINDOW_HEIGHT, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.frame != NULL);
    smoke.picture = btbh_gpu_window_render_target_create(
        smoke.window, PICTURE_SIZE, PICTURE_SIZE, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.picture != NULL);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->frame);
    btbh_gpu_texture_destroy(smoke->picture);
    btbh_gpu_custom_mesh_destroy(smoke->cube);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

/* A window frame of the pipeline checks' scene with `lighting`. */
static BTBHGPUResult present_frame(SmokeWindow *smoke, const BTBHGPUSceneLighting *lighting) {
    const SmokeScene scene = smoke_scene(smoke, NULL);
    return present_scene(smoke, &scene, lighting);
}

/* btbh_gpu_window_scene_prewarm for present_frame's frames with `lighting`; the objects it made (its report's count,
   checked against btbh_gpu_creation_stats). */
static uint32_t prewarm(SmokeWindow *smoke, const BTBHGPUSceneLighting *lighting, BTBHGPUResult *result) {
    const SmokeScene scene = smoke_scene(smoke, NULL);
    BTBHGPUScenePost post = smoke_post();
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR1;
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUCreationStats before = creation_stats();
    *result = btbh_gpu_window_scene_prewarm(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT,
        WINDOW_WIDTH / 2u,
        WINDOW_HEIGHT / 2u,
        lighting,
        &post,
        scene.batches,
        scene.batch_count,
        &report
    );
    if (*result != BTBH_GPU_OK) {
        return 0u;
    }
    assert((uint64_t)report.prewarm_created_count >= pipelines_made_since(&before));
    return report.prewarm_created_count;
}

/* btbh_gpu_window_scene_prewarm_render_to_target for render_picture's renders of the same scene with `lighting`. */
static uint32_t prewarm_picture(SmokeWindow *smoke, const BTBHGPUSceneLighting *lighting, BTBHGPUResult *result) {
    const SmokeScene scene = smoke_scene(smoke, NULL);
    const BTBHGPUScenePost post = smoke_post();
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUCreationStats before = creation_stats();
    *result = btbh_gpu_window_scene_prewarm_render_to_target(
        smoke->window,
        smoke->picture,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT,
        PICTURE_SIZE,
        PICTURE_SIZE,
        lighting,
        &post,
        scene.batches,
        scene.batch_count,
        &report
    );
    if (*result != BTBH_GPU_OK) {
        return 0u;
    }
    assert((uint64_t)report.prewarm_created_count >= pipelines_made_since(&before));
    return report.prewarm_created_count;
}

/* The hash's refusal: COUNT and 255 fail the present, the render into a target and both prewarms, as an out-of-range
   particle_shadow does; the window then presents with the fast hash. */
static void check_refusals(SmokeWindow *smoke) {
    const SmokeScene scene = smoke_scene(smoke, NULL);
    const uint8_t refused[2] = {(uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_COUNT, 255u};
    for (uint32_t index = 0u; index < 2u; ++index) {
        const BTBHGPUSceneLighting lighting = smoke_lighting(true, 0u, refused[index]);
        BTBHGPUSceneReport report;
        assert(present_frame(smoke, &lighting) == BTBH_GPU_INVALID_ARGUMENT);
        assert(render_picture(smoke, &scene, &lighting, &report) == BTBH_GPU_INVALID_ARGUMENT);
        BTBHGPUResult result = BTBH_GPU_OK;
        (void)prewarm(smoke, &lighting, &result);
        assert(result == BTBH_GPU_INVALID_ARGUMENT);
        (void)prewarm_picture(smoke, &lighting, &result);
        assert(result == BTBH_GPU_INVALID_ARGUMENT);
    }
    /* The neighbour's refusal, for comparison: particle_shadow's readers at 3. */
    BTBHGPUSceneLighting neighbour = smoke_lighting(true, 0u, (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_FAST);
    neighbour.particle_shadow = 3u;
    assert(present_frame(smoke, &neighbour) == BTBH_GPU_INVALID_ARGUMENT);
    const BTBHGPUSceneLighting fast = smoke_lighting(true, 0u, (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_FAST);
    assert(present_frame(smoke, &fast) == BTBH_GPU_OK);
    printf(
        "refused: surface_hash %u and 255 (presents, renders into a target, prewarms), as particle_shadow 3; the fast "
        "hash draws\n",
        (unsigned)BTBH_GPU_SCENE_SURFACE_HASH_COUNT
    );
    (void)fflush(stdout);
}

/* No new pipeline: the default hash's prewarm covers the fast one's frames, and the two prewarms make as many
   objects. */
static void check_pipelines(BTBHGPUDevice *device) {
    const BTBHGPUSceneLighting standard = smoke_lighting(true, 0u, (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_DEFAULT);
    const BTBHGPUSceneLighting fast = smoke_lighting(true, 0u, (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_FAST);
    const BTBHGPUSceneLighting fast_unshadowed = smoke_lighting(false, 0u, (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_FAST);
    BTBHGPUResult result = BTBH_GPU_OK;

    /* (A first window takes what a process makes once, so that the two windows below start alike.) */
    SmokeWindow first = open_window(device, "BTBH fast hash smoke: first");
    (void)prewarm(&first, &standard, &result);
    assert(result == BTBH_GPU_OK);
    (void)prewarm_picture(&first, &standard, &result);
    assert(result == BTBH_GPU_OK);
    close_window(&first);

    /* A window that prewarms with the default hash, then with the fast one, then presents both. */
    SmokeWindow warm = open_window(device, "BTBH fast hash smoke: the default's prewarm");
    const uint32_t standard_made = prewarm(&warm, &standard, &result);
    assert(result == BTBH_GPU_OK);
    assert(standard_made > 0u);
    assert(prewarm(&warm, &fast, &result) == 0u && result == BTBH_GPU_OK);
    BTBHGPUCreationStats before = creation_stats();
    for (uint32_t frame = 0u; frame < 3u; ++frame) {
        assert(present_frame(&warm, frame == 1u ? &standard : &fast) == BTBH_GPU_OK);
    }
    const uint64_t frames_made = made_since(&before);
    /* The same for renders into a target. */
    const uint32_t standard_picture_made = prewarm_picture(&warm, &standard, &result);
    assert(result == BTBH_GPU_OK);
    assert(standard_picture_made > 0u);
    assert(prewarm_picture(&warm, &fast, &result) == 0u && result == BTBH_GPU_OK);
    before = creation_stats();
    const SmokeScene scene = smoke_scene(&warm, NULL);
    free(picture(&warm, &scene, &fast));
    free(picture(&warm, &scene, &standard));
    const uint64_t pictures_made = made_since(&before);
    /* (The unshadowed variant: its own prewarm, then its fast frames make nothing either.) */
    const BTBHGPUSceneLighting standard_unshadowed =
        smoke_lighting(false, 0u, (uint8_t)BTBH_GPU_SCENE_SURFACE_HASH_DEFAULT);
    (void)prewarm_picture(&warm, &standard_unshadowed, &result);
    assert(result == BTBH_GPU_OK);
    before = creation_stats();
    free(picture(&warm, &scene, &fast_unshadowed));
    const uint64_t unshadowed_made = made_since(&before);
    close_window(&warm);

    /* A fresh window's prewarms with the fast hash first. */
    SmokeWindow fresh = open_window(device, "BTBH fast hash smoke: the fast hash's prewarm");
    const uint32_t fast_made = prewarm(&fresh, &fast, &result);
    assert(result == BTBH_GPU_OK);
    const uint32_t fast_picture_made = prewarm_picture(&fresh, &fast, &result);
    assert(result == BTBH_GPU_OK);
    assert(prewarm(&fresh, &standard, &result) == 0u && result == BTBH_GPU_OK);
    before = creation_stats();
    assert(present_frame(&fresh, &standard) == BTBH_GPU_OK);
    assert(present_frame(&fresh, &fast) == BTBH_GPU_OK);
    const uint64_t fresh_frames_made = made_since(&before);
    close_window(&fresh);

    printf(
        "pipelines: the default's prewarm made %u objects, the fast hash's %u (renders into a target: %u and %u); "
        "after the default's, the fast hash's prewarms made 0, its frames %llu, its renders %llu and its unshadowed "
        "render %llu; after the fast hash's, the default's frames %llu\n",
        standard_made,
        fast_made,
        standard_picture_made,
        fast_picture_made,
        (unsigned long long)frames_made,
        (unsigned long long)pictures_made,
        (unsigned long long)unshadowed_made,
        (unsigned long long)fresh_frames_made
    );
    (void)fflush(stdout);
    assert(frames_made == 0u);
    assert(pictures_made == 0u);
    assert(unshadowed_made == 0u);
    assert(fresh_frames_made == 0u);
    assert(fast_made == standard_made);
    assert(fast_picture_made == standard_picture_made);
}

int main(void) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(
            shader_paths[index],
            sizeof(shader_paths[index]),
            "%s/%s%s",
            BTBH_GPU_SMOKE_SHADER_DIR,
            shader_names[index],
            SMOKE_SHADER_EXTENSION
        );
        FILE *file = fopen(shader_paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return SMOKE_SKIP;
        }
        fclose(file);
    }
    /* Hidden windows never take the focus; nothing here presents to a swapchain. */
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    /* (The debug switch only where check_switch sets it.) */
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_FAST_HASH");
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

    /* The pipelines first, in windows of their own. */
    check_pipelines(device);

    SmokeWindow smoke = open_window(device, "BTBH fast hash smoke");
    for (uint32_t index = 0u; index < TILE_COUNT; ++index) {
        check_tile(&smoke, &tiles[index], true);
        check_tile(&smoke, &tiles[index], false);
    }
    check_rain(&smoke);
    check_clouds_reference(&smoke);
    check_particle(&smoke);
    check_volumes(&smoke);
    check_switch(&smoke);
    check_refusals(&smoke);
    close_window(&smoke);

    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("fast hash smoke passed\n");
    return 0;
}
