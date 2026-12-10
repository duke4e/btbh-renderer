static const uint BTBH_TONEMAP_REINHARD = 0u;
static const uint BTBH_TONEMAP_PBR_NEUTRAL = 1u;
static const uint BTBH_TONEMAP_ACES = 2u;

float3 btbh_reinhard_tone_map(float3 color, float white_point)
{
    const float white_squared = white_point * white_point;
    const float3 white_squared_color = white_squared * color;
    return
        (white_squared_color + color * color) /
        (white_squared_color + white_squared);
}

// Khronos PBR Neutral reference algorithm. Input and output are linear
// Rec.709; output is guaranteed to remain in [0, 1].
float3 btbh_pbr_neutral_tone_map(float3 input_color)
{
    const float start_compression = 0.8f - 0.04f;
    const float desaturation = 0.15f;
    float3 color = max(input_color, 0.0f);

    const float minimum_channel = min(color.r, min(color.g, color.b));
    const float offset = minimum_channel < 0.08f
        ? minimum_channel - 6.25f * minimum_channel * minimum_channel
        : 0.04f;
    color -= offset;

    const float peak = max(color.r, max(color.g, color.b));
    if (peak < start_compression)
    {
        return color;
    }

    const float shoulder = 1.0f - start_compression;
    const float new_peak = 1.0f -
        shoulder * shoulder /
        (peak + shoulder - start_compression);
    color *= new_peak / peak;

    const float desaturation_amount = 1.0f - 1.0f /
        (desaturation * (peak - new_peak) + 1.0f);
    return lerp(color, new_peak.xxx, desaturation_amount);
}

// Narkowicz's fitted ACES curve, matching the compact ACES presentation
// mode used by the legacy R3D backend.
float3 btbh_aces_tone_map(float3 color)
{
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;
    return saturate((color * (a * color + b)) /
        (color * (c * color + d) + e));
}

float3 btbh_apply_color_adjustment(
    float3 color,
    float contrast,
    float saturation
)
{
    // Contrast scales around linear mid grey (0.18) in log space: black stays black and the darks spread
    // instead of clipping (the old 0.5 pivot on linear values crushed a dark night at 1.22 to black).
    color = 0.18f * pow(max(color, 0.0f) / 0.18f, contrast);
    const float luminance = dot(
        color,
        float3(0.2126f, 0.7152f, 0.0722f)
    );
    return saturate(lerp(luminance.xxx, color, saturation));
}

float3 btbh_tone_map(
    float3 color,
    uint tonemap_mode,
    float white_point,
    float exposure,
    float contrast,
    float saturation
)
{
    color = max(color * exposure, 0.0f);
    float3 mapped;
    if (tonemap_mode == BTBH_TONEMAP_PBR_NEUTRAL)
    {
        mapped = btbh_pbr_neutral_tone_map(color);
    }
    else if (tonemap_mode == BTBH_TONEMAP_ACES)
    {
        mapped = btbh_aces_tone_map(color);
    }
    else
    {
        mapped = btbh_reinhard_tone_map(color, white_point);
    }
    return btbh_apply_color_adjustment(mapped, contrast, saturation);
}

float3 btbh_prepare_lut_input(
    float3 color,
    uint tonemap_mode,
    float white_point,
    float exposure,
    float contrast,
    float saturation
)
{
    return tonemap_mode != BTBH_TONEMAP_REINHARD
        ? btbh_tone_map(
            color,
            tonemap_mode,
            white_point,
            exposure,
            contrast,
            saturation
        )
        : color;
}

float3 btbh_tone_map_for_output(
    float3 color,
    uint tonemap_mode,
    float white_point,
    uint lut_enabled,
    float exposure,
    float contrast,
    float saturation
)
{
    if (tonemap_mode != BTBH_TONEMAP_REINHARD && lut_enabled != 0u)
    {
        return saturate(color);
    }
    return btbh_tone_map(
        color,
        tonemap_mode,
        white_point,
        exposure,
        contrast,
        saturation
    );
}

// RFC 0036 (since 0.44.0): the cel look's grading, from the post block's cel_grade (x vibrance, y keep saturation, z
// the compression's start (0: PBR Neutral's 0.76), w the posterize levels; all 0 without BTBH_GPU_SCENE_CEL_GRADE, when
// each _graded function draws as the one it extends). src/gpu/btbh_gpu_cel.h has the same arithmetic for the tests.

// btbh_pbr_neutral_tone_map with the look's compression start and its desaturation kept by keep_saturation (1: none).
float3 btbh_pbr_neutral_tone_map_cel(float3 input_color, float keep_saturation, float start)
{
    const float start_compression = start > 0.0f ? start : 0.8f - 0.04f;
    const float desaturation = 0.15f * (1.0f - keep_saturation);
    float3 color = max(input_color, 0.0f);

    const float minimum_channel = min(color.r, min(color.g, color.b));
    const float offset = minimum_channel < 0.08f
        ? minimum_channel - 6.25f * minimum_channel * minimum_channel
        : 0.04f;
    color -= offset;

    const float peak = max(color.r, max(color.g, color.b));
    if (peak < start_compression)
    {
        return color;
    }

    const float shoulder = 1.0f - start_compression;
    const float new_peak = 1.0f -
        shoulder * shoulder /
        (peak + shoulder - start_compression);
    color *= new_peak / peak;

    const float desaturation_amount = 1.0f - 1.0f /
        (desaturation * (peak - new_peak) + 1.0f);
    return lerp(color, new_peak.xxx, desaturation_amount);
}

// Vibrance after the saturation: lerp(luma, c, 1 + vibrance (1 - s)), s the colour's (max - min) / max, so dull colours
// move most and grey stays grey.
float3 btbh_cel_vibrance(float3 color, float vibrance)
{
    const float largest = max(color.r, max(color.g, color.b));
    const float smallest = min(color.r, min(color.g, color.b));
    const float colorfulness = largest > 1.0e-6f ? (largest - smallest) / largest : 0.0f;
    const float luminance = dot(color, float3(0.2126f, 0.7152f, 0.0722f));
    return saturate(lerp(luminance.xxx, color, 1.0f + vibrance * (1.0f - colorfulness)));
}

// The display colour's value (its largest channel) at the nearest of `levels` levels 1/n .. 1, the darkest floored at
// 1/n (only 0 reads 0; btbh_gpu_cel.h's btbh_cel_level), the hue kept; a value from 1 up (an HDR file's blended
// highlight) stays as it is. The output passes call it before the dither (or the HDR lift).
float3 btbh_cel_posterize(float3 color, float levels)
{
    const float value = max(color.r, max(color.g, color.b));
    if (!(value > 0.0f) || value >= 1.0f)
    {
        return color;
    }
    const float stepped = max(floor(value * levels + 0.5f), 1.0f) / levels;
    return color * (stepped / value);
}

float3 btbh_tone_map_graded(
    float3 color,
    uint tonemap_mode,
    float white_point,
    float exposure,
    float contrast,
    float saturation,
    float4 grade
)
{
    color = max(color * exposure, 0.0f);
    float3 mapped;
    if (tonemap_mode == BTBH_TONEMAP_PBR_NEUTRAL)
    {
        [branch] if (grade.y != 0.0f || grade.z != 0.0f)
        {
            mapped = btbh_pbr_neutral_tone_map_cel(color, grade.y, grade.z);
        }
        else
        {
            mapped = btbh_pbr_neutral_tone_map(color);
        }
    }
    else if (tonemap_mode == BTBH_TONEMAP_ACES)
    {
        mapped = btbh_aces_tone_map(color);
    }
    else
    {
        mapped = btbh_reinhard_tone_map(color, white_point);
    }
    float3 adjusted = btbh_apply_color_adjustment(mapped, contrast, saturation);
    [branch] if (grade.x != 0.0f)
    {
        adjusted = btbh_cel_vibrance(adjusted, grade.x);
    }
    return adjusted;
}

float3 btbh_prepare_lut_input_graded(
    float3 color,
    uint tonemap_mode,
    float white_point,
    float exposure,
    float contrast,
    float saturation,
    float4 grade
)
{
    return tonemap_mode != BTBH_TONEMAP_REINHARD
        ? btbh_tone_map_graded(
            color,
            tonemap_mode,
            white_point,
            exposure,
            contrast,
            saturation,
            grade
        )
        : color;
}

float3 btbh_tone_map_for_output_graded(
    float3 color,
    uint tonemap_mode,
    float white_point,
    uint lut_enabled,
    float exposure,
    float contrast,
    float saturation,
    float4 grade
)
{
    if (tonemap_mode != BTBH_TONEMAP_REINHARD && lut_enabled != 0u)
    {
        return saturate(color);
    }
    return btbh_tone_map_graded(
        color,
        tonemap_mode,
        white_point,
        exposure,
        contrast,
        saturation,
        grade
    );
}
