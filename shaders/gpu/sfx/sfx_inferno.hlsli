#ifndef SFX_INFERNO_HLSLI
#define SFX_INFERNO_HLSLI

// Effect volume (RFC 0038, since 0.47.0): Inferno, "a storm of fire rises from the cracked ember bed".
//
// Ported from https://github.com/octopus7/rustlab, sfxlab/effects/inferno/effect.wgsl.
// Copyright (c) 2026 octopus7. MIT License; the full notice is in THIRD_PARTY_NOTICES.md at the repository's root.
//
// Changes for the scene: the clinker bed's march, the studio and the floor are gone (the scene is the background). The
// march stops at the scene's surface (scene_t). The ground's light becomes additive light on whatever surface is in the
// box, behind the fire. The result is premultiplied: the original's 1 - exp(-fire) * (1 - T * bg) is
// colour 1 - exp(-fire) over the background at exp(-fire) * T.

#include "sfx_common.hlsli"
#include "../production_effect_volume_stage.hlsli"

#define sfx_stage_lo btbh_effect_volume_stage_lo(BTBH_EFFECT_VOLUME_INFERNO)
#define sfx_stage_hi btbh_effect_volume_stage_hi(BTBH_EFFECT_VOLUME_INFERNO)

float sfx_inferno_spark(float3 p, float3 rd, float time, float half_step)
{
    const float2 wind = float2(0.17f * sin(2.3f * time), 0.13f * cos(1.7f * time));
    const float2 axis = p.xz + wind * p.y;
    const float2 column = floor(axis * 12.5f);
    const float speed = 0.27f + 0.29f * sfx_hash21(column + float2(22.3f, 38.7f));
    const float altitude = (p.y - speed * time) * 7.0f;
    const float2 id = column + floor(altitude) * float2(17.0f, 29.0f);
    const float seed = sfx_hash21(id);
    const float3 offset = float3(sfx_hash21(id + float2(6.0f, 2.0f)), sfx_hash21(id - float2(4.0f, 3.0f)),
                                 sfx_hash21(id + float2(5.0f, 12.0f))) - 0.5f;
    const float3 q = float3(axis.x * 12.5f, altitude, axis.y * 12.5f);
    const float3 d = (frac(q) - 0.5f - 0.48f * offset) / float3(12.5f, 7.0f, 12.5f);
    const float3 stretch = float3(1.0f, 0.17f + 0.22f * seed, 1.0f);
    const float3 dir = float3(rd.x + rd.y * wind.x, rd.y, rd.z + rd.y * wind.y) * stretch;
    const float3 delta = d * stretch;
    const float t = -dot(delta, dir) / dot(dir, dir);
    if (abs(t) >= half_step) {
        return 0.0f;
    }
    const float dist = length(delta + dir * t);
    const float strength = 1.0f - smoothstep(0.0002f, 0.00235f, dist);
    const float envelope = smoothstep(0.025f, 0.12f, p.y) * (1.0f - smoothstep(0.58f, 0.92f, p.y))
                         * (1.0f - smoothstep(0.24f, 0.49f, length(p.xz)));
    return envelope * smoothstep(0.48f, 0.92f, seed) * (strength + 0.22f * exp(-dist * 334.0f));
}

float sfx_inferno_turbulence(float3 p)
{
    return 0.65f * sfx_noise3(p) + 0.35f * sfx_noise3(p.yzx * 2.36f + float3(17.7f, 9.2f, 7.2f));
}

// RGB the local source colour, alpha the extinction per unit.
float4 sfx_inferno_plume(float3 p, float time)
{
    const float radius = length(p.xz);
    const float3 q = p * float3(6.1f, 4.25f, 6.1f) - float3(0.0f, 1.53f * time, 0.0f);
    const float3 eddy = float3(sfx_inferno_turbulence(q), sfx_noise3(q + float3(7.6f, 17.0f, 31.1f)),
                               sfx_inferno_turbulence(q + float3(1.2f, 8.6f, 13.7f))) - 0.5f;
    const float lift = smoothstep(0.0f, 0.38f, p.y);
    const float3 u = p + (0.152f + 0.152f * lift) * eddy * float3(1.0f, 0.61f, 1.0f);
    const float2 shear = (u.xz * 0.63f + p.xz * 0.37f) * (0.61f + 0.132f / (0.085f + radius));
    const float3 ribbon = float3(shear.x, u.y, shear.y);
    const float3 flow = ribbon * float3(15.9f, 8.3f, 15.9f) - float3(0.0f, 4.2f * time, 0.0f);
    const float3 roll = float3(sfx_noise3(flow + float3(23.0f, 3.2f, 7.2f)), sfx_noise3(flow),
                               sfx_noise3(flow + float3(14.1f, 21.4f, 11.3f))) - 0.5f;
    const float curl = sfx_noise3(ribbon * float3(27.0f, 12.5f, 27.0f) - float3(0.0f, 6.4f * time, 0.0f)) - 0.5f;
    const float3 v = u + roll * (0.076f + 0.045f * lift) + float3(0.037f, 0.019f, -0.042f) * curl;
    const float wisp = sfx_inferno_turbulence(v * float3(17.2f, 7.5f, 17.2f) - float3(0.0f, 5.8f * time, 0.0f)) - 0.5f;
    const float3 shell = float3(p.xz * (0.34f / (0.125f + radius)), p.y);
    const float3 fine = (shell + 0.044f * roll.xzy + 0.143f * eddy.xzy) * float3(42.7f, 42.7f, 20.0f);
    const float grain = sfx_noise3(fine - float3(0.0f, 0.0f, 9.9f * time)) - 0.5f;

    const float core = 0.32f - length(v.xz) - 0.448f * v.y;
    const float lobe_a = 0.144f - length(v.xz - float2(-0.217f, -0.06f)) - 0.366f * v.y;
    const float lobe_b = 0.121f - length(v.xz - float2(0.219f, 0.088f)) - 0.248f * v.y;
    const float lobe_c = 0.136f - length(v.xz - float2(0.072f, -0.216f)) - 0.335f * v.y;
    const float shape = max(max(core, lobe_a), max(lobe_b, lobe_c));
    const float fuel = shape + 0.149f * roll.y + 0.19f * wisp + 0.067f * grain + 0.062f * curl;
    const float burn = smoothstep(-0.008f, 0.051f, fuel)
                     * (1.0f - smoothstep(0.28f, 0.425f, radius)) * (1.0f - smoothstep(0.56f, 0.76f, p.y));
    const float tongues = smoothstep(-0.03f, 0.18f, wisp + 0.49f * roll.y + 0.74f * max(0.0f, shape));
    const float temp = smoothstep(0.023f, 0.212f,
                                  fuel + 0.087f * wisp - 0.136f * roll.x + 0.068f * grain - 0.06f * (1.0f - burn));
    const float3 light = float3(3.64f + 1.9f * temp, 0.184f + 3.6f * temp * temp, 0.027f + 1.28f * temp * temp * temp);
    const float flame = burn * (0.2f + 0.8f * tongues) * (13.4f + 22.0f * temp);
    const float drifting = smoothstep(0.0f, 0.43f, 0.58f * eddy.y + 0.64f * roll.x + 0.39f * wisp + 0.11f);
    const float smoke = 3.75f * drifting * (1.0f - smoothstep(0.185f, 0.458f, length(u.xz)))
                      * smoothstep(0.07f, 0.42f, p.y) * (1.0f - smoothstep(0.61f, 1.05f, p.y));
    const float3 haze = lerp(float3(0.73f, 0.116f, 0.029f), float3(0.11f, 0.095f, 0.12f), smoothstep(0.2f, 0.76f, p.y));
    const float soot = smoothstep(0.128f, 0.457f, roll.z - 0.53f * roll.y - 0.86f * grain - 0.53f * curl)
                     * smoothstep(-0.097f, 0.056f, shape) * (1.0f - smoothstep(0.36f, 0.73f, p.y));
    const float dust = 22.4f * soot;
    const float sigma = flame + smoke + dust;
    const float veil = 1.0f - smoothstep(0.378f, 0.45f, radius);
    return float4((light * flame + haze * smoke + float3(0.33f, 0.024f, 0.008f) * dust) / max(sigma, 0.0001f),
                  sigma * veil);
}

// The light the fire throws on a surface at p (the original's groundLight without the bed's own texture): what the
// scene shows in the box gets it, behind the fire.
float3 sfx_inferno_ground(float3 p, float time)
{
    const float r = length(p.xz);
    const float glow = exp(-5.9f * r) * exp(-4.0f * max(p.y, 0.0f));
    const float ripple = sfx_noise3(float3(p.xz * 6.5f, time * 2.3f));
    return float3(1.0f, 0.243f, 0.038f) * glow * (0.7f + 0.6f * ripple) * 0.9f;
}

// Premultiplied: rgb the light, a 1 minus what's left of the background.
float4 sfx_effect(float3 ro, float3 rd, float scene_t, float time, float quality)
{
    const float2 span = sfx_box_range(ro, rd, sfx_stage_lo, sfx_stage_hi);
    const float stop = min(span.y, scene_t);
    const float travel = stop - span.x;
    float3 ground = float3(0.0f, 0.0f, 0.0f);
    if (scene_t <= span.y && scene_t >= span.x) {
        ground = sfx_inferno_ground(ro + rd * scene_t, time);
    }
    if (travel <= 0.0f) {
        return float4(ground, 0.0f);
    }
    const int groups = int(ceil(travel / (0.0198f / quality)));
    const float step_size = travel / (3.0f * float(groups));
    const float jitter = 0.51f * (sfx_hash21(floor(3072.0f * (rd.xy + rd.z * float2(0.42f, -0.97f)))) - 0.5f);
    float transmission = 1.0f;
    float3 light = float3(0.0f, 0.0f, 0.0f);
    float peak = 0.0f;
    [loop]
    for (int i = 0; i < groups; i++) {
        const float3 mid = ro + rd * (span.x + (3.0f * float(i) + 1.5f) * step_size);
        const float fleck = sfx_inferno_spark(mid, rd, time, 1.5f * step_size);
        light += transmission * float3(4.4f, 1.81f, 0.25f) * fleck;
        if (dot(mid.xz, mid.xz) > 0.214f) {
            continue;
        }
        [loop]
        for (int j = -1; j <= 1; j++) {
            const float3 pos = mid + rd * ((float(j) + jitter) * step_size);
            const float4 sample_value = sfx_inferno_plume(pos, time);
            const float absorption = 1.0f - exp(-sample_value.a * step_size);
            light += transmission * absorption * sample_value.rgb;
            const float hot = sample_value.g * sample_value.g;
            peak += transmission * absorption * hot * hot;
            transmission *= 1.0f - absorption;
        }
        if (transmission < 0.004f) {
            break;
        }
    }
    const float crisp = smoothstep(0.0f, 97.0f, peak);
    const float3 fire = light * lerp(float3(0.85f, 0.83f, 0.71f), float3(1.20f, 1.29f, 1.52f), crisp);
    const float3 fade = exp(-fire);
    return float4(1.0f - fade + fade * transmission * ground, 1.0f - fade.g * transmission);
}

#endif
