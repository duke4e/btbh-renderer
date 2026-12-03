/* The Vulkan pipeline cache (since 0.27.0, for Be The Bullet Hell v2's start on Android): the production form of Round
   10's diagnostic (diag/start-prewarm-round10, BTBH_GPU_DIAG_PIPELINE_CACHE). The rules a host sees are in btbh_gpu.h
   (BTBHGPUDeviceOptions and the notes above it); the internal calls in btbh_gpu_internal.h.

   - SDL 3.4's Vulkan backend makes its pipelines without a VkPipelineCache. patches/sdl-vk-pipeline-cache.patch gives
     a device one when asked (a creation property) and two hooks in the device's properties: get_data
     (vkGetPipelineCacheData; false on VK_INCOMPLETE too) and set_data (the cache made anew from a file's data, after
     SDL's own header check). An unpatched SDL ignores the property and has no hook: the cache is then UNAVAILABLE and
     nothing else changes.
   - The order: btbh_gpu_pipeline_cache_prepare (before the device: the file's path, the property), the device made and
     validated, btbh_gpu_pipeline_cache_open (the hook; the device's own VkPipelineCacheHeaderVersionOne from its empty
     cache; the file read and checked against it; only then set_data), then saves (after prewarms, on the host's call,
     at the shutdown: btbh_gpu_pipeline_cache_close).
   - Threads: saves and the status are under the cache's mutex (the host's save may come from another thread, an
     Android lifecycle callback, than the prewarm's). The renderer has no lock around its own pipeline creation (a
     device's windows are presented from one thread), so a save may run while that thread makes pipelines: the driver's
     cache is internally synchronised (vkGetPipelineCacheData and the create calls may overlap), and a save reads the
     size, the data into a buffer of that size (get_data fails rather than give part of it), then the size again; a
     cache that grew meanwhile is not written (review M1) and a later save retries. */
#include "btbh_gpu_internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <process.h>
static unsigned long btbh_gpu_pipeline_cache_process_id(void) {
    return (unsigned long)_getpid();
}
#else
#include <unistd.h>
static unsigned long btbh_gpu_pipeline_cache_process_id(void) {
    return (unsigned long)getpid();
}
#endif

/* What patches/sdl-vk-pipeline-cache.patch adds to SDL's Vulkan backend (hook version 2). */
#define BTBH_GPU_SDL_VK_CACHE_CREATE_BOOLEAN "SDL.gpu.device.create.vulkan.btbh_pipeline_cache"
#define BTBH_GPU_SDL_VK_CACHE_HOOKS_POINTER "SDL.gpu.device.vulkan.btbh_pipeline_cache"
#define BTBH_GPU_SDL_VK_CACHE_HOOKS_VERSION 2u
typedef struct BTBHGPUSDLVulkanPipelineCacheHooks {
    Uint32 version;
    Uint32 size;
    /* vkGetPipelineCacheData of the device's cache: data NULL, the size into *size; else up to *size bytes, *size set
       to what was written. False on failure (SDL's error set), VK_INCOMPLETE included. */
    BTBHGPUPipelineCacheGetData get_data;
    /* The cache made anew from `data`, when its header is the device's and the cache is still empty. False (SDL's
       error set, the cache as it was) otherwise. (Version 2.) */
    bool (SDLCALL *set_data)(SDL_GPUDevice *device, const void *data, size_t size);
} BTBHGPUSDLVulkanPipelineCacheHooks;

/* VkPipelineCacheHeaderVersionOne (Vulkan 1.0, written in the host's byte order): its size, its version
   (VK_PIPELINE_CACHE_HEADER_VERSION_ONE), vendorID, deviceID, pipelineCacheUUID. */
#define BTBH_GPU_VK_CACHE_HEADER_BYTES 32u
#define BTBH_GPU_VK_CACHE_HEADER_VERSION_ONE 1u
typedef struct BTBHGPUVulkanCacheHeader {
    uint32_t header_size;
    uint32_t header_version;
    uint32_t vendor_id;
    uint32_t device_id;
    uint8_t uuid[16];
} BTBHGPUVulkanCacheHeader;

/* The file (btbh_gpu.h), little-endian: */
#define BTBH_GPU_PIPELINE_CACHE_MAGIC "BTBHVKPC"
#define BTBH_GPU_PIPELINE_CACHE_AT_FORMAT 8u
#define BTBH_GPU_PIPELINE_CACHE_AT_HEADER_SIZE 12u
#define BTBH_GPU_PIPELINE_CACHE_AT_MAJOR 16u
#define BTBH_GPU_PIPELINE_CACHE_AT_MINOR 20u
#define BTBH_GPU_PIPELINE_CACHE_AT_PATCH 24u
#define BTBH_GPU_PIPELINE_CACHE_AT_RESERVED 28u
#define BTBH_GPU_PIPELINE_CACHE_AT_DATA_SIZE 32u
#define BTBH_GPU_PIPELINE_CACHE_AT_HASH 40u
/* "<file>.<process id>.tmp": the temporary's room past the path. */
#define BTBH_GPU_PIPELINE_CACHE_TEMPORARY_EXTRA 32u

struct BTBHGPUPipelineCache {
    /* Saves and the status (NULL only for an OFF or UNAVAILABLE state set before it was made). */
    SDL_Mutex *lock;
    SDL_GPUDevice *gpu;
    /* The patch's hooks, copied (hook_table), once the cache is usable (EMPTY, LOADED, REJECTED); NULL: nothing is read
       or written. The copy lets a test put another get_data in (btbh_gpu_pipeline_cache_test_get_data). */
    const BTBHGPUSDLVulkanPipelineCacheHooks *hooks;
    BTBHGPUSDLVulkanPipelineCacheHooks hook_table;
    BTBHGPUPipelineCacheStatus status;
    /* Set by _prepare when the device is asked for its cache; _open then decides. */
    bool pending;
    /* In the live files' list (one live device per file). */
    bool registered;
    struct BTBHGPUPipelineCache *next_live;
    /* The device's own header and its empty cache's data size (from its empty cache): a driver cache of that size is
       empty and never written. */
    BTBHGPUVulkanCacheHeader device_header;
    size_t empty_size;
    /* The driver's data the file holds (an accepted load, or a write): the same again isn't written. known_size is
       the bytes the data call gave; known_query_size the size query's answer that went with them (the query gives a
       maximum, which a driver may keep above what it writes: delta review S1), the one "anything new?" compares. */
    bool data_known;
    uint64_t known_hash;
    size_t known_size;
    size_t known_query_size;
    /* When a prewarm that made nothing last asked the driver's size (at most every 2 s: delta review S1). */
    uint64_t size_looked_ticks;
    /* The last save's time (written, unchanged or failed: the prewarms' 2 s), whether one was tried, and whether it
       failed (then even a prewarm that made nothing waits the 2 s: review nit 1). */
    bool saved_once;
    bool last_failed;
    uint64_t saved_ticks;
    bool said_unchanged;
    /* The clock the 2 s above read (size_looked_ticks, saved_ticks and the prewarms' now): NULL, SDL_GetTicksNS; a
       test's own through btbh_gpu_pipeline_cache_test_clock. Durations always read SDL_GetTicksNS. */
    BTBHGPUPipelineCacheClock clock;
    /* btbh_gpu_creation_stats' pipelines at the load or the last save that read the data: more since, it may have
       grown. (SDL's own blit pipelines aren't counted: the driver's data size is looked at too.) */
    uint64_t pipelines_at_save;
    /* Whose path: "the host's", or the environment's. */
    char source[64];
    char path[BTBH_GPU_PIPELINE_CACHE_PATH_CAPACITY];
    /* This process's temporary beside the file. */
    char temporary[BTBH_GPU_PIPELINE_CACHE_PATH_CAPACITY + BTBH_GPU_PIPELINE_CACHE_TEMPORARY_EXTRA];
};

static SDL_SpinLock btbh_gpu_pipeline_cache_live_lock;
static BTBHGPUPipelineCache *btbh_gpu_pipeline_cache_live;

/* ---- helpers ---- */

uint64_t btbh_gpu_pipeline_cache_hash(const void *bytes, size_t size) {
    const uint8_t *at = (const uint8_t *)bytes;
    uint64_t hash = 14695981039346656037ull ^ (uint64_t)size;
    size_t index = 0u;
    for (; index + 8u <= size; index += 8u) {
        uint64_t word;
        memcpy(&word, at + index, sizeof(word));
        hash = (hash ^ SDL_Swap64LE(word)) * 1099511628211ull;
        hash ^= hash >> 32;
    }
    uint64_t tail = 0u;
    for (uint32_t shift = 0u; index < size; ++index, shift += 8u) {
        tail |= (uint64_t)at[index] << shift;
    }
    hash = (hash ^ tail) * 1099511628211ull;
    /* (splitmix64's finaliser) */
    hash ^= hash >> 30;
    hash *= 0xbf58476d1ce4e5b9ull;
    hash ^= hash >> 27;
    hash *= 0x94d049bb133111ebull;
    hash ^= hash >> 31;
    return hash;
}

static void btbh_gpu_pipeline_cache_put32(uint8_t *at, uint32_t value) {
    value = SDL_Swap32LE(value);
    memcpy(at, &value, sizeof(value));
}

static void btbh_gpu_pipeline_cache_put64(uint8_t *at, uint64_t value) {
    value = SDL_Swap64LE(value);
    memcpy(at, &value, sizeof(value));
}

static uint32_t btbh_gpu_pipeline_cache_get32(const uint8_t *at) {
    uint32_t value;
    memcpy(&value, at, sizeof(value));
    return SDL_Swap32LE(value);
}

static uint64_t btbh_gpu_pipeline_cache_get64(const uint8_t *at) {
    uint64_t value;
    memcpy(&value, at, sizeof(value));
    return SDL_Swap64LE(value);
}

static void btbh_gpu_pipeline_cache_read_header(const uint8_t *at, BTBHGPUVulkanCacheHeader *header) {
    /* (The driver's byte order, the host's.) */
    memcpy(&header->header_size, at, 4u);
    memcpy(&header->header_version, at + 4u, 4u);
    memcpy(&header->vendor_id, at + 8u, 4u);
    memcpy(&header->device_id, at + 12u, 4u);
    memcpy(header->uuid, at + 16u, 16u);
}

static uint64_t btbh_gpu_pipeline_cache_pipelines(void) {
    BTBHGPUCreationStats stats;
    btbh_gpu_creation_stats(&stats);
    return stats.graphics_pipelines + stats.compute_pipelines;
}

static double btbh_gpu_pipeline_cache_milliseconds(uint64_t started_ticks) {
    return (double)(SDL_GetTicksNS() - started_ticks) / 1000000.0;
}

/* The now of the prewarms' 2 s (SDL_GetTicksNS unless a test put its own clock in). */
static uint64_t btbh_gpu_pipeline_cache_now(const BTBHGPUPipelineCache *cache) {
    return cache->clock != NULL ? cache->clock() : SDL_GetTicksNS();
}

static const char *btbh_gpu_pipeline_cache_state_name(BTBHGPUPipelineCacheState state) {
    switch (state) {
        case BTBH_GPU_PIPELINE_CACHE_OFF: return "off";
        case BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE: return "unavailable";
        case BTBH_GPU_PIPELINE_CACHE_EMPTY: return "empty";
        case BTBH_GPU_PIPELINE_CACHE_LOADED: return "loaded";
        case BTBH_GPU_PIPELINE_CACHE_REJECTED: return "rejected";
        default: return "?";
    }
}

/* The state and its reason, with a few words of detail (or NULL). */
static void btbh_gpu_pipeline_cache_set(
    BTBHGPUPipelineCache *cache,
    BTBHGPUPipelineCacheState state,
    BTBHGPUPipelineCacheReason reason,
    const char *detail,
    ...
) {
    cache->status.state = state;
    cache->status.reason = reason;
    char text[sizeof(cache->status.message)];
    text[0] = '\0';
    if (detail != NULL) {
        va_list arguments;
        va_start(arguments, detail);
        (void)vsnprintf(text, sizeof(text), detail, arguments);
        va_end(arguments);
    }
    /* (The reason's words, kept in message until the line is made.) */
    (void)snprintf(cache->status.message, sizeof(cache->status.message), "%s", text);
}

/* The load's line: logged once a device ("BTBH_GPU_PIPELINE_CACHE <file> (<whose>): " and the verdict), the verdict
   kept in the status (its state and reason first, so a long path doesn't cut them). */
static void btbh_gpu_pipeline_cache_say_load(BTBHGPUPipelineCache *cache) {
    char reason[sizeof(cache->status.message)];
    (void)snprintf(reason, sizeof(reason), "%s", cache->status.message);
    char verdict[512];
    const BTBHGPUPipelineCacheStatus *status = &cache->status;
    switch (status->state) {
        case BTBH_GPU_PIPELINE_CACHE_LOADED:
            (void)snprintf(verdict, sizeof(verdict),
                "loaded: %llu bytes (%llu of the driver's data) in %.1f ms; the driver's cache holds %llu bytes",
                (unsigned long long)status->file_bytes, (unsigned long long)status->loaded_bytes,
                status->load_milliseconds, (unsigned long long)status->driver_bytes_at_load);
            break;
        case BTBH_GPU_PIPELINE_CACHE_EMPTY:
            (void)snprintf(verdict, sizeof(verdict),
                "empty (%s) in %.1f ms; the driver's cache holds %llu bytes; the first save with pipelines in it writes "
                "the file", reason, status->load_milliseconds, (unsigned long long)status->driver_bytes_at_load);
            break;
        case BTBH_GPU_PIPELINE_CACHE_REJECTED:
            (void)snprintf(verdict, sizeof(verdict),
                "rejected (%s): %llu bytes, nothing handed to the driver, in %.1f ms; the cache starts empty (the "
                "driver's %llu bytes), the first save with pipelines in it replaces the file",
                reason, (unsigned long long)status->file_bytes, status->load_milliseconds,
                (unsigned long long)status->driver_bytes_at_load);
            break;
        default:
            (void)snprintf(verdict, sizeof(verdict), "%s (%s); nothing is read or written",
                btbh_gpu_pipeline_cache_state_name(status->state), reason);
            break;
    }
    SDL_Log("BTBH_GPU_PIPELINE_CACHE %s (%s): %s", cache->path, cache->source, verdict);
    (void)snprintf(cache->status.message, sizeof(cache->status.message), "%s", verdict);
}

/* A save's outcome: kept in the status, logged when `say`. */
static void btbh_gpu_pipeline_cache_say_save(BTBHGPUPipelineCache *cache, bool say, const char *format, ...) {
    char text[512];
    va_list arguments;
    va_start(arguments, format);
    (void)vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    (void)snprintf(cache->status.save_message, sizeof(cache->status.save_message), "%s", text);
    if (say) {
        SDL_Log("BTBH_GPU_PIPELINE_CACHE %s: %s", cache->path, text);
    }
}

/* ---- the live files (one live device per file) ---- */

/* Registers the cache's path; false when another live cache holds it. */
static bool btbh_gpu_pipeline_cache_register(BTBHGPUPipelineCache *cache) {
    bool held = false;
    SDL_LockSpinlock(&btbh_gpu_pipeline_cache_live_lock);
    for (const BTBHGPUPipelineCache *live = btbh_gpu_pipeline_cache_live; live != NULL; live = live->next_live) {
        if (strcmp(live->path, cache->path) == 0) {
            held = true;
            break;
        }
    }
    if (!held) {
        cache->next_live = btbh_gpu_pipeline_cache_live;
        btbh_gpu_pipeline_cache_live = cache;
        cache->registered = true;
    }
    SDL_UnlockSpinlock(&btbh_gpu_pipeline_cache_live_lock);
    return !held;
}

static void btbh_gpu_pipeline_cache_unregister(BTBHGPUPipelineCache *cache) {
    if (!cache->registered) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_pipeline_cache_live_lock);
    for (BTBHGPUPipelineCache **link = &btbh_gpu_pipeline_cache_live; *link != NULL; link = &(*link)->next_live) {
        if (*link == cache) {
            *link = cache->next_live;
            break;
        }
    }
    SDL_UnlockSpinlock(&btbh_gpu_pipeline_cache_live_lock);
    cache->registered = false;
    cache->next_live = NULL;
}

/* ---- before and after the device's creation ---- */

/* The environment's value, its spaces, tabs and line ends around it left out (*length its length; a value of only
   those is unset), for telling "0" and a switch's value apart from a file: once, the same for both (delta review
   S2). The path itself is taken as given. */
static const char *btbh_gpu_pipeline_cache_trimmed(const char *value, size_t *length) {
    *length = 0u;
    if (value == NULL) {
        return "";
    }
    while (*value == ' ' || *value == '\t' || *value == '\r' || *value == '\n') {
        value += 1;
    }
    size_t end = strlen(value);
    while (end > 0u && (value[end - 1u] == ' ' || value[end - 1u] == '\t' || value[end - 1u] == '\r' ||
        value[end - 1u] == '\n')) {
        end -= 1u;
    }
    *length = end;
    return value;
}

/* Whether the (trimmed) value looks like a switch ("1", "on", "true", "yes", "off", "false", "no"; any case), not a
   file: refused (review nit 6), rather than a file named "1". "0" is the documented off. */
static bool btbh_gpu_pipeline_cache_switch_value(const char *value, size_t length) {
    static const char *const words[] = {"1", "on", "true", "yes", "off", "false", "no"};
    for (size_t index = 0u; index < SDL_arraysize(words); ++index) {
        if (strlen(words[index]) == length && SDL_strncasecmp(value, words[index], length) == 0) {
            return true;
        }
    }
    return false;
}

BTBHGPUPipelineCache *btbh_gpu_pipeline_cache_prepare(
    SDL_PropertiesID properties,
    BTBHGPUBackendRequest backend,
    const char *host_path
) {
    const char *environment = SDL_getenv("BTBH_GPU_PIPELINE_CACHE");
    size_t trimmed_length = 0u;
    const char *trimmed = btbh_gpu_pipeline_cache_trimmed(environment, &trimmed_length);
    const bool environment_set = trimmed_length > 0u;
    const bool host_set = host_path != NULL && host_path[0] != '\0';
    const bool turned_off = environment_set && trimmed_length == 1u && trimmed[0] == '0';
    const bool switch_value = environment_set && !turned_off &&
        btbh_gpu_pipeline_cache_switch_value(trimmed, trimmed_length);
    if ((!environment_set || turned_off) && !host_set) {
        /* (No file named: nothing at all, as before 0.27.0.) */
        return NULL;
    }
    BTBHGPUPipelineCache *cache = (BTBHGPUPipelineCache *)calloc(1u, sizeof(*cache));
    if (cache == NULL) {
        SDL_Log("BTBH_GPU_PIPELINE_CACHE: error: no memory for the pipeline cache; the device runs without it");
        return NULL;
    }
    const char *path = environment_set && !turned_off ? environment : host_path;
    if (environment_set && !turned_off) {
        (void)snprintf(cache->source, sizeof(cache->source), host_set ? "BTBH_GPU_PIPELINE_CACHE's, over the host's" :
            "BTBH_GPU_PIPELINE_CACHE's");
    } else {
        (void)snprintf(cache->source, sizeof(cache->source), "the host's");
    }
    const size_t length = strlen(path);
    (void)snprintf(cache->path, sizeof(cache->path), "%s", path);
    if (turned_off) {
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_OFF, BTBH_GPU_PIPELINE_CACHE_TURNED_OFF,
            "turned off by BTBH_GPU_PIPELINE_CACHE=0");
        return cache;
    }
    if (switch_value) {
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_OFF, BTBH_GPU_PIPELINE_CACHE_ENVIRONMENT_INVALID,
            "error: BTBH_GPU_PIPELINE_CACHE=%s is a switch's value, not a file: the cache stays off (name a file, or 0 "
            "for off)", path);
        return cache;
    }
    if (length >= sizeof(cache->path)) {
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE, BTBH_GPU_PIPELINE_CACHE_PATH_TOO_LONG,
            "the path is %zu bytes, past the %u it may have", length, (unsigned)(sizeof(cache->path) - 1u));
        return cache;
    }
    if (backend != BTBH_GPU_BACKEND_VULKAN) {
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE, BTBH_GPU_PIPELINE_CACHE_NOT_VULKAN,
            "the cache is Vulkan's; this device is %s's", btbh_gpu_backend_driver_name(backend) != NULL ?
            btbh_gpu_backend_driver_name(backend) : "another backend");
        return cache;
    }
    if (!btbh_gpu_pipeline_cache_register(cache)) {
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE, BTBH_GPU_PIPELINE_CACHE_FILE_IN_USE,
            "another live device holds this file");
        return cache;
    }
    cache->lock = SDL_CreateMutex();
    if (cache->lock == NULL || !SDL_SetBooleanProperty(properties, BTBH_GPU_SDL_VK_CACHE_CREATE_BOOLEAN, true)) {
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE, BTBH_GPU_PIPELINE_CACHE_NO_MEMORY,
            "no memory for its state: %s", SDL_GetError());
        btbh_gpu_pipeline_cache_unregister(cache);
        return cache;
    }
    /* (This process's temporary: two processes on one file never write into the same one; review nit 4.) */
    (void)snprintf(cache->temporary, sizeof(cache->temporary), "%s.%lu.tmp", cache->path,
        btbh_gpu_pipeline_cache_process_id());
    cache->pending = true;
    cache->status.state = BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE;
    return cache;
}

/* The file's checks (btbh_gpu.h), the cache's verdict set; true when its data may go to the driver. */
static bool btbh_gpu_pipeline_cache_check(BTBHGPUPipelineCache *cache, const uint8_t *file, size_t size) {
    const BTBHGPUPipelineCacheState rejected = BTBH_GPU_PIPELINE_CACHE_REJECTED;
    if (size < BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES) {
        btbh_gpu_pipeline_cache_set(cache, rejected, BTBH_GPU_PIPELINE_CACHE_TRUNCATED,
            "cut short: shorter than its %u-byte header", (unsigned)BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES);
        return false;
    }
    if (memcmp(file, BTBH_GPU_PIPELINE_CACHE_MAGIC, 8u) != 0) {
        btbh_gpu_pipeline_cache_set(cache, rejected, BTBH_GPU_PIPELINE_CACHE_BAD_MAGIC,
            "not a pipeline cache file of the renderer's (no BTBHVKPC)");
        return false;
    }
    const uint32_t format = btbh_gpu_pipeline_cache_get32(file + BTBH_GPU_PIPELINE_CACHE_AT_FORMAT);
    const uint32_t header_size = btbh_gpu_pipeline_cache_get32(file + BTBH_GPU_PIPELINE_CACHE_AT_HEADER_SIZE);
    if (format != BTBH_GPU_PIPELINE_CACHE_FORMAT || header_size != BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES ||
        btbh_gpu_pipeline_cache_get32(file + BTBH_GPU_PIPELINE_CACHE_AT_RESERVED) != 0u) {
        btbh_gpu_pipeline_cache_set(cache, rejected, BTBH_GPU_PIPELINE_CACHE_FORMAT_VERSION,
            "another format: version %u, a %u-byte header (this renderer's: version %u, %u bytes)", (unsigned)format,
            (unsigned)header_size, (unsigned)BTBH_GPU_PIPELINE_CACHE_FORMAT,
            (unsigned)BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES);
        return false;
    }
    const uint32_t major = btbh_gpu_pipeline_cache_get32(file + BTBH_GPU_PIPELINE_CACHE_AT_MAJOR);
    const uint32_t minor = btbh_gpu_pipeline_cache_get32(file + BTBH_GPU_PIPELINE_CACHE_AT_MINOR);
    const uint32_t patch = btbh_gpu_pipeline_cache_get32(file + BTBH_GPU_PIPELINE_CACHE_AT_PATCH);
    if (major != BTBH_GPU_VERSION_MAJOR || minor != BTBH_GPU_VERSION_MINOR || patch != BTBH_GPU_VERSION_PATCH) {
        btbh_gpu_pipeline_cache_set(cache, rejected, BTBH_GPU_PIPELINE_CACHE_RENDERER_VERSION,
            "written by renderer %u.%u.%u, this is %u.%u.%u", (unsigned)major, (unsigned)minor, (unsigned)patch,
            (unsigned)BTBH_GPU_VERSION_MAJOR, (unsigned)BTBH_GPU_VERSION_MINOR, (unsigned)BTBH_GPU_VERSION_PATCH);
        return false;
    }
    const uint64_t data_size = btbh_gpu_pipeline_cache_get64(file + BTBH_GPU_PIPELINE_CACHE_AT_DATA_SIZE);
    const uint64_t have = (uint64_t)(size - BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES);
    if (have < data_size) {
        btbh_gpu_pipeline_cache_set(cache, rejected, BTBH_GPU_PIPELINE_CACHE_TRUNCATED,
            "cut short: %llu bytes of the driver's data, its header says %llu", (unsigned long long)have,
            (unsigned long long)data_size);
        return false;
    }
    if (have > data_size) {
        btbh_gpu_pipeline_cache_set(cache, rejected, BTBH_GPU_PIPELINE_CACHE_SIZE_MISMATCH,
            "%llu bytes of the driver's data, its header says %llu (appended to)", (unsigned long long)have,
            (unsigned long long)data_size);
        return false;
    }
    const uint8_t *data = file + BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES;
    if (btbh_gpu_pipeline_cache_hash(data, (size_t)data_size) !=
        btbh_gpu_pipeline_cache_get64(file + BTBH_GPU_PIPELINE_CACHE_AT_HASH)) {
        btbh_gpu_pipeline_cache_set(cache, rejected, BTBH_GPU_PIPELINE_CACHE_HASH_MISMATCH,
            "corrupt: the driver's data doesn't match its hash");
        return false;
    }
    /* The driver's own header against the device's. */
    if (data_size < BTBH_GPU_VK_CACHE_HEADER_BYTES) {
        btbh_gpu_pipeline_cache_set(cache, rejected, BTBH_GPU_PIPELINE_CACHE_VULKAN_HEADER,
            "the driver's data is shorter than the Vulkan pipeline cache header");
        return false;
    }
    BTBHGPUVulkanCacheHeader header;
    btbh_gpu_pipeline_cache_read_header(data, &header);
    const BTBHGPUVulkanCacheHeader *device = &cache->device_header;
    if (header.header_size < BTBH_GPU_VK_CACHE_HEADER_BYTES || (uint64_t)header.header_size > data_size ||
        header.header_version != BTBH_GPU_VK_CACHE_HEADER_VERSION_ONE || header.header_size != device->header_size) {
        btbh_gpu_pipeline_cache_set(cache, rejected, BTBH_GPU_PIPELINE_CACHE_VULKAN_HEADER,
            "the driver's header is %u bytes, version %u (the device's: %u bytes, version %u)",
            (unsigned)header.header_size, (unsigned)header.header_version, (unsigned)device->header_size,
            (unsigned)device->header_version);
        return false;
    }
    if (header.vendor_id != device->vendor_id) {
        btbh_gpu_pipeline_cache_set(cache, rejected, BTBH_GPU_PIPELINE_CACHE_OTHER_VENDOR,
            "another GPU vendor's: vendorID 0x%x, the device's 0x%x", (unsigned)header.vendor_id,
            (unsigned)device->vendor_id);
        return false;
    }
    if (header.device_id != device->device_id) {
        btbh_gpu_pipeline_cache_set(cache, rejected, BTBH_GPU_PIPELINE_CACHE_OTHER_DEVICE,
            "another GPU's: deviceID 0x%x, the device's 0x%x", (unsigned)header.device_id,
            (unsigned)device->device_id);
        return false;
    }
    if (memcmp(header.uuid, device->uuid, sizeof(header.uuid)) != 0) {
        btbh_gpu_pipeline_cache_set(cache, rejected, BTBH_GPU_PIPELINE_CACHE_OTHER_DRIVER,
            "another driver's: the pipelineCacheUUID differs (a driver update)");
        return false;
    }
    return true;
}

/* An UNAVAILABLE verdict at the load: the file is let go (another device may take it, review nit 10) and the line
   said. */
static void btbh_gpu_pipeline_cache_unusable(BTBHGPUPipelineCache *cache) {
    btbh_gpu_pipeline_cache_unregister(cache);
    btbh_gpu_pipeline_cache_say_load(cache);
}

void btbh_gpu_pipeline_cache_open(BTBHGPUPipelineCache *cache, SDL_GPUDevice *gpu) {
    if (cache == NULL) {
        return;
    }
    cache->gpu = gpu;
    if (!cache->pending) {
        btbh_gpu_pipeline_cache_say_load(cache);
        return;
    }
    cache->pending = false;
    const uint64_t started_ticks = SDL_GetTicksNS();
    const SDL_PropertiesID properties = SDL_GetGPUDeviceProperties(gpu);
    const BTBHGPUSDLVulkanPipelineCacheHooks *hooks = (const BTBHGPUSDLVulkanPipelineCacheHooks *)SDL_GetPointerProperty(
        properties,
        BTBH_GPU_SDL_VK_CACHE_HOOKS_POINTER,
        NULL
    );
    if (hooks == NULL) {
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE, BTBH_GPU_PIPELINE_CACHE_SDL_UNPATCHED,
            "this SDL has no pipeline cache: build it with patches/sdl-vk-pipeline-cache.patch");
        btbh_gpu_pipeline_cache_unusable(cache);
        return;
    }
    /* (A struct's size and version first: Round 10's version 1 has no set_data.) */
    if (hooks->version != BTBH_GPU_SDL_VK_CACHE_HOOKS_VERSION || hooks->size < sizeof(*hooks) ||
        hooks->get_data == NULL || hooks->set_data == NULL) {
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE, BTBH_GPU_PIPELINE_CACHE_SDL_PATCH_VERSION,
            "SDL's patch has hook version %u, this renderer takes %u: build SDL with this renderer's "
            "patches/sdl-vk-pipeline-cache.patch", (unsigned)hooks->version,
            (unsigned)BTBH_GPU_SDL_VK_CACHE_HOOKS_VERSION);
        btbh_gpu_pipeline_cache_unusable(cache);
        return;
    }
    cache->hook_table = *hooks;
    hooks = &cache->hook_table;
    /* The device's own header: its empty cache's data starts with it. */
    size_t empty_size = 0u;
    uint8_t *empty = NULL;
    const char *no_header = NULL;
    if (!hooks->get_data(gpu, NULL, &empty_size)) {
        no_header = SDL_GetError();
    } else if (empty_size < BTBH_GPU_VK_CACHE_HEADER_BYTES || empty_size > BTBH_GPU_PIPELINE_CACHE_MAX_BYTES) {
        no_header = "its size is out of range";
    } else if ((empty = (uint8_t *)malloc(empty_size)) == NULL) {
        no_header = "no memory";
    } else {
        size_t got = empty_size;
        if (!hooks->get_data(gpu, empty, &got)) {
            no_header = SDL_GetError();
        } else if (got > empty_size || got < BTBH_GPU_VK_CACHE_HEADER_BYTES) {
            no_header = "it gave a size out of range";
        } else {
            btbh_gpu_pipeline_cache_read_header(empty, &cache->device_header);
            if (cache->device_header.header_version != BTBH_GPU_VK_CACHE_HEADER_VERSION_ONE ||
                cache->device_header.header_size < BTBH_GPU_VK_CACHE_HEADER_BYTES ||
                cache->device_header.header_size > got) {
                no_header = "its header isn't VkPipelineCacheHeaderVersionOne";
            }
        }
    }
    free(empty);
    if (no_header != NULL) {
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE, BTBH_GPU_PIPELINE_CACHE_DRIVER_NO_CACHE,
            "the device's cache gave no header the renderer knows (%llu bytes: %s)", (unsigned long long)empty_size,
            no_header);
        btbh_gpu_pipeline_cache_unusable(cache);
        return;
    }
    cache->empty_size = empty_size;
    cache->status.driver_bytes_at_load = empty_size;
    cache->pipelines_at_save = btbh_gpu_pipeline_cache_pipelines();

    /* The file. */
    SDL_PathInfo info;
    SDL_zero(info);
    uint8_t *file = NULL;
    size_t file_size = 0u;
    if (!SDL_GetPathInfo(cache->path, &info)) {
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_EMPTY, BTBH_GPU_PIPELINE_CACHE_NO_FILE,
            "no file yet: a first start");
    } else if (info.type != SDL_PATHTYPE_FILE) {
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_REJECTED, BTBH_GPU_PIPELINE_CACHE_READ_FAILED,
            "the path isn't a file");
    } else if (info.size > (Uint64)BTBH_GPU_PIPELINE_CACHE_MAX_BYTES) {
        cache->status.file_bytes = info.size;
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_REJECTED, BTBH_GPU_PIPELINE_CACHE_TOO_LARGE,
            "%llu bytes, past BTBH_GPU_PIPELINE_CACHE_MAX_BYTES (%u): not read", (unsigned long long)info.size,
            (unsigned)BTBH_GPU_PIPELINE_CACHE_MAX_BYTES);
    } else if ((file = (uint8_t *)SDL_LoadFile(cache->path, &file_size)) == NULL) {
        cache->status.file_bytes = info.size;
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_REJECTED, BTBH_GPU_PIPELINE_CACHE_READ_FAILED,
            "couldn't be read: %s", SDL_GetError());
    } else {
        cache->status.file_bytes = file_size;
        if (file_size > BTBH_GPU_PIPELINE_CACHE_MAX_BYTES) {
            /* (It grew between the look and the read.) */
            btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_REJECTED, BTBH_GPU_PIPELINE_CACHE_TOO_LARGE,
                "%llu bytes, past BTBH_GPU_PIPELINE_CACHE_MAX_BYTES (%u)", (unsigned long long)file_size,
                (unsigned)BTBH_GPU_PIPELINE_CACHE_MAX_BYTES);
        } else if (btbh_gpu_pipeline_cache_check(cache, file, file_size)) {
            const uint8_t *data = file + BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES;
            const size_t data_size = file_size - BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES;
            if (hooks->set_data(gpu, data, data_size)) {
                btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_LOADED, BTBH_GPU_PIPELINE_CACHE_REASON_NONE,
                    NULL);
                cache->status.loaded_bytes = data_size;
                cache->data_known = true;
                cache->known_size = data_size;
                cache->known_hash = btbh_gpu_pipeline_cache_get64(file + BTBH_GPU_PIPELINE_CACHE_AT_HASH);
            } else {
                btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_REJECTED,
                    BTBH_GPU_PIPELINE_CACHE_DRIVER_REFUSED, "every check passed, SDL refused it: %s", SDL_GetError());
            }
        }
    }
    SDL_free(file);
    if (cache->status.state == BTBH_GPU_PIPELINE_CACHE_LOADED) {
        size_t now = 0u;
        if (hooks->get_data(gpu, NULL, &now)) {
            cache->status.driver_bytes_at_load = now;
        }
        /* (The size query that goes with the file's data, whatever it says against the file's size.) */
        cache->known_query_size = now;
    }
    cache->size_looked_ticks = btbh_gpu_pipeline_cache_now(cache);
    cache->hooks = hooks;
    cache->status.load_milliseconds = btbh_gpu_pipeline_cache_milliseconds(started_ticks);
    btbh_gpu_pipeline_cache_say_load(cache);
}

/* ---- saves ---- */

/* Whether the file is there with the size it was written or loaded with (review nit 7: a file deleted under the
   process is written again, not taken as unchanged). */
static bool btbh_gpu_pipeline_cache_file_holds(const BTBHGPUPipelineCache *cache) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(cache->path, &info) && info.type == SDL_PATHTYPE_FILE &&
        info.size == (Uint64)cache->known_size + BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES;
}

/* Whether the driver's cache may hold what the file doesn't: a pipeline the renderer counted since the last load or
   save, or (when `look`: a driver call) a size query's answer other than the one that went with the file (SDL's own
   blit pipelines, which no count sees: review nit 2) that isn't the empty cache's. */
static bool btbh_gpu_pipeline_cache_maybe_changed(BTBHGPUPipelineCache *cache, bool look) {
    if (btbh_gpu_pipeline_cache_pipelines() != cache->pipelines_at_save) {
        return true;
    }
    if (!look) {
        return false;
    }
    size_t size = 0u;
    if (!cache->hooks->get_data(cache->gpu, NULL, &size)) {
        return true;
    }
    return size > cache->empty_size && (!cache->data_known || size != cache->known_query_size);
}

/* A save that wrote nothing as the file already holds the data, or as there is none (an empty cache): the counters,
   the words (logged once a device). */
static void btbh_gpu_pipeline_cache_unchanged(
    BTBHGPUPipelineCache *cache,
    uint64_t pipelines,
    const char *why,
    const char *what
) {
    cache->pipelines_at_save = pipelines;
    cache->last_failed = false;
    cache->status.unchanged_saves += 1u;
    btbh_gpu_pipeline_cache_say_save(cache, !cache->said_unchanged, "unchanged (%s): %s; not written%s", why, what,
        cache->said_unchanged ? "" : " (said once a device)");
    cache->said_unchanged = true;
}

/* A failed save: the counters, the words, the line; the file as it was, and pipelines_at_save as it was so a later
   save tries again (no sooner than 2 s after a prewarm's: review nit 1). */
static bool btbh_gpu_pipeline_cache_failed(BTBHGPUPipelineCache *cache, const char *why, const char *problem) {
    cache->last_failed = true;
    cache->status.failed_saves += 1u;
    btbh_gpu_pipeline_cache_say_save(cache, true, "error: not saved (%s): %s; the file is as it was", why, problem);
    return false;
}

/* Writes the driver's data when the file doesn't hold it (under the cache's lock); true when the file holds it
   afterwards, or when the driver's cache is empty (nothing to write). */
static bool btbh_gpu_pipeline_cache_save_locked(BTBHGPUPipelineCache *cache, const char *why) {
    const uint64_t started_ticks = SDL_GetTicksNS();
    const uint64_t saved_ticks = btbh_gpu_pipeline_cache_now(cache);
    const uint64_t pipelines = btbh_gpu_pipeline_cache_pipelines();
    const uint64_t made = pipelines - cache->pipelines_at_save;
    cache->saved_once = true;
    cache->saved_ticks = saved_ticks;
    cache->size_looked_ticks = saved_ticks;
    const BTBHGPUSDLVulkanPipelineCacheHooks *hooks = cache->hooks;
    char problem[256];
    size_t size = 0u;
    if (!hooks->get_data(cache->gpu, NULL, &size)) {
        (void)snprintf(problem, sizeof(problem), "the driver gave no size (%s)", SDL_GetError());
        return btbh_gpu_pipeline_cache_failed(cache, why, problem);
    }
    /* Nothing new: the size query's answer that went with the file, no counted pipeline since, the file there. No
       data read. */
    if (cache->data_known && size == cache->known_query_size && made == 0u &&
        btbh_gpu_pipeline_cache_file_holds(cache)) {
        btbh_gpu_pipeline_cache_unchanged(cache, pipelines, why, "no pipeline made since the last load or save");
        return true;
    }
    /* An empty cache is never written (a rejected file stays until there is something to replace it with). */
    if (size <= cache->empty_size) {
        btbh_gpu_pipeline_cache_unchanged(cache, pipelines, why, "the driver's cache is empty");
        return true;
    }
    /* The data, into a buffer of the size just asked (its capacity kept apart from the size the driver gives back:
       the data call may write less, never more), then the size again: a cache whose size moved meanwhile (pipelines
       made on another thread) is read again at its new size and written if it held still that time; if it moved
       again, nothing is written and a later save tries again (review M1). get_data fails rather than give part of the
       data (VK_INCOMPLETE). */
    uint8_t *bytes = NULL;
    size_t got = 0u;
    for (uint32_t attempt = 0u;; ++attempt) {
        if (size > BTBH_GPU_PIPELINE_CACHE_MAX_BYTES - BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES) {
            (void)snprintf(problem, sizeof(problem), "the driver's data (%llu bytes) is past "
                "BTBH_GPU_PIPELINE_CACHE_MAX_BYTES", (unsigned long long)size);
            return btbh_gpu_pipeline_cache_failed(cache, why, problem);
        }
        const size_t capacity = size;
        bytes = (uint8_t *)malloc(capacity + BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES);
        if (bytes == NULL) {
            return btbh_gpu_pipeline_cache_failed(cache, why, "no memory");
        }
        got = capacity;
        const bool read = hooks->get_data(cache->gpu, bytes + BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES, &got);
        char read_error[160];
        (void)snprintf(read_error, sizeof(read_error), "%s", read ? "" : SDL_GetError());
        if (read && (got > capacity || got < BTBH_GPU_VK_CACHE_HEADER_BYTES)) {
            free(bytes);
            (void)snprintf(problem, sizeof(problem), "the driver gave %llu bytes for a buffer of %llu",
                (unsigned long long)got, (unsigned long long)capacity);
            return btbh_gpu_pipeline_cache_failed(cache, why, problem);
        }
        size_t now = 0u;
        if (!hooks->get_data(cache->gpu, NULL, &now)) {
            free(bytes);
            (void)snprintf(problem, sizeof(problem), "the driver gave no size (%s)", SDL_GetError());
            return btbh_gpu_pipeline_cache_failed(cache, why, problem);
        }
        if (read && now == capacity) {
            /* (Read whole, and the cache the size it was before the read.) */
            break;
        }
        free(bytes);
        bytes = NULL;
        if (!read && now == capacity) {
            /* (The same size, and still no data: the driver's own failure.) */
            (void)snprintf(problem, sizeof(problem), "the driver gave no data (%s)", read_error);
            return btbh_gpu_pipeline_cache_failed(cache, why, problem);
        }
        if (attempt >= 1u) {
            (void)snprintf(problem, sizeof(problem), "the driver's cache changed while it was read (%llu bytes, then "
                "%llu: pipelines being made); a later save tries again", (unsigned long long)capacity,
                (unsigned long long)now);
            return btbh_gpu_pipeline_cache_failed(cache, why, problem);
        }
        size = now;
    }
    /* (The size query's answer that held still over the read: what goes with these bytes.) */
    const size_t query_size = size;
    /* (The bytes the driver gave hold no more than an empty cache's: nothing to write; delta review S10.) */
    if (got <= cache->empty_size) {
        free(bytes);
        btbh_gpu_pipeline_cache_unchanged(cache, pipelines, why, "the driver's cache is empty");
        return true;
    }
    /* (The data's own header is the device's, whole within the bytes given, as the next load will want it.) */
    BTBHGPUVulkanCacheHeader header;
    btbh_gpu_pipeline_cache_read_header(bytes + BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES, &header);
    if (header.header_size != cache->device_header.header_size || (size_t)header.header_size > got ||
        header.header_version != cache->device_header.header_version ||
        header.vendor_id != cache->device_header.vendor_id || header.device_id != cache->device_header.device_id ||
        memcmp(header.uuid, cache->device_header.uuid, sizeof(header.uuid)) != 0) {
        free(bytes);
        return btbh_gpu_pipeline_cache_failed(cache, why, "the driver's data doesn't start with the device's header");
    }
    size = got;
    const uint64_t hash = btbh_gpu_pipeline_cache_hash(bytes + BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES, size);
    cache->status.driver_bytes = size;
    if (cache->data_known && cache->known_size == size && cache->known_hash == hash &&
        btbh_gpu_pipeline_cache_file_holds(cache)) {
        free(bytes);
        cache->known_query_size = query_size;
        char what[160];
        (void)snprintf(what, sizeof(what), "%llu bytes of the driver's data, as the file holds (%llu pipelines made "
            "since the last load or save)", (unsigned long long)size, (unsigned long long)made);
        btbh_gpu_pipeline_cache_unchanged(cache, pipelines, why, what);
        return true;
    }
    memcpy(bytes, BTBH_GPU_PIPELINE_CACHE_MAGIC, 8u);
    btbh_gpu_pipeline_cache_put32(bytes + BTBH_GPU_PIPELINE_CACHE_AT_FORMAT, BTBH_GPU_PIPELINE_CACHE_FORMAT);
    btbh_gpu_pipeline_cache_put32(bytes + BTBH_GPU_PIPELINE_CACHE_AT_HEADER_SIZE, BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES);
    btbh_gpu_pipeline_cache_put32(bytes + BTBH_GPU_PIPELINE_CACHE_AT_MAJOR, BTBH_GPU_VERSION_MAJOR);
    btbh_gpu_pipeline_cache_put32(bytes + BTBH_GPU_PIPELINE_CACHE_AT_MINOR, BTBH_GPU_VERSION_MINOR);
    btbh_gpu_pipeline_cache_put32(bytes + BTBH_GPU_PIPELINE_CACHE_AT_PATCH, BTBH_GPU_VERSION_PATCH);
    btbh_gpu_pipeline_cache_put32(bytes + BTBH_GPU_PIPELINE_CACHE_AT_RESERVED, 0u);
    btbh_gpu_pipeline_cache_put64(bytes + BTBH_GPU_PIPELINE_CACHE_AT_DATA_SIZE, (uint64_t)size);
    btbh_gpu_pipeline_cache_put64(bytes + BTBH_GPU_PIPELINE_CACHE_AT_HASH, hash);
    const size_t total = size + BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES;
    /* This process's temporary beside the file (a leftover of its own is written over), closed, then renamed over
       the file. */
    SDL_IOStream *stream = SDL_IOFromFile(cache->temporary, "wb");
    bool written = stream != NULL && SDL_WriteIO(stream, bytes, total) == total;
    if (stream != NULL) {
        written = SDL_CloseIO(stream) && written;
    }
    written = written && SDL_RenamePath(cache->temporary, cache->path);
    free(bytes);
    if (!written) {
        const char *error = SDL_GetError();
        (void)snprintf(problem, sizeof(problem), "%s", error != NULL ? error : "");
        (void)SDL_RemovePath(cache->temporary);
        return btbh_gpu_pipeline_cache_failed(cache, why, problem);
    }
    cache->pipelines_at_save = pipelines;
    cache->last_failed = false;
    cache->data_known = true;
    cache->known_size = size;
    cache->known_query_size = query_size;
    cache->known_hash = hash;
    cache->status.saves += 1u;
    cache->status.saved_bytes = total;
    cache->status.save_milliseconds = btbh_gpu_pipeline_cache_milliseconds(started_ticks);
    btbh_gpu_pipeline_cache_say_save(cache, true,
        "saved %llu bytes (%llu of the driver's data) in %.1f ms (%s; %llu pipelines made since the last load or save)",
        (unsigned long long)total, (unsigned long long)size, cache->status.save_milliseconds, why,
        (unsigned long long)made);
    return true;
}

void btbh_gpu_pipeline_cache_prewarm_end(BTBHGPUDevice *device, uint32_t pipelines_made) {
    if (device == NULL || device->pipeline_cache == NULL || device->pipeline_cache->hooks == NULL) {
        return;
    }
    BTBHGPUPipelineCache *cache = device->pipeline_cache;
    SDL_LockMutex(cache->lock);
    /* (A prewarm in parts, v2's graphics measure, saves after its first part, then at most every 2 s, and the first
       call that makes nothing, or the frame's own prewarm after them, saves the rest: Round 10's throttle. After a
       failed save even a call that makes nothing waits the 2 s. With no counted pipeline since the last load or save,
       only SDL's uncounted ones could be new: the driver's size is asked at most every 2 s then, so a host that
       prewarms every frame calls the driver no more often than that (delta review S1).) */
    const uint64_t now = btbh_gpu_pipeline_cache_now(cache);
    const bool due = !cache->saved_once || now - cache->saved_ticks >= BTBH_GPU_PIPELINE_CACHE_SAVE_INTERVAL_NS ||
        (pipelines_made == 0u && !cache->last_failed);
    if (due) {
        bool changed = btbh_gpu_pipeline_cache_maybe_changed(cache, false);
        if (!changed && now - cache->size_looked_ticks >= BTBH_GPU_PIPELINE_CACHE_SAVE_INTERVAL_NS) {
            cache->size_looked_ticks = now;
            changed = btbh_gpu_pipeline_cache_maybe_changed(cache, true);
        }
        if (changed) {
            (void)btbh_gpu_pipeline_cache_save_locked(cache, "after a prewarm");
        }
    }
    SDL_UnlockMutex(cache->lock);
}

void btbh_gpu_pipeline_cache_close(BTBHGPUPipelineCache *cache) {
    if (cache == NULL) {
        return;
    }
    if (cache->hooks != NULL && cache->gpu != NULL) {
        SDL_LockMutex(cache->lock);
        if (btbh_gpu_pipeline_cache_maybe_changed(cache, true)) {
            (void)btbh_gpu_pipeline_cache_save_locked(cache, "at the device's shutdown");
        }
        SDL_UnlockMutex(cache->lock);
    }
    btbh_gpu_pipeline_cache_unregister(cache);
    if (cache->lock != NULL) {
        SDL_DestroyMutex(cache->lock);
    }
    free(cache);
}

bool btbh_gpu_pipeline_cache_test_get_data(
    BTBHGPUDevice *device,
    BTBHGPUPipelineCacheGetData get_data,
    BTBHGPUPipelineCacheGetData *original
) {
    if (device == NULL || device->pipeline_cache == NULL || device->pipeline_cache->hooks == NULL) {
        return false;
    }
    BTBHGPUPipelineCache *cache = device->pipeline_cache;
    SDL_LockMutex(cache->lock);
    const BTBHGPUSDLVulkanPipelineCacheHooks *sdl = (const BTBHGPUSDLVulkanPipelineCacheHooks *)SDL_GetPointerProperty(
        SDL_GetGPUDeviceProperties(cache->gpu),
        BTBH_GPU_SDL_VK_CACHE_HOOKS_POINTER,
        NULL
    );
    if (original != NULL) {
        *original = sdl != NULL ? sdl->get_data : NULL;
    }
    cache->hook_table.get_data = get_data != NULL ? get_data : (sdl != NULL ? sdl->get_data : NULL);
    SDL_UnlockMutex(cache->lock);
    return cache->hook_table.get_data != NULL;
}

bool btbh_gpu_pipeline_cache_test_clock(BTBHGPUDevice *device, BTBHGPUPipelineCacheClock clock) {
    if (device == NULL || device->pipeline_cache == NULL || device->pipeline_cache->hooks == NULL) {
        return false;
    }
    BTBHGPUPipelineCache *cache = device->pipeline_cache;
    SDL_LockMutex(cache->lock);
    cache->clock = clock;
    SDL_UnlockMutex(cache->lock);
    return true;
}

/* ---- the public calls (btbh_gpu.h) ---- */

BTBHGPUResult btbh_gpu_device_pipeline_cache_status(
    const BTBHGPUDevice *device,
    BTBHGPUPipelineCacheStatus *status
) {
    if (device == NULL || status == NULL || device->shutdown) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    BTBHGPUPipelineCache *cache = device->pipeline_cache;
    if (cache == NULL) {
        memset(status, 0, sizeof(*status));
        status->state = BTBH_GPU_PIPELINE_CACHE_OFF;
        status->reason = BTBH_GPU_PIPELINE_CACHE_REASON_NONE;
        return BTBH_GPU_OK;
    }
    if (cache->lock != NULL) {
        SDL_LockMutex(cache->lock);
    }
    *status = cache->status;
    if (cache->lock != NULL) {
        SDL_UnlockMutex(cache->lock);
    }
    return BTBH_GPU_OK;
}

BTBHGPUResult btbh_gpu_device_pipeline_cache_save(BTBHGPUDevice *device) {
    if (device == NULL || device->shutdown) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    BTBHGPUPipelineCache *cache = device->pipeline_cache;
    if (cache == NULL || cache->hooks == NULL) {
        return BTBH_GPU_OK;
    }
    SDL_LockMutex(cache->lock);
    const bool saved = btbh_gpu_pipeline_cache_save_locked(cache, "the host's save");
    SDL_UnlockMutex(cache->lock);
    return saved ? BTBH_GPU_OK : BTBH_GPU_DEVICE_FAILURE;
}
