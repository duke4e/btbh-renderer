/* A sampling profiler for the benches (RFC 0011 phase 2's submit-cost measurement, 2026-11-28): a measurement aid,
 * not a test. Windows only; elsewhere every function is a no-op and bench_sampler_start returns false.
 *
 * A thread of the bench's own suspends the bench's main thread about every 1 / hz seconds while a tag is set
 * (bench_sampler_tag: the window whose frame runs; -1 between frames), reads its registers, walks its stack with the
 * x64 unwind tables (RtlLookupFunctionEntry, RtlVirtualUnwind; a frame without one is a leaf, its return address at
 * [rsp]), and resumes it. Nothing is allocated or printed while the main thread is suspended. At the end
 * bench_sampler_report names every frame with DbgHelp (the executable's PDB: build it with /Zi and /DEBUG; SDL's
 * objects carry theirs with BTBH_SDL_DEBUG_INFO=ON) and prints, per tag:
 *
 * - "SAMPLE total <tag> <samples>";
 * - "SAMPLE class <tag> <class> <samples>": each sample's innermost frame classed as renderer (btbh_*), sdl (SDL_*,
 *   VULKAN_*, METAL_*: SDL and its backend), driver (any other module: the Vulkan ICD, layers, injected hooks), loader
 *   (vulkan-1.dll), os (ntdll, kernel32, kernelbase, win32u, user32, gdi32: system calls, often the driver waiting in
 *   the kernel), bench (the bench's own functions) or other; a frame in the C runtime (memcpy, ucrtbase, vcruntime) is
 *   charged to the first frame above it that is not;
 * - "SAMPLE module <tag> <module> <samples>" by the innermost frame's module;
 * - "SAMPLE self <tag> <samples> <function>" and "SAMPLE incl <tag> <samples> <function>" for the functions with the
 *   most samples innermost (self) and anywhere on the stack (inclusive, once a sample), BENCH_SAMPLER_TOP of each.
 *
 * The suspension costs the main thread about 10-30 us a sample, so a sampled run's timings mean nothing; the shares
 * do. */
#ifndef BTBH_GPU_BENCH_SAMPLER_H
#define BTBH_GPU_BENCH_SAMPLER_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define BENCH_SAMPLER_TAGS 16
#define BENCH_SAMPLER_TOP 40

#if defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4091)
#endif
#include <dbghelp.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#pragma comment(lib, "dbghelp.lib")
#endif

#include <stdlib.h>
#include <string.h>

#define BENCH_SAMPLER_DEPTH 48
#define BENCH_SAMPLER_WORDS (12u * 1024u * 1024u)

static volatile LONG bench_sampler_tag = -1;
static volatile LONG bench_sampler_stop = 0;
static HANDLE bench_sampler_target;
static HANDLE bench_sampler_thread;
static ULONG_PTR bench_sampler_stack_low;
static ULONG_PTR bench_sampler_stack_high;
static uint64_t *bench_sampler_words;
static volatile LONG64 bench_sampler_used;
static LONGLONG bench_sampler_period;
static uint32_t bench_sampler_dropped;

static DWORD WINAPI bench_sampler_main(LPVOID unused) {
    (void)unused;
    LARGE_INTEGER now;
    LARGE_INTEGER next;
    QueryPerformanceCounter(&next);
    while (InterlockedCompareExchange(&bench_sampler_stop, 0, 0) == 0) {
        QueryPerformanceCounter(&now);
        if (now.QuadPart < next.QuadPart) {
            YieldProcessor();
            continue;
        }
        next.QuadPart = now.QuadPart + bench_sampler_period;
        const LONG tag = InterlockedCompareExchange(&bench_sampler_tag, 0, 0);
        if (tag < 0 || tag >= BENCH_SAMPLER_TAGS) {
            continue;
        }
        if ((uint64_t)bench_sampler_used + BENCH_SAMPLER_DEPTH + 1u > BENCH_SAMPLER_WORDS) {
            bench_sampler_dropped += 1u;
            continue;
        }
        if (SuspendThread(bench_sampler_target) == (DWORD)-1) {
            continue;
        }
        CONTEXT context;
        memset(&context, 0, sizeof(context));
        context.ContextFlags = CONTEXT_FULL;
        uint64_t frames[BENCH_SAMPLER_DEPTH];
        uint32_t depth = 0u;
        if (GetThreadContext(bench_sampler_target, &context)) {
            /* The tag again: the frame may have ended between the check and the suspension. */
            if (InterlockedCompareExchange(&bench_sampler_tag, 0, 0) == tag) {
                while (depth < BENCH_SAMPLER_DEPTH && context.Rip != 0u) {
                    frames[depth++] = context.Rip;
                    if (context.Rsp < bench_sampler_stack_low || context.Rsp + 8u > bench_sampler_stack_high) {
                        break;
                    }
                    DWORD64 image_base = 0u;
                    PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &image_base, NULL);
                    if (function == NULL) {
                        context.Rip = *(const DWORD64 *)context.Rsp;
                        context.Rsp += 8u;
                    } else {
                        PVOID handler_data = NULL;
                        DWORD64 establisher = 0u;
                        (void)RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, context.Rip, function, &context,
                            &handler_data, &establisher, NULL);
                    }
                }
            }
        }
        ResumeThread(bench_sampler_target);
        if (depth > 0u) {
            uint64_t *out = &bench_sampler_words[bench_sampler_used];
            out[0] = ((uint64_t)(uint32_t)tag << 32u) | depth;
            memcpy(&out[1], frames, depth * sizeof(uint64_t));
            bench_sampler_used += (LONG64)depth + 1;
        }
    }
    return 0u;
}

/* Starts sampling the calling thread at about `hz` samples a second while a tag is set. */
static bool bench_sampler_start(uint32_t hz) {
    bench_sampler_words = (uint64_t *)malloc(BENCH_SAMPLER_WORDS * sizeof(uint64_t));
    if (bench_sampler_words == NULL ||
        !DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &bench_sampler_target,
            THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0u)) {
        return false;
    }
    GetCurrentThreadStackLimits(&bench_sampler_stack_low, &bench_sampler_stack_high);
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    bench_sampler_period = frequency.QuadPart / (LONGLONG)(hz > 0u ? hz : 1u);
    bench_sampler_thread = CreateThread(NULL, 0u, bench_sampler_main, NULL, 0u, NULL);
    return bench_sampler_thread != NULL;
}

static void bench_sampler_set_tag(int tag) {
    InterlockedExchange(&bench_sampler_tag, (LONG)tag);
}

typedef struct BenchSamplerFunction {
    uint64_t key;          /* the function's start (unwind table), else the address */
    char name[96];
    char module[48];
    int klass;             /* 0 renderer, 1 sdl, 2 driver, 3 loader, 4 bench, 5 runtime (charged above), 6 other, 7 os */
    uint32_t self[BENCH_SAMPLER_TAGS];
    uint32_t inclusive[BENCH_SAMPLER_TAGS];
    uint32_t last_sample;  /* for counting a function once a sample */
} BenchSamplerFunction;

#define BENCH_SAMPLER_CLASSES 8

static const char *const bench_sampler_class_names[BENCH_SAMPLER_CLASSES] = {
    "renderer", "sdl", "driver", "loader", "bench", "runtime", "other", "os",
};

static int bench_sampler_classify(const char *module, const char *exe, const char *name) {
    if (_stricmp(module, exe) == 0) {
        if (strncmp(name, "btbh", 4) == 0) {
            return 0;
        }
        if (strncmp(name, "SDL", 3) == 0 || strncmp(name, "VULKAN_", 7) == 0 || strncmp(name, "METAL_", 6) == 0 ||
            strncmp(name, "D3D12_", 6) == 0) {
            return 1;
        }
        if (strncmp(name, "mem", 3) == 0 || strncmp(name, "str", 3) == 0 || name[0] == '_' || name[0] == '?' ||
            strncmp(name, "qsort", 5) == 0 || strncmp(name, "<unknown>", 9) == 0) {
            return 5;
        }
        return 4;
    }
    if (_stricmp(module, "vulkan-1.dll") == 0) {
        return 3;
    }
    if (_stricmp(module, "ucrtbase.dll") == 0 || _strnicmp(module, "vcruntime", 9) == 0 ||
        _strnicmp(module, "msvcp", 5) == 0 || _stricmp(module, "msvcrt.dll") == 0) {
        return 5;
    }
    if (_stricmp(module, "ntdll.dll") == 0 || _stricmp(module, "kernel32.dll") == 0 ||
        _stricmp(module, "kernelbase.dll") == 0 || _stricmp(module, "win32u.dll") == 0 ||
        _stricmp(module, "user32.dll") == 0 || _strnicmp(module, "gdi32", 5) == 0) {
        return 7;
    }
    if (module[0] == 0) {
        return 6;
    }
    return 2;
}

static uint64_t bench_sampler_key(uint64_t address) {
    DWORD64 image_base = 0u;
    PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(address, &image_base, NULL);
    return function != NULL ? image_base + function->BeginAddress : address;
}

/* Stops sampling, names the frames and prints the tables above; `labels` names the tags (NULL entries print the
   number). */
static void bench_sampler_report(const char *const *labels, uint32_t label_count) {
    InterlockedExchange(&bench_sampler_tag, -1);
    InterlockedExchange(&bench_sampler_stop, 1);
    if (bench_sampler_thread != NULL) {
        WaitForSingleObject(bench_sampler_thread, INFINITE);
    }
    HANDLE process = GetCurrentProcess();
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    if (!SymInitialize(process, NULL, TRUE)) {
        printf("SAMPLE note: SymInitialize failed (%lu); names will be missing\n", GetLastError());
    }
    char exe_path[MAX_PATH];
    GetModuleFileNameA(NULL, exe_path, MAX_PATH);
    const char *exe = strrchr(exe_path, '\\') != NULL ? strrchr(exe_path, '\\') + 1 : exe_path;
    const uint32_t capacity = 1u << 16u;
    BenchSamplerFunction *functions = (BenchSamplerFunction *)calloc(capacity, sizeof(BenchSamplerFunction));
    uint32_t *slots = (uint32_t *)calloc(capacity * 2u, sizeof(uint32_t));   /* index + 1, open addressing */
    uint32_t function_count = 0u;
    uint32_t totals[BENCH_SAMPLER_TAGS];
    uint32_t classes[BENCH_SAMPLER_TAGS][BENCH_SAMPLER_CLASSES];
    memset(totals, 0, sizeof(totals));
    memset(classes, 0, sizeof(classes));
    uint32_t sample = 0u;
    for (uint64_t at = 0u; at < (uint64_t)bench_sampler_used && functions != NULL && slots != NULL;) {
        const uint32_t tag = (uint32_t)(bench_sampler_words[at] >> 32u);
        const uint32_t depth = (uint32_t)(bench_sampler_words[at] & 0xffffffffu);
        const uint64_t *frames = &bench_sampler_words[at + 1u];
        at += 1u + depth;
        sample += 1u;
        totals[tag] += 1u;
        int charged = -1;
        for (uint32_t frame = 0u; frame < depth; ++frame) {
            const uint64_t key = bench_sampler_key(frames[frame]);
            uint32_t slot = (uint32_t)((key * 0x9E3779B97F4A7C15ull) >> 47u) & (capacity * 2u - 1u);
            while (slots[slot] != 0u && functions[slots[slot] - 1u].key != key) {
                slot = (slot + 1u) & (capacity * 2u - 1u);
            }
            if (slots[slot] == 0u) {
                if (function_count == capacity) {
                    break;
                }
                BenchSamplerFunction *added = &functions[function_count];
                added->key = key;
                added->last_sample = UINT32_MAX;
                char buffer[sizeof(SYMBOL_INFO) + 256];
                SYMBOL_INFO *symbol = (SYMBOL_INFO *)buffer;
                memset(buffer, 0, sizeof(buffer));
                symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
                symbol->MaxNameLen = 255;
                DWORD64 displacement = 0u;
                if (SymFromAddr(process, frames[frame], &displacement, symbol)) {
                    (void)snprintf(added->name, sizeof(added->name), "%s", symbol->Name);
                } else {
                    (void)snprintf(added->name, sizeof(added->name), "<unknown>");
                }
                HMODULE module = NULL;
                char module_path[MAX_PATH];
                module_path[0] = 0;
                if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)frames[frame], &module)) {
                    GetModuleFileNameA(module, module_path, MAX_PATH);
                }
                const char *base = strrchr(module_path, '\\') != NULL ? strrchr(module_path, '\\') + 1 : module_path;
                (void)snprintf(added->module, sizeof(added->module), "%s", base);
                if (added->module[0] != 0 && _stricmp(base, exe) != 0) {
                    /* Outside the executable (no PDB): the module's code by its offset, not the nearest export. */
                    (void)snprintf(added->name, sizeof(added->name), "%s+0x%llx", base,
                        (unsigned long long)(key - (uint64_t)(uintptr_t)module));
                }
                added->klass = bench_sampler_classify(added->module, exe, added->name);
                function_count += 1u;
                slots[slot] = function_count;
            }
            BenchSamplerFunction *function = &functions[slots[slot] - 1u];
            if (frame == 0u) {
                function->self[tag] += 1u;
            }
            if (function->last_sample != sample) {
                function->last_sample = sample;
                function->inclusive[tag] += 1u;
            }
            if (charged < 0 && function->klass != 5) {
                charged = function->klass;
            }
        }
        classes[tag][charged < 0 ? 6 : charged] += 1u;
    }
    /* A function's pieces (a cold part has unwind data of its own) under one name: summed into the first. */
    for (uint32_t index = 0u; index < function_count; ++index) {
        for (uint32_t first = 0u; first < index; ++first) {
            if (functions[first].klass >= 0 && strcmp(functions[first].name, functions[index].name) == 0 &&
                strcmp(functions[first].module, functions[index].module) == 0) {
                for (uint32_t tag = 0u; tag < BENCH_SAMPLER_TAGS; ++tag) {
                    functions[first].self[tag] += functions[index].self[tag];
                    functions[first].inclusive[tag] += functions[index].inclusive[tag];
                    functions[index].self[tag] = 0u;
                    functions[index].inclusive[tag] = 0u;
                }
                functions[index].klass = -1;
                break;
            }
        }
    }
    for (uint32_t tag = 0u; tag < BENCH_SAMPLER_TAGS; ++tag) {
        if (totals[tag] == 0u) {
            continue;
        }
        char fallback[16];
        (void)snprintf(fallback, sizeof(fallback), "%u", tag);
        const char *label = tag < label_count && labels[tag] != NULL ? labels[tag] : fallback;
        printf("SAMPLE total %s %u\n", label, totals[tag]);
        for (int klass = 0; klass < BENCH_SAMPLER_CLASSES; ++klass) {
            printf("SAMPLE class %s %s %u\n", label, bench_sampler_class_names[klass], classes[tag][klass]);
        }
        /* Modules by self samples. */
        for (uint32_t index = 0u; index < function_count; ++index) {
            const char *module = functions[index].module;
            bool seen = false;
            for (uint32_t before = 0u; before < index && !seen; ++before) {
                seen = strcmp(functions[before].module, module) == 0;
            }
            if (seen) {
                continue;
            }
            uint32_t count = 0u;
            for (uint32_t other = index; other < function_count; ++other) {
                if (strcmp(functions[other].module, module) == 0) {
                    count += functions[other].self[tag];
                }
            }
            if (count > 0u) {
                printf("SAMPLE module %s %s %u\n", label, module[0] != 0 ? module : "<none>", count);
            }
        }
        for (int pass = 0; pass < 2; ++pass) {
            bool *printed = (bool *)calloc(function_count + 1u, sizeof(bool));
            for (int rank = 0; rank < BENCH_SAMPLER_TOP && printed != NULL; ++rank) {
                uint32_t best = UINT32_MAX;
                uint32_t best_count = 0u;
                for (uint32_t index = 0u; index < function_count; ++index) {
                    const uint32_t count = pass == 0 ? functions[index].self[tag] : functions[index].inclusive[tag];
                    if (!printed[index] && count > best_count) {
                        best = index;
                        best_count = count;
                    }
                }
                if (best == UINT32_MAX) {
                    break;
                }
                printed[best] = true;
                printf("SAMPLE %s %s %u %s [%s, %s]\n", pass == 0 ? "self" : "incl", label, best_count,
                    functions[best].name, functions[best].module, bench_sampler_class_names[functions[best].klass]);
            }
            free(printed);
        }
    }
    if (bench_sampler_dropped > 0u) {
        printf("SAMPLE note: %u samples dropped (buffer full)\n", bench_sampler_dropped);
    }
    free(functions);
    free(slots);
    free(bench_sampler_words);
    bench_sampler_words = NULL;
    SymCleanup(process);
}

#else

static bool bench_sampler_start(uint32_t hz) {
    (void)hz;
    return false;
}

static void bench_sampler_set_tag(int tag) {
    (void)tag;
}

static void bench_sampler_report(const char *const *labels, uint32_t label_count) {
    (void)labels;
    (void)label_count;
}

#endif

#endif
