/* The Vulkan pipeline cache (since 0.27.0, for Be The Bullet Hell v2's start on Android): the production form of Round
   10's diagnostic (diag/start-prewarm-round10, BTBH_GPU_DIAG_PIPELINE_CACHE). The rules a host sees are in btbh_gpu.h
   (BTBHGPUDeviceOptions and the notes above it); the internal calls in btbh_gpu_internal.h.

   - SDL 3.4's Vulkan backend makes its pipelines without a VkPipelineCache. patches/sdl-vk-pipeline-cache.patch gives
     a device one when asked (a creation property) and two hooks in the device's properties: get_data
     (vkGetPipelineCacheData) and set_data (the cache made anew from a file's data, after SDL's own header check). An
     unpatched SDL ignores the property and has no hook: the cache is then UNAVAILABLE and nothing else changes.
   - The order: btbh_gpu_pipeline_cache_prepare (before the device: the file's path, the property), the device made and
     validated, btbh_gpu_pipeline_cache_open (the hook; the device's own VkPipelineCacheHeaderVersionOne from its empty
     cache; the file read and checked against it; only then set_data), then saves (after prewarms, on the host's call,
     at the shutdown: btbh_gpu_pipeline_cache_close).
   - Saves and the status are under the cache's mutex: the host's save may come from another thread (an Android
     lifecycle callback) than the prewarm's. vkGetPipelineCacheData needs no external synchronisation against pipeline
     creation (the patch's cache is internally synchronised). */
#include "btbh_gpu_internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* What patches/sdl-vk-pipeline-cache.patch adds to SDL's Vulkan backend (hook version 2). */
#define BTBH_GPU_SDL_VK_CACHE_CREATE_BOOLEAN "SDL.gpu.device.create.vulkan.btbh_pipeline_cache"
#define BTBH_GPU_SDL_VK_CACHE_HOOKS_POINTER "SDL.gpu.device.vulkan.btbh_pipeline_cache"
#define BTBH_GPU_SDL_VK_CACHE_HOOKS_VERSION 2u
typedef struct BTBHGPUSDLVulkanPipelineCacheHooks {
    Uint32 version;
    Uint32 size;
    /* vkGetPipelineCacheData of the device's cache: data NULL, the size into *size; else up to *size bytes, *size set
       to what was written. False on failure (SDL's error set). */
    bool (SDLCALL *get_data)(SDL_GPUDevice *device, void *data, size_t *size);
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

struct BTBHGPUPipelineCache {
    /* Saves and the status (NULL only for an OFF or UNAVAILABLE state set before it was made). */
    SDL_Mutex *lock;
    SDL_GPUDevice *gpu;
    /* The patch's hook, once the cache is usable (EMPTY, LOADED, REJECTED); NULL: nothing is read or written. */
    const BTBHGPUSDLVulkanPipelineCacheHooks *hooks;
    BTBHGPUPipelineCacheStatus status;
    /* Set by _prepare when the device is asked for its cache; _open then decides. */
    bool pending;
    /* In the live files' list (one live device per file). */
    bool registered;
    struct BTBHGPUPipelineCache *next_live;
    /* The device's own header (from its empty cache). */
    BTBHGPUVulkanCacheHeader device_header;
    /* The driver's data the file holds (an accepted load, or a write): the same again isn't written. */
    bool data_known;
    uint64_t known_hash;
    size_t known_size;
    /* The last save's time (written, unchanged or failed: the prewarms' 2 s), whether one was tried. */
    bool saved_once;
    uint64_t saved_ticks;
    bool said_unchanged;
    /* btbh_gpu_creation_stats' pipelines at the load or the last save that read the data: more since, it may have
       grown. */
    uint64_t pipelines_at_save;
    /* Whose path: "the host's", or the environment's. */
    char source[64];
    char path[BTBH_GPU_PIPELINE_CACHE_PATH_CAPACITY];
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
                "empty (%s) in %.1f ms; the driver's cache holds %llu bytes; the next save writes the file", reason,
                status->load_milliseconds, (unsigned long long)status->driver_bytes_at_load);
            break;
        case BTBH_GPU_PIPELINE_CACHE_REJECTED:
            (void)snprintf(verdict, sizeof(verdict),
                "rejected (%s): %llu bytes, nothing handed to the driver, in %.1f ms; the cache starts empty (the "
                "driver's %llu bytes), the next save replaces the file",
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

BTBHGPUPipelineCache *btbh_gpu_pipeline_cache_prepare(
    SDL_PropertiesID properties,
    BTBHGPUBackendRequest backend,
    const char *host_path
) {
    const char *environment = SDL_getenv("BTBH_GPU_PIPELINE_CACHE");
    const bool environment_set = environment != NULL && environment[0] != '\0';
    const bool host_set = host_path != NULL && host_path[0] != '\0';
    const bool turned_off = environment_set && strcmp(environment, "0") == 0;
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
        btbh_gpu_pipeline_cache_say_load(cache);
        return;
    }
    /* (A struct's size and version first: Round 10's version 1 has no set_data.) */
    if (hooks->version != BTBH_GPU_SDL_VK_CACHE_HOOKS_VERSION || hooks->size < sizeof(*hooks) ||
        hooks->get_data == NULL || hooks->set_data == NULL) {
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE, BTBH_GPU_PIPELINE_CACHE_SDL_PATCH_VERSION,
            "SDL's patch has hook version %u, this renderer takes %u: build SDL with this renderer's "
            "patches/sdl-vk-pipeline-cache.patch", (unsigned)hooks->version,
            (unsigned)BTBH_GPU_SDL_VK_CACHE_HOOKS_VERSION);
        btbh_gpu_pipeline_cache_say_load(cache);
        return;
    }
    /* The device's own header: its empty cache's data starts with it. */
    size_t empty_size = 0u;
    uint8_t *empty = NULL;
    bool header_read = hooks->get_data(gpu, NULL, &empty_size) && empty_size >= BTBH_GPU_VK_CACHE_HEADER_BYTES &&
        empty_size <= BTBH_GPU_PIPELINE_CACHE_MAX_BYTES && (empty = (uint8_t *)malloc(empty_size)) != NULL &&
        hooks->get_data(gpu, empty, &empty_size) && empty_size >= BTBH_GPU_VK_CACHE_HEADER_BYTES;
    if (header_read) {
        btbh_gpu_pipeline_cache_read_header(empty, &cache->device_header);
        header_read = cache->device_header.header_version == BTBH_GPU_VK_CACHE_HEADER_VERSION_ONE &&
            cache->device_header.header_size >= BTBH_GPU_VK_CACHE_HEADER_BYTES &&
            cache->device_header.header_size <= empty_size;
    }
    free(empty);
    if (!header_read) {
        btbh_gpu_pipeline_cache_set(cache, BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE, BTBH_GPU_PIPELINE_CACHE_DRIVER_NO_CACHE,
            "the device's cache gave no header the renderer knows (%llu bytes; %s)", (unsigned long long)empty_size,
            SDL_GetError());
        btbh_gpu_pipeline_cache_say_load(cache);
        return;
    }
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
    }
    cache->hooks = hooks;
    cache->status.load_milliseconds = btbh_gpu_pipeline_cache_milliseconds(started_ticks);
    btbh_gpu_pipeline_cache_say_load(cache);
}

/* ---- saves ---- */

/* Writes the driver's data when it changed (under the cache's lock); true when the file holds it afterwards. */
static bool btbh_gpu_pipeline_cache_save_locked(BTBHGPUPipelineCache *cache, const char *why) {
    const uint64_t started_ticks = SDL_GetTicksNS();
    const uint64_t pipelines = btbh_gpu_pipeline_cache_pipelines();
    const uint64_t made = pipelines - cache->pipelines_at_save;
    cache->saved_once = true;
    cache->saved_ticks = started_ticks;
    if (made == 0u && (cache->data_known || cache->status.saves > 0u)) {
        cache->status.unchanged_saves += 1u;
        btbh_gpu_pipeline_cache_say_save(cache, false,
            "unchanged (%s): no pipeline made since the last load or save, not written", why);
        return true;
    }
    const BTBHGPUSDLVulkanPipelineCacheHooks *hooks = cache->hooks;
    size_t size = 0u;
    uint8_t *bytes = NULL;
    const char *problem = NULL;
    if (!hooks->get_data(cache->gpu, NULL, &size)) {
        problem = "the driver gave no size";
    } else if (size > BTBH_GPU_PIPELINE_CACHE_MAX_BYTES - BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES) {
        problem = "the driver's data is past BTBH_GPU_PIPELINE_CACHE_MAX_BYTES";
    } else if ((bytes = (uint8_t *)malloc(size + BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES)) == NULL) {
        problem = "no memory";
    } else if (!hooks->get_data(cache->gpu, bytes + BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES, &size)) {
        problem = "the driver gave no data";
    }
    if (problem != NULL) {
        free(bytes);
        cache->status.failed_saves += 1u;
        btbh_gpu_pipeline_cache_say_save(cache, true, "error: not saved (%s): %s (%s); the file is as it was", why,
            problem, SDL_GetError());
        return false;
    }
    const uint64_t hash = btbh_gpu_pipeline_cache_hash(bytes + BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES, size);
    cache->status.driver_bytes = size;
    if (cache->data_known && cache->known_size == size && cache->known_hash == hash) {
        free(bytes);
        cache->pipelines_at_save = pipelines;
        cache->status.unchanged_saves += 1u;
        btbh_gpu_pipeline_cache_say_save(cache, !cache->said_unchanged,
            "unchanged (%s): %llu bytes of the driver's data, as the file holds; not written (%llu pipelines made since "
            "the last load or save)%s", why, (unsigned long long)size, (unsigned long long)made,
            cache->said_unchanged ? "" : " (said once a device)");
        cache->said_unchanged = true;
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
    /* A temporary beside the file, closed, then renamed over it. */
    char temporary[BTBH_GPU_PIPELINE_CACHE_PATH_CAPACITY + 8u];
    (void)snprintf(temporary, sizeof(temporary), "%s.tmp", cache->path);
    SDL_IOStream *stream = SDL_IOFromFile(temporary, "wb");
    bool written = stream != NULL && SDL_WriteIO(stream, bytes, total) == total;
    if (stream != NULL) {
        written = SDL_CloseIO(stream) && written;
    }
    written = written && SDL_RenamePath(temporary, cache->path);
    free(bytes);
    if (!written) {
        const char *error = SDL_GetError();
        char reason[256];
        (void)snprintf(reason, sizeof(reason), "%s", error != NULL ? error : "");
        (void)SDL_RemovePath(temporary);
        cache->status.failed_saves += 1u;
        btbh_gpu_pipeline_cache_say_save(cache, true, "error: not saved (%s): %s; the file is as it was", why, reason);
        return false;
    }
    cache->pipelines_at_save = pipelines;
    cache->data_known = true;
    cache->known_size = size;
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
       call that makes nothing, or the frame's own prewarm after them, saves the rest: Round 10's throttle.) */
    if (btbh_gpu_pipeline_cache_pipelines() != cache->pipelines_at_save &&
        (pipelines_made == 0u || !cache->saved_once ||
            SDL_GetTicksNS() - cache->saved_ticks >= BTBH_GPU_PIPELINE_CACHE_SAVE_INTERVAL_NS)) {
        (void)btbh_gpu_pipeline_cache_save_locked(cache, "after a prewarm");
    }
    SDL_UnlockMutex(cache->lock);
}

void btbh_gpu_pipeline_cache_close(BTBHGPUPipelineCache *cache) {
    if (cache == NULL) {
        return;
    }
    if (cache->hooks != NULL && cache->gpu != NULL) {
        SDL_LockMutex(cache->lock);
        if (btbh_gpu_pipeline_cache_pipelines() != cache->pipelines_at_save) {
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
