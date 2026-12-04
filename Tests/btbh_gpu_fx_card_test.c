/* RFC 0026 (0.28.0) without a GPU: the FX card's C copies (src/gpu/btbh_gpu_fx_card.h, kept in step with
 * shaders/gpu/production_fx_card.hlsli), its refusals and its block's layout.
 *
 * - The frames from z: the whole part wrapped to the count (a negative z, z past the count, z past 4,096), the fraction
 *   the next frame's share (the count's last into frame 0), the 1/4096 step (a constant a rounding off is exact), a NaN
 *   and an infinity as 0, the lean cut's nearest frame; a frame's cell in the grid.
 * - The ramp's u on the texel centres (0 and 1 the first and last texels' centres) and the row's v (clamped, a
 *   fractional row between two rows' centres, a NaN as row 0).
 * - The scroll's offset in double against the float product at surface_time 36,000 s.
 * - Custom w's offset (w, frac(1.618 w)), 0 for 0, a NaN or an infinity; its wrap; nearby w parting in both directions.
 * - The polar mapping (the angle 0 along +u growing toward +v, the radius 1 at the inscribed circle, 0 at the centre
 *   without a NaN), its gradients against finite differences, continuous across the angle's seam (the gradient there
 *   as on either side), and w's offset after the mapping, before the wrap (the gradients unchanged by it).
 * - The erosion's edge and band, and the output by the blend (straight, premultiplied, toward white).
 * - The grid from uv_scale (columns and count 0) and every refusal, each naming its field; a card each rule lets
 *   through.
 * - The block: 112 bytes, the card's part after the dig mask's 32, what it packs (the gain's 0 as 1, the ramp's
 *   numbers, the noise's switch). */
#undef NDEBUG

#include "btbh_gpu_fx_card.h"

#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static int checks;

static void expect_near(double actual, double expected, double tolerance, const char *what) {
    if (!(fabs(actual - expected) <= tolerance)) {
        fprintf(stderr, "%s: %.9f, expected %.9f\n", what, actual, expected);
    }
    assert(fabs(actual - expected) <= tolerance);
    checks += 1;
}

static void expect_frames(float z, uint32_t count, bool lean, uint32_t first, uint32_t second, float blend,
    const char *what) {
    const BTBHGPUFxCardFrames frames = btbh_gpu_fx_card_frames(z, count, lean);
    if (frames.first != first || frames.second != second || fabsf(frames.blend - blend) > 1.0e-6f) {
        fprintf(stderr, "%s: z %g of %u: %u, %u, %g; expected %u, %u, %g\n", what, (double)z, count, frames.first,
            frames.second, (double)frames.blend, first, second, (double)blend);
    }
    assert(frames.first == first && frames.second == second && fabsf(frames.blend - blend) <= 1.0e-6f);
    checks += 1;
}

static void expect_problem(const BTBHGPUSceneGeometryBatch *batch, const char *needle, const char *what) {
    const char *problem = btbh_gpu_fx_card_problem(batch);
    if (problem == NULL || strstr(problem, needle) == NULL) {
        fprintf(stderr, "%s: %s, expected one naming %s\n", what, problem != NULL ? problem : "(none)", needle);
    }
    assert(problem != NULL && strstr(problem, needle) != NULL);
    checks += 1;
}

static float nan_value(void) {
    const uint32_t bits = 0x7fc00000u;
    float value;
    (void)memcpy(&value, &bits, sizeof(value));
    return value;
}

static BTBHGPUSceneGeometryBatch plain_card(void) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.surface_variant = BTBH_GPU_SCENE_SURFACE_FX_CARD;
    batch.unlit_enabled = 1u;
    batch.transparency_enabled = 1u;
    batch.blend_mode = BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA;
    batch.uv_scale_x = 0.5f;
    batch.uv_scale_y = 0.5f;
    return batch;
}

static void check_frames(void) {
    /* Whole frames, their wrap, and a negative z (frame -1 is the count's last). */
    expect_frames(0.0f, 4u, false, 0u, 1u, 0.0f, "frame 0");
    expect_frames(3.0f, 4u, false, 3u, 0u, 0.0f, "the last frame, its next frame 0");
    expect_frames(4.0f, 4u, false, 0u, 1u, 0.0f, "the count wraps to 0");
    expect_frames(9.0f, 4u, false, 1u, 2u, 0.0f, "two wraps");
    expect_frames(-1.0f, 4u, false, 3u, 0u, 0.0f, "-1 is the last frame");
    expect_frames(-3.5f, 4u, false, 0u, 1u, 0.5f, "-3.5: frame -4 (0) halfway to 1");
    /* The blend: the fraction, the last frame blending into frame 0. */
    expect_frames(1.5f, 4u, false, 1u, 2u, 0.5f, "1.5");
    expect_frames(3.5f, 4u, false, 3u, 0u, 0.5f, "3.5: frame 3 into frame 0");
    expect_frames(2.25f, 3u, false, 2u, 0u, 0.25f, "a 3-frame loop: frame 2 into 0");
    /* The 1/4096 step: a constant one rounding off comes out exact. */
    expect_frames(nextafterf(2.0f, 0.0f), 4u, false, 2u, 3u, 0.0f, "just below 2 is 2");
    expect_frames(nextafterf(2.0f, 3.0f), 4u, false, 2u, 3u, 0.0f, "just above 2 is 2");
    expect_frames(1.0f + 1.0f / 4096.0f, 4u, false, 1u, 2u, 1.0f / 4096.0f, "the smallest share");
    expect_frames(1.0f + 0.4f / 4096.0f, 4u, false, 1u, 2u, 0.0f, "below half a step: no share");
    /* Past 4,096 (a host keeps z below it), and far past: still a frame of the count. */
    expect_frames(4097.0f, 4u, false, 1u, 2u, 0.0f, "4,097");
    expect_frames(1.0e7f, 3u, false, 1u, 2u, 0.0f, "ten million: 1e7 mod 3");
    expect_frames(3.0e38f, 4u, false, 0u, 1u, 0.0f, "beyond 2^24 at that bound (2^24 mod 4)");
    /* A NaN and the infinities as 0. */
    expect_frames(nan_value(), 4u, false, 0u, 1u, 0.0f, "a NaN");
    expect_frames(INFINITY, 4u, false, 0u, 1u, 0.0f, "+infinity");
    expect_frames(-INFINITY, 4u, false, 0u, 1u, 0.0f, "-infinity");
    /* One frame: never a second. */
    expect_frames(0.75f, 1u, false, 0u, 0u, 0.75f, "one frame: the share has no frame to take");
    /* The lean cut: the nearest frame, no share. */
    expect_frames(1.4f, 4u, true, 1u, 2u, 0.0f, "lean 1.4");
    expect_frames(1.5f, 4u, true, 2u, 3u, 0.0f, "lean 1.5 rounds up");
    expect_frames(3.6f, 4u, true, 0u, 1u, 0.0f, "lean 3.6 is frame 0");
    expect_frames(-0.4f, 4u, true, 0u, 1u, 0.0f, "lean -0.4");
    /* A frame's cell: column k mod c, row k / c. */
    uint32_t cell[2];
    btbh_gpu_fx_card_cell(0u, 2u, cell);
    assert(cell[0] == 0u && cell[1] == 0u);
    btbh_gpu_fx_card_cell(3u, 2u, cell);
    assert(cell[0] == 1u && cell[1] == 1u);
    btbh_gpu_fx_card_cell(5u, 4u, cell);
    assert(cell[0] == 1u && cell[1] == 1u);
    btbh_gpu_fx_card_cell(4095u, 4096u, cell);
    assert(cell[0] == 4095u && cell[1] == 0u);
    checks += 4;
}

static void check_ramp(void) {
    float coordinate[2];
    /* r 0 and 1 on the first and last texels' centres of a 64-wide ramp; between them linear. */
    btbh_gpu_fx_card_ramp_coordinate(0.0f, 0.0f, 64u, 16u, coordinate);
    expect_near(coordinate[0], 0.5 / 64.0, 1.0e-7, "r 0: the first texel's centre");
    expect_near(coordinate[1], 0.5 / 16.0, 1.0e-7, "row 0: the first row's centre");
    btbh_gpu_fx_card_ramp_coordinate(1.0f, 15.0f, 64u, 16u, coordinate);
    expect_near(coordinate[0], 63.5 / 64.0, 1.0e-6, "r 1: the last texel's centre");
    expect_near(coordinate[1], 15.5 / 16.0, 1.0e-6, "row 15: the last row's centre");
    btbh_gpu_fx_card_ramp_coordinate(0.5f, 1.5f, 64u, 16u, coordinate);
    expect_near(coordinate[0], 32.0 / 64.0, 1.0e-6, "r 0.5: halfway between the centres");
    expect_near(coordinate[1], 2.0 / 16.0, 1.0e-6, "row 1.5: between rows 1 and 2");
    /* Rows clamped to the ramp's; a NaN is row 0. */
    btbh_gpu_fx_card_ramp_coordinate(0.0f, 40.0f, 64u, 16u, coordinate);
    expect_near(coordinate[1], 15.5 / 16.0, 1.0e-6, "row 40 clamped to 15");
    btbh_gpu_fx_card_ramp_coordinate(0.0f, -3.0f, 64u, 16u, coordinate);
    expect_near(coordinate[1], 0.5 / 16.0, 1.0e-7, "row -3 clamped to 0");
    btbh_gpu_fx_card_ramp_coordinate(0.0f, nan_value(), 64u, 16u, coordinate);
    expect_near(coordinate[1], 0.5 / 16.0, 1.0e-7, "a NaN row is row 0");
    btbh_gpu_fx_card_ramp_coordinate(0.0f, INFINITY, 64u, 16u, coordinate);
    expect_near(coordinate[1], 15.5 / 16.0, 1.0e-6, "+infinity: the last row");
    btbh_gpu_fx_card_ramp_coordinate(0.0f, -INFINITY, 64u, 16u, coordinate);
    expect_near(coordinate[1], 0.5 / 16.0, 1.0e-7, "-infinity: row 0");
    /* The threshold: a NaN 0, +infinity 1 (nothing drawn), -infinity 0, others kept. */
    expect_near(btbh_gpu_fx_card_threshold(nan_value()), 0.0, 0.0, "a NaN threshold");
    expect_near(btbh_gpu_fx_card_threshold(INFINITY), 1.0, 0.0, "+infinity: nothing drawn");
    expect_near(btbh_gpu_fx_card_threshold(-INFINITY), 0.0, 0.0, "-infinity: no erosion");
    expect_near(btbh_gpu_fx_card_threshold(0.375f), 0.375, 0.0, "a threshold kept");
    expect_near(btbh_gpu_fx_card_threshold(7.0f), 7.0, 0.0, "past 1 kept (nothing drawn)");
    float edge;
    float band;
    assert(!btbh_gpu_fx_card_erosion(0.9f, btbh_gpu_fx_card_threshold(INFINITY), 0.0f, 0.0f, &edge, &band));
    assert(btbh_gpu_fx_card_erosion(0.1f, btbh_gpu_fx_card_threshold(-INFINITY), 0.0f, 0.0f, &edge, &band) &&
        edge == 1.0f && band == 0.0f);
    checks += 2;
    /* The grey ramp (2 x 1): r on its two centres, so a linear filter gives r. */
    btbh_gpu_fx_card_ramp_coordinate(0.25f, 0.0f, 2u, 1u, coordinate);
    expect_near(coordinate[0], 0.375, 1.0e-7, "the grey ramp at r 0.25");
    expect_near(coordinate[1], 0.5, 1.0e-7, "the grey ramp's only row");
}

static void check_offsets(void) {
    /* The scroll in double: at 36,000 s a float product has lost the fraction's low bits (36,000 x 0.37 is 13,320 and
       its float's step is 1/1024); the double's is the exact fraction. */
    const float scroll = -1.2f;
    const float time = 36000.37f;
    const double exact = (double)scroll * (double)time - floor((double)scroll * (double)time);
    expect_near(btbh_gpu_fx_card_scroll_offset(scroll, time), exact, 1.0e-6, "the scroll's offset in double");
    const float product = scroll * time;
    const float float_fraction = product - floorf(product);
    printf("scroll at %.2f s: double %.7f, float %.7f (%.2e off)\n", (double)time, exact, (double)float_fraction,
        fabs((double)float_fraction - exact));
    expect_near(btbh_gpu_fx_card_scroll_offset(0.0f, time), 0.0, 0.0, "no scroll, no offset");
    expect_near(btbh_gpu_fx_card_scroll_offset(0.25f, 2.0f), 0.5, 0.0, "a quarter a second for 2 s");
    expect_near(btbh_gpu_fx_card_scroll_offset(-0.25f, 1.0f), 0.75, 0.0, "a negative scroll wraps forward");
    /* Custom w's offset. */
    float offset[2];
    btbh_gpu_fx_card_w_offset(0.0f, offset);
    expect_near(offset[0], 0.0, 0.0, "w 0: no offset (x)");
    expect_near(offset[1], 0.0, 0.0, "w 0: no offset (y)");
    btbh_gpu_fx_card_w_offset(nan_value(), offset);
    expect_near(offset[0] + offset[1], 0.0, 0.0, "a NaN w is 0");
    btbh_gpu_fx_card_w_offset(INFINITY, offset);
    expect_near(offset[0] + offset[1], 0.0, 0.0, "an infinite w is 0");
    btbh_gpu_fx_card_w_offset(-INFINITY, offset);
    expect_near(offset[0] + offset[1], 0.0, 0.0, "a -infinite w is 0");
    btbh_gpu_fx_card_w_offset(0.25f, offset);
    expect_near(offset[0], 0.25, 1.0e-7, "w 0.25 (x)");
    expect_near(offset[1], 0.4045, 1.0e-6, "w 0.25 (y: frac(1.618 x 0.25))");
    btbh_gpu_fx_card_w_offset(0.7f, offset);
    expect_near(offset[0], 0.7, 1.0e-6, "w 0.7 (x)");
    expect_near(offset[1], 0.1326, 1.0e-5, "w 0.7 (y: frac(1.1326))");
    btbh_gpu_fx_card_w_offset(2.25f, offset);
    expect_near(offset[0], 0.25, 1.0e-6, "w wraps (x)");
    btbh_gpu_fx_card_w_offset(-0.25f, offset);
    expect_near(offset[0], 0.75, 1.0e-6, "a negative w wraps forward");
    /* Nearby w part in both directions: across (0, 1] the y offset turns 1.618 times while x turns once. */
    float near_a[2];
    float near_b[2];
    btbh_gpu_fx_card_w_offset(0.30f, near_a);
    btbh_gpu_fx_card_w_offset(0.35f, near_b);
    expect_near(near_b[0] - near_a[0], 0.05, 1.0e-6, "nearby w part in x");
    expect_near(near_b[1] - near_a[1], 0.0809, 1.0e-5, "and in y");
}

/* The noise coordinate's gradient by finite differences at `own` along `step`. */
static void finite_gradient(const float own[2], const float step[2], bool polar, float w, float gradient[2]) {
    const float zero[2] = { 0.0f, 0.0f };
    float plus[2];
    float minus[2];
    const float a[2] = { own[0] + step[0], own[1] + step[1] };
    const float b[2] = { own[0] - step[0], own[1] - step[1] };
    btbh_gpu_fx_card_noise_coordinate(a, polar, zero, w, plus);
    btbh_gpu_fx_card_noise_coordinate(b, polar, zero, w, minus);
    for (int axis = 0; axis < 2; ++axis) {
        float difference = plus[axis] - minus[axis];
        /* (Across the wrap the coordinate jumps by 1: the gradient is the jump's remainder.) */
        difference -= floorf(difference + 0.5f);
        gradient[axis] = difference / 2.0f;
    }
}

static void check_polar(void) {
    /* The mapping: the angle 0 along +u, a quarter turn toward +v, the radius 1 at the inscribed circle. */
    const float zero[2] = { 0.0f, 0.0f };
    float coordinate[2];
    const float east[2] = { 1.0f, 0.5f };
    btbh_gpu_fx_card_noise_coordinate(east, true, zero, 0.0f, coordinate);
    expect_near(coordinate[0], 0.0, 1.0e-6, "+u: angle 0");
    expect_near(coordinate[1], 0.0, 1.0e-6, "the inscribed circle: radius 1 (wrapped to 0)");
    const float south[2] = { 0.5f, 0.75f };
    btbh_gpu_fx_card_noise_coordinate(south, true, zero, 0.0f, coordinate);
    expect_near(coordinate[0], 0.25, 1.0e-6, "+v: a quarter turn");
    expect_near(coordinate[1], 0.5, 1.0e-6, "halfway out: radius 0.5");
    const float west[2] = { 0.25f, 0.5f };
    btbh_gpu_fx_card_noise_coordinate(west, true, zero, 0.0f, coordinate);
    expect_near(coordinate[0], 0.5, 1.0e-6, "-u: half a turn");
    const float north[2] = { 0.5f, 0.25f };
    btbh_gpu_fx_card_noise_coordinate(north, true, zero, 0.0f, coordinate);
    expect_near(coordinate[0], 0.75, 1.0e-6, "-v: three quarters (wrapped)");
    /* The centre: angle 0, radius 0, no NaN; the gradients finite. */
    float centre[2] = { 0.5f, 0.5f };
    float gx[2] = { 0.01f, 0.0f };
    float gy[2] = { 0.0f, 0.01f };
    btbh_gpu_fx_card_polar(centre, gx, gy);
    assert(centre[0] == 0.0f && centre[1] == 0.0f);
    assert(isfinite(gx[0]) && isfinite(gx[1]) && isfinite(gy[0]) && isfinite(gy[1]));
    checks += 2;
    /* The gradients against finite differences, at points round the card, along x and y, and across the seam (just
       above and below the +u axis, where the angle wraps): the chain rule's gradient matches the finite one on both
       sides, and with w's offset added the gradients are the same (it moves no mip). */
    const float points[][2] = {
        { 0.8f, 0.6f }, { 0.3f, 0.9f }, { 0.2f, 0.2f }, { 0.65f, 0.35f }, { 0.95f, 0.05f },
        { 0.9f, 0.5f + 1.0e-3f }, { 0.9f, 0.5f - 1.0e-3f },
    };
    const float step = 1.0e-4f;
    double largest = 0.0;
    for (size_t index = 0u; index < sizeof(points) / sizeof(points[0]); ++index) {
        for (int along = 0; along < 2; ++along) {
            const float direction[2] = { along == 0 ? step : 0.0f, along == 1 ? step : 0.0f };
            float analytic_point[2] = { points[index][0], points[index][1] };
            float ax[2] = { direction[0], direction[1] };
            float ay[2] = { direction[0], direction[1] };
            btbh_gpu_fx_card_polar(analytic_point, ax, ay);
            for (int w_index = 0; w_index < 3; ++w_index) {
                const float w = w_index == 0 ? 0.0f : (w_index == 1 ? 0.25f : 0.7f);
                float finite[2];
                finite_gradient(points[index], direction, true, w, finite);
                for (int axis = 0; axis < 2; ++axis) {
                    const double error = fabs((double)finite[axis] - (double)ax[axis]);
                    const double scale = fabs((double)ax[axis]) > 1.0e-6 ? fabs((double)ax[axis]) : 1.0e-6;
                    largest = error / scale > largest ? error / scale : largest;
                    expect_near(finite[axis], ax[axis], 2.0e-2 * scale + 2.0e-7, "polar gradient");
                }
            }
        }
    }
    printf("polar gradients against finite differences: largest relative error %.4f (with w 0, 0.25, 0.7)\n",
        largest);
    /* Continuity across the seam: the angle's gradient just above the +u axis is the one just below. */
    float above[2] = { 0.9f, 0.5f + 1.0e-3f };
    float below[2] = { 0.9f, 0.5f - 1.0e-3f };
    float above_x[2] = { 0.0f, 0.01f };
    float above_y[2] = { 0.0f, 0.01f };
    float below_x[2] = { 0.0f, 0.01f };
    float below_y[2] = { 0.0f, 0.01f };
    btbh_gpu_fx_card_polar(above, above_x, above_y);
    btbh_gpu_fx_card_polar(below, below_x, below_y);
    expect_near(above_x[0], below_x[0], 1.0e-5, "the angle's gradient across the seam");
    expect_near(above_x[0], 0.004 / (2.0 * 3.14159265358979 * 0.160001), 1.0e-6, "its value: d.x dl.y / (2 pi |d|^2)");
    /* w's offset comes after the mapping, before the wrap: the polar coordinate plus (w, frac(1.618 w)), wrapped. */
    const float point[2] = { 0.8f, 0.6f };
    float mapped[2];
    float shifted[2];
    btbh_gpu_fx_card_noise_coordinate(point, true, zero, 0.0f, mapped);
    btbh_gpu_fx_card_noise_coordinate(point, true, zero, 0.7f, shifted);
    float offset[2];
    btbh_gpu_fx_card_w_offset(0.7f, offset);
    for (int axis = 0; axis < 2; ++axis) {
        float expected = mapped[axis] + offset[axis];
        expected -= floorf(expected);
        expect_near(shifted[axis], expected, 1.0e-6, "w's offset after the polar mapping");
    }
    /* And the scroll with it, wrapped once. */
    const float scroll[2] = { 0.3f, 0.9f };
    btbh_gpu_fx_card_noise_coordinate(point, false, scroll, 0.25f, shifted);
    btbh_gpu_fx_card_w_offset(0.25f, offset);
    for (int axis = 0; axis < 2; ++axis) {
        float expected = point[axis] + scroll[axis] + offset[axis];
        expected -= floorf(expected);
        expect_near(shifted[axis], expected, 1.0e-6, "the scroll and w's offset, wrapped");
    }
}

static void check_erosion_and_output(void) {
    float edge;
    float band;
    /* No threshold: nothing eroded, no band. */
    assert(btbh_gpu_fx_card_erosion(0.1f, 0.0f, 0.01f, 0.2f, &edge, &band) && edge == 1.0f && band == 0.0f);
    assert(btbh_gpu_fx_card_erosion(0.1f, -1.0f, 0.01f, 0.2f, &edge, &band) && edge == 1.0f && band == 0.0f);
    /* Below t discarded; t at 1 or more: nothing drawn. */
    assert(!btbh_gpu_fx_card_erosion(0.4f, 0.5f, 0.01f, 0.2f, &edge, &band));
    assert(!btbh_gpu_fx_card_erosion(1.0f, 1.0f, 0.01f, 0.2f, &edge, &band));
    assert(!btbh_gpu_fx_card_erosion(1.0f, 3.0f, 0.01f, 0.2f, &edge, &band));
    checks += 5;
    /* The edge over one pixel's change; the band from 1 at t to 0 at t + width. */
    assert(btbh_gpu_fx_card_erosion(0.505f, 0.5f, 0.01f, 0.2f, &edge, &band));
    expect_near(edge, 0.5, 1.0e-5, "the edge halfway through a pixel's change");
    expect_near(band, 0.975, 1.0e-5, "the band near t");
    assert(btbh_gpu_fx_card_erosion(0.8f, 0.5f, 0.01f, 0.2f, &edge, &band));
    expect_near(edge, 1.0, 0.0, "past the edge");
    expect_near(band, 0.0, 0.0, "past the band");
    assert(btbh_gpu_fx_card_erosion(0.6f, 0.5f, 0.0f, 0.0f, &edge, &band));
    expect_near(edge, 1.0, 0.0, "a flat noise's edge takes 1/1024");
    expect_near(band, 0.0, 0.0, "no band at width 0");
    /* The output by the blend: straight alpha, premultiplied, toward white; the gain at the band. */
    const float ramp[4] = { 0.5f, 0.25f, 1.0f, 0.8f };
    const float colour[3] = { 2.0f, 1.0f, 1.0f };
    float output[4];
    btbh_gpu_fx_card_output(ramp, colour, 0.5f, 1.0f, 0.0f, 0.0f, BTBH_GPU_FX_CARD_BLEND_STRAIGHT, output);
    expect_near(output[0], 1.0, 1.0e-6, "straight: the ramp times the colour");
    expect_near(output[3], 0.4, 1.0e-6, "the alpha: coverage times the ramp's");
    btbh_gpu_fx_card_output(ramp, colour, 0.5f, 1.0f, 0.0f, 0.0f, BTBH_GPU_FX_CARD_BLEND_PREMULTIPLIED, output);
    expect_near(output[0], 0.4, 1.0e-6, "premultiplied: times the alpha");
    btbh_gpu_fx_card_output(ramp, colour, 0.5f, 1.0f, 0.0f, 0.0f, BTBH_GPU_FX_CARD_BLEND_TOWARD_WHITE, output);
    expect_near(output[1], 1.0 + (0.25 - 1.0) * 0.4, 1.0e-6, "multiplied: toward white by the alpha");
    btbh_gpu_fx_card_output(ramp, colour, 0.5f, 0.5f, 1.0f, 3.0f, BTBH_GPU_FX_CARD_BLEND_STRAIGHT, output);
    expect_near(output[0], 3.0, 1.0e-6, "the band's gain at the edge");
    expect_near(output[3], 0.2, 1.0e-6, "the edge's fade on the alpha");
}

static void check_refusals_and_block(void) {
    BTBHGPUSceneGeometryBatch batch = plain_card();
    assert(btbh_gpu_fx_card(&batch));
    assert(btbh_gpu_fx_card_problem(&batch) == NULL);
    checks += 2;
    /* The grid from uv_scale. */
    assert(btbh_gpu_fx_card_columns(&batch) == 2u && btbh_gpu_fx_card_frame_count(&batch) == 4u);
    batch.uv_scale_x = 0.25f;
    batch.uv_scale_y = 0.5f;
    assert(btbh_gpu_fx_card_columns(&batch) == 4u && btbh_gpu_fx_card_frame_count(&batch) == 8u);
    batch.uv_scale_x = 1.0f / 3.0f;
    batch.uv_scale_y = 1.0f;
    assert(btbh_gpu_fx_card_columns(&batch) == 3u && btbh_gpu_fx_card_frame_count(&batch) == 3u);
    batch.surface_parameters1[3] = 4.0f;
    batch.surface_parameters0[3] = 6.0f;
    assert(btbh_gpu_fx_card_columns(&batch) == 4u && btbh_gpu_fx_card_frame_count(&batch) == 6u);
    assert(btbh_gpu_fx_card_problem(&batch) == NULL);
    batch.uv_scale_x = 2.0f;
    batch.uv_scale_y = 2.0f;
    batch.surface_parameters1[3] = 0.0f;
    batch.surface_parameters0[3] = 0.0f;
    assert(btbh_gpu_fx_card_columns(&batch) == 1u);
    batch.uv_scale_x = 1.0f / 64.0f;
    batch.uv_scale_y = 1.0f / 64.0f;
    assert(btbh_gpu_fx_card_frame_count(&batch) == 4096u && btbh_gpu_fx_card_problem(&batch) == NULL);
    checks += 7;
    /* Every refusal, each naming its field. */
    batch = plain_card();
    batch.unlit_enabled = 0u;
    expect_problem(&batch, "unlit_enabled", "a lit card");
    batch = plain_card();
    batch.transparency_enabled = 0u;
    batch.blend_mode = BTBH_GPU_SCENE_BLEND_ALPHA;
    expect_problem(&batch, "transparency_enabled", "an opaque card");
    batch.blend_mode = BTBH_GPU_SCENE_BLEND_ADDITIVE;
    assert(btbh_gpu_fx_card_problem(&batch) == NULL);
    checks += 1;
    batch = plain_card();
    batch.uv_scale_x = 0.0f;
    expect_problem(&batch, "uv_scale", "a frame of width 0");
    batch = plain_card();
    batch.uv_scale_y = -0.5f;
    expect_problem(&batch, "uv_scale", "a negative frame");
    /* (A texture's pointer only: the refusals look at whether a slot is set.) */
    BTBHGPUTexture *const texture = (BTBHGPUTexture *)(uintptr_t)0x40u;
    static BTBHGPUSceneWorldDetail detail;
    static BTBHGPUSceneWorldDetailTable table;
    detail.albedo_texture = texture;
    table.map_layers = texture;
    batch = plain_card();
    batch.world_detail = &detail;
    expect_problem(&batch, "world_detail", "a world detail with a texture");
    batch = plain_card();
    batch.world_detail_table = &table;
    expect_problem(&batch, "world_detail_table", "a table with maps");
    batch = plain_card();
    batch.flags = (uint8_t)BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT;
    expect_problem(&batch, "INSTANCE_UV_RECT", "the UV rect");
    batch = plain_card();
    batch.flags = (uint8_t)BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR;
    expect_problem(&batch, "INSTANCE_LIGHT_FACTOR", "the light factor");
    batch = plain_card();
    batch.flags = (uint8_t)BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW;
    expect_problem(&batch, "PARTICLE_SHADOW", "the particle shadow");
    batch = plain_card();
    batch.surface_parameters0[1] = 1.5f;
    expect_problem(&batch, "surface_parameters0[1]", "a band past 1");
    batch.surface_parameters0[1] = -0.1f;
    expect_problem(&batch, "surface_parameters0[1]", "a negative band");
    batch = plain_card();
    batch.surface_parameters0[2] = -1.0f;
    expect_problem(&batch, "surface_parameters0[2]", "a negative gain");
    batch = plain_card();
    batch.surface_parameters0[3] = 2.5f;
    expect_problem(&batch, "surface_parameters0[3]", "a fractional frame count");
    batch.surface_parameters0[3] = 4097.0f;
    expect_problem(&batch, "surface_parameters0[3]", "a frame count past 4096");
    batch.surface_parameters0[3] = -1.0f;
    expect_problem(&batch, "surface_parameters0[3]", "a negative frame count");
    batch = plain_card();
    batch.surface_parameters1[2] = 0.5f;
    expect_problem(&batch, "surface_parameters1[2]", "a polar mapping of 0.5");
    batch.surface_parameters1[2] = 2.0f;
    expect_problem(&batch, "surface_parameters1[2]", "a polar mode kept for later");
    batch = plain_card();
    batch.surface_parameters1[3] = 1.5f;
    expect_problem(&batch, "surface_parameters1[3]", "fractional columns");
    batch.surface_parameters1[3] = 5000.0f;
    expect_problem(&batch, "surface_parameters1[3]", "columns past 4096");
    batch = plain_card();
    batch.uv_scale_x = 3.0f;
    expect_problem(&batch, "uv_scale_x", "columns of 0 from uv_scale");
    batch = plain_card();
    batch.uv_scale_x = 1.0e-6f;
    expect_problem(&batch, "uv_scale_x", "columns past 4096 from uv_scale");
    batch = plain_card();
    batch.uv_scale_y = 3.0f;
    expect_problem(&batch, "frame count", "a count of 0 from uv_scale");
    batch.surface_parameters0[3] = 1.0f;
    assert(btbh_gpu_fx_card_problem(&batch) == NULL);
    batch = plain_card();
    batch.uv_scale_x = 1.0f / 128.0f;
    batch.uv_scale_y = 1.0f / 128.0f;
    expect_problem(&batch, "frame count", "a count past 4096 from uv_scale");
    /* What it lets through: the soft fade, dug, skinned and lifted cards, scroll, polar, columns and a count below the
       grid's cells, every blend in the transparent pass. */
    batch = plain_card();
    batch.flags2 = (uint8_t)(BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE | BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES);
    batch.surface_parameters0[0] = 0.4f;
    batch.surface_parameters0[1] = 1.0f;
    batch.surface_parameters0[2] = 2.5f;
    batch.surface_parameters0[3] = 3.0f;
    batch.surface_parameters1[0] = -1.2f;
    batch.surface_parameters1[1] = 0.3f;
    batch.surface_parameters1[2] = 1.0f;
    batch.surface_parameters1[3] = 2.0f;
    batch.unlit_enabled = 3u;
    batch.blend_mode = BTBH_GPU_SCENE_BLEND_MULTIPLIED;
    batch.dug_by = (const BTBHGPUSdfTerrain *)(uintptr_t)0x40u;
    assert(btbh_gpu_fx_card_problem(&batch) == NULL);
    checks += 1;
    /* The block. */
    assert(sizeof(BTBHGPUSceneFxUniforms) == 112u);
    assert(offsetof(BTBHGPUSceneFxUniforms, dig_mask_scale) == 16u);
    assert(offsetof(BTBHGPUSceneFxUniforms, cell) == 32u && offsetof(BTBHGPUSceneFxUniforms, grid) == 48u &&
        offsetof(BTBHGPUSceneFxUniforms, noise) == 64u && offsetof(BTBHGPUSceneFxUniforms, ramp) == 80u &&
        offsetof(BTBHGPUSceneFxUniforms, options) == 96u);
    checks += 3;
    batch.surface_time = 36000.37f;
    batch.uv_offset_x = 0.5f;
    batch.uv_offset_y = 0.25f;
    batch.uv_scale_x = 0.25f;
    batch.uv_scale_y = 0.25f;
    BTBHGPUSceneFxUniforms uniforms;
    memset(&uniforms, 0xff, sizeof(uniforms));
    btbh_gpu_fx_card_pack(&batch, 64u, 16u, BTBH_GPU_FX_CARD_BLEND_TOWARD_WHITE, &uniforms);
    assert(uniforms.cell[0] == 0.25f && uniforms.cell[1] == 0.25f && uniforms.cell[2] == 0.5f &&
        uniforms.cell[3] == 0.25f);
    assert(uniforms.grid[0] == 2.0f && uniforms.grid[1] == 3.0f && uniforms.grid[2] == 1.0f && uniforms.grid[3] == 2.5f);
    expect_near(uniforms.noise[0], btbh_gpu_fx_card_scroll_offset(-1.2f, 36000.37f), 0.0, "the scroll's x offset");
    assert(uniforms.noise[2] == 1.0f && uniforms.noise[3] == 1.0f);
    expect_near(uniforms.ramp[0], 63.0 / 64.0, 1.0e-7, "the ramp's (W - 1) / W");
    expect_near(uniforms.ramp[1], 0.5 / 64.0, 1.0e-9, "the ramp's 0.5 / W");
    expect_near(uniforms.ramp[2], 1.0 / 16.0, 1.0e-9, "the ramp's 1 / H");
    expect_near(uniforms.ramp[3], 15.0, 0.0, "the ramp's H - 1");
    assert(uniforms.options[0] == BTBH_GPU_FX_CARD_BLEND_TOWARD_WHITE && uniforms.options[1] == 0u &&
        uniforms.options[2] == 0u && uniforms.options[3] == 0u);
    checks += 4;
    /* A still, flat card: no noise tap for the batch; the gain 0 sent as 1. */
    batch = plain_card();
    btbh_gpu_fx_card_pack(&batch, 2u, 1u, BTBH_GPU_FX_CARD_BLEND_PREMULTIPLIED, &uniforms);
    assert(uniforms.noise[0] == 0.0f && uniforms.noise[1] == 0.0f && uniforms.noise[2] == 0.0f &&
        uniforms.noise[3] == 0.0f && uniforms.grid[3] == 1.0f && uniforms.grid[0] == 2.0f && uniforms.grid[1] == 4.0f);
    checks += 1;
}

int main(void) {
    check_frames();
    check_ramp();
    check_offsets();
    check_polar();
    check_erosion_and_output();
    check_refusals_and_block();
    printf("btbh_gpu_fx_card_test: %d checks passed\n", checks);
    return 0;
}
