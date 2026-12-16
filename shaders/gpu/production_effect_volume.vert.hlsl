// Effect volumes (RFC 0038, since 0.47.0; BTBH_GPU_SCENE_SURFACE_EFFECT_VOLUME): the proxy box's vertex shader, with the
// production_effect_volume_*.frag files.
//
// The batch's mesh spans -0.5..0.5 on each axis (a unit cube); its instance's matrix places it in the world. The box maps
// to the effect's stage (sfx_stage_lo..hi, the effect's own units) linearly per axis, so a host that scales the box
// with the stage's proportions draws the effect undistorted. The world's bend (world_curvature) moves the box as a rigid
// body by its centre's bend, so that the ray the fragment shader casts through the bent frame meets the same stage.
//
// The vertex inputs and the instance buffers are production_model.vert's (the model pipeline's vertex input state and
// its two storage buffers: the motion buffer is declared, not read).

#include "production_temporal.hlsli"
#include "production_effect_volume_stage.hlsli"

struct InstanceData
{
    float4x4 model;
    float4 color;
    float4 custom;
};

StructuredBuffer<InstanceData> instances : register(t0, space0);
StructuredBuffer<float4> instance_motion : register(t1, space0);

cbuffer SceneUniforms : register(b0, space1)
{
    float4x4 view_projection;
    float4 camera_right;
    float4 camera_up;
    float4 camera_position;
    float4 material_color;
    float4 uv_transform;
    float4 ambient_color_energy;
    float4 directional_direction_energy;
    float4 directional_color;
    float4 secondary_directional_direction_energy;
    float4 secondary_directional_color;
    uint bone_offset;
    uint billboard_mode;
    uint unlit_enabled;
    uint surface_variant;
    float4 surface_controls;
    float4 surface_parameters0;
    float4 surface_parameters1;
    float4 world_curvature;
    float4 previous_world_curvature;
};

struct VertexInput
{
    float3 position : TEXCOORD0;
};

struct VertexOutput
{
    float4 position : SV_Position;
    // The world (bent frame) to the stage: stage = (dot(row_x, world), dot(row_y, world), dot(row_z, world)) + w.
    nointerpolation float4 row_x : TEXCOORD0;
    nointerpolation float4 row_y : TEXCOORD1;
    nointerpolation float4 row_z : TEXCOORD2;
    // The instance's colour times the material's: rgb the tint (linear, may exceed 1), a the opacity.
    nointerpolation float4 tint : TEXCOORD3;
    // x the effect's clock (custom x, seconds), y the quality (surface_parameters0.y; 0 as 1), z the light floor
    // (surface_parameters0.z, 0..1).
    nointerpolation float4 params : TEXCOORD4;
    // The sun's direction in the stage (toward it, unit) and its light; the ambient light (both / pi).
    nointerpolation float4 sun_stage : TEXCOORD5;
    nointerpolation float4 sun_colour : TEXCOORD6;
    nointerpolation float4 ambient : TEXCOORD7;
    float clip_distance : SV_ClipDistance0;
};

// The inverse of an affine matrix's linear part (columns c0, c1, c2): rows of the inverse.
float3x3 btbh_effect_volume_inverse(float3 c0, float3 c1, float3 c2)
{
    const float3 r0 = cross(c1, c2);
    const float3 r1 = cross(c2, c0);
    const float3 r2 = cross(c0, c1);
    const float determinant = dot(c0, r0);
    const float inverse_determinant = abs(determinant) > 1e-20f ? 1.0f / determinant : 0.0f;
    return float3x3(r0 * inverse_determinant, r1 * inverse_determinant, r2 * inverse_determinant);
}

VertexOutput main(VertexInput input, uint instance_id : SV_InstanceID)
{
    VertexOutput output;
    const InstanceData instance = instances[instance_id];
    const float3 c0 = mul(instance.model, float4(1.0f, 0.0f, 0.0f, 0.0f)).xyz;
    const float3 c1 = mul(instance.model, float4(0.0f, 1.0f, 0.0f, 0.0f)).xyz;
    const float3 c2 = mul(instance.model, float4(0.0f, 0.0f, 1.0f, 0.0f)).xyz;
    const float3 origin = mul(instance.model, float4(0.0f, 0.0f, 0.0f, 1.0f)).xyz;
    // The box moves with its centre's bend, as a rigid body.
    const float3 bent_origin = btbh_world_bend(origin, world_curvature);
    const float3 world = bent_origin + c0 * input.position.x + c1 * input.position.y + c2 * input.position.z;
    output.position = mul(view_projection, float4(world, 1.0f));
    output.clip_distance = any(surface_controls.yzw != 0.0f)
        ? dot(surface_controls.yzw, output.position.xyw)
        : 1.0f;

    // The world to the box (-0.5..0.5) to the stage: stage = centre + size * inverse(M) (world - bent origin).
    const float3x3 inverse_linear = btbh_effect_volume_inverse(c0, c1, c2);
    const float3 size = btbh_effect_volume_stage_hi(surface_parameters0.x) - btbh_effect_volume_stage_lo(surface_parameters0.x);
    const float3 centre = 0.5f * (btbh_effect_volume_stage_hi(surface_parameters0.x) + btbh_effect_volume_stage_lo(surface_parameters0.x));
    const float3 rx = inverse_linear[0] * size.x;
    const float3 ry = inverse_linear[1] * size.y;
    const float3 rz = inverse_linear[2] * size.z;
    output.row_x = float4(rx, centre.x - dot(rx, bent_origin));
    output.row_y = float4(ry, centre.y - dot(ry, bent_origin));
    output.row_z = float4(rz, centre.z - dot(rz, bent_origin));

    output.tint = instance.color * material_color;
    output.params = float4(instance.custom.x, surface_parameters0.y > 0.0f ? surface_parameters0.y : 1.0f,
        surface_parameters0.z, 0.0f);
    const float3 to_sun = -directional_direction_energy.xyz;
    const float3 sun_in_stage = float3(dot(rx, to_sun), dot(ry, to_sun), dot(rz, to_sun));
    const float sun_length = length(sun_in_stage);
    output.sun_stage = float4(sun_length > 1e-12f ? sun_in_stage / sun_length : float3(0.0f, 1.0f, 0.0f), 0.0f);
    static const float inverse_pi = 0.31830988618f;
    output.sun_colour = float4(directional_color.rgb * directional_direction_energy.w * inverse_pi, 0.0f);
    // (The lit shader's ambient: albedo times rgb times w, no 1 / pi; its sun: albedo / pi times the colour, energy and
    // the facing.)
    output.ambient = float4(ambient_color_energy.rgb * ambient_color_energy.w, 0.0f);
    return output;
}
