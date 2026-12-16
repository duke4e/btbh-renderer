#ifndef SFX_STONE_ERUPTION_HLSLI
#define SFX_STONE_ERUPTION_HLSLI

// Effect volume (RFC 0038, since 0.47.0): Stone Eruption, slanted basalt columns thrust out of a glowing fissure, with flying shards,
// dust and incandescent fragments.
//
// Ported from https://github.com/octopus7/rustlab, sfxlab/effects/stone-eruption/effect.wgsl.
// Copyright (c) 2026 octopus7. MIT License; the full notice is in THIRD_PARTY_NOTICES.md at the repository's root.
//
// Changes for the scene: the floor is the scene's (the columns stop at scene_t), and its fissure glow is additive light
// on the surface in the box. The columns' fixed key and rim lights are the scene's sun and ambient (sfx_lit), their
// glow from below stays. The dust's back-to-front mix becomes the premultiplied over; the fragments stay additive.

#include "sfx_common.hlsli"
#include "../production_effect_volume_stage.hlsli"

#define sfx_stage_lo btbh_effect_volume_stage_lo(BTBH_EFFECT_VOLUME_STONE_ERUPTION)
#define sfx_stage_hi btbh_effect_volume_stage_hi(BTBH_EFFECT_VOLUME_STONE_ERUPTION)

struct SfxColumn {
    float t;
    float3 n;
    float3 local;
    float seed;
};

SfxColumn sfx_stone_pillar(float3 ro, float3 rd, float3 base, float2 lean, float height, float width, float seed,
                           SfxColumn h)
{
    const float3 up = normalize(float3(lean.x, 1.0f, lean.y));
    const float a = seed * 6.177f;
    const float3 side = normalize(cross(up, float3(cos(a), 0.0f, sin(a))));
    const float3 third = cross(side, up);
    // WGSL: (ro - base) * mat3x3f(side, up, third), the rows' dot products.
    const float3 o = ro - base;
    const float3 p = float3(dot(o, side), dot(o, up), dot(o, third));
    const float3 d = float3(dot(rd, side), dot(rd, up), dot(rd, third));
    float begin = 0.0f;
    float end = h.t;
    float3 norm = float3(0.0f, 0.0f, 0.0f);
    [loop]
    for (int j = 0; j < 10; j++) {
        const float angle = float(j) * 1.04719755f;
        float3 n = float3(sin(angle), 0.036f, cos(angle));
        float b = width;
        if (j == 6) { n = float3(0.0f, -1.0f, 0.0f); b = 0.0f; }
        if (j == 7) { n = float3(-0.33f, 1.0f, 0.12f); b = height; }
        if (j == 8) { n = float3(-1.0f, 0.70f, -0.22f); b = height * 0.70f + 0.13f * width; }
        if (j == 9) { n = float3(0.61f, 0.71f, 0.68f); b = height * 0.71f + 0.56f * width; }
        const float nd = dot(n, d);
        const float u = (b - dot(n, p)) / (abs(nd) < 0.00001f ? 0.00001f : nd);
        if (nd < 0.0f && u > begin) { begin = u; norm = n; }
        if (nd >= 0.0f) { end = min(end, u); }
        if (end <= begin) { return h; }
    }
    const float3 nn = normalize(norm);
    SfxColumn result;
    result.t = begin;
    result.n = side * nn.x + up * nn.y + third * nn.z;
    result.local = p + begin * d;
    result.seed = seed;
    return result;
}

float4 sfx_effect(float3 ro, float3 rd, float scene_t, float time, float quality)
{
    const float life = frac((time + 0.61f) / 3.96f);
    const float kick = smoothstep(0.04f, 0.27f, life) * (1.0f - smoothstep(0.76f, 1.0f, life));
    const float2 span = sfx_box_range(ro, rd, sfx_stage_lo, sfx_stage_hi);
    SfxColumn hit;
    hit.t = min(scene_t, 50.0f);
    hit.n = float3(0.0f, 1.0f, 0.0f);
    hit.local = float3(0.0f, 0.0f, 0.0f);
    hit.seed = -1.0f;
    [loop]
    for (int j = 0; j < 13; j++) {
        const float i = float(j);
        const float theta = 2.399963f * i;
        const float2 radial = float2(cos(theta), sin(theta));
        const float size = 1.0f - i * 0.061f;
        const float2 root = radial * 0.059f * sqrt(i);
        const float rise = smoothstep(0.04f + 0.009f * i, 0.31f + 0.009f * i, life) * (1.0f - smoothstep(0.77f, 1.0f, life));
        const float high = 0.043f + size * (0.155f + rise * (0.47f + 0.059f * sin(i * 2.4f)));
        const float2 lean = radial * (sqrt(i) * 0.142f) + float2(-0.104f, 0.04f);
        hit = sfx_stone_pillar(ro, rd, float3(root.x, -0.038f, root.y), lean, high, 0.052f + 0.032f * size, i, hit);
    }
    [loop]
    for (int k = 0; k < 47; k++) {
        const float i = float(k);
        const float v = sfx_hash21(float2(4.0f, i));
        const float phase = frac(life - 0.119f * v + 0.99f);
        const float age = phase * 1.48f;
        const float2 dir = float2(cos(i * 2.45f), sin(i * 2.45f));
        const float2 r = dir * (0.08f + age * (0.19f + 0.145f * v));
        const float y = (0.31f + v * 0.42f) * 4.0f * age * (1.0f - age);
        const float size = (0.003f + 0.018f * v) * smoothstep(0.0f, 0.14f, age) * (1.0f - smoothstep(0.81f, 1.0f, age));
        const float3 p = float3(r.x, y, r.y);
        const float3 offset = p - ro;
        if (age >= 1.0f || length(offset - rd * dot(offset, rd)) > 4.0f * size) {
            continue;
        }
        hit = sfx_stone_pillar(ro, rd, p, 1.87f * float2(sin(age * 13.7f + i), cos(i * 4.1f)), 2.1f * size, size,
                               i + 16.0f, hit);
    }
    const float3 p = ro + hit.t * rd;
    const float pulse = 0.86f + 0.16f * sin(time * 7.7f);
    const float3 glow = float3(1.42f, 0.45f, 0.062f) * pulse;
    const float grain = sfx_fbm3(p * 35.0f);
    float3 colour = float3(0.0f, 0.0f, 0.0f);
    float alpha = 0.0f;
    if (hit.seed < 0.0f && scene_t >= span.x && scene_t <= span.y) {
        // The fissure's glow on the scene's surface, fading up a wall.
        const float rr = length(p.xz);
        const float dirt = sfx_fbm3(p * 12.0f);
        const float wave = abs(rr - 0.245f - 0.063f * kick + (dirt - 0.5f) * 0.08f);
        const float fissure = abs(sfx_noise3(p * 15.0f) - 0.54f);
        const float flare = (exp(-wave * 43.0f) + 1.4f * exp(-fissure * 29.0f)) * exp(-16.0f * rr * rr);
        const float floor_fade = exp(-12.0f * abs(p.y));
        colour += glow * (flare + 0.41f * grain * exp(-11.0f * rr * rr)) * (0.58f + kick) * floor_fade;
    }
    if (hit.seed >= 0.0f) {
        const float stone = sfx_fbm3(hit.local * float3(32.0f, 10.0f, 32.0f));
        const float shade = 0.18f + 0.66f * stone + 0.33f * grain;
        const float veins = abs(sfx_noise3(hit.local * float3(27.0f, 6.0f, 27.0f) + float3(0.0f, hit.seed, 0.0f)) - 0.53f);
        const float layers = sin(65.0f * hit.local.y + grain * 3.4f) * 0.03f;
        colour = (float3(0.3f, 0.33f, 0.37f) * sfx_lit(hit.n) + layers) * shade;
        const float low = exp(-5.5f * max(0.0f, p.y));
        const float light = low * (0.13f + max(0.0f, -hit.n.y) + 1.22f * exp(-veins * 33.0f));
        colour += glow * light * (0.42f + 0.83f * kick);
        if (hit.seed >= 16.0f) {
            colour += glow * (0.053f + 0.65f * max(0.0f, -hit.n.y));
        }
        alpha = 1.0f;
    }
    const float2 fog = sfx_box_range(ro, rd, float3(-0.5f, 0.0f, -0.5f), float3(0.5f, 0.3f, 0.5f));
    const int fog_steps = max(4, int(23.0f * quality + 0.5f));
    const float ds = (min(fog.y, hit.t) - fog.x) / float(fog_steps);
    if (ds > 0.0f) {
        [loop]
        for (int f = 0; f < fog_steps; f++) {
            const float3 q = ro + (fog.x + (float(fog_steps) - 0.5f - float(f)) * ds) * rd;
            const float n = sfx_fbm3(q * 17.0f - float3(0.0f, time * 1.6f, 0.0f));
            const float layer = length(float2(length(q.xz) - 0.26f - 0.074f * life, 1.38f * q.y));
            const float density = smoothstep(0.32f, 0.76f, n) * exp(-106.0f * layer * layer) * (0.25f + kick);
            const float a = saturate(density * ds * 20.0f * (23.0f / float(fog_steps)) / 1.0f);
            colour = colour * (1.0f - a) + float3(0.79f, 0.393f, 0.17f) * n * a;
            alpha = alpha * (1.0f - a) + a;
        }
    }
    [loop]
    for (int s = 0; s < 59; s++) {
        const float a = float(s) * 2.39996f;
        const float b = sfx_hash21(float2(5.4f, float(s)));
        const float u = frac(time * 0.6f + b);
        const float2 radial = float2(cos(a), sin(a));
        const float2 v = radial * (0.156f + 0.25f * u + 0.049f * b);
        const float y = u * (1.0f - u) * (1.11f + 0.72f * b);
        const float3 delta = float3(v.x, y, v.y) - ro;
        const float z = dot(delta, rd);
        const float3 d = delta - rd * z;
        if (z < hit.t && dot(d, d) < 0.0005f) {
            const float radius2 = dot(d, d);
            colour += glow * kick * (0.12f * exp(-radius2 * 13000.0f) + 1.94f * exp(-radius2 * 170000.0f)) * sin(3.14159f * u);
        }
    }
    return float4(colour, alpha);
}

#endif
