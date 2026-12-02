// DIAGNOSTIC Round 9 (BTBH_GPU_DIAG_TAAU, branch diag/phone-upscale-round9; not a release shader): the temporal
// upscale's history into the frame's own format with alpha 1 (the history's alpha is its weight), drawn with
// production_post.vert through a bilinear sampler: at the same size it copies (sharpen=none at the output size; at the
// render size for size=render, which the window's present then scales as LINEAR does), and at twice the size it is the
// LINEAR upscale RCAS sharpens after (size=render with sharpen=rcas).
Texture2D<float4> source_texture : register(t0, space2);
SamplerState source_sampler : register(s0, space2);

struct FragmentInput
{
    float4 position : SV_Position;
    float2 texture_coordinate : TEXCOORD0;
};

float4 main(FragmentInput input) : SV_Target0
{
    return float4(source_texture.SampleLevel(source_sampler, input.texture_coordinate, 0.0f).rgb, 1.0f);
}
