/* The lean surface detail baked when the host says (RFC 0031 phase 1, since 0.34.0): btbh_gpu_device_bake_lean_detail,
 * BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT's refusals, and the device's hold on the array. The pictures are the lean look
 * smoke's runtimes scene (paving, glass, ground and a facade, (f)'s light, _lean_spot) at 160 x 90, a window's frame
 * copied out or a render into a target read back, compared to the byte.
 *
 * - The flags: an unknown bit refuses the device (BTBH_GPU_INVALID_ARGUMENT, the properties stage), as a reserved word
 *   still does; the flag alone makes one. BTBHGPUDeviceOptions keeps its layout (flags where reserved[0] was).
 * - Before the call, an explicit device's lean calls are refused, each of the nine (the two presents, the present of
 *   views, the render into a target and into a target view, the four prewarms) with BTBH_GPU_INVALID_ARGUMENT and the
 *   message naming it, nothing left behind: the window's struct is the same byte for byte (no scene runtime, no pending
 *   command buffer, swapchain texture or scene, no frame counter, no HDR state moved), its targets' too, the device's
 *   but for its count and message, the window's lazy creation log empty, a prewarm's count 0. refused_calls counts each;
 *   the device logs the first alone (SDL_Log, captured: one line for nine refusals, and another device's first refusal
 *   logs again); a refused present of views zeroes its view reports. Each full call draws and isn't counted, its
 *   frame the implicit device's full frame to the byte (the full calls unaffected by the flag); BTBH_GPU_SCENE_LEAN=1
 *   makes a full present lean, refused; =0 draws a lean post full, baking nothing; with the radiance cascades on the
 *   call fails as before, uncounted.
 * - The call (the process's first bake): BTBH_GPU_OK, BAKED, held by the device, 4,194,300 bytes, its times, the stdout
 *   line (said once a process: only this first bake can show it); again: HELD, 0 ms, the same array, the bake's record
 *   kept.
 * - The array read back (its 30 regions) is an implicit device's (baked by its first lean frame) byte for byte; its
 *   layers differ from each other (the comparison can fail).
 * - After the call every lean call draws, each frame the implicit device's to the byte (a lean frame is 1000 texels or
 *   more apart from the full one, and from the scene without its patterns), and none bakes: the same array, and the
 *   bake's record (its message and time) unchanged.
 * - Refused, then the call, then the same call again (Be The Bullet Hell v2's release builds' retry), for each of the
 *   nine on a device of its own, beside a device without the flag that makes the same calls but the refused one: the
 *   retry succeeds; a frame is the implicit device's (and the flagless twin's) to the byte, its lazy creation log the
 *   twin's (each entry's kind, call, frame index and name); a prewarm makes what the twin's makes (its count above 0)
 *   and the frame after it draws the implicit device's picture, making what the twin's frame makes, none of the bake's
 *   objects; refused_calls stays 1; the retry bakes nothing (the call's array and record); the retry changes the window
 *   (the snapshot's control).
 * - Held by the device: with its window closed the device keeps the array (users 1); a new window's lean frame bakes
 *   nothing (no bake object in its lazy log, the same array and record) and draws the same picture. (Lean, full, lean
 *   on a live window bakes nothing too, but so it does without the call.) The control, a device without the call: its
 *   first lean frame bakes (the bake's objects in its lazy log), closing the window releases the array, and
 *   the next window's lean frame bakes again; then, nothing holding the array, a prewarm bakes it too.
 * - The call's refusals: a NULL or shut-down device, a NULL bake, a reserved word, a format neither SPIR-V nor metallib
 *   or the other backend's, a cache_path (phase 2), a path NULL, empty or too long, a file that is there with another
 *   shader's name as the bake shader, a missing bake or post vertex shader (named first, its path checked with
 *   smoke_message_names: a long build folder cuts it), status NULL. After each the device holds nothing and still
 *   refuses. The control: the post vertex shader under another name bakes (its name is the host's, as the frames'),
 *   on a device of its own, the array the implicit device's. Then the right paths bake. The status call's refusals;
 *   every status's reserved words 0.
 * - Without the flag: the call first bakes and holds, and the first lean frame bakes nothing; the call after a lean
 *   frame's bake is HELD and holds it past its window; the status of a device without the flag (explicit 0, refused 0,
 *   baked by the first lean pipeline).
 *
 * It needs a GPU and the production shaders; with no device it is skipped (77). */
#undef NDEBUG
#if defined(__linux__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_meshes.h"
#include "btbh_gpu_smoke_message.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_log.h>

#include <assert.h>
#include <math.h>
#include <stddef.h>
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

#if !defined(BTBH_GPU_HAS_LEAN_DETAIL_BAKE)
#error "BTBH_GPU_HAS_LEAN_DETAIL_BAKE is defined with btbh_gpu_device_bake_lean_detail"
#endif

#define SMOKE_SKIP 77
#define WIDTH 160u
#define HEIGHT 90u
#define TEXELS (WIDTH * HEIGHT)
#define MAX_BATCHES 4u
/* The bake's array: 3 layers of 512 x 512 RGBA8 and their mips, in bytes. */
#define BAKED_BYTES 4194300u
#define BAKED_SIZE 512u
#define BAKED_LAYERS 3u
#define BAKED_LEVELS 10u

#if defined(__APPLE__)
#define SMOKE_SHADER_EXTENSION ".metallib"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_METALLIB
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_SHADER_EXTENSION ".spv"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_SPIRV
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

/* (The flags where 0.27.0's reserved[0] was: the struct's layout unchanged.) */
_Static_assert(offsetof(BTBHGPUDeviceOptions, flags) == sizeof(const char *) ||
    offsetof(BTBHGPUDeviceOptions, flags) == 8u, "BTBHGPUDeviceOptions.flags follows pipeline_cache_path");
_Static_assert(offsetof(BTBHGPUDeviceOptions, reserved) == offsetof(BTBHGPUDeviceOptions, flags) + sizeof(uint64_t),
    "BTBHGPUDeviceOptions.reserved follows flags");
_Static_assert(sizeof(((BTBHGPUDeviceOptions *)0)->reserved) == 6u * sizeof(uint64_t),
    "BTBHGPUDeviceOptions.reserved has 6 words");
/* (Review 1: the status has no implicit padding: reserved0 takes the 4 bytes before `bytes`.) */
_Static_assert(offsetof(BTBHGPULeanDetailStatus, reserved0) == offsetof(BTBHGPULeanDetailStatus, refused_calls) + 4u,
    "BTBHGPULeanDetailStatus.reserved0 follows refused_calls");
_Static_assert(offsetof(BTBHGPULeanDetailStatus, bytes) == offsetof(BTBHGPULeanDetailStatus, reserved0) + 4u,
    "BTBHGPULeanDetailStatus.bytes follows reserved0, no padding between");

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
static char bake_shader_path[1024];

static void set_shader_dir(const char *directory) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", directory, shader_names[index],
            SMOKE_SHADER_EXTENSION);
    }
    (void)snprintf(bake_shader_path, sizeof(bake_shader_path), "%s/production_detail_bake.frag%s", directory,
        SMOKE_SHADER_EXTENSION);
}

/* ------------------------------------------------------------------------------------ the scene */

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

/* A camera at `eye` looking at `centre` with `world_up` up: a perspective one of `fov_y` radians, or `projection`. */
static SmokeCamera look_at_up(const float eye[3], const float centre[3], const float world_up[3], float fov_y,
    const float projection[16]) {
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

/* (f)'s lighting (the lean look smoke's, Be The Bullet Hell v2's): a flat ambient, the sun without its shadow, and the
   kaiju's own orthographic spot map along the sun with its share, sun only: _lean_spot's frame. */
static BTBHGPUSceneLighting f_lighting(void) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    float to_sun[3] = {4.0f, 10.0f, 3.0f};
    normalize3(to_sun);
    lighting.ambient_red = 0.8f;
    lighting.ambient_green = 0.85f;
    lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = 0.6f;
    lighting.directional_energy = 1.0f;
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

static const float slate[4] = {0.6f, 0.65f, 0.7f, 1.0f};
static const float stone[4] = {0.75f, 0.7f, 0.62f, 1.0f};

/* A cube (`cube`) at (x, y, z), scaled (sx, sy, sz), of `colour`: lit, white, roughness 0.6, out of the kaiju's map. */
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

/* The lean look smoke's runtimes scene: the paving, glass, ground and facade patterns (or none), lit by (f). */
static void make_scene(BTBHGPUCustomMesh *cube, bool patterns, LookScene *scene) {
    memset(scene, 0, sizeof(*scene));
    const float eye[3] = {3.0f, 4.0f, 7.0f};
    const float centre[3] = {0.0f, 0.5f, 0.0f};
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    scene->camera = look_at_up(eye, centre, world_up, 0.9f, NULL);
    scene->lighting = f_lighting();
    scene->post.tonemap_white = 1.0f;
    scene->post.exposure = 1.0f;
    scene->post.contrast = 1.0f;
    scene->post.saturation = 1.0f;
    scene->post.blur_curve = 1.0f;
    scene->post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
    scene->post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    static const float details[4][4] = {
        {0.2f, 0.0f, 2.0f, 4.0f}, {0.2f, 0.0f, 1.0f, 5.0f}, {0.2f, 0.0f, 2.0f, 1.0f}, {0.2f, 0.0f, 2.0f, 3.0f},
    };
    const uint32_t surfaces[4] = {
        scene_add(scene, cube, 0.0f, -0.05f, 0.0f, 12.0f, 0.1f, 12.0f, stone),
        scene_add(scene, cube, -2.0f, 1.5f, -2.0f, 3.0f, 3.0f, 0.4f, slate),
        scene_add(scene, cube, 2.5f, 0.1f, 1.5f, 2.0f, 0.2f, 2.0f, stone),
        scene_add(scene, cube, 1.5f, 1.0f, -1.5f, 1.5f, 2.0f, 1.5f, stone),
    };
    for (uint32_t index = 0u; index < 4u && patterns; ++index) {
        memcpy(scene->batches[surfaces[index]].detail_parameters, details[index], sizeof(details[index]));
    }
}

/* ------------------------------------------------------------------------------------ devices and windows */

static BTBHGPUDevice *make_device(uint64_t flags, BTBHGPUDeviceReport *report) {
    const BTBHGPUDeviceDescriptor descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = 1,
    };
    BTBHGPUDeviceOptions options;
    memset(&options, 0, sizeof(options));
    options.flags = flags;
    memset(report, 0, sizeof(*report));
    return btbh_gpu_device_create_ex(&descriptor, &options, report);
}

static BTBHGPUDevice *must_device(uint64_t flags) {
    BTBHGPUDeviceReport report;
    BTBHGPUDevice *device = make_device(flags, &report);
    if (device == NULL) {
        fprintf(stderr, "device: %s\n", report.message);
    }
    assert(device != NULL);
    return device;
}

static void end_device(BTBHGPUDevice *device) {
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
}

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *cube;
    /* The window's frame copied out, and a render's target: the window's size. */
    BTBHGPUTexture *copied;
    BTBHGPUTexture *target;
    LookScene scene;
} SmokeWindow;

/* A unit cube (-0.5..0.5), 24 floats a vertex, wound so that the renderer lights its outsides. */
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

/* A hidden 160 x 90 window of `device` with its cube, its two targets and the scene (with its patterns); its lazy
   creation log on (from then: the window's making is before it). */
static SmokeWindow open_window(BTBHGPUDevice *device, const char *title) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    const BTBHGPUWindowDescriptor descriptor = {
        .title = title,
        .width = (int)WIDTH,
        .height = (int)HEIGHT,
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
    smoke.copied = btbh_gpu_window_render_target_create(
        smoke.window, WIDTH, HEIGHT, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    smoke.target = btbh_gpu_window_render_target_create(
        smoke.window, WIDTH, HEIGHT, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.copied != NULL && smoke.target != NULL);
    make_scene(smoke.cube, true, &smoke.scene);
    btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->target);
    btbh_gpu_texture_destroy(smoke->copied);
    btbh_gpu_custom_mesh_destroy(smoke->cube);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

/* The texture's bytes (4 a texel), read back through SDL_GPU. */
static uint8_t *read_texture(BTBHGPUWindow *window, BTBHGPUTexture *texture) {
    SDL_GPUDevice *device = window->device->gpu;
    assert(SDL_GPUTextureFormatTexelBlockSize(texture->format) == 4u);
    const uint32_t size = texture->width * texture->height * 4u;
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

/* Where layer `layer`'s level `level` starts in the array's bytes (layer by layer, level by level). */
static uint32_t region_offset(uint32_t layer, uint32_t level) {
    uint32_t offset = 0u;
    for (uint32_t l = 0u; l < BAKED_LAYERS; ++l) {
        for (uint32_t m = 0u; m < BAKED_LEVELS; ++m) {
            if (l == layer && m == level) {
                return offset;
            }
            const uint32_t size = BAKED_SIZE >> m;
            offset += size * size * 4u;
        }
    }
    return offset;
}

/* The device's baked array (BTBHGPUDevice.lean_detail_texture), every level of every layer, read back. */
static uint8_t *read_array(BTBHGPUDevice *owner) {
    SDL_GPUDevice *device = owner->gpu;
    assert(owner->lean_detail_texture != NULL);
    SDL_GPUTransferBufferCreateInfo info;
    SDL_zero(info);
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = BAKED_BYTES;
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &info);
    assert(transfer != NULL);
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    assert(command != NULL);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
    for (uint32_t layer = 0u; layer < BAKED_LAYERS; ++layer) {
        for (uint32_t level = 0u; level < BAKED_LEVELS; ++level) {
            const uint32_t size = BAKED_SIZE >> level;
            SDL_GPUTextureRegion region;
            SDL_zero(region);
            region.texture = owner->lean_detail_texture;
            region.mip_level = level;
            region.layer = layer;
            region.w = size;
            region.h = size;
            region.d = 1u;
            SDL_GPUTextureTransferInfo destination;
            SDL_zero(destination);
            destination.transfer_buffer = transfer;
            destination.offset = region_offset(layer, level);
            destination.pixels_per_row = size;
            destination.rows_per_layer = size;
            SDL_DownloadFromGPUTexture(copy, &region, &destination);
        }
    }
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    assert(fence != NULL);
    assert(SDL_WaitForGPUFences(device, true, &fence, 1u));
    SDL_ReleaseGPUFence(device, fence);
    uint8_t *bytes = malloc(BAKED_BYTES);
    assert(bytes != NULL);
    const void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(mapped != NULL);
    memcpy(bytes, mapped, BAKED_BYTES);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    return bytes;
}

/* The texels (of `count`) where any channel differs. */
static uint32_t texels_apart(const uint8_t *a, const uint8_t *b, uint32_t count) {
    uint32_t apart = 0u;
    for (uint32_t index = 0u; index < count; ++index) {
        apart += memcmp(a + index * 4u, b + index * 4u, 4u) != 0 ? 1u : 0u;
    }
    return apart;
}

/* ------------------------------------------------------------------------------------ the nine lean calls */

enum {
    CALL_PRESENT = 0,
    CALL_PRESENT_VISIBILITY,
    CALL_PRESENT_VIEWS,
    CALL_RENDER,
    CALL_RENDER_VIEW,
    CALL_PREWARM,
    CALL_PREWARM_VIEWS,
    CALL_PREWARM_RENDER,
    CALL_PREWARM_RENDER_VIEW,
    CALLS,
    /* The frames: the first five. */
    FRAMES = CALL_PREWARM
};
static const char *const call_names[CALLS] = {
    "btbh_gpu_window_scene_present_instances",
    "btbh_gpu_window_scene_present_instances_with_visibility",
    "btbh_gpu_window_scene_present_views",
    "btbh_gpu_window_scene_render_to_target",
    "btbh_gpu_window_scene_render_to_target_view",
    "btbh_gpu_window_scene_prewarm",
    "btbh_gpu_window_scene_prewarm_views",
    "btbh_gpu_window_scene_prewarm_render_to_target",
    "btbh_gpu_window_scene_prewarm_render_to_target_view",
};
/* The frame each call draws (a prewarm: the frame it warms). */
static const uint32_t frame_of[CALLS] = {
    CALL_PRESENT, CALL_PRESENT_VISIBILITY, CALL_PRESENT_VIEWS, CALL_RENDER, CALL_RENDER_VIEW,
    CALL_PRESENT, CALL_PRESENT_VIEWS, CALL_RENDER, CALL_RENDER_VIEW,
};

static bool is_prewarm(uint32_t which) {
    return which >= CALL_PREWARM;
}

/* The present of views' view reports (one view), filled with garbage before each call (a refusal must zero them). */
static BTBHGPUSceneViewReport view_reports[1];

/* Whether the view reports are all zero (a refusal's), or still the garbage `call` filled them with. */
static bool view_reports_zero(void) {
    const uint8_t *bytes = (const uint8_t *)view_reports;
    for (size_t index = 0u; index < sizeof(view_reports); ++index) {
        if (bytes[index] != 0u) {
            return false;
        }
    }
    return true;
}

/* The window's call `which` with its scene (`patterns` false: the scene without them), lean or full, at 160 x 90; the
   report (and the view reports) filled with garbage first (the call must write it). */
static BTBHGPUResult call(SmokeWindow *smoke, uint32_t which, bool lean, bool patterns, BTBHGPUSceneReport *report) {
    LookScene plain;
    const LookScene *scene = &smoke->scene;
    if (!patterns) {
        make_scene(smoke->cube, false, &plain);
        scene = &plain;
    }
    BTBHGPUScenePost post = scene->post;
    if (lean) {
        post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    }
    BTBHGPUSceneView view;
    memset(&view, 0, sizeof(view));
    memcpy(view.view_projection, scene->camera.view_projection, sizeof(view.view_projection));
    memcpy(view.right, scene->camera.right, sizeof(view.right));
    memcpy(view.up, scene->camera.up, sizeof(view.up));
    memcpy(view.position, scene->camera.position, sizeof(view.position));
    view.visibility = scene->scene_visibility;
    view.shadow_visibility = scene->shadow_visibility;
    view.lighting = &scene->lighting;
    memset(view_reports, 0x5a, sizeof(view_reports));
    BTBHGPUSceneTargetView target_view;
    memset(&target_view, 0, sizeof(target_view));
    target_view.view_id = 1u;
    memset(report, 0x5a, sizeof(*report));
    const SmokeCamera *camera = &scene->camera;
    BTBHGPUWindow *window = smoke->window;
#define SMOKE_PATHS shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3], shader_paths[4], \
    shader_paths[5], shader_paths[6], shader_paths[7], shader_paths[8], shader_paths[9], shader_paths[10], \
    SMOKE_SHADER_FORMAT, WIDTH, HEIGHT
    switch (which) {
        case CALL_PRESENT:
            return btbh_gpu_window_scene_present_instances(window, SMOKE_PATHS, camera->view_projection,
                camera->right, camera->up, camera->position, &scene->lighting, &post, &scene->instances[0][0],
                scene->count, scene->count, scene->batches, scene->count, 20u, 24u, 30u, 255u, report);
        case CALL_PRESENT_VISIBILITY:
            return btbh_gpu_window_scene_present_instances_with_visibility(window, SMOKE_PATHS,
                camera->view_projection, camera->right, camera->up, camera->position, &scene->lighting, &post,
                &scene->instances[0][0], scene->count, scene->count, scene->batches, scene->scene_visibility,
                scene->shadow_visibility, scene->count, 20u, 24u, 30u, 255u, report);
        case CALL_PRESENT_VIEWS:
            return btbh_gpu_window_scene_present_views(window, SMOKE_PATHS, &view, 1u, &scene->lighting, &post,
                &scene->instances[0][0], scene->count, scene->count, scene->batches, scene->scene_visibility,
                scene->shadow_visibility, scene->count, 20u, 24u, 30u, 255u, view_reports, report);
        case CALL_RENDER:
            return btbh_gpu_window_scene_render_to_target(window, smoke->target, SMOKE_PATHS,
                camera->view_projection, camera->right, camera->up, camera->position, &scene->lighting, &post,
                &scene->instances[0][0], scene->count, scene->count, scene->batches, scene->scene_visibility,
                scene->shadow_visibility, scene->count, 20u, 24u, 30u, 255u, report);
        case CALL_RENDER_VIEW:
            return btbh_gpu_window_scene_render_to_target_view(window, smoke->target, SMOKE_PATHS,
                camera->view_projection, camera->right, camera->up, camera->position, &scene->lighting, &post,
                &scene->instances[0][0], scene->count, scene->count, scene->batches, scene->scene_visibility,
                scene->shadow_visibility, scene->count, 20u, 24u, 30u, 255u, &target_view, report);
        case CALL_PREWARM:
            return btbh_gpu_window_scene_prewarm(window, SMOKE_PATHS, &scene->lighting, &post, scene->batches,
                scene->count, report);
        case CALL_PREWARM_VIEWS:
            return btbh_gpu_window_scene_prewarm_views(window, SMOKE_PATHS, &view, 1u, &scene->lighting, &post,
                scene->batches, scene->count, report);
        case CALL_PREWARM_RENDER:
            return btbh_gpu_window_scene_prewarm_render_to_target(window, smoke->target, SMOKE_PATHS,
                &scene->lighting, &post, scene->batches, scene->count, report);
        case CALL_PREWARM_RENDER_VIEW:
            return btbh_gpu_window_scene_prewarm_render_to_target_view(window, smoke->target, SMOKE_PATHS,
                &scene->lighting, &post, scene->batches, scene->count, &target_view, report);
        default:
            assert(false);
            return BTBH_GPU_INVALID_ARGUMENT;
    }
#undef SMOKE_PATHS
}

/* Call `which` (OK expected); a frame's picture read back (the window's frame copied out, or the target), NULL for a
   prewarm (its count in *made when made isn't NULL). */
static uint8_t *drawn(SmokeWindow *smoke, uint32_t which, bool lean, bool patterns, uint32_t *made) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = call(smoke, which, lean, patterns, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "%s (%s): %s\n", call_names[which], lean ? "lean" : "full", report.message);
    }
    assert(result == BTBH_GPU_OK);
    if (made != NULL) {
        *made = report.prewarm_created_count;
    }
    if (is_prewarm(which)) {
        return NULL;
    }
    if (which <= CALL_PRESENT_VIEWS) {
        BTBHGPUTextureReport texture_report;
        assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->copied, &texture_report) ==
            BTBH_GPU_OK);
        return read_texture(smoke->window, smoke->copied);
    }
    return read_texture(smoke->window, smoke->target);
}

/* ------------------------------------------------------------------------------------ logs */

/* SDL's log, through ours: the refusals' lines counted (and the last kept), every line passed on. */
static SDL_LogOutputFunction sdl_output;
static void *sdl_output_data;
static uint32_t refusal_lines;
static char last_refusal_line[512];

static void SDLCALL log_output(void *userdata, int category, SDL_LogPriority priority, const char *message) {
    (void)userdata;
    if (message != NULL && strstr(message, "the lean surface detail isn't baked") != NULL) {
        refusal_lines += 1u;
        (void)snprintf(last_refusal_line, sizeof(last_refusal_line), "%s", message);
    }
    if (sdl_output != NULL) {
        sdl_output(sdl_output_data, category, priority, message);
    }
}

typedef struct Capture {
    int saved;
    char path[1024];
} Capture;

static Capture capture_begin(void) {
    Capture capture;
    memset(&capture, 0, sizeof(capture));
    (void)snprintf(capture.path, sizeof(capture.path), "%s/../btbh_lean_detail_bake_smoke_stdout.txt",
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
    fputs(text, stdout);
    (void)fflush(stdout);
    return text;
}

static bool starts_with(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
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

#define LAZY_CAPACITY 2048u
typedef struct LazyLog {
    BTBHGPULazyCreationEntry entries[LAZY_CAPACITY];
    uint32_t count;
} LazyLog;

/* What the window's lazy creation log recorded since its last report (taken: the log forgets them). */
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

/* The bake's objects in the log: its texture, sampler and pipeline (by its function), and its shader (by name). */
static uint32_t lazy_bake_objects(const LazyLog *lazy) {
    uint32_t found = 0u;
    for (uint32_t index = 0u; index < lazy->count; ++index) {
        const char *name = lazy->entries[index].name;
        found += strstr(name, "(scene_lean_detail_bake)") != NULL || strstr(name, "production_detail_bake") != NULL
            ? 1u : 0u;
    }
    return found;
}

/* Whether two logs record the same: entry by entry its kind, call, prewarm cover, frame index and name (not its
   times or sequence). */
static bool lazy_same(const LazyLog *a, const LazyLog *b) {
    if (a->count != b->count) {
        return false;
    }
    for (uint32_t index = 0u; index < a->count; ++index) {
        const BTBHGPULazyCreationEntry *x = &a->entries[index];
        const BTBHGPULazyCreationEntry *y = &b->entries[index];
        if (x->kind != y->kind || x->call != y->call || x->prewarm_covers != y->prewarm_covers ||
            x->frame_index != y->frame_index || strcmp(x->name, y->name) != 0) {
            fprintf(stderr, "lazy entry %u: %u %u %u %llu %s against %u %u %u %llu %s\n", index, x->kind, x->call,
                x->prewarm_covers, (unsigned long long)x->frame_index, x->name, y->kind, y->call, y->prewarm_covers,
                (unsigned long long)y->frame_index, y->name);
            return false;
        }
    }
    return true;
}

/* ------------------------------------------------------------------------------------ the device's state */

/* A status's reserved words, which the calls write 0 into (review 1: reserved0 in place of the padding). */
static bool status_reserved_zero(const BTBHGPULeanDetailStatus *status) {
    bool zero = status->reserved0 == 0u;
    for (size_t index = 0u; index < sizeof(status->reserved) / sizeof(status->reserved[0]); ++index) {
        zero = zero && status->reserved[index] == 0u;
    }
    return zero;
}

static BTBHGPULeanDetailStatus status_of(const BTBHGPUDevice *device) {
    BTBHGPULeanDetailStatus status;
    memset(&status, 0xcd, sizeof(status));
    assert(btbh_gpu_device_lean_detail_status(device, &status) == BTBH_GPU_OK);
    assert(status_reserved_zero(&status));
    return status;
}

static void refusal_text(const char *call_name, char out[256]) {
    const int length = snprintf(out, 256, "BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: the lean surface detail isn't baked: "
        "the device is BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT; call btbh_gpu_device_bake_lean_detail before any lean "
        "call (refused: %s)", call_name);
    /* (Never cut: the longest call's name fits the report's 255 characters.) */
    assert(length > 0 && length < 256);
}

static BTBHGPULeanDetailBake good_bake(void) {
    BTBHGPULeanDetailBake bake;
    memset(&bake, 0, sizeof(bake));
    bake.bake_fragment_shader_path = bake_shader_path;
    bake.post_vertex_shader_path = shader_paths[9];
    bake.shader_format = SMOKE_SHADER_FORMAT;
    return bake;
}

/* The call with the shaders: BTBH_GPU_OK expected; its status. */
static BTBHGPULeanDetailStatus bake_now(BTBHGPUDevice *device) {
    const BTBHGPULeanDetailBake bake = good_bake();
    BTBHGPULeanDetailStatus status;
    memset(&status, 0xcd, sizeof(status));
    const BTBHGPUResult result = btbh_gpu_device_bake_lean_detail(device, &bake, &status);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "bake: %s\n", status.message);
    }
    assert(result == BTBH_GPU_OK && status_reserved_zero(&status));
    return status;
}

/* What a refused call must leave as it was: the window's struct, its two targets' and the device's (its count and
   message apart). */
typedef struct Snapshot {
    BTBHGPUWindow *window;
    BTBHGPUDevice *device;
    BTBHGPUTexture copied;
    BTBHGPUTexture target;
} Snapshot;

static Snapshot snapshot_take(const SmokeWindow *smoke) {
    Snapshot snapshot;
    memset(&snapshot, 0, sizeof(snapshot));
    snapshot.window = (BTBHGPUWindow *)malloc(sizeof(BTBHGPUWindow));
    snapshot.device = (BTBHGPUDevice *)malloc(sizeof(BTBHGPUDevice));
    assert(snapshot.window != NULL && snapshot.device != NULL);
    memcpy(snapshot.window, smoke->window, sizeof(BTBHGPUWindow));
    memcpy(snapshot.device, smoke->window->device, sizeof(BTBHGPUDevice));
    memcpy(&snapshot.copied, smoke->copied, sizeof(BTBHGPUTexture));
    memcpy(&snapshot.target, smoke->target, sizeof(BTBHGPUTexture));
    return snapshot;
}

static void snapshot_free(Snapshot *snapshot) {
    free(snapshot->window);
    free(snapshot->device);
    memset(snapshot, 0, sizeof(*snapshot));
}

static bool window_unchanged(const Snapshot *snapshot, const SmokeWindow *smoke) {
    return memcmp(snapshot->window, smoke->window, sizeof(BTBHGPUWindow)) == 0 &&
        memcmp(&snapshot->copied, smoke->copied, sizeof(BTBHGPUTexture)) == 0 &&
        memcmp(&snapshot->target, smoke->target, sizeof(BTBHGPUTexture)) == 0;
}

/* The device as the snapshot had it, but `refusals` more refused and logged, its message the device's now. */
static bool device_unchanged_but_count(const Snapshot *snapshot, const BTBHGPUDevice *device, uint32_t refusals) {
    BTBHGPUDevice *expected = (BTBHGPUDevice *)malloc(sizeof(BTBHGPUDevice));
    assert(expected != NULL);
    memcpy(expected, snapshot->device, sizeof(BTBHGPUDevice));
    expected->lean_detail_refused_calls += refusals;
    if (refusals > 0u) {
        expected->lean_detail_refusal_logged = true;
    }
    memcpy(expected->lean_detail_status.message, device->lean_detail_status.message,
        sizeof(expected->lean_detail_status.message));
    const bool same = memcmp(expected, device, sizeof(BTBHGPUDevice)) == 0;
    free(expected);
    return same;
}

/* A refused call's checks: BTBH_GPU_INVALID_ARGUMENT, the message naming it (in the report and as the device's last
   outcome), the count one more, a prewarm's count 0, and nothing else changed (the snapshot), nothing in the window's
   lazy creation log, no array, nothing pending; on a `fresh` window (no call drawn yet) no scene runtime either. */
static void expect_refused(SmokeWindow *smoke, uint32_t which, bool lean, bool fresh, const char *what) {
    static LazyLog lazy;
    BTBHGPUDevice *device = smoke->window->device;
    const uint32_t before = device->lean_detail_refused_calls;
    Snapshot snapshot = snapshot_take(smoke);
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = call(smoke, which, lean, true, &report);
    const bool window_same = window_unchanged(&snapshot, smoke);
    const bool device_same = device_unchanged_but_count(&snapshot, device, 1u);
    char expected[256];
    refusal_text(call_names[which], expected);
    lazy_take(smoke->window, &lazy);
    const BTBHGPULeanDetailStatus status = status_of(device);
    printf("%s: %s %s: %d (%s); refused_calls %u; the window, its targets and the device (but the count) unchanged "
        "%d, %d; the lazy log %u entries; runtimes %p %p %p; prewarm count %u\n", what, call_names[which],
        lean ? "lean" : "full", (int)result, report.message, status.refused_calls, (int)window_same, (int)device_same,
        lazy.count, (void *)smoke->window->scene_runtime, (void *)smoke->window->aside_scene_runtime,
        (void *)smoke->window->target_view_runtimes[1], report.prewarm_created_count);
    (void)fflush(stdout);
    assert(result == BTBH_GPU_INVALID_ARGUMENT && report.result == BTBH_GPU_INVALID_ARGUMENT);
    assert(strcmp(report.message, expected) == 0);
    assert(strcmp(status.message, expected) == 0);
    assert(status.refused_calls == before + 1u && status.explicit_mode == 1u);
    assert(status.source == BTBH_GPU_LEAN_DETAIL_NONE && status.held == 0u && status.bytes == 0u);
    assert(report.prewarm_created_count == 0u);
    /* (Review 1: a refused present of views zeroes its view reports, as the views' checks do.) */
    assert(which != CALL_PRESENT_VIEWS || view_reports_zero());
    assert(window_same && device_same);
    assert(lazy.count == 0u);
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY && fresh; ++index) {
        assert(smoke->window->scene_runtime == NULL && smoke->window->aside_scene_runtime == NULL);
        assert(smoke->window->target_view_runtimes[index] == NULL);
    }
    assert(smoke->window->pending_command == NULL && smoke->window->pending_swapchain == NULL &&
        !smoke->window->pending_scene_ready);
    assert(device->lean_detail_texture == NULL && device->lean_detail_users == 0u);
    assert(btbh_gpu_scene_lean_detail_runtimes(smoke->window) == 0u &&
        btbh_gpu_scene_lean_pipeline_runtimes(smoke->window) == 0u);
    snapshot_free(&snapshot);
}

/* ------------------------------------------------------------------------------------ the checks */

static void check_flags(void) {
    BTBHGPUDeviceReport report;
    /* (Bit 1 is BTBH_GPU_DEVICE_PRETRANSFORM since 0.34.1: the next one is unknown.) */
    const uint64_t unknown[2] = {1ull << 2, 1ull << 63};
    for (uint32_t index = 0u; index < 2u; ++index) {
        BTBHGPUDevice *device = make_device(unknown[index] | (uint64_t)BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT, &report);
        printf("flags: an unknown bit (0x%llx): %p, %d, stage %d (%s)\n", (unsigned long long)unknown[index],
            (void *)device, (int)report.result, (int)report.error_stage, report.message);
        (void)fflush(stdout);
        assert(device == NULL && report.result == BTBH_GPU_INVALID_ARGUMENT);
        assert(report.error_stage == BTBH_GPU_ERROR_STAGE_DEVICE_PROPERTIES);
        assert(strstr(report.message, "BTBHGPUDeviceOptions.flags") != NULL);
    }
    /* A reserved word: refused, as before (reserved[0] is now the second word after the path). */
    const BTBHGPUDeviceDescriptor descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = 1,
    };
    BTBHGPUDeviceOptions options;
    memset(&options, 0, sizeof(options));
    options.reserved[0] = 1u;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_device_create_ex(&descriptor, &options, &report) == NULL);
    assert(report.result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, "reserved must be zero") != NULL);
    /* The flag alone: a device, explicit; without it: not. (The control: the same options but the unknown bit.) */
    BTBHGPUDevice *explicit_device = must_device((uint64_t)BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT);
    BTBHGPUDevice *plain = must_device(0u);
    const BTBHGPULeanDetailStatus explicit_status = status_of(explicit_device);
    const BTBHGPULeanDetailStatus plain_status = status_of(plain);
    printf("flags: the flag alone makes a device (explicit_mode %u), none makes one (explicit_mode %u)\n",
        explicit_status.explicit_mode, plain_status.explicit_mode);
    (void)fflush(stdout);
    assert(explicit_status.explicit_mode == 1u && plain_status.explicit_mode == 0u);
    assert(explicit_device->lean_detail_explicit && !plain->lean_detail_explicit);
    end_device(explicit_device);
    end_device(plain);
}

/* Before anything: NONE, nothing held, the mode as made, no refusal, no message. */
static void expect_fresh(const BTBHGPUDevice *device, uint32_t explicit_mode) {
    const BTBHGPULeanDetailStatus status = status_of(device);
    assert(status.source == BTBH_GPU_LEAN_DETAIL_NONE && status.held == 0u && status.held_by_device == 0u);
    assert(status.explicit_mode == explicit_mode && status.refused_calls == 0u && status.bytes == 0u);
    assert(status.milliseconds == 0.0 && status.made_milliseconds == 0.0 && status.draw_milliseconds == 0.0);
    assert(status.cache_state == 0u && status.cache_reason == 0u && status.message[0] == '\0');
}

/* The explicit device's refusals on one window: the nine in a row (one log line), then the full calls and the debug
   switch, then the radiance cascades. */
/* The explicit device's full pictures before its bake (check_refusals), each frame kind's: compared with the implicit
   device's (check_full). */
static uint8_t *explicit_full[FRAMES];

static void check_refusals(BTBHGPUDevice *device) {
    static LazyLog lazy;
    expect_fresh(device, 1u);
    SmokeWindow smoke = open_window(device, "BTBH lean detail bake smoke: refusals");
    const uint32_t lines = refusal_lines;
    for (uint32_t which = 0u; which < CALLS; ++which) {
        expect_refused(&smoke, which, true, true, "refusals, nine in a row");
    }
    char expected[256];
    refusal_text(call_names[0], expected);
    printf("refusals: nine refused, refused_calls %u, %u log line(s): %s\n", device->lean_detail_refused_calls,
        refusal_lines - lines, last_refusal_line);
    (void)fflush(stdout);
    assert(device->lean_detail_refused_calls == CALLS);
    assert(refusal_lines - lines == 1u && strcmp(last_refusal_line, expected) == 0);

    /* A full call of each kind draws (not refused, not counted) and bakes nothing; the lazy log records it (the
       refusals' empty log isn't one that records nothing). The frames' pictures are kept for check_full; the present of
       views writes its view report (the control for the refusal's zeroed one). */
    for (uint32_t which = 0u; which < CALLS; ++which) {
        uint8_t *pixels = drawn(&smoke, which, false, true, NULL);
        if (which == CALL_PRESENT_VIEWS) {
            assert(!view_reports_zero() && view_reports[0].primitive_draw_count > 0u &&
                view_reports[0].primitive_draw_count != 0x5a5a5a5au);
        }
        if (which < FRAMES) {
            explicit_full[which] = pixels;
        }
    }
    lazy_take(smoke.window, &lazy);
    printf("refusals: the nine full calls draw: refused_calls %u, the device's array %p, the lazy log %u entries (%u of "
        "the bake's)\n", device->lean_detail_refused_calls, (void *)device->lean_detail_texture, lazy.count,
        lazy_bake_objects(&lazy));
    (void)fflush(stdout);
    assert(device->lean_detail_refused_calls == CALLS && device->lean_detail_texture == NULL);
    assert(lazy.count > 0u && lazy_bake_objects(&lazy) == 0u);

    /* BTBH_GPU_SCENE_LEAN=1: a full present is lean, refused (counted, not logged again); =0: a lean present draws full,
       baking nothing. */
    assert(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_LEAN", "1", true));
    expect_refused(&smoke, CALL_PRESENT, false, false, "refusals, BTBH_GPU_SCENE_LEAN=1, a full post");
    assert(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_LEAN", "0", true));
    free(drawn(&smoke, CALL_PRESENT, true, true, NULL));
    lazy_take(smoke.window, &lazy);
    assert(SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_LEAN"));
    printf("refusals: BTBH_GPU_SCENE_LEAN=0, a lean post draws: refused_calls %u, the array %p, %u of the bake's "
        "objects; log lines %u\n", device->lean_detail_refused_calls, (void *)device->lean_detail_texture,
        lazy_bake_objects(&lazy), refusal_lines - lines);
    (void)fflush(stdout);
    assert(device->lean_detail_refused_calls == CALLS + 1u && device->lean_detail_texture == NULL);
    assert(lazy_bake_objects(&lazy) == 0u && refusal_lines - lines == 1u);
    close_window(&smoke);

    /* The radiance cascades on with the bit: refused as before (the cascades named), not counted. */
    SmokeWindow cascades = open_window(device, "BTBH lean detail bake smoke: cascades");
    cascades.scene.post.radiance_cascades.tier = BTBH_GPU_SCENE_RC_LOW;
    cascades.scene.post.radiance_cascades.auto_frame_budget_milliseconds = 16.0f;
    cascades.scene.post.radiance_cascades.indirect_intensity = 1.0f;
    cascades.scene.post.radiance_cascades.hero_omni_emitter_index = -1;
    cascades.scene.post.radiance_cascades.invalidate = 1u;
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = call(&cascades, CALL_PRESENT, true, true, &report);
    printf("refusals: the bit with the radiance cascades on: %d (%s); refused_calls %u\n", (int)result, report.message,
        device->lean_detail_refused_calls);
    (void)fflush(stdout);
    assert(result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, "radiance cascades") != NULL);
    assert(strstr(report.message, "isn't baked") == NULL && device->lean_detail_refused_calls == CALLS + 1u);
    close_window(&cascades);
}

/* The process's first bake: the call; then the call again. */
static void check_call(BTBHGPUDevice *device) {
    const uint32_t refused = device->lean_detail_refused_calls;
    assert(device->lean_detail_texture == NULL);
    Capture capture = capture_begin();
    const BTBHGPULeanDetailStatus status = bake_now(device);
    char *said = capture_end(&capture);
    printf("the call: source %d, held %u, by the device %u, explicit %u, refused %u, %llu bytes, %.2f ms (made %.2f, "
        "draws %.2f); %u bake lines on stdout; \"%s\"\n", (int)status.source, status.held, status.held_by_device,
        status.explicit_mode, status.refused_calls, (unsigned long long)status.bytes, status.milliseconds,
        status.made_milliseconds, status.draw_milliseconds, count_lines_with(said, "baked the lean surface detail"),
        status.message);
    (void)fflush(stdout);
    assert(status.source == BTBH_GPU_LEAN_DETAIL_BAKED && status.held == 1u && status.held_by_device == 1u);
    assert(status.explicit_mode == 1u && status.refused_calls == refused && status.bytes == BAKED_BYTES);
    assert(status.milliseconds > 0.0 && status.made_milliseconds > 0.0 && status.draw_milliseconds > 0.0);
    assert(status.milliseconds >= status.made_milliseconds && status.milliseconds >= status.draw_milliseconds);
    assert(status.cache_state == 0u && status.cache_reason == 0u && status.cache_read_milliseconds == 0.0);
    assert(starts_with(status.message, "baked by btbh_gpu_device_bake_lean_detail in "));
    assert(strstr(status.message, "4194300 bytes") != NULL);
    assert(count_lines_with(said, "baked the lean surface detail") == 1u);
    assert(strstr(said, "baked the lean surface detail: 3 layers of 512 x 512 RGBA8, 10 mips each, 4194300 bytes "
        "(4.19 MB), in ") != NULL);
    SDL_free(said);
    assert(device->lean_detail_texture != NULL && device->lean_detail_users == 1u && device->lean_detail_device_held);
    /* The status after it: the call's. */
    const BTBHGPULeanDetailStatus now = status_of(device);
    assert(now.source == BTBH_GPU_LEAN_DETAIL_BAKED && now.held == 1u && now.held_by_device == 1u);
    assert(now.milliseconds == status.milliseconds && strcmp(now.message, status.message) == 0);

    /* Again: HELD, 0 ms, the same array, the bake's record kept (its time: no bake). (Review 1: the stdout line, said
       once a process, can't show a second bake; the record and the array do.) */
    const SDL_GPUTexture *array = device->lean_detail_texture;
    const BTBHGPULeanDetailStatus again = bake_now(device);
    printf("the call again: source %d, held %u, by the device %u, %.2f ms; the same array %d, users %u: \"%s\"\n",
        (int)again.source, again.held, again.held_by_device, again.milliseconds,
        (int)(device->lean_detail_texture == array), device->lean_detail_users, again.message);
    (void)fflush(stdout);
    assert(again.source == BTBH_GPU_LEAN_DETAIL_HELD && again.held == 1u && again.held_by_device == 1u);
    assert(again.milliseconds == 0.0 && again.made_milliseconds == 0.0 && again.draw_milliseconds == 0.0);
    assert(again.bytes == BAKED_BYTES && starts_with(again.message, "held already"));
    assert(device->lean_detail_texture == array && device->lean_detail_users == 1u);
    /* (The status keeps the bake's numbers; its message is the device's last outcome.) */
    const BTBHGPULeanDetailStatus kept = status_of(device);
    assert(kept.source == BTBH_GPU_LEAN_DETAIL_BAKED && kept.milliseconds == status.milliseconds);
    assert(starts_with(kept.message, "held already"));
}

/* The implicit reference: a device without the flag or the call, whose first lean frame bakes; its frames, lean and
   full, with and without the patterns. */
typedef struct Reference {
    BTBHGPUDevice *device;
    SmokeWindow smoke;
    uint8_t *lean[FRAMES];
    uint8_t *full[FRAMES];
} Reference;

static Reference make_reference(void) {
    static LazyLog lazy;
    Reference reference;
    memset(&reference, 0, sizeof(reference));
    reference.device = must_device(0u);
    expect_fresh(reference.device, 0u);
    reference.smoke = open_window(reference.device, "BTBH lean detail bake smoke: the implicit device");
    for (uint32_t which = 0u; which < FRAMES; ++which) {
        reference.lean[which] = drawn(&reference.smoke, which, true, true, NULL);
        if (which == 0u) {
            lazy_take(reference.smoke.window, &lazy);
            printf("the implicit device: its first lean frame made %u of the bake's objects\n",
                lazy_bake_objects(&lazy));
            (void)fflush(stdout);
            /* (The array, its sampler, its pipeline and its fragment shader: the control for every "bakes nothing".) */
            assert(lazy_bake_objects(&lazy) >= 4u);
        }
    }
    const BTBHGPULeanDetailStatus status = status_of(reference.device);
    printf("the implicit device: source %d, held %u, by the device %u, explicit %u, refused %u: \"%s\"\n",
        (int)status.source, status.held, status.held_by_device, status.explicit_mode, status.refused_calls,
        status.message);
    (void)fflush(stdout);
    assert(status.source == BTBH_GPU_LEAN_DETAIL_BAKED && status.held == 1u && status.held_by_device == 0u);
    assert(status.explicit_mode == 0u && status.refused_calls == 0u && status.bytes == BAKED_BYTES);
    assert(status.milliseconds > 0.0 && starts_with(status.message, "baked by the first lean pipeline in "));
    /* Every frame kind draws the same lean picture (one scene); it is apart from the full frame and from the scene
       without its patterns (the bake's array shows), and drawn. */
    for (uint32_t which = 1u; which < FRAMES; ++which) {
        assert(texels_apart(reference.lean[which], reference.lean[0], TEXELS) == 0u);
    }
    for (uint32_t which = 0u; which < FRAMES; ++which) {
        reference.full[which] = drawn(&reference.smoke, which, false, true, NULL);
    }
    uint8_t *plain = drawn(&reference.smoke, CALL_PRESENT, true, false, NULL);
    const uint32_t full_apart = texels_apart(reference.lean[0], reference.full[0], TEXELS);
    const uint32_t plain_apart = texels_apart(reference.lean[0], plain, TEXELS);
    printf("the implicit device: the five frame kinds' lean pictures equal; a lean frame %u texels apart from the full "
        "one, %u from the scene without its patterns (of %u)\n", full_apart, plain_apart, TEXELS);
    (void)fflush(stdout);
    assert(full_apart >= 1000u && plain_apart >= 1000u);
    free(plain);
    return reference;
}

/* Full calls are unaffected by the flag (review 1): the explicit device's full frames, drawn before its bake, among its
   refusals, are the implicit device's full frames to the byte, each kind (a full frame is 1000 texels or more apart
   from the lean one: make_reference). */
static void check_full(const Reference *reference) {
    for (uint32_t which = 0u; which < FRAMES; ++which) {
        const uint32_t apart = texels_apart(explicit_full[which], reference->full[which], TEXELS);
        printf("full calls: %s full, the explicit device's before its bake: %u texels apart from the implicit "
            "device's\n", call_names[which], apart);
        (void)fflush(stdout);
        assert(apart == 0u);
        free(explicit_full[which]);
        explicit_full[which] = NULL;
    }
}

static void end_reference(Reference *reference) {
    for (uint32_t which = 0u; which < FRAMES; ++which) {
        free(reference->lean[which]);
        free(reference->full[which]);
    }
    close_window(&reference->smoke);
    end_device(reference->device);
    memset(reference, 0, sizeof(*reference));
}

/* The explicit device's array against the implicit device's, every byte. */
static void check_array(BTBHGPUDevice *device, const Reference *reference) {
    uint8_t *baked = read_array(device);
    uint8_t *implicit = read_array(reference->device);
    size_t apart = 0u;
    for (size_t index = 0u; index < BAKED_BYTES; ++index) {
        apart += baked[index] != implicit[index] ? 1u : 0u;
    }
    /* (The control: the layers' level 0 differ from each other, so the comparison sees a wrong layer.) */
    const uint32_t level0 = BAKED_SIZE * BAKED_SIZE * 4u;
    const int layers_differ = memcmp(baked + region_offset(0u, 0u), baked + region_offset(1u, 0u), level0) != 0 &&
        memcmp(baked + region_offset(1u, 0u), baked + region_offset(2u, 0u), level0) != 0;
    uint8_t lowest = 255u;
    uint8_t highest = 0u;
    for (uint32_t index = 0u; index < level0; ++index) {
        lowest = (uint8_t)(baked[index] < lowest ? baked[index] : lowest);
        highest = (uint8_t)(baked[index] > highest ? baked[index] : highest);
    }
    printf("the array: the call's against the implicit device's first lean frame's: %zu of %u bytes apart; its layers "
        "differ %d; layer 0's bytes %u..%u\n", apart, BAKED_BYTES, layers_differ, lowest, highest);
    (void)fflush(stdout);
    assert(apart == 0u && layers_differ && highest > lowest);
    free(baked);
    free(implicit);
}

/* After the call, on the explicit device: every lean call draws, each frame the implicit device's to the byte; then the
   device's hold: lean, full and lean frames bake nothing, the window closed the device keeps the array, and a new
   window's lean frame bakes nothing and draws the same. */
static void check_after(BTBHGPUDevice *device, const Reference *reference) {
    static LazyLog lazy;
    const uint32_t refused = device->lean_detail_refused_calls;
    const SDL_GPUTexture *array = device->lean_detail_texture;
    const BTBHGPULeanDetailStatus before = status_of(device);
    SmokeWindow smoke = open_window(device, "BTBH lean detail bake smoke: after the call");
    for (uint32_t which = 0u; which < CALLS; ++which) {
        uint32_t made = 0u;
        uint8_t *pixels = drawn(&smoke, which, true, true, &made);
        if (pixels != NULL) {
            const uint32_t apart = texels_apart(pixels, reference->lean[which], TEXELS);
            printf("after the call: %s lean: %u texels apart from the implicit device's\n", call_names[which], apart);
            (void)fflush(stdout);
            assert(apart == 0u);
            free(pixels);
        } else {
            printf("after the call: %s lean: made %u\n", call_names[which], made);
            (void)fflush(stdout);
        }
    }
    lazy_take(smoke.window, &lazy);
    assert(lazy_bake_objects(&lazy) == 0u && lazy.count > 0u);
    assert(device->lean_detail_refused_calls == refused);
    /* (A prewarm's creations aren't in the lazy log: no bake is the same array and the call's record, untouched; a bake
       by a lean pipeline would say "baked by the first lean pipeline", the control's prewarm below.) */
    const BTBHGPULeanDetailStatus after = status_of(device);
    printf("after the call: the nine made no bake: the same array %d, the record \"%.40s...\" kept %d\n",
        (int)(device->lean_detail_texture == array), after.message,
        (int)(strcmp(after.message, before.message) == 0 && after.milliseconds == before.milliseconds));
    (void)fflush(stdout);
    assert(device->lean_detail_texture == array && strcmp(after.message, before.message) == 0);
    assert(after.milliseconds == before.milliseconds);

    /* A tier switch on a live window: lean, full, lean: nothing of the bake's, the same picture. (Review 1: this can't
       show the hold, since a live window's runtime keeps the array without the call too: the control's "lean after
       full" is 0 as well. What shows it is the window closed and a new window's lean frame, below.) */
    uint8_t *first = drawn(&smoke, CALL_PRESENT, true, true, NULL);
    free(drawn(&smoke, CALL_PRESENT, false, true, NULL));
    uint8_t *second = drawn(&smoke, CALL_PRESENT, true, true, NULL);
    lazy_take(smoke.window, &lazy);
    printf("a live window's tier switch: lean, full, lean: %u of the bake's objects; the second lean frame %u texels "
        "apart from the first (as without the call)\n", lazy_bake_objects(&lazy),
        texels_apart(first, second, TEXELS));
    (void)fflush(stdout);
    assert(lazy_bake_objects(&lazy) == 0u && texels_apart(first, second, TEXELS) == 0u);
    free(second);

    /* Every window and target view gone: the device keeps the array (its own hold: users 1). */
    assert(device->lean_detail_users == 4u);
    close_window(&smoke);
    const BTBHGPULeanDetailStatus held = status_of(device);
    printf("the hold: the window closed: the array kept %d, users %u, held %u, by the device %u\n",
        (int)(device->lean_detail_texture == array), device->lean_detail_users, held.held, held.held_by_device);
    (void)fflush(stdout);
    assert(device->lean_detail_texture == array && device->lean_detail_users == 1u);
    assert(held.held == 1u && held.held_by_device == 1u && held.source == BTBH_GPU_LEAN_DETAIL_BAKED);

    /* A new window's lean frame: nothing of the bake's, the same picture, the same array and the bake's record (the
       control without the call bakes again here: check_rebake_control). */
    SmokeWindow later = open_window(device, "BTBH lean detail bake smoke: a later window");
    uint8_t *again = drawn(&later, CALL_PRESENT, true, true, NULL);
    lazy_take(later.window, &lazy);
    const BTBHGPULeanDetailStatus later_status = status_of(device);
    printf("the hold: a new window's lean frame: %u of the bake's objects among %u entries; %u texels apart from the "
        "first window's; the same array %d, the bake's record kept %d\n", lazy_bake_objects(&lazy), lazy.count,
        texels_apart(again, first, TEXELS), (int)(device->lean_detail_texture == array),
        (int)(later_status.milliseconds == before.milliseconds));
    (void)fflush(stdout);
    assert(lazy_bake_objects(&lazy) == 0u && lazy.count > 0u && texels_apart(again, first, TEXELS) == 0u);
    assert(device->lean_detail_texture == array && device->lean_detail_users == 2u);
    assert(later_status.milliseconds == before.milliseconds && strcmp(later_status.message, before.message) == 0);
    free(first);
    free(again);
    close_window(&later);
    assert(device->lean_detail_texture == array && device->lean_detail_users == 1u);
}

/* The hold's control: a device without the call bakes again once its last lean runtime has gone. */
static void check_rebake_control(void) {
    static LazyLog lazy;
    BTBHGPUDevice *device = must_device(0u);
    SmokeWindow first = open_window(device, "BTBH lean detail bake smoke: rebake control");
    free(drawn(&first, CALL_PRESENT, true, true, NULL));
    lazy_take(first.window, &lazy);
    const uint32_t first_objects = lazy_bake_objects(&lazy);
    free(drawn(&first, CALL_PRESENT, false, true, NULL));
    free(drawn(&first, CALL_PRESENT, true, true, NULL));
    lazy_take(first.window, &lazy);
    const uint32_t switch_objects = lazy_bake_objects(&lazy);
    close_window(&first);
    const SDL_GPUTexture *released = device->lean_detail_texture;
    SmokeWindow second = open_window(device, "BTBH lean detail bake smoke: rebake control, again");
    free(drawn(&second, CALL_PRESENT, true, true, NULL));
    lazy_take(second.window, &lazy);
    const uint32_t second_objects = lazy_bake_objects(&lazy);
    printf("the hold's control, without the call: the first lean frame made %u of the bake's objects, lean after full "
        "%u; the window closed, the array %p; the next window's lean frame made %u\n", first_objects, switch_objects,
        (const void *)released, second_objects);
    (void)fflush(stdout);
    assert(first_objects >= 4u && switch_objects == 0u && released == NULL && second_objects >= 4u);
    close_window(&second);
    /* A prewarm, nothing holding the array: it bakes (what "no bake" after the call is checked against). */
    assert(device->lean_detail_texture == NULL);
    SmokeWindow third = open_window(device, "BTBH lean detail bake smoke: rebake control, a prewarm");
    uint32_t made = 0u;
    (void)drawn(&third, CALL_PREWARM, true, true, &made);
    const BTBHGPULeanDetailStatus warmed = status_of(device);
    printf("the hold's control: a prewarm with nothing holding the array made %u, the array %s; \"%.40s...\"\n", made,
        device->lean_detail_texture != NULL ? "baked" : "not baked", warmed.message);
    (void)fflush(stdout);
    assert(device->lean_detail_texture != NULL && warmed.source == BTBH_GPU_LEAN_DETAIL_BAKED);
    assert(starts_with(warmed.message, "baked by the first lean pipeline in "));
    close_window(&third);
    end_device(device);
}

/* Refused, then the call, then the same call again: each of the nine on an explicit device of its own, beside a twin
   without the flag that makes the same calls but the refused one (its bake by the call too). */
static void check_retry(uint32_t which, const Reference *reference) {
    static LazyLog lazy;
    static LazyLog twin_lazy;
    BTBHGPUDevice *device = must_device((uint64_t)BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT);
    BTBHGPUDevice *twin_device = must_device(0u);
    SmokeWindow smoke = open_window(device, "BTBH lean detail bake smoke: a retry");
    SmokeWindow twin = open_window(twin_device, "BTBH lean detail bake smoke: a retry's twin");
    const uint32_t lines = refusal_lines;
    char what[160];
    (void)snprintf(what, sizeof(what), "the retry of %s", call_names[which]);
    expect_refused(&smoke, which, true, true, what);
    /* (Another device's first refusal is logged again.) */
    assert(refusal_lines - lines == 1u);
    Snapshot snapshot = snapshot_take(&smoke);
    (void)bake_now(device);
    (void)bake_now(twin_device);
    const SDL_GPUTexture *array = device->lean_detail_texture;
    /* (The call needs no window: it changed nothing of it, nor its lazy log.) */
    assert(window_unchanged(&snapshot, &smoke));
    lazy_take(smoke.window, &lazy);
    assert(lazy.count == 0u);
    uint32_t made = 0u;
    uint32_t twin_made = 0u;
    uint8_t *pixels = drawn(&smoke, which, true, true, &made);
    uint8_t *twin_pixels = drawn(&twin, which, true, true, &twin_made);
    lazy_take(smoke.window, &lazy);
    lazy_take(twin.window, &twin_lazy);
    /* (The snapshot's control: the retry changed the window.) */
    const bool changed = !window_unchanged(&snapshot, &smoke);
    snapshot_free(&snapshot);
    const BTBHGPULeanDetailStatus status = status_of(device);
    if (pixels != NULL) {
        const uint32_t apart = texels_apart(pixels, reference->lean[which], TEXELS);
        const uint32_t twin_apart = texels_apart(pixels, twin_pixels, TEXELS);
        printf("%s: the retry drew, %u texels apart from the implicit device's frame, %u from the twin's; its lazy log "
            "%u entries (the twin's %u, the same %d); refused_calls %u; the window changed %d\n", what, apart,
            twin_apart, lazy.count, twin_lazy.count, (int)lazy_same(&lazy, &twin_lazy), status.refused_calls,
            (int)changed);
        (void)fflush(stdout);
        assert(apart == 0u && twin_apart == 0u);
        assert(lazy.count > 0u && lazy_same(&lazy, &twin_lazy));
    } else {
        printf("%s: the retry made %u (the twin's %u); its lazy log %u entries (the twin's %u, the same %d); "
            "refused_calls %u; the window changed %d\n", what, made, twin_made, lazy.count, twin_lazy.count,
            (int)lazy_same(&lazy, &twin_lazy), status.refused_calls, (int)changed);
        (void)fflush(stdout);
        assert(made > 0u && made == twin_made && lazy_same(&lazy, &twin_lazy));
        /* The frame it warms: the implicit device's picture, what the twin's frame makes, nothing of the bake's. */
        const uint32_t frame = frame_of[which];
        uint8_t *after = drawn(&smoke, frame, true, true, NULL);
        uint8_t *twin_after = drawn(&twin, frame, true, true, NULL);
        lazy_take(smoke.window, &lazy);
        lazy_take(twin.window, &twin_lazy);
        const uint32_t apart = texels_apart(after, reference->lean[frame], TEXELS);
        printf("%s: the frame after it (%s): %u texels apart from the implicit device's, %u from the twin's; its lazy "
            "log %u entries (the twin's %u, the same %d), %u of the bake's\n", what, call_names[frame], apart,
            texels_apart(after, twin_after, TEXELS), lazy.count, twin_lazy.count, (int)lazy_same(&lazy, &twin_lazy),
            lazy_bake_objects(&lazy));
        (void)fflush(stdout);
        assert(apart == 0u && texels_apart(after, twin_after, TEXELS) == 0u);
        assert(lazy_same(&lazy, &twin_lazy) && lazy_bake_objects(&lazy) == 0u);
        free(after);
        free(twin_after);
    }
    assert(status.refused_calls == 1u && status.held == 1u && status.held_by_device == 1u && changed);
    /* (No bake by the retry: the call's array and record.) */
    assert(device->lean_detail_texture == array);
    assert(starts_with(status.message, "baked by btbh_gpu_device_bake_lean_detail in "));
    assert(status_of(twin_device).refused_calls == 0u);
    free(pixels);
    free(twin_pixels);
    close_window(&smoke);
    close_window(&twin);
    end_device(device);
    end_device(twin_device);
}

/* The call's refusals, on an explicit device: each leaves it holding nothing and still refusing; a control (the post
   vertex shader under another name bakes, on a device of its own); then the right paths bake. Then its shutdown. */
static void check_errors(const Reference *reference) {
    BTBHGPUDevice *device = must_device((uint64_t)BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT);
    SmokeWindow smoke = open_window(device, "BTBH lean detail bake smoke: errors");
    BTBHGPULeanDetailStatus status;
    const BTBHGPULeanDetailBake good = good_bake();
    BTBHGPULeanDetailBake bake;
    char missing[1024];
    char missing_vertex[1024];
    char renamed_vertex[1024];
    char long_path[1100];
    memset(long_path, 'a', sizeof(long_path) - 1u);
    long_path[sizeof(long_path) - 1u] = '\0';
    /* (Each named as the shipped file, in a folder that isn't there.) */
    (void)snprintf(missing, sizeof(missing), "%s/missing/production_detail_bake.frag%s", BTBH_GPU_SMOKE_SHADER_DIR,
        SMOKE_SHADER_EXTENSION);
    (void)snprintf(missing_vertex, sizeof(missing_vertex), "%s/missing/production_post.vert%s",
        BTBH_GPU_SMOKE_SHADER_DIR, SMOKE_SHADER_EXTENSION);
    /* (The control's post vertex shader: production_post.vert's bytes under another name, beside the shader folder.) */
    (void)snprintf(renamed_vertex, sizeof(renamed_vertex), "%s/../btbh_lean_detail_bake_smoke_renamed_post%s",
        BTBH_GPU_SMOKE_SHADER_DIR, SMOKE_SHADER_EXTENSION);
    {
        size_t size = 0u;
        void *bytes = SDL_LoadFile(shader_paths[9], &size);
        assert(bytes != NULL && size > 0u);
        assert(SDL_SaveFile(renamed_vertex, bytes, size));
        SDL_free(bytes);
    }
    typedef struct Case {
        const char *what;
        BTBHGPUResult result;
        const char *needle;
    } Case;
    enum { CASES = 16 };
    static const Case cases[CASES] = {
        {"a NULL bake", BTBH_GPU_INVALID_ARGUMENT, "the bake is NULL"},
        {"reserved0", BTBH_GPU_INVALID_ARGUMENT, "reserved0 and reserved must be zero"},
        {"reserved[3]", BTBH_GPU_INVALID_ARGUMENT, "reserved0 and reserved must be zero"},
        {"an invalid format", BTBH_GPU_INVALID_ARGUMENT, "shader_format is 0, neither"},
        {"an unknown format", BTBH_GPU_INVALID_ARGUMENT, "shader_format is 7, neither"},
        {"the other backend's format", BTBH_GPU_INVALID_ARGUMENT, ", which this device's backend ("},
        {"a cache_path", BTBH_GPU_INVALID_ARGUMENT, "cache_path is RFC 0031's phase 2"},
        {"no bake shader path", BTBH_GPU_INVALID_ARGUMENT, "bake_fragment_shader_path is NULL or empty"},
        {"an empty bake shader path", BTBH_GPU_INVALID_ARGUMENT, "bake_fragment_shader_path is NULL or empty"},
        {"a bake shader path too long", BTBH_GPU_INVALID_ARGUMENT, "bake_fragment_shader_path is too long"},
        {"no post vertex shader path", BTBH_GPU_INVALID_ARGUMENT, "post_vertex_shader_path is NULL or empty"},
        {"another file as the bake shader", BTBH_GPU_INVALID_ARGUMENT,
            "bake_fragment_shader_path's file isn't production_detail_bake.frag" SMOKE_SHADER_EXTENSION " (the lean "
            "surface detail's bake shader in the format given): production_post.vert" SMOKE_SHADER_EXTENSION},
        {"the control: the post vertex shader under another name", BTBH_GPU_OK,
            "baked by btbh_gpu_device_bake_lean_detail in "},
        {"a missing bake shader", BTBH_GPU_INVALID_ARGUMENT,
            ": production_detail_bake.frag" SMOKE_SHADER_EXTENSION ", the lean surface detail's bake shader, "
            "is missing or empty: "},
        {"a missing post vertex shader", BTBH_GPU_INVALID_ARGUMENT,
            ": production_post.vert" SMOKE_SHADER_EXTENSION ", the post vertex shader, is missing or empty: "},
        {"a NULL status, a NULL bake", BTBH_GPU_INVALID_ARGUMENT, NULL},
    };
    for (uint32_t index = 0u; index < CASES; ++index) {
        bake = good;
        const BTBHGPULeanDetailBake *given = &bake;
        BTBHGPULeanDetailStatus *out = &status;
        BTBHGPUDevice *target = device;
        switch (index) {
            case 0: given = NULL; break;
            case 1: bake.reserved0 = 1u; break;
            case 2: bake.reserved[3] = 1u; break;
            case 3: bake.shader_format = BTBH_GPU_SHADER_FORMAT_INVALID; break;
            case 4: bake.shader_format = (BTBHGPUShaderFormat)7; break;
            /* (Review 1: SPIR-V on Metal, a metallib on Vulkan: SDL would assert on it in a debug device.) */
            case 5: bake.shader_format = SMOKE_SHADER_FORMAT == BTBH_GPU_SHADER_FORMAT_SPIRV ?
                BTBH_GPU_SHADER_FORMAT_METALLIB : BTBH_GPU_SHADER_FORMAT_SPIRV; break;
            case 6: bake.cache_path = "lean_detail.bin"; break;
            case 7: bake.bake_fragment_shader_path = NULL; break;
            case 8: bake.bake_fragment_shader_path = ""; break;
            case 9: bake.bake_fragment_shader_path = long_path; break;
            case 10: bake.post_vertex_shader_path = NULL; break;
            /* (Review 1: a file that is there, with another shader's name: refused by the name, never read.) */
            case 11: bake.bake_fragment_shader_path = shader_paths[9]; break;
            /* (The delta review: the post vertex shader's name is the host's, as the frames take it. A control, on an
               explicit device of its own: the right bytes under another name bake.) */
            case 12:
                bake.post_vertex_shader_path = renamed_vertex;
                target = must_device((uint64_t)BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT);
                break;
            case 13: bake.bake_fragment_shader_path = missing; break;
            case 14: bake.post_vertex_shader_path = missing_vertex; break;
            default: given = NULL; out = NULL; break;
        }
        memset(&status, 0xcd, sizeof(status));
        const BTBHGPUResult result = btbh_gpu_device_bake_lean_detail(target, given, out);
        printf("errors: %s: %d (%s)\n", cases[index].what, (int)result, out != NULL ? status.message : "no status");
        (void)fflush(stdout);
        assert(result == cases[index].result);
        if (target != device) {
            assert(starts_with(status.message, cases[index].needle));
            assert(status.source == BTBH_GPU_LEAN_DETAIL_BAKED && status.held == 1u && status.held_by_device == 1u);
            assert(status.bytes == BAKED_BYTES && status.explicit_mode == 1u && status.refused_calls == 0u);
            assert(status_reserved_zero(&status));
            uint8_t *baked = read_array(target);
            uint8_t *implicit = read_array(reference->device);
            size_t apart = 0u;
            for (size_t byte = 0u; byte < BAKED_BYTES; ++byte) {
                apart += baked[byte] != implicit[byte] ? 1u : 0u;
            }
            printf("errors: the control's array against the implicit device's: %zu of %u bytes apart\n", apart,
                BAKED_BYTES);
            (void)fflush(stdout);
            assert(apart == 0u);
            free(baked);
            free(implicit);
            end_device(target);
        } else if (out != NULL) {
            assert(strstr(status.message, cases[index].needle) != NULL);
            assert(starts_with(status.message, "btbh_gpu_device_bake_lean_detail: "));
            assert(status.source == BTBH_GPU_LEAN_DETAIL_NONE && status.held == 0u && status.held_by_device == 0u);
            assert(status.bytes == 0u && status.milliseconds == 0.0 && status.explicit_mode == 1u);
            assert(status_reserved_zero(&status));
            /* (The status call: the device's last outcome, this one.) */
            assert(strcmp(status_of(device).message, status.message) == 0);
        }
        if (index == 13u || index == 14u) {
            /* (Named first, then the path: whole, or as much as the message's 255 characters kept, in a long build
               folder such as the Mac's TMPDIR.) */
            assert(smoke_message_names(status.message, sizeof(status.message), index == 13u ? missing :
                missing_vertex));
        }
        assert(device->lean_detail_texture == NULL && device->lean_detail_users == 0u &&
            !device->lean_detail_device_held);
    }
    (void)SDL_RemovePath(renamed_vertex);
    /* Still refusing: a lean render is refused (the device's first refusal: logged). */
    const uint32_t lines = refusal_lines;
    expect_refused(&smoke, CALL_RENDER, true, true, "errors, after them");
    assert(refusal_lines - lines == 1u);
    /* The right paths (cache_path "" is none): baked; the render draws, the count kept. */
    bake = good;
    bake.cache_path = "";
    memset(&status, 0xcd, sizeof(status));
    assert(btbh_gpu_device_bake_lean_detail(device, &bake, &status) == BTBH_GPU_OK);
    assert(status.source == BTBH_GPU_LEAN_DETAIL_BAKED && status.held_by_device == 1u && status.refused_calls == 1u);
    free(drawn(&smoke, CALL_RENDER, true, true, NULL));
    assert(device->lean_detail_refused_calls == 1u);
    printf("errors: then the right paths: BAKED, and a lean render draws\n");
    (void)fflush(stdout);
    close_window(&smoke);
    /* The status call's refusals, and both calls on a device shut down. */
    memset(&status, 0xcd, sizeof(status));
    assert(btbh_gpu_device_lean_detail_status(NULL, &status) == BTBH_GPU_INVALID_ARGUMENT);
    assert(btbh_gpu_device_lean_detail_status(device, NULL) == BTBH_GPU_INVALID_ARGUMENT);
    memset(&status, 0xcd, sizeof(status));
    assert(btbh_gpu_device_bake_lean_detail(NULL, &good, &status) == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(status.message, "the device is NULL or shut down") != NULL && status.source ==
        BTBH_GPU_LEAN_DETAIL_NONE);
    btbh_gpu_device_shutdown(device);
    memset(&status, 0xcd, sizeof(status));
    assert(btbh_gpu_device_bake_lean_detail(device, &good, &status) == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(status.message, "the device is NULL or shut down") != NULL);
    assert(btbh_gpu_device_lean_detail_status(device, &status) == BTBH_GPU_INVALID_ARGUMENT);
    assert(!device->lean_detail_device_held && device->lean_detail_texture == NULL);
    btbh_gpu_device_destroy(device);
    printf("errors: the status call's refusals; a device shut down refuses both calls\n");
    (void)fflush(stdout);
}

/* Without the flag: the call first (baked and held; the first lean frame bakes nothing); and the call after a lean
   frame's bake (HELD, then held past the window). */
static void check_without_flag(const Reference *reference) {
    static LazyLog lazy;
    BTBHGPUDevice *device = must_device(0u);
    const BTBHGPULeanDetailStatus status = bake_now(device);
    assert(status.source == BTBH_GPU_LEAN_DETAIL_BAKED && status.held_by_device == 1u && status.explicit_mode == 0u);
    SmokeWindow smoke = open_window(device, "BTBH lean detail bake smoke: no flag, the call first");
    uint8_t *pixels = drawn(&smoke, CALL_PRESENT, true, true, NULL);
    lazy_take(smoke.window, &lazy);
    printf("without the flag, the call first: BAKED, held by the device; the first lean frame made %u of the bake's "
        "objects, %u texels apart from the implicit device's\n", lazy_bake_objects(&lazy),
        texels_apart(pixels, reference->lean[CALL_PRESENT], TEXELS));
    (void)fflush(stdout);
    assert(lazy_bake_objects(&lazy) == 0u && texels_apart(pixels, reference->lean[CALL_PRESENT], TEXELS) == 0u);
    free(pixels);
    close_window(&smoke);
    assert(device->lean_detail_texture != NULL && device->lean_detail_users == 1u);
    end_device(device);

    /* The call after a lean frame's bake: HELD; the window closed, the device keeps it. */
    device = must_device(0u);
    smoke = open_window(device, "BTBH lean detail bake smoke: no flag, the call after a lean frame");
    free(drawn(&smoke, CALL_PRESENT, true, true, NULL));
    const SDL_GPUTexture *array = device->lean_detail_texture;
    assert(array != NULL && device->lean_detail_users == 1u && !device->lean_detail_device_held);
    const BTBHGPULeanDetailStatus held = bake_now(device);
    assert(held.source == BTBH_GPU_LEAN_DETAIL_HELD && held.milliseconds == 0.0 && held.held_by_device == 1u);
    assert(device->lean_detail_texture == array && device->lean_detail_users == 2u);
    close_window(&smoke);
    printf("without the flag, the call after a lean frame's bake: HELD; the window closed, the array kept %d (users "
        "%u)\n", (int)(device->lean_detail_texture == array), device->lean_detail_users);
    (void)fflush(stdout);
    assert(device->lean_detail_texture == array && device->lean_detail_users == 1u);
    end_device(device);
}

int main(void) {
    set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    for (int index = 0; index < 11; ++index) {
        if (!SDL_GetPathInfo(shader_paths[index], NULL)) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return SMOKE_SKIP;
        }
    }
    if (!SDL_GetPathInfo(bake_shader_path, NULL)) {
        fprintf(stderr, "skipped: no shader %s\n", bake_shader_path);
        return SMOKE_SKIP;
    }
    /* (Unbuffered: a failed assert keeps the lines before it.) */
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_LEAN");
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_LOG_LAZY_CREATION");
    /* (No upload staging pool: it goes to one device at a time, and a retry's device and its twin must make the same
       things. Frames are the same to the byte with or without it.) */
    assert(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_UPLOAD_STAGING_BUDGET", "0", true));
    SDL_GetLogOutputFunction(&sdl_output, &sdl_output_data);
    SDL_SetLogOutputFunction(log_output, NULL);
    /* (The video subsystem the smoke's own, for the whole run: the devices overlap, and a device that started it quits
       it at its shutdown, under the others' windows.) */
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        fprintf(stderr, "skipped: no video (%s)\n", SDL_GetError());
        return SMOKE_SKIP;
    }
    BTBHGPUDeviceReport report;
    BTBHGPUDevice *probe = make_device(0u, &report);
    if (probe == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", report.message);
        return SMOKE_SKIP;
    }
    end_device(probe);

    check_flags();
    /* (First, before any other bake: the call's stdout line is the process's first.) */
    BTBHGPUDevice *device = must_device((uint64_t)BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT);
    check_refusals(device);
    check_call(device);
    Reference reference = make_reference();
    check_full(&reference);
    check_array(device, &reference);
    check_after(device, &reference);
    end_device(device);
    check_rebake_control();
    for (uint32_t which = 0u; which < CALLS; ++which) {
        check_retry(which, &reference);
    }
    check_errors(&reference);
    check_without_flag(&reference);
    end_reference(&reference);
    SDL_SetLogOutputFunction(sdl_output, sdl_output_data);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    printf("lean detail bake smoke passed\n");
    return 0;
}
