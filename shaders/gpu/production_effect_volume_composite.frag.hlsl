// Effect volumes (RFC 0038, since 0.47.0): the half-resolution effect volumes laid over the scene, in the transparent
// pass at a view's first batch with one, with production_post_view.vert's triangle clipped to the view's half. The
// half target holds their premultiplied colour and coverage (cleared to 0, each blended over the last); it is sampled
// bilinear at each pixel's centre (a full pixel's position times 0.5 is its place in the half target, whose viewport
// was exactly half the render size) and blended premultiplied over the scene. The reactive mask (FSR 3's, the phone
// TAAU's) takes the effect volumes' formula, from the composited colour and alpha.

Texture2D<float4> effect_volume_half : register(t0, space2);
SamplerState effect_volume_half_sampler : register(s0, space2);

cbuffer EffectVolumeComposite : register(b0, space3)
{
    // xy: 0.5 / the half target's size; z: the reactive mask's scale (0 without the mask).
    float4 composite_controls;
};

struct CompositeInput
{
    float4 position : SV_Position;
    float2 texture_coordinate : TEXCOORD0;
};

struct CompositeOutput
{
    float4 color : SV_Target0;
    float4 reactive : SV_Target1;
};

CompositeOutput main(CompositeInput input)
{
    const float4 effect = effect_volume_half.SampleLevel(effect_volume_half_sampler,
        input.position.xy * composite_controls.xy, 0.0f);
    CompositeOutput output;
    output.color = effect;
    output.reactive = float4(composite_controls.z > 0.0f ? saturate(max(effect.a, dot(effect.rgb, 0.333f)) *
        composite_controls.z) : 0.0f, 0.0f, 0.0f, 0.0f);
    return output;
}
