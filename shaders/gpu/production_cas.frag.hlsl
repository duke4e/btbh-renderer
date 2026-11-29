Texture2D<float4> scene_texture : register(t0, space2);
SamplerState scene_sampler : register(s0, space2);

cbuffer PostUniforms : register(b0, space3)
{
    float2 inverse_resolution;
    float tonemap_white;
    float cas_sharpness;
    float2 focus_point;
    float2 focus_direction;
    float focus_half_width;
    float maximum_radius_pixels;
    float blur_curve;
    float highlight_threshold;
    float highlight_gain;
    uint lut_enabled;
    uint cas_enabled;
    uint tilt_shift_enabled;
    uint ssao_enabled;
    uint tonemap_mode;
    float exposure;
    float contrast;
    float4x4 inverse_view_projection;
    float projection_scale_y;
    float saturation;
#if BTBH_HDR_OUTPUT
    // BTBHGPUPostUniforms' tail (unused here), then BTBHGPUPostHDRUniforms' two vectors (production_hdr.hlsli): the
    // highlight saturation decides whether the LUT pass may have written values above 1 (RFC 0017 phase 2).
    float2 hdr_unused_ssr_options;
    float4x4 hdr_unused_view_projection;
    float4 hdr_unused_ssr_controls;
    float4 hdr_unused_ao_controls;
    float4 hdr_unused_ssr_hit_options;
    float4 hdr_tone;
    float4 hdr_misc;
#endif
};

struct FragmentInput
{
    float4 position : SV_Position;
    float2 texture_coordinate : TEXCOORD0;
};

float3 scene_sample(float2 uv)
{
    return scene_texture.Sample(scene_sampler, uv).rgb;
}

float3 post_cas(float2 uv)
{
    const float3 a = scene_sample(
        uv + float2(0.0f, -inverse_resolution.y)
    );
    const float3 b = scene_sample(
        uv + float2(-inverse_resolution.x, 0.0f)
    );
    const float3 e = scene_sample(uv);
    const float3 c = scene_sample(
        uv + float2(inverse_resolution.x, 0.0f)
    );
    const float3 d = scene_sample(
        uv + float2(0.0f, inverse_resolution.y)
    );
    const float minimum_green = min(
        e.g,
        min(min(a.g, b.g), min(c.g, d.g))
    );
    const float maximum_green = max(
        e.g,
        max(max(a.g, b.g), max(c.g, d.g))
    );
    const float amplitude =
        1.0f / lerp(8.0f, 5.0f, saturate(cas_sharpness));
    // AMD CAS: the neighbour lobe is negative, so the filter sharpens. saturate() keeps HDR
    // input (green above 1) from taking the square root of a negative number.
    const float amount = sqrt(saturate(
        min(1.0f - maximum_green, minimum_green) /
        max(maximum_green, 0.0001f)
    ));
    const float weight = -amplitude * amount;
    return
        (e + (a + b + c + d) * weight) /
        (1.0f + 4.0f * weight);
}

#if BTBH_HDR_OUTPUT
// RFC 0017 phase 2: with highlight saturation the LUT pass (PBR Neutral, ACES) writes blended highlights whose red or
// blue can pass 1 while green, which alone sets CAS's amount, stays under it; and the output pass takes every pixel past
// the knee unclamped (max(., 0), not saturate). So with the LUT and saturation above 0 each channel is capped at
// max(highest tap, 1): where its taps are all at or under 1 that is saturate's old clip at 1 (the picture doesn't jump
// as saturation leaves 0, nor across the knee), and where a tap passes 1 the result is kept within the taps' own range,
// channel by channel: no overshoot past the neighbourhood. Elsewhere (no LUT, Reinhard, saturation 0) it is post_cas as
// it was.
float3 post_cas_hdr(float2 uv)
{
    const float3 sharpened = post_cas(uv);
    // (tonemap_mode 0 is Reinhard, BTBH_TONEMAP_REINHARD: its LUT input is the scene, nothing blended.)
    if (lut_enabled == 0u || tonemap_mode == 0u || !(hdr_misc.y > 0.0f))
    {
        return sharpened;
    }
    const float3 a = scene_sample(uv + float2(0.0f, -inverse_resolution.y));
    const float3 b = scene_sample(uv + float2(-inverse_resolution.x, 0.0f));
    const float3 e = scene_sample(uv);
    const float3 c = scene_sample(uv + float2(inverse_resolution.x, 0.0f));
    const float3 d = scene_sample(uv + float2(0.0f, inverse_resolution.y));
    const float3 lowest = min(e, min(min(a, b), min(c, d)));
    const float3 highest = max(e, max(max(a, b), max(c, d)));
    if (max(highest.r, max(highest.g, highest.b)) > 1.0f)
    {
        return clamp(sharpened, lowest, highest);
    }
    return min(sharpened, max(highest, 1.0f));
}
#endif

float4 main(FragmentInput input) : SV_Target0
{
#if BTBH_HDR_OUTPUT
    return float4(
        post_cas_hdr(input.texture_coordinate),
        scene_texture.Sample(scene_sampler, input.texture_coordinate).a
    );
#else
    return float4(post_cas(input.texture_coordinate), 1.0f);
#endif
}
