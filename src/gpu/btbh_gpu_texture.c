#include "btbh_gpu_internal.h"
#include "btbh_gpu_height_lift.h"

#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STBI_NO_STDIO
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
/* (Since 0.27.0: stb_image's NEON JPEG paths on arm64 (Android arm64-v8a, Apple Silicon, iOS), which stb enables only
   when asked, as it does SSE2 on x86 by itself. stb documents both as giving the generic C path's bytes (its IDCT and
   its reduced-precision colour conversion are made to match); btbh_gpu_stb_decode_test checks a JPEG's pixels against
   a hash made on x86 with SSE2. Round 11: without it the phone decoded JPEGs at about half the desktop's relative
   speed.) */
#if defined(__aarch64__) || defined(_M_ARM64)
#define STBI_NEON
#endif
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include "stb_image.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static void btbh_gpu_texture_unlink(BTBHGPUTexture *texture) {
    BTBHGPUWindow *owner = texture->owner;
    if (owner == NULL) {
        return;
    }
    if (texture->previous != NULL) {
        texture->previous->next = texture->next;
    } else if (owner->texture_head == texture) {
        owner->texture_head = texture->next;
    }
    if (texture->next != NULL) {
        texture->next->previous = texture->previous;
    }
    texture->owner = NULL;
    texture->previous = NULL;
    texture->next = NULL;
}

static void btbh_gpu_texture_debug_forget(BTBHGPUTexture *texture);

static void btbh_gpu_texture_release_handles(
    BTBHGPUTexture *texture,
    SDL_GPUDevice *device
) {
    /* (Since 0.40.0: its read-back's wait and its kept level 0, the mips' debug switches.) */
    btbh_gpu_texture_debug_forget(texture);
    if (device != NULL) {
        if (texture->sampler != NULL) {
            SDL_ReleaseGPUSampler(device, texture->sampler);
        }
        if (texture->texture != NULL) {
            SDL_ReleaseGPUTexture(device, texture->texture);
        }
    }
    texture->sampler = NULL;
    texture->texture = NULL;
}

static void btbh_gpu_texture_error(
    BTBHGPUTextureReport *report,
    const char *message
) {
    report->result = BTBH_GPU_DEVICE_FAILURE;
    (void) snprintf(
        report->message,
        sizeof(report->message),
        "%s",
        message != NULL ? message : ""
    );
}

/* ---- The load log (since 0.27.0, BTBH_GPU_LOG_LOADS; btbh_gpu_internal.h) ---- */

#if defined(_MSC_VER)
#define BTBH_GPU_LOAD_THREAD_LOCAL __declspec(thread)
#else
#define BTBH_GPU_LOAD_THREAD_LOCAL _Thread_local
#endif
#define BTBH_GPU_LOAD_GROUPS 16u
#define BTBH_GPU_LOAD_SOURCES_MAX 4096u

/* The thread's outermost timed load call (a nested call sees it and counts in it). Only touched while the log is on. */
static BTBH_GPU_LOAD_THREAD_LOCAL BTBHGPULoadScope *btbh_gpu_load_scope_of_thread;
/* (Since 0.40.0's review) Above 0 inside btbh_gpu_renderer_texture_create_rgba8 and the others on this thread: a call
   timed then is the renderer's own (origin=renderer). */
static BTBH_GPU_LOAD_THREAD_LOCAL uint32_t btbh_gpu_load_renderer_depth;

typedef struct BTBHGPULoadGroup {
    char name[48];
    uint32_t calls;
    uint64_t ns;
    uint64_t read_ns;
    uint64_t decode_ns;
} BTBHGPULoadGroup;

/* The sums since the last report, and since the process started (the smoke's). */
typedef struct BTBHGPULoadSums {
    BTBHGPULoadScope steps;
    uint32_t calls[BTBH_GPU_LOAD_CALL_COUNT];
    uint32_t failed;
    uint64_t wall_ns;
    BTBHGPULoadGroup groups[BTBH_GPU_LOAD_GROUPS];
    uint32_t group_count;
} BTBHGPULoadSums;

typedef struct BTBHGPULoadSource {
    char *path;
    uint32_t decodes;
} BTBHGPULoadSource;

static SDL_SpinLock btbh_gpu_load_lock;
static BTBHGPULoadSums btbh_gpu_load_pending;
static BTBHGPULoadSums btbh_gpu_load_all;
static SDL_AtomicInt btbh_gpu_load_pending_calls;
/* (Since 0.37.0) The models' prepares (BTBH_GPU_LOAD_CALL_MODEL_PREPARE, any thread), kept apart from the sums above:
   since the last report, and since the process started. */
static BTBHGPULoadSums btbh_gpu_load_prepared_pending;
static BTBHGPULoadSums btbh_gpu_load_prepared_all;
static BTBHGPULoadSource *btbh_gpu_load_sources;
static uint32_t btbh_gpu_load_source_count;
static uint32_t btbh_gpu_load_source_capacity;
static uint32_t btbh_gpu_load_source_decodes;
/* BTBH_GPU_LOG_LOADS, read once (as BTBH_GPU_LOG_UPLOADS): 0 not read yet, else the level + 1. */
static SDL_AtomicInt btbh_gpu_load_log_setting;

/* (Since 0.41.0, BTBH_GPU_LOG_LOADS=2) The named allocations' and the frame catch-all's state (below, after the
   counters). The watches and timed load calls open now, on any thread, that count their own thread's allocations:
   while one is, the catch-all waits (its sums would miss what that one hasn't added yet). And how many have opened
   (since the 0.41.0 review): one that opens and closes on another thread between the catch-all's reads of the device's
   counts and of the sums leaves the open count as it was, so the catch-all also waits when this one moved. */
static SDL_AtomicInt btbh_gpu_alloc_open_watches;
static SDL_AtomicInt btbh_gpu_alloc_watch_starts;
static void btbh_gpu_alloc_attribute(uint64_t allocations, uint64_t allocated_bytes, uint64_t allocate_ns,
    uint64_t frees, uint64_t freed_bytes);

/* (Since 0.40.0, RFC 0034) What patches/sdl-vk-pipeline-cache.patch publishes (memory counters version 1): SDL adds to
   it under its allocator lock; it is read here without the lock (aligned 64-bit counters that only grow: one load each
   on the 64-bit targets the renderer builds for; a 32-bit ARM build could read a torn value). Since 0.41.0 version 2
   appends read_thread_counters: the calling thread's own counts (BTBHGPUSDLThreadMemoryCounters), every device's,
   which only that thread writes. */
#define BTBH_GPU_SDL_MEMORY_COUNTERS_POINTER "SDL.gpu.device.vulkan.btbh_memory_counters"
typedef struct BTBHGPUSDLMemoryCounters {
    Uint32 version;
    Uint32 size;
    Uint64 allocations;
    Uint64 allocated_bytes;
    Uint64 allocate_ns;
    Uint64 allocate_failures;
    Uint64 frees;
    Uint64 freed_bytes;
    Uint64 free_ns;
    /* Version 2 (since 0.41.0). */
    void (SDLCALL *read_thread_counters)(void *counters, Uint32 size);
} BTBHGPUSDLMemoryCounters;
/* Version 1's size: its fields above read_thread_counters. */
#define BTBH_GPU_SDL_MEMORY_COUNTERS_V1_SIZE offsetof(BTBHGPUSDLMemoryCounters, read_thread_counters)
typedef struct BTBHGPUSDLThreadMemoryCounters {
    Uint32 version;
    Uint32 size;
    Uint64 allocations;
    Uint64 allocated_bytes;
    Uint64 allocate_ns;
    Uint64 allocate_failures;
    Uint64 frees;
    Uint64 freed_bytes;
    Uint64 free_ns;
    Uint64 last_allocation_bytes;
    Uint64 last_request_bytes;
    Uint32 last_memory_type_index;
    Uint32 last_flags;  /* 1 host visible, 2 an image (else a buffer), 4 dedicated */
    Uint64 binds;
    Uint64 bound_bytes;
    Uint64 last_bind_bytes;
    Uint64 defrag_moves;
    Uint32 last_bind_flags;  /* as last_flags, and 8: it took a new block */
    Uint32 reserved;
} BTBHGPUSDLThreadMemoryCounters;
/* The counted device's counters and the device (NULL: none). Set and cleared on the device's thread, at its create and
   before its destroy; read by load calls, which run while it lives. */
static void *btbh_gpu_load_memory_counters;
static void *btbh_gpu_load_memory_counters_gpu;

void btbh_gpu_load_memory_counters_attach(SDL_GPUDevice *gpu) {
    if (gpu == NULL || SDL_GetAtomicPointer(&btbh_gpu_load_memory_counters) != NULL) {
        return;
    }
    const BTBHGPUSDLMemoryCounters *counters = (const BTBHGPUSDLMemoryCounters *)SDL_GetPointerProperty(
        SDL_GetGPUDeviceProperties(gpu), BTBH_GPU_SDL_MEMORY_COUNTERS_POINTER, NULL);
    if (counters == NULL || counters->version < 1u || counters->size < (Uint32)BTBH_GPU_SDL_MEMORY_COUNTERS_V1_SIZE) {
        return;
    }
    SDL_SetAtomicPointer(&btbh_gpu_load_memory_counters_gpu, gpu);
    SDL_SetAtomicPointer(&btbh_gpu_load_memory_counters, (void *)counters);
}

void btbh_gpu_load_memory_counters_detach(SDL_GPUDevice *gpu) {
    if (gpu != NULL && SDL_GetAtomicPointer(&btbh_gpu_load_memory_counters_gpu) == gpu) {
        SDL_SetAtomicPointer(&btbh_gpu_load_memory_counters, NULL);
        SDL_SetAtomicPointer(&btbh_gpu_load_memory_counters_gpu, NULL);
    }
}

bool btbh_gpu_load_memory_counters_read(uint64_t *allocations, uint64_t *allocated_bytes, uint64_t *frees) {
    const volatile BTBHGPUSDLMemoryCounters *counters =
        (const volatile BTBHGPUSDLMemoryCounters *)SDL_GetAtomicPointer(&btbh_gpu_load_memory_counters);
    if (counters == NULL) {
        return false;
    }
    if (allocations != NULL) {
        *allocations = counters->allocations;
    }
    if (allocated_bytes != NULL) {
        *allocated_bytes = counters->allocated_bytes;
    }
    if (frees != NULL) {
        *frees = counters->frees;
    }
    return true;
}

void btbh_gpu_load_memory_counters_test_exchange(SDL_GPUDevice **gpu, void **counters) {
    void *const previous_gpu = SDL_GetAtomicPointer(&btbh_gpu_load_memory_counters_gpu);
    void *const previous_counters = SDL_GetAtomicPointer(&btbh_gpu_load_memory_counters);
    SDL_SetAtomicPointer(&btbh_gpu_load_memory_counters_gpu, (void *)*gpu);
    SDL_SetAtomicPointer(&btbh_gpu_load_memory_counters, *counters);
    *gpu = (SDL_GPUDevice *)previous_gpu;
    *counters = previous_counters;
}

/* `counters`' own (device-wide) counts. */
static void btbh_gpu_memory_counts_device_of(const volatile BTBHGPUSDLMemoryCounters *counters,
    BTBHGPUMemoryCounts *counts) {
    SDL_zerop(counts);
    counts->allocations = counters->allocations;
    counts->allocated_bytes = counters->allocated_bytes;
    counts->allocate_ns = counters->allocate_ns;
    counts->frees = counters->frees;
    counts->freed_bytes = counters->freed_bytes;
}

/* The calling thread's counts through `counters` (version 2); false without them. */
static bool btbh_gpu_memory_counts_thread_of(const volatile BTBHGPUSDLMemoryCounters *counters,
    BTBHGPUMemoryCounts *counts) {
    if (counters == NULL || counters->version < 2u || counters->size < (Uint32)sizeof(BTBHGPUSDLMemoryCounters) ||
        counters->read_thread_counters == NULL) {
        return false;
    }
    BTBHGPUSDLThreadMemoryCounters thread;
    SDL_zero(thread);
    counters->read_thread_counters(&thread, (Uint32)sizeof(thread));
    SDL_zerop(counts);
    counts->allocations = thread.allocations;
    counts->allocated_bytes = thread.allocated_bytes;
    counts->allocate_ns = thread.allocate_ns;
    counts->frees = thread.frees;
    counts->freed_bytes = thread.freed_bytes;
    if (thread.version >= 1u && thread.size >= (Uint32)sizeof(thread)) {
        counts->last_allocation_bytes = thread.last_allocation_bytes;
        counts->last_request_bytes = thread.last_request_bytes;
        counts->last_memory_type = thread.last_memory_type_index;
        counts->last_flags = thread.last_flags;
        counts->binds = thread.binds;
        counts->bound_bytes = thread.bound_bytes;
        counts->last_bind_bytes = thread.last_bind_bytes;
        counts->defrag_moves = thread.defrag_moves;
        counts->last_bind_flags = thread.last_bind_flags;
    }
    return true;
}

bool btbh_gpu_memory_thread_counts(BTBHGPUMemoryCounts *counts) {
    return btbh_gpu_memory_counts_thread_of(
        (const volatile BTBHGPUSDLMemoryCounters *)SDL_GetAtomicPointer(&btbh_gpu_load_memory_counters), counts);
}

bool btbh_gpu_memory_device_counts(SDL_GPUDevice *gpu, BTBHGPUMemoryCounts *counts) {
    const volatile BTBHGPUSDLMemoryCounters *counters =
        (const volatile BTBHGPUSDLMemoryCounters *)SDL_GetAtomicPointer(&btbh_gpu_load_memory_counters);
    if (counters == NULL || (gpu != NULL && SDL_GetAtomicPointer(&btbh_gpu_load_memory_counters_gpu) != (void *)gpu)) {
        return false;
    }
    btbh_gpu_memory_counts_device_of(counters, counts);
    return true;
}

/* ---- Named allocations and the frame's catch-all (since 0.41.0, BTBH_GPU_LOG_LOADS=2; btbh_gpu_internal.h) ---- */

static uint8_t btbh_gpu_load_log_level(void);
static double btbh_gpu_load_ms(uint64_t ns);

typedef struct BTBHGPUAllocSums {
    uint64_t allocations;
    uint64_t allocated_bytes;
    uint64_t allocate_ns;
    uint64_t frees;
    uint64_t freed_bytes;
} BTBHGPUAllocSums;

/* What the watches and the timed load calls counted (each its own thread's), every thread's, under the lock; and this
   thread's share, with its allocations count when it last added (the catch-all names the frame thread's last
   allocation only when it came after). */
static SDL_SpinLock btbh_gpu_alloc_lock;
static BTBHGPUAllocSums btbh_gpu_alloc_attributed;
static BTBH_GPU_LOAD_THREAD_LOCAL BTBHGPUAllocSums btbh_gpu_alloc_attributed_here;
static BTBH_GPU_LOAD_THREAD_LOCAL uint64_t btbh_gpu_alloc_attributed_at;
/* The frames presented so far (canvas presents that ended), the lines' frame=. */
static SDL_AtomicInt btbh_gpu_alloc_frames;
/* The purpose this thread's watches name (NULL: their site's), and its open watch (watches don't nest). */
static BTBH_GPU_LOAD_THREAD_LOCAL const char *btbh_gpu_alloc_purpose_of_thread;
static BTBH_GPU_LOAD_THREAD_LOCAL bool btbh_gpu_alloc_watching;
/* The catch-all's last report (touched only by the frame thread of the counted device): the device's counts, the
   sums, the frame thread's counts and share, and the frame. */
static bool btbh_gpu_alloc_frame_started;
static BTBHGPUMemoryCounts btbh_gpu_alloc_frame_device;
static BTBHGPUAllocSums btbh_gpu_alloc_frame_attributed;
static BTBHGPUMemoryCounts btbh_gpu_alloc_frame_thread;
static BTBHGPUAllocSums btbh_gpu_alloc_frame_thread_attributed;
static uint64_t btbh_gpu_alloc_frame_since;
/* Test-only: the last lines and how many were printed (under btbh_gpu_alloc_lock). */
static char btbh_gpu_alloc_last_named[1024];
static char btbh_gpu_alloc_last_frame[1024];
static uint64_t btbh_gpu_alloc_named_lines;
static uint64_t btbh_gpu_alloc_frame_lines;
/* Test-only: the named lines that allocated or bound (a creation, a copy: not a free alone). */
static uint64_t btbh_gpu_alloc_made_lines;

static void btbh_gpu_alloc_attribute(uint64_t allocations, uint64_t allocated_bytes, uint64_t allocate_ns,
    uint64_t frees, uint64_t freed_bytes) {
    if (allocations == 0u && frees == 0u && allocate_ns == 0u) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_alloc_lock);
    btbh_gpu_alloc_attributed.allocations += allocations;
    btbh_gpu_alloc_attributed.allocated_bytes += allocated_bytes;
    btbh_gpu_alloc_attributed.allocate_ns += allocate_ns;
    btbh_gpu_alloc_attributed.frees += frees;
    btbh_gpu_alloc_attributed.freed_bytes += freed_bytes;
    SDL_UnlockSpinlock(&btbh_gpu_alloc_lock);
    btbh_gpu_alloc_attributed_here.allocations += allocations;
    btbh_gpu_alloc_attributed_here.allocated_bytes += allocated_bytes;
    btbh_gpu_alloc_attributed_here.allocate_ns += allocate_ns;
    btbh_gpu_alloc_attributed_here.frees += frees;
    btbh_gpu_alloc_attributed_here.freed_bytes += freed_bytes;
    BTBHGPUMemoryCounts now;
    if (allocations > 0u && btbh_gpu_memory_thread_counts(&now)) {
        btbh_gpu_alloc_attributed_at = now.allocations;
    }
}

const char *btbh_gpu_alloc_purpose_swap(const char *purpose) {
    const char *previous = btbh_gpu_alloc_purpose_of_thread;
    btbh_gpu_alloc_purpose_of_thread = purpose;
    return previous;
}

const char *btbh_gpu_alloc_purpose(void) {
    return btbh_gpu_alloc_purpose_of_thread;
}

void btbh_gpu_alloc_frame_presented(void) {
    (void)SDL_AddAtomicInt(&btbh_gpu_alloc_frames, 1);
}

bool btbh_gpu_alloc_log_on(void) {
    return btbh_gpu_load_log_level() >= 2u;
}

void btbh_gpu_alloc_watch_begin(BTBHGPUAllocWatch *watch) {
    /* (Zeroed: a watch not begun counts nothing, so its end's callers may read its fields.) */
    SDL_zerop(watch);
    /* (Level 2 only; inside a timed load call its line counts it; a watch inside a watch is the outer one's.) */
    if (btbh_gpu_load_log_level() < 2u || btbh_gpu_load_scope_of_thread != NULL || btbh_gpu_alloc_watching) {
        return;
    }
    /* (The open count first, then the starts: a watch that opens after the report's first check of the open count has
       moved the starts by its second.) */
    (void)SDL_AddAtomicInt(&btbh_gpu_alloc_open_watches, 1);
    (void)SDL_AddAtomicInt(&btbh_gpu_alloc_watch_starts, 1);
    if (!btbh_gpu_memory_thread_counts(&watch->start)) {
        (void)SDL_AddAtomicInt(&btbh_gpu_alloc_open_watches, -1);
        return;
    }
    watch->active = true;
    btbh_gpu_alloc_watching = true;
}

bool btbh_gpu_alloc_watch_end(BTBHGPUAllocWatch *watch) {
    if (!watch->active) {
        return false;
    }
    watch->active = false;
    btbh_gpu_alloc_watching = false;
    BTBHGPUMemoryCounts now;
    bool moved = false;
    if (btbh_gpu_memory_thread_counts(&now)) {
        watch->allocations = now.allocations - watch->start.allocations;
        watch->allocated_bytes = now.allocated_bytes - watch->start.allocated_bytes;
        watch->allocate_ns = now.allocate_ns - watch->start.allocate_ns;
        watch->frees = now.frees - watch->start.frees;
        watch->freed_bytes = now.freed_bytes - watch->start.freed_bytes;
        watch->binds = now.binds - watch->start.binds;
        watch->bound_bytes = now.bound_bytes - watch->start.bound_bytes;
        watch->defrag_moves = now.defrag_moves - watch->start.defrag_moves;
        watch->last = now;
        moved = watch->allocations > 0u || watch->frees > 0u;
        btbh_gpu_alloc_attribute(watch->allocations, watch->allocated_bytes, watch->allocate_ns, watch->frees,
            watch->freed_bytes);
    }
    (void)SDL_AddAtomicInt(&btbh_gpu_alloc_open_watches, -1);
    return moved;
}

/* A line on stdout in one write, kept in `last` (capacity 1024) for the tests. */
static void btbh_gpu_alloc_print(char *last, uint64_t *lines, SDL_PRINTF_FORMAT_STRING const char *format, ...)
    SDL_PRINTF_VARARG_FUNC(3);
/* The calling thread's held lines (btbh_gpu_alloc_hold_lines): kept while it holds a spinlock, written after. */
static BTBH_GPU_LOAD_THREAD_LOCAL bool btbh_gpu_alloc_holding;
static BTBH_GPU_LOAD_THREAD_LOCAL char btbh_gpu_alloc_held[2048];
static BTBH_GPU_LOAD_THREAD_LOCAL size_t btbh_gpu_alloc_held_length;

void btbh_gpu_alloc_hold_lines(bool hold) {
    btbh_gpu_alloc_holding = hold;
}

void btbh_gpu_alloc_print_held(void) {
    if (btbh_gpu_alloc_held_length == 0u) {
        return;
    }
    (void)fputs(btbh_gpu_alloc_held, stdout);
    (void)fflush(stdout);
    btbh_gpu_alloc_held_length = 0u;
    btbh_gpu_alloc_held[0] = '\0';
}

static void btbh_gpu_alloc_print(char *last, uint64_t *lines, const char *format, ...) {
    char line[1024];
    va_list arguments;
    va_start(arguments, format);
    const int length = vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    if (length < 0) {
        return;
    }
    if ((size_t)length >= sizeof(line)) {
        line[sizeof(line) - 2u] = '\n';
    }
    const size_t line_length = strlen(line);
    if (btbh_gpu_alloc_holding && btbh_gpu_alloc_held_length + line_length < sizeof(btbh_gpu_alloc_held)) {
        /* (Held: written by btbh_gpu_alloc_print_held, once the caller's lock is let go.) */
        (void)memcpy(&btbh_gpu_alloc_held[btbh_gpu_alloc_held_length], line, line_length + 1u);
        btbh_gpu_alloc_held_length += line_length;
    } else {
        (void)fputs(line, stdout);
        (void)fflush(stdout);
    }
    SDL_LockSpinlock(&btbh_gpu_alloc_lock);
    (void)snprintf(last, 1024u, "%s", line);
    *lines += 1u;
    SDL_UnlockSpinlock(&btbh_gpu_alloc_lock);
}

/* The size class SDL places a request in (its allocator): a transfer buffer's own block (dedicated), a 16 MiB block
   for 2 MiB or less, else a block of its size rounded up to a multiple of 64 MiB. */
static const char *btbh_gpu_alloc_size_class_of(uint64_t bytes, uint32_t flags) {
    if ((flags & 4u) != 0u) {
        return "dedicated";
    }
    return bytes <= 2u * 1024u * 1024u ? "small" : "large";
}

static const char *btbh_gpu_alloc_size_class(const BTBHGPUMemoryCounts *counts) {
    return btbh_gpu_alloc_size_class_of(counts->last_request_bytes, counts->last_flags);
}

void btbh_gpu_alloc_watch_print(const BTBHGPUAllocWatch *watch, const char *origin, const char *purpose,
    const char *what, const char *function) {
    const BTBHGPUMemoryCounts *last = &watch->last;
    const char *site = function != NULL ? function : "-";
    if (strncmp(site, "btbh_gpu_", 9u) == 0) {
        site += 9;
    }
    /* The request: the last allocation's resource, else (a binding with room in a block: a cycled copy here, which a
       fuller heap allocates for) the last binding's. */
    const bool allocated = watch->allocations > 0u;
    const bool bound = !allocated && watch->binds > 0u;
    if (allocated || watch->binds > 0u) {
        SDL_LockSpinlock(&btbh_gpu_alloc_lock);
        btbh_gpu_alloc_made_lines += 1u;
        SDL_UnlockSpinlock(&btbh_gpu_alloc_lock);
    }
    const uint64_t request = allocated ? last->last_request_bytes : (bound ? last->last_bind_bytes : 0u);
    const uint32_t flags = allocated ? last->last_flags : (bound ? last->last_bind_flags : 0u);
    btbh_gpu_alloc_print(btbh_gpu_alloc_last_named, &btbh_gpu_alloc_named_lines,
        "BTBH_GPU_ALLOC frame=%d origin=%s purpose=%s site=%s allocs=%llu alloc_mib=%.1f alloc_ms=%.2f frees=%llu "
        "freed_mib=%.1f binds=%llu bound_mib=%.3f defrag_moves=%llu block_mib=%.1f type=%u host_visible=%u "
        "request_mib=%.3f request=%s size_class=%s what=%s\n",
        SDL_GetAtomicInt(&btbh_gpu_alloc_frames), origin != NULL ? origin : "renderer",
        purpose != NULL ? purpose : "-", site, (unsigned long long)watch->allocations,
        (double)watch->allocated_bytes / 1048576.0, btbh_gpu_load_ms(watch->allocate_ns),
        (unsigned long long)watch->frees, (double)watch->freed_bytes / 1048576.0,
        (unsigned long long)watch->binds, (double)watch->bound_bytes / 1048576.0,
        (unsigned long long)watch->defrag_moves,
        allocated ? (double)last->last_allocation_bytes / 1048576.0 : 0.0,
        allocated ? (unsigned)last->last_memory_type : 0u,
        (allocated || bound) ? (unsigned)(flags & 1u) : 0u,
        (double)request / 1048576.0,
        (allocated || bound) ? ((flags & 2u) != 0u ? "image" : "buffer") : "-",
        (allocated || bound) ? btbh_gpu_alloc_size_class_of(request, flags) : "-",
        what != NULL && what[0] != '\0' ? what : "-");
}

void btbh_gpu_alloc_frame_report(SDL_GPUDevice *gpu) {
    if (btbh_gpu_load_log_level() < 2u || gpu == NULL ||
        SDL_GetAtomicPointer(&btbh_gpu_load_memory_counters_gpu) != (void *)gpu) {
        return;
    }
    /* (Another thread's watch or load call is open: its allocation may be in the device's counts and not yet in the
       sums, so the report waits for a frame's start with none open. One that opened between the reads below, open or
       closed by the second check, has moved the starts: the report waits for that too, the frames folded into the
       next report's since_frame=.) */
    const int starts = SDL_GetAtomicInt(&btbh_gpu_alloc_watch_starts);
    if (SDL_GetAtomicInt(&btbh_gpu_alloc_open_watches) != 0) {
        return;
    }
    BTBHGPUMemoryCounts device;
    BTBHGPUMemoryCounts thread;
    if (!btbh_gpu_memory_device_counts(gpu, &device) || !btbh_gpu_memory_thread_counts(&thread)) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_alloc_lock);
    const BTBHGPUAllocSums attributed = btbh_gpu_alloc_attributed;
    SDL_UnlockSpinlock(&btbh_gpu_alloc_lock);
    const BTBHGPUAllocSums here = btbh_gpu_alloc_attributed_here;
    if (SDL_GetAtomicInt(&btbh_gpu_alloc_open_watches) != 0 ||
        SDL_GetAtomicInt(&btbh_gpu_alloc_watch_starts) != starts) {
        return;
    }
    const uint64_t frame = (uint64_t)SDL_GetAtomicInt(&btbh_gpu_alloc_frames);
    if (btbh_gpu_alloc_frame_started) {
        const BTBHGPUMemoryCounts *d0 = &btbh_gpu_alloc_frame_device;
        const BTBHGPUAllocSums *a0 = &btbh_gpu_alloc_frame_attributed;
        const BTBHGPUMemoryCounts *t0 = &btbh_gpu_alloc_frame_thread;
        const BTBHGPUAllocSums *h0 = &btbh_gpu_alloc_frame_thread_attributed;
#define BTBH_GPU_ALLOC_REST(now, before, attributed_now, attributed_before, field) \
    ((now).field - (before).field > (attributed_now).field - (attributed_before).field \
        ? ((now).field - (before).field) - ((attributed_now).field - (attributed_before).field) : 0u)
        const uint64_t allocations = BTBH_GPU_ALLOC_REST(device, *d0, attributed, *a0, allocations);
        const uint64_t allocated_bytes = BTBH_GPU_ALLOC_REST(device, *d0, attributed, *a0, allocated_bytes);
        const uint64_t allocate_ns = BTBH_GPU_ALLOC_REST(device, *d0, attributed, *a0, allocate_ns);
        const uint64_t frees = BTBH_GPU_ALLOC_REST(device, *d0, attributed, *a0, frees);
        const uint64_t freed_bytes = BTBH_GPU_ALLOC_REST(device, *d0, attributed, *a0, freed_bytes);
        const uint64_t own = BTBH_GPU_ALLOC_REST(thread, *t0, here, *h0, allocations);
        const uint64_t own_bytes = BTBH_GPU_ALLOC_REST(thread, *t0, here, *h0, allocated_bytes);
#undef BTBH_GPU_ALLOC_REST
        if (allocations > 0u || frees > 0u) {
            /* (The frame thread's last allocation, when it was none of its watches' or calls'.) */
            const bool last_own = own > 0u && thread.allocations > btbh_gpu_alloc_attributed_at;
            char last_block[32];
            char last_request[48];
            (void)snprintf(last_block, sizeof(last_block), "-");
            (void)snprintf(last_request, sizeof(last_request), "-");
            if (last_own) {
                (void)snprintf(last_block, sizeof(last_block), "%.1f,type=%u", (double)thread.last_allocation_bytes /
                    1048576.0, (unsigned)thread.last_memory_type);
                (void)snprintf(last_request, sizeof(last_request), "%.3f,%s,%s",
                    (double)thread.last_request_bytes / 1048576.0,
                    (thread.last_flags & 2u) != 0u ? "image" : "buffer", btbh_gpu_alloc_size_class(&thread));
            }
            btbh_gpu_alloc_print(btbh_gpu_alloc_last_frame, &btbh_gpu_alloc_frame_lines,
                "BTBH_GPU_ALLOC_FRAME frame=%llu since_frame=%llu allocs=%llu alloc_mib=%.1f alloc_ms=%.2f "
                "frees=%llu freed_mib=%.1f this_thread_allocs=%llu this_thread_alloc_mib=%.1f last_block_mib=%s "
                "last_request_mib=%s\n",
                (unsigned long long)frame, (unsigned long long)btbh_gpu_alloc_frame_since,
                (unsigned long long)allocations, (double)allocated_bytes / 1048576.0, btbh_gpu_load_ms(allocate_ns),
                (unsigned long long)frees, (double)freed_bytes / 1048576.0, (unsigned long long)own,
                (double)own_bytes / 1048576.0, last_block, last_request);
        }
    }
    btbh_gpu_alloc_frame_started = true;
    btbh_gpu_alloc_frame_device = device;
    btbh_gpu_alloc_frame_attributed = attributed;
    btbh_gpu_alloc_frame_thread = thread;
    btbh_gpu_alloc_frame_thread_attributed = here;
    btbh_gpu_alloc_frame_since = frame;
}

uint64_t btbh_gpu_alloc_test_made_lines(void) {
    SDL_LockSpinlock(&btbh_gpu_alloc_lock);
    const uint64_t lines = btbh_gpu_alloc_made_lines;
    SDL_UnlockSpinlock(&btbh_gpu_alloc_lock);
    return lines;
}

void btbh_gpu_alloc_test_lines(char *named, char *frame, size_t capacity, uint64_t *named_lines,
    uint64_t *frame_lines) {
    SDL_LockSpinlock(&btbh_gpu_alloc_lock);
    if (named != NULL && capacity > 0u) {
        (void)snprintf(named, capacity, "%s", btbh_gpu_alloc_last_named);
    }
    if (frame != NULL && capacity > 0u) {
        (void)snprintf(frame, capacity, "%s", btbh_gpu_alloc_last_frame);
    }
    if (named_lines != NULL) {
        *named_lines = btbh_gpu_alloc_named_lines;
    }
    if (frame_lines != NULL) {
        *frame_lines = btbh_gpu_alloc_frame_lines;
    }
    SDL_UnlockSpinlock(&btbh_gpu_alloc_lock);
}

/* A switch's value with its leading spaces and tabs and its trailing spaces, tabs, CRs and LFs dropped (a host's
   environment file may end its lines with CR LF). */
static void btbh_gpu_switch_value(const char *value, char *out, size_t capacity) {
    size_t length = value != NULL ? strlen(value) : 0u;
    while (length > 0u && (value[length - 1u] == ' ' || value[length - 1u] == '\t' || value[length - 1u] == '\r' ||
                           value[length - 1u] == '\n')) {
        length -= 1u;
    }
    size_t start = 0u;
    while (start < length && (value[start] == ' ' || value[start] == '\t')) {
        start += 1u;
    }
    length = SDL_min(length - start, capacity - 1u);
    if (length > 0u) {
        (void)memcpy(out, value + start, length);
    }
    out[length] = '\0';
}

/* The log's level: 1 or 2 when BTBH_GPU_LOG_LOADS is "1" or "2", else 0. */
static uint8_t btbh_gpu_load_log_level(void) {
    int setting = SDL_GetAtomicInt(&btbh_gpu_load_log_setting);
    if (setting == 0) {
        char value[16];
        btbh_gpu_switch_value(SDL_getenv("BTBH_GPU_LOG_LOADS"), value, sizeof(value));
        const int level = strcmp(value, "1") == 0 ? 1 : (strcmp(value, "2") == 0 ? 2 : 0);
        (void)SDL_CompareAndSwapAtomicInt(&btbh_gpu_load_log_setting, 0, level + 1);
        setting = SDL_GetAtomicInt(&btbh_gpu_load_log_setting);
    }
    return (uint8_t)(setting - 1);
}

void btbh_gpu_load_log_test_set_level(uint8_t level) {
    (void)SDL_SetAtomicInt(&btbh_gpu_load_log_setting, (int)SDL_min(level, 2u) + 1);
}

static double btbh_gpu_load_ms(uint64_t ns) {
    return (double)ns / 1000000.0;
}

/* The group a load counts in: the folder after the path's last "assets/" (v2's libraries: enemies, kaiju, cocoon,
   props ...), else the file's folder's name, else "-". */
static void btbh_gpu_load_group_name(const char *path, char *out, size_t capacity) {
    (void)snprintf(out, capacity, "-");
    if (path == NULL) {
        return;
    }
    const char *after = NULL;
    for (const char *cursor = path; *cursor != '\0'; ++cursor) {
        if (strncmp(cursor, "assets", 6u) == 0 && (cursor[6] == '/' || cursor[6] == '\\') &&
            (cursor == path || cursor[-1] == '/' || cursor[-1] == '\\')) {
            after = cursor + 7;
        }
    }
    const char *start = after;
    const char *end = NULL;
    if (start != NULL) {
        end = start;
        while (*end != '\0' && *end != '/' && *end != '\\') {
            end += 1;
        }
        if (*end == '\0') {
            start = NULL;
        }
    }
    if (start == NULL) {
        const char *last = NULL;
        const char *previous = NULL;
        for (const char *cursor = path; *cursor != '\0'; ++cursor) {
            if (*cursor == '/' || *cursor == '\\') {
                previous = last;
                last = cursor;
            }
        }
        if (last == NULL) {
            return;
        }
        start = previous != NULL ? previous + 1 : path;
        end = last;
    }
    const size_t length = SDL_min((size_t)(end - start), capacity - 1u);
    if (length > 0u) {
        (void)memcpy(out, start, length);
        out[length] = '\0';
    }
}

static const char *btbh_gpu_load_base_name(const char *path) {
    const char *base = path;
    for (const char *cursor = path; cursor != NULL && *cursor != '\0'; ++cursor) {
        if (*cursor == '/' || *cursor == '\\') {
            base = cursor + 1;
        }
    }
    return base != NULL ? base : "";
}

static void btbh_gpu_load_add(BTBHGPULoadScope *into, const BTBHGPULoadScope *from) {
    for (uint32_t step = 0u; step < (uint32_t)BTBH_GPU_LOAD_STEP_COUNT; ++step) {
        into->ns[step] += from->ns[step];
        into->count[step] += from->count[step];
        into->bytes[step] += from->bytes[step];
        into->pixels[step] += from->pixels[step];
        into->worker_ns[step] += from->worker_ns[step];
    }
    for (uint32_t kind = 0u; kind < (uint32_t)BTBH_GPU_LOAD_SHARE_COUNT; ++kind) {
        into->share[kind] += from->share[kind];
        into->share_bytes[kind] += from->share_bytes[kind];
    }
    into->decode_jobs += from->decode_jobs;
    into->decode_unused += from->decode_unused;
    into->decode_threads = SDL_max(into->decode_threads, from->decode_threads);
    into->texture_updates += from->texture_updates;
    into->blocks_opened += from->blocks_opened;
    into->alloc_known = into->alloc_known || from->alloc_known;
    into->allocs += from->allocs;
    into->alloc_bytes += from->alloc_bytes;
    into->alloc_ns += from->alloc_ns;
    into->frees += from->frees;
}

static uint64_t btbh_gpu_load_decode_ns(const BTBHGPULoadScope *scope) {
    return scope->ns[BTBH_GPU_LOAD_STEP_DECODE_PNG] + scope->ns[BTBH_GPU_LOAD_STEP_DECODE_JPEG] +
        scope->ns[BTBH_GPU_LOAD_STEP_DECODE_OTHER];
}

static void btbh_gpu_load_sums_add(BTBHGPULoadSums *sums, const BTBHGPULoadScope *scope, uint64_t wall_ns,
    bool succeeded) {
    btbh_gpu_load_add(&sums->steps, scope);
    sums->calls[scope->call] += 1u;
    sums->failed += succeeded ? 0u : 1u;
    sums->wall_ns += wall_ns;
    char name[48];
    btbh_gpu_load_group_name(scope->path, name, sizeof(name));
    BTBHGPULoadGroup *group = NULL;
    for (uint32_t index = 0u; index < sums->group_count; ++index) {
        if (strcmp(sums->groups[index].name, name) == 0) {
            group = &sums->groups[index];
        }
    }
    if (group == NULL) {
        group = &sums->groups[sums->group_count < BTBH_GPU_LOAD_GROUPS ? sums->group_count++ : BTBH_GPU_LOAD_GROUPS - 1u];
        if (group->calls == 0u) {
            (void)snprintf(group->name, sizeof(group->name), "%s", name);
        } else {
            (void)snprintf(group->name, sizeof(group->name), "(others)");
        }
    }
    group->calls += 1u;
    group->ns += wall_ns;
    group->read_ns += scope->ns[BTBH_GPU_LOAD_STEP_READ_MODEL] + scope->ns[BTBH_GPU_LOAD_STEP_READ_IMAGE];
    group->decode_ns += btbh_gpu_load_decode_ns(scope);
}

static BTBHGPULoadScope *btbh_gpu_load_timed_scope(void);

void btbh_gpu_load_scope_begin(BTBHGPULoadScope *scope, BTBHGPULoadCall call, const char *path) {
    scope->timed = false;
    const uint8_t level = btbh_gpu_load_log_level();
    if (level == 0u || btbh_gpu_load_scope_of_thread != NULL) {
        return;
    }
    SDL_zerop(scope);
    btbh_gpu_load_scope_of_thread = scope;
    scope->call = call;
    scope->path = path;
    scope->level = level;
    scope->timed = true;
    scope->renderer_origin = btbh_gpu_load_renderer_depth > 0u;
    /* (Since 0.40.0: SDL's memory counters at the start; a prepare makes no GPU resource and may outlive a device.
       Since 0.41.0 the calling thread's own, where SDL's patch has them (version 2), else the device's.) */
    const volatile BTBHGPUSDLMemoryCounters *counters = call != BTBH_GPU_LOAD_CALL_MODEL_PREPARE
        ? (const volatile BTBHGPUSDLMemoryCounters *)SDL_GetAtomicPointer(&btbh_gpu_load_memory_counters)
        : NULL;
    if (counters != NULL) {
        BTBHGPUMemoryCounts counts;
        scope->alloc_known = true;
        scope->alloc_thread = btbh_gpu_memory_counts_thread_of(counters, &counts);
        if (!scope->alloc_thread) {
            btbh_gpu_memory_counts_device_of(counters, &counts);
        }
        scope->allocs_start = counts.allocations;
        scope->alloc_bytes_start = counts.allocated_bytes;
        scope->alloc_ns_start = counts.allocate_ns;
        scope->frees_start = counts.frees;
        scope->freed_bytes_start = counts.freed_bytes;
        /* (Since 0.41.0, level 2: open while it may count an allocation, for the frame's catch-all line.) */
        scope->alloc_open = level >= 2u && scope->alloc_thread;
        if (scope->alloc_open) {
            /* (The open count first, as in btbh_gpu_alloc_watch_begin.) */
            (void)SDL_AddAtomicInt(&btbh_gpu_alloc_open_watches, 1);
            (void)SDL_AddAtomicInt(&btbh_gpu_alloc_watch_starts, 1);
        }
    }
    scope->started = SDL_GetTicksNS();
}

void btbh_gpu_load_scope_window(BTBHGPULoadScope *scope, const BTBHGPUWindow *window) {
    if (!scope->timed || !scope->alloc_known || window == NULL || window->device == NULL || window->device->gpu == NULL) {
        return;
    }
    if (SDL_GetAtomicPointer(&btbh_gpu_load_memory_counters_gpu) != (void *)window->device->gpu) {
        scope->alloc_known = false;  /* (another device's counters: n/a, not their counts) */
    }
}

void btbh_gpu_load_note_block_opened(void) {
    BTBHGPULoadScope *scope = btbh_gpu_load_timed_scope();
    if (scope != NULL) {
        scope->blocks_opened += 1u;
    }
}

void btbh_gpu_load_note_texture_update(void) {
    BTBHGPULoadScope *scope = btbh_gpu_load_timed_scope();
    if (scope != NULL) {
        scope->texture_updates += 1u;
    }
}

/* n/a, or the value with `format`. */
static const char *btbh_gpu_load_alloc_text(char *out, size_t capacity, bool known, const char *format, double value) {
    if (!known) {
        (void)snprintf(out, capacity, "n/a");
    } else {
        (void)snprintf(out, capacity, format, value);
    }
    return out;
}

static const char *const btbh_gpu_load_call_names[BTBH_GPU_LOAD_CALL_COUNT] = { "model", "animations", "texture",
    "model_prepare", "model_create", "font" };

/* (Since 0.40.0's review) The last line a call printed at level 2, cut to its size, for the smoke
   (btbh_gpu_load_test_last_line). Under btbh_gpu_load_lock. */
static char btbh_gpu_load_last_line[4096];

void btbh_gpu_load_test_last_line(char *out, size_t capacity) {
    if (out == NULL || capacity == 0u) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_load_lock);
    (void)snprintf(out, capacity, "%s", btbh_gpu_load_last_line);
    SDL_UnlockSpinlock(&btbh_gpu_load_lock);
}

/* A call's line on stdout in one write (as one fprintf was), kept as the last line. */
static void btbh_gpu_load_print_line(SDL_PRINTF_FORMAT_STRING const char *format, ...) SDL_PRINTF_VARARG_FUNC(1);
static void btbh_gpu_load_print_line(const char *format, ...) {
    char stack[2048];
    char *line = stack;
    va_list arguments;
    va_start(arguments, format);
    const int length = vsnprintf(stack, sizeof(stack), format, arguments);
    va_end(arguments);
    if (length < 0) {
        return;
    }
    if ((size_t)length >= sizeof(stack)) {
        char *heap = malloc((size_t)length + 1u);
        if (heap != NULL) {
            va_start(arguments, format);
            (void)vsnprintf(heap, (size_t)length + 1u, format, arguments);
            va_end(arguments);
            line = heap;
        }
    }
    (void)fputs(line, stdout);
    (void)fflush(stdout);
    SDL_LockSpinlock(&btbh_gpu_load_lock);
    (void)snprintf(btbh_gpu_load_last_line, sizeof(btbh_gpu_load_last_line), "%s", line);
    SDL_UnlockSpinlock(&btbh_gpu_load_lock);
    if (line != stack) {
        free(line);
    }
}

void btbh_gpu_load_scope_end(BTBHGPULoadScope *scope, bool succeeded) {
    if (!scope->timed || btbh_gpu_load_scope_of_thread != scope) {
        return;
    }
    btbh_gpu_load_scope_of_thread = NULL;
    const uint64_t wall_ns = SDL_GetTicksNS() - scope->started;
    if (scope->alloc_known) {
        const volatile BTBHGPUSDLMemoryCounters *counters =
            (const volatile BTBHGPUSDLMemoryCounters *)SDL_GetAtomicPointer(&btbh_gpu_load_memory_counters);
        BTBHGPUMemoryCounts counts;
        SDL_zero(counts);
        bool read = false;
        if (counters != NULL) {
            if (scope->alloc_thread) {
                read = btbh_gpu_memory_counts_thread_of(counters, &counts);
            } else {
                btbh_gpu_memory_counts_device_of(counters, &counts);
                read = true;
            }
        }
        if (read) {
            scope->allocs = counts.allocations - scope->allocs_start;
            scope->alloc_bytes = counts.allocated_bytes - scope->alloc_bytes_start;
            scope->alloc_ns = counts.allocate_ns - scope->alloc_ns_start;
            scope->frees = counts.frees - scope->frees_start;
            scope->freed_bytes = counts.freed_bytes - scope->freed_bytes_start;
            if (scope->alloc_open) {
                btbh_gpu_alloc_attribute(scope->allocs, scope->alloc_bytes, scope->alloc_ns, scope->frees,
                    scope->freed_bytes);
            }
        } else {
            scope->alloc_known = false;  /* (its device went during the call) */
        }
    }
    if (scope->alloc_open) {
        scope->alloc_open = false;
        (void)SDL_AddAtomicInt(&btbh_gpu_alloc_open_watches, -1);
    }
    if (!scope->line_only) {
        SDL_LockSpinlock(&btbh_gpu_load_lock);
        if (scope->call == BTBH_GPU_LOAD_CALL_MODEL_PREPARE) {
            btbh_gpu_load_sums_add(&btbh_gpu_load_prepared_pending, scope, wall_ns, succeeded);
            btbh_gpu_load_sums_add(&btbh_gpu_load_prepared_all, scope, wall_ns, succeeded);
        } else {
            btbh_gpu_load_sums_add(&btbh_gpu_load_pending, scope, wall_ns, succeeded);
            btbh_gpu_load_sums_add(&btbh_gpu_load_all, scope, wall_ns, succeeded);
        }
        SDL_UnlockSpinlock(&btbh_gpu_load_lock);
        (void)SDL_AddAtomicInt(&btbh_gpu_load_pending_calls, 1);
    }
    if (scope->level < 2u) {
        return;
    }
    const uint64_t *ns = scope->ns;
    char allocs_text[32];
    char alloc_mib_text[32];
    char alloc_ms_text[32];
    char frees_text[32];
    btbh_gpu_load_print_line(
        "BTBH_GPU_LOAD_TIMES call=%s %s path=%s ms=%.2f read_model=%.2f model_bytes=%llu read_image=%.2f "
        "image_bytes=%llu parse=%.2f buffers=%.2f validate=%.2f decode=%.2f png=%llu jpeg=%llu other=%llu mpx=%.3f "
        "convert=%.2f create=%.2f upload=%.2f mips=%.2f geometry_decode=%.2f geometry_upload=%.2f animations=%.2f "
        "batch_submits=%.2f decode_queue=%.2f decode_wait=%.2f decode_stop=%.2f worker_read=%.2f worker_decode=%.2f "
        "jobs=%u share_hits=%u share_misses=%u unshared=%u embedded=%u texture=%.2f sampler=%.2f staging=%.2f "
        "record=%.2f update=%u blocks_opened=%llu allocs=%s alloc_mib=%s alloc_ms=%s frees=%s alloc_counts=%s "
        "origin=%s\n",
        scope->line_only ? "texture_stream" : btbh_gpu_load_call_names[scope->call],
        succeeded ? "ok" : "failed",
        scope->path != NULL ? scope->path : "-",
        btbh_gpu_load_ms(wall_ns),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_READ_MODEL]),
        (unsigned long long)scope->bytes[BTBH_GPU_LOAD_STEP_READ_MODEL],
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_READ_IMAGE]),
        (unsigned long long)scope->bytes[BTBH_GPU_LOAD_STEP_READ_IMAGE],
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_PARSE]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_BUFFERS]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_VALIDATE]),
        btbh_gpu_load_ms(btbh_gpu_load_decode_ns(scope)),
        (unsigned long long)scope->count[BTBH_GPU_LOAD_STEP_DECODE_PNG],
        (unsigned long long)scope->count[BTBH_GPU_LOAD_STEP_DECODE_JPEG],
        (unsigned long long)scope->count[BTBH_GPU_LOAD_STEP_DECODE_OTHER],
        (double)(scope->pixels[BTBH_GPU_LOAD_STEP_DECODE_PNG] + scope->pixels[BTBH_GPU_LOAD_STEP_DECODE_JPEG] +
            scope->pixels[BTBH_GPU_LOAD_STEP_DECODE_OTHER]) / 1000000.0,
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_CONVERT]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_TEXTURE_CREATE]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_TEXTURE_UPLOAD]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_MIPS]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_GEOMETRY_DECODE]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_ANIMATION_DECODE]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_BATCH_SUBMIT]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_DECODE_QUEUE]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_DECODE_WAIT]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_DECODE_STOP]),
        btbh_gpu_load_ms(scope->worker_ns[BTBH_GPU_LOAD_STEP_READ_IMAGE]),
        btbh_gpu_load_ms(scope->worker_ns[BTBH_GPU_LOAD_STEP_DECODE_PNG] +
            scope->worker_ns[BTBH_GPU_LOAD_STEP_DECODE_JPEG] + scope->worker_ns[BTBH_GPU_LOAD_STEP_DECODE_OTHER]),
        (unsigned)scope->decode_jobs,
        (unsigned)scope->share[BTBH_GPU_LOAD_SHARE_HIT],
        (unsigned)scope->share[BTBH_GPU_LOAD_SHARE_MISS],
        (unsigned)scope->share[BTBH_GPU_LOAD_SHARE_UNSHARED],
        (unsigned)scope->share[BTBH_GPU_LOAD_SHARE_EMBEDDED],
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_TEXTURE_CREATE] > ns[BTBH_GPU_LOAD_STEP_SAMPLER_CREATE]
            ? ns[BTBH_GPU_LOAD_STEP_TEXTURE_CREATE] - ns[BTBH_GPU_LOAD_STEP_SAMPLER_CREATE] : 0u),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_SAMPLER_CREATE]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_STAGING_COPY]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_TEXTURE_UPLOAD] > ns[BTBH_GPU_LOAD_STEP_STAGING_COPY]
            ? ns[BTBH_GPU_LOAD_STEP_TEXTURE_UPLOAD] - ns[BTBH_GPU_LOAD_STEP_STAGING_COPY] : 0u),
        (unsigned)scope->texture_updates,
        (unsigned long long)scope->blocks_opened,
        btbh_gpu_load_alloc_text(allocs_text, sizeof(allocs_text), scope->alloc_known, "%.0f", (double)scope->allocs),
        btbh_gpu_load_alloc_text(alloc_mib_text, sizeof(alloc_mib_text), scope->alloc_known, "%.1f",
            (double)scope->alloc_bytes / 1048576.0),
        btbh_gpu_load_alloc_text(alloc_ms_text, sizeof(alloc_ms_text), scope->alloc_known, "%.2f",
            btbh_gpu_load_ms(scope->alloc_ns)),
        btbh_gpu_load_alloc_text(frees_text, sizeof(frees_text), scope->alloc_known, "%.0f", (double)scope->frees),
        !scope->alloc_known ? "n/a" : (scope->alloc_thread ? "thread" : "device"),
        scope->renderer_origin ? "renderer" : "host"
    );
}

/* The thread's timed load call, or NULL: the log's level first (one atomic read), so with the log off no thread-local
   is touched. */
static BTBHGPULoadScope *btbh_gpu_load_timed_scope(void) {
    if (SDL_GetAtomicInt(&btbh_gpu_load_log_setting) <= 1) {
        return NULL;
    }
    BTBHGPULoadScope *scope = btbh_gpu_load_scope_of_thread;
    return scope != NULL && scope->timed ? scope : NULL;
}

uint64_t btbh_gpu_load_clock(void) {
    if (btbh_gpu_load_timed_scope() == NULL) {
        return 0u;
    }
    const uint64_t now = SDL_GetTicksNS();
    return now != 0u ? now : 1u;
}

void btbh_gpu_load_step(BTBHGPULoadStep step, uint64_t since, uint64_t bytes, uint64_t pixels) {
    if (since == 0u || (uint32_t)step >= (uint32_t)BTBH_GPU_LOAD_STEP_COUNT) {
        return;
    }
    BTBHGPULoadScope *scope = btbh_gpu_load_timed_scope();
    if (scope == NULL) {
        return;
    }
    const uint64_t now = SDL_GetTicksNS();
    scope->ns[step] += now > since ? now - since : 0u;
    scope->count[step] += 1u;
    scope->bytes[step] += bytes;
    scope->pixels[step] += pixels;
}

void btbh_gpu_load_step_ns(BTBHGPULoadStep step, uint64_t ns, uint64_t bytes, uint64_t pixels, bool worker) {
    BTBHGPULoadScope *scope = btbh_gpu_load_timed_scope();
    if (scope == NULL || (uint32_t)step >= (uint32_t)BTBH_GPU_LOAD_STEP_COUNT) {
        return;
    }
    if (worker) {
        scope->worker_ns[step] += ns;
    } else {
        scope->ns[step] += ns;
    }
    scope->count[step] += 1u;
    scope->bytes[step] += bytes;
    scope->pixels[step] += pixels;
}

uint64_t btbh_gpu_load_step_total(BTBHGPULoadStep step) {
    const BTBHGPULoadScope *scope = btbh_gpu_load_timed_scope();
    return scope != NULL && (uint32_t)step < (uint32_t)BTBH_GPU_LOAD_STEP_COUNT ? scope->ns[step] : 0u;
}

BTBHGPULoadStep btbh_gpu_load_decode_step(const uint8_t *encoded, size_t size) {
    if (encoded != NULL && size >= 8u && encoded[0] == 0x89u && encoded[1] == 'P' && encoded[2] == 'N' &&
        encoded[3] == 'G') {
        return BTBH_GPU_LOAD_STEP_DECODE_PNG;
    }
    if (encoded != NULL && size >= 3u && encoded[0] == 0xFFu && encoded[1] == 0xD8u && encoded[2] == 0xFFu) {
        return BTBH_GPU_LOAD_STEP_DECODE_JPEG;
    }
    return BTBH_GPU_LOAD_STEP_DECODE_OTHER;
}

void btbh_gpu_load_share(BTBHGPULoadShare kind, uint64_t bytes) {
    BTBHGPULoadScope *scope = btbh_gpu_load_timed_scope();
    if (scope == NULL || (uint32_t)kind >= (uint32_t)BTBH_GPU_LOAD_SHARE_COUNT) {
        return;
    }
    scope->share[kind] += 1u;
    scope->share_bytes[kind] += bytes;
}

void btbh_gpu_load_decode_jobs(uint32_t jobs, uint32_t unused, uint32_t threads) {
    BTBHGPULoadScope *scope = btbh_gpu_load_timed_scope();
    if (scope == NULL) {
        return;
    }
    scope->decode_jobs += jobs;
    scope->decode_unused += unused;
    scope->decode_threads = SDL_max(scope->decode_threads, threads);
}

void btbh_gpu_load_decoded_source(const char *path, size_t embedded_size) {
    const BTBHGPULoadScope *scope = btbh_gpu_load_timed_scope();
    if (scope == NULL) {
        return;
    }
    char embedded[512];
    if (path == NULL) {
        (void)snprintf(embedded, sizeof(embedded), "<embedded in %s, %llu bytes>",
            scope->path != NULL ? btbh_gpu_load_base_name(scope->path) : "-", (unsigned long long)embedded_size);
        path = embedded;
    }
    SDL_LockSpinlock(&btbh_gpu_load_lock);
    btbh_gpu_load_source_decodes += 1u;
    for (uint32_t index = 0u; index < btbh_gpu_load_source_count; ++index) {
        if (strcmp(btbh_gpu_load_sources[index].path, path) == 0) {
            btbh_gpu_load_sources[index].decodes += 1u;
            SDL_UnlockSpinlock(&btbh_gpu_load_lock);
            return;
        }
    }
    if (btbh_gpu_load_source_count == btbh_gpu_load_source_capacity &&
        btbh_gpu_load_source_capacity < BTBH_GPU_LOAD_SOURCES_MAX) {
        const uint32_t capacity = btbh_gpu_load_source_capacity == 0u ? 64u : btbh_gpu_load_source_capacity * 2u;
        BTBHGPULoadSource *grown = (BTBHGPULoadSource *)realloc(btbh_gpu_load_sources, capacity * sizeof(*grown));
        if (grown != NULL) {
            btbh_gpu_load_sources = grown;
            btbh_gpu_load_source_capacity = capacity;
        }
    }
    if (btbh_gpu_load_source_count < btbh_gpu_load_source_capacity) {
        const size_t length = strlen(path);
        char *copy = (char *)malloc(length + 1u);
        if (copy != NULL) {
            (void)memcpy(copy, path, length + 1u);
            btbh_gpu_load_sources[btbh_gpu_load_source_count].path = copy;
            btbh_gpu_load_sources[btbh_gpu_load_source_count].decodes = 1u;
            btbh_gpu_load_source_count += 1u;
        }
    }
    SDL_UnlockSpinlock(&btbh_gpu_load_lock);
}

static void btbh_gpu_load_times_print(const BTBHGPULoadSums *sums_in, bool shutdown, uint32_t distinct, uint32_t decodes,
    uint32_t repeated, const char *repeats);
static void btbh_gpu_load_times_print_prepared(const BTBHGPULoadSums *sums);

void btbh_gpu_load_times_report(bool shutdown) {
    if (SDL_GetAtomicInt(&btbh_gpu_load_pending_calls) <= 0) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_load_lock);
    const BTBHGPULoadSums sums = btbh_gpu_load_pending;
    SDL_zero(btbh_gpu_load_pending);
    const BTBHGPULoadSums prepared = btbh_gpu_load_prepared_pending;
    SDL_zero(btbh_gpu_load_prepared_pending);
    (void)SDL_SetAtomicInt(&btbh_gpu_load_pending_calls, 0);
    const uint32_t distinct = btbh_gpu_load_source_count;
    const uint32_t decodes = btbh_gpu_load_source_decodes;
    uint32_t repeated = 0u;
    char repeats[768];
    repeats[0] = '\0';
    size_t used = 0u;
    for (uint32_t index = 0u; index < btbh_gpu_load_source_count; ++index) {
        if (btbh_gpu_load_sources[index].decodes > 1u) {
            repeated += 1u;
            if (used + 1u < sizeof(repeats)) {
                const int wrote = snprintf(repeats + used, sizeof(repeats) - used, "%s%s x%u", used > 0u ? ", " : "",
                    btbh_gpu_load_base_name(btbh_gpu_load_sources[index].path),
                    (unsigned)btbh_gpu_load_sources[index].decodes);
                used = wrote > 0 ? SDL_min(used + (size_t)wrote, sizeof(repeats) - 1u) : used;
            }
        }
    }
    SDL_UnlockSpinlock(&btbh_gpu_load_lock);
    const uint32_t device_calls = sums.calls[BTBH_GPU_LOAD_CALL_MODEL] + sums.calls[BTBH_GPU_LOAD_CALL_ANIMATIONS] +
        sums.calls[BTBH_GPU_LOAD_CALL_TEXTURE] + sums.calls[BTBH_GPU_LOAD_CALL_MODEL_CREATE] +
        sums.calls[BTBH_GPU_LOAD_CALL_FONT];
    if (device_calls > 0u) {
        btbh_gpu_load_times_print(&sums, shutdown, distinct, decodes, repeated, repeats);
    }
    if (prepared.calls[BTBH_GPU_LOAD_CALL_MODEL_PREPARE] > 0u) {
        btbh_gpu_load_times_print_prepared(&prepared);
    }
}

/* The device thread's lines (Round 11's words, which v2's scripts read): every call but the prepares, a create counted
   with the models. */
static void btbh_gpu_load_times_print(const BTBHGPULoadSums *sums_in, bool shutdown, uint32_t distinct, uint32_t decodes,
    uint32_t repeated, const char *repeats) {
    const BTBHGPULoadSums sums = *sums_in;
    const BTBHGPULoadScope *s = &sums.steps;
    const uint64_t *ns = s->ns;
    uint64_t accounted = 0u;
    for (uint32_t step = 0u; step < (uint32_t)BTBH_GPU_LOAD_STEP_COUNT; ++step) {
        /* (The steps counted inside others: the batch's submits, since 0.40.0 the sampler and the staging copy.) */
        if (step != (uint32_t)BTBH_GPU_LOAD_STEP_BATCH_SUBMIT && step != (uint32_t)BTBH_GPU_LOAD_STEP_SAMPLER_CREATE &&
            step != (uint32_t)BTBH_GPU_LOAD_STEP_STAGING_COPY) {
            accounted += ns[step];
        }
    }
    const uint64_t other = sums.wall_ns > accounted ? sums.wall_ns - accounted : 0u;
    FILE *out = stdout;
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES %s: %u load calls (%u models, %u animation libraries, %u textures; %u failed) "
        "took %.1f ms on their calling thread\n",
        shutdown ? "at the device's shutdown" : "at a frame's start",
        (unsigned)(sums.calls[BTBH_GPU_LOAD_CALL_MODEL] + sums.calls[BTBH_GPU_LOAD_CALL_ANIMATIONS] +
            sums.calls[BTBH_GPU_LOAD_CALL_TEXTURE] + sums.calls[BTBH_GPU_LOAD_CALL_MODEL_CREATE] +
            sums.calls[BTBH_GPU_LOAD_CALL_FONT]),
        (unsigned)(sums.calls[BTBH_GPU_LOAD_CALL_MODEL] + sums.calls[BTBH_GPU_LOAD_CALL_MODEL_CREATE]),
        (unsigned)sums.calls[BTBH_GPU_LOAD_CALL_ANIMATIONS],
        (unsigned)(sums.calls[BTBH_GPU_LOAD_CALL_TEXTURE] + sums.calls[BTBH_GPU_LOAD_CALL_FONT]),
        (unsigned)sums.failed, btbh_gpu_load_ms(sums.wall_ns));
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   read model files (glb, gltf, buffers): %.1f ms, %llu files, %.1f MB\n",
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_READ_MODEL]), (unsigned long long)s->count[BTBH_GPU_LOAD_STEP_READ_MODEL],
        (double)s->bytes[BTBH_GPU_LOAD_STEP_READ_MODEL] / 1048576.0);
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   read image files: %.1f ms, %llu files, %.1f MB (and %.1f ms on the decode "
        "workers)\n", btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_READ_IMAGE]),
        (unsigned long long)s->count[BTBH_GPU_LOAD_STEP_READ_IMAGE], (double)s->bytes[BTBH_GPU_LOAD_STEP_READ_IMAGE] /
        1048576.0, btbh_gpu_load_ms(s->worker_ns[BTBH_GPU_LOAD_STEP_READ_IMAGE]));
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   glTF parse %.1f ms, buffers %.1f ms, validate %.1f ms\n",
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_PARSE]), btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_BUFFERS]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_VALIDATE]));
    static const char *const formats[3] = { "PNG", "JPEG", "other" };
    for (uint32_t format = 0u; format < 3u; ++format) {
        const uint32_t step = (uint32_t)BTBH_GPU_LOAD_STEP_DECODE_PNG + format;
        (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   decode %s: %.1f ms on the calling thread (and %.1f ms on the decode "
            "workers), %llu images, %.2f Mpx, %.1f MB encoded\n", formats[format], btbh_gpu_load_ms(ns[step]),
            btbh_gpu_load_ms(s->worker_ns[step]), (unsigned long long)s->count[step], (double)s->pixels[step] / 1000000.0,
            (double)s->bytes[step] / 1048576.0);
    }
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   CPU conversions (an ORM's composition, a decode's copy): %.1f ms, %llu\n",
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_CONVERT]), (unsigned long long)s->count[BTBH_GPU_LOAD_STEP_CONVERT]);
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   textures: create %.1f ms (%llu), upload recording %.1f ms (%.1f MB), mips "
        "%.1f ms (%llu)\n", btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_TEXTURE_CREATE]),
        (unsigned long long)s->count[BTBH_GPU_LOAD_STEP_TEXTURE_CREATE],
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_TEXTURE_UPLOAD]), (double)s->bytes[BTBH_GPU_LOAD_STEP_TEXTURE_UPLOAD] /
        1048576.0, btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_MIPS]), (unsigned long long)s->count[BTBH_GPU_LOAD_STEP_MIPS]);
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   geometry: unpack %.1f ms, upload %.1f ms (%llu ranges, %.1f MB); "
        "animations' decode %.1f ms; the upload batch's submits inside these %.1f ms (%llu)\n",
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_GEOMETRY_DECODE]), btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD]),
        (unsigned long long)s->count[BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD],
        (double)s->bytes[BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD] / 1048576.0,
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_ANIMATION_DECODE]), btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_BATCH_SUBMIT]),
        (unsigned long long)s->count[BTBH_GPU_LOAD_STEP_BATCH_SUBMIT]);
    if (s->decode_jobs > 0u) {
        (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   parallel decode: %u jobs (%u decoded but not used; up to %u "
            "workers); queueing %.1f ms, the calling thread waiting %.1f ms, stopping %.1f ms\n",
            (unsigned)s->decode_jobs, (unsigned)s->decode_unused, (unsigned)s->decode_threads,
            btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_DECODE_QUEUE]), btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_DECODE_WAIT]),
            btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_DECODE_STOP]));
    }
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   other (the rest of the calls: allocations, material factors, cgltf_free, "
        "bounds ...): %.1f ms\n", btbh_gpu_load_ms(other));
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   share cache: %u hits (%.1f MB of textures not made again), %u misses "
        "(%.1f MB made and shared), %u unshared external, %u embedded; decoded sources so far: %u decodes of %u distinct, "
        "%u decoded more than once%s%s\n", (unsigned)s->share[BTBH_GPU_LOAD_SHARE_HIT],
        (double)s->share_bytes[BTBH_GPU_LOAD_SHARE_HIT] / 1048576.0, (unsigned)s->share[BTBH_GPU_LOAD_SHARE_MISS],
        (double)s->share_bytes[BTBH_GPU_LOAD_SHARE_MISS] / 1048576.0, (unsigned)s->share[BTBH_GPU_LOAD_SHARE_UNSHARED],
        (unsigned)s->share[BTBH_GPU_LOAD_SHARE_EMBEDDED], (unsigned)decodes, (unsigned)distinct, (unsigned)repeated,
        repeated > 0u ? ": " : "", repeats);
    char groups[1024];
    groups[0] = '\0';
    size_t groups_used = 0u;
    for (uint32_t index = 0u; index < sums.group_count; ++index) {
        const BTBHGPULoadGroup *group = &sums.groups[index];
        const int wrote = snprintf(groups + groups_used, sizeof(groups) - groups_used,
            "%s%s %u calls %.1f ms (read %.1f, decode %.1f)", index > 0u ? "; " : "", group->name, (unsigned)group->calls,
            btbh_gpu_load_ms(group->ns), btbh_gpu_load_ms(group->read_ns), btbh_gpu_load_ms(group->decode_ns));
        groups_used = wrote > 0 ? SDL_min(groups_used + (size_t)wrote, sizeof(groups) - 1u) : groups_used;
    }
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   by folder: %s\n", groups);
    (void)fflush(out);
}

/* (Since 0.37.0) The prepares' line, apart: their wall time on their own threads and its steps. */
static void btbh_gpu_load_times_print_prepared(const BTBHGPULoadSums *sums) {
    const BTBHGPULoadScope *s = &sums->steps;
    const uint64_t *ns = s->ns;
    (void)fprintf(stdout, "BTBH_GPU_LOAD_TIMES   prepared off the device thread: %u model prepares (%u failed) took "
        "%.1f ms on their threads: read model files %.1f ms (%.1f MB), read image files %.1f ms, glTF parse %.1f ms, "
        "buffers %.1f ms, validate %.1f ms, decode %.1f ms (and %.1f ms on the decode workers; %llu images), CPU "
        "conversions %.1f ms, geometry unpack %.1f ms, waiting for the workers %.1f ms\n",
        (unsigned)sums->calls[BTBH_GPU_LOAD_CALL_MODEL_PREPARE], (unsigned)sums->failed, btbh_gpu_load_ms(sums->wall_ns),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_READ_MODEL]), (double)s->bytes[BTBH_GPU_LOAD_STEP_READ_MODEL] / 1048576.0,
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_READ_IMAGE] + s->worker_ns[BTBH_GPU_LOAD_STEP_READ_IMAGE]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_PARSE]), btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_BUFFERS]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_VALIDATE]), btbh_gpu_load_ms(btbh_gpu_load_decode_ns(s)),
        btbh_gpu_load_ms(s->worker_ns[BTBH_GPU_LOAD_STEP_DECODE_PNG] + s->worker_ns[BTBH_GPU_LOAD_STEP_DECODE_JPEG] +
            s->worker_ns[BTBH_GPU_LOAD_STEP_DECODE_OTHER]),
        (unsigned long long)(s->count[BTBH_GPU_LOAD_STEP_DECODE_PNG] + s->count[BTBH_GPU_LOAD_STEP_DECODE_JPEG] +
            s->count[BTBH_GPU_LOAD_STEP_DECODE_OTHER]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_CONVERT]), btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_GEOMETRY_DECODE]),
        btbh_gpu_load_ms(ns[BTBH_GPU_LOAD_STEP_DECODE_WAIT]));
    (void)fflush(stdout);
}

void btbh_gpu_load_times_totals(BTBHGPULoadScope *totals, uint32_t *calls, uint32_t *distinct_sources,
    uint32_t *repeated_sources) {
    SDL_LockSpinlock(&btbh_gpu_load_lock);
    if (totals != NULL) {
        *totals = btbh_gpu_load_all.steps;
    }
    if (calls != NULL) {
        *calls = btbh_gpu_load_all.calls[BTBH_GPU_LOAD_CALL_MODEL] + btbh_gpu_load_all.calls[BTBH_GPU_LOAD_CALL_ANIMATIONS] +
            btbh_gpu_load_all.calls[BTBH_GPU_LOAD_CALL_TEXTURE] +
            btbh_gpu_load_all.calls[BTBH_GPU_LOAD_CALL_MODEL_CREATE] + btbh_gpu_load_all.calls[BTBH_GPU_LOAD_CALL_FONT];
    }
    uint32_t repeated = 0u;
    for (uint32_t index = 0u; index < btbh_gpu_load_source_count; ++index) {
        repeated += btbh_gpu_load_sources[index].decodes > 1u ? 1u : 0u;
    }
    if (distinct_sources != NULL) {
        *distinct_sources = btbh_gpu_load_source_count;
    }
    if (repeated_sources != NULL) {
        *repeated_sources = repeated;
    }
    SDL_UnlockSpinlock(&btbh_gpu_load_lock);
}

void btbh_gpu_load_times_prepared(BTBHGPULoadScope *totals, uint32_t *calls) {
    SDL_LockSpinlock(&btbh_gpu_load_lock);
    if (totals != NULL) {
        *totals = btbh_gpu_load_prepared_all.steps;
    }
    if (calls != NULL) {
        *calls = btbh_gpu_load_prepared_all.calls[BTBH_GPU_LOAD_CALL_MODEL_PREPARE];
    }
    SDL_UnlockSpinlock(&btbh_gpu_load_lock);
}

void btbh_gpu_load_times_forget(void) {
    SDL_LockSpinlock(&btbh_gpu_load_lock);
    SDL_zero(btbh_gpu_load_pending);
    SDL_zero(btbh_gpu_load_all);
    SDL_zero(btbh_gpu_load_prepared_pending);
    SDL_zero(btbh_gpu_load_prepared_all);
    for (uint32_t index = 0u; index < btbh_gpu_load_source_count; ++index) {
        free(btbh_gpu_load_sources[index].path);
    }
    btbh_gpu_load_source_count = 0u;
    btbh_gpu_load_source_decodes = 0u;
    (void)SDL_SetAtomicInt(&btbh_gpu_load_pending_calls, 0);
    SDL_UnlockSpinlock(&btbh_gpu_load_lock);
}

static uint32_t btbh_gpu_texture_mip_count(
    uint32_t width,
    uint32_t height
) {
    uint32_t extent = width > height ? width : height;
    uint32_t count = 1u;
    while (extent > 1u) {
        extent >>= 1u;
        count += 1u;
    }
    return count;
}

/* generate_mipmaps: 0 none, 1 the full chain, n > 1 at most n levels (for atlases whose cells
 * would bleed into each other further down). */
static uint32_t btbh_gpu_texture_levels(
    uint8_t generate_mipmaps,
    uint32_t full
) {
    if (generate_mipmaps == 0u) {
        return 1u;
    }
    if (generate_mipmaps == 1u || generate_mipmaps > full) {
        return full;
    }
    return generate_mipmaps;
}

/* ---- The mips' debug switches (since 0.40.0; btbh_gpu.h, before BTBHGPUSceneDepthCompare) ---- */

/* At most this many textures a process are read back for BTBH_GPU_DEBUG_TEXTURE_MIP_HASH: the first ones made or
   updated with mips (of the size asked for). */
#define BTBH_GPU_MIP_HASH_TEXTURES 64u
/* The hashes btbh_gpu_texture_mip_hash_test_last keeps of the last texture read back. */
#define BTBH_GPU_MIP_HASH_TEST_LEVELS 256u

/* BTBH_GPU_DEBUG_MIPS and BTBH_GPU_DEBUG_TEXTURE_MIP_HASH, read with SDL_getenv once a process (the first texture with
   mips, or the first device's line), their values without trailing spaces, tabs, CRs and LFs. */
static SDL_SpinLock btbh_gpu_texture_debug_lock;
static SDL_AtomicInt btbh_gpu_texture_debug_read;
static BTBHGPUMipsMode btbh_gpu_texture_debug_mips;
/* btbh_gpu_texture_mips_test_mode's mode, -1: the variable's. */
static SDL_AtomicInt btbh_gpu_texture_debug_mips_test = {-1};
static bool btbh_gpu_texture_debug_hash;
/* The hash's size, 0 x 0: every size. */
static uint32_t btbh_gpu_texture_debug_hash_width;
static uint32_t btbh_gpu_texture_debug_hash_height;

/* `name`'s value and its length without trailing whitespace; 0 when unset or empty. */
static size_t btbh_gpu_texture_debug_value(const char *name, const char **value) {
    *value = SDL_getenv(name);
    if (*value == NULL) {
        return 0u;
    }
    size_t length = strlen(*value);
    while (length > 0u && ((*value)[length - 1u] == ' ' || (*value)[length - 1u] == '\t' ||
                           (*value)[length - 1u] == '\r' || (*value)[length - 1u] == '\n')) {
        length -= 1u;
    }
    return length;
}

/* "<width>x<height>" (or X), each side 1 to 65536 in decimal digits. */
static bool btbh_gpu_texture_debug_size(const char *value, size_t length, uint32_t *width, uint32_t *height) {
    uint32_t sides[2] = {0u, 0u};
    uint32_t side = 0u;
    size_t digits = 0u;
    for (size_t index = 0u; index < length; ++index) {
        const char c = value[index];
        if (c >= '0' && c <= '9') {
            sides[side] = sides[side] * 10u + (uint32_t)(c - '0');
            digits += 1u;
            if (sides[side] > 65536u) {
                return false;
            }
        } else if ((c == 'x' || c == 'X') && side == 0u && digits > 0u) {
            side = 1u;
            digits = 0u;
        } else {
            return false;
        }
    }
    if (side != 1u || digits == 0u || sides[0] == 0u || sides[1] == 0u) {
        return false;
    }
    *width = sides[0];
    *height = sides[1];
    return true;
}

/* Reads both variables, once a process (`again`: anew, the tests' hook). */
static void btbh_gpu_texture_debug_read_switches(bool again) {
    if (!again && SDL_GetAtomicInt(&btbh_gpu_texture_debug_read) != 0) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_texture_debug_lock);
    if (again || SDL_GetAtomicInt(&btbh_gpu_texture_debug_read) == 0) {
        const char *value = NULL;
        size_t length = btbh_gpu_texture_debug_value("BTBH_GPU_DEBUG_MIPS", &value);
        btbh_gpu_texture_debug_mips = BTBH_GPU_MIPS_DEFAULT;
        if (length == 3u && SDL_strncasecmp(value, "own", 3u) == 0) {
            btbh_gpu_texture_debug_mips = BTBH_GPU_MIPS_OWN;
        } else if (length == 3u && SDL_strncasecmp(value, "cpu", 3u) == 0) {
            btbh_gpu_texture_debug_mips = BTBH_GPU_MIPS_CPU;
        } else if (length == 3u && SDL_strncasecmp(value, "sdl", 3u) == 0) {
            btbh_gpu_texture_debug_mips = BTBH_GPU_MIPS_SDL;
        }
        length = btbh_gpu_texture_debug_value("BTBH_GPU_DEBUG_TEXTURE_MIP_HASH", &value);
        btbh_gpu_texture_debug_hash = false;
        btbh_gpu_texture_debug_hash_width = 0u;
        btbh_gpu_texture_debug_hash_height = 0u;
        if (length == 1u && value[0] == '1') {
            btbh_gpu_texture_debug_hash = true;
        } else if (length > 0u && btbh_gpu_texture_debug_size(value, length, &btbh_gpu_texture_debug_hash_width,
                                      &btbh_gpu_texture_debug_hash_height)) {
            btbh_gpu_texture_debug_hash = true;
        }
        SDL_SetAtomicInt(&btbh_gpu_texture_debug_read, 1);
    }
    SDL_UnlockSpinlock(&btbh_gpu_texture_debug_lock);
}

/* Whether BTBH_GPU_DEBUG_TEXTURE_MIP_HASH is on (any size). */
static bool btbh_gpu_texture_mip_hash_on(void) {
    btbh_gpu_texture_debug_read_switches(false);
    return btbh_gpu_texture_debug_hash;
}

static BTBHGPUMipsMode btbh_gpu_texture_mips_mode(void) {
    btbh_gpu_texture_debug_read_switches(false);
    const int test = SDL_GetAtomicInt(&btbh_gpu_texture_debug_mips_test);
    return test >= 0 ? (BTBHGPUMipsMode)test : btbh_gpu_texture_debug_mips;
}

void btbh_gpu_texture_debug_say(SDL_GPUDevice *device) {
    static SDL_AtomicInt said;
    const char *mips = SDL_getenv("BTBH_GPU_DEBUG_MIPS");
    const char *hash = SDL_getenv("BTBH_GPU_DEBUG_TEXTURE_MIP_HASH");
    if (((mips == NULL || mips[0] == '\0') && (hash == NULL || hash[0] == '\0')) ||
        !SDL_CompareAndSwapAtomicInt(&said, 0, 1)) {
        return;
    }
    btbh_gpu_texture_debug_read_switches(false);
    const size_t mips_length = btbh_gpu_texture_debug_value("BTBH_GPU_DEBUG_MIPS", &mips);
    const size_t hash_length = btbh_gpu_texture_debug_value("BTBH_GPU_DEBUG_TEXTURE_MIP_HASH", &hash);
    const char *driver = device != NULL ? SDL_GetGPUDeviceDriver(device) : NULL;
    const bool vulkan = driver != NULL && SDL_strcmp(driver, "vulkan") == 0;
    char hash_words[128];
    if (!btbh_gpu_texture_debug_hash) {
        (void)snprintf(hash_words, sizeof(hash_words), "%s",
            hash_length == 0u ? "off" : "not 1 or <width>x<height>: ignored, off");
    } else if (btbh_gpu_texture_debug_hash_width == 0u) {
        (void)snprintf(hash_words, sizeof(hash_words),
            "on: every texture made or updated with mips, at most %u a process", BTBH_GPU_MIP_HASH_TEXTURES);
    } else {
        (void)snprintf(hash_words, sizeof(hash_words),
            "on: the textures of %ux%u made or updated with mips, at most %u a process",
            btbh_gpu_texture_debug_hash_width, btbh_gpu_texture_debug_hash_height, BTBH_GPU_MIP_HASH_TEXTURES);
    }
    const char *mips_words = "off: the default";
    switch (btbh_gpu_texture_debug_mips) {
        case BTBH_GPU_MIPS_OWN:
            mips_words = vulkan
                ? "on: every level blitted from the one above, both sides at least 1 texel; never SDL's GenerateMipmaps"
                : "Vulkan only: the default on this device";
            break;
        case BTBH_GPU_MIPS_CPU:
            mips_words = "on: every level the 2x2 mean of the one above on the CPU (sRGB in linear), uploaded; RGBA8, "
                         "BGRA8 and R8 textures, others the default";
            break;
        case BTBH_GPU_MIPS_SDL:
            mips_words = "on: SDL's GenerateMipmaps, then on Vulkan the levels it blits at zero width or height blitted "
                         "again, as before 0.40.0";
            break;
        case BTBH_GPU_MIPS_DEFAULT:
        default:
            mips_words = mips_length == 0u ? "off: the default" : "not own, cpu or sdl: ignored, the default";
            break;
    }
    (void)fprintf(
        stdout,
        "BTBH_GPU_DEBUG_TEXTURE_MIP_HASH=%.*s (%s), BTBH_GPU_DEBUG_MIPS=%.*s (%s); the device's driver: %s (said once a "
        "process)\n",
        (int)(hash_length < 32u ? hash_length : 32u),
        hash != NULL ? hash : "",
        hash_words,
        (int)(mips_length < 32u ? mips_length : 32u),
        mips != NULL ? mips : "",
        mips_words,
        driver != NULL ? driver : "?"
    );
    (void)fflush(stdout);
}

void btbh_gpu_texture_mips_test_mode(int mode) {
    SDL_SetAtomicInt(&btbh_gpu_texture_debug_mips_test, mode >= 0 && mode < BTBH_GPU_MIPS_COUNT ? mode : -1);
}

/* (BTBH_GPU_DEBUG_MIPS=cpu) The texel's channels a format's CPU chain takes, 0 for a format it doesn't (the default's
   mips then): 4 for RGBA8 and BGRA8 (*srgb for their sRGB twins: the colour averaged in linear, alpha as it is), 1 for
   R8. */
static uint32_t btbh_gpu_texture_cpu_channels(SDL_GPUTextureFormat format, bool *srgb) {
    *srgb = false;
    switch (format) {
        case SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB:
        case SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB:
            *srgb = true;
            return 4u;
        case SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM:
        case SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM:
            return 4u;
        case SDL_GPU_TEXTUREFORMAT_R8_UNORM:
            return 1u;
        default:
            return 0u;
    }
}

/* (cpu) Keeps layer `layer` of a texture's level 0 (its rows, tightly packed) for its mips: the CPU's chain reads it at
   each upload and update. Only with BTBH_GPU_DEBUG_MIPS=cpu, for a format the chain takes. */
static void btbh_gpu_texture_debug_keep(BTBHGPUTexture *texture, uint32_t layer, const uint8_t *pixels) {
    bool srgb = false;
    const uint32_t channels = btbh_gpu_texture_cpu_channels(texture->format, &srgb);
    if (texture->mip_count <= 1u || channels == 0u || pixels == NULL ||
        btbh_gpu_texture_mips_mode() != BTBH_GPU_MIPS_CPU) {
        return;
    }
    const uint32_t layers = texture->layer_count > 0u ? texture->layer_count : 1u;
    const size_t layer_bytes = (size_t)texture->width * texture->height * channels;
    if (layer >= layers) {
        return;
    }
    if (texture->debug_level0 == NULL) {
        texture->debug_level0 = (uint8_t *)calloc(layers, layer_bytes);
        if (texture->debug_level0 == NULL) {
            return;
        }
    }
    (void)memcpy(texture->debug_level0 + layer_bytes * layer, pixels, layer_bytes);
}

/* (cpu) An RGBA8 update's rectangle into the kept level 0. */
static void btbh_gpu_texture_debug_keep_rect(
    BTBHGPUTexture *texture,
    const uint8_t *pixels,
    uint32_t x,
    uint32_t y,
    uint32_t width,
    uint32_t height
) {
    if (texture->debug_level0 == NULL) {
        return;
    }
    for (uint32_t row = 0u; row < height; ++row) {
        (void)memcpy(texture->debug_level0 + ((size_t)(y + row) * texture->width + x) * 4u,
            pixels + (size_t)row * width * 4u, (size_t)width * 4u);
    }
}

static SDL_SpinLock btbh_gpu_texture_srgb_lock;
static SDL_AtomicInt btbh_gpu_texture_srgb_ready;
static float btbh_gpu_texture_srgb_linear[256];

static void btbh_gpu_texture_srgb_table(void) {
    if (SDL_GetAtomicInt(&btbh_gpu_texture_srgb_ready) != 0) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_texture_srgb_lock);
    if (SDL_GetAtomicInt(&btbh_gpu_texture_srgb_ready) == 0) {
        for (uint32_t index = 0u; index < 256u; ++index) {
            const float c = (float)index / 255.0f;
            btbh_gpu_texture_srgb_linear[index] = c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
        }
        SDL_SetAtomicInt(&btbh_gpu_texture_srgb_ready, 1);
    }
    SDL_UnlockSpinlock(&btbh_gpu_texture_srgb_lock);
}

static uint8_t btbh_gpu_texture_srgb_byte(float linear) {
    linear = linear < 0.0f ? 0.0f : (linear > 1.0f ? 1.0f : linear);
    float encoded = linear <= 0.0031308f ? linear * 12.92f : 1.055f * powf(linear, 1.0f / 2.4f) - 0.055f;
    encoded = encoded < 0.0f ? 0.0f : (encoded > 1.0f ? 1.0f : encoded);
    return (uint8_t)(encoded * 255.0f + 0.5f);
}

/* (cpu) A level's texel's two texels along one side in the level above, and the second's weight: the texel's centre
   mapped into the level above and filtered linearly, clamped at the edges, as vkCmdBlitImage's linear filter samples
   (where a side halves exactly, the two texels under it, half each; a side of 1 from 1, its texel). */
static void btbh_gpu_texture_cpu_taps(
    uint32_t index,
    uint32_t side,
    uint32_t above_side,
    uint32_t *first,
    uint32_t *second,
    float *weight
) {
    const float u = ((float)index + 0.5f) * (float)above_side / (float)side - 0.5f;
    const float base = floorf(u);
    const int32_t texel = (int32_t)base;
    const int32_t last = (int32_t)above_side - 1;
    *weight = u - base;
    *first = (uint32_t)SDL_clamp(texel, 0, last);
    *second = (uint32_t)SDL_clamp(texel + 1, 0, last);
}

/* (cpu) One level (`width` x `height`) from the one above it (`above`, `above_width` x `above_height`): each texel
   filtered linearly from the four texels around its centre in the level above (btbh_gpu_texture_cpu_taps: the 2x2
   mean where both sides halve exactly, as in a texture of powers of two; an odd side's level as the clamped blit
   samples it), rounded to the nearest byte; in sRGB the colour filtered in linear. */
static void btbh_gpu_texture_cpu_level(
    const uint8_t *above,
    uint32_t above_width,
    uint32_t above_height,
    uint8_t *out,
    uint32_t width,
    uint32_t height,
    uint32_t channels,
    bool srgb
) {
    const float *linear = btbh_gpu_texture_srgb_linear;
    for (uint32_t y = 0u; y < height; ++y) {
        uint32_t y0 = 0u;
        uint32_t y1 = 0u;
        float wy = 0.0f;
        btbh_gpu_texture_cpu_taps(y, height, above_height, &y0, &y1, &wy);
        for (uint32_t x = 0u; x < width; ++x) {
            uint32_t x0 = 0u;
            uint32_t x1 = 0u;
            float wx = 0.0f;
            btbh_gpu_texture_cpu_taps(x, width, above_width, &x0, &x1, &wx);
            const uint8_t *t00 = above + ((size_t)y0 * above_width + x0) * channels;
            const uint8_t *t01 = above + ((size_t)y0 * above_width + x1) * channels;
            const uint8_t *t10 = above + ((size_t)y1 * above_width + x0) * channels;
            const uint8_t *t11 = above + ((size_t)y1 * above_width + x1) * channels;
            uint8_t *texel = out + ((size_t)y * width + x) * channels;
            for (uint32_t c = 0u; c < channels; ++c) {
                if (srgb && c < 3u) {
                    const float top = linear[t00[c]] * (1.0f - wx) + linear[t01[c]] * wx;
                    const float bottom = linear[t10[c]] * (1.0f - wx) + linear[t11[c]] * wx;
                    texel[c] = btbh_gpu_texture_srgb_byte(top * (1.0f - wy) + bottom * wy);
                } else {
                    const float top = (float)t00[c] * (1.0f - wx) + (float)t01[c] * wx;
                    const float bottom = (float)t10[c] * (1.0f - wx) + (float)t11[c] * wx;
                    const float value = top * (1.0f - wy) + bottom * wy + 0.5f;
                    texel[c] = (uint8_t)(value < 255.0f ? value : 255.0f);
                }
            }
        }
    }
}

/* A level's side: the base's shifted, at least 1 texel (as the clamped blits make them). */
static uint32_t btbh_gpu_texture_level_side(uint32_t side, uint32_t level) {
    const uint32_t shifted = level < 32u ? side >> level : 0u;
    return shifted > 0u ? shifted : 1u;
}

static uint32_t btbh_gpu_texture_align16(uint64_t bytes) {
    return (uint32_t)((bytes + 15u) & ~(uint64_t)15u);
}

/* (BTBH_GPU_DEBUG_MIPS=cpu) Levels 1 to `level_count` - 1 of every layer, each from the one above on the CPU
   (btbh_gpu_texture_cpu_level, from the kept level 0), uploaded in `copy` from a transfer buffer of their own (released
   once recorded: SDL frees it after the work has run). False when the switch isn't cpu, the format isn't one it takes
   or anything fails: the caller makes the mips the default's way. */
static bool btbh_gpu_texture_cpu_mips(
    SDL_GPUDevice *device,
    SDL_GPUCopyPass *copy,
    BTBHGPUTexture *texture,
    uint32_t layer_count,
    uint32_t level_count
) {
    if (level_count <= 1u || texture->debug_level0 == NULL || btbh_gpu_texture_mips_mode() != BTBH_GPU_MIPS_CPU) {
        return false;
    }
    bool srgb = false;
    const uint32_t channels = btbh_gpu_texture_cpu_channels(texture->format, &srgb);
    if (channels == 0u) {
        return false;
    }
    uint64_t layer_total = 0u;
    for (uint32_t level = 1u; level < level_count; ++level) {
        layer_total += btbh_gpu_texture_align16((uint64_t)btbh_gpu_texture_level_side(texture->width, level) *
            btbh_gpu_texture_level_side(texture->height, level) * channels);
    }
    const uint64_t total = layer_total * layer_count;
    if (total == 0u || total > UINT32_MAX) {
        return false;
    }
    uint8_t *levels = (uint8_t *)malloc((size_t)total);
    if (levels == NULL) {
        return false;
    }
    if (srgb) {
        btbh_gpu_texture_srgb_table();
    }
    const size_t level0_bytes = (size_t)texture->width * texture->height * channels;
    uint64_t offset = 0u;
    for (uint32_t layer = 0u; layer < layer_count; ++layer) {
        const uint8_t *above = texture->debug_level0 + level0_bytes * layer;
        uint32_t above_width = texture->width;
        uint32_t above_height = texture->height;
        for (uint32_t level = 1u; level < level_count; ++level) {
            const uint32_t width = btbh_gpu_texture_level_side(texture->width, level);
            const uint32_t height = btbh_gpu_texture_level_side(texture->height, level);
            uint8_t *out = levels + offset;
            btbh_gpu_texture_cpu_level(above, above_width, above_height, out, width, height, channels, srgb);
            above = out;
            above_width = width;
            above_height = height;
            offset += btbh_gpu_texture_align16((uint64_t)width * height * channels);
        }
    }
    SDL_GPUTransferBufferCreateInfo info;
    SDL_zero(info);
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    info.size = (uint32_t)total;
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &info);
    uint8_t *mapped = transfer != NULL ? (uint8_t *)SDL_MapGPUTransferBuffer(device, transfer, false) : NULL;
    if (mapped == NULL) {
        if (transfer != NULL) {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
        }
        free(levels);
        return false;
    }
    (void)memcpy(mapped, levels, (size_t)total);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    free(levels);
    offset = 0u;
    for (uint32_t layer = 0u; layer < layer_count; ++layer) {
        for (uint32_t level = 1u; level < level_count; ++level) {
            const uint32_t width = btbh_gpu_texture_level_side(texture->width, level);
            const uint32_t height = btbh_gpu_texture_level_side(texture->height, level);
            SDL_GPUTextureTransferInfo source;
            SDL_zero(source);
            source.transfer_buffer = transfer;
            source.offset = (uint32_t)offset;
            source.pixels_per_row = width;
            source.rows_per_layer = height;
            SDL_GPUTextureRegion destination;
            SDL_zero(destination);
            destination.texture = texture->texture;
            destination.mip_level = level;
            destination.layer = layer;
            destination.w = width;
            destination.h = height;
            destination.d = 1u;
            SDL_UploadToGPUTexture(copy, &source, &destination, false);
            offset += btbh_gpu_texture_align16((uint64_t)width * height * channels);
        }
    }
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    texture->mips_made = BTBH_GPU_MIPS_MADE_CPU;
    return true;
}

/* ---- BTBH_GPU_DEBUG_TEXTURE_MIP_HASH: every level read back once the GPU has made it ---- */

/* A texture made or updated with mips, waiting for its read-back (btbh_gpu_texture_mip_hash_settle). */
typedef struct BTBHGPUMipHashWait {
    BTBHGPUTexture *texture;
    SDL_GPUDevice *device;
    SDL_ThreadID thread;           /* the thread that recorded its upload */
    uint32_t serial;               /* n: its place among the textures read back, from 1 */
    bool updated;
    uint8_t made;                  /* BTBHGPUMipsMade */
    char source[160];              /* the file's path (its last characters), "pixels", "array" or "update ..." */
    /* (Taken at the read-back.) */
    SDL_GPUTextureFormat format;
    uint32_t width;
    uint32_t height;
    uint32_t layers;
    uint32_t levels;
    uint32_t offset;
} BTBHGPUMipHashWait;

static SDL_SpinLock btbh_gpu_mip_hash_lock;
static BTBHGPUMipHashWait btbh_gpu_mip_hash_waits[BTBH_GPU_MIP_HASH_TEXTURES];
static uint32_t btbh_gpu_mip_hash_wait_count;
/* Textures taken for a read-back so far (the cap). */
static uint32_t btbh_gpu_mip_hash_noted;
/* Waits on any device: at 0 the settle and the forget return at once. */
static SDL_AtomicInt btbh_gpu_mip_hash_waiting;
/* The last texture read back (the tests' hook). */
static uint32_t btbh_gpu_mip_hash_last_serial;
static uint32_t btbh_gpu_mip_hash_last_count;
static uint64_t btbh_gpu_mip_hash_last[BTBH_GPU_MIP_HASH_TEST_LEVELS];

void btbh_gpu_texture_debug_test_reread(void) {
    btbh_gpu_texture_debug_read_switches(true);
    SDL_LockSpinlock(&btbh_gpu_mip_hash_lock);
    btbh_gpu_mip_hash_noted = btbh_gpu_mip_hash_wait_count;
    btbh_gpu_mip_hash_last_serial = 0u;
    btbh_gpu_mip_hash_last_count = 0u;
    SDL_UnlockSpinlock(&btbh_gpu_mip_hash_lock);
}

uint32_t btbh_gpu_texture_mip_hash_test_last(uint32_t *serial, uint64_t *hashes, uint32_t capacity) {
    SDL_LockSpinlock(&btbh_gpu_mip_hash_lock);
    const uint32_t count = btbh_gpu_mip_hash_last_count;
    if (serial != NULL) {
        *serial = btbh_gpu_mip_hash_last_serial;
    }
    for (uint32_t index = 0u; hashes != NULL && index < count && index < capacity; ++index) {
        hashes[index] = btbh_gpu_mip_hash_last[index];
    }
    SDL_UnlockSpinlock(&btbh_gpu_mip_hash_lock);
    return count;
}

static const char *btbh_gpu_texture_mips_made_name(uint8_t made) {
    switch (made) {
        case BTBH_GPU_MIPS_MADE_SDL:
            return "sdl";
        case BTBH_GPU_MIPS_MADE_OWN:
            return "own";
        case BTBH_GPU_MIPS_MADE_CPU:
            return "cpu";
        default:
            return "none";
    }
}

static const char *btbh_gpu_texture_format_name(SDL_GPUTextureFormat format, char *buffer, size_t capacity) {
    switch (format) {
        case SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM:
            return "rgba8";
        case SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB:
            return "rgba8_srgb";
        case SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM:
            return "bgra8";
        case SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB:
            return "bgra8_srgb";
        case SDL_GPU_TEXTUREFORMAT_R8_UNORM:
            return "r8";
        default:
            (void)snprintf(buffer, capacity, "sdl_format_%d", (int)format);
            return buffer;
    }
}

/* FNV-1a, 64 bits. */
static uint64_t btbh_gpu_texture_fnv1a64(const uint8_t *bytes, size_t size) {
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    for (size_t index = 0u; index < size; ++index) {
        hash ^= bytes[index];
        hash *= UINT64_C(0x100000001b3);
    }
    return hash;
}

/* Reads back, once their uploads are submitted, every level of every layer of the textures waiting on `device` that
   the calling thread recorded (`any_thread`: every one, at the device's shutdown, its batch submitted), in a command
   buffer of its own after them on SDL's one queue; waits for its fence; prints a line a level, read=`when`. */
void btbh_gpu_texture_mip_hash_settle(SDL_GPUDevice *device, bool any_thread, const char *when) {
    if (device == NULL || SDL_GetAtomicInt(&btbh_gpu_mip_hash_waiting) <= 0) {
        return;
    }
    const SDL_ThreadID thread = SDL_GetCurrentThreadID();
    bool mine = false;
    SDL_LockSpinlock(&btbh_gpu_mip_hash_lock);
    for (uint32_t index = 0u; index < btbh_gpu_mip_hash_wait_count && !mine; ++index) {
        mine = btbh_gpu_mip_hash_waits[index].device == device &&
            (any_thread || btbh_gpu_mip_hash_waits[index].thread == thread);
    }
    SDL_UnlockSpinlock(&btbh_gpu_mip_hash_lock);
    if (!mine) {
        return;
    }
    /* (The acquire submits the calling thread's upload batch first, btbh_gpu_internal.h: the uploads and mips of the
       waits it takes are then submitted before the read-back.) */
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    if (command == NULL) {
        return;
    }
    BTBHGPUMipHashWait taken[BTBH_GPU_MIP_HASH_TEXTURES];
    uint32_t taken_count = 0u;
    uint64_t total = 0u;
    SDL_GPUTransferBuffer *transfer = NULL;
    /* (Held while the downloads are recorded: a texture's destroy takes the lock to drop its wait, so none goes
       meanwhile; SDL keeps the image until the read-back has run.) */
    SDL_LockSpinlock(&btbh_gpu_mip_hash_lock);
    uint32_t kept = 0u;
    for (uint32_t index = 0u; index < btbh_gpu_mip_hash_wait_count; ++index) {
        BTBHGPUMipHashWait *wait = &btbh_gpu_mip_hash_waits[index];
        if (wait->device != device || !(any_thread || wait->thread == thread) || wait->texture->texture == NULL) {
            btbh_gpu_mip_hash_waits[kept++] = *wait;
            continue;
        }
        BTBHGPUMipHashWait *take = &taken[taken_count++];
        *take = *wait;
        take->format = wait->texture->format;
        take->width = wait->texture->width;
        take->height = wait->texture->height;
        take->layers = wait->texture->layer_count > 0u ? wait->texture->layer_count : 1u;
        take->levels = wait->texture->mip_count;
        take->offset = (uint32_t)SDL_min(total, (uint64_t)UINT32_MAX);
        const uint32_t texel = SDL_GPUTextureFormatTexelBlockSize(take->format);
        for (uint32_t level = 0u; level < take->levels; ++level) {
            total += (uint64_t)take->layers * btbh_gpu_texture_align16((uint64_t)texel *
                btbh_gpu_texture_level_side(take->width, level) * btbh_gpu_texture_level_side(take->height, level));
        }
    }
    btbh_gpu_mip_hash_wait_count = kept;
    (void)SDL_AddAtomicInt(&btbh_gpu_mip_hash_waiting, -(int)taken_count);
    if (taken_count > 0u && total > 0u && total <= UINT32_MAX) {
        SDL_GPUTransferBufferCreateInfo info;
        SDL_zero(info);
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = (uint32_t)total;
        transfer = SDL_CreateGPUTransferBuffer(device, &info);
    }
    SDL_GPUCopyPass *copy = transfer != NULL ? SDL_BeginGPUCopyPass(command) : NULL;
    if (copy != NULL) {
        for (uint32_t index = 0u; index < taken_count; ++index) {
            const BTBHGPUMipHashWait *take = &taken[index];
            const uint32_t texel = SDL_GPUTextureFormatTexelBlockSize(take->format);
            uint32_t offset = take->offset;
            for (uint32_t layer = 0u; layer < take->layers; ++layer) {
                for (uint32_t level = 0u; level < take->levels; ++level) {
                    const uint32_t width = btbh_gpu_texture_level_side(take->width, level);
                    const uint32_t height = btbh_gpu_texture_level_side(take->height, level);
                    SDL_GPUTextureRegion source;
                    SDL_zero(source);
                    source.texture = take->texture->texture;
                    source.mip_level = level;
                    source.layer = layer;
                    source.w = width;
                    source.h = height;
                    source.d = 1u;
                    SDL_GPUTextureTransferInfo destination;
                    SDL_zero(destination);
                    destination.transfer_buffer = transfer;
                    destination.offset = offset;
                    destination.pixels_per_row = width;
                    destination.rows_per_layer = height;
                    SDL_DownloadFromGPUTexture(copy, &source, &destination);
                    offset += btbh_gpu_texture_align16((uint64_t)texel * width * height);
                }
            }
        }
        SDL_EndGPUCopyPass(copy);
    }
    SDL_UnlockSpinlock(&btbh_gpu_mip_hash_lock);
    SDL_GPUFence *fence = NULL;
    if (copy != NULL) {
        fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    } else {
        (void)SDL_CancelGPUCommandBuffer(command);
    }
    const uint8_t *bytes = NULL;
    if (fence != NULL) {
        (void)SDL_WaitForGPUFences(device, true, &fence, 1u);
        SDL_ReleaseGPUFence(device, fence);
        bytes = (const uint8_t *)SDL_MapGPUTransferBuffer(device, transfer, false);
    }
    for (uint32_t index = 0u; index < taken_count; ++index) {
        const BTBHGPUMipHashWait *take = &taken[index];
        char format_buffer[32];
        const char *format = btbh_gpu_texture_format_name(take->format, format_buffer, sizeof(format_buffer));
        if (bytes == NULL) {
            (void)fprintf(stdout,
                "BTBH_GPU_DEBUG_TEXTURE_MIP_HASH n=%u %s %ux%u %s: not read back (%s) read=%s source=%s\n",
                take->serial, take->updated ? "updated" : "made", take->width, take->height, format,
                total > UINT32_MAX ? "over 4 GiB" : SDL_GetError(), when, take->source);
            continue;
        }
        const uint32_t texel = SDL_GPUTextureFormatTexelBlockSize(take->format);
        uint32_t offset = take->offset;
        uint32_t recorded = 0u;
        for (uint32_t layer = 0u; layer < take->layers; ++layer) {
            for (uint32_t level = 0u; level < take->levels; ++level) {
                const uint32_t width = btbh_gpu_texture_level_side(take->width, level);
                const uint32_t height = btbh_gpu_texture_level_side(take->height, level);
                const uint64_t hash = btbh_gpu_texture_fnv1a64(bytes + offset, (size_t)texel * width * height);
                (void)fprintf(stdout,
                    "BTBH_GPU_DEBUG_TEXTURE_MIP_HASH n=%u %s %ux%u %s layers=%u levels=%u mips=%s layer=%u level=%u "
                    "%ux%u fnv1a64=%016llx read=%s source=%s\n",
                    take->serial, take->updated ? "updated" : "made", take->width, take->height, format, take->layers,
                    take->levels, btbh_gpu_texture_mips_made_name(take->made), layer, level, width, height,
                    (unsigned long long)hash, when, take->source);
                if (recorded < BTBH_GPU_MIP_HASH_TEST_LEVELS) {
                    SDL_LockSpinlock(&btbh_gpu_mip_hash_lock);
                    if (recorded == 0u) {
                        btbh_gpu_mip_hash_last_serial = take->serial;
                        btbh_gpu_mip_hash_last_count = 0u;
                    }
                    btbh_gpu_mip_hash_last[recorded++] = hash;
                    btbh_gpu_mip_hash_last_count = recorded;
                    SDL_UnlockSpinlock(&btbh_gpu_mip_hash_lock);
                }
                offset += btbh_gpu_texture_align16((uint64_t)texel * width * height);
            }
        }
    }
    (void)fflush(stdout);
    if (bytes != NULL) {
        SDL_UnmapGPUTransferBuffer(device, transfer);
    }
    if (transfer != NULL) {
        SDL_ReleaseGPUTransferBuffer(device, transfer);
    }
}

/* A texture made or updated with mips (its upload recorded, `batched` into the upload batch): with
   BTBH_GPU_DEBUG_TEXTURE_MIP_HASH on and the size asked for, under the cap, it waits for its read-back: at the next
   frame's start once batched (after the batch's submit), else at once, in the call. `source`: what made it. */
static void btbh_gpu_texture_mip_hash_note(BTBHGPUTexture *texture, bool batched, bool updated, const char *source) {
    if (texture == NULL || texture->mip_count <= 1u || texture->texture == NULL || texture->owner == NULL ||
        texture->owner->device == NULL || texture->owner->device->gpu == NULL) {
        return;
    }
    btbh_gpu_texture_debug_read_switches(false);
    if (!btbh_gpu_texture_debug_hash ||
        (btbh_gpu_texture_debug_hash_width != 0u && (texture->width != btbh_gpu_texture_debug_hash_width ||
                                                     texture->height != btbh_gpu_texture_debug_hash_height))) {
        return;
    }
    SDL_GPUDevice *device = texture->owner->device->gpu;
    SDL_LockSpinlock(&btbh_gpu_mip_hash_lock);
    if (btbh_gpu_mip_hash_noted >= BTBH_GPU_MIP_HASH_TEXTURES ||
        btbh_gpu_mip_hash_wait_count >= BTBH_GPU_MIP_HASH_TEXTURES) {
        SDL_UnlockSpinlock(&btbh_gpu_mip_hash_lock);
        return;
    }
    btbh_gpu_mip_hash_noted += 1u;
    BTBHGPUMipHashWait *wait = &btbh_gpu_mip_hash_waits[btbh_gpu_mip_hash_wait_count++];
    SDL_zerop(wait);
    wait->texture = texture;
    wait->device = device;
    wait->thread = SDL_GetCurrentThreadID();
    wait->serial = btbh_gpu_mip_hash_noted;
    wait->updated = updated;
    wait->made = texture->mips_made;
    const char *text = source != NULL ? source : "?";
    const size_t length = strlen(text);
    (void)snprintf(wait->source, sizeof(wait->source), "%s",
        length >= sizeof(wait->source) ? text + (length - (sizeof(wait->source) - 1u)) : text);
    (void)SDL_AddAtomicInt(&btbh_gpu_mip_hash_waiting, 1);
    SDL_UnlockSpinlock(&btbh_gpu_mip_hash_lock);
    if (!batched) {
        btbh_gpu_texture_mip_hash_settle(device, false, "call");
    }
}

/* A texture's handles go (btbh_gpu_texture_release_handles): its waits are dropped, its kept level 0 freed. */
static void btbh_gpu_texture_debug_forget(BTBHGPUTexture *texture) {
    free(texture->debug_level0);
    texture->debug_level0 = NULL;
    if (SDL_GetAtomicInt(&btbh_gpu_mip_hash_waiting) <= 0) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_mip_hash_lock);
    uint32_t kept = 0u;
    uint32_t dropped = 0u;
    for (uint32_t index = 0u; index < btbh_gpu_mip_hash_wait_count; ++index) {
        if (btbh_gpu_mip_hash_waits[index].texture == texture) {
            dropped += 1u;
        } else {
            btbh_gpu_mip_hash_waits[kept++] = btbh_gpu_mip_hash_waits[index];
        }
    }
    btbh_gpu_mip_hash_wait_count = kept;
    (void)SDL_AddAtomicInt(&btbh_gpu_mip_hash_waiting, -(int)dropped);
    SDL_UnlockSpinlock(&btbh_gpu_mip_hash_lock);
}

/* One level of one layer blitted from the level above, both sides at least one texel, filtered linearly: SDL's blit
   with the clamped extents (the renderer's blits, since 0.14.1 for the levels below, since 0.40.0 for a whole chain). */
static void btbh_gpu_texture_blit_level(
    SDL_GPUCommandBuffer *command,
    SDL_GPUTexture *texture,
    uint32_t width,
    uint32_t height,
    uint32_t layer,
    uint32_t level
) {
    SDL_GPUBlitInfo blit;
    SDL_zero(blit);
    blit.source.texture = texture;
    blit.source.mip_level = level - 1u;
    blit.source.layer_or_depth_plane = layer;
    blit.source.w = btbh_gpu_texture_level_side(width, level - 1u);
    blit.source.h = btbh_gpu_texture_level_side(height, level - 1u);
    blit.destination.texture = texture;
    blit.destination.mip_level = level;
    blit.destination.layer_or_depth_plane = layer;
    blit.destination.w = btbh_gpu_texture_level_side(width, level);
    blit.destination.h = btbh_gpu_texture_level_side(height, level);
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
    blit.filter = SDL_GPU_FILTER_LINEAR;
    SDL_BlitGPUTexture(command, &blit);
}

/* Whether SDL's Vulkan GenerateMipmaps would blit a level of this chain at zero width or height. */
static bool btbh_gpu_texture_mips_reach_zero(uint32_t width, uint32_t height, uint32_t level_count) {
    for (uint32_t level = 1u; level < level_count && level < 32u; ++level) {
        if ((width >> level) == 0u || (height >> level) == 0u) {
            return true;
        }
    }
    return false;
}

/* Fills a texture's mip chain from its level 0 (every layer). SDL 3.4's Vulkan GenerateMipmaps (release-3.4.2 to
   3.4.22, and SDL's main so far) sizes each level as the base extent shifted right without clamping it to one texel,
   as its D3D12 backend does: in a texture whose sides differ, the levels past the short side's last texel get blits of
   zero height or width (levels 8 and 9 of a 512x128, the 1x1 level of a 2048x1024). Vulkan forbids a destination of
   zero width or height (VUID-vkCmdBlitImage-dstOffsets-12518 and -12519), so what a driver does with them is undefined;
   on this PC's they are left as the memory held them. From 0.14.1 to 0.39.0 those levels were blitted again after
   SDL's, each from the one above, both extents at least one texel. Since 0.40.0, on Vulkan, a texture whose sides
   differ never goes to SDL: every level is blitted here the same way, from the one above (the same vkCmdBlitImage,
   filter and regions SDL records for the levels it sizes right, so the same bytes on this PC: the texture mips smoke
   compares them; each SDL_BlitGPUTexture takes the level above from the sampled layout to the transfer source and
   back, after the barrier that ends the blit before it). Square textures and the other backends (Metal generates
   natively) are SDL's. BTBH_GPU_DEBUG_MIPS (btbh_gpu.h): own takes square textures from SDL too on Vulkan; sdl gives
   every chain to SDL again, then blits the zero-extent levels again, as before 0.40.0; cpu makes the chain on the CPU
   (btbh_gpu_texture_cpu_mips, before this; this runs when it can't). */
static void btbh_gpu_texture_generate_mipmaps(
    SDL_GPUDevice *device,
    SDL_GPUCommandBuffer *command,
    BTBHGPUTexture *resource,
    uint32_t layer_count,
    uint32_t level_count
) {
    SDL_GPUTexture *texture = resource->texture;
    const uint32_t width = resource->width;
    const uint32_t height = resource->height;
    const BTBHGPUMipsMode mode = btbh_gpu_texture_mips_mode();
    const char *driver = SDL_GetGPUDeviceDriver(device);
    const bool vulkan = driver != NULL && SDL_strcmp(driver, "vulkan") == 0;
    if (vulkan && (mode == BTBH_GPU_MIPS_OWN || (mode != BTBH_GPU_MIPS_SDL && width != height))) {
        for (uint32_t layer = 0u; layer < layer_count; ++layer) {
            for (uint32_t level = 1u; level < level_count; ++level) {
                btbh_gpu_texture_blit_level(command, texture, width, height, layer, level);
            }
        }
        resource->mips_made = BTBH_GPU_MIPS_MADE_OWN;
        return;
    }
    SDL_GenerateMipmapsForGPUTexture(command, texture);
    resource->mips_made = BTBH_GPU_MIPS_MADE_SDL;
    if (!vulkan || width == height || !btbh_gpu_texture_mips_reach_zero(width, height, level_count)) {
        return;
    }
    /* (BTBH_GPU_DEBUG_MIPS=sdl: 0.14.1's blits again.) */
    for (uint32_t layer = 0u; layer < layer_count; ++layer) {
        for (uint32_t level = 1u; level < level_count; ++level) {
            if ((width >> level) == 0u || (height >> level) == 0u) {
                btbh_gpu_texture_blit_level(command, texture, width, height, layer, level);
            }
        }
    }
}

/* A texture's upload (since 0.26.1): into the device thread's upload batch (btbh_gpu_internal.h), or a command buffer
   of its own, as before. Sets *copy to the pass to record into; NULL when that failed (SDL's error set; a *command
   set is to be cancelled). */
static BTBHGPUUploadBatchUse btbh_gpu_texture_upload_begin(
    SDL_GPUDevice *device,
    SDL_GPUTransferBuffer *transfer,
    uint32_t staged_bytes,
    SDL_GPUCommandBuffer **command,
    SDL_GPUCopyPass **copy
) {
    *command = NULL;
    const BTBHGPUUploadBatchUse use = btbh_gpu_upload_batch_begin(device, &transfer, 1u, staged_bytes, copy);
    if (use == BTBH_GPU_UPLOAD_OWN) {
        *command = SDL_AcquireGPUCommandBuffer(device);
        *copy = *command != NULL ? SDL_BeginGPUCopyPass(*command) : NULL;
    }
    return use;
}

/* Ends btbh_gpu_texture_upload_begin's upload once recorded: the mips (`level_count` 1: none; with
   BTBH_GPU_DEBUG_MIPS=cpu uploaded in the copy pass), then the batch takes the transfer buffer, or the command buffer is
   submitted with it (false when that failed). Then, with BTBH_GPU_DEBUG_TEXTURE_MIP_HASH, the texture waits for its
   read-back (`updated`, `source`: btbh_gpu_texture_mip_hash_note's). */
static bool btbh_gpu_texture_upload_end(
    SDL_GPUDevice *device,
    BTBHGPUUploadBatchUse use,
    SDL_GPUCommandBuffer *command,
    SDL_GPUCopyPass *copy,
    SDL_GPUTransferBuffer *transfer,
    uint32_t staged_bytes,
    BTBHGPUTexture *resource,
    uint32_t layer_count,
    uint32_t level_count,
    bool updated,
    const char *source
) {
    if (use == BTBH_GPU_UPLOAD_BATCHED) {
        if (level_count > 1u) {
            const uint64_t mips_since = btbh_gpu_load_clock();
            if (!btbh_gpu_texture_cpu_mips(device, copy, resource, layer_count, level_count)) {
                /* (The batch's copy pass ends for the blits; the next upload opens another.) */
                btbh_gpu_texture_generate_mipmaps(
                    device, btbh_gpu_upload_batch_blit_command(device), resource, layer_count, level_count);
            }
            btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_MIPS, mips_since, 0u, 0u);
        }
        btbh_gpu_upload_batch_add(device, BTBH_GPU_UPLOAD_KIND_TEXTURE, &transfer, 1u, staged_bytes);
        btbh_gpu_texture_mip_hash_note(resource, true, updated, source);
        return true;
    }
    const uint64_t cpu_since = level_count > 1u ? btbh_gpu_load_clock() : 0u;
    const bool cpu = level_count > 1u && btbh_gpu_texture_cpu_mips(device, copy, resource, layer_count, level_count);
    if (cpu) {
        btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_MIPS, cpu_since, 0u, 0u);
    }
    SDL_EndGPUCopyPass(copy);
    if (level_count > 1u && !cpu) {
        const uint64_t mips_since = btbh_gpu_load_clock();
        btbh_gpu_texture_generate_mipmaps(device, command, resource, layer_count, level_count);
        btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_MIPS, mips_since, 0u, 0u);
    }
    btbh_gpu_upload_count_own(BTBH_GPU_UPLOAD_KIND_TEXTURE);
    const bool submitted = btbh_gpu_staging_submit(device, command, transfer);
    if (submitted) {
        btbh_gpu_texture_mip_hash_note(resource, false, updated, source);
    }
    return submitted;
}

static bool btbh_gpu_read_file_inline(
    const char *path,
    uint8_t **bytes,
    size_t *size
);

/* (The load log) A texture upload's recording: the time since `since` (0: not timed), the mips recorded meanwhile
   apart. */
static void btbh_gpu_texture_note_upload(uint64_t since, uint64_t mips_before, uint64_t bytes) {
    if (since == 0u) {
        return;
    }
    const uint64_t now = SDL_GetTicksNS();
    const uint64_t mips = btbh_gpu_load_step_total(BTBH_GPU_LOAD_STEP_MIPS) - mips_before;
    const uint64_t elapsed = now > since ? now - since : 0u;
    btbh_gpu_load_step_ns(BTBH_GPU_LOAD_STEP_TEXTURE_UPLOAD, elapsed > mips ? elapsed - mips : 0u, bytes, 0u, false);
}

/* (Since 0.27.0 timed as an image file's read inside a timed load call, BTBH_GPU_LOG_LOADS.) */
static bool btbh_gpu_read_file(
    const char *path,
    uint8_t **bytes,
    size_t *size
) {
    const uint64_t since = btbh_gpu_load_clock();
    const bool read = btbh_gpu_read_file_inline(path, bytes, size);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_READ_IMAGE, since, read ? (uint64_t)*size : 0u, 0u);
    return read;
}

/* The whole file into a malloc'd buffer: false when it can't be opened (SDL's error set), is empty, too big for memory
   or not read whole. (The calling thread's read of a model's image too, btbh_gpu_decode_begin; a worker reads the same
   way in two parts, btbh_gpu_decode_head and btbh_gpu_decode_rest.) */
static bool btbh_gpu_read_file_inline(
    const char *path,
    uint8_t **bytes,
    size_t *size
) {
    SDL_IOStream *stream = SDL_IOFromFile(path, "rb");
    if (stream == NULL) {
        return false;
    }
    const Sint64 length = SDL_GetIOSize(stream);
    if (length <= 0 || (uint64_t) length > (uint64_t) SIZE_MAX) {
        SDL_CloseIO(stream);
        return false;
    }
    uint8_t *data = malloc((size_t) length);
    if (data == NULL) {
        SDL_CloseIO(stream);
        return false;
    }
    const size_t read_count = SDL_ReadIO(
        stream,
        data,
        (size_t) length
    );
    SDL_CloseIO(stream);
    if (read_count != (size_t) length) {
        free(data);
        return false;
    }
    *bytes = data;
    *size = read_count;
    return true;
}

static SDL_GPUFilter btbh_gpu_sampler_filter(
    BTBHGPUTextureFilter filter
) {
    return filter == BTBH_GPU_TEXTURE_FILTER_NEAREST
        ? SDL_GPU_FILTER_NEAREST
        : SDL_GPU_FILTER_LINEAR;
}

static SDL_GPUSamplerAddressMode btbh_gpu_sampler_address(
    BTBHGPUTextureWrap wrap
) {
    switch (wrap) {
        case BTBH_GPU_TEXTURE_WRAP_REPEAT:
            return SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        case BTBH_GPU_TEXTURE_WRAP_MIRROR:
            return SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT;
        case BTBH_GPU_TEXTURE_WRAP_CLAMP:
        default:
            return SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    }
}

BTBHGPUTexture *btbh_gpu_window_texture_create_empty(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    SDL_GPUTextureFormat format,
    SDL_GPUTextureUsageFlags usage,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
) {
    if (
        window == NULL ||
        window->device == NULL ||
        window->device->gpu == NULL ||
        window->device->shutdown ||
        !window->claimed ||
        width == 0u ||
        height == 0u ||
        format == SDL_GPU_TEXTUREFORMAT_INVALID ||
        usage == 0u ||
        report == NULL
    ) {
        return NULL;
    }
    (void)memset(report, 0, sizeof(*report));
    BTBHGPUTexture *resource = calloc(1, sizeof(*resource));
    if (resource == NULL) {
        btbh_gpu_texture_error(
            report,
            "Could not allocate texture resource"
        );
        return NULL;
    }
    resource->owner = window;
    resource->next = window->texture_head;
    if (window->texture_head != NULL) {
        window->texture_head->previous = resource;
    }
    window->texture_head = resource;
    resource->width = width;
    resource->height = height;
    resource->mip_count = 1u;
    resource->format = format;
    resource->color_target =
        (usage & SDL_GPU_TEXTUREUSAGE_COLOR_TARGET) != 0u;

    SDL_GPUTextureCreateInfo texture_info;
    SDL_zero(texture_info);
    texture_info.type = SDL_GPU_TEXTURETYPE_2D;
    texture_info.format = format;
    texture_info.usage = usage;
    texture_info.width = width;
    texture_info.height = height;
    texture_info.layer_count_or_depth = 1u;
    texture_info.num_levels = 1u;
    texture_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    resource->texture = SDL_CreateGPUTexture(
        window->device->gpu,
        &texture_info
    );

    SDL_GPUSamplerCreateInfo sampler_info;
    SDL_zero(sampler_info);
    sampler_info.min_filter = btbh_gpu_sampler_filter(filter);
    sampler_info.mag_filter = btbh_gpu_sampler_filter(filter);
    sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampler_info.address_mode_u = btbh_gpu_sampler_address(wrap);
    sampler_info.address_mode_v = btbh_gpu_sampler_address(wrap);
    sampler_info.address_mode_w = btbh_gpu_sampler_address(wrap);
    resource->sampler = SDL_CreateGPUSampler(
        window->device->gpu,
        &sampler_info
    );
    if (resource->texture == NULL || resource->sampler == NULL) {
        btbh_gpu_texture_error(report, SDL_GetError());
        btbh_gpu_texture_unlink(resource);
        btbh_gpu_texture_release_handles(
            resource,
            window->device->gpu
        );
        free(resource);
        return NULL;
    }
    report->result = BTBH_GPU_OK;
    report->width = width;
    report->height = height;
    report->mip_count = 1u;
    report->message[0] = '\0';
    return resource;
}

BTBHGPUTexture *btbh_gpu_window_render_target_create(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureReport *report
) {
    return btbh_gpu_window_render_target_create_ex(window, width, height, filter, 0u, report);
}

BTBHGPUTexture *btbh_gpu_window_render_target_create_ex(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureFilter filter,
    uint32_t flags,
    BTBHGPUTextureReport *report
) {
    if (
        window == NULL ||
        window->window == NULL ||
        window->device == NULL ||
        window->device->gpu == NULL ||
        report == NULL
    ) {
        return NULL;
    }
    if ((flags & ~(uint32_t)BTBH_GPU_RENDER_TARGET_FRAME_FORMAT) != 0u) {
        (void)memset(report, 0, sizeof(*report));
        report->result = BTBH_GPU_INVALID_ARGUMENT;
        (void)snprintf(report->message, sizeof(report->message), "%s", "Unknown render target flags");
        return NULL;
    }
    /* RFC 0017: a render target is in the target format (the SDR swapchain's, kept from the claim), or with
       BTBH_GPU_RENDER_TARGET_FRAME_FORMAT in the frame format (RGBA16F while HDR is on). Before the claim, the
       swapchain's (as before). */
    SDL_GPUTextureFormat format = window->sdr_format != SDL_GPU_TEXTUREFORMAT_INVALID
        ? window->sdr_format
        : SDL_GetGPUSwapchainTextureFormat(
            window->device->gpu,
            window->window
        );
    if ((flags & (uint32_t)BTBH_GPU_RENDER_TARGET_FRAME_FORMAT) != 0u && window->hdr_active) {
        format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    }
    return btbh_gpu_window_texture_create_empty(
        window,
        width,
        height,
        format,
        SDL_GPU_TEXTUREUSAGE_COLOR_TARGET |
            SDL_GPU_TEXTUREUSAGE_SAMPLER,
        filter,
        BTBH_GPU_TEXTURE_WRAP_CLAMP,
        report
    );
}

static BTBHGPUTexture *btbh_gpu_window_texture_create_rgba8_format_body(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    SDL_GPUTextureFormat format,
    BTBHGPUTextureReport *report
);

/* (Since 0.40.0, RFC 0034: a load call of its own, call=texture, unless inside another; the Mac's n164 maps.) */
static BTBHGPUTexture *btbh_gpu_window_texture_create_rgba8_format(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    SDL_GPUTextureFormat format,
    BTBHGPUTextureReport *report
) {
    BTBHGPULoadScope load_scope;
    btbh_gpu_load_scope_begin(&load_scope, BTBH_GPU_LOAD_CALL_TEXTURE, NULL);
    btbh_gpu_load_scope_window(&load_scope, window);
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_format_body(
        window, pixels, width, height, generate_mipmaps, filter, wrap, format, report);
    btbh_gpu_load_scope_end(&load_scope, texture != NULL);
    return texture;
}

static BTBHGPUTexture *btbh_gpu_window_texture_create_rgba8_format_body(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    SDL_GPUTextureFormat format,
    BTBHGPUTextureReport *report
) {
    if (
        window == NULL ||
        window->device == NULL ||
        window->device->gpu == NULL ||
        window->device->shutdown ||
        !window->claimed ||
        pixels == NULL ||
        width == 0u ||
        height == 0u ||
        report == NULL
    ) {
        return NULL;
    }
    (void)memset(report, 0, sizeof(*report));
    /* 4 for the RGBA8 formats, 1 for a one-channel font atlas (R8). */
    const uint64_t byte_count =
        (uint64_t)width * (uint64_t)height *
        (uint64_t)SDL_GPUTextureFormatTexelBlockSize(format);
    if (byte_count == 0u) {
        btbh_gpu_texture_error(report, "Texture format has no texel size");
        return NULL;
    }
    if (byte_count > UINT32_MAX) {
        btbh_gpu_texture_error(report, "Texture upload exceeds SDL_GPU limits");
        return NULL;
    }
    const uint64_t create_since = btbh_gpu_load_clock();
    BTBHGPUTexture *resource = calloc(1, sizeof(*resource));
    if (resource == NULL) {
        btbh_gpu_texture_error(report, "Could not allocate texture resource");
        return NULL;
    }
    resource->owner = window;
    resource->next = window->texture_head;
    if (window->texture_head != NULL) {
        window->texture_head->previous = resource;
    }
    window->texture_head = resource;
    resource->width = width;
    resource->height = height;
    resource->mip_count = btbh_gpu_texture_levels(
        generate_mipmaps,
        btbh_gpu_texture_mip_count(width, height)
    );
    resource->format = format;

    SDL_GPUTextureCreateInfo texture_info = {0};
    texture_info.type = SDL_GPU_TEXTURETYPE_2D;
    texture_info.format = format;
    texture_info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (resource->mip_count > 1u) {
        texture_info.usage |= SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    }
    texture_info.width = width;
    texture_info.height = height;
    texture_info.layer_count_or_depth = 1u;
    texture_info.num_levels = resource->mip_count;
    texture_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    resource->texture = SDL_CreateGPUTexture(
        window->device->gpu,
        &texture_info
    );

    SDL_GPUSamplerCreateInfo sampler_info = {0};
    sampler_info.min_filter = btbh_gpu_sampler_filter(filter);
    sampler_info.mag_filter = btbh_gpu_sampler_filter(filter);
    sampler_info.mipmap_mode =
        filter == BTBH_GPU_TEXTURE_FILTER_TRILINEAR
            ? SDL_GPU_SAMPLERMIPMAPMODE_LINEAR
            : SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampler_info.address_mode_u = btbh_gpu_sampler_address(wrap);
    sampler_info.address_mode_v = btbh_gpu_sampler_address(wrap);
    sampler_info.address_mode_w = btbh_gpu_sampler_address(wrap);
    sampler_info.max_lod = (float)(resource->mip_count - 1u);
    const uint64_t sampler_since = btbh_gpu_load_clock();
    resource->sampler = SDL_CreateGPUSampler(
        window->device->gpu,
        &sampler_info
    );
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_SAMPLER_CREATE, sampler_since, 0u, 0u);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_TEXTURE_CREATE, create_since, 0u, (uint64_t)width * height);

    const uint64_t upload_since = btbh_gpu_load_clock();
    const uint64_t mips_before = btbh_gpu_load_step_total(BTBH_GPU_LOAD_STEP_MIPS);
    uint32_t staging_offset = 0u;
    SDL_GPUTransferBuffer *transfer = btbh_gpu_staging_acquire(
        window->device->gpu,
        (uint32_t)byte_count,
        &staging_offset
    );
    if (
        resource->texture == NULL ||
        resource->sampler == NULL ||
        transfer == NULL
    ) {
        btbh_gpu_texture_error(report, SDL_GetError());
        if (transfer != NULL) {
            btbh_gpu_staging_abandon(window->device->gpu, transfer);
        }
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }
    void *mapped = SDL_MapGPUTransferBuffer(
        window->device->gpu,
        transfer,
        false
    );
    if (mapped == NULL) {
        btbh_gpu_texture_error(report, SDL_GetError());
        btbh_gpu_staging_abandon(window->device->gpu, transfer);
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }
    (void)memcpy((uint8_t *)mapped + staging_offset, pixels, (size_t)byte_count);
    SDL_UnmapGPUTransferBuffer(window->device->gpu, transfer);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_STAGING_COPY, upload_since, byte_count, 0u);
    /* (BTBH_GPU_DEBUG_MIPS=cpu: kept for the CPU's mips.) */
    btbh_gpu_texture_debug_keep(resource, 0u, pixels);

    /* (Since 0.26.1 into the device thread's upload batch, btbh_gpu_texture_upload_end.) */
    SDL_GPUCommandBuffer *command = NULL;
    SDL_GPUCopyPass *copy = NULL;
    const BTBHGPUUploadBatchUse use =
        btbh_gpu_texture_upload_begin(window->device->gpu, transfer, (uint32_t)byte_count, &command, &copy);
    if (copy == NULL) {
        btbh_gpu_texture_error(report, SDL_GetError());
        if (command != NULL) {
            (void)SDL_CancelGPUCommandBuffer(command);
        }
        btbh_gpu_staging_abandon(window->device->gpu, transfer);
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }
    SDL_GPUTextureTransferInfo source = {0};
    source.transfer_buffer = transfer;
    source.offset = staging_offset;
    source.pixels_per_row = width;
    source.rows_per_layer = height;
    SDL_GPUTextureRegion destination = {0};
    destination.texture = resource->texture;
    destination.w = width;
    destination.h = height;
    destination.d = 1u;
    SDL_UploadToGPUTexture(copy, &source, &destination, false);
    const bool submitted = btbh_gpu_texture_upload_end(
        window->device->gpu, use, command, copy, transfer, (uint32_t)byte_count, resource, 1u, resource->mip_count,
        false, "pixels");
    btbh_gpu_texture_note_upload(upload_since, mips_before, byte_count);
    if (!submitted) {
        btbh_gpu_texture_error(report, SDL_GetError());
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }
    report->result = BTBH_GPU_OK;
    report->width = width;
    report->height = height;
    report->mip_count = resource->mip_count;
    return resource;
}

BTBHGPUTexture *btbh_gpu_window_texture_create_rgba8(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
) {
    return btbh_gpu_window_texture_create_rgba8_format(
        window,
        pixels,
        width,
        height,
        0u,
        filter,
        wrap,
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        report
    );
}

BTBHGPUTexture *btbh_gpu_window_texture_create_r8(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
) {
    return btbh_gpu_window_texture_create_rgba8_format(
        window,
        pixels,
        width,
        height,
        0u,
        filter,
        wrap,
        SDL_GPU_TEXTUREFORMAT_R8_UNORM,
        report
    );
}

BTBHGPUTexture *btbh_gpu_window_texture_create_rgba8_ex(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureColorSpace color_space,
    BTBHGPUTextureReport *report
) {
    return btbh_gpu_window_texture_create_rgba8_format(
        window,
        pixels,
        width,
        height,
        generate_mipmaps,
        filter,
        wrap,
        color_space == BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB
            ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB
            : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        report
    );
}

/* The renderer's own textures (font atlases, scene fallbacks, the grey ramp, the SMAA lookup): the same creates, whose
   load lines print origin=renderer (since 0.40.0's review; a host's print origin=host). */
BTBHGPUTexture *btbh_gpu_renderer_texture_create_rgba8(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
) {
    btbh_gpu_load_renderer_depth += 1u;
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8(window, pixels, width, height, filter, wrap, report);
    btbh_gpu_load_renderer_depth -= 1u;
    return texture;
}

BTBHGPUTexture *btbh_gpu_renderer_texture_create_r8(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
) {
    btbh_gpu_load_renderer_depth += 1u;
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_r8(window, pixels, width, height, filter, wrap, report);
    btbh_gpu_load_renderer_depth -= 1u;
    return texture;
}

BTBHGPUTexture *btbh_gpu_renderer_texture_array_create_rgba8(
    BTBHGPUWindow *window,
    const uint8_t *const *layer_pixels,
    uint32_t width,
    uint32_t height,
    uint32_t layer_count,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureColorSpace color_space,
    BTBHGPUTextureReport *report
) {
    btbh_gpu_load_renderer_depth += 1u;
    BTBHGPUTexture *texture = btbh_gpu_window_texture_array_create_rgba8_ex(
        window, layer_pixels, width, height, layer_count, generate_mipmaps, filter, wrap, color_space, report);
    btbh_gpu_load_renderer_depth -= 1u;
    return texture;
}

/* btbh_gpu_texture_update_rgba8 and _ex (since 0.40.0 with BTBH_GPU_TEXTURE_UPDATE_BATCHED: into the upload batch,
   never cycled; RFC 0034). Only an RGBA8 or RGBA8 sRGB texture is updated (since 0.40.0's review; until then any format
   but R8 was taken, a render target's BGRA8 or RGBA16F among them, and the copy read 4 bytes a texel into it). */
static BTBHGPUResult btbh_gpu_texture_update_rgba8_body(
    BTBHGPUTexture *texture,
    const uint8_t *pixels,
    uint32_t x,
    uint32_t y,
    uint32_t width,
    uint32_t height,
    uint32_t flags
) {
    if (texture == NULL || texture->owner == NULL ||
        texture->owner->device == NULL || texture->owner->device->shutdown ||
        (texture->format != SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM &&
            texture->format != SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB) ||
        btbh_gpu_texture_is_array(texture) ||
        btbh_gpu_texture_is_heightfield(texture) ||
        pixels == NULL || width == 0u || height == 0u ||
        x > texture->width || width > texture->width - x ||
        y > texture->height || height > texture->height - y ||
        (flags & ~(uint32_t)BTBH_GPU_TEXTURE_UPDATE_BATCHED) != 0u) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    const bool batched = (flags & BTBH_GPU_TEXTURE_UPDATE_BATCHED) != 0u;
    btbh_gpu_load_note_texture_update();

    SDL_GPUDevice *device = texture->owner->device->gpu;
    const uint32_t byte_count = width * height * 4u;
    const uint64_t upload_since = btbh_gpu_load_clock();
    const uint64_t mips_before = btbh_gpu_load_step_total(BTBH_GPU_LOAD_STEP_MIPS);
    uint32_t staging_offset = 0u;
    SDL_GPUTransferBuffer *transfer = btbh_gpu_staging_acquire(device, byte_count, &staging_offset);
    if (transfer == NULL) {
        return BTBH_GPU_DEVICE_FAILURE;
    }
    void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    if (mapped == NULL) {
        btbh_gpu_staging_abandon(device, transfer);
        return BTBH_GPU_DEVICE_FAILURE;
    }
    memcpy((uint8_t *)mapped + staging_offset, pixels, byte_count);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_STAGING_COPY, upload_since, byte_count, 0u);
    /* (BTBH_GPU_DEBUG_MIPS=cpu: into the kept level 0, for the CPU's mips; the read-back's line names the region.) */
    btbh_gpu_texture_debug_keep_rect(texture, pixels, x, y, width, height);
    char update_source[64] = "update";
    if (texture->mip_count > 1u && btbh_gpu_texture_mip_hash_on()) {
        (void)snprintf(update_source, sizeof(update_source), "update %u,%u %ux%u%s", x, y, width, height,
            batched ? " batched" : "");
    }

    SDL_GPUTextureTransferInfo source = {0};
    source.transfer_buffer = transfer;
    source.offset = staging_offset;
    source.pixels_per_row = width;
    source.rows_per_layer = height;
    SDL_GPUTextureRegion destination = {0};
    destination.texture = texture->texture;
    destination.x = x;
    destination.y = y;
    destination.w = width;
    destination.h = height;
    destination.d = 1;
    if (batched) {
        /* Into the batch on the device's thread (a command buffer of its own elsewhere), as a create's upload, with the
           whole mip chain blitted from level 0; never cycled, so SDL makes no second image (SDL's barriers order it
           after the frames submitted before it). */
        SDL_GPUCommandBuffer *command = NULL;
        SDL_GPUCopyPass *copy = NULL;
        const BTBHGPUUploadBatchUse use =
            btbh_gpu_texture_upload_begin(device, transfer, byte_count, &command, &copy);
        if (copy == NULL) {
            if (command != NULL) {
                (void)SDL_CancelGPUCommandBuffer(command);
            }
            btbh_gpu_staging_abandon(device, transfer);
            return BTBH_GPU_DEVICE_FAILURE;
        }
        SDL_UploadToGPUTexture(copy, &source, &destination, false);
        const bool recorded = btbh_gpu_texture_upload_end(
            device, use, command, copy, transfer, byte_count, texture, 1u, texture->mip_count, true, update_source);
        btbh_gpu_texture_note_upload(upload_since, mips_before, byte_count);
        return recorded ? BTBH_GPU_OK : BTBH_GPU_DEVICE_FAILURE;
    }

    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    if (command == NULL) {
        btbh_gpu_staging_abandon(device, transfer);
        return BTBH_GPU_DEVICE_FAILURE;
    }
    SDL_GPUCopyPass *copy_pass = SDL_BeginGPUCopyPass(command);
    const bool full_overwrite =
        x == 0u && y == 0u && width == texture->width && height == texture->height;
    SDL_UploadToGPUTexture(copy_pass, &source, &destination, full_overwrite);
    const uint64_t cpu_since = texture->mip_count > 1u ? btbh_gpu_load_clock() : 0u;
    const bool cpu = texture->mip_count > 1u &&
        btbh_gpu_texture_cpu_mips(device, copy_pass, texture, 1u, texture->mip_count);
    if (cpu) {
        btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_MIPS, cpu_since, 0u, 0u);
    }
    SDL_EndGPUCopyPass(copy_pass);
    if (texture->mip_count > 1u && !cpu) {
        const uint64_t mips_since = btbh_gpu_load_clock();
        btbh_gpu_texture_generate_mipmaps(device, command, texture, 1u, texture->mip_count);
        btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_MIPS, mips_since, 0u, 0u);
    }
    /* (An update stays a submission of its own: a host may stream them, 0.26.1's upload batching.) */
    btbh_gpu_upload_count_own(BTBH_GPU_UPLOAD_KIND_OTHER);
    const bool submitted = btbh_gpu_staging_submit(device, command, transfer);
    btbh_gpu_texture_note_upload(upload_since, mips_before, byte_count);
    if (submitted) {
        btbh_gpu_texture_mip_hash_note(texture, false, true, update_source);
    }
    return submitted ? BTBH_GPU_OK : BTBH_GPU_DEVICE_FAILURE;
}

/* (Since 0.40.0, unless inside another load call: a batched update is a load call of its own, call=texture with
   update=1; an update without the flag, a host's streamed texture, prints a call=texture_stream line at level 2 only
   and isn't summed, so a texture streamed every few frames doesn't print the sums at each frame start.) */
static BTBHGPUResult btbh_gpu_texture_update_rgba8_logged(
    BTBHGPUTexture *texture,
    const uint8_t *pixels,
    uint32_t x,
    uint32_t y,
    uint32_t width,
    uint32_t height,
    uint32_t flags
) {
    const bool streamed = (flags & BTBH_GPU_TEXTURE_UPDATE_BATCHED) == 0u;
    if (streamed && btbh_gpu_load_log_level() < 2u) {
        return btbh_gpu_texture_update_rgba8_body(texture, pixels, x, y, width, height, flags);
    }
    BTBHGPULoadScope load_scope;
    btbh_gpu_load_scope_begin(&load_scope, BTBH_GPU_LOAD_CALL_TEXTURE, NULL);
    btbh_gpu_load_scope_window(&load_scope, texture != NULL ? texture->owner : NULL);
    if (load_scope.timed) {
        load_scope.line_only = streamed;
    }
    const BTBHGPUResult result = btbh_gpu_texture_update_rgba8_body(texture, pixels, x, y, width, height, flags);
    btbh_gpu_load_scope_end(&load_scope, result == BTBH_GPU_OK);
    return result;
}

BTBHGPUResult btbh_gpu_texture_update_rgba8(
    BTBHGPUTexture *texture,
    const uint8_t *pixels,
    uint32_t x,
    uint32_t y,
    uint32_t width,
    uint32_t height
) {
    return btbh_gpu_texture_update_rgba8_logged(texture, pixels, x, y, width, height, 0u);
}

BTBHGPUResult btbh_gpu_texture_update_rgba8_ex(
    BTBHGPUTexture *texture,
    const uint8_t *pixels,
    uint32_t x,
    uint32_t y,
    uint32_t width,
    uint32_t height,
    uint32_t flags
) {
    return btbh_gpu_texture_update_rgba8_logged(texture, pixels, x, y, width, height, flags);
}

BTBHGPUTexture *btbh_gpu_window_texture_create_rgba8_mipmapped(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
) {
    return btbh_gpu_window_texture_create_rgba8_format(
        window,
        pixels,
        width,
        height,
        1u,
        filter,
        wrap,
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        report
    );
}

bool btbh_gpu_texture_decode_memory_rgba8(
    const uint8_t *encoded,
    size_t encoded_size,
    uint8_t **pixels,
    uint32_t *width,
    uint32_t *height
) {
    if (pixels == NULL || width == NULL || height == NULL) {
        return false;
    }
    *pixels = NULL;
    *width = 0u;
    *height = 0u;
    if (
        encoded == NULL ||
        encoded_size == 0u ||
        encoded_size > (size_t)INT_MAX
    ) {
        return false;
    }
    int decoded_width = 0;
    int decoded_height = 0;
    int channels = 0;
    const uint64_t decode_since = btbh_gpu_load_clock();
    stbi_uc *decoded = stbi_load_from_memory(
        encoded,
        (int)encoded_size,
        &decoded_width,
        &decoded_height,
        &channels,
        4
    );
    btbh_gpu_load_step(btbh_gpu_load_decode_step(encoded, encoded_size), decode_since, encoded_size,
        decoded != NULL && decoded_width > 0 && decoded_height > 0 ? (uint64_t)decoded_width * (uint64_t)decoded_height
                                                                    : 0u);
    if (
        decoded == NULL ||
        decoded_width <= 0 ||
        decoded_height <= 0
    ) {
        stbi_image_free(decoded);
        return false;
    }
    const uint64_t byte_count =
        (uint64_t)(uint32_t)decoded_width *
        (uint64_t)(uint32_t)decoded_height *
        UINT64_C(4);
    if (byte_count > SIZE_MAX) {
        stbi_image_free(decoded);
        return false;
    }
    const uint64_t copy_since = btbh_gpu_load_clock();
    uint8_t *copy = malloc((size_t)byte_count);
    if (copy == NULL) {
        stbi_image_free(decoded);
        return false;
    }
    (void)memcpy(copy, decoded, (size_t)byte_count);
    stbi_image_free(decoded);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_CONVERT, copy_since, byte_count, 0u);
    *pixels = copy;
    *width = (uint32_t)decoded_width;
    *height = (uint32_t)decoded_height;
    return true;
}

static BTBHGPUTexture *btbh_gpu_window_texture_load_memory_format_body(
    BTBHGPUWindow *window,
    const uint8_t *encoded,
    size_t encoded_size,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    SDL_GPUTextureFormat format,
    BTBHGPUTextureReport *report
);

/* (Since 0.27.0 a load call of the load log, BTBH_GPU_LOG_LOADS.) */
BTBHGPUTexture *btbh_gpu_window_texture_load_memory_format(
    BTBHGPUWindow *window,
    const uint8_t *encoded,
    size_t encoded_size,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    SDL_GPUTextureFormat format,
    BTBHGPUTextureReport *report
) {
    BTBHGPULoadScope load_scope;
    btbh_gpu_load_scope_begin(&load_scope, BTBH_GPU_LOAD_CALL_TEXTURE, NULL);
    btbh_gpu_load_scope_window(&load_scope, window);
    BTBHGPUTexture *texture = btbh_gpu_window_texture_load_memory_format_body(
        window, encoded, encoded_size, generate_mipmaps, filter, wrap, format, report);
    btbh_gpu_load_scope_end(&load_scope, texture != NULL);
    return texture;
}

static BTBHGPUTexture *btbh_gpu_window_texture_load_memory_format_body(
    BTBHGPUWindow *window,
    const uint8_t *encoded,
    size_t encoded_size,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    SDL_GPUTextureFormat format,
    BTBHGPUTextureReport *report
) {
    if (
        encoded == NULL ||
        encoded_size == 0u ||
        encoded_size > (size_t)INT_MAX ||
        report == NULL
    ) {
        return NULL;
    }
    int width = 0;
    int height = 0;
    int channels = 0;
    const uint64_t decode_since = btbh_gpu_load_clock();
    stbi_uc *pixels = stbi_load_from_memory(
        encoded,
        (int)encoded_size,
        &width,
        &height,
        &channels,
        4
    );
    btbh_gpu_load_step(btbh_gpu_load_decode_step(encoded, encoded_size), decode_since, encoded_size,
        pixels != NULL && width > 0 && height > 0 ? (uint64_t)width * (uint64_t)height : 0u);
    if (pixels == NULL || width <= 0 || height <= 0) {
        btbh_gpu_texture_error(report, stbi_failure_reason());
        stbi_image_free(pixels);
        return NULL;
    }
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_format(
        window,
        pixels,
        (uint32_t)width,
        (uint32_t)height,
        generate_mipmaps,
        filter,
        wrap,
        format,
        report
    );
    stbi_image_free(pixels);
    return texture;
}

BTBHGPUTexture *btbh_gpu_window_texture_load_memory(
    BTBHGPUWindow *window,
    const uint8_t *encoded,
    size_t encoded_size,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
) {
    return btbh_gpu_window_texture_load_memory_format(
        window,
        encoded,
        encoded_size,
        0u,
        filter,
        wrap,
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        report
    );
}

static BTBHGPUTexture *btbh_gpu_window_texture_load_format_body(
    BTBHGPUWindow *window,
    const char *path,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    SDL_GPUTextureFormat format,
    BTBHGPUTextureReport *report
);

/* (Since 0.27.0 a load call of the load log, BTBH_GPU_LOG_LOADS.) */
BTBHGPUTexture *btbh_gpu_window_texture_load_format(
    BTBHGPUWindow *window,
    const char *path,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    SDL_GPUTextureFormat format,
    BTBHGPUTextureReport *report
) {
    BTBHGPULoadScope load_scope;
    btbh_gpu_load_scope_begin(&load_scope, BTBH_GPU_LOAD_CALL_TEXTURE, path);
    btbh_gpu_load_scope_window(&load_scope, window);
    BTBHGPUTexture *texture = btbh_gpu_window_texture_load_format_body(
        window, path, generate_mipmaps, filter, wrap, format, report);
    btbh_gpu_load_scope_end(&load_scope, texture != NULL);
    return texture;
}

static BTBHGPUTexture *btbh_gpu_window_texture_load_format_body(
    BTBHGPUWindow *window,
    const char *path,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    SDL_GPUTextureFormat format,
    BTBHGPUTextureReport *report
) {
    if (
        window == NULL ||
        window->device == NULL ||
        window->device->gpu == NULL ||
        window->device->shutdown ||
        !window->claimed ||
        path == NULL ||
        report == NULL
    ) {
        return NULL;
    }
    memset(report, 0, sizeof(*report));

    uint8_t *encoded = NULL;
    size_t encoded_size = 0u;
    if (!btbh_gpu_read_file(path, &encoded, &encoded_size)) {
        btbh_gpu_texture_error(report, SDL_GetError());
        return NULL;
    }
    if (encoded_size > (size_t) INT_MAX) {
        free(encoded);
        btbh_gpu_texture_error(report, "Texture file is too large");
        return NULL;
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    btbh_gpu_load_decoded_source(path, 0u);
    const uint64_t decode_since = btbh_gpu_load_clock();
    const BTBHGPULoadStep decode_step = decode_since != 0u
        ? btbh_gpu_load_decode_step(encoded, encoded_size)
        : BTBH_GPU_LOAD_STEP_DECODE_OTHER;
    stbi_uc *pixels = stbi_load_from_memory(
        encoded,
        (int) encoded_size,
        &width,
        &height,
        &channels,
        4
    );
    btbh_gpu_load_step(decode_step, decode_since, encoded_size,
        pixels != NULL && width > 0 && height > 0 ? (uint64_t)width * (uint64_t)height : 0u);
    free(encoded);
    if (pixels == NULL || width <= 0 || height <= 0) {
        btbh_gpu_texture_error(report, stbi_failure_reason());
        stbi_image_free(pixels);
        return NULL;
    }

    const uint64_t byte_count =
        (uint64_t) (uint32_t) width *
        (uint64_t) (uint32_t) height *
        UINT64_C(4);
    if (byte_count > UINT32_MAX) {
        stbi_image_free(pixels);
        btbh_gpu_texture_error(report, "Texture upload exceeds SDL_GPU limits");
        return NULL;
    }

    const uint64_t create_since = btbh_gpu_load_clock();
    BTBHGPUTexture *resource = calloc(1, sizeof(*resource));
    if (resource == NULL) {
        stbi_image_free(pixels);
        btbh_gpu_texture_error(report, "Could not allocate texture resource");
        return NULL;
    }
    resource->owner = window;
    resource->next = window->texture_head;
    if (window->texture_head != NULL) {
        window->texture_head->previous = resource;
    }
    window->texture_head = resource;
    resource->width = (uint32_t) width;
    resource->height = (uint32_t) height;
    resource->mip_count = btbh_gpu_texture_levels(
        generate_mipmaps,
        btbh_gpu_texture_mip_count(resource->width, resource->height)
    );
    resource->format = format;

    SDL_GPUTextureCreateInfo texture_info = {0};
    texture_info.type = SDL_GPU_TEXTURETYPE_2D;
    texture_info.format = format;
    texture_info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (resource->mip_count > 1u) {
        texture_info.usage |= SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    }
    texture_info.width = resource->width;
    texture_info.height = resource->height;
    texture_info.layer_count_or_depth = 1u;
    texture_info.num_levels = resource->mip_count;
    texture_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    resource->texture = SDL_CreateGPUTexture(
        window->device->gpu,
        &texture_info
    );

    SDL_GPUSamplerCreateInfo sampler_info = {0};
    sampler_info.min_filter = btbh_gpu_sampler_filter(filter);
    sampler_info.mag_filter = btbh_gpu_sampler_filter(filter);
    sampler_info.mipmap_mode =
        filter == BTBH_GPU_TEXTURE_FILTER_TRILINEAR
            ? SDL_GPU_SAMPLERMIPMAPMODE_LINEAR
            : SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampler_info.address_mode_u = btbh_gpu_sampler_address(wrap);
    sampler_info.address_mode_v = btbh_gpu_sampler_address(wrap);
    sampler_info.address_mode_w = btbh_gpu_sampler_address(wrap);
    sampler_info.max_lod = (float) (resource->mip_count - 1u);
    const uint64_t sampler_since = btbh_gpu_load_clock();
    resource->sampler = SDL_CreateGPUSampler(
        window->device->gpu,
        &sampler_info
    );
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_SAMPLER_CREATE, sampler_since, 0u, 0u);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_TEXTURE_CREATE, create_since, 0u, (uint64_t)resource->width * resource->height);

    const uint64_t upload_since = btbh_gpu_load_clock();
    const uint64_t mips_before = btbh_gpu_load_step_total(BTBH_GPU_LOAD_STEP_MIPS);
    uint32_t staging_offset = 0u;
    SDL_GPUTransferBuffer *transfer = btbh_gpu_staging_acquire(
        window->device->gpu,
        (uint32_t) byte_count,
        &staging_offset
    );
    if (
        resource->texture == NULL ||
        resource->sampler == NULL ||
        transfer == NULL
    ) {
        btbh_gpu_texture_error(report, SDL_GetError());
        stbi_image_free(pixels);
        if (transfer != NULL) {
            btbh_gpu_staging_abandon(window->device->gpu, transfer);
        }
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }

    void *mapped = SDL_MapGPUTransferBuffer(
        window->device->gpu,
        transfer,
        false
    );
    if (mapped == NULL) {
        btbh_gpu_texture_error(report, SDL_GetError());
        stbi_image_free(pixels);
        btbh_gpu_staging_abandon(window->device->gpu, transfer);
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }
    memcpy((uint8_t *)mapped + staging_offset, pixels, (size_t) byte_count);
    SDL_UnmapGPUTransferBuffer(window->device->gpu, transfer);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_STAGING_COPY, upload_since, byte_count, 0u);
    /* (BTBH_GPU_DEBUG_MIPS=cpu: kept for the CPU's mips.) */
    btbh_gpu_texture_debug_keep(resource, 0u, pixels);
    stbi_image_free(pixels);

    /* (Since 0.26.1 into the device thread's upload batch, btbh_gpu_texture_upload_end.) */
    SDL_GPUCommandBuffer *command = NULL;
    SDL_GPUCopyPass *copy = NULL;
    const BTBHGPUUploadBatchUse use =
        btbh_gpu_texture_upload_begin(window->device->gpu, transfer, (uint32_t)byte_count, &command, &copy);
    if (copy == NULL) {
        btbh_gpu_texture_error(report, SDL_GetError());
        if (command != NULL) {
            (void) SDL_CancelGPUCommandBuffer(command);
        }
        btbh_gpu_staging_abandon(window->device->gpu, transfer);
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }

    SDL_GPUTextureTransferInfo source = {0};
    source.transfer_buffer = transfer;
    source.offset = staging_offset;
    source.pixels_per_row = resource->width;
    source.rows_per_layer = resource->height;
    SDL_GPUTextureRegion destination = {0};
    destination.texture = resource->texture;
    destination.w = resource->width;
    destination.h = resource->height;
    destination.d = 1u;
    SDL_UploadToGPUTexture(copy, &source, &destination, false);
    const bool submitted = btbh_gpu_texture_upload_end(
        window->device->gpu, use, command, copy, transfer, (uint32_t)byte_count, resource, 1u, resource->mip_count,
        false, path);
    btbh_gpu_texture_note_upload(upload_since, mips_before, byte_count);
    if (!submitted) {
        btbh_gpu_texture_error(report, SDL_GetError());
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }

    report->result = BTBH_GPU_OK;
    report->width = resource->width;
    report->height = resource->height;
    report->mip_count = resource->mip_count;
    return resource;
}

BTBHGPUTexture *btbh_gpu_window_texture_load(
    BTBHGPUWindow *window,
    const char *path,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
) {
    return btbh_gpu_window_texture_load_ex(
        window,
        path,
        generate_mipmaps,
        filter,
        wrap,
        BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
        report
    );
}

BTBHGPUTexture *btbh_gpu_window_texture_load_ex(
    BTBHGPUWindow *window,
    const char *path,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureColorSpace color_space,
    BTBHGPUTextureReport *report
) {
    return btbh_gpu_window_texture_load_format(
        window,
        path,
        generate_mipmaps,
        filter,
        wrap,
        color_space == BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB
            ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB
            : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        report
    );
}

/* ------------------------------------------------------------------- 2D array textures (RFC 0001, RFC 0009) */

static void btbh_gpu_texture_refuse(
    BTBHGPUTextureReport *report,
    BTBHGPUResult result,
    const char *format,
    ...
) {
    report->result = result;
    va_list arguments;
    va_start(arguments, format);
    (void)vsnprintf(report->message, sizeof(report->message), format, arguments);
    va_end(arguments);
}

static BTBHGPUTexture *btbh_gpu_window_texture_array_create_rgba8_body(
    BTBHGPUWindow *window,
    const uint8_t *const *layer_pixels,
    uint32_t width,
    uint32_t height,
    uint32_t layer_count,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureColorSpace color_space,
    BTBHGPUTextureReport *report
);

/* (Since 0.40.0 a load call of its own, call=texture, unless inside another.) */
BTBHGPUTexture *btbh_gpu_window_texture_array_create_rgba8_ex(
    BTBHGPUWindow *window,
    const uint8_t *const *layer_pixels,
    uint32_t width,
    uint32_t height,
    uint32_t layer_count,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureColorSpace color_space,
    BTBHGPUTextureReport *report
) {
    BTBHGPULoadScope load_scope;
    btbh_gpu_load_scope_begin(&load_scope, BTBH_GPU_LOAD_CALL_TEXTURE, NULL);
    btbh_gpu_load_scope_window(&load_scope, window);
    BTBHGPUTexture *texture = btbh_gpu_window_texture_array_create_rgba8_body(window, layer_pixels, width, height,
        layer_count, generate_mipmaps, filter, wrap, color_space, report);
    btbh_gpu_load_scope_end(&load_scope, texture != NULL);
    return texture;
}

static BTBHGPUTexture *btbh_gpu_window_texture_array_create_rgba8_body(
    BTBHGPUWindow *window,
    const uint8_t *const *layer_pixels,
    uint32_t width,
    uint32_t height,
    uint32_t layer_count,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureColorSpace color_space,
    BTBHGPUTextureReport *report
) {
    if (report == NULL) {
        return NULL;
    }
    (void)memset(report, 0, sizeof(*report));
    if (window == NULL || window->device == NULL || window->device->gpu == NULL || window->device->shutdown ||
        !window->claimed) {
        btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT,
            "Texture array: the window has no device (not claimed, or shut down)");
        return NULL;
    }
    if (layer_pixels == NULL) {
        btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT, "Texture array: layer_pixels is NULL");
        return NULL;
    }
    if (width == 0u || height == 0u) {
        btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT,
            "Texture array: width and height must be above 0 (%ux%u)", width, height);
        return NULL;
    }
    if (layer_count == 0u || layer_count > BTBH_GPU_TEXTURE_ARRAY_MAX_LAYERS) {
        btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT,
            "Texture array: layer_count must be 1..%u (%u)", BTBH_GPU_TEXTURE_ARRAY_MAX_LAYERS, layer_count);
        return NULL;
    }
    if ((uint32_t)filter > (uint32_t)BTBH_GPU_TEXTURE_FILTER_TRILINEAR ||
        (uint32_t)wrap > (uint32_t)BTBH_GPU_TEXTURE_WRAP_MIRROR ||
        (uint32_t)color_space > (uint32_t)BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB) {
        btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT,
            "Texture array: unknown filter, wrap or colour space (%u, %u, %u)", (uint32_t)filter, (uint32_t)wrap,
            (uint32_t)color_space);
        return NULL;
    }
    for (uint32_t layer = 0u; layer < layer_count; ++layer) {
        if (layer_pixels[layer] == NULL) {
            btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT, "Texture array: layer %u's pixels are NULL",
                layer);
            return NULL;
        }
    }
    const uint64_t layer_bytes = (uint64_t)width * (uint64_t)height * 4u;
    const uint64_t byte_count = layer_bytes * (uint64_t)layer_count;
    if (byte_count > UINT32_MAX) {
        btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT,
            "Texture array: %ux%u x %u layers is more than SDL_GPU uploads at once (4 GiB)", width, height,
            layer_count);
        return NULL;
    }
    SDL_GPUDevice *device = window->device->gpu;
    const SDL_GPUTextureFormat format = color_space == BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB
        ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB
        : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    const uint32_t mip_count = btbh_gpu_texture_levels(generate_mipmaps, btbh_gpu_texture_mip_count(width, height));
    /* COLOR_TARGET only for the mips' blits, as for the 2D textures: an array is never a render target. */
    SDL_GPUTextureUsageFlags usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (mip_count > 1u) {
        usage |= SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    }
    if (!SDL_GPUTextureSupportsFormat(device, format, SDL_GPU_TEXTURETYPE_2D_ARRAY, usage)) {
        btbh_gpu_texture_refuse(report, BTBH_GPU_MISSING_CAPABILITY,
            "Texture array: this device can't sample a 2D array of RGBA8 (%s)%s",
            color_space == BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB ? "sRGB" : "linear",
            mip_count > 1u ? " with mips" : "");
        return NULL;
    }
    BTBHGPUTexture *resource = calloc(1, sizeof(*resource));
    if (resource == NULL) {
        btbh_gpu_texture_error(report, "Could not allocate texture resource");
        return NULL;
    }
    resource->owner = window;
    resource->next = window->texture_head;
    if (window->texture_head != NULL) {
        window->texture_head->previous = resource;
    }
    window->texture_head = resource;
    resource->width = width;
    resource->height = height;
    resource->mip_count = mip_count;
    resource->layer_count = layer_count;
    resource->format = format;

    SDL_GPUTextureCreateInfo texture_info = {0};
    texture_info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
    texture_info.format = format;
    texture_info.usage = usage;
    texture_info.width = width;
    texture_info.height = height;
    texture_info.layer_count_or_depth = layer_count;
    texture_info.num_levels = mip_count;
    texture_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    const uint64_t create_since = btbh_gpu_load_clock();
    resource->texture = SDL_CreateGPUTexture(device, &texture_info);

    SDL_GPUSamplerCreateInfo sampler_info = {0};
    sampler_info.min_filter = btbh_gpu_sampler_filter(filter);
    sampler_info.mag_filter = btbh_gpu_sampler_filter(filter);
    sampler_info.mipmap_mode =
        filter == BTBH_GPU_TEXTURE_FILTER_TRILINEAR
            ? SDL_GPU_SAMPLERMIPMAPMODE_LINEAR
            : SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampler_info.address_mode_u = btbh_gpu_sampler_address(wrap);
    sampler_info.address_mode_v = btbh_gpu_sampler_address(wrap);
    sampler_info.address_mode_w = btbh_gpu_sampler_address(wrap);
    sampler_info.max_lod = (float)(mip_count - 1u);
    const uint64_t sampler_since = btbh_gpu_load_clock();
    resource->sampler = SDL_CreateGPUSampler(device, &sampler_info);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_SAMPLER_CREATE, sampler_since, 0u, 0u);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_TEXTURE_CREATE, create_since, 0u, (uint64_t)width * height * layer_count);

    const uint64_t upload_since = btbh_gpu_load_clock();
    const uint64_t mips_before = btbh_gpu_load_step_total(BTBH_GPU_LOAD_STEP_MIPS);
    uint32_t staging_offset = 0u;
    SDL_GPUTransferBuffer *transfer = btbh_gpu_staging_acquire(device, (uint32_t)byte_count, &staging_offset);
    if (resource->texture == NULL || resource->sampler == NULL || transfer == NULL) {
        btbh_gpu_texture_error(report, SDL_GetError());
        if (transfer != NULL) {
            btbh_gpu_staging_abandon(device, transfer);
        }
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }
    uint8_t *mapped = (uint8_t *)SDL_MapGPUTransferBuffer(device, transfer, false);
    if (mapped == NULL) {
        btbh_gpu_texture_error(report, SDL_GetError());
        btbh_gpu_staging_abandon(device, transfer);
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }
    for (uint32_t layer = 0u; layer < layer_count; ++layer) {
        (void)memcpy(mapped + staging_offset + (size_t)layer_bytes * layer, layer_pixels[layer], (size_t)layer_bytes);
        /* (BTBH_GPU_DEBUG_MIPS=cpu: kept for the CPU's mips.) */
        btbh_gpu_texture_debug_keep(resource, layer, layer_pixels[layer]);
    }
    SDL_UnmapGPUTransferBuffer(device, transfer);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_STAGING_COPY, upload_since, byte_count, 0u);

    /* (Since 0.26.1 into the device thread's upload batch, btbh_gpu_texture_upload_end.) */
    SDL_GPUCommandBuffer *command = NULL;
    SDL_GPUCopyPass *copy = NULL;
    const BTBHGPUUploadBatchUse use =
        btbh_gpu_texture_upload_begin(device, transfer, (uint32_t)byte_count, &command, &copy);
    if (copy == NULL) {
        btbh_gpu_texture_error(report, SDL_GetError());
        if (command != NULL) {
            (void)SDL_CancelGPUCommandBuffer(command);
        }
        btbh_gpu_staging_abandon(device, transfer);
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }
    /* One upload per layer, in one copy pass; then every layer's mips in one go (SDL blits each layer's chain). */
    for (uint32_t layer = 0u; layer < layer_count; ++layer) {
        SDL_GPUTextureTransferInfo source = {0};
        source.transfer_buffer = transfer;
        source.offset = staging_offset + (uint32_t)(layer_bytes * layer);
        source.pixels_per_row = width;
        source.rows_per_layer = height;
        SDL_GPUTextureRegion destination = {0};
        destination.texture = resource->texture;
        destination.layer = layer;
        destination.w = width;
        destination.h = height;
        destination.d = 1u;
        SDL_UploadToGPUTexture(copy, &source, &destination, false);
    }
    const bool submitted = btbh_gpu_texture_upload_end(
        device, use, command, copy, transfer, (uint32_t)byte_count, resource, layer_count, mip_count, false, "array");
    btbh_gpu_texture_note_upload(upload_since, mips_before, byte_count);
    if (!submitted) {
        btbh_gpu_texture_error(report, SDL_GetError());
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }
    report->result = BTBH_GPU_OK;
    report->width = width;
    report->height = height;
    report->mip_count = mip_count;
    return resource;
}

BTBHGPUTexture *btbh_gpu_window_texture_array_load_ex(
    BTBHGPUWindow *window,
    const char *const *layer_paths,
    uint32_t layer_count,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureColorSpace color_space,
    BTBHGPUTextureReport *report
) {
    if (report == NULL) {
        return NULL;
    }
    (void)memset(report, 0, sizeof(*report));
    if (window == NULL || window->device == NULL || window->device->gpu == NULL || window->device->shutdown ||
        !window->claimed) {
        btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT,
            "Texture array: the window has no device (not claimed, or shut down)");
        return NULL;
    }
    if (layer_paths == NULL) {
        btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT, "Texture array: layer_paths is NULL");
        return NULL;
    }
    if (layer_count == 0u || layer_count > BTBH_GPU_TEXTURE_ARRAY_MAX_LAYERS) {
        btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT,
            "Texture array: layer_count must be 1..%u (%u)", BTBH_GPU_TEXTURE_ARRAY_MAX_LAYERS, layer_count);
        return NULL;
    }
    for (uint32_t layer = 0u; layer < layer_count; ++layer) {
        if (layer_paths[layer] == NULL) {
            btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT, "Texture array: layer %u's path is NULL",
                layer);
            return NULL;
        }
    }
    uint8_t **pixels = calloc(layer_count, sizeof(*pixels));
    if (pixels == NULL) {
        btbh_gpu_texture_error(report, "Could not allocate texture resource");
        return NULL;
    }
    uint32_t width = 0u;
    uint32_t height = 0u;
    bool decoded = true;
    for (uint32_t layer = 0u; layer < layer_count && decoded; ++layer) {
        const char *path = layer_paths[layer];
        uint8_t *encoded = NULL;
        size_t encoded_size = 0u;
        /* (Each refusal names the file first, the whole path after it: since 0.27.1, so that a report cut at its 255
           characters still names it. SDL's error is cleared for the read, so that a stale one isn't given as its
           reason, and put back as it was when the layer reads: an empty file, or one not read whole, sets none.) */
        BTBHGPUHDRSavedError saved;
        btbh_gpu_hdr_save_error(&saved);
        SDL_ClearError();
        if (!btbh_gpu_read_file(path, &encoded, &encoded_size)) {
            const char *why = SDL_GetError();
            SDL_PathInfo info;
            if (why[0] != '\0') {
                btbh_gpu_texture_refuse(report, BTBH_GPU_DEVICE_FAILURE,
                    "Texture array: layer %u, %s, can't be read: %s (%s)", layer, btbh_gpu_path_name(path), path, why);
            } else if (SDL_GetPathInfo(path, &info) && info.size == 0u) {
                btbh_gpu_texture_refuse(report, BTBH_GPU_DEVICE_FAILURE, "Texture array: layer %u, %s, is empty: %s",
                    layer, btbh_gpu_path_name(path), path);
            } else {
                btbh_gpu_texture_refuse(report, BTBH_GPU_DEVICE_FAILURE,
                    "Texture array: layer %u, %s, can't be read whole: %s", layer, btbh_gpu_path_name(path), path);
            }
            btbh_gpu_hdr_discard_error(&saved);
            decoded = false;
            break;
        }
        btbh_gpu_hdr_restore_error(&saved);
        uint32_t layer_width = 0u;
        uint32_t layer_height = 0u;
        if (!btbh_gpu_texture_decode_memory_rgba8(encoded, encoded_size, &pixels[layer], &layer_width,
                &layer_height)) {
            btbh_gpu_texture_refuse(report, BTBH_GPU_DEVICE_FAILURE,
                "Texture array: layer %u, %s, can't be decoded: %s (%s)", layer, btbh_gpu_path_name(path), path,
                stbi_failure_reason() != NULL ? stbi_failure_reason() : "not an image stb_image reads");
            free(encoded);
            decoded = false;
            break;
        }
        free(encoded);
        if (layer == 0u) {
            width = layer_width;
            height = layer_height;
        } else if (layer_width != width || layer_height != height) {
            btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT,
                "Texture array: layer %u, %s, is %ux%u, and the first layer, %s, is %ux%u: %s (the first: %s)", layer,
                btbh_gpu_path_name(path), layer_width, layer_height, btbh_gpu_path_name(layer_paths[0]), width, height,
                path, layer_paths[0]);
            decoded = false;
        }
    }
    BTBHGPUTexture *texture = NULL;
    if (decoded) {
        texture = btbh_gpu_window_texture_array_create_rgba8_ex(window, (const uint8_t *const *)pixels, width,
            height, layer_count, generate_mipmaps, filter, wrap, color_space, report);
    }
    for (uint32_t layer = 0u; layer < layer_count; ++layer) {
        free(pixels[layer]);
    }
    free(pixels);
    return texture;
}

/* ------------------------------------------------------------------------------- heightfields (RFC 0012) */

BTBHGPUTexture *btbh_gpu_window_heightfield_create(
    BTBHGPUWindow *window,
    const float *heights,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureReport *report
) {
    if (report == NULL) {
        return NULL;
    }
    (void)memset(report, 0, sizeof(*report));
    if (window == NULL || window->device == NULL || window->device->gpu == NULL || window->device->shutdown ||
        !window->claimed) {
        btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT,
            "Heightfield: the window has no device (not claimed, or shut down)");
        return NULL;
    }
    if (heights == NULL) {
        btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT, "Heightfield: heights is NULL");
        return NULL;
    }
    if (width < 2u || height < 2u || width > BTBH_GPU_HEIGHTFIELD_MAX_SIZE || height > BTBH_GPU_HEIGHTFIELD_MAX_SIZE) {
        btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT,
            "Heightfield: width and height must be 2..%u (%ux%u)", BTBH_GPU_HEIGHTFIELD_MAX_SIZE, width, height);
        return NULL;
    }
    const size_t sample_count = (size_t)width * (size_t)height;
    for (size_t index = 0u; index < sample_count; ++index) {
        if (!isfinite(heights[index]) || fabsf(heights[index]) > BTBH_GPU_HEIGHTFIELD_MAX_HEIGHT) {
            btbh_gpu_texture_refuse(report, BTBH_GPU_INVALID_ARGUMENT,
                "Heightfield: sample (%u, %u) is %g; heights must be finite and within +-%g (half floats)",
                (uint32_t)(index % width), (uint32_t)(index / width), (double)heights[index],
                (double)BTBH_GPU_HEIGHTFIELD_MAX_HEIGHT);
            return NULL;
        }
    }
    SDL_GPUDevice *device = window->device->gpu;
    const SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    if (!SDL_GPUTextureSupportsFormat(device, format, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_SAMPLER)) {
        btbh_gpu_texture_refuse(report, BTBH_GPU_MISSING_CAPABILITY,
            "Heightfield: this device can't sample RGBA16F textures");
        return NULL;
    }
    const size_t byte_count = sample_count * 4u * sizeof(uint16_t);
    uint16_t *texels = (uint16_t *)malloc(byte_count);
    float *copy = (float *)malloc(sample_count * sizeof(float));
    BTBHGPUTexture *resource = calloc(1, sizeof(*resource));
    if (texels == NULL || copy == NULL || resource == NULL) {
        free(texels);
        free(copy);
        free(resource);
        btbh_gpu_texture_error(report, "Could not allocate the heightfield");
        return NULL;
    }
    (void)memcpy(copy, heights, sample_count * sizeof(float));
    btbh_gpu_height_lift_texels(heights, width, height, texels);
    resource->owner = window;
    resource->next = window->texture_head;
    if (window->texture_head != NULL) {
        window->texture_head->previous = resource;
    }
    window->texture_head = resource;
    resource->width = width;
    resource->height = height;
    resource->mip_count = 1u;
    resource->format = format;
    resource->heights = copy;
    /* (RFC 0019 phase 2, since 0.29.0: the lowest and highest height as the texels hold them, the volume anchor's
       bounds.) */
    resource->height_low = btbh_gpu_height_lift_from_half(texels[0]);
    resource->height_high = resource->height_low;
    for (size_t index = 1u; index < sample_count; ++index) {
        const float held = btbh_gpu_height_lift_from_half(texels[index * 4u]);
        resource->height_low = held < resource->height_low ? held : resource->height_low;
        resource->height_high = held > resource->height_high ? held : resource->height_high;
    }

    SDL_GPUTextureCreateInfo texture_info = {0};
    texture_info.type = SDL_GPU_TEXTURETYPE_2D;
    texture_info.format = format;
    texture_info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    texture_info.width = width;
    texture_info.height = height;
    texture_info.layer_count_or_depth = 1u;
    texture_info.num_levels = 1u;
    texture_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    resource->texture = SDL_CreateGPUTexture(device, &texture_info);

    /* Bilinear, clamped at the edges, one level: the shader reads it with SampleLevel(..., 0). */
    SDL_GPUSamplerCreateInfo sampler_info = {0};
    sampler_info.min_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mag_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampler_info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.max_lod = 0.0f;
    resource->sampler = SDL_CreateGPUSampler(device, &sampler_info);

    uint32_t staging_offset = 0u;
    SDL_GPUTransferBuffer *transfer = btbh_gpu_staging_acquire(device, (uint32_t)byte_count, &staging_offset);
    void *mapped = resource->texture != NULL && resource->sampler != NULL && transfer != NULL
        ? SDL_MapGPUTransferBuffer(device, transfer, false)
        : NULL;
    if (mapped == NULL) {
        btbh_gpu_texture_error(report, SDL_GetError());
        free(texels);
        if (transfer != NULL) {
            btbh_gpu_staging_abandon(device, transfer);
        }
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }
    (void)memcpy((uint8_t *)mapped + staging_offset, texels, byte_count);
    free(texels);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    /* (Since 0.26.1 into the device thread's upload batch, btbh_gpu_texture_upload_end.) */
    SDL_GPUCommandBuffer *command = NULL;
    SDL_GPUCopyPass *copy_pass = NULL;
    const BTBHGPUUploadBatchUse use =
        btbh_gpu_texture_upload_begin(device, transfer, (uint32_t)byte_count, &command, &copy_pass);
    if (copy_pass == NULL) {
        btbh_gpu_texture_error(report, SDL_GetError());
        if (command != NULL) {
            (void)SDL_CancelGPUCommandBuffer(command);
        }
        btbh_gpu_staging_abandon(device, transfer);
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }
    SDL_GPUTextureTransferInfo source = {0};
    source.transfer_buffer = transfer;
    source.offset = staging_offset;
    source.pixels_per_row = width;
    source.rows_per_layer = height;
    SDL_GPUTextureRegion destination = {0};
    destination.texture = resource->texture;
    destination.w = width;
    destination.h = height;
    destination.d = 1u;
    SDL_UploadToGPUTexture(copy_pass, &source, &destination, false);
    const bool submitted = btbh_gpu_texture_upload_end(
        device, use, command, copy_pass, transfer, (uint32_t)byte_count, resource, 1u, 1u, false, "heightfield");
    if (!submitted) {
        btbh_gpu_texture_error(report, SDL_GetError());
        btbh_gpu_texture_destroy(resource);
        return NULL;
    }
    report->result = BTBH_GPU_OK;
    report->width = width;
    report->height = height;
    report->mip_count = 1u;
    return resource;
}

/* 0.19.1 (btbh_gpu.h): what a texture is, from the renderer's own record. */
BTBHGPUResult btbh_gpu_texture_info(
    const BTBHGPUTexture *texture,
    BTBHGPUTextureInfo *info
) {
    if (info != NULL) {
        (void)memset(info, 0, sizeof(*info));
    }
    if (texture == NULL || info == NULL) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    info->width = texture->width;
    info->height = texture->height;
    info->layer_count = texture->layer_count;
    info->mip_count = texture->mip_count;
    info->format = btbh_gpu_texture_format(texture->format);
    info->flags = (texture->color_target ? (uint32_t)BTBH_GPU_TEXTURE_INFO_RENDER_TARGET : 0u) |
        (btbh_gpu_texture_is_heightfield(texture) ? (uint32_t)BTBH_GPU_TEXTURE_INFO_HEIGHTFIELD : 0u);
    return BTBH_GPU_OK;
}

void btbh_gpu_texture_destroy(BTBHGPUTexture *texture) {
    /* A texture models share belongs to the share (btbh_gpu_model.c), which frees it when the last
       model lets go: a host's destroy of it, from BTBHGPUModelMaterialInfo, must not free it twice. */
    if (texture == NULL || texture->share != NULL) {
        return;
    }
    SDL_GPUDevice *device = NULL;
    if (
        texture->owner != NULL &&
        texture->owner->device != NULL &&
        !texture->owner->device->shutdown
    ) {
        device = texture->owner->device->gpu;
    }
    /* RFC 0019: a field of the window's volumes that names it is dropped. */
    btbh_gpu_window_volumes_forget_texture(texture->owner, texture);
    btbh_gpu_texture_release_handles(texture, device);
    btbh_gpu_texture_unlink(texture);
    free(texture->heights);
    free(texture);
}

void btbh_gpu_window_release_textures(BTBHGPUWindow *window) {
    if (window == NULL) {
        return;
    }
    SDL_GPUDevice *device =
        window->device != NULL && !window->device->shutdown
            ? window->device->gpu
            : NULL;
    BTBHGPUTexture *texture = window->texture_head;
    window->texture_head = NULL;
    while (texture != NULL) {
        BTBHGPUTexture *next = texture->next;
        btbh_gpu_texture_release_handles(texture, device);
        texture->owner = NULL;
        texture->previous = NULL;
        texture->next = NULL;
        texture = next;
    }
}

/* ---- A model load's images decoded on worker threads (since 0.27.0; btbh_gpu_internal.h) ---- */

typedef struct BTBHGPUDecodeJob BTBHGPUDecodeJob;
struct BTBHGPUDecodeJob {
    BTBHGPUDecodeSet *set;
    char *path;                  /* a file's resolved path, exactly as given (owned); NULL for an embedded image */
    const uint8_t *memory;       /* an embedded image's bytes (the model's cgltf buffers) */
    size_t memory_size;
    uint32_t uses;               /* the takes the walk counted (the calling thread's) */
    uint32_t taken;              /* the takes so far (under the pool's lock) */
    uint32_t in_use;             /* takes not given back yet (under the pool's lock) */
    bool started;                /* a worker or the calling thread has it (under the pool's lock) */
    bool done;                   /* (under the pool's lock) */
    bool cancelled;              /* the set ended before it ran: never runs */
    bool caller_only;            /* its header doesn't read: only the calling thread runs it (under the pool's lock) */
    bool on_worker;              /* its last decode was a worker's */
    bool read_on_worker;         /* its last read was a worker's */
    bool read_whole;             /* its last run read the whole file */
    bool freed;                  /* its pixels were freed (a later take decodes again) */
    bool uncounted;              /* a run whose times the load log hasn't taken yet */
    BTBHGPUDecodeResult result;
    uint8_t *file;               /* a file's bytes, between a run's read and its decode */
    uint64_t need;               /* what its decode needs (btbh_gpu_decode_need), 0 until its head was read (lock) */
    uint64_t reserved;           /* what its run in flight reserved on the set (under the pool's lock) */
    stbi_uc *pixels;
    uint64_t pixel_bytes;
    BTBHGPULoadStep decode_step;
    uint64_t read_ns;
    uint64_t decode_ns;
    uint64_t pixel_count;
    BTBHGPUDecodeJob *next;              /* the set's jobs in queue order (the calling thread's) */
    BTBHGPUDecodeJob *queue_next;        /* the pool's queue of jobs not started (under its lock) */
    BTBHGPUDecodeJob *queue_previous;
};

struct BTBHGPUDecodeSet {
    BTBHGPUDecodeJob *first;
    BTBHGPUDecodeJob *last;
    uint64_t held_bytes;         /* decoded pixels not freed yet (under the pool's lock) */
    uint64_t reserved_bytes;     /* the reads and decodes in flight, each by its need (under the pool's lock) */
    uint32_t threads;            /* the switch's count when it was made */
    bool timed;                  /* the load log times this load: its jobs read the clock */
};

typedef struct BTBHGPUDecodePool {
    SDL_Mutex *lock;             /* the queue, the jobs' states, the sets' held bytes, the stats */
    SDL_Condition *wake;         /* for the workers: a job queued, a load's pixels freed, the stop */
    SDL_Condition *finished;     /* for the loads: a job done */
    SDL_Mutex *life;             /* the threads' start and stop */
    SDL_Thread *threads[BTBH_GPU_DECODE_THREADS_MAX];
    uint32_t thread_count;       /* (under life) */
    bool stopping;               /* (under lock) */
    BTBHGPUDecodeJob *queue_first;
    BTBHGPUDecodeJob *queue_last;
    BTBHGPUDecodeTestStats stats;
} BTBHGPUDecodePool;

static BTBHGPUDecodePool btbh_gpu_decode_pool;
static SDL_InitState btbh_gpu_decode_pool_init;
/* The pool's mutexes and conditions exist (made once, kept for the process). */
static SDL_AtomicInt btbh_gpu_decode_pool_made;
/* The pool's threads now (thread_count), for a look without the lock. */
static SDL_AtomicInt btbh_gpu_decode_running;
/* BTBH_GPU_DECODE_THREADS, read once: 0 not read yet, else the count + 1. */
static SDL_AtomicInt btbh_gpu_decode_threads_setting;
/* Test-only (btbh_gpu_decode_test_hold_workers): the workers start no job while it is set, so every take runs its job
   on the calling thread. Under the pool's lock. */
static bool btbh_gpu_decode_held;
/* The decoded-ahead bound (btbh_gpu_decode_test_set_ahead_bytes; 0: BTBH_GPU_DECODE_AHEAD_BYTES). Under the pool's
   lock. */
static uint64_t btbh_gpu_decode_ahead_bytes;

uint32_t btbh_gpu_decode_threads(void) {
    int setting = SDL_GetAtomicInt(&btbh_gpu_decode_threads_setting);
    if (setting == 0) {
        char value[64];
        btbh_gpu_switch_value(SDL_getenv("BTBH_GPU_DECODE_THREADS"), value, sizeof(value));
        uint32_t threads = BTBH_GPU_DECODE_THREADS_DEFAULT;
        bool valid = true;
        if (value[0] != '\0') {
            uint32_t parsed = 0u;
            for (const char *digit = value; valid && *digit != '\0'; ++digit) {
                valid = *digit >= '0' && *digit <= '9';
                parsed = valid ? parsed * 10u + (uint32_t)(*digit - '0') : parsed;
                valid = valid && parsed <= BTBH_GPU_DECODE_THREADS_MAX;
            }
            if (valid) {
                threads = parsed;
            }
        }
        if (SDL_CompareAndSwapAtomicInt(&btbh_gpu_decode_threads_setting, 0, (int)threads + 1) && !valid) {
            SDL_Log("BTBH_GPU_DECODE_THREADS=%s: error: not a number from 0 to %u; model loads decode their images on "
                "%u worker threads (the default)", value, (unsigned)BTBH_GPU_DECODE_THREADS_MAX,
                (unsigned)BTBH_GPU_DECODE_THREADS_DEFAULT);
        }
        setting = SDL_GetAtomicInt(&btbh_gpu_decode_threads_setting);
    }
    return (uint32_t)(setting - 1);
}

/* The pool's mutexes and conditions, made once; false when SDL couldn't make them (every image then inline). */
static bool btbh_gpu_decode_pool_ready(void) {
    if (SDL_ShouldInit(&btbh_gpu_decode_pool_init)) {
        BTBHGPUDecodePool *pool = &btbh_gpu_decode_pool;
        pool->lock = SDL_CreateMutex();
        pool->wake = SDL_CreateCondition();
        pool->finished = SDL_CreateCondition();
        pool->life = SDL_CreateMutex();
        const bool made = pool->lock != NULL && pool->wake != NULL && pool->finished != NULL && pool->life != NULL;
        if (!made) {
            SDL_DestroyMutex(pool->life);
            SDL_DestroyCondition(pool->finished);
            SDL_DestroyCondition(pool->wake);
            SDL_DestroyMutex(pool->lock);
            SDL_zerop(pool);
        }
        (void)SDL_SetAtomicInt(&btbh_gpu_decode_pool_made, made ? 1 : 0);
        SDL_SetInitialized(&btbh_gpu_decode_pool_init, made);
    }
    return SDL_GetAtomicInt(&btbh_gpu_decode_pool_made) == 1;
}

/* (Under the pool's lock.) */
static void btbh_gpu_decode_unqueue(BTBHGPUDecodeJob *job) {
    BTBHGPUDecodePool *pool = &btbh_gpu_decode_pool;
    if (job->queue_previous != NULL) {
        job->queue_previous->queue_next = job->queue_next;
    } else if (pool->queue_first == job) {
        pool->queue_first = job->queue_next;
    }
    if (job->queue_next != NULL) {
        job->queue_next->queue_previous = job->queue_previous;
    } else if (pool->queue_last == job) {
        pool->queue_last = job->queue_previous;
    }
    job->queue_next = NULL;
    job->queue_previous = NULL;
}

/* The decoded-ahead bound in force (under the pool's lock). */
static uint64_t btbh_gpu_decode_ahead(void) {
    return btbh_gpu_decode_ahead_bytes != 0u ? btbh_gpu_decode_ahead_bytes : (uint64_t)BTBH_GPU_DECODE_AHEAD_BYTES;
}

/* Whether a worker may run a job of `set` whose read and decode need `need` bytes (btbh_gpu_decode_need; 0: not known
   yet, its head not read): the set's held pixels and its reads and decodes in flight with it stay within the bound.
   (Under the pool's lock.) */
static bool btbh_gpu_decode_fits(const BTBHGPUDecodeSet *set, uint64_t need) {
    const uint64_t taken = set->held_bytes + set->reserved_bytes;
    const uint64_t ahead = btbh_gpu_decode_ahead();
    return need == 0u ? taken < ahead : taken <= ahead && need <= ahead - taken;
}

/* (Under the pool's lock.) The set's high-water mark, for the test's stats. */
static void btbh_gpu_decode_note_peak(const BTBHGPUDecodeSet *set) {
    const uint64_t taken = set->held_bytes + set->reserved_bytes;
    btbh_gpu_decode_pool.stats.peak_bytes = SDL_max(btbh_gpu_decode_pool.stats.peak_bytes, taken);
}

/* A file's head, what a worker reads before it reserves: enough for stb_image's header of every format it reads. An
   image whose header lies past it (a JPEG's frame header after large EXIF, XMP or ICC segments; a PNG's IDAT after
   large metadata chunks) goes to the calling thread: never decoded ahead. */
#define BTBH_GPU_DECODE_HEAD_BYTES (64u * 1024u)
/* stb_image's decoder state and tables beside its buffers (the JPEG decoder's ~18 KiB, GIF's ~35 KiB). */
#define BTBH_GPU_DECODE_FIXED_BYTES (64u * 1024u)

/* A JPEG head's frame: 1 progressive (SOF2, or a frame stb refuses), 0 baseline or extended (SOF0, SOF1), -1 not in
   the head. */
static int btbh_gpu_decode_jpeg_frame(const uint8_t *head, size_t length) {
    size_t at = 2u;
    while (at + 4u <= length) {
        if (head[at] != 0xFFu) {
            return -1;
        }
        const uint8_t marker = head[at + 1u];
        if (marker == 0xFFu) {
            at += 1u;
        } else if (marker == 0xC0u || marker == 0xC1u) {
            return 0;
        } else if (marker >= 0xC2u && marker <= 0xCFu && marker != 0xC4u && marker != 0xC8u && marker != 0xCCu) {
            return 1;
        } else if (marker == 0x01u || (marker >= 0xD0u && marker <= 0xD8u)) {
            at += 2u;
        } else {
            at += 2u + (((size_t)head[at + 2u] << 8) | (size_t)head[at + 3u]);
        }
    }
    return -1;
}

static const uint8_t btbh_gpu_decode_png_signature[8] = { 0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au };

/* Whether stb_image's PNG header scan stays inside this head and away from its shared state: it walks the chunks until
   IDAT or tRNS (stb 2.30's stbi__parse_png_file with STBI__SCAN_header), and on a critical chunk it doesn't know it
   writes the chunk's name into a static that isn't thread-local (invalid_chunk). So a worker calls it only when the
   head reaches IDAT, tRNS or IEND through chunks stb knows, or ancillary ones it skips; else the image is decoded by
   the thread that loads or prepares the model (as one whose header lies past the head). That is no single thread
   either: loads on several threads and, since 0.37.0, prepares on any thread each decode such a PNG themselves, and
   two at once race on invalid_chunk's four bytes, in decodes that fail anyway (0.37.0's CHANGELOG, Known). */
static bool btbh_gpu_decode_png_scannable(const uint8_t *head, size_t length) {
    size_t at = 8u;
    while (length >= 8u && at <= length - 8u) {
        const uint32_t chunk = ((uint32_t)head[at] << 24) | ((uint32_t)head[at + 1u] << 16) |
            ((uint32_t)head[at + 2u] << 8) | (uint32_t)head[at + 3u];
        const uint8_t *type = head + at + 4u;
        if (memcmp(type, "IDAT", 4u) == 0 || memcmp(type, "tRNS", 4u) == 0 || memcmp(type, "IEND", 4u) == 0) {
            return true;
        }
        const bool known = memcmp(type, "IHDR", 4u) == 0 || memcmp(type, "PLTE", 4u) == 0 ||
            memcmp(type, "CgBI", 4u) == 0;
        /* (Ancillary: the type's first letter lower case, bit 29 of the type set, which stb skips.) */
        if (!known && (type[0] & 0x20u) == 0u) {
            return false;
        }
        if ((uint64_t)chunk + 12u > (uint64_t)(length - at)) {
            return false;
        }
        at += (size_t)chunk + 12u;
    }
    return false;
}

/* stb_image 2.30's memory for one decode to RGBA8 (req_comp 4), the output included, in quarters of the output's
   w x h x 4 bytes: what it allocates, read from its code (external/raylib/src/external/stb_image.h) and measured
   (btbh_gpu_stb_decode_test counts its allocations against the need) -- 2.25x to 7.25x:
   - JPEG, baseline or extended (SOF0, SOF1): a plane a component (raw_data, padded to whole MCUs) beside the output:
     1.375x (4:2:0), 1.75x (4:4:4), 2x (4 components): 9 (2.25x).
   - JPEG, progressive (SOF2), or no frame header in the head: those planes and 2 bytes a coefficient (raw_coeff):
     2.125x (4:2:0), 3.25x (4:4:4), 4x (4 components): 17.
   - PNG of 8 bits or fewer: the zlib-expanded rows (a->expanded) and the image (a->out) at once, then the conversion
     to 4 channels: RGBA 2x, RGB 1.75x, grey, grey and alpha, palette 1.25x-1.5x: 9.
   - PNG of 16 bits: the same at 2 bytes a sample, then the conversion to 8 bits: 4x: 17.
   - Interlaced PNG: stb sizes the zlib output for one filter byte a row of the whole image, but the 7 passes have
     about 15h/8 rows, so the inflate overflows it and stbi__zexpand doubles the buffer, which stays beside the final
     image and each pass's own rows (the last pass w x h/2) through the de-interlacing: 8 bits RGBA 3.5x (RGB 3x): 15;
     16 bits RGBA 7x (RGB 6x): 29. (A head whose IHDR isn't the first chunk, Apple's CgBI: 29.)
   - Radiance HDR: the float image (16 bytes a pixel) beside its 8-bit conversion, 5x: 21.
   - Any other (GIF 2.25x, PSD of 16 bits 3x, PNM of 16 bits 3.5x, TGA 1.75x, BMP and PIC 1x): 17.
   Not covered: a PNG whose zlib stream runs on past the image's bytes (trailing data, which stb accepts) doubles the
   same buffer without interlacing (8 bits up to 3x, 16 bits up to 6x). Sets *png for a PNG: its IDAT stream is copied
   whole (btbh_gpu_decode_need). */
static uint64_t btbh_gpu_decode_quarters(const uint8_t *head, size_t length, bool *png) {
    *png = false;
    if (length >= 3u && head[0] == 0xFFu && head[1] == 0xD8u && head[2] == 0xFFu) {
        return btbh_gpu_decode_jpeg_frame(head, length) == 0 ? 9u : 17u;
    }
    if (length >= 8u && memcmp(head, btbh_gpu_decode_png_signature, 8u) == 0) {
        *png = true;
        if (length < 29u || memcmp(head + 12u, "IHDR", 4u) != 0) {
            return 29u;
        }
        const bool wide = head[24] > 8u;
        const bool interlaced = head[28] != 0u;
        return wide ? (interlaced ? 29u : 17u) : (interlaced ? 15u : 9u);
    }
    if (stbi_is_hdr_from_memory(head, (int)length)) {
        return 21u;
    }
    return 17u;
}

/* The bytes one read and decode of an image needs while it runs, from its head (its first bytes, or all of it; 0:
   stb_image can't read its header from the head, or must not on a worker (btbh_gpu_decode_png_scannable), or its
   size is out of range): the output and stb's working memory (btbh_gpu_decode_quarters); an edge term, 448 bytes a
   pixel of width and height (and 32 more of each): a JPEG's planes padded to whole MCUs (up to 31 pixels a side at 4x4
   sampling, 4 components, 3 bytes each with progressive coefficients: 384), and the row and line buffers (PNG's two
   filter rows of up to 8 bytes a pixel, JPEG's lines, HDR's scanline); a PNG's IDAT stream, copied into a buffer that
   grows by doubling (3x its encoded bytes at most while it grows); the encoded file when the run reads one (`file`; an
   embedded image's bytes are the model's); and stb's fixed state. */
static uint64_t btbh_gpu_decode_need(const uint8_t *head, size_t length, uint64_t encoded_size, bool file) {
    int width = 0;
    int height = 0;
    int channels = 0;
    if (head == NULL || length == 0u || length > (size_t)INT_MAX || encoded_size == 0u ||
        encoded_size > (uint64_t)INT_MAX ||
        (length >= 8u && memcmp(head, btbh_gpu_decode_png_signature, 8u) == 0 &&
            !btbh_gpu_decode_png_scannable(head, length)) ||
        !stbi_info_from_memory(head, (int)length, &width, &height, &channels) || width <= 0 || height <= 0) {
        return 0u;
    }
    bool png = false;
    const uint64_t quarters = btbh_gpu_decode_quarters(head, length, &png);
    /* (Clamped to stb's own STBI_MAX_DIMENSIONS, which HDR's and PSD's info don't check: no wrap below.) */
    const uint64_t w = SDL_min((uint64_t)width, (uint64_t)1u << 24);
    const uint64_t h = SDL_min((uint64_t)height, (uint64_t)1u << 24);
    return w * h * quarters + 448u * (w + h + 32u) + (png ? 3u * encoded_size : 0u) + (file ? encoded_size : 0u) +
        BTBH_GPU_DECODE_FIXED_BYTES;
}

/* A run's start: the job's last result and timings dropped (its runner's alone: the job is started). */
static void btbh_gpu_decode_reset(BTBHGPUDecodeJob *job, bool on_worker) {
    free(job->result.read_error);
    SDL_zero(job->result);
    job->file = NULL;
    job->pixels = NULL;
    job->pixel_bytes = 0u;
    job->pixel_count = 0u;
    job->read_ns = 0u;
    job->decode_ns = 0u;
    job->read_on_worker = on_worker;
    job->read_whole = false;
    job->uncounted = job->set->timed;
    job->result.read_ok = true;
    job->result.encoded_size = job->memory_size;
}

/* A file's read failed: the result says so. On a worker, SDL's error (cleared before the read) is kept, whole, to be
   set again on the calling thread (btbh_gpu_window_texture_load_decoded, btbh_gpu_model.c); on the calling thread
   it is SDL's own, as inline. */
static void btbh_gpu_decode_read_failed(BTBHGPUDecodeJob *job, bool on_worker) {
    job->result.read_ok = false;
    const char *error = SDL_GetError();
    if (on_worker && error != NULL && error[0] != '\0') {
        const size_t length = strlen(error);
        job->result.read_error = (char *)malloc(length + 1u);
        if (job->result.read_error != NULL) {
            (void)memcpy(job->result.read_error, error, length + 1u);
            job->result.read_error_set = true;
        }
    }
}

/* The calling thread's read (a job no worker started, or one given back, or a take after the pixels went): the whole
   file into job->file, as btbh_gpu_window_texture_load_format reads it (an embedded image is the model's). False when
   there is nothing to decode (the read failed, the size is out of range: the result says so). */
static bool btbh_gpu_decode_begin(BTBHGPUDecodeJob *job) {
    const bool timed = job->set->timed;
    btbh_gpu_decode_reset(job, false);
    if (job->path != NULL) {
        const uint64_t since = timed ? SDL_GetTicksNS() : 0u;
        size_t size = 0u;
        const bool read = btbh_gpu_read_file_inline(job->path, &job->file, &size);
        job->read_ns = timed ? SDL_GetTicksNS() - since : 0u;
        if (!read) {
            job->file = NULL;
            btbh_gpu_decode_read_failed(job, false);
            return false;
        }
        job->read_whole = true;
        job->result.encoded_size = size;
    }
    if (job->result.encoded_size == 0u || job->result.encoded_size > (size_t)INT_MAX) {
        free(job->file);
        job->file = NULL;
        return false;
    }
    return true;
}

/* What a worker reads first: a file's head, the file left open for the rest (an embedded image is all there). */
typedef struct BTBHGPUDecodeHead {
    SDL_IOStream *stream;
    uint8_t *bytes;              /* a file's head (owned) */
    const uint8_t *view;         /* the head: bytes, or the embedded image */
    size_t length;
    uint64_t size;               /* the whole image's */
} BTBHGPUDecodeHead;

static void btbh_gpu_decode_close(BTBHGPUDecodeHead *head) {
    if (head->stream != NULL) {
        SDL_CloseIO(head->stream);
        head->stream = NULL;
    }
    free(head->bytes);
    head->bytes = NULL;
    head->view = NULL;
}

/* A worker's first read: the head (the same calls as btbh_gpu_read_file_inline, its first part; SDL's error cleared
   first). False when the read failed (the result says so). */
static bool btbh_gpu_decode_head(BTBHGPUDecodeJob *job, BTBHGPUDecodeHead *head) {
    SDL_zerop(head);
    if (job->path == NULL) {
        head->view = job->memory;
        head->length = job->memory_size;
        head->size = job->memory_size;
        return true;
    }
    const bool timed = job->set->timed;
    const uint64_t since = timed ? SDL_GetTicksNS() : 0u;
    SDL_ClearError();
    head->stream = SDL_IOFromFile(job->path, "rb");
    bool read = head->stream != NULL;
    if (read) {
        const Sint64 length = SDL_GetIOSize(head->stream);
        read = length > 0 && (uint64_t)length <= (uint64_t)SIZE_MAX;
        if (read) {
            head->size = (uint64_t)length;
            head->length = (size_t)SDL_min(head->size, (uint64_t)BTBH_GPU_DECODE_HEAD_BYTES);
            head->bytes = (uint8_t *)malloc(head->length);
            read = head->bytes != NULL && SDL_ReadIO(head->stream, head->bytes, head->length) == head->length;
        }
    }
    job->read_ns += timed ? SDL_GetTicksNS() - since : 0u;
    if (!read) {
        btbh_gpu_decode_read_failed(job, true);
        btbh_gpu_decode_close(head);
        return false;
    }
    head->view = head->bytes;
    return true;
}

/* A worker's second read, once its need is reserved: the whole file into job->file (the head's bytes first, then the
   rest from where the head stopped: each byte read once), the file closed. False when the read failed or there is
   nothing to decode (the result says so, as btbh_gpu_decode_begin). */
static bool btbh_gpu_decode_rest(BTBHGPUDecodeJob *job, BTBHGPUDecodeHead *head) {
    if (job->path == NULL) {
        btbh_gpu_decode_close(head);
        return job->result.encoded_size > 0u && job->result.encoded_size <= (size_t)INT_MAX;
    }
    const bool timed = job->set->timed;
    const uint64_t since = timed ? SDL_GetTicksNS() : 0u;
    bool read = true;
    if (head->size <= (uint64_t)INT_MAX) {
        uint8_t *data = (uint8_t *)malloc((size_t)head->size);
        read = data != NULL;
        if (read) {
            (void)memcpy(data, head->bytes, head->length);
            const size_t rest = (size_t)head->size - head->length;
            read = rest == 0u || SDL_ReadIO(head->stream, data + head->length, rest) == rest;
        }
        if (read) {
            job->file = data;
            job->read_whole = true;
        } else {
            free(data);
        }
    }
    btbh_gpu_decode_close(head);
    job->read_ns += timed ? SDL_GetTicksNS() - since : 0u;
    if (!read) {
        btbh_gpu_decode_read_failed(job, true);
        return false;
    }
    /* (Past INT_MAX nothing is read: the result's size says "too large", as after the inline read.) */
    job->result.encoded_size = (size_t)head->size;
    return job->file != NULL;
}

/* A job's decode: stb_image to RGBA8 (as btbh_gpu_window_texture_load_format and btbh_gpu_model.c's
   btbh_gpu_model_decode_texture decode), the file's bytes freed after. */
static void btbh_gpu_decode_finish(BTBHGPUDecodeJob *job, bool on_worker) {
    const bool timed = job->set->timed;
    const uint8_t *encoded = job->file != NULL ? job->file : job->memory;
    const size_t size = job->result.encoded_size;
    int width = 0;
    int height = 0;
    int channels = 0;
    job->on_worker = on_worker;
    job->decode_step = btbh_gpu_load_decode_step(encoded, size);
    const uint64_t decode_since = timed ? SDL_GetTicksNS() : 0u;
    stbi_uc *pixels = stbi_load_from_memory(encoded, (int)size, &width, &height, &channels, 4);
    job->decode_ns = timed ? SDL_GetTicksNS() - decode_since : 0u;
    if (pixels == NULL || width <= 0 || height <= 0) {
        job->result.failure = stbi_failure_reason();
        stbi_image_free(pixels);
    } else {
        job->pixels = pixels;
        job->result.pixels = pixels;
        job->result.width = (uint32_t)width;
        job->result.height = (uint32_t)height;
        job->pixel_count = (uint64_t)width * (uint64_t)height;
        job->pixel_bytes = job->pixel_count * 4u;
    }
    free(job->file);
    job->file = NULL;
}

/* (Under the pool's lock.) A run's end: its reservation released, its pixels held, done; the loads waiting told, and
   the workers too (the room it reserved, less its pixels, is free again). */
static void btbh_gpu_decode_end(BTBHGPUDecodeSet *set, BTBHGPUDecodeJob *job) {
    BTBHGPUDecodePool *pool = &btbh_gpu_decode_pool;
    pool->stats.file_reads += job->read_whole ? 1u : 0u;
    set->reserved_bytes -= SDL_min(set->reserved_bytes, job->reserved);
    job->reserved = 0u;
    set->held_bytes += job->pixel_bytes;
    btbh_gpu_decode_note_peak(set);
    job->done = true;
    SDL_BroadcastCondition(pool->finished);
    SDL_BroadcastCondition(pool->wake);
}

/* A job run on the calling thread (no worker had started it, or one gave it back, or a take after its pixels went):
   read whole, its need reserved on the set while it decodes (so the workers count it), decoded, done. Called and
   returning with the pool's lock held. */
static void btbh_gpu_decode_run_here(BTBHGPUDecodeSet *set, BTBHGPUDecodeJob *job) {
    BTBHGPUDecodePool *pool = &btbh_gpu_decode_pool;
    SDL_UnlockMutex(pool->lock);
    const bool decodable = btbh_gpu_decode_begin(job);
    const uint8_t *encoded = job->file != NULL ? job->file : job->memory;
    const uint64_t need = decodable
        ? btbh_gpu_decode_need(encoded, job->result.encoded_size, job->result.encoded_size, job->file != NULL)
        : 0u;
    SDL_LockMutex(pool->lock);
    job->reserved = need;
    set->reserved_bytes += need;
    btbh_gpu_decode_note_peak(set);
    SDL_UnlockMutex(pool->lock);
    if (decodable) {
        btbh_gpu_decode_finish(job, false);
    }
    SDL_LockMutex(pool->lock);
    btbh_gpu_decode_end(set, job);
}

static int SDLCALL btbh_gpu_decode_worker(void *data) {
    (void)data;
    BTBHGPUDecodePool *pool = &btbh_gpu_decode_pool;
    SDL_LockMutex(pool->lock);
    while (!pool->stopping) {
        /* The first job in queue order that isn't the calling thread's alone and whose run keeps its load within
           BTBH_GPU_DECODE_AHEAD_BYTES (by its need once known; while there is room at all before). */
        BTBHGPUDecodeJob *job = btbh_gpu_decode_held ? NULL : pool->queue_first;
        bool passed = false;
        while (job != NULL && (job->caller_only || !btbh_gpu_decode_fits(job->set, job->need))) {
            passed = passed || !job->caller_only;
            job = job->queue_next;
        }
        pool->stats.held_waits += passed ? 1u : 0u;
        if (job == NULL) {
            SDL_WaitCondition(pool->wake, pool->lock);
            continue;
        }
        btbh_gpu_decode_unqueue(job);
        job->started = true;
        BTBHGPUDecodeSet *set = job->set;
        /* (A job whose need is known, given back before, is reserved now: no other worker takes its room while this one
           reads it, and it isn't given back twice.) */
        const bool sized = job->need != 0u;
        job->reserved = job->need;
        set->reserved_bytes += job->reserved;
        btbh_gpu_decode_note_peak(set);
        SDL_UnlockMutex(pool->lock);
        btbh_gpu_decode_reset(job, true);
        BTBHGPUDecodeHead head;
        const bool opened = btbh_gpu_decode_head(job, &head);
        const uint64_t need = !opened || sized ? job->need
                                              : btbh_gpu_decode_need(head.view, head.length, head.size, job->path != NULL);
        SDL_LockMutex(pool->lock);
        if (opened && !sized && (need == 0u || !btbh_gpu_decode_fits(set, need))) {
            /* Its header doesn't read (the calling thread runs it: a decode the bound can't size), or its read and
               decode would pass the bound: back to the front of the queue, its head dropped and nothing reserved (the
               rest of the file was never read); for a worker once the load has used some pixels, or for the calling
               thread when it needs it (0.26.1's one image at a time). */
            job->need = need;
            job->caller_only = need == 0u;
            job->started = false;
            job->uncounted = false;
            job->queue_next = pool->queue_first;
            if (pool->queue_first != NULL) {
                pool->queue_first->queue_previous = job;
            } else {
                pool->queue_last = job;
            }
            pool->queue_first = job;
            pool->stats.given_back += 1u;
            /* (A take waiting for it runs it itself.) */
            SDL_BroadcastCondition(pool->finished);
            SDL_UnlockMutex(pool->lock);
            btbh_gpu_decode_close(&head);
            SDL_LockMutex(pool->lock);
            continue;
        }
        if (!sized) {
            /* (0 when the read failed: nothing to decode.) */
            job->need = need;
            job->reserved = need;
            set->reserved_bytes += need;
            btbh_gpu_decode_note_peak(set);
        }
        pool->stats.on_workers += 1u;
        SDL_UnlockMutex(pool->lock);
        if (opened && btbh_gpu_decode_rest(job, &head)) {
            btbh_gpu_decode_finish(job, true);
        }
        btbh_gpu_decode_close(&head);
        SDL_LockMutex(pool->lock);
        btbh_gpu_decode_end(set, job);
    }
    SDL_UnlockMutex(pool->lock);
    return 0;
}

/* Makes the pool's threads up to `wanted` (the first load with jobs, or the first after a stop), only while a device is
   live: the last device's shutdown lowers the count, then stops the pool under `life`, so a start that sees a live
   device here is joined by that stop, and one after it sees none (since 0.37.0's review 1: a prepare's set made just
   before the last device went then has no workers, and its thread runs its jobs itself, as with fewer workers). */
static void btbh_gpu_decode_pool_start(uint32_t wanted) {
    wanted = SDL_min(wanted, BTBH_GPU_DECODE_THREADS_MAX);
    if (SDL_GetAtomicInt(&btbh_gpu_decode_running) >= (int)wanted) {
        return;
    }
    BTBHGPUDecodePool *pool = &btbh_gpu_decode_pool;
    SDL_LockMutex(pool->life);
    if (!btbh_gpu_device_any_live()) {
        SDL_UnlockMutex(pool->life);
        return;
    }
    const uint32_t before = pool->thread_count;
    while (pool->thread_count < wanted) {
        SDL_Thread *thread = SDL_CreateThread(btbh_gpu_decode_worker, "btbh_decode", NULL);
        if (thread == NULL) {
            /* (Fewer workers: each load runs what they don't start itself when it needs it.) */
            break;
        }
        pool->threads[pool->thread_count++] = thread;
    }
    if (before == 0u && pool->thread_count > 0u) {
        SDL_LockMutex(pool->lock);
        pool->stats.pool_starts += 1u;
        SDL_UnlockMutex(pool->lock);
    }
    (void)SDL_SetAtomicInt(&btbh_gpu_decode_running, (int)pool->thread_count);
    SDL_UnlockMutex(pool->life);
}

void btbh_gpu_decode_pool_stop(void) {
    if (SDL_GetAtomicInt(&btbh_gpu_decode_pool_made) != 1) {
        return;
    }
    BTBHGPUDecodePool *pool = &btbh_gpu_decode_pool;
    SDL_LockMutex(pool->life);
    if (pool->thread_count > 0u) {
        SDL_LockMutex(pool->lock);
        pool->stopping = true;
        SDL_BroadcastCondition(pool->wake);
        SDL_UnlockMutex(pool->lock);
        for (uint32_t index = 0u; index < pool->thread_count; ++index) {
            SDL_WaitThread(pool->threads[index], NULL);
            pool->threads[index] = NULL;
        }
        pool->thread_count = 0u;
        (void)SDL_SetAtomicInt(&btbh_gpu_decode_running, 0);
        SDL_LockMutex(pool->lock);
        /* (Jobs still queued stay: their loads run them themselves, or a later start's workers do.) */
        pool->stopping = false;
        pool->stats.pool_stops += 1u;
        SDL_UnlockMutex(pool->lock);
    }
    SDL_UnlockMutex(pool->life);
}

BTBHGPUDecodeSet *btbh_gpu_decode_set_create(void) {
    const uint32_t threads = btbh_gpu_decode_threads();
    /* (No live device, a prepare's case: no set, so its images are read and decoded on its own thread, as with no
       workers. Since 0.37.0's review 1.) */
    if (threads == 0u || !btbh_gpu_device_any_live() || !btbh_gpu_decode_pool_ready()) {
        return NULL;
    }
    BTBHGPUDecodeSet *set = (BTBHGPUDecodeSet *)calloc(1u, sizeof(*set));
    if (set == NULL) {
        return NULL;
    }
    set->threads = threads;
    set->timed = btbh_gpu_load_timed_scope() != NULL;
    return set;
}

/* A set's job for a source: a file by its exact spelling, an embedded image by its first byte's address and its size
   (two buffer views from one offset with other lengths are two sources, as the loop decodes them). */
static BTBHGPUDecodeJob *btbh_gpu_decode_set_find(
    const BTBHGPUDecodeSet *set,
    const char *path,
    const uint8_t *memory,
    size_t size
) {
    for (BTBHGPUDecodeJob *job = set->first; job != NULL; job = job->next) {
        if (path != NULL ? job->path != NULL && strcmp(job->path, path) == 0
                         : job->path == NULL && job->memory == memory && job->memory_size == size) {
            return job;
        }
    }
    return NULL;
}

static bool btbh_gpu_decode_set_add(BTBHGPUDecodeSet *set, const char *path, const uint8_t *memory, size_t size) {
    if (set == NULL) {
        return false;
    }
    BTBHGPUDecodePool *pool = &btbh_gpu_decode_pool;
    /* (The set's list is the calling thread's alone: no lock to look.) */
    BTBHGPUDecodeJob *queued = btbh_gpu_decode_set_find(set, path, memory, size);
    if (queued != NULL) {
        queued->uses += 1u;
        SDL_LockMutex(pool->lock);
        pool->stats.uses += 1u;
        SDL_UnlockMutex(pool->lock);
        return true;
    }
    BTBHGPUDecodeJob *job = (BTBHGPUDecodeJob *)calloc(1u, sizeof(*job));
    if (job == NULL) {
        return false;
    }
    if (path != NULL) {
        const size_t length = strlen(path);
        job->path = (char *)malloc(length + 1u);
        if (job->path == NULL) {
            free(job);
            return false;
        }
        (void)memcpy(job->path, path, length + 1u);
    } else {
        job->memory = memory;
        job->memory_size = size;
    }
    job->set = set;
    job->uses = 1u;
    const bool first = set->first == NULL;
    if (set->last != NULL) {
        set->last->next = job;
    } else {
        set->first = job;
    }
    set->last = job;
    if (first) {
        btbh_gpu_decode_pool_start(set->threads);
        btbh_gpu_load_decode_jobs(0u, 0u, (uint32_t)SDL_GetAtomicInt(&btbh_gpu_decode_running));
    }
    SDL_LockMutex(pool->lock);
    if (pool->queue_last != NULL) {
        pool->queue_last->queue_next = job;
        job->queue_previous = pool->queue_last;
    } else {
        pool->queue_first = job;
    }
    pool->queue_last = job;
    pool->stats.sets += first ? 1u : 0u;
    pool->stats.jobs += 1u;
    pool->stats.uses += 1u;
    SDL_SignalCondition(pool->wake);
    SDL_UnlockMutex(pool->lock);
    return true;
}

bool btbh_gpu_decode_set_add_file(BTBHGPUDecodeSet *set, const char *path) {
    return path != NULL && btbh_gpu_decode_set_add(set, path, NULL, 0u);
}

bool btbh_gpu_decode_set_add_memory(BTBHGPUDecodeSet *set, const uint8_t *bytes, size_t size) {
    return bytes != NULL && btbh_gpu_decode_set_add(set, NULL, bytes, size);
}

/* A run's times and source, once, into the calling thread's timed load: its wall clock when it ran the job itself,
   the workers' sums otherwise. `unused`: the loop never took it (counted at the set's end). */
static void btbh_gpu_decode_count(BTBHGPUDecodeJob *job, bool unused) {
    if (!job->uncounted) {
        return;
    }
    job->uncounted = false;
    if (job->path != NULL) {
        btbh_gpu_load_step_ns(BTBH_GPU_LOAD_STEP_READ_IMAGE, job->read_ns,
            job->result.read_ok ? (uint64_t)job->result.encoded_size : 0u, 0u, job->read_on_worker);
    }
    if (job->result.read_ok && job->result.encoded_size > 0u && job->result.encoded_size <= (size_t)INT_MAX) {
        btbh_gpu_load_step_ns(job->decode_step, job->decode_ns, job->result.encoded_size, job->pixel_count,
            job->on_worker);
        btbh_gpu_load_decoded_source(job->path, job->memory_size);
    }
    btbh_gpu_load_decode_jobs(1u, unused ? 1u : 0u, 0u);
}

static const BTBHGPUDecodeResult *btbh_gpu_decode_set_take(BTBHGPUDecodeSet *set, BTBHGPUDecodeJob *job) {
    BTBHGPUDecodePool *pool = &btbh_gpu_decode_pool;
    const uint64_t wait_since = btbh_gpu_load_clock();
    bool waited = false;
    SDL_LockMutex(pool->lock);
    for (;;) {
        if (!job->started) {
            /* No worker has it (or one gave it back: the bound, or a header it can't read): run here. */
            btbh_gpu_decode_unqueue(job);
            job->started = true;
            pool->stats.on_caller += 1u;
            btbh_gpu_decode_run_here(set, job);
            break;
        }
        if (job->done) {
            break;
        }
        waited = true;
        SDL_WaitCondition(pool->finished, pool->lock);
    }
    const bool again = job->freed;
    job->taken += 1u;
    job->in_use += 1u;
    pool->stats.again += again ? 1u : 0u;
    SDL_UnlockMutex(pool->lock);
    if (waited) {
        btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_DECODE_WAIT, wait_since, 0u, 0u);
    }
    btbh_gpu_decode_count(job, false);
    if (again) {
        /* (A take after its pixels went, past the walk's count or freed early for the bound: decoded again here, the
           same pixels, as 0.26.1 decoded each use. Nothing else touches a done job.) */
        SDL_LockMutex(pool->lock);
        job->freed = false;
        btbh_gpu_decode_run_here(set, job);
        SDL_UnlockMutex(pool->lock);
        btbh_gpu_decode_count(job, false);
    }
    return &job->result;
}

const BTBHGPUDecodeResult *btbh_gpu_decode_set_take_file(BTBHGPUDecodeSet *set, const char *path) {
    if (set == NULL || path == NULL) {
        return NULL;
    }
    BTBHGPUDecodeJob *job = btbh_gpu_decode_set_find(set, path, NULL, 0u);
    return job != NULL ? btbh_gpu_decode_set_take(set, job) : NULL;
}

const BTBHGPUDecodeResult *btbh_gpu_decode_set_take_memory(BTBHGPUDecodeSet *set, const uint8_t *bytes, size_t size) {
    if (set == NULL || bytes == NULL) {
        return NULL;
    }
    BTBHGPUDecodeJob *job = btbh_gpu_decode_set_find(set, NULL, bytes, size);
    return job != NULL ? btbh_gpu_decode_set_take(set, job) : NULL;
}

void btbh_gpu_decode_set_give_back(BTBHGPUDecodeSet *set, const BTBHGPUDecodeResult *result) {
    if (set == NULL || result == NULL) {
        return;
    }
    /* (A take's result is its job's: found from it, not by a walk of the set's jobs, the 0.27.0 review's N9.) */
    BTBHGPUDecodeJob *job = (BTBHGPUDecodeJob *)(void *)((uint8_t *)(uintptr_t)result -
        offsetof(BTBHGPUDecodeJob, result));
    if (job->set != set) {
        return;
    }
    BTBHGPUDecodePool *pool = &btbh_gpu_decode_pool;
    stbi_uc *pixels = NULL;
    SDL_LockMutex(pool->lock);
    job->in_use -= job->in_use > 0u ? 1u : 0u;
    /* Freed after the walk's last use, or before it while the load holds more than the bound (a later take decodes
       again, as 0.26.1 decoded each use): decoded images kept for later slots stay within the bound. */
    if (job->in_use == 0u && job->pixels != NULL &&
        (job->taken >= job->uses || set->held_bytes + set->reserved_bytes > btbh_gpu_decode_ahead())) {
        pixels = job->pixels;
        job->pixels = NULL;
        job->result.pixels = NULL;
        job->freed = true;
        set->held_bytes -= SDL_min(set->held_bytes, job->pixel_bytes);
        /* (A worker may have passed over this load's jobs for its held pixels.) */
        SDL_BroadcastCondition(pool->wake);
    }
    SDL_UnlockMutex(pool->lock);
    stbi_image_free(pixels);
}

uint8_t *btbh_gpu_decode_set_keep(BTBHGPUDecodeSet *set, const BTBHGPUDecodeResult *result, bool *read_here) {
    if (read_here != NULL) {
        *read_here = false;
    }
    if (set == NULL || result == NULL) {
        return NULL;
    }
    BTBHGPUDecodeJob *job = (BTBHGPUDecodeJob *)(void *)((uint8_t *)(uintptr_t)result -
        offsetof(BTBHGPUDecodeJob, result));
    if (job->set != set) {
        return NULL;
    }
    BTBHGPUDecodePool *pool = &btbh_gpu_decode_pool;
    stbi_uc *pixels = NULL;
    SDL_LockMutex(pool->lock);
    job->in_use -= job->in_use > 0u ? 1u : 0u;
    if (job->in_use == 0u && job->pixels != NULL) {
        pixels = job->pixels;
        job->pixels = NULL;
        job->result.pixels = NULL;
        /* (A later take would decode again; the caller takes it once.) */
        job->freed = true;
        set->held_bytes -= SDL_min(set->held_bytes, job->pixel_bytes);
        /* (A worker may have passed over this load's jobs for its held pixels.) */
        SDL_BroadcastCondition(pool->wake);
    }
    if (read_here != NULL) {
        *read_here = !job->read_on_worker;
    }
    SDL_UnlockMutex(pool->lock);
    return pixels;
}

uint8_t *btbh_gpu_decode_here(const char *path, const uint8_t *memory, size_t size, BTBHGPUDecodeResult *result) {
    /* (A job of a set of its own, run as btbh_gpu_decode_run_here runs one, without the pool: nothing else sees it.) */
    BTBHGPUDecodeSet set;
    SDL_zero(set);
    set.timed = btbh_gpu_load_timed_scope() != NULL;
    BTBHGPUDecodeJob job;
    SDL_zero(job);
    job.set = &set;
    job.path = (char *)(uintptr_t)path;
    job.memory = path == NULL ? memory : NULL;
    job.memory_size = path == NULL ? size : 0u;
    if (btbh_gpu_decode_begin(&job)) {
        btbh_gpu_decode_finish(&job, false);
    } else if (!job.result.read_ok) {
        /* (SDL's error, the read's on this thread, kept as a worker keeps it.) */
        btbh_gpu_decode_read_failed(&job, true);
    }
    if (set.timed) {
        if (job.path != NULL) {
            btbh_gpu_load_step_ns(BTBH_GPU_LOAD_STEP_READ_IMAGE, job.read_ns,
                job.result.read_ok ? (uint64_t)job.result.encoded_size : 0u, 0u, false);
        }
        if (job.result.read_ok && job.result.encoded_size > 0u && job.result.encoded_size <= (size_t)INT_MAX) {
            btbh_gpu_load_step_ns(job.decode_step, job.decode_ns, job.result.encoded_size, job.pixel_count, false);
            btbh_gpu_load_decoded_source(job.path, job.memory_size);
        }
    }
    *result = job.result;
    return job.pixels;
}

void btbh_gpu_decode_pixels_free(uint8_t *pixels) {
    stbi_image_free(pixels);
}

void btbh_gpu_decode_set_destroy(BTBHGPUDecodeSet *set) {
    if (set == NULL) {
        return;
    }
    const uint64_t since = btbh_gpu_load_clock();
    BTBHGPUDecodePool *pool = &btbh_gpu_decode_pool;
    SDL_LockMutex(pool->lock);
    /* Every job not started is cancelled at once, then the running ones are waited for, in passes: a job a worker gives
       back meanwhile is cancelled by the next. (So a failed load's later images aren't read and decoded for nothing.) */
    for (;;) {
        bool running = false;
        for (BTBHGPUDecodeJob *job = set->first; job != NULL; job = job->next) {
            if (!job->started) {
                btbh_gpu_decode_unqueue(job);
                job->started = true;
                job->done = true;
                job->cancelled = true;
                pool->stats.cancelled += 1u;
            } else if (!job->done) {
                running = true;
            }
        }
        if (!running) {
            break;
        }
        SDL_WaitCondition(pool->finished, pool->lock);
    }
    SDL_UnlockMutex(pool->lock);
    BTBHGPUDecodeJob *job = set->first;
    while (job != NULL) {
        BTBHGPUDecodeJob *next = job->next;
        /* (A job a worker decoded that the loop never took: its decode happened, so it counts, unused.) */
        btbh_gpu_decode_count(job, true);
        stbi_image_free(job->pixels);
        free(job->result.read_error);
        free(job->file);
        free(job->path);
        free(job);
        job = next;
    }
    free(set);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_DECODE_STOP, since, 0u, 0u);
}

void btbh_gpu_decode_test_set_threads(uint32_t threads) {
    btbh_gpu_decode_pool_stop();
    (void)SDL_SetAtomicInt(&btbh_gpu_decode_threads_setting, (int)SDL_min(threads, BTBH_GPU_DECODE_THREADS_MAX) + 1);
}

void btbh_gpu_decode_test_hold_workers(bool hold) {
    if (!btbh_gpu_decode_pool_ready()) {
        return;
    }
    SDL_LockMutex(btbh_gpu_decode_pool.lock);
    btbh_gpu_decode_held = hold;
    SDL_BroadcastCondition(btbh_gpu_decode_pool.wake);
    SDL_UnlockMutex(btbh_gpu_decode_pool.lock);
}

void btbh_gpu_decode_test_set_ahead_bytes(uint64_t bytes) {
    if (!btbh_gpu_decode_pool_ready()) {
        return;
    }
    SDL_LockMutex(btbh_gpu_decode_pool.lock);
    btbh_gpu_decode_ahead_bytes = bytes;
    /* (The high-water mark starts again with the bound.) */
    btbh_gpu_decode_pool.stats.peak_bytes = 0u;
    SDL_BroadcastCondition(btbh_gpu_decode_pool.wake);
    SDL_UnlockMutex(btbh_gpu_decode_pool.lock);
}

uint64_t btbh_gpu_decode_test_need(const uint8_t *encoded, size_t size, bool file) {
    return btbh_gpu_decode_need(encoded, size, size, file);
}

void btbh_gpu_decode_test_stats(BTBHGPUDecodeTestStats *stats) {
    if (stats == NULL) {
        return;
    }
    SDL_zerop(stats);
    if (SDL_GetAtomicInt(&btbh_gpu_decode_pool_made) != 1) {
        return;
    }
    SDL_LockMutex(btbh_gpu_decode_pool.lock);
    *stats = btbh_gpu_decode_pool.stats;
    SDL_UnlockMutex(btbh_gpu_decode_pool.lock);
    stats->threads_running = (uint32_t)SDL_GetAtomicInt(&btbh_gpu_decode_running);
}

const char *btbh_gpu_texture_decode_simd(void) {
#if defined(STBI_NEON)
    return "NEON";
#elif defined(STBI_SSE2)
    return stbi__sse2_available() ? "SSE2" : "C";
#else
    return "C";
#endif
}

/* btbh_gpu_window_texture_load_format's work after its read and decode, from a job's result: the same messages (SDL's
   error for a failed read, the size check, stb_image's reason for a failed decode), then the same texture from the same
   pixels through the same calls (the creation, the staging, the upload into the batch, the mips). */
BTBHGPUTexture *btbh_gpu_window_texture_load_decoded(
    BTBHGPUWindow *window,
    const BTBHGPUDecodeResult *result,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    SDL_GPUTextureFormat format,
    BTBHGPUTextureReport *report
) {
    if (
        window == NULL ||
        window->device == NULL ||
        window->device->gpu == NULL ||
        window->device->shutdown ||
        !window->claimed ||
        result == NULL ||
        report == NULL
    ) {
        return NULL;
    }
    memset(report, 0, sizeof(*report));
    if (!result->read_ok) {
        if (result->read_error_set) {
            /* (The worker's error, set on the calling thread too: SDL_GetError() after the failed load says what
               0.26.1's inline read left there.) */
            SDL_SetError("%s", result->read_error);
        }
        btbh_gpu_texture_error(report, SDL_GetError());
        return NULL;
    }
    if (result->encoded_size > (size_t)INT_MAX) {
        btbh_gpu_texture_error(report, "Texture file is too large");
        return NULL;
    }
    if (result->pixels == NULL) {
        btbh_gpu_texture_error(report, result->failure);
        return NULL;
    }
    return btbh_gpu_window_texture_create_rgba8_format(window, result->pixels, result->width, result->height,
        generate_mipmaps, filter, wrap, format, report);
}
