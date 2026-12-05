// Lit volumes (RFC 0019 phase 1): QUALITY_ANALYTIC laid over the opaque picture before the transparent pass, as the
// grid's apply.
// Each pixel takes, along the eye's ray from view depth near to the opaque surface (the background: far), the global
// medium (uniform and height fog, in closed form) and the ALONG_VIEW fields (production_volume_analytic.hlsli). Blended
// as the grid's apply (dst * T + S), with the opacity capped. One view's (production_post.vert or
// production_post_view.vert). btbh_gpu_volumes.h's btbh_volume_analytic is the reference.
//
// (Since 0.29.0, RFC 0019 phase 2) production_volume_analytic_anchor.frag is this source with BTBH_VOLUME_ANCHOR 1, the
// pass of a frame with an anchored field (ALONG_VIEW and ANCHOR_LIFT, with the window's volume anchor set): the
// heightfield in slot 5, the anchor's block after the analytic block (production_volume_anchor.hlsli;
// btbh_volume_analytic_anchored is its reference). Without the define this source is what it was, to the byte.
//
// (Since 0.32.0, RFC 0029) production_volume_analytic_anchor_churn.frag is the anchor variant with BTBH_VOLUME_CHURN 1,
// the pass of a frame with a churning ALONG_VIEW field or an anchored slab along the view: the churn's block after the
// anchor's; its fields' one noise read turned, an anchored slab tilted over the anchor's slopes at its read point
// (btbh_volume_analytic_churned is its reference). Without the define this source is what it was, to the byte.

#ifndef BTBH_VOLUME_ANCHOR
#define BTBH_VOLUME_ANCHOR 0
#endif
#ifndef BTBH_VOLUME_CHURN
#define BTBH_VOLUME_CHURN 0
#endif
#if BTBH_VOLUME_CHURN && !BTBH_VOLUME_ANCHOR
#error "BTBH_VOLUME_CHURN needs BTBH_VOLUME_ANCHOR"
#endif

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
#if BTBH_VOLUME_ANCHOR
Texture2D<float4> volume_anchor_texture : register(t5, space2);
SamplerState volume_anchor_sampler : register(s5, space2);
#endif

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
    // The pixels this view's pass owns (production_volume_apply.frag's owner_first and owner_second).
    float4 volume_owner_first;
    float4 volume_owner_second;
#if BTBH_VOLUME_ANCHOR
    // btbh_gpu_volumes.h's BTBHVolumeAnchorUniforms (BTBHVolumeAnalyticAnchorUniforms).
    float4 volume_anchor_uv;
    float4 volume_anchor_lift;
#endif
#if BTBH_VOLUME_CHURN
    // btbh_gpu_volumes.h's BTBHVolumeChurnUniforms (BTBHVolumeAnalyticChurnUniforms).
    float4 volume_churn_turn[2];
    float4 volume_churn_slab;
#endif
};

#if BTBH_VOLUME_ANCHOR
#include "production_volume_anchor.hlsli"
#endif
#include "production_volume_analytic.hlsli"

struct FragmentInput
{
    float4 position : SV_Position;
    float2 texture_coordinate : TEXCOORD0;
};

float4 main(FragmentInput input) : SV_Target0
{
    const float2 uv = input.texture_coordinate;
    if (!volume_owner_keeps(volume_owner_first, volume_owner_second, uv))
    {
        discard;
    }
    float3 ray_point;
    float z;
    volume_analytic_pixel_point(uv, depth_texture.SampleLevel(depth_sampler, uv, 0.0f), ray_point, z);
    return volume_analytic_segment(volume_analytic_ray(ray_point, z), z);
}
