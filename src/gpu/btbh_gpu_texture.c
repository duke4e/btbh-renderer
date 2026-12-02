#include "btbh_gpu_internal.h"
#include "btbh_gpu_height_lift.h"

#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STBI_NO_STDIO
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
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

static void btbh_gpu_texture_release_handles(
    BTBHGPUTexture *texture,
    SDL_GPUDevice *device
) {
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

/* ---- Round 11 (diagnostic build, branch diag/start-bodies-round11): the load times (btbh_gpu_internal.h, (a)) ---- */

#if defined(_MSC_VER)
#define BTBH_GPU_R11_THREAD_LOCAL __declspec(thread)
#else
#define BTBH_GPU_R11_THREAD_LOCAL _Thread_local
#endif
#define BTBH_GPU_R11_NOTE "diagnostic build, branch diag/start-bodies-round11"
#define BTBH_GPU_LOAD_GROUPS 16u
#define BTBH_GPU_LOAD_SOURCES_MAX 4096u

/* The thread's outermost load call (timed or not: a nested call sees it and counts in it). */
static BTBH_GPU_R11_THREAD_LOCAL BTBHGPULoadScope *btbh_gpu_load_scope_of_thread;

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
static BTBHGPULoadSource *btbh_gpu_load_sources;
static uint32_t btbh_gpu_load_source_count;
static uint32_t btbh_gpu_load_source_capacity;
static uint32_t btbh_gpu_load_source_decodes;
static char btbh_gpu_load_echoed[64];
static bool btbh_gpu_load_echoed_once;
static uint32_t btbh_gpu_load_echo_count;

/* The switch's value, its trailing spaces, tabs, CRs and LFs dropped (as Round 9's and 10's switches). */
static void btbh_gpu_r11_value(const char *value, char *out, size_t capacity) {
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

/* BTBH_GPU_DIAG_LOAD_TIMES: 0 (unset, empty, 0), 1 or 2; anything else says so and is 0. Says what it does once, and
   again when the value changes (at most 16 lines a process). */
static uint8_t btbh_gpu_load_times_level(void) {
    const char *raw = SDL_getenv("BTBH_GPU_DIAG_LOAD_TIMES");
    if (raw == NULL || raw[0] == '\0') {
        return 0u;
    }
    char value[64];
    btbh_gpu_r11_value(raw, value, sizeof(value));
    uint8_t level = 0u;
    bool valid = true;
    if (strcmp(value, "1") == 0) {
        level = 1u;
    } else if (strcmp(value, "2") == 0) {
        level = 2u;
    } else if (value[0] != '\0' && strcmp(value, "0") != 0) {
        valid = false;
    }
    SDL_LockSpinlock(&btbh_gpu_load_lock);
    const bool say = (!btbh_gpu_load_echoed_once || strcmp(btbh_gpu_load_echoed, value) != 0) &&
        btbh_gpu_load_echo_count < 16u;
    if (say) {
        btbh_gpu_load_echoed_once = true;
        btbh_gpu_load_echo_count += 1u;
        (void)snprintf(btbh_gpu_load_echoed, sizeof(btbh_gpu_load_echoed), "%s", value);
    }
    SDL_UnlockSpinlock(&btbh_gpu_load_lock);
    if (say) {
        if (!valid) {
            (void)fprintf(stdout, "BTBH_GPU_DIAG_LOAD_TIMES=%s: error: not 0, 1 or 2; nothing is timed (" BTBH_GPU_R11_NOTE
                ")\n", value);
        } else if (level == 0u) {
            (void)fprintf(stdout, "BTBH_GPU_DIAG_LOAD_TIMES=%s: nothing is timed, as 0.26.1 (" BTBH_GPU_R11_NOTE ")\n",
                value);
        } else {
            (void)fprintf(stdout, "BTBH_GPU_DIAG_LOAD_TIMES=%s: the load calls time their steps; their sums are printed "
                "(BTBH_GPU_LOAD_TIMES lines) at the first frame's start after a load and at the device's shutdown%s ("
                BTBH_GPU_R11_NOTE ")\n", value, level == 2u ? ", and a line per call" : "");
        }
        (void)fflush(stdout);
    }
    return level;
}

static double btbh_gpu_r11_ms(uint64_t ns) {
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

void btbh_gpu_load_scope_begin(BTBHGPULoadScope *scope, BTBHGPULoadCall call, const char *path) {
    SDL_zerop(scope);
    if (btbh_gpu_load_scope_of_thread != NULL) {
        return;
    }
    btbh_gpu_load_scope_of_thread = scope;
    scope->call = call;
    scope->path = path;
    scope->level = btbh_gpu_load_times_level();
    if (scope->level > 0u) {
        scope->timed = true;
        scope->started = SDL_GetTicksNS();
    }
}

static const char *const btbh_gpu_load_call_names[BTBH_GPU_LOAD_CALL_COUNT] = { "model", "animations", "texture" };

void btbh_gpu_load_scope_end(BTBHGPULoadScope *scope, bool succeeded) {
    if (btbh_gpu_load_scope_of_thread != scope) {
        return;
    }
    btbh_gpu_load_scope_of_thread = NULL;
    if (!scope->timed) {
        return;
    }
    const uint64_t wall_ns = SDL_GetTicksNS() - scope->started;
    SDL_LockSpinlock(&btbh_gpu_load_lock);
    btbh_gpu_load_sums_add(&btbh_gpu_load_pending, scope, wall_ns, succeeded);
    btbh_gpu_load_sums_add(&btbh_gpu_load_all, scope, wall_ns, succeeded);
    SDL_UnlockSpinlock(&btbh_gpu_load_lock);
    (void)SDL_AddAtomicInt(&btbh_gpu_load_pending_calls, 1);
    if (scope->level < 2u) {
        return;
    }
    const uint64_t *ns = scope->ns;
    (void)fprintf(
        stdout,
        "BTBH_GPU_LOAD_TIMES call=%s %s path=%s ms=%.2f read_model=%.2f model_bytes=%llu read_image=%.2f "
        "image_bytes=%llu parse=%.2f buffers=%.2f validate=%.2f decode=%.2f png=%llu jpeg=%llu other=%llu mpx=%.3f "
        "convert=%.2f create=%.2f upload=%.2f mips=%.2f geometry_decode=%.2f geometry_upload=%.2f animations=%.2f "
        "batch_submits=%.2f decode_queue=%.2f decode_wait=%.2f decode_stop=%.2f worker_read=%.2f worker_decode=%.2f "
        "jobs=%u share_hits=%u share_misses=%u unshared=%u embedded=%u\n",
        btbh_gpu_load_call_names[scope->call],
        succeeded ? "ok" : "failed",
        scope->path != NULL ? scope->path : "-",
        btbh_gpu_r11_ms(wall_ns),
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_READ_MODEL]),
        (unsigned long long)scope->bytes[BTBH_GPU_LOAD_STEP_READ_MODEL],
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_READ_IMAGE]),
        (unsigned long long)scope->bytes[BTBH_GPU_LOAD_STEP_READ_IMAGE],
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_PARSE]),
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_BUFFERS]),
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_VALIDATE]),
        btbh_gpu_r11_ms(btbh_gpu_load_decode_ns(scope)),
        (unsigned long long)scope->count[BTBH_GPU_LOAD_STEP_DECODE_PNG],
        (unsigned long long)scope->count[BTBH_GPU_LOAD_STEP_DECODE_JPEG],
        (unsigned long long)scope->count[BTBH_GPU_LOAD_STEP_DECODE_OTHER],
        (double)(scope->pixels[BTBH_GPU_LOAD_STEP_DECODE_PNG] + scope->pixels[BTBH_GPU_LOAD_STEP_DECODE_JPEG] +
            scope->pixels[BTBH_GPU_LOAD_STEP_DECODE_OTHER]) / 1000000.0,
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_CONVERT]),
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_TEXTURE_CREATE]),
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_TEXTURE_UPLOAD]),
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_MIPS]),
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_GEOMETRY_DECODE]),
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD]),
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_ANIMATION_DECODE]),
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_BATCH_SUBMIT]),
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_DECODE_QUEUE]),
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_DECODE_WAIT]),
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_DECODE_STOP]),
        btbh_gpu_r11_ms(scope->worker_ns[BTBH_GPU_LOAD_STEP_READ_IMAGE]),
        btbh_gpu_r11_ms(scope->worker_ns[BTBH_GPU_LOAD_STEP_DECODE_PNG] +
            scope->worker_ns[BTBH_GPU_LOAD_STEP_DECODE_JPEG] + scope->worker_ns[BTBH_GPU_LOAD_STEP_DECODE_OTHER]),
        (unsigned)scope->decode_jobs,
        (unsigned)scope->share[BTBH_GPU_LOAD_SHARE_HIT],
        (unsigned)scope->share[BTBH_GPU_LOAD_SHARE_MISS],
        (unsigned)scope->share[BTBH_GPU_LOAD_SHARE_UNSHARED],
        (unsigned)scope->share[BTBH_GPU_LOAD_SHARE_EMBEDDED]
    );
    (void)fflush(stdout);
}

static BTBHGPULoadScope *btbh_gpu_load_timed_scope(void) {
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
    BTBHGPULoadScope *scope = btbh_gpu_load_timed_scope();
    if (since == 0u || scope == NULL || (uint32_t)step >= (uint32_t)BTBH_GPU_LOAD_STEP_COUNT) {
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

void btbh_gpu_load_times_report(bool shutdown) {
    if (SDL_GetAtomicInt(&btbh_gpu_load_pending_calls) <= 0) {
        return;
    }
    SDL_LockSpinlock(&btbh_gpu_load_lock);
    const BTBHGPULoadSums sums = btbh_gpu_load_pending;
    SDL_zero(btbh_gpu_load_pending);
    (void)SDL_SetAtomicInt(&btbh_gpu_load_pending_calls, 0);
    uint32_t distinct = btbh_gpu_load_source_count;
    uint32_t decodes = btbh_gpu_load_source_decodes;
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
    const BTBHGPULoadScope *s = &sums.steps;
    const uint64_t *ns = s->ns;
    uint64_t accounted = 0u;
    for (uint32_t step = 0u; step < (uint32_t)BTBH_GPU_LOAD_STEP_COUNT; ++step) {
        if (step != (uint32_t)BTBH_GPU_LOAD_STEP_BATCH_SUBMIT) {
            accounted += ns[step];
        }
    }
    const uint64_t other = sums.wall_ns > accounted ? sums.wall_ns - accounted : 0u;
    FILE *out = stdout;
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES %s: %u load calls (%u models, %u animation libraries, %u textures; %u failed) "
        "took %.1f ms on their calling thread (" BTBH_GPU_R11_NOTE ")\n",
        shutdown ? "at the device's shutdown" : "at a frame's start",
        (unsigned)(sums.calls[0] + sums.calls[1] + sums.calls[2]), (unsigned)sums.calls[BTBH_GPU_LOAD_CALL_MODEL],
        (unsigned)sums.calls[BTBH_GPU_LOAD_CALL_ANIMATIONS], (unsigned)sums.calls[BTBH_GPU_LOAD_CALL_TEXTURE],
        (unsigned)sums.failed, btbh_gpu_r11_ms(sums.wall_ns));
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   read model files (glb, gltf, buffers): %.1f ms, %llu files, %.1f MB\n",
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_READ_MODEL]), (unsigned long long)s->count[BTBH_GPU_LOAD_STEP_READ_MODEL],
        (double)s->bytes[BTBH_GPU_LOAD_STEP_READ_MODEL] / 1048576.0);
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   read image files: %.1f ms, %llu files, %.1f MB (and %.1f ms on the decode "
        "workers)\n", btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_READ_IMAGE]),
        (unsigned long long)s->count[BTBH_GPU_LOAD_STEP_READ_IMAGE], (double)s->bytes[BTBH_GPU_LOAD_STEP_READ_IMAGE] /
        1048576.0, btbh_gpu_r11_ms(s->worker_ns[BTBH_GPU_LOAD_STEP_READ_IMAGE]));
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   glTF parse %.1f ms, buffers %.1f ms, validate %.1f ms\n",
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_PARSE]), btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_BUFFERS]),
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_VALIDATE]));
    static const char *const formats[3] = { "PNG", "JPEG", "other" };
    for (uint32_t format = 0u; format < 3u; ++format) {
        const uint32_t step = (uint32_t)BTBH_GPU_LOAD_STEP_DECODE_PNG + format;
        (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   decode %s: %.1f ms on the calling thread (and %.1f ms on the decode "
            "workers), %llu images, %.2f Mpx, %.1f MB encoded\n", formats[format], btbh_gpu_r11_ms(ns[step]),
            btbh_gpu_r11_ms(s->worker_ns[step]), (unsigned long long)s->count[step], (double)s->pixels[step] / 1000000.0,
            (double)s->bytes[step] / 1048576.0);
    }
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   CPU conversions (an ORM's composition, a decode's copy): %.1f ms, %llu\n",
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_CONVERT]), (unsigned long long)s->count[BTBH_GPU_LOAD_STEP_CONVERT]);
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   textures: create %.1f ms (%llu), upload recording %.1f ms (%.1f MB), mips "
        "%.1f ms (%llu)\n", btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_TEXTURE_CREATE]),
        (unsigned long long)s->count[BTBH_GPU_LOAD_STEP_TEXTURE_CREATE],
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_TEXTURE_UPLOAD]), (double)s->bytes[BTBH_GPU_LOAD_STEP_TEXTURE_UPLOAD] /
        1048576.0, btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_MIPS]), (unsigned long long)s->count[BTBH_GPU_LOAD_STEP_MIPS]);
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   geometry: unpack %.1f ms, upload %.1f ms (%llu ranges, %.1f MB); "
        "animations' decode %.1f ms; the upload batch's submits inside these %.1f ms (%llu)\n",
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_GEOMETRY_DECODE]), btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD]),
        (unsigned long long)s->count[BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD],
        (double)s->bytes[BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD] / 1048576.0,
        btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_ANIMATION_DECODE]), btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_BATCH_SUBMIT]),
        (unsigned long long)s->count[BTBH_GPU_LOAD_STEP_BATCH_SUBMIT]);
    if (s->decode_jobs > 0u) {
        (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   parallel decode: %u jobs (%u decoded but not used; up to %u "
            "workers); queueing %.1f ms, the calling thread waiting %.1f ms, stopping %.1f ms\n",
            (unsigned)s->decode_jobs, (unsigned)s->decode_unused, (unsigned)s->decode_threads,
            btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_DECODE_QUEUE]), btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_DECODE_WAIT]),
            btbh_gpu_r11_ms(ns[BTBH_GPU_LOAD_STEP_DECODE_STOP]));
    }
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   other (the rest of the calls: allocations, material factors, cgltf_free, "
        "bounds ...): %.1f ms\n", btbh_gpu_r11_ms(other));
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
            btbh_gpu_r11_ms(group->ns), btbh_gpu_r11_ms(group->read_ns), btbh_gpu_r11_ms(group->decode_ns));
        groups_used = wrote > 0 ? SDL_min(groups_used + (size_t)wrote, sizeof(groups) - 1u) : groups_used;
    }
    (void)fprintf(out, "BTBH_GPU_LOAD_TIMES   by folder: %s\n", groups);
    (void)fflush(out);
}

void btbh_gpu_load_times_totals(BTBHGPULoadScope *totals, uint32_t *calls, uint32_t *distinct_sources,
    uint32_t *repeated_sources) {
    SDL_LockSpinlock(&btbh_gpu_load_lock);
    if (totals != NULL) {
        *totals = btbh_gpu_load_all.steps;
    }
    if (calls != NULL) {
        *calls = btbh_gpu_load_all.calls[0] + btbh_gpu_load_all.calls[1] + btbh_gpu_load_all.calls[2];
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

void btbh_gpu_load_times_forget(void) {
    SDL_LockSpinlock(&btbh_gpu_load_lock);
    SDL_zero(btbh_gpu_load_pending);
    SDL_zero(btbh_gpu_load_all);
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

/* Fills a texture's mip chain from its level 0 (every layer). SDL 3.4's Vulkan GenerateMipmaps (release-3.4.2 to
   3.4.22, and SDL's main so far) sizes each level as the base extent shifted right without clamping it to one texel,
   as its D3D12 backend does: in a texture whose sides differ, the levels past the short side's last texel get blits of
   zero height or width and keep whatever the memory held (the 1x1 level of a 2048x1024, levels 7 and 8 of a 256x64). A
   sampler reaches them on far or steep surfaces and in 2x2 quads across thin edges, and reads bytes that differ from
   run to run. Those levels are blitted again here, each from the one above, both extents at least one texel: what
   SDL's clamped blit gives (since 0.14.1). Square textures and the other backends (Metal generates natively) are left
   as SDL made them. */
static void btbh_gpu_texture_generate_mipmaps(
    SDL_GPUDevice *device,
    SDL_GPUCommandBuffer *command,
    SDL_GPUTexture *texture,
    uint32_t width,
    uint32_t height,
    uint32_t layer_count,
    uint32_t level_count
) {
    SDL_GenerateMipmapsForGPUTexture(command, texture);
    if (width == height) {
        return;
    }
    const char *driver = SDL_GetGPUDeviceDriver(device);
    if (driver == NULL || SDL_strcmp(driver, "vulkan") != 0) {
        return;
    }
    for (uint32_t layer = 0u; layer < layer_count; ++layer) {
        for (uint32_t level = 1u; level < level_count; ++level) {
            if ((width >> level) != 0u && (height >> level) != 0u) {
                continue;
            }
            SDL_GPUBlitInfo blit;
            SDL_zero(blit);
            blit.source.texture = texture;
            blit.source.mip_level = level - 1u;
            blit.source.layer_or_depth_plane = layer;
            blit.source.w = SDL_max(width >> (level - 1u), 1u);
            blit.source.h = SDL_max(height >> (level - 1u), 1u);
            blit.destination.texture = texture;
            blit.destination.mip_level = level;
            blit.destination.layer_or_depth_plane = layer;
            blit.destination.w = SDL_max(width >> level, 1u);
            blit.destination.h = SDL_max(height >> level, 1u);
            blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
            blit.filter = SDL_GPU_FILTER_LINEAR;
            SDL_BlitGPUTexture(command, &blit);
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

/* Ends btbh_gpu_texture_upload_begin's upload once recorded: the mips (`level_count` 1: none), then the batch takes
   the transfer buffer, or the command buffer is submitted with it (false when that failed). */
static bool btbh_gpu_texture_upload_end(
    SDL_GPUDevice *device,
    BTBHGPUUploadBatchUse use,
    SDL_GPUCommandBuffer *command,
    SDL_GPUCopyPass *copy,
    SDL_GPUTransferBuffer *transfer,
    uint32_t staged_bytes,
    SDL_GPUTexture *texture,
    uint32_t width,
    uint32_t height,
    uint32_t layer_count,
    uint32_t level_count
) {
    if (use == BTBH_GPU_UPLOAD_BATCHED) {
        if (level_count > 1u) {
            /* (The batch's copy pass ends for the blits; the next upload opens another.) */
            const uint64_t mips_since = btbh_gpu_load_clock();
            btbh_gpu_texture_generate_mipmaps(
                device, btbh_gpu_upload_batch_blit_command(device), texture, width, height, layer_count, level_count);
            btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_MIPS, mips_since, 0u, 0u);
        }
        btbh_gpu_upload_batch_add(device, BTBH_GPU_UPLOAD_KIND_TEXTURE, &transfer, 1u, staged_bytes);
        return true;
    }
    SDL_EndGPUCopyPass(copy);
    if (level_count > 1u) {
        const uint64_t mips_since = btbh_gpu_load_clock();
        btbh_gpu_texture_generate_mipmaps(device, command, texture, width, height, layer_count, level_count);
        btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_MIPS, mips_since, 0u, 0u);
    }
    btbh_gpu_upload_count_own(BTBH_GPU_UPLOAD_KIND_TEXTURE);
    return btbh_gpu_staging_submit(device, command, transfer);
}

static bool btbh_gpu_read_file_inline(
    const char *path,
    uint8_t **bytes,
    size_t *size
);

/* (Round 11) A texture upload's recording: the time since `since` (0: not timed), the mips recorded meanwhile apart. */
static void btbh_gpu_texture_note_upload(uint64_t since, uint64_t mips_before, uint64_t bytes) {
    if (since == 0u) {
        return;
    }
    const uint64_t now = SDL_GetTicksNS();
    const uint64_t mips = btbh_gpu_load_step_total(BTBH_GPU_LOAD_STEP_MIPS) - mips_before;
    const uint64_t elapsed = now > since ? now - since : 0u;
    btbh_gpu_load_step_ns(BTBH_GPU_LOAD_STEP_TEXTURE_UPLOAD, elapsed > mips ? elapsed - mips : 0u, bytes, 0u, false);
}

/* (Round 11: timed as an image file's read inside a timed load call.) */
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
    resource->sampler = SDL_CreateGPUSampler(
        window->device->gpu,
        &sampler_info
    );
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
        window->device->gpu, use, command, copy, transfer, (uint32_t)byte_count, resource->texture, width, height, 1u,
        resource->mip_count);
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

BTBHGPUResult btbh_gpu_texture_update_rgba8(
    BTBHGPUTexture *texture,
    const uint8_t *pixels,
    uint32_t x,
    uint32_t y,
    uint32_t width,
    uint32_t height
) {
    if (texture == NULL || texture->owner == NULL ||
        texture->owner->device == NULL || texture->owner->device->shutdown ||
        texture->format == SDL_GPU_TEXTUREFORMAT_R8_UNORM ||
        btbh_gpu_texture_is_array(texture) ||
        btbh_gpu_texture_is_heightfield(texture) ||
        pixels == NULL || width == 0u || height == 0u ||
        x > texture->width || width > texture->width - x ||
        y > texture->height || height > texture->height - y) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }

    SDL_GPUDevice *device = texture->owner->device->gpu;
    const uint32_t byte_count = width * height * 4u;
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

    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    if (command == NULL) {
        btbh_gpu_staging_abandon(device, transfer);
        return BTBH_GPU_DEVICE_FAILURE;
    }
    SDL_GPUCopyPass *copy_pass = SDL_BeginGPUCopyPass(command);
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
    const bool full_overwrite =
        x == 0u && y == 0u && width == texture->width && height == texture->height;
    SDL_UploadToGPUTexture(copy_pass, &source, &destination, full_overwrite);
    SDL_EndGPUCopyPass(copy_pass);
    if (texture->mip_count > 1u) {
        btbh_gpu_texture_generate_mipmaps(
            device, command, texture->texture, texture->width, texture->height, 1u, texture->mip_count);
    }
    /* (An update stays a submission of its own: a host may stream them, 0.26.1's upload batching.) */
    btbh_gpu_upload_count_own(BTBH_GPU_UPLOAD_KIND_OTHER);
    const bool submitted = btbh_gpu_staging_submit(device, command, transfer);
    return submitted ? BTBH_GPU_OK : BTBH_GPU_DEVICE_FAILURE;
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

/* (Round 11: a load call, timed with BTBH_GPU_DIAG_LOAD_TIMES.) */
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

/* (Round 11: a load call, timed with BTBH_GPU_DIAG_LOAD_TIMES.) */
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
    resource->sampler = SDL_CreateGPUSampler(
        window->device->gpu,
        &sampler_info
    );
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
        window->device->gpu, use, command, copy, transfer, (uint32_t)byte_count, resource->texture, resource->width,
        resource->height, 1u, resource->mip_count);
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
    resource->sampler = SDL_CreateGPUSampler(device, &sampler_info);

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
    }
    SDL_UnmapGPUTransferBuffer(device, transfer);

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
        device, use, command, copy, transfer, (uint32_t)byte_count, resource->texture, width, height, layer_count,
        mip_count);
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
        if (!btbh_gpu_read_file(path, &encoded, &encoded_size)) {
            btbh_gpu_texture_refuse(report, BTBH_GPU_DEVICE_FAILURE, "Texture array: layer %u, %s: %s", layer, path,
                SDL_GetError());
            decoded = false;
            break;
        }
        uint32_t layer_width = 0u;
        uint32_t layer_height = 0u;
        if (!btbh_gpu_texture_decode_memory_rgba8(encoded, encoded_size, &pixels[layer], &layer_width,
                &layer_height)) {
            btbh_gpu_texture_refuse(report, BTBH_GPU_DEVICE_FAILURE, "Texture array: layer %u, %s: %s", layer, path,
                stbi_failure_reason() != NULL ? stbi_failure_reason() : "can't be decoded");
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
                "Texture array: layer %u, %s, is %ux%u; the first layer (%s) is %ux%u", layer, path, layer_width,
                layer_height, layer_paths[0], width, height);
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
        device, use, command, copy_pass, transfer, (uint32_t)byte_count, resource->texture, width, height, 1u, 1u);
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

/* ---- Round 11 (diagnostic build, branch diag/start-bodies-round11): the parallel decode (btbh_gpu_internal.h, (b)) */

#define BTBH_GPU_DECODE_MAX_THREADS 16u

typedef struct BTBHGPUR11Echo {
    char value[64];
    bool once;
    uint32_t count;
} BTBHGPUR11Echo;

static BTBHGPUR11Echo btbh_gpu_decode_threads_echo;
static BTBHGPUR11Echo btbh_gpu_decode_prefetch_echo;
static BTBHGPUR11Echo btbh_gpu_decode_pair_echo;

/* Whether to say what a switch does now: the first time, and when its value changed (at most 16 lines each). */
static bool btbh_gpu_r11_echo(BTBHGPUR11Echo *echo, const char *value) {
    SDL_LockSpinlock(&btbh_gpu_load_lock);
    const bool say = (!echo->once || strcmp(echo->value, value) != 0) && echo->count < 16u;
    if (say) {
        echo->once = true;
        echo->count += 1u;
        (void)snprintf(echo->value, sizeof(echo->value), "%s", value);
    }
    SDL_UnlockSpinlock(&btbh_gpu_load_lock);
    return say;
}

uint32_t btbh_gpu_decode_thread_request(void) {
    const char *raw = SDL_getenv("BTBH_GPU_DIAG_DECODE_THREADS");
    if (raw == NULL || raw[0] == '\0') {
        return 0u;
    }
    char value[64];
    btbh_gpu_r11_value(raw, value, sizeof(value));
    uint32_t threads = 0u;
    bool valid = value[0] != '\0';
    for (const char *digit = value; valid && *digit != '\0'; ++digit) {
        valid = *digit >= '0' && *digit <= '9' && threads <= BTBH_GPU_DECODE_MAX_THREADS;
        threads = valid ? threads * 10u + (uint32_t)(*digit - '0') : 0u;
    }
    valid = valid && threads <= BTBH_GPU_DECODE_MAX_THREADS;
    if (btbh_gpu_r11_echo(&btbh_gpu_decode_threads_echo, value)) {
        if (!valid) {
            (void)fprintf(stdout, "BTBH_GPU_DIAG_DECODE_THREADS=%s: error: not a number from 0 to %u; the model loads "
                "read and decode their images on the calling thread (" BTBH_GPU_R11_NOTE ")\n", value,
                (unsigned)BTBH_GPU_DECODE_MAX_THREADS);
        } else if (threads == 0u) {
            (void)fprintf(stdout, "BTBH_GPU_DIAG_DECODE_THREADS=%s: the model loads read and decode their images on the "
                "calling thread, as 0.26.1 (" BTBH_GPU_R11_NOTE ")\n", value);
        } else {
            (void)fprintf(stdout, "BTBH_GPU_DIAG_DECODE_THREADS=%s: a model load queues the images its materials will "
                "read and decode (not those the share cache gives it) for %u worker threads; the textures' creation, "
                "uploads and mips stay on the calling thread, in the same order (" BTBH_GPU_R11_NOTE ")\n", value,
                (unsigned)threads);
        }
        (void)fflush(stdout);
    }
    return valid ? threads : 0u;
}

/* A 0-or-1 switch: true for "1"; anything but unset, empty, "0" or "1" says so and is false. */
static bool btbh_gpu_r11_flag(const char *name, BTBHGPUR11Echo *echo, const char *on_text) {
    const char *raw = SDL_getenv(name);
    if (raw == NULL || raw[0] == '\0') {
        return false;
    }
    char value[64];
    btbh_gpu_r11_value(raw, value, sizeof(value));
    const bool on = strcmp(value, "1") == 0;
    const bool valid = on || strcmp(value, "0") == 0 || value[0] == '\0';
    if (btbh_gpu_r11_echo(echo, value)) {
        if (!valid) {
            (void)fprintf(stdout, "%s=%s: error: not 0 or 1; off (" BTBH_GPU_R11_NOTE ")\n", name, value);
        } else {
            (void)fprintf(stdout, "%s=%s: %s (" BTBH_GPU_R11_NOTE ")\n", name, value, on ? on_text : "off, as 0.26.1");
        }
        (void)fflush(stdout);
    }
    return on;
}

bool btbh_gpu_decode_prefetch_request(void) {
    return btbh_gpu_r11_flag("BTBH_GPU_DIAG_DECODE_PREFETCH", &btbh_gpu_decode_prefetch_echo,
        "with BTBH_GPU_DIAG_DECODE_THREADS, a model's external images are queued right after cgltf's parse, so their "
        "decodes overlap the buffers' load and the validation too");
}

bool btbh_gpu_decode_pair_request(void) {
    return btbh_gpu_r11_flag("BTBH_GPU_DIAG_DECODE_PAIR", &btbh_gpu_decode_pair_echo,
        "an ORM texture whose occlusion and metallic-roughness are the same image decodes it once");
}

typedef struct BTBHGPUDecodeJob BTBHGPUDecodeJob;
struct BTBHGPUDecodeJob {
    char *path;                  /* a file's resolved path, exactly as given (owned); NULL for an embedded image */
    const uint8_t *memory;       /* an embedded image's bytes (the model's) */
    size_t memory_size;
    const void *owner;           /* what the bytes belong to (btbh_gpu_decode_set_release_owner) */
    bool started;                /* taken by a worker or the calling thread (under the set's lock) */
    bool done;
    bool cancelled;              /* released before it ran: never runs, never given */
    bool on_worker;
    bool counted;                /* its times and source added to the load's sums */
    BTBHGPUDecodeResult result;
    stbi_uc *pixels;
    BTBHGPULoadStep decode_step;
    uint64_t read_ns;
    uint64_t decode_ns;
    uint64_t pixel_count;
    BTBHGPUDecodeJob *next;
};

struct BTBHGPUDecodeSet {
    SDL_Mutex *lock;
    SDL_Condition *wake;
    SDL_Condition *finished;
    SDL_Thread *threads[BTBH_GPU_DECODE_MAX_THREADS];
    uint32_t requested;
    uint32_t thread_count;
    uint32_t job_count;
    uint32_t pending;            /* queued, not started */
    bool stopping;
    BTBHGPUDecodeJob *first;
    BTBHGPUDecodeJob *last;
};

/* Reads (a file) and decodes one job's image, as btbh_gpu_window_texture_load_format and btbh_gpu_model.c's
   btbh_gpu_model_decode_texture would: stb_image to RGBA8. On a worker SDL's error is cleared first, so a failed read
   can tell whether SDL set one; on the calling thread it is left as it is (the loop reads it then, as inline). */
static void btbh_gpu_decode_run(BTBHGPUDecodeJob *job, bool on_worker) {
    const uint8_t *encoded = job->memory;
    size_t size = job->memory_size;
    uint8_t *file = NULL;
    job->on_worker = on_worker;
    job->result.read_ok = true;
    if (job->path != NULL) {
        if (on_worker) {
            SDL_ClearError();
        }
        const uint64_t read_since = SDL_GetTicksNS();
        job->result.read_ok = btbh_gpu_read_file_inline(job->path, &file, &size);
        job->read_ns = SDL_GetTicksNS() - read_since;
        if (!job->result.read_ok) {
            const char *error = SDL_GetError();
            job->result.read_error_set = on_worker && error != NULL && error[0] != '\0';
            (void)snprintf(job->result.read_error, sizeof(job->result.read_error), "%s",
                job->result.read_error_set ? error : "");
            return;
        }
        encoded = file;
    }
    job->result.encoded_size = size;
    if (size == 0u || size > (size_t)INT_MAX) {
        free(file);
        return;
    }
    int width = 0;
    int height = 0;
    int channels = 0;
    job->decode_step = btbh_gpu_load_decode_step(encoded, size);
    const uint64_t decode_since = SDL_GetTicksNS();
    stbi_uc *pixels = stbi_load_from_memory(encoded, (int)size, &width, &height, &channels, 4);
    job->decode_ns = SDL_GetTicksNS() - decode_since;
    if (pixels == NULL || width <= 0 || height <= 0) {
        job->result.failure = stbi_failure_reason();
        stbi_image_free(pixels);
    } else {
        job->pixels = pixels;
        job->result.pixels = pixels;
        job->result.width = (uint32_t)width;
        job->result.height = (uint32_t)height;
        job->pixel_count = (uint64_t)width * (uint64_t)height;
    }
    free(file);
}

static int SDLCALL btbh_gpu_decode_worker(void *data) {
    BTBHGPUDecodeSet *set = (BTBHGPUDecodeSet *)data;
    SDL_LockMutex(set->lock);
    for (;;) {
        while (!set->stopping && set->pending == 0u) {
            SDL_WaitCondition(set->wake, set->lock);
        }
        if (set->stopping) {
            break;
        }
        BTBHGPUDecodeJob *job = set->first;
        while (job != NULL && job->started) {
            job = job->next;
        }
        if (job == NULL) {
            set->pending = 0u;
            continue;
        }
        job->started = true;
        set->pending -= 1u;
        SDL_UnlockMutex(set->lock);
        btbh_gpu_decode_run(job, true);
        SDL_LockMutex(set->lock);
        job->done = true;
        SDL_BroadcastCondition(set->finished);
    }
    SDL_UnlockMutex(set->lock);
    return 0;
}

BTBHGPUDecodeSet *btbh_gpu_decode_set_create(uint32_t threads) {
    if (threads == 0u) {
        return NULL;
    }
    BTBHGPUDecodeSet *set = (BTBHGPUDecodeSet *)calloc(1u, sizeof(*set));
    if (set == NULL) {
        return NULL;
    }
    set->requested = SDL_min(threads, BTBH_GPU_DECODE_MAX_THREADS);
    set->lock = SDL_CreateMutex();
    set->wake = SDL_CreateCondition();
    set->finished = SDL_CreateCondition();
    if (set->lock == NULL || set->wake == NULL || set->finished == NULL) {
        (void)fprintf(stdout, "BTBH_GPU_DIAG_DECODE_THREADS: error: no mutex or condition (%s); this load reads and "
            "decodes on the calling thread (" BTBH_GPU_R11_NOTE ")\n", SDL_GetError());
        (void)fflush(stdout);
        SDL_DestroyCondition(set->finished);
        SDL_DestroyCondition(set->wake);
        SDL_DestroyMutex(set->lock);
        free(set);
        return NULL;
    }
    return set;
}

static BTBHGPUDecodeJob *btbh_gpu_decode_set_find(BTBHGPUDecodeSet *set, const char *path, const uint8_t *memory) {
    for (BTBHGPUDecodeJob *job = set->first; job != NULL; job = job->next) {
        if (path != NULL ? job->path != NULL && strcmp(job->path, path) == 0 : job->path == NULL && job->memory == memory) {
            return job;
        }
    }
    return NULL;
}

static bool btbh_gpu_decode_set_add(
    BTBHGPUDecodeSet *set,
    const char *path,
    const uint8_t *memory,
    size_t size,
    const void *owner
) {
    if (set == NULL) {
        return false;
    }
    SDL_LockMutex(set->lock);
    const bool queued = btbh_gpu_decode_set_find(set, path, memory) != NULL;
    SDL_UnlockMutex(set->lock);
    if (queued) {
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
        job->owner = owner;
    }
    SDL_LockMutex(set->lock);
    if (set->last != NULL) {
        set->last->next = job;
    } else {
        set->first = job;
    }
    set->last = job;
    set->job_count += 1u;
    set->pending += 1u;
    SDL_SignalCondition(set->wake);
    SDL_UnlockMutex(set->lock);
    return true;
}

bool btbh_gpu_decode_set_add_file(BTBHGPUDecodeSet *set, const char *path) {
    return path != NULL && btbh_gpu_decode_set_add(set, path, NULL, 0u, NULL);
}

bool btbh_gpu_decode_set_add_memory(BTBHGPUDecodeSet *set, const uint8_t *bytes, size_t size, const void *owner) {
    return bytes != NULL && btbh_gpu_decode_set_add(set, NULL, bytes, size, owner);
}

void btbh_gpu_decode_set_release_owner(BTBHGPUDecodeSet *set, const void *owner) {
    if (set == NULL || owner == NULL) {
        return;
    }
    SDL_LockMutex(set->lock);
    for (BTBHGPUDecodeJob *job = set->first; job != NULL; job = job->next) {
        if (job->path != NULL || job->owner != owner) {
            continue;
        }
        if (!job->started) {
            job->started = true;
            job->done = true;
            job->cancelled = true;
            set->pending -= 1u;
        }
        while (!job->done) {
            SDL_WaitCondition(set->finished, set->lock);
        }
        job->memory = NULL;
        job->owner = NULL;
    }
    SDL_UnlockMutex(set->lock);
}

void btbh_gpu_decode_set_start(BTBHGPUDecodeSet *set) {
    if (set == NULL) {
        return;
    }
    SDL_LockMutex(set->lock);
    const uint32_t wanted = SDL_min(set->requested, set->job_count);
    SDL_UnlockMutex(set->lock);
    while (set->thread_count < wanted) {
        SDL_Thread *thread = SDL_CreateThread(btbh_gpu_decode_worker, "btbh_decode", set);
        if (thread == NULL) {
            /* (Fewer workers: the calling thread runs what they don't start when it needs it.) */
            break;
        }
        set->threads[set->thread_count++] = thread;
    }
    SDL_LockMutex(set->lock);
    SDL_BroadcastCondition(set->wake);
    SDL_UnlockMutex(set->lock);
    btbh_gpu_load_decode_jobs(0u, 0u, set->thread_count);
}

/* A job's times and source, once, into the calling thread's timed load: the calling thread's wall clock when it ran
   the job itself, the workers' sums otherwise. `unused`: the loop never took it (counted at the set's end). */
static void btbh_gpu_decode_count(BTBHGPUDecodeJob *job, bool unused) {
    if (job->counted || !job->done || job->cancelled) {
        return;
    }
    job->counted = true;
    if (job->path != NULL) {
        btbh_gpu_load_step_ns(BTBH_GPU_LOAD_STEP_READ_IMAGE, job->read_ns,
            job->result.read_ok ? (uint64_t)job->result.encoded_size : 0u, 0u, job->on_worker);
    }
    if (job->result.read_ok && job->result.encoded_size > 0u && job->result.encoded_size <= (size_t)INT_MAX) {
        btbh_gpu_load_step_ns(job->decode_step, job->decode_ns, job->result.encoded_size, job->pixel_count,
            job->on_worker);
        btbh_gpu_load_decoded_source(job->path, job->memory_size);
    }
    btbh_gpu_load_decode_jobs(1u, unused ? 1u : 0u, 0u);
}

static const BTBHGPUDecodeResult *btbh_gpu_decode_set_take(BTBHGPUDecodeSet *set, BTBHGPUDecodeJob *job) {
    const uint64_t wait_since = btbh_gpu_load_clock();
    bool ran_here = false;
    SDL_LockMutex(set->lock);
    if (job->cancelled) {
        SDL_UnlockMutex(set->lock);
        return NULL;
    }
    if (!job->started) {
        job->started = true;
        set->pending -= 1u;
        SDL_UnlockMutex(set->lock);
        btbh_gpu_decode_run(job, false);
        SDL_LockMutex(set->lock);
        job->done = true;
        ran_here = true;
    } else {
        while (!job->done) {
            SDL_WaitCondition(set->finished, set->lock);
        }
    }
    SDL_UnlockMutex(set->lock);
    if (!ran_here) {
        btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_DECODE_WAIT, wait_since, 0u, 0u);
    }
    btbh_gpu_decode_count(job, false);
    return &job->result;
}

const BTBHGPUDecodeResult *btbh_gpu_decode_set_take_file(BTBHGPUDecodeSet *set, const char *path) {
    if (set == NULL || path == NULL) {
        return NULL;
    }
    SDL_LockMutex(set->lock);
    BTBHGPUDecodeJob *job = btbh_gpu_decode_set_find(set, path, NULL);
    SDL_UnlockMutex(set->lock);
    return job != NULL ? btbh_gpu_decode_set_take(set, job) : NULL;
}

const BTBHGPUDecodeResult *btbh_gpu_decode_set_take_memory(BTBHGPUDecodeSet *set, const uint8_t *bytes) {
    if (set == NULL || bytes == NULL) {
        return NULL;
    }
    SDL_LockMutex(set->lock);
    BTBHGPUDecodeJob *job = btbh_gpu_decode_set_find(set, NULL, bytes);
    SDL_UnlockMutex(set->lock);
    return job != NULL ? btbh_gpu_decode_set_take(set, job) : NULL;
}

void btbh_gpu_decode_set_destroy(BTBHGPUDecodeSet *set) {
    if (set == NULL) {
        return;
    }
    const uint64_t since = btbh_gpu_load_clock();
    SDL_LockMutex(set->lock);
    set->stopping = true;
    SDL_BroadcastCondition(set->wake);
    SDL_UnlockMutex(set->lock);
    for (uint32_t index = 0u; index < set->thread_count; ++index) {
        SDL_WaitThread(set->threads[index], NULL);
    }
    BTBHGPUDecodeJob *job = set->first;
    while (job != NULL) {
        BTBHGPUDecodeJob *next = job->next;
        /* (A job a worker finished that the loop didn't take: its decode happened, so it counts, unused.) */
        btbh_gpu_decode_count(job, true);
        stbi_image_free(job->pixels);
        free(job->path);
        free(job);
        job = next;
    }
    SDL_DestroyCondition(set->finished);
    SDL_DestroyCondition(set->wake);
    SDL_DestroyMutex(set->lock);
    free(set);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_DECODE_STOP, since, 0u, 0u);
}

/* btbh_gpu_window_texture_load_format's work after its read and decode, from a job's result: the same reports (SDL's
   error for a failed read, stb_image's for a failed decode), then the same texture from the same pixels. */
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
        btbh_gpu_texture_error(report, result->read_error_set ? result->read_error : SDL_GetError());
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
