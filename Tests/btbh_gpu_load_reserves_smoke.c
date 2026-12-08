/* 0.41.0's load-screen reserves (for Be The Bullet Hell v2's kaiju picker: on an Adreno 650 a cold vkAllocateMemory
 * costs 15 to 30 ms per 64 MiB, so every allocation its first frames made moves to the load screen). Hidden windows, a
 * debug device; no scene, no shaders.
 * - The staging reserve (btbh_gpu_window_staging_reserve, _stats): refusals with nothing made (a NULL window or stats,
 *   bytes or the largest upload above BTBH_GPU_STAGING_RESERVE_MAX_BYTES, chunks past the caps); a reserve makes the
 *   chunks its size needs (2 x 32 MiB for 64 MiB with a 32 MiB upload), the same call again makes none, a smaller one
 *   is met by the bigger chunks; a budget of 0 trims every chunk but the reserved ones; uploads (a 16 MiB texture, then
 *   1 MiB) take ranges of the reserved chunks (no chunk made); reserve(0, 0) releases them to the budget's trim. At
 *   BTBH_GPU_LOG_LOADS=2 with SDL's per-thread counters (patches/sdl-vk-pipeline-cache.patch, memory counters version
 *   2) each chunk made has its line, purpose=staging_reserve.
 * - Named allocations: a render target over 64 MiB (4096x4160, 65 MiB) made outside a load call prints a
 *   BTBH_GPU_ALLOC line: origin=host, its site, allocs=1, request=image, size_class=large.
 * - Per-thread counts: a texture over 64 MiB made on another thread counts in that thread's load line
 *   (alloc_counts=thread) and in the device's counts, never in the main thread's: a load call open on the main thread
 *   meanwhile says allocs=0 alloc_counts=thread (until 0.40.0 the device's counts were diffed: it said 2).
 * - The font line: a font load is a load call of its own, call=font with the font's path (until 0.40.0 its atlas's
 *   line said call=texture origin=renderer path=-).
 * - btbh_gpu_window_scene_prewarm_frame_copies refuses a window with no scene (BTBH_GPU_INVALID_ARGUMENT).
 * Without the per-thread counters (an SDL unpatched, Metal) the parts that need them print n/a. With no device it is
 * skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_thread.h>

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMOKE_SKIP 77
#define MIB (1024ull * 1024ull)
#define BIG_WIDTH 4096u
#define BIG_HEIGHT 4160u

#if defined(__APPLE__)
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

static void expect(bool condition, const char *what) {
    printf("%-100s %s\n", what, condition ? "yes" : "NO");
    assert(condition);
}

static BTBHGPUWindow *open_window(BTBHGPUDevice *device) {
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH load reserves smoke",
        .width = 320,
        .height = 180,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUWindow *window = btbh_gpu_window_create(&descriptor, &report);
    assert(window != NULL);
    assert(btbh_gpu_window_claim(device, window, &report) == BTBH_GPU_OK);
    return window;
}

static BTBHGPUStagingStats stats_of(BTBHGPUWindow *window) {
    BTBHGPUStagingStats stats;
    memset(&stats, 0xab, sizeof(stats));
    assert(btbh_gpu_window_staging_stats(window, &stats) == BTBH_GPU_OK);
    for (uint32_t index = 0u; index < 8u; ++index) {
        assert(stats.reserved[index] == 0u);
    }
    assert(stats.reserved_chunks <= stats.chunks && stats.chunks <= 16u);
    assert(stats.reserved_bytes <= stats.pooled_bytes);
    assert(stats.largest_reserved_chunk_bytes <= stats.largest_chunk_bytes);
    assert(stats.reserved_chunks <= BTBH_GPU_STAGING_RESERVE_MAX_CHUNKS);
    assert(stats.reserved_bytes <= BTBH_GPU_STAGING_RESERVE_MAX_BYTES);
    return stats;
}

static uint8_t *pattern(uint32_t width, uint32_t height, uint32_t seed) {
    uint8_t *pixels = malloc((size_t)width * height * 4u);
    assert(pixels != NULL);
    for (size_t index = 0u; index < (size_t)width * height * 4u; ++index) {
        pixels[index] = (uint8_t)(index * 7u + seed * 31u);
    }
    return pixels;
}

static BTBHGPUTexture *make_texture(BTBHGPUWindow *window, uint32_t width, uint32_t height, uint32_t seed) {
    uint8_t *pixels = pattern(width, height, seed);
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8(window, pixels, width, height,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, &report);
    free(pixels);
    assert(texture != NULL);
    return texture;
}

/* ------------------------------------------------------------------------------------------------- the reserve */

static void check_staging_reserve(BTBHGPUDevice *device, bool counted) {
    puts("-- the staging reserve");
    BTBHGPUWindow *window = open_window(device);
    const BTBHGPUStagingStats start = stats_of(window);
    printf("the pool at the start: %u chunks, %llu bytes, budget %llu, %llu made\n", (unsigned)start.chunks,
        (unsigned long long)start.pooled_bytes, (unsigned long long)start.budget_bytes,
        (unsigned long long)start.chunks_made);

    /* Refusals: nothing made, SDL's error set. */
    BTBHGPUStagingStats stats;
    expect(btbh_gpu_window_staging_stats(NULL, &stats) == BTBH_GPU_INVALID_ARGUMENT &&
        btbh_gpu_window_staging_stats(window, NULL) == BTBH_GPU_INVALID_ARGUMENT,
        "stats: a NULL window or stats is refused");
    SDL_ClearError();
    expect(btbh_gpu_window_staging_reserve(NULL, 32u * MIB, 0u, NULL) == BTBH_GPU_INVALID_ARGUMENT &&
        SDL_GetError()[0] != '\0', "reserve: a NULL window is refused (SDL's error set)");
    SDL_ClearError();
    expect(btbh_gpu_window_staging_reserve(window, BTBH_GPU_STAGING_RESERVE_MAX_BYTES + 1u, 0u, NULL) ==
        BTBH_GPU_INVALID_ARGUMENT && SDL_GetError()[0] != '\0',
        "reserve: bytes above BTBH_GPU_STAGING_RESERVE_MAX_BYTES are refused (SDL's error set)");
    expect(btbh_gpu_window_staging_reserve(window, 4u * MIB, BTBH_GPU_STAGING_RESERVE_MAX_BYTES + 1u, NULL) ==
        BTBH_GPU_INVALID_ARGUMENT, "  and a largest upload above it");
    expect(btbh_gpu_window_staging_reserve(window, UINT64_MAX, 0u, NULL) == BTBH_GPU_INVALID_ARGUMENT,
        "  and a negative size cast to uint64_t");
    stats = stats_of(window);
    expect(stats.chunks_made == start.chunks_made && stats.reserved_chunks == 0u, "  with nothing made");

    /* 64 MiB for uploads of at most 32 MiB: two 32 MiB chunks. */
    char named[1024];
    char frame[1024];
    uint64_t named_before = 0u;
    uint64_t frame_lines = 0u;
    btbh_gpu_load_log_test_set_level(2u);
    btbh_gpu_alloc_test_lines(named, frame, sizeof(named), &named_before, &frame_lines);
    const uint64_t made_before = btbh_gpu_alloc_test_made_lines();
    assert(btbh_gpu_window_staging_reserve(window, 64u * MIB, 32u * MIB, &stats) == BTBH_GPU_OK);
    expect(stats.reserved_chunks == 2u && stats.reserved_bytes == 64u * MIB &&
        stats.largest_reserved_chunk_bytes == 32u * MIB && stats.chunks_made == start.chunks_made + 2u,
        "reserve(64 MiB, largest 32 MiB) makes two 32 MiB chunks, reserved");
    uint64_t named_after = 0u;
    btbh_gpu_alloc_test_lines(named, frame, sizeof(named), &named_after, &frame_lines);
    if (counted) {
        printf("  %s", named);
        expect(btbh_gpu_alloc_test_made_lines() == made_before + 2u && named_after == named_before + 2u &&
            strstr(named, " purpose=staging_reserve ") != NULL && strstr(named, " allocs=1 ") != NULL &&
            strstr(named, " size_class=dedicated ") != NULL && strstr(named, " request=buffer ") != NULL,
            "  at BTBH_GPU_LOG_LOADS=2 each has its line: purpose=staging_reserve, a dedicated allocation");
    } else {
        puts("  (no per-thread counters: no named lines)");
    }
    btbh_gpu_load_log_test_set_level(0u);
    assert(btbh_gpu_window_staging_reserve(window, 64u * MIB, 32u * MIB, &stats) == BTBH_GPU_OK);
    expect(stats.reserved_chunks == 2u && stats.chunks_made == start.chunks_made + 2u,
        "the same call again makes nothing (v2: at the load, again at each picker opening)");
    assert(btbh_gpu_window_staging_reserve(window, 16u * MIB, 0u, &stats) == BTBH_GPU_OK);
    expect(stats.reserved_chunks == 2u && stats.chunks_made == start.chunks_made + 2u,
        "a smaller reserve (16 MiB in 4 MiB chunks) is met by the bigger chunks");

    /* No budget: every chunk but the reserved ones goes; uploads still take the reserved chunks. (The GPU idle first:
       a trim drops only chunks nothing is lent from, and the open upload batch holds its ranges.) */
    assert(btbh_gpu_wait_for_idle(window->device->gpu));
    assert(btbh_gpu_device_set_upload_staging_budget(device, 0u) == BTBH_GPU_OK);
    stats = stats_of(window);
    expect(stats.chunks == 2u && stats.pooled_bytes == stats.reserved_bytes && stats.reserved_bytes == 64u * MIB,
        "a budget of 0 trims every chunk but the reserved ones");
    const uint64_t made = stats.chunks_made;
    /* (Since the 0.41.0 review: each upload's range is counted from a reserved chunk, and no upload fell back to a
       buffer of its own; no chunk made alone would hold for an upload with its own buffer too.) */
    BTBHGPUUploadStats uploads_before;
    btbh_gpu_upload_stats(&uploads_before);
    const uint64_t lends_before = btbh_gpu_staging_test_reserved_lends();
    BTBHGPUTexture *large = make_texture(window, 2048u, 2048u, 1u);
    const uint64_t lends_large = btbh_gpu_staging_test_reserved_lends();
    BTBHGPUTexture *small = make_texture(window, 512u, 512u, 2u);
    const uint64_t lends_small = btbh_gpu_staging_test_reserved_lends();
    BTBHGPUUploadStats uploads_after;
    btbh_gpu_upload_stats(&uploads_after);
    stats = stats_of(window);
    expect(stats.chunks_made == made && stats.chunks == 2u && lends_large > lends_before && lends_small > lends_large &&
        uploads_after.pool_fallbacks == uploads_before.pool_fallbacks,
        "  a 16 MiB texture and a 1 MiB one take ranges of the reserved chunks: no chunk made, no buffer of their own");
    btbh_gpu_texture_destroy(small);
    btbh_gpu_texture_destroy(large);
    assert(btbh_gpu_device_set_upload_staging_budget(device, (uint32_t)start.budget_bytes) == BTBH_GPU_OK);

    /* The caps: at most 8 reserved chunks and 512 MiB. */
    assert(btbh_gpu_wait_for_idle(window->device->gpu));
    assert(btbh_gpu_window_staging_reserve(window, 0u, 0u, &stats) == BTBH_GPU_OK);
    expect(stats.reserved_chunks == 0u && stats.reserved_bytes == 0u &&
        stats.pooled_bytes <= start.budget_bytes,
        "reserve(0, 0) releases the reserve: the chunks are trimmed to the budget");
    assert(btbh_gpu_window_staging_reserve(window, 16u * MIB, 4u * MIB, &stats) == BTBH_GPU_OK);
    assert(stats.reserved_chunks == 4u && stats.reserved_bytes == 16u * MIB);
    assert(btbh_gpu_window_staging_reserve(window, 32u * MIB, 8u * MIB, &stats) == BTBH_GPU_OK);
    expect(stats.reserved_chunks == 8u && stats.reserved_bytes == 48u * MIB,
        "4 x 4 MiB, then 4 x 8 MiB (smaller chunks don't count for a bigger size): 8 reserved chunks");
    const uint64_t made_at_cap = stats.chunks_made;
    SDL_ClearError();
    expect(btbh_gpu_window_staging_reserve(window, 64u * MIB, 16u * MIB, &stats) == BTBH_GPU_INVALID_ARGUMENT &&
        SDL_GetError()[0] != '\0', "4 more chunks of 16 MiB would pass BTBH_GPU_STAGING_RESERVE_MAX_CHUNKS: refused");
    expect(btbh_gpu_window_staging_reserve(window, BTBH_GPU_STAGING_RESERVE_MAX_BYTES, 0u, NULL) ==
        BTBH_GPU_INVALID_ARGUMENT, "  and 512 MiB more would pass BTBH_GPU_STAGING_RESERVE_MAX_BYTES too");
    stats = stats_of(window);
    expect(stats.chunks_made == made_at_cap && stats.reserved_chunks == 8u, "  with nothing made");
    assert(btbh_gpu_window_staging_reserve(window, 0u, 0u, &stats) == BTBH_GPU_OK);
    assert(stats.reserved_chunks == 0u && stats.pooled_bytes <= start.budget_bytes);
    btbh_gpu_window_destroy(window);
}

/* ------------------------------------------------------------------------------------------------- named lines */

static void check_named_render_target(BTBHGPUDevice *device) {
    puts("-- a named allocation");
    BTBHGPUWindow *window = open_window(device);
    btbh_gpu_load_log_test_set_level(2u);
    char named[1024];
    char frame[1024];
    uint64_t before = 0u;
    uint64_t after = 0u;
    uint64_t frame_lines = 0u;
    btbh_gpu_alloc_test_lines(named, frame, sizeof(named), &before, &frame_lines);
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *target = btbh_gpu_window_render_target_create(window, BIG_WIDTH, BIG_HEIGHT,
        BTBH_GPU_TEXTURE_FILTER_NEAREST, &report);
    assert(target != NULL);
    btbh_gpu_alloc_test_lines(named, frame, sizeof(named), &after, &frame_lines);
    printf("  %s", named);
    expect(after == before + 1u && strstr(named, "BTBH_GPU_ALLOC frame=") == named &&
        strstr(named, " origin=host ") != NULL && strstr(named, " site=window_texture_create_empty ") != NULL &&
        strstr(named, " allocs=1 ") != NULL && strstr(named, " request=image ") != NULL &&
        strstr(named, " size_class=large ") != NULL && strstr(named, ",color_target") != NULL,
        "a 65 MiB render target made outside a load call has its line: host's, an image, large, allocs=1");
    btbh_gpu_texture_destroy(target);
    btbh_gpu_load_log_test_set_level(0u);
    btbh_gpu_window_destroy(window);
}

/* ------------------------------------------------------------------------------------------------- per thread */

typedef struct OtherThread {
    BTBHGPUWindow *window;
    char line[4096];
} OtherThread;

static int SDLCALL other_thread_main(void *data) {
    OtherThread *other = data;
    uint8_t *pixels = calloc((size_t)BIG_WIDTH * BIG_HEIGHT, 4u);
    assert(pixels != NULL);
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8(other->window, pixels, BIG_WIDTH, BIG_HEIGHT,
        BTBH_GPU_TEXTURE_FILTER_NEAREST, BTBH_GPU_TEXTURE_WRAP_CLAMP, &report);
    btbh_gpu_load_test_last_line(other->line, sizeof(other->line));
    free(pixels);
    btbh_gpu_texture_destroy(texture);
    return texture != NULL ? 0 : 1;
}

static void check_per_thread(BTBHGPUDevice *device) {
    puts("-- per-thread counts");
    BTBHGPUWindow *window = open_window(device);
    btbh_gpu_load_log_test_set_level(2u);
    BTBHGPUMemoryCounts main_before;
    BTBHGPUMemoryCounts device_before;
    assert(btbh_gpu_memory_thread_counts(&main_before));
    assert(btbh_gpu_memory_device_counts(window->device->gpu, &device_before));
    /* A load call open on this thread while the other thread makes a 65 MiB texture. */
    BTBHGPULoadScope scope;
    btbh_gpu_load_scope_begin(&scope, BTBH_GPU_LOAD_CALL_TEXTURE, "main-thread-scope");
    btbh_gpu_load_scope_window(&scope, window);
    OtherThread other;
    memset(&other, 0, sizeof(other));
    other.window = window;
    SDL_Thread *thread = SDL_CreateThread(other_thread_main, "btbh-smoke-other", &other);
    assert(thread != NULL);
    int status = -1;
    SDL_WaitThread(thread, &status);
    assert(status == 0);
    btbh_gpu_load_scope_end(&scope, true);
    char line[4096];
    btbh_gpu_load_test_last_line(line, sizeof(line));
    BTBHGPUMemoryCounts main_after;
    BTBHGPUMemoryCounts device_after;
    assert(btbh_gpu_memory_thread_counts(&main_after));
    assert(btbh_gpu_memory_device_counts(window->device->gpu, &device_after));
    printf("  other thread: %s", other.line);
    printf("  this thread:  %s", line);
    expect(strstr(other.line, "call=texture ok ") != NULL && strstr(other.line, " allocs=0 ") == NULL &&
        strstr(other.line, " alloc_counts=thread ") != NULL,
        "the other thread's texture counts its allocations in its own line (alloc_counts=thread)");
    expect(device_after.allocations >= device_before.allocations + 1u &&
        device_after.allocated_bytes - device_before.allocated_bytes >= (uint64_t)BIG_WIDTH * BIG_HEIGHT * 4u,
        "  and in the device's counts (its staging's 65 MiB at least)");
    expect(main_after.allocations == main_before.allocations && main_after.binds == main_before.binds &&
        main_after.allocated_bytes == main_before.allocated_bytes,
        "  never in this thread's");
    expect(strstr(line, "path=main-thread-scope ") != NULL && strstr(line, " allocs=0 ") != NULL &&
        strstr(line, " alloc_counts=thread ") != NULL,
        "a load call open on this thread meanwhile says allocs=0 alloc_counts=thread");
    btbh_gpu_load_log_test_set_level(0u);
    btbh_gpu_window_destroy(window);
}

/* ------------------------------------------------------------------------------------------------- fonts, copies */

static void check_font_line(BTBHGPUDevice *device) {
    puts("-- the font line");
    BTBHGPUWindow *window = open_window(device);
    btbh_gpu_load_log_test_set_level(2u);
    char path[1100];
    (void)snprintf(path, sizeof(path), "%s/%s", BTBH_GPU_SMOKE_FIXTURE_DIR, "TitilliumWeb-SemiBold.ttf");
    BTBHGPULoadScope before;
    BTBHGPULoadScope after;
    uint32_t calls_before = 0u;
    uint32_t calls_after = 0u;
    btbh_gpu_load_times_totals(&before, &calls_before, NULL, NULL);
    uint32_t glyphs[95];
    for (uint32_t index = 0u; index < 95u; ++index) {
        glyphs[index] = 32u + index;  /* printable ASCII */
    }
    BTBHGPUFontReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUFont *font = btbh_gpu_window_font_load(window, path, 16u, glyphs, 95u, &report);
    if (font == NULL) {
        fprintf(stderr, "font: %s\n", report.message);
    }
    assert(font != NULL);
    char line[4096];
    btbh_gpu_load_test_last_line(line, sizeof(line));
    btbh_gpu_load_times_totals(&after, &calls_after, NULL, NULL);
    char expected[1200];
    (void)snprintf(expected, sizeof(expected), "call=font ok path=%s ", path);
    expect(strstr(line, expected) != NULL, "a font load's line says call=font with the font's path");
    /* (This held in 0.40.0 too, when the atlas's texture was the call: it guards against counting the font twice. The
       call=font line above is what tells the versions apart.) */
    expect(calls_after == calls_before + 1u, "  one load call: its atlas counts inside it");
    btbh_gpu_font_destroy(font);
    btbh_gpu_load_log_test_set_level(0u);
    btbh_gpu_window_destroy(window);
}

static void check_copies_refusal(BTBHGPUDevice *device) {
    puts("-- frame copies");
    BTBHGPUWindow *window = open_window(device);
    BTBHGPUSceneFrameCopiesDesc desc;
    memset(&desc, 0, sizeof(desc));
    desc.frames_in_flight = 2u;
    uint32_t copied = 7u;
    expect(btbh_gpu_window_scene_prewarm_frame_copies(window, &desc, &copied) == BTBH_GPU_INVALID_ARGUMENT,
        "btbh_gpu_window_scene_prewarm_frame_copies on a window with no scene is refused");
    btbh_gpu_window_destroy(window);
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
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
    BTBHGPUMemoryCounts counts;
    const bool counted = btbh_gpu_memory_thread_counts(&counts);
    printf("SDL's per-thread memory counters (patches/sdl-vk-pipeline-cache.patch, version 2): %s\n",
        counted ? "available" : "n/a");
    check_staging_reserve(device, counted);
    if (counted) {
        check_named_render_target(device);
        check_per_thread(device);
    } else {
        puts("-- a named allocation, per-thread counts: n/a (no per-thread counters)");
    }
    check_font_line(device);
    check_copies_refusal(device);
    btbh_gpu_device_destroy(device);
    puts("btbh_gpu_load_reserves_smoke: passed");
    return 0;
}
