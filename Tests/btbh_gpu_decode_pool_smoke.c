/* A model load's images decoded on worker threads, the ORM pair's single decode and the load log (since 0.27.0;
 * btbh_gpu_internal.h; Round 11's bodies smoke made a test of the release).
 *
 * The smoke (CTest; hidden windows). Its files go to BTBH_DECODE_SMOKE_DIR (default decode-pool-smoke beside the
 * executable): copies of the fixtures' placeholder.png (1024 x 1024), sdf_terrain/crater.png (160 x 160) and
 * emission-blue.png, a file that is no image, and glTF models on them (written by the smoke). Each configuration loads,
 * in a fresh window, the same 15 calls, most with BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES: models sharing images
 * across calls, an ORM whose occlusion and metallic-roughness are one image (external, by two spellings, embedded), the
 * fixtures' nested model, then models that fail (an image that doesn't decode, one that isn't there, the same as an
 * ORM's sources, a corrupt embedded image, a first slot that fails before embedded images queued after it). Against the
 * run with no decode workers (btbh_gpu_decode_test_set_threads(0): 0.26.1's inline reads and decodes):
 * - every material slot's texture: the same sharing (which slots hold one texture), size, mips, format and texels (every
 *   level read back), byte for byte;
 * - every failure's message, the same, and SDL_GetError() after it (cleared before each call), the same;
 * - the window's textures back to where they were once the models are destroyed (no leak, nothing freed twice);
 * - the decodes (the load log on): the second model, whose every image the first loaded, decodes nothing (the share
 *   cache spans calls); the ORMs of one image decode it once; with workers each source a model reads twice is decoded
 *   once.
 * The configurations: 1, 2 (the default), 4 and 8 workers with the load log at 1 and 2 and off; 2 workers with a
 * decoded-ahead bound of 1 byte (no worker decodes an image with a size: the calling thread decodes each use). The
 * bound (the 0.27.0 reviews): big.gltf, 18 images of 4 MiB each used twice, with 4 and 8 workers held to 1 byte,
 * 16 MiB, 32 MiB and the default 64 MiB: the pixels the load held and its runs in flight (each by its need: the output,
 * stb's working memory, the file) never passed the bound by more than two runs, each file was read whole once a run,
 * and the textures are the inline load's. The workers against the bound deterministically (the release check's fix):
 * the set's own calls with 1 worker and nothing taken until it settles, at 1 byte and at one held image and one run:
 * exactly the runs, give-backs and whole-file reads the bound allows. Nothing here depends on which thread gets a job
 * first: under load the calling thread may take every job before a worker wakes. A load that fails at its first slot with 16 images queued behind it
 * (fail_early.gltf): its leftovers cancelled, not decoded; its message and SDL_GetError() the inline load's. Then
 * three loads at once on two devices (two threads off the
 * devices' threads, and the main thread), every slot as the single-threaded run's; the pool's threads joined with the
 * last device and made again by the next load; BTBH_GPU_DECODE_THREADS's reading (a refused value takes the default).
 *
 * BTBH_DECODE_SMOKE_MODE=bench BTBH_DECODE_SMOKE_LIST=<file>: Be The Bullet Hell v2's BodyLibrary::load (a line a call:
 * "model <path>", "animations <path>", "texture_srgb_clamp <path>", "texture_linear_clamp <path>") on one device and
 * window as v2 makes them (no debug mode, a 128 MB staging budget), BTBH_DECODE_SMOKE_PASSES times (default 2: the first
 * is cold, the first loads in the process; then everything is destroyed and loaded again): a line a pass, "DECODE_BENCH
 * pass=<p> calls=<n> total_ms=... models_ms=... animations_ms=... textures_ms=... settle_ms=... threads=... log=...",
 * a "DECODE_POOL pass=<p> ..." line (the pool's counts since the process started: jobs, where they ran, given back and
 * waits for the bound, the most pixels a load held and had in flight), and with BTBH_GPU_LOG_LOADS the load log's lines
 * after each pass. BTBH_DECODE_SMOKE_MODE=texels: the same calls once,
 * then a line a texture of every model's material slots and every texture call ("DECODE_TEX": its sharing, size, mips,
 * format and a hash of every level read back) to compare runs with. Both read v2's files where they are, write nothing
 * there, and take BTBH_GPU_DECODE_THREADS and BTBH_GPU_LOG_LOADS from the environment as a host would.
 * BTBH_DECODE_SMOKE_MODE=hooks: the load log's hooks with the log off, ns a call (no GPU).
 *
 * It needs a GPU and a display; with no device or no window it is skipped (77). */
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

static SDL_AtomicInt failures;

#define CHECK(condition, ...)                                                                                          \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "FAILED %s:%d: ", __FILE__, __LINE__);                                                    \
            fprintf(stderr, __VA_ARGS__);                                                                              \
            fprintf(stderr, "\n");                                                                                     \
            (void)SDL_AddAtomicInt(&failures, 1);                                                                      \
        }                                                                                                              \
    } while (0)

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
        .title = "BTBH decode pool smoke",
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

/* The decodes counted so far (the calling thread's and the workers'), with the load log on; less, with `used`, those a
   worker made that their load never took (after its failure: how many depends on the workers' timing). */
static uint64_t decodes_so_far(bool used) {
    BTBHGPULoadScope totals;
    SDL_zero(totals);
    btbh_gpu_load_times_totals(&totals, NULL, NULL, NULL);
    const uint64_t decodes = totals.count[BTBH_GPU_LOAD_STEP_DECODE_PNG] + totals.count[BTBH_GPU_LOAD_STEP_DECODE_JPEG] +
        totals.count[BTBH_GPU_LOAD_STEP_DECODE_OTHER];
    return used ? decodes - totals.decode_unused : decodes;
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
        "  \"buffers\": [{\"byteLength\": 42, \"uri\": \"data:application/octet-stream;base64,%s\"}%s%s],\n"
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
        extra_buffer != NULL ? ", " : "", extra_buffer != NULL ? extra_buffer : "",
        extra_views != NULL ? ",\n    " : "", extra_views != NULL ? extra_views : "");
    write_text(name, text);
    free(text);
}

/* An embedded buffer (base64) of the given files' bytes, one after the other, and its buffer views (from index 2). */
static void embedded_buffer(const char *const *files, uint32_t count, char **buffer, char views[512]) {
    uint8_t *parts[4];
    size_t sizes[4];
    size_t total = 0u;
    assert(count <= 4u);
    for (uint32_t index = 0u; index < count; ++index) {
        char from[PATH_CAPACITY];
        if (files[index][0] == '@') {
            (void)snprintf(from, sizeof(from), "%s/%s", BTBH_GPU_SMOKE_FIXTURE_DIR, files[index] + 1);
            parts[index] = (uint8_t *)SDL_LoadFile(from, &sizes[index]);
        } else {
            /* (Not an image: its text.) */
            sizes[index] = strlen(files[index]);
            parts[index] = (uint8_t *)SDL_malloc(sizes[index]);
            assert(parts[index] != NULL);
            memcpy(parts[index], files[index], sizes[index]);
        }
        assert(parts[index] != NULL);
        total += sizes[index];
    }
    uint8_t *all = (uint8_t *)malloc(total);
    assert(all != NULL);
    size_t offset = 0u;
    size_t used = 0u;
    views[0] = '\0';
    for (uint32_t index = 0u; index < count; ++index) {
        memcpy(all + offset, parts[index], sizes[index]);
        const int wrote = snprintf(views + used, 512u - used, "%s{\"buffer\": 1, \"byteOffset\": %u, \"byteLength\": %u}",
            index > 0u ? ", " : "", (unsigned)offset, (unsigned)sizes[index]);
        assert(wrote > 0 && used + (size_t)wrote < 512u);
        used += (size_t)wrote;
        offset += sizes[index];
        SDL_free(parts[index]);
    }
    char *encoded = base64(all, total);
    const size_t capacity = strlen(encoded) + 256u;
    *buffer = (char *)malloc(capacity);
    assert(*buffer != NULL);
    (void)snprintf(*buffer, capacity, "{\"byteLength\": %u, \"uri\": \"data:application/octet-stream;base64,%s\"}",
        (unsigned)total, encoded);
    free(encoded);
    free(all);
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
    /* m4: an ORM of one file by two spellings (two images, so read twice, as 0.26.1), and of one image by two textures. */
    write_model("m4.gltf",
        "{\"pbrMetallicRoughness\": {\"metallicRoughnessTexture\": {\"index\": 1}}, \"occlusionTexture\": {\"index\": 0}}, "
        "{\"pbrMetallicRoughness\": {\"metallicRoughnessTexture\": {\"index\": 3}}, \"occlusionTexture\": {\"index\": 2}}",
        "{\"source\": 0}, {\"source\": 1}, {\"source\": 2}, {\"source\": 2}",
        "{\"uri\": \"c.png\"}, {\"uri\": \"./c.png\"}, {\"uri\": \"b.png\"}",
        NULL, NULL);
    /* m3: embedded images, an ORM of one of them twice (v2's cocoon), the same image a normal too. */
    {
        static const char *const files[2] = { "@sdf_terrain/crater.png", "@emission-blue.png" };
        char *buffer = NULL;
        char views[512];
        embedded_buffer(files, 2u, &buffer, views);
        write_model("m3.gltf",
            "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 1}, \"metallicRoughnessTexture\": "
            "{\"index\": 0}}, \"occlusionTexture\": {\"index\": 0}, \"normalTexture\": {\"index\": 0}}",
            "{\"source\": 0}, {\"source\": 1}",
            "{\"bufferView\": 2, \"mimeType\": \"image/png\"}, {\"bufferView\": 3, \"mimeType\": \"image/png\"}",
            buffer, views);
        free(buffer);
    }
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
    /* The first slot fails (an embedded image that isn't one) with embedded jobs queued after it: they are cancelled or
       waited for before the model's buffers go. */
    {
        static const char *const files[3] = {
            "these embedded bytes are not an image", "@sdf_terrain/crater.png", "@emission-blue.png" };
        char *buffer = NULL;
        char views[512];
        embedded_buffer(files, 3u, &buffer, views);
        write_model("bad_embedded_first.gltf",
            "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}}, \"normalTexture\": {\"index\": 1}, "
            "\"emissiveTexture\": {\"index\": 2}}",
            "{\"source\": 0}, {\"source\": 1}, {\"source\": 2}",
            "{\"bufferView\": 2, \"mimeType\": \"image/png\"}, {\"bufferView\": 3, \"mimeType\": \"image/png\"}, "
            "{\"bufferView\": 4, \"mimeType\": \"image/png\"}",
            buffer, views);
        free(buffer);
    }
}

/* big.gltf (the bound, since the 0.27.0 review): BIG_IMAGES copies of placeholder.png (1024 x 1024: 4 MiB of RGBA8
   each, a run's need about 9.5 MiB with stb's working memory and the file, 170 MiB in all, past the default bound's
   64), material i's albedo image i and its normal image i + 1, so each image is used twice (image 0 by the first
   material and the last). fail_early.gltf (the delta review's F2): a first albedo that isn't there, then 16 albedos of
   the big images. */
#define BIG_IMAGES 18u
#define FAIL_EARLY_IMAGES 16u

/* What a run of placeholder.png reserves (its file read): a big image's need, a.png's too. */
static uint64_t placeholder_need(void) {
    char from[PATH_CAPACITY];
    (void)snprintf(from, sizeof(from), "%s/placeholder.png", BTBH_GPU_SMOKE_FIXTURE_DIR);
    size_t size = 0u;
    void *bytes = SDL_LoadFile(from, &size);
    assert(bytes != NULL);
    const uint64_t need = btbh_gpu_decode_test_need((const uint8_t *)bytes, size, true);
    SDL_free(bytes);
    assert(need > 1024u * 1024u * 4u);
    return need;
}

static void write_big_model(void) {
    char from[PATH_CAPACITY];
    (void)snprintf(from, sizeof(from), "%s/placeholder.png", BTBH_GPU_SMOKE_FIXTURE_DIR);
    size_t size = 0u;
    void *bytes = SDL_LoadFile(from, &size);
    assert(bytes != NULL);
    char materials[4096];
    char textures[1024];
    char images[1024];
    size_t m = 0u;
    size_t t = 0u;
    size_t i = 0u;
    for (uint32_t index = 0u; index < BIG_IMAGES; ++index) {
        char name[32];
        (void)snprintf(name, sizeof(name), "big%02u.png", (unsigned)index);
        char to[PATH_CAPACITY];
        smoke_path(to, name);
        assert(SDL_SaveFile(to, bytes, size));
        const char *separator = index > 0u ? ", " : "";
        m += (size_t)snprintf(materials + m, sizeof(materials) - m,
            "%s{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": %u}}, \"normalTexture\": {\"index\": %u}}",
            separator, (unsigned)index, (unsigned)((index + 1u) % BIG_IMAGES));
        t += (size_t)snprintf(textures + t, sizeof(textures) - t, "%s{\"source\": %u}", separator, (unsigned)index);
        i += (size_t)snprintf(images + i, sizeof(images) - i, "%s{\"uri\": \"%s\"}", separator, name);
        assert(m < sizeof(materials) && t < sizeof(textures) && i < sizeof(images));
    }
    SDL_free(bytes);
    write_model("big.gltf", materials, textures, images, NULL, NULL);
    m = 0u;
    t = 0u;
    i = 0u;
    for (uint32_t index = 0u; index <= FAIL_EARLY_IMAGES; ++index) {
        char name[32];
        if (index == 0u) {
            (void)snprintf(name, sizeof(name), "missing.png");
        } else {
            (void)snprintf(name, sizeof(name), "big%02u.png", (unsigned)(index - 1u));
        }
        const char *separator = index > 0u ? ", " : "";
        m += (size_t)snprintf(materials + m, sizeof(materials) - m,
            "%s{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": %u}}}", separator, (unsigned)index);
        t += (size_t)snprintf(textures + t, sizeof(textures) - t, "%s{\"source\": %u}", separator, (unsigned)index);
        i += (size_t)snprintf(images + i, sizeof(images) - i, "%s{\"uri\": \"%s\"}", separator, name);
        assert(m < sizeof(materials) && t < sizeof(textures) && i < sizeof(images));
    }
    write_model("fail_early.gltf", materials, textures, images, NULL, NULL);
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
    char errors[MAX_FAILS][256];    /* SDL_GetError() after each failed call (cleared before each call) */
    uint32_t fail_count;
    uint64_t decodes;           /* every decode (the log on) */
    uint64_t used_decodes;      /* of those, the ones the loads took */
    uint64_t second_model_decodes;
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
    { "m4.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, false },
    { "m1.gltf", 0u, false },
    { "m1.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES | BTBH_GPU_MODEL_IMPORT_IGNORE_MATERIAL_TEXTURES, false },
    { "bad_decode.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, true },
    { "missing.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, true },
    { "bad_orm.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, true },
    { "missing_orm.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, true },
    { "@corrupt-embedded-texture-triangle.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, true },
    { "bad_decode.gltf", 0u, true },
    { "bad_embedded_first.gltf", BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES, true },
};
#define SMOKE_CALL_COUNT ((uint32_t)(sizeof(smoke_calls) / sizeof(smoke_calls[0])))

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

static void call_path(uint32_t call, char path[PATH_CAPACITY]) {
    if (smoke_calls[call].file[0] == '@') {
        (void)snprintf(path, PATH_CAPACITY, "%s/%s", BTBH_GPU_SMOKE_FIXTURE_DIR, smoke_calls[call].file + 1);
    } else {
        smoke_path(path, smoke_calls[call].file);
    }
}

/* The calls into `window`, each model kept in models[] (NULL when it failed); the failures' messages in run. With the
   load log on, run's decodes. */
static void load_calls(BTBHGPUWindow *window, const char *label, RunDigest *run, BTBHGPUModel *models[]) {
    for (uint32_t call = 0u; call < SMOKE_CALL_COUNT; ++call) {
        char path[PATH_CAPACITY];
        call_path(call, path);
        const uint64_t before = decodes_so_far(false);
        BTBHGPUModelReport report;
        memset(&report, 0, sizeof(report));
        SDL_ClearError();
        models[call] = btbh_gpu_window_model_load_ex(window, path, smoke_calls[call].flags, &report);
        /* (Before anything else that might set SDL's error.) */
        const char *error = SDL_GetError();
        char error_after[256];
        (void)snprintf(error_after, sizeof(error_after), "%s", error != NULL ? error : "");
        if (call == 1u) {
            run->second_model_decodes = decodes_so_far(false) - before;
        }
        if (smoke_calls[call].fails) {
            CHECK(models[call] == NULL, "%s: %s should fail", label, smoke_calls[call].file);
            assert(run->fail_count < MAX_FAILS);
            (void)snprintf(run->errors[run->fail_count], sizeof(run->errors[0]), "%s", error_after);
            (void)snprintf(run->messages[run->fail_count++], sizeof(run->messages[0]), "%s", report.message);
        } else {
            CHECK(models[call] != NULL, "%s: %s failed: %s", label, smoke_calls[call].file, report.message);
        }
    }
}

/* The models' slots read back into run, then the models destroyed: the window's textures as before them. */
static void digest_and_free(BTBHGPUWindow *window, const char *label, RunDigest *run, BTBHGPUModel *models[],
    uint32_t baseline) {
    if (models[0] != NULL && models[1] != NULL) {
        /* The second model's slots are the first's (the share cache across calls). */
        BTBHGPUModelMaterialInfo first;
        BTBHGPUModelMaterialInfo second;
        assert(btbh_gpu_model_material_info(models[0], 1u, &first) == BTBH_GPU_OK);
        assert(btbh_gpu_model_material_info(models[1], 1u, &second) == BTBH_GPU_OK);
        CHECK(first.albedo_texture == second.albedo_texture && first.normal_texture == second.normal_texture &&
            first.orm_texture == second.orm_texture, "%s: m2's textures aren't m1's", label);
    }
    for (uint32_t call = 0u; call < SMOKE_CALL_COUNT; ++call) {
        if (models[call] == NULL) {
            continue;
        }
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
    for (uint32_t call = 0u; call < SMOKE_CALL_COUNT; ++call) {
        btbh_gpu_model_destroy(models[call]);
        models[call] = NULL;
    }
    CHECK(texture_count(window) == baseline, "%s: %u textures left after the models' destroys (%u before)", label,
        texture_count(window), baseline);
    CHECK(window->model_texture_share_head == NULL, "%s: shares left", label);
}

static void run_smoke_config(BTBHGPUDevice *device, const char *label, RunDigest *run) {
    memset(run, 0, sizeof(*run));
    btbh_gpu_load_times_forget();
    BTBHGPUWindow *window = open_window(device);
    const uint32_t baseline = texture_count(window);
    BTBHGPUModel *models[SMOKE_CALL_COUNT];
    memset(models, 0, sizeof(models));
    load_calls(window, label, run, models);
    run->decodes = decodes_so_far(false);
    run->used_decodes = decodes_so_far(true);
    digest_and_free(window, label, run, models, baseline);
    btbh_gpu_window_destroy(window);
    printf("DECODE_SMOKE %s: %u slots, %u failures, decodes %llu (%llu used; the second model %llu)\n", label,
        run->slot_count, run->fail_count, (unsigned long long)run->decodes, (unsigned long long)run->used_decodes,
        (unsigned long long)run->second_model_decodes);
}

static void compare_runs(const char *label, const RunDigest *base, const RunDigest *run) {
    CHECK(base->slot_count == run->slot_count, "%s: %u slots, inline %u", label, run->slot_count, base->slot_count);
    for (uint32_t index = 0u; index < SDL_min(base->slot_count, run->slot_count); ++index) {
        const SlotDigest *a = &base->slots[index];
        const SlotDigest *b = &run->slots[index];
        CHECK(a->same_as == b->same_as && a->width == b->width && a->height == b->height && a->mips == b->mips &&
            a->format == b->format && a->hash == b->hash,
            "%s: slot %u differs: shared %d/%d, %ux%u/%ux%u, mips %u/%u, format %u/%u, hash %016llx/%016llx", label,
            index, a->same_as, b->same_as, a->width, a->height, b->width, b->height, a->mips, b->mips, a->format,
            b->format, (unsigned long long)a->hash, (unsigned long long)b->hash);
    }
    CHECK(base->fail_count == run->fail_count, "%s: %u failures, inline %u", label, run->fail_count, base->fail_count);
    for (uint32_t index = 0u; index < SDL_min(base->fail_count, run->fail_count); ++index) {
        CHECK(strcmp(base->messages[index], run->messages[index]) == 0, "%s: failure %u: \"%s\", inline \"%s\"", label,
            index, run->messages[index], base->messages[index]);
        CHECK(strcmp(base->errors[index], run->errors[index]) == 0,
            "%s: failure %u: SDL_GetError() \"%s\" after it, inline \"%s\"", label, index, run->errors[index],
            base->errors[index]);
    }
}

/* A smoke folder's model into a fresh window: its slots read back into run, then the model destroyed. `materials`: its
   materials and the loader's default one. */
static void load_digest(BTBHGPUDevice *device, const char *file, uint32_t materials, const char *label, RunDigest *run) {
    memset(run, 0, sizeof(*run));
    BTBHGPUWindow *window = open_window(device);
    const uint32_t baseline = texture_count(window);
    char path[PATH_CAPACITY];
    smoke_path(path, file);
    BTBHGPUModelReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUModel *model = btbh_gpu_window_model_load_ex(window, path, 0u, &report);
    CHECK(model != NULL, "%s: %s failed: %s", label, file, report.message);
    if (model != NULL) {
        CHECK(model->material_count == materials, "%s: %u materials", label, model->material_count);
        for (uint32_t slot = 0u; slot < model->material_count; ++slot) {
            BTBHGPUModelMaterialInfo info;
            assert(btbh_gpu_model_material_info(model, slot, &info) == BTBH_GPU_OK);
            digest_slot(window, run, info.albedo_texture);
            digest_slot(window, run, info.orm_texture);
            digest_slot(window, run, info.normal_texture);
            digest_slot(window, run, info.emission_texture);
        }
    }
    btbh_gpu_model_destroy(model);
    CHECK(texture_count(window) == baseline, "%s: %u textures left after the model's destroy (%u before)", label,
        texture_count(window), baseline);
    btbh_gpu_window_destroy(window);
}

/* The bound's worker side, deterministically (the release check's fix): the decode set's own calls (btbh_gpu_internal.h)
   on big.gltf's 18 files with 1 worker, and nothing taken until the worker has settled, so no take races it and the
   end state is the bound's alone:
   - a bound of 1 byte: the worker reads each file's head and gives every job back (18), decoding none and reading
     none whole; the set's end cancels all 18.
   - a bound of one held image and one run (4 MiB + a run's need + 1 MiB): it decodes exactly 2 (the second beside the
     first's pixels), then reads each other file's head and gives it back (16), and passes over the given-back jobs
     (waits for the bound); held and in flight never past the bound. Then the calling thread takes all 18 in order,
     each the reference pixels, each file read whole once in all.
   It waits for the settled counts (up to 5 minutes: under load the worker may be slow, never wrong), then checks that
   nothing moves for 100 ms more. */
static void run_bound_settled(void) {
    char from[PATH_CAPACITY];
    (void)snprintf(from, sizeof(from), "%s/placeholder.png", BTBH_GPU_SMOKE_FIXTURE_DIR);
    size_t size = 0u;
    void *bytes = SDL_LoadFile(from, &size);
    assert(bytes != NULL);
    uint8_t *reference = NULL;
    uint32_t reference_width = 0u;
    uint32_t reference_height = 0u;
    assert(btbh_gpu_texture_decode_memory_rgba8((const uint8_t *)bytes, size, &reference, &reference_width,
        &reference_height));
    const uint64_t reference_hash = fnv1a(UINT64_C(14695981039346656037), reference,
        (size_t)reference_width * reference_height * 4u);
    free(reference);
    SDL_free(bytes);
    const uint64_t need = placeholder_need();
    const uint64_t pixels = (uint64_t)reference_width * reference_height * 4u;
    typedef struct Settled {
        const char *label;
        uint64_t ahead;
        uint64_t decoded;      /* the worker's runs once settled */
        uint64_t given_back;
        bool take;             /* then the calling thread takes every job; else the set's end cancels them */
    } Settled;
    const Settled configs[2] = {
        { "1 byte", 1u, 0u, BIG_IMAGES, false },
        { "one held image and one run", pixels + need + 1024u * 1024u, 2u, BIG_IMAGES - 2u, true },
    };
    char paths[BIG_IMAGES][PATH_CAPACITY];
    for (uint32_t index = 0u; index < BIG_IMAGES; ++index) {
        char name[32];
        (void)snprintf(name, sizeof(name), "big%02u.png", (unsigned)index);
        smoke_path(paths[index], name);
    }
    for (uint32_t index = 0u; index < 2u; ++index) {
        const Settled *config = &configs[index];
        btbh_gpu_decode_test_set_threads(1u);
        btbh_gpu_decode_test_set_ahead_bytes(config->ahead);
        BTBHGPUDecodeTestStats before;
        btbh_gpu_decode_test_stats(&before);
        BTBHGPUDecodeSet *set = btbh_gpu_decode_set_create();
        assert(set != NULL);
        for (uint32_t job = 0u; job < BIG_IMAGES; ++job) {
            assert(btbh_gpu_decode_set_add_file(set, paths[job]));
        }
        BTBHGPUDecodeTestStats now;
        const uint64_t started = SDL_GetTicks();
        bool settled = false;
        for (;;) {
            btbh_gpu_decode_test_stats(&now);
            settled = now.on_workers - before.on_workers == config->decoded &&
                now.given_back - before.given_back == config->given_back;
            if (settled || SDL_GetTicks() - started > 300000u) {
                break;
            }
            SDL_Delay(1u);
        }
        const double settle_ms = (double)(SDL_GetTicks() - started);
        CHECK(settled, "settled bound, %s: after 5 minutes %llu runs and %llu given back, %llu and %llu expected",
            config->label, (unsigned long long)(now.on_workers - before.on_workers),
            (unsigned long long)(now.given_back - before.given_back), (unsigned long long)config->decoded,
            (unsigned long long)config->given_back);
        SDL_Delay(100u);
        BTBHGPUDecodeTestStats still;
        btbh_gpu_decode_test_stats(&still);
        CHECK(still.on_workers == now.on_workers && still.given_back == now.given_back &&
            still.file_reads == now.file_reads, "settled bound, %s: the worker went on after it settled", config->label);
        CHECK(still.held_waits > before.held_waits, "settled bound, %s: the worker never passed a job over",
            config->label);
        CHECK(still.peak_bytes <= config->ahead, "settled bound, %s: %llu bytes held and in flight, past %llu",
            config->label, (unsigned long long)still.peak_bytes, (unsigned long long)config->ahead);
        CHECK(still.file_reads - before.file_reads == config->decoded,
            "settled bound, %s: %llu files read whole for %llu runs (the others' heads only)", config->label,
            (unsigned long long)(still.file_reads - before.file_reads), (unsigned long long)config->decoded);
        if (config->take) {
            for (uint32_t job = 0u; job < BIG_IMAGES; ++job) {
                const BTBHGPUDecodeResult *result = btbh_gpu_decode_set_take_file(set, paths[job]);
                CHECK(result != NULL && result->pixels != NULL && result->width == reference_width &&
                    result->height == reference_height &&
                    fnv1a(UINT64_C(14695981039346656037), result->pixels, (size_t)pixels) == reference_hash,
                    "settled bound, %s: job %u's pixels", config->label, (unsigned)job);
                btbh_gpu_decode_set_give_back(set, result);
            }
        }
        btbh_gpu_decode_set_destroy(set);
        BTBHGPUDecodeTestStats after;
        btbh_gpu_decode_test_stats(&after);
        const uint64_t reads = after.file_reads - before.file_reads;
        const uint64_t cancelled = after.cancelled - before.cancelled;
        printf("DECODE_SMOKE settled bound, %s, 1 worker: settled in %.0f ms: %llu runs, %llu given back after their "
               "head, %llu waits for the bound, at most %.2f MiB held and in flight; then %llu cancelled, %llu "
               "whole-file reads\n", config->label, settle_ms, (unsigned long long)(still.on_workers - before.on_workers),
            (unsigned long long)(still.given_back - before.given_back),
            (unsigned long long)(still.held_waits - before.held_waits), (double)still.peak_bytes / 1048576.0,
            (unsigned long long)cancelled, (unsigned long long)reads);
        if (config->take) {
            CHECK(cancelled == 0u && reads == BIG_IMAGES, "settled bound, %s: %llu cancelled, %llu files read whole",
                config->label, (unsigned long long)cancelled, (unsigned long long)reads);
        } else {
            CHECK(cancelled == BIG_IMAGES && reads == 0u, "settled bound, %s: %llu cancelled, %llu files read whole",
                config->label, (unsigned long long)cancelled, (unsigned long long)reads);
        }
    }
    btbh_gpu_decode_test_set_ahead_bytes(0u);
}

/* The bound (the 0.27.0 reviews): big.gltf's 18 images of 4 MiB, each used twice, with the workers held to a bound
   of 1 byte, 16 MiB (4 workers: one run in flight beside a held image), 32 MiB (8 workers: three runs in flight, so
   the runs in flight must count) and the default 64 MiB (4 workers; 170 MiB of runs). The load's pixels held and runs
   in flight (each by its need: the output, stb's working memory, the file) never pass the bound by more than two runs
   (the calling thread's, which it runs whatever the bound: 0.26.1's peak); each file is read whole once a run (a
   worker that finds no room has read only its head: the delta review's F6), a re-decode after an early free reading it
   again; the textures are the inline load's. */
static void run_bound(BTBHGPUDevice *device) {
    static RunDigest base;
    static RunDigest run;
    btbh_gpu_decode_test_set_threads(0u);
    btbh_gpu_decode_test_set_ahead_bytes(0u);
    load_digest(device, "big.gltf", BIG_IMAGES + 1u, "big.gltf inline", &base);
    CHECK(base.slot_count == (BIG_IMAGES + 1u) * 4u, "big.gltf inline: %u slots", base.slot_count);
    typedef struct BoundConfig {
        const char *label;
        uint32_t threads;
        uint64_t ahead;      /* 0: the default bound */
    } BoundConfig;
    static const BoundConfig configs[] = {
        { "big.gltf, 4 workers, 1 byte decoded ahead", 4u, 1u },
        { "big.gltf, 4 workers, 16 MiB decoded ahead", 4u, 16u * 1024u * 1024u },
        { "big.gltf, 8 workers, 32 MiB decoded ahead", 8u, 32u * 1024u * 1024u },
        { "big.gltf, 4 workers, the default bound (64 MiB)", 4u, 0u },
    };
    const uint64_t need = placeholder_need();
    for (uint32_t index = 0u; index < (uint32_t)SDL_arraysize(configs); ++index) {
        const BoundConfig *config = &configs[index];
        btbh_gpu_decode_test_set_threads(config->threads);
        btbh_gpu_decode_test_set_ahead_bytes(config->ahead);
        BTBHGPUDecodeTestStats before;
        btbh_gpu_decode_test_stats(&before);
        load_digest(device, "big.gltf", BIG_IMAGES + 1u, config->label, &run);
        BTBHGPUDecodeTestStats after;
        btbh_gpu_decode_test_stats(&after);
        compare_runs(config->label, &base, &run);
        const uint64_t bound = config->ahead != 0u ? config->ahead : (uint64_t)BTBH_GPU_DECODE_AHEAD_BYTES;
        const uint64_t limit = bound + 2u * need;
        const uint64_t again = after.again - before.again;
        const uint64_t reads = after.file_reads - before.file_reads;
        printf("DECODE_SMOKE %s: at most %.2f MiB held and in flight (the limit %.2f MiB: the bound and two runs of "
               "%.2f MiB); %llu jobs on the workers, %llu on the calling thread, %llu given back, %llu waits for the "
               "bound, %llu decoded again, %llu whole-file reads\n", config->label,
            (double)after.peak_bytes / 1048576.0, (double)limit / 1048576.0, (double)need / 1048576.0,
            (unsigned long long)(after.on_workers - before.on_workers),
            (unsigned long long)(after.on_caller - before.on_caller),
            (unsigned long long)(after.given_back - before.given_back),
            (unsigned long long)(after.held_waits - before.held_waits), (unsigned long long)again,
            (unsigned long long)reads);
        CHECK(after.peak_bytes > 0u && after.peak_bytes <= limit, "%s: %llu bytes held and in flight, past %llu",
            config->label, (unsigned long long)after.peak_bytes, (unsigned long long)limit);
        CHECK(after.jobs - before.jobs == BIG_IMAGES, "%s: %llu jobs", config->label,
            (unsigned long long)(after.jobs - before.jobs));
        CHECK(reads == BIG_IMAGES + again, "%s: %llu whole-file reads for %u images and %llu re-decodes", config->label,
            (unsigned long long)reads, (unsigned)BIG_IMAGES, (unsigned long long)again);
        /* (How many runs the workers get, and whether one meets the bound, is the scheduler's: under load the calling
           thread may take every job first. run_bound_settled checks the workers against the bound deterministically.) */
    }
    btbh_gpu_decode_test_set_ahead_bytes(0u);
}

/* Interlaced PNGs (the third review): the fixtures' Adam7 images, 8 bits RGBA, 16 bits RGBA and 8 bits RGB, as a
   model's albedo, normal and emission, read and decoded by 2 workers (their needs from the IHDR's interlace and depth),
   every level the inline load's. (btbh_gpu_stb_decode_test weighs stb's allocations for them against the need.) */
static void run_interlaced(BTBHGPUDevice *device) {
    static const char *const names[3] = { "interlaced-rgba8.png", "interlaced-rgba16.png", "interlaced-rgb8.png" };
    for (uint32_t index = 0u; index < 3u; ++index) {
        char from[PATH_CAPACITY];
        (void)snprintf(from, sizeof(from), "%s/%s", BTBH_GPU_SMOKE_FIXTURE_DIR, names[index]);
        copy_file(from, names[index]);
    }
    write_model("interlaced.gltf",
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}}, \"normalTexture\": {\"index\": 1}, "
        "\"emissiveTexture\": {\"index\": 2}, \"emissiveFactor\": [1, 1, 1]}",
        "{\"source\": 0}, {\"source\": 1}, {\"source\": 2}",
        "{\"uri\": \"interlaced-rgba8.png\"}, {\"uri\": \"interlaced-rgba16.png\"}, {\"uri\": \"interlaced-rgb8.png\"}",
        NULL, NULL);
    static RunDigest base;
    static RunDigest run;
    btbh_gpu_decode_test_set_threads(0u);
    btbh_gpu_decode_test_set_ahead_bytes(0u);
    load_digest(device, "interlaced.gltf", 2u, "interlaced.gltf inline", &base);
    btbh_gpu_decode_test_set_threads(2u);
    BTBHGPUDecodeTestStats before;
    btbh_gpu_decode_test_stats(&before);
    load_digest(device, "interlaced.gltf", 2u, "interlaced.gltf, 2 workers", &run);
    BTBHGPUDecodeTestStats after;
    btbh_gpu_decode_test_stats(&after);
    compare_runs("interlaced.gltf, 2 workers", &base, &run);
    uint32_t textures = 0u;
    for (uint32_t index = 0u; index < base.slot_count; ++index) {
        textures += base.slots[index].same_as == -1 ? 1u : 0u;
    }
    CHECK(base.slot_count == 8u && textures == 3u, "interlaced.gltf: %u textures in %u slots, 3 expected", textures,
        base.slot_count);
    printf("DECODE_SMOKE interlaced.gltf, 2 workers: %llu jobs, %llu on the workers, %llu on the calling thread, the "
           "textures the inline load's\n", (unsigned long long)(after.jobs - before.jobs),
        (unsigned long long)(after.on_workers - before.on_workers),
        (unsigned long long)(after.on_caller - before.on_caller));
}

/* A failed load's leftovers (the delta review's F2): fail_early.gltf's first albedo isn't there, its 16 others are the
   big images. With 2 workers the load fails at its first slot; its set's end cancels every job no worker has started
   and then waits for the running ones: every job ran once or was cancelled, none read whole without a decode. (How
   many ran first is the scheduler's.) The message and SDL_GetError() are the inline load's. */
static void run_fail_early(BTBHGPUDevice *device) {
    char path[PATH_CAPACITY];
    smoke_path(path, "fail_early.gltf");
    char messages[2][256];
    char errors[2][256];
    for (uint32_t pass = 0u; pass < 2u; ++pass) {
        const uint32_t threads = pass == 0u ? 0u : 2u;
        btbh_gpu_decode_test_set_threads(threads);
        btbh_gpu_decode_test_set_ahead_bytes(0u);
        BTBHGPUWindow *window = open_window(device);
        const uint32_t baseline = texture_count(window);
        BTBHGPUDecodeTestStats before;
        btbh_gpu_decode_test_stats(&before);
        BTBHGPUModelReport report;
        memset(&report, 0, sizeof(report));
        SDL_ClearError();
        BTBHGPUModel *model = btbh_gpu_window_model_load_ex(window, path, 0u, &report);
        const char *error = SDL_GetError();
        (void)snprintf(errors[pass], sizeof(errors[pass]), "%s", error != NULL ? error : "");
        (void)snprintf(messages[pass], sizeof(messages[pass]), "%s", report.message);
        BTBHGPUDecodeTestStats after;
        btbh_gpu_decode_test_stats(&after);
        CHECK(model == NULL, "fail_early.gltf loaded");
        btbh_gpu_model_destroy(model);
        CHECK(texture_count(window) == baseline, "fail_early.gltf: %u textures left (%u before)", texture_count(window),
            baseline);
        if (threads > 0u) {
            const uint64_t jobs = after.jobs - before.jobs;
            const uint64_t ran = (after.on_workers - before.on_workers) + (after.on_caller - before.on_caller);
            const uint64_t cancelled = after.cancelled - before.cancelled;
            const uint64_t reads = after.file_reads - before.file_reads;
            printf("DECODE_SMOKE fail_early.gltf, %u workers: %llu jobs, %llu run, %llu cancelled, %llu whole-file reads"
                   "\n", (unsigned)threads, (unsigned long long)jobs, (unsigned long long)ran,
                (unsigned long long)cancelled, (unsigned long long)reads);
            /* (How many ran before the load failed is the scheduler's: a calling thread held back lets the workers run
               more, up to the bound. That every job ran once or was cancelled, and none read for nothing, isn't.) */
            CHECK(jobs == FAIL_EARLY_IMAGES + 1u && ran + cancelled == jobs, "fail_early.gltf: %llu jobs, %llu run, %llu "
                "cancelled", (unsigned long long)jobs, (unsigned long long)ran, (unsigned long long)cancelled);
            CHECK(reads <= ran, "fail_early.gltf: %llu reads for %llu runs", (unsigned long long)reads,
                (unsigned long long)ran);
        }
        btbh_gpu_window_destroy(window);
    }
    CHECK(strcmp(messages[0], messages[1]) == 0 && strstr(messages[0], "missing.png") != NULL,
        "fail_early.gltf: \"%s\", inline \"%s\"", messages[1], messages[0]);
    CHECK(strcmp(errors[0], errors[1]) == 0, "fail_early.gltf: SDL_GetError() \"%s\", inline \"%s\"", errors[1],
        errors[0]);
}

/* ---- three loads at once, two devices ---- */

typedef struct ConcurrentLoad {
    BTBHGPUWindow *window;
    const char *label;
    RunDigest *run;
    BTBHGPUModel *models[SMOKE_CALL_COUNT];
} ConcurrentLoad;

static SDL_AtomicInt concurrent_ready;

static int SDLCALL concurrent_loader(void *data) {
    ConcurrentLoad *load = (ConcurrentLoad *)data;
    /* (Start together.) */
    (void)SDL_AddAtomicInt(&concurrent_ready, 1);
    while (SDL_GetAtomicInt(&concurrent_ready) < 3) {
        SDL_Delay(0u);
    }
    for (uint32_t round = 0u; round < 3u; ++round) {
        load_calls(load->window, load->label, load->run, load->models);
        if (round < 2u) {
            for (uint32_t call = 0u; call < SMOKE_CALL_COUNT; ++call) {
                btbh_gpu_model_destroy(load->models[call]);
                load->models[call] = NULL;
            }
            load->run->fail_count = 0u;
        }
    }
    return 0;
}

static void run_concurrent(BTBHGPUDevice *device, const RunDigest *base) {
    static RunDigest runs[3];
    BTBHGPUDevice *second = open_device(1u);
    assert(second != NULL);
    BTBHGPUWindow *windows[3] = { open_window(device), open_window(second), open_window(device) };
    static const char *const labels[3] = {
        "concurrent: a thread, device 1", "concurrent: a thread, device 2", "concurrent: the main thread, device 1" };
    uint32_t baselines[3];
    static ConcurrentLoad loads[3];
    memset(loads, 0, sizeof(loads));
    for (uint32_t index = 0u; index < 3u; ++index) {
        memset(&runs[index], 0, sizeof(runs[index]));
        baselines[index] = texture_count(windows[index]);
        loads[index].window = windows[index];
        loads[index].label = labels[index];
        loads[index].run = &runs[index];
    }
    BTBHGPUDecodeTestStats before;
    btbh_gpu_decode_test_stats(&before);
    (void)SDL_SetAtomicInt(&concurrent_ready, 0);
    SDL_Thread *threads[2];
    threads[0] = SDL_CreateThread(concurrent_loader, "decode smoke 1", &loads[0]);
    threads[1] = SDL_CreateThread(concurrent_loader, "decode smoke 2", &loads[1]);
    assert(threads[0] != NULL && threads[1] != NULL);
    (void)concurrent_loader(&loads[2]);
    SDL_WaitThread(threads[0], NULL);
    SDL_WaitThread(threads[1], NULL);
    BTBHGPUDecodeTestStats after;
    btbh_gpu_decode_test_stats(&after);
    for (uint32_t index = 0u; index < 3u; ++index) {
        digest_and_free(windows[index], labels[index], &runs[index], loads[index].models, baselines[index]);
        compare_runs(labels[index], base, &runs[index]);
    }
    printf("DECODE_SMOKE concurrent: 3 loads of %u calls x 3 rounds; the pool ran %llu jobs on its workers, %llu on "
           "the loads' threads, %llu cancelled\n", SMOKE_CALL_COUNT, (unsigned long long)(after.on_workers - before.on_workers),
        (unsigned long long)(after.on_caller - before.on_caller), (unsigned long long)(after.cancelled - before.cancelled));
    CHECK(after.again == before.again, "concurrent: %llu takes decoded again",
        (unsigned long long)(after.again - before.again));
    for (uint32_t index = 0u; index < 3u; ++index) {
        btbh_gpu_window_destroy(windows[index]);
    }
    btbh_gpu_device_destroy(second);
    /* (device 1 lives: the pool too.) */
    BTBHGPUDecodeTestStats now;
    btbh_gpu_decode_test_stats(&now);
    CHECK(now.threads_running > 0u, "the pool stopped with a device left");
}

static int run_smoke(void) {
    const char *dir = SDL_getenv("BTBH_DECODE_SMOKE_DIR");
    if (dir != NULL && dir[0] != '\0') {
        (void)snprintf(smoke_dir, sizeof(smoke_dir), "%s", dir);
    } else {
        const char *base = SDL_GetBasePath();
        (void)snprintf(smoke_dir, sizeof(smoke_dir), "%sdecode-pool-smoke", base != NULL ? base : "./");
    }
    (void)SDL_CreateDirectory(smoke_dir);
    write_smoke_files();
    write_big_model();

    /* BTBH_GPU_DECODE_THREADS, read once: a refused value takes the default (2) and says so once. */
    (void)SDL_setenv_unsafe("BTBH_GPU_DECODE_THREADS", " 12x\r\n", 1);
    CHECK(btbh_gpu_decode_threads() == BTBH_GPU_DECODE_THREADS_DEFAULT, "a refused value: %u threads",
        btbh_gpu_decode_threads());
    (void)SDL_setenv_unsafe("BTBH_GPU_DECODE_THREADS", "5", 1);
    CHECK(btbh_gpu_decode_threads() == BTBH_GPU_DECODE_THREADS_DEFAULT, "read again: %u threads",
        btbh_gpu_decode_threads());
    (void)SDL_unsetenv_unsafe("BTBH_GPU_DECODE_THREADS");

    BTBHGPUDevice *device = open_device(1u);
    if (device == NULL) {
        return SMOKE_SKIP;
    }
    {
        /* (No display, no window: skipped too, as with no device, so a SKIP_GPU_TESTS run of check.ps1 or check.sh
           needn't name it.) */
        const BTBHGPUWindowDescriptor descriptor = { .title = "BTBH decode pool smoke", .width = 64, .height = 64,
            .hidden = 1 };
        BTBHGPUWindowReport report;
        memset(&report, 0, sizeof(report));
        BTBHGPUWindow *window = btbh_gpu_window_create(&descriptor, &report);
        if (window == NULL || btbh_gpu_window_claim(device, window, &report) != BTBH_GPU_OK) {
            fprintf(stderr, "skipped: no window (%s)\n", report.message);
            btbh_gpu_window_destroy(window);
            btbh_gpu_device_destroy(device);
            return SMOKE_SKIP;
        }
        btbh_gpu_window_destroy(window);
    }
    static RunDigest base;
    static RunDigest run;
    btbh_gpu_decode_test_set_threads(0u);
    btbh_gpu_load_log_test_set_level(1u);
    run_smoke_config(device, "inline (no workers)", &base);
    printf("DECODE_SMOKE inline failures:");
    for (uint32_t index = 0u; index < base.fail_count; ++index) {
        printf(" [%s | SDL_GetError: %s]", base.messages[index], base.errors[index]);
    }
    printf("\n");
    /* (missing.gltf's and missing_orm.gltf's reads failed: SDL said why, on the calling thread.) */
    CHECK(strstr(base.errors[1], "missing.png") != NULL && strstr(base.errors[3], "missing.png") != NULL,
        "inline: SDL_GetError() after the failed reads: \"%s\", \"%s\"", base.errors[1], base.errors[3]);
    CHECK(base.fail_count == 7u, "inline: %u failures, 7 expected", base.fail_count);
    CHECK(strcmp(base.messages[2], "Could not decode glTF texture for ORM composition") == 0, "bad_orm: \"%s\"",
        base.messages[2]);
    CHECK(strcmp(base.messages[3], "Could not read external glTF texture") == 0, "missing_orm: \"%s\"",
        base.messages[3]);
    CHECK(strstr(base.messages[1], "missing.png") != NULL, "missing: \"%s\"", base.messages[1]);
    CHECK(base.second_model_decodes == 0u, "inline: the second model decoded %llu images",
        (unsigned long long)base.second_model_decodes);
    BTBHGPUDecodeTestStats stats;
    btbh_gpu_decode_test_stats(&stats);
    CHECK(stats.jobs == 0u && stats.threads_running == 0u, "inline: %llu jobs, %u threads",
        (unsigned long long)stats.jobs, stats.threads_running);

    typedef struct Config {
        const char *label;
        uint32_t threads;
        uint8_t log;
        uint64_t ahead;
    } Config;
    static const Config configs[] = {
        { "1 worker", 1u, 1u, 0u },
        { "2 workers (the default)", 2u, 1u, 0u },
        { "4 workers", 4u, 1u, 0u },
        { "8 workers", 8u, 1u, 0u },
        { "2 workers, the log at 2", 2u, 2u, 0u },
        { "2 workers, the log off", 2u, 0u, 0u },
        { "inline, the log off", 0u, 0u, 0u },
        { "2 workers, 1 byte decoded ahead", 2u, 1u, 1u },
    };
    uint64_t worker_decodes = 0u;
    for (uint32_t index = 0u; index < (uint32_t)SDL_arraysize(configs); ++index) {
        const Config *config = &configs[index];
        btbh_gpu_decode_test_set_threads(config->threads);
        btbh_gpu_load_log_test_set_level(config->log);
        btbh_gpu_decode_test_set_ahead_bytes(config->ahead);
        BTBHGPUDecodeTestStats before;
        btbh_gpu_decode_test_stats(&before);
        run_smoke_config(device, config->label, &run);
        BTBHGPUDecodeTestStats after;
        btbh_gpu_decode_test_stats(&after);
        compare_runs(config->label, &base, &run);
        printf("DECODE_SMOKE %s: %llu loads queued %llu jobs (%llu uses): %llu on the workers, %llu on the calling "
               "thread, %llu cancelled, %llu decoded again, %llu waits for the bound; %u threads\n", config->label,
            (unsigned long long)(after.sets - before.sets), (unsigned long long)(after.jobs - before.jobs),
            (unsigned long long)(after.uses - before.uses), (unsigned long long)(after.on_workers - before.on_workers),
            (unsigned long long)(after.on_caller - before.on_caller),
            (unsigned long long)(after.cancelled - before.cancelled), (unsigned long long)(after.again - before.again),
            (unsigned long long)(after.held_waits - before.held_waits), after.threads_running);
        if (config->ahead == 0u) {
            CHECK(after.again == before.again, "%s: %llu takes decoded again", config->label,
                (unsigned long long)(after.again - before.again));
        }
        if (config->threads > 0u) {
            CHECK(after.jobs > before.jobs && after.threads_running == config->threads, "%s: %llu jobs, %u threads",
                config->label, (unsigned long long)(after.jobs - before.jobs), after.threads_running);
            CHECK(after.on_workers + after.on_caller + after.cancelled - before.on_workers - before.on_caller -
                before.cancelled == after.jobs - before.jobs, "%s: jobs not run or cancelled", config->label);
        } else {
            CHECK(after.jobs == before.jobs, "%s: jobs queued", config->label);
        }
        if (config->ahead == 1u) {
            /* (Every pixel past the bound: the workers decode nothing that has a size, the calling thread decodes each
               image it takes, one at a time, two for an ORM, and frees it at once; a later take decodes again, as
               0.26.1 decoded each use. The smoke's largest image is a.png, 4 MiB. Whether a worker meets the bound
               first or the calling thread takes every job before a worker wakes is the scheduler's: that is checked
               deterministically by run_bound_settled, not here.) */
            CHECK(after.peak_bytes <= 1u + 2u * placeholder_need(), "%s: %llu bytes held and in flight",
                config->label, (unsigned long long)after.peak_bytes);
        }
        if (config->log > 0u) {
            CHECK(run.second_model_decodes == 0u, "%s: the second model decoded %llu images (the share cache should "
                "give every one)", config->label, (unsigned long long)run.second_model_decodes);
            if (config->threads > 0u && config->ahead == 0u) {
                if (worker_decodes == 0u) {
                    worker_decodes = run.used_decodes;
                }
                CHECK(run.used_decodes == worker_decodes, "%s: %llu decodes used, %llu with 1 worker", config->label,
                    (unsigned long long)run.used_decodes, (unsigned long long)worker_decodes);
            }
        }
        btbh_gpu_load_times_report(false);
    }
    btbh_gpu_decode_test_set_ahead_bytes(0u);
    /* Inline, 30 decodes (the failures' attempts among them): an ORM of one image decodes it once, 4 fewer than
       0.26.1's 34 (m1's second material, shared and unshared; m3's embedded crater; m4's second material, one image by
       two textures; m4's first, one file by two spellings, is read twice as before). With workers a source a model reads
       for several slots is decoded once, 8 fewer: m1 (a.png for its albedo and its second ORM, b.png for its ORM, normal
       and second albedo), shared and unshared, 3 each; m3's crater, its ORM's and its normal's; the nested fixture's
       ../placeholder.png, its albedo's and its occlusion's. (Decodes a worker made after its load had failed, never
       taken, aren't counted: how many depends on the workers' timing.) */
    CHECK(base.decodes == 30u, "inline: %llu decodes, 30 expected", (unsigned long long)base.decodes);
    CHECK(worker_decodes == 22u, "with workers: %llu decodes, 22 expected", (unsigned long long)worker_decodes);

    btbh_gpu_load_log_test_set_level(0u);
    run_bound_settled();
    run_bound(device);
    run_fail_early(device);
    run_interlaced(device);

    btbh_gpu_decode_test_set_threads(2u);
    btbh_gpu_load_log_test_set_level(0u);
    run_concurrent(device, &base);

    /* The last device's shutdown joins the pool; the next device's first load makes it again. */
    btbh_gpu_decode_test_stats(&stats);
    const uint32_t stops = stats.pool_stops;
    const uint32_t starts = stats.pool_starts;
    btbh_gpu_device_destroy(device);
    btbh_gpu_decode_test_stats(&stats);
    CHECK(stats.threads_running == 0u && stats.pool_stops == stops + 1u, "after the last device: %u threads, %u stops",
        stats.threads_running, stats.pool_stops - stops);
    device = open_device(1u);
    assert(device != NULL);
    run_smoke_config(device, "a new device after the pool's stop", &run);
    compare_runs("a new device after the pool's stop", &base, &run);
    btbh_gpu_decode_test_stats(&stats);
    CHECK(stats.threads_running == 2u && stats.pool_starts == starts + 1u, "a new device: %u threads, %u starts",
        stats.threads_running, stats.pool_starts - starts);
    btbh_gpu_device_destroy(device);
    btbh_gpu_decode_test_stats(&stats);
    CHECK(stats.threads_running == 0u, "the end: %u threads", stats.threads_running);
    const int failed = SDL_GetAtomicInt(&failures);
    if (failed != 0) {
        fprintf(stderr, "decode pool smoke: %d checks failed\n", failed);
        return 1;
    }
    printf("decode pool smoke passed\n");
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
        fprintf(stderr, "BTBH_DECODE_SMOKE_LIST %s: %s\n", list, SDL_GetError());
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
                fprintf(stderr, "BTBH_DECODE_SMOKE_LIST: unknown call %s\n", line);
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

/* One pass of the calls, as v2 makes them; false when one failed. */
static bool run_calls(BTBHGPUWindow *window, double totals[4]) {
    bool ok = true;
    for (uint32_t index = 0u; index < call_count; ++index) {
        Call *call = &calls[index];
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
    const char *list = SDL_getenv("BTBH_DECODE_SMOKE_LIST");
    if (list == NULL || list[0] == '\0') {
        fprintf(stderr, "BTBH_DECODE_SMOKE_LIST is not set\n");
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
    const char *passes_value = SDL_getenv("BTBH_DECODE_SMOKE_PASSES");
    const int passes = texels ? 1 : (passes_value != NULL && atoi(passes_value) > 0 ? atoi(passes_value) : 2);
    const char *per_call = SDL_getenv("BTBH_DECODE_SMOKE_PER_CALL");
    int result = 0;
    for (int pass = 1; pass <= passes; ++pass) {
        double totals[4] = { 0.0, 0.0, 0.0, 0.0 };
        /* (Each pass's decoded sources on their own.) */
        btbh_gpu_load_times_forget();
        const bool ok = run_calls(window, totals);
        const uint64_t settle_started = SDL_GetTicksNS();
        btbh_gpu_upload_batch_flush(window->device->gpu, BTBH_GPU_UPLOAD_FLUSH_WAIT);
        (void)SDL_WaitForGPUIdle(window->device->gpu);
        const double settle_ms = (double)(SDL_GetTicksNS() - settle_started) / 1000000.0;
        printf("DECODE_BENCH pass=%d calls=%u total_ms=%.1f models_ms=%.1f animations_ms=%.1f textures_ms=%.1f "
               "settle_ms=%.1f device_ms=%.1f threads=%u env_threads=%s log=%s ok=%d\n", pass, (unsigned)call_count,
            totals[3], totals[0], totals[1], totals[2], settle_ms, device_ms, (unsigned)btbh_gpu_decode_threads(),
            switch_value("BTBH_GPU_DECODE_THREADS"), switch_value("BTBH_GPU_LOG_LOADS"), ok ? 1 : 0);
        if (per_call != NULL && strcmp(per_call, "1") == 0) {
            for (uint32_t index = 0u; index < call_count; ++index) {
                printf("DECODE_CALL pass=%d %u %s %.3f %s\n", pass, (unsigned)index,
                    calls[index].kind == CALL_MODEL ? "model" : calls[index].kind == CALL_ANIMATIONS ? "animations"
                                                                                                    : "texture",
                    calls[index].ms, calls[index].path);
            }
        }
        {
            /* (The pool since the process started: whether the bound held a worker back on v2's calls.) */
            BTBHGPUDecodeTestStats stats;
            btbh_gpu_decode_test_stats(&stats);
            printf("DECODE_POOL pass=%d jobs=%llu on_workers=%llu on_caller=%llu given_back=%llu held_waits=%llu "
                   "again=%llu peak_mib=%.1f\n", pass, (unsigned long long)stats.jobs,
                (unsigned long long)stats.on_workers, (unsigned long long)stats.on_caller,
                (unsigned long long)stats.given_back, (unsigned long long)stats.held_waits,
                (unsigned long long)stats.again, (double)stats.peak_bytes / 1048576.0);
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
                            printf("DECODE_TEX %u %u %s same=%d %ux%u mips=%u format=%u hash=%016llx %s\n",
                                (unsigned)index, (unsigned)slot, names[role], d->same_as, d->width, d->height, d->mips,
                                d->format, (unsigned long long)d->hash, calls[index].path);
                        }
                    }
                } else if (calls[index].texture != NULL) {
                    digest_slot(window, &digest, calls[index].texture);
                    const SlotDigest *d = &digest.slots[digest.slot_count - 1u];
                    printf("DECODE_TEX %u 0 texture same=%d %ux%u mips=%u format=%u hash=%016llx %s\n", (unsigned)index,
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

/* BTBH_DECODE_SMOKE_MODE=hooks: what the load log's hooks cost a load call with the log off (BTBH_GPU_LOG_LOADS unset):
   a load call's scope and a step's clock and sum, each many times, ns a call. */
static int run_hooks(void) {
    btbh_gpu_load_log_test_set_level(0u);
    enum { ROUNDS = 5, CALLS = 2000000 };
    for (int round = 0; round < ROUNDS; ++round) {
        uint64_t sink = 0u;
        uint64_t started = SDL_GetTicksNS();
        for (int index = 0; index < CALLS; ++index) {
            BTBHGPULoadScope scope;
            btbh_gpu_load_scope_begin(&scope, BTBH_GPU_LOAD_CALL_MODEL, "x");
            btbh_gpu_load_scope_end(&scope, true);
            sink += scope.timed ? 1u : 0u;
        }
        const double scope_ns = (double)(SDL_GetTicksNS() - started) / (double)CALLS;
        started = SDL_GetTicksNS();
        for (int index = 0; index < CALLS; ++index) {
            const uint64_t since = btbh_gpu_load_clock();
            btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD, since, 64u, 0u);
            sink += since;
        }
        const double step_ns = (double)(SDL_GetTicksNS() - started) / (double)CALLS;
        printf("DECODE_HOOKS round=%d scope_ns=%.2f step_ns=%.2f (sink %llu)\n", round, scope_ns, step_ns,
            (unsigned long long)sink);
    }
    return 0;
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    const char *mode = SDL_getenv("BTBH_DECODE_SMOKE_MODE");
    if (mode != NULL && strcmp(mode, "hooks") == 0) {
        return run_hooks();
    }
    if (mode != NULL && strcmp(mode, "bench") == 0) {
        return run_v2(false);
    }
    if (mode != NULL && strcmp(mode, "texels") == 0) {
        return run_v2(true);
    }
    return run_smoke();
}
