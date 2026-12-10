/* RFC 0028 (0.31.0): the dithered height fade (BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE), rendered and read back (hidden
 * windows, a debug device).
 *
 * The scene: a lit tower 2 x 8 x 1 (its front face at z 0.5, toward the camera) on a lit ground slab, an unlit red box
 * behind its upper half in place of the kaiju, the sky the clear colour; a perspective camera at (0, 5, 10) looking at
 * (0, 3.5, 0), rendered into a 256 x 256 target. Each pixel's world y on the tower's front face is the camera ray's
 * through the pixel's centre met with the face's plane (in double); the ray through its four corners tells the face's
 * inside pixels from its edge pixels (left out). The tower's instance has custom y H 3 and z F 1, its batch B 1 and A 0.2
 * (surface_parameters1.z and .w). For each frame setting four frames: U the tower unflagged, Bh the tower hidden in the
 * view but casting (scene_visibility 0, its shadow visibility 1), D the tower faded without the prepass (its _fade file's
 * discard), Dp with BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS too (the prepass cuts, the opaque pass draws at EQUAL).
 * - The tower's pixels (U against Bh) are the face's inside pixels, to the pixel (the camera rays are the renderer's);
 *   not held under the radiance cascades, whose light on the ground round the tower changes where Bh hides it.
 * - D and Dp are the same to the byte: both paths cut the same pixels.
 * - The cut pixels (D against U) are the C copy's (btbh_gpu_height_fade_cut at each inside pixel's y; a pixel within
 *   1e-5 of a step is left out and counted: none expected), none outside the face, none below H; at each D is Bh's
 *   pixel, to the byte (what is behind shows: the red box, the sky; not held under the cascades); everywhere else D is
 *   U's, to the byte (the face below H, the ground and the tower's shadows on it).
 * - The cut height (B 0): nothing below H is cut, and the lowest cut row lies within a pixel row above H.
 * - The band (B 4, so that each eighth of it holds whole 4 x 4 blocks): the whole blocks' cut share in each eighth is
 *   their mean s within 1/16, climbing eighth by eighth.
 * - The least opacity: above H + B every whole 4 x 4 block keeps 3 of 16 (A 0.2, F 1); F 0.5 cuts 6; A 1 and F 0 draw
 *   the unflagged frame, to the byte; one batch with a faded tower and an unfaded one cuts the faded one alone.
 * - The shadows: the tower's shadow lies on the ground in view (U against a frame where the tower casts none), and D is
 *   U there: the shadow maps draw the tower whole.
 * - The files a frame can pick: the sun's (_2d_shadows), the sun's and an omni spot's (production_model), the spot's
 *   2D map alone, unshadowed, the cascades' three, the cover's six; a lifted tower (production_model_lift.vert, the cut
 *   at the lifted y); the tower drawn first and last; the lean tier's three sets (sun, spot, unshadowed); each through
 *   both paths, each frame naming its file and its EQUAL pipelines in the lazy creation log.
 * - BTBH_GPU_SCENE_HEIGHT_FADE=0: the faded frames are the unflagged ones, to the byte. =temporal: without a temporal
 *   upscaler the stable frames, to the byte; under FSR 3 (window frames) the pattern turns: the frames differ from the
 *   stable ones (where two stable windows agree). =stable and the window's TEMPORAL in a render into a target: the
 *   stable frames, to the byte.
 * - The window's pattern (0.35.0, btbh_gpu_window_scene_set_height_fade_pattern), both paths: two windows present the
 *   same frames, the tower unflagged and faded, and each frame's render-size scene colour is matched against the C
 *   copy's cut at the phase the window's count says (the stable pattern's to the pixel; the noise's but for a few
 *   pixels a share within a ULP of their noise may put either side), and told apart from the stable pattern's and the
 *   next turn's. A fresh window is stable; TEMPORAL under FSR 3 takes btbh_gpu_height_fade_temporal_phase of its count,
 *   which moves once a present; LINEAR, FSR 1, two views (split co-op: FSR 1 runs), a render into a target, =stable
 *   and =0 (nothing cut) leave the count where it was; one view through present_views takes the next turn; STABLE
 *   with =temporal turns; the refused values (2, 0xffffffff, a NULL window) keep the pattern it had. Over the first 16
 *   temporal frames each pixel is cut within 2 times of 16 s (11 to 14 of 16 at s 0.8, but where a frame's few odd
 *   pixels moved it) and the region's share is s within 1/128. The phone TAAU turns it from a fresh window's first
 *   frame too (it must run on SPIR-V). Every setting's _fade file and the prepass draw the noise (a fresh TEMPORAL
 *   window each, turns 0 and 1, the file each frame drew read from the lazy creation log): FSR 3 for 15 of the 16
 *   files, the phone TAAU for the lean spot file, which a frame into FSR 3's six targets swaps for the lean unshadowed
 *   one. A present refused after its frame is prepared (the fade files missing) leaves the count. A TEMPORAL window's
 *   prewarm makes what a STABLE one's makes, and its temporal frames make no pipeline or shader. Metal runs neither
 *   temporal upscaler (FSR 3 keeps FSR 1 there, the TAAU runs as LINEAR), so there TEMPORAL and =temporal draw the
 *   stable pattern, the count never moves and a frame that asks for FSR 3 has no jitter: the checks expect that (the
 *   jitter check, 0.31.0's, the same frames twice), and the TAAU, per-file and refused-present checks print SKIP.
 * - Negative controls (each shows the checks can fail): the prepassed faded batch's opaque pipelines at LESS_EQUAL
 *   instead of EQUAL (a test-only hook, btbh_gpu_scene_set_height_fade_test_compare) let the cut fragments of the tower
 *   drawn last through, which the checks count; with the fade switched off the cut set check counts every pixel the C
 *   copy cuts as wrong.
 * - The refusals, by the present (naming the batch and "flags2 HEIGHT_FADE", or "flags2 DEPTH_PREPASS" for a rule they
 *   share on a batch with both bits; with BTBH_GPU_SCENE_HEIGHT_FADE=0 too) and by the prewarm (the bit dropped: it
 *   passes, and the unflagged render then makes nothing).
 * - The prewarm: faded templates, both paths, full and lean, with BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS: their
 *   frames faded and unfaded then make no pipeline and no shader (without the option the unfaded frame makes some); a
 *   frame without the bit opens no fade file and makes no fade pipeline (the lazy creation log); bit 3 is refused.
 * - A shader folder without the sixteen fade files: a faded render fails naming its file (the _fade file, or the
 *   prepass's production_prepass_fade.frag); an unflagged render draws as with the full folder, to the byte; a TEMPORAL
 *   window's faded present through it is refused and its count stays where it was.
 * - Runs: three faded towers of one material and an unfaded twin, each path; started with BTBH_GPU_SCENE_RUNS=verify
 *   (CTest's btbh_gpu_height_fade_smoke_runs_verify) every continued draw is checked.
 * - BTBH_HEIGHT_FADE_SMOKE_COST_LOG=1 (CTest's btbh_gpu_height_fade_smoke_cost_log): only the cost log's check, window
 *   frames through the canvas with BTBH_GPU_COST_LOG=1: a faded frame's line ends with fade_draws=1, an unfaded one's
 *   has none.
 * BTBH_HEIGHT_FADE_DUMP=<dir> writes the pictures. It needs a GPU and the production shaders; with no device it is
 * skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"
#include "btbh_gpu_height_fade.h"
#include "btbh_gpu_smoke_runs_verify.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_time.h>
#include <SDL3/SDL_timer.h>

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

#if !defined(BTBH_GPU_SCENE_HAS_HEIGHT_FADE)
#error "BTBH_GPU_SCENE_HAS_HEIGHT_FADE is defined (0.31.0)"
#endif

#define SMOKE_SKIP 77
#define SIZE 256u
#define TEXELS (SIZE * SIZE)
#define FLOATS 24u
#define MAX_BATCHES 8u
#define MAX_INSTANCES 8u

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
    char paths[11][1100];
} ShaderSet;

static ShaderSet shaders;
static int checks;
static bool runs_verify;

static void shader_set_in(ShaderSet *set, const char *directory) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(set->paths[index], sizeof(set->paths[index]), "%s/%s%s", directory, shader_names[index],
            SMOKE_SHADER_EXTENSION);
    }
}

static void set_env(const char *name, const char *value) {
    if (value == NULL) {
        (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), name);
    } else {
        (void)SDL_SetEnvironmentVariable(SDL_GetEnvironment(), name, value, true);
    }
}

/* ------------------------------------------------------------------------------------------------- the camera */

#define TOWER_HALF_WIDTH 1.0f
#define TOWER_HEIGHT 8.0f
#define TOWER_FRONT 0.5f
#define FADE_H 3.0f
#define FADE_B 1.0f
#define FADE_A 0.2f
#define CAMERA_FOV 0.9
#define CAMERA_NEAR 0.1f
#define CAMERA_FAR 60.0f

static const double eye[3] = { 0.0, 5.0, 10.0 };
static const double centre[3] = { 0.0, 3.5, 0.0 };

typedef struct Camera {
    float view_projection[16];
    float right[3];
    float up[3];
    float position[3];
    /* In double, for the rays: forward, side, up; 1 / tan(fov / 2). */
    double forward[3];
    double side[3];
    double top[3];
    double h;
} Camera;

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

static void normalize_d(double v[3]) {
    const double length = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    v[0] /= length;
    v[1] /= length;
    v[2] /= length;
}

static void cross_d(const double a[3], const double b[3], double out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static double dot_d(const double a[3], const double b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* A view looking from `from` at `to`: perspective (fov, aspect 1) or, with extent above 0, orthographic (half extent
   `extent`); depth 0..1, column-major. */
static Camera look_at(const double from[3], const double to[3], float near_plane, float far_plane, float extent) {
    Camera camera;
    memset(&camera, 0, sizeof(camera));
    double forward[3] = { to[0] - from[0], to[1] - from[1], to[2] - from[2] };
    normalize_d(forward);
    const double world_up[3] = { 0.0, 1.0, 0.0 };
    double side[3];
    cross_d(forward, world_up, side);
    normalize_d(side);
    double top[3];
    cross_d(side, forward, top);
    const float view[16] = {
        (float)side[0], (float)top[0], (float)-forward[0], 0.0f,
        (float)side[1], (float)top[1], (float)-forward[1], 0.0f,
        (float)side[2], (float)top[2], (float)-forward[2], 0.0f,
        (float)-dot_d(from, side), (float)-dot_d(from, top), (float)dot_d(from, forward), 1.0f,
    };
    float projection[16];
    camera.h = 1.0 / tan(0.5 * CAMERA_FOV);
    if (extent > 0.0f) {
        const float rcp = 1.0f / extent;
        const float range = 1.0f / (near_plane - far_plane);
        const float orthographic[16] = {
            rcp, 0.0f, 0.0f, 0.0f,
            0.0f, rcp, 0.0f, 0.0f,
            0.0f, 0.0f, range, 0.0f,
            0.0f, 0.0f, range * near_plane, 1.0f,
        };
        memcpy(projection, orthographic, sizeof(projection));
    } else {
        const float h = (float)camera.h;
        const float r = far_plane / (near_plane - far_plane);
        const float perspective[16] = {
            h, 0.0f, 0.0f, 0.0f,
            0.0f, h, 0.0f, 0.0f,
            0.0f, 0.0f, r, -1.0f,
            0.0f, 0.0f, r * near_plane, 0.0f,
        };
        memcpy(projection, perspective, sizeof(projection));
    }
    multiply(projection, view, camera.view_projection);
    for (int axis = 0; axis < 3; ++axis) {
        camera.right[axis] = (float)side[axis];
        camera.up[axis] = (float)top[axis];
        camera.position[axis] = (float)from[axis];
        camera.forward[axis] = forward[axis];
        camera.side[axis] = side[axis];
        camera.top[axis] = top[axis];
    }
    return camera;
}

static Camera main_camera(void) {
    return look_at(eye, centre, CAMERA_NEAR, CAMERA_FAR, 0.0f);
}

/* Where the camera ray through (px + fx, py + fy) of the render (row 0 at the top) meets the plane z = TOWER_FRONT. */
static void face_point(const Camera *camera, double px, double py, double out[3]) {
    const double ndc_x = 2.0 * px / (double)SIZE - 1.0;
    const double ndc_y = 1.0 - 2.0 * py / (double)SIZE;
    double direction[3];
    for (int axis = 0; axis < 3; ++axis) {
        direction[axis] = camera->forward[axis] + camera->side[axis] * ndc_x / camera->h +
            camera->top[axis] * ndc_y / camera->h;
    }
    const double t = ((double)TOWER_FRONT - eye[2]) / direction[2];
    for (int axis = 0; axis < 3; ++axis) {
        out[axis] = eye[axis] + t * direction[axis];
    }
}

/* ------------------------------------------------------------------------------------------------- the pictures */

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

/* A texture's bytes as they are (texel_size bytes a texel, rows packed), for the window's render-size scene colour. */
static uint8_t *read_raw(BTBHGPUWindow *window, SDL_GPUTexture *texture, uint32_t width, uint32_t height,
    uint32_t texel_size) {
    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t size = width * height * texel_size;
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
    uint8_t *bytes = malloc(size);
    assert(bytes != NULL);
    const void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(mapped != NULL);
    memcpy(bytes, mapped, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    return bytes;
}

static float nan_value(void) {
    const uint32_t bits = 0x7fc00000u;
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static void dump(const char *name, const uint8_t *pixels) {
    const char *directory = SDL_getenv("BTBH_HEIGHT_FADE_DUMP");
    if (directory == NULL || directory[0] == '\0') {
        return;
    }
    char path[1200];
    (void)snprintf(path, sizeof(path), "%s/fade-%s.png", directory, name);
    assert(btbh_gpu_write_png_rgba8(path, SIZE, SIZE, pixels) == BTBH_GPU_OK);
}

static uint32_t differing(const uint8_t *a, const uint8_t *b) {
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        count += memcmp(&a[index * 4u], &b[index * 4u], 4u) != 0 ? 1u : 0u;
    }
    return count;
}

static bool same_pixel(const uint8_t *a, const uint8_t *b, uint32_t index) {
    return memcmp(&a[index * 4u], &b[index * 4u], 4u) == 0;
}

static BTBHGPUCreationStats creation_stats(void) {
    BTBHGPUCreationStats stats;
    btbh_gpu_creation_stats(&stats);
    return stats;
}

static void expect_nothing_made(const BTBHGPUCreationStats *before, const char *what) {
    const BTBHGPUCreationStats now = creation_stats();
    printf("  %s: %llu pipelines and %llu shaders made\n", what,
        (unsigned long long)(now.graphics_pipelines - before->graphics_pipelines),
        (unsigned long long)(now.shaders - before->shaders));
    assert(now.graphics_pipelines == before->graphics_pipelines && now.shaders == before->shaders);
    checks += 1;
}

/* ------------------------------------------------------------------------------------------------- windows */

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUTexture *target;
    BTBHGPUTexture *frame;
    BTBHGPUTexture *heightfield;
    BTBHGPUTexture *detail;
    BTBHGPUCustomMesh *cube;
} SmokeWindow;

/* A unit cube (-0.5..0.5), 24 floats a vertex, its outsides front faces (as the renderer winds them). */
static BTBHGPUCustomMesh *create_cube(BTBHGPUWindow *window) {
    static const float faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 },
    };
    float vertices[24u * FLOATS];
    uint32_t indices[36];
    memset(vertices, 0, sizeof(vertices));
    for (uint32_t face = 0u; face < 6u; ++face) {
        const float *n = faces[face];
        const float u[3] = { n[1], n[2], n[0] };
        const float v[3] = { n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0] };
        for (uint32_t corner = 0u; corner < 4u; ++corner) {
            const float su = (corner == 1u || corner == 2u) ? 1.0f : -1.0f;
            const float sv = corner >= 2u ? 1.0f : -1.0f;
            float *vertex = &vertices[(face * 4u + corner) * FLOATS];
            for (int axis = 0; axis < 3; ++axis) {
                vertex[axis] = 0.5f * (n[axis] + su * u[axis] + sv * v[axis]);
                vertex[3 + axis] = n[axis];
                vertex[8 + axis] = u[axis];
            }
            vertex[6] = 0.5f * su + 0.5f;
            vertex[7] = 0.5f * sv + 0.5f;
            vertex[11] = 1.0f;
            vertex[12] = 1.0f;
            vertex[13] = 1.0f;
            vertex[14] = 1.0f;
            vertex[15] = 1.0f;
            vertex[20] = 1.0f;
        }
        const uint32_t base = face * 4u;
        const uint32_t wound[6] = { base, base + 2u, base + 1u, base, base + 3u, base + 2u };
        memcpy(&indices[face * 6u], wound, sizeof(wound));
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create(window, vertices, (uint32_t)sizeof(vertices), 24u,
        indices, 36u, &report);
    if (mesh == NULL) {
        fprintf(stderr, "mesh: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
}

static SmokeWindow open_window(BTBHGPUDevice *device) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH height fade smoke",
        .width = (int)SIZE,
        .height = (int)SIZE,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport window_report;
    memset(&window_report, 0, sizeof(window_report));
    smoke.window = btbh_gpu_window_create(&descriptor, &window_report);
    assert(smoke.window != NULL);
    assert(btbh_gpu_window_claim(device, smoke.window, &window_report) == BTBH_GPU_OK);
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    smoke.target = btbh_gpu_window_render_target_create(smoke.window, SIZE, SIZE, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    assert(smoke.target != NULL);
    smoke.frame = btbh_gpu_window_render_target_create(smoke.window, SIZE, SIZE, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    assert(smoke.frame != NULL);
    /* A flat heightfield 1 unit up (the lifted tower). */
    float heights[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    smoke.heightfield = btbh_gpu_window_heightfield_create(smoke.window, heights, 2u, 2u, &texture_report);
    assert(smoke.heightfield != NULL);
    /* A grey texture for a world detail (the refusals' seeded detail). */
    uint8_t grey[16 * 4];
    memset(grey, 160, sizeof(grey));
    smoke.detail = btbh_gpu_window_texture_create_rgba8_ex(smoke.window, grey, 4u, 4u, 1u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
        &texture_report);
    assert(smoke.detail != NULL);
    smoke.cube = create_cube(smoke.window);
    /* A snow layer, which the cover settings' tower takes (COVER_0). */
    BTBHGPUSceneCover cover;
    memset(&cover, 0, sizeof(cover));
    cover.layers[0].color[0] = 0.92f;
    cover.layers[0].color[1] = 0.94f;
    cover.layers[0].color[2] = 0.97f;
    cover.layers[0].amount = 0.7f;
    cover.layers[0].noise_scale = 3.0f;
    cover.layers[0].bump = 0.4f;
    cover.layers[0].pattern = (uint8_t)BTBH_GPU_SCENE_COVER_SNOW;
    BTBHGPUSceneReport cover_report;
    assert(btbh_gpu_window_scene_set_cover(smoke.window, &cover, &cover_report) == BTBH_GPU_OK);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_custom_mesh_destroy(smoke->cube);
    btbh_gpu_texture_destroy(smoke->detail);
    btbh_gpu_texture_destroy(smoke->heightfield);
    btbh_gpu_texture_destroy(smoke->frame);
    btbh_gpu_texture_destroy(smoke->target);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

/* ------------------------------------------------------------------------------------------------- scenes */

enum { SHADOWS_NONE = 0, SHADOWS_SUN = 1, SHADOWS_OMNI = 2, SHADOWS_SPOT = 3 };

/* A frame setting: the shadows (and with them the file a frame picks), the cascades, the cover, the lean tier. */
typedef struct Setting {
    const char *name;
    uint32_t shadows;
    bool cascades;
    bool cover;
    bool lean;
    const char *fade_file;     /* the _fade file the discard path's frame draws the tower with */
} Setting;

/* The tower's fade and how it is drawn. */
typedef struct Tower {
    float h;
    float f;
    float band;
    float least;
    bool faded;               /* HEIGHT_FADE on */
    bool prepass;             /* DEPTH_PREPASS on */
    bool hidden;              /* scene_visibility 0 (it still casts) */
    bool no_shadow;           /* its shadow visibility 0 */
    bool lifted;              /* on the heightfield 1 unit up (casts no shadow then) */
    bool first;               /* drawn first, before the ground and the red box (else last) */
    bool twin;                /* a second, unfaded tower beside it in the same batch (F 0), the pair at x -2.2 and 2.2 */
} Tower;

static Tower tower_default(void) {
    Tower tower;
    memset(&tower, 0, sizeof(tower));
    tower.h = FADE_H;
    tower.f = 1.0f;
    tower.band = FADE_B;
    tower.least = FADE_A;
    return tower;
}

typedef struct Scene {
    Camera camera;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
    float instances[MAX_INSTANCES][FLOATS];
    uint32_t instance_count;
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    uint8_t visibility[MAX_BATCHES];
    uint8_t shadow_visibility[MAX_BATCHES];
    uint32_t batch_count;
    uint32_t tower_batch;
    BTBHGPUSceneHeightLift lift;
} Scene;

static uint32_t add_instance(Scene *scene, float x, float y, float z, float sx, float sy, float sz,
    const float colour[4], const float custom[4]) {
    assert(scene->instance_count < MAX_INSTANCES);
    const uint32_t index = scene->instance_count++;
    float *out = scene->instances[index];
    memset(out, 0, FLOATS * sizeof(float));
    out[0] = sx;
    out[5] = sy;
    out[10] = sz;
    out[12] = x;
    out[13] = y;
    out[14] = z;
    out[15] = 1.0f;
    for (int channel = 0; channel < 4; ++channel) {
        out[16 + channel] = colour[channel];
        out[20 + channel] = custom != NULL ? custom[channel] : 0.0f;
    }
    return index;
}

static BTBHGPUSceneGeometryBatch cube_batch(const SmokeWindow *smoke) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = smoke->cube;
    batch.material_slot = -1;
    batch.instance_count = 1u;
    batch.albedo_red = batch.albedo_green = batch.albedo_blue = batch.albedo_alpha = 255u;
    batch.uv_scale_x = 1.0f;
    batch.uv_scale_y = 1.0f;
    batch.normal_scale = 1.0f;
    batch.roughness = 0.6f;
    batch.occlusion = 1.0f;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_BACK;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    batch.spot_shadow_visible = 1u;
    return batch;
}

static void add_batch(Scene *scene, BTBHGPUSceneGeometryBatch batch, uint8_t visible, uint8_t casts) {
    assert(scene->batch_count < MAX_BATCHES);
    scene->visibility[scene->batch_count] = visible;
    scene->shadow_visibility[scene->batch_count] = casts;
    scene->batches[scene->batch_count++] = batch;
}

/* The sun from (-6, 9, 6), its orthographic map round the tower and its shadow. */
static void sun(BTBHGPUSceneLighting *lighting, bool shadow) {
    double from[3] = { -6.0, 9.0, 6.0 };
    double direction[3] = { from[0], from[1], from[2] };
    normalize_d(direction);
    const double look[3] = { 1.5, 2.0, -2.0 };
    for (int axis = 0; axis < 3; ++axis) {
        from[axis] = look[axis] + 16.0 * direction[axis];
    }
    const Camera light = look_at(from, look, 1.0f, 40.0f, 9.0f);
    memcpy(lighting->directional_shadow_view_projection, light.view_projection,
        sizeof(lighting->directional_shadow_view_projection));
    lighting->directional_x = (float)-direction[0];
    lighting->directional_y = (float)-direction[1];
    lighting->directional_z = (float)-direction[2];
    lighting->directional_energy = 1.5f;
    lighting->directional_red = 1.0f;
    lighting->directional_green = 0.95f;
    lighting->directional_blue = 0.9f;
    lighting->directional_shadow_enabled = shadow ? 1u : 0u;
    lighting->directional_shadow_softness = 1.0f;
}

static void build(Scene *scene, const SmokeWindow *smoke, const Setting *setting, const Tower *tower) {
    memset(scene, 0, sizeof(*scene));
    scene->camera = main_camera();
    BTBHGPUSceneLighting *lighting = &scene->lighting;
    lighting->ambient_red = 0.8f;
    lighting->ambient_green = 0.85f;
    lighting->ambient_blue = 1.0f;
    lighting->ambient_energy = 0.45f;
    lighting->spot_range = 8.0f;
    lighting->spot_falloff = 1.0f;
    lighting->spot_inner_cutoff = 1.0f;
    sun(lighting, setting->shadows == SHADOWS_SUN || setting->shadows == SHADOWS_OMNI);
    if (setting->shadows == SHADOWS_OMNI) {
        lighting->spot_position_x = 3.0f;
        lighting->spot_position_y = 6.0f;
        lighting->spot_position_z = 3.0f;
        lighting->spot_range = 16.0f;
        lighting->spot_direction_y = -1.0f;
        lighting->spot_energy = 3.0f;
        lighting->spot_red = 1.0f;
        lighting->spot_green = 0.7f;
        lighting->spot_blue = 0.4f;
        lighting->spot_inner_cutoff = 0.2f;
        lighting->spot_outer_cutoff = -1.0f;
        lighting->spot_shadow_enabled = 1u;
        lighting->spot_shadow_is_omni = 1u;
        lighting->spot_shadow_softness = 1.0f;
        lighting->spot_shadow_near = 0.1f;
    }
    if (setting->shadows == SHADOWS_SPOT) {
        /* Be The Bullet Hell v2's kaiju shadow: the spot's map an orthographic one along the sun, its occluder taking
           0.8 of the sun, sun only; no spot light (the lean tier's spot set). */
        const double to_sun[3] = { -lighting->directional_x, -lighting->directional_y, -lighting->directional_z };
        const double look[3] = { 1.5, 2.0, -2.0 };
        const double from[3] = { look[0] + 16.0 * to_sun[0], look[1] + 16.0 * to_sun[1], look[2] + 16.0 * to_sun[2] };
        const Camera light = look_at(from, look, 1.0f, 40.0f, 9.0f);
        memcpy(lighting->spot_shadow_view_projection, light.view_projection,
            sizeof(lighting->spot_shadow_view_projection));
        lighting->spot_position_x = (float)from[0];
        lighting->spot_position_y = (float)from[1];
        lighting->spot_position_z = (float)from[2];
        lighting->spot_direction_x = (float)-to_sun[0];
        lighting->spot_direction_y = (float)-to_sun[1];
        lighting->spot_direction_z = (float)-to_sun[2];
        lighting->spot_range = 40.0f;
        lighting->spot_energy = 0.0f;
        lighting->spot_shadow_enabled = 1u;
        lighting->spot_shadow_softness = 1.0f;
        lighting->spot_occluder_shadow_strength = 0.8f;
        lighting->spot_occluder_shadow_reach = 10000.0f;
        lighting->spot_occluder_flags =
            (uint8_t)(BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY | BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC);
    }
    BTBHGPUScenePost *post = &scene->post;
    post->tonemap_white = 1.0f;
    post->exposure = 1.0f;
    post->contrast = 1.0f;
    post->saturation = 1.0f;
    post->blur_curve = 1.0f;
    post->tonemap_mode = BTBH_GPU_SCENE_TONEMAP_ACES;
    post->upscale_mode = (uint8_t)BTBH_GPU_SCENE_UPSCALE_LINEAR;
    post->flags = setting->lean ? (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS : 0u;
    if (setting->cascades) {
        post->radiance_cascades.tier = BTBH_GPU_SCENE_RC_LOW;
        post->radiance_cascades.indirect_intensity = 1.0f;
        post->radiance_cascades.hero_omni_emitter_index = -1;
        post->radiance_cascades.additive = 1u;
        /* (Each frame's cascades from scratch: no history between the frames compared.) */
        post->radiance_cascades.invalidate = 1u;
    }
    static const float grey[4] = { 0.5f, 0.5f, 0.48f, 1.0f };
    static const float red[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static const float stone[4] = { 0.85f, 0.85f, 0.8f, 1.0f };
    /* The tower (drawn first or last), its custom floats y H and z F. */
    BTBHGPUSceneGeometryBatch tower_batch = cube_batch(smoke);
    tower_batch.roughness = 0.7f;
    tower_batch.flags2 = (uint8_t)((tower->faded ? BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE : 0u) |
        (tower->prepass ? BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS : 0u) |
        (setting->cover ? BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 : 0u));
    /* (B and A on the template whether it fades or not: the run keys compare them.) */
    tower_batch.surface_parameters1[2] = tower->band;
    tower_batch.surface_parameters1[3] = tower->least;
    if (tower->lifted) {
        scene->lift.heightfield = smoke->heightfield;
        scene->lift.world_to_uv[0] = 1.0f / 64.0f;
        scene->lift.world_to_uv[1] = 1.0f / 64.0f;
        scene->lift.world_to_uv[2] = 0.5f;
        scene->lift.world_to_uv[3] = 0.5f;
        scene->lift.height_scale = 1.0f;
        tower_batch.height_lift = &scene->lift;
        tower_batch.flags = (uint8_t)BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
        tower_batch.spot_shadow_visible = 0u;
    }
    const float custom[4] = { 0.0f, tower->h, tower->f, 0.0f };
    if (tower->twin) {
        const float unfaded[4] = { 0.0f, tower->h, 0.0f, 0.0f };
        tower_batch.first_instance = add_instance(scene, -2.2f, 4.0f, 0.0f, 2.0f, 8.0f, 1.0f, stone, unfaded);
        (void)add_instance(scene, 2.2f, 4.0f, 0.0f, 2.0f, 8.0f, 1.0f, stone, custom);
        tower_batch.instance_count = 2u;
    } else {
        tower_batch.first_instance = add_instance(scene, 0.0f, 4.0f, 0.0f, 2.0f, 8.0f, 1.0f, stone, custom);
    }
    BTBHGPUSceneGeometryBatch ground = cube_batch(smoke);
    ground.roughness = 0.5f;
    ground.first_instance = add_instance(scene, 0.0f, -0.25f, 0.0f, 30.0f, 0.5f, 30.0f, grey, NULL);
    BTBHGPUSceneGeometryBatch kaiju = cube_batch(smoke);
    kaiju.unlit_enabled = 1u;
    kaiju.albedo_green = 30u;
    kaiju.albedo_blue = 40u;
    kaiju.first_instance = add_instance(scene, 0.0f, 5.0f, -4.0f, 5.0f, 5.0f, 1.0f, red, NULL);
    const uint8_t tower_visible = tower->hidden ? 0u : 1u;
    const uint8_t tower_casts = tower->no_shadow ? 0u : 1u;
    if (tower->first) {
        scene->tower_batch = scene->batch_count;
        add_batch(scene, tower_batch, tower_visible, tower_casts);
    }
    add_batch(scene, ground, 1u, 1u);
    add_batch(scene, kaiju, 1u, 1u);
    if (!tower->first) {
        scene->tower_batch = scene->batch_count;
        add_batch(scene, tower_batch, tower_visible, tower_casts);
    }
}

static BTBHGPUResult render_with(SmokeWindow *smoke, const ShaderSet *set, const Scene *scene,
    BTBHGPUSceneReport *report) {
    memset(report, 0, sizeof(*report));
    return btbh_gpu_window_scene_render_to_target(
        smoke->window, smoke->target,
        set->paths[0], set->paths[1], set->paths[2], set->paths[3],
        set->paths[4], set->paths[5], set->paths[6], set->paths[7],
        set->paths[8], set->paths[9], set->paths[10],
        SMOKE_SHADER_FORMAT, SIZE, SIZE,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &scene->post,
        &scene->instances[0][0], scene->instance_count, scene->instance_count,
        scene->batches, scene->visibility, scene->shadow_visibility, scene->batch_count,
        20u, 30u, 60u, 255u, report);
}

static uint8_t *render(SmokeWindow *smoke, const Scene *scene, const char *name) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = render_with(smoke, &shaders, scene, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "%s: %s\n", name, report.message);
    }
    assert(result == BTBH_GPU_OK);
    uint8_t *pixels = read_texture(smoke->window, smoke->target);
    dump(name, pixels);
    return pixels;
}

static uint8_t *render_tower(SmokeWindow *smoke, const Setting *setting, const Tower *tower, const char *name) {
    static Scene scene;
    build(&scene, smoke, setting, tower);
    char full[160];
    (void)snprintf(full, sizeof(full), "%s-%s", setting->name, name);
    return render(smoke, &scene, full);
}

/* ------------------------------------------------------------------------------------------------- the face */

enum { PIXEL_OUTSIDE = 0, PIXEL_EDGE = 1, PIXEL_INSIDE = 2 };

/* The tower's front face at each pixel of the render: outside, on its edge, or inside (y the world y at the pixel's
   centre, in float as the renderer interpolates it). `lift` raises the face; the single tower stands at x 0. */
typedef struct Face {
    uint8_t kind[TEXELS];
    float y[TEXELS];
    float row_height[TEXELS];
} Face;

static bool on_face(const double point[3], float lift) {
    return fabs(point[0]) < (double)TOWER_HALF_WIDTH && point[1] > (double)lift &&
        point[1] < (double)lift + (double)TOWER_HEIGHT;
}

static void face_of(const Camera *camera, float lift, Face *face) {
    for (uint32_t py = 0u; py < SIZE; ++py) {
        for (uint32_t px = 0u; px < SIZE; ++px) {
            uint32_t inside = 0u;
            for (uint32_t corner = 0u; corner < 4u; ++corner) {
                double point[3];
                face_point(camera, (double)px + (double)(corner & 1u), (double)py + (double)(corner >> 1u), point);
                inside += on_face(point, lift) ? 1u : 0u;
            }
            const uint32_t index = py * SIZE + px;
            face->kind[index] = inside == 4u ? PIXEL_INSIDE : (inside == 0u ? PIXEL_OUTSIDE : PIXEL_EDGE);
            double point[3];
            face_point(camera, (double)px + 0.5, (double)py + 0.5, point);
            double above[3];
            face_point(camera, (double)px + 0.5, (double)py - 0.5, above);
            face->y[index] = (float)point[1];
            face->row_height[index] = (float)(above[1] - point[1]);
        }
    }
}

/* What the C copy says of a pixel: cut, kept, or too close to a step to tell (1e-5 of s, or of y at a hard edge: the
   GPU's interpolated y is within about 1e-6 of the double ray's). */
enum { FADE_KEPT = 0, FADE_CUT = 1, FADE_AMBIGUOUS = 2 };
#define FADE_STEP_EPSILON 1.0e-5f

static uint32_t cpu_fade(const Tower *tower, uint32_t px, uint32_t py, float y) {
    if (!tower->faded || tower->f == 0.0f) {
        return FADE_KEPT;
    }
    if (tower->band <= 0.0f && fabsf(y - tower->h) < FADE_STEP_EPSILON) {
        return FADE_AMBIGUOUS;
    }
    const float s = btbh_gpu_height_fade_share(y, tower->h, tower->f, tower->band, tower->least);
    const float threshold = btbh_gpu_height_fade_threshold(px, py);
    if (s > 0.0f && fabsf((1.0f - s) - threshold) < FADE_STEP_EPSILON) {
        return FADE_AMBIGUOUS;
    }
    return btbh_gpu_height_fade_cut(px, py, y, tower->h, tower->f, tower->band, tower->least, 0u)
        ? FADE_CUT : FADE_KEPT;
}

/* What a faded frame against its unflagged and behind frames counts. */
typedef struct Analysis {
    uint32_t face_mismatch;   /* inside pixels that aren't the tower's, outside pixels that are */
    uint32_t cut;             /* inside pixels the faded frame changed */
    uint32_t edge_cut;        /* edge pixels it changed (the face covers part of them: either way) */
    uint32_t expected_cut;    /* inside pixels the C copy cuts */
    uint32_t wrong;           /* inside pixels whose state isn't the C copy's */
    uint32_t ambiguous;       /* inside pixels too close to a step */
    uint32_t outside;         /* changed pixels off the face (its edges apart) */
    uint32_t not_behind;      /* cut pixels that aren't the behind frame's */
    uint32_t below;           /* changed pixels below H */
    bool face_checked;        /* face_mismatch counted (U against Bh) */
    float lowest_cut_y;       /* the lowest cut inside pixel's y */
    float lowest_cut_row;     /* its row's height in world units */
} Analysis;

static Analysis analyse(const Face *face, const Tower *tower, const uint8_t *unflagged, const uint8_t *behind,
    const uint8_t *faded, bool check_face) {
    Analysis analysis;
    memset(&analysis, 0, sizeof(analysis));
    analysis.face_checked = check_face;
    analysis.lowest_cut_y = INFINITY;
    for (uint32_t py = 0u; py < SIZE; ++py) {
        for (uint32_t px = 0u; px < SIZE; ++px) {
            const uint32_t index = py * SIZE + px;
            const bool tower_pixel = !same_pixel(unflagged, behind, index);
            if (check_face && ((face->kind[index] == PIXEL_INSIDE && !tower_pixel) ||
                    (face->kind[index] == PIXEL_OUTSIDE && tower_pixel))) {
                analysis.face_mismatch += 1u;
            }
            const bool changed = !same_pixel(unflagged, faded, index);
            if (changed && !same_pixel(faded, behind, index)) {
                analysis.not_behind += 1u;
            }
            if (face->kind[index] == PIXEL_OUTSIDE) {
                analysis.outside += changed ? 1u : 0u;
                continue;
            }
            if (face->kind[index] == PIXEL_EDGE) {
                analysis.edge_cut += changed ? 1u : 0u;
                continue;
            }
            analysis.cut += changed ? 1u : 0u;
            const float y = face->y[index];
            if (changed && y < tower->h) {
                analysis.below += 1u;
            }
            const uint32_t expected = cpu_fade(tower, px, py, y);
            if (expected == FADE_AMBIGUOUS) {
                analysis.ambiguous += 1u;
                continue;
            }
            analysis.expected_cut += expected == FADE_CUT ? 1u : 0u;
            if ((expected == FADE_CUT) != changed) {
                analysis.wrong += 1u;
            }
            if (changed && y < analysis.lowest_cut_y) {
                analysis.lowest_cut_y = y;
                analysis.lowest_cut_row = face->row_height[index];
            }
        }
    }
    return analysis;
}

static void print_analysis(const char *what, const Analysis *analysis) {
    char face[48];
    if (analysis->face_checked) {
        (void)snprintf(face, sizeof(face), "%u face mismatches", analysis->face_mismatch);
    } else {
        (void)snprintf(face, sizeof(face), "the face not compared");
    }
    printf("  %s: %u cut (%u expected; %u on the face's edges), %u wrong, %u ambiguous, %u off the face, %u not what "
        "is behind, %u below H, %s\n", what, analysis->cut, analysis->expected_cut, analysis->edge_cut,
        analysis->wrong, analysis->ambiguous, analysis->outside, analysis->not_behind, analysis->below, face);
}

static void expect_exact(const char *what, const Analysis *analysis, bool behind_exact) {
    print_analysis(what, analysis);
    assert(analysis->face_mismatch == 0u);
    assert(analysis->wrong == 0u);
    assert(analysis->ambiguous == 0u);
    assert(analysis->outside == 0u);
    assert(analysis->below == 0u);
    assert(analysis->cut == analysis->expected_cut);
    assert(!behind_exact || analysis->not_behind == 0u);
    checks += 1;
}

/* ------------------------------------------------------------------------------------------------- the settings */

static const Setting settings[] = {
    { "sun", SHADOWS_SUN, false, false, false, "production_model_2d_shadows_fade.frag" },
    { "omni", SHADOWS_OMNI, false, false, false, "production_model_fade.frag" },
    { "spot", SHADOWS_SPOT, false, false, false, "production_model_2d_shadows_fade.frag" },
    { "unshadowed", SHADOWS_NONE, false, false, false, "production_model_unshadowed_fade.frag" },
    { "rc-sun", SHADOWS_SUN, true, false, false, "production_model_rc_2d_shadows_fade.frag" },
    { "rc-omni", SHADOWS_OMNI, true, false, false, "production_model_rc_fade.frag" },
    { "rc-unshadowed", SHADOWS_NONE, true, false, false, "production_model_rc_unshadowed_fade.frag" },
    { "cover-sun", SHADOWS_SUN, false, true, false, "production_model_cover_2d_shadows_fade.frag" },
    { "cover-omni", SHADOWS_OMNI, false, true, false, "production_model_cover_fade.frag" },
    { "cover-unshadowed", SHADOWS_NONE, false, true, false, "production_model_cover_unshadowed_fade.frag" },
    { "cover-rc-sun", SHADOWS_SUN, true, true, false, "production_model_cover_rc_2d_shadows_fade.frag" },
    { "cover-rc-omni", SHADOWS_OMNI, true, true, false, "production_model_cover_rc_fade.frag" },
    { "cover-rc-unshadowed", SHADOWS_NONE, true, true, false, "production_model_cover_rc_unshadowed_fade.frag" },
    { "lean-sun", SHADOWS_SUN, false, false, true, "production_model_lean_fade.frag" },
    { "lean-spot", SHADOWS_SPOT, false, false, true, "production_model_lean_spot_fade.frag" },
    { "lean-unshadowed", SHADOWS_NONE, false, false, true, "production_model_lean_unshadowed_fade.frag" },
};
#define SETTING_COUNT (sizeof(settings) / sizeof(settings[0]))

/* The lazy creation log's entries since the last read, searched for a name. */
typedef struct LazyLog {
    BTBHGPULazyCreationEntry entries[512];
    uint32_t count;
} LazyLog;

static void read_lazy(BTBHGPUWindow *window, LazyLog *log) {
    log->count = 0u;
    for (;;) {
        uint32_t count = 0u;
        const uint32_t capacity = (uint32_t)(sizeof(log->entries) / sizeof(log->entries[0])) - log->count;
        if (capacity == 0u) {
            /* (More than the log holds: drop the rest.) */
            BTBHGPULazyCreationEntry spare[16];
            do {
                assert(btbh_gpu_window_lazy_creation_report(window, spare, 16u, &count) == BTBH_GPU_OK);
            } while (count == 16u);
            return;
        }
        assert(btbh_gpu_window_lazy_creation_report(window, &log->entries[log->count], capacity, &count) ==
            BTBH_GPU_OK);
        log->count += count;
        if (count < capacity) {
            return;
        }
    }
}

static uint32_t lazy_count(const LazyLog *log, const char *first, const char *second) {
    uint32_t found = 0u;
    for (uint32_t index = 0u; index < log->count; ++index) {
        if (strstr(log->entries[index].name, first) != NULL &&
            (second == NULL || strstr(log->entries[index].name, second) != NULL)) {
            found += 1u;
        }
    }
    return found;
}

/* One setting: U, Bh, D and Dp, held to the C copy: the cut set to the pixel against U, both paths the same to the byte.
   The tower's pixels (U against Bh) are the face's, and a cut pixel is the behind frame's, but under the cascades: there
   the frame that hides the tower (Bh) lights the ground round it differently (the cascades take the view's visibility:
   208 pixels of the sun's setting), so U against Bh isn't held there. */
static void check_setting(SmokeWindow *smoke, const Setting *setting, Face *face, bool tower_first) {
    const bool exact_face = !setting->cascades;
    Tower tower = tower_default();
    tower.first = tower_first;
    uint8_t *unflagged = render_tower(smoke, setting, &tower, "unflagged");
    tower.hidden = true;
    uint8_t *behind = render_tower(smoke, setting, &tower, "behind");
    tower.hidden = false;
    tower.faded = true;
    uint8_t *faded = render_tower(smoke, setting, &tower, "faded");
    tower.prepass = true;
    uint8_t *prepassed = render_tower(smoke, setting, &tower, "faded-prepass");
    const Analysis analysis = analyse(face, &tower, unflagged, behind, faded, exact_face);
    char what[160];
    (void)snprintf(what, sizeof(what), "%s%s, the _fade file", setting->name, tower_first ? " (tower first)" : "");
    expect_exact(what, &analysis, exact_face);
    const uint32_t paths = differing(faded, prepassed);
    printf("  %s%s: the prepass's frame against the _fade file's: %u pixels differ\n", setting->name,
        tower_first ? " (tower first)" : "", paths);
    assert(paths == 0u);
    checks += 1;
    free(unflagged);
    free(behind);
    free(faded);
    free(prepassed);
}

/* Every setting's file, through both paths, in a window of its own (so that its first frames name their pipelines). */
static void check_settings(BTBHGPUDevice *device) {
    puts("the files a frame picks, each through both paths:");
    static Face face;
    const Camera camera = main_camera();
    face_of(&camera, 0.0f, &face);
    uint32_t inside = 0u;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        inside += face.kind[index] == PIXEL_INSIDE ? 1u : 0u;
    }
    printf("  the tower's face: %u inside pixels\n", inside);
    assert(inside > 8000u);
    for (size_t index = 0u; index < SETTING_COUNT; ++index) {
        SmokeWindow smoke = open_window(device);
        static LazyLog log;
        Tower tower = tower_default();
        /* (An unflagged frame first, which makes the rest; then a first faded frame of each path, logged.) */
        free(render_tower(&smoke, &settings[index], &tower, "warm-unflagged"));
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        read_lazy(smoke.window, &log);
        tower.faded = true;
        free(render_tower(&smoke, &settings[index], &tower, "warm-faded"));
        read_lazy(smoke.window, &log);
        const uint32_t named_file = lazy_count(&log, settings[index].fade_file, "depth=lt+w");
        tower.prepass = true;
        free(render_tower(&smoke, &settings[index], &tower, "warm-prepassed"));
        read_lazy(smoke.window, &log);
        const uint32_t named_prepass = lazy_count(&log, "fs=production_prepass_fade.frag", "depth=lt+w");
        const uint32_t named_equal = lazy_count(&log, "depth=eq ", NULL);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
        read_lazy(smoke.window, &log);
        printf("  %s: its first faded frames made %u pipelines of %s, %u of production_prepass_fade.frag and %u at "
            "depth=eq\n", settings[index].name, named_file, settings[index].fade_file, named_prepass, named_equal);
        assert(named_file == 1u && named_prepass == 1u && named_equal == 1u);
        checks += 1;
        check_setting(&smoke, &settings[index], &face, false);
        if (index == 0u) {
            check_setting(&smoke, &settings[index], &face, true);
        }
        close_window(&smoke);
    }
}

/* ------------------------------------------------------------------------------------------------- the fade's shape */

/* The cut height (B 0), the band in eighths, the least opacity in whole blocks, F 0.5, A 1, F 0, a faded and an unfaded
   tower in one batch, the shadows, the lifted tower. */
static void check_shape(SmokeWindow *smoke) {
    puts("the fade's shape (the sun's setting):");
    const Setting *setting = &settings[0];
    static Face face;
    const Camera camera = main_camera();
    face_of(&camera, 0.0f, &face);
    Tower tower = tower_default();
    uint8_t *unflagged = render_tower(smoke, setting, &tower, "shape-unflagged");
    tower.hidden = true;
    uint8_t *behind = render_tower(smoke, setting, &tower, "shape-behind");
    tower.hidden = false;
    /* The shadows: the tower's lies on the ground in view. */
    tower.no_shadow = true;
    uint8_t *shadowless = render_tower(smoke, setting, &tower, "shape-shadowless");
    tower.no_shadow = false;
    uint32_t shadowed = 0u;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        if (face.kind[index] == PIXEL_OUTSIDE && same_pixel(unflagged, behind, index) &&
            !same_pixel(unflagged, shadowless, index)) {
            shadowed += 1u;
        }
    }
    printf("  the tower's shadow: %u ground pixels in view\n", shadowed);
    assert(shadowed > 500u);
    for (uint32_t path = 0u; path < 2u; ++path) {
        tower = tower_default();
        tower.prepass = path == 1u;
        const char *path_name = path == 1u ? "prepass" : "_fade file";
        /* B 1, A 0.2, F 1 (the default). */
        tower.faded = true;
        uint8_t *faded = render_tower(smoke, setting, &tower, path == 1u ? "shape-prepass" : "shape-files");
        Analysis analysis = analyse(&face, &tower, unflagged, behind, faded, true);
        char what[160];
        (void)snprintf(what, sizeof(what), "H 3, B 1, A 0.2, F 1 (%s)", path_name);
        expect_exact(what, &analysis, true);
        /* The band's ramp in eighths, B 4 (so that each eighth holds whole 4 x 4 blocks): the cut share of the whole
           blocks in each eighth is their mean s within 1/16, and climbs eighth by eighth. */
        Tower wide = tower;
        wide.band = 4.0f;
        uint8_t *wide_faded = render_tower(smoke, setting, &wide, path == 1u ? "shape-band-prepass" : "shape-band");
        analysis = analyse(&face, &wide, unflagged, behind, wide_faded, false);
        (void)snprintf(what, sizeof(what), "H 3, B 4 (%s)", path_name);
        expect_exact(what, &analysis, true);
        float share_cut[8] = { 0 };
        float share_mean[8] = { 0 };
        uint32_t share_count[8] = { 0 };
        for (uint32_t by = 0u; by < SIZE; by += 4u) {
            for (uint32_t bx = 0u; bx < SIZE; bx += 4u) {
                /* A whole block: its 16 pixels inside the face and in one eighth of the band. */
                int32_t block_eighth = -1;
                float cut = 0.0f;
                float mean = 0.0f;
                for (uint32_t y = by; y < by + 4u && block_eighth != -2; ++y) {
                    for (uint32_t x = bx; x < bx + 4u; ++x) {
                        const uint32_t index = y * SIZE + x;
                        const float r = (face.y[index] - wide.h) / wide.band;
                        if (face.kind[index] != PIXEL_INSIDE || r < 0.0f || r >= 1.0f ||
                            (block_eighth >= 0 && block_eighth != (int32_t)(r * 8.0f))) {
                            block_eighth = -2;
                            break;
                        }
                        block_eighth = (int32_t)(r * 8.0f);
                        cut += same_pixel(unflagged, wide_faded, index) ? 0.0f : 1.0f;
                        mean += btbh_gpu_height_fade_share(face.y[index], wide.h, wide.f, wide.band, wide.least);
                    }
                }
                if (block_eighth >= 0) {
                    share_cut[block_eighth] += cut;
                    share_mean[block_eighth] += mean;
                    share_count[block_eighth] += 16u;
                }
            }
        }
        printf("  the band in eighths (B 4, %s), the whole blocks' cut share against their mean s:", path_name);
        float previous = -1.0f;
        for (uint32_t eighth = 0u; eighth < 8u; ++eighth) {
            assert(share_count[eighth] >= 16u * 8u);
            const float cut = share_cut[eighth] / (float)share_count[eighth];
            const float mean = share_mean[eighth] / (float)share_count[eighth];
            printf(" %.3f/%.3f", (double)cut, (double)mean);
            assert(fabsf(cut - mean) <= 1.0f / 16.0f);
            assert(cut > previous);
            previous = cut;
        }
        printf("\n");
        checks += 1;
        free(wide_faded);
        /* The least opacity: above H + B every whole 4 x 4 block of the face keeps 3 of 16. */
        uint32_t blocks = 0u;
        for (uint32_t by = 0u; by < SIZE; by += 4u) {
            for (uint32_t bx = 0u; bx < SIZE; bx += 4u) {
                bool whole = true;
                uint32_t kept = 0u;
                for (uint32_t y = by; y < by + 4u && whole; ++y) {
                    for (uint32_t x = bx; x < bx + 4u; ++x) {
                        const uint32_t index = y * SIZE + x;
                        if (face.kind[index] != PIXEL_INSIDE || face.y[index] < tower.h + tower.band + 0.01f) {
                            whole = false;
                            break;
                        }
                        kept += same_pixel(unflagged, faded, index) ? 1u : 0u;
                    }
                }
                if (whole) {
                    blocks += 1u;
                    assert(kept == 3u);
                }
            }
        }
        printf("  the least opacity (%s): %u whole blocks above H + B, each keeps 3 of 16\n", path_name, blocks);
        assert(blocks > 40u);
        checks += 1;
        free(faded);
        /* F 0.5: 6 of 16 cut in each whole block above H + B. */
        tower.f = 0.5f;
        faded = render_tower(smoke, setting, &tower, path == 1u ? "shape-half-prepass" : "shape-half-files");
        analysis = analyse(&face, &tower, unflagged, behind, faded, false);
        (void)snprintf(what, sizeof(what), "F 0.5 (%s)", path_name);
        expect_exact(what, &analysis, true);
        uint32_t half_blocks = 0u;
        for (uint32_t by = 0u; by < SIZE; by += 4u) {
            for (uint32_t bx = 0u; bx < SIZE; bx += 4u) {
                bool whole = true;
                uint32_t cut = 0u;
                for (uint32_t y = by; y < by + 4u && whole; ++y) {
                    for (uint32_t x = bx; x < bx + 4u; ++x) {
                        const uint32_t index = y * SIZE + x;
                        if (face.kind[index] != PIXEL_INSIDE || face.y[index] < tower.h + tower.band + 0.01f) {
                            whole = false;
                            break;
                        }
                        cut += same_pixel(unflagged, faded, index) ? 0u : 1u;
                    }
                }
                if (whole) {
                    half_blocks += 1u;
                    assert(cut == 6u);
                }
            }
        }
        assert(half_blocks > 40u);
        free(faded);
        /* A 1 and F 0: the unflagged frame, to the byte. */
        tower.f = 1.0f;
        tower.least = 1.0f;
        faded = render_tower(smoke, setting, &tower, "shape-least-1");
        const uint32_t least_one = differing(unflagged, faded);
        free(faded);
        tower.least = FADE_A;
        tower.f = 0.0f;
        faded = render_tower(smoke, setting, &tower, "shape-f-0");
        const uint32_t amount_zero = differing(unflagged, faded);
        free(faded);
        printf("  A 1 and F 0 (%s) against the unflagged frame: %u and %u pixels differ\n", path_name, least_one,
            amount_zero);
        assert(least_one == 0u && amount_zero == 0u);
        checks += 1;
        /* The cut height: B 0, a hard edge at H. */
        tower = tower_default();
        tower.prepass = path == 1u;
        tower.faded = true;
        tower.band = 0.0f;
        faded = render_tower(smoke, setting, &tower, path == 1u ? "shape-edge-prepass" : "shape-edge-files");
        analysis = analyse(&face, &tower, unflagged, behind, faded, false);
        (void)snprintf(what, sizeof(what), "B 0 (%s)", path_name);
        expect_exact(what, &analysis, true);
        printf("  the cut height (%s): the lowest cut pixel at y %.4f, H %.1f, a row %.4f\n", path_name,
            (double)analysis.lowest_cut_y, (double)tower.h, (double)analysis.lowest_cut_row);
        assert(analysis.lowest_cut_y >= tower.h);
        assert(analysis.lowest_cut_y - tower.h <= analysis.lowest_cut_row * 1.01f);
        checks += 1;
        free(faded);
        /* A faded and an unfaded tower in one batch: the unfaded one (left) draws as unflagged. */
        tower = tower_default();
        tower.prepass = path == 1u;
        tower.twin = true;
        uint8_t *pair = render_tower(smoke, setting, &tower, "shape-pair-unflagged");
        tower.faded = true;
        uint8_t *pair_faded = render_tower(smoke, setting, &tower, path == 1u ? "shape-pair-prepass" : "shape-pair");
        uint32_t left = 0u;
        uint32_t right = 0u;
        for (uint32_t index = 0u; index < TEXELS; ++index) {
            if (!same_pixel(pair, pair_faded, index)) {
                if (index % SIZE < SIZE / 2u) {
                    left += 1u;
                } else {
                    right += 1u;
                }
            }
        }
        printf("  one batch, a faded tower and an unfaded one (%s): %u pixels cut on the faded side, %u on the other\n",
            path_name, right, left);
        assert(left == 0u && right > 1000u);
        checks += 1;
        free(pair);
        free(pair_faded);
    }
    free(unflagged);
    free(behind);
    free(shadowless);
    /* The lifted tower (on a flat heightfield 1 unit up; it casts no shadow): the cut at the lifted y. */
    static Face lifted_face;
    face_of(&camera, 1.0f, &lifted_face);
    Tower lifted = tower_default();
    lifted.lifted = true;
    lifted.no_shadow = true;
    uint8_t *lifted_unflagged = render_tower(smoke, setting, &lifted, "lift-unflagged");
    lifted.hidden = true;
    uint8_t *lifted_behind = render_tower(smoke, setting, &lifted, "lift-behind");
    lifted.hidden = false;
    lifted.faded = true;
    uint8_t *lifted_faded = render_tower(smoke, setting, &lifted, "lift-faded");
    lifted.prepass = true;
    uint8_t *lifted_prepassed = render_tower(smoke, setting, &lifted, "lift-prepass");
    Analysis analysis = analyse(&lifted_face, &lifted, lifted_unflagged, lifted_behind, lifted_faded, true);
    expect_exact("the lifted tower (production_model_lift.vert)", &analysis, true);
    assert(differing(lifted_faded, lifted_prepassed) == 0u);
    free(lifted_unflagged);
    free(lifted_behind);
    free(lifted_faded);
    free(lifted_prepassed);
}

/* ------------------------------------------------------------------------------------------------- the switches */

static void check_switches(SmokeWindow *smoke) {
    puts("the switches:");
    const Setting *setting = &settings[0];
    Tower tower = tower_default();
    uint8_t *unflagged = render_tower(smoke, setting, &tower, "switch-unflagged");
    tower.faded = true;
    uint8_t *stable = render_tower(smoke, setting, &tower, "switch-stable");
    for (uint32_t path = 0u; path < 2u; ++path) {
        tower.prepass = path == 1u;
        set_env("BTBH_GPU_SCENE_HEIGHT_FADE", "0");
        uint8_t *off = render_tower(smoke, setting, &tower, "switch-off");
        set_env("BTBH_GPU_SCENE_HEIGHT_FADE", "temporal");
        uint8_t *temporal = render_tower(smoke, setting, &tower, "switch-temporal");
        set_env("BTBH_GPU_SCENE_HEIGHT_FADE", "stable");
        uint8_t *forced_stable = render_tower(smoke, setting, &tower, "switch-forced-stable");
        set_env("BTBH_GPU_SCENE_HEIGHT_FADE", NULL);
        /* (0.35.0: the window's TEMPORAL, in a render into a target, which no temporal upscaler runs on.) */
        BTBHGPUSceneReport pattern_report;
        assert(btbh_gpu_window_scene_set_height_fade_pattern(smoke->window,
            BTBH_GPU_SCENE_HEIGHT_FADE_PATTERN_TEMPORAL, &pattern_report) == BTBH_GPU_OK);
        uint8_t *window_temporal = render_tower(smoke, setting, &tower, "switch-window-temporal");
        assert(btbh_gpu_window_scene_set_height_fade_pattern(smoke->window,
            BTBH_GPU_SCENE_HEIGHT_FADE_PATTERN_STABLE, &pattern_report) == BTBH_GPU_OK);
        const uint32_t off_count = differing(off, unflagged);
        const uint32_t temporal_count = differing(temporal, stable);
        const uint32_t forced_count = differing(forced_stable, stable);
        const uint32_t window_count = differing(window_temporal, stable);
        printf("  %s: BTBH_GPU_SCENE_HEIGHT_FADE=0 against the unflagged frame %u pixels differ; =temporal without a "
            "temporal upscaler against the stable frame %u, =stable %u, the window's TEMPORAL %u\n",
            path == 1u ? "prepass" : "_fade file", off_count, temporal_count, forced_count, window_count);
        assert(off_count == 0u && temporal_count == 0u && forced_count == 0u && window_count == 0u);
        checks += 1;
        free(off);
        free(temporal);
        free(forced_stable);
        free(window_temporal);
    }
    /* RFC 0028: a prepassed faded batch under BTBH_GPU_SCENE_PREPASS=0 takes the _fade file and cuts the prepass path's
       pixels, to the byte. */
    tower.prepass = true;
    uint8_t *prepassed = render_tower(smoke, setting, &tower, "switch-prepass");
    set_env("BTBH_GPU_SCENE_PREPASS", "0");
    uint8_t *prepass_off = render_tower(smoke, setting, &tower, "switch-prepass-off");
    set_env("BTBH_GPU_SCENE_PREPASS", NULL);
    const uint32_t prepass_count = differing(prepassed, prepass_off);
    const uint32_t cut_count = differing(unflagged, prepass_off);
    printf("  DEPTH_PREPASS with BTBH_GPU_SCENE_PREPASS=0 against the prepass path: %u pixels differ (%u cut)\n",
        prepass_count, cut_count);
    assert(prepass_count == 0u && cut_count > 1000u && differing(stable, prepass_off) == 0u);
    checks += 1;
    free(prepassed);
    free(prepass_off);
    free(unflagged);
    free(stable);
}

/* ------------------------------------------------------------------------------------------------- NaN, infinities */

/* The custom floats taken flat (the same at every vertex), both paths: a NaN H or F cuts nothing (the unflagged frame,
   to the byte); H +infinity nothing; H -infinity the whole face by F (1 - A), below H too; F +infinity as F 1
   (clamped), to the byte. Each against the C copy at the face's pixels. */
static void check_special(SmokeWindow *smoke) {
    puts("NaN and the infinities (the custom floats taken flat):");
    const Setting *setting = &settings[0];
    static Face face;
    const Camera camera = main_camera();
    face_of(&camera, 0.0f, &face);
    Tower tower = tower_default();
    uint8_t *unflagged = render_tower(smoke, setting, &tower, "special-unflagged");
    tower.hidden = true;
    uint8_t *behind = render_tower(smoke, setting, &tower, "special-behind");
    tower.hidden = false;
    static const struct {
        const char *what;
        int h;          /* 0 FADE_H, 1 NaN, 2 +infinity, 3 -infinity */
        int f;          /* 0 1, 1 NaN, 2 +infinity */
        bool unchanged; /* the unflagged frame, to the byte */
    } cases[5] = {
        { "H NaN", 1, 0, true },
        { "F NaN", 0, 1, true },
        { "H +infinity", 2, 0, true },
        { "H -infinity", 3, 0, false },
        { "F +infinity", 0, 2, false },
    };
    for (uint32_t path = 0u; path < 2u; ++path) {
        Tower plain = tower_default();
        plain.faded = true;
        plain.prepass = path == 1u;
        uint8_t *amount_one = render_tower(smoke, setting, &plain, "special-f-1");
        for (uint32_t index = 0u; index < 5u; ++index) {
            Tower special = plain;
            special.h = cases[index].h == 1 ? nan_value()
                : (cases[index].h == 2 ? INFINITY : (cases[index].h == 3 ? -INFINITY : FADE_H));
            special.f = cases[index].f == 1 ? nan_value() : (cases[index].f == 2 ? INFINITY : 1.0f);
            char name[64];
            (void)snprintf(name, sizeof(name), "special-%u-%u", path, index);
            uint8_t *faded = render_tower(smoke, setting, &special, name);
            const Analysis analysis = analyse(&face, &special, unflagged, behind, faded, false);
            char what[96];
            (void)snprintf(what, sizeof(what), "%s (%s)", cases[index].what, path == 1u ? "prepass" : "_fade file");
            expect_exact(what, &analysis, true);
            const uint32_t against_unflagged = differing(unflagged, faded);
            if (cases[index].unchanged) {
                printf("    against the unflagged frame: %u pixels differ\n", against_unflagged);
                assert(against_unflagged == 0u && analysis.expected_cut == 0u);
            } else if (cases[index].f == 2) {
                const uint32_t against_one = differing(amount_one, faded);
                printf("    against F 1: %u pixels differ\n", against_one);
                assert(against_one == 0u && analysis.cut > 1000u);
            } else {
                /* (The whole face, below H too: more than the F 1 frame cuts above H.) */
                printf("    the whole face by 0.8: %u cut\n", analysis.cut);
                assert(analysis.cut > 9000u);
            }
            checks += 1;
            free(faded);
        }
        free(amount_one);
    }
    free(unflagged);
    free(behind);
}

/* ------------------------------------------------------------------------------------------------- jitter, views */

static uint8_t *present_frames(SmokeWindow *smoke, const Scene *scene, uint32_t frames);

/* Window frames under FSR 3 at the render size (the window's): two windows, the tower unflagged and faded, present the
   same frames (the same jitter, frame by frame); each frame's render-size scene colour is read back after it. Two
   frames of different jitter (the unflagged frames differ: the scene moved) cut the same render pixels where the face
   covers them in both and s is constant (above H + B: F (1 - A) everywhere), and those are the C copy's, the pattern
   on the render target's pixels. The prepass path's frames are the _fade file's, to the byte. On Metal FSR 3 keeps
   FSR 1, which has no jitter: the unflagged frames are the same there, and the rest holds as it is. */
static void check_jitter(BTBHGPUDevice *device) {
    puts("two jitters under FSR 3 (the render-size scene colour):");
    const Setting *setting = &settings[0];
    static Face face;
    const Camera camera = main_camera();
    face_of(&camera, 0.0f, &face);
    enum { FRAMES = 4 };
    uint8_t *colours[3][FRAMES];
    for (uint32_t which = 0u; which < 3u; ++which) {
        static Scene scene;
        SmokeWindow smoke = open_window(device);
        Tower tower = tower_default();
        tower.faded = which != 0u;
        tower.prepass = which == 2u;
        build(&scene, &smoke, setting, &tower);
        scene.post.upscale_mode = (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3;
        scene.post.temporal_camera_near = CAMERA_NEAR;
        scene.post.temporal_camera_far = CAMERA_FAR;
        scene.post.temporal_vertical_fov = (float)CAMERA_FOV;
        scene.post.temporal_frame_seconds = 1.0f / 60.0f;
        scene.post.temporal_meters_per_unit = 1.0f;
        scene.post.temporal_reactive_scale = 0.3f;
        for (uint32_t frame = 0u; frame < FRAMES; ++frame) {
            free(present_frames(&smoke, &scene, 1u));
            SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
            SDL_GPUTexture *texture = btbh_gpu_window_scene_color_texture(smoke.window, &format);
            assert(texture != NULL);
            const uint32_t texel_size = SDL_GPUTextureFormatTexelBlockSize(format);
            assert(texel_size == 8u);
            colours[which][frame] = read_raw(smoke.window, texture, SIZE, SIZE, texel_size);
        }
        close_window(&smoke);
    }
    /* (Equal texels: 8 bytes each.) */
#define SAME_TEXEL(a, b, index) (memcmp(&(a)[(size_t)(index) * 8u], &(b)[(size_t)(index) * 8u], 8u) == 0)
    uint32_t moved = 0u;
    uint32_t paths = 0u;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        moved += SAME_TEXEL(colours[0][2], colours[0][3], index) ? 0u : 1u;
        for (uint32_t frame = 0u; frame < FRAMES; ++frame) {
            paths += SAME_TEXEL(colours[1][frame], colours[2][frame], index) ? 0u : 1u;
        }
    }
    uint32_t compared = 0u;
    uint32_t apart = 0u;
    uint32_t off_pattern = 0u;
    uint32_t cut = 0u;
    for (uint32_t py = 1u; py + 1u < SIZE; ++py) {
        for (uint32_t px = 1u; px + 1u < SIZE; ++px) {
            /* Well inside the face in both frames (the jitter moves it by under a pixel) and above H + B. */
            bool inside = true;
            for (int dy = -1; dy <= 1 && inside; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const uint32_t near_index = (uint32_t)((int)py + dy) * SIZE + (uint32_t)((int)px + dx);
                    if (face.kind[near_index] != PIXEL_INSIDE ||
                        face.y[near_index] < FADE_H + FADE_B + 0.1f) {
                        inside = false;
                        break;
                    }
                }
            }
            if (!inside) {
                continue;
            }
            const uint32_t index = py * SIZE + px;
            const bool cut2 = !SAME_TEXEL(colours[0][2], colours[1][2], index);
            const bool cut3 = !SAME_TEXEL(colours[0][3], colours[1][3], index);
            compared += 1u;
            apart += cut2 != cut3 ? 1u : 0u;
            cut += cut2 ? 1u : 0u;
            const bool expected = btbh_gpu_height_fade_cut(px, py, 100.0f, FADE_H, 1.0f, FADE_B, FADE_A, 0u);
            off_pattern += (cut2 != expected ? 1u : 0u) + (cut3 != expected ? 1u : 0u);
        }
    }
#undef SAME_TEXEL
    printf("  the unflagged frames 2 and 3: %u render pixels moved; above H + B, %u pixels well inside the face in "
        "both, %u cut in frame 2, %u cut in one frame and not the other, %u off the C copy's pattern; the prepass "
        "path's frames against the _fade file's: %u texels differ\n", moved, compared, cut, apart, off_pattern, paths);
#if defined(__APPLE__)
    /* (Metal keeps FSR 1 for FSR 3: no jitter, so nothing moves.) */
    assert(moved == 0u && compared > 2000u && cut > compared / 2u);
#else
    assert(moved > 100u && compared > 2000u && cut > compared / 2u);
#endif
    assert(apart == 0u && off_pattern == 0u && paths == 0u);
    checks += 1;
    for (uint32_t which = 0u; which < 3u; ++which) {
        for (uint32_t frame = 0u; frame < FRAMES; ++frame) {
            free(colours[which][frame]);
        }
    }
}

/* Two scene views split down the middle (btbh_gpu_window_scene_present_views), each with the main camera: the faded
   tower (across the split) cuts the C copy's pixels in each half, the pattern continuous across the line, through both
   paths alike, and the same pixels as one view (present_views with one view) cuts. (The split frames aren't the
   one-view frames to the byte, unflagged too: a few dozen pixels, the views' own.) */
static uint8_t *present_split(SmokeWindow *smoke, const Scene *scene, uint32_t view_count) {
    BTBHGPUSceneView views[2];
    memset(views, 0, sizeof(views));
    for (uint32_t index = 0u; index < view_count; ++index) {
        memcpy(views[index].view_projection, scene->camera.view_projection, sizeof(views[index].view_projection));
        memcpy(views[index].right, scene->camera.right, sizeof(views[index].right));
        memcpy(views[index].up, scene->camera.up, sizeof(views[index].up));
        memcpy(views[index].position, scene->camera.position, sizeof(views[index].position));
        if (view_count == 2u) {
            const float right_half[3] = { 1.0f, 0.0f, -0.5f * (float)SIZE };
            const float left_half[3] = { -1.0f, 0.0f, 0.5f * (float)SIZE };
            memcpy(views[index].clip, index == 0u ? right_half : left_half, sizeof(views[index].clip));
        }
    }
    BTBHGPUSceneViewReport view_reports[2];
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_present_views(smoke->window,
        shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3], shaders.paths[4], shaders.paths[5],
        shaders.paths[6], shaders.paths[7], shaders.paths[8], shaders.paths[9], shaders.paths[10], SMOKE_SHADER_FORMAT,
        SIZE, SIZE, views, view_count, &scene->lighting, &scene->post, &scene->instances[0][0], scene->instance_count,
        scene->instance_count, scene->batches, NULL, NULL, scene->batch_count, 20u, 30u, 60u, 255u, view_reports,
        &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "present_views: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    BTBHGPUTextureReport copied;
    memset(&copied, 0, sizeof(copied));
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    return read_texture(smoke->window, smoke->frame);
}

static void check_views(BTBHGPUDevice *device) {
    puts("scene views (present_views, two views split down the middle):");
    const Setting *setting = &settings[0];
    static Face face;
    const Camera camera = main_camera();
    face_of(&camera, 0.0f, &face);
    SmokeWindow smoke = open_window(device);
    static Scene scene;
    uint8_t *frames[3][2];
    for (uint32_t which = 0u; which < 3u; ++which) {
        Tower tower = tower_default();
        tower.faded = which != 0u;
        tower.prepass = which == 2u;
        build(&scene, &smoke, setting, &tower);
        for (uint32_t views = 0u; views < 2u; ++views) {
            frames[which][views] = present_split(&smoke, &scene, views + 1u);
            char name[64];
            (void)snprintf(name, sizeof(name), "views-%u-%u", which, views + 1u);
            dump(name, frames[which][views]);
        }
    }
    close_window(&smoke);
    Tower tower = tower_default();
    tower.faded = true;
    for (uint32_t path = 0u; path < 2u; ++path) {
        const Analysis analysis = analyse(&face, &tower, frames[0][1], frames[0][1], frames[1u + path][1], false);
        char what[96];
        (void)snprintf(what, sizeof(what), "two views (%s)", path == 1u ? "prepass" : "_fade file");
        expect_exact(what, &analysis, false);
    }
    uint32_t left = 0u;
    uint32_t right = 0u;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        if (!same_pixel(frames[0][1], frames[1][1], index)) {
            if (index % SIZE < SIZE / 2u) {
                left += 1u;
            } else {
                right += 1u;
            }
        }
    }
    const uint32_t paths = differing(frames[1][1], frames[2][1]);
    uint32_t cut_apart = 0u;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        const bool cut_one = !same_pixel(frames[0][0], frames[1][0], index);
        const bool cut_two = !same_pixel(frames[0][1], frames[1][1], index);
        cut_apart += cut_one != cut_two ? 1u : 0u;
    }
    printf("  cut in the left view %u, in the right %u; the prepass path against the _fade file's: %u; pixels cut in "
        "the split frame and not in one view's or the other way: %u (the split frames against one view's, unflagged: "
        "%u)\n", left, right, paths, cut_apart, differing(frames[0][0], frames[0][1]));
    assert(left > 1000u && right > 1000u && paths == 0u && cut_apart == 0u);
    checks += 1;
    for (uint32_t which = 0u; which < 3u; ++which) {
        free(frames[which][0]);
        free(frames[which][1]);
    }
}

/* Under FSR 3 (window frames), =temporal turns the pattern a place a frame: its frames differ from the stable ones,
   where two windows drawing the stable frames agree. */
static uint8_t *present_frames(SmokeWindow *smoke, const Scene *scene, uint32_t frames) {
    BTBHGPUSceneReport report;
    for (uint32_t frame = 0u; frame < frames; ++frame) {
        memset(&report, 0, sizeof(report));
        const BTBHGPUResult result = btbh_gpu_window_scene_present_instances(smoke->window,
            shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3], shaders.paths[4],
            shaders.paths[5], shaders.paths[6], shaders.paths[7], shaders.paths[8], shaders.paths[9],
            shaders.paths[10], SMOKE_SHADER_FORMAT, SIZE, SIZE, scene->camera.view_projection, scene->camera.right,
            scene->camera.up, scene->camera.position, &scene->lighting, &scene->post, &scene->instances[0][0],
            scene->instance_count, scene->instance_count, scene->batches, scene->batch_count, 20u, 30u, 60u, 255u,
            &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "present: %s\n", report.message);
        }
        assert(result == BTBH_GPU_OK);
        BTBHGPUTextureReport copied;
        memset(&copied, 0, sizeof(copied));
        assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    }
    return read_texture(smoke->window, smoke->frame);
}

static void check_temporal(BTBHGPUDevice *device) {
    puts("BTBH_GPU_SCENE_HEIGHT_FADE=temporal under FSR 3 (window frames):");
    const Setting *setting = &settings[0];
    for (uint32_t path = 0u; path < 2u; ++path) {
        static Scene scene;
        Tower tower = tower_default();
        tower.faded = true;
        tower.prepass = path == 1u;
        uint8_t *frames[3];
        for (uint32_t which = 0u; which < 3u; ++which) {
            SmokeWindow smoke = open_window(device);
            build(&scene, &smoke, setting, &tower);
            scene.post.upscale_mode = (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3;
            scene.post.temporal_camera_near = CAMERA_NEAR;
            scene.post.temporal_camera_far = CAMERA_FAR;
            scene.post.temporal_vertical_fov = (float)CAMERA_FOV;
            scene.post.temporal_frame_seconds = 1.0f / 60.0f;
            scene.post.temporal_meters_per_unit = 1.0f;
            scene.post.temporal_reactive_scale = 0.3f;
            set_env("BTBH_GPU_SCENE_HEIGHT_FADE", which == 2u ? "temporal" : NULL);
            frames[which] = present_frames(&smoke, &scene, 6u);
            set_env("BTBH_GPU_SCENE_HEIGHT_FADE", NULL);
            close_window(&smoke);
        }
        const uint32_t control = differing(frames[0], frames[1]);
        const uint32_t turned = differing(frames[0], frames[2]);
        printf("  %s: two stable windows differ in %u pixels; the turning pattern's against the stable in %u\n",
            path == 1u ? "prepass" : "_fade file", control, turned);
        if (control == 0u) {
#if defined(__APPLE__)
            /* (Metal keeps FSR 1 for FSR 3, so =temporal has no temporal frame to turn: the frames are the stable.) */
            assert(turned == 0u);
#else
            assert(turned > 100u);
#endif
            checks += 1;
        } else {
            printf("  (FSR 3's frames aren't the same run to run here: the turn isn't told apart)\n");
        }
        for (uint32_t which = 0u; which < 3u; ++which) {
            free(frames[which]);
        }
    }
}

/* ------------------------------------------------------------------------------------------------- the pattern */

/* RFC 0028 phase 2 (0.35.0): the window's pattern (btbh_gpu_window_scene_set_height_fade_pattern). Two windows present
   the same frames (so the same jitter, frame by frame): U the tower unflagged, T faded. After each frame the
   render-size scene colour of both is read back; T's cut pixels (T against U where the face covers a pixel and its
   neighbours, above H + B) are matched against the C copy's at the phase the window's count says
   (btbh_gpu_height_fade_temporal_phase of the count on a temporal frame, else 0): the stable pattern to the pixel, the
   noise but for PATTERN_SLACK pixels (the GPU may fuse the noise's multiplies and adds: a share within a ULP of a
   pixel's noise falls either side), and each frame told apart from the stable pattern's (a temporal frame) and the next
   turn's (every frame). */

typedef enum PatternCall {
    PATTERN_PRESENT = 0,      /* btbh_gpu_window_scene_present_instances */
    PATTERN_VIEWS_ONE = 1,    /* btbh_gpu_window_scene_present_views, one view */
    PATTERN_VIEWS_TWO = 2,    /* present_views, two views split down the middle (split co-op) */
    PATTERN_TARGET = 3        /* btbh_gpu_window_scene_render_to_target */
} PatternCall;

static void temporal_post(Scene *scene, uint8_t upscale_mode) {
    scene->post.upscale_mode = upscale_mode;
    scene->post.taau_flags = 0u;
    scene->post.temporal_camera_near = CAMERA_NEAR;
    scene->post.temporal_camera_far = CAMERA_FAR;
    scene->post.temporal_vertical_fov = (float)CAMERA_FOV;
    scene->post.temporal_frame_seconds = 1.0f / 60.0f;
    scene->post.temporal_meters_per_unit = 1.0f;
    scene->post.temporal_reactive_scale = 0.3f;
}

/* Whether a frame that asked for FSR 3 ran what this backend runs: FSR 3 on Vulkan; on Metal FSR 3's passes have no
   metallib, so it keeps FSR 1 (btbh_gpu_fsr3.c), the mode a present and a prewarm report there, and no frame there is
   temporal. */
static bool fsr3_as_backend(uint8_t mode) {
#if defined(__APPLE__)
    return mode == BTBH_GPU_SCENE_UPSCALE_FSR1;
#else
    return mode == BTBH_GPU_SCENE_UPSCALE_FSR3;
#endif
}

/* One frame by `call`; returns the upscale mode it ran, and (but for a render into a target, whose runtime is its own)
   the render-size scene colour, 8 bytes a texel, in *colour. */
/* The scene colour's bytes a texel (8: RGBA16F), from the last frame read. */
static uint32_t pattern_texel = 8u;

static uint8_t pattern_frame(SmokeWindow *smoke, const Scene *scene, PatternCall call, uint8_t **colour) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUResult result;
    *colour = NULL;
    if (call == PATTERN_TARGET) {
        result = render_with(smoke, &shaders, scene, &report);
        assert(result == BTBH_GPU_OK);
        return report.upscale_mode;
    }
    if (call == PATTERN_PRESENT) {
        result = btbh_gpu_window_scene_present_instances(smoke->window,
            shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3], shaders.paths[4],
            shaders.paths[5], shaders.paths[6], shaders.paths[7], shaders.paths[8], shaders.paths[9],
            shaders.paths[10], SMOKE_SHADER_FORMAT, SIZE, SIZE, scene->camera.view_projection, scene->camera.right,
            scene->camera.up, scene->camera.position, &scene->lighting, &scene->post, &scene->instances[0][0],
            scene->instance_count, scene->instance_count, scene->batches, scene->batch_count, 20u, 30u, 60u, 255u,
            &report);
    } else {
        const uint32_t view_count = call == PATTERN_VIEWS_TWO ? 2u : 1u;
        BTBHGPUSceneView views[2];
        memset(views, 0, sizeof(views));
        for (uint32_t index = 0u; index < view_count; ++index) {
            memcpy(views[index].view_projection, scene->camera.view_projection, sizeof(views[index].view_projection));
            memcpy(views[index].right, scene->camera.right, sizeof(views[index].right));
            memcpy(views[index].up, scene->camera.up, sizeof(views[index].up));
            memcpy(views[index].position, scene->camera.position, sizeof(views[index].position));
            if (view_count == 2u) {
                const float right_half[3] = { 1.0f, 0.0f, -0.5f * (float)SIZE };
                const float left_half[3] = { -1.0f, 0.0f, 0.5f * (float)SIZE };
                memcpy(views[index].clip, index == 0u ? right_half : left_half, sizeof(views[index].clip));
            }
        }
        BTBHGPUSceneViewReport view_reports[2];
        result = btbh_gpu_window_scene_present_views(smoke->window,
            shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3], shaders.paths[4],
            shaders.paths[5], shaders.paths[6], shaders.paths[7], shaders.paths[8], shaders.paths[9],
            shaders.paths[10], SMOKE_SHADER_FORMAT, SIZE, SIZE, views, view_count, &scene->lighting, &scene->post,
            &scene->instances[0][0], scene->instance_count, scene->instance_count, scene->batches, NULL, NULL,
            scene->batch_count, 20u, 30u, 60u, 255u, view_reports, &report);
    }
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "pattern frame: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    /* (The frame is pending until it is shown or copied: copied and read back, as present_frames does, before the
       scene colour is read.) */
    BTBHGPUTextureReport copied;
    memset(&copied, 0, sizeof(copied));
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    free(read_texture(smoke->window, smoke->frame));
    SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTexture *texture = btbh_gpu_window_scene_color_texture(smoke->window, &format);
    assert(texture != NULL);
    pattern_texel = SDL_GPUTextureFormatTexelBlockSize(format);
    assert(pattern_texel == 4u || pattern_texel == 8u);
    *colour = read_raw(smoke->window, texture, SIZE, SIZE, pattern_texel);
    return report.upscale_mode;
}

/* The pixels well inside the face (the jitter moves it by under a pixel) above H + B, where s is F (1 - A). */
static bool pattern_pixel(const Face *face, uint32_t px, uint32_t py) {
    if (px == 0u || py == 0u || px + 1u >= SIZE || py + 1u >= SIZE) {
        return false;
    }
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const uint32_t index = (uint32_t)((int)py + dy) * SIZE + (uint32_t)((int)px + dx);
            if (face->kind[index] != PIXEL_INSIDE || face->y[index] < FADE_H + FADE_B + 0.1f) {
                return false;
            }
        }
    }
    return true;
}

#define PATTERN_NONE (-1)     /* nothing cut (=0) */
#define PATTERN_SLACK 8u      /* the noise's pixels the GPU may put on the other side of the share */

static bool pattern_cuts[TEXELS];

/* T's cut pixels against U into pattern_cuts; returns how many pattern_pixel holds at; counts[index] += 1 at each. */
static uint32_t pattern_read(const Face *face, const uint8_t *unflagged, const uint8_t *faded, uint32_t *counts) {
    uint32_t cut_count = 0u;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        pattern_cuts[index] = memcmp(&unflagged[(size_t)index * pattern_texel], &faded[(size_t)index * pattern_texel],
            pattern_texel) != 0;
        if (pattern_cuts[index] && pattern_pixel(face, index % SIZE, index / SIZE)) {
            cut_count += 1u;
            if (counts != NULL) {
                counts[index] += 1u;
            }
        }
    }
    return cut_count;
}

/* How many of pattern_pixel's pixels pattern_cuts has otherwise than the C copy at `phase`. */
static uint32_t pattern_off(const Face *face, uint32_t phase) {
    uint32_t off = 0u;
    for (uint32_t py = 0u; py < SIZE; ++py) {
        for (uint32_t px = 0u; px < SIZE; ++px) {
            if (pattern_pixel(face, px, py) &&
                pattern_cuts[py * SIZE + px] != btbh_gpu_height_fade_cut(px, py, 100.0f, FADE_H, 1.0f, FADE_B, FADE_A,
                    phase)) {
                off += 1u;
            }
        }
    }
    return off;
}

/* A frame's checks: nothing cut where `expected` is PATTERN_NONE; else the C copy's cut at `expected` (0 exactly, the
   noise within PATTERN_SLACK), apart from the stable pattern's on a temporal frame and from the turn `next` on every
   frame. Returns the pixels off `expected`. */
static uint32_t pattern_expect(const Face *face, uint32_t cut, int expected, uint32_t next, const char *what) {
    if (expected == PATTERN_NONE) {
        printf("  %s: nothing cut (expected nothing)\n", what);
        assert(cut == 0u);
        return 0u;
    }
    const uint32_t off = pattern_off(face, (uint32_t)expected);
    const uint32_t off_stable = expected == 0 ? off : pattern_off(face, 0u);
    const uint32_t off_next = pattern_off(face, next);
    printf("  %s: %u pixels cut, %u off phase %d's (expected), %u off the stable pattern's, %u off the next turn's "
        "(%u)\n", what, cut, off, expected, off_stable, off_next, next);
    assert(cut > 2000u && off_next > 100u);
    if (expected == 0) {
        assert(off == 0u);
    } else {
        assert(off <= PATTERN_SLACK && off_stable > 100u);
    }
    return off;
}

typedef enum PatternSet {
    SET_KEEP = 0,
    SET_STABLE = 1,
    SET_TEMPORAL = 2,
    SET_REFUSED_2 = 3,
    SET_REFUSED_MAX = 4
} PatternSet;

typedef struct PatternStep {
    const char *what;
    PatternCall call;
    uint8_t upscale_mode;
    const char *env;          /* BTBH_GPU_SCENE_HEIGHT_FADE for the step's frames */
    PatternSet set;           /* T's call before the step's frames */
    uint32_t frames;
} PatternStep;

/* The window's sequence: each step's expectations follow from the window's pattern, the override, whether a temporal
   upscaler runs (FSR 3 on a frame of one view) and the count, which moves only on a temporal frame. */
static const PatternStep pattern_steps[] = {
    { "TEMPORAL, FSR 3", PATTERN_PRESENT, BTBH_GPU_SCENE_UPSCALE_FSR3, NULL, SET_TEMPORAL, 5u },
    { "TEMPORAL, LINEAR", PATTERN_PRESENT, BTBH_GPU_SCENE_UPSCALE_LINEAR, NULL, SET_KEEP, 2u },
    { "TEMPORAL, FSR 1", PATTERN_PRESENT, BTBH_GPU_SCENE_UPSCALE_FSR1, NULL, SET_KEEP, 1u },
    { "TEMPORAL, FSR 3 again", PATTERN_PRESENT, BTBH_GPU_SCENE_UPSCALE_FSR3, NULL, SET_KEEP, 1u },
    { "TEMPORAL, two views (FSR 3 asked)", PATTERN_VIEWS_TWO, BTBH_GPU_SCENE_UPSCALE_FSR3, NULL, SET_KEEP, 2u },
    { "TEMPORAL, one view (present_views)", PATTERN_VIEWS_ONE, BTBH_GPU_SCENE_UPSCALE_FSR3, NULL, SET_KEEP, 1u },
    { "TEMPORAL, a render into a target", PATTERN_TARGET, BTBH_GPU_SCENE_UPSCALE_FSR3, NULL, SET_KEEP, 1u },
    { "TEMPORAL, FSR 3 after the target", PATTERN_PRESENT, BTBH_GPU_SCENE_UPSCALE_FSR3, NULL, SET_KEEP, 1u },
    { "TEMPORAL under =stable", PATTERN_PRESENT, BTBH_GPU_SCENE_UPSCALE_FSR3, "stable", SET_KEEP, 1u },
    { "TEMPORAL under =0", PATTERN_PRESENT, BTBH_GPU_SCENE_UPSCALE_FSR3, "0", SET_KEEP, 1u },
    { "a refused 2 (TEMPORAL kept)", PATTERN_PRESENT, BTBH_GPU_SCENE_UPSCALE_FSR3, NULL, SET_REFUSED_2, 1u },
    { "STABLE, FSR 3", PATTERN_PRESENT, BTBH_GPU_SCENE_UPSCALE_FSR3, NULL, SET_STABLE, 1u },
    { "a refused 0xffffffff (STABLE kept)", PATTERN_PRESENT, BTBH_GPU_SCENE_UPSCALE_FSR3, NULL, SET_REFUSED_MAX, 1u },
    { "STABLE under =temporal", PATTERN_PRESENT, BTBH_GPU_SCENE_UPSCALE_FSR3, "temporal", SET_KEEP, 2u },
    { "TEMPORAL again, FSR 3", PATTERN_PRESENT, BTBH_GPU_SCENE_UPSCALE_FSR3, NULL, SET_TEMPORAL, 7u },
};

static void pattern_set(BTBHGPUWindow *window, PatternSet set, bool *temporal) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    if (set == SET_STABLE || set == SET_TEMPORAL) {
        assert(btbh_gpu_window_scene_set_height_fade_pattern(window, set == SET_TEMPORAL
            ? BTBH_GPU_SCENE_HEIGHT_FADE_PATTERN_TEMPORAL : BTBH_GPU_SCENE_HEIGHT_FADE_PATTERN_STABLE, &report) ==
            BTBH_GPU_OK);
        assert(report.result == BTBH_GPU_OK && report.message[0] == '\0');
        *temporal = set == SET_TEMPORAL;
    } else if (set == SET_REFUSED_2 || set == SET_REFUSED_MAX) {
        const uint32_t value = set == SET_REFUSED_2 ? 2u : 0xffffffffu;
        assert(btbh_gpu_window_scene_set_height_fade_pattern(window, (BTBHGPUSceneHeightFadePattern)value, &report) ==
            BTBH_GPU_INVALID_ARGUMENT);
        assert(report.result == BTBH_GPU_INVALID_ARGUMENT &&
            strstr(report.message, "neither STABLE (0) nor TEMPORAL (1)") != NULL);
        /* (report may be NULL.) */
        assert(btbh_gpu_window_scene_set_height_fade_pattern(window, (BTBHGPUSceneHeightFadePattern)value, NULL) ==
            BTBH_GPU_INVALID_ARGUMENT);
    }
}

static void check_pattern(BTBHGPUDevice *device) {
    puts("the window's pattern (btbh_gpu_window_scene_set_height_fade_pattern):");
    const Setting *setting = &settings[0];
    static Face face;
    const Camera camera = main_camera();
    face_of(&camera, 0.0f, &face);
    {
        /* A NULL window is refused. */
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        assert(btbh_gpu_window_scene_set_height_fade_pattern(NULL, BTBH_GPU_SCENE_HEIGHT_FADE_PATTERN_TEMPORAL,
            &report) == BTBH_GPU_INVALID_ARGUMENT);
        assert(report.result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, "the window is NULL") != NULL);
        assert(btbh_gpu_window_scene_set_height_fade_pattern(NULL, BTBH_GPU_SCENE_HEIGHT_FADE_PATTERN_STABLE, NULL) ==
            BTBH_GPU_INVALID_ARGUMENT);
    }
    static uint32_t counts[TEXELS];
    for (uint32_t path = 0u; path < 2u; ++path) {
        static Scene unflagged_scene;
        static Scene faded_scene;
        SmokeWindow u = open_window(device);
        SmokeWindow t = open_window(device);
        Tower tower = tower_default();
        build(&unflagged_scene, &u, setting, &tower);
        tower.faded = true;
        tower.prepass = path == 1u;
        build(&faded_scene, &t, setting, &tower);
        memset(counts, 0, sizeof(counts));
        bool temporal = false;
        uint32_t count = 0u;
        uint32_t averaged = 0u;
        uint32_t averaged_off = 0u;
        uint32_t frames = 0u;
        for (size_t step_index = 0u; step_index < sizeof(pattern_steps) / sizeof(pattern_steps[0]); ++step_index) {
            const PatternStep *step = &pattern_steps[step_index];
            pattern_set(t.window, step->set, &temporal);
            temporal_post(&unflagged_scene, step->upscale_mode);
            temporal_post(&faded_scene, step->upscale_mode);
            for (uint32_t frame = 0u; frame < step->frames; ++frame) {
                set_env("BTBH_GPU_SCENE_HEIGHT_FADE", step->env);
                uint8_t *u_colour = NULL;
                uint8_t *t_colour = NULL;
                const uint8_t u_mode = pattern_frame(&u, &unflagged_scene, step->call, &u_colour);
                const uint8_t t_mode = pattern_frame(&t, &faded_scene, step->call, &t_colour);
                set_env("BTBH_GPU_SCENE_HEIGHT_FADE", NULL);
                assert(u_mode == t_mode);
                frames += 1u;
                const bool upscaler = step->call != PATTERN_TARGET && t_mode == BTBH_GPU_SCENE_UPSCALE_FSR3;
                bool turned = temporal;
                if (step->env != NULL && strcmp(step->env, "temporal") == 0) {
                    turned = true;
                } else if (step->env != NULL && strcmp(step->env, "stable") == 0) {
                    turned = false;
                }
                const bool switched_off = step->env != NULL && strcmp(step->env, "0") == 0;
                int expected = switched_off ? PATTERN_NONE : 0;
                if (!switched_off && turned && upscaler) {
                    expected = (int)btbh_gpu_height_fade_temporal_phase(count);
                    count += 1u;
                }
                char what[256];
                (void)snprintf(what, sizeof(what), "%s%s, frame %u, upscale mode %u", path == 1u ? "prepass, " : "",
                    step->what, frames, (unsigned)t_mode);
                if (step->call == PATTERN_TARGET) {
                    printf("  %s: (a render into a target: not read)\n", what);
                    continue;
                }
                const bool average = !switched_off && turned && upscaler && averaged < 16u;
                const uint32_t cut = pattern_read(&face, u_colour, t_colour, average ? counts : NULL);
                const uint32_t off = pattern_expect(&face, cut, expected, btbh_gpu_height_fade_temporal_phase(count),
                    what);
                averaged += average ? 1u : 0u;
                averaged_off += average ? off : 0u;
                if (step->call == PATTERN_VIEWS_TWO) {
                    /* Two views never run FSR 3 (FSR 1 in its place). */
                    assert(t_mode == BTBH_GPU_SCENE_UPSCALE_FSR1);
                }
                free(u_colour);
                free(t_colour);
            }
        }
#if defined(__APPLE__)
        /* Metal: FSR 3 keeps FSR 1 there, so no frame drew the temporal pattern and the count never moved. */
        printf("  %son Metal no temporal frame (FSR 3 keeps FSR 1): %u frames averaged, the count %u\n",
            path == 1u ? "prepass, " : "", averaged, count);
        assert(averaged == 0u && count == 0u);
        (void)averaged_off;
#else
        /* Over the first 16 temporal frames (turns 0..15) every pixel was cut within 2 times of 16 s (s = F (1 - A) =
           0.8: 11 to 14 times), but where one of those frames' few odd pixels moved it; the region's share is s. */
        uint32_t pixels = 0u;
        uint32_t outside = 0u;
        uint64_t total = 0u;
        const double share = (double)(1.0f - FADE_A);
        for (uint32_t index = 0u; index < TEXELS; ++index) {
            if (pattern_pixel(&face, index % SIZE, index / SIZE)) {
                pixels += 1u;
                total += counts[index];
                outside += fabs((double)counts[index] - 16.0 * share) < 2.0 ? 0u : 1u;
            }
        }
        const double mean = (double)total / (16.0 * (double)pixels);
        printf("  %sover the first 16 temporal frames: %u pixels, %u cut further than 2 times from 16 s (those frames "
            "had %u odd pixels); the mean share %.4f against s %.4f (within 1/128)\n", path == 1u ? "prepass, " : "",
            pixels, outside, averaged_off, mean, share);
        assert(averaged == 16u && count == 18u && pixels > 2000u && outside <= averaged_off);
        assert(fabs(mean - share) <= 1.0 / 128.0);
#endif
        checks += 1;
        close_window(&t);
        close_window(&u);
    }
}

/* The phone TAAU turns the pattern as FSR 3 does (a fresh window: turns 0, 1, 2, 3 from its first frame). It must run
   on SPIR-V (a frame that falls back to LINEAR fails the check); Metal builds no TAAU shader, so there the check prints
   SKIP and adds nothing. */
static void check_pattern_taau(BTBHGPUDevice *device) {
    puts("the window's pattern under the phone TAAU:");
#if defined(__APPLE__)
    (void)device;
    puts("  SKIP: no TAAU shader on Metal (the mode runs as LINEAR there)");
    return;
#else
    static Face face;
    const Camera camera = main_camera();
    face_of(&camera, 0.0f, &face);
    static Scene unflagged_scene;
    static Scene faded_scene;
    SmokeWindow u = open_window(device);
    SmokeWindow t = open_window(device);
    Tower tower = tower_default();
    build(&unflagged_scene, &u, &settings[0], &tower);
    tower.faded = true;
    build(&faded_scene, &t, &settings[0], &tower);
    temporal_post(&unflagged_scene, BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE);
    temporal_post(&faded_scene, BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE);
    BTBHGPUSceneReport report;
    assert(btbh_gpu_window_scene_set_height_fade_pattern(t.window, BTBH_GPU_SCENE_HEIGHT_FADE_PATTERN_TEMPORAL,
        &report) == BTBH_GPU_OK);
    for (uint32_t frame = 0u; frame < 4u; ++frame) {
        uint8_t *u_colour = NULL;
        uint8_t *t_colour = NULL;
        const uint8_t u_mode = pattern_frame(&u, &unflagged_scene, PATTERN_PRESENT, &u_colour);
        const uint8_t t_mode = pattern_frame(&t, &faded_scene, PATTERN_PRESENT, &t_colour);
        if (t_mode != BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE || u_mode != t_mode) {
            fprintf(stderr, "the TAAU didn't run on SPIR-V: upscale modes %u and %u\n", (unsigned)u_mode,
                (unsigned)t_mode);
        }
        assert(u_mode == BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE && t_mode == BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE);
        char what[64];
        (void)snprintf(what, sizeof(what), "frame %u", frame);
        const uint32_t cut = pattern_read(&face, u_colour, t_colour, NULL);
        (void)pattern_expect(&face, cut, (int)btbh_gpu_height_fade_temporal_phase(frame),
            btbh_gpu_height_fade_temporal_phase(frame + 1u), what);
        free(u_colour);
        free(t_colour);
    }
    checks += 1;
    close_window(&t);
    close_window(&u);
#endif
}

/* Every setting's _fade file and the prepass draw the noise (review 1; the delta review: the file each frame drew is
   read from the window's lazy creation log, so a frame that swaps its file fails). Per setting a fresh TEMPORAL window
   T presents the faded tower through its _fade file (turn 0), then through the prepass (turn 1), and a STABLE window U
   the unflagged tower in step; each T frame is matched against the C copy as check_pattern's are. FSR 3 draws 15 of the
   16 files. The lean spot file writes one colour target, so a lean frame with the spot's share into FSR 3's six takes
   the lean unshadowed file (btbh_gpu_scene_lean_set): its row runs under the phone TAAU, as the phone draws it. FSR 3's
   jitter is off (BTBH_FSR3_JITTER=off). Metal runs neither temporal upscaler, so there the check prints SKIP. */
static void check_pattern_files(BTBHGPUDevice *device) {
    puts("the temporal pattern through every setting's file and the prepass (FSR 3, its jitter off; the lean spot "
        "file under the TAAU):");
#if defined(__APPLE__)
    (void)device;
    puts("  SKIP: neither temporal upscaler runs on Metal (FSR 3 keeps FSR 1, the TAAU runs as LINEAR)");
#else
    static Face face;
    const Camera camera = main_camera();
    face_of(&camera, 0.0f, &face);
    set_env("BTBH_FSR3_JITTER", "off");
    const char *drawn[SETTING_COUNT + 1u];
    uint32_t drawn_count = 0u;
    for (size_t index = 0u; index < SETTING_COUNT; ++index) {
        const Setting *setting = &settings[index];
        const bool taau = strcmp(setting->fade_file, "production_model_lean_spot_fade.frag") == 0;
        const uint8_t upscale =
            taau ? (uint8_t)BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE : (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3;
        static Scene unflagged_scene;
        static Scene faded_scene;
        static LazyLog log;
        SmokeWindow u = open_window(device);
        SmokeWindow t = open_window(device);
        Tower tower = tower_default();
        build(&unflagged_scene, &u, setting, &tower);
        temporal_post(&unflagged_scene, upscale);
        BTBHGPUSceneReport report;
        assert(btbh_gpu_window_scene_set_height_fade_pattern(t.window, BTBH_GPU_SCENE_HEIGHT_FADE_PATTERN_TEMPORAL,
            &report) == BTBH_GPU_OK);
        btbh_gpu_window_set_lazy_creation_log_enabled(t.window, 1u);
        read_lazy(t.window, &log);
        for (uint32_t path = 0u; path < 2u; ++path) {
            const char *file = path == 1u ? "production_prepass_fade.frag" : setting->fade_file;
            tower.faded = true;
            tower.prepass = path == 1u;
            build(&faded_scene, &t, setting, &tower);
            temporal_post(&faded_scene, upscale);
            uint8_t *u_colour = NULL;
            uint8_t *t_colour = NULL;
            const uint8_t u_mode = pattern_frame(&u, &unflagged_scene, PATTERN_PRESENT, &u_colour);
            const uint8_t t_mode = pattern_frame(&t, &faded_scene, PATTERN_PRESENT, &t_colour);
            read_lazy(t.window, &log);
            if (t_mode != upscale || u_mode != t_mode) {
                fprintf(stderr, "%s: the upscaler didn't run: upscale modes %u and %u, not %u\n", setting->name,
                    (unsigned)u_mode, (unsigned)t_mode, (unsigned)upscale);
            }
            assert(u_mode == upscale && t_mode == upscale);
            /* The file the frame drew: its pipeline made by this frame, and no other fade file opened or drawn (the
               log names a pipeline's shaders as "fs=<file>", a shader it opens by its file name). */
            char needle[96];
            (void)snprintf(needle, sizeof(needle), "fs=%s", file);
            const uint32_t named = lazy_count(&log, needle, NULL);
            uint32_t other = 0u;
            for (uint32_t entry = 0u; entry < log.count; ++entry) {
                if (strstr(log.entries[entry].name, "_fade.frag") != NULL &&
                    strstr(log.entries[entry].name, file) == NULL) {
                    other += 1u;
                    printf("  %s: another fade file's pipeline: %s\n", setting->name, log.entries[entry].name);
                }
            }
            char what[192];
            (void)snprintf(what, sizeof(what), "%s, %s (%s; made %u of its pipelines, %u of another fade file)",
                setting->name, file, taau ? "the TAAU" : "FSR 3", named, other);
            const uint32_t cut = pattern_read(&face, u_colour, t_colour, NULL);
            (void)pattern_expect(&face, cut, (int)btbh_gpu_height_fade_temporal_phase(path),
                btbh_gpu_height_fade_temporal_phase(path + 1u), what);
            assert(named >= 1u && other == 0u);
            bool seen = false;
            for (uint32_t known = 0u; known < drawn_count; ++known) {
                seen = seen || strcmp(drawn[known], file) == 0;
            }
            if (!seen) {
                assert(drawn_count < SETTING_COUNT + 1u);
                drawn[drawn_count++] = file;
            }
            free(u_colour);
            free(t_colour);
        }
        btbh_gpu_window_set_lazy_creation_log_enabled(t.window, 0u);
        read_lazy(t.window, &log);
        checks += 1;
        close_window(&t);
        close_window(&u);
    }
    printf("  %u fade files drawn under TEMPORAL, each named by its frame's pipelines\n", drawn_count);
    assert(drawn_count == 16u);
    checks += 1;
    set_env("BTBH_FSR3_JITTER", NULL);
#endif
}

static void build_templates(Scene *scene, const SmokeWindow *smoke, const Setting *setting, bool faded);

/* The temporal pattern needs nothing a prewarm doesn't make: a TEMPORAL window's prewarm (FSR 3, the faded tower
   through both paths) makes what a STABLE window's makes, and its temporal frames then make no pipeline and no shader
   (the lazy creation log, what BTBH_GPU_LOG_LAZY_CREATION=1 prints, names none). */
static void check_pattern_prewarm(BTBHGPUDevice *device) {
    puts("the window's pattern and the prewarm:");
    uint64_t made[2] = { 0u, 0u };
    for (uint32_t which = 0u; which < 2u; ++which) {
        SmokeWindow smoke = open_window(device);
        static Scene scene;
        build_templates(&scene, &smoke, &settings[0], true);
        temporal_post(&scene, BTBH_GPU_SCENE_UPSCALE_FSR3);
        BTBHGPUSceneReport report;
        if (which == 1u) {
            assert(btbh_gpu_window_scene_set_height_fade_pattern(smoke.window,
                BTBH_GPU_SCENE_HEIGHT_FADE_PATTERN_TEMPORAL, &report) == BTBH_GPU_OK);
        }
        const BTBHGPUCreationStats before = creation_stats();
        memset(&report, 0, sizeof(report));
        const BTBHGPUResult result = btbh_gpu_window_scene_prewarm(smoke.window, shaders.paths[0], shaders.paths[1],
            shaders.paths[2], shaders.paths[3], shaders.paths[4], shaders.paths[5], shaders.paths[6],
            shaders.paths[7], shaders.paths[8], shaders.paths[9], shaders.paths[10], SMOKE_SHADER_FORMAT, SIZE, SIZE,
            &scene.lighting, &scene.post, scene.batches, scene.batch_count, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "prewarm: %s\n", report.message);
        }
        assert(result == BTBH_GPU_OK && fsr3_as_backend(report.upscale_mode));
        const BTBHGPUCreationStats prewarmed = creation_stats();
        made[which] = prewarmed.graphics_pipelines - before.graphics_pipelines;
        if (which == 1u) {
            btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
            for (uint32_t frame = 0u; frame < 6u; ++frame) {
                uint8_t *colour = NULL;
                assert(fsr3_as_backend(pattern_frame(&smoke, &scene, PATTERN_PRESENT, &colour)));
                free(colour);
            }
            static LazyLog log;
            read_lazy(smoke.window, &log);
            uint32_t pipelines = 0u;
            uint32_t shader_files = 0u;
            for (uint32_t index = 0u; index < log.count; ++index) {
                pipelines += log.entries[index].kind == BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE ? 1u : 0u;
                shader_files += log.entries[index].kind == BTBH_GPU_LAZY_CREATION_SHADER ? 1u : 0u;
            }
            printf("  the STABLE window's prewarm made %llu pipelines, the TEMPORAL one's %llu; its 6 temporal frames "
                "then: %u lazy entries, %u pipelines, %u shaders\n", (unsigned long long)made[0],
                (unsigned long long)made[1], log.count, pipelines, shader_files);
            assert(made[0] == made[1] && made[0] > 0u && pipelines == 0u && shader_files == 0u);
            expect_nothing_made(&prewarmed, "the TEMPORAL window's frames after its prewarm");
            btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
        }
        close_window(&smoke);
    }
}

/* ------------------------------------------------------------------------------------------------- controls */

/* The checks fail where the renderer goes wrong: the prepassed faded tower's opaque pipelines at LESS_EQUAL (a test-only
   hook, in a fresh window) let its cut fragments through over the red box and the sky drawn before it; and with the fade
   switched off (BTBH_GPU_SCENE_HEIGHT_FADE=0) every pixel the C copy cuts counts as wrong. */
static void check_controls(BTBHGPUDevice *device) {
    puts("negative controls:");
    const Setting *setting = &settings[0];
    static Face face;
    const Camera camera = main_camera();
    face_of(&camera, 0.0f, &face);
    SmokeWindow smoke = open_window(device);
    Tower tower = tower_default();
    uint8_t *unflagged = render_tower(&smoke, setting, &tower, "control-unflagged");
    tower.hidden = true;
    uint8_t *behind = render_tower(&smoke, setting, &tower, "control-behind");
    tower.hidden = false;
    tower.faded = true;
    tower.prepass = true;
    btbh_gpu_scene_set_height_fade_test_compare(BTBH_GPU_SCENE_DEPTH_LESS_EQUAL);
    uint8_t *less_equal = render_tower(&smoke, setting, &tower, "control-less-equal");
    btbh_gpu_scene_set_height_fade_test_compare(BTBH_GPU_SCENE_DEPTH_EQUAL);
    const Analysis wrong_compare = analyse(&face, &tower, unflagged, behind, less_equal, true);
    print_analysis("LESS_EQUAL in place of EQUAL (the tower drawn last)", &wrong_compare);
    assert(wrong_compare.wrong > 1000u && wrong_compare.cut == 0u);
    checks += 1;
    close_window(&smoke);
    /* (A fresh window: the hook's pipelines are gone.) */
    smoke = open_window(device);
    set_env("BTBH_GPU_SCENE_HEIGHT_FADE", "0");
    tower.prepass = false;
    uint8_t *off = render_tower(&smoke, setting, &tower, "control-off");
    set_env("BTBH_GPU_SCENE_HEIGHT_FADE", NULL);
    const Analysis switched_off = analyse(&face, &tower, unflagged, behind, off, false);
    print_analysis("the fade switched off", &switched_off);
    assert(switched_off.wrong == switched_off.expected_cut && switched_off.wrong > 1000u);
    checks += 1;
    /* And the checked frame in that window, as it should be. */
    uint8_t *right = render_tower(&smoke, setting, &tower, "control-right");
    const Analysis fine = analyse(&face, &tower, unflagged, behind, right, true);
    expect_exact("the same window, the fade on", &fine, true);
    close_window(&smoke);
    free(unflagged);
    free(behind);
    free(less_equal);
    free(off);
    free(right);
}

/* ------------------------------------------------------------------------------------------------- refusals */

typedef void (*Spoil)(Scene *scene, const SmokeWindow *smoke);

static void spoil_transparent(Scene *scene, const SmokeWindow *smoke) {
    (void)smoke;
    scene->batches[scene->tower_batch].transparency_enabled = 1u;
}
static void spoil_less_equal(Scene *scene, const SmokeWindow *smoke) {
    (void)smoke;
    scene->batches[scene->tower_batch].depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
}
static void spoil_stencil(Scene *scene, const SmokeWindow *smoke) {
    (void)smoke;
    scene->batches[scene->tower_batch].stencil_reference = 2u;
    scene->batches[scene->tower_batch].stencil_mask = 0xffu;
}
static void spoil_alpha_cut(Scene *scene, const SmokeWindow *smoke) {
    (void)smoke;
    scene->batches[scene->tower_batch].alpha_cutoff = 0.5f;
}
static void spoil_dissolve(Scene *scene, const SmokeWindow *smoke) {
    (void)smoke;
    scene->batches[scene->tower_batch].surface_variant = BTBH_GPU_SCENE_SURFACE_DISSOLVE;
}
static void spoil_shatter(Scene *scene, const SmokeWindow *smoke) {
    (void)smoke;
    scene->batches[scene->tower_batch].surface_variant = BTBH_GPU_SCENE_SURFACE_SHATTER;
}
static void spoil_pixel_water(Scene *scene, const SmokeWindow *smoke) {
    (void)smoke;
    scene->batches[scene->tower_batch].surface_variant = BTBH_GPU_SCENE_SURFACE_PIXEL_WATER;
}
static void spoil_ice(Scene *scene, const SmokeWindow *smoke) {
    (void)smoke;
    scene->batches[scene->tower_batch].surface_variant = BTBH_GPU_SCENE_SURFACE_ICE;
}
static void spoil_band(Scene *scene, const SmokeWindow *smoke) {
    (void)smoke;
    scene->batches[scene->tower_batch].surface_parameters1[2] = -0.5f;
}
static void spoil_least(Scene *scene, const SmokeWindow *smoke) {
    (void)smoke;
    scene->batches[scene->tower_batch].surface_parameters1[3] = 1.5f;
}
static void spoil_seed(Scene *scene, const SmokeWindow *smoke) {
    static BTBHGPUSceneWorldDetail detail;
    memset(&detail, 0, sizeof(detail));
    detail.albedo_texture = smoke->detail;
    detail.level_tile[0] = detail.level_tile[1] = 1.0f;
    detail.wall_tile[0] = detail.wall_tile[1] = 1.0f;
    detail.seed_component = 2u;
    scene->batches[scene->tower_batch].world_detail = &detail;
}

typedef struct Refusal {
    const char *what;
    Spoil spoil;
    const char *text;
} Refusal;

static void check_refusals(SmokeWindow *smoke) {
    puts("refusals:");
    static const Refusal refusals[] = {
        { "transparent", spoil_transparent, "the transparent or refraction pass draws this batch" },
        { "LESS_EQUAL", spoil_less_equal, "depth_compare isn't LESS" },
        { "a stencil", spoil_stencil, "the batch has a stencil" },
        { "alpha_cutoff", spoil_alpha_cut, "alpha_cutoff is above 0" },
        { "DISSOLVE", spoil_dissolve, "the DISSOLVE and SHATTER surfaces don't fade" },
        { "SHATTER", spoil_shatter, "the DISSOLVE and SHATTER surfaces don't fade" },
        { "PIXEL_WATER", spoil_pixel_water, "the PIXEL_WATER and ICE surfaces don't fade" },
        { "ICE", spoil_ice, "the PIXEL_WATER and ICE surfaces don't fade" },
        { "a band below 0", spoil_band, "the band, is below 0" },
        { "a least opacity above 1", spoil_least, "the least opacity, lies outside 0..1" },
        { "a world detail seeded by custom y", spoil_seed, "seeded by custom y or z" },
    };
    const Setting *setting = &settings[0];
    static Scene scene;
    for (size_t index = 0u; index < sizeof(refusals) / sizeof(refusals[0]); ++index) {
        for (uint32_t mode = 0u; mode < 3u; ++mode) {
            /* mode 0 as it is, 1 with BTBH_GPU_SCENE_HEIGHT_FADE=0, 2 with BTBH_GPU_SCENE_PREPASS=0 and the prepass's
               bit (whose own check names the rules they share). */
            Tower tower = tower_default();
            tower.faded = true;
            tower.prepass = mode == 2u;
            build(&scene, smoke, setting, &tower);
            refusals[index].spoil(&scene, smoke);
            set_env("BTBH_GPU_SCENE_HEIGHT_FADE", mode == 1u ? "0" : NULL);
            set_env("BTBH_GPU_SCENE_PREPASS", mode == 2u ? "0" : NULL);
            BTBHGPUSceneReport report;
            const BTBHGPUResult result = render_with(smoke, &shaders, &scene, &report);
            set_env("BTBH_GPU_SCENE_HEIGHT_FADE", NULL);
            set_env("BTBH_GPU_SCENE_PREPASS", NULL);
            char expected[96];
            (void)snprintf(expected, sizeof(expected), "GPU scene batch %u: flags2 %s", scene.tower_batch,
                mode == 2u && btbh_gpu_scene_prepass_problem(&scene.batches[scene.tower_batch]) != NULL
                    ? "DEPTH_PREPASS" : "HEIGHT_FADE");
            if (result != BTBH_GPU_INVALID_ARGUMENT || strstr(report.message, expected) == NULL ||
                (strstr(expected, "HEIGHT_FADE") != NULL && strstr(report.message, refusals[index].text) == NULL)) {
                fprintf(stderr, "%s (mode %u): %d %s\n", refusals[index].what, mode, (int)result, report.message);
            }
            assert(result == BTBH_GPU_INVALID_ARGUMENT);
            assert(strstr(report.message, expected) != NULL);
            assert(strstr(expected, "HEIGHT_FADE") == NULL || strstr(report.message, refusals[index].text) != NULL);
            if (mode == 0u) {
                printf("  %s: %s\n", refusals[index].what, report.message);
            }
            /* The prewarm drops the bit: it passes, and the unflagged render then makes nothing. */
            memset(&report, 0, sizeof(report));
            const BTBHGPUResult prewarmed = btbh_gpu_window_scene_prewarm_render_to_target(smoke->window,
                smoke->target, shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3],
                shaders.paths[4], shaders.paths[5], shaders.paths[6], shaders.paths[7], shaders.paths[8],
                shaders.paths[9], shaders.paths[10], SMOKE_SHADER_FORMAT, SIZE, SIZE, &scene.lighting, &scene.post,
                scene.batches, scene.batch_count, &report);
            if (prewarmed != BTBH_GPU_OK) {
                fprintf(stderr, "%s (prewarm): %s\n", refusals[index].what, report.message);
            }
            assert(prewarmed == BTBH_GPU_OK);
            if (mode == 0u) {
                const BTBHGPUCreationStats before = creation_stats();
                scene.batches[scene.tower_batch].flags2 &= (uint8_t)~(uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE;
                const BTBHGPUResult unflagged = render_with(smoke, &shaders, &scene, &report);
                if (unflagged != BTBH_GPU_OK) {
                    /* (Some spoils are refused for themselves: a band below 0 on SHATTER's wind is fine, but the
                       surfaces' own checks may take others; the prewarm passed, which is the point.) */
                    printf("    (the unflagged batch: %s)\n", report.message);
                } else {
                    const BTBHGPUCreationStats now = creation_stats();
                    assert(now.graphics_pipelines == before.graphics_pipelines && now.shaders == before.shaders);
                }
            }
            checks += 1;
        }
    }
    /* A batch with both bits that the prepass can't draw names the prepass. */
    Tower both = tower_default();
    both.faded = true;
    both.prepass = true;
    build(&scene, smoke, setting, &both);
    scene.batches[scene.tower_batch].alpha_cutoff = 0.5f;
    BTBHGPUSceneReport report;
    assert(render_with(smoke, &shaders, &scene, &report) == BTBH_GPU_INVALID_ARGUMENT);
    printf("  both bits, alpha_cutoff: %s\n", report.message);
    assert(strstr(report.message, "flags2 DEPTH_PREPASS") != NULL);
    checks += 1;
}

/* ------------------------------------------------------------------------------------------------- prewarm */

static BTBHGPUResult prewarm_scene(SmokeWindow *smoke, const Scene *scene, BTBHGPUSceneReport *report) {
    memset(report, 0, sizeof(*report));
    return btbh_gpu_window_scene_prewarm_render_to_target(smoke->window, smoke->target, shaders.paths[0],
        shaders.paths[1], shaders.paths[2], shaders.paths[3], shaders.paths[4], shaders.paths[5], shaders.paths[6],
        shaders.paths[7], shaders.paths[8], shaders.paths[9], shaders.paths[10], SMOKE_SHADER_FORMAT, SIZE, SIZE,
        &scene->lighting, &scene->post, scene->batches, scene->batch_count, report);
}

/* Templates with both paths' towers (one prepassed, one not) in one scene, faded, prewarmed with bit 2; then frames
   faded and unfaded, full and lean. */
static void build_templates(Scene *scene, const SmokeWindow *smoke, const Setting *setting, bool faded) {
    Tower tower = tower_default();
    tower.faded = faded;
    build(scene, smoke, setting, &tower);
    /* A second tower batch, prepassed, at another x. */
    BTBHGPUSceneGeometryBatch prepassed = scene->batches[scene->tower_batch];
    prepassed.flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
    static const float stone[4] = { 0.85f, 0.85f, 0.8f, 1.0f };
    const float custom[4] = { 0.0f, FADE_H, 1.0f, 0.0f };
    prepassed.first_instance = add_instance(scene, 3.5f, 4.0f, -1.0f, 2.0f, 8.0f, 1.0f, stone, custom);
    add_batch(scene, prepassed, 1u, 1u);
}

static void check_prewarm(BTBHGPUDevice *device) {
    puts("prewarm:");
    /* A frame without the bit opens no fade file and makes no fade pipeline. */
    {
        SmokeWindow smoke = open_window(device);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        static Scene scene;
        build_templates(&scene, &smoke, &settings[0], false);
        free(render(&smoke, &scene, "prewarm-unflagged-first"));
        static LazyLog log;
        read_lazy(smoke.window, &log);
        const uint32_t fade_entries = lazy_count(&log, "_fade.frag", NULL);
        const uint32_t equal_entries = lazy_count(&log, "depth=eq ", NULL);
        printf("  a fresh window's first frame without the bit: %u log entries, %u name a fade file, %u depth=eq\n",
            log.count, fade_entries, equal_entries);
        assert(log.count > 0u && fade_entries == 0u && equal_entries == 0u);
        checks += 1;
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
        close_window(&smoke);
    }
    for (uint32_t lean = 0u; lean < 2u; ++lean) {
        const Setting *setting = lean == 1u ? &settings[13] : &settings[0];
        /* Without the option: the faded templates' prewarm, then the unfaded frame makes pipelines. */
        {
            SmokeWindow smoke = open_window(device);
            static Scene faded;
            static Scene unfaded;
            build_templates(&faded, &smoke, setting, true);
            build_templates(&unfaded, &smoke, setting, false);
            BTBHGPUSceneReport report;
            assert(prewarm_scene(&smoke, &faded, &report) == BTBH_GPU_OK);
            const BTBHGPUCreationStats before = creation_stats();
            free(render(&smoke, &faded, "prewarm-faded"));
            expect_nothing_made(&before, lean == 1u ? "lean, the faded frame after its prewarm"
                : "the faded frame after its prewarm");
            const BTBHGPUCreationStats unfaded_before = creation_stats();
            free(render(&smoke, &unfaded, "prewarm-unfaded"));
            const BTBHGPUCreationStats unfaded_after = creation_stats();
            printf("  %swithout BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS the unfaded frame made %llu "
                "pipelines\n", lean == 1u ? "lean, " : "",
                (unsigned long long)(unfaded_after.graphics_pipelines - unfaded_before.graphics_pipelines));
            assert(unfaded_after.graphics_pipelines > unfaded_before.graphics_pipelines);
            close_window(&smoke);
        }
        /* With it: the faded and unfaded frames make nothing. */
        {
            SmokeWindow smoke = open_window(device);
            static Scene faded;
            static Scene unfaded;
            build_templates(&faded, &smoke, setting, true);
            build_templates(&unfaded, &smoke, setting, false);
            faded.post.prewarm_flags = (uint8_t)BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS;
            BTBHGPUSceneReport report;
            const BTBHGPUCreationStats before = creation_stats();
            const BTBHGPUResult result = prewarm_scene(&smoke, &faded, &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "prewarm: %s\n", report.message);
            }
            assert(result == BTBH_GPU_OK);
            const BTBHGPUCreationStats prewarmed = creation_stats();
            printf("  %sthe faded templates' prewarm with BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS made %llu "
                "pipelines\n", lean == 1u ? "lean, " : "",
                (unsigned long long)(prewarmed.graphics_pipelines - before.graphics_pipelines));
            faded.post.prewarm_flags = 0u;
            free(render(&smoke, &faded, "prewarm-both-faded"));
            free(render(&smoke, &unfaded, "prewarm-both-unfaded"));
            /* (BTBH_GPU_SCENE_HEIGHT_FADE=0 draws the faded templates on the unfaded pipelines.) */
            set_env("BTBH_GPU_SCENE_HEIGHT_FADE", "0");
            free(render(&smoke, &faded, "prewarm-both-switched-off"));
            set_env("BTBH_GPU_SCENE_HEIGHT_FADE", NULL);
            expect_nothing_made(&prewarmed, lean == 1u ? "lean, the faded and unfaded frames after the prewarm"
                : "the faded and unfaded frames after the prewarm");
            /* The next bit is refused (bit 3 before 0.44.0, when it became RFC 0036's CEL_BOTH_VARIANTS). */
#if defined(BTBH_GPU_SCENE_HAS_CEL_LOOK)
            faded.post.prewarm_flags = (uint8_t)(1u << 4);
#else
            faded.post.prewarm_flags = (uint8_t)(1u << 3);
#endif
            assert(prewarm_scene(&smoke, &faded, &report) == BTBH_GPU_INVALID_ARGUMENT);
            assert(strstr(report.message, "prewarm_flags") != NULL);
            checks += 1;
            close_window(&smoke);
        }
    }
}

/* ------------------------------------------------------------------------------------------------- missing files */

typedef struct ShaderCopy {
    char from[1100];
    char to[1100];
    uint32_t copied;
    uint32_t failed;
    uint32_t skipped;
} ShaderCopy;

/* Copies every file of the shader folder but the fade's (a name with "_fade." in it). */
static SDL_EnumerationResult SDLCALL copy_shader_file(void *userdata, const char *dirname, const char *fname) {
    ShaderCopy *copy = (ShaderCopy *)userdata;
    (void)dirname;
    if (strstr(fname, "_fade.") != NULL) {
        copy->skipped += 1u;
        return SDL_ENUM_CONTINUE;
    }
    char from[2300];
    char to[2300];
    const int from_length = snprintf(from, sizeof(from), "%s/%s", copy->from, fname);
    const int to_length = snprintf(to, sizeof(to), "%s/%s", copy->to, fname);
    SDL_PathInfo info;
    if (from_length > 0 && (size_t)from_length < sizeof(from) && SDL_GetPathInfo(from, &info) &&
        info.type == SDL_PATHTYPE_DIRECTORY) {
        return SDL_ENUM_CONTINUE;
    }
    if (from_length <= 0 || (size_t)from_length >= sizeof(from) || to_length <= 0 || (size_t)to_length >= sizeof(to) ||
        !SDL_CopyFile(from, to)) {
        fprintf(stderr, "check_missing: could not copy %s/%s into %s\n", copy->from, fname, copy->to);
        copy->failed += 1u;
        return SDL_ENUM_CONTINUE;
    }
    copy->copied += 1u;
    return SDL_ENUM_CONTINUE;
}

static bool remove_folder(const char *path, uint32_t *removed) {
    *removed = 0u;
    bool all = true;
    int listed = 0;
    char **names = SDL_GlobDirectory(path, NULL, 0, &listed);
    if (names != NULL) {
        for (int index = listed - 1; index >= 0; --index) {
            char file[2300];
            const int length = snprintf(file, sizeof(file), "%s/%s", path, names[index]);
            if (length > 0 && (size_t)length < sizeof(file) && SDL_RemovePath(file)) {
                *removed += 1u;
            } else {
                printf("  left behind: %s/%s\n", path, names[index]);
                all = false;
            }
        }
        SDL_free(names);
    }
    if (!SDL_RemovePath(path)) {
        printf("  left behind: the folder %s\n", path);
        all = false;
    }
    return all;
}

/* Review 1 (0.35.0): a present refused after its frame is prepared leaves the temporal pattern's count. A fresh
   TEMPORAL window under FSR 3 (its jitter off, so the unflagged window needs no matching frames) presents the faded
   tower first through `fadeless`, the folder without the fade files: refused when the opaque pass makes the faded
   batch's pipeline, after btbh_gpu_scene_prepare_frame (the window's pipelines are made once, so this has to be its
   first faded frame). Then through the full folder twice: turns 0 and 1 (with the count moved in prepare_frame, as
   before the fix, 1 and 2). refused_count_begin makes the refused present while the folder is there and keeps what it
   said; refused_count_check, after the folder's removal (so a failing assert leaves no folder behind), asserts it and
   draws the two turns. Metal runs no temporal upscaler (the count never moves there): SKIP. */
typedef struct RefusedCount {
    bool ran;
    SmokeWindow u;
    SmokeWindow t;
    Scene unflagged_scene;
    Scene faded_scene;
    BTBHGPUResult refused;
    char message[256];
} RefusedCount;

#if !defined(__APPLE__)
/* A window present of `scene` through `set` (the window's frame, not read back); its result. */
static BTBHGPUResult present_through(SmokeWindow *smoke, const ShaderSet *set, const Scene *scene,
    BTBHGPUSceneReport *report) {
    memset(report, 0, sizeof(*report));
    return btbh_gpu_window_scene_present_instances(smoke->window,
        set->paths[0], set->paths[1], set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6],
        set->paths[7], set->paths[8], set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, SIZE, SIZE,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &scene->post, &scene->instances[0][0], scene->instance_count, scene->instance_count,
        scene->batches, scene->batch_count, 20u, 30u, 60u, 255u, report);
}
#endif

static void refused_count_begin(BTBHGPUDevice *device, const ShaderSet *fadeless, RefusedCount *state) {
    state->ran = false;
#if defined(__APPLE__)
    (void)device;
    (void)fadeless;
#else
    set_env("BTBH_FSR3_JITTER", "off");
    state->u = open_window(device);
    state->t = open_window(device);
    Tower tower = tower_default();
    build(&state->unflagged_scene, &state->u, &settings[0], &tower);
    temporal_post(&state->unflagged_scene, BTBH_GPU_SCENE_UPSCALE_FSR3);
    tower.faded = true;
    build(&state->faded_scene, &state->t, &settings[0], &tower);
    temporal_post(&state->faded_scene, BTBH_GPU_SCENE_UPSCALE_FSR3);
    BTBHGPUSceneReport report;
    assert(btbh_gpu_window_scene_set_height_fade_pattern(state->t.window, BTBH_GPU_SCENE_HEIGHT_FADE_PATTERN_TEMPORAL,
        &report) == BTBH_GPU_OK);
    state->refused = present_through(&state->t, fadeless, &state->faded_scene, &report);
    (void)snprintf(state->message, sizeof(state->message), "%s", report.message);
    printf("  a fresh TEMPORAL window's first present, through it: %s\n", state->message);
    state->ran = true;
#endif
}

static void refused_count_check(RefusedCount *state) {
    if (!state->ran) {
        puts("  SKIP: the count on a refused present (no temporal upscaler on Metal: the count never moves there)");
        return;
    }
    assert(state->refused == BTBH_GPU_INVALID_ARGUMENT && strstr(state->message, "is missing") != NULL);
    static Face face;
    const Camera camera = main_camera();
    face_of(&camera, 0.0f, &face);
    uint8_t *u_colour = NULL;
    assert(pattern_frame(&state->u, &state->unflagged_scene, PATTERN_PRESENT, &u_colour) ==
        BTBH_GPU_SCENE_UPSCALE_FSR3);
    for (uint32_t turn = 0u; turn < 2u; ++turn) {
        uint8_t *t_colour = NULL;
        assert(pattern_frame(&state->t, &state->faded_scene, PATTERN_PRESENT, &t_colour) ==
            BTBH_GPU_SCENE_UPSCALE_FSR3);
        char what[96];
        (void)snprintf(what, sizeof(what), "then through the full folder, turn %u", turn);
        const uint32_t cut = pattern_read(&face, u_colour, t_colour, NULL);
        (void)pattern_expect(&face, cut, (int)btbh_gpu_height_fade_temporal_phase(turn),
            btbh_gpu_height_fade_temporal_phase(turn + 1u), what);
        free(t_colour);
    }
    checks += 1;
    free(u_colour);
    close_window(&state->t);
    close_window(&state->u);
    set_env("BTBH_FSR3_JITTER", NULL);
}

/* A shader folder without the fade files (shaders from before 0.31.0): a faded render fails naming its file; an
   unflagged one draws as with the full folder, to the byte; a TEMPORAL window's faded present through it is refused and
   leaves the count (refused_count_begin and _check). The folder is the run's own (its runs mode and a tick in its
   name), removed before any of the checks' asserts, and an earlier crashed run's of the same mode (older than ten
   minutes) first. */
static void check_missing(BTBHGPUDevice *device) {
    puts("a shader folder without the fade files:");
    static ShaderCopy copy;
    memset(&copy, 0, sizeof(copy));
    const char *runs = SDL_getenv("BTBH_GPU_SCENE_RUNS");
    const char *mode = runs == NULL || runs[0] == '\0' ? "plain" : (strcmp(runs, "verify") == 0 ? "verify" : "runs");
    char parent[1100];
    (void)snprintf(parent, sizeof(parent), "%s/..", BTBH_GPU_SMOKE_SHADER_DIR);
    char stale_pattern[128];
    (void)snprintf(stale_pattern, sizeof(stale_pattern), "btbh_height_fade_smoke_shaders_%s_*", mode);
    int stale_count = 0;
    char **stale = SDL_GlobDirectory(parent, stale_pattern, 0, &stale_count);
    SDL_Time now = 0;
    const bool have_now = SDL_GetCurrentTime(&now);
    if (stale != NULL) {
        for (int index = 0; index < stale_count; ++index) {
            char stale_path[1400];
            (void)snprintf(stale_path, sizeof(stale_path), "%s/%s", parent, stale[index]);
            if (strchr(stale[index], '/') != NULL || strchr(stale[index], '\\') != NULL) {
                continue;
            }
            SDL_PathInfo info;
            if (!have_now || !SDL_GetPathInfo(stale_path, &info) ||
                now - info.modify_time < (SDL_Time)SDL_SECONDS_TO_NS(600)) {
                printf("  left alone (not older than ten minutes, maybe a run still going): %s\n", stale[index]);
                continue;
            }
            uint32_t stale_removed = 0u;
            const bool stale_gone = remove_folder(stale_path, &stale_removed);
            printf("  an earlier run's folder %s: %s (%u files)\n", stale_gone ? "removed" : "partly removed",
                stale[index], stale_removed);
        }
        SDL_free(stale);
    }
    (void)snprintf(copy.from, sizeof(copy.from), "%s", BTBH_GPU_SMOKE_SHADER_DIR);
    const int to_length = snprintf(copy.to, sizeof(copy.to), "%s/btbh_height_fade_smoke_shaders_%s_%llx", parent, mode,
        (unsigned long long)SDL_GetPerformanceCounter());
    assert(to_length > 0 && (size_t)to_length < sizeof(copy.to));
    assert(SDL_CreateDirectory(copy.to));
    assert(SDL_EnumerateDirectory(copy.from, copy_shader_file, &copy));
    ShaderSet old;
    shader_set_in(&old, copy.to);
    SmokeWindow smoke = open_window(device);
    static Scene scene;
    const Setting *setting = &settings[0];
    Tower tower = tower_default();
    build(&scene, &smoke, setting, &tower);
    BTBHGPUSceneReport report;
    const bool old_drawn = render_with(&smoke, &old, &scene, &report) == BTBH_GPU_OK;
    uint8_t *old_plain = read_texture(smoke.window, smoke.target);
    const bool new_drawn = render_with(&smoke, &shaders, &scene, &report) == BTBH_GPU_OK;
    uint8_t *new_plain = read_texture(smoke.window, smoke.target);
    const uint32_t count = differing(old_plain, new_plain);
    tower.faded = true;
    build(&scene, &smoke, setting, &tower);
    BTBHGPUSceneReport faded_report;
    const BTBHGPUResult faded_result = render_with(&smoke, &old, &scene, &faded_report);
    tower.prepass = true;
    build(&scene, &smoke, setting, &tower);
    BTBHGPUSceneReport prepassed_report;
    const BTBHGPUResult prepassed_result = render_with(&smoke, &old, &scene, &prepassed_report);
    free(old_plain);
    free(new_plain);
    close_window(&smoke);
    static RefusedCount refused_count;
    refused_count_begin(device, &old, &refused_count);
    uint32_t removed = 0u;
    if (remove_folder(copy.to, &removed)) {
        printf("  the %u copies and their folder removed\n", removed);
    } else {
        printf("  %u of the %u copies removed; the rest left behind (above)\n", removed, copy.copied);
    }
    printf("  %u fade files left out; an unflagged frame from the copied folder against the full one: %u pixels "
        "differ\n", copy.skipped, count);
    assert(copy.failed == 0u && copy.copied > 50u);
    /* (Each file's SPIR-V or metallib, MSL and reflection: 48 on Vulkan, 16 more metallibs on the Mac.) */
    assert(copy.skipped >= 48u);
    assert(old_drawn && new_drawn && count == 0u);
    checks += 1;
    printf("  the faded tower: %s\n", faded_report.message);
    assert(faded_result == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(faded_report.message, "A faded batch's fragment shader, production_model_2d_shadows_fade.frag") !=
        NULL);
    assert(strstr(faded_report.message, "is missing (build the shaders from 0.31.0 or later)") != NULL);
    printf("  the prepassed faded tower: %s\n", prepassed_report.message);
    assert(prepassed_result == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(prepassed_report.message, "A faded batch's fragment shader, production_prepass_fade.frag") != NULL);
    checks += 1;
    refused_count_check(&refused_count);
}

/* ------------------------------------------------------------------------------------------------- runs */

/* Three faded towers of one material in a row (a run in the opaque pass and in the prepass) and an unfaded twin after
   them, each path; drawn as each alone would draw (the frame against renders of each tower in its place with the
   others hidden). */
static void check_runs(SmokeWindow *smoke) {
    puts("runs:");
    const Setting *setting = &settings[0];
    for (uint32_t path = 0u; path < 2u; ++path) {
        static Scene scene;
        Tower tower = tower_default();
        tower.faded = true;
        tower.prepass = path == 1u;
        build(&scene, smoke, setting, &tower);
        const BTBHGPUSceneGeometryBatch faded = scene.batches[scene.tower_batch];
        static const float stone[4] = { 0.85f, 0.85f, 0.8f, 1.0f };
        static const float xs[3] = { -3.0f, 3.0f, 6.0f };
        for (uint32_t index = 0u; index < 3u; ++index) {
            BTBHGPUSceneGeometryBatch batch = faded;
            const float custom[4] = { 0.0f, FADE_H + 0.5f * (float)index, 1.0f, 0.0f };
            batch.first_instance = add_instance(&scene, xs[index], 4.0f, -2.0f, 1.5f, 7.0f, 1.0f, stone, custom);
            if (index == 2u) {
                batch.flags2 &= (uint8_t)~(uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE;
            }
            add_batch(&scene, batch, 1u, 1u);
        }
        uint8_t *together = render(smoke, &scene, path == 1u ? "runs-prepass" : "runs");
        set_env("BTBH_GPU_SCENE_RUNS", "0");
        uint8_t *apart = render(smoke, &scene, path == 1u ? "runs-prepass-off" : "runs-off");
        set_env("BTBH_GPU_SCENE_RUNS", runs_verify ? "verify" : NULL);
        const uint32_t count = differing(together, apart);
        printf("  %s: four towers with runs against without (BTBH_GPU_SCENE_RUNS=0): %u pixels differ\n",
            path == 1u ? "prepass" : "_fade file", count);
        assert(count == 0u);
        checks += 1;
        free(together);
        free(apart);
    }
}

/* ------------------------------------------------------------------------------------------------- the cost log */

/* BTBH_HEIGHT_FADE_SMOKE_COST_LOG=1 (CTest's btbh_gpu_height_fade_smoke_cost_log): window frames through the canvas with
   BTBH_GPU_COST_LOG=1, stdout redirected to a file beside the smoke: two frames with the prepassed faded tower, two with
   the _fade file's, then two unfaded. Each faded frame's BTBH_GPU_COST line ends with fade_draws=1 (the tower's one
   draw), each unfaded frame's has none. */
static int check_cost_log(BTBHGPUDevice *device) {
    char canvas_paths[3][1100];
    static const char *const canvas_names[3] = {
        "production_canvas.vert", "production_canvas.frag", "production_canvas_textured.frag"
    };
    for (int index = 0; index < 3; ++index) {
        (void)snprintf(canvas_paths[index], sizeof(canvas_paths[index]), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR,
            canvas_names[index], SMOKE_SHADER_EXTENSION);
    }
    const char *directory = SDL_GetBasePath();
    char path[1200];
    (void)snprintf(path, sizeof(path), "%sbtbh_height_fade_smoke_cost_log.txt", directory != NULL ? directory : "");
    SmokeWindow smoke = open_window(device);
    static Scene scene;
    (void)fflush(stdout);
    const int saved = smoke_dup(smoke_fileno(stdout));
    assert(saved >= 0);
    FILE *file = freopen(path, "w", stdout);
    assert(file != NULL);
    for (uint32_t frame = 0u; frame < 6u; ++frame) {
        Tower tower = tower_default();
        tower.faded = frame < 4u;
        tower.prepass = frame < 2u;
        build(&scene, &smoke, &settings[0], &tower);
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        assert(btbh_gpu_window_scene_present_instances(smoke.window, shaders.paths[0], shaders.paths[1],
            shaders.paths[2], shaders.paths[3], shaders.paths[4], shaders.paths[5], shaders.paths[6], shaders.paths[7],
            shaders.paths[8], shaders.paths[9], shaders.paths[10], SMOKE_SHADER_FORMAT, SIZE, SIZE,
            scene.camera.view_projection, scene.camera.right, scene.camera.up, scene.camera.position, &scene.lighting,
            &scene.post, &scene.instances[0][0], scene.instance_count, scene.instance_count, scene.batches,
            scene.batch_count, 20u, 30u, 60u, 255u, &report) == BTBH_GPU_OK);
        /* The canvas submits the frame, and the cost log prints its line. */
        BTBHGPUCanvasPass pass;
        memset(&pass, 0, sizeof(pass));
        BTBHGPUCanvasReport canvas_report;
        memset(&canvas_report, 0, sizeof(canvas_report));
        assert(btbh_gpu_window_canvas_present(smoke.window, canvas_paths[0], canvas_paths[1], canvas_paths[2],
            SMOKE_SHADER_FORMAT, NULL, 0u, NULL, 0u, &pass, 1u, &canvas_report) == BTBH_GPU_OK);
    }
    (void)fflush(stdout);
    /* (POSIX dup2 returns the new descriptor, Windows' _dup2 0: both -1 on failure.) */
    assert(smoke_dup2(saved, smoke_fileno(stdout)) != -1);
    (void)smoke_close(saved);
    close_window(&smoke);
    FILE *log = fopen(path, "r");
    assert(log != NULL);
    char line[4096];
    uint32_t frames = 0u;
    uint32_t right = 0u;
    while (fgets(line, (int)sizeof(line), log) != NULL) {
        if (strncmp(line, "BTBH_GPU_COST gpu_ms=", 21) != 0) {
            continue;
        }
        const char *field = strstr(line, " fade_draws=");
        const bool faded_frame = frames < 4u;
        const bool expected = faded_frame
            ? field != NULL && strncmp(field, " fade_draws=1\n", 14) == 0
            : field == NULL;
        if (!expected) {
            fprintf(stderr, "cost log, frame %u: %s", frames, line);
        }
        right += expected ? 1u : 0u;
        frames += 1u;
    }
    (void)fclose(log);
    printf("cost log: %u frame lines, %u as expected (fade_draws=1 last on the 4 faded frames, none on the 2 others)\n",
        frames, right);
    if (frames != 6u || right != 6u) {
        return 1;
    }
    (void)remove(path);
    return 0;
}

static bool load_shader_paths(void) {
    shader_set_in(&shaders, BTBH_GPU_SMOKE_SHADER_DIR);
    for (int index = 0; index < 11; ++index) {
        FILE *file = fopen(shaders.paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", shaders.paths[index]);
            return false;
        }
        fclose(file);
    }
    return true;
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    runs_verify = smoke_runs_verify_requested();
    const char *cost_log = SDL_getenv("BTBH_HEIGHT_FADE_SMOKE_COST_LOG");
    const bool cost_log_mode = cost_log != NULL && cost_log[0] == '1';
    if (cost_log_mode) {
        set_env("BTBH_GPU_COST_LOG", "1");
    }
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
    if (cost_log_mode) {
        const int result = check_cost_log(device);
        btbh_gpu_device_destroy(device);
        puts(result == 0
            ? "btbh_gpu_height_fade_smoke (cost log): passed"
            : "btbh_gpu_height_fade_smoke (cost log): FAILED");
        return result;
    }
    SmokeWindow smoke = open_window(device);
    check_shape(&smoke);
    check_switches(&smoke);
    check_special(&smoke);
    check_refusals(&smoke);
    check_runs(&smoke);
    smoke_check_runs_verify(smoke.window, "btbh_gpu_height_fade_smoke", runs_verify);
    close_window(&smoke);
    check_settings(device);
    check_controls(device);
    check_temporal(device);
    check_pattern(device);
    check_pattern_taau(device);
    check_pattern_files(device);
    check_pattern_prewarm(device);
    check_jitter(device);
    check_views(device);
    check_prewarm(device);
    check_missing(device);
    btbh_gpu_device_destroy(device);
    printf("btbh_gpu_height_fade_smoke: %d checks passed\n", checks);
    return 0;
}
