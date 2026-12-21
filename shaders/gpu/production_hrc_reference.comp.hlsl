// The HRC trial's reference (BTBH_GPU_HRC_REFERENCE; a measuring tool, never a frame's path): the finish's quadrants
// without cascades. Every output cell sends its own rays through the whole field, one march each from the cell's
// centre (its height, the field's occluders, tops and sources as the finish's), evenly over the quadrant's right
// angle, and averages them: what the cascades' shared pieces stand in for.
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
        // Past the field's edge from anywhere in it.
        sum += trace_display_segment(start, start + direction * float(display_size) * 2.0f).rgb;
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
