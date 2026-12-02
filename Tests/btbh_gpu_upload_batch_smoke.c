/* Upload batching (since 0.26.1, btbh_gpu_internal.h): a load's uploads recorded into one command buffer, submitted at
 * the caps and before anything later, land byte for byte; and they take far fewer submits than 0.26.0's command
 * buffer an upload.
 *
 * The same work runs on a device with the batch on, then on one made with BTBH_GPU_UPLOAD_BATCH=0 (0.26.0's way):
 * - a load: 1,200 shared custom meshes (2,400 geometry arena copies), 200 small textures, 8 one-colour textures with
 *   their mips, a 2-layer array and 150 custom meshes with buffers of their own, then a wait for the GPU. Its submits
 *   are counted: one an upload with the batch off, a few batches with it on (past BTBH_GPU_UPLOAD_BATCH_COPIES);
 * - the staging cap: with a 1 MiB budget (a 512 KiB cap), 64 textures of 64 KiB and one of 2 MiB (past the budget);
 * - the pool under pressure (the 0.26.1 review): a 128 MiB budget, 20 textures just over 4 MiB (8 MiB chunks), a whole
 *   texture updated mid-batch and the budget cut under an open batch: no batch holds more than 8 of the 16 chunks, and
 *   with the batch on no upload gets a buffer of its own from the busy pool;
 * - one big chunk (the second review): a 4096 x 4096 texture at a 128 MiB budget (with and without a wait after it), a
 *   3000 x 3000 one, and a 1500 x 1500 one at the default budget, each on an emptied pool and followed by 2,000 arena
 *   copies: with the batch on at most 8 submits each, not one a copy;
 * - mid-batch: a command buffer acquired before the batch opens and submitted while it is open, and a read-back of an
 *   upload still in the open batch (its acquire submits the batch first);
 * - a frame's start (btbh_gpu_window_present_clear) and another thread's uploads while this thread's batch is open
 *   (they submit their own command buffers; the batch stays open);
 * - with the batch on, a failed batch (btbh_gpu_upload_batch_test_fail_next_submit cancels it): the next upload fails
 *   with its message, the one after works;
 * then every upload (but the failed batch's) is read back and compared byte for byte (level 0; the one-colour
 * textures' last mip too), and the device goes with a batch open (the shutdown submits it).
 * With BTBH_GPU_UPLOAD_BATCH=0 set when it starts (the _off test), both devices run with the batch off.
 * BTBH_UPLOAD_BATCH_SMOKE_BENCH=<rounds> times a kit-sized load instead (bench(), below).
 *
 * It needs a GPU (a claimed window); with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_hints.h>

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMOKE_SKIP 77

#if defined(__APPLE__)
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

#define VERTEX_BYTES (24u * (uint32_t)sizeof(float))
#define READBACK_ALIGNMENT 512u

static int failures;

#define CHECK(condition, ...)                                                                                          \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "check failed (%s:%d): ", __FILE__, __LINE__);                                             \
            fprintf(stderr, __VA_ARGS__);                                                                              \
            fputc('\n', stderr);                                                                                       \
            failures += 1;                                                                                             \
        }                                                                                                              \
    } while (0)

/* An upload to read back: a buffer range, or a texture's level (one layer). */
typedef struct Piece {
    SDL_GPUBuffer *buffer;
    SDL_GPUTexture *texture;
    uint32_t offset;
    uint32_t size;
    uint32_t width;
    uint32_t height;
    uint32_t layer;
    uint32_t level;
    uint8_t *expected;
    char what[48];
} Piece;

typedef struct Pieces {
    Piece *items;
    uint32_t count;
    uint32_t capacity;
} Pieces;

static Piece *piece_add(Pieces *pieces, const char *what, uint32_t index, const void *bytes, uint32_t size) {
    if (pieces->count == pieces->capacity) {
        pieces->capacity = pieces->capacity == 0u ? 1024u : pieces->capacity * 2u;
        pieces->items = (Piece *)realloc(pieces->items, pieces->capacity * sizeof(*pieces->items));
        assert(pieces->items != NULL);
    }
    Piece *piece = &pieces->items[pieces->count++];
    memset(piece, 0, sizeof(*piece));
    piece->size = size;
    piece->expected = (uint8_t *)malloc(size);
    assert(piece->expected != NULL);
    memcpy(piece->expected, bytes, size);
    (void)snprintf(piece->what, sizeof(piece->what), "%s %u", what, (unsigned)index);
    return piece;
}

static void pieces_free(Pieces *pieces) {
    for (uint32_t index = 0u; index < pieces->count; ++index) {
        free(pieces->items[index].expected);
    }
    free(pieces->items);
    memset(pieces, 0, sizeof(*pieces));
}

static uint32_t next_random(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static void fill_bytes(uint8_t *bytes, uint32_t size, uint32_t seed) {
    uint32_t state = seed * 2654435761u + 1u;
    for (uint32_t index = 0u; index < size; ++index) {
        bytes[index] = (uint8_t)(next_random(&state) >> 24);
    }
}

/* Reads every piece back in one command buffer (its acquire submits an open batch first) and compares. */
static void check_pieces(SDL_GPUDevice *device, const Piece *pieces, uint32_t count, const char *stage) {
    if (count == 0u) {
        return;
    }
    uint64_t total = 0u;
    for (uint32_t index = 0u; index < count; ++index) {
        total += ((uint64_t)pieces[index].size + READBACK_ALIGNMENT - 1u) / READBACK_ALIGNMENT * READBACK_ALIGNMENT;
    }
    assert(total <= UINT32_MAX);
    SDL_GPUTransferBufferCreateInfo info;
    SDL_zero(info);
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = (uint32_t)total;
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &info);
    assert(transfer != NULL);
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    assert(command != NULL);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
    assert(copy != NULL);
    uint32_t offset = 0u;
    for (uint32_t index = 0u; index < count; ++index) {
        const Piece *piece = &pieces[index];
        if (piece->buffer != NULL) {
            SDL_GPUBufferRegion source;
            SDL_zero(source);
            source.buffer = piece->buffer;
            source.offset = piece->offset;
            source.size = piece->size;
            SDL_GPUTransferBufferLocation destination;
            SDL_zero(destination);
            destination.transfer_buffer = transfer;
            destination.offset = offset;
            SDL_DownloadFromGPUBuffer(copy, &source, &destination);
        } else {
            SDL_GPUTextureRegion source;
            SDL_zero(source);
            source.texture = piece->texture;
            source.mip_level = piece->level;
            source.layer = piece->layer;
            source.w = piece->width;
            source.h = piece->height;
            source.d = 1u;
            SDL_GPUTextureTransferInfo destination;
            SDL_zero(destination);
            destination.transfer_buffer = transfer;
            destination.offset = offset;
            destination.pixels_per_row = piece->width;
            destination.rows_per_layer = piece->height;
            SDL_DownloadFromGPUTexture(copy, &source, &destination);
        }
        offset += (piece->size + READBACK_ALIGNMENT - 1u) / READBACK_ALIGNMENT * READBACK_ALIGNMENT;
    }
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    assert(fence != NULL);
    assert(SDL_WaitForGPUFences(device, true, &fence, 1u));
    SDL_ReleaseGPUFence(device, fence);
    const uint8_t *mapped = (const uint8_t *)SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(mapped != NULL);
    uint32_t wrong = 0u;
    offset = 0u;
    for (uint32_t index = 0u; index < count; ++index) {
        const Piece *piece = &pieces[index];
        if (memcmp(mapped + offset, piece->expected, piece->size) != 0) {
            uint32_t first = 0u;
            while (first < piece->size && mapped[offset + first] == piece->expected[first]) {
                first += 1u;
            }
            if (wrong < 8u) {
                fprintf(stderr, "%s: %s differs from byte %u of %u (read %u, wrote %u)\n", stage, piece->what,
                    (unsigned)first, (unsigned)piece->size, (unsigned)mapped[offset + first],
                    (unsigned)piece->expected[first]);
            }
            wrong += 1u;
        }
        offset += (piece->size + READBACK_ALIGNMENT - 1u) / READBACK_ALIGNMENT * READBACK_ALIGNMENT;
    }
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    CHECK(wrong == 0u, "%s: %u of %u uploads read back wrong", stage, (unsigned)wrong, (unsigned)count);
}

/* A custom mesh of 1..8 vertices and 3..9 indices made from `seed`; its uploads become pieces. */
static BTBHGPUCustomMesh *make_mesh(BTBHGPUWindow *window, Pieces *pieces, uint32_t seed, bool shared) {
    const uint32_t vertex_count = 1u + seed % 8u;
    const uint32_t index_count = 3u * (1u + seed % 3u);
    float vertices[8u * 24u];
    for (uint32_t index = 0u; index < vertex_count * 24u; ++index) {
        vertices[index] = (float)((seed * 131u + index * 7u) % 4096u) * 0.25f - 300.0f;
    }
    uint32_t indices[9];
    for (uint32_t index = 0u; index < index_count; ++index) {
        indices[index] = (seed + index * 5u) % vertex_count;
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create_ex(window, vertices, vertex_count * VERTEX_BYTES,
        vertex_count, indices, index_count, shared ? BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS : 0u, &report);
    if (mesh == NULL) {
        fprintf(stderr, "mesh %u: %s\n", (unsigned)seed, report.message);
    }
    assert(mesh != NULL);
    Piece *piece = piece_add(pieces, shared ? "shared mesh vertices" : "mesh vertices", seed, vertices,
        vertex_count * VERTEX_BYTES);
    piece->buffer = mesh->vertex_buffer;
    piece->offset = (uint32_t)mesh->vertex_base * VERTEX_BYTES;
    piece = piece_add(pieces, shared ? "shared mesh indices" : "mesh indices", seed, indices,
        index_count * (uint32_t)sizeof(uint32_t));
    piece->buffer = mesh->index_buffer;
    piece->offset = mesh->first_index * (uint32_t)sizeof(uint32_t);
    return mesh;
}

/* A width x height RGBA8 texture of bytes from `seed`, without mips; its level 0 becomes a piece. */
static BTBHGPUTexture *make_texture(BTBHGPUWindow *window, Pieces *pieces, uint32_t seed, uint32_t width,
    uint32_t height) {
    const uint32_t size = width * height * 4u;
    uint8_t *pixels = (uint8_t *)malloc(size);
    assert(pixels != NULL);
    fill_bytes(pixels, size, seed);
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8(window, pixels, width, height,
        BTBH_GPU_TEXTURE_FILTER_NEAREST, BTBH_GPU_TEXTURE_WRAP_CLAMP, &report);
    if (texture != NULL && pieces != NULL) {
        Piece *piece = piece_add(pieces, "texture", seed, pixels, size);
        piece->texture = texture->texture;
        piece->width = width;
        piece->height = height;
    }
    free(pixels);
    return texture;
}

/* A one-colour texture with its full chain of mips (blitted in the batch): its level 0 and last level are pieces. */
static BTBHGPUTexture *make_mipped_texture(BTBHGPUWindow *window, Pieces *pieces, uint32_t seed) {
    const uint32_t width = 64u;
    const uint32_t height = 16u;
    uint8_t rgba[4] = { (uint8_t)(seed * 37u), (uint8_t)(seed * 91u + 5u), (uint8_t)(200u - seed), 255u };
    uint8_t *pixels = (uint8_t *)malloc(width * height * 4u);
    assert(pixels != NULL);
    for (uint32_t texel = 0u; texel < width * height; ++texel) {
        memcpy(pixels + texel * 4u, rgba, 4u);
    }
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, width, height, 1u,
        BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    assert(texture != NULL);
    assert(texture->mip_count == 7u);
    Piece *piece = piece_add(pieces, "mipped texture", seed, pixels, width * height * 4u);
    piece->texture = texture->texture;
    piece->width = width;
    piece->height = height;
    piece = piece_add(pieces, "mipped texture's last level", seed, rgba, 4u);
    piece->texture = texture->texture;
    piece->width = 1u;
    piece->height = 1u;
    piece->level = texture->mip_count - 1u;
    free(pixels);
    return texture;
}

static BTBHGPUTexture *make_array(BTBHGPUWindow *window, Pieces *pieces, uint32_t seed) {
    const uint32_t width = 16u;
    const uint32_t height = 16u;
    const uint32_t size = width * height * 4u;
    uint8_t *layers[2];
    for (uint32_t layer = 0u; layer < 2u; ++layer) {
        layers[layer] = (uint8_t *)malloc(size);
        assert(layers[layer] != NULL);
        fill_bytes(layers[layer], size, seed + layer);
    }
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_array_create_rgba8_ex(window, (const uint8_t *const *)layers,
        width, height, 2u, 0u, BTBH_GPU_TEXTURE_FILTER_NEAREST, BTBH_GPU_TEXTURE_WRAP_REPEAT,
        BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    assert(texture != NULL);
    for (uint32_t layer = 0u; layer < 2u; ++layer) {
        Piece *piece = piece_add(pieces, "array layer", layer, layers[layer], size);
        piece->texture = texture->texture;
        piece->width = width;
        piece->height = height;
        piece->layer = layer;
        free(layers[layer]);
    }
    return texture;
}

static BTBHGPUUploadStats stats_now(void) {
    BTBHGPUUploadStats stats;
    btbh_gpu_upload_stats(&stats);
    return stats;
}

static uint64_t total_uploads(const BTBHGPUUploadStats *stats) {
    uint64_t total = 0u;
    for (uint32_t kind = 0u; kind < (uint32_t)BTBH_GPU_UPLOAD_KIND_COUNT; ++kind) {
        total += stats->uploads[kind];
    }
    return total;
}

static uint64_t total_own(const BTBHGPUUploadStats *stats) {
    uint64_t total = 0u;
    for (uint32_t kind = 0u; kind < (uint32_t)BTBH_GPU_UPLOAD_KIND_COUNT; ++kind) {
        total += stats->own_submits[kind];
    }
    return total;
}

/* Another thread's uploads to the window, while the device's thread waits for it (the window isn't locked). */
typedef struct Worker {
    BTBHGPUWindow *window;
    Pieces pieces;
    bool open_on_worker;
} Worker;

static int worker_main(void *data) {
    Worker *worker = (Worker *)data;
    BTBHGPUTexture *texture = make_texture(worker->window, &worker->pieces, 900001u, 32u, 32u);
    assert(texture != NULL);
    (void)make_mesh(worker->window, &worker->pieces, 900002u, false);
    (void)make_mesh(worker->window, &worker->pieces, 900003u, true);
    (void)make_mesh(worker->window, &worker->pieces, 900004u, true);
    /* (Not this thread's device: nothing batched here.) */
    worker->open_on_worker = btbh_gpu_upload_batch_test_open(worker->window->device->gpu);
    return 0;
}

typedef struct RunResult {
    uint64_t load_uploads;
    uint64_t load_submits;
    uint64_t uploads;
    uint64_t own_submits;
    uint64_t batches;
    uint64_t submits;
} RunResult;

static RunResult run_device(bool expect_batch) {
    RunResult result;
    memset(&result, 0, sizeof(result));
    const BTBHGPUDeviceDescriptor device_descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = 1,
    };
    BTBHGPUDeviceReport device_report;
    memset(&device_report, 0, sizeof(device_report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&device_descriptor, &device_report);
    assert(device != NULL);
    const BTBHGPUWindowDescriptor window_descriptor = {
        .title = "BTBH upload batch smoke",
        .width = 64,
        .height = 64,
        .hidden = 1,
    };
    BTBHGPUWindowReport window_report;
    memset(&window_report, 0, sizeof(window_report));
    BTBHGPUWindow *window = btbh_gpu_window_create(&window_descriptor, &window_report);
    assert(window != NULL);
    assert(btbh_gpu_window_claim(device, window, &window_report) == BTBH_GPU_OK);
    SDL_GPUDevice *gpu = device->gpu;
    const char *mode = expect_batch ? "batch on" : "batch off";
    Pieces pieces;
    memset(&pieces, 0, sizeof(pieces));
    const BTBHGPUUploadStats start = stats_now();

    /* A load, then a wait for the GPU (which submits an open batch). */
    for (uint32_t index = 0u; index < 1200u; ++index) {
        (void)make_mesh(window, &pieces, index, true);
    }
    for (uint32_t index = 0u; index < 200u; ++index) {
        assert(make_texture(window, &pieces, 10000u + index, 32u, 32u) != NULL);
    }
    for (uint32_t index = 0u; index < 8u; ++index) {
        (void)make_mipped_texture(window, &pieces, index + 1u);
    }
    (void)make_array(window, &pieces, 20000u);
    for (uint32_t index = 0u; index < 150u; ++index) {
        (void)make_mesh(window, &pieces, 30000u + index, false);
    }
    CHECK(btbh_gpu_upload_batch_test_open(gpu) == expect_batch, "%s: an open batch after the load", mode);
    (void)SDL_WaitForGPUIdle(gpu);
    CHECK(!btbh_gpu_upload_batch_test_open(gpu), "%s: the wait submitted the batch", mode);
    const BTBHGPUUploadStats loaded = stats_now();
    result.load_uploads = total_uploads(&loaded) - total_uploads(&start);
    result.load_submits = loaded.submits - start.submits;
    CHECK(result.load_uploads == 1200u * 2u + 200u + 8u + 1u + 150u, "%s: the load counted %llu uploads", mode,
        (unsigned long long)result.load_uploads);
    if (expect_batch) {
        CHECK(total_own(&loaded) == total_own(&start), "%s: the load made own submits", mode);
        CHECK(loaded.flushes[BTBH_GPU_UPLOAD_FLUSH_COUNT] - start.flushes[BTBH_GPU_UPLOAD_FLUSH_COUNT] >= 5u,
            "%s: the load's batches didn't reach %u ranges", mode, BTBH_GPU_UPLOAD_BATCH_COPIES);
        CHECK(loaded.flushes[BTBH_GPU_UPLOAD_FLUSH_WAIT] > start.flushes[BTBH_GPU_UPLOAD_FLUSH_WAIT],
            "%s: no flush at the wait", mode);
        CHECK(result.load_submits == loaded.batches - start.batches && result.load_submits <= 8u,
            "%s: the load took %llu submits", mode, (unsigned long long)result.load_submits);
        CHECK(loaded.largest_batch <= BTBH_GPU_UPLOAD_BATCH_COPIES, "%s: a batch of %u ranges", mode,
            (unsigned)loaded.largest_batch);
    } else {
        CHECK(result.load_submits == result.load_uploads, "%s: the load took %llu submits for %llu uploads", mode,
            (unsigned long long)result.load_submits, (unsigned long long)result.load_uploads);
        CHECK(loaded.batches == start.batches, "%s: batches with the batch off", mode);
    }
    check_pieces(gpu, pieces.items, pieces.count, "the load");

    /* The staging cap: a 1 MiB budget, so a batch holds at most 512 KiB. */
    assert(btbh_gpu_device_set_upload_staging_budget(device, 1024u * 1024u) == BTBH_GPU_OK);
    const BTBHGPUUploadStats before_cap = stats_now();
    const uint32_t cap_first = pieces.count;
    for (uint32_t index = 0u; index < 64u; ++index) {
        assert(make_texture(window, &pieces, 40000u + index, 128u, 128u) != NULL);
    }
    /* (2 MiB: past the budget, so an upload buffer of its own in the batch.) */
    assert(make_texture(window, &pieces, 49999u, 1024u, 512u) != NULL);
    for (uint32_t index = 0u; index < 40u; ++index) {
        (void)make_mesh(window, &pieces, 50000u + index, true);
    }
    const BTBHGPUUploadStats after_cap = stats_now();
    if (expect_batch) {
        CHECK(after_cap.flushes[BTBH_GPU_UPLOAD_FLUSH_BYTES] - before_cap.flushes[BTBH_GPU_UPLOAD_FLUSH_BYTES] >= 8u,
            "%s: %llu flushes at the staging cap", mode,
            (unsigned long long)(after_cap.flushes[BTBH_GPU_UPLOAD_FLUSH_BYTES] -
                before_cap.flushes[BTBH_GPU_UPLOAD_FLUSH_BYTES]));
    }
    check_pieces(gpu, pieces.items + cap_first, pieces.count - cap_first, "the staging cap");

    /* The pool under pressure (the 0.26.1 review): a 128 MiB budget and textures just over 4 MiB, each in an 8 MiB
       chunk of its own, so the batch's chunks reach its caps (half the budget, half the 16 slots) long before its
       staged bytes would (the pool's slots may also still hold the small chunks of the phase before, which only a
       retry drops); a whole texture updated on this thread mid-batch (its staging, a chunk of its own, is taken before
       its command buffer submits the batch); then the budget cut to 32 MiB under an open batch holding more than
       that, so the next upload finds the pool busy, submits the batch (reason pool) and takes a chunk after all. With
       the batch on, no batch holds more than 8 chunks and no upload gets a buffer of its own from the busy pool. */
    (void)SDL_WaitForGPUIdle(gpu);
    assert(btbh_gpu_device_set_upload_staging_budget(device, 128u * 1024u * 1024u) == BTBH_GPU_OK);
    const BTBHGPUUploadStats before_pool = stats_now();
    const uint32_t pool_first = pieces.count;
    const uint32_t big_width = 1025u;
    const uint32_t big_height = 1024u;
    BTBHGPUTexture *updated = NULL;
    for (uint32_t index = 0u; index < 17u; ++index) {
        BTBHGPUTexture *texture = make_texture(window, &pieces, 90000u + index, big_width, big_height);
        assert(texture != NULL);
        if (index == 2u) {
            updated = texture;
        }
        if (index == 12u) {
            /* (Texture 2 written again whole: its staging needs a chunk of its own, taken before the update's command
               buffer submits the batch.) */
            const uint32_t size = big_width * big_height * 4u;
            uint8_t *pixels = (uint8_t *)malloc(size);
            assert(pixels != NULL);
            fill_bytes(pixels, size, 90100u);
            CHECK(btbh_gpu_texture_update_rgba8(updated, pixels, 0u, 0u, big_width, big_height) == BTBH_GPU_OK,
                "%s: the update mid-batch failed", mode);
            memcpy(pieces.items[pool_first + 2u].expected, pixels, size);
            free(pixels);
        }
    }
    CHECK(btbh_gpu_upload_batch_test_open(gpu) == expect_batch, "%s: a batch open before the budget's cut", mode);
    assert(btbh_gpu_device_set_upload_staging_budget(device, 32u * 1024u * 1024u) == BTBH_GPU_OK);
    for (uint32_t index = 17u; index < 20u; ++index) {
        assert(make_texture(window, &pieces, 90000u + index, big_width, big_height) != NULL);
    }
    const BTBHGPUUploadStats after_pool = stats_now();
    printf("%s: the pool under pressure: %llu flushes at the caps, %llu for the pool, at most %u chunks in a batch, "
           "%llu buffers of their own from the busy pool (%llu with a batch open)\n", mode,
        (unsigned long long)(after_pool.flushes[BTBH_GPU_UPLOAD_FLUSH_BYTES] -
            before_pool.flushes[BTBH_GPU_UPLOAD_FLUSH_BYTES]),
        (unsigned long long)(after_pool.flushes[BTBH_GPU_UPLOAD_FLUSH_POOL] -
            before_pool.flushes[BTBH_GPU_UPLOAD_FLUSH_POOL]),
        (unsigned)after_pool.largest_batch_chunks,
        (unsigned long long)(after_pool.pool_fallbacks - before_pool.pool_fallbacks),
        (unsigned long long)(after_pool.pool_fallbacks_batch_open - before_pool.pool_fallbacks_batch_open));
    if (expect_batch) {
        CHECK(after_pool.pool_fallbacks == before_pool.pool_fallbacks,
            "%s: the busy pool gave %llu buffers of their own", mode,
            (unsigned long long)(after_pool.pool_fallbacks - before_pool.pool_fallbacks));
        CHECK(after_pool.flushes[BTBH_GPU_UPLOAD_FLUSH_BYTES] - before_pool.flushes[BTBH_GPU_UPLOAD_FLUSH_BYTES] >= 1u,
            "%s: no flush at the chunk caps", mode);
        /* (Half the pool's 16 slots.) */
        CHECK(after_pool.largest_batch_chunks <= 8u, "%s: a batch held %u of the pool's chunks", mode,
            (unsigned)after_pool.largest_batch_chunks);
        CHECK(after_pool.flushes[BTBH_GPU_UPLOAD_FLUSH_POOL] - before_pool.flushes[BTBH_GPU_UPLOAD_FLUSH_POOL] >= 1u,
            "%s: no flush for the busy pool", mode);
        CHECK(after_pool.flushes[BTBH_GPU_UPLOAD_FLUSH_ACQUIRE] > before_pool.flushes[BTBH_GPU_UPLOAD_FLUSH_ACQUIRE],
            "%s: the update's command buffer didn't submit the batch", mode);
    }
    check_pieces(gpu, pieces.items + pool_first, pieces.count - pool_first, "the pool under pressure");

    /* One big chunk (the second review): an upload over a quarter of the budget takes a chunk of half the budget or
       more, and later small uploads land in it (in its free tail, or from its start once its fence has signalled).
       Each case on an emptied pool: the big texture (and a wait for it, in one), then 1,000 shared meshes (2,000 arena
       copies) and a wait. With the batch on they take a handful of submits, not one each. */
    static const struct {
        uint32_t budget_mib;
        uint32_t side;
        bool wait;
    } big_cases[] = {
        { 128u, 4096u, false },
        { 128u, 4096u, true },
        { 128u, 3000u, false },
        { 32u, 1500u, false },
    };
    for (uint32_t big = 0u; big < (uint32_t)SDL_arraysize(big_cases); ++big) {
        Pieces big_pieces;
        memset(&big_pieces, 0, sizeof(big_pieces));
        (void)SDL_WaitForGPUIdle(gpu);
        /* (Budget 0 drops every chunk, none being lent after the wait.) */
        assert(btbh_gpu_device_set_upload_staging_budget(device, 0u) == BTBH_GPU_OK);
        assert(btbh_gpu_device_set_upload_staging_budget(device, big_cases[big].budget_mib * 1024u * 1024u) ==
            BTBH_GPU_OK);
        BTBHGPUTexture *texture = make_texture(window, &big_pieces, 95000u + big, big_cases[big].side,
            big_cases[big].side);
        assert(texture != NULL);
        if (big_cases[big].wait) {
            (void)SDL_WaitForGPUIdle(gpu);
        }
        const BTBHGPUUploadStats before_big = stats_now();
        for (uint32_t index = 0u; index < 1000u; ++index) {
            (void)make_mesh(window, &big_pieces, 96000u + big * 1000u + index, true);
        }
        (void)SDL_WaitForGPUIdle(gpu);
        const BTBHGPUUploadStats after_big = stats_now();
        const unsigned long long submits = (unsigned long long)(after_big.submits - before_big.submits);
        printf("%s: a %ux%u texture at a %u MiB budget%s, then 2,000 arena copies: %llu submits\n", mode,
            (unsigned)big_cases[big].side, (unsigned)big_cases[big].side, (unsigned)big_cases[big].budget_mib,
            big_cases[big].wait ? " and a wait" : "", submits);
        if (expect_batch) {
            CHECK(submits <= 8u, "%s: a %u texture's chunk made 2,000 arena copies take %llu submits", mode,
                (unsigned)big_cases[big].side, submits);
        } else {
            CHECK(submits == 2000u, "%s: 2,000 arena copies took %llu submits", mode, submits);
        }
        check_pieces(gpu, big_pieces.items, big_pieces.count, "a big chunk");
        pieces_free(&big_pieces);
        btbh_gpu_texture_destroy(texture);
    }
    assert(btbh_gpu_device_set_upload_staging_budget(device, BTBH_GPU_DEFAULT_UPLOAD_STAGING_BUDGET) == BTBH_GPU_OK);

    /* Mid-batch: a command buffer acquired before the batch opens and submitted while it is open; a read-back of an
       upload in the open batch. */
    const BTBHGPUUploadStats before_mid = stats_now();
    SDL_GPUCommandBuffer *early = SDL_AcquireGPUCommandBuffer(gpu);
    assert(early != NULL);
    for (uint32_t index = 0u; index < 20u; ++index) {
        (void)make_mesh(window, &pieces, 60000u + index, true);
    }
    CHECK(btbh_gpu_upload_batch_test_open(gpu) == expect_batch, "%s: a batch open mid-batch", mode);
    check_pieces(gpu, pieces.items + pieces.count - 2u, 2u, "a read-back of the open batch");
    CHECK(!btbh_gpu_upload_batch_test_open(gpu), "%s: the read-back submitted the batch", mode);
    for (uint32_t index = 0u; index < 20u; ++index) {
        (void)make_mesh(window, &pieces, 61000u + index, true);
    }
    CHECK(btbh_gpu_upload_batch_test_open(gpu) == expect_batch, "%s: a batch open again", mode);
    assert(SDL_SubmitGPUCommandBuffer(early));
    CHECK(!btbh_gpu_upload_batch_test_open(gpu), "%s: the earlier command buffer's submit submitted the batch", mode);
    const BTBHGPUUploadStats after_mid = stats_now();
    if (expect_batch) {
        CHECK(after_mid.flushes[BTBH_GPU_UPLOAD_FLUSH_ACQUIRE] > before_mid.flushes[BTBH_GPU_UPLOAD_FLUSH_ACQUIRE],
            "%s: no flush before the read-back's command buffer", mode);
        CHECK(after_mid.flushes[BTBH_GPU_UPLOAD_FLUSH_SUBMIT] > before_mid.flushes[BTBH_GPU_UPLOAD_FLUSH_SUBMIT],
            "%s: no flush before the other submit", mode);
    }

    /* A frame's start. */
    for (uint32_t index = 0u; index < 10u; ++index) {
        (void)make_mesh(window, &pieces, 62000u + index, true);
    }
    const BTBHGPUUploadStats before_frame = stats_now();
    BTBHGPUWindowReport present_report;
    memset(&present_report, 0, sizeof(present_report));
    CHECK(btbh_gpu_window_present_clear(window, 10u, 20u, 30u, 255u, &present_report) == BTBH_GPU_OK,
        "%s: present: %s", mode, present_report.message);
    CHECK(!btbh_gpu_upload_batch_test_open(gpu), "%s: the frame submitted the batch", mode);
    if (expect_batch) {
        const BTBHGPUUploadStats after_frame = stats_now();
        CHECK(after_frame.flushes[BTBH_GPU_UPLOAD_FLUSH_FRAME] > before_frame.flushes[BTBH_GPU_UPLOAD_FLUSH_FRAME],
            "%s: no flush at the frame's start", mode);
    }

    /* Another thread's uploads while this thread's batch is open. */
    for (uint32_t index = 0u; index < 10u; ++index) {
        (void)make_mesh(window, &pieces, 63000u + index, true);
    }
    const BTBHGPUUploadStats before_thread = stats_now();
    Worker worker;
    memset(&worker, 0, sizeof(worker));
    worker.window = window;
    SDL_Thread *thread = SDL_CreateThread(worker_main, "upload-batch-worker", &worker);
    assert(thread != NULL);
    SDL_WaitThread(thread, NULL);
    const BTBHGPUUploadStats after_thread = stats_now();
    CHECK(!worker.open_on_worker, "%s: a batch open on the other thread", mode);
    CHECK(btbh_gpu_upload_batch_test_open(gpu) == expect_batch, "%s: the other thread left this thread's batch", mode);
    CHECK(total_own(&after_thread) - total_own(&before_thread) == 6u &&
            total_uploads(&after_thread) - total_uploads(&before_thread) == 6u,
        "%s: the other thread's 6 uploads took %llu own submits", mode,
        (unsigned long long)(total_own(&after_thread) - total_own(&before_thread)));
    for (uint32_t index = 0u; index < worker.pieces.count; ++index) {
        Piece *piece = piece_add(&pieces, "thread", index, worker.pieces.items[index].expected,
            worker.pieces.items[index].size);
        const Piece *from = &worker.pieces.items[index];
        piece->buffer = from->buffer;
        piece->texture = from->texture;
        piece->offset = from->offset;
        piece->width = from->width;
        piece->height = from->height;
        piece->layer = from->layer;
        piece->level = from->level;
    }
    pieces_free(&worker.pieces);
    for (uint32_t index = 0u; index < 10u; ++index) {
        (void)make_mesh(window, &pieces, 64000u + index, true);
    }

    /* A failed batch: cancelled at its flush; the next upload fails with its message, the one after works. */
    if (expect_batch) {
        (void)SDL_WaitForGPUIdle(gpu);
        const BTBHGPUUploadStats before_failure = stats_now();
        btbh_gpu_upload_batch_test_fail_next_submit(gpu);
        BTBHGPUTexture *lost[3];
        for (uint32_t index = 0u; index < 3u; ++index) {
            lost[index] = make_texture(window, NULL, 70000u + index, 32u, 32u);
            assert(lost[index] != NULL);
        }
        (void)SDL_WaitForGPUIdle(gpu);
        const BTBHGPUUploadStats after_failure = stats_now();
        CHECK(after_failure.failed_batches == before_failure.failed_batches + 1u &&
                after_failure.lost_uploads == before_failure.lost_uploads + 3u,
            "%s: the cancelled batch counted %llu failed, %llu lost", mode,
            (unsigned long long)(after_failure.failed_batches - before_failure.failed_batches),
            (unsigned long long)(after_failure.lost_uploads - before_failure.lost_uploads));
        uint8_t pixels[16u * 16u * 4u];
        fill_bytes(pixels, (uint32_t)sizeof(pixels), 70010u);
        BTBHGPUTextureReport report;
        memset(&report, 0, sizeof(report));
        BTBHGPUTexture *failed = btbh_gpu_window_texture_create_rgba8(window, pixels, 16u, 16u,
            BTBH_GPU_TEXTURE_FILTER_NEAREST, BTBH_GPU_TEXTURE_WRAP_CLAMP, &report);
        CHECK(failed == NULL && strstr(report.message, "An earlier upload batch failed to submit") != NULL,
            "%s: the upload after the failed batch: %s", mode, failed == NULL ? report.message : "made");
        if (failed != NULL) {
            btbh_gpu_texture_destroy(failed);
        }
        CHECK(make_texture(window, &pieces, 70011u, 32u, 32u) != NULL, "%s: the upload after that failed", mode);
        for (uint32_t index = 0u; index < 20u; ++index) {
            (void)make_mesh(window, &pieces, 71000u + index, true);
        }
        for (uint32_t index = 0u; index < 3u; ++index) {
            btbh_gpu_texture_destroy(lost[index]);
        }
    }

    /* Every upload, byte for byte. */
    check_pieces(gpu, pieces.items, pieces.count, "every upload");
    printf("%s: %u uploads read back\n", mode, (unsigned)pieces.count);
    pieces_free(&pieces);

    /* The device goes with a batch open: its shutdown (or the window's release) submits it. */
    for (uint32_t index = 0u; index < 10u; ++index) {
        Pieces scratch;
        memset(&scratch, 0, sizeof(scratch));
        (void)make_mesh(window, &scratch, 80000u + index, true);
        pieces_free(&scratch);
    }
    CHECK(btbh_gpu_upload_batch_test_open(gpu) == expect_batch, "%s: a batch open at the end", mode);
    const BTBHGPUUploadStats before_release = stats_now();
    btbh_gpu_window_destroy(window);
    btbh_gpu_device_destroy(device);
    const BTBHGPUUploadStats end = stats_now();
    if (expect_batch) {
        CHECK(end.batches == before_release.batches + 1u && end.failed_batches == before_release.failed_batches,
            "%s: the open batch wasn't submitted once at the end", mode);
    }
    result.uploads = total_uploads(&end) - total_uploads(&start);
    result.own_submits = total_own(&end) - total_own(&start);
    result.batches = end.batches - start.batches;
    result.submits = end.submits - start.submits;
    printf("%s: the load: %llu uploads in %llu submits; in all %llu uploads, %llu own submits, %llu batches, %llu "
           "submits (read-backs and the frame included); release %llu, wait %llu\n",
        mode, (unsigned long long)result.load_uploads, (unsigned long long)result.load_submits,
        (unsigned long long)result.uploads, (unsigned long long)result.own_submits,
        (unsigned long long)result.batches, (unsigned long long)result.submits,
        (unsigned long long)(end.flushes[BTBH_GPU_UPLOAD_FLUSH_RELEASE] -
            before_release.flushes[BTBH_GPU_UPLOAD_FLUSH_RELEASE]),
        (unsigned long long)(end.flushes[BTBH_GPU_UPLOAD_FLUSH_WAIT] -
            before_release.flushes[BTBH_GPU_UPLOAD_FLUSH_WAIT]));
    return result;
}

/* BTBH_UPLOAD_BATCH_SMOKE_BENCH=<rounds>: instead of the checks, a load the size of Be The Bullet Hell v2's kit
   (2,328 shared custom meshes: its 4,656 arena copies; 100 textures of 64 x 64; 200 custom meshes with buffers of
   their own) timed from its first upload to the end of a wait for the GPU, on a new device and window each time, with
   the batch on and off in turn (each round in the other order). Prints a line a load. */
static void bench(uint32_t rounds) {
    for (uint32_t round = 0u; round < rounds * 2u; ++round) {
        const bool on = ((round / 2u) % 2u == 0u) == (round % 2u == 0u);
        (void)SDL_setenv_unsafe("BTBH_GPU_UPLOAD_BATCH", on ? "1" : "0", 1);
        const BTBHGPUDeviceDescriptor device_descriptor = {
            .backend = SMOKE_BACKEND,
            .required_features = BTBH_GPU_REQUIRED_FEATURES,
        };
        BTBHGPUDeviceReport device_report;
        memset(&device_report, 0, sizeof(device_report));
        BTBHGPUDevice *device = btbh_gpu_device_create(&device_descriptor, &device_report);
        assert(device != NULL);
        const BTBHGPUWindowDescriptor window_descriptor = {
            .title = "BTBH upload batch bench",
            .width = 64,
            .height = 64,
            .hidden = 1,
        };
        BTBHGPUWindowReport window_report;
        memset(&window_report, 0, sizeof(window_report));
        BTBHGPUWindow *window = btbh_gpu_window_create(&window_descriptor, &window_report);
        assert(window != NULL);
        assert(btbh_gpu_window_claim(device, window, &window_report) == BTBH_GPU_OK);
        Pieces pieces;
        memset(&pieces, 0, sizeof(pieces));
        const BTBHGPUUploadStats start = stats_now();
        const uint64_t started = SDL_GetTicksNS();
        for (uint32_t index = 0u; index < 2328u; ++index) {
            (void)make_mesh(window, &pieces, index, true);
        }
        for (uint32_t index = 0u; index < 100u; ++index) {
            assert(make_texture(window, &pieces, 10000u + index, 64u, 64u) != NULL);
        }
        for (uint32_t index = 0u; index < 200u; ++index) {
            (void)make_mesh(window, &pieces, 30000u + index, false);
        }
        (void)SDL_WaitForGPUIdle(device->gpu);
        const double milliseconds = (double)(SDL_GetTicksNS() - started) / 1000000.0;
        const BTBHGPUUploadStats end = stats_now();
        printf("bench round %u batch=%s: %llu uploads, %llu submits (%llu batches), %.1f ms\n", (unsigned)(round / 2u),
            on ? "on" : "off", (unsigned long long)(total_uploads(&end) - total_uploads(&start)),
            (unsigned long long)(end.submits - start.submits), (unsigned long long)(end.batches - start.batches),
            milliseconds);
        pieces_free(&pieces);
        btbh_gpu_window_destroy(window);
        btbh_gpu_device_destroy(device);
    }
}

int main(void) {
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    const char *bench_rounds = SDL_getenv("BTBH_UPLOAD_BATCH_SMOKE_BENCH");
    if (bench_rounds != NULL && bench_rounds[0] != '\0') {
        bench((uint32_t)SDL_strtoul(bench_rounds, NULL, 10));
        return 0;
    }
    {
        /* (A device to see whether there is a GPU at all.) */
        const BTBHGPUDeviceDescriptor descriptor = {
            .backend = SMOKE_BACKEND,
            .required_features = BTBH_GPU_REQUIRED_FEATURES,
            .debug_mode = 1,
        };
        BTBHGPUDeviceReport report;
        memset(&report, 0, sizeof(report));
        BTBHGPUDevice *device = btbh_gpu_device_create(&descriptor, &report);
        if (device == NULL) {
            fprintf(stderr, "skipped: no device (%s)\n", report.message);
            return SMOKE_SKIP;
        }
        btbh_gpu_device_destroy(device);
    }
    const char *switch_value = SDL_getenv("BTBH_GPU_UPLOAD_BATCH");
    const bool off_from_start = switch_value != NULL && strcmp(switch_value, "0") == 0;
    const RunResult first = run_device(!off_from_start);
    (void)SDL_setenv_unsafe("BTBH_GPU_UPLOAD_BATCH", "0", 1);
    const RunResult off = run_device(false);
    if (!off_from_start) {
        CHECK(first.load_uploads == off.load_uploads, "the two loads differ");
        CHECK(first.load_submits * 100u <= off.load_submits, "the batch took %llu submits, 0.26.0's way %llu",
            (unsigned long long)first.load_submits, (unsigned long long)off.load_submits);
        printf("the load's %llu uploads: %llu submits batched, %llu one an upload (BTBH_GPU_UPLOAD_BATCH=0)\n",
            (unsigned long long)first.load_uploads, (unsigned long long)first.load_submits,
            (unsigned long long)off.load_submits);
    }
    if (failures != 0) {
        fprintf(stderr, "upload batch smoke: %d checks failed\n", failures);
        return 1;
    }
    printf("upload batch smoke: every upload landed%s\n", off_from_start ? " (batch off from the start)" : "");
    return 0;
}
