// Lit volumes (RFC 0019 phase 1): the grid laid over the opaque picture, one view's (production_post.vert, or
// production_post_view.vert clipped to the view's half). At each pixel the opaque depth (the background: far) is found
// among the integrated grid's slice ends and the (scattered light, transmittance) there is read trilinearly; the
// pipeline blends it as dst * T + S (colour ONE, SRC_ALPHA), with the opacity capped. production_volume_apply_reactive
// (BTBH_VOLUME_REACTIVE 1) also writes FSR 3's reactive mask: the local volumes' opacity times the setting's scale.
// btbh_gpu_volumes.h's btbh_volume_lookup and btbh_volume_cap are the reference.

#ifndef BTBH_VOLUME_REACTIVE
#define BTBH_VOLUME_REACTIVE 0
#endif

#include "production_volume.hlsli"

Texture2D<float> depth_texture : register(t0, space2);
SamplerState depth_sampler : register(s0, space2);
Texture3D<float4> integrated_texture : register(t1, space2);
SamplerState integrated_sampler : register(s1, space2);
#if BTBH_VOLUME_REACTIVE
Texture3D<float4> local_texture : register(t2, space2);
SamplerState local_sampler : register(s2, space2);
// (Since 0.51.0) the froxel pass's visibility this frame: gba the slices' profile (read with controls.y above 0).
Texture3D<float4> profile_texture : register(t3, space2);
SamplerState profile_sampler : register(s3, space2);
#else
Texture3D<float4> profile_texture : register(t2, space2);
SamplerState profile_sampler : register(s2, space2);
#endif

// btbh_gpu_volumes.h's BTBHVolumeApplyUniforms.
cbuffer ApplyUniforms : register(b0, space3)
{
    float4x4 inverse_view_projection;
    uint4 grid;
    // near, far, the slice curve's constant, the opacity cap
    float4 depth;
    // x the reactive mask's scale; y (since 0.51.0) the slices' profile (BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS): 0 none, 1 the
    // shares by a slice's quarters in profile_texture.gba, 2 the share by its half in a
    float4 controls;
    // The pixels this view's apply owns (btbh_volume_owner_keeps): the first and the second view's halves as planes
    // (a u + b v + c, their clips in output pixels at the pixel's uv), w of the first the view's index, w of the second 1
    // with two views. A pixel is the view's whose plane gives the larger signed distance (the first on a tie; one view
    // keeps its half), the same sums in both views' draws: no pixel is fogged twice or missed, whatever the pair.
    float4 owner_first;
    float4 owner_second;
};

struct FragmentInput
{
    float4 position : SV_Position;
    float2 texture_coordinate : TEXCOORD0;
};

struct FragmentOutput
{
    float4 color : SV_Target0;
#if BTBH_VOLUME_REACTIVE
    float4 reactive : SV_Target1;
#endif
};

FragmentOutput main(FragmentInput input)
{
    const float2 uv = input.texture_coordinate;
    if (!volume_owner_keeps(owner_first, owner_second, uv))
    {
        discard;
    }
    const float stored_depth = depth_texture.SampleLevel(depth_sampler, uv, 0.0f);
    float z = depth.y;
    if (stored_depth < 0.99999f)
    {
        const float4 world = mul(inverse_view_projection, float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, stored_depth, 1.0f));
        z = abs(1.0f / world.w);
    }
    const float slices = (float)grid.z;
    float q = clamp(volume_slice_of(depth, z) * slices, 0.0f, slices);
    [branch]
    if (controls.y > 0.5f)
    {
        // (Since 0.51.0: how much of its slice's media lies in front of the pixel, instead of how much of its depth.)
        const float slice = min(floor(q), slices - 1.0f);
        const float3 stored =
            profile_texture.SampleLevel(profile_sampler, float3(uv, (slice + 0.5f) / slices), 0.0f).gba;
        const float3 knots = controls.y > 1.5f
            ? float3(0.5f * stored.z, stored.z, 0.5f + 0.5f * stored.z)
            : stored;
        q = slice + volume_thin_share(q - slice, knots);
    }
    const float w = (max(q, 1.0f) - 0.5f) / slices;
    const float share = min(q, 1.0f);
    const float4 fetched = integrated_texture.SampleLevel(integrated_sampler, float3(uv, w), 0.0f);
    const float4 result = volume_cap(lerp(float4(0.0f, 0.0f, 0.0f, 1.0f), fetched, share), depth.w);
    FragmentOutput output;
    output.color = result;
#if BTBH_VOLUME_REACTIVE
    const float local = lerp(1.0f, local_texture.SampleLevel(local_sampler, float3(uv, w), 0.0f).r, share);
    output.reactive = float4(saturate((1.0f - local) * controls.x), 0.0f, 0.0f, 0.0f);
#endif
    return output;
}
