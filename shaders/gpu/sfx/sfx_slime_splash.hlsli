#ifndef SFX_SLIME_SPLASH_HLSLI
#define SFX_SLIME_SPLASH_HLSLI

// Effect volume (RFC 0038, since 0.47.0): Slime Splash, "a glob of poisonous jelly falls into a puddle, lifting a ragged crown and a
// springing column of slime".
//
// Ported from https://github.com/octopus7/rustlab, sfxlab/effects/slime-splash/effect.wgsl.
// Copyright (c) 2026 octopus7. MIT License; the full notice is in THIRD_PARTY_NOTICES.md at the repository's root.
//
// Changes for the scene: one ray a pixel (the original averages two, a ddx/ddy spread apart), the studio and floor gone
// (the floor's green light is additive on the scene's surface in the box), the march and the droplets stopping at the
// scene's surface. The jelly's reflected and body colour take the scene's light (sfx_lit), its highlight the sun; its
// yellow inner glow and the droplets' halos stay.

#include "sfx_common.hlsli"
#include "../production_effect_volume_stage.hlsli"

#define sfx_stage_lo btbh_effect_volume_stage_lo(BTBH_EFFECT_VOLUME_SLIME_SPLASH)
#define sfx_stage_hi btbh_effect_volume_stage_hi(BTBH_EFFECT_VOLUME_SLIME_SPLASH)

float sfx_slime_melt(float a, float b, float w)
{
    const float k = max(0.0f, 1.0f - abs(a - b) / w);
    return min(a, b) - 0.25f * w * k * k;
}

float sfx_slime_crown(float3 p, float t, float age)
{
    const float r = length(p.xz);
    const float a = atan2(p.z, p.x);
    const float lift = smoothstep(0.0f, 0.26f, age) * (1.0f - smoothstep(0.28f, 0.68f, age));
    const float radius = 0.282f + 0.057f * lift + 0.024f * sin(4.0f * a - 1.8f * t) + 0.015f * sin(9.0f * a + 0.92f * t);
    const float wave = sin(56.0f * r - 23.0f * t);
    const float pool = length(float2(max(0.0f, r - radius), p.y - 0.027f - 0.0062f * wave)) - 0.024f;
    const float rim = 0.117f + 0.092f * age + 0.245f * p.y + 0.016f * cos(5.0f * a - 0.7f * t);
    const float peak = pow(0.5f + 0.5f * cos(11.0f * a + 0.41f * t), 2.6f);
    const float h = 0.025f + lift * (0.221f + 0.082f * peak + 0.047f * cos(4.0f * a + t) + 0.026f * sin(6.0f * a - 1.16f * t));
    const float gap = (r - rim) * 0.956f;
    const float edge = length(float2(gap, p.y - h)) - 0.020f - 0.008f * peak;
    const float splash = max(max(abs(gap) - 0.010f, 0.016f - p.y), 0.47f * (p.y - h));
    const float lip = sfx_slime_melt(splash, edge, 0.012f);
    const float rise = smoothstep(0.112f, 0.34f, age) * (1.0f - smoothstep(0.42f, 0.693f, age));
    const float upright = sfx_rod(p, float3(0.0f, 0.02f, 0.0f), float3(0.0f, 0.048f + rise * 0.412f, 0.0f))
                        - 0.027f - 0.041f * exp(-p.y * 9.0f);
    const float bead = length(p - float3(0.0f, 0.051f + rise * 0.427f, 0.0f)) - 0.061f;
    const float drop = frac(age + 0.31f);
    const float ball = length(p - float3(0.0f, 0.676f - 0.644f * pow(min(1.0f, drop / 0.31f), 2.0f), 0.0f))
                     - 0.105f * (1.0f - smoothstep(0.31f, 0.43f, drop)) * smoothstep(0.0f, 0.08f, drop);
    return sfx_slime_melt(sfx_slime_melt(pool, lip, 0.042f), sfx_slime_melt(ball, sfx_slime_melt(upright, bead, 0.033f), 0.025f), 0.047f);
}

float4 sfx_effect(float3 ro, float3 rd, float scene_t, float time, float quality)
{
    const float t = time;
    const float age = frac(t * 0.617f + 0.043f);
    const float3 green = float3(0.093f, 0.72f, 0.034f);
    const float3 yellow = float3(0.84f, 1.0f, 0.127f);
    const float3 lime = float3(0.43f, 0.94f, 0.093f);
    float3 colour = float3(0.0f, 0.0f, 0.0f);
    float alpha = 0.0f;
    const float2 range = sfx_box_range(ro, rd, float3(-0.42f, -0.021f, -0.42f), float3(0.42f, 0.774f, 0.42f));
    if (scene_t >= range.x && scene_t <= range.y + 0.2f) {
        // fxFloor's green light, on the scene's surface.
        const float3 p = ro + rd * scene_t;
        const float d = dot(p.xz, p.xz) / (0.381f * 0.381f);
        colour = green * 0.17f * exp(-d) * (0.72f + 0.38f * sfx_noise3(float3(p.xz * 47.0f, 1.0f))) * exp(-10.0f * abs(p.y));
    }
    float depth = range.x;
    float cut = min(7.0f, scene_t);
    const float range_end = min(range.y, scene_t);
    const int steps = int(176.0f * quality);
    [loop]
    for (int i = 0; i < steps && depth < range_end; i++) {
        const float3 p = ro + rd * depth;
        const float sd = sfx_slime_crown(p, t, age);
        if (sd < 0.00044f) {
            cut = depth;
            const float2 e = float2(0.00083f, -0.00083f);
            const float3 n = normalize(e.xyy * sfx_slime_crown(p + e.xyy, t, age) + e.yyx * sfx_slime_crown(p + e.yyx, t, age)
                                     + e.yxy * sfx_slime_crown(p + e.yxy, t, age) + e.xxx * sfx_slime_crown(p + e.xxx, t, age));
            const float3 r = reflect(rd, n);
            const float fill = sfx_noise3(p * 21.0f - float3(0.0f, 4.03f * t, 0.0f));
            const float edge = pow(1.0f - clamp(-dot(rd, n), 0.0f, 1.0f), 1.36f);
            const float highlight = pow(max(dot(r, sfx_sun_direction), 0.0f), 23.0f);
            const float3 tint = lerp(green, yellow, smoothstep(0.14f, 0.59f, p.y + fill * 0.15f));
            colour = (sfx_brass(n, rd, tint) * 0.51f + tint * (0.17f + fill * 0.21f + 0.42f * edge)) * sfx_lit(n);
            colour += float3(0.89f, 1.0f, 0.83f) * (highlight * sfx_sun_colour + 0.35f * edge * sfx_ambient_colour);
            colour += yellow * (0.106f + 0.045f * sin(length(p.xz) * 42.0f - t * 15.7f));
            alpha = 1.0f;
            break;
        }
        depth += sd * 0.388f;
    }
    [loop]
    for (int k = 0; k < 95; k++) {
        const float f = float(k);
        const float seed = sfx_hash21(float2(7.891f * f, 2.34f));
        const float a = frac(age + seed * 0.113f);
        const float u = min(a * 1.32f, 1.0f);
        if (u >= 0.999f || u < 0.005f) {
            continue;
        }
        const float2 dir = sfx_polar(f * 2.3999f + 0.11f * u);
        const float rad = 0.138f + u * (0.144f + 0.197f * seed);
        const float3 p = float3(dir.x * rad, 0.037f + (0.152f + 0.456f * seed) * 4.0f * u * (1.0f - u), dir.y * rad);
        const float3 delta = p - ro;
        const float radius = (0.003f + 0.011f * seed) * sin(3.14159f * u);
        const float2 h = sfx_ball(-delta, rd, radius);
        if (h.y > h.x && h.x < cut) {
            const float3 n = normalize(h.x * rd - delta);
            const float edge = 1.0f - clamp(-dot(rd, n), 0.0f, 1.0f);
            colour = (sfx_brass(n, rd, lime) * 0.62f + lime * 0.312f) * sfx_lit(n) + lime * edge;
            alpha = 1.0f;
            cut = h.x;
        }
        if (dot(delta, rd) < cut + radius * 1.2f) {
            colour += lime * sfx_glow(sfx_ray(delta, rd), 0.0076f) * sin(3.14159f * u) * 0.34f;
        }
    }
    return float4(colour, alpha);
}

#endif
