/* Round 11 (diagnostic build, branch diag/start-bodies-round11): the load calls' time breakdown
 * (BTBH_GPU_DIAG_LOAD_TIMES), the parallel decode (BTBH_GPU_DIAG_DECODE_THREADS, with BTBH_GPU_DIAG_DECODE_PREFETCH)
 * and the ORM pair's single decode (BTBH_GPU_DIAG_DECODE_PAIR), for Be The Bullet Hell v2's bodies (BodyLibrary::load).
 *
 * The smoke (CTest; hidden windows). Its files go to BTBH_R11_SMOKE_DIR (default r11-smoke beside the executable): copies
 * of the fixtures' placeholder.png (1024 x 1024), sdf_terrain/crater.png (160 x 160) and emission-blue.png, a file that
 * is no image, and glTF models on them (written by the smoke). Each configuration of the switches loads, in a fresh
 * window, the same sequence of 13 calls with BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES (and some without it, or
 * ignoring the textures): models sharing images across calls, an ORM whose occlusion and metallic-roughness are one
 * image (external, two spellings of one, embedded), the fixtures' nested model, then models that fail (an image that
 * doesn't decode, one that isn't there, the same as an ORM's source, a corrupt embedded image). The checks against the
 * run with every switch unset:
 * - every material slot's texture: the same sharing (which slots hold one texture), size, mips, format and texels (every
 *   level read back), byte for byte;
 * - every failure's message, the same;
 * - the window's textures back to where they were once the models are destroyed (no leak, nothing freed twice);
 * - with the load times on: the second model, whose every image the first loaded, decodes nothing (the share cache spans
 *   calls); BTBH_GPU_DIAG_DECODE_PAIR=1 decodes 4 images fewer than without it (the pairs above).
 * The configurations: unset; the load times at 1 and 2; 1, 2, 4 and 6 decode threads; 4 with the prefetch; the pair;
 * 4 threads and the pair; 4 threads without the load times; a refused value ("x").
 *
 * BTBH_R11_MODE=bench BTBH_R11_LIST=<file>: v2's BodyLibrary::load (a line a call: "model <path>", "animations <path>",
 * "texture_srgb_clamp <path>", "texture_linear_clamp <path>"; round11/glb_refs.py writes it) on one device and window as
 * v2 makes them (no debug mode, a 128 MB staging budget), BTBH_R11_PASSES times (default 2: the first is cold, the first
 * loads in the process; then everything is destroyed, the share cache emptied, and loaded again): a line a pass, "R11_BENCH
 * pass=<p> calls=<n> total_ms=... models_ms=... animations_ms=... textures_ms=... settle_ms=... threads=... prefetch=...
 * pair=...", and with BTBH_GPU_DIAG_LOAD_TIMES the breakdown after each pass. BTBH_R11_PER_CALL=1 adds a line a call.
 * BTBH_R11_MODE=texels: the same calls once, then a line a texture of every model's material slots and every texture
 * call: its sharing, size, mips, format and a hash of every level read back (round11/texels_compare.py compares runs).
 * Both read v2's files where they are and write nothing there.
 *
 * It needs a GPU; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_timer.h>

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMOKE_SKIP 77
#define MAX_SLOTS 4096u
#define MAX_FAILS 16u
#define MAX_CALLS 1024u
#define PATH_CAPACITY 1024u

#if defined(__APPLE__)
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

static int failures;

#define CHECK(condition, ...)                                                                                          \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "FAILED %s:%d: ", __FILE__, __LINE__);                                                    \
            fprintf(stderr, __VA_ARGS__);                                                                              \
            fprintf(stderr, "\n");                                                                                     \
            failures += 1;                                                                                             \
        }                                                                                                              \
    } while (0)

static void set_switch(const char *name, const char *value) {
    if (value == NULL) {
        (void)SDL_unsetenv_unsafe(name);
    } else {
        (void)SDL_setenv_unsafe(name, value, 1);
    }
}

static void unset_switches(void) {
    set_switch("BTBH_GPU_DIAG_LOAD_TIMES", NULL);
    set_switch("BTBH_GPU_DIAG_DECODE_THREADS", NULL);
    set_switch("BTBH_GPU_DIAG_DECODE_PREFETCH", NULL);
    set_switch("BTBH_GPU_DIAG_DECODE_PAIR", NULL);
}

static uint64_t fnv1a(uint64_t hash, const uint8_t *bytes, size_t size) {
    for (size_t index = 0u; index < size; ++index) {
        hash ^= bytes[index];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

/* Every level of a 2D texture read back, hashed (FNV-1a 64 over the levels in order). */
static uint64_t texture_hash(BTBHGPUWindow *window, const BTBHGPUTexture *texture) {
    SDL_GPUDevice *device = window->device->gpu;
    uint64_t hash = UINT64_C(14695981039346656037);
    for (uint32_t level = 0u; level < texture->mip_count; ++level) {
        const uint32_t w = SDL_max(texture->width >> level, 1u);
        const uint32_t h = SDL_max(texture->height >> level, 1u);
        const uint32_t texel_bytes = SDL_GPUTextureFormatTexelBlockSize(texture->format);
        const uint32_t bytes = w * h * texel_bytes;
        SDL_GPUTransferBufferCreateInfo info;
        SDL_zero(info);
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = bytes;
        SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &info);
        assert(transfer != NULL);
        SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
        assert(command != NULL);
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
        SDL_GPUTextureRegion source;
        SDL_zero(source);
        source.texture = texture->texture;
        source.mip_level = level;
        source.w = w;
        source.h = h;
        source.d = 1u;
        SDL_GPUTextureTransferInfo destination;
        SDL_zero(destination);
        destination.transfer_buffer = transfer;
        destination.pixels_per_row = w;
        destination.rows_per_layer = h;
        SDL_DownloadFromGPUTexture(copy, &source, &destination);
        SDL_EndGPUCopyPass(copy);
        SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
        assert(fence != NULL);
        assert(SDL_WaitForGPUFences(device, true, &fence, 1u));
        SDL_ReleaseGPUFence(device, fence);
        const uint8_t *texels = (const uint8_t *)SDL_MapGPUTransferBuffer(device, transfer, false);
        assert(texels != NULL);
        hash = fnv1a(hash, texels, bytes);
        SDL_UnmapGPUTransferBuffer(device, transfer);
        SDL_ReleaseGPUTransferBuffer(device, transfer);
    }
    return hash;
}

static uint32_t texture_count(const BTBHGPUWindow *window) {
    uint32_t count = 0u;
    for (const BTBHGPUTexture *texture = window->texture_head; texture != NULL; texture = texture->next) {
        count += 1u;
    }
    return count;
}

static BTBHGPUDevice *open_device(uint8_t debug_mode) {
    const BTBHGPUDeviceDescriptor descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = debug_mode,
    };
    BTBHGPUDeviceReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&descriptor, &report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", report.message);
    }
    return device;
}

static BTBHGPUWindow *open_window(BTBHGPUDevice *device) {
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH bodies Round 11 smoke",
        .width = 64,
        .height = 64,
        .hidden = 1,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUWindow *window = btbh_gpu_window_create(&descriptor, &report);
    assert(window != NULL);
    assert(btbh_gpu_window_claim(device, window, &report) == BTBH_GPU_OK);
    return window;
}

/* The sum of the decodes counted so far (the calling thread's and the workers'), with the load times on. */
static uint64_t decodes_so_far(void) {
    BTBHGPULoadScope totals;
    SDL_zero(totals);
    btbh_gpu_load_times_totals(&totals, NULL, NULL, NULL);
    return totals.count[BTBH_GPU_LOAD_STEP_DECODE_PNG] + totals.count[BTBH_GPU_LOAD_STEP_DECODE_JPEG] +
        totals.count[BTBH_GPU_LOAD_STEP_DECODE_OTHER];
}

/* ------------------------------------------------------------------------------------------------- the smoke */

static char smoke_dir[PATH_CAPACITY];

static void smoke_path(char *out, const char *name) {
    (void)snprintf(out, PATH_CAPACITY, "%s/%s", smoke_dir, name);
}

static void copy_file(const char *from, const char *name) {
    size_t size = 0u;
    void *bytes = SDL_LoadFile(from, &size);
    assert(bytes != NULL);
    char to[PATH_CAPACITY];
    smoke_path(to, name);
    assert(SDL_SaveFile(to, bytes, size));
    SDL_free(bytes);
}

static void write_text(const char *name, const char *text) {
    char to[PATH_CAPACITY];
    smoke_path(to, name);
    assert(SDL_SaveFile(to, text, strlen(text)));
}

static char *base64(const uint8_t *bytes, size_t size) {
    static const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char *out = (char *)malloc((size + 2u) / 3u * 4u + 1u);
    assert(out != NULL);
    size_t used = 0u;
    for (size_t index = 0u; index < size; index += 3u) {
        const uint32_t a = bytes[index];
        const uint32_t b = index + 1u < size ? bytes[index + 1u] : 0u;
        const uint32_t c = index + 2u < size ? bytes[index + 2u] : 0u;
        const uint32_t triple = (a << 16) | (b << 8) | c;
        out[used++] = table[(triple >> 18) & 63u];
        out[used++] = table[(triple >> 12) & 63u];
        out[used++] = index + 1u < size ? table[(triple >> 6) & 63u] : '=';
        out[used++] = index + 2u < size ? table[triple & 63u] : '=';
    }
    out[used] = '\0';
    return out;
}

/* A triangle's glTF with `materials`, `textures` and `images` (JSON arrays' contents) and, optionally, a second buffer
   (base64) with its buffer views. */
static void write_model(const char *name, const char *materials, const char *textures, const char *images,
    const char *extra_buffer, const char *extra_views) {
    static const char geometry[] =
        "AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAIA/AAABAAIA";
    const size_t capacity = 8192u + (extra_buffer != NULL ? strlen(extra_buffer) : 0u);
    char *text = (char *)malloc(capacity);
    assert(text != NULL);
    (void)snprintf(text, capacity,
        "{\n"
        "  \"asset\": {\"version\": \"2.0\"},\n"
        "  \"scene\": 0,\n"
        "  \"scenes\": [{\"nodes\": [0]}],\n"
        "  \"nodes\": [{\"mesh\": 0}],\n"
        "  \"meshes\": [{\"primitives\": [{\"attributes\": {\"POSITION\": 0}, \"indices\": 1, \"material\": 0}]}],\n"
        "  \"materials\": [%s],\n"
        "  \"textures\": [%s],\n"
        "  \"images\": [%s],\n"
        "  \"buffers\": [{\"byteLength\": 42, \"uri\": \"data:application/octet-stream;base64,%s\"}%s%s%s],\n"
        "  \"bufferViews\": [\n"
        "    {\"buffer\": 0, \"byteOffset\": 0, \"byteLength\": 36, \"target\": 34962},\n"
        "    {\"buffer\": 0, \"byteOffset\": 36, \"byteLength\": 6, \"target\": 34963}%s%s\n"
        "  ],\n"
        "  \"accessors\": [\n"
        "    {\"bufferView\": 0, \"componentType\": 5126, \"count\": 3, \"type\": \"VEC3\", \"min\": [0, 0, 0], "
        "\"max\": [1, 1, 1]},\n"
        "    {\"bufferView\": 1, \"componentType\": 5123, \"count\": 3, \"type\": \"SCALAR\", \"min\": [0], \"max\": [2]}\n"
        "  ]\n"
        "}\n",
        materials, textures, images, geometry,
        extra_buffer != NULL ? ", " : "", extra_buffer != NULL ? extra_buffer : "", "",
        extra_views != NULL ? ",\n    " : "", extra_views != NULL ? extra_views : "");
    write_text(name, text);
    free(text);
}

static void write_smoke_files(void) {
    char from[PATH_CAPACITY];
    (void)snprintf(from, sizeof(from), "%s/placeholder.png", BTBH_GPU_SMOKE_FIXTURE_DIR);
    copy_file(from, "a.png");
    (void)snprintf(from, sizeof(from), "%s/sdf_terrain/crater.png", BTBH_GPU_SMOKE_FIXTURE_DIR);
    copy_file(from, "b.png");
    (void)snprintf(from, sizeof(from), "%s/emission-blue.png", BTBH_GPU_SMOKE_FIXTURE_DIR);
    copy_file(from, "c.png");
    write_text("bad.png", "this is not an image, though its name says so; stb_image refuses it");
    char missing[PATH_CAPACITY];
    smoke_path(missing, "missing.png");
    (void)SDL_RemovePath(missing);

    /* m1: an albedo, an ORM, a normal and an emission over three images; then an ORM of one image twice. */
    write_model("m1.gltf",
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}, \"metallicRoughnessTexture\": {\"index\": 1}}, "
        "\"normalTexture\": {\"index\": 1}, \"emissiveTexture\": {\"index\": 2}, \"emissiveFactor\": [1, 1, 1]}, "
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 1}, \"metallicRoughnessTexture\": {\"index\": 0}}, "
        "\"occlusionTexture\": {\"index\": 0}}",
        "{\"source\": 0}, {\"source\": 1}, {\"source\": 2}",
        "{\"uri\": \"a.png\"}, {\"uri\": \"b.png\"}, {\"uri\": \"c.png\"}",
        NULL, NULL);
    /* m2: only what m1 made (the share cache's hits across calls). */
    write_model("m2.gltf",
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}, \"metallicRoughnessTexture\": {\"index\": 1}}, "
        "\"normalTexture\": {\"index\": 1}}",
        "{\"source\": 0}, {\"source\": 1}",
        "{\"uri\": \"./a.png\"}, {\"uri\": \"b.png\"}",
        NULL, NULL);
    /* m3: embedded images, an ORM of one of them twice (v2's cocoon). */
    size_t crater_size = 0u;
    size_t blue_size = 0u;
    (void)snprintf(from, sizeof(from), "%s/sdf_terrain/crater.png", BTBH_GPU_SMOKE_FIXTURE_DIR);
    uint8_t *crater = (uint8_t *)SDL_LoadFile(from, &crater_size);
    (void)snprintf(from, sizeof(from), "%s/emission-blue.png", BTBH_GPU_SMOKE_FIXTURE_DIR);
    uint8_t *blue = (uint8_t *)SDL_LoadFile(from, &blue_size);
    assert(crater != NULL && blue != NULL);
    uint8_t *both = (uint8_t *)malloc(crater_size + blue_size);
    assert(both != NULL);
    memcpy(both, crater, crater_size);
    memcpy(both + crater_size, blue, blue_size);
    char *encoded = base64(both, crater_size + blue_size);
    const size_t buffer_capacity = strlen(encoded) + 256u;
    char *buffer = (char *)malloc(buffer_capacity);
    char views[256];
    assert(buffer != NULL);
    (void)snprintf(buffer, buffer_capacity, "{\"byteLength\": %u, \"uri\": \"data:application/octet-stream;base64,%s\"}",
        (unsigned)(crater_size + blue_size), encoded);
    (void)snprintf(views, sizeof(views), "{\"buffer\": 1, \"byteOffset\": 0, \"byteLength\": %u}, "
        "{\"buffer\": 1, \"byteOffset\": %u, \"byteLength\": %u}", (unsigned)crater_size, (unsigned)crater_size,
        (unsigned)blue_size);
    write_model("m3.gltf",
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 1}, \"metallicRoughnessTexture\": {\"index\": 0}}, "
        "\"occlusionTexture\": {\"index\": 0}, \"normalTexture\": {\"index\": 0}}",
        "{\"source\": 0}, {\"source\": 1}",
        "{\"bufferView\": 2, \"mimeType\": \"image/png\"}, {\"bufferView\": 3, \"mimeType\": \"image/png\"}",
        buffer, views);
    free(buffer);
    free(encoded);
    free(both);
    SDL_free(blue);
    SDL_free(crater);
    /* The failures: after an albedo and an ORM that load, a normal that doesn't decode, one that isn't there; an ORM's
       sources likewise. */
    write_model("bad_decode.gltf",
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}, \"metallicRoughnessTexture\": {\"index\": 1}}, "
        "\"normalTexture\": {\"index\": 2}}",
        "{\"source\": 0}, {\"source\": 1}, {\"source\": 2}",
        "{\"uri\": \"a.png\"}, {\"uri\": \"b.png\"}, {\"uri\": \"bad.png\"}",
        NULL, NULL);
    write_model("missing.gltf",
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}}, \"normalTexture\": {\"index\": 1}}",
        "{\"source\": 0}, {\"source\": 1}",
        "{\"uri\": \"c.png\"}, {\"uri\": \"missing.png\"}",
        NULL, NULL);
    write_model("bad_orm.gltf",
        "{\"pbrMetallicRoughness\": {\"metallicRoughnessTexture\": {\"index\": 0}}}",
        "{\"source\": 0}",
        "{\"uri\": \"bad.png\"}",
        NULL, NULL);
    write_model("missing_orm.gltf",
        "{\"pbrMetallicRoughness\": {\"metallicRoughnessTexture\": {\"index\": 1}}, \"occlusionTexture\": {\"index\": 0}}",
        "{\"source\": 0}, {\"source\": 1}",
        "{\"uri\": \"missing.png\"}, {\"uri\": \"b.png\"}",
        NULL, NULL);
}

typedef struct SlotDigest {
    int32_t same_as;     /* the first slot of the run with this texture; -1: its own; -2: none */
    uint32_t width;
    uint32_t height;
    uint32_t mips;
    uint32_t format;
    uint64_t hash;
} SlotDigest;

typedef struct RunDigest {
    SlotDigest slots[MAX_SLOTS];
    const BTBHGPUTexture *textures[MAX_SLOTS];
    uint32_t slot_count;
    char messages[MAX_FAILS][256];
    uint32_t fail_count;
    uint64_t decodes;
    uint64_t second_model_decodes;
    bool timed;
} RunDigest;

typedef struct SmokeCall {
    const char *file;       /* in the smoke folder, or the fixtures' with a leading '@' */
    uint32_t flags;
    bool fails;
} SmokeCall;

static const SmokeCall smoke_calls[] = {
    { "m1.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, false },
    { "m2.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, false },
    { "@nested/shared-texture-material.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, false },
    { "@material-factor-triangle.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, false },
    { "m3.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, false },
    { "m1.gltf", 0u, false },
    { "m1.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES | BTBH_GPU_MODEL_IMPORT_IGNORE_MATERIAL_TEXTURES, false },
    { "bad_decode.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, true },
    { "missing.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, true },
    { "bad_orm.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, true },
    { "missing_orm.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, true },
    { "@corrupt-embedded-texture-triangle.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, true },
    { "bad_decode.gltf", 0u, true },
};

static void digest_slot(BTBHGPUWindow *window, RunDigest *run, const BTBHGPUTexture *texture) {
    assert(run->slot_count < MAX_SLOTS);
    SlotDigest *slot = &run->slots[run->slot_count];
    run->textures[run->slot_count] = texture;
    run->slot_count += 1u;
    memset(slot, 0, sizeof(*slot));
    if (texture == NULL) {
        slot->same_as = -2;
        return;
    }
    slot->same_as = -1;
    for (uint32_t index = 0u; index + 1u < run->slot_count; ++index) {
        if (run->textures[index] == texture) {
            *slot = run->slots[index];
            slot->same_as = run->slots[index].same_as >= 0 ? run->slots[index].same_as : (int32_t)index;
            return;
        }
    }
    slot->width = texture->width;
    slot->height = texture->height;
    slot->mips = texture->mip_count;
    slot->format = (uint32_t)texture->format;
    slot->hash = texture_hash(window, texture);
}

static void run_smoke_config(BTBHGPUDevice *device, const char *label, RunDigest *run) {
    memset(run, 0, sizeof(*run));
    const char *timed = SDL_getenv("BTBH_GPU_DIAG_LOAD_TIMES");
    run->timed = timed != NULL && timed[0] != '\0' && strcmp(timed, "0") != 0;
    btbh_gpu_load_times_forget();
    BTBHGPUWindow *window = open_window(device);
    const uint32_t baseline = texture_count(window);
    BTBHGPUModel *models[SDL_arraysize(smoke_calls)];
    memset(models, 0, sizeof(models));
    for (uint32_t call = 0u; call < (uint32_t)SDL_arraysize(smoke_calls); ++call) {
        char path[PATH_CAPACITY];
        if (smoke_calls[call].file[0] == '@') {
            (void)snprintf(path, sizeof(path), "%s/%s", BTBH_GPU_SMOKE_FIXTURE_DIR, smoke_calls[call].file + 1);
        } else {
            smoke_path(path, smoke_calls[call].file);
        }
        const uint64_t before = decodes_so_far();
        BTBHGPUModelReport report;
        memset(&report, 0, sizeof(report));
        models[call] = btbh_gpu_window_model_load_ex(window, path, smoke_calls[call].flags, &report);
        if (call == 1u) {
            run->second_model_decodes = decodes_so_far() - before;
        }
        if (smoke_calls[call].fails) {
            CHECK(models[call] == NULL, "%s: %s should fail", label, smoke_calls[call].file);
            assert(run->fail_count < MAX_FAILS);
            (void)snprintf(run->messages[run->fail_count++], sizeof(run->messages[0]), "%s", report.message);
        } else {
            CHECK(models[call] != NULL, "%s: %s failed: %s", label, smoke_calls[call].file, report.message);
        }
    }
    run->decodes = decodes_so_far();
    /* The second model's slots are the first's (the share cache across calls). */
    if (models[0] != NULL && models[1] != NULL) {
        BTBHGPUModelMaterialInfo first;
        BTBHGPUModelMaterialInfo second;
        assert(btbh_gpu_model_material_info(models[0], 1u, &first) == BTBH_GPU_OK);
        assert(btbh_gpu_model_material_info(models[1], 1u, &second) == BTBH_GPU_OK);
        CHECK(first.albedo_texture == second.albedo_texture && first.normal_texture == second.normal_texture &&
            first.orm_texture == second.orm_texture, "%s: m2's textures aren't m1's", label);
    }
    for (uint32_t call = 0u; call < (uint32_t)SDL_arraysize(smoke_calls); ++call) {
        if (models[call] == NULL) {
            continue;
        }
        BTBHGPUModelReport report;
        memset(&report, 0, sizeof(report));
        const uint32_t materials = models[call]->material_count;
        for (uint32_t slot = 0u; slot < materials; ++slot) {
            BTBHGPUModelMaterialInfo info;
            assert(btbh_gpu_model_material_info(models[call], slot, &info) == BTBH_GPU_OK);
            digest_slot(window, run, info.albedo_texture);
            digest_slot(window, run, info.orm_texture);
            digest_slot(window, run, info.normal_texture);
            digest_slot(window, run, info.emission_texture);
        }
    }
    for (uint32_t call = 0u; call < (uint32_t)SDL_arraysize(smoke_calls); ++call) {
        btbh_gpu_model_destroy(models[call]);
    }
    CHECK(texture_count(window) == baseline, "%s: %u textures left after the models' destroys (%u before)", label,
        texture_count(window), baseline);
    CHECK(window->model_texture_share_head == NULL, "%s: shares left", label);
    btbh_gpu_window_destroy(window);
    printf("R11_SMOKE %s: %u slots, %u failures, decodes %llu (the second model %llu)\n", label, run->slot_count,
        run->fail_count, (unsigned long long)run->decodes, (unsigned long long)run->second_model_decodes);
}

static void compare_runs(const char *label, const RunDigest *base, const RunDigest *run) {
    CHECK(base->slot_count == run->slot_count, "%s: %u slots, unset %u", label, run->slot_count, base->slot_count);
    for (uint32_t index = 0u; index < SDL_min(base->slot_count, run->slot_count); ++index) {
        const SlotDigest *a = &base->slots[index];
        const SlotDigest *b = &run->slots[index];
        CHECK(a->same_as == b->same_as && a->width == b->width && a->height == b->height && a->mips == b->mips &&
            a->format == b->format && a->hash == b->hash,
            "%s: slot %u differs: shared %d/%d, %ux%u/%ux%u, mips %u/%u, format %u/%u, hash %016llx/%016llx", label,
            index, a->same_as, b->same_as, a->width, a->height, b->width, b->height, a->mips, b->mips, a->format,
            b->format, (unsigned long long)a->hash, (unsigned long long)b->hash);
    }
    CHECK(base->fail_count == run->fail_count, "%s: %u failures, unset %u", label, run->fail_count, base->fail_count);
    for (uint32_t index = 0u; index < SDL_min(base->fail_count, run->fail_count); ++index) {
        CHECK(strcmp(base->messages[index], run->messages[index]) == 0, "%s: failure %u: \"%s\", unset \"%s\"", label,
            index, run->messages[index], base->messages[index]);
    }
    if (run->timed) {
        CHECK(run->second_model_decodes == 0u, "%s: the second model decoded %llu images (the share cache should give "
            "every one)", label, (unsigned long long)run->second_model_decodes);
    }
}

/* The batch's measurement entry point (btbh_gpu_window_models_load_batch_test) on the first 5 calls (all with sharing):
   the unset run's textures for them, its first slots. */
static void run_batch_config(BTBHGPUDevice *device, const RunDigest *base) {
    static RunDigest run;
    memset(&run, 0, sizeof(run));
    BTBHGPUWindow *window = open_window(device);
    const uint32_t baseline = texture_count(window);
    char paths[5][PATH_CAPACITY];
    const char *list[5];
    for (uint32_t call = 0u; call < 5u; ++call) {
        assert(smoke_calls[call].flags == BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES);
        if (smoke_calls[call].file[0] == '@') {
            (void)snprintf(paths[call], sizeof(paths[call]), "%s/%s", BTBH_GPU_SMOKE_FIXTURE_DIR,
                smoke_calls[call].file + 1);
        } else {
            smoke_path(paths[call], smoke_calls[call].file);
        }
        list[call] = paths[call];
    }
    BTBHGPUModel *models[5];
    BTBHGPUModelReport reports[5];
    memset(reports, 0, sizeof(reports));
    btbh_gpu_window_models_load_batch_test(window, list, 5u, BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, 4u, models,
        reports);
    for (uint32_t call = 0u; call < 5u; ++call) {
        CHECK(models[call] != NULL, "batch: %s failed: %s", smoke_calls[call].file, reports[call].message);
        if (models[call] == NULL) {
            continue;
        }
        for (uint32_t slot = 0u; slot < models[call]->material_count; ++slot) {
            BTBHGPUModelMaterialInfo info;
            assert(btbh_gpu_model_material_info(models[call], slot, &info) == BTBH_GPU_OK);
            digest_slot(window, &run, info.albedo_texture);
            digest_slot(window, &run, info.orm_texture);
            digest_slot(window, &run, info.normal_texture);
            digest_slot(window, &run, info.emission_texture);
        }
    }
    CHECK(run.slot_count <= base->slot_count, "batch: %u slots", run.slot_count);
    for (uint32_t index = 0u; index < SDL_min(run.slot_count, base->slot_count); ++index) {
        const SlotDigest *a = &base->slots[index];
        const SlotDigest *b = &run.slots[index];
        CHECK(a->same_as == b->same_as && a->width == b->width && a->height == b->height && a->mips == b->mips &&
            a->format == b->format && a->hash == b->hash, "batch: slot %u differs (hash %016llx/%016llx)", index,
            (unsigned long long)a->hash, (unsigned long long)b->hash);
    }
    for (uint32_t call = 0u; call < 5u; ++call) {
        btbh_gpu_model_destroy(models[call]);
    }
    CHECK(texture_count(window) == baseline, "batch: %u textures left (%u before)", texture_count(window), baseline);
    btbh_gpu_window_destroy(window);
    printf("R11_SMOKE batch (4 threads, the first 5 models): %u slots as unset's\n", run.slot_count);
}

static int run_smoke(void) {
    const char *dir = SDL_getenv("BTBH_R11_SMOKE_DIR");
    if (dir != NULL && dir[0] != '\0') {
        (void)snprintf(smoke_dir, sizeof(smoke_dir), "%s", dir);
    } else {
        const char *base = SDL_GetBasePath();
        (void)snprintf(smoke_dir, sizeof(smoke_dir), "%sr11-smoke", base != NULL ? base : "./");
    }
    (void)SDL_CreateDirectory(smoke_dir);
    write_smoke_files();
    unset_switches();
    BTBHGPUDevice *device = open_device(1u);
    if (device == NULL) {
        return SMOKE_SKIP;
    }
    static RunDigest base;
    static RunDigest run;
    run_smoke_config(device, "unset", &base);
    printf("R11_SMOKE unset failures:");
    for (uint32_t index = 0u; index < base.fail_count; ++index) {
        printf(" [%s]", base.messages[index]);
    }
    printf("\n");
    CHECK(base.fail_count == 6u, "unset: %u failures, 6 expected", base.fail_count);
    CHECK(strcmp(base.messages[2], "Could not decode glTF texture for ORM composition") == 0, "bad_orm: \"%s\"",
        base.messages[2]);
    CHECK(strcmp(base.messages[3], "Could not read external glTF texture") == 0, "missing_orm: \"%s\"",
        base.messages[3]);

    typedef struct Config {
        const char *label;
        const char *times;
        const char *threads;
        const char *prefetch;
        const char *pair;
    } Config;
    static const Config configs[] = {
        { "times=1", "1", NULL, NULL, NULL },
        { "times=2", "2", NULL, NULL, NULL },
        { "threads=1", "1", "1", NULL, NULL },
        { "threads=2", "1", "2", NULL, NULL },
        { "threads=4", "1", "4", NULL, NULL },
        { "threads=6", "1", "6", NULL, NULL },
        { "threads=4 prefetch", "1", "4", "1", NULL },
        { "pair", "1", NULL, NULL, "1" },
        { "threads=4 pair", "1", "4", NULL, "1" },
        { "threads=4 untimed", NULL, "4", NULL, NULL },
        { "threads=x", "1", " x\r\n", NULL, NULL },
    };
    uint64_t timed_decodes = 0u;
    for (uint32_t index = 0u; index < (uint32_t)SDL_arraysize(configs); ++index) {
        const Config *config = &configs[index];
        unset_switches();
        set_switch("BTBH_GPU_DIAG_LOAD_TIMES", config->times);
        set_switch("BTBH_GPU_DIAG_DECODE_THREADS", config->threads);
        set_switch("BTBH_GPU_DIAG_DECODE_PREFETCH", config->prefetch);
        set_switch("BTBH_GPU_DIAG_DECODE_PAIR", config->pair);
        run_smoke_config(device, config->label, &run);
        compare_runs(config->label, &base, &run);
        if (strcmp(config->label, "times=1") == 0) {
            timed_decodes = run.decodes;
        } else if (strcmp(config->label, "pair") == 0) {
            CHECK(run.decodes + 4u == timed_decodes, "pair: %llu decodes, %llu without it (4 fewer expected)",
                (unsigned long long)run.decodes, (unsigned long long)timed_decodes);
        } else if (strcmp(config->label, "threads=x") == 0) {
            CHECK(run.decodes == timed_decodes, "threads=x: %llu decodes, %llu inline", (unsigned long long)run.decodes,
                (unsigned long long)timed_decodes);
        }
        btbh_gpu_load_times_report(false);
    }
    unset_switches();
    run_batch_config(device, &base);
    btbh_gpu_device_destroy(device);
    if (failures != 0) {
        fprintf(stderr, "bodies Round 11 smoke: %d checks failed\n", failures);
        return 1;
    }
    printf("bodies Round 11 smoke passed\n");
    return 0;
}

/* ---------------------------------------------------------------------------------------- v2's calls: bench, texels */

typedef enum CallKind {
    CALL_MODEL = 0,
    CALL_ANIMATIONS,
    CALL_TEXTURE_SRGB_CLAMP,
    CALL_TEXTURE_LINEAR_CLAMP
} CallKind;

typedef struct Call {
    CallKind kind;
    char *path;
    BTBHGPUModel *model;
    BTBHGPUAnimationLibrary *library;
    BTBHGPUTexture *texture;
    double ms;
} Call;

static Call calls[MAX_CALLS];
static uint32_t call_count;

static void read_calls(const char *list) {
    size_t size = 0u;
    char *text = (char *)SDL_LoadFile(list, &size);
    if (text == NULL) {
        fprintf(stderr, "BTBH_R11_LIST %s: %s\n", list, SDL_GetError());
        exit(2);
    }
    char *line = text;
    while (line != NULL && *line != '\0' && call_count < MAX_CALLS) {
        char *end = strchr(line, '\n');
        if (end != NULL) {
            *end = '\0';
        }
        size_t length = strlen(line);
        while (length > 0u && (line[length - 1u] == '\r' || line[length - 1u] == ' ')) {
            line[--length] = '\0';
        }
        char *space = strchr(line, ' ');
        if (space != NULL) {
            *space = '\0';
            Call *call = &calls[call_count];
            memset(call, 0, sizeof(*call));
            if (strcmp(line, "model") == 0) {
                call->kind = CALL_MODEL;
            } else if (strcmp(line, "animations") == 0) {
                call->kind = CALL_ANIMATIONS;
            } else if (strcmp(line, "texture_srgb_clamp") == 0) {
                call->kind = CALL_TEXTURE_SRGB_CLAMP;
            } else if (strcmp(line, "texture_linear_clamp") == 0) {
                call->kind = CALL_TEXTURE_LINEAR_CLAMP;
            } else {
                fprintf(stderr, "BTBH_R11_LIST: unknown call %s\n", line);
                exit(2);
            }
            const size_t path_length = strlen(space + 1);
            call->path = (char *)malloc(path_length + 1u);
            assert(call->path != NULL);
            memcpy(call->path, space + 1, path_length + 1u);
            call_count += 1u;
        }
        line = end != NULL ? end + 1 : NULL;
    }
    SDL_free(text);
}

/* BTBH_R11_BATCH=<threads>: the models through btbh_gpu_window_models_load_batch_test first (all of them, in order),
   then the other calls in theirs. */
static uint32_t batch_threads(void) {
    const char *value = SDL_getenv("BTBH_R11_BATCH");
    return value != NULL && atoi(value) > 0 ? (uint32_t)atoi(value) : 0u;
}

static bool run_batch(BTBHGPUWindow *window, uint32_t threads, double totals[4]) {
    static const char *paths[MAX_CALLS];
    static BTBHGPUModel *models[MAX_CALLS];
    static BTBHGPUModelReport reports[MAX_CALLS];
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < call_count; ++index) {
        if (calls[index].kind == CALL_MODEL) {
            paths[count++] = calls[index].path;
        }
    }
    memset(reports, 0, sizeof(reports));
    const uint64_t started = SDL_GetTicksNS();
    btbh_gpu_window_models_load_batch_test(window, paths, count, BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES,
        threads, models, reports);
    const double ms = (double)(SDL_GetTicksNS() - started) / 1000000.0;
    totals[0] += ms;
    totals[3] += ms;
    bool ok = true;
    count = 0u;
    for (uint32_t index = 0u; index < call_count; ++index) {
        if (calls[index].kind == CALL_MODEL) {
            calls[index].model = models[count];
            calls[index].ms = count == 0u ? ms : 0.0;
            if (models[count] == NULL) {
                fprintf(stderr, "model %s: %s\n", calls[index].path, reports[count].message);
                ok = false;
            }
            count += 1u;
        }
    }
    return ok;
}

/* One pass of the calls, as v2 makes them; false when one failed. */
static bool run_calls(BTBHGPUWindow *window, double totals[4]) {
    bool ok = true;
    const uint32_t batch = batch_threads();
    if (batch > 0u) {
        ok = run_batch(window, batch, totals);
    }
    for (uint32_t index = 0u; index < call_count; ++index) {
        Call *call = &calls[index];
        if (batch > 0u && call->kind == CALL_MODEL) {
            continue;
        }
        const uint64_t started = SDL_GetTicksNS();
        if (call->kind == CALL_MODEL) {
            BTBHGPUModelReport report;
            memset(&report, 0, sizeof(report));
            call->model = btbh_gpu_window_model_load_ex(window, call->path,
                BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, &report);
            if (call->model == NULL) {
                fprintf(stderr, "model %s: %s\n", call->path, report.message);
                ok = false;
            }
        } else if (call->kind == CALL_ANIMATIONS) {
            BTBHGPUAnimationLibraryReport report;
            memset(&report, 0, sizeof(report));
            call->library = btbh_gpu_animation_library_load(call->path, &report);
            if (call->library == NULL) {
                fprintf(stderr, "animations %s: %s\n", call->path, report.message);
                ok = false;
            }
        } else {
            BTBHGPUTextureReport report;
            memset(&report, 0, sizeof(report));
            call->texture = btbh_gpu_window_texture_load_ex(window, call->path, 1u, BTBH_GPU_TEXTURE_FILTER_TRILINEAR,
                BTBH_GPU_TEXTURE_WRAP_CLAMP,
                call->kind == CALL_TEXTURE_SRGB_CLAMP ? BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB
                                                      : BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
                &report);
            if (call->texture == NULL) {
                fprintf(stderr, "texture %s: %s\n", call->path, report.message);
                ok = false;
            }
        }
        call->ms = (double)(SDL_GetTicksNS() - started) / 1000000.0;
        totals[call->kind == CALL_MODEL ? 0 : call->kind == CALL_ANIMATIONS ? 1 : 2] += call->ms;
        totals[3] += call->ms;
    }
    return ok;
}

static void free_calls(void) {
    for (uint32_t index = 0u; index < call_count; ++index) {
        btbh_gpu_model_destroy(calls[index].model);
        btbh_gpu_animation_library_destroy(calls[index].library);
        btbh_gpu_texture_destroy(calls[index].texture);
        calls[index].model = NULL;
        calls[index].library = NULL;
        calls[index].texture = NULL;
    }
}

static const char *switch_value(const char *name) {
    const char *value = SDL_getenv(name);
    return value != NULL && value[0] != '\0' ? value : "-";
}

static int run_v2(bool texels) {
    const char *list = SDL_getenv("BTBH_R11_LIST");
    if (list == NULL || list[0] == '\0') {
        fprintf(stderr, "BTBH_R11_LIST is not set\n");
        return 2;
    }
    read_calls(list);
    const uint64_t device_started = SDL_GetTicksNS();
    BTBHGPUDevice *device = open_device(0u);
    if (device == NULL) {
        return SMOKE_SKIP;
    }
    /* (v2's: gpu.rs UPLOAD_BUDGET_MB.) */
    (void)btbh_gpu_device_set_upload_staging_budget(device, 128u << 20);
    BTBHGPUWindow *window = open_window(device);
    const double device_ms = (double)(SDL_GetTicksNS() - device_started) / 1000000.0;
    const char *passes_value = SDL_getenv("BTBH_R11_PASSES");
    const int passes = texels ? 1 : (passes_value != NULL && atoi(passes_value) > 0 ? atoi(passes_value) : 2);
    const char *per_call = SDL_getenv("BTBH_R11_PER_CALL");
    int result = 0;
    for (int pass = 1; pass <= passes; ++pass) {
        double totals[4] = { 0.0, 0.0, 0.0, 0.0 };
        /* (Each pass's sums and decoded sources on their own.) */
        btbh_gpu_load_times_forget();
        const bool ok = run_calls(window, totals);
        const uint64_t settle_started = SDL_GetTicksNS();
        btbh_gpu_upload_batch_flush(window->device->gpu, BTBH_GPU_UPLOAD_FLUSH_WAIT);
        (void)SDL_WaitForGPUIdle(window->device->gpu);
        const double settle_ms = (double)(SDL_GetTicksNS() - settle_started) / 1000000.0;
        printf("R11_BENCH pass=%d calls=%u total_ms=%.1f models_ms=%.1f animations_ms=%.1f textures_ms=%.1f "
               "settle_ms=%.1f device_ms=%.1f threads=%s prefetch=%s pair=%s batch=%s times=%s ok=%d\n", pass,
            (unsigned)call_count, totals[3], totals[0], totals[1], totals[2], settle_ms, device_ms,
            switch_value("BTBH_GPU_DIAG_DECODE_THREADS"), switch_value("BTBH_GPU_DIAG_DECODE_PREFETCH"),
            switch_value("BTBH_GPU_DIAG_DECODE_PAIR"), switch_value("BTBH_R11_BATCH"),
            switch_value("BTBH_GPU_DIAG_LOAD_TIMES"), ok ? 1 : 0);
        if (per_call != NULL && strcmp(per_call, "1") == 0) {
            for (uint32_t index = 0u; index < call_count; ++index) {
                printf("R11_CALL pass=%d %u %s %.3f %s\n", pass, (unsigned)index,
                    calls[index].kind == CALL_MODEL ? "model" : calls[index].kind == CALL_ANIMATIONS ? "animations"
                                                                                                    : "texture",
                    calls[index].ms, calls[index].path);
            }
        }
        (void)fflush(stdout);
        btbh_gpu_load_times_report(false);
        if (!ok) {
            result = 1;
        }
        if (texels) {
            static RunDigest digest;
            memset(&digest, 0, sizeof(digest));
            for (uint32_t index = 0u; index < call_count; ++index) {
                if (calls[index].model != NULL) {
                    for (uint32_t slot = 0u; slot < calls[index].model->material_count; ++slot) {
                        BTBHGPUModelMaterialInfo info;
                        assert(btbh_gpu_model_material_info(calls[index].model, slot, &info) == BTBH_GPU_OK);
                        const BTBHGPUTexture *roles[4] = { info.albedo_texture, info.orm_texture, info.normal_texture,
                            info.emission_texture };
                        static const char *const names[4] = { "albedo", "orm", "normal", "emission" };
                        for (uint32_t role = 0u; role < 4u; ++role) {
                            digest_slot(window, &digest, roles[role]);
                            const SlotDigest *d = &digest.slots[digest.slot_count - 1u];
                            printf("R11_TEX %u %u %s same=%d %ux%u mips=%u format=%u hash=%016llx %s\n",
                                (unsigned)index, (unsigned)slot, names[role], d->same_as, d->width, d->height, d->mips,
                                d->format, (unsigned long long)d->hash, calls[index].path);
                        }
                    }
                } else if (calls[index].texture != NULL) {
                    digest_slot(window, &digest, calls[index].texture);
                    const SlotDigest *d = &digest.slots[digest.slot_count - 1u];
                    printf("R11_TEX %u 0 texture same=%d %ux%u mips=%u format=%u hash=%016llx %s\n", (unsigned)index,
                        d->same_as, d->width, d->height, d->mips, d->format, (unsigned long long)d->hash,
                        calls[index].path);
                }
            }
        }
        free_calls();
    }
    btbh_gpu_window_destroy(window);
    btbh_gpu_device_destroy(device);
    for (uint32_t index = 0u; index < call_count; ++index) {
        free(calls[index].path);
    }
    return result;
}

int main(void) {
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    const char *mode = SDL_getenv("BTBH_R11_MODE");
    if (mode != NULL && strcmp(mode, "bench") == 0) {
        return run_v2(false);
    }
    if (mode != NULL && strcmp(mode, "texels") == 0) {
        return run_v2(true);
    }
    return run_smoke();
}
