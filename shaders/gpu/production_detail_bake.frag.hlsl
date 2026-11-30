// DIAGNOSTIC (branch diag/lean-round7, RFC 0022's Round 7, not for release): bakes the procedural surface detail of
// production_model.frag.hlsl's apply_surface_detail into the lean tier's RGBA8 2D array (512 x 512, a full mip chain),
// which production_model_lean_spot_r7.frag samples in its place (BTBH_LEAN_R7_BAKED). The renderer draws it once per
// window runtime, the first time a frame or a prewarm makes a pipeline with that file
// (BTBH_GPU_DIAG_MODEL_FS=lean_spot_r7 or lean_spot_r7_aniso): a full-screen triangle (production_post.vert) into each
// layer at each level.
//
// It evaluates the full shader's own functions: btbh_detail_hash, btbh_paving_slab and btbh_glass_pane
// (production_surface.hlsli, production_surface_detail.hlsli), and btbh_detail_noise and btbh_detail_fbm with their
// lattice wrapped so that a layer tiles. Each layer covers a whole number of its pattern's periods (a tile of 8 units:
// cells or panes; 16 of the stains' lattice cells); the hash shades of its slabs and panes repeat with it.
//
// Each level is drawn at its own footprint (its texel, in the pattern's units, as apply_surface_detail's footprint at
// that distance: the joints and frames widen and fade, the octaves fade), averaged over 4 x 4 points of the texel (1 at
// level 0), so a trilinear sample at a pixel's footprint is the full shader's pattern there, averaged over the pixel.
// apply_surface_detail's tints are quadratic in detail_parameters.x (a draw's own); the layers hold their coefficients,
// whose filtered values give the filtered tint exactly.
//
// Layers (bake_controls.x), each channel in [0, 1] (production_model.frag.hlsl's btbh_r7_* decode them):
//   0 cells and panes (TILE 8 of each, 64 texels a unit): r the grain, btbh_detail_fbm at the footprint + 0.5 (ground,
//     grass and the facade's planes); g the glass frames' lerp(0.6, 1, inside), (L - 0.5) * 2; b L times the pane's
//     shade, + 0.5; a 1.
//   1 paving (TILE 8 cells): its tint's coefficients, tint = c0 + x c1 + x^2 c2 + stain x (c0 + x c3), with C the
//     joints' dirt (1 - 0.26 joint), A twice the relief (fbm 0.35 - joint), B the slab's shade 2.4 shade:
//     c0 = C, c1 = C (A + B), c2 = C A B, c3 = C B; r (c0 - 0.7) / 0.3, g (c1 + 2.75) / 4.5, b (c2 + 2.25) / 4.5,
//     a (c3 + 1.25) / 2.5.
//   2 broad (TILE 16 lattice cells of the stains, 0.083 a cell plus 5.17): r the stain's noise; g the grass's drift,
//     saturate(noise 1.4 - 0.2), its lattice at 0.0415 a cell (the shader's 0.041, rounded to 8 across the tile) plus
//     11.3.
#include "production_surface.hlsli"

cbuffer BakeControls : register(b0, space3)
{
    // x the layer (0, 1, 2), y the level's size in texels, z points a side averaged per texel (1 or 4), w 0
    float4 bake_controls;
    // (btbh_glass_pane reads z: 1, the bake's pane a unit; x, y, w 0)
    float4 detail_parameters;
};

#include "production_surface_detail.hlsli"

// The units (cells or panes) a layer's tile covers, and its texels.
static const float btbh_bake_tile = 8.0f;
static const float btbh_bake_broad_tile = 16.0f;

// btbh_detail_noise with its lattice wrapped every `period` cells (whole numbers) from `first`, the cell the tile
// starts in: the same arithmetic, its corners' cells the full shader's from `first` to `first + period - 1` (the last
// one's far corners come round to `first`).
float btbh_bake_noise(float2 value, float2 period, float2 first)
{
    const float2 cell = floor(value);
    const float2 fraction = value - cell;
    const float2 curve = fraction * fraction * (3.0f - 2.0f * fraction);
    // (A half added before the division: an approximate divide never puts a whole multiple a period short.)
    const float2 offset = cell - first;
    const float2 low = first + offset - period * floor((offset + 0.5f) / period);
    const float2 next = float2(
        low.x + 1.0f >= first.x + period.x ? first.x : low.x + 1.0f,
        low.y + 1.0f >= first.y + period.y ? first.y : low.y + 1.0f
    );
    const float a = btbh_detail_hash(low);
    const float b = btbh_detail_hash(float2(next.x, low.y));
    const float c = btbh_detail_hash(float2(low.x, next.y));
    const float d = btbh_detail_hash(next);
    return lerp(lerp(a, b, curve.x), lerp(c, d, curve.x), curve.y);
}

// btbh_detail_fbm over a tile `tile` lattice cells (of its first octave) wide from 0: each octave's scale (1, 2.03,
// 4.1209) rounded to a whole number of its cells across the tile, its lattice wrapped there from the cell its offset
// (17.31 an octave) starts the tile in.
float btbh_bake_fbm(float2 value, float footprint, float tile)
{
    float result = 0.0f;
    float amplitude = 0.5f;
    float full_scale = 1.0f;
    [unroll]
    for (int octave = 0; octave < 3; ++octave)
    {
        const float count = round(tile * full_scale);
        const float scale = count / tile;
        const float fade = saturate((0.6f - footprint * scale) * 2.5f);
        const float first = floor(octave * 17.31f);
        result += (btbh_bake_noise(value * scale + octave * 17.31f, float2(count, count), float2(first, first)) - 0.5f)
            * amplitude * fade;
        amplitude *= 0.5f;
        full_scale *= 2.03f;
    }
    return result;
}

// Layer 0 at `t` (units of the tile) and footprint `f`: the grain, the glass frames and the glass shade.
float4 btbh_bake_cells_and_panes(float2 t, float f)
{
    const float grain = btbh_bake_fbm(t, f, btbh_bake_tile);
    // btbh_glass_pane on a wall facing +z (its heading snaps to across = (-1, 0)) at x = -t.x: pane = t, a pane a unit.
    float2 cell;
    float inside;
    btbh_glass_pane(float3(-t.x, t.y, 0.0f), float3(0.0f, 0.0f, 1.0f), f, cell, inside);
    const float frames = lerp(0.6f, 1.0f, inside);
    // (apply_surface_detail's shade; the tile holds whole panes, so no cell needs wrapping.)
    const float shade = btbh_detail_hash(cell + float2(17.0f, 5.0f)) - 0.5f;
    return float4(grain + 0.5f, (frames - 0.5f) * 2.0f, frames * shade + 0.5f, 1.0f);
}

// Layer 1 at `t` (cells) and footprint `f`: the paving's coefficients (apply_surface_detail's pattern 4).
float4 btbh_bake_paving(float2 t, float f)
{
    // A slab of an odd row crosses the tile's right edge (the rows are a half slab apart): its part there is taken a
    // tile to the left, so that its shade is its left part's (column 0).
    const bool odd = fmod(floor(t.y), 2.0f) != 0.0f;
    const float2 value = float2(odd && t.x >= btbh_bake_tile - 1.0f ? t.x - btbh_bake_tile : t.x, t.y);
    float slab_shade = 0.0f;
    const float slab = btbh_paving_slab(value, f, slab_shade);
    const float visible = saturate((0.34f - f) * 5.0f);
    slab_shade *= visible;
    const float joint = (1.0f - slab) * visible;
    const float height = btbh_bake_fbm(t * 2.5f, f * 2.5f, btbh_bake_tile * 2.5f) * 0.35f - joint;
    const float c = 1.0f - 0.26f * joint;
    const float a = 2.0f * height;
    const float b = 2.4f * slab_shade;
    return float4(
        (c - 0.7f) / 0.3f,
        (c * (a + b) + 2.75f) / 4.5f,
        (c * a * b + 2.25f) / 4.5f,
        (c * b + 1.25f) / 2.5f
    );
}

// Layer 2 at `s` (stain lattice cells, 0.083 a cell plus 5.17): the stain's noise and the grass's drift.
float4 btbh_bake_broad(float2 s)
{
    const float stain = btbh_bake_noise(s, float2(btbh_bake_broad_tile, btbh_bake_broad_tile), float2(0.0f, 0.0f));
    // (The drift's lattice from 0.5 s + 8.715: the tile starts in its cell 8.)
    const float drift_period = btbh_bake_broad_tile * 0.5f;
    const float drift = saturate(btbh_bake_noise(s * 0.5f + (11.3f - 0.5f * 5.17f), float2(drift_period,
        drift_period), float2(8.0f, 8.0f)) * 1.4f - 0.2f);
    return float4(stain, drift, 0.0f, 1.0f);
}

float4 main(float4 pixel_position : SV_Position) : SV_Target0
{
    const uint layer = (uint)(bake_controls.x + 0.5f);
    const float size = bake_controls.y;
    const uint points = (uint)(bake_controls.z + 0.5f);
    const float units = layer == 2u ? btbh_bake_broad_tile : btbh_bake_tile;
    // The level's texel in the tile's units: apply_surface_detail's footprint where a pixel is a texel.
    const float footprint = units / size;
    float4 sum = float4(0.0f, 0.0f, 0.0f, 0.0f);
    [loop]
    for (uint row = 0u; row < points; ++row)
    {
        [loop]
        for (uint column = 0u; column < points; ++column)
        {
            const float2 offset = (float2((float)column, (float)row) + 0.5f) / (float)points - 0.5f;
            const float2 t = (pixel_position.xy + offset) * footprint;
            [branch]
            if (layer == 0u)
            {
                sum += btbh_bake_cells_and_panes(t, footprint);
            }
            else if (layer == 1u)
            {
                sum += btbh_bake_paving(t, footprint);
            }
            else
            {
                sum += btbh_bake_broad(t);
            }
        }
    }
    return sum / (float)(points * points);
}
