/* RFC 0026 (0.28.0): the FX card (BTBH_GPU_SCENE_SURFACE_FX_CARD) and its lean cut (BTBH_GPU_SCENE_POST_LEAN_FX_CARDS),
 * rendered and read back (hidden windows, a debug device).
 *
 * An orthographic camera looks straight at a card that fills a 64 x 64 render, so pixel (x, y) reads the card at
 * uv ((x + 0.5) / 64, (y + 0.5) / 64); behind it an opaque unlit backdrop of a known level. The card's atlas is 128 x 128,
 * nearest-filtered and without mips, a 2 x 2 grid of 64 x 64 frames: in frame k, r = 40 k + 2 x, a = 255 - 20 k, and g
 * one noise over the whole texture, constant over 2 x 2 texel blocks (4 ((bx mod 32) + (by mod 32)), bx and by the
 * block's): a frame tap reads its texel exactly, and g is the same across each pixel quad there (no edge fade); the
 * noise tap reads the whole texture's g, which differs. The ramp is 64 x 16 linear RGBA8 (a row a palette), its g and b
 * stepping 120 and 180 levels from texel to texel and row to row, so that a ramp read half a texel or half a row off
 * fails; the sRGB ramp has its own bytes, out of the dark end, stepping 50 and 60 levels. The CPU's reference
 * (btbh_gpu_fx_card.h's copies of the shader's arithmetic, a bilinear ramp, the blends)
 * gives each pixel's light, which the picture's level must match within LEVELS_TOLERANCE (the post's identity tone map,
 * sRGB and its dither undone).
 * - The colour: rows 0, 1, 15, 1.5 and 40 (clamped), +infinity (the last row) and -infinity (row 0), every blend
 *   (premultiplied, additive with and without transparency, straight alpha, multiplied over a light backdrop), an
 *   instance colour of 3 (HDR), no ramp (the grey ramp), an sRGB ramp, and a REPEAT ramp drawn as a clamped one to the
 *   byte (its own sampler is never used).
 * - Erosion: t 0, a NaN t and t -infinity to the byte as no custom floats; t 0.5 discarding exactly where the CPU's
 *   noise is below it (those pixels the backdrop's to the byte) and the rest the CPU's colour; t 1 and t +infinity
 *   nothing drawn; the band's width and gain; the edge's fade over one pixel's change of the noise, with a frame whose
 *   noise steps inside every pixel quad (the faint pixels against the CPU's edge from the quad's differences).
 * - The flipbook: z 0, 1, 1.5, 3.5 (frame 3 into frame 0), -1 (the last frame) and a NaN (frame 0); a 3-frame loop in
 *   the 2 x 2 grid (z 2.5: frame 2 into frame 0); a 2 x 2 grid of quarter cells in a corner of the atlas (uv_offset,
 *   explicit columns).
 * - The noise tap: the scroll at a surface_time, custom w 0.25 and 0.7 with and without the scroll, and the polar
 *   mapping (with w), each discarding exactly where the CPU's noise tap reads below the threshold (pixels whose tap
 *   lands within a hair of a texel block's edge are left out); two cards on one frame at one threshold with different
 *   w erode apart; custom w 0, -0, a NaN and the infinities draw as w 0 to the byte, and w 0 to the byte as a card
 *   that never had it (no noise tap). The polar mapping's exact centre: the card shifted by (1/64, -1/64) so that a
 *   pixel's centre is the card's (0.5, 0.5), where the angle is taken as 0; that pixel the CPU's colour.
 * - The FX card against the fast unlit shader: a solid card (r 1, a set) with no ramp (the grey ramp's white end) is
 *   the white fast unlit card to the byte, under every blend, with the soft fade (BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE)
 *   over a backdrop close behind, lifted and skinned, with IN_VOLUMES and BEFORE_VOLUMES (window frames, analytic
 *   volumes), in two views (present_views), under additive cascades with KEEP_HBAO, and under FSR 3 and the phone TAAU
 *   (8 window frames each, within 2 levels). Under the cascades without KEEP_HBAO and not additive the FX card draws as
 *   under them with it (the FX files, never their scene shader), and so does it with KEEP_CASCADES_LOOK; the cover's
 *   bits under a cover change nothing.
 * - The lean cut: its own reference (the nearest frame: z 1.6 is frame 2, rounded, not floored; the noise from that
 *   frame, w ignored, no scroll or polar);
 *   a card that uses nothing the cut drops within one level of the full card; BTBH_GPU_SCENE_LEAN_FX=1 as the bit and
 *   "0" as without it, to the byte; the bit on a frame without an FX card changes nothing, to the byte.
 * - A batch without the variant (the white fast unlit card with an emission, drawn after an FX card: a ramp left in
 *   its emission's entry would show) draws the same, to the byte, beside an FX card or not and with the post bit or not.
 * - Every refusal, by the present and by the prewarm, naming the batch and the field.
 * - Prewarm: FX templates (full and lean, soft, IN_VOLUMES with volumes set) into a target and in the window under FSR 3,
 *   then their frames make no pipeline and no shader; a frame without FX cards makes nothing new (with the bit too).
 * - A shader folder without production_model_unlit_fx*.frag: the FX card's present fails naming the file; frames
 *   without an FX card draw as before, to the byte. The copied folder is the run's own, removed before the checks'
 *   asserts (and an earlier crashed run's first).
 * - Runs: two FX cards of one batch's material in a run and a third with another ramp after them, each drawn as on its
 *   own; started with BTBH_GPU_SCENE_RUNS=verify (CTest's btbh_gpu_scene_fx_card_smoke_runs_verify) every continued
 *   draw is checked.
 * - BTBH_FX_CARD_DUMP=<dir> writes the pictures.
 *
 * It needs a GPU and the production shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_present.h"
#include "btbh_gpu_internal.h"
#include "btbh_gpu_fx_card.h"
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
#define SIZE 64u
#define TEXELS (SIZE * SIZE)
#define ATLAS 128u
#define RAMP_WIDTH 64u
#define RAMP_HEIGHT 16u
#define FLOATS 24u
#define MAX_BATCHES 8u
#define MAX_INSTANCES 8u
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

#if !defined(BTBH_GPU_SCENE_HAS_SURFACE_FX_CARD) || !defined(BTBH_GPU_SCENE_HAS_LEAN_FX_CARDS)
#error "BTBH_GPU_SCENE_HAS_SURFACE_FX_CARD and BTBH_GPU_SCENE_HAS_LEAN_FX_CARDS are defined (0.28.0)"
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

static float nan_value(void) {
    const uint32_t bits = 0x7fc00000u;
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

/* ------------------------------------------------------------------------------------------------- the CPU's images */

typedef struct Image {
    uint32_t width;
    uint32_t height;
    uint8_t pixels[ATLAS * ATLAS * 4u];
} Image;

static Image atlas_image;
static Image ramp_image;
static Image ramp_srgb_image;

/* The atlas's texel (x, y): frame k = 2 (y / 64) + x / 64, r 40 k + 2 (x mod 64), g the noise, b 0, a 255 - 20 k. */
static void make_atlas(Image *image) {
    image->width = ATLAS;
    image->height = ATLAS;
    for (uint32_t y = 0u; y < ATLAS; ++y) {
        for (uint32_t x = 0u; x < ATLAS; ++x) {
            const uint32_t frame = (y / 64u) * 2u + x / 64u;
            uint8_t *texel = &image->pixels[(y * ATLAS + x) * 4u];
            texel[0] = (uint8_t)(40u * frame + 2u * (x % 64u));
            texel[1] = (uint8_t)(4u * ((x / 2u) % 32u + (y / 2u) % 32u));
            texel[2] = 0u;
            texel[3] = (uint8_t)(255u - 20u * frame);
        }
    }
}

/* The ramp's texel (t, row): r 4 t, g 68 and 188 by turns along t, b 40 and 220 by turns down the rows, a 255 - 2 t:
   a ramp read half a texel or half a row off (u not on the texel centres, v not on the row's centre) is 60 or 90 levels
   off in g or b, far past the comparisons' tolerance. */
static void make_ramp(Image *image) {
    image->width = RAMP_WIDTH;
    image->height = RAMP_HEIGHT;
    for (uint32_t row = 0u; row < RAMP_HEIGHT; ++row) {
        for (uint32_t t = 0u; t < RAMP_WIDTH; ++t) {
            uint8_t *texel = &image->pixels[(row * RAMP_WIDTH + t) * 4u];
            texel[0] = (uint8_t)(4u * t);
            texel[1] = (uint8_t)((t & 1u) != 0u ? 188u : 68u);
            texel[2] = (uint8_t)((row & 1u) != 0u ? 220u : 40u);
            texel[3] = (uint8_t)(255u - 2u * t);
        }
    }
}

/* The sRGB ramp's texel (t, row): r 4 t, g 150 and 200 by turns along t, b 150 and 210 by turns down the rows, a
   255 - 2 t. Out of the dark end (where a linear step spans many sRGB levels) and with a smaller step in g than the
   linear ramp's (a third of the linear step), so that the GPU's filter weights, whose precision varies from GPU to GPU,
   stay well inside the tolerance; a read half a texel or half a row off is still about 27 levels off. */
static void make_ramp_srgb(Image *image) {
    image->width = RAMP_WIDTH;
    image->height = RAMP_HEIGHT;
    for (uint32_t row = 0u; row < RAMP_HEIGHT; ++row) {
        for (uint32_t t = 0u; t < RAMP_WIDTH; ++t) {
            uint8_t *texel = &image->pixels[(row * RAMP_WIDTH + t) * 4u];
            texel[0] = (uint8_t)(4u * t);
            texel[1] = (uint8_t)((t & 1u) != 0u ? 200u : 150u);
            texel[2] = (uint8_t)((row & 1u) != 0u ? 210u : 150u);
            texel[3] = (uint8_t)(255u - 2u * t);
        }
    }
}

static float srgb_to_linear(float value) {
    return value <= 0.04045f ? value / 12.92f : powf((value + 0.055f) / 1.055f, 2.4f);
}

/* The atlas at a texture coordinate, nearest, wrapped (REPEAT): false when the point lies within `margin` texels of a
   texel's edge between two texels that differ in the channels `mask` names (bit c channel c; the GPU may take
   either). */
static bool atlas_nearest(const float coordinate[2], float margin, uint32_t mask, float out[4]) {
    const double s = (double)coordinate[0] * ATLAS;
    const double t = (double)coordinate[1] * ATLAS;
    const double fs = s - floor(s);
    const double ft = t - floor(t);
    const int x = (int)floor(s);
    const int y = (int)floor(t);
    const int wrap_x = ((x % (int)ATLAS) + (int)ATLAS) % (int)ATLAS;
    const int wrap_y = ((y % (int)ATLAS) + (int)ATLAS) % (int)ATLAS;
    const uint8_t *texel = &atlas_image.pixels[((uint32_t)wrap_y * ATLAS + (uint32_t)wrap_x) * 4u];
    for (int axis = 0; axis < 2; ++axis) {
        const double f = axis == 0 ? fs : ft;
        if (f < margin || f > 1.0 - margin) {
            const int dx = axis == 0 ? (f < 0.5 ? -1 : 1) : 0;
            const int dy = axis == 1 ? (f < 0.5 ? -1 : 1) : 0;
            const int nx = (((wrap_x + dx) % (int)ATLAS) + (int)ATLAS) % (int)ATLAS;
            const int ny = (((wrap_y + dy) % (int)ATLAS) + (int)ATLAS) % (int)ATLAS;
            const uint8_t *other = &atlas_image.pixels[((uint32_t)ny * ATLAS + (uint32_t)nx) * 4u];
            for (int channel = 0; channel < 4; ++channel) {
                if ((mask & (1u << channel)) != 0u && other[channel] != texel[channel]) {
                    return false;
                }
            }
        }
    }
    for (int channel = 0; channel < 4; ++channel) {
        out[channel] = (float)texel[channel] / 255.0f;
    }
    return true;
}

/* The ramp at (u, v), bilinear, clamped (the renderer's sampler), as linear values (with `srgb`, the sRGB ramp's,
   decoded). */
static void ramp_bilinear(const float coordinate[2], bool srgb, float out[4]) {
    const Image *image = srgb ? &ramp_srgb_image : &ramp_image;
    double x = (double)coordinate[0] * RAMP_WIDTH - 0.5;
    double y = (double)coordinate[1] * RAMP_HEIGHT - 0.5;
    x = x < 0.0 ? 0.0 : (x > RAMP_WIDTH - 1.0 ? RAMP_WIDTH - 1.0 : x);
    y = y < 0.0 ? 0.0 : (y > RAMP_HEIGHT - 1.0 ? RAMP_HEIGHT - 1.0 : y);
    const int x0 = (int)floor(x);
    const int y0 = (int)floor(y);
    const int x1 = x0 + 1 < (int)RAMP_WIDTH ? x0 + 1 : x0;
    const int y1 = y0 + 1 < (int)RAMP_HEIGHT ? y0 + 1 : y0;
    const double fx = x - x0;
    const double fy = y - y0;
    for (int channel = 0; channel < 4; ++channel) {
        double corner[4];
        const int xs[4] = { x0, x1, x0, x1 };
        const int ys[4] = { y0, y0, y1, y1 };
        for (int k = 0; k < 4; ++k) {
            const float value = (float)image->pixels[((uint32_t)ys[k] * RAMP_WIDTH + (uint32_t)xs[k]) * 4u +
                (uint32_t)channel] / 255.0f;
            corner[k] = srgb && channel < 3 ? srgb_to_linear(value) : value;
        }
        const double top = corner[0] + (corner[1] - corner[0]) * fx;
        const double bottom = corner[2] + (corner[3] - corner[2]) * fx;
        out[channel] = (float)(top + (bottom - top) * fy);
    }
}

/* ------------------------------------------------------------------------------------------------- the post's level */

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

/* The sRGB value (0..1) of a linear light: production_post.frag.hlsl's linear_to_srgb, which level_linear inverts. */
static float linear_srgb(float light) {
    const float clamped = light < 0.0f ? 0.0f : (light > 1.0f ? 1.0f : light);
    const float value = 1.055f * powf(clamped, 1.0f / 2.4f) - 0.055f;
    return value > 0.0f ? value : 0.0f;
}

/* The linear light an 8-bit level stands for (the post's tone map is the identity, then sRGB and the dither). */
static float level_linear(int level, int px, int py, uint32_t height) {
    float s = (float)level / 255.0f - post_dither(px, py, height);
    s = s > 0.0f ? s : 0.0f;
    return powf((s + 0.055f) / 1.055f, 2.4f);
}

/* ------------------------------------------------------------------------------------------------- GPU helpers */

static BTBHGPUTexture *texture_from(BTBHGPUWindow *window, const Image *image, BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap, BTBHGPUTextureColorSpace space) {
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, image->pixels, image->width,
        image->height, 0u, filter, wrap, space, &report);
    if (texture == NULL) {
        fprintf(stderr, "texture: %s\n", report.message);
    }
    assert(texture != NULL);
    return texture;
}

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
    const char *directory = SDL_getenv("BTBH_FX_CARD_DUMP");
    if (directory == NULL || directory[0] == '\0') {
        return;
    }
    char path[1200];
    (void)snprintf(path, sizeof(path), "%s/fx-%s.png", directory, name);
    assert(btbh_gpu_write_png_rgba8(path, width, height, pixels) == BTBH_GPU_OK);
}

static BTBHGPUCreationStats creation_stats(void) {
    BTBHGPUCreationStats stats;
    btbh_gpu_creation_stats(&stats);
    return stats;
}

static uint32_t differing(const uint8_t *a, const uint8_t *b, uint32_t texels) {
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < texels; ++index) {
        count += memcmp(&a[index * 4u], &b[index * 4u], 4u) != 0 ? 1u : 0u;
    }
    return count;
}

/* The largest difference of one channel between two pictures. */
static int largest_level(const uint8_t *a, const uint8_t *b, uint32_t texels) {
    int largest = 0;
    for (uint32_t index = 0u; index < texels * 4u; ++index) {
        const int difference = abs((int)a[index] - (int)b[index]);
        largest = difference > largest ? difference : largest;
    }
    return largest;
}

/* A quad over local x and y in -1..1 facing +z, uv (0, 0) at its top left (x -1, y 1). */
static BTBHGPUCustomMesh *quad_mesh(BTBHGPUWindow *window) {
    float vertices[4 * FLOATS];
    memset(vertices, 0, sizeof(vertices));
    for (uint32_t corner = 0u; corner < 4u; ++corner) {
        const float a = (corner == 1u || corner == 2u) ? 1.0f : -1.0f;
        const float b = corner < 2u ? 1.0f : -1.0f;
        float *vertex = &vertices[corner * FLOATS];
        vertex[0] = a;
        vertex[1] = b;
        vertex[5] = 1.0f;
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
    const uint32_t indices[6] = { 0u, 1u, 2u, 0u, 2u, 3u };
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create(window, vertices, (uint32_t)sizeof(vertices), 4u,
        indices, 6u, &report);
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
    BTBHGPUTexture *target;
    BTBHGPUTexture *frame;
    BTBHGPUTexture *atlas;        /* nearest, REPEAT, no mips */
    BTBHGPUTexture *ramp;         /* linear, clamped */
    BTBHGPUTexture *ramp_repeat;  /* the same, REPEAT */
    BTBHGPUTexture *ramp_srgb;    /* make_ramp_srgb's, sRGB */
    BTBHGPUTexture *other_ramp;   /* the ramp's bytes as a second texture (runs) */
    BTBHGPUTexture *solid;        /* 4 x 4 (255, 128, 0, 200): r 1 */
    BTBHGPUTexture *white;        /* 4 x 4 (200, 200, 200, 200): the fast unlit card's premultiplied white */
    BTBHGPUTexture *white_straight; /* 4 x 4 (255, 255, 255, 200) */
    BTBHGPUCustomMesh *quad;
} SmokeWindow;

static BTBHGPUTexture *flat_texture(BTBHGPUWindow *window, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    static Image image;
    image.width = 4u;
    image.height = 4u;
    for (uint32_t index = 0u; index < 16u; ++index) {
        image.pixels[index * 4u + 0u] = r;
        image.pixels[index * 4u + 1u] = g;
        image.pixels[index * 4u + 2u] = b;
        image.pixels[index * 4u + 3u] = a;
    }
    return texture_from(window, &image, BTBH_GPU_TEXTURE_FILTER_NEAREST, BTBH_GPU_TEXTURE_WRAP_CLAMP,
        BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
}

static SmokeWindow open_window(BTBHGPUDevice *device, uint32_t width, uint32_t height) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    smoke.width = width;
    smoke.height = height;
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH FX card smoke",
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
    smoke.atlas = texture_from(smoke.window, &atlas_image, BTBH_GPU_TEXTURE_FILTER_NEAREST,
        BTBH_GPU_TEXTURE_WRAP_REPEAT, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    smoke.ramp = texture_from(smoke.window, &ramp_image, BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP,
        BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    smoke.ramp_repeat = texture_from(smoke.window, &ramp_image, BTBH_GPU_TEXTURE_FILTER_NEAREST,
        BTBH_GPU_TEXTURE_WRAP_REPEAT, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    smoke.ramp_srgb = texture_from(smoke.window, &ramp_srgb_image, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB);
    smoke.other_ramp = texture_from(smoke.window, &ramp_image, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    smoke.solid = flat_texture(smoke.window, 255u, 128u, 0u, 200u);
    smoke.white = flat_texture(smoke.window, 200u, 200u, 200u, 200u);
    smoke.white_straight = flat_texture(smoke.window, 255u, 255u, 255u, 200u);
    smoke.quad = quad_mesh(smoke.window);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_custom_mesh_destroy(smoke->quad);
    BTBHGPUTexture *textures[] = {
        smoke->target, smoke->frame, smoke->atlas, smoke->ramp, smoke->ramp_repeat, smoke->ramp_srgb,
        smoke->other_ramp, smoke->solid, smoke->white, smoke->white_straight,
    };
    for (size_t index = 0u; index < sizeof(textures) / sizeof(textures[0]); ++index) {
        btbh_gpu_texture_destroy(textures[index]);
    }
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

/* ------------------------------------------------------------------------------------------------- scenes */

typedef struct Scene {
    float view_projection[16];
    float right[3];
    float up[3];
    float position[3];
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
    float instances[MAX_INSTANCES][FLOATS];
    uint32_t instance_count;
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    uint32_t batch_count;
} Scene;

/* What the card is: its batch's FX parameters (or a fast unlit card), its instance's custom floats and colour, the
   blend, the backdrop. */
typedef struct Card {
    bool plain;               /* the white fast unlit card (no surface variant) instead of an FX card */
    bool solid;               /* the FX card reads `solid` (r 1) instead of the atlas */
    int ramp;                 /* 0 the ramp, 1 none (grey), 2 the REPEAT ramp, 3 the sRGB ramp, 4 the other ramp */
    BTBHGPUSceneBlendMode blend;
    uint8_t transparency;
    float backdrop;           /* the backdrop's level, 0..1 (0: none, the clear colour black) */
    float backdrop_z;         /* where it stands (below 0) */
    float custom[4];
    bool no_custom;           /* the instance's custom floats left 0 (as a host that never sets them) */
    float colour[4];          /* the instance's colour (0: white) */
    float parameters0[4];
    float parameters1[4];
    float uv_scale[2];
    float uv_offset[2];
    float time;
    uint8_t flags2;
    /* The card's place: x and y in world units (0: it fills the render). A shift of (1/64, -1/64) puts a pixel's centre
       on the card's own centre, (0.5, 0.5). */
    float shift[2];
} Card;

static Card card_default(void) {
    Card card;
    memset(&card, 0, sizeof(card));
    card.blend = BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA;
    card.transparency = 1u;
    card.backdrop = 0.3f;
    card.backdrop_z = -0.5f;
    card.uv_scale[0] = 0.5f;
    card.uv_scale[1] = 0.5f;
    return card;
}

static uint8_t level_byte(float level) {
    return (uint8_t)(level * 255.0f + 0.5f);
}

static uint32_t add_instance(Scene *scene, float x, float y, float z, float scale, const float colour[4],
    const float custom[4]) {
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
    for (int channel = 0; channel < 4; ++channel) {
        out[16 + channel] = colour != NULL ? colour[channel] : 1.0f;
        out[20 + channel] = custom != NULL ? custom[channel] : 0.0f;
    }
    return index;
}

static BTBHGPUSceneGeometryBatch base_batch(const SmokeWindow *smoke) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = smoke->quad;
    batch.material_slot = -1;
    batch.instance_count = 1u;
    batch.albedo_red = batch.albedo_green = batch.albedo_blue = batch.albedo_alpha = 255u;
    batch.uv_scale_x = 1.0f;
    batch.uv_scale_y = 1.0f;
    batch.normal_scale = 1.0f;
    batch.roughness = 0.6f;
    batch.occlusion = 1.0f;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    batch.unlit_enabled = 1u;
    return batch;
}

static BTBHGPUSceneGeometryBatch card_batch(const SmokeWindow *smoke, const Card *card) {
    BTBHGPUSceneGeometryBatch batch = base_batch(smoke);
    batch.transparency_enabled = card->transparency;
    batch.blend_mode = card->blend;
    batch.flags2 = card->flags2;
    batch.surface_time = card->time;
    memcpy(batch.surface_parameters0, card->parameters0, sizeof(batch.surface_parameters0));
    if (card->plain) {
        /* (The fast unlit card: white, its alpha 200/255; premultiplied for the premultiplied blend and for the additive
           one without transparency, which add the colour as it is.) */
        const bool premultiplied = card->blend == BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA ||
            (card->blend == BTBH_GPU_SCENE_BLEND_ADDITIVE && card->transparency == 0u);
        batch.albedo_texture = premultiplied ? smoke->white : smoke->white_straight;
        return batch;
    }
    batch.surface_variant = BTBH_GPU_SCENE_SURFACE_FX_CARD;
    batch.albedo_texture = card->solid ? smoke->solid : smoke->atlas;
    batch.orm_texture = card->ramp == 1 ? NULL
        : (card->ramp == 2 ? smoke->ramp_repeat
            : (card->ramp == 3 ? smoke->ramp_srgb : (card->ramp == 4 ? smoke->other_ramp : smoke->ramp)));
    batch.uv_scale_x = card->uv_scale[0];
    batch.uv_scale_y = card->uv_scale[1];
    batch.uv_offset_x = card->uv_offset[0];
    batch.uv_offset_y = card->uv_offset[1];
    memcpy(batch.surface_parameters1, card->parameters1, sizeof(batch.surface_parameters1));
    return batch;
}

/* The window checks' perspective camera (the volumes' media and the cascades want one): from (0.4, 0.6, 3.2) at the
   origin, a fov of 0.9, depth 0..1 (near 0.1, far 60), column-major. Set while those checks run. */
static bool perspective_camera;

static void perspective(float view_projection[16], float position[3], float right[3], float up[3]) {
    const float eye[3] = { 0.4f, 0.6f, 3.2f };
    float forward[3] = { -eye[0], -eye[1], -eye[2] };
    float length = sqrtf(forward[0] * forward[0] + forward[1] * forward[1] + forward[2] * forward[2]);
    for (int axis = 0; axis < 3; ++axis) {
        forward[axis] /= length;
    }
    /* side = forward x (0, 1, 0); top = side x forward. */
    float side[3] = { -forward[2], 0.0f, forward[0] };
    length = sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
    for (int axis = 0; axis < 3; ++axis) {
        side[axis] /= length;
    }
    const float top[3] = { side[1] * forward[2] - side[2] * forward[1], side[2] * forward[0] - side[0] * forward[2],
        side[0] * forward[1] - side[1] * forward[0] };
    const float view[16] = {
        side[0], top[0], -forward[0], 0.0f,
        side[1], top[1], -forward[1], 0.0f,
        side[2], top[2], -forward[2], 0.0f,
        -(eye[0] * side[0] + eye[1] * side[1] + eye[2] * side[2]),
        -(eye[0] * top[0] + eye[1] * top[1] + eye[2] * top[2]),
        eye[0] * forward[0] + eye[1] * forward[1] + eye[2] * forward[2], 1.0f,
    };
    const float h = 1.0f / tanf(0.45f);
    const float r = 60.0f / (0.1f - 60.0f);
    const float projection[16] = {
        h, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * 0.1f, 0.0f,
    };
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += projection[k * 4 + row] * view[column * 4 + k];
            }
            view_projection[column * 4 + row] = sum;
        }
    }
    memcpy(position, eye, sizeof(eye));
    memcpy(right, side, sizeof(side));
    memcpy(up, top, sizeof(top));
}

/* An orthographic camera at z 5 looking down -z at the card (x and y -1..1 fill the render), depth 0.5 - 0.1 z (or,
   while perspective_camera is set, the perspective one); no light but the ambient; the post's tone map the identity;
   the backdrop (opaque, unlit) at backdrop_z, the card at 0. */
static void scene_begin(Scene *scene, float backdrop, float backdrop_z, const SmokeWindow *smoke) {
    memset(scene, 0, sizeof(*scene));
    static const float view_projection[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, -0.1f, 0.0f,
        0.0f, 0.0f, 0.5f, 1.0f,
    };
    memcpy(scene->view_projection, view_projection, sizeof(view_projection));
    scene->right[0] = 1.0f;
    scene->up[1] = 1.0f;
    scene->position[2] = 5.0f;
    if (perspective_camera) {
        perspective(scene->view_projection, scene->position, scene->right, scene->up);
    }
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
    post->upscale_mode = (uint8_t)BTBH_GPU_SCENE_UPSCALE_LINEAR;
    if (backdrop > 0.0f) {
        BTBHGPUSceneGeometryBatch back = base_batch(smoke);
        back.albedo_red = back.albedo_green = back.albedo_blue = level_byte(backdrop);
        back.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
        back.first_instance = add_instance(scene, 0.0f, 0.0f, backdrop_z, 2.0f, NULL, NULL);
        scene->batches[scene->batch_count++] = back;
    }
}

static void add_card(Scene *scene, const SmokeWindow *smoke, const Card *card) {
    BTBHGPUSceneGeometryBatch batch = card_batch(smoke, card);
    const bool coloured = card->colour[0] != 0.0f || card->colour[1] != 0.0f || card->colour[2] != 0.0f ||
        card->colour[3] != 0.0f;
    batch.first_instance = add_instance(scene, card->shift[0], card->shift[1], 0.0f, 1.0f,
        coloured ? card->colour : NULL, card->no_custom ? NULL : card->custom);
    scene->batches[scene->batch_count++] = batch;
}

static void build(Scene *scene, const SmokeWindow *smoke, const Card *card) {
    scene_begin(scene, card->backdrop, card->backdrop_z, smoke);
    add_card(scene, smoke, card);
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
        scene->view_projection, scene->right, scene->up, scene->position,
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

static uint8_t *render_card(SmokeWindow *smoke, const Card *card, const char *name) {
    static Scene scene;
    build(&scene, smoke, card);
    return render(smoke, &scene, name);
}

static uint8_t *present(SmokeWindow *smoke, const Scene *scene, uint32_t frames, const char *name) {
    BTBHGPUSceneReport report;
    for (uint32_t frame = 0u; frame < frames; ++frame) {
        memset(&report, 0, sizeof(report));
        const BTBHGPUResult result = smoke_present_instances(smoke->window,
            shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3],
            shaders.paths[4], shaders.paths[5], shaders.paths[6], shaders.paths[7],
            shaders.paths[8], shaders.paths[9], shaders.paths[10],
            SMOKE_SHADER_FORMAT, smoke->width, smoke->height,
            scene->view_projection, scene->right, scene->up, scene->position,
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
    uint8_t *pixels = read_texture(smoke->window, smoke->frame);
    dump(name, pixels, smoke->width, smoke->height);
    return pixels;
}

/* ------------------------------------------------------------------------------------------------- the CPU's card */

/* The CPU's taps at pixel (px, py): the frames' sample and the noise g (the noise tap's when the card takes one,
   *tapped); false where a tap is ambiguous in what is used (`every_channel`: the colour's too; otherwise the coverage
   and the g the erosion takes) or the pixel is off the card. */
static bool cpu_taps(const Card *card, int px, int py, bool lean, bool every_channel, float sample[4], float *g,
    bool *tapped) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.surface_variant = BTBH_GPU_SCENE_SURFACE_FX_CARD;
    batch.uv_scale_x = card->uv_scale[0];
    batch.uv_scale_y = card->uv_scale[1];
    batch.uv_offset_x = card->uv_offset[0];
    batch.uv_offset_y = card->uv_offset[1];
    memcpy(batch.surface_parameters0, card->parameters0, sizeof(batch.surface_parameters0));
    memcpy(batch.surface_parameters1, card->parameters1, sizeof(batch.surface_parameters1));
    batch.surface_time = card->time;
    const uint32_t columns = btbh_gpu_fx_card_columns(&batch);
    const uint32_t count = btbh_gpu_fx_card_frame_count(&batch);
    /* (The pixel's world x is 2 (px + 0.5) / SIZE - 1 and y 1 - 2 (py + 0.5) / SIZE; the card's own u and v from them.) */
    const float uv[2] = {
        ((float)px + 0.5f) / (float)SIZE - 0.5f * card->shift[0],
        ((float)py + 0.5f) / (float)SIZE + 0.5f * card->shift[1],
    };
    if (!(uv[0] > 0.0f && uv[0] < 1.0f && uv[1] > 0.0f && uv[1] < 1.0f)) {
        return false;
    }
    BTBHGPUSceneFxUniforms uniforms;
    btbh_gpu_fx_card_pack(&batch, RAMP_WIDTH, RAMP_HEIGHT, 0u, &uniforms);
    const float w = btbh_gpu_fx_card_finite(card->custom[3]);
    *tapped = !lean && (uniforms.noise[3] > 0.5f || w != 0.0f);
    const uint32_t mask = every_channel ? 0xfu : (*tapped ? 0x8u : 0xau);
    const float tc[2] = { uv[0] * card->uv_scale[0] + card->uv_offset[0], uv[1] * card->uv_scale[1] + card->uv_offset[1] };
    const BTBHGPUFxCardFrames frames = btbh_gpu_fx_card_frames(card->custom[2], count, lean);
    uint32_t cell[2];
    btbh_gpu_fx_card_cell(frames.first, columns, cell);
    float at[2] = { tc[0] + (float)cell[0] * card->uv_scale[0], tc[1] + (float)cell[1] * card->uv_scale[1] };
    if (!atlas_nearest(at, 0.02f, mask, sample)) {
        return false;
    }
    if (!lean && frames.blend > 0.0f && count > 1u) {
        btbh_gpu_fx_card_cell(frames.second, columns, cell);
        at[0] = tc[0] + (float)cell[0] * card->uv_scale[0];
        at[1] = tc[1] + (float)cell[1] * card->uv_scale[1];
        float next[4];
        if (!atlas_nearest(at, 0.02f, mask, next)) {
            return false;
        }
        for (int channel = 0; channel < 4; ++channel) {
            sample[channel] += (next[channel] - sample[channel]) * frames.blend;
        }
    }
    *g = sample[1];
    if (*tapped) {
        const float scroll[2] = { uniforms.noise[0], uniforms.noise[1] };
        float coordinate[2];
        btbh_gpu_fx_card_noise_coordinate(uv, uniforms.noise[2] > 0.5f, scroll, w, coordinate);
        float noise[4];
        if (!atlas_nearest(coordinate, 0.01f, 0x2u, noise)) {
            return false;
        }
        *g = noise[1];
    }
    return true;
}

/* The CPU's FX card at pixel (px, py): false where its taps are ambiguous (left out); *kept false where it is
   discarded; else its linear light over the backdrop's (`back`, as measured) in `light`. The noise's change over a
   pixel is the quad's (fine derivatives: the pixel's partners across x and y, which coarse ones equal where the noise
   is linear across the quad); *faint where the edge's fade leaves less than half the card (a kept pixel that may look
   like the backdrop). */
static bool cpu_card(const Card *card, int px, int py, bool lean, bool every_channel, const float back[3], bool *kept,
    bool *faint, float light[3]) {
    float sample[4];
    float g;
    bool tapped;
    *faint = false;
    if (!cpu_taps(card, px, py, lean, every_channel, sample, &g, &tapped)) {
        return false;
    }
    float partner[4];
    float g_x;
    float g_y;
    bool unused;
    if (!cpu_taps(card, px ^ 1, py, lean, false, partner, &g_x, &unused) ||
        !cpu_taps(card, px, py ^ 1, lean, false, partner, &g_y, &unused)) {
        return false;
    }
    const float g_width = fabsf(g_x - g) + fabsf(g_y - g);
    const float colour[4] = {
        card->colour[3] != 0.0f ? card->colour[0] : 1.0f,
        card->colour[3] != 0.0f ? card->colour[1] : 1.0f,
        card->colour[3] != 0.0f ? card->colour[2] : 1.0f,
        card->colour[3] != 0.0f ? card->colour[3] : 1.0f,
    };
    const float coverage = sample[3] * colour[3];
    float edge;
    float band;
    const float threshold = btbh_gpu_fx_card_threshold(card->custom[0]);
    *kept = btbh_gpu_fx_card_erosion(g, threshold, g_width, card->parameters0[1], &edge, &band);
    if (!*kept) {
        return true;
    }
    *faint = edge < 0.5f;
    float coordinate[2];
    btbh_gpu_fx_card_ramp_coordinate(sample[0] + (1.0f - sample[0]) * band, card->custom[1],
        card->ramp == 1 ? 2u : RAMP_WIDTH, card->ramp == 1 ? 1u : RAMP_HEIGHT, coordinate);
    float ramp[4];
    if (card->ramp == 1) {
        const float r = (coordinate[0] - 0.25f) * 2.0f;
        const float clamped = r < 0.0f ? 0.0f : (r > 1.0f ? 1.0f : r);
        ramp[0] = ramp[1] = ramp[2] = clamped;
        ramp[3] = 1.0f;
    } else {
        ramp_bilinear(coordinate, card->ramp == 3, ramp);
    }
    const uint32_t way = card->blend == BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA ||
            (card->blend == BTBH_GPU_SCENE_BLEND_ADDITIVE && card->transparency == 0u)
        ? BTBH_GPU_FX_CARD_BLEND_PREMULTIPLIED
        : (card->blend == BTBH_GPU_SCENE_BLEND_MULTIPLIED ? BTBH_GPU_FX_CARD_BLEND_TOWARD_WHITE
                                                         : BTBH_GPU_FX_CARD_BLEND_STRAIGHT);
    float output[4];
    btbh_gpu_fx_card_output(ramp, colour, coverage, edge, band, card->parameters0[2], way, output);
    for (int channel = 0; channel < 3; ++channel) {
        float value;
        switch (card->blend) {
            case BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA:
                value = output[channel] + back[channel] * (1.0f - output[3]);
                break;
            case BTBH_GPU_SCENE_BLEND_ADDITIVE:
                value = (card->transparency != 0u ? output[channel] * output[3] : output[channel]) + back[channel];
                break;
            case BTBH_GPU_SCENE_BLEND_MULTIPLIED:
                value = output[channel] * back[channel];
                break;
            default:
                value = output[channel] * output[3] + back[channel] * (1.0f - output[3]);
                break;
        }
        light[channel] = value > 1.0f ? 1.0f : value;
    }
    return true;
}

typedef struct Comparison {
    uint32_t compared;
    uint32_t skipped;
    uint32_t kept;
    uint32_t discarded;
    uint32_t wrong_discard;   /* discarded where the CPU keeps, or kept where it discards */
    uint32_t faint;           /* kept pixels the edge's fade leaves less than half of, compared */
    float largest;            /* the largest difference over the kept pixels, in 8-bit sRGB levels */
} Comparison;

/* The colour comparisons' tolerance, in the picture's 8-bit sRGB levels, its dither taken out: the post rounds to half
   a level; the GPU's bilinear filter weighs two texels with a fixed-point weight whose precision is the GPU's own (8
   bits on the RTX 3070 Ti, as few as 4 under Vulkan's minimum, Apple's unpublished), an error that scales with the
   ramp's step between texels and grows in the sRGB picture's dark end, where a linear step spans more levels; the
   scene's half floats keep 11 bits. On the RTX: at most 1.0 levels off (0.71 the sRGB ramp, which make_ramp_srgb keeps
   out of the dark end and on a third of the linear ramp's step; on the linear ramp's bytes it was 2.1). Two and a half
   levels, where a ramp read half a texel or half a row off is 25 to 90 levels off. */
#define LEVELS_TOLERANCE 2.5f

/* The picture against the CPU's card: each kept pixel's colour within `tolerance` levels, each discarded pixel the
   backdrop's (`backdrop`, the backdrop alone) to the byte. colour false: only kept or discarded. */
static Comparison compare_card(const uint8_t *picture, const uint8_t *backdrop, const Card *card, bool lean,
    bool colour, float tolerance, const char *what) {
    Comparison result;
    memset(&result, 0, sizeof(result));
    for (int py = 0; py < (int)SIZE; ++py) {
        for (int px = 0; px < (int)SIZE; ++px) {
            bool kept = false;
            bool faint = false;
            float light[3];
            const size_t at = ((size_t)py * SIZE + (size_t)px) * 4u;
            const float back[3] = {
                level_linear(backdrop[at + 0u], px, py, SIZE),
                level_linear(backdrop[at + 1u], px, py, SIZE),
                level_linear(backdrop[at + 2u], px, py, SIZE),
            };
            if (!cpu_card(card, px, py, lean, colour, back, &kept, &faint, light) || (kept && faint && !colour)) {
                result.skipped += 1u;
                continue;
            }
            result.compared += 1u;
            const bool same_as_backdrop = memcmp(&picture[at], &backdrop[at], 4u) == 0;
            if (((!kept && !same_as_backdrop) || (kept && !colour && same_as_backdrop)) && result.wrong_discard < 4u) {
                fprintf(stderr, "%s: pixel (%d, %d) %s, the CPU's %s\n", what, px, py,
                    same_as_backdrop ? "discarded" : "kept", kept ? "kept" : "discarded");
            }
            if (!kept) {
                result.discarded += 1u;
                result.wrong_discard += same_as_backdrop ? 0u : 1u;
                continue;
            }
            result.kept += 1u;
            if (!colour) {
                result.wrong_discard += same_as_backdrop ? 1u : 0u;
                continue;
            }
            result.faint += faint ? 1u : 0u;
            for (int channel = 0; channel < 3; ++channel) {
                const float got = (float)picture[at + (size_t)channel] / 255.0f - post_dither(px, py, SIZE);
                const float error = fabsf(got - linear_srgb(light[channel])) * 255.0f;
                if (error > tolerance && error > result.largest) {
                    fprintf(stderr, "%s: pixel (%d, %d) channel %d: level %u, the CPU's light %.4f (%.2f levels off)\n",
                        what, px, py, channel, (unsigned)picture[at + (size_t)channel], (double)light[channel],
                        (double)error);
                }
                result.largest = error > result.largest ? error : result.largest;
            }
        }
    }
    printf("  %-48s %4u compared (%3u left out), %4u kept, %4u discarded, %u misplaced", what, result.compared,
        result.skipped, result.kept, result.discarded, result.wrong_discard);
    if (colour) {
        printf(", at most %.2f levels off", (double)result.largest);
        if (result.faint > 0u) {
            printf(" (%u faint)", result.faint);
        }
    }
    printf("\n");
    assert(result.wrong_discard == 0u);
    assert(!colour || result.largest <= tolerance);
    assert(result.compared > TEXELS / 2u);
    checks += 1;
    return result;
}

/* ------------------------------------------------------------------------------------------------- the colour */

static uint8_t *backdrop_alone(SmokeWindow *smoke, float level, const char *name) {
    static Scene scene;
    scene_begin(&scene, level, -0.5f, smoke);
    return render(smoke, &scene, name);
}

static void check_colour(SmokeWindow *smoke) {
    puts("the colour (into a target, against the CPU's):");
    uint8_t *back = backdrop_alone(smoke, 0.3f, "backdrop");
    uint8_t *light_back = backdrop_alone(smoke, 0.8f, "backdrop-light");
    static const struct {
        const char *name;
        float row;
        int ramp;
        BTBHGPUSceneBlendMode blend;
        uint8_t transparency;
        float colour;
        bool light;
    } cases[] = {
        { "row 0, premultiplied", 0.0f, 0, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u, 0.0f, false },
        { "row 1", 1.0f, 0, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u, 0.0f, false },
        { "row 15 (the last)", 15.0f, 0, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u, 0.0f, false },
        { "row 1.5 (rows 1 and 2 blended)", 1.5f, 0, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u, 0.0f, false },
        { "row 40 (clamped to 15)", 40.0f, 0, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u, 0.0f, false },
        { "additive with transparency", 4.0f, 0, BTBH_GPU_SCENE_BLEND_ADDITIVE, 1u, 0.0f, false },
        { "additive without transparency", 4.0f, 0, BTBH_GPU_SCENE_BLEND_ADDITIVE, 0u, 0.0f, false },
        { "straight alpha", 6.0f, 0, BTBH_GPU_SCENE_BLEND_ALPHA, 1u, 0.0f, false },
        { "multiplied over a light backdrop", 8.0f, 0, BTBH_GPU_SCENE_BLEND_MULTIPLIED, 1u, 0.0f, true },
        { "an instance colour of 3 (HDR)", 2.0f, 0, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u, 3.0f, false },
        { "no ramp (the grey ramp)", 0.0f, 1, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u, 0.0f, false },
        { "an sRGB ramp", 3.0f, 3, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u, 0.0f, false },
    };
    for (size_t index = 0u; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        Card card = card_default();
        card.custom[1] = cases[index].row;
        card.ramp = cases[index].ramp;
        card.blend = cases[index].blend;
        card.transparency = cases[index].transparency;
        card.backdrop = cases[index].light ? 0.8f : 0.3f;
        if (cases[index].colour > 0.0f) {
            card.colour[0] = cases[index].colour;
            card.colour[1] = 1.0f;
            card.colour[2] = 0.5f;
            card.colour[3] = 1.0f;
        }
        char name[64];
        (void)snprintf(name, sizeof(name), "colour-%u", (unsigned)index);
        uint8_t *picture = render_card(smoke, &card, name);
        (void)compare_card(picture, cases[index].light ? light_back : back, &card, false, true, LEVELS_TOLERANCE,
            cases[index].name);
        free(picture);
    }
    /* A row of +infinity is the last row, -infinity row 0, to the byte (taken flat: interpolated, either would be a NaN,
       row 0). */
    for (int sign = 0; sign < 2; ++sign) {
        Card row_card = card_default();
        row_card.custom[1] = sign == 0 ? 15.0f : 0.0f;
        uint8_t *whole = render_card(smoke, &row_card, "row-whole");
        row_card.custom[1] = sign == 0 ? INFINITY : -INFINITY;
        uint8_t *infinite = render_card(smoke, &row_card, "row-infinite");
        const uint32_t count = differing(whole, infinite, TEXELS);
        printf("  a row of %sinfinity against row %s: %u pixels differ\n", sign == 0 ? "+" : "-", sign == 0 ? "15" : "0",
            count);
        assert(count == 0u);
        checks += 1;
        free(whole);
        free(infinite);
    }
    /* A REPEAT ramp draws as the clamped one, to the byte (the renderer's own sampler: r 1 stays the hot end), with the
       band pushing r to 1. */
    Card card = card_default();
    card.custom[0] = 0.3f;
    card.custom[1] = 5.0f;
    card.parameters0[1] = 1.0f;
    card.parameters0[2] = 1.5f;
    uint8_t *clamped = render_card(smoke, &card, "ramp-clamped");
    card.ramp = 2;
    uint8_t *repeated = render_card(smoke, &card, "ramp-repeat");
    const uint32_t count = differing(clamped, repeated, TEXELS);
    printf("  a REPEAT ramp against the clamped one (the band at r 1): %u pixels differ\n", count);
    assert(count == 0u);
    checks += 1;
    free(clamped);
    free(repeated);
    free(back);
    free(light_back);
}

/* ------------------------------------------------------------------------------------------------- erosion */

static void check_erosion(SmokeWindow *smoke) {
    puts("erosion (into a target):");
    uint8_t *back = backdrop_alone(smoke, 0.3f, "erosion-backdrop");
    Card card = card_default();
    card.no_custom = true;
    uint8_t *none = render_card(smoke, &card, "erosion-none");
    card.no_custom = false;
    card.custom[0] = 0.0f;
    uint8_t *zero = render_card(smoke, &card, "erosion-0");
    card.custom[0] = nan_value();
    uint8_t *nan_threshold = render_card(smoke, &card, "erosion-nan");
    card.custom[0] = -0.5f;
    uint8_t *negative = render_card(smoke, &card, "erosion-negative");
    const uint32_t zero_count = differing(none, zero, TEXELS);
    const uint32_t nan_count = differing(none, nan_threshold, TEXELS);
    const uint32_t negative_count = differing(none, negative, TEXELS);
    printf("  t 0, a NaN t and t -0.5 against no custom floats: %u, %u and %u pixels differ\n", zero_count, nan_count,
        negative_count);
    assert(zero_count == 0u && nan_count == 0u && negative_count == 0u);
    checks += 1;
    /* t 0.5 (between the noise's levels 124 and 128): discarded exactly where the frame's noise is below it. */
    card.custom[0] = 127.5f / 255.0f;
    uint8_t *half = render_card(smoke, &card, "erosion-half");
    const Comparison eroded = compare_card(half, back, &card, false, true, LEVELS_TOLERANCE, "t 0.5");
    assert(eroded.discarded > 500u && eroded.kept > 500u);
    /* The band (width 0.25, gain 2.5): toward the ramp's hot end near the line, brighter. */
    card.parameters0[1] = 0.25f;
    card.parameters0[2] = 2.5f;
    card.custom[1] = 3.0f;
    uint8_t *band = render_card(smoke, &card, "erosion-band");
    (void)compare_card(band, back, &card, false, true, LEVELS_TOLERANCE, "t 0.5 with a band 0.25 wide, gain 2.5");
    /* t 1: nothing drawn; t +infinity as t 1 (taken flat, it reaches the fragment as it is: interpolated it would be a
       NaN, and draw the card whole); t -infinity as no custom floats. */
    card.custom[0] = 1.0f;
    uint8_t *all = render_card(smoke, &card, "erosion-1");
    const uint32_t all_count = differing(all, back, TEXELS);
    card.custom[0] = INFINITY;
    uint8_t *plus = render_card(smoke, &card, "erosion-plus-infinity");
    const uint32_t plus_count = differing(plus, back, TEXELS);
    Card unbanded = card_default();
    unbanded.custom[0] = -INFINITY;
    uint8_t *minus = render_card(smoke, &unbanded, "erosion-minus-infinity");
    const uint32_t minus_count = differing(minus, none, TEXELS);
    printf("  t 1 and t +infinity: %u and %u pixels differ from the backdrop alone; t -infinity: %u from no custom "
        "floats\n", all_count, plus_count, minus_count);
    assert(all_count == 0u && plus_count == 0u && minus_count == 0u);
    checks += 1;
    free(plus);
    free(minus);
    /* The edge's fade over one pixel's change of the noise: one frame over the whole atlas (uv_scale 1, half a texel
       in, so each pixel reads the centre of texel 2 px + 1), whose noise steps 4 levels from pixel to pixel across each
       quad (8/255 a pixel by fwidth); at t 126/255 the pixels whose noise is 128/255 or 132/255 keep a quarter and three
       quarters of the card, against the CPU's edge from the same quad's differences. A card drawn without the fade, or
       with another fwidth, is far off on them. */
    Card faded = card_default();
    faded.uv_scale[0] = faded.uv_scale[1] = 1.0f;
    faded.uv_offset[0] = faded.uv_offset[1] = 0.5f / (float)ATLAS;
    faded.custom[0] = 126.0f / 255.0f;
    faded.custom[1] = 5.0f;
    uint8_t *edge = render_card(smoke, &faded, "erosion-edge");
    const Comparison edges = compare_card(edge, back, &faded, false, true, LEVELS_TOLERANCE,
        "the edge's fade, the noise changing inside each quad");
    assert(edges.faint > 100u && edges.kept > 500u && edges.discarded > 500u);
    free(edge);
    free(back);
    free(none);
    free(zero);
    free(nan_threshold);
    free(negative);
    free(half);
    free(band);
    free(all);
}

/* ------------------------------------------------------------------------------------------------- the flipbook */

static void check_frames(SmokeWindow *smoke) {
    puts("the flipbook (into a target):");
    uint8_t *back = backdrop_alone(smoke, 0.3f, "frames-backdrop");
    static const struct {
        const char *name;
        float z;
        float count;
        float columns;
        float scale;
        float offset[2];
    } cases[] = {
        { "z 0 (frame 0)", 0.0f, 0.0f, 0.0f, 0.5f, { 0.0f, 0.0f } },
        { "z 1 (frame 1)", 1.0f, 0.0f, 0.0f, 0.5f, { 0.0f, 0.0f } },
        { "z 1.5 (frames 1 and 2)", 1.5f, 0.0f, 0.0f, 0.5f, { 0.0f, 0.0f } },
        { "z 3.5 (frame 3 into frame 0)", 3.5f, 0.0f, 0.0f, 0.5f, { 0.0f, 0.0f } },
        { "z -1 (the last frame)", -1.0f, 0.0f, 0.0f, 0.5f, { 0.0f, 0.0f } },
        { "a 3-frame loop, z 2.5 (frame 2 into 0)", 2.5f, 3.0f, 0.0f, 0.5f, { 0.0f, 0.0f } },
        { "a grid in the atlas's corner, z 3.25", 3.25f, 4.0f, 2.0f, 0.25f, { 0.5f, 0.0f } },
    };
    for (size_t index = 0u; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        Card card = card_default();
        card.custom[1] = 2.0f;
        card.custom[2] = cases[index].z;
        card.parameters0[3] = cases[index].count;
        card.parameters1[3] = cases[index].columns;
        card.uv_scale[0] = card.uv_scale[1] = cases[index].scale;
        card.uv_offset[0] = cases[index].offset[0];
        card.uv_offset[1] = cases[index].offset[1];
        char name[64];
        (void)snprintf(name, sizeof(name), "frames-%u", (unsigned)index);
        uint8_t *picture = render_card(smoke, &card, name);
        (void)compare_card(picture, back, &card, false, true, LEVELS_TOLERANCE, cases[index].name);
        free(picture);
    }
    /* A NaN z is frame 0, to the byte. */
    Card card = card_default();
    card.custom[1] = 2.0f;
    uint8_t *frame0 = render_card(smoke, &card, "frames-zero");
    card.custom[2] = nan_value();
    uint8_t *nan_frame = render_card(smoke, &card, "frames-nan");
    const uint32_t count = differing(frame0, nan_frame, TEXELS);
    printf("  a NaN z against z 0: %u pixels differ\n", count);
    assert(count == 0u);
    checks += 1;
    free(frame0);
    free(nan_frame);
    free(back);
}

/* ------------------------------------------------------------------------------------------------- the noise tap */

static void check_noise(SmokeWindow *smoke) {
    puts("the noise tap (into a target; kept or discarded where the CPU's tap says):");
    uint8_t *back = backdrop_alone(smoke, 0.3f, "noise-backdrop");
    static const struct {
        const char *name;
        float scroll[2];
        float time;
        float polar;
        float w;
    } cases[] = {
        { "the scroll (0.25, -0.5) at 1.3 s", { 0.25f, -0.5f }, 1.3f, 0.0f, 0.0f },
        { "custom w 0.25", { 0.0f, 0.0f }, 0.0f, 0.0f, 0.25f },
        { "custom w 0.7", { 0.0f, 0.0f }, 0.0f, 0.0f, 0.7f },
        { "custom w 0.7 with the scroll", { 0.25f, -0.5f }, 1.3f, 0.0f, 0.7f },
        { "the scroll at 36,000.37 s (offset in double)", { -1.2f, 0.3f }, 36000.37f, 0.0f, 0.0f },
        { "the polar mapping", { 0.0f, 0.0f }, 0.0f, 1.0f, 0.0f },
        { "the polar mapping with w 0.25", { 0.0f, 0.0f }, 0.0f, 1.0f, 0.25f },
        { "the polar mapping scrolled, with w 0.7", { 0.1f, 0.2f }, 2.0f, 1.0f, 0.7f },
    };
    uint8_t *pictures[8];
    for (size_t index = 0u; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        Card card = card_default();
        card.custom[0] = 127.5f / 255.0f;
        card.custom[3] = cases[index].w;
        card.parameters1[0] = cases[index].scroll[0];
        card.parameters1[1] = cases[index].scroll[1];
        card.parameters1[2] = cases[index].polar;
        card.time = cases[index].time;
        char name[64];
        (void)snprintf(name, sizeof(name), "noise-%u", (unsigned)index);
        pictures[index] = render_card(smoke, &card, name);
        const Comparison result = compare_card(pictures[index], back, &card, false, false, 0.0f, cases[index].name);
        assert(result.kept > 300u && result.discarded > 300u);
    }
    /* Two cards on one frame at one threshold, w 0.25 and 0.7: they erode apart. */
    uint32_t apart = 0u;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        const bool kept_a = memcmp(&pictures[1][index * 4u], &back[index * 4u], 4u) != 0;
        const bool kept_b = memcmp(&pictures[2][index * 4u], &back[index * 4u], 4u) != 0;
        apart += kept_a != kept_b ? 1u : 0u;
    }
    printf("  two cards on one frame and threshold, w 0.25 and 0.7: %u pixels kept by one and not the other\n", apart);
    assert(apart > 500u);
    checks += 1;
    /* The polar mapping's exact centre: the card shifted by (1/64, -1/64) so that pixel (32, 32)'s centre is the card's
       (0.5, 0.5), where the angle is taken as 0 (atan2 has no value there; Metal's fast math gives none), half a texel
       in so that the frame taps read texel centres; w 0.3 puts the centre's tap mid-block. Every pixel kept or
       discarded where the CPU's says, and the centre pixel itself kept with the CPU's colour (its quad's top left: fine
       and coarse derivatives agree there). */
    {
        Card centre = card_default();
        centre.shift[0] = 1.0f / (float)SIZE;
        centre.shift[1] = -1.0f / (float)SIZE;
        centre.uv_offset[0] = centre.uv_offset[1] = 0.5f / (float)ATLAS;
        centre.parameters1[2] = 1.0f;
        centre.custom[0] = 0.1f;
        centre.custom[1] = 2.0f;
        centre.custom[3] = 0.3f;
        uint8_t *picture = render_card(smoke, &centre, "polar-centre");
        (void)compare_card(picture, back, &centre, false, false, 0.0f, "the polar mapping, a pixel on its centre");
        bool kept = false;
        bool faint = false;
        float light[3];
        const size_t at = ((size_t)32 * SIZE + 32u) * 4u;
        const float centre_back[3] = {
            level_linear(back[at + 0u], 32, 32, SIZE),
            level_linear(back[at + 1u], 32, 32, SIZE),
            level_linear(back[at + 2u], 32, 32, SIZE),
        };
        assert(cpu_card(&centre, 32, 32, false, true, centre_back, &kept, &faint, light) && kept);
        float largest = 0.0f;
        for (int channel = 0; channel < 3; ++channel) {
            const float got = (float)picture[at + (size_t)channel] / 255.0f - post_dither(32, 32, SIZE);
            const float error = fabsf(got - linear_srgb(light[channel])) * 255.0f;
            largest = error > largest ? error : largest;
        }
        printf("  the polar mapping's centre pixel: (%u, %u, %u), %.2f levels from the CPU's\n", (unsigned)picture[at],
            (unsigned)picture[at + 1u], (unsigned)picture[at + 2u], (double)largest);
        assert(largest <= LEVELS_TOLERANCE);
        checks += 1;
        free(picture);
    }
    /* The polar mapping's centre: no NaN there (each pixel round it the backdrop's or a card's colour, never black). */
    uint32_t black = 0u;
    for (int py = 28; py < 36; ++py) {
        for (int px = 28; px < 36; ++px) {
            const uint8_t *pixel = &pictures[5][((size_t)py * SIZE + (size_t)px) * 4u];
            black += pixel[0] == 0u && pixel[1] == 0u && pixel[2] == 0u ? 1u : 0u;
        }
    }
    printf("  the polar mapping's centre: %u black pixels round it\n", black);
    assert(black == 0u);
    checks += 1;
    for (size_t index = 0u; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        free(pictures[index]);
    }
    /* Custom w 0, -0, a NaN and the infinities: as w 0, to the byte; and w 0 as a card that never set it. A grid of
       several frames, so that a noise tap would read another noise. */
    Card card = card_default();
    card.custom[0] = 127.5f / 255.0f;
    card.custom[2] = 1.0f;
    card.no_custom = false;
    uint8_t *w0 = render_card(smoke, &card, "w-0");
    const float others[4] = { -0.0f, nan_value(), INFINITY, -INFINITY };
    for (int index = 0; index < 4; ++index) {
        card.custom[3] = others[index];
        uint8_t *picture = render_card(smoke, &card, "w-other");
        const uint32_t count = differing(w0, picture, TEXELS);
        printf("  custom w %s against w 0: %u pixels differ\n",
            index == 0 ? "-0" : (index == 1 ? "NaN" : (index == 2 ? "+infinity" : "-infinity")), count);
        assert(count == 0u);
        checks += 1;
        free(picture);
    }
    /* (w 0 reads the frame's own noise, the CPU's reference without a tap.) */
    card.custom[3] = 0.0f;
    (void)compare_card(w0, back, &card, false, true, LEVELS_TOLERANCE, "w 0: the frame's own noise (no noise tap)");
    free(w0);
    free(back);
}

/* ------------------------------------------------------------------------------------------------- the fast unlit twin */

/* The solid FX card with no ramp (r 1: the grey ramp's white end, alpha 1) is the white fast unlit card: c the colours,
   alpha the coverage. */
static Card twin(bool plain, BTBHGPUSceneBlendMode blend, uint8_t transparency) {
    Card card = card_default();
    card.plain = plain;
    card.solid = true;
    card.ramp = 1;
    card.blend = blend;
    card.transparency = transparency;
    card.custom[0] = 0.0f;
    return card;
}

static void expect_twins(const uint8_t *fx, const uint8_t *plain, uint32_t texels, const char *what, int levels) {
    const uint32_t count = differing(fx, plain, texels);
    const int largest = largest_level(fx, plain, texels);
    printf("  %-58s %u pixels differ (largest %d)\n", what, count, largest);
    assert(largest <= levels);
    checks += 1;
}

static void check_twin(SmokeWindow *smoke) {
    puts("the FX card against the white fast unlit card (into a target):");
    static const struct {
        const char *name;
        BTBHGPUSceneBlendMode blend;
        uint8_t transparency;
    } blends[] = {
        { "premultiplied", BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u },
        { "additive with transparency", BTBH_GPU_SCENE_BLEND_ADDITIVE, 1u },
        { "additive without transparency", BTBH_GPU_SCENE_BLEND_ADDITIVE, 0u },
        { "straight alpha", BTBH_GPU_SCENE_BLEND_ALPHA, 1u },
        { "multiplied", BTBH_GPU_SCENE_BLEND_MULTIPLIED, 1u },
    };
    for (size_t index = 0u; index < sizeof(blends) / sizeof(blends[0]); ++index) {
        Card fx = twin(false, blends[index].blend, blends[index].transparency);
        Card plain = twin(true, blends[index].blend, blends[index].transparency);
        uint8_t *a = render_card(smoke, &fx, "twin-fx");
        uint8_t *b = render_card(smoke, &plain, "twin-plain");
        expect_twins(a, b, TEXELS, blends[index].name, 0);
        free(a);
        free(b);
    }
    /* The soft fade, the backdrop 0.1 behind the card and a fade of 0.5: _soft against production_model_unlit_soft. */
    Card fx = twin(false, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u);
    Card plain = twin(true, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u);
    fx.backdrop_z = plain.backdrop_z = -0.1f;
    fx.parameters0[0] = plain.parameters0[0] = 0.5f;
    uint8_t *unfaded = render_card(smoke, &fx, "soft-unflagged");
    fx.flags2 = plain.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE;
    uint8_t *a = render_card(smoke, &fx, "soft-fx");
    uint8_t *b = render_card(smoke, &plain, "soft-plain");
    const uint32_t faded = differing(unfaded, a, TEXELS);
    printf("  the soft fade fades %u pixels\n", faded);
    assert(faded > TEXELS / 2u);
    expect_twins(a, b, TEXELS, "with the soft fade (0.5, the backdrop 0.1 behind)", 0);
    free(unfaded);
    free(a);
    free(b);
    /* The cover's bits are ignored (a cover whose layers lay snow and mud on everything facing up and the camera, set on
       the window): the FX card with COVER_0 draws as without it. */
    BTBHGPUSceneCover cover;
    memset(&cover, 0, sizeof(cover));
    for (uint32_t layer = 0u; layer < BTBH_GPU_SCENE_COVER_LAYER_COUNT; ++layer) {
        cover.layers[layer].color[0] = 1.0f;
        cover.layers[layer].color[1] = 0.5f;
        cover.layers[layer].amount = 1.0f;
        cover.layers[layer].slope_degrees = 80.0f;
        cover.layers[layer].edge_degrees = 20.0f;
        cover.layers[layer].noise_scale = 2.0f;
        cover.layers[layer].roughness = 0.3f;
        cover.layers[layer].pattern = (uint8_t)(layer == 0u ? BTBH_GPU_SCENE_COVER_SNOW : BTBH_GPU_SCENE_COVER_MUD);
    }
    BTBHGPUSceneReport cover_report;
    memset(&cover_report, 0, sizeof(cover_report));
    assert(btbh_gpu_window_scene_set_cover(smoke->window, &cover, &cover_report) == BTBH_GPU_OK);
    Card covered = card_default();
    covered.custom[0] = 0.4f;
    covered.backdrop = 0.0f;
    uint8_t *uncovered_picture = render_card(smoke, &covered, "cover-without");
    covered.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0;
    uint8_t *covered_picture = render_card(smoke, &covered, "cover-with");
    expect_twins(uncovered_picture, covered_picture, TEXELS, "the FX card with COVER_0 under a cover (ignored)", 0);
    free(uncovered_picture);
    free(covered_picture);
    assert(btbh_gpu_window_scene_set_cover(smoke->window, NULL, &cover_report) == BTBH_GPU_OK);
}

/* Lifted (a flat heightfield, 0.3, the instance 0.3 lower) and skinned (Tests/Fixtures/skinned-quad.gltf at its clip's
   end): the FX card's vertex kinds against the fast unlit card's. */
#define SHAPE_FIELD 17u
static void check_kinds(SmokeWindow *smoke) {
    puts("lifted and skinned (into a target):");
    float heights[SHAPE_FIELD * SHAPE_FIELD];
    memset(heights, 0, sizeof(heights));
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    BTBHGPUTexture *field = btbh_gpu_window_heightfield_create(smoke->window, heights, SHAPE_FIELD, SHAPE_FIELD,
        &texture_report);
    assert(field != NULL);
    BTBHGPUSceneHeightLift lift;
    memset(&lift, 0, sizeof(lift));
    lift.heightfield = field;
    lift.height_offset = 0.3f;
    lift.world_to_uv[0] = 1.0f / ((float)SHAPE_FIELD * 0.5f);
    lift.world_to_uv[1] = 1.0f / ((float)SHAPE_FIELD * 0.5f);
    lift.world_to_uv[2] = 0.5f / (float)SHAPE_FIELD + 4.0f * lift.world_to_uv[0];
    lift.world_to_uv[3] = 0.5f / (float)SHAPE_FIELD + 4.0f * lift.world_to_uv[1];
    BTBHGPUModelReport model_report;
    memset(&model_report, 0, sizeof(model_report));
    BTBHGPUModel *skinned = btbh_gpu_window_model_load(smoke->window, BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-quad.gltf",
        &model_report);
    assert(skinned != NULL);
    BTBHGPUAnimationLibraryReport animation_report;
    memset(&animation_report, 0, sizeof(animation_report));
    BTBHGPUAnimationLibrary *animation = btbh_gpu_animation_library_load(
        BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-quad.gltf", &animation_report);
    assert(animation != NULL);
    uint8_t *flat = NULL;
    for (int kind = 0; kind < 2; ++kind) {
        uint8_t *pictures[2];
        for (int which = 0; which < 2; ++which) {
            Card card = twin(which == 1, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u);
            static Scene scene;
            scene_begin(&scene, card.backdrop, card.backdrop_z, smoke);
            BTBHGPUSceneGeometryBatch batch = card_batch(smoke, &card);
            if (kind == 0) {
                batch.height_lift = &lift;
                batch.flags = (uint8_t)BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
                batch.first_instance = add_instance(&scene, 0.0f, -0.3f, 0.0f, 1.0f, NULL, NULL);
            } else {
                batch.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
                batch.custom_mesh = NULL;
                batch.model = skinned;
                batch.animation_library = animation;
                batch.animation_index = 0u;
                batch.animation_time = 1.0f;
                batch.first_instance = add_instance(&scene, 0.0f, -1.9f, 0.0f, 2.0f, NULL, NULL);
            }
            scene.batches[scene.batch_count++] = batch;
            pictures[which] = render(smoke, &scene, kind == 0 ? "lifted" : "skinned");
        }
        if (kind == 0) {
            /* (The lifted card stands where the flat one does: the same picture.) */
            Card card = twin(false, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u);
            flat = render_card(smoke, &card, "flat");
            const uint32_t count = differing(flat, pictures[0], TEXELS);
            printf("  the lifted FX card against the flat one: %u pixels differ\n", count);
            assert(count == 0u);
            checks += 1;
        }
        expect_twins(pictures[0], pictures[1], TEXELS,
            kind == 0 ? "lifted (production_model_lift.vert)" : "skinned (production_animated_model.vert)", 0);
        if (kind == 1) {
            const uint32_t count = differing(flat, pictures[0], TEXELS);
            printf("  the skinned card covers another place than the flat one: %u pixels differ\n", count);
            assert(count > 100u);
            checks += 1;
        }
        free(pictures[0]);
        free(pictures[1]);
    }
    free(flat);
    btbh_gpu_animation_library_destroy(animation);
    btbh_gpu_model_destroy(skinned);
    btbh_gpu_texture_destroy(field);
}

/* Window frames: IN_VOLUMES and BEFORE_VOLUMES with analytic volumes; the cascades. */
static void check_window_twins(SmokeWindow *smoke) {
    puts("the FX card against the white fast unlit card (window frames, a perspective camera):");
    perspective_camera = true;
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    volumes.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
    volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL;
    volumes.near_distance = 0.5f;
    volumes.far_distance = 24.0f;
    volumes.slice_curve = 0.5f;
    volumes.global_albedo[0] = volumes.global_albedo[1] = volumes.global_albedo[2] = 1.0f;
    volumes.global_density = 0.08f;
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volumes(smoke->window, &volumes, &report) == BTBH_GPU_OK);
    for (int before = 0; before < 2; ++before) {
        uint8_t *pictures[3];
        for (int which = 0; which < 3; ++which) {
            Card card = twin(which == 1, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u);
            card.flags2 = which == 2 ? 0u
                : (uint8_t)(before ? BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES : BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES);
            static Scene scene;
            build(&scene, smoke, &card);
            pictures[which] = present(smoke, &scene, 1u, before ? "before-volumes" : "in-volumes");
        }
        const uint32_t touched = differing(pictures[0], pictures[2], TEXELS);
        printf("  %s changes %u pixels of the FX card\n", before ? "BEFORE_VOLUMES" : "IN_VOLUMES", touched);
        assert(touched > TEXELS / 8u);
        expect_twins(pictures[0], pictures[1], TEXELS, before ? "BEFORE_VOLUMES (analytic volumes)"
                                                              : "IN_VOLUMES (analytic volumes)", 0);
        for (int which = 0; which < 3; ++which) {
            free(pictures[which]);
        }
    }
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volumes(smoke->window, NULL, &report) == BTBH_GPU_OK);
    /* The radiance cascades (tier Low): additive with KEEP_HBAO (the fast unlit shader draws the plain card), additive
       without it and not additive (the cascades' scene shader draws the plain card; the FX card keeps its files). The
       backdrop is the clear colour, black. */
    uint8_t *fx_pictures[3];
    for (int cascades = 0; cascades < 3; ++cascades) {
        for (int which = 0; which < 2; ++which) {
            Card card = twin(which == 1, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u);
            card.backdrop = 0.0f;
            static Scene scene;
            build(&scene, smoke, &card);
            BTBHGPUSceneRadianceCascades *rc = &scene.post.radiance_cascades;
            rc->tier = BTBH_GPU_SCENE_RC_LOW;
            rc->auto_frame_budget_milliseconds = 16.0f;
            rc->indirect_intensity = 1.0f;
            rc->hero_omni_emitter_index = -1;
            rc->invalidate = 1u;
            rc->additive = cascades < 2 ? 1u : 0u;
            if (cascades == 0) {
                scene.post.flags = (uint8_t)BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO;
                scene.post.ssao_enabled = 2u;
                scene.post.ssao_radius = 0.6f;
                scene.post.ssao_intensity = 1.0f;
                scene.post.ssao_power = 1.5f;
            }
            uint8_t *picture = present(smoke, &scene, 1u, "cascades");
            if (which == 0 && cascades == 0) {
                /* (KEEP_CASCADES_LOOK is ignored on an FX card: the FX files still.) */
                scene.batches[scene.batch_count - 1u].flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK;
                uint8_t *kept_look = present(smoke, &scene, 1u, "cascades-keep-look");
                expect_twins(picture, kept_look, TEXELS, "the FX card with KEEP_CASCADES_LOOK (ignored)", 0);
                free(kept_look);
            }
            if (which == 0) {
                fx_pictures[cascades] = picture;
            } else {
                if (cascades == 0) {
                    expect_twins(fx_pictures[0], picture, TEXELS, "additive cascades with KEEP_HBAO", 0);
                }
                free(picture);
            }
        }
    }
    expect_twins(fx_pictures[0], fx_pictures[1], TEXELS, "the FX card: additive cascades without KEEP_HBAO", 1);
    expect_twins(fx_pictures[0], fx_pictures[2], TEXELS, "the FX card: cascades not additive", 1);
    for (int cascades = 0; cascades < 3; ++cascades) {
        free(fx_pictures[cascades]);
    }
    perspective_camera = false;
}

/* Two views (present_views) of a 128 x 64 window, each half its own camera (the second offset by half the width): the
   FX card against the fast unlit card in each. */
static void check_views(BTBHGPUDevice *device) {
    puts("two views (present_views):");
    SmokeWindow smoke = open_window(device, 2u * SIZE, SIZE);
    uint8_t *pictures[2];
    for (int which = 0; which < 2; ++which) {
        Card card = twin(which == 1, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u);
        static Scene scene;
        build(&scene, &smoke, &card);
        BTBHGPUSceneView views[2];
        memset(views, 0, sizeof(views));
        for (int view = 0; view < 2; ++view) {
            memcpy(views[view].view_projection, scene.view_projection, sizeof(views[view].view_projection));
            /* (The window is twice as wide: each half's camera squeezes x, the right one shifted.) */
            views[view].view_projection[0] = 0.5f;
            views[view].view_projection[12] = view == 0 ? -0.5f : 0.5f;
            memcpy(views[view].right, scene.right, sizeof(views[view].right));
            memcpy(views[view].up, scene.up, sizeof(views[view].up));
            memcpy(views[view].position, scene.position, sizeof(views[view].position));
        }
        views[0].clip[0] = -1.0f;
        views[0].clip[2] = (float)SIZE;
        views[1].clip[0] = 1.0f;
        views[1].clip[2] = -(float)SIZE;
        BTBHGPUSceneReport report;
        memset(&report, 0, sizeof(report));
        BTBHGPUSceneViewReport view_reports[2];
        const BTBHGPUResult result = btbh_gpu_window_scene_present_views(smoke.window,
            shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3],
            shaders.paths[4], shaders.paths[5], shaders.paths[6], shaders.paths[7],
            shaders.paths[8], shaders.paths[9], shaders.paths[10],
            SMOKE_SHADER_FORMAT, 2u * SIZE, SIZE, views, 2u, &scene.lighting, &scene.post,
            &scene.instances[0][0], scene.instance_count, scene.instance_count, scene.batches, NULL, NULL,
            scene.batch_count, 0u, 0u, 0u, 255u, view_reports, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "views: %s\n", report.message);
        }
        assert(result == BTBH_GPU_OK);
        BTBHGPUTextureReport copied;
        memset(&copied, 0, sizeof(copied));
        assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, smoke.frame, &copied) == BTBH_GPU_OK);
        pictures[which] = read_texture(smoke.window, smoke.frame);
        dump(which == 0 ? "views-fx" : "views-plain", pictures[which], 2u * SIZE, SIZE);
    }
    expect_twins(pictures[0], pictures[1], 2u * TEXELS, "two views", 0);
    free(pictures[0]);
    free(pictures[1]);
    close_window(&smoke);
}

/* FSR 3 and the phone TAAU (8 still frames, two windows presented in turn): the FX card against the fast unlit card
   within 2 levels (the reactive mask from the final alpha in both). */
static void check_temporal(BTBHGPUDevice *device, uint8_t upscale) {
    const bool fsr3 = upscale == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3;
    printf("%s (window frames, 8 still frames):\n", fsr3 ? "FSR 3" : "the phone TAAU");
    SmokeWindow windows[2];
    static Scene scenes[2];
    for (int which = 0; which < 2; ++which) {
        windows[which] = open_window(device, SIZE, SIZE);
        Card card = twin(which == 1, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u);
        build(&scenes[which], &windows[which], &card);
        BTBHGPUScenePost *post = &scenes[which].post;
        post->upscale_mode = upscale;
        post->temporal_camera_near = 0.1f;
        post->temporal_camera_far = 60.0f;
        post->temporal_vertical_fov = 0.9f;
        post->temporal_frame_seconds = 1.0f / 60.0f;
        post->temporal_meters_per_unit = 1.0f;
        post->temporal_reactive_scale = 1.0f;
    }
    uint8_t *pictures[2] = { NULL, NULL };
    for (uint32_t frame = 0u; frame < FRAMES; ++frame) {
        for (int which = 0; which < 2; ++which) {
            free(pictures[which]);
            pictures[which] = present(&windows[which], &scenes[which], 1u, which == 0 ? "temporal-fx" : "temporal-plain");
        }
    }
    expect_twins(pictures[0], pictures[1], TEXELS, fsr3 ? "FSR 3" : "the phone TAAU", 2);
    for (int which = 0; which < 2; ++which) {
        free(pictures[which]);
        close_window(&windows[which]);
    }
}

/* ------------------------------------------------------------------------------------------------- the lean cut */

static void check_lean(SmokeWindow *smoke) {
    puts("the lean cut (BTBH_GPU_SCENE_POST_LEAN_FX_CARDS, into a target):");
    uint8_t *back = backdrop_alone(smoke, 0.3f, "lean-backdrop");
    /* Its own reference: z 1.6 (frame 2, rounded: floor would take frame 1; no blend), the scroll, the polar mapping and w
       ignored (the frame's noise). */
    Card card = card_default();
    card.custom[0] = 127.5f / 255.0f;
    card.custom[1] = 2.0f;
    card.custom[2] = 1.6f;
    card.custom[3] = 0.7f;
    card.parameters1[0] = 0.25f;
    card.parameters1[2] = 1.0f;
    card.time = 1.3f;
    card.parameters0[1] = 0.2f;
    card.parameters0[2] = 2.0f;
    static Scene scene;
    build(&scene, smoke, &card);
    scene.post.flags = (uint8_t)BTBH_GPU_SCENE_POST_LEAN_FX_CARDS;
    uint8_t *lean = render(smoke, &scene, "lean");
    (void)compare_card(lean, back, &card, true, true, LEVELS_TOLERANCE, "the lean reference (z 1.6 as frame 2, the frame's noise)");
    /* BTBH_GPU_SCENE_LEAN_FX=1 without the bit draws as with it; "0" with it as without. */
    scene.post.flags = 0u;
    uint8_t *full = render(smoke, &scene, "lean-full");
    assert(SDL_setenv_unsafe("BTBH_GPU_SCENE_LEAN_FX", "1", 1) == 0);
    uint8_t *switched_on = render(smoke, &scene, "lean-switch-on");
    scene.post.flags = (uint8_t)BTBH_GPU_SCENE_POST_LEAN_FX_CARDS;
    assert(SDL_setenv_unsafe("BTBH_GPU_SCENE_LEAN_FX", "0", 1) == 0);
    uint8_t *switched_off = render(smoke, &scene, "lean-switch-off");
    assert(SDL_unsetenv_unsafe("BTBH_GPU_SCENE_LEAN_FX") == 0);
    const uint32_t on_count = differing(lean, switched_on, TEXELS);
    const uint32_t off_count = differing(full, switched_off, TEXELS);
    const uint32_t full_count = differing(full, lean, TEXELS);
    printf("  BTBH_GPU_SCENE_LEAN_FX=1 against the bit: %u pixels differ; \"0\" with the bit against without: %u (the "
        "full card and the lean one: %u)\n", on_count, off_count, full_count);
    assert(on_count == 0u && off_count == 0u && full_count > 100u);
    checks += 1;
    /* A card that uses nothing the cut drops (a whole z, no scroll, no polar, w 0): within one level of the full card. */
    Card simple = card_default();
    simple.custom[0] = 127.5f / 255.0f;
    simple.custom[1] = 7.0f;
    simple.custom[2] = 2.0f;
    simple.parameters0[1] = 0.3f;
    simple.parameters0[2] = 1.5f;
    build(&scene, smoke, &simple);
    uint8_t *simple_full = render(smoke, &scene, "lean-simple-full");
    scene.post.flags = (uint8_t)BTBH_GPU_SCENE_POST_LEAN_FX_CARDS;
    uint8_t *simple_lean = render(smoke, &scene, "lean-simple-lean");
    const int largest = largest_level(simple_full, simple_lean, TEXELS);
    printf("  a card using nothing the cut drops, lean against full: %u pixels differ, largest %d level(s)\n",
        differing(simple_full, simple_lean, TEXELS), largest);
    assert(largest <= 1);
    checks += 1;
    /* The bit on a frame without an FX card: the fast unlit card to the byte. */
    Card plain = twin(true, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u);
    build(&scene, smoke, &plain);
    uint8_t *without = render(smoke, &scene, "lean-plain");
    scene.post.flags = (uint8_t)BTBH_GPU_SCENE_POST_LEAN_FX_CARDS;
    uint8_t *with = render(smoke, &scene, "lean-plain-bit");
    const uint32_t plain_count = differing(without, with, TEXELS);
    printf("  the bit on a frame without an FX card: %u pixels differ\n", plain_count);
    assert(plain_count == 0u);
    checks += 1;
    free(back);
    free(lean);
    free(full);
    free(switched_on);
    free(switched_off);
    free(simple_full);
    free(simple_lean);
    free(without);
    free(with);
}

/* ------------------------------------------------------------------------------------------------- beside an FX card */

/* A batch without the variant (the white fast unlit card with an emission, in the left half, drawn after the FX card)
   draws the same with an FX card in the right half or not, and with the post bit or not: a ramp left in the fast
   unlit list's entry 1 (the emission's) would show on it. */
static void check_unchanged(SmokeWindow *smoke) {
    puts("a batch without the variant:");
    static Scene scene;
    uint8_t *pictures[3];
    for (int which = 0; which < 3; ++which) {
        Card plain = twin(true, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u);
        scene_begin(&scene, 0.3f, -0.5f, smoke);
        BTBHGPUSceneGeometryBatch batch = card_batch(smoke, &plain);
        batch.emission_red = 255u;
        batch.emission_green = 128u;
        batch.emission_blue = 32u;
        batch.emission_energy = 0.25f;
        batch.first_instance = add_instance(&scene, -0.5f, 0.0f, 0.0f, 0.5f, NULL, NULL);
        if (which >= 1) {
            Card fx = card_default();
            fx.custom[0] = 0.3f;
            BTBHGPUSceneGeometryBatch fx_batch = card_batch(smoke, &fx);
            const float custom[4] = { 0.3f, 2.0f, 1.5f, 0.25f };
            fx_batch.first_instance = add_instance(&scene, 0.5f, 0.0f, 0.0f, 0.5f, NULL, custom);
            scene.batches[scene.batch_count++] = fx_batch;
        }
        scene.batches[scene.batch_count++] = batch;
        if (which == 2) {
            scene.post.flags = (uint8_t)BTBH_GPU_SCENE_POST_LEAN_FX_CARDS;
        }
        pictures[which] = render(smoke, &scene, "unchanged");
    }
    for (int which = 1; which < 3; ++which) {
        uint32_t left = 0u;
        for (uint32_t py = 0u; py < SIZE; ++py) {
            for (uint32_t px = 0u; px < SIZE / 2u; ++px) {
                const size_t at = ((size_t)py * SIZE + px) * 4u;
                left += memcmp(&pictures[0][at], &pictures[which][at], 4u) != 0 ? 1u : 0u;
            }
        }
        printf("  the fast unlit card beside an FX card%s: %u pixels of its half differ\n",
            which == 2 ? " with the post bit" : "", left);
        assert(left == 0u);
        checks += 1;
    }
    for (int which = 0; which < 3; ++which) {
        free(pictures[which]);
    }
}

/* ------------------------------------------------------------------------------------------------- refusals */

static void check_refusals(SmokeWindow *smoke) {
    puts("refusals (present and prewarm):");
    static BTBHGPUSceneWorldDetail detail;
    memset(&detail, 0, sizeof(detail));
    detail.albedo_texture = smoke->ramp;
    static const char *const fields[] = {
        "unlit_enabled", "transparency_enabled", "uv_scale", "world_detail", "INSTANCE_UV_RECT",
        "INSTANCE_LIGHT_FACTOR", "PARTICLE_SHADOW", "surface_parameters0[1]", "surface_parameters0[2]",
        "surface_parameters0[3]", "surface_parameters1[2]", "surface_parameters1[3]", "uv_scale_x", "frame count",
    };
    for (size_t index = 0u; index < sizeof(fields) / sizeof(fields[0]); ++index) {
        Card card = card_default();
        static Scene scene;
        build(&scene, smoke, &card);
        BTBHGPUSceneGeometryBatch *batch = &scene.batches[1];
        switch (index) {
            case 0: batch->unlit_enabled = 0u; break;
            case 1: batch->transparency_enabled = 0u; batch->blend_mode = BTBH_GPU_SCENE_BLEND_ALPHA; break;
            case 2: batch->uv_scale_y = 0.0f; break;
            case 3: batch->world_detail = &detail; break;
            case 4: batch->flags = (uint8_t)BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT; break;
            case 5: batch->flags = (uint8_t)BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR; break;
            case 6: batch->flags = (uint8_t)BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW; break;
            case 7: batch->surface_parameters0[1] = 1.5f; break;
            case 8: batch->surface_parameters0[2] = -1.0f; break;
            case 9: batch->surface_parameters0[3] = 2.5f; break;
            case 10: batch->surface_parameters1[2] = 2.0f; break;
            case 11: batch->surface_parameters1[3] = 4097.0f; break;
            case 12: batch->uv_scale_x = 3.0f; break;
            default: batch->uv_scale_y = 3.0f; break;
        }
        BTBHGPUSceneReport report;
        const BTBHGPUResult result = render_with(smoke, &shaders, &scene, &report);
        const bool named = strstr(report.message, "GPU scene batch 1: surface_variant FX_CARD: ") != NULL &&
            strstr(report.message, fields[index]) != NULL;
        if (result != BTBH_GPU_INVALID_ARGUMENT || !named) {
            fprintf(stderr, "refusal %u (%s): %d, %s\n", (unsigned)index, fields[index], (int)result, report.message);
        }
        assert(result == BTBH_GPU_INVALID_ARGUMENT && named);
        BTBHGPUSceneReport prewarm_report;
        memset(&prewarm_report, 0, sizeof(prewarm_report));
        const BTBHGPUResult prewarm_result = btbh_gpu_window_scene_prewarm_render_to_target(smoke->window,
            smoke->target, shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3], shaders.paths[4],
            shaders.paths[5], shaders.paths[6], shaders.paths[7], shaders.paths[8], shaders.paths[9],
            shaders.paths[10], SMOKE_SHADER_FORMAT, SIZE, SIZE, &scene.lighting, &scene.post, scene.batches,
            scene.batch_count, &prewarm_report);
        assert(prewarm_result == BTBH_GPU_INVALID_ARGUMENT &&
            strstr(prewarm_report.message, "surface_variant FX_CARD: ") != NULL &&
            strstr(prewarm_report.message, fields[index]) != NULL);
        checks += 2;
    }
    printf("  %u refusals, each by the present and the prewarm, naming the batch and its field\n",
        (unsigned)(sizeof(fields) / sizeof(fields[0])));
}

/* ------------------------------------------------------------------------------------------------- prewarm */

static void expect_nothing_made(const BTBHGPUCreationStats *before, const char *what) {
    const BTBHGPUCreationStats now = creation_stats();
    printf("  %s: %llu pipelines and %llu shaders made\n", what,
        (unsigned long long)(now.graphics_pipelines - before->graphics_pipelines),
        (unsigned long long)(now.shaders - before->shaders));
    assert(now.graphics_pipelines == before->graphics_pipelines && now.shaders == before->shaders);
    checks += 1;
}

static void check_prewarm(BTBHGPUDevice *device) {
    puts("prewarm:");
    /* A frame without an FX card makes nothing new for them (a warm window's plain frame again, with the bit too). */
    SmokeWindow plain_window = open_window(device, SIZE, SIZE);
    Card plain = twin(true, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u);
    static Scene plain_scene;
    build(&plain_scene, &plain_window, &plain);
    free(render(&plain_window, &plain_scene, "prewarm-plain"));
    BTBHGPUCreationStats before = creation_stats();
    plain_scene.post.flags = (uint8_t)BTBH_GPU_SCENE_POST_LEAN_FX_CARDS;
    free(render(&plain_window, &plain_scene, "prewarm-plain-bit"));
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_prewarm_render_to_target(plain_window.window, plain_window.target,
        shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3], shaders.paths[4], shaders.paths[5],
        shaders.paths[6], shaders.paths[7], shaders.paths[8], shaders.paths[9], shaders.paths[10],
        SMOKE_SHADER_FORMAT, SIZE, SIZE, &plain_scene.lighting, &plain_scene.post, plain_scene.batches,
        plain_scene.batch_count, &report) == BTBH_GPU_OK);
    expect_nothing_made(&before, "a frame and a prewarm without an FX card, the bit on");
    close_window(&plain_window);
    /* Into a target: FX templates, full and lean, with the soft fade, every blend kind; then their renders make
       nothing. */
    SmokeWindow fresh = open_window(device, SIZE, SIZE);
    static Scene scenes[6];
    for (uint32_t index = 0u; index < 6u; ++index) {
        Card card = card_default();
        card.blend = index == 1u ? BTBH_GPU_SCENE_BLEND_ADDITIVE
            : (index == 2u ? BTBH_GPU_SCENE_BLEND_ALPHA
                : (index == 3u ? BTBH_GPU_SCENE_BLEND_MULTIPLIED : BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA));
        card.flags2 = index == 4u ? (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE : 0u;
        card.parameters0[0] = 0.5f;
        build(&scenes[index], &fresh, &card);
        scenes[index].post.flags = index == 5u ? (uint8_t)BTBH_GPU_SCENE_POST_LEAN_FX_CARDS : 0u;
    }
    before = creation_stats();
    for (uint32_t index = 0u; index < 6u; ++index) {
        memset(&report, 0, sizeof(report));
        const BTBHGPUResult result = btbh_gpu_window_scene_prewarm_render_to_target(fresh.window, fresh.target,
            shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3], shaders.paths[4],
            shaders.paths[5], shaders.paths[6], shaders.paths[7], shaders.paths[8], shaders.paths[9],
            shaders.paths[10], SMOKE_SHADER_FORMAT, SIZE, SIZE, &scenes[index].lighting, &scenes[index].post,
            scenes[index].batches, scenes[index].batch_count, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "prewarm %u: %s\n", index, report.message);
        }
        assert(result == BTBH_GPU_OK);
    }
    const BTBHGPUCreationStats prewarmed = creation_stats();
    printf("  into a target: the prewarm of 6 FX templates made %llu pipelines and %llu shaders\n",
        (unsigned long long)(prewarmed.graphics_pipelines - before.graphics_pipelines),
        (unsigned long long)(prewarmed.shaders - before.shaders));
    assert(prewarmed.graphics_pipelines > before.graphics_pipelines);
    for (uint32_t index = 0u; index < 6u; ++index) {
        free(render(&fresh, &scenes[index], "prewarmed"));
    }
    expect_nothing_made(&prewarmed, "into a target, the renders after the prewarm");
    close_window(&fresh);
    /* The window's frames under FSR 3, with analytic volumes and IN_VOLUMES: a first frame of the backdrop alone, then
       the prewarm of the FX card (full and lean), then their frames make nothing. */
    SmokeWindow window = open_window(device, SIZE, SIZE);
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    volumes.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
    volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL;
    volumes.near_distance = 0.5f;
    volumes.far_distance = 24.0f;
    volumes.slice_curve = 0.5f;
    volumes.global_albedo[0] = volumes.global_albedo[1] = volumes.global_albedo[2] = 1.0f;
    volumes.global_density = 0.08f;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volumes(window.window, &volumes, &report) == BTBH_GPU_OK);
    static Scene window_scenes[3];
    for (int which = 0; which < 3; ++which) {
        Card card = card_default();
        card.flags2 = (uint8_t)(BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES | BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE);
        card.parameters0[0] = 0.5f;
        build(&window_scenes[which], &window, &card);
        if (which == 0) {
            window_scenes[which].batch_count = 1u;
        }
        BTBHGPUScenePost *post = &window_scenes[which].post;
        post->flags = which == 2 ? (uint8_t)BTBH_GPU_SCENE_POST_LEAN_FX_CARDS : 0u;
        post->upscale_mode = (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3;
        post->temporal_camera_near = 0.1f;
        post->temporal_camera_far = 60.0f;
        post->temporal_vertical_fov = 0.9f;
        post->temporal_frame_seconds = 1.0f / 60.0f;
        post->temporal_meters_per_unit = 1.0f;
        post->temporal_reactive_scale = 1.0f;
    }
    free(present(&window, &window_scenes[0], 1u, "prewarm-window-backdrop"));
    for (int which = 1; which < 3; ++which) {
        memset(&report, 0, sizeof(report));
        const BTBHGPUResult result = btbh_gpu_window_scene_prewarm(window.window,
            shaders.paths[0], shaders.paths[1], shaders.paths[2], shaders.paths[3], shaders.paths[4],
            shaders.paths[5], shaders.paths[6], shaders.paths[7], shaders.paths[8], shaders.paths[9],
            shaders.paths[10], SMOKE_SHADER_FORMAT, SIZE, SIZE, &window_scenes[which].lighting,
            &window_scenes[which].post, window_scenes[which].batches, window_scenes[which].batch_count, &report);
        if (result != BTBH_GPU_OK) {
            fprintf(stderr, "window prewarm %d: %s\n", which, report.message);
        }
        assert(result == BTBH_GPU_OK);
    }
    const BTBHGPUCreationStats window_prewarmed = creation_stats();
    free(present(&window, &window_scenes[1], 2u, "prewarm-window-full"));
    free(present(&window, &window_scenes[2], 2u, "prewarm-window-lean"));
    expect_nothing_made(&window_prewarmed, "the window under FSR 3 with volumes, full and lean, after the prewarm");
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volumes(window.window, NULL, &report) == BTBH_GPU_OK);
    close_window(&window);
}

/* ------------------------------------------------------------------------------------------------- missing files */

typedef struct ShaderCopy {
    char from[1100];
    char to[1100];
    uint32_t copied;
    uint32_t failed;
} ShaderCopy;

/* Copies every file of the shader folder but the FX card's eight. */
static SDL_EnumerationResult SDLCALL copy_shader_file(void *userdata, const char *dirname, const char *fname) {
    ShaderCopy *copy = (ShaderCopy *)userdata;
    (void)dirname;
    if (strncmp(fname, "production_model_unlit_fx", 25) == 0) {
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

/* A shader folder without the FX files (shaders from before 0.28.0): the FX card's render fails, naming
   production_model_unlit_fx.frag; a frame without one draws as with the full folder, to the byte. The folder is the
   run's own (its runs mode and a tick in its name): it is removed before the checks' asserts, and an earlier run's of
   the same mode that a crash left behind (older than ten minutes, so that a run of the mode still going keeps its own)
   first, as the soft fade smoke's. */
static void check_missing(BTBHGPUDevice *device) {
    puts("a shader directory without the FX files:");
    static ShaderCopy copy;
    memset(&copy, 0, sizeof(copy));
    const char *runs = SDL_getenv("BTBH_GPU_SCENE_RUNS");
    const char *mode = runs == NULL || runs[0] == '\0' ? "plain" : (strcmp(runs, "verify") == 0 ? "verify" : "runs");
    char parent[1100];
    (void)snprintf(parent, sizeof(parent), "%s/..", BTBH_GPU_SMOKE_SHADER_DIR);
    char stale_pattern[128];
    (void)snprintf(stale_pattern, sizeof(stale_pattern), "btbh_fx_card_smoke_shaders_%s_*", mode);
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
    const int to_length = snprintf(copy.to, sizeof(copy.to), "%s/btbh_fx_card_smoke_shaders_%s_%llx", parent, mode,
        (unsigned long long)SDL_GetPerformanceCounter());
    assert(to_length > 0 && (size_t)to_length < sizeof(copy.to));
    assert(SDL_CreateDirectory(copy.to));
    assert(SDL_EnumerateDirectory(copy.from, copy_shader_file, &copy));
    assert(copy.failed == 0u && copy.copied > 50u);
    ShaderSet old;
    shader_set_in(&old, copy.to);
    SmokeWindow smoke = open_window(device, SIZE, SIZE);
    static Scene scene;
    Card plain = twin(true, BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, 1u);
    build(&scene, &smoke, &plain);
    BTBHGPUSceneReport report;
    const bool old_drawn = render_with(&smoke, &old, &scene, &report) == BTBH_GPU_OK;
    uint8_t *old_plain = read_texture(smoke.window, smoke.target);
    const bool new_drawn = render_with(&smoke, &shaders, &scene, &report) == BTBH_GPU_OK;
    uint8_t *new_plain = read_texture(smoke.window, smoke.target);
    const uint32_t count = differing(old_plain, new_plain, TEXELS);
    Card card = card_default();
    build(&scene, &smoke, &card);
    const BTBHGPUResult result = render_with(&smoke, &old, &scene, &report);
    free(old_plain);
    free(new_plain);
    close_window(&smoke);
    /* (The copies go, and their folder, whatever is in it, before an assert below can stop the run.) */
    uint32_t removed = 0u;
    if (remove_folder(copy.to, &removed)) {
        printf("  the %u copies and their folder removed\n", removed);
    } else {
        printf("  %u of the %u copies removed; the rest left behind (above)\n", removed, copy.copied);
    }
    printf("  a frame without an FX card from the copied folder against the full one: %u pixels differ\n", count);
    assert(old_drawn && new_drawn && count == 0u);
    checks += 1;
    printf("  the FX card: %s\n", report.message);
    assert(result == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(report.message, "An FX card's fragment shader, production_model_unlit_fx.frag") != NULL);
    assert(strstr(report.message, "is missing") != NULL);
    checks += 1;
}

/* ------------------------------------------------------------------------------------------------- runs */

/* Three FX cards in a row (each a third of the render): two of one batch's material (a run), then one with another
   ramp texture of the same bytes (its own run); each drawn as alone. */
static void check_runs(SmokeWindow *smoke) {
    puts("runs:");
    static Scene scene;
    Card card = card_default();
    card.custom[0] = 127.5f / 255.0f;
    scene_begin(&scene, 0.3f, -0.5f, smoke);
    static const float xs[3] = { -0.66f, 0.0f, 0.66f };
    for (int which = 0; which < 3; ++which) {
        Card this_card = card;
        this_card.ramp = which == 2 ? 4 : 0;
        BTBHGPUSceneGeometryBatch batch = card_batch(smoke, &this_card);
        const float custom[4] = { 127.5f / 255.0f, (float)which, (float)which, 0.0f };
        batch.first_instance = add_instance(&scene, xs[which], 0.0f, 0.0f, 0.3f, NULL, custom);
        scene.batches[scene.batch_count++] = batch;
    }
    uint8_t *together = render(smoke, &scene, "runs-together");
    uint32_t apart_count = 0u;
    for (int which = 0; which < 3; ++which) {
        static Scene alone;
        scene_begin(&alone, 0.3f, -0.5f, smoke);
        alone.batches[alone.batch_count] = scene.batches[1 + which];
        const float custom[4] = { 127.5f / 255.0f, (float)which, (float)which, 0.0f };
        alone.batches[alone.batch_count].first_instance = add_instance(&alone, xs[which], 0.0f, 0.0f, 0.3f, NULL, custom);
        alone.batch_count += 1u;
        uint8_t *picture = render(smoke, &alone, "runs-alone");
        for (uint32_t py = 0u; py < SIZE; ++py) {
            for (uint32_t px = 0u; px < SIZE; ++px) {
                const float x = ((float)px + 0.5f) / (float)SIZE * 2.0f - 1.0f;
                if (fabsf(x - xs[which]) < 0.28f) {
                    const size_t at = ((size_t)py * SIZE + px) * 4u;
                    apart_count += memcmp(&together[at], &picture[at], 4u) != 0 ? 1u : 0u;
                }
            }
        }
        free(picture);
    }
    printf("  three FX cards (two in a run, one with another ramp): %u pixels differ from each drawn alone\n",
        apart_count);
    assert(apart_count == 0u);
    checks += 1;
    free(together);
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
    make_atlas(&atlas_image);
    make_ramp(&ramp_image);
    make_ramp_srgb(&ramp_srgb_image);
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
    check_colour(&smoke);
    check_erosion(&smoke);
    check_frames(&smoke);
    check_noise(&smoke);
    check_twin(&smoke);
    check_kinds(&smoke);
    check_lean(&smoke);
    check_unchanged(&smoke);
    check_refusals(&smoke);
    check_runs(&smoke);
    check_window_twins(&smoke);
    smoke_check_runs_verify(smoke.window, "btbh_gpu_scene_fx_card_smoke", runs_verify);
    close_window(&smoke);
    check_views(device);
    check_temporal(device, (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3);
    check_temporal(device, (uint8_t)BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE);
    check_prewarm(device);
    check_missing(device);
    btbh_gpu_device_destroy(device);
    printf("btbh_gpu_scene_fx_card_smoke: %d checks passed\n", checks);
    return 0;
}
