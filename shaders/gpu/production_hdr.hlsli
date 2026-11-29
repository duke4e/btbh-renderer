#ifndef BTBH_PRODUCTION_HDR_HLSLI
#define BTBH_PRODUCTION_HDR_HLSLI

// HDR output (RFC 0017). The CPU reference is src/gpu/btbh_gpu_hdr.h; keep the two the same.
// hdr_tone: x the highlight ratio P (peak over paper white, >= 1), y the knee m_k (exposed scene units), z the
// shoulder tau, w the tail's peak P^(1/2.2). hdr_misc: x 1 to write the scene's heat into alpha (BTBH_GPU_HDR_DEBUG);
// y the highlight saturation sigma (0..1, phase 2: 0 keeps phase 1's lift exactly).

static const float BTBH_HDR_DISPLAY_GAMMA = 2.2f;

// The largest finite half: the heat is kept below it, so that the LUT pass's RGBA16F alpha never holds infinity.
static const float BTBH_HDR_HEAT_MAX = 65504.0f;
// Past this the gain is P to float precision; t is clamped here, so that t * t never overflows.
static const float BTBH_HDR_GAIN_T_MAX = 1.0e4f;

static const float3 BTBH_HDR_LUMA = float3(0.2126f, 0.7152f, 0.0722f);

// The scene's heat: exposure times its largest channel, before the tone map; 0 to BTBH_HDR_HEAT_MAX.
float btbh_hdr_heat(float3 scene_value, float exposure_value)
{
    return min(max(exposure_value * max(scene_value.r, max(scene_value.g, scene_value.b)), 0.0f), BTBH_HDR_HEAT_MAX);
}

// 1 at and below the knee (and C1 there), rising monotonically toward P. Finite for any heat, infinity included.
float btbh_hdr_gain(float heat, float4 tone)
{
    const float t = min(max(heat - tone.y, 0.0f) / max(tone.z, 1.0e-6f), BTBH_HDR_GAIN_T_MAX);
    const float t2 = t * t;
    return 1.0f + (tone.x - 1.0f) * (t2 / (1.0f + t2));
}

// An sRGB-encoded SDR value lifted by `gain` in display light (gamma 2.2).
float3 btbh_hdr_lift(float3 encoded, float gain)
{
    return encoded * pow(gain, 1.0f / BTBH_HDR_DISPLAY_GAMMA);
}

// Phase 2 (0.21.0): highlight saturation, "method A". The weight w = sigma * t^2 / (1 + t^2) on the gain's own t: 0 at
// and below the knee (C1 there), so the picture there is phase 1's.
float btbh_hdr_saturation_weight(float heat, float4 tone, float sigma)
{
    const float t = min(max(heat - tone.y, 0.0f) / max(tone.z, 1.0e-6f), BTBH_HDR_GAIN_T_MAX);
    const float t2 = t * t;
    return sigma * (t2 / (1.0f + t2));
}

// The output pass's encoding (production_post.frag.hlsl's linear_to_srgb) and its inverse, extended above 1: the LUT
// pass writes a value whose encoding is its blend's.
float3 btbh_hdr_linear_to_srgb(float3 color)
{
    return max(1.055f * pow(color, 0.416666667f) - 0.055f, 0.0f);
}

float3 btbh_hdr_srgb_to_linear(float3 encoded)
{
    return pow((max(encoded, 0.0f) + 0.055f) / 1.055f, 2.4f);
}

// The hue-kept scene colour: the scene value over its largest channel (exposure cancels), the host's saturation
// applied about its luminance, clipped at 0. Channels are kept to the largest half (an infinite one gives no NaN).
float3 btbh_hdr_scene_chroma(float3 scene_value, float saturation_value)
{
    const float3 positive = min(max(scene_value, 0.0f), BTBH_HDR_HEAT_MAX);
    const float largest = max(positive.r, max(positive.g, positive.b));
    const float3 unit = positive / max(largest, 1.0e-20f);
    const float luminance = dot(unit, BTBH_HDR_LUMA);
    return max(lerp(luminance.xxx, unit, saturation_value), 0.0f);
}

// Below this luminance the hue-kept colour has no colour to give (a LUT that grades it to near black): the blend's weight
// fades to 0 under it, so the highlight keeps its SDR colour instead of dimming. About 14 % of pure blue's luminance
// (0.0722, the least a colour without a LUT has), so a LUT's ordinary dark blues keep their weight.
static const float BTBH_HDR_CHROMA_LUMINANCE_FLOOR = 0.01f;

// Y_s u: the SDR light (display light, 1 = paper white) blended toward the hue-kept colour at the SDR light's luminance:
// (1 - w) L_s + w Y_s c / Y(c). Its luminance is the SDR light's; a channel can pass 1. The weight is scaled by
// saturate(Y(c) / BTBH_HDR_CHROMA_LUMINANCE_FLOOR).
float3 btbh_hdr_highlight_blend(float3 sdr_light, float3 chroma, float weight)
{
    const float sdr_luminance = dot(sdr_light, BTBH_HDR_LUMA);
    const float raw_luminance = dot(chroma, BTBH_HDR_LUMA);
    const float faded = weight * saturate(raw_luminance / BTBH_HDR_CHROMA_LUMINANCE_FLOOR);
    const float chroma_luminance = max(raw_luminance, 1.0e-6f);
    return (1.0f - faded) * sdr_light + (faded * sdr_luminance / chroma_luminance) * chroma;
}

// Desaturate to fit: light whose largest channel passes P keeps its luminance and moves toward its grey until the
// largest channel is P; when even the grey would pass P, it is scaled under P.
float3 btbh_hdr_fit(float3 light, float ratio)
{
    const float largest = max(light.r, max(light.g, light.b));
    if (largest > ratio)
    {
        const float luminance = dot(light, BTBH_HDR_LUMA);
        light = luminance < ratio
            ? luminance + (light - luminance) * ((ratio - luminance) / (largest - luminance))
            : light * (ratio / largest);
    }
    return light;
}

// The output pass's HDR value. encoded: the SDR result before its dither (with the LUT pass's grade, the encoding of
// what that pass wrote: its blend, when it blended). Without a saturation weight (sigma 0, or at and below the knee) it
// is phase 1's lift. With one, in display light: blended toward the scene's hue-kept colour when `blend` (without the
// LUT pass's grade, which blends itself), times the gain, fitted under P, encoded back.
float3 btbh_hdr_highlight(
    float3 encoded,
    float heat,
    float3 scene_value,
    float saturation_value,
    bool blend,
    float4 tone,
    float sigma
)
{
    const float gain = btbh_hdr_gain(heat, tone);
    const float weight = btbh_hdr_saturation_weight(heat, tone, sigma);
    if (!(weight > 0.0f))
    {
        return btbh_hdr_lift(encoded, gain);
    }
    float3 light = pow(max(encoded, 0.0f), BTBH_HDR_DISPLAY_GAMMA);
    if (blend)
    {
        light = btbh_hdr_highlight_blend(light, btbh_hdr_scene_chroma(scene_value, saturation_value), weight);
    }
    return pow(btbh_hdr_fit(gain * light, tone.x), 1.0f / BTBH_HDR_DISPLAY_GAMMA);
}

#endif
