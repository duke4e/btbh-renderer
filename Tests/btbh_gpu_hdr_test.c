/* HDR output's curves on the CPU (RFC 0017, since 0.17.0): btbh_gpu_hdr.h, the reference the shaders follow, and the
 * public structs' layout. No GPU.
 * - The highlight gain: 1 at and below the knee, C1 there, monotonic, toward P; exactly 1 when P is 1; P, finite, for
 *   huge and infinite heat; the heat a finite half.
 * - The knee for each tone mapper, against RFC 0017's table.
 * - PQ: BT.2100's values (203 and 1000 nits), its round trip; BT.709 to BT.2020 keeps white.
 * - The encode of paper white and of a highlight, in both compositions, and its clamp at the peak.
 * - The fold: the identity at and below its knee and for P = 1, continuous, the peak to 1.
 * - RCAS (0.51.1): SDR's result exactly while every tap is at or under paper white, whatever the peak; no jump as a tap
 *   passes white; never above the highest tap or white; a pixel beside a highlight as it is.
 * - Halves both ways, the RGBA8 clamp.
 * - BTBHGPUWindowHDRSettings, BTBHGPUWindowHDRState and BTBHGPUPlatformSnapshot's sizes and offsets on 64-bit.
 * Phase 2 (0.21.0), against renderer-hdr-phase2-reference.py's numbers (a numpy port of the shaders, configs E, G and
 * H, and method A's highlight table, config A):
 * - the knee and shoulder in use (the debug switches over the host's over the defaults, 8 times the knee);
 * - the automatic peak (Apple's EDR headroom times paper white; 1499 under Wine as 800, else the reported peak at most
 *   1000, else 1000);
 * - highlight saturation: phase 1's lift exactly at sigma 0 and at and below the knee, C1 at the knee, the blend keeps
 *   the SDR luminance, desaturate-to-fit keeps the luminance under P, the LUT pass's blend round-trips through the
 *   output pass's encoding; v2's graded fire, neon and laser at heats 2, 4 and 10 against the reference's nits. */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_hdr.h"

#include <assert.h>
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>

static int near(float a, float b, float tolerance) {
    return fabsf(a - b) <= tolerance;
}

/* ---- v2's grade on the CPU (production_tonemap.hlsli, production_lut.frag.hlsl with an identity table) ------------- */

static void pbr_neutral(const float in[3], float out[3]) {
    const float start_compression = 0.8f - 0.04f;
    const float desaturation = 0.15f;
    float color[3];
    float minimum = 1.0e30f;
    for (int channel = 0; channel < 3; ++channel) {
        color[channel] = in[channel] > 0.0f ? in[channel] : 0.0f;
        minimum = color[channel] < minimum ? color[channel] : minimum;
    }
    const float offset = minimum < 0.08f ? minimum - 6.25f * minimum * minimum : 0.04f;
    float peak = 0.0f;
    for (int channel = 0; channel < 3; ++channel) {
        color[channel] -= offset;
        peak = color[channel] > peak ? color[channel] : peak;
    }
    if (peak < start_compression) {
        memcpy(out, color, sizeof(color));
        return;
    }
    const float shoulder = 1.0f - start_compression;
    const float new_peak = 1.0f - shoulder * shoulder / (peak + shoulder - start_compression);
    const float amount = 1.0f - 1.0f / (desaturation * (peak - new_peak) + 1.0f);
    for (int channel = 0; channel < 3; ++channel) {
        const float scaled = color[channel] * (new_peak / peak);
        out[channel] = scaled + (new_peak - scaled) * amount;
    }
}

static void color_adjustment(const float in[3], float contrast, float saturation, float out[3]) {
    float color[3];
    for (int channel = 0; channel < 3; ++channel) {
        color[channel] = 0.18f * powf((in[channel] > 0.0f ? in[channel] : 0.0f) / 0.18f, contrast);
    }
    const float luminance = btbh_hdr_luminance(color);
    for (int channel = 0; channel < 3; ++channel) {
        out[channel] = btbh_hdr_saturate(luminance + (color[channel] - luminance) * saturation);
    }
}

/* v2's look as the reference models it: PBR Neutral, contrast 1.12, saturation 1.06, exposure 3.2, through an identity
   LUT (raw = saturate(c^(1/2.2)), back to the power 2.2), then the output pass's saturate and linear_to_srgb. */
#define V2_EXPOSURE 3.2f
#define V2_CONTRAST 1.12f
#define V2_SATURATION 1.06f

static void v2_sdr_encoded(const float scene[3], float out[3]) {
    float exposed[3];
    for (int channel = 0; channel < 3; ++channel) {
        exposed[channel] = scene[channel] * V2_EXPOSURE > 0.0f ? scene[channel] * V2_EXPOSURE : 0.0f;
    }
    float mapped[3];
    pbr_neutral(exposed, mapped);
    float graded[3];
    color_adjustment(mapped, V2_CONTRAST, V2_SATURATION, graded);
    for (int channel = 0; channel < 3; ++channel) {
        const float raw = btbh_hdr_saturate(powf(graded[channel] > 0.0f ? graded[channel] : 0.0f, 1.0f / 2.2f));
        out[channel] = btbh_hdr_linear_to_srgb(btbh_hdr_saturate(powf(raw, 2.2f)));
    }
}

static void check_gain(void) {
    const float ratio = 1000.0f / 203.0f;
    const float knee = 0.476f;
    const float shoulder = 4.0f * knee;
    assert(btbh_hdr_gain(0.0f, ratio, knee, shoulder) == 1.0f);
    assert(btbh_hdr_gain(0.18f, ratio, knee, shoulder) == 1.0f);
    assert(btbh_hdr_gain(knee, ratio, knee, shoulder) == 1.0f);
    /* C1 at the knee: the slope just above it is ~0. */
    const float step = 1.0e-3f;
    const float slope = (btbh_hdr_gain(knee + step, ratio, knee, shoulder) - 1.0f) / step;
    assert(slope >= 0.0f && slope < 0.01f);
    float previous = 1.0f;
    for (int index = 1; index <= 2000; ++index) {
        const float heat = knee + (float)index * 0.05f;
        const float gain = btbh_hdr_gain(heat, ratio, knee, shoulder);
        assert(gain >= previous);
        assert(gain <= ratio);
        previous = gain;
    }
    /* Within 1 % of P by m_k + 10 tau. */
    assert(btbh_hdr_gain(knee + 10.0f * shoulder, ratio, knee, shoulder) >= 0.99f * ratio);
    /* P = 1: no lift anywhere. */
    for (int index = 0; index < 100; ++index) {
        assert(btbh_hdr_gain((float)index, 1.0f, knee, shoulder) == 1.0f);
    }
    /* The RFC's table (ACES, P = 4.93, phase 1's shoulder of 4 times the knee, which BTBH_GPU_HDR_SHOULDER=4 restores):
       gain 1.28 at m = 1, 4.04 at 4, 4.87 at 16. */
    const float aces_knee = btbh_hdr_knee_input(BTBH_HDR_TONEMAP_ACES, 1.0f, BTBH_HDR_KNEE_OUTPUT);
    const float phase1_shoulder = 4.0f * aces_knee;
    assert(near(btbh_hdr_gain(1.0f, ratio, aces_knee, phase1_shoulder), 1.276f, 0.01f));
    assert(near(btbh_hdr_gain(4.0f, ratio, aces_knee, phase1_shoulder), 4.04f, 0.02f));
    assert(near(btbh_hdr_gain(16.0f, ratio, aces_knee, phase1_shoulder), 4.87f, 0.02f));
    /* 0.21.0's default shoulder, 8 times the knee: 1.07 at m = 1, 2.81 at 4, 4.70 at 16. */
    const float aces_shoulder = BTBH_HDR_SHOULDER_SCALE * aces_knee;
    assert(BTBH_HDR_SHOULDER_SCALE == 8.0f);
    assert(near(btbh_hdr_gain(1.0f, ratio, aces_knee, aces_shoulder), 1.073f, 0.005f));
    assert(near(btbh_hdr_gain(4.0f, ratio, aces_knee, aces_shoulder), 2.812f, 0.01f));
    assert(near(btbh_hdr_gain(16.0f, ratio, aces_knee, aces_shoulder), 4.703f, 0.01f));
    /* Huge and infinite heat: the ratio, never NaN (t * t would be inf / inf). */
    const float huge[4] = { 1.0e10f, 1.0e30f, FLT_MAX, INFINITY };
    for (int index = 0; index < 4; ++index) {
        const float gain = btbh_hdr_gain(huge[index], ratio, aces_knee, aces_shoulder);
        assert(isfinite(gain) && near(gain, ratio, 1.0e-6f * ratio));
    }
    /* The heat stays a finite half, whatever the exposure. */
    assert(btbh_hdr_heat(1.0e8f, 0.2f, 3.0f, 1.0f) == BTBH_HDR_HEAT_MAX);
    assert(btbh_hdr_heat(INFINITY, 0.2f, 3.0f, 1.0f) == BTBH_HDR_HEAT_MAX);
    assert(btbh_hdr_heat(1.0f, -1.0f, -2.0f, -3.0f) == 0.0f);
    assert(btbh_hdr_heat(2.0f, 0.5f, 0.25f, 0.75f) == 1.5f);
    assert(btbh_hdr_float_to_half(btbh_hdr_heat(INFINITY, 1.0f, 1.0f, 1.0f)) == 0x7bffu);
}

static void check_knee(void) {
    const float aces = btbh_hdr_knee_input(BTBH_HDR_TONEMAP_ACES, 1.0f, BTBH_HDR_KNEE_OUTPUT);
    assert(near(aces, 0.4758f, 1.0e-3f));
    const float neutral = btbh_hdr_knee_input(
        BTBH_HDR_TONEMAP_PBR_NEUTRAL, 1.0f, btbh_hdr_knee_output(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 0.0f));
    assert(near(neutral, 0.80f, 1.0e-3f));
    const float reinhard = btbh_hdr_knee_input(BTBH_HDR_TONEMAP_REINHARD, 4.0f, BTBH_HDR_KNEE_OUTPUT);
    assert(near(reinhard, 1.254f, 2.0e-3f));
    assert(btbh_hdr_knee_output(BTBH_HDR_TONEMAP_ACES, 0.0f) == BTBH_HDR_KNEE_OUTPUT);
    assert(btbh_hdr_knee_output(BTBH_HDR_TONEMAP_ACES, 0.7f) == 0.7f);
    assert(btbh_hdr_knee_output(BTBH_HDR_TONEMAP_ACES, 1.5f) == BTBH_HDR_KNEE_OUTPUT);
    /* The curve at its knee gives the knee's output. */
    assert(near(btbh_hdr_tone_curve(BTBH_HDR_TONEMAP_ACES, 1.0f, aces), 0.6f, 1.0e-4f));
}

static void check_pq(void) {
    assert(near(btbh_hdr_pq_encode(203.0f / 10000.0f), 0.5807f, 1.0e-4f));
    assert(near(btbh_hdr_pq_encode(1000.0f / 10000.0f), 0.7519f, 1.0e-4f));
    assert(btbh_hdr_pq_encode(0.0f) < 1.0e-6f);
    assert(near(btbh_hdr_pq_encode(1.0f), 1.0f, 1.0e-6f));
    for (int index = 1; index <= 1000; ++index) {
        const float y = (float)index / 1000.0f;
        const float back = btbh_hdr_pq_decode(btbh_hdr_pq_encode(y));
        assert(fabsf(back - y) <= 1.0e-5f * (1.0f + y * 10.0f));
    }
    const float white[3] = { 1.0f, 1.0f, 1.0f };
    float wide[3];
    btbh_hdr_709_to_2020(white, wide);
    for (int channel = 0; channel < 3; ++channel) {
        assert(near(wide[channel], 1.0f, 1.0e-4f));
    }
}

static void check_encode(void) {
    const float paper = 203.0f;
    const float ratio = 1000.0f / 203.0f;
    const float one[3] = { 1.0f, 1.0f, 1.0f };
    float out[3];
    btbh_hdr_encode_pixel(one, 2u, paper, ratio, paper / 80.0f, out);
    for (int channel = 0; channel < 3; ++channel) {
        assert(near(out[channel], 0.5807f, 2.0e-4f));
    }
    btbh_hdr_encode_pixel(one, 3u, paper, ratio, paper / 80.0f, out);
    for (int channel = 0; channel < 3; ++channel) {
        assert(near(out[channel], paper / 80.0f, 1.0e-5f));
    }
    /* A highlight at the peak's encoding is the peak; above it, clamped to it. */
    const float peak_value = powf(ratio, 1.0f / 2.2f);
    const float at_peak[3] = { peak_value, peak_value, peak_value };
    btbh_hdr_encode_pixel(at_peak, 2u, paper, ratio, paper / 80.0f, out);
    assert(near(out[0], 0.7519f, 3.0e-4f));
    const float over[3] = { 3.0f * peak_value, 3.0f * peak_value, 0.0f };
    btbh_hdr_encode_pixel(over, 3u, paper, ratio, paper / 80.0f, out);
    assert(near(out[0], 1000.0f / 80.0f, 1.0e-2f));
    assert(out[2] == 0.0f);
    /* Apple's EDR: relative light. */
    btbh_hdr_encode_pixel(one, 3u, paper, ratio, 1.0f, out);
    assert(near(out[0], 1.0f, 1.0e-6f));
}

static void check_fold(void) {
    const float ratio = 1000.0f / 203.0f;
    for (int index = 0; index <= 60; ++index) {
        const float m = (float)index / 100.0f;
        assert(btbh_hdr_fold_largest(m, ratio) == m);
    }
    for (int index = 0; index <= 200; ++index) {
        const float m = (float)index / 40.0f;
        assert(btbh_hdr_fold_largest(m, 1.0f) == m);
    }
    assert(near(btbh_hdr_fold_largest(ratio, ratio), 1.0f, 1.0e-5f));
    float previous = BTBH_HDR_FOLD_KNEE;
    for (int index = 1; index <= 1000; ++index) {
        const float m = BTBH_HDR_FOLD_KNEE + (ratio - BTBH_HDR_FOLD_KNEE) * (float)index / 1000.0f;
        const float folded = btbh_hdr_fold_largest(m, ratio);
        assert(folded > previous && folded <= 1.0f + 1.0e-5f);
        previous = folded;
    }
    /* C1 at the knee. */
    const float slope =
        (btbh_hdr_fold_largest(BTBH_HDR_FOLD_KNEE + 1.0e-3f, ratio) - BTBH_HDR_FOLD_KNEE) / 1.0e-3f;
    assert(near(slope, 1.0f, 0.01f));
    const float sdr[3] = { 0.5f, 0.7f, 0.9f };
    float out[3];
    btbh_hdr_fold_pixel(sdr, 1.0f, out);
    assert(out[0] == sdr[0] && out[1] == sdr[1] && out[2] == sdr[2]);
}

/* AMD's RCAS on SDR values, written out with its peak of 1 (production_upscale_fsr_rcas.frag without BTBH_HDR_OUTPUT). */
static void sdr_rcas(const float taps[5][3], float out[3]) {
    float lobe = -1.0f;
    for (int channel = 0; channel < 3; ++channel) {
        const float b = taps[0][channel];
        const float d = taps[1][channel];
        const float e = taps[2][channel];
        const float f = taps[3][channel];
        const float h = taps[4][channel];
        const float minimum = fminf(fminf(b, d), fminf(f, h));
        const float maximum = fmaxf(fmaxf(b, d), fmaxf(f, h));
        const float hit_minimum = fminf(minimum, e) / fmaxf(4.0f * maximum, 1.0e-5f);
        const float hit_maximum = (1.0f - fmaxf(maximum, e)) / fminf(4.0f * minimum - 4.0f, -1.0e-5f);
        lobe = fmaxf(lobe, fmaxf(-hit_minimum, hit_maximum));
    }
    lobe = fmaxf(-0.1875f, fminf(lobe, 0.0f)) * exp2f(-0.2f);
    for (int channel = 0; channel < 3; ++channel) {
        const float sum = taps[0][channel] + taps[1][channel] + taps[3][channel] + taps[4][channel];
        out[channel] = btbh_hdr_saturate((lobe * sum + taps[2][channel]) / (4.0f * lobe + 1.0f));
    }
}

static void check_rcas(void) {
    const float peaks[4] = { 1.0f, powf(2.0f, 1.0f / 2.2f), powf(1000.0f / 203.0f, 1.0f / 2.2f), powf(10.0f, 1.0f / 2.2f) };
    uint32_t seed = 1u;
    uint32_t sharpened = 0u;
    uint32_t beside_highlights = 0u;
    for (uint32_t index = 0u; index < 200000u; ++index) {
        /* Codes of 8 bits, black and white among them often; every other set reaches past white in some taps. */
        float taps[5][3];
        float highest = 0.0f;
        float tops[3] = { 0.0f, 0.0f, 0.0f };
        const float peak = peaks[index % 4u];
        const int lifted = (index / 4u) % 2u == 1u && peak > 1.0f;
        for (int tap = 0; tap < 5; ++tap) {
            for (int channel = 0; channel < 3; ++channel) {
                seed = seed * 1664525u + 1013904223u;
                const uint32_t bits = seed >> 12;
                float value = (float)(bits & 0xffu) / 255.0f;
                value = (bits & 0x3f00u) == 0u ? 1.0f : ((bits & 0x3f00u) == 0x100u ? 0.0f : value);
                if (lifted && (bits & 0x3c000u) == 0u) {
                    value = 1.0f + (peak - 1.0f) * value;
                }
                taps[tap][channel] = value;
                highest = fmaxf(highest, value);
                tops[channel] = fmaxf(tops[channel], value);
            }
        }
        float out[3];
        btbh_hdr_rcas_pixel(taps, peak, out);
        if (highest <= 1.0f) {
            float expected[3];
            sdr_rcas(taps, expected);
            for (int channel = 0; channel < 3; ++channel) {
                assert(out[channel] == expected[channel]);
                sharpened += out[channel] != taps[2][channel] ? 1u : 0u;
            }
        } else {
            beside_highlights += 1u;
            for (int channel = 0; channel < 3; ++channel) {
                assert(out[channel] == taps[2][channel]);
            }
        }
        for (int channel = 0; channel < 3; ++channel) {
            assert(out[channel] >= 0.0f && out[channel] <= fmaxf(tops[channel], 1.0f));
        }
    }
    printf("rcas: %u values sharpened as in SDR, %u pixels beside a highlight as they were\n", sharpened,
        beside_highlights);
    assert(sharpened > 100000u && beside_highlights > 10000u);

    /* v2's lit window corner: white, two white neighbours and two dark ones. It became 282 of 255 at 400/800 nits. */
    const float corner[5][3] = {
        { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f },
        { 64.0f / 255.0f, 64.0f / 255.0f, 64.0f / 255.0f }, { 64.0f / 255.0f, 64.0f / 255.0f, 64.0f / 255.0f },
    };
    float out[3];
    btbh_hdr_rcas_pixel(corner, peaks[1], out);
    assert(out[0] == 1.0f && out[1] == 1.0f && out[2] == 1.0f);

    /* One tap, a neighbour and then the pixel itself, from 0.98 to 1.4 beside a dark one: no jump. */
    for (int place = 0; place < 2; ++place) {
        float before = 0.0f;
        float largest_step = 0.0f;
        for (int step = 0; step <= 42000; ++step) {
            const float value = 0.98f + 1.0e-5f * (float)step;
            float taps[5][3];
            for (int channel = 0; channel < 3; ++channel) {
                taps[0][channel] = place == 0 ? value : 0.8f;
                taps[1][channel] = 0.8f;
                taps[2][channel] = place == 0 ? 0.8f : value;
                taps[3][channel] = 0.8f;
                taps[4][channel] = 0.1f;
            }
            btbh_hdr_rcas_pixel(taps, peaks[2], out);
            assert(out[0] <= fmaxf(value, 1.0f));
            largest_step = step > 0 ? fmaxf(largest_step, fabsf(out[0] - before)) : 0.0f;
            before = out[0];
        }
        /* (A step of 1e-5 in a tap moves the pixel by a few times that where the lobe closes.) */
        printf("rcas: %s from 0.98 to 1.4 in steps of 1e-5: the pixel moves by up to %.1e a step\n",
            place == 0 ? "a neighbour" : "the pixel", (double)largest_step);
        assert(largest_step <= 5.0e-5f);
    }
}

static void check_halves(void) {
    const float values[] = { 0.0f, 1.0f, 0.5f, 2.0f, 0.333f, 65504.0f, 1.0e-6f, -1.5f };
    for (size_t index = 0u; index < sizeof(values) / sizeof(values[0]); ++index) {
        const float back = btbh_hdr_half_to_float(btbh_hdr_float_to_half(values[index]));
        assert(fabsf(back - values[index]) <= fabsf(values[index]) * 1.0e-3f + 1.0e-7f);
    }
    for (uint32_t bits = 0u; bits < 0x7c00u; bits += 7u) {
        const uint16_t half = (uint16_t)bits;
        assert(btbh_hdr_float_to_half(btbh_hdr_half_to_float(half)) == half);
    }
    assert(btbh_hdr_clamp_to_unorm8(-1.0f) == 0u);
    assert(btbh_hdr_clamp_to_unorm8(2.0f) == 255u);
    for (int value = 0; value < 256; ++value) {
        assert(btbh_hdr_clamp_to_unorm8((float)value / 255.0f) == (uint8_t)value);
    }
}

/* The knee and shoulder in use (btbh_hdr_resolve_tone): the defaults (8 times the knee since 0.21.0), the host's heat
   units, the debug switches winning; the reference's configs E, G and H (v2's grade, grey) in nits. */
static void check_tone(void) {
    float knee = 0.0f;
    float shoulder = 0.0f;
    btbh_hdr_resolve_tone(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &knee, &shoulder);
    assert(near(knee, 0.80f, 1.0e-3f) && near(shoulder, 8.0f * knee, 1.0e-5f));
    assert(BTBH_HDR_SHOULDER_SCALE == 8.0f && BTBH_GPU_HDR_DEFAULT_SHOULDER_SCALE == 8.0f);
    btbh_hdr_resolve_tone(BTBH_HDR_TONEMAP_ACES, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &knee, &shoulder);
    assert(near(knee, 0.4758f, 1.0e-3f) && near(shoulder, 8.0f * knee, 1.0e-5f));
    /* The host's knee in heat units; its shoulder, or 8 times its knee. */
    btbh_hdr_resolve_tone(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 1.0f, 0.0f, 0.0f, 1.6f, 0.0f, &knee, &shoulder);
    assert(knee == 1.6f && near(shoulder, 12.8f, 1.0e-5f));
    btbh_hdr_resolve_tone(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 1.0f, 0.0f, 0.0f, 1.6f, 6.4f, &knee, &shoulder);
    assert(knee == 1.6f && shoulder == 6.4f);
    btbh_hdr_resolve_tone(BTBH_HDR_TONEMAP_ACES, 1.0f, 0.0f, 0.0f, 0.0f, 3.0f, &knee, &shoulder);
    assert(near(knee, 0.4758f, 1.0e-3f) && shoulder == 3.0f);
    /* BTBH_GPU_HDR_KNEE (a curve output) and BTBH_GPU_HDR_SHOULDER (a multiple) win: the diagnosis's 0.9446 is heat 1.6
       for PBR Neutral. */
    btbh_hdr_resolve_tone(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 1.0f, 0.9446f, 4.0f, 0.5f, 2.0f, &knee, &shoulder);
    assert(near(knee, 1.6f, 2.0e-3f) && near(shoulder, 4.0f * knee, 1.0e-5f));
    btbh_hdr_resolve_tone(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 1.0f, 0.0f, 4.0f, 1.6f, 2.0f, &knee, &shoulder);
    assert(knee == 1.6f && near(shoulder, 6.4f, 1.0e-5f));
    btbh_hdr_resolve_tone(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 1.0f, 0.9446f, 0.0f, 0.5f, 2.0f, &knee, &shoulder);
    assert(near(knee, 1.6f, 2.0e-3f) && shoulder == 2.0f);
    /* The clamps; 0 stays the default. */
    assert(btbh_hdr_clamp_highlight(0.0f, BTBH_HDR_HIGHLIGHT_KNEE_MIN, BTBH_HDR_HIGHLIGHT_KNEE_MAX) == 0.0f);
    assert(btbh_hdr_clamp_highlight(0.01f, BTBH_HDR_HIGHLIGHT_KNEE_MIN, BTBH_HDR_HIGHLIGHT_KNEE_MAX) == 0.05f);
    assert(btbh_hdr_clamp_highlight(5000.0f, BTBH_HDR_HIGHLIGHT_KNEE_MIN, BTBH_HDR_HIGHLIGHT_KNEE_MAX) == 1000.0f);
    assert(btbh_hdr_clamp_highlight(1.0e9f, BTBH_HDR_HIGHLIGHT_SHOULDER_MIN, BTBH_HDR_HIGHLIGHT_SHOULDER_MAX) ==
        10000.0f);

    /* The reference's gain table, grey through v2's grade (nits = paper * the encoded HDR light). */
    const float heats[7] = { 2.0f, 3.0f, 4.0f, 6.0f, 10.0f, 16.0f, 32.0f };
    /* E: 250 / 800, knee 1.6, tau 6.4; G: 250 / 800, the default knee and shoulder (8 x 0.8); H: 300 / 900 (v2's
       Highlights cap P = 3 on a 1000 peak), knee 1.6, tau 6.4. */
    static const float want[3][7] = {
        { 252.0f, 275.0f, 318.0f, 426.0f, 598.0f, 709.0f, 776.0f },
        { 269.0f, 308.0f, 360.0f, 469.0f, 621.0f, 717.0f, 777.0f },
        { 303.0f, 327.0f, 374.0f, 493.0f, 680.0f, 801.0f, 874.0f },
    };
    const float papers[3] = { 250.0f, 250.0f, 300.0f };
    const float peaks[3] = { 800.0f, 800.0f, 900.0f };
    const float host_knees[3] = { 1.6f, 0.0f, 1.6f };
    const float host_shoulders[3] = { 6.4f, 0.0f, 6.4f };
    float largest_error = 0.0f;
    for (int config = 0; config < 3; ++config) {
        btbh_hdr_resolve_tone(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 1.0f, 0.0f, 0.0f, host_knees[config],
            host_shoulders[config], &knee, &shoulder);
        assert(near(shoulder, 6.4f, 1.0e-3f));
        const float ratio = peaks[config] / papers[config];
        for (int index = 0; index < 7; ++index) {
            const float grey[3] = { heats[index] / V2_EXPOSURE, heats[index] / V2_EXPOSURE, heats[index] / V2_EXPOSURE };
            float encoded[3];
            v2_sdr_encoded(grey, encoded);
            const float lifted = encoded[0] * powf(btbh_hdr_gain(heats[index], ratio, knee, shoulder), 1.0f / 2.2f);
            const float stored = btbh_hdr_half_to_float(btbh_hdr_float_to_half(lifted));
            const float nits = papers[config] * btbh_hdr_display_light(stored);
            largest_error = fmaxf(largest_error, fabsf(nits - want[config][index]));
        }
    }
    printf("tone: configs E, G, H against the reference within %.2f nits\n", (double)largest_error);
    assert(largest_error <= 1.0f);
}

/* The automatic peak: under Wine 1499 +- 2 (gamescope's fallback) is 800; else the report at most 1000, or 1000. */
static void check_auto_peak(void) {
    uint32_t source = 99u;
    assert(btbh_hdr_auto_peak(1499.0f, 203.0f, 1, 0.0f, &source) == 800.0f && source == BTBH_HDR_PEAK_WINE_FALLBACK);
    assert(btbh_hdr_auto_peak(1497.0f, 203.0f, 1, 0.0f, &source) == 800.0f && source == BTBH_HDR_PEAK_WINE_FALLBACK);
    assert(btbh_hdr_auto_peak(1501.0f, 400.0f, 1, 0.0f, &source) == 800.0f && source == BTBH_HDR_PEAK_WINE_FALLBACK);
    assert(btbh_hdr_auto_peak(1496.9f, 203.0f, 1, 0.0f, &source) == 1000.0f && source == BTBH_HDR_PEAK_REPORTED);
    assert(btbh_hdr_auto_peak(1501.1f, 203.0f, 1, 0.0f, &source) == 1000.0f && source == BTBH_HDR_PEAK_REPORTED);
    assert(btbh_hdr_auto_peak(1499.0f, 203.0f, 0, 0.0f, &source) == 1000.0f && source == BTBH_HDR_PEAK_REPORTED);
    assert(btbh_hdr_auto_peak(600.0f, 203.0f, 1, 0.0f, &source) == 600.0f && source == BTBH_HDR_PEAK_REPORTED);
    assert(btbh_hdr_auto_peak(1000.0f, 203.0f, 0, 0.0f, &source) == 1000.0f && source == BTBH_HDR_PEAK_REPORTED);
    assert(btbh_hdr_auto_peak(0.0f, 203.0f, 0, 0.0f, &source) == 1000.0f && source == BTBH_HDR_PEAK_DEFAULT);
    assert(btbh_hdr_auto_peak(150.0f, 203.0f, 1, 0.0f, &source) == 1000.0f && source == BTBH_HDR_PEAK_DEFAULT);
    /* Apple's EDR (relative luminance: a headroom, no peak in nits): the headroom times paper white, at most 1000,
       whatever is reported; a headroom of 1 or less, or NaN, falls through to the rules above. */
    assert(fabsf(btbh_hdr_auto_peak(0.0f, 203.0f, 0, 2.0f, &source) - 406.0f) < 1.0e-3f && source == BTBH_HDR_PEAK_EDR);
    assert(btbh_hdr_auto_peak(0.0f, 203.0f, 0, 1000.0f / 203.0f, &source) == 1000.0f && source == BTBH_HDR_PEAK_EDR);
    assert(btbh_hdr_auto_peak(0.0f, 203.0f, 0, 16.0f, &source) == 1000.0f && source == BTBH_HDR_PEAK_EDR);
    assert(fabsf(btbh_hdr_auto_peak(0.0f, 100.0f, 0, 3.0f, &source) - 300.0f) < 1.0e-3f && source == BTBH_HDR_PEAK_EDR);
    assert(btbh_hdr_auto_peak(0.0f, 203.0f, 0, 1.0f, &source) == 1000.0f && source == BTBH_HDR_PEAK_DEFAULT);
    assert(btbh_hdr_auto_peak(0.0f, 203.0f, 0, NAN, &source) == 1000.0f && source == BTBH_HDR_PEAK_DEFAULT);
    assert(BTBH_GPU_HDR_PEAK_EDR == 4 && BTBH_HDR_PEAK_EDR == 4u);
    assert(BTBH_GPU_HDR_AUTO_PEAK_CAP_NITS == BTBH_HDR_AUTO_PEAK_CAP_NITS);
    assert(BTBH_GPU_HDR_WINE_FALLBACK_PEAK_NITS == BTBH_HDR_WINE_FALLBACK_PEAK_NITS);
    assert(BTBH_GPU_HDR_GAMESCOPE_FALLBACK_PEAK_NITS == BTBH_HDR_GAMESCOPE_FALLBACK_PEAK_NITS);
    assert(BTBH_GPU_HDR_PEAK_SETTING == 0 && BTBH_GPU_HDR_PEAK_REPORTED == 1);
    assert(BTBH_GPU_HDR_PEAK_DEFAULT == 2 && BTBH_GPU_HDR_PEAK_WINE_FALLBACK == 3);
}

static float hsv_saturation(const float rgb[3]) {
    const float largest = fmaxf(rgb[0], fmaxf(rgb[1], rgb[2]));
    const float smallest = fminf(rgb[0], fminf(rgb[1], rgb[2]));
    return largest > 0.0f ? 1.0f - smallest / largest : 0.0f;
}

/* Highlight saturation, method A. */
static void check_saturation(void) {
    const float ratio = 1499.0f / 203.0f;
    float knee = 0.0f;
    float shoulder = 0.0f;
    /* Config A as the reference has it: phase 1's shoulder, 4 times the knee. */
    btbh_hdr_resolve_tone(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 1.0f, 0.0f, 4.0f, 0.0f, 0.0f, &knee, &shoulder);
    assert(near(knee, 0.8f, 1.0e-3f) && near(shoulder, 3.2f, 4.0e-3f));

    /* The weight: 0 at and below the knee, C1 there, toward sigma; finite for any heat. */
    assert(btbh_hdr_saturation_weight(knee, knee, shoulder, 1.0f) == 0.0f);
    assert(btbh_hdr_saturation_weight(0.1f, knee, shoulder, 1.0f) == 0.0f);
    assert(btbh_hdr_saturation_weight(knee + 1.0e-3f, knee, shoulder, 1.0f) / 1.0e-3f < 1.0e-3f);
    assert(near(btbh_hdr_saturation_weight(knee + shoulder, knee, shoulder, 0.6f), 0.3f, 1.0e-5f));
    assert(near(btbh_hdr_saturation_weight(INFINITY, knee, shoulder, 1.0f), 1.0f, 1.0e-6f));

    /* The reference's method A, desaturate-to-fit, config A (paper 203, peak 1499), v2's grade: nits per channel. */
    typedef struct Highlight {
        float colour[3];
        float heat;
        float nits[3];
    } Highlight;
    static const Highlight table[] = {
        { { 1.0f, 0.35f, 0.05f }, 2.0f, { 372.0f, 160.0f, 40.0f } },
        { { 1.0f, 0.35f, 0.05f }, 4.0f, { 1062.0f, 473.0f, 161.0f } },
        { { 1.0f, 0.35f, 0.05f }, 10.0f, { 1499.0f, 1109.0f, 925.0f } },
        { { 1.0f, 0.05f, 0.6f }, 2.0f, { 376.0f, 44.0f, 271.0f } },
        { { 1.0f, 0.05f, 0.6f }, 4.0f, { 1224.0f, 176.0f, 837.0f } },
        { { 1.0f, 0.05f, 0.6f }, 10.0f, { 1499.0f, 893.0f, 1247.0f } },
        { { 0.05f, 0.7f, 1.0f }, 2.0f, { 37.0f, 306.0f, 373.0f } },
        { { 0.05f, 0.7f, 1.0f }, 4.0f, { 153.0f, 816.0f, 1032.0f } },
        { { 0.05f, 0.7f, 1.0f }, 10.0f, { 955.0f, 1332.0f, 1499.0f } },
        { { 1.0f, 0.02f, 0.02f }, 2.0f, { 380.0f, 36.0f, 36.0f } },
        { { 1.0f, 0.02f, 0.02f }, 4.0f, { 1342.0f, 146.0f, 146.0f } },
        { { 1.0f, 0.02f, 0.02f }, 10.0f, { 1499.0f, 865.0f, 865.0f } },
    };
    float largest_error = 0.0f;
    for (size_t row = 0u; row < sizeof(table) / sizeof(table[0]); ++row) {
        float scene[3];
        for (int channel = 0; channel < 3; ++channel) {
            scene[channel] = table[row].colour[channel] * table[row].heat / V2_EXPOSURE;
        }
        float encoded[3];
        v2_sdr_encoded(scene, encoded);
        const float heat = btbh_hdr_heat(V2_EXPOSURE, scene[0], scene[1], scene[2]);
        assert(near(heat, table[row].heat, 1.0e-4f * table[row].heat));
        float chroma[3];
        btbh_hdr_scene_chroma(scene, V2_SATURATION, chroma);
        float out[3];
        btbh_hdr_highlight_pixel(encoded, heat, chroma, 1, ratio, knee, shoulder, 1.0f, out);
        float light[3];
        for (int channel = 0; channel < 3; ++channel) {
            light[channel] = btbh_hdr_display_light(out[channel]);
            largest_error = fmaxf(largest_error, fabsf(203.0f * light[channel] - table[row].nits[channel]));
            /* Fitted under P. */
            assert(light[channel] <= ratio * (1.0f + 1.0e-5f));
        }
        /* Brightness kept: the luminance is phase 1's (the SDR light's times the gain), fitted or not. */
        float phase1[3];
        btbh_hdr_highlight_pixel(encoded, heat, chroma, 1, ratio, knee, shoulder, 0.0f, phase1);
        float phase1_light[3];
        for (int channel = 0; channel < 3; ++channel) {
            phase1_light[channel] = btbh_hdr_display_light(phase1[channel]);
        }
        assert(near(btbh_hdr_luminance(light), btbh_hdr_luminance(phase1_light),
            2.0e-4f * btbh_hdr_luminance(phase1_light)));
        /* More saturated than phase 1 (the reference's HSV S column: heat 4 goes from 0.66 to 0.85-0.89). */
        assert(hsv_saturation(light) >= hsv_saturation(phase1_light) - 1.0e-4f);
        if (table[row].heat == 4.0f) {
            assert(hsv_saturation(phase1_light) < 0.70f && hsv_saturation(light) > 0.84f);
        }
    }
    printf("saturation: method A against the reference's table within %.2f nits\n", (double)largest_error);
    assert(largest_error <= 1.0f);

    /* sigma 0, and any pixel at or below the knee, is phase 1's lift exactly. */
    for (int index = 0; index < 400; ++index) {
        const float heat = (float)index * 0.05f;
        const float encoded[3] = { 0.9f, 0.5f, 0.2f };
        const float chroma[3] = { 1.0f, 0.1f, 0.0f };
        float out[3];
        btbh_hdr_highlight_pixel(encoded, heat, chroma, 1, ratio, knee, shoulder, 0.0f, out);
        const float lift = powf(btbh_hdr_gain(heat, ratio, knee, shoulder), 1.0f / 2.2f);
        for (int channel = 0; channel < 3; ++channel) {
            assert(out[channel] == encoded[channel] * lift);
        }
        if (heat <= knee) {
            btbh_hdr_highlight_pixel(encoded, heat, chroma, 1, ratio, knee, shoulder, 1.0f, out);
            for (int channel = 0; channel < 3; ++channel) {
                assert(out[channel] == encoded[channel]);
            }
        }
    }
    /* C1 at the knee: just above it the result moves by (step)^2, not (step). */
    {
        const float encoded[3] = { 1.0f, 0.62f, 0.31f };
        const float chroma[3] = { 1.0f, 0.2f, 0.0f };
        float at[3];
        float above[3];
        btbh_hdr_highlight_pixel(encoded, knee, chroma, 1, ratio, knee, shoulder, 1.0f, at);
        btbh_hdr_highlight_pixel(encoded, knee + 1.0e-2f, chroma, 1, ratio, knee, shoulder, 1.0f, above);
        for (int channel = 0; channel < 3; ++channel) {
            assert(fabsf(above[channel] - at[channel]) / 1.0e-2f < 0.02f);
        }
    }
    /* Review L2: a LUT that grades the hue-kept colour to near black. The weight fades under a colour luminance of
       BTBH_HDR_CHROMA_LUMINANCE_FLOOR (0.01), so the highlight keeps its SDR light instead of dimming toward black as it
       heats (0.21.0's first build tended to (1 - w) L_s there). A scene colour without a LUT never reaches the floor
       (pure blue's luminance is 0.0722), and (delta review D2) neither do a LUT's ordinary dark blues. */
    {
        const float sdr_light[3] = { 0.9f, 0.6f, 0.4f };
        const float black[3] = { 0.0f, 0.0f, 0.0f };
        float out[3];
        btbh_hdr_highlight_blend(sdr_light, black, 0.8f, out);
        assert(out[0] == sdr_light[0] && out[1] == sdr_light[1] && out[2] == sdr_light[2]);
        /* Half the floor: half the weight (the colour term is scale-free, so a 4 times brighter colour of the same hue
           at half the weight is the same blend). */
        const float dim[3] = { 0.016f, 0.0022f, 0.0f };
        const float bright[3] = { 0.064f, 0.0088f, 0.0f };
        assert(BTBH_HDR_CHROMA_LUMINANCE_FLOOR == 0.01f);
        assert(near(btbh_hdr_luminance(dim), 0.5f * BTBH_HDR_CHROMA_LUMINANCE_FLOOR, 2.0e-4f));
        float faded[3];
        float halved[3];
        btbh_hdr_highlight_blend(sdr_light, dim, 0.8f, faded);
        btbh_hdr_highlight_blend(sdr_light, bright, 0.8f * btbh_hdr_luminance(dim) / BTBH_HDR_CHROMA_LUMINANCE_FLOOR,
            halved);
        for (int channel = 0; channel < 3; ++channel) {
            assert(near(faded[channel], halved[channel], 1.0e-5f));
        }
        assert(near(btbh_hdr_luminance(faded), btbh_hdr_luminance(sdr_light), 1.0e-5f));
        /* The whole highlight with such a colour: the brightness phase 1 gives it, not darker. */
        const float encoded[3] = { 1.0f, 0.8f, 0.6f };
        const float heat = knee + 2.0f * shoulder;
        float with_black[3];
        float phase1[3];
        btbh_hdr_highlight_pixel(encoded, heat, black, 1, ratio, knee, shoulder, 1.0f, with_black);
        btbh_hdr_highlight_pixel(encoded, heat, black, 1, ratio, knee, shoulder, 0.0f, phase1);
        for (int channel = 0; channel < 3; ++channel) {
            assert(near(with_black[channel], phase1[channel], 1.0e-5f * (1.0f + phase1[channel])));
        }
        /* Delta review D2: a LUT that darkens deep blue (to 0.8, 0.7 and 0.5 of its encoding, the review's case: x0.88,
           x0.66 and x0.31 of the weight with a floor of 0.05) keeps the full weight. */
        const float encodings[3] = { 0.8f, 0.7f, 0.5f };
        for (int index = 0; index < 3; ++index) {
            const float deep[3] = { 0.0f, 0.0f, powf(encodings[index], 2.2f) };
            float graded_blue[3];
            btbh_hdr_highlight_blend(sdr_light, deep, 0.8f, graded_blue);
            const float deep_scale = 0.8f * btbh_hdr_luminance(sdr_light) / btbh_hdr_luminance(deep);
            for (int channel = 0; channel < 3; ++channel) {
                assert(near(graded_blue[channel], 0.2f * sdr_light[channel] + deep_scale * deep[channel],
                    1.0e-5f * (1.0f + graded_blue[channel])));
            }
        }
        /* Without a LUT the floor never acts: pure blue's colour keeps its full weight. */
        const float blue_scene[3] = { 0.0f, 0.0f, 5.0f };
        float blue[3];
        btbh_hdr_scene_chroma(blue_scene, 1.0f, blue);
        assert(btbh_hdr_luminance(blue) > BTBH_HDR_CHROMA_LUMINANCE_FLOOR);
        float full[3];
        btbh_hdr_highlight_blend(sdr_light, blue, 0.8f, full);
        const float scale = 0.8f * btbh_hdr_luminance(sdr_light) / btbh_hdr_luminance(blue);
        for (int channel = 0; channel < 3; ++channel) {
            assert(near(full[channel], 0.2f * sdr_light[channel] + scale * blue[channel], 1.0e-5f));
        }
    }
    /* The blend keeps the SDR light's luminance; the fit keeps luminance under P and brings the largest channel to P. */
    {
        const float sdr_light[3] = { 0.9f, 0.6f, 0.4f };
        const float chroma[3] = { 1.0f, 0.05f, 0.0f };
        float blended[3];
        btbh_hdr_highlight_blend(sdr_light, chroma, 0.7f, blended);
        assert(near(btbh_hdr_luminance(blended), btbh_hdr_luminance(sdr_light), 1.0e-5f));
        assert(blended[0] > 1.0f);
        float light[3] = { 6.0f, 0.5f, 0.2f };
        const float luminance = btbh_hdr_luminance(light);
        btbh_hdr_fit(light, 3.0f);
        assert(near(fmaxf(light[0], fmaxf(light[1], light[2])), 3.0f, 1.0e-5f));
        assert(near(btbh_hdr_luminance(light), luminance, 1.0e-5f));
        float grey_over[3] = { 5.0f, 4.0f, 4.0f };
        btbh_hdr_fit(grey_over, 3.0f);
        assert(near(grey_over[0], 3.0f, 1.0e-5f) && near(grey_over[1], 2.4f, 1.0e-5f));
        float under[3] = { 2.0f, 1.0f, 0.5f };
        btbh_hdr_fit(under, 3.0f);
        assert(under[0] == 2.0f && under[1] == 1.0f && under[2] == 0.5f);
    }
    /* The scene's hue-kept colour: the largest channel 1 at saturation 1, grey at 0, finite for infinite channels. */
    {
        const float scene[3] = { 4.0f, 2.0f, 1.0f };
        float chroma[3];
        btbh_hdr_scene_chroma(scene, 1.0f, chroma);
        assert(near(chroma[0], 1.0f, 1.0e-6f) && near(chroma[1], 0.5f, 1.0e-6f) && near(chroma[2], 0.25f, 1.0e-6f));
        btbh_hdr_scene_chroma(scene, 0.0f, chroma);
        assert(near(chroma[0], chroma[1], 1.0e-6f) && near(chroma[1], chroma[2], 1.0e-6f));
        const float hot[3] = { INFINITY, 1.0f, NAN };
        btbh_hdr_scene_chroma(hot, 1.06f, chroma);
        assert(isfinite(chroma[0]) && isfinite(chroma[1]) && isfinite(chroma[2]));
        const float black[3] = { 0.0f, 0.0f, 0.0f };
        btbh_hdr_scene_chroma(black, 1.0f, chroma);
        assert(chroma[0] == 0.0f && chroma[1] == 0.0f && chroma[2] == 0.0f);
    }
    /* Huge and infinite heat with saturation: finite, under P. */
    {
        const float encoded[3] = { 1.0f, 0.93f, 0.84f };
        const float chroma[3] = { 1.0f, 0.35f, 0.05f };
        const float huge[3] = { 1.0e10f, FLT_MAX, INFINITY };
        for (int index = 0; index < 3; ++index) {
            float out[3];
            btbh_hdr_highlight_pixel(encoded, huge[index], chroma, 1, ratio, knee, shoulder, 1.0f, out);
            for (int channel = 0; channel < 3; ++channel) {
                assert(isfinite(out[channel]) && btbh_hdr_display_light(out[channel]) <= ratio * (1.0f + 1.0e-5f));
            }
        }
    }
    /* The LUT pass's blend (btbh_hdr_lut_highlight): its grade as it is without a weight; with one, the output pass's
       linear_to_srgb of what it writes is the blend's encoding (the output pass then applies the gain and the fit), so
       with an identity table the LUT path is the output pass's own blend. */
    {
        const float graded[3] = { 0.85f, 0.42f, 0.0005f };
        const float chroma[3] = { 1.0f, 0.3f, 0.02f };
        float out[3];
        btbh_hdr_lut_highlight(graded, chroma, 0.0f, out);
        assert(out[0] == graded[0] && out[1] == graded[1] && out[2] == graded[2]);
        btbh_hdr_lut_highlight(graded, chroma, 0.6f, out);
        float light[3];
        for (int channel = 0; channel < 3; ++channel) {
            light[channel] = btbh_hdr_display_light(btbh_hdr_linear_to_srgb(btbh_hdr_saturate(graded[channel])));
        }
        float blended[3];
        btbh_hdr_highlight_blend(light, chroma, 0.6f, blended);
        for (int channel = 0; channel < 3; ++channel) {
            const float back = btbh_hdr_display_light(btbh_hdr_linear_to_srgb(out[channel]));
            assert(near(back, blended[channel], 1.0e-5f * (1.0f + blended[channel])));
        }
        /* The output pass on it (no blend there) equals the output pass blending the SDR light itself. */
        const float heat = knee + shoulder;
        const float weight = btbh_hdr_saturation_weight(heat, knee, shoulder, 0.6f);
        btbh_hdr_lut_highlight(graded, chroma, weight, out);
        float lut_encoded[3];
        float sdr_encoded[3];
        for (int channel = 0; channel < 3; ++channel) {
            lut_encoded[channel] = btbh_hdr_linear_to_srgb(out[channel]);
            sdr_encoded[channel] = btbh_hdr_linear_to_srgb(btbh_hdr_saturate(graded[channel]));
        }
        float via_lut[3];
        float direct[3];
        btbh_hdr_highlight_pixel(lut_encoded, heat, chroma, 0, ratio, knee, shoulder, 0.6f, via_lut);
        btbh_hdr_highlight_pixel(sdr_encoded, heat, chroma, 1, ratio, knee, shoulder, 0.6f, direct);
        for (int channel = 0; channel < 3; ++channel) {
            assert(near(via_lut[channel], direct[channel], 1.0e-5f * (1.0f + direct[channel])));
        }
        /* The inverse encoding round-trips at and above 0. */
        for (int index = 0; index <= 300; ++index) {
            const float v = (float)index / 100.0f;
            assert(near(btbh_hdr_linear_to_srgb(btbh_hdr_srgb_to_linear(v)), v, 2.0e-6f * (1.0f + v)));
        }
    }
}

static void check_layout(void) {
#if UINTPTR_MAX == 0xffffffffffffffffu
    assert(sizeof(BTBHGPUWindowHDRSettings) == 32u);
    assert(offsetof(BTBHGPUWindowHDRSettings, mode) == 0u);
    assert(offsetof(BTBHGPUWindowHDRSettings, composition) == 1u);
    assert(offsetof(BTBHGPUWindowHDRSettings, flags) == 2u);
    assert(offsetof(BTBHGPUWindowHDRSettings, paper_white_nits) == 4u);
    assert(offsetof(BTBHGPUWindowHDRSettings, peak_nits) == 8u);
    /* 0.21.0: the highlight controls in what were the first three reserved words. */
    assert(offsetof(BTBHGPUWindowHDRSettings, highlight_knee) == 12u);
    assert(offsetof(BTBHGPUWindowHDRSettings, highlight_shoulder) == 16u);
    assert(offsetof(BTBHGPUWindowHDRSettings, highlight_saturation) == 20u);
    assert(offsetof(BTBHGPUWindowHDRSettings, reserved) == 24u);
    assert(sizeof(((BTBHGPUWindowHDRSettings *)0)->reserved) == 8u);
    assert(sizeof(BTBHGPUWindowHDRState) == 224u);
    assert(offsetof(BTBHGPUWindowHDRState, serial) == 0u);
    assert(offsetof(BTBHGPUWindowHDRState, composition) == 4u);
    assert(offsetof(BTBHGPUWindowHDRState, swapchain_format) == 8u);
    assert(offsetof(BTBHGPUWindowHDRState, frame_format) == 12u);
    assert(offsetof(BTBHGPUWindowHDRState, target_format) == 16u);
    assert(offsetof(BTBHGPUWindowHDRState, mode) == 20u);
    assert(offsetof(BTBHGPUWindowHDRState, active) == 21u);
    assert(offsetof(BTBHGPUWindowHDRState, available) == 22u);
    assert(offsetof(BTBHGPUWindowHDRState, os_hdr_enabled) == 23u);
    assert(offsetof(BTBHGPUWindowHDRState, supported) == 24u);
    assert(offsetof(BTBHGPUWindowHDRState, under_wine) == 28u);
    assert(offsetof(BTBHGPUWindowHDRState, relative_luminance) == 29u);
    assert(offsetof(BTBHGPUWindowHDRState, metadata_set) == 30u);
    assert(offsetof(BTBHGPUWindowHDRState, fallback) == 31u);
    assert(offsetof(BTBHGPUWindowHDRState, sdr_white_level) == 32u);
    assert(offsetof(BTBHGPUWindowHDRState, hdr_headroom) == 36u);
    assert(offsetof(BTBHGPUWindowHDRState, display_sdr_white_nits) == 40u);
    assert(offsetof(BTBHGPUWindowHDRState, display_peak_nits) == 44u);
    assert(offsetof(BTBHGPUWindowHDRState, paper_white_nits) == 48u);
    assert(offsetof(BTBHGPUWindowHDRState, peak_nits) == 52u);
    assert(offsetof(BTBHGPUWindowHDRState, highlight_ratio) == 56u);
    assert(offsetof(BTBHGPUWindowHDRState, switch_count) == 60u);
    assert(offsetof(BTBHGPUWindowHDRState, last_switch_milliseconds) == 64u);
    assert(offsetof(BTBHGPUWindowHDRState, display_id) == 72u);
    /* 0.19.1: change_cause and overrides in what was the first reserved word; the state keeps its 224 bytes. */
    assert(offsetof(BTBHGPUWindowHDRState, change_cause) == 76u);
    assert(offsetof(BTBHGPUWindowHDRState, overrides) == 77u);
    /* 0.21.0: peak_source in what was change_reserved[0]; the highlight controls in use in the first three reserved
       words. */
    assert(offsetof(BTBHGPUWindowHDRState, peak_source) == 78u);
    assert(offsetof(BTBHGPUWindowHDRState, change_reserved) == 79u);
    assert(sizeof(((BTBHGPUWindowHDRState *)0)->change_reserved) == 1u);
    assert(offsetof(BTBHGPUWindowHDRState, highlight_knee) == 80u);
    assert(offsetof(BTBHGPUWindowHDRState, highlight_shoulder) == 84u);
    assert(offsetof(BTBHGPUWindowHDRState, highlight_saturation) == 88u);
    assert(offsetof(BTBHGPUWindowHDRState, reserved) == 92u);
    assert(sizeof(((BTBHGPUWindowHDRState *)0)->reserved) == 4u);
    assert(offsetof(BTBHGPUWindowHDRState, message) == 96u);
    /* 0.19.1: btbh_gpu_texture_info's struct. */
    assert(sizeof(BTBHGPUTextureInfo) == 32u);
    assert(offsetof(BTBHGPUTextureInfo, width) == 0u);
    assert(offsetof(BTBHGPUTextureInfo, height) == 4u);
    assert(offsetof(BTBHGPUTextureInfo, layer_count) == 8u);
    assert(offsetof(BTBHGPUTextureInfo, mip_count) == 12u);
    assert(offsetof(BTBHGPUTextureInfo, format) == 16u);
    assert(offsetof(BTBHGPUTextureInfo, flags) == 20u);
    assert(offsetof(BTBHGPUTextureInfo, reserved) == 24u);
    assert(sizeof(BTBHGPUPlatformSnapshot) == 56u);
    assert(offsetof(BTBHGPUPlatformSnapshot, hdr_changed) == 47u);
    assert(offsetof(BTBHGPUPlatformSnapshot, reserved) == 48u);
#endif
    assert(BTBH_GPU_SWAPCHAIN_HDR10_ST2084 == 2);
    assert(BTBH_GPU_SWAPCHAIN_HDR_EXTENDED_LINEAR == 3);
    assert(BTBH_GPU_HDR_MODE_FORCE == 2);
    assert(BTBH_GPU_HDR_FALLBACK_PENDING == 5);
    assert(BTBH_GPU_HDR_CAUSE_CLAIM == 0 && BTBH_GPU_HDR_CAUSE_HOST == 1 && BTBH_GPU_HDR_CAUSE_SYSTEM == 2);
    assert(BTBH_GPU_HDR_CAUSE_FALLBACK == 3 && BTBH_GPU_HDR_CAUSE_RECHECK == 4);
    assert(BTBH_GPU_HDR_OVERRIDE_MODE == 1u && BTBH_GPU_HDR_OVERRIDE_NITS == 2u);
    assert(BTBH_GPU_HDR_OVERRIDE_SIMULATE == 4u && BTBH_GPU_HDR_OVERRIDE_TONE == 8u);
#if !defined(BTBH_GPU_HAS_HDR_CHANGE_CAUSE)
#error "BTBH_GPU_HAS_HDR_CHANGE_CAUSE"
#endif
#if !defined(BTBH_GPU_HAS_HDR_HIGHLIGHT_CONTROLS)
#error "BTBH_GPU_HAS_HDR_HIGHLIGHT_CONTROLS"
#endif
}

int main(void) {
    check_gain();
    check_knee();
    check_pq();
    check_encode();
    check_fold();
    check_rcas();
    check_halves();
    check_tone();
    check_auto_peak();
    check_saturation();
    check_layout();
    printf("hdr test passed\n");
    return 0;
}
