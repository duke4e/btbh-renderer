/* stb_image's decode as the renderer builds it, against stb's generic C path and a stored hash (since 0.27.0).
 *
 * Since 0.27.0 btbh_gpu_texture.c defines STBI_NEON on arm64 (Android arm64-v8a, Apple Silicon, iOS), so a JPEG's IDCT,
 * colour conversion and 2 x 2 chroma upsampling run stb's NEON code there, as they run its SSE2 code on x86. stb
 * documents both as giving its generic C path's bytes. This test decodes Fixtures/decode-check.jpg (100 x 60, baseline,
 * 4:2:0 chroma, made for it with Pillow: it takes all three SIMD kernels and their scalar tails) through the renderer's
 * decode (btbh_gpu_texture_decode_memory_rgba8: NEON on arm64, SSE2 on x86) and through a copy of stb_image built here
 * with STBI_NO_SIMD, and checks that both give the same RGBA8 bytes, whose FNV-1a 64 hash is the one stored below
 * (made on Windows x64 with SSE2). On an arm64 build it also checks that the renderer's decode is the NEON one, so the
 * Mac's tools/check.sh proves the NEON path gives the x86 bytes. No GPU. */
#undef NDEBUG

#include "btbh_gpu_internal.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* stb_image's generic C path: a copy of its own, static, beside the renderer's. */
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_image.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

/* Fixtures/decode-check.jpg's RGBA8 pixels, row by row, FNV-1a 64 (Windows x64, stb_image 2.30 with SSE2, the
   renderer's decode; stb's generic C path gives the same). */
#define DECODE_CHECK_WIDTH 100u
#define DECODE_CHECK_HEIGHT 60u
#define DECODE_CHECK_HASH UINT64_C(0xce875dc7be9273f2)

static uint64_t fnv1a(const uint8_t *bytes, size_t size) {
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t index = 0u; index < size; ++index) {
        hash ^= bytes[index];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

int main(void) {
    size_t size = 0u;
    uint8_t *encoded = (uint8_t *)SDL_LoadFile(BTBH_GPU_FIXTURE_DIR "/decode-check.jpg", &size);
    if (encoded == NULL) {
        fprintf(stderr, "decode-check.jpg: %s\n", SDL_GetError());
        return 1;
    }
    assert(size > 0u && size < (size_t)INT32_MAX);

    /* The renderer's decode (its SIMD: NEON on arm64, SSE2 on x86). */
    uint8_t *renderer = NULL;
    uint32_t width = 0u;
    uint32_t height = 0u;
    assert(btbh_gpu_texture_decode_memory_rgba8(encoded, size, &renderer, &width, &height));
    assert(width == DECODE_CHECK_WIDTH && height == DECODE_CHECK_HEIGHT);
    const size_t bytes = (size_t)width * height * 4u;
    const uint64_t renderer_hash = fnv1a(renderer, bytes);

    /* stb's generic C path. */
    int generic_width = 0;
    int generic_height = 0;
    int channels = 0;
    stbi_uc *generic = stbi_load_from_memory(encoded, (int)size, &generic_width, &generic_height, &channels, 4);
    assert(generic != NULL);
    assert((uint32_t)generic_width == width && (uint32_t)generic_height == height && channels == 3);
    const uint64_t generic_hash = fnv1a(generic, bytes);

    const char *simd = btbh_gpu_texture_decode_simd();
    printf("decode-check.jpg %ux%u: the renderer's decode (%s) %016llx, stb's generic C %016llx, stored %016llx\n",
        (unsigned)width, (unsigned)height, simd, (unsigned long long)renderer_hash, (unsigned long long)generic_hash,
        (unsigned long long)DECODE_CHECK_HASH);
    if (memcmp(renderer, generic, bytes) != 0) {
        size_t differing = 0u;
        for (size_t index = 0u; index < bytes; ++index) {
            differing += renderer[index] != generic[index] ? 1u : 0u;
        }
        fprintf(stderr, "the renderer's decode (%s) and stb's generic C path differ in %zu bytes\n", simd, differing);
        return 1;
    }
    if (renderer_hash != DECODE_CHECK_HASH) {
        fprintf(stderr, "decode-check.jpg's pixels aren't the stored ones\n");
        return 1;
    }
#if defined(__aarch64__) || defined(_M_ARM64)
    /* (arm64: the NEON path, since 0.27.0.) */
    if (strcmp(simd, "NEON") != 0) {
        fprintf(stderr, "an arm64 build decodes with %s, not NEON\n", simd);
        return 1;
    }
#endif
    stbi_image_free(generic);
    free(renderer);
    SDL_free(encoded);
    printf("stb decode test passed\n");
    return 0;
}
