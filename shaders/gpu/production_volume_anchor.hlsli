// Lit volumes (RFC 0019 phase 2, since 0.29.0): the heightfield anchor. An ALONG_VIEW field with
// VOLUME_FIELD_ANCHOR_LIFT is read where the eye's ray first meets the plane y = anchor_height lifted by the window's
// volume anchor (btbh_gpu_window_scene_set_volume_anchor), as a BTBHGPUSceneHeightLift lifts a vertex, instead of where
// it meets the plane. Included by the anchor variants of the froxel pass (production_volume_froxel_anchor.comp,
// production_volume_froxel_global_cap_anchor.comp) and of the analytic pass (production_volume_analytic_anchor.frag),
// their sources with BTBH_VOLUME_ANCHOR 1. btbh_gpu_volumes.h's btbh_volume_anchor_t and btbh_volume_anchor_field_point
// are the reference.
//
// The includer declares, before including this (and after production_volume.hlsli): volume_anchor_texture
// (Texture2D<float4>, the heightfield: r its height) and volume_anchor_sampler (bilinear, clamped), and in one of its
// cbuffers btbh_gpu_volumes.h's BTBHVolumeAnchorUniforms as float4 volume_anchor_uv (the lift's world_to_uv) and
// float4 volume_anchor_lift (its height scale, its height offset, the lowest and highest lift its heightfield gives).

#ifndef PRODUCTION_VOLUME_ANCHOR_HLSLI
#define PRODUCTION_VOLUME_ANCHOR_HLSLI

#define VOLUME_FIELD_ANCHOR_LIFT 32u
#define VOLUME_ANCHOR_STEPS 16u
#define VOLUME_ANCHOR_REFINE 4u
// The span's widening by anchor_height's size (btbh_gpu_volumes.h's BTBH_VOLUME_ANCHOR_MARGIN_SHARE; the lift's own
// margin is in volume_anchor_lift.zw), so that a large anchor_height over a flat heightfield keeps a span in float.
#define VOLUME_ANCHOR_MARGIN_SHARE 0.0001f

// How far the ray c + t d lies above the anchored surface y = anchor + scale * h + offset at t.
float volume_anchor_above(float anchor, float3 c, float3 d, float t)
{
    const float2 xz = c.xz + d.xz * t;
    const float2 uv = xz * volume_anchor_uv.xy + volume_anchor_uv.zw;
    const float h = volume_anchor_texture.SampleLevel(volume_anchor_sampler, uv, 0.0f).r;
    return c.y + d.y * t - (anchor + volume_anchor_lift.x * h + volume_anchor_lift.y);
}

// Where the ray c + t (p - c) first meets the surface: its t (0 or more), or -1 where it doesn't (it runs level; it
// starts under the surface; it leaves the lift's heights without meeting it). The search spans the part of the ray
// within the lift's heights: VOLUME_ANCHOR_STEPS even steps find the first under the surface, VOLUME_ANCHOR_REFINE
// Illinois false-position steps refine the crossing in that step, and the last bracket's line gives t.
float volume_anchor_t(float anchor, float3 c, float3 p)
{
    const float3 d = p - c;
    if (abs(d.y) < 0.000001f)
    {
        return -1.0f;
    }
    const float slack = VOLUME_ANCHOR_MARGIN_SHARE * abs(anchor);
    const float t_low = (anchor + volume_anchor_lift.z - slack - c.y) / d.y;
    const float t_high = (anchor + volume_anchor_lift.w + slack - c.y) / d.y;
    const float t0 = max(min(t_low, t_high), 0.0f);
    const float t1 = max(t_low, t_high);
    if (!(t1 > t0))
    {
        return -1.0f;
    }
    float ta = t0;
    float fa = volume_anchor_above(anchor, c, d, t0);
    if (!(fa > 0.0f))
    {
        return fa == 0.0f ? t0 : -1.0f;
    }
    float tb = t1;
    float fb = 0.0f;
    bool found = false;
    [loop]
    for (uint step = 1u; step <= VOLUME_ANCHOR_STEPS; ++step)
    {
        const float t = t0 + (t1 - t0) * ((float)step / (float)VOLUME_ANCHOR_STEPS);
        const float f = volume_anchor_above(anchor, c, d, t);
        if (f <= 0.0f)
        {
            tb = t;
            fb = f;
            found = true;
            break;
        }
        ta = t;
        fa = f;
    }
    if (!found)
    {
        return -1.0f;
    }
    int side = 0;
    [loop]
    for (uint refine = 0u; refine < VOLUME_ANCHOR_REFINE; ++refine)
    {
        const float t = ta + (tb - ta) * fa / (fa - fb);
        const float f = volume_anchor_above(anchor, c, d, t);
        if (f > 0.0f)
        {
            ta = t;
            fa = f;
            if (side == 1)
            {
                fb *= 0.5f;
            }
            side = 1;
        }
        else
        {
            tb = t;
            fb = f;
            if (side == -1)
            {
                fa *= 0.5f;
            }
            side = -1;
        }
    }
    return ta + (tb - ta) * fa / (fa - fb);
}

// The last search's anchor height and t, so that the second field with the same anchor_height takes the first's (one
// search a froxel or a pixel for CHIMERA's two fields).
struct VolumeAnchorMemo
{
    float anchor;
    float t;
    bool valid;
};

VolumeAnchorMemo volume_anchor_memo()
{
    VolumeAnchorMemo memo;
    memo.anchor = 0.0f;
    memo.t = -1.0f;
    memo.valid = false;
    return memo;
}

// Where a field's texture is read for p, the camera at c: an anchored field (ALONG_VIEW and ANCHOR_LIFT) where the ray
// meets the anchor's surface, or (no meeting) at p's own x and z; any other as volume_field_point reads it.
float2 volume_anchor_field_point(VolumeField field, float3 c, float3 p, inout VolumeAnchorMemo memo)
{
    const uint both = VOLUME_FIELD_ALONG_VIEW | VOLUME_FIELD_ANCHOR_LIFT;
    if ((field.info.y & both) != both)
    {
        return volume_field_point(field, c, p);
    }
    if (!memo.valid || memo.anchor != field.misc.y)
    {
        memo.anchor = field.misc.y;
        memo.t = volume_anchor_t(field.misc.y, c, p);
        memo.valid = true;
    }
    return memo.t >= 0.0f ? c.xz + (p.xz - c.xz) * memo.t : p.xz;
}

#endif
