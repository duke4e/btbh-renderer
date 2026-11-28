// Lit volumes (RFC 0019): a transparent batch with BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES takes the media in front of
// it at its own depth (the IN_VOLUMES variants of production_particle_lit*.frag and production_model_unlit.frag).
// btbh_gpu_volumes.h's BTBHVolumeInUniforms and btbh_volume_in_colour are the reference.
//
// The includer declares, before including this (and after production_volume.hlsli): volume_in_grid_texture
// (Texture3D<float4>, the view's integrated grid) and volume_in_grid_sampler, and production_volume_analytic.hlsli's
// four field textures and samplers.

#ifndef PRODUCTION_VOLUME_IN_HLSLI
#define PRODUCTION_VOLUME_IN_HLSLI

#define VOLUME_IN_NONE 0u
#define VOLUME_IN_GRID 1u
#define VOLUME_IN_ANALYTIC 2u
#define VOLUME_IN_BLEND_ALPHA 0u
#define VOLUME_IN_BLEND_PREMULTIPLIED 1u
#define VOLUME_IN_BLEND_ADDITIVE 2u
#define VOLUME_IN_BLEND_MULTIPLIED 3u

// btbh_gpu_volumes.h's BTBHVolumeInUniforms, the view's (fragment slot 2).
cbuffer VolumeIn : register(b2, space3)
{
    // x the mode (VOLUME_IN_*: none; the grid; the analytic media), y the blend (VOLUME_IN_BLEND_*), z the grid's
    // slices, w 0
    uint4 volume_in_frame;
    // the grid's near, far and slice curve's constant
    float4 volume_in_grid;
    // xy 1 / the render size; z the opacity cap
    float4 volume_in_pixel;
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
};

#include "production_volume_analytic.hlsli"

// The grid's (S, T) at pixel uv up to view depth z, as the apply reads it there.
float4 volume_in_grid_media(float2 uv, float z)
{
    const float slices = (float)volume_in_frame.z;
    const float q = clamp(volume_slice_of(volume_in_grid, z) * slices, 0.0f, slices);
    const float w = (max(q, 1.0f) - 0.5f) / slices;
    const float share = min(q, 1.0f);
    const float4 fetched = volume_in_grid_texture.SampleLevel(volume_in_grid_sampler, float3(uv, w), 0.0f);
    return volume_cap(lerp(float4(0.0f, 0.0f, 0.0f, 1.0f), fetched, share), volume_in_pixel.z);
}

// The fragment's world point and view depth from its pixel position (SV_Position: xy the pixel, z the ndc depth).
void volume_in_fragment(float4 pixel_position, out float2 uv, out float3 fragment_point, out float z)
{
    uv = pixel_position.xy * volume_in_pixel.xy;
    const float4 homogeneous = mul(
        volume_inverse_view_projection,
        float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, pixel_position.z, 1.0f)
    );
    fragment_point = homogeneous.xyz / homogeneous.w;
    z = abs(1.0f / homogeneous.w);
}

// (S, T) between the camera and the fragment: the grid's at its depth, or the analytic media's; (0, 0, 0, 1) without.
float4 volume_in_media(float2 uv, float3 fragment_point, float z)
{
    if (volume_in_frame.x == VOLUME_IN_GRID)
    {
        return volume_in_grid_media(uv, z);
    }
    if (volume_in_frame.x == VOLUME_IN_ANALYTIC)
    {
        return volume_analytic_segment(volume_analytic_ray(fragment_point, z), z);
    }
    return float4(0.0f, 0.0f, 0.0f, 1.0f);
}

// The colour a fragment writes so that its batch's blend shows it seen through the media in front of it: straight alpha
// colour * T + S, premultiplied colour * T + alpha * S, additive colour * T, multiplied lerp(1, colour, T) (a filter
// fades into the fog: the exact c * dst + S (1 - c) isn't a multiply).
float3 volume_in_colour(float3 colour, float alpha, float4 media)
{
    if (volume_in_frame.y == VOLUME_IN_BLEND_ALPHA)
    {
        return colour * media.a + media.rgb;
    }
    if (volume_in_frame.y == VOLUME_IN_BLEND_PREMULTIPLIED)
    {
        return colour * media.a + alpha * media.rgb;
    }
    if (volume_in_frame.y == VOLUME_IN_BLEND_ADDITIVE)
    {
        return colour * media.a;
    }
    return 1.0f - media.a * (1.0f - colour);
}

#endif
