#include "btbh_gpu_internal.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void btbh_gpu_set_report_error(
    BTBHGPUDeviceReport *report,
    BTBHGPUResult result,
    BTBHGPUErrorStage stage,
    const char *message
) {
    report->result = result;
    report->error_stage = stage;
    (void) snprintf(
        report->message,
        sizeof(report->message),
        "%s",
        message != NULL ? message : ""
    );
}

static bool btbh_gpu_set_device_properties(
    SDL_PropertiesID properties,
    const BTBHGPUDeviceDescriptor *descriptor
) {
    const char *driver = btbh_gpu_backend_driver_name(descriptor->backend);
    if (
        !SDL_SetStringProperty(
            properties,
            SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING,
            driver
        ) ||
        !SDL_SetBooleanProperty(
            properties,
            SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN,
            descriptor->debug_mode != 0
        ) ||
        !SDL_SetBooleanProperty(
            properties,
            SDL_PROP_GPU_DEVICE_CREATE_VERBOSE_BOOLEAN,
            descriptor->debug_mode != 0
        )
    ) {
        return false;
    }

    switch (descriptor->backend) {
        case BTBH_GPU_BACKEND_VULKAN:
            return
                SDL_SetBooleanProperty(
                    properties,
                    SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN,
                    true
                ) &&
                SDL_SetBooleanProperty(
                    properties,
                    SDL_PROP_GPU_DEVICE_CREATE_VULKAN_REQUIRE_HARDWARE_ACCELERATION_BOOLEAN,
                    true
                );
        case BTBH_GPU_BACKEND_METAL:
            return SDL_SetBooleanProperty(
                properties,
                SDL_PROP_GPU_DEVICE_CREATE_SHADERS_METALLIB_BOOLEAN,
                true
            );
        case BTBH_GPU_BACKEND_INVALID:
        default:
            return false;
    }
}

static bool btbh_gpu_supports_color(
    SDL_GPUDevice *device,
    SDL_GPUTextureFormat format
) {
    return SDL_GPUTextureSupportsFormat(
        device,
        format,
        SDL_GPU_TEXTURETYPE_2D,
        SDL_GPU_TEXTUREUSAGE_COLOR_TARGET |
            SDL_GPU_TEXTUREUSAGE_SAMPLER
    );
}

static bool btbh_gpu_supports_depth_type(
    SDL_GPUDevice *device,
    SDL_GPUTextureType type
) {
    const SDL_GPUTextureUsageFlags usage =
        SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET |
        SDL_GPU_TEXTUREUSAGE_SAMPLER;
    return
        SDL_GPUTextureSupportsFormat(
            device,
            SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
            type,
            usage
        ) ||
        SDL_GPUTextureSupportsFormat(
            device,
            SDL_GPU_TEXTUREFORMAT_D24_UNORM,
            type,
            usage
        );
}

static BTBHGPUFeatureFlags btbh_gpu_query_features(SDL_GPUDevice *device) {
    BTBHGPUFeatureFlags features = 0;

    if (btbh_gpu_supports_color(
        device,
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB
    )) {
        features |= BTBH_GPU_FEATURE_GBUFFER_RGBA8_SRGB;
    }
    if (btbh_gpu_supports_color(
        device,
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM
    )) {
        features |= BTBH_GPU_FEATURE_GBUFFER_RGBA8_UNORM;
    }
    if (btbh_gpu_supports_color(
        device,
        SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT
    )) {
        features |= BTBH_GPU_FEATURE_GBUFFER_RGBA16_FLOAT;
    }
    if (btbh_gpu_supports_depth_type(device, SDL_GPU_TEXTURETYPE_2D)) {
        features |= BTBH_GPU_FEATURE_SAMPLEABLE_DEPTH;
    }
    if (btbh_gpu_supports_depth_type(device, SDL_GPU_TEXTURETYPE_2D_ARRAY)) {
        features |= BTBH_GPU_FEATURE_SHADOW_2D_ARRAY;
    }
    if (btbh_gpu_supports_depth_type(device, SDL_GPU_TEXTURETYPE_CUBE_ARRAY)) {
        features |= BTBH_GPU_FEATURE_SHADOW_CUBE_ARRAY;
    }
    if (SDL_GPUTextureSupportsFormat(
        device,
        SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
        SDL_GPU_TEXTURETYPE_2D,
        SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE |
            SDL_GPU_TEXTUREUSAGE_SAMPLER
    )) {
        features |= BTBH_GPU_FEATURE_STORAGE_RGBA16_FLOAT;
    }

    features |= BTBH_GPU_FEATURE_COMPUTE;
    if (
        (features & BTBH_GPU_FEATURE_GBUFFER_RGBA8_UNORM) != 0
    ) {
        features |= BTBH_GPU_FEATURE_TEXTURE_READBACK;
    }
    return features;
}

static void btbh_gpu_staging_start(const BTBHGPUDevice *device, BTBHGPUBackendRequest backend);

BTBHGPUDevice *btbh_gpu_device_create(
    const BTBHGPUDeviceDescriptor *descriptor,
    BTBHGPUDeviceReport *report
) {
    if (descriptor == NULL || report == NULL) {
        return NULL;
    }

    memset(report, 0, sizeof(*report));
    if (btbh_gpu_backend_driver_name(descriptor->backend) == NULL) {
        btbh_gpu_set_report_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            BTBH_GPU_ERROR_STAGE_DEVICE_PROPERTIES,
            "Invalid GPU backend request"
        );
        return NULL;
    }

    BTBHGPUDevice *device = calloc(1, sizeof(*device));
    if (device == NULL) {
        btbh_gpu_set_report_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            BTBH_GPU_ERROR_STAGE_DEVICE_CREATION,
            "Could not allocate the GPU device context"
        );
        return NULL;
    }

    device->owns_video_subsystem =
        (SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0;
    if (device->owns_video_subsystem && !SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        btbh_gpu_set_report_error(
            report,
            BTBH_GPU_PLATFORM_FAILURE,
            BTBH_GPU_ERROR_STAGE_PLATFORM_INITIALIZATION,
            SDL_GetError()
        );
        free(device);
        return NULL;
    }

    SDL_PropertiesID properties = SDL_CreateProperties();
    if (
        properties == 0 ||
        !btbh_gpu_set_device_properties(properties, descriptor)
    ) {
        btbh_gpu_set_report_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            BTBH_GPU_ERROR_STAGE_DEVICE_PROPERTIES,
            SDL_GetError()
        );
        if (properties != 0) {
            SDL_DestroyProperties(properties);
        }
        btbh_gpu_device_destroy(device);
        return NULL;
    }

    /* (Round 10, diagnostic: BTBH_GPU_DIAG_PIPELINE_CACHE's file as the patched SDL's VkPipelineCache's data.) */
    btbh_gpu_pipeline_cache_open(properties);
    device->gpu = SDL_CreateGPUDeviceWithProperties(properties);
    SDL_DestroyProperties(properties);
    btbh_gpu_pipeline_cache_opened(device->gpu);
    if (device->gpu == NULL) {
        btbh_gpu_set_report_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            BTBH_GPU_ERROR_STAGE_DEVICE_CREATION,
            SDL_GetError()
        );
        btbh_gpu_device_destroy(device);
        return NULL;
    }

    const char *driver = SDL_GetGPUDeviceDriver(device->gpu);
    (void) snprintf(
        report->capabilities.driver_name,
        sizeof(report->capabilities.driver_name),
        "%s",
        driver != NULL ? driver : ""
    );
    report->capabilities.hardware_accelerated = 1;
    report->capabilities.features = btbh_gpu_query_features(device->gpu);

    report->result = btbh_gpu_validate_capabilities(
        descriptor->backend,
        descriptor->required_features,
        &report->capabilities,
        &report->validation
    );
    if (report->result != BTBH_GPU_OK) {
        btbh_gpu_set_report_error(
            report,
            report->result,
            report->result == BTBH_GPU_BACKEND_MISMATCH
                ? BTBH_GPU_ERROR_STAGE_DRIVER_VALIDATION
                : BTBH_GPU_ERROR_STAGE_CAPABILITY_VALIDATION,
            report->result == BTBH_GPU_BACKEND_MISMATCH
                ? "SDL_GPU selected an unexpected backend"
                : "SDL_GPU device is missing required Phase 2 capabilities"
        );
        btbh_gpu_device_destroy(device);
        return NULL;
    }

    report->error_stage = BTBH_GPU_ERROR_STAGE_NONE;
    btbh_gpu_staging_start(device, descriptor->backend);
    /* (Since 0.26.1: this thread's uploads are batched, btbh_gpu_internal.h.) */
    btbh_gpu_upload_batch_start(device->gpu);
    return device;
}

void btbh_gpu_device_shutdown(BTBHGPUDevice *device) {
    if (device == NULL || device->shutdown) {
        return;
    }
    device->shutdown = true;
    if (device->gpu != NULL) {
        /* (0.26.1: the upload batch is submitted first, before the pool's wait for the GPU.) */
        btbh_gpu_upload_batch_stop(device->gpu);
        btbh_gpu_staging_release_device(device->gpu);
        /* (0.23.0: a test's slot-8 hook made on this device, btbh_gpu_scene_set_shadow_compare_test.) */
        btbh_gpu_scene_release_shadow_compare_test(device->gpu);
        /* (Since 0.25.0, RFC 0022 phase 2: the lean files' baked surface detail, where a scene runtime still holds
           it; the runtimes released after this release nothing of it.) */
        if (device->lean_detail_sampler != NULL) {
            SDL_ReleaseGPUSampler(device->gpu, device->lean_detail_sampler);
        }
        if (device->lean_detail_texture != NULL) {
            SDL_ReleaseGPUTexture(device->gpu, device->lean_detail_texture);
        }
        device->lean_detail_sampler = NULL;
        device->lean_detail_texture = NULL;
        device->lean_detail_users = 0u;
        /* (Round 10, diagnostic: the pipeline cache's data, saved when pipelines were made since its last save.) */
        btbh_gpu_pipeline_cache_close(device->gpu);
        SDL_DestroyGPUDevice(device->gpu);
        device->gpu = NULL;
    }
    if (device->owns_video_subsystem) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        device->owns_video_subsystem = false;
    }
}

void btbh_gpu_device_destroy(BTBHGPUDevice *device) {
    if (device == NULL) {
        return;
    }
    btbh_gpu_device_shutdown(device);
    free(device);
}

static SDL_SpinLock btbh_gpu_creation_lock;
static BTBHGPUCreationStats btbh_gpu_creation_totals;

static void btbh_gpu_count_creation(
    uint64_t *counter,
    uint64_t started_ticks
) {
    const uint64_t elapsed = SDL_GetTicksNS() - started_ticks;
    SDL_LockSpinlock(&btbh_gpu_creation_lock);
    *counter += 1u;
    btbh_gpu_creation_totals.nanoseconds += elapsed;
    SDL_UnlockSpinlock(&btbh_gpu_creation_lock);
}

/* ---- The lazy creation log (since 0.11.0, btbh_gpu_window_lazy_creation_report) ---- */

struct BTBHGPULazyCreationLog {
    bool enabled;
    uint32_t start;
    uint32_t count;
    uint64_t recorded;
    /* Each timed call's usual time (a running average), in milliseconds. */
    double usual_call_milliseconds[BTBH_GPU_LAZY_CALL_COUNT];
    BTBHGPULazyCreationEntry entries[BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY];
};

/* The shaders the recording scope made, by handle, so that its pipelines are named by their shader files (the
   renderer loads a pipeline's shaders just before it and releases them just after). */
#define BTBH_GPU_LAZY_SHADER_NAMES 32u
typedef struct BTBHGPULazyShaderName {
    const SDL_GPUShader *shader;
    char name[64];
} BTBHGPULazyShaderName;

static int btbh_gpu_lazy_environment = -1;
static SDL_SpinLock btbh_gpu_lazy_lock;
/* The recording scope's window (NULL while none records: then the wrappers do nothing more), thread and call. */
static void *btbh_gpu_lazy_window;
static SDL_ThreadID btbh_gpu_lazy_thread;
static uint8_t btbh_gpu_lazy_call;
/* Set while the recording present runs a step it shares with the prewarm (btbh_gpu_lazy_creation_prewarm_step). */
static bool btbh_gpu_lazy_in_prewarm_step;
static uint64_t btbh_gpu_lazy_call_threshold_nanoseconds = 1000000u;
static BTBHGPULazyShaderName btbh_gpu_lazy_shader_names[BTBH_GPU_LAZY_SHADER_NAMES];
static uint32_t btbh_gpu_lazy_shader_name_next;

static bool btbh_gpu_lazy_environment_enabled(void) {
    if (btbh_gpu_lazy_environment < 0) {
        const char *value = SDL_getenv("BTBH_GPU_LOG_LAZY_CREATION");
        btbh_gpu_lazy_environment = value != NULL && strcmp(value, "1") == 0 ? 1 : 0;
    }
    return btbh_gpu_lazy_environment == 1;
}

/* ---- The prewarm's count (0.19.1, BTBHGPUSceneReport.prewarm_created_count) ---- */

/* How many scopes count now (0: the wrappers read no thread-local), and each thread's innermost scope: a plain C11
   thread-local (MSVC's __declspec(thread)), which can't fail and allocates nothing (review N1: SDL's TLS could fail, the
   count then reading 0, and kept a block for every host thread until SDL_CleanupTLS). */
#if defined(_MSC_VER) && !defined(__clang__)
#define BTBH_GPU_THREAD_LOCAL __declspec(thread)
#else
#define BTBH_GPU_THREAD_LOCAL _Thread_local
#endif
static SDL_AtomicInt btbh_gpu_prewarm_scopes;
static BTBH_GPU_THREAD_LOCAL BTBHGPUPrewarmCountScope *btbh_gpu_prewarm_scope_of_thread;
/* The prewarms that list their creations now, on any thread (under btbh_gpu_lazy_lock): the shader names' table is
   cleared only when none lists and no present records (review N2: one thread's end cleared another's names). */
static uint32_t btbh_gpu_prewarm_listing_scopes;
/* A call value btbh_gpu_lazy_recording gives while a prewarm lists its creations (BTBH_GPU_LOG_LAZY_CREATION=1) and no
   lazy creation scope records on the thread: btbh_gpu_lazy_record prints the entry and keeps it nowhere. */
#define BTBH_GPU_LAZY_CALL_PREWARM_LIST 0x40u

static BTBHGPUPrewarmCountScope *btbh_gpu_prewarm_scope(void) {
    if (SDL_GetAtomicInt(&btbh_gpu_prewarm_scopes) <= 0) {
        return NULL;
    }
    return btbh_gpu_prewarm_scope_of_thread;
}

/* Counts a creation of `kind` in this thread's scope, if any. */
static void btbh_gpu_prewarm_count_kind(BTBHGPULazyCreationKind kind) {
    BTBHGPUPrewarmCountScope *scope = btbh_gpu_prewarm_scope();
    if (scope == NULL) {
        return;
    }
    switch (kind) {
        case BTBH_GPU_LAZY_CREATION_SHADER: scope->count.shaders += 1u; break;
        case BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE: scope->count.graphics_pipelines += 1u; break;
        case BTBH_GPU_LAZY_CREATION_COMPUTE_PIPELINE: scope->count.compute_pipelines += 1u; break;
        case BTBH_GPU_LAZY_CREATION_SAMPLER: scope->count.samplers += 1u; break;
        case BTBH_GPU_LAZY_CREATION_TEXTURE: scope->count.textures += 1u; break;
        case BTBH_GPU_LAZY_CREATION_BUFFER: scope->count.buffers += 1u; break;
        case BTBH_GPU_LAZY_CREATION_TRANSFER_BUFFER: scope->count.transfer_buffers += 1u; break;
        default: break;
    }
}

void btbh_gpu_prewarm_count_begin(BTBHGPUWindow *window, BTBHGPUPrewarmCountScope *scope) {
    SDL_zerop(scope);
    scope->window = window;
    scope->previous = btbh_gpu_prewarm_scope_of_thread;
    scope->listing = window != NULL && btbh_gpu_lazy_environment_enabled();
    scope->started_ticks = SDL_GetTicksNS();
    scope->active = true;
    btbh_gpu_prewarm_scope_of_thread = scope;
    (void)SDL_AddAtomicInt(&btbh_gpu_prewarm_scopes, 1);
    if (scope->listing && scope->previous == NULL) {
        SDL_LockSpinlock(&btbh_gpu_lazy_lock);
        btbh_gpu_prewarm_listing_scopes += 1u;
        SDL_UnlockSpinlock(&btbh_gpu_lazy_lock);
    }
}

static BTBHGPULazyCreationLog *btbh_gpu_lazy_log(BTBHGPUWindow *window) {
    if (window->lazy_creation == NULL) {
        window->lazy_creation = calloc(1u, sizeof(*window->lazy_creation));
    }
    return window->lazy_creation;
}

void btbh_gpu_window_set_lazy_creation_log_enabled(
    BTBHGPUWindow *window,
    uint8_t enabled
) {
    if (window == NULL) {
        return;
    }
    if (enabled == 0u) {
        if (window->lazy_creation != NULL) {
            window->lazy_creation->enabled = false;
        }
        return;
    }
    BTBHGPULazyCreationLog *log = btbh_gpu_lazy_log(window);
    if (log != NULL) {
        log->enabled = true;
    }
}

BTBHGPUResult btbh_gpu_window_lazy_creation_report(
    BTBHGPUWindow *window,
    BTBHGPULazyCreationEntry *entries,
    uint32_t capacity,
    uint32_t *count
) {
    if (count != NULL) {
        *count = 0u;
    }
    if (window == NULL || count == NULL || (entries == NULL && capacity > 0u)) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    BTBHGPULazyCreationLog *log = window->lazy_creation;
    if (log == NULL) {
        return BTBH_GPU_OK;
    }
    SDL_LockSpinlock(&btbh_gpu_lazy_lock);
    const uint32_t copied = SDL_min(capacity, log->count);
    for (uint32_t index = 0u; index < copied; ++index) {
        entries[index] = log->entries[(log->start + index) % BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY];
    }
    log->start = (log->start + copied) % BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY;
    log->count -= copied;
    SDL_UnlockSpinlock(&btbh_gpu_lazy_lock);
    *count = copied;
    return BTBH_GPU_OK;
}

void btbh_gpu_lazy_creation_release(BTBHGPUWindow *window) {
    if (window != NULL) {
        free(window->lazy_creation);
        window->lazy_creation = NULL;
    }
}

void btbh_gpu_lazy_creation_set_call_threshold(uint64_t nanoseconds) {
    btbh_gpu_lazy_call_threshold_nanoseconds = nanoseconds;
}

void btbh_gpu_lazy_creation_begin(
    BTBHGPUWindow *window,
    uint8_t call,
    BTBHGPULazyCreationScope *scope
) {
    scope->window = NULL;
    if (window == NULL ||
        !((window->lazy_creation != NULL && window->lazy_creation->enabled) ||
          btbh_gpu_lazy_environment_enabled()) ||
        btbh_gpu_lazy_log(window) == NULL) {
        return;
    }
    const SDL_ThreadID thread = SDL_GetCurrentThreadID();
    SDL_LockSpinlock(&btbh_gpu_lazy_lock);
    void *recording = SDL_GetAtomicPointer(&btbh_gpu_lazy_window);
    /* One thread records at a time: another thread's present meanwhile isn't recorded. */
    if (recording == NULL || btbh_gpu_lazy_thread == thread) {
        scope->window = window;
        scope->previous_window = recording;
        scope->previous_thread = btbh_gpu_lazy_thread;
        scope->previous_call = btbh_gpu_lazy_call;
        scope->previous_in_prewarm_step = btbh_gpu_lazy_in_prewarm_step;
        btbh_gpu_lazy_thread = thread;
        btbh_gpu_lazy_call = call;
        btbh_gpu_lazy_in_prewarm_step = false;
        SDL_SetAtomicPointer(&btbh_gpu_lazy_window, window);
    }
    SDL_UnlockSpinlock(&btbh_gpu_lazy_lock);
}

void btbh_gpu_lazy_creation_end(const BTBHGPULazyCreationScope *scope) {
    if (scope->window == NULL) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_lazy_lock);
    btbh_gpu_lazy_thread = scope->previous_thread;
    btbh_gpu_lazy_call = scope->previous_call;
    btbh_gpu_lazy_in_prewarm_step = scope->previous_in_prewarm_step;
    SDL_SetAtomicPointer(&btbh_gpu_lazy_window, scope->previous_window);
    /* (0.19.1: not while a prewarm lists its creations on another thread; it names its pipelines from the table.) */
    if (scope->previous_window == NULL && btbh_gpu_prewarm_listing_scopes == 0u) {
        SDL_zeroa(btbh_gpu_lazy_shader_names);
        btbh_gpu_lazy_shader_name_next = 0u;
    }
    SDL_UnlockSpinlock(&btbh_gpu_lazy_lock);
}

/* 0.19.1: the window of this thread's prewarm count scope while it lists its creations (call
   BTBH_GPU_LAZY_CALL_PREWARM_LIST), or NULL. */
static BTBHGPUWindow *btbh_gpu_prewarm_listing(uint8_t *call) {
    const BTBHGPUPrewarmCountScope *scope = btbh_gpu_prewarm_scope();
    if (scope == NULL || !scope->listing) {
        return NULL;
    }
    *call = (uint8_t)BTBH_GPU_LAZY_CALL_PREWARM_LIST;
    return scope->window;
}

/* The window this thread's scope records (and its call, with BTBH_GPU_LAZY_CALL_IN_PREWARM_STEP set inside a step
   the prewarm shares), or NULL: one atomic load while nothing records (two since 0.19.1: or a prewarm that lists its
   creations, btbh_gpu_prewarm_listing). */
#define BTBH_GPU_LAZY_CALL_IN_PREWARM_STEP 0x80u
static BTBHGPUWindow *btbh_gpu_lazy_recording(uint8_t *call) {
    if (SDL_GetAtomicPointer(&btbh_gpu_lazy_window) == NULL) {
        return btbh_gpu_prewarm_listing(call);
    }
    const SDL_ThreadID thread = SDL_GetCurrentThreadID();
    SDL_LockSpinlock(&btbh_gpu_lazy_lock);
    BTBHGPUWindow *window =
        btbh_gpu_lazy_thread == thread ? (BTBHGPUWindow *)SDL_GetAtomicPointer(&btbh_gpu_lazy_window) : NULL;
    *call = (uint8_t)(btbh_gpu_lazy_call | (btbh_gpu_lazy_in_prewarm_step ? BTBH_GPU_LAZY_CALL_IN_PREWARM_STEP : 0u));
    SDL_UnlockSpinlock(&btbh_gpu_lazy_lock);
    return window != NULL ? window : btbh_gpu_prewarm_listing(call);
}

void btbh_gpu_lazy_creation_prewarm_step(bool entering) {
    if (SDL_GetAtomicPointer(&btbh_gpu_lazy_window) == NULL) {
        return;
    }
    const SDL_ThreadID thread = SDL_GetCurrentThreadID();
    SDL_LockSpinlock(&btbh_gpu_lazy_lock);
    if (btbh_gpu_lazy_thread == thread) {
        btbh_gpu_lazy_in_prewarm_step = entering;
    }
    SDL_UnlockSpinlock(&btbh_gpu_lazy_lock);
}

static const char *const btbh_gpu_lazy_kind_names[] = {
    "?", "shader", "graphics_pipeline", "compute_pipeline", "sampler", "texture", "buffer", "transfer_buffer",
    "slow_call"
};
static const char *const btbh_gpu_lazy_call_names[] = { "?", "scene", "target", "canvas" };

static void btbh_gpu_lazy_record(
    BTBHGPUWindow *window,
    uint8_t call,
    BTBHGPULazyCreationKind kind,
    uint64_t nanoseconds,
    const char *name
) {
    if (call == BTBH_GPU_LAZY_CALL_PREWARM_LIST) {
        /* 0.19.1: a prewarm's creation, listed (BTBH_GPU_LOG_LAZY_CREATION=1); no window's log keeps it. */
        SDL_Log(
            "BTBH_GPU_PREWARM_MADE kind=%s ms=%.3f %s",
            btbh_gpu_lazy_kind_names[kind],
            (double)nanoseconds / 1000000.0,
            name
        );
        return;
    }
    BTBHGPULazyCreationLog *log = window->lazy_creation;
    BTBHGPULazyCreationEntry entry;
    SDL_zero(entry);
    entry.frame_index = window->submitted_frame_count;
    entry.microseconds = (uint32_t)SDL_min(nanoseconds / 1000u, (uint64_t)UINT32_MAX);
    entry.kind = (uint8_t)kind;
    /* What the present made in the steps it shares with btbh_gpu_window_scene_prewarm (or its render-to-target
       form), the prewarm makes. The rest (the buffers that grow with a frame's contents, the canvas, the slow calls)
       nothing makes ahead. */
    entry.prewarm_covers = (call & BTBH_GPU_LAZY_CALL_IN_PREWARM_STEP) != 0u ? 1u : 0u;
    call = (uint8_t)(call & ~BTBH_GPU_LAZY_CALL_IN_PREWARM_STEP);
    entry.call = call;
    (void)snprintf(entry.name, sizeof(entry.name), "%s", name);
    SDL_LockSpinlock(&btbh_gpu_lazy_lock);
    entry.sequence = log->recorded++;
    const uint32_t slot = (log->start + log->count) % BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY;
    if (log->count == BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY) {
        log->start = (log->start + 1u) % BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY;
    } else {
        log->count += 1u;
    }
    log->entries[slot] = entry;
    SDL_UnlockSpinlock(&btbh_gpu_lazy_lock);
    if (btbh_gpu_lazy_environment_enabled()) {
        SDL_Log(
            "BTBH_GPU_LAZY frame=%llu call=%s kind=%s ms=%.3f prewarm_covers=%u %s",
            (unsigned long long)entry.frame_index,
            btbh_gpu_lazy_call_names[call <= 3u ? call : 0u],
            btbh_gpu_lazy_kind_names[kind],
            (double)nanoseconds / 1000000.0,
            (unsigned)entry.prewarm_covers,
            entry.name
        );
    }
}

static const char *btbh_gpu_lazy_function(const char *function) {
    if (function == NULL) {
        return "?";
    }
    return strncmp(function, "btbh_gpu_", 9u) == 0 ? function + 9 : function;
}

static const char *btbh_gpu_lazy_file_name(const char *path) {
    if (path == NULL) {
        return "?";
    }
    const char *name = path;
    for (const char *at = path; *at != '\0'; ++at) {
        if (*at == '/' || *at == '\\') {
            name = at + 1;
        }
    }
    return name;
}

static const char *btbh_gpu_lazy_format(SDL_GPUTextureFormat format, char *scratch, size_t capacity) {
    switch (format) {
        case SDL_GPU_TEXTUREFORMAT_R8_UNORM: return "r8";
        case SDL_GPU_TEXTUREFORMAT_R8G8_UNORM: return "rg8";
        case SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM: return "rgba8";
        case SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB: return "rgba8_srgb";
        case SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM: return "bgra8";
        case SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB: return "bgra8_srgb";
        case SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM: return "rgb10a2";
        case SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT: return "rg11b10f";
        case SDL_GPU_TEXTUREFORMAT_R16_UNORM: return "r16";
        case SDL_GPU_TEXTUREFORMAT_R16G16_UNORM: return "rg16";
        case SDL_GPU_TEXTUREFORMAT_R16G16B16A16_UNORM: return "rgba16";
        case SDL_GPU_TEXTUREFORMAT_R16_FLOAT: return "r16f";
        case SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT: return "rg16f";
        case SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT: return "rgba16f";
        case SDL_GPU_TEXTUREFORMAT_R32_FLOAT: return "r32f";
        case SDL_GPU_TEXTUREFORMAT_R32G32_FLOAT: return "rg32f";
        case SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT: return "rgba32f";
        case SDL_GPU_TEXTUREFORMAT_R8_UINT: return "r8u";
        case SDL_GPU_TEXTUREFORMAT_R32_UINT: return "r32u";
        case SDL_GPU_TEXTUREFORMAT_D16_UNORM: return "d16";
        case SDL_GPU_TEXTUREFORMAT_D24_UNORM: return "d24";
        case SDL_GPU_TEXTUREFORMAT_D32_FLOAT: return "d32f";
        case SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT: return "d24s8";
        case SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT: return "d32fs8";
        default:
            (void)snprintf(scratch, capacity, "format%d", (int)format);
            return scratch;
    }
}

static const char *btbh_gpu_lazy_compare(SDL_GPUCompareOp op) {
    static const char *const names[] = { "?", "never", "lt", "eq", "le", "gt", "ne", "ge", "always" };
    return (uint32_t)op < SDL_arraysize(names) ? names[op] : "?";
}

static const char *btbh_gpu_lazy_stencil_op(SDL_GPUStencilOp op) {
    static const char *const names[] = { "?", "keep", "zero", "replace", "incc", "decc", "invert", "incw", "decw" };
    return (uint32_t)op < SDL_arraysize(names) ? names[op] : "?";
}

static const char *btbh_gpu_lazy_blend_factor(SDL_GPUBlendFactor factor) {
    static const char *const names[] = {
        "?", "0", "1", "sc", "1-sc", "dc", "1-dc", "sa", "1-sa", "da", "1-da", "k", "1-k", "sat"
    };
    return (uint32_t)factor < SDL_arraysize(names) ? names[factor] : "?";
}

static const char *btbh_gpu_lazy_blend_op(SDL_GPUBlendOp op) {
    static const char *const names[] = { "?", "add", "sub", "rsub", "min", "max" };
    return (uint32_t)op < SDL_arraysize(names) ? names[op] : "?";
}

/* Appends to a name, cut at its capacity. */
static void btbh_gpu_lazy_append(
    char *name,
    size_t capacity,
    size_t *length,
    SDL_PRINTF_FORMAT_STRING const char *format,
    ...
) SDL_PRINTF_VARARG_FUNC(4);
static void btbh_gpu_lazy_append(char *name, size_t capacity, size_t *length, const char *format, ...) {
    if (*length + 1u >= capacity) {
        return;
    }
    va_list arguments;
    va_start(arguments, format);
    const int written = vsnprintf(name + *length, capacity - *length, format, arguments);
    va_end(arguments);
    if (written > 0) {
        *length = SDL_min(*length + (size_t)written, capacity - 1u);
    }
}

/* (Called with btbh_gpu_lazy_lock held.) */
static const char *btbh_gpu_lazy_shader_name(const SDL_GPUShader *shader) {
    if (shader == NULL) {
        return "-";
    }
    for (uint32_t index = 0u; index < BTBH_GPU_LAZY_SHADER_NAMES; ++index) {
        if (btbh_gpu_lazy_shader_names[index].shader == shader) {
            return btbh_gpu_lazy_shader_names[index].name;
        }
    }
    return "?";
}

/* (Called with btbh_gpu_lazy_lock held.) Names `shader` by `path`'s file. An entry already holding its handle is a
   released shader's: SDL's Metal backend frees a shader when it is released (Vulkan's waits for the pipelines that use
   it), and the renderer releases a pipeline's shaders just after making it, so the next shader can take the same
   address. Until 0.20.0 the old entry stayed, the first match won, and on Metal a pipeline was logged with another
   pipeline's shader file (RFC 0016's opaque pipelines as "fs=production_shadow_fast.frag"); it is dropped. */
static void btbh_gpu_lazy_name_shader(const SDL_GPUShader *shader, const char *path) {
    for (uint32_t index = 0u; index < BTBH_GPU_LAZY_SHADER_NAMES; ++index) {
        if (btbh_gpu_lazy_shader_names[index].shader == shader) {
            btbh_gpu_lazy_shader_names[index].shader = NULL;
        }
    }
    BTBHGPULazyShaderName *slot =
        &btbh_gpu_lazy_shader_names[btbh_gpu_lazy_shader_name_next++ % BTBH_GPU_LAZY_SHADER_NAMES];
    slot->shader = shader;
    (void)snprintf(slot->name, sizeof(slot->name), "%s", btbh_gpu_lazy_file_name(path));
}

const char *btbh_gpu_lazy_creation_test_shader_name(const void *shader, const char *path) {
    SDL_LockSpinlock(&btbh_gpu_lazy_lock);
    if (path != NULL) {
        btbh_gpu_lazy_name_shader((const SDL_GPUShader *)shader, path);
    }
    const char *name = btbh_gpu_lazy_shader_name((const SDL_GPUShader *)shader);
    SDL_UnlockSpinlock(&btbh_gpu_lazy_lock);
    return name;
}

SDL_GPUShader *btbh_gpu_create_shader_from(
    SDL_GPUDevice *device,
    const SDL_GPUShaderCreateInfo *info,
    const char *path,
    uint64_t load_started_ticks,
    const char *function
) {
    const uint64_t started_ticks = SDL_GetTicksNS();
    SDL_GPUShader *shader = SDL_CreateGPUShader(device, info);
    btbh_gpu_count_creation(&btbh_gpu_creation_totals.shaders, started_ticks);
    if (shader != NULL) {
        btbh_gpu_prewarm_count_kind(BTBH_GPU_LAZY_CREATION_SHADER);
    }
    uint8_t call = 0u;
    BTBHGPUWindow *window = btbh_gpu_lazy_recording(&call);
    if (window != NULL && shader != NULL) {
        const uint64_t finished_ticks = SDL_GetTicksNS();
        SDL_LockSpinlock(&btbh_gpu_lazy_lock);
        btbh_gpu_lazy_name_shader(shader, path);
        SDL_UnlockSpinlock(&btbh_gpu_lazy_lock);
        char name[BTBH_GPU_LAZY_CREATION_NAME_CAPACITY];
        if (function != NULL) {
            (void)snprintf(
                name,
                sizeof(name),
                "%s (%s)",
                btbh_gpu_lazy_file_name(path),
                btbh_gpu_lazy_function(function)
            );
        } else {
            (void)snprintf(name, sizeof(name), "%s", btbh_gpu_lazy_file_name(path));
        }
        btbh_gpu_lazy_record(
            window,
            call,
            BTBH_GPU_LAZY_CREATION_SHADER,
            finished_ticks - (load_started_ticks != 0u ? load_started_ticks : started_ticks),
            name
        );
    }
    return shader;
}

/* The lazy creation log's name of a graphics pipeline (its key: shaders, colour targets and their blending,
   depth-stencil, depth test, stencil, culling, then the caller). Round 10: also a queued pipeline's, named when it is
   queued (its shaders' names are in the table then). */
static void btbh_gpu_lazy_graphics_pipeline_name(
    const SDL_GPUGraphicsPipelineCreateInfo *info,
    const char *function,
    char name[BTBH_GPU_LAZY_CREATION_NAME_CAPACITY]
);

SDL_GPUGraphicsPipeline *btbh_gpu_create_graphics_pipeline_at(
    SDL_GPUDevice *device,
    const SDL_GPUGraphicsPipelineCreateInfo *info,
    const char *function
) {
    const uint64_t started_ticks = SDL_GetTicksNS();
    SDL_GPUGraphicsPipeline *pipeline = SDL_CreateGPUGraphicsPipeline(device, info);
    btbh_gpu_count_creation(&btbh_gpu_creation_totals.graphics_pipelines, started_ticks);
    if (pipeline != NULL) {
        btbh_gpu_prewarm_count_kind(BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE);
    }
    uint8_t call = 0u;
    BTBHGPUWindow *window = btbh_gpu_lazy_recording(&call);
    if (window == NULL || pipeline == NULL) {
        return pipeline;
    }
    const uint64_t nanoseconds = SDL_GetTicksNS() - started_ticks;
    char name[BTBH_GPU_LAZY_CREATION_NAME_CAPACITY];
    btbh_gpu_lazy_graphics_pipeline_name(info, function, name);
    btbh_gpu_lazy_record(window, call, BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE, nanoseconds, name);
    return pipeline;
}

static void btbh_gpu_lazy_graphics_pipeline_name(
    const SDL_GPUGraphicsPipelineCreateInfo *info,
    const char *function,
    char name[BTBH_GPU_LAZY_CREATION_NAME_CAPACITY]
) {
    /* The pipeline's key: shaders, colour targets and their blending, depth-stencil, depth test, stencil, culling. */
    const size_t capacity = BTBH_GPU_LAZY_CREATION_NAME_CAPACITY;
    char scratch[16];
    size_t length = 0u;
    name[0] = '\0';
    SDL_LockSpinlock(&btbh_gpu_lazy_lock);
    btbh_gpu_lazy_append(
        name,
        capacity,
        &length,
        "vs=%s fs=%s",
        btbh_gpu_lazy_shader_name(info->vertex_shader),
        btbh_gpu_lazy_shader_name(info->fragment_shader)
    );
    SDL_UnlockSpinlock(&btbh_gpu_lazy_lock);
    const SDL_GPUGraphicsPipelineTargetInfo *targets = &info->target_info;
    if (targets->num_color_targets > 0u) {
        btbh_gpu_lazy_append(name, capacity, &length, " colors=");
    }
    for (uint32_t index = 0u; index < targets->num_color_targets; ++index) {
        const SDL_GPUColorTargetDescription *target = &targets->color_target_descriptions[index];
        const SDL_GPUColorTargetBlendState *blend = &target->blend_state;
        btbh_gpu_lazy_append(
            name,
            capacity,
            &length,
            "%s%s",
            index > 0u ? "," : "",
            btbh_gpu_lazy_format(target->format, scratch, sizeof(scratch))
        );
        if (blend->enable_blend) {
            btbh_gpu_lazy_append(
                name,
                capacity,
                &length,
                "[%s,%s,%s",
                btbh_gpu_lazy_blend_factor(blend->src_color_blendfactor),
                btbh_gpu_lazy_blend_factor(blend->dst_color_blendfactor),
                btbh_gpu_lazy_blend_op(blend->color_blend_op)
            );
            if (blend->src_alpha_blendfactor != blend->src_color_blendfactor ||
                blend->dst_alpha_blendfactor != blend->dst_color_blendfactor ||
                blend->alpha_blend_op != blend->color_blend_op) {
                btbh_gpu_lazy_append(
                    name,
                    capacity,
                    &length,
                    "/%s,%s,%s",
                    btbh_gpu_lazy_blend_factor(blend->src_alpha_blendfactor),
                    btbh_gpu_lazy_blend_factor(blend->dst_alpha_blendfactor),
                    btbh_gpu_lazy_blend_op(blend->alpha_blend_op)
                );
            }
            btbh_gpu_lazy_append(name, capacity, &length, "]");
        }
        if (blend->enable_color_write_mask && blend->color_write_mask != 0x0fu) {
            btbh_gpu_lazy_append(name, capacity, &length, "m%x", (unsigned)blend->color_write_mask);
        }
    }
    if (targets->has_depth_stencil_target) {
        btbh_gpu_lazy_append(
            name,
            capacity,
            &length,
            " ds=%s",
            btbh_gpu_lazy_format(targets->depth_stencil_format, scratch, sizeof(scratch))
        );
    }
    const SDL_GPUDepthStencilState *depth = &info->depth_stencil_state;
    if (depth->enable_depth_test) {
        btbh_gpu_lazy_append(
            name,
            capacity,
            &length,
            " depth=%s%s",
            btbh_gpu_lazy_compare(depth->compare_op),
            depth->enable_depth_write ? "+w" : ""
        );
    } else if (depth->enable_depth_write) {
        btbh_gpu_lazy_append(name, capacity, &length, " depth=w");
    }
    if (depth->enable_stencil_test) {
        btbh_gpu_lazy_append(
            name,
            capacity,
            &length,
            " stencil=%s/%s r%02x w%02x",
            btbh_gpu_lazy_compare(depth->front_stencil_state.compare_op),
            btbh_gpu_lazy_stencil_op(depth->front_stencil_state.pass_op),
            (unsigned)depth->compare_mask,
            (unsigned)depth->write_mask
        );
    }
    static const char *const culls[] = { "none", "front", "back" };
    btbh_gpu_lazy_append(
        name,
        capacity,
        &length,
        " cull=%s%s%s%s",
        (uint32_t)info->rasterizer_state.cull_mode < 3u ? culls[info->rasterizer_state.cull_mode] : "?",
        info->rasterizer_state.front_face == SDL_GPU_FRONTFACE_CLOCKWISE ? " cw" : "",
        info->rasterizer_state.enable_depth_bias ? " bias" : "",
        info->primitive_type != SDL_GPU_PRIMITIVETYPE_TRIANGLELIST ? " not-trianglelist" : ""
    );
    btbh_gpu_lazy_append(name, capacity, &length, " (%s)", btbh_gpu_lazy_function(function));
}

SDL_GPUComputePipeline *btbh_gpu_create_compute_pipeline_from(
    SDL_GPUDevice *device,
    const SDL_GPUComputePipelineCreateInfo *info,
    const char *path,
    uint64_t load_started_ticks,
    const char *function
) {
    const uint64_t started_ticks = SDL_GetTicksNS();
    SDL_GPUComputePipeline *pipeline = SDL_CreateGPUComputePipeline(device, info);
    btbh_gpu_count_creation(&btbh_gpu_creation_totals.compute_pipelines, started_ticks);
    if (pipeline != NULL) {
        btbh_gpu_prewarm_count_kind(BTBH_GPU_LAZY_CREATION_COMPUTE_PIPELINE);
    }
    uint8_t call = 0u;
    BTBHGPUWindow *window = btbh_gpu_lazy_recording(&call);
    if (window != NULL && pipeline != NULL) {
        const uint64_t finished_ticks = SDL_GetTicksNS();
        char name[BTBH_GPU_LAZY_CREATION_NAME_CAPACITY];
        (void)snprintf(
            name,
            sizeof(name),
            "cs=%s threads=%ux%ux%u%s%s%s",
            btbh_gpu_lazy_file_name(path),
            (unsigned)info->threadcount_x,
            (unsigned)info->threadcount_y,
            (unsigned)info->threadcount_z,
            function != NULL ? " (" : "",
            function != NULL ? btbh_gpu_lazy_function(function) : "",
            function != NULL ? ")" : ""
        );
        btbh_gpu_lazy_record(
            window,
            call,
            BTBH_GPU_LAZY_CREATION_COMPUTE_PIPELINE,
            finished_ticks - (load_started_ticks != 0u ? load_started_ticks : started_ticks),
            name
        );
    }
    return pipeline;
}

/* ---- Round 10 (diagnostic build, branch diag/start-prewarm-round10): the threaded prewarm (btbh_gpu_internal.h) ---- */

#define BTBH_GPU_PREWARM_MAX_THREADS 16u
#define BTBH_GPU_PREWARM_DIAG_NOTE "diagnostic build, branch diag/start-prewarm-round10"
#define BTBH_GPU_PREWARM_ERROR_CAPACITY 256u

/* A queued creation. Its address is the marker its slot holds until the join. */
typedef struct BTBHGPUPrewarmJob {
    struct BTBHGPUPrewarmJob *next;
    bool compute;
    /* Released while queued (SDL_ReleaseGPUGraphicsPipeline on the marker): the join releases what it made. */
    bool cancelled;
    /* Made by the calling thread at the join (not a worker). */
    bool by_caller;
    SDL_GPUGraphicsPipeline **graphics_slot;
    SDL_GPUComputePipeline **compute_slot;
    SDL_GPUGraphicsPipelineCreateInfo graphics_info;
    SDL_GPUColorTargetDescription color_targets[8];
    SDL_GPUVertexBufferDescription vertex_buffers[16];
    SDL_GPUVertexAttribute attributes[16];
    SDL_GPUComputePipelineCreateInfo compute_info;
    void *code;
    char entrypoint[64];
    /* The lazy creation listing's name, made when queued (empty when nothing lists). */
    char name[BTBH_GPU_LAZY_CREATION_NAME_CAPACITY];
    /* A compute file's read, before the job was queued (the listing's time includes it, as single-threaded). */
    uint64_t load_nanoseconds;
    SDL_GPUGraphicsPipeline *graphics;
    SDL_GPUComputePipeline *compute_pipeline;
    uint64_t nanoseconds;
    char error[BTBH_GPU_PREWARM_ERROR_CAPACITY];
} BTBHGPUPrewarmJob;

struct BTBHGPUPrewarmDefer {
    SDL_GPUDevice *device;
    uint32_t requested;
    uint32_t thread_count;
    SDL_Thread *threads[BTBH_GPU_PREWARM_MAX_THREADS];
    SDL_Mutex *lock;
    SDL_Condition *wake;
    SDL_Condition *idle;
    /* Every job queued since the last join, in queue order; the first no thread took yet. */
    BTBHGPUPrewarmJob *first;
    BTBHGPUPrewarmJob *last;
    BTBHGPUPrewarmJob *next_to_run;
    uint32_t running;
    bool stopping;
    /* The shaders released at the join. */
    SDL_GPUShader **shaders;
    uint32_t shader_count;
    uint32_t shader_capacity;
    /* The last join's first failed slot and its error (btbh_gpu_prewarm_slot_error). */
    const void *failed_slot;
    char failed_error[BTBH_GPU_PREWARM_ERROR_CAPACITY];
    /* A mid-prewarm join's failure its caller doesn't handle: the end fails the prewarm with it. */
    bool pending_failure;
    char pending_error[BTBH_GPU_PREWARM_ERROR_CAPACITY];
    /* The call's counts for its line. */
    uint64_t started_ticks;
    uint64_t join_nanoseconds;
    uint64_t creation_nanoseconds;
    uint64_t longest_nanoseconds;
    uint32_t queued_graphics;
    uint32_t queued_compute;
    uint32_t made_by_caller;
    uint32_t cancelled;
    uint32_t failed;
    uint32_t joins;
};

static BTBH_GPU_THREAD_LOCAL BTBHGPUPrewarmDefer *btbh_gpu_prewarm_defer_of_thread;

static void btbh_gpu_count_creation_nanoseconds(uint64_t *counter, uint64_t nanoseconds) {
    SDL_LockSpinlock(&btbh_gpu_creation_lock);
    *counter += 1u;
    btbh_gpu_creation_totals.nanoseconds += nanoseconds;
    SDL_UnlockSpinlock(&btbh_gpu_creation_lock);
}

/* The switch's value, its trailing spaces, tabs, CRs and LFs dropped (as Round 9's switches). */
static void btbh_gpu_diag_value(const char *value, char *out, size_t capacity) {
    size_t length = value != NULL ? strlen(value) : 0u;
    while (length > 0u && (value[length - 1u] == ' ' || value[length - 1u] == '\t' || value[length - 1u] == '\r' ||
                           value[length - 1u] == '\n')) {
        length -= 1u;
    }
    length = SDL_min(length, capacity - 1u);
    if (length > 0u) {
        (void)memcpy(out, value, length);
    }
    out[length] = '\0';
}

static SDL_SpinLock btbh_gpu_prewarm_echo_lock;
static char btbh_gpu_prewarm_echoed[64];
static bool btbh_gpu_prewarm_echoed_once;
static uint32_t btbh_gpu_prewarm_echo_count;

/* BTBH_GPU_DIAG_PREWARM_THREADS (read at each prewarm): 0 when unset, empty, 0 or not a number from 0 to 16. Says on
   stdout what runs: once, and again when the value changes (at most 16 lines a process). */
static uint32_t btbh_gpu_prewarm_thread_request(void) {
    const char *raw = SDL_getenv("BTBH_GPU_DIAG_PREWARM_THREADS");
    char value[64];
    btbh_gpu_diag_value(raw, value, sizeof(value));
    const char *at = value;
    while (*at == ' ' || *at == '\t') {
        at += 1;
    }
    uint32_t threads = 0u;
    bool valid = true;
    if (*at == '\0') {
        if (raw == NULL || raw[0] == '\0') {
            return 0u;
        }
    } else {
        for (const char *digit = at; *digit != '\0'; ++digit) {
            if (*digit < '0' || *digit > '9' || threads > BTBH_GPU_PREWARM_MAX_THREADS) {
                valid = false;
                break;
            }
            threads = threads * 10u + (uint32_t)(*digit - '0');
        }
        valid = valid && threads <= BTBH_GPU_PREWARM_MAX_THREADS;
    }
    SDL_LockSpinlock(&btbh_gpu_prewarm_echo_lock);
    const bool say = (!btbh_gpu_prewarm_echoed_once || strcmp(btbh_gpu_prewarm_echoed, value) != 0) &&
        btbh_gpu_prewarm_echo_count < 16u;
    if (say) {
        btbh_gpu_prewarm_echoed_once = true;
        btbh_gpu_prewarm_echo_count += 1u;
        (void)snprintf(btbh_gpu_prewarm_echoed, sizeof(btbh_gpu_prewarm_echoed), "%s", value);
    }
    SDL_UnlockSpinlock(&btbh_gpu_prewarm_echo_lock);
    if (!valid) {
        if (say) {
            (void)fprintf(
                stdout,
                "BTBH_GPU_DIAG_PREWARM_THREADS=%s: error: not a number from 0 to %u; the prewarms run single-threaded "
                "(" BTBH_GPU_PREWARM_DIAG_NOTE ")\n",
                value,
                (unsigned)BTBH_GPU_PREWARM_MAX_THREADS
            );
            (void)fflush(stdout);
        }
        return 0u;
    }
    if (say) {
        if (threads == 0u) {
            (void)fprintf(
                stdout,
                "BTBH_GPU_DIAG_PREWARM_THREADS=%s: the prewarms run single-threaded, as 0.26.1 (" BTBH_GPU_PREWARM_DIAG_NOTE
                ")\n",
                value
            );
        } else {
            (void)fprintf(
                stdout,
                "BTBH_GPU_DIAG_PREWARM_THREADS=%s: the scene prewarms queue their model, depth prepass, shadow, "
                "full-screen and FSR 3 pipelines for %u worker threads and make them at their end with the calling "
                "thread; the shaders, targets, samplers and uploads stay on the calling thread (" BTBH_GPU_PREWARM_DIAG_NOTE
                ")\n",
                value,
                (unsigned)threads
            );
        }
        (void)fflush(stdout);
    }
    return threads;
}

/* Makes one queued pipeline (a worker, or the calling thread at the join): only SDL's creation, its time and, when it
   fails, SDL's error (per thread, so taken here). */
static void btbh_gpu_prewarm_run(SDL_GPUDevice *device, BTBHGPUPrewarmJob *job) {
    const uint64_t started_ticks = SDL_GetTicksNS();
    bool made;
    if (job->compute) {
        job->compute_pipeline = SDL_CreateGPUComputePipeline(device, &job->compute_info);
        made = job->compute_pipeline != NULL;
    } else {
        job->graphics = SDL_CreateGPUGraphicsPipeline(device, &job->graphics_info);
        made = job->graphics != NULL;
    }
    job->nanoseconds = SDL_GetTicksNS() - started_ticks;
    if (!made) {
        (void)snprintf(job->error, sizeof(job->error), "%s", SDL_GetError());
    }
    if (job->code != NULL) {
        free(job->code);
        job->code = NULL;
        job->compute_info.code = NULL;
    }
}

static int SDLCALL btbh_gpu_prewarm_worker(void *data) {
    BTBHGPUPrewarmDefer *defer = (BTBHGPUPrewarmDefer *)data;
    SDL_LockMutex(defer->lock);
    for (;;) {
        while (!defer->stopping && defer->next_to_run == NULL) {
            SDL_WaitCondition(defer->wake, defer->lock);
        }
        BTBHGPUPrewarmJob *job = defer->next_to_run;
        if (job == NULL) {
            break;
        }
        defer->next_to_run = job->next;
        defer->running += 1u;
        SDL_UnlockMutex(defer->lock);
        btbh_gpu_prewarm_run(defer->device, job);
        SDL_LockMutex(defer->lock);
        defer->running -= 1u;
        SDL_BroadcastCondition(defer->idle);
    }
    SDL_UnlockMutex(defer->lock);
    return 0;
}

BTBHGPUPrewarmDefer *btbh_gpu_prewarm_defer_begin(SDL_GPUDevice *device) {
    if (device == NULL || btbh_gpu_prewarm_defer_of_thread != NULL) {
        return NULL;
    }
    const uint32_t requested = btbh_gpu_prewarm_thread_request();
    if (requested == 0u) {
        return NULL;
    }
    BTBHGPUPrewarmDefer *defer = (BTBHGPUPrewarmDefer *)calloc(1u, sizeof(*defer));
    if (defer == NULL) {
        return NULL;
    }
    defer->device = device;
    defer->requested = requested;
    defer->started_ticks = SDL_GetTicksNS();
    defer->lock = SDL_CreateMutex();
    defer->wake = SDL_CreateCondition();
    defer->idle = SDL_CreateCondition();
    if (defer->lock == NULL || defer->wake == NULL || defer->idle == NULL) {
        (void)fprintf(
            stdout,
            "BTBH_GPU_DIAG_PREWARM_THREADS: error: no mutex or condition (%s); this prewarm runs single-threaded ("
            BTBH_GPU_PREWARM_DIAG_NOTE ")\n",
            SDL_GetError()
        );
        (void)fflush(stdout);
        SDL_DestroyCondition(defer->idle);
        SDL_DestroyCondition(defer->wake);
        SDL_DestroyMutex(defer->lock);
        free(defer);
        return NULL;
    }
    for (uint32_t index = 0u; index < requested; ++index) {
        SDL_Thread *thread = SDL_CreateThread(btbh_gpu_prewarm_worker, "btbh_prewarm", defer);
        if (thread == NULL) {
            /* (Fewer workers: the calling thread makes what they don't at the join.) */
            break;
        }
        defer->threads[defer->thread_count++] = thread;
    }
    btbh_gpu_prewarm_defer_of_thread = defer;
    return defer;
}

bool btbh_gpu_prewarm_deferring(void) {
    return btbh_gpu_prewarm_defer_of_thread != NULL;
}

static void btbh_gpu_prewarm_queue(BTBHGPUPrewarmDefer *defer, BTBHGPUPrewarmJob *job) {
    SDL_LockMutex(defer->lock);
    if (defer->last != NULL) {
        defer->last->next = job;
    } else {
        defer->first = job;
    }
    defer->last = job;
    if (defer->next_to_run == NULL) {
        defer->next_to_run = job;
    }
    SDL_SignalCondition(defer->wake);
    SDL_UnlockMutex(defer->lock);
}

SDL_GPUGraphicsPipeline *btbh_gpu_prewarm_graphics_pipeline_at(
    SDL_GPUDevice *device,
    const SDL_GPUGraphicsPipelineCreateInfo *info,
    SDL_GPUGraphicsPipeline **slot,
    const char *function
) {
    BTBHGPUPrewarmDefer *defer = btbh_gpu_prewarm_defer_of_thread;
    if (defer == NULL ||
        slot == NULL ||
        info == NULL ||
        device != defer->device ||
        info->props != 0u ||
        info->target_info.num_color_targets > SDL_arraysize(((BTBHGPUPrewarmJob *)NULL)->color_targets) ||
        info->vertex_input_state.num_vertex_buffers > SDL_arraysize(((BTBHGPUPrewarmJob *)NULL)->vertex_buffers) ||
        info->vertex_input_state.num_vertex_attributes > SDL_arraysize(((BTBHGPUPrewarmJob *)NULL)->attributes)) {
        return btbh_gpu_create_graphics_pipeline_at(device, info, function);
    }
    BTBHGPUPrewarmJob *job = (BTBHGPUPrewarmJob *)calloc(1u, sizeof(*job));
    if (job == NULL) {
        return btbh_gpu_create_graphics_pipeline_at(device, info, function);
    }
    job->graphics_slot = slot;
    job->graphics_info = *info;
    if (info->target_info.num_color_targets > 0u) {
        (void)memcpy(
            job->color_targets,
            info->target_info.color_target_descriptions,
            (size_t)info->target_info.num_color_targets * sizeof(job->color_targets[0])
        );
    }
    if (info->vertex_input_state.num_vertex_buffers > 0u) {
        (void)memcpy(
            job->vertex_buffers,
            info->vertex_input_state.vertex_buffer_descriptions,
            (size_t)info->vertex_input_state.num_vertex_buffers * sizeof(job->vertex_buffers[0])
        );
    }
    if (info->vertex_input_state.num_vertex_attributes > 0u) {
        (void)memcpy(
            job->attributes,
            info->vertex_input_state.vertex_attributes,
            (size_t)info->vertex_input_state.num_vertex_attributes * sizeof(job->attributes[0])
        );
    }
    job->graphics_info.target_info.color_target_descriptions = job->color_targets;
    job->graphics_info.vertex_input_state.vertex_buffer_descriptions = job->vertex_buffers;
    job->graphics_info.vertex_input_state.vertex_attributes = job->attributes;
    uint8_t call = 0u;
    if (btbh_gpu_lazy_recording(&call) != NULL) {
        btbh_gpu_lazy_graphics_pipeline_name(info, function, job->name);
    }
    defer->queued_graphics += 1u;
    btbh_gpu_prewarm_queue(defer, job);
    return (SDL_GPUGraphicsPipeline *)(void *)job;
}

SDL_GPUComputePipeline *btbh_gpu_prewarm_compute_pipeline_from(
    SDL_GPUDevice *device,
    const SDL_GPUComputePipelineCreateInfo *info,
    const char *path,
    uint64_t load_started_ticks,
    SDL_GPUComputePipeline **slot,
    const char *function
) {
    BTBHGPUPrewarmDefer *defer = btbh_gpu_prewarm_defer_of_thread;
    const size_t entrypoint_length = info != NULL && info->entrypoint != NULL ? strlen(info->entrypoint) : 0u;
    if (defer == NULL ||
        slot == NULL ||
        info == NULL ||
        device != defer->device ||
        info->props != 0u ||
        info->code == NULL ||
        info->code_size == 0u ||
        entrypoint_length >= sizeof(((BTBHGPUPrewarmJob *)NULL)->entrypoint)) {
        return btbh_gpu_create_compute_pipeline_from(device, info, path, load_started_ticks, function);
    }
    BTBHGPUPrewarmJob *job = (BTBHGPUPrewarmJob *)calloc(1u, sizeof(*job));
    void *code = job != NULL ? malloc(info->code_size) : NULL;
    if (code == NULL) {
        free(job);
        return btbh_gpu_create_compute_pipeline_from(device, info, path, load_started_ticks, function);
    }
    (void)memcpy(code, info->code, info->code_size);
    job->compute = true;
    job->compute_slot = slot;
    job->compute_info = *info;
    job->code = code;
    job->compute_info.code = (const Uint8 *)code;
    if (info->entrypoint != NULL) {
        (void)memcpy(job->entrypoint, info->entrypoint, entrypoint_length + 1u);
        job->compute_info.entrypoint = job->entrypoint;
    }
    uint8_t call = 0u;
    if (btbh_gpu_lazy_recording(&call) != NULL) {
        (void)snprintf(
            job->name,
            sizeof(job->name),
            "cs=%s threads=%ux%ux%u%s%s%s",
            btbh_gpu_lazy_file_name(path),
            (unsigned)info->threadcount_x,
            (unsigned)info->threadcount_y,
            (unsigned)info->threadcount_z,
            function != NULL ? " (" : "",
            function != NULL ? btbh_gpu_lazy_function(function) : "",
            function != NULL ? ")" : ""
        );
        job->load_nanoseconds = load_started_ticks != 0u ? SDL_GetTicksNS() - load_started_ticks : 0u;
    }
    defer->queued_compute += 1u;
    btbh_gpu_prewarm_queue(defer, job);
    return (SDL_GPUComputePipeline *)(void *)job;
}

void btbh_gpu_prewarm_release_shader(SDL_GPUDevice *device, SDL_GPUShader *shader) {
    if (shader == NULL) {
        return;
    }
    BTBHGPUPrewarmDefer *defer = btbh_gpu_prewarm_defer_of_thread;
    if (defer == NULL || device != defer->device) {
        SDL_ReleaseGPUShader(device, shader);
        return;
    }
    if (defer->shader_count == defer->shader_capacity) {
        const uint32_t capacity = defer->shader_capacity == 0u ? 64u : defer->shader_capacity * 2u;
        SDL_GPUShader **grown = (SDL_GPUShader **)realloc(defer->shaders, (size_t)capacity * sizeof(*grown));
        if (grown == NULL) {
            /* (No room to keep it: every queued pipeline is made first, then it goes now.) */
            char ignored[BTBH_GPU_PREWARM_ERROR_CAPACITY];
            (void)btbh_gpu_prewarm_defer_join(NULL, 0u, ignored, sizeof(ignored));
            SDL_ReleaseGPUShader(device, shader);
            return;
        }
        defer->shaders = grown;
        defer->shader_capacity = capacity;
    }
    defer->shaders[defer->shader_count++] = shader;
}

/* Finds a queued job by its marker and cancels it (the release wrappers). */
static bool btbh_gpu_prewarm_cancel(const void *marker, bool compute) {
    BTBHGPUPrewarmDefer *defer = btbh_gpu_prewarm_defer_of_thread;
    if (defer == NULL || marker == NULL) {
        return false;
    }
    bool found = false;
    SDL_LockMutex(defer->lock);
    for (BTBHGPUPrewarmJob *job = defer->first; job != NULL; job = job->next) {
        if ((const void *)job == marker && job->compute == compute) {
            job->cancelled = true;
            found = true;
            break;
        }
    }
    SDL_UnlockMutex(defer->lock);
    return found;
}

void btbh_gpu_release_graphics_pipeline_at(SDL_GPUDevice *device, SDL_GPUGraphicsPipeline *pipeline) {
    if (btbh_gpu_prewarm_defer_of_thread != NULL && btbh_gpu_prewarm_cancel(pipeline, false)) {
        return;
    }
    (SDL_ReleaseGPUGraphicsPipeline)(device, pipeline);
}

void btbh_gpu_release_compute_pipeline_at(SDL_GPUDevice *device, SDL_GPUComputePipeline *pipeline) {
    if (btbh_gpu_prewarm_defer_of_thread != NULL && btbh_gpu_prewarm_cancel(pipeline, true)) {
        return;
    }
    (SDL_ReleaseGPUComputePipeline)(device, pipeline);
}

const char *btbh_gpu_prewarm_slot_error(const void *slot) {
    const BTBHGPUPrewarmDefer *defer = btbh_gpu_prewarm_defer_of_thread;
    return defer != NULL && slot != NULL && defer->failed_slot == slot ? defer->failed_error : NULL;
}

/* The join: the calling thread makes what no worker took, waits for the workers, then in queue order writes each
   pipeline into its slot and counts and names it as single-threaded, and releases the kept shaders. */
static bool btbh_gpu_prewarm_join_scope(BTBHGPUPrewarmDefer *defer, char *message, size_t message_capacity) {
    const uint64_t join_started_ticks = SDL_GetTicksNS();
    SDL_LockMutex(defer->lock);
    while (defer->next_to_run != NULL) {
        BTBHGPUPrewarmJob *job = defer->next_to_run;
        defer->next_to_run = job->next;
        defer->running += 1u;
        SDL_UnlockMutex(defer->lock);
        btbh_gpu_prewarm_run(defer->device, job);
        job->by_caller = true;
        SDL_LockMutex(defer->lock);
        defer->running -= 1u;
    }
    while (defer->running > 0u) {
        SDL_WaitCondition(defer->idle, defer->lock);
    }
    BTBHGPUPrewarmJob *jobs = defer->first;
    defer->first = NULL;
    defer->last = NULL;
    SDL_UnlockMutex(defer->lock);
    defer->joins += 1u;
    defer->failed_slot = NULL;
    defer->failed_error[0] = '\0';
    bool failed = false;
    while (jobs != NULL) {
        BTBHGPUPrewarmJob *job = jobs;
        jobs = job->next;
        defer->creation_nanoseconds += job->nanoseconds;
        defer->longest_nanoseconds = SDL_max(defer->longest_nanoseconds, job->nanoseconds);
        defer->made_by_caller += job->by_caller ? 1u : 0u;
        const void *marker = (const void *)job;
        const bool made = job->compute ? job->compute_pipeline != NULL : job->graphics != NULL;
        /* (A cancelled job's slot may be gone with its runtime: it is never read.) */
        const bool holds_marker = !job->cancelled &&
            (job->compute
                ? (const void *)*job->compute_slot == marker
                : (const void *)*job->graphics_slot == marker);
        bool keep = false;
        if (job->cancelled) {
            defer->cancelled += 1u;
        } else if (failed) {
            /* (Single-threaded, the prewarm would have stopped at the first failure: nothing later is kept.) */
            if (holds_marker) {
                if (job->compute) {
                    *job->compute_slot = NULL;
                } else {
                    *job->graphics_slot = NULL;
                }
            }
        } else if (!made) {
            failed = true;
            defer->failed += 1u;
            defer->failed_slot = job->compute ? (const void *)job->compute_slot : (const void *)job->graphics_slot;
            (void)snprintf(defer->failed_error, sizeof(defer->failed_error), "%s", job->error);
            if (message != NULL && message_capacity > 0u) {
                (void)snprintf(message, message_capacity, "%s", job->error);
            }
            if (holds_marker) {
                if (job->compute) {
                    *job->compute_slot = NULL;
                } else {
                    *job->graphics_slot = NULL;
                }
            }
        } else if (!holds_marker) {
            (void)fprintf(
                stdout,
                "BTBH_GPU_DIAG_PREWARM_THREADS: error: a queued pipeline's slot changed before the join (%s); its "
                "pipeline is released (" BTBH_GPU_PREWARM_DIAG_NOTE ")\n",
                job->name[0] != '\0' ? job->name : "unnamed"
            );
            (void)fflush(stdout);
        } else {
            keep = true;
            const BTBHGPULazyCreationKind kind = job->compute
                ? BTBH_GPU_LAZY_CREATION_COMPUTE_PIPELINE
                : BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE;
            if (job->compute) {
                *job->compute_slot = job->compute_pipeline;
                btbh_gpu_count_creation_nanoseconds(&btbh_gpu_creation_totals.compute_pipelines, job->nanoseconds);
            } else {
                *job->graphics_slot = job->graphics;
                btbh_gpu_count_creation_nanoseconds(&btbh_gpu_creation_totals.graphics_pipelines, job->nanoseconds);
            }
            btbh_gpu_prewarm_count_kind(kind);
            uint8_t call = 0u;
            BTBHGPUWindow *window = btbh_gpu_lazy_recording(&call);
            if (window != NULL) {
                btbh_gpu_lazy_record(
                    window,
                    call,
                    kind,
                    job->nanoseconds + job->load_nanoseconds,
                    job->name[0] != '\0' ? job->name : "?"
                );
            }
        }
        if (!keep && made) {
            if (job->compute) {
                (SDL_ReleaseGPUComputePipeline)(defer->device, job->compute_pipeline);
            } else {
                (SDL_ReleaseGPUGraphicsPipeline)(defer->device, job->graphics);
            }
        }
        free(job->code);
        free(job);
    }
    for (uint32_t index = 0u; index < defer->shader_count; ++index) {
        SDL_ReleaseGPUShader(defer->device, defer->shaders[index]);
    }
    defer->shader_count = 0u;
    defer->join_nanoseconds += SDL_GetTicksNS() - join_started_ticks;
    return !failed;
}

bool btbh_gpu_prewarm_defer_join(
    const void *handled,
    size_t handled_bytes,
    char *message,
    size_t message_capacity
) {
    BTBHGPUPrewarmDefer *defer = btbh_gpu_prewarm_defer_of_thread;
    if (defer == NULL || btbh_gpu_prewarm_join_scope(defer, message, message_capacity)) {
        return true;
    }
    const uintptr_t first = (uintptr_t)handled;
    const uintptr_t slot = (uintptr_t)defer->failed_slot;
    const bool handled_here = handled != NULL && slot >= first && slot - first < (uintptr_t)handled_bytes;
    if (!handled_here && !defer->pending_failure) {
        defer->pending_failure = true;
        (void)snprintf(defer->pending_error, sizeof(defer->pending_error), "%s", defer->failed_error);
    }
    return false;
}

bool btbh_gpu_prewarm_defer_end(BTBHGPUPrewarmDefer *defer, char *message, size_t message_capacity) {
    if (defer == NULL) {
        return true;
    }
    bool joined = btbh_gpu_prewarm_join_scope(defer, message, message_capacity);
    if (joined && defer->pending_failure) {
        joined = false;
        if (message != NULL && message_capacity > 0u) {
            (void)snprintf(message, message_capacity, "%s", defer->pending_error);
        }
    }
    SDL_LockMutex(defer->lock);
    defer->stopping = true;
    SDL_BroadcastCondition(defer->wake);
    SDL_UnlockMutex(defer->lock);
    for (uint32_t index = 0u; index < defer->thread_count; ++index) {
        SDL_WaitThread(defer->threads[index], NULL);
    }
    btbh_gpu_prewarm_defer_of_thread = NULL;
    const uint32_t queued = defer->queued_graphics + defer->queued_compute;
    if (queued > 0u) {
        (void)fprintf(
            stdout,
            "BTBH_GPU_DIAG_PREWARM_THREADS=%u: the prewarm queued %u pipelines (%u graphics, %u compute) for %u "
            "workers, %u made by the calling thread, %u cancelled, %u failed; %.1f ms in all, %.1f ms of it in %u "
            "join(s); their creations %.1f ms summed, the longest %.1f ms (" BTBH_GPU_PREWARM_DIAG_NOTE ")\n",
            (unsigned)defer->requested,
            (unsigned)queued,
            (unsigned)defer->queued_graphics,
            (unsigned)defer->queued_compute,
            (unsigned)defer->thread_count,
            (unsigned)defer->made_by_caller,
            (unsigned)defer->cancelled,
            (unsigned)defer->failed,
            (double)(SDL_GetTicksNS() - defer->started_ticks) / 1000000.0,
            (double)defer->join_nanoseconds / 1000000.0,
            (unsigned)defer->joins,
            (double)defer->creation_nanoseconds / 1000000.0,
            (double)defer->longest_nanoseconds / 1000000.0
        );
        (void)fflush(stdout);
    }
    free(defer->shaders);
    SDL_DestroyCondition(defer->idle);
    SDL_DestroyCondition(defer->wake);
    SDL_DestroyMutex(defer->lock);
    free(defer);
    return joined;
}

/* ---- Round 10 (diagnostic build, branch diag/start-prewarm-round10): the pipeline cache (btbh_gpu_internal.h) ----
   What patches/sdl-vk-pipeline-cache.patch adds to SDL's Vulkan backend (an unpatched SDL ignores the creation
   properties and has no hook): */
#define BTBH_GPU_SDL_VK_CACHE_CREATE_BOOLEAN "SDL.gpu.device.create.vulkan.btbh_pipeline_cache"
#define BTBH_GPU_SDL_VK_CACHE_CREATE_DATA_POINTER "SDL.gpu.device.create.vulkan.btbh_pipeline_cache_data"
#define BTBH_GPU_SDL_VK_CACHE_CREATE_SIZE_NUMBER "SDL.gpu.device.create.vulkan.btbh_pipeline_cache_size"
#define BTBH_GPU_SDL_VK_CACHE_HOOKS_POINTER "SDL.gpu.device.vulkan.btbh_pipeline_cache"
#define BTBH_GPU_SDL_VK_CACHE_LOAD_STRING "SDL.gpu.device.vulkan.btbh_pipeline_cache_load"
#define BTBH_GPU_SDL_VK_CACHE_START_SIZE_NUMBER "SDL.gpu.device.vulkan.btbh_pipeline_cache_start_size"
typedef struct BTBHGPUSDLVulkanPipelineCacheHooks {
    Uint32 version; /* 1 */
    Uint32 size;    /* sizeof this struct */
    /* vkGetPipelineCacheData of the device's cache: data NULL, the size into *size; else up to *size bytes, *size set
       to what was written. False on failure (SDL's error set). */
    bool (SDLCALL *get_data)(SDL_GPUDevice *device, void *data, size_t *size);
} BTBHGPUSDLVulkanPipelineCacheHooks;

/* The file: "BTBHVKPC", the format's version (1), 0, the driver's data's size and its FNV-1a 64 hash (little-endian, as
   the hosts that run it), then the driver's data. So a short, cut or corrupt file is refused before the driver sees
   it; the driver's own header (vendor, device, driver's cache UUID) is the patch's check. */
#define BTBH_GPU_PIPELINE_CACHE_MAGIC "BTBHVKPC"
#define BTBH_GPU_PIPELINE_CACHE_HEADER 32u
#define BTBH_GPU_PIPELINE_CACHE_MAX_BYTES (256u * 1024u * 1024u)
#define BTBH_GPU_PIPELINE_CACHE_SAVE_INTERVAL_NS 2000000000u

static struct {
    /* Set by _open for the device being made, kept until its _close. */
    bool requested;
    char path[1024];
    void *file;
    size_t file_size;
    const char *verdict;
    SDL_GPUDevice *device;
    const BTBHGPUSDLVulkanPipelineCacheHooks *hooks;
    bool saved_once;
    uint64_t saved_ticks;
    /* The driver's data the file holds (loaded and accepted, or saved): the same again isn't written. */
    bool data_known;
    bool said_unchanged;
    uint64_t saved_hash;
    size_t saved_size;
    /* btbh_gpu_creation_totals' pipelines at the last load or save: more since then, the cache may have grown. */
    uint64_t pipelines_at_save;
} btbh_gpu_pipeline_cache;
/* Files written by the process (the test accessor). */
static uint32_t btbh_gpu_pipeline_cache_saves;

void btbh_gpu_pipeline_cache_test_state(BTBHGPUPipelineCacheTestState *state) {
    if (state == NULL) {
        return;
    }
    state->requested = btbh_gpu_pipeline_cache.requested;
    state->hooked = btbh_gpu_pipeline_cache.hooks != NULL;
    state->verdict = btbh_gpu_pipeline_cache.verdict;
    state->saves = btbh_gpu_pipeline_cache_saves;
}

static uint64_t btbh_gpu_pipeline_cache_hash(const uint8_t *bytes, size_t size) {
    uint64_t hash = 14695981039346656037ull;
    for (size_t index = 0u; index < size; ++index) {
        hash ^= bytes[index];
        hash *= 1099511628211ull;
    }
    return hash;
}

static void btbh_gpu_pipeline_cache_put64(uint8_t *at, uint64_t value) {
    for (uint32_t index = 0u; index < 8u; ++index) {
        at[index] = (uint8_t)(value >> (8u * index));
    }
}

static uint64_t btbh_gpu_pipeline_cache_get64(const uint8_t *at) {
    uint64_t value = 0u;
    for (uint32_t index = 0u; index < 8u; ++index) {
        value |= (uint64_t)at[index] << (8u * index);
    }
    return value;
}

static uint64_t btbh_gpu_pipeline_cache_pipelines(void) {
    SDL_LockSpinlock(&btbh_gpu_creation_lock);
    const uint64_t pipelines = btbh_gpu_creation_totals.graphics_pipelines + btbh_gpu_creation_totals.compute_pipelines;
    SDL_UnlockSpinlock(&btbh_gpu_creation_lock);
    return pipelines;
}

void btbh_gpu_pipeline_cache_open(SDL_PropertiesID properties) {
    if (btbh_gpu_pipeline_cache.requested) {
        /* (Another device holds it; this one runs without, as 0.26.1.) */
        char value[1024];
        btbh_gpu_diag_value(SDL_getenv("BTBH_GPU_DIAG_PIPELINE_CACHE"), value, sizeof(value));
        if (value[0] != '\0') {
            (void)fprintf(
                stdout,
                "BTBH_GPU_DIAG_PIPELINE_CACHE=%s: error: another device has the pipeline cache; this one runs without ("
                BTBH_GPU_PREWARM_DIAG_NOTE ")\n",
                value
            );
            (void)fflush(stdout);
        }
        return;
    }
    char path[sizeof(btbh_gpu_pipeline_cache.path)];
    btbh_gpu_diag_value(SDL_getenv("BTBH_GPU_DIAG_PIPELINE_CACHE"), path, sizeof(path));
    if (path[0] == '\0') {
        return;
    }
    const char *driver = SDL_GetStringProperty(properties, SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING, "");
    if (driver == NULL || strcmp(driver, "vulkan") != 0) {
        (void)fprintf(
            stdout,
            "BTBH_GPU_DIAG_PIPELINE_CACHE=%s: error: the cache is Vulkan's (this device asks for %s); nothing is loaded or "
            "saved (" BTBH_GPU_PREWARM_DIAG_NOTE ")\n",
            path,
            driver != NULL && driver[0] != '\0' ? driver : "any backend"
        );
        (void)fflush(stdout);
        return;
    }
    SDL_zero(btbh_gpu_pipeline_cache);
    btbh_gpu_pipeline_cache.requested = true;
    (void)memcpy(btbh_gpu_pipeline_cache.path, path, sizeof(path));
    size_t size = 0u;
    uint8_t *file = (uint8_t *)SDL_LoadFile(path, &size);
    const uint8_t *payload = NULL;
    size_t payload_size = 0u;
    if (file == NULL) {
        btbh_gpu_pipeline_cache.verdict = "no file: the cache starts empty (cold)";
    } else if (size < BTBH_GPU_PIPELINE_CACHE_HEADER) {
        btbh_gpu_pipeline_cache.verdict = "rejected by the renderer: shorter than its 32-byte header";
    } else if (memcmp(file, BTBH_GPU_PIPELINE_CACHE_MAGIC, 8u) != 0) {
        btbh_gpu_pipeline_cache.verdict = "rejected by the renderer: not a BTBHVKPC file";
    } else if (file[8] != 1u || file[9] != 0u || file[10] != 0u || file[11] != 0u) {
        btbh_gpu_pipeline_cache.verdict = "rejected by the renderer: another version of the file";
    } else if (btbh_gpu_pipeline_cache_get64(file + 16u) != (uint64_t)(size - BTBH_GPU_PIPELINE_CACHE_HEADER)) {
        btbh_gpu_pipeline_cache.verdict = "rejected by the renderer: its size isn't the header's (cut short or grown)";
    } else if (size > BTBH_GPU_PIPELINE_CACHE_MAX_BYTES) {
        btbh_gpu_pipeline_cache.verdict = "rejected by the renderer: larger than 256 MB";
    } else if (btbh_gpu_pipeline_cache_hash(file + BTBH_GPU_PIPELINE_CACHE_HEADER, size - BTBH_GPU_PIPELINE_CACHE_HEADER) !=
               btbh_gpu_pipeline_cache_get64(file + 24u)) {
        btbh_gpu_pipeline_cache.verdict = "rejected by the renderer: its hash doesn't match (corrupt)";
    } else {
        payload = file + BTBH_GPU_PIPELINE_CACHE_HEADER;
        payload_size = size - BTBH_GPU_PIPELINE_CACHE_HEADER;
        btbh_gpu_pipeline_cache.data_known = true;
        btbh_gpu_pipeline_cache.saved_size = payload_size;
        btbh_gpu_pipeline_cache.saved_hash = btbh_gpu_pipeline_cache_get64(file + 24u);
    }
    btbh_gpu_pipeline_cache.file = file;
    btbh_gpu_pipeline_cache.file_size = file != NULL ? size : 0u;
    (void)SDL_SetBooleanProperty(properties, BTBH_GPU_SDL_VK_CACHE_CREATE_BOOLEAN, true);
    if (payload != NULL && payload_size > 0u) {
        (void)SDL_SetPointerProperty(properties, BTBH_GPU_SDL_VK_CACHE_CREATE_DATA_POINTER, (void *)payload);
        (void)SDL_SetNumberProperty(properties, BTBH_GPU_SDL_VK_CACHE_CREATE_SIZE_NUMBER, (Sint64)payload_size);
    }
}

void btbh_gpu_pipeline_cache_opened(SDL_GPUDevice *device) {
    if (!btbh_gpu_pipeline_cache.requested || btbh_gpu_pipeline_cache.device != NULL) {
        return;
    }
    const size_t file_size = btbh_gpu_pipeline_cache.file_size;
    SDL_free(btbh_gpu_pipeline_cache.file);
    btbh_gpu_pipeline_cache.file = NULL;
    if (device == NULL) {
        SDL_zero(btbh_gpu_pipeline_cache);
        return;
    }
    const SDL_PropertiesID props = SDL_GetGPUDeviceProperties(device);
    const BTBHGPUSDLVulkanPipelineCacheHooks *hooks = (const BTBHGPUSDLVulkanPipelineCacheHooks *)SDL_GetPointerProperty(
        props,
        BTBH_GPU_SDL_VK_CACHE_HOOKS_POINTER,
        NULL
    );
    if (hooks == NULL || hooks->version != 1u || hooks->size < sizeof(*hooks) || hooks->get_data == NULL) {
        (void)fprintf(
            stdout,
            "BTBH_GPU_DIAG_PIPELINE_CACHE=%s: error: this SDL has no pipeline cache (%s: build SDL with "
            "patches/sdl-vk-pipeline-cache.patch); nothing is loaded or saved (" BTBH_GPU_PREWARM_DIAG_NOTE ")\n",
            btbh_gpu_pipeline_cache.path,
            hooks == NULL ? "no hook in the device's properties" : "another version of the hook"
        );
        (void)fflush(stdout);
        SDL_zero(btbh_gpu_pipeline_cache);
        btbh_gpu_pipeline_cache.requested = true;
        btbh_gpu_pipeline_cache.device = device;
        return;
    }
    btbh_gpu_pipeline_cache.device = device;
    btbh_gpu_pipeline_cache.hooks = hooks;
    btbh_gpu_pipeline_cache.pipelines_at_save = btbh_gpu_pipeline_cache_pipelines();
    const char *sdl_verdict = SDL_GetStringProperty(props, BTBH_GPU_SDL_VK_CACHE_LOAD_STRING, "?");
    const Sint64 start_size = SDL_GetNumberProperty(props, BTBH_GPU_SDL_VK_CACHE_START_SIZE_NUMBER, -1);
    /* (The verdict: the renderer's own (no file, or the file refused before SDL saw it), else SDL's: accepted (the
       driver's header matched; the driver's cache size after the load says how much it kept), or rejected and why.) */
    const char *verdict = btbh_gpu_pipeline_cache.verdict != NULL
        ? btbh_gpu_pipeline_cache.verdict
        : (strcmp(sdl_verdict, "accepted") == 0 ? "accepted by SDL's header check" : sdl_verdict);
    (void)fprintf(
        stdout,
        "BTBH_GPU_DIAG_PIPELINE_CACHE=%s: load: %llu bytes read (%llu of the driver's data) -> %s; the driver's cache "
        "holds %lld bytes after the load (" BTBH_GPU_PREWARM_DIAG_NOTE ")\n",
        btbh_gpu_pipeline_cache.path,
        (unsigned long long)file_size,
        (unsigned long long)(file_size >= BTBH_GPU_PIPELINE_CACHE_HEADER ? file_size - BTBH_GPU_PIPELINE_CACHE_HEADER : 0u),
        verdict,
        (long long)start_size
    );
    (void)fflush(stdout);
}

/* Writes the driver's data to the file (a temporary beside it, then renamed over it). */
static void btbh_gpu_pipeline_cache_save(const char *why, uint64_t pipelines) {
    const BTBHGPUSDLVulkanPipelineCacheHooks *hooks = btbh_gpu_pipeline_cache.hooks;
    SDL_GPUDevice *device = btbh_gpu_pipeline_cache.device;
    const uint64_t started_ticks = SDL_GetTicksNS();
    const uint64_t made = pipelines - btbh_gpu_pipeline_cache.pipelines_at_save;
    btbh_gpu_pipeline_cache.pipelines_at_save = pipelines;
    size_t size = 0u;
    const char *problem = NULL;
    uint8_t *bytes = NULL;
    if (!hooks->get_data(device, NULL, &size)) {
        problem = "the driver gave no size";
    } else if (size + BTBH_GPU_PIPELINE_CACHE_HEADER > BTBH_GPU_PIPELINE_CACHE_MAX_BYTES) {
        problem = "larger than 256 MB";
    } else if ((bytes = (uint8_t *)malloc(size + BTBH_GPU_PIPELINE_CACHE_HEADER)) == NULL) {
        problem = "no memory";
    } else if (!hooks->get_data(device, bytes + BTBH_GPU_PIPELINE_CACHE_HEADER, &size)) {
        problem = "the driver gave no data";
    }
    if (problem != NULL) {
        (void)fprintf(
            stdout,
            "BTBH_GPU_DIAG_PIPELINE_CACHE=%s: error: not saved (%s): %s; %s (" BTBH_GPU_PREWARM_DIAG_NOTE ")\n",
            btbh_gpu_pipeline_cache.path,
            why,
            problem,
            SDL_GetError()
        );
        (void)fflush(stdout);
        free(bytes);
        return;
    }
    const uint64_t hash = btbh_gpu_pipeline_cache_hash(bytes + BTBH_GPU_PIPELINE_CACHE_HEADER, size);
    if (btbh_gpu_pipeline_cache.data_known && btbh_gpu_pipeline_cache.saved_size == size &&
        btbh_gpu_pipeline_cache.saved_hash == hash) {
        /* (The file holds it already: not written. Said once a device.) */
        btbh_gpu_pipeline_cache.saved_once = true;
        btbh_gpu_pipeline_cache.saved_ticks = SDL_GetTicksNS();
        if (!btbh_gpu_pipeline_cache.said_unchanged) {
            btbh_gpu_pipeline_cache.said_unchanged = true;
            (void)fprintf(
                stdout,
                "BTBH_GPU_DIAG_PIPELINE_CACHE=%s: unchanged (%llu bytes of the driver's data, as the file holds), not "
                "written (%s; %llu pipelines made since the last load or save; said once) (" BTBH_GPU_PREWARM_DIAG_NOTE
                ")\n",
                btbh_gpu_pipeline_cache.path,
                (unsigned long long)size,
                why,
                (unsigned long long)made
            );
            (void)fflush(stdout);
        }
        free(bytes);
        return;
    }
    (void)memcpy(bytes, BTBH_GPU_PIPELINE_CACHE_MAGIC, 8u);
    bytes[8] = 1u;
    bytes[9] = 0u;
    bytes[10] = 0u;
    bytes[11] = 0u;
    (void)memset(bytes + 12u, 0, 4u);
    btbh_gpu_pipeline_cache_put64(bytes + 16u, (uint64_t)size);
    btbh_gpu_pipeline_cache_put64(bytes + 24u, hash);
    char temporary[sizeof(btbh_gpu_pipeline_cache.path) + 8u];
    (void)snprintf(temporary, sizeof(temporary), "%s.tmp", btbh_gpu_pipeline_cache.path);
    const size_t total = size + BTBH_GPU_PIPELINE_CACHE_HEADER;
    SDL_IOStream *stream = SDL_IOFromFile(temporary, "wb");
    bool written = stream != NULL && SDL_WriteIO(stream, bytes, total) == total;
    if (stream != NULL) {
        written = SDL_CloseIO(stream) && written;
    }
    written = written && SDL_RenamePath(temporary, btbh_gpu_pipeline_cache.path);
    free(bytes);
    if (!written) {
        (void)fprintf(
            stdout,
            "BTBH_GPU_DIAG_PIPELINE_CACHE=%s: error: not saved (%s): %s (" BTBH_GPU_PREWARM_DIAG_NOTE ")\n",
            btbh_gpu_pipeline_cache.path,
            why,
            SDL_GetError()
        );
        (void)fflush(stdout);
        (void)SDL_RemovePath(temporary);
        return;
    }
    btbh_gpu_pipeline_cache.saved_once = true;
    btbh_gpu_pipeline_cache.data_known = true;
    btbh_gpu_pipeline_cache_saves += 1u;
    btbh_gpu_pipeline_cache.saved_size = size;
    btbh_gpu_pipeline_cache.saved_hash = hash;
    btbh_gpu_pipeline_cache.saved_ticks = SDL_GetTicksNS();
    (void)fprintf(
        stdout,
        "BTBH_GPU_DIAG_PIPELINE_CACHE=%s: saved %llu bytes (%llu of the driver's data) in %.1f ms (%s; %llu pipelines "
        "made since the last load or save) (" BTBH_GPU_PREWARM_DIAG_NOTE ")\n",
        btbh_gpu_pipeline_cache.path,
        (unsigned long long)total,
        (unsigned long long)size,
        (double)(btbh_gpu_pipeline_cache.saved_ticks - started_ticks) / 1000000.0,
        why,
        (unsigned long long)made
    );
    (void)fflush(stdout);
}

void btbh_gpu_pipeline_cache_prewarm_end(SDL_GPUDevice *device, uint32_t pipelines_made) {
    if (btbh_gpu_pipeline_cache.hooks == NULL || device == NULL || device != btbh_gpu_pipeline_cache.device) {
        return;
    }
    const uint64_t pipelines = btbh_gpu_pipeline_cache_pipelines();
    if (pipelines == btbh_gpu_pipeline_cache.pipelines_at_save) {
        return;
    }
    /* (A prewarm in parts, Be The Bullet Hell v2's graphics measure, saves at most every 2 s, and the first part that
       makes nothing, or the frame's own prewarm after them, saves the rest.) */
    if (pipelines_made == 0u || !btbh_gpu_pipeline_cache.saved_once ||
        SDL_GetTicksNS() - btbh_gpu_pipeline_cache.saved_ticks >= BTBH_GPU_PIPELINE_CACHE_SAVE_INTERVAL_NS) {
        btbh_gpu_pipeline_cache_save("after a prewarm", pipelines);
    }
}

void btbh_gpu_pipeline_cache_close(SDL_GPUDevice *device) {
    if (!btbh_gpu_pipeline_cache.requested || device == NULL || device != btbh_gpu_pipeline_cache.device) {
        return;
    }
    if (btbh_gpu_pipeline_cache.hooks != NULL) {
        const uint64_t pipelines = btbh_gpu_pipeline_cache_pipelines();
        if (pipelines != btbh_gpu_pipeline_cache.pipelines_at_save) {
            btbh_gpu_pipeline_cache_save("at the device's shutdown", pipelines);
        }
    }
    SDL_zero(btbh_gpu_pipeline_cache);
}

uint64_t btbh_gpu_lazy_creation_clock(void) {
    uint8_t call = 0u;
    return btbh_gpu_lazy_recording(&call) != NULL ? SDL_GetTicksNS() : 0u;
}

uint32_t btbh_gpu_prewarm_count_end(BTBHGPUPrewarmCountScope *scope, const char *call) {
    if (scope == NULL || !scope->active) {
        return 0u;
    }
    btbh_gpu_prewarm_scope_of_thread = scope->previous;
    (void)SDL_AddAtomicInt(&btbh_gpu_prewarm_scopes, -1);
    scope->active = false;
    const BTBHGPUPrewarmCount *count = &scope->count;
    if (scope->previous != NULL) {
        BTBHGPUPrewarmCount *outer = &scope->previous->count;
        outer->shaders += count->shaders;
        outer->graphics_pipelines += count->graphics_pipelines;
        outer->compute_pipelines += count->compute_pipelines;
        outer->samplers += count->samplers;
        outer->textures += count->textures;
        outer->buffers += count->buffers;
        outer->transfer_buffers += count->transfer_buffers;
    }
    if (scope->listing && scope->previous == NULL) {
        SDL_LockSpinlock(&btbh_gpu_lazy_lock);
        btbh_gpu_prewarm_listing_scopes -= 1u;
        if (btbh_gpu_prewarm_listing_scopes == 0u && SDL_GetAtomicPointer(&btbh_gpu_lazy_window) == NULL) {
            /* (The listed pipelines' shader names, as a lazy creation scope's end forgets them: once no prewarm lists
               and no present records, so another thread's listing keeps its names.) */
            SDL_zeroa(btbh_gpu_lazy_shader_names);
            btbh_gpu_lazy_shader_name_next = 0u;
        }
        SDL_UnlockSpinlock(&btbh_gpu_lazy_lock);
    }
    const uint32_t made = count->graphics_pipelines + count->compute_pipelines + count->samplers + count->textures +
        count->buffers;
    if (scope->previous == NULL && scope->window != NULL && scope->window->device != NULL) {
        /* (Round 10, diagnostic: BTBH_GPU_DIAG_PIPELINE_CACHE's save after a prewarm.) */
        btbh_gpu_pipeline_cache_prewarm_end(
            scope->window->device->gpu,
            count->graphics_pipelines + count->compute_pipelines
        );
    }
    if (scope->listing) {
        SDL_Log(
            "BTBH_GPU_PREWARM call=%s made=%u graphics_pipelines=%u compute_pipelines=%u samplers=%u textures=%u "
            "buffers=%u shaders=%u transfer_buffers=%u ms=%.3f",
            call != NULL ? call : "?",
            (unsigned)made,
            (unsigned)count->graphics_pipelines,
            (unsigned)count->compute_pipelines,
            (unsigned)count->samplers,
            (unsigned)count->textures,
            (unsigned)count->buffers,
            (unsigned)count->shaders,
            (unsigned)count->transfer_buffers,
            (double)(SDL_GetTicksNS() - scope->started_ticks) / 1000000.0
        );
    }
    return made;
}

SDL_GPUTexture *btbh_gpu_create_texture_at(
    SDL_GPUDevice *device,
    const SDL_GPUTextureCreateInfo *info,
    const char *function
) {
    const uint64_t started_ticks = btbh_gpu_lazy_creation_clock();
    SDL_GPUTexture *texture = (SDL_CreateGPUTexture)(device, info);
    if (texture != NULL) {
        btbh_gpu_prewarm_count_kind(BTBH_GPU_LAZY_CREATION_TEXTURE);
    }
    if (started_ticks == 0u || texture == NULL) {
        return texture;
    }
    uint8_t call = 0u;
    BTBHGPUWindow *window = btbh_gpu_lazy_recording(&call);
    if (window != NULL) {
        const uint64_t nanoseconds = SDL_GetTicksNS() - started_ticks;
        static const char *const types[] = { "2d", "2d_array", "3d", "cube", "cube_array" };
        char scratch[16];
        char name[BTBH_GPU_LAZY_CREATION_NAME_CAPACITY];
        (void)snprintf(
            name,
            sizeof(name),
            "%ux%ux%u %s %s levels=%u%s%s%s%s%s (%s)",
            (unsigned)info->width,
            (unsigned)info->height,
            (unsigned)info->layer_count_or_depth,
            (uint32_t)info->type < 5u ? types[info->type] : "?",
            btbh_gpu_lazy_format(info->format, scratch, sizeof(scratch)),
            (unsigned)info->num_levels,
            (info->usage & SDL_GPU_TEXTUREUSAGE_SAMPLER) != 0u ? " sampled" : "",
            (info->usage & SDL_GPU_TEXTUREUSAGE_COLOR_TARGET) != 0u ? " color_target" : "",
            (info->usage & SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET) != 0u ? " depth_target" : "",
            (info->usage & (SDL_GPU_TEXTUREUSAGE_GRAPHICS_STORAGE_READ |
                            SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_READ)) != 0u
                ? " storage_read"
                : "",
            (info->usage & (SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE |
                            SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_SIMULTANEOUS_READ_WRITE)) != 0u
                ? " storage_write"
                : "",
            btbh_gpu_lazy_function(function)
        );
        btbh_gpu_lazy_record(window, call, BTBH_GPU_LAZY_CREATION_TEXTURE, nanoseconds, name);
    }
    return texture;
}

SDL_GPUSampler *btbh_gpu_create_sampler_at(
    SDL_GPUDevice *device,
    const SDL_GPUSamplerCreateInfo *info,
    const char *function
) {
    const uint64_t started_ticks = btbh_gpu_lazy_creation_clock();
    SDL_GPUSampler *sampler = (SDL_CreateGPUSampler)(device, info);
    if (sampler != NULL) {
        btbh_gpu_prewarm_count_kind(BTBH_GPU_LAZY_CREATION_SAMPLER);
    }
    if (started_ticks == 0u || sampler == NULL) {
        return sampler;
    }
    uint8_t call = 0u;
    BTBHGPUWindow *window = btbh_gpu_lazy_recording(&call);
    if (window != NULL) {
        const uint64_t nanoseconds = SDL_GetTicksNS() - started_ticks;
        static const char *const filters[] = { "nearest", "linear" };
        static const char *const addresses[] = { "repeat", "mirror", "clamp" };
        char name[BTBH_GPU_LAZY_CREATION_NAME_CAPACITY];
        (void)snprintf(
            name,
            sizeof(name),
            "min=%s mag=%s mip=%s address=%s%s%s (%s)",
            (uint32_t)info->min_filter < 2u ? filters[info->min_filter] : "?",
            (uint32_t)info->mag_filter < 2u ? filters[info->mag_filter] : "?",
            (uint32_t)info->mipmap_mode < 2u ? filters[info->mipmap_mode] : "?",
            (uint32_t)info->address_mode_u < 3u ? addresses[info->address_mode_u] : "?",
            info->enable_anisotropy ? " anisotropic" : "",
            info->enable_compare ? " compare" : "",
            btbh_gpu_lazy_function(function)
        );
        btbh_gpu_lazy_record(window, call, BTBH_GPU_LAZY_CREATION_SAMPLER, nanoseconds, name);
    }
    return sampler;
}

SDL_GPUBuffer *btbh_gpu_create_buffer_at(
    SDL_GPUDevice *device,
    const SDL_GPUBufferCreateInfo *info,
    const char *function
) {
    const uint64_t started_ticks = btbh_gpu_lazy_creation_clock();
    SDL_GPUBuffer *buffer = (SDL_CreateGPUBuffer)(device, info);
    if (buffer != NULL) {
        btbh_gpu_prewarm_count_kind(BTBH_GPU_LAZY_CREATION_BUFFER);
    }
    if (started_ticks == 0u || buffer == NULL) {
        return buffer;
    }
    uint8_t call = 0u;
    BTBHGPUWindow *window = btbh_gpu_lazy_recording(&call);
    if (window != NULL) {
        const uint64_t nanoseconds = SDL_GetTicksNS() - started_ticks;
        char name[BTBH_GPU_LAZY_CREATION_NAME_CAPACITY];
        (void)snprintf(
            name,
            sizeof(name),
            "%u bytes%s%s%s%s (%s)",
            (unsigned)info->size,
            (info->usage & SDL_GPU_BUFFERUSAGE_VERTEX) != 0u ? " vertex" : "",
            (info->usage & SDL_GPU_BUFFERUSAGE_INDEX) != 0u ? " index" : "",
            (info->usage & (SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ | SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ)) != 0u
                ? " storage_read"
                : "",
            (info->usage & SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE) != 0u ? " storage_write" : "",
            btbh_gpu_lazy_function(function)
        );
        btbh_gpu_lazy_record(window, call, BTBH_GPU_LAZY_CREATION_BUFFER, nanoseconds, name);
    }
    return buffer;
}

SDL_GPUTransferBuffer *btbh_gpu_create_transfer_buffer_at(
    SDL_GPUDevice *device,
    const SDL_GPUTransferBufferCreateInfo *info,
    const char *function
) {
    const uint64_t started_ticks = btbh_gpu_lazy_creation_clock();
    SDL_GPUTransferBuffer *buffer = (SDL_CreateGPUTransferBuffer)(device, info);
    if (buffer != NULL) {
        btbh_gpu_prewarm_count_kind(BTBH_GPU_LAZY_CREATION_TRANSFER_BUFFER);
    }
    if (started_ticks == 0u || buffer == NULL) {
        return buffer;
    }
    uint8_t call = 0u;
    BTBHGPUWindow *window = btbh_gpu_lazy_recording(&call);
    if (window != NULL) {
        const uint64_t nanoseconds = SDL_GetTicksNS() - started_ticks;
        char name[BTBH_GPU_LAZY_CREATION_NAME_CAPACITY];
        (void)snprintf(
            name,
            sizeof(name),
            "%u bytes %s (%s)",
            (unsigned)info->size,
            info->usage == SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD ? "download" : "upload",
            btbh_gpu_lazy_function(function)
        );
        btbh_gpu_lazy_record(window, call, BTBH_GPU_LAZY_CREATION_TRANSFER_BUFFER, nanoseconds, name);
    }
    return buffer;
}

void btbh_gpu_lazy_creation_call_timed(BTBHGPULazyTimedCall timed_call, uint64_t started_ticks) {
    if (started_ticks == 0u || (uint32_t)timed_call >= (uint32_t)BTBH_GPU_LAZY_CALL_COUNT) {
        return;
    }
    const uint64_t nanoseconds = SDL_GetTicksNS() - started_ticks;
    uint8_t call = 0u;
    BTBHGPUWindow *window = btbh_gpu_lazy_recording(&call);
    /* (A prewarm's listing names creations only: its slow calls aren't kept or printed.) */
    if (window == NULL || call == BTBH_GPU_LAZY_CALL_PREWARM_LIST) {
        return;
    }
    static const char *const names[BTBH_GPU_LAZY_CALL_COUNT] = {
        "SDL_AcquireGPUCommandBuffer (scene)",
        "SDL_MapGPUTransferBuffer (scene upload)",
        "SDL_SubmitGPUCommandBuffer (render to target)",
        "SDL_AcquireGPUCommandBuffer (canvas)",
        "SDL_WaitAndAcquireGPUSwapchainTexture",
        "SDL_MapGPUTransferBuffer (canvas upload)",
        "SDL_SubmitGPUCommandBuffer (frame)",
        "SDL_SetGPUSwapchainParameters (HDR switch)",
        "SDL_ReleaseWindowFromGPUDevice and SDL_ClaimWindowForGPUDevice (lost surface made again)",
    };
    double *usual = &window->lazy_creation->usual_call_milliseconds[timed_call];
    const double usual_before = *usual;
    const double milliseconds = (double)nanoseconds / 1000000.0;
    /* The usual time follows the calls slowly: a stall stands out, a steady wait (vsync's) doesn't. */
    *usual = usual_before <= 0.0 ? milliseconds : usual_before + 0.1 * (milliseconds - usual_before);
    if (btbh_gpu_lazy_call_threshold_nanoseconds != 0u &&
        (double)nanoseconds < usual_before * 1000000.0 + (double)btbh_gpu_lazy_call_threshold_nanoseconds) {
        return;
    }
    char name[BTBH_GPU_LAZY_CREATION_NAME_CAPACITY];
    (void)snprintf(name, sizeof(name), "%s, usually %.3f ms", names[timed_call], usual_before);
    btbh_gpu_lazy_record(window, call, BTBH_GPU_LAZY_CREATION_SLOW_CALL, nanoseconds, name);
}

/* ---- Upload staging (since 0.11.0, btbh_gpu_device_set_upload_staging_budget) ---- */

/* The pool's transfer buffers ("chunks"): uploads take consecutive ranges of the open chunk; a chunk starts again from
   0 once no range is lent out and the GPU has finished every upload that read it. The uploads' fences are kept in
   submission order and released only once signalled: SDL hands a released fence to the next submission, which must
   not happen while the GPU may still signal it. One queue runs everything, so a signalled fence means every earlier
   submission has finished too. */
#define BTBH_GPU_STAGING_CHUNKS 16u
#define BTBH_GPU_STAGING_CHUNK_BYTES (4u * 1024u * 1024u)
/* A range's start (D3D12 places texture data at multiples of 512). */
#define BTBH_GPU_STAGING_ALIGNMENT 512u

typedef struct BTBHGPUStagingChunk {
    SDL_GPUTransferBuffer *transfer;  /* NULL: an empty slot */
    uint32_t size;
    uint32_t cursor;
    uint32_t lent;                    /* ranges acquired and not yet submitted or abandoned */
    uint64_t last_serial;             /* the last submission that read it (0: none) */
} BTBHGPUStagingChunk;

typedef struct BTBHGPUStagingFence {
    SDL_GPUFence *fence;
    uint64_t serial;
} BTBHGPUStagingFence;

/* One pool, for the device that set a budget (the renderer runs one). */
static SDL_SpinLock btbh_gpu_staging_lock;
static SDL_GPUDevice *btbh_gpu_staging_device;
static uint32_t btbh_gpu_staging_budget;
static uint32_t btbh_gpu_staging_pooled_bytes;
static uint32_t btbh_gpu_staging_open = BTBH_GPU_STAGING_CHUNKS;
static BTBHGPUStagingChunk btbh_gpu_staging_chunks[BTBH_GPU_STAGING_CHUNKS];
/* The submissions' fences not yet seen signalled, oldest first; the serials of the last submission and of the last
   one known finished. */
static BTBHGPUStagingFence *btbh_gpu_staging_fences;
static uint32_t btbh_gpu_staging_fence_count;
static uint32_t btbh_gpu_staging_fence_capacity;
static uint64_t btbh_gpu_staging_submitted_serial;
static uint64_t btbh_gpu_staging_finished_serial;

static SDL_GPUTransferBuffer *btbh_gpu_staging_create(SDL_GPUDevice *device, uint32_t size) {
    SDL_GPUTransferBufferCreateInfo info;
    SDL_zero(info);
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    info.size = size;
    return SDL_CreateGPUTransferBuffer(device, &info);
}

/* Releases the fences that have signalled, oldest first. (Lock held.) */
static void btbh_gpu_staging_poll(void) {
    uint32_t finished = 0u;
    while (finished < btbh_gpu_staging_fence_count &&
           SDL_QueryGPUFence(btbh_gpu_staging_device, btbh_gpu_staging_fences[finished].fence)) {
        SDL_ReleaseGPUFence(btbh_gpu_staging_device, btbh_gpu_staging_fences[finished].fence);
        btbh_gpu_staging_finished_serial = btbh_gpu_staging_fences[finished].serial;
        finished += 1u;
    }
    if (finished > 0u) {
        btbh_gpu_staging_fence_count -= finished;
        SDL_memmove(
            btbh_gpu_staging_fences,
            btbh_gpu_staging_fences + finished,
            btbh_gpu_staging_fence_count * sizeof(*btbh_gpu_staging_fences)
        );
    }
}

/* Whether chunk `index` can start again from 0: nothing lent, every upload that read it finished. (Lock held,
   polled.) */
static bool btbh_gpu_staging_idle(uint32_t index) {
    const BTBHGPUStagingChunk *chunk = &btbh_gpu_staging_chunks[index];
    return chunk->transfer != NULL && chunk->lent == 0u && chunk->last_serial <= btbh_gpu_staging_finished_serial;
}

/* Drops chunk `index` from the pool: SDL frees its buffer once the GPU is done with it. (Lock held.) */
static void btbh_gpu_staging_drop(uint32_t index) {
    BTBHGPUStagingChunk *chunk = &btbh_gpu_staging_chunks[index];
    SDL_ReleaseGPUTransferBuffer(btbh_gpu_staging_device, chunk->transfer);
    btbh_gpu_staging_pooled_bytes -= chunk->size;
    SDL_zerop(chunk);
    if (btbh_gpu_staging_open == index) {
        btbh_gpu_staging_open = BTBH_GPU_STAGING_CHUNKS;
    }
}

/* Drops chunks nothing is lent from, largest first, until the pool holds at most `target` bytes. (Lock held.) */
static void btbh_gpu_staging_trim(uint32_t target) {
    while (btbh_gpu_staging_pooled_bytes > target) {
        uint32_t largest = BTBH_GPU_STAGING_CHUNKS;
        for (uint32_t index = 0u; index < BTBH_GPU_STAGING_CHUNKS; ++index) {
            const BTBHGPUStagingChunk *chunk = &btbh_gpu_staging_chunks[index];
            if (chunk->transfer != NULL && chunk->lent == 0u &&
                (largest == BTBH_GPU_STAGING_CHUNKS || chunk->size > btbh_gpu_staging_chunks[largest].size)) {
                largest = index;
            }
        }
        if (largest == BTBH_GPU_STAGING_CHUNKS) {
            return;
        }
        btbh_gpu_staging_drop(largest);
    }
}

/* The budget a device starts with (since 0.13.0): BTBH_GPU_DEFAULT_UPLOAD_STAGING_BUDGET on Vulkan, none on Metal, or
   BTBH_GPU_UPLOAD_STAGING_BUDGET's bytes when the variable is set (0: none). Only while no device has the pool. */
static void btbh_gpu_staging_start(const BTBHGPUDevice *device, BTBHGPUBackendRequest backend) {
    uint32_t budget = backend == BTBH_GPU_BACKEND_VULKAN ? (uint32_t)BTBH_GPU_DEFAULT_UPLOAD_STAGING_BUDGET : 0u;
    const char *value = SDL_getenv("BTBH_GPU_UPLOAD_STAGING_BUDGET");
    if (value != NULL && value[0] != '\0') {
        const unsigned long long parsed = SDL_strtoull(value, NULL, 10);
        budget = parsed > UINT32_MAX ? UINT32_MAX : (uint32_t)parsed;
    }
    if (device == NULL || device->gpu == NULL || budget == 0u) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_staging_lock);
    if (btbh_gpu_staging_device == NULL) {
        btbh_gpu_staging_device = device->gpu;
        btbh_gpu_staging_budget = budget;
    }
    SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
}

BTBHGPUResult btbh_gpu_device_set_upload_staging_budget(
    BTBHGPUDevice *device,
    uint32_t bytes
) {
    if (device == NULL || device->gpu == NULL || device->shutdown) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    SDL_LockSpinlock(&btbh_gpu_staging_lock);
    if (btbh_gpu_staging_device != NULL && btbh_gpu_staging_device != device->gpu) {
        /* Another device has the pool. */
        SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    btbh_gpu_staging_device = device->gpu;
    btbh_gpu_staging_budget = bytes;
    btbh_gpu_staging_trim(bytes);
    SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
    return BTBH_GPU_OK;
}

void btbh_gpu_staging_release_device(SDL_GPUDevice *device) {
    SDL_LockSpinlock(&btbh_gpu_staging_lock);
    const bool pooled = device != NULL && btbh_gpu_staging_device == device;
    SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
    if (!pooled) {
        return;
    }
    /* (The device goes: what it still runs finishes first, so that every fence is released signalled.) */
    (void)SDL_WaitForGPUIdle(device);
    SDL_LockSpinlock(&btbh_gpu_staging_lock);
    for (uint32_t index = 0u; index < BTBH_GPU_STAGING_CHUNKS; ++index) {
        if (btbh_gpu_staging_chunks[index].transfer != NULL) {
            btbh_gpu_staging_drop(index);
        }
    }
    for (uint32_t index = 0u; index < btbh_gpu_staging_fence_count; ++index) {
        SDL_ReleaseGPUFence(device, btbh_gpu_staging_fences[index].fence);
    }
    SDL_free(btbh_gpu_staging_fences);
    btbh_gpu_staging_fences = NULL;
    btbh_gpu_staging_fence_count = 0u;
    btbh_gpu_staging_fence_capacity = 0u;
    btbh_gpu_staging_device = NULL;
    btbh_gpu_staging_budget = 0u;
    btbh_gpu_staging_pooled_bytes = 0u;
    btbh_gpu_staging_open = BTBH_GPU_STAGING_CHUNKS;
    SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
}

/* The chunk that is `transfer` with a range lent out, or BTBH_GPU_STAGING_CHUNKS. (Lock held.) */
static uint32_t btbh_gpu_staging_lending_chunk(SDL_GPUDevice *device, const SDL_GPUTransferBuffer *transfer) {
    if (device == NULL || device != btbh_gpu_staging_device || transfer == NULL) {
        return BTBH_GPU_STAGING_CHUNKS;
    }
    for (uint32_t index = 0u; index < BTBH_GPU_STAGING_CHUNKS; ++index) {
        if (btbh_gpu_staging_chunks[index].transfer == transfer && btbh_gpu_staging_chunks[index].lent > 0u) {
            return index;
        }
    }
    return BTBH_GPU_STAGING_CHUNKS;
}

/* Lends `size` bytes at the chunk's cursor. (Lock held.) */
static SDL_GPUTransferBuffer *btbh_gpu_staging_lend(uint32_t index, uint32_t size, uint32_t *offset) {
    BTBHGPUStagingChunk *chunk = &btbh_gpu_staging_chunks[index];
    *offset = chunk->cursor;
    const uint64_t next = ((uint64_t)chunk->cursor + size + BTBH_GPU_STAGING_ALIGNMENT - 1u) &
        ~(uint64_t)(BTBH_GPU_STAGING_ALIGNMENT - 1u);
    chunk->cursor = next < chunk->size ? (uint32_t)next : chunk->size;
    chunk->lent += 1u;
    btbh_gpu_staging_open = index;
    return chunk->transfer;
}

/* Drops a chunk nothing is lent from, to free a slot or room in the budget: the largest the GPU is done with (too
   small for the range, or the search would have taken it), else the largest it may still read (SDL frees its buffer
   once the GPU is done with it, so until then the pool's memory can stand over the budget, as after 0.26.0's trim of
   such a chunk); false when every chunk is lent. (Lock held, polled; 0.26.1's retry on the device's batching
   thread.) */
static bool btbh_gpu_staging_drop_unlent(void) {
    uint32_t pick = BTBH_GPU_STAGING_CHUNKS;
    bool pick_idle = false;
    for (uint32_t index = 0u; index < BTBH_GPU_STAGING_CHUNKS; ++index) {
        const BTBHGPUStagingChunk *chunk = &btbh_gpu_staging_chunks[index];
        if (chunk->transfer == NULL || chunk->lent != 0u) {
            continue;
        }
        const bool idle = btbh_gpu_staging_idle(index);
        if (pick == BTBH_GPU_STAGING_CHUNKS || (idle && !pick_idle) ||
            (idle == pick_idle && chunk->size > btbh_gpu_staging_chunks[pick].size)) {
            pick = index;
            pick_idle = idle;
        }
    }
    if (pick == BTBH_GPU_STAGING_CHUNKS) {
        return false;
    }
    btbh_gpu_staging_drop(pick);
    return true;
}

/* A range of the pool for `size` bytes, or NULL: *busy when the pool can't take it (no slot, or no room in the budget,
   among the chunks still lent or read, or idle and too small: 0.26.0 drops those only for room in the budget), else
   the new chunk couldn't be made. `make_room` (0.26.1, on the device's batching thread, its batch submitted first when
   it held chunks): chunks nothing is lent from are dropped, idle ones first, until a slot and the room are free. (Lock
   held; the device has the pool and a budget >= size.) */
static SDL_GPUTransferBuffer *btbh_gpu_staging_try_lend(
    SDL_GPUDevice *device,
    uint32_t size,
    uint32_t *offset,
    bool make_room,
    bool *busy
) {
    *busy = false;
    /* The open chunk, while the range fits after its cursor: its earlier ranges may still be read, not these bytes. */
    const uint32_t open = btbh_gpu_staging_open;
    if (open < BTBH_GPU_STAGING_CHUNKS &&
        btbh_gpu_staging_chunks[open].size - btbh_gpu_staging_chunks[open].cursor >= size) {
        return btbh_gpu_staging_lend(open, size, offset);
    }
    /* Else the smallest chunk big enough that the GPU is done with, from its start. */
    btbh_gpu_staging_poll();
    uint32_t best = BTBH_GPU_STAGING_CHUNKS;
    for (uint32_t index = 0u; index < BTBH_GPU_STAGING_CHUNKS; ++index) {
        if (btbh_gpu_staging_idle(index) && btbh_gpu_staging_chunks[index].size >= size &&
            (best == BTBH_GPU_STAGING_CHUNKS ||
             btbh_gpu_staging_chunks[index].size < btbh_gpu_staging_chunks[best].size)) {
            best = index;
        }
    }
    if (best != BTBH_GPU_STAGING_CHUNKS) {
        btbh_gpu_staging_chunks[best].cursor = 0u;
        return btbh_gpu_staging_lend(best, size, offset);
    }
    /* Else a new chunk in the budget (idle ones too small make room): the default size, or a power of two that holds
       the range. */
    uint32_t chunk_size = BTBH_GPU_STAGING_CHUNK_BYTES;
    while (chunk_size < size && chunk_size <= UINT32_MAX / 2u) {
        chunk_size *= 2u;
    }
    if (chunk_size > btbh_gpu_staging_budget) {
        chunk_size = size;
    }
    if (btbh_gpu_staging_pooled_bytes + chunk_size > btbh_gpu_staging_budget) {
        btbh_gpu_staging_trim(btbh_gpu_staging_budget - chunk_size);
    }
    uint32_t empty = BTBH_GPU_STAGING_CHUNKS;
    for (;;) {
        for (uint32_t index = 0u; index < BTBH_GPU_STAGING_CHUNKS && empty == BTBH_GPU_STAGING_CHUNKS; ++index) {
            if (btbh_gpu_staging_chunks[index].transfer == NULL) {
                empty = index;
            }
        }
        const bool room = btbh_gpu_staging_pooled_bytes + chunk_size <= btbh_gpu_staging_budget;
        if ((empty != BTBH_GPU_STAGING_CHUNKS && room) || !make_room || !btbh_gpu_staging_drop_unlent()) {
            break;
        }
    }
    if (empty == BTBH_GPU_STAGING_CHUNKS || btbh_gpu_staging_pooled_bytes + chunk_size > btbh_gpu_staging_budget) {
        *busy = true;
        return NULL;
    }
    SDL_GPUTransferBuffer *transfer = btbh_gpu_staging_create(device, chunk_size);
    if (transfer != NULL) {
        BTBHGPUStagingChunk *chunk = &btbh_gpu_staging_chunks[empty];
        SDL_zerop(chunk);
        chunk->transfer = transfer;
        chunk->size = chunk_size;
        btbh_gpu_staging_pooled_bytes += chunk_size;
        transfer = btbh_gpu_staging_lend(empty, size, offset);
    }
    return transfer;
}

static bool btbh_gpu_upload_batch_on_thread(SDL_GPUDevice *device);
static bool btbh_gpu_upload_batch_relieve_pool(SDL_GPUDevice *device);
static void btbh_gpu_upload_note_pool_fallback(SDL_GPUDevice *device);

/* btbh_gpu_staging_try_lend with make_room, if the device still has the pool and a budget for `size`. (Takes the
   lock.) */
static SDL_GPUTransferBuffer *btbh_gpu_staging_lend_making_room(
    SDL_GPUDevice *device,
    uint32_t size,
    uint32_t *offset,
    bool *busy
) {
    SDL_GPUTransferBuffer *transfer = NULL;
    *busy = true;
    SDL_LockSpinlock(&btbh_gpu_staging_lock);
    if (device == btbh_gpu_staging_device && size <= btbh_gpu_staging_budget) {
        transfer = btbh_gpu_staging_try_lend(device, size, offset, true, busy);
    }
    SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
    return transfer;
}

SDL_GPUTransferBuffer *btbh_gpu_staging_acquire(SDL_GPUDevice *device, uint32_t size, uint32_t *offset) {
    *offset = 0u;
    SDL_LockSpinlock(&btbh_gpu_staging_lock);
    if (device == NULL || device != btbh_gpu_staging_device || btbh_gpu_staging_budget == 0u || size == 0u ||
        size > btbh_gpu_staging_budget) {
        SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
        return btbh_gpu_staging_create(device, size);
    }
    bool busy = false;
    SDL_GPUTransferBuffer *transfer = btbh_gpu_staging_try_lend(device, size, offset, false, &busy);
    SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
    if (transfer != NULL || !busy) {
        return transfer;
    }
    /* The pool is busy. Since 0.26.1, on the thread that batches the device's uploads, whether or not a batch is open:
       the pool is tried again, making room from chunks nothing is lent from (those the open batch holds are lent);
       when that isn't enough and the open batch holds chunks of the pool, it is submitted (they are then lent to
       nothing) and the pool tried once more. So no upload of that thread, a streaming update's included, takes a
       buffer of its own while a chunk could be freed. (Batching off, or another thread: 0.26.0's way.) */
    if (btbh_gpu_upload_batch_on_thread(device)) {
        transfer = btbh_gpu_staging_lend_making_room(device, size, offset, &busy);
        if (transfer != NULL || !busy) {
            return transfer;
        }
        if (btbh_gpu_upload_batch_relieve_pool(device)) {
            transfer = btbh_gpu_staging_lend_making_room(device, size, offset, &busy);
            if (transfer != NULL || !busy) {
                return transfer;
            }
        }
    }
    /* Still busy: an upload buffer of its own, as without a budget. */
    btbh_gpu_upload_note_pool_fallback(device);
    *offset = 0u;
    return btbh_gpu_staging_create(device, size);
}

SDL_GPUTransferBuffer *btbh_gpu_staging_acquire_into(
    SDL_GPUDevice *device,
    SDL_GPUCommandBuffer *into,
    uint32_t size,
    uint32_t *offset
) {
    if (into == NULL) {
        return btbh_gpu_staging_acquire(device, size, offset);
    }
    /* Recorded into a command buffer someone else submits (a frame waiting for the canvas): the pool would never see
       that submission's fence, so the upload has a buffer of its own, released once recorded (SDL frees it once the
       frame has run). */
    *offset = 0u;
    return btbh_gpu_staging_create(device, size);
}

bool btbh_gpu_staging_submit_into(
    SDL_GPUDevice *device,
    SDL_GPUCommandBuffer *command,
    SDL_GPUCommandBuffer *into,
    SDL_GPUTransferBuffer *const *transfers,
    uint32_t transfer_count
) {
    if (into != NULL) {
        for (uint32_t index = 0u; index < transfer_count; ++index) {
            if (transfers[index] != NULL) {
                SDL_ReleaseGPUTransferBuffer(device, transfers[index]);
            }
        }
        return true;
    }
    /* Which of the transfer buffers (at most 4) are pooled ranges: a chunk once for each range it lent. */
    uint32_t chunks[4];
    uint32_t pooled = 0u;
    transfer_count = SDL_min(transfer_count, (uint32_t)SDL_arraysize(chunks));
    SDL_LockSpinlock(&btbh_gpu_staging_lock);
    for (uint32_t index = 0u; index < transfer_count; ++index) {
        chunks[index] = btbh_gpu_staging_lending_chunk(device, transfers[index]);
        pooled += chunks[index] != BTBH_GPU_STAGING_CHUNKS ? 1u : 0u;
    }
    SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
    if (pooled == 0u) {
        const bool submitted = SDL_SubmitGPUCommandBuffer(command);
        for (uint32_t index = 0u; index < transfer_count; ++index) {
            if (transfers[index] != NULL) {
                SDL_ReleaseGPUTransferBuffer(device, transfers[index]);
            }
        }
        return submitted;
    }
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    for (uint32_t index = 0u; index < transfer_count; ++index) {
        if (transfers[index] != NULL && chunks[index] == BTBH_GPU_STAGING_CHUNKS) {
            SDL_ReleaseGPUTransferBuffer(device, transfers[index]);
        }
    }
    SDL_LockSpinlock(&btbh_gpu_staging_lock);
    for (uint32_t index = 0u; index < transfer_count; ++index) {
        if (chunks[index] != BTBH_GPU_STAGING_CHUNKS) {
            btbh_gpu_staging_chunks[chunks[index]].lent -= 1u;
        }
    }
    if (fence == NULL) {
        /* (A failed submit: its chunks aren't trusted again.) */
        for (uint32_t index = 0u; index < transfer_count; ++index) {
            const uint32_t chunk_index = chunks[index];
            if (chunk_index == BTBH_GPU_STAGING_CHUNKS || btbh_gpu_staging_chunks[chunk_index].transfer == NULL) {
                continue;
            }
            BTBHGPUStagingChunk *chunk = &btbh_gpu_staging_chunks[chunk_index];
            if (chunk->lent == 0u) {
                btbh_gpu_staging_drop(chunk_index);
            } else {
                chunk->cursor = chunk->size;
                chunk->last_serial = UINT64_MAX;
            }
        }
        SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
        return false;
    }
    if (btbh_gpu_staging_fence_count == btbh_gpu_staging_fence_capacity) {
        const uint32_t capacity = btbh_gpu_staging_fence_capacity == 0u ? 64u : btbh_gpu_staging_fence_capacity * 2u;
        BTBHGPUStagingFence *fences =
            SDL_realloc(btbh_gpu_staging_fences, capacity * sizeof(*btbh_gpu_staging_fences));
        if (fences == NULL) {
            /* (Out of memory: this upload is waited for instead.) */
            SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
            (void)SDL_WaitForGPUFences(device, true, &fence, 1u);
            SDL_ReleaseGPUFence(device, fence);
            return true;
        }
        btbh_gpu_staging_fences = fences;
        btbh_gpu_staging_fence_capacity = capacity;
    }
    btbh_gpu_staging_submitted_serial += 1u;
    btbh_gpu_staging_fences[btbh_gpu_staging_fence_count].fence = fence;
    btbh_gpu_staging_fences[btbh_gpu_staging_fence_count].serial = btbh_gpu_staging_submitted_serial;
    btbh_gpu_staging_fence_count += 1u;
    for (uint32_t index = 0u; index < transfer_count; ++index) {
        /* (Since 0.26.1 a chunk a failed submit left untrusted, last_serial UINT64_MAX, stays so: nothing is lent from
           it again (no room after its cursor, never idle), and it goes when a trim or the batching thread's retry drops
           it, once nothing is lent from it.) */
        if (chunks[index] != BTBH_GPU_STAGING_CHUNKS &&
            btbh_gpu_staging_chunks[chunks[index]].last_serial != UINT64_MAX) {
            btbh_gpu_staging_chunks[chunks[index]].last_serial = btbh_gpu_staging_submitted_serial;
        }
    }
    btbh_gpu_staging_poll();
    /* (A budget lowered meanwhile.) */
    btbh_gpu_staging_trim(btbh_gpu_staging_budget);
    SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
    return true;
}

bool btbh_gpu_staging_submit(
    SDL_GPUDevice *device,
    SDL_GPUCommandBuffer *command,
    SDL_GPUTransferBuffer *transfer
) {
    return btbh_gpu_staging_submit_into(device, command, NULL, &transfer, 1u);
}

void btbh_gpu_staging_abandon(SDL_GPUDevice *device, SDL_GPUTransferBuffer *transfer) {
    if (transfer == NULL) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_staging_lock);
    const uint32_t index = btbh_gpu_staging_lending_chunk(device, transfer);
    if (index != BTBH_GPU_STAGING_CHUNKS) {
        /* (Its range stays used until the chunk starts again.) */
        btbh_gpu_staging_chunks[index].lent -= 1u;
        btbh_gpu_staging_trim(btbh_gpu_staging_budget);
    }
    SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
    if (index == BTBH_GPU_STAGING_CHUNKS) {
        SDL_ReleaseGPUTransferBuffer(device, transfer);
    }
}

/* ---- Submissions since the last presented frame (since 0.13.0) ---- */

static SDL_AtomicInt btbh_gpu_unpresented_submits;
/* Every submit the core made (since 0.26.1, BTBHGPUUploadStats.submits). */
static SDL_AtomicInt btbh_gpu_all_submits;

/* The counted submits without the upload batch's flush (the batch's own submit). */
static bool btbh_gpu_submit_counted_unbatched(SDL_GPUCommandBuffer *command) {
    (void)SDL_AddAtomicInt(&btbh_gpu_unpresented_submits, 1);
    (void)SDL_AddAtomicInt(&btbh_gpu_all_submits, 1);
    return (SDL_SubmitGPUCommandBuffer)(command);
}

static SDL_GPUFence *btbh_gpu_submit_counted_and_acquire_fence_unbatched(SDL_GPUCommandBuffer *command) {
    (void)SDL_AddAtomicInt(&btbh_gpu_unpresented_submits, 1);
    (void)SDL_AddAtomicInt(&btbh_gpu_all_submits, 1);
    return (SDL_SubmitGPUCommandBufferAndAcquireFence)(command);
}

/* ---- Upload batching (since 0.26.1, btbh_gpu_internal.h) ---- */

/* The devices that can batch at once (the renderer runs one); a device past them doesn't batch. */
#define BTBH_GPU_UPLOAD_BATCH_DEVICES 4u

typedef struct BTBHGPUUploadBatch {
    SDL_GPUDevice *device;          /* NULL: a free slot */
    SDL_ThreadID home;              /* the thread that made the device: the only one that batches */
    bool enabled;                   /* BTBH_GPU_UPLOAD_BATCH isn't "0" (read when the device was made) */
    /* The rest is touched only on the home thread (and at the device's shutdown). */
    SDL_GPUCommandBuffer *command;  /* the open batch (NULL: none) */
    SDL_GPUCopyPass *copy;          /* its copy pass, while one is open */
    uint32_t uploads;               /* the uploads recorded */
    uint32_t copies;                /* their copy ranges (a custom mesh's 2) */
    uint64_t pool_bytes;            /* the pool's bytes lent to them, each upload's rounded to the pool's alignment */
    uint64_t own_bytes;             /* their upload buffers of their own, rounded the same way */
    uint32_t chunk_ranges[BTBH_GPU_STAGING_CHUNKS]; /* the pool's ranges in it, by chunk (each still lent) */
    bool failed;                    /* a batch's submit failed: the next batched upload fails with `failure` */
    bool test_fail_next;            /* btbh_gpu_upload_batch_test_fail_next_submit */
    char failure[256];
} BTBHGPUUploadBatch;

/* The slots' device, home and enabled, and the counts. */
static SDL_SpinLock btbh_gpu_upload_lock;
static BTBHGPUUploadBatch btbh_gpu_upload_batches[BTBH_GPU_UPLOAD_BATCH_DEVICES];
/* Batches open on any device: at 0 the wrappers return at once (one atomic load). */
static SDL_AtomicInt btbh_gpu_upload_batches_open;
static BTBHGPUUploadStats btbh_gpu_upload_totals;
/* The totals when the last BTBH_GPU_UPLOADS line was printed. */
static BTBHGPUUploadStats btbh_gpu_upload_printed;
static int btbh_gpu_upload_log_environment = -1;

static bool btbh_gpu_upload_log_enabled(void) {
    if (btbh_gpu_upload_log_environment < 0) {
        const char *value = SDL_getenv("BTBH_GPU_LOG_UPLOADS");
        btbh_gpu_upload_log_environment = value != NULL && SDL_strcmp(value, "1") == 0 ? 1 : 0;
    }
    return btbh_gpu_upload_log_environment == 1;
}

static const char *btbh_gpu_upload_flush_name(BTBHGPUUploadFlush reason) {
    static const char *const names[BTBH_GPU_UPLOAD_FLUSH_REASON_COUNT] = {
        "count", "bytes", "acquire", "submit", "readback", "frame", "wait", "release", "pool",
    };
    return (uint32_t)reason < (uint32_t)BTBH_GPU_UPLOAD_FLUSH_REASON_COUNT ? names[reason] : "?";
}

static uint32_t btbh_gpu_upload_round(uint32_t bytes) {
    const uint64_t rounded = ((uint64_t)bytes + BTBH_GPU_STAGING_ALIGNMENT - 1u) &
        ~(uint64_t)(BTBH_GPU_STAGING_ALIGNMENT - 1u);
    return rounded > UINT32_MAX ? UINT32_MAX : (uint32_t)rounded;
}

/* What a batch holds against its caps (since the 0.26.1 reviews): of the pool, the bytes lent to its uploads and the
   slots whose chunks hold its ranges (each chunk pinned until the batch is submitted and its fence has signalled); and
   its uploads' buffers of their own, by bytes. The caps: half the budget's bytes lent, or half the pool's 16 slots
   (so the other half serves the uploads meanwhile: the first review's finding, a batch pinning every slot through its
   chunks' unused tails), and half the budget of buffers of their own (BTBH_GPU_DEFAULT_UPLOAD_STAGING_BUDGET's bytes
   without a pool). Not the chunks' capacity: one chunk of half the budget or more (made for an upload over a quarter of
   it, a 4096 x 4096 texture's at 128 MiB) would then count as full from the first range, and every batch that took a
   small range from it would be submitted alone (the second review's finding: 2,000 arena copies, 2,000 submits). */
typedef struct BTBHGPUUploadBatchHold {
    uint64_t lent_bytes;
    uint32_t chunks;
    uint64_t own_bytes;
    uint64_t pool_cap;
    uint64_t own_cap;
} BTBHGPUUploadBatchHold;

/* `batch`'s hold, with an upload's transfer buffers `extra` (lent to it, `extra_bytes` staged) about to join. */
static BTBHGPUUploadBatchHold btbh_gpu_upload_batch_hold(
    const BTBHGPUUploadBatch *batch,
    SDL_GPUTransferBuffer *const *extra,
    uint32_t extra_count,
    uint32_t extra_bytes
) {
    BTBHGPUUploadBatchHold hold;
    SDL_zero(hold);
    bool counted[BTBH_GPU_STAGING_CHUNKS];
    SDL_zeroa(counted);
    bool extra_own = false;
    bool extra_pooled = false;
    SDL_LockSpinlock(&btbh_gpu_staging_lock);
    const uint32_t budget = batch->device == btbh_gpu_staging_device ? btbh_gpu_staging_budget : 0u;
    for (uint32_t index = 0u; index < BTBH_GPU_STAGING_CHUNKS; ++index) {
        if (batch->chunk_ranges[index] > 0u && btbh_gpu_staging_chunks[index].transfer != NULL) {
            counted[index] = true;
            hold.chunks += 1u;
        }
    }
    for (uint32_t index = 0u; index < extra_count; ++index) {
        if (extra[index] == NULL) {
            continue;
        }
        const uint32_t chunk = btbh_gpu_staging_lending_chunk(batch->device, extra[index]);
        if (chunk == BTBH_GPU_STAGING_CHUNKS) {
            extra_own = true;
        } else {
            extra_pooled = true;
            if (!counted[chunk]) {
                counted[chunk] = true;
                hold.chunks += 1u;
            }
        }
    }
    SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
    /* (An upload with ranges of both kinds, a custom mesh's, counts its bytes in both: never less than it holds.) */
    hold.lent_bytes = batch->pool_bytes + (extra_pooled ? btbh_gpu_upload_round(extra_bytes) : 0u);
    hold.own_bytes = batch->own_bytes + (extra_own ? btbh_gpu_upload_round(extra_bytes) : 0u);
    hold.pool_cap = SDL_max(budget / 2u, BTBH_GPU_STAGING_ALIGNMENT);
    hold.own_cap = budget > 0u ? hold.pool_cap : (uint64_t)BTBH_GPU_DEFAULT_UPLOAD_STAGING_BUDGET;
    return hold;
}

/* Whether `hold` passes the caps (`reached`: or reaches them). */
static bool btbh_gpu_upload_batch_hold_over(const BTBHGPUUploadBatchHold *hold, bool reached) {
    const uint64_t half_slots = BTBH_GPU_STAGING_CHUNKS / 2u;
    const bool pool_over = hold->chunks > 0u &&
        (reached ? hold->lent_bytes >= hold->pool_cap || hold->chunks >= half_slots
                 : hold->lent_bytes > hold->pool_cap || hold->chunks > half_slots);
    const bool own_over = hold->own_bytes > 0u &&
        (reached ? hold->own_bytes >= hold->own_cap : hold->own_bytes > hold->own_cap);
    return pool_over || own_over;
}

/* The calling thread's batch slot for `device`, or NULL (another thread's device, batching off, no slot). */
static BTBHGPUUploadBatch *btbh_gpu_upload_batch_of_thread(SDL_GPUDevice *device) {
    if (device == NULL) {
        return NULL;
    }
    const SDL_ThreadID thread = SDL_GetCurrentThreadID();
    BTBHGPUUploadBatch *found = NULL;
    SDL_LockSpinlock(&btbh_gpu_upload_lock);
    for (uint32_t index = 0u; index < BTBH_GPU_UPLOAD_BATCH_DEVICES && found == NULL; ++index) {
        BTBHGPUUploadBatch *batch = &btbh_gpu_upload_batches[index];
        if (batch->device == device && batch->enabled && batch->home == thread) {
            found = batch;
        }
    }
    SDL_UnlockSpinlock(&btbh_gpu_upload_lock);
    return found;
}

/* btbh_gpu_staging_submit_into for a batch: submits `command` and hands back the pool's ranges it holds (`ranges`, by
   chunk); `cancel` cancels it instead, as a failed submit (the test hook). False when it failed. */
static bool btbh_gpu_staging_submit_batch(
    SDL_GPUDevice *device,
    SDL_GPUCommandBuffer *command,
    const uint32_t *ranges,
    bool cancel
) {
    bool pooled = false;
    for (uint32_t index = 0u; index < BTBH_GPU_STAGING_CHUNKS; ++index) {
        pooled = pooled || ranges[index] > 0u;
    }
    SDL_GPUFence *fence = NULL;
    bool submitted = false;
    if (cancel) {
        (void)SDL_CancelGPUCommandBuffer(command);
        SDL_SetError("%s", "The upload batch was cancelled (btbh_gpu_upload_batch_test_fail_next_submit)");
    } else if (pooled) {
        fence = btbh_gpu_submit_counted_and_acquire_fence_unbatched(command);
        submitted = fence != NULL;
    } else {
        submitted = btbh_gpu_submit_counted_unbatched(command);
    }
    if (!pooled) {
        return submitted;
    }
    SDL_LockSpinlock(&btbh_gpu_staging_lock);
    for (uint32_t index = 0u; index < BTBH_GPU_STAGING_CHUNKS; ++index) {
        /* (A chunk with ranges lent is never dropped, so it is still the one they came from.) */
        if (ranges[index] > 0u && btbh_gpu_staging_chunks[index].transfer != NULL) {
            btbh_gpu_staging_chunks[index].lent -= ranges[index];
        }
    }
    if (!submitted) {
        /* (As a failed upload's: its chunks aren't trusted again.) */
        for (uint32_t index = 0u; index < BTBH_GPU_STAGING_CHUNKS; ++index) {
            BTBHGPUStagingChunk *chunk = &btbh_gpu_staging_chunks[index];
            if (ranges[index] == 0u || chunk->transfer == NULL) {
                continue;
            }
            if (chunk->lent == 0u) {
                btbh_gpu_staging_drop(index);
            } else {
                chunk->cursor = chunk->size;
                chunk->last_serial = UINT64_MAX;
            }
        }
        SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
        return false;
    }
    if (btbh_gpu_staging_fence_count == btbh_gpu_staging_fence_capacity) {
        const uint32_t capacity = btbh_gpu_staging_fence_capacity == 0u ? 64u : btbh_gpu_staging_fence_capacity * 2u;
        BTBHGPUStagingFence *fences =
            SDL_realloc(btbh_gpu_staging_fences, capacity * sizeof(*btbh_gpu_staging_fences));
        if (fences == NULL) {
            /* (Out of memory: this batch is waited for instead; its chunks' last serials stay finished ones.) */
            SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
            (void)SDL_WaitForGPUFences(device, true, &fence, 1u);
            SDL_ReleaseGPUFence(device, fence);
            return true;
        }
        btbh_gpu_staging_fences = fences;
        btbh_gpu_staging_fence_capacity = capacity;
    }
    btbh_gpu_staging_submitted_serial += 1u;
    btbh_gpu_staging_fences[btbh_gpu_staging_fence_count].fence = fence;
    btbh_gpu_staging_fences[btbh_gpu_staging_fence_count].serial = btbh_gpu_staging_submitted_serial;
    btbh_gpu_staging_fence_count += 1u;
    for (uint32_t index = 0u; index < BTBH_GPU_STAGING_CHUNKS; ++index) {
        /* (A chunk another upload's failed submit left untrusted stays so.) */
        if (ranges[index] > 0u && btbh_gpu_staging_chunks[index].last_serial != UINT64_MAX) {
            btbh_gpu_staging_chunks[index].last_serial = btbh_gpu_staging_submitted_serial;
        }
    }
    btbh_gpu_staging_poll();
    btbh_gpu_staging_trim(btbh_gpu_staging_budget);
    SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
    return true;
}

/* Submits `batch`'s open command buffer (its copy pass ended) and hands its ranges back. (Its home thread, or the
   device's shutdown.) */
static void btbh_gpu_upload_batch_submit_inline(BTBHGPUUploadBatch *batch, BTBHGPUUploadFlush reason);

/* (Round 11: inside a timed load call, BTBH_GPU_DIAG_LOAD_TIMES counts the submit's time.) */
static void btbh_gpu_upload_batch_submit(BTBHGPUUploadBatch *batch, BTBHGPUUploadFlush reason) {
    const uint64_t since = batch->command != NULL ? btbh_gpu_load_clock() : 0u;
    btbh_gpu_upload_batch_submit_inline(batch, reason);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_BATCH_SUBMIT, since, 0u, 0u);
}

static void btbh_gpu_upload_batch_submit_inline(BTBHGPUUploadBatch *batch, BTBHGPUUploadFlush reason) {
    SDL_GPUCommandBuffer *command = batch->command;
    if (command == NULL) {
        return;
    }
    if (batch->copy != NULL) {
        SDL_EndGPUCopyPass(batch->copy);
        batch->copy = NULL;
    }
    batch->command = NULL;
    (void)SDL_AddAtomicInt(&btbh_gpu_upload_batches_open, -1);
    uint32_t ranges[BTBH_GPU_STAGING_CHUNKS];
    SDL_memcpy(ranges, batch->chunk_ranges, sizeof(ranges));
    SDL_zeroa(batch->chunk_ranges);
    const uint32_t uploads = batch->uploads;
    const uint32_t copies = batch->copies;
    batch->uploads = 0u;
    batch->copies = 0u;
    batch->pool_bytes = 0u;
    batch->own_bytes = 0u;
    const bool cancel = batch->test_fail_next;
    batch->test_fail_next = false;
    uint32_t chunks = 0u;
    for (uint32_t index = 0u; index < BTBH_GPU_STAGING_CHUNKS; ++index) {
        chunks += ranges[index] > 0u ? 1u : 0u;
    }
    const bool submitted = btbh_gpu_staging_submit_batch(batch->device, command, ranges, cancel);
    SDL_LockSpinlock(&btbh_gpu_upload_lock);
    btbh_gpu_upload_totals.batches += 1u;
    btbh_gpu_upload_totals.flushes[reason] += 1u;
    btbh_gpu_upload_totals.largest_batch = SDL_max(btbh_gpu_upload_totals.largest_batch, copies);
    btbh_gpu_upload_totals.largest_batch_chunks = SDL_max(btbh_gpu_upload_totals.largest_batch_chunks, chunks);
    if (!submitted) {
        btbh_gpu_upload_totals.failed_batches += 1u;
        btbh_gpu_upload_totals.lost_uploads += uploads;
    }
    SDL_UnlockSpinlock(&btbh_gpu_upload_lock);
    if (!submitted) {
        const char *error = SDL_GetError();
        (void)snprintf(
            batch->failure,
            sizeof(batch->failure),
            "An earlier upload batch failed to submit, its %u uploads (%u copy ranges) lost: %s",
            (unsigned)uploads,
            (unsigned)copies,
            error != NULL && error[0] != '\0' ? error : "SDL set no error"
        );
        batch->failed = true;
        /* (Every one: a failed submit is rare, a lost device's.) */
        SDL_Log("BTBH_GPU_UPLOADS: an upload batch failed to submit (%u uploads, %u copy ranges lost, at %s): %s",
            (unsigned)uploads, (unsigned)copies, btbh_gpu_upload_flush_name(reason),
            error != NULL && error[0] != '\0' ? error : "SDL set no error");
    }
}

/* btbh_gpu_staging_acquire's busy pool, when making room from the chunks nothing is lent from wasn't enough: the
   calling thread's open batch on `device` is submitted (reason "pool") if it holds chunks of the pool, so that nothing
   is lent from them; false when there was none. */
static bool btbh_gpu_upload_batch_relieve_pool(SDL_GPUDevice *device) {
    BTBHGPUUploadBatch *batch = btbh_gpu_upload_batch_of_thread(device);
    if (batch == NULL || batch->command == NULL) {
        return false;
    }
    bool holds = false;
    for (uint32_t index = 0u; index < BTBH_GPU_STAGING_CHUNKS; ++index) {
        holds = holds || batch->chunk_ranges[index] > 0u;
    }
    if (!holds) {
        return false;
    }
    btbh_gpu_upload_batch_submit(batch, BTBH_GPU_UPLOAD_FLUSH_POOL);
    return true;
}

/* Whether the calling thread batches `device`'s uploads (its home thread, batching on): btbh_gpu_staging_acquire then
   retries a busy pool. */
static bool btbh_gpu_upload_batch_on_thread(SDL_GPUDevice *device) {
    return btbh_gpu_upload_batch_of_thread(device) != NULL;
}

/* Counts an upload the busy pool gave a buffer of its own, and whether the calling thread's batch was open then. */
static void btbh_gpu_upload_note_pool_fallback(SDL_GPUDevice *device) {
    const BTBHGPUUploadBatch *batch = btbh_gpu_upload_batch_of_thread(device);
    const bool open = batch != NULL && batch->command != NULL;
    SDL_LockSpinlock(&btbh_gpu_upload_lock);
    btbh_gpu_upload_totals.pool_fallbacks += 1u;
    btbh_gpu_upload_totals.pool_fallbacks_batch_open += open ? 1u : 0u;
    SDL_UnlockSpinlock(&btbh_gpu_upload_lock);
}

/* Prints the counts since the last line, after a load (an upload of a batched kind since then, batched or not) or,
   with `force`, after any upload. (BTBH_GPU_LOG_UPLOADS=1.) */
static void btbh_gpu_upload_print(SDL_GPUDevice *device, bool force) {
    if (!btbh_gpu_upload_log_enabled()) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_upload_lock);
    BTBHGPUUploadStats delta = btbh_gpu_upload_totals;
    const BTBHGPUUploadStats *before = &btbh_gpu_upload_printed;
    uint64_t uploads = 0u;
    uint64_t own = 0u;
    for (uint32_t kind = 0u; kind < (uint32_t)BTBH_GPU_UPLOAD_KIND_COUNT; ++kind) {
        delta.uploads[kind] -= before->uploads[kind];
        delta.own_submits[kind] -= before->own_submits[kind];
        uploads += delta.uploads[kind];
        own += delta.own_submits[kind];
    }
    for (uint32_t reason = 0u; reason < (uint32_t)BTBH_GPU_UPLOAD_FLUSH_REASON_COUNT; ++reason) {
        delta.flushes[reason] -= before->flushes[reason];
    }
    delta.batches -= before->batches;
    delta.failed_batches -= before->failed_batches;
    delta.lost_uploads -= before->lost_uploads;
    delta.pool_fallbacks -= before->pool_fallbacks;
    delta.pool_fallbacks_batch_open -= before->pool_fallbacks_batch_open;
    const uint64_t loads = delta.uploads[BTBH_GPU_UPLOAD_KIND_ARENA] + delta.uploads[BTBH_GPU_UPLOAD_KIND_TEXTURE] +
        delta.uploads[BTBH_GPU_UPLOAD_KIND_CUSTOM_MESH];
    if (loads == 0u && !(force && (uploads > 0u || delta.batches > 0u))) {
        SDL_UnlockSpinlock(&btbh_gpu_upload_lock);
        return;
    }
    btbh_gpu_upload_totals.submits = (uint64_t)(uint32_t)SDL_GetAtomicInt(&btbh_gpu_all_submits);
    delta.submits = btbh_gpu_upload_totals.submits - before->submits;
    btbh_gpu_upload_printed = btbh_gpu_upload_totals;
    bool enabled = false;
    for (uint32_t index = 0u; index < BTBH_GPU_UPLOAD_BATCH_DEVICES; ++index) {
        if (btbh_gpu_upload_batches[index].device == device) {
            enabled = btbh_gpu_upload_batches[index].enabled;
        }
    }
    SDL_UnlockSpinlock(&btbh_gpu_upload_lock);
    const uint64_t *u = delta.uploads;
    const uint64_t *o = delta.own_submits;
    const uint64_t *f = delta.flushes;
    SDL_Log(
        "BTBH_GPU_UPLOADS batch=%s uploads=%llu own_submits=%llu batches=%llu submits=%llu "
        "arena=%llu/%llu textures=%llu/%llu custom_meshes=%llu/%llu instance_buffers=%llu/%llu others=%llu/%llu "
        "flushes=count:%llu,bytes:%llu,acquire:%llu,submit:%llu,readback:%llu,frame:%llu,wait:%llu,release:%llu,"
        "pool:%llu failed=%llu lost=%llu pool_fallbacks=%llu/%llu",
        enabled ? "on" : "off",
        (unsigned long long)uploads,
        (unsigned long long)own,
        (unsigned long long)delta.batches,
        (unsigned long long)delta.submits,
        (unsigned long long)u[BTBH_GPU_UPLOAD_KIND_ARENA], (unsigned long long)o[BTBH_GPU_UPLOAD_KIND_ARENA],
        (unsigned long long)u[BTBH_GPU_UPLOAD_KIND_TEXTURE], (unsigned long long)o[BTBH_GPU_UPLOAD_KIND_TEXTURE],
        (unsigned long long)u[BTBH_GPU_UPLOAD_KIND_CUSTOM_MESH], (unsigned long long)o[BTBH_GPU_UPLOAD_KIND_CUSTOM_MESH],
        (unsigned long long)u[BTBH_GPU_UPLOAD_KIND_INSTANCE_BUFFER],
        (unsigned long long)o[BTBH_GPU_UPLOAD_KIND_INSTANCE_BUFFER],
        (unsigned long long)u[BTBH_GPU_UPLOAD_KIND_OTHER], (unsigned long long)o[BTBH_GPU_UPLOAD_KIND_OTHER],
        (unsigned long long)f[BTBH_GPU_UPLOAD_FLUSH_COUNT], (unsigned long long)f[BTBH_GPU_UPLOAD_FLUSH_BYTES],
        (unsigned long long)f[BTBH_GPU_UPLOAD_FLUSH_ACQUIRE], (unsigned long long)f[BTBH_GPU_UPLOAD_FLUSH_SUBMIT],
        (unsigned long long)f[BTBH_GPU_UPLOAD_FLUSH_READBACK], (unsigned long long)f[BTBH_GPU_UPLOAD_FLUSH_FRAME],
        (unsigned long long)f[BTBH_GPU_UPLOAD_FLUSH_WAIT], (unsigned long long)f[BTBH_GPU_UPLOAD_FLUSH_RELEASE],
        (unsigned long long)f[BTBH_GPU_UPLOAD_FLUSH_POOL],
        (unsigned long long)delta.failed_batches,
        (unsigned long long)delta.lost_uploads,
        (unsigned long long)delta.pool_fallbacks,
        (unsigned long long)delta.pool_fallbacks_batch_open
    );
}

void btbh_gpu_upload_batch_start(SDL_GPUDevice *device) {
    if (device == NULL) {
        return;
    }
    const char *value = SDL_getenv("BTBH_GPU_UPLOAD_BATCH");
    const bool enabled = value == NULL || SDL_strcmp(value, "0") != 0;
    SDL_LockSpinlock(&btbh_gpu_upload_lock);
    for (uint32_t index = 0u; index < BTBH_GPU_UPLOAD_BATCH_DEVICES; ++index) {
        BTBHGPUUploadBatch *batch = &btbh_gpu_upload_batches[index];
        if (batch->device == NULL) {
            SDL_zerop(batch);
            batch->device = device;
            batch->home = SDL_GetCurrentThreadID();
            batch->enabled = enabled;
            break;
        }
    }
    SDL_UnlockSpinlock(&btbh_gpu_upload_lock);
}

void btbh_gpu_upload_batch_stop(SDL_GPUDevice *device) {
    if (device == NULL) {
        return;
    }
    BTBHGPUUploadBatch *found = NULL;
    SDL_LockSpinlock(&btbh_gpu_upload_lock);
    for (uint32_t index = 0u; index < BTBH_GPU_UPLOAD_BATCH_DEVICES && found == NULL; ++index) {
        if (btbh_gpu_upload_batches[index].device == device) {
            found = &btbh_gpu_upload_batches[index];
        }
    }
    SDL_UnlockSpinlock(&btbh_gpu_upload_lock);
    if (found == NULL) {
        return;
    }
    /* (From any thread: the device is going, so no other command buffer of its thread can still be recorded. What
       the batch copied finishes before the staging pool lets go of its chunks: its wait for the GPU.) */
    btbh_gpu_upload_batch_submit(found, BTBH_GPU_UPLOAD_FLUSH_RELEASE);
    btbh_gpu_upload_print(device, true);
    btbh_gpu_load_times_report(true);
    SDL_LockSpinlock(&btbh_gpu_upload_lock);
    SDL_zerop(found);
    SDL_UnlockSpinlock(&btbh_gpu_upload_lock);
}

BTBHGPUUploadBatchUse btbh_gpu_upload_batch_begin(
    SDL_GPUDevice *device,
    SDL_GPUTransferBuffer *const *transfers,
    uint32_t transfer_count,
    uint32_t staged_bytes,
    SDL_GPUCopyPass **copy
) {
    *copy = NULL;
    BTBHGPUUploadBatch *batch = btbh_gpu_upload_batch_of_thread(device);
    if (batch == NULL) {
        return BTBH_GPU_UPLOAD_OWN;
    }
    if (batch->command != NULL && batch->copies > 0u) {
        /* (With this upload's chunks or buffers the batch would hold more than its caps: submitted first.) */
        const BTBHGPUUploadBatchHold hold = btbh_gpu_upload_batch_hold(batch, transfers, transfer_count, staged_bytes);
        if (btbh_gpu_upload_batch_hold_over(&hold, false)) {
            btbh_gpu_upload_batch_submit(batch, BTBH_GPU_UPLOAD_FLUSH_BYTES);
        }
    }
    if (batch->failed) {
        /* (The failure is said once, by the upload after it: later ones batch again.) */
        batch->failed = false;
        SDL_SetError("%s", batch->failure);
        return BTBH_GPU_UPLOAD_BATCH_FAILED;
    }
    if (batch->command == NULL) {
        batch->command = (SDL_AcquireGPUCommandBuffer)(device);
        if (batch->command == NULL) {
            return BTBH_GPU_UPLOAD_BATCH_FAILED;
        }
        (void)SDL_AddAtomicInt(&btbh_gpu_upload_batches_open, 1);
    }
    if (batch->copy == NULL) {
        batch->copy = SDL_BeginGPUCopyPass(batch->command);
        if (batch->copy == NULL) {
            return BTBH_GPU_UPLOAD_BATCH_FAILED;
        }
    }
    *copy = batch->copy;
    return BTBH_GPU_UPLOAD_BATCHED;
}

SDL_GPUCommandBuffer *btbh_gpu_upload_batch_blit_command(SDL_GPUDevice *device) {
    BTBHGPUUploadBatch *batch = btbh_gpu_upload_batch_of_thread(device);
    if (batch == NULL || batch->command == NULL) {
        return NULL;
    }
    if (batch->copy != NULL) {
        SDL_EndGPUCopyPass(batch->copy);
        batch->copy = NULL;
    }
    return batch->command;
}

void btbh_gpu_upload_batch_add(
    SDL_GPUDevice *device,
    BTBHGPUUploadKind kind,
    SDL_GPUTransferBuffer *const *transfers,
    uint32_t transfer_count,
    uint32_t staged_bytes
) {
    BTBHGPUUploadBatch *batch = btbh_gpu_upload_batch_of_thread(device);
    bool own = false;
    bool pooled = false;
    for (uint32_t index = 0u; index < transfer_count; ++index) {
        if (transfers[index] == NULL) {
            continue;
        }
        SDL_LockSpinlock(&btbh_gpu_staging_lock);
        const uint32_t chunk = btbh_gpu_staging_lending_chunk(device, transfers[index]);
        if (chunk != BTBH_GPU_STAGING_CHUNKS && batch != NULL) {
            /* (The range stays lent until the batch is submitted, so its chunk neither starts again nor goes.) */
            batch->chunk_ranges[chunk] += 1u;
            pooled = true;
        }
        SDL_UnlockSpinlock(&btbh_gpu_staging_lock);
        if (chunk == BTBH_GPU_STAGING_CHUNKS) {
            /* (An upload buffer of its own: released now, freed by SDL once the batch has run.) */
            SDL_ReleaseGPUTransferBuffer(device, transfers[index]);
            own = true;
        }
        if (batch != NULL) {
            batch->copies += 1u;
        }
    }
    SDL_LockSpinlock(&btbh_gpu_upload_lock);
    btbh_gpu_upload_totals.uploads[kind] += 1u;
    SDL_UnlockSpinlock(&btbh_gpu_upload_lock);
    if (batch == NULL || batch->command == NULL) {
        return;
    }
    batch->uploads += 1u;
    /* (An upload with ranges of both kinds counts its bytes in both, as btbh_gpu_upload_batch_hold does.) */
    if (pooled) {
        batch->pool_bytes += btbh_gpu_upload_round(staged_bytes);
    }
    if (own) {
        batch->own_bytes += btbh_gpu_upload_round(staged_bytes);
    }
    if (batch->copies >= BTBH_GPU_UPLOAD_BATCH_COPIES) {
        btbh_gpu_upload_batch_submit(batch, BTBH_GPU_UPLOAD_FLUSH_COUNT);
        return;
    }
    const BTBHGPUUploadBatchHold hold = btbh_gpu_upload_batch_hold(batch, NULL, 0u, 0u);
    if (btbh_gpu_upload_batch_hold_over(&hold, true)) {
        btbh_gpu_upload_batch_submit(batch, BTBH_GPU_UPLOAD_FLUSH_BYTES);
    }
}

void btbh_gpu_upload_batch_flush(SDL_GPUDevice *device, BTBHGPUUploadFlush reason) {
    if (SDL_GetAtomicInt(&btbh_gpu_upload_batches_open) <= 0) {
        return;
    }
    const SDL_ThreadID thread = SDL_GetCurrentThreadID();
    for (uint32_t index = 0u; index < BTBH_GPU_UPLOAD_BATCH_DEVICES; ++index) {
        BTBHGPUUploadBatch *batch = &btbh_gpu_upload_batches[index];
        SDL_LockSpinlock(&btbh_gpu_upload_lock);
        const bool mine = batch->device != NULL && batch->home == thread && (device == NULL || batch->device == device);
        SDL_UnlockSpinlock(&btbh_gpu_upload_lock);
        /* (Another thread's batch is left alone: SDL submits a command buffer only on the thread that acquired it.) */
        if (mine && batch->command != NULL) {
            btbh_gpu_upload_batch_submit(batch, reason);
        }
    }
}

void btbh_gpu_upload_batch_frame_start(SDL_GPUDevice *device) {
    btbh_gpu_upload_batch_flush(device, BTBH_GPU_UPLOAD_FLUSH_FRAME);
    btbh_gpu_upload_print(device, false);
    /* (Round 11: BTBH_GPU_DIAG_LOAD_TIMES's sums after a load; nothing when none was timed.) */
    btbh_gpu_load_times_report(false);
}

void btbh_gpu_upload_count_own(BTBHGPUUploadKind kind) {
    SDL_LockSpinlock(&btbh_gpu_upload_lock);
    btbh_gpu_upload_totals.uploads[kind] += 1u;
    btbh_gpu_upload_totals.own_submits[kind] += 1u;
    SDL_UnlockSpinlock(&btbh_gpu_upload_lock);
}

void btbh_gpu_upload_stats(BTBHGPUUploadStats *stats) {
    if (stats == NULL) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_upload_lock);
    btbh_gpu_upload_totals.submits = (uint64_t)(uint32_t)SDL_GetAtomicInt(&btbh_gpu_all_submits);
    *stats = btbh_gpu_upload_totals;
    SDL_UnlockSpinlock(&btbh_gpu_upload_lock);
}

bool btbh_gpu_upload_batch_test_open(SDL_GPUDevice *device) {
    const BTBHGPUUploadBatch *batch = btbh_gpu_upload_batch_of_thread(device);
    return batch != NULL && batch->command != NULL;
}

void btbh_gpu_upload_batch_test_fail_next_submit(SDL_GPUDevice *device) {
    BTBHGPUUploadBatch *batch = btbh_gpu_upload_batch_of_thread(device);
    if (batch != NULL) {
        batch->test_fail_next = true;
    }
}

SDL_GPUCommandBuffer *btbh_gpu_acquire_command_buffer(SDL_GPUDevice *device) {
    btbh_gpu_upload_batch_flush(device, BTBH_GPU_UPLOAD_FLUSH_ACQUIRE);
    return (SDL_AcquireGPUCommandBuffer)(device);
}

bool btbh_gpu_wait_for_idle(SDL_GPUDevice *device) {
    btbh_gpu_upload_batch_flush(device, BTBH_GPU_UPLOAD_FLUSH_WAIT);
    return (SDL_WaitForGPUIdle)(device);
}

bool btbh_gpu_submit_counted(SDL_GPUCommandBuffer *command) {
    /* (Any device's batch on this thread: SDL doesn't say which device a command buffer is of. The batch's own submit
       comes through btbh_gpu_submit_counted_unbatched.) */
    btbh_gpu_upload_batch_flush(NULL, BTBH_GPU_UPLOAD_FLUSH_SUBMIT);
    return btbh_gpu_submit_counted_unbatched(command);
}

SDL_GPUFence *btbh_gpu_submit_counted_and_acquire_fence(SDL_GPUCommandBuffer *command) {
    btbh_gpu_upload_batch_flush(NULL, BTBH_GPU_UPLOAD_FLUSH_SUBMIT);
    return btbh_gpu_submit_counted_and_acquire_fence_unbatched(command);
}

void btbh_gpu_note_command_buffers_settled(void) {
    SDL_SetAtomicInt(&btbh_gpu_unpresented_submits, 0);
}

uint32_t btbh_gpu_unpresented_submit_count(void) {
    const int count = SDL_GetAtomicInt(&btbh_gpu_unpresented_submits);
    return count > 0 ? (uint32_t)count : 0u;
}

void btbh_gpu_creation_stats(BTBHGPUCreationStats *stats) {
    if (stats == NULL) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_creation_lock);
    *stats = btbh_gpu_creation_totals;
    SDL_UnlockSpinlock(&btbh_gpu_creation_lock);
}
