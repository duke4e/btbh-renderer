#ifndef PRODUCTION_EFFECT_VOLUME_RESOURCES_HLSLI
#define PRODUCTION_EFFECT_VOLUME_RESOURCES_HLSLI

// Effect volumes (RFC 0038, since 0.47.0): the fragment files' resources, laid out as an FX card's with the soft fade (the scene binds
// them through the FX card's path): sampler 1 the noise lattice in the ramp's place, sampler 3 the scene's distance;
// block 0 the material's (the reactive mask's scale), block 2 the soft fade's (the view's inverse view-projection, its
// camera and 1 / the render size). Samplers 0 and 2 (the albedo, the dig mask) and block 1 are bound, not read.

Texture3D<float> sfx_noise : register(t1, space2);
SamplerState sfx_noise_sampler : register(s1, space2);
Texture2D<float> effect_volume_scene_distance : register(t3, space2);
SamplerState effect_volume_scene_distance_sampler : register(s3, space2);

cbuffer MaterialPBR : register(b0, space3)
{
    float4 unused_material_prefix[11];
    float4 unused_emission_color_energy;
    uint unused_unlit_enabled;
    float unused_alpha_cutoff;
    uint unused_surface_variant;
    float unused_surface_time;
    float4 unused_material_middle[17];
    // z: the reactive mask's scale (transparent pass while the temporal upscaler runs, 0 otherwise).
    float4 procedural_controls;
};

cbuffer SoftFade : register(b2, space3)
{
    float4x4 soft_fade_inverse_view_projection;
    float4 soft_fade_camera;
    // x, y 1 / the render size; w 1 when the scene's distance was drawn this frame
    float4 soft_fade_pixel;
    uint4 soft_fade_options;
};

#endif
