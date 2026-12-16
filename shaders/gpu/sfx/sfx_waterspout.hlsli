#ifndef SFX_WATERSPOUT_HLSLI
#define SFX_WATERSPOUT_HLSLI

// Effect volume (RFC 0038, since 0.47.0): Waterspout, "a narrow tide twists into a hollow funnel, throwing off rings of bright foam and
// spray".
//
// Ported from https://github.com/octopus7/rustlab, sfxlab/effects/waterspout/effect.wgsl.
// Copyright (c) 2026 octopus7. MIT License; the full notice is in THIRD_PARTY_NOTICES.md at the repository's root.
//
// Changes for the scene: the studio and the floor's ripples are gone (the sea is the scene's). The march and the spray
// stop at the scene's surface. The water's colours take the scene's light (sfx_lit) and its highlight the sun, so the
// funnel is dark at night. The original works in decimetres (o = 10 ro + 0.61 up); so does the port.

#include "sfx_common.hlsli"
#include "../production_effect_volume_stage.hlsli"

#define sfx_stage_lo btbh_effect_volume_stage_lo(BTBH_EFFECT_VOLUME_WATERSPOUT)
#define sfx_stage_hi btbh_effect_volume_stage_hi(BTBH_EFFECT_VOLUME_WATERSPOUT)

float3 sfx_waterspout_stroke(float3 o, float3 d, float3 a, float3 b)
{
    const float3 r = a - o;
    const float3 u = b - a;
    const float3 v = u - d * dot(d, u);
    const float h = clamp(-dot(v, r - d * dot(d, r)) / max(dot(v, v), 1e-9f), 0.0f, 1.0f);
    const float3 p = r + h * u;
    const float t = dot(d, p);
    return float3(length(p - d * t), t, h);
}

float2 sfx_waterspout_axis(float y, float t)
{
    return float2(0.653f * sin(0.966f * y - 1.12f * t), 0.477f * cos(0.803f * y - 0.93f * t));
}

float sfx_waterspout_width(float h)
{
    return 0.29f + 0.81f * h + 1.66f * h * h * h * h + 0.547f * exp(-16.4f * h);
}

float4 sfx_effect(float3 ro, float3 rd, float scene_t, float time, float quality)
{
    const float t = time;
    const float3 o = 10.0f * ro + float3(0.0f, 0.61f, 0.0f);
    const float scene_dm = scene_t * 10.0f;
    const float3 sea = float3(0.023f, 0.249f, 0.62f);
    const float3 surf = float3(0.02f, 0.738f, 0.892f);
    const float3 foam = float3(0.571f, 0.924f, 1.0f);
    float3 colour = float3(0.0f, 0.0f, 0.0f);
    float visibility = 1.0f;
    float depth = min(100.0f, scene_dm);
    const float2 box = sfx_box_range(o, rd, float3(-3.92f, 0.0f, -3.99f), float3(3.92f, 7.26f, 3.99f));
    const float box_end = min(box.y, scene_dm);
    if (box.x < box_end) {
        float3 mist = float3(0.0f, 0.0f, 0.0f);
        const float count = min(208.0f * quality, ceil((box_end - box.x) / (0.034f / quality)));
        const float ds = (box_end - box.x) / count;
        const float jitter = frac(sin(dot(rd.xy, float2(581.07f, 122.28f))) * 121.70f);
        [loop]
        for (int i = 0; i < int(count); i++) {
            const float s = box.x + (float(i) + 0.17f + 0.66f * jitter) * ds;
            const float3 p = o + s * rd;
            const float2 u = p.xz - sfx_waterspout_axis(p.y, t);
            const float r = length(u);
            const float h = p.y / 6.35f;
            const float radius = sfx_waterspout_width(min(h, 1.028f));
            if (r > radius + 0.583f || r < radius - 0.69f) {
                continue;
            }
            const float angle = atan2(u.y, u.x + 1e-8f);
            const float spin = angle - 2.18f * p.y + t * 3.84f;
            const float3 coord = float3(2.66f * cos(spin), 1.47f * p.y - 2.11f * t, 2.66f * sin(spin));
            const float breakup = 0.58f * sfx_fbm3(coord + 0.21f * p) + 0.42f * sfx_fbm3(p * 2.57f + float3(0.0f, -2.12f * t, 0.0f));
            const float wave = 0.11f * sin(3.0f * spin) + 0.036f * sin(7.0f * spin + t);
            const float surface = radius + wave + 0.279f * (breakup - 0.5f);
            const float diff = r - surface;
            const float fillet = exp(-24.0f * abs(diff - 0.206f - 0.084f * sin(4.0f * spin)));
            const float band = 0.5f + 0.5f * cos(5.0f * spin - 1.67f * breakup);
            const float air = smoothstep(0.23f, 0.9f, breakup + 0.38f * band);
            const float shell = 1.0f - smoothstep(0.018f, 0.194f, abs(diff));
            const float crest = 1.0f - smoothstep(0.888f, 1.035f, h - 0.042f * sin(2.0f * angle + t) - 0.139f * (breakup - 0.5f));
            const float water = (shell * (0.57f + 0.43f * air) + 0.86f * fillet * air) * crest;
            if (water < 0.007f) {
                continue;
            }
            const float3 normal = normalize(float3(u.x / max(r, 0.01f), 0.18f + wave * 3.1f - 0.47f * h * h, u.y / max(r, 0.01f)));
            const float facing = abs(dot(normal, rd));
            const float edge = pow(max(0.0f, 1.0f - facing), 2.41f);
            const float shine = pow(max(0.0f, dot(reflect(rd, normal), sfx_sun_direction)), 20.0f);
            const float bubble = sfx_noise3(coord * 3.32f + float3(0.8f * sin(spin), 0.1f, 0.2f));
            const float white = smoothstep(0.772f, 1.094f, breakup + 0.156f * band + 0.28f * h * h + 0.22f * bubble);
            float3 tint = lerp(sea * float3(0.79f, 0.69f, 0.91f), surf, clamp(0.86f * band + 0.19f * air, 0.0f, 1.0f));
            tint *= 0.63f + 0.54f * breakup;
            tint += foam * (edge * 0.44f + 0.81f * white + 0.40f * fillet);
            tint = tint * sfx_lit(normal) + foam * shine * sfx_sun_colour;
            const float alpha = 1.0f - exp(-water * ds * 4.08f);
            mist += visibility * tint * alpha;
            visibility *= 1.0f - alpha;
            if (visibility < 0.63f && depth > 90.0f) {
                depth = s;
            }
            if (visibility < 0.005f) {
                break;
            }
        }
        colour = mist;
    }
    const float3 spray_light = sfx_lit(float3(0.0f, 1.0f, 0.0f));
    [loop]
    for (int k = 0; k < 72; k++) {
        const float kk = float(k);
        const float u = frac(t * (0.75f + 0.49f * sfx_hash21(float2(kk, 0.92f))) + kk * 0.618f);
        const float angle = 2.39996f * kk - 3.84f * t - 1.11f * u;
        const float h = 5.66f + 0.45f * cos(8.1f * kk) + 3.66f * u - 3.94f * u * u;
        const float r = 1.95f + 1.68f * u;
        const float2 v = float2(cos(angle), sin(angle));
        const float2 x = sfx_waterspout_axis(h, t) + v * r;
        const float3 p = float3(x.x, h, x.y);
        const float3 tangent = float3(-v.y, 0.43f - u, v.x) * (0.031f + 0.108f * sfx_hash21(float2(kk, 2.5f)));
        const float3 spray = sfx_waterspout_stroke(o, rd, p, p + tangent);
        if (spray.x < 0.146f && spray.y < depth) {
            const float tap = exp(-spray.x * spray.x * 1943.0f) + 0.19f * exp(-spray.x * spray.x * 238.0f);
            colour += foam * spray_light * tap * sin(3.14159f * u) * (1.07f - 0.41f * spray.z);
        }
    }
    return float4(colour, 1.0f - visibility);
}

#endif
