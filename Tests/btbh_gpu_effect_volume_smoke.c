/* The effect volume smoke (RFC 0038, since 0.47.0; BTBH_GPU_SCENE_SURFACE_EFFECT_VOLUME), and its shots and costs.
 *
 * btbh_gpu_effect_volume_smoke                          the checks (CTest)
 * btbh_gpu_effect_volume_smoke <folder> [shots|bench|all]
 *
 * The checks: the budget's rules (the defaults, its refusals, the ranking) and a batch's (each refusal); then on the
 * GPU (Vulkan, or Metal on Apple; skipped with 77 without a device or the shaders), into a 256 x 144 target: a close
 * inferno (most of the frame) drawn at half resolution by the default budget, at full with the fraction 0, the two
 * within a share of what the effect adds to the frame; skipped by a budget of none (the frame without the effect to
 * the byte, a refused budget keeping it); off the screen behind the camera (the same); three instances of one batch
 * at full, half and skipped, against the two drawn to the byte; the light floor brightening a waterspout at night;
 * a present refusing a floor past 1. The prewarm (since 0.47.1): after a prewarm at a new render size, the frame
 * makes nothing a prewarm covers (the half target and its sampler among them); without it, the frame makes the half
 * target, marked prewarm_covers. In the window: two views (present_views) whose halves match, and FSR 3.
 *
 * shots: v2's cameras (classic: yaw -60, pitch -45, 45 degree lens, about 31 cells across a 16:9 screen; top-down:
 *   yaw 180, pitch -88, 1.2 times nearer, the world bent by 1 / 160), day and night (the waterspout with a light floor
 *   of 0.35 at night), at 1920 x 1080, the four effects at a burning building's size (one cell is one unit) among lit
 *   boxes; a contact sheet of each effect close up at four times; the light floor at night (0, 0.2, 0.35, 0.5); a
 *   close inferno at full and at half resolution side by side. PNGs into <folder>.
 * bench: the classic camera at 1920 x 1080, wall-clock frame times (render into a target, the GPU waited for at the
 *   start and the end of each sample) of the scene without effects and with 1, 5 and 10 instances of each kind at
 *   quality 1 and 0.5, ten infernos with four at full resolution, and one close up (most of the screen) at full and
 *   at half resolution; the medians of three samples, interleaved. A table to stdout and <folder>/bench.txt. Hold the
 *   machine's perf lock around it. */

#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"
#include "btbh_gpu_effect_volume.h"
#include "btbh_gpu_smoke_present.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__APPLE__)
#define SMOKE_SHADER_EXTENSION ".metallib"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_METALLIB
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_SHADER_EXTENSION ".spv"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_SPIRV
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

#define FLOATS 24u
#define MAX_INSTANCES 96u
#define MAX_BATCHES 16u
#define WIDTH 1920u
#define HEIGHT 1080u
#define TILE 360u
#define PI_F 3.14159265f

/* Evaluated in release builds too (the shots and the bench run as Release, where assert is gone). */
#define CHECK(condition)                                                                    \
    do {                                                                                    \
        if (!(condition)) {                                                                 \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);   \
            exit(1);                                                                        \
        }                                                                                   \
    } while (0)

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
static char shader_paths[11][1100];

/* ------------------------------------------------------------------------------------------------- maths */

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

typedef struct Camera {
    float view_projection[16];
    float right[3];
    float up[3];
    float position[3];
} Camera;

/* v2's rig: yaw and pitch in degrees (yaw 180 looks along -z), the eye `distance` back from `target`. */
static Camera camera_at(const float target[3], float yaw, float pitch, float fov_y, float distance, float aspect) {
    Camera camera;
    memset(&camera, 0, sizeof(camera));
    const float y = yaw * PI_F / 180.0f;
    const float p = pitch * PI_F / 180.0f;
    float forward[3] = { sinf(y) * cosf(p), sinf(p), cosf(y) * cosf(p) };
    normalize3(forward);
    const float eye[3] = {
        target[0] - forward[0] * distance,
        target[1] - forward[1] * distance,
        target[2] - forward[2] * distance,
    };
    const float world_up[3] = { 0.0f, 1.0f, 0.0f };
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
    const float near_plane = 0.3f;
    const float far_plane = 120.0f;
    const float h = 1.0f / tanf(0.5f * fov_y * PI_F / 180.0f);
    const float r = far_plane / (near_plane - far_plane);
    const float perspective[16] = {
        h / aspect, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * near_plane, 0.0f,
    };
    multiply(perspective, view, camera.view_projection);
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(camera.position));
    return camera;
}

/* ------------------------------------------------------------------------------------------------- GPU helpers */

static uint8_t *read_texture(BTBHGPUWindow *window, BTBHGPUTexture *texture) {
    SDL_GPUDevice *device = window->device->gpu;
    CHECK(SDL_GPUTextureFormatTexelBlockSize(texture->format) == 4u);
    const uint32_t size = texture->width * texture->height * 4u;
    SDL_GPUTransferBufferCreateInfo info;
    SDL_zero(info);
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = size;
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &info);
    CHECK(transfer != NULL);
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    CHECK(command != NULL);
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
    CHECK(fence != NULL);
    CHECK(SDL_WaitForGPUFences(device, true, &fence, 1u));
    SDL_ReleaseGPUFence(device, fence);
    uint8_t *pixels = malloc(size);
    CHECK(pixels != NULL);
    const void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    CHECK(mapped != NULL);
    memcpy(pixels, mapped, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    if (texture->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM ||
        texture->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB) {
        for (uint32_t index = 0u; index < size; index += 4u) {
            const uint8_t blue = pixels[index];
            pixels[index] = pixels[index + 2u];
            pixels[index + 2u] = blue;
        }
    }
    return pixels;
}

static BTBHGPUCustomMesh *make_mesh(BTBHGPUWindow *window, const float *vertices, uint32_t vertex_count,
    const uint32_t *indices, uint32_t index_count) {
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create(window, vertices,
        vertex_count * FLOATS * (uint32_t)sizeof(float), vertex_count, indices, index_count, &report);
    if (mesh == NULL) {
        fprintf(stderr, "mesh: %s\n", report.message);
    }
    CHECK(mesh != NULL);
    return mesh;
}

/* A unit cube (-0.5..0.5), each face clockwise seen from outside (the pipelines' front face). */
static BTBHGPUCustomMesh *cube_mesh(BTBHGPUWindow *window) {
    static const float faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 },
    };
    float vertices[24][FLOATS];
    uint32_t indices[36];
    memset(vertices, 0, sizeof(vertices));
    for (uint32_t face = 0u; face < 6u; ++face) {
        const float *n = faces[face];
        const float u[3] = { n[1], n[2], n[0] };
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
        const uint32_t quad[6] = { base, base + 2u, base + 1u, base, base + 3u, base + 2u };
        memcpy(&indices[face * 6u], quad, sizeof(quad));
    }
    return make_mesh(window, &vertices[0][0], 24u, indices, 36u);
}

/* A ground grid over x, z in -1..1 at y 0 facing up, fine enough for the world's bend. */
#define GRID 48u
static BTBHGPUCustomMesh *ground_mesh(BTBHGPUWindow *window) {
    const uint32_t side = GRID + 1u;
    const uint32_t vertex_count = side * side;
    const uint32_t index_count = GRID * GRID * 6u;
    float *vertices = calloc((size_t)vertex_count * FLOATS, sizeof(float));
    uint32_t *indices = calloc(index_count, sizeof(uint32_t));
    CHECK(vertices != NULL && indices != NULL);
    for (uint32_t row = 0u; row < side; ++row) {
        for (uint32_t column = 0u; column < side; ++column) {
            const float a = -1.0f + 2.0f * (float)column / (float)GRID;
            const float b = 1.0f - 2.0f * (float)row / (float)GRID;
            float *vertex = &vertices[((size_t)row * side + column) * FLOATS];
            vertex[0] = a;
            vertex[2] = -b;
            vertex[4] = 1.0f;
            vertex[6] = 0.5f * a + 0.5f;
            vertex[7] = 0.5f - 0.5f * b;
            vertex[8] = 1.0f;
            vertex[11] = 1.0f;
            for (int channel = 12; channel < 16; ++channel) {
                vertex[channel] = 1.0f;
            }
            vertex[20] = 1.0f;
        }
    }
    uint32_t cursor = 0u;
    for (uint32_t row = 0u; row < GRID; ++row) {
        for (uint32_t column = 0u; column < GRID; ++column) {
            const uint32_t v0 = row * side + column;
            const uint32_t quad[6] = { v0, v0 + 1u, v0 + side + 1u, v0, v0 + side + 1u, v0 + side };
            memcpy(&indices[cursor], quad, sizeof(quad));
            cursor += 6u;
        }
    }
    BTBHGPUCustomMesh *mesh = make_mesh(window, vertices, vertex_count, indices, index_count);
    free(vertices);
    free(indices);
    return mesh;
}

/* ------------------------------------------------------------------------------------------------- scenes */

typedef struct Scene {
    Camera camera;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
    float instances[MAX_INSTANCES][FLOATS];
    uint32_t instance_count;
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    uint32_t batch_count;
    uint8_t clear[3];
} Scene;

typedef struct Assets {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *cube;
    BTBHGPUCustomMesh *ground;
} Assets;

static uint32_t add_box(Scene *scene, const float centre[3], const float size[3], const float colour[4],
    float custom_x) {
    CHECK(scene->instance_count < MAX_INSTANCES);
    const uint32_t index = scene->instance_count++;
    float *out = scene->instances[index];
    memset(out, 0, FLOATS * sizeof(float));
    out[0] = size[0];
    out[5] = size[1];
    out[10] = size[2];
    out[12] = centre[0];
    out[13] = centre[1];
    out[14] = centre[2];
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4u * sizeof(float));
    out[20] = custom_x;
    return index;
}

static const float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

static BTBHGPUSceneGeometryBatch lit_batch(BTBHGPUCustomMesh *mesh, uint8_t r, uint8_t g, uint8_t b) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = mesh;
    batch.material_slot = -1;
    batch.instance_count = 1u;
    batch.albedo_red = r;
    batch.albedo_green = g;
    batch.albedo_blue = b;
    batch.albedo_alpha = 255u;
    batch.uv_scale_x = 1.0f;
    batch.uv_scale_y = 1.0f;
    batch.normal_scale = 1.0f;
    batch.roughness = 0.85f;
    batch.occlusion = 1.0f;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_BACK;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    return batch;
}

/* An effect volume batch of `kind` over instances [first, first + count). */
static BTBHGPUSceneGeometryBatch effect_batch(const Assets *assets, uint32_t kind, float quality, uint32_t first,
    uint32_t count) {
    BTBHGPUSceneGeometryBatch batch = lit_batch(assets->cube, 255u, 255u, 255u);
    batch.surface_variant = BTBH_GPU_SCENE_SURFACE_EFFECT_VOLUME;
    batch.surface_parameters0[0] = (float)kind;
    batch.surface_parameters0[1] = quality;
    batch.unlit_enabled = 1u;
    batch.transparency_enabled = 1u;
    batch.blend_mode = BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_ALWAYS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_FRONT;
    batch.first_instance = first;
    batch.instance_count = count;
    return batch;
}

/* The box that shows `kind` standing on the ground at (x, ground_y, z), `cells` across its stage's x: its centre and
   size. */
static void effect_box(uint32_t kind, float x, float ground_y, float z, float cells, float centre[3], float size[3]) {
    float lo[3];
    float hi[3];
    btbh_gpu_effect_volume_stage(kind, lo, hi);
    const float k = cells / (hi[0] - lo[0]);
    for (int axis = 0; axis < 3; ++axis) {
        size[axis] = (hi[axis] - lo[axis]) * k;
    }
    centre[0] = x + 0.5f * (hi[0] + lo[0]) * k;
    centre[1] = ground_y + 0.5f * (hi[1] + lo[1]) * k;
    centre[2] = z + 0.5f * (hi[2] + lo[2]) * k;
}

static void scene_light(Scene *scene, bool night) {
    BTBHGPUSceneLighting *l = &scene->lighting;
    memset(l, 0, sizeof(*l));
    /* v2's day sun from the north, its light travelling south (+z) and down. */
    float sun[3] = { 0.3f, -0.8f, 0.5f };
    normalize3(sun);
    l->directional_x = sun[0];
    l->directional_y = sun[1];
    l->directional_z = sun[2];
    if (night) {
        l->ambient_red = 0.35f;
        l->ambient_green = 0.42f;
        l->ambient_blue = 0.7f;
        l->ambient_energy = 0.22f;
        l->directional_red = 0.55f;
        l->directional_green = 0.65f;
        l->directional_blue = 1.0f;
        l->directional_energy = 0.9f;
        scene->clear[0] = 8u;
        scene->clear[1] = 10u;
        scene->clear[2] = 22u;
    } else {
        l->ambient_red = 0.6f;
        l->ambient_green = 0.68f;
        l->ambient_blue = 0.8f;
        l->ambient_energy = 0.42f;
        l->directional_red = 1.0f;
        l->directional_green = 0.95f;
        l->directional_blue = 0.86f;
        l->directional_energy = 3.0f;
        scene->clear[0] = 140u;
        scene->clear[1] = 170u;
        scene->clear[2] = 200u;
    }
    l->spot_range = 8.0f;
    l->spot_falloff = 1.0f;
    l->spot_inner_cutoff = 1.0f;
    BTBHGPUScenePost *post = &scene->post;
    memset(post, 0, sizeof(*post));
    post->tonemap_white = 1.0f;
    post->exposure = 1.0f;
    post->contrast = 1.0f;
    post->saturation = 1.0f;
    post->blur_curve = 1.0f;
    post->tonemap_mode = BTBH_GPU_SCENE_TONEMAP_REINHARD;
    post->upscale_mode = (uint8_t)BTBH_GPU_SCENE_UPSCALE_LINEAR;
}

/* The ground (asphalt) and a block of lit boxes round the effects' spots. */
static void city(const Assets *assets, Scene *scene, float ground_extent) {
    BTBHGPUSceneGeometryBatch ground = lit_batch(assets->ground, 92u, 94u, 98u);
    const float ground_centre[3] = { 0.0f, 0.0f, 0.0f };
    const float ground_size[3] = { ground_extent, 1.0f, ground_extent };
    ground.first_instance = add_box(scene, ground_centre, ground_size, white, 0.0f);
    scene->batches[scene->batch_count++] = ground;
    BTBHGPUSceneGeometryBatch boxes = lit_batch(assets->cube, 190u, 180u, 160u);
    boxes.first_instance = scene->instance_count;
    boxes.instance_count = 0u;
    static const float blocks[][5] = {
        /* x, z, width, height, depth */
        { -8.0f, -6.0f, 2.0f, 3.0f, 2.0f },
        { -4.5f, -7.0f, 2.5f, 2.0f, 2.0f },
        { 1.0f, -7.5f, 2.0f, 4.0f, 2.0f },
        { 6.0f, -6.5f, 3.0f, 2.5f, 2.0f },
        { 10.0f, -4.0f, 2.0f, 1.5f, 3.0f },
        { -10.0f, 1.0f, 2.0f, 2.0f, 2.0f },
        { -7.0f, 6.0f, 2.0f, 3.5f, 2.5f },
        { 0.0f, 7.5f, 3.0f, 2.0f, 2.0f },
        { 7.0f, 6.5f, 2.0f, 3.0f, 2.0f },
        { 10.5f, 2.0f, 2.0f, 2.5f, 2.0f },
        { -1.0f, -1.0f, 1.6f, 1.2f, 1.6f },
    };
    for (size_t index = 0u; index < sizeof(blocks) / sizeof(blocks[0]); ++index) {
        const float centre[3] = { blocks[index][0], 0.5f * blocks[index][3], blocks[index][1] };
        const float size[3] = { blocks[index][2], blocks[index][3], blocks[index][4] };
        (void)add_box(scene, centre, size, white, 0.0f);
        boxes.instance_count += 1u;
    }
    scene->batches[scene->batch_count++] = boxes;
}

static void add_effect_at(const Assets *assets, Scene *scene, uint32_t kind, float quality, float x, float ground_y,
    float z, float cells, float time);

static void add_effect(const Assets *assets, Scene *scene, uint32_t kind, float quality, float x, float z, float cells,
    float time) {
    add_effect_at(assets, scene, kind, quality, x, 0.0f, z, cells, time);
}

/* The burning building: a box `width` across and `height` tall, the inferno on its roof (its fire as wide as the
   roof). */
static void burning_building(const Assets *assets, Scene *scene, float x, float z, float width, float height,
    float time) {
    BTBHGPUSceneGeometryBatch building = lit_batch(assets->cube, 120u, 96u, 80u);
    const float centre[3] = { x, 0.5f * height, z };
    const float size[3] = { width, height, width };
    building.first_instance = add_box(scene, centre, size, white, 0.0f);
    scene->batches[scene->batch_count++] = building;
    add_effect_at(assets, scene, BTBH_GPU_SCENE_EFFECT_VOLUME_INFERNO, 1.0f, x, height, z, 1.1f * width, time);
}

/* A water patch under the waterspout. */
static void water_patch(const Assets *assets, Scene *scene, float x, float z, float cells) {
    BTBHGPUSceneGeometryBatch water = lit_batch(assets->ground, 24u, 60u, 96u);
    water.roughness = 0.2f;
    const float centre[3] = { x, 0.01f, z };
    const float size[3] = { 0.75f * cells, 1.0f, 0.75f * cells };
    water.first_instance = add_box(scene, centre, size, white, 0.0f);
    scene->batches[scene->batch_count++] = water;
}

static void add_effect_at(const Assets *assets, Scene *scene, uint32_t kind, float quality, float x, float ground_y,
    float z, float cells, float time) {
    float centre[3];
    float size[3];
    effect_box(kind, x, ground_y, z, cells, centre, size);
    const uint32_t first = add_box(scene, centre, size, white, time);
    scene->batches[scene->batch_count++] = effect_batch(assets, kind, quality, first, 1u);
}

static const char *const kind_names[4] = { "inferno", "stone-eruption", "waterspout", "slime-splash" };
/* A cell size per kind: a building's fire 2.4 cells across, the cave-in 2.6, the water column 2.4, the splash 2. */
static const float kind_cells[4] = { 2.4f, 2.6f, 2.4f, 2.0f };
static const float shot_times[4] = { 2.0f, 1.4f, 2.0f, 0.55f };

/* The game view: four effects round the middle of the classic or top-down camera's ground. */
static void game_scene(const Assets *assets, Scene *scene, bool top_down, bool night) {
    memset(scene, 0, sizeof(*scene));
    scene_light(scene, night);
    const float target[3] = { 0.0f, 0.0f, 0.0f };
    const float classic_distance = 21.0f;
    scene->camera = top_down
        ? camera_at(target, 180.0f, -88.0f, 45.0f, classic_distance / 1.2f, (float)WIDTH / (float)HEIGHT)
        : camera_at(target, -60.0f, -45.0f, 45.0f, classic_distance, (float)WIDTH / (float)HEIGHT);
    if (top_down) {
        scene->post.world_curvature[0] = 1.0f / 160.0f;
    }
    city(assets, scene, 40.0f);
    static const float spots[4][2] = { { -4.0f, -2.5f }, { 4.0f, -2.5f }, { -4.0f, 3.0f }, { 4.0f, 3.0f } };
    burning_building(assets, scene, spots[0][0], spots[0][1], 1.8f, 1.5f, shot_times[0]);
    water_patch(assets, scene, spots[2][0], spots[2][1], kind_cells[2]);
    for (uint32_t kind = 1u; kind < 4u; ++kind) {
        add_effect(assets, scene, kind, 1.0f, spots[kind][0], spots[kind][1], kind_cells[kind], shot_times[kind]);
    }
    if (night) {
        /* (RFC 0038: the waterspout's light floor, so that it reads under the moon.) */
        scene->batches[scene->batch_count - 2u].surface_parameters0[2] = 0.35f;
    }
}

/* One effect close up, on its own patch of ground (the classic camera's angles, nearer). */
static void close_scene(const Assets *assets, Scene *scene, uint32_t kind, float time, float distance, float aspect,
    float quality) {
    memset(scene, 0, sizeof(*scene));
    scene_light(scene, false);
    const float target[3] = { 0.0f, 0.75f, 0.0f };
    scene->camera = camera_at(target, -60.0f, -35.0f, 45.0f, distance, aspect);
    BTBHGPUSceneGeometryBatch ground = lit_batch(assets->ground, 92u, 94u, 98u);
    const float ground_centre[3] = { 0.0f, 0.0f, 0.0f };
    const float ground_size[3] = { 12.0f, 1.0f, 12.0f };
    ground.first_instance = add_box(scene, ground_centre, ground_size, white, 0.0f);
    scene->batches[scene->batch_count++] = ground;
    if (kind == BTBH_GPU_SCENE_EFFECT_VOLUME_WATERSPOUT) {
        water_patch(assets, scene, 0.0f, 0.0f, kind_cells[kind]);
    }
    add_effect(assets, scene, kind, quality, 0.0f, 0.0f, kind_cells[kind], time);
}

static BTBHGPUResult render_scene(const Assets *assets, BTBHGPUTexture *target, const Scene *scene, uint32_t width,
    uint32_t height, BTBHGPUSceneReport *report) {
    memset(report, 0, sizeof(*report));
    return btbh_gpu_window_scene_render_to_target(
        assets->window, target,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, width, height,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &scene->post,
        &scene->instances[0][0], scene->instance_count, scene->instance_count,
        scene->batches, NULL, NULL, scene->batch_count,
        scene->clear[0], scene->clear[1], scene->clear[2], 255u, report);
}

static void render_or_die(const Assets *assets, BTBHGPUTexture *target, const Scene *scene, uint32_t width,
    uint32_t height, const char *name) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = render_scene(assets, target, scene, width, height, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "%s: %s\n", name, report.message);
        exit(1);
    }
}

static void set_budget(const Assets *assets, uint32_t full_max, uint32_t half_max, float fraction) {
    BTBHGPUSceneEffectVolumeBudget budget;
    btbh_gpu_scene_effect_volume_budget_defaults(&budget);
    budget.full_max = full_max;
    budget.half_max = half_max;
    budget.half_screen_fraction = fraction;
    CHECK(btbh_gpu_window_scene_set_effect_volume_budget(assets->window, &budget, NULL) == BTBH_GPU_OK);
}

static void write_png(const char *folder, const char *name, const uint8_t *pixels, uint32_t width, uint32_t height) {
    char path[1200];
    (void)snprintf(path, sizeof(path), "%s/%s.png", folder, name);
    if (btbh_gpu_write_png_rgba8(path, width, height, pixels) != BTBH_GPU_OK) {
        fprintf(stderr, "could not write %s\n", path);
        exit(1);
    }
    printf("wrote %s\n", path);
}

/* ------------------------------------------------------------------------------------------------- shots */

static void shots(const Assets *assets, const char *folder) {
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    BTBHGPUTexture *target = btbh_gpu_window_render_target_create(assets->window, WIDTH, HEIGHT,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    CHECK(target != NULL);
    static Scene scene;
    for (int view = 0; view < 2; ++view) {
        for (int night = 0; night < 2; ++night) {
            game_scene(assets, &scene, view == 1, night == 1);
            char name[64];
            (void)snprintf(name, sizeof(name), "effect-volumes-%s-%s", view == 1 ? "top-down" : "classic",
                night == 1 ? "night" : "day");
            /* (Twice: the first frame makes the pipelines.) */
            render_or_die(assets, target, &scene, WIDTH, HEIGHT, name);
            render_or_die(assets, target, &scene, WIDTH, HEIGHT, name);
            uint8_t *pixels = read_texture(assets->window, target);
            write_png(folder, name, pixels, WIDTH, HEIGHT);
            free(pixels);
        }
    }
    btbh_gpu_texture_destroy(target);
    /* The contact sheet: a row per effect, four times each. */
    BTBHGPUTexture *tile = btbh_gpu_window_render_target_create(assets->window, TILE, TILE,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    CHECK(tile != NULL);
    static const float sheet_times[4][4] = {
        { 0.5f, 1.5f, 2.5f, 3.5f },
        { 0.0f, 0.8f, 1.6f, 2.6f },
        { 0.5f, 1.5f, 2.5f, 3.5f },
        { 0.2f, 0.5f, 0.8f, 1.2f },
    };
    const uint32_t sheet_width = TILE * 4u;
    uint8_t *sheet = calloc((size_t)sheet_width * sheet_width * 4u, 1u);
    CHECK(sheet != NULL);
    for (uint32_t kind = 0u; kind < 4u; ++kind) {
        for (uint32_t column = 0u; column < 4u; ++column) {
            close_scene(assets, &scene, kind, sheet_times[kind][column], 5.2f, 1.0f, 1.0f);
            render_or_die(assets, tile, &scene, TILE, TILE, kind_names[kind]);
            render_or_die(assets, tile, &scene, TILE, TILE, kind_names[kind]);
            uint8_t *pixels = read_texture(assets->window, tile);
            for (uint32_t row = 0u; row < TILE; ++row) {
                memcpy(&sheet[(((size_t)(kind * TILE + row) * sheet_width) + (size_t)column * TILE) * 4u],
                    &pixels[(size_t)row * TILE * 4u], (size_t)TILE * 4u);
            }
            free(pixels);
        }
    }
    write_png(folder, "effect-volumes-close-up-sheet", sheet, sheet_width, sheet_width);
    /* The light floor at night: the waterspout close up at floors 0, 0.2, 0.35 and 0.5. */
    static const float floors[4] = { 0.0f, 0.2f, 0.35f, 0.5f };
    for (uint32_t column = 0u; column < 4u; ++column) {
        close_scene(assets, &scene, BTBH_GPU_SCENE_EFFECT_VOLUME_WATERSPOUT, 2.0f, 5.2f, 1.0f, 1.0f);
        scene_light(&scene, true);
        scene.batches[scene.batch_count - 1u].surface_parameters0[2] = floors[column];
        render_or_die(assets, tile, &scene, TILE, TILE, "floor");
        render_or_die(assets, tile, &scene, TILE, TILE, "floor");
        uint8_t *pixels = read_texture(assets->window, tile);
        for (uint32_t row = 0u; row < TILE; ++row) {
            memcpy(&sheet[(((size_t)row * sheet_width) + (size_t)column * TILE) * 4u], &pixels[(size_t)row * TILE * 4u],
                (size_t)TILE * 4u);
        }
        free(pixels);
    }
    write_png(folder, "effect-volumes-night-light-floor", sheet, sheet_width, TILE);
    free(sheet);
    btbh_gpu_texture_destroy(tile);
    /* A close inferno (a kaiju cam by a fire) at full and at half resolution, 960 x 540 each, side by side. */
    const uint32_t half_width = WIDTH / 2u;
    const uint32_t half_height = HEIGHT / 2u;
    BTBHGPUTexture *pair = btbh_gpu_window_render_target_create(assets->window, half_width, half_height,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    CHECK(pair != NULL);
    uint8_t *both = calloc((size_t)WIDTH * half_height * 4u, 1u);
    CHECK(both != NULL);
    for (uint32_t column = 0u; column < 2u; ++column) {
        set_budget(assets, UINT32_MAX, UINT32_MAX, column == 0u ? 0.0f : 0.15f);
        close_scene(assets, &scene, BTBH_GPU_SCENE_EFFECT_VOLUME_INFERNO, shot_times[0], 4.2f,
            (float)WIDTH / (float)HEIGHT, 1.0f);
        render_or_die(assets, pair, &scene, half_width, half_height, "full or half");
        uint8_t *pixels = read_texture(assets->window, pair);
        for (uint32_t row = 0u; row < half_height; ++row) {
            memcpy(&both[(((size_t)row * WIDTH) + (size_t)column * half_width) * 4u],
                &pixels[(size_t)row * half_width * 4u], (size_t)half_width * 4u);
        }
        free(pixels);
    }
    set_budget(assets, UINT32_MAX, UINT32_MAX, BTBH_GPU_SCENE_EFFECT_VOLUME_HALF_SCREEN_FRACTION_DEFAULT);
    write_png(folder, "effect-volumes-close-full-and-half", both, WIDTH, half_height);
    free(both);
    btbh_gpu_texture_destroy(pair);
}

/* ------------------------------------------------------------------------------------------------- bench */

#define BENCH_WARM 12
#define BENCH_FRAMES 48
#define BENCH_SAMPLES 3
#define BENCH_CONFIGS 40

typedef struct BenchConfig {
    char name[64];
    Scene scene;
    /* Its budget: full_max, and the half-resolution fraction. */
    uint32_t full_max;
    float half_fraction;
    double times[BENCH_SAMPLES];
    uint32_t sample_count;
    uint32_t instances;
    /* The instances drawn at full and at half resolution (the stats of its first frame). */
    uint32_t full_count;
    uint32_t half_count;
} BenchConfig;

static BenchConfig configs[BENCH_CONFIGS];

static void bench_scene(const Assets *assets, Scene *scene, int kind, uint32_t count, float quality) {
    memset(scene, 0, sizeof(*scene));
    scene_light(scene, false);
    const float target[3] = { 0.0f, 0.0f, 0.0f };
    scene->camera = camera_at(target, -60.0f, -45.0f, 45.0f, 21.0f, (float)WIDTH / (float)HEIGHT);
    city(assets, scene, 40.0f);
    if (kind < 0) {
        return;
    }
    /* Up to ten spots over the classic camera's ground, about 4 cells apart. */
    static const float spots[10][2] = {
        { -6.0f, -2.5f }, { -2.0f, -3.5f }, { 2.0f, -2.5f }, { 6.0f, -3.0f }, { 0.0f, 0.5f },
        { -6.0f, 3.0f }, { -2.0f, 4.0f }, { 2.0f, 3.5f }, { 6.0f, 3.0f }, { 4.0f, 0.0f },
    };
    const uint32_t first = scene->instance_count;
    for (uint32_t index = 0u; index < count; ++index) {
        float centre[3];
        float size[3];
        effect_box((uint32_t)kind, spots[index][0], 0.0f, spots[index][1], kind_cells[kind], centre, size);
        (void)add_box(scene, centre, size, white, shot_times[kind] + 0.37f * (float)index);
    }
    scene->batches[scene->batch_count++] = effect_batch(assets, (uint32_t)kind, quality, first, count);
}

static double median3(const double *values, uint32_t count) {
    double sorted[BENCH_SAMPLES];
    memcpy(sorted, values, count * sizeof(double));
    for (uint32_t i = 0u; i < count; ++i) {
        for (uint32_t j = i + 1u; j < count; ++j) {
            if (sorted[j] < sorted[i]) {
                const double t = sorted[i];
                sorted[i] = sorted[j];
                sorted[j] = t;
            }
        }
    }
    return sorted[count / 2u];
}

static void bench(const Assets *assets, const char *folder) {
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    BTBHGPUTexture *target = btbh_gpu_window_render_target_create(assets->window, WIDTH, HEIGHT,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    CHECK(target != NULL);
    for (uint32_t index = 0u; index < BENCH_CONFIGS; ++index) {
        configs[index].full_max = UINT32_MAX;
        configs[index].half_fraction = BTBH_GPU_SCENE_EFFECT_VOLUME_HALF_SCREEN_FRACTION_DEFAULT;
    }
    uint32_t config_count = 0u;
    (void)snprintf(configs[config_count].name, sizeof(configs[0].name), "no effects");
    bench_scene(assets, &configs[config_count].scene, -1, 0u, 1.0f);
    config_count += 1u;
    static const uint32_t counts[3] = { 1u, 5u, 10u };
    static const float qualities[2] = { 1.0f, 0.5f };
    for (int kind = 0; kind < 4; ++kind) {
        for (int q = 0; q < 2; ++q) {
            for (int c = 0; c < 3; ++c) {
                BenchConfig *config = &configs[config_count++];
                (void)snprintf(config->name, sizeof(config->name), "%s x%u q%.1f", kind_names[kind], counts[c],
                    (double)qualities[q]);
                config->instances = counts[c];
                bench_scene(assets, &config->scene, kind, counts[c], qualities[q]);
            }
        }
    }
    /* Ten infernos with four at full resolution (the budget's full_max), the rest at half; and all ten at half. */
    for (uint32_t full = 0u; full < 2u; ++full) {
        BenchConfig *config = &configs[config_count++];
        (void)snprintf(config->name, sizeof(config->name), "inferno x10 q1.0 full %u", full * 4u);
        config->instances = 10u;
        config->full_max = full * 4u;
        bench_scene(assets, &config->scene, 0, 10u, 1.0f);
    }
    /* The close ups: one effect over most of a 1920 x 1080 frame (what a kaiju cam near a fire would draw), at full
       resolution (the fraction 0) and at half (the default budget). */
    for (int half = 0; half < 2; ++half) {
        for (int kind = 0; kind < 4; ++kind) {
            BenchConfig *config = &configs[config_count++];
            (void)snprintf(config->name, sizeof(config->name), "%s close-up q1.0 %s", kind_names[kind],
                half == 1 ? "half" : "full");
            config->instances = 1u;
            config->half_fraction = half == 1 ? BTBH_GPU_SCENE_EFFECT_VOLUME_HALF_SCREEN_FRACTION_DEFAULT : 0.0f;
            close_scene(assets, &config->scene, (uint32_t)kind, shot_times[kind], 4.2f, (float)WIDTH / (float)HEIGHT,
                1.0f);
        }
    }
    CHECK(config_count <= BENCH_CONFIGS);
    SDL_GPUDevice *device = assets->window->device->gpu;
    for (uint32_t index = 0u; index < config_count; ++index) {
        /* (The pipelines, before anything is timed.) */
        set_budget(assets, configs[index].full_max, UINT32_MAX, configs[index].half_fraction);
        render_or_die(assets, target, &configs[index].scene, WIDTH, HEIGHT, configs[index].name);
        BTBHGPUSceneEffectVolumeStats stats;
        btbh_gpu_window_scene_effect_volume_stats(assets->window, &stats);
        configs[index].full_count = stats.full_count;
        configs[index].half_count = stats.half_count;
    }
    for (uint32_t sample = 0u; sample < BENCH_SAMPLES; ++sample) {
        for (uint32_t index = 0u; index < config_count; ++index) {
            BenchConfig *config = &configs[index];
            set_budget(assets, config->full_max, UINT32_MAX, config->half_fraction);
            uint64_t started = 0u;
            for (int frame = 0; frame < BENCH_WARM + BENCH_FRAMES; ++frame) {
                if (frame == BENCH_WARM) {
                    (void)SDL_WaitForGPUIdle(device);
                    started = SDL_GetTicksNS();
                }
                render_or_die(assets, target, &config->scene, WIDTH, HEIGHT, config->name);
            }
            (void)SDL_WaitForGPUIdle(device);
            config->times[config->sample_count++] = (double)(SDL_GetTicksNS() - started) / 1.0e6 / BENCH_FRAMES;
        }
    }
    char path[1200];
    (void)snprintf(path, sizeof(path), "%s/bench.txt", folder);
    FILE *file = fopen(path, "w");
    const double base = median3(configs[0].times, configs[0].sample_count);
    for (int pass = 0; pass < 2; ++pass) {
        FILE *out = pass == 0 ? stdout : file;
        if (out == NULL) {
            continue;
        }
        fprintf(out, "effect volumes, %ux%u, wall-clock ms a frame (median of %d samples of %d frames)\n", WIDTH,
            HEIGHT, BENCH_SAMPLES, BENCH_FRAMES);
        fprintf(out, "%-34s %9s %9s %12s %10s\n", "config", "frame", "+effects", "per instance", "full/half");
        for (uint32_t index = 0u; index < config_count; ++index) {
            const double time = median3(configs[index].times, configs[index].sample_count);
            const BenchConfig *config = &configs[index];
            const bool close_up = strstr(config->name, "close-up") != NULL;
            if (index == 0u) {
                fprintf(out, "%-34s %9.3f\n", config->name, time);
            } else if (close_up) {
                fprintf(out, "%-34s %9.3f %9s %12s %6u/%u\n", config->name, time, "(own)", "", config->full_count,
                    config->half_count);
            } else {
                fprintf(out, "%-34s %9.3f %9.3f %12.3f %6u/%u\n", config->name, time, time - base,
                    (time - base) / (double)config->instances, config->full_count, config->half_count);
            }
        }
    }
    if (file != NULL) {
        fclose(file);
    }
    /* The close ups' own scene without the effect, for their difference. */
    set_budget(assets, UINT32_MAX, UINT32_MAX, BTBH_GPU_SCENE_EFFECT_VOLUME_HALF_SCREEN_FRACTION_DEFAULT);
    Scene *plain = &configs[0].scene;
    for (int kind = 0; kind < 4; ++kind) {
        close_scene(assets, plain, (uint32_t)kind, shot_times[kind], 4.2f, (float)WIDTH / (float)HEIGHT, 1.0f);
        plain->batch_count -= 1u;
        double samples[BENCH_SAMPLES];
        for (uint32_t sample = 0u; sample < BENCH_SAMPLES; ++sample) {
            uint64_t started = 0u;
            for (int frame = 0; frame < BENCH_WARM + BENCH_FRAMES; ++frame) {
                if (frame == BENCH_WARM) {
                    (void)SDL_WaitForGPUIdle(device);
                    started = SDL_GetTicksNS();
                }
                render_or_die(assets, target, plain, WIDTH, HEIGHT, "close-up plain");
            }
            (void)SDL_WaitForGPUIdle(device);
            samples[sample] = (double)(SDL_GetTicksNS() - started) / 1.0e6 / BENCH_FRAMES;
        }
        const double without = median3(samples, BENCH_SAMPLES);
        for (uint32_t half = 0u; half < 2u; ++half) {
            const BenchConfig *config = &configs[config_count - 8u + half * 4u + (uint32_t)kind];
            const double with = median3(config->times, BENCH_SAMPLES);
            printf("%-34s without the effect %7.3f, the effect %7.3f\n", config->name, without, with - without);
            file = fopen(path, "a");
            if (file != NULL) {
                fprintf(file, "%-34s without the effect %7.3f, the effect %7.3f\n", config->name, without,
                    with - without);
                fclose(file);
            }
        }
    }
    btbh_gpu_texture_destroy(target);
}

/* ------------------------------------------------------------------------------------------------- checks */

#define CHECK_WIDTH 256u
#define CHECK_HEIGHT 144u
#define CHECK_TEXELS (CHECK_WIDTH * CHECK_HEIGHT)

static int checks;

static void pass(const char *what) {
    checks += 1;
    printf("  ok: %s\n", what);
}

static BTBHGPUSceneEffectVolumeStats stats_of(const Assets *assets) {
    BTBHGPUSceneEffectVolumeStats stats;
    memset(&stats, 0xff, sizeof(stats));
    btbh_gpu_window_scene_effect_volume_stats(assets->window, &stats);
    return stats;
}

static void expect_stats(const Assets *assets, uint32_t full, uint32_t half, uint32_t skipped, uint32_t off_screen,
    const char *what) {
    const BTBHGPUSceneEffectVolumeStats stats = stats_of(assets);
    if (stats.full_count != full || stats.half_count != half || stats.skipped_count != skipped ||
        stats.off_screen_count != off_screen) {
        fprintf(stderr, "%s: stats full %u half %u skipped %u off %u, wanted %u %u %u %u\n", what, stats.full_count,
            stats.half_count, stats.skipped_count, stats.off_screen_count, full, half, skipped, off_screen);
        exit(1);
    }
    pass(what);
}

/* The mean of |a - b| over the colour channels, in levels. */
static double mean_difference(const uint8_t *a, const uint8_t *b, uint32_t texels) {
    double sum = 0.0;
    for (uint32_t index = 0u; index < texels; ++index) {
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            sum += fabs((double)a[index * 4u + channel] - (double)b[index * 4u + channel]);
        }
    }
    return sum / (3.0 * (double)texels);
}

static double mean_level(const uint8_t *a, uint32_t texels) {
    double sum = 0.0;
    for (uint32_t index = 0u; index < texels; ++index) {
        sum += (double)a[index * 4u] + (double)a[index * 4u + 1u] + (double)a[index * 4u + 2u];
    }
    return sum / (3.0 * (double)texels);
}

static uint8_t *render_read(const Assets *assets, BTBHGPUTexture *target, const Scene *scene, const char *name) {
    render_or_die(assets, target, scene, CHECK_WIDTH, CHECK_HEIGHT, name);
    return read_texture(assets->window, target);
}

/* The budget's rules and a batch's, on the CPU. */
static void check_rules(const Assets *assets) {
    puts("the rules:");
    BTBHGPUSceneEffectVolumeBudget budget;
    memset(&budget, 0xab, sizeof(budget));
    btbh_gpu_scene_effect_volume_budget_defaults(&budget);
    CHECK(budget.full_max == UINT32_MAX && budget.half_max == UINT32_MAX && budget.flags == 0u);
    CHECK(budget.half_screen_fraction == BTBH_GPU_SCENE_EFFECT_VOLUME_HALF_SCREEN_FRACTION_DEFAULT);
    CHECK(budget.reserved[0] == 0u && budget.reserved[3] == 0u);
    btbh_gpu_scene_effect_volume_budget_defaults(NULL);
    pass("the defaults (no limits, half resolution from 15% of the frame)");
    CHECK(btbh_gpu_effect_volume_budget_problem(&budget) == NULL);
    static const float bad_fractions[3] = { -0.1f, 1.5f, NAN };
    for (int index = 0; index < 3; ++index) {
        BTBHGPUSceneEffectVolumeBudget bad = budget;
        bad.half_screen_fraction = bad_fractions[index];
        CHECK(btbh_gpu_effect_volume_budget_problem(&bad) != NULL);
    }
    BTBHGPUSceneEffectVolumeBudget bad = budget;
    bad.flags = 1u;
    CHECK(btbh_gpu_effect_volume_budget_problem(&bad) != NULL);
    bad = budget;
    bad.reserved[2] = 1u;
    CHECK(btbh_gpu_effect_volume_budget_problem(&bad) != NULL);
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    CHECK(btbh_gpu_window_scene_set_effect_volume_budget(NULL, &budget, &report) == BTBH_GPU_INVALID_ARGUMENT);
    bad = budget;
    bad.half_screen_fraction = 2.0f;
    CHECK(btbh_gpu_window_scene_set_effect_volume_budget(assets->window, &bad, &report) == BTBH_GPU_INVALID_ARGUMENT);
    CHECK(report.result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, "half_screen_fraction") != NULL);
    CHECK(btbh_gpu_window_scene_set_effect_volume_budget(assets->window, NULL, &report) == BTBH_GPU_OK);
    CHECK(report.result == BTBH_GPU_OK && report.message[0] == '\0');
    btbh_gpu_window_scene_effect_volume_stats(NULL, NULL);
    btbh_gpu_window_scene_effect_volume_stats(assets->window, NULL);
    pass("a budget's refusals (fraction outside 0..1 or NaN, flags, reserved, a NULL window), NULL as the defaults");
    /* The ranking: nearest first; the fraction 0.2 sends the second to half; full 2, half 1. */
    BTBHGPUEffectVolumeCandidate candidates[5] = {
        { 4.0f, 0.02f, 3u, 3u }, { 1.0f, 0.05f, 0u, 0u }, { 5.0f, 0.0f, 4u, 4u }, { 2.0f, 0.5f, 1u, 1u },
        { 3.0f, 0.01f, 2u, 2u },
    };
    qsort(candidates, 5u, sizeof(candidates[0]), btbh_gpu_effect_volume_candidate_compare);
    for (uint32_t index = 0u; index < 5u; ++index) {
        CHECK(candidates[index].slot == index);
    }
    uint8_t tiers[5];
    BTBHGPUSceneEffectVolumeBudget ranked = budget;
    ranked.full_max = 2u;
    ranked.half_max = 1u;
    ranked.half_screen_fraction = 0.2f;
    btbh_gpu_effect_volume_rank(&ranked, candidates, 5u, tiers);
    CHECK(tiers[0] == BTBH_GPU_EFFECT_VOLUME_FULL && tiers[1] == BTBH_GPU_EFFECT_VOLUME_HALF &&
        tiers[2] == BTBH_GPU_EFFECT_VOLUME_FULL && tiers[3] == BTBH_GPU_EFFECT_VOLUME_SKIPPED &&
        tiers[4] == BTBH_GPU_EFFECT_VOLUME_SKIPPED);
    ranked.half_max = UINT32_MAX;
    btbh_gpu_effect_volume_rank(&ranked, candidates, 5u, tiers);
    CHECK(tiers[3] == BTBH_GPU_EFFECT_VOLUME_HALF && tiers[4] == BTBH_GPU_EFFECT_VOLUME_HALF);
    ranked.full_max = UINT32_MAX;
    ranked.half_screen_fraction = 0.0f;
    btbh_gpu_effect_volume_rank(&ranked, candidates, 5u, tiers);
    for (uint32_t index = 0u; index < 5u; ++index) {
        CHECK(tiers[index] == BTBH_GPU_EFFECT_VOLUME_FULL);
    }
    /* A tie in distance goes by order. */
    BTBHGPUEffectVolumeCandidate tie[2] = { { 1.0f, 0.0f, 7u, 1u }, { 1.0f, 0.0f, 3u, 0u } };
    qsort(tie, 2u, sizeof(tie[0]), btbh_gpu_effect_volume_candidate_compare);
    CHECK(tie[0].order == 3u && tie[1].order == 7u);
    pass("the ranking (nearest first, ties in order; the fraction, full_max, half_max, then skipped)");
    /* A batch's refusals. */
    BTBHGPUSceneGeometryBatch good = effect_batch(assets, BTBH_GPU_SCENE_EFFECT_VOLUME_WATERSPOUT, 1.0f, 0u, 1u);
    good.surface_parameters0[2] = 1.0f;
    CHECK(btbh_gpu_effect_volume_problem(&good) == NULL);
    struct {
        const char *needle;
        int field;
    } refusals[] = {
        { "kind", 0 }, { "quality", 1 }, { "light floor", 2 }, { "light floor", 3 }, { "surface_parameters0[3]", 4 },
        { "instance_buffer", 5 }, { "stencil", 6 }, { "stencil", 7 },
    };
    for (size_t index = 0u; index < sizeof(refusals) / sizeof(refusals[0]); ++index) {
        BTBHGPUSceneGeometryBatch batch = good;
        switch (refusals[index].field) {
            case 0: batch.surface_parameters0[0] = 4.0f; break;
            case 1: batch.surface_parameters0[1] = 0.1f; break;
            case 2: batch.surface_parameters0[2] = 1.01f; break;
            case 3: batch.surface_parameters0[2] = -0.01f; break;
            case 4: batch.surface_parameters0[3] = 1.0f; break;
            case 5: batch.instance_buffer = (BTBHGPUInstanceBuffer *)(uintptr_t)16u; break;
            case 6: batch.stencil_reference = 1u; break;
            default: batch.stencil_compare = BTBH_GPU_SCENE_DEPTH_LESS; break;
        }
        const char *problem = btbh_gpu_effect_volume_problem(&batch);
        if (problem == NULL || strstr(problem, refusals[index].needle) == NULL) {
            fprintf(stderr, "refusal %d: %s\n", refusals[index].field, problem != NULL ? problem : "(none)");
            exit(1);
        }
    }
    pass("a batch's refusals (kind, quality, the light floor outside 0..1, [3], an instance buffer, a stencil)");
}

/* What the GPU draws (into a 256 x 144 target). */
static void check_frames(const Assets *assets) {
    puts("the frames (256 x 144, into a target):");
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    BTBHGPUTexture *target = btbh_gpu_window_render_target_create(assets->window, CHECK_WIDTH, CHECK_HEIGHT,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    CHECK(target != NULL);
    static Scene scene;
    static Scene plain;
    const float aspect = (float)CHECK_WIDTH / (float)CHECK_HEIGHT;
    close_scene(assets, &scene, BTBH_GPU_SCENE_EFFECT_VOLUME_INFERNO, shot_times[0], 4.2f, aspect, 1.0f);
    plain = scene;
    plain.batch_count -= 1u;
    set_budget(assets, UINT32_MAX, UINT32_MAX, BTBH_GPU_SCENE_EFFECT_VOLUME_HALF_SCREEN_FRACTION_DEFAULT);
    uint8_t *none = render_read(assets, target, &plain, "none");
    expect_stats(assets, 0u, 0u, 0u, 0u, "a frame without effect volumes counts none");
    uint8_t *half = render_read(assets, target, &scene, "half");
    expect_stats(assets, 0u, 1u, 0u, 0u, "a close inferno draws at half resolution by the default budget");
    set_budget(assets, UINT32_MAX, UINT32_MAX, 0.0f);
    uint8_t *full = render_read(assets, target, &scene, "full");
    expect_stats(assets, 1u, 0u, 0u, 0u, "at full resolution with the fraction 0");
    const double added = mean_difference(full, none, CHECK_TEXELS);
    const double apart = mean_difference(half, full, CHECK_TEXELS);
    printf("  the effect adds %.2f levels a channel on average; half against full %.2f\n", added, apart);
    CHECK(added > 4.0);
    CHECK(apart < 0.25 * added);
    pass("half resolution within a quarter of what the effect adds (aligned, not flipped or shifted)");
    set_budget(assets, 0u, 0u, BTBH_GPU_SCENE_EFFECT_VOLUME_HALF_SCREEN_FRACTION_DEFAULT);
    uint8_t *skipped = render_read(assets, target, &scene, "skipped");
    expect_stats(assets, 0u, 0u, 1u, 0u, "a budget of none skips it");
    CHECK(memcmp(skipped, none, (size_t)CHECK_TEXELS * 4u) == 0);
    BTBHGPUSceneEffectVolumeBudget refused;
    btbh_gpu_scene_effect_volume_budget_defaults(&refused);
    refused.flags = 2u;
    CHECK(btbh_gpu_window_scene_set_effect_volume_budget(assets->window, &refused, NULL) == BTBH_GPU_INVALID_ARGUMENT);
    free(skipped);
    skipped = render_read(assets, target, &scene, "skipped again");
    expect_stats(assets, 0u, 0u, 1u, 0u, "a refused budget keeps the one it had");
    CHECK(memcmp(skipped, none, (size_t)CHECK_TEXELS * 4u) == 0);
    pass("skipped, the frame is the one without the effect, to the byte");
    /* Behind the camera. */
    set_budget(assets, UINT32_MAX, UINT32_MAX, BTBH_GPU_SCENE_EFFECT_VOLUME_HALF_SCREEN_FRACTION_DEFAULT);
    static Scene behind;
    behind = scene;
    float *matrix = behind.instances[behind.batches[behind.batch_count - 1u].first_instance];
    const float target_point[3] = { 0.0f, 0.75f, 0.0f };
    for (int axis = 0; axis < 3; ++axis) {
        matrix[12 + axis] = behind.camera.position[axis] + 3.0f * (behind.camera.position[axis] - target_point[axis]);
    }
    uint8_t *off = render_read(assets, target, &behind, "behind");
    expect_stats(assets, 0u, 0u, 0u, 1u, "an effect behind the camera is off the screen");
    CHECK(memcmp(off, none, (size_t)CHECK_TEXELS * 4u) == 0);
    pass("off the screen, the frame is the one without the effect, to the byte");
    /* Three instances of one batch: full, half, skipped (full 1, half 1, the fraction 0), against the two drawn. */
    static Scene three;
    memset(&three, 0, sizeof(three));
    scene_light(&three, false);
    const float middle[3] = { 0.0f, 0.0f, 0.0f };
    three.camera = camera_at(middle, -60.0f, -45.0f, 45.0f, 21.0f, aspect);
    city(assets, &three, 40.0f);
    static Scene two;
    two = three;
    /* Along the view: near, middle and far (in the batch: middle, far, near). */
    static const float spots[3][2] = { { 2.0f, 0.0f }, { -4.0f, 6.0f }, { 5.0f, -5.0f } };
    for (int which = 0; which < 3; ++which) {
        float centre[3];
        float size[3];
        effect_box(BTBH_GPU_SCENE_EFFECT_VOLUME_INFERNO, spots[which][0], 0.0f, spots[which][1], 2.4f, centre, size);
        (void)add_box(&three, centre, size, white, 1.0f + (float)which);
        if (which != 1) {
            (void)add_box(&two, centre, size, white, 1.0f + (float)which);
        }
    }
    three.batches[three.batch_count++] = effect_batch(assets, BTBH_GPU_SCENE_EFFECT_VOLUME_INFERNO, 1.0f,
        three.instance_count - 3u, 3u);
    two.batches[two.batch_count++] = effect_batch(assets, BTBH_GPU_SCENE_EFFECT_VOLUME_INFERNO, 1.0f,
        two.instance_count - 2u, 2u);
    set_budget(assets, 1u, 1u, 0.0f);
    uint8_t *mixed = render_read(assets, target, &three, "three");
    expect_stats(assets, 1u, 1u, 1u, 0u, "three instances of a batch: one full, one half, one skipped");
    set_budget(assets, 1u, UINT32_MAX, 0.0f);
    uint8_t *reference = render_read(assets, target, &two, "two");
    expect_stats(assets, 1u, 1u, 0u, 0u, "the nearer two alone: one full, one half");
    const double mixed_apart = mean_difference(mixed, reference, CHECK_TEXELS);
    printf("  three against the nearer two: %.4f levels\n", mixed_apart);
    CHECK(memcmp(mixed, reference, (size_t)CHECK_TEXELS * 4u) == 0);
    pass("the farthest skipped, the nearest full, the middle half: the nearer two's frame, to the byte");
    /* The light floor: a waterspout close up at night, floor 0 and 0.6. */
    set_budget(assets, UINT32_MAX, UINT32_MAX, BTBH_GPU_SCENE_EFFECT_VOLUME_HALF_SCREEN_FRACTION_DEFAULT);
    static Scene water;
    close_scene(assets, &water, BTBH_GPU_SCENE_EFFECT_VOLUME_WATERSPOUT, 2.0f, 5.2f, aspect, 1.0f);
    scene_light(&water, true);
    uint8_t *dark = render_read(assets, target, &water, "floor 0");
    water.batches[water.batch_count - 1u].surface_parameters0[2] = 0.6f;
    uint8_t *lit = render_read(assets, target, &water, "floor 0.6");
    printf("  the night frame's mean level: floor 0 %.2f, floor 0.6 %.2f\n", mean_level(dark, CHECK_TEXELS),
        mean_level(lit, CHECK_TEXELS));
    CHECK(mean_level(lit, CHECK_TEXELS) > mean_level(dark, CHECK_TEXELS) + 1.0);
    pass("the light floor brightens a waterspout at night");
    water.batches[water.batch_count - 1u].surface_parameters0[2] = 1.5f;
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = render_scene(assets, target, &water, CHECK_WIDTH, CHECK_HEIGHT, &report);
    CHECK(result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, "light floor") != NULL &&
        strstr(report.message, "EFFECT_VOLUME") != NULL);
    pass("a present refuses a light floor past 1, naming it");
    free(none);
    free(half);
    free(full);
    free(skipped);
    free(off);
    free(mixed);
    free(reference);
    free(dark);
    free(lit);
    btbh_gpu_texture_destroy(target);
}

/* The lazy creation log's entries since the last call: how many a prewarm covers, and of those how many are the half
   target's (its texture or sampler), each printed. */
static void lazy_entries(const Assets *assets, uint32_t *covered, uint32_t *half_target) {
    *covered = 0u;
    *half_target = 0u;
    static BTBHGPULazyCreationEntry entries[BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY];
    uint32_t count = BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY;
    while (count == BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY) {
        CHECK(btbh_gpu_window_lazy_creation_report(assets->window, entries, BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY,
            &count) == BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            if (entries[index].prewarm_covers == 0u) {
                continue;
            }
            *covered += 1u;
            *half_target += strstr(entries[index].name, "effect_volume_half_target") != NULL ? 1u : 0u;
            printf("    made: kind %u, %.3f ms, %s\n", (unsigned)entries[index].kind,
                (double)entries[index].microseconds / 1000.0, entries[index].name);
        }
    }
}

/* The prewarm (since 0.47.1, asked for by Be The Bullet Hell v2): a close inferno into a target at a render size no
   frame used yet, prewarmed first (_prewarm_render_to_target with the frame's batches) and not. */
static void check_prewarm(const Assets *assets) {
    puts("the prewarm (into a target at a new render size):");
    set_budget(assets, UINT32_MAX, UINT32_MAX, BTBH_GPU_SCENE_EFFECT_VOLUME_HALF_SCREEN_FRACTION_DEFAULT);
    btbh_gpu_window_set_lazy_creation_log_enabled(assets->window, 1u);
    for (int prewarmed = 1; prewarmed >= 0; --prewarmed) {
        const uint32_t width = prewarmed ? 200u : 224u;
        const uint32_t height = prewarmed ? 112u : 126u;
        BTBHGPUTextureReport texture_report;
        memset(&texture_report, 0, sizeof(texture_report));
        BTBHGPUTexture *target = btbh_gpu_window_render_target_create(assets->window, width, height,
            BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
        CHECK(target != NULL);
        static Scene scene;
        close_scene(assets, &scene, BTBH_GPU_SCENE_EFFECT_VOLUME_INFERNO, shot_times[0], 4.2f,
            (float)width / (float)height, 1.0f);
        uint32_t covered = 0u;
        uint32_t half_target = 0u;
        lazy_entries(assets, &covered, &half_target);
        if (prewarmed) {
            BTBHGPUSceneReport report;
            memset(&report, 0, sizeof(report));
            const BTBHGPUResult result = btbh_gpu_window_scene_prewarm_render_to_target(
                assets->window, target,
                shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
                shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
                shader_paths[8], shader_paths[9], shader_paths[10],
                SMOKE_SHADER_FORMAT, width, height, &scene.lighting, &scene.post, scene.batches, scene.batch_count,
                &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "prewarm: %s\n", report.message);
                exit(1);
            }
            printf("  the prewarm made %u GPU objects\n", (unsigned)report.prewarm_created_count);
            CHECK(report.prewarm_created_count >= 2u);
            lazy_entries(assets, &covered, &half_target);
        }
        render_or_die(assets, target, &scene, width, height, prewarmed ? "prewarmed" : "not prewarmed");
        expect_stats(assets, 0u, 1u, 0u, 0u, "the close inferno at half resolution");
        lazy_entries(assets, &covered, &half_target);
        printf("  %s: the frame made %u things a prewarm covers, %u of them the half target's\n",
            prewarmed ? "prewarmed" : "not prewarmed", (unsigned)covered, (unsigned)half_target);
        if (prewarmed) {
            CHECK(covered == 0u);
            pass("after a prewarm the frame makes nothing a prewarm covers, the half target among them");
        } else {
            CHECK(half_target == 1u);
            pass("without one the frame makes the half target, marked prewarm_covers");
        }
        btbh_gpu_texture_destroy(target);
    }
    btbh_gpu_window_set_lazy_creation_log_enabled(assets->window, 0u);
}

/* The window's frames: two views (present_views) and FSR 3. */
static void check_window(BTBHGPUDevice *device) {
    puts("the window (hidden):");
    const uint32_t width = 2u * CHECK_HEIGHT;
    const uint32_t height = CHECK_HEIGHT;
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH effect volume smoke",
        .width = (int)width,
        .height = (int)height,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport window_report;
    memset(&window_report, 0, sizeof(window_report));
    Assets assets;
    memset(&assets, 0, sizeof(assets));
    assets.window = btbh_gpu_window_create(&descriptor, &window_report);
    CHECK(assets.window != NULL);
    CHECK(btbh_gpu_window_claim(device, assets.window, &window_report) == BTBH_GPU_OK);
    assets.cube = cube_mesh(assets.window);
    assets.ground = ground_mesh(assets.window);
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    BTBHGPUTexture *frame = btbh_gpu_window_render_target_create(assets.window, width, height,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    CHECK(frame != NULL);
    static Scene scene;
    close_scene(&assets, &scene, BTBH_GPU_SCENE_EFFECT_VOLUME_INFERNO, shot_times[0], 4.2f, 1.0f, 1.0f);
    /* Two views, each a square half with the same camera (the right one shifted by half the width). */
    BTBHGPUSceneView views[2];
    memset(views, 0, sizeof(views));
    for (int view = 0; view < 2; ++view) {
        memcpy(views[view].view_projection, scene.camera.view_projection, sizeof(views[view].view_projection));
        for (int column = 0; column < 4; ++column) {
            views[view].view_projection[column * 4] *= 0.5f;
            views[view].view_projection[column * 4] +=
                (view == 0 ? -0.5f : 0.5f) * views[view].view_projection[column * 4 + 3];
        }
        memcpy(views[view].right, scene.camera.right, sizeof(views[view].right));
        memcpy(views[view].up, scene.camera.up, sizeof(views[view].up));
        memcpy(views[view].position, scene.camera.position, sizeof(views[view].position));
    }
    views[0].clip[0] = -1.0f;
    views[0].clip[2] = (float)height;
    views[1].clip[0] = 1.0f;
    views[1].clip[2] = -(float)height;
    uint8_t *pictures[2];
    for (int effects = 0; effects < 2; ++effects) {
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        BTBHGPUSceneViewReport view_reports[2];
        const BTBHGPUResult result = btbh_gpu_window_scene_present_views(assets.window,
            shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
            shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
            shader_paths[8], shader_paths[9], shader_paths[10],
            SMOKE_SHADER_FORMAT, width, height, views, 2u, &scene.lighting, &scene.post,
            &scene.instances[0][0], scene.instance_count, scene.instance_count, scene.batches, NULL, NULL,
            scene.batch_count - (effects == 0 ? 1u : 0u), 0u, 0u, 0u, 255u, view_reports, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "views: %s\n", report.message);
        }
        CHECK(result == BTBH_GPU_OK);
        BTBHGPUTextureReport copied;
        memset(&copied, 0, sizeof(copied));
        CHECK(btbh_gpu_window_copy_pending_scene_texture(assets.window, frame, &copied) == BTBH_GPU_OK);
        pictures[effects] = read_texture(assets.window, frame);
    }
    expect_stats(&assets, 0u, 1u, 0u, 0u, "two views: the instance counted once, at half resolution");
    double halves = 0.0;
    double added = 0.0;
    for (uint32_t row = 0u; row < height; ++row) {
        /* (Two columns by each edge of a half left out: the composite's bilinear tap there reaches the other view's
           half texels.) */
        for (uint32_t column = 2u; column + 2u < height; ++column) {
            const uint8_t *left = &pictures[1][((size_t)row * width + column) * 4u];
            const uint8_t *right = &pictures[1][((size_t)row * width + height + column) * 4u];
            const uint8_t *right_plain = &pictures[0][((size_t)row * width + height + column) * 4u];
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                halves += fabs((double)left[channel] - (double)right[channel]);
                added += fabs((double)right[channel] - (double)right_plain[channel]);
            }
        }
    }
    const double samples = 3.0 * (double)height * (double)(height - 4u);
    printf("  the halves apart %.3f levels; the effect adds %.2f\n", halves / samples, added / samples);
    CHECK(added / samples > 4.0);
    CHECK(halves / samples < 0.5);
    pass("two views: each half lays its own view's half-resolution effect, the halves alike");
    free(pictures[0]);
    free(pictures[1]);
    btbh_gpu_texture_destroy(frame);
    /* FSR 3: eight still frames of a square close inferno, the window's frame. */
    frame = btbh_gpu_window_render_target_create(assets.window, width, height, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    CHECK(frame != NULL);
    close_scene(&assets, &scene, BTBH_GPU_SCENE_EFFECT_VOLUME_INFERNO, shot_times[0], 4.2f, (float)width / (float)height,
        1.0f);
    BTBHGPUScenePost *post = &scene.post;
    post->upscale_mode = (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3;
    post->temporal_camera_near = 0.3f;
    post->temporal_camera_far = 120.0f;
    post->temporal_vertical_fov = 45.0f * PI_F / 180.0f;
    post->temporal_frame_seconds = 1.0f / 60.0f;
    post->temporal_meters_per_unit = 1.0f;
    post->temporal_reactive_scale = 1.0f;
    for (int effects = 0; effects < 2; ++effects) {
        for (uint32_t index = 0u; index < 8u; ++index) {
            BTBHGPUSceneReport report;
            memset(&report, 0, sizeof(report));
            const BTBHGPUResult result = smoke_present_instances(assets.window,
                shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
                shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
                shader_paths[8], shader_paths[9], shader_paths[10],
                SMOKE_SHADER_FORMAT, width, height,
                scene.camera.view_projection, scene.camera.right, scene.camera.up, scene.camera.position,
                &scene.lighting, &scene.post, &scene.instances[0][0], scene.instance_count, scene.instance_count,
                scene.batches, scene.batch_count - (effects == 0 ? 1u : 0u), 0u, 0u, 0u, 255u, &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "FSR 3: %s\n", report.message);
            }
            CHECK(result == BTBH_GPU_OK);
            BTBHGPUTextureReport copied;
            memset(&copied, 0, sizeof(copied));
            CHECK(btbh_gpu_window_copy_pending_scene_texture(assets.window, frame, &copied) == BTBH_GPU_OK);
        }
        pictures[effects] = read_texture(assets.window, frame);
    }
    expect_stats(&assets, 0u, 1u, 0u, 0u, "FSR 3: the close inferno at half resolution");
    const double fsr_added = mean_difference(pictures[1], pictures[0], width * height);
    printf("  FSR 3: the effect adds %.2f levels a channel on average\n", fsr_added);
    CHECK(fsr_added > 4.0);
    pass("FSR 3 draws it (the composite with the reactive mask)");
    free(pictures[0]);
    free(pictures[1]);
    btbh_gpu_texture_destroy(frame);
    btbh_gpu_custom_mesh_destroy(assets.cube);
    btbh_gpu_custom_mesh_destroy(assets.ground);
    btbh_gpu_window_destroy(assets.window);
}

/* ------------------------------------------------------------------------------------------------- main */

int main(int argc, char **argv) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    const char *folder = argc > 1 ? argv[1] : NULL;
    const char *mode = argc > 2 ? argv[2] : "all";
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR,
            shader_names[index], SMOKE_SHADER_EXTENSION);
        FILE *file = fopen(shader_paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return 77;
        }
        fclose(file);
    }
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    const BTBHGPUDeviceDescriptor device_descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        /* (The checks with the validation layers; the shots and the bench without.) */
        .debug_mode = folder == NULL ? 1u : 0u,
    };
    BTBHGPUDeviceReport device_report;
    memset(&device_report, 0, sizeof(device_report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&device_descriptor, &device_report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", device_report.message);
        return 77;
    }
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH effect volume smoke",
        .width = 320,
        .height = 180,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport window_report;
    memset(&window_report, 0, sizeof(window_report));
    Assets assets;
    memset(&assets, 0, sizeof(assets));
    assets.window = btbh_gpu_window_create(&descriptor, &window_report);
    CHECK(assets.window != NULL);
    CHECK(btbh_gpu_window_claim(device, assets.window, &window_report) == BTBH_GPU_OK);
    assets.cube = cube_mesh(assets.window);
    assets.ground = ground_mesh(assets.window);
    if (folder == NULL) {
        check_rules(&assets);
        check_frames(&assets);
        check_prewarm(&assets);
    } else {
        if (strcmp(mode, "shots") == 0 || strcmp(mode, "all") == 0) {
            shots(&assets, folder);
        }
        if (strcmp(mode, "bench") == 0 || strcmp(mode, "all") == 0) {
            bench(&assets, folder);
        }
    }
    btbh_gpu_custom_mesh_destroy(assets.cube);
    btbh_gpu_custom_mesh_destroy(assets.ground);
    btbh_gpu_window_destroy(assets.window);
    if (folder == NULL) {
        check_window(device);
        printf("btbh_gpu_effect_volume_smoke: %d checks passed\n", checks);
    }
    btbh_gpu_device_destroy(device);
    return 0;
}
