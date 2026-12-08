/* Every mip level of a texture whose sides differ is written (since 0.14.1), the same bytes whichever way the mips are
 * made (since 0.40.0), and the mips' debug switches do what btbh_gpu.h says (since 0.40.0).
 *
 * SDL 3.4's Vulkan GenerateMipmaps blits the levels past the short side's last texel at zero width or height (invalid
 * in Vulkan). From 0.14.1 btbh_gpu_texture.c blitted them again; since 0.40.0, on Vulkan, a texture whose sides differ
 * never goes to SDL: the renderer blits every level itself (square ones stay SDL's).
 *
 * The checks:
 * - One-colour textures of 2048x1024 (the case v2 met: its 1x1 level), 64x256, 256x16 and a 2-layer 128x32 array (each
 *   layer its own colour) are made with the full chain; every level from the one where a side runs out to the last is
 *   read back, and every texel there must be the colour (a mip of one colour is that colour). A 256x256 texture's last
 *   levels are read the same way (square ones SDL fills by itself).
 * - Noise textures (v2's icon atlas's 512x128 sRGB, 256x64, 2048x1024, 64x256 sRGB, 256x16, 300x75 sRGB; square
 *   controls of 512x512 and 256x256 sRGB; a 2-layer 128x32 array) are made four times, once a BTBH_GPU_DEBUG_MIPS mode (unset, own, sdl, cpu); every level
 *   of every layer is read back. The default's, own's and sdl's bytes must be equal (sdl: the way before 0.40.0);
 *   cpu's must be this file's own filtering of level 0 (within 1: the 2x2 mean where a side halves); cpu's distance
 *   from the default is printed.
 * - BTBH_GPU_DEBUG_MIPS's values are read as btbh_gpu.h says (any case, trailing whitespace; others: the default).
 * - BTBH_GPU_DEBUG_TEXTURE_MIP_HASH: a texture batched on the device's thread is read back at the next frame's start,
 *   one made on another thread (and an update) in the call; each level's hash is FNV-1a 64 of the bytes this file reads
 *   back; =WxH takes that size only; a texture destroyed before its read-back is dropped; at most 64 a process.
 * - With cpu, an update's mips are made again from the updated level 0.
 *
 * It needs a GPU (a claimed window); with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_hints.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMOKE_SKIP 77
#define SMOKE_MAX_LAYERS 2u
#define SMOKE_MAX_LEVELS 16u

#if defined(__APPLE__)
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

static int failures;
static bool vulkan;

static BTBHGPUWindow *open_window(BTBHGPUDevice *device) {
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH texture mips smoke",
        .width = 64,
        .height = 64,
        .hidden = 1,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUWindow *window = btbh_gpu_window_create(&descriptor, &report);
    assert(window != NULL);
    assert(btbh_gpu_window_claim(device, window, &report) == BTBH_GPU_OK);
    return window;
}

static uint32_t level_extent(uint32_t size, uint32_t level) {
    const uint32_t extent = size >> level;
    return extent > 0u ? extent : 1u;
}

static uint32_t full_chain(uint32_t width, uint32_t height) {
    uint32_t longest = width > height ? width : height;
    uint32_t full = 1u;
    while (longest > 1u) {
        longest >>= 1u;
        full += 1u;
    }
    return full;
}

/* Every level of every layer of a texture, tightly packed, layer by layer, level by level. */
typedef struct Chain {
    uint32_t width;
    uint32_t height;
    uint32_t layers;
    uint32_t levels;
    size_t offset[SMOKE_MAX_LAYERS][SMOKE_MAX_LEVELS];
    size_t total;
    uint8_t *bytes;
} Chain;

static void chain_shape(Chain *chain, uint32_t width, uint32_t height, uint32_t layers, uint32_t levels) {
    memset(chain, 0, sizeof(*chain));
    assert(layers <= SMOKE_MAX_LAYERS && levels <= SMOKE_MAX_LEVELS);
    chain->width = width;
    chain->height = height;
    chain->layers = layers;
    chain->levels = levels;
    for (uint32_t layer = 0u; layer < layers; ++layer) {
        for (uint32_t level = 0u; level < levels; ++level) {
            chain->offset[layer][level] = chain->total;
            chain->total += (size_t)level_extent(width, level) * level_extent(height, level) * 4u;
        }
    }
    chain->bytes = (uint8_t *)calloc(chain->total, 1u);
    assert(chain->bytes != NULL);
}

static void chain_free(Chain *chain) {
    free(chain->bytes);
    chain->bytes = NULL;
}

/* Reads every level of every layer back, in one command buffer (its acquire submits the upload batch first). */
static void read_chain(BTBHGPUWindow *window, const BTBHGPUTexture *texture, Chain *chain) {
    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t layers = texture->layer_count > 0u ? texture->layer_count : 1u;
    chain_shape(chain, texture->width, texture->height, layers, texture->mip_count);
    size_t aligned[SMOKE_MAX_LAYERS][SMOKE_MAX_LEVELS];
    size_t total = 0u;
    for (uint32_t layer = 0u; layer < layers; ++layer) {
        for (uint32_t level = 0u; level < chain->levels; ++level) {
            aligned[layer][level] = total;
            total += ((size_t)level_extent(chain->width, level) * level_extent(chain->height, level) * 4u + 15u) &
                ~(size_t)15u;
        }
    }
    SDL_GPUTransferBufferCreateInfo info;
    SDL_zero(info);
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = (uint32_t)total;
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &info);
    assert(transfer != NULL);
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    assert(command != NULL);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
    for (uint32_t layer = 0u; layer < layers; ++layer) {
        for (uint32_t level = 0u; level < chain->levels; ++level) {
            SDL_GPUTextureRegion source;
            SDL_zero(source);
            source.texture = texture->texture;
            source.mip_level = level;
            source.layer = layer;
            source.w = level_extent(chain->width, level);
            source.h = level_extent(chain->height, level);
            source.d = 1u;
            SDL_GPUTextureTransferInfo destination;
            SDL_zero(destination);
            destination.transfer_buffer = transfer;
            destination.offset = (uint32_t)aligned[layer][level];
            destination.pixels_per_row = source.w;
            destination.rows_per_layer = source.h;
            SDL_DownloadFromGPUTexture(copy, &source, &destination);
        }
    }
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    assert(fence != NULL);
    assert(SDL_WaitForGPUFences(device, true, &fence, 1u));
    SDL_ReleaseGPUFence(device, fence);
    const uint8_t *texels = (const uint8_t *)SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(texels != NULL);
    for (uint32_t layer = 0u; layer < layers; ++layer) {
        for (uint32_t level = 0u; level < chain->levels; ++level) {
            memcpy(chain->bytes + chain->offset[layer][level], texels + aligned[layer][level],
                (size_t)level_extent(chain->width, level) * level_extent(chain->height, level) * 4u);
        }
    }
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
}

/* ---- the one-colour checks (since 0.14.1) ---- */

/* The levels to read: from the first where a side ran out (or the last two of a square texture) to the last. */
static uint32_t first_checked_level(uint32_t width, uint32_t height, uint32_t mip_count) {
    for (uint32_t level = 1u; level < mip_count; ++level) {
        if ((width >> level) == 0u || (height >> level) == 0u) {
            return level - 1u;
        }
    }
    return mip_count > 2u ? mip_count - 2u : 0u;
}

static void check_one_colour(
    BTBHGPUWindow *window,
    const BTBHGPUTexture *texture,
    const uint8_t (*colours)[4],
    const char *what
) {
    Chain chain;
    read_chain(window, texture, &chain);
    for (uint32_t layer = 0u; layer < chain.layers; ++layer) {
        for (uint32_t level = first_checked_level(chain.width, chain.height, chain.levels); level < chain.levels;
             ++level) {
            const uint32_t w = level_extent(chain.width, level);
            const uint32_t h = level_extent(chain.height, level);
            const uint8_t *texels = chain.bytes + chain.offset[layer][level];
            uint32_t wrong = 0u;
            uint32_t first_wrong = 0u;
            for (uint32_t texel = 0u; texel < w * h; ++texel) {
                if (memcmp(texels + texel * 4u, colours[layer], 4u) != 0) {
                    if (wrong == 0u) {
                        first_wrong = texel;
                    }
                    wrong += 1u;
                }
            }
            if (wrong != 0u) {
                const uint8_t *t = texels + first_wrong * 4u;
                const uint8_t *c = colours[layer];
                fprintf(stderr, "%s %ux%u layer %u level %u (%ux%u): %u of %u texels wrong, the first (%u,%u,%u,%u), "
                    "expected (%u,%u,%u,%u)\n", what, chain.width, chain.height, layer, level, w, h, wrong, w * h,
                    t[0], t[1], t[2], t[3], c[0], c[1], c[2], c[3]);
                failures += 1;
            }
        }
    }
    chain_free(&chain);
}

static void check_texture(BTBHGPUWindow *window, uint32_t width, uint32_t height, const uint8_t rgba[4]) {
    uint8_t *pixels = (uint8_t *)malloc((size_t)width * height * 4u);
    assert(pixels != NULL);
    for (size_t texel = 0u; texel < (size_t)width * height; ++texel) {
        memcpy(pixels + texel * 4u, rgba, 4u);
    }
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, width, height, 1u,
        BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    free(pixels);
    if (texture == NULL) {
        fprintf(stderr, "%ux%u: %s\n", width, height, report.message);
    }
    assert(texture != NULL);
    assert(texture->mip_count == full_chain(width, height));
    const uint8_t(*colours)[4] = (const uint8_t(*)[4])rgba;
    check_one_colour(window, texture, colours, "texture");
    btbh_gpu_texture_destroy(texture);
}

static void check_array(BTBHGPUWindow *window) {
    const uint32_t width = 128u;
    const uint32_t height = 32u;
    static const uint8_t colours[2][4] = { { 30u, 200u, 90u, 255u }, { 250u, 10u, 140u, 128u } };
    uint8_t *layers[2];
    for (uint32_t layer = 0u; layer < 2u; ++layer) {
        layers[layer] = (uint8_t *)malloc((size_t)width * height * 4u);
        assert(layers[layer] != NULL);
        for (size_t texel = 0u; texel < (size_t)width * height; ++texel) {
            memcpy(layers[layer] + texel * 4u, colours[layer], 4u);
        }
    }
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_array_create_rgba8_ex(window, (const uint8_t *const *)layers,
        width, height, 2u, 1u, BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT,
        BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    free(layers[0]);
    free(layers[1]);
    if (texture == NULL) {
        fprintf(stderr, "array: %s\n", report.message);
    }
    assert(texture != NULL);
    assert(texture->mip_count == 8u);
    check_one_colour(window, texture, colours, "array");
    btbh_gpu_texture_destroy(texture);
}

/* ---- the noise textures: the four ways' bytes ---- */

static uint32_t noise_state;

static uint8_t noise_byte(void) {
    noise_state ^= noise_state << 13u;
    noise_state ^= noise_state >> 17u;
    noise_state ^= noise_state << 5u;
    return (uint8_t)(noise_state >> 24u);
}

/* Noise over smooth gradients, so both the filter's rounding and its weights show. */
static uint8_t *noise_pixels(uint32_t width, uint32_t height, uint32_t seed) {
    uint8_t *pixels = (uint8_t *)malloc((size_t)width * height * 4u);
    assert(pixels != NULL);
    noise_state = seed * 2654435761u + 1u;
    for (uint32_t y = 0u; y < height; ++y) {
        for (uint32_t x = 0u; x < width; ++x) {
            uint8_t *texel = pixels + ((size_t)y * width + x) * 4u;
            const uint32_t gradient = (x * 255u) / width;
            texel[0] = (uint8_t)((gradient + noise_byte() / 4u) & 255u);
            texel[1] = (uint8_t)(((y * 255u) / height + noise_byte() / 8u) & 255u);
            texel[2] = noise_byte();
            texel[3] = (uint8_t)(128u + noise_byte() / 2u);
        }
    }
    return pixels;
}

/* This file's own chain: each level's texel filtered linearly from the level above at its centre (mapped by the two
   levels' sizes, clamped at the edges: the 2x2 mean where a side halves exactly), the colour in linear for sRGB,
   rounded to the nearest byte. */
static float srgb_to_linear(uint8_t value) {
    const float c = (float)value / 255.0f;
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

static uint8_t linear_to_srgb(float linear) {
    if (linear < 0.0f) {
        linear = 0.0f;
    }
    if (linear > 1.0f) {
        linear = 1.0f;
    }
    float encoded = linear <= 0.0031308f ? linear * 12.92f : 1.055f * powf(linear, 1.0f / 2.4f) - 0.055f;
    encoded = encoded < 0.0f ? 0.0f : (encoded > 1.0f ? 1.0f : encoded);
    return (uint8_t)(encoded * 255.0f + 0.5f);
}

/* Along one side: the two texels around texel `i`'s centre in the level above, and the second's weight. */
static void taps(uint32_t i, uint32_t size, uint32_t above, uint32_t texels[2], float *weight) {
    const float centre = ((float)i + 0.5f) * (float)above / (float)size - 0.5f;
    const float floor_centre = floorf(centre);
    *weight = centre - floor_centre;
    const int32_t first = (int32_t)floor_centre;
    texels[0] = (uint32_t)(first < 0 ? 0 : (first > (int32_t)above - 1 ? (int32_t)above - 1 : first));
    texels[1] = (uint32_t)(first + 1 > (int32_t)above - 1 ? (int32_t)above - 1 : (first + 1 < 0 ? 0 : first + 1));
}

static void reference_chain(uint8_t *const *layer_pixels, uint32_t width, uint32_t height, uint32_t layers,
    uint32_t levels, bool srgb, Chain *chain) {
    chain_shape(chain, width, height, layers, levels);
    for (uint32_t layer = 0u; layer < layers; ++layer) {
        memcpy(chain->bytes + chain->offset[layer][0], layer_pixels[layer], (size_t)width * height * 4u);
        for (uint32_t level = 1u; level < levels; ++level) {
            const uint32_t aw = level_extent(width, level - 1u);
            const uint32_t ah = level_extent(height, level - 1u);
            const uint32_t w = level_extent(width, level);
            const uint32_t h = level_extent(height, level);
            const uint8_t *above = chain->bytes + chain->offset[layer][level - 1u];
            uint8_t *out = chain->bytes + chain->offset[layer][level];
            for (uint32_t y = 0u; y < h; ++y) {
                uint32_t ys[2];
                float wy = 0.0f;
                taps(y, h, ah, ys, &wy);
                for (uint32_t x = 0u; x < w; ++x) {
                    uint32_t xs[2];
                    float wx = 0.0f;
                    taps(x, w, aw, xs, &wx);
                    for (uint32_t c = 0u; c < 4u; ++c) {
                        float v[2][2];
                        for (uint32_t j = 0u; j < 2u; ++j) {
                            for (uint32_t i = 0u; i < 2u; ++i) {
                                const uint8_t byte = above[((size_t)ys[j] * aw + xs[i]) * 4u + c];
                                v[j][i] = srgb && c < 3u ? srgb_to_linear(byte) : (float)byte;
                            }
                        }
                        const float top = v[0][0] * (1.0f - wx) + v[0][1] * wx;
                        const float bottom = v[1][0] * (1.0f - wx) + v[1][1] * wx;
                        const float value = top * (1.0f - wy) + bottom * wy;
                        out[((size_t)y * w + x) * 4u + c] = srgb && c < 3u
                            ? linear_to_srgb(value)
                            : (uint8_t)(value + 0.5f < 255.0f ? value + 0.5f : 255.0f);
                    }
                }
            }
        }
    }
}

typedef struct Distance {
    uint32_t max;
    uint64_t sum;
    uint64_t differing;
    uint64_t bytes;
} Distance;

static Distance level_distance(const Chain *a, const Chain *b, uint32_t layer, uint32_t level) {
    Distance d;
    memset(&d, 0, sizeof(d));
    const size_t bytes = (size_t)level_extent(a->width, level) * level_extent(a->height, level) * 4u;
    const uint8_t *pa = a->bytes + a->offset[layer][level];
    const uint8_t *pb = b->bytes + b->offset[layer][level];
    for (size_t index = 0u; index < bytes; ++index) {
        const uint32_t diff =
            pa[index] > pb[index] ? (uint32_t)(pa[index] - pb[index]) : (uint32_t)(pb[index] - pa[index]);
        d.max = diff > d.max ? diff : d.max;
        d.sum += diff;
        d.differing += diff != 0u ? 1u : 0u;
    }
    d.bytes = bytes;
    return d;
}

static void distance_add(Distance *total, const Distance *level) {
    total->max = level->max > total->max ? level->max : total->max;
    total->sum += level->sum;
    total->differing += level->differing;
    total->bytes += level->bytes;
}

typedef struct NoiseCase {
    uint32_t width;
    uint32_t height;
    uint32_t layers;
    bool srgb;
} NoiseCase;

static const char *const mode_names[BTBH_GPU_MIPS_COUNT] = { "default", "own", "cpu", "sdl" };

static BTBHGPUTexture *make_noise_texture(BTBHGPUWindow *window, const NoiseCase *c, uint8_t *const *pixels) {
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUTextureColorSpace space =
        c->srgb ? BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB : BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR;
    BTBHGPUTexture *texture = c->layers == 1u
        ? btbh_gpu_window_texture_create_rgba8_ex(window, pixels[0], c->width, c->height, 1u,
              BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, space, &report)
        : btbh_gpu_window_texture_array_create_rgba8_ex(window, (const uint8_t *const *)pixels, c->width, c->height,
              c->layers, 1u, BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT, space, &report);
    if (texture == NULL) {
        fprintf(stderr, "%ux%u x%u: %s\n", c->width, c->height, c->layers, report.message);
    }
    assert(texture != NULL);
    return texture;
}

/* The four ways' bytes of one noise texture. */
static void check_noise(BTBHGPUWindow *window, const NoiseCase *c, uint32_t seed) {
    uint8_t *pixels[SMOKE_MAX_LAYERS] = { NULL, NULL };
    for (uint32_t layer = 0u; layer < c->layers; ++layer) {
        pixels[layer] = noise_pixels(c->width, c->height, seed + layer);
    }
    Chain chains[BTBH_GPU_MIPS_COUNT];
    for (int mode = 0; mode < (int)BTBH_GPU_MIPS_COUNT; ++mode) {
        btbh_gpu_texture_mips_test_mode(mode);
        BTBHGPUTexture *texture = make_noise_texture(window, c, pixels);
        assert(texture->mip_count == full_chain(c->width, c->height));
        /* (How the mips were made: btbh_gpu_texture_generate_mipmaps's rule.) */
        uint8_t expected = BTBH_GPU_MIPS_MADE_SDL;
        if (mode == BTBH_GPU_MIPS_CPU) {
            expected = BTBH_GPU_MIPS_MADE_CPU;
        } else if (vulkan && (mode == BTBH_GPU_MIPS_OWN || (mode == BTBH_GPU_MIPS_DEFAULT && c->width != c->height))) {
            expected = BTBH_GPU_MIPS_MADE_OWN;
        }
        if (texture->mips_made != expected) {
            fprintf(stderr, "%ux%u %s: mips made %u, expected %u\n", c->width, c->height, mode_names[mode],
                texture->mips_made, expected);
            failures += 1;
        }
        read_chain(window, texture, &chains[mode]);
        btbh_gpu_texture_destroy(texture);
    }
    btbh_gpu_texture_mips_test_mode(-1);
    Chain reference;
    reference_chain(pixels, c->width, c->height, c->layers, chains[0].levels, c->srgb, &reference);

    const Chain *base = &chains[BTBH_GPU_MIPS_DEFAULT];
    Distance cpu_total;
    Distance ref_total;
    memset(&cpu_total, 0, sizeof(cpu_total));
    memset(&ref_total, 0, sizeof(ref_total));
    char worst[160] = "";
    uint32_t worst_max = 0u;
    for (uint32_t layer = 0u; layer < c->layers; ++layer) {
        for (uint32_t level = 0u; level < base->levels; ++level) {
            const uint32_t w = level_extent(c->width, level);
            const uint32_t h = level_extent(c->height, level);
            /* (own and sdl: the default's bytes, to the byte.) */
            for (int mode = BTBH_GPU_MIPS_OWN; mode < (int)BTBH_GPU_MIPS_COUNT; ++mode) {
                if (mode == BTBH_GPU_MIPS_CPU && level > 0u) {
                    continue;
                }
                const Distance d = level_distance(base, &chains[mode], layer, level);
                if (d.differing != 0u) {
                    fprintf(stderr, "%ux%u%s layer %u level %u (%ux%u): %s differs from the default in %llu of %llu "
                        "bytes (at most %u)\n", c->width, c->height, c->srgb ? " srgb" : "", layer, level, w, h,
                        mode_names[mode], (unsigned long long)d.differing, (unsigned long long)d.bytes, d.max);
                    failures += 1;
                }
            }
            if (level == 0u) {
                continue;
            }
            /* (cpu: this file's filtering, within 1.) */
            const Distance r = level_distance(&reference, &chains[BTBH_GPU_MIPS_CPU], layer, level);
            distance_add(&ref_total, &r);
            if (r.max > 1u) {
                fprintf(stderr, "%ux%u%s layer %u level %u (%ux%u): cpu differs from the smoke's filtering in %llu of "
                    "%llu bytes (at most %u)\n", c->width, c->height, c->srgb ? " srgb" : "", layer, level, w, h,
                    (unsigned long long)r.differing, (unsigned long long)r.bytes, r.max);
                failures += 1;
            }
            const Distance d = level_distance(base, &chains[BTBH_GPU_MIPS_CPU], layer, level);
            distance_add(&cpu_total, &d);
            if (d.max > worst_max || worst[0] == '\0') {
                worst_max = d.max > worst_max ? d.max : worst_max;
                (void)snprintf(worst, sizeof(worst), "layer %u level %u (%ux%u): at most %u, %.1f%% of bytes", layer,
                    level, w, h, d.max, d.bytes > 0u ? 100.0 * (double)d.differing / (double)d.bytes : 0.0);
            }
        }
    }
    printf("%ux%u%s%s levels=%u: own and sdl equal the default to the byte; cpu vs the default (levels 1 on): at most "
        "%u, mean %.3f, %.1f%% of bytes differ (worst level: %s); cpu vs the smoke's filtering: at most %u in %llu "
        "bytes\n", c->width, c->height, c->srgb ? " srgb" : "", c->layers > 1u ? " 2 layers" : "", base->levels,
        cpu_total.max, cpu_total.bytes > 0u ? (double)cpu_total.sum / (double)cpu_total.bytes : 0.0,
        cpu_total.bytes > 0u ? 100.0 * (double)cpu_total.differing / (double)cpu_total.bytes : 0.0, worst,
        ref_total.max, (unsigned long long)ref_total.differing);
    chain_free(&reference);
    for (int mode = 0; mode < (int)BTBH_GPU_MIPS_COUNT; ++mode) {
        chain_free(&chains[mode]);
    }
    for (uint32_t layer = 0u; layer < c->layers; ++layer) {
        free(pixels[layer]);
    }
}

/* ---- the switches ---- */

static void set_variable(const char *name, const char *value) {
    if (value != NULL) {
        assert(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), name, value, true));
    } else {
        assert(SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), name));
    }
    btbh_gpu_texture_debug_test_reread();
}

/* BTBH_GPU_DEBUG_MIPS's values: a square texture's mips (SDL's by default) say which way they were made. */
static void check_mips_values(BTBHGPUWindow *window) {
    static const struct {
        const char *value;
        uint8_t vulkan_made;
        uint8_t other_made;
    } cases[] = {
        { "own", BTBH_GPU_MIPS_MADE_OWN, BTBH_GPU_MIPS_MADE_SDL },
        { " OWN\r\n", BTBH_GPU_MIPS_MADE_SDL, BTBH_GPU_MIPS_MADE_SDL }, /* (leading whitespace: not own) */
        { "Own \n", BTBH_GPU_MIPS_MADE_OWN, BTBH_GPU_MIPS_MADE_SDL },
        { "cpu", BTBH_GPU_MIPS_MADE_CPU, BTBH_GPU_MIPS_MADE_CPU },
        { "CPU\t", BTBH_GPU_MIPS_MADE_CPU, BTBH_GPU_MIPS_MADE_CPU },
        { "sdl", BTBH_GPU_MIPS_MADE_SDL, BTBH_GPU_MIPS_MADE_SDL },
        { "owner", BTBH_GPU_MIPS_MADE_SDL, BTBH_GPU_MIPS_MADE_SDL },
        { "", BTBH_GPU_MIPS_MADE_SDL, BTBH_GPU_MIPS_MADE_SDL },
        { NULL, BTBH_GPU_MIPS_MADE_SDL, BTBH_GPU_MIPS_MADE_SDL },
    };
    uint8_t *pixels = noise_pixels(32u, 32u, 7u);
    for (size_t index = 0u; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        set_variable("BTBH_GPU_DEBUG_MIPS", cases[index].value);
        BTBHGPUTextureReport report;
        memset(&report, 0, sizeof(report));
        BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, 32u, 32u, 1u,
            BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
            &report);
        assert(texture != NULL);
        const uint8_t expected = vulkan ? cases[index].vulkan_made : cases[index].other_made;
        if (texture->mips_made != expected) {
            fprintf(stderr, "BTBH_GPU_DEBUG_MIPS=\"%s\": mips made %u, expected %u\n",
                cases[index].value != NULL ? cases[index].value : "(unset)", texture->mips_made, expected);
            failures += 1;
        }
        btbh_gpu_texture_destroy(texture);
    }
    free(pixels);
    set_variable("BTBH_GPU_DEBUG_MIPS", NULL);
}

static uint64_t fnv1a64(const uint8_t *bytes, size_t size) {
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    for (size_t index = 0u; index < size; ++index) {
        hash ^= bytes[index];
        hash *= UINT64_C(0x100000001b3);
    }
    return hash;
}

/* The last texture read back must be `expected_serial`, its hashes those of the bytes read back here. */
static void check_hashes(BTBHGPUWindow *window, const BTBHGPUTexture *texture, uint32_t expected_serial,
    const char *what) {
    uint32_t serial = 0u;
    uint64_t hashes[64];
    const uint32_t count = btbh_gpu_texture_mip_hash_test_last(&serial, hashes, 64u);
    if (serial != expected_serial) {
        fprintf(stderr, "%s: the last read-back is n=%u, expected n=%u\n", what, serial, expected_serial);
        failures += 1;
        return;
    }
    if (texture == NULL) {
        return;
    }
    Chain chain;
    read_chain(window, texture, &chain);
    if (count != chain.layers * chain.levels) {
        fprintf(stderr, "%s: %u hashes, expected %u\n", what, count, chain.layers * chain.levels);
        failures += 1;
    } else {
        uint32_t index = 0u;
        for (uint32_t layer = 0u; layer < chain.layers; ++layer) {
            for (uint32_t level = 0u; level < chain.levels; ++level, ++index) {
                const uint64_t mine = fnv1a64(chain.bytes + chain.offset[layer][level],
                    (size_t)level_extent(chain.width, level) * level_extent(chain.height, level) * 4u);
                if (mine != hashes[index]) {
                    fprintf(stderr, "%s: layer %u level %u's hash %016llx, the bytes read back here %016llx\n", what,
                        layer, level, (unsigned long long)hashes[index], (unsigned long long)mine);
                    failures += 1;
                }
            }
        }
    }
    chain_free(&chain);
}

typedef struct ThreadMake {
    BTBHGPUWindow *window;
    const uint8_t *pixels;
    BTBHGPUTexture *texture;
} ThreadMake;

static int make_on_thread(void *data) {
    ThreadMake *make = (ThreadMake *)data;
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    make->texture = btbh_gpu_window_texture_create_rgba8_ex(make->window, make->pixels, 256u, 64u, 1u,
        BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    return 0;
}

static void check_mip_hash(BTBHGPUWindow *window) {
    SDL_GPUDevice *gpu = window->device->gpu;
    uint8_t *big = noise_pixels(512u, 128u, 21u);
    uint8_t *small = noise_pixels(256u, 64u, 22u);
    uint8_t *patch = noise_pixels(40u, 24u, 23u);

    /* (=1: a texture batched on this thread waits for the frame's start.) */
    set_variable("BTBH_GPU_DEBUG_TEXTURE_MIP_HASH", "1");
    btbh_gpu_texture_debug_say(gpu);
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *icons = btbh_gpu_window_texture_create_rgba8_ex(window, big, 512u, 128u, 1u,
        BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB, &report);
    assert(icons != NULL);
    check_hashes(window, NULL, 0u, "batched, before the frame's start");
    btbh_gpu_upload_batch_frame_start(gpu);
    check_hashes(window, icons, 1u, "batched, at the frame's start");

    /* (An update of its own: read back in the call. A batched one: at the frame's start.) */
    assert(btbh_gpu_texture_update_rgba8(icons, patch, 100u, 50u, 40u, 24u) == BTBH_GPU_OK);
    check_hashes(window, icons, 2u, "update");
    assert(btbh_gpu_texture_update_rgba8_ex(icons, patch, 470u, 100u, 40u, 24u, BTBH_GPU_TEXTURE_UPDATE_BATCHED) ==
        BTBH_GPU_OK);
    check_hashes(window, NULL, 2u, "batched update, before the frame's start");
    btbh_gpu_upload_batch_frame_start(gpu);
    check_hashes(window, icons, 3u, "batched update, at the frame's start");

    /* (Another thread: a command buffer of its own, read back in the call.) */
    ThreadMake make = { window, small, NULL };
    SDL_Thread *thread = SDL_CreateThread(make_on_thread, "mips smoke", &make);
    assert(thread != NULL);
    SDL_WaitThread(thread, NULL);
    assert(make.texture != NULL);
    check_hashes(window, make.texture, 4u, "another thread");
    btbh_gpu_texture_destroy(make.texture);

    /* (Destroyed before its read-back: dropped.) */
    BTBHGPUTexture *gone = btbh_gpu_window_texture_create_rgba8_ex(window, small, 256u, 64u, 1u,
        BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    assert(gone != NULL);
    btbh_gpu_texture_destroy(gone);
    btbh_gpu_upload_batch_frame_start(gpu);
    check_hashes(window, NULL, 4u, "destroyed before its read-back");

    /* (=256x64: that size only.) */
    set_variable("BTBH_GPU_DEBUG_TEXTURE_MIP_HASH", "256x64");
    BTBHGPUTexture *other = btbh_gpu_window_texture_create_rgba8_ex(window, big, 512u, 128u, 1u,
        BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    assert(other != NULL);
    btbh_gpu_upload_batch_frame_start(gpu);
    check_hashes(window, NULL, 0u, "=256x64, a 512x128");
    BTBHGPUTexture *sized = btbh_gpu_window_texture_create_rgba8_ex(window, small, 256u, 64u, 1u,
        BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    assert(sized != NULL);
    btbh_gpu_upload_batch_frame_start(gpu);
    check_hashes(window, sized, 1u, "=256x64, a 256x64");
    btbh_gpu_texture_destroy(sized);
    btbh_gpu_texture_destroy(other);

    /* (Values that aren't 1 or WxH: off.) */
    static const char *const off[] = { "0", "2", "512x", "x128", "512x128x2", "0x128", "yes" };
    for (size_t index = 0u; index < sizeof(off) / sizeof(off[0]); ++index) {
        set_variable("BTBH_GPU_DEBUG_TEXTURE_MIP_HASH", off[index]);
        BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, big, 512u, 128u, 1u,
            BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
            &report);
        assert(texture != NULL);
        btbh_gpu_upload_batch_frame_start(gpu);
        check_hashes(window, NULL, 0u, off[index]);
        btbh_gpu_texture_destroy(texture);
    }

    /* (At most 64 a process: of 70 textures, n=64 is the last.) */
    set_variable("BTBH_GPU_DEBUG_TEXTURE_MIP_HASH", "8x4");
    uint8_t *tiny = noise_pixels(8u, 4u, 24u);
    BTBHGPUTexture *many[70];
    for (uint32_t index = 0u; index < 70u; ++index) {
        many[index] = btbh_gpu_window_texture_create_rgba8_ex(window, tiny, 8u, 4u, 1u,
            BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
            &report);
        assert(many[index] != NULL);
    }
    btbh_gpu_upload_batch_frame_start(gpu);
    check_hashes(window, many[63], 64u, "the cap");
    for (uint32_t index = 0u; index < 70u; ++index) {
        btbh_gpu_texture_destroy(many[index]);
    }
    free(tiny);

    set_variable("BTBH_GPU_DEBUG_TEXTURE_MIP_HASH", NULL);
    btbh_gpu_texture_destroy(icons);
    free(patch);
    free(small);
    free(big);
    printf("BTBH_GPU_DEBUG_TEXTURE_MIP_HASH: batched at the frame's start, in the call elsewhere, sized, capped\n");
}

/* With cpu, an update's chain is made again from the updated level 0 (an update of its own and a batched one). */
static void check_cpu_update(BTBHGPUWindow *window) {
    uint8_t *pixels = noise_pixels(512u, 128u, 31u);
    uint8_t *patch = noise_pixels(40u, 24u, 32u);
    btbh_gpu_texture_mips_test_mode(BTBH_GPU_MIPS_CPU);
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, 512u, 128u, 1u,
        BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB, &report);
    assert(texture != NULL && texture->mips_made == BTBH_GPU_MIPS_MADE_CPU);
    const struct {
        uint32_t x;
        uint32_t y;
        uint32_t flags;
    } updates[2] = { { 100u, 50u, 0u }, { 472u, 104u, BTBH_GPU_TEXTURE_UPDATE_BATCHED } };
    for (uint32_t index = 0u; index < 2u; ++index) {
        assert(btbh_gpu_texture_update_rgba8_ex(texture, patch, updates[index].x, updates[index].y, 40u, 24u,
                   updates[index].flags) == BTBH_GPU_OK);
        for (uint32_t row = 0u; row < 24u; ++row) {
            memcpy(pixels + (((size_t)(updates[index].y + row) * 512u) + updates[index].x) * 4u,
                patch + (size_t)row * 40u * 4u, 40u * 4u);
        }
        Chain chain;
        Chain reference;
        read_chain(window, texture, &chain);
        reference_chain(&pixels, 512u, 128u, 1u, chain.levels, true, &reference);
        for (uint32_t level = 0u; level < chain.levels; ++level) {
            const Distance d = level_distance(&reference, &chain, 0u, level);
            if (d.max > (level == 0u ? 0u : 1u)) {
                fprintf(stderr, "cpu update %u level %u: %llu of %llu bytes differ from the smoke's (at most %u)\n",
                    index, level, (unsigned long long)d.differing, (unsigned long long)d.bytes, d.max);
                failures += 1;
            }
        }
        chain_free(&reference);
        chain_free(&chain);
    }
    btbh_gpu_texture_destroy(texture);
    btbh_gpu_texture_mips_test_mode(-1);
    free(patch);
    free(pixels);
    printf("BTBH_GPU_DEBUG_MIPS=cpu: an update's mips made again from the updated level 0\n");
}

int main(void) {
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    const BTBHGPUDeviceDescriptor device_descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = 1,
    };
    BTBHGPUDeviceReport device_report;
    memset(&device_report, 0, sizeof(device_report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&device_descriptor, &device_report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", device_report.message);
        return SMOKE_SKIP;
    }
    BTBHGPUWindow *window = open_window(device);
    const char *driver = SDL_GetGPUDeviceDriver(device->gpu);
    vulkan = driver != NULL && strcmp(driver, "vulkan") == 0;
    /* (The test's own switches: neither variable from the caller's environment.) */
    set_variable("BTBH_GPU_DEBUG_MIPS", NULL);
    set_variable("BTBH_GPU_DEBUG_TEXTURE_MIP_HASH", NULL);

    static const uint8_t orange[4] = { 200u, 120u, 40u, 255u };
    static const uint8_t blue[4] = { 20u, 60u, 230u, 200u };
    static const uint8_t grey[4] = { 128u, 128u, 128u, 64u };
    check_texture(window, 2048u, 1024u, orange);
    check_texture(window, 64u, 256u, blue);
    check_texture(window, 256u, 16u, grey);
    check_texture(window, 256u, 256u, orange);
    check_array(window);

    static const NoiseCase noise[] = {
        { 512u, 128u, 1u, true },   /* v2's icons.png */
        { 256u, 64u, 1u, false },
        { 2048u, 1024u, 1u, false },
        { 64u, 256u, 1u, true },
        { 256u, 16u, 1u, false },
        { 300u, 75u, 1u, true },    /* odd sides */
        { 512u, 512u, 1u, true },   /* square, the icons' control: SDL's by default */
        { 256u, 256u, 1u, true },
        { 128u, 32u, 2u, false },   /* an array */
    };
    for (uint32_t index = 0u; index < sizeof(noise) / sizeof(noise[0]); ++index) {
        check_noise(window, &noise[index], 100u + index * 10u);
    }
    check_mips_values(window);
    check_mip_hash(window);
    check_cpu_update(window);

    btbh_gpu_window_destroy(window);
    btbh_gpu_device_destroy(device);
    if (failures != 0) {
        fprintf(stderr, "texture mips smoke: %d checks failed\n", failures);
        return 1;
    }
    printf("texture mips smoke: every level written, the same bytes every way (driver %s)\n", driver);
    return 0;
}
