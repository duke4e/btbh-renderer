/* BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF (since 0.23.0): the sun's tent filter through the comparison binding's bilinear
 * taps (production_model.frag.hlsl tent_shadow_visibility_pcf) instead of its 16 gathers.
 *
 * - The picture: a cube floating over a slab under a sun from the side, its shadow seen from close by, rendered into a
 *   target and read back with TENT, with TENT_PCF and without the cube (to show that there is a shadow to compare).
 *   At v2's day (softness 1: a tent of radius 2 texels, 4 taps), dusk (1.5: 2.5, 9 taps), night (2: 3, 9 taps) and
 *   at softness 0 (radius 1); with the slab lit, and unlit with the sun's shadow (unlit_enabled 2, the shader's other
 *   call site); with the sun map at 256 x 256 texels over 16 units (a texel about 1.6 pixels of the 128 x 128 render,
 *   so the penumbra spans many) and at the default 2048. Every PCF frame must lie within MAX_LEVELS of the tent's in
 *   every channel of every texel and within MEAN_LEVELS on average over the texels and channels, and the shadow must
 *   be there (MIN_SHADOW_TEXELS darker than without the cube). Printed: the largest and mean difference and the texels
 *   that differ (that radius 1 gives the same bytes here is printed, not asserted).
 * - Which path draws, whatever the device's filtering: with a test-only zero map at slot 8
 *   (btbh_gpu_scene_set_shadow_compare_test: every comparison tap with a reference above 0 fails, which every receiver
 *   in view has, at about 0.3), TENT's frame stays its own and TENT_PCF's is
 *   the frame of a sun fully shadowed (a blocker drawn into the sun's map only), lit and unlit slab, 4 and 9 taps; the
 *   switch's 1 and 0 move the frames over. An inverted branch fails here.
 * - The debug switch BTBH_GPU_SCENE_SHADOW_PCF: "1" draws a TENT lighting as TENT_PCF and leaves SOFT, "0" draws
 *   TENT_PCF as TENT, any other value nothing, a trailing CR and LF ignored (each frame to the byte the one it stands
 *   for).
 * - The refusal: a filter of BTBH_GPU_SCENE_SHADOW_FILTER_COUNT (3) or 255 fails the present, the render into a target
 *   and the prewarm with BTBH_GPU_INVALID_ARGUMENT, as the lighting's other out-of-range values do, and the window
 *   presents with TENT_PCF after them.
 * - No new pipeline: a window that prewarmed with TENT makes nothing when it prewarms again or presents with TENT_PCF
 *   (btbh_gpu_creation_stats, the report's prewarm_created_count); a fresh window's prewarm with TENT_PCF makes as
 *   many objects as one with TENT; the same for renders into a target and their prewarm.
 *
 * BTBH_SHADOW_PCF_SMOKE_DUMP=<dir> writes each setting's tent, PCF and caster-less frames as PNGs. It needs a GPU and
 * the production shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_present.h"
#include "btbh_gpu_smoke_meshes.h"
#include "btbh_gpu_internal.h"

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
#define PICTURE_SIZE 128u
/* The PCF frame against the tent's, in 8-bit levels: the largest difference of a channel, and the mean over every
   texel's three channels. */
#define MAX_LEVELS 2
#define MEAN_LEVELS 0.05
/* Texels the cube's shadow darkens by more than 24 levels (summed over the channels), at the least. */
#define MIN_SHADOW_TEXELS 400u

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
    return camera;
}

/* The sun from (8, 6, 3), its map's box 16 x 16 units round the origin, 29 deep; `filter` and `softness` as given. */
static BTBHGPUSceneLighting smoke_lighting(uint8_t filter, float softness) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    lighting.ambient_red = 1.0f;
    lighting.ambient_green = 1.0f;
    lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = 0.2f;
    lighting.directional_energy = 2.5f;
    lighting.directional_red = 1.0f;
    lighting.directional_green = 0.95f;
    lighting.directional_blue = 0.9f;
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    lighting.spot_outer_cutoff = 0.0f;
    const float sun[3] = {8.0f, 6.0f, 3.0f};
    lighting.directional_x = -sun[0];
    lighting.directional_y = -sun[1];
    lighting.directional_z = -sun[2];
    const float centre[3] = {0.0f, 0.0f, 0.0f};
    const float rcp = 1.0f / 8.0f;
    const float range = 1.0f / (1.0f - 30.0f);
    const float orthographic[16] = {
        rcp, 0.0f, 0.0f, 0.0f,
        0.0f, rcp, 0.0f, 0.0f,
        0.0f, 0.0f, range, 0.0f,
        0.0f, 0.0f, range * 1.0f, 1.0f,
    };
    const SmokeCamera light = look_at(sun, centre, 1.0f, orthographic);
    memcpy(
        lighting.directional_shadow_view_projection,
        light.view_projection,
        sizeof(lighting.directional_shadow_view_projection)
    );
    lighting.directional_shadow_enabled = 1u;
    lighting.directional_shadow_softness = softness;
    lighting.directional_shadow_filter = filter;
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

static BTBHGPUSceneGeometryBatch cube_batch(BTBHGPUCustomMesh *cube, uint32_t first, uint32_t count) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = cube;
    batch.material_slot = -1;
    batch.first_instance = first;
    batch.instance_count = count;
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

/* The scene: the cube floating at (0, 2.1, 0), 1.4 units, over an 8 x 8 slab, the camera above its shadow, which the sun
   from (8, 6, 3) casts towards -x and -z, round (-2.7, 0, -1). The slab unlit with the sun's shadow (unlit_enabled 2)
   when `unlit_slab`; the cube left out when !with_cube. */
typedef struct SmokeScene {
    SmokeCamera camera;
    float instances[2][24];
    BTBHGPUSceneGeometryBatch batches[2];
} SmokeScene;

static SmokeScene smoke_scene(const SmokeWindow *smoke, bool unlit_slab) {
    SmokeScene scene;
    memset(&scene, 0, sizeof(scene));
    const float eye[3] = {-2.4f, 6.0f, 2.2f};
    const float centre[3] = {-2.6f, 0.0f, -1.0f};
    scene.camera = look_at(eye, centre, 0.7f, NULL);
    const float gold[4] = {1.0f, 0.8f, 0.3f, 1.0f};
    const float slate[4] = {0.6f, 0.65f, 0.7f, 1.0f};
    instance(scene.instances[0], 0.0f, 2.1f, 0.0f, 1.4f, 1.4f, 1.4f, gold);
    instance(scene.instances[1], 0.0f, -0.05f, 0.0f, 8.0f, 0.1f, 8.0f, slate);
    scene.batches[0] = cube_batch(smoke->cube, 0u, 1u);
    scene.batches[1] = cube_batch(smoke->cube, 1u, 1u);
    if (unlit_slab) {
        scene.batches[1].unlit_enabled = 2u;
    }
    return scene;
}

static BTBHGPUResult render_picture(
    SmokeWindow *smoke,
    const SmokeScene *scene,
    const BTBHGPUSceneLighting *lighting,
    bool with_cube,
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
        2u,
        2u,
        with_cube ? &scene->batches[0] : &scene->batches[1],
        NULL,
        NULL,
        with_cube ? 2u : 1u,
        20u, 24u, 30u, 255u,
        report
    );
}

static uint8_t *picture(
    SmokeWindow *smoke,
    const SmokeScene *scene,
    const BTBHGPUSceneLighting *lighting,
    bool with_cube
) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = render_picture(smoke, scene, lighting, with_cube, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "picture: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    assert(report.drawable_width == PICTURE_SIZE && report.drawable_height == PICTURE_SIZE);
    return read_texture(smoke->window, smoke->picture);
}

static void dump(const char *name, const uint8_t *pixels) {
    const char *directory = getenv("BTBH_SHADOW_PCF_SMOKE_DUMP");
    if (directory == NULL) {
        return;
    }
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s.png", directory, name);
    (void)btbh_gpu_write_png_rgba8(path, PICTURE_SIZE, PICTURE_SIZE, pixels);
}

/* Totals over every setting. */
static uint32_t total_differing_texels;
static int total_largest;

/* One setting: the tent's frame, the PCF one and the frame without the cube, compared. */
static void check_setting(SmokeWindow *smoke, uint32_t map_size, float softness, bool unlit_slab) {
    assert(btbh_gpu_window_scene_set_directional_shadow_size(smoke->window, map_size, map_size) == 1u);
    const SmokeScene scene = smoke_scene(smoke, unlit_slab);
    const BTBHGPUSceneLighting tent_lighting = smoke_lighting(BTBH_GPU_SCENE_SHADOW_FILTER_TENT, softness);
    const BTBHGPUSceneLighting pcf_lighting = smoke_lighting(BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, softness);
    uint8_t *tent = picture(smoke, &scene, &tent_lighting, true);
    uint8_t *pcf = picture(smoke, &scene, &pcf_lighting, true);
    uint8_t *open_sky = picture(smoke, &scene, &tent_lighting, false);
    /* (The tent again: the frames are repeatable, so what differs below is the filter.) */
    uint8_t *tent_again = picture(smoke, &scene, &tent_lighting, true);
    const uint32_t texels = PICTURE_SIZE * PICTURE_SIZE;
    assert(memcmp(tent, tent_again, (size_t)texels * 4u) == 0);
    uint32_t shadow_texels = 0u;
    uint32_t differing_texels = 0u;
    int largest = 0;
    uint64_t difference_sum = 0u;
    for (uint32_t index = 0u; index < texels; ++index) {
        int lit = 0;
        int shaded = 0;
        bool differs = false;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            lit += open_sky[index * 4u + channel];
            shaded += tent[index * 4u + channel];
            const int difference = abs((int)tent[index * 4u + channel] - (int)pcf[index * 4u + channel]);
            difference_sum += (uint64_t)difference;
            largest = difference > largest ? difference : largest;
            differs = differs || difference != 0;
        }
        shadow_texels += lit > shaded + 24 ? 1u : 0u;
        differing_texels += differs ? 1u : 0u;
    }
    const double mean = (double)difference_sum / (double)(texels * 3u);
    const float radius = fminf(1.0f + softness, 3.0f);
    printf(
        "sun map %u, softness %.1f (tent radius %.1f texels, %u taps), %s slab: %u shadow texels; PCF against the tent: "
        "largest %d, mean %.5f levels, %u of %u texels differ\n",
        map_size,
        (double)softness,
        (double)radius,
        radius > 2.0f ? 9u : 4u,
        unlit_slab ? "unlit" : "lit",
        shadow_texels,
        largest,
        mean,
        differing_texels,
        texels
    );
    (void)fflush(stdout);
    char name[96];
    const char *slab = unlit_slab ? "unlit" : "lit";
    const int tenths = (int)(softness * 10.0f);
    (void)snprintf(name, sizeof(name), "map%u-soft%02d-%s-tent", map_size, tenths, slab);
    dump(name, tent);
    (void)snprintf(name, sizeof(name), "map%u-soft%02d-%s-pcf", map_size, tenths, slab);
    dump(name, pcf);
    (void)snprintf(name, sizeof(name), "map%u-soft%02d-%s-nocube", map_size, tenths, slab);
    dump(name, open_sky);
    assert(shadow_texels >= MIN_SHADOW_TEXELS);
    assert(largest <= MAX_LEVELS);
    assert(mean <= MEAN_LEVELS);
    total_differing_texels += differing_texels;
    total_largest = largest > total_largest ? largest : total_largest;
    free(tent);
    free(pcf);
    free(open_sky);
    free(tent_again);
}

/* The scene with a 40 x 40 slab at y = 4, between it and the sun, drawn into the sun's map only (scene visibility 0):
   every receiver in view lies in its shadow, so the frame is the scene with its sun fully shadowed. */
static uint8_t *blocked_picture(SmokeWindow *smoke, const SmokeScene *scene, const BTBHGPUSceneLighting *lighting) {
    float instances[3][24];
    memcpy(instances, scene->instances, sizeof(scene->instances));
    const float slate[4] = {0.6f, 0.65f, 0.7f, 1.0f};
    instance(instances[2], 0.0f, 4.0f, 0.0f, 40.0f, 0.1f, 40.0f, slate);
    const BTBHGPUSceneGeometryBatch batches[3] = {
        scene->batches[0],
        scene->batches[1],
        cube_batch(smoke->cube, 2u, 1u),
    };
    const uint8_t scene_visibility[3] = {1u, 1u, 0u};
    const uint8_t shadow_visibility[3] = {1u, 1u, 1u};
    const BTBHGPUScenePost post = smoke_post();
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = btbh_gpu_window_scene_render_to_target(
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
        &instances[0][0],
        3u,
        3u,
        batches,
        scene_visibility,
        shadow_visibility,
        3u,
        20u, 24u, 30u, 255u,
        &report
    );
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "blocked picture: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    return read_texture(smoke->window, smoke->picture);
}

/* Which path draws (the review's M1), whatever the device's filtering: with the test's zero map at slot 8
   (btbh_gpu_scene_set_shadow_compare_test: every comparison tap with a reference above 0 fails, as the receivers' in
   view do), TENT's frame is its frame without it (TENT never
   reads slot 8), and TENT_PCF's is the fully shadowed frame (the taps drew, at the lit and at the unlit call site); with
   BTBH_GPU_SCENE_SHADOW_PCF=1 TENT's frame turns fully shadowed, with =0 TENT_PCF's is TENT's again. At 4 and 9 taps. An
   inverted branch, or a C mapping that sends TENT through the taps, fails here. */
static void check_paths(SmokeWindow *smoke) {
    SDL_Environment *environment = SDL_GetEnvironment();
    assert(btbh_gpu_window_scene_set_directional_shadow_size(smoke->window, 256u, 256u) == 1u);
    const size_t bytes = (size_t)PICTURE_SIZE * PICTURE_SIZE * 4u;
    const uint32_t texels = PICTURE_SIZE * PICTURE_SIZE;
    static const float softnesses[2] = {1.0f, 2.0f};
    for (uint32_t unlit = 0u; unlit <= 1u; ++unlit) {
        for (uint32_t index = 0u; index < 2u; ++index) {
            const SmokeScene scene = smoke_scene(smoke, unlit != 0u);
            const BTBHGPUSceneLighting tent_lighting = smoke_lighting(BTBH_GPU_SCENE_SHADOW_FILTER_TENT, softnesses[index]);
            const BTBHGPUSceneLighting pcf_lighting =
                smoke_lighting(BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, softnesses[index]);
            uint8_t *tent = picture(smoke, &scene, &tent_lighting, true);
            uint8_t *blocked = blocked_picture(smoke, &scene, &tent_lighting);
            /* (The fully shadowed frame is another picture: most of the slab in view darkens.) */
            uint32_t darkened = 0u;
            for (uint32_t texel = 0u; texel < texels; ++texel) {
                int lit = 0;
                int shaded = 0;
                for (uint32_t channel = 0u; channel < 3u; ++channel) {
                    lit += tent[texel * 4u + channel];
                    shaded += blocked[texel * 4u + channel];
                }
                darkened += lit > shaded + 24 ? 1u : 0u;
            }
            assert(darkened >= 4000u);
            assert(btbh_gpu_scene_set_shadow_compare_test(smoke->window, true));
            uint8_t *tent_zero = picture(smoke, &scene, &tent_lighting, true);
            uint8_t *pcf_zero = picture(smoke, &scene, &pcf_lighting, true);
            assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_SHADOW_PCF", "1", true));
            uint8_t *tent_zero_on = picture(smoke, &scene, &tent_lighting, true);
            assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_SHADOW_PCF", "0", true));
            uint8_t *pcf_zero_off = picture(smoke, &scene, &pcf_lighting, true);
            assert(SDL_UnsetEnvironmentVariable(environment, "BTBH_GPU_SCENE_SHADOW_PCF"));
            assert(btbh_gpu_scene_set_shadow_compare_test(smoke->window, false));
            assert(memcmp(tent_zero, tent, bytes) == 0);
            assert(memcmp(pcf_zero, blocked, bytes) == 0);
            assert(memcmp(tent_zero_on, blocked, bytes) == 0);
            assert(memcmp(pcf_zero_off, tent, bytes) == 0);
            printf(
                "paths, %s slab, softness %.0f (%u taps): with every comparison failing TENT's frame is unchanged and "
                "TENT_PCF's fully shadowed (%u texels darker than TENT's); the switch's 1 and 0 move them over\n",
                unlit != 0u ? "unlit" : "lit",
                (double)softnesses[index],
                index == 0u ? 4u : 9u,
                darkened
            );
            (void)fflush(stdout);
            free(tent);
            free(blocked);
            free(tent_zero);
            free(pcf_zero);
            free(tent_zero_on);
            free(pcf_zero_off);
        }
    }
}

/* The debug switch BTBH_GPU_SCENE_SHADOW_PCF: "1" draws a TENT lighting as TENT_PCF, "0" a TENT_PCF one as TENT, to the
   byte; SOFT, and a value other than "0" and "1", stay as asked. */
static void check_switch(SmokeWindow *smoke) {
    SDL_Environment *environment = SDL_GetEnvironment();
    assert(btbh_gpu_window_scene_set_directional_shadow_size(smoke->window, 256u, 256u) == 1u);
    const SmokeScene scene = smoke_scene(smoke, false);
    const BTBHGPUSceneLighting tent_lighting = smoke_lighting(BTBH_GPU_SCENE_SHADOW_FILTER_TENT, 1.5f);
    const BTBHGPUSceneLighting pcf_lighting = smoke_lighting(BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, 1.5f);
    const BTBHGPUSceneLighting soft_lighting = smoke_lighting(BTBH_GPU_SCENE_SHADOW_FILTER_SOFT, 1.5f);
    uint8_t *tent = picture(smoke, &scene, &tent_lighting, true);
    uint8_t *pcf = picture(smoke, &scene, &pcf_lighting, true);
    uint8_t *soft = picture(smoke, &scene, &soft_lighting, true);
    const size_t bytes = (size_t)PICTURE_SIZE * PICTURE_SIZE * 4u;
    assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_SHADOW_PCF", "1", true));
    uint8_t *tent_on = picture(smoke, &scene, &tent_lighting, true);
    uint8_t *soft_on = picture(smoke, &scene, &soft_lighting, true);
    assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_SHADOW_PCF", "0", true));
    uint8_t *pcf_off = picture(smoke, &scene, &pcf_lighting, true);
    uint8_t *tent_off = picture(smoke, &scene, &tent_lighting, true);
    assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_SHADOW_PCF", "yes", true));
    uint8_t *tent_other = picture(smoke, &scene, &tent_lighting, true);
    uint8_t *pcf_other = picture(smoke, &scene, &pcf_lighting, true);
    /* (A value from an environment file written with CRLF: the trailing CR and LF don't count.) */
    assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_SHADOW_PCF", "1\r\n", true));
    uint8_t *tent_crlf = picture(smoke, &scene, &tent_lighting, true);
    assert(SDL_UnsetEnvironmentVariable(environment, "BTBH_GPU_SCENE_SHADOW_PCF"));
    assert(memcmp(tent_crlf, pcf, bytes) == 0);
    free(tent_crlf);
    assert(memcmp(tent_on, pcf, bytes) == 0);
    assert(memcmp(soft_on, soft, bytes) == 0);
    assert(memcmp(pcf_off, tent, bytes) == 0);
    assert(memcmp(tent_off, tent, bytes) == 0);
    assert(memcmp(tent_other, tent, bytes) == 0);
    assert(memcmp(pcf_other, pcf, bytes) == 0);
    /* (The soft filter is another picture: the switch left it alone, not drew it as a tent.) */
    assert(memcmp(soft, tent, bytes) != 0);
    printf(
        "BTBH_GPU_SCENE_SHADOW_PCF: 1 draws TENT as TENT_PCF and leaves SOFT, 0 draws TENT_PCF as TENT, another value "
        "nothing (to the byte; the tent's and PCF's frames %s here)\n",
        memcmp(tent, pcf, bytes) == 0 ? "are the same bytes" : "differ"
    );
    (void)fflush(stdout);
    free(tent);
    free(pcf);
    free(soft);
    free(tent_on);
    free(soft_on);
    free(pcf_off);
    free(tent_off);
    free(tent_other);
    free(pcf_other);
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

/* A window frame of the scene with `lighting`, finished by a copy into the window's frame texture. */
static BTBHGPUResult present_frame(SmokeWindow *smoke, const BTBHGPUSceneLighting *lighting) {
    const SmokeScene scene = smoke_scene(smoke, false);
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
        scene.camera.view_projection,
        scene.camera.right,
        scene.camera.up,
        scene.camera.position,
        lighting,
        &post,
        &scene.instances[0][0],
        2u,
        2u,
        scene.batches,
        2u,
        20u, 24u, 30u, 255u,
        &report
    );
    if (result == BTBH_GPU_OK) {
        BTBHGPUTextureReport copied;
        assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    }
    return result;
}

/* btbh_gpu_window_scene_prewarm for present_frame's frames with `lighting`; the objects it made (its report's count,
   checked against btbh_gpu_creation_stats). */
static uint32_t prewarm(SmokeWindow *smoke, const BTBHGPUSceneLighting *lighting, BTBHGPUResult *result) {
    const SmokeScene scene = smoke_scene(smoke, false);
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
        2u,
        &report
    );
    if (*result != BTBH_GPU_OK) {
        return 0u;
    }
    assert((uint64_t)report.prewarm_created_count >= made_since(&before));
    return report.prewarm_created_count;
}

/* btbh_gpu_window_scene_prewarm_render_to_target for render_picture's renders with `lighting`. */
static uint32_t prewarm_picture(SmokeWindow *smoke, const BTBHGPUSceneLighting *lighting, BTBHGPUResult *result) {
    const SmokeScene scene = smoke_scene(smoke, false);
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
        2u,
        &report
    );
    if (*result != BTBH_GPU_OK) {
        return 0u;
    }
    assert((uint64_t)report.prewarm_created_count >= made_since(&before));
    return report.prewarm_created_count;
}

/* The filter's refusal: COUNT and 255 fail the present, the render into a target and both prewarms, as an out-of-range
   particle_shadow does; the window then presents with TENT_PCF. */
static void check_refusals(SmokeWindow *smoke) {
    const SmokeScene scene = smoke_scene(smoke, false);
    const uint8_t refused[2] = {(uint8_t)BTBH_GPU_SCENE_SHADOW_FILTER_COUNT, 255u};
    for (uint32_t index = 0u; index < 2u; ++index) {
        const BTBHGPUSceneLighting lighting = smoke_lighting(refused[index], 1.0f);
        BTBHGPUSceneReport report;
        assert(present_frame(smoke, &lighting) == BTBH_GPU_INVALID_ARGUMENT);
        assert(render_picture(smoke, &scene, &lighting, true, &report) == BTBH_GPU_INVALID_ARGUMENT);
        BTBHGPUResult result = BTBH_GPU_OK;
        (void)prewarm(smoke, &lighting, &result);
        assert(result == BTBH_GPU_INVALID_ARGUMENT);
        (void)prewarm_picture(smoke, &lighting, &result);
        assert(result == BTBH_GPU_INVALID_ARGUMENT);
    }
    /* The neighbour's refusal, for comparison: particle_shadow's readers at 3. */
    BTBHGPUSceneLighting neighbour = smoke_lighting(BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, 1.0f);
    neighbour.particle_shadow = 3u;
    assert(present_frame(smoke, &neighbour) == BTBH_GPU_INVALID_ARGUMENT);
    const BTBHGPUSceneLighting pcf = smoke_lighting(BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, 1.0f);
    assert(present_frame(smoke, &pcf) == BTBH_GPU_OK);
    printf(
        "refused: filters %u and 255 (presents, renders into a target, prewarms), as particle_shadow 3; "
        "TENT_PCF draws\n",
        (unsigned)BTBH_GPU_SCENE_SHADOW_FILTER_COUNT
    );
    (void)fflush(stdout);
}

/* No new pipeline: TENT's prewarm covers TENT_PCF's frames, and the two prewarms make as many objects. */
static void check_pipelines(BTBHGPUDevice *device) {
    const BTBHGPUSceneLighting tent = smoke_lighting(BTBH_GPU_SCENE_SHADOW_FILTER_TENT, 1.0f);
    const BTBHGPUSceneLighting pcf = smoke_lighting(BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, 1.0f);
    const BTBHGPUSceneLighting pcf_night = smoke_lighting(BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, 2.0f);
    BTBHGPUResult result = BTBH_GPU_OK;

    /* (A first window takes what a process makes once, so that the two windows below start alike.) */
    SmokeWindow first = open_window(device, "BTBH shadow PCF smoke: first");
    (void)prewarm(&first, &tent, &result);
    assert(result == BTBH_GPU_OK);
    (void)prewarm_picture(&first, &tent, &result);
    assert(result == BTBH_GPU_OK);
    close_window(&first);

    /* A window that prewarms with TENT, then with TENT_PCF, then presents both. */
    SmokeWindow warm = open_window(device, "BTBH shadow PCF smoke: TENT's prewarm");
    const uint32_t tent_made = prewarm(&warm, &tent, &result);
    assert(result == BTBH_GPU_OK);
    assert(tent_made > 0u);
    assert(prewarm(&warm, &pcf, &result) == 0u && result == BTBH_GPU_OK);
    assert(prewarm(&warm, &pcf_night, &result) == 0u && result == BTBH_GPU_OK);
    BTBHGPUCreationStats before = creation_stats();
    for (uint32_t frame = 0u; frame < 3u; ++frame) {
        assert(present_frame(&warm, frame == 1u ? &tent : (frame == 2u ? &pcf_night : &pcf)) == BTBH_GPU_OK);
    }
    const uint64_t frames_made = made_since(&before);
    /* The same for renders into a target. */
    const uint32_t tent_picture_made = prewarm_picture(&warm, &tent, &result);
    assert(result == BTBH_GPU_OK);
    assert(tent_picture_made > 0u);
    assert(prewarm_picture(&warm, &pcf, &result) == 0u && result == BTBH_GPU_OK);
    before = creation_stats();
    const SmokeScene scene = smoke_scene(&warm, false);
    free(picture(&warm, &scene, &pcf, true));
    free(picture(&warm, &scene, &pcf_night, true));
    free(picture(&warm, &scene, &tent, true));
    const uint64_t pictures_made = made_since(&before);
    close_window(&warm);

    /* A fresh window's prewarms with TENT_PCF first. */
    SmokeWindow fresh = open_window(device, "BTBH shadow PCF smoke: TENT_PCF's prewarm");
    const uint32_t pcf_made = prewarm(&fresh, &pcf, &result);
    assert(result == BTBH_GPU_OK);
    const uint32_t pcf_picture_made = prewarm_picture(&fresh, &pcf, &result);
    assert(result == BTBH_GPU_OK);
    assert(prewarm(&fresh, &tent, &result) == 0u && result == BTBH_GPU_OK);
    before = creation_stats();
    assert(present_frame(&fresh, &tent) == BTBH_GPU_OK);
    assert(present_frame(&fresh, &pcf) == BTBH_GPU_OK);
    const uint64_t fresh_frames_made = made_since(&before);
    close_window(&fresh);

    printf(
        "pipelines: TENT's prewarm made %u objects, TENT_PCF's %u (renders into a target: %u and %u); after TENT's, "
        "TENT_PCF's prewarms made 0, its frames %llu and its renders %llu; after TENT_PCF's, TENT's frames %llu\n",
        tent_made,
        pcf_made,
        tent_picture_made,
        pcf_picture_made,
        (unsigned long long)frames_made,
        (unsigned long long)pictures_made,
        (unsigned long long)fresh_frames_made
    );
    (void)fflush(stdout);
    assert(frames_made == 0u);
    assert(pictures_made == 0u);
    assert(fresh_frames_made == 0u);
    assert(pcf_made == tent_made);
    assert(pcf_picture_made == tent_picture_made);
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

    /* The pipelines first, in windows of their own. */
    check_pipelines(device);

    SmokeWindow smoke = open_window(device, "BTBH shadow PCF smoke");
    /* v2's day, dusk and night, and the narrowest tent; lit and unlit receivers; a coarse map and the default. */
    static const float softnesses[4] = {1.0f, 1.5f, 2.0f, 0.0f};
    static const uint32_t map_sizes[2] = {256u, 2048u};
    for (uint32_t map = 0u; map < 2u; ++map) {
        for (uint32_t index = 0u; index < 4u; ++index) {
            check_setting(&smoke, map_sizes[map], softnesses[index], false);
            check_setting(&smoke, map_sizes[map], softnesses[index], true);
        }
    }
    printf(
        "PCF against the tent over every setting: largest %d levels, %u texels differ%s\n",
        total_largest,
        total_differing_texels,
        total_differing_texels == 0u
            ? " (none: this device's comparison filtering matched the tent to the byte; the PCF path's own result is "
              "not told apart here)"
            : ""
    );
    check_paths(&smoke);
    check_switch(&smoke);
    check_refusals(&smoke);
    close_window(&smoke);

    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("shadow PCF smoke passed\n");
    return 0;
}
