/* Screen-space distortion on the CPU (RFC 0018, since 0.18.0): btbh_gpu_distortion.h, the reference the shaders
 * follow, and the public struct's layout. No GPU.
 * - BTBHGPUSceneDistortionSource: 64 bytes with RFC 0018's offsets; BTBHGPUSceneReport.distortion_sources_drawn in the
 *   byte after upscale_mode (the report keeps its size); the post flag's value.
 * - Each check of btbh_gpu_window_scene_set_distortion, with its message naming the source and the field; a NULL
 *   window refused.
 * - The profiles: 0 at their edges and C1 there, their peaks where RFC 0018 says, a ring's ramp by its centre.
 * - The fold clamp: at the clamped strength the Jacobian of p -> p - k d(p) stays positive at every pixel for every
 *   colour (chroma 0, 0.6 and 1), each shape facing and flat under a 45 degree camera, pushed and pulled, large flat
 *   shapes too; past it a flat disc folds.
 * - The haze: its noise within -1..1, repeating every 256 cells (the drift's wrap), a source's drift wrapped.
 * - Skipping and culling: zero radius, strength or ring width skipped; a source off to the side, behind the camera, or
 *   (scene views) on the other side of a view's half culled, one across the line kept; the bounds.
 * - The view rules: no fade with one view, the fade's ends, a read moved back to the margin.
 * - (Since 0.32.0, RFC 0018 phase 2) Sources on the height lift: LIFT without FLAT refused; the survey of a lifted
 *   source's ground (none, level, uneven, a hill's foot by the footprint, past the survey's limit); the lifted bounds;
 *   the fold clamp on ground falling away from the camera (every colour's Jacobian positive, where the plane's clamp
 *   folds); after the review (check_lift_review): narrow steep ground (a smooth ridge, a wall, a bank) unfolded by
 *   the clamp and folded by the first commit's, the same strength on both paths over level ground, a negative
 *   height_scale and world_to_uv scale, a ring across the heightfield's edge and a yawed camera. */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_distortion.h"

#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The core's view planes (RFC 0014; btbh_gpu_internal.h), for the half-plane culling. */
void btbh_gpu_scene_view_planes(const float clip[3], uint32_t output_width, uint32_t output_height,
    uint32_t render_width, uint32_t render_height, float clip_plane[4], float uv_plane[4]);

_Static_assert(sizeof(BTBHGPUSceneDistortionSource) == 64u, "a distortion source is 64 bytes");
_Static_assert(offsetof(BTBHGPUSceneDistortionSource, position) == 0u, "position");
_Static_assert(offsetof(BTBHGPUSceneDistortionSource, radius) == 12u, "radius");
_Static_assert(offsetof(BTBHGPUSceneDistortionSource, end) == 16u, "end");
_Static_assert(offsetof(BTBHGPUSceneDistortionSource, width) == 28u, "width");
_Static_assert(offsetof(BTBHGPUSceneDistortionSource, strength) == 32u, "strength");
_Static_assert(offsetof(BTBHGPUSceneDistortionSource, chroma) == 36u, "chroma");
_Static_assert(offsetof(BTBHGPUSceneDistortionSource, haze_scale) == 40u, "haze_scale");
_Static_assert(offsetof(BTBHGPUSceneDistortionSource, haze_speed) == 44u, "haze_speed");
_Static_assert(offsetof(BTBHGPUSceneDistortionSource, shape) == 48u, "shape");
_Static_assert(offsetof(BTBHGPUSceneDistortionSource, mode) == 52u, "mode");
_Static_assert(offsetof(BTBHGPUSceneDistortionSource, flags) == 56u, "flags");
_Static_assert(offsetof(BTBHGPUSceneDistortionSource, reserved) == 60u, "reserved");
_Static_assert(offsetof(BTBHGPUSceneReport, distortion_sources_drawn) == offsetof(BTBHGPUSceneReport, upscale_mode) + 1u,
    "distortion_sources_drawn takes upscale_reserved[0]");
/* RFC 0037 (0.45.0): soft_fade_fallback_count takes the next byte (upscale_reserved[0] since 0.18.0). */
_Static_assert(
    offsetof(BTBHGPUSceneReport, soft_fade_fallback_count) == offsetof(BTBHGPUSceneReport, upscale_mode) + 2u,
    "soft_fade_fallback_count takes the next reserved byte");
_Static_assert(offsetof(BTBHGPUSceneReport, upscale_reserved) == offsetof(BTBHGPUSceneReport, upscale_mode) + 3u,
    "one reserved byte stays");
_Static_assert(sizeof(((BTBHGPUSceneReport *)0)->upscale_reserved) == 1u, "upscale_reserved[1]");
_Static_assert(BTBH_GPU_SCENE_POST_DISTORTION == 8u, "the post flag is bit 3");
_Static_assert(BTBH_GPU_SCENE_MAX_DISTORTION_SOURCES == 4u * BTBH_DISTORTION_SOURCES_PER_DRAW, "four draws a view");
_Static_assert(sizeof(BTBHDistortionRecord) == 64u, "a record is four float4");

/* The report's size as 0.17.0 had it (its message, the cascades' status and the upscale bytes unchanged). */
typedef struct OldReport {
    BTBHGPUResult result;
    uint32_t drawable_width;
    uint32_t drawable_height;
    uint32_t batch_count;
    uint32_t primitive_draw_count;
    uint32_t prepared_geometry_count;
    uint32_t instance_count;
    uint32_t transient_instance_count;
    uint32_t persistent_batch_count;
    double cpu_prepare_milliseconds;
    double cpu_upload_milliseconds;
    double cpu_shadow_encode_milliseconds;
    double cpu_swapchain_acquire_milliseconds;
    double cpu_target_ensure_milliseconds;
    double cpu_geometry_encode_milliseconds;
    double cpu_post_encode_milliseconds;
    BTBHGPUSceneRadianceCascadesStatus radiance_cascades;
    char message[256];
    uint8_t upscale_mode;
    uint8_t upscale_reserved[3];
} OldReport;
_Static_assert(sizeof(OldReport) == sizeof(BTBHGPUSceneReport), "the report keeps its size");
#if UINTPTR_MAX == 0xffffffffffffffffu
/* 0.19.1: prewarm_created_count in what was the tail padding, after the upscale bytes; still 560 bytes. */
_Static_assert(offsetof(BTBHGPUSceneReport, prewarm_created_count) == 556u, "prewarm_created_count at 556");
_Static_assert(sizeof(BTBHGPUSceneReport) == 560u, "the report is 560 bytes on 64-bit");
#endif
#if !defined(BTBH_GPU_HAS_PREWARM_CREATED_COUNT)
#error "BTBH_GPU_HAS_PREWARM_CREATED_COUNT"
#endif

static BTBHGPUSceneDistortionSource ring(float radius, float width, float strength) {
    BTBHGPUSceneDistortionSource source;
    memset(&source, 0, sizeof(source));
    source.radius = radius;
    source.width = width;
    source.strength = strength;
    source.shape = BTBH_GPU_SCENE_DISTORTION_RING;
    return source;
}

static void expect_refused(const BTBHGPUSceneDistortionSource *source, const char *field) {
    char message[256];
    message[0] = '\0';
    const bool accepted = btbh_distortion_source_check(source, 7u, message, sizeof(message));
    if (accepted || strstr(message, "Distortion source 7") == NULL || strstr(message, field) == NULL) {
        fprintf(stderr, "expected a refusal naming %s, got %d '%s'\n", field, accepted ? 1 : 0, message);
    }
    assert(!accepted);
    assert(strstr(message, "Distortion source 7") != NULL);
    assert(strstr(message, field) != NULL);
}

static void check_refusals(void) {
    char message[256];
    BTBHGPUSceneDistortionSource source = ring(2.0f, 1.0f, 10.0f);
    assert(btbh_distortion_source_check(&source, 0u, message, sizeof(message)));
    const float bad[3] = {NAN, INFINITY, -INFINITY};
    for (int which = 0; which < 3; ++which) {
        source = ring(2.0f, 1.0f, 10.0f);
        source.position[1] = bad[which];
        expect_refused(&source, "position[1]");
        source = ring(2.0f, 1.0f, 10.0f);
        source.strength = bad[which];
        expect_refused(&source, "strength");
        source = ring(2.0f, 1.0f, 10.0f);
        source.haze_speed = bad[which];
        expect_refused(&source, "haze_speed");
    }
    source = ring(-1.0f, 1.0f, 10.0f);
    expect_refused(&source, "radius");
    source = ring(2.0f, -0.5f, 10.0f);
    expect_refused(&source, "width");
    source = ring(2.0f, 1.0f, 10.0f);
    source.mode = BTBH_GPU_SCENE_DISTORTION_HAZE;
    source.haze_scale = -1.0f;
    expect_refused(&source, "haze_scale");
    source = ring(2.0f, 1.0f, 10.0f);
    source.chroma = 1.5f;
    expect_refused(&source, "chroma");
    source.chroma = -0.1f;
    expect_refused(&source, "chroma");
    source = ring(2.0f, 1.0f, 10.0f);
    source.shape = 3u;
    expect_refused(&source, "shape");
    source = ring(2.0f, 1.0f, 10.0f);
    source.mode = 2u;
    expect_refused(&source, "mode");
    source = ring(2.0f, 1.0f, 10.0f);
    source.flags = BTBH_GPU_SCENE_DISTORTION_FLAT | 4u;
    expect_refused(&source, "flags has an unknown bit");
    /* (Since 0.32.0: LIFT needs FLAT; with it, taken.) */
    source = ring(2.0f, 1.0f, 10.0f);
    source.flags = BTBH_GPU_SCENE_DISTORTION_LIFT;
    expect_refused(&source, "flags has LIFT without FLAT");
    source.flags = BTBH_GPU_SCENE_DISTORTION_FLAT | BTBH_GPU_SCENE_DISTORTION_LIFT;
    assert(btbh_distortion_source_check(&source, 0u, message, sizeof(message)));
    assert(BTBH_GPU_SCENE_DISTORTION_LIFT == 2u);
    source = ring(2.0f, 1.0f, 10.0f);
    source.reserved = 1u;
    expect_refused(&source, "reserved");
    /* Fields a shape or a mode doesn't use. */
    source = ring(2.0f, 1.0f, 10.0f);
    source.end[2] = 1.0f;
    expect_refused(&source, "end");
    source.shape = BTBH_GPU_SCENE_DISTORTION_DISC;
    source.width = 0.0f;
    expect_refused(&source, "end");
    source = ring(2.0f, 1.0f, 10.0f);
    source.shape = BTBH_GPU_SCENE_DISTORTION_DISC;
    expect_refused(&source, "width");
    source.shape = BTBH_GPU_SCENE_DISTORTION_STRIP;
    expect_refused(&source, "width");
    source = ring(2.0f, 1.0f, 10.0f);
    source.haze_scale = 1.0f;
    expect_refused(&source, "haze_scale");
    source = ring(2.0f, 1.0f, 10.0f);
    source.haze_speed = 1.0f;
    expect_refused(&source, "haze_speed");
    /* Accepted: a strip with ends, a haze disc, a flat ring with chroma 1, zeroed sources. */
    memset(&source, 0, sizeof(source));
    assert(btbh_distortion_source_check(&source, 0u, message, sizeof(message)));
    assert(btbh_distortion_source_skipped(&source));
    source.shape = BTBH_GPU_SCENE_DISTORTION_STRIP;
    source.radius = 0.5f;
    source.end[0] = 3.0f;
    source.strength = -4.0f;
    assert(btbh_distortion_source_check(&source, 0u, message, sizeof(message)));
    memset(&source, 0, sizeof(source));
    source.shape = BTBH_GPU_SCENE_DISTORTION_DISC;
    source.mode = BTBH_GPU_SCENE_DISTORTION_HAZE;
    source.radius = 2.0f;
    source.strength = 2.0f;
    source.haze_scale = 1.5f;
    source.haze_speed = -0.8f;
    assert(btbh_distortion_source_check(&source, 0u, message, sizeof(message)));
    source = ring(2.0f, 1.0f, 10.0f);
    source.flags = BTBH_GPU_SCENE_DISTORTION_FLAT;
    source.chroma = 1.0f;
    assert(btbh_distortion_source_check(&source, 0u, message, sizeof(message)));
    /* A NULL window is refused before anything is read. */
    BTBHGPUSceneReport report;
    memset(&report, 0xA5, sizeof(report));
    assert(btbh_gpu_window_scene_set_distortion(NULL, &source, 1u, 0.0f, &report) == BTBH_GPU_INVALID_ARGUMENT);
    assert(report.result == BTBH_GPU_INVALID_ARGUMENT);
    assert(strstr(report.message, "window") != NULL);
    assert(btbh_gpu_window_scene_set_distortion(NULL, NULL, 0u, 0.0f, NULL) == BTBH_GPU_INVALID_ARGUMENT);
    /* Only result and message are written. */
    assert(report.upscale_mode == 0xA5u && report.drawable_width == 0xA5A5A5A5u);
}

/* The record of a source facing a camera looking down -z (right +x, up +y): local coordinates are world x and y. */
static BTBHDistortionRecord record_of(const BTBHGPUSceneDistortionSource *source, float strength_pixels) {
    BTBHDistortionRecord record;
    memset(&record, 0, sizeof(record));
    const float right[3] = {1.0f, 0.0f, 0.0f};
    const float up[3] = {0.0f, 1.0f, 0.0f};
    btbh_distortion_axes(source, right, up, record.axis_u, record.axis_v, &record.span);
    memcpy(record.origin, source->position, sizeof(record.origin));
    record.radius = source->radius;
    record.strength = strength_pixels;
    record.chroma = source->chroma;
    record.haze_scale = source->haze_scale;
    record.kind = (float)(source->shape + 3u * source->mode);
    return record;
}

/* The displacement's x at (x, 0) for a record whose local frame is the screen's at one pixel a unit (y down). */
static float push_at(const BTBHDistortionRecord *record, float x, float y) {
    const float local[2] = {x, y};
    const float dl_dx[2] = {1.0f, 0.0f};
    const float dl_dy[2] = {0.0f, -1.0f};
    float out[4];
    btbh_distortion_displacement(record, local, dl_dx, dl_dy, out);
    return out[0];
}

static void check_profiles(void) {
    /* A ring of radius 20, width 8, 10 pixels: nothing outside the band, the peak at its middle, outward. */
    BTBHGPUSceneDistortionSource source = ring(20.0f, 8.0f, 10.0f);
    BTBHDistortionRecord record = record_of(&source, 10.0f);
    assert(push_at(&record, 16.01f, 0.0f) > 0.0f);
    assert(push_at(&record, 15.99f, 0.0f) == 0.0f);
    assert(push_at(&record, 16.0f, 0.0f) == 0.0f);
    assert(push_at(&record, 24.0f, 0.0f) == 0.0f);
    assert(push_at(&record, 30.0f, 0.0f) == 0.0f);
    assert(fabsf(push_at(&record, 20.0f, 0.0f) - 10.0f) < 1.0e-4f);
    assert(fabsf(push_at(&record, -20.0f, 0.0f) + 10.0f) < 1.0e-4f);   /* outward on the other side */
    /* C1 at the edges: the slope a hair inside is ~0. */
    assert(fabsf(push_at(&record, 23.999f, 0.0f)) < 1.0e-3f);
    /* A newborn ring (radius under half its width) ramps to nothing at its centre. */
    source = ring(1.0f, 8.0f, 10.0f);
    record = record_of(&source, 10.0f);
    assert(fabsf(push_at(&record, 0.01f, 0.0f)) < 0.05f);
    /* A disc: 0 at the centre and the edge, its peak 1 at u = 0.447, negative pulls in. */
    memset(&source, 0, sizeof(source));
    source.shape = BTBH_GPU_SCENE_DISTORTION_DISC;
    source.radius = 10.0f;
    source.strength = 6.0f;
    record = record_of(&source, 6.0f);
    assert(fabsf(push_at(&record, 0.0f, 0.0f)) == 0.0f);
    assert(push_at(&record, 10.0f, 0.0f) == 0.0f);
    assert(fabsf(push_at(&record, 10.0f / sqrtf(5.0f), 0.0f) - 6.0f) < 1.0e-3f);
    float peak = 0.0f;
    for (int step = 1; step < 1000; ++step) {
        const float value = push_at(&record, (float)step * 0.01f, 0.0f);
        peak = value > peak ? value : peak;
    }
    assert(peak <= 6.0f + 1.0e-3f && peak > 5.99f);
    assert(fabsf(push_at(&record, 9.999f, 0.0f)) < 1.0e-3f);
    record.strength = -6.0f;
    assert(push_at(&record, 4.0f, 0.0f) < 0.0f);
    /* A strip from (0,0) to (30,0), half-width 5: across it, nothing past its caps. */
    memset(&source, 0, sizeof(source));
    source.shape = BTBH_GPU_SCENE_DISTORTION_STRIP;
    source.radius = 5.0f;
    source.end[0] = 30.0f;
    source.strength = 4.0f;
    record = record_of(&source, 4.0f);
    assert(fabsf(record.span - 30.0f) < 1.0e-5f);
    float local[2] = {15.0f, 2.236f};
    const float dl_dx[2] = {1.0f, 0.0f};
    const float dl_dy[2] = {0.0f, -1.0f};
    float out[4];
    btbh_distortion_displacement(&record, local, dl_dx, dl_dy, out);
    assert(fabsf(out[0]) < 1.0e-5f && fabsf(out[1] + 4.0f) < 1.0e-2f);   /* up the screen (+v), y down: -4 */
    local[0] = 36.0f;
    local[1] = 0.0f;
    btbh_distortion_displacement(&record, local, dl_dx, dl_dy, out);
    assert(out[3] == 0.0f);
    local[0] = 32.0f;
    btbh_distortion_displacement(&record, local, dl_dx, dl_dy, out);
    assert(out[0] > 0.0f && fabsf(out[1]) < 1.0e-5f);   /* past the cap, out along the segment */
    /* Chroma: the field's b is chroma times the length. */
    record.chroma = 0.5f;
    local[0] = 10.0f;
    local[1] = -2.0f;
    btbh_distortion_displacement(&record, local, dl_dx, dl_dy, out);
    assert(fabsf(out[2] - 0.5f * out[3]) < 1.0e-6f && out[3] > 0.0f);
}

/* A perspective camera looking down at 45 degrees on the origin from (0, 10, 10). */
static void camera(float view_projection[16], float inverse[16], float right[3], float up[3], uint32_t width,
    uint32_t height) {
    const float eye[3] = {0.0f, 10.0f, 10.0f};
    float forward[3] = {0.0f, -10.0f, -10.0f};
    (void)btbh_distortion_normalize3(forward, 0.0f);
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    float side[3];
    btbh_distortion_cross3(forward, world_up, side);
    (void)btbh_distortion_normalize3(side, 0.0f);
    float camera_up[3];
    btbh_distortion_cross3(side, forward, camera_up);
    const float view[16] = {
        side[0], camera_up[0], -forward[0], 0.0f,
        side[1], camera_up[1], -forward[1], 0.0f,
        side[2], camera_up[2], -forward[2], 0.0f,
        -btbh_distortion_dot3(eye, side), -btbh_distortion_dot3(eye, camera_up), btbh_distortion_dot3(eye, forward), 1.0f,
    };
    const float near_plane = 0.1f;
    const float far_plane = 100.0f;
    const float h = 1.0f / tanf(0.4f);
    const float aspect = (float)width / (float)height;
    const float r = far_plane / (near_plane - far_plane);
    const float projection[16] = {
        h / aspect, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * near_plane, 0.0f,
    };
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += projection[k * 4 + row] * view[column * 4 + k];
            }
            view_projection[column * 4 + row] = sum;
        }
    }
    /* Its inverse: (P V)^-1 = V^-1 P^-1, by Gauss-Jordan on the product. */
    double a[4][8];
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            a[row][column] = view_projection[column * 4 + row];
            a[row][column + 4] = row == column ? 1.0 : 0.0;
        }
    }
    for (int pivot = 0; pivot < 4; ++pivot) {
        int best = pivot;
        for (int row = pivot + 1; row < 4; ++row) {
            if (fabs(a[row][pivot]) > fabs(a[best][pivot])) {
                best = row;
            }
        }
        for (int column = 0; column < 8; ++column) {
            const double swap = a[pivot][column];
            a[pivot][column] = a[best][column];
            a[best][column] = swap;
        }
        const double scale = a[pivot][pivot];
        for (int column = 0; column < 8; ++column) {
            a[pivot][column] /= scale;
        }
        for (int row = 0; row < 4; ++row) {
            if (row != pivot) {
                const double factor = a[row][pivot];
                for (int column = 0; column < 8; ++column) {
                    a[row][column] -= factor * a[pivot][column];
                }
            }
        }
    }
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            inverse[column * 4 + row] = (float)a[row][column + 4];
        }
    }
    memcpy(right, side, sizeof(side));
    memcpy(up, camera_up, sizeof(camera_up));
}

/* The displacement a record writes at a render pixel's position (x, y continuous; the field is half the size). */
static void render_displacement(const BTBHDistortionRecord *record, const float inverse[16], uint32_t field_width,
    uint32_t field_height, float x, float y, float out[2]) {
    float field[4];
    btbh_distortion_field_at(record, inverse, field_width, field_height, 0.5f * x, 0.5f * y, field);
    out[0] = field[0];
    out[1] = field[1];
}

typedef struct FoldCase {
    const char *name;
    uint32_t shape;
    float radius;
    float width;
    float length;
} FoldCase;

/* At the clamped strength, for every colour's scale k (red's 1 + 0.35 chroma, green's 1, blue's 1 - 0.35 chroma), the
   Jacobian of p -> p - k d(p) has a positive determinant at every render pixel of the shape: a 2D check by central
   differences across half a pixel, under a camera looking down at 45 degrees, for each shape facing and flat, pushed and
   pulled, with chroma 0, 0.6 (v2's largest, an orb's) and 1; large flat shapes too (their far side thinner). Past the
   clamp (2.5 times its strength, no chroma) a flat disc's tangential term would fold: the check would find it. */
static void check_fold_clamp(void) {
    const uint32_t width = 480u;
    const uint32_t height = 270u;
    float view_projection[16];
    float inverse[16];
    float right[3];
    float up[3];
    camera(view_projection, inverse, right, up, width, height);
    const uint32_t field_width = width / 2u;
    const uint32_t field_height = height / 2u;
    const FoldCase cases[7] = {
        {"ring", BTBH_GPU_SCENE_DISTORTION_RING, 2.0f, 1.0f, 0.0f},
        {"newborn ring", BTBH_GPU_SCENE_DISTORTION_RING, 0.3f, 1.4f, 0.0f},
        {"large ring", BTBH_GPU_SCENE_DISTORTION_RING, 6.0f, 2.0f, 0.0f},
        {"disc", BTBH_GPU_SCENE_DISTORTION_DISC, 1.5f, 0.0f, 0.0f},
        {"large disc", BTBH_GPU_SCENE_DISTORTION_DISC, 5.0f, 0.0f, 0.0f},
        {"strip", BTBH_GPU_SCENE_DISTORTION_STRIP, 0.8f, 0.0f, 3.0f},
        {"long strip", BTBH_GPU_SCENE_DISTORTION_STRIP, 1.2f, 0.0f, 9.0f},
    };
    const float chromas[3] = {0.0f, 0.6f, 1.0f};
    float lowest = 1.0e30f;
    uint64_t checked = 0u;
    for (uint32_t index = 0u; index < 7u; ++index) {
        for (uint32_t flat = 0u; flat < 2u; ++flat) {
            for (int sign = -1; sign <= 1; sign += 2) {
                for (uint32_t which = 0u; which < 3u; ++which) {
                    BTBHGPUSceneDistortionSource source;
                    memset(&source, 0, sizeof(source));
                    source.shape = cases[index].shape;
                    source.flags = flat != 0u ? BTBH_GPU_SCENE_DISTORTION_FLAT : 0u;
                    source.radius = cases[index].radius;
                    source.width = cases[index].width;
                    if (source.shape == BTBH_GPU_SCENE_DISTORTION_STRIP) {
                        source.position[0] = -0.5f * cases[index].length;
                        source.end[0] = 0.5f * cases[index].length;
                        source.end[2] = 0.3f * cases[index].length;
                    }
                    source.strength = (float)sign * 5000.0f;   /* far past the clamp */
                    source.chroma = chromas[which];
                    BTBHDistortionRecord record;
                    assert(btbh_distortion_pack(&source, view_projection, NULL, right, up, width, height, 0.0,
                        &record));
                    assert(record.strength * (float)sign > 0.0f);
                    /* The shape's pixels: a coarse scan for where it displaces, then every pixel of that box. */
                    int box[4] = {(int)width, (int)height, -1, -1};
                    for (uint32_t y = 0u; y < height; y += 2u) {
                        for (uint32_t x = 0u; x < width; x += 2u) {
                            float d[2];
                            render_displacement(&record, inverse, field_width, field_height, (float)x + 0.5f,
                                (float)y + 0.5f, d);
                            if (d[0] != 0.0f || d[1] != 0.0f) {
                                box[0] = (int)x < box[0] ? (int)x : box[0];
                                box[1] = (int)y < box[1] ? (int)y : box[1];
                                box[2] = (int)x > box[2] ? (int)x : box[2];
                                box[3] = (int)y > box[3] ? (int)y : box[3];
                            }
                        }
                    }
                    assert(box[2] >= box[0]);
                    const float scales[3] = {
                        1.0f + BTBH_DISTORTION_CHROMA_SPLIT * source.chroma, 1.0f,
                        1.0f - BTBH_DISTORTION_CHROMA_SPLIT * source.chroma,
                    };
                    float case_lowest = 1.0e30f;
                    for (int y = box[1] - 3; y <= box[3] + 3; ++y) {
                        for (int x = box[0] - 3; x <= box[2] + 3; ++x) {
                            const float px = (float)x + 0.5f;
                            const float py = (float)y + 0.5f;
                            float left[2];
                            float right_d[2];
                            float above[2];
                            float below[2];
                            render_displacement(&record, inverse, field_width, field_height, px - 0.5f, py, left);
                            render_displacement(&record, inverse, field_width, field_height, px + 0.5f, py, right_d);
                            render_displacement(&record, inverse, field_width, field_height, px, py - 0.5f, above);
                            render_displacement(&record, inverse, field_width, field_height, px, py + 0.5f, below);
                            const float dxx = right_d[0] - left[0];
                            const float dyx = right_d[1] - left[1];
                            const float dxy = below[0] - above[0];
                            const float dyy = below[1] - above[1];
                            for (int channel = 0; channel < 3; ++channel) {
                                const float k = scales[channel];
                                const float det = (1.0f - k * dxx) * (1.0f - k * dyy) - k * k * dxy * dyx;
                                case_lowest = det < case_lowest ? det : case_lowest;
                            }
                            checked += 1u;
                        }
                    }
                    if (case_lowest <= 0.0f) {
                        fprintf(stderr, "fold: %s %s %s chroma %.1f: determinant %.4f at strength %.3f px\n",
                            cases[index].name, flat != 0u ? "flat" : "facing", sign > 0 ? "push" : "pull",
                            (double)source.chroma, (double)case_lowest, (double)record.strength);
                    }
                    assert(case_lowest > 0.0f);
                    lowest = case_lowest < lowest ? case_lowest : lowest;
                }
            }
        }
    }
    /* 2.5 times the clamped strength on a flat disc folds: the check sees it. */
    BTBHGPUSceneDistortionSource disc;
    memset(&disc, 0, sizeof(disc));
    disc.shape = BTBH_GPU_SCENE_DISTORTION_DISC;
    disc.flags = BTBH_GPU_SCENE_DISTORTION_FLAT;
    disc.radius = 1.5f;
    disc.strength = 5000.0f;
    BTBHDistortionRecord record;
    assert(btbh_distortion_pack(&disc, view_projection, NULL, right, up, width, height, 0.0, &record));
    record.strength *= 2.5f;
    float folded = 1.0e30f;
    for (uint32_t y = 0u; y < height; ++y) {
        for (uint32_t x = 0u; x < width; ++x) {
            const float px = (float)x + 0.5f;
            const float py = (float)y + 0.5f;
            float left[2];
            float right_d[2];
            float above[2];
            float below[2];
            render_displacement(&record, inverse, field_width, field_height, px - 0.5f, py, left);
            render_displacement(&record, inverse, field_width, field_height, px + 0.5f, py, right_d);
            render_displacement(&record, inverse, field_width, field_height, px, py - 0.5f, above);
            render_displacement(&record, inverse, field_width, field_height, px, py + 0.5f, below);
            const float det = (1.0f - (right_d[0] - left[0])) * (1.0f - (below[1] - above[1])) -
                (below[0] - above[0]) * (right_d[1] - left[1]);
            folded = det < folded ? det : folded;
        }
    }
    printf("fold clamp: %llu pixel checks, lowest determinant %.3f; 2.5 times the clamp on a flat disc: %.3f\n",
        (unsigned long long)checked, (double)lowest, (double)folded);
    assert(folded < 0.0f);
}

static void check_haze(void) {
    float minimum = 1.0f;
    float maximum = -1.0f;
    for (int y = -40; y < 40; ++y) {
        for (int x = -40; x < 40; ++x) {
            float noise[2];
            btbh_distortion_haze_noise((float)x * 0.37f, (float)y * 0.29f, 3.5f, false, noise);
            for (int axis = 0; axis < 2; ++axis) {
                assert(noise[axis] >= -1.0f && noise[axis] <= 1.0f);
                minimum = fminf(minimum, noise[axis]);
                maximum = fmaxf(maximum, noise[axis]);
            }
            /* The drift wraps at the lattice's period: both octaves repeat (the second drifts three cells a cell). */
            float wrapped[2];
            btbh_distortion_haze_noise((float)x * 0.37f, (float)y * 0.29f, 3.5f + 256.0f, false, wrapped);
            assert(fabsf(wrapped[0] - noise[0]) < 2.0e-3f && fabsf(wrapped[1] - noise[1]) < 2.0e-3f);
            btbh_distortion_haze_noise((float)x * 0.37f, (float)y * 0.29f, 3.5f + 256.0f, true, wrapped);
            float plain[2];
            btbh_distortion_haze_noise((float)x * 0.37f, (float)y * 0.29f, 3.5f, true, plain);
            assert(fabsf(wrapped[0] - plain[0]) < 2.0e-3f && fabsf(wrapped[1] - plain[1]) < 2.0e-3f);
        }
    }
    assert(minimum < -0.4f && maximum > 0.4f);   /* it does vary */
    /* A source's drift: time times speed, wrapped into 0..256. */
    float view_projection[16];
    float inverse[16];
    float right[3];
    float up[3];
    camera(view_projection, inverse, right, up, 640u, 360u);
    BTBHGPUSceneDistortionSource source;
    memset(&source, 0, sizeof(source));
    source.shape = BTBH_GPU_SCENE_DISTORTION_DISC;
    source.mode = BTBH_GPU_SCENE_DISTORTION_HAZE;
    source.radius = 2.0f;
    source.strength = -3.0f;
    source.haze_speed = 0.75f;
    BTBHDistortionRecord record;
    assert(btbh_distortion_pack(&source, view_projection, NULL, right, up, 640u, 360u, 1000.0, &record));
    assert(fabsf(record.haze_drift - (float)fmod(750.0, 256.0)) < 1.0e-4f);
    assert(record.haze_scale == 1.0f);                                  /* 0: one cell a unit */
    assert(fabsf(record.strength - 3.0f * 360.0f / 1080.0f) < 1.0e-5f); /* its size, in render pixels */
    source.haze_speed = -0.75f;
    assert(btbh_distortion_pack(&source, view_projection, NULL, right, up, 640u, 360u, 1000.0, &record));
    assert(record.haze_drift >= 0.0f && record.haze_drift < 256.0f);
    assert(fabsf(record.haze_drift - (float)(256.0 - fmod(750.0, 256.0))) < 1.0e-3f);
}

static void check_skip_and_cull(void) {
    float view_projection[16];
    float inverse[16];
    float right[3];
    float up[3];
    camera(view_projection, inverse, right, up, 640u, 360u);
    BTBHDistortionRecord record;
    BTBHGPUSceneDistortionSource source = ring(2.0f, 1.0f, 10.0f);
    assert(btbh_distortion_pack(&source, view_projection, NULL, right, up, 640u, 360u, 0.0, &record));
    assert(fabsf(record.kind - 0.0f) < 1.0e-6f && record.span == 1.0f);
    source.width = 0.0f;
    assert(!btbh_distortion_pack(&source, view_projection, NULL, right, up, 640u, 360u, 0.0, &record));
    source = ring(0.0f, 1.0f, 10.0f);
    assert(!btbh_distortion_pack(&source, view_projection, NULL, right, up, 640u, 360u, 0.0, &record));
    source = ring(2.0f, 1.0f, 0.0f);
    assert(!btbh_distortion_pack(&source, view_projection, NULL, right, up, 640u, 360u, 0.0, &record));
    /* Off to the side, and behind the camera. */
    source = ring(2.0f, 1.0f, 10.0f);
    source.position[0] = 1.0e5f;
    assert(!btbh_distortion_pack(&source, view_projection, NULL, right, up, 640u, 360u, 0.0, &record));
    source.position[0] = 0.0f;
    source.position[1] = 30.0f;
    source.position[2] = 30.0f;
    assert(!btbh_distortion_pack(&source, view_projection, NULL, right, up, 640u, 360u, 0.0, &record));
    /* A PUSH source whose centre is behind the camera (its ring reaching in front) isn't drawn; a haze one is. */
    source = ring(30.0f, 2.0f, 10.0f);
    source.position[1] = 12.0f;
    source.position[2] = 12.0f;
    assert(!btbh_distortion_pack(&source, view_projection, NULL, right, up, 640u, 360u, 0.0, &record));
    source.mode = BTBH_GPU_SCENE_DISTORTION_HAZE;
    assert(btbh_distortion_pack(&source, view_projection, NULL, right, up, 640u, 360u, 0.0, &record));
    /* A view's half (RFC 0014): the right half, x >= 320 of 640 (clip (1, 0, -320), as btbh_gpu_scene_view_planes
       makes it). A disc to the left of the line is culled, one to the right kept, one across the line kept. */
    {
        float clip_plane[4];
        float uv_plane[4];
        const float clip[3] = {1.0f, 0.0f, -320.0f};
        btbh_gpu_scene_view_planes(clip, 640u, 360u, 640u, 360u, clip_plane, uv_plane);
        BTBHGPUSceneDistortionSource disc;
        memset(&disc, 0, sizeof(disc));
        disc.shape = BTBH_GPU_SCENE_DISTORTION_DISC;
        disc.radius = 0.5f;
        disc.strength = 10.0f;
        disc.position[0] = -1.5f;
        assert(btbh_distortion_pack(&disc, view_projection, NULL, right, up, 640u, 360u, 0.0, &record));
        assert(!btbh_distortion_pack(&disc, view_projection, clip_plane, right, up, 640u, 360u, 0.0, &record));
        disc.position[0] = 1.5f;
        assert(btbh_distortion_pack(&disc, view_projection, clip_plane, right, up, 640u, 360u, 0.0, &record));
        disc.position[0] = -0.3f;
        assert(btbh_distortion_pack(&disc, view_projection, clip_plane, right, up, 640u, 360u, 0.0, &record));
    }
    /* Just outside the left edge, but its band reaches in. */
    source = ring(4.0f, 2.0f, 10.0f);
    source.position[0] = -12.0f;
    assert(btbh_distortion_pack(&source, view_projection, NULL, right, up, 640u, 360u, 0.0, &record));
    float centre[3];
    float bound = 0.0f;
    btbh_distortion_bounds(&source, centre, &bound);
    assert(bound == 5.0f);
    memset(&source, 0, sizeof(source));
    source.shape = BTBH_GPU_SCENE_DISTORTION_STRIP;
    source.radius = 1.0f;
    source.position[0] = -3.0f;
    source.end[0] = 5.0f;
    btbh_distortion_bounds(&source, centre, &bound);
    assert(centre[0] == 1.0f && bound == 5.0f);
    /* A flat shape's axes lie in x-z, v up the screen (away from this camera: -z). */
    source = ring(2.0f, 1.0f, 10.0f);
    source.flags = BTBH_GPU_SCENE_DISTORTION_FLAT;
    float axis_u[3];
    float axis_v[3];
    float span = 0.0f;
    btbh_distortion_axes(&source, right, up, axis_u, axis_v, &span);
    assert(axis_u[1] == 0.0f && axis_v[1] == 0.0f);
    assert(fabsf(axis_u[0] - 1.0f) < 1.0e-6f && axis_v[2] < -0.999f);
}

static void check_view_rules(void) {
    const float none[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    assert(btbh_distortion_view_fade(none, 0.5f, 0.5f, 1.0f / 320.0f, 1.0f / 180.0f) == 1.0f);
    float uv[2] = {0.1f, 0.2f};
    btbh_distortion_view_clamp(none, 1.0f / 320.0f, 1.0f / 180.0f, uv);
    assert(uv[0] == 0.1f && uv[1] == 0.2f);
    /* A vertical line at x = 160 of 320 (the view's half: x >= 160), in UV units: 320 u - 160 >= 0. */
    const float plane[4] = {0.0f, 320.0f, 0.0f, -160.0f};
    const float inverse_width = 1.0f / 320.0f;
    const float inverse_height = 1.0f / 180.0f;
    assert(btbh_distortion_view_fade(plane, (160.0f + 2.5f) / 320.0f, 0.5f, inverse_width, inverse_height) == 0.0f);
    assert(btbh_distortion_view_fade(plane, (160.0f + 8.0f) / 320.0f, 0.5f, inverse_width, inverse_height) == 1.0f);
    const float middle = btbh_distortion_view_fade(plane, (160.0f + 5.25f) / 320.0f, 0.5f, inverse_width,
        inverse_height);
    assert(fabsf(middle - 0.5f) < 1.0e-4f);
    uv[0] = 150.0f / 320.0f;
    uv[1] = 0.5f;
    btbh_distortion_view_clamp(plane, inverse_width, inverse_height, uv);
    assert(fabsf(uv[0] * 320.0f - 161.5f) < 1.0e-3f && uv[1] == 0.5f);
    uv[0] = 170.0f / 320.0f;
    btbh_distortion_view_clamp(plane, inverse_width, inverse_height, uv);
    assert(fabsf(uv[0] * 320.0f - 170.0f) < 1.0e-4f);
}

/* (RFC 0018 phase 2, since 0.32.0) Heightfields on a lattice of 0.25 units over x -12..12, z -12..12, each in its own
   buffer (a BTBHDistortionLift borrows its heights). */
#define LIFT_COLUMNS 97u
#define LIFT_ROWS 97u
#define LIFT_STEP 0.25f
#define LIFT_ORIGIN (-12.0f)

static float heights_flat[LIFT_COLUMNS * LIFT_ROWS];
static float heights_falling[LIFT_COLUMNS * LIFT_ROWS];
static float heights_hill[LIFT_COLUMNS * LIFT_ROWS];

static BTBHDistortionLift lift_over(float (*height)(float x, float z), float *heights, float offset) {
    float low = INFINITY;
    float high = -INFINITY;
    for (uint32_t j = 0u; j < LIFT_ROWS; ++j) {
        for (uint32_t i = 0u; i < LIFT_COLUMNS; ++i) {
            const float value = height(LIFT_ORIGIN + LIFT_STEP * (float)i, LIFT_ORIGIN + LIFT_STEP * (float)j);
            heights[(size_t)j * LIFT_COLUMNS + i] = value;
            low = fminf(low, value);
            high = fmaxf(high, value);
        }
    }
    BTBHGPUSceneHeightLift lift;
    memset(&lift, 0, sizeof(lift));
    lift.world_to_uv[0] = 1.0f / ((float)LIFT_COLUMNS * LIFT_STEP);
    lift.world_to_uv[1] = 1.0f / ((float)LIFT_ROWS * LIFT_STEP);
    lift.world_to_uv[2] = 0.5f / (float)LIFT_COLUMNS - LIFT_ORIGIN / ((float)LIFT_COLUMNS * LIFT_STEP);
    lift.world_to_uv[3] = 0.5f / (float)LIFT_ROWS - LIFT_ORIGIN / ((float)LIFT_ROWS * LIFT_STEP);
    lift.height_offset = offset;   /* (height_scale 0: taken as 1) */
    BTBHDistortionLift out;
    btbh_distortion_lift_of(&lift, heights, LIFT_COLUMNS, LIFT_ROWS, btbh_distortion_lift_half(low),
        btbh_distortion_lift_half(high), &out);
    return out;
}

static float flat_height(float x, float z) {
    (void)x;
    (void)z;
    return 0.0f;
}

/* Higher near the camera (+z), lower away from it: the ground falls away 0.3 a unit, so it lies thinner on screen. */
static float falling_height(float x, float z) {
    (void)x;
    return 0.3f * z;
}

/* Level but for a cone 2 units high and 2 across its foot's radius at (6, 6). */
static float hill_height(float x, float z) {
    const float d = sqrtf((x - 6.0f) * (x - 6.0f) + (z - 6.0f) * (z - 6.0f));
    return d < 2.0f ? 2.0f * (1.0f - d / 2.0f) : 0.0f;
}

/* A record drawn on the grid seen from a lattice of half render pixels over a box of render pixels: the local
   coordinates at render (x0 + 0.5 a, y0 + 0.5 b) for a < columns, b < rows (btbh_distortion_lift_local_at at half
   those field coordinates; NAN where the ray misses). */
typedef struct LiftLattice {
    float x0;
    float y0;
    int columns;
    int rows;
    float *local;
} LiftLattice;

/* The displacement at lattice point (a, b), as btbh_distortion_lift_field_at reads it at render coordinates (the
   derivatives across one field pixel, two render pixels: two lattice points each way), with `strength`. */
static void lattice_displacement(const LiftLattice *lattice, const BTBHDistortionRecord *record, float strength, int a,
    int b, float out[2]) {
    out[0] = 0.0f;
    out[1] = 0.0f;
    if (a < 2 || b < 2 || a + 2 >= lattice->columns || b + 2 >= lattice->rows) {
        return;
    }
    const float *centre = &lattice->local[((size_t)b * (size_t)lattice->columns + (size_t)a) * 2u];
    const float *left = &lattice->local[((size_t)b * (size_t)lattice->columns + (size_t)(a - 2)) * 2u];
    const float *right = &lattice->local[((size_t)b * (size_t)lattice->columns + (size_t)(a + 2)) * 2u];
    const float *above = &lattice->local[((size_t)(b - 2) * (size_t)lattice->columns + (size_t)a) * 2u];
    const float *below = &lattice->local[((size_t)(b + 2) * (size_t)lattice->columns + (size_t)a) * 2u];
    if (isnan(centre[0]) || isnan(left[0]) || isnan(right[0]) || isnan(above[0]) || isnan(below[0])) {
        return;
    }
    BTBHDistortionRecord scaled = *record;
    scaled.strength = strength;
    const float dl_dx[2] = {right[0] - left[0], right[1] - left[1]};
    const float dl_dy[2] = {below[0] - above[0], below[1] - above[1]};
    float d[4];
    btbh_distortion_displacement(&scaled, centre, dl_dx, dl_dy, d);
    out[0] = d[0];
    out[1] = d[1];
}

/* The lattice over the render pixels where a record drawn on the grid displaces (found by a scan every 4 pixels),
   three pixels to spare. */
static LiftLattice lift_lattice(const BTBHDistortionRecord *record, const BTBHDistortionLift *lift,
    const BTBHDistortionSurvey *survey, const float inverse[16], uint32_t width, uint32_t height) {
    const uint32_t field_width = width / 2u;
    const uint32_t field_height = height / 2u;
    int box[4] = {(int)width, (int)height, -1, -1};
    for (uint32_t y = 0u; y < height; y += 4u) {
        for (uint32_t x = 0u; x < width; x += 4u) {
            float d[4];
            btbh_distortion_lift_field_at(record, lift, survey, inverse, field_width, field_height,
                0.5f * ((float)x + 0.5f), 0.5f * ((float)y + 0.5f), d);
            if (d[0] != 0.0f || d[1] != 0.0f) {
                box[0] = (int)x < box[0] ? (int)x : box[0];
                box[1] = (int)y < box[1] ? (int)y : box[1];
                box[2] = (int)x > box[2] ? (int)x : box[2];
                box[3] = (int)y > box[3] ? (int)y : box[3];
            }
        }
    }
    LiftLattice lattice;
    if (box[2] < box[0]) {
        /* (Nothing displaces: an empty lattice, which nothing folds.) */
        memset(&lattice, 0, sizeof(lattice));
        return lattice;
    }
    /* Pixels box[0] - 6 .. box[2] + 6 (their centres), each with the points 1.5 render pixels each way. */
    lattice.x0 = (float)box[0] - 6.0f + 0.5f - 1.5f;
    lattice.y0 = (float)box[1] - 6.0f + 0.5f - 1.5f;
    lattice.columns = 2 * (box[2] - box[0] + 12) + 7;
    lattice.rows = 2 * (box[3] - box[1] + 12) + 7;
    lattice.local = malloc((size_t)lattice.columns * (size_t)lattice.rows * 2u * sizeof(float));
    assert(lattice.local != NULL);
    for (int b = 0; b < lattice.rows; ++b) {
        for (int a = 0; a < lattice.columns; ++a) {
            float *local = &lattice.local[((size_t)b * (size_t)lattice.columns + (size_t)a) * 2u];
            if (!btbh_distortion_lift_local_at(record, lift, survey, inverse, field_width, field_height,
                    0.5f * (lattice.x0 + 0.5f * (float)a), 0.5f * (lattice.y0 + 0.5f * (float)b), local)) {
                local[0] = NAN;
                local[1] = NAN;
            }
        }
    }
    return lattice;
}

/* The smallest Jacobian determinant of p -> p - k d(p) over the lattice's pixels at `strength` (each colour's k):
   central differences across half a pixel (one lattice point each way). */
static float lattice_fold(const LiftLattice *lattice, const BTBHDistortionRecord *record, float strength,
    float chroma) {
    const float scales[3] = {
        1.0f + BTBH_DISTORTION_CHROMA_SPLIT * chroma, 1.0f, 1.0f - BTBH_DISTORTION_CHROMA_SPLIT * chroma,
    };
    float lowest = 1.0f;   /* (no pixel displaced: the identity's) */
    /* (Pixel centres: lattice points 3, 5, 7, ... from either end.) */
    for (int b = 3; b + 3 < lattice->rows; b += 2) {
        for (int a = 3; a + 3 < lattice->columns; a += 2) {
            float left[2];
            float right[2];
            float above[2];
            float below[2];
            lattice_displacement(lattice, record, strength, a - 1, b, left);
            lattice_displacement(lattice, record, strength, a + 1, b, right);
            lattice_displacement(lattice, record, strength, a, b - 1, above);
            lattice_displacement(lattice, record, strength, a, b + 1, below);
            const float dxx = right[0] - left[0];
            const float dyx = right[1] - left[1];
            const float dxy = below[0] - above[0];
            const float dyy = below[1] - above[1];
            for (int channel = 0; channel < 3; ++channel) {
                const float k = scales[channel];
                const float det = (1.0f - k * dxx) * (1.0f - k * dyy) - k * k * dxy * dyx;
                lowest = det < lowest ? det : lowest;
            }
        }
    }
    return lowest;
}

/* (RFC 0018 phase 2, since 0.32.0) Sources on the height lift on the CPU:
   - the survey: NONE without the flag or without a lift; LEVEL on level samples (the lift there, its offset
     included; placing the source raises it, a strip's end too, and a lift of 0 leaves it to the bit); UNEVEN on a
     slope, its lowest and highest lift those of the samples a bilinear read takes under the footprint (and one to
     spare); a hill a sample past the footprint counted, one farther off not; past the survey's limit UNEVEN between
     the heightfield's lowest and highest;
   - the lifted bounds: a ring sunk 40 units under the view is culled on its plane and drawn lifted 40 up into it; a
     ring in view on its plane, lifted 40 up out of it, culled;
   - the lifted fold clamp on ground falling away from a camera looking down at 45 degrees (so thinner on screen):
     every colour's Jacobian stays positive at every pixel (each shape, chroma 0 and 0.6, far past the clamp), where the
     plane's clamp (the same source unlifted: stronger) folds. */
static void check_lift(void) {
    float view_projection[16];
    float inverse[16];
    float right[3];
    float up[3];
    const uint32_t width = 320u;
    const uint32_t height = 180u;
    camera(view_projection, inverse, right, up, width, height);
    /* The survey. */
    BTBHGPUSceneDistortionSource source = ring(2.0f, 1.0f, 10.0f);
    source.flags = BTBH_GPU_SCENE_DISTORTION_FLAT | BTBH_GPU_SCENE_DISTORTION_LIFT;
    source.position[1] = 0.15f;
    BTBHDistortionSurvey survey;
    btbh_distortion_lift_survey(&source, NULL, &survey);
    assert(survey.form == BTBH_DISTORTION_LIFT_NONE);
    BTBHDistortionLift flat = lift_over(flat_height, heights_flat, 0.0f);
    BTBHGPUSceneDistortionSource unflagged = source;
    unflagged.flags = BTBH_GPU_SCENE_DISTORTION_FLAT;
    btbh_distortion_lift_survey(&unflagged, &flat, &survey);
    assert(survey.form == BTBH_DISTORTION_LIFT_NONE);
    btbh_distortion_lift_survey(&source, &flat, &survey);
    assert(survey.form == BTBH_DISTORTION_LIFT_LEVEL && survey.level == 0.0f);
    BTBHGPUSceneDistortionSource placed = source;
    btbh_distortion_lift_place(&placed, &survey);
    assert(memcmp(&placed, &source, sizeof(placed)) == 0);
    flat = lift_over(flat_height, heights_flat, 0.75f);
    btbh_distortion_lift_survey(&source, &flat, &survey);
    assert(survey.form == BTBH_DISTORTION_LIFT_LEVEL && survey.level == 0.75f);
    BTBHGPUSceneDistortionSource strip;
    memset(&strip, 0, sizeof(strip));
    strip.shape = BTBH_GPU_SCENE_DISTORTION_STRIP;
    strip.flags = BTBH_GPU_SCENE_DISTORTION_FLAT | BTBH_GPU_SCENE_DISTORTION_LIFT;
    strip.radius = 0.5f;
    strip.strength = 8.0f;
    strip.position[1] = 0.1f;
    strip.end[0] = 3.0f;
    strip.end[1] = 0.4f;
    btbh_distortion_lift_survey(&strip, &flat, &survey);
    assert(survey.form == BTBH_DISTORTION_LIFT_LEVEL);
    btbh_distortion_lift_place(&strip, &survey);
    assert(strip.position[1] == 0.1f + 0.75f && strip.end[1] == 0.4f + 0.75f);
    /* A slope: this ring's footprint is x and z within 2.5 of the origin; the samples read there (a sample and the next
       each way, one to spare) reach z -3.0 (or -2.75) and 3.0 (or 3.25). */
    BTBHDistortionLift falling = lift_over(falling_height, heights_falling, 0.0f);
    btbh_distortion_lift_survey(&source, &falling, &survey);
    assert(survey.form == BTBH_DISTORTION_LIFT_UNEVEN);
    assert(survey.low <= 0.3f * -2.5f && survey.low >= 0.3f * -3.25f);
    assert(survey.high >= 0.3f * 2.5f && survey.high <= 0.3f * 3.5f);
    /* A hill whose foot (x 4 at z 6: its first raised sample at 4.25) lies 0.2 past the footprint counts; 1.2 past,
       not. */
    BTBHDistortionLift hill = lift_over(hill_height, heights_hill, 0.0f);
    BTBHGPUSceneDistortionSource near_hill = source;
    near_hill.position[0] = 4.0f - 0.2f - 2.5f;
    near_hill.position[2] = 6.0f;
    btbh_distortion_lift_survey(&near_hill, &hill, &survey);
    assert(survey.form == BTBH_DISTORTION_LIFT_UNEVEN && survey.high > 0.2f);
    near_hill.position[0] -= 1.0f;
    btbh_distortion_lift_survey(&near_hill, &hill, &survey);
    assert(survey.form == BTBH_DISTORTION_LIFT_LEVEL && survey.level == 0.0f);
    /* Past the survey's limit (a ring 20 units across: 81 samples each way): UNEVEN, the heightfield's lowest and
       highest (here both 0, raised 0.75). */
    BTBHGPUSceneDistortionSource huge = source;
    huge.radius = 9.0f;
    huge.width = 2.0f;
    btbh_distortion_lift_survey(&huge, &flat, &survey);
    assert(survey.form == BTBH_DISTORTION_LIFT_UNEVEN && survey.low == 0.75f && survey.high == 0.75f);
    /* The lifted bounds: sunk 40 units under the view (culled on its plane), lifted 40 back up into it (drawn). */
    BTBHDistortionRecord record;
    BTBHDistortionLift raised = lift_over(falling_height, heights_falling, 40.0f);
    BTBHGPUSceneDistortionSource sunk = source;
    sunk.position[1] = 0.15f - 40.0f;
    BTBHGPUSceneDistortionSource sunk_plane = sunk;
    sunk_plane.flags = BTBH_GPU_SCENE_DISTORTION_FLAT;
    assert(!btbh_distortion_pack(&sunk_plane, view_projection, NULL, right, up, width, height, 0.0, &record));
    btbh_distortion_lift_survey(&sunk, &raised, &survey);
    assert(survey.form == BTBH_DISTORTION_LIFT_UNEVEN);
    assert(btbh_distortion_pack_lifted(&sunk, &raised, &survey, view_projection, NULL, right, up, width, height, 0.0,
        &record));
    /* (Negative control: with the bounds not lifted, a survey of 0 to 0, it is culled: the lifted bounds drew it.) */
    BTBHDistortionSurvey unlifted = survey;
    unlifted.low = 0.0f;
    unlifted.high = 0.0f;
    assert(!btbh_distortion_pack_lifted(&sunk, &raised, &unlifted, view_projection, NULL, right, up, width, height,
        0.0, &record));
    /* In view on its plane, lifted 40 up out of it: culled. A HAZE ring, which has no clamp (so no test of its centre
       behind the camera): only its bounds can cull it. Negative control: with the bounds not lifted it is drawn. */
    BTBHGPUSceneDistortionSource haze = source;
    haze.mode = BTBH_GPU_SCENE_DISTORTION_HAZE;
    BTBHGPUSceneDistortionSource haze_plane = haze;
    haze_plane.flags = BTBH_GPU_SCENE_DISTORTION_FLAT;
    btbh_distortion_lift_survey(&haze, &raised, &survey);
    assert(survey.form == BTBH_DISTORTION_LIFT_UNEVEN);
    assert(btbh_distortion_pack(&haze_plane, view_projection, NULL, right, up, width, height, 0.0, &record));
    assert(!btbh_distortion_pack_lifted(&haze, &raised, &survey, view_projection, NULL, right, up, width, height,
        0.0, &record));
    unlifted = survey;
    unlifted.low = 0.0f;
    unlifted.high = 0.0f;
    assert(btbh_distortion_pack_lifted(&haze, &raised, &unlifted, view_projection, NULL, right, up, width, height,
        0.0, &record));
    /* The fold clamp on ground falling away: each shape, chroma 0 and 0.6, far past the clamp. */
    float lowest = 1.0e30f;
    float plane_highest = -1.0e30f;
    const uint32_t shapes[3] = {
        BTBH_GPU_SCENE_DISTORTION_RING, BTBH_GPU_SCENE_DISTORTION_DISC, BTBH_GPU_SCENE_DISTORTION_STRIP,
    };
    const float chromas[2] = {0.0f, 0.6f};
    for (uint32_t shape = 0u; shape < 3u; ++shape) {
        for (uint32_t which = 0u; which < 2u; ++which) {
            BTBHGPUSceneDistortionSource steep;
            memset(&steep, 0, sizeof(steep));
            steep.shape = shapes[shape];
            steep.flags = BTBH_GPU_SCENE_DISTORTION_FLAT | BTBH_GPU_SCENE_DISTORTION_LIFT;
            steep.position[1] = 0.1f;
            steep.radius = shapes[shape] == BTBH_GPU_SCENE_DISTORTION_STRIP ? 0.8f : 1.8f;
            steep.width = shapes[shape] == BTBH_GPU_SCENE_DISTORTION_RING ? 1.2f : 0.0f;
            if (shapes[shape] == BTBH_GPU_SCENE_DISTORTION_STRIP) {
                steep.position[0] = -1.5f;
                steep.end[0] = 1.5f;
                steep.end[1] = 0.1f;
                steep.end[2] = -1.0f;
            }
            steep.strength = 5000.0f;
            steep.chroma = chromas[which];
            btbh_distortion_lift_survey(&steep, &falling, &survey);
            assert(survey.form == BTBH_DISTORTION_LIFT_UNEVEN);
            assert(btbh_distortion_pack_lifted(&steep, &falling, &survey, view_projection, NULL, right, up, width,
                height, 0.0, &record));
            /* The plane's clamp (the same source unlifted, at its own height): stronger here. */
            BTBHGPUSceneDistortionSource plane = steep;
            plane.flags = BTBH_GPU_SCENE_DISTORTION_FLAT;
            BTBHDistortionRecord plane_record;
            assert(btbh_distortion_pack(&plane, view_projection, NULL, right, up, width, height, 0.0, &plane_record));
            assert(plane_record.strength > record.strength);
            LiftLattice lattice = lift_lattice(&record, &falling, &survey, inverse, width, height);
            const float det = lattice_fold(&lattice, &record, record.strength, steep.chroma);
            const float plane_det = lattice_fold(&lattice, &record, plane_record.strength, steep.chroma);
            free(lattice.local);
            if (det <= 0.0f || plane_det >= 0.0f) {
                fprintf(stderr, "lifted fold: shape %u chroma %.1f: determinant %.4f at %.3f px, %.4f at the plane's "
                    "%.3f px\n", shapes[shape], (double)steep.chroma, (double)det, (double)record.strength,
                    (double)plane_det, (double)plane_record.strength);
            }
            assert(det > 0.0f);
            assert(plane_det < 0.0f);
            lowest = det < lowest ? det : lowest;
            plane_highest = plane_det > plane_highest ? plane_det : plane_highest;
        }
    }
    printf("lift: surveys (none, level, uneven, a hill's foot, past the limit), the lifted bounds; the fold clamp on "
           "ground falling away: lowest determinant %.3f, with the plane's clamp at most %.3f\n", (double)lowest,
        (double)plane_highest);
}

/* ---- (0.32.0, the review) ---- */

static float heights_review[LIFT_COLUMNS * LIFT_ROWS];
static float heights_mirror[LIFT_COLUMNS * LIFT_ROWS];
static float review_angle;
static float review_width;

/* The review's smooth ridge: 0.8 high, a Gaussian across of sigma review_width (0.3: 1.6 steep), running out from the
   origin along review_angle (radians, from +x toward +z), rising over its first unit from 1 unit out. */
static float review_ridge(float x, float z) {
    const float along = x * cosf(review_angle) + z * sinf(review_angle);
    const float across = -x * sinf(review_angle) + z * cosf(review_angle);
    const float fade = along < 1.0f ? 0.0f : (along < 2.0f ? along - 1.0f : 1.0f);
    return fade * 0.8f * expf(-0.5f * across * across / (review_width * review_width));
}

/* The review's tent: 0.6 high and review_width either side of its crest (0.25: a wall 0.5 wide, 2.4 steep; 0.5: a bank
   1 wide, 1.2 steep), along review_angle from 1 unit out. */
static float review_tent(float x, float z) {
    const float along = x * cosf(review_angle) + z * sinf(review_angle);
    const float across = -x * sinf(review_angle) + z * cosf(review_angle);
    const float t = fabsf(across) / review_width;
    return along < 1.0f || t >= 1.0f ? 0.0f : 0.6f * (1.0f - t);
}

/* A plane rising 0.3 along x and 0.1 along z. */
static float tilt_height(float x, float z) {
    return 0.3f * x + 0.1f * z;
}

/* A lift over a filled buffer with its own mapping, scale and offset (its lowest and highest samples found). */
static BTBHDistortionLift lift_with(const float *heights, const float world_to_uv[4], float scale, float offset) {
    float low = INFINITY;
    float high = -INFINITY;
    for (size_t index = 0u; index < (size_t)LIFT_COLUMNS * LIFT_ROWS; ++index) {
        low = fminf(low, heights[index]);
        high = fmaxf(high, heights[index]);
    }
    BTBHGPUSceneHeightLift lift;
    memset(&lift, 0, sizeof(lift));
    memcpy(lift.world_to_uv, world_to_uv, sizeof(lift.world_to_uv));
    lift.height_scale = scale;
    lift.height_offset = offset;
    BTBHDistortionLift out;
    btbh_distortion_lift_of(&lift, heights, LIFT_COLUMNS, LIFT_ROWS, btbh_distortion_lift_half(low),
        btbh_distortion_lift_half(high), &out);
    return out;
}

/* A perspective camera at `eye` looking at `target` (0.8 radians high), as camera() makes it. */
static void camera_from(const float eye[3], const float target[3], float view_projection[16], float inverse[16],
    float right[3], float up[3], uint32_t width, uint32_t height) {
    float forward[3] = {target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]};
    (void)btbh_distortion_normalize3(forward, 0.0f);
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    float side[3];
    btbh_distortion_cross3(forward, world_up, side);
    (void)btbh_distortion_normalize3(side, 0.0f);
    float camera_up[3];
    btbh_distortion_cross3(side, forward, camera_up);
    const float view[16] = {
        side[0], camera_up[0], -forward[0], 0.0f,
        side[1], camera_up[1], -forward[1], 0.0f,
        side[2], camera_up[2], -forward[2], 0.0f,
        -btbh_distortion_dot3(eye, side), -btbh_distortion_dot3(eye, camera_up), btbh_distortion_dot3(eye, forward),
        1.0f,
    };
    const float near_plane = 0.1f;
    const float far_plane = 100.0f;
    const float h = 1.0f / tanf(0.4f);
    const float aspect = (float)width / (float)height;
    const float r = far_plane / (near_plane - far_plane);
    const float projection[16] = {
        h / aspect, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * near_plane, 0.0f,
    };
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += projection[k * 4 + row] * view[column * 4 + k];
            }
            view_projection[column * 4 + row] = sum;
        }
    }
    double a[4][8];
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            a[row][column] = view_projection[column * 4 + row];
            a[row][column + 4] = row == column ? 1.0 : 0.0;
        }
    }
    for (int pivot = 0; pivot < 4; ++pivot) {
        int best = pivot;
        for (int row = pivot + 1; row < 4; ++row) {
            if (fabs(a[row][pivot]) > fabs(a[best][pivot])) {
                best = row;
            }
        }
        for (int column = 0; column < 8; ++column) {
            const double swap = a[pivot][column];
            a[pivot][column] = a[best][column];
            a[best][column] = swap;
        }
        const double scale = a[pivot][pivot];
        for (int column = 0; column < 8; ++column) {
            a[pivot][column] /= scale;
        }
        for (int row = 0; row < 4; ++row) {
            if (row != pivot) {
                const double factor = a[row][pivot];
                for (int column = 0; column < 8; ++column) {
                    a[row][column] -= factor * a[pivot][column];
                }
            }
        }
    }
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            inverse[column * 4 + row] = (float)a[row][column + 4];
        }
    }
    memcpy(right, side, sizeof(side));
    memcpy(up, camera_up, sizeof(camera_up));
}

/* The first commit's clamp (a negative control): the steep points alone (btbh_distortion_lift_clamp_points), the slope
   by central differences. The strength a PUSH source (strength above 0) would have had. */
static float old_clamp_strength(const BTBHGPUSceneDistortionSource *source, const BTBHDistortionLift *lift,
    const BTBHDistortionRecord *record, const float view_projection[16], uint32_t width, uint32_t height) {
    float points[BTBH_DISTORTION_LIFT_CLAMP_POINTS][2];
    const uint32_t count = btbh_distortion_lift_clamp_points(source, record->span, points);
    float thinnest = INFINITY;
    float tangential = INFINITY;
    for (uint32_t index = 0u; index < count; ++index) {
        const float u = points[index][0];
        const float v = points[index][1];
        const float point[3] = {
            source->position[0] + record->axis_u[0] * u + record->axis_v[0] * v,
            source->position[1] + record->axis_u[1] * u + record->axis_v[1] * v,
            source->position[2] + record->axis_u[2] * u + record->axis_v[2] * v,
        };
        float a = 0.0f;
        float b = 0.0f;
        if (btbh_distortion_lift_scales(view_projection, lift, point, record->axis_u, record->axis_v, width, height, &a,
                &b)) {
            thinnest = fminf(thinnest, b);
            tangential = fminf(tangential, b * b / a);
        }
    }
    assert(thinnest < INFINITY);
    float rise = 0.0f;
    float fall = 0.0f;
    float ratio = 0.0f;
    btbh_distortion_profile_slopes(source, &rise, &fall, &ratio);
    const float k = 1.0f + BTBH_DISTORTION_CHROMA_SPLIT * source->chroma;
    const float limit = BTBH_DISTORTION_FOLD_MARGIN * fminf(thinnest / (k * rise), tangential / (k * ratio));
    return fminf(source->strength * (float)height / BTBH_DISTORTION_REFERENCE_LINES, limit);
}

/* The lowest Jacobian of a record drawn on the grid at its own strength and at `other`, every render pixel where it
   displaces (the lattice found at the larger of the two, so that a strength of 0 still has its place). */
static void lifted_folds(const BTBHDistortionRecord *record, float other, const BTBHDistortionLift *lift,
    const BTBHDistortionSurvey *survey, const float inverse[16], uint32_t width, uint32_t height, float chroma,
    float *own, float *at_other) {
    BTBHDistortionRecord probe = *record;
    probe.strength = fmaxf(fabsf(record->strength), fabsf(other));
    LiftLattice lattice = lift_lattice(&probe, lift, survey, inverse, width, height);
    *own = lattice_fold(&lattice, record, record->strength, chroma);
    *at_other = lattice_fold(&lattice, record, other, chroma);
    free(lattice.local);
}

/* The review of the lifted clamp (0.32.0):
   - narrow steep ground the first clamp's 32 points missed (the review's smooth ridge, sigma 0.3, 1.6 steep, between
     their directions; its wall 0.5 wide, 2.4 steep, and bank 1 wide, on and between them; a ring of radius 4 and width
     1 far past the clamp under the 45 degree camera): every pixel's Jacobian positive with the clamp (the heightfield's
     cells and the grid's triangles), negative with the first clamp;
   - the same ring on level ground packed by both paths (LEVEL, and forced UNEVEN) gets the same strength to the bit
     (four sizes past the clamp, at 1080 lines);
   - a negative height_scale (the heights negated, the scale -1: the same surface) surveys and packs to the bit; a
     negative world_to_uv scale (the field mirrored along x, the same surface) reads the lift within 1e-4 and packs
     within 1 %;
   - a ring half off the heightfield: its edge carries on (the lift past it the edge's, to the bit), the survey and the
     clamp take it, and no pixel folds far past the clamp;
   - a camera yawed 35 degrees (the quad turned against the footprint's box): no pixel folds far past the clamp. */
static void check_lift_review(void) {
    const uint32_t width = 320u;
    const uint32_t height = 180u;
    float view_projection[16];
    float inverse[16];
    float right[3];
    float up[3];
    camera(view_projection, inverse, right, up, width, height);
    const float degrees = 3.14159265f / 180.0f;
    /* (least: the strength the clamp must leave, half of what it gave when these were written, where the ground under
       the band never turns edge-on to the camera; 0 where it does, or nearly: the ridge across the view, the wall at
       -78.75 degrees.) */
    const struct {
        const char *name;
        float (*ground)(float x, float z);
        float width;
        float angle;
        float least;
    } grounds[7] = {
        {"ridge sigma 0.3", review_ridge, 0.3f, -78.75f, 0.39f}, {"ridge sigma 0.3", review_ridge, 0.3f, -56.25f, 0.0f},
        {"ridge sigma 0.3", review_ridge, 0.3f, 11.25f, 0.0f}, {"wall 0.5 wide", review_tent, 0.25f, -78.75f, 0.0f},
        {"wall 0.5 wide", review_tent, 0.25f, -90.0f, 0.42f}, {"bank 1 wide", review_tent, 0.5f, -78.75f, 0.43f},
        {"bank 1 wide", review_tent, 0.5f, -90.0f, 0.65f},
    };
    for (uint32_t index = 0u; index < 7u; ++index) {
        review_width = grounds[index].width;
        review_angle = grounds[index].angle * degrees;
        BTBHDistortionLift lift = lift_over(grounds[index].ground, heights_review, 0.0f);
        BTBHGPUSceneDistortionSource source = ring(4.0f, 1.0f, 5000.0f);
        source.flags = BTBH_GPU_SCENE_DISTORTION_FLAT | BTBH_GPU_SCENE_DISTORTION_LIFT;
        source.position[1] = 0.1f;
        BTBHDistortionSurvey survey;
        btbh_distortion_lift_survey(&source, &lift, &survey);
        assert(survey.form == BTBH_DISTORTION_LIFT_UNEVEN);
        BTBHDistortionRecord record;
        assert(btbh_distortion_pack_lifted(&source, &lift, &survey, view_projection, NULL, right, up, width, height,
            0.0, &record));
        const float old = old_clamp_strength(&source, &lift, &record, view_projection, width, height);
        float own = 0.0f;
        float at_old = 0.0f;
        lifted_folds(&record, old, &lift, &survey, inverse, width, height, 0.0f, &own, &at_old);
        printf("lift review: %s at %.2f degrees: the clamp %.3f px, lowest Jacobian %.3f; the first clamp %.3f px, "
               "%.3f\n", grounds[index].name, (double)grounds[index].angle, (double)record.strength, (double)own,
            (double)old, (double)at_old);
        assert(own > 0.0f);
        assert(at_old < 0.0f);
        /* (A clamp gone to 0 would pass the fold check: nothing displaced. So where the ground stays in view, a
           strength it must leave.) */
        assert(record.strength >= grounds[index].least);
    }
    /* (Review 2) The cells past the heightfield's edge, however far: the same ridge along x (sigma 0.3, 0.8 high,
       full from x 2 on, its edge column at x 12 carried on past it), a ring over it at x 14 and at x 20 (8 units past
       the edge), each under a camera at its own place: the same ground, the same view, the same clamp. */
    review_width = 0.3f;
    review_angle = 0.0f;
    BTBHDistortionLift along_x = lift_over(review_ridge, heights_review, 0.0f);
    float past_edge[2] = {0.0f, 0.0f};
    for (uint32_t which = 0u; which < 2u; ++which) {
        const float x = which == 0u ? 14.0f : 20.0f;
        float place_projection[16];
        float place_inverse[16];
        float place_right[3];
        float place_up[3];
        const float place_eye[3] = {x, 10.0f, 10.0f};
        const float place_target[3] = {x, 0.0f, 0.0f};
        camera_from(place_eye, place_target, place_projection, place_inverse, place_right, place_up, width, height);
        BTBHGPUSceneDistortionSource source = ring(4.0f, 1.0f, 5000.0f);
        source.flags = BTBH_GPU_SCENE_DISTORTION_FLAT | BTBH_GPU_SCENE_DISTORTION_LIFT;
        source.position[0] = x;
        source.position[1] = 0.1f;
        BTBHDistortionSurvey survey;
        btbh_distortion_lift_survey(&source, &along_x, &survey);
        BTBHDistortionRecord record;
        assert(btbh_distortion_pack_lifted(&source, &along_x, &survey, place_projection, NULL, place_right, place_up,
            width, height, 0.0, &record));
        past_edge[which] = record.strength;
    }
    printf("lift review: a ring over the ridge past the heightfield's edge: %.4f px at x 14, %.4f px at x 20\n",
        (double)past_edge[0], (double)past_edge[1]);
    assert(fabsf(past_edge[1] - past_edge[0]) <= 1.0e-3f + 1.0e-3f * past_edge[0]);
    /* Level ground: the same strength on both paths, to the bit. */
    float wide_projection[16];
    float wide_inverse[16];
    float wide_right[3];
    float wide_up[3];
    camera(wide_projection, wide_inverse, wide_right, wide_up, 1920u, 1080u);
    BTBHDistortionLift flat = lift_over(flat_height, heights_flat, 0.0f);
    const float sizes[4][2] = {{2.2f, 1.4f}, {4.0f, 1.0f}, {1.0f, 0.6f}, {5.0f, 1.5f}};
    for (uint32_t index = 0u; index < 4u; ++index) {
        BTBHGPUSceneDistortionSource source = ring(sizes[index][0], sizes[index][1], 2000.0f);
        source.flags = BTBH_GPU_SCENE_DISTORTION_FLAT | BTBH_GPU_SCENE_DISTORTION_LIFT;
        source.position[1] = 0.15f;
        source.position[2] = -1.0f;
        BTBHDistortionSurvey survey;
        btbh_distortion_lift_survey(&source, &flat, &survey);
        assert(survey.form == BTBH_DISTORTION_LIFT_LEVEL);
        BTBHGPUSceneDistortionSource placed = source;
        btbh_distortion_lift_place(&placed, &survey);
        BTBHDistortionRecord level_record;
        BTBHDistortionRecord grid_record;
        assert(btbh_distortion_pack(&placed, wide_projection, NULL, wide_right, wide_up, 1920u, 1080u, 0.0,
            &level_record));
        BTBHDistortionSurvey forced = survey;
        forced.form = BTBH_DISTORTION_LIFT_UNEVEN;
        assert(btbh_distortion_pack_lifted(&source, &flat, &forced, wide_projection, NULL, wide_right, wide_up, 1920u,
            1080u, 0.0, &grid_record));
        printf("lift review: a ring of radius %.1f and width %.1f on level ground at 1080 lines: %.3f px on the "
               "plane's path, %.3f on the grid's\n", (double)sizes[index][0], (double)sizes[index][1],
            (double)level_record.strength, (double)grid_record.strength);
        assert(level_record.strength < 2000.0f && grid_record.strength == level_record.strength);
    }
    /* A negative height_scale: the heights negated, the scale -1. */
    BTBHDistortionLift tilt = lift_over(tilt_height, heights_review, 0.0f);
    for (size_t index = 0u; index < (size_t)LIFT_COLUMNS * LIFT_ROWS; ++index) {
        heights_mirror[index] = -heights_review[index];
    }
    BTBHDistortionLift negated = lift_with(heights_mirror, tilt.world_to_uv, -1.0f, 0.0f);
    BTBHGPUSceneDistortionSource steep = ring(1.8f, 1.2f, 5000.0f);
    steep.flags = BTBH_GPU_SCENE_DISTORTION_FLAT | BTBH_GPU_SCENE_DISTORTION_LIFT;
    steep.position[1] = 0.1f;
    BTBHDistortionSurvey survey;
    BTBHDistortionSurvey negated_survey;
    btbh_distortion_lift_survey(&steep, &tilt, &survey);
    btbh_distortion_lift_survey(&steep, &negated, &negated_survey);
    assert(survey.form == BTBH_DISTORTION_LIFT_UNEVEN && survey.low < survey.high);
    assert(memcmp(&survey, &negated_survey, sizeof(survey)) == 0);
    BTBHDistortionRecord record;
    BTBHDistortionRecord other;
    assert(btbh_distortion_pack_lifted(&steep, &tilt, &survey, view_projection, NULL, right, up, width, height, 0.0,
        &record));
    assert(btbh_distortion_pack_lifted(&steep, &negated, &negated_survey, view_projection, NULL, right, up, width,
        height, 0.0, &other));
    assert(memcmp(&record, &other, sizeof(record)) == 0);
    /* A negative world_to_uv scale: the field mirrored along x (sample i holds what W - 1 - i held). */
    for (uint32_t j = 0u; j < LIFT_ROWS; ++j) {
        for (uint32_t i = 0u; i < LIFT_COLUMNS; ++i) {
            heights_mirror[(size_t)j * LIFT_COLUMNS + i] =
                heights_review[(size_t)j * LIFT_COLUMNS + (LIFT_COLUMNS - 1u - i)];
        }
    }
    const float mirrored_uv[4] = {-tilt.world_to_uv[0], tilt.world_to_uv[1], 1.0f - tilt.world_to_uv[2],
        tilt.world_to_uv[3]};
    BTBHDistortionLift mirrored = lift_with(heights_mirror, mirrored_uv, 1.0f, 0.0f);
    float worst = 0.0f;
    for (int z = -14; z <= 14; ++z) {
        for (int x = -14; x <= 14; ++x) {
            const float px = 0.37f * (float)x;
            const float pz = 0.41f * (float)z;
            worst = fmaxf(worst, fabsf(btbh_distortion_lift_at(&tilt, px, pz, true) -
                btbh_distortion_lift_at(&mirrored, px, pz, true)));
        }
    }
    BTBHDistortionSurvey mirrored_survey;
    btbh_distortion_lift_survey(&steep, &mirrored, &mirrored_survey);
    assert(mirrored_survey.form == BTBH_DISTORTION_LIFT_UNEVEN);
    assert(fabsf(mirrored_survey.low - survey.low) <= 0.08f && fabsf(mirrored_survey.high - survey.high) <= 0.08f);
    assert(btbh_distortion_pack_lifted(&steep, &mirrored, &mirrored_survey, view_projection, NULL, right, up, width,
        height, 0.0, &other));
    printf("lift review: a negative height_scale packs to the bit; a negative world_to_uv scale reads the lift within "
           "%.1e and clamps %.3f px against %.3f\n", (double)worst, (double)other.strength, (double)record.strength);
    assert(worst < 1.0e-4f);
    assert(fabsf(other.strength - record.strength) <= 0.01f * record.strength);
    /* A ring half off the heightfield (its edge at x -12). */
    BTBHGPUSceneDistortionSource edge = steep;
    edge.position[0] = -12.0f;
    edge.position[2] = 0.0f;
    for (int z = -3; z <= 3; ++z) {
        /* (Past the edge, flat across it to the bit; the edge's own sample there within float's rounding.) */
        const float past = btbh_distortion_lift_at(&tilt, -14.5f, (float)z, true);
        assert(past == btbh_distortion_lift_at(&tilt, -12.6f, (float)z, true));
        assert(fabsf(past - btbh_distortion_lift_at(&tilt, -12.0f, (float)z, true)) < 1.0e-5f);
    }
    btbh_distortion_lift_survey(&edge, &tilt, &survey);
    assert(survey.form == BTBH_DISTORTION_LIFT_UNEVEN);
    /* (Its lowest is the edge's, x -12, not the plane's carried past it.) */
    assert(survey.low >= 0.3f * -12.0f + 0.1f * -3.5f - 0.01f && survey.high <= 0.3f * -9.0f + 0.1f * 3.5f + 0.01f);
    float edge_projection[16];
    float edge_inverse[16];
    float edge_right[3];
    float edge_up[3];
    const float edge_eye[3] = {-12.0f, 10.0f, 10.0f};
    const float edge_target[3] = {-12.0f, 0.0f, 0.0f};
    camera_from(edge_eye, edge_target, edge_projection, edge_inverse, edge_right, edge_up, width, height);
    assert(btbh_distortion_pack_lifted(&edge, &tilt, &survey, edge_projection, NULL, edge_right, edge_up, width,
        height, 0.0, &record));
    float own = 0.0f;
    float unused = 0.0f;
    lifted_folds(&record, record.strength, &tilt, &survey, edge_inverse, width, height, 0.0f, &own, &unused);
    printf("lift review: a ring half off the heightfield: clamp %.3f px, lowest Jacobian %.3f\n",
        (double)record.strength, (double)own);
    assert(own > 0.0f);
    assert(record.strength >= 1.32f);   /* (half of the 2.650 px it gave when this was written) */
    /* A yawed camera: the quad turned 35 degrees against the footprint's box, on ground falling away. */
    BTBHDistortionLift falling = lift_over(falling_height, heights_falling, 0.0f);
    float yaw_projection[16];
    float yaw_inverse[16];
    float yaw_right[3];
    float yaw_up[3];
    const float yaw_eye[3] = {10.0f * sinf(35.0f * degrees), 10.0f, 10.0f * cosf(35.0f * degrees)};
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    camera_from(yaw_eye, origin, yaw_projection, yaw_inverse, yaw_right, yaw_up, width, height);
    BTBHGPUSceneDistortionSource yawed = steep;
    btbh_distortion_lift_survey(&yawed, &falling, &survey);
    assert(btbh_distortion_pack_lifted(&yawed, &falling, &survey, yaw_projection, NULL, yaw_right, yaw_up, width,
        height, 0.0, &record));
    assert(fabsf(record.axis_u[2]) > 0.5f);
    lifted_folds(&record, record.strength, &falling, &survey, yaw_inverse, width, height, 0.0f, &own, &unused);
    printf("lift review: a camera yawed 35 degrees: clamp %.3f px, lowest Jacobian %.3f\n", (double)record.strength,
        (double)own);
    assert(own > 0.0f);
    assert(record.strength >= 1.03f);   /* (half of the 2.068 px it gave when this was written) */
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    check_refusals();
    check_profiles();
    check_fold_clamp();
    check_haze();
    check_skip_and_cull();
    check_view_rules();
    check_lift();
    check_lift_review();
    printf("btbh_gpu_distortion_test: ok\n");
    return 0;
}
