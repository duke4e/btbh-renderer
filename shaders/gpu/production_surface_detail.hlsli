// The procedural surface detail's slab and pane functions (since diag/lean-round7, moved verbatim from
// production_model.frag.hlsl, which includes this where they stood): the paving's slab profile, the lamp lens's gain,
// the instance's light factor, the glass's reflectance and diffuse share, and a glass wall's pane. Its includer
// declares detail_parameters first (btbh_glass_pane reads its z), and production_surface.hlsli's btbh_detail_hash.
// DIAGNOSTIC (RFC 0022's Round 7): production_detail_bake.frag.hlsl bakes these same functions into the lean tier's
// surface detail array.

// Paving slab profile at `value` (in cells: a slab is two cells long and one wide, every other row
// shifted by half a slab): 1 on a slab's top, 0 in its joints, with a short bevel between. `shade`
// returns the slab's own shade in -0.5..0.5. Joints and bevels widen with the pixel footprint (cells
// per pixel), so they never get thinner than a pixel.
float btbh_paving_slab(float2 value, float footprint, out float shade)
{
    const float row = floor(value.y);
    const float along = value.x * 0.5f + (fmod(row, 2.0f) != 0.0f ? 0.5f : 0.0f);
    const float column = floor(along);
    shade = btbh_detail_hash(float2(column, row) + float2(3.0f, 7.0f)) - 0.5f;
    const float2 local = float2(frac(along) * 2.0f, frac(value.y));
    const float2 to_joint = min(local, float2(2.0f, 1.0f) - local);
    const float edge = min(to_joint.x, to_joint.y);
    const float joint = 0.04f + footprint * 0.5f;
    return smoothstep(joint, joint + 0.1f + footprint, edge);
}

// A lamp's lens (detail pattern 6: car head and tail lights, beacons) shines its own colour this many times over
// at night, as the windows' light (surface_wetness.y) rises: bright enough to bloom.
static const float btbh_lamp_lens_gain = 8.0f;

// BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR (since 0.11.0): the instance's light (btbh_instance_light_factor), set
// by shade_fragment before anything reads it; 1 for a batch without the flag. It scales the material's emission (as
// its energy), the glass's share of lit panes and the lamp lens's glow. Each is a product with it in place of the
// value it scales, so at 1 every result is the value's own, bit for bit.
static float btbh_light_factor = 1.0f;

// Glass (detail pattern 5) reflects like coated glass, and its own colour shows half as strongly: what lies
// behind a window is darker than the wall around it.
static const float btbh_glass_reflectance = 0.12f;
static const float btbh_glass_diffuse = 0.5f;

// A glass wall's pane: a world-space grid of detail_parameters.z panes per render unit, across the wall and up
// it (a storey and a bay each). Returns false on level glass (roofs, skylights), which has no panes. `inside` is
// 1 within a pane and 0 on its frame; frames widen with the pixel footprint (panes per pixel), then fade into
// the glass, so far growth stages do not shimmer.
bool btbh_glass_pane(
    float3 world_position,
    float3 face_normal,
    float footprint,
    out float2 cell,
    out float inside
)
{
    cell = float2(0.0f, 0.0f);
    inside = 1.0f;
    if (length(face_normal.xz) < 0.5f)
    {
        return false;
    }
    // The wall's heading snaps to one of 16: the face normal from the position derivatives wobbles by a fraction
    // of a degree from pixel to pixel, which a few hundred render units from the origin moved the pane edges by
    // whole panes (ragged lit windows). A heading up to 11 degrees off stretches the panes by 2 % at most.
    const float heading = round(atan2(face_normal.z, face_normal.x) * (8.0f / 3.14159265f))
        * (3.14159265f / 8.0f);
    const float2 across = float2(-sin(heading), cos(heading));
    const float2 pane = float2(
        dot(world_position.xz, across),
        world_position.y
    ) * detail_parameters.z;
    cell = floor(pane);
    const float2 local = frac(pane);
    const float edge = min(min(local.x, 1.0f - local.x), min(local.y, 1.0f - local.y));
    const float frame = 0.03f + footprint * 0.5f;
    inside = lerp(
        1.0f,
        smoothstep(frame, frame + 0.04f + footprint, edge),
        saturate((0.3f - footprint) * 5.0f)
    );
    return true;
}
