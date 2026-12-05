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

// Whether the fade cuts a fragment. y: its world y (after the height lift, before the curvature: the scene vertex
// shaders' world_position); custom: the instance's custom floats (y the height H, z the amount F); band_least: the
// batch's band B and least opacity A (surface_parameters1.zw); pixel: the render target's pixel (SV_Position); phase:
// 0, or the frame's place among the pattern's 16 under BTBH_GPU_SCENE_HEIGHT_FADE=temporal. s = F (1 - A) r, r rising
// from 0 at H to 1 at H + B (B 0: 1 at or above H), F clamped to 0..1; a pixel is cut where s exceeds its place in the
// pattern (taken in reverse: 1 - s as SHATTER's coverage), so a share s of the pixels, to the nearest 1/16, is cut (an
// exact half step keeps its pixel). Below H, r and s are 0 and nothing is cut; a NaN H or F cuts nothing.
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
    return !btbh_surface_coverage_visible(1.0f - s, pixel + float2((float)(phase & 3u), (float)(phase >> 2u)));
}

#endif
