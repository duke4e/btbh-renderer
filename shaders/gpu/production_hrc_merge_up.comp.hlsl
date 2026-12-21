Texture2D<float4> previous_acceleration_texture : register(t0, space0);
SamplerState previous_acceleration_sampler : register(s0, space0);
RWTexture2D<float4> acceleration_output : register(u0, space1);

cbuffer HRCMergeUpUniforms : register(b0, space2)
{
    uint2 output_atlas_resolution;
    uint2 previous_atlas_resolution;
    uint grid_width;
    uint grid_height;
    uint direction_count;
    uint previous_direction_count;
    uint segment_height;
    // production_hrc_fresh_fans.hlsli
    uint fresh_fans;
    // The HRC trial (BTBH_GPU_HRC_TENT): the weight of each of the two bent paths at an even slope; 0: the straight
    // path alone.
    float tent_weight;
    uint padding;
};

#include "production_hrc_fresh_fans.hlsli"

float4 over_fluence(float4 near_value, float4 far_value)
{
    return float4(
        near_value.rgb + near_value.a * far_value.rgb,
        near_value.a * far_value.a
    );
}

float4 load_previous(int2 cell, uint direction, uint segment)
{
    const int segment_begin = int(segment * segment_height);
    const int segment_end = segment_begin + int(segment_height);
    if (cell.x < 0 || cell.x >= int(grid_width * 2u) ||
        cell.y < segment_begin || cell.y >= segment_end ||
        direction > previous_direction_count)
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    const int2 atlas_cell = int2(
        cell.x * int(previous_direction_count + 1u) + int(direction),
        cell.y
    );
    return previous_acceleration_texture.SampleLevel(
        previous_acceleration_sampler,
        (float2(atlas_cell) + 0.5f) / float2(previous_atlas_resolution),
        0.0f
    );
}

[numthreads(8, 8, 1)]
void main(uint3 group_texel : SV_DispatchThreadID)
{
    const uint2 dispatch_id = hrc_fresh_texel(group_texel.xy, fresh_fans, segment_height);
    if (any(dispatch_id.xy >= output_atlas_resolution))
    {
        return;
    }
    const uint stride = direction_count + 1u;
    const uint2 cell = uint2(dispatch_id.x / stride, dispatch_id.y);
    const uint direction = dispatch_id.x % stride;
    if (cell.x >= grid_width || cell.y >= grid_height)
    {
        acceleration_output[dispatch_id.xy] = float4(0.0f, 0.0f, 0.0f, 1.0f);
        return;
    }
    const uint segment = cell.y / segment_height;
    const int2 previous_cell = int2(int(cell.x * 2u), int(cell.y));
    const int ray_offset = int(direction) - int(direction_count / 2u);
    float4 value;
    if ((direction & 1u) == 0u)
    {
        const uint previous_direction = direction / 2u;
        const int2 midpoint = previous_cell + int2(1, ray_offset / 2);
        value = over_fluence(
            load_previous(previous_cell, previous_direction, segment),
            load_previous(midpoint, previous_direction, segment)
        );
        // An odd slope averages two paths whose midpoints lie half a row either side of the line, a spread of 1/4
        // row^2; an even one takes the straight path alone, so an error stays on the slopes with short binary digits
        // (1/2, 1/4, 1/8) and draws spokes there. Two more paths, bent by a whole row each way, weighted w each, give
        // even slopes a spread of 2 w row^2: 1/4 with w = 1/8. The fan's two edge slopes have no steeper half to bend
        // through and stay straight.
        if (tent_weight > 0.0f && direction > 0u && direction < direction_count)
        {
            const float4 lower = over_fluence(
                load_previous(previous_cell, previous_direction - 1u, segment),
                load_previous(midpoint - int2(0, 1), previous_direction + 1u, segment)
            );
            const float4 upper = over_fluence(
                load_previous(previous_cell, previous_direction + 1u, segment),
                load_previous(midpoint + int2(0, 1), previous_direction - 1u, segment)
            );
            value = value * (1.0f - 2.0f * tent_weight) + (lower + upper) * tent_weight;
        }
    }
    else
    {
        const uint lower_direction = direction / 2u;
        const uint upper_direction = lower_direction + 1u;
        const int lower_offset = (int)floor(float(ray_offset) * 0.5f);
        const int upper_offset = (int)ceil(float(ray_offset) * 0.5f);
        const float4 lower = over_fluence(
            load_previous(previous_cell, lower_direction, segment),
            load_previous(
                previous_cell + int2(1, lower_offset),
                upper_direction,
                segment
            )
        );
        const float4 upper = over_fluence(
            load_previous(previous_cell, upper_direction, segment),
            load_previous(
                previous_cell + int2(1, upper_offset),
                lower_direction,
                segment
            )
        );
        value = (lower + upper) * 0.5f;
    }
    acceleration_output[dispatch_id.xy] = value;
}
