/* RFC 0034 phase 1 (0.40.0, for Be The Bullet Hell v2's kaiju picker): the geometry arenas reuse freed ranges, keep
 * emptied blocks down to a floor and make room ahead (btbh_gpu_window_geometry_reserve, _stats,
 * btbh_gpu_model_prepared_geometry_bytes); a texture update goes into the upload batch, never cycled
 * (btbh_gpu_texture_update_rgba8_ex with BTBH_GPU_TEXTURE_UPDATE_BATCHED); every texture create and update is a load
 * call of its own, with blocks_opened and SDL's allocations (BTBH_GPU_LOG_LOADS). Hidden windows, a debug device.
 * - Reuse: a shared mesh destroyed with no frame pending gives its range back at once; the next mesh of its size takes
 *   it (the same offset), no block is opened, and the stats say so; it draws byte for byte as a mesh with buffers of
 *   its own.
 * - The retire rule: a mesh destroyed while a scene is presented and its canvas not yet keeps its range out of use
 *   (retired) until that frame is submitted: a mesh made meanwhile goes elsewhere, and the pending frame, captured,
 *   shows the destroyed mesh byte for byte (an upload into its range would land before the frame's draws, as the
 *   upload batch is submitted first). After the canvas the range is free and the next mesh takes it.
 * - The floor and the reserve: an emptied block is kept by the default floor (one block); a reserve opens exactly the
 *   blocks its room needs (none when the room is there) and sets the floors; reserve(0, 0) releases every emptied
 *   block; refusals; above BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES an arena it is refused with nothing done, and when a
 *   block can't be made (a test hook fails the opens) the floors go back and the blocks it opened past them go.
 * - The trim past a kept block: with an emptied one-range block of 40 MiB and an emptied 32 MiB block, and an index
 *   floor of 36 MiB between them, the 40 MiB block stays for the floor and the 32 MiB one goes.
 * - A prepared model's bytes: for fixture models, the sums equal the stats' used bytes the create adds, the same once
 *   spent; destroying the model gives them back.
 * - The batched update: every mip level of a texture updated in the batch (whole, and a region) equals a fresh
 *   create's and a plain update's, sRGB and linear, square and not; it is counted as a batched texture upload (no
 *   command buffer of its own); refusals, a texture not RGBA8 or RGBA8 sRGB among them (an RGBA16F texture; the
 *   render target unless the swapchain's format is RGBA8).
 * - The load log: a texture create and a batched update are calls of their own with the sampler and the staging copy
 *   timed, the update counted; an update without the flag prints its line only (call=texture_stream, never summed); a
 *   model create on a fresh window counts the blocks it opened; with patches/sdl-vk-pipeline-cache.patch's memory
 *   counters (a build with BTBH_SDL_PATCH_PIPELINE_CACHE=ON) a texture over 64 MiB counts an allocation, and without
 *   them the calls say n/a; a call on another device's window says n/a (stand-in counters swapped in by a test hook);
 *   the renderer's own textures (a window's first scene's fallbacks) say origin=renderer, a host's origin=host.
 *
 * It needs a GPU and the production shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_present.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_stdinc.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMOKE_SKIP 77
#define TARGET_SIZE 128u
#define TEXELS (TARGET_SIZE * TARGET_SIZE)
#define FLOATS 24u
#define MIB (1024u * 1024u)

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
static char shader_paths[11][1100];
static char canvas_shader_paths[3][1100];

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUTexture *target;
    BTBHGPUCustomMesh *ground;
} SmokeWindow;

/* ------------------------------------------------------------------------------------------------- helpers */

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

static SmokeCamera look_at(const float eye[3], const float centre[3], float fov_y) {
    SmokeCamera camera;
    memset(&camera, 0, sizeof(camera));
    float forward[3] = { centre[0] - eye[0], centre[1] - eye[1], centre[2] - eye[2] };
    normalize3(forward);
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
    const float near_plane = 0.1f;
    const float far_plane = 60.0f;
    const float h = 1.0f / tanf(0.5f * fov_y);
    const float r = far_plane / (near_plane - far_plane);
    const float perspective[16] = {
        h, 0.0f, 0.0f, 0.0f,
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

/* Level `level` of a 2D texture, read back (malloc'd, w * h * 4 bytes). */
static uint8_t *read_level(BTBHGPUWindow *window, const BTBHGPUTexture *texture, uint32_t level, uint32_t *byte_count) {
    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t w = SDL_max(texture->width >> level, 1u);
    const uint32_t h = SDL_max(texture->height >> level, 1u);
    const uint32_t size = w * h * 4u;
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
    region.mip_level = level;
    region.w = w;
    region.h = h;
    region.d = 1u;
    SDL_GPUTextureTransferInfo destination;
    SDL_zero(destination);
    destination.transfer_buffer = transfer;
    destination.pixels_per_row = w;
    destination.rows_per_layer = h;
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
    *byte_count = size;
    return pixels;
}

static uint8_t *read_texture(BTBHGPUWindow *window, const BTBHGPUTexture *texture) {
    uint32_t bytes = 0u;
    return read_level(window, texture, 0u, &bytes);
}

/* ------------------------------------------------------------------------------------------------- meshes */

typedef struct MeshData {
    float vertices[72u * FLOATS];
    uint32_t indices[108];
    uint32_t vertex_count;
    uint32_t index_count;
} MeshData;

/* Appends an axis-aligned box (centre, half sizes): 24 vertices and 36 indices, tinted. */
static void add_box(MeshData *data, const float centre[3], const float half[3], const float tint[3]) {
    static const float faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 },
    };
    for (uint32_t face = 0u; face < 6u; ++face) {
        const float *n = faces[face];
        const float u[3] = { n[1], n[2], n[0] };
        float v[3];
        cross3(n, u, v);
        const uint32_t base = data->vertex_count;
        for (uint32_t corner = 0u; corner < 4u; ++corner) {
            const float su = (corner == 1u || corner == 2u) ? 1.0f : -1.0f;
            const float sv = corner >= 2u ? 1.0f : -1.0f;
            float *vertex = &data->vertices[(size_t)data->vertex_count * FLOATS];
            memset(vertex, 0, FLOATS * sizeof(float));
            for (int axis = 0; axis < 3; ++axis) {
                vertex[axis] = centre[axis] + half[axis] * (n[axis] + su * u[axis] + sv * v[axis]);
                vertex[3 + axis] = n[axis];
                vertex[8 + axis] = u[axis];
                vertex[12 + axis] = tint[axis];
            }
            vertex[6] = 0.5f * su + 0.5f;
            vertex[7] = 0.5f * sv + 0.5f;
            vertex[11] = 1.0f;
            vertex[15] = 1.0f;
            vertex[20] = 1.0f;
            data->vertex_count += 1u;
        }
        const uint32_t wound[6] = { base, base + 2u, base + 1u, base, base + 3u, base + 2u };
        memcpy(&data->indices[data->index_count], wound, sizeof(wound));
        data->index_count += 6u;
    }
}

/* Shapes: 0 and 1 one box each (the same counts, apart and tinted apart), 2 a flat slab (the ground). */
static MeshData shape(uint32_t which) {
    MeshData data;
    memset(&data, 0, sizeof(data));
    static const float red[3] = { 1.0f, 0.3f, 0.2f };
    static const float green[3] = { 0.3f, 1.0f, 0.4f };
    switch (which) {
        case 0: add_box(&data, (const float[3]){ -0.6f, 0.4f, 0.0f }, (const float[3]){ 0.4f, 0.4f, 0.4f }, red); break;
        case 1:
            add_box(&data, (const float[3]){ 0.7f, 0.3f, 0.2f }, (const float[3]){ 0.3f, 0.3f, 0.6f }, green);
            break;
        default:
            add_box(&data, (const float[3]){ 0.0f, 0.1f, 0.0f }, (const float[3]){ 0.9f, 0.1f, 0.9f }, green);
            break;
    }
    return data;
}

static uint32_t bytes_of(const MeshData *data) {
    return data->vertex_count * FLOATS * (uint32_t)sizeof(float);
}

static BTBHGPUCustomMesh *create_mesh(BTBHGPUWindow *window, const MeshData *data, bool shared) {
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create_ex(window, data->vertices, bytes_of(data),
        data->vertex_count, data->indices, data->index_count, shared ? BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS : 0u,
        &report);
    if (mesh == NULL) {
        fprintf(stderr, "custom mesh: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
}

/* ------------------------------------------------------------------------------------------------- scenes */

typedef struct Scene {
    SmokeCamera camera;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
    float instances[4][FLOATS];
    BTBHGPUSceneGeometryBatch batches[4];
    uint32_t batch_count;
} Scene;

static void instance_at(float out[FLOATS], float x, float y, float z, float sx, float sy, float sz) {
    memset(out, 0, FLOATS * sizeof(float));
    out[0] = sx;
    out[5] = sy;
    out[10] = sz;
    out[12] = x;
    out[13] = y;
    out[14] = z;
    out[15] = 1.0f;
    out[16] = out[17] = out[18] = out[19] = 1.0f;
}

static BTBHGPUSceneGeometryBatch base_batch(BTBHGPUCustomMesh *mesh, uint32_t instance) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = mesh;
    batch.material_slot = -1;
    batch.first_instance = instance;
    batch.instance_count = 1u;
    batch.albedo_red = batch.albedo_green = batch.albedo_blue = batch.albedo_alpha = 255u;
    batch.uv_scale_x = batch.uv_scale_y = 1.0f;
    batch.normal_scale = 1.0f;
    batch.roughness = 0.6f;
    batch.occlusion = 1.0f;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_BACK;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    return batch;
}

/* The ground and `mesh` (twice), lit by a sun, no shadow maps. */
static void build_scene(const SmokeWindow *smoke, BTBHGPUCustomMesh *mesh, Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    const float eye[3] = { 0.5f, 2.6f, 3.2f };
    const float centre[3] = { 0.0f, 0.3f, 0.0f };
    scene->camera = look_at(eye, centre, 0.9f);
    BTBHGPUSceneLighting *lighting = &scene->lighting;
    lighting->ambient_red = lighting->ambient_green = lighting->ambient_blue = 1.0f;
    lighting->ambient_energy = 0.35f;
    lighting->directional_x = -0.4f;
    lighting->directional_y = -1.0f;
    lighting->directional_z = -0.3f;
    lighting->directional_energy = 1.6f;
    lighting->directional_red = lighting->directional_green = lighting->directional_blue = 1.0f;
    lighting->spot_range = 8.0f;
    lighting->spot_falloff = 1.0f;
    lighting->spot_inner_cutoff = 1.0f;
    BTBHGPUScenePost *post = &scene->post;
    post->tonemap_white = 1.0f;
    post->exposure = 1.0f;
    post->contrast = 1.0f;
    post->saturation = 1.0f;
    post->blur_curve = 1.0f;
    post->tonemap_mode = BTBH_GPU_SCENE_TONEMAP_REINHARD;
    post->upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    instance_at(scene->instances[0], 0.0f, -0.05f, 0.0f, 3.0f, 0.1f, 3.0f);
    instance_at(scene->instances[1], 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f);
    instance_at(scene->instances[2], -0.4f, 0.0f, -1.2f, 0.6f, 0.6f, 0.6f);
    BTBHGPUSceneGeometryBatch ground = base_batch(smoke->ground, 0u);
    ground.albedo_red = 120u;
    ground.albedo_green = 120u;
    ground.albedo_blue = 110u;
    scene->batches[0] = ground;
    scene->batches[1] = base_batch(mesh, 1u);
    scene->batches[2] = base_batch(mesh, 2u);
    scene->batch_count = 3u;
}

/* `mesh` drawn into the target and read back. */
static uint8_t *render(SmokeWindow *smoke, BTBHGPUCustomMesh *mesh) {
    Scene scene;
    build_scene(smoke, mesh, &scene);
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_render_to_target(
        smoke->window, smoke->target,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, TARGET_SIZE, TARGET_SIZE,
        scene.camera.view_projection, scene.camera.right, scene.camera.up, scene.camera.position,
        &scene.lighting, &scene.post, &scene.instances[0][0], 3u, 3u,
        scene.batches, NULL, NULL, scene.batch_count,
        20u, 24u, 30u, 255u, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "render: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    return read_texture(smoke->window, smoke->target);
}

static void present_scene(SmokeWindow *smoke, BTBHGPUCustomMesh *mesh) {
    Scene scene;
    build_scene(smoke, mesh, &scene);
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = smoke_present_instances(smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, 160u, 90u,
        scene.camera.view_projection, scene.camera.right, scene.camera.up, scene.camera.position,
        &scene.lighting, &scene.post, &scene.instances[0][0], 3u, 3u, scene.batches, scene.batch_count,
        20u, 24u, 30u, 255u, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "present: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
}

/* The presented scene, captured and read back; the frame still waits for the canvas. */
static uint8_t *capture_frame(SmokeWindow *smoke, uint32_t *byte_count) {
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *capture = btbh_gpu_window_capture_pending_scene_texture(smoke->window, &report);
    if (capture == NULL) {
        fprintf(stderr, "capture: %s\n", report.message);
    }
    assert(capture != NULL);
    uint8_t *pixels = read_level(smoke->window, capture, 0u, byte_count);
    btbh_gpu_texture_destroy(capture);
    return pixels;
}

/* The canvas submits the frame. */
static void finish_frame(SmokeWindow *smoke) {
    BTBHGPUCanvasPass pass;
    memset(&pass, 0, sizeof(pass));
    BTBHGPUCanvasReport canvas_report;
    memset(&canvas_report, 0, sizeof(canvas_report));
    const BTBHGPUResult canvas = btbh_gpu_window_canvas_present(smoke->window, canvas_shader_paths[0],
        canvas_shader_paths[1], canvas_shader_paths[2], SMOKE_SHADER_FORMAT, NULL, 0u, NULL, 0u, &pass, 1u,
        &canvas_report);
    if (canvas != BTBH_GPU_OK) {
        fprintf(stderr, "canvas: %s\n", canvas_report.message);
    }
    assert(canvas == BTBH_GPU_OK);
}

static void expect(bool condition, const char *what) {
    printf("%-96s %s\n", what, condition ? "yes" : "NO");
    assert(condition);
}

static void expect_same(const uint8_t *a, const uint8_t *b, size_t bytes, const char *what) {
    const bool same = memcmp(a, b, bytes) == 0;
    printf("%-96s %s\n", what, same ? "same bytes" : "DIFFERENT");
    assert(same);
}

/* `mesh` drawn as a mesh with buffers of its own made with `data`. */
static void expect_draws(SmokeWindow *smoke, BTBHGPUCustomMesh *mesh, const MeshData *data, const char *what) {
    uint8_t *pixels = render(smoke, mesh);
    BTBHGPUCustomMesh *fresh = create_mesh(smoke->window, data, false);
    uint8_t *expected = render(smoke, fresh);
    btbh_gpu_custom_mesh_destroy(fresh);
    expect_same(pixels, expected, (size_t)TEXELS * 4u, what);
    free(expected);
    free(pixels);
}

static BTBHGPUGeometryStats stats_of(BTBHGPUWindow *window) {
    BTBHGPUGeometryStats stats;
    memset(&stats, 0xab, sizeof(stats));
    assert(btbh_gpu_window_geometry_stats(window, &stats) == BTBH_GPU_OK);
    for (uint32_t index = 0u; index < 8u; ++index) {
        assert(stats.reserved[index] == 0u);
    }
    assert(stats.vertex_used_bytes + stats.vertex_free_bytes + stats.vertex_retired_bytes ==
        stats.vertex_capacity_bytes);
    assert(stats.index_used_bytes + stats.index_free_bytes + stats.index_retired_bytes == stats.index_capacity_bytes);
    assert(stats.vertex_largest_free_bytes <= stats.vertex_free_bytes);
    assert(stats.index_largest_free_bytes <= stats.index_free_bytes);
    return stats;
}

static void open_smoke(BTBHGPUDevice *device, SmokeWindow *smoke) {
    memset(smoke, 0, sizeof(*smoke));
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH geometry reuse smoke",
        .width = 320,
        .height = 180,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport window_report;
    memset(&window_report, 0, sizeof(window_report));
    smoke->window = btbh_gpu_window_create(&descriptor, &window_report);
    assert(smoke->window != NULL);
    assert(btbh_gpu_window_claim(device, smoke->window, &window_report) == BTBH_GPU_OK);
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    smoke->target = btbh_gpu_window_render_target_create(smoke->window, TARGET_SIZE, TARGET_SIZE,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke->target != NULL);
    /* (The ground has buffers of its own: the arenas start empty.) */
    MeshData slab = shape(2u);
    smoke->ground = create_mesh(smoke->window, &slab, false);
}

static void close_smoke(SmokeWindow *smoke) {
    btbh_gpu_custom_mesh_destroy(smoke->ground);
    btbh_gpu_texture_destroy(smoke->target);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

/* ------------------------------------------------------------------------------------------------- checks */

static void check_reuse(BTBHGPUDevice *device) {
    puts("-- reuse (no frame pending)");
    SmokeWindow smoke;
    open_smoke(device, &smoke);
    const BTBHGPUGeometryStats empty = stats_of(smoke.window);
    expect(empty.vertex_blocks == 0u && empty.index_blocks == 0u && empty.vertex_blocks_opened == 0u,
        "a new window has no block");
    expect(empty.vertex_floor_bytes == 64u * MIB && empty.index_floor_bytes == 32u * MIB,
        "its floors are one block (64 MiB of vertices, 32 MiB of indices)");
    const MeshData first = shape(0u);
    const MeshData second = shape(1u);
    const uint32_t vertex_bytes = bytes_of(&first);
    const uint32_t index_bytes = first.index_count * 4u;
    BTBHGPUCustomMesh *d = create_mesh(smoke.window, &first, true);
    BTBHGPUCustomMesh *f = create_mesh(smoke.window, &second, true);
    const uint32_t d_offset = d->vertex_range_offset;
    const uint32_t d_index_offset = d->index_range_offset;
    const BTBHGPUGeometryStats placed = stats_of(smoke.window);
    expect(placed.vertex_blocks_opened == 1u && placed.index_blocks_opened == 1u, "two meshes open one block of each");
    expect(placed.vertex_used_bytes == 2u * vertex_bytes && placed.index_used_bytes == 2u * index_bytes,
        "the stats' used bytes are the two meshes' ranges");
    btbh_gpu_custom_mesh_destroy(d);
    const BTBHGPUGeometryStats freed = stats_of(smoke.window);
    expect(freed.vertex_used_bytes == vertex_bytes && freed.vertex_retired_bytes == 0u &&
        freed.vertex_free_bytes == placed.vertex_free_bytes + vertex_bytes,
        "a mesh destroyed with no frame pending is free at once (not retired)");
    BTBHGPUCustomMesh *e = create_mesh(smoke.window, &second, true);
    expect(e->vertex_range_offset == d_offset && e->index_range_offset == d_index_offset,
        "the next mesh of its size takes its range (the same offsets)");
    const BTBHGPUGeometryStats reused = stats_of(smoke.window);
    expect(reused.vertex_blocks_opened == 1u && reused.index_blocks_opened == 1u && reused.vertex_blocks == 1u,
        "no block opened for it, and the stats say so");
    expect(reused.vertex_used_bytes == placed.vertex_used_bytes &&
        reused.vertex_free_bytes == placed.vertex_free_bytes, "the stats' bytes are as before the destroy");
    expect_draws(&smoke, e, &second, "the mesh in the reused range draws as one with buffers of its own");
    expect_draws(&smoke, f, &second, "its neighbour still draws as before");
    /* Neighbours merge: two freed neighbours take a range of their sizes summed. */
    btbh_gpu_custom_mesh_destroy(e);
    btbh_gpu_custom_mesh_destroy(f);
    const BTBHGPUGeometryStats merged = stats_of(smoke.window);
    expect(merged.vertex_used_bytes == 0u && merged.vertex_largest_free_bytes == 64u * MIB &&
        merged.vertex_blocks == 1u, "freed neighbours merge back into one run; the emptied block is kept (floor)");
    close_smoke(&smoke);
}

static void check_retire(BTBHGPUDevice *device) {
    puts("-- the retire rule (a frame pending)");
    SmokeWindow smoke;
    open_smoke(device, &smoke);
    const MeshData first = shape(0u);
    const MeshData second = shape(1u);
    const uint32_t vertex_bytes = bytes_of(&first);
    BTBHGPUCustomMesh *a = create_mesh(smoke.window, &first, true);
    BTBHGPUCustomMesh *g = create_mesh(smoke.window, &second, true);
    const uint32_t a_offset = a->vertex_range_offset;
    const uint32_t a_index_offset = a->index_range_offset;
    /* The reference: a mesh with buffers of its own presented with `first`. */
    BTBHGPUCustomMesh *own = create_mesh(smoke.window, &first, false);
    present_scene(&smoke, own);
    uint32_t reference_bytes = 0u;
    uint8_t *reference = capture_frame(&smoke, &reference_bytes);
    finish_frame(&smoke);
    btbh_gpu_custom_mesh_destroy(own);

    present_scene(&smoke, a);
    assert(smoke.window->pending_command != NULL);
    btbh_gpu_custom_mesh_destroy(a);
    const BTBHGPUGeometryStats retired = stats_of(smoke.window);
    expect(retired.vertex_retired_bytes == vertex_bytes && retired.index_retired_bytes == first.index_count * 4u,
        "a mesh destroyed while a frame is pending is retired, not free");
    BTBHGPUCustomMesh *b = create_mesh(smoke.window, &second, true);
    expect(b->vertex_range_offset != a_offset && b->index_range_offset != a_index_offset,
        "a mesh of its size made meanwhile goes elsewhere");
    expect(stats_of(smoke.window).vertex_blocks_opened == 1u, "(into the block's free room: no block opened)");
    uint32_t frame_bytes = 0u;
    uint8_t *frame = capture_frame(&smoke, &frame_bytes);
    assert(frame_bytes == reference_bytes);
    expect_same(frame, reference, frame_bytes,
        "the pending frame, submitted after the new mesh's upload, still shows the destroyed mesh");
    finish_frame(&smoke);
    free(frame);
    free(reference);
    const BTBHGPUGeometryStats settled = stats_of(smoke.window);
    expect(settled.vertex_retired_bytes == 0u && settled.index_retired_bytes == 0u,
        "after the canvas submits the frame, nothing is retired");
    BTBHGPUCustomMesh *c = create_mesh(smoke.window, &first, true);
    expect(c->vertex_range_offset == a_offset && c->index_range_offset == a_index_offset,
        "the next mesh of its size takes the destroyed mesh's range");
    expect_draws(&smoke, c, &first, "it draws as a mesh with buffers of its own");
    expect_draws(&smoke, b, &second, "the mesh made while the frame was pending draws as one of its own");
    expect(stats_of(smoke.window).vertex_blocks_opened == 1u, "one vertex block opened in all");
    btbh_gpu_custom_mesh_destroy(c);
    btbh_gpu_custom_mesh_destroy(b);
    btbh_gpu_custom_mesh_destroy(g);
    close_smoke(&smoke);
}

static void check_floor_and_reserve(BTBHGPUDevice *device) {
    puts("-- the floor and the reserve");
    SmokeWindow smoke;
    open_smoke(device, &smoke);
    BTBHGPUGeometryStats out;
    expect(btbh_gpu_window_geometry_reserve(NULL, 1u, 1u, &out) == BTBH_GPU_INVALID_ARGUMENT &&
        btbh_gpu_window_geometry_stats(NULL, &out) == BTBH_GPU_INVALID_ARGUMENT &&
        btbh_gpu_window_geometry_stats(smoke.window, NULL) == BTBH_GPU_INVALID_ARGUMENT,
        "the refusals (NULL window or stats)");
    const MeshData first = shape(0u);
    BTBHGPUCustomMesh *m = create_mesh(smoke.window, &first, true);
    btbh_gpu_custom_mesh_destroy(m);
    BTBHGPUGeometryStats stats = stats_of(smoke.window);
    expect(stats.vertex_blocks == 1u && stats.index_blocks == 1u && stats.vertex_blocks_released == 0u &&
        stats.vertex_free_bytes == 64u * MIB, "the default floor keeps the emptied block of each arena");
    /* 64 MiB of vertices and 32 MiB of indices are free: 100 and 40 MiB need one more block of each. */
    assert(btbh_gpu_window_geometry_reserve(smoke.window, 100u * MIB, 40u * MIB, &stats) == BTBH_GPU_OK);
    expect(stats.vertex_blocks_opened == 2u && stats.index_blocks_opened == 2u && stats.vertex_blocks == 2u &&
        stats.index_blocks == 2u, "a reserve of 100 and 40 MiB opens exactly one more block of each");
    expect(stats.vertex_free_bytes >= 100u * MIB && stats.index_free_bytes >= 40u * MIB &&
        stats.vertex_floor_bytes == 100u * MIB && stats.index_floor_bytes == 40u * MIB,
        "the room is there and the floors are the reserve's");
    assert(btbh_gpu_window_geometry_reserve(smoke.window, 100u * MIB, 40u * MIB, &stats) == BTBH_GPU_OK);
    expect(stats.vertex_blocks_opened == 2u && stats.index_blocks_opened == 2u,
        "the same reserve again opens nothing");
    assert(btbh_gpu_window_geometry_reserve(smoke.window, 150u * MIB, 0u, &stats) == BTBH_GPU_OK);
    expect(stats.vertex_blocks_opened == 3u && stats.vertex_blocks == 3u && stats.index_blocks == 0u &&
        stats.index_blocks_released == 2u, "150 MiB opens one vertex block more; an index floor of 0 releases both");
    /* A mesh placed and destroyed: the floor keeps the three blocks (150 MiB needs them). */
    m = create_mesh(smoke.window, &first, true);
    btbh_gpu_custom_mesh_destroy(m);
    stats = stats_of(smoke.window);
    expect(stats.vertex_blocks == 3u && stats.vertex_blocks_released == 0u, "an emptied block is kept for the floor");
    assert(btbh_gpu_window_geometry_reserve(smoke.window, 0u, 0u, &stats) == BTBH_GPU_OK);
    expect(stats.vertex_blocks == 0u && stats.vertex_blocks_released == 3u && stats.vertex_floor_bytes == 0u,
        "reserve(0, 0) releases every emptied block");
    m = create_mesh(smoke.window, &first, true);
    btbh_gpu_custom_mesh_destroy(m);
    stats = stats_of(smoke.window);
    expect(stats.vertex_blocks == 0u && stats.vertex_blocks_opened == 4u && stats.vertex_blocks_released == 4u,
        "with a floor of 0 a block goes with its last range");

    /* (Since 0.40.0's review) The cap: above BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES (2 GiB) an arena, nothing is done. */
    assert(btbh_gpu_window_geometry_reserve(smoke.window, 64u * MIB, 32u * MIB, &stats) == BTBH_GPU_OK);
    const BTBHGPUGeometryStats capped = stats_of(smoke.window);
    (void)SDL_ClearError();
    expect(btbh_gpu_window_geometry_reserve(smoke.window, BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES + 1u, 0u, &out) ==
            BTBH_GPU_INVALID_ARGUMENT &&
        btbh_gpu_window_geometry_reserve(smoke.window, 0u, BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES + 1u, &out) ==
            BTBH_GPU_INVALID_ARGUMENT &&
        btbh_gpu_window_geometry_reserve(smoke.window, UINT64_MAX, UINT64_MAX, &out) == BTBH_GPU_INVALID_ARGUMENT &&
        strstr(SDL_GetError(), "BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES") != NULL,
        "a reserve above 2 GiB an arena (a negative size cast included) is refused, and SDL's error says why");
    stats = stats_of(smoke.window);
    expect(stats.vertex_blocks_opened == capped.vertex_blocks_opened &&
        stats.index_blocks_opened == capped.index_blocks_opened && stats.vertex_floor_bytes == 64u * MIB &&
        stats.index_floor_bytes == 32u * MIB, "  no block opened, the floors as they were");
    /* A block that can't be made (the hook fails every open after the first): the floors go back, and the emptied
       blocks past them go, so the arena is back to one block (the floor of 64 MiB needs one). */
    btbh_gpu_geometry_test_fail_opens_after(1u);
    const BTBHGPUResult failed = btbh_gpu_window_geometry_reserve(smoke.window, 192u * MIB, 96u * MIB, &out);
    btbh_gpu_geometry_test_fail_opens_after(UINT32_MAX);
    expect(failed == BTBH_GPU_DEVICE_FAILURE, "a reserve whose second block can't be made reports the failure");
    expect(out.vertex_floor_bytes == 64u * MIB && out.index_floor_bytes == 32u * MIB,
        "  the floors are as before the call (not 192 and 96 MiB)");
    expect(out.vertex_blocks == 1u && out.vertex_blocks_opened == capped.vertex_blocks_opened + 1u &&
        out.vertex_blocks_released == capped.vertex_blocks_released + 1u && out.index_blocks == 1u &&
        out.index_blocks_opened == capped.index_blocks_opened,
        "  one block opened and one released: back to one block; the index arena untouched");
    /* At the cap the reserve is taken (its first block fails here: a failure, not a refusal). */
    btbh_gpu_geometry_test_fail_opens_after(0u);
    const BTBHGPUResult at_cap = btbh_gpu_window_geometry_reserve(smoke.window, BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES,
        BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES, &out);
    btbh_gpu_geometry_test_fail_opens_after(UINT32_MAX);
    expect(at_cap == BTBH_GPU_DEVICE_FAILURE && out.vertex_floor_bytes == 64u * MIB && out.vertex_blocks == 1u,
        "a reserve of exactly 2 GiB is taken (not refused)");
    close_smoke(&smoke);
}

/* (Since 0.40.0's review) The trim goes past an emptied block the floor needs: an emptied one-range block of 40 MiB of
   indices and an emptied 32 MiB index block, the index floor 36 MiB. Until then the trim stopped at the largest. */
static void check_trim_past_kept(BTBHGPUDevice *device) {
    puts("-- the trim past a block the floor keeps");
    SmokeWindow smoke;
    open_smoke(device, &smoke);
    const MeshData box = shape(0u);
    /* 40 MiB of indices (all 0): a range past the 32 MiB blocks, in a block of its own size. */
    const uint32_t large_count = 10u * MIB;
    uint32_t *zeros = calloc(large_count, sizeof(uint32_t));
    assert(zeros != NULL);
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *large = btbh_gpu_window_custom_mesh_create_ex(smoke.window, box.vertices, bytes_of(&box),
        box.vertex_count, zeros, large_count, BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS, &report);
    free(zeros);
    assert(large != NULL);
    const BTBHGPUGeometryStats one = stats_of(smoke.window);
    expect(one.index_blocks == 1u && one.index_capacity_bytes == 40u * MIB,
        "a mesh of 40 MiB of indices opens an index block of its own size");
    BTBHGPUCustomMesh *small = create_mesh(smoke.window, &box, true);
    const BTBHGPUGeometryStats two = stats_of(smoke.window);
    expect(two.index_blocks == 2u && two.index_capacity_bytes == 72u * MIB, "a small mesh opens a 32 MiB block beside it");
    btbh_gpu_custom_mesh_destroy(small);
    /* The large mesh destroyed while a frame is pending is retired, so the floor is set before its block empties. */
    BTBHGPUCustomMesh *own = create_mesh(smoke.window, &box, false);
    present_scene(&smoke, own);
    assert(smoke.window->pending_command != NULL);
    btbh_gpu_custom_mesh_destroy(large);
    BTBHGPUGeometryStats out;
    assert(btbh_gpu_window_geometry_reserve(smoke.window, two.vertex_floor_bytes, 36u * MIB, &out) == BTBH_GPU_OK);
    expect(out.index_blocks == 2u && out.index_blocks_opened == two.index_blocks_opened &&
        out.index_retired_bytes == 40u * MIB && out.index_floor_bytes == 36u * MIB,
        "an index floor of 36 MiB, the 40 MiB range retired: nothing opened or released");
    finish_frame(&smoke);
    btbh_gpu_custom_mesh_destroy(own);
    const BTBHGPUGeometryStats trimmed = stats_of(smoke.window);
    expect(trimmed.index_retired_bytes == 0u && trimmed.index_blocks == 1u &&
        trimmed.index_capacity_bytes == 40u * MIB && trimmed.index_blocks_released == two.index_blocks_released + 1u,
        "both emptied: the 40 MiB block stays for the floor (32 MiB left without it), the 32 MiB one goes (40 left)");
    close_smoke(&smoke);
}

static void check_prepared_bytes(BTBHGPUDevice *device) {
    puts("-- a prepared model's bytes");
    SmokeWindow smoke;
    open_smoke(device, &smoke);
    static const char *const fixtures[] = {
        "flat-cube.gltf", "flat-cube-unindexed.gltf", "flat-cube-skinned.gltf", "layered-rig.gltf",
        "skinned-two-part.gltf", "sparse-attributes-and-indices.gltf",
    };
    for (size_t index = 0u; index < sizeof(fixtures) / sizeof(fixtures[0]); ++index) {
        char path[1100];
        (void)snprintf(path, sizeof(path), "%s/%s", BTBH_GPU_SMOKE_FIXTURE_DIR, fixtures[index]);
        BTBHGPUModelReport report;
        memset(&report, 0, sizeof(report));
        BTBHGPUModelPrepared *prepared =
            btbh_gpu_model_prepare(path, BTBH_GPU_MODEL_IMPORT_IGNORE_MATERIAL_TEXTURES, &report);
        if (prepared == NULL) {
            fprintf(stderr, "%s: %s\n", fixtures[index], report.message);
        }
        assert(prepared != NULL);
        uint64_t vertex_bytes = 0u;
        uint64_t index_bytes = 0u;
        uint64_t largest = 0u;
        assert(btbh_gpu_model_prepared_geometry_bytes(prepared, &vertex_bytes, &index_bytes, &largest) == BTBH_GPU_OK);
        assert(btbh_gpu_model_prepared_geometry_bytes(prepared, NULL, NULL, NULL) == BTBH_GPU_OK);
        const BTBHGPUGeometryStats before = stats_of(smoke.window);
        memset(&report, 0, sizeof(report));
        BTBHGPUModel *model = btbh_gpu_window_model_create_prepared(smoke.window, prepared, &report);
        assert(model != NULL);
        const BTBHGPUGeometryStats after = stats_of(smoke.window);
        char what[200];
        (void)snprintf(what, sizeof(what), "%s: %llu + %llu bytes (largest range %llu) are what the create places",
            fixtures[index], (unsigned long long)vertex_bytes, (unsigned long long)index_bytes,
            (unsigned long long)largest);
        expect(after.vertex_used_bytes - before.vertex_used_bytes == vertex_bytes &&
            after.index_used_bytes - before.index_used_bytes == index_bytes && largest > 0u &&
            largest <= SDL_max(vertex_bytes, index_bytes), what);
        uint64_t spent_vertex = 0u;
        uint64_t spent_index = 0u;
        uint64_t spent_largest = 0u;
        assert(btbh_gpu_model_prepared_geometry_bytes(prepared, &spent_vertex, &spent_index, &spent_largest) ==
            BTBH_GPU_OK);
        expect(spent_vertex == vertex_bytes && spent_index == index_bytes && spent_largest == largest,
            "  the same once the prepared model is spent");
        btbh_gpu_model_destroy(model);
        btbh_gpu_model_prepared_destroy(prepared);
        expect(stats_of(smoke.window).vertex_used_bytes == before.vertex_used_bytes,
            "  destroying the model gives its bytes back");
    }
    expect(btbh_gpu_model_prepared_geometry_bytes(NULL, NULL, NULL, NULL) == BTBH_GPU_INVALID_ARGUMENT,
        "a NULL prepared model is refused");
    close_smoke(&smoke);
}

/* A texture's pixels: a pattern that differs between `seed`s and has detail at every scale (so every mip differs). */
static uint8_t *pattern(uint32_t width, uint32_t height, uint32_t seed) {
    uint8_t *pixels = malloc((size_t)width * height * 4u);
    assert(pixels != NULL);
    uint32_t state = 0x9e3779b9u ^ (seed * 0x85ebca6bu);
    for (uint32_t y = 0u; y < height; ++y) {
        for (uint32_t x = 0u; x < width; ++x) {
            state = state * 1664525u + 1013904223u;
            uint8_t *texel = pixels + ((size_t)y * width + x) * 4u;
            texel[0] = (uint8_t)((x * 7u + seed * 40u) ^ (state >> 24));
            texel[1] = (uint8_t)((y * 5u + seed * 90u) & 0xffu);
            texel[2] = (uint8_t)(((x / 16u + y / 16u + seed) & 1u) != 0u ? 220u : 30u);
            texel[3] = (uint8_t)(128u + ((x ^ y) & 127u));
        }
    }
    return pixels;
}

static BTBHGPUTexture *make_texture(BTBHGPUWindow *window, const uint8_t *pixels, uint32_t width, uint32_t height,
    BTBHGPUTextureColorSpace color_space) {
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, width, height, 1u,
        BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT, color_space, &report);
    if (texture == NULL) {
        fprintf(stderr, "texture: %s\n", report.message);
    }
    assert(texture != NULL);
    return texture;
}

static bool same_levels(BTBHGPUWindow *window, const BTBHGPUTexture *a, const BTBHGPUTexture *b) {
    assert(a->mip_count == b->mip_count && a->width == b->width && a->height == b->height);
    bool same = true;
    for (uint32_t level = 0u; level < a->mip_count; ++level) {
        uint32_t a_bytes = 0u;
        uint32_t b_bytes = 0u;
        uint8_t *a_texels = read_level(window, a, level, &a_bytes);
        uint8_t *b_texels = read_level(window, b, level, &b_bytes);
        if (a_bytes != b_bytes || memcmp(a_texels, b_texels, a_bytes) != 0) {
            fprintf(stderr, "level %u differs\n", level);
            same = false;
        }
        free(a_texels);
        free(b_texels);
    }
    return same;
}

static void check_batched_update(BTBHGPUDevice *device) {
    puts("-- the batched texture update");
    SmokeWindow smoke;
    open_smoke(device, &smoke);
    static const struct { uint32_t width, height; BTBHGPUTextureColorSpace space; const char *name; } cases[] = {
        { 1024u, 1024u, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB, "1024x1024 sRGB (v2's maps)" },
        { 1024u, 1024u, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, "1024x1024 linear" },
        { 256u, 64u, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB, "256x64 sRGB" },
    };
    for (size_t index = 0u; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        const uint32_t width = cases[index].width;
        const uint32_t height = cases[index].height;
        uint8_t *old_pixels = pattern(width, height, 1u);
        uint8_t *new_pixels = pattern(width, height, 2u);
        BTBHGPUTexture *recycled = make_texture(smoke.window, old_pixels, width, height, cases[index].space);
        BTBHGPUTexture *plain = make_texture(smoke.window, old_pixels, width, height, cases[index].space);
        BTBHGPUTexture *fresh = make_texture(smoke.window, new_pixels, width, height, cases[index].space);
        BTBHGPUUploadStats before;
        btbh_gpu_upload_stats(&before);
        assert(btbh_gpu_texture_update_rgba8_ex(recycled, new_pixels, 0u, 0u, width, height,
            BTBH_GPU_TEXTURE_UPDATE_BATCHED) == BTBH_GPU_OK);
        BTBHGPUUploadStats after;
        btbh_gpu_upload_stats(&after);
        char what[200];
        (void)snprintf(what, sizeof(what), "%s: the update is a texture upload in the batch (no command buffer of its "
            "own)", cases[index].name);
        expect(after.uploads[BTBH_GPU_UPLOAD_KIND_TEXTURE] == before.uploads[BTBH_GPU_UPLOAD_KIND_TEXTURE] + 1u &&
            after.own_submits[BTBH_GPU_UPLOAD_KIND_TEXTURE] == before.own_submits[BTBH_GPU_UPLOAD_KIND_TEXTURE] &&
            after.own_submits[BTBH_GPU_UPLOAD_KIND_OTHER] == before.own_submits[BTBH_GPU_UPLOAD_KIND_OTHER], what);
        assert(btbh_gpu_texture_update_rgba8(plain, new_pixels, 0u, 0u, width, height) == BTBH_GPU_OK);
        (void)snprintf(what, sizeof(what), "%s: every level (%u) as a fresh create's", cases[index].name,
            recycled->mip_count);
        expect(same_levels(smoke.window, recycled, fresh), what);
        (void)snprintf(what, sizeof(what), "%s: every level as a plain update's", cases[index].name);
        expect(same_levels(smoke.window, recycled, plain), what);
        /* A region, batched and plain, on both. */
        const uint32_t rx = width / 8u;
        const uint32_t ry = height / 4u;
        const uint32_t rw = width / 2u;
        const uint32_t rh = height / 4u;
        uint8_t *region = pattern(rw, rh, 3u);
        assert(btbh_gpu_texture_update_rgba8_ex(recycled, region, rx, ry, rw, rh, BTBH_GPU_TEXTURE_UPDATE_BATCHED) ==
            BTBH_GPU_OK);
        assert(btbh_gpu_texture_update_rgba8_ex(plain, region, rx, ry, rw, rh, 0u) == BTBH_GPU_OK);
        (void)snprintf(what, sizeof(what), "%s: a region updated in the batch, every level as a plain update's",
            cases[index].name);
        expect(same_levels(smoke.window, recycled, plain), what);
        free(region);
        btbh_gpu_texture_destroy(fresh);
        btbh_gpu_texture_destroy(plain);
        btbh_gpu_texture_destroy(recycled);
        free(new_pixels);
        free(old_pixels);
    }
    uint8_t texel[4] = { 1u, 2u, 3u, 4u };
    BTBHGPUTexture *small = make_texture(smoke.window, texel, 1u, 1u, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    expect(btbh_gpu_texture_update_rgba8_ex(small, texel, 0u, 0u, 1u, 1u, 2u) == BTBH_GPU_INVALID_ARGUMENT &&
        btbh_gpu_texture_update_rgba8_ex(NULL, texel, 0u, 0u, 1u, 1u, BTBH_GPU_TEXTURE_UPDATE_BATCHED) ==
            BTBH_GPU_INVALID_ARGUMENT &&
        btbh_gpu_texture_update_rgba8_ex(small, texel, 1u, 0u, 1u, 1u, BTBH_GPU_TEXTURE_UPDATE_BATCHED) ==
            BTBH_GPU_INVALID_ARGUMENT, "the refusals (an unknown flag, no texture, a region outside it)");
    btbh_gpu_texture_destroy(small);
    /* (Since 0.40.0's review) Only an RGBA8 or RGBA8 sRGB texture takes RGBA8 pixels: an RGBA16F texture is refused,
       and the render target (the swapchain's format) unless that is RGBA8. */
    BTBHGPUTextureReport empty_report;
    memset(&empty_report, 0, sizeof(empty_report));
    BTBHGPUTexture *wide = btbh_gpu_window_texture_create_empty(smoke.window, 4u, 4u,
        SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, &empty_report);
    assert(wide != NULL);
    uint8_t texels[4u * 4u * 4u];
    memset(texels, 0x7f, sizeof(texels));
    expect(btbh_gpu_texture_update_rgba8(wide, texels, 0u, 0u, 4u, 4u) == BTBH_GPU_INVALID_ARGUMENT &&
        btbh_gpu_texture_update_rgba8_ex(wide, texels, 0u, 0u, 4u, 4u, BTBH_GPU_TEXTURE_UPDATE_BATCHED) ==
            BTBH_GPU_INVALID_ARGUMENT, "an RGBA16F texture is refused, batched or not (it isn't RGBA8)");
    btbh_gpu_texture_destroy(wide);
    const bool target_rgba8 = smoke.target->format == SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM ||
        smoke.target->format == SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB;
    const BTBHGPUResult target_result = btbh_gpu_texture_update_rgba8(smoke.target, texels, 0u, 0u, 4u, 4u);
    char what[200];
    (void)snprintf(what, sizeof(what), "the render target (SDL format %d) is %s", (int)smoke.target->format,
        target_rgba8 ? "RGBA8: updated" : "not RGBA8: refused");
    expect(target_rgba8 ? target_result == BTBH_GPU_OK : target_result == BTBH_GPU_INVALID_ARGUMENT, what);
    close_smoke(&smoke);
}

static void check_load_log(BTBHGPUDevice *device) {
    puts("-- the load log");
    SmokeWindow smoke;
    open_smoke(device, &smoke);
    btbh_gpu_load_log_test_set_level(2u);
    /* (Since 0.40.0's review) Whose texture a line is: the renderer's own (the scene's fallback textures, made at the
       window's first scene) say origin=renderer; a host's say origin=host. */
    char line[4096];
    const MeshData box = shape(0u);
    BTBHGPUCustomMesh *drawn = create_mesh(smoke.window, &box, false);
    free(render(&smoke, drawn));
    btbh_gpu_custom_mesh_destroy(drawn);
    btbh_gpu_load_test_last_line(line, sizeof(line));
    expect(strstr(line, "call=texture ok ") != NULL && strstr(line, " origin=renderer\n") != NULL,
        "the window's first scene makes its fallback textures: their lines say origin=renderer");
    BTBHGPULoadScope before;
    uint32_t calls_before = 0u;
    btbh_gpu_load_times_totals(&before, &calls_before, NULL, NULL);
    uint8_t *pixels = pattern(256u, 256u, 4u);
    BTBHGPUTexture *texture = make_texture(smoke.window, pixels, 256u, 256u, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB);
    btbh_gpu_load_test_last_line(line, sizeof(line));
    expect(strstr(line, "call=texture ok ") != NULL && strstr(line, " origin=host\n") != NULL,
        "a host's texture's line says origin=host (the last field)");
    assert(btbh_gpu_texture_update_rgba8_ex(texture, pixels, 0u, 0u, 256u, 256u, BTBH_GPU_TEXTURE_UPDATE_BATCHED) ==
        BTBH_GPU_OK);
    BTBHGPULoadScope after;
    uint32_t calls_after = 0u;
    btbh_gpu_load_times_totals(&after, &calls_after, NULL, NULL);
    expect(calls_after == calls_before + 2u, "a texture made from pixels and an update are two load calls");
    expect(after.count[BTBH_GPU_LOAD_STEP_TEXTURE_CREATE] == before.count[BTBH_GPU_LOAD_STEP_TEXTURE_CREATE] + 1u &&
        after.count[BTBH_GPU_LOAD_STEP_SAMPLER_CREATE] == before.count[BTBH_GPU_LOAD_STEP_SAMPLER_CREATE] + 1u &&
        after.count[BTBH_GPU_LOAD_STEP_STAGING_COPY] == before.count[BTBH_GPU_LOAD_STEP_STAGING_COPY] + 2u &&
        after.count[BTBH_GPU_LOAD_STEP_MIPS] == before.count[BTBH_GPU_LOAD_STEP_MIPS] + 2u &&
        after.texture_updates == before.texture_updates + 1u,
        "their steps: the texture and its sampler once, the staging copy and the mips twice, one update");
    /* An update without the flag (a host's streamed texture) prints its line at level 2 only, never summed. */
    btbh_gpu_load_times_totals(&before, &calls_before, NULL, NULL);
    assert(btbh_gpu_texture_update_rgba8(texture, pixels, 0u, 0u, 256u, 256u) == BTBH_GPU_OK);
    btbh_gpu_load_times_totals(&after, &calls_after, NULL, NULL);
    expect(calls_after == calls_before && after.texture_updates == before.texture_updates &&
        after.count[BTBH_GPU_LOAD_STEP_STAGING_COPY] == before.count[BTBH_GPU_LOAD_STEP_STAGING_COPY],
        "a streamed update (no flag) prints its line but isn't summed");
    btbh_gpu_texture_destroy(texture);
    free(pixels);

    char path[1100];
    (void)snprintf(path, sizeof(path), "%s/%s", BTBH_GPU_SMOKE_FIXTURE_DIR, "flat-cube.gltf");
    for (uint32_t round = 0u; round < 2u; ++round) {
        BTBHGPUModelReport report;
        memset(&report, 0, sizeof(report));
        BTBHGPUModelPrepared *prepared =
            btbh_gpu_model_prepare(path, BTBH_GPU_MODEL_IMPORT_IGNORE_MATERIAL_TEXTURES, &report);
        assert(prepared != NULL);
        btbh_gpu_load_times_totals(&before, NULL, NULL, NULL);
        BTBHGPUModel *model = btbh_gpu_window_model_create_prepared(smoke.window, prepared, &report);
        assert(model != NULL);
        btbh_gpu_load_times_totals(&after, NULL, NULL, NULL);
        if (round == 0u) {
            expect(after.blocks_opened == before.blocks_opened + 2u,
                "a model create on a window with no block counts the two it opened (blocks_opened)");
        } else {
            expect(after.blocks_opened == before.blocks_opened, "a second create counts none");
        }
        btbh_gpu_model_prepared_destroy(prepared);
        btbh_gpu_model_destroy(model);
    }

    uint64_t allocations = 0u;
    const bool counted = btbh_gpu_load_memory_counters_read(&allocations, NULL, NULL);
    printf("SDL's memory counters (patches/sdl-vk-pipeline-cache.patch): %s\n", counted ? "available" : "n/a");
    /* A texture over 64 MiB (4096x4160 RGBA8: 65 MiB) takes an allocation of its own (on Vulkan its size rounded up
       to a multiple of 64 MiB: 128 MiB), and its staging a transfer buffer of its exact size. */
    const uint32_t big_width = 4096u;
    const uint32_t big_height = 4160u;
    uint8_t *big = calloc((size_t)big_width * big_height, 4u);
    assert(big != NULL);
    btbh_gpu_load_times_totals(&before, NULL, NULL, NULL);
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    BTBHGPUTexture *large = btbh_gpu_window_texture_create_rgba8(smoke.window, big, big_width, big_height,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, &texture_report);
    assert(large != NULL);
    btbh_gpu_load_times_totals(&after, NULL, NULL, NULL);
    if (counted) {
        expect(after.alloc_known && after.allocs >= before.allocs + 1u &&
            after.alloc_bytes - before.alloc_bytes >= (uint64_t)big_width * big_height * 4u,
            "a 65 MiB texture's line counts its allocation (allocs=, alloc_mib=)");
    } else {
        expect(!after.alloc_known && after.allocs == 0u, "without the counters the lines say n/a");
    }
    btbh_gpu_texture_destroy(large);
    free(big);

    /* (Since 0.40.0's review) SDL's counters are one device's: a call on another device's window says n/a. Zeroed
       counters of a stand-in device are swapped in, so this window's device is the other one; then the same counters
       as this window's device's, which count (0: nothing adds to them). The real pair is put back. */
    static uint64_t stand_in_counters[16];
    static int stand_in_device;
    SDL_GPUDevice *saved_gpu = (SDL_GPUDevice *)(void *)&stand_in_device;
    void *saved_counters = stand_in_counters;
    btbh_gpu_load_memory_counters_test_exchange(&saved_gpu, &saved_counters);
    uint8_t texel[4] = { 9u, 8u, 7u, 6u };
    BTBHGPUTexture *other = make_texture(smoke.window, texel, 1u, 1u, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    btbh_gpu_load_test_last_line(line, sizeof(line));
    expect(strstr(line, " allocs=n/a alloc_mib=n/a alloc_ms=n/a frees=n/a ") != NULL,
        "a call on another device's window says n/a for SDL's allocations");
    btbh_gpu_texture_destroy(other);
    SDL_GPUDevice *own_gpu = smoke.window->device->gpu;
    void *own_counters = stand_in_counters;
    btbh_gpu_load_memory_counters_test_exchange(&own_gpu, &own_counters);
    other = make_texture(smoke.window, texel, 1u, 1u, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    btbh_gpu_load_test_last_line(line, sizeof(line));
    expect(strstr(line, " allocs=0 alloc_mib=0.0 alloc_ms=0.00 frees=0 ") != NULL,
        "  and on the counted device's window it counts");
    btbh_gpu_texture_destroy(other);
    btbh_gpu_load_memory_counters_test_exchange(&saved_gpu, &saved_counters);
    btbh_gpu_load_log_test_set_level(0u);
    close_smoke(&smoke);
}

static bool load_shader_paths(void) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR,
            shader_names[index], SMOKE_SHADER_EXTENSION);
        FILE *file = fopen(shader_paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return false;
        }
        fclose(file);
    }
    static const char *const canvas_names[3] = {
        "production_canvas.vert", "production_canvas.frag", "production_canvas_textured.frag",
    };
    for (int index = 0; index < 3; ++index) {
        (void)snprintf(canvas_shader_paths[index], sizeof(canvas_shader_paths[index]), "%s/%s%s",
            BTBH_GPU_SMOKE_SHADER_DIR, canvas_names[index], SMOKE_SHADER_EXTENSION);
    }
    return true;
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    if (!load_shader_paths()) {
        return SMOKE_SKIP;
    }
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    const BTBHGPUDeviceDescriptor device_descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = 1u,
    };
    BTBHGPUDeviceReport device_report;
    memset(&device_report, 0, sizeof(device_report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&device_descriptor, &device_report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", device_report.message);
        return SMOKE_SKIP;
    }
    check_reuse(device);
    check_retire(device);
    check_floor_and_reserve(device);
    check_trim_past_kept(device);
    check_prepared_bytes(device);
    check_batched_update(device);
    check_load_log(device);
    btbh_gpu_device_destroy(device);
    puts("btbh_gpu_geometry_reuse_smoke: passed");
    return 0;
}
