// Lit volumes (RFC 0019 phase 1): the integrate pass, one thread a column of one view's grid, front to back. Each slice
// holds what the froxel pass wrote (light scattered per extinction and extinction; emission per unit length and the
// local volumes' extinction), taken as even over the slice's length along the column's ray; its scattered light is
// integrated energy-conservingly ((source) (1 - e^(-sigma l)) / sigma, Hillaire 2015). Writes, at each slice's far end,
// integrated_output = (the light scattered toward the eye so far, the transmittance so far) and local_output.r = the
// local volumes' transmittance so far (FSR 3's reactive mask). btbh_gpu_volumes.h's btbh_volume_integrate_column is the
// reference.

#include "production_volume.hlsli"

// Read at texel centres through a nearest sampler (a texture only loaded would be reflected as a storage texture).
Texture3D<float4> scatter_texture : register(t0, space0);
SamplerState scatter_sampler : register(s0, space0);
Texture3D<float4> emission_texture : register(t1, space0);
SamplerState emission_sampler : register(s1, space0);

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
}
