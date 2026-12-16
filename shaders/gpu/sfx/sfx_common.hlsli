#ifndef SFX_COMMON_HLSLI
#define SFX_COMMON_HLSLI

// Effect volumes (RFC 0038, since 0.47.0): the shared helpers of rustlab's SFX Lab, ported from WGSL by hand.
//
// Ported from https://github.com/octopus7/rustlab, sfxlab/src/common.wgsl and sfxlab/src/light.wgsl.
// Copyright (c) 2026 octopus7. MIT License; the full notice is in THIRD_PARTY_NOTICES.md at the repository's root.
//
// The port keeps the arithmetic. WGSL's `M * v` with a column-built mat2x2f is `mul(v, M)` with the same four values,
// and `v * M` is `mul(M, v)`; sfx_rotate_* spell both out. The including shader declares sfx_noise (the 64^3 R8
// lattice, btbh_gpu_effect_volume_noise_bytes) and sfx_noise_sampler (linear, repeat) before including this file.

static const float sfx_tau = 6.28318530718f;

// The scene's light in the effect's stage, set by the volume's shader before it calls sfx_effect: the sun's direction
// (toward the sun, unit), and the light a lit (not glowing) part takes: sun times its facing plus ambient, as colours.
// The originals light their solid parts with a fixed key; the ports take these, so a stone column is dark at night.
static float3 sfx_sun_direction = float3(-0.45f, 0.72f, 0.59f);
static float3 sfx_sun_colour = float3(1.0f, 1.0f, 1.0f);
static float3 sfx_ambient_colour = float3(0.3f, 0.3f, 0.3f);
// The least light a lit part takes, as a fraction of its own colour (the batch's surface_parameters0.z, 0..1), so that
// stone, water and jelly read at night.
static float sfx_light_floor = 0.0f;

// A lit part's light for a normal n: the sun on it plus the ambient (1 at a clear noon's sun facing it).
float3 sfx_lit(float3 n)
{
    return max(sfx_sun_colour * max(dot(n, sfx_sun_direction), 0.0f) + sfx_ambient_colour, sfx_light_floor);
}

float3 sfx_studio(float3 rd)
{
    return float3(0.018f, 0.021f, 0.033f) + float3(0.022f, 0.025f, 0.031f) * exp(-7.0f * abs(rd.y));
}

float2 sfx_box_range(float3 ro, float3 rd, float3 lo, float3 hi)
{
    const float3 inv = float3(
        abs(rd.x) > 1e-8f ? 1.0f / rd.x : 1e8f,
        abs(rd.y) > 1e-8f ? 1.0f / rd.y : 1e8f,
        abs(rd.z) > 1e-8f ? 1.0f / rd.z : 1e8f);
    const float3 a = (lo - ro) * inv;
    const float3 b = (hi - ro) * inv;
    const float3 near_t = min(a, b);
    const float3 far_t = max(a, b);
    return float2(max(max(near_t.x, near_t.y), max(near_t.z, 0.0f)), min(min(far_t.x, far_t.y), far_t.z));
}

float sfx_noise3(float3 p)
{
    const float3 f = frac(p);
    const float3 uv = floor(p) + f * f * (3.0f - 2.0f * f) + 0.5f;
    return sfx_noise.SampleLevel(sfx_noise_sampler, uv / 64.0f, 0.0f);
}

float sfx_fbm3(float3 p)
{
    return 0.57f * sfx_noise3(p) + 0.29f * sfx_noise3(p.yzx * 2.03f + float3(17.7f, 9.2f, 7.2f))
         + 0.14f * sfx_noise3(p.zxy * 4.11f + float3(29.6f, 5.3f, 7.6f));
}

float sfx_hash21(float2 p)
{
    float3 v = frac(p.xyx * 0.1031f);
    v += dot(v, v.yzx + 33.33f);
    return frac((v.x + v.y) * v.z);
}

float sfx_noise2(float2 p)
{
    const int2 i = int2(floor(p));
    const float2 f = frac(p);
    const float2 u = f * f * (3.0f - 2.0f * f);
    const float a = lerp(sfx_hash21(float2(i)), sfx_hash21(float2(i + int2(1, 0))), u.x);
    const float b = lerp(sfx_hash21(float2(i + int2(0, 1))), sfx_hash21(float2(i + int2(1, 1))), u.x);
    return lerp(a, b, u.y);
}

float sfx_fbm(float2 p)
{
    float2 v = p;
    float sum = 0.0f;
    float weight = 8.0f / 15.0f;
    [unroll]
    for (int i = 0; i < 4; i++) {
        sum += weight * sfx_noise2(v);
        // WGSL: mat2x2f(1.6, 1.2, -1.2, 1.6) * v + (3.4, 7.9).
        v = float2(1.6f * v.x - 1.2f * v.y, 1.2f * v.x + 1.6f * v.y) + float2(3.4f, 7.9f);
        weight *= 0.5f;
    }
    return sum;
}

// light.wgsl. fxRotate(a) * v: the vector turned by a; v * fxRotate(a): turned by -a.
float2 sfx_rotate_times(float a, float2 v)
{
    const float c = cos(a);
    const float s = sin(a);
    return float2(c * v.x - s * v.y, s * v.x + c * v.y);
}

float2 sfx_times_rotate(float2 v, float a)
{
    const float c = cos(a);
    const float s = sin(a);
    return float2(c * v.x + s * v.y, -s * v.x + c * v.y);
}

float2 sfx_polar(float a)
{
    return float2(cos(a), sin(a));
}

float sfx_rod(float3 p, float3 a, float3 b)
{
    const float3 v = b - a;
    return length(p - a - v * clamp(dot(p - a, v) / max(dot(v, v), 1e-9f), 0.0f, 1.0f));
}

float sfx_plane(float3 ro, float3 rd, float3 normal, float h)
{
    const float d = dot(normal, rd);
    if (abs(d) < 1e-5f) {
        return -1.0f;
    }
    return (h - dot(normal, ro)) / d;
}

float2 sfx_ball(float3 ro, float3 rd, float radius)
{
    const float d = dot(ro, rd);
    const float det = d * d - dot(ro, ro) + radius * radius;
    if (det < 0.0f) {
        return float2(1.0f, -1.0f);
    }
    return -d + float2(-1.0f, 1.0f) * sqrt(det);
}

float3 sfx_trail(float3 ro, float3 rd, float3 a, float3 b)
{
    const float3 delta = a - ro;
    const float3 v = b - a;
    const float3 side = delta - rd * dot(delta, rd);
    const float3 span = v - rd * dot(v, rd);
    const float h = clamp(-dot(side, span) / max(1e-12f, dot(span, span)), 0.0f, 1.0f);
    return float3(length(side + h * span), h, dot(delta + v * h, rd));
}

float sfx_ray(float3 delta, float3 rd)
{
    return length(delta - rd * dot(delta, rd));
}

float sfx_glow(float distance, float width)
{
    const float d = abs(distance) / width;
    return exp(-d * d) + 0.36f * exp(-d * 0.42f) + 0.055f * exp(-d * 0.12f);
}

float sfx_star(float3 delta, float3 rd, float w)
{
    const float3 perpendicular = normalize(float3(rd.z, 0.0f, -rd.x) + float3(1e-7f, 0.0f, 0.0f));
    const float2 d = abs(float2(dot(delta, perpendicular), dot(delta, cross(rd, perpendicular)))) / w;
    const float r = length(d);
    return 1.7f * exp(-r * r) + 0.64f * exp(-r * 0.34f)
        + 0.82f * exp(-min(d.x, d.y) * 3.4f - max(d.x, d.y) * 0.126f);
}

float3 sfx_brass(float3 n, float3 rd, float3 tint)
{
    const float3 r = reflect(rd, n);
    const float fresnel = pow(1.0f - clamp(-dot(n, rd), 0.0f, 1.0f), 3.0f);
    const float edge = pow(max(0.0f, dot(r, normalize(float3(-0.8f, 0.45f, 0.42f)))), 24.0f);
    const float strip = exp(-37.0f * (r.x - 0.32f) * (r.x - 0.32f)) * abs(r.z);
    const float sky = 0.12f + 0.5f * smoothstep(-0.16f, 0.55f, r.y) + 0.32f * exp(-26.0f * abs(r.y + 0.16f));
    return tint * (sky + 0.46f * fresnel + 0.51f * strip + 0.91f * edge) + float3(0.49f, 0.43f, 0.32f) * (edge + strip * strip);
}

#endif
