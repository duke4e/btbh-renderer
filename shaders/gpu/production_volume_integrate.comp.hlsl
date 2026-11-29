// Lit volumes (RFC 0019 phase 1): the integrate pass, one thread a column of one view's grid, front to back. Each slice
// holds what the froxel pass wrote (light scattered per extinction and extinction; emission per unit length and the
// local volumes' extinction), taken as even over the slice's length along the column's ray; its scattered light is
// integrated energy-conservingly ((source) (1 - e^(-sigma l)) / sigma, Hillaire 2015). Writes, at each slice's far end,
// integrated_output = (the light scattered toward the eye so far, the transmittance so far) and local_output.r = the
// local volumes' transmittance so far (FSR 3's reactive mask). btbh_gpu_volumes.h's btbh_volume_integrate_column is the
// reference.
//
// (Since 0.20.0) production_volume_integrate_global_cap.comp is this source with BTBH_VOLUME_GLOBAL_CAP 1, the pass of
// a setting whose global medium takes its own cap (BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL, the cap in depth.w):
// it also reads the global-cap froxel pass's visibility (b 1 where a froxel holds the global medium, which then holds
// its colour and extinction in emission and the local volumes' share of the rest's extinction in g), keeps the global
// medium's own transmittance and light apart from the rest's down the column, and writes them combined with the global
// medium's opacity capped and its light scaled by the share of its opacity seen through the rest that lies short of
// the cap (btbh_volume_integrate_column_global_cap is its reference). Without the define this source is what it was,
// to the byte.

#ifndef BTBH_VOLUME_GLOBAL_CAP
#define BTBH_VOLUME_GLOBAL_CAP 0
#endif

#include "production_volume.hlsli"

// Read at texel centres through a nearest sampler (a texture only loaded would be reflected as a storage texture).
Texture3D<float4> scatter_texture : register(t0, space0);
SamplerState scatter_sampler : register(s0, space0);
Texture3D<float4> emission_texture : register(t1, space0);
SamplerState emission_sampler : register(s1, space0);
#if BTBH_VOLUME_GLOBAL_CAP
// The froxel pass's visibility this frame: b 1 where the froxel holds the global medium, g the local volumes' share of
// the rest's extinction.
Texture3D<float4> visibility_texture : register(t2, space0);
SamplerState visibility_sampler : register(s2, space0);
#endif

[[vk::image_format("rgba16f")]] RWTexture3D<float4> integrated_output : register(u0, space1);
[[vk::image_format("rgba8")]] RWTexture3D<float4> local_output : register(u1, space1);

// btbh_gpu_volumes.h's BTBHVolumeIntegrateUniforms.
cbuffer IntegrateUniforms : register(b0, space2)
{
    float4x4 inverse_view_projection;
    float4x4 view_projection;
    uint4 grid;
    float4 depth;
};

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= grid.x || id.y >= grid.y)
    {
        return;
    }
    const float2 uv = (float2(id.xy) + 0.5f) / float2(grid.xy);
    const VolumeRay ray = volume_ray(inverse_view_projection, view_projection, float2(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f));
    const float length_per_depth = length(ray.direction) / ray.depth_step;
#if BTBH_VOLUME_GLOBAL_CAP
    // The global medium (_g) and the rest (_r), each its own transmittance and light: the global medium's light seen
    // through both, the rest's through the rest and through the global medium's transmittance held at 1 - cap. And the
    // global medium's opacity seen through the rest (A: the light it would send of a colour of 1), with A's part short
    // of the cap (A_cap): past the cap its light is scaled by A_cap / A.
    const float cap = depth.w;
    const float floor_g = 1.0f - cap;
    float3 scattered_r = 0.0f;
    float3 scattered_g = 0.0f;
    float transmittance_r = 1.0f;
    float transmittance_g = 1.0f;
    float seen_haze = 0.0f;
    float seen_haze_capped = 0.0f;
    float local_transmittance = 1.0f;
    [loop]
    for (uint k = 0u; k < grid.z; ++k)
    {
        const float3 coordinate = float3(uv, ((float)k + 0.5f) / (float)grid.z);
        const float4 scatter = scatter_texture.SampleLevel(scatter_sampler, coordinate, 0.0f);
        const float4 emission = emission_texture.SampleLevel(emission_sampler, coordinate, 0.0f);
        const float4 visibility = visibility_texture.SampleLevel(visibility_sampler, coordinate, 0.0f);
        const float z0 = volume_depth_at(depth, (float)k / (float)grid.z);
        const float z1 = volume_depth_at(depth, (float)(k + 1u) / (float)grid.z);
        const float step = (z1 - z0) * length_per_depth;
        const float sigma = scatter.a;
        // A froxel holding the global medium holds the whole source per unit extinction, and the global medium's colour
        // and extinction; the local volumes' extinction is their share of the rest's (FSR 3's reactive mask alone).
        const bool folded = visibility.b > 0.5f;
        const float sigma_g = folded ? min(emission.a, sigma) : 0.0f;
        const float sigma_r = sigma - sigma_g;
        const float sigma_local = folded ? visibility.g * sigma_r : emission.a;
        const float3 source = folded ? sigma * scatter.rgb : sigma * scatter.rgb + emission.rgb;
        const float3 source_g = folded ? sigma_g * emission.rgb : 0.0f;
        const float3 source_r = max(source - source_g, 0.0f);
        const float slice_t_r = sigma_r > VOLUME_EMPTY ? exp(-sigma_r * step) : 1.0f;
        const float slice_t_g = sigma_g > VOLUME_EMPTY ? exp(-sigma_g * step) : 1.0f;
        // The rest's light: dimmed within the slice by everything while the global medium is short of its cap, and by
        // the rest alone once it is there (where the slice starts, or from where in the slice it gets there).
        const bool at_cap = transmittance_g <= floor_g;
        const float sigma_for_r = at_cap ? sigma_r : sigma;
        float3 slice_r = source_r * step;
        if (sigma_for_r > VOLUME_EMPTY)
        {
            slice_r = source_r * ((1.0f - exp(-sigma_for_r * step)) / sigma_for_r);
        }
        // The whole extinction's share of the slice (what the global medium's light and opacity take), and its part
        // short of the cap (all of it short of the cap, none past it).
        const float slice_share = sigma > VOLUME_EMPTY ? (1.0f - exp(-sigma * step)) / sigma : step;
        float slice_share_capped = at_cap ? 0.0f : slice_share;
        [branch]
        if (!at_cap && transmittance_g * slice_t_g < floor_g)
        {
            // It gets there t_cap into the slice: up to there everything dims the rest's light, then the rest alone,
            // seen through 1 - cap (relative to the global medium's transmittance where the slice starts).
            const float t_cap = log(transmittance_g / floor_g) / sigma_g;
            const float front = t_cap * volume_ramp_shares(sigma * t_cap).x;
            const float back = exp(-sigma_r * t_cap) * (step - t_cap) * volume_ramp_shares(sigma_r * (step - t_cap)).x;
            slice_r = source_r * (front + (floor_g / transmittance_g) * back);
            slice_share_capped = front;
        }
        const float seen_g = transmittance_r * transmittance_g;
        scattered_r += (transmittance_r * max(transmittance_g, floor_g)) * slice_r;
        scattered_g += seen_g * (source_g * slice_share);
        seen_haze += seen_g * sigma_g * slice_share;
        seen_haze_capped += seen_g * sigma_g * slice_share_capped;
        transmittance_r *= slice_t_r;
        transmittance_g *= slice_t_g;
        local_transmittance *= exp(-sigma_local * step);
        // Past the cap the global medium's opacity is held at it and its light scaled by A_cap / A: the share of its
        // opacity seen through the rest that lies short of the cap (cap / its opacity where the rest doesn't change
        // over it, volume_cap's rule; the haze a field hides doesn't dim the haze in front of the field).
        const float opacity_g = 1.0f - transmittance_g;
        float scale = 1.0f;
        float capped_g = transmittance_g;
        if (opacity_g > cap && opacity_g > 0.000001f)
        {
            scale = min(seen_haze_capped / max(seen_haze, 1.0e-30f), 1.0f);
            capped_g = floor_g;
        }
        const uint3 texel = uint3(id.xy, k);
        integrated_output[texel] = float4(scattered_r + scattered_g * scale, transmittance_r * capped_g);
        local_output[texel] = float4(local_transmittance, 0.0f, 0.0f, 1.0f);
    }
#else
    float3 scattered = 0.0f;
    float transmittance = 1.0f;
    float local_transmittance = 1.0f;
    [loop]
    for (uint k = 0u; k < grid.z; ++k)
    {
        const float3 coordinate = float3(uv, ((float)k + 0.5f) / (float)grid.z);
        const float4 scatter = scatter_texture.SampleLevel(scatter_sampler, coordinate, 0.0f);
        const float4 emission = emission_texture.SampleLevel(emission_sampler, coordinate, 0.0f);
        const float z0 = volume_depth_at(depth, (float)k / (float)grid.z);
        const float z1 = volume_depth_at(depth, (float)(k + 1u) / (float)grid.z);
        const float step = (z1 - z0) * length_per_depth;
        const float sigma = scatter.a;
        const float3 source = sigma * scatter.rgb + emission.rgb;
        float3 slice = source * step;
        float slice_transmittance = 1.0f;
        if (sigma > VOLUME_EMPTY)
        {
            slice_transmittance = exp(-sigma * step);
            slice = source * ((1.0f - slice_transmittance) / sigma);
        }
        scattered += transmittance * slice;
        transmittance *= slice_transmittance;
        local_transmittance *= exp(-emission.a * step);
        const uint3 texel = uint3(id.xy, k);
        integrated_output[texel] = float4(scattered, transmittance);
        local_output[texel] = float4(local_transmittance, 0.0f, 0.0f, 1.0f);
    }
#endif
}
