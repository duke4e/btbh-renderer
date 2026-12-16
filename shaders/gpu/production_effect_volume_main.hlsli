#ifndef PRODUCTION_EFFECT_VOLUME_MAIN_HLSLI
#define PRODUCTION_EFFECT_VOLUME_MAIN_HLSLI

// Effect volumes (RFC 0038, since 0.47.0): the fragment files' entry, after production_effect_volume_resources.hlsli and one effect
// (sfx/sfx_*.hlsli, which defines sfx_effect). The proxy's back faces draw with no depth test; each pixel casts the
// view's ray through the stage, stopped at the scene's distance (the soft fade's pass), and blends the effect's
// premultiplied result over the scene.
//
// The effects were made for an 8-bit target their numbers go to as they are (sfxlab's Rgba8Unorm), so the colour is
// display-coded: it's decoded to linear (sRGB's curve) before the tint, which carries the host's brightness.

struct EffectVolumeInput
{
    float4 position : SV_Position;
    nointerpolation float4 row_x : TEXCOORD0;
    nointerpolation float4 row_y : TEXCOORD1;
    nointerpolation float4 row_z : TEXCOORD2;
    nointerpolation float4 tint : TEXCOORD3;
    nointerpolation float4 params : TEXCOORD4;
    nointerpolation float4 sun_stage : TEXCOORD5;
    nointerpolation float4 sun_colour : TEXCOORD6;
    nointerpolation float4 ambient : TEXCOORD7;
};

struct EffectVolumeOutput
{
    float4 color : SV_Target0;
    float4 reactive : SV_Target1;
};

float3 btbh_effect_volume_decode(float3 display)
{
    const float3 c = saturate(display);
    return select(c <= 0.04045f, c / 12.92f, pow((c + 0.055f) / 1.055f, 2.4f));
}

EffectVolumeOutput main(EffectVolumeInput input)
{
    const float2 pixel_uv = input.position.xy * soft_fade_pixel.xy;
    // The pixel's ray as the scene draws it: the camera, and the point at the far plane's depth (any depth on the ray).
    const float4 homogeneous = mul(
        soft_fade_inverse_view_projection,
        float4(pixel_uv.x * 2.0f - 1.0f, 1.0f - pixel_uv.y * 2.0f, 0.5f, 1.0f)
    );
    const float3 camera = soft_fade_camera.xyz;
    const float3 world_direction = normalize(homogeneous.xyz / homogeneous.w - camera);
    const float scene_distance = soft_fade_pixel.w > 0.5f
        ? effect_volume_scene_distance.SampleLevel(effect_volume_scene_distance_sampler, pixel_uv, 0.0f)
        : 1e6f;
    const float3 ro = float3(
        dot(input.row_x.xyz, camera) + input.row_x.w,
        dot(input.row_y.xyz, camera) + input.row_y.w,
        dot(input.row_z.xyz, camera) + input.row_z.w);
    const float3 stage_direction = float3(
        dot(input.row_x.xyz, world_direction),
        dot(input.row_y.xyz, world_direction),
        dot(input.row_z.xyz, world_direction));
    const float stage_per_world = length(stage_direction);
    const float3 rd = stage_direction / max(stage_per_world, 1e-20f);
    const float scene_t = min(scene_distance * stage_per_world, 1e6f);
    sfx_sun_direction = input.sun_stage.xyz;
    sfx_sun_colour = input.sun_colour.rgb;
    sfx_ambient_colour = input.ambient.rgb;
    sfx_light_floor = input.params.z;
    const float4 effect = sfx_effect(ro, rd, scene_t, input.params.x, input.params.y);
    EffectVolumeOutput output;
    const float alpha = saturate(effect.a) * input.tint.a;
    // Premultiplied: the colour decoded (a premultiplied colour's curve, near enough), the tint's brightness on it.
    output.color = float4(btbh_effect_volume_decode(effect.rgb) * input.tint.rgb * input.tint.a, alpha);
    output.reactive = float4(procedural_controls.z > 0.0f ? saturate(max(alpha, dot(output.color.rgb, 0.333f)) *
        procedural_controls.z) : 0.0f, 0.0f, 0.0f, 0.0f);
    return output;
}

#endif
