// RFC 0028 (since 0.31.0, BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE): the depth prepass's fragment shader for a faded
// batch, in place of production_shadow_fast.frag (which writes nothing): it discards the fragments the height fade cuts
// (production_height_fade.hlsli), so that the prepass leaves their depth to what lies behind them, and the opaque pass,
// which draws the batch at EQUAL without depth writes with the scene files as they are, shades only the fragments it
// kept. It reads the scene vertex shaders' world position and custom floats at their locations (as
// production_rc_material_source.frag does) and one block, pushed at a prepass run's start; no texture.
#include "production_surface.hlsli"
#include "production_height_fade.hlsli"

cbuffer HeightFade : register(b0, space3)
{
    // x the band B, y the least opacity A (the batch's surface_parameters1.z and .w), z the phase (0, or 16 and up on a
    // frame of the temporal pattern: btbh_height_fade_cut), w 0
    float4 height_fade_controls;
};

// The locations are production_model.vert's outputs' (and its _detail_table, _lift and _detail_table_lift siblings').
// The custom floats are taken flat (the same at every vertex), as the _fade files and the FX card take them: the
// height and the amount reach the cut as set, an infinity as it is where interpolation makes it a NaN, a finite value
// without a ULP's wobble, so this file and the _fade files cut the same pixels.
struct FragmentInput
{
    float4 pixel_position : SV_Position;
    [[vk::location(2)]] float3 world_position : TEXCOORD2;
    [[vk::location(5)]] nointerpolation float4 instance_custom : TEXCOORD5;
};

void main(FragmentInput input)
{
    if (btbh_height_fade_cut(
            input.pixel_position.xy,
            input.world_position.y,
            input.instance_custom,
            height_fade_controls.xy,
            (uint)height_fade_controls.z))
    {
        discard;
    }
}
