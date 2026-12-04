// RFC 0024 phase 0, the occlusion probe (DIAGNOSTIC ONLY, branch diag/occlusion-probe; btbh_gpu_occlusion_probe.c).
// The scene's depth reduced to one texel per texel_pixels x texel_pixels block of render pixels: R the farthest depth
// of the block, G the nearest (standard depth: 0 near, 1 far, the cleared background 1). Drawn with production_post.vert
// into an RG32F target of ceil(render size / texel_pixels), right after the opaque pass. The depth is read through
// GatherRed, two by two pixels a gather (never Load: on Metal a texture that is only loaded is reflected as a storage
// texture), with a clamped point sampler, so a block cut by the frame's edge repeats its own edge pixels.
Texture2D<float> depth_texture : register(t0, space2);
SamplerState depth_sampler : register(s0, space2);

cbuffer OcclusionDepthUniforms : register(b0, space3)
{
    // xy: 1 / the depth's size in pixels; z: texel_pixels (4, 8 or 16); w: unused
    float4 source;
};

struct FragmentInput
{
    float4 position : SV_Position;
    float2 texture_coordinate : TEXCOORD0;
};

float2 main(FragmentInput input) : SV_Target0
{
    const float2 origin = floor(input.position.xy) * source.z;
    const int gathers = (int)(source.z * 0.5f + 0.25f);
    float farthest = 0.0f;
    float nearest = 1.0f;
    for (int y = 0; y < gathers; ++y)
    {
        for (int x = 0; x < gathers; ++x)
        {
            // The corner the four pixels (2x, 2y) to (2x + 1, 2y + 1) of the block share: the gather returns them.
            const float2 corner = origin + float2((float)(x * 2 + 1), (float)(y * 2 + 1));
            const float4 depths = depth_texture.GatherRed(depth_sampler, corner * source.xy);
            farthest = max(farthest, max(max(depths.x, depths.y), max(depths.z, depths.w)));
            nearest = min(nearest, min(min(depths.x, depths.y), min(depths.z, depths.w)));
        }
    }
    return float2(farthest, nearest);
}
