/* stb_image's decode as the renderer builds it, against stb's generic C path and a stored hash (since 0.27.0).
 *
 * Since 0.27.0 btbh_gpu_texture.c defines STBI_NEON on arm64 (Android arm64-v8a, Apple Silicon, iOS), so a JPEG's IDCT,
 * colour conversion and 2 x 2 chroma upsampling run stb's NEON code there, as they run its SSE2 code on x86. stb
 * documents both as giving its generic C path's bytes. This test decodes Fixtures/decode-check.jpg (100 x 60, baseline,
 * 4:2:0 chroma, made for it with Pillow: it takes all three SIMD kernels and their scalar tails) through the renderer's
 * decode (btbh_gpu_texture_decode_memory_rgba8: NEON on arm64, SSE2 on x86) and through a copy of stb_image built here
 * with STBI_NO_SIMD, and checks that both give the same RGBA8 bytes, whose FNV-1a 64 hash is the one stored below
 * (made on Windows x64 with SSE2). On an arm64 build it also checks that the renderer's decode is the NEON one, so the
 * Mac's tools/check.sh proves the NEON path gives the x86 bytes.
 *
 * Folders (since the 0.27.0 review): every folder given as an argument, and every one in BTBH_STB_DECODE_DIR (several
 * separated by ';'), is walked (links and Windows junctions aren't followed); every .jpg and .jpeg file under it, and
 * every JPEG embedded in a .glb under it (each JPEG start in its binary chunk, as stb finds an image there), is decoded
 * both ways and compared byte for byte. It prints each file that differs, then the counts, and fails when one differs,
 * when an entry can't be read, when nothing was compared, or (since the delta review) when fewer files or embedded
 * JPEGs were compared than --expect-files N and --expect-embedded M ask. A real game's JPEGs, then, on the machine
 * whose decode is to be proven (v2's: 18 files and 1 embedded):
 *     btbh_gpu_stb_decode_test --expect-files 18 --expect-embedded 1 <Be-The-Bullet-Hell>/v2/assets
 *
 * stb's memory (since the third review): the generic copy counts its allocations (a realloc as the old and the new
 * block at once), and every image it decodes, the fixtures, Fixtures/interlaced-rgba8.png, -rgba16.png and -rgb8.png
 * (Adam7, flat colour so that they compress well: the worst case for the decode workers' reservation) and every folder
 * JPEG, must allocate at most the need a decode worker reserves for it (btbh_gpu_decode_test_need, without the file);
 * and a PNG whose 64 KiB head ends inside a big tEXt chunk, or with an unknown critical chunk, is the calling thread's.
 * No GPU. */
#undef NDEBUG

#include "btbh_gpu_internal.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/stat.h>
#endif

/* The generic copy's allocations, counted: what it holds now, the most it held (a realloc as the old and the new block
   at once, as while it copies). A size header before each block. (One thread.) */
static uint64_t counted_now;
static uint64_t counted_peak;
#define COUNTED_HEADER 16u

static void counted_note(uint64_t extra) {
    counted_peak = counted_now + extra > counted_peak ? counted_now + extra : counted_peak;
}

static void *counted_malloc(size_t size) {
    unsigned char *block = (unsigned char *)malloc(size + COUNTED_HEADER);
    if (block == NULL) {
        return NULL;
    }
    memcpy(block, &size, sizeof(size));
    counted_now += size;
    counted_note(0u);
    return block + COUNTED_HEADER;
}

static void counted_free(void *pointer) {
    if (pointer == NULL) {
        return;
    }
    unsigned char *block = (unsigned char *)pointer - COUNTED_HEADER;
    size_t size = 0u;
    memcpy(&size, block, sizeof(size));
    counted_now -= size;
    free(block);
}

static void *counted_realloc(void *pointer, size_t size) {
    if (pointer == NULL) {
        return counted_malloc(size);
    }
    unsigned char *block = (unsigned char *)pointer - COUNTED_HEADER;
    size_t old = 0u;
    memcpy(&old, block, sizeof(old));
    counted_note(size);
    unsigned char *grown = (unsigned char *)realloc(block, size + COUNTED_HEADER);
    if (grown == NULL) {
        return NULL;
    }
    memcpy(grown, &size, sizeof(size));
    counted_now = counted_now - old + size;
    counted_note(0u);
    return grown + COUNTED_HEADER;
}

/* stb_image's generic C path: a copy of its own, static, beside the renderer's, its allocations counted. */
#define STBI_MALLOC(size) counted_malloc(size)
#define STBI_REALLOC(pointer, size) counted_realloc(pointer, size)
#define STBI_FREE(pointer) counted_free(pointer)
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
#define PATH_CAPACITY 2048u

static uint64_t fnv1a(const uint8_t *bytes, size_t size) {
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t index = 0u; index < size; ++index) {
        hash ^= bytes[index];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

/* ---- the folders ---- */

typedef struct FolderCounts {
    uint32_t files;           /* .jpg / .jpeg files compared */
    uint32_t glbs;            /* .glb files looked into */
    uint32_t embedded;        /* JPEGs in them compared */
    uint32_t refused;         /* JPEG files neither decode reads (both refuse them: the same) */
    uint32_t differ;
    uint32_t unreadable;      /* entries, files or folders that couldn't be read */
    uint32_t links;           /* links and junctions not followed */
    uint64_t pixels;
    uint64_t encoded_bytes;   /* the JPEG files' */
} FolderCounts;

/* stb's allocations against the decode workers' need, over every image decoded. */
typedef struct MemoryCheck {
    uint32_t weighed;         /* decodes weighed (a need the workers would reserve) */
    uint32_t over;            /* of those, more allocated than the need */
    double most_of_need;      /* the largest peak / need */
    double most_of_output;    /* the largest peak / the RGBA8 output */
} MemoryCheck;
static MemoryCheck memory_check;

static bool ends_with(const char *name, const char *suffix) {
    const size_t length = strlen(name);
    const size_t suffix_length = strlen(suffix);
    return length >= suffix_length && SDL_strcasecmp(name + length - suffix_length, suffix) == 0;
}

/* One JPEG both ways: 1 when both decode it to the same bytes, 0 when both refuse it, -1 when they differ. */
static int compare_one(const uint8_t *encoded, size_t size, const char *what, uint64_t *pixels) {
    if (size == 0u || size > (size_t)INT32_MAX) {
        return 0;
    }
    uint8_t *renderer = NULL;
    uint32_t width = 0u;
    uint32_t height = 0u;
    const bool renderer_ok = btbh_gpu_texture_decode_memory_rgba8(encoded, size, &renderer, &width, &height);
    int generic_width = 0;
    int generic_height = 0;
    int channels = 0;
    const uint64_t before = counted_now;
    counted_peak = counted_now;
    stbi_uc *generic = stbi_load_from_memory(encoded, (int)size, &generic_width, &generic_height, &channels, 4);
    const uint64_t peak = counted_peak - before;
    if (generic != NULL) {
        /* (What a decode worker would reserve for it: 0 when it leaves it to the calling thread.) */
        const uint64_t need = btbh_gpu_decode_test_need(encoded, size, false);
        if (need > 0u) {
            const double output = (double)generic_width * (double)generic_height * 4.0;
            memory_check.weighed += 1u;
            memory_check.most_of_need = SDL_max(memory_check.most_of_need, (double)peak / (double)need);
            memory_check.most_of_output = SDL_max(memory_check.most_of_output, (double)peak / output);
            if (peak > need) {
                printf("OVER THE NEED %s %dx%d: stb allocated %llu bytes at most (%.2fx the output), the need is %llu\n",
                    what, generic_width, generic_height, (unsigned long long)peak, (double)peak / output,
                    (unsigned long long)need);
                memory_check.over += 1u;
            }
        }
    }
    int result = 0;
    if (!renderer_ok && generic == NULL) {
        result = 0;
    } else if (!renderer_ok || generic == NULL || (uint32_t)generic_width != width ||
               (uint32_t)generic_height != height) {
        printf("DIFFERS %s: the renderer's decode %s %ux%u, stb's generic C %s %dx%d\n", what,
            renderer_ok ? "read" : "refused", (unsigned)width, (unsigned)height, generic != NULL ? "read" : "refused",
            generic_width, generic_height);
        result = -1;
    } else {
        const size_t bytes = (size_t)width * height * 4u;
        if (memcmp(renderer, generic, bytes) != 0) {
            size_t differing = 0u;
            int largest = 0;
            for (size_t index = 0u; index < bytes; ++index) {
                const int delta = abs((int)renderer[index] - (int)generic[index]);
                differing += delta != 0 ? 1u : 0u;
                largest = delta > largest ? delta : largest;
            }
            printf("DIFFERS %s %ux%u: %zu of %zu bytes, by up to %d\n", what, (unsigned)width, (unsigned)height,
                differing, bytes, largest);
            result = -1;
        } else {
            *pixels += (uint64_t)width * height;
            result = 1;
        }
    }
    stbi_image_free(generic);
    free(renderer);
    return result;
}

/* A .glb's binary chunk: each JPEG start (FF D8 FF) in it decoded both ways from there to the chunk's end, as stb reads
   an embedded image; starts both decodes refuse aren't images (vertex data that happens to hold the bytes). A chunk
   whose length passes the file's end is read to the end (no offset wraps, on 32 bits either). */
static void compare_glb(const char *path, FolderCounts *counts) {
    size_t size = 0u;
    uint8_t *bytes = (uint8_t *)SDL_LoadFile(path, &size);
    if (bytes == NULL) {
        printf("UNREADABLE %s: %s\n", path, SDL_GetError());
        counts->unreadable += 1u;
        return;
    }
    counts->glbs += 1u;
    if (size >= 20u && memcmp(bytes, "glTF", 4u) == 0) {
        size_t offset = 12u;
        while (offset + 8u <= size) {
            const uint32_t length = (uint32_t)bytes[offset] | ((uint32_t)bytes[offset + 1u] << 8) |
                ((uint32_t)bytes[offset + 2u] << 16) | ((uint32_t)bytes[offset + 3u] << 24);
            const bool binary = memcmp(bytes + offset + 4u, "BIN\0", 4u) == 0;
            const size_t start = offset + 8u;
            const size_t chunk = (size_t)length <= size - start ? (size_t)length : size - start;
            const size_t end = start + chunk;
            if (binary) {
                for (size_t at = start; at + 3u <= end; ++at) {
                    if (bytes[at] != 0xFFu || bytes[at + 1u] != 0xD8u || bytes[at + 2u] != 0xFFu) {
                        continue;
                    }
                    char what[PATH_CAPACITY + 64u];
                    (void)snprintf(what, sizeof(what), "%s (embedded at %zu)", path, at - start);
                    const int result = compare_one(bytes + at, end - at, what, &counts->pixels);
                    if (result > 0) {
                        counts->embedded += 1u;
                    } else if (result < 0) {
                        counts->differ += 1u;
                    }
                }
            }
            if (chunk < (size_t)length || size - end < 8u) {
                break;
            }
            offset = end + ((4u - (chunk & 3u)) & 3u);
        }
    }
    SDL_free(bytes);
}

static void compare_jpeg_file(const char *path, FolderCounts *counts) {
    size_t size = 0u;
    uint8_t *bytes = (uint8_t *)SDL_LoadFile(path, &size);
    if (bytes == NULL) {
        printf("UNREADABLE %s: %s\n", path, SDL_GetError());
        counts->unreadable += 1u;
        return;
    }
    const int result = compare_one(bytes, size, path, &counts->pixels);
    if (result > 0) {
        counts->files += 1u;
        counts->encoded_bytes += size;
    } else if (result == 0) {
        printf("REFUSED by both %s\n", path);
        counts->refused += 1u;
    } else {
        counts->differ += 1u;
    }
    SDL_free(bytes);
}

typedef struct Walk {
    FolderCounts *counts;
} Walk;

static void walk(const char *folder, FolderCounts *counts);

/* An entry's kind, not following links: 'd' a folder, 'f' a file, 'l' a link (on Windows a folder that is a reparse
   point: a junction or a link; not walked, so a tree's links can't count its JPEGs twice or loop; a file that is one, a
   OneDrive placeholder or a deduplicated file, is a file), 'o' anything else, 0 when it can't be looked at. On Windows
   SDL's UTF-8 path is made UTF-16 first (any name). */
static char entry_kind(const char *path) {
#if defined(_WIN32)
    wchar_t wide[PATH_CAPACITY];
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, (int)PATH_CAPACITY) == 0) {
        return 0;
    }
    const DWORD attributes = GetFileAttributesW(wide);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        return 0;
    }
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0u) {
        return (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0u ? 'l' : 'd';
    }
    return 'f';
#else
    struct stat info;
    if (lstat(path, &info) != 0) {
        return 0;
    }
    return S_ISLNK(info.st_mode) ? 'l' : S_ISDIR(info.st_mode) ? 'd' : S_ISREG(info.st_mode) ? 'f' : 'o';
#endif
}

static SDL_EnumerationResult SDLCALL walk_entry(void *data, const char *directory, const char *name) {
    Walk *state = (Walk *)data;
    char path[PATH_CAPACITY];
    const size_t length = strlen(directory);
    const bool separated = length > 0u && (directory[length - 1u] == '/' || directory[length - 1u] == '\\');
    const int wrote = snprintf(path, sizeof(path), "%s%s%s", directory, separated ? "" : "/", name);
    if (wrote < 0 || (size_t)wrote >= sizeof(path)) {
        printf("UNREADABLE %s%s%s: the path is longer than %u bytes\n", directory, separated ? "" : "/", name,
            (unsigned)PATH_CAPACITY);
        state->counts->unreadable += 1u;
        return SDL_ENUM_CONTINUE;
    }
    const char kind = entry_kind(path);
    if (kind == 0) {
        printf("UNREADABLE %s\n", path);
        state->counts->unreadable += 1u;
    } else if (kind == 'l') {
        state->counts->links += 1u;
    } else if (kind == 'd') {
        walk(path, state->counts);
    } else if (kind == 'f') {
        if (ends_with(name, ".jpg") || ends_with(name, ".jpeg")) {
            compare_jpeg_file(path, state->counts);
        } else if (ends_with(name, ".glb")) {
            compare_glb(path, state->counts);
        }
    }
    return SDL_ENUM_CONTINUE;
}

static void walk(const char *folder, FolderCounts *counts) {
    Walk state = { counts };
    if (!SDL_EnumerateDirectory(folder, walk_entry, &state)) {
        printf("UNREADABLE folder %s: %s\n", folder, SDL_GetError());
        counts->unreadable += 1u;
    }
}

/* A count option's value: a whole number. */
static bool parse_count(const char *text, uint32_t *value) {
    if (text == NULL || text[0] == '\0') {
        return false;
    }
    uint64_t parsed = 0u;
    for (const char *digit = text; *digit != '\0'; ++digit) {
        if (*digit < '0' || *digit > '9') {
            return false;
        }
        parsed = parsed * 10u + (uint64_t)(*digit - '0');
        if (parsed > UINT32_MAX) {
            return false;
        }
    }
    *value = (uint32_t)parsed;
    return true;
}

/* The folders (arguments, BTBH_STB_DECODE_DIR) and the counts they must reach (--expect-files N, --expect-embedded
   M); 0 when every JPEG compared gave the same bytes, at least one was compared (when a folder was given), the counts
   reached the expected ones, and nothing was unreadable; 2 for a bad option. */
static int check_folders(int argc, char **argv) {
    FolderCounts counts;
    memset(&counts, 0, sizeof(counts));
    uint32_t folders = 0u;
    uint32_t expect_files = 0u;
    uint32_t expect_embedded = 0u;
    for (int index = 1; index < argc; ++index) {
        if (strcmp(argv[index], "--expect-files") == 0 || strcmp(argv[index], "--expect-embedded") == 0) {
            uint32_t *value = strcmp(argv[index], "--expect-files") == 0 ? &expect_files : &expect_embedded;
            if (index + 1 >= argc || !parse_count(argv[index + 1], value)) {
                fprintf(stderr, "%s needs a count\n", argv[index]);
                return 2;
            }
            index += 1;
            continue;
        }
        walk(argv[index], &counts);
        folders += 1u;
    }
    const char *listed = SDL_getenv("BTBH_STB_DECODE_DIR");
    if (listed != NULL && listed[0] != '\0') {
        char *copy = SDL_strdup(listed);
        assert(copy != NULL);
        char *state = NULL;
        for (char *folder = SDL_strtok_r(copy, ";", &state); folder != NULL; folder = SDL_strtok_r(NULL, ";", &state)) {
            if (folder[0] != '\0') {
                walk(folder, &counts);
                folders += 1u;
            }
        }
        SDL_free(copy);
    }
    if (folders == 0u) {
        if (expect_files != 0u || expect_embedded != 0u) {
            fprintf(stderr, "expected counts given but no folder\n");
            return 1;
        }
        return 0;
    }
    printf("folders (%u): %u JPEG files (%.1f MB) and %u JPEGs embedded in %u glb files compared (%.1f Mpx) "
           "with the renderer's decode (%s) against stb's generic C: %u differ; %u JPEG files refused by both, %u "
           "unreadable, %u links not followed\n", (unsigned)folders, (unsigned)counts.files,
        (double)counts.encoded_bytes / 1048576.0, (unsigned)counts.embedded, (unsigned)counts.glbs,
        (double)counts.pixels / 1000000.0, btbh_gpu_texture_decode_simd(), (unsigned)counts.differ,
        (unsigned)counts.refused, (unsigned)counts.unreadable, (unsigned)counts.links);
    int result = counts.differ == 0u && counts.unreadable == 0u ? 0 : 1;
    printf("stb's allocations: %u decodes weighed, %u over the need; at most %.3f of the need, %.3fx the output\n",
        (unsigned)memory_check.weighed, (unsigned)memory_check.over, memory_check.most_of_need,
        memory_check.most_of_output);
    if (memory_check.over != 0u) {
        result = 1;
    }
    if (counts.files + counts.embedded == 0u) {
        printf("nothing compared: no JPEG under the folders given\n");
        result = 1;
    }
    if (counts.files < expect_files || counts.embedded < expect_embedded) {
        printf("fewer JPEGs than expected: %u files (at least %u expected), %u embedded (at least %u expected)\n",
            (unsigned)counts.files, (unsigned)expect_files, (unsigned)counts.embedded, (unsigned)expect_embedded);
        result = 1;
    }
    return result;
}

/* `png` with a chunk of `type` and `length` zero bytes after its IHDR (stb reads no CRC). The caller frees it. */
static uint8_t *png_with_chunk(const uint8_t *png, size_t size, const char *type, uint32_t length, size_t *out_size) {
    const size_t after_ihdr = 8u + 25u;
    *out_size = size + 12u + length;
    uint8_t *out = (uint8_t *)calloc(1u, *out_size);
    assert(out != NULL && size > after_ihdr);
    memcpy(out, png, after_ihdr);
    out[after_ihdr] = (uint8_t)(length >> 24);
    out[after_ihdr + 1u] = (uint8_t)(length >> 16);
    out[after_ihdr + 2u] = (uint8_t)(length >> 8);
    out[after_ihdr + 3u] = (uint8_t)length;
    memcpy(out + after_ihdr + 4u, type, 4u);
    memcpy(out + after_ihdr + 12u + length, png + after_ihdr, size - after_ihdr);
    return out;
}

int main(int argc, char **argv) {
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
    /* stb's allocations against the need: the JPEG fixture and the interlaced PNGs (both decodes the same bytes too). */
    uint64_t fixture_pixels = 0u;
    assert(compare_one(encoded, size, "decode-check.jpg", &fixture_pixels) == 1);
    SDL_free(encoded);
    static const char *const interlaced[3] = { "interlaced-rgba8.png", "interlaced-rgba16.png", "interlaced-rgb8.png" };
    for (uint32_t index = 0u; index < 3u; ++index) {
        char path[PATH_CAPACITY];
        (void)snprintf(path, sizeof(path), "%s/%s", BTBH_GPU_FIXTURE_DIR, interlaced[index]);
        size_t png_size = 0u;
        uint8_t *png = (uint8_t *)SDL_LoadFile(path, &png_size);
        if (png == NULL) {
            fprintf(stderr, "%s: %s\n", interlaced[index], SDL_GetError());
            return 1;
        }
        const uint32_t over = memory_check.over;
        counted_peak = counted_now;
        const int compared = compare_one(png, png_size, interlaced[index], &fixture_pixels);
        int w = 0;
        int h = 0;
        int c = 0;
        assert(stbi_info_from_memory(png, (int)png_size, &w, &h, &c));
        printf("%s %dx%d: both decodes the same: %s; stb allocated %.3fx the output, the need %.3fx\n",
            interlaced[index], w, h, compared == 1 ? "yes" : "no", (double)counted_peak / ((double)w * h * 4.0),
            (double)btbh_gpu_decode_test_need(png, png_size, false) / ((double)w * h * 4.0));
        SDL_free(png);
        if (compared != 1 || memory_check.over != over) {
            fprintf(stderr, "%s: the decodes differ or stb allocated more than the need\n", interlaced[index]);
            return 1;
        }
    }
    {
        /* The PNG head walk (the third review's N2): stb's PNG header scan walks the chunks to IDAT or tRNS and writes a
           shared static on a critical chunk it doesn't know, so a decode worker sizes a PNG only when its head reaches
           IDAT through chunks stb knows or skips; else the image is the calling thread's (need 0). */
        char path[PATH_CAPACITY];
        (void)snprintf(path, sizeof(path), "%s/interlaced-rgb8.png", BTBH_GPU_FIXTURE_DIR);
        size_t png_size = 0u;
        uint8_t *png = (uint8_t *)SDL_LoadFile(path, &png_size);
        assert(png != NULL);
        size_t text_size = 0u;
        uint8_t *text = png_with_chunk(png, png_size, "tEXt", 70000u, &text_size);
        size_t unknown_size = 0u;
        uint8_t *unknown = png_with_chunk(png, png_size, "ABCD", 4u, &unknown_size);
        const uint64_t head_need = btbh_gpu_decode_test_need(text, 64u * 1024u, false);
        const uint64_t whole_need = btbh_gpu_decode_test_need(text, text_size, false);
        const uint64_t unknown_need = btbh_gpu_decode_test_need(unknown, unknown_size, false);
        printf("PNG heads: a 70,000-byte tEXt before IDAT, its 64 KiB head: need %llu (the calling thread's), the whole "
               "file: need %llu; an unknown critical chunk: need %llu (the calling thread's)\n",
            (unsigned long long)head_need, (unsigned long long)whole_need, (unsigned long long)unknown_need);
        free(text);
        free(unknown);
        SDL_free(png);
        if (head_need != 0u || whole_need == 0u || unknown_need != 0u) {
            fprintf(stderr, "the PNG head walk: a worker would scan a head stb must not\n");
            return 1;
        }
    }
    const int folders = check_folders(argc, argv);
    if (folders == 2) {
        return 2;
    }
    if (folders != 0) {
        fprintf(stderr, "stb decode test: the folders' check failed (above)\n");
        return 1;
    }
    printf("stb decode test passed\n");
    return 0;
}
