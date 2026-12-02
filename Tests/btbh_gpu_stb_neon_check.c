/* btbh_gpu_stb_decode_test's folder check without SDL or the renderer (since the 0.27.0 review), for a device the
 * renderer's CMake doesn't build for: the phone (Android arm64-v8a, where v2 builds the C core with cargo).
 *
 * One file, compiled three times into one program:
 * - with BTBH_STB_CHECK_RENDERER: stb_image as btbh_gpu_texture.c compiles it (STBI_NO_STDIO, STB_IMAGE_STATIC, and
 *   STBI_NEON on arm64), and the renderer's decode: stbi_load_from_memory to RGBA8, as
 *   btbh_gpu_texture_decode_memory_rgba8 calls it;
 * - with BTBH_STB_CHECK_GENERIC: the same stb_image with STBI_NO_SIMD, its generic C path;
 * - with neither: main. Every folder given is walked (links and Windows junctions aren't followed); every .jpg and
 *   .jpeg file under it, and every JPEG embedded in a .glb under it (each JPEG start in its binary chunk), is decoded
 *   both ways and compared byte for byte. It prints each file that differs, then the counts, and exits 1 when one
 *   differs, an entry can't be read, nothing was compared, or (since the delta review) fewer files or embedded JPEGs were
 *   compared than --expect-files N and --expect-embedded M ask; 2 for a bad option.
 * The NDK, from the renderer checkout (CC: the NDK's aarch64-linux-android26-clang, a PIE by default; also any C11
 * compiler with POSIX dirent, the Mac's cc, and MSVC; -lm for stb's pow and ldexp, which bionic and glibc keep in libm):
 *     for part in RENDERER GENERIC MAIN; do
 *         "$CC" -O2 -std=c11 -DBTBH_STB_CHECK_$part -Iexternal/raylib/src/external \
 *             -c Tests/btbh_gpu_stb_neon_check.c -o "/tmp/stb-check-$part.o"
 *     done
 *     "$CC" -o /tmp/btbh_stb_check /tmp/stb-check-RENDERER.o /tmp/stb-check-GENERIC.o /tmp/stb-check-MAIN.o -lm
 *     adb push /tmp/btbh_stb_check /data/local/tmp/ && adb shell chmod 755 /data/local/tmp/btbh_stb_check
 *     adb push <Be-The-Bullet-Hell>/v2/assets /data/local/tmp/v2-assets
 *     adb shell /data/local/tmp/btbh_stb_check --expect-files 18 --expect-embedded 1 /data/local/tmp/v2-assets
 * (v2's assets: 18 JPEG files and 1 embedded. BTBH_STB_CHECK_MAIN is only a name for the loop: main is what neither of
 * the others defines.) */
#if defined(BTBH_STB_CHECK_RENDERER) || defined(BTBH_STB_CHECK_GENERIC)

#include <stddef.h>
#include <stdlib.h>

#define STBI_NO_STDIO
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#if defined(BTBH_STB_CHECK_RENDERER)
/* (btbh_gpu_texture.c's.) */
#if defined(__aarch64__) || defined(_M_ARM64)
#define STBI_NEON
#endif
#else
#define STBI_NO_SIMD
#endif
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

#if defined(BTBH_STB_CHECK_RENDERER)
unsigned char *btbh_stb_check_renderer(const unsigned char *encoded, int size, int *width, int *height) {
    int channels = 0;
    return stbi_load_from_memory(encoded, size, width, height, &channels, 4);
}

const char *btbh_stb_check_renderer_simd(void) {
#if defined(STBI_NEON)
    return "NEON";
#elif defined(STBI_SSE2)
    return stbi__sse2_available() ? "SSE2" : "C";
#else
    return "C";
#endif
}
#else
unsigned char *btbh_stb_check_generic(const unsigned char *encoded, int size, int *width, int *height) {
    int channels = 0;
    return stbi_load_from_memory(encoded, size, width, height, &channels, 4);
}
#endif

#else /* main */

#if defined(_WIN32) && !defined(_CRT_SECURE_NO_WARNINGS)
/* (fopen, as on every other platform.) */
#define _CRT_SECURE_NO_WARNINGS
#endif
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
/* (lstat and S_ISLNK are POSIX.1-2008's: glibc declares them under -std=c11 only when asked; bionic and macOS always.) */
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

unsigned char *btbh_stb_check_renderer(const unsigned char *encoded, int size, int *width, int *height);
const char *btbh_stb_check_renderer_simd(void);
unsigned char *btbh_stb_check_generic(const unsigned char *encoded, int size, int *width, int *height);

#define PATH_CAPACITY 2048u

typedef struct Counts {
    unsigned files;
    unsigned glbs;
    unsigned embedded;
    unsigned refused;
    unsigned differ;
    unsigned unreadable;
    unsigned links;
    unsigned long long pixels;
    unsigned long long bytes;
} Counts;

static bool ends_with(const char *name, const char *suffix) {
    const size_t length = strlen(name);
    const size_t suffix_length = strlen(suffix);
    if (length < suffix_length) {
        return false;
    }
    for (size_t index = 0u; index < suffix_length; ++index) {
        char c = name[length - suffix_length + index];
        c = (char)(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        if (c != suffix[index]) {
            return false;
        }
    }
    return true;
}

static unsigned char *read_whole(const char *path, size_t *size) {
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return NULL;
    }
    unsigned char *bytes = NULL;
    size_t used = 0u;
    size_t capacity = 0u;
    for (;;) {
        if (used == capacity) {
            capacity = capacity == 0u ? 65536u : capacity * 2u;
            unsigned char *grown = (unsigned char *)realloc(bytes, capacity);
            if (grown == NULL) {
                free(bytes);
                fclose(file);
                return NULL;
            }
            bytes = grown;
        }
        const size_t got = fread(bytes + used, 1u, capacity - used, file);
        used += got;
        if (got == 0u) {
            break;
        }
    }
    const bool failed = ferror(file) != 0;
    fclose(file);
    if (failed) {
        free(bytes);
        return NULL;
    }
    *size = used;
    return bytes;
}

/* 1: both decodes read it to the same bytes; 0: both refuse it; -1: they differ. */
static int compare_one(const unsigned char *encoded, size_t size, const char *what, unsigned long long *pixels) {
    if (size == 0u || size > 0x7fffffffu) {
        return 0;
    }
    int rw = 0;
    int rh = 0;
    int gw = 0;
    int gh = 0;
    unsigned char *renderer = btbh_stb_check_renderer(encoded, (int)size, &rw, &rh);
    unsigned char *generic = btbh_stb_check_generic(encoded, (int)size, &gw, &gh);
    int result = 0;
    if (renderer == NULL && generic == NULL) {
        result = 0;
    } else if (renderer == NULL || generic == NULL || rw != gw || rh != gh) {
        printf("DIFFERS %s: the renderer's decode %s %dx%d, stb's generic C %s %dx%d\n", what,
            renderer != NULL ? "read" : "refused", rw, rh, generic != NULL ? "read" : "refused", gw, gh);
        result = -1;
    } else {
        const size_t bytes = (size_t)rw * (size_t)rh * 4u;
        if (memcmp(renderer, generic, bytes) != 0) {
            size_t differing = 0u;
            int largest = 0;
            for (size_t index = 0u; index < bytes; ++index) {
                const int delta = abs((int)renderer[index] - (int)generic[index]);
                differing += delta != 0 ? 1u : 0u;
                largest = delta > largest ? delta : largest;
            }
            printf("DIFFERS %s %dx%d: %zu of %zu bytes, by up to %d\n", what, rw, rh, differing, bytes, largest);
            result = -1;
        } else {
            *pixels += (unsigned long long)rw * (unsigned long long)rh;
            result = 1;
        }
    }
    free(renderer);
    free(generic);
    return result;
}

static void check_glb(const char *path, Counts *counts) {
    size_t size = 0u;
    unsigned char *bytes = read_whole(path, &size);
    if (bytes == NULL) {
        printf("UNREADABLE %s\n", path);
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
            /* (A chunk whose length passes the file's end is read to the end: no offset wraps, on 32 bits either.) */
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
    free(bytes);
}

static void check_jpeg(const char *path, Counts *counts) {
    size_t size = 0u;
    unsigned char *bytes = read_whole(path, &size);
    if (bytes == NULL) {
        printf("UNREADABLE %s\n", path);
        counts->unreadable += 1u;
        return;
    }
    const int result = compare_one(bytes, size, path, &counts->pixels);
    if (result > 0) {
        counts->files += 1u;
        counts->bytes += size;
    } else if (result == 0) {
        printf("REFUSED by both %s\n", path);
        counts->refused += 1u;
    } else {
        counts->differ += 1u;
    }
    free(bytes);
}

static void check_entry(const char *folder, const char *name, Counts *counts);

static void walk(const char *folder, Counts *counts) {
#if defined(_WIN32)
    char pattern[PATH_CAPACITY];
    const int wrote = snprintf(pattern, sizeof(pattern), "%s\\*", folder);
    WIN32_FIND_DATAA entry;
    HANDLE find = wrote > 0 && (size_t)wrote < sizeof(pattern) ? FindFirstFileA(pattern, &entry) : INVALID_HANDLE_VALUE;
    if (find == INVALID_HANDLE_VALUE) {
        printf("UNREADABLE folder %s\n", folder);
        counts->unreadable += 1u;
        return;
    }
    do {
        if (strcmp(entry.cFileName, ".") != 0 && strcmp(entry.cFileName, "..") != 0) {
            check_entry(folder, entry.cFileName, counts);
        }
    } while (FindNextFileA(find, &entry));
    FindClose(find);
#else
    DIR *directory = opendir(folder);
    if (directory == NULL) {
        printf("UNREADABLE folder %s\n", folder);
        counts->unreadable += 1u;
        return;
    }
    for (struct dirent *entry = readdir(directory); entry != NULL; entry = readdir(directory)) {
        if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) {
            check_entry(folder, entry->d_name, counts);
        }
    }
    closedir(directory);
#endif
}

/* An entry: a folder walked, a JPEG or glb compared; a link (or a Windows junction) not followed, so a tree's links
   can't count its JPEGs twice or loop; one that can't be looked at, or whose path is too long, unreadable. */
static void check_entry(const char *folder, const char *name, Counts *counts) {
    char path[PATH_CAPACITY];
#if defined(_WIN32)
    const int wrote = snprintf(path, sizeof(path), "%s\\%s", folder, name);
#else
    const int wrote = snprintf(path, sizeof(path), "%s/%s", folder, name);
#endif
    if (wrote < 0 || (size_t)wrote >= sizeof(path)) {
        printf("UNREADABLE %s/%s: the path is longer than %u bytes\n", folder, name, (unsigned)PATH_CAPACITY);
        counts->unreadable += 1u;
        return;
    }
    bool directory = false;
    bool link = false;
#if defined(_WIN32)
    const DWORD attributes = GetFileAttributesA(path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        printf("UNREADABLE %s\n", path);
        counts->unreadable += 1u;
        return;
    }
    /* (A folder that is a reparse point is a junction or a link; a file that is one, a OneDrive placeholder or a
       deduplicated file, is read.) */
    directory = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0u;
    link = directory && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0u;
#else
    struct stat info;
    if (lstat(path, &info) != 0) {
        printf("UNREADABLE %s\n", path);
        counts->unreadable += 1u;
        return;
    }
    link = S_ISLNK(info.st_mode);
    directory = S_ISDIR(info.st_mode);
#endif
    if (link) {
        counts->links += 1u;
    } else if (directory) {
        walk(path, counts);
    } else if (ends_with(name, ".jpg") || ends_with(name, ".jpeg")) {
        check_jpeg(path, counts);
    } else if (ends_with(name, ".glb")) {
        check_glb(path, counts);
    }
}

/* A count option's value: a whole number. */
static bool parse_count(const char *text, unsigned *value) {
    if (text == NULL || text[0] == '\0') {
        return false;
    }
    unsigned long long parsed = 0u;
    for (const char *digit = text; *digit != '\0'; ++digit) {
        if (*digit < '0' || *digit > '9') {
            return false;
        }
        parsed = parsed * 10u + (unsigned long long)(*digit - '0');
        if (parsed > 0xFFFFFFFFull) {
            return false;
        }
    }
    *value = (unsigned)parsed;
    return true;
}

int main(int argc, char **argv) {
    Counts counts;
    memset(&counts, 0, sizeof(counts));
    unsigned folders = 0u;
    unsigned expect_files = 0u;
    unsigned expect_embedded = 0u;
    for (int index = 1; index < argc; ++index) {
        if (strcmp(argv[index], "--expect-files") == 0 || strcmp(argv[index], "--expect-embedded") == 0) {
            unsigned *value = strcmp(argv[index], "--expect-files") == 0 ? &expect_files : &expect_embedded;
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
    if (folders == 0u) {
        fprintf(stderr, "usage: %s [--expect-files N] [--expect-embedded M] <folder> [...]\n", argv[0]);
        return 2;
    }
    printf("folders (%u): %u JPEG files (%.1f MB) and %u JPEGs embedded in %u glb files compared (%.1f Mpx) with the "
           "renderer's decode (%s) against stb's generic C: %u differ; %u JPEG files refused by both, %u unreadable, %u "
           "links not followed\n", folders, counts.files, (double)counts.bytes / 1048576.0, counts.embedded,
        counts.glbs, (double)counts.pixels / 1000000.0, btbh_stb_check_renderer_simd(), counts.differ, counts.refused,
        counts.unreadable, counts.links);
    int result = counts.differ == 0u && counts.unreadable == 0u ? 0 : 1;
    if (counts.files + counts.embedded == 0u) {
        printf("nothing compared: no JPEG under the folders given\n");
        result = 1;
    }
    if (counts.files < expect_files || counts.embedded < expect_embedded) {
        printf("fewer JPEGs than expected: %u files (at least %u expected), %u embedded (at least %u expected)\n",
            counts.files, expect_files, counts.embedded, expect_embedded);
        result = 1;
    }
    if (result == 0) {
        printf("stb check passed\n");
    }
    return result;
}

#endif
