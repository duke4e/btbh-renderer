Texture2D<float4> albedo_texture : register(t0, space2);
SamplerState albedo_sampler : register(s0, space2);
Texture2D<float4> emission_texture : register(t1, space2);
SamplerState emission_sampler : register(s1, space2);
// RFC 0007: an SDF terrain's dig mask (production_dig_mask.hlsli).
Texture2D<float> dig_mask_texture : register(t2, space2);
SamplerState dig_mask_sampler : register(s2, space2);
#if BTBH_IN_VOLUMES
// RFC 0019 (production_model_unlit_volumes.frag, a batch with BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES on a frame with
// volumes): the view's integrated grid, the scene's distance (the opaque depth behind, for VOLUME_IN_COMPOSITE) and
// the analytic media's field textures (production_volume_in.hlsli).
#include "production_volume.hlsli"
Texture3D<float4> volume_in_grid_texture : register(t3, space2);
SamplerState volume_in_grid_sampler : register(s3, space2);
Texture2D<float> volume_in_scene_distance : register(t4, space2);
SamplerState volume_in_scene_distance_sampler : register(s4, space2);
Texture2D<float4> volume_field0_texture : register(t5, space2);
SamplerState volume_field0_sampler : register(s5, space2);
Texture2D<float4> volume_field0_previous_texture : register(t6, space2);
SamplerState volume_field0_previous_sampler : register(s6, space2);
Texture2D<float4> volume_field1_texture : register(t7, space2);
SamplerState volume_field1_sampler : register(s7, space2);
Texture2D<float4> volume_field1_previous_texture : register(t8, space2);
SamplerState volume_field1_previous_sampler : register(s8, space2);
#include "production_volume_in.hlsli"
#endif

#include "production_temporal.hlsli"
#include "production_dig_mask.hlsli"
#include "production_light_factor.hlsli"

cbuffer MaterialPBR : register(b0, space3)
{
    float4 unused_material_prefix[11];
    float4 emission_color_energy;
    // Read for BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR's bit only (production_light_factor.hlsli).
    uint unlit_enabled;
    float alpha_cutoff;
    uint unused_surface_variant;
    float unused_surface_time;
    float4 unused_material_middle[17];
    // z: the reactive mask's scale (transparent pass while the temporal upscaler runs, 0 otherwise).
    float4 procedural_controls;
};

cbuffer DigMask : register(b1, space3)
{
    float4 dig_mask_origin;
    float4 dig_mask_scale;
};

struct FragmentInput
{
#if BTBH_IN_VOLUMES
    float4 pixel_position : SV_Position;
#endif
    [[vk::location(0)]] float4 color : TEXCOORD0;
    [[vk::location(1)]] float2 texture_coordinate : TEXCOORD1;
    [[vk::location(2)]] float3 world_position : TEXCOORD2;
    // BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR (since 0.11.0): custom x, the instance's light.
    [[vk::location(5)]] float4 instance_custom : TEXCOORD5;
    [[vk::location(9)]] float4 motion_clip_xy : TEXCOORD9;
    [[vk::location(10)]] float2 motion_clip_w : TEXCOORD10;
};

struct FragmentOutput
{
    float4 color : SV_Target0;
    float4 ambient : SV_Target1;
    float4 normal : SV_Target2;
    float4 ambient_specular : SV_Target3;
    float4 emission : SV_Target4;
    float4 velocity : SV_Target5;
};

FragmentOutput main(FragmentInput input)
{
    const bool dug = btbh_dig_mask_hidden(
        dig_mask_texture,
        dig_mask_sampler,
        dig_mask_origin,
        dig_mask_scale,
        input.world_position
    );
    const float4 raw_albedo = albedo_texture.Sample(
        albedo_sampler,
        input.texture_coordinate
    );
    const float4 albedo = float4(
        raw_albedo.rgb * input.color.rgb,
        raw_albedo.a * input.color.a
    );
    // Sampled before the discard: after one (OpKill) the quad's implicit derivatives are undefined.
    const float3 emission = emission_texture.Sample(
        emission_sampler,
        input.texture_coordinate
    ).rgb * emission_color_energy.rgb *
        (emission_color_energy.w * btbh_instance_light_factor(unlit_enabled, input.instance_custom));
    if (albedo.a < alpha_cutoff || dug)
    {
        discard;
    }
    FragmentOutput output;
    output.color = float4(albedo.rgb + emission, albedo.a);
#if BTBH_IN_VOLUMES
    {
        // RFC 0019: the media in front of it at its own depth, by its blend.
        float2 pixel_uv;
        float3 fragment_point;
        float view_depth;
        volume_in_fragment(input.pixel_position, pixel_uv, fragment_point, view_depth);
        const float scene_distance = volume_in_frame.x == VOLUME_IN_COMPOSITE
            ? volume_in_scene_distance.SampleLevel(volume_in_scene_distance_sampler, pixel_uv, 0.0f)
            : 1.0e6f;
        float4 own_media;
        float4 behind_media;
        volume_in_media(pixel_uv, fragment_point, view_depth, scene_distance, own_media, behind_media);
        output.color.rgb = volume_in_colour(output.color.rgb, output.color.a, own_media, behind_media);
    }
#endif
    output.ambient = 0.0f;
    output.normal = 0.0f;
    output.ambient_specular = 0.0f;
    output.emission = float4(emission, 1.0f);
    output.velocity = float4(
        btbh_temporal_velocity(input.motion_clip_xy, input.motion_clip_w),
        0.0f,
        0.0f
    );
    if (procedural_controls.z > 0.0f)
    {
        output.ambient = float4(
            btbh_temporal_reactive(output.color, procedural_controls.z),
            0.0f,
            0.0f,
            0.0f
        );
    }
    return output;
}
