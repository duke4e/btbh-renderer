// Lit volumes (RFC 0019 phase 1): QUALITY_ANALYTIC, no grid. Each pixel takes, along the eye's ray from view depth near
// to the opaque surface (the background: far), the global medium (uniform and height fog, in closed form) and the
// ALONG_VIEW fields (the texture read once where the ray meets the anchor plane, the noise there, the height profile
// integrated in closed form); each medium's colour is flat: its emission, plus when lit its albedo times the sky and the
// unshadowed sun through its phase. Blended as the grid's apply (dst * T + S), with the opacity capped. One view's
// (production_post.vert or production_post_view.vert). btbh_gpu_volumes.h's btbh_volume_analytic is the reference.

#include "production_volume.hlsli"

Texture2D<float> depth_texture : register(t0, space2);
SamplerState depth_sampler : register(s0, space2);
Texture2D<float4> field0_texture : register(t1, space2);
SamplerState field0_sampler : register(s1, space2);
Texture2D<float4> field0_previous_texture : register(t2, space2);
SamplerState field0_previous_sampler : register(s2, space2);
Texture2D<float4> field1_texture : register(t3, space2);
SamplerState field1_sampler : register(s3, space2);
Texture2D<float4> field1_previous_texture : register(t4, space2);
SamplerState field1_previous_sampler : register(s4, space2);

// btbh_gpu_volumes.h's BTBHVolumeAnalyticUniforms.
cbuffer AnalyticUniforms : register(b0, space3)
{
    float4x4 inverse_view_projection;
    // xyz the camera, w the opacity cap
    float4 camera_position;
    // near, far
    float4 depth;
    float4 global_albedo_density;
    float4 global_emission_g;
    // height_density, height_base, height_falloff, 1 with GLOBAL_UNLIT
    float4 height;
    // x sky_scale
    float4 scales;
    VolumeField fields[2];
    float4 sun_direction_energy;
    float4 sun_color;
    float4 sky;
    // x the noise octaves
    uint4 controls;
};

struct FragmentInput
{
    float4 position : SV_Position;
    float2 texture_coordinate : TEXCOORD0;
};

float analytic_field_texel(uint index, bool previous, float2 uv)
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

float analytic_field_value(uint index, float2 uv)
{
    const VolumeField field = fields[index];
    float value = 1.0f;
    if (field.info.z != 0u)
    {
        value = analytic_field_texel(index, false, uv);
        if (field.info.w != 0u)
        {
            const float previous = analytic_field_texel(index, true, uv);
            value = previous + (value - previous) * field.misc.z;
        }
    }
    if ((field.info.y & VOLUME_FIELD_INVERT) != 0u)
    {
        value = 1.0f - value;
    }
    return value;
}

float4 main(FragmentInput input) : SV_Target0
{
    const float2 uv = input.texture_coordinate;
    const float2 ndc = float2(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f);
    const float stored_depth = depth_texture.SampleLevel(depth_sampler, uv, 0.0f);
    // A point on the pixel's ray and its view depth: the surface, or (the background) a point at ndc depth 0.5 with the
    // far distance as its depth.
    float3 ray_point;
    float z;
    if (stored_depth < 0.99999f)
    {
        const float4 world = mul(inverse_view_projection, float4(ndc, stored_depth, 1.0f));
        ray_point = world.xyz / world.w;
        z = abs(1.0f / world.w);
    }
    else
    {
        const float4 world = mul(inverse_view_projection, float4(ndc, 0.5f, 1.0f));
        ray_point = world.xyz / world.w;
        const float point_depth = abs(1.0f / world.w);
        ray_point = camera_position.xyz + (ray_point - camera_position.xyz) * (depth.y / point_depth);
        z = depth.y;
    }
    const float3 camera = camera_position.xyz;
    float3 direction = ray_point - camera;
    const float point_distance = length(direction);
    if (!(point_distance > 0.000001f) || !(z > 0.0f))
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    direction /= point_distance;
    const float per_depth = point_distance / z;
    const float end = min(z, depth.y);
    if (!(end > depth.x))
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    const float length_along = (end - depth.x) * per_depth;
    const float3 start = camera + direction * (depth.x * per_depth);
    float optical[3];
    optical[0] = global_albedo_density.w * length_along +
        volume_height_integral(height, start.y, direction.y, length_along);
    optical[1] = 0.0f;
    optical[2] = 0.0f;
    [unroll]
    for (uint index = 0u; index < 2u; ++index)
    {
        const VolumeField field = fields[index];
        if (!(field.albedo_density.w > 0.0f) || (field.info.y & VOLUME_FIELD_ALONG_VIEW) == 0u)
        {
            continue;
        }
        const float2 xz = volume_field_point(field, camera, ray_point);
        float2 field_uv;
        if (!volume_field_uv(field, xz, field_uv))
        {
            continue;
        }
        const float value = analytic_field_value(index, field_uv);
        const float noise = volume_noise_factor(field.noise.w, field.misc.x, field.noise.xyz,
            float3(xz.x, field.misc.y, xz.y), controls.x);
        optical[index + 1u] = field.albedo_density.w * value * noise *
            volume_profile_integral(field, start.y, direction.y, length_along);
    }
    const float total = optical[0] + optical[1] + optical[2];
    if (!(total > 0.0f))
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    const float sun_length = length(sun_direction_energy.xyz);
    const float3 sun_travel = sun_length > 0.00000001f ? sun_direction_energy.xyz / sun_length : float3(0.0f, -1.0f, 0.0f);
    const float sun_cos = dot(sun_travel, -direction);
    float3 colour = 0.0f;
    [unroll]
    for (uint medium = 0u; medium < 3u; ++medium)
    {
        const float3 albedo = medium == 0u ? global_albedo_density.xyz : fields[medium - 1u].albedo_density.xyz;
        const float4 emission_g = medium == 0u ? global_emission_g : fields[medium - 1u].emission_g;
        const bool lit = medium == 0u ? height.w < 0.5f : (fields[medium - 1u].info.y & VOLUME_FIELD_UNLIT) == 0u;
        float3 medium_colour = emission_g.xyz;
        if (lit)
        {
            float3 light = sky.rgb * scales.x;
            if (sun_length > 0.00000001f && sun_direction_energy.w > 0.0f)
            {
                light += sun_color.rgb * (sun_direction_energy.w * volume_phase(emission_g.w, sun_cos) * VOLUME_INVERSE_PI);
            }
            medium_colour += albedo * light;
        }
        colour += optical[medium] * medium_colour;
    }
    const float transmittance = exp(-total);
    return volume_cap(float4((1.0f - transmittance) * colour / total, transmittance), camera_position.w);
}
