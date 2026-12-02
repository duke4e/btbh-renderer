// DIAGNOSTIC Round 9 (BTBH_GPU_DIAG_TAAU's moving=velocity, with BTBH_GPU_DIAG_UPSCALE=taau_depth; branch
// diag/phone-upscale-round9; not a release shader): the moving pass's fragment shader. After the opaque pass the renderer
// draws the frame's moving draws again (the skinned ones with this frame's and the previous frame's bone palette, the
// transient instances with their motions) with their own vertex shaders, temporal_controls.w set, into one render-size
// target, depth-tested EQUAL against the scene's depth without writing it. This writes the screen motion in FSR 3's
// convention (UV units, previous minus current, jitter removed: production_temporal.hlsli) into an RG16F target cleared
// to 64, which the resolve reads as "not written". With BTBH_TAAU_MOVING_MASK (production_taau_r9_moving_mask.frag) it
// writes 1 into an R8 target cleared to 0 where the draw's own motion (its motion less the camera's, from the depth) is
// past MovingUniforms.metrics.z output pixels a frame.
#include "production_temporal.hlsli"

#ifndef BTBH_TAAU_MOVING_MASK
#define BTBH_TAAU_MOVING_MASK 0
#endif

#if BTBH_TAAU_MOVING_MASK
cbuffer MovingUniforms : register(b0, space3)
{
    // The previous frame's view-projection times the inverse of this frame's, both without the jitter (the resolve's).
    float4x4 reprojection;
    // x, y: the output's width and height (output pixels per UV unit); z: the threshold in output pixels; w unused.
    float4 metrics;
};
#endif

// The scene vertex shaders' outputs, member for member as production_model.frag.hlsl declares them: their locations
// follow this order.
struct FragmentInput
{
    float4 pixel_position : SV_Position;
    float4 color : TEXCOORD0;
    float2 texture_coordinate : TEXCOORD1;
    float3 world_position : TEXCOORD2;
    float3 world_normal : TEXCOORD3;
    float3 world_tangent : TEXCOORD4;
    float4 instance_custom : TEXCOORD5;
    float3 world_bitangent : TEXCOORD6;
    float4 surface_data : TEXCOORD7;
    nointerpolation float animated_model : TEXCOORD8;
    float4 motion_clip_xy : TEXCOORD9;
    float2 motion_clip_w : TEXCOORD10;
};

float4 main(FragmentInput input) : SV_Target0
{
    const float2 velocity = btbh_temporal_velocity(input.motion_clip_xy, input.motion_clip_w);
#if BTBH_TAAU_MOVING_MASK
    if (input.motion_clip_w.x <= 0.000001f)
    {
        return float4(0.0f, 0.0f, 0.0f, 0.0f);
    }
    // The camera's part: this point at its depth through the frame's reprojection, as the resolve finds it.
    const float2 current = input.motion_clip_xy.xy / input.motion_clip_w.x;
    const float4 previous = mul(reprojection, float4(current, input.pixel_position.z, 1.0f));
    const float2 camera = previous.w > 0.000001f
        ? (previous.xy / previous.w - current) * float2(0.5f, -0.5f)
        : velocity;
    const float own = length((velocity - camera) * metrics.xy);
    return float4(own > metrics.z ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
#else
    return float4(velocity, 0.0f, 0.0f);
#endif
}
