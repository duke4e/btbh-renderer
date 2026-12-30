/* HDR output (RFC 0017, since 0.17.0), offscreen: this PC's display is SDR, so the HDR path runs with
 * BTBH_GPU_HDR_SIMULATE, which keeps the swapchain SDR and encodes into a simulated one the test reads back.
 * - A plain window: SDR state and formats, the describe line, every refusal of btbh_gpu_window_set_hdr, AUTO and FORCE
 *   finding no HDR here (or, on an HDR display, taking it).
 * - Simulated HDR10 and scRGB windows (shown: the canvas needs a swapchain image), one scene with lit boxes and two
 *   emissive ones above the knee:
 *   - peak = paper white (P = 1): the HDR frame, read back as RGBA8, is the SDR frame within 1 code (SDR dithers);
 *   - the encode: every pixel of the simulated swapchain against the CPU reference applied to the RGBA16F frame (1 code
 *     of 10 bits for HDR10 with the dither off, 2e-3 relative for scRGB's halves), at P = 1 and P = 1000/203;
 *   - the highlight gain: with BTBH_GPU_HDR_DEBUG=heat the frame's alpha holds the scene's heat, and the P = 4.93
 *     frame over the P = 1 frame, in display light, is the CPU gain of that heat; a heat past the largest half (the
 *     LUT's alpha, exposure 1e6) gives P, no NaN through SMAA;
 *   - a change of nits while a frame is pending reaches the next frame (the pending one encodes with its own); the
 *     serial and hdr_changed for it; AUTO's re-check of a change SDL sends no event for;
 *   - an encode that can't be made: SDR at the next frame (SWITCH_FAILED), not retried until a switch;
 *   - the toggle: SDR and HDR ten times between frames with a prewarm after each switch: nothing made after the first
 *     round, every SDR frame the first one's to the byte;
 *   - a set_hdr that switches while a frame is pending is refused, a change of nits is taken;
 *   - Auto following the OS: the simulated display turns SDR and back, an SDL HDR event is pushed: the poll reports
 *     the change, the state reads pending, the next frame's start switches (the SDR frame the SDR one to the byte);
 *   - captures and copies: the frame-format copy exact, the copy into an SDR target the CPU fold within 1 code, the
 *     capture in RGBA16F; render_target_create_ex's flags;
 *   - the HDR tail with FXAA, SMAA, FSR 1, FSR 3, tilt-shift, the LUT and CAS: finite, under the tail's peak.
 *   - RCAS (0.51.1): its HDR shader on a made-up image against the CPU reference, against SDR's shader where every tap is
 *     at or under paper white, and unchanged beside a highlight; white and black edges under FSR 1 and FSR 3: no value
 *     above paper white, the picture P = 1 gives; a real highlight as bright as without an upscaler.
 * Phase 2 (0.21.0):
 * - the highlight controls' round trip, clamps and refusals, the state's values in use and the line's knee, tau and
 *   hsat; BTBH_GPU_HDR_KNEE and BTBH_GPU_HDR_SHOULDER winning (the TONE override bit) on the GPU too;
 * - a scene of unlit colours (fire, neon, a laser, white) whose heat names each pixel's colour: the GPU's highlight
 *   saturation, with a host knee and shoulder, against the CPU reference (btbh_hdr_highlight_pixel) from the P = 1
 *   frame, without a LUT (the output pass, and tilt-shift in its focus band) and with one (the LUT pass's second table
 *   sample, emulated on the CPU); saturation 0 is phase 1's lift (the CPU gain), and pixels at or below the knee keep
 *   their bytes; a change of the controls while a frame is pending reaches the next frame;
 * - the automatic peak, on a simulated display with its own report and luminance model (whatever the host): 1499 under
 *   Wine gives 800 (peak_source WINE_FALLBACK), elsewhere the report capped at 1000; Apple's EDR (relative luminance,
 *   a headroom and no peak) gives the headroom times paper white, capped at 1000 (EDR);
 * - the toggle with the LUT, CAS, tilt-shift and saturation: nothing made after the first round.
 * It needs a GPU and the production shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"
#include "btbh_gpu_hdr.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMOKE_SKIP 77
#define INSTANCE_FLOATS 24u
#define INSTANCE_COUNT 7u
#define WINDOW_WIDTH 160u
#define WINDOW_HEIGHT 96u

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

/* ACES, no anti-aliasing and no upscale (the render is the drawable size), no bloom: the frame is the output pass's. */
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

/* The scene: 0, the ground and four lit boxes, two unlit emissive boxes (an orange one at about 3 and a white one at
   12); 1 (0.21.0, the highlight check), every instance unlit: a dim ground and six colours of distinct heats; 2 (0.51.1,
   RCAS), every instance unlit: white, near white and grey boxes on a black ground. */
static int scene_set = 0;

static uint32_t smoke_batches(const SmokeWindow *smoke, BTBHGPUSceneGeometryBatch out[2]) {
    if (scene_set != 0) {
        out[0] = cube_batch(smoke, 0u, INSTANCE_COUNT);
        out[0].unlit_enabled = 1u;
        return 1u;
    }
    out[0] = cube_batch(smoke, 0u, 5u);
    out[1] = cube_batch(smoke, 5u, 2u);
    out[1].unlit_enabled = 1u;
    return 2u;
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

/* Scene 1's colours (linear, before exposure): the dim ground below every knee, then fire, magenta, cyan, a red laser,
   white and orange, whose largest channels (heats at exposure 1) are 0.35, 6, 4, 3, 9, 12 and 2. */
static const float highlight_colours[INSTANCE_COUNT][3] = {
    { 0.30f, 0.35f, 0.28f },
    { 6.0f, 2.1f, 0.3f },
    { 4.0f, 0.2f, 2.4f },
    { 0.15f, 2.1f, 3.0f },
    { 9.0f, 0.18f, 0.18f },
    { 12.0f, 12.0f, 12.0f },
    { 2.0f, 1.1f, 0.2f },
};

/* Scene 2's greys: black, then what ACES brings to 1 (12), 0.96 to 0.98 (3, 2) and lower. */
static const float edge_greys[INSTANCE_COUNT] = { 0.0f, 12.0f, 3.0f, 2.0f, 0.8f, 12.0f, 0.3f };

static void smoke_instances(float out[INSTANCE_COUNT][INSTANCE_FLOATS]) {
    if (scene_set != 0) {
        static const float places[INSTANCE_COUNT][6] = {
            { 0.0f, -0.05f, 0.0f, 10.0f, 0.1f, 10.0f },
            { -2.0f, 0.75f, -1.5f, 1.2f, 1.5f, 1.2f },
            { 2.2f, 1.0f, -2.0f, 1.0f, 2.0f, 1.4f },
            { -1.8f, 0.5f, 2.0f, 1.5f, 1.0f, 1.0f },
            { 1.4f, 0.4f, 1.6f, 0.8f, 0.8f, 0.8f },
            { 0.2f, 0.6f, 0.4f, 0.9f, 0.9f, 0.9f },
            { -0.6f, 0.5f, 1.0f, 0.6f, 0.8f, 0.6f },
        };
        for (uint32_t index = 0u; index < INSTANCE_COUNT; ++index) {
            const float *place = places[index];
            const float grey[3] = { edge_greys[index], edge_greys[index], edge_greys[index] };
            const float *colour = scene_set == 1 ? highlight_colours[index] : grey;
            put_instance(out[index], place[0], place[1], place[2], place[3], place[4], place[5],
                colour[0], colour[1], colour[2]);
        }
        return;
    }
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

/* A window (the HDR debug switches are read at its claim: set them before). */
static SmokeWindow open_window(BTBHGPUDevice *device, const char *title, bool hidden) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    const BTBHGPUWindowDescriptor descriptor = {
        .title = title,
        .width = WINDOW_WIDTH,
        .height = WINDOW_HEIGHT,
        .hidden = hidden ? 1u : 0u,
        .high_pixel_density = 0,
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

static BTBHGPUResult present_scene(SmokeWindow *smoke, const BTBHGPUScenePost *post, BTBHGPUSceneReport *report) {
    float view_projection[16];
    float right[3];
    float up[3];
    const float eye[3] = { 6.0f * sinf(0.6f), 3.5f, 6.0f * cosf(0.6f) };
    const float centre[3] = { 0.0f, 0.4f, 0.0f };
    look_at(eye, centre, 0.0f, view_projection, right, up);
    const BTBHGPUSceneLighting lighting = smoke_lighting();
    float instances[INSTANCE_COUNT][INSTANCE_FLOATS];
    smoke_instances(instances);
    BTBHGPUSceneGeometryBatch batches[2];
    const uint32_t batch_count = smoke_batches(smoke, batches);
    /* No upscale: the drawable size; FSR 1 from half of it; FSR 3 from two thirds (it needs 64 pixels or more). */
    uint32_t render_width = smoke->width;
    uint32_t render_height = smoke->height;
    if (post->upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3) {
        render_width = smoke->width * 2u / 3u;
        render_height = smoke->height * 2u / 3u;
    } else if (post->upscale_mode != BTBH_GPU_SCENE_UPSCALE_LINEAR) {
        render_width = smoke->width / 2u;
        render_height = smoke->height / 2u;
    }
    return btbh_gpu_window_scene_present_instances(smoke->window, shader_paths[0], shader_paths[1], shader_paths[2],
        shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7], shader_paths[8],
        shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, render_width, render_height, view_projection, right, up,
        eye, &lighting, post, &instances[0][0], INSTANCE_COUNT, INSTANCE_COUNT, batches, batch_count, 30u, 50u, 80u,
        255u, report);
}

static BTBHGPUResult prewarm(SmokeWindow *smoke, const BTBHGPUScenePost *post) {
    const BTBHGPUSceneLighting lighting = smoke_lighting();
    BTBHGPUSceneGeometryBatch batches[2];
    const uint32_t batch_count = smoke_batches(smoke, batches);
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = btbh_gpu_window_scene_prewarm(smoke->window, shader_paths[0], shader_paths[1],
        shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, smoke->width, smoke->height,
        &lighting, post, batches, batch_count, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "prewarm: %s\n", report.message);
    }
    return result;
}

static void canvas(SmokeWindow *smoke) {
    BTBHGPUCanvasPass pass;
    memset(&pass, 0, sizeof(pass));
    BTBHGPUCanvasReport report;
    const BTBHGPUResult result = btbh_gpu_window_canvas_present(smoke->window, shader_paths[11], shader_paths[12],
        shader_paths[13], SMOKE_SHADER_FORMAT, NULL, 0u, NULL, 0u, &pass, 1u, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "canvas: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
}

/* The upscaling the last frame ran (BTBHGPUSceneReport.upscale_mode). */
static uint8_t last_upscale_mode;

/* A frame: the scene, then the canvas with the presented frame kept for the read-backs. */
static void frame(SmokeWindow *smoke, const BTBHGPUScenePost *post) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = present_scene(smoke, post, &report);
    last_upscale_mode = report.upscale_mode;
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "scene: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    btbh_gpu_window_request_presented_frame_readback(smoke->window);
    canvas(smoke);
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

static float *read_frame(SmokeWindow *smoke) {
    const uint32_t count = smoke->width * smoke->height * 4u;
    uint16_t *halves = malloc(count * sizeof(uint16_t));
    float *values = malloc(count * sizeof(float));
    assert(halves != NULL && values != NULL);
    BTBHGPUCanvasReport report;
    assert(btbh_gpu_window_readback_presented_frame_rgba16f(
        smoke->window, halves, count * (uint32_t)sizeof(uint16_t), &report) == BTBH_GPU_OK);
    for (uint32_t index = 0u; index < count; ++index) {
        values[index] = btbh_hdr_half_to_float(halves[index]);
    }
    free(halves);
    return values;
}

/* The simulated swapchain as floats (RGB10A2 words unpacked, or halves). */
static float *read_output(SmokeWindow *smoke, uint32_t *bytes_per_pixel) {
    const uint32_t capacity = smoke->width * smoke->height * 8u;
    uint8_t *raw = malloc(capacity);
    float *values = malloc(smoke->width * smoke->height * 4u * sizeof(float));
    assert(raw != NULL && values != NULL);
    uint32_t width = 0u;
    uint32_t height = 0u;
    assert(btbh_gpu_window_readback_hdr_output(smoke->window, raw, capacity, &width, &height, bytes_per_pixel) ==
        BTBH_GPU_OK);
    assert(width == smoke->width && height == smoke->height);
    for (uint32_t pixel = 0u; pixel < width * height; ++pixel) {
        if (*bytes_per_pixel == 4u) {
            uint32_t word;
            memcpy(&word, raw + pixel * 4u, sizeof(word));
            values[pixel * 4u] = (float)(word & 0x3ffu) / 1023.0f;
            values[pixel * 4u + 1u] = (float)((word >> 10) & 0x3ffu) / 1023.0f;
            values[pixel * 4u + 2u] = (float)((word >> 20) & 0x3ffu) / 1023.0f;
            values[pixel * 4u + 3u] = (float)(word >> 30) / 3.0f;
        } else {
            uint16_t halves[4];
            memcpy(halves, raw + pixel * 8u, sizeof(halves));
            for (uint32_t channel = 0u; channel < 4u; ++channel) {
                values[pixel * 4u + channel] = btbh_hdr_half_to_float(halves[channel]);
            }
        }
    }
    free(raw);
    return values;
}

/* 0.21.0: the highlight controls every set_hdr below passes (0: the defaults). */
static float set_knee = 0.0f;
static float set_shoulder = 0.0f;
static float set_saturation = 0.0f;

static BTBHGPUWindowHDRState set_hdr(SmokeWindow *smoke, uint8_t mode, float paper, float peak) {
    BTBHGPUWindowHDRSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.mode = mode;
    settings.paper_white_nits = paper;
    settings.peak_nits = peak;
    settings.highlight_knee = set_knee;
    settings.highlight_shoulder = set_shoulder;
    settings.highlight_saturation = set_saturation;
    BTBHGPUWindowHDRState state;
    const BTBHGPUResult result = btbh_gpu_window_set_hdr(smoke->window, &settings, &state);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "set_hdr: %s\n", state.message);
    }
    assert(result == BTBH_GPU_OK);
    return state;
}

/* The encode of every pixel against the CPU reference applied to the frame: HDR10 within 1 code of 10 bits (dither
   off), scRGB within 2e-3 relative (halves). Both sides of the scRGB comparison are halves or floats, with no 8- or
   10-bit step between them: the frame read back as halves, the encode's output as halves. One rounding of a value to a
   half is at most 2^-10 of it (measured 0.0010 on Vulkan), so 2e-3 is twice that. The scRGB scale is the renderer's
   (btbh_gpu_hdr_latch_frame): paper white / 80 nits, but 1 where luminance is relative (Apple's EDR, 1.0 = the
   system's SDR white; v0.19.1's test took paper white / 80 there too, which the Mac's check.sh failed). */
static void check_encode(SmokeWindow *smoke, const BTBHGPUWindowHDRState *state, const char *what) {
    float *frame_values = read_frame(smoke);
    uint32_t bytes_per_pixel = 0u;
    float *output = read_output(smoke, &bytes_per_pixel);
    const uint32_t composition = state->composition;
    assert(bytes_per_pixel == (composition == BTBH_GPU_SWAPCHAIN_HDR10_ST2084 ? 4u : 8u));
    const float linear_scale = state->relative_luminance != 0u
        ? 1.0f
        : state->paper_white_nits / BTBH_HDR_SCRGB_NITS;
    float largest_error = 0.0f;
    uint32_t largest_pixel = 0u;
    uint32_t largest_channel = 0u;
    float largest_got = 0.0f;
    float largest_expected = 0.0f;
    uint32_t above_peak = 0u;
    for (uint32_t pixel = 0u; pixel < smoke->width * smoke->height; ++pixel) {
        float expected[3];
        btbh_hdr_encode_pixel(&frame_values[pixel * 4u], composition, state->paper_white_nits,
            state->highlight_ratio, linear_scale, expected);
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const float got = output[pixel * 4u + channel];
            float error = fabsf(got - expected[channel]);
            if (composition == BTBH_GPU_SWAPCHAIN_HDR10_ST2084) {
                error *= 1023.0f;
            } else {
                error /= fmaxf(fabsf(expected[channel]), 1.0e-2f);
            }
            if (error > largest_error) {
                largest_error = error;
                largest_pixel = pixel;
                largest_channel = channel;
                largest_got = got;
                largest_expected = expected[channel];
            }
        }
        const float largest_frame = fmaxf(frame_values[pixel * 4u], fmaxf(frame_values[pixel * 4u + 1u],
            frame_values[pixel * 4u + 2u]));
        if (largest_frame > powf(state->highlight_ratio, 1.0f / 2.2f) * 1.002f) {
            above_peak += 1u;
        }
    }
    printf("%s: encode error %.4f (%s), frame pixels above the peak %u\n", what, (double)largest_error,
        composition == BTBH_GPU_SWAPCHAIN_HDR10_ST2084 ? "10-bit codes" : "relative", above_peak);
    /* (The worst value, for a failure on another GPU: where, the frame's half, what came out and what the CPU makes.) */
    printf("%s: largest at %u,%u channel %u: frame %.6f, encoded %.6f, expected %.6f (scale %.4f)\n", what,
        largest_pixel % smoke->width, largest_pixel / smoke->width, largest_channel,
        (double)frame_values[largest_pixel * 4u + largest_channel], (double)largest_got, (double)largest_expected,
        (double)linear_scale);
    if (composition == BTBH_GPU_SWAPCHAIN_HDR10_ST2084) {
        assert(largest_error <= 1.0f);
    } else {
        assert(largest_error <= 2.0e-3f);
    }
    assert(above_peak == 0u);
    free(frame_values);
    free(output);
}

static void check_plain_window(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "HDR smoke: plain", true);
    BTBHGPUWindowHDRState state;
    /* The HDR probing (SDL's window properties and compositions, the display's name; the claim's too) keeps the host's
       SDL error. */
    (void)SDL_SetError("%s", "the host's own error");
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    char probe_line[BTBH_GPU_HDR_DESCRIBE_CAPACITY];
    (void)btbh_gpu_window_hdr_describe(smoke.window, probe_line, sizeof(probe_line));
    assert(strcmp(SDL_GetError(), "the host's own error") == 0);
    SDL_ClearError();
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    assert(state.serial >= 1u);
    assert(state.mode == BTBH_GPU_HDR_MODE_OFF && state.active == 0u);
    assert(state.composition == BTBH_GPU_SWAPCHAIN_SDR);
    assert(state.frame_format == state.swapchain_format && state.target_format == state.swapchain_format);
    assert(state.supported[0] == 1u);
    assert(state.highlight_ratio == 1.0f);
    assert(state.paper_white_nits == BTBH_GPU_HDR_DEFAULT_PAPER_WHITE_NITS);
    assert(state.fallback == BTBH_GPU_HDR_FALLBACK_NONE);
    /* 0.19.1: nothing has changed since the claim, and no debug switch is in force. */
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_CLAIM && state.overrides == 0u);
    assert(state.change_reserved[0] == 0u && state.reserved[0] == 0u);
    /* 0.21.0: on this real display, the automatic peak by what it reports: Apple's EDR headroom (relative luminance), or
       no peak above paper white (the default). No scene has presented, so the knee and the default shoulder wait for its
       tone mapper; no saturation. */
    if (state.relative_luminance != 0u && state.hdr_headroom > 1.0f) {
        assert(state.peak_source == BTBH_GPU_HDR_PEAK_EDR && state.peak_nits == fminf(
            state.hdr_headroom * state.paper_white_nits, BTBH_GPU_HDR_AUTO_PEAK_CAP_NITS));
    } else if (state.display_peak_nits <= state.paper_white_nits) {
        assert(state.peak_source == BTBH_GPU_HDR_PEAK_DEFAULT && state.peak_nits == BTBH_GPU_HDR_DEFAULT_PEAK_NITS);
    }
    assert(state.highlight_knee == 0.0f && state.highlight_shoulder == 0.0f && state.highlight_saturation == 0.0f);
    char line[BTBH_GPU_HDR_DESCRIBE_CAPACITY];
    const uint32_t length = btbh_gpu_window_hdr_describe(smoke.window, line, sizeof(line));
    assert(length > 0u && length < sizeof(line) && strncmp(line, "BTBH_GPU_HDR event=claim", 24) == 0);
    assert(strstr(line, "metadata=0 (SDL 3.4 has no call)") != NULL);
    assert(strstr(line, " cause=claim overrides=none") != NULL);
    assert(strstr(line, " knee=auto tau=auto hsat=0.00 metadata=0") != NULL);
    assert(strstr(line, " peak_source=") != NULL && strstr(line, " switch_ms=") != NULL);
    printf("plain (%u characters): %s\n", length, line);
    char tiny[8];
    assert(btbh_gpu_window_hdr_describe(smoke.window, tiny, sizeof(tiny)) == 7u && strlen(tiny) == 7u);
    assert(btbh_gpu_window_hdr_describe(NULL, line, sizeof(line)) == 0u);
    assert(btbh_gpu_window_hdr_state(NULL, &state) == BTBH_GPU_INVALID_ARGUMENT);
    assert(btbh_gpu_window_hdr_state(smoke.window, NULL) == BTBH_GPU_INVALID_ARGUMENT);

    /* Refusals. */
    BTBHGPUWindowHDRSettings settings;
    memset(&settings, 0, sizeof(settings));
    assert(btbh_gpu_window_set_hdr(NULL, &settings, &state) == BTBH_GPU_INVALID_ARGUMENT);
    assert(btbh_gpu_window_set_hdr(smoke.window, NULL, &state) == BTBH_GPU_INVALID_ARGUMENT);
    assert(btbh_gpu_window_set_hdr(smoke.window, &settings, NULL) == BTBH_GPU_INVALID_ARGUMENT);
    settings.mode = 3u;
    assert(btbh_gpu_window_set_hdr(smoke.window, &settings, &state) == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(state.message, "mode") != NULL);
    settings.mode = BTBH_GPU_HDR_MODE_AUTO;
    settings.composition = 1u;
    assert(btbh_gpu_window_set_hdr(smoke.window, &settings, &state) == BTBH_GPU_INVALID_ARGUMENT);
    settings.composition = 0u;
    settings.flags = 1u;
    assert(btbh_gpu_window_set_hdr(smoke.window, &settings, &state) == BTBH_GPU_INVALID_ARGUMENT);
    settings.flags = 0u;
    settings.reserved[1] = 1u;
    assert(btbh_gpu_window_set_hdr(smoke.window, &settings, &state) == BTBH_GPU_INVALID_ARGUMENT);
    settings.reserved[1] = 0u;
    /* 0.21.0: the highlight controls, refused when not finite or below 0 (0.20.x refused any non-zero value there). */
    float *const controls[3] = {
        &settings.highlight_knee, &settings.highlight_shoulder, &settings.highlight_saturation
    };
    const float bad_values[3] = { NAN, -0.5f, INFINITY };
    for (uint32_t control = 0u; control < 3u; ++control) {
        for (uint32_t bad = 0u; bad < 3u; ++bad) {
            *controls[control] = bad_values[bad];
            assert(btbh_gpu_window_set_hdr(smoke.window, &settings, &state) == BTBH_GPU_INVALID_ARGUMENT);
            assert(strstr(state.message, "Highlight controls") != NULL);
        }
        *controls[control] = 0.0f;
    }
    settings.paper_white_nits = NAN;
    assert(btbh_gpu_window_set_hdr(smoke.window, &settings, &state) == BTBH_GPU_INVALID_ARGUMENT);
    settings.paper_white_nits = -1.0f;
    assert(btbh_gpu_window_set_hdr(smoke.window, &settings, &state) == BTBH_GPU_INVALID_ARGUMENT);
    settings.paper_white_nits = 0.0f;
    settings.peak_nits = INFINITY;
    assert(btbh_gpu_window_set_hdr(smoke.window, &settings, &state) == BTBH_GPU_INVALID_ARGUMENT);
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK && state.mode == BTBH_GPU_HDR_MODE_OFF);
    /* (A refusal changes nothing: still the claim's.) */
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_CLAIM);

    /* AUTO and FORCE: HDR only where this machine's swapchain offers it. */
    const bool offered = state.supported[2] != 0u || state.supported[3] != 0u;
    const uint32_t claim_serial = state.serial;
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 0.0f, 0.0f);
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_HOST && state.serial != claim_serial);
    printf("plain AUTO: active %u available %u fallback %u (%s)\n", state.active, state.available, state.fallback,
        state.message);
    if (!offered) {
        assert(state.active == 0u && state.available == 0u);
        assert(state.fallback == BTBH_GPU_HDR_FALLBACK_UNSUPPORTED);
        state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_FORCE, 0.0f, 0.0f);
        assert(state.active == 0u && state.fallback == BTBH_GPU_HDR_FALLBACK_UNSUPPORTED);
    }
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_OFF, 0.0f, 0.0f);
    assert(state.active == 0u && state.fallback == BTBH_GPU_HDR_FALLBACK_NONE);
    /* Nits: defaults and clamps. */
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_OFF, 20.0f, 50000.0f);
    assert(state.paper_white_nits == 80.0f && state.peak_nits == 10000.0f);
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_OFF, 300.0f, 100.0f);
    assert(state.paper_white_nits == 300.0f && state.peak_nits == 300.0f);
    assert(state.peak_source == BTBH_GPU_HDR_PEAK_SETTING);
    /* The snapshot reports the change once. */
    BTBHGPUPlatformSnapshot snapshot;
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 1u);
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 0u);
    /* 0.21.0: the highlight controls' round trip and clamps; a change takes a new serial and raises no hdr_changed. */
    BTBHGPUPlatformSnapshot drained;
    const uint32_t before_controls = state.serial;
    set_knee = 1.6f;
    set_shoulder = 6.4f;
    set_saturation = 0.5f;
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_OFF, 300.0f, 100.0f);
    assert(state.highlight_knee == 1.6f && state.highlight_shoulder == 6.4f && state.highlight_saturation == 0.5f);
    assert(state.serial != before_controls && state.change_cause == BTBH_GPU_HDR_CAUSE_HOST);
    assert(btbh_gpu_window_poll_events(smoke.window, &drained) == BTBH_GPU_OK && drained.hdr_changed == 0u);
    char controls_line[BTBH_GPU_HDR_DESCRIBE_CAPACITY];
    (void)btbh_gpu_window_hdr_describe(smoke.window, controls_line, sizeof(controls_line));
    assert(strstr(controls_line, " knee=1.600 tau=6.400 hsat=0.50 ") != NULL);
    set_knee = 0.01f;
    set_shoulder = 1.0e9f;
    set_saturation = 2.0f;
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_OFF, 300.0f, 100.0f);
    assert(state.highlight_knee == 0.05f && state.highlight_shoulder == 10000.0f && state.highlight_saturation == 1.0f);
    set_knee = 5000.0f;
    set_shoulder = 0.0f;
    set_saturation = 0.0f;
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_OFF, 300.0f, 100.0f);
    /* (The host's knee; the default shoulder, 8 times it.) */
    assert(state.highlight_knee == 1000.0f && state.highlight_shoulder == 8000.0f);
    set_knee = 0.0f;
    set_shoulder = 3.0f;
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_OFF, 300.0f, 100.0f);
    /* (The knee waits for a scene's tone mapper; the host's shoulder doesn't.) */
    assert(state.highlight_knee == 0.0f && state.highlight_shoulder == 3.0f);
    set_shoulder = 0.0f;
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_OFF, 300.0f, 100.0f);
    assert(btbh_gpu_window_poll_events(smoke.window, &drained) == BTBH_GPU_OK && drained.hdr_changed == 0u);
    /* Render targets: the flag's refusal; frame format in SDR is the target format. */
    BTBHGPUTextureReport texture_report;
    assert(btbh_gpu_window_render_target_create_ex(smoke.window, 8u, 8u, BTBH_GPU_TEXTURE_FILTER_LINEAR, 2u,
        &texture_report) == NULL && texture_report.result == BTBH_GPU_INVALID_ARGUMENT);
    BTBHGPUTexture *target = btbh_gpu_window_render_target_create_ex(smoke.window, 8u, 8u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_RENDER_TARGET_FRAME_FORMAT, &texture_report);
    assert(target != NULL && target->format == smoke.window->sdr_format);
    /* 0.19.1: in SDR a FRAME_FORMAT target is in the target format, and btbh_gpu_texture_info says so. */
    BTBHGPUTextureInfo info;
    assert(btbh_gpu_texture_info(target, &info) == BTBH_GPU_OK);
    assert(info.format == state.target_format && info.format != BTBH_GPU_TEXTURE_FORMAT_INVALID);
    assert(info.width == 8u && info.height == 8u && info.flags == BTBH_GPU_TEXTURE_INFO_RENDER_TARGET);
    memset(&info, 0xff, sizeof(info));
    assert(btbh_gpu_texture_info(NULL, &info) == BTBH_GPU_INVALID_ARGUMENT && info.width == 0u && info.format == 0);
    assert(btbh_gpu_texture_info(target, NULL) == BTBH_GPU_INVALID_ARGUMENT);
    btbh_gpu_texture_destroy(target);
    btbh_gpu_window_destroy(smoke.window);
}

/* P = 1 gives the SDR picture; the encode at P = 1 and 4.93; the gain against the CPU from the heat in alpha. */
static void check_simulated(BTBHGPUDevice *device, const char *simulate) {
    set_env("BTBH_GPU_HDR_SIMULATE", simulate);
    set_env("BTBH_GPU_HDR_DITHER", "0");
    set_env("BTBH_GPU_HDR_DEBUG", "heat");
    char title[64];
    (void)snprintf(title, sizeof(title), "HDR smoke: %s", simulate);
    SmokeWindow smoke = open_window(device, title, false);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    set_env("BTBH_GPU_HDR_DITHER", NULL);
    set_env("BTBH_GPU_HDR_DEBUG", NULL);
    const BTBHGPUScenePost post = smoke_post();

    frame(&smoke, &post);
    uint8_t *sdr = read_rgba8(&smoke);

    BTBHGPUWindowHDRState state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 203.0f);
    assert(state.active == 1u && state.available == 1u);
    const bool hdr10 = strcmp(simulate, "hdr10") == 0;
    assert(state.composition == (hdr10 ? BTBH_GPU_SWAPCHAIN_HDR10_ST2084 : BTBH_GPU_SWAPCHAIN_HDR_EXTENDED_LINEAR));
    assert(state.swapchain_format ==
        (hdr10 ? BTBH_GPU_TEXTURE_FORMAT_RGB10A2_UNORM : BTBH_GPU_TEXTURE_FORMAT_RGBA16_FLOAT));
    assert(state.frame_format == BTBH_GPU_TEXTURE_FORMAT_RGBA16_FLOAT);
    assert(state.target_format != BTBH_GPU_TEXTURE_FORMAT_RGBA16_FLOAT);
    assert(state.highlight_ratio == 1.0f);
    char line[BTBH_GPU_HDR_DESCRIBE_CAPACITY];
    (void)btbh_gpu_window_hdr_describe(smoke.window, line, sizeof(line));
    printf("%s: %s\n", simulate, line);

    frame(&smoke, &post);
    uint8_t *flat = read_rgba8(&smoke);
    uint32_t differing = 0u;
    int largest = 0;
    for (uint32_t index = 0u; index < smoke.width * smoke.height * 4u; ++index) {
        if (index % 4u == 3u) {
            continue;
        }
        const int difference = abs((int)sdr[index] - (int)flat[index]);
        largest = difference > largest ? difference : largest;
        differing += difference != 0 ? 1u : 0u;
    }
    printf("%s: P = 1 against SDR: %u channels differ, largest %d\n", simulate, differing, largest);
    assert(largest <= 1);
    check_encode(&smoke, &state, hdr10 ? "HDR10, P = 1" : "scRGB, P = 1");
    float *at_one = read_frame(&smoke);

    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
    assert(state.active == 1u && fabsf(state.highlight_ratio - 1000.0f / 203.0f) < 1.0e-4f);
    frame(&smoke, &post);
    check_encode(&smoke, &state, hdr10 ? "HDR10, P = 4.93" : "scRGB, P = 4.93");
    float *lifted = read_frame(&smoke);
    const float knee = btbh_hdr_knee_input(BTBH_HDR_TONEMAP_ACES, 1.0f, BTBH_HDR_KNEE_OUTPUT);
    float largest_gain_error = 0.0f;
    uint32_t lifted_pixels = 0u;
    uint32_t below_knee_changed = 0u;
    for (uint32_t pixel = 0u; pixel < smoke.width * smoke.height; ++pixel) {
        const float heat = at_one[pixel * 4u + 3u];
        assert(fabsf(heat - lifted[pixel * 4u + 3u]) <= 1.0e-3f * fmaxf(heat, 1.0f));
        const float expected = btbh_hdr_gain(heat, state.highlight_ratio, knee, BTBH_HDR_SHOULDER_SCALE * knee);
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const float base = at_one[pixel * 4u + channel];
            if (base < 0.05f) {
                continue;
            }
            const float measured = powf(lifted[pixel * 4u + channel] / base, 2.2f);
            largest_gain_error = fmaxf(largest_gain_error, fabsf(measured - expected) / expected);
            if (heat <= knee && lifted[pixel * 4u + channel] != base) {
                below_knee_changed += 1u;
            }
        }
        lifted_pixels += expected > 1.01f ? 1u : 0u;
    }
    printf("%s: gain against the CPU: largest relative error %.4f over %u lifted pixels; %u values at or below the "
        "knee changed\n", simulate, (double)largest_gain_error, lifted_pixels, below_knee_changed);
    assert(lifted_pixels > 50u);
    assert(largest_gain_error <= 0.01f);
    assert(below_knee_changed == 0u);
    free(at_one);
    free(lifted);
    free(sdr);
    free(flat);
    btbh_gpu_window_destroy(smoke.window);
}

static uint8_t *identity_lut_pixels(void);

/* SDR and HDR ten times between frames, each switch followed by a prewarm: nothing made after the first round. With
   `graded` (0.21.0) the post has the LUT, CAS and tilt-shift, and HDR highlight saturation 1 with a knee and shoulder. */
static void check_toggle(BTBHGPUDevice *device, bool graded) {
    set_env("BTBH_GPU_HDR_SIMULATE", "hdr10");
    SmokeWindow smoke = open_window(device, "HDR smoke: toggle", false);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    BTBHGPUScenePost post = smoke_post();
    BTBHGPUTexture *lut = NULL;
    if (graded) {
        uint8_t *lut_bytes = identity_lut_pixels();
        BTBHGPUTextureReport texture_report;
        lut = btbh_gpu_window_texture_create_rgba8_ex(smoke.window, lut_bytes, 512u, 512u, 0u,
            BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
            &texture_report);
        free(lut_bytes);
        assert(lut != NULL);
        post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
        post.lut_enabled = 1u;
        post.lut_texture = lut;
        post.cas_enabled = 1u;
        post.cas_sharpness = 0.5f;
        post.tilt_shift_enabled = 1u;
        post.focus_point_x = 0.5f;
        post.focus_point_y = 0.5f;
        post.focus_direction_x = 1.0f;
        post.focus_half_width = 0.1f;
        post.maximum_radius_pixels = 6.0f;
        set_knee = 0.9f;
        set_shoulder = 2.5f;
        set_saturation = 1.0f;
    }
    uint8_t *first_sdr = NULL;
    uint64_t made_after_round = 0u;
    uint32_t first_switches = 0u;
    for (uint32_t round = 0u; round < 5u; ++round) {
        for (uint32_t hdr = 0u; hdr < 2u; ++hdr) {
            const BTBHGPUWindowHDRState state =
                set_hdr(&smoke, hdr != 0u ? BTBH_GPU_HDR_MODE_FORCE : BTBH_GPU_HDR_MODE_OFF, 0.0f, 0.0f);
            assert(state.active == hdr);
            if (round == 0u && hdr == 0u) {
                first_switches = state.switch_count;
            }
            BTBHGPUCreationStats before;
            btbh_gpu_creation_stats(&before);
            assert(prewarm(&smoke, &post) == BTBH_GPU_OK);
            frame(&smoke, &post);
            BTBHGPUCreationStats after;
            btbh_gpu_creation_stats(&after);
            if (round > 0u) {
                made_after_round += after.graphics_pipelines - before.graphics_pipelines;
            }
            if (hdr == 0u) {
                uint8_t *pixels = read_rgba8(&smoke);
                if (first_sdr == NULL) {
                    first_sdr = pixels;
                } else {
                    assert(memcmp(first_sdr, pixels, smoke.width * smoke.height * 4u) == 0);
                    free(pixels);
                }
            }
        }
    }
    BTBHGPUWindowHDRState state;
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    printf("toggle%s: %u switches, %llu pipelines made after the first round, every SDR frame the first one's\n",
        graded ? " (LUT, CAS, tilt-shift, saturation 1)" : "", state.switch_count - first_switches,
        (unsigned long long)made_after_round);
    assert(state.switch_count - first_switches == 9u);
    assert(made_after_round == 0u);

    /* Pending: a switch is refused, nits are taken. */
    BTBHGPUSceneReport report;
    assert(present_scene(&smoke, &post, &report) == BTBH_GPU_OK);
    BTBHGPUWindowHDRSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.mode = BTBH_GPU_HDR_MODE_OFF;
    assert(btbh_gpu_window_set_hdr(smoke.window, &settings, &state) == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(state.message, "pending") != NULL && state.active == 1u);
    settings.mode = BTBH_GPU_HDR_MODE_FORCE;
    settings.peak_nits = 600.0f;
    settings.highlight_knee = set_knee;
    settings.highlight_shoulder = set_shoulder;
    settings.highlight_saturation = set_saturation;
    assert(btbh_gpu_window_set_hdr(smoke.window, &settings, &state) == BTBH_GPU_OK);
    assert(state.peak_nits == 600.0f && state.active == 1u);
    canvas(&smoke);
    free(first_sdr);
    set_knee = 0.0f;
    set_shoulder = 0.0f;
    set_saturation = 0.0f;
    if (lut != NULL) {
        btbh_gpu_texture_destroy(lut);
    }
    btbh_gpu_window_destroy(smoke.window);
}

/* A change of nits while a frame is pending reaches the next frame: the pending one encodes (and lifts) with the
   numbers it started with. A change of nits takes a new serial and raises no hdr_changed; hdr_state with nothing
   changed keeps the serial. */
static void check_frame_nits(BTBHGPUDevice *device) {
    set_env("BTBH_GPU_HDR_SIMULATE", "hdr10");
    set_env("BTBH_GPU_HDR_DITHER", "0");
    SmokeWindow smoke = open_window(device, "HDR smoke: frame nits", false);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    set_env("BTBH_GPU_HDR_DITHER", NULL);
    const BTBHGPUScenePost post = smoke_post();
    const BTBHGPUWindowHDRState before = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
    assert(before.active == 1u);
    frame(&smoke, &post);
    BTBHGPUPlatformSnapshot snapshot;
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 1u);

    BTBHGPUSceneReport report;
    assert(present_scene(&smoke, &post, &report) == BTBH_GPU_OK);
    const BTBHGPUWindowHDRState after = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 300.0f, 600.0f);
    assert(after.paper_white_nits == 300.0f && after.peak_nits == 600.0f && after.serial != before.serial);
    btbh_gpu_window_request_presented_frame_readback(smoke.window);
    canvas(&smoke);
    check_encode(&smoke, &before, "nits changed while the frame was pending: the frame's own");
    float *values = read_frame(&smoke);
    const float new_peak = powf(after.highlight_ratio, 1.0f / 2.2f);
    uint32_t above_new_peak = 0u;
    for (uint32_t index = 0u; index < smoke.width * smoke.height * 4u; ++index) {
        above_new_peak += index % 4u != 3u && values[index] > new_peak * 1.01f ? 1u : 0u;
    }
    free(values);
    printf("frame nits: %u values above the new peak in the pending frame (its gain kept P = %.2f)\n",
        above_new_peak, (double)before.highlight_ratio);
    assert(above_new_peak > 20u);
    frame(&smoke, &post);
    check_encode(&smoke, &after, "the next frame: the new nits");

    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 0u);
    BTBHGPUWindowHDRState first;
    BTBHGPUWindowHDRState second;
    assert(btbh_gpu_window_hdr_state(smoke.window, &first) == BTBH_GPU_OK);
    assert(btbh_gpu_window_hdr_state(smoke.window, &second) == BTBH_GPU_OK);
    assert(first.serial == second.serial && memcmp(&first, &second, sizeof(first)) == 0);
    printf("frame nits: serial %u kept by two states, no hdr_changed for a change of nits\n", (unsigned)first.serial);
    btbh_gpu_window_destroy(smoke.window);
}

/* The encode pass can't be made (its shader is missing beside the others): the frame that found it out still shows,
   the window falls back to SDR at the next frame's start (SWITCH_FAILED, "encode", logged), nothing is tried again
   until a set_hdr switch, which tries once. */
static void check_encode_unavailable(BTBHGPUDevice *device) {
    const char *temp = SDL_getenv("TEMP");
    temp = temp != NULL ? temp : SDL_getenv("TMPDIR");
    temp = temp != NULL ? temp : "/tmp";
    char directory[1024];
    (void)snprintf(directory, sizeof(directory), "%s/btbh_hdr_smoke_no_encode", temp);
    (void)SDL_CreateDirectory(directory);
    SDL_PathInfo directory_info;
    assert(SDL_GetPathInfo(directory, &directory_info) && directory_info.type == SDL_PATHTYPE_DIRECTORY);
    int count = 0;
    /* (Every file beside the shaders, which the scene reads too: its BRDF table.) */
    char **names = SDL_GlobDirectory(BTBH_GPU_SMOKE_SHADER_DIR, "*", 0, &count);
    assert(names != NULL && count > 14);
    int copied = 0;
    for (int index = 0; index < count; ++index) {
        char source[1024];
        char target[1024];
        (void)snprintf(source, sizeof(source), "%s/%s", BTBH_GPU_SMOKE_SHADER_DIR, names[index]);
        SDL_PathInfo source_info;
        if (strcmp(names[index], "production_hdr_encode.frag" SMOKE_SHADER_EXTENSION) == 0 ||
            !SDL_GetPathInfo(source, &source_info) || source_info.type != SDL_PATHTYPE_FILE) {
            continue;
        }
        (void)snprintf(target, sizeof(target), "%s/%s", directory, names[index]);
        size_t size = 0u;
        void *bytes = SDL_LoadFile(source, &size);
        assert(bytes != NULL && SDL_SaveFile(target, bytes, size));
        SDL_free(bytes);
        copied += 1;
    }
    char saved_paths[14][1024];
    memcpy(saved_paths, shader_paths, sizeof(saved_paths));
    for (int index = 0; index < 14; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", directory, shader_names[index],
            SMOKE_SHADER_EXTENSION);
    }

    set_env("BTBH_GPU_HDR_SIMULATE", "hdr10");
    SmokeWindow smoke = open_window(device, "HDR smoke: no encode", false);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    const BTBHGPUScenePost post = smoke_post();
    BTBHGPUWindowHDRState state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
    assert(state.active == 1u);
    frame(&smoke, &post);
    assert(smoke.window->hdr_encode_failed);
    BTBHGPUPlatformSnapshot snapshot;
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK);
    frame(&smoke, &post);
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    char line[BTBH_GPU_HDR_DESCRIBE_CAPACITY];
    (void)btbh_gpu_window_hdr_describe(smoke.window, line, sizeof(line));
    printf("no encode: %s\n", line);
    assert(state.active == 0u && state.fallback == BTBH_GPU_HDR_FALLBACK_SWITCH_FAILED);
    assert(strstr(state.message, "encode is unavailable") != NULL);
    assert(strstr(line, "event=encode") != NULL);
    /* 0.19.1: the renderer's own fall back to SDR, in the line too: its cause comes before the long reason, which the
       line's capacity cut before 0.21.0. Since 0.21.0 the capacity (1024) holds the reason and switch_ms too. */
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_FALLBACK);
    assert(strstr(line, " serial=") != NULL && strstr(line, " cause=fallback overrides=simulate gpu=") != NULL);
    assert(strstr(line, "\" switch_ms=") != NULL && strlen(line) + 1u < sizeof(line));
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 1u);
    BTBHGPUCreationStats before;
    btbh_gpu_creation_stats(&before);
    for (uint32_t repeat = 0u; repeat < 3u; ++repeat) {
        frame(&smoke, &post);
    }
    BTBHGPUCreationStats after;
    btbh_gpu_creation_stats(&after);
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK && state.active == 0u);
    assert(after.shaders == before.shaders && after.graphics_pipelines == before.graphics_pipelines);
    /* A set_hdr switch tries once more: the prewarm can't make it either, so SDR at once. */
    (void)set_hdr(&smoke, BTBH_GPU_HDR_MODE_OFF, 203.0f, 1000.0f);
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
    (void)btbh_gpu_window_hdr_describe(smoke.window, line, sizeof(line));
    assert(state.active == 0u && state.fallback == BTBH_GPU_HDR_FALLBACK_SWITCH_FAILED);
    assert(strstr(line, "event=encode") != NULL);
    frame(&smoke, &post);
    printf("no encode: %d files copied without the encode; SDR at the next frame, not retried, once more on a "
        "switch\n", copied);
    btbh_gpu_window_destroy(smoke.window);

    memcpy(shader_paths, saved_paths, sizeof(saved_paths));
    for (int index = 0; index < count; ++index) {
        char target[1024];
        (void)snprintf(target, sizeof(target), "%s/%s", directory, names[index]);
        (void)SDL_RemovePath(target);
    }
    (void)SDL_RemovePath(directory);
    SDL_free(names);
}

/* Auto following the OS: the simulated display reports SDR, then HDR again, each time with an SDL HDR event. */
static void push_hdr_event(SmokeWindow *smoke) {
    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_EVENT_WINDOW_HDR_STATE_CHANGED;
    event.window.windowID = SDL_GetWindowID(smoke->window->window);
    assert(SDL_PushEvent(&event));
}

static void check_auto(BTBHGPUDevice *device) {
    set_env("BTBH_GPU_HDR_SIMULATE", "hdr10");
    SmokeWindow smoke = open_window(device, "HDR smoke: auto", false);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    const BTBHGPUScenePost post = smoke_post();
    frame(&smoke, &post);
    uint8_t *sdr = read_rgba8(&smoke);
    BTBHGPUWindowHDRState state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 0.0f, 0.0f);
    assert(state.active == 1u && state.peak_nits == 1000.0f && state.paper_white_nits == 203.0f);
    /* 0.19.1: the host's own change; BTBH_GPU_HDR_SIMULATE is a debug switch in force. */
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_HOST && state.overrides == BTBH_GPU_HDR_OVERRIDE_SIMULATE);
    const uint32_t host_serial = state.serial;
    frame(&smoke, &post);
    BTBHGPUPlatformSnapshot snapshot;
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK);
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_HOST && state.serial == host_serial);

    smoke.window->hdr_simulate_os_sdr = true;
    push_hdr_event(&smoke);
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 1u);
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    assert(state.active == 1u && state.available == 0u && state.fallback == BTBH_GPU_HDR_FALLBACK_PENDING);
    /* 0.19.1: the SDL event is the latest change from the poll that saw it. */
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_SYSTEM && state.serial != host_serial);
    frame(&smoke, &post);
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    assert(state.active == 0u && state.fallback == BTBH_GPU_HDR_FALLBACK_OS_SDR);
    assert(state.mode == BTBH_GPU_HDR_MODE_AUTO);
    /* (The frame start's switch the event led to is the system's too.) */
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_SYSTEM);
    uint8_t *after = read_rgba8(&smoke);
    assert(memcmp(sdr, after, smoke.width * smoke.height * 4u) == 0);
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 1u);
    char line[BTBH_GPU_HDR_DESCRIBE_CAPACITY];
    (void)btbh_gpu_window_hdr_describe(smoke.window, line, sizeof(line));
    assert(strstr(line, "event=switch") != NULL && strstr(line, "fallback=os_sdr") != NULL);
    printf("auto, OS to SDR: %s\n", line);

    smoke.window->hdr_simulate_os_sdr = false;
    push_hdr_event(&smoke);
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 1u);
    frame(&smoke, &post);
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    assert(state.active == 1u && state.fallback == BTBH_GPU_HDR_FALLBACK_NONE);
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_SYSTEM);
    (void)btbh_gpu_window_hdr_describe(smoke.window, line, sizeof(line));
    assert(strstr(line, " cause=system overrides=simulate") != NULL);
    printf("auto, OS back to HDR: %s\n", line);

    /* 0.19.1: an SDL event that changes nothing SDL reports, then the host's own set_hdr (a change of nits) before the
       next frame: the frame start finds nothing else changed, so the state stays the host's (its serial set_hdr's), not
       the event's. */
    push_hdr_event(&smoke);
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 1u);
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_SYSTEM);
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 250.0f, 1000.0f);
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_HOST);
    const uint32_t nits_serial = state.serial;
    frame(&smoke, &post);
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_HOST && state.serial == nits_serial && state.active == 1u);
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 0.0f, 0.0f);
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK);

    /* 0.19.1 (review L2): an event that does change what SDL reports (the simulated display turns SDR), then a set_hdr
       of nits alone, which doesn't ask SDL: the frame start finds the change and switches to SDR, so the state is the
       system's, with a serial after set_hdr's (and the next poll reports it). */
    smoke.window->hdr_simulate_os_sdr = true;
    push_hdr_event(&smoke);
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 1u);
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 250.0f, 1000.0f);
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_HOST && state.active == 1u);
    const uint32_t nits_only_serial = state.serial;
    frame(&smoke, &post);
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_SYSTEM && state.serial != nits_only_serial);
    assert(state.active == 0u && state.fallback == BTBH_GPU_HDR_FALLBACK_OS_SDR);
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 1u);
    /* (Back to HDR, as the system's.) */
    smoke.window->hdr_simulate_os_sdr = false;
    push_hdr_event(&smoke);
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 1u);
    frame(&smoke, &post);
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    assert(state.active == 1u && state.change_cause == BTBH_GPU_HDR_CAUSE_SYSTEM);
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK);
    /* The same event, then a set_hdr that changes the mode (FORCE), which asks SDL: the frame start finds nothing new,
       so the state stays the host's, its serial set_hdr's. FORCE keeps HDR on the composition the display offers. */
    smoke.window->hdr_simulate_os_sdr = true;
    push_hdr_event(&smoke);
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 1u);
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_FORCE, 250.0f, 1000.0f);
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_HOST && state.active == 1u && state.available == 0u);
    const uint32_t mode_serial = state.serial;
    frame(&smoke, &post);
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_HOST && state.serial == mode_serial && state.active == 1u);
    printf("auto, an event that changes SDL's answer: after a set_hdr of nits the system's (a new serial), after one "
           "of the mode the host's (its serial)\n");
    /* (Back to AUTO on an HDR display.) */
    smoke.window->hdr_simulate_os_sdr = false;
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 0.0f, 0.0f);
    assert(state.active == 1u);
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK);

    /* No event (SDL's answer changes silently, as Wine's lists may): hdr_state sees it (a new serial, PENDING) and the
       next frame switches; with no call at all, the frame start's re-check a second later. */
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK);
    BTBHGPUWindowHDRState quiet;
    assert(btbh_gpu_window_hdr_state(smoke.window, &quiet) == BTBH_GPU_OK);
    const uint32_t quiet_serial = quiet.serial;
    smoke.window->hdr_simulate_os_sdr = true;
    assert(btbh_gpu_window_hdr_state(smoke.window, &quiet) == BTBH_GPU_OK);
    assert(quiet.serial != quiet_serial && quiet.active == 1u && quiet.fallback == BTBH_GPU_HDR_FALLBACK_PENDING);
    assert(quiet.change_cause == BTBH_GPU_HDR_CAUSE_RECHECK);
    frame(&smoke, &post);
    assert(btbh_gpu_window_hdr_state(smoke.window, &quiet) == BTBH_GPU_OK);
    assert(quiet.active == 0u && quiet.fallback == BTBH_GPU_HDR_FALLBACK_OS_SDR);
    assert(quiet.change_cause == BTBH_GPU_HDR_CAUSE_RECHECK);
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 1u);
    smoke.window->hdr_simulate_os_sdr = false;
    frame(&smoke, &post);
    SDL_Delay(1100u);
    frame(&smoke, &post);
    assert(btbh_gpu_window_hdr_state(smoke.window, &quiet) == BTBH_GPU_OK && quiet.active == 1u);
    assert(quiet.change_cause == BTBH_GPU_HDR_CAUSE_RECHECK);
    assert(btbh_gpu_window_poll_events(smoke.window, &snapshot) == BTBH_GPU_OK && snapshot.hdr_changed == 1u);
    (void)btbh_gpu_window_hdr_describe(smoke.window, line, sizeof(line));
    printf("auto, no event: PENDING seen by hdr_state, SDR at the next frame, HDR again by the re-check: %s\n", line);
    free(sdr);
    free(after);
    btbh_gpu_window_destroy(smoke.window);
}

/* 0.19.1: the debug switches that override the host's settings, in the state's overrides. BTBH_GPU_HDR=off over a
   simulated HDR10 display: the host's AUTO is kept but the window stays SDR (an option row should say so). */
static void check_overrides(BTBHGPUDevice *device) {
    set_env("BTBH_GPU_HDR_SIMULATE", "hdr10");
    set_env("BTBH_GPU_HDR", "off");
    set_env("BTBH_GPU_HDR_NITS", "300,600");
    /* (Delta review D3: a value that isn't a number is no override; 0.21.0's first fixes took it as 0.) */
    set_env("BTBH_GPU_HDR_HSAT", "x");
    SmokeWindow smoke = open_window(device, "HDR smoke: overrides", true);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    set_env("BTBH_GPU_HDR", NULL);
    set_env("BTBH_GPU_HDR_NITS", NULL);
    set_env("BTBH_GPU_HDR_HSAT", NULL);
    assert(smoke.window->hdr_saturation_override < 0.0f);
    BTBHGPUWindowHDRState state;
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    const uint8_t all = (uint8_t)(BTBH_GPU_HDR_OVERRIDE_MODE | BTBH_GPU_HDR_OVERRIDE_NITS |
        BTBH_GPU_HDR_OVERRIDE_SIMULATE);
    assert(state.overrides == all && state.change_cause == BTBH_GPU_HDR_CAUSE_CLAIM);
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
    assert(state.overrides == all && state.mode == BTBH_GPU_HDR_MODE_OFF && state.active == 0u);
    assert(state.paper_white_nits == 300.0f && state.peak_nits == 600.0f);
    assert(state.change_cause == BTBH_GPU_HDR_CAUSE_HOST);
    char line[BTBH_GPU_HDR_DESCRIBE_CAPACITY];
    (void)btbh_gpu_window_hdr_describe(smoke.window, line, sizeof(line));
    assert(strstr(line, " cause=host overrides=mode,nits,simulate") != NULL);
    printf("overrides: %s\n", line);
    btbh_gpu_window_destroy(smoke.window);
}

/* ---- Phase 2 (0.21.0) ------------------------------------------------------------------------------------------ */

/* The smoke's identity table (512 x 512, 64 tiles of 64 x 64), its bytes kept for the CPU emulation. */
static uint8_t *identity_lut_pixels(void) {
    uint8_t *lut_pixels = malloc(512u * 512u * 4u);
    assert(lut_pixels != NULL);
    for (uint32_t y = 0u; y < 512u; ++y) {
        for (uint32_t x = 0u; x < 512u; ++x) {
            const uint32_t blue = (y / 64u) * 8u + x / 64u;
            uint8_t *texel = &lut_pixels[(y * 512u + x) * 4u];
            texel[0] = (uint8_t)((x % 64u) * 255u / 63u);
            texel[1] = (uint8_t)((y % 64u) * 255u / 63u);
            texel[2] = (uint8_t)(blue * 255u / 63u);
            texel[3] = 255u;
        }
    }
    return lut_pixels;
}

/* A bilinear sample of the table at uv (clamped), as the GPU's linear sampler takes it. */
static void lut_bilinear(const uint8_t *pixels, float u, float v, float out[3]) {
    const float x = u * 512.0f - 0.5f;
    const float y = v * 512.0f - 0.5f;
    const float fx = floorf(x);
    const float fy = floorf(y);
    const float ax = x - fx;
    const float ay = y - fy;
    for (int channel = 0; channel < 3; ++channel) {
        float corners[4];
        for (int corner = 0; corner < 4; ++corner) {
            int cx = (int)fx + (corner & 1);
            int cy = (int)fy + (corner >> 1);
            cx = cx < 0 ? 0 : (cx > 511 ? 511 : cx);
            cy = cy < 0 ? 0 : (cy > 511 ? 511 : cy);
            corners[corner] = (float)pixels[((uint32_t)cy * 512u + (uint32_t)cx) * 4u + (uint32_t)channel] / 255.0f;
        }
        const float top = corners[0] + (corners[1] - corners[0]) * ax;
        const float bottom = corners[2] + (corners[3] - corners[2]) * ax;
        out[channel] = top + (bottom - top) * ay;
    }
}

/* production_lut.frag.hlsl's grade_lut_prepared on the CPU. */
static void lut_prepared(const uint8_t *pixels, const float prepared[3], float out[3]) {
    float raw[3];
    for (int channel = 0; channel < 3; ++channel) {
        raw[channel] = btbh_hdr_saturate(powf(prepared[channel] > 0.0f ? prepared[channel] : 0.0f, 1.0f / 2.2f));
    }
    const float blue_index = raw[2] * 63.0f;
    const float lower_index = floorf(blue_index);
    const float upper_index = fminf(63.0f, lower_index + 1.0f);
    const float su = 0.5f / 512.0f + raw[0] * (63.0f / 512.0f);
    const float sv = 0.5f / 512.0f + raw[1] * (63.0f / 512.0f);
    float lower[3];
    float upper[3];
    lut_bilinear(pixels, fmodf(lower_index, 8.0f) / 8.0f + su, floorf(lower_index / 8.0f) / 8.0f + sv, lower);
    lut_bilinear(pixels, fmodf(upper_index, 8.0f) / 8.0f + su, floorf(upper_index / 8.0f) / 8.0f + sv, upper);
    const float blend = blue_index - lower_index;
    for (int channel = 0; channel < 3; ++channel) {
        const float value = lower[channel] + (upper[channel] - lower[channel]) * blend;
        out[channel] = powf(value > 0.0f ? value : 0.0f, 2.2f);
    }
}

/* The colour (scene 1's index) a pixel's heat names, or -1: heats differ by 10 % or more. */
static int colour_of_heat(float heat, float exposure) {
    for (int index = 0; index < (int)INSTANCE_COUNT; ++index) {
        const float stored[3] = {
            btbh_hdr_half_to_float(btbh_hdr_float_to_half(highlight_colours[index][0])),
            btbh_hdr_half_to_float(btbh_hdr_float_to_half(highlight_colours[index][1])),
            btbh_hdr_half_to_float(btbh_hdr_float_to_half(highlight_colours[index][2])),
        };
        const float expected = btbh_hdr_heat(exposure, stored[0], stored[1], stored[2]);
        if (fabsf(heat - expected) <= 2.0e-3f * expected) {
            return index;
        }
    }
    return -1;
}

static float light_saturation(const float value[3]) {
    float light[3];
    for (int channel = 0; channel < 3; ++channel) {
        light[channel] = btbh_hdr_display_light(value[channel]);
    }
    const float largest = fmaxf(light[0], fmaxf(light[1], light[2]));
    const float smallest = fminf(light[0], fminf(light[1], light[2]));
    return largest > 0.0f ? 1.0f - smallest / largest : 0.0f;
}

/* One look of the highlight check: every pixel whose heat names a colour, the frame at P = 4.93 with saturation sigma
   against the CPU reference from the P = 1 frame (v_sdr; with a LUT, the grade it encodes) and the heat. */
typedef struct HighlightResult {
    float largest_error;
    uint32_t compared;
    uint32_t saturated;
    uint32_t below_knee_changed;
} HighlightResult;

static HighlightResult compare_highlights(SmokeWindow *smoke, const float *at_one, const float *frame_values,
    const BTBHGPUWindowHDRState *state, float exposure, float knee, float shoulder, float sigma, const uint8_t *lut,
    const float *phase1) {
    HighlightResult result;
    memset(&result, 0, sizeof(result));
    for (uint32_t pixel = 0u; pixel < smoke->width * smoke->height; ++pixel) {
        const float *sdr = &at_one[pixel * 4u];
        const float *got = &frame_values[pixel * 4u];
        const float heat = sdr[3];
        if (heat <= knee) {
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                result.below_knee_changed += got[channel] != sdr[channel] ? 1u : 0u;
            }
        }
        const int colour = colour_of_heat(heat, exposure);
        if (colour < 0) {
            continue;
        }
        const float stored[3] = {
            btbh_hdr_half_to_float(btbh_hdr_float_to_half(highlight_colours[colour][0])),
            btbh_hdr_half_to_float(btbh_hdr_float_to_half(highlight_colours[colour][1])),
            btbh_hdr_half_to_float(btbh_hdr_float_to_half(highlight_colours[colour][2])),
        };
        float chroma[3];
        btbh_hdr_scene_chroma(stored, 1.0f, chroma);
        float expected[3];
        if (lut != NULL) {
            /* The LUT pass: its grade (the P = 1 frame's encoding inverted), the colour through the table, the blend in
               the output pass's units; the output pass: the gain and the fit. */
            float graded[3];
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                graded[channel] = btbh_hdr_srgb_to_linear(sdr[channel]);
            }
            float graded_chroma[3];
            lut_prepared(lut, chroma, graded_chroma);
            float written[3];
            btbh_hdr_lut_highlight(graded, graded_chroma,
                btbh_hdr_saturation_weight(heat, knee, shoulder, sigma), written);
            float encoded[3];
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                encoded[channel] = btbh_hdr_linear_to_srgb(written[channel]);
            }
            btbh_hdr_highlight_pixel(encoded, heat, chroma, 0, state->highlight_ratio, knee, shoulder, sigma, expected);
        } else {
            btbh_hdr_highlight_pixel(sdr, heat, chroma, 1, state->highlight_ratio, knee, shoulder, sigma, expected);
        }
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            result.largest_error = fmaxf(result.largest_error,
                fabsf(got[channel] - expected[channel]) / fmaxf(expected[channel], 0.05f));
        }
        result.compared += 1u;
        if (phase1 != NULL && btbh_hdr_saturation_weight(heat, knee, shoulder, sigma) > 0.05f &&
            light_saturation(got) > light_saturation(&phase1[pixel * 4u]) + 0.01f) {
            result.saturated += 1u;
        }
    }
    return result;
}

/* production_cas.frag.hlsl's CAS on the CPU at an interior pixel of an image (4 floats a pixel, RGB used), and with
   `clamp_hdr` CAS-HDR's clamp (0.21.0, review L1 and delta D1): each channel capped at max(highest tap, 1), and where a
   tap holds a value above 1 the result within the taps' own range, channel by channel. */
static void cas_pixel(const float *image, uint32_t width, uint32_t x, uint32_t y, float sharpness, bool clamp_hdr,
    float out[3]) {
    const float *taps[5] = {
        &image[((y - 1u) * width + x) * 4u], &image[(y * width + x - 1u) * 4u], &image[(y * width + x) * 4u],
        &image[(y * width + x + 1u) * 4u], &image[((y + 1u) * width + x) * 4u],
    };
    float minimum_green = taps[0][1];
    float maximum_green = taps[0][1];
    float lowest[3] = { taps[0][0], taps[0][1], taps[0][2] };
    float highest[3] = { taps[0][0], taps[0][1], taps[0][2] };
    for (uint32_t tap = 1u; tap < 5u; ++tap) {
        minimum_green = fminf(minimum_green, taps[tap][1]);
        maximum_green = fmaxf(maximum_green, taps[tap][1]);
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            lowest[channel] = fminf(lowest[channel], taps[tap][channel]);
            highest[channel] = fmaxf(highest[channel], taps[tap][channel]);
        }
    }
    const float amplitude = 1.0f / (8.0f + (5.0f - 8.0f) * btbh_hdr_saturate(sharpness));
    const float amount = sqrtf(btbh_hdr_saturate(fminf(1.0f - maximum_green, minimum_green) /
        fmaxf(maximum_green, 0.0001f)));
    const float weight = -amplitude * amount;
    const bool over = fmaxf(highest[0], fmaxf(highest[1], highest[2])) > 1.0f;
    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        const float sum = taps[0][channel] + taps[1][channel] + taps[3][channel] + taps[4][channel];
        float value = (taps[2][channel] + sum * weight) / (1.0f + 4.0f * weight);
        if (clamp_hdr) {
            value = over
                ? fminf(fmaxf(value, lowest[channel]), highest[channel])
                : fminf(value, fmaxf(highest[channel], 1.0f));
        }
        out[channel] = value;
    }
}

static float encoded_luminance(const float value[3]) {
    const float light[3] = {
        btbh_hdr_display_light(value[0]), btbh_hdr_display_light(value[1]), btbh_hdr_display_light(value[2])
    };
    return btbh_hdr_luminance(light);
}

/* Review L1: the LUT, CAS and highlight saturation 1 (P = 4.93, the host's knee and shoulder) on the GPU against the
   CPU: the LUT pass from the P = 1 frame without CAS (its grade, and the colour each heat names), CAS-HDR, the output
   pass. And how much CAS changes a lifted pixel's luminance: phase 1 (saturation 0), saturation 1 without CAS-HDR's
   clamp (0.21.0's first build) and with it. */
static void check_cas_case(SmokeWindow *smoke, const BTBHGPUScenePost *post, const float *at_one,
    const uint8_t *lut_bytes, float knee, float shoulder) {
    BTBHGPUScenePost cas = *post;
    cas.cas_enabled = 1u;
    cas.cas_sharpness = 0.8f;
    set_saturation = 1.0f;
    const BTBHGPUWindowHDRState state = set_hdr(smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
    frame(smoke, &cas);
    float *got = read_frame(smoke);
    const uint32_t width = smoke->width;
    const uint32_t height = smoke->height;
    const uint32_t count = width * height;
    /* The LUT pass's output at each pixel (halves), for sigma 1 and sigma 0; -1 in alpha where unknown. */
    float *written[2];
    for (uint32_t model = 0u; model < 2u; ++model) {
        written[model] = malloc(count * 4u * sizeof(float));
        assert(written[model] != NULL);
    }
    for (uint32_t pixel = 0u; pixel < count; ++pixel) {
        const float heat = at_one[pixel * 4u + 3u];
        float graded[3];
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            graded[channel] = btbh_hdr_srgb_to_linear(at_one[pixel * 4u + channel]);
        }
        const float weight = btbh_hdr_saturation_weight(heat, knee, shoulder, 1.0f);
        float blended[3];
        bool known = true;
        if (weight > 0.0f) {
            const int colour = colour_of_heat(heat, 1.0f);
            if (colour < 0) {
                known = false;
                memcpy(blended, graded, sizeof(blended));
            } else {
                const float stored[3] = {
                    btbh_hdr_half_to_float(btbh_hdr_float_to_half(highlight_colours[colour][0])),
                    btbh_hdr_half_to_float(btbh_hdr_float_to_half(highlight_colours[colour][1])),
                    btbh_hdr_half_to_float(btbh_hdr_float_to_half(highlight_colours[colour][2])),
                };
                float chroma[3];
                btbh_hdr_scene_chroma(stored, 1.0f, chroma);
                float graded_chroma[3];
                lut_prepared(lut_bytes, chroma, graded_chroma);
                btbh_hdr_lut_highlight(graded, graded_chroma, weight, blended);
            }
        } else {
            memcpy(blended, graded, sizeof(blended));
        }
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            written[0][pixel * 4u + channel] = btbh_hdr_half_to_float(btbh_hdr_float_to_half(blended[channel]));
            written[1][pixel * 4u + channel] = btbh_hdr_half_to_float(btbh_hdr_float_to_half(graded[channel]));
        }
        written[0][pixel * 4u + 3u] = known ? heat : -1.0f;
        written[1][pixel * 4u + 3u] = heat;
    }
    /* The output pass on a value (sigma 1: unclamped where its weight is above 0; sigma 0: saturate). */
    float largest_error = 0.0f;
    uint32_t compared = 0u;
    uint32_t lifted = 0u;
    /* CAS's relative luminance change on lifted pixels, signed: 0 phase 1, 1 saturation 1 unclamped, 2 CAS-HDR. */
    float *changes[3];
    for (uint32_t model = 0u; model < 3u; ++model) {
        changes[model] = malloc(count * sizeof(float));
        assert(changes[model] != NULL);
    }
    for (uint32_t y = 1u; y + 1u < height; ++y) {
        for (uint32_t x = 1u; x + 1u < width; ++x) {
            const uint32_t pixel = y * width + x;
            const uint32_t neighbours[5] = { pixel - width, pixel - 1u, pixel, pixel + 1u, pixel + width };
            bool known = true;
            for (uint32_t tap = 0u; tap < 5u; ++tap) {
                known = known && written[0][neighbours[tap] * 4u + 3u] >= 0.0f;
            }
            if (!known) {
                continue;
            }
            const float heat = at_one[pixel * 4u + 3u];
            float results[5][3];
            /* 0: sigma 1, CAS-HDR (clamped); 1: sigma 1, unclamped; 2: sigma 1, no CAS; 3: sigma 0, CAS; 4: sigma 0,
               no CAS. */
            for (uint32_t model = 0u; model < 5u; ++model) {
                const float sigma = model < 3u ? 1.0f : 0.0f;
                const float *image = written[model < 3u ? 0u : 1u];
                float value[3];
                if (model == 2u || model == 4u) {
                    memcpy(value, &image[pixel * 4u], sizeof(value));
                } else {
                    cas_pixel(image, width, x, y, cas.cas_sharpness, model == 0u, value);
                    for (uint32_t channel = 0u; channel < 3u; ++channel) {
                        value[channel] = btbh_hdr_half_to_float(btbh_hdr_float_to_half(value[channel]));
                    }
                }
                const bool unclamped = btbh_hdr_saturation_weight(heat, knee, shoulder, sigma) > 0.0f;
                float encoded[3];
                for (uint32_t channel = 0u; channel < 3u; ++channel) {
                    const float mapped = unclamped ? fmaxf(value[channel], 0.0f) : btbh_hdr_saturate(value[channel]);
                    encoded[channel] = btbh_hdr_linear_to_srgb(mapped);
                }
                const float no_chroma[3] = { 0.0f, 0.0f, 0.0f };
                btbh_hdr_highlight_pixel(encoded, heat, no_chroma, 0, state.highlight_ratio, knee, shoulder, sigma,
                    results[model]);
            }
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                largest_error = fmaxf(largest_error, fabsf(got[pixel * 4u + channel] - results[0][channel]) /
                    fmaxf(results[0][channel], 0.05f));
            }
            compared += 1u;
            if (heat > knee) {
                const float reference = encoded_luminance(results[2]);
                const float phase1_reference = encoded_luminance(results[4]);
                changes[0][lifted] = (encoded_luminance(results[3]) - phase1_reference) /
                    fmaxf(phase1_reference, 1.0e-3f);
                changes[1][lifted] = (encoded_luminance(results[1]) - reference) / fmaxf(reference, 1.0e-3f);
                changes[2][lifted] = (encoded_luminance(results[0]) - reference) / fmaxf(reference, 1.0e-3f);
                lifted += 1u;
            }
        }
    }
    printf("highlights (LUT, CAS %.1f, saturation 1): %u pixels against the CPU's CAS-HDR within %.4f\n",
        (double)cas.cas_sharpness, compared, (double)largest_error);
    static const char *const model_names[3] = {
        "phase 1 (saturation 0)", "saturation 1, unclamped", "saturation 1, CAS-HDR's clamp"
    };
    float brightest[3];
    for (uint32_t model = 0u; model < 3u; ++model) {
        float darkest = 0.0f;
        float sum = 0.0f;
        brightest[model] = 0.0f;
        uint32_t over_ten = 0u;
        for (uint32_t index = 0u; index < lifted; ++index) {
            const float value = changes[model][index];
            brightest[model] = fmaxf(brightest[model], value);
            darkest = fminf(darkest, value);
            sum += fabsf(value);
            over_ten += fabsf(value) > 0.1f ? 1u : 0u;
        }
        printf("  CAS on %u lifted pixels, %s: luminance up to %+.1f %% and %+.1f %%, mean |change| %.2f %%, %u beyond "
            "10 %%\n", lifted, model_names[model], 100.0 * (double)brightest[model], 100.0 * (double)darkest,
            100.0 * (double)(sum / (float)(lifted > 0u ? lifted : 1u)), over_ten);
    }
    assert(compared > 3000u && lifted > 500u);
    assert(largest_error <= 1.0e-2f);
    /* CAS-HDR's clamp brightens no lifted pixel more than unclamped CAS. */
    assert(brightest[2] <= brightest[1] + 1.0e-4f);
    for (uint32_t model = 0u; model < 3u; ++model) {
        free(changes[model]);
    }
    free(written[0]);
    free(written[1]);
    free(got);

    /* Delta review D1: taps all at or under 1 can still sharpen a channel past 1, which the output pass, unclamped past
       the knee once saturation is above 0, would show. The reviewer's orange edge: CAS-HDR caps it at 1, saturate's
       clip, so the picture doesn't jump as saturation leaves 0. */
    float edge[9 * 4];
    for (uint32_t index = 0u; index < 9u; ++index) {
        const bool centre = index == 4u;
        edge[index * 4u] = centre ? 0.97f : 0.55f;
        edge[index * 4u + 1u] = centre ? 0.45f : 0.40f;
        edge[index * 4u + 2u] = 0.20f;
        edge[index * 4u + 3u] = 1.3f;
    }
    float plain[3];
    float capped[3];
    cas_pixel(edge, 3u, 1u, 1u, 0.35f, false, plain);
    cas_pixel(edge, 3u, 1u, 1u, 0.35f, true, capped);
    assert(plain[0] > 1.0f);
    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        assert(capped[channel] == fminf(plain[channel], 1.0f));
    }
    /* On the GPU: with CAS at 0.35, saturation 0.001 is saturation 0 to within its tiny weight. */
    cas.cas_sharpness = 0.35f;
    set_saturation = 0.0f;
    (void)set_hdr(smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
    frame(smoke, &cas);
    float *at_zero = read_frame(smoke);
    set_saturation = 0.001f;
    (void)set_hdr(smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
    frame(smoke, &cas);
    float *at_tiny = read_frame(smoke);
    /* (In encoded units: a dark pixel by a highlight's edge moves by a half's last bit there, which CAS amplifies; the
       jump the review found is a tenth of a unit.) */
    float largest_step = 0.0f;
    float largest_lifted_luminance = 0.0f;
    for (uint32_t pixel = 0u; pixel < count; ++pixel) {
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            largest_step = fmaxf(largest_step, fabsf(at_tiny[pixel * 4u + channel] - at_zero[pixel * 4u + channel]));
        }
        if (at_one[pixel * 4u + 3u] > knee) {
            const float before = encoded_luminance(&at_zero[pixel * 4u]);
            largest_lifted_luminance = fmaxf(largest_lifted_luminance,
                fabsf(encoded_luminance(&at_tiny[pixel * 4u]) - before) / fmaxf(before, 1.0e-3f));
        }
    }
    printf("highlights (LUT, CAS 0.35): saturation 0.001 against 0: largest difference %.5f in the encoding, %.3f %% in a "
        "lifted pixel's luminance (the orange edge's red, unclamped: %.3f, capped: %.3f)\n", (double)largest_step,
        100.0 * (double)largest_lifted_luminance, (double)plain[0], (double)capped[0]);
    assert(largest_step <= 4.0e-3f && largest_lifted_luminance <= 2.0e-3f);
    free(at_zero);
    free(at_tiny);
}

/* Highlight saturation and the host's knee and shoulder on the GPU against the CPU reference, with and without a LUT;
   saturation 0 is phase 1's lift; a change of the controls while a frame is pending reaches the next frame. */
static void check_highlight(BTBHGPUDevice *device) {
    set_env("BTBH_GPU_HDR_SIMULATE", "hdr10");
    set_env("BTBH_GPU_HDR_DITHER", "0");
    set_env("BTBH_GPU_HDR_DEBUG", "heat");
    SmokeWindow smoke = open_window(device, "HDR smoke: highlights", false);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    set_env("BTBH_GPU_HDR_DITHER", NULL);
    set_env("BTBH_GPU_HDR_DEBUG", NULL);
    scene_set = 1;
    uint8_t *lut_bytes = identity_lut_pixels();
    BTBHGPUTextureReport texture_report;
    BTBHGPUTexture *lut = btbh_gpu_window_texture_create_rgba8_ex(smoke.window, lut_bytes, 512u, 512u, 0u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
        &texture_report);
    assert(lut != NULL);
    const float knee = 0.9f;
    const float shoulder = 2.5f;
    for (uint32_t variant = 0u; variant < 2u; ++variant) {
        const bool with_lut = variant == 1u;
        BTBHGPUScenePost post = smoke_post();
        if (with_lut) {
            /* v2's: PBR Neutral through its table. */
            post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
            post.lut_enabled = 1u;
            post.lut_texture = lut;
        }
        set_knee = knee;
        set_shoulder = shoulder;
        set_saturation = 0.0f;
        BTBHGPUWindowHDRState state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 203.0f);
        assert(state.active == 1u && state.highlight_ratio == 1.0f);
        frame(&smoke, &post);
        float *at_one = read_frame(&smoke);
        state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
        frame(&smoke, &post);
        float *phase1 = read_frame(&smoke);
        /* Saturation 0: phase 1's lift with the host's knee and shoulder (the CPU gain of the heat). */
        const HighlightResult flat = compare_highlights(&smoke, at_one, phase1, &state, 1.0f, knee, shoulder, 0.0f,
            NULL, NULL);
        float largest_gain_error = 0.0f;
        for (uint32_t pixel = 0u; pixel < smoke.width * smoke.height; ++pixel) {
            const float heat = at_one[pixel * 4u + 3u];
            const float gain = btbh_hdr_gain(heat, state.highlight_ratio, knee, shoulder);
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                const float base = at_one[pixel * 4u + channel];
                if (base >= 0.05f) {
                    const float measured = powf(phase1[pixel * 4u + channel] / base, 2.2f);
                    largest_gain_error = fmaxf(largest_gain_error, fabsf(measured - gain) / gain);
                }
            }
        }
        printf("highlights%s: saturation 0 is phase 1's lift: largest gain error %.4f, %u colour pixels within %.4f, "
            "%u values at or below the knee changed\n", with_lut ? " (LUT)" : "", (double)largest_gain_error,
            flat.compared, (double)flat.largest_error, flat.below_knee_changed);
        assert(largest_gain_error <= 0.01f && flat.below_knee_changed == 0u && flat.compared > 300u);
        assert(flat.largest_error <= 3.0e-3f);
        if (!with_lut) {
            /* The state's values in use: the host's knee and shoulder, whatever the tone mapper. */
            assert(state.highlight_knee == knee && state.highlight_shoulder == shoulder);
        }

        /* Saturation 1 and 0.6 against the CPU. A change while a frame is pending reaches the next frame: the pending
           frame is saturation 0's to the byte. */
        const float sigmas[2] = { 1.0f, 0.6f };
        for (uint32_t index = 0u; index < 2u; ++index) {
            BTBHGPUSceneReport report;
            assert(present_scene(&smoke, &post, &report) == BTBH_GPU_OK);
            set_saturation = sigmas[index];
            const BTBHGPUWindowHDRState saturated = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
            assert(saturated.highlight_saturation == sigmas[index]);
            btbh_gpu_window_request_presented_frame_readback(smoke.window);
            canvas(&smoke);
            if (index == 0u) {
                float *pending = read_frame(&smoke);
                assert(memcmp(pending, phase1, smoke.width * smoke.height * 4u * sizeof(float)) == 0);
                free(pending);
            }
            frame(&smoke, &post);
            check_encode(&smoke, &saturated, with_lut ? "highlights (LUT), saturation" : "highlights, saturation");
            float *lifted = read_frame(&smoke);
            const HighlightResult result = compare_highlights(&smoke, at_one, lifted, &saturated, 1.0f, knee, shoulder,
                sigmas[index], with_lut ? lut_bytes : NULL, phase1);
            printf("highlights%s, saturation %.1f: %u colour pixels against the CPU, largest relative error %.4f; %u "
                "more saturated than phase 1; %u values at or below the knee changed\n", with_lut ? " (LUT)" : "",
                (double)sigmas[index], result.compared, (double)result.largest_error, result.saturated,
                result.below_knee_changed);
            assert(result.compared > 300u && result.saturated > 100u && result.below_knee_changed == 0u);
            assert(result.largest_error <= (with_lut ? 6.0e-3f : 3.0e-3f));
            if (!with_lut && index == 0u) {
                /* Tilt-shift's output: in its focus band (where its sigma-0 frame is the output pass's) the same. */
                BTBHGPUScenePost tilt = post;
                tilt.tilt_shift_enabled = 1u;
                tilt.focus_point_x = 0.5f;
                tilt.focus_point_y = 0.5f;
                tilt.focus_direction_x = 1.0f;
                tilt.focus_half_width = 0.2f;
                tilt.maximum_radius_pixels = 6.0f;
                frame(&smoke, &tilt);
                float *tilted = read_frame(&smoke);
                set_saturation = 0.0f;
                (void)set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
                frame(&smoke, &tilt);
                float *tilted_flat = read_frame(&smoke);
                uint32_t in_focus = 0u;
                float largest_tilt = 0.0f;
                for (uint32_t pixel = 0u; pixel < smoke.width * smoke.height; ++pixel) {
                    /* (The band: rows within 0.18 of the middle, inside its half width of 0.2: no blur there.) */
                    const float row = ((float)(pixel / smoke.width) + 0.5f) / (float)smoke.height;
                    if (fabsf(row - 0.5f) > 0.18f ||
                        btbh_hdr_saturation_weight(at_one[pixel * 4u + 3u], knee, shoulder, 1.0f) <= 0.0f) {
                        continue;
                    }
                    in_focus += 1u;
                    for (uint32_t channel = 0u; channel < 3u; ++channel) {
                        const uint32_t at = pixel * 4u + channel;
                        largest_tilt = fmaxf(largest_tilt, fabsf(tilted[at] - lifted[at]) / fmaxf(lifted[at], 0.05f));
                        largest_tilt = fmaxf(largest_tilt,
                            fabsf(tilted_flat[at] - phase1[at]) / fmaxf(phase1[at], 0.05f));
                    }
                }
                printf("highlights, tilt-shift: %u lifted pixels in its focus band equal the output pass's within "
                    "%.4f\n", in_focus, (double)largest_tilt);
                assert(in_focus > 50u && largest_tilt <= 1.0e-3f);
                free(tilted);
                free(tilted_flat);
                set_saturation = sigmas[index];
                (void)set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
            }
            free(lifted);
        }
        char line[BTBH_GPU_HDR_DESCRIBE_CAPACITY];
        const uint32_t length = btbh_gpu_window_hdr_describe(smoke.window, line, sizeof(line));
        assert(strstr(line, " knee=0.900 tau=2.500 hsat=0.60 ") != NULL && strstr(line, " switch_ms=") != NULL);
        printf("highlights (%u characters): %s\n", length, line);
        if (with_lut) {
            check_cas_case(&smoke, &post, at_one, lut_bytes, knee, shoulder);
        }
        free(at_one);
        free(phase1);
    }

    /* The tail with saturation 1, the LUT, CAS and tilt-shift, and SMAA: finite, under the tail's peak. */
    set_saturation = 1.0f;
    BTBHGPUWindowHDRState state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
    const float peak = powf(state.highlight_ratio, 1.0f / 2.2f);
    for (uint32_t variant = 0u; variant < 3u; ++variant) {
        BTBHGPUScenePost post = smoke_post();
        post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
        post.lut_enabled = variant != 2u ? 1u : 0u;
        post.lut_texture = lut;
        post.cas_enabled = 1u;
        post.cas_sharpness = 0.8f;
        post.anti_aliasing = variant == 1u ? 2u : 0u;
        post.tilt_shift_enabled = variant != 1u ? 1u : 0u;
        post.focus_point_x = 0.5f;
        post.focus_point_y = 0.5f;
        post.focus_direction_x = 1.0f;
        post.focus_half_width = 0.1f;
        post.maximum_radius_pixels = 6.0f;
        if (variant == 1u) {
            post.exposure = 1.0e6f;
        }
        frame(&smoke, &post);
        float *values = read_frame(&smoke);
        uint32_t bad = 0u;
        for (uint32_t index = 0u; index < smoke.width * smoke.height * 4u; ++index) {
            if (index % 4u != 3u && (!(values[index] >= 0.0f) || values[index] > peak * 1.002f)) {
                bad += 1u;
            }
        }
        printf("highlights, tail %u (saturation 1): %u values out of [0, peak]\n", variant, bad);
        assert(bad == 0u);
        free(values);
    }
    set_knee = 0.0f;
    set_shoulder = 0.0f;
    set_saturation = 0.0f;
    scene_set = 0;
    free(lut_bytes);
    btbh_gpu_texture_destroy(lut);
    btbh_gpu_window_destroy(smoke.window);
}

/* BTBH_GPU_HDR_KNEE and BTBH_GPU_HDR_SHOULDER win over the host's controls (the TONE override bit), on the GPU too. */
static void check_tone_switches(BTBHGPUDevice *device) {
    set_env("BTBH_GPU_HDR_SIMULATE", "hdr10");
    set_env("BTBH_GPU_HDR_DEBUG", "heat");
    set_env("BTBH_GPU_HDR_KNEE", "0.7");
    set_env("BTBH_GPU_HDR_SHOULDER", "3");
    /* (Review N2: the saturation switch, at 0 over the host's 1, so that the gain below holds per channel only if it
       wins.) */
    set_env("BTBH_GPU_HDR_HSAT", "0");
    SmokeWindow smoke = open_window(device, "HDR smoke: tone switches", false);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    set_env("BTBH_GPU_HDR_DEBUG", NULL);
    set_env("BTBH_GPU_HDR_KNEE", NULL);
    set_env("BTBH_GPU_HDR_SHOULDER", NULL);
    set_env("BTBH_GPU_HDR_HSAT", NULL);
    const BTBHGPUScenePost post = smoke_post();
    set_knee = 2.0f;
    set_shoulder = 9.0f;
    set_saturation = 1.0f;
    BTBHGPUWindowHDRState state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 203.0f);
    assert(state.overrides == (BTBH_GPU_HDR_OVERRIDE_SIMULATE | BTBH_GPU_HDR_OVERRIDE_TONE));
    assert(state.highlight_saturation == 0.0f);
    /* The switch's knee is a curve output: it waits for a scene's tone mapper. */
    assert(state.highlight_knee == 0.0f && state.highlight_shoulder == 0.0f);
    const uint32_t before_frame = state.serial;
    frame(&smoke, &post);
    /* Review L3: the first present gives the tone mapper, and the state's knee and shoulder (and the line) follow at once,
       with no new serial. */
    const float knee = btbh_hdr_knee_input(BTBH_HDR_TONEMAP_ACES, 1.0f, 0.7f);
    assert(smoke.window->hdr_state.highlight_knee == knee && smoke.window->hdr_state.serial == before_frame);
    char knee_text[32];
    (void)snprintf(knee_text, sizeof(knee_text), " knee=%.3f tau=", (double)knee);
    char first_line[BTBH_GPU_HDR_DESCRIBE_CAPACITY];
    (void)btbh_gpu_window_hdr_describe(smoke.window, first_line, sizeof(first_line));
    assert(strstr(first_line, knee_text) != NULL);
    float *at_one = read_frame(&smoke);
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
    assert(state.highlight_knee == knee && state.highlight_shoulder == 3.0f * knee);
    frame(&smoke, &post);
    float *lifted = read_frame(&smoke);
    float largest_gain_error = 0.0f;
    uint32_t lifted_pixels = 0u;
    for (uint32_t pixel = 0u; pixel < smoke.width * smoke.height; ++pixel) {
        const float heat = at_one[pixel * 4u + 3u];
        const float gain = btbh_hdr_gain(heat, state.highlight_ratio, knee, 3.0f * knee);
        lifted_pixels += gain > 1.01f ? 1u : 0u;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const float base = at_one[pixel * 4u + channel];
            if (base >= 0.05f) {
                const float measured = powf(lifted[pixel * 4u + channel] / base, 2.2f);
                largest_gain_error = fmaxf(largest_gain_error, fabsf(measured - gain) / gain);
            }
        }
    }
    char line[BTBH_GPU_HDR_DESCRIBE_CAPACITY];
    (void)btbh_gpu_window_hdr_describe(smoke.window, line, sizeof(line));
    printf("tone switches: the gain follows BTBH_GPU_HDR_KNEE=0.7 (heat %.3f), BTBH_GPU_HDR_SHOULDER=3 and "
        "BTBH_GPU_HDR_HSAT=0 over the host's 2, 9 and 1: largest error %.4f over %u lifted pixels\n", (double)knee,
        (double)largest_gain_error, lifted_pixels);
    assert(strstr(line, " overrides=simulate,tone ") != NULL && strstr(line, " hsat=0.00 ") != NULL);
    assert(lifted_pixels > 50u && largest_gain_error <= 0.01f);
    set_knee = 0.0f;
    set_shoulder = 0.0f;
    set_saturation = 0.0f;
    free(at_one);
    free(lifted);
    btbh_gpu_window_destroy(smoke.window);
}

/* The automatic peak (peak_nits 0), on a simulated display with its own report and luminance model, so that the rules
   are tested the same on every host: gamescope's 1499 under Wine gives 800 (logged, the WINE_FALLBACK source);
   elsewhere the report capped at 1000; a smaller report as it is; the host's own peak. Then Apple's EDR (relative
   luminance: a headroom and no peak in nits): the headroom times paper white, at most 1000 (EDR). */
static void check_auto_peak(BTBHGPUDevice *device) {
    set_env("BTBH_GPU_HDR_SIMULATE", "hdr10");
    SmokeWindow smoke = open_window(device, "HDR smoke: auto peak", true);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    /* (Absolute nits, as Windows and gamescope report, whatever this host is: Apple's model is relative luminance.) */
    smoke.window->hdr_simulate_luminance = 1u;
    smoke.window->hdr_simulate_peak = 1000.0f;
    BTBHGPUWindowHDRState state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 0.0f, 0.0f);
    assert(state.relative_luminance == 0u && fabsf(state.display_peak_nits - 1000.0f) < 0.1f);
    assert(state.peak_source == BTBH_GPU_HDR_PEAK_REPORTED && fabsf(state.peak_nits - 1000.0f) < 0.1f);
    smoke.window->hdr_simulate_peak = 1499.0f;
    smoke.window->under_wine = true;
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    char line[BTBH_GPU_HDR_DESCRIBE_CAPACITY];
    (void)btbh_gpu_window_hdr_describe(smoke.window, line, sizeof(line));
    printf("auto peak, Wine reporting %.1f: %s\n", (double)state.display_peak_nits, line);
    assert(fabsf(state.display_peak_nits - 1499.0f) < 0.5f && state.under_wine == 1u);
    assert(state.peak_source == BTBH_GPU_HDR_PEAK_WINE_FALLBACK && state.peak_nits == 800.0f);
    assert(fabsf(state.highlight_ratio - 800.0f / 203.0f) < 1.0e-4f);
    assert(strstr(line, " peak=800 peak_source=wine_fallback P=3.94 ") != NULL);
    /* (Not cut: a Machine-like line passes 512 characters with the new fields.) */
    assert(strstr(line, " switch_ms=") != NULL && strlen(line) + 1u < sizeof(line));
    assert(smoke.window->hdr_wine_peak_logged);
    smoke.window->under_wine = false;
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    assert(state.peak_source == BTBH_GPU_HDR_PEAK_REPORTED && fabsf(state.peak_nits - 1000.0f) < 0.1f);
    smoke.window->hdr_simulate_peak = 600.0f;
    smoke.window->under_wine = true;
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    assert(state.peak_source == BTBH_GPU_HDR_PEAK_REPORTED && fabsf(state.peak_nits - 600.0f) < 0.1f);
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 0.0f, 1200.0f);
    assert(state.peak_source == BTBH_GPU_HDR_PEAK_SETTING && state.peak_nits == 1200.0f);
    printf("auto peak: 1499 under Wine 800, elsewhere 1000; 600 as it is; the host's 1200 its own\n");
    smoke.window->under_wine = false;

    /* Apple's EDR: relative luminance, headroom 600 / 203 and no peak in nits. (The settings' peak back to 0; nits
       alone don't ask SDL again, hdr_state does.) */
    smoke.window->hdr_simulate_luminance = 2u;
    smoke.window->hdr_simulate_peak = 600.0f;
    (void)set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 0.0f, 0.0f);
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    (void)btbh_gpu_window_hdr_describe(smoke.window, line, sizeof(line));
    printf("auto peak, Apple's EDR headroom %.3f: %s\n", (double)state.hdr_headroom, line);
    assert(state.relative_luminance == 1u && state.display_peak_nits == 0.0f && state.display_sdr_white_nits == 0.0f);
    assert(fabsf(state.hdr_headroom - 600.0f / 203.0f) < 1.0e-4f);
    assert(state.peak_source == BTBH_GPU_HDR_PEAK_EDR && fabsf(state.peak_nits - 600.0f) < 0.1f);
    assert(fabsf(state.highlight_ratio - state.hdr_headroom) < 1.0e-4f);
    assert(strstr(line, " peak=600 peak_source=edr P=2.96 ") != NULL);
    /* A headroom past the cap: 1000 nits, P under the headroom. */
    smoke.window->hdr_simulate_peak = 4000.0f;
    assert(btbh_gpu_window_hdr_state(smoke.window, &state) == BTBH_GPU_OK);
    assert(state.peak_source == BTBH_GPU_HDR_PEAK_EDR && state.peak_nits == 1000.0f);
    assert(fabsf(state.highlight_ratio - 1000.0f / 203.0f) < 1.0e-4f);
    /* The host's own peak, as everywhere (its ratio capped at the headroom, 4000 / 203). */
    state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 0.0f, 1200.0f);
    assert(state.peak_source == BTBH_GPU_HDR_PEAK_SETTING && fabsf(state.highlight_ratio - 1200.0f / 203.0f) < 1.0e-4f);
    printf("auto peak, Apple's EDR: the headroom times paper white (600), capped at 1000; the host's 1200 its own\n");
    smoke.window->hdr_simulate_peak = 0.0f;
    smoke.window->hdr_simulate_luminance = 0u;
    btbh_gpu_window_destroy(smoke.window);
}

/* Captures and copies in HDR (P = 4.93), and render targets in the frame format. */
static void check_copies(BTBHGPUDevice *device) {
    set_env("BTBH_GPU_HDR_SIMULATE", "hdr10");
    SmokeWindow smoke = open_window(device, "HDR smoke: copies", true);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    const BTBHGPUScenePost post = smoke_post();
    const BTBHGPUWindowHDRState state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
    assert(state.active == 1u);
    BTBHGPUTextureReport texture_report;
    BTBHGPUTexture *frame_target = btbh_gpu_window_render_target_create_ex(smoke.window, smoke.width, smoke.height,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_RENDER_TARGET_FRAME_FORMAT, &texture_report);
    BTBHGPUTexture *sdr_target = btbh_gpu_window_render_target_create(smoke.window, smoke.width, smoke.height,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(frame_target != NULL && frame_target->format == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);
    assert(sdr_target != NULL && sdr_target->format == smoke.window->sdr_format);
    /* 0.19.1: btbh_gpu_texture_info says which format each target got (v2's pause backdrop). */
    BTBHGPUTextureInfo target_info;
    assert(btbh_gpu_texture_info(frame_target, &target_info) == BTBH_GPU_OK);
    assert(target_info.format == BTBH_GPU_TEXTURE_FORMAT_RGBA16_FLOAT && target_info.format == state.frame_format);
    assert(target_info.width == smoke.width && target_info.height == smoke.height && target_info.layer_count == 0u);
    assert(target_info.mip_count == 1u && target_info.flags == BTBH_GPU_TEXTURE_INFO_RENDER_TARGET);
    assert(target_info.reserved[0] == 0u && target_info.reserved[1] == 0u);
    assert(btbh_gpu_texture_info(sdr_target, &target_info) == BTBH_GPU_OK);
    assert(target_info.format == state.target_format && target_info.format != BTBH_GPU_TEXTURE_FORMAT_RGBA16_FLOAT);
    assert(target_info.flags == BTBH_GPU_TEXTURE_INFO_RENDER_TARGET);

    BTBHGPUSceneReport report;
    assert(present_scene(&smoke, &post, &report) == BTBH_GPU_OK);
    BTBHGPUTexture *capture = btbh_gpu_window_capture_pending_scene_texture(smoke.window, &texture_report);
    assert(capture != NULL && capture->format == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);
    assert(btbh_gpu_texture_info(capture, &target_info) == BTBH_GPU_OK);
    assert(target_info.format == BTBH_GPU_TEXTURE_FORMAT_RGBA16_FLOAT);
    printf("texture info: frame-format target and capture RGBA16_FLOAT, render target format %d, flags %u\n",
        (int)state.target_format, (unsigned)target_info.flags);
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, frame_target, &texture_report) == BTBH_GPU_OK);
    assert(present_scene(&smoke, &post, &report) == BTBH_GPU_OK);
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, sdr_target, &texture_report) == BTBH_GPU_OK);

    /* Read both targets back through a canvas pass? The textures themselves, through SDL. */
    SDL_GPUDevice *gpu = smoke.window->device->gpu;
    const uint32_t pixels = smoke.width * smoke.height;
    const uint32_t sizes[2] = { pixels * 8u, pixels * 4u };
    BTBHGPUTexture *const textures[2] = { frame_target, sdr_target };
    uint8_t *data[2];
    for (uint32_t index = 0u; index < 2u; ++index) {
        SDL_GPUTransferBufferCreateInfo info;
        SDL_zero(info);
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = sizes[index];
        SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(gpu, &info);
        SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(gpu);
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
        SDL_GPUTextureRegion region;
        SDL_zero(region);
        region.texture = textures[index]->texture;
        region.w = smoke.width;
        region.h = smoke.height;
        region.d = 1u;
        SDL_GPUTextureTransferInfo destination;
        SDL_zero(destination);
        destination.transfer_buffer = transfer;
        SDL_DownloadFromGPUTexture(copy, &region, &destination);
        SDL_EndGPUCopyPass(copy);
        SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
        assert(fence != NULL && SDL_WaitForGPUFences(gpu, true, &fence, 1u));
        SDL_ReleaseGPUFence(gpu, fence);
        data[index] = malloc(sizes[index]);
        assert(data[index] != NULL);
        memcpy(data[index], SDL_MapGPUTransferBuffer(gpu, transfer, false), sizes[index]);
        SDL_UnmapGPUTransferBuffer(gpu, transfer);
        SDL_ReleaseGPUTransferBuffer(gpu, transfer);
    }
    const bool bgra = sdr_target->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    int largest = 0;
    uint32_t folded = 0u;
    for (uint32_t pixel = 0u; pixel < pixels; ++pixel) {
        uint16_t halves[4];
        memcpy(halves, data[0] + pixel * 8u, sizeof(halves));
        const float value[3] = {
            btbh_hdr_half_to_float(halves[0]), btbh_hdr_half_to_float(halves[1]), btbh_hdr_half_to_float(halves[2])
        };
        float expected[3];
        btbh_hdr_fold_pixel(value, state.highlight_ratio, expected);
        folded += fmaxf(value[0], fmaxf(value[1], value[2])) > 1.0f ? 1u : 0u;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const uint32_t byte = bgra ? 2u - channel : channel;
            const int got = data[1][pixel * 4u + byte];
            const int want = (int)(btbh_hdr_saturate(expected[channel]) * 255.0f + 0.5f);
            largest = abs(got - want) > largest ? abs(got - want) : largest;
        }
    }
    printf("copies: the fold into SDR against the CPU: largest difference %d codes; %u pixels above paper white\n",
        largest, folded);
    assert(largest <= 1);
    assert(folded > 50u);
    free(data[0]);
    free(data[1]);

    /* In SDR: a copy into the FRAME_FORMAT target (RGBA16F, a colour target) is a blit; an RGBA16F texture that isn't a
       colour target is refused, by a copy and by a canvas pass, as 0.16.1 refused every RGBA16F texture. */
    (void)set_hdr(&smoke, BTBH_GPU_HDR_MODE_OFF, 203.0f, 1000.0f);
    BTBHGPUTexture *sampled = btbh_gpu_window_texture_create_empty(smoke.window, smoke.width, smoke.height,
        SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREUSAGE_SAMPLER, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        BTBH_GPU_TEXTURE_WRAP_CLAMP, &texture_report);
    assert(sampled != NULL && !sampled->color_target);
    assert(present_scene(&smoke, &post, &report) == BTBH_GPU_OK);
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, sampled, &texture_report) ==
        BTBH_GPU_INVALID_ARGUMENT);
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, frame_target, &texture_report) == BTBH_GPU_OK);
    BTBHGPUCanvasPass pass;
    memset(&pass, 0, sizeof(pass));
    pass.target = sampled;
    BTBHGPUCanvasReport canvas_report;
    assert(btbh_gpu_window_canvas_present(smoke.window, shader_paths[11], shader_paths[12], shader_paths[13],
        SMOKE_SHADER_FORMAT, NULL, 0u, NULL, 0u, &pass, 1u, &canvas_report) == BTBH_GPU_INVALID_ARGUMENT);
    pass.target = frame_target;
    assert(btbh_gpu_window_canvas_present(smoke.window, shader_paths[11], shader_paths[12], shader_paths[13],
        SMOKE_SHADER_FORMAT, NULL, 0u, NULL, 0u, &pass, 1u, &canvas_report) == BTBH_GPU_OK);
    printf("copies, SDR: into the frame-format target taken, into a sampled RGBA16F texture refused (copy, canvas)\n");
    btbh_gpu_texture_destroy(sampled);
    btbh_gpu_texture_destroy(capture);
    btbh_gpu_texture_destroy(frame_target);
    btbh_gpu_texture_destroy(sdr_target);
    btbh_gpu_window_destroy(smoke.window);
}

/* The HDR tail's other passes: FXAA, SMAA, FSR 1, FSR 3, tilt-shift, the LUT, CAS (with bloom). */
static void check_tail(BTBHGPUDevice *device) {
    set_env("BTBH_GPU_HDR_SIMULATE", "hdr10");
    SmokeWindow smoke = open_window(device, "HDR smoke: tail", false);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    const BTBHGPUWindowHDRState state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
    assert(state.active == 1u);
    uint8_t *lut_pixels = malloc(512u * 512u * 4u);
    assert(lut_pixels != NULL);
    for (uint32_t y = 0u; y < 512u; ++y) {
        for (uint32_t x = 0u; x < 512u; ++x) {
            const uint32_t blue = (y / 64u) * 8u + x / 64u;
            uint8_t *texel = &lut_pixels[(y * 512u + x) * 4u];
            texel[0] = (uint8_t)((x % 64u) * 255u / 63u);
            texel[1] = (uint8_t)((y % 64u) * 255u / 63u);
            texel[2] = (uint8_t)(blue * 255u / 63u);
            texel[3] = 255u;
        }
    }
    BTBHGPUTextureReport texture_report;
    BTBHGPUTexture *lut = btbh_gpu_window_texture_create_rgba8_ex(smoke.window, lut_pixels, 512u, 512u, 0u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
        &texture_report);
    free(lut_pixels);
    assert(lut != NULL);
    const char *names[8] = {
        "FXAA", "SMAA", "FSR 1", "FSR 3", "tilt-shift", "LUT and CAS", "LUT, CAS, tilt-shift", "LUT, SMAA, exposure 1e6"
    };
    const float peak = powf(state.highlight_ratio, 1.0f / 2.2f);
    for (uint32_t variant = 0u; variant < 8u; ++variant) {
        BTBHGPUScenePost post = smoke_post();
        post.bloom_enabled = 1u;
        post.bloom_intensity = 0.3f;
        post.bloom_threshold = 1.0f;
        post.bloom_soft_knee = 0.5f;
        post.bloom_scatter = 0.7f;
        switch (variant) {
            case 0u: post.anti_aliasing = 3u; break; /* FXAA */
            case 1u: post.anti_aliasing = 2u; break;
            case 2u: post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR1; break;
            case 3u:
                post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR3;
                post.temporal_camera_near = 0.1f;
                post.temporal_camera_far = 60.0f;
                post.temporal_vertical_fov = 1.0f;
                post.temporal_frame_seconds = 1.0f / 60.0f;
                post.temporal_meters_per_unit = 1.0f;
                break;
            case 4u:
                post.tilt_shift_enabled = 1u;
                post.focus_point_x = 0.5f;
                post.focus_point_y = 0.5f;
                post.focus_direction_x = 1.0f;
                post.focus_half_width = 0.1f;
                post.maximum_radius_pixels = 6.0f;
                post.highlight_threshold = 0.8f;
                post.highlight_gain = 1.0f;
                break;
            case 5u:
                post.lut_enabled = 1u;
                post.lut_texture = lut;
                post.cas_enabled = 1u;
                post.cas_sharpness = 0.5f;
                break;
            case 6u:
                post.lut_enabled = 1u;
                post.lut_texture = lut;
                post.cas_enabled = 1u;
                post.cas_sharpness = 0.5f;
                post.tilt_shift_enabled = 1u;
                post.focus_point_x = 0.5f;
                post.focus_point_y = 0.5f;
                post.focus_direction_x = 1.0f;
                post.focus_half_width = 0.1f;
                post.maximum_radius_pixels = 6.0f;
                break;
            default:
                /* The heat (exposure times the scene) far past the largest half: the LUT pass's alpha must stay
                   finite and the gain P, or NaN spreads through SMAA. */
                post.lut_enabled = 1u;
                post.lut_texture = lut;
                post.anti_aliasing = 2u;
                post.exposure = 1.0e6f;
                break;
        }
        for (uint32_t repeat = 0u; repeat < 3u; ++repeat) {
            frame(&smoke, &post);
        }
        float *values = read_frame(&smoke);
        uint32_t bad = 0u;
        uint32_t lifted = 0u;
        for (uint32_t index = 0u; index < smoke.width * smoke.height * 4u; ++index) {
            if (index % 4u == 3u) {
                continue;
            }
            if (!(values[index] >= 0.0f) || values[index] > peak * 1.002f) {
                bad += 1u;
            }
            lifted += values[index] > 1.0f ? 1u : 0u;
        }
        printf("tail %s: upscale %u, %u values out of [0, peak], %u above paper white\n", names[variant],
            (unsigned)last_upscale_mode, bad, lifted);
        if (variant == 3u) {
#if defined(__APPLE__)
            /* (Metal keeps FSR 1: FSR 3's passes aren't built as metallibs yet, btbh_gpu_fsr3_ensure.) */
            assert(last_upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR1);
#else
            assert(last_upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3);
#endif
        }
        assert(bad == 0u);
        assert(lifted > 20u);
        free(values);
    }
    btbh_gpu_texture_destroy(lut);
    btbh_gpu_window_destroy(smoke.window);
}

#define RCAS_IMAGE 64u

/* `image` (RCAS_IMAGE squared, halves) through one of RCAS's shaders into RGBA16F, read back as floats. */
static float *run_rcas(SmokeWindow *smoke, const char *shader, const uint16_t *image, float tail_peak) {
    SDL_GPUDevice *gpu = smoke->window->device->gpu;
    const uint32_t size = RCAS_IMAGE * RCAS_IMAGE * 4u * (uint32_t)sizeof(uint16_t);
    char message[256] = "";
    SDL_GPUGraphicsPipeline *pipeline = btbh_gpu_window_hdr_create_pass_pipeline(smoke->window, shader,
        SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, message, sizeof(message));
    if (pipeline == NULL) {
        fprintf(stderr, "%s: %s\n", shader, message);
    }
    assert(pipeline != NULL);
    SDL_GPUTexture *textures[2];
    for (uint32_t index = 0u; index < 2u; ++index) {
        SDL_GPUTextureCreateInfo info;
        SDL_zero(info);
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        info.usage = index == 0u ? SDL_GPU_TEXTUREUSAGE_SAMPLER : SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        info.width = RCAS_IMAGE;
        info.height = RCAS_IMAGE;
        info.layer_count_or_depth = 1u;
        info.num_levels = 1u;
        textures[index] = SDL_CreateGPUTexture(gpu, &info);
        assert(textures[index] != NULL);
    }
    SDL_GPUSamplerCreateInfo sampler_info;
    SDL_zero(sampler_info);
    SDL_GPUSampler *sampler = SDL_CreateGPUSampler(gpu, &sampler_info);
    SDL_GPUTransferBuffer *transfers[2];
    for (uint32_t index = 0u; index < 2u; ++index) {
        SDL_GPUTransferBufferCreateInfo info;
        SDL_zero(info);
        info.usage = index == 0u ? SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD : SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = size;
        transfers[index] = SDL_CreateGPUTransferBuffer(gpu, &info);
        assert(transfers[index] != NULL);
    }
    assert(sampler != NULL);
    memcpy(SDL_MapGPUTransferBuffer(gpu, transfers[0], false), image, size);
    SDL_UnmapGPUTransferBuffer(gpu, transfers[0]);

    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(gpu);
    SDL_GPUTextureTransferInfo memory;
    SDL_GPUTextureRegion region;
    SDL_zero(memory);
    SDL_zero(region);
    region.w = RCAS_IMAGE;
    region.h = RCAS_IMAGE;
    region.d = 1u;
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
    memory.transfer_buffer = transfers[0];
    region.texture = textures[0];
    SDL_UploadToGPUTexture(copy, &memory, &region, false);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUColorTargetInfo target;
    SDL_zero(target);
    target.texture = textures[1];
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    /* (SDR's shader reads the first four alone.) */
    const float uniforms[8] = {
        1.0f / (float)RCAS_IMAGE, 1.0f / (float)RCAS_IMAGE, (float)RCAS_IMAGE, (float)RCAS_IMAGE,
        tail_peak, 0.0f, 0.0f, 0.0f,
    };
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(command, &target, 1u, NULL);
    const SDL_GPUTextureSamplerBinding binding = { .texture = textures[0], .sampler = sampler };
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_BindGPUFragmentSamplers(pass, 0u, &binding, 1u);
    SDL_PushGPUFragmentUniformData(command, 0u, uniforms, (uint32_t)sizeof(uniforms));
    SDL_DrawGPUPrimitives(pass, 3u, 1u, 0u, 0u);
    SDL_EndGPURenderPass(pass);
    copy = SDL_BeginGPUCopyPass(command);
    memory.transfer_buffer = transfers[1];
    region.texture = textures[1];
    SDL_DownloadFromGPUTexture(copy, &region, &memory);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    assert(fence != NULL && SDL_WaitForGPUFences(gpu, true, &fence, 1u));
    SDL_ReleaseGPUFence(gpu, fence);

    float *values = malloc(RCAS_IMAGE * RCAS_IMAGE * 4u * sizeof(float));
    const uint16_t *halves = SDL_MapGPUTransferBuffer(gpu, transfers[1], false);
    assert(values != NULL && halves != NULL);
    for (uint32_t index = 0u; index < RCAS_IMAGE * RCAS_IMAGE * 4u; ++index) {
        values[index] = btbh_hdr_half_to_float(halves[index]);
    }
    SDL_UnmapGPUTransferBuffer(gpu, transfers[1]);
    for (uint32_t index = 0u; index < 2u; ++index) {
        SDL_ReleaseGPUTransferBuffer(gpu, transfers[index]);
        SDL_ReleaseGPUTexture(gpu, textures[index]);
    }
    SDL_ReleaseGPUSampler(gpu, sampler);
    SDL_ReleaseGPUGraphicsPipeline(gpu, pipeline);
    return values;
}

/* RCAS's shaders themselves. The image: blocks of 2 x 2 random codes with black and white among them; its lower half has
   highlights past paper white too. */
static void check_rcas_shader(BTBHGPUDevice *device) {
    set_env("BTBH_GPU_HDR_SIMULATE", "hdr10");
    SmokeWindow smoke = open_window(device, "HDR smoke: RCAS", false);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    const BTBHGPUScenePost post = smoke_post();
    const BTBHGPUWindowHDRState state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, 1000.0f);
    assert(state.active == 1u);
    /* (A frame: the passes find their shaders beside the present's.) */
    frame(&smoke, &post);
    const float peak = powf(state.highlight_ratio, 1.0f / 2.2f);
    static uint16_t image[RCAS_IMAGE * RCAS_IMAGE * 4u];
    uint32_t seed = 7u;
    for (uint32_t y = 0u; y < RCAS_IMAGE; ++y) {
        for (uint32_t x = 0u; x < RCAS_IMAGE; ++x) {
            uint16_t *texel = &image[(y * RCAS_IMAGE + x) * 4u];
            if (x % 2u == 1u || y % 2u == 1u) {
                const uint32_t corner = ((y & ~1u) * RCAS_IMAGE + (x & ~1u)) * 4u;
                memmove(texel, &image[corner], 4u * sizeof(uint16_t));
                continue;
            }
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                seed = seed * 1664525u + 1013904223u;
                const uint32_t bits = seed >> 12;
                float value = (float)(bits & 0xffu) / 255.0f;
                value = (bits & 0x3f00u) == 0u ? 1.0f : ((bits & 0x3f00u) == 0x100u ? 0.0f : value);
                if (y >= RCAS_IMAGE / 2u && (bits & 0x3c000u) == 0u) {
                    /* (Under the peak also once rounded to a half: the shader clamps there.) */
                    value = 1.0f + (0.99f * peak - 1.0f) * value;
                }
                texel[channel] = btbh_hdr_float_to_half(value);
            }
            texel[3] = btbh_hdr_float_to_half(1.0f);
        }
    }
    float *hdr = run_rcas(&smoke, "production_upscale_fsr_rcas_hdr.frag", image, peak);
    float *hdr_at_one = run_rcas(&smoke, "production_upscale_fsr_rcas_hdr.frag", image, 1.0f);
    float *sdr = run_rcas(&smoke, "production_upscale_fsr_rcas.frag", image, 1.0f);
    float largest_error = 0.0f;
    float largest_from_sdr = 0.0f;
    float largest_over = 0.0f;
    uint32_t under_white = 0u;
    uint32_t beside_highlights = 0u;
    uint32_t moved = 0u;
    uint32_t sharpened = 0u;
    for (uint32_t y = 0u; y < RCAS_IMAGE; ++y) {
        for (uint32_t x = 0u; x < RCAS_IMAGE; ++x) {
            const uint32_t places[5][2] = {
                { x, y > 0u ? y - 1u : 0u }, { x > 0u ? x - 1u : 0u, y }, { x, y },
                { x + 1u < RCAS_IMAGE ? x + 1u : x, y }, { x, y + 1u < RCAS_IMAGE ? y + 1u : y },
            };
            float taps[5][3];
            float highest = 0.0f;
            float tops[3] = { 1.0f, 1.0f, 1.0f };
            for (uint32_t tap = 0u; tap < 5u; ++tap) {
                for (uint32_t channel = 0u; channel < 3u; ++channel) {
                    const float value = btbh_hdr_half_to_float(
                        image[(places[tap][1] * RCAS_IMAGE + places[tap][0]) * 4u + channel]);
                    taps[tap][channel] = value;
                    highest = fmaxf(highest, value);
                    tops[channel] = fmaxf(tops[channel], value);
                }
            }
            float expected[3];
            btbh_hdr_rcas_pixel(taps, peak, expected);
            under_white += highest <= 1.0f ? 1u : 0u;
            beside_highlights += highest > 1.0f ? 1u : 0u;
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                const uint32_t index = (y * RCAS_IMAGE + x) * 4u + channel;
                largest_error = fmaxf(largest_error, fabsf(hdr[index] - expected[channel]));
                largest_over = fmaxf(largest_over, hdr[index] - tops[channel]);
                if (highest <= 1.0f) {
                    largest_from_sdr = fmaxf(largest_from_sdr, fmaxf(fabsf(hdr[index] - sdr[index]),
                        fabsf(hdr_at_one[index] - sdr[index])));
                    sharpened += fabsf(hdr[index] - taps[2][channel]) > 0.004f ? 1u : 0u;
                } else {
                    moved += hdr[index] != taps[2][channel] ? 1u : 0u;
                }
            }
        }
    }
    printf("RCAS's shader: against the CPU within %.5f; %u pixels with every tap at or under white (%u values sharpened) "
        "within %.5f of SDR's shader; %u beside a highlight, %u values of them changed; at most %.5f over the highest tap "
        "or white\n", (double)largest_error, under_white, sharpened, (double)largest_from_sdr, beside_highlights, moved,
        (double)largest_over);
    assert(under_white > 1500u && sharpened > 1000u && beside_highlights > 500u);
    /* (A half's last place is 0.002 past 2.) */
    assert(largest_error <= 4.0e-3f && largest_from_sdr <= 1.0e-3f);
    assert(moved == 0u && largest_over <= 0.0f);
    free(hdr);
    free(hdr_at_one);
    free(sdr);
    btbh_gpu_window_destroy(smoke.window);
}

/* `count` frames of the scene in a window of its own under one upscaler, at 203 nits of paper white; the last one. */
static float *upscaled_frame(BTBHGPUDevice *device, uint8_t upscale, float peak_nits, uint32_t count, uint32_t *pixels) {
    set_env("BTBH_GPU_HDR_SIMULATE", "hdr10");
    SmokeWindow smoke = open_window(device, "HDR smoke: RCAS edges", false);
    set_env("BTBH_GPU_HDR_SIMULATE", NULL);
    BTBHGPUScenePost post = smoke_post();
    post.upscale_mode = upscale;
    post.temporal_camera_near = 0.1f;
    post.temporal_camera_far = 60.0f;
    post.temporal_vertical_fov = 1.0f;
    post.temporal_frame_seconds = 1.0f / 60.0f;
    post.temporal_meters_per_unit = 1.0f;
    const BTBHGPUWindowHDRState state = set_hdr(&smoke, BTBH_GPU_HDR_MODE_AUTO, 203.0f, peak_nits);
    assert(state.active == 1u);
    for (uint32_t index = 0u; index < count; ++index) {
        frame(&smoke, &post);
    }
    float *values = read_frame(&smoke);
    *pixels = smoke.width * smoke.height;
    btbh_gpu_window_destroy(smoke.window);
    return values;
}

static float largest_channel(const float *values, uint32_t pixels, uint32_t *above_white) {
    float largest = 0.0f;
    *above_white = 0u;
    for (uint32_t pixel = 0u; pixel < pixels; ++pixel) {
        const float value = fmaxf(values[pixel * 4u], fmaxf(values[pixel * 4u + 1u], values[pixel * 4u + 2u]));
        largest = fmaxf(largest, value);
        *above_white += value > 1.0f ? 1u : 0u;
    }
    return largest;
}

/* RCAS in the frame, after EASU and after FSR 3. */
static void check_rcas_edges(BTBHGPUDevice *device) {
    static const uint8_t modes[2] = { BTBH_GPU_SCENE_UPSCALE_FSR1, BTBH_GPU_SCENE_UPSCALE_FSR3 };
    static const char *const names[2] = { "FSR 1", "FSR 3" };
    uint32_t pixels = 0u;
    uint32_t above = 0u;
    set_shoulder = 0.0f;
    set_saturation = 0.0f;
    for (uint32_t index = 0u; index < 2u; ++index) {
        /* White (12 through ACES) and black, all under the knee: nothing here may pass paper white. */
        scene_set = 2;
        set_knee = 20.0f;
        float *at_one = upscaled_frame(device, modes[index], 203.0f, 8u, &pixels);
        float *edges = upscaled_frame(device, modes[index], 1000.0f, 8u, &pixels);
        const float brightest = largest_channel(edges, pixels, &above);
        float largest_difference = 0.0f;
        uint32_t different = 0u;
        for (uint32_t value = 0u; value < pixels * 4u; ++value) {
            if (value % 4u != 3u) {
                largest_difference = fmaxf(largest_difference, fabsf(edges[value] - at_one[value]));
                different += edges[value] != at_one[value] ? 1u : 0u;
            }
        }
        printf("RCAS under %s, white and black edges: brightest %.4f, %u pixels above paper white; against P = 1: %u "
            "values differ, by up to %.4f\n", names[index], (double)brightest, above, different,
            (double)largest_difference);
        assert(brightest > 0.99f && brightest <= 1.0f && above == 0u);
        assert(largest_difference <= 1.0e-3f);
        free(at_one);
        free(edges);

        /* Highlights far past the knee: as bright as with no upscaler, and there. */
        scene_set = 1;
        set_knee = 0.0f;
        float *native = upscaled_frame(device, BTBH_GPU_SCENE_UPSCALE_LINEAR, 1000.0f, 1u, &pixels);
        float *lifted = upscaled_frame(device, modes[index], 1000.0f, 8u, &pixels);
        uint32_t native_above = 0u;
        const float native_brightest = largest_channel(native, pixels, &native_above);
        const float lifted_brightest = largest_channel(lifted, pixels, &above);
        printf("RCAS under %s, highlights: brightest %.4f, %u pixels above paper white; with no upscaler %.4f, %u\n",
            names[index], (double)lifted_brightest, above, (double)native_brightest, native_above);
        assert(fabsf(lifted_brightest - native_brightest) <= 5.0e-3f * native_brightest);
        assert(native_above > 200u && above > native_above * 9u / 10u && above < native_above * 11u / 10u);
        free(native);
        free(lifted);
    }
    scene_set = 0;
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
    check_plain_window(device);
    check_simulated(device, "hdr10");
    check_simulated(device, "scrgb");
    check_toggle(device, false);
    check_toggle(device, true);
    check_frame_nits(device);
    check_auto(device);
    check_overrides(device);
    check_encode_unavailable(device);
    check_copies(device);
    check_tail(device);
    check_rcas_shader(device);
    check_rcas_edges(device);
    check_highlight(device);
    check_tone_switches(device);
    check_auto_peak(device);
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("hdr smoke passed\n");
    return 0;
}
