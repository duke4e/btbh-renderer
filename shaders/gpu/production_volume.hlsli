// Lit volumes (RFC 0019 phase 1): what the froxel, integrate, apply and analytic passes share. src/gpu/btbh_gpu_volumes.h
// holds the C copy every function here follows (the renderer packs the blocks with it, the tests check the GPU against
// it).

#ifndef PRODUCTION_VOLUME_HLSLI
#define PRODUCTION_VOLUME_HLSLI

#define VOLUME_SHAPE_ELLIPSOID 0u
#define VOLUME_SHAPE_BOX 1u
#define VOLUME_SHAPE_GAUSSIAN 2u
#define VOLUME_FLAG_UNLIT 1u
#define VOLUME_FLAG_NO_LOCAL_LIGHTS 2u
#define VOLUME_FLAG_CLEARS 4u
#define VOLUME_FIELD_ALONG_VIEW 1u
#define VOLUME_FIELD_INVERT 2u
#define VOLUME_FIELD_UNLIT 4u
#define VOLUME_FIELD_NO_LOCAL_LIGHTS 8u
#define VOLUME_FIELD_BY_HEIGHT 16u
#define VOLUME_CONTROL_NO_TEMPORAL 1u
#define VOLUME_CONTROL_GLOBAL_UNLIT 2u
#define VOLUME_CONTROL_SHADOW 4u
#define VOLUME_CONTROL_FOUR_TAPS 8u
// (Since 0.51.0) BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS.
#define VOLUME_CONTROL_THIN 16u
#define VOLUME_THIN_STEPS 8u
#define VOLUME_BOX_BITS 10u
#define VOLUME_BOX_MASK 1023u
#define VOLUME_HEIGHT_EXPONENT_LIMIT 30.0f
#define VOLUME_SUN_MIN_RISE 0.02f
#define VOLUME_GAUSSIAN_K 4.5f
#define VOLUME_GAUSSIAN_FLOOR 0.011108996538242f
#define VOLUME_CURVE_EPSILON 0.0001f
#define VOLUME_EMPTY 0.000001f
#define VOLUME_INVERSE_PI 0.318309886183791f
// (Since 0.19.1) the most light a medium scatters a unit of opacity: half float's largest, so that the RGBA16F scatter
// grid and the HDR target stay finite whatever the light scales (BTBH_VOLUME_LIGHT_LIMIT).
#define VOLUME_LIGHT_LIMIT 65504.0f

// One field (btbh_gpu_volumes.h's BTBHVolumeFieldUniforms).
struct VolumeField
{
    // min x, min z, max x, max z (all 0 without a texture: everywhere)
    float4 rect;
    // bottom, top, top_softness, profile_exponent
    float4 profile;
    // albedo rgb, density
    float4 albedo_density;
    // emission rgb, phase_g
    float4 emission_g;
    // noise_offset xyz, noise_strength
    float4 noise;
    // noise_frequency, anchor_height, write_blend, 0
    float4 misc;
    // channel, flags, has texture, has previous texture
    uint4 info;
};

// ---- The grid ----

// The view depth at s (0..1 across the slices); depth: near, far, the curve's constant.
float volume_depth_at(float4 depth, float s)
{
    if (depth.z < VOLUME_CURVE_EPSILON)
    {
        return depth.x + (depth.y - depth.x) * s;
    }
    return depth.x + (depth.y - depth.x) * (exp(depth.z * s) - 1.0f) / (exp(depth.z) - 1.0f);
}

float volume_slice_of(float4 depth, float z)
{
    const float t = (z - depth.x) / (depth.y - depth.x);
    if (depth.z < VOLUME_CURVE_EPSILON)
    {
        return t;
    }
    return log(1.0f + t * (exp(depth.z) - 1.0f)) / depth.z;
}

// A column's ray from the camera (the inverse's third column, clip (0, 0, 1, 0)): its unit direction to the column's
// point on the far plane (ndc depth 1; with an infinite far plane the inverse's direction), the camera's view depth (0)
// and the view depth gained per unit along it (view_projection's fourth row is the clip w). btbh_volume_ray.
struct VolumeRay
{
    float3 origin;
    float3 direction;
    float origin_depth;
    float depth_step;
};

VolumeRay volume_ray(float4x4 inverse_view_projection, float4x4 view_projection, float2 ndc)
{
    const float4 c = mul(inverse_view_projection, float4(0.0f, 0.0f, 1.0f, 0.0f));
    const float4 f = mul(inverse_view_projection, float4(ndc, 1.0f, 1.0f));
    VolumeRay ray;
    ray.origin = c.xyz / c.w;
    const float3 way = abs(f.w) > 1.0e-20f ? f.xyz / f.w - ray.origin : f.xyz;
    const float way_length = max(length(way), 1.0e-30f);
    float step = dot(view_projection[3].xyz, way) / way_length;
    const float side = step < 0.0f ? -1.0f : 1.0f;
    ray.direction = side * way / way_length;
    ray.origin_depth = dot(view_projection[3], float4(ray.origin, 1.0f));
    ray.depth_step = step * side;
    return ray;
}

float3 volume_ray_at(VolumeRay ray, float z)
{
    return ray.origin + ray.direction * ((z - ray.origin_depth) / ray.depth_step);
}

// A froxel's point at continuous grid coordinates (texel centres at +0.5; y down from the top).
float3 volume_froxel_point(float4x4 inverse_view_projection, float4x4 view_projection, uint3 grid, float4 depth,
    float3 coordinate)
{
    const float2 uv = coordinate.xy / float2(grid.xy);
    const VolumeRay ray = volume_ray(inverse_view_projection, view_projection, float2(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f));
    return volume_ray_at(ray, volume_depth_at(depth, coordinate.z / (float)grid.z));
}

// ---- Noise ----

uint volume_hash3(int3 cell)
{
    uint hash = (uint)cell.x * 0x8da6b343u ^ (uint)cell.y * 0xd8163841u ^ (uint)cell.z * 0xcb1ab31fu;
    hash ^= hash >> 15;
    hash *= 0x2c1b3c6du;
    hash ^= hash >> 12;
    hash *= 0x297a2d39u;
    hash ^= hash >> 15;
    return hash;
}

float volume_lattice(int3 cell)
{
    return (float)(volume_hash3(cell) & 0x00ffffffu) * (2.0f / 16777216.0f) - 1.0f;
}

float volume_value_noise(float3 p)
{
    const float3 cell = floor(p);
    const int3 i = (int3)cell;
    const float3 t = p - cell;
    const float3 w = t * t * (3.0f - 2.0f * t);
    const float c000 = volume_lattice(i);
    const float c100 = volume_lattice(i + int3(1, 0, 0));
    const float c010 = volume_lattice(i + int3(0, 1, 0));
    const float c110 = volume_lattice(i + int3(1, 1, 0));
    const float c001 = volume_lattice(i + int3(0, 0, 1));
    const float c101 = volume_lattice(i + int3(1, 0, 1));
    const float c011 = volume_lattice(i + int3(0, 1, 1));
    const float c111 = volume_lattice(i + int3(1, 1, 1));
    const float x00 = c000 + (c100 - c000) * w.x;
    const float x10 = c010 + (c110 - c010) * w.x;
    const float x01 = c001 + (c101 - c001) * w.x;
    const float x11 = c011 + (c111 - c011) * w.x;
    const float y0 = x00 + (x10 - x00) * w.y;
    const float y1 = x01 + (x11 - x01) * w.y;
    return y0 + (y1 - y0) * w.z;
}

float volume_noise(float3 p, uint octaves)
{
    float sum = 0.0f;
    float weight = 0.0f;
    float amplitude = 1.0f;
    float scale = 1.0f;
    [loop]
    for (uint octave = 0u; octave < octaves; ++octave)
    {
        const float shift = 17.31f * (float)octave;
        sum += amplitude * volume_value_noise(p * scale + shift);
        weight += amplitude;
        amplitude *= 0.5f;
        scale *= 2.0f;
    }
    return weight > 0.0f ? sum / weight : 0.0f;
}

float volume_noise_factor(float strength, float frequency, float3 offset, float3 p, uint octaves)
{
    if (strength <= 0.0f)
    {
        return 1.0f;
    }
    return max(0.0f, 1.0f + strength * volume_noise(p * frequency + offset, octaves));
}

#if defined(BTBH_VOLUME_CHURN) && BTBH_VOLUME_CHURN
// (Since 0.32.0, RFC 0029: the churn variants.) A lattice value turned in place by turn = (cos, sin): today's value a
// (the hash's low 24 bits, volume_lattice's) and the hash's top byte b, a * turn.x + b * turn.y; (1, 0) gives
// volume_lattice's value to the bit. btbh_gpu_volumes.h's btbh_volume_lattice_turned.
float volume_lattice_turned(int3 cell, float2 turn)
{
    const uint hash = volume_hash3(cell);
    const float a = (float)(hash & 0x00ffffffu) * (2.0f / 16777216.0f) - 1.0f;
    const float b = (float)(hash >> 24) * (2.0f / 256.0f) - (255.0f / 256.0f);
    return a * turn.x + b * turn.y;
}

float volume_value_noise_turned(float3 p, float2 turn)
{
    const float3 cell = floor(p);
    const int3 i = (int3)cell;
    const float3 t = p - cell;
    const float3 w = t * t * (3.0f - 2.0f * t);
    const float c000 = volume_lattice_turned(i, turn);
    const float c100 = volume_lattice_turned(i + int3(1, 0, 0), turn);
    const float c010 = volume_lattice_turned(i + int3(0, 1, 0), turn);
    const float c110 = volume_lattice_turned(i + int3(1, 1, 0), turn);
    const float c001 = volume_lattice_turned(i + int3(0, 0, 1), turn);
    const float c101 = volume_lattice_turned(i + int3(1, 0, 1), turn);
    const float c011 = volume_lattice_turned(i + int3(0, 1, 1), turn);
    const float c111 = volume_lattice_turned(i + int3(1, 1, 1), turn);
    const float x00 = c000 + (c100 - c000) * w.x;
    const float x10 = c010 + (c110 - c010) * w.x;
    const float x01 = c001 + (c101 - c001) * w.x;
    const float x11 = c011 + (c111 - c011) * w.x;
    const float y0 = x00 + (x10 - x00) * w.y;
    const float y1 = x01 + (x11 - x01) * w.y;
    return y0 + (y1 - y0) * w.z;
}

// volume_noise with octave k's lattice turned: octave 0 by turns.xy, octave 1 by turns.zw, octave 2 by turn2
// (btbh_volume_noise_turned).
float volume_noise_turned(float3 p, uint octaves, float4 turns, float2 turn2)
{
    float sum = 0.0f;
    float weight = 0.0f;
    float amplitude = 1.0f;
    float scale = 1.0f;
    [loop]
    for (uint octave = 0u; octave < octaves; ++octave)
    {
        const float shift = 17.31f * (float)octave;
        const float2 turn = octave == 0u ? turns.xy : (octave == 1u ? turns.zw : turn2);
        sum += amplitude * volume_value_noise_turned(p * scale + shift, turn);
        weight += amplitude;
        amplitude *= 0.5f;
        scale *= 2.0f;
    }
    return weight > 0.0f ? sum / weight : 0.0f;
}

float volume_noise_factor_turned(float strength, float frequency, float3 offset, float3 p, uint octaves, float4 turns,
    float2 turn2)
{
    if (strength <= 0.0f)
    {
        return 1.0f;
    }
    return max(0.0f, 1.0f + strength * volume_noise_turned(p * frequency + offset, octaves, turns, turn2));
}
#endif

// The cloud layer's noise (production_surface.hlsli's btbh_detail_noise).
float volume_cloud_hash(float2 cell)
{
    const int2 integer_cell = (int2)cell;
    uint hash = (uint)integer_cell.x * 0x8da6b343u ^ (uint)integer_cell.y * 0xd8163841u;
    hash ^= hash >> 15;
    hash *= 0x2c1b3c6du;
    hash ^= hash >> 12;
    hash *= 0x297a2d39u;
    hash ^= hash >> 15;
    return (float)(hash & 0x00ffffffu) * (1.0f / 16777216.0f);
}

float volume_cloud_noise(float2 value)
{
    const float2 cell = floor(value);
    const float2 fraction = value - cell;
    const float2 curve = fraction * fraction * (3.0f - 2.0f * fraction);
    const float a = volume_cloud_hash(cell);
    const float b = volume_cloud_hash(cell + float2(1.0f, 0.0f));
    const float c = volume_cloud_hash(cell + float2(0.0f, 1.0f));
    const float d = volume_cloud_hash(cell + float2(1.0f, 1.0f));
    return lerp(lerp(a, b, curve.x), lerp(c, d, curve.x), curve.y);
}

// ---- Shapes, profiles, phase ----

// Henyey-Greenstein's phase times 4 pi; cos_theta between the light's travel and the way to the eye.
float volume_phase(float g, float cos_theta)
{
    const float g2 = g * g;
    const float d = max(1.0f + g2 - 2.0f * g * cos_theta, 0.0001f);
    return (1.0f - g2) / (d * sqrt(d));
}

float volume_smoothstep(float edge0, float edge1, float x)
{
    const float t = saturate((x - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

// A field's height profile at y.
float volume_profile(VolumeField field, float y)
{
    if (y < field.profile.x)
    {
        return 0.0f;
    }
    if (y <= field.profile.y)
    {
        if (field.profile.w <= 0.0f)
        {
            return 1.0f;
        }
        return pow((y - field.profile.x) / (field.profile.y - field.profile.x), field.profile.w);
    }
    if (field.profile.z <= 0.0f)
    {
        return 0.0f;
    }
    return 1.0f - volume_smoothstep(field.profile.y, field.profile.y + field.profile.z, y);
}

// Where a field's texture is read for p, the camera at c.
float2 volume_field_point(VolumeField field, float3 c, float3 p)
{
    if ((field.info.y & VOLUME_FIELD_ALONG_VIEW) == 0u)
    {
        return p.xz;
    }
    const float dy = p.y - c.y;
    if (abs(dy) < 0.000001f)
    {
        return p.xz;
    }
    const float t = (field.misc.y - c.y) / dy;
    if (!(t > 0.0f))
    {
        return p.xz;
    }
    return c.xz + (p.xz - c.xz) * t;
}

// The field's texture coordinate for a world x, z; false outside its rect.
bool volume_field_uv(VolumeField field, float2 xz, out float2 uv)
{
    if (field.info.z == 0u && all(field.rect == 0.0f))
    {
        uv = float2(0.5f, 0.5f);
        return true;
    }
    uv = (xz - field.rect.xy) / (field.rect.zw - field.rect.xy);
    return all(uv >= 0.0f) && all(uv <= 1.0f);
}

float volume_channel(float4 texel, uint channel)
{
    return channel == 0u ? texel.r : (channel == 1u ? texel.g : (channel == 2u ? texel.b : texel.a));
}

// The height fog's optical depth along a segment (the analytic tier).
float volume_height_integral(float4 height, float y0, float dy, float length)
{
    if (!(height.x > 0.0f))
    {
        return 0.0f;
    }
    const float e0 = min(-height.z * (y0 - height.y), VOLUME_HEIGHT_EXPONENT_LIMIT);
    const float k = height.z * dy;
    if (abs(k * length) < 0.0001f)
    {
        return height.x * exp(e0) * length;
    }
    return height.x * exp(e0) * (1.0f - exp(-k * length)) / k;
}

// (Since 0.19.1) the global medium's share at view depth z, from 0 at start to 1 at start + ramp (a step at start
// without a ramp): btbh_volume_haze_factor. Only asked with a start or a ramp.
float volume_haze_factor(float start, float ramp, float z)
{
    if (ramp > 0.0f)
    {
        return saturate((z - start) / ramp);
    }
    return z >= start ? 1.0f : 0.0f;
}

// (Since 0.19.1) the ramp's two shares, (1 - e^-x) / x and (1 - e^-x (1 + x)) / x^2: their series below |x| 0.5,
// where the closed forms cancel (btbh_volume_ramp_shares).
float2 volume_ramp_shares(float x)
{
    if (abs(x) < 0.5f)
    {
        return float2(
            1.0f + x * (-1.0f / 2.0f + x * (1.0f / 6.0f + x * (-1.0f / 24.0f + x * (1.0f / 120.0f +
                x * (-1.0f / 720.0f + x * (1.0f / 5040.0f + x * (-1.0f / 40320.0f))))))),
            1.0f / 2.0f + x * (-1.0f / 3.0f + x * (1.0f / 8.0f + x * (-1.0f / 30.0f + x * (1.0f / 144.0f +
                x * (-1.0f / 840.0f + x * (1.0f / 5760.0f + x * (-1.0f / 45360.0f))))))));
    }
    const float e = exp(-x);
    return float2((1.0f - e) / x, (1.0f - e * (1.0f + x)) / (x * x));
}

// (Since 0.19.1) the height fog over a ramp: btbh_volume_height_ramp_integral.
float volume_height_ramp_integral(float4 height, float y0, float dy, float span, float c, float width)
{
    if (!(height.x > 0.0f) || !(span > 0.0f))
    {
        return 0.0f;
    }
    const float e0 = min(-height.z * (y0 - height.y), VOLUME_HEIGHT_EXPONENT_LIMIT);
    const float2 shares = volume_ramp_shares(height.z * dy * span);
    const float integral = c * span * shares.x + span * span * shares.y;
    return height.x * exp(e0) * integral / width;
}

// (Since 0.19.1) the global medium's optical depth over a segment, shaped by the start and the ramp:
// btbh_volume_haze_optical.
float volume_haze_optical(float density, float4 height, float y0, float dy, float per_depth, float near_distance,
    float length, float start, float ramp)
{
    const float ta = (start - near_distance) * per_depth;
    const float width = ramp * per_depth;
    const float a = clamp(ta, 0.0f, length);
    const float b = clamp(ta + width, 0.0f, length);
    float optical = density * (length - b) + volume_height_integral(height, y0 + dy * b, dy, length - b);
    if (b > a && width > 0.0f)
    {
        optical += density * ((b - ta) * (b - ta) - (a - ta) * (a - ta)) / (2.0f * width);
        optical += volume_height_ramp_integral(height, y0 + dy * a, dy, b - a, a - ta, width);
    }
    return optical;
}

// A field's profile integrated along a segment (the analytic tier).
float volume_profile_integral(VolumeField field, float y0, float dy, float length)
{
    if (abs(dy) < 0.00001f)
    {
        return volume_profile(field, y0) * length;
    }
    float ya = y0;
    float yb = y0 + dy * length;
    if (ya > yb)
    {
        const float swap = ya;
        ya = yb;
        yb = swap;
    }
    const float bottom = field.profile.x;
    const float top = field.profile.y;
    const float softness = field.profile.z;
    const float exponent = field.profile.w;
    float sum = 0.0f;
    const float a = max(ya, bottom);
    const float b = min(yb, top);
    if (b > a)
    {
        const float span = top - bottom;
        const float ha = (a - bottom) / span;
        const float hb = (b - bottom) / span;
        sum += span * (pow(hb, exponent + 1.0f) - pow(ha, exponent + 1.0f)) / (exponent + 1.0f);
    }
    if (softness > 0.0f)
    {
        const float c = max(ya, top);
        const float d = min(yb, top + softness);
        if (d > c)
        {
            const float uc = (c - top) / softness;
            const float ud = (d - top) / softness;
            const float fc = uc - uc * uc * uc + 0.5f * uc * uc * uc * uc;
            const float fd = ud - ud * ud * ud + 0.5f * ud * ud * ud * ud;
            sum += softness * (fd - fc);
        }
    }
    return sum / abs(dy);
}

// Whether a view's full-screen pass owns the pixel at uv (btbh_volume_owner_keeps): first and second are the views'
// halves as planes in uv (w of first the drawing view's index, w of second 1 with two views); with two views the pixel
// is the one whose plane gives the larger signed distance, the first view's on a tie; one view keeps its half (zero
// planes: everything). Both draws evaluate the same two sums, so exactly one keeps each pixel.
bool volume_owner_keeps(float4 first, float4 second, float2 uv)
{
    const float a = first.x * uv.x + first.y * uv.y + first.z;
    if (second.w < 0.5f)
    {
        return a >= 0.0f;
    }
    const float b = second.x * uv.x + second.y * uv.y + second.z;
    return first.w < 0.5f ? a >= b : b > a;
}

// (Since 0.51.0, BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS) where in slice k's share of the media a point f (0..1) of the way
// through the slice lies: knots, the shares gathered by its quarters, joined by straight lines (btbh_volume_thin_share).
float volume_thin_share(float f, float3 knots)
{
    const float x = saturate(f) * 4.0f;
    if (x < 1.0f)
    {
        return knots.x * x;
    }
    if (x < 2.0f)
    {
        return lerp(knots.x, knots.y, x - 1.0f);
    }
    return x < 3.0f ? lerp(knots.y, knots.z, x - 2.0f) : lerp(knots.z, 1.0f, x - 3.0f);
}

// The opacity cap: (S, T) scaled so that 1 - T is at most cap.
float4 volume_cap(float4 result, float cap)
{
    const float opacity = 1.0f - result.a;
    if (opacity > cap && opacity > 0.000001f)
    {
        result.rgb *= cap / opacity;
        result.a = 1.0f - cap;
    }
    return result;
}

#endif
