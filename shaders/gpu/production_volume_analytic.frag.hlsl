// Lit volumes (RFC 0019 phase 1): QUALITY_ANALYTIC laid over the opaque picture before the transparent pass, with
// BTBH_GPU_SCENE_VOLUMES_ANALYTIC_BEFORE_TRANSPARENT (without it the HDR composite's volumes variant takes the media).
// Each pixel takes, along the eye's ray from view depth near to the opaque surface (the background: far), the global
// medium (uniform and height fog, in closed form) and the ALONG_VIEW fields (production_volume_analytic.hlsli). Blended
// as the grid's apply (dst * T + S), with the opacity capped. One view's (production_post.vert or
// production_post_view.vert). btbh_gpu_volumes.h's btbh_volume_analytic is the reference.

#include "production_volume.hlsli"

Texture2D<float> depth_texture : register(t0, space2);
SamplerState depth_sampler : register(s0, space2);
Texture2D<float4> volume_field0_texture : register(t1, space2);
SamplerState volume_field0_sampler : register(s1, space2);
Texture2D<float4> volume_field0_previous_texture : register(t2, space2);
SamplerState volume_field0_previous_sampler : register(s2, space2);
Texture2D<float4> volume_field1_texture : register(t3, space2);
SamplerState volume_field1_sampler : register(s3, space2);
Texture2D<float4> volume_field1_previous_texture : register(t4, space2);
SamplerState volume_field1_previous_sampler : register(s4, space2);

// btbh_gpu_volumes.h's BTBHVolumeAnalyticUniforms.
cbuffer AnalyticUniforms : register(b0, space3)
{
    float4x4 volume_inverse_view_projection;
    float4 volume_camera_cap;
    float4 volume_range;
    float4 volume_global_albedo_density;
    float4 volume_global_emission_g;
    float4 volume_height;
    float4 volume_scales;
    VolumeField volume_fields[2];
    float4 volume_sun_direction_energy;
    float4 volume_sun_color;
    float4 volume_sky;
    uint4 volume_controls;
    // The pixels this view's pass owns (production_volume_apply.frag's owner).
    float4 volume_owner;
};

#include "production_volume_analytic.hlsli"

struct FragmentInput
{
    float4 position : SV_Position;
    float2 texture_coordinate : TEXCOORD0;
};

float4 main(FragmentInput input) : SV_Target0
{
    const float2 uv = input.texture_coordinate;
    const float owned = volume_owner.x * uv.x + volume_owner.y * uv.y + volume_owner.z;
    if (volume_owner.w > 0.5f ? owned < 0.0f : owned <= 0.0f)
    {
        discard;
    }
    float3 ray_point;
    float z;
    volume_analytic_pixel_point(uv, depth_texture.SampleLevel(depth_sampler, uv, 0.0f), ray_point, z);
    return volume_analytic_segment(volume_analytic_ray(ray_point, z), z);
}
