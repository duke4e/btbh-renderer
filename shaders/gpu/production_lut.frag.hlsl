Texture2D<float4> scene_texture : register(t0, space2);
SamplerState scene_sampler : register(s0, space2);
Texture2D<float4> lut_texture : register(t1, space2);
SamplerState lut_sampler : register(s1, space2);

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
    // in the SDR _cel twin, which reads the grading after them): the highlight saturation blends here, before the
    // table's grade is lost.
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
    // the compression's start, the posterize levels), which only the _cel twins declare: its vibrance and tone run
    // before the table, its posterize in the output pass after it.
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

float3 grade_lut(float3 color)
{
    const float lut_size = 64.0f;
    const float tiles_per_row = 8.0f;
    const float texture_size = 512.0f;
#if BTBH_CEL
    const float3 prepared = btbh_prepare_lut_input_graded(
        color,
        tonemap_mode,
        tonemap_white,
        exposure,
        contrast,
        saturation,
        cel_grade
    );
#else
    const float3 prepared = btbh_prepare_lut_input(
        color,
        tonemap_mode,
        tonemap_white,
        exposure,
        contrast,
        saturation
    );
#endif
    const float3 raw = saturate(pow(max(prepared, 0.0f), 1.0f / 2.2f));
    const float blue_index = raw.b * (lut_size - 1.0f);
    const float lower_index = floor(blue_index);
    const float upper_index = min(lut_size - 1.0f, lower_index + 1.0f);
    const float2 lower_tile = float2(
        fmod(lower_index, tiles_per_row),
        floor(lower_index / tiles_per_row)
    );
    const float2 upper_tile = float2(
        fmod(upper_index, tiles_per_row),
        floor(upper_index / tiles_per_row)
    );
    const float2 tile_size = 1.0f / tiles_per_row;
    const float2 texel = 0.5f / texture_size;
    const float2 sample_uv =
        texel + raw.rg * ((lut_size - 1.0f) / texture_size);
    const float3 lower = lut_texture.Sample(
        lut_sampler,
        lower_tile * tile_size + sample_uv
    ).rgb;
    const float3 upper = lut_texture.Sample(
        lut_sampler,
        upper_tile * tile_size + sample_uv
    ).rgb;
    return pow(
        max(lerp(lower, upper, frac(blue_index)), 0.0f),
        2.2f
    );
}

float3 post_lut(float2 uv)
{
    return grade_lut(scene_sample(uv));
}

#if BTBH_HDR_OUTPUT
// grade_lut's table on a value already prepared (linear display colour, 0-1): the second sample, for the highlight's
// hue-kept colour. Keep the two the same.
float3 grade_lut_prepared(float3 prepared)
{
    const float lut_size = 64.0f;
    const float tiles_per_row = 8.0f;
    const float texture_size = 512.0f;
    const float3 raw = saturate(pow(max(prepared, 0.0f), 1.0f / 2.2f));
    const float blue_index = raw.b * (lut_size - 1.0f);
    const float lower_index = floor(blue_index);
    const float upper_index = min(lut_size - 1.0f, lower_index + 1.0f);
    const float2 lower_tile = float2(
        fmod(lower_index, tiles_per_row),
        floor(lower_index / tiles_per_row)
    );
    const float2 upper_tile = float2(
        fmod(upper_index, tiles_per_row),
        floor(upper_index / tiles_per_row)
    );
    const float2 tile_size = 1.0f / tiles_per_row;
    const float2 texel = 0.5f / texture_size;
    const float2 sample_uv =
        texel + raw.rg * ((lut_size - 1.0f) / texture_size);
    const float3 lower = lut_texture.Sample(
        lut_sampler,
        lower_tile * tile_size + sample_uv
    ).rgb;
    const float3 upper = lut_texture.Sample(
        lut_sampler,
        upper_tile * tile_size + sample_uv
    ).rgb;
    return pow(
        max(lerp(lower, upper, frac(blue_index)), 0.0f),
        2.2f
    );
}

// The grade, with the scene's heat in alpha for the output pass. With highlight saturation (RFC 0017 phase 2) a pixel
// past the knee is blended here, where the table can grade the scene's own hue-kept colour too: Y_s u (production_hdr's
// btbh_hdr_highlight_blend) written as the value whose output encoding is its, which can pass 1 (RGBA16F); the output
// pass applies the gain and fits it under P. Reinhard's LUT input is the scene itself: the output pass blends then.
float4 lut_hdr(float3 scene_value)
{
    const float heat = btbh_hdr_heat(scene_value, exposure);
    const float3 graded = grade_lut(scene_value);
    const float weight = tonemap_mode != BTBH_TONEMAP_REINHARD
        ? btbh_hdr_saturation_weight(heat, hdr_tone, hdr_misc.y)
        : 0.0f;
    if (!(weight > 0.0f))
    {
        return float4(graded, heat);
    }
    const float3 chroma = grade_lut_prepared(btbh_hdr_scene_chroma(scene_value, saturation));
    const float3 sdr_light = pow(btbh_hdr_linear_to_srgb(saturate(graded)), BTBH_HDR_DISPLAY_GAMMA);
    const float3 blended = btbh_hdr_highlight_blend(sdr_light, chroma, weight);
    return float4(btbh_hdr_srgb_to_linear(pow(blended, 1.0f / BTBH_HDR_DISPLAY_GAMMA)), heat);
}
#endif

float4 main(FragmentInput input) : SV_Target0
{
#if BTBH_HDR_OUTPUT
    return lut_hdr(scene_sample(input.texture_coordinate));
#else
    return float4(post_lut(input.texture_coordinate), 1.0f);
#endif
}
