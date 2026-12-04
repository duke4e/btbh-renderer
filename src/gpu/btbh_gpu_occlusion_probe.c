/* RFC 0024 phase 0: the occlusion probe. DIAGNOSTIC ONLY (branch diag/occlusion-probe), not part of any release.
 *
 * What it does (btbh_gpu.h, "DIAGNOSTIC ONLY: RFC 0024 phase 0"; docs/rfc/0024-culling.md, "Measure first"):
 * - btbh_gpu_occlusion_probe_encode, at a window frame's present right after the opaque pass: one fullscreen pass that
 *   reduces the scene's depth to one RG32F texel per texel_pixels block (R the farthest, G the nearest), a download of
 *   it into the next free slot of a ring of transfer buffers, and the frame's record (its first view's jittered
 *   view-projection, eye, world curvature, render size; its movers' screen rectangles).
 * - The frame's submission (btbh_gpu_occlusion_probe_submit and the two notes, canvas.c and the scene copy) gives the
 *   slot a fence, a frame-telemetry serial, or "finished" when the cost log waited for it.
 * - btbh_gpu_window_occlusion_probe_test, before a present: polls the fences (never waits), copies the newest finished
 *   read-back out, builds the coarser levels on the CPU (holes made far) and tests the host's boxes.
 * A window that never configures it has no probe (window->occlusion_probe NULL): every hook is one NULL test. */
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PROBE_SLOTS 4u
#define PROBE_MAX_LEVELS 16u
#define PROBE_MAX_BOXES 1048576u
#define PROBE_MAX_MARGIN 8.0f
#define PROBE_PATH_CAPACITY 1024u
#define PROBE_INSTANCE_FLOATS 24u   /* a transient instance (btbh_gpu_scene.c BTBH_GPU_SCENE_INSTANCE_FLOATS) */

typedef struct ProbeRect {
    uint32_t x0, y0, x1, y1;   /* level-0 texels, inclusive */
} ProbeRect;

typedef enum ProbeSlotState {
    PROBE_SLOT_FREE = 0,
    PROBE_SLOT_RECORDING = 1,  /* in a frame not yet submitted */
    PROBE_SLOT_IN_FLIGHT = 2,  /* submitted: its fence (or telemetry serial) tells when it is done */
    PROBE_SLOT_FINISHED = 3    /* done, not copied out yet */
} ProbeSlotState;

typedef struct ProbeRecord {
    uint64_t frame;
    float view_projection[16];
    float eye[3];
    float curvature[4];
    uint32_t render_width;
    uint32_t render_height;
    uint32_t width;            /* level 0 */
    uint32_t height;
    uint32_t texel_pixels;
    bool unusable;             /* a mover reached across the near plane, or had no bounds */
    double movers_milliseconds;
} ProbeRecord;

typedef struct ProbeRects {
    ProbeRect *rects;
    uint32_t count;
    uint32_t capacity;
} ProbeRects;

typedef struct ProbeSlot {
    ProbeSlotState state;
    SDL_GPUTransferBuffer *buffer;
    uint32_t buffer_bytes;
    SDL_GPUFence *fence;
    uint64_t telemetry_serial;
    ProbeRecord record;
    ProbeRects holes;
} ProbeSlot;

typedef struct ProbeChanged {
    uint64_t frame;
    BTBHGPUOcclusionProbeBox box;
} ProbeChanged;

struct BTBHGPUOcclusionProbe {
    BTBHGPUOcclusionProbeSettings settings;
    SDL_GPUDevice *device;
    SDL_GPUGraphicsPipeline *pipeline;
    BTBHGPUShaderFormat pipeline_format;
    SDL_GPUTextureFormat target_format;
    uint32_t texel_bytes;
    SDL_GPUSampler *sampler;
    SDL_GPUTexture *target;
    uint32_t target_width;
    uint32_t target_height;
    ProbeSlot slots[PROBE_SLOTS];
    int recording;
    uint64_t next_frame;
    uint64_t reset_frame;
    uint32_t skipped_frames;
    /* The newest read-back copied out: its record, its movers' holes, level 0 (R, G a texel). */
    bool latest_valid;
    ProbeRecord latest;
    ProbeRects latest_holes;
    float *level0;
    size_t level0_capacity;
    /* The CPU levels built from it (holes and changed boxes made far): levels_for/_generation tell when to rebuild. */
    float *levels;
    size_t levels_capacity;
    uint32_t level_count;
    uint32_t level_width[PROBE_MAX_LEVELS];
    uint32_t level_height[PROBE_MAX_LEVELS];
    size_t level_offset[PROBE_MAX_LEVELS];
    uint64_t levels_for;
    uint64_t levels_generation;
    uint32_t levels_hole_count;
    bool levels_unusable;
    /* The host's holes for the next window frame, and the changed boxes with the frame they were given for. */
    BTBHGPUOcclusionProbeBox *pending_holes;
    uint32_t pending_hole_count;
    uint32_t pending_hole_capacity;
    ProbeChanged *changed;
    uint32_t changed_count;
    uint32_t changed_capacity;
    uint64_t changed_generation;
    /* BTBH_DEBUG_OCCLUSION=1: what the last call would have culled, for the frame debug_frame. */
    uint8_t *debug_culled;
    uint32_t debug_count;
    uint32_t debug_capacity;
    uint64_t debug_frame;
    BTBHGPUSceneGeometryBatch *debug_batches;
    uint32_t debug_batch_capacity;
};

/* ------------------------------------------------------------------------------------------------- small helpers */

static bool probe_grow(void **array, uint32_t *capacity, uint32_t needed, size_t element) {
    if (needed <= *capacity) {
        return true;
    }
    uint32_t grown = *capacity < 16u ? 16u : *capacity;
    while (grown < needed) {
        grown = grown > UINT32_MAX / 2u ? needed : grown * 2u;
    }
    void *bigger = realloc(*array, (size_t)grown * element);
    if (bigger == NULL) {
        return false;
    }
    *array = bigger;
    *capacity = grown;
    return true;
}

static void probe_transform(const float matrix[16], const float point[3], float out[4]) {
    for (uint32_t row = 0u; row < 4u; ++row) {
        out[row] = matrix[row] * point[0] + matrix[4u + row] * point[1] + matrix[8u + row] * point[2] +
            matrix[12u + row];
    }
}

/* The scene vertex shaders' world bend (btbh_world_bend; the same as scene.c's btbh_gpu_scene_taau_world_bend, copied
   here so the probe stays in its own file). */
static void probe_bend(const float curvature[4], float position[3]) {
    const float k = curvature[0];
    if (fabsf(k) < 1e-5f) {
        return;
    }
    const float offset_x = position[0] - curvature[1];
    const float offset_z = position[2] - curvature[2];
    const float r = sqrtf(offset_x * offset_x + offset_z * offset_z);
    if (r < 1e-6f) {
        return;
    }
    const float direction_x = offset_x / r;
    const float direction_z = offset_z / r;
    if (k > 0.0f) {
        const float angle = fminf(r * k, 3.14159265f);
        const float sag = (1.0f - cosf(angle)) / k;
        const float lean = position[1] * sinf(angle);
        position[0] = curvature[1] + direction_x * (r + lean);
        position[2] = curvature[2] + direction_z * (r + lean);
        position[1] = position[1] * cosf(angle) - sag;
        return;
    }
    const float span = 2.0f / -k;
    const float u = r / span;
    const float compressed = span * tanhf(u);
    const float shrink = 1.0f / (coshf(u) * coshf(u));
    const float rim = compressed / span;
    position[0] = curvature[1] + direction_x * compressed;
    position[2] = curvature[2] + direction_z * compressed;
    position[1] = position[1] * shrink + 0.75f * span * rim * rim;
}

static bool probe_box_valid(const BTBHGPUOcclusionProbeBox *box) {
    for (uint32_t axis = 0u; axis < 3u; ++axis) {
        if (!isfinite(box->minimum[axis]) || !isfinite(box->maximum[axis]) || box->minimum[axis] > box->maximum[axis]) {
            return false;
        }
    }
    return true;
}

static bool probe_invert(const float matrix[16], float inverse[16]) {
    double m[4][8];
    for (uint32_t row = 0u; row < 4u; ++row) {
        for (uint32_t column = 0u; column < 4u; ++column) {
            m[row][column] = (double)matrix[column * 4u + row];
            m[row][column + 4u] = row == column ? 1.0 : 0.0;
        }
    }
    for (uint32_t pivot = 0u; pivot < 4u; ++pivot) {
        uint32_t best = pivot;
        for (uint32_t row = pivot + 1u; row < 4u; ++row) {
            if (fabs(m[row][pivot]) > fabs(m[best][pivot])) {
                best = row;
            }
        }
        if (fabs(m[best][pivot]) < 1e-12) {
            return false;
        }
        if (best != pivot) {
            for (uint32_t column = 0u; column < 8u; ++column) {
                const double swap = m[pivot][column];
                m[pivot][column] = m[best][column];
                m[best][column] = swap;
            }
        }
        const double scale = 1.0 / m[pivot][pivot];
        for (uint32_t column = 0u; column < 8u; ++column) {
            m[pivot][column] *= scale;
        }
        for (uint32_t row = 0u; row < 4u; ++row) {
            if (row == pivot) {
                continue;
            }
            const double factor = m[row][pivot];
            for (uint32_t column = 0u; column < 8u; ++column) {
                m[row][column] -= factor * m[pivot][column];
            }
        }
    }
    for (uint32_t row = 0u; row < 4u; ++row) {
        for (uint32_t column = 0u; column < 4u; ++column) {
            inverse[column * 4u + row] = (float)m[row][column + 4u];
        }
    }
    return true;
}

/* A box's screen rectangle in a record's level-0 texels (floats) and its nearest depth: its corners (a 3 x 3 x 3 grid
   of its points under world curvature, whose bend isn't linear), bent with the record's curvature and projected. False
   when a point lies behind the near plane (the box is then drawn); *behind (may be NULL) then tells whether all of
   them do. */
static bool probe_project_box(
    const ProbeRecord *record,
    const BTBHGPUOcclusionProbeBox *box,
    float grow,
    float rect[4],
    float *nearest_depth,
    bool *behind
) {
    uint32_t points_behind = 0u;
    const bool bent = fabsf(record->curvature[0]) >= 1e-5f;
    const uint32_t steps = bent ? 3u : 2u;
    float u0 = FLT_MAX;
    float v0 = FLT_MAX;
    float u1 = -FLT_MAX;
    float v1 = -FLT_MAX;
    float z0 = FLT_MAX;
    const float scale_u = (float)record->render_width / (float)record->texel_pixels;
    const float scale_v = (float)record->render_height / (float)record->texel_pixels;
    for (uint32_t iz = 0u; iz < steps; ++iz) {
        for (uint32_t iy = 0u; iy < steps; ++iy) {
            for (uint32_t ix = 0u; ix < steps; ++ix) {
                const uint32_t index[3] = { ix, iy, iz };
                float point[3];
                for (uint32_t axis = 0u; axis < 3u; ++axis) {
                    const float low = box->minimum[axis] - grow;
                    const float high = box->maximum[axis] + grow;
                    point[axis] = low + (high - low) * (float)index[axis] / (float)(steps - 1u);
                }
                probe_bend(record->curvature, point);
                float clip[4];
                probe_transform(record->view_projection, point, clip);
                if (!(clip[3] > 1e-6f) || clip[2] < 0.0f) {
                    points_behind += 1u;
                    continue;
                }
                const float x = clip[0] / clip[3];
                const float y = clip[1] / clip[3];
                const float z = clip[2] / clip[3];
                if (!isfinite(x) || !isfinite(y) || !isfinite(z)) {
                    return false;
                }
                const float u = (x * 0.5f + 0.5f) * scale_u;
                const float v = (0.5f - y * 0.5f) * scale_v;
                u0 = fminf(u0, u);
                v0 = fminf(v0, v);
                u1 = fmaxf(u1, u);
                v1 = fmaxf(v1, v);
                z0 = fminf(z0, z);
            }
        }
    }
    if (behind != NULL) {
        *behind = points_behind == steps * steps * steps;
    }
    if (points_behind > 0u) {
        return false;
    }
    rect[0] = u0;
    rect[1] = v0;
    rect[2] = u1;
    rect[3] = v1;
    *nearest_depth = z0;
    return true;
}

/* A rectangle grown by `margin` texels as whole level-0 texels; false when it leaves the screen (unknown there). */
static bool probe_texels(const ProbeRecord *record, const float rect[4], float margin, uint32_t texels[4]) {
    const float x0 = floorf(rect[0] - margin);
    const float y0 = floorf(rect[1] - margin);
    const float x1 = floorf(rect[2] + margin);
    const float y1 = floorf(rect[3] + margin);
    if (x0 < 0.0f || y0 < 0.0f || x1 >= (float)record->width || y1 >= (float)record->height) {
        return false;
    }
    texels[0] = (uint32_t)x0;
    texels[1] = (uint32_t)y0;
    texels[2] = (uint32_t)x1;
    texels[3] = (uint32_t)y1;
    return true;
}

static bool probe_rect_add(ProbeRects *list, const ProbeRect *rect) {
    if (!probe_grow((void **)&list->rects, &list->capacity, list->count + 1u, sizeof(ProbeRect))) {
        return false;
    }
    list->rects[list->count++] = *rect;
    return true;
}

/* A box as a hole of a record: its rectangle grown by one texel and clamped to the screen. False (and *whole set) when
   it crosses the near plane; true with nothing added when it is off the screen. */
static bool probe_box_hole(const ProbeRecord *record, const BTBHGPUOcclusionProbeBox *box, ProbeRects *list,
    bool *whole) {
    if (!probe_box_valid(box)) {
        return true;
    }
    float rect[4];
    float nearest = 0.0f;
    bool behind = false;
    if (!probe_project_box(record, box, 0.0f, rect, &nearest, &behind)) {
        /* (Behind the camera altogether it hid nothing; across the near plane, anything.) */
        if (behind) {
            return true;
        }
        *whole = true;
        return false;
    }
    const float x0 = fmaxf(floorf(rect[0]) - 1.0f, 0.0f);
    const float y0 = fmaxf(floorf(rect[1]) - 1.0f, 0.0f);
    const float x1 = fminf(floorf(rect[2]) + 1.0f, (float)record->width - 1.0f);
    const float y1 = fminf(floorf(rect[3]) + 1.0f, (float)record->height - 1.0f);
    if (x1 < x0 || y1 < y0) {
        return true;
    }
    const ProbeRect hole = { (uint32_t)x0, (uint32_t)y0, (uint32_t)x1, (uint32_t)y1 };
    (void)probe_rect_add(list, &hole);
    return true;
}

/* ------------------------------------------------------------------------------------------------- the ring */

/* Whether a frame submitted with frame telemetry (its serial) is still running: the telemetry keeps its fence until it
   has signalled (and an older frame's before it). Its fence is queried, never released or waited for, here. */
static bool probe_telemetry_holds(const BTBHGPUWindow *window, SDL_GPUDevice *device, uint64_t serial) {
    for (uint32_t index = 0u; index < window->frame_telemetry_pending_count; ++index) {
        const BTBHGPUFrameTelemetryPending *pending = &window->frame_telemetry_pending[index];
        if (pending->frame_serial == serial) {
            return pending->fence != NULL && !SDL_QueryGPUFence(device, pending->fence);
        }
    }
    return false;
}

/* Every slot that finished becomes FINISHED (its fence released); a slot left RECORDING by a frame that was dropped
   (cancelled) becomes FREE. Never waits. */
static void probe_poll(BTBHGPUWindow *window, BTBHGPUOcclusionProbe *probe) {
    for (uint32_t index = 0u; index < PROBE_SLOTS; ++index) {
        ProbeSlot *slot = &probe->slots[index];
        if (slot->state == PROBE_SLOT_RECORDING && (int)index != probe->recording) {
            slot->state = PROBE_SLOT_FREE;
        } else if (slot->state == PROBE_SLOT_IN_FLIGHT) {
            if (slot->fence != NULL) {
                if (SDL_QueryGPUFence(probe->device, slot->fence)) {
                    SDL_ReleaseGPUFence(probe->device, slot->fence);
                    slot->fence = NULL;
                    slot->state = PROBE_SLOT_FINISHED;
                }
            } else if (slot->telemetry_serial != 0u) {
                if (!probe_telemetry_holds(window, probe->device, slot->telemetry_serial)) {
                    slot->telemetry_serial = 0u;
                    slot->state = PROBE_SLOT_FINISHED;
                }
            } else {
                slot->state = PROBE_SLOT_FINISHED;
            }
        }
    }
}

/* The newest FINISHED slot copied out as the latest read-back (when newer than it); every FINISHED slot freed. */
static void probe_take_newest(BTBHGPUOcclusionProbe *probe, double *copy_milliseconds) {
    int newest = -1;
    for (uint32_t index = 0u; index < PROBE_SLOTS; ++index) {
        const ProbeSlot *slot = &probe->slots[index];
        if (slot->state == PROBE_SLOT_FINISHED &&
            (newest < 0 || slot->record.frame > probe->slots[newest].record.frame)) {
            newest = (int)index;
        }
    }
    if (newest >= 0 && (!probe->latest_valid || probe->slots[newest].record.frame > probe->latest.frame)) {
        ProbeSlot *slot = &probe->slots[newest];
        const uint64_t started = SDL_GetTicksNS();
        const size_t texels = (size_t)slot->record.width * slot->record.height;
        bool copied = false;
        if (texels * 2u > probe->level0_capacity) {
            float *bigger = realloc(probe->level0, texels * 2u * sizeof(float));
            if (bigger != NULL) {
                probe->level0 = bigger;
                probe->level0_capacity = texels * 2u;
            }
        }
        if (texels * 2u <= probe->level0_capacity) {
            const float *mapped = SDL_MapGPUTransferBuffer(probe->device, slot->buffer, false);
            if (mapped != NULL) {
                const uint32_t stride = probe->texel_bytes / (uint32_t)sizeof(float);
                if (stride == 2u) {
                    memcpy(probe->level0, mapped, texels * 2u * sizeof(float));
                } else {
                    for (size_t texel = 0u; texel < texels; ++texel) {
                        probe->level0[texel * 2u + 0u] = mapped[texel * stride + 0u];
                        probe->level0[texel * 2u + 1u] = mapped[texel * stride + 1u];
                    }
                }
                SDL_UnmapGPUTransferBuffer(probe->device, slot->buffer);
                copied = true;
            }
        }
        if (copied) {
            probe->latest = slot->record;
            probe->latest_holes.count = 0u;
            for (uint32_t hole = 0u; hole < slot->holes.count; ++hole) {
                (void)probe_rect_add(&probe->latest_holes, &slot->holes.rects[hole]);
            }
            probe->latest_valid = true;
            probe->levels_for = 0u;
        }
        *copy_milliseconds = (double)(SDL_GetTicksNS() - started) / 1000000.0;
    }
    for (uint32_t index = 0u; index < PROBE_SLOTS; ++index) {
        if (probe->slots[index].state == PROBE_SLOT_FINISHED) {
            probe->slots[index].state = PROBE_SLOT_FREE;
        }
    }
}

static void probe_release_gpu(BTBHGPUOcclusionProbe *probe, bool wait) {
    SDL_GPUDevice *device = probe->device;
    if (device == NULL) {
        return;
    }
    for (uint32_t index = 0u; index < PROBE_SLOTS; ++index) {
        ProbeSlot *slot = &probe->slots[index];
        if (slot->fence != NULL) {
            if (wait && !SDL_QueryGPUFence(device, slot->fence)) {
                (void)SDL_WaitForGPUFences(device, true, &slot->fence, 1u);
            }
            SDL_ReleaseGPUFence(device, slot->fence);
            slot->fence = NULL;
        }
        if (slot->buffer != NULL) {
            SDL_ReleaseGPUTransferBuffer(device, slot->buffer);
            slot->buffer = NULL;
        }
        slot->buffer_bytes = 0u;
        slot->state = PROBE_SLOT_FREE;
        slot->telemetry_serial = 0u;
    }
    if (probe->target != NULL) {
        SDL_ReleaseGPUTexture(device, probe->target);
        probe->target = NULL;
    }
    if (probe->pipeline != NULL) {
        SDL_ReleaseGPUGraphicsPipeline(device, probe->pipeline);
        probe->pipeline = NULL;
    }
    if (probe->sampler != NULL) {
        SDL_ReleaseGPUSampler(device, probe->sampler);
        probe->sampler = NULL;
    }
    probe->recording = -1;
}

void btbh_gpu_occlusion_probe_release(BTBHGPUWindow *window) {
    if (window == NULL || window->occlusion_probe == NULL) {
        return;
    }
    BTBHGPUOcclusionProbe *probe = window->occlusion_probe;
    const bool live = window->device != NULL && !window->device->shutdown && window->device->gpu == probe->device;
    if (live) {
        probe_release_gpu(probe, true);
    }
    for (uint32_t index = 0u; index < PROBE_SLOTS; ++index) {
        free(probe->slots[index].holes.rects);
    }
    free(probe->latest_holes.rects);
    free(probe->level0);
    free(probe->levels);
    free(probe->pending_holes);
    free(probe->changed);
    free(probe->debug_culled);
    free(probe->debug_batches);
    free(probe);
    window->occlusion_probe = NULL;
}

/* ------------------------------------------------------------------------------------------------- configure */

BTBHGPUResult btbh_gpu_window_occlusion_probe_configure_test(
    BTBHGPUWindow *window,
    const BTBHGPUOcclusionProbeSettings *settings
) {
    if (window == NULL) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    if (settings == NULL || settings->flags == 0u) {
        btbh_gpu_occlusion_probe_release(window);
        return BTBH_GPU_OK;
    }
    const uint32_t known = BTBH_GPU_OCCLUSION_PROBE_ENABLED | BTBH_GPU_OCCLUSION_PROBE_DRY_RUN |
        BTBH_GPU_OCCLUSION_PROBE_NO_AUTO_HOLES;
    const uint32_t texel = settings->texel_pixels;
    if ((settings->flags & ~known) != 0u ||
        (texel != 0u && texel != 4u && texel != 8u && texel != 16u) ||
        !isfinite(settings->cut_distance) || settings->cut_distance < 0.0f ||
        !isfinite(settings->margin_scale) || settings->margin_scale < 0.0f ||
        !isfinite(settings->depth_bias) || settings->depth_bias < 0.0f ||
        settings->reserved[0] != 0u || settings->reserved[1] != 0u ||
        window->device == NULL || window->device->gpu == NULL) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    if ((settings->flags & BTBH_GPU_OCCLUSION_PROBE_ENABLED) == 0u) {
        btbh_gpu_occlusion_probe_release(window);
        return BTBH_GPU_OK;
    }
    if (window->occlusion_probe == NULL) {
        BTBHGPUOcclusionProbe *probe = calloc(1u, sizeof(*probe));
        if (probe == NULL) {
            return BTBH_GPU_DEVICE_FAILURE;
        }
        probe->device = window->device->gpu;
        probe->recording = -1;
        probe->next_frame = 1u;
        window->occlusion_probe = probe;
    }
    BTBHGPUOcclusionProbe *probe = window->occlusion_probe;
    probe->settings = *settings;
    if (probe->settings.texel_pixels == 0u) {
        probe->settings.texel_pixels = 8u;
    }
    if (probe->settings.max_frames_late == 0u) {
        probe->settings.max_frames_late = 4u;
    }
    if (probe->settings.cut_distance == 0.0f) {
        probe->settings.cut_distance = 4.0f;
    }
    if (probe->settings.margin_scale == 0.0f) {
        probe->settings.margin_scale = 1.5f;
    }
    if (probe->settings.depth_bias == 0.0f) {
        probe->settings.depth_bias = 1e-6f;
    }
    return BTBH_GPU_OK;
}

/* ------------------------------------------------------------------------------------------------- the frame */

bool btbh_gpu_occlusion_probe_on(const BTBHGPUWindow *window) {
    return window != NULL && window->occlusion_probe != NULL;
}

static bool probe_ensure_gpu(
    BTBHGPUOcclusionProbe *probe,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t width,
    uint32_t height,
    char *error,
    size_t error_capacity
) {
    SDL_GPUDevice *device = probe->device;
    if (probe->pipeline != NULL && probe->pipeline_format != shader_format) {
        SDL_ReleaseGPUGraphicsPipeline(device, probe->pipeline);
        probe->pipeline = NULL;
    }
    if (probe->target_format == SDL_GPU_TEXTUREFORMAT_INVALID) {
        const bool two = SDL_GPUTextureSupportsFormat(device, SDL_GPU_TEXTUREFORMAT_R32G32_FLOAT,
            SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
        probe->target_format = two ? SDL_GPU_TEXTUREFORMAT_R32G32_FLOAT : SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT;
        probe->texel_bytes = two ? 8u : 16u;
    }
    if (probe->pipeline == NULL) {
        /* production_occlusion_depth.frag beside the post fragment shader, drawn with the post vertex shader. */
        char path[PROBE_PATH_CAPACITY];
        const char *slash = strrchr(post_fragment_shader_path, '/');
        const char *backslash = strrchr(post_fragment_shader_path, '\\');
        const char *separator = backslash != NULL && (slash == NULL || backslash > slash) ? backslash : slash;
        const size_t directory = separator == NULL ? 0u : (size_t)(separator - post_fragment_shader_path + 1);
        const char *extension = shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "metallib" : "spv";
        if (directory + 64u >= sizeof(path)) {
            (void)snprintf(error, error_capacity, "The occlusion probe's shader path is too long");
            return false;
        }
        memcpy(path, post_fragment_shader_path, directory);
        (void)snprintf(path + directory, sizeof(path) - directory, "production_occlusion_depth.frag.%s", extension);
        const SDL_GPUShaderFormat format = shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB
            ? SDL_GPU_SHADERFORMAT_METALLIB
            : SDL_GPU_SHADERFORMAT_SPIRV;
        const char *entrypoint = shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "main0" : "main";
        SDL_GPUShader *shaders[2] = { NULL, NULL };
        const char *paths[2] = { post_vertex_shader_path, path };
        for (uint32_t stage = 0u; stage < 2u; ++stage) {
            const uint64_t started = btbh_gpu_lazy_creation_clock();
            size_t bytes = 0u;
            void *code = SDL_LoadFile(paths[stage], &bytes);
            if (code == NULL || bytes == 0u) {
                SDL_free(code);
                (void)snprintf(error, error_capacity,
                    "The occlusion probe's shader file is missing or empty (build the diag/occlusion-probe shaders): %s",
                    paths[stage]);
                if (shaders[0] != NULL) {
                    SDL_ReleaseGPUShader(device, shaders[0]);
                }
                return false;
            }
            SDL_GPUShaderCreateInfo info;
            SDL_zero(info);
            info.code = code;
            info.code_size = bytes;
            info.entrypoint = entrypoint;
            info.format = format;
            info.stage = stage == 0u ? SDL_GPU_SHADERSTAGE_VERTEX : SDL_GPU_SHADERSTAGE_FRAGMENT;
            info.num_samplers = stage == 0u ? 0u : 1u;
            info.num_uniform_buffers = stage == 0u ? 0u : 1u;
            shaders[stage] = btbh_gpu_create_shader_from(device, &info, paths[stage], started, __func__);
            SDL_free(code);
            if (shaders[stage] == NULL) {
                (void)snprintf(error, error_capacity, "%s", SDL_GetError());
                if (shaders[0] != NULL && stage == 1u) {
                    SDL_ReleaseGPUShader(device, shaders[0]);
                }
                return false;
            }
        }
        SDL_GPUColorTargetDescription color_target;
        SDL_zero(color_target);
        color_target.format = probe->target_format;
        color_target.blend_state.color_write_mask = 0x0fu;
        SDL_GPUGraphicsPipelineCreateInfo info;
        SDL_zero(info);
        info.vertex_shader = shaders[0];
        info.fragment_shader = shaders[1];
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
        info.target_info.color_target_descriptions = &color_target;
        info.target_info.num_color_targets = 1u;
        probe->pipeline = btbh_gpu_create_graphics_pipeline(device, &info);
        SDL_ReleaseGPUShader(device, shaders[0]);
        SDL_ReleaseGPUShader(device, shaders[1]);
        if (probe->pipeline == NULL) {
            (void)snprintf(error, error_capacity, "%s", SDL_GetError());
            return false;
        }
        probe->pipeline_format = shader_format;
    }
    if (probe->sampler == NULL) {
        SDL_GPUSamplerCreateInfo info;
        SDL_zero(info);
        info.min_filter = SDL_GPU_FILTER_NEAREST;
        info.mag_filter = SDL_GPU_FILTER_NEAREST;
        info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        probe->sampler = SDL_CreateGPUSampler(device, &info);
        if (probe->sampler == NULL) {
            (void)snprintf(error, error_capacity, "%s", SDL_GetError());
            return false;
        }
    }
    if (probe->target == NULL || probe->target_width != width || probe->target_height != height) {
        if (probe->target != NULL) {
            SDL_ReleaseGPUTexture(device, probe->target);
            probe->target = NULL;
        }
        SDL_GPUTextureCreateInfo info;
        SDL_zero(info);
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = probe->target_format;
        info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        info.width = width;
        info.height = height;
        info.layer_count_or_depth = 1u;
        info.num_levels = 1u;
        info.sample_count = SDL_GPU_SAMPLECOUNT_1;
        probe->target = SDL_CreateGPUTexture(device, &info);
        if (probe->target == NULL) {
            probe->target_width = 0u;
            probe->target_height = 0u;
            (void)snprintf(error, error_capacity, "%s", SDL_GetError());
            return false;
        }
        probe->target_width = width;
        probe->target_height = height;
    }
    return true;
}

/* The movers' holes of a frame: each opaque batch of transient instances (posed or not; RFC 0024's rule), each
   instance a sphere round its origin (the geometry's farthest corner times its largest scale, x 1.5 posed), its screen
   rectangle from interval arithmetic on its centre's clip coordinates (one transform an instance). A sphere that
   reaches across the near plane, or a geometry without bounds, makes the record unusable. */
static void probe_movers(
    BTBHGPUOcclusionProbe *probe,
    ProbeSlot *slot,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const uint8_t *scene_visibility,
    const uint8_t *view_visibility,
    const float *instances,
    uint32_t transient_instance_count
) {
    ProbeRecord *record = &slot->record;
    const float *m = record->view_projection;
    const float reach_x = sqrtf(m[0] * m[0] + m[4] * m[4] + m[8] * m[8]);
    const float reach_y = sqrtf(m[1] * m[1] + m[5] * m[5] + m[9] * m[9]);
    const float reach_w = sqrtf(m[3] * m[3] + m[7] * m[7] + m[11] * m[11]);
    const float scale_u = (float)record->render_width / (float)record->texel_pixels;
    const float scale_v = (float)record->render_height / (float)record->texel_pixels;
    for (uint32_t index = 0u; index < batch_count && !record->unusable; ++index) {
        const BTBHGPUSceneGeometryBatch *batch = &batches[index];
        if ((scene_visibility != NULL && scene_visibility[index] == 0u) ||
            (view_visibility != NULL && view_visibility[index] == 0u) ||
            batch->instance_buffer != NULL ||
            batch->surface_variant == BTBH_GPU_SCENE_SURFACE_REFRACT ||
            btbh_gpu_scene_uses_transparent_pass(batch->blend_mode, batch->transparency_enabled != 0u)) {
            continue;
        }
        const float *low = NULL;
        const float *high = NULL;
        if (batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL && batch->model != NULL) {
            low = batch->model->minimum;
            high = batch->model->maximum;
        } else if (batch->custom_mesh != NULL && batch->custom_mesh->bounds_valid) {
            low = batch->custom_mesh->minimum;
            high = batch->custom_mesh->maximum;
        }
        if (low == NULL) {
            record->unusable = true;
            break;
        }
        float corner = 0.0f;
        for (uint32_t axis = 0u; axis < 3u; ++axis) {
            const float far_axis = fmaxf(fabsf(low[axis]), fabsf(high[axis]));
            corner += far_axis * far_axis;
        }
        const bool posed = batch->animation_library != NULL || batch->animation_pose != NULL;
        const float radius = sqrtf(corner) * (posed ? 1.5f : 1.0f);
        for (uint32_t instance = 0u; instance < batch->instance_count; ++instance) {
            const uint32_t at = batch->first_instance + instance;
            if (instances == NULL || at >= transient_instance_count) {
                break;
            }
            const float *matrix = &instances[(size_t)at * PROBE_INSTANCE_FLOATS];
            float scale = 0.0f;
            for (uint32_t column = 0u; column < 3u; ++column) {
                const float *c = &matrix[column * 4u];
                scale = fmaxf(scale, sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]));
            }
            const float r = radius * scale;
            float centre[3] = { matrix[12], matrix[13], matrix[14] };
            if (!isfinite(r) || !isfinite(centre[0]) || !isfinite(centre[1]) || !isfinite(centre[2])) {
                record->unusable = true;
                break;
            }
            probe_bend(record->curvature, centre);
            float clip[4];
            probe_transform(m, centre, clip);
            const float w_low = clip[3] - r * reach_w;
            const float w_high = clip[3] + r * reach_w;
            if (w_high <= 0.0f) {
                continue;
            }
            if (w_low <= 1e-4f) {
                record->unusable = true;
                break;
            }
            const float x_low = clip[0] - r * reach_x;
            const float x_high = clip[0] + r * reach_x;
            const float y_low = clip[1] - r * reach_y;
            const float y_high = clip[1] + r * reach_y;
            const float nx0 = fminf(x_low / w_low, x_low / w_high);
            const float nx1 = fmaxf(x_high / w_low, x_high / w_high);
            const float ny0 = fminf(y_low / w_low, y_low / w_high);
            const float ny1 = fmaxf(y_high / w_low, y_high / w_high);
            const float u0 = floorf((nx0 * 0.5f + 0.5f) * scale_u) - 1.0f;
            const float u1 = floorf((nx1 * 0.5f + 0.5f) * scale_u) + 1.0f;
            const float v0 = floorf((0.5f - ny1 * 0.5f) * scale_v) - 1.0f;
            const float v1 = floorf((0.5f - ny0 * 0.5f) * scale_v) + 1.0f;
            if (u1 < 0.0f || v1 < 0.0f || u0 >= (float)record->width || v0 >= (float)record->height) {
                continue;
            }
            const ProbeRect hole = {
                (uint32_t)fmaxf(u0, 0.0f), (uint32_t)fmaxf(v0, 0.0f),
                (uint32_t)fminf(u1, (float)record->width - 1.0f), (uint32_t)fminf(v1, (float)record->height - 1.0f)
            };
            if (!probe_rect_add(&slot->holes, &hole)) {
                record->unusable = true;
                break;
            }
        }
    }
    (void)probe;
}

bool btbh_gpu_occlusion_probe_encode(
    BTBHGPUWindow *window,
    SDL_GPUCommandBuffer *command,
    bool qualifies,
    SDL_GPUTexture *depth_texture,
    uint32_t render_width,
    uint32_t render_height,
    const float view_projection[16],
    const float eye[3],
    const float curvature[4],
    bool temporal_reset,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const uint8_t *scene_visibility,
    const uint8_t *view_visibility,
    const float *instances,
    uint32_t transient_instance_count,
    char *error,
    size_t error_capacity
) {
    BTBHGPUOcclusionProbe *probe = window->occlusion_probe;
    if (probe == NULL) {
        return true;
    }
    const uint64_t frame = probe->next_frame++;
    if (temporal_reset && probe->reset_frame < frame) {
        probe->reset_frame = frame;
    }
    /* (The host's holes were for this frame, built or not.) */
    const uint32_t host_hole_count = probe->pending_hole_count;
    probe->pending_hole_count = 0u;
    if (probe->recording >= 0) {
        probe->slots[probe->recording].state = PROBE_SLOT_FREE;
        probe->recording = -1;
    }
    if (!qualifies || probe->device != window->device->gpu) {
        probe->skipped_frames += 1u;
        return true;
    }
    probe_poll(window, probe);
    /* A free slot, else the oldest finished one that isn't the newest finished (the next test's). */
    int chosen = -1;
    int newest_finished = -1;
    for (uint32_t index = 0u; index < PROBE_SLOTS; ++index) {
        const ProbeSlot *slot = &probe->slots[index];
        if (slot->state == PROBE_SLOT_FINISHED &&
            (newest_finished < 0 || slot->record.frame > probe->slots[newest_finished].record.frame)) {
            newest_finished = (int)index;
        }
    }
    for (uint32_t index = 0u; index < PROBE_SLOTS && chosen < 0; ++index) {
        if (probe->slots[index].state == PROBE_SLOT_FREE) {
            chosen = (int)index;
        }
    }
    for (uint32_t index = 0u; index < PROBE_SLOTS && chosen < 0; ++index) {
        const ProbeSlot *slot = &probe->slots[index];
        if (slot->state == PROBE_SLOT_FINISHED && (int)index != newest_finished) {
            chosen = (int)index;
        }
    }
    if (chosen < 0) {
        probe->skipped_frames += 1u;
        return true;
    }
    const uint32_t texel_pixels = probe->settings.texel_pixels;
    const uint32_t width = (render_width + texel_pixels - 1u) / texel_pixels;
    const uint32_t height = (render_height + texel_pixels - 1u) / texel_pixels;
    if (!probe_ensure_gpu(probe, post_vertex_shader_path, post_fragment_shader_path, shader_format, width, height,
            error, error_capacity)) {
        return false;
    }
    ProbeSlot *slot = &probe->slots[chosen];
    const uint32_t bytes = width * height * probe->texel_bytes;
    if (slot->buffer == NULL || slot->buffer_bytes < bytes) {
        if (slot->buffer != NULL) {
            SDL_ReleaseGPUTransferBuffer(probe->device, slot->buffer);
            slot->buffer = NULL;
        }
        SDL_GPUTransferBufferCreateInfo info;
        SDL_zero(info);
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = bytes;
        slot->buffer = SDL_CreateGPUTransferBuffer(probe->device, &info);
        if (slot->buffer == NULL) {
            slot->buffer_bytes = 0u;
            (void)snprintf(error, error_capacity, "%s", SDL_GetError());
            return false;
        }
        slot->buffer_bytes = bytes;
    }
    SDL_InsertGPUDebugLabel(command, "BTBH Occlusion Probe (diagnostic)");
    SDL_GPUColorTargetInfo target;
    SDL_zero(target);
    target.texture = probe->target;
    target.load_op = SDL_GPU_LOADOP_DONT_CARE;
    target.store_op = SDL_GPU_STOREOP_STORE;
    target.cycle = true;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(command, &target, 1u, NULL);
    if (pass == NULL) {
        (void)snprintf(error, error_capacity, "%s", SDL_GetError());
        return false;
    }
    SDL_BindGPUGraphicsPipeline(pass, probe->pipeline);
    SDL_GPUTextureSamplerBinding binding;
    SDL_zero(binding);
    binding.texture = depth_texture;
    binding.sampler = probe->sampler;
    SDL_BindGPUFragmentSamplers(pass, 0u, &binding, 1u);
    const float source[4] = {
        1.0f / (float)render_width, 1.0f / (float)render_height, (float)texel_pixels, 0.0f
    };
    SDL_PushGPUFragmentUniformData(command, 0u, source, sizeof(source));
    SDL_DrawGPUPrimitives(pass, 3u, 1u, 0u, 0u);
    SDL_EndGPURenderPass(pass);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
    if (copy == NULL) {
        (void)snprintf(error, error_capacity, "%s", SDL_GetError());
        return false;
    }
    SDL_GPUTextureRegion region;
    SDL_zero(region);
    region.texture = probe->target;
    region.w = width;
    region.h = height;
    region.d = 1u;
    SDL_GPUTextureTransferInfo destination;
    SDL_zero(destination);
    destination.transfer_buffer = slot->buffer;
    SDL_DownloadFromGPUTexture(copy, &region, &destination);
    SDL_EndGPUCopyPass(copy);

    ProbeRecord *record = &slot->record;
    SDL_zerop(record);
    record->frame = frame;
    memcpy(record->view_projection, view_projection, sizeof(record->view_projection));
    memcpy(record->eye, eye, sizeof(record->eye));
    memcpy(record->curvature, curvature, sizeof(record->curvature));
    record->render_width = render_width;
    record->render_height = render_height;
    record->width = width;
    record->height = height;
    record->texel_pixels = texel_pixels;
    slot->holes.count = 0u;
    const uint64_t movers_started = SDL_GetTicksNS();
    if ((probe->settings.flags & BTBH_GPU_OCCLUSION_PROBE_NO_AUTO_HOLES) == 0u) {
        probe_movers(probe, slot, batches, batch_count, scene_visibility, view_visibility, instances,
            transient_instance_count);
    }
    for (uint32_t index = 0u; index < host_hole_count && !record->unusable; ++index) {
        bool whole = false;
        (void)probe_box_hole(record, &probe->pending_holes[index], &slot->holes, &whole);
        record->unusable = record->unusable || whole;
    }
    record->movers_milliseconds = (double)(SDL_GetTicksNS() - movers_started) / 1000000.0;
    slot->state = PROBE_SLOT_RECORDING;
    slot->fence = NULL;
    slot->telemetry_serial = 0u;
    probe->recording = chosen;
    return true;
}

/* ------------------------------------------------------------------------------------------------- submission */

static ProbeSlot *probe_recording_slot(BTBHGPUWindow *window) {
    BTBHGPUOcclusionProbe *probe = window != NULL ? window->occlusion_probe : NULL;
    if (probe == NULL || probe->recording < 0) {
        return NULL;
    }
    ProbeSlot *slot = &probe->slots[probe->recording];
    probe->recording = -1;
    return slot->state == PROBE_SLOT_RECORDING ? slot : NULL;
}

bool btbh_gpu_occlusion_probe_submit(BTBHGPUWindow *window, SDL_GPUCommandBuffer *command) {
    ProbeSlot *slot = probe_recording_slot(window);
    if (slot == NULL) {
        return SDL_SubmitGPUCommandBuffer(command);
    }
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    if (fence == NULL) {
        slot->state = PROBE_SLOT_FREE;
        return false;
    }
    slot->fence = fence;
    slot->state = PROBE_SLOT_IN_FLIGHT;
    return true;
}

void btbh_gpu_occlusion_probe_note_telemetry(BTBHGPUWindow *window, uint64_t frame_serial) {
    ProbeSlot *slot = probe_recording_slot(window);
    if (slot != NULL) {
        slot->telemetry_serial = frame_serial;
        slot->state = PROBE_SLOT_IN_FLIGHT;
    }
}

void btbh_gpu_occlusion_probe_note_finished(BTBHGPUWindow *window) {
    ProbeSlot *slot = probe_recording_slot(window);
    if (slot != NULL) {
        slot->state = PROBE_SLOT_FINISHED;
    }
}

/* ------------------------------------------------------------------------------------------------- the test */

/* The CPU levels from the latest read-back: level 0 with its holes and every changed box given after its frame made
   far (R 1), then 2 x 2 max (R) and min (G) up to one texel. */
static void probe_build_levels(BTBHGPUOcclusionProbe *probe) {
    const ProbeRecord *record = &probe->latest;
    size_t total = 0u;
    uint32_t w = record->width;
    uint32_t h = record->height;
    uint32_t count = 0u;
    while (count < PROBE_MAX_LEVELS) {
        probe->level_width[count] = w;
        probe->level_height[count] = h;
        probe->level_offset[count] = total;
        total += (size_t)w * h * 2u;
        count += 1u;
        if (w == 1u && h == 1u) {
            break;
        }
        w = (w + 1u) / 2u;
        h = (h + 1u) / 2u;
    }
    probe->level_count = 0u;
    if (total > probe->levels_capacity) {
        float *bigger = realloc(probe->levels, total * sizeof(float));
        if (bigger == NULL) {
            return;
        }
        probe->levels = bigger;
        probe->levels_capacity = total;
    }
    float *level0 = probe->levels;
    memcpy(level0, probe->level0, (size_t)record->width * record->height * 2u * sizeof(float));
    /* Holes: the movers' and the host's of its frame, and what changed since. */
    ProbeRects changed_rects = { NULL, 0u, 0u };
    bool whole = record->unusable;
    for (uint32_t index = 0u; index < probe->changed_count && !whole; ++index) {
        if (probe->changed[index].frame > record->frame) {
            (void)probe_box_hole(record, &probe->changed[index].box, &changed_rects, &whole);
        }
    }
    uint32_t holes = 0u;
    for (uint32_t list = 0u; list < 2u; ++list) {
        const ProbeRects *rects = list == 0u ? &probe->latest_holes : &changed_rects;
        for (uint32_t index = 0u; index < rects->count; ++index) {
            const ProbeRect *rect = &rects->rects[index];
            for (uint32_t y = rect->y0; y <= rect->y1; ++y) {
                for (uint32_t x = rect->x0; x <= rect->x1; ++x) {
                    level0[((size_t)y * record->width + x) * 2u] = 1.0f;
                }
            }
            holes += 1u;
        }
    }
    free(changed_rects.rects);
    for (uint32_t level = 1u; level < count; ++level) {
        const float *below = probe->levels + probe->level_offset[level - 1u];
        float *here = probe->levels + probe->level_offset[level];
        const uint32_t bw = probe->level_width[level - 1u];
        const uint32_t bh = probe->level_height[level - 1u];
        for (uint32_t y = 0u; y < probe->level_height[level]; ++y) {
            for (uint32_t x = 0u; x < probe->level_width[level]; ++x) {
                float farthest = 0.0f;
                float nearest = 1.0f;
                for (uint32_t dy = 0u; dy < 2u; ++dy) {
                    for (uint32_t dx = 0u; dx < 2u; ++dx) {
                        const uint32_t sx = SDL_min(x * 2u + dx, bw - 1u);
                        const uint32_t sy = SDL_min(y * 2u + dy, bh - 1u);
                        const float *texel = &below[((size_t)sy * bw + sx) * 2u];
                        farthest = fmaxf(farthest, texel[0]);
                        nearest = fminf(nearest, texel[1]);
                    }
                }
                here[((size_t)y * probe->level_width[level] + x) * 2u + 0u] = farthest;
                here[((size_t)y * probe->level_width[level] + x) * 2u + 1u] = nearest;
            }
        }
    }
    probe->level_count = count;
    probe->levels_for = record->frame;
    probe->levels_generation = probe->changed_generation;
    probe->levels_hole_count = holes;
    probe->levels_unusable = whole;
}

/* The level whose texels cover level-0 texels [x0, x1] x [y0, y1] with at most 4 x 4 of them, and that range there. */
static uint32_t probe_level_for(const BTBHGPUOcclusionProbe *probe, const uint32_t texels[4], uint32_t range[4]) {
    uint32_t level = 0u;
    for (;;) {
        range[0] = texels[0] >> level;
        range[1] = texels[1] >> level;
        range[2] = texels[2] >> level;
        range[3] = texels[3] >> level;
        if ((range[2] - range[0] < 4u && range[3] - range[1] < 4u) || level + 1u >= probe->level_count) {
            range[2] = SDL_min(range[2], probe->level_width[level] - 1u);
            range[3] = SDL_min(range[3], probe->level_height[level] - 1u);
            return level;
        }
        level += 1u;
    }
}

/* The nearest view depth (clip w) of the read-back's depth under level-0 texels `texels`: the min channel there,
   unprojected at the range's centre and projected again. */
static float probe_nearest_distance(const BTBHGPUOcclusionProbe *probe, const float inverse[16],
    const uint32_t texels[4]) {
    uint32_t range[4];
    const uint32_t level = probe_level_for(probe, texels, range);
    const float *data = probe->levels + probe->level_offset[level];
    float nearest = 1.0f;
    for (uint32_t y = range[1]; y <= range[3]; ++y) {
        for (uint32_t x = range[0]; x <= range[2]; ++x) {
            nearest = fminf(nearest, data[((size_t)y * probe->level_width[level] + x) * 2u + 1u]);
        }
    }
    const ProbeRecord *record = &probe->latest;
    const float u = 0.5f * (float)(texels[0] + texels[2] + 1u) / (float)record->width;
    const float v = 0.5f * (float)(texels[1] + texels[3] + 1u) / (float)record->height;
    const float ndc[3] = { u * 2.0f - 1.0f, 1.0f - v * 2.0f, nearest };
    float world[4];
    probe_transform(inverse, ndc, world);
    if (!(fabsf(world[3]) > 1e-12f)) {
        return 0.0f;
    }
    const float point[3] = { world[0] / world[3], world[1] / world[3], world[2] / world[3] };
    float clip[4];
    probe_transform(record->view_projection, point, clip);
    return clip[3];
}

/* One box against the latest read-back: culled when every texel under its rectangle (grown by the parallax margin)
   is nearer than its nearest point. *tested: it reached the compare. */
static bool probe_test_box(
    const BTBHGPUOcclusionProbe *probe,
    const float inverse[16],
    float pixels_per_unit,
    const BTBHGPUOcclusionProbeBox *box,
    float shift,
    bool *tested,
    float *margin_used
) {
    *tested = false;
    const ProbeRecord *record = &probe->latest;
    float rect[4];
    float nearest = 0.0f;
    if (!probe_project_box(record, box, shift, rect, &nearest, NULL)) {
        return false;
    }
    uint32_t texels[4];
    if (!probe_texels(record, rect, 0.0f, texels)) {
        return false;
    }
    /* The parallax margin: what the eye's move shifts the nearest depth under the rectangle, in level-0 texels. */
    float margin = 1.0f;
    if (shift > 0.0f) {
        float grown = 1.0f;
        for (uint32_t round = 0u; round < 2u; ++round) {
            uint32_t around[4];
            if (!probe_texels(record, rect, grown, around)) {
                return false;
            }
            const float depth = probe_nearest_distance(probe, inverse, around);
            if (!(depth > 1e-4f)) {
                return false;
            }
            const float next = ceilf(probe->settings.margin_scale * pixels_per_unit * shift /
                (depth * (float)record->texel_pixels)) + 1.0f;
            margin = fmaxf(margin, next);
            if (margin > PROBE_MAX_MARGIN) {
                return false;
            }
            grown = margin;
        }
    }
    if (!probe_texels(record, rect, margin, texels)) {
        return false;
    }
    *margin_used = fmaxf(*margin_used, margin);
    *tested = true;
    uint32_t range[4];
    const uint32_t level = probe_level_for(probe, texels, range);
    const float *data = probe->levels + probe->level_offset[level];
    const float limit = nearest - probe->settings.depth_bias;
    for (uint32_t y = range[1]; y <= range[3]; ++y) {
        for (uint32_t x = range[0]; x <= range[2]; ++x) {
            if (!(data[((size_t)y * probe->level_width[level] + x) * 2u] < limit)) {
                return false;
            }
        }
    }
    return true;
}

static bool probe_debug_view(void) {
    const char *value = SDL_getenv("BTBH_DEBUG_OCCLUSION");
    return value != NULL && value[0] == '1';
}

BTBHGPUResult btbh_gpu_window_occlusion_probe_test(
    BTBHGPUWindow *window,
    const BTBHGPUOcclusionProbeFrame *frame,
    BTBHGPUOcclusionProbeReport *report
) {
    if (report == NULL) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    SDL_zerop(report);
    report->frames_late = UINT32_MAX;
    const uint32_t known = BTBH_GPU_OCCLUSION_PROBE_FRAME_RESET | BTBH_GPU_OCCLUSION_PROBE_FRAME_QUERY_ONLY;
    if (window == NULL || window->occlusion_probe == NULL || frame == NULL ||
        (frame->boxes == NULL && frame->box_count > 0u) || frame->box_count > PROBE_MAX_BOXES ||
        (frame->flags & ~known) != 0u || frame->reserved0 != 0u ||
        !isfinite(frame->eye[0]) || !isfinite(frame->eye[1]) || !isfinite(frame->eye[2]) ||
        (frame->holes == NULL && frame->hole_count > 0u) || frame->hole_count > PROBE_MAX_BOXES ||
        (frame->changed == NULL && frame->changed_count > 0u) || frame->changed_count > PROBE_MAX_BOXES) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    BTBHGPUOcclusionProbe *probe = window->occlusion_probe;
    const bool query_only = (frame->flags & BTBH_GPU_OCCLUSION_PROBE_FRAME_QUERY_ONLY) != 0u;
    const bool dry_run = (probe->settings.flags & BTBH_GPU_OCCLUSION_PROBE_DRY_RUN) != 0u;
    const bool debug_view = probe_debug_view();
    const uint64_t frame_number = probe->next_frame;
    report->frame = frame_number;
    const uint64_t poll_started = SDL_GetTicksNS();
    probe_poll(window, probe);
    report->cpu_poll_milliseconds = (double)(SDL_GetTicksNS() - poll_started) / 1000000.0;
    probe_take_newest(probe, &report->cpu_copy_milliseconds);
    if (!query_only) {
        if ((frame->flags & BTBH_GPU_OCCLUSION_PROBE_FRAME_RESET) != 0u && probe->reset_frame < frame_number) {
            probe->reset_frame = frame_number;
        }
        /* Changed boxes: kept while a read-back from before them may still be used. */
        uint32_t kept = 0u;
        for (uint32_t index = 0u; index < probe->changed_count; ++index) {
            if (probe->changed[index].frame + probe->settings.max_frames_late + PROBE_SLOTS >= frame_number) {
                probe->changed[kept++] = probe->changed[index];
            }
        }
        if (kept != probe->changed_count) {
            probe->changed_count = kept;
            probe->changed_generation += 1u;
        }
        if (frame->changed_count > 0u &&
            probe_grow((void **)&probe->changed, &probe->changed_capacity, probe->changed_count + frame->changed_count,
                sizeof(ProbeChanged))) {
            for (uint32_t index = 0u; index < frame->changed_count; ++index) {
                probe->changed[probe->changed_count].frame = frame_number;
                probe->changed[probe->changed_count].box = frame->changed[index];
                probe->changed_count += 1u;
            }
            probe->changed_generation += 1u;
        }
        probe->pending_hole_count = 0u;
        if (frame->hole_count > 0u &&
            probe_grow((void **)&probe->pending_holes, &probe->pending_hole_capacity, frame->hole_count,
                sizeof(BTBHGPUOcclusionProbeBox))) {
            memcpy(probe->pending_holes, frame->holes, (size_t)frame->hole_count * sizeof(BTBHGPUOcclusionProbeBox));
            probe->pending_hole_count = frame->hole_count;
        }
    }
    for (uint32_t index = 0u; index < PROBE_SLOTS; ++index) {
        report->in_flight += probe->slots[index].state == PROBE_SLOT_IN_FLIGHT ? 1u : 0u;
    }
    report->skipped_frames = probe->skipped_frames;
    /* Which read-back, and whether it may be used. */
    uint32_t cut = BTBH_GPU_OCCLUSION_PROBE_CUT_NONE;
    float shift = 0.0f;
    if (!probe->latest_valid) {
        cut = BTBH_GPU_OCCLUSION_PROBE_CUT_NO_READBACK;
    } else {
        const ProbeRecord *record = &probe->latest;
        report->readback_frame = record->frame;
        report->frames_late = (uint32_t)SDL_min(frame_number - record->frame, (uint64_t)UINT32_MAX - 1u);
        report->readback_width = record->width;
        report->readback_height = record->height;
        report->cpu_movers_milliseconds = record->movers_milliseconds;
        const float dx = frame->eye[0] - record->eye[0];
        const float dy = frame->eye[1] - record->eye[1];
        const float dz = frame->eye[2] - record->eye[2];
        shift = sqrtf(dx * dx + dy * dy + dz * dz);
        report->eye_shift = shift;
        if (record->frame < probe->reset_frame) {
            cut = BTBH_GPU_OCCLUSION_PROBE_CUT_RESET;
        } else if (report->frames_late > probe->settings.max_frames_late) {
            cut = BTBH_GPU_OCCLUSION_PROBE_CUT_TOO_LATE;
        } else if (shift > probe->settings.cut_distance) {
            cut = BTBH_GPU_OCCLUSION_PROBE_CUT_EYE_MOVED;
        } else if (record->unusable) {
            cut = BTBH_GPU_OCCLUSION_PROBE_CUT_UNUSABLE;
        }
    }
    float inverse[16];
    if (cut == BTBH_GPU_OCCLUSION_PROBE_CUT_NONE) {
        const uint64_t levels_started = SDL_GetTicksNS();
        if (probe->levels_for != probe->latest.frame || probe->levels_generation != probe->changed_generation ||
            probe->level_count == 0u) {
            probe_build_levels(probe);
        }
        report->cpu_levels_milliseconds = (double)(SDL_GetTicksNS() - levels_started) / 1000000.0;
        report->hole_count = probe->levels_hole_count;
        if (probe->level_count == 0u || probe->levels_unusable ||
            !probe_invert(probe->latest.view_projection, inverse)) {
            cut = BTBH_GPU_OCCLUSION_PROBE_CUT_UNUSABLE;
        }
    }
    report->cut_reason = cut;
    if (!query_only && debug_view) {
        if (probe_grow((void **)&probe->debug_culled, &probe->debug_capacity, frame->box_count, 1u)) {
            memset(probe->debug_culled, 0, frame->box_count);
            probe->debug_count = frame->box_count;
            probe->debug_frame = frame_number;
        }
    } else if (!query_only) {
        probe->debug_count = 0u;
    }
    const uint64_t test_started = SDL_GetTicksNS();
    const float *m = probe->latest.view_projection;
    const float pixels_per_unit = 0.5f * (float)probe->latest.render_height * sqrtf(m[1] * m[1] + m[5] * m[5] +
        m[9] * m[9]);
    const BTBHGPUOcclusionProbeBox *previous_box = NULL;
    bool previous_culled = false;
    bool previous_tested = false;
    float margin_used = 0.0f;
    for (uint32_t index = 0u; index < frame->box_count; ++index) {
        const BTBHGPUOcclusionProbeBox *box = &frame->boxes[index];
        bool culled = false;
        const bool candidate = probe_box_valid(box) && (frame->visibility == NULL || frame->visibility[index] != 0u);
        if (candidate) {
            report->candidate_count += 1u;
            if (cut == BTBH_GPU_OCCLUSION_PROBE_CUT_NONE) {
                bool tested = false;
                if (previous_box != NULL && memcmp(previous_box, box, sizeof(*box)) == 0) {
                    culled = previous_culled;
                    tested = previous_tested;
                } else {
                    culled = probe_test_box(probe, inverse, pixels_per_unit, box, shift, &tested, &margin_used);
                    previous_box = box;
                    previous_culled = culled;
                    previous_tested = tested;
                }
                report->tested_count += tested ? 1u : 0u;
                report->culled_count += culled ? 1u : 0u;
            }
        }
        if (frame->culled != NULL) {
            frame->culled[index] = culled ? 1u : 0u;
        }
        if (culled && !query_only) {
            if (debug_view) {
                if (probe->debug_count == frame->box_count) {
                    probe->debug_culled[index] = 1u;
                }
            } else if (!dry_run && frame->visibility != NULL) {
                frame->visibility[index] = 0u;
            }
        }
    }
    report->margin_texels = margin_used;
    report->cpu_test_milliseconds = (double)(SDL_GetTicksNS() - test_started) / 1000000.0;
    return BTBH_GPU_OK;
}

/* BTBH_DEBUG_OCCLUSION=1: the window frame the last probe call was for draws what it would have culled magenta. */
const BTBHGPUSceneGeometryBatch *btbh_gpu_occlusion_probe_debug_batches(
    BTBHGPUWindow *window,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count
) {
    BTBHGPUOcclusionProbe *probe = window != NULL ? window->occlusion_probe : NULL;
    if (probe == NULL || batches == NULL || probe->debug_count == 0u || probe->debug_count != batch_count ||
        probe->debug_frame != probe->next_frame) {
        return batches;
    }
    if (!probe_grow((void **)&probe->debug_batches, &probe->debug_batch_capacity, batch_count,
            sizeof(BTBHGPUSceneGeometryBatch))) {
        return batches;
    }
    memcpy(probe->debug_batches, batches, (size_t)batch_count * sizeof(BTBHGPUSceneGeometryBatch));
    for (uint32_t index = 0u; index < batch_count; ++index) {
        BTBHGPUSceneGeometryBatch *batch = &probe->debug_batches[index];
        if (probe->debug_culled[index] == 0u || batch->surface_variant != BTBH_GPU_SCENE_SURFACE_NONE) {
            continue;
        }
        batch->albedo_texture = NULL;
        batch->albedo_red = 255u;
        batch->albedo_green = 0u;
        batch->albedo_blue = 255u;
        batch->emission_texture = NULL;
        batch->emission_red = 255u;
        batch->emission_green = 0u;
        batch->emission_blue = 255u;
        batch->emission_alpha = 255u;
        batch->emission_energy = 4.0f;
    }
    return probe->debug_batches;
}
