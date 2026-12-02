// DIAGNOSTIC Round 9b (BTBH_GPU_DIAG_TAAU's output=direct with size=render and sharpen=rcas, with
// BTBH_GPU_DIAG_UPSCALE=taau_depth; branch diag/phone-upscale-round9; not a release shader): AMD FidelityFX Super
// Resolution 1.0's Robust Contrast Adaptive Sharpening (RCAS), the maths of production_upscale_fsr_rcas.frag (a port of
// FsrRcasF from ffx_fsr1.h, MIT licence, Copyright (c) 2021 Advanced Micro Devices, Inc.), reading the render-size
// history through a bilinear sampler at each output texel's centre (clamped to the output's edge, as RCAS's loads are)
// instead of loading the LINEAR upscale an output pass wrote: the upscale is folded in, and the output pass goes. Each
// tap is clamped as the frame's format holds it (SDR: [0, 1]; HDR: [0, the peak]).
Texture2D<float4> source_texture : register(t0, space2);
SamplerState source_sampler : register(s0, space2);

cbuffer UpscaleUniforms : register(b0, space3)
{
    // 1 / width, 1 / height, width, height of the output (RCAS's block, as the scene fills it).
    float4 source_metrics;
#if BTBH_HDR_OUTPUT
    // HDR output (RFC 0017): x the tail's peak (P^(1/2.2)), yzw unused.
    float4 hdr_peak;
#endif
};

#if BTBH_HDR_OUTPUT
#define RCAS_PEAK hdr_peak.x
#define RCAS_PEAK4 (4.0f * hdr_peak.x)
#define RCAS_CLAMP(value) clamp(value, 0.0f, hdr_peak.x)
#else
#define RCAS_PEAK 1.0f
#define RCAS_PEAK4 4.0f
#define RCAS_CLAMP(value) saturate(value)
#endif

struct FragmentInput
{
    float4 position : SV_Position;
    float2 texture_coordinate : TEXCOORD0;
};

// Sharpness in stops below the maximum (0 is the strongest); 0.2 is AMD's default.
static const float RCAS_SHARPNESS = 0.2f;
static const float RCAS_LIMIT = 0.25f - 1.0f / 16.0f;

// The LINEAR upscale at an output texel: the history sampled bilinearly at its centre.
float3 load_source(int2 texel)
{
    const int2 limit = int2(source_metrics.zw) - 1;
    const float2 uv = (float2(clamp(texel, int2(0, 0), limit)) + 0.5f) * source_metrics.xy;
    return RCAS_CLAMP(source_texture.SampleLevel(source_sampler, uv, 0.0f).rgb);
}

float4 main(FragmentInput input) : SV_Target0
{
    const int2 texel = int2(input.position.xy);
    //    b
    //  d e f
    //    h
    const float3 b = load_source(texel + int2(0, -1));
    const float3 d = load_source(texel + int2(-1, 0));
    const float3 e = load_source(texel);
    const float3 f = load_source(texel + int2(1, 0));
    const float3 h = load_source(texel + int2(0, 1));

    const float3 minimum = min(min(b, d), min(f, h));
    const float3 maximum = max(max(b, d), max(f, h));
    // How far the lobe may go before the result leaves [0, RCAS_PEAK] in any channel.
    const float3 hit_minimum = min(minimum, e) / max(4.0f * maximum, 1e-5f);
    const float3 hit_maximum = (RCAS_PEAK - max(maximum, e)) / min(4.0f * minimum - RCAS_PEAK4, -1e-5f);
    const float3 lobe_rgb = max(-hit_minimum, hit_maximum);
    const float lobe = max(-RCAS_LIMIT, min(max(lobe_rgb.r, max(lobe_rgb.g, lobe_rgb.b)), 0.0f))
        * exp2(-RCAS_SHARPNESS);
    const float3 color = (lobe * (b + d + f + h) + e) / (4.0f * lobe + 1.0f);
    return float4(RCAS_CLAMP(color), 1.0f);
}
