/* A lost swapchain surface (0.24.1). Android destroys a window's surface when the app goes to the background, and SDL
 * 3.4.2's Vulkan backend can then fail every later swapchain acquire; the renderer skips such a frame (OK, and
 * btbh_gpu_window_frame_skipped says so; present_clear's report too) and, at the next frame's start, releases the
 * window from the GPU device and claims it again, which makes a new surface, and gives the new swapchain what the window
 * had set. This PC can't lose a surface: the test hook
 * btbh_gpu_window_set_surface_lost_test makes an acquire fail with Vulkan's VK_ERROR_SURFACE_LOST_KHR message instead.
 * What follows is real: SDL releases the desktop window and claims it again mid-run, and the frames after it draw.
 * - Two shown windows, the same frames on each (a moving camera, FSR 3, simulated HDR10, whose output the test reads
 *   back), IMMEDIATE where the window has it, 2 frames in flight. The second one's surface is lost at frame 2 of 6:
 *   frame 2 is skipped (OK, the query 1, 0 x 0, the scene's work submitted); frame 3 releases and claims the
 *   window again and draws, and frames 3 to 5 are the untouched window's byte for byte (the presented frame and the
 *   simulated HDR10 output). Then the present mode, the format and HDR; the line on stdout, once.
 * - present_clear's acquire: the frame skipped (the window report's swapchain_skipped and the query), then made again;
 *   a failed present and a NULL window read 0 from the query (the persistent part below); where SDL
 *   doesn't offer HDR10, a window in HDR10 goes to SDR with the fallback LOST.
 * - Real HDR10 where SDL offers it (this PC: FORCE with the OS's HDR off): SDL's swapchain is HDR10 again after the
 *   loss, and the window's HDR state unchanged.
 * - Minimized and hidden: the frames are skipped with OK and nothing is tried, then the window shows and the next frame
 *   makes the surface again; a present mode set meanwhile is taken then.
 * - A loss that persists with the window shown: one try a frame, the frames skipped up to
 *   BTBH_GPU_SWAPCHAIN_LOST_FRAME_LIMIT (60), then an error each frame (the canvas's BTBH_GPU_WINDOW_FAILURE), until a
 *   try succeeds.
 * It needs a GPU and the production shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <io.h>
#define smoke_dup _dup
#define smoke_dup2 _dup2
#define smoke_fileno _fileno
#define smoke_close _close
#else
#include <unistd.h>
#define smoke_dup dup
#define smoke_dup2 dup2
#define smoke_fileno fileno
#define smoke_close close
#endif

#define SMOKE_SKIP 77
#define INSTANCE_FLOATS 24u
#define INSTANCE_COUNT 7u
#define WINDOW_WIDTH 160u
#define WINDOW_HEIGHT 96u
#define SAID "BTBH_GPU swapchain:"

#if defined(__APPLE__)
#define SMOKE_SHADER_EXTENSION ".metallib"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_METALLIB
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_SHADER_EXTENSION ".spv"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_SPIRV
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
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

/* Two windows, the same frames; the second's surface lost at frame 2: skipped, made again at frame 3, which and every
   frame after it is the untouched window's to the byte. */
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
       state and frames: simulated, so SDL's swapchain stays SDR). The frames in flight are SDL's device setting, which
       the release keeps: frames 3 to 5 ran with them. */
    BTBHGPUWindowReport window_report;
    memset(&window_report, 0, sizeof(window_report));
    assert(btbh_gpu_window_set_present_mode(window, window->requested_present_mode, &window_report) == BTBH_GPU_OK);
    assert(window_report.present_mode == present_mode && window->present_mode == present_mode);
    assert(SDL_GetGPUSwapchainTextureFormat(gpu, sdl_window) == format);
    assert(SDL_WindowSupportsGPUPresentMode(gpu, sdl_window, SDL_GPU_PRESENTMODE_IMMEDIATE) == immediate);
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

/* present_clear's acquire; a new swapchain that refuses the window's HDR composition. */
static void check_present_clear(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "surface lost smoke: present_clear", BTBH_GPU_PRESENT_MODE_VSYNC);
    BTBHGPUWindow *window = smoke.window;
    BTBHGPUWindowReport report;
    assert(clear(&smoke, &report) == BTBH_GPU_OK && report.swapchain_skipped == 0u && !skipped(&smoke));
    /* (Where SDL offers HDR10 here, an HDR display, macOS' Metal, the refusal can't be shown: the window stays SDR.) */
    const bool offers_hdr10 = SDL_WindowSupportsGPUSwapchainComposition(window->device->gpu,
        btbh_gpu_window_sdl_window(window), SDL_GPU_SWAPCHAINCOMPOSITION_HDR10_ST2084);
    btbh_gpu_window_set_surface_lost_test(window, 1u);
    assert(clear(&smoke, &report) == BTBH_GPU_OK);
    /* (The report's field and the query agree.) */
    assert(report.swapchain_skipped == 1u && skipped(&smoke) && report.claimed == 1u && window->surface_lost);
    if (!offers_hdr10) {
        /* As a real HDR10 window: the new surface doesn't offer it (on this PC SDL offers none), so SDR and the
           fallback LOST. */
        window->hdr_settings.mode = BTBH_GPU_HDR_MODE_FORCE;
        window->hdr_active = true;
        window->hdr_composition = BTBH_GPU_SWAPCHAIN_HDR10_ST2084;
        window->composition = BTBH_GPU_SWAPCHAIN_HDR10_ST2084;
    }
    assert(clear(&smoke, &report) == BTBH_GPU_OK);
    assert(report.swapchain_skipped == 0u && !skipped(&smoke) && report.composition == BTBH_GPU_SWAPCHAIN_SDR);
    assert(window->surface_recreate_count == 1u && !window->surface_lost);
    assert(SDL_GetGPUSwapchainTextureFormat(window->device->gpu, btbh_gpu_window_sdl_window(window)) ==
        window->sdr_format);
    if (!offers_hdr10) {
        const BTBHGPUWindowHDRState state = hdr_state(&smoke);
        assert(state.active == 0u && state.composition == BTBH_GPU_SWAPCHAIN_SDR);
        assert(state.fallback == BTBH_GPU_HDR_FALLBACK_LOST && strstr(state.message, "doesn't offer") != NULL);
        printf("present_clear: skipped, made again; an HDR10 window the new surface doesn't offer: %s\n",
            state.message);
    } else {
        printf("present_clear: skipped, made again (SDL offers HDR10 here: no refusal to show)\n");
    }
    assert(clear(&smoke, &report) == BTBH_GPU_OK && report.swapchain_skipped == 0u);
    btbh_gpu_window_destroy(window);
}

/* Real HDR where SDL offers HDR10 for the window (this PC's NVIDIA does, with the OS's HDR off: FORCE takes it): the
   new swapchain is HDR10 again, SDL's own format says so, and the window's HDR state is unchanged. */
static void check_real_hdr(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "surface lost smoke: HDR10", BTBH_GPU_PRESENT_MODE_VSYNC);
    BTBHGPUWindow *window = smoke.window;
    SDL_GPUDevice *gpu = window->device->gpu;
    SDL_Window *sdl_window = btbh_gpu_window_sdl_window(window);
    if (!SDL_WindowSupportsGPUSwapchainComposition(gpu, sdl_window, SDL_GPU_SWAPCHAINCOMPOSITION_HDR10_ST2084)) {
        printf("real HDR10: SDL offers no HDR10 here, not run\n");
        btbh_gpu_window_destroy(window);
        return;
    }
    BTBHGPUCanvasReport report;
    assert(frame(&smoke, 0u, false, &report) == BTBH_GPU_OK);
    BTBHGPUWindowHDRSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.mode = BTBH_GPU_HDR_MODE_FORCE;
    settings.composition = (uint8_t)BTBH_GPU_SWAPCHAIN_HDR10_ST2084;
    BTBHGPUWindowHDRState before;
    assert(btbh_gpu_window_set_hdr(window, &settings, &before) == BTBH_GPU_OK);
    assert(before.active == 1u && before.composition == BTBH_GPU_SWAPCHAIN_HDR10_ST2084);
    assert(SDL_GetGPUSwapchainTextureFormat(gpu, sdl_window) == SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM);
    assert(frame(&smoke, 1u, false, &report) == BTBH_GPU_OK && !skipped(&smoke));
    btbh_gpu_window_set_surface_lost_test(window, 1u);
    assert(frame(&smoke, 2u, false, &report) == BTBH_GPU_OK && skipped(&smoke));
    assert(frame(&smoke, 3u, true, &report) == BTBH_GPU_OK && !skipped(&smoke));
    assert(window->surface_recreate_count == 1u && !window->surface_lost);
    /* SDL's swapchain is HDR10 again (its claim made it SDR), and the frame drew into it. */
    assert(SDL_GetGPUSwapchainTextureFormat(gpu, sdl_window) == SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM);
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

/* Minimized, then hidden: skipped with OK, nothing tried; shown again, the next frame makes the surface again (and
   takes a present mode set meanwhile). */
static void check_hidden(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "surface lost smoke: minimized", BTBH_GPU_PRESENT_MODE_IMMEDIATE);
    BTBHGPUWindow *window = smoke.window;
    SDL_Window *sdl_window = btbh_gpu_window_sdl_window(window);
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
    assert(SDL_HideWindow(sdl_window));
    (void)SDL_SyncWindow(sdl_window);
    for (uint32_t index = 0u; index < 5u; ++index) {
        assert(clear(&smoke, &report) == BTBH_GPU_OK && report.swapchain_skipped == 1u && report.hidden == 1u);
    }
    assert(window->surface_recreate_attempts == 0u && window->surface_shown_failures == 1u);
    assert(window->surface_skipped_frames == 11u && window->surface_lost);
    assert(SDL_ShowWindow(sdl_window));
    (void)SDL_SyncWindow(sdl_window);
    SDL_PumpEvents();
    assert(clear(&smoke, &report) == BTBH_GPU_OK && report.swapchain_skipped == 0u && !skipped(&smoke));
    assert(window->surface_recreate_attempts == 1u && window->surface_recreate_count == 1u);
    assert(report.present_mode == BTBH_GPU_PRESENT_MODE_VSYNC && window->present_mode == BTBH_GPU_PRESENT_MODE_VSYNC);
    printf("minimized and hidden: 10 frames skipped with OK and no try; shown: made again at the next frame, VSYNC "
        "taken\n");
    btbh_gpu_window_destroy(window);
}

/* A loss that persists while the window is shown: one try a frame, BTBH_GPU_SWAPCHAIN_LOST_FRAME_LIMIT frames skipped,
   then an error each frame; once the acquires work again, the next try takes. */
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
        assert(strstr(report.message, "wasn't made again in 60 frames") != NULL);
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
    printf("persistent: %u tries in %u frames, one a frame; the acquires working again, the next frame drew\n",
        window->surface_recreate_attempts, frames);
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
    /* Every window: 2 frames in flight (the platform's default is 3), which the new swapchains must keep. */
    set_env("BTBH_GPU_ALLOWED_FRAMES_IN_FLIGHT", "2");
    /* stdout into a file for the renderer's line, read back at the end. */
    const char *directory = SDL_GetBasePath();
    char path[1200];
    (void)snprintf(path, sizeof(path), "%sbtbh_gpu_surface_lost_smoke_stdout.txt", directory != NULL ? directory : "");
    (void)fflush(stdout);
    const int saved = smoke_dup(smoke_fileno(stdout));
    assert(saved >= 0);
    FILE *captured = freopen(path, "w", stdout);
    assert(captured != NULL);
    check_recovery(device);
    check_present_clear(device);
    check_real_hdr(device);
    check_hidden(device);
    check_persistent(device);
    (void)fflush(stdout);
    /* (POSIX dup2 returns the new descriptor, Windows' _dup2 0: both -1 on failure.) */
    assert(smoke_dup2(saved, smoke_fileno(stdout)) != -1);
    (void)smoke_close(saved);
    set_env("BTBH_GPU_ALLOWED_FRAMES_IN_FLIGHT", NULL);
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    /* The run's lines; the renderer's said once in the process (five windows made their surfaces again). */
    FILE *log = fopen(path, "r");
    assert(log != NULL);
    char line[1024];
    uint32_t said = 0u;
    while (fgets(line, (int)sizeof(line), log) != NULL) {
        fputs(line, stdout);
        if (strncmp(line, SAID, strlen(SAID)) == 0) {
            said += 1u;
            assert(strstr(line, "VK_ERROR_SURFACE_LOST_KHR (test)") != NULL);
            assert(strstr(line, "after 1 skipped frames") != NULL);
            assert(strstr(line, "released the window from the GPU device and claimed it again") != NULL);
        }
    }
    fclose(log);
    printf("the renderer's line: %u time(s)\n", said);
    assert(said == 1u);
    printf("surface lost smoke passed\n");
    return 0;
}
