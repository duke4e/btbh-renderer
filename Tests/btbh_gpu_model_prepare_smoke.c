/* btbh_gpu_model_prepare, _prepare_memory and btbh_gpu_window_model_create_prepared (since 0.37.0, RFC 0025 phase 1)
 * against btbh_gpu_window_model_load_ex, byte for byte.
 *
 * Two hidden windows on one device: A loads each call with load_ex; B has the same file prepared on another thread
 * (from the file, or from its bytes, read into memory and overwritten once the prepare returns) and created on the
 * device thread (this one), in the same order, so the two windows' lives run in step. After each call:
 * - the reports (result, bounds, counts, message), the prepare's on success too, and SDL_GetError() after a failure;
 * - the model: counts, bounds, debug name; each primitive's arena offsets (vertex_base, first_index, which block), its
 *   counts, material slot and skin, its CPU positions, indices and joint bounds, and its vertex and index bytes read
 *   back from the GPU; each material's factors; each slot's texture (size, format, mips, sharing, every level's texels
 *   read back) and which slots hold one texture, across the window's models;
 * - the windows: their texture counts, share caches (paths, format, ORM, references, texture), both geometry arenas
 *   (blocks, sizes, used, live, every used byte read back), and the uploads the call made, by kind.
 * The calls (the renderer's fixtures, and models and images the smoke writes to BTBH_PREPARE_SMOKE_DIR, default
 * model-prepare-smoke beside the executable): static, skinned, flat-normal, sparse, mirrored and index-less models;
 * glTF and GLB (the fixtures' buffers moved into a BIN chunk); external and embedded images, the shared-texture
 * material with and without sharing, ORMs of one image and of two, with and without
 * BTBH_GPU_MODEL_IMPORT_IGNORE_MATERIAL_TEXTURES; texture failures the create reports (an image that doesn't decode, one
 * that isn't there, an ORM's, a corrupt embedded image, the first of several; an empty image file, a single slot's and
 * an ORM's, prepared from memory on a thread that left an unrelated SDL error first, and loaded and created on a
 * device thread that left one too, which no report may name; an empty image after one that is gone but shared, its
 * prepare's reads run on the preparing thread with the workers held back), each created twice (the prepared model is
 * left as it was); failures the prepare reports (the flat corner limit, no meshes, a POSITION of VEC2 that sets no SDL
 * error, prepared and loaded after unrelated errors as above; a parse failure, where load_ex tries Assimp); a slot the
 * window's share cache gives though its image is gone (created first on a window without the share: it fails there as
 * load_ex does, then succeeds on B); two prepares at once; models destroyed in the middle, then the rest one by one.
 * Run with no decode workers, with 2 and the load log on (its prepare and create counts; the prepares' sums hold no
 * texture or upload), and with 2 and the log off.
 * Then the refusals (NULL arguments, a NULL report, a window not claimed, a device shut down, a spent prepared model:
 * each with nothing made and the prepared model left as it was), a prepare with no device (its images decoded on its
 * own thread: no decode worker starts without a live device), one running through the last device's shutdown (the
 * decode workers stop under it), and their creates on a later device's window against load_ex.
 *
 * It needs a GPU and a display; with no device or no window it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_thread.h>
#include <SDL3/SDL_timer.h>

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(BTBH_GPU_HAS_MODEL_PREPARE)
#error "BTBH_GPU_HAS_MODEL_PREPARE should be defined"
#endif

#define SMOKE_SKIP 77
#define PATH_CAPACITY 1024u
#define MODEL_VERTEX_BYTES 96u /* BTBHGPUModelVertex (btbh_gpu_model.c) */
#define MAX_MODELS 256u
#define MAX_TEXTURES 1024u
#define BIG_IMAGES 16u
#define NOISE_SIZE 1024u

#if defined(__APPLE__)
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

/* (Left on a preparing thread before its prepare, CALL_STALE_ERROR: no report or SDL error of the create names it.) */
#define STALE_ERROR "an unrelated error the preparing thread left before its prepare"
/* (Left on the device thread before load_ex and the create of a CALL_STALE_ERROR call: neither may report it.) */
#define DEVICE_STALE_ERROR "an unrelated error the device thread left before the call"

#define FLAG_SHARE BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES
#define FLAG_IGNORE BTBH_GPU_MODEL_IMPORT_IGNORE_MATERIAL_TEXTURES

/* (CHECK runs on this thread only: the prepare threads keep their results for it.) */
static int failures;
static uint64_t checks;

#define CHECK(condition, ...)                                                                                          \
    do {                                                                                                               \
        checks += 1u;                                                                                                  \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "FAILED %s:%d: ", __FILE__, __LINE__);                                                    \
            fprintf(stderr, __VA_ARGS__);                                                                              \
            fprintf(stderr, "\n");                                                                                     \
            failures += 1;                                                                                             \
        }                                                                                                              \
    } while (0)

/* What the run compared. */
static struct {
    uint32_t calls;
    uint32_t models;
    uint32_t primitives;
    uint32_t textures;
    uint32_t failures_matched;
    uint64_t gpu_bytes;
    uint64_t cpu_bytes;
} tally;

/* ------------------------------------------------------------------------------------------------- read-backs */

static uint64_t fnv1a(uint64_t hash, const uint8_t *bytes, size_t size) {
    for (size_t index = 0u; index < size; ++index) {
        hash ^= bytes[index];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

/* `size` bytes of `buffer` from `offset`, read back through SDL_GPU (after the thread's upload batch). */
static uint8_t *read_buffer(BTBHGPUWindow *window, SDL_GPUBuffer *buffer, uint32_t offset, uint32_t size) {
    SDL_GPUDevice *device = window->device->gpu;
    btbh_gpu_upload_batch_flush(device, BTBH_GPU_UPLOAD_FLUSH_READBACK);
    SDL_GPUTransferBufferCreateInfo info;
    SDL_zero(info);
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = size;
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &info);
    assert(transfer != NULL);
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    assert(command != NULL);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
    SDL_GPUBufferRegion source;
    SDL_zero(source);
    source.buffer = buffer;
    source.offset = offset;
    source.size = size;
    SDL_GPUTransferBufferLocation destination;
    SDL_zero(destination);
    destination.transfer_buffer = transfer;
    SDL_DownloadFromGPUBuffer(copy, &source, &destination);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    assert(fence != NULL);
    assert(SDL_WaitForGPUFences(device, true, &fence, 1u));
    SDL_ReleaseGPUFence(device, fence);
    uint8_t *bytes = (uint8_t *)malloc(size);
    assert(bytes != NULL);
    const void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(mapped != NULL);
    memcpy(bytes, mapped, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    return bytes;
}

/* Every level of a 2D texture read back, hashed (FNV-1a 64 over the levels in order). */
static uint64_t texture_hash(BTBHGPUWindow *window, const BTBHGPUTexture *texture) {
    SDL_GPUDevice *device = window->device->gpu;
    btbh_gpu_upload_batch_flush(device, BTBH_GPU_UPLOAD_FLUSH_READBACK);
    uint64_t hash = UINT64_C(14695981039346656037);
    for (uint32_t level = 0u; level < texture->mip_count; ++level) {
        const uint32_t w = SDL_max(texture->width >> level, 1u);
        const uint32_t h = SDL_max(texture->height >> level, 1u);
        const uint32_t bytes = w * h * SDL_GPUTextureFormatTexelBlockSize(texture->format);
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
        tally.gpu_bytes += bytes;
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

static uint32_t share_count(const BTBHGPUWindow *window) {
    uint32_t count = 0u;
    for (const BTBHGPUModelTextureShare *share = window->model_texture_share_head; share != NULL; share = share->next) {
        count += 1u;
    }
    return count;
}

static uint32_t model_count(const BTBHGPUWindow *window) {
    uint32_t count = 0u;
    for (const BTBHGPUModel *model = window->model_head; model != NULL; model = model->next) {
        count += 1u;
    }
    return count;
}

/* ------------------------------------------------------------------------------------------------- the files */

static char smoke_dir[PATH_CAPACITY];

static void smoke_path(char out[PATH_CAPACITY], const char *name) {
    (void)snprintf(out, PATH_CAPACITY, "%s/%s", smoke_dir, name);
}

/* A call's file: the fixtures' with a leading '@', else the smoke folder's. */
static void call_path(const char *file, char out[PATH_CAPACITY]) {
    if (file[0] == '@') {
        (void)snprintf(out, PATH_CAPACITY, "%s/%s", BTBH_GPU_SMOKE_FIXTURE_DIR, file + 1);
    } else {
        smoke_path(out, file);
    }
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

static void copy_fixture(const char *fixture, const char *name) {
    char from[PATH_CAPACITY];
    call_path(fixture, from);
    copy_file(from, name);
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

static uint8_t *unbase64(const char *text, size_t length, size_t *size) {
    uint8_t *out = (uint8_t *)malloc(length / 4u * 3u + 3u);
    assert(out != NULL);
    size_t used = 0u;
    uint32_t bits = 0u;
    int count = 0;
    for (size_t index = 0u; index < length; ++index) {
        const char c = text[index];
        int value;
        if (c >= 'A' && c <= 'Z') {
            value = c - 'A';
        } else if (c >= 'a' && c <= 'z') {
            value = c - 'a' + 26;
        } else if (c >= '0' && c <= '9') {
            value = c - '0' + 52;
        } else if (c == '+') {
            value = 62;
        } else if (c == '/') {
            value = 63;
        } else {
            break;
        }
        bits = (bits << 6) | (uint32_t)value;
        count += 6;
        if (count >= 8) {
            count -= 8;
            out[used++] = (uint8_t)((bits >> count) & 0xFFu);
        }
    }
    *size = used;
    return out;
}

/* A triangle's 36 bytes of positions and 6 of indices (the decode pool smoke's). */
static const char triangle_geometry[] = "AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAIA/AAABAAIA";

/* A triangle's glTF with `materials`, `textures` and `images` (JSON arrays' contents). Its one buffer holds the
   triangle (buffer views 0 and 1), then `files` (buffer views 2, 3, ...: a fixture with a leading '@', else the text
   itself, which is no image). */
static void write_model(const char *name, const char *materials, const char *textures, const char *images,
    const char *const *files, uint32_t file_count) {
    size_t geometry_size = 0u;
    uint8_t *geometry = unbase64(triangle_geometry, strlen(triangle_geometry), &geometry_size);
    assert(geometry_size == 42u);
    uint8_t *parts[8];
    size_t sizes[8];
    assert(file_count <= 8u);
    size_t total = 44u;
    for (uint32_t index = 0u; index < file_count; ++index) {
        if (files[index][0] == '@') {
            char from[PATH_CAPACITY];
            call_path(files[index], from);
            parts[index] = (uint8_t *)SDL_LoadFile(from, &sizes[index]);
        } else {
            sizes[index] = strlen(files[index]);
            parts[index] = (uint8_t *)SDL_malloc(sizes[index]);
            assert(parts[index] != NULL);
            memcpy(parts[index], files[index], sizes[index]);
        }
        assert(parts[index] != NULL);
        total += sizes[index];
    }
    uint8_t *buffer = (uint8_t *)calloc(total, 1u);
    assert(buffer != NULL);
    memcpy(buffer, geometry, geometry_size);
    free(geometry);
    char views[2048];
    size_t used = 0u;
    size_t offset = 44u;
    views[0] = '\0';
    for (uint32_t index = 0u; index < file_count; ++index) {
        memcpy(buffer + offset, parts[index], sizes[index]);
        const int wrote = snprintf(views + used, sizeof(views) - used,
            ",\n    {\"buffer\": 0, \"byteOffset\": %u, \"byteLength\": %u}", (unsigned)offset, (unsigned)sizes[index]);
        assert(wrote > 0 && used + (size_t)wrote < sizeof(views));
        used += (size_t)wrote;
        offset += sizes[index];
        SDL_free(parts[index]);
    }
    char *encoded = base64(buffer, total);
    free(buffer);
    const size_t capacity = strlen(encoded) + strlen(materials) + strlen(textures) + strlen(images) + 4096u;
    char *text = (char *)malloc(capacity);
    assert(text != NULL);
    const int wrote = snprintf(text, capacity,
        "{\n"
        "  \"asset\": {\"version\": \"2.0\"},\n"
        "  \"scene\": 0,\n"
        "  \"scenes\": [{\"nodes\": [0]}],\n"
        "  \"nodes\": [{\"mesh\": 0}],\n"
        "  \"meshes\": [{\"primitives\": [{\"attributes\": {\"POSITION\": 0}, \"indices\": 1, \"material\": 0}]}],\n"
        "  \"materials\": [%s],\n"
        "  \"textures\": [%s],\n"
        "  \"images\": [%s],\n"
        "  \"buffers\": [{\"byteLength\": %u, \"uri\": \"data:application/octet-stream;base64,%s\"}],\n"
        "  \"bufferViews\": [\n"
        "    {\"buffer\": 0, \"byteOffset\": 0, \"byteLength\": 36, \"target\": 34962},\n"
        "    {\"buffer\": 0, \"byteOffset\": 36, \"byteLength\": 6, \"target\": 34963}%s\n"
        "  ],\n"
        "  \"accessors\": [\n"
        "    {\"bufferView\": 0, \"componentType\": 5126, \"count\": 3, \"type\": \"VEC3\", \"min\": [0, 0, 0], "
        "\"max\": [1, 1, 1]},\n"
        "    {\"bufferView\": 1, \"componentType\": 5123, \"count\": 3, \"type\": \"SCALAR\", \"min\": [0], \"max\": [2]}\n"
        "  ]\n"
        "}\n",
        materials, textures, images, (unsigned)total, encoded, views);
    assert(wrote > 0 && (size_t)wrote < capacity);
    write_text(name, text);
    free(text);
    free(encoded);
}

static void put32(uint8_t *at, uint32_t value) {
    at[0] = (uint8_t)(value & 0xFFu);
    at[1] = (uint8_t)((value >> 8) & 0xFFu);
    at[2] = (uint8_t)((value >> 16) & 0xFFu);
    at[3] = (uint8_t)((value >> 24) & 0xFFu);
}

/* A .gltf whose one buffer is a base64 data URI, as a GLB: the JSON with that "uri" member replaced by a name, the
   buffer's bytes as the BIN chunk (what the buffer then refers to). */
static void write_glb(const char *from, const char *name) {
    size_t size = 0u;
    char *text = (char *)SDL_LoadFile(from, &size);
    assert(text != NULL);
    const char *buffers = strstr(text, "\"buffers\"");
    assert(buffers != NULL);
    const char *uri = strstr(buffers, "\"uri\"");
    assert(uri != NULL);
    const char *data = strstr(uri, "\"data:");
    assert(data != NULL && data - uri < 16);
    const char *payload = strstr(data, ";base64,");
    assert(payload != NULL);
    payload += 8;
    const char *end = strchr(payload, '"');
    assert(end != NULL);
    assert(strstr(end, "\"data:") == NULL);
    size_t bin_size = 0u;
    uint8_t *bin = unbase64(payload, (size_t)(end - payload), &bin_size);
    static const char replacement[] = "\"name\": \"glb\"";
    const size_t head = (size_t)(uri - text);
    const size_t tail = size - (size_t)(end + 1 - text);
    const size_t json_size = head + strlen(replacement) + tail;
    const size_t json_padded = (json_size + 3u) & ~(size_t)3u;
    const size_t bin_padded = (bin_size + 3u) & ~(size_t)3u;
    const size_t total = 12u + 8u + json_padded + 8u + bin_padded;
    uint8_t *glb = (uint8_t *)calloc(total, 1u);
    assert(glb != NULL);
    put32(glb, 0x46546C67u);
    put32(glb + 4, 2u);
    put32(glb + 8, (uint32_t)total);
    put32(glb + 12, (uint32_t)json_padded);
    put32(glb + 16, 0x4E4F534Au);
    uint8_t *json = glb + 20;
    memcpy(json, text, head);
    memcpy(json + head, replacement, strlen(replacement));
    memcpy(json + head + strlen(replacement), end + 1, tail);
    memset(json + json_size, ' ', json_padded - json_size);
    put32(json + json_padded, (uint32_t)bin_padded);
    put32(json + json_padded + 4, 0x004E4942u);
    memcpy(json + json_padded + 8, bin, bin_size);
    char to[PATH_CAPACITY];
    smoke_path(to, name);
    assert(SDL_SaveFile(to, glb, total));
    free(glb);
    free(bin);
    SDL_free(text);
}

static void write_gone_png(void) {
    copy_fixture("@sdf_terrain/crater.png", "gone.png");
}

static void write_smoke_files(void) {
    copy_fixture("@placeholder.png", "a.png");
    copy_fixture("@sdf_terrain/crater.png", "b.png");
    copy_fixture("@emission-blue.png", "c.png");
    copy_fixture("@placeholder.png", "placeholder.png");
    write_gone_png();
    {
        /* d.png: 160 x 160 (crater.png's size), a pattern of its own. */
        uint8_t *pixels = (uint8_t *)malloc(160u * 160u * 4u);
        assert(pixels != NULL);
        for (uint32_t y = 0u; y < 160u; ++y) {
            for (uint32_t x = 0u; x < 160u; ++x) {
                uint8_t *p = &pixels[(y * 160u + x) * 4u];
                p[0] = (uint8_t)(x * 3u + y);
                p[1] = (uint8_t)(y * 5u);
                p[2] = (uint8_t)((x ^ y) * 7u);
                p[3] = (uint8_t)(255u - x);
            }
        }
        char to[PATH_CAPACITY];
        smoke_path(to, "d.png");
        assert(btbh_gpu_write_png_rgba8(to, 160u, 160u, pixels) == BTBH_GPU_OK);
        free(pixels);
    }
    write_text("bad.png", "this is not an image, though its name says so; stb_image refuses it");
    /* (0 bytes: a read that fails without setting an SDL error.) */
    write_text("empty.png", "");
    write_text("garbage.gltf", "this file is not glTF, nor any model");
    write_text("nomesh.gltf",
        "{\"asset\": {\"version\": \"2.0\"}, \"scene\": 0, \"scenes\": [{\"nodes\": [0]}], \"nodes\": [{\"name\": "
        "\"empty\"}]}\n");
    char absent[PATH_CAPACITY];
    smoke_path(absent, "absent.gltf");
    (void)SDL_RemovePath(absent);
    char missing[PATH_CAPACITY];
    smoke_path(missing, "missing.png");
    (void)SDL_RemovePath(missing);

    /* m1: an albedo, an ORM, a normal and an emission over three images; then an ORM of one image. */
    write_model("m1.gltf",
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}, \"metallicRoughnessTexture\": {\"index\": 1}}, "
        "\"normalTexture\": {\"index\": 1}, \"emissiveTexture\": {\"index\": 2}, \"emissiveFactor\": [1, 1, 1]}, "
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 1}, \"metallicRoughnessTexture\": {\"index\": 0}}, "
        "\"occlusionTexture\": {\"index\": 0}}",
        "{\"source\": 0}, {\"source\": 1}, {\"source\": 2}",
        "{\"uri\": \"a.png\"}, {\"uri\": \"b.png\"}, {\"uri\": \"c.png\"}",
        NULL, 0u);
    /* m2: only what m1 made (the share cache's hits). */
    write_model("m2.gltf",
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}, \"metallicRoughnessTexture\": {\"index\": 1}}, "
        "\"normalTexture\": {\"index\": 1}}",
        "{\"source\": 0}, {\"source\": 1}",
        "{\"uri\": \"./a.png\"}, {\"uri\": \"b.png\"}",
        NULL, 0u);
    /* m3: embedded images, an ORM of one of them, the same image a normal too. */
    {
        static const char *const files[2] = { "@sdf_terrain/crater.png", "@emission-blue.png" };
        write_model("m3.gltf",
            "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 1}, \"metallicRoughnessTexture\": "
            "{\"index\": 0}}, \"occlusionTexture\": {\"index\": 0}, \"normalTexture\": {\"index\": 0}}",
            "{\"source\": 0}, {\"source\": 1}",
            "{\"bufferView\": 2, \"mimeType\": \"image/png\"}, {\"bufferView\": 3, \"mimeType\": \"image/png\"}",
            files, 2u);
    }
    /* m4: an ORM of one file by two spellings (two images), and of one image by two textures. */
    write_model("m4.gltf",
        "{\"pbrMetallicRoughness\": {\"metallicRoughnessTexture\": {\"index\": 1}}, \"occlusionTexture\": {\"index\": 0}}, "
        "{\"pbrMetallicRoughness\": {\"metallicRoughnessTexture\": {\"index\": 3}}, \"occlusionTexture\": {\"index\": 2}}",
        "{\"source\": 0}, {\"source\": 1}, {\"source\": 2}, {\"source\": 2}",
        "{\"uri\": \"c.png\"}, {\"uri\": \"./c.png\"}, {\"uri\": \"b.png\"}",
        NULL, 0u);
    /* orm_pair: ORMs of two images, of different sizes (composed at the larger, nearest) and of one size; an emission. */
    write_model("orm_pair.gltf",
        "{\"pbrMetallicRoughness\": {\"metallicRoughnessTexture\": {\"index\": 1}}, \"occlusionTexture\": {\"index\": 0}, "
        "\"emissiveTexture\": {\"index\": 1}}, "
        "{\"pbrMetallicRoughness\": {\"metallicRoughnessTexture\": {\"index\": 2}}, \"occlusionTexture\": {\"index\": 1}}",
        "{\"source\": 0}, {\"source\": 1}, {\"source\": 2}",
        "{\"uri\": \"a.png\"}, {\"uri\": \"d.png\"}, {\"uri\": \"b.png\"}",
        NULL, 0u);
    /* The failures: after an albedo and an ORM that load, a normal that doesn't decode, one that isn't there; an ORM's
       sources likewise. */
    write_model("bad_decode.gltf",
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}, \"metallicRoughnessTexture\": {\"index\": 1}}, "
        "\"normalTexture\": {\"index\": 2}}",
        "{\"source\": 0}, {\"source\": 1}, {\"source\": 2}",
        "{\"uri\": \"a.png\"}, {\"uri\": \"b.png\"}, {\"uri\": \"bad.png\"}",
        NULL, 0u);
    write_model("missing.gltf",
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}}, \"normalTexture\": {\"index\": 1}}",
        "{\"source\": 0}, {\"source\": 1}",
        "{\"uri\": \"c.png\"}, {\"uri\": \"missing.png\"}",
        NULL, 0u);
    write_model("bad_orm.gltf",
        "{\"pbrMetallicRoughness\": {\"metallicRoughnessTexture\": {\"index\": 0}}}",
        "{\"source\": 0}",
        "{\"uri\": \"bad.png\"}",
        NULL, 0u);
    write_model("missing_orm.gltf",
        "{\"pbrMetallicRoughness\": {\"metallicRoughnessTexture\": {\"index\": 1}}, \"occlusionTexture\": {\"index\": 0}}",
        "{\"source\": 0}, {\"source\": 1}",
        "{\"uri\": \"missing.png\"}, {\"uri\": \"b.png\"}",
        NULL, 0u);
    /* An empty image file, the first slot's (no read before it), a normal after it; an ORM's occlusion likewise. */
    write_model("empty.gltf",
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}}, \"normalTexture\": {\"index\": 1}}",
        "{\"source\": 0}, {\"source\": 1}",
        "{\"uri\": \"empty.png\"}, {\"uri\": \"a.png\"}",
        NULL, 0u);
    write_model("empty_orm.gltf",
        "{\"pbrMetallicRoughness\": {\"metallicRoughnessTexture\": {\"index\": 1}}, "
        "\"occlusionTexture\": {\"index\": 0}}",
        "{\"source\": 0}, {\"source\": 1}",
        "{\"uri\": \"empty.png\"}, {\"uri\": \"b.png\"}",
        NULL, 0u);
    /* The first slot fails (an embedded image that isn't one) with embedded images after it. */
    {
        static const char *const files[3] = {
            "these embedded bytes are not an image", "@sdf_terrain/crater.png", "@emission-blue.png" };
        write_model("bad_embedded_first.gltf",
            "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}}, \"normalTexture\": {\"index\": 1}, "
            "\"emissiveTexture\": {\"index\": 2}}",
            "{\"source\": 0}, {\"source\": 1}, {\"source\": 2}",
            "{\"bufferView\": 2, \"mimeType\": \"image/png\"}, {\"bufferView\": 3, \"mimeType\": \"image/png\"}, "
            "{\"bufferView\": 4, \"mimeType\": \"image/png\"}",
            files, 3u);
    }
    /* hit_a makes gone.png's texture (shared); hit_b asks for it after the file is gone. */
    write_model("hit_a.gltf",
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}}}",
        "{\"source\": 0}",
        "{\"uri\": \"gone.png\"}",
        NULL, 0u);
    write_model("hit_b.gltf",
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}}, \"normalTexture\": {\"index\": 1}}",
        "{\"source\": 0}, {\"source\": 1}",
        "{\"uri\": \"gone.png\"}, {\"uri\": \"c.png\"}",
        NULL, 0u);
    /* hit_empty: gone.png (the share cache gives it; the prepare's read of it fails, setting SDL's error on the
       preparing thread), then empty.png (its read fails without one): the create must report what load_ex reports for
       empty.png, not gone.png's error (N1's clearing before each image). */
    write_model("hit_empty.gltf",
        "{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}}, \"normalTexture\": {\"index\": 1}}",
        "{\"source\": 0}, {\"source\": 1}",
        "{\"uri\": \"gone.png\"}, {\"uri\": \"empty.png\"}",
        NULL, 0u);
    /* position_vec2: a POSITION of VEC2, which the unpack refuses without setting an SDL error. */
    {
        char text[2048];
        const int wrote = snprintf(text, sizeof(text),
            "{\n"
            "  \"asset\": {\"version\": \"2.0\"},\n"
            "  \"scene\": 0,\n"
            "  \"scenes\": [{\"nodes\": [0]}],\n"
            "  \"nodes\": [{\"mesh\": 0}],\n"
            "  \"meshes\": [{\"primitives\": [{\"attributes\": {\"POSITION\": 0}, \"indices\": 1}]}],\n"
            "  \"buffers\": [{\"byteLength\": 42, \"uri\": \"data:application/octet-stream;base64,%s\"}],\n"
            "  \"bufferViews\": [\n"
            "    {\"buffer\": 0, \"byteOffset\": 0, \"byteLength\": 36, \"target\": 34962},\n"
            "    {\"buffer\": 0, \"byteOffset\": 36, \"byteLength\": 6, \"target\": 34963}\n"
            "  ],\n"
            "  \"accessors\": [\n"
            "    {\"bufferView\": 0, \"componentType\": 5126, \"count\": 3, \"type\": \"VEC2\", \"min\": [0, 0], "
            "\"max\": [1, 1]},\n"
            "    {\"bufferView\": 1, \"componentType\": 5123, \"count\": 3, \"type\": \"SCALAR\", \"min\": [0], "
            "\"max\": [2]}\n"
            "  ]\n"
            "}\n",
            triangle_geometry);
        assert(wrote > 0 && (size_t)wrote < sizeof(text));
        write_text("position_vec2.gltf", text);
    }
    /* big: BIG_IMAGES copies of noise.png (1024 x 1024 of noise: a slow decode, about 4 MB of PNG each), material i's
       albedo image i and its normal image i + 1. */
    {
        uint8_t *pixels = (uint8_t *)malloc(NOISE_SIZE * NOISE_SIZE * 4u);
        assert(pixels != NULL);
        uint32_t state = 0x9E3779B9u;
        for (uint32_t index = 0u; index < NOISE_SIZE * NOISE_SIZE * 4u; ++index) {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            pixels[index] = (uint8_t)(state >> 24);
        }
        char noise[PATH_CAPACITY];
        smoke_path(noise, "noise.png");
        assert(btbh_gpu_write_png_rgba8(noise, NOISE_SIZE, NOISE_SIZE, pixels) == BTBH_GPU_OK);
        free(pixels);
        char materials[2048];
        char textures[512];
        char images[512];
        size_t m = 0u;
        size_t t = 0u;
        size_t i = 0u;
        for (uint32_t index = 0u; index < BIG_IMAGES; ++index) {
            char name[32];
            (void)snprintf(name, sizeof(name), "big%u.png", (unsigned)index);
            copy_file(noise, name);
            const char *separator = index > 0u ? ", " : "";
            m += (size_t)snprintf(materials + m, sizeof(materials) - m,
                "%s{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": %u}}, \"normalTexture\": {\"index\": %u}}",
                separator, (unsigned)index, (unsigned)((index + 1u) % BIG_IMAGES));
            t += (size_t)snprintf(textures + t, sizeof(textures) - t, "%s{\"source\": %u}", separator, (unsigned)index);
            i += (size_t)snprintf(images + i, sizeof(images) - i, "%s{\"uri\": \"%s\"}", separator, name);
            assert(m < sizeof(materials) && t < sizeof(textures) && i < sizeof(images));
        }
        write_model("big.gltf", materials, textures, images, NULL, 0u);
    }
    /* GLBs: the fixtures' and the smoke's (nested/ reaches placeholder.png through ".."). */
    char nested[PATH_CAPACITY];
    smoke_path(nested, "nested");
    (void)SDL_CreateDirectory(nested);
    char from[PATH_CAPACITY];
    call_path("@skinned-two-part.gltf", from);
    write_glb(from, "skinned-two-part.glb");
    call_path("@flat-cube-skinned.gltf", from);
    write_glb(from, "flat-cube-skinned.glb");
    call_path("@layered-rig.gltf", from);
    write_glb(from, "layered-rig.glb");
    call_path("@nested/shared-texture-material.gltf", from);
    write_glb(from, "nested/shared-texture-material.glb");
    smoke_path(from, "m3.gltf");
    write_glb(from, "m3.glb");
    smoke_path(from, "bad_embedded_first.gltf");
    write_glb(from, "bad_embedded_first.glb");
}

/* ------------------------------------------------------------------------------------------------- the calls */

typedef enum Expect {
    EXPECT_OK = 0,          /* both make the model */
    EXPECT_CREATE_FAILS,    /* the prepare succeeds; the create fails as load_ex does */
    EXPECT_PREPARE_FAILS,   /* the prepare fails as load_ex does */
    EXPECT_PREPARE_REFUSES  /* the prepare fails to parse ("Could not parse glTF model"); load_ex tries Assimp */
} Expect;

enum {
    CALL_PAIR = 1u,          /* prepared at once with the next call, on two threads */
    CALL_ELSEWHERE = 2u,     /* created first on a window without the share cache's texture (it fails there) */
    CALL_REMOVE_GONE = 4u,   /* gone.png removed after it */
    CALL_DESTROY_AFTER = 8u, /* every third live model destroyed after it, in both windows */
    CALL_ONCE = 16u,         /* the first run only (the corner limit: 179 MB of indices each) */
    CALL_STALE_ERROR = 32u,  /* from memory: its preparing thread leaves an unrelated SDL error first (STALE_ERROR), and
                                the device thread one before load_ex and the create (DEVICE_STALE_ERROR) */
    CALL_HOLD = 64u          /* with decode workers, they are held back while it is prepared: every take runs its job on
                                the preparing thread */
};

typedef struct SmokeCall {
    const char *file;
    uint32_t flags;
    bool memory;
    Expect expect;
    uint32_t special;
} SmokeCall;

static const SmokeCall smoke_calls[] = {
    { "@winding-cube.gltf", 0u, false, EXPECT_OK, 0u },
    { "@flat-cube.gltf", 0u, true, EXPECT_OK, 0u },
    { "@flat-cube-mirrored.gltf", 0u, false, EXPECT_OK, 0u },
    { "@flat-cube-unindexed.gltf", 0u, true, EXPECT_OK, 0u },
    { "@flat-cube-small-mirror.gltf", 0u, false, EXPECT_OK, 0u },
    { "@flat-cube-uv.gltf", 0u, true, EXPECT_OK, 0u },
    { "@flat-cube-uv-nodes.gltf", 0u, false, EXPECT_OK, 0u },
    { "@flat-transformed.gltf", 0u, true, EXPECT_OK, 0u },
    { "@winding-cube-mirrored.gltf", 0u, false, EXPECT_OK, 0u },
    { "@winding-cube-unindexed.gltf", 0u, true, EXPECT_OK, 0u },
    { "@winding-cube-small-mirror.gltf", 0u, false, EXPECT_OK, 0u },
    { "@winding-cube-uv-nodes.gltf", 0u, true, EXPECT_OK, 0u },
    { "@sparse-attributes-and-indices.gltf", 0u, true, EXPECT_OK, 0u },
    { "@instanced-transformed-default-material.gltf", FLAG_SHARE, false, EXPECT_OK, 0u },
    { "@skinned-quad.gltf", 0u, false, EXPECT_OK, 0u },
    { "@skinned-two-part.gltf", 0u, true, EXPECT_OK, 0u },
    { "@flat-cube-skinned.gltf", 0u, false, EXPECT_OK, 0u },
    { "@winding-cube-skinned.gltf", 0u, true, EXPECT_OK, 0u },
    { "@layered-rig.gltf", 0u, false, EXPECT_OK, 0u },
    { "@layered-rig-negated-dig.gltf", 0u, true, EXPECT_OK, 0u },
    { "@root-after-children-skin.gltf", 0u, false, EXPECT_PREPARE_FAILS, 0u }, /* a skin, no mesh */
    { "skinned-two-part.glb", 0u, true, EXPECT_OK, 0u },
    { "flat-cube-skinned.glb", FLAG_SHARE, false, EXPECT_OK, 0u },
    { "layered-rig.glb", 0u, true, EXPECT_OK, 0u },
    { "@external-texture-triangle.gltf", 0u, false, EXPECT_OK, 0u },
    { "@external-texture-triangle.gltf", FLAG_SHARE, true, EXPECT_OK, 0u },
    { "@material-factor-triangle.gltf", FLAG_SHARE, false, EXPECT_OK, 0u },
    { "@nested/shared-texture-material.gltf", 0u, true, EXPECT_OK, 0u },
    { "@nested/shared-texture-material.gltf", FLAG_SHARE, false, EXPECT_OK, 0u },
    { "nested/shared-texture-material.glb", FLAG_SHARE, true, EXPECT_OK, 0u },
    { "nested/shared-texture-material.glb", 0u, false, EXPECT_OK, 0u },
    { "m1.gltf", FLAG_SHARE, false, EXPECT_OK, CALL_PAIR },
    { "m2.gltf", FLAG_SHARE, true, EXPECT_OK, 0u },
    { "m3.gltf", FLAG_SHARE, false, EXPECT_OK, 0u },
    { "m3.glb", FLAG_SHARE, true, EXPECT_OK, 0u },
    { "m3.glb", 0u, false, EXPECT_OK, 0u },
    { "m4.gltf", FLAG_SHARE, true, EXPECT_OK, CALL_PAIR },
    { "orm_pair.gltf", FLAG_SHARE, false, EXPECT_OK, 0u },
    { "orm_pair.gltf", 0u, true, EXPECT_OK, 0u },
    { "m1.gltf", 0u, true, EXPECT_OK, 0u },
    { "m1.gltf", FLAG_SHARE | FLAG_IGNORE, false, EXPECT_OK, 0u },
    { "bad_decode.gltf", FLAG_SHARE, false, EXPECT_CREATE_FAILS, 0u },
    { "missing.gltf", FLAG_SHARE, true, EXPECT_CREATE_FAILS, 0u },
    { "bad_orm.gltf", FLAG_SHARE, false, EXPECT_CREATE_FAILS, 0u },
    { "missing_orm.gltf", FLAG_SHARE, true, EXPECT_CREATE_FAILS, 0u },
    { "@corrupt-embedded-texture-triangle.gltf", FLAG_SHARE, false, EXPECT_CREATE_FAILS, 0u },
    { "@corrupt-embedded-texture-triangle.gltf", FLAG_IGNORE, true, EXPECT_OK, 0u },
    { "bad_decode.gltf", 0u, true, EXPECT_CREATE_FAILS, 0u },
    { "bad_embedded_first.gltf", FLAG_SHARE, false, EXPECT_CREATE_FAILS, 0u },
    { "bad_embedded_first.glb", FLAG_SHARE, true, EXPECT_CREATE_FAILS, 0u },
    { "empty.gltf", FLAG_SHARE, true, EXPECT_CREATE_FAILS, CALL_STALE_ERROR | CALL_HOLD },
    { "empty_orm.gltf", 0u, true, EXPECT_CREATE_FAILS, CALL_STALE_ERROR },
    { "bad_decode.gltf", FLAG_SHARE | FLAG_IGNORE, false, EXPECT_OK, CALL_DESTROY_AFTER },
    { "@flat-corner-limit.gltf", 0u, false, EXPECT_PREPARE_FAILS, CALL_ONCE },
    { "nomesh.gltf", 0u, true, EXPECT_PREPARE_FAILS, 0u },
    { "position_vec2.gltf", 0u, true, EXPECT_PREPARE_FAILS, CALL_STALE_ERROR },
    { "garbage.gltf", 0u, false, EXPECT_PREPARE_REFUSES, 0u },
    { "absent.gltf", 0u, false, EXPECT_PREPARE_REFUSES, 0u },
    { "hit_a.gltf", FLAG_SHARE, false, EXPECT_OK, CALL_REMOVE_GONE },
    { "hit_b.gltf", FLAG_SHARE, true, EXPECT_OK, CALL_ELSEWHERE },
    { "hit_empty.gltf", FLAG_SHARE, false, EXPECT_CREATE_FAILS, CALL_HOLD },
    { "hit_b.gltf", 0u, false, EXPECT_CREATE_FAILS, 0u },
    { "m1.gltf", FLAG_SHARE, true, EXPECT_OK, 0u },
    { "@nested/shared-texture-material.gltf", FLAG_SHARE, false, EXPECT_OK, 0u },
    { "@layered-rig.gltf", 0u, true, EXPECT_OK, 0u },
};
#define SMOKE_CALL_COUNT ((uint32_t)(sizeof(smoke_calls) / sizeof(smoke_calls[0])))

static const char *flag_words(uint32_t flags) {
    switch (flags & (FLAG_SHARE | FLAG_IGNORE)) {
        case FLAG_SHARE: return " share";
        case FLAG_IGNORE: return " ignore-textures";
        case FLAG_SHARE | FLAG_IGNORE: return " share ignore-textures";
        default: return "";
    }
}

/* ------------------------------------------------------------------------------------------------- the prepares */

typedef struct PrepareCall {
    char path[PATH_CAPACITY];
    uint32_t flags;
    bool memory;
    bool stale_error;
    BTBHGPUModelReport report;
    BTBHGPUModelPrepared *prepared;
    SDL_ThreadID thread;
} PrepareCall;

static int SDLCALL prepare_thread(void *data) {
    PrepareCall *call = (PrepareCall *)data;
    call->thread = SDL_GetCurrentThreadID();
    memset(&call->report, 0, sizeof(call->report));
    if (call->memory) {
        size_t size = 0u;
        void *bytes = SDL_LoadFile(call->path, &size);
        if (bytes != NULL) {
            if (call->stale_error) {
                /* (As a host thread may hold one from earlier work, after its own read, which cleared SDL's: no read
                   of the prepare's before the empty image's, so only the prepare's own clearing keeps it out.) */
                (void)SDL_SetError("%s", STALE_ERROR);
            }
            call->prepared = btbh_gpu_model_prepare_memory(bytes, size, call->path, call->flags, &call->report);
            /* (Read during the call only: overwritten before it is freed.) */
            memset(bytes, 0xCD, size);
            SDL_free(bytes);
            return 0;
        }
    }
    call->prepared = btbh_gpu_model_prepare(call->path, call->flags, &call->report);
    return 0;
}

static void prepare_call_set(PrepareCall *prepare, const SmokeCall *call) {
    memset(prepare, 0, sizeof(*prepare));
    call_path(call->file, prepare->path);
    prepare->flags = call->flags;
    prepare->memory = call->memory;
    prepare->stale_error = (call->special & CALL_STALE_ERROR) != 0u;
}

/* The calls prepared at once, each on a thread of its own. */
static void prepare_at_once(PrepareCall *calls, uint32_t count) {
    SDL_Thread *threads[2];
    assert(count <= 2u);
    for (uint32_t index = 0u; index < count; ++index) {
        threads[index] = SDL_CreateThread(prepare_thread, "btbh_prepare", &calls[index]);
        assert(threads[index] != NULL);
    }
    for (uint32_t index = 0u; index < count; ++index) {
        SDL_WaitThread(threads[index], NULL);
        CHECK(calls[index].thread != SDL_GetCurrentThreadID(), "a prepare ran on the device thread");
    }
}

/* ------------------------------------------------------------------------------------------------- comparisons */

/* A window's side of the run: its models in creation order (NULL once gone) and the textures met so far (each with the
   hash of its texels), whose order says which slots share one. */
typedef struct Side {
    BTBHGPUWindow *window;
    BTBHGPUModel *models[MAX_MODELS];
    uint32_t model_total;
    const BTBHGPUTexture *textures[MAX_TEXTURES];
    uint64_t hashes[MAX_TEXTURES];
    uint32_t texture_total;
} Side;

typedef struct Counts {
    uint32_t loads;
    uint32_t creates;
    uint32_t prepares;
} Counts;

static bool same_string(const char *x, const char *y) {
    return x == NULL ? y == NULL : y != NULL && strcmp(x, y) == 0;
}

static bool same_bytes(const void *x, const void *y, size_t size) {
    tally.cpu_bytes += size;
    return size == 0u || (x != NULL && y != NULL && memcmp(x, y, size) == 0);
}

static int32_t texture_ordinal(Side *side, const BTBHGPUTexture *texture) {
    if (texture == NULL) {
        return -1;
    }
    for (uint32_t index = 0u; index < side->texture_total; ++index) {
        if (side->textures[index] == texture) {
            return (int32_t)index;
        }
    }
    assert(side->texture_total < MAX_TEXTURES);
    const uint32_t index = side->texture_total++;
    side->textures[index] = texture;
    side->hashes[index] = texture_hash(side->window, texture);
    return (int32_t)index;
}

/* (A destroy frees textures, whose addresses a later texture may take: both sides forget them together.) */
static void forget_textures(Side *a, Side *b) {
    a->texture_total = 0u;
    b->texture_total = 0u;
}

static void compare_share(const char *what, const Side *a, const BTBHGPUModelTextureShare *x, const Side *b,
    const BTBHGPUModelTextureShare *y) {
    CHECK(x->owner == a->window && y->owner == b->window, "%s: a share's owner", what);
    CHECK(same_string(x->path, y->path) && same_string(x->second_path, y->second_path),
        "%s: share keys %s + %s, %s + %s", what, x->path != NULL ? x->path : "-",
        x->second_path != NULL ? x->second_path : "-", y->path != NULL ? y->path : "-",
        y->second_path != NULL ? y->second_path : "-");
    CHECK(x->format == y->format && x->composed_orm == y->composed_orm && x->reference_count == y->reference_count,
        "%s: share format %d, %d, ORM %d, %d, references %u, %u", what, (int)x->format, (int)y->format,
        (int)x->composed_orm, (int)y->composed_orm, (unsigned)x->reference_count, (unsigned)y->reference_count);
}

static void compare_textures(const char *what, Side *a, const BTBHGPUTexture *x, Side *b, const BTBHGPUTexture *y) {
    const uint32_t before = a->texture_total;
    const int32_t ox = texture_ordinal(a, x);
    const int32_t oy = texture_ordinal(b, y);
    CHECK(ox == oy, "%s: load_ex's texture %d, the create's %d (which slots share one)", what, (int)ox, (int)oy);
    if (x == NULL || y == NULL) {
        CHECK(x == NULL && y == NULL, "%s: one has a texture, the other none", what);
        return;
    }
    if (a->texture_total > before) {
        tally.textures += 1u;
    }
    CHECK(x->owner == a->window && y->owner == b->window, "%s: a texture's owner", what);
    CHECK(x->width == y->width && x->height == y->height && x->format == y->format && x->mip_count == y->mip_count &&
            x->layer_count == y->layer_count && x->color_target == y->color_target && x->heights == NULL &&
            y->heights == NULL,
        "%s: %ux%u format %d, %u mips against %ux%u format %d, %u mips", what, (unsigned)x->width,
        (unsigned)x->height, (int)x->format, (unsigned)x->mip_count, (unsigned)y->width, (unsigned)y->height,
        (int)y->format, (unsigned)y->mip_count);
    if (ox >= 0 && oy >= 0) {
        CHECK(a->hashes[ox] == b->hashes[oy], "%s: the texels differ", what);
    }
    CHECK((x->share == NULL) == (y->share == NULL), "%s: one texture is shared, the other not", what);
    if (x->share != NULL && y->share != NULL) {
        CHECK(x->share->texture == x && y->share->texture == y, "%s: a share's texture", what);
        compare_share(what, a, x->share, b, y->share);
    }
}

static bool same_float(float x, float y) {
    return memcmp(&x, &y, sizeof(float)) == 0;
}

static void compare_materials(const char *what, Side *a, const BTBHGPUModel *x, Side *b, const BTBHGPUModel *y) {
    for (uint32_t index = 0u; index < x->material_count && index < y->material_count; ++index) {
        const BTBHGPUModelMaterialInfo *m = &x->materials[index];
        const BTBHGPUModelMaterialInfo *n = &y->materials[index];
        CHECK(m->albedo_red == n->albedo_red && m->albedo_green == n->albedo_green && m->albedo_blue == n->albedo_blue &&
                m->albedo_alpha == n->albedo_alpha && m->emission_red == n->emission_red &&
                m->emission_green == n->emission_green && m->emission_blue == n->emission_blue &&
                m->emission_alpha == n->emission_alpha,
            "%s: material %u's colours", what, (unsigned)index);
        CHECK(same_float(m->normal_scale, n->normal_scale) && same_float(m->occlusion, n->occlusion) &&
                same_float(m->roughness, n->roughness) && same_float(m->metalness, n->metalness) &&
                same_float(m->emission_energy, n->emission_energy) && same_float(m->alpha_cutoff, n->alpha_cutoff),
            "%s: material %u's factors", what, (unsigned)index);
        CHECK(m->unlit_enabled == n->unlit_enabled && m->double_sided_enabled == n->double_sided_enabled &&
                m->transparency_enabled == n->transparency_enabled && m->reserved == n->reserved,
            "%s: material %u's switches", what, (unsigned)index);
        char slot[512];
        (void)snprintf(slot, sizeof(slot), "%s, material %u's albedo", what, (unsigned)index);
        compare_textures(slot, a, m->albedo_texture, b, n->albedo_texture);
        (void)snprintf(slot, sizeof(slot), "%s, material %u's normal", what, (unsigned)index);
        compare_textures(slot, a, m->normal_texture, b, n->normal_texture);
        (void)snprintf(slot, sizeof(slot), "%s, material %u's ORM", what, (unsigned)index);
        compare_textures(slot, a, m->orm_texture, b, n->orm_texture);
        (void)snprintf(slot, sizeof(slot), "%s, material %u's emission", what, (unsigned)index);
        compare_textures(slot, a, m->emission_texture, b, n->emission_texture);
    }
}

static int32_t block_index(const BTBHGPUGeometryArena *arena, const BTBHGPUGeometryBlock *block) {
    for (uint32_t index = 0u; index < arena->block_count; ++index) {
        if (arena->blocks[index] == block) {
            return (int32_t)index;
        }
    }
    return -1;
}

/* Each primitive's range of a buffer, read back from both and compared. */
static void compare_range(const char *what, BTBHGPUWindow *wa, SDL_GPUBuffer *x, BTBHGPUWindow *wb, SDL_GPUBuffer *y,
    uint32_t offset, uint32_t size) {
    if (size == 0u || x == NULL || y == NULL) {
        CHECK(size == 0u, "%s: no buffer to read %u bytes from", what, (unsigned)size);
        return;
    }
    uint8_t *p = read_buffer(wa, x, offset, size);
    uint8_t *q = read_buffer(wb, y, offset, size);
    CHECK(memcmp(p, q, size) == 0, "%s: %u bytes at %u differ on the GPU", what, (unsigned)size, (unsigned)offset);
    tally.gpu_bytes += 2u * (uint64_t)size;
    free(p);
    free(q);
}

static void compare_models(const char *what, Side *a, const BTBHGPUModel *x, Side *b, const BTBHGPUModel *y) {
    tally.models += 1u;
    CHECK(x->owner == a->window && y->owner == b->window, "%s: a model's owner", what);
    CHECK(x->primitive_count == y->primitive_count && x->material_count == y->material_count,
        "%s: %u meshes and %u materials against %u and %u", what, (unsigned)x->primitive_count,
        (unsigned)x->material_count, (unsigned)y->primitive_count, (unsigned)y->material_count);
    CHECK(same_bytes(x->minimum, y->minimum, sizeof(x->minimum)) && same_bytes(x->maximum, y->maximum,
        sizeof(x->maximum)), "%s: the bounds", what);
    CHECK(strcmp(x->debug_name, y->debug_name) == 0, "%s: debug names %s and %s", what, x->debug_name, y->debug_name);
    for (uint32_t index = 0u; index < x->primitive_count && index < y->primitive_count; ++index) {
        const BTBHGPUModelPrimitive *p = &x->primitives[index];
        const BTBHGPUModelPrimitive *q = &y->primitives[index];
        tally.primitives += 1u;
        CHECK(p->vertex_base == q->vertex_base && p->first_index == q->first_index,
            "%s: primitive %u at vertex %d, index %u against %d, %u", what, (unsigned)index, (int)p->vertex_base,
            (unsigned)p->first_index, (int)q->vertex_base, (unsigned)q->first_index);
        CHECK(p->vertex_count == q->vertex_count && p->index_count == q->index_count,
            "%s: primitive %u's %u vertices, %u indices against %u, %u", what, (unsigned)index,
            (unsigned)p->vertex_count, (unsigned)p->index_count, (unsigned)q->vertex_count, (unsigned)q->index_count);
        CHECK(p->material_slot == q->material_slot && p->skin_index == q->skin_index,
            "%s: primitive %u's material %d, skin %d against %d, %d", what, (unsigned)index, (int)p->material_slot,
            (int)p->skin_index, (int)q->material_slot, (int)q->skin_index);
        const int32_t pv = block_index(&a->window->vertex_arena, p->vertex_block);
        const int32_t qv = block_index(&b->window->vertex_arena, q->vertex_block);
        CHECK(pv >= 0 && pv == qv && p->vertex_buffer == p->vertex_block->buffer &&
            q->vertex_buffer == q->vertex_block->buffer, "%s: primitive %u's vertex blocks %d, %d", what,
            (unsigned)index, (int)pv, (int)qv);
        CHECK((p->index_block == NULL) == (q->index_block == NULL) && (p->indices == NULL) == (q->indices == NULL),
            "%s: primitive %u: one has indices, the other not", what, (unsigned)index);
        if (p->index_block != NULL && q->index_block != NULL) {
            const int32_t pi = block_index(&a->window->index_arena, p->index_block);
            const int32_t qi = block_index(&b->window->index_arena, q->index_block);
            CHECK(pi >= 0 && pi == qi && p->index_buffer == p->index_block->buffer &&
                q->index_buffer == q->index_block->buffer, "%s: primitive %u's index blocks %d, %d", what,
                (unsigned)index, (int)pi, (int)qi);
        }
        const uint32_t vertex_count = SDL_min(p->vertex_count, q->vertex_count);
        const uint32_t index_count = SDL_min(p->index_count, q->index_count);
        CHECK(same_bytes(p->positions, q->positions, (size_t)vertex_count * 3u * sizeof(float)),
            "%s: primitive %u's positions", what, (unsigned)index);
        CHECK(same_bytes(p->indices, q->indices, (size_t)index_count * sizeof(uint32_t)),
            "%s: primitive %u's indices", what, (unsigned)index);
        CHECK(p->joint_bound_count == q->joint_bound_count && (p->joint_bounds == NULL) == (q->joint_bounds == NULL) &&
                same_bytes(p->joint_bounds, q->joint_bounds,
                    (size_t)SDL_min(p->joint_bound_count, q->joint_bound_count) * 6u * sizeof(float)),
            "%s: primitive %u's joint bounds (%u, %u)", what, (unsigned)index, (unsigned)p->joint_bound_count,
            (unsigned)q->joint_bound_count);
        if (p->vertex_base == q->vertex_base && p->vertex_base >= 0) {
            compare_range(what, a->window, p->vertex_buffer, b->window, q->vertex_buffer,
                (uint32_t)p->vertex_base * MODEL_VERTEX_BYTES, vertex_count * MODEL_VERTEX_BYTES);
        }
        if (p->indices != NULL && q->indices != NULL && p->first_index == q->first_index) {
            compare_range(what, a->window, p->index_buffer, b->window, q->index_buffer,
                p->first_index * (uint32_t)sizeof(uint32_t), index_count * (uint32_t)sizeof(uint32_t));
        }
    }
    compare_materials(what, a, x, b, y);
}

static void compare_arena(const char *what, const char *which, BTBHGPUWindow *wa, const BTBHGPUGeometryArena *x,
    BTBHGPUWindow *wb, const BTBHGPUGeometryArena *y) {
    CHECK(x->block_count == y->block_count, "%s: %s arena of %u blocks against %u", what, which,
        (unsigned)x->block_count, (unsigned)y->block_count);
    for (uint32_t index = 0u; index < x->block_count && index < y->block_count; ++index) {
        const BTBHGPUGeometryBlock *p = x->blocks[index];
        const BTBHGPUGeometryBlock *q = y->blocks[index];
        CHECK(p->capacity == q->capacity && p->used_bytes == q->used_bytes && p->live == q->live &&
                p->retired == q->retired && (p->buffer == NULL) == (q->buffer == NULL),
            "%s: %s block %u: capacity %u, used %llu, live %u, retired %u against %u, %llu, %u, %u", what, which,
            (unsigned)index, (unsigned)p->capacity, (unsigned long long)p->used_bytes, (unsigned)p->live,
            (unsigned)p->retired, (unsigned)q->capacity, (unsigned long long)q->used_bytes, (unsigned)q->live,
            (unsigned)q->retired);
        /* (Since 0.40.0 freed ranges are reused: the free runs, by offset, are the layout.) */
        bool same_runs = p->run_count == q->run_count;
        for (uint32_t run = 0u; same_runs && run < p->run_count; ++run) {
            same_runs = p->runs[run].offset == q->runs[run].offset && p->runs[run].size == q->runs[run].size;
        }
        CHECK(same_runs, "%s: %s block %u: %u free runs against %u, or at other places", what, which,
            (unsigned)index, (unsigned)p->run_count, (unsigned)q->run_count);
        /* The bytes up to the block's free tail (holes included: both windows wrote the same, in step). */
        const uint32_t end = p->run_count > 0u && p->runs[p->run_count - 1u].offset + p->runs[p->run_count - 1u].size ==
            p->capacity ? p->runs[p->run_count - 1u].offset : p->capacity;
        if (p->buffer != NULL && q->buffer != NULL && same_runs && end > 0u) {
            char where[512];
            (void)snprintf(where, sizeof(where), "%s: %s block %u", what, which, (unsigned)index);
            compare_range(where, wa, p->buffer, wb, q->buffer, 0u, end);
        }
    }
}

static void compare_windows(const char *what, Side *a, Side *b) {
    CHECK(texture_count(a->window) == texture_count(b->window), "%s: %u textures against %u", what,
        (unsigned)texture_count(a->window), (unsigned)texture_count(b->window));
    CHECK(model_count(a->window) == model_count(b->window), "%s: %u models against %u", what,
        (unsigned)model_count(a->window), (unsigned)model_count(b->window));
    CHECK(share_count(a->window) == share_count(b->window), "%s: %u shares against %u", what,
        (unsigned)share_count(a->window), (unsigned)share_count(b->window));
    const BTBHGPUModelTextureShare *x = a->window->model_texture_share_head;
    const BTBHGPUModelTextureShare *y = b->window->model_texture_share_head;
    for (uint32_t index = 0u; x != NULL && y != NULL; ++index, x = x->next, y = y->next) {
        char share[512];
        (void)snprintf(share, sizeof(share), "%s, share %u", what, (unsigned)index);
        compare_share(share, a, x, b, y);
        compare_textures(share, a, x->texture, b, y->texture);
    }
    compare_arena(what, "vertex", a->window, &a->window->vertex_arena, b->window, &b->window->vertex_arena);
    compare_arena(what, "index", a->window, &a->window->index_arena, b->window, &b->window->index_arena);
}

static void compare_reports(const char *what, const BTBHGPUModelReport *x, const BTBHGPUModelReport *y) {
    const float xb[6] = { x->minimum_x, x->minimum_y, x->minimum_z, x->maximum_x, x->maximum_y, x->maximum_z };
    const float yb[6] = { y->minimum_x, y->minimum_y, y->minimum_z, y->maximum_x, y->maximum_y, y->maximum_z };
    CHECK(x->result == y->result && same_bytes(xb, yb, sizeof(xb)) && x->mesh_count == y->mesh_count &&
            x->material_count == y->material_count && strcmp(x->message, y->message) == 0,
        "%s: reports %d \"%s\" (%u meshes, %u materials) against %d \"%s\" (%u, %u)", what, (int)x->result, x->message,
        (unsigned)x->mesh_count, (unsigned)x->material_count, (int)y->result, y->message, (unsigned)y->mesh_count,
        (unsigned)y->material_count);
}

typedef struct UploadDelta {
    uint64_t uploads[BTBH_GPU_UPLOAD_KIND_COUNT];
    uint64_t own[BTBH_GPU_UPLOAD_KIND_COUNT];
} UploadDelta;

static void upload_delta(const BTBHGPUUploadStats *before, UploadDelta *delta) {
    BTBHGPUUploadStats after;
    btbh_gpu_upload_stats(&after);
    for (uint32_t kind = 0u; kind < BTBH_GPU_UPLOAD_KIND_COUNT; ++kind) {
        delta->uploads[kind] = after.uploads[kind] - before->uploads[kind];
        delta->own[kind] = after.own_submits[kind] - before->own_submits[kind];
    }
}

static void compare_uploads(const char *what, const UploadDelta *x, const UploadDelta *y) {
    for (uint32_t kind = 0u; kind < BTBH_GPU_UPLOAD_KIND_COUNT; ++kind) {
        CHECK(x->uploads[kind] == y->uploads[kind] && x->own[kind] == y->own[kind],
            "%s: uploads of kind %u: %llu (%llu own) against %llu (%llu)", what, (unsigned)kind,
            (unsigned long long)x->uploads[kind], (unsigned long long)x->own[kind],
            (unsigned long long)y->uploads[kind], (unsigned long long)y->own[kind]);
    }
}

/* ------------------------------------------------------------------------------------------------- a call */

typedef struct Outcome {
    BTBHGPUModel *model;
    BTBHGPUModelReport report;
    char error[512];
    UploadDelta uploads;
} Outcome;

/* (The device thread's SDL error before load_ex and the create: DEVICE_STALE_ERROR for a CALL_STALE_ERROR call, set
   by run_call; else cleared.) */
static const char *device_error_before;

static void set_device_error_before(void) {
    if (device_error_before != NULL) {
        (void)SDL_SetError("%s", device_error_before);
    } else {
        SDL_ClearError();
    }
}

static void load_with(BTBHGPUWindow *window, const char *path, uint32_t flags, Outcome *out, Counts *counts) {
    memset(out, 0, sizeof(*out));
    set_device_error_before();
    BTBHGPUUploadStats before;
    btbh_gpu_upload_stats(&before);
    out->model = btbh_gpu_window_model_load_ex(window, path, flags, &out->report);
    (void)snprintf(out->error, sizeof(out->error), "%s", SDL_GetError());
    upload_delta(&before, &out->uploads);
    counts->loads += 1u;
}

static void create_with(BTBHGPUWindow *window, BTBHGPUModelPrepared *prepared, Outcome *out, Counts *counts) {
    memset(out, 0, sizeof(*out));
    set_device_error_before();
    BTBHGPUUploadStats before;
    btbh_gpu_upload_stats(&before);
    out->model = btbh_gpu_window_model_create_prepared(window, prepared, &out->report);
    (void)snprintf(out->error, sizeof(out->error), "%s", SDL_GetError());
    upload_delta(&before, &out->uploads);
    counts->creates += 1u;
}

/* A failure of both, the same: the reports, SDL's error after it, the uploads it made and released. */
static void compare_failures(const char *what, const Outcome *x, const Outcome *y) {
    CHECK(x->model == NULL && y->model == NULL, "%s: should fail", what);
    CHECK(x->report.result == BTBH_GPU_DEVICE_FAILURE, "%s: load_ex's result %d", what, (int)x->report.result);
    compare_reports(what, &x->report, &y->report);
    CHECK(strcmp(x->error, y->error) == 0, "%s: SDL_GetError() \"%s\" against \"%s\"", what, x->error, y->error);
    compare_uploads(what, &x->uploads, &y->uploads);
    tally.failures_matched += 1u;
}

/* One call: load_ex into A, the prepared model created in B (and first, with CALL_ELSEWHERE, in `elsewhere`), compared;
   the models kept in the sides. */
static void run_call(Side *a, Side *b, BTBHGPUWindow *elsewhere, const SmokeCall *call, PrepareCall *prepared,
    Counts *counts) {
    char path[PATH_CAPACITY];
    call_path(call->file, path);
    char what[PATH_CAPACITY + 64];
    (void)snprintf(what, sizeof(what), "%s%s (%s)", call->file, flag_words(call->flags),
        call->memory ? "from memory" : "from the file");
    tally.calls += 1u;
    counts->prepares += 1u;
    const bool stale = (call->special & CALL_STALE_ERROR) != 0u;
    device_error_before = stale ? DEVICE_STALE_ERROR : NULL;

    Outcome loaded;
    load_with(a->window, path, call->flags, &loaded, counts);
    if (call->expect == EXPECT_PREPARE_FAILS || call->expect == EXPECT_PREPARE_REFUSES) {
        CHECK(prepared->prepared == NULL, "%s: the prepare should fail", what);
        CHECK(loaded.model == NULL, "%s: load_ex should fail", what);
        CHECK(prepared->report.result == BTBH_GPU_DEVICE_FAILURE, "%s: the prepare's result %d", what,
            (int)prepared->report.result);
        if (call->expect == EXPECT_PREPARE_FAILS) {
            compare_reports(what, &loaded.report, &prepared->report);
            tally.failures_matched += 1u;
            if (stale) {
                CHECK(strstr(prepared->report.message, STALE_ERROR) == NULL &&
                        strstr(loaded.report.message, DEVICE_STALE_ERROR) == NULL,
                    "%s: a thread's earlier error reported: the prepare \"%s\", load_ex \"%s\"", what,
                    prepared->report.message, loaded.report.message);
            }
        } else {
            CHECK(strcmp(prepared->report.message, "Could not parse glTF model") == 0, "%s: the prepare's message %s",
                what, prepared->report.message);
        }
        printf("prepare fails %s: %s\n", what, prepared->report.message);
        btbh_gpu_model_prepared_destroy(prepared->prepared);
        compare_windows(what, a, b);
        return;
    }
    CHECK(prepared->prepared != NULL, "%s: the prepare failed: %s", what, prepared->report.message);
    if (prepared->prepared == NULL) {
        btbh_gpu_model_destroy(loaded.model);
        return;
    }
    if (call->expect == EXPECT_OK) {
        char report[PATH_CAPACITY + 96];
        (void)snprintf(report, sizeof(report), "%s, the prepare's report", what);
        compare_reports(report, &loaded.report, &prepared->report);
    } else {
        CHECK(prepared->report.result == BTBH_GPU_OK, "%s: the prepare's result %d", what,
            (int)prepared->report.result);
    }
    if ((call->special & CALL_ELSEWHERE) != 0u) {
        /* (A window without the share: load_ex and the create fail there alike, and the prepared model stays.) */
        char there[PATH_CAPACITY + 96];
        (void)snprintf(there, sizeof(there), "%s, on a window without the share", what);
        const uint32_t textures = texture_count(elsewhere);
        Outcome other_loaded;
        Outcome other_created;
        load_with(elsewhere, path, call->flags, &other_loaded, counts);
        create_with(elsewhere, prepared->prepared, &other_created, counts);
        compare_failures(there, &other_loaded, &other_created);
        CHECK(texture_count(elsewhere) == textures && elsewhere->model_head == NULL &&
            elsewhere->model_texture_share_head == NULL, "%s: something stayed", there);
        printf("fails there %s: %s\n", there, other_created.report.message);
    }
    Outcome created;
    create_with(b->window, prepared->prepared, &created, counts);
    if (call->expect == EXPECT_OK) {
        CHECK(loaded.model != NULL && created.model != NULL, "%s: load_ex %s, the create %s", what,
            loaded.report.message, created.report.message);
        compare_reports(what, &loaded.report, &created.report);
        compare_uploads(what, &loaded.uploads, &created.uploads);
        if (loaded.model != NULL && created.model != NULL) {
            compare_models(what, a, loaded.model, b, created.model);
        }
        assert(a->model_total < MAX_MODELS);
        a->models[a->model_total++] = loaded.model;
        b->models[b->model_total++] = created.model;
        printf("ok %s: %u meshes, %u materials\n", what, (unsigned)created.report.mesh_count,
            (unsigned)created.report.material_count);
    } else {
        compare_failures(what, &loaded, &created);
        if (stale) {
            CHECK(strstr(created.report.message, STALE_ERROR) == NULL && strstr(created.error, STALE_ERROR) == NULL &&
                    strstr(created.report.message, DEVICE_STALE_ERROR) == NULL &&
                    strstr(created.error, DEVICE_STALE_ERROR) == NULL &&
                    strstr(loaded.report.message, DEVICE_STALE_ERROR) == NULL &&
                    strstr(loaded.error, DEVICE_STALE_ERROR) == NULL,
                "%s: a thread's earlier error reported: the create \"%s\" (SDL \"%s\"), load_ex \"%s\" (SDL \"%s\")",
                what, created.report.message, created.error, loaded.report.message, loaded.error);
        }
        printf("create fails %s: %s\n", what, created.report.message);
        /* Left as it was: created again, it fails again as a second load_ex does. */
        char again[PATH_CAPACITY + 96];
        (void)snprintf(again, sizeof(again), "%s, again", what);
        compare_windows(what, a, b);
        load_with(a->window, path, call->flags, &loaded, counts);
        create_with(b->window, prepared->prepared, &created, counts);
        compare_failures(again, &loaded, &created);
        compare_reports(again, &loaded.report, &created.report);
    }
    btbh_gpu_model_prepared_destroy(prepared->prepared);
    prepared->prepared = NULL;
    compare_windows(what, a, b);
}

static void destroy_some(Side *a, Side *b) {
    uint32_t live = 0u;
    for (uint32_t index = 0u; index < a->model_total; ++index) {
        if (a->models[index] == NULL) {
            continue;
        }
        if (live % 3u == 0u) {
            btbh_gpu_model_destroy(a->models[index]);
            btbh_gpu_model_destroy(b->models[index]);
            a->models[index] = NULL;
            b->models[index] = NULL;
        }
        live += 1u;
    }
    forget_textures(a, b);
    compare_windows("every third model destroyed", a, b);
}

/* ------------------------------------------------------------------------------------------------- setup */

static BTBHGPUDevice *open_device(void) {
    const BTBHGPUDeviceDescriptor descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
    };
    BTBHGPUDeviceReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&descriptor, &report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", report.message);
    }
    return device;
}

static BTBHGPUWindow *make_window(BTBHGPUDevice *device, bool claim) {
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH model prepare smoke",
        .width = 64,
        .height = 64,
        .hidden = 1,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUWindow *window = btbh_gpu_window_create(&descriptor, &report);
    if (window == NULL) {
        fprintf(stderr, "skipped: no window (%s)\n", report.message);
        return NULL;
    }
    if (claim && btbh_gpu_window_claim(device, window, &report) != BTBH_GPU_OK) {
        fprintf(stderr, "skipped: the window's claim failed (%s)\n", report.message);
        btbh_gpu_window_destroy(window);
        return NULL;
    }
    return window;
}

static BTBHGPUWindow *open_window(BTBHGPUDevice *device) {
    BTBHGPUWindow *window = make_window(device, true);
    assert(window != NULL);
    return window;
}

/* Every model destroyed, in creation order in both windows, compared after each; then the windows hold their own
   textures only. */
static void destroy_all(Side *a, Side *b, uint32_t textures_a, uint32_t textures_b) {
    for (uint32_t index = 0u; index < a->model_total; ++index) {
        if (a->models[index] == NULL) {
            continue;
        }
        btbh_gpu_model_destroy(a->models[index]);
        btbh_gpu_model_destroy(b->models[index]);
        a->models[index] = NULL;
        b->models[index] = NULL;
        /* (No texture is made from here on, so the textures met keep their addresses: none to forget.) */
        compare_windows("the models destroyed one by one", a, b);
    }
    CHECK(texture_count(a->window) == textures_a && texture_count(b->window) == textures_b,
        "the windows' textures after the destroys: %u and %u, were %u and %u", (unsigned)texture_count(a->window),
        (unsigned)texture_count(b->window), (unsigned)textures_a, (unsigned)textures_b);
    CHECK(share_count(a->window) == 0u && share_count(b->window) == 0u && a->window->model_head == NULL &&
        b->window->model_head == NULL, "the windows hold models or shares after the destroys");
}

/* ------------------------------------------------------------------------------------------------- the runs */

static void run_configuration(BTBHGPUDevice *device, uint32_t threads, uint8_t log_level, bool first) {
    printf("-- %u decode workers, the load log %s\n", (unsigned)threads, log_level > 0u ? "on" : "off");
    btbh_gpu_decode_test_set_threads(threads);
    btbh_gpu_load_log_test_set_level(log_level);
    btbh_gpu_load_times_forget();
    write_gone_png();
    Side *a = (Side *)calloc(1u, sizeof(Side));
    Side *b = (Side *)calloc(1u, sizeof(Side));
    assert(a != NULL && b != NULL);
    a->window = open_window(device);
    b->window = open_window(device);
    BTBHGPUWindow *elsewhere = open_window(device);
    const uint32_t textures_a = texture_count(a->window);
    const uint32_t textures_b = texture_count(b->window);
    Counts counts;
    memset(&counts, 0, sizeof(counts));

    for (uint32_t index = 0u; index < SMOKE_CALL_COUNT;) {
        const SmokeCall *call = &smoke_calls[index];
        if ((call->special & CALL_ONCE) != 0u && !first) {
            index += 1u;
            continue;
        }
        const uint32_t count = (call->special & CALL_PAIR) != 0u && index + 1u < SMOKE_CALL_COUNT ? 2u : 1u;
        PrepareCall prepared[2];
        for (uint32_t k = 0u; k < count; ++k) {
            prepare_call_set(&prepared[k], &smoke_calls[index + k]);
        }
        const bool hold = threads > 0u && count == 1u && (call->special & CALL_HOLD) != 0u;
        BTBHGPUDecodeTestStats held_before;
        memset(&held_before, 0, sizeof(held_before));
        if (hold) {
            btbh_gpu_decode_test_stats(&held_before);
            btbh_gpu_decode_test_hold_workers(true);
        }
        prepare_at_once(prepared, count);
        if (hold) {
            btbh_gpu_decode_test_hold_workers(false);
            BTBHGPUDecodeTestStats held_after;
            btbh_gpu_decode_test_stats(&held_after);
            CHECK(held_after.on_workers == held_before.on_workers && held_after.on_caller > held_before.on_caller,
                "%s held: %llu jobs on the workers, %llu on the preparing thread", call->file,
                (unsigned long long)(held_after.on_workers - held_before.on_workers),
                (unsigned long long)(held_after.on_caller - held_before.on_caller));
        }
        for (uint32_t k = 0u; k < count; ++k) {
            const SmokeCall *each = &smoke_calls[index + k];
            run_call(a, b, elsewhere, each, &prepared[k], &counts);
            if ((each->special & CALL_REMOVE_GONE) != 0u) {
                char gone[PATH_CAPACITY];
                smoke_path(gone, "gone.png");
                CHECK(SDL_RemovePath(gone), "gone.png wasn't removed: %s", SDL_GetError());
            }
            if ((each->special & CALL_DESTROY_AFTER) != 0u) {
                destroy_some(a, b);
            }
        }
        index += count;
    }

    if (log_level > 0u) {
        /* The load log: the prepares counted apart, without a texture or an upload; the creates with the models. */
        BTBHGPULoadScope totals;
        BTBHGPULoadScope prepared_totals;
        uint32_t calls = 0u;
        uint32_t prepared_calls = 0u;
        btbh_gpu_load_times_totals(&totals, &calls, NULL, NULL);
        btbh_gpu_load_times_prepared(&prepared_totals, &prepared_calls);
        CHECK(calls == counts.loads + counts.creates, "the load log counted %u device calls, made %u + %u",
            (unsigned)calls, (unsigned)counts.loads, (unsigned)counts.creates);
        CHECK(prepared_calls == counts.prepares, "the load log counted %u prepares, made %u", (unsigned)prepared_calls,
            (unsigned)counts.prepares);
        const uint64_t prepared_decodes = prepared_totals.count[BTBH_GPU_LOAD_STEP_DECODE_PNG] +
            prepared_totals.count[BTBH_GPU_LOAD_STEP_DECODE_JPEG] + prepared_totals.count[BTBH_GPU_LOAD_STEP_DECODE_OTHER];
        CHECK(prepared_totals.count[BTBH_GPU_LOAD_STEP_GEOMETRY_DECODE] > 0u && prepared_decodes > 0u &&
                prepared_totals.count[BTBH_GPU_LOAD_STEP_PARSE] > 0u,
            "the prepares' sums: %llu geometry unpacks, %llu decodes, %llu parses",
            (unsigned long long)prepared_totals.count[BTBH_GPU_LOAD_STEP_GEOMETRY_DECODE],
            (unsigned long long)prepared_decodes, (unsigned long long)prepared_totals.count[BTBH_GPU_LOAD_STEP_PARSE]);
        CHECK(prepared_totals.count[BTBH_GPU_LOAD_STEP_TEXTURE_CREATE] == 0u &&
                prepared_totals.count[BTBH_GPU_LOAD_STEP_TEXTURE_UPLOAD] == 0u &&
                prepared_totals.count[BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD] == 0u &&
                prepared_totals.count[BTBH_GPU_LOAD_STEP_MIPS] == 0u &&
                prepared_totals.count[BTBH_GPU_LOAD_STEP_BATCH_SUBMIT] == 0u,
            "the prepares made a texture or an upload");
        CHECK(totals.count[BTBH_GPU_LOAD_STEP_TEXTURE_CREATE] > 0u && totals.count[BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD] > 0u,
            "the device thread's sums hold no texture or upload");
        printf("load log: %u device calls (%u loads, %u creates), %u prepares; the lines:\n", (unsigned)calls,
            (unsigned)counts.loads, (unsigned)counts.creates, (unsigned)prepared_calls);
        btbh_gpu_load_times_report(false);
        btbh_gpu_load_log_test_set_level(0u);
    }

    destroy_all(a, b, textures_a, textures_b);
    CHECK(elsewhere->model_head == NULL && share_count(elsewhere) == 0u, "the other window holds a model");
    btbh_gpu_window_destroy(elsewhere);
    btbh_gpu_window_destroy(a->window);
    btbh_gpu_window_destroy(b->window);
    free(a);
    free(b);
}

static void expect_refused(const char *what, const BTBHGPUModelReport *report, const char *message) {
    CHECK(report->result == BTBH_GPU_INVALID_ARGUMENT && strcmp(report->message, message) == 0,
        "%s: %d \"%s\", wanted \"%s\"", what, (int)report->result, report->message, message);
}

static void run_refusals(BTBHGPUDevice *device) {
    printf("-- refusals\n");
    btbh_gpu_decode_test_set_threads(2u);
    BTBHGPUWindow *window = open_window(device);
    const uint32_t textures = texture_count(window);
    char cube[PATH_CAPACITY];
    call_path("@winding-cube.gltf", cube);
    char m1[PATH_CAPACITY];
    smoke_path(m1, "m1.gltf");
    BTBHGPUModelReport report;

    memset(&report, 0x5A, sizeof(report));
    CHECK(btbh_gpu_model_prepare(NULL, 0u, &report) == NULL, "a NULL path prepared");
    expect_refused("a NULL path", &report, "Model path is NULL");
    CHECK(btbh_gpu_model_prepare(cube, 0u, NULL) == NULL, "a NULL report prepared");
    size_t size = 0u;
    void *bytes = SDL_LoadFile(cube, &size);
    assert(bytes != NULL);
    CHECK(btbh_gpu_model_prepare_memory(NULL, size, cube, 0u, &report) == NULL, "NULL bytes prepared");
    expect_refused("NULL bytes", &report, "Model bytes are NULL");
    CHECK(btbh_gpu_model_prepare_memory(bytes, 0u, cube, 0u, &report) == NULL, "0 bytes prepared");
    expect_refused("0 bytes", &report, "Model byte count is 0");
    CHECK(btbh_gpu_model_prepare_memory(bytes, size, NULL, 0u, &report) == NULL, "bytes without a path prepared");
    expect_refused("bytes without a path", &report, "Model path is NULL");
    CHECK(btbh_gpu_model_prepare_memory(bytes, size, cube, 0u, NULL) == NULL, "bytes with a NULL report prepared");
    SDL_free(bytes);

    BTBHGPUModelPrepared *prepared = btbh_gpu_model_prepare(cube, 0u, &report);
    CHECK(prepared != NULL && report.result == BTBH_GPU_OK, "the cube's prepare: %s", report.message);
    BTBHGPUWindow *loose = make_window(device, false);
    assert(loose != NULL);
    CHECK(btbh_gpu_window_model_create_prepared(NULL, prepared, &report) == NULL, "made into a NULL window");
    expect_refused("a NULL window", &report, "Window is NULL");
    CHECK(btbh_gpu_window_model_create_prepared(window, NULL, &report) == NULL, "made from NULL");
    expect_refused("a NULL prepared model", &report, "Prepared model is NULL");
    CHECK(btbh_gpu_window_model_create_prepared(window, prepared, NULL) == NULL, "made with a NULL report");
    CHECK(btbh_gpu_window_model_create_prepared(loose, prepared, &report) == NULL, "made into a window not claimed");
    expect_refused("a window not claimed", &report, "Window is not claimed");
    CHECK(window->model_head == NULL && window->vertex_arena.block_count == 0u &&
        window->index_arena.block_count == 0u && texture_count(window) == textures, "a refusal made something");
    BTBHGPUModel *model = btbh_gpu_window_model_create_prepared(window, prepared, &report);
    CHECK(model != NULL && report.result == BTBH_GPU_OK, "the create after the refusals: %s", report.message);
    CHECK(btbh_gpu_window_model_create_prepared(window, prepared, &report) == NULL, "a spent prepared model made");
    expect_refused("a spent prepared model", &report, "Prepared model was already created");
    CHECK(model_count(window) == 1u, "the second create made a model");
    btbh_gpu_model_prepared_destroy(prepared);
    btbh_gpu_model_prepared_destroy(NULL);
    btbh_gpu_model_destroy(model);

    /* A device shut down under its window: refused, and the prepared model is made on another window after. */
    BTBHGPUDevice *other = open_device();
    if (other != NULL) {
        BTBHGPUWindow *orphan = open_window(other);
        prepared = btbh_gpu_model_prepare(m1, FLAG_SHARE, &report);
        CHECK(prepared != NULL, "m1's prepare: %s", report.message);
        btbh_gpu_device_shutdown(other);
        CHECK(btbh_gpu_window_model_create_prepared(orphan, prepared, &report) == NULL, "made on a device shut down");
        expect_refused("a device shut down", &report, "Window's device is shut down");
        model = btbh_gpu_window_model_create_prepared(window, prepared, &report);
        CHECK(model != NULL && model->materials[1].albedo_texture != NULL, "m1 after the refusal: %s", report.message);
        btbh_gpu_model_prepared_destroy(prepared);
        btbh_gpu_model_destroy(model);
        btbh_gpu_window_destroy(orphan);
        btbh_gpu_device_destroy(other);
    }

    /* Prepared models never created, with images and without, destroyed. */
    prepared = btbh_gpu_model_prepare(m1, FLAG_SHARE, &report);
    CHECK(prepared != NULL, "m1's prepare: %s", report.message);
    btbh_gpu_model_prepared_destroy(prepared);
    prepared = btbh_gpu_model_prepare(m1, FLAG_IGNORE, &report);
    CHECK(prepared != NULL, "m1's prepare without textures: %s", report.message);
    btbh_gpu_model_prepared_destroy(prepared);
    CHECK(texture_count(window) == textures && share_count(window) == 0u && window->model_head == NULL,
        "the refusals left something in the window");
    btbh_gpu_window_destroy(loose);
    btbh_gpu_window_destroy(window);
}

/* A prepare with no device (no decode worker starts: its images are decoded on its own thread, so no worker can
   outlive the devices or a host's SDL_Quit), one through the last device's shutdown, and their creates on a later
   device's window against load_ex there. */
static int run_lifetimes(void) {
    printf("-- a prepare with no device, one through the last device's shutdown\n");
    btbh_gpu_decode_test_set_threads(2u);
    BTBHGPUDecodeTestStats before;
    btbh_gpu_decode_test_stats(&before);
    PrepareCall no_device;
    const SmokeCall m1_call = { "m1.gltf", FLAG_SHARE, false, EXPECT_OK, 0u };
    prepare_call_set(&no_device, &m1_call);
    prepare_at_once(&no_device, 1u);
    CHECK(no_device.prepared != NULL, "the prepare with no device: %s", no_device.report.message);
    BTBHGPUDecodeTestStats started;
    btbh_gpu_decode_test_stats(&started);
    CHECK(started.threads_running == 0u && started.pool_starts == before.pool_starts && started.jobs == before.jobs,
        "the prepare with no device started %u workers (%u starts, %llu jobs queued)",
        (unsigned)started.threads_running, (unsigned)(started.pool_starts - before.pool_starts),
        (unsigned long long)(started.jobs - before.jobs));

    BTBHGPUDevice *device = open_device();
    if (device == NULL) {
        btbh_gpu_model_prepared_destroy(no_device.prepared);
        return SMOKE_SKIP;
    }
    PrepareCall through;
    const SmokeCall big_call = { "big.gltf", FLAG_SHARE, true, EXPECT_OK, 0u };
    prepare_call_set(&through, &big_call);
    SDL_Thread *thread = SDL_CreateThread(prepare_thread, "btbh_prepare", &through);
    assert(thread != NULL);
    /* (Once its images are queued, the last device goes: the workers are joined under the prepare.) */
    const uint64_t deadline = SDL_GetTicks() + 5000u;
    BTBHGPUDecodeTestStats queued;
    do {
        btbh_gpu_decode_test_stats(&queued);
    } while (queued.jobs < started.jobs + BIG_IMAGES && SDL_GetTicks() < deadline);
    const uint64_t shutdown_since = SDL_GetTicksNS();
    btbh_gpu_device_destroy(device);
    const uint64_t shutdown_ns = SDL_GetTicksNS() - shutdown_since;
    BTBHGPUDecodeTestStats stopped;
    btbh_gpu_decode_test_stats(&stopped);
    SDL_WaitThread(thread, NULL);
    BTBHGPUDecodeTestStats after;
    btbh_gpu_decode_test_stats(&after);
    CHECK(queued.pool_starts == started.pool_starts + 1u, "the prepare beside a device started the pool %u times",
        (unsigned)(queued.pool_starts - started.pool_starts));
    CHECK(stopped.pool_stops == started.pool_stops + 1u && stopped.threads_running == 0u,
        "the last device's shutdown stopped the pool %u times, %u threads left",
        (unsigned)(stopped.pool_stops - started.pool_stops), (unsigned)stopped.threads_running);
    CHECK(through.prepared != NULL, "the prepare through the shutdown: %s", through.report.message);
    /* (How many jobs no thread had started when the workers stopped depends on the machine's timing: reported.) */
    const uint64_t jobs = after.jobs - started.jobs;
    const uint64_t begun = (stopped.on_workers - started.on_workers) + (stopped.on_caller - started.on_caller);
    printf("through the shutdown (%.1f ms): %llu jobs, %llu not started when the workers stopped; %llu ran on the "
        "workers, %llu on the preparing thread\n", (double)shutdown_ns / 1e6, (unsigned long long)jobs,
        (unsigned long long)(jobs > begun ? jobs - begun : 0u), (unsigned long long)(after.on_workers - started.on_workers),
        (unsigned long long)(after.on_caller - started.on_caller));

    device = open_device();
    if (device == NULL) {
        btbh_gpu_model_prepared_destroy(no_device.prepared);
        btbh_gpu_model_prepared_destroy(through.prepared);
        return SMOKE_SKIP;
    }
    Side *a = (Side *)calloc(1u, sizeof(Side));
    Side *b = (Side *)calloc(1u, sizeof(Side));
    assert(a != NULL && b != NULL);
    a->window = open_window(device);
    b->window = open_window(device);
    const uint32_t textures_a = texture_count(a->window);
    const uint32_t textures_b = texture_count(b->window);
    Counts counts;
    memset(&counts, 0, sizeof(counts));
    run_call(a, b, NULL, &m1_call, &no_device, &counts);
    run_call(a, b, NULL, &big_call, &through, &counts);
    destroy_all(a, b, textures_a, textures_b);
    btbh_gpu_window_destroy(a->window);
    btbh_gpu_window_destroy(b->window);
    free(a);
    free(b);
    btbh_gpu_device_destroy(device);
    return 0;
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    const char *dir = SDL_getenv("BTBH_PREPARE_SMOKE_DIR");
    if (dir != NULL && dir[0] != '\0') {
        (void)snprintf(smoke_dir, sizeof(smoke_dir), "%s", dir);
    } else {
        const char *base = SDL_GetBasePath();
        (void)snprintf(smoke_dir, sizeof(smoke_dir), "%smodel-prepare-smoke", base != NULL ? base : "./");
    }
    (void)SDL_CreateDirectory(smoke_dir);
    write_smoke_files();

    BTBHGPUDevice *device = open_device();
    if (device == NULL) {
        return SMOKE_SKIP;
    }
    BTBHGPUWindow *probe = make_window(device, true);
    if (probe == NULL) {
        btbh_gpu_device_destroy(device);
        return SMOKE_SKIP;
    }
    btbh_gpu_window_destroy(probe);

    const uint64_t started = SDL_GetTicks();
    run_refusals(device);
    run_configuration(device, 0u, 0u, true);
    run_configuration(device, 2u, 1u, false);
    run_configuration(device, 2u, 0u, false);
    btbh_gpu_device_destroy(device);
    if (run_lifetimes() == SMOKE_SKIP) {
        return SMOKE_SKIP;
    }

    printf("BTBH_MODEL_PREPARE_SMOKE calls=%u models=%u primitives=%u textures=%u failures_matched=%u gpu_bytes=%llu "
        "cpu_bytes=%llu checks=%llu failed=%d ms=%llu\n",
        (unsigned)tally.calls, (unsigned)tally.models, (unsigned)tally.primitives, (unsigned)tally.textures,
        (unsigned)tally.failures_matched, (unsigned long long)tally.gpu_bytes, (unsigned long long)tally.cpu_bytes,
        (unsigned long long)checks, failures, (unsigned long long)(SDL_GetTicks() - started));
    return failures == 0 ? 0 : 1;
}
