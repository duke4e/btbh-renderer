/* Android's swapchain pre-rotation (since 0.34.1, BTBH_GPU_DEVICE_PRETRANSFORM; btbh_gpu.h "Android's swapchain
 * pre-rotation"), on a desktop through its test mode (BTBH_GPU_TEST_PRETRANSFORM, btbh_gpu_window_set_pretransform_test):
 * each presented frame is rotated, exactly as into a pre-rotated Android image, into a test image whose size is the
 * frame's swapped for 90 and 270 degrees, while the swapchain gets the frame unrotated.
 * - check_device_state: the flag and BTBH_GPU_PRETRANSFORM: OFF without the flag, UNAVAILABLE with it here (SDL
 *   pre-rotates only on Android), BTBH_GPU_PRETRANSFORM=0 over the flag OFF, =1 without it UNAVAILABLE, another value
 *   ignored (the flag decides); the next unknown flag bit refused; each device's creation logs one state line ("off
 *   (...)" or "unavailable (...)", SDL_Log, captured). A flagged device here draws as before: degrees 0, the drawable
 *   size the window's.
 * - check_angle, for 90, 180 and 270 degrees, in one shown window, over every path that writes the swapchain image: the
 *   canvas alone (solid, gradient and scissored batches, the screen pass's clear), a scene with the canvas over it with
 *   no upscale, FSR 1, FSR 3 and the phone TAAU, and a scene finished by present_clear. The test image, rotated back,
 *   is the presented frame (btbh_gpu_window_readback_presented_frame, unrotated) byte for byte; the frames of the
 *   deterministic paths (all but FSR 3's and the TAAU's, whose history moves) are the frames without the test mode,
 *   byte for byte (it draws nothing differently); the reports' drawable size stays the window's, the image's is
 *   swapped, btbh_gpu_window_pretransform_degrees says the angle. None of these frames asked for a read-back: the
 *   rotation alone sends them through the presented frame, as on Android.
 * - check_hdr: simulated HDR10 and scRGB (BTBH_GPU_HDR_SIMULATE): the test image holds the encoded frame (RGB10A2 or
 *   RGBA16F), and rotated back it is the simulated swapchain (btbh_gpu_window_readback_hdr_output) word for word.
 * - check_switches: BTBH_GPU_TEST_PRETRANSFORM at the claim (" 270 " taken, "45" and "0" not); a frame that is only a
 *   clear goes into the image directly (no test image); the test mode off again: degrees 0, no test image, and with it
 *   never on, the pass's pipeline is never made.
 * - check_missing_shader: the test mode with shaders from a folder without production_prerotate.frag: the pass can't be
 *   made, the present still succeeds, no test image, the window remembers why, the device's state stays OFF; the folder
 *   that has it named again: tried again, the test image back.
 * - check_android_path: the device made to read as pre-rotating, SDL's window property at 90, 180 and 270 degrees, and
 *   each acquired image replaced by a readable stand-in of the size a pre-rotating SDL gives
 *   (btbh_gpu_window_set_swapchain_stand_in_test: the window's swapped for 90 and 270), so Android's own record runs:
 *   - a fresh window's present_clear with a read-back, before any shader paths: the image and the read-back get the
 *     colour;
 *   - the pass's pipeline is made as soon as the window learns its shader folder, before any rotated present;
 *   - every path at each rotation: the image, rotated back on the CPU, is the presented frame byte for byte (no path
 *     writes the image past the pass, and the 90/270 swap, scissor and pass size are right), a scene's frame is the
 *     frame without the rotation, the drawable size stays the window's, the test mode beside SDL's rotation ignored;
 *   - a shader folder without the pass: BTBH_GPU_PRETRANSFORM_FAILED as soon as it is named (one "failed" log line),
 *     the canvas present BTBH_GPU_DEVICE_FAILURE with the reason and the folder's path, the image black; a clear alone
 *     still shows; the folder that has it named: ON again and the image right; a failed window destroyed: ON again;
 *   - a window held released after a lost surface whose claim failed (the surface test hooks), its folder named and
 *     a scene prewarm's steps run meanwhile: no pass made (SDL has no format for it), nothing failed, ON; the surface
 *     back, the first rotated frame makes the pass for the real format; with SDL holding no swapchain for it behind
 *     the renderer's back (Vulkan), the early build leaves SDL's error as it was;
 *   - where the display offers HDR10 (Vulkan only): a rotated window's switch to it makes the pass for the HDR and the
 *     SDR formats and the encode's texture; an HDR frame uses that texture; back to SDR, the texture is released;
 *   - simulated HDR at 180 degrees: a present_clear before any shader paths fails, FAILED ("no shader folder", with
 *     its own advice); the first scene frame names the folder: ON, and it presents, the encode into the simulated
 *     swapchain.
 *   (SDL's side, the real swapchain's rotation and the compositor: the phone's.)
 * BTBH_PRETRANSFORM_SMOKE_BENCH=1 (or =<width>x<height>; default 2400 x 1080, v2's phone's) instead times canvas frames
 * of that size: drawn into the image directly, through the presented frame (a read-back's way), and through it with
 * the test rotation (the pass a pre-rotated frame adds on Android), each waited for (SDL_WaitForGPUIdle), and prints
 * the medians. BTBH_PRETRANSFORM_SMOKE_DUMP=<dir> writes the 90-degree pictures as PNGs. It needs a GPU, a display and
 * the production shaders; with no device it is skipped (77). */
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

#define SMOKE_SKIP 77
#define INSTANCE_FLOATS 24u
#define INSTANCE_COUNT 6u
/* Sizes whose swap shows: FSR 3 needs 64 rendered pixels a side (two thirds of 108 is 72). */
#define WINDOW_WIDTH 192u
#define WINDOW_HEIGHT 108u

#if defined(__APPLE__)
#define SMOKE_SHADER_EXTENSION ".metallib"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_METALLIB
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_SHADER_EXTENSION ".spv"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_SPIRV
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

static const char *const shader_names[15] = {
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
    "production_prerotate.frag",
};
static char shader_paths[15][1024];

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *cube;
    uint32_t width;
    uint32_t height;
} SmokeWindow;

static void set_env(const char *name, const char *value) {
    if (value == NULL) {
        (void)SDL_unsetenv_unsafe(name);
    } else {
        (void)SDL_setenv_unsafe(name, value, 1);
    }
}

/* SDL's log, through ours (since 0.34.1's delta review 2): the pre-rotation's state lines ("BTBH_GPU_PRETRANSFORM: on
   (", "off (", "unavailable (", "failed, ") counted, the last kept; every line passed on. */
static SDL_LogOutputFunction default_log;
static void *default_log_data;
static uint32_t state_lines;
static char last_state_line[1024];

static void SDLCALL capture_log(void *userdata, int category, SDL_LogPriority priority, const char *message) {
    (void)userdata;
    static const char *const states[4] = { "on (", "off (", "unavailable (", "failed, " };
    static const char prefix[] = "BTBH_GPU_PRETRANSFORM: ";
    if (message != NULL && strncmp(message, prefix, sizeof(prefix) - 1u) == 0) {
        for (uint32_t index = 0u; index < 4u; ++index) {
            if (strncmp(message + sizeof(prefix) - 1u, states[index], strlen(states[index])) == 0) {
                state_lines += 1u;
                (void)snprintf(last_state_line, sizeof(last_state_line), "%s", message);
            }
        }
    }
    if (default_log != NULL) {
        default_log(default_log_data, category, priority, message);
    }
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

static BTBHGPUScenePost smoke_post(uint8_t upscale_mode) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_ACES;
    post.upscale_mode = upscale_mode;
    if (upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3) {
        post.temporal_camera_near = 0.1f;
        post.temporal_camera_far = 60.0f;
        post.temporal_vertical_fov = 1.0f;
        post.temporal_frame_seconds = 1.0f / 60.0f;
        post.temporal_meters_per_unit = 1.0f;
    }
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

/* The ground and five boxes of distinct colours, placed off every axis of symmetry. */
static void smoke_instances(float out[INSTANCE_COUNT][INSTANCE_FLOATS]) {
    put_instance(out[0], 0.0f, -0.05f, 0.0f, 10.0f, 0.1f, 10.0f, 0.55f, 0.6f, 0.5f);
    put_instance(out[1], -2.0f, 0.75f, -1.5f, 1.2f, 1.5f, 1.2f, 0.7f, 0.68f, 0.62f);
    put_instance(out[2], 2.2f, 1.0f, -2.0f, 1.0f, 2.0f, 1.4f, 0.9f, 0.88f, 0.25f);
    put_instance(out[3], -1.8f, 0.5f, 2.0f, 1.5f, 1.0f, 1.0f, 0.9f, 0.3f, 0.2f);
    put_instance(out[4], 1.4f, 0.4f, 1.6f, 0.8f, 0.8f, 0.8f, 0.2f, 0.5f, 0.9f);
    put_instance(out[5], 0.2f, 0.6f, 0.4f, 0.9f, 0.9f, 0.9f, 0.3f, 0.9f, 0.4f);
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

/* ------------------------------------------------------------------------------------ the window and its frames */

static SmokeWindow open_window(BTBHGPUDevice *device, const char *title, uint32_t width, uint32_t height,
    uint8_t present_mode) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    const BTBHGPUWindowDescriptor descriptor = {
        .title = title,
        .width = (int)width,
        .height = (int)height,
        .hidden = 0u,
        .high_pixel_density = 0,
        .present_mode = present_mode,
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

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_custom_mesh_destroy(smoke->cube);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

static void present_scene(SmokeWindow *smoke, uint8_t upscale_mode) {
    float view_projection[16];
    float right[3];
    float up[3];
    const float eye[3] = { 6.0f * sinf(0.6f), 3.5f, 6.0f * cosf(0.6f) };
    const float centre[3] = { 0.0f, 0.4f, 0.0f };
    look_at(eye, centre, 0.0f, view_projection, right, up);
    const BTBHGPUSceneLighting lighting = smoke_lighting();
    const BTBHGPUScenePost post = smoke_post(upscale_mode);
    float instances[INSTANCE_COUNT][INSTANCE_FLOATS];
    smoke_instances(instances);
    BTBHGPUSceneGeometryBatch batches[1] = { cube_batch(smoke, 0u, INSTANCE_COUNT) };
    /* No upscale: the drawable size; FSR 3 from two thirds of it; FSR 1 and the TAAU from half. */
    uint32_t render_width = smoke->width;
    uint32_t render_height = smoke->height;
    if (upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3) {
        render_width = smoke->width * 2u / 3u;
        render_height = smoke->height * 2u / 3u;
    } else if (upscale_mode != BTBH_GPU_SCENE_UPSCALE_LINEAR) {
        render_width = smoke->width / 2u;
        render_height = smoke->height / 2u;
    }
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = btbh_gpu_window_scene_present_instances(smoke->window, shader_paths[0],
        shader_paths[1], shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6],
        shader_paths[7], shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, render_width,
        render_height, view_projection, right, up, eye, &lighting, &post, &instances[0][0], INSTANCE_COUNT,
        INSTANCE_COUNT, batches, 1u, 30u, 50u, 80u, 255u, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "scene: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
}

static void put_quad(BTBHGPUCanvasVertex *out, float x, float y, float w, float h, const float top[4],
    const float bottom[4]) {
    const float corners[6][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 0, 1 } };
    for (uint32_t index = 0u; index < 6u; ++index) {
        const float *colour = corners[index][1] == 0.0f ? top : bottom;
        out[index].x = x + corners[index][0] * w;
        out[index].y = y + corners[index][1] * h;
        out[index].u = corners[index][0];
        out[index].v = corners[index][1];
        out[index].red = colour[0];
        out[index].green = colour[1];
        out[index].blue = colour[2];
        out[index].alpha = colour[3];
    }
}

/* The canvas: a gradient band, a half-transparent quad, a quad cut by a scissor and a thin triangle, in the window's
   logical coordinates, over the scene or (clear) over the screen pass's clear. Its report's drawable size: the
   window's. `vertex_shader`, `fragment_shader` and `textured_shader` are the shader paths (another folder's in
   check_missing_shader). */
static BTBHGPUResult canvas_with(SmokeWindow *smoke, bool clear, const char *vertex_shader, const char *fragment_shader,
    const char *textured_shader, BTBHGPUCanvasReport *report) {
    const float w = (float)smoke->width;
    const float h = (float)smoke->height;
    BTBHGPUCanvasVertex vertices[21];
    const float gold[4] = { 1.0f, 0.8f, 0.1f, 1.0f };
    const float teal[4] = { 0.1f, 0.6f, 0.7f, 1.0f };
    const float glass[4] = { 0.9f, 0.2f, 0.6f, 0.5f };
    const float red[4] = { 1.0f, 0.1f, 0.1f, 1.0f };
    put_quad(&vertices[0], 0.05f * w, 0.1f * h, 0.5f * w, 0.2f * h, gold, teal);
    put_quad(&vertices[6], 0.6f * w, 0.55f * h, 0.3f * w, 0.35f * h, glass, glass);
    put_quad(&vertices[12], 0.0f, 0.0f, w, h, red, red);
    const float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    const float corner[3][2] = { { 0.02f, 0.95f }, { 0.4f, 0.5f }, { 0.08f, 0.98f } };
    for (uint32_t index = 0u; index < 3u; ++index) {
        BTBHGPUCanvasVertex *vertex = &vertices[18u + index];
        memset(vertex, 0, sizeof(*vertex));
        vertex->x = corner[index][0] * w;
        vertex->y = corner[index][1] * h;
        vertex->red = white[0] * (float)(index + 1u) / 3.0f;
        vertex->green = white[1];
        vertex->blue = white[2] * (float)(3u - index) / 3.0f;
        vertex->alpha = 1.0f;
    }
    BTBHGPUCanvasBatch batches[4];
    memset(batches, 0, sizeof(batches));
    batches[0].first_vertex = 0u;
    batches[0].vertex_count = 6u;
    batches[1].first_vertex = 6u;
    batches[1].vertex_count = 6u;
    batches[2].first_vertex = 12u;
    batches[2].vertex_count = 6u;
    batches[2].scissor_enabled = 1u;
    batches[2].scissor_x = (int32_t)(0.7f * w);
    batches[2].scissor_y = (int32_t)(0.08f * h);
    batches[2].scissor_width = (int32_t)(0.12f * w);
    batches[2].scissor_height = (int32_t)(0.3f * h);
    batches[3].first_vertex = 18u;
    batches[3].vertex_count = 3u;
    BTBHGPUCanvasPass pass;
    memset(&pass, 0, sizeof(pass));
    pass.first_batch = 0u;
    pass.batch_count = 4u;
    pass.clear_enabled = clear ? 1u : 0u;
    pass.clear_red = 12u;
    pass.clear_green = 34u;
    pass.clear_blue = 56u;
    pass.clear_alpha = 255u;
    return btbh_gpu_window_canvas_present(smoke->window, vertex_shader, fragment_shader, textured_shader,
        SMOKE_SHADER_FORMAT, vertices, 21u, batches, 4u, &pass, 1u, report);
}

static void canvas(SmokeWindow *smoke, bool clear) {
    BTBHGPUCanvasReport report;
    const BTBHGPUResult result = canvas_with(smoke, clear, shader_paths[11], shader_paths[12], shader_paths[13],
        &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "canvas: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    assert(report.drawable_width == smoke->width && report.drawable_height == smoke->height);
}

typedef enum SmokePath {
    PATH_CANVAS,
    PATH_SCENE,
    PATH_FSR1,
    PATH_FSR3,
    PATH_TAAU,
    PATH_CLEAR,
    PATH_COUNT
} SmokePath;

static const char *const path_names[PATH_COUNT] = {
    "canvas", "scene + canvas", "FSR 1 + canvas", "FSR 3 + canvas", "phone TAAU + canvas", "scene + present_clear"
};

/* A frame down `path`; with `readback` the presented frame asked for (a frame without the test mode needs it). */
static void frame(SmokeWindow *smoke, SmokePath path, bool readback) {
    static const uint8_t modes[PATH_COUNT] = {
        0u, BTBH_GPU_SCENE_UPSCALE_LINEAR, BTBH_GPU_SCENE_UPSCALE_FSR1, BTBH_GPU_SCENE_UPSCALE_FSR3,
        BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE, BTBH_GPU_SCENE_UPSCALE_LINEAR
    };
    if (path != PATH_CANVAS) {
        present_scene(smoke, modes[path]);
    }
    if (readback) {
        btbh_gpu_window_request_presented_frame_readback(smoke->window);
    }
    if (path == PATH_CLEAR) {
        BTBHGPUWindowReport report;
        memset(&report, 0, sizeof(report));
        const BTBHGPUResult result = btbh_gpu_window_present_clear(smoke->window, 1u, 2u, 3u, 255u, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "present_clear: %s\n", report.message);
        }
        assert(result == BTBH_GPU_OK);
        return;
    }
    canvas(smoke, path == PATH_CANVAS);
}

static uint8_t *read_frame(SmokeWindow *smoke) {
    const uint32_t size = smoke->width * smoke->height * 4u;
    uint8_t *pixels = malloc(size);
    assert(pixels != NULL);
    BTBHGPUCanvasReport report;
    assert(btbh_gpu_window_readback_presented_frame(smoke->window, pixels, size, &report) == BTBH_GPU_OK);
    assert(report.drawable_width == smoke->width && report.drawable_height == smoke->height);
    return pixels;
}

/* The test image of the latest frame (NULL when there is none), its size and pixel size. */
static uint8_t *read_test_image(SmokeWindow *smoke, uint32_t *width, uint32_t *height, uint32_t *bytes_per_pixel,
    uint32_t *degrees) {
    const uint32_t capacity = smoke->width * smoke->height * 8u;
    uint8_t *pixels = malloc(capacity);
    assert(pixels != NULL);
    if (btbh_gpu_window_readback_pretransform_test(smoke->window, pixels, capacity, width, height, bytes_per_pixel,
            degrees) != BTBH_GPU_OK) {
        free(pixels);
        return NULL;
    }
    return pixels;
}

/* The test image (rotated_width x rotated_height) rotated back by `degrees` against `frame` (width x height), pixel by
   pixel: frame (x, y) is at (H-1-y, x) at 90, (W-1-x, H-1-y) at 180 and (y, W-1-x) at 270. The pixels that differ. */
static uint32_t rotated_differences(const uint8_t *frame, uint32_t width, uint32_t height, const uint8_t *rotated,
    uint32_t rotated_width, uint32_t rotated_height, uint32_t bytes_per_pixel, uint32_t degrees) {
    const bool quarter = degrees == 90u || degrees == 270u;
    assert(rotated_width == (quarter ? height : width));
    assert(rotated_height == (quarter ? width : height));
    uint32_t differing = 0u;
    for (uint32_t y = 0u; y < height; ++y) {
        for (uint32_t x = 0u; x < width; ++x) {
            uint32_t rx = x;
            uint32_t ry = y;
            if (degrees == 90u) {
                rx = height - 1u - y;
                ry = x;
            } else if (degrees == 180u) {
                rx = width - 1u - x;
                ry = height - 1u - y;
            } else if (degrees == 270u) {
                rx = y;
                ry = width - 1u - x;
            }
            if (memcmp(frame + ((size_t)y * width + x) * bytes_per_pixel,
                    rotated + ((size_t)ry * rotated_width + rx) * bytes_per_pixel, bytes_per_pixel) != 0) {
                differing += 1u;
            }
        }
    }
    return differing;
}

static void dump(const char *name, const uint8_t *pixels, uint32_t width, uint32_t height) {
    const char *directory = getenv("BTBH_PRETRANSFORM_SMOKE_DUMP");
    if (directory == NULL || directory[0] == '\0') {
        return;
    }
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s.png", directory, name);
    (void)btbh_gpu_write_png_rgba8(path, width, height, pixels);
}

/* ------------------------------------------------------------------------------------ the checks */

static BTBHGPUDevice *make_device(uint64_t flags, BTBHGPUDeviceReport *report) {
    const BTBHGPUDeviceDescriptor descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = 0u,
    };
    BTBHGPUDeviceOptions options;
    memset(&options, 0, sizeof(options));
    options.flags = flags;
    memset(report, 0, sizeof(*report));
    return btbh_gpu_device_create_ex(&descriptor, &options, report);
}

static BTBHGPUPretransformState state_of(uint64_t flags, const char *environment) {
    set_env("BTBH_GPU_PRETRANSFORM", environment);
    BTBHGPUDeviceReport report;
    const uint32_t lines = state_lines;
    BTBHGPUDevice *device = make_device(flags, &report);
    set_env("BTBH_GPU_PRETRANSFORM", NULL);
    assert(device != NULL);
    const BTBHGPUPretransformState state = btbh_gpu_device_pretransform_state(device);
    /* (Since 0.34.1's delta review 2: one state line at each device's creation, whatever the state.) */
    assert(state_lines == lines + 1u);
    assert(strstr(last_state_line, state == BTBH_GPU_PRETRANSFORM_OFF ? ": off (" : ": unavailable (") != NULL);
    btbh_gpu_device_shutdown(device);
    assert(btbh_gpu_device_pretransform_state(device) == BTBH_GPU_PRETRANSFORM_OFF);
    btbh_gpu_device_destroy(device);
    return state;
}

static void check_device_state(void) {
    const uint64_t flag = (uint64_t)BTBH_GPU_DEVICE_PRETRANSFORM;
    assert(btbh_gpu_device_pretransform_state(NULL) == BTBH_GPU_PRETRANSFORM_OFF);
    assert(state_of(0u, NULL) == BTBH_GPU_PRETRANSFORM_OFF);
    /* (SDL pre-rotates only on Android: a desktop says UNAVAILABLE, and the Android build's check is the phone's.) */
    assert(state_of(flag, NULL) == BTBH_GPU_PRETRANSFORM_UNAVAILABLE);
    assert(state_of(flag, "0") == BTBH_GPU_PRETRANSFORM_OFF);
    assert(state_of(flag, " 0\r\n") == BTBH_GPU_PRETRANSFORM_OFF);
    assert(state_of(0u, "1") == BTBH_GPU_PRETRANSFORM_UNAVAILABLE);
    assert(state_of(flag, "yes") == BTBH_GPU_PRETRANSFORM_UNAVAILABLE);
    assert(state_of(0u, "yes") == BTBH_GPU_PRETRANSFORM_OFF);
    assert(state_of(flag, "") == BTBH_GPU_PRETRANSFORM_UNAVAILABLE);
    BTBHGPUDeviceReport report;
    BTBHGPUDevice *refused = make_device(flag << 1, &report);
    assert(refused == NULL && report.result == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(report.message, "BTBH_GPU_DEVICE_PRETRANSFORM") != NULL);

    /* A flagged device here draws as before. */
    BTBHGPUDevice *device = make_device(flag, &report);
    assert(device != NULL);
    SmokeWindow smoke = open_window(device, "pretransform smoke: flagged device", WINDOW_WIDTH, WINDOW_HEIGHT, 0u);
    frame(&smoke, PATH_SCENE, true);
    assert(btbh_gpu_window_pretransform_degrees(smoke.window) == 0u);
    uint32_t width = 0u;
    uint32_t height = 0u;
    uint32_t bytes_per_pixel = 0u;
    assert(read_test_image(&smoke, &width, &height, &bytes_per_pixel, NULL) == NULL);
    for (uint32_t index = 0u; index < BTBH_GPU_PRETRANSFORM_PIPELINE_CAPACITY; ++index) {
        assert(smoke.window->pretransform_pipelines[index] == NULL);
    }
    close_window(&smoke);
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("device state: OFF, UNAVAILABLE here with the flag, BTBH_GPU_PRETRANSFORM 0 and 1 over it; next bit "
           "refused; one state line at each creation (the last: %s)\n", last_state_line);
}

/* Every path at `degrees`: the test image rotated back is the presented frame; the deterministic paths' frames are the
   frames without the test mode. */
static void check_angle(BTBHGPUDevice *device, uint32_t degrees) {
    char title[64];
    (void)snprintf(title, sizeof(title), "pretransform smoke: %u degrees", (unsigned)degrees);
    SmokeWindow smoke = open_window(device, title, WINDOW_WIDTH, WINDOW_HEIGHT, 0u);
    const bool quarter = degrees == 90u || degrees == 270u;
    for (uint32_t path = 0u; path < PATH_COUNT; ++path) {
        const bool temporal = path == PATH_FSR3 || path == PATH_TAAU;
        assert(btbh_gpu_window_set_pretransform_test(smoke.window, 0u));
        /* (Two frames first: a temporal path's history and every pipeline made.) */
        frame(&smoke, (SmokePath)path, true);
        frame(&smoke, (SmokePath)path, true);
        uint8_t *plain = read_frame(&smoke);
        assert(btbh_gpu_window_pretransform_degrees(smoke.window) == 0u);

        assert(btbh_gpu_window_set_pretransform_test(smoke.window, degrees));
        const uint32_t frames_before = smoke.window->pretransform_test_frames;
        frame(&smoke, (SmokePath)path, false);
        assert(btbh_gpu_window_pretransform_degrees(smoke.window) == degrees);
        assert(smoke.window->pretransform_test_frames == frames_before + 1u);
        uint8_t *rotated_frame = read_frame(&smoke);
        uint32_t width = 0u;
        uint32_t height = 0u;
        uint32_t bytes_per_pixel = 0u;
        uint32_t taken = 0u;
        uint8_t *image = read_test_image(&smoke, &width, &height, &bytes_per_pixel, &taken);
        assert(image != NULL);
        assert(taken == degrees && bytes_per_pixel == 4u);
        assert(width == (quarter ? smoke.height : smoke.width) && height == (quarter ? smoke.width : smoke.height));
        const uint32_t differing = rotated_differences(rotated_frame, smoke.width, smoke.height, image, width, height,
            4u, degrees);
        uint32_t changed = 0u;
        for (uint32_t index = 0u; index < smoke.width * smoke.height * 4u; ++index) {
            changed += plain[index] != rotated_frame[index] ? 1u : 0u;
        }
        printf("%u degrees, %s: the test image (%u x %u) rotated back against the frame: %u pixels differ; the frame "
               "against the one without the test mode: %u bytes differ%s\n",
            (unsigned)degrees, path_names[path], (unsigned)width, (unsigned)height, (unsigned)differing,
            (unsigned)changed, temporal ? " (a temporal path: its history moved, not compared)" : "");
        assert(differing == 0u);
        if (!temporal) {
            assert(changed == 0u);
        }
        if (degrees == 90u) {
            char name[64];
            (void)snprintf(name, sizeof(name), "path%u_frame", (unsigned)path);
            dump(name, rotated_frame, smoke.width, smoke.height);
            (void)snprintf(name, sizeof(name), "path%u_rotated90", (unsigned)path);
            dump(name, image, width, height);
        }
        free(image);
        free(rotated_frame);
        free(plain);
    }
    close_window(&smoke);
}

/* Simulated HDR (`simulate`): the encoded frame, rotated, against the simulated swapchain. */
static void check_hdr(BTBHGPUDevice *device, const char *simulate) {
    set_env("BTBH_GPU_HDR_SIMULATE", simulate);
    set_env("BTBH_GPU_HDR_DITHER", "0");
    SmokeWindow smoke = open_window(device, "pretransform smoke: HDR", WINDOW_WIDTH, WINDOW_HEIGHT, 0u);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    set_env("BTBH_GPU_HDR_DITHER", NULL);
    BTBHGPUWindowHDRSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.mode = BTBH_GPU_HDR_MODE_AUTO;
    settings.paper_white_nits = 203.0f;
    settings.peak_nits = 1000.0f;
    BTBHGPUWindowHDRState state;
    assert(btbh_gpu_window_set_hdr(smoke.window, &settings, &state) == BTBH_GPU_OK);
    assert(state.active == 1u);
    const uint32_t pixel_bytes = strcmp(simulate, "hdr10") == 0 ? 4u : 8u;
    for (uint32_t index = 0u; index < 3u; ++index) {
        const uint32_t degrees = 90u * (index + 1u);
        assert(btbh_gpu_window_set_pretransform_test(smoke.window, degrees));
        frame(&smoke, PATH_SCENE, false);
        frame(&smoke, PATH_SCENE, false);
        const uint32_t capacity = smoke.width * smoke.height * 8u;
        uint8_t *output = malloc(capacity);
        assert(output != NULL);
        uint32_t width = 0u;
        uint32_t height = 0u;
        uint32_t bytes_per_pixel = 0u;
        assert(btbh_gpu_window_readback_hdr_output(smoke.window, output, capacity, &width, &height, &bytes_per_pixel) ==
            BTBH_GPU_OK);
        assert(width == smoke.width && height == smoke.height && bytes_per_pixel == pixel_bytes);
        uint32_t rotated_width = 0u;
        uint32_t rotated_height = 0u;
        uint8_t *image = read_test_image(&smoke, &rotated_width, &rotated_height, &bytes_per_pixel, NULL);
        assert(image != NULL && bytes_per_pixel == pixel_bytes);
        const uint32_t differing = rotated_differences(output, width, height, image, rotated_width, rotated_height,
            pixel_bytes, degrees);
        printf("HDR (%s), %u degrees: the test image (%u bytes a pixel) rotated back against the simulated swapchain: "
               "%u pixels differ\n", simulate, (unsigned)degrees, (unsigned)pixel_bytes, (unsigned)differing);
        assert(differing == 0u);
        free(image);
        free(output);
    }
    close_window(&smoke);
}

static void check_switches(BTBHGPUDevice *device) {
    static const char *const values[4] = { " 270 ", "45", "0", NULL };
    static const uint32_t expected[4] = { 270u, 0u, 0u, 0u };
    for (uint32_t index = 0u; index < 4u; ++index) {
        set_env("BTBH_GPU_TEST_PRETRANSFORM", values[index]);
        SmokeWindow smoke = open_window(device, "pretransform smoke: switches", WINDOW_WIDTH, WINDOW_HEIGHT, 0u);
        set_env("BTBH_GPU_TEST_PRETRANSFORM", NULL);
        frame(&smoke, PATH_CANVAS, false);
        assert(btbh_gpu_window_pretransform_degrees(smoke.window) == expected[index]);
        uint32_t width = 0u;
        uint32_t height = 0u;
        uint32_t bytes_per_pixel = 0u;
        uint8_t *image = read_test_image(&smoke, &width, &height, &bytes_per_pixel, NULL);
        assert((image != NULL) == (expected[index] != 0u));
        free(image);
        if (expected[index] != 0u) {
            /* A frame that is only a clear goes into the image directly: no test image. */
            BTBHGPUWindowReport report;
            memset(&report, 0, sizeof(report));
            assert(btbh_gpu_window_present_clear(smoke.window, 9u, 8u, 7u, 255u, &report) == BTBH_GPU_OK);
            assert(report.drawable_width == smoke.width && report.drawable_height == smoke.height);
            assert(btbh_gpu_window_pretransform_degrees(smoke.window) == expected[index]);
            assert(read_test_image(&smoke, &width, &height, &bytes_per_pixel, NULL) == NULL);
            /* Off again. */
            assert(btbh_gpu_window_set_pretransform_test(smoke.window, 0u));
            frame(&smoke, PATH_CANVAS, false);
            assert(btbh_gpu_window_pretransform_degrees(smoke.window) == 0u);
            assert(read_test_image(&smoke, &width, &height, &bytes_per_pixel, NULL) == NULL);
        } else {
            /* Never on: the pass's pipeline is never made. */
            frame(&smoke, PATH_SCENE, true);
            for (uint32_t slot = 0u; slot < BTBH_GPU_PRETRANSFORM_PIPELINE_CAPACITY; ++slot) {
                assert(smoke.window->pretransform_pipelines[slot] == NULL);
            }
        }
        assert(!btbh_gpu_window_set_pretransform_test(smoke.window, 45u));
        assert(!btbh_gpu_window_set_pretransform_test(NULL, 90u));
        close_window(&smoke);
    }
    printf("switches: BTBH_GPU_TEST_PRETRANSFORM \" 270 \" taken, \"45\" and \"0\" not; a clear goes in directly\n");
}

static bool copy_file(const char *from, const char *to) {
    size_t size = 0u;
    void *data = SDL_LoadFile(from, &size);
    if (data == NULL) {
        return false;
    }
    const bool saved = SDL_SaveFile(to, data, size);
    SDL_free(data);
    return saved;
}

/* A folder with the canvas's shaders and production_post.vert (the pass's vertex stage) but not
   production_prerotate.frag: paths[0..2] the canvas's (vertex, fragment, textured), paths[3] the post vertex shader. */
typedef struct MissingFolder {
    char folder[1024];
    char paths[4][1024];
} MissingFolder;

static void missing_folder_make(MissingFolder *missing) {
    (void)snprintf(missing->folder, sizeof(missing->folder), "%spretransform_smoke_shaders", SDL_GetBasePath());
    (void)SDL_CreateDirectory(missing->folder);
    const int sources[4] = { 11, 12, 13, 9 };
    for (uint32_t index = 0u; index < 4u; ++index) {
        (void)snprintf(missing->paths[index], sizeof(missing->paths[index]), "%s/%s%s", missing->folder,
            shader_names[sources[index]], SMOKE_SHADER_EXTENSION);
        assert(copy_file(shader_paths[sources[index]], missing->paths[index]));
    }
    char prerotate[1024];
    (void)snprintf(prerotate, sizeof(prerotate), "%s/%s%s", missing->folder, shader_names[14], SMOKE_SHADER_EXTENSION);
    (void)SDL_RemovePath(prerotate);
}

static void missing_folder_remove(const MissingFolder *missing) {
    for (uint32_t index = 0u; index < 4u; ++index) {
        (void)SDL_RemovePath(missing->paths[index]);
    }
    (void)SDL_RemovePath(missing->folder);
}

/* The test mode with shaders from a folder without production_prerotate.frag: the pass can't be made, the present
   still succeeds, the image gets the frame unrotated, there is no test image, the window remembers why, and the
   device's state stays OFF (nothing counted). A present from the folder that has it tries again: the test image is
   back. */
static void check_missing_shader(BTBHGPUDevice *device) {
    MissingFolder missing;
    missing_folder_make(&missing);
    SmokeWindow smoke = open_window(device, "pretransform smoke: no shader", WINDOW_WIDTH, WINDOW_HEIGHT, 0u);
    assert(btbh_gpu_window_set_pretransform_test(smoke.window, 90u));
    uint32_t width = 0u;
    uint32_t height = 0u;
    uint32_t bytes_per_pixel = 0u;
    for (uint32_t repeat = 0u; repeat < 2u; ++repeat) {
        BTBHGPUCanvasReport report;
        const BTBHGPUResult result = canvas_with(&smoke, true, missing.paths[0], missing.paths[1], missing.paths[2],
            &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "canvas: %s\n", report.message);
        }
        assert(result == BTBH_GPU_OK);
        assert(btbh_gpu_window_pretransform_degrees(smoke.window) == 90u);
        assert(read_test_image(&smoke, &width, &height, &bytes_per_pixel, NULL) == NULL);
    }
    assert(smoke.window->pretransform_failed && !smoke.window->pretransform_failed_counted);
    assert(btbh_gpu_device_pretransform_state(device) == BTBH_GPU_PRETRANSFORM_OFF);
    printf("missing shader (test mode): the present succeeds, no test image (%s)\n", smoke.window->pretransform_error);
    assert(strstr(smoke.window->pretransform_error, "production_prerotate.frag") != NULL);
    /* The folder that has it: tried again. */
    canvas(&smoke, true);
    assert(!smoke.window->pretransform_failed);
    uint8_t *image = read_test_image(&smoke, &width, &height, &bytes_per_pixel, NULL);
    assert(image != NULL);
    free(image);
    printf("missing shader (test mode): the folder that has it named, the test image is back\n");
    close_window(&smoke);
    missing_folder_remove(&missing);
}

/* ------------------------------------------------------------------------------------ Android's own path */

/* The device made to read as pre-rotating (or not again): what a patched SDL on Android gives. */
static void fake_prerotating(BTBHGPUDevice *device, bool on) {
    device->pretransform_requested = on;
    device->pretransform_active = on;
}

/* A window whose acquired images are the stand-in (the size a pre-rotating SDL gives, readable), SDL's window property
   at `degrees`. */
static SmokeWindow open_rotated_window(BTBHGPUDevice *device, const char *title, int degrees) {
    SmokeWindow smoke = open_window(device, title, WINDOW_WIDTH, WINDOW_HEIGHT, 0u);
    btbh_gpu_window_set_swapchain_stand_in_test(smoke.window, true);
    assert(SDL_SetNumberProperty(SDL_GetWindowProperties(smoke.window->window),
        BTBH_GPU_SDL_VK_PREROTATE_DEGREES_NUMBER, degrees));
    return smoke;
}

/* The latest frame's image (the stand-in), RGBA8, and its size. */
static uint8_t *read_image(SmokeWindow *smoke, uint32_t *width, uint32_t *height) {
    const uint32_t capacity = smoke->width * smoke->height * 8u;
    uint8_t *pixels = malloc(capacity);
    assert(pixels != NULL);
    uint32_t bytes_per_pixel = 0u;
    assert(btbh_gpu_window_readback_swapchain_stand_in_test(smoke->window, pixels, capacity, width, height,
        &bytes_per_pixel) == BTBH_GPU_OK);
    assert(bytes_per_pixel == 4u);
    return pixels;
}

static bool uniform(const uint8_t *pixels, uint32_t count, const uint8_t rgba[4]) {
    for (uint32_t index = 0u; index < count; ++index) {
        if (memcmp(pixels + (size_t)index * 4u, rgba, 4u) != 0) {
            return false;
        }
    }
    return true;
}

static bool pass_made(const SmokeWindow *smoke, SDL_GPUTextureFormat format) {
    for (uint32_t slot = 0u; slot < BTBH_GPU_PRETRANSFORM_PIPELINE_CAPACITY; ++slot) {
        if (smoke->window->pretransform_pipelines[slot] != NULL &&
            smoke->window->pretransform_pipeline_formats[slot] == format) {
            return true;
        }
    }
    return false;
}

static BTBHGPUResult clear_only(SmokeWindow *smoke, BTBHGPUWindowReport *report) {
    memset(report, 0, sizeof(*report));
    return btbh_gpu_window_present_clear(smoke->window, 40u, 80u, 120u, 255u, report);
}

/* Android's own record, as far as a desktop can take it: the device made to read as pre-rotating, SDL's window property
   at 90, 180 and 270 degrees, and each acquired image replaced by the stand-in (a readable texture of the size a
   pre-rotating SDL gives: the window's swapped for 90 and 270). */
static void check_android_path(BTBHGPUDevice *device) {
    fake_prerotating(device, true);
    assert(btbh_gpu_device_pretransform_state(device) == BTBH_GPU_PRETRANSFORM_ON);
    static const uint8_t clear_colour[4] = { 40u, 80u, 120u, 255u };
    static const uint8_t black[4] = { 0u, 0u, 0u, 255u };
    uint32_t width = 0u;
    uint32_t height = 0u;
    uint32_t bytes_per_pixel = 0u;
    BTBHGPUWindowReport window_report;

    /* A fresh window's present_clear with a read-back, before any shader paths: the image and the read-back get the
       colour (a clear needs no pass). */
    SmokeWindow smoke = open_rotated_window(device, "pretransform smoke: Android path", 90);
    const SDL_GPUTextureFormat format = SDL_GetGPUSwapchainTextureFormat(device->gpu, smoke.window->window);
    btbh_gpu_window_request_presented_frame_readback(smoke.window);
    assert(clear_only(&smoke, &window_report) == BTBH_GPU_OK);
    assert(window_report.drawable_width == smoke.width && window_report.drawable_height == smoke.height);
    assert(btbh_gpu_window_pretransform_degrees(smoke.window) == 90u);
    uint8_t *cleared = read_frame(&smoke);
    uint8_t *image = read_image(&smoke, &width, &height);
    assert(width == smoke.height && height == smoke.width);
    assert(uniform(cleared, smoke.width * smoke.height, clear_colour));
    assert(uniform(image, width * height, clear_colour));
    assert(!pass_made(&smoke, format) && !smoke.window->pretransform_failed);
    free(image);
    free(cleared);
    printf("Android path: a clear with a read-back before any shader paths: the %u x %u image and the read-back get "
           "the colour\n", (unsigned)width, (unsigned)height);

    /* The pass made as soon as the window learns its shader folder (what a scene prewarm or present does first),
       before any rotated present. */
    btbh_gpu_window_hdr_remember_shaders(smoke.window, shader_paths[10], SMOKE_SHADER_FORMAT);
    assert(pass_made(&smoke, format) && !smoke.window->pretransform_failed);

    /* The frame without the rotation, then every path at each: the image, rotated back, is the presented frame byte
       for byte (no path writes the image past the pass, nor gives the pass a wrong size); a scene's frame is the
       frame without the rotation; the drawable size stays the window's; the test mode set beside it is ignored. */
    const SDL_PropertiesID properties = SDL_GetWindowProperties(smoke.window->window);
    assert(SDL_SetNumberProperty(properties, BTBH_GPU_SDL_VK_PREROTATE_DEGREES_NUMBER, 0));
    frame(&smoke, PATH_SCENE, true);
    frame(&smoke, PATH_SCENE, true);
    assert(btbh_gpu_window_pretransform_degrees(smoke.window) == 0u);
    uint8_t *plain = read_frame(&smoke);
    assert(btbh_gpu_window_set_pretransform_test(smoke.window, 90u));
    for (uint32_t index = 0u; index < 3u; ++index) {
        const uint32_t degrees = 90u * (index + 1u);
        const bool quarter = degrees != 180u;
        assert(SDL_SetNumberProperty(properties, BTBH_GPU_SDL_VK_PREROTATE_DEGREES_NUMBER, (Sint64)degrees));
        for (uint32_t path = 0u; path < PATH_COUNT; ++path) {
            frame(&smoke, (SmokePath)path, false);
            assert(btbh_gpu_window_pretransform_degrees(smoke.window) == degrees);
            assert(read_test_image(&smoke, &width, &height, &bytes_per_pixel, NULL) == NULL);
            uint8_t *rotated_frame = read_frame(&smoke);
            image = read_image(&smoke, &width, &height);
            assert(width == (quarter ? smoke.height : smoke.width) && height == (quarter ? smoke.width : smoke.height));
            const uint32_t differing = rotated_differences(rotated_frame, smoke.width, smoke.height, image, width,
                height, 4u, degrees);
            uint32_t changed = 0u;
            if (path == PATH_SCENE) {
                for (uint32_t byte = 0u; byte < smoke.width * smoke.height * 4u; ++byte) {
                    changed += plain[byte] != rotated_frame[byte] ? 1u : 0u;
                }
            }
            char compared[96];
            compared[0] = '\0';
            if (path == PATH_SCENE) {
                (void)snprintf(compared, sizeof(compared), "; the frame against the unrotated one: %u bytes differ",
                    (unsigned)changed);
            }
            printf("Android path, %u degrees, %s: the image (%u x %u) rotated back against the frame: %u pixels "
                   "differ%s\n", (unsigned)degrees, path_names[path], (unsigned)width, (unsigned)height,
                (unsigned)differing, compared);
            assert(differing == 0u);
            assert(changed == 0u);
            if (degrees == 90u) {
                char name[64];
                (void)snprintf(name, sizeof(name), "android_path%u_image90", (unsigned)path);
                dump(name, image, width, height);
            }
            free(image);
            free(rotated_frame);
        }
    }
    assert(pass_made(&smoke, format) && !smoke.window->pretransform_failed);
    assert(btbh_gpu_device_pretransform_state(device) == BTBH_GPU_PRETRANSFORM_ON);
    free(plain);
    close_window(&smoke);

    /* A window whose shader folder lacks the pass: FAILED as soon as the folder is named, before any rotated frame;
       its presents fail with the reason, the image black and still submitted; a clear alone still shows; the folder
       that has it named: ON again, the present OK and right. */
    MissingFolder missing;
    missing_folder_make(&missing);
    smoke = open_rotated_window(device, "pretransform smoke: Android path, no shader", 90);
    const uint32_t lines_before_failure = state_lines;
    btbh_gpu_window_hdr_remember_shaders(smoke.window, missing.paths[1], SMOKE_SHADER_FORMAT);
    assert(smoke.window->pretransform_failed && smoke.window->pretransform_failed_counted);
    assert(btbh_gpu_device_pretransform_state(device) == BTBH_GPU_PRETRANSFORM_FAILED);
    /* (Since 0.34.1's delta review 2: one "failed" line, at once; none per frame.) */
    assert(state_lines == lines_before_failure + 1u);
    assert(strstr(last_state_line, ": failed, the rotation pass can't be made (") != NULL);
    assert(strstr(last_state_line, "names another shader folder that has it") != NULL);
    for (uint32_t repeat = 0u; repeat < 2u; ++repeat) {
        BTBHGPUCanvasReport report;
        const BTBHGPUResult result = canvas_with(&smoke, true, missing.paths[0], missing.paths[1], missing.paths[2],
            &report);
        assert(result == BTBH_GPU_DEVICE_FAILURE);
        assert(strstr(report.message, "BTBH_GPU_PRETRANSFORM") != NULL);
        assert(strstr(report.message, "production_prerotate.frag") != NULL);
        /* (Since the 0.34.1 delta review the reason first: the missing file's path survives the report's 255
           characters.) */
        assert(strstr(report.message, "missing or empty: ") != NULL);
        assert(btbh_gpu_window_pretransform_degrees(smoke.window) == 90u);
        image = read_image(&smoke, &width, &height);
        assert(width == smoke.height && height == smoke.width && uniform(image, width * height, black));
        free(image);
        if (repeat == 0u) {
            printf("Android path, no shader: FAILED, the present returns BTBH_GPU_DEVICE_FAILURE, the image black "
                   "(%s)\n", report.message);
        }
    }
    assert(btbh_gpu_device_pretransform_state(device) == BTBH_GPU_PRETRANSFORM_FAILED);
    assert(state_lines == lines_before_failure + 1u);
    assert(clear_only(&smoke, &window_report) == BTBH_GPU_OK);
    image = read_image(&smoke, &width, &height);
    assert(uniform(image, width * height, clear_colour));
    free(image);
    canvas(&smoke, true);
    assert(!smoke.window->pretransform_failed && !smoke.window->pretransform_failed_counted);
    assert(btbh_gpu_device_pretransform_state(device) == BTBH_GPU_PRETRANSFORM_ON);
    uint8_t *recovered = read_frame(&smoke);
    image = read_image(&smoke, &width, &height);
    assert(rotated_differences(recovered, smoke.width, smoke.height, image, width, height, 4u, 90u) == 0u);
    free(image);
    free(recovered);
    close_window(&smoke);
    /* A window that failed, destroyed: ON again. */
    smoke = open_rotated_window(device, "pretransform smoke: Android path, no shader 2", 90);
    btbh_gpu_window_hdr_remember_shaders(smoke.window, missing.paths[1], SMOKE_SHADER_FORMAT);
    assert(btbh_gpu_device_pretransform_state(device) == BTBH_GPU_PRETRANSFORM_FAILED);
    close_window(&smoke);
    assert(btbh_gpu_device_pretransform_state(device) == BTBH_GPU_PRETRANSFORM_ON);
    missing_folder_remove(&missing);
    printf("Android path, no shader: a clear alone still shows; the folder that has it named: ON, the image right; a "
           "failed window destroyed: ON\n");

    /* (Since the 0.34.1 delta review) A window held released after a lost surface whose claim failed: its folder named
       first then, and a scene prewarm's steps (the frame start, which tries the claim, then the early build), make no
       pass (SDL has no swapchain format for it) and fail nothing; the surface back, the first rotated frame makes the
       pass for the real format. */
    smoke = open_window(device, "pretransform smoke: Android path, released", WINDOW_WIDTH, WINDOW_HEIGHT, 0u);
    assert(SDL_SetNumberProperty(SDL_GetWindowProperties(smoke.window->window),
        BTBH_GPU_SDL_VK_PREROTATE_DEGREES_NUMBER, 180));
    const SDL_GPUTextureFormat claimed_format = SDL_GetGPUSwapchainTextureFormat(device->gpu, smoke.window->window);
    btbh_gpu_window_set_surface_lost_test(smoke.window, 1u);
    btbh_gpu_window_set_surface_claim_test(smoke.window, UINT32_MAX, false);
    assert(clear_only(&smoke, &window_report) == BTBH_GPU_OK);
    assert(clear_only(&smoke, &window_report) == BTBH_GPU_OK);
    assert(smoke.window->claimed && smoke.window->surface_released);
    assert(SDL_GetGPUSwapchainTextureFormat(device->gpu, smoke.window->window) == SDL_GPU_TEXTUREFORMAT_INVALID);
    btbh_gpu_window_hdr_remember_shaders(smoke.window, shader_paths[10], SMOKE_SHADER_FORMAT);
    btbh_gpu_window_hdr_frame_start(smoke.window);
    btbh_gpu_window_pretransform_warm(smoke.window);
    assert(smoke.window->surface_released);
    for (uint32_t slot = 0u; slot < BTBH_GPU_PRETRANSFORM_PIPELINE_CAPACITY; ++slot) {
        assert(smoke.window->pretransform_pipelines[slot] == NULL);
    }
    assert(!smoke.window->pretransform_failed && !smoke.window->pretransform_failed_counted);
    assert(btbh_gpu_device_pretransform_state(device) == BTBH_GPU_PRETRANSFORM_ON);
    btbh_gpu_window_set_surface_claim_test(smoke.window, 0u, false);
    /* (The prewarm's frame start used a try with no acquire after it: the next present's acquire takes it back,
       skipped; the one after tries.) */
    BTBHGPUCanvasReport released_report;
    uint32_t presents = 0u;
    for (; presents < 3u && smoke.window->surface_released; ++presents) {
        assert(canvas_with(&smoke, true, shader_paths[11], shader_paths[12], shader_paths[13], &released_report) ==
            BTBH_GPU_OK);
    }
    assert(!smoke.window->surface_released && !smoke.window->surface_lost);
    canvas(&smoke, true);
    assert(btbh_gpu_window_pretransform_degrees(smoke.window) == 180u);
    assert(pass_made(&smoke, claimed_format) && !smoke.window->pretransform_failed);
    assert(btbh_gpu_device_pretransform_state(device) == BTBH_GPU_PRETRANSFORM_ON);
    /* (Since 0.34.1's delta review 2) SDL holding no swapchain for a window the renderer holds claimed (only reachable
       behind the renderer's back, released here on Vulkan): the early build leaves the host's SDL error as it was. */
    const char *released_driver = SDL_GetGPUDeviceDriver(device->gpu);
    if (released_driver != NULL && strcmp(released_driver, "vulkan") == 0) {
        SDL_ReleaseWindowFromGPUDevice(device->gpu, smoke.window->window);
        (void)SDL_SetError("%s", "the host's error");
        btbh_gpu_window_pretransform_warm(smoke.window);
        assert(strcmp(SDL_GetError(), "the host's error") == 0);
    }
    close_window(&smoke);
    printf("Android path, released after a lost surface: the folder named and a prewarm's steps make no pass and fail "
           "nothing (ON); the surface back after %u presents, the 180-degree frame makes it for the real format\n",
        (unsigned)presents);

    /* (Since 0.34.1's delta review 2) A real HDR10 swapchain, where the display offers it (Vulkan only: SDL's rotation
       is): the switch's prewarm makes the pass for both formats and the encode's texture; an HDR frame uses it; back to
       SDR, the texture is released (and made again at the next switch). */
    smoke = open_rotated_window(device, "pretransform smoke: Android path, HDR10", 90);
    btbh_gpu_window_hdr_remember_shaders(smoke.window, shader_paths[10], SMOKE_SHADER_FORMAT);
    const char *driver = SDL_GetGPUDeviceDriver(device->gpu);
    if (driver != NULL && strcmp(driver, "vulkan") == 0 &&
        SDL_WindowSupportsGPUSwapchainComposition(device->gpu, smoke.window->window,
            SDL_GPU_SWAPCHAINCOMPOSITION_HDR10_ST2084)) {
        const SDL_GPUTextureFormat sdr_format = SDL_GetGPUSwapchainTextureFormat(device->gpu, smoke.window->window);
        BTBHGPUWindowHDRSettings forced;
        memset(&forced, 0, sizeof(forced));
        forced.mode = BTBH_GPU_HDR_MODE_FORCE;
        forced.composition = (uint8_t)BTBH_GPU_SWAPCHAIN_HDR10_ST2084;
        BTBHGPUWindowHDRState forced_state;
        assert(btbh_gpu_window_set_hdr(smoke.window, &forced, &forced_state) == BTBH_GPU_OK);
        assert(forced_state.active == 1u);
        const SDL_GPUTextureFormat hdr_format = SDL_GetGPUSwapchainTextureFormat(device->gpu, smoke.window->window);
        assert(hdr_format != sdr_format && pass_made(&smoke, hdr_format) && pass_made(&smoke, sdr_format));
        BTBHGPUTexture *scratch = smoke.window->pretransform_scratch;
        assert(scratch != NULL && scratch->width == smoke.width && scratch->height == smoke.height);
        canvas(&smoke, true);
        assert(btbh_gpu_window_pretransform_degrees(smoke.window) == 90u);
        assert(smoke.window->pretransform_scratch == scratch && !smoke.window->pretransform_failed);
        forced.mode = BTBH_GPU_HDR_MODE_OFF;
        assert(btbh_gpu_window_set_hdr(smoke.window, &forced, &forced_state) == BTBH_GPU_OK);
        assert(forced_state.active == 0u && smoke.window->pretransform_scratch == NULL);
        canvas(&smoke, true);
        assert(smoke.window->pretransform_scratch == NULL && !smoke.window->pretransform_failed);
        printf("Android path, HDR10 (90 degrees): the switch made the pass for formats %d and %d and the %u x %u "
               "encode texture, the HDR frame used it; back to SDR, released\n", (int)hdr_format, (int)sdr_format,
            (unsigned)smoke.width, (unsigned)smoke.height);
    } else {
        printf("Android path, HDR10: not offered here (%s), skipped\n", driver != NULL ? driver : "no driver");
    }
    close_window(&smoke);

    /* Simulated HDR: the encode into the simulated swapchain, the frame rotated into the SDR image. */
    set_env("BTBH_GPU_HDR_SIMULATE", "hdr10");
    smoke = open_window(device, "pretransform smoke: Android path, HDR", WINDOW_WIDTH, WINDOW_HEIGHT, 0u);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    assert(SDL_SetNumberProperty(SDL_GetWindowProperties(smoke.window->window),
        BTBH_GPU_SDL_VK_PREROTATE_DEGREES_NUMBER, 180));
    BTBHGPUWindowHDRSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.mode = BTBH_GPU_HDR_MODE_AUTO;
    settings.paper_white_nits = 203.0f;
    settings.peak_nits = 1000.0f;
    BTBHGPUWindowHDRState state;
    assert(btbh_gpu_window_set_hdr(smoke.window, &settings, &state) == BTBH_GPU_OK && state.active == 1u);
    /* (Since the 0.34.1 delta review) A present_clear before any shader paths: the encode goes through the pass, which
       has no folder to be made from; the present fails and the state says so. The first scene frame names the folder:
       ON. */
    assert(clear_only(&smoke, &window_report) == BTBH_GPU_WINDOW_FAILURE);
    assert(strstr(window_report.message, "no shader folder") != NULL);
    /* (Since 0.34.1's delta review 2: its own advice, not the missing shader's.) */
    assert(strstr(window_report.message, "give the window shader paths first") != NULL);
    assert(strstr(window_report.message, "ship production_prerotate.frag") == NULL);
    assert(strstr(last_state_line, "gives it shader paths, each under 1024 characters") != NULL);
    assert(btbh_gpu_device_pretransform_state(device) == BTBH_GPU_PRETRANSFORM_FAILED);
    printf("Android path, simulated HDR, a present_clear before any shader paths: FAILED (%s)\n",
        window_report.message);
    frame(&smoke, PATH_SCENE, false);
    assert(btbh_gpu_device_pretransform_state(device) == BTBH_GPU_PRETRANSFORM_ON);
    frame(&smoke, PATH_SCENE, false);
    assert(btbh_gpu_window_pretransform_degrees(smoke.window) == 180u);
    const uint32_t capacity = smoke.width * smoke.height * 4u;
    uint8_t *output = malloc(capacity);
    assert(output != NULL);
    assert(btbh_gpu_window_readback_hdr_output(smoke.window, output, capacity, &width, &height, &bytes_per_pixel) ==
        BTBH_GPU_OK);
    assert(width == smoke.width && height == smoke.height && bytes_per_pixel == 4u);
    free(output);
    close_window(&smoke);
    fake_prerotating(device, false);
    assert(SDL_GetAtomicInt(&device->pretransform_failed_windows) == 0);
    printf("Android path, simulated HDR (180 degrees): the folder named, ON; presents, the encode into the simulated "
           "swapchain\n");
}

/* ------------------------------------------------------------------------------------ the bench */

static int compare_doubles(const void *a, const void *b) {
    const double x = *(const double *)a;
    const double y = *(const double *)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

static void bench(BTBHGPUDevice *device, uint32_t width, uint32_t height) {
    SmokeWindow smoke = open_window(device, "pretransform smoke: bench", width, height,
        (uint8_t)BTBH_GPU_PRESENT_MODE_IMMEDIATE);
    printf("bench: %u x %u (asked %u x %u)\n", (unsigned)smoke.width, (unsigned)smoke.height, (unsigned)width,
        (unsigned)height);
    SDL_GPUDevice *gpu = smoke.window->device->gpu;
    enum { ROUNDS = 6, FRAMES = 100, MODES = 3 };
    static double times[MODES][ROUNDS * FRAMES];
    const char *const names[MODES] = {
        "into the image directly", "through the presented frame (blit)", "the same with the test rotation (+ pass)"
    };
    for (uint32_t warm = 0u; warm < 30u; ++warm) {
        assert(btbh_gpu_window_set_pretransform_test(smoke.window, warm % 2u == 0u ? 90u : 0u));
        btbh_gpu_window_request_presented_frame_readback(smoke.window);
        canvas(&smoke, true);
    }
    (void)SDL_WaitForGPUIdle(gpu);
    for (uint32_t round = 0u; round < ROUNDS; ++round) {
        for (uint32_t mode = 0u; mode < MODES; ++mode) {
            assert(btbh_gpu_window_set_pretransform_test(smoke.window, mode == 2u ? 90u : 0u));
            for (uint32_t index = 0u; index < FRAMES; ++index) {
                const uint64_t started = SDL_GetTicksNS();
                if (mode != 0u) {
                    btbh_gpu_window_request_presented_frame_readback(smoke.window);
                }
                canvas(&smoke, true);
                (void)SDL_WaitForGPUIdle(gpu);
                times[mode][round * FRAMES + index] = (double)(SDL_GetTicksNS() - started) / 1.0e6;
            }
        }
    }
    double medians[MODES];
    for (uint32_t mode = 0u; mode < MODES; ++mode) {
        qsort(times[mode], ROUNDS * FRAMES, sizeof(double), compare_doubles);
        medians[mode] = times[mode][ROUNDS * FRAMES / 2];
        printf("bench: %s: median %.3f ms a frame (p10 %.3f, p90 %.3f)\n", names[mode], medians[mode],
            times[mode][ROUNDS * FRAMES / 10], times[mode][ROUNDS * FRAMES * 9 / 10]);
    }
    printf("bench: the rotation pass: %.3f ms; the presented frame's blit: %.3f ms\n", medians[2] - medians[1],
        medians[1] - medians[0]);
    close_window(&smoke);
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    for (int index = 0; index < 15; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR,
            shader_names[index], SMOKE_SHADER_EXTENSION);
        FILE *file = fopen(shader_paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return SMOKE_SKIP;
        }
        fclose(file);
    }
    set_env("BTBH_GPU_PRETRANSFORM", NULL);
    set_env("BTBH_GPU_TEST_PRETRANSFORM", NULL);
    SDL_GetLogOutputFunction(&default_log, &default_log_data);
    SDL_SetLogOutputFunction(capture_log, NULL);
    BTBHGPUDeviceReport device_report;
    BTBHGPUDevice *device = make_device(0u, &device_report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", device_report.message);
        return SMOKE_SKIP;
    }
    const char *bench_size = getenv("BTBH_PRETRANSFORM_SMOKE_BENCH");
    if (bench_size != NULL && bench_size[0] != '\0') {
        unsigned width = 2400u;
        unsigned height = 1080u;
        if (SDL_sscanf(bench_size, "%ux%u", &width, &height) != 2) {
            width = 2400u;
            height = 1080u;
        }
        bench(device, width, height);
    } else {
        check_device_state();
        check_angle(device, 90u);
        check_angle(device, 180u);
        check_angle(device, 270u);
        check_hdr(device, "hdr10");
        check_hdr(device, "scrgb");
        check_switches(device);
        check_missing_shader(device);
        check_android_path(device);
    }
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    SDL_SetLogOutputFunction(default_log, default_log_data);
    printf("pretransform smoke passed\n");
    return 0;
}
