/* A lost swapchain surface (0.24.1). Android destroys a window's surface when the app goes to the background, and SDL
 * 3.4's Vulkan backend can then fail every later swapchain acquire; the renderer skips such a frame (OK, and
 * btbh_gpu_window_frame_skipped says so; present_clear's report too) and, at the next frame's start, releases the
 * window from the GPU device and claims it again, which makes a new surface, and gives the new swapchain what the
 * window had set. This PC can't lose a surface: test hooks make an acquire fail with Vulkan's VK_ERROR_SURFACE_LOST_KHR
 * message (or another), or return no image as SDL 3.4.6+ does when vkAcquireNextImageKHR meets the loss, make the
 * claim fail or be undone as SDL 3.4.2's 0 x 0 claim was, and make the new surface refuse HDR. What follows is real:
 * SDL releases the desktop window and claims it again mid-run, and the frames after it draw. Where SDL 3.4.22's Vulkan
 * backend runs (64-bit), SDL's own swapchain is read from its window data: the present mode, the composition and the
 * image count it really has, not only what the renderer asked for.
 * - Two shown windows, the same frames on each (a moving camera, FSR 3, simulated HDR10, whose output the test reads
 *   back), IMMEDIATE where the window has it, 3 frames in flight (SDL's own default is 2). The second one's surface is
 *   lost at frame 2 of 6: frame 2 is skipped (OK, the query 1, 0 x 0, the scene's work submitted); frame 3 releases and
 *   claims the window again and draws, and frames 3 to 5 are the untouched window's byte for byte (the presented frame
 *   and the simulated HDR10 output). SDL's swapchain then has the present mode and as many images as before.
 * - present_clear's acquire: the frame skipped (the window report's swapchain_skipped and the query), then made
 *   again; a window in HDR10 whose new surface doesn't offer it goes to SDR with the fallback LOST, SDL's lists asked
 *   again. The host's SDL error survives. A failure that isn't a loss ("Failed to recreate Vulkan surface!", or no
 *   error at all with a stale loss left as SDL's error) fails the present and loses nothing; after SDL's failed re-make
 *   every present fails without asking SDL.
 * - The host's SDL error, 700 characters: whole after a normal present, a loss's skipped frame and the recovery.
 * - Real HDR10 where SDL offers it (this PC: FORCE with the OS's HDR off): SDL's swapchain is HDR10 again after the
 *   loss, and the window's HDR state unchanged.
 * - Minimized and hidden: the frames are skipped with OK, nothing is tried, and the bound's count starts again; then
 *   the window shows and the next frame makes the surface again; a present mode set meanwhile is taken then.
 * - A loss that persists with the window shown (every try makes the surface, every acquire loses it): one try a frame,
 *   the frames skipped up to BTBH_GPU_SWAPCHAIN_LOST_FRAME_LIMIT (60), then an error each frame (the canvas's
 *   BTBH_GPU_WINDOW_FAILURE), until an acquire succeeds.
 * - A loss where every try fails (the claim): the window stays released across frames, which draw their offscreen
 *   work; a present refused after its frame start tried counts once; the setters and the HDR state on it; a hidden
 *   period starts the count again; at the bound the error names the last try; a restore that fails releases the window
 *   again; a try that works takes what was set meanwhile; and a window destroyed while released.
 * - A claim SDL doesn't keep: no further try (each frame counts) until the window has been minimized.
 * - SDL's re-make flags (SDL 3.4.6+ sets them where vkAcquireNextImageKHR or vkQueuePresentKHR meets the loss; the
 *   smoke sets them in SDL's window data, alone or with the hook's no image): never SDL's own re-make. An acquire's
 *   loss is skipped and made again at the next frame, a present's at the next frame's start (which draws), a present
 *   mode set meanwhile kept for it, a loss between a scene and its canvas skipped by the acquire; no image without
 *   the flags (a 0 x 0 surface) and a minimized window's frames lose nothing; with the flags unread (an SDL the
 *   renderer doesn't know), no image for a window that can show is the loss; after SDL's own failed re-make SDL isn't
 *   asked again (its surface, swapchain and flags untouched while every present fails) and the flag isn't taken. An HDR
 *   switch set meanwhile is kept, SDL not asked, and the next frame makes the surface in it (where SDL offers HDR10).
 *   Another window claimed meanwhile leaves the flagged one to the renderer, which makes it at its next frame. The
 *   renderer reads SDL's flag on the pinned SDL (else the smoke fails).
 * - Android's background (the window read as Android): minimized or hidden, SDL isn't asked and the frames are
 *   skipped, SDL's surface, swapchain and flags untouched (a present's loss before the pause included); the first
 *   frame that shows releases and claims the window and draws.
 * - The renderer's line, through SDL_Log, once a process, with the frames skipped.
 * It needs a GPU and the production shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_version.h>
#include <SDL3/SDL_video.h>

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMOKE_SKIP 77
#define INSTANCE_FLOATS 24u
#define INSTANCE_COUNT 7u
#define WINDOW_WIDTH 160u
#define WINDOW_HEIGHT 96u
#define SAID "BTBH_GPU swapchain:"
#define HOST_ERROR "the host's own error"

#if defined(__APPLE__)
#define SMOKE_SHADER_EXTENSION ".metallib"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_METALLIB
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_SHADER_EXTENSION ".spv"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_SPIRV
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

/* SDL's window data (below) is SDL 3.4.22's Vulkan one, as far as its size (3.4.2's, the same fields). Another SDL
   fails the build, so that a bump can't silently stop the smoke reading it: check SDL_gpu_vulkan.c's WindowData, then
   move this version and the renderer's own BTBH_GPU_SDL_WINDOW_HEAD_LAST (btbh_gpu_internal.h). It is read on 64-bit
   (Vulkan's surface and swapchain handles are pointers there) where the device is Vulkan. */
#if !(SDL_MAJOR_VERSION == 3 && SDL_MINOR_VERSION == 4 && SDL_MICRO_VERSION == 22)
#error "btbh_gpu_surface_lost_smoke reads SDL 3.4.22's Vulkan window data: check its layout for this SDL"
#endif
#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
#define SMOKE_READS_SDL 1
#else
#define SMOKE_READS_SDL 0
#endif

static const char *const shader_names[14] = {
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
    "production_canvas.vert",
    "production_canvas.frag",
    "production_canvas_textured.frag",
};
static char shader_paths[14][1024];

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *cube;
    uint32_t width;
    uint32_t height;
} SmokeWindow;

/* The renderer's once-a-process line goes through SDL_Log (logcat on Android): counted here, then passed on. */
static SDL_LogOutputFunction default_log_output;
static void *default_log_userdata;
static uint32_t said_count;
static char said_line[1024];

static void SDLCALL capture_log(void *userdata, int category, SDL_LogPriority priority, const char *message) {
    (void)userdata;
    if (message != NULL && strncmp(message, SAID, strlen(SAID)) == 0) {
        said_count += 1u;
        (void)snprintf(said_line, sizeof(said_line), "%s", message);
    }
    if (default_log_output != NULL) {
        default_log_output(default_log_userdata, category, priority, message);
    }
}

/* SDL 3.4.22's Vulkan window data, as far as its size (SDL_gpu_vulkan.c:673-699; 3.4.2's 668-694, the same fields),
   kept as the window property "SDL.internal.gpu.vulkan.data" while SDL holds the window claimed. */
typedef struct SmokeVulkanWindowData {
    SDL_Window *window;
    void *renderer;
    int refcount;
    SDL_GPUSwapchainComposition swapchain_composition;
    SDL_GPUPresentMode present_mode;
    bool needs_swapchain_recreate;
    bool needs_surface_recreate;
    Uint32 swapchain_create_width;
    Uint32 swapchain_create_height;
    void *surface;
    void *swapchain;
    int format;
    int color_space;
    int swizzle[4];
    bool using_fallback_format;
    void *texture_containers;
    Uint32 image_count;
    Uint32 width;
    Uint32 height;
} SmokeVulkanWindowData;

/* SDL's window data for a window, or NULL: not Vulkan on 64-bit, or SDL holds none for it (released). On Vulkan the
   SDL linked must be the one compiled against (loudly). */
static SmokeVulkanWindowData *sdl_data(BTBHGPUWindow *window) {
#if SMOKE_READS_SDL
    const char *driver = SDL_GetGPUDeviceDriver(window->device->gpu);
    if (driver == NULL || strcmp(driver, "vulkan") != 0) {
        return NULL;
    }
    assert(SDL_GetVersion() == SDL_VERSION);
    return (SmokeVulkanWindowData *)SDL_GetPointerProperty(
        SDL_GetWindowProperties(btbh_gpu_window_sdl_window(window)), "SDL.internal.gpu.vulkan.data", NULL);
#else
    (void)window;
    return NULL;
#endif
}

/* SDL's state after vkAcquireNextImageKHR or vkQueuePresentKHR met VK_ERROR_SURFACE_LOST_KHR (SDL 3.4.6+, 3939fb0 and
   SDL_gpu_vulkan.c:10896-10900): both re-make flags set; nothing else changes until SDL's next acquire. */
static void flag_sdl(BTBHGPUWindow *window) {
    SmokeVulkanWindowData *data = sdl_data(window);
    assert(data != NULL && data->window == btbh_gpu_window_sdl_window(window) && data->refcount == 1);
    data->needs_surface_recreate = true;
    data->needs_swapchain_recreate = true;
}

/* SDL's own swapchain for a window. read false: not SDL 3.4.22's Vulkan on 64-bit, nothing read. claimed false: SDL
   holds no window data for it (released). */
typedef struct SmokeSDLSwapchain {
    bool read;
    bool claimed;
    SDL_GPUPresentMode present_mode;
    SDL_GPUSwapchainComposition composition;
    uint32_t image_count;
} SmokeSDLSwapchain;

static SmokeSDLSwapchain sdl_swapchain(BTBHGPUWindow *window) {
    SmokeSDLSwapchain out;
    memset(&out, 0, sizeof(out));
#if SMOKE_READS_SDL
    const char *driver = SDL_GetGPUDeviceDriver(window->device->gpu);
    if (driver == NULL || strcmp(driver, "vulkan") != 0) {
        return out;
    }
    out.read = true;
    SDL_Window *sdl_window = btbh_gpu_window_sdl_window(window);
    const SmokeVulkanWindowData *data = sdl_data(window);
    if (data == NULL) {
        return out;
    }
    /* (The layout's checks: the fields the smoke knows otherwise.) */
    int width = 0;
    int height = 0;
    assert(SDL_GetWindowSizeInPixels(sdl_window, &width, &height));
    assert(data->window == sdl_window && data->refcount == 1);
    assert(data->swapchain_create_width == (Uint32)width && data->swapchain_create_height == (Uint32)height);
    assert(data->width == (Uint32)width && data->height == (Uint32)height);
    assert((int)data->present_mode >= 0 && (int)data->present_mode <= 2);
    assert((int)data->swapchain_composition >= 0 && (int)data->swapchain_composition <= 3);
    assert(data->surface != NULL && data->swapchain != NULL && data->texture_containers != NULL);
    assert(data->image_count >= 1u && data->image_count <= 16u);
    out.claimed = true;
    out.present_mode = data->present_mode;
    out.composition = data->swapchain_composition;
    out.image_count = data->image_count;
#else
    (void)window;
#endif
    return out;
}

static SDL_GPUPresentMode sdl_present_mode(BTBHGPUPresentMode mode) {
    return mode == BTBH_GPU_PRESENT_MODE_IMMEDIATE
        ? SDL_GPU_PRESENTMODE_IMMEDIATE
        : (mode == BTBH_GPU_PRESENT_MODE_MAILBOX ? SDL_GPU_PRESENTMODE_MAILBOX : SDL_GPU_PRESENTMODE_VSYNC);
}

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

/* A right-handed look-at with a perspective (ortho 0) or orthographic (ortho: half height) projection, depth 0..1. */
static void look_at(const float eye[3], const float centre[3], float ortho, float out[16], float right[3],
    float up_out[3]) {
    float forward[3] = { centre[0] - eye[0], centre[1] - eye[1], centre[2] - eye[2] };
    normalize3(forward);
    const float world_up[3] = { 0.0f, 1.0f, 0.0f };
    float side[3];
    cross3(forward, world_up, side);
    normalize3(side);
    float up[3];
    cross3(side, forward, up);
    float view[16] = {
        side[0], up[0], -forward[0], 0.0f,
        side[1], up[1], -forward[1], 0.0f,
        side[2], up[2], -forward[2], 0.0f,
        -dot3(side, eye), -dot3(up, eye), dot3(forward, eye), 1.0f,
    };
    float projection[16];
    memset(projection, 0, sizeof(projection));
    const float near_plane = 0.1f;
    const float far_plane = 60.0f;
    if (ortho > 0.0f) {
        projection[0] = 1.0f / ortho;
        projection[5] = 1.0f / ortho;
        projection[10] = -1.0f / (far_plane - near_plane);
        projection[14] = -near_plane / (far_plane - near_plane);
        projection[15] = 1.0f;
    } else {
        const float aspect = (float)WINDOW_WIDTH / (float)WINDOW_HEIGHT;
        const float f = 1.0f / tanf(0.5f);
        projection[0] = f / aspect;
        projection[5] = f;
        projection[10] = far_plane / (near_plane - far_plane);
        projection[11] = -1.0f;
        projection[14] = near_plane * far_plane / (near_plane - far_plane);
    }
    multiply(projection, view, out);
    if (right != NULL) {
        memcpy(right, side, sizeof(side));
        memcpy(up_out, up, sizeof(up));
    }
}

static BTBHGPUSceneLighting smoke_lighting(void) {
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
    const float sun[3] = { 4.0f, 10.0f, 3.0f };
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    lighting.directional_x = -sun[0];
    lighting.directional_y = -sun[1];
    lighting.directional_z = -sun[2];
    look_at(sun, centre, 8.0f, lighting.directional_shadow_view_projection, NULL, NULL);
    lighting.directional_shadow_enabled = 1u;
    lighting.directional_shadow_softness = 1.0f;
    return lighting;
}

/* ACES and FSR 3 from two thirds of the drawable size (its history carries from frame to frame). */
static BTBHGPUScenePost smoke_post(void) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_ACES;
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR3;
    post.temporal_camera_near = 0.1f;
    post.temporal_camera_far = 60.0f;
    post.temporal_vertical_fov = 1.0f;
    post.temporal_frame_seconds = 1.0f / 60.0f;
    post.temporal_meters_per_unit = 1.0f;
    return post;
}

static BTBHGPUSceneGeometryBatch cube_batch(const SmokeWindow *smoke, uint32_t first, uint32_t count) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = smoke->cube;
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
    batch.cull_mode = BTBH_GPU_SCENE_CULL_BACK;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    batch.spot_shadow_visible = 1u;
    return batch;
}

static void put_instance(float out[INSTANCE_FLOATS], float x, float y, float z, float sx, float sy, float sz,
    float red, float green, float blue) {
    memset(out, 0, INSTANCE_FLOATS * sizeof(float));
    out[0] = sx;
    out[5] = sy;
    out[10] = sz;
    out[12] = x;
    out[13] = y;
    out[14] = z;
    out[15] = 1.0f;
    out[16] = red;
    out[17] = green;
    out[18] = blue;
    out[19] = 1.0f;
}

/* The ground, four lit boxes and two unlit emissive ones (an orange one at about 3, a white one at 12: highlights). */
static void smoke_instances(float out[INSTANCE_COUNT][INSTANCE_FLOATS]) {
    put_instance(out[0], 0.0f, -0.05f, 0.0f, 10.0f, 0.1f, 10.0f, 0.55f, 0.6f, 0.5f);
    put_instance(out[1], -2.0f, 0.75f, -1.5f, 1.2f, 1.5f, 1.2f, 0.7f, 0.68f, 0.62f);
    put_instance(out[2], 2.2f, 1.0f, -2.0f, 1.0f, 2.0f, 1.4f, 0.9f, 0.88f, 0.85f);
    put_instance(out[3], -1.8f, 0.5f, 2.0f, 1.5f, 1.0f, 1.0f, 0.9f, 0.3f, 0.2f);
    put_instance(out[4], 1.4f, 0.4f, 1.6f, 0.8f, 0.8f, 0.8f, 0.2f, 0.5f, 0.9f);
    put_instance(out[5], 0.2f, 0.6f, 0.4f, 0.9f, 0.9f, 0.9f, 3.0f, 2.2f, 1.0f);
    put_instance(out[6], -0.6f, 0.5f, 1.0f, 0.6f, 0.8f, 0.6f, 12.0f, 12.0f, 12.0f);
}

static BTBHGPUCustomMesh *create_cube(BTBHGPUWindow *window) {
    static const float faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 },
    };
    float vertices[24][24];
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
        const uint32_t wound[6] = { base, base + 2u, base + 1u, base, base + 3u, base + 2u };
        memcpy(&indices[face * 6u], wound, sizeof(wound));
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create_ex(window, vertices, (uint32_t)sizeof(vertices), 24u,
        indices, 36u, 0u, &report);
    if (mesh == NULL) {
        fprintf(stderr, "cube: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
}

static void set_env(const char *name, const char *value) {
    if (value == NULL) {
        (void)SDL_unsetenv_unsafe(name);
    } else {
        (void)SDL_setenv_unsafe(name, value, 1);
    }
}

/* A shown window (the canvas needs a swapchain image), claimed with `present_mode` asked for. The claim reads
   BTBH_GPU_HDR_SIMULATE and BTBH_GPU_ALLOWED_FRAMES_IN_FLIGHT: set them before. */
static SmokeWindow open_window(BTBHGPUDevice *device, const char *title, BTBHGPUPresentMode present_mode) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    const BTBHGPUWindowDescriptor descriptor = {
        .title = title,
        .width = WINDOW_WIDTH,
        .height = WINDOW_HEIGHT,
        .hidden = 0u,
        .high_pixel_density = 0u,
        .present_mode = (uint8_t)present_mode,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    smoke.window = btbh_gpu_window_create(&descriptor, &report);
    assert(smoke.window != NULL);
    assert(btbh_gpu_window_claim(device, smoke.window, &report) == BTBH_GPU_OK);
    smoke.width = report.drawable_width;
    smoke.height = report.drawable_height;
    smoke.cube = create_cube(smoke.window);
    return smoke;
}

/* Frame `frame`'s scene: the camera turns a little each frame. */
static BTBHGPUResult present_scene(SmokeWindow *smoke, uint32_t frame) {
    float view_projection[16];
    float right[3];
    float up[3];
    const float angle = 0.6f + 0.04f * (float)frame;
    const float eye[3] = { 6.0f * sinf(angle), 3.5f, 6.0f * cosf(angle) };
    const float centre[3] = { 0.0f, 0.4f, 0.0f };
    look_at(eye, centre, 0.0f, view_projection, right, up);
    const BTBHGPUSceneLighting lighting = smoke_lighting();
    const BTBHGPUScenePost post = smoke_post();
    float instances[INSTANCE_COUNT][INSTANCE_FLOATS];
    smoke_instances(instances);
    BTBHGPUSceneGeometryBatch batches[2];
    batches[0] = cube_batch(smoke, 0u, 5u);
    batches[1] = cube_batch(smoke, 5u, 2u);
    batches[1].unlit_enabled = 1u;
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_present_instances(smoke->window, shader_paths[0],
        shader_paths[1], shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6],
        shader_paths[7], shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT,
        smoke->width * 2u / 3u, smoke->height * 2u / 3u, view_projection, right, up, eye, &lighting, &post,
        &instances[0][0], INSTANCE_COUNT, INSTANCE_COUNT, batches, 2u, 30u, 50u, 80u, 255u, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "scene: %s\n", report.message);
    }
    return result;
}

static BTBHGPUResult canvas(SmokeWindow *smoke, BTBHGPUCanvasReport *report) {
    BTBHGPUCanvasPass pass;
    memset(&pass, 0, sizeof(pass));
    memset(report, 0xff, sizeof(*report));
    return btbh_gpu_window_canvas_present(smoke->window, shader_paths[11], shader_paths[12], shader_paths[13],
        SMOKE_SHADER_FORMAT, NULL, 0u, NULL, 0u, &pass, 1u, report);
}

/* A frame: the scene, then the canvas (with the presented frame kept for a read-back when `read`). */
static BTBHGPUResult frame(SmokeWindow *smoke, uint32_t index, bool read, BTBHGPUCanvasReport *report) {
    assert(present_scene(smoke, index) == BTBH_GPU_OK);
    if (read) {
        btbh_gpu_window_request_presented_frame_readback(smoke->window);
    }
    const BTBHGPUResult result = canvas(smoke, report);
    if (result != BTBH_GPU_OK) {
        printf("canvas: %s\n", report->message);
    }
    return result;
}

static uint8_t *read_rgba8(SmokeWindow *smoke) {
    const uint32_t size = smoke->width * smoke->height * 4u;
    uint8_t *pixels = malloc(size);
    assert(pixels != NULL);
    BTBHGPUCanvasReport report;
    assert(btbh_gpu_window_readback_presented_frame(smoke->window, pixels, size, &report) == BTBH_GPU_OK);
    assert(report.drawable_width == smoke->width && report.drawable_height == smoke->height);
    return pixels;
}

/* btbh_gpu_window_frame_skipped (0.24.1): the window's last present (canvas or present_clear) skipped its frame for a
   lost surface. The canvas report keeps 0.24.0's layout, so this is the canvas's way to know. */
static bool skipped(const SmokeWindow *smoke) {
    return btbh_gpu_window_frame_skipped(smoke->window) != 0u;
}

/* The simulated HDR10 swapchain (RGB10A2 words), raw. */
static uint8_t *read_output(SmokeWindow *smoke) {
    const uint32_t capacity = smoke->width * smoke->height * 8u;
    uint8_t *raw = malloc(capacity);
    assert(raw != NULL);
    uint32_t width = 0u;
    uint32_t height = 0u;
    uint32_t bytes_per_pixel = 0u;
    assert(btbh_gpu_window_readback_hdr_output(smoke->window, raw, capacity, &width, &height, &bytes_per_pixel) ==
        BTBH_GPU_OK);
    assert(width == smoke->width && height == smoke->height && bytes_per_pixel == 4u);
    return raw;
}

static uint32_t differing_bytes(const uint8_t *a, const uint8_t *b, uint32_t count) {
    uint32_t differing = 0u;
    for (uint32_t index = 0u; index < count; ++index) {
        differing += a[index] != b[index] ? 1u : 0u;
    }
    return differing;
}

static BTBHGPUWindowHDRState hdr_state(SmokeWindow *smoke) {
    BTBHGPUWindowHDRState state;
    assert(btbh_gpu_window_hdr_state(smoke->window, &state) == BTBH_GPU_OK);
    return state;
}

static void force_hdr(SmokeWindow *smoke) {
    BTBHGPUWindowHDRSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.mode = BTBH_GPU_HDR_MODE_FORCE;
    settings.paper_white_nits = 203.0f;
    settings.peak_nits = 1000.0f;
    BTBHGPUWindowHDRState state;
    assert(btbh_gpu_window_set_hdr(smoke->window, &settings, &state) == BTBH_GPU_OK);
    assert(state.active == 1u && state.composition == BTBH_GPU_SWAPCHAIN_HDR10_ST2084);
}

/* Real HDR10 (FORCE, the composition named), where SDL offers it. */
static BTBHGPUWindowHDRState force_hdr10(SmokeWindow *smoke) {
    BTBHGPUWindowHDRSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.mode = BTBH_GPU_HDR_MODE_FORCE;
    settings.composition = (uint8_t)BTBH_GPU_SWAPCHAIN_HDR10_ST2084;
    BTBHGPUWindowHDRState state;
    assert(btbh_gpu_window_set_hdr(smoke->window, &settings, &state) == BTBH_GPU_OK);
    assert(state.active == 1u && state.composition == BTBH_GPU_SWAPCHAIN_HDR10_ST2084);
    return state;
}

static bool offers_hdr10(const SmokeWindow *smoke) {
    return SDL_WindowSupportsGPUSwapchainComposition(smoke->window->device->gpu,
        btbh_gpu_window_sdl_window(smoke->window), SDL_GPU_SWAPCHAINCOMPOSITION_HDR10_ST2084);
}

static void show(SmokeWindow *smoke, bool shown) {
    SDL_Window *sdl_window = btbh_gpu_window_sdl_window(smoke->window);
    assert(shown ? SDL_ShowWindow(sdl_window) : SDL_HideWindow(sdl_window));
    (void)SDL_SyncWindow(sdl_window);
    SDL_PumpEvents();
}

/* Two windows, the same frames; the second's surface lost at frame 2: skipped, made again at frame 3, which and every
   frame after it is the untouched window's to the byte; SDL's swapchain as before. */
static void check_recovery(BTBHGPUDevice *device) {
    set_env("BTBH_GPU_HDR_SIMULATE", "hdr10");
    SmokeWindow untouched = open_window(device, "surface lost smoke: untouched", BTBH_GPU_PRESENT_MODE_IMMEDIATE);
    SmokeWindow lost = open_window(device, "surface lost smoke: lost", BTBH_GPU_PRESENT_MODE_IMMEDIATE);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    assert(untouched.width == lost.width && untouched.height == lost.height);
    force_hdr(&untouched);
    force_hdr(&lost);
    BTBHGPUWindow *window = lost.window;
    SDL_GPUDevice *gpu = window->device->gpu;
    SDL_Window *sdl_window = btbh_gpu_window_sdl_window(window);
    const BTBHGPUPresentMode present_mode = window->present_mode;
    const SDL_GPUTextureFormat format = SDL_GetGPUSwapchainTextureFormat(gpu, sdl_window);
    const bool immediate = SDL_WindowSupportsGPUPresentMode(gpu, sdl_window, SDL_GPU_PRESENTMODE_IMMEDIATE);
    assert(present_mode == (immediate ? BTBH_GPU_PRESENT_MODE_IMMEDIATE : BTBH_GPU_PRESENT_MODE_VSYNC));
    assert(untouched.window->present_mode == present_mode);
    assert(format == window->sdr_format);
    /* SDL's swapchain before: the mode the renderer set, and the images 3 frames in flight ask for (SDL's own default,
       2, would ask for fewer). Simulated HDR: SDL's swapchain is SDR. */
    const SmokeSDLSwapchain before = sdl_swapchain(window);
    if (before.read) {
        assert(before.claimed && before.present_mode == sdl_present_mode(present_mode));
        assert(before.composition == SDL_GPU_SWAPCHAINCOMPOSITION_SDR && before.image_count >= 3u);
    }
    const uint32_t pixels = lost.width * lost.height * 4u;
    for (uint32_t index = 0u; index < 6u; ++index) {
        const bool read = index >= 3u;
        BTBHGPUCanvasReport report;
        assert(frame(&untouched, index, read, &report) == BTBH_GPU_OK);
        assert(!skipped(&untouched) && report.drawable_width == untouched.width);
        if (index == 2u) {
            btbh_gpu_window_set_surface_lost_test(window, 1u);
        }
        assert(frame(&lost, index, read, &report) == BTBH_GPU_OK);
        if (index == 2u) {
            /* Skipped: OK, nothing presented, the scene's work submitted; the surface waits for the next frame. */
            assert(skipped(&lost) && report.drawable_width == 0u && report.drawable_height == 0u);
            assert(window->surface_lost && window->surface_lost_count == 1u && window->surface_skipped_frames == 1u);
            assert(window->surface_recreate_attempts == 0u && !window->surface_released);
            assert(strstr(window->surface_error, "VK_ERROR_SURFACE_LOST_KHR") != NULL);
            /* (A read-back doesn't present: it leaves the answer as it is.) */
            uint8_t *last = read_rgba8(&untouched);
            free(last);
            assert(skipped(&lost) && !skipped(&untouched));
            printf("frame 2: skipped with OK, btbh_gpu_window_frame_skipped 1, %u x %u\n", report.drawable_width,
                report.drawable_height);
            continue;
        }
        assert(!skipped(&lost) && report.drawable_width == lost.width);
        if (index == 3u) {
            /* Released from the GPU device and claimed again at this frame's start: one try, it took. */
            assert(!window->surface_lost && !window->surface_released);
            assert(window->surface_recreate_attempts == 1u && window->surface_recreate_count == 1u);
            assert(window->surface_skipped_frames == 0u && window->surface_shown_failures == 0u);
        }
        if (read) {
            uint8_t *expected = read_rgba8(&untouched);
            uint8_t *got = read_rgba8(&lost);
            uint8_t *expected_output = read_output(&untouched);
            uint8_t *got_output = read_output(&lost);
            const uint32_t frame_differs = differing_bytes(expected, got, pixels);
            const uint32_t output_differs = differing_bytes(expected_output, got_output, pixels);
            printf("frame %u: %u of %u bytes of the presented frame and %u of the HDR10 output differ from the "
                "untouched window's\n", index, frame_differs, pixels, output_differs);
            assert(frame_differs == 0u && output_differs == 0u);
            free(expected);
            free(got);
            free(expected_output);
            free(got_output);
        }
    }
    /* What the window had set, on the new swapchain: the present mode (SDL's claim takes VSYNC), the format, HDR (its
       state and frames: simulated, so SDL's swapchain stays SDR), and SDL's own swapchain: that mode, and as many
       images as before (the frames in flight are SDL's device setting, which the release keeps). */
    BTBHGPUWindowReport window_report;
    memset(&window_report, 0, sizeof(window_report));
    assert(btbh_gpu_window_set_present_mode(window, window->requested_present_mode, &window_report) == BTBH_GPU_OK);
    assert(window_report.present_mode == present_mode && window->present_mode == present_mode);
    assert(SDL_GetGPUSwapchainTextureFormat(gpu, sdl_window) == format);
    assert(SDL_WindowSupportsGPUPresentMode(gpu, sdl_window, SDL_GPU_PRESENTMODE_IMMEDIATE) == immediate);
    const SmokeSDLSwapchain after = sdl_swapchain(window);
    const SmokeSDLSwapchain reference_swapchain = sdl_swapchain(untouched.window);
    if (after.read) {
        assert(after.claimed && after.present_mode == sdl_present_mode(present_mode));
        assert(after.composition == SDL_GPU_SWAPCHAINCOMPOSITION_SDR);
        assert(after.image_count == before.image_count && after.image_count == reference_swapchain.image_count);
        printf("recovery: SDL's swapchain present mode %d, %u images, as before the loss (3 frames in flight)\n",
            (int)after.present_mode, after.image_count);
    } else {
        printf("recovery: SDL's swapchain not read here (not SDL 3.4.22's Vulkan on 64-bit)\n");
    }
    const BTBHGPUWindowHDRState state = hdr_state(&lost);
    const BTBHGPUWindowHDRState reference = hdr_state(&untouched);
    assert(state.active == 1u && state.composition == BTBH_GPU_SWAPCHAIN_HDR10_ST2084);
    assert(state.fallback == BTBH_GPU_HDR_FALLBACK_NONE && state.switch_count == reference.switch_count);
    assert(state.frame_format == BTBH_GPU_TEXTURE_FORMAT_RGBA16_FLOAT);
    assert(state.swapchain_format == reference.swapchain_format);
    printf("recovery: present mode %d, SDL format %d, HDR10 (simulated) active, after %u try\n", (int)present_mode,
        (int)format, window->surface_recreate_attempts);
    btbh_gpu_window_destroy(untouched.window);
    btbh_gpu_window_destroy(lost.window);
}

static BTBHGPUResult clear(SmokeWindow *smoke, BTBHGPUWindowReport *report) {
    memset(report, 0xff, sizeof(*report));
    const BTBHGPUResult result = btbh_gpu_window_present_clear(smoke->window, 18u, 52u, 86u, 255u, report);
    if (result != BTBH_GPU_OK) {
        printf("present_clear: %s\n", report->message);
    }
    return result;
}

/* present_clear's acquire; a new surface that doesn't offer the window's HDR composition (the test hook where SDL
   offers HDR10 here, else a window set as in HDR10, which SDL doesn't offer); the host's SDL error; failures that
   aren't a loss. */
static void check_present_clear(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "surface lost smoke: present_clear", BTBH_GPU_PRESENT_MODE_VSYNC);
    BTBHGPUWindow *window = smoke.window;
    SDL_GPUDevice *gpu = window->device->gpu;
    SDL_Window *sdl_window = btbh_gpu_window_sdl_window(window);
    BTBHGPUWindowReport report;
    assert(clear(&smoke, &report) == BTBH_GPU_OK && report.swapchain_skipped == 0u && !skipped(&smoke));
    const bool hdr10 = offers_hdr10(&smoke);
    if (hdr10) {
        (void)force_hdr10(&smoke);
        assert(clear(&smoke, &report) == BTBH_GPU_OK && report.composition == BTBH_GPU_SWAPCHAIN_HDR10_ST2084);
    }
    /* The loss's frame: skipped, the host's error left as it was. */
    (void)SDL_SetError("%s", HOST_ERROR);
    btbh_gpu_window_set_surface_lost_test(window, 1u);
    assert(clear(&smoke, &report) == BTBH_GPU_OK);
    /* (The report's field and the query agree.) */
    assert(report.swapchain_skipped == 1u && skipped(&smoke) && report.claimed == 1u && window->surface_lost);
    assert(strcmp(SDL_GetError(), HOST_ERROR) == 0);
    if (hdr10) {
        btbh_gpu_window_set_surface_hdr_refusal_test(window, true);
    } else {
        /* As a real HDR10 window whose new surface doesn't offer it (SDL offers none here). */
        window->hdr_settings.mode = BTBH_GPU_HDR_MODE_FORCE;
        window->hdr_active = true;
        window->hdr_composition = BTBH_GPU_SWAPCHAIN_HDR10_ST2084;
        window->composition = BTBH_GPU_SWAPCHAIN_HDR10_ST2084;
    }
    /* (SDL's lists are asked again once the surface is back: a value SDL never gives, left from before the loss,
       goes.) */
    window->hdr_state.supported[SDL_GPU_SWAPCHAINCOMPOSITION_SDR_LINEAR] = 7u;
    assert(clear(&smoke, &report) == BTBH_GPU_OK);
    assert(report.swapchain_skipped == 0u && !skipped(&smoke) && report.composition == BTBH_GPU_SWAPCHAIN_SDR);
    assert(window->surface_recreate_count == 1u && !window->surface_lost);
    assert(SDL_GetGPUSwapchainTextureFormat(gpu, sdl_window) == window->sdr_format);
    assert(window->hdr_state.supported[SDL_GPU_SWAPCHAINCOMPOSITION_SDR_LINEAR] <= 1u);
    assert(strcmp(SDL_GetError(), HOST_ERROR) == 0);
    btbh_gpu_window_set_surface_hdr_refusal_test(window, false);
    const SmokeSDLSwapchain swapchain = sdl_swapchain(window);
    assert(!swapchain.read || (swapchain.claimed && swapchain.composition == SDL_GPU_SWAPCHAINCOMPOSITION_SDR));
    const BTBHGPUWindowHDRState state = hdr_state(&smoke);
    assert(state.active == 0u && state.composition == BTBH_GPU_SWAPCHAIN_SDR);
    assert(state.fallback == BTBH_GPU_HDR_FALLBACK_LOST && strstr(state.message, "doesn't offer") != NULL);
    printf("present_clear: skipped, made again; an HDR10 window the new surface doesn't offer (%s): %s\n",
        hdr10 ? "the test hook" : "SDL offers none here", state.message);
    assert(clear(&smoke, &report) == BTBH_GPU_OK && report.swapchain_skipped == 0u);
    /* Failures that aren't a loss fail the present as before, and lose nothing: an acquire that sets no error, with a
       stale loss left as SDL's error; SDL's own failed re-make of a surface (SDL destroyed it already: a release would
       destroy it again, and so would SDL's next acquire), after which every present fails without asking SDL. */
    (void)SDL_SetError("%s", "vkAcquireNextImageKHR VK_ERROR_SURFACE_LOST_KHR (a stale error)");
    btbh_gpu_window_set_acquire_failure_test(window, 1u, NULL);
    assert(clear(&smoke, &report) != BTBH_GPU_OK && !skipped(&smoke) && !window->surface_lost);
    assert(strstr(report.message, "set no error") != NULL && window->surface_lost_count == 1u);
    assert(clear(&smoke, &report) == BTBH_GPU_OK && report.swapchain_skipped == 0u);
    btbh_gpu_window_set_acquire_failure_test(window, 1u, "Failed to recreate Vulkan surface!");
    assert(clear(&smoke, &report) != BTBH_GPU_OK && !skipped(&smoke) && !window->surface_lost);
    assert(strstr(report.message, "Failed to recreate Vulkan surface!") != NULL && window->sdl_surface_stale);
    assert(clear(&smoke, &report) != BTBH_GPU_OK && !skipped(&smoke) && !window->surface_lost);
    assert(strstr(report.message, "SDL isn't asked for an image") != NULL && window->surface_lost_count == 1u);
    /* (The hook left SDL's real surface whole: the smoke takes the state back.) */
    window->sdl_surface_stale = false;
    assert(clear(&smoke, &report) == BTBH_GPU_OK && report.swapchain_skipped == 0u);
    printf("present_clear: an acquire with no error and SDL's failed re-make of a surface fail, nothing lost; after "
        "that re-make every present fails without asking SDL\n");
    btbh_gpu_window_destroy(window);
}

/* The host's SDL error, whole however long (0.24.0 left it untouched, and SDL's error has no length limit): after a
   present_clear, a scene and canvas frame, a loss's skipped frame, and the frame that makes the surface again. */
static void check_long_host_error(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "surface lost smoke: the host's long error", BTBH_GPU_PRESENT_MODE_VSYNC);
    char long_error[701];
    for (uint32_t index = 0u; index < 700u; ++index) {
        long_error[index] = (char)('a' + (int)(index % 26u));
    }
    long_error[700] = '\0';
    BTBHGPUWindowReport report;
    BTBHGPUCanvasReport canvas_report;
    (void)SDL_SetError("%s", long_error);
    assert(clear(&smoke, &report) == BTBH_GPU_OK && !skipped(&smoke));
    assert(strcmp(SDL_GetError(), long_error) == 0);
    /* (A window's first scene and canvas frames load their shaders, and SDL_ReadIO clears SDL's error at every read
       (SDL_iostream.c:1462), as in 0.24.0: the frames are checked from the second on.) */
    assert(frame(&smoke, 0u, false, &canvas_report) == BTBH_GPU_OK && !skipped(&smoke));
    (void)SDL_SetError("%s", long_error);
    assert(frame(&smoke, 1u, false, &canvas_report) == BTBH_GPU_OK && !skipped(&smoke));
    assert(strcmp(SDL_GetError(), long_error) == 0);
    btbh_gpu_window_set_surface_lost_test(smoke.window, 1u);
    assert(frame(&smoke, 2u, false, &canvas_report) == BTBH_GPU_OK && skipped(&smoke));
    assert(strcmp(SDL_GetError(), long_error) == 0);
    assert(frame(&smoke, 3u, false, &canvas_report) == BTBH_GPU_OK && !skipped(&smoke));
    assert(smoke.window->surface_recreate_count == 1u && strcmp(SDL_GetError(), long_error) == 0);
    printf("the host's SDL error, %u characters: whole after a present_clear, a frame, a skipped frame and the "
        "recovery\n", (unsigned)strlen(SDL_GetError()));
    SDL_ClearError();
    btbh_gpu_window_destroy(smoke.window);
}

/* Real HDR where SDL offers HDR10 for the window (this PC's NVIDIA does, with the OS's HDR off: FORCE takes it): the
   new swapchain is HDR10 again, SDL's own format says so, and the window's HDR state is unchanged. */
static void check_real_hdr(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "surface lost smoke: HDR10", BTBH_GPU_PRESENT_MODE_VSYNC);
    BTBHGPUWindow *window = smoke.window;
    SDL_GPUDevice *gpu = window->device->gpu;
    SDL_Window *sdl_window = btbh_gpu_window_sdl_window(window);
    if (!offers_hdr10(&smoke)) {
        printf("real HDR10: SDL offers no HDR10 here, not run\n");
        btbh_gpu_window_destroy(window);
        return;
    }
    BTBHGPUCanvasReport report;
    assert(frame(&smoke, 0u, false, &report) == BTBH_GPU_OK);
    const BTBHGPUWindowHDRState before = force_hdr10(&smoke);
    assert(SDL_GetGPUSwapchainTextureFormat(gpu, sdl_window) == SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM);
    assert(frame(&smoke, 1u, false, &report) == BTBH_GPU_OK && !skipped(&smoke));
    btbh_gpu_window_set_surface_lost_test(window, 1u);
    assert(frame(&smoke, 2u, false, &report) == BTBH_GPU_OK && skipped(&smoke));
    assert(frame(&smoke, 3u, true, &report) == BTBH_GPU_OK && !skipped(&smoke));
    assert(window->surface_recreate_count == 1u && !window->surface_lost);
    /* SDL's swapchain is HDR10 again (its claim made it SDR), and the frame drew into it. */
    assert(SDL_GetGPUSwapchainTextureFormat(gpu, sdl_window) == SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM);
    const SmokeSDLSwapchain swapchain = sdl_swapchain(window);
    assert(!swapchain.read ||
        (swapchain.claimed && swapchain.composition == SDL_GPU_SWAPCHAINCOMPOSITION_HDR10_ST2084));
    uint8_t *pixels = read_rgba8(&smoke);
    free(pixels);
    const BTBHGPUWindowHDRState after = hdr_state(&smoke);
    assert(after.active == 1u && after.composition == BTBH_GPU_SWAPCHAIN_HDR10_ST2084);
    assert(after.swapchain_format == BTBH_GPU_TEXTURE_FORMAT_RGB10A2_UNORM);
    assert(after.fallback == BTBH_GPU_HDR_FALLBACK_NONE && after.switch_count == before.switch_count);
    assert(window->composition == BTBH_GPU_SWAPCHAIN_HDR10_ST2084);
    printf("real HDR10: skipped, made again; SDL's swapchain RGB10A2 HDR10 again, the HDR state unchanged\n");
    btbh_gpu_window_destroy(window);
}

/* Minimized, then hidden: skipped with OK, nothing tried, the bound's count started again; shown again, the next frame
   makes the surface again (and takes a present mode set meanwhile). */
static void check_hidden(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "surface lost smoke: minimized", BTBH_GPU_PRESENT_MODE_IMMEDIATE);
    BTBHGPUWindow *window = smoke.window;
    BTBHGPUWindowReport report;
    assert(clear(&smoke, &report) == BTBH_GPU_OK);
    btbh_gpu_window_set_surface_lost_test(window, 1u);
    assert(clear(&smoke, &report) == BTBH_GPU_OK && report.swapchain_skipped == 1u && skipped(&smoke));
    assert(window->surface_shown_failures == 1u);
    BTBHGPUWindowReport state_report;
    assert(btbh_gpu_window_minimize(window, &state_report) == BTBH_GPU_OK && state_report.minimized == 1u);
    for (uint32_t index = 0u; index < 5u; ++index) {
        assert(clear(&smoke, &report) == BTBH_GPU_OK && report.swapchain_skipped == 1u && report.minimized == 1u);
        assert(skipped(&smoke));
    }
    /* A present mode set while the surface is lost: kept for the new swapchain. */
    assert(btbh_gpu_window_set_present_mode(window, BTBH_GPU_PRESENT_MODE_VSYNC, &state_report) == BTBH_GPU_OK);
    assert(window->requested_present_mode == BTBH_GPU_PRESENT_MODE_VSYNC);
    assert(btbh_gpu_window_restore(window, &state_report) == BTBH_GPU_OK && state_report.minimized == 0u);
    show(&smoke, false);
    for (uint32_t index = 0u; index < 5u; ++index) {
        assert(clear(&smoke, &report) == BTBH_GPU_OK && report.swapchain_skipped == 1u && report.hidden == 1u);
    }
    /* (Nothing tried, and the frames that couldn't try started the count again.) */
    assert(window->surface_recreate_attempts == 0u && window->surface_shown_failures == 0u);
    assert(window->surface_skipped_frames == 11u && window->surface_lost);
    show(&smoke, true);
    assert(clear(&smoke, &report) == BTBH_GPU_OK && report.swapchain_skipped == 0u && !skipped(&smoke));
    assert(window->surface_recreate_attempts == 1u && window->surface_recreate_count == 1u);
    assert(report.present_mode == BTBH_GPU_PRESENT_MODE_VSYNC && window->present_mode == BTBH_GPU_PRESENT_MODE_VSYNC);
    const SmokeSDLSwapchain swapchain = sdl_swapchain(window);
    assert(!swapchain.read || (swapchain.claimed && swapchain.present_mode == SDL_GPU_PRESENTMODE_VSYNC));
    printf("minimized and hidden: 10 frames skipped with OK and no try, the count started again; shown: made again at "
        "the next frame, VSYNC taken\n");
    btbh_gpu_window_destroy(window);
}

/* A loss that persists while the window is shown: every try makes the surface, every acquire loses it again. One try
   a frame, BTBH_GPU_SWAPCHAIN_LOST_FRAME_LIMIT frames skipped, then an error each frame; once the acquires work again,
   the next frame draws. */
static void check_persistent(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "surface lost smoke: persistent", BTBH_GPU_PRESENT_MODE_VSYNC);
    BTBHGPUWindow *window = smoke.window;
    BTBHGPUCanvasReport report;
    assert(frame(&smoke, 0u, false, &report) == BTBH_GPU_OK);
    btbh_gpu_window_set_surface_lost_test(window, UINT32_MAX);
    uint32_t frames = 0u;
    for (uint32_t index = 1u; index <= BTBH_GPU_SWAPCHAIN_LOST_FRAME_LIMIT; ++index) {
        assert(frame(&smoke, index, false, &report) == BTBH_GPU_OK && skipped(&smoke));
        assert(report.drawable_width == 0u && report.drawable_height == 0u);
        frames += 1u;
        /* (The first frame meets the loss; every later one tries once at its start.) */
        assert(window->surface_recreate_attempts == frames - 1u);
    }
    for (uint32_t index = 0u; index < 2u; ++index) {
        assert(frame(&smoke, 100u, false, &report) == BTBH_GPU_WINDOW_FAILURE);
        frames += 1u;
        /* (A failed present skipped nothing: the query says 0.) */
        assert(!skipped(&smoke) && strstr(report.message, "VK_ERROR_SURFACE_LOST_KHR") != NULL);
        assert(strstr(report.message, "wasn't made again in 60 frames that tried") != NULL);
        assert(window->surface_recreate_attempts == frames - 1u);
    }
    printf("persistent: %u frames skipped with OK, then an error: %s\n", BTBH_GPU_SWAPCHAIN_LOST_FRAME_LIMIT,
        report.message);
    btbh_gpu_window_set_surface_lost_test(window, 0u);
    assert(frame(&smoke, 101u, false, &report) == BTBH_GPU_OK && !skipped(&smoke));
    assert(btbh_gpu_window_frame_skipped(NULL) == 0u);
    frames += 1u;
    assert(window->surface_recreate_attempts == frames - 1u && window->surface_recreate_count == frames - 1u);
    assert(window->surface_shown_failures == 0u && window->surface_skipped_frames == 0u);
    assert(window->surface_failed_frames == 0u);
    printf("persistent: %u tries in %u frames, one a frame; the acquires working again, the next frame drew\n",
        window->surface_recreate_attempts, frames);
    btbh_gpu_window_destroy(window);
}

/* A loss where every try fails (the claim, by the test hook): the window stays released from the GPU device. */
static void check_claim_failure(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "surface lost smoke: the claim fails", BTBH_GPU_PRESENT_MODE_IMMEDIATE);
    BTBHGPUWindow *window = smoke.window;
    SDL_GPUDevice *gpu = window->device->gpu;
    SDL_Window *sdl_window = btbh_gpu_window_sdl_window(window);
    const bool hdr10 = offers_hdr10(&smoke);
    BTBHGPUCanvasReport report;
    assert(frame(&smoke, 0u, false, &report) == BTBH_GPU_OK && !skipped(&smoke));
    const SmokeSDLSwapchain before = sdl_swapchain(window);
    btbh_gpu_window_set_surface_lost_test(window, 1u);
    btbh_gpu_window_set_surface_claim_test(window, UINT32_MAX, false);
    /* 41 frames that try: the first meets the loss, each later one tries at its start and its claim fails. They are
       skipped, and draw their offscreen work (the scene's frame context from the formats from before the release). */
    uint32_t index = 1u;
    for (; index <= 41u; ++index) {
        assert(frame(&smoke, index, false, &report) == BTBH_GPU_OK && skipped(&smoke));
        assert(window->surface_recreate_attempts == index - 1u && window->surface_shown_failures == index);
        assert(window->surface_released == (index >= 2u) && window->surface_recreate_count == 0u);
    }
    assert(strcmp(window->surface_recreate_error, "SDL_ClaimWindowForGPUDevice: the claim failed (test)") == 0);
    const SmokeSDLSwapchain released = sdl_swapchain(window);
    assert(!released.read || !released.claimed);
    /* A present that fails after its frame start tried (the canvas refuses 0 passes): the try counts once, and the next
       frame neither tries nor counts (its acquire takes the try back). */
    BTBHGPUCanvasPass pass;
    memset(&pass, 0, sizeof(pass));
    BTBHGPUCanvasReport refused;
    assert(btbh_gpu_window_canvas_present(window, shader_paths[11], shader_paths[12], shader_paths[13],
        SMOKE_SHADER_FORMAT, NULL, 0u, NULL, 0u, &pass, 0u, &refused) == BTBH_GPU_INVALID_ARGUMENT);
    assert(window->surface_recreate_attempts == 41u && window->surface_shown_failures == 42u);
    assert(frame(&smoke, index, false, &report) == BTBH_GPU_OK && skipped(&smoke));
    index += 1u;
    assert(window->surface_recreate_attempts == 41u && window->surface_shown_failures == 42u);
    /* On the released window: the setters and the HDR state, taken for the new swapchain. */
    BTBHGPUWindowReport window_report;
    assert(btbh_gpu_window_set_present_mode(window, BTBH_GPU_PRESENT_MODE_VSYNC, &window_report) == BTBH_GPU_OK);
    assert(window->requested_present_mode == BTBH_GPU_PRESENT_MODE_VSYNC);
    (void)hdr_state(&smoke);
    /* Hidden: no try, and the bound's count starts again. */
    show(&smoke, false);
    for (uint32_t hidden = 0u; hidden < 10u; ++hidden, ++index) {
        assert(frame(&smoke, index, false, &report) == BTBH_GPU_OK && skipped(&smoke));
    }
    assert(window->surface_shown_failures == 0u && window->surface_recreate_attempts == 41u);
    show(&smoke, true);
    /* Shown: 60 frames that try, skipped; the next one fails, its error naming the last try. */
    for (uint32_t tried = 1u; tried <= BTBH_GPU_SWAPCHAIN_LOST_FRAME_LIMIT; ++tried, ++index) {
        assert(frame(&smoke, index, false, &report) == BTBH_GPU_OK && skipped(&smoke));
        assert(window->surface_shown_failures == tried);
    }
    assert(frame(&smoke, index, false, &report) == BTBH_GPU_WINDOW_FAILURE && !skipped(&smoke));
    index += 1u;
    assert(strstr(report.message, "VK_ERROR_SURFACE_LOST_KHR (test) (the window's swapchain surface is lost and "
        "wasn't made again in 60 frames that tried; the last try: SDL_ClaimWindowForGPUDevice: the claim failed "
        "(test))") != NULL);
    printf("the claim fails: 41 frames skipped, a present refused after its try (counted once), 10 hidden, 60 more "
        "after the count started again, then: %s\n", report.message);
    /* A restore that fails after a claim that works (the new swapchain's format isn't the claim's, as the test makes
       it): the window released again, the error naming that try. (present_clear: no scene in that format.) */
    btbh_gpu_window_set_surface_claim_test(window, 0u, false);
    const SDL_GPUTextureFormat sdr_format = window->sdr_format;
    window->sdr_format = sdr_format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM
        ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM
        : SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    BTBHGPUWindowReport clear_report;
    assert(clear(&smoke, &clear_report) != BTBH_GPU_OK && !skipped(&smoke));
    window->sdr_format = sdr_format;
    assert(window->surface_released && window->surface_lost && window->surface_recreate_count == 0u);
    assert(strstr(clear_report.message, "; the last try: restoring the swapchain: The swapchain made again is in SDL "
        "format") != NULL);
    const SmokeSDLSwapchain released_again = sdl_swapchain(window);
    assert(!released_again.read || !released_again.claimed);
    /* (Counted: the frames skipped with OK, and those that failed past the bound.) */
    assert(window->surface_skipped_frames == 41u + 1u + 10u + BTBH_GPU_SWAPCHAIN_LOST_FRAME_LIMIT);
    assert(window->surface_failed_frames == 2u);
    /* HDR10 forced on the released window, where SDL offers it. */
    if (hdr10) {
        (void)force_hdr10(&smoke);
    }
    /* A try that works: the frame draws, and SDL's swapchain has what was set meanwhile. */
    const uint32_t attempts = window->surface_recreate_attempts;
    assert(frame(&smoke, index, true, &report) == BTBH_GPU_OK && !skipped(&smoke));
    assert(report.drawable_width == smoke.width && report.drawable_height == smoke.height);
    assert(!window->surface_lost && !window->surface_released && window->surface_recreate_count == 1u);
    assert(window->surface_recreate_attempts == attempts + 1u && window->surface_shown_failures == 0u);
    assert(window->surface_skipped_frames == 0u && window->surface_failed_frames == 0u);
    assert(window->present_mode == BTBH_GPU_PRESENT_MODE_VSYNC);
    assert(SDL_GetGPUSwapchainTextureFormat(gpu, sdl_window) ==
        (hdr10 ? SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM : sdr_format));
    uint8_t *pixels = read_rgba8(&smoke);
    free(pixels);
    const SmokeSDLSwapchain after = sdl_swapchain(window);
    if (after.read) {
        assert(after.claimed && after.present_mode == SDL_GPU_PRESENTMODE_VSYNC);
        assert(after.composition ==
            (hdr10 ? SDL_GPU_SWAPCHAINCOMPOSITION_HDR10_ST2084 : SDL_GPU_SWAPCHAINCOMPOSITION_SDR));
        assert(after.image_count == before.image_count);
    }
    printf("the claim fails: a restore that fails releases again; then made again with VSYNC%s set while released\n",
        hdr10 ? " and HDR10" : "");
    /* Lost again, the claim failing: destroyed while released. */
    btbh_gpu_window_set_surface_lost_test(window, 1u);
    btbh_gpu_window_set_surface_claim_test(window, UINT32_MAX, false);
    assert(frame(&smoke, index + 1u, false, &report) == BTBH_GPU_OK && skipped(&smoke));
    assert(frame(&smoke, index + 2u, false, &report) == BTBH_GPU_OK && skipped(&smoke));
    assert(window->surface_released);
    btbh_gpu_window_destroy(window);
    printf("the claim fails: a window destroyed while released\n");
}

/* A claim SDL doesn't keep (as SDL 3.4.2's of a 0 x 0 surface, by the test hook): released, no further try, each frame
   counted, until the window has been minimized; then the next try. */
static void check_unkept_claim(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "surface lost smoke: the claim isn't kept", BTBH_GPU_PRESENT_MODE_VSYNC);
    BTBHGPUWindow *window = smoke.window;
    SDL_Window *sdl_window = btbh_gpu_window_sdl_window(window);
    BTBHGPUWindowReport report;
    assert(clear(&smoke, &report) == BTBH_GPU_OK);
    btbh_gpu_window_set_surface_lost_test(window, 1u);
    btbh_gpu_window_set_surface_claim_test(window, 1u, true);
    assert(clear(&smoke, &report) == BTBH_GPU_OK && skipped(&smoke));
    assert(clear(&smoke, &report) == BTBH_GPU_OK && skipped(&smoke));
    assert(window->surface_recreate_attempts == 1u && window->surface_claim_blocked && window->surface_released);
    assert(strstr(window->surface_recreate_error, "kept no swapchain") != NULL);
    const SmokeSDLSwapchain released = sdl_swapchain(window);
    assert(!released.read || !released.claimed);
    for (uint32_t index = 0u; index < 3u; ++index) {
        assert(clear(&smoke, &report) == BTBH_GPU_OK && skipped(&smoke));
    }
    assert(window->surface_recreate_attempts == 1u && window->surface_shown_failures == 5u);
    BTBHGPUWindowReport state_report;
    assert(btbh_gpu_window_minimize(window, &state_report) == BTBH_GPU_OK && state_report.minimized == 1u);
    assert(clear(&smoke, &report) == BTBH_GPU_OK && skipped(&smoke));
    assert(!window->surface_claim_blocked && window->surface_shown_failures == 0u);
    assert(btbh_gpu_window_restore(window, &state_report) == BTBH_GPU_OK && state_report.minimized == 0u);
    (void)SDL_SyncWindow(sdl_window);
    SDL_PumpEvents();
    assert(clear(&smoke, &report) == BTBH_GPU_OK && !skipped(&smoke) && report.swapchain_skipped == 0u);
    assert(window->surface_recreate_attempts == 2u && window->surface_recreate_count == 1u && !window->surface_lost);
    const SmokeSDLSwapchain after = sdl_swapchain(window);
    assert(!after.read || after.claimed);
    printf("a claim SDL doesn't keep: released, 3 frames without a try; minimized, then made again\n");
    btbh_gpu_window_destroy(window);
}

/* SDL's surface and swapchain handles for a window (NULL with no window data: not Vulkan, or released). */
static void *sdl_surface(BTBHGPUWindow *window) {
    const SmokeVulkanWindowData *data = sdl_data(window);
    return data != NULL ? data->surface : NULL;
}

static void *sdl_swapchain_handle(BTBHGPUWindow *window) {
    const SmokeVulkanWindowData *data = sdl_data(window);
    return data != NULL ? data->swapchain : NULL;
}

static bool sdl_flagged(BTBHGPUWindow *window) {
    const SmokeVulkanWindowData *data = sdl_data(window);
    return data != NULL && data->needs_surface_recreate && data->needs_swapchain_recreate;
}

/* SDL 3.4.22 bump, the desktop (review M1, L1, L2). SDL 3.4.6+ answers an acquire whose vkAcquireNextImageKHR met the
   loss with no image and both re-make flags set, and a present that met it with success and the same flags (the
   smoke sets them in SDL's window data: the state SDL leaves). SDL's own re-make would then make the new swapchain
   without retiring the old one (on this PC "vkCreateSwapchainKHR VK_ERROR_NATIVE_WINDOW_IN_USE_KHR", and every claim
   after it the same). The renderer takes the flag: SDL isn't asked, and its release and claim make the surface. With
   no flag, no image is a 0 x 0 surface's or a hidden window's: no loss. Where the flag can't be read (the test hook as
   an SDL the renderer doesn't know), no image for a window that can show is the loss, and for a minimized one not. */
static void check_sdl_flags(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "surface lost smoke: SDL's flags", BTBH_GPU_PRESENT_MODE_VSYNC);
    BTBHGPUWindow *window = smoke.window;
    BTBHGPUCanvasReport report;
    BTBHGPUWindowReport clear_report;
    BTBHGPUWindowReport state_report;
    assert(frame(&smoke, 0u, false, &report) == BTBH_GPU_OK && !skipped(&smoke));
    /* No image with no flag (a 0 x 0 surface's answer): a frame with no image, nothing lost; the next draws. */
    btbh_gpu_window_set_acquire_no_image_test(window, 1u, false, NULL);
    assert(frame(&smoke, 1u, false, &report) == BTBH_GPU_OK && !skipped(&smoke));
    assert(report.drawable_width == 0u && !window->surface_lost && window->surface_lost_count == 0u);
    assert(frame(&smoke, 2u, false, &report) == BTBH_GPU_OK && report.drawable_width == smoke.width);
    if (sdl_data(window) == NULL) {
        printf("SDL's flags: SDL's window data not read here (not Vulkan on 64-bit): the flag parts not run\n");
        btbh_gpu_window_destroy(window);
        return;
    }
    /* The renderer reads SDL's flag on this SDL (a bump past the versions it knows fails here). */
    assert(btbh_gpu_window_sdl_remake(window) == BTBH_GPU_SDL_REMAKE_NONE);
    /* An acquire's loss (3939fb0: no image and the flags): skipped, SDL not asked again; the next frame's start
       releases and claims (a new surface and swapchain), the flags gone with SDL's old window data, and it draws. */
    void *surface = sdl_surface(window);
    void *swapchain = sdl_swapchain_handle(window);
    btbh_gpu_window_set_acquire_no_image_test(window, 1u, false, flag_sdl);
    assert(frame(&smoke, 3u, false, &report) == BTBH_GPU_OK && skipped(&smoke));
    assert(report.drawable_width == 0u && window->surface_lost && window->surface_lost_count == 1u);
    assert(strstr(window->surface_error, "needsSurfaceRecreate") != NULL);
    assert(sdl_flagged(window) && sdl_surface(window) == surface && sdl_swapchain_handle(window) == swapchain);
    assert(frame(&smoke, 4u, true, &report) == BTBH_GPU_OK && !skipped(&smoke) && report.drawable_width == smoke.width);
    assert(!window->surface_lost && window->surface_recreate_count == 1u && !sdl_flagged(window));
    assert(sdl_surface(window) != NULL && sdl_swapchain_handle(window) != NULL);
    uint8_t *pixels = read_rgba8(&smoke);
    free(pixels);
    printf("SDL's flags: an acquire's loss (no image, the flags set) skipped; released and claimed at the next frame, "
        "which drew; SDL's flags gone\n");
    /* A present's loss (success and the flags): the next frame's start takes it and makes the surface; that frame
       draws (nothing skipped). The review's experiment A: SDL's own re-make would have failed here. */
    flag_sdl(window);
    assert(clear(&smoke, &clear_report) == BTBH_GPU_OK && clear_report.swapchain_skipped == 0u && !skipped(&smoke));
    assert(clear_report.drawable_width == smoke.width && window->surface_recreate_count == 2u);
    assert(window->surface_lost_count == 2u && !sdl_flagged(window) && sdl_surface(window) != NULL);
    assert(strstr(window->surface_error, "SDL flagged the surface lost") != NULL);
    printf("SDL's flags: a present's loss made again at the next frame's start, which drew\n");
    /* A present mode set between the loss and the next frame (experiment B: SDL's swapchain would be made over the
       old one): kept for the new swapchain, SDL not asked; the next frame makes the surface with it. */
    surface = sdl_surface(window);
    swapchain = sdl_swapchain_handle(window);
    flag_sdl(window);
    BTBHGPUWindowReport mode_report;
    assert(btbh_gpu_window_set_present_mode(window, BTBH_GPU_PRESENT_MODE_IMMEDIATE, &mode_report) == BTBH_GPU_OK);
    assert(window->surface_lost && sdl_flagged(window));
    assert(sdl_surface(window) == surface && sdl_swapchain_handle(window) == swapchain);
    assert(clear(&smoke, &clear_report) == BTBH_GPU_OK && clear_report.swapchain_skipped == 0u);
    assert(window->surface_recreate_count == 3u && !sdl_flagged(window));
    const bool immediate = SDL_WindowSupportsGPUPresentMode(window->device->gpu, btbh_gpu_window_sdl_window(window),
        SDL_GPU_PRESENTMODE_IMMEDIATE);
    const SmokeSDLSwapchain modes = sdl_swapchain(window);
    assert(modes.claimed && modes.present_mode ==
        (immediate ? SDL_GPU_PRESENTMODE_IMMEDIATE : SDL_GPU_PRESENTMODE_VSYNC));
    printf("SDL's flags: a present mode set meanwhile kept, SDL not asked; the surface made at the next frame with "
        "it\n");
    /* A loss flagged between a scene and its canvas present (no frame start of its own): the acquire's check skips. */
    assert(present_scene(&smoke, 5u) == BTBH_GPU_OK);
    flag_sdl(window);
    assert(canvas(&smoke, &report) == BTBH_GPU_OK && skipped(&smoke) && report.drawable_width == 0u);
    assert(frame(&smoke, 6u, false, &report) == BTBH_GPU_OK && !skipped(&smoke) && !sdl_flagged(window));
    assert(window->surface_recreate_count == 4u);
    /* A minimized window, its real acquires (no flag): no loss. */
    assert(btbh_gpu_window_minimize(window, &state_report) == BTBH_GPU_OK && state_report.minimized == 1u);
    for (uint32_t index = 0u; index < 3u; ++index) {
        assert(clear(&smoke, &clear_report) == BTBH_GPU_OK && clear_report.swapchain_skipped == 0u);
        assert(!window->surface_lost);
    }
    assert(btbh_gpu_window_restore(window, &state_report) == BTBH_GPU_OK);
    (void)SDL_SyncWindow(btbh_gpu_window_sdl_window(window));
    SDL_PumpEvents();
    assert(clear(&smoke, &clear_report) == BTBH_GPU_OK && !window->surface_lost && window->surface_lost_count == 4u);
    /* SDL's flags unread (as an SDL the renderer doesn't know): no image for a window that can show is the loss; for a
       minimized one it isn't. */
    btbh_gpu_window_set_sdl_data_unreadable_test(window, true);
    assert(btbh_gpu_window_sdl_remake(window) == BTBH_GPU_SDL_REMAKE_UNKNOWN);
    btbh_gpu_window_set_acquire_no_image_test(window, 1u, false, NULL);
    assert(clear(&smoke, &clear_report) == BTBH_GPU_OK && clear_report.swapchain_skipped == 1u);
    assert(strstr(window->surface_error, "SDL's flags unread") != NULL);
    assert(clear(&smoke, &clear_report) == BTBH_GPU_OK && clear_report.swapchain_skipped == 0u);
    assert(window->surface_recreate_count == 5u);
    assert(btbh_gpu_window_minimize(window, &state_report) == BTBH_GPU_OK && state_report.minimized == 1u);
    btbh_gpu_window_set_acquire_no_image_test(window, 1u, false, NULL);
    assert(clear(&smoke, &clear_report) == BTBH_GPU_OK && clear_report.swapchain_skipped == 0u);
    assert(!window->surface_lost);
    assert(btbh_gpu_window_restore(window, &state_report) == BTBH_GPU_OK);
    btbh_gpu_window_set_sdl_data_unreadable_test(window, false);
    btbh_gpu_window_set_acquire_no_image_test(window, 0u, false, NULL);
    /* SDL's own failed re-make (its error, the flags left set as SDL leaves them; the delta review's DL2): the present
       fails, and every one after it fails without asking SDL, whose acquire would destroy the surface again: SDL's
       surface, swapchain and flags stay as SDL left them through scene and canvas frames and present_clear; a present
       mode set meanwhile is kept, SDL not asked; the flag isn't taken as a loss (a release would destroy the surface
       again too). */
    (void)SDL_SyncWindow(btbh_gpu_window_sdl_window(window));
    SDL_PumpEvents();
    assert(clear(&smoke, &clear_report) == BTBH_GPU_OK);
    btbh_gpu_window_set_acquire_failure_test(window, 1u, "Failed to recreate Vulkan surface!");
    assert(clear(&smoke, &clear_report) != BTBH_GPU_OK && !window->surface_lost && window->sdl_surface_stale);
    flag_sdl(window);
    surface = sdl_surface(window);
    swapchain = sdl_swapchain_handle(window);
    assert(!btbh_gpu_window_take_sdl_remake(window) && !window->surface_lost);
    for (uint32_t index = 7u; index < 10u; ++index) {
        assert(frame(&smoke, index, false, &report) != BTBH_GPU_OK && !skipped(&smoke) && !window->surface_lost);
        assert(strstr(report.message, "SDL isn't asked for an image") != NULL);
        assert(clear(&smoke, &clear_report) != BTBH_GPU_OK && !skipped(&smoke) && !window->surface_lost);
        assert(sdl_flagged(window) && sdl_surface(window) == surface && sdl_swapchain_handle(window) == swapchain);
    }
    assert(btbh_gpu_window_set_present_mode(window, BTBH_GPU_PRESENT_MODE_VSYNC, &mode_report) == BTBH_GPU_OK);
    assert(sdl_flagged(window) && sdl_swapchain_handle(window) == swapchain);
    SmokeVulkanWindowData *data = sdl_data(window);
    assert(data->present_mode == modes.present_mode);
    /* (The hook left SDL's real surface whole: the smoke takes SDL's flags and the state back; the window draws.) */
    data->needs_surface_recreate = false;
    data->needs_swapchain_recreate = false;
    window->sdl_surface_stale = false;
    assert(clear(&smoke, &clear_report) == BTBH_GPU_OK && clear_report.swapchain_skipped == 0u);
    printf("SDL's flags: a loss flagged between a scene and its canvas skipped; a minimized window's frames no loss; "
        "unread flags: no image a loss when the window can show, not minimized; after SDL's own failed re-make every "
        "present fails without asking SDL (its surface, swapchain and flags untouched) and the flag isn't taken\n");
    btbh_gpu_window_destroy(window);
}

/* The delta review's DL3: an HDR switch between SDL's flags and the next frame (where SDL offers HDR10), as the
   present mode above: kept for the new swapchain, SDL not asked (its swapchain would be made over the old one); the
   next frame makes the surface in HDR10 and draws. Then back to SDR the same way. */
static void check_sdl_flags_hdr(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "surface lost smoke: SDL's flags and HDR", BTBH_GPU_PRESENT_MODE_VSYNC);
    BTBHGPUWindow *window = smoke.window;
    if (sdl_data(window) == NULL || !offers_hdr10(&smoke)) {
        printf("SDL's flags and an HDR switch: not run here (%s)\n",
            sdl_data(window) == NULL ? "not Vulkan on 64-bit" : "SDL offers no HDR10");
        btbh_gpu_window_destroy(window);
        return;
    }
    SDL_GPUDevice *gpu = window->device->gpu;
    SDL_Window *sdl_window = btbh_gpu_window_sdl_window(window);
    BTBHGPUCanvasReport report;
    assert(frame(&smoke, 0u, false, &report) == BTBH_GPU_OK && !skipped(&smoke));
    flag_sdl(window);
    void *surface = sdl_surface(window);
    void *swapchain = sdl_swapchain_handle(window);
    (void)force_hdr10(&smoke);
    assert(window->surface_lost && sdl_flagged(window));
    assert(sdl_surface(window) == surface && sdl_swapchain_handle(window) == swapchain);
    assert(sdl_data(window)->swapchain_composition == SDL_GPU_SWAPCHAINCOMPOSITION_SDR);
    assert(frame(&smoke, 1u, true, &report) == BTBH_GPU_OK && !skipped(&smoke));
    assert(window->surface_recreate_count == 1u && !window->surface_lost && !sdl_flagged(window));
    assert(SDL_GetGPUSwapchainTextureFormat(gpu, sdl_window) == SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM);
    const SmokeSDLSwapchain hdr = sdl_swapchain(window);
    assert(hdr.claimed && hdr.composition == SDL_GPU_SWAPCHAINCOMPOSITION_HDR10_ST2084);
    uint8_t *pixels = read_rgba8(&smoke);
    free(pixels);
    flag_sdl(window);
    surface = sdl_surface(window);
    swapchain = sdl_swapchain_handle(window);
    BTBHGPUWindowHDRSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.mode = BTBH_GPU_HDR_MODE_OFF;
    BTBHGPUWindowHDRState state;
    assert(btbh_gpu_window_set_hdr(window, &settings, &state) == BTBH_GPU_OK && state.active == 0u);
    assert(window->surface_lost && sdl_flagged(window));
    assert(sdl_surface(window) == surface && sdl_swapchain_handle(window) == swapchain);
    assert(sdl_data(window)->swapchain_composition == SDL_GPU_SWAPCHAINCOMPOSITION_HDR10_ST2084);
    assert(frame(&smoke, 2u, false, &report) == BTBH_GPU_OK && !skipped(&smoke));
    assert(window->surface_recreate_count == 2u && !window->surface_lost && !sdl_flagged(window));
    const SmokeSDLSwapchain sdr = sdl_swapchain(window);
    assert(sdr.claimed && sdr.composition == SDL_GPU_SWAPCHAINCOMPOSITION_SDR);
    assert(SDL_GetGPUSwapchainTextureFormat(gpu, sdl_window) == window->sdr_format);
    printf("SDL's flags and an HDR switch: HDR10 set meanwhile kept, SDL not asked (its swapchain SDR, its flags set); "
        "the surface made in HDR10 at the next frame, which drew; back to SDR the same way\n");
    btbh_gpu_window_destroy(window);
}

/* The delta review's DL1: another window's claim while one window's surface is flagged lost. SDL makes every claimed
   window's swapchain again when the frames in flight are set, and the flagged one's would be made over the old one (on
   this PC the claim failed and the flagged window died: experiment D); the renderer sets them at the device's first
   claim only (again only when they change). The claim works, the flagged window's SDL surface, swapchain and flags stay
   as SDL left them, and its next frame makes the surface and draws, with SDL's image count as before. */
static void check_other_claim(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "surface lost smoke: flagged", BTBH_GPU_PRESENT_MODE_VSYNC);
    BTBHGPUWindow *window = smoke.window;
    BTBHGPUWindowReport clear_report;
    assert(clear(&smoke, &clear_report) == BTBH_GPU_OK && clear_report.swapchain_skipped == 0u);
    if (sdl_data(window) == NULL) {
        printf("another window's claim: SDL's flags not set here (not Vulkan on 64-bit)\n");
        btbh_gpu_window_destroy(window);
        return;
    }
    const SmokeSDLSwapchain before = sdl_swapchain(window);
    flag_sdl(window);
    void *surface = sdl_surface(window);
    void *swapchain = sdl_swapchain_handle(window);
    SmokeWindow other = open_window(device, "surface lost smoke: the other window", BTBH_GPU_PRESENT_MODE_VSYNC);
    assert(sdl_flagged(window) && sdl_surface(window) == surface && sdl_swapchain_handle(window) == swapchain);
    assert(clear(&other, &clear_report) == BTBH_GPU_OK && clear_report.swapchain_skipped == 0u);
    assert(clear(&smoke, &clear_report) == BTBH_GPU_OK && clear_report.swapchain_skipped == 0u);
    assert(clear_report.drawable_width == smoke.width && window->surface_recreate_count == 1u);
    assert(!window->surface_lost && !sdl_flagged(window));
    const SmokeSDLSwapchain after = sdl_swapchain(window);
    const SmokeSDLSwapchain others = sdl_swapchain(other.window);
    assert(after.claimed && after.image_count == before.image_count && others.image_count == before.image_count);
    printf("another window's claim while this one's surface is flagged lost: claimed, SDL's surface, swapchain and "
        "flags untouched; made again at the next frame, which drew (%u images, as the other window's)\n",
        after.image_count);
    btbh_gpu_window_destroy(other.window);
    btbh_gpu_window_destroy(window);
}

/* SDL 3.4.22 bump, Android (review H1; the hook's `android` reads the window as Android on any platform). On Android
   SDL isn't asked for an image while it reports the window minimized or hidden: the app is in the background, and
   since 3.4.22 (53d026e) the pump that handles the pause returns once, so a host draws one more frame there. A
   present's loss in the frame before (SDL's flags set, success answered) then never reaches SDL's re-make: the frames
   are skipped with OK, SDL's surface, swapchain and flags untouched, and when the window shows the renderer releases
   and claims it. With no loss at all the same happens at the first frame that shows (the surface goes in the
   background anyway). */
static void check_android_background(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "surface lost smoke: Android's background", BTBH_GPU_PRESENT_MODE_VSYNC);
    BTBHGPUWindow *window = smoke.window;
    BTBHGPUCanvasReport report;
    BTBHGPUWindowReport clear_report;
    BTBHGPUWindowReport state_report;
    btbh_gpu_window_set_acquire_no_image_test(window, 0u, true, NULL);
    assert(frame(&smoke, 0u, false, &report) == BTBH_GPU_OK && !skipped(&smoke));
    /* The pause handled (the window minimized), no loss yet: SDL not asked, the frames skipped; restored, the first
       frame releases and claims the window and draws. */
    assert(btbh_gpu_window_minimize(window, &state_report) == BTBH_GPU_OK && state_report.minimized == 1u);
    void *surface = sdl_surface(window);
    assert(frame(&smoke, 1u, false, &report) == BTBH_GPU_OK && skipped(&smoke) && report.drawable_width == 0u);
    assert(window->surface_lost && strstr(window->surface_error, "minimized or hidden on Android") != NULL);
    assert(clear(&smoke, &clear_report) == BTBH_GPU_OK && clear_report.swapchain_skipped == 1u);
    assert(window->surface_recreate_attempts == 0u && sdl_surface(window) == surface);
    assert(btbh_gpu_window_restore(window, &state_report) == BTBH_GPU_OK && state_report.minimized == 0u);
    (void)SDL_SyncWindow(btbh_gpu_window_sdl_window(window));
    SDL_PumpEvents();
    assert(frame(&smoke, 2u, true, &report) == BTBH_GPU_OK && !skipped(&smoke) && report.drawable_width == smoke.width);
    assert(window->surface_recreate_count == 1u && !window->surface_lost);
    assert(surface == NULL || sdl_surface(window) != NULL);
    uint8_t *pixels = read_rgba8(&smoke);
    free(pixels);
    /* H1: a present met the loss (SDL's flags set, success answered), then the pause: minimized, SDL not asked, its
       surface, swapchain and flags as SDL left them; restored, the renderer makes the surface, SDL's flags gone. */
    if (sdl_data(window) != NULL) {
        flag_sdl(window);
        surface = sdl_surface(window);
        void *swapchain = sdl_swapchain_handle(window);
        assert(btbh_gpu_window_minimize(window, &state_report) == BTBH_GPU_OK && state_report.minimized == 1u);
        for (uint32_t index = 3u; index < 6u; ++index) {
            assert(frame(&smoke, index, false, &report) == BTBH_GPU_OK && skipped(&smoke));
            assert(sdl_flagged(window) && sdl_surface(window) == surface && sdl_swapchain_handle(window) == swapchain);
        }
        assert(window->surface_recreate_attempts == 1u);
        assert(btbh_gpu_window_restore(window, &state_report) == BTBH_GPU_OK);
        (void)SDL_SyncWindow(btbh_gpu_window_sdl_window(window));
        SDL_PumpEvents();
        assert(frame(&smoke, 6u, true, &report) == BTBH_GPU_OK && !skipped(&smoke));
        assert(window->surface_recreate_count == 2u && !sdl_flagged(window) && sdl_surface(window) != NULL);
        pixels = read_rgba8(&smoke);
        free(pixels);
        printf("Android's background: a present's loss before the pause: SDL not asked while minimized (its surface, "
            "swapchain and flags untouched), made again by the renderer when restored\n");
    } else {
        printf("Android's background: SDL's flags not set here (not Vulkan on 64-bit)\n");
    }
    /* Hidden: the same. */
    show(&smoke, false);
    assert(clear(&smoke, &clear_report) == BTBH_GPU_OK && clear_report.swapchain_skipped == 1u);
    show(&smoke, true);
    assert(clear(&smoke, &clear_report) == BTBH_GPU_OK && clear_report.swapchain_skipped == 0u);
    assert(clear_report.drawable_width == smoke.width && !window->surface_lost);
    btbh_gpu_window_set_acquire_no_image_test(window, 0u, false, NULL);
    printf("Android's background: minimized, then hidden: SDL not asked, the frames skipped with OK; the first frame "
        "that shows releases and claims the window and draws\n");
    btbh_gpu_window_destroy(window);
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    for (int index = 0; index < 14; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR,
            shader_names[index], SMOKE_SHADER_EXTENSION);
        FILE *file = fopen(shader_paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return SMOKE_SKIP;
        }
        fclose(file);
    }
    const BTBHGPUDeviceDescriptor device_descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = 0u,
    };
    BTBHGPUDeviceReport device_report;
    memset(&device_report, 0, sizeof(device_report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&device_descriptor, &device_report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", device_report.message);
        return SMOKE_SKIP;
    }
    /* Every window: 3 frames in flight (SDL's own default is 2), which the new swapchains must keep. */
    set_env("BTBH_GPU_ALLOWED_FRAMES_IN_FLIGHT", "3");
    SDL_GetLogOutputFunction(&default_log_output, &default_log_userdata);
    SDL_SetLogOutputFunction(capture_log, NULL);
    check_recovery(device);
    check_long_host_error(device);
    check_present_clear(device);
    check_real_hdr(device);
    check_hidden(device);
    check_persistent(device);
    check_claim_failure(device);
    check_unkept_claim(device);
    check_sdl_flags(device);
    check_sdl_flags_hdr(device);
    check_other_claim(device);
    check_android_background(device);
    SDL_SetLogOutputFunction(default_log_output, default_log_userdata);
    set_env("BTBH_GPU_ALLOWED_FRAMES_IN_FLIGHT", NULL);
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    /* The renderer's line, said once in the process (a dozen windows made their surfaces again), with the frames
       skipped at the first. */
    printf("the renderer's line (SDL_Log): %u time(s): %s\n", said_count, said_line);
    assert(said_count == 1u);
    assert(strstr(said_line, "VK_ERROR_SURFACE_LOST_KHR (test)") != NULL);
    assert(strstr(said_line, "after 1 skipped frames (said once a process)") != NULL);
    assert(strstr(said_line, "released the window from the GPU device and claimed it again") != NULL);
    printf("surface lost smoke passed\n");
    return 0;
}
