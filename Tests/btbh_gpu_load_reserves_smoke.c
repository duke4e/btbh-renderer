/* 0.41.0's load-screen reserves (for Be The Bullet Hell v2's kaiju picker: on an Adreno 650 a cold vkAllocateMemory
 * costs 15 to 30 ms per 64 MiB, so every allocation its first frames made moves to the load screen), and 0.42.0's
 * staging trim (v2 gives the pool's idle growth back at a load screen's end). Hidden windows, a debug device, upload
 * batching on (whatever the environment says: the trim's chunk layout needs it); no scene, no shaders. The trim's
 * check shows a window, unfocused: SDL's Vulkan gives a hidden window no swapchain image, so only a shown one presents.
 * When it presents nothing (minimized, a session without a display), the presented-frame checks print n/a.
 * - The staging reserve (btbh_gpu_window_staging_reserve, _stats): refusals with nothing made (a NULL window or stats,
 *   bytes or the largest upload above BTBH_GPU_STAGING_RESERVE_MAX_BYTES, chunks past the caps); a reserve makes the
 *   chunks its size needs (2 x 32 MiB for 64 MiB with a 32 MiB upload), the same call again makes none, a smaller one
 *   is met by the bigger chunks; a budget of 0 trims every chunk but the reserved ones; uploads (a 16 MiB texture, then
 *   1 MiB) take ranges of the reserved chunks (no chunk made); reserve(0, 0) releases them to the budget's trim. At
 *   BTBH_GPU_LOG_LOADS=2 with SDL's per-thread counters (patches/sdl-vk-pipeline-cache.patch, memory counters version
 *   2) each chunk made has its line, purpose=staging_reserve.
 * - The staging trim (0.42.0, btbh_gpu_window_staging_trim): refusals with nothing dropped and the report untouched (a
 *   NULL window, one not claimed, a device NULL or shut down, another device holding the pool); a pool grown by uploads
 *   (16, 8, 6 and 5 MiB textures in the upload batch: chunks of 16, 8, 8 and 8 MiB) with 4 reserved 4 MiB chunks:
 *   keep_bytes at or above the unreserved bytes drops nothing; with a range lent (acquired, not submitted) keep 0 drops
 *   every other unreserved chunk, counts the lent one in lent_chunks_kept and bytes_above_keep, and drops it once it is
 *   handed back; a cap smaller than a chunk drops one chunk a call, largest first, until bytes_above_keep is 0; a 16
 *   MiB cap drops 16 MiB, then 8 + 8, then 8. Every report agrees with _stats before and after, never drops a reserved
 *   chunk or changes the budget. dropped_unpresented_bytes rises by each drop, stays through a frame of a hidden window
 *   (it presents nothing) and through the shown window's first presented frame, and is 0 after its second.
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
#include <stddef.h>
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

/* A window claimed by `device` (NULL: not claimed); shown when `hidden` is false (a frame presents only there). */
static BTBHGPUWindow *open_window_as(BTBHGPUDevice *device, bool hidden) {
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH load reserves smoke",
        .width = 320,
        .height = 180,
        .hidden = hidden ? 1 : 0,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUWindow *window = btbh_gpu_window_create(&descriptor, &report);
    assert(window != NULL);
    if (device != NULL) {
        assert(btbh_gpu_window_claim(device, window, &report) == BTBH_GPU_OK);
    }
    return window;
}

static BTBHGPUWindow *open_window(BTBHGPUDevice *device) {
    return open_window_as(device, true);
}

static BTBHGPUStagingStats stats_of(BTBHGPUWindow *window) {
    BTBHGPUStagingStats stats;
    memset(&stats, 0xab, sizeof(stats));
    assert(btbh_gpu_window_staging_stats(window, &stats) == BTBH_GPU_OK);
    for (uint32_t index = 0u; index < 6u; ++index) {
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

/* ------------------------------------------------------------------------------------------------- the trim */

/* A trim that works, its report checked against _stats before and after. */
static BTBHGPUStagingTrimReport trim_of(BTBHGPUWindow *window, uint64_t keep_bytes, uint64_t max_drop_bytes) {
    const BTBHGPUStagingStats before = stats_of(window);
    BTBHGPUStagingTrimReport report;
    memset(&report, 0xab, sizeof(report));
    assert(btbh_gpu_window_staging_trim(window, keep_bytes, max_drop_bytes, &report) == BTBH_GPU_OK);
    const BTBHGPUStagingStats after = stats_of(window);
    assert(memcmp(&report.before, &before, sizeof(before)) == 0 && memcmp(&report.after, &after, sizeof(after)) == 0);
    for (uint32_t index = 0u; index < 8u; ++index) {
        assert(report.reserved[index] == 0u);
    }
    assert(report.dropped_chunks == after.chunks_dropped - before.chunks_dropped &&
        report.dropped_chunks == before.chunks - after.chunks &&
        report.dropped_bytes == before.pooled_bytes - after.pooled_bytes);
    /* No reserved chunk dropped, the budget unchanged, nothing made; every drop counted as unpresented. */
    assert(after.reserved_chunks == before.reserved_chunks && after.reserved_bytes == before.reserved_bytes &&
        after.budget_bytes == before.budget_bytes && after.chunks_made == before.chunks_made);
    assert(after.dropped_unpresented_bytes == before.dropped_unpresented_bytes + report.dropped_bytes);
    const uint64_t unreserved = after.pooled_bytes - after.reserved_bytes;
    assert(report.bytes_above_keep == (unreserved > keep_bytes ? unreserved - keep_bytes : 0u));
    assert(report.bytes_above_keep != 0u || report.lent_chunks_kept == 0u);
    /* A cap: at most max_drop_bytes, or a single chunk. */
    assert(max_drop_bytes == 0u || report.dropped_bytes <= max_drop_bytes || report.dropped_chunks == 1u);
    return report;
}

/* Grows the pool with uploads: textures of 16, 8, 6 and 5 MiB, made in the upload batch (which holds each range lent
   until it is submitted, so each takes a chunk of its own: 16, 8, 8 and 8 MiB; none fits a 4 MiB reserved chunk; 35
   MiB lent, under the batch's cap of half the 128 MiB budget), then the GPU idle. */
static void grow_pool(BTBHGPUWindow *window) {
    static const uint32_t sizes[4][2] = { { 2048u, 2048u }, { 2048u, 1024u }, { 1536u, 1024u }, { 1280u, 1024u } };
    BTBHGPUTexture *textures[4];
    for (uint32_t index = 0u; index < 4u; ++index) {
        textures[index] = make_texture(window, sizes[index][0], sizes[index][1], 11u + index);
    }
    assert(btbh_gpu_wait_for_idle(window->device->gpu));
    for (uint32_t index = 0u; index < 4u; ++index) {
        btbh_gpu_texture_destroy(textures[index]);
    }
}

/* A frame cleared and presented (a hidden window's presents nothing). True when it presented: a swapchain image
   acquired and the frame submitted (the core's count of submissions since a presented frame is then back at 0). */
static bool present(BTBHGPUWindow *window) {
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_present_clear(window, 18u, 52u, 86u, 255u, &report) == BTBH_GPU_OK);
    return btbh_gpu_unpresented_submit_count() == 0u;
}

/* False once a frame of the shown window presented nothing: the presented-frame checks print n/a from then on. */
static bool shown_presents = true;

static void present_shown(BTBHGPUWindow *window) {
    if (!present(window) && shown_presents) {
        shown_presents = false;
        puts("  the shown window presented nothing (minimized, no swapchain image): the presented-frame checks are "
            "n/a");
    }
}

/* dropped_unpresented_bytes after `dropped` bytes of drops since the last presented frame: the same through a hidden
   window's frame and the first presented one, 0 after the second. (A hidden window's frame that presented, should a
   platform give it an image, counts as one.) */
static void check_presented(BTBHGPUWindow *shown, BTBHGPUWindow *hidden, uint64_t dropped, const char *what) {
    const uint64_t before = stats_of(shown).dropped_unpresented_bytes;
    const bool hidden_presented = present(hidden);
    const uint64_t after_hidden = stats_of(shown).dropped_unpresented_bytes;
    present_shown(shown);
    const uint64_t after_first = stats_of(shown).dropped_unpresented_bytes;
    present_shown(shown);
    const uint64_t after_second = stats_of(shown).dropped_unpresented_bytes;
    printf("  dropped_unpresented_bytes %llu, after a hidden window's frame %llu (%s), after a presented frame %llu, "
        "after a second %llu\n", (unsigned long long)before, (unsigned long long)after_hidden,
        hidden_presented ? "it presented" : "it presented nothing", (unsigned long long)after_first,
        (unsigned long long)after_second);
    if (!shown_presents) {
        printf("%-100s n/a\n", what);
        return;
    }
    expect(before == dropped && after_hidden == dropped && after_first == (hidden_presented ? 0u : dropped) &&
        after_second == 0u, what);
}

/* A trim refused: BTBH_GPU_INVALID_ARGUMENT, SDL's error set (holding `error` when not NULL), the report untouched. */
static bool trim_refused(BTBHGPUWindow *window, const char *error) {
    BTBHGPUStagingTrimReport report;
    BTBHGPUStagingTrimReport untouched;
    memset(&untouched, 0xab, sizeof(untouched));
    memcpy(&report, &untouched, sizeof(report));
    SDL_ClearError();
    return btbh_gpu_window_staging_trim(window, 0u, 0u, &report) == BTBH_GPU_INVALID_ARGUMENT &&
        SDL_GetError()[0] != '\0' && (error == NULL || strstr(SDL_GetError(), error) != NULL) &&
        memcmp(&report, &untouched, sizeof(report)) == 0;
}

static void check_staging_trim(BTBHGPUDevice *device) {
    puts("-- the staging trim");
    BTBHGPUWindow *window = open_window_as(device, false);
    BTBHGPUWindow *hidden = open_window(device);
    const BTBHGPUStagingStats start = stats_of(window);
    expect(BTBH_GPU_HAS_STAGING_TRIM == 1 && sizeof(BTBHGPUStagingStats) == 96u &&
        offsetof(BTBHGPUStagingStats, dropped_unpresented_bytes) == 64u && sizeof(BTBHGPUStagingTrimReport) == 248u,
        "BTBH_GPU_HAS_STAGING_TRIM; the stats keep their 96 bytes, the new field at 64; the report 248 bytes");

    /* Refusals: SDL's error set, nothing dropped, the report untouched. (Stand-ins of the window and its device, so
       the real ones are left as they are.) */
    expect(trim_refused(NULL, NULL), "trim: a NULL window is refused (SDL's error set, the report untouched)");
    BTBHGPUWindow *unclaimed = open_window_as(NULL, true);
    expect(trim_refused(unclaimed, NULL), "  and a window not claimed");
    btbh_gpu_window_destroy(unclaimed);
    BTBHGPUWindow *stand_in = malloc(sizeof(*stand_in));
    assert(stand_in != NULL);
    memcpy(stand_in, window, sizeof(*stand_in));
    BTBHGPUDevice stand_in_device = *window->device;
    stand_in->device = NULL;
    expect(trim_refused(stand_in, NULL), "  and a window whose device is NULL");
    stand_in->device = &stand_in_device;
    stand_in_device.shutdown = true;
    expect(trim_refused(stand_in, NULL), "  and one whose device is shut down");
    static int other_gpu;
    stand_in_device.shutdown = false;
    stand_in_device.gpu = (SDL_GPUDevice *)(void *)&other_gpu;
    expect(trim_refused(stand_in, "another device"), "  and one whose device isn't the pool's (another device has it)");
    free(stand_in);
    const BTBHGPUStagingStats refused = stats_of(window);
    expect(refused.chunks_dropped == start.chunks_dropped && refused.pooled_bytes == start.pooled_bytes,
        "  with nothing dropped");

    /* A pool of uploads' chunks (a 128 MiB budget) and 4 reserved 4 MiB chunks. */
    assert(btbh_gpu_wait_for_idle(window->device->gpu));
    assert(btbh_gpu_window_staging_reserve(window, 0u, 0u, NULL) == BTBH_GPU_OK);
    assert(btbh_gpu_device_set_upload_staging_budget(device, 0u) == BTBH_GPU_OK);
    assert(stats_of(window).chunks == 0u);
    assert(btbh_gpu_device_set_upload_staging_budget(device, (uint32_t)(128u * MIB)) == BTBH_GPU_OK);
    grow_pool(window);
    BTBHGPUStagingStats stats;
    assert(btbh_gpu_window_staging_reserve(window, 16u * MIB, 4u * MIB, &stats) == BTBH_GPU_OK);
    const uint32_t grown = stats.chunks - stats.reserved_chunks;
    const uint64_t unreserved = stats.pooled_bytes - stats.reserved_bytes;
    printf("the pool: %u chunks, %llu bytes; %u reserved (%llu bytes), the uploads' %u (%llu bytes, largest %llu)\n",
        (unsigned)stats.chunks, (unsigned long long)stats.pooled_bytes, (unsigned)stats.reserved_chunks,
        (unsigned long long)stats.reserved_bytes, (unsigned)grown, (unsigned long long)unreserved,
        (unsigned long long)stats.largest_chunk_bytes);
    expect(stats.reserved_chunks == 4u && stats.reserved_bytes == 16u * MIB && grown == 4u && unreserved == 40u * MIB &&
        stats.largest_chunk_bytes == 16u * MIB,
        "uploads grew the pool (16, 8, 6 and 5 MiB textures: chunks of 16, 8, 8, 8 MiB), then 4 x 4 MiB reserved");
    /* Every drop so far freed: presented frames until dropped_unpresented_bytes is 0 (the setup's drops, by the
       budget's trim without the fences polled first, count until a frame after the pool saw the GPU done: 3 frames). */
    uint32_t frames = 0u;
    while (stats_of(window).dropped_unpresented_bytes != 0u && frames < 4u && shown_presents) {
        present_shown(window);
        frames += 1u;
    }
    if (shown_presents) {
        expect(stats_of(window).dropped_unpresented_bytes == 0u && frames <= 3u,
            "dropped_unpresented_bytes: the earlier drops freed after at most 3 presented frames");
    } else {
        printf("%-100s n/a\n", "dropped_unpresented_bytes: the earlier drops freed after at most 3 presented frames");
    }

    /* keep_bytes at or above the unreserved bytes: nothing to drop. */
    BTBHGPUStagingTrimReport trimmed = trim_of(window, unreserved + MIB, 0u);
    expect(trimmed.dropped_chunks == 0u && trimmed.dropped_bytes == 0u && trimmed.bytes_above_keep == 0u &&
        memcmp(&trimmed.before, &trimmed.after, sizeof(trimmed.before)) == 0,
        "keep_bytes above the unreserved bytes drops nothing");
    trimmed = trim_of(window, unreserved, 0u);
    expect(trimmed.dropped_chunks == 0u && trimmed.bytes_above_keep == 0u, "  nor keep_bytes at them");

    /* A range lent (acquired, not yet submitted: as an upload batch's before its flush), 6 MiB: from an 8 MiB chunk of
       the uploads' (a reserved one doesn't hold it). keep 0 drops every other unreserved chunk. */
    const uint64_t reserved_lends = btbh_gpu_staging_test_reserved_lends();
    uint32_t offset = 0u;
    SDL_GPUTransferBuffer *lent = btbh_gpu_staging_acquire(window->device->gpu, (uint32_t)(6u * MIB), &offset);
    assert(lent != NULL);
    expect(btbh_gpu_staging_test_reserved_lends() == reserved_lends && stats_of(window).chunks == stats.chunks,
        "a 6 MiB range lent from one of the uploads' chunks (no chunk made)");
    trimmed = trim_of(window, 0u, 0u);
    printf("  keep 0: %u chunks dropped (%llu bytes), %u lent kept, %llu bytes above keep\n",
        (unsigned)trimmed.dropped_chunks, (unsigned long long)trimmed.dropped_bytes,
        (unsigned)trimmed.lent_chunks_kept, (unsigned long long)trimmed.bytes_above_keep);
    expect(trimmed.dropped_chunks == grown - 1u && trimmed.dropped_bytes == 32u * MIB &&
        trimmed.lent_chunks_kept == 1u && trimmed.bytes_above_keep == 8u * MIB &&
        trimmed.after.chunks == stats.reserved_chunks + 1u && trimmed.after.reserved_chunks == 4u,
        "keep 0, no cap: every unreserved chunk dropped but the lent one (lent_chunks_kept 1, its 8 MiB above keep)");
    uint64_t dropped = trimmed.dropped_bytes;
    btbh_gpu_staging_abandon(window->device->gpu, lent);
    trimmed = trim_of(window, 0u, 0u);
    expect(trimmed.dropped_chunks == 1u && trimmed.lent_chunks_kept == 0u && trimmed.bytes_above_keep == 0u &&
        trimmed.after.chunks == stats.reserved_chunks && trimmed.after.pooled_bytes == stats.reserved_bytes,
        "  handed back, it goes: only the reserved chunks are left");
    dropped += trimmed.dropped_bytes;
    expect(dropped == unreserved, "  the drops add up to the uploads' chunks");
    check_presented(window, hidden, dropped,
        "dropped_unpresented_bytes: every drop's bytes, through a hidden window's frame and one presented frame; "
        "0 after the second");

    /* A cap smaller than a chunk: one chunk a call, largest first, until bytes_above_keep is 0. */
    grow_pool(window);
    stats = stats_of(window);
    const uint32_t regrown = stats.chunks - stats.reserved_chunks;
    uint32_t calls = 0u;
    uint64_t last = UINT64_MAX;
    bool one_each = true;
    dropped = 0u;
    do {
        trimmed = trim_of(window, 0u, MIB);
        calls += 1u;
        one_each = one_each && trimmed.dropped_chunks == 1u && trimmed.dropped_bytes <= last;
        last = trimmed.dropped_bytes;
        dropped += trimmed.dropped_bytes;
        assert(calls <= 16u);
    } while (trimmed.bytes_above_keep > 0u);
    printf("  a 1 MiB cap: %u chunks of the uploads' (%llu bytes) in %u calls\n", (unsigned)regrown,
        (unsigned long long)dropped, (unsigned)calls);
    expect(regrown == 4u && one_each && calls == regrown && dropped == 40u * MIB &&
        trimmed.after.chunks == stats.reserved_chunks,
        "a cap smaller than a chunk drops one chunk a call, largest first, until bytes_above_keep is 0");
    trimmed = trim_of(window, 0u, MIB);
    expect(trimmed.dropped_chunks == 0u && trimmed.bytes_above_keep == 0u, "  then nothing (BTBH_GPU_OK)");
    check_presented(window, hidden, dropped, "  and its drops are freed after two presented frames");

    /* A 16 MiB cap: the 16 MiB chunk, then 8 + 8 MiB (they fit), then 8 MiB. */
    grow_pool(window);
    stats = stats_of(window);
    calls = 0u;
    uint32_t chunks_by_call[16] = { 0u };
    uint64_t bytes_by_call[16] = { 0u };
    do {
        assert(calls < 16u);
        trimmed = trim_of(window, 0u, 16u * MIB);
        chunks_by_call[calls] = trimmed.dropped_chunks;
        bytes_by_call[calls] = trimmed.dropped_bytes;
        calls += 1u;
    } while (trimmed.bytes_above_keep > 0u);
    printf("  a 16 MiB cap: %u chunks in %u calls\n", (unsigned)(stats.chunks - stats.reserved_chunks),
        (unsigned)calls);
    expect(calls == 3u && chunks_by_call[0] == 1u && bytes_by_call[0] == 16u * MIB && chunks_by_call[1] == 2u &&
        bytes_by_call[1] == 16u * MIB && chunks_by_call[2] == 1u && bytes_by_call[2] == 8u * MIB &&
        trimmed.after.chunks == stats.reserved_chunks,
        "a 16 MiB cap drops 16 MiB, then 8 + 8 MiB, then 8 MiB: never past the cap but a single chunk");

    /* The pool as it was: the reserve released, the budget back. */
    assert(btbh_gpu_wait_for_idle(window->device->gpu));
    assert(btbh_gpu_window_staging_reserve(window, 0u, 0u, NULL) == BTBH_GPU_OK);
    assert(btbh_gpu_device_set_upload_staging_budget(device, (uint32_t)start.budget_bytes) == BTBH_GPU_OK);
    btbh_gpu_window_destroy(hidden);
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
    /* (The 0.42.0 review) The trim's chunk layout needs the upload batch, which holds each texture's range lent until
       it is submitted: on, whatever the environment says (BTBH_GPU_UPLOAD_BATCH=0 turns it off; read when the device is
       made). */
    (void)SDL_setenv_unsafe("BTBH_GPU_UPLOAD_BATCH", "1", 1);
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
    check_staging_trim(device);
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
