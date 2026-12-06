// RFC 0028 (since 0.31.0, BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE): the dithered height fade's cut, shared by the depth
// prepass's production_prepass_fade.frag and the scene shader's _fade files (production_model.frag.hlsl with
// BTBH_HEIGHT_FADE). Its C copy is src/gpu/btbh_gpu_height_fade.h. It needs production_surface.hlsli first
// (btbh_surface_coverage_visible: SHATTER's 4 x 4 ordered pattern, called as it is).
#ifndef BTBH_HEIGHT_FADE_HLSLI
#define BTBH_HEIGHT_FADE_HLSLI

// Whether a float is a NaN, tested on its bits (a NaN's exponent is all ones and its mantissa isn't 0): Metal compiles
// with fast math, which assumes no NaN and may fold an isnan away.
bool btbh_height_fade_nan(float value)
{
    return (asuint(value) & 0x7fffffffu) > 0x7f800000u;
}

// RFC 0028 phase 2 (since 0.35.0): the temporal pattern's noise at a pixel (SV_Position), in [0, 1): interleaved
// gradient noise (Jimenez 2014) at the whole pixel, turned by the frame's rotation (phase - 16) / 65536, which the host
// steps by the golden ratio each frame of the pattern (btbh_gpu_height_fade_temporal_phase). Any 16 frames in a row
// cut each pixel within 2 times of 16 s; the region averages s. In the C copy's float order.
float btbh_height_fade_noise(float2 pixel, uint phase)
{
    const float2 whole = floor(pixel);
    const float noise = frac(52.9829189f * frac(whole.x * 0.06711056f + whole.y * 0.00583715f));
    return frac(noise + (float)(phase - 16u) * (1.0f / 65536.0f));
}

// Whether the fade cuts a fragment. y: its world y (after the height lift, before the curvature: the scene vertex
// shaders' world_position); custom: the instance's custom floats (y the height H, z the amount F); band_least: the
// batch's band B and least opacity A (surface_parameters1.zw); pixel: the render target's pixel (SV_Position); phase: 0
// (the stable pattern), or 16 and up on a frame of the temporal pattern (since 0.35.0: btbh_height_fade_noise; 1..15,
// the 4 x 4 moved by (phase & 3, phase >> 2), were 0.31.0's look test and are no longer sent). s = F (1 - A) r, r
// rising from 0 at H to 1 at H + B (B 0: 1 at or above H), F clamped to 0..1; a pixel is cut where s exceeds its place
// in the pattern (taken in reverse: 1 - s as SHATTER's coverage), so a share s of the pixels, to the nearest 1/16, is
// cut (an exact half step keeps its pixel); in the temporal pattern where the same coverage 1 - s falls short of 1 -
// the pixel's noise (s above the noise: s 0 cuts nothing, s 1 every pixel). Below H, r and s are 0 and nothing is cut;
// a NaN H or F cuts nothing; a NaN s fails both compares alike, so both patterns cut it (in the C copy a NaN y with B
// above 0 gives one; here whether a NaN y reaches s is the backend's clamp, which may give 0 and cut nothing). The
// coverage is the stable pattern's, computed where it was before 0.35.0 (one use of s, the noise's branch after it), so
// the stable path's operations are 0.34.0's.
bool btbh_height_fade_cut(float2 pixel, float y, float4 custom, float2 band_least, uint phase)
{
    if (btbh_height_fade_nan(custom.y) || btbh_height_fade_nan(custom.z))
    {
        return false;
    }
    const float r = band_least.x > 0.0f
        ? saturate((y - custom.y) / band_least.x)
        : (y >= custom.y ? 1.0f : 0.0f);
    const float s = saturate(custom.z) * (1.0f - band_least.y) * r;
    const float coverage = 1.0f - s;
    if (phase >= 16u)
    {
        return !(coverage >= 1.0f - btbh_height_fade_noise(pixel, phase));
    }
    return !btbh_surface_coverage_visible(coverage, pixel + float2((float)(phase & 3u), (float)(phase >> 2u)));
}

#endif
