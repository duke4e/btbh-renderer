/* 0.27.1: the soft fade on the fast unlit shader (BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE), rendered and read back (hidden
 * windows, a debug device); since 0.45.0 (RFC 0037) on the scene files' _soft twins too.
 *
 * A card (a quad billboard facing the camera) stands through a floor, seen from above. Each blend and the fog keep a
 * fragment's light linear in its fade, so per pixel the fade shows as f_got = (L_flagged - L_floor) / (L_card - L_floor)
 * in linear light, from three pictures: the floor alone, the card unflagged and the card flagged. The CPU's f is
 * saturate((s - d) / x), d and s the distances along the pixel's ray to the card's plane and to the floor.
 * - Each blend (premultiplied, additive with and without transparency, straight alpha, multiplied; straight alpha,
 *   additive and premultiplied again at half alpha): f_got against the CPU's within 0.03 over the fading pixels; every
 *   pixel the fade leaves whole (s - d past x) and every pixel off the card the same to the byte as unflagged.
 * - The other vertex kinds' soft pipelines: a quad standing in the plane z 0, lifted 0.3 (a flat heightfield) and
 *   skinned (Tests/Fixtures/skinned-quad.gltf at its clip's end, its joint raised), against the CPU's fade over that
 *   plane: only the right vertex shader puts the card there.
 * - The lit particle's curve: a LIT_PARTICLE card with the same fade gives the same share within 0.03 over the fading
 *   pixels, on a flat world and on one bent by world_curvature (where SOFT_PARTICLE's, from the flat position, drifts).
 * - Where the bit does nothing, to the byte as without it: x 0; a lit batch, a SOFT_PARTICLE one and an opaque one with
 *   the bit. Under additive cascades with KEEP_HBAO (the fast unlit shader) it fades.
 * - RFC 0037 (0.45.0), the scene files' six _soft twins: a REFRACT card (a refraction that bends nothing, tinted; its
 *   fade in surface_parameters1.w) without the cascades and under non-additive ones, with no shadow, the sun's and the
 *   sun's with an omni; a KEEP_CASCADES_LOOK card under additive cascades with KEEP_HBAO (each blend, each shadow) and
 *   a card under non-additive cascades: each within 0.04 of the CPU's share, whole and off-card pixels to the byte as
 *   unflagged. In a frame with the cel look's shading (the _cel twins) the same pictures as without it, an unflagged
 *   card of the same kind drawn beside each. Prewarmed after the unflagged scene's frame, the flagged one's make
 *   nothing; with the bit and a distance of 0 or -2 neither takes a twin (a fresh window's flagged frame makes nothing
 *   after the unflagged one's, the same bytes). Without the twins' files the flagged REFRACT card fails the render and
 *   the prewarm naming its file; the KEEP_CASCADES_LOOK card draws as unflagged, to the byte, making nothing more,
 *   counted in the report's soft_fade_fallback_count (its prewarm too); with one twin missing, the frames whose twin is
 *   there still fade (the distance pass counted per file).
 * - Fog (the composite's, at the floor's depth): the fade as without it. IN_VOLUMES with analytic volumes set (window
 *   frames): the fade before the media. BEFORE_VOLUMES: the fade in that pass.
 * - Two views (present_views), each with its own camera: each half's card fades by its own view's distances.
 * - FSR 3 and the phone TAAU over 8 still frames (window frames): the fade in the band within 0.08 of the CPU's (0.15
 *   under FSR 3, whose RCAS sharpens the ramp's ends), and the frames elsewhere within 2 levels of unflagged.
 * - Prewarm: a fresh target, and a fresh window under FSR 3, prewarmed with the flagged scenes, then draw them making no
 *   pipeline or shader (the soft fade's pipelines and the distance pass's).
 * - A shader directory without production_model_unlit_soft*.frag: the flagged card draws as unflagged, to the byte, the
 *   present succeeds with SDL's error left as the host set it, and its frames make nothing the unflagged card's didn't
 *   (no soft pipeline, no distance pass's), into a target and in the window's frames with volumes and IN_VOLUMES; with
 *   the plain file alone missing, a fresh runtime's first flagged render makes nothing more either. The copied folder
 *   is the run's own (its runs mode and a tick in its name) and is removed, with an earlier crashed run's of the mode.
 * - Runs: two flagged cards in one batch run (each fading on its own) and an unflagged one of the same material after
 *   them, as fast unlit cards and as KEEP_CASCADES_LOOK cards under KEEP_HBAO (a _soft twin's run); started with
 *   BTBH_GPU_SCENE_RUNS=verify (CTest's btbh_gpu_scene_soft_fade_smoke_runs_verify) every continued draw is checked.
 * - 0.39.0's depth debug switches (BTBH_GPU_DEBUG_DEPTH_SPLIT, BTBH_GPU_DEBUG_DEPTH_NO_CYCLE, set and unset by the
 *   smoke): v2's x-ray icon (a see-through card at LESS_EQUAL, then its instances again at GREATER) and a set of every
 *   direction, into a target, in window frames, in two views and under FSR 3. With each switch, both and neither, the
 *   same bytes; the splits the window counts are the expected ones (1 for the icon, 2 for the set, 0 without SPLIT).
 * - BTBH_SOFT_FADE_DUMP=<dir> writes the pictures.
 * - BTBH_SMOKE_BENCH=soft (the bench alone; =1 after the checks): what the twins cost a flagged batch at 1920x1080,
 *   eight screen-filling fading layers, KEEP_CASCADES_LOOK under KEEP_HBAO and REFRACT, unflagged against flagged.
 *
 * It needs a GPU and the production shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_present.h"
#include "btbh_gpu_internal.h"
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

#define SMOKE_SKIP 77
#define SIZE 128u
#define TEXELS (SIZE * SIZE)
#define VIEWS_WIDTH 256u
#define FLOATS 24u
#define MAX_BATCHES 12u
#define MAX_INSTANCES 8u
#define FADE 0.5f
#define FRAMES 8u

#if defined(__APPLE__)
#define SMOKE_SHADER_EXTENSION ".metallib"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_METALLIB
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_SHADER_EXTENSION ".spv"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_SPIRV
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

#if !defined(BTBH_GPU_SCENE_HAS_SOFT_FADE)
#error "BTBH_GPU_SCENE_HAS_SOFT_FADE is defined with BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE (0.27.1)"
#endif
_Static_assert(sizeof(((BTBHGPUSceneReport *)0)->soft_fade_fallback_count) == 1u, "the report's fallback count");
#if !defined(BTBH_GPU_SCENE_HAS_SCENE_SOFT_FADE)
#error "BTBH_GPU_SCENE_HAS_SCENE_SOFT_FADE is defined with the scene files' _soft twins (RFC 0037, 0.45.0)"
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

static void shader_set_in(ShaderSet *set, const char *directory) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(set->paths[index], sizeof(set->paths[index]), "%s/%s%s", directory, shader_names[index],
            SMOKE_SHADER_EXTENSION);
    }
}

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

/* A 4x4 inverse (column-major), by Gauss-Jordan in double. */
static void invert4(const float m[16], double out[16]) {
    double a[4][8];
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            a[row][column] = m[column * 4 + row];
            a[row][column + 4] = row == column ? 1.0 : 0.0;
        }
    }
    for (int pivot = 0; pivot < 4; ++pivot) {
        int best = pivot;
        for (int row = pivot + 1; row < 4; ++row) {
            if (fabs(a[row][pivot]) > fabs(a[best][pivot])) {
                best = row;
            }
        }
        for (int column = 0; column < 8; ++column) {
            const double t = a[pivot][column];
            a[pivot][column] = a[best][column];
            a[best][column] = t;
        }
        const double scale = 1.0 / a[pivot][pivot];
        for (int column = 0; column < 8; ++column) {
            a[pivot][column] *= scale;
        }
        for (int row = 0; row < 4; ++row) {
            if (row != pivot) {
                const double factor = a[row][pivot];
                for (int column = 0; column < 8; ++column) {
                    a[row][column] -= factor * a[pivot][column];
                }
            }
        }
    }
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            out[column * 4 + row] = a[row][column + 4];
        }
    }
}

typedef struct SmokeCamera {
    float view_projection[16];
    float right[3];
    float up[3];
    float position[3];
} SmokeCamera;

/* Column-major, right-handed, depth 0..1, a perspective of fov_y and `aspect` (width / height). */
static SmokeCamera look_at(const float eye[3], const float centre[3], float fov_y, float aspect) {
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

/* The ray through a pixel's centre of a width x height picture: its direction, unit. */
static void pixel_ray(const SmokeCamera *camera, int px, int py, uint32_t width, uint32_t height, float direction[3]) {
    double inverse[16];
    invert4(camera->view_projection, inverse);
    const double ndc[2] = {
        ((double)px + 0.5) / (double)width * 2.0 - 1.0,
        1.0 - ((double)py + 0.5) / (double)height * 2.0,
    };
    double points[2][3];
    for (int which = 0; which < 2; ++which) {
        const double clip[4] = { ndc[0], ndc[1], which == 0 ? 0.0 : 1.0, 1.0 };
        double world[4] = { 0.0, 0.0, 0.0, 0.0 };
        for (int row = 0; row < 4; ++row) {
            for (int k = 0; k < 4; ++k) {
                world[row] += inverse[k * 4 + row] * clip[k];
            }
        }
        for (int axis = 0; axis < 3; ++axis) {
            points[which][axis] = world[axis] / world[3];
        }
    }
    for (int axis = 0; axis < 3; ++axis) {
        direction[axis] = (float)(points[1][axis] - points[0][axis]);
    }
    normalize3(direction);
}

/* Where a ray from the camera meets the plane through `point` with normal `normal`: its distance (3e38 when it doesn't,
   ahead) and the point. */
static float ray_on_plane(const SmokeCamera *camera, const float direction[3], const float point[3],
    const float normal[3], float hit[3]) {
    const float denominator = dot3(direction, normal);
    if (fabsf(denominator) < 1.0e-6f) {
        return 3.0e38f;
    }
    const float offset[3] = {
        point[0] - camera->position[0], point[1] - camera->position[1], point[2] - camera->position[2],
    };
    const float t = dot3(offset, normal) / denominator;
    if (t <= 0.0f) {
        return 3.0e38f;
    }
    for (int axis = 0; axis < 3; ++axis) {
        hit[axis] = camera->position[axis] + direction[axis] * t;
    }
    return t;
}

/* production_post.frag.hlsl's dither, at a pixel of a picture `height` high. */
static float post_dither(int px, int py, uint32_t height) {
    const float x = (float)px + 0.5f;
    const float y = (float)height - ((float)py + 0.5f);
    float d = x * 0.06711056f + y * 0.00583715f;
    d -= floorf(d);
    float n = 52.9829189f * d;
    n -= floorf(n);
    return (n - 0.5f) / 255.0f;
}

/* The linear light an 8-bit level stands for (the post's tone map is the identity: Reinhard with white 1, exposure,
   contrast and saturation 1, then sRGB and the dither). */
static float level_linear(int level, int px, int py, uint32_t height) {
    float s = (float)level / 255.0f - post_dither(px, py, height);
    s = s > 0.0f ? s : 0.0f;
    return powf((s + 0.055f) / 1.055f, 2.4f);
}

/* ------------------------------------------------------------------------------------------------- GPU helpers */

static BTBHGPUTexture *texture_from(BTBHGPUWindow *window, const uint8_t *pixels, uint32_t width, uint32_t height) {
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, width, height, 1u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    if (texture == NULL) {
        fprintf(stderr, "texture: %s\n", report.message);
    }
    assert(texture != NULL);
    return texture;
}

/* The texture's bytes, RGBA (4 a texel), read back through SDL_GPU. */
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

static void dump(const char *name, const uint8_t *pixels, uint32_t width, uint32_t height) {
    const char *directory = SDL_getenv("BTBH_SOFT_FADE_DUMP");
    if (directory == NULL || directory[0] == '\0') {
        return;
    }
    char path[1200];
    (void)snprintf(path, sizeof(path), "%s/soft-%s.png", directory, name);
    assert(btbh_gpu_write_png_rgba8(path, width, height, pixels) == BTBH_GPU_OK);
}

static BTBHGPUCreationStats creation_stats(void) {
    BTBHGPUCreationStats stats;
    btbh_gpu_creation_stats(&stats);
    return stats;
}

/* ------------------------------------------------------------------------------------------------- meshes */

/* A grid of GRID x GRID quads over local x and y in -1..1 facing +z, tangent +x; or, `ground`, over x and z at y = 0
   facing up (fine enough that world_curvature bends it as a surface). */
#define GRID 32u
static BTBHGPUCustomMesh *quad_mesh(BTBHGPUWindow *window, bool ground) {
    const uint32_t side = ground ? GRID + 1u : 2u;
    const uint32_t vertex_count = side * side;
    const uint32_t index_count = (side - 1u) * (side - 1u) * 6u;
    float *vertices = calloc((size_t)vertex_count * FLOATS, sizeof(float));
    uint32_t *indices = calloc(index_count, sizeof(uint32_t));
    assert(vertices != NULL && indices != NULL);
    for (uint32_t row = 0u; row < side; ++row) {
        for (uint32_t column = 0u; column < side; ++column) {
            /* (a, b) from (-1, 1) at the first vertex to (1, -1) at the last. */
            const float a = -1.0f + 2.0f * (float)column / (float)(side - 1u);
            const float b = 1.0f - 2.0f * (float)row / (float)(side - 1u);
            float *vertex = &vertices[((size_t)row * side + column) * FLOATS];
            if (ground) {
                vertex[0] = a;
                vertex[2] = -b;
                vertex[4] = 1.0f;
            } else {
                vertex[0] = a;
                vertex[1] = b;
                vertex[5] = 1.0f;
            }
            vertex[6] = 0.5f * a + 0.5f;
            vertex[7] = 0.5f - 0.5f * b;
            vertex[8] = 1.0f;
            vertex[11] = 1.0f;
            vertex[12] = 1.0f;
            vertex[13] = 1.0f;
            vertex[14] = 1.0f;
            vertex[15] = 1.0f;
            vertex[20] = 1.0f;
        }
    }
    /* Clockwise seen from the side it faces (the pipelines' front face). */
    uint32_t cursor = 0u;
    for (uint32_t row = 0u; row + 1u < side; ++row) {
        for (uint32_t column = 0u; column + 1u < side; ++column) {
            const uint32_t v0 = row * side + column;
            const uint32_t v1 = v0 + 1u;
            const uint32_t v2 = v0 + side + 1u;
            const uint32_t v3 = v0 + side;
            const uint32_t quad[6] = { v0, v1, v2, v0, v2, v3 };
            memcpy(&indices[cursor], quad, sizeof(quad));
            cursor += 6u;
        }
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create(window, vertices,
        vertex_count * FLOATS * (uint32_t)sizeof(float), vertex_count, indices, index_count, &report);
    free(vertices);
    free(indices);
    if (mesh == NULL) {
        fprintf(stderr, "mesh: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
}

/* ------------------------------------------------------------------------------------------------- windows */

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    uint32_t width;
    uint32_t height;
    BTBHGPUTexture *target;      /* SIZE x SIZE, for renders into a target */
    BTBHGPUTexture *frame;       /* the window's size, for its frames' copies */
    BTBHGPUTexture *white;       /* a flat white normal (the lit particle's normal_texture) */
    BTBHGPUCustomMesh *quad;
    BTBHGPUCustomMesh *ground;
} SmokeWindow;

static SmokeWindow open_window(BTBHGPUDevice *device, uint32_t width, uint32_t height) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    smoke.width = width;
    smoke.height = height;
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH soft fade smoke",
        .width = (int)width,
        .height = (int)height,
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
    smoke.frame = btbh_gpu_window_render_target_create(smoke.window, width, height, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    assert(smoke.frame != NULL);
    uint8_t flat[4 * 4 * 4];
    for (uint32_t index = 0u; index < 16u; ++index) {
        flat[index * 4u + 0u] = 128u;
        flat[index * 4u + 1u] = 128u;
        flat[index * 4u + 2u] = 255u;
        flat[index * 4u + 3u] = 255u;
    }
    smoke.white = texture_from(smoke.window, flat, 4u, 4u);
    smoke.quad = quad_mesh(smoke.window, false);
    smoke.ground = quad_mesh(smoke.window, true);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_custom_mesh_destroy(smoke->quad);
    btbh_gpu_custom_mesh_destroy(smoke->ground);
    btbh_gpu_texture_destroy(smoke->white);
    btbh_gpu_texture_destroy(smoke->target);
    btbh_gpu_texture_destroy(smoke->frame);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

/* ------------------------------------------------------------------------------------------------- scenes */

/* What stands on the floor. */
typedef enum Card {
    CARD_NONE = 0,        /* the floor alone */
    CARD_PLAIN = 1,       /* the card, unflagged */
    CARD_FLAGGED = 2,     /* the card with the bit */
    CARD_LIT = 3,         /* a LIT_PARTICLE card, no fade */
    CARD_LIT_FADE = 4,    /* a LIT_PARTICLE card with its fade */
    CARD_SOFT_PARTICLE = 5 /* an unlit SOFT_PARTICLE card with its fade (the full scene shader) */
} Card;

typedef struct Scene {
    const char *name;
    SmokeCamera camera;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
    float instances[MAX_INSTANCES][FLOATS];
    uint32_t instance_count;
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    uint32_t batch_count;
} Scene;

typedef struct Setup {
    BTBHGPUSceneBlendMode blend;
    uint8_t transparency;
    float floor_level;   /* the floor's colour, 0..1 */
    float card_level;    /* the card's */
    float fade;          /* surface_parameters0.x */
    bool fog;
    float curvature;     /* post->world_curvature x, round the origin */
    uint32_t cascades;   /* 0 none, 1 additive with KEEP_HBAO, 2 not additive */
    bool keep_look;      /* the card's KEEP_CASCADES_LOOK (RFC 0037: under KEEP_HBAO the scene shader draws it) */
    bool refract;        /* the card a REFRACT surface (RFC 0037), its fade in surface_parameters1.w */
    uint32_t shadows;    /* 0 none, 1 the sun's (the _2d_shadows files), 2 the sun's and an omni (the plain files) */
    bool in_volumes;
    bool before_volumes;
    uint8_t upscale;     /* BTBH_GPU_SCENE_UPSCALE_* */
    float alpha;         /* the card's albedo alpha (0: 1) */
    int shape;           /* SHAPE_*: a billboard, or a flat quad lifted or skinned */
} Setup;

/* The card's shape: a billboard (the custom quad facing the camera), or a quad standing in the plane z 0 facing +z:
   lifted 0.3 by a flat heightfield (production_model_lift.vert), or skinned (Tests/Fixtures/skinned-quad.gltf at the
   end of its clip, its joint raised 0.5: production_animated_model.vert). Each stands where only its own vertex shader
   puts it (production_model.vert would draw it 0.3 or 1 lower). */
enum {
    SHAPE_BILLBOARD = 0,
    SHAPE_LIFTED = 1,
    SHAPE_SKINNED = 2
};

/* The lifted and skinned shapes' assets (check_shapes's window's). */
static struct {
    BTBHGPUTexture *field;
    BTBHGPUSceneHeightLift lift;
    BTBHGPUModel *skinned;
    BTBHGPUAnimationLibrary *animation;
} shape_assets;

/* What the CPU's fade takes the card for: false, a billboard (half size 1, facing the camera); true, a quad in the plane
   z 0 over x within 1 of its centre and y from card_flat_y[0] to [1]. */
static bool card_flat;
static float card_flat_y[2];

static Setup setup_default(void) {
    Setup setup;
    memset(&setup, 0, sizeof(setup));
    setup.blend = BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA;
    setup.transparency = 1u;
    setup.floor_level = 0.2f;
    setup.card_level = 0.6f;
    setup.fade = FADE;
    setup.upscale = (uint8_t)BTBH_GPU_SCENE_UPSCALE_LINEAR;
    return setup;
}

static const float white4[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
static const float default_eye[3] = { 0.0f, 1.2f, 5.0f };

static uint8_t level_byte(float level) {
    return (uint8_t)(level * 255.0f + 0.5f);
}

static uint32_t add_instance(Scene *scene, float x, float y, float z, float scale) {
    assert(scene->instance_count < MAX_INSTANCES);
    const uint32_t index = scene->instance_count++;
    float *out = scene->instances[index];
    memset(out, 0, FLOATS * sizeof(float));
    out[0] = scale;
    out[5] = scale;
    out[10] = scale;
    out[12] = x;
    out[13] = y;
    out[14] = z;
    out[15] = 1.0f;
    memcpy(&out[16], white4, sizeof(white4));
    return index;
}

static BTBHGPUSceneGeometryBatch base_batch(void) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.material_slot = -1;
    batch.instance_count = 1u;
    batch.albedo_alpha = 255u;
    batch.uv_scale_x = 1.0f;
    batch.uv_scale_y = 1.0f;
    batch.normal_scale = 1.0f;
    batch.roughness = 0.6f;
    batch.occlusion = 1.0f;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_BACK;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    return batch;
}

/* The card as `card` draws it, at (x, 0, 0), scale 1. */
static BTBHGPUSceneGeometryBatch card_batch(const SmokeWindow *smoke, const Setup *setup, Card card) {
    BTBHGPUSceneGeometryBatch batch = base_batch();
    batch.custom_mesh = smoke->quad;
    batch.billboard_mode = BTBH_GPU_SCENE_BILLBOARD_FRONT;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
    const uint8_t level = level_byte(setup->card_level);
    batch.albedo_red = level;
    batch.albedo_green = level;
    batch.albedo_blue = level;
    if (card == CARD_LIT || card == CARD_LIT_FADE) {
        /* Lit by the ambient alone (0.5 x white albedo 2 x card_level ... see scene_begin): straight alpha. */
        batch.surface_variant = BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE;
        batch.transparency_enabled = 1u;
        batch.blend_mode = BTBH_GPU_SCENE_BLEND_ALPHA;
        batch.albedo_red = batch.albedo_green = batch.albedo_blue = 255u;
        batch.normal_texture = smoke->white;
        batch.normal_scale = 0.0f;
        batch.surface_parameters0[0] = card == CARD_LIT_FADE ? setup->fade : 0.0f;
        return batch;
    }
    if (setup->refract) {
        /* RFC 0037: a refraction that bends nothing (strength 0, no normal push, no lines, no dispersion), tinted by
           its colour: the scene behind it times card_level, straight alpha 1. Its fade in surface_parameters1.w with
           the bit (0 without it, as before). */
        batch.surface_variant = BTBH_GPU_SCENE_SURFACE_REFRACT;
        batch.transparency_enabled = 1u;
        batch.blend_mode = BTBH_GPU_SCENE_BLEND_ALPHA;
        if (card == CARD_FLAGGED) {
            batch.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE;
            batch.surface_parameters1[3] = setup->fade;
        }
        return batch;
    }
    batch.unlit_enabled = 1u;
    batch.transparency_enabled = setup->transparency;
    batch.blend_mode = setup->blend;
    if (card == CARD_SOFT_PARTICLE) {
        batch.surface_variant = BTBH_GPU_SCENE_SURFACE_SOFT_PARTICLE;
        batch.blend_mode = BTBH_GPU_SCENE_BLEND_ALPHA;
        batch.transparency_enabled = 1u;
    }
    batch.surface_parameters0[0] = setup->fade;
    if (card == CARD_FLAGGED) {
        batch.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE;
    }
    if (setup->in_volumes) {
        batch.flags2 = (uint8_t)(batch.flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES);
    }
    if (setup->before_volumes) {
        batch.flags2 = (uint8_t)(batch.flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES);
    }
    if (setup->keep_look) {
        batch.flags2 = (uint8_t)(batch.flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK);
    }
    if (setup->alpha > 0.0f) {
        batch.albedo_alpha = level_byte(setup->alpha);
    }
    if (setup->shape == SHAPE_LIFTED) {
        /* (A lifted batch is no billboard and casts no shadow.) */
        batch.billboard_mode = BTBH_GPU_SCENE_BILLBOARD_DISABLED;
        batch.height_lift = &shape_assets.lift;
        batch.flags = (uint8_t)BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
    } else if (setup->shape == SHAPE_SKINNED) {
        batch.billboard_mode = BTBH_GPU_SCENE_BILLBOARD_DISABLED;
        batch.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
        batch.custom_mesh = NULL;
        batch.model = shape_assets.skinned;
        batch.animation_library = shape_assets.animation;
        batch.animation_index = 0u;
        /* (The clip "bob" ends with the joint at +0.5: away from the rest pose, which skinning would leave alone.) */
        batch.animation_time = 1.0f;
    }
    return batch;
}

/* RFC 0037: the sun's shadow (its map from above, orthographic, over the scene; no sun light: the floor and the card
   are unlit) and with `omni` an omni shadow above the card too (the spot's, its six faces): the frame then draws the
   files with those shadows (_2d_shadows, or the plain ones), which change no pixel of this scene. */
static void scene_shadows(BTBHGPUSceneLighting *lighting, bool omni) {
    const float sun[3] = { 4.0f, 9.0f, 3.0f };
    float forward[3] = { -sun[0], -sun[1], -sun[2] };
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
        -dot3(sun, side), -dot3(sun, up), dot3(sun, forward), 1.0f,
    };
    const float rcp = 1.0f / 9.0f;
    const float range = 1.0f / (1.0f - 30.0f);
    const float orthographic[16] = {
        rcp, 0.0f, 0.0f, 0.0f,
        0.0f, rcp, 0.0f, 0.0f,
        0.0f, 0.0f, range, 0.0f,
        0.0f, 0.0f, range, 1.0f,
    };
    multiply(orthographic, view, lighting->directional_shadow_view_projection);
    lighting->directional_x = forward[0];
    lighting->directional_y = forward[1];
    lighting->directional_z = forward[2];
    lighting->directional_shadow_enabled = 1u;
    lighting->directional_shadow_softness = 1.0f;
    lighting->directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_SOFT;
    if (!omni) {
        return;
    }
    const float eye[3] = { 0.0f, 2.6f, 0.5f };
    lighting->spot_position_x = eye[0];
    lighting->spot_position_y = eye[1];
    lighting->spot_position_z = eye[2];
    lighting->spot_range = 7.0f;
    lighting->spot_direction_y = -1.0f;
    lighting->spot_inner_cutoff = 0.2f;
    lighting->spot_outer_cutoff = -1.0f;
    lighting->spot_shadow_enabled = 1u;
    lighting->spot_shadow_is_omni = 1u;
    lighting->spot_shadow_near = 0.1f;
    lighting->spot_shadow_softness = 1.0f;
    static const float faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 },
    };
    for (uint32_t face = 0u; face < 6u; ++face) {
        float target[3] = { eye[0] + faces[face][0], eye[1] + faces[face][1], eye[2] + faces[face][2] };
        if (face == 2u || face == 3u) {
            target[0] += 0.001f;
            target[2] += 0.001f;
        }
        const SmokeCamera face_camera = look_at(eye, target, 1.5707964f, 1.0f);
        memcpy(lighting->omni_shadow_view_projection[face], face_camera.view_projection,
            sizeof(face_camera.view_projection));
    }
}

/* A camera at `eye` looking at the origin; ambient light alone (white, 0.5); the post's tone map the identity; the floor
   (unlit, opaque, setup->floor_level) at y -0.6; the card at (card_x, 0, 0) unless CARD_NONE. */
static void build_scene(const SmokeWindow *smoke, const Setup *setup, Card card, const float eye[3], float aspect,
    float card_x, Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    scene->name = "scene";
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    scene->camera = look_at(eye, centre, 0.9f, aspect);
    scene->lighting.ambient_red = 1.0f;
    scene->lighting.ambient_green = 1.0f;
    scene->lighting.ambient_blue = 1.0f;
    scene->lighting.ambient_energy = 0.5f;
    scene->lighting.spot_range = 8.0f;
    scene->lighting.spot_falloff = 1.0f;
    scene->lighting.spot_inner_cutoff = 1.0f;
    BTBHGPUScenePost *post = &scene->post;
    post->tonemap_white = 1.0f;
    post->exposure = 1.0f;
    post->contrast = 1.0f;
    post->saturation = 1.0f;
    post->blur_curve = 1.0f;
    post->tonemap_mode = BTBH_GPU_SCENE_TONEMAP_REINHARD;
    post->upscale_mode = setup->upscale;
    if (setup->upscale == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3) {
        post->temporal_camera_near = 0.1f;
        post->temporal_camera_far = 60.0f;
        post->temporal_vertical_fov = 0.9f;
        post->temporal_frame_seconds = 1.0f / 60.0f;
        post->temporal_meters_per_unit = 1.0f;
        post->temporal_reactive_scale = 1.0f;
    }
    if (setup->fog) {
        post->fog_enabled = 1u;
        post->fog_color[0] = 0.5f;
        post->fog_color[1] = 0.55f;
        post->fog_color[2] = 0.6f;
        post->fog_density = 0.12f;
        post->fog_start_distance = 1.0f;
        post->fog_maximum_opacity = 0.8f;
    }
    post->world_curvature[0] = setup->curvature;
    if (setup->shadows != 0u) {
        scene_shadows(&scene->lighting, setup->shadows == 2u);
    }
    if (setup->cascades != 0u) {
        /* (The lit particle smoke's cascades: tier Low, invalidated, no hero emitter.) */
        BTBHGPUSceneRadianceCascades *rc = &post->radiance_cascades;
        rc->tier = BTBH_GPU_SCENE_RC_LOW;
        rc->auto_frame_budget_milliseconds = 16.0f;
        rc->indirect_intensity = 1.0f;
        rc->hero_omni_emitter_index = -1;
        rc->invalidate = 1u;
        rc->additive = setup->cascades == 1u ? 1u : 0u;
        if (setup->cascades == 1u) {
            post->flags = (uint8_t)BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO;
            post->ssao_enabled = 2u;
            post->ssao_radius = 0.6f;
            post->ssao_intensity = 1.0f;
            post->ssao_power = 1.5f;
        }
    }
    BTBHGPUSceneGeometryBatch floor = base_batch();
    floor.custom_mesh = smoke->ground;
    floor.unlit_enabled = 1u;
    const uint8_t floor_byte = level_byte(setup->floor_level);
    floor.albedo_red = floor.albedo_green = floor.albedo_blue = floor_byte;
    floor.first_instance = add_instance(scene, 0.0f, -0.6f, 0.0f, 8.0f);
    scene->batches[scene->batch_count++] = floor;
    if (card != CARD_NONE) {
        BTBHGPUSceneGeometryBatch batch = card_batch(smoke, setup, card);
        /* (The skinned quad spans x -0.5 to 0.5 and y 0.5 to 1.5 at the clip's end: doubled and lowered, the same x and
           y -0.9 to 1.1. The lifted quad is lowered by the lift's 0.3: y -1 to 1, as the billboard.) */
        batch.first_instance = setup->shape == SHAPE_SKINNED
            ? add_instance(scene, card_x, -1.9f, 0.0f, 2.0f)
            : add_instance(scene, card_x, setup->shape == SHAPE_LIFTED ? -0.3f : 0.0f, 0.0f, 1.0f);
        scene->batches[scene->batch_count++] = batch;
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
        scene->batches, NULL, NULL, scene->batch_count,
        0u, 0u, 0u, 255u, report);
}

static uint8_t *render(SmokeWindow *smoke, const Scene *scene, const char *name) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = render_with(smoke, &shaders, scene, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "%s: %s\n", name, report.message);
    }
    assert(result == BTBH_GPU_OK);
    uint8_t *pixels = read_texture(smoke->window, smoke->target);
    dump(name, pixels, SIZE, SIZE);
    return pixels;
}

/* Presents the scene as the window's frame (scene_count frames, the last one copied out) and reads it back. */
static uint8_t *present(SmokeWindow *smoke, const Scene *scene, uint32_t frames, const char *name,
    uint8_t expected_upscale) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    for (uint32_t frame = 0u; frame < frames; ++frame) {
        memset(&report, 0, sizeof(report));
        const BTBHGPUResult result = smoke_present_instances(smoke->window,
            shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3],
            shaders.paths[4], shaders.paths[5], shaders.paths[6], shaders.paths[7],
            shaders.paths[8], shaders.paths[9], shaders.paths[10],
            SMOKE_SHADER_FORMAT, smoke->width, smoke->height,
            scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
            &scene->lighting, &scene->post, &scene->instances[0][0], scene->instance_count, scene->instance_count,
            scene->batches, scene->batch_count, 0u, 0u, 0u, 255u, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "%s (present): %s\n", name, report.message);
        }
        assert(result == BTBH_GPU_OK);
        BTBHGPUTextureReport copied;
        memset(&copied, 0, sizeof(copied));
        assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
    }
    if (expected_upscale != 0xffu && report.upscale_mode != expected_upscale) {
        fprintf(stderr, "%s: upscale mode %u, not %u\n", name, (unsigned)report.upscale_mode,
            (unsigned)expected_upscale);
        assert(report.upscale_mode == expected_upscale);
    }
    uint8_t *pixels = read_texture(smoke->window, smoke->frame);
    dump(name, pixels, smoke->width, smoke->height);
    return pixels;
}

/* ------------------------------------------------------------------------------------------------- the CPU's fade */

/* At pixel (px, py) of a width x height picture of `camera`: whether the ray meets the card (centred at card_x, facing
   the camera, its half size 1, `inset` inside its edge) in front of the floor, and if so the CPU's fade there, and s - d. */
static bool cpu_fade(const SmokeCamera *camera, int px, int py, uint32_t width, uint32_t height, float card_x,
    float inset, float fade, float *f, float *gap) {
    float direction[3];
    pixel_ray(camera, px, py, width, height, direction);
    float plane_normal[3];
    cross3(camera->right, camera->up, plane_normal);
    normalize3(plane_normal);
    if (card_flat) {
        plane_normal[0] = 0.0f;
        plane_normal[1] = 0.0f;
        plane_normal[2] = 1.0f;
    }
    const float origin[3] = { card_x, 0.0f, 0.0f };
    float hit[3];
    const float d = ray_on_plane(camera, direction, origin, plane_normal, hit);
    if (d > 1.0e30f) {
        return false;
    }
    if (card_flat) {
        if (fabsf(hit[0] - card_x) > 1.0f - inset || hit[1] < card_flat_y[0] + inset || hit[1] > card_flat_y[1] - inset) {
            return false;
        }
    } else {
        const float local[3] = { hit[0] - card_x, hit[1], hit[2] };
        const float local_x = dot3(local, camera->right);
        const float local_y = dot3(local, camera->up);
        if (fabsf(local_x) > 1.0f - inset || fabsf(local_y) > 1.0f - inset) {
            return false;
        }
    }
    const float floor_point[3] = { 0.0f, -0.6f, 0.0f };
    const float floor_normal[3] = { 0.0f, 1.0f, 0.0f };
    float floor_hit[3];
    const float s = ray_on_plane(camera, direction, floor_point, floor_normal, floor_hit);
    *gap = s - d;
    float value = (s - d) / fade;
    value = value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
    *f = value;
    return true;
}

/* The share a pixel shows of the card over the floor: (flagged - floor) / (card - floor) in linear light (the red
   channel), or -1 where the card and the floor are too close to tell. */
static float measured_share(const uint8_t *floor, const uint8_t *card, const uint8_t *flagged, int px, int py,
    uint32_t width, uint32_t height) {
    const size_t at = ((size_t)py * width + (size_t)px) * 4u;
    const float l_floor = level_linear(floor[at], px, py, height);
    const float l_card = level_linear(card[at], px, py, height);
    const float l_flagged = level_linear(flagged[at], px, py, height);
    if (fabsf(l_card - l_floor) < 0.15f) {
        return -1.0f;
    }
    return (l_flagged - l_floor) / (l_card - l_floor);
}

typedef struct FadeResult {
    uint32_t fading;       /* pixels compared in the band */
    float worst;           /* the largest |f_got - f| there */
    uint32_t whole;        /* pixels the fade leaves whole (s - d past x + 0.05) */
    uint32_t whole_differ; /* of those, how many differ from unflagged */
    uint32_t off_differ;   /* pixels off the card (and its edge) that differ from unflagged */
    int largest_level;     /* the largest level difference from unflagged outside the band */
} FadeResult;

/* f_got against the CPU's over a picture (or the columns [x0, x1) of it, with its own camera and card), and where it is
   whole or off the card, the flagged picture against the unflagged one. */
static FadeResult compare_fade(const uint8_t *floor, const uint8_t *card, const uint8_t *flagged,
    const SmokeCamera *camera, uint32_t width, uint32_t height, int x0, int x1, float card_x, float fade,
    float inset) {
    FadeResult result;
    memset(&result, 0, sizeof(result));
    for (int py = 0; py < (int)height; ++py) {
        for (int px = x0; px < x1; ++px) {
            float f = 0.0f;
            float gap = 0.0f;
            const size_t at = ((size_t)py * width + (size_t)px) * 4u;
            int level = 0;
            for (int channel = 0; channel < 3; ++channel) {
                const int difference = abs((int)flagged[at + (size_t)channel] - (int)card[at + (size_t)channel]);
                level = difference > level ? difference : level;
            }
            float outer_f = 0.0f;
            float outer_gap = 0.0f;
            const bool near_card = cpu_fade(camera, px, py, width, height, card_x, -0.05f, fade, &outer_f, &outer_gap);
            if (!cpu_fade(camera, px, py, width, height, card_x, inset, fade, &f, &gap)) {
                if (!near_card) {
                    result.off_differ += level != 0 ? 1u : 0u;
                    result.largest_level = level > result.largest_level ? level : result.largest_level;
                }
                continue;
            }
            if (gap > fade + 0.05f) {
                result.whole += 1u;
                result.whole_differ += level != 0 ? 1u : 0u;
                result.largest_level = level > result.largest_level ? level : result.largest_level;
                continue;
            }
            if (f <= 0.05f || f >= 0.95f) {
                continue;
            }
            const float got = measured_share(floor, card, flagged, px, py, width, height);
            if (got < -0.5f) {
                continue;
            }
            result.fading += 1u;
            result.worst = fmaxf(result.worst, fabsf(got - f));
        }
    }
    return result;
}

/* ------------------------------------------------------------------------------------------------- the blends */

typedef struct Triple {
    uint8_t *floor;
    uint8_t *card;
    uint8_t *flagged;
} Triple;

static void free_triple(Triple *triple) {
    free(triple->floor);
    free(triple->card);
    free(triple->flagged);
    memset(triple, 0, sizeof(*triple));
}

static Triple render_triple(SmokeWindow *smoke, const Setup *setup, const char *name) {
    static Scene scene;
    Triple triple;
    memset(&triple, 0, sizeof(triple));
    char what[96];
    for (int which = 0; which < 3; ++which) {
        const Card card = which == 0 ? CARD_NONE : (which == 1 ? CARD_PLAIN : CARD_FLAGGED);
        build_scene(smoke, setup, card, default_eye, 1.0f, 0.0f, &scene);
        (void)snprintf(what, sizeof(what), "%s-%s", name, which == 0 ? "floor" : (which == 1 ? "card" : "flagged"));
        uint8_t *pixels = render(smoke, &scene, what);
        if (which == 0) {
            triple.floor = pixels;
        } else if (which == 1) {
            triple.card = pixels;
        } else {
            triple.flagged = pixels;
        }
    }
    return triple;
}

static void expect_fade(const FadeResult *result, const char *what, float tolerance) {
    printf("  %s: %u pixels fading, at most %.4f from the CPU's share; %u whole (%u differ from unflagged), %u off "
        "the card differ (largest %d levels)\n", what, result->fading, result->worst, result->whole,
        result->whole_differ, result->off_differ, result->largest_level);
    assert(result->fading > 100u);
    assert(result->worst <= tolerance);
    assert(result->whole > 100u);
}

static void check_blends(SmokeWindow *smoke) {
    puts("blends (into a target):");
    for (int kind = 0; kind < 8; ++kind) {
        Setup setup = setup_default();
        const char *name = "premultiplied";
        switch (kind) {
            case 1:
                setup.blend = BTBH_GPU_SCENE_BLEND_ADDITIVE;
                name = "additive";
                break;
            case 2:
                setup.blend = BTBH_GPU_SCENE_BLEND_ADDITIVE;
                setup.transparency = 0u;
                setup.card_level = 0.5f;
                name = "additive-opaque-weight";
                break;
            case 3:
                setup.blend = BTBH_GPU_SCENE_BLEND_ALPHA;
                name = "alpha";
                break;
            case 4:
                setup.blend = BTBH_GPU_SCENE_BLEND_MULTIPLIED;
                setup.floor_level = 0.8f;
                setup.card_level = 0.25f;
                name = "multiplied";
                break;
            /* (Alpha below 1: where the blend scales the alpha alone, a card at half its alpha still fades as f.) */
            case 5:
                setup.blend = BTBH_GPU_SCENE_BLEND_ALPHA;
                setup.alpha = 0.5f;
                name = "alpha-half";
                break;
            case 6:
                setup.blend = BTBH_GPU_SCENE_BLEND_ADDITIVE;
                setup.alpha = 0.5f;
                name = "additive-half";
                break;
            case 7:
                setup.alpha = 0.5f;
                name = "premultiplied-half";
                break;
            default:
                break;
        }
        Triple triple = render_triple(smoke, &setup, name);
        const SmokeCamera camera = look_at(default_eye, (const float[3]){ 0.0f, 0.0f, 0.0f }, 0.9f, 1.0f);
        const FadeResult result = compare_fade(triple.floor, triple.card, triple.flagged, &camera, SIZE, SIZE, 0,
            (int)SIZE, 0.0f, FADE, 0.03f);
        expect_fade(&result, name, 0.03f);
        assert(result.whole_differ == 0u && result.off_differ == 0u);
        checks += 1;
        free_triple(&triple);
    }
}

/* ------------------------------------------------------------------------------------------- the lit particle's curve */

static void check_lit_curve(SmokeWindow *smoke) {
    puts("the lit particle's curve:");
    static Scene scene;
    for (int bent = 0; bent < 2; ++bent) {
        Setup setup = setup_default();
        setup.curvature = bent ? 1.0f / 30.0f : 0.0f;
        const char *suffix = bent ? "bent" : "flat";
        char name[64];
        uint8_t *pictures[6];
        static const Card cards[6] = {
            CARD_NONE, CARD_PLAIN, CARD_FLAGGED, CARD_LIT, CARD_LIT_FADE, CARD_SOFT_PARTICLE,
        };
        for (int which = 0; which < 6; ++which) {
            build_scene(smoke, &setup, cards[which], default_eye, 1.0f, 0.0f, &scene);
            (void)snprintf(name, sizeof(name), "curve-%s-%d", suffix, which);
            pictures[which] = render(smoke, &scene, name);
        }
        /* The soft particle draws straight alpha: its unfaded picture is the plain card with ALPHA. */
        Setup alpha_setup = setup;
        alpha_setup.blend = BTBH_GPU_SCENE_BLEND_ALPHA;
        build_scene(smoke, &alpha_setup, CARD_PLAIN, default_eye, 1.0f, 0.0f, &scene);
        (void)snprintf(name, sizeof(name), "curve-%s-alpha", suffix);
        uint8_t *alpha_card = render(smoke, &scene, name);
        uint32_t compared = 0u;
        float worst = 0.0f;
        float soft_worst = 0.0f;
        for (int py = 0; py < (int)SIZE; ++py) {
            for (int px = 0; px < (int)SIZE; ++px) {
                const float flagged = measured_share(pictures[0], pictures[1], pictures[2], px, py, SIZE, SIZE);
                const float lit = measured_share(pictures[0], pictures[3], pictures[4], px, py, SIZE, SIZE);
                const float soft = measured_share(pictures[0], alpha_card, pictures[5], px, py, SIZE, SIZE);
                if (flagged < -0.5f || lit < -0.5f || lit <= 0.05f || lit >= 0.95f) {
                    continue;
                }
                compared += 1u;
                worst = fmaxf(worst, fabsf(flagged - lit));
                if (soft > -0.5f) {
                    soft_worst = fmaxf(soft_worst, fabsf(soft - lit));
                }
            }
        }
        printf("  %s: %u pixels the lit particle fades, the flagged card's share at most %.4f from its "
            "(SOFT_PARTICLE's: %.4f)\n", bent ? "world bent at 1/30" : "flat", compared, worst, soft_worst);
        assert(compared > 100u && worst <= 0.03f);
        checks += 1;
        for (int which = 0; which < 6; ++which) {
            free(pictures[which]);
        }
        free(alpha_card);
    }
}

/* --------------------------------------------------------------------------------------- where the bit does nothing */

static uint32_t differing(const uint8_t *a, const uint8_t *b, uint32_t texels) {
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < texels; ++index) {
        count += memcmp(&a[index * 4u], &b[index * 4u], 4u) != 0 ? 1u : 0u;
    }
    return count;
}

static void check_ignored(SmokeWindow *smoke) {
    puts("where the bit does nothing (to the byte as without it):");
    static Scene scene;
    for (int kind = 0; kind < 5; ++kind) {
        Setup setup = setup_default();
        const char *what = "x 0";
        Card card = CARD_PLAIN;
        switch (kind) {
            case 0:
                setup.fade = 0.0f;
                break;
            case 1:
                what = "a lit particle";
                card = CARD_LIT_FADE;
                break;
            case 2:
                what = "a SOFT_PARTICLE";
                card = CARD_SOFT_PARTICLE;
                break;
            case 3:
                what = "a lit see-through card";
                break;
            default:
                what = "an opaque unlit card";
                setup.blend = BTBH_GPU_SCENE_BLEND_ALPHA;
                setup.transparency = 0u;
                break;
        }
        uint8_t *pictures[2];
        for (int flagged = 0; flagged < 2; ++flagged) {
            build_scene(smoke, &setup, card, default_eye, 1.0f, 0.0f, &scene);
            BTBHGPUSceneGeometryBatch *batch = &scene.batches[1];
            if (kind == 3) {
                batch->unlit_enabled = 0u;
            }
            batch->flags2 = (uint8_t)(flagged ? BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE : 0u);
            char name[64];
            (void)snprintf(name, sizeof(name), "ignored-%d-%d", kind, flagged);
            pictures[flagged] = render(smoke, &scene, name);
        }
        const uint32_t count = differing(pictures[0], pictures[1], TEXELS);
        printf("  %s: %u pixels differ\n", what, count);
        assert(count == 0u);
        checks += 1;
        free(pictures[0]);
        free(pictures[1]);
    }
    /* Additive cascades with KEEP_HBAO draw the card with the fast unlit shader: it fades. */
    Setup setup = setup_default();
    setup.cascades = 1u;
    Triple triple = render_triple(smoke, &setup, "cascades-keep-hbao");
    const SmokeCamera camera = look_at(default_eye, (const float[3]){ 0.0f, 0.0f, 0.0f }, 0.9f, 1.0f);
    const FadeResult result = compare_fade(triple.floor, triple.card, triple.flagged, &camera, SIZE, SIZE, 0, (int)SIZE,
        0.0f, FADE, 0.03f);
    expect_fade(&result, "additive cascades with KEEP_HBAO (the fast unlit shader): it fades", 0.04f);
    assert(result.whole_differ == 0u);
    checks += 1;
    free_triple(&triple);
}

/* ------------------------------------------------------------------------------------ the scene files' twins */

/* RFC 0037 (0.45.0): the batches the scene shader draws with the bit fade too, from its _soft twins, with the fast
   unlit shader's curve: a REFRACT card (its fade in surface_parameters1.w; a refraction that bends nothing, tinted, so
   the fade shows as for straight alpha), without the cascades and under non-additive ones, with no shadow, the sun's
   and the sun's with an omni (the six files); an unlit see-through card with KEEP_CASCADES_LOOK under additive
   cascades with KEEP_HBAO (each blend, and under each shadow), and one under non-additive cascades. Each within 0.04 of
   the CPU's share; every pixel the fade leaves whole the same to the byte as unflagged. */
static void check_twins(SmokeWindow *smoke) {
    puts("the scene files' _soft twins (RFC 0037):");
    const SmokeCamera camera = look_at(default_eye, (const float[3]){ 0.0f, 0.0f, 0.0f }, 0.9f, 1.0f);
    static const char *const shadow_names[3] = { "no shadow", "the sun's shadow", "the sun's and an omni shadow" };
    for (uint32_t shadows = 0u; shadows < 3u; ++shadows) {
        for (uint32_t cascades = 0u; cascades < 2u; ++cascades) {
            Setup setup = setup_default();
            setup.refract = true;
            setup.floor_level = 0.8f;
            setup.card_level = 0.25f;
            setup.shadows = shadows;
            setup.cascades = cascades == 0u ? 0u : 2u;
            char name[64];
            (void)snprintf(name, sizeof(name), "refract-%u-%u", shadows, cascades);
            Triple triple = render_triple(smoke, &setup, name);
            const FadeResult result = compare_fade(triple.floor, triple.card, triple.flagged, &camera, SIZE, SIZE, 0,
                (int)SIZE, 0.0f, FADE, 0.03f);
            char what[128];
            (void)snprintf(what, sizeof(what), "REFRACT, %s%s", shadow_names[shadows],
                cascades == 0u ? "" : ", non-additive cascades");
            expect_fade(&result, what, 0.04f);
            assert(result.whole_differ == 0u && result.off_differ == 0u);
            checks += 1;
            free_triple(&triple);
        }
    }
    for (int kind = 0; kind < 8; ++kind) {
        Setup setup = setup_default();
        setup.cascades = 1u;
        setup.keep_look = true;
        const char *what = "KEEP_CASCADES_LOOK under KEEP_HBAO, premultiplied";
        switch (kind) {
            case 1:
                setup.blend = BTBH_GPU_SCENE_BLEND_ADDITIVE;
                what = "KEEP_CASCADES_LOOK under KEEP_HBAO, additive";
                break;
            case 2:
                setup.blend = BTBH_GPU_SCENE_BLEND_ALPHA;
                what = "KEEP_CASCADES_LOOK under KEEP_HBAO, straight alpha";
                break;
            case 3:
                setup.blend = BTBH_GPU_SCENE_BLEND_MULTIPLIED;
                setup.floor_level = 0.8f;
                setup.card_level = 0.25f;
                what = "KEEP_CASCADES_LOOK under KEEP_HBAO, multiplied";
                break;
            case 4:
                setup.shadows = 1u;
                what = "KEEP_CASCADES_LOOK under KEEP_HBAO, the sun's shadow";
                break;
            case 5:
                setup.shadows = 2u;
                what = "KEEP_CASCADES_LOOK under KEEP_HBAO, the sun's and an omni shadow";
                break;
            case 6:
                setup.cascades = 2u;
                setup.keep_look = false;
                what = "non-additive cascades, premultiplied";
                break;
            case 7:
                setup.cascades = 2u;
                setup.keep_look = false;
                setup.blend = BTBH_GPU_SCENE_BLEND_ADDITIVE;
                what = "non-additive cascades, additive";
                break;
            default:
                break;
        }
        char name[64];
        (void)snprintf(name, sizeof(name), "twin-%d", kind);
        Triple triple = render_triple(smoke, &setup, name);
        const FadeResult result = compare_fade(triple.floor, triple.card, triple.flagged, &camera, SIZE, SIZE, 0,
            (int)SIZE, 0.0f, FADE, 0.03f);
        expect_fade(&result, what, 0.04f);
        assert(result.whole_differ == 0u && result.off_differ == 0u);
        checks += 1;
        free_triple(&triple);
    }
}

/* RFC 0037: in a frame with the cel look's shading (the _cel twins), the flagged REFRACT card and the flagged
   KEEP_CASCADES_LOOK card draw their _soft twins (the plain files': the transparent and refraction passes take no
   cel look) and push the fade's block in slot 3, where the _cel twins' words go: an unflagged card of the same kind
   beside each (a _cel twin's draw in the same pass, which pushes its words there again) and the pictures the same to
   the byte as without the look. */
static void check_twins_cel(SmokeWindow *smoke) {
    puts("the scene files' _soft twins in a frame with the cel look's shading:");
    static Scene scene;
    BTBHGPUSceneCelLook look;
    btbh_gpu_scene_cel_look_defaults(&look);
    look.flags = BTBH_GPU_SCENE_CEL_BANDS;
    for (int kind = 0; kind < 2; ++kind) {
        Setup setup = setup_default();
        setup.cascades = kind == 0 ? 2u : 1u;
        setup.refract = kind == 0;
        setup.keep_look = kind == 1;
        uint8_t *pictures[2];
        for (int cel = 0; cel < 2; ++cel) {
            BTBHGPUSceneReport report;
            memset(&report, 0, sizeof(report));
            assert(btbh_gpu_window_scene_set_cel_look(smoke->window, cel ? &look : NULL, &report) == BTBH_GPU_OK);
            build_scene(smoke, &setup, CARD_FLAGGED, default_eye, 1.0f, -0.8f, &scene);
            /* (An unflagged card of the same kind beside it, drawn after it, which the cascades' _cel twin draws.) */
            Setup other = setup_default();
            other.refract = kind == 0;
            other.keep_look = kind == 1;
            BTBHGPUSceneGeometryBatch plain = card_batch(smoke, &other, CARD_PLAIN);
            plain.first_instance = add_instance(&scene, 1.2f, 0.0f, 0.0f, 0.6f);
            scene.batches[scene.batch_count++] = plain;
            char name[64];
            (void)snprintf(name, sizeof(name), "twin-cel-%d-%d", kind, cel);
            pictures[cel] = render(smoke, &scene, name);
        }
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        assert(btbh_gpu_window_scene_set_cel_look(smoke->window, NULL, &report) == BTBH_GPU_OK);
        const uint32_t count = differing(pictures[0], pictures[1], TEXELS);
        printf("  %s: %u pixels differ from the frame without the look\n",
            kind == 0 ? "REFRACT under non-additive cascades" : "KEEP_CASCADES_LOOK under KEEP_HBAO", count);
        assert(count == 0u);
        checks += 1;
        free(pictures[0]);
        free(pictures[1]);
    }
}

/* ------------------------------------------------------------------------------------------------- shapes */

/* The soft pipelines of the other vertex kinds: a quad standing in the plane z 0, lifted by a flat heightfield (all 0,
   height_offset 0.3: production_model_lift.vert, which the lift check reads) and skinned (the fixture's quad at the end
   of its clip, its joint raised), each against the CPU's fade over that plane (where only the right vertex shader puts
   the card: a static one would draw it 0.3 or 1 lower), whole and off-card pixels to the byte as unflagged. */
#define SHAPE_FIELD 17u
static void check_shapes(SmokeWindow *smoke) {
    puts("shapes (into a target):");
    float heights[SHAPE_FIELD * SHAPE_FIELD];
    memset(heights, 0, sizeof(heights));
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    shape_assets.field = btbh_gpu_window_heightfield_create(smoke->window, heights, SHAPE_FIELD, SHAPE_FIELD,
        &texture_report);
    assert(shape_assets.field != NULL);
    memset(&shape_assets.lift, 0, sizeof(shape_assets.lift));
    shape_assets.lift.heightfield = shape_assets.field;
    /* (Every vertex rises 0.3: the instance stands 0.3 lower, build_scene.) */
    shape_assets.lift.height_offset = 0.3f;
    /* (A lattice of 0.5 from -4, as the lit particle smoke's; flat, so where it reads changes nothing.) */
    shape_assets.lift.world_to_uv[0] = 1.0f / ((float)SHAPE_FIELD * 0.5f);
    shape_assets.lift.world_to_uv[1] = 1.0f / ((float)SHAPE_FIELD * 0.5f);
    shape_assets.lift.world_to_uv[2] = 0.5f / (float)SHAPE_FIELD + 4.0f * shape_assets.lift.world_to_uv[0];
    shape_assets.lift.world_to_uv[3] = 0.5f / (float)SHAPE_FIELD + 4.0f * shape_assets.lift.world_to_uv[1];
    BTBHGPUModelReport model_report;
    memset(&model_report, 0, sizeof(model_report));
    shape_assets.skinned = btbh_gpu_window_model_load(smoke->window, BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-quad.gltf",
        &model_report);
    assert(shape_assets.skinned != NULL);
    BTBHGPUAnimationLibraryReport animation_report;
    memset(&animation_report, 0, sizeof(animation_report));
    shape_assets.animation = btbh_gpu_animation_library_load(BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-quad.gltf",
        &animation_report);
    assert(shape_assets.animation != NULL);
    const SmokeCamera camera = look_at(default_eye, (const float[3]){ 0.0f, 0.0f, 0.0f }, 0.9f, 1.0f);
    for (int shape = SHAPE_LIFTED; shape <= SHAPE_SKINNED; ++shape) {
        Setup setup = setup_default();
        setup.shape = shape;
        Triple triple = render_triple(smoke, &setup, shape == SHAPE_LIFTED ? "lifted" : "skinned");
        card_flat = true;
        card_flat_y[0] = shape == SHAPE_LIFTED ? -1.0f : -0.9f;
        card_flat_y[1] = shape == SHAPE_LIFTED ? 1.0f : 1.1f;
        const FadeResult result = compare_fade(triple.floor, triple.card, triple.flagged, &camera, SIZE, SIZE, 0,
            (int)SIZE, 0.0f, FADE, 0.03f);
        card_flat = false;
        expect_fade(&result, shape == SHAPE_LIFTED ? "lifted (production_model_lift.vert)"
                                                   : "skinned (production_animated_model.vert)", 0.03f);
        assert(result.whole_differ == 0u && result.off_differ == 0u);
        checks += 1;
        free_triple(&triple);
    }
    btbh_gpu_animation_library_destroy(shape_assets.animation);
    btbh_gpu_model_destroy(shape_assets.skinned);
    btbh_gpu_texture_destroy(shape_assets.field);
    memset(&shape_assets, 0, sizeof(shape_assets));
}

/* -------------------------------------------------------------------------------------------------- fog and volumes */

static void check_fog(SmokeWindow *smoke) {
    puts("fog:");
    Setup setup = setup_default();
    setup.fog = true;
    Triple triple = render_triple(smoke, &setup, "fog");
    const SmokeCamera camera = look_at(default_eye, (const float[3]){ 0.0f, 0.0f, 0.0f }, 0.9f, 1.0f);
    const FadeResult result = compare_fade(triple.floor, triple.card, triple.flagged, &camera, SIZE, SIZE, 0, (int)SIZE,
        0.0f, FADE, 0.03f);
    expect_fade(&result, "the composite's fog at the floor's depth", 0.03f);
    assert(result.whole_differ == 0u && result.off_differ == 0u);
    checks += 1;
    free_triple(&triple);
}

/* Window frames with analytic volumes set (a thin global medium): IN_VOLUMES (the fade, then the media in front of the
   card) and BEFORE_VOLUMES (the fade in the pass before the volumes). */
static void check_volumes(SmokeWindow *smoke) {
    puts("volumes (window frames, QUALITY_ANALYTIC):");
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    volumes.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
    volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL;
    volumes.near_distance = 0.5f;
    volumes.far_distance = 24.0f;
    volumes.slice_curve = 0.5f;
    volumes.global_albedo[0] = 1.0f;
    volumes.global_albedo[1] = 1.0f;
    volumes.global_albedo[2] = 1.0f;
    volumes.global_density = 0.08f;
    BTBHGPUResult set_result;
    {
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        set_result = btbh_gpu_window_scene_set_volumes(smoke->window, &volumes, &report);
        if (set_result != BTBH_GPU_OK) {
            fprintf(stderr, "set_volumes: %s\n", report.message);
        }
    }
    assert(set_result == BTBH_GPU_OK);
    static Scene scene;
    const SmokeCamera camera = look_at(default_eye, (const float[3]){ 0.0f, 0.0f, 0.0f }, 0.9f, 1.0f);
    for (int before = 0; before < 2; ++before) {
        Setup setup = setup_default();
        setup.in_volumes = before == 0;
        setup.before_volumes = before == 1;
        Triple triple;
        memset(&triple, 0, sizeof(triple));
        for (int which = 0; which < 3; ++which) {
            const Card card = which == 0 ? CARD_NONE : (which == 1 ? CARD_PLAIN : CARD_FLAGGED);
            build_scene(smoke, &setup, card, default_eye, 1.0f, 0.0f, &scene);
            char name[64];
            (void)snprintf(name, sizeof(name), "volumes-%s-%d", before ? "before" : "in", which);
            uint8_t *pixels = present(smoke, &scene, 1u, name, 0xffu);
            if (which == 0) {
                triple.floor = pixels;
            } else if (which == 1) {
                triple.card = pixels;
            } else {
                triple.flagged = pixels;
            }
        }
        BTBHGPUSceneVolumeReport volume_report;
        memset(&volume_report, 0, sizeof(volume_report));
        assert(btbh_gpu_window_scene_volume_report(smoke->window, &volume_report) == BTBH_GPU_OK);
        assert(volume_report.quality == BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC);
        const uint32_t touched = differing(triple.floor, triple.card, smoke->width * smoke->height);
        const FadeResult result = compare_fade(triple.floor, triple.card, triple.flagged, &camera, smoke->width,
            smoke->height, 0, (int)smoke->width, 0.0f, FADE, 0.03f);
        expect_fade(&result, before ? "BEFORE_VOLUMES" : "IN_VOLUMES", 0.035f);
        assert(touched > 1000u && result.whole_differ == 0u && result.off_differ == 0u);
        checks += 1;
        free_triple(&triple);
    }
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volumes(smoke->window, NULL, &report) == BTBH_GPU_OK);
}

/* ------------------------------------------------------------------------------------------------- views */

/* Two views of a 256 x 128 window split down the middle, each its own camera (the left one low, the right one high),
   each half showing its own card: each fades by its own view's distances. */
static void check_views(SmokeWindow *smoke) {
    puts("two views (present_views):");
    static Scene scenes[3];
    const float eyes[2][3] = { { 0.0f, 1.2f, 5.0f }, { 0.0f, 2.4f, 4.4f } };
    const float card_x[2] = { -1.6f, 1.6f };
    SmokeCamera cameras[2];
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    for (int view = 0; view < 2; ++view) {
        cameras[view] = look_at(eyes[view], centre, 0.9f, (float)VIEWS_WIDTH / (float)SIZE);
    }
    uint8_t *pictures[3];
    for (int which = 0; which < 3; ++which) {
        Setup setup = setup_default();
        const Card card = which == 0 ? CARD_NONE : (which == 1 ? CARD_PLAIN : CARD_FLAGGED);
        build_scene(smoke, &setup, card, eyes[0], (float)VIEWS_WIDTH / (float)SIZE, card_x[0], &scenes[which]);
        Scene *scene = &scenes[which];
        if (card != CARD_NONE) {
            BTBHGPUSceneGeometryBatch second = scene->batches[1];
            second.first_instance = add_instance(scene, card_x[1], 0.0f, 0.0f, 1.0f);
            scene->batches[scene->batch_count++] = second;
        }
        BTBHGPUSceneView views[2];
        memset(views, 0, sizeof(views));
        for (int view = 0; view < 2; ++view) {
            memcpy(views[view].view_projection, cameras[view].view_projection, sizeof(views[view].view_projection));
            memcpy(views[view].right, cameras[view].right, sizeof(views[view].right));
            memcpy(views[view].up, cameras[view].up, sizeof(views[view].up));
            memcpy(views[view].position, cameras[view].position, sizeof(views[view].position));
        }
        /* The left half: x < 128 (-x + 128 >= 0); the right half its complement. */
        views[0].clip[0] = -1.0f;
        views[0].clip[2] = (float)SIZE;
        views[1].clip[0] = 1.0f;
        views[1].clip[2] = -(float)SIZE;
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        BTBHGPUSceneViewReport view_reports[2];
        const BTBHGPUResult result = btbh_gpu_window_scene_present_views(smoke->window,
            shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3],
            shaders.paths[4], shaders.paths[5], shaders.paths[6], shaders.paths[7],
            shaders.paths[8], shaders.paths[9], shaders.paths[10],
            SMOKE_SHADER_FORMAT, VIEWS_WIDTH, SIZE, views, 2u, &scene->lighting, &scene->post,
            &scene->instances[0][0], scene->instance_count, scene->instance_count, scene->batches, NULL, NULL,
            scene->batch_count, 0u, 0u, 0u, 255u, view_reports, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "views: %s\n", report.message);
        }
        assert(result == BTBH_GPU_OK);
        BTBHGPUTextureReport copied;
        memset(&copied, 0, sizeof(copied));
        assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
        pictures[which] = read_texture(smoke->window, smoke->frame);
        char name[32];
        (void)snprintf(name, sizeof(name), "views-%d", which);
        dump(name, pictures[which], VIEWS_WIDTH, SIZE);
    }
    for (int view = 0; view < 2; ++view) {
        /* (A pixel's columns: the view's half less a column by the line.) */
        const int x0 = view == 0 ? 0 : (int)SIZE + 1;
        const int x1 = view == 0 ? (int)SIZE - 1 : (int)VIEWS_WIDTH;
        const FadeResult result = compare_fade(pictures[0], pictures[1], pictures[2], &cameras[view], VIEWS_WIDTH,
            SIZE, x0, x1, card_x[view], FADE, 0.03f);
        expect_fade(&result, view == 0 ? "the left view (low camera)" : "the right view (high camera)", 0.03f);
        assert(result.whole_differ == 0u && result.off_differ == 0u);
        checks += 1;
    }
    for (int which = 0; which < 3; ++which) {
        free(pictures[which]);
    }
}

/* ------------------------------------------------------------------------------------------------- upscalers */

/* FSR 3 (at render scale 1) and the phone TAAU, 8 still frames in three windows (floor, card, flagged card) presented in
   turn: the fade in the band within 0.08 of the CPU's (the jitter's average over a smooth ramp; 0.15 under FSR 3, whose
   RCAS sharpens the ramp's ends), every pixel elsewhere within 2 levels of unflagged (the band's neighbours, under
   RCAS's taps and the accumulation's). */
static void check_upscalers(BTBHGPUDevice *device) {
    puts("temporal upscalers (window frames, 8 still frames):");
    for (int mode = 0; mode < 2; ++mode) {
        const uint8_t upscale = mode == 0 ? (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3 : (uint8_t)BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE;
        SmokeWindow windows[3];
        static Scene scenes[3];
        for (int which = 0; which < 3; ++which) {
            windows[which] = open_window(device, SIZE, SIZE);
            Setup setup = setup_default();
            setup.upscale = upscale;
            const Card card = which == 0 ? CARD_NONE : (which == 1 ? CARD_PLAIN : CARD_FLAGGED);
            build_scene(&windows[which], &setup, card, default_eye, 1.0f, 0.0f, &scenes[which]);
        }
        uint8_t *pictures[3] = { NULL, NULL, NULL };
        for (uint32_t frame = 0u; frame < FRAMES; ++frame) {
            for (int which = 0; which < 3; ++which) {
                char name[64];
                (void)snprintf(name, sizeof(name), "%s-%d", mode == 0 ? "fsr3" : "taau", which);
                free(pictures[which]);
                pictures[which] = present(&windows[which], &scenes[which], 1u, name,
#if defined(__APPLE__)
                    0xffu
#else
                    upscale
#endif
                );
            }
        }
        const SmokeCamera camera = look_at(default_eye, (const float[3]){ 0.0f, 0.0f, 0.0f }, 0.9f, 1.0f);
        /* (FSR 3's RCAS sharpens the ramp's ends, as any gradient's: its share strays further.) */
        const float tolerance = mode == 0 ? 0.15f : 0.08f;
        const FadeResult result = compare_fade(pictures[0], pictures[1], pictures[2], &camera, SIZE, SIZE, 0, (int)SIZE,
            0.0f, FADE, 0.08f);
        expect_fade(&result, mode == 0 ? "FSR 3" : "the phone TAAU", tolerance);
        assert(result.largest_level <= 2);
        checks += 1;
        for (int which = 0; which < 3; ++which) {
            free(pictures[which]);
            close_window(&windows[which]);
        }
    }
}

/* ------------------------------------------------------------------------------------------------- prewarm */

static void check_prewarm(BTBHGPUDevice *device) {
    puts("prewarm:");
    /* Into a target: the flagged card under each blend kind and the fog. */
    SmokeWindow fresh = open_window(device, SIZE, SIZE);
    static Scene scenes[4];
    for (uint32_t index = 0u; index < 4u; ++index) {
        Setup setup = setup_default();
        if (index == 1u) {
            setup.blend = BTBH_GPU_SCENE_BLEND_ADDITIVE;
        } else if (index == 2u) {
            setup.blend = BTBH_GPU_SCENE_BLEND_ALPHA;
            setup.fog = true;
        } else if (index == 3u) {
            setup.blend = BTBH_GPU_SCENE_BLEND_MULTIPLIED;
        }
        build_scene(&fresh, &setup, CARD_FLAGGED, default_eye, 1.0f, 0.0f, &scenes[index]);
    }
    const BTBHGPUCreationStats before = creation_stats();
    for (uint32_t index = 0u; index < 4u; ++index) {
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        const BTBHGPUResult result = btbh_gpu_window_scene_prewarm_render_to_target(fresh.window, fresh.target,
            shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3],
            shaders.paths[4], shaders.paths[5], shaders.paths[6], shaders.paths[7],
            shaders.paths[8], shaders.paths[9], shaders.paths[10],
            SMOKE_SHADER_FORMAT, SIZE, SIZE, &scenes[index].lighting, &scenes[index].post, scenes[index].batches,
            scenes[index].batch_count, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "prewarm %u: %s\n", index, report.message);
        }
        assert(result == BTBH_GPU_OK);
    }
    const BTBHGPUCreationStats prewarmed = creation_stats();
    for (uint32_t index = 0u; index < 4u; ++index) {
        free(render(&fresh, &scenes[index], "prewarmed"));
    }
    const BTBHGPUCreationStats rendered = creation_stats();
    printf("  into a target: the prewarm made %llu pipelines and %llu shaders; the renders then %llu and %llu\n",
        (unsigned long long)(prewarmed.graphics_pipelines - before.graphics_pipelines),
        (unsigned long long)(prewarmed.shaders - before.shaders),
        (unsigned long long)(rendered.graphics_pipelines - prewarmed.graphics_pipelines),
        (unsigned long long)(rendered.shaders - prewarmed.shaders));
    assert(prewarmed.graphics_pipelines > before.graphics_pipelines);
    assert(rendered.graphics_pipelines == prewarmed.graphics_pipelines && rendered.shaders == prewarmed.shaders);
    checks += 1;
    close_window(&fresh);

    /* The window's frames under FSR 3: a first frame of the floor alone makes the frame's own targets and post chain,
       then the prewarm of the flagged scene, then its frames make nothing. */
    SmokeWindow window = open_window(device, SIZE, SIZE);
    Setup setup = setup_default();
    setup.upscale = (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3;
    static Scene floor_scene;
    static Scene card_scene;
    build_scene(&window, &setup, CARD_NONE, default_eye, 1.0f, 0.0f, &floor_scene);
    build_scene(&window, &setup, CARD_FLAGGED, default_eye, 1.0f, 0.0f, &card_scene);
    free(present(&window, &floor_scene, 1u, "prewarm-floor", 0xffu));
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_prewarm(window.window,
        shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3],
        shaders.paths[4], shaders.paths[5], shaders.paths[6], shaders.paths[7],
        shaders.paths[8], shaders.paths[9], shaders.paths[10],
        SMOKE_SHADER_FORMAT, SIZE, SIZE, &card_scene.lighting, &card_scene.post, card_scene.batches,
        card_scene.batch_count, &report) == BTBH_GPU_OK);
    const BTBHGPUCreationStats window_prewarmed = creation_stats();
    free(present(&window, &card_scene, 2u, "prewarm-card", 0xffu));
    const BTBHGPUCreationStats presented = creation_stats();
    printf("  the window under FSR 3: its frames after the prewarm made %llu pipelines and %llu shaders\n",
        (unsigned long long)(presented.graphics_pipelines - window_prewarmed.graphics_pipelines),
        (unsigned long long)(presented.shaders - window_prewarmed.shaders));
    assert(presented.graphics_pipelines == window_prewarmed.graphics_pipelines);
    assert(presented.shaders == window_prewarmed.shaders);
    checks += 1;
    close_window(&window);
}

/* RFC 0037: a fresh target that drew the unflagged scene (REFRACT; KEEP_CASCADES_LOOK under KEEP_HBAO), prewarmed with
   the flagged one, makes the _soft twin's pipeline there; the flagged scene's renders then make nothing. */
static void expect_nothing_made(const BTBHGPUCreationStats *before, const char *what);

static void check_twins_prewarm(BTBHGPUDevice *device) {
    puts("prewarm, the scene files' _soft twins:");
    static Scene scenes[2];
    for (int kind = 0; kind < 2; ++kind) {
        SmokeWindow fresh = open_window(device, SIZE, SIZE);
        Setup setup = setup_default();
        setup.refract = kind == 0;
        setup.keep_look = kind == 1;
        setup.cascades = kind == 0 ? 0u : 1u;
        build_scene(&fresh, &setup, CARD_PLAIN, default_eye, 1.0f, 0.0f, &scenes[0]);
        build_scene(&fresh, &setup, CARD_FLAGGED, default_eye, 1.0f, 0.0f, &scenes[1]);
        free(render(&fresh, &scenes[0], "twin-prewarm-plain"));
        const BTBHGPUCreationStats before = creation_stats();
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        const BTBHGPUResult result = btbh_gpu_window_scene_prewarm_render_to_target(fresh.window, fresh.target,
            shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3],
            shaders.paths[4], shaders.paths[5], shaders.paths[6], shaders.paths[7],
            shaders.paths[8], shaders.paths[9], shaders.paths[10],
            SMOKE_SHADER_FORMAT, SIZE, SIZE, &scenes[1].lighting, &scenes[1].post, scenes[1].batches,
            scenes[1].batch_count, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "twin prewarm %d: %s\n", kind, report.message);
        }
        assert(result == BTBH_GPU_OK);
        const BTBHGPUCreationStats prewarmed = creation_stats();
        free(render(&fresh, &scenes[1], "twin-prewarm-flagged"));
        free(render(&fresh, &scenes[1], "twin-prewarm-flagged"));
        const BTBHGPUCreationStats rendered = creation_stats();
        printf("  %s: the prewarm made %llu pipelines and %llu shaders; the flagged renders then %llu and %llu\n",
            kind == 0 ? "REFRACT" : "KEEP_CASCADES_LOOK under KEEP_HBAO",
            (unsigned long long)(prewarmed.graphics_pipelines - before.graphics_pipelines),
            (unsigned long long)(prewarmed.shaders - before.shaders),
            (unsigned long long)(rendered.graphics_pipelines - prewarmed.graphics_pipelines),
            (unsigned long long)(rendered.shaders - prewarmed.shaders));
        assert(prewarmed.graphics_pipelines > before.graphics_pipelines);
        assert(rendered.graphics_pipelines == prewarmed.graphics_pipelines && rendered.shaders == prewarmed.shaders);
        checks += 1;
        close_window(&fresh);
    }
    /* With the bit and a fade distance of 0 or less a REFRACT card and a KEEP_CASCADES_LOOK card take no twin: in a
       fresh window, after the unflagged card's frame, the flagged card's makes nothing and draws the same bytes. */
    for (int kind = 0; kind < 2; ++kind) {
        for (int negative = 0; negative < 2; ++negative) {
            SmokeWindow fresh = open_window(device, SIZE, SIZE);
            Setup setup = setup_default();
            setup.refract = kind == 0;
            setup.keep_look = kind == 1;
            setup.cascades = kind == 0 ? 0u : 1u;
            setup.fade = negative != 0 ? -2.0f : 0.0f;
            build_scene(&fresh, &setup, CARD_PLAIN, default_eye, 1.0f, 0.0f, &scenes[0]);
            build_scene(&fresh, &setup, CARD_FLAGGED, default_eye, 1.0f, 0.0f, &scenes[1]);
            uint8_t *plain = render(&fresh, &scenes[0], "twin-zero-plain");
            const BTBHGPUCreationStats before = creation_stats();
            uint8_t *flagged = render(&fresh, &scenes[1], "twin-zero-flagged");
            char what[128];
            (void)snprintf(what, sizeof(what), "%s with the bit and distance %s, after the unflagged frame",
                kind == 0 ? "REFRACT" : "KEEP_CASCADES_LOOK under KEEP_HBAO", negative != 0 ? "-2" : "0");
            expect_nothing_made(&before, what);
            const uint32_t count = differing(plain, flagged, TEXELS);
            printf("    and %u pixels differ\n", count);
            assert(count == 0u);
            checks += 1;
            free(plain);
            free(flagged);
            close_window(&fresh);
        }
    }
}

/* ------------------------------------------------------------------------------------------------- missing files */

typedef struct ShaderCopy {
    char from[1100];
    char to[1100];
    uint32_t copied;
    uint32_t failed;  /* files not copied (a path too long, a failed copy): the check fails on any */
} ShaderCopy;

/* Copies every file of the shader folder but the soft fade's: the fast unlit shader's two and (RFC 0037) the scene
   files' six _soft twins, production_model*_soft.frag (no cap on their count; a name that doesn't fit the path, or a
   copy that fails, is counted and named). */
static SDL_EnumerationResult SDLCALL copy_shader_file(void *userdata, const char *dirname, const char *fname) {
    ShaderCopy *copy = (ShaderCopy *)userdata;
    (void)dirname;
    if (strncmp(fname, "production_model_unlit_soft", 27) == 0 ||
        (strncmp(fname, "production_model", 16) == 0 && strstr(fname, "_soft.frag") != NULL)) {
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

/* Removes the folder `path` and every file in it, whatever put them there; false (and what is left named) when
   something stays. *removed: the files removed. */
static bool remove_folder(const char *path, uint32_t *removed) {
    *removed = 0u;
    bool all = true;
    int listed = 0;
    char **names = SDL_GlobDirectory(path, NULL, 0, &listed);
    if (names != NULL) {
        /* (Deepest first: a subfolder's files before it.) */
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

/* What the window made since `before`: its pipelines and shaders. */
static void expect_nothing_made(const BTBHGPUCreationStats *before, const char *what) {
    const BTBHGPUCreationStats now = creation_stats();
    printf("  %s: %llu pipelines and %llu shaders made\n", what,
        (unsigned long long)(now.graphics_pipelines - before->graphics_pipelines),
        (unsigned long long)(now.shaders - before->shaders));
    assert(now.graphics_pipelines == before->graphics_pipelines && now.shaders == before->shaders);
}

/* A shader folder without production_model_unlit_soft*.frag (shaders from before 0.27.1, or a Metal build that leaves
   them out): a flagged card draws as unflagged, to the byte, and makes nothing an unflagged card doesn't: no soft
   pipeline, and no distance pass (its pipeline is never made, so the pass never runs), from the frame that first looks
   for the files on: into a target, and in the window's frames with volumes set and IN_VOLUMES (both files looked for at
   once). SDL's error is left as the host set it. The copied folder is removed afterwards. The folder is this run's own
   (the runs mode and a tick in its name: the smoke and its _runs_verify run can run side by side), and an earlier run's
   of the same mode that a crash left behind is removed first: one older than ten minutes, so that a run of the same
   mode still going beside this one (one started by hand) keeps its folder. */
static void check_missing(BTBHGPUDevice *device) {
    puts("a shader directory without the soft fade's files:");
    static ShaderCopy copy;
    memset(&copy, 0, sizeof(copy));
    const char *runs = SDL_getenv("BTBH_GPU_SCENE_RUNS");
    const char *mode = runs == NULL || runs[0] == '\0' ? "plain" : (strcmp(runs, "verify") == 0 ? "verify" : "runs");
    char parent[1100];
    (void)snprintf(parent, sizeof(parent), "%s/..", BTBH_GPU_SMOKE_SHADER_DIR);
    char stale_pattern[128];
    (void)snprintf(stale_pattern, sizeof(stale_pattern), "btbh_soft_fade_smoke_shaders_%s_*", mode);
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
            if (remove_folder(stale_path, &stale_removed)) {
                printf("  an earlier run's folder removed: %s (%u files)\n", stale[index], stale_removed);
            } else {
                printf("  an earlier run's folder partly removed: %s (%u files; what is left named above)\n",
                    stale[index], stale_removed);
            }
        }
        SDL_free(stale);
    }
    (void)snprintf(copy.from, sizeof(copy.from), "%s", BTBH_GPU_SMOKE_SHADER_DIR);
    const int to_length = snprintf(copy.to, sizeof(copy.to), "%s/btbh_soft_fade_smoke_shaders_%s_%llx", parent, mode,
        (unsigned long long)SDL_GetPerformanceCounter());
    assert(to_length > 0 && (size_t)to_length < sizeof(copy.to));
    assert(SDL_CreateDirectory(copy.to));
    assert(SDL_EnumerateDirectory(copy.from, copy_shader_file, &copy));
    assert(copy.failed == 0u && copy.copied > 50u);
    ShaderSet old;
    shader_set_in(&old, copy.to);
    SmokeWindow smoke = open_window(device, SIZE, SIZE);
    static Scene scene;
    /* Into a target: the unflagged card first (its pipelines, the target's runtime), then the flagged one, which looks
       for the files in the same frame that would otherwise make the distance pass's pipeline, then with IN_VOLUMES
       (no volumes into a target: the plain variant). */
    uint8_t *pictures[3];
    BTBHGPUCreationStats before;
    memset(&before, 0, sizeof(before));
    for (int which = 0; which < 3; ++which) {
        Setup setup = setup_default();
        setup.in_volumes = which == 2;
        build_scene(&smoke, &setup, which == 0 ? CARD_PLAIN : CARD_FLAGGED, default_eye, 1.0f, 0.0f, &scene);
        if (which == 1) {
            before = creation_stats();
            SDL_SetError("the host's own error");
        }
        BTBHGPUSceneReport report;
        const BTBHGPUResult result = render_with(&smoke, &old, &scene, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "missing (%d): %s\n", which, report.message);
        }
        assert(result == BTBH_GPU_OK);
        if (which == 1) {
            printf("  SDL's error after the flagged frame: \"%s\"\n", SDL_GetError());
            assert(strcmp(SDL_GetError(), "the host's own error") == 0);
        }
        pictures[which] = read_texture(smoke.window, smoke.target);
    }
    expect_nothing_made(&before, "into a target, the flagged card's frames after the unflagged one's");
    const uint32_t count = differing(pictures[0], pictures[1], TEXELS);
    printf("  the flagged card drew as unflagged: %u pixels differ (%u files copied)\n", count, copy.copied);
    assert(count == 0u);
    checks += 1;
    for (int which = 0; which < 3; ++which) {
        free(pictures[which]);
    }
    /* RFC 0037 (the review's R1): without the scene files' _soft twins a flagged REFRACT card (no renderer before
       0.45.0 draws one, so only a packaging error gets here) fails the render and the prewarm, naming the file. */
    {
        Setup setup = setup_default();
        setup.refract = true;
        build_scene(&smoke, &setup, CARD_FLAGGED, default_eye, 1.0f, 0.0f, &scene);
        BTBHGPUSceneReport report;
        const BTBHGPUResult result = render_with(&smoke, &old, &scene, &report);
        printf("  the flagged REFRACT card's render: %d, \"%s\"\n", (int)result, report.message);
        assert(result == BTBH_GPU_INVALID_ARGUMENT);
        assert(strstr(report.message, "production_model_unshadowed_soft.frag") != NULL);
        assert(strstr(report.message, "build the shaders from 0.45.0") != NULL);
        memset(&report, 0, sizeof(report));
        const BTBHGPUResult prewarmed = btbh_gpu_window_scene_prewarm_render_to_target(smoke.window, smoke.target,
            old.paths[0], old.paths[1], old.paths[2], old.paths[3], old.paths[4], old.paths[5], old.paths[6],
            old.paths[7], old.paths[8], old.paths[9], old.paths[10], SMOKE_SHADER_FORMAT, SIZE, SIZE,
            &scene.lighting, &scene.post, scene.batches, scene.batch_count, &report);
        printf("  its prewarm: %d, \"%s\"\n", (int)prewarmed, report.message);
        assert(prewarmed == BTBH_GPU_INVALID_ARGUMENT);
        assert(strstr(report.message, "production_model_unshadowed_soft.frag") != NULL);
        checks += 1;
    }
    /* A flagged KEEP_CASCADES_LOOK card under KEEP_HBAO (v2 set the bit before the twins) draws as unflagged, to the
       byte, making nothing the unflagged card's frame didn't (no twin, no distance pass), SDL's error left as the host
       set it, and the report's soft_fade_fallback_count counts it (1; 0 for the unflagged frame); a prewarm of the
       flagged scene after them makes nothing and counts it too. */
    {
        Setup setup = setup_default();
        setup.keep_look = true;
        setup.cascades = 1u;
        for (int which = 0; which < 2; ++which) {
            build_scene(&smoke, &setup, which == 0 ? CARD_PLAIN : CARD_FLAGGED, default_eye, 1.0f, 0.0f, &scene);
            if (which == 1) {
                before = creation_stats();
                SDL_SetError("the host's own error");
            }
            BTBHGPUSceneReport report;
            const BTBHGPUResult result = render_with(&smoke, &old, &scene, &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "missing twin (%d): %s\n", which, report.message);
            }
            assert(result == BTBH_GPU_OK);
            assert(report.soft_fade_fallback_count == (which == 1 ? 1u : 0u));
            if (which == 1) {
                assert(strcmp(SDL_GetError(), "the host's own error") == 0);
            }
            pictures[which] = read_texture(smoke.window, smoke.target);
        }
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        const BTBHGPUResult prewarmed = btbh_gpu_window_scene_prewarm_render_to_target(smoke.window, smoke.target,
            old.paths[0], old.paths[1], old.paths[2], old.paths[3], old.paths[4], old.paths[5], old.paths[6],
            old.paths[7], old.paths[8], old.paths[9], old.paths[10], SMOKE_SHADER_FORMAT, SIZE, SIZE,
            &scene.lighting, &scene.post, scene.batches, scene.batch_count, &report);
        if (prewarmed != BTBH_GPU_OK) {
            fprintf(stderr, "missing twin, prewarm: %s\n", report.message);
        }
        assert(prewarmed == BTBH_GPU_OK && report.soft_fade_fallback_count == 1u);
        expect_nothing_made(&before,
            "into a target, the flagged KEEP_CASCADES_LOOK card's frame and prewarm after the unflagged one's");
        const uint32_t twin_count = differing(pictures[0], pictures[1], TEXELS);
        printf("  the flagged KEEP_CASCADES_LOOK card under KEEP_HBAO drew as unflagged: %u pixels differ (counted in "
            "the frame's and the prewarm's reports)\n", twin_count);
        assert(twin_count == 0u);
        checks += 1;
        free(pictures[0]);
        free(pictures[1]);
    }
    /* The window's frames with analytic volumes and IN_VOLUMES: the unflagged card's two frames, then the flagged card's
       two, which make nothing more and draw the same. */
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    volumes.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
    volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL;
    volumes.near_distance = 0.5f;
    volumes.far_distance = 24.0f;
    volumes.slice_curve = 0.5f;
    volumes.global_albedo[0] = volumes.global_albedo[1] = volumes.global_albedo[2] = 1.0f;
    volumes.global_density = 0.08f;
    {
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        assert(btbh_gpu_window_scene_set_volumes(smoke.window, &volumes, &report) == BTBH_GPU_OK);
    }
    uint8_t *frames[2];
    for (int flagged = 0; flagged < 2; ++flagged) {
        Setup setup = setup_default();
        setup.in_volumes = true;
        build_scene(&smoke, &setup, flagged ? CARD_FLAGGED : CARD_PLAIN, default_eye, 1.0f, 0.0f, &scene);
        if (flagged) {
            before = creation_stats();
        }
        BTBHGPUSceneReport report;
        for (int frame = 0; frame < 2; ++frame) {
            memset(&report, 0, sizeof(report));
            const BTBHGPUResult result = smoke_present_instances(smoke.window,
                old.paths[0], old.paths[1], old.paths[2], old.paths[3], old.paths[4], old.paths[5], old.paths[6],
                old.paths[7], old.paths[8], old.paths[9], old.paths[10], SMOKE_SHADER_FORMAT, SIZE, SIZE,
                scene.camera.view_projection, scene.camera.right, scene.camera.up, scene.camera.position,
                &scene.lighting, &scene.post, &scene.instances[0][0], scene.instance_count, scene.instance_count,
                scene.batches, scene.batch_count, 0u, 0u, 0u, 255u, &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "missing, window (%d): %s\n", flagged, report.message);
            }
            assert(result == BTBH_GPU_OK);
            BTBHGPUTextureReport copied;
            memset(&copied, 0, sizeof(copied));
            assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, smoke.frame, &copied) == BTBH_GPU_OK);
        }
        frames[flagged] = read_texture(smoke.window, smoke.frame);
    }
    expect_nothing_made(&before, "the window's frames with IN_VOLUMES, the flagged card's after the unflagged one's");
    const uint32_t window_count = differing(frames[0], frames[1], TEXELS);
    printf("  the window's flagged IN_VOLUMES card drew as unflagged: %u pixels differ\n", window_count);
    assert(window_count == 0u);
    checks += 1;
    free(frames[0]);
    free(frames[1]);
    close_window(&smoke);
    /* Only the plain file missing (the volumes one there: a broken install): a fresh window's first flagged render into
       a target without IN_VOLUMES (the runtime's first look, in that frame) makes nothing more than the unflagged one
       and draws the same: no distance pass for a batch that can't fade. */
    {
        char from[2300];
        char to[2300];
        (void)snprintf(from, sizeof(from), "%s/production_model_unlit_soft_volumes.frag%s", copy.from,
            SMOKE_SHADER_EXTENSION);
        (void)snprintf(to, sizeof(to), "%s/production_model_unlit_soft_volumes.frag%s", copy.to,
            SMOKE_SHADER_EXTENSION);
        assert(SDL_CopyFile(from, to));
    }
    SmokeWindow half = open_window(device, SIZE, SIZE);
    for (int which = 0; which < 2; ++which) {
        Setup setup = setup_default();
        build_scene(&half, &setup, which == 0 ? CARD_PLAIN : CARD_FLAGGED, default_eye, 1.0f, 0.0f, &scene);
        if (which == 1) {
            before = creation_stats();
        }
        BTBHGPUSceneReport report;
        const BTBHGPUResult result = render_with(&half, &old, &scene, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "plain file missing (%d): %s\n", which, report.message);
        }
        assert(result == BTBH_GPU_OK);
        pictures[which] = read_texture(half.window, half.target);
    }
    expect_nothing_made(&before, "the plain file alone missing, the first flagged render's after the unflagged one's");
    const uint32_t half_count = differing(pictures[0], pictures[1], TEXELS);
    printf("  the plain file alone missing, the flagged card drew as unflagged: %u pixels differ\n", half_count);
    assert(half_count == 0u);
    checks += 1;
    free(pictures[0]);
    free(pictures[1]);
    close_window(&half);
    /* RFC 0037 (the review's R3): one twin missing (every file back but production_model_rc_unshadowed_soft): in a
       fresh window a flagged KEEP_CASCADES_LOOK card under KEEP_HBAO in an unshadowed frame draws as unflagged
       (counted), and then, in frames with the sun's shadow, whose twin is there, it fades: the distance pass counts the
       frame's own twin, not whether any is missing. */
    {
        static const char *const back[6] = {
            "production_model_unlit_soft", "production_model_soft", "production_model_2d_shadows_soft",
            "production_model_unshadowed_soft", "production_model_rc_soft", "production_model_rc_2d_shadows_soft"
        };
        for (int index = 0; index < 6; ++index) {
            char from[2300];
            char to[2300];
            (void)snprintf(from, sizeof(from), "%s/%s.frag%s", copy.from, back[index], SMOKE_SHADER_EXTENSION);
            (void)snprintf(to, sizeof(to), "%s/%s.frag%s", copy.to, back[index], SMOKE_SHADER_EXTENSION);
            assert(SDL_CopyFile(from, to));
        }
    }
    SmokeWindow part = open_window(device, SIZE, SIZE);
    {
        Setup setup = setup_default();
        setup.keep_look = true;
        setup.cascades = 1u;
        for (int which = 0; which < 2; ++which) {
            build_scene(&part, &setup, which == 0 ? CARD_PLAIN : CARD_FLAGGED, default_eye, 1.0f, 0.0f, &scene);
            BTBHGPUSceneReport report;
            const BTBHGPUResult result = render_with(&part, &old, &scene, &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "one twin missing (%d): %s\n", which, report.message);
            }
            assert(result == BTBH_GPU_OK && report.soft_fade_fallback_count == (which == 1 ? 1u : 0u));
            pictures[which] = read_texture(part.window, part.target);
        }
        const uint32_t part_count = differing(pictures[0], pictures[1], TEXELS);
        printf("  production_model_rc_unshadowed_soft alone missing, the unshadowed flagged card drew as unflagged: "
            "%u pixels differ\n", part_count);
        assert(part_count == 0u);
        checks += 1;
        free(pictures[0]);
        free(pictures[1]);
        setup.shadows = 1u;
        Triple triple;
        memset(&triple, 0, sizeof(triple));
        uint8_t **slots[3] = { &triple.floor, &triple.card, &triple.flagged };
        for (int which = 0; which < 3; ++which) {
            build_scene(&part, &setup, which == 0 ? CARD_NONE : (which == 1 ? CARD_PLAIN : CARD_FLAGGED), default_eye,
                1.0f, 0.0f, &scene);
            BTBHGPUSceneReport report;
            const BTBHGPUResult result = render_with(&part, &old, &scene, &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "one twin missing, the sun's shadow (%d): %s\n", which, report.message);
            }
            assert(result == BTBH_GPU_OK && report.soft_fade_fallback_count == 0u);
            *slots[which] = read_texture(part.window, part.target);
        }
        const SmokeCamera camera = look_at(default_eye, (const float[3]){ 0.0f, 0.0f, 0.0f }, 0.9f, 1.0f);
        const FadeResult result = compare_fade(triple.floor, triple.card, triple.flagged, &camera, SIZE, SIZE, 0,
            (int)SIZE, 0.0f, FADE, 0.03f);
        expect_fade(&result, "production_model_rc_unshadowed_soft alone missing, the sun's shadow: it fades", 0.04f);
        assert(result.whole_differ == 0u && result.off_differ == 0u);
        checks += 1;
        free_triple(&triple);
    }
    close_window(&part);
    /* (The copies go, and their folder: whatever is in it. Not a check: what stays is named, and the next run of this
       mode removes it.) */
    uint32_t removed = 0u;
    if (remove_folder(copy.to, &removed)) {
        printf("  the %u copies and their folder removed\n", removed);
    } else {
        printf("  %u of the %u copies removed; the rest left behind (above)\n", removed, copy.copied);
    }
}

/* ------------------------------------------------------------------------------------------------- runs */

/* Three cards in a row: two flagged ones of one material (a run), then an unflagged one of the same material; and the
   same scene with every card in its own place against the unflagged scene: the flagged cards fade, the third doesn't.
   As fast unlit cards, and (RFC 0037) as KEEP_CASCADES_LOOK cards under KEEP_HBAO, whose run is a _soft twin's (the
   continued draw pushes no block of its own). */
static void check_runs_of(SmokeWindow *smoke, bool keep_look);

static void check_runs(SmokeWindow *smoke) {
    puts("runs:");
    check_runs_of(smoke, false);
    check_runs_of(smoke, true);
}

static void check_runs_of(SmokeWindow *smoke, bool keep_look) {
    static Scene scene;
    Setup setup = setup_default();
    setup.keep_look = keep_look;
    setup.cascades = keep_look ? 1u : 0u;
    uint8_t *pictures[2];
    for (int flagged = 0; flagged < 2; ++flagged) {
        build_scene(smoke, &setup, CARD_PLAIN, default_eye, 1.0f, -2.0f, &scene);
        BTBHGPUSceneGeometryBatch card = scene.batches[1];
        const uint8_t unflagged = (uint8_t)(card.flags2 & ~BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE);
        card.flags2 = (uint8_t)(unflagged | (flagged ? BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE : 0u));
        scene.batches[1] = card;
        card.first_instance = add_instance(&scene, 0.0f, 0.0f, 0.0f, 1.0f);
        scene.batches[scene.batch_count++] = card;
        card.flags2 = unflagged;
        card.first_instance = add_instance(&scene, 2.0f, 0.0f, 0.0f, 1.0f);
        scene.batches[scene.batch_count++] = card;
        char name[32];
        (void)snprintf(name, sizeof(name), "runs-%d-%d", keep_look ? 1 : 0, flagged);
        pictures[flagged] = render(smoke, &scene, name);
    }
    /* Each flagged card on its own (at x -2, which starts the run, and at x 0, which continues it) faded in its band and
       nowhere else; the unflagged card (at x 2, where the middle card doesn't reach) and everything else the same. */
    const SmokeCamera camera = look_at(default_eye, (const float[3]){ 0.0f, 0.0f, 0.0f }, 0.9f, 1.0f);
    static const float flagged_x[2] = { -2.0f, 0.0f };
    uint32_t faded[2] = { 0u, 0u };
    uint32_t outside_band = 0u;
    uint32_t elsewhere = 0u;
    for (int py = 0; py < (int)SIZE; ++py) {
        for (int px = 0; px < (int)SIZE; ++px) {
            const size_t at = ((size_t)py * SIZE + (size_t)px) * 4u;
            const bool differs = memcmp(&pictures[0][at], &pictures[1][at], 4u) != 0;
            int on = -1;
            float f = 0.0f;
            float gap = 0.0f;
            for (int which = 0; which < 2 && on < 0; ++which) {
                if (cpu_fade(&camera, px, py, SIZE, SIZE, flagged_x[which], -0.05f, FADE, &f, &gap)) {
                    on = which;
                }
            }
            if (on < 0) {
                elsewhere += differs ? 1u : 0u;
            } else if (differs) {
                faded[on] += 1u;
                outside_band += gap > FADE + 0.05f ? 1u : 0u;
            }
        }
    }
    printf("  %s: two flagged cards in a run, one unflagged after them: %u and %u pixels fade (the run's first and the "
        "card that continues it), %u outside their bands, %u differ elsewhere\n",
        keep_look ? "KEEP_CASCADES_LOOK under KEEP_HBAO (a _soft twin)" : "fast unlit", faded[0], faded[1],
        outside_band, elsewhere);
    assert(faded[0] > 40u && faded[1] > 40u && outside_band == 0u && elsewhere == 0u);
    checks += 1;
    free(pictures[0]);
    free(pictures[1]);
}

/* ------------------------------------------------------------------------------------------------- depth debug */

static void set_env(const char *name, const char *value) {
    SDL_Environment *environment = SDL_GetEnvironment();
    if (value == NULL) {
        assert(SDL_UnsetEnvironmentVariable(environment, name));
    } else {
        assert(SDL_SetEnvironmentVariable(environment, name, value, true));
    }
}

/* The depth debug switches' four states: neither, BTBH_GPU_DEBUG_DEPTH_SPLIT, BTBH_GPU_DEBUG_DEPTH_NO_CYCLE, both (with
   a trailing CR LF, and a space and a tab, which the switches ignore). */
enum { DEPTH_STATES = 4 };

static void set_depth_state(int state) {
    static const char *const split_values[DEPTH_STATES] = { NULL, "1", NULL, "1\r\n" };
    static const char *const no_cycle_values[DEPTH_STATES] = { NULL, NULL, "1", "1 \t" };
    set_env("BTBH_GPU_DEBUG_DEPTH_SPLIT", split_values[state]);
    set_env("BTBH_GPU_DEBUG_DEPTH_NO_CYCLE", no_cycle_values[state]);
}

/* v2's x-ray icon: the card (unlit, see-through, straight alpha, LESS_EQUAL, cull none, a billboard) through the floor,
   and right after it an x-ray copy of the same instance at alpha 0.6 with GREATER, which draws where the floor hides
   the card. With `grouped`, the test's directions: card A (LESS_EQUAL) at x -1.2 and card B (LESS) at x 1.2, their
   x-rays (GREATER, GREATER_EQUAL), then a small card C (ALWAYS) above them: 2 splits (LESS -> GREATER, GREATER_EQUAL ->
   ALWAYS), where the plain icon makes 1. `xray` false leaves the x-rays out. */
static void build_xray(const SmokeWindow *smoke, bool grouped, bool xray, const float eye[3], float aspect,
    Scene *scene) {
    Setup setup = setup_default();
    setup.blend = BTBH_GPU_SCENE_BLEND_ALPHA;
    setup.transparency = 1u;
    build_scene(smoke, &setup, CARD_PLAIN, eye, aspect, grouped ? -1.2f : 0.0f, scene);
    const BTBHGPUSceneGeometryBatch card = scene->batches[1];
    BTBHGPUSceneGeometryBatch second = card;
    if (grouped) {
        second.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
        second.first_instance = add_instance(scene, 1.2f, 0.0f, 0.0f, 1.0f);
        scene->batches[scene->batch_count++] = second;
    }
    if (xray) {
        BTBHGPUSceneGeometryBatch copy = card;
        copy.depth_compare = BTBH_GPU_SCENE_DEPTH_GREATER;
        copy.albedo_alpha = level_byte(0.6f);
        scene->batches[scene->batch_count++] = copy;
        if (grouped) {
            copy.depth_compare = BTBH_GPU_SCENE_DEPTH_GREATER_EQUAL;
            copy.first_instance = second.first_instance;
            scene->batches[scene->batch_count++] = copy;
        }
    }
    if (grouped) {
        BTBHGPUSceneGeometryBatch top = card;
        top.depth_compare = BTBH_GPU_SCENE_DEPTH_ALWAYS;
        top.first_instance = add_instance(scene, 0.0f, 1.4f, 0.0f, 0.3f);
        scene->batches[scene->batch_count++] = top;
    }
}

/* 0.39.0, the depth debug switches (for v2's x-ray icon on the Adreno 650): BTBH_GPU_DEBUG_DEPTH_SPLIT ends the
   see-through pass before a batch whose depth test faces another way and begins another (the window's count,
   btbh_gpu_window_scene_depth_split_count, says how many times); BTBH_GPU_DEBUG_DEPTH_NO_CYCLE begins the depth
   attachments without cycling. Neither changes a byte. Into a target and as window frames: the icon (1 split) and the
   grouped directions (2), each switch state the unset frame's bytes; the x-ray draws (the frame without it differs). */
static void check_depth_split(SmokeWindow *smoke) {
    puts("depth debug switches (BTBH_GPU_DEBUG_DEPTH_SPLIT, BTBH_GPU_DEBUG_DEPTH_NO_CYCLE):");
    static Scene scene;
    for (int window_frame = 0; window_frame < 2; ++window_frame) {
        for (int grouped = 0; grouped < 2; ++grouped) {
            const uint32_t expected = grouped ? 2u : 1u;
            uint8_t *pictures[DEPTH_STATES];
            for (int state = 0; state < DEPTH_STATES; ++state) {
                set_depth_state(state);
                build_xray(smoke, grouped != 0, true, default_eye, 1.0f, &scene);
                char name[64];
                (void)snprintf(name, sizeof(name), "depth-%s-%s-%d", window_frame ? "present" : "target",
                    grouped ? "grouped" : "icon", state);
                pictures[state] = window_frame ? present(smoke, &scene, 1u, name, 0xffu) : render(smoke, &scene, name);
                const uint32_t splits = btbh_gpu_window_scene_depth_split_count(smoke->window);
                const bool split = state == 1 || state == 3;
                const uint32_t differ = differing(pictures[0], pictures[state], TEXELS);
                printf("  %s, %s, split %s, no cycle %s: %u splits, %u pixels differ from the unset frame\n",
                    window_frame ? "window frame" : "into a target", grouped ? "grouped directions" : "the icon",
                    split ? "on" : "off", state >= 2 ? "on" : "off", splits, differ);
                assert(splits == (split ? expected : 0u));
                assert(differ == 0u);
                checks += 1;
            }
            set_depth_state(0);
            if (!window_frame) {
                /* (The x-rays draw: the frame without them differs, under the floor.) */
                build_xray(smoke, grouped != 0, false, default_eye, 1.0f, &scene);
                uint8_t *without =
                    render(smoke, &scene, grouped ? "depth-target-grouped-no-xray" : "depth-target-icon-no-xray");
                const uint32_t xray_pixels = differing(pictures[0], without, TEXELS);
                printf("    the x-rays draw: %u pixels differ from the frame without them\n", xray_pixels);
                assert(xray_pixels > 100u);
                checks += 1;
                free(without);
            }
            for (int state = 0; state < DEPTH_STATES; ++state) {
                free(pictures[state]);
            }
        }
    }
}

/* Two views (present_views; the left camera low, the right one high), each the icon at x -1.6 and 1.6: the pass holds
   both views, so the 4 see-through batches split 3 times in each and once between them (7), the unset frame's bytes in
   each state. */
static void check_depth_split_views(SmokeWindow *smoke) {
    puts("depth debug switches, two views (present_views):");
    static Scene scene;
    const float eyes[2][3] = { { 0.0f, 1.2f, 5.0f }, { 0.0f, 2.4f, 4.4f } };
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    SmokeCamera cameras[2];
    for (int view = 0; view < 2; ++view) {
        cameras[view] = look_at(eyes[view], centre, 0.9f, (float)VIEWS_WIDTH / (float)SIZE);
    }
    uint8_t *pictures[DEPTH_STATES];
    for (int state = 0; state < DEPTH_STATES; ++state) {
        set_depth_state(state);
        Setup setup = setup_default();
        setup.blend = BTBH_GPU_SCENE_BLEND_ALPHA;
        build_scene(smoke, &setup, CARD_PLAIN, eyes[0], (float)VIEWS_WIDTH / (float)SIZE, -1.6f, &scene);
        BTBHGPUSceneGeometryBatch card = scene.batches[1];
        BTBHGPUSceneGeometryBatch copy = card;
        copy.depth_compare = BTBH_GPU_SCENE_DEPTH_GREATER;
        copy.albedo_alpha = level_byte(0.6f);
        scene.batches[scene.batch_count++] = copy;
        card.first_instance = add_instance(&scene, 1.6f, 0.0f, 0.0f, 1.0f);
        copy.first_instance = card.first_instance;
        scene.batches[scene.batch_count++] = card;
        scene.batches[scene.batch_count++] = copy;
        BTBHGPUSceneView views[2];
        memset(views, 0, sizeof(views));
        for (int view = 0; view < 2; ++view) {
            memcpy(views[view].view_projection, cameras[view].view_projection, sizeof(views[view].view_projection));
            memcpy(views[view].right, cameras[view].right, sizeof(views[view].right));
            memcpy(views[view].up, cameras[view].up, sizeof(views[view].up));
            memcpy(views[view].position, cameras[view].position, sizeof(views[view].position));
        }
        views[0].clip[0] = -1.0f;
        views[0].clip[2] = (float)SIZE;
        views[1].clip[0] = 1.0f;
        views[1].clip[2] = -(float)SIZE;
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        BTBHGPUSceneViewReport view_reports[2];
        const BTBHGPUResult result = btbh_gpu_window_scene_present_views(smoke->window,
            shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3],
            shaders.paths[4], shaders.paths[5], shaders.paths[6], shaders.paths[7],
            shaders.paths[8], shaders.paths[9], shaders.paths[10],
            SMOKE_SHADER_FORMAT, VIEWS_WIDTH, SIZE, views, 2u, &scene.lighting, &scene.post,
            &scene.instances[0][0], scene.instance_count, scene.instance_count, scene.batches, NULL, NULL,
            scene.batch_count, 0u, 0u, 0u, 255u, view_reports, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "depth views: %s\n", report.message);
        }
        assert(result == BTBH_GPU_OK);
        BTBHGPUTextureReport copied;
        memset(&copied, 0, sizeof(copied));
        assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
        pictures[state] = read_texture(smoke->window, smoke->frame);
        char name[32];
        (void)snprintf(name, sizeof(name), "depth-views-%d", state);
        dump(name, pictures[state], VIEWS_WIDTH, SIZE);
        const uint32_t splits = btbh_gpu_window_scene_depth_split_count(smoke->window);
        const bool split = state == 1 || state == 3;
        const uint32_t differ = differing(pictures[0], pictures[state], VIEWS_WIDTH * SIZE);
        printf("  split %s, no cycle %s: %u splits, %u pixels differ from the unset frame\n", split ? "on" : "off",
            state >= 2 ? "on" : "off", splits, differ);
        assert(splits == (split ? 7u : 0u));
        assert(differ == 0u);
        checks += 1;
    }
    set_depth_state(0);
    for (int state = 0; state < DEPTH_STATES; ++state) {
        free(pictures[state]);
    }
}

/* Under FSR 3 (window frames, its reactive mask the see-through pass's second target), 2 still frames in a fresh window
   for each state: the icon's frames the unset state's bytes, 1 split a frame with the switch. */
static void check_depth_split_fsr3(BTBHGPUDevice *device) {
    puts("depth debug switches under FSR 3 (window frames):");
    static Scene scene;
    uint8_t *pictures[DEPTH_STATES];
    for (int state = 0; state < DEPTH_STATES; ++state) {
        set_depth_state(state);
        SmokeWindow fresh = open_window(device, SIZE, SIZE);
        Setup setup = setup_default();
        setup.blend = BTBH_GPU_SCENE_BLEND_ALPHA;
        setup.upscale = (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3;
        build_scene(&fresh, &setup, CARD_PLAIN, default_eye, 1.0f, 0.0f, &scene);
        BTBHGPUSceneGeometryBatch copy = scene.batches[1];
        copy.depth_compare = BTBH_GPU_SCENE_DEPTH_GREATER;
        copy.albedo_alpha = level_byte(0.6f);
        scene.batches[scene.batch_count++] = copy;
        char name[32];
        (void)snprintf(name, sizeof(name), "depth-fsr3-%d", state);
        pictures[state] = present(&fresh, &scene, 2u, name,
#if defined(__APPLE__)
            0xffu
#else
            (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3
#endif
        );
        const uint32_t splits = btbh_gpu_window_scene_depth_split_count(fresh.window);
        const bool split = state == 1 || state == 3;
        const uint32_t differ = differing(pictures[0], pictures[state], TEXELS);
        printf("  split %s, no cycle %s: %u splits, %u pixels differ from the unset frame\n", split ? "on" : "off",
            state >= 2 ? "on" : "off", splits, differ);
        assert(splits == (split ? 1u : 0u));
        assert(differ == 0u);
        checks += 1;
        close_window(&fresh);
    }
    set_depth_state(0);
    for (int state = 0; state < DEPTH_STATES; ++state) {
        free(pictures[state]);
    }
}

/* ------------------------------------------------------------------------------------------------ the bench */

/* RFC 0037: what the scene files' _soft twins cost a flagged batch, at 1920 x 1080 into a target: eight screen-filling
   layers seen from above a floor (LESS_EQUAL, so each shades every pixel), each fading over 8 units (every pixel in its
   band: the fade's whole arithmetic and its branch), unflagged against flagged, in interleaved turns of 20 frames:
   KEEP_CASCADES_LOOK cards (unlit, premultiplied) under additive cascades with KEEP_HBAO (tier Low, not invalidated:
   the flagged frame runs the distance pass too), and REFRACT layers (a bend of 6 with its flow, dispersion and lines;
   the distance pass runs for both). The difference over eight is the cost per screen of flagged surface. */
#define BENCH_ROUNDS 10
#define BENCH_WARM_FRAMES 3
#define BENCH_FRAMES 20
#define BENCH_LAYERS 8u
#define BENCH_WIDTH 1920u
#define BENCH_HEIGHT 1080u

typedef struct BenchConfig {
    const char *name;
    bool refract;
    bool flagged;
    double times[BENCH_ROUNDS];
    uint32_t sample_count;
} BenchConfig;

static int compare_doubles(const void *left, const void *right) {
    const double a = *(const double *)left;
    const double b = *(const double *)right;
    return a < b ? -1 : (a > b ? 1 : 0);
}

static void bench_turn(SmokeWindow *smoke, BenchConfig *config, BTBHGPUTexture *target) {
    static Scene scene;
    Setup setup = setup_default();
    setup.refract = config->refract;
    setup.keep_look = !config->refract;
    setup.cascades = config->refract ? 0u : 1u;
    setup.fade = 8.0f;
    const float eye[3] = { 0.0f, 6.0f, 3.0f };
    build_scene(smoke, &setup, CARD_NONE, eye, (float)BENCH_WIDTH / (float)BENCH_HEIGHT, 0.0f, &scene);
    scene.post.radiance_cascades.invalidate = 0u;
    /* (The floor spans the view; the layers stand 2 units in front of the camera, 2 units half wide: past the screen's
       edges.) */
    scene.instances[scene.batches[0].first_instance][0] = 40.0f;
    scene.instances[scene.batches[0].first_instance][10] = 40.0f;
    float forward[3] = { -eye[0], -eye[1], -eye[2] };
    normalize3(forward);
    const uint32_t layer_instance = add_instance(&scene, eye[0] + 2.0f * forward[0], eye[1] + 2.0f * forward[1],
        eye[2] + 2.0f * forward[2], 2.0f);
    for (uint32_t layer = 0u; layer < BENCH_LAYERS; ++layer) {
        BTBHGPUSceneGeometryBatch batch = card_batch(smoke, &setup, config->flagged ? CARD_FLAGGED : CARD_PLAIN);
        batch.first_instance = layer_instance;
        if (config->refract) {
            batch.surface_parameters0[0] = 6.0f;
            batch.surface_parameters0[1] = 0.3f;
            batch.surface_parameters0[2] = 1.0f;
            batch.surface_parameters0[3] = 1.0f;
            batch.surface_parameters1[1] = 0.5f;
            batch.surface_time = 1.5f;
        } else {
            batch.albedo_alpha = level_byte(0.25f);
        }
        scene.batches[scene.batch_count++] = batch;
    }
    SDL_GPUDevice *device = smoke->window->device->gpu;
    uint64_t started = 0u;
    for (int frame = 0; frame < BENCH_WARM_FRAMES + BENCH_FRAMES; ++frame) {
        if (frame == BENCH_WARM_FRAMES) {
            (void)SDL_WaitForGPUIdle(device);
            started = SDL_GetTicksNS();
        }
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        const BTBHGPUResult rendered = btbh_gpu_window_scene_render_to_target(
            smoke->window, target,
            shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3],
            shaders.paths[4], shaders.paths[5], shaders.paths[6], shaders.paths[7],
            shaders.paths[8], shaders.paths[9], shaders.paths[10],
            SMOKE_SHADER_FORMAT, BENCH_WIDTH, BENCH_HEIGHT,
            scene.camera.view_projection, scene.camera.right, scene.camera.up, scene.camera.position,
            &scene.lighting, &scene.post, &scene.instances[0][0], scene.instance_count, scene.instance_count,
            scene.batches, NULL, NULL, scene.batch_count, 0u, 0u, 0u, 255u, &report);
        if (rendered != BTBH_GPU_OK) {
            fprintf(stderr, "bench: %s\n", report.message);
        }
        assert(rendered == BTBH_GPU_OK);
    }
    (void)SDL_WaitForGPUIdle(device);
    if (config->sample_count < BENCH_ROUNDS) {
        config->times[config->sample_count++] = (double)(SDL_GetTicksNS() - started) / 1.0e6 / BENCH_FRAMES;
    }
}

static void bench_soft(SmokeWindow *smoke) {
    const char *device_name = SDL_GetStringProperty(
        SDL_GetGPUDeviceProperties(smoke->window->device->gpu), SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown");
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    BTBHGPUTexture *target = btbh_gpu_window_render_target_create(smoke->window, BENCH_WIDTH, BENCH_HEIGHT,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(target != NULL);
    BenchConfig configs[4];
    memset(configs, 0, sizeof(configs));
    configs[0] = (BenchConfig){ .name = "KEEP_CASCADES_LOOK, unflagged" };
    configs[1] = (BenchConfig){ .name = "KEEP_CASCADES_LOOK, flagged", .flagged = true };
    configs[2] = (BenchConfig){ .name = "REFRACT, unflagged", .refract = true };
    configs[3] = (BenchConfig){ .name = "REFRACT, flagged", .refract = true, .flagged = true };
    for (int round = 0; round < BENCH_ROUNDS; ++round) {
        for (uint32_t index = 0u; index < 4u; ++index) {
            /* (Each round in another order: the pairs' turns alternate which goes first.) */
            const uint32_t pick = round % 2 == 0 ? index : (index ^ 1u);
            bench_turn(smoke, &configs[pick], target);
        }
    }
    printf("bench on %s, %ux%u into a target, %u screen-filling layers each fading over 8 units, %d turns of %d "
        "frames:\n", device_name, BENCH_WIDTH, BENCH_HEIGHT, BENCH_LAYERS, BENCH_ROUNDS, BENCH_FRAMES);
    double fastest[4];
    double median[4];
    for (uint32_t index = 0u; index < 4u; ++index) {
        BenchConfig *config = &configs[index];
        qsort(config->times, config->sample_count, sizeof(config->times[0]), compare_doubles);
        fastest[index] = config->times[0];
        median[index] = config->times[config->sample_count / 2u];
        printf("  %-32s fastest %7.3f ms, median %7.3f ms a frame\n", config->name, fastest[index], median[index]);
    }
    printf("  per screen of flagged surface (the difference over %u), fastest (median): KEEP_CASCADES_LOOK %+.4f ms "
        "(%+.4f; the frame %+.4f with the distance pass), REFRACT %+.4f ms (%+.4f)\n", BENCH_LAYERS,
        (fastest[1] - fastest[0]) / BENCH_LAYERS, (median[1] - median[0]) / BENCH_LAYERS, fastest[1] - fastest[0],
        (fastest[3] - fastest[2]) / BENCH_LAYERS, (median[3] - median[2]) / BENCH_LAYERS);
    (void)fflush(stdout);
    btbh_gpu_texture_destroy(target);
}

/* ------------------------------------------------------------------------------------------------ main */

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
    const bool runs_verify = smoke_runs_verify_requested();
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
    SmokeWindow smoke = open_window(device, SIZE, SIZE);
    /* RFC 0037: BTBH_SMOKE_BENCH=soft, the bench alone (a timed run holds the machine's lock only while it measures);
       =1, after the checks. */
    const char *bench = SDL_getenv("BTBH_SMOKE_BENCH");
    if (bench != NULL && strcmp(bench, "soft") == 0) {
        bench_soft(&smoke);
        close_window(&smoke);
        btbh_gpu_device_destroy(device);
        puts("btbh_gpu_scene_soft_fade_smoke: the bench alone");
        return 0;
    }
    check_blends(&smoke);
    check_lit_curve(&smoke);
    check_ignored(&smoke);
    check_twins(&smoke);
    check_twins_cel(&smoke);
    check_shapes(&smoke);
    check_fog(&smoke);
    check_runs(&smoke);
    check_volumes(&smoke);
    check_depth_split(&smoke);
    smoke_check_runs_verify(smoke.window, "btbh_gpu_scene_soft_fade_smoke", runs_verify);
    close_window(&smoke);
    {
        SmokeWindow views = open_window(device, VIEWS_WIDTH, SIZE);
        check_views(&views);
        check_depth_split_views(&views);
        close_window(&views);
    }
    check_upscalers(device);
    check_depth_split_fsr3(device);
    check_prewarm(device);
    check_twins_prewarm(device);
    check_missing(device);
    if (bench != NULL && strcmp(bench, "1") == 0) {
        SmokeWindow bench_window = open_window(device, SIZE, SIZE);
        bench_soft(&bench_window);
        close_window(&bench_window);
    }
    btbh_gpu_device_destroy(device);
    printf("btbh_gpu_scene_soft_fade_smoke: %d checks passed\n", checks);
    return 0;
}
