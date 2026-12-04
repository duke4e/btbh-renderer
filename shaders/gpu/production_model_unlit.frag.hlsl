Texture2D<float4> albedo_texture : register(t0, space2);
SamplerState albedo_sampler : register(s0, space2);
#if BTBH_FX
// RFC 0026 (BTBH_GPU_SCENE_SURFACE_FX_CARD: production_model_unlit_fx*.frag): the card's ramp (the batch's orm_texture,
// or the renderer's grey ramp) in the emission's place, which an FX card hasn't, so every FX file keeps the sampler
// count, order and Metal indices of the fast unlit file it mirrors; read through the renderer's clamped, linear sampler
// at mip 0 (SampleLevel: a sampled texture in the reflection).
Texture2D<float4> fx_ramp_texture : register(t1, space2);
SamplerState fx_ramp_sampler : register(s1, space2);
#else
Texture2D<float4> emission_texture : register(t1, space2);
SamplerState emission_sampler : register(s1, space2);
#endif
// RFC 0007: an SDF terrain's dig mask (production_dig_mask.hlsli).
Texture2D<float> dig_mask_texture : register(t2, space2);
SamplerState dig_mask_sampler : register(s2, space2);
#if BTBH_IN_VOLUMES
// RFC 0019 (production_model_unlit_volumes.frag, a batch with BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES on a frame with
// volumes): the view's integrated grid and the analytic media's field textures (production_volume_in.hlsli).
#include "production_volume.hlsli"
Texture3D<float4> volume_in_grid_texture : register(t3, space2);
SamplerState volume_in_grid_sampler : register(s3, space2);
Texture2D<float4> volume_field0_texture : register(t4, space2);
SamplerState volume_field0_sampler : register(s4, space2);
Texture2D<float4> volume_field0_previous_texture : register(t5, space2);
SamplerState volume_field0_previous_sampler : register(s5, space2);
Texture2D<float4> volume_field1_texture : register(t6, space2);
SamplerState volume_field1_sampler : register(s6, space2);
Texture2D<float4> volume_field1_previous_texture : register(t7, space2);
SamplerState volume_field1_previous_sampler : register(s7, space2);
#include "production_volume_in.hlsli"
#endif
#if BTBH_SOFT_FADE
// 0.27.1 (BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE: production_model_unlit_soft.frag, and _soft_volumes.frag with the volumes'
// textures): the opaque scene's distance from the view's camera per pixel (production_scene_distance; 1e6 over the
// background), after the variant's other textures, read at the pixel through a nearest sampler (a texture only loaded
// would be reflected as a storage texture), or a fallback never read when the block says the batch doesn't fade.
#if BTBH_IN_VOLUMES
Texture2D<float> soft_fade_scene_distance : register(t8, space2);
SamplerState soft_fade_scene_distance_sampler : register(s8, space2);
#else
Texture2D<float> soft_fade_scene_distance : register(t3, space2);
SamplerState soft_fade_scene_distance_sampler : register(s3, space2);
#endif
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
#if BTBH_FX
    // RFC 0026: the card's block after the dig mask's (btbh_gpu_scene.c's BTBHGPUSceneFxUniforms, 112 bytes; no fifth
    // block is possible beside _soft_volumes' four): production_fx_card.hlsli says what each holds.
    float4 fx_cell;
    float4 fx_grid;
    float4 fx_noise;
    float4 fx_ramp;
    uint4 fx_options;
#endif
};

#if BTBH_FX
#include "production_fx_card.hlsli"
#endif

#if BTBH_SOFT_FADE
// 0.27.1: the flagged batch's block in its view (btbh_gpu_scene.c's BTBHGPUSceneSoftFadeUniforms), after the variant's
// other blocks (fragment slot 2; 3 after the volumes' VolumeIn).
#if BTBH_IN_VOLUMES
cbuffer SoftFade : register(b3, space3)
#else
cbuffer SoftFade : register(b2, space3)
#endif
{
    // The view's inverse view-projection as the scene draws it (the distance pass's: FSR 3's jitter in it).
    float4x4 soft_fade_inverse_view_projection;
    // xyz the view's camera (the distance pass's), w 0
    float4 soft_fade_camera;
    // x, y 1 / the render size; z the fade's distance (surface_parameters0.x); w 1 when the batch fades (the distance
    // drawn and z above 0), else 0 (nothing read: the fragment as without the bit)
    float4 soft_fade_pixel;
    // x how the blend takes the fade: 0 the alpha (ALPHA, ADDITIVE with transparency), 1 the colour and the alpha
    // (PREMULTIPLIED_ALPHA, ADDITIVE without), 2 the colour toward white (MULTIPLIED); yzw 0
    uint4 soft_fade_options;
};

// What the soft fade leaves of the fragment, the lit particle's curve (production_particle_lit.frag): saturate((s - d) /
// x), d its distance from the camera where its pixel's ray meets its depth (the world as drawn, bent by the curvature)
// and s the opaque scene's along the same ray, as the distance pass measures it.
float soft_fade_share(float4 pixel_position)
{
    if (soft_fade_pixel.w < 0.5f)
    {
        return 1.0f;
    }
    const float2 pixel_uv = pixel_position.xy * soft_fade_pixel.xy;
    const float4 homogeneous = mul(
        soft_fade_inverse_view_projection,
        float4(pixel_uv.x * 2.0f - 1.0f, 1.0f - pixel_uv.y * 2.0f, pixel_position.z, 1.0f)
    );
    const float camera_distance = length(homogeneous.xyz / homogeneous.w - soft_fade_camera.xyz);
    const float scene_distance =
        soft_fade_scene_distance.SampleLevel(soft_fade_scene_distance_sampler, pixel_uv, 0.0f);
    return saturate((scene_distance - camera_distance) / soft_fade_pixel.z);
}
#endif

struct FragmentInput
{
#if BTBH_IN_VOLUMES || BTBH_SOFT_FADE
    float4 pixel_position : SV_Position;
#endif
    [[vk::location(0)]] float4 color : TEXCOORD0;
    [[vk::location(1)]] float2 texture_coordinate : TEXCOORD1;
    [[vk::location(2)]] float3 world_position : TEXCOORD2;
    // BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR (since 0.11.0): custom x, the instance's light.
#if BTBH_FX
    // (RFC 0026: an FX card's custom floats, the instance's and the same at every vertex, taken flat: an infinity
    // reaches the fragment as it is, where interpolation would make it a NaN.)
    [[vk::location(5)]] nointerpolation float4 instance_custom : TEXCOORD5;
#else
    [[vk::location(5)]] float4 instance_custom : TEXCOORD5;
#endif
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
#if BTBH_FX
    // RFC 0026: the FX card's colour in place of the albedo's and the emission's (production_fx_card.hlsli), in the form
    // the fast unlit shader's output takes for the blend; a fragment cut by alpha_cutoff, dug or eroded is discarded
    // there. Everything after it is the fast unlit shader's.
    FragmentOutput output;
    output.color = btbh_fx_card_colour(
        albedo_texture,
        albedo_sampler,
        fx_ramp_texture,
        fx_ramp_sampler,
        input.texture_coordinate,
        input.color,
        input.instance_custom,
        fx_cell,
        fx_grid,
        fx_noise,
        fx_ramp,
        fx_options.x,
        alpha_cutoff,
        dug
    );
    const float3 emission = 0.0f;
#else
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
#endif
#if BTBH_SOFT_FADE
    {
        // 0.27.1: the soft fade where it meets the scene behind it, by its blend, before the volumes in front of it. A
        // fragment it leaves whole (x or more in front of the scene, over the background) is as without the bit.
        const float share = soft_fade_share(input.pixel_position);
        [branch]
        if (share < 1.0f)
        {
            if (soft_fade_options.x == 0u)
            {
                output.color.a *= share;
            }
            else if (soft_fade_options.x == 1u)
            {
                output.color *= share;
            }
            else
            {
                output.color = output.color * share + (1.0f - share);
            }
        }
    }
#endif
#if BTBH_IN_VOLUMES
    {
        // RFC 0019: the media in front of it at its own depth, by its blend.
        float2 pixel_uv;
        float3 fragment_point;
        float view_depth;
        volume_in_fragment(input.pixel_position, pixel_uv, fragment_point, view_depth);
        output.color.rgb = volume_in_colour(output.color.rgb, output.color.a,
            volume_in_media(pixel_uv, fragment_point, view_depth));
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
