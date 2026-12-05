// RFC 0018 phase 2 (distortion sources on the height lift, since 0.32.0): the source pass for the sources with
// BTBH_GPU_SCENE_DISTORTION_LIFT whose ground isn't level, on the window's distortion lift
// (btbh_gpu_window_scene_set_distortion_lift). production_distortion.vert's twin (that file is unchanged): the same
// block and records (src/gpu/btbh_gpu_distortion.h, btbh_distortion_pack_lifted), but each source is a grid of
// DISTORTION_LIFT_GRID x DISTORTION_LIFT_GRID cells over its bounds (six vertices a cell, from SV_VertexID) instead of
// one quad, and each vertex rises by the lift at its own world x and z, as a lifted batch's vertex does
// (production_height_lift.hlsli: height_scale * h(u, v) + height_offset, h read bilinearly with clamped edges). So the
// shape lies on the heightfield's surface plus its own height. The plane's coordinates stay the vertex's, so the
// fragment stage (production_distortion.frag, unchanged) works out the profile in the shape's plane and the outward
// direction from their derivatives on screen, which now follow the surface.
#define DISTORTION_LIFT_GRID 16u

// RGBA16F: the height (x), its slopes (unused here), 1. Bilinear, clamped at the edges: the heightfield's own sampler.
Texture2D<float4> distortion_lift_field : register(t0, space0);
SamplerState distortion_lift_sampler : register(s0, space0);

cbuffer DistortionUniforms : register(b0, space1)
{
    float4x4 view_projection;
    // xyz: the view's half as a plane in clip space (a point is drawn where x * a + y * b + w * c >= 0); all zero: the
    // whole frame. w: 0.
    float4 view_clip_plane;
    // [0]: the lift's world_to_uv (u scale, v scale, u offset, v offset); [1]: x its height scale (0 given as 1), y its
    // height offset, zw 0; [2]: 0. (production_distortion.vert's distortion_reserved.)
    float4 distortion_lift[3];
    // Four float4 a source: origin and radius; axis_u and span; axis_v and strength; chroma, haze scale, haze drift and
    // kind.
    float4 sources[240];
};

struct VertexOutput
{
    float4 position : SV_Position;
    float2 local : TEXCOORD0;
    nointerpolation float4 shape : TEXCOORD1;
    nointerpolation float4 extra : TEXCOORD2;
    float clip_distance : SV_ClipDistance0;
};

VertexOutput main(uint vertex_id : SV_VertexID, uint instance_id : SV_InstanceID)
{
    const float4 a = sources[instance_id * 4u + 0u];
    const float4 b = sources[instance_id * 4u + 1u];
    const float4 c = sources[instance_id * 4u + 2u];
    const float4 d = sources[instance_id * 4u + 3u];
    const uint kind = (uint)(d.w + 0.5f);
    const uint form = kind % 3u;
    float2 low;
    float2 high;
    if (form == 0u)
    {
        const float extent = a.w + 0.5f * b.w;
        low = float2(-extent, -extent);
        high = float2(extent, extent);
    }
    else if (form == 1u)
    {
        low = float2(-a.w, -a.w);
        high = float2(a.w, a.w);
    }
    else
    {
        low = float2(-a.w, -a.w);
        high = float2(b.w + a.w, a.w);
    }
    const float2 corners[6] = {
        float2(0.0f, 0.0f),
        float2(1.0f, 0.0f),
        float2(0.0f, 1.0f),
        float2(0.0f, 1.0f),
        float2(1.0f, 0.0f),
        float2(1.0f, 1.0f)
    };
    // The cell, then its corner. (Whole numbers over a power of two: a vertex two cells share is the same float in
    // both, so the grid has no cracks and no edge is drawn twice.)
    const uint cell = vertex_id / 6u;
    const float2 lattice = float2((float)(cell % DISTORTION_LIFT_GRID), (float)(cell / DISTORTION_LIFT_GRID));
    const float2 t = (lattice + corners[vertex_id - cell * 6u]) * (1.0f / (float)DISTORTION_LIFT_GRID);
    const float2 local = lerp(low, high, t);
    float3 world = a.xyz + b.xyz * local.x + c.xyz * local.y;
    const float2 uv = world.xz * distortion_lift[0].xy + distortion_lift[0].zw;
    const float h = distortion_lift_field.SampleLevel(distortion_lift_sampler, uv, 0.0f).x;
    world.y += h * distortion_lift[1].x + distortion_lift[1].y;
    VertexOutput output;
    output.position = mul(view_projection, float4(world, 1.0f));
    output.local = local;
    output.shape = float4(a.w, b.w, c.w, d.w);
    output.extra = float4(d.x, d.y, d.z, 0.0f);
    output.clip_distance = any(view_clip_plane.xyz != 0.0f)
        ? dot(view_clip_plane.xyz, output.position.xyw)
        : 1.0f;
    return output;
}
