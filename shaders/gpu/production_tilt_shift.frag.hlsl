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

float3 scene_sample(float2 uv)
{
    return scene_texture.Sample(scene_sampler, uv).rgb;
}

float2 legacy_screen_coordinate(float2 gpu_texture_coordinate)
{
    return float2(gpu_texture_coordinate.x, 1.0f - gpu_texture_coordinate.y);
}

float2 gpu_texture_offset(float2 legacy_screen_offset)
{
    return float2(legacy_screen_offset.x, -legacy_screen_offset.y);
}

float luminance(float3 color)
{
    return dot(color, float3(0.2126f, 0.7152f, 0.0722f));
}

float3 linear_to_srgb(float3 color)
{
    return max(
        1.055f * pow(color, 0.416666667f) - 0.055f,
        0.0f
    );
}

float3 quantize_half3(float3 color)
{
    return float3(
        f16tof32(f32tof16(color.x)),
        f16tof32(f32tof16(color.y)),
        f16tof32(f32tof16(color.z))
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

float hash12(float2 value)
{
    float3 p3 = frac(float3(value.xyx) * 0.1031f);
    p3 += dot(p3, p3.yzx + 33.33f);
    return frac((p3.x + p3.y) * p3.z);
}

float3 post_tilt_shift(float2 uv)
{
    const float2 legacy_uv = legacy_screen_coordinate(uv);
    const float2 direction = normalize(focus_direction);
    const float2 normal = float2(-direction.y, direction.x);
    const float distance_to_line = abs(dot(legacy_uv - focus_point, normal));
    float amount = max(
        0.0f,
        (distance_to_line - focus_half_width) /
            max(0.00001f, 1.0f - focus_half_width)
    );
    amount = pow(saturate(amount), blur_curve);
    const float radius = amount * maximum_radius_pixels;
    if (radius < 0.5f)
    {
        return scene_sample(uv);
    }

    // 2 while the temporal upscaler runs: one turn everywhere (a per-pixel random turn is screen-fixed
    // noise it cannot reproject; its jitter smooths the fixed kernel instead).
    const float angle = tilt_shift_enabled >= 2u
        ? 0.5235988f
        : hash12(legacy_uv / inverse_resolution) * 6.2831853f;
    const float cosine = cos(angle);
    const float sine = sin(angle);
    const float2 directions[6] = {
        float2(1.0f, 0.0f),
        float2(0.5f, 0.8660254f),
        float2(-0.5f, 0.8660254f),
        float2(-1.0f, 0.0f),
        float2(-0.5f, -0.8660254f),
        float2(0.5f, -0.8660254f)
    };

    const float3 center = scene_sample(uv);
    const float center_boost =
        1.0f +
        smoothstep(
            highlight_threshold,
            1.0f,
            luminance(center)
        ) * highlight_gain;
    float3 accumulated = center * center_boost;
    float weight_sum = center_boost;

    [unroll]
    for (int index = 0; index < 6; ++index)
    {
        const float2 base = directions[index];
        const float2 rotated = float2(
            cosine * base.x + sine * base.y,
            -sine * base.x + cosine * base.y
        );
        const float3 sample_color = scene_sample(
            uv + gpu_texture_offset(rotated) * inverse_resolution * radius
        );
        const float sample_weight =
            1.1f *
            (
                1.0f +
                smoothstep(
                    highlight_threshold,
                    1.0f,
                    luminance(sample_color)
                ) * highlight_gain
            );
        accumulated += sample_color * sample_weight;
        weight_sum += sample_weight;
    }

    [unroll]
    for (int index = 0; index < 6; ++index)
    {
        const float2 base = directions[index];
        const float2 rotated = float2(
            cosine * base.x + sine * base.y,
            -sine * base.x + cosine * base.y
        );
        const float3 sample_color = scene_sample(
            uv + gpu_texture_offset(rotated) *
                inverse_resolution * radius * 0.55f
        );
        const float sample_weight =
            0.85f *
            (
                1.0f +
                smoothstep(
                    highlight_threshold,
                    1.0f,
                    luminance(sample_color)
                ) * highlight_gain
            );
        accumulated += sample_color * sample_weight;
        weight_sum += sample_weight;
    }
    return accumulated / max(weight_sum, 0.00001f);
}

#if BTBH_HDR_OUTPUT
float4 tilt_sample(float2 uv)
{
    return scene_texture.Sample(scene_sampler, uv);
}

// post_tilt_shift with the alpha (the LUT pass's heat) blurred by the same kernel and weights: keep the two the same.
float4 post_tilt_shift_hdr(float2 uv)
{
    const float2 legacy_uv = legacy_screen_coordinate(uv);
    const float2 direction = normalize(focus_direction);
    const float2 normal = float2(-direction.y, direction.x);
    const float distance_to_line = abs(dot(legacy_uv - focus_point, normal));
    float amount = max(
        0.0f,
        (distance_to_line - focus_half_width) /
            max(0.00001f, 1.0f - focus_half_width)
    );
    amount = pow(saturate(amount), blur_curve);
    const float radius = amount * maximum_radius_pixels;
    if (radius < 0.5f)
    {
        return tilt_sample(uv);
    }
    const float angle = tilt_shift_enabled >= 2u
        ? 0.5235988f
        : hash12(legacy_uv / inverse_resolution) * 6.2831853f;
    const float cosine = cos(angle);
    const float sine = sin(angle);
    const float2 directions[6] = {
        float2(1.0f, 0.0f),
        float2(0.5f, 0.8660254f),
        float2(-0.5f, 0.8660254f),
        float2(-1.0f, 0.0f),
        float2(-0.5f, -0.8660254f),
        float2(0.5f, -0.8660254f)
    };
    const float4 middle = tilt_sample(uv);
    const float center_boost =
        1.0f +
        smoothstep(
            highlight_threshold,
            1.0f,
            luminance(middle.rgb)
        ) * highlight_gain;
    float4 accumulated = middle * center_boost;
    float weight_sum = center_boost;
    [unroll]
    for (int index = 0; index < 6; ++index)
    {
        const float2 base = directions[index];
        const float2 rotated = float2(
            cosine * base.x + sine * base.y,
            -sine * base.x + cosine * base.y
        );
        const float4 sample_value = tilt_sample(
            uv + gpu_texture_offset(rotated) * inverse_resolution * radius
        );
        const float sample_weight =
            1.1f *
            (
                1.0f +
                smoothstep(
                    highlight_threshold,
                    1.0f,
                    luminance(sample_value.rgb)
                ) * highlight_gain
            );
        accumulated += sample_value * sample_weight;
        weight_sum += sample_weight;
    }
    [unroll]
    for (int index = 0; index < 6; ++index)
    {
        const float2 base = directions[index];
        const float2 rotated = float2(
            cosine * base.x + sine * base.y,
            -sine * base.x + cosine * base.y
        );
        const float4 sample_value = tilt_sample(
            uv + gpu_texture_offset(rotated) *
                inverse_resolution * radius * 0.55f
        );
        const float sample_weight =
            0.85f *
            (
                1.0f +
                smoothstep(
                    highlight_threshold,
                    1.0f,
                    luminance(sample_value.rgb)
                ) * highlight_gain
            );
        accumulated += sample_value * sample_weight;
        weight_sum += sample_weight;
    }
    return accumulated / max(weight_sum, 0.00001f);
}

// production_post.frag.hlsl's output_color_hdr on the blurred value (the heat, or the LUT pass's, blurred with it).
float4 output_color_hdr(float4 blurred)
{
    const float3 stored = quantize_half3(blurred.rgb);
    const float heat = lut_enabled != 0u ? blurred.a : btbh_hdr_heat(blurred.rgb, exposure);
    const bool graded = lut_enabled != 0u && tonemap_mode != BTBH_TONEMAP_REINHARD;
    const float3 mapped = graded && btbh_hdr_saturation_weight(heat, hdr_tone, hdr_misc.y) > 0.0f
        ? max(stored, 0.0f)
#if BTBH_CEL
        : btbh_tone_map_for_output_graded(
            stored,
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
            stored,
            saturation,
            !graded,
            hdr_tone,
            hdr_misc.y
        ),
        hdr_misc.x != 0.0f ? heat : 1.0f
    );
#else
        : btbh_tone_map_for_output(
            stored,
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
            stored,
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
#if BTBH_HDR_OUTPUT
    return output_color_hdr(post_tilt_shift_hdr(input.texture_coordinate));
#else
    const float2 legacy_fragment_coordinate = float2(
        input.position.x,
        1.0f / inverse_resolution.y - input.position.y
    );
    return float4(
        output_color(
            quantize_half3(post_tilt_shift(input.texture_coordinate)),
            legacy_fragment_coordinate
        ),
        1.0f
    );
#endif
}
