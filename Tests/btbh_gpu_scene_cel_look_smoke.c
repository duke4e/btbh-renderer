/* RFC 0036 phase 1 (0.44.0): the cel look (btbh_gpu_window_scene_set_cel_look), rendered into a target and read back
 * (hidden windows, a debug device).
 *
 * - Off: a window that never set a look, the look NULL, flags 0 (every other field set) and GRADE with its four values
 *   0 draw the same frames byte for byte; with BTBH_CEL_BASELINE_SHADER_DIR=<dir> (0.43.0's compiled shaders) the same
 *   as those shaders draw them (in another window, whose pipelines are made from them).
 * - The bands: a white sphere lit by the sun alone (no ambient; SPECULAR at strength 0, so no highlight) shows three
 *   flat levels with three bands and two with two, in clusters of the dither's level; without the look its shading is
 *   smooth (its three largest clusters cover less than half of it).
 * - The highlight: SPECULAR at strength 4 draws one disc (one connected region over the lit band), flat inside.
 * - The exclusions: a plane under the sun's shadow with WATER, PIXEL_WATER, GLINTS, ICE, unlit, see-through,
 *   refracting, a glass and a lamp-lens detail, a water flow and BTBH_GPU_SCENE_BATCH_NO_CEL draws byte for byte as
 *   with the look off under every shading item; the plain lit plane does not. (The particles and the FX cards draw with
 *   their own files, which the look leaves byte for byte as 0.43.0's.)
 * - NO_CEL on every batch of a street (a plane, a sphere, a box) draws as the look off, under every family of scene
 *   files (unshadowed, the sun's shadow, the omni's, the cascades, a cover, the height fade, a depth prepass: the
 *   prepassed twins, and the prepass with the height fade: the EQUAL twins), where the shading items change the frame;
 *   a lean frame (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS) ignores the shading items.
 * - GRADE: the posterize leaves every pixel's largest channel at one of its levels (4 and 6: 1/n .. 1, and 0 for black
 *   alone; within the dither's level); vibrance 1 leaves a grey scene grey (within a level) and saturates a coloured
 *   one. Through the LUT and tilt-shift twins (an identity LUT, PBR Neutral and Reinhard, with and without tilt-shift):
 *   the vibrance applied once (the chroma's gain with the table as without it), grey kept, the posterize's levels.
 * - AO_STEPS acts on the HBAO's and the SSAO's resolves (2 steps: the frames differ from those without it; 1 step:
 *   byte for byte the same look's frame with the occlusion off).
 * - Two views through btbh_gpu_window_scene_present_views (the window's frame copied out): NO_CEL on every batch as the
 *   look off where the shading changes the frame; AO_STEPS through the views' resolve twins, as in one view.
 * - The sun fading out (B1): under SHADOW_TINT the sun's energy ramps to 0 without a jump (1e-3, 1e-4 and 0 within a
 *   level of each other); at 0 the tint is still where the sun's shadow and back faces put it.
 * - The tone fields with Reinhard and ACES are ignored (decision 21): the frames as with them at 0 (present and
 *   prewarm); GRADE with the tone fields alone draws the look-off frame there; a refused setter (INK) keeps the look it
 *   had; the prewarm takes the look.
 * - HDR output (simulated scRGB, a shown window): the posterize's levels at P = 1; at P = 1000 / 203 every pixel the
 *   lift leaves keeps its P = 1 value and the highlights are lifted, after the posterize.
 * - The two sets of pipelines (decision 19), with the shading items, GRADE and AO_STEPS (the SSAO, then the HBAO), on
 *   the street with a see-through, an unlit, a prepassed, a faded, a prepassed faded, a skinned and a lifted batch: a
 *   fresh window's prewarm with the look off makes the plain files' alone (a prewarm with the look then makes the
 *   _cel twins': the scene files', the post tail's and the resolve's); with BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS
 *   it makes both, so the prewarm with the look after it makes nothing; the frames with the look off and on after
 *   either make nothing; a lean prewarm with the bit after them makes the lean files', no scene twin;
 *   prewarm_flags bit 4 is refused.
 * - A twin only for a batch the look shades (decision 23, 0.45.0): in a fresh window each of the exclusions' planes
 *   but the lit one, prewarmed with the look off and without the bit, makes no pipeline and loads no shader in a
 *   prewarm and a frame with the shading items; the lit plane after them makes its twin. (With 0.44.0's routing the
 *   first plane makes its twin: the check fails.)
 * - The highlight and roughness (decision 24, 0.45.0): on the sun-lit sphere, roughness 0.3 draws the same frame with
 *   specular_roughness 0 (0.5) and 1 (every roughness at full, 0.44.0's highlight); at roughness 0.8 the disc keeps
 *   under 0.4 of its light over the lit band with the knee at 0.5 (the lobe's peak: (0.5 / 0.8)^4 = 0.15), more than 0.
 * - The wet sheen (decision 24): a GROUND plane wet (surface_wetness 1) under the sun's mirror image keeps at least
 *   half its sheen's pixels (40 levels over the median) with SPECULAR at strength 0 and 4 against the GGX highlights;
 *   dry, strength 0 draws no highlight (0.44.0 drew none wet either: the check fails with its twins). Under a cover the
 *   share is the cover's: a dark snow over every level face draws no sheen at strength 0 and the same frame over the
 *   wet plane as over the dry one; MUD's puddles keep a sheen at strength 0 on the dry plane, none without the edge
 *   noise (7f06c85cc's twins fail both).
 * - The wet ground (0.50.0, btbh_gpu_window_scene_set_wet_ground): zeroed it draws as none to the byte; mirror_limit
 *   takes the sun's sheen off the soaked plane in the full shader, under the look and in the lean tier, and leaves a
 *   lamp's to the byte; the darkenings show on dry ground, the puddles' in places, never off the ground's details.
 * - The face normal (decision 25): two bands with their threshold at the ground's N.L; a normal-mapped plane (normal
 *   detail 1) and tiles whose vertex normals lean (normal detail 0, v2's kit) spread over 40 levels without
 *   BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL and under 5 with it, the same at either normal detail, without a
 *   shadow, with the sun's and at a tenth of the size (a pixel 0.0036 units wide; 7f06c85cc's twins fall back to the
 *   tiles' leaning normals there); the bit is ignored without a look and with NO_CEL; an unknown flags3 bit is refused.
 * - The rim with the sun (decision 26): rim_sun_energy at the frame's sun draws the frame of 0; at twice it a rim
 *   between none and full; at a sun of 0 the frame without RIM, where 0 keeps the rim.
 * - BTBH_SMOKE_BENCH=1 (after the checks; =cel, the bench alone): eight coplanar screen-filling lit layers
 *   (LESS_EQUAL: every layer shades every pixel) under the sun's soft shadow at 1920x1080 and 960x600, PBR Neutral, the
 *   look off, on (the starting set) and (with the baseline shaders) off through those, and on through them too when
 *   they hold the _cel twins (another build's twins against these), in interleaved turns of 20 frames: the difference
 *   over eight is the cost per screen of lit surface. BTBH_CEL_BENCH_LAYERS=1..8 draws fewer layers
 *   (the frame's post tail weighs more), BTBH_CEL_BENCH_AO=1 or 2 adds the SSAO or the HBAO (their resolves),
 *   BTBH_CEL_BENCH_NO_CEL=1 or 2 marks every other layer or every layer NO_CEL (batches the look leaves alone, which
 *   since 0.45.0 draw with their full files: decision 23), BTBH_CEL_BENCH_FACE=1 marks every layer
 *   FLAGS3_CEL_FACE_NORMAL, BTBH_CEL_BENCH_WET=1 wets the frame (surface_wetness 1, every layer GROUND) and
 *   BTBH_CEL_BENCH_NO_SPECULAR=1 draws the starting set without SPECULAR (v2's looks leave it off).
 * - BTBH_CEL_LOOK_DUMP=<dir> writes the pictures.
 *
 * It needs a GPU and the production shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMOKE_SKIP 77
#define TARGET_SIZE 160u
#define TEXELS (TARGET_SIZE * TARGET_SIZE)
#define FLOATS 24u
#define MAX_BATCHES 12u
#define MAX_INSTANCES 12u
#define PLANE_HALF 6.0f
#define PLANE_QUADS 24u
#define TEXTURE_PER_WORLD 0.25f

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

static void shader_set_in(ShaderSet *set, const char *directory) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(set->paths[index], sizeof(set->paths[index]), "%s/%s%s", directory, shader_names[index],
            SMOKE_SHADER_EXTENSION);
    }
}

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    ShaderSet shaders;
    BTBHGPUTexture *target;
    BTBHGPUTexture *albedo;             /* sRGB noise */
    BTBHGPUTexture *normal;             /* unit normals, tilted up to about 20 degrees */
    BTBHGPUTexture *flow;               /* a 4 x 4 water flow map that moves nothing (a 0) */
    BTBHGPUCustomMesh *plane;
    BTBHGPUCustomMesh *tiles;           /* the plane with its vertex normals leaning (v2's kit tiles) */
    BTBHGPUCustomMesh *sphere;
    BTBHGPUCustomMesh *box;
    BTBHGPUTexture *lut;                /* the identity table (512 x 512, 64 tiles of 64 x 64) */
    BTBHGPUTexture *copied;             /* the window's frame copied out (present_views), the window's size */
    uint32_t width;                     /* the window's drawable size */
    uint32_t height;
} SmokeWindow;

/* ------------------------------------------------------------------------------------------------ maths */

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

/* Column-major, right-handed, depth 0..1; `projection` NULL: a perspective one of fov_y and aspect. */
static SmokeCamera look_at(const float eye[3], const float centre[3], float fov_y, float aspect,
    const float *projection) {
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
    if (projection != NULL) {
        multiply(projection, view, camera.view_projection);
    } else {
        const float near_plane = 0.1f;
        const float far_plane = 80.0f;
        const float h = 1.0f / tanf(0.5f * fov_y);
        const float r = far_plane / (near_plane - far_plane);
        const float perspective[16] = {
            h / aspect, 0.0f, 0.0f, 0.0f,
            0.0f, h, 0.0f, 0.0f,
            0.0f, 0.0f, r, -1.0f,
            0.0f, 0.0f, r * near_plane, 0.0f,
        };
        multiply(perspective, view, camera.view_projection);
    }
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(camera.position));
    return camera;
}

static uint32_t smoke_random(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8u;
}

/* ------------------------------------------------------------------------------------------------ textures */

static BTBHGPUTexture *texture_from(BTBHGPUWindow *window, const uint8_t *pixels, uint32_t size,
    BTBHGPUTextureFilter filter, BTBHGPUTextureWrap wrap, BTBHGPUTextureColorSpace color_space) {
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, size, size,
        filter == BTBH_GPU_TEXTURE_FILTER_TRILINEAR ? 1u : 0u, filter, wrap, color_space, &report);
    if (texture == NULL) {
        fprintf(stderr, "texture: %s\n", report.message);
    }
    assert(texture != NULL);
    return texture;
}

/* 64 x 64 noise, each channel low..low + span - 1, alpha 255. */
static BTBHGPUTexture *noise_texture(BTBHGPUWindow *window, uint32_t seed, uint8_t low, uint8_t span) {
    uint8_t pixels[64u * 64u * 4u];
    uint32_t state = seed;
    for (size_t i = 0u; i < sizeof(pixels); ++i) {
        pixels[i] = (i % 4u) == 3u ? 255u : (uint8_t)(low + smoke_random(&state) % span);
    }
    return texture_from(window, pixels, 64u, BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT,
        BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB);
}

/* A normal map of unit normals: x and y up to about 0.35, z rebuilt. */
static BTBHGPUTexture *normal_texture(BTBHGPUWindow *window, uint32_t seed) {
    uint8_t pixels[64u * 64u * 4u];
    uint32_t state = seed;
    for (size_t texel = 0u; texel < 64u * 64u; ++texel) {
        const float x = ((float)(smoke_random(&state) % 1000u) / 999.0f - 0.5f) * 0.7f;
        const float y = ((float)(smoke_random(&state) % 1000u) / 999.0f - 0.5f) * 0.7f;
        const float z = sqrtf(1.0f - x * x - y * y);
        pixels[texel * 4u + 0u] = (uint8_t)lroundf((x * 0.5f + 0.5f) * 255.0f);
        pixels[texel * 4u + 1u] = (uint8_t)lroundf((y * 0.5f + 0.5f) * 255.0f);
        pixels[texel * 4u + 2u] = (uint8_t)lroundf((z * 0.5f + 0.5f) * 255.0f);
        pixels[texel * 4u + 3u] = 255u;
    }
    return texture_from(window, pixels, 64u, BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT,
        BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
}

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

/* ------------------------------------------------------------------------------------------------ pictures */

typedef struct Difference {
    uint32_t any;            /* pixels that differ at all */
    int largest;
} Difference;

static Difference compare_pictures(const uint8_t *a, const uint8_t *b) {
    Difference difference;
    memset(&difference, 0, sizeof(difference));
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        int worst = 0;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const int delta = abs((int)a[index * 4u + channel] - (int)b[index * 4u + channel]);
            worst = delta > worst ? delta : worst;
        }
        difference.any += worst > 0 ? 1u : 0u;
        difference.largest = worst > difference.largest ? worst : difference.largest;
    }
    return difference;
}

static void expect_same(const char *what, const uint8_t *a, const uint8_t *b) {
    const Difference difference = compare_pictures(a, b);
    if (difference.any != 0u) {
        fprintf(stderr, "%s: %u pixels differ (by up to %d)\n", what, difference.any, difference.largest);
    }
    assert(difference.any == 0u);
}

/* Every pixel's largest channel at one of the posterize's levels, 255 k / n for k 0..n (0 only for black: the darkest
   level is floored at 1/n), within `slack` codes (the dither); at least three levels used. */
static void expect_levels(const char *what, const uint8_t *pixels, uint32_t texels, uint32_t levels, int slack) {
    uint32_t used[33];
    memset(used, 0, sizeof(used));
    uint32_t outside = 0u;
    for (uint32_t index = 0u; index < texels; ++index) {
        const uint8_t *pixel = &pixels[index * 4u];
        int largest = pixel[0];
        largest = pixel[1] > largest ? pixel[1] : largest;
        largest = pixel[2] > largest ? pixel[2] : largest;
        bool near = false;
        for (uint32_t level = 0u; level <= levels; ++level) {
            const int value = (int)lroundf(255.0f * (float)level / (float)levels);
            if (abs(largest - value) <= slack) {
                near = true;
                used[level] += 1u;
            }
        }
        outside += near ? 0u : 1u;
    }
    uint32_t used_levels = 0u;
    for (uint32_t level = 0u; level <= levels; ++level) {
        used_levels += used[level] > 0u ? 1u : 0u;
    }
    printf("%s: posterize %u, every pixel's largest channel at one of the levels (within %d) but %u; %u levels used\n",
        what, levels, slack, outside, used_levels);
    assert(outside == 0u && used_levels >= 3u);
}

/* The mean of max - min over the pixels' channels. */
static double mean_chroma(const uint8_t *pixels, uint32_t texels) {
    double sum = 0.0;
    for (uint32_t index = 0u; index < texels; ++index) {
        const uint8_t *a = &pixels[index * 4u];
        const int largest = a[0] > a[1] ? (a[0] > a[2] ? a[0] : a[2]) : (a[1] > a[2] ? a[1] : a[2]);
        const int smallest = a[0] < a[1] ? (a[0] < a[2] ? a[0] : a[2]) : (a[1] < a[2] ? a[1] : a[2]);
        sum += (double)(largest - smallest);
    }
    return sum / (double)texels;
}

/* Pixels grey in `before` and not in `after`. */
static uint32_t coloured_greys(const uint8_t *before, const uint8_t *after, uint32_t texels) {
    uint32_t coloured = 0u;
    for (uint32_t index = 0u; index < texels; ++index) {
        const uint8_t *a = &before[index * 4u];
        const uint8_t *b = &after[index * 4u];
        const bool grey_before = a[0] == a[1] && a[1] == a[2];
        const bool grey_after = b[0] == b[1] && b[1] == b[2];
        coloured += grey_before && !grey_after ? 1u : 0u;
    }
    return coloured;
}

/* The largest max - min in `after` over the pixels grey in `before`. */
static int largest_chroma_of_greys(const uint8_t *before, const uint8_t *after, uint32_t texels) {
    int largest = 0;
    for (uint32_t index = 0u; index < texels; ++index) {
        const uint8_t *a = &before[index * 4u];
        const uint8_t *b = &after[index * 4u];
        if (a[0] == a[1] && a[1] == a[2]) {
            const int high = b[0] > b[1] ? (b[0] > b[2] ? b[0] : b[2]) : (b[1] > b[2] ? b[1] : b[2]);
            const int low = b[0] < b[1] ? (b[0] < b[2] ? b[0] : b[2]) : (b[1] < b[2] ? b[1] : b[2]);
            largest = high - low > largest ? high - low : largest;
        }
    }
    return largest;
}

static void dump(const char *name, const uint8_t *pixels) {
    const char *directory = SDL_getenv("BTBH_CEL_LOOK_DUMP");
    if (directory == NULL || directory[0] == '\0') {
        return;
    }
    char path[1200];
    (void)snprintf(path, sizeof(path), "%s/cel-%s.png", directory, name);
    assert(btbh_gpu_write_png_rgba8(path, TARGET_SIZE, TARGET_SIZE, pixels) == BTBH_GPU_OK);
}

/* ------------------------------------------------------------------------------------------------ meshes */

typedef struct MeshData {
    float *vertices;
    uint32_t *indices;
    uint32_t vertex_count;
    uint32_t index_count;
} MeshData;

static void mesh_data_free(MeshData *data) {
    free(data->vertices);
    free(data->indices);
    memset(data, 0, sizeof(*data));
}

/* The vertex's colour, joint and weight slots: white, joints.x 1, weight 1. */
static void vertex_defaults(float *vertex) {
    vertex[11] = 1.0f;
    vertex[12] = 1.0f;
    vertex[13] = 1.0f;
    vertex[14] = 1.0f;
    vertex[15] = 1.0f;
    vertex[16] = 1.0f;
    vertex[20] = 1.0f;
}

/* A plane at y = 0: facing up, tangent +x, its texture coordinate TEXTURE_PER_WORLD a world unit along x and z. */
static MeshData plane_data(void) {
    const uint32_t quads = PLANE_QUADS;
    MeshData data;
    data.vertex_count = (quads + 1u) * (quads + 1u);
    data.index_count = quads * quads * 6u;
    data.vertices = calloc((size_t)data.vertex_count * FLOATS, sizeof(float));
    data.indices = calloc(data.index_count, sizeof(uint32_t));
    assert(data.vertices != NULL && data.indices != NULL);
    for (uint32_t l = 0u; l <= quads; ++l) {
        for (uint32_t k = 0u; k <= quads; ++k) {
            float *vertex = &data.vertices[((size_t)l * (quads + 1u) + k) * FLOATS];
            vertex[0] = -PLANE_HALF + 2.0f * PLANE_HALF * (float)k / (float)quads;
            vertex[2] = -PLANE_HALF + 2.0f * PLANE_HALF * (float)l / (float)quads;
            vertex[4] = 1.0f;
            vertex[6] = vertex[0] * TEXTURE_PER_WORLD;
            vertex[7] = vertex[2] * TEXTURE_PER_WORLD;
            vertex[8] = 1.0f;
            vertex_defaults(vertex);
        }
    }
    uint32_t cursor = 0u;
    for (uint32_t l = 0u; l < quads; ++l) {
        for (uint32_t k = 0u; k < quads; ++k) {
            const uint32_t a = l * (quads + 1u) + k;
            const uint32_t b = a + 1u;
            const uint32_t c = a + quads + 1u;
            const uint32_t d = c + 1u;
            /* Clockwise seen from above (the pipelines' front face). */
            const uint32_t wound[6] = { a, b, d, a, d, c };
            memcpy(&data.indices[cursor], wound, sizeof(wound));
            cursor += 6u;
        }
    }
    return data;
}

/* The plane with its vertex normals leaning, as a kit's tiles' do (RFC 0036 decision 25, v2's checker): each vertex's
   normal about 11 degrees off up, toward +x or -x by a checker of the vertices and toward +z or -z by their rows, so
   the interpolated normal wanders across every quad while the faces stay flat. */
static MeshData tiles_data(void) {
    MeshData data = plane_data();
    const uint32_t quads = PLANE_QUADS;
    for (uint32_t l = 0u; l <= quads; ++l) {
        for (uint32_t k = 0u; k <= quads; ++k) {
            float *vertex = &data.vertices[((size_t)l * (quads + 1u) + k) * FLOATS];
            float normal[3] = { (k + l) % 2u == 0u ? 0.14f : -0.14f, 1.0f, l % 2u == 0u ? 0.14f : -0.14f };
            normalize3(normal);
            vertex[3] = normal[0];
            vertex[4] = normal[1];
            vertex[5] = normal[2];
        }
    }
    return data;
}

/* A unit sphere round the origin: `rings` x `segments` quads, its normals the positions, each triangle wound
   clockwise seen from outside (the pipelines' front face: the cross product of its edges points inward). */
static MeshData sphere_data(uint32_t rings, uint32_t segments) {
    MeshData data;
    data.vertex_count = (rings + 1u) * (segments + 1u);
    data.index_count = rings * segments * 6u;
    data.vertices = calloc((size_t)data.vertex_count * FLOATS, sizeof(float));
    data.indices = calloc(data.index_count, sizeof(uint32_t));
    assert(data.vertices != NULL && data.indices != NULL);
    for (uint32_t ring = 0u; ring <= rings; ++ring) {
        const float theta = 3.14159265f * (float)ring / (float)rings;
        for (uint32_t segment = 0u; segment <= segments; ++segment) {
            const float phi = 6.28318531f * (float)segment / (float)segments;
            float *vertex = &data.vertices[((size_t)ring * (segments + 1u) + segment) * FLOATS];
            vertex[0] = sinf(theta) * cosf(phi);
            vertex[1] = cosf(theta);
            vertex[2] = sinf(theta) * sinf(phi);
            vertex[3] = vertex[0];
            vertex[4] = vertex[1];
            vertex[5] = vertex[2];
            vertex[6] = (float)segment / (float)segments;
            vertex[7] = (float)ring / (float)rings;
            vertex[8] = -sinf(phi);
            vertex[10] = cosf(phi);
            vertex_defaults(vertex);
        }
    }
    uint32_t cursor = 0u;
    for (uint32_t ring = 0u; ring < rings; ++ring) {
        for (uint32_t segment = 0u; segment < segments; ++segment) {
            const uint32_t a = ring * (segments + 1u) + segment;
            const uint32_t b = a + 1u;
            const uint32_t c = a + segments + 1u;
            const uint32_t d = c + 1u;
            const uint32_t triangles[2][3] = { { a, b, d }, { a, d, c } };
            for (int triangle = 0; triangle < 2; ++triangle) {
                uint32_t wound[3] = { triangles[triangle][0], triangles[triangle][1], triangles[triangle][2] };
                const float *p0 = &data.vertices[(size_t)wound[0] * FLOATS];
                const float *p1 = &data.vertices[(size_t)wound[1] * FLOATS];
                const float *p2 = &data.vertices[(size_t)wound[2] * FLOATS];
                const float e1[3] = { p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2] };
                const float e2[3] = { p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2] };
                const float centre[3] = { p0[0] + p1[0] + p2[0], p0[1] + p1[1] + p2[1], p0[2] + p1[2] + p2[2] };
                float normal[3];
                cross3(e1, e2, normal);
                if (dot3(normal, centre) > 0.0f) {
                    const uint32_t swap = wound[1];
                    wound[1] = wound[2];
                    wound[2] = swap;
                }
                memcpy(&data.indices[cursor], wound, sizeof(wound));
                cursor += 3u;
            }
        }
    }
    return data;
}

/* An axis-aligned box (centre, half sizes): 24 vertices and 36 indices, its outsides front faces. */
static MeshData box_data(const float centre[3], const float half[3]) {
    static const float faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 },
    };
    MeshData data;
    data.vertex_count = 24u;
    data.index_count = 36u;
    data.vertices = calloc((size_t)24u * FLOATS, sizeof(float));
    data.indices = calloc(36u, sizeof(uint32_t));
    assert(data.vertices != NULL && data.indices != NULL);
    for (uint32_t face = 0u; face < 6u; ++face) {
        const float *n = faces[face];
        const float u[3] = { n[1], n[2], n[0] };
        float v[3];
        cross3(n, u, v);
        for (uint32_t corner = 0u; corner < 4u; ++corner) {
            const float su = (corner == 1u || corner == 2u) ? 1.0f : -1.0f;
            const float sv = corner >= 2u ? 1.0f : -1.0f;
            float *vertex = &data.vertices[((size_t)face * 4u + corner) * FLOATS];
            for (int axis = 0; axis < 3; ++axis) {
                vertex[axis] = centre[axis] + half[axis] * (n[axis] + su * u[axis] + sv * v[axis]);
                vertex[3 + axis] = n[axis];
                vertex[8 + axis] = u[axis];
            }
            vertex[6] = 0.5f * su + 0.5f;
            vertex[7] = 0.5f * sv + 0.5f;
            vertex_defaults(vertex);
        }
        const uint32_t base = face * 4u;
        const uint32_t wound[6] = { base, base + 2u, base + 1u, base, base + 3u, base + 2u };
        memcpy(&data.indices[face * 6u], wound, sizeof(wound));
    }
    return data;
}

static BTBHGPUCustomMesh *create_mesh(BTBHGPUWindow *window, const MeshData *data) {
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create(window, data->vertices,
        data->vertex_count * FLOATS * (uint32_t)sizeof(float), data->vertex_count, data->indices, data->index_count,
        &report);
    if (mesh == NULL) {
        fprintf(stderr, "mesh: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
}

/* The instance's column-major matrix: a uniform scale and a translation; its colour; custom (0.25, 0.5, 0.6, 3). */
static void instance_at(float out[FLOATS], float x, float y, float z, float scale, const float colour[4]) {
    memset(out, 0, FLOATS * sizeof(float));
    out[0] = scale;
    out[5] = scale;
    out[10] = scale;
    out[12] = x;
    out[13] = y;
    out[14] = z;
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4u * sizeof(float));
    out[20] = 0.25f;
    out[21] = 0.5f;
    out[22] = 0.6f;
    out[23] = 3.0f;
}

/* ------------------------------------------------------------------------------------------------ scenes */

typedef struct Scene {
    const char *name;
    SmokeCamera camera;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
    float instances[MAX_INSTANCES][FLOATS];
    uint32_t instance_count;
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    uint32_t batch_count;
    uint8_t clear[3];
} Scene;

static BTBHGPUSceneGeometryBatch base_batch(void) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.material_slot = -1;
    batch.instance_count = 1u;
    batch.albedo_red = 255u;
    batch.albedo_green = 255u;
    batch.albedo_blue = 255u;
    batch.albedo_alpha = 255u;
    batch.uv_scale_x = 1.0f;
    batch.uv_scale_y = 1.0f;
    batch.normal_scale = 1.0f;
    batch.roughness = 0.5f;
    batch.occlusion = 1.0f;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_BACK;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    return batch;
}

static uint32_t add_instance(Scene *scene, float x, float y, float z, float scale, const float colour[4]) {
    assert(scene->instance_count < MAX_INSTANCES);
    const uint32_t index = scene->instance_count++;
    instance_at(scene->instances[index], x, y, z, scale, colour);
    return index;
}

static uint32_t add_batch(Scene *scene, BTBHGPUSceneGeometryBatch batch) {
    assert(scene->batch_count < MAX_BATCHES);
    scene->batches[scene->batch_count] = batch;
    return scene->batch_count++;
}

/* The sun from `sun` (a position; its light travels toward the origin), white or warm, the ambient's energy; with
   `shadows` the sun's soft shadow over the 14-unit square round the origin. No spot, no fill. */
static BTBHGPUSceneLighting scene_lighting(const float sun[3], float ambient_energy, bool white, bool shadows) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    lighting.ambient_red = white ? 1.0f : 0.8f;
    lighting.ambient_green = white ? 1.0f : 0.85f;
    lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = ambient_energy;
    lighting.directional_x = -sun[0];
    lighting.directional_y = -sun[1];
    lighting.directional_z = -sun[2];
    lighting.directional_energy = 1.8f;
    lighting.directional_red = 1.0f;
    lighting.directional_green = white ? 1.0f : 0.95f;
    lighting.directional_blue = white ? 1.0f : 0.9f;
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    lighting.spot_outer_cutoff = 0.0f;
    if (shadows) {
        const float centre[3] = { 0.0f, 0.0f, 0.0f };
        const float rcp = 1.0f / 7.0f;
        const float range = 1.0f / (1.0f - 30.0f);
        const float orthographic[16] = {
            rcp, 0.0f, 0.0f, 0.0f,
            0.0f, rcp, 0.0f, 0.0f,
            0.0f, 0.0f, range, 0.0f,
            0.0f, 0.0f, range, 1.0f,
        };
        const SmokeCamera light = look_at(sun, centre, 1.0f, 1.0f, orthographic);
        memcpy(lighting.directional_shadow_view_projection, light.view_projection,
            sizeof(lighting.directional_shadow_view_projection));
        lighting.directional_shadow_enabled = 1u;
        lighting.directional_shadow_softness = 1.0f;
        lighting.directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_SOFT;
    }
    return lighting;
}

static BTBHGPUScenePost scene_post(BTBHGPUSceneTonemapMode tonemap) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = (uint8_t)tonemap;
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    return post;
}

static const float white_colour[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

/* A white sphere (roughness 0.3) seen from the front, lit by the sun from the upper left alone (no ambient, no
   shadow): its terminator crosses the disc, its highlight on the disc. */
static void sphere_scene(const SmokeWindow *smoke, Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    scene->name = "sphere";
    const float eye[3] = { 0.0f, 0.4f, 3.4f };
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    scene->camera = look_at(eye, centre, 0.9f, 1.0f, NULL);
    const float sun[3] = { -2.0f, 1.5f, 2.5f };
    scene->lighting = scene_lighting(sun, 0.0f, true, false);
    scene->post = scene_post(BTBH_GPU_SCENE_TONEMAP_REINHARD);
    scene->clear[0] = 24u;
    scene->clear[1] = 26u;
    scene->clear[2] = 34u;
    BTBHGPUSceneGeometryBatch sphere = base_batch();
    sphere.custom_mesh = smoke->sphere;
    sphere.roughness = 0.3f;
    sphere.first_instance = add_instance(scene, 0.0f, 0.0f, 0.0f, 1.0f, white_colour);
    (void)add_batch(scene, sphere);
}

/* The textured plane seen from above under the sun's soft shadow and a little ambient, carrying `plane` alone. */
static void plane_scene(const char *name, const BTBHGPUSceneGeometryBatch *plane, Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    scene->name = name;
    const float eye[3] = { 0.0f, 4.6f, 4.4f };
    const float centre[3] = { 0.0f, 0.0f, -0.6f };
    scene->camera = look_at(eye, centre, 0.95f, 1.0f, NULL);
    const float sun[3] = { 4.0f, 9.0f, 3.0f };
    scene->lighting = scene_lighting(sun, 0.35f, false, true);
    scene->post = scene_post(BTBH_GPU_SCENE_TONEMAP_REINHARD);
    scene->clear[0] = 24u;
    scene->clear[1] = 26u;
    scene->clear[2] = 34u;
    BTBHGPUSceneGeometryBatch batch = *plane;
    batch.first_instance = add_instance(scene, 0.0f, 0.0f, 0.0f, 1.0f, white_colour);
    (void)add_batch(scene, batch);
}

static BTBHGPUSceneGeometryBatch plane_batch(const SmokeWindow *smoke) {
    BTBHGPUSceneGeometryBatch plane = base_batch();
    plane.custom_mesh = smoke->plane;
    plane.albedo_texture = smoke->albedo;
    plane.normal_texture = smoke->normal;
    plane.roughness = 0.35f;
    return plane;
}

/* A street: the textured plane, a sphere on it and a box, under the sun's soft shadow and the ambient; the sphere
   orange, the box a warm grey, or every colour grey (`grey`, white lights). */
static void street_scene(const SmokeWindow *smoke, bool grey, Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    scene->name = grey ? "grey street" : "street";
    const float eye[3] = { 0.0f, 4.0f, 5.0f };
    const float centre[3] = { 0.0f, 0.4f, 0.0f };
    scene->camera = look_at(eye, centre, 0.95f, 1.0f, NULL);
    const float sun[3] = { 4.0f, 9.0f, 3.0f };
    scene->lighting = scene_lighting(sun, 0.35f, grey, true);
    scene->post = scene_post(BTBH_GPU_SCENE_TONEMAP_REINHARD);
    scene->clear[0] = grey ? 40u : 24u;
    scene->clear[1] = grey ? 40u : 26u;
    scene->clear[2] = grey ? 40u : 34u;
    BTBHGPUSceneGeometryBatch plane = plane_batch(smoke);
    if (grey) {
        plane.albedo_texture = NULL;
        plane.normal_texture = NULL;
        plane.albedo_red = plane.albedo_green = plane.albedo_blue = 150u;
    }
    plane.first_instance = add_instance(scene, 0.0f, 0.0f, 0.0f, 1.0f, white_colour);
    (void)add_batch(scene, plane);
    BTBHGPUSceneGeometryBatch sphere = base_batch();
    sphere.custom_mesh = smoke->sphere;
    sphere.roughness = 0.3f;
    sphere.albedo_red = grey ? 200u : 230u;
    sphere.albedo_green = grey ? 200u : 120u;
    sphere.albedo_blue = grey ? 200u : 40u;
    sphere.first_instance = add_instance(scene, -0.9f, 0.8f, 0.2f, 0.8f, white_colour);
    (void)add_batch(scene, sphere);
    BTBHGPUSceneGeometryBatch block = base_batch();
    block.custom_mesh = smoke->box;
    block.albedo_red = grey ? 120u : 200u;
    block.albedo_green = grey ? 120u : 150u;
    block.albedo_blue = grey ? 120u : 120u;
    block.spot_shadow_visible = 1u;
    block.first_instance = add_instance(scene, 0.0f, 0.0f, 0.0f, 1.0f, white_colour);
    (void)add_batch(scene, block);
}

static BTBHGPUResult render_with(const SmokeWindow *smoke, const Scene *scene, BTBHGPUSceneReport *report) {
    memset(report, 0, sizeof(*report));
    const ShaderSet *set = &smoke->shaders;
    return btbh_gpu_window_scene_render_to_target(
        smoke->window, smoke->target,
        set->paths[0], set->paths[1], set->paths[2], set->paths[3],
        set->paths[4], set->paths[5], set->paths[6], set->paths[7],
        set->paths[8], set->paths[9], set->paths[10],
        SMOKE_SHADER_FORMAT, TARGET_SIZE, TARGET_SIZE,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &scene->post,
        &scene->instances[0][0], scene->instance_count, scene->instance_count,
        scene->batches, NULL, NULL, scene->batch_count,
        scene->clear[0], scene->clear[1], scene->clear[2], 255u, report);
}

static void set_look(const SmokeWindow *smoke, const BTBHGPUSceneCelLook *look) {
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_set_cel_look(smoke->window, look, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "the look: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
}

/* The scene with `look` (NULL: none), read back. */
static uint8_t *render(const SmokeWindow *smoke, const Scene *scene, const BTBHGPUSceneCelLook *look) {
    set_look(smoke, look);
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = render_with(smoke, scene, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "%s: %s\n", scene->name, report.message);
    }
    assert(result == BTBH_GPU_OK);
    return read_texture(smoke->window, smoke->target);
}

/* The look's shading items with values that show: three bands, a hard shadow tinted blue, a highlight, a flat sky,
   a rim. No GRADE, no AO_STEPS. */
static BTBHGPUSceneCelLook shading_look(void) {
    BTBHGPUSceneCelLook look;
    btbh_gpu_scene_cel_look_defaults(&look);
    look.flags = BTBH_GPU_SCENE_CEL_BANDS | BTBH_GPU_SCENE_CEL_HARD_SHADOWS | BTBH_GPU_SCENE_CEL_SHADOW_TINT |
        BTBH_GPU_SCENE_CEL_SPECULAR | BTBH_GPU_SCENE_CEL_AMBIENT | BTBH_GPU_SCENE_CEL_RIM;
    look.shadow_tint[0] = 0.55f;
    look.shadow_tint[1] = 0.6f;
    look.shadow_tint[2] = 1.0f;
    look.specular_strength = 4.0f;
    look.rim_strength = 1.5f;
    return look;
}

/* ----------------------------------------------------------------------------------------------- the checks */

/* The look off: never set, NULL, flags 0 with every other field set, GRADE with its four values 0; and the baseline
   shaders' frames. */
static void check_off(SmokeWindow *smoke, SmokeWindow *baseline) {
    Scene scenes[3];
    sphere_scene(smoke, &scenes[0]);
    street_scene(smoke, false, &scenes[1]);
    street_scene(smoke, true, &scenes[2]);
    BTBHGPUSceneCelLook flagless = shading_look();
    flagless.flags = 0u;
    flagless.posterize_levels = 7u;
    flagless.ink_opacity = 0.5f;
    BTBHGPUSceneCelLook zero_grade;
    memset(&zero_grade, 0, sizeof(zero_grade));
    zero_grade.flags = BTBH_GPU_SCENE_CEL_GRADE;
    for (int index = 0; index < 3; ++index) {
        /* (The first render of the first scene: a window that never set a look.) */
        BTBHGPUSceneReport report;
        assert(render_with(smoke, &scenes[index], &report) == BTBH_GPU_OK);
        uint8_t *first = read_texture(smoke->window, smoke->target);
        uint8_t *none = render(smoke, &scenes[index], NULL);
        uint8_t *flags_zero = render(smoke, &scenes[index], &flagless);
        uint8_t *grade_zero = render(smoke, &scenes[index], &zero_grade);
        char what[128];
        (void)snprintf(what, sizeof(what), "%s: the look NULL", scenes[index].name);
        expect_same(what, first, none);
        (void)snprintf(what, sizeof(what), "%s: flags 0", scenes[index].name);
        expect_same(what, first, flags_zero);
        (void)snprintf(what, sizeof(what), "%s: GRADE at 0", scenes[index].name);
        expect_same(what, first, grade_zero);
        if (baseline != NULL) {
            Scene copy = scenes[index];
            if (index == 0) {
                sphere_scene(baseline, &copy);
            } else {
                street_scene(baseline, index == 2, &copy);
            }
            uint8_t *old = render(baseline, &copy, NULL);
            (void)snprintf(what, sizeof(what), "%s: the baseline shaders", scenes[index].name);
            expect_same(what, first, old);
            free(old);
        }
        dump(index == 0 ? "sphere-off" : (index == 1 ? "street-off" : "grey-street-off"), first);
        free(first);
        free(none);
        free(flags_zero);
        free(grade_zero);
    }
    set_look(smoke, NULL);
    printf("off: never set, NULL, flags 0 and GRADE at 0 draw the same frames%s\n",
        baseline != NULL ? ", as the baseline shaders do" : "");
}

/* The background: within 3 levels of the picture's first pixel (the clear colour, through the post's tone map and
   dither), which the sphere doesn't reach. */
static bool background(const uint8_t *pixels, uint32_t index) {
    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        if (abs((int)pixels[index * 4u + channel] - (int)pixels[channel]) > 3) {
            return false;
        }
    }
    return true;
}

/* The clusters of one channel's values over the pixels that aren't the background: repeatedly the most common value
   with its neighbours (the dither's level), until a cluster holds less than 2 % of them. Returns the count; `centres`
   (up to 8) and `covered` (the share of the pixels in them) are filled. */
static uint32_t clusters(const uint8_t *pixels, uint32_t channel, uint32_t centres[8], double *covered,
    uint32_t *pixel_count) {
    uint32_t histogram[256];
    memset(histogram, 0, sizeof(histogram));
    uint32_t total = 0u;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        if (background(pixels, index)) {
            continue;
        }
        histogram[pixels[index * 4u + channel]] += 1u;
        total += 1u;
    }
    assert(total > 0u);
    uint32_t count = 0u;
    uint32_t inside = 0u;
    for (;;) {
        uint32_t best = 0u;
        for (uint32_t value = 1u; value < 256u; ++value) {
            best = histogram[value] > histogram[best] ? value : best;
        }
        uint32_t mass = 0u;
        for (uint32_t value = best > 0u ? best - 1u : 0u; value <= best + 1u && value < 256u; ++value) {
            mass += histogram[value];
        }
        if ((double)mass < 0.02 * (double)total) {
            break;
        }
        for (uint32_t value = best > 0u ? best - 1u : 0u; value <= best + 1u && value < 256u; ++value) {
            histogram[value] = 0u;
        }
        if (count < 8u) {
            centres[count] = best;
        }
        count += 1u;
        inside += mass;
    }
    *covered = (double)inside / (double)total;
    *pixel_count = total;
    return count;
}

/* The bands on the sphere lit by the sun alone, and the highlight. */
static void check_bands(SmokeWindow *smoke) {
    Scene scene;
    sphere_scene(smoke, &scene);
    BTBHGPUSceneCelLook look;
    btbh_gpu_scene_cel_look_defaults(&look);
    look.flags = BTBH_GPU_SCENE_CEL_BANDS | BTBH_GPU_SCENE_CEL_SPECULAR | BTBH_GPU_SCENE_CEL_AMBIENT;
    look.specular_strength = 0.0f;
    look.ambient_gradient = 0.0f;
    look.ambient_reflection = 0.0f;
    uint32_t centres[8];
    double covered = 0.0;
    uint32_t sphere_pixels = 0u;

    uint8_t *off = render(smoke, &scene, NULL);
    const uint32_t off_count = clusters(off, 1u, centres, &covered, &sphere_pixels);
    /* The smooth shading: its three largest clusters cover less than half of the sphere (the first of them alone if
       fewer clear 2 %). */
    {
        uint32_t histogram[256];
        memset(histogram, 0, sizeof(histogram));
        uint32_t total = 0u;
        for (uint32_t index = 0u; index < TEXELS; ++index) {
            if (background(off, index)) {
                continue;
            }
            histogram[off[index * 4u + 1u]] += 1u;
            total += 1u;
        }
        uint32_t top = 0u;
        for (int pick = 0; pick < 3; ++pick) {
            uint32_t best = 0u;
            for (uint32_t value = 1u; value < 255u; ++value) {
                const uint32_t mass = histogram[value - 1u] + histogram[value] + histogram[value + 1u];
                const uint32_t best_mass = (best > 0u ? histogram[best - 1u] : 0u) + histogram[best] +
                    (best < 255u ? histogram[best + 1u] : 0u);
                best = mass > best_mass ? value : best;
            }
            top += (best > 0u ? histogram[best - 1u] : 0u) + histogram[best] +
                (best < 255u ? histogram[best + 1u] : 0u);
            for (uint32_t value = best > 0u ? best - 1u : 0u; value <= best + 1u && value < 256u; ++value) {
                histogram[value] = 0u;
            }
        }
        printf("bands: without the look, %u pixels of sphere, %u clusters over 2 %%, the three largest %.1f %%\n",
            total, off_count, 100.0 * (double)top / (double)total);
        assert((double)top < 0.5 * (double)total);
    }
    dump("sphere-smooth", off);

    uint8_t *three = render(smoke, &scene, &look);
    const uint32_t three_count = clusters(three, 1u, centres, &covered, &sphere_pixels);
    printf("bands: three bands, %u clusters (green %u, %u, %u) covering %.1f %% of %u pixels\n", three_count,
        centres[0], three_count > 1u ? centres[1] : 0u, three_count > 2u ? centres[2] : 0u, 100.0 * covered,
        sphere_pixels);
    assert(three_count == 3u && covered > 0.92);
    const uint32_t lit_band = centres[0] > centres[1] ? (centres[0] > centres[2] ? centres[0] : centres[2]) :
        (centres[1] > centres[2] ? centres[1] : centres[2]);
    dump("sphere-three-bands", three);

    look.band_count = 2u;
    uint8_t *two = render(smoke, &scene, &look);
    const uint32_t two_count = clusters(two, 1u, centres, &covered, &sphere_pixels);
    printf("bands: two bands, %u clusters (green %u, %u) covering %.1f %% (specular_strength 0: no highlight)\n",
        two_count, centres[0],
        two_count > 1u ? centres[1] : 0u, 100.0 * covered);
    assert(two_count == 2u && covered > 0.92);
    dump("sphere-two-bands", two);

    /* The highlight: one disc over the lit band, flat inside. */
    look.band_count = 3u;
    look.specular_strength = 4.0f;
    uint8_t *lit = render(smoke, &scene, &look);
    uint8_t *mask = calloc(TEXELS, 1u);
    assert(mask != NULL);
    uint32_t highlight = 0u;
    uint32_t histogram[256];
    memset(histogram, 0, sizeof(histogram));
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        const uint8_t *pixel = &lit[index * 4u];
        if (!background(lit, index) && (uint32_t)pixel[1] > lit_band + 8u) {
            mask[index] = 1u;
            highlight += 1u;
            histogram[pixel[1]] += 1u;
        }
    }
    /* Its connected regions (4-neighbours). */
    uint32_t regions = 0u;
    uint32_t *stack = malloc(TEXELS * sizeof(uint32_t));
    assert(stack != NULL);
    for (uint32_t start = 0u; start < TEXELS; ++start) {
        if (mask[start] != 1u) {
            continue;
        }
        regions += 1u;
        uint32_t top = 0u;
        stack[top++] = start;
        mask[start] = 2u;
        while (top > 0u) {
            const uint32_t at = stack[--top];
            const uint32_t x = at % TARGET_SIZE;
            const uint32_t y = at / TARGET_SIZE;
            const uint32_t neighbours[4] = {
                x > 0u ? at - 1u : at, x + 1u < TARGET_SIZE ? at + 1u : at,
                y > 0u ? at - TARGET_SIZE : at, y + 1u < TARGET_SIZE ? at + TARGET_SIZE : at,
            };
            for (int n = 0; n < 4; ++n) {
                if (mask[neighbours[n]] == 1u) {
                    mask[neighbours[n]] = 2u;
                    stack[top++] = neighbours[n];
                }
            }
        }
    }
    uint32_t flat = 0u;
    {
        uint32_t best = 0u;
        for (uint32_t value = 1u; value < 255u; ++value) {
            const uint32_t mass = histogram[value - 1u] + histogram[value] + histogram[value + 1u];
            if (mass > flat) {
                flat = mass;
                best = value;
            }
        }
        printf("highlight: %u pixels over the lit band (green %u) in %u region, %.1f %% of them at green %u +- 1\n",
            highlight, lit_band, regions, highlight > 0u ? 100.0 * (double)flat / (double)highlight : 0.0, best);
    }
    assert(regions == 1u && highlight >= 12u && highlight < sphere_pixels / 4u);
    assert((double)flat >= 0.75 * (double)highlight);
    dump("sphere-highlight", lit);
    free(stack);
    free(mask);
    free(lit);
    free(two);
    free(three);
    free(off);
    set_look(smoke, NULL);
}

/* The exclusions' water flow: the smoke's map, which moves nothing. */
static BTBHGPUSceneWaterFlow still_flow(const SmokeWindow *smoke) {
    BTBHGPUSceneWaterFlow flow;
    memset(&flow, 0, sizeof(flow));
    flow.flow = smoke->flow;
    flow.world_to_uv[0] = 1.0f / (2.0f * PLANE_HALF);
    flow.world_to_uv[1] = 1.0f / (2.0f * PLANE_HALF);
    flow.world_to_uv[2] = 0.5f;
    flow.world_to_uv[3] = 0.5f;
    flow.texture_per_world[0] = TEXTURE_PER_WORLD;
    flow.texture_per_world[1] = TEXTURE_PER_WORLD;
    flow.speed_scale = 1.0f;
    flow.period = 2.0f;
    flow.strength = 1.0f;
    flow.time = 0.4f;
    return flow;
}

#define EXCLUSION_COUNT 12u

static const char *const exclusion_names[EXCLUSION_COUNT] = {
    "lit (the control)", "WATER", "PIXEL_WATER", "GLINTS", "ICE", "unlit", "see-through", "refracting",
    "a glass detail", "a lamp-lens detail", "a water flow", "NO_CEL",
};

/* The textured plane lit (`which` 0, the control) or as a batch the look leaves alone (exclusion_names), the flowing
   one with `flow`. */
static BTBHGPUSceneGeometryBatch exclusion_plane(const SmokeWindow *smoke, uint32_t which,
    const BTBHGPUSceneWaterFlow *flow) {
    BTBHGPUSceneGeometryBatch plane = plane_batch(smoke);
    switch (which) {
        case 1u:
            plane.surface_variant = BTBH_GPU_SCENE_SURFACE_WATER;
            plane.surface_time = 1.3f;
            break;
        case 2u:
            plane.surface_variant = BTBH_GPU_SCENE_SURFACE_PIXEL_WATER;
            plane.surface_time = 2.1f;
            plane.surface_parameters0[0] = 1.0f;
            plane.surface_parameters0[1] = 1.0f;
            plane.surface_parameters0[2] = 220.0f;
            plane.surface_parameters1[0] = 0.02f;
            plane.surface_parameters1[1] = 0.08f;
            plane.surface_parameters1[2] = 0.12f;
            plane.surface_parameters1[3] = 0.35f;
            break;
        case 3u:
            plane.surface_variant = BTBH_GPU_SCENE_SURFACE_GLINTS;
            plane.surface_time = 0.7f;
            plane.surface_parameters0[0] = 1.0f;
            plane.surface_parameters0[1] = 1.0f;
            plane.surface_parameters0[2] = 8.0f;
            plane.surface_parameters0[3] = 0.3f;
            break;
        case 4u:
            plane.surface_variant = BTBH_GPU_SCENE_SURFACE_ICE;
            break;
        case 5u:
            plane.unlit_enabled = 1u;
            break;
        case 6u:
            plane.transparency_enabled = 1u;
            plane.albedo_alpha = 165u;
            plane.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
            break;
        case 7u:
            plane.surface_variant = BTBH_GPU_SCENE_SURFACE_REFRACT;
            plane.transparency_enabled = 1u;
            plane.blend_mode = BTBH_GPU_SCENE_BLEND_ALPHA;
            plane.albedo_alpha = 200u;
            plane.surface_time = 0.5f;
            plane.surface_parameters0[0] = 12.0f;
            plane.surface_parameters0[2] = 1.0f;
            plane.surface_parameters0[3] = 0.5f;
            break;
        case 8u:
            plane.detail_parameters[0] = 1.0f;
            plane.detail_parameters[1] = 0.5f;
            plane.detail_parameters[2] = 1.0f;
            plane.detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_GLASS;
            break;
        case 9u:
            plane.detail_parameters[0] = 1.0f;
            plane.detail_parameters[2] = 1.0f;
            plane.detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_LAMP_LENS;
            break;
        case 10u:
            plane.water_flow = flow;
            break;
        case 11u:
            plane.flags |= BTBH_GPU_SCENE_BATCH_NO_CEL;
            break;
        default:
            break;
    }
    return plane;
}

/* The exclusions under every shading item, byte for byte as the look off; the plain lit plane not. */
static void check_exclusions(SmokeWindow *smoke) {
    const BTBHGPUSceneCelLook look = shading_look();
    const BTBHGPUSceneWaterFlow flow = still_flow(smoke);
    for (uint32_t which = 0u; which < EXCLUSION_COUNT; ++which) {
        const BTBHGPUSceneGeometryBatch plane = exclusion_plane(smoke, which, &flow);
        Scene scene;
        plane_scene(exclusion_names[which], &plane, &scene);
        uint8_t *off = render(smoke, &scene, NULL);
        uint8_t *on = render(smoke, &scene, &look);
        const Difference difference = compare_pictures(off, on);
        if (which == 0u) {
            printf("exclusions: the lit plane under the shading items, %u pixels differ (by up to %d)\n",
                difference.any, difference.largest);
            assert(difference.any > TEXELS / 4u);
            dump("plane-on", on);
            dump("plane-off", off);
        } else {
            if (difference.any != 0u) {
                fprintf(stderr, "%s: %u pixels differ (by up to %d)\n", exclusion_names[which], difference.any,
                    difference.largest);
            }
            assert(difference.any == 0u);
        }
        free(on);
        free(off);
    }
    set_look(smoke, NULL);
    printf("exclusions: WATER, PIXEL_WATER, GLINTS, ICE, unlit, see-through, refracting, glass, lamp lens, a water "
           "flow and NO_CEL byte for byte as the look off\n");
}

/* NO_CEL on every batch of the street; a lean frame. */
static void check_no_cel_and_lean(SmokeWindow *smoke) {
    const BTBHGPUSceneCelLook look = shading_look();
    Scene scene;
    street_scene(smoke, false, &scene);
    uint8_t *off = render(smoke, &scene, NULL);
    uint8_t *on = render(smoke, &scene, &look);
    const Difference shaded = compare_pictures(off, on);
    printf("street: the shading items change %u pixels (by up to %d)\n", shaded.any, shaded.largest);
    assert(shaded.any > TEXELS / 4u);
    dump("street-on", on);
    Scene marked = scene;
    for (uint32_t index = 0u; index < marked.batch_count; ++index) {
        marked.batches[index].flags |= BTBH_GPU_SCENE_BATCH_NO_CEL;
    }
    uint8_t *marked_on = render(smoke, &marked, &look);
    expect_same("street: NO_CEL on every batch", off, marked_on);
    /* One batch marked: the others still shaded. */
    Scene one = scene;
    one.batches[1].flags |= BTBH_GPU_SCENE_BATCH_NO_CEL;
    uint8_t *one_on = render(smoke, &one, &look);
    assert(compare_pictures(on, one_on).any > 0u && compare_pictures(off, one_on).any > 0u);

    Scene lean = scene;
    lean.post.flags |= BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    uint8_t *lean_off = render(smoke, &lean, NULL);
    uint8_t *lean_on = render(smoke, &lean, &look);
    expect_same("street: a lean frame with the shading items", lean_off, lean_on);
    /* GRADE applies in a lean frame too. */
    BTBHGPUSceneCelLook graded;
    memset(&graded, 0, sizeof(graded));
    graded.flags = BTBH_GPU_SCENE_CEL_GRADE;
    graded.vibrance = 1.0f;
    uint8_t *lean_graded = render(smoke, &lean, &graded);
    assert(compare_pictures(lean_off, lean_graded).any > 0u);
    free(lean_graded);
    free(lean_on);
    free(lean_off);
    free(one_on);
    free(marked_on);
    free(on);
    free(off);
    set_look(smoke, NULL);
    printf("street: NO_CEL on every batch draws as the look off, on one batch the others still shade; a lean frame "
           "ignores the shading items, takes GRADE\n");
}

/* The street drawn with each family of scene files: without a shadow (_unshadowed), the sun's (_2d_shadows), the
   omni's (the plain file), the cascades' (_rc_), the cover's (_cover_), the height fade's (_fade), a depth prepass (the
   prepassed set) and the prepass with the height fade (the EQUAL set). In each the shading items change the frame, and
   NO_CEL on every batch draws it byte for byte as the look off. */
static void check_files(SmokeWindow *smoke) {
    const BTBHGPUSceneCelLook look = shading_look();
    static const char *const names[8] = {
        "unshadowed", "the sun's shadow", "the omni shadow", "the cascades", "a cover", "the height fade",
        "a depth prepass", "the prepass's EQUAL fade",
    };
    for (int family = 0; family < 8; ++family) {
        Scene scene;
        street_scene(smoke, false, &scene);
        scene.name = names[family];
        BTBHGPUSceneCover cover;
        memset(&cover, 0, sizeof(cover));
        switch (family) {
            case 0: {
                const float sun[3] = { 4.0f, 9.0f, 3.0f };
                scene.lighting = scene_lighting(sun, 0.35f, false, false);
                break;
            }
            case 2: {
                const float eye[3] = { -0.6f, 2.6f, 0.4f };
                BTBHGPUSceneLighting *lighting = &scene.lighting;
                lighting->spot_position_x = eye[0];
                lighting->spot_position_y = eye[1];
                lighting->spot_position_z = eye[2];
                lighting->spot_range = 7.0f;
                lighting->spot_direction_y = -1.0f;
                lighting->spot_energy = 2.0f;
                lighting->spot_red = 1.0f;
                lighting->spot_green = 0.7f;
                lighting->spot_blue = 0.4f;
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
                    const SmokeCamera view = look_at(eye, target, 1.5707964f, 1.0f, NULL);
                    memcpy(lighting->omni_shadow_view_projection[face], view.view_projection,
                        sizeof(view.view_projection));
                }
                for (uint32_t index = 0u; index < scene.batch_count; ++index) {
                    scene.batches[index].spot_shadow_visible = 1u;
                }
                break;
            }
            case 3: {
                BTBHGPUScenePost *post = &scene.post;
                post->radiance_cascades.tier = BTBH_GPU_SCENE_RC_LOW;
                post->radiance_cascades.auto_frame_budget_milliseconds = 16.0f;
                post->radiance_cascades.indirect_intensity = 1.0f;
                post->radiance_cascades.hero_omni_emitter_index = -1;
                post->radiance_cascades.invalidate = 1u;
                scene.batches[2].emission_red = 255u;
                scene.batches[2].emission_green = 160u;
                scene.batches[2].emission_blue = 80u;
                scene.batches[2].emission_energy = 2.5f;
                break;
            }
            case 4:
                cover.layers[0].color[0] = 0.92f;
                cover.layers[0].color[1] = 0.93f;
                cover.layers[0].color[2] = 0.96f;
                cover.layers[0].amount = 0.4f;
                cover.layers[0].edge_noise_degrees = 8.0f;
                cover.layers[0].bump = 0.5f;
                cover.layers[0].pattern = BTBH_GPU_SCENE_COVER_SNOW;
                scene.batches[0].flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0;
                break;
            case 5:
                /* The sphere cut above y 1 (custom y, H) over 0.6 (custom z, F). */
                scene.batches[1].flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE;
                scene.batches[1].surface_parameters1[2] = 1.0f;
                scene.batches[1].surface_parameters1[3] = 0.3f;
                scene.instances[scene.batches[1].first_instance][21] = 1.0f;
                break;
            case 6:
            case 7:
                /* RFC 0036 R3: every batch prepassed (the twins' prepassed set); with the height fade on the sphere
                   the prepass cuts it and the opaque pass draws it at EQUAL (the twins' EQUAL set). */
                for (uint32_t index = 0u; index < scene.batch_count; ++index) {
                    scene.batches[index].flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
                }
                if (family == 7) {
                    scene.batches[1].flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE;
                    scene.batches[1].surface_parameters1[2] = 1.0f;
                    scene.batches[1].surface_parameters1[3] = 0.3f;
                    scene.instances[scene.batches[1].first_instance][21] = 1.0f;
                }
                break;
            default:
                break;
        }
        BTBHGPUSceneReport cover_report;
        assert(btbh_gpu_window_scene_set_cover(smoke->window, family == 4 ? &cover : NULL, &cover_report) ==
            BTBH_GPU_OK);
        uint8_t *off = render(smoke, &scene, NULL);
        uint8_t *on = render(smoke, &scene, &look);
        Scene marked = scene;
        for (uint32_t index = 0u; index < marked.batch_count; ++index) {
            marked.batches[index].flags |= BTBH_GPU_SCENE_BATCH_NO_CEL;
        }
        uint8_t *marked_on = render(smoke, &marked, &look);
        if (family >= 6) {
            /* The prepass ran (its draws count in draw_call_count alone). */
            BTBHGPUSceneReport prepass_report;
            set_look(smoke, &look);
            assert(render_with(smoke, &scene, &prepass_report) == BTBH_GPU_OK);
            assert(prepass_report.draw_call_count > prepass_report.primitive_draw_count);
        }
        const Difference shaded = compare_pictures(off, on);
        printf("%s: the shading items change %u pixels (by up to %d)", names[family], shaded.any, shaded.largest);
        assert(shaded.any > TEXELS / 8u);
        char what[128];
        (void)snprintf(what, sizeof(what), "%s: NO_CEL on every batch", names[family]);
        expect_same(what, off, marked_on);
        printf("; NO_CEL on every batch byte for byte as the look off\n");
        static const char *const dumps[8] = {
            "files-unshadowed", "files-sun", "files-omni", "files-cascades", "files-cover", "files-fade",
            "files-prepass", "files-prepass-fade",
        };
        dump(dumps[family], on);
        free(marked_on);
        free(on);
        free(off);
    }
    BTBHGPUSceneReport cover_report;
    assert(btbh_gpu_window_scene_set_cover(smoke->window, NULL, &cover_report) == BTBH_GPU_OK);
    set_look(smoke, NULL);
}

/* The posterize's levels and the vibrance's grey. */
static void check_grade(SmokeWindow *smoke) {
    Scene scene;
    street_scene(smoke, false, &scene);
    BTBHGPUSceneCelLook look;
    memset(&look, 0, sizeof(look));
    look.flags = BTBH_GPU_SCENE_CEL_GRADE;
    static const uint32_t level_counts[2] = { 4u, 6u };
    for (int pass = 0; pass < 2; ++pass) {
        const uint32_t levels = level_counts[pass];
        look.posterize_levels = levels;
        uint8_t *pixels = render(smoke, &scene, &look);
        expect_levels("street", pixels, TEXELS, levels, 1);
        dump(levels == 4u ? "street-posterize-4" : "street-posterize-6", pixels);
        free(pixels);
    }

    /* Vibrance: grey stays grey; colour saturates. */
    look.posterize_levels = 0u;
    look.vibrance = 1.0f;
    Scene grey;
    street_scene(smoke, true, &grey);
    uint8_t *grey_off = render(smoke, &grey, NULL);
    uint8_t *grey_on = render(smoke, &grey, &look);
    const uint32_t coloured = coloured_greys(grey_off, grey_on, TEXELS);
    const Difference grey_difference = compare_pictures(grey_off, grey_on);
    printf("vibrance 1 on the grey street: %u pixels differ (by up to %d), %u grey pixels coloured\n",
        grey_difference.any, grey_difference.largest, coloured);
    assert(grey_difference.largest <= 1 && coloured == 0u);
    uint8_t *colour_off = render(smoke, &scene, NULL);
    uint8_t *colour_on = render(smoke, &scene, &look);
    const double chroma_off = mean_chroma(colour_off, TEXELS);
    const double chroma_on = mean_chroma(colour_on, TEXELS);
    printf("vibrance 1 on the street: mean chroma %.2f to %.2f\n", chroma_off, chroma_on);
    assert(chroma_on > chroma_off * 1.05);
    dump("street-vibrance", colour_on);
    free(colour_on);
    free(colour_off);
    free(grey_on);
    free(grey_off);
    set_look(smoke, NULL);
}

/* AO_STEPS on the HBAO's resolve (ssao_enabled 2) and the SSAO's (1). */
static void check_ao_steps(SmokeWindow *smoke) {
    BTBHGPUSceneCelLook look;
    memset(&look, 0, sizeof(look));
    look.flags = BTBH_GPU_SCENE_CEL_AO_STEPS;
    look.ao_steps = 2u;
    for (uint8_t mode = 1u; mode <= 2u; ++mode) {
        Scene scene;
        street_scene(smoke, false, &scene);
        scene.post.ssao_enabled = mode;
        scene.post.ssao_radius = 1.2f;
        scene.post.ssao_intensity = 2.0f;
        scene.post.ssao_power = 1.5f;
        uint8_t *off = render(smoke, &scene, NULL);
        uint8_t *again = render(smoke, &scene, NULL);
        expect_same("the occlusion, twice", off, again);
        uint8_t *stepped = render(smoke, &scene, &look);
        const Difference difference = compare_pictures(off, stepped);
        printf("AO_STEPS 2 with ssao_enabled %u: %u pixels differ (by up to %d)\n", (unsigned)mode, difference.any,
            difference.largest);
        assert(difference.any > 0u);
        dump(mode == 1u ? "street-ssao-steps" : "street-hbao-steps", stepped);
        /* ao_steps 1: every occlusion reads 1, so the frame is the same look's without the occlusion, to the byte. */
        BTBHGPUSceneCelLook none = look;
        none.ao_steps = 1u;
        uint8_t *one = render(smoke, &scene, &none);
        Scene unoccluded = scene;
        unoccluded.post.ssao_enabled = 0u;
        uint8_t *without = render(smoke, &unoccluded, &none);
        const Difference single = compare_pictures(one, without);
        printf("AO_STEPS 1 with ssao_enabled %u against ssao_enabled 0: %u pixels differ (by up to %d)\n",
            (unsigned)mode, single.any, single.largest);
        assert(single.any == 0u);
        free(without);
        free(one);
        free(stepped);
        free(again);
        free(off);
    }
    set_look(smoke, NULL);
}

/* R3: the LUT's and tilt-shift's twins. With an identity table (PBR Neutral: the vibrance in the LUT pass, before the
   table; Reinhard: in the output pass, after it), with and without tilt-shift (the output pass's twin then): vibrance 1
   raises the chroma as much as without the table (applied once), a grey street stays grey (exactly with PBR Neutral;
   with Reinhard within a level, as the vibrance after the table lifts the bilinear table's own hair of chroma), and the
   posterize's levels hold. */
static void check_lut_and_tilt(SmokeWindow *smoke) {
    BTBHGPUSceneCelLook look;
    memset(&look, 0, sizeof(look));
    look.flags = BTBH_GPU_SCENE_CEL_GRADE;
    look.vibrance = 1.0f;
    BTBHGPUSceneCelLook poster;
    memset(&poster, 0, sizeof(poster));
    poster.flags = BTBH_GPU_SCENE_CEL_GRADE;
    poster.posterize_levels = 4u;
    static const BTBHGPUSceneTonemapMode modes[2] = {
        BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL, BTBH_GPU_SCENE_TONEMAP_REINHARD,
    };
    for (int mode = 0; mode < 2; ++mode) {
        for (int tilt = 0; tilt < 2; ++tilt) {
            Scene scene;
            street_scene(smoke, false, &scene);
            Scene grey;
            street_scene(smoke, true, &grey);
            Scene *both[2] = { &scene, &grey };
            for (int which = 0; which < 2; ++which) {
                BTBHGPUScenePost *post = &both[which]->post;
                post->tonemap_mode = (uint8_t)modes[mode];
                if (tilt != 0) {
                    post->tilt_shift_enabled = 1u;
                    post->focus_point_x = 0.5f;
                    post->focus_point_y = 0.5f;
                    post->focus_direction_x = 1.0f;
                    post->focus_half_width = 0.1f;
                    post->maximum_radius_pixels = 6.0f;
                }
            }
            uint8_t *plain_off = render(smoke, &scene, NULL);
            uint8_t *plain_on = render(smoke, &scene, &look);
            Scene table = scene;
            table.post.lut_enabled = 1u;
            table.post.lut_texture = smoke->lut;
            uint8_t *table_off = render(smoke, &table, NULL);
            uint8_t *table_on = render(smoke, &table, &look);
            const double plain_gain = mean_chroma(plain_on, TEXELS) / mean_chroma(plain_off, TEXELS);
            const double table_gain = mean_chroma(table_on, TEXELS) / mean_chroma(table_off, TEXELS);
            const char *mode_name = mode == 0 ? "PBR Neutral" : "Reinhard";
            const char *tail_name = tilt != 0 ? "tilt-shift" : "the output pass";
            printf("LUT, %s, %s: vibrance 1 raises the chroma %.3fx with the table, %.3fx without", mode_name,
                tail_name, table_gain, plain_gain);
            assert(plain_gain > 1.05 && fabs(table_gain - plain_gain) <= 0.25 * (plain_gain - 1.0));
            grey.post.lut_enabled = 1u;
            grey.post.lut_texture = smoke->lut;
            uint8_t *grey_off = render(smoke, &grey, NULL);
            uint8_t *grey_on = render(smoke, &grey, &look);
            const Difference grey_difference = compare_pictures(grey_off, grey_on);
            const uint32_t coloured = coloured_greys(grey_off, grey_on, TEXELS);
            const int chroma = largest_chroma_of_greys(grey_off, grey_on, TEXELS);
            printf("; on the grey street %u pixels differ (by up to %d), %u grey pixels coloured (by up to %d)\n",
                grey_difference.any, grey_difference.largest, coloured, chroma);
            assert(grey_difference.largest <= 1 && chroma <= 1 && (mode != 0 || coloured == 0u));
            uint8_t *levels = render(smoke, &table, &poster);
            char what[96];
            (void)snprintf(what, sizeof(what), "LUT, %s, %s", mode_name, tail_name);
            expect_levels(what, levels, TEXELS, poster.posterize_levels, 1);
            if (mode == 0) {
                dump(tilt != 0 ? "lut-tilt-vibrance" : "lut-vibrance", table_on);
            }
            free(levels);
            free(grey_on);
            free(grey_off);
            free(table_on);
            free(table_off);
            free(plain_on);
            free(plain_off);
        }
    }
    set_look(smoke, NULL);
}

/* R3: two views through btbh_gpu_window_scene_present_views, the left and right halves of the window's frame (one
   camera), the frame copied out and read back. */
static uint8_t *present_two_views(SmokeWindow *smoke, const Scene *scene) {
    BTBHGPUSceneView views[2];
    memset(views, 0, sizeof(views));
    for (uint32_t index = 0u; index < 2u; ++index) {
        memcpy(views[index].view_projection, scene->camera.view_projection, sizeof(views[index].view_projection));
        memcpy(views[index].right, scene->camera.right, sizeof(views[index].right));
        memcpy(views[index].up, scene->camera.up, sizeof(views[index].up));
        memcpy(views[index].position, scene->camera.position, sizeof(views[index].position));
        views[index].lighting = &scene->lighting;
    }
    const float half = 0.5f * (float)smoke->copied->width;
    views[0].clip[0] = 1.0f;
    views[0].clip[2] = -half;
    views[1].clip[0] = -1.0f;
    views[1].clip[2] = half;
    BTBHGPUSceneViewReport view_reports[2];
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const ShaderSet *set = &smoke->shaders;
    const BTBHGPUResult result = btbh_gpu_window_scene_present_views(
        smoke->window,
        set->paths[0], set->paths[1], set->paths[2], set->paths[3],
        set->paths[4], set->paths[5], set->paths[6], set->paths[7],
        set->paths[8], set->paths[9], set->paths[10],
        SMOKE_SHADER_FORMAT, smoke->copied->width, smoke->copied->height,
        views, 2u, &scene->lighting, &scene->post,
        &scene->instances[0][0], scene->instance_count, scene->instance_count,
        scene->batches, NULL, NULL, scene->batch_count,
        scene->clear[0], scene->clear[1], scene->clear[2], 255u, view_reports, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "%s (two views): %s\n", scene->name, report.message);
    }
    assert(result == BTBH_GPU_OK);
    BTBHGPUTextureReport texture_report;
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->copied, &texture_report) == BTBH_GPU_OK);
    return read_texture(smoke->window, smoke->copied);
}

/* R3: two views: NO_CEL on every batch as the look off where the shading changes the frame; AO_STEPS through the
   views' resolve twins (the SSAO's and the HBAO's): 2 steps change the frame, 1 step draws it as the occlusion off. */
static void check_views(SmokeWindow *smoke) {
    const uint32_t texels = smoke->copied->width * smoke->copied->height;
    const size_t bytes = (size_t)texels * 4u;
    const BTBHGPUSceneCelLook look = shading_look();
    Scene scene;
    street_scene(smoke, false, &scene);
    scene.camera = look_at(scene.camera.position, (const float[3]){ 0.0f, 0.4f, 0.0f }, 0.95f,
        (float)smoke->copied->width / (float)smoke->copied->height, NULL);
    set_look(smoke, NULL);
    uint8_t *off = present_two_views(smoke, &scene);
    set_look(smoke, &look);
    uint8_t *on = present_two_views(smoke, &scene);
    Scene marked = scene;
    for (uint32_t index = 0u; index < marked.batch_count; ++index) {
        marked.batches[index].flags |= BTBH_GPU_SCENE_BATCH_NO_CEL;
    }
    uint8_t *marked_on = present_two_views(smoke, &marked);
    size_t changed = 0u;
    for (size_t index = 0u; index < bytes; ++index) {
        changed += on[index] != off[index] ? 1u : 0u;
    }
    printf("two views: the shading items change %zu of %zu bytes; NO_CEL on every batch %s as the look off\n",
        changed, bytes, memcmp(marked_on, off, bytes) == 0 ? "byte for byte" : "NOT");
    assert(changed > bytes / 8u && memcmp(marked_on, off, bytes) == 0);
    free(marked_on);
    free(on);
    free(off);

    BTBHGPUSceneCelLook steps;
    memset(&steps, 0, sizeof(steps));
    steps.flags = BTBH_GPU_SCENE_CEL_AO_STEPS;
    for (uint8_t mode = 1u; mode <= 2u; ++mode) {
        Scene occluded = scene;
        occluded.post.ssao_enabled = mode;
        occluded.post.ssao_radius = 1.2f;
        occluded.post.ssao_intensity = 2.0f;
        occluded.post.ssao_power = 1.5f;
        set_look(smoke, NULL);
        uint8_t *plain = present_two_views(smoke, &occluded);
        steps.ao_steps = 2u;
        set_look(smoke, &steps);
        uint8_t *stepped = present_two_views(smoke, &occluded);
        steps.ao_steps = 1u;
        set_look(smoke, &steps);
        uint8_t *one = present_two_views(smoke, &occluded);
        Scene unoccluded = occluded;
        unoccluded.post.ssao_enabled = 0u;
        uint8_t *without = present_two_views(smoke, &unoccluded);
        size_t moved = 0u;
        for (size_t index = 0u; index < bytes; ++index) {
            moved += stepped[index] != plain[index] ? 1u : 0u;
        }
        printf("two views, ssao_enabled %u: AO_STEPS 2 changes %zu bytes; AO_STEPS 1 %s as the occlusion off\n",
            (unsigned)mode, moved, memcmp(one, without, bytes) == 0 ? "byte for byte" : "NOT");
        assert(moved > 0u && memcmp(one, without, bytes) == 0);
        free(without);
        free(one);
        free(stepped);
        free(plain);
    }
    set_look(smoke, NULL);
}

/* B1: the sun fading out under SHADOW_TINT. The band position (which the tint follows) doesn't depend on the sun's
   energy, so the last steps to 0 move nothing by more than a level, and at 0 the tint is still on. */
static void check_sun_fade(SmokeWindow *smoke) {
    const BTBHGPUSceneCelLook look = shading_look();
    static const float energies[6] = { 1.8f, 0.1f, 0.01f, 1.0e-3f, 1.0e-4f, 0.0f };
    uint8_t *frames[6];
    Scene scene;
    street_scene(smoke, false, &scene);
    for (int index = 0; index < 6; ++index) {
        scene.lighting.directional_energy = energies[index];
        frames[index] = render(smoke, &scene, &look);
    }
    printf("the sun fading out under SHADOW_TINT:");
    for (int index = 1; index < 6; ++index) {
        const Difference step = compare_pictures(frames[index - 1], frames[index]);
        printf(" %g to %g by up to %d%s", (double)energies[index - 1], (double)energies[index], step.largest,
            index < 5 ? "," : "");
        if (index >= 4) {
            assert(step.largest <= 1);
        }
    }
    BTBHGPUSceneCelLook untinted = look;
    untinted.flags &= ~(uint32_t)BTBH_GPU_SCENE_CEL_SHADOW_TINT;
    uint8_t *plain = render(smoke, &scene, &untinted);
    const Difference tinted = compare_pictures(plain, frames[5]);
    printf("; at 0 the tint still changes %u pixels\n", tinted.any);
    assert(tinted.any > 100u);
    dump("sun-fade-0", frames[5]);
    free(plain);
    for (int index = 0; index < 6; ++index) {
        free(frames[index]);
    }
    set_look(smoke, NULL);
}

/* ------------------------------------------------------------------------------- 0.45.0: v2's three look notes */

/* The median of the picture's green channel. */
static uint32_t green_median(const uint8_t *pixels) {
    uint32_t histogram[256];
    memset(histogram, 0, sizeof(histogram));
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        histogram[pixels[index * 4u + 1u]] += 1u;
    }
    uint32_t seen = 0u;
    for (uint32_t value = 0u; value < 256u; ++value) {
        seen += histogram[value];
        if (seen * 2u >= TEXELS) {
            return value;
        }
    }
    return 255u;
}

/* How many pixels' green is `level` or more. */
static uint32_t green_above(const uint8_t *pixels, uint32_t level) {
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        count += pixels[index * 4u + 1u] >= level ? 1u : 0u;
    }
    return count;
}

/* The largest and the smallest green of the picture. */
static int green_spread(const uint8_t *pixels) {
    int low = 255;
    int high = 0;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        const int green = pixels[index * 4u + 1u];
        low = green < low ? green : low;
        high = green > high ? green : high;
    }
    return high - low;
}

/* The sum over the picture of how much brighter `lit` is than `base` (green, in levels; darker pixels count 0). */
static uint64_t green_gain(const uint8_t *lit, const uint8_t *base) {
    uint64_t gain = 0u;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        const int delta = (int)lit[index * 4u + 1u] - (int)base[index * 4u + 1u];
        gain += delta > 0 ? (uint64_t)delta : 0u;
    }
    return gain;
}

/* Decision 24: SPECULAR's hard highlight scales with the GGX lobe's peak, full up to specular_roughness (0 means 0.5).
   On the sphere lit by the sun alone, a glossy sphere (0.3) draws the same frame with the knee at 0.5 and at 1
   (0.44.0's highlight); a rough one (0.8) keeps its disc but much fainter, by about (0.5 / 0.8)^4 = 0.15 of its light
   over the lit band. */
static void check_roughness(SmokeWindow *smoke) {
    Scene scene;
    sphere_scene(smoke, &scene);
    BTBHGPUSceneCelLook look;
    btbh_gpu_scene_cel_look_defaults(&look);
    look.flags = BTBH_GPU_SCENE_CEL_BANDS | BTBH_GPU_SCENE_CEL_SPECULAR;
    look.specular_strength = 4.0f;
    look.specular_roughness = 0.0f;
    BTBHGPUSceneCelLook full = look;
    full.specular_roughness = 1.0f;
    BTBHGPUSceneCelLook none = look;
    none.specular_strength = 0.0f;

    uint8_t *glossy_knee = render(smoke, &scene, &look);
    uint8_t *glossy_full = render(smoke, &scene, &full);
    expect_same("the highlight on roughness 0.3: the knee at 0.5 against 1", glossy_knee, glossy_full);

    scene.batches[0].roughness = 0.8f;
    uint8_t *rough_none = render(smoke, &scene, &none);
    uint8_t *rough_knee = render(smoke, &scene, &look);
    uint8_t *rough_full = render(smoke, &scene, &full);
    const uint64_t gain_knee = green_gain(rough_knee, rough_none);
    const uint64_t gain_full = green_gain(rough_full, rough_none);
    const double ratio = gain_full > 0u ? (double)gain_knee / (double)gain_full : 1.0;
    printf("highlight and roughness: 0.3 the same with the knee at 0.5 and 1; 0.8: %llu levels over the lit band at "
           "full strength (0.44.0's), %llu with the knee at 0.5 (%.3f of it, the peak's (0.5/0.8)^4 = 0.153)\n",
        (unsigned long long)gain_full, (unsigned long long)gain_knee, ratio);
    dump("highlight-rough-full", rough_full);
    dump("highlight-rough-knee", rough_knee);
    assert(gain_full > 2000u);
    assert(gain_knee > 0u && ratio < 0.4);
    free(rough_full);
    free(rough_knee);
    free(rough_none);
    free(glossy_full);
    free(glossy_knee);
    set_look(smoke, NULL);
}

/* A wet street's sheen: the plane (GROUND detail, grey) seen from above with the sun where the camera sees its mirror
   image at the picture's middle, no ambient. */
static void sheen_scene(const SmokeWindow *smoke, float wetness, Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    scene->name = wetness > 0.0f ? "wet plane" : "dry plane";
    const float eye[3] = { 0.0f, 3.0f, 4.0f };
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    scene->camera = look_at(eye, centre, 0.95f, 1.0f, NULL);
    const float sun[3] = { 0.0f, 6.0f, -8.0f };
    scene->lighting = scene_lighting(sun, 0.0f, true, false);
    scene->lighting.surface_wetness = wetness;
    scene->post = scene_post(BTBH_GPU_SCENE_TONEMAP_REINHARD);
    BTBHGPUSceneGeometryBatch plane = base_batch();
    plane.custom_mesh = smoke->plane;
    plane.albedo_red = plane.albedo_green = plane.albedo_blue = 110u;
    plane.detail_parameters[2] = 1.0f;
    plane.detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_GROUND;
    plane.first_instance = add_instance(scene, 0.0f, 0.0f, 0.0f, 1.0f, white_colour);
    (void)add_batch(scene, plane);
}

/* Decision 24: under SPECULAR a surface's wet share keeps its GGX lobe. On the wet plane the sun's sheen (the pixels
   40 levels over the median) is there with the GGX highlights (SPECULAR off), and stays with SPECULAR at strength 0
   and 4 (0.44.0: strength 0 drew none at all); on the dry plane strength 0 draws no highlight. Under a cover the wet
   share is the cover's: a dark snow over every level face of the wet plane draws no sheen at strength 0 and the frame
   over the dry plane (0.45.0's first cut kept the street's sheen under the snow); MUD's own puddles are wet, on the
   dry plane their sheen at strength 0 (none without the edge noise, which makes them). */
static void check_wet_sheen(SmokeWindow *smoke) {
    BTBHGPUSceneCelLook ggx;
    btbh_gpu_scene_cel_look_defaults(&ggx);
    ggx.flags = BTBH_GPU_SCENE_CEL_BANDS;
    BTBHGPUSceneCelLook dull = ggx;
    dull.flags |= BTBH_GPU_SCENE_CEL_SPECULAR;
    dull.specular_strength = 0.0f;
    BTBHGPUSceneCelLook hard = dull;
    hard.specular_strength = 4.0f;
    Scene dry;
    sheen_scene(smoke, 0.0f, &dry);
    Scene wet;
    sheen_scene(smoke, 1.0f, &wet);
    uint8_t *dry_dull = render(smoke, &dry, &dull);
    uint8_t *wet_ggx = render(smoke, &wet, &ggx);
    uint8_t *wet_dull = render(smoke, &wet, &dull);
    uint8_t *wet_hard = render(smoke, &wet, &hard);
    const uint32_t dry_median = green_median(dry_dull);
    const uint32_t wet_median = green_median(wet_ggx);
    const uint32_t dry_sheen = green_above(dry_dull, dry_median + 40u);
    const uint32_t ggx_sheen = green_above(wet_ggx, wet_median + 40u);
    const uint32_t dull_sheen = green_above(wet_dull, green_median(wet_dull) + 40u);
    const uint32_t hard_sheen = green_above(wet_hard, green_median(wet_hard) + 40u);
    printf("wet sheen: the sun's mirror image on the wet plane, %u pixels 40 levels over the median with the GGX "
           "highlights, %u with SPECULAR at strength 0, %u at 4; on the dry plane at strength 0, %u\n",
        ggx_sheen, dull_sheen, hard_sheen, dry_sheen);
    dump("sheen-dry-strength0", dry_dull);
    dump("sheen-wet-ggx", wet_ggx);
    dump("sheen-wet-strength0", wet_dull);
    dump("sheen-wet-strength4", wet_hard);
    assert(ggx_sheen >= 30u);
    assert(dull_sheen * 2u >= ggx_sheen && hard_sheen * 2u >= ggx_sheen);
    assert(dry_sheen == 0u);
    BTBHGPUSceneCover cover;
    memset(&cover, 0, sizeof(cover));
    cover.layers[0].color[0] = cover.layers[0].color[1] = cover.layers[0].color[2] = 0.15f;
    cover.layers[0].amount = 1.0f;
    cover.layers[0].pattern = BTBH_GPU_SCENE_COVER_SNOW;
    BTBHGPUSceneReport cover_report;
    assert(btbh_gpu_window_scene_set_cover(smoke->window, &cover, &cover_report) == BTBH_GPU_OK);
    dry.batches[0].flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0;
    wet.batches[0].flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0;
    uint8_t *snow_dry = render(smoke, &dry, &dull);
    uint8_t *snow_wet = render(smoke, &wet, &dull);
    const uint32_t snow_sheen = green_above(snow_wet, green_median(snow_wet) + 40u);
    const Difference snow = compare_pictures(snow_dry, snow_wet);
    cover.layers[0].color[0] = 0.12f;
    cover.layers[0].color[1] = 0.09f;
    cover.layers[0].color[2] = 0.06f;
    cover.layers[0].pattern = BTBH_GPU_SCENE_COVER_MUD;
    assert(btbh_gpu_window_scene_set_cover(smoke->window, &cover, &cover_report) == BTBH_GPU_OK);
    uint8_t *mud_clean = render(smoke, &dry, &dull);
    cover.layers[0].edge_noise_degrees = 20.0f;
    assert(btbh_gpu_window_scene_set_cover(smoke->window, &cover, &cover_report) == BTBH_GPU_OK);
    uint8_t *mud_puddles = render(smoke, &dry, &dull);
    const uint32_t clean_sheen = green_above(mud_clean, green_median(mud_clean) + 40u);
    const uint32_t puddle_sheen = green_above(mud_puddles, green_median(mud_puddles) + 40u);
    printf("wet sheen under a cover at strength 0: snow over the wet plane %u pixels (median %u), %u pixels from the "
           "snow over the dry plane (by up to %d); MUD on the dry plane %u with its puddles, %u without\n",
        snow_sheen, green_median(snow_wet), snow.any, snow.largest, puddle_sheen, clean_sheen);
    dump("sheen-snow-wet-strength0", snow_wet);
    dump("sheen-mud-dry-strength0", mud_puddles);
    assert(snow_sheen == 0u && snow.largest <= 1);
    assert(puddle_sheen > 0u && clean_sheen == 0u);
    assert(btbh_gpu_window_scene_set_cover(smoke->window, NULL, &cover_report) == BTBH_GPU_OK);
    free(mud_puddles);
    free(mud_clean);
    free(snow_wet);
    free(snow_dry);
    free(wet_hard);
    free(wet_dull);
    free(wet_ggx);
    free(dry_dull);
    set_look(smoke, NULL);
}

static uint32_t brightest_green(const uint8_t *pixels) {
    uint32_t most = 0u;
    for (uint32_t level = 0u; level < 256u && green_above(pixels, level) > 0u; ++level) {
        most = level;
    }
    return most;
}

/* btbh_gpu_window_scene_set_wet_ground (since 0.50.0). A zeroed one draws as none, to the byte. Its mirror_limit takes
   the sun's sheen off the soaked plane in the full shader, under the cel look and in the lean tier, and leaves a lamp's
   sheen as it was, to the byte; its darkenings show on the dry plane too, the puddles' only in places; none of it
   touches a surface without the ground's details. A value outside its range is refused and changes nothing. */
static void check_wet_ground(SmokeWindow *smoke) {
    BTBHGPUSceneReport report;
    BTBHGPUSceneWetGround ground;
    memset(&ground, 0, sizeof(ground));
    BTBHGPUSceneCelLook cel;
    btbh_gpu_scene_cel_look_defaults(&cel);
    cel.flags = BTBH_GPU_SCENE_CEL_BANDS;
    Scene wet;
    sheen_scene(smoke, 1.0f, &wet);
    Scene lean = wet;
    lean.post.flags |= BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    Scene lamp = wet;
    lamp.lighting.directional_energy = 0.0f;
    lamp.lighting.lamp_count = 1u;
    lamp.lighting.lamp_core_radius = 1.0f;
    lamp.lighting.lamp_position_reach[0][1] = 3.0f;
    lamp.lighting.lamp_position_reach[0][2] = -4.0f;
    lamp.lighting.lamp_position_reach[0][3] = 20.0f;
    lamp.lighting.lamp_color_energy[0][0] = 1.0f;
    lamp.lighting.lamp_color_energy[0][1] = 1.0f;
    lamp.lighting.lamp_color_energy[0][2] = 1.0f;
    lamp.lighting.lamp_color_energy[0][3] = 20.0f;
    Scene dry;
    sheen_scene(smoke, 0.0f, &dry);
    Scene plain = wet;
    plain.name = "wet plane without a detail";
    plain.batches[0].detail_parameters[3] = 0.0f;

    const struct {
        const char *name;
        const Scene *scene;
        const BTBHGPUSceneCelLook *look;
    } mirrored[3] = { { "full", &wet, NULL }, { "cel", &wet, &cel }, { "lean", &lean, NULL } };
    for (uint32_t index = 0u; index < 3u; ++index) {
        assert(btbh_gpu_window_scene_set_wet_ground(smoke->window, NULL, &report) == BTBH_GPU_OK);
        uint8_t *none = render(smoke, mirrored[index].scene, mirrored[index].look);
        assert(btbh_gpu_window_scene_set_wet_ground(smoke->window, &ground, &report) == BTBH_GPU_OK);
        uint8_t *zeroed = render(smoke, mirrored[index].scene, mirrored[index].look);
        BTBHGPUSceneWetGround limited = ground;
        limited.mirror_limit = 0.1f;
        assert(btbh_gpu_window_scene_set_wet_ground(smoke->window, &limited, &report) == BTBH_GPU_OK);
        uint8_t *kept = render(smoke, mirrored[index].scene, mirrored[index].look);
        const uint32_t median = green_median(none);
        printf("wet ground (%s): the sun's sheen, brightest %u over a median of %u, with mirror_limit 0.1 %u over %u\n",
            mirrored[index].name, brightest_green(none), median, brightest_green(kept), green_median(kept));
        dump("wet-ground-none", none);
        dump("wet-ground-limit", kept);
        expect_same("a zeroed wet ground", none, zeroed);
        assert(brightest_green(none) > median + 60u);
        assert(brightest_green(kept) < median + 40u);
        free(kept);
        free(zeroed);
        free(none);
    }

    /* The lamp's sheen is there, and the limit leaves it. */
    BTBHGPUSceneWetGround all = ground;
    all.mirror_limit = 0.1f;
    assert(btbh_gpu_window_scene_set_wet_ground(smoke->window, NULL, &report) == BTBH_GPU_OK);
    uint8_t *lamp_none = render(smoke, &lamp, NULL);
    uint8_t *dry_none = render(smoke, &dry, NULL);
    uint8_t *plain_none = render(smoke, &plain, NULL);
    assert(btbh_gpu_window_scene_set_wet_ground(smoke->window, &all, &report) == BTBH_GPU_OK);
    uint8_t *lamp_limited = render(smoke, &lamp, NULL);
    assert(brightest_green(lamp_none) > green_median(lamp_none) + 40u);
    expect_same("a lamp's sheen under mirror_limit", lamp_none, lamp_limited);

    /* The darkenings on the dry plane: the ground's everywhere, the puddles' in places. */
    BTBHGPUSceneWetGround dark = ground;
    dark.ground_darkening = 0.5f;
    assert(btbh_gpu_window_scene_set_wet_ground(smoke->window, &dark, &report) == BTBH_GPU_OK);
    uint8_t *dry_dark = render(smoke, &dry, NULL);
    dark.ground_darkening = 0.0f;
    dark.puddle_darkening = 0.85f;
    assert(btbh_gpu_window_scene_set_wet_ground(smoke->window, &dark, &report) == BTBH_GPU_OK);
    uint8_t *dry_puddles = render(smoke, &dry, NULL);
    uint32_t darker = 0u;
    uint32_t in_puddles = 0u;
    uint32_t untouched = 0u;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        const uint8_t before = dry_none[index * 4u + 1u];
        darker += dry_dark[index * 4u + 1u] < before ? 1u : 0u;
        in_puddles += dry_puddles[index * 4u + 1u] + 10u < before ? 1u : 0u;
        untouched += dry_puddles[index * 4u + 1u] == before ? 1u : 0u;
    }
    printf("wet ground: of %u pixels ground_darkening 0.5 darkens %u; puddle_darkening 0.85 darkens %u by over 10 "
           "levels and leaves %u\n", TEXELS, darker, in_puddles, untouched);
    dump("wet-ground-puddles", dry_puddles);
    assert(darker * 10u > TEXELS * 8u);
    assert(in_puddles * 50u > TEXELS && untouched * 50u > TEXELS);

    dark.ground_darkening = 0.5f;
    dark.mirror_limit = 0.1f;
    assert(btbh_gpu_window_scene_set_wet_ground(smoke->window, &dark, &report) == BTBH_GPU_OK);
    uint8_t *plain_dark = render(smoke, &plain, NULL);
    expect_same("a surface without the ground's details", plain_none, plain_dark);

    /* Refusals keep what was set. */
    const float bad[4][4] = { { -0.1f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.5f, 0.0f, 0.0f }, { 0.0f, 0.0f, NAN, 0.0f },
        { 0.0f, 0.0f, 0.0f, 1.0f } };
    for (uint32_t index = 0u; index < 4u; ++index) {
        BTBHGPUSceneWetGround refused;
        refused.ground_darkening = bad[index][0];
        refused.puddle_darkening = bad[index][1];
        refused.mirror_limit = bad[index][2];
        refused.reserved = bad[index][3];
        assert(btbh_gpu_window_scene_set_wet_ground(smoke->window, &refused, &report) == BTBH_GPU_INVALID_ARGUMENT);
        assert(report.message[0] != '\0');
    }
    assert(btbh_gpu_window_scene_set_wet_ground(NULL, &dark, NULL) == BTBH_GPU_INVALID_ARGUMENT);
    dark.ground_darkening = 0.0f;
    uint8_t *after_refusals = render(smoke, &dry, NULL);
    assert(btbh_gpu_window_scene_set_wet_ground(smoke->window, &dark, &report) == BTBH_GPU_OK);
    uint8_t *without_ground = render(smoke, &dry, NULL);
    assert(green_median(after_refusals) < green_median(without_ground));

    assert(btbh_gpu_window_scene_set_wet_ground(smoke->window, NULL, &report) == BTBH_GPU_OK);
    set_look(smoke, NULL);
    free(without_ground);
    free(after_refusals);
    free(plain_dark);
    free(dry_puddles);
    free(dry_dark);
    free(lamp_limited);
    free(plain_none);
    free(dry_none);
    free(lamp_none);
}


/* A flat grey ground seen from straight above (the picture all ground), lit by the sun alone at 30 degrees: flat ground
   takes N.L 0.5, the look's two bands' threshold. `mesh` the plane or the tiles; `normal_map` the smoke's; `shadows`
   the sun's shadow (a shadowed file) or none (the _unshadowed files); `scale` the ground's size and the camera's
   distance (the same picture, a pixel `scale` times as wide in the world: about 0.036 units at 1). */
static void ground_scene(const SmokeWindow *smoke, BTBHGPUCustomMesh *mesh, bool normal_map, bool shadows, float scale,
    Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    scene->name = mesh == smoke->tiles ? "tiled" : "normal-mapped";
    const float eye[3] = { 0.0f, 6.0f * scale, 0.8f * scale };
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    scene->camera = look_at(eye, centre, 0.9f, 1.0f, NULL);
    const float sun[3] = { 6.92820323f, 4.0f, 0.0f };
    scene->lighting = scene_lighting(sun, 0.0f, true, shadows);
    scene->post = scene_post(BTBH_GPU_SCENE_TONEMAP_REINHARD);
    BTBHGPUSceneGeometryBatch ground = base_batch();
    ground.custom_mesh = mesh;
    ground.normal_texture = normal_map ? smoke->normal : NULL;
    ground.albedo_red = ground.albedo_green = ground.albedo_blue = 170u;
    ground.first_instance = add_instance(scene, 0.0f, 0.0f, 0.0f, scale, white_colour);
    (void)add_batch(scene, ground);
}

/* Decision 25: BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL bands the face's own normal. Two bands with their threshold
   at the ground's N.L: the normal-mapped ground (normal detail 1) and the tiles (whose vertex normals lean, normal
   detail 0: v2's kit) break into both bands without the bit (a checker of the two); with it each is one flat level
   whatever the normal detail; without a shadow (the _unshadowed twin) and with the sun's (a shadowed twin), and at a
   tenth of the size (a pixel 0.0036 units wide: the cross product of the position's derivatives about 1e-10 squared,
   where 0.45.0's first cut fell back to the vertex normal, the tiles' checker again). Ignored without a look and with
   NO_CEL; an unknown flags3 bit is refused. */
static void check_face_normal(SmokeWindow *smoke) {
    BTBHGPUSceneCelLook look;
    btbh_gpu_scene_cel_look_defaults(&look);
    look.flags = BTBH_GPU_SCENE_CEL_BANDS | BTBH_GPU_SCENE_CEL_SPECULAR;
    look.specular_strength = 0.0f;
    look.band_count = 2u;
    look.band_thresholds[0] = 0.5f;
    look.band_softness = 0.02f;
    static const char *const names[2] = { "normal-map", "tiles" };
    for (int which = 0; which < 6; ++which) {
        const bool tiles = (which & 1) != 0;
        const bool shadows = which == 2 || which == 3;
        const bool small = which >= 4;
        Scene scene;
        ground_scene(smoke, tiles ? smoke->tiles : smoke->plane, !tiles, shadows, small ? 0.1f : 1.0f, &scene);
        look.normal_detail = tiles ? 0.0f : 1.0f;
        uint8_t *blend = render(smoke, &scene, &look);
        scene.batches[0].flags3 = BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL;
        uint8_t *face = render(smoke, &scene, &look);
        look.normal_detail = tiles ? 1.0f : 0.0f;
        uint8_t *face_other_detail = render(smoke, &scene, &look);
        const int blend_spread = green_spread(blend);
        const int face_spread = green_spread(face);
        const char *const shadow = shadows ? " under the sun's shadow" : (small ? " at a tenth of the size" : "");
        printf("face normal, the %s ground%s at the band's threshold: green spread %d with the blend (normal detail "
               "%d), %d with the face's normal\n", scene.name, shadow, blend_spread, tiles ? 0 : 1, face_spread);
        if (!shadows) {
            char name[64];
            const char *const size = small ? "-small" : "";
            (void)snprintf(name, sizeof(name), "face-%s%s-blend", names[which & 1], size);
            dump(name, blend);
            (void)snprintf(name, sizeof(name), "face-%s%s-face", names[which & 1], size);
            dump(name, face);
        }
        assert(blend_spread >= 40 && face_spread <= 4);
        char what[128];
        (void)snprintf(what, sizeof(what), "the %s ground%s: the face's normal at normal detail 0 and 1", scene.name,
            shadow);
        expect_same(what, face, face_other_detail);
        if (which == 1) {
            /* Ignored without a look and with NO_CEL (the look-off frame); an unknown bit refused. */
            scene.batches[0].flags3 = 0u;
            uint8_t *off = render(smoke, &scene, NULL);
            scene.batches[0].flags3 = BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL;
            uint8_t *off_bit = render(smoke, &scene, NULL);
            expect_same("the face bit without a look", off, off_bit);
            scene.batches[0].flags |= BTBH_GPU_SCENE_BATCH_NO_CEL;
            uint8_t *no_cel_bit = render(smoke, &scene, &look);
            expect_same("the face bit with NO_CEL", off, no_cel_bit);
            scene.batches[0].flags &= (uint8_t)~BTBH_GPU_SCENE_BATCH_NO_CEL;
            scene.batches[0].flags3 = (uint8_t)(BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL | (1u << 7));
            BTBHGPUSceneReport report;
            assert(render_with(smoke, &scene, &report) == BTBH_GPU_INVALID_ARGUMENT);
            free(no_cel_bit);
            free(off_bit);
            free(off);
        }
        free(face_other_detail);
        free(face);
        free(blend);
    }
    printf("face normal: ignored without a look and with NO_CEL; flags3 bit 7 refused\n");
    set_look(smoke, NULL);
}

/* Decision 26: rim_sun_energy ties RIM to the frame's sun. On the street (the sun 1.8): rim_sun_energy 1.8 draws the
   same frame as 0 (the rim whatever the sun); 3.6 a weaker rim; at a sun of 0 the frame without RIM, where 0 keeps
   the rim lit (0.44.0's night). */
static void check_rim_sun(SmokeWindow *smoke) {
    Scene scene;
    street_scene(smoke, false, &scene);
    BTBHGPUSceneCelLook look = shading_look();
    BTBHGPUSceneCelLook tied = look;
    tied.rim_sun_energy = 1.8f;
    BTBHGPUSceneCelLook half = look;
    half.rim_sun_energy = 3.6f;
    BTBHGPUSceneCelLook rimless = look;
    rimless.flags &= ~(uint32_t)BTBH_GPU_SCENE_CEL_RIM;
    uint8_t *day = render(smoke, &scene, &look);
    uint8_t *day_tied = render(smoke, &scene, &tied);
    uint8_t *day_half = render(smoke, &scene, &half);
    uint8_t *day_rimless = render(smoke, &scene, &rimless);
    expect_same("the rim at its full sun", day, day_tied);
    const Difference weaker = compare_pictures(day, day_half);
    const Difference from_none = compare_pictures(day_rimless, day_half);
    assert(weaker.any > 50u && from_none.any > 50u);
    scene.lighting.directional_energy = 0.0f;
    uint8_t *night = render(smoke, &scene, &look);
    uint8_t *night_tied = render(smoke, &scene, &tied);
    uint8_t *night_rimless = render(smoke, &scene, &rimless);
    expect_same("the rim tied to a sun of 0", night_tied, night_rimless);
    const Difference lit = compare_pictures(night, night_rimless);
    printf("rim and sun: tied at its full sun the same frame; at half its sun %u pixels from the full rim and %u from "
           "none; at a sun of 0 the frame without RIM, where the untied rim changes %u pixels\n", weaker.any,
        from_none.any, lit.any);
    dump("rim-night-untied", night);
    dump("rim-night-tied", night_tied);
    assert(lit.any > 50u);
    free(night_rimless);
    free(night_tied);
    free(night);
    free(day_rimless);
    free(day_half);
    free(day_tied);
    free(day);
    set_look(smoke, NULL);
}

static BTBHGPUResult prewarm_scene(const SmokeWindow *smoke, const Scene *scene, BTBHGPUSceneReport *report) {
    memset(report, 0, sizeof(*report));
    const ShaderSet *set = &smoke->shaders;
    return btbh_gpu_window_scene_prewarm_render_to_target(
        smoke->window, smoke->target,
        set->paths[0], set->paths[1], set->paths[2], set->paths[3],
        set->paths[4], set->paths[5], set->paths[6], set->paths[7],
        set->paths[8], set->paths[9], set->paths[10],
        SMOKE_SHADER_FORMAT, TARGET_SIZE, TARGET_SIZE,
        &scene->lighting, &scene->post, scene->batches, scene->batch_count, report);
}

/* Decision 21: the tone fields off PBR Neutral are ignored (the frames as with them at 0, and GRADE with them alone
   draws the look-off frame); a refused setter keeps the look. */
static void check_tone_fields(SmokeWindow *smoke) {
    BTBHGPUSceneCelLook look;
    btbh_gpu_scene_cel_look_defaults(&look);
    Scene scene;
    street_scene(smoke, false, &scene);
    static const BTBHGPUSceneTonemapMode others[2] = {
        BTBH_GPU_SCENE_TONEMAP_REINHARD, BTBH_GPU_SCENE_TONEMAP_ACES,
    };
    for (int index = 0; index < 2; ++index) {
        scene.post.tonemap_mode = (uint8_t)others[index];
        BTBHGPUSceneReport report;
        set_look(smoke, &look);
        assert(prewarm_scene(smoke, &scene, &report) == BTBH_GPU_OK);
        uint8_t *kept = render(smoke, &scene, &look);
        BTBHGPUSceneCelLook cleared = look;
        cleared.tone_keep_saturation = 0.0f;
        cleared.tone_shoulder_start = 0.0f;
        uint8_t *zeroed = render(smoke, &scene, &cleared);
        expect_same(index == 0 ? "Reinhard: the tone fields" : "ACES: the tone fields", kept, zeroed);
        BTBHGPUSceneCelLook tone_only;
        memset(&tone_only, 0, sizeof(tone_only));
        tone_only.flags = BTBH_GPU_SCENE_CEL_GRADE;
        tone_only.tone_keep_saturation = 1.0f;
        tone_only.tone_shoulder_start = 0.85f;
        uint8_t *off = render(smoke, &scene, NULL);
        uint8_t *tone = render(smoke, &scene, &tone_only);
        expect_same(index == 0 ? "Reinhard: GRADE with the tone fields alone"
                               : "ACES: GRADE with the tone fields alone", off, tone);
        free(tone);
        free(off);
        free(zeroed);
        free(kept);
    }
    scene.post.tonemap_mode = (uint8_t)BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
    set_look(smoke, &look);
    BTBHGPUSceneReport report;
    assert(prewarm_scene(smoke, &scene, &report) == BTBH_GPU_OK);
    uint8_t *kept = render(smoke, &scene, &look);
    dump("street-defaults", kept);
    /* A refused setter (INK, phase 2's) keeps the look it had. */
    BTBHGPUSceneCelLook ink = look;
    ink.flags |= BTBH_GPU_SCENE_CEL_INK;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_cel_look(smoke->window, &ink, &report) == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(report.message, "INK") != NULL);
    assert(render_with(smoke, &scene, &report) == BTBH_GPU_OK);
    uint8_t *after = read_texture(smoke->window, smoke->target);
    expect_same("a refused setter", kept, after);
    uint8_t *off = render(smoke, &scene, NULL);
    assert(compare_pictures(kept, off).any > TEXELS / 4u);
    free(off);
    free(after);
    free(kept);
    set_look(smoke, NULL);
    printf("tone fields: ignored with Reinhard and ACES (the frames as with them at 0, GRADE with them alone the "
           "look off, the prewarm taken); a refused setter keeps the look\n");
}

static void open_smoke_window(SmokeWindow *smoke, BTBHGPUDevice *device, const char *title,
    const char *shader_directory);
static void open_smoke_window_shown(SmokeWindow *smoke, BTBHGPUDevice *device, const char *title,
    const char *shader_directory, bool shown);
static void close_smoke_window(SmokeWindow *smoke);

/* The street with a batch of each other kind the frames draw with their own pipelines (decision 23's other routes): a
   see-through sphere, an unlit box, a prepassed box (the prepassed set), a faded sphere (the _fade files) and a
   prepassed faded one (the EQUAL set), the skinned quad (`skinned`, `animation`) and a box lifted on `lift`. */
static void widen_street(const SmokeWindow *smoke, BTBHGPUModel *skinned, BTBHGPUAnimationLibrary *animation,
    const BTBHGPUSceneHeightLift *lift, Scene *scene) {
    BTBHGPUSceneGeometryBatch see_through = base_batch();
    see_through.custom_mesh = smoke->sphere;
    see_through.transparency_enabled = 1u;
    see_through.albedo_alpha = 140u;
    see_through.first_instance = add_instance(scene, 1.6f, 0.6f, 1.2f, 0.5f, white_colour);
    (void)add_batch(scene, see_through);
    BTBHGPUSceneGeometryBatch unlit = base_batch();
    unlit.custom_mesh = smoke->box;
    unlit.unlit_enabled = 1u;
    unlit.first_instance = add_instance(scene, -2.4f, 0.0f, -1.0f, 0.6f, white_colour);
    (void)add_batch(scene, unlit);
    BTBHGPUSceneGeometryBatch prepassed = base_batch();
    prepassed.custom_mesh = smoke->box;
    prepassed.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
    prepassed.first_instance = add_instance(scene, -2.0f, 0.0f, 1.4f, 0.5f, white_colour);
    (void)add_batch(scene, prepassed);
    for (uint32_t prepass = 0u; prepass < 2u; ++prepass) {
        /* Cut above y 1 (custom y, H) over 0.3 (custom z, F). */
        BTBHGPUSceneGeometryBatch faded = base_batch();
        faded.custom_mesh = smoke->sphere;
        faded.flags2 = (uint8_t)(BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE |
            (prepass == 1u ? BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS : 0u));
        faded.surface_parameters1[2] = 1.0f;
        faded.surface_parameters1[3] = 0.3f;
        faded.first_instance = add_instance(scene, prepass == 1u ? 2.2f : 1.0f, 0.8f, -1.6f, 0.6f, white_colour);
        scene->instances[faded.first_instance][21] = 1.0f;
        (void)add_batch(scene, faded);
    }
    BTBHGPUSceneGeometryBatch quad = base_batch();
    quad.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
    quad.model = skinned;
    quad.animation_library = animation;
    quad.animation_index = 0u;
    quad.animation_time = 0.1f;
    quad.first_instance = add_instance(scene, 0.4f, 0.0f, 1.8f, 0.8f, white_colour);
    (void)add_batch(scene, quad);
    BTBHGPUSceneGeometryBatch lifted = base_batch();
    lifted.custom_mesh = smoke->box;
    lifted.height_lift = lift;
    lifted.flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
    lifted.first_instance = add_instance(scene, -1.2f, 0.0f, -2.2f, 0.5f, white_colour);
    (void)add_batch(scene, lifted);
}

/* Decision 19's two sets of pipelines, in fresh windows (the runtime holds neither): see the header. The look grades
   (vibrance, no tone field: any tone mapper takes it) and steps the occlusion, the SSAO's without the bit and the
   HBAO's with it. The street is widened (widen_street). */
static void check_prewarm(BTBHGPUDevice *device) {
    BTBHGPUSceneCelLook look = shading_look();
    look.flags |= BTBH_GPU_SCENE_CEL_GRADE | BTBH_GPU_SCENE_CEL_AO_STEPS;
    look.vibrance = 0.4f;
    look.tone_keep_saturation = 0.0f;
    look.tone_shoulder_start = 0.0f;
    look.posterize_levels = 0u;
    look.ao_steps = 3u;
    for (int both = 0; both < 2; ++both) {
        static SmokeWindow fresh;
        open_smoke_window(&fresh, device, "BTBH cel look smoke (prewarm)", BTBH_GPU_SMOKE_SHADER_DIR);
        BTBHGPUModelReport model_report;
        memset(&model_report, 0, sizeof(model_report));
        BTBHGPUModel *skinned = btbh_gpu_window_model_load(fresh.window,
            BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-quad.gltf", &model_report);
        if (skinned == NULL) {
            fprintf(stderr, "skinned-quad.gltf: %s\n", model_report.message);
        }
        assert(skinned != NULL);
        BTBHGPUAnimationLibraryReport animation_report;
        memset(&animation_report, 0, sizeof(animation_report));
        BTBHGPUAnimationLibrary *animation = btbh_gpu_animation_library_load(
            BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-quad.gltf", &animation_report);
        assert(animation != NULL);
        const float heights[4] = { 0.1f, 0.3f, 0.2f, 0.4f };
        BTBHGPUTextureReport texture_report;
        memset(&texture_report, 0, sizeof(texture_report));
        BTBHGPUSceneHeightLift lift;
        memset(&lift, 0, sizeof(lift));
        lift.heightfield = btbh_gpu_window_heightfield_create(fresh.window, heights, 2u, 2u, &texture_report);
        assert(lift.heightfield != NULL);
        lift.world_to_uv[0] = 0.1f;
        lift.world_to_uv[1] = 0.1f;
        lift.world_to_uv[2] = 0.5f;
        lift.world_to_uv[3] = 0.5f;
        lift.height_scale = 1.0f;
        Scene scene;
        street_scene(&fresh, false, &scene);
        widen_street(&fresh, skinned, animation, &lift, &scene);
        scene.post.ssao_enabled = both == 1 ? 2u : 1u;
        BTBHGPUSceneReport report;
        scene.post.prewarm_flags = both == 1 ? (uint8_t)BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS : 0u;
        assert(prewarm_scene(&fresh, &scene, &report) == BTBH_GPU_OK);
        const uint32_t first = report.prewarm_created_count;
        set_look(&fresh, &look);
        scene.post.prewarm_flags = 0u;
        assert(prewarm_scene(&fresh, &scene, &report) == BTBH_GPU_OK);
        const uint32_t shaded = report.prewarm_created_count;
        printf("prewarm (%s): the look off made %u, then the look on %u\n",
            both == 1 ? "CEL_BOTH_VARIANTS" : "without the bit", first, shaded);
        assert(first > 0u && (both == 1 ? shaded == 0u : shaded > 0u));
        BTBHGPUCreationStats before;
        btbh_gpu_creation_stats(&before);
        free(render(&fresh, &scene, NULL));
        free(render(&fresh, &scene, &look));
        free(render(&fresh, &scene, NULL));
        BTBHGPUCreationStats after;
        btbh_gpu_creation_stats(&after);
        printf("prewarm (%s): the frames off, on and off made %llu pipelines and %llu shaders\n",
            both == 1 ? "CEL_BOTH_VARIANTS" : "without the bit",
            (unsigned long long)(after.graphics_pipelines - before.graphics_pipelines),
            (unsigned long long)(after.shaders - before.shaders));
        assert(after.graphics_pipelines == before.graphics_pipelines && after.shaders == before.shaders);
        if (both == 1) {
            /* (After the window's first prewarm, the look-off one with the bit, which alone made the twins.) A lean
               prewarm with the bit makes the lean files' (and the post tail's and resolve's twins, made already), no
               scene twin. */
            Scene lean = scene;
            lean.post.flags |= BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
            lean.post.prewarm_flags = (uint8_t)BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS;
            assert(prewarm_scene(&fresh, &lean, &report) == BTBH_GPU_OK);
            const uint32_t lean_made = report.prewarm_created_count;
            lean.post.prewarm_flags = 0u;
            assert(prewarm_scene(&fresh, &lean, &report) == BTBH_GPU_OK);
            printf("prewarm: a lean prewarm with CEL_BOTH_VARIANTS made %u, again without it %u\n", lean_made,
                report.prewarm_created_count);
            assert(lean_made > 0u && report.prewarm_created_count == 0u);
            scene.post.prewarm_flags = (uint8_t)(1u << 4);
            assert(prewarm_scene(&fresh, &scene, &report) == BTBH_GPU_INVALID_ARGUMENT);
            assert(strstr(report.message, "prewarm_flags") != NULL);
        }
        set_look(&fresh, NULL);
        btbh_gpu_texture_destroy(lift.heightfield);
        btbh_gpu_animation_library_destroy(animation);
        btbh_gpu_model_destroy(skinned);
        close_smoke_window(&fresh);
    }
    printf("prewarm: the plain files' and the _cel twins' sets, CEL_BOTH_VARIANTS makes both, bit 4 refused\n");
}

/* Decision 23 (0.45.0): a frame with the look takes a _cel twin only for a batch the look shades. In a fresh window
   (the runtime holds no twin) each plane of check_exclusions the look leaves alone is prewarmed with the look off and
   without CEL_BOTH_VARIANTS; then, with the shading items on, a prewarm and a frame of it make no pipeline and load
   no shader. The lit plane after them: the prewarm with the look makes its twin, the frame then nothing. (The look
   has no GRADE and no AO_STEPS: the post tail and the resolves keep their files.) Under 0.44.0's routing every batch
   a full file draws took its twin, so the first such plane's prewarm made one. */
static void check_twins(BTBHGPUDevice *device) {
    const BTBHGPUSceneCelLook look = shading_look();
    static SmokeWindow fresh;
    open_smoke_window(&fresh, device, "BTBH cel look smoke (twins)", BTBH_GPU_SMOKE_SHADER_DIR);
    const BTBHGPUSceneWaterFlow flow = still_flow(&fresh);
    for (uint32_t step = 1u; step <= EXCLUSION_COUNT; ++step) {
        const uint32_t which = step % EXCLUSION_COUNT;
        const BTBHGPUSceneGeometryBatch plane = exclusion_plane(&fresh, which, &flow);
        Scene scene;
        plane_scene(exclusion_names[which], &plane, &scene);
        BTBHGPUSceneReport report;
        set_look(&fresh, NULL);
        assert(prewarm_scene(&fresh, &scene, &report) == BTBH_GPU_OK);
        set_look(&fresh, &look);
        BTBHGPUCreationStats before;
        btbh_gpu_creation_stats(&before);
        assert(prewarm_scene(&fresh, &scene, &report) == BTBH_GPU_OK);
        const uint32_t prewarmed = report.prewarm_created_count;
        BTBHGPUCreationStats between;
        btbh_gpu_creation_stats(&between);
        const BTBHGPUResult drawn = render_with(&fresh, &scene, &report);
        if (drawn != BTBH_GPU_OK) {
            fprintf(stderr, "%s: %s\n", exclusion_names[which], report.message);
        }
        assert(drawn == BTBH_GPU_OK);
        BTBHGPUCreationStats after;
        btbh_gpu_creation_stats(&after);
        const unsigned long long framed = (unsigned long long)(after.graphics_pipelines - between.graphics_pipelines);
        const unsigned long long shaders = (unsigned long long)(after.shaders - before.shaders);
        if (which == 0u) {
            printf("twins: after the exclusions the lit plane's prewarm with the look made %u (its twin), its frame "
                   "%llu\n", prewarmed, framed);
            assert(prewarmed > 0u && framed == 0u);
        } else {
            if (prewarmed != 0u || framed != 0u || shaders != 0u) {
                fprintf(stderr, "%s: with the look on the prewarm made %u pipelines, the frame %llu and %llu "
                    "shaders\n", exclusion_names[which], prewarmed, framed, shaders);
            }
            assert(prewarmed == 0u && framed == 0u && shaders == 0u);
        }
    }
    set_look(&fresh, NULL);
    close_smoke_window(&fresh);
    printf("twins: WATER, PIXEL_WATER, GLINTS, ICE, unlit, see-through, refracting, glass, lamp lens, a water flow "
           "and NO_CEL prewarmed with the look off: with it on their prewarm and frame made nothing\n");
}

/* R3: the posterize with HDR output (BTBH_GPU_HDR_SIMULATE=scrgb: the swapchain stays SDR, the encode goes to a
   simulated one; a shown window, since the canvas needs a swapchain image). At P = 1 the presented frame, read back as
   RGBA8, keeps the posterize's levels; at P = 1000 / 203 every pixel the highlight lift leaves keeps its P = 1 value
   (the SDR part, posterized) and the highlights are lifted: the posterize runs before the lift. */
static void check_hdr_posterize(BTBHGPUDevice *device) {
    static const char *const canvas_names[3] = {
        "production_canvas.vert", "production_canvas.frag", "production_canvas_textured.frag",
    };
    char canvas_paths[3][1100];
    for (int index = 0; index < 3; ++index) {
        (void)snprintf(canvas_paths[index], sizeof(canvas_paths[index]), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR,
            canvas_names[index], SMOKE_SHADER_EXTENSION);
    }
    (void)SDL_setenv_unsafe("BTBH_GPU_HDR_SIMULATE", "scrgb", 1);
    (void)SDL_setenv_unsafe("BTBH_GPU_HDR_DITHER", "0", 1);
    static SmokeWindow smoke;
    open_smoke_window_shown(&smoke, device, "BTBH cel look smoke (HDR)", BTBH_GPU_SMOKE_SHADER_DIR, true);
    (void)SDL_unsetenv_unsafe("BTBH_GPU_HDR_SIMULATE");
    (void)SDL_unsetenv_unsafe("BTBH_GPU_HDR_DITHER");
    Scene scene;
    street_scene(&smoke, false, &scene);
    scene.camera = look_at(scene.camera.position, (const float[3]){ 0.0f, 0.4f, 0.0f }, 0.95f,
        (float)smoke.width / (float)smoke.height, NULL);
    scene.post.tonemap_mode = (uint8_t)BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
    scene.post.exposure = 1.6f;
    scene.batches[2].emission_red = 255u;
    scene.batches[2].emission_green = 200u;
    scene.batches[2].emission_blue = 120u;
    scene.batches[2].emission_energy = 3.0f;
    BTBHGPUSceneCelLook look;
    memset(&look, 0, sizeof(look));
    look.flags = BTBH_GPU_SCENE_CEL_GRADE;
    look.posterize_levels = 4u;
    set_look(&smoke, &look);
    const uint32_t texels = smoke.width * smoke.height;
    uint16_t *halves[2] = { NULL, NULL };
    static const float peaks[2] = { 203.0f, 1000.0f };
    for (int pass = 0; pass < 2; ++pass) {
        BTBHGPUWindowHDRSettings settings;
        memset(&settings, 0, sizeof(settings));
        settings.mode = BTBH_GPU_HDR_MODE_AUTO;
        settings.paper_white_nits = 203.0f;
        settings.peak_nits = peaks[pass];
        BTBHGPUWindowHDRState state;
        const BTBHGPUResult set_result = btbh_gpu_window_set_hdr(smoke.window, &settings, &state);
        if (set_result != BTBH_GPU_OK) {
            fprintf(stderr, "set_hdr: %s\n", state.message);
        }
        assert(set_result == BTBH_GPU_OK && state.active == 1u);
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        const ShaderSet *set = &smoke.shaders;
        const BTBHGPUResult result = btbh_gpu_window_scene_present_instances(smoke.window,
            set->paths[0], set->paths[1], set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6],
            set->paths[7], set->paths[8], set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, smoke.width, smoke.height,
            scene.camera.view_projection, scene.camera.right, scene.camera.up, scene.camera.position, &scene.lighting,
            &scene.post, &scene.instances[0][0], scene.instance_count, scene.instance_count, scene.batches,
            scene.batch_count, scene.clear[0], scene.clear[1], scene.clear[2], 255u, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "HDR frame: %s\n", report.message);
        }
        assert(result == BTBH_GPU_OK);
        btbh_gpu_window_request_presented_frame_readback(smoke.window);
        BTBHGPUCanvasPass canvas;
        memset(&canvas, 0, sizeof(canvas));
        BTBHGPUCanvasReport canvas_report;
        const BTBHGPUResult canvas_result = btbh_gpu_window_canvas_present(smoke.window, canvas_paths[0],
            canvas_paths[1], canvas_paths[2], SMOKE_SHADER_FORMAT, NULL, 0u, NULL, 0u, &canvas, 1u, &canvas_report);
        if (canvas_result != BTBH_GPU_OK) {
            fprintf(stderr, "canvas: %s\n", canvas_report.message);
        }
        assert(canvas_result == BTBH_GPU_OK);
        if (pass == 0) {
            uint8_t *rgba8 = malloc(texels * 4u);
            assert(rgba8 != NULL);
            assert(btbh_gpu_window_readback_presented_frame(smoke.window, rgba8, texels * 4u, &canvas_report) ==
                BTBH_GPU_OK);
            expect_levels("HDR output, P = 1", rgba8, texels, look.posterize_levels, 1);
            free(rgba8);
        }
        halves[pass] = malloc(texels * 4u * sizeof(uint16_t));
        assert(halves[pass] != NULL);
        assert(btbh_gpu_window_readback_presented_frame_rgba16f(smoke.window, halves[pass],
            texels * 4u * (uint32_t)sizeof(uint16_t), &canvas_report) == BTBH_GPU_OK);
    }
    /* Positive halves order as their values. */
    uint32_t kept = 0u;
    uint32_t lifted = 0u;
    uint32_t lowered = 0u;
    for (uint32_t index = 0u; index < texels; ++index) {
        bool same = true;
        bool higher = false;
        bool lower = false;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const uint16_t a = halves[0][index * 4u + channel];
            const uint16_t b = halves[1][index * 4u + channel];
            same = same && a == b;
            higher = higher || (b > a && (b & 0x8000u) == 0u);
            lower = lower || (b < a && (a & 0x8000u) == 0u);
        }
        kept += same ? 1u : 0u;
        lifted += higher ? 1u : 0u;
        lowered += lower ? 1u : 0u;
    }
    printf("HDR output, P = 1000 / 203: %u pixels keep their P = 1 value (the posterized SDR part), %u lifted, %u "
           "lowered, of %u\n", kept, lifted, lowered, texels);
    assert(kept > texels / 4u && lifted > 0u && lowered == 0u);
    free(halves[1]);
    free(halves[0]);
    BTBHGPUWindowHDRSettings off;
    memset(&off, 0, sizeof(off));
    off.mode = BTBH_GPU_HDR_MODE_OFF;
    BTBHGPUWindowHDRState state;
    assert(btbh_gpu_window_set_hdr(smoke.window, &off, &state) == BTBH_GPU_OK);
    set_look(&smoke, NULL);
    close_smoke_window(&smoke);
}

/* ------------------------------------------------------------------------------------------------ the bench */

#define BENCH_ROUNDS 10
#define BENCH_WARM_FRAMES 3
#define BENCH_FRAMES 20
#define BENCH_LAYERS 8u

/* BTBH_CEL_BENCH_LAYERS, BTBH_CEL_BENCH_AO and BTBH_CEL_BENCH_NO_CEL (bench_cel reads them). */
static uint32_t bench_layers = BENCH_LAYERS;
static uint8_t bench_ao = 0u;
/* 1: every other layer (the odd ones) carries NO_CEL; 2: every layer. */
static uint32_t bench_no_cel = 0u;
/* BTBH_CEL_BENCH_FACE=1: every layer carries FLAGS3_CEL_FACE_NORMAL (decision 25); BTBH_CEL_BENCH_WET=1: the frame's
   surface_wetness 1 on GROUND layers (decision 24's wet share: every pixel wet, in puddles or between them). */
static bool bench_face = false;
static bool bench_wet = false;
/* The baseline shaders hold the _cel twins (0.44.0's or later): the bench times their look on too (main sets it). */
static bool bench_baseline_cel = false;

typedef struct BenchConfig {
    const char *name;
    SmokeWindow *smoke;
    const BTBHGPUSceneCelLook *look;
    double times[BENCH_ROUNDS];
    uint32_t sample_count;
} BenchConfig;

static int compare_doubles(const void *left, const void *right) {
    const double a = *(const double *)left;
    const double b = *(const double *)right;
    return a < b ? -1 : (a > b ? 1 : 0);
}

/* One turn: BENCH_WARM_FRAMES frames, a wait, then BENCH_FRAMES frames back to back and one wait. Eight coplanar
   layers of a 120-unit plane seen from above fill the target; each shades every pixel (LESS_EQUAL). */
static void bench_turn(BenchConfig *config, BTBHGPUTexture *target) {
    SmokeWindow *smoke = config->smoke;
    set_look(smoke, config->look);
    const float aspect = (float)target->width / (float)target->height;
    const float eye[3] = { 0.0f, 9.0f, 3.0f };
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    const SmokeCamera camera = look_at(eye, centre, 0.9f, aspect, NULL);
    float instances[1][FLOATS];
    instance_at(instances[0], 0.0f, 0.0f, 0.0f, 10.0f, white_colour);
    BTBHGPUSceneGeometryBatch batches[BENCH_LAYERS];
    for (uint32_t layer = 0u; layer < bench_layers; ++layer) {
        batches[layer] = plane_batch(smoke);
        batches[layer].flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
        batches[layer].depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
        batches[layer].uv_scale_x = 10.0f;
        batches[layer].uv_scale_y = 10.0f;
        if (bench_no_cel == 2u || (bench_no_cel == 1u && layer % 2u == 1u)) {
            batches[layer].flags |= BTBH_GPU_SCENE_BATCH_NO_CEL;
        }
        if (bench_face) {
            batches[layer].flags3 = BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL;
        }
        if (bench_wet) {
            batches[layer].detail_parameters[2] = 1.0f;
            batches[layer].detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_GROUND;
        }
    }
    const float sun[3] = { 4.0f, 9.0f, 3.0f };
    BTBHGPUSceneLighting lighting = scene_lighting(sun, 0.35f, false, true);
    lighting.surface_wetness = bench_wet ? 1.0f : 0.0f;
    BTBHGPUScenePost post = scene_post(BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL);
    if (bench_ao != 0u) {
        post.ssao_enabled = bench_ao;
        post.ssao_radius = 1.2f;
        post.ssao_intensity = 2.0f;
        post.ssao_power = 1.5f;
    }
    SDL_GPUDevice *device = smoke->window->device->gpu;
    uint64_t started = 0u;
    for (int frame = 0; frame < BENCH_WARM_FRAMES + BENCH_FRAMES; ++frame) {
        if (frame == BENCH_WARM_FRAMES) {
            (void)SDL_WaitForGPUIdle(device);
            started = SDL_GetTicksNS();
        }
        BTBHGPUSceneReport report;
        const ShaderSet *set = &smoke->shaders;
        const BTBHGPUResult rendered = btbh_gpu_window_scene_render_to_target(
            smoke->window, target,
            set->paths[0], set->paths[1], set->paths[2], set->paths[3],
            set->paths[4], set->paths[5], set->paths[6], set->paths[7],
            set->paths[8], set->paths[9], set->paths[10],
            SMOKE_SHADER_FORMAT, target->width, target->height,
            camera.view_projection, camera.right, camera.up, camera.position,
            &lighting, &post, &instances[0][0], 1u, 1u,
            batches, NULL, NULL, bench_layers,
            12u, 14u, 20u, 255u, &report);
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

static void bench_cel(SmokeWindow *smoke, SmokeWindow *baseline) {
    const char *device_name = SDL_GetStringProperty(
        SDL_GetGPUDeviceProperties(smoke->window->device->gpu), SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown");
    BTBHGPUSceneCelLook look;
    btbh_gpu_scene_cel_look_defaults(&look);
    const char *layers = SDL_getenv("BTBH_CEL_BENCH_LAYERS");
    if (layers != NULL && atoi(layers) >= 1 && atoi(layers) <= (int)BENCH_LAYERS) {
        bench_layers = (uint32_t)atoi(layers);
    }
    const char *ao = SDL_getenv("BTBH_CEL_BENCH_AO");
    if (ao != NULL && (strcmp(ao, "1") == 0 || strcmp(ao, "2") == 0)) {
        bench_ao = (uint8_t)atoi(ao);
    }
    const char *no_cel = SDL_getenv("BTBH_CEL_BENCH_NO_CEL");
    if (no_cel != NULL && (strcmp(no_cel, "1") == 0 || strcmp(no_cel, "2") == 0)) {
        bench_no_cel = (uint32_t)atoi(no_cel);
    }
    const char *face = SDL_getenv("BTBH_CEL_BENCH_FACE");
    bench_face = face != NULL && strcmp(face, "1") == 0;
    const char *wet = SDL_getenv("BTBH_CEL_BENCH_WET");
    bench_wet = wet != NULL && strcmp(wet, "1") == 0;
    /* BTBH_CEL_BENCH_NO_SPECULAR=1: the starting set without SPECULAR (Be The Bullet Hell v2's looks leave it off). */
    const char *no_specular = SDL_getenv("BTBH_CEL_BENCH_NO_SPECULAR");
    const bool bench_no_specular = no_specular != NULL && strcmp(no_specular, "1") == 0;
    if (bench_no_specular) {
        look.flags &= ~(uint32_t)BTBH_GPU_SCENE_CEL_SPECULAR;
    }
    static const uint32_t sizes[2][2] = { { 1920u, 1080u }, { 960u, 600u } };
    for (uint32_t size = 0u; size < 2u; ++size) {
        BTBHGPUTextureReport texture_report;
        BTBHGPUTexture *target = btbh_gpu_window_render_target_create(smoke->window, sizes[size][0], sizes[size][1],
            BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
        assert(target != NULL);
        BTBHGPUTexture *baseline_target = NULL;
        if (baseline != NULL) {
            baseline_target = btbh_gpu_window_render_target_create(baseline->window, sizes[size][0], sizes[size][1],
                BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
            assert(baseline_target != NULL);
        }
        BenchConfig configs[4];
        memset(configs, 0, sizeof(configs));
        configs[0] = (BenchConfig){ .name = "the look off", .smoke = smoke };
        configs[1] = (BenchConfig){ .name = "the look on (defaults)", .smoke = smoke, .look = &look };
        configs[2] = (BenchConfig){ .name = "the baseline shaders", .smoke = baseline };
        configs[3] = (BenchConfig){ .name = "the baseline's look on", .smoke = baseline, .look = &look };
        const uint32_t config_count = baseline == NULL ? 2u : (bench_baseline_cel ? 4u : 3u);
        for (int round = 0; round < BENCH_ROUNDS; ++round) {
            for (uint32_t index = 0u; index < config_count; ++index) {
                bench_turn(&configs[index], index >= 2u ? baseline_target : target);
            }
        }
        printf("bench on %s, %ux%u, PBR Neutral, the sun's soft shadow%s%s, %u coplanar screen-filling lit layers "
            "(LESS_EQUAL%s%s)%s, %d turns of %d frames:\n", device_name, sizes[size][0], sizes[size][1],
            bench_ao == 1u ? ", the SSAO" : (bench_ao == 2u ? ", the HBAO" : ""), bench_wet ? ", wet ground" : "",
            bench_layers,
            bench_no_cel == 1u ? ", every other one NO_CEL" : (bench_no_cel == 2u ? ", every one NO_CEL" : ""),
            bench_face ? ", the face's band normal" : "", bench_no_specular ? ", the look without SPECULAR" : "",
            BENCH_ROUNDS, BENCH_FRAMES);
        double fastest[4];
        for (uint32_t index = 0u; index < config_count; ++index) {
            BenchConfig *config = &configs[index];
            qsort(config->times, config->sample_count, sizeof(config->times[0]), compare_doubles);
            fastest[index] = config->times[0];
            printf("  %-24s fastest %7.3f ms, median %7.3f ms a frame\n", config->name, config->times[0],
                config->times[config->sample_count / 2u]);
        }
        printf("  per screen of lit surface (the difference over %u): on against off %+.4f ms",
            bench_layers, (fastest[1] - fastest[0]) / bench_layers);
        if (config_count >= 3u) {
            printf("; off against the baseline shaders %+.4f ms (the frame %+.4f ms)",
                (fastest[0] - fastest[2]) / bench_layers, fastest[0] - fastest[2]);
        }
        if (config_count == 4u) {
            printf("; on against the baseline's on %+.4f ms", (fastest[1] - fastest[3]) / bench_layers);
        }
        printf("\n");
        (void)fflush(stdout);
        btbh_gpu_texture_destroy(target);
        if (baseline_target != NULL) {
            btbh_gpu_texture_destroy(baseline_target);
        }
    }
    set_look(smoke, NULL);
    if (baseline != NULL) {
        set_look(baseline, NULL);
    }
}

/* ------------------------------------------------------------------------------------------------ main */

static bool shaders_present(const char *directory) {
    ShaderSet set;
    shader_set_in(&set, directory);
    for (int index = 0; index < 11; ++index) {
        FILE *file = fopen(set.paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", set.paths[index]);
            return false;
        }
        fclose(file);
    }
    return true;
}

static void open_smoke_window(SmokeWindow *smoke, BTBHGPUDevice *device, const char *title,
    const char *shader_directory) {
    open_smoke_window_shown(smoke, device, title, shader_directory, false);
}

/* The smoke's window (hidden unless `shown`: the HDR check's canvas needs a swapchain image), its target, textures,
   meshes, identity table and frame copy. */
static void open_smoke_window_shown(SmokeWindow *smoke, BTBHGPUDevice *device, const char *title,
    const char *shader_directory, bool shown) {
    memset(smoke, 0, sizeof(*smoke));
    const BTBHGPUWindowDescriptor descriptor = {
        .title = title,
        .width = 320,
        .height = 180,
        .hidden = shown ? 0u : 1u,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport window_report;
    memset(&window_report, 0, sizeof(window_report));
    smoke->window = btbh_gpu_window_create(&descriptor, &window_report);
    assert(smoke->window != NULL);
    assert(btbh_gpu_window_claim(device, smoke->window, &window_report) == BTBH_GPU_OK);
    smoke->width = window_report.drawable_width != 0u ? window_report.drawable_width : 320u;
    smoke->height = window_report.drawable_height != 0u ? window_report.drawable_height : 180u;
    shader_set_in(&smoke->shaders, shader_directory);
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    smoke->target = btbh_gpu_window_render_target_create(smoke->window, TARGET_SIZE, TARGET_SIZE,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke->target != NULL);
    smoke->albedo = noise_texture(smoke->window, 11u, 110u, 140u);
    smoke->normal = normal_texture(smoke->window, 12u);
    {
        uint8_t pixels[4u * 4u * 4u];
        for (uint32_t texel = 0u; texel < 16u; ++texel) {
            pixels[texel * 4u + 0u] = 200u;
            pixels[texel * 4u + 1u] = 90u;
            pixels[texel * 4u + 2u] = 0u;
            pixels[texel * 4u + 3u] = 0u;
        }
        smoke->flow = texture_from(smoke->window, pixels, 4u, BTBH_GPU_TEXTURE_FILTER_LINEAR,
            BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    }
    MeshData data = plane_data();
    smoke->plane = create_mesh(smoke->window, &data);
    mesh_data_free(&data);
    data = tiles_data();
    smoke->tiles = create_mesh(smoke->window, &data);
    mesh_data_free(&data);
    data = sphere_data(32u, 48u);
    smoke->sphere = create_mesh(smoke->window, &data);
    mesh_data_free(&data);
    const float centre[3] = { 0.8f, 0.6f, -0.6f };
    const float half[3] = { 0.5f, 0.6f, 0.5f };
    data = box_data(centre, half);
    smoke->box = create_mesh(smoke->window, &data);
    mesh_data_free(&data);
    {
        uint8_t *pixels = malloc(512u * 512u * 4u);
        assert(pixels != NULL);
        for (uint32_t y = 0u; y < 512u; ++y) {
            for (uint32_t x = 0u; x < 512u; ++x) {
                uint8_t *texel = &pixels[(y * 512u + x) * 4u];
                texel[0] = (uint8_t)((x % 64u) * 255u / 63u);
                texel[1] = (uint8_t)((y % 64u) * 255u / 63u);
                texel[2] = (uint8_t)(((y / 64u) * 8u + x / 64u) * 255u / 63u);
                texel[3] = 255u;
            }
        }
        BTBHGPUTextureReport lut_report;
        memset(&lut_report, 0, sizeof(lut_report));
        smoke->lut = btbh_gpu_window_texture_create_rgba8_ex(smoke->window, pixels, 512u, 512u, 0u,
            BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
            &lut_report);
        free(pixels);
        assert(smoke->lut != NULL);
    }
    smoke->copied = btbh_gpu_window_render_target_create(smoke->window, smoke->width, smoke->height,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke->copied != NULL);
}

static void close_smoke_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->copied);
    btbh_gpu_texture_destroy(smoke->lut);
    btbh_gpu_custom_mesh_destroy(smoke->box);
    btbh_gpu_custom_mesh_destroy(smoke->sphere);
    btbh_gpu_custom_mesh_destroy(smoke->tiles);
    btbh_gpu_custom_mesh_destroy(smoke->plane);
    btbh_gpu_texture_destroy(smoke->flow);
    btbh_gpu_texture_destroy(smoke->normal);
    btbh_gpu_texture_destroy(smoke->albedo);
    btbh_gpu_texture_destroy(smoke->target);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    if (!shaders_present(BTBH_GPU_SMOKE_SHADER_DIR)) {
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
    static SmokeWindow smoke;
    open_smoke_window(&smoke, device, "BTBH cel look smoke", BTBH_GPU_SMOKE_SHADER_DIR);
    const char *baseline_dir = SDL_getenv("BTBH_CEL_BASELINE_SHADER_DIR");
    const bool with_baseline = baseline_dir != NULL && baseline_dir[0] != '\0' && shaders_present(baseline_dir);
    static SmokeWindow baseline;
    if (with_baseline) {
        open_smoke_window(&baseline, device, "BTBH cel look smoke (baseline shaders)", baseline_dir);
        printf("baseline shaders: %s\n", baseline_dir);
        char twin[1100];
        (void)snprintf(twin, sizeof(twin), "%s/production_model_cel.frag%s", baseline_dir, SMOKE_SHADER_EXTENSION);
        FILE *file = fopen(twin, "rb");
        bench_baseline_cel = file != NULL;
        if (file != NULL) {
            (void)fclose(file);
        }
    } else {
        printf("baseline shaders: none (BTBH_CEL_BASELINE_SHADER_DIR compares the frames with the look off)\n");
    }
    /* BTBH_SMOKE_BENCH=cel: the bench alone (a timed run holds the machine's lock only while it measures). */
    const char *bench = SDL_getenv("BTBH_SMOKE_BENCH");
    const bool bench_only = bench != NULL && strcmp(bench, "cel") == 0;
    if (!bench_only) {
        check_off(&smoke, with_baseline ? &baseline : NULL);
        check_bands(&smoke);
        check_exclusions(&smoke);
        check_no_cel_and_lean(&smoke);
        check_files(&smoke);
        check_grade(&smoke);
        check_lut_and_tilt(&smoke);
        check_ao_steps(&smoke);
        check_views(&smoke);
        check_sun_fade(&smoke);
        check_roughness(&smoke);
        check_wet_sheen(&smoke);
        check_wet_ground(&smoke);
        check_face_normal(&smoke);
        check_rim_sun(&smoke);
        check_tone_fields(&smoke);
        check_prewarm(device);
        check_twins(device);
        check_hdr_posterize(device);
    }
    if (bench_only || (bench != NULL && strcmp(bench, "1") == 0)) {
        bench_cel(&smoke, with_baseline ? &baseline : NULL);
    }
    if (with_baseline) {
        close_smoke_window(&baseline);
    }
    close_smoke_window(&smoke);
    btbh_gpu_device_destroy(device);
    puts("btbh_gpu_scene_cel_look_smoke: passed");
    return 0;
}
