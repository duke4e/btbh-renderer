// Lit volumes (RFC 0019 phase 1): the froxel pass, one thread a froxel of one view's grid. At the froxel's centre it
// takes the medium (the global medium and height fog, the two fields, the local volumes whose froxel box holds it, the
// CLEARS volumes thinning the first two) and the light (the sun through its shadow map, the clouds and the height fog's
// sun-ward transmittance; the sky; the lamps and point lights). The sun map is read once a froxel at a point jittered
// within it, and that visibility is blended with the last frame's (reprojected through the view's last camera): the
// only thing the grid keeps over frames, so a moving volume, a changing light or a new colour shows at once. Writes
// scatter_output = (light scattered per unit extinction, extinction), emission_output = (emission per unit length, the
// local volumes' extinction) and visibility_output.r. btbh_gpu_volumes.h's btbh_volume_froxel is the reference (for a
// given visibility).
//
// (Since 0.20.0) production_volume_froxel_global_cap.comp is this source with BTBH_VOLUME_GLOBAL_CAP 1, the pass of a
// setting whose global medium takes its own cap (BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL): where a froxel holds
// the global medium it folds the emission into the light (scatter_output.rgb the whole source per unit extinction),
// stores the global medium's colour (its source per unit of its own extinction) and extinction in emission_output, the
// local volumes' share of the rest's extinction (the fields' and theirs) in 255ths in visibility_output.g, and 1 in
// visibility_output.b
// (btbh_volume_froxel_global_cap is its reference). Without the define this source is what it was, to the byte.
//
// (Since 0.29.0, RFC 0019 phase 2) production_volume_froxel_anchor.comp is this source with BTBH_VOLUME_ANCHOR 1, and
// production_volume_froxel_global_cap_anchor.comp with both defines: the passes of a frame with an anchored field
// (ALONG_VIEW and ANCHOR_LIFT, with the window's volume anchor set), which read the heightfield in slot 6 (the records
// move to 7) and the anchor's block after the froxel block (production_volume_anchor.hlsli). Without the define this
// source is what it was, to the byte.
//
// (Since 0.32.0, RFC 0029) production_volume_froxel_anchor_churn.comp and
// production_volume_froxel_global_cap_anchor_churn.comp are the anchor variants with BTBH_VOLUME_CHURN 1: the passes of
// a frame with a churning field or volume, or an anchored slab (btbh_gpu_window_scene_set_volume_churn,
// BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB), which turn the noise's lattice of the media the churn names, read an
// ANCHOR_SLAB field's profile over the anchor (one heightfield read a froxel for both fields) and take the churn's block
// after the anchor's. Without the define this source is what it was, to the byte.
//
// (Since 0.33.0, RFC 0030) production_volume_froxel_shares.comp and production_volume_froxel_global_cap_shares.comp are
// this source and the global-cap variant with BTBH_VOLUME_SHARES 1, and
// production_volume_froxel_anchor_churn_shares.comp and production_volume_froxel_global_cap_anchor_churn_shares.comp
// the churn variants with it: the passes of a frame
// with a field's share of the lamps (btbh_gpu_window_scene_set_volume_lights) or a clearing's share
// (BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE), the first pair without a churn or an anchor to read (the slots and block of the
// pass without them), the second with one. A field's lamps and point lights take its share, its block's misc.w (the
// global medium and the local volumes take local_light_scale alone), and a clearing thins by its share, its record's
// density (1 for CLEARS alone). No new slot or block. Without the define this source is what it was, to the byte.

// (Since 0.51.0) with VOLUME_CONTROL_THIN (BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS) the height fog and the local volumes are
// taken as their average over the slice instead of at its middle, the light at the middle of what the slice holds, and
// the share of the slice's extinction gathered by its quarters goes to visibility_output.gba, which the apply pass reads
// (the global-cap variant has a alone left: the share gathered by the half).

#ifndef BTBH_VOLUME_GLOBAL_CAP
#define BTBH_VOLUME_GLOBAL_CAP 0
#endif
#ifndef BTBH_VOLUME_ANCHOR
#define BTBH_VOLUME_ANCHOR 0
#endif
#ifndef BTBH_VOLUME_CHURN
#define BTBH_VOLUME_CHURN 0
#endif
#if BTBH_VOLUME_CHURN && !BTBH_VOLUME_ANCHOR
#error "BTBH_VOLUME_CHURN needs BTBH_VOLUME_ANCHOR"
#endif
#ifndef BTBH_VOLUME_SHARES
#define BTBH_VOLUME_SHARES 0
#endif
#if BTBH_VOLUME_SHARES && BTBH_VOLUME_ANCHOR && !BTBH_VOLUME_CHURN
#error "BTBH_VOLUME_SHARES with BTBH_VOLUME_ANCHOR needs BTBH_VOLUME_CHURN (the churn variant's shares variant)"
#endif

#include "production_volume.hlsli"

Texture2D<float4> field0_texture : register(t0, space0);
SamplerState field0_sampler : register(s0, space0);
Texture2D<float4> field0_previous_texture : register(t1, space0);
SamplerState field0_previous_sampler : register(s1, space0);
Texture2D<float4> field1_texture : register(t2, space0);
SamplerState field1_sampler : register(s2, space0);
Texture2D<float4> field1_previous_texture : register(t3, space0);
SamplerState field1_previous_sampler : register(s3, space0);
// The last frame's sun visibility (r), or a fallback never read (camera_position.w 0).
Texture3D<float4> visibility_texture : register(t4, space0);
SamplerState visibility_sampler : register(s4, space0);
// The view's sun map through a comparison sampler, or a fallback never read (no VOLUME_CONTROL_SHADOW).
Texture2D<float> shadow_texture : register(t5, space0);
SamplerComparisonState shadow_sampler : register(s5, space0);

// btbh_gpu_volumes.h's BTBHVolumeRecord.
struct VolumeRecord
{
    float4 center_density;
    float4 inverse_x;
    float4 inverse_y;
    float4 inverse_z;
    float4 albedo_g;
    float4 emission_falloff;
    float4 noise_light;
    uint4 info;
};
#if BTBH_VOLUME_ANCHOR
// The volume anchor's heightfield (r its height), after the sampled textures; the records' buffer after it.
Texture2D<float4> volume_anchor_texture : register(t6, space0);
SamplerState volume_anchor_sampler : register(s6, space0);
StructuredBuffer<VolumeRecord> records : register(t7, space0);
#else
StructuredBuffer<VolumeRecord> records : register(t6, space0);
#endif

[[vk::image_format("rgba16f")]] RWTexture3D<float4> scatter_output : register(u0, space1);
[[vk::image_format("rgba16f")]] RWTexture3D<float4> emission_output : register(u1, space1);
[[vk::image_format("rgba8")]] RWTexture3D<float4> visibility_output : register(u2, space1);

// btbh_gpu_volumes.h's BTBHVolumeFroxelUniforms.
cbuffer FroxelUniforms : register(b0, space2)
{
    float4x4 inverse_view_projection;
    float4x4 view_projection;
    float4x4 previous_view_projection;
    // xyz the camera, w 1 when the history is valid
    float4 camera_position;
    // width, height, depth, the view's record count
    uint4 grid;
    // the view's first record, noise octaves, VOLUME_CONTROL_* bits, 0
    uint4 controls;
    // near, far, the slice curve's constant, temporal blend
    float4 depth;
    // the sun map's sample offset in froxels
    float4 jitter;
    float4 global_albedo_density;
    float4 global_emission_g;
    // height_density, height_base, height_falloff, the global medium's start (since 0.19.1; 0 without)
    float4 height;
    // sky_scale, local_light_scale, point_light_ceiling, the global medium's ramp (since 0.19.1; 0 without)
    float4 scales;
    VolumeField fields[2];
    // the sun's travel direction, its energy
    float4 sun_direction_energy;
    float4 sun_color;
    float4x4 sun_shadow_matrix;
    // 1 / map width, 1 / map height
    float4 shadow_controls;
    float4 cloud_controls;
    float4 cloud_shape;
    float4 sky;
    float4 lamp_controls;
    float4 lamp_position_reach[40];
    float4 lamp_color_energy[40];
    float4 point_controls;
    float4 point_lights[64];
#if BTBH_VOLUME_ANCHOR
    // btbh_gpu_volumes.h's BTBHVolumeAnchorUniforms (BTBHVolumeFroxelAnchorUniforms).
    float4 volume_anchor_uv;
    float4 volume_anchor_lift;
#endif
#if BTBH_VOLUME_CHURN
    // btbh_gpu_volumes.h's BTBHVolumeChurnUniforms (BTBHVolumeFroxelChurnUniforms).
    float4 volume_churn_turn[2];
    float4 volume_churn_slab;
#endif
};

#if BTBH_VOLUME_ANCHOR
#include "production_volume_anchor.hlsli"
#endif

float volume_field_texel(uint index, bool previous, float2 uv)
{
    float4 texel;
    if (index == 0u)
    {
        texel = previous
            ? field0_previous_texture.SampleLevel(field0_previous_sampler, uv, 0.0f)
            : field0_texture.SampleLevel(field0_sampler, uv, 0.0f);
    }
    else
    {
        texel = previous
            ? field1_previous_texture.SampleLevel(field1_previous_sampler, uv, 0.0f)
            : field1_texture.SampleLevel(field1_sampler, uv, 0.0f);
    }
    return volume_channel(texel, fields[index].info.x);
}

float volume_field_value(uint index, float2 uv)
{
    const VolumeField field = fields[index];
    float value = 1.0f;
    if (field.info.z != 0u)
    {
        value = volume_field_texel(index, false, uv);
        if (field.info.w != 0u)
        {
            const float previous = volume_field_texel(index, true, uv);
            value = previous + (value - previous) * field.misc.z;
        }
    }
    if ((field.info.y & VOLUME_FIELD_INVERT) != 0u)
    {
        value = 1.0f - value;
    }
    return value;
}

bool volume_box_holds(uint4 info, uint3 froxel)
{
    const uint3 low = uint3(info.z & VOLUME_BOX_MASK, (info.z >> VOLUME_BOX_BITS) & VOLUME_BOX_MASK,
        (info.z >> (2u * VOLUME_BOX_BITS)) & VOLUME_BOX_MASK);
    const uint3 high = uint3(info.w & VOLUME_BOX_MASK, (info.w >> VOLUME_BOX_BITS) & VOLUME_BOX_MASK,
        (info.w >> (2u * VOLUME_BOX_BITS)) & VOLUME_BOX_MASK);
    return all(froxel >= low) && all(froxel <= high);
}

float volume_shape_weight(VolumeRecord record, float3 p, out float r)
{
    const float3 d = p - record.center_density.xyz;
    const float3 q = float3(dot(record.inverse_x.xyz, d), dot(record.inverse_y.xyz, d), dot(record.inverse_z.xyz, d));
    const float edge = record.inverse_x.w;
    float weight = 0.0f;
    if (record.info.x == VOLUME_SHAPE_BOX)
    {
        const float3 a = abs(q);
        r = max(a.x, max(a.y, a.z));
        if (r < 1.0f)
        {
            weight = 1.0f;
            if (edge > 0.0f)
            {
                weight = (1.0f - volume_smoothstep(1.0f - edge, 1.0f, a.x)) *
                    (1.0f - volume_smoothstep(1.0f - edge, 1.0f, a.y)) *
                    (1.0f - volume_smoothstep(1.0f - edge, 1.0f, a.z));
            }
        }
    }
    else
    {
        const float r2 = dot(q, q);
        r = sqrt(r2);
        if (r2 < 1.0f)
        {
            weight = record.info.x == VOLUME_SHAPE_GAUSSIAN
                ? (exp(-VOLUME_GAUSSIAN_K * r2) - VOLUME_GAUSSIAN_FLOOR) / (1.0f - VOLUME_GAUSSIAN_FLOOR)
                : (edge > 0.0f ? 1.0f - volume_smoothstep(1.0f - edge, 1.0f, r) : 1.0f);
        }
    }
    return weight;
}

struct VolumeMedium
{
    float extinction;
    float3 scatter;
    float3 scatter_local;
    float phase_weight;
    float phase_sum;
    float3 emission;
    float local_extinction;
#if BTBH_VOLUME_GLOBAL_CAP
    // The global medium's share of the extinction.
    float global_extinction;
#endif
    // (Since 0.51.0, VOLUME_CONTROL_THIN) the extinction taken over the slice (the height fog's, the local volumes'), its
    // parts gathered by the slice's quarters and its moment (times the way through the slice, 0..1).
    float thin_extinction;
    float3 thin_knots;
    float thin_moment;
};

void volume_medium_add(inout VolumeMedium medium, float sigma, float3 albedo, float g, float3 emission,
    float light_scale, bool lit, bool local_lights)
{
    if (sigma <= 0.0f)
    {
        return;
    }
    medium.extinction += sigma;
    medium.emission += sigma * emission;
    if (!lit)
    {
        return;
    }
    const float3 s = float3(sigma * albedo.x * light_scale, sigma * albedo.y * light_scale,
        sigma * albedo.z * light_scale);
    medium.scatter += s;
    if (local_lights)
    {
        medium.scatter_local += s;
    }
    const float weight = (s.x + s.y + s.z) * (1.0f / 3.0f);
    medium.phase_weight += weight;
    medium.phase_sum += weight * g;
}

// (Since 0.51.0) a volume over a slice, from start on along way (the whole slice): its average weight, that times its
// average r, its weight's moment and the parts of the average gathered by the slice's quarters. The part of the slice
// inside the shape is cut in VOLUME_THIN_STEPS, each taken at its middle and shared out over the quarters it spans, so a
// sheet far thinner than the slice counts in full (btbh_volume_thin_weight).
struct VolumeThin
{
    float weight;
    float weight_r;
    float moment;
    float3 knots;
};

VolumeThin volume_thin_weight(VolumeRecord record, float3 start, float3 way)
{
    VolumeThin thin;
    thin.weight = 0.0f;
    thin.weight_r = 0.0f;
    thin.moment = 0.0f;
    thin.knots = 0.0f;
    const float3 d = start - record.center_density.xyz;
    const float3 a = float3(dot(record.inverse_x.xyz, d), dot(record.inverse_y.xyz, d), dot(record.inverse_z.xyz, d));
    const float3 b = float3(dot(record.inverse_x.xyz, way), dot(record.inverse_y.xyz, way),
        dot(record.inverse_z.xyz, way));
    float t0 = 0.0f;
    float t1 = 1.0f;
    if (record.info.x == VOLUME_SHAPE_BOX)
    {
        [unroll]
        for (uint axis = 0u; axis < 3u; ++axis)
        {
            if (abs(b[axis]) > 0.0000001f)
            {
                const float u0 = (-1.0f - a[axis]) / b[axis];
                const float u1 = (1.0f - a[axis]) / b[axis];
                t0 = max(t0, min(u0, u1));
                t1 = min(t1, max(u0, u1));
            }
            else if (abs(a[axis]) >= 1.0f)
            {
                t1 = -1.0f;
            }
        }
    }
    else
    {
        const float bb = dot(b, b);
        const float ab = dot(a, b);
        const float root = ab * ab - bb * (dot(a, a) - 1.0f);
        if (!(bb > 0.0f) || root <= 0.0f)
        {
            return thin;
        }
        t0 = max(t0, (-ab - sqrt(root)) / bb);
        t1 = min(t1, (-ab + sqrt(root)) / bb);
    }
    const float step = (t1 - t0) / (float)VOLUME_THIN_STEPS;
    if (!(step > 0.0f))
    {
        return thin;
    }
    [loop]
    for (uint index = 0u; index < VOLUME_THIN_STEPS; ++index)
    {
        const float from = t0 + step * (float)index;
        const float t = from + 0.5f * step;
        float r;
        const float w = volume_shape_weight(record, start + way * t, r) * step;
        thin.weight += w;
        thin.weight_r += w * r;
        thin.moment += w * t;
        thin.knots += w * saturate((float3(0.25f, 0.5f, 0.75f) - from) / step);
    }
    return thin;
}

VolumeMedium volume_medium_at(uint3 froxel, float3 p, bool thin_layers)
{
    VolumeMedium medium;
    medium.extinction = 0.0f;
    medium.scatter = 0.0f;
    medium.scatter_local = 0.0f;
    medium.phase_weight = 0.0f;
    medium.phase_sum = 0.0f;
    medium.emission = 0.0f;
    medium.local_extinction = 0.0f;
#if BTBH_VOLUME_GLOBAL_CAP
    medium.global_extinction = 0.0f;
#endif
    medium.thin_extinction = 0.0f;
    medium.thin_knots = 0.0f;
    medium.thin_moment = 0.0f;
    float3 slice_start = 0.0f;
    float3 slice_way = 0.0f;
    [branch]
    if (thin_layers)
    {
        const float2 column = float2(froxel.xy) + 0.5f;
        slice_start = volume_froxel_point(inverse_view_projection, view_projection, grid.xyz, depth,
            float3(column, (float)froxel.z));
        slice_way = volume_froxel_point(inverse_view_projection, view_projection, grid.xyz, depth,
            float3(column, (float)froxel.z + 1.0f)) - slice_start;
    }
    const uint octaves = controls.y;
    const uint first = controls.x;
    const uint count = grid.w;
    float clear = 1.0f;
    [loop]
    for (uint index = 0u; index < count; ++index)
    {
        const VolumeRecord record = records[first + index];
        if ((record.info.y & VOLUME_FLAG_CLEARS) == 0u || !volume_box_holds(record.info, froxel))
        {
            continue;
        }
        float r;
        float w = volume_shape_weight(record, p, r);
        if (w > 0.0f)
        {
#if BTBH_VOLUME_CHURN
            w *= volume_churn_noise_factor((record.info.y & VOLUME_FLAG_CHURN) != 0u, record.inverse_y.w,
                record.inverse_z.w, record.noise_light.xyz, p, octaves);
#else
            w *= volume_noise_factor(record.inverse_y.w, record.inverse_z.w, record.noise_light.xyz, p, octaves);
#endif
#if BTBH_VOLUME_SHARES
            // (Since 0.33.0: the clearing's share, its record's density: the host's with CLEARS_SHARE, 1 without.)
            clear *= 1.0f - saturate(w) * record.center_density.w;
#else
            clear *= 1.0f - saturate(w);
#endif
        }
    }
    const bool global_lit = (controls.z & VOLUME_CONTROL_GLOBAL_UNLIT) == 0u;
    float global = global_albedo_density.w;
    float global_thin = 0.0f;
    float3 global_knots = 0.0f;
    [branch]
    if (height.x > 0.0f && thin_layers)
    {
        // (Since 0.51.0: the height fog's average over the slice, and its parts by the quarters.)
        global_thin = volume_height_integral(height, slice_start.y, slice_way.y, 1.0f);
        global_knots = float3(volume_height_integral(height, slice_start.y, slice_way.y, 0.25f),
            volume_height_integral(height, slice_start.y, slice_way.y, 0.5f),
            volume_height_integral(height, slice_start.y, slice_way.y, 0.75f));
        global += global_thin;
    }
    else if (height.x > 0.0f)
    {
        global += height.x * exp(min(-height.z * (p.y - height.y), VOLUME_HEIGHT_EXPONENT_LIMIT));
    }
    // (Since 0.19.1: the start and the ramp, height.w and scales.w, at the point's view depth.)
    [branch]
    if (height.w > 0.0f || scales.w > 0.0f)
    {
        const float haze = volume_haze_factor(height.w, scales.w, mul(view_projection, float4(p, 1.0f)).w);
        global *= haze;
        global_thin *= haze;
        global_knots *= haze;
    }
    // (The height fog's moment from its parts: a quarter's at its middle.)
    medium.thin_extinction = global_thin * clear;
    medium.thin_knots = global_knots * clear;
    medium.thin_moment = clear * (0.875f * global_thin - 0.25f * (global_knots.x + global_knots.y + global_knots.z));
    volume_medium_add(medium, global * clear, global_albedo_density.xyz, global_emission_g.w,
        global_emission_g.xyz, 1.0f, global_lit, true);
#if BTBH_VOLUME_GLOBAL_CAP
    if (global * clear > 0.0f)
    {
        medium.global_extinction = global * clear;
    }
#endif
#if BTBH_VOLUME_ANCHOR
    VolumeAnchorMemo anchor_memo = volume_anchor_memo();
#endif
#if BTBH_VOLUME_CHURN
    // (Since 0.32.0: the anchored slab's lift and slopes at p, one read for both fields.)
    float3 slab = float3(0.0f, 0.0f, 0.0f);
    [branch]
    if (((fields[0].info.y | fields[1].info.y) & VOLUME_FIELD_ANCHOR_SLAB) != 0u)
    {
        slab = volume_anchor_slab(p.xz);
    }
#endif
    [unroll]
    for (uint field_index = 0u; field_index < 2u; ++field_index)
    {
        const VolumeField field = fields[field_index];
        if (!(field.albedo_density.w > 0.0f))
        {
            continue;
        }
#if BTBH_VOLUME_CHURN
        // (An anchored slab's profile at the height over the anchor.)
        const bool slabbed = (field.info.y & VOLUME_FIELD_ANCHOR_SLAB) != 0u;
        const float profile = volume_profile(field, slabbed ? p.y - slab.x : p.y);
#else
        const float profile = volume_profile(field, p.y);
#endif
        if (profile <= 0.0f)
        {
            continue;
        }
        float2 uv;
#if BTBH_VOLUME_ANCHOR
        if (!volume_field_uv(field, volume_anchor_field_point(field, camera_position.xyz, p, anchor_memo), uv))
#else
        if (!volume_field_uv(field, volume_field_point(field, camera_position.xyz, p), uv))
#endif
        {
            continue;
        }
        const float value = volume_field_value(field_index, uv);
        if (value <= 0.0f)
        {
            continue;
        }
#if BTBH_VOLUME_CHURN
        const float noise = volume_churn_noise_factor((field.info.y & VOLUME_FIELD_CHURN) != 0u, field.noise.w,
            field.misc.x, field.noise.xyz, p, octaves);
#else
        const float noise = volume_noise_factor(field.noise.w, field.misc.x, field.noise.xyz, p, octaves);
#endif
        float sigma = field.albedo_density.w * value * profile * noise * clear;
        [branch]
        if ((field.info.y & VOLUME_FIELD_BY_HEIGHT) != 0u)
        {
            // (Since 0.19.1: the density by height crossed, the ray direction's |y|.)
            const float3 to_point = p - camera_position.xyz;
            const float to_point_length = length(to_point);
#if BTBH_VOLUME_CHURN
            // (Since 0.32.0: on an anchored slab the height over the anchor crossed, d.y - grad L . d.xz.)
            const float rise = slabbed ? to_point.y - (slab.y * to_point.x + slab.z * to_point.z) : to_point.y;
            sigma *= to_point_length > 0.000001f ? abs(rise) / to_point_length : 1.0f;
#else
            sigma *= to_point_length > 0.000001f ? abs(to_point.y) / to_point_length : 1.0f;
#endif
        }
        volume_medium_add(medium, sigma, field.albedo_density.xyz, field.emission_g.w, field.emission_g.xyz, 1.0f,
            (field.info.y & VOLUME_FIELD_UNLIT) == 0u, (field.info.y & VOLUME_FIELD_NO_LOCAL_LIGHTS) == 0u);
#if BTBH_VOLUME_SHARES
        // (Since 0.33.0: the field's share of the lamps and point lights, its block's misc.w. What it takes beyond 1
        // joins the local lights' scattering after volume_medium_add, so a share of 1 adds s * 0 and leaves the sum
        // the pass's without the variant, however the compiler contracts it.)
        [branch]
        if (sigma > 0.0f && (field.info.y & (VOLUME_FIELD_UNLIT | VOLUME_FIELD_NO_LOCAL_LIGHTS)) == 0u)
        {
            medium.scatter_local += sigma * field.albedo_density.xyz * (field.misc.w - 1.0f);
        }
#endif
    }
    [loop]
    for (uint volume_index = 0u; volume_index < count; ++volume_index)
    {
        const VolumeRecord record = records[first + volume_index];
        if ((record.info.y & VOLUME_FLAG_CLEARS) != 0u || !volume_box_holds(record.info, froxel))
        {
            continue;
        }
        float r;
        float w;
        float3 noise_point = p;
        VolumeThin thin;
        thin.weight = 0.0f;
        thin.weight_r = 0.0f;
        thin.moment = 0.0f;
        thin.knots = 0.0f;
        [branch]
        if (thin_layers)
        {
            // (Since 0.51.0: the volume's average over the slice, its noise at the middle of what the slice holds.)
            thin = volume_thin_weight(record, slice_start, slice_way);
            w = thin.weight;
            r = w > 0.0f ? thin.weight_r / w : 0.0f;
            noise_point = w > 0.0f ? slice_start + slice_way * (thin.moment / w) : p;
        }
        else
        {
            w = volume_shape_weight(record, p, r);
        }
        if (w <= 0.0f)
        {
            continue;
        }
#if BTBH_VOLUME_CHURN
        const float noise = volume_churn_noise_factor((record.info.y & VOLUME_FLAG_CHURN) != 0u, record.inverse_y.w,
            record.inverse_z.w, record.noise_light.xyz, noise_point, octaves);
#else
        const float noise = volume_noise_factor(record.inverse_y.w, record.inverse_z.w, record.noise_light.xyz,
            noise_point, octaves);
#endif
        const float sigma = record.center_density.w * w * noise;
        if (sigma <= 0.0f)
        {
            continue;
        }
        const float glow = 1.0f - record.emission_falloff.w * r;
        volume_medium_add(medium, sigma, record.albedo_g.xyz, record.albedo_g.w, record.emission_falloff.xyz * glow,
            record.noise_light.w, (record.info.y & VOLUME_FLAG_UNLIT) == 0u,
            (record.info.y & VOLUME_FLAG_NO_LOCAL_LIGHTS) == 0u);
        medium.local_extinction += sigma;
        const float thin_scale = record.center_density.w * noise;
        medium.thin_extinction += thin_scale * thin.weight;
        medium.thin_knots += thin_scale * thin.knots;
        medium.thin_moment += thin_scale * thin.moment;
    }
    return medium;
}

float volume_cloud_light(float3 p)
{
    const float strength = cloud_controls.w;
    const float3 to_sun = -sun_direction_energy.xyz;
    if (strength <= 0.0f || to_sun.y <= 0.05f)
    {
        return 1.0f;
    }
    const float rise = max(cloud_shape.z - p.y, 0.0f);
    const float2 layer = (p.xz + to_sun.xz * (rise / to_sun.y) + cloud_controls.xy) * cloud_controls.z;
    const float density = 0.5f * volume_cloud_noise(layer) +
        0.3f * volume_cloud_noise(layer * 2.13f + float2(17.3f, 5.9f)) +
        0.2f * volume_cloud_noise(layer * 4.37f + float2(3.1f, 23.7f));
    const float threshold = 1.0f - cloud_shape.x;
    const float cover = volume_smoothstep(threshold - cloud_shape.y, threshold + cloud_shape.y, density);
    return 1.0f - strength * cover;
}

float volume_height_sun_transmittance(float3 p)
{
    if (!(height.x > 0.0f))
    {
        return 1.0f;
    }
    const float rise = max(-sun_direction_energy.y, VOLUME_SUN_MIN_RISE);
    const float optical = height.x * exp(min(-height.z * (p.y - height.y), VOLUME_HEIGHT_EXPONENT_LIMIT)) /
        (height.z * rise);
    return exp(-optical);
}

// The sun map's share at p (production_particle_lit.frag's particle_sun_visibility: a bias of a texel and a half; one
// comparison tap, or four half a texel round it).
float volume_sun_visibility(float3 p)
{
    if ((controls.z & VOLUME_CONTROL_SHADOW) == 0u)
    {
        return 1.0f;
    }
    const float4 clip = mul(sun_shadow_matrix, float4(p, 1.0f));
    if (clip.w <= 0.0f)
    {
        return 1.0f;
    }
    const float3 projected = clip.xyz / clip.w;
    if (projected.x < -1.0f || projected.x > 1.0f || projected.y < -1.0f || projected.y > 1.0f ||
        projected.z < 0.0f || projected.z > 1.0f)
    {
        return 1.0f;
    }
    const float2 uv = float2(projected.x * 0.5f + 0.5f, -projected.y * 0.5f + 0.5f);
    const float2 texel = shadow_controls.xy;
    const float2 uv_per_world = 0.5f * float2(length(sun_shadow_matrix[0].xyz), length(sun_shadow_matrix[1].xyz));
    const float texel_world = max(texel.x / uv_per_world.x, texel.y / uv_per_world.y);
    const float reference = projected.z - 1.5f * texel_world * length(sun_shadow_matrix[2].xyz);
    if ((controls.z & VOLUME_CONTROL_FOUR_TAPS) == 0u)
    {
        return shadow_texture.SampleCmpLevelZero(shadow_sampler, uv, reference);
    }
    float lit = 0.0f;
    [unroll]
    for (int i = 0; i < 4; ++i)
    {
        const float2 tap = float2(i & 1 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f) * texel;
        lit += shadow_texture.SampleCmpLevelZero(shadow_sampler, uv + tap, reference);
    }
    return lit * 0.25f;
}

// The light at p before its scattering (btbh_gpu_volumes.h's btbh_volume_light).
void volume_light(float3 p, float3 view, float g, float sun_visibility, out float3 sun_and_sky, out float3 lamps,
    out float3 points)
{
    sun_and_sky = sky.rgb * scales.x;
    lamps = 0.0f;
    points = 0.0f;
    const float energy = sun_direction_energy.w;
    const float sun_length = length(sun_direction_energy.xyz);
    if (energy > 0.0f && sun_length > 0.00000001f)
    {
        const float3 travel = sun_direction_energy.xyz / sun_length;
        const float phase = volume_phase(g, dot(travel, view));
        const float shade = sun_visibility * volume_cloud_light(p) * volume_height_sun_transmittance(p);
        sun_and_sky += sun_color.rgb * (energy * shade * phase * VOLUME_INVERSE_PI);
    }
    const uint lamp_count = min((uint)(lamp_controls.x + 0.5f), 40u);
    const float core_squared = max(lamp_controls.y * lamp_controls.y, 0.0001f);
    [loop]
    for (uint lamp_index = 0u; lamp_index < lamp_count; ++lamp_index)
    {
        const float4 lamp = lamp_position_reach[lamp_index];
        const float3 delta = lamp.xyz - p;
        const float distance_squared = dot(delta, delta);
        const float reach_squared = lamp.w * lamp.w;
        const float lamp_energy = lamp_color_energy[lamp_index].w;
        if (distance_squared >= reach_squared || lamp_energy <= 0.0f)
        {
            continue;
        }
        const float fade = 1.0f - distance_squared / reach_squared;
        const float falloff = fade * fade * core_squared / (distance_squared + core_squared);
        const float distance = sqrt(distance_squared);
        const float3 to_lamp = distance > 0.0001f ? delta / distance : float3(0.0f, 1.0f, 0.0f);
        const float phase = volume_phase(g, dot(-to_lamp, view));
        lamps += lamp_color_energy[lamp_index].rgb * (lamp_energy * falloff * phase * VOLUME_INVERSE_PI);
    }
    const uint point_count = min((uint)(point_controls.x + 0.5f), 32u);
    [loop]
    for (uint point_index = 0u; point_index < point_count; ++point_index)
    {
        const float4 position_radius = point_lights[point_index * 2u];
        const float3 delta = position_radius.xyz - p;
        const float distance = length(delta);
        if (distance >= position_radius.w)
        {
            continue;
        }
        const float4 color_energy = point_lights[point_index * 2u + 1u];
        const float falloff = 1.0f - distance / position_radius.w;
        const float3 to_light = delta / max(distance, 0.0001f);
        const float phase = volume_phase(g, dot(-to_light, view));
        points += color_energy.rgb * (color_energy.w * falloff * falloff * phase);
    }
    lamps *= scales.y;
    points *= scales.y;
}

float3 volume_ease_points(float base_luminance, float3 added)
{
    const float ceiling = scales.z;
    const float added_luminance = dot(added, float3(0.299f, 0.587f, 0.114f));
    if (ceiling <= 0.0f || added_luminance <= 0.0001f)
    {
        return added;
    }
    const float room = max(ceiling - base_luminance, ceiling * 0.2f);
    return added * (room * (1.0f - exp(-added_luminance / room)) / added_luminance);
}

float3 volume_lit(VolumeMedium medium, float3 p, float3 view, float sun_visibility)
{
    if (!(medium.extinction > VOLUME_EMPTY) || !any(medium.scatter > 0.0f))
    {
        return 0.0f;
    }
    const float g = medium.phase_weight > 0.0f ? medium.phase_sum / medium.phase_weight : 0.0f;
    float3 sun_and_sky;
    float3 lamps;
    float3 points;
    volume_light(p, view, g, sun_visibility, sun_and_sky, lamps, points);
    const float3 base = medium.scatter * sun_and_sky + medium.scatter_local * lamps;
    const float3 added = medium.scatter_local * points;
    const float inverse = 1.0f / medium.extinction;
    const float base_luminance = dot(base, float3(0.299f, 0.587f, 0.114f)) * inverse;
    return base * inverse + volume_ease_points(base_luminance, added * inverse);
}

#if BTBH_VOLUME_GLOBAL_CAP
// The ease's factor on the point lights' light (volume_ease_points' scale; btbh_volume_ease_factor).
float volume_ease_factor(float base_luminance, float3 added)
{
    const float ceiling = scales.z;
    const float added_luminance = dot(added, float3(0.299f, 0.587f, 0.114f));
    if (ceiling <= 0.0f || added_luminance <= 0.0001f)
    {
        return 1.0f;
    }
    const float room = max(ceiling - base_luminance, ceiling * 0.2f);
    return room * (1.0f - exp(-added_luminance / room)) / added_luminance;
}

// volume_lit's light (lit, the same arithmetic), and the global medium's (btbh_volume_lit_global): its albedo times
// every light the froxel takes, the point lights eased as the froxel's, per unit of its own extinction; 0 when it is
// unlit or not in the froxel.
void volume_lit_global(VolumeMedium medium, float3 p, float3 view, float sun_visibility, out float3 lit,
    out float3 lit_global)
{
    lit = 0.0f;
    lit_global = 0.0f;
    if (!(medium.extinction > VOLUME_EMPTY) || !any(medium.scatter > 0.0f))
    {
        return;
    }
    const float g = medium.phase_weight > 0.0f ? medium.phase_sum / medium.phase_weight : 0.0f;
    float3 sun_and_sky;
    float3 lamps;
    float3 points;
    volume_light(p, view, g, sun_visibility, sun_and_sky, lamps, points);
    const float3 base = medium.scatter * sun_and_sky + medium.scatter_local * lamps;
    const float3 added = medium.scatter_local * points;
    const float inverse = 1.0f / medium.extinction;
    const float base_luminance = dot(base, float3(0.299f, 0.587f, 0.114f)) * inverse;
    lit = base * inverse + volume_ease_points(base_luminance, added * inverse);
    if ((controls.z & VOLUME_CONTROL_GLOBAL_UNLIT) == 0u && medium.global_extinction > 0.0f)
    {
        const float ease = volume_ease_factor(base_luminance, added * inverse);
        lit_global = global_albedo_density.xyz * (sun_and_sky + lamps + points * ease);
    }
}
#endif

// (Since 0.51.0) the shares of the medium's extinction gathered by the slice's quarters, what isn't taken over the slice
// even in it (btbh_volume_thin_knots).
float3 volume_thin_knots(VolumeMedium medium)
{
    const float3 even = float3(0.25f, 0.5f, 0.75f);
    if (!(medium.extinction > VOLUME_EMPTY))
    {
        return even;
    }
    const float rest = max(medium.extinction - medium.thin_extinction, 0.0f);
    return saturate((medium.thin_knots + rest * even) / medium.extinction);
}

// One froxel. thin_layers is a literal at each call (main), so that the path without it is the pass from before 0.51.0:
// one path for both, asking as it went, cost a frame without the option a quarter more of this pass.
void volume_froxel(uint3 id, bool thin_layers)
{
    const float3 centre = volume_froxel_point(inverse_view_projection, view_projection, grid.xyz, depth,
        float3(id) + 0.5f);
    const VolumeMedium medium = volume_medium_at(id, centre, thin_layers);
    // (Since 0.51.0 with VOLUME_CONTROL_THIN: lit at the middle of what the slice holds.)
    float3 lit_point = centre;
    [branch]
    if (thin_layers && medium.extinction > VOLUME_EMPTY)
    {
        const float rest = max(medium.extinction - medium.thin_extinction, 0.0f);
        const float middle = saturate((medium.thin_moment + 0.5f * rest) / medium.extinction);
        lit_point = volume_froxel_point(inverse_view_projection, view_projection, grid.xyz, depth,
            float3(float2(id.xy) + 0.5f, (float)id.z + middle));
    }
    // The sun map's share, read at a point jittered within the froxel (none with VOLUME_CONTROL_NO_TEMPORAL) and blended
    // with the last frame's at this point.
    float visibility = 1.0f;
    [branch]
    if ((controls.z & VOLUME_CONTROL_SHADOW) != 0u)
    {
        visibility = volume_sun_visibility(volume_froxel_point(inverse_view_projection, view_projection, grid.xyz,
            depth, float3(id) + 0.5f + jitter.xyz));
        if (camera_position.w > 0.5f)
        {
            const float4 clip = mul(previous_view_projection, float4(centre, 1.0f));
            if (clip.w > 0.000001f)
            {
                const float2 uv = float2(clip.x / clip.w * 0.5f + 0.5f, 0.5f - clip.y / clip.w * 0.5f);
                const float s = volume_slice_of(depth, clip.w);
                if (all(uv >= 0.0f) && all(uv <= 1.0f) && s >= 0.0f && s <= 1.0f)
                {
                    const float history = visibility_texture.SampleLevel(visibility_sampler, float3(uv, s), 0.0f).r;
                    visibility = lerp(history, visibility, depth.w);
                }
            }
        }
    }
#if BTBH_VOLUME_GLOBAL_CAP
    float3 lit = 0.0f;
    float3 lit_global = 0.0f;
    [branch]
    if (medium.extinction > VOLUME_EMPTY && any(medium.scatter > 0.0f))
    {
        const float3 to_eye = camera_position.xyz - lit_point;
        const float to_eye_length = length(to_eye);
        const float3 view = to_eye_length > 0.000001f ? to_eye / to_eye_length : float3(0.0f, 1.0f, 0.0f);
        volume_lit_global(medium, lit_point, view, visibility, lit, lit_global);
    }
    // Without the global medium the froxel is stored as without the variant. With it, scatter holds the whole source
    // per unit extinction (the emission folded into the light) and emission the global medium's colour (its source
    // per unit of its own extinction: the froxel's for a froxel of it alone) and its extinction; the local volumes'
    // share of the rest's extinction goes to the visibility's g in 255ths (btbh_volume_local_share), and its b says so.
    const float3 stored_lit = min(lit, VOLUME_LIGHT_LIMIT);
    float3 stored_scatter = stored_lit;
    float4 stored_emission = float4(medium.emission, medium.local_extinction);
    float local_share = 0.0f;
    float folded = 0.0f;
    [branch]
    if (medium.global_extinction > 0.0f)
    {
        const float inverse = 1.0f / medium.extinction;
        stored_scatter = min(stored_lit + medium.emission * inverse, VOLUME_LIGHT_LIMIT);
        const float3 colour = medium.global_extinction >= medium.extinction
            ? stored_scatter
            : min(lit_global + global_emission_g.xyz, VOLUME_LIGHT_LIMIT);
        stored_emission = float4(colour, medium.global_extinction);
        const float rest = medium.extinction - medium.global_extinction;
        local_share = rest > 0.0f
            ? floor(saturate(medium.local_extinction / rest) * 255.0f + 0.5f) * (1.0f / 255.0f)
            : 0.0f;
        folded = 1.0f;
    }
    scatter_output[id] = float4(stored_scatter, medium.extinction);
    emission_output[id] = stored_emission;
#else
    float3 lit = 0.0f;
    [branch]
    if (medium.extinction > VOLUME_EMPTY && any(medium.scatter > 0.0f))
    {
        const float3 to_eye = camera_position.xyz - lit_point;
        const float to_eye_length = length(to_eye);
        const float3 view = to_eye_length > 0.000001f ? to_eye / to_eye_length : float3(0.0f, 1.0f, 0.0f);
        lit = volume_lit(medium, lit_point, view, visibility);
    }
    // (Since 0.19.1 within half float's range: a light scale can't write Inf into the grid.)
    scatter_output[id] = float4(min(lit, VOLUME_LIGHT_LIMIT), medium.extinction);
    emission_output[id] = float4(medium.emission, medium.local_extinction);
#endif
    // The kept visibility dithered by half a level of RGBA8 (a hash of the froxel and the frame), so that a history
    // blended by a small temporal_blend reaches its value on average instead of stalling short of it by the rounding.
    float kept = visibility;
    if ((controls.z & VOLUME_CONTROL_NO_TEMPORAL) == 0u)
    {
        const uint hash = volume_hash3(int3(id) + int3(controls.w, controls.w * 7u, controls.w * 13u));
        kept = saturate(visibility + ((float)(hash >> 8) * (1.0f / 16777216.0f) - 0.5f) * (1.0f / 255.0f));
    }
#if BTBH_VOLUME_GLOBAL_CAP
    visibility_output[id] = float4(kept, local_share, folded, thin_layers ? volume_thin_knots(medium).y : 1.0f);
#else
    visibility_output[id] = float4(kept, thin_layers ? volume_thin_knots(medium) : float3(0.0f, 0.0f, 1.0f));
#endif
}

[numthreads(4, 4, 4)]
void main(uint3 id : SV_DispatchThreadID)
{
    if (any(id >= grid.xyz))
    {
        return;
    }
    [branch]
    if ((controls.z & VOLUME_CONTROL_THIN) != 0u)
    {
        volume_froxel(id, true);
    }
    else
    {
        volume_froxel(id, false);
    }
}
