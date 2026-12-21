// The HRC trial's reference (BTBH_GPU_HRC_REFERENCE; a measuring tool, never a frame's path): the finish's quadrants
// without cascades. Every output cell sends its own rays through the whole field, evenly over the quadrant's right
// angle, and averages them: what the cascades' shared pieces stand in for. A ray is a chain of pieces as long as the
// finest level's (two output cells along the quadrant's axis), each marched as the trace marches one (so small
// sources aren't stepped over, and the height starts anew at each, as in the cascades); the first piece's length
// varies from ray to ray, so the pieces' ends fall everywhere. How far a piece climbs over an occluder depends on its
// length, which the cascades vary by level: compare with occluders too high to climb.
#define BTBH_HRC_REFERENCE 1
#include "production_hrc_finish.comp.hlsl"

static const uint reference_rays = 512u;

[numthreads(8, 8, 1)]
void main(uint3 dispatch_id : SV_DispatchThreadID)
{
    if (any(dispatch_id.xy >= output_atlas_resolution))
    {
        return;
    }
    const uint rotation = dispatch_id.y / display_size;
    const uint2 output_cell = uint2(dispatch_id.x, dispatch_id.y % display_size);
    const float2 start = float2(output_cell) + 0.5f;
    float3 sum = 0.0f;
    for (uint ray = 0u; ray < reference_rays; ++ray)
    {
        const float turn = (float(ray) + 0.5f) / float(reference_rays) - 0.5f;
        const float angle = (float(rotation) + turn) * (pi * 0.5f);
        const float2 direction = float2(cos(angle), sin(angle));
        const float piece = 2.0f / cos(turn * (pi * 0.5f));
        float3 radiance = 0.0f;
        float transmittance = 1.0f;
        float2 from = start;
        float2 to = start + direction * piece * frac((float(ray) + 0.5f) * 0.61803399f);
        for (uint index = 0u; index < display_size && transmittance > 0.0f; ++index)
        {
            const float4 value = trace_display_segment(from, to);
            radiance += transmittance * value.rgb;
            transmittance *= value.a;
            from = to;
            to += direction * piece;
        }
        sum += radiance;
    }
    // trace_display_segment weighs a ray by an eighth of a turn; the quadrant is a quarter.
    const float2 field_value = occlusion_texture.SampleLevel(
        occlusion_sampler,
        start / float(linear_scale) / float2(field_dimensions),
        0.0f
    );
    quadrant_output[dispatch_id.xy] = float4(
        sum * (2.0f / float(reference_rays)),
        field_value.x <= origin_cell.z * 0.55f ? 1.0f : 0.0f
    );
}
