#ifndef BTBH_GPU_HDR_H
#define BTBH_GPU_HDR_H

/* HDR output's curves on the CPU (RFC 0017, since 0.17.0): the reference the shaders (production_hdr.hlsli,
   production_hdr_encode.frag, production_hdr_fold.frag, and since 0.21.0 the LUT pass's HDR blend) follow, used by the
   renderer (the knee and shoulder, the automatic peak, the encoded clear colour, the read-backs) and by the tests.
   Phase 2 (0.21.0) adds the host's highlight controls (btbh_hdr_resolve_tone), the automatic peak's caps
   (btbh_hdr_auto_peak) and highlight saturation, "method A" (btbh_hdr_highlight_pixel, btbh_hdr_lut_highlight).
   Header only, no SDL. */

#include <math.h>
#include <stdint.h>
#include <string.h>

/* The display's decode of sRGB-encoded SDR values: what a typical SDR TV or monitor does (RFC 0017, decision 6). */
#define BTBH_HDR_DISPLAY_GAMMA 2.2f
/* The knee: where the bare SDR curve (on grey, exposure 1, no grading) reaches this output. PBR Neutral's is its own
   shoulder start (production_tonemap.hlsli: 0.8 - 0.04). */
#define BTBH_HDR_KNEE_OUTPUT 0.6f
#define BTBH_HDR_KNEE_OUTPUT_PBR_NEUTRAL 0.76f
/* The default shoulder's width over the knee: tau = BTBH_HDR_SHOULDER_SCALE * m_k (8 since 0.21.0, RFC 0017 phase 2;
   4 in 0.17.0 to 0.20.x). The public BTBH_GPU_HDR_DEFAULT_SHOULDER_SCALE. */
#define BTBH_HDR_SHOULDER_SCALE 8.0f
/* A host's highlight knee and shoulder (BTBHGPUWindowHDRSettings, heat units) are clamped to these. */
#define BTBH_HDR_HIGHLIGHT_KNEE_MIN 0.05f
#define BTBH_HDR_HIGHLIGHT_KNEE_MAX 1000.0f
#define BTBH_HDR_HIGHLIGHT_SHOULDER_MIN 0.05f
#define BTBH_HDR_HIGHLIGHT_SHOULDER_MAX 10000.0f
/* The automatic peak (peak_nits 0): the reported peak, at most the cap; under Wine a reported peak within the tolerance
   of gamescope's EDID fallback gives the Wine fallback. The public BTBH_GPU_HDR_*_PEAK_NITS. */
#define BTBH_HDR_AUTO_PEAK_CAP_NITS 1000.0f
#define BTBH_HDR_DEFAULT_PEAK_NITS 1000.0f
#define BTBH_HDR_GAMESCOPE_FALLBACK_PEAK_NITS 1499.0f
#define BTBH_HDR_GAMESCOPE_FALLBACK_TOLERANCE_NITS 2.0f
#define BTBH_HDR_WINE_FALLBACK_PEAK_NITS 800.0f
/* BTBHGPUHDRPeakSource's values. */
#define BTBH_HDR_PEAK_SETTING 0u
#define BTBH_HDR_PEAK_REPORTED 1u
#define BTBH_HDR_PEAK_DEFAULT 2u
#define BTBH_HDR_PEAK_WINE_FALLBACK 3u
#define BTBH_HDR_PEAK_EDR 4u
/* The fold of an HDR capture into an SDR target: display light above it is compressed under 1. */
#define BTBH_HDR_FOLD_KNEE 0.6f
/* BT.2100 PQ. */
#define BTBH_HDR_PQ_M1 0.1593017578125f
#define BTBH_HDR_PQ_M2 78.84375f
#define BTBH_HDR_PQ_C1 0.8359375f
#define BTBH_HDR_PQ_C2 18.8515625f
#define BTBH_HDR_PQ_C3 18.6875f
/* scRGB's 1.0. */
#define BTBH_HDR_SCRGB_NITS 80.0f

/* The tone mappers' numbers (BTBHGPUScenePost.tonemap_mode). */
#define BTBH_HDR_TONEMAP_REINHARD 0u
#define BTBH_HDR_TONEMAP_PBR_NEUTRAL 1u
#define BTBH_HDR_TONEMAP_ACES 2u

static inline float btbh_hdr_saturate(float value)
{
    return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}

/* The bare SDR curve on grey x (exposure applied, no grading), as production_tonemap.hlsli computes it, saturated as
   btbh_apply_color_adjustment saturates it. RFC 0036 (since 0.44.0): `start` above 0 is PBR Neutral's compression
   start in place of its 0.76 (the cel look's tone_shoulder_start); 0, and the other tone mappers, as before. */
static inline float btbh_hdr_tone_curve_start(uint32_t tonemap_mode, float white_point, float x, float start)
{
    x = x > 0.0f ? x : 0.0f;
    if (tonemap_mode == BTBH_HDR_TONEMAP_PBR_NEUTRAL) {
        const float start_compression = start > 0.0f ? start : 0.8f - 0.04f;
        const float offset = x < 0.08f ? x - 6.25f * x * x : 0.04f;
        const float peak = x - offset;
        if (peak < start_compression) {
            return btbh_hdr_saturate(peak);
        }
        const float shoulder = 1.0f - start_compression;
        return btbh_hdr_saturate(1.0f - shoulder * shoulder / (peak + shoulder - start_compression));
    }
    if (tonemap_mode == BTBH_HDR_TONEMAP_ACES) {
        return btbh_hdr_saturate((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f));
    }
    const float white_squared = white_point * white_point;
    if (!(white_squared > 0.0f)) {
        return btbh_hdr_saturate(x / (1.0f + x));
    }
    return btbh_hdr_saturate((white_squared * x + x * x) / (white_squared * x + white_squared));
}

static inline float btbh_hdr_tone_curve(uint32_t tonemap_mode, float white_point, float x)
{
    return btbh_hdr_tone_curve_start(tonemap_mode, white_point, x, 0.0f);
}

/* The knee's output k for a tone mapper (knee_override > 0 replaces it: BTBH_GPU_HDR_KNEE). RFC 0036: PBR Neutral's is
   its compression start, `start` when above 0 (the cel look's shoulder: the knee follows it). */
static inline float btbh_hdr_knee_output_start(uint32_t tonemap_mode, float knee_override, float start)
{
    if (knee_override > 0.0f && knee_override < 1.0f) {
        return knee_override;
    }
    if (tonemap_mode == BTBH_HDR_TONEMAP_PBR_NEUTRAL) {
        return start > 0.0f ? start : BTBH_HDR_KNEE_OUTPUT_PBR_NEUTRAL;
    }
    return BTBH_HDR_KNEE_OUTPUT;
}

static inline float btbh_hdr_knee_output(uint32_t tonemap_mode, float knee_override)
{
    return btbh_hdr_knee_output_start(tonemap_mode, knee_override, 0.0f);
}

/* m_k: the scene value (exposed, grey) where the bare SDR curve (with PBR Neutral's `start`, 0 its own) reaches k, by
   bisection. */
static inline float btbh_hdr_knee_input_start(uint32_t tonemap_mode, float white_point, float knee_output, float start)
{
    float low = 0.0f;
    float high = 1024.0f;
    if (btbh_hdr_tone_curve_start(tonemap_mode, white_point, high, start) < knee_output) {
        return high;
    }
    for (int step = 0; step < 64; ++step) {
        const float middle = 0.5f * (low + high);
        if (btbh_hdr_tone_curve_start(tonemap_mode, white_point, middle, start) < knee_output) {
            low = middle;
        } else {
            high = middle;
        }
    }
    return high;
}

static inline float btbh_hdr_knee_input(uint32_t tonemap_mode, float white_point, float knee_output)
{
    return btbh_hdr_knee_input_start(tonemap_mode, white_point, knee_output, 0.0f);
}

/* The largest finite half: the heat is kept below it (the LUT pass carries it in RGBA16F alpha). */
#define BTBH_HDR_HEAT_MAX 65504.0f
/* Past this the gain is the ratio to float precision; t is clamped here, so that t * t never overflows. */
#define BTBH_HDR_GAIN_T_MAX 1.0e4f

/* The scene's heat: exposure times its largest channel, 0 to BTBH_HDR_HEAT_MAX (production_hdr.hlsli's
   btbh_hdr_heat). */
static inline float btbh_hdr_heat(float exposure, float red, float green, float blue)
{
    float largest = red > green ? red : green;
    largest = largest > blue ? largest : blue;
    const float heat = exposure * largest;
    return heat > 0.0f ? (heat < BTBH_HDR_HEAT_MAX ? heat : BTBH_HDR_HEAT_MAX) : 0.0f;
}

/* The highlight gain: 1 at and below the knee m_k (and C1 there), rising monotonically toward ratio (peak over paper
   white). heat: exposure * the scene's largest channel. Finite for any heat, infinity included. */
static inline float btbh_hdr_gain(float heat, float ratio, float knee_input, float shoulder)
{
    const float over = heat - knee_input;
    float t = over > 0.0f ? over / (shoulder > 1.0e-6f ? shoulder : 1.0e-6f) : 0.0f;
    t = t < BTBH_HDR_GAIN_T_MAX ? t : BTBH_HDR_GAIN_T_MAX;
    const float t2 = t * t;
    return 1.0f + (ratio - 1.0f) * (t2 / (1.0f + t2));
}

/* The SDR output pass's encoding (production_post.frag.hlsl's linear_to_srgb: a pure 1/2.4 power, no linear toe). */
static inline float btbh_hdr_linear_to_srgb(float value)
{
    const float encoded = 1.055f * powf(value > 0.0f ? value : 0.0f, 0.416666667f) - 0.055f;
    return encoded > 0.0f ? encoded : 0.0f;
}

/* An encoded value in display light: gamma 2.2, extended above 1. */
static inline float btbh_hdr_display_light(float encoded)
{
    return powf(encoded > 0.0f ? encoded : 0.0f, BTBH_HDR_DISPLAY_GAMMA);
}

static inline float btbh_hdr_display_encode(float light)
{
    return powf(light > 0.0f ? light : 0.0f, 1.0f / BTBH_HDR_DISPLAY_GAMMA);
}

/* The inverse of btbh_hdr_linear_to_srgb for an encoded value at or above 0, extended above 1: what the LUT pass writes
   so that the output pass's linear_to_srgb gives that encoded value back. */
static inline float btbh_hdr_srgb_to_linear(float encoded)
{
    return powf(((encoded > 0.0f ? encoded : 0.0f) + 0.055f) / 1.055f, 2.4f);
}

/* ---- Phase 2 (0.21.0, RFC 0017): the highlight controls, the automatic peak, highlight saturation ---------------- */

/* A host's highlight control (finite, at or above 0; set_hdr refuses others): 0 stays 0 (the default), else clamped to
   minimum..maximum. */
static inline float btbh_hdr_clamp_highlight(float value, float minimum, float maximum)
{
    if (!(value > 0.0f)) {
        return 0.0f;
    }
    return value < minimum ? minimum : (value > maximum ? maximum : value);
}

/* The knee m_k (heat: exposure times the scene's largest channel) and the shoulder tau in use.
   - knee: knee_override (BTBH_GPU_HDR_KNEE, a curve output 0 < k < 1) wins, found on the tone mapper's bare curve; else
     host_knee (the settings' highlight_knee, clamped) when above 0; else the tone mapper's own knee (k = 0.6, or 0.76 for
     PBR Neutral).
   - shoulder: shoulder_override (BTBH_GPU_HDR_SHOULDER, a multiple of the knee) wins; else host_shoulder (the settings'
     highlight_shoulder, clamped) when above 0; else BTBH_HDR_SHOULDER_SCALE times the knee in use.
   RFC 0036 (since 0.44.0): with PBR Neutral, `start` above 0 is the frame's compression start (the cel look's
   tone_shoulder_start), which the curve and the tone mapper's own knee follow; btbh_hdr_resolve_tone passes 0. */
static inline void btbh_hdr_resolve_tone_start(
    uint32_t tonemap_mode,
    float white_point,
    float start,
    float knee_override,
    float shoulder_override,
    float host_knee,
    float host_shoulder,
    float *knee,
    float *shoulder
)
{
    float knee_input;
    if (knee_override > 0.0f && knee_override < 1.0f) {
        knee_input = btbh_hdr_knee_input_start(tonemap_mode, white_point, knee_override, start);
    } else if (host_knee > 0.0f) {
        knee_input = host_knee;
    } else {
        knee_input = btbh_hdr_knee_input_start(tonemap_mode, white_point,
            btbh_hdr_knee_output_start(tonemap_mode, 0.0f, start), start);
    }
    float tau;
    if (shoulder_override > 0.0f) {
        tau = shoulder_override * knee_input;
    } else if (host_shoulder > 0.0f) {
        tau = host_shoulder;
    } else {
        tau = BTBH_HDR_SHOULDER_SCALE * knee_input;
    }
    *knee = knee_input;
    *shoulder = tau;
}

static inline void btbh_hdr_resolve_tone(
    uint32_t tonemap_mode,
    float white_point,
    float knee_override,
    float shoulder_override,
    float host_knee,
    float host_shoulder,
    float *knee,
    float *shoulder
)
{
    btbh_hdr_resolve_tone_start(tonemap_mode, white_point, 0.0f, knee_override, shoulder_override, host_knee,
        host_shoulder, knee, shoulder);
}

/* The automatic peak (the settings' peak_nits 0) from the display's reported peak (display_peak_nits; 0 when none):
   - edr_headroom: on Apple (relative luminance) the EDR headroom SDL reports, 0 elsewhere. SDL gives no peak in nits
     there, only how far above the system's SDR white the display goes, and paper white is that SDR white: with a
     headroom above 1 the peak is headroom times paper white, at most 1000 (BTBH_HDR_PEAK_EDR).
   - Under Wine a report within 2 nits of 1499 is gamescope's EDID fallback (the display gave none; the TV is told
     799): 800.
   - Else a report above paper white, at most 1000. Else 1000.
   *source: a BTBH_HDR_PEAK_* value. */
static inline float btbh_hdr_auto_peak(float reported, float paper_white, int under_wine, float edr_headroom,
    uint32_t *source)
{
    if (edr_headroom > 1.0f) {
        const float edr_peak = edr_headroom * paper_white;
        *source = BTBH_HDR_PEAK_EDR;
        return edr_peak < BTBH_HDR_AUTO_PEAK_CAP_NITS ? edr_peak : BTBH_HDR_AUTO_PEAK_CAP_NITS;
    }
    const float distance = reported - BTBH_HDR_GAMESCOPE_FALLBACK_PEAK_NITS;
    if (under_wine && distance <= BTBH_HDR_GAMESCOPE_FALLBACK_TOLERANCE_NITS &&
        distance >= -BTBH_HDR_GAMESCOPE_FALLBACK_TOLERANCE_NITS) {
        *source = BTBH_HDR_PEAK_WINE_FALLBACK;
        return BTBH_HDR_WINE_FALLBACK_PEAK_NITS;
    }
    if (reported > paper_white) {
        *source = BTBH_HDR_PEAK_REPORTED;
        return reported < BTBH_HDR_AUTO_PEAK_CAP_NITS ? reported : BTBH_HDR_AUTO_PEAK_CAP_NITS;
    }
    *source = BTBH_HDR_PEAK_DEFAULT;
    return BTBH_HDR_DEFAULT_PEAK_NITS;
}

static inline float btbh_hdr_luminance(const float rgb[3])
{
    return 0.2126f * rgb[0] + 0.7152f * rgb[1] + 0.0722f * rgb[2];
}

/* Highlight saturation's weight: sigma * t^2 / (1 + t^2) on the gain's own t, so 0 at and below the knee (C1 there),
   growing as the gain does, toward sigma. Finite for any heat. */
static inline float btbh_hdr_saturation_weight(float heat, float knee_input, float shoulder, float sigma)
{
    const float over = heat - knee_input;
    float t = over > 0.0f ? over / (shoulder > 1.0e-6f ? shoulder : 1.0e-6f) : 0.0f;
    t = t < BTBH_HDR_GAIN_T_MAX ? t : BTBH_HDR_GAIN_T_MAX;
    const float t2 = t * t;
    return sigma * (t2 / (1.0f + t2));
}

/* The hue-kept scene colour: the scene value (before or after exposure: it cancels) over its largest channel, the
   host's saturation applied about its luminance, clipped at 0. Channels are kept to the largest half first (the shaders
   read an RGBA16F scene). Black for a black scene. */
static inline void btbh_hdr_scene_chroma(const float scene[3], float saturation, float out[3])
{
    float positive[3];
    float largest = 0.0f;
    for (int channel = 0; channel < 3; ++channel) {
        const float value = scene[channel] > 0.0f ? scene[channel] : 0.0f;
        positive[channel] = value < BTBH_HDR_HEAT_MAX ? value : BTBH_HDR_HEAT_MAX;
        largest = positive[channel] > largest ? positive[channel] : largest;
    }
    const float scale = 1.0f / (largest > 1.0e-20f ? largest : 1.0e-20f);
    for (int channel = 0; channel < 3; ++channel) {
        positive[channel] *= scale;
    }
    const float luminance = btbh_hdr_luminance(positive);
    for (int channel = 0; channel < 3; ++channel) {
        const float value = luminance + (positive[channel] - luminance) * saturation;
        out[channel] = value > 0.0f ? value : 0.0f;
    }
}

/* Below this luminance the hue-kept colour has no colour to give (a LUT that grades it to near black): the blend's
   weight fades to 0 under it, so the highlight keeps its SDR colour instead of dimming. About 14 % of pure blue's
   luminance (0.0722, the least a colour without a LUT has), so a LUT's ordinary dark blues keep their weight (0.01 since
   the delta review; it was 0.05, which faded them). */
#define BTBH_HDR_CHROMA_LUMINANCE_FLOOR 0.01f

/* Y_s u: the SDR light (display light, 1 = paper white) blended toward the hue-kept colour at the SDR light's
   luminance, by the weight: (1 - w) L_s + w Y_s c / Y(c). Its luminance is the SDR light's; a channel can pass 1. The
   weight is scaled by saturate(Y(c) / BTBH_HDR_CHROMA_LUMINANCE_FLOOR). */
static inline void btbh_hdr_highlight_blend(const float sdr_light[3], const float chroma[3], float weight, float out[3])
{
    const float sdr_luminance = btbh_hdr_luminance(sdr_light);
    const float chroma_luminance = btbh_hdr_luminance(chroma);
    weight *= btbh_hdr_saturate(chroma_luminance / BTBH_HDR_CHROMA_LUMINANCE_FLOOR);
    const float scale = weight * sdr_luminance / (chroma_luminance > 1.0e-6f ? chroma_luminance : 1.0e-6f);
    for (int channel = 0; channel < 3; ++channel) {
        out[channel] = (1.0f - weight) * sdr_light[channel] + scale * chroma[channel];
    }
}

/* Desaturate to fit: light whose largest channel passes the ratio P keeps its luminance and moves toward its grey until
   the largest channel is P (L = Y + a (L - Y), a = (P - Y) / (max - Y)); when even its grey would pass P, it is scaled
   under P instead. */
static inline void btbh_hdr_fit(float light[3], float ratio)
{
    float largest = light[0] > light[1] ? light[0] : light[1];
    largest = largest > light[2] ? largest : light[2];
    if (!(largest > ratio)) {
        return;
    }
    const float luminance = btbh_hdr_luminance(light);
    if (luminance < ratio) {
        const float amount = (ratio - luminance) / (largest - luminance);
        for (int channel = 0; channel < 3; ++channel) {
            light[channel] = luminance + (light[channel] - luminance) * amount;
        }
    } else {
        const float scale = ratio / largest;
        for (int channel = 0; channel < 3; ++channel) {
            light[channel] *= scale;
        }
    }
}

/* The output pass's HDR value (production_hdr.hlsli's btbh_hdr_highlight): encoded is the SDR result before the lift
   (linear_to_srgb of the tone map; with the LUT pass's grade, of what that pass wrote, Y_s u when it blended). With no
   saturation weight (sigma 0, or at and below the knee) it is phase 1's lift, encoded * g^(1/2.2). Otherwise, in
   display light: blended (when `blend`, the output pass blends toward the scene's hue-kept colour, `chroma`; with the
   LUT pass's grade that pass did), times the gain, fitted under P, encoded back. */
static inline void btbh_hdr_highlight_pixel(
    const float encoded[3],
    float heat,
    const float chroma[3],
    int blend,
    float ratio,
    float knee_input,
    float shoulder,
    float sigma,
    float out[3]
)
{
    const float gain = btbh_hdr_gain(heat, ratio, knee_input, shoulder);
    const float weight = btbh_hdr_saturation_weight(heat, knee_input, shoulder, sigma);
    if (!(weight > 0.0f)) {
        const float lift = powf(gain, 1.0f / BTBH_HDR_DISPLAY_GAMMA);
        for (int channel = 0; channel < 3; ++channel) {
            out[channel] = encoded[channel] * lift;
        }
        return;
    }
    float light[3];
    for (int channel = 0; channel < 3; ++channel) {
        light[channel] = btbh_hdr_display_light(encoded[channel]);
    }
    if (blend) {
        float blended[3];
        btbh_hdr_highlight_blend(light, chroma, weight, blended);
        memcpy(light, blended, sizeof(light));
    }
    for (int channel = 0; channel < 3; ++channel) {
        light[channel] *= gain;
    }
    btbh_hdr_fit(light, ratio);
    for (int channel = 0; channel < 3; ++channel) {
        out[channel] = btbh_hdr_display_encode(light[channel]);
    }
}

/* The LUT pass's HDR value (production_lut.frag.hlsl with BTBH_HDR_OUTPUT): graded is its SDR grade (the table's
   linear output, 0-1), graded_chroma the hue-kept scene colour through the same table (a second sample). With a weight
   above 0 it writes Y_s u in the output pass's input units: the value whose linear_to_srgb, decoded with gamma 2.2, is
   the blend of the SDR light (the output pass's linear_to_srgb of the grade) toward the graded colour. Without, the
   grade as phase 1 wrote it. */
static inline void btbh_hdr_lut_highlight(const float graded[3], const float graded_chroma[3], float weight, float out[3])
{
    if (!(weight > 0.0f)) {
        memcpy(out, graded, sizeof(float) * 3u);
        return;
    }
    float light[3];
    for (int channel = 0; channel < 3; ++channel) {
        light[channel] = btbh_hdr_display_light(btbh_hdr_linear_to_srgb(btbh_hdr_saturate(graded[channel])));
    }
    float blended[3];
    btbh_hdr_highlight_blend(light, graded_chroma, weight, blended);
    for (int channel = 0; channel < 3; ++channel) {
        out[channel] = btbh_hdr_srgb_to_linear(btbh_hdr_display_encode(blended[channel]));
    }
}

/* PQ (BT.2100) of a luminance as a fraction of 10000 nits, and its inverse. */
static inline float btbh_hdr_pq_encode(float y)
{
    y = y > 0.0f ? (y < 1.0f ? y : 1.0f) : 0.0f;
    const float p = powf(y, BTBH_HDR_PQ_M1);
    return powf((BTBH_HDR_PQ_C1 + BTBH_HDR_PQ_C2 * p) / (1.0f + BTBH_HDR_PQ_C3 * p), BTBH_HDR_PQ_M2);
}

static inline float btbh_hdr_pq_decode(float e)
{
    e = e > 0.0f ? (e < 1.0f ? e : 1.0f) : 0.0f;
    const float p = powf(e, 1.0f / BTBH_HDR_PQ_M2);
    const float numerator = p - BTBH_HDR_PQ_C1;
    const float denominator = BTBH_HDR_PQ_C2 - BTBH_HDR_PQ_C3 * p;
    return powf((numerator > 0.0f ? numerator : 0.0f) / denominator, 1.0f / BTBH_HDR_PQ_M1);
}

/* BT.709 to BT.2020 primaries (linear light), rows. */
static inline void btbh_hdr_709_to_2020(const float rgb[3], float out[3])
{
    out[0] = 0.6274040f * rgb[0] + 0.3292820f * rgb[1] + 0.0433136f * rgb[2];
    out[1] = 0.0690970f * rgb[0] + 0.9195400f * rgb[1] + 0.0113612f * rgb[2];
    out[2] = 0.0163916f * rgb[0] + 0.0880132f * rgb[1] + 0.8955950f * rgb[2];
}

/* What the encode pass writes for a frame value v (sRGB-encoded, 1.0 = paper white), without its dither.
   composition: 2 HDR10 (PQ, BT.2020), 3 extended linear. linear_scale: paper white / 80 (Windows, gamescope), 1 on
   Apple. ratio: the clamp at the peak, over paper white. */
static inline void btbh_hdr_encode_pixel(
    const float v[3],
    uint32_t composition,
    float paper_white_nits,
    float ratio,
    float linear_scale,
    float out[3]
)
{
    float light[3];
    float largest = 0.0f;
    for (int channel = 0; channel < 3; ++channel) {
        light[channel] = btbh_hdr_display_light(v[channel]);
        largest = light[channel] > largest ? light[channel] : largest;
    }
    if (largest > ratio && largest > 0.0f) {
        const float scale = ratio / largest;
        for (int channel = 0; channel < 3; ++channel) {
            light[channel] *= scale;
        }
    }
    if (composition == 2u) {
        float nits[3];
        float wide[3];
        for (int channel = 0; channel < 3; ++channel) {
            nits[channel] = light[channel] * paper_white_nits;
        }
        btbh_hdr_709_to_2020(nits, wide);
        for (int channel = 0; channel < 3; ++channel) {
            out[channel] = btbh_hdr_pq_encode(wide[channel] / 10000.0f);
        }
        return;
    }
    for (int channel = 0; channel < 3; ++channel) {
        out[channel] = light[channel] * linear_scale;
    }
}

/* The fold of an HDR value into SDR (production_hdr_fold.frag): in display light, the largest channel M above the
   knee k is brought into (k, 1]: F(M) = k + (M - k) / (1 + (P - 1)(M - k) / ((1 - k)(P - k))), the hue kept, then
   encoded back. F is C1 at k, maps the peak P to 1, and is the identity when P is 1 (an HDR frame at peak = paper white
   is the SDR picture, copied as it is). Light above P (sharpening's overshoot) lands just above 1 and clamps. */
static inline float btbh_hdr_fold_largest(float largest, float ratio)
{
    const float k = BTBH_HDR_FOLD_KNEE;
    if (largest <= k || ratio <= 1.0f) {
        return largest;
    }
    const float over = largest - k;
    return k + over / (1.0f + (ratio - 1.0f) * over / ((1.0f - k) * (ratio - k)));
}

static inline void btbh_hdr_fold_pixel(const float v[3], float ratio, float out[3])
{
    float light[3];
    float largest = 0.0f;
    for (int channel = 0; channel < 3; ++channel) {
        light[channel] = btbh_hdr_display_light(v[channel]);
        largest = light[channel] > largest ? light[channel] : largest;
    }
    if (largest <= BTBH_HDR_FOLD_KNEE || ratio <= 1.0f) {
        /* The value as it is (the shader returns it untouched). */
        for (int channel = 0; channel < 3; ++channel) {
            out[channel] = v[channel];
        }
        return;
    }
    const float scale = btbh_hdr_fold_largest(largest, ratio) / largest;
    for (int channel = 0; channel < 3; ++channel) {
        out[channel] = btbh_hdr_display_encode(light[channel] * scale);
    }
}

/* ---- RCAS on HDR values (0.51.1) --------------------------------------------------------------------------------- */

/* production_upscale_fsr_rcas.frag.hlsl at one pixel. taps: above, left, the pixel, right, below (encoded, at or above
   0). tail_peak: the HDR tail's peak, P^(1/2.2); 1 gives SDR's RCAS.
   Each channel may be sharpened up to its highest tap, and never less than paper white (1) nor more than the tail's peak:
   - with every tap at or under 1 that is SDR's RCAS to the letter, at any tail_peak;
   - a tap above 1 leaves no room in its channel, so the lobe is 0 and the pixel passes as it is. The lobe goes to 0 as a
     tap nears 1 from below too, so nothing jumps there.
   Up to 0.51.0 every channel's peak was the tail's, and an edge under white was sharpened past it. */
static inline void btbh_hdr_rcas_pixel(const float taps[5][3], float tail_peak, float out[3])
{
    float peak[3];
    float lobe = -1.0f;
    for (int channel = 0; channel < 3; ++channel) {
        const float centre = taps[2][channel];
        float lowest = taps[0][channel];
        float highest = taps[0][channel];
        for (int tap = 1; tap < 5; ++tap) {
            if (tap != 2) {
                lowest = fminf(lowest, taps[tap][channel]);
                highest = fmaxf(highest, taps[tap][channel]);
            }
        }
        const float top = fmaxf(highest, centre);
        peak[channel] = fminf(fmaxf(top, 1.0f), tail_peak);
        const float hit_minimum = fminf(lowest, centre) / fmaxf(4.0f * highest, 1.0e-5f);
        const float hit_maximum = (peak[channel] - top) / fminf(4.0f * lowest - 4.0f * peak[channel], -1.0e-5f);
        lobe = fmaxf(lobe, fmaxf(-hit_minimum, hit_maximum));
    }
    lobe = fmaxf(-(0.25f - 1.0f / 16.0f), fminf(lobe, 0.0f)) * exp2f(-0.2f);
    for (int channel = 0; channel < 3; ++channel) {
        const float sum = taps[0][channel] + taps[1][channel] + taps[3][channel] + taps[4][channel];
        const float value = (lobe * sum + taps[2][channel]) / (4.0f * lobe + 1.0f);
        out[channel] = fminf(fmaxf(value, 0.0f), peak[channel]);
    }
}

/* IEEE half to float and back (round to nearest even), for the read-backs and the tests. */
static inline float btbh_hdr_half_to_float(uint16_t half)
{
    const uint32_t sign = (uint32_t)(half & 0x8000u) << 16;
    const uint32_t exponent = (half >> 10) & 0x1fu;
    const uint32_t mantissa = half & 0x3ffu;
    uint32_t bits;
    if (exponent == 0u) {
        if (mantissa == 0u) {
            bits = sign;
        } else {
            const float value = (float)mantissa * (1.0f / 16777216.0f);
            return sign != 0u ? -value : value;
        }
    } else if (exponent == 31u) {
        bits = sign | 0x7f800000u | (mantissa << 13);
    } else {
        bits = sign | ((exponent + 112u) << 23) | (mantissa << 13);
    }
    float result;
    memcpy(&result, &bits, sizeof(result));
    return result;
}

static inline uint16_t btbh_hdr_float_to_half(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    const uint16_t sign = (uint16_t)((bits >> 16) & 0x8000u);
    const uint32_t exponent = (bits >> 23) & 0xffu;
    uint32_t mantissa = bits & 0x7fffffu;
    if (exponent == 0xffu) {
        return (uint16_t)(sign | 0x7c00u | (mantissa != 0u ? 0x200u : 0u));
    }
    const int32_t half_exponent = (int32_t)exponent - 127 + 15;
    if (half_exponent >= 31) {
        return (uint16_t)(sign | 0x7c00u);
    }
    if (half_exponent <= 0) {
        if (half_exponent < -10) {
            return sign;
        }
        mantissa |= 0x800000u;
        const uint32_t shift = (uint32_t)(14 - half_exponent);
        uint32_t half_mantissa = mantissa >> shift;
        const uint32_t remainder = mantissa & ((1u << shift) - 1u);
        const uint32_t halfway = 1u << (shift - 1u);
        if (remainder > halfway || (remainder == halfway && (half_mantissa & 1u) != 0u)) {
            half_mantissa += 1u;
        }
        return (uint16_t)(sign | half_mantissa);
    }
    uint32_t half = ((uint32_t)half_exponent << 10) | (mantissa >> 13);
    const uint32_t remainder = mantissa & 0x1fffu;
    if (remainder > 0x1000u || (remainder == 0x1000u && (half & 1u) != 0u)) {
        half += 1u;
    }
    return (uint16_t)(sign | half);
}

/* An HDR frame value to the RGBA8 read-back: clamped to 0-1 and rounded. */
static inline uint8_t btbh_hdr_clamp_to_unorm8(float value)
{
    const float clamped = btbh_hdr_saturate(value);
    return (uint8_t)(clamped * 255.0f + 0.5f);
}

#endif
