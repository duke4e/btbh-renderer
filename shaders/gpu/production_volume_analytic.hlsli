// Lit volumes (RFC 0019): the analytic tier's media along one eye ray, for the shaders that evaluate it per pixel
// (production_volume_analytic.frag) and per fragment (the IN_VOLUMES variants of
// the lit particle and the fast unlit shaders). btbh_gpu_volumes.h's btbh_volume_analytic is the reference.
//
// The includer declares, before including this (and after production_volume.hlsli):
// - the field textures volume_field0_texture, volume_field0_previous_texture, volume_field1_texture,
//   volume_field1_previous_texture (Texture2D<float4>) and their samplers (..._sampler);
// - in one of its cbuffers, btbh_gpu_volumes.h's BTBHVolumeAnalyticUniforms under these names:
//   float4x4 volume_inverse_view_projection; float4 volume_camera_cap (xyz the camera, w the opacity cap);
//   float4 volume_range (near, far, since 0.19.1 the global medium's start and ramp);
//   float4 volume_global_albedo_density; float4 volume_global_emission_g;
//   float4 volume_height (density, base, falloff, 1 with GLOBAL_UNLIT); float4 volume_scales (x the sky's, since 0.20.0
//   y the global medium's own cap: 0 without);
//   VolumeField volume_fields[2]; float4 volume_sun_direction_energy; float4 volume_sun_color; float4 volume_sky;
//   uint4 volume_controls (x the noise octaves).
// (Since 0.32.0) with BTBH_VOLUME_CHURN 1 (the analytic pass's churn variant) also production_volume_anchor.hlsli's
// churn helpers, before this; the IN_VOLUMES variants don't define it and read every field level and unchurned.

#ifndef PRODUCTION_VOLUME_ANALYTIC_HLSLI
#define PRODUCTION_VOLUME_ANALYTIC_HLSLI

float volume_analytic_texel(uint index, bool previous, float2 uv)
{
    float4 texel;
    if (index == 0u)
    {
        texel = previous
            ? volume_field0_previous_texture.SampleLevel(volume_field0_previous_sampler, uv, 0.0f)
            : volume_field0_texture.SampleLevel(volume_field0_sampler, uv, 0.0f);
    }
    else
    {
        texel = previous
            ? volume_field1_previous_texture.SampleLevel(volume_field1_previous_sampler, uv, 0.0f)
            : volume_field1_texture.SampleLevel(volume_field1_sampler, uv, 0.0f);
    }
    return volume_channel(texel, volume_fields[index].info.x);
}

float volume_analytic_field_value(uint index, float2 uv)
{
    const VolumeField field = volume_fields[index];
    float value = 1.0f;
    if (field.info.z != 0u)
    {
        value = volume_analytic_texel(index, false, uv);
        if (field.info.w != 0u)
        {
            const float previous = volume_analytic_texel(index, true, uv);
            value = previous + (value - previous) * field.misc.z;
        }
    }
    if ((field.info.y & VOLUME_FIELD_INVERT) != 0u)
    {
        value = 1.0f - value;
    }
    return value;
}

// One eye ray: its direction, the distance a unit of view depth covers along it, where the media start (view depth
// near), and each ALONG_VIEW field's density times its texel and noise (read once where the ray meets the anchor plane,
// so the same for every depth on the ray; -1: the field takes no part).
struct VolumeAnalyticRay
{
    bool valid;
    float3 direction;
    float per_depth;
    float3 start;
    float field_density[2];
#if defined(BTBH_VOLUME_CHURN) && BTBH_VOLUME_CHURN
    // (Since 0.32.0, the churn variant: each field's height at the start and its rise a unit of length, over its
    // profile's plane: the start's y and the direction's, or over an anchored slab's plane tilted at its read point.)
    float field_start[2];
    float field_rise[2];
#endif
};

// The ray through `ray_point`, a world point beyond the camera at view depth `z` (any point of the ray).
VolumeAnalyticRay volume_analytic_ray(float3 ray_point, float z)
{
    VolumeAnalyticRay ray;
    ray.valid = false;
    ray.direction = float3(0.0f, -1.0f, 0.0f);
    ray.per_depth = 1.0f;
    ray.start = volume_camera_cap.xyz;
    ray.field_density[0] = -1.0f;
    ray.field_density[1] = -1.0f;
#if defined(BTBH_VOLUME_CHURN) && BTBH_VOLUME_CHURN
    ray.field_start[0] = 0.0f;
    ray.field_start[1] = 0.0f;
    ray.field_rise[0] = -1.0f;
    ray.field_rise[1] = -1.0f;
#endif
    const float3 camera = volume_camera_cap.xyz;
    float3 direction = ray_point - camera;
    const float point_distance = length(direction);
    if (!(point_distance > 0.000001f) || !(z > 0.0f))
    {
        return ray;
    }
    ray.valid = true;
    ray.direction = direction / point_distance;
    ray.per_depth = point_distance / z;
    ray.start = camera + ray.direction * (volume_range.x * ray.per_depth);
#if defined(BTBH_VOLUME_CHURN) && BTBH_VOLUME_CHURN
    ray.field_start[0] = ray.start.y;
    ray.field_start[1] = ray.start.y;
    ray.field_rise[0] = ray.direction.y;
    ray.field_rise[1] = ray.direction.y;
#endif
#if defined(BTBH_VOLUME_ANCHOR) && BTBH_VOLUME_ANCHOR
    // (Since 0.29.0, the analytic pass's anchor variant: an ANCHOR_LIFT field where the ray meets the anchor's surface,
    // production_volume_anchor.hlsli; the IN_VOLUMES variants don't define it and read every field on its plane.)
    VolumeAnchorMemo anchor_memo = volume_anchor_memo();
#endif
    [unroll]
    for (uint index = 0u; index < 2u; ++index)
    {
        const VolumeField field = volume_fields[index];
        if (!(field.albedo_density.w > 0.0f) || (field.info.y & VOLUME_FIELD_ALONG_VIEW) == 0u)
        {
            continue;
        }
#if defined(BTBH_VOLUME_ANCHOR) && BTBH_VOLUME_ANCHOR
        const float2 xz = volume_anchor_field_point(field, camera, ray_point, anchor_memo);
#else
        const float2 xz = volume_field_point(field, camera, ray_point);
#endif
        float2 field_uv;
        if (!volume_field_uv(field, xz, field_uv))
        {
            continue;
        }
        const float value = volume_analytic_field_value(index, field_uv);
#if defined(BTBH_VOLUME_CHURN) && BTBH_VOLUME_CHURN
        // (Since 0.32.0, the churn variant: the noise turned where the churn names the field; an anchored slab's plane
        // tilted by the anchor's slopes at the read point, the ray's height over it and its rise.)
        const float noise = volume_churn_noise_factor((field.info.y & VOLUME_FIELD_CHURN) != 0u, field.noise.w,
            field.misc.x, field.noise.xyz, float3(xz.x, field.misc.y, xz.y), volume_controls.x);
        [branch]
        if ((field.info.y & VOLUME_FIELD_ANCHOR_SLAB) != 0u)
        {
            const float3 slab = volume_anchor_slab(xz);
            ray.field_start[index] =
                ray.start.y - (slab.x + slab.y * (ray.start.x - xz.x) + slab.z * (ray.start.z - xz.y));
            ray.field_rise[index] = ray.direction.y - (slab.y * ray.direction.x + slab.z * ray.direction.z);
        }
#else
        const float noise = volume_noise_factor(field.noise.w, field.misc.x, field.noise.xyz,
            float3(xz.x, field.misc.y, xz.y), volume_controls.x);
#endif
        ray.field_density[index] = field.albedo_density.w * value * noise;
    }
    return ray;
}

// (Since 0.20.0, BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL) the segment where the global medium (optical depth
// tau_g, its light colour_g: tau_g times its flat colour) passes its own cap and the fields (tau_r, colour_r) take
// none, the media evenly mixed along the ray as the tier takes their colours: the global medium's light is what it
// sends short of the cap (its opacity seen through the fields up to v*, its flat colour times tau_g v* x0(v* tau));
// the fields' is seen through the global medium's own transmittance held at 1 - cap from where it gets there;
// T = e^(-tau_r) (1 - cap). btbh_volume_analytic_global_capped is the reference.
float4 volume_analytic_global_capped(float tau_g, float tau_r, float3 colour_g, float3 colour_r, float cap)
{
    const float total = tau_g + tau_r;
    const float reach = -log(1.0f - cap) / tau_g;
    const float front = reach * volume_ramp_shares(reach * total).x;
    const float back = volume_ramp_shares((1.0f - reach) * tau_r).x;
    const float through = front + (1.0f - cap) * exp(-reach * tau_r) * (1.0f - reach) * back;
    const float transmittance = exp(-tau_r) * (1.0f - cap);
    const float3 scattered = colour_g * front + colour_r * through;
    return float4(min(scattered, VOLUME_LIGHT_LIMIT * (1.0f - transmittance)), transmittance);
}

// (S rgb, T) on the ray from view depth near to `z` (capped at far), the opacity capped: each medium's colour flat (its
// emission, plus when lit its albedo times the sky and the unshadowed sun through its phase). Since 0.20.0 the global
// medium takes its own cap (volume_scales.y) where it passes it; short of it the segment is the one without it.
float4 volume_analytic_segment(VolumeAnalyticRay ray, float z)
{
    if (!ray.valid)
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    const float end = min(z, volume_range.y);
    if (!(end > volume_range.x))
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    const float length_along = (end - volume_range.x) * ray.per_depth;
    float optical[3];
    [branch]
    if (volume_range.z > 0.0f || volume_range.w > 0.0f)
    {
        // (Since 0.19.1: the start and the ramp, volume_range.z and w.)
        optical[0] = volume_haze_optical(volume_global_albedo_density.w, volume_height, ray.start.y, ray.direction.y,
            ray.per_depth, volume_range.x, length_along, volume_range.z, volume_range.w);
    }
    else
    {
        optical[0] = volume_global_albedo_density.w * length_along +
            volume_height_integral(volume_height, ray.start.y, ray.direction.y, length_along);
    }
    [unroll]
    for (uint index = 0u; index < 2u; ++index)
    {
#if defined(BTBH_VOLUME_CHURN) && BTBH_VOLUME_CHURN
        // (Since 0.32.0, the churn variant: each field over its own plane, an anchored slab's tilted.)
        optical[index + 1u] = ray.field_density[index] >= 0.0f
            ? ray.field_density[index] *
                volume_profile_integral(volume_fields[index], ray.field_start[index], ray.field_rise[index],
                    length_along)
            : 0.0f;
        [branch]
        if ((volume_fields[index].info.y & VOLUME_FIELD_BY_HEIGHT) != 0u)
        {
            optical[index + 1u] *= abs(ray.field_rise[index]);
        }
#else
        optical[index + 1u] = ray.field_density[index] >= 0.0f
            ? ray.field_density[index] *
                volume_profile_integral(volume_fields[index], ray.start.y, ray.direction.y, length_along)
            : 0.0f;
        // (Since 0.19.1: by height crossed, the ray direction's |y|.)
        [branch]
        if ((volume_fields[index].info.y & VOLUME_FIELD_BY_HEIGHT) != 0u)
        {
            optical[index + 1u] *= abs(ray.direction.y);
        }
#endif
    }
    const float total = optical[0] + optical[1] + optical[2];
    if (!(total > 0.0f))
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    const float sun_length = length(volume_sun_direction_energy.xyz);
    const float3 sun_travel =
        sun_length > 0.00000001f ? volume_sun_direction_energy.xyz / sun_length : float3(0.0f, -1.0f, 0.0f);
    const float sun_cos = dot(sun_travel, -ray.direction);
    float3 colour = 0.0f;
    float3 medium_colours[3];
    [unroll]
    for (uint medium = 0u; medium < 3u; ++medium)
    {
        const float3 albedo =
            medium == 0u ? volume_global_albedo_density.xyz : volume_fields[medium - 1u].albedo_density.xyz;
        const float4 emission_g = medium == 0u ? volume_global_emission_g : volume_fields[medium - 1u].emission_g;
        const bool lit = medium == 0u
            ? volume_height.w < 0.5f
            : (volume_fields[medium - 1u].info.y & VOLUME_FIELD_UNLIT) == 0u;
        float3 medium_colour = emission_g.xyz;
        if (lit)
        {
            float3 light = volume_sky.rgb * volume_scales.x;
            if (sun_length > 0.00000001f && volume_sun_direction_energy.w > 0.0f)
            {
                light += volume_sun_color.rgb *
                    (volume_sun_direction_energy.w * volume_phase(emission_g.w, sun_cos) * VOLUME_INVERSE_PI);
            }
            medium_colour += albedo * light;
        }
        colour += optical[medium] * medium_colour;
        medium_colours[medium] = medium_colour;
    }
    // (Since 0.20.0: the global medium's own cap, volume_scales.y, where its own opacity passes it.)
    [branch]
    if (volume_scales.y > 0.0f)
    {
        if (1.0f - exp(-optical[0]) > volume_scales.y)
        {
            return volume_analytic_global_capped(optical[0], optical[1] + optical[2], optical[0] * medium_colours[0],
                optical[1] * medium_colours[1] + optical[2] * medium_colours[2], volume_scales.y);
        }
    }
    const float transmittance = exp(-total);
    // (Since 0.19.1 at most VOLUME_LIGHT_LIMIT a unit of opacity, so that the target stays finite.)
    const float3 scattered =
        min((1.0f - transmittance) * colour / total, VOLUME_LIGHT_LIMIT * (1.0f - transmittance));
    return volume_cap(float4(scattered, transmittance), volume_camera_cap.w);
}

// A pixel's ray from its opaque depth (ndc depth stored_depth; the background, 1: the ray at ndc depth 0.5, to far):
// the ray's point and that point's view depth.
void volume_analytic_pixel_point(float2 uv, float stored_depth, out float3 ray_point, out float z)
{
    const float2 ndc = float2(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f);
    if (stored_depth < 0.99999f)
    {
        const float4 world = mul(volume_inverse_view_projection, float4(ndc, stored_depth, 1.0f));
        ray_point = world.xyz / world.w;
        z = abs(1.0f / world.w);
    }
    else
    {
        const float4 world = mul(volume_inverse_view_projection, float4(ndc, 0.5f, 1.0f));
        ray_point = world.xyz / world.w;
        const float point_depth = abs(1.0f / world.w);
        ray_point = volume_camera_cap.xyz + (ray_point - volume_camera_cap.xyz) * (volume_range.y / point_depth);
        z = volume_range.y;
    }
}

#endif
