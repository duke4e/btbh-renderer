Texture2D<float4> scene_texture : register(t0, space2);
SamplerState scene_sampler : register(s0, space2);

#include "production_tonemap.hlsli"
#if BTBH_HDR_OUTPUT
#include "production_hdr.hlsli"
#endif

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
#if BTBH_HDR_OUTPUT || BTBH_CEL
    // BTBHGPUPostUniforms' tail (unused here), then BTBHGPUPostHDRUniforms' two vectors (production_hdr.hlsli; unused
    // in the SDR _cel twin, which reads the grading after them).
    float2 hdr_unused_ssr_options;
    float4x4 hdr_unused_view_projection;
    float4 hdr_unused_ssr_controls;
    float4 hdr_unused_ao_controls;
    float4 hdr_unused_ssr_hit_options;
    float4 hdr_tone;
    float4 hdr_misc;
#endif
#if BTBH_CEL
    // RFC 0036 (since 0.44.0, decision 19): the cel look's grading (btbh_cel_grade_pack: vibrance, keep saturation,
    // the compression's start, the posterize levels), which only the _cel twins declare.
    float4 cel_grade;
#endif
};

struct FragmentInput
{
    float4 position : SV_Position;
    float2 texture_coordinate : TEXCOORD0;
};

float3 linear_to_srgb(float3 color)
{
    return max(
        1.055f * pow(color, 0.416666667f) - 0.055f,
        0.0f
    );
}

float3 output_color(float3 color, float2 fragment_coordinate)
{
#if BTBH_CEL
    // RFC 0036 (the _cel twins): the grading's vibrance and tone, then its posterize on the display value.
    color = linear_to_srgb(btbh_tone_map_for_output_graded(
        color,
        tonemap_mode,
        tonemap_white,
        lut_enabled,
        exposure,
        contrast,
        saturation,
        cel_grade
    ));
    [branch] if (cel_grade.w != 0.0f)
    {
        color = btbh_cel_posterize(color, cel_grade.w);
    }
#else
    color = linear_to_srgb(btbh_tone_map_for_output(
        color,
        tonemap_mode,
        tonemap_white,
        lut_enabled,
        exposure,
        contrast,
        saturation
    ));
#endif
    const float noise = frac(
        52.9829189f *
        frac(dot(fragment_coordinate, float2(0.06711056f, 0.00583715f)))
    );
    return color + (noise - 0.5f) / 255.0f;
}

#if BTBH_HDR_OUTPUT
// The SDR result before its dither, lifted by the highlight gain (production_hdr.hlsli's btbh_hdr_highlight). The heat
// comes from the LUT pass's alpha when it graded the scene (it is the last pass to see the scene's values), else from
// the input. With highlight saturation, a lifted pixel's colour moves toward the scene's: here from the input, or, after
// the LUT pass's grade (PBR Neutral, ACES), as that pass blended it, taken unclamped (it can pass 1).
float4 output_color_hdr(float4 scene_value)
{
    const float heat = lut_enabled != 0u ? scene_value.a : btbh_hdr_heat(scene_value.rgb, exposure);
    const bool graded = lut_enabled != 0u && tonemap_mode != BTBH_TONEMAP_REINHARD;
    const float3 mapped = graded && btbh_hdr_saturation_weight(heat, hdr_tone, hdr_misc.y) > 0.0f
        ? max(scene_value.rgb, 0.0f)
#if BTBH_CEL
        : btbh_tone_map_for_output_graded(
            scene_value.rgb,
            tonemap_mode,
            tonemap_white,
            lut_enabled,
            exposure,
            contrast,
            saturation,
            cel_grade
        );
    // (RFC 0036, the _cel twins: the posterize on the SDR value, before the lift, so the highlights keep
    // their gradient.)
    float3 display = linear_to_srgb(mapped);
    [branch] if (cel_grade.w != 0.0f)
    {
        display = btbh_cel_posterize(display, cel_grade.w);
    }
    return float4(
        btbh_hdr_highlight(
            display,
            heat,
            scene_value.rgb,
            saturation,
            !graded,
            hdr_tone,
            hdr_misc.y
        ),
        hdr_misc.x != 0.0f ? heat : 1.0f
    );
#else
        : btbh_tone_map_for_output(
            scene_value.rgb,
            tonemap_mode,
            tonemap_white,
            lut_enabled,
            exposure,
            contrast,
            saturation
        );
    return float4(
        btbh_hdr_highlight(
            linear_to_srgb(mapped),
            heat,
            scene_value.rgb,
            saturation,
            !graded,
            hdr_tone,
            hdr_misc.y
        ),
        hdr_misc.x != 0.0f ? heat : 1.0f
    );
#endif
}
#endif

float4 main(FragmentInput input) : SV_Target0
{
    const float4 scene_sample = scene_texture.SampleLevel(
        scene_sampler,
        input.texture_coordinate,
        0.0f
    );
#if BTBH_HDR_OUTPUT
    return output_color_hdr(scene_sample);
#else
    const float2 legacy_fragment_coordinate = float2(
        input.position.x,
        1.0f / inverse_resolution.y - input.position.y
    );
    return float4(
        output_color(
            scene_sample.rgb,
            legacy_fragment_coordinate
        ),
        1.0f
    );
#endif
}
