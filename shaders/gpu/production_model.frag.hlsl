#ifndef BTBH_UNLIT_SHADOW_LIGHT
// How much light unlit surfaces that receive shadows (unlit_enabled 2) keep in shadow.
#define BTBH_UNLIT_SHADOW_LIGHT 0.45f
#endif
#ifndef BTBH_DIRECTIONAL_SHADOWS
#define BTBH_DIRECTIONAL_SHADOWS 1
#endif

#ifndef BTBH_OMNI_SHADOWS
#define BTBH_OMNI_SHADOWS 1
#endif

#ifndef BTBH_RC_MATERIAL_OUTPUT
#define BTBH_RC_MATERIAL_OUTPUT 0
#endif

// RFC 0020 (since 0.18.0): the cover laid by facing and still ice, in the production_model_cover*.frag variants only
// (BTBH_COVER 1): a batch without them draws with these shaders as they were, to the byte.
#ifndef BTBH_COVER
#define BTBH_COVER 0
#endif

// RFC 0022 (since 0.24.0, BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS): the lean scene shader tier, compile-time cuts of
// this shader in production_model_lean*.frag (BTBH_LEAN 1), for Be The Bullet Hell v2's phones: the material,
// emission, the unlit modes, the alpha cut-off, the dig mask, the sun (its shadow through the comparison taps, whatever
// the filter) and the fill, the RIM, SHATTER, DISSOLVE and SOFT_PARTICLE surfaces and ICE as a flat lift; nothing else
// (each cut is a `#if BTBH_LEAN` where it sits). Their own resource list, renumbered from 0 (below). The cuts are those
// diag/adreno-main-pass's round 5 measured on an Adreno 650 (lean_candidate, lean_unshadowed, lean_color_only),
// without its keep-alive branch. All 0 (every other file): this shader as it was, to the byte.
// RFC 0022 phase 2 (since 0.25.0, the look v2 picked from diag/lean-round6's step 5 and diag/lean-round7): the full
// shader's L2 SH ambient (all nine coefficients, diffuse), an L1 SH reflection (the first four at the reflection, times
// the specular occlusion; no procedural sky), the surface wetness's darkening and gloss (apply_surface_wetness), and
// the procedural surface detail's albedo from the renderer's baked array (btbh_lean_surface_detail,
// production_detail_bake.frag.hlsl), sampled trilinear, the paving's tile varied block by block. No ripples, lamps,
// bump, lit windows or lens glow.
// BTBH_LEAN_SPOT_ONLY (production_model_lean_spot.frag, option (f)): the sun's lookup compiled out; the spot's own map
// through the comparison taps as the occluder share of the sun, without the reach gather; SV_Target0 alone.
// RFC 0032 (since 0.36.0): BTBH_LEAN_COLOR_ONLY 0 with BTBH_LEAN_SPOT_ONLY (production_model_lean_spot_targets*.frag)
// writes every target, as the other lean files do, for the frames that draw into more than the colour target (HBAO,
// SSAO, the half-resolution SSR, FSR 3); BTBH_LEAN_LAMPS (the production_model_lean*_lamps.frag twins,
// BTBH_GPU_SCENE_POST_LEAN_LAMPS) keeps the street lamps through the BRDF, the point lights on lit and unlit surfaces
// (eased as in the full shader) and the lamp lens glow (pattern 6), unshadowed; no bump, ripples, lit windows or spot
// light. Since 0.39.0 (RFC 0033 phases 2 and 3) the twins' own btbh_lean_lamps and btbh_lean_point_lights draw them
// (evaluate_lamps's and evaluate_point_lights's light, within a level), from the LeanLights table (at most
// BTBH_LEAN_MAX_LAMPS lamps and BTBH_LEAN_MAX_POINT_LIGHTS point lights), before the sun's taps.
#ifndef BTBH_LEAN
#define BTBH_LEAN 0
#endif
#ifndef BTBH_LEAN_SPOT_ONLY
#define BTBH_LEAN_SPOT_ONLY 0
#endif
#ifndef BTBH_LEAN_COLOR_ONLY
#define BTBH_LEAN_COLOR_ONLY BTBH_LEAN_SPOT_ONLY
#endif
#ifndef BTBH_LEAN_LAMPS
#define BTBH_LEAN_LAMPS 0
#endif
#if BTBH_LEAN && ((BTBH_DIRECTIONAL_SHADOWS && BTBH_OMNI_SHADOWS) || BTBH_COVER || BTBH_RC_MATERIAL_OUTPUT)
#error "BTBH_LEAN has no omni shadow, cover or radiance cascades variant (RFC 0022)"
#endif
#if BTBH_LEAN_SPOT_ONLY && !(BTBH_LEAN && BTBH_DIRECTIONAL_SHADOWS)
#error "BTBH_LEAN_SPOT_ONLY is a BTBH_LEAN variant with the shadow block (RFC 0022)"
#endif
#if BTBH_LEAN_COLOR_ONLY && !BTBH_LEAN_SPOT_ONLY
#error "BTBH_LEAN_COLOR_ONLY is a BTBH_LEAN_SPOT_ONLY variant (RFC 0032)"
#endif
#if BTBH_LEAN_LAMPS && !BTBH_LEAN
#error "BTBH_LEAN_LAMPS is a BTBH_LEAN variant (RFC 0032)"
#endif
// RFC 0033 phase 2 (since 0.39.0): where the lamp twins evaluate their lights. 1 (the files): first, so that the light
// loops' inputs aren't held through the sun's (or the spot's) shadow taps: the point lights once, before the unlit and
// lit paths part; then, at the lit path's start, the lamps and the sun's and the fill's BRDF, their sums carried to
// where the full shader adds them. 0: where the full shader evaluates them (after the taps), as 0.38.0 did; for the
// compiler counts only (RFC 0033's Q2). The same light either way, summed in the same order.
#ifndef BTBH_LEAN_LIGHTS_EARLY
#define BTBH_LEAN_LIGHTS_EARLY 1
#endif
// RFC 0028 (since 0.31.0, BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE): the dithered height fade, in the fifteen _fade
// files only (BTBH_HEIGHT_FADE 1), which a faded batch the depth prepass doesn't draw draws with: one more term in the
// one discard (production_height_fade.hlsli), nothing else. 0 (every other file): this shader as it was, to the byte.
#ifndef BTBH_HEIGHT_FADE
#define BTBH_HEIGHT_FADE 0
#endif
// RFC 0035 (since 0.43.0, BTBHGPUSceneGeometryBatch.water_flow): the water flow's two phases, in the six _flow files
// only (BTBH_WATER_FLOW 1: production_model_flow and its _rc, _2d_shadows and _unshadowed siblings), which a batch with
// a water flow draws with outside a lean frame where its frame picks the file without _flow. 0 (every other file):
// this shader as it was, to the byte. No lean, cover or fade twin: the present refuses a flow beside a cover or the
// height fade, and a lean frame ignores it.
#ifndef BTBH_WATER_FLOW
#define BTBH_WATER_FLOW 0
#endif
#if BTBH_WATER_FLOW && (BTBH_LEAN || BTBH_COVER || BTBH_HEIGHT_FADE)
#error "the water flow's twins are the six plain lit files' (RFC 0035): no lean, cover or fade twin"
#endif
// RFC 0036 phase 1 (since 0.44.0, btbh_gpu_window_scene_set_cel_look): the cel look's shading, in the _cel twins of
// the 24 full files (the plain, cascades and cover files and their _fade siblings: BTBH_CEL 1, decision 19), which a
// frame whose look has a shading bit draws with in their place: slot 3 carries its words after the cover's (the twins
// without the cover declare that part unused), and a draw takes the look with unlit_enabled bit 11; with the bit clear
// the lit path below is the one it was. Every other file (BTBH_CEL 0: the full files, the lean files and the _flow
// twins) is 0.43.0's to the byte.
#ifndef BTBH_CEL
#define BTBH_CEL 0
#endif
#if BTBH_CEL && (BTBH_LEAN || BTBH_WATER_FLOW)
#error "the cel look is the full files' (RFC 0036): no lean or _flow file"
#endif
// RFC 0037 (since 0.45.0, BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE beyond the fast unlit shader): the soft fade, in the
// six _soft twins of the plain and cascades files only (BTBH_SOFT_FADE 1), which a REFRACT batch with the bit draws
// with, and a batch of the fast unlit kind with it that the cascades' scene shader draws (KEEP_CASCADES_LOOK under
// KEEP_HBAO, or cascades without KEEP_HBAO), in a frame with the _cel twins too (the transparent and refraction passes
// take no cel look): the fast unlit shader's curve and blends (production_model_unlit.frag.hlsl's), the fade's block in
// slot 3 (the cover's and the _cel twins' slot; these files have neither) and the scene's distance in the world
// detail's albedo slot (neither kind of batch reads a world detail). 0 (every other file): this shader as it was, to
// the byte.
#ifndef BTBH_SOFT_FADE
#define BTBH_SOFT_FADE 0
#endif
#if BTBH_SOFT_FADE && (BTBH_LEAN || BTBH_COVER || BTBH_HEIGHT_FADE || BTBH_WATER_FLOW || BTBH_CEL)
#error "the soft fade's twins are the six plain and cascades files' (RFC 0037): no lean, cover, fade, flow or cel twin"
#endif
// (A surface variant branch the lean tier drops, drawn as SURFACE_NONE: its condition is never true.)
#if BTBH_LEAN
#define BTBH_LEAN_OUT && false
#else
#define BTBH_LEAN_OUT
#endif

// BTBH_GPU_SCENE_MAX_LAMPS
#define BTBH_MAX_LAMPS 40
// RFC 0032: BTBH_GPU_SCENE_LEAN_MAX_LAMPS and BTBH_GPU_SCENE_LEAN_MAX_POINT_LIGHTS, the lamp twins' caps.
#define BTBH_LEAN_MAX_LAMPS 16
#define BTBH_LEAN_MAX_POINT_LIGHTS 16
// RFC 0033 phase 3: the LeanLights table's slots of each kind (BTBHGPUSceneLeanLightUniforms', 1,056 bytes in all),
// fixed whatever the caps: a cap only bounds the loops, so a smaller one (phase 1b's variants) keeps the layout.
#define BTBH_LEAN_LIGHT_SLOTS 16
#if BTBH_LEAN_MAX_LAMPS > BTBH_LEAN_LIGHT_SLOTS || BTBH_LEAN_MAX_POINT_LIGHTS > BTBH_LEAN_LIGHT_SLOTS
#error "the lamp twins' caps are at most the LeanLights table's slots (RFC 0033)"
#endif

#include "production_surface.hlsli"
#include "production_temporal.hlsli"
#include "production_dig_mask.hlsli"
#include "production_world_detail.hlsli"
#include "production_light_factor.hlsli"
// (RFC 0022: the lean tier's flat ice takes btbh_ice_defaults from it.)
#if BTBH_COVER || BTBH_LEAN
#include "production_cover.hlsli"
#endif
#if BTBH_HEIGHT_FADE
#include "production_height_fade.hlsli"
#endif

Texture2D<float4> albedo_texture : register(t0, space2);
SamplerState albedo_sampler : register(s0, space2);
Texture2D<float4> emission_texture : register(t1, space2);
SamplerState emission_sampler : register(s1, space2);
Texture2D<float4> normal_texture : register(t2, space2);
SamplerState normal_sampler : register(s2, space2);
Texture2D<float4> orm_texture : register(t3, space2);
SamplerState orm_sampler : register(s3, space2);
Texture2D<float2> brdf_lut_texture : register(t4, space2);
SamplerState brdf_lut_sampler : register(s4, space2);
#if BTBH_LEAN
// RFC 0022: the lean tier's resources, only those it reads, renumbered from 0 (8 samplers, 7 unshadowed): after the
// first five, production_model_lean.frag's sun map through the comparison sampler (the sun's PCF taps) or
// production_model_lean_spot*.frag's spot map through it (the spot's own taps), then the dig mask, then (since 0.25.0)
// the renderer's baked surface detail (three layers: btbh_lean_surface_detail). (RFC 0032: the _lamps twins and
// production_model_lean_spot_targets*.frag bind the same as the file they twin.)
#if BTBH_DIRECTIONAL_SHADOWS
#if BTBH_LEAN_SPOT_ONLY
Texture2D<float> spot_shadow_compare_texture : register(t5, space2);
SamplerComparisonState spot_shadow_compare_sampler : register(s5, space2);
#else
Texture2D<float> directional_shadow_compare_texture : register(t5, space2);
SamplerComparisonState directional_shadow_compare_sampler : register(s5, space2);
#endif
Texture2D<float> dig_mask_texture : register(t6, space2);
SamplerState dig_mask_sampler : register(s6, space2);
Texture2DArray<float4> lean_detail_texture : register(t7, space2);
SamplerState lean_detail_sampler : register(s7, space2);
#else
Texture2D<float> dig_mask_texture : register(t5, space2);
SamplerState dig_mask_sampler : register(s5, space2);
Texture2DArray<float4> lean_detail_texture : register(t6, space2);
SamplerState lean_detail_sampler : register(s6, space2);
#endif
#else
#if BTBH_DIRECTIONAL_SHADOWS
Texture2D<float> directional_shadow_texture : register(t5, space2);
SamplerState directional_shadow_sampler : register(s5, space2);
Texture2D<float> secondary_directional_shadow_texture
    : register(t6, space2);
SamplerState secondary_directional_shadow_sampler
    : register(s6, space2);
Texture2D<float> spot_shadow_texture : register(t7, space2);
SamplerState spot_shadow_sampler : register(s7, space2);
// The primary directional map again, through a comparison sampler (each tap compares the 2x2 texels round
// it and filters the results), for the soft sun shadow filter and (since 0.23.0) the tent's comparison taps
// (BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, tent_shadow_visibility_pcf).
Texture2D<float> directional_shadow_compare_texture : register(t8, space2);
SamplerComparisonState directional_shadow_compare_sampler : register(s8, space2);
#if BTBH_OMNI_SHADOWS
TextureCube<float> omni_shadow_texture : register(t9, space2);
SamplerState omni_shadow_sampler : register(s9, space2);
#endif
#endif
// RFC 0007: an SDF terrain's dig mask (production_dig_mask.hlsli), after the variant's other textures.
#if BTBH_DIRECTIONAL_SHADOWS && BTBH_OMNI_SHADOWS
Texture2D<float> dig_mask_texture : register(t10, space2);
SamplerState dig_mask_sampler : register(s10, space2);
#elif BTBH_DIRECTIONAL_SHADOWS
Texture2D<float> dig_mask_texture : register(t9, space2);
SamplerState dig_mask_sampler : register(s9, space2);
#else
Texture2D<float> dig_mask_texture : register(t5, space2);
SamplerState dig_mask_sampler : register(s5, space2);
#endif
// RFC 0008: the batch's world detail (production_world_detail.hlsli), after the dig mask: its albedo, normal and ORM
// maps, or fallbacks never sampled (world_detail_mode.x says which are there).
#if BTBH_DIRECTIONAL_SHADOWS && BTBH_OMNI_SHADOWS
Texture2D<float4> world_detail_albedo_texture : register(t11, space2);
SamplerState world_detail_albedo_sampler : register(s11, space2);
Texture2D<float4> world_detail_normal_texture : register(t12, space2);
SamplerState world_detail_normal_sampler : register(s12, space2);
Texture2D<float4> world_detail_orm_texture : register(t13, space2);
SamplerState world_detail_orm_sampler : register(s13, space2);
#elif BTBH_DIRECTIONAL_SHADOWS
Texture2D<float4> world_detail_albedo_texture : register(t10, space2);
SamplerState world_detail_albedo_sampler : register(s10, space2);
Texture2D<float4> world_detail_normal_texture : register(t11, space2);
SamplerState world_detail_normal_sampler : register(s11, space2);
Texture2D<float4> world_detail_orm_texture : register(t12, space2);
SamplerState world_detail_orm_sampler : register(s12, space2);
#else
Texture2D<float4> world_detail_albedo_texture : register(t6, space2);
SamplerState world_detail_albedo_sampler : register(s6, space2);
Texture2D<float4> world_detail_normal_texture : register(t7, space2);
SamplerState world_detail_normal_sampler : register(s7, space2);
Texture2D<float4> world_detail_orm_texture : register(t8, space2);
SamplerState world_detail_orm_sampler : register(s8, space2);
#endif
// RFC 0009: the batch's world-detail table's maps, one 2D array (BTBHGPUSceneWorldDetailTable.map_layers), after
// the world detail's three; a one-layer fallback never sampled when the batch has no table (world_detail_mode.x
// says so). The full variant's 15th of 16 samplers.
#if BTBH_DIRECTIONAL_SHADOWS && BTBH_OMNI_SHADOWS
Texture2DArray<float4> world_detail_maps : register(t14, space2);
SamplerState world_detail_maps_sampler : register(s14, space2);
#elif BTBH_DIRECTIONAL_SHADOWS
Texture2DArray<float4> world_detail_maps : register(t13, space2);
SamplerState world_detail_maps_sampler : register(s13, space2);
#else
Texture2DArray<float4> world_detail_maps : register(t9, space2);
SamplerState world_detail_maps_sampler : register(s9, space2);
#endif
// RFC 0013 phase 2 (0.14.0): the particle transmittance map in sun space (BTBHGPUSceneLighting.particle_shadow 2),
// after the table's maps, in the shadowed variants only: the full variant's 16th and last sampler, _2d_shadows' 15th.
// A fallback, never sampled, when the frame's surfaces don't read it (directional_shadow_controls.w 0).
#if BTBH_DIRECTIONAL_SHADOWS && BTBH_OMNI_SHADOWS
Texture2D<float4> particle_transmittance_texture : register(t15, space2);
SamplerState particle_transmittance_sampler : register(s15, space2);
#elif BTBH_DIRECTIONAL_SHADOWS
Texture2D<float4> particle_transmittance_texture : register(t14, space2);
SamplerState particle_transmittance_sampler : register(s14, space2);
#endif
#if BTBH_DIRECTIONAL_SHADOWS
#include "production_particle_shadow.hlsli"
#endif
#endif

// The batch's second fragment uniform buffer (DigMask until 0.6.0, the same slot): the dig mask's placement, then
// the world detail's; then (RFC 0035, since 0.43.0, the _flow files only) the water flow's phases.
cbuffer BatchExtension : register(b1, space3)
{
    float4 dig_mask_origin;
    float4 dig_mask_scale;
    // 1 / level_tile (u, v), 1 / wall_tile (u, v); (RFC 0035, the _flow files, with 32 in mode x) the flow map's
    // world_to_uv
    float4 world_detail_tiles;
    // the albedo, normal and roughness scales, cos(level angle); (RFC 0035, the _flow files, with 32 in mode x) the
    // flow's texture velocity xy (repeats a second at a unit of flow), its speed z (world units a second) and its
    // strength w
    float4 world_detail_controls;
    // x the maps (1 albedo, 2 normal, 4 ORM, 8 the albedo in the ORM's blue, 16 the table instead, in the _flow files
    // 32 the water flow instead (RFC 0035); 0 none: the path is skipped); y the seed's custom float (0 none, 1..4
    // x..w); zw 0
    uint4 world_detail_mode;
#if BTBH_WATER_FLOW
    // RFC 0035: x and y each phase's age in seconds, z phase 1's weight, w the foam's gain
    float4 water_flow_phases;
#endif
};

#if BTBH_LEAN_LAMPS
// RFC 0033 phase 3 (since 0.39.0): the lamp twins' own light tables (BTBHGPUSceneLeanLightUniforms), their third
// uniform buffer in the world-detail table's place (no lean file reads the table), pushed before a view's first twin
// batch and again after another block takes the slot. The first BTBH_LEAN_MAX_LAMPS lamps and
// BTBH_LEAN_MAX_POINT_LIGHTS point lights of MaterialPBR's tables, in their order, without those that add exactly
// nothing (a lamp of energy or reach 0; an all-finite point light of energy 0 or a radius of 0 or less), each with
// the constants the CPU computes once: btbh_lean_lamps and btbh_lean_point_lights read them. BTBH_LEAN_LIGHT_SLOTS
// of each, whatever the caps.
cbuffer LeanLights : register(b2, space3)
{
    // x the lamps, y the point lights (at most 16 each); zw 0
    uint4 lean_light_counts;
    // x the lamps' core radius squared (at least 0.0001, evaluate_lamps's); yzw 0
    float4 lean_lamp_core;
    // per lamp: its position and its reach squared; its colour times its energy, and 1 / its reach squared
    float4 lean_lamps[BTBH_LEAN_LIGHT_SLOTS * 2];
    // per point light: its position and its radius squared (-1 for a radius of 0 or less); its colour times its
    // energy, and 1 / its radius
    float4 lean_points[BTBH_LEAN_LIGHT_SLOTS * 2];
};
#else
// RFC 0009: the batch's world-detail table (BTBHGPUSceneWorldDetailTable), the third uniform buffer, pushed only for
// a batch that draws one (world_detail_mode.x has 16): per entry, as BatchExtension's for one detail.
cbuffer WorldDetailTable : register(b2, space3)
{
    // 1 / level_tile (u, v), 1 / wall_tile (u, v)
    float4 world_detail_table_tiles[8];
    // the albedo, normal and roughness scales, cos(level angle)
    float4 world_detail_table_controls[8];
    // x the normal's layer, y the ORM's (255: absent); zw 0
    uint4 world_detail_table_layers[8];
    // x the entry count; yzw 0
    uint4 world_detail_table_count;
};
#endif

#if BTBH_COVER || BTBH_CEL
// RFC 0020 (since 0.18.0): the window's two cover layers (btbh_gpu_window_scene_set_cover, src/gpu/btbh_gpu_cover.h's
// btbh_cover_pack), the cover variants' fourth uniform buffer, pushed before the first covered batch of a pass. A batch
// reads only the layer world_detail_mode.z picks, and only when it picks one. RFC 0036 (since 0.44.0): every _cel
// twin's fourth, the cover's part (unused outside the cover twins) then the cel look's words (src/gpu/btbh_gpu_cel.h's
// BTBHGPUCelUniforms, btbh_cel_pack), pushed whole before a pass's first draw with a twin.
cbuffer SurfaceCover : register(b3, space3)
{
#if BTBH_COVER
    // linear rgb, w the roughness (the pattern's when the layer's is 0)
    float4 cover_color_roughness[2];
    // x amount x slope, y 1 / edge, z the noise's reach (all in radians of slope), w noise cells per world unit
    float4 cover_facing[2];
    // x bump (0 with COARSE), y normal influence, zw 0
    float4 cover_relief[2];
    // x the pattern, y btbh_cover_flag_* bits, zw 0
    uint4 cover_pattern[2];
#else
    // (The cover's 128 bytes, which only the cover files read.)
    float4 cel_unused_cover[8];
#endif
#if BTBH_CEL
    // x the look's shading bits (BTBH_GPU_SCENE_CEL_BANDS .. RIM), yzw 0
    uint4 cel_flags;
    // x, y the band thresholds (y = x with two bands), z the edges' half-width, w normal detail
    float4 cel_bands;
    // xyz the bands' shades (two bands: the first and last, the last twice), w the specular threshold
    float4 cel_shades;
    // xyz the shadow tint, w the specular strength
    float4 cel_tint;
    // x the ambient's gradient, y its reflection, z the AO steps (0 none), w the rim's softness
    float4 cel_ambient;
    // xyz the rim's colour times its strength (times the sun's share, RFC 0036's decision 26), w its width
    float4 cel_rim;
    // (Since 0.45.0.) x the hard highlight's knee, specular_roughness^4 (decision 24), yzw 0
    float4 cel_options;
#endif
};
#endif

#if BTBH_SOFT_FADE
// RFC 0037: the batch's soft fade in its view (btbh_gpu_scene.c's BTBHGPUSceneSoftFadeUniforms, the fast unlit shader's
// SoftFade block), the fourth uniform buffer, pushed by each batch that draws a _soft twin.
cbuffer SoftFade : register(b3, space3)
{
    // The view's inverse view-projection as the scene draws it (the distance pass's: FSR 3's jitter in it).
    float4x4 soft_fade_inverse_view_projection;
    // xyz the view's camera (the distance pass's), w 0
    float4 soft_fade_camera;
    // x, y 1 / the render size; z the fade's distance (surface_parameters0.x; a REFRACT batch's surface_parameters1.w);
    // w 1 when the batch fades (the distance drawn, z above 0), else 0 (nothing read: the fragment as without the bit)
    float4 soft_fade_pixel;
    // x how the blend takes the fade: 0 the alpha (ALPHA, ADDITIVE with transparency), 1 the colour and the alpha
    // (PREMULTIPLIED_ALPHA, ADDITIVE without), 2 the colour toward white (MULTIPLIED); yzw 0
    uint4 soft_fade_options;
};

// What the soft fade leaves of the fragment: the fast unlit shader's soft_fade_share (the lit particle's curve),
// saturate((s - d) / x), d its distance from the camera where its pixel's ray meets its depth (the world as drawn, bent
// by the curvature) and s the opaque scene's along the same ray (the distance pass's, bound in the world detail's
// albedo slot through a nearest sampler).
float btbh_soft_fade_share(float4 pixel_position)
{
    if (soft_fade_pixel.w < 0.5f)
    {
        return 1.0f;
    }
    const float2 pixel_uv = pixel_position.xy * soft_fade_pixel.xy;
    const float4 homogeneous = mul(
        soft_fade_inverse_view_projection,
        float4(pixel_uv.x * 2.0f - 1.0f, 1.0f - pixel_uv.y * 2.0f, pixel_position.z, 1.0f)
    );
    const float camera_distance = length(homogeneous.xyz / homogeneous.w - soft_fade_camera.xyz);
    const float scene_distance =
        world_detail_albedo_texture.SampleLevel(world_detail_albedo_sampler, pixel_uv, 0.0f).r;
    return saturate((scene_distance - camera_distance) / soft_fade_pixel.z);
}
#endif

cbuffer MaterialPBR : register(b0, space3)
{
    float4 camera_position;
    float4 ambient_color_energy;
    float4 directional_direction_energy;
    // (w of the two colours, since 0.52.0: the emission limit's knee and limit, for btbh_limit_emission only)
    float4 directional_color;
    float4 secondary_directional_direction_energy;
    float4 secondary_directional_color;
    float4 spot_position_range;
    float4 spot_direction_energy;
    float4 spot_color_falloff;
    float4 spot_cutoffs;
    float4 material_factors;
    float4 emission_color_energy;
    uint unlit_enabled;
    float alpha_cutoff;
    uint surface_variant;
    float surface_time;
    float4 surface_parameters0;
    float4 surface_parameters1;
    float4 irradiance_sh[9];
    float4 ground_bottom_energy;
    float4 ground_horizon_curve;
    float4 sky_top_energy;
    float4 sky_horizon_curve;
    float4 sun_color_energy;
    float4 sun_direction_size;
    // x sun curve, y 1 with image-based lighting, z the reactive mask's scale (transparent pass while
    // the temporal upscaler runs, 0 otherwise), w the texture LOD bias (negative while the temporal
    // upscaler runs, so textures and the surface detail keep the output size's detail; 0 otherwise)
    float4 procedural_controls;
    // x albedo variation, y bump height (render units), z noise cells per render unit,
    // w pattern (0 none, 1 ground, 2 grass, 3 facade, 4 paving, 5 glass: y is the share of panes lit at
    // night instead and z panes per render unit, 6 a lamp's lens, 7 the facade's weather: x, y, z are 0)
    float4 detail_parameters;
    // x surface wetness, 0 dry ... 1 soaked (apply_surface_wetness); y the lit windows' energy (the glass
    // detail's panes, 0 by day); z the rain, 0 dry ... 1 a downpour (btbh_rain_ripples); w the mirror's limit on level
    // ground (btbh_mirror_keep, since 0.50.0; 0 none)
    float4 surface_wetness;
    // Cloud shadows (btbh_cloud_light): xy the cloud layer's drift (render units), z its noise cells per render
    // unit, w the share of the sun a cloud's shadow takes (0 none); cloud_shape x the sky's share under clouds,
    // y their edges' width, z the layer's height (render units), w the level ground's darkening (apply_surface_wetness,
    // since 0.50.0; 0 none)
    float4 cloud_controls;
    float4 cloud_shape;
    // x the street lamps in use (evaluate_lamps), y their core radius (render units), z the height fade's phase, w the
    // puddles' darkening (apply_surface_wetness, since 0.50.0; 0 none)
    float4 lamp_controls;
    // xyz a lamp, w the distance its light ends at
    float4 lamp_position_reach[BTBH_MAX_LAMPS];
    // linear rgb, w the energy
    float4 lamp_color_energy[BTBH_MAX_LAMPS];
    float4 point_light_count;   // x: how many of point_lights are used, y unlit darkness, z unlit glow threshold, w their ceiling (0: none)
    float4 point_lights[64];    // per light: position, radius; colour, energy
#if BTBH_DIRECTIONAL_SHADOWS
    float4x4 directional_shadow_view_projection;
    float4x4 secondary_directional_shadow_view_projection;
    float4x4 spot_shadow_view_projection;
    // x on, y softness, z 1 with the soft filter; w (RFC 0013 phase 2, since 0.14.0) 1 when the surfaces the sun
    // shadows read the particle transmittance map (particle_shadow 2, the map drawn this frame)
    float4 directional_shadow_controls;
    // x on, y softness; z the spot occluder's flags (BTBHGPUSceneLighting.spot_occluder_flags, since 0.10.0: 1 the
    // sun only, 2 an orthographic spot matrix; spot_occluder_mode); w (since 0.25.0) its share of the ambient with the
    // sun only (spot_occluder_ambient_share, 0 to 1)
    float4 secondary_directional_shadow_controls;
    float4 spot_shadow_controls;
    float4 omni_shadow_position_range;
    // (0.23.0) x 1 with BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF: the sun's tent through the comparison taps
    // (primary_directional_visibility, tent_shadow_visibility_pcf); yzw 0. Last, so that every word before it keeps
    // its place.
    float4 shadow_filter_controls;
#endif
};

struct FragmentInput
{
    float4 pixel_position : SV_Position;
    float4 color : TEXCOORD0;
    float2 texture_coordinate : TEXCOORD1;
    float3 world_position : TEXCOORD2;
    float3 world_normal : TEXCOORD3;
    float3 world_tangent : TEXCOORD4;
#if BTBH_HEIGHT_FADE
    // RFC 0028: the instance's custom floats taken flat in the _fade files (the same at every vertex; the vertex
    // shaders pass them as before), as the FX card's are: the height and the amount reach the cut as set, an infinity
    // as it is where interpolation makes it a NaN, a finite value without a ULP's wobble. Custom x and w (the light
    // factor, GLITTER's level, a world detail's seed) are exact here too, where the other files interpolate them: the
    // same result except at a rounding edge, such as a custom x of +infinity (lit here; a NaN, dark, there) or a seed
    // of 2^22 or more (btbh_gpu.h, RFC 0028).
    nointerpolation float4 instance_custom : TEXCOORD5;
#else
    float4 instance_custom : TEXCOORD5;
#endif
    float3 world_bitangent : TEXCOORD6;
    float4 surface_data : TEXCOORD7;
    // 0 static, 1 skinned; RFC 0009: below 0, a world-detail table index (btbh_world_detail_table_unpack).
    nointerpolation float animated_model : TEXCOORD8;
    float4 motion_clip_xy : TEXCOORD9;
    float2 motion_clip_w : TEXCOORD10;
    bool is_front_face : SV_IsFrontFace;
};

struct FragmentOutput
{
    float4 color : SV_Target0;
    float4 ambient : SV_Target1;
    float4 normal : SV_Target2;
    float4 ambient_specular : SV_Target3;
    float4 emission : SV_Target4;
    // Motion vector (UV units) while the temporal upscaler runs; pipelines without a sixth target drop it.
    float4 velocity : SV_Target5;
};

static const float inverse_pi = 0.3183098861837907f;
static const float legacy_default_light_specular = 0.5f;

float3 stable_normalize(float3 value, float3 fallback)
{
    const float length_squared = dot(value, value);
    return length_squared > 0.00000001f
        ? value * rsqrt(length_squared)
        : fallback;
}

// A directional wave's height and slope (gradient) at a position: amplitude, wavenumber, speed.
void add_wave(float2 position, float2 direction, float amplitude, float wavelength, float speed, float time,
              inout float height, inout float2 gradient)
{
    const float k = 6.2831853f / wavelength;
    const float phase = dot(direction, position) * k + time * speed;
    height += amplitude * sin(phase);
    gradient += direction * (amplitude * k * cos(phase));
}

// The chop the sun's glints lie on (surface_variant 9, apply_surface), as its slope. The chop's own three waves cross in
// a regular lattice, and a sharp highlight on them drew it: rows and columns of pale blocks over all the water that
// reflects the sun (until 0.51.2; found by Tyrian3D). Seven waves as steep together, fanned out by the golden angle and
// bent by the swell under them, don't come round again anywhere in a picture.
float2 btbh_glint_chop(float2 position, float swell, float time)
{
    const float2 bent = position + float2(3.0f, -2.1f) * swell;
    float height = 0.0f;
    float2 gradient = float2(0.0f, 0.0f);
    add_wave(bent, float2(0.9394f, 0.3429f), 0.215f, 13.00f, 3.13f, time, height, gradient);
    add_wave(bent, float2(-0.9243f, 0.3817f), 0.189f, 11.43f, 3.33f, time, height, gradient);
    add_wave(bent, float2(0.4237f, -0.9058f), 0.166f, 10.05f, 3.55f, time, height, gradient);
    add_wave(bent, float2(0.2994f, 0.9541f), 0.146f, 8.83f, 3.79f, time, height, gradient);
    add_wave(bent, float2(-0.8653f, -0.5013f), 0.129f, 7.76f, 4.04f, time, height, gradient);
    add_wave(bent, float2(0.9766f, -0.2149f), 0.113f, 6.83f, 4.31f, time, height, gradient);
    add_wave(bent, float2(-0.5750f, 0.8182f), 0.099f, 6.00f, 4.60f, time, height, gradient);
    return gradient;
}

// The pixel water's mask (the ORM texture's blue channel, a texel a game pixel) smooth: interpolated
// between its texels (wrapping, as the ring textures do) and cut at a half with an edge about a screen
// pixel soft, so a shore runs smoothly across the pixels rather than in their steps.
float smooth_water_mask(float2 texture_coordinate)
{
    uint width, height;
    orm_texture.GetDimensions(width, height);
    const int2 size = int2(width, height);
    const float2 texel = texture_coordinate * float2(size) - 0.5f;
    const float2 base = floor(texel);
    const float2 f = texel - base;
    // The wrap, in float and by comparison (since 0.47.2; found by Tyrian3D): base is below 0 for any coordinate under
    // half a texel, and an integer remainder of a negative value isn't safe. "((int2(base) % size) + size) % size"
    // compiles to signed remainders (OpSRem), but on NVIDIA's Vulkan driver it gave the right texel below 0 only for a
    // size that is a power of two (as an unsigned remainder does): with another size the mask was read from elsewhere
    // (a line of water across a shore where a ring texture comes round; the half of a plane whose coordinate is below
    // 0). The division can round a whole turn either way, so the result is brought into 0..size - 1 by comparison.
    const float2 extent = float2(size);
    int2 i0 = int2(base - floor(base / extent) * extent);
    i0 = select(i0 < 0, i0 + size, i0);
    i0 = select(i0 >= size, i0 - size, i0);
    const int2 next = i0 + 1;
    const int2 i1 = select(next >= size, next - size, next);
    const float m00 = orm_texture.Load(int3(i0.x, i0.y, 0)).b;
    const float m10 = orm_texture.Load(int3(i1.x, i0.y, 0)).b;
    const float m01 = orm_texture.Load(int3(i0.x, i1.y, 0)).b;
    const float m11 = orm_texture.Load(int3(i1.x, i1.y, 0)).b;
    const float m = lerp(lerp(m00, m10, f.x), lerp(m01, m11, f.x), f.y);
    const float edge = max(fwidth(m), 1e-4f);
    return saturate((m - 0.5f) / edge + 0.5f);
}

// Where the surface is pixel water (apply_surface): it takes no horizon-based ambient occlusion there
// (ssao_normal_scale).
static float ssao_water = 0.0f;

// Taken at the top of shade_fragment, in uniform control flow and before any discard: a discard (OpKill) leaves its
// quad's derivatives undefined, as a per-pixel branch's inactive lanes do, so nothing after one takes its own.
static float3 btbh_position_dx = float3(0.0f, 0.0f, 0.0f);
static float3 btbh_position_dy = float3(0.0f, 0.0f, 0.0f);
// The surface-variant-4 coverage cut (apply_surface): discarded with the alpha cut-off, after the last derivative.
static bool btbh_coverage_cut = false;
#if BTBH_COVER
// RFC 0020: still ice's surface gradient (apply_surface), added to the normal with the details' (0 for every other
// surface); and the share of a glass detail's reflectance the cover leaves (apply_cover; 1 without a cover).
static float3 btbh_surface_gradient = float3(0.0f, 0.0f, 0.0f);
static float btbh_cover_glass_keep = 1.0f;
static const uint btbh_surface_ice = 12u;
#endif
#if BTBH_LEAN
// RFC 0022: still ice, drawn flat in the lean tier (apply_surface).
static const uint btbh_surface_ice = 12u;
#endif

#if BTBH_WATER_FLOW
// RFC 0035 (since 0.43.0, the _flow files only): a batch's water flow (BTBHGPUSceneWaterFlow), the classic two phases
// (Vlachos, "Water Flow in Portal 2", 2010), when world_detail_mode.x has 32 (a uniform; a _flow file draws only a
// batch with a flow, which has no world-detail map and no table, so the world detail's albedo slot holds the flow map,
// through the renderer's clamped, linear sampler, and its tiles and controls are the flow's). Its C copy is
// src/gpu/btbh_gpu_water_flow.h's btbh_gpu_water_flow_shift: keep the two in step.
static const uint btbh_water_flow_map = 32u;

struct BTBHWaterFlow
{
    float2 texture0;   // phase 0's displacement in texture repeats (subtracted from the texture coordinate)
    float2 texture1;   // phase 1's
    float2 world0;     // phase 0's in world units along x and z (subtracted from the water surfaces' position)
    float2 world1;     // phase 1's
    float weight;      // phase 1's share of the blend (phase 0 takes 1 - weight)
    float foam;        // b x foam x a, 0..1: how far the albedo goes to white (the water surfaces: their crests' foam)
};

// The batch's flow at this pixel (shade_fragment, before the material's samples); all 0 without a flow.
static BTBHWaterFlow btbh_flow = (BTBHWaterFlow)0;

bool btbh_water_flow_on()
{
    return (world_detail_mode.x & btbh_water_flow_map) != 0u;
}

// Whether the flow moves this pixel's waves (after btbh_water_flow: either phase's world displacement isn't 0).
bool btbh_water_flow_moves()
{
    return btbh_water_flow_on() && any(float4(btbh_flow.world0, btbh_flow.world1) != 0.0f);
}

// The flow map at the flat world position (its first mip: SampleLevel, no derivative), and each phase's displacement:
// the velocity (rg x 2 - 1) x a times the phase's age, in repeats (the controls' xy) and in world units (z); one longer
// than strength repeats (w) is shortened to it, its world displacement with it. a 0 moves nothing, to the bit. Beyond
// the map (its coordinate outside 0..1) a counts as 0: the clamped sampler would repeat the edge texels' flow there.
BTBHWaterFlow btbh_water_flow(float2 flat_position)
{
    const float2 flow_coordinate = flat_position * world_detail_tiles.xy + world_detail_tiles.zw;
    float4 flow = world_detail_albedo_texture.SampleLevel(
        world_detail_albedo_sampler,
        flow_coordinate,
        0.0f
    );
    if (any(flow_coordinate < 0.0f) || any(flow_coordinate > 1.0f))
    {
        flow.a = 0.0f;
    }
    const float2 velocity = (flow.rg * 2.0f - 1.0f) * flow.a;
    const float strength = world_detail_controls.w;
    const float2 texture0 = velocity * world_detail_controls.xy * water_flow_phases.x;
    const float2 texture1 = velocity * world_detail_controls.xy * water_flow_phases.y;
    const float length0 = length(texture0);
    const float length1 = length(texture1);
    const float keep0 = length0 > strength ? strength / length0 : 1.0f;
    const float keep1 = length1 > strength ? strength / length1 : 1.0f;
    BTBHWaterFlow result;
    result.texture0 = texture0 * keep0;
    result.texture1 = texture1 * keep1;
    result.world0 = velocity * (world_detail_controls.z * water_flow_phases.x) * keep0;
    result.world1 = velocity * (world_detail_controls.z * water_flow_phases.y) * keep1;
    result.weight = water_flow_phases.z;
    result.foam = saturate(flow.b * water_flow_phases.w * flow.a);
    return result;
}

// The two phases' blend, a + (b - a) w: exactly a where the phases read the same (a of 0).
float btbh_water_flow_blend(float a, float b, float weight)
{
    return a + (b - a) * weight;
}

float2 btbh_water_flow_blend(float2 a, float2 b, float weight)
{
    return a + (b - a) * weight;
}

float3 btbh_water_flow_blend(float3 a, float3 b, float weight)
{
    return a + (b - a) * weight;
}

float4 btbh_water_flow_blend(float4 a, float4 b, float weight)
{
    return a + (b - a) * weight;
}

// Two unit tangent-space normals (the water surfaces') blended and renormalized; the first as it is where the two are
// the same.
float3 btbh_water_flow_normal(float3 normal0, float3 normal1, float weight)
{
    return all(normal0 == normal1)
        ? normal0
        : stable_normalize(btbh_water_flow_blend(normal0, normal1, weight), normal0);
}

// The normal map's two decoded samples: as shade_fragment reads them (xy, the z rebuilt from them), blended and
// renormalized, so the blend of two tilts keeps its slope; the first sample as it is where the two are the same.
float3 btbh_water_flow_normal_map(float3 sample0, float3 sample1, float weight)
{
    if (all(sample0 == sample1))
    {
        return sample0;
    }
    const float3 normal0 = float3(sample0.xy, sqrt(1.0f - saturate(dot(sample0.xy, sample0.xy))));
    const float3 normal1 = float3(sample1.xy, sqrt(1.0f - saturate(dot(sample1.xy, sample1.xy))));
    return stable_normalize(btbh_water_flow_blend(normal0, normal1, weight), normal0);
}

// The roughness toward 1 by the flow's foam (foam is matte); as it is without a flow. The water surfaces' foam goes
// to their crests instead (btbh_flow.foam is 0 for them by then: apply_surface).
float btbh_water_flow_matte(float roughness)
{
    return btbh_water_flow_on() ? roughness + (1.0f - roughness) * btbh_flow.foam : roughness;
}

// The water surface's waves (surface_variant 2, apply_surface) at a flat world position: their shade, the crests'
// foam and the tangent-space normal, as the files without _flow compute them inline. (A flowing batch takes them
// twice, at each phase's moved position.)
struct BTBHSurfaceWater
{
    float shade;
    float crest;
    float3 normal;
};

BTBHSurfaceWater btbh_surface_water(float2 flat_position)
{
    // World-space waves, so neighbouring water tiles share one surface.
    const float2 position = flat_position * 7.5f;
    const float2 warp = float2(
        sin(position.y * 0.23f + surface_time * 0.20f),
        cos(position.x * 0.17f + surface_time * 0.28f)
    );
    const float3 wave_normal = btbh_surface_wave_normal(
        position + warp * 2.6f,
        0.018f,
        0.55f,
        surface_time
    );
    // The swell and fine ripples riding it shade the water, crest pale and tilt its normal.
    const float swell = btbh_surface_waves(
        position * 1.6f + warp,
        4,
        surface_time
    );
    const float2 fine_position = position * 4.2f + warp * 1.7f;
    const float fine_time = surface_time * 1.4f;
    const float fine = btbh_surface_waves(fine_position, 4, fine_time);
    const float fine_dx = btbh_surface_waves(
        fine_position + float2(0.04f, 0.0f),
        4,
        fine_time
    ) - fine;
    const float fine_dz = btbh_surface_waves(
        fine_position + float2(0.0f, 0.04f),
        4,
        fine_time
    ) - fine;
    BTBHSurfaceWater water;
    water.shade = swell * 0.6f + fine * 0.4f;
    // Foam only on the highest crests, broken into the fine ripples' streaks: a whole crest washed pale
    // read as white blots on the dark water (2026-10-22).
    water.crest =
        smoothstep(0.72f, 0.95f, water.shade) * smoothstep(0.45f, 0.85f, fine);
    // Tangent space, as the sampled normal map is after its decode.
    water.normal = normalize(float3(
        wave_normal.x * 0.42f - fine_dx * 6.0f,
        wave_normal.z * 0.42f - fine_dz * 6.0f,
        1.0f
    ));
    return water;
}

// The pixel water's waves (surface_variant 9, apply_surface) at a position in its own scale: the long swell and the
// shorter chop, each with its slope, as the files without _flow compute them inline. (A flowing batch takes them
// twice, at each phase's moved position.)
struct BTBHPixelWaves
{
    float swell;
    float chop;
    float2 gradient;
    float2 chop_gradient;
    float2 glint_chop;
};

BTBHPixelWaves btbh_pixel_waves(float2 position, float time)
{
    // Long swell and shorter chop; the chop alone makes the fine foam.
    float swell = 0.0f, chop = 0.0f;
    float2 gradient = float2(0.0f, 0.0f), chop_gradient = float2(0.0f, 0.0f);
    add_wave(position, normalize(float2(0.62f, 0.78f)), 1.00f, 74.0f, 1.10f, time, swell, gradient);
    add_wave(position, normalize(float2(-0.71f, 0.70f)), 0.60f, 47.0f, 1.45f, time, swell, gradient);
    add_wave(position, normalize(float2(0.20f, -0.98f)), 0.40f, 29.0f, 1.90f, time, swell, gradient);
    add_wave(position, normalize(float2(-0.94f, -0.33f)), 0.30f, 13.0f, 2.80f, time, chop, chop_gradient);
    add_wave(position, normalize(float2(0.85f, -0.52f)), 0.22f, 8.5f, 3.60f, time, chop, chop_gradient);
    add_wave(position, normalize(float2(0.10f, 0.99f)), 0.16f, 6.0f, 4.40f, time, chop, chop_gradient);
    BTBHPixelWaves waves;
    waves.swell = swell;
    waves.chop = chop;
    waves.gradient = gradient;
    waves.chop_gradient = chop_gradient;
    waves.glint_chop = btbh_glint_chop(position, swell, time);
    return waves;
}
#endif

void apply_surface(
    FragmentInput input,
    inout float4 albedo,
    inout float3 emission,
    inout float3 normal_map,
    inout float3 orm
)
{
    if (surface_variant == 1u BTBH_LEAN_OUT)
    {
        const float2 wave_uv =
            input.world_position.xz * 1.4f +
            float2(surface_time * 0.9f, surface_time * -0.6f);
        const float wave_a =
            sin(wave_uv.x * 7.2f + sin(wave_uv.y * 4.1f)) * 0.5f + 0.5f;
        const float wave_b =
            cos(wave_uv.y * 6.4f + sin(wave_uv.x * 5.7f)) * 0.5f + 0.5f;
        const float wave_c =
            sin((wave_uv.x + wave_uv.y) * 5.3f) * 0.5f + 0.5f;
        const float waves = smoothstep(
            0.3f,
            0.9f,
            wave_a * 0.4f + wave_b * 0.4f + wave_c * 0.2f
        );
        const float edge = pow(
            1.0f - max(
                dot(
                    stable_normalize(
                        input.world_normal,
                        float3(0.0f, 1.0f, 0.0f)
                    ),
                    float3(0.0f, 1.0f, 0.0f)
                ),
                0.0f
            ),
            2.0f
        );
        const float pulse =
            0.82f +
            0.18f * sin(surface_time * 4.0f + input.world_position.y * 2.0f);
        const float strength =
            (0.22f + waves * 0.42f + edge * 0.55f) * pulse;
        const float3 tint = surface_parameters0.rgb;
        emission += tint * (0.95f * strength);
        albedo.rgb = lerp(
            albedo.rgb,
            albedo.rgb * (1.0f + tint * 0.18f),
            min(1.0f, strength * 0.55f)
        );
    }
    else if (surface_variant == 2u BTBH_LEAN_OUT)
    {
#if BTBH_WATER_FLOW
        // World-space waves, so neighbouring water tiles share one surface (btbh_surface_water). The asset keeps its
        // colour: ripples shade it, crests catch a pale foam and the low roughness a sun glint. RFC 0035: the waves at
        // each phase's moved position, blended, where the flow moves them (a pixel the flow doesn't move, its a 0 or
        // its velocity 0, takes them once, as without a flow); the flow's foam joins the crests'.
        BTBHSurfaceWater water;
        [branch]
        if (btbh_water_flow_moves())
        {
            const BTBHSurfaceWater water0 = btbh_surface_water(input.world_position.xz - btbh_flow.world0);
            const BTBHSurfaceWater water1 = btbh_surface_water(input.world_position.xz - btbh_flow.world1);
            water.shade = btbh_water_flow_blend(water0.shade, water1.shade, btbh_flow.weight);
            water.crest = btbh_water_flow_blend(water0.crest, water1.crest, btbh_flow.weight);
            water.normal = btbh_water_flow_normal(water0.normal, water1.normal, btbh_flow.weight);
        }
        else
        {
            water = btbh_surface_water(input.world_position.xz);
        }
        [branch]
        if (btbh_water_flow_on())
        {
            water.crest = saturate(water.crest + btbh_flow.foam);
            btbh_flow.foam = 0.0f;
        }
        albedo.rgb *= lerp(0.80f, 1.12f, water.shade);
        albedo.rgb = lerp(
            albedo.rgb,
            float3(0.860f, 0.950f, 0.970f),
            water.crest * 0.22f
        );
        albedo.a = 1.0f;
        normal_map = water.normal;
        orm = float3(1.0f, 0.12f, 0.0f);
#else
        // World-space waves, so neighbouring water tiles share one surface. The asset keeps its
        // colour: ripples shade it, crests catch a pale foam and the low roughness a sun glint.
        const float2 position = input.world_position.xz * 7.5f;
        const float2 warp = float2(
            sin(position.y * 0.23f + surface_time * 0.20f),
            cos(position.x * 0.17f + surface_time * 0.28f)
        );
        const float3 wave_normal = btbh_surface_wave_normal(
            position + warp * 2.6f,
            0.018f,
            0.55f,
            surface_time
        );
        // The swell and fine ripples riding it shade the water, crest pale and tilt its normal.
        const float swell = btbh_surface_waves(
            position * 1.6f + warp,
            4,
            surface_time
        );
        const float2 fine_position = position * 4.2f + warp * 1.7f;
        const float fine_time = surface_time * 1.4f;
        const float fine = btbh_surface_waves(fine_position, 4, fine_time);
        const float fine_dx = btbh_surface_waves(
            fine_position + float2(0.04f, 0.0f),
            4,
            fine_time
        ) - fine;
        const float fine_dz = btbh_surface_waves(
            fine_position + float2(0.0f, 0.04f),
            4,
            fine_time
        ) - fine;
        const float shade = swell * 0.6f + fine * 0.4f;
        // Foam only on the highest crests, broken into the fine ripples' streaks: a whole crest washed pale
        // read as white blots on the dark water (2026-10-22).
        const float crest =
            smoothstep(0.72f, 0.95f, shade) * smoothstep(0.45f, 0.85f, fine);
        albedo.rgb *= lerp(0.80f, 1.12f, shade);
        albedo.rgb = lerp(
            albedo.rgb,
            float3(0.860f, 0.950f, 0.970f),
            crest * 0.22f
        );
        albedo.a = 1.0f;
        // Tangent space, as the sampled normal map is after its decode.
        normal_map = normalize(float3(
            wave_normal.x * 0.42f - fine_dx * 6.0f,
            wave_normal.z * 0.42f - fine_dz * 6.0f,
            1.0f
        ));
        orm = float3(1.0f, 0.12f, 0.0f);
#endif
    }
    else if (surface_variant == 3u && input.instance_custom.x > 0.0f)
    {
        const float duration = max(0.01f, input.instance_custom.z);
        const float t = saturate(input.instance_custom.x / duration);
        const float noise = input.surface_data.x;
        const float threshold = input.surface_data.z;
        if (noise < threshold)
        {
            albedo.a = 0.0f;
            return;
        }
        const float edge =
            smoothstep(threshold, threshold + 0.15f, noise);
        albedo.a *= edge * input.surface_data.y;
        const float rim = 1.0f - smoothstep(
            threshold + 0.02f,
            threshold + 0.18f,
            noise
        );
        emission +=
            float3(1.2f, 0.5f, 0.1f) *
            rim *
            (1.5f + 0.5f * (1.0f - t));
        emission +=
            float3(1.0f, 0.7f, 0.3f) *
            smoothstep(0.12f, 0.0f, t) *
            2.0f;
        albedo.rgb *= 1.0f - t * 0.5f;
    }
    else if (surface_variant == 4u && input.instance_custom.y > 0.0f)
    {
        if (!btbh_surface_coverage_visible(input.surface_data.y, input.pixel_position.xy))
        {
            btbh_coverage_cut = true;
        }
        const float t = input.surface_data.z;
        emission +=
            float3(1.0f, 0.4f, 0.1f) *
            smoothstep(0.15f, 0.0f, t) *
            2.5f;
        albedo.rgb *= 1.0f - t * 0.4f;
    }
    else if (surface_variant == 7u)
    {
        // A rim that lights the silhouette in the material's tint, and a faint glow over the whole body, so a
        // body reads against a muted ground whatever light reaches it.
        const float3 normal = stable_normalize(
            input.world_normal,
            float3(0.0f, 1.0f, 0.0f)
        );
        const float3 view = stable_normalize(
            camera_position.xyz - input.world_position,
            float3(0.0f, 1.0f, 0.0f)
        );
        const float rim = pow(1.0f - saturate(abs(dot(normal, view))), 2.5f);
        emission += surface_parameters0.rgb *
            (rim * surface_parameters0.w + surface_parameters1.x);
    }
    else if (surface_variant == 5u BTBH_LEAN_OUT)
    {
        const float level = input.instance_custom.x;
        if (level > surface_parameters1.y + 0.5f)
        {
            const float2 delta =
                input.world_position.xz - surface_parameters0.xz;
            const float radius = max(surface_parameters0.w, 0.001f);
            const float inner =
                radius * clamp(surface_parameters1.x, 0.05f, 0.95f);
            const float mask =
                1.0f - smoothstep(inner, radius, length(delta));
            const float relative_distance =
                length(delta / radius);
            const float edge =
                smoothstep(0.6f, 1.0f, relative_distance);
            const float ring =
                smoothstep(0.92f, 1.0f, relative_distance) -
                smoothstep(1.0f, 1.08f, relative_distance);
            const float2 wave_uv =
                input.world_position.xz * 1.4f +
                float2(surface_time * 0.9f, surface_time * -0.6f);
            const float wave_a =
                sin(wave_uv.x * 7.2f + sin(wave_uv.y * 4.1f)) *
                    0.5f +
                0.5f;
            const float wave_b =
                cos(wave_uv.y * 6.4f + sin(wave_uv.x * 5.7f)) *
                    0.5f +
                0.5f;
            const float wave_c =
                sin((wave_uv.x + wave_uv.y) * 5.3f) * 0.5f + 0.5f;
            const float waves = smoothstep(
                0.3f,
                0.9f,
                wave_a * 0.4f + wave_b * 0.4f + wave_c * 0.2f
            );
            const float fresnel = pow(
                1.0f -
                    max(
                        dot(
                            stable_normalize(
                                input.world_normal,
                                float3(0.0f, 1.0f, 0.0f)
                            ),
                            float3(0.0f, 1.0f, 0.0f)
                        ),
                        0.0f
                    ),
                2.0f
            );
            const float strength =
                mask *
                0.2f *
                (0.4f + edge * 0.9f + ring * 1.4f) *
                (0.6f + waves * 0.8f + fresnel * 0.7f);
            const float3 tint = float3(1.0f, 0.15f, 0.15f);
            emission += tint * (2.0f * strength);
            albedo.rgb = lerp(
                albedo.rgb,
                albedo.rgb + tint * 0.35f,
                strength * 0.7f
            );
        }
    }
    else if (surface_variant == 6u)
    {
        // Soft particle: the normal map's slot carries the opaque scene's distance from the
        // camera (production_scene_distance), and the billboard fades over
        // surface_parameters0.x render units where it meets the scene instead of cutting a
        // straight edge through the ground.
        normal_map = float3(0.0f, 0.0f, 1.0f);
        const float scene_distance =
            normal_texture.Load(int3(input.pixel_position.xy, 0)).r;
        const float fragment_distance =
            length(input.world_position - camera_position.xyz);
        albedo.a *= saturate(
            (scene_distance - fragment_distance) /
            max(surface_parameters0.x, 0.001f)
        );
    }
    else if (surface_variant == 9u BTBH_LEAN_OUT)
    {
        // Pixel water: where the ORM texture's blue channel (the mask) says, the surface is
        // procedural water instead of its texture: waves in several directions (x of
        // surface_parameters0 scales them), the water's colour (surface_parameters1.rgb, linear)
        // deeper in the troughs and lighter on the slopes, the sky in them, the primary light's
        // highlights (y: their strength, z: sharpness) and foam on the crests. surface_parameters1.w
        // is how much of the texture shows through (its detail).
        const float mask = smooth_water_mask(input.texture_coordinate);
        ssao_water = mask;
        // The waves, and the two derivatives the water takes of them, before the per-pixel branch: inside it a
        // quad's lanes without water would be inactive and their values undefined.
        const float scale = surface_parameters0.x > 0.0f ? surface_parameters0.x : 1.0f;
        const float2 position = input.world_position.xz / scale;
        const float time = surface_time;
#if BTBH_WATER_FLOW
        // Long swell and shorter chop (btbh_pixel_waves); the chop alone makes the fine foam. RFC 0035: the waves at
        // each phase's moved position, blended (and the ripples and flecks below), where the flow moves them
        // (elsewhere once, as without a flow); the flow's foam joins the crests'. The footprint stays the unmoved
        // position's; the derivatives are taken after the branch.
        BTBHPixelWaves waves;
        BTBHPixelWaves waves0 = (BTBHPixelWaves)0;
        BTBHPixelWaves waves1 = (BTBHPixelWaves)0;
        float2 position0 = position;
        float2 position1 = position;
        const bool flowing = btbh_water_flow_moves();
        [branch]
        if (flowing)
        {
            position0 = (input.world_position.xz - btbh_flow.world0) / scale;
            position1 = (input.world_position.xz - btbh_flow.world1) / scale;
            waves0 = btbh_pixel_waves(position0, time);
            waves1 = btbh_pixel_waves(position1, time);
            waves.swell = btbh_water_flow_blend(waves0.swell, waves1.swell, btbh_flow.weight);
            waves.chop = btbh_water_flow_blend(waves0.chop, waves1.chop, btbh_flow.weight);
            waves.gradient = btbh_water_flow_blend(waves0.gradient, waves1.gradient, btbh_flow.weight);
            waves.chop_gradient = btbh_water_flow_blend(waves0.chop_gradient, waves1.chop_gradient, btbh_flow.weight);
            waves.glint_chop = btbh_water_flow_blend(waves0.glint_chop, waves1.glint_chop, btbh_flow.weight);
        }
        else
        {
            waves = btbh_pixel_waves(position, time);
        }
        const float flow_foam = btbh_flow.foam;
        btbh_flow.foam = 0.0f;
        const float swell = waves.swell;
        const float chop = waves.chop;
        const float2 gradient = waves.gradient;
        const float2 chop_gradient = waves.chop_gradient;
        const float2 glint_chop = waves.glint_chop;
#else
        // Long swell and shorter chop; the chop alone makes the fine foam.
        float swell = 0.0f, chop = 0.0f;
        float2 gradient = float2(0.0f, 0.0f), chop_gradient = float2(0.0f, 0.0f);
        add_wave(position, normalize(float2(0.62f, 0.78f)), 1.00f, 74.0f, 1.10f, time, swell, gradient);
        add_wave(position, normalize(float2(-0.71f, 0.70f)), 0.60f, 47.0f, 1.45f, time, swell, gradient);
        add_wave(position, normalize(float2(0.20f, -0.98f)), 0.40f, 29.0f, 1.90f, time, swell, gradient);
        add_wave(position, normalize(float2(-0.94f, -0.33f)), 0.30f, 13.0f, 2.80f, time, chop, chop_gradient);
        add_wave(position, normalize(float2(0.85f, -0.52f)), 0.22f, 8.5f, 3.60f, time, chop, chop_gradient);
        add_wave(position, normalize(float2(0.10f, 0.99f)), 0.16f, 6.0f, 4.40f, time, chop, chop_gradient);
        const float2 glint_chop = btbh_glint_chop(position, swell, time);
#endif
        // Far away (more water per screen pixel) the fine detail would alias into stripes and
        // a haze of sparkles: it fades out, and the highlights soften.
        const float footprint = length(fwidth(position));
        const float fine = saturate(1.6f - footprint * 0.9f);
        const float2 slope = gradient * 0.16f + chop_gradient * (0.09f * fine);
        // The swell and a chop of their own (smooth), for the sun's glints, and how much it changes from one screen
        // pixel to the next.
        const float2 glint_slope = gradient * 0.16f + glint_chop * (0.09f * fine);
        const float3 glint_normal = stable_normalize(
            float3(-glint_slope.x, 1.0f, -glint_slope.y),
            float3(0.0f, 1.0f, 0.0f)
        );
        const float3 normal_change = fwidth(glint_normal);
        if (mask > 0.0f)
        {
#if BTBH_WATER_FLOW
            float3 ripple;
            float flecks;
            [branch]
            if (flowing)
            {
                ripple = btbh_water_flow_blend(
                    btbh_surface_wave_normal(position0 * 0.45f, 0.02f, 0.6f, time),
                    btbh_surface_wave_normal(position1 * 0.45f, 0.02f, 0.6f, time),
                    btbh_flow.weight
                );
                flecks = btbh_water_flow_blend(
                    btbh_surface_waves(position0 * 0.22f + float2(waves0.chop, -waves0.chop) * 0.6f, 6, time * 0.7f),
                    btbh_surface_waves(position1 * 0.22f + float2(waves1.chop, -waves1.chop) * 0.6f, 6, time * 0.7f),
                    btbh_flow.weight
                );
            }
            else
            {
                ripple = btbh_surface_wave_normal(position * 0.45f, 0.02f, 0.6f, time);
                flecks = btbh_surface_waves(position * 0.22f + float2(chop, -chop) * 0.6f, 6, time * 0.7f);
            }
#else
            const float3 ripple = btbh_surface_wave_normal(position * 0.45f, 0.02f, 0.6f, time);
#endif
            const float3 normal = stable_normalize(
                float3(-slope.x + ripple.x * 0.5f * fine, 1.0f, -slope.y + ripple.z * 0.5f * fine),
                float3(0.0f, 1.0f, 0.0f)
            );
            const float3 light = stable_normalize(-directional_direction_energy.xyz, float3(0.0f, 1.0f, 0.0f));
            const float3 view = stable_normalize(camera_position.xyz - input.world_position, float3(0.0f, 1.0f, 0.0f));
            const float3 half_vector = stable_normalize(light + view, float3(0.0f, 1.0f, 0.0f));

            const float3 deep = surface_parameters1.rgb;
            const float3 shallow = deep * 1.7f + float3(0.006f, 0.02f, 0.026f);
            const float3 sky = float3(0.30f, 0.45f, 0.60f);
            const float crest = saturate(swell * 0.3f + 0.5f);
            float3 water = lerp(deep, shallow, crest * 0.7f);
            // The waves' slopes facing the sun lighter, the others darker.
            water *= 0.62f + 0.6f * saturate(dot(normal, light) * 1.6f - 0.55f);
            const float fresnel = 0.03f + 0.97f * pow(1.0f - saturate(dot(normal, view)), 5.0f);
            water = lerp(water, sky, min(0.18f, fresnel * 0.5f + (1.0f - normal.y) * 0.5f));
            const float sharpness = surface_parameters0.z > 0.0f ? surface_parameters0.z : 220.0f;
            const float strength = surface_parameters0.y > 0.0f ? surface_parameters0.y : 1.0f;
            const float n_dot_h = saturate(dot(glint_normal, half_vector));
            // The sun's reflection: glints on the waves. A sharp highlight aliases into stripes where the
            // normal changes much from one screen pixel to the next, so the highlight widens (and
            // dims) by how much it does there (Toksvig), and fades where a pixel covers many waves.
            const float variance = dot(normal_change, normal_change);
            const float effective = sharpness / (1.0f + sharpness * variance * 6.0f);
            const float near = saturate(1.3f - footprint * 2.5f);
            water += directional_color.rgb *
                     (pow(n_dot_h, effective) * 0.6f * (effective / sharpness) * near + pow(saturate(dot(normal, half_vector)), 30.0f) * 0.02f) * strength;
            // Foam in irregular flecks (the renderer's wave noise) on the swell's crests.
#if BTBH_WATER_FLOW
            // (RFC 0035: and the flow's.)
            const float foam = saturate(
                smoothstep(0.62f, 0.8f, flecks) * smoothstep(0.6f, 0.95f, crest) * fine + flow_foam
            );
#else
            const float flecks = btbh_surface_waves(position * 0.22f + float2(chop, -chop) * 0.6f, 6, time * 0.7f);
            const float foam = smoothstep(0.62f, 0.8f, flecks) * smoothstep(0.6f, 0.95f, crest) * fine;
#endif
            water = lerp(water, float3(0.62f, 0.72f, 0.78f), foam * 0.4f);

            const float keep = saturate(surface_parameters1.w);
            const float3 detail = albedo.rgb / max(dot(deep, float3(0.299f, 0.587f, 0.114f)) * 3.0f, 0.02f);
            water = lerp(water, water * saturate(detail), keep);
            // Under the bloom's threshold: the glints sparkle without a haze round them.
            water = min(water, float3(0.92f, 0.92f, 0.92f));
            albedo.rgb = lerp(albedo.rgb, water, mask);
        }
    }
#if BTBH_COVER
    else if (surface_variant == btbh_surface_ice)
    {
        // RFC 0020: still ice (production_cover.hlsli's btbh_ice): plates, bevelled cracks and frost from the flat
        // world position, a pixel's footprint wide (the derivatives were taken at the top of shade_fragment). It
        // replaces the normal map and the ORM, as water does; its relief joins the normal as a surface gradient.
        float4 ice_parameters0 = surface_parameters0;
        float4 ice_parameters1 = surface_parameters1;
        btbh_ice_defaults(ice_parameters0, ice_parameters1);
        const float footprint = max(length(btbh_position_dx.xz), length(btbh_position_dy.xz)) *
            exp2(procedural_controls.w);
        const BTBHIce ice = btbh_ice(input.world_position.xz, footprint, ice_parameters0, ice_parameters1);
        albedo.rgb = lerp(albedo.rgb, min(albedo.rgb * (1.0f + ice_parameters0.z), 1.0f), ice.lift_share);
        normal_map = float3(0.0f, 0.0f, 1.0f);
        orm = float3(1.0f, ice.roughness, 0.0f);
        const float3 up = stable_normalize(input.world_normal, float3(0.0f, 1.0f, 0.0f));
        const float3 gradient = float3(ice.gradient.x, 0.0f, ice.gradient.y);
        btbh_surface_gradient = gradient - up * dot(up, gradient);
    }
#elif BTBH_LEAN
    else if (surface_variant == btbh_surface_ice)
    {
        // RFC 0022: flat ice, the albedo lifted by its own parameters0.z and the plates' roughness (parameters1.z),
        // without plates, cracks or frost.
        float4 ice_parameters0 = surface_parameters0;
        float4 ice_parameters1 = surface_parameters1;
        btbh_ice_defaults(ice_parameters0, ice_parameters1);
        albedo.rgb = min(albedo.rgb * (1.0f + ice_parameters0.z), 1.0f);
        normal_map = float3(0.0f, 0.0f, 1.0f);
        orm = float3(1.0f, ice_parameters1.z, 0.0f);
    }
#endif
    else if (surface_variant == 8u BTBH_LEAN_OUT)
    {
        // Glints: the primary light's highlights on moving waves, added to the colour where
        // the ORM texture's blue channel (the mask) says so; the surface keeps its own colours
        // (for pre-shaded, unlit surfaces such as water drawn in a texture).
        // surface_parameters0: x = scale of the waves, y = strength, z = sharpness, w = how
        // much the waves tilt the surface.
        const float mask = orm.b;
        if (mask > 0.0f)
        {
            const float scale = surface_parameters0.x > 0.0f ? surface_parameters0.x : 0.35f;
            const float2 position = input.world_position.xz * scale;
            const float3 wave = btbh_surface_wave_normal(
                position,
                0.02f,
                0.6f,
                surface_time
            );
            const float tilt = surface_parameters0.w > 0.0f ? surface_parameters0.w : 3.0f;
            const float3 normal = stable_normalize(
                float3(wave.x * tilt, 1.0f, wave.z * tilt),
                float3(0.0f, 1.0f, 0.0f)
            );
            const float3 light = stable_normalize(
                -directional_direction_energy.xyz,
                float3(0.0f, 1.0f, 0.0f)
            );
            const float3 view = stable_normalize(
                camera_position.xyz - input.world_position,
                float3(0.0f, 1.0f, 0.0f)
            );
            const float3 half_vector = stable_normalize(
                light + view,
                float3(0.0f, 1.0f, 0.0f)
            );
            const float sharpness =
                surface_parameters0.z > 0.0f ? surface_parameters0.z : 90.0f;
            const float highlight = pow(
                saturate(dot(normal, half_vector)),
                sharpness
            );
            albedo.rgb +=
                directional_color.rgb *
                (highlight * mask * surface_parameters0.y);
        }
    }
}

float schlick_fresnel(float value)
{
    const float m = 1.0f - value;
    const float m2 = m * m;
    return m2 * m2 * m;
}

float distribution_ggx(float normal_dot_half, float alpha)
{
    const float a = normal_dot_half * alpha;
    const float denominator =
        1.0f - normal_dot_half * normal_dot_half + a * a;
    const float k = alpha / max(denominator, 0.000001f);
    return k * k * inverse_pi;
}

float geometry_ggx(
    float normal_dot_light,
    float normal_dot_view,
    float alpha
)
{
    const float denominator = lerp(
        2.0f * normal_dot_light * normal_dot_view,
        normal_dot_light + normal_dot_view,
        alpha
    );
    return 0.5f / max(denominator, 0.000001f);
}

// BTBHGPUSceneWetGround.mirror_limit (since 0.50.0): the limit on this pixel, 0 without one (apply_surface_wetness sets
// it on the level faces of the ground and paving details).
static float btbh_mirror_limit = 0.0f;

// What a mirrored light keeps under the limit L: M L W / (L W + M), M its mirror and W what a matt white surface would
// show of the same light, so it stays below a matt surface of albedo L and has no flat top with an edge round it. 1
// without a limit. For the sky, the sun and the fill; the lamps, the spot and the cascades' light aren't limited.
float btbh_mirror_keep(float3 mirror, float3 matt_white)
{
    if (btbh_mirror_limit <= 0.0f)
    {
        return 1.0f;
    }
    const float3 luma = float3(0.2126f, 0.7152f, 0.0722f);
    const float most = btbh_mirror_limit * dot(matt_white, luma);
    return most / max(most + dot(mirror, luma), 0.0000001f);
}

float3 evaluate_directional_light(
    float3 light_direction,
    float light_energy,
    float3 light_color,
    float3 albedo,
    float3 normal,
    float3 view,
    float roughness,
    float metalness,
    float3 f0,
    float visibility,
    bool limit_mirror
)
{
    if (light_energy <= 0.0f)
    {
        return 0.0f;
    }
    const float3 light = stable_normalize(
        -light_direction,
        float3(0.0f, 1.0f, 0.0f)
    );
    const float normal_dot_light = dot(normal, light);
    if (normal_dot_light <= 0.0f)
    {
        return 0.0f;
    }
    const float3 half_direction = stable_normalize(
        view + light,
        normal
    );
    const float normal_dot_view = max(dot(normal, view), 0.0001f);
    const float light_dot_half = max(dot(light, half_direction), 0.0f);
    const float normal_dot_half =
        max(dot(normal, half_direction), 0.0f);

    const float fd90_minus_one =
        2.0f * light_dot_half * light_dot_half * roughness - 0.5f;
    const float fd_view =
        1.0f +
        fd90_minus_one * schlick_fresnel(normal_dot_view);
    const float fd_light =
        1.0f +
        fd90_minus_one * schlick_fresnel(normal_dot_light);
    const float3 diffuse =
        albedo *
        (1.0f - metalness) *
        inverse_pi *
        fd_view *
        fd_light *
        normal_dot_light;

    const float clamped_roughness = max(roughness, 0.02f);
    const float alpha = clamped_roughness * clamped_roughness;
    const float distribution =
        distribution_ggx(normal_dot_half, alpha);
    const float geometry = geometry_ggx(
        normal_dot_light,
        normal_dot_view,
        alpha
    );
    const float f90 = saturate(50.0f * f0.g);
    const float3 fresnel =
        f0 +
        (f90 - f0) * schlick_fresnel(light_dot_half);
    const float3 specular =
        normal_dot_light *
        distribution *
        fresnel *
        geometry * legacy_default_light_specular *
        (limit_mirror ? btbh_mirror_keep(
            normal_dot_light * distribution * fresnel * geometry * legacy_default_light_specular,
            normal_dot_light * inverse_pi
        ) : 1.0f);
    return
        (diffuse + specular) *
        light_color *
        light_energy *
        visibility;
}

// The small point lights' light at a point (diffuse, softened so that surfaces facing away from
// a light keep some of it, as a flash lights up its surroundings).
float3 evaluate_point_lights(float3 world_position, float3 normal)
{
    float3 light = float3(0.0f, 0.0f, 0.0f);
#if BTBH_LEAN && !BTBH_LEAN_LAMPS
    // (RFC 0022: no point lights in the lean tier.)
    const uint count = 0u;
#elif BTBH_LEAN
    // (RFC 0032: the lamp twins' first BTBH_LEAN_MAX_POINT_LIGHTS.)
    const uint count = min((uint)point_light_count.x, (uint)BTBH_LEAN_MAX_POINT_LIGHTS);
#else
    const uint count = min((uint)point_light_count.x, 32u);
#endif
    for (uint i = 0u; i < count; ++i)
    {
        const float4 position_radius = point_lights[i * 2u];
        const float4 color_energy = point_lights[i * 2u + 1u];
        const float3 to_light = position_radius.xyz - world_position;
        const float light_distance = length(to_light);
        if (light_distance >= position_radius.w)
        {
            continue;
        }
        const float falloff = 1.0f - light_distance / position_radius.w;
        const float facing = saturate(
            dot(normal, to_light / max(light_distance, 0.0001f)) * 0.7f + 0.3f
        );
        light += color_energy.rgb * (color_energy.w * falloff * falloff * facing);
    }
    return light;
}

// The point lights' light added to a surface already this bright (base), eased out towards the
// room it has left under the ceiling (point_light_count.w, luminance; at least a fifth of it):
// dark ground still flashes bright, pale ground under many flashes only glows instead of
// burning white. A ceiling of 0 leaves the light as it is.
float3 ease_point_light(float3 base, float3 added)
{
    const float ceiling = point_light_count.w;
    const float3 weights = float3(0.299f, 0.587f, 0.114f);
    const float added_luminance = dot(added, weights);
    if (ceiling <= 0.0f || added_luminance <= 0.0001f)
    {
        return added;
    }
    const float room = max(ceiling - dot(base, weights), ceiling * 0.2f);
    return added * (room * (1.0f - exp(-added_luminance / room)) / added_luminance);
}

float3 evaluate_spot_light(
    float3 world_position,
    float3 albedo,
    float3 normal,
    float3 view,
    float roughness,
    float metalness,
    float3 f0,
    float shadow_visibility
)
{
#if BTBH_LEAN
    // (RFC 0022: no spot light in the lean tier; Be The Bullet Hell v2's has no energy. Its shadow stays, as the
    // occluder share: spot_occluder_share.)
    return 0.0f;
#else
    const float3 light_delta =
        spot_position_range.xyz - world_position;
    const float light_distance = length(light_delta);
    if (
        spot_direction_energy.w <= 0.0f ||
        spot_position_range.w <= 0.0f ||
        light_distance <= 0.000001f
    )
    {
        return 0.0f;
    }
    const float3 light = light_delta / light_distance;
    const float range_attenuation = pow(
        1.0f - saturate(light_distance / spot_position_range.w),
        spot_color_falloff.w
    );
    const float epsilon = max(
        spot_cutoffs.x - spot_cutoffs.y,
        0.0001f
    );
    const float theta = dot(
        light,
        -stable_normalize(
            spot_direction_energy.xyz,
            float3(0.0f, -1.0f, 0.0f)
        )
    );
    const float angular_attenuation = smoothstep(
        0.0f,
        1.0f,
        (theta - spot_cutoffs.y) / epsilon
    );
    const float visibility =
        shadow_visibility *
        range_attenuation *
        angular_attenuation;
    return evaluate_directional_light(
        -light,
        spot_direction_energy.w,
        spot_color_falloff.rgb,
        albedo,
        normal,
        view,
        roughness,
        metalness,
        f0,
        visibility,
        false
    );
#endif
}

// Cloud shadows: a layer of soft clouds cloud_shape.z render units up, drifting with the wind, shades what the
// sun's ray from `world_position` reaches through a cloud. Three octaves of world-space noise around 0.5; the
// sky's share under clouds (cloud_shape.x) sets the threshold, cloud_shape.y the edges' width. Returns the share
// of the sun's light left (1 in the clear, 1 - cloud_controls.w under a cloud).
float btbh_cloud_light(float3 world_position)
{
#if BTBH_LEAN
    // (RFC 0022: no cloud shadows in the lean tier.)
    return 1.0f;
#else
    const float strength = cloud_controls.w;
    const float3 to_sun = -directional_direction_energy.xyz;
    if (strength <= 0.0f || to_sun.y <= 0.05f)
    {
        return 1.0f;
    }
    const float rise = max(cloud_shape.z - world_position.y, 0.0f);
    const float2 layer =
        (world_position.xz + to_sun.xz * (rise / to_sun.y) + cloud_controls.xy) * cloud_controls.z;
    const float density =
        0.5f * btbh_detail_noise(layer) +
        0.3f * btbh_detail_noise(layer * 2.13f + float2(17.3f, 5.9f)) +
        0.2f * btbh_detail_noise(layer * 4.37f + float2(3.1f, 23.7f));
    const float threshold = 1.0f - cloud_shape.x;
    const float cover = smoothstep(threshold - cloud_shape.y, threshold + cloud_shape.y, density);
    return 1.0f - strength * cover;
#endif
}

// Street lamps: point lights through the sun's BRDF, so the surface's own normal (its bump) and roughness (its
// wetness) shape them: soft pools on dry ground, glints and streaks on wet ground. A lamp's light stays near full
// within its core radius and falls off with distance, smoothly to nothing at its reach.
float3 evaluate_lamps(
    float3 world_position,
    float3 albedo,
    float3 normal,
    float3 view,
    float roughness,
    float metalness,
    float3 f0
)
{
#if BTBH_LEAN && !BTBH_LEAN_LAMPS
    // (RFC 0022: no street lamps in the lean tier.)
    const uint count = 0u;
#elif BTBH_LEAN
    // (RFC 0032: the lamp twins' first BTBH_LEAN_MAX_LAMPS, through the BRDF as below, unshadowed as in the full
    // shader.)
    const uint count = min((uint)(lamp_controls.x + 0.5f), (uint)BTBH_LEAN_MAX_LAMPS);
#else
    const uint count = min((uint)(lamp_controls.x + 0.5f), (uint)BTBH_MAX_LAMPS);
#endif
    const float core_squared = max(lamp_controls.y * lamp_controls.y, 0.0001f);
    float3 lighting = 0.0f;
    [loop]
    for (uint index = 0u; index < count; ++index)
    {
        const float4 lamp = lamp_position_reach[index];
        const float3 delta = lamp.xyz - world_position;
        const float distance_squared = dot(delta, delta);
        const float reach_squared = lamp.w * lamp.w;
        if (distance_squared >= reach_squared)
        {
            continue;
        }
        const float fade = 1.0f - distance_squared / reach_squared;
        const float falloff = fade * fade * core_squared / (distance_squared + core_squared);
        lighting += evaluate_directional_light(
            -delta * rsqrt(max(distance_squared, 0.000001f)),
            lamp_color_energy[index].w,
            lamp_color_energy[index].rgb,
            albedo,
            normal,
            view,
            roughness,
            metalness,
            f0,
            falloff,
            false
        );
    }
    return lighting;
}

#if BTBH_LEAN_LAMPS
// RFC 0033 phase 3 (since 0.39.0): the lamp twins' lamps, evaluate_lamps's light (evaluate_directional_light's Burley
// diffuse and GGX specular, the same falloff) arranged for the loop, from LeanLights: the terms the same for every
// lamp once a pixel; each lamp's direction unit length from its one rsqrt (no second normalize); 1 / its reach
// squared and its colour times its energy from the CPU; the falloff's core and GGX's D and G under one reciprocal;
// the diffuse and the specular each a scalar times a colour. Within a level of evaluate_lamps (RFC 0033's contract).
float3 btbh_lean_lamps(
    float3 world_position,
    float3 albedo,
    float3 normal,
    float3 view,
    float roughness,
    float metalness,
    float3 f0
)
{
    const uint count = min(lean_light_counts.x, (uint)BTBH_LEAN_MAX_LAMPS);
    const float core_squared = lean_lamp_core.x;
    const float normal_dot_view = max(dot(normal, view), 0.0001f);
    const float view_fresnel = schlick_fresnel(normal_dot_view);
    const float clamped_roughness = max(roughness, 0.02f);
    const float alpha = clamped_roughness * clamped_roughness;
    // D's alpha² / π, G's 0.5 and the specular's legacy_default_light_specular.
    const float specular_scale = alpha * alpha * (inverse_pi * 0.5f * legacy_default_light_specular);
    const float f90 = saturate(50.0f * f0.g);
    const float3 fresnel_rise = f90 - f0;
    const float3 diffuse_albedo = albedo * ((1.0f - metalness) * inverse_pi);
    float3 lighting = 0.0f;
    [loop]
    for (uint index = 0u; index < count; ++index)
    {
        const float4 lamp = lean_lamps[index * 2u];
        const float3 delta = lamp.xyz - world_position;
        const float distance_squared = dot(delta, delta);
        if (distance_squared >= lamp.w)
        {
            continue;
        }
        // Unit length wherever evaluate_lamps's stable_normalize renormalises (a d² above 1e-14: its 1e-6 clamp and
        // 1e-8 test), so a lamp within 1e-3 units of the point lights it as there. Within 1e-7 units (a d² of 1e-14 or
        // less) it is shorter, 0 at the lamp itself, where evaluate_lamps takes straight up (RFC 0033's Known).
        const float3 light = delta * rsqrt(max(distance_squared, 0.00000000000001f));
        const float normal_dot_light = dot(normal, light);
        if (normal_dot_light <= 0.0f)
        {
            continue;
        }
        const float3 half_direction = stable_normalize(view + light, normal);
        const float light_dot_half = max(dot(light, half_direction), 0.0f);
        const float normal_dot_half = max(dot(normal, half_direction), 0.0f);
        const float fd90_minus_one = 2.0f * light_dot_half * light_dot_half * roughness - 0.5f;
        const float diffuse =
            (1.0f + fd90_minus_one * view_fresnel) *
            (1.0f + fd90_minus_one * schlick_fresnel(normal_dot_light)) *
            normal_dot_light;
        const float a = normal_dot_half * alpha;
        const float distribution_denominator = max(1.0f - normal_dot_half * normal_dot_half + a * a, 0.000001f);
        const float geometry_denominator = max(
            lerp(2.0f * normal_dot_light * normal_dot_view, normal_dot_light + normal_dot_view, alpha),
            0.000001f
        );
        const float brdf_denominator = distribution_denominator * distribution_denominator * geometry_denominator;
        const float4 color_inverse = lean_lamps[index * 2u + 1u];
        const float fade = 1.0f - distance_squared * color_inverse.w;
        // fade² core² / ((d² + core²) D's and G's denominators): the falloff times D G's.
        const float weight = fade * fade * core_squared / ((distance_squared + core_squared) * brdf_denominator);
        const float3 fresnel = f0 + fresnel_rise * schlick_fresnel(light_dot_half);
        lighting +=
            (diffuse_albedo * (diffuse * brdf_denominator * weight) +
             fresnel * (normal_dot_light * specular_scale * weight)) *
            color_inverse.rgb;
    }
    return lighting;
}

// RFC 0033 phase 3: the lamp twins' point lights, evaluate_point_lights's light from LeanLights: the reach tested on
// the squared distance first; one rsqrt for the distance and the direction (the dot product scaled, not the vector);
// 1 / the radius and the colour times the energy from the CPU. Within a level of evaluate_point_lights.
float3 btbh_lean_point_lights(float3 world_position, float3 normal)
{
    const uint count = min(lean_light_counts.y, (uint)BTBH_LEAN_MAX_POINT_LIGHTS);
    float3 light = float3(0.0f, 0.0f, 0.0f);
    [loop]
    for (uint i = 0u; i < count; ++i)
    {
        const float4 position_radius = lean_points[i * 2u];
        const float3 to_light = position_radius.xyz - world_position;
        const float distance_squared = dot(to_light, to_light);
        if (distance_squared >= position_radius.w)
        {
            continue;
        }
        const float4 color_inverse = lean_points[i * 2u + 1u];
        const float inverse_distance = rsqrt(max(distance_squared, 0.00000001f));
        const float falloff = 1.0f - distance_squared * inverse_distance * color_inverse.w;
        const float facing = saturate(dot(normal, to_light) * inverse_distance * 0.7f + 0.3f);
        light += color_inverse.rgb * (falloff * falloff * facing);
    }
    return light;
}
#endif

#if BTBH_DIRECTIONAL_SHADOWS
// Tent-filtered percentage-closer filtering. Every texel in a window around the receiver is
// compared and weighted by a tent of `radius_texels` centred on the exact sample position, so
// the weights move continuously with the receiver and edges fade without the steps of a few
// hard taps. Gathers fetch the window two by two texels (3x3 gathers cover radius 2, 4x4
// cover radius 3). Gather components: w = (0, 0), z = (1, 0), x = (0, 1), y = (1, 1).
float tent_shadow_lit(
    float4 depths,
    float2 corner,
    float2 texel,
    float reference_depth,
    float radius_texels,
    inout float weight_sum
)
{
    const float4 dx =
        float4(corner.x, corner.x + 1.0f, corner.x + 1.0f, corner.x) - texel.x;
    const float4 dy =
        float4(corner.y + 1.0f, corner.y + 1.0f, corner.y, corner.y) - texel.y;
    const float4 weights =
        saturate(1.0f - abs(dx) / radius_texels) *
        saturate(1.0f - abs(dy) / radius_texels);
    weight_sum += dot(weights, 1.0f);
    return dot(weights, step(reference_depth, depths));
}

// The fill's and the spot's tent. BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF (since 0.23.0) leaves it gathering: their
// maps have no comparison binding (t6 and t7 take plain samplers; the spot occluder's share reads the spot map's
// depths), and one for each would be a sampler slot more, which the omni variant, at its 16, hasn't.
float tent_shadow_visibility_3x3(
    Texture2D<float> shadow_map,
    SamplerState shadow_sampler,
    float2 uv,
    float reference_depth,
    float map_size,
    float radius_texels
)
{
    const float radius = clamp(radius_texels, 1.0f, 2.0f);
    const float2 texel = uv * map_size - 0.5f;
    const float2 origin = floor(texel) - 2.0f;
    float lit = 0.0f;
    float weight_sum = 0.0f;
    [unroll]
    for (int y = 0; y < 3; ++y)
    {
        [unroll]
        for (int x = 0; x < 3; ++x)
        {
            const float2 corner = origin + float2(x, y) * 2.0f;
            const float4 depths = shadow_map.Gather(
                shadow_sampler,
                (corner + 1.0f) / map_size
            );
            lit += tent_shadow_lit(
                depths, corner, texel, reference_depth, radius, weight_sum
            );
        }
    }
    return weight_sum > 0.0f ? lit / weight_sum : 1.0f;
}

float tent_shadow_visibility_4x4(
    Texture2D<float> shadow_map,
    SamplerState shadow_sampler,
    float2 uv,
    float reference_depth,
    float2 map_size,
    float radius_texels
)
{
    const float radius = clamp(radius_texels, 1.0f, 3.0f);
    const float2 texel = uv * map_size - 0.5f;
    const float2 origin = floor(texel) - 3.0f;
    float lit = 0.0f;
    float weight_sum = 0.0f;
    [unroll]
    for (int y = 0; y < 4; ++y)
    {
        [unroll]
        for (int x = 0; x < 4; ++x)
        {
            const float2 corner = origin + float2(x, y) * 2.0f;
            const float4 depths = shadow_map.Gather(
                shadow_sampler,
                (corner + 1.0f) / map_size
            );
            lit += tent_shadow_lit(
                depths, corner, texel, reference_depth, radius, weight_sum
            );
        }
    }
    return weight_sum > 0.0f ? lit / weight_sum : 1.0f;
}

// BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF (since 0.23.0, shadow_filter_controls.x): tent_shadow_visibility_4x4's tent
// through the comparison binding (t8: the sun's map with LESS_OR_EQUAL and linear filtering, so that a tap is the
// bilinear blend of its four texels' comparisons). The tent weighs texel k by t(k) = max(0, 1 - |k - p| / r) each way
// (p the receiver's place, texel k's centre at k). Per axis the texels it reaches go in pairs (a, a + 1), each pair one
// tap placed t(a + 1) / (t(a) + t(a + 1)) of the way from a to a + 1 and weighed by t(a) + t(a + 1): the tap's
// bilinear weights times its pair's weight are then each texel's own tent weight, and the taps' 2D weights the
// products, so the result is the tent's, normalization and depth bias included, up to the hardware's sub-texel
// filtering precision. A radius of 2 texels or less (softness up to 1) reaches 4 texels a side: 2 x 2 taps; up to 3, 6
// texels: 3 x 3 (the four taps below, on the wide case's first two pairs, and five more). The radius is the frame's, so
// the choice is a uniform branch. Diagnosed on Be The Bullet Hell v2's Adreno 650, where the tent's 16 gathers cost most
// of its Low preset's main pass (branch diag/adreno-main-pass).
// (RFC 0022: production_model_lean.frag takes it always, its comparison binding at t5; _lean_spot has no sun
// map.)
#if !BTBH_LEAN_SPOT_ONLY
float3 tent_pcf_axis_weights(float3 texel_index, float position, float radius)
{
    return saturate(1.0f - abs(texel_index - position) / radius);
}

float tent_shadow_visibility_pcf(
    float2 uv,
    float reference_depth,
    float2 map_size,
    float radius_texels
)
{
    const float radius = clamp(radius_texels, 1.0f, 3.0f);
    const bool wide = radius > 2.0f;
    const float2 texel = uv * map_size - 0.5f;
    const float2 first = floor(texel) - (wide ? 2.0f : 1.0f);
    // Per axis: the three pairs' first texels, their two texels' tent weights, the pairs' weights and the taps' places
    // (the third pair only when wide).
    const float3 pairs = float3(0.0f, 2.0f, 4.0f);
    const float3 first_x = first.x + pairs;
    const float3 first_y = first.y + pairs;
    const float3 near_x = tent_pcf_axis_weights(first_x, texel.x, radius);
    const float3 far_x = tent_pcf_axis_weights(first_x + 1.0f, texel.x, radius);
    const float3 near_y = tent_pcf_axis_weights(first_y, texel.y, radius);
    const float3 far_y = tent_pcf_axis_weights(first_y + 1.0f, texel.y, radius);
    const float3 weight_x = near_x + far_x;
    const float3 weight_y = near_y + far_y;
    const float3 u = (first_x + far_x / max(weight_x, 0.000001f) + 0.5f) / map_size.x;
    const float3 v = (first_y + far_y / max(weight_y, 0.000001f) + 0.5f) / map_size.y;
    float lit =
        weight_x.x * weight_y.x * directional_shadow_compare_texture.SampleCmpLevelZero(
            directional_shadow_compare_sampler, float2(u.x, v.x), reference_depth) +
        weight_x.y * weight_y.x * directional_shadow_compare_texture.SampleCmpLevelZero(
            directional_shadow_compare_sampler, float2(u.y, v.x), reference_depth) +
        weight_x.x * weight_y.y * directional_shadow_compare_texture.SampleCmpLevelZero(
            directional_shadow_compare_sampler, float2(u.x, v.y), reference_depth) +
        weight_x.y * weight_y.y * directional_shadow_compare_texture.SampleCmpLevelZero(
            directional_shadow_compare_sampler, float2(u.y, v.y), reference_depth);
    float2 weight_sum = float2(weight_x.x + weight_x.y, weight_y.x + weight_y.y);
    [branch]
    if (wide)
    {
        lit +=
            weight_x.z * weight_y.x * directional_shadow_compare_texture.SampleCmpLevelZero(
                directional_shadow_compare_sampler, float2(u.z, v.x), reference_depth) +
            weight_x.z * weight_y.y * directional_shadow_compare_texture.SampleCmpLevelZero(
                directional_shadow_compare_sampler, float2(u.z, v.y), reference_depth) +
            weight_x.x * weight_y.z * directional_shadow_compare_texture.SampleCmpLevelZero(
                directional_shadow_compare_sampler, float2(u.x, v.z), reference_depth) +
            weight_x.y * weight_y.z * directional_shadow_compare_texture.SampleCmpLevelZero(
                directional_shadow_compare_sampler, float2(u.y, v.z), reference_depth) +
            weight_x.z * weight_y.z * directional_shadow_compare_texture.SampleCmpLevelZero(
                directional_shadow_compare_sampler, float2(u.z, v.z), reference_depth);
        weight_sum += float2(weight_x.z, weight_y.z);
    }
    const float weight = weight_sum.x * weight_sum.y;
    return weight > 0.0f ? lit / weight : 1.0f;
}
#endif

#if BTBH_LEAN_SPOT_ONLY
// RFC 0022 (production_model_lean_spot.frag, option (f)): the spot's tent (tent_shadow_visibility_3x3's, a radius of
// 1 to 2 texels on the 1024 spot map) through the spot map's own comparison binding (t5), as
// tent_shadow_visibility_pcf takes the sun's: a radius of 2 or less reaches 4 texels a side, so 2 x 2 taps give its
// weights exactly, up to the hardware's sub-texel filtering precision. diag/adreno-main-pass's
// btbh_diag_pcf_spot_visibility, which round 5 measured.
float spot_shadow_visibility_pcf(float2 uv, float reference_depth, float radius_texels)
{
    const float radius = clamp(radius_texels, 1.0f, 2.0f);
    const float2 map_size = float2(1024.0f, 1024.0f);
    const float2 texel = uv * map_size - 0.5f;
    const float2 first = floor(texel) - 1.0f;
    const float2 pairs = float2(0.0f, 2.0f);
    const float2 first_x = first.x + pairs;
    const float2 first_y = first.y + pairs;
    const float2 near_x = saturate(1.0f - abs(first_x - texel.x) / radius);
    const float2 far_x = saturate(1.0f - abs(first_x + 1.0f - texel.x) / radius);
    const float2 near_y = saturate(1.0f - abs(first_y - texel.y) / radius);
    const float2 far_y = saturate(1.0f - abs(first_y + 1.0f - texel.y) / radius);
    const float2 weight_x = near_x + far_x;
    const float2 weight_y = near_y + far_y;
    const float2 u = (first_x + far_x / max(weight_x, 0.000001f) + 0.5f) / map_size.x;
    const float2 v = (first_y + far_y / max(weight_y, 0.000001f) + 0.5f) / map_size.y;
    const float lit =
        weight_x.x * weight_y.x * spot_shadow_compare_texture.SampleCmpLevelZero(
            spot_shadow_compare_sampler, float2(u.x, v.x), reference_depth) +
        weight_x.y * weight_y.x * spot_shadow_compare_texture.SampleCmpLevelZero(
            spot_shadow_compare_sampler, float2(u.y, v.x), reference_depth) +
        weight_x.x * weight_y.y * spot_shadow_compare_texture.SampleCmpLevelZero(
            spot_shadow_compare_sampler, float2(u.x, v.y), reference_depth) +
        weight_x.y * weight_y.y * spot_shadow_compare_texture.SampleCmpLevelZero(
            spot_shadow_compare_sampler, float2(u.y, v.y), reference_depth);
    const float weight = (weight_x.x + weight_x.y) * (weight_y.x + weight_y.y);
    return weight > 0.0f ? lit / weight : 1.0f;
}
#endif

#if !BTBH_LEAN
// The soft sun shadow filter (BTBH_GPU_SCENE_SHADOW_FILTER_SOFT, directional_shadow_controls.z), from
// Tyrian3D: percentage-closer soft shadows through the primary map's comparison binding (t8).
// Vogel discs (golden-angle spirals, radius 1: even in area, so no tap pattern repeats) of 8, 16 and 32 taps in one
// table: x, y and the tap's weight (1 - 0.75 r^2: less towards the rim, the penumbra's ends smoother).
static const float3 shadow_taps[56] = {
    // 8
    float3(0.2500f, 0.0000f, 0.9531f), float3(-0.3193f, 0.2925f, 0.8594f), float3(0.0489f, -0.5569f, 0.7656f), float3(0.4024f, 0.5249f, 0.6719f),
    float3(-0.7385f, -0.1306f, 0.5781f), float3(0.6996f, -0.4450f, 0.4844f), float3(-0.2340f, 0.8705f, 0.3906f), float3(-0.4463f, -0.8593f, 0.2969f),
    // 16
    float3(0.1768f, 0.0000f, 0.9766f), float3(-0.2258f, 0.2068f, 0.9297f), float3(0.0346f, -0.3938f, 0.8828f), float3(0.2846f, 0.3712f, 0.8359f),
    float3(-0.5222f, -0.0924f, 0.7891f), float3(0.4947f, -0.3147f, 0.7422f), float3(-0.1655f, 0.6155f, 0.6953f), float3(-0.3156f, -0.6076f, 0.6484f),
    float3(0.6846f, 0.2500f, 0.6016f), float3(-0.7123f, 0.2940f, 0.5547f), float3(0.3434f, -0.7337f, 0.5078f), float3(0.2537f, 0.8089f, 0.4609f),
    float3(-0.7647f, -0.4432f, 0.4141f), float3(0.8971f, -0.1972f, 0.3672f), float3(-0.5475f, 0.7788f, 0.3203f), float3(-0.1265f, -0.9761f, 0.2734f),
    // 32
    float3(0.1250f, 0.0000f, 0.9883f), float3(-0.1596f, 0.1462f, 0.9648f), float3(0.0244f, -0.2784f, 0.9414f), float3(0.2012f, 0.2625f, 0.9180f),
    float3(-0.3693f, -0.0653f, 0.8945f), float3(0.3498f, -0.2225f, 0.8711f), float3(-0.1170f, 0.4352f, 0.8477f), float3(-0.2231f, -0.4296f, 0.8242f),
    float3(0.4841f, 0.1768f, 0.8008f), float3(-0.5036f, 0.2079f, 0.7773f), float3(0.2428f, -0.5188f, 0.7539f), float3(0.1794f, 0.5720f, 0.7305f),
    float3(-0.5408f, -0.3134f, 0.7070f), float3(0.6344f, -0.1395f, 0.6836f), float3(-0.3871f, 0.5507f, 0.6602f), float3(-0.0894f, -0.6902f, 0.6367f),
    float3(0.5491f, 0.4628f, 0.6133f), float3(-0.7389f, 0.0306f, 0.5898f), float3(0.5390f, -0.5363f, 0.5664f), float3(-0.0361f, 0.7798f, 0.5430f),
    float3(-0.5128f, -0.6145f, 0.5195f), float3(0.8124f, 0.1093f, 0.4961f), float3(-0.6883f, 0.4789f, 0.4727f), float3(0.1881f, -0.8361f, 0.4492f),
    float3(0.4350f, 0.7592f, 0.4258f), float3(-0.8504f, -0.2713f, 0.4023f), float3(0.8261f, -0.3817f, 0.3789f), float3(-0.3579f, 0.8552f, 0.3555f),
    float3(-0.3194f, -0.8880f, 0.3320f), float3(0.8499f, 0.4467f, 0.3086f), float3(-0.9440f, 0.2488f, 0.2852f), float3(0.5366f, -0.8345f, 0.2617f)
};

// The blocker search's four gathers round the point (radius 0.45, turned off the axes).
static const float2 shadow_search[4] = {
    float2(0.4365f, 0.1091f), float2(-0.1091f, 0.4365f), float2(-0.4365f, -0.1091f), float2(0.1091f, -0.4365f)
};

// The sun's apparent size: how much wider its penumbra grows per world unit between a blocker and the
// surface it shadows (at softness 1; directional_shadow_controls.y scales it, 0 leaves the comparison
// sampler's own 2x2 filtering).
#ifndef BTBH_SUN_PENUMBRA
#define BTBH_SUN_PENUMBRA 0.035f
#endif
// The greatest distance between blocker and receiver whose penumbra the blocker search covers (world units).
#ifndef BTBH_SUN_SEARCH_GAP
#define BTBH_SUN_SEARCH_GAP 110.0f
#endif

// A directional (orthographic) shadow map's receiver plane: how the depth it stores changes per UV step
// along its u and v on the plane through the point with the given normal, so that every tap of a wide
// filter compares against the surface's own depth there (no acne on slopes, no light leaking). Where the
// light grazes the plane it is clamped (at 87 degrees).
// (0.28.0) The plane is the same whichever way its normal points, so a face turned from the light takes its normal
// turned to it, and the clamp moved from 73 degrees to 87. Before, a face past 73 degrees took a fraction of its
// slope (a quarter at 86) and one turned from the light (lit through a normal that turns to it: smooth normals round
// the terminator, normals turned in) a plane sloping the other way: where the map held the face itself (one turned to
// the light, or one turned from it in a map of back faces, which single-sided casters leave under a host's sun matrix
// that turns the camera's winding round, Be The Bullet Hell v2's) its own texels shadowed it in stripes, one a texel
// (Tests/btbh_gpu_gltf_winding_smoke.c, its lab cases).
float2 shadow_receiver_gradient(float4x4 view_projection, float3 face_normal)
{
    const float scale_u = length(view_projection[0].xyz);
    const float scale_v = length(view_projection[1].xyz);
    const float scale_z = length(view_projection[2].xyz);
    const float3 toward_light =
        dot(face_normal, view_projection[2].xyz) > 0.0f ? -face_normal : face_normal;
    const float normal_u = dot(toward_light, view_projection[0].xyz) / scale_u;
    const float normal_v = dot(toward_light, view_projection[1].xyz) / scale_v;
    const float normal_z = min(dot(toward_light, view_projection[2].xyz) / scale_z, -0.05f);
    // World depth per world step: -(normal_u, normal_v) / normal_z; a world step is 0.5 scale UV (v down).
    return float2(-normal_u / (0.5f * scale_u), normal_v / (0.5f * scale_v)) * (scale_z / normal_z);
}

// The sun's shadow, soft: percentage-closer soft shadows. A blocker search (gathered depths round the point)
// finds how far above the surface the blockers stand; the penumbra is as wide as that times the sun's size,
// at least about a texel (contact shadows stay sharp and smooth), and filtered over a disc of 4 to 32 taps
// through the comparison sampler, each against the receiver's plane. Where no blocker is found the surface
// is lit at the cost of the search alone, where all it finds is nearer the light it is in the umbra.
// plain: four comparison taps a texel round the point (a tent over 3x3 texels), no blocker search, for see-through
// surfaces drawn over one another (clouds: unlit_enabled 3), whose fragments are many.
float primary_directional_soft_visibility(
    float3 world_position,
    float3 face_normal,
    bool plain
)
{
    const float4 clip = mul(
        directional_shadow_view_projection,
        float4(world_position, 1.0f)
    );
    if (clip.w <= 0.0f)
    {
        return 1.0f;
    }
    const float3 projected = clip.xyz / clip.w;
    if (
        projected.x < -1.0f || projected.x > 1.0f ||
        projected.y < -1.0f || projected.y > 1.0f ||
        projected.z < 0.0f || projected.z > 1.0f
    )
    {
        return 1.0f;
    }
    const float2 uv = float2(
        projected.x * 0.5f + 0.5f,
        -projected.y * 0.5f + 0.5f
    );
    uint width;
    uint height;
    directional_shadow_texture.GetDimensions(width, height);
    const float2 texel = 1.0f / float2(width, height);
    // UV per world unit along the map's axes, depth per world unit along the light, a texel in world units.
    const float2 uv_per_world = 0.5f * float2(
        length(directional_shadow_view_projection[0].xyz),
        length(directional_shadow_view_projection[1].xyz)
    );
    const float depth_per_world = length(directional_shadow_view_projection[2].xyz);
    const float texel_world = max(texel.x / uv_per_world.x, texel.y / uv_per_world.y);
    const float2 gradient = shadow_receiver_gradient(directional_shadow_view_projection, face_normal);
    // The plane's change over a texel (a tap compares texels up to one away), and a little more.
    const float bias = dot(abs(gradient), texel) + 0.03f * depth_per_world;
    [branch]
    if (plain)
    {
        float plain_lit = 0.0f;
        [unroll]
        for (int i = 0; i < 4; ++i)
        {
            const float2 tap = float2(i & 1 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f) * texel;
            plain_lit += directional_shadow_compare_texture.SampleCmpLevelZero(
                directional_shadow_compare_sampler,
                uv + tap,
                projected.z - bias + dot(gradient, tap)
            );
        }
        return plain_lit * 0.25f;
    }
    const float penumbra_per_world =
        BTBH_SUN_PENUMBRA * max(directional_shadow_controls.y, 0.0f);
    const float least_radius = 0.75f * texel_world;
    const float search_radius = max(least_radius, 0.5f * penumbra_per_world * BTBH_SUN_SEARCH_GAP);
    const float2 search_uv = search_radius * uv_per_world;
    // A depth found counts as a blocker only where its penumbra can reach this point: no further to the side
    // than half its penumbra (its height over the receiver times the sun's size) and the least filter's reach,
    // so the receiver's own bumps round it (terrain, grass) leave it lit at the search's cost alone. Where every
    // depth found is nearer the light than the receiver's plane, it is in the umbra.
    const float reach = least_radius + texel_world;
    const float rise_per_side = penumbra_per_world > 0.0001f ? 2.0f / penumbra_per_world : 100000.0f;

    float blocker_depths = 0.0f;
    float blockers = 0.0f;
    float nearer = 0.0f;
    // Five gathers (20 depths): the point's own and four round it, at 0.45 of the widest penumbra's radius (each
    // gather costs: the commonest case, a lit or narrow penumbra's point, pays for them alone).
    [loop]
    for (int i = 0; i <= 4; ++i)
    {
        const float2 disc = i < 4 ? shadow_search[i] : float2(0.0f, 0.0f);
        const float2 offset = disc * search_uv;
        const float4 depths = directional_shadow_texture.GatherRed(
            directional_shadow_sampler,
            uv + offset
        );
        const float plane = projected.z + dot(gradient, offset) - bias;
        const float margin =
            max(length(disc) * search_radius - reach, 0.0f) * rise_per_side * depth_per_world;
        const float4 near_plane = step(depths, float4(plane, plane, plane, plane));
        const float4 blocking = step(depths, float4(plane, plane, plane, plane) - margin);
        nearer += dot(near_plane, float4(1.0f, 1.0f, 1.0f, 1.0f));
        blockers += dot(blocking, float4(1.0f, 1.0f, 1.0f, 1.0f));
        blocker_depths += dot(blocking, depths);
    }
    [branch]
    if (nearer > 19.5f)
    {
        return 0.0f;
    }
    [branch]
    if (blockers < 0.5f)
    {
        return 1.0f;
    }
    const float gap = max(projected.z - blocker_depths / blockers, 0.0f) / depth_per_world;
    const float radius = clamp(0.5f * penumbra_per_world * gap, least_radius, search_radius);
    const float2 radius_uv = radius * uv_per_world;
    const float radius_texels = radius / texel_world;
    const float2 tap_gradient = gradient * radius_uv;
    const float reference = projected.z - bias;
    // A disc of taps, more of them for wider penumbrae (4 in a square for the narrowest).
    float lit = 0.0f;
    float weights = 0.0f;
    [branch]
    if (radius_texels <= 1.5f)
    {
        [unroll]
        for (int i = 0; i < 4; ++i)
        {
            const float2 tap = float2(i & 1 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f);
            lit += directional_shadow_compare_texture.SampleCmpLevelZero(
                directional_shadow_compare_sampler,
                uv + tap * radius_uv,
                reference + dot(tap_gradient, tap)
            );
        }
        return lit * 0.25f;
    }
    else if (radius_texels <= 3.0f)
    {
        [unroll]
        for (int i = 0; i < 8; ++i)
        {
            const float3 tap = shadow_taps[i];
            lit += tap.z * directional_shadow_compare_texture.SampleCmpLevelZero(
                directional_shadow_compare_sampler,
                uv + tap.xy * radius_uv,
                reference + dot(tap_gradient, tap.xy)
            );
            weights += tap.z;
        }
    }
    else if (radius_texels <= 5.5f)
    {
        [unroll]
        for (int i = 8; i < 24; ++i)
        {
            const float3 tap = shadow_taps[i];
            lit += tap.z * directional_shadow_compare_texture.SampleCmpLevelZero(
                directional_shadow_compare_sampler,
                uv + tap.xy * radius_uv,
                reference + dot(tap_gradient, tap.xy)
            );
            weights += tap.z;
        }
    }
    else
    {
        [unroll]
        for (int i = 24; i < 56; ++i)
        {
            const float3 tap = shadow_taps[i];
            lit += tap.z * directional_shadow_compare_texture.SampleCmpLevelZero(
                directional_shadow_compare_sampler,
                uv + tap.xy * radius_uv,
                reference + dot(tap_gradient, tap.xy)
            );
            weights += tap.z;
        }
    }
    return lit / weights;
}
#endif


// `normal` is the interpolated surface normal without normal maps or the surface-detail bump,
// which would speckle flat ground with acne. The soft filter (directional_shadow_controls.z) takes
// the face's own normal instead, and plain (unlit_enabled 3) asks it for its four-tap lookup.
float primary_directional_visibility(
    float3 world_position,
    float3 normal,
    float3 face_normal,
    bool plain
)
{
    if (directional_shadow_controls.x < 0.5f)
    {
        return 1.0f;
    }
#if BTBH_LEAN_SPOT_ONLY
    // (RFC 0022, production_model_lean_spot.frag: the sun's lookup compiled out; its frames have none.)
    return 1.0f;
#else
#if !BTBH_LEAN
    [branch]
    if (directional_shadow_controls.z > 0.5f)
    {
        return primary_directional_soft_visibility(world_position, face_normal, plain);
    }
#endif
    // The sun's map (BTBH_GPU_PRIMARY_DIRECTIONAL_SHADOW_MAP_SIZE unless the host set its size).
    uint map_width;
    uint map_height;
#if BTBH_LEAN
    // (RFC 0022: the lean tier binds the sun's map once, through the comparison sampler.)
    directional_shadow_compare_texture.GetDimensions(map_width, map_height);
#else
    directional_shadow_texture.GetDimensions(map_width, map_height);
#endif
    const float2 primary_directional_shadow_map_size = float2(map_width, map_height);
    const float3 light = stable_normalize(
        -directional_direction_energy.xyz,
        float3(0.0f, 1.0f, 0.0f)
    );
    const float normal_dot_light = saturate(dot(normal, light));
    // Biases in shadow texels, so they hold at every zoom: the light-space rows are orthonormal
    // axes scaled by 1 / half extent (x, y) and 1 / depth range (z), so one texel spans
    // 2 / (size * |row x|) world units. The receiver moves off its surface by up to two texels on
    // grazing faces and compares a texel per filter step nearer the light.
    const float texel_world =
        2.0f / (
            primary_directional_shadow_map_size.x *
            max(
                length(directional_shadow_view_projection[0].xyz),
                0.000001f
            )
        );
    const float softness = max(directional_shadow_controls.y, 0.0f);
    const float3 receiver =
        world_position +
        normal * texel_world * (0.5f + 1.5f * (1.0f - normal_dot_light));
    const float4 clip = mul(
        directional_shadow_view_projection,
        float4(receiver, 1.0f)
    );
    if (clip.w <= 0.0f)
    {
        return 1.0f;
    }
    const float3 projected = clip.xyz / clip.w;
    if (
        projected.x < -1.0f || projected.x > 1.0f ||
        projected.y < -1.0f || projected.y > 1.0f ||
        projected.z < 0.0f || projected.z > 1.0f
    )
    {
        return 1.0f;
    }
    const float2 uv = float2(
        projected.x * 0.5f + 0.5f,
        -projected.y * 0.5f + 0.5f
    );
    // The tent spans one texel more than the softness (up to three), and the depth bias grows
    // with it because the farthest texels compared sit that far along the receiver's slope.
    const float radius_texels = min(1.0f + softness, 3.0f);
    const float bias =
        texel_world * radius_texels *
        length(directional_shadow_view_projection[2].xyz);
#if BTBH_LEAN
    // RFC 0022: the lean tier's sun, the tent through the comparison taps whatever the filter (SOFT and TENT draw as
    // TENT_PCF).
    return tent_shadow_visibility_pcf(
        uv,
        projected.z - bias,
        primary_directional_shadow_map_size,
        radius_texels
    );
#else
    // 0.23.0: the same tent through the comparison taps (BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF), a uniform branch;
    // without it the gathers below, as before.
    [branch]
    if (shadow_filter_controls.x > 0.5f)
    {
        return tent_shadow_visibility_pcf(
            uv,
            projected.z - bias,
            primary_directional_shadow_map_size,
            radius_texels
        );
    }
    return tent_shadow_visibility_4x4(
        directional_shadow_texture,
        directional_shadow_sampler,
        uv,
        projected.z - bias,
        primary_directional_shadow_map_size,
        radius_texels
    );
#endif
#endif
}

float secondary_directional_visibility(
    float3 world_position,
    float3 normal
)
{
#if BTBH_LEAN
    // (RFC 0022: the fill draws unshadowed in the lean tier.)
    return 1.0f;
#else
    if (secondary_directional_shadow_controls.x < 0.5f)
    {
        return 1.0f;
    }
    const float4 clip = mul(
        secondary_directional_shadow_view_projection,
        float4(world_position, 1.0f)
    );
    if (clip.w <= 0.0f)
    {
        return 1.0f;
    }
    const float3 projected = clip.xyz / clip.w;
    if (
        projected.x < -1.0f || projected.x > 1.0f ||
        projected.y < -1.0f || projected.y > 1.0f ||
        projected.z < 0.0f || projected.z > 1.0f
    )
    {
        return 1.0f;
    }
    const float2 uv = float2(
        projected.x * 0.5f + 0.5f,
        -projected.y * 0.5f + 0.5f
    );
    const float3 light = stable_normalize(
        -secondary_directional_direction_energy.xyz,
        float3(0.0f, 1.0f, 0.0f)
    );
    const float normal_dot_light = saturate(dot(normal, light));
    const float bias =
        0.001f + 0.0015f * (1.0f - normal_dot_light);
    return tent_shadow_visibility_3x3(
        secondary_directional_shadow_texture,
        secondary_directional_shadow_sampler,
        uv,
        projected.z - bias,
        512.0f,
        1.0f + max(secondary_directional_shadow_controls.y, 0.0f)
    );
#endif
}

float omni_projected_depth(
    float major_distance,
    float near_plane,
    float far_plane
)
{
    const float safe_near = max(near_plane, 0.0001f);
    const float safe_far = max(far_plane, safe_near + 0.0001f);
    const float depth_scale = safe_far / (safe_far - safe_near);
    return depth_scale -
        safe_near * depth_scale / max(major_distance, safe_near);
}

#if BTBH_OMNI_SHADOWS
float omni_visibility(
    float3 world_position,
    float3 normal
)
{
    const float3 from_light =
        world_position - omni_shadow_position_range.xyz;
    const float major_distance = max(
        max(abs(from_light.x), abs(from_light.y)),
        abs(from_light.z)
    );
    const float near_plane = spot_shadow_controls.w;
    const float far_plane = omni_shadow_position_range.w;
    if (major_distance <= near_plane || major_distance >= far_plane)
    {
        return 1.0f;
    }
    const float3 sample_direction = stable_normalize(
        from_light,
        float3(0.0f, 0.0f, 1.0f)
    );
    const float3 light_direction = -sample_direction;
    const float normal_dot_light =
        saturate(dot(normal, light_direction));
    const float world_bias =
        0.025f + 0.1f * (1.0f - normal_dot_light);
    const float reference_depth = omni_projected_depth(
        max(major_distance - world_bias, near_plane),
        near_plane,
        far_plane
    );
    const float3 basis_seed = abs(sample_direction.y) < 0.99f
        ? float3(0.0f, 1.0f, 0.0f)
        : float3(1.0f, 0.0f, 0.0f);
    const float3 tangent = normalize(cross(basis_seed, sample_direction));
    const float3 bitangent = cross(sample_direction, tangent);
    const float texel_radius =
        max(spot_shadow_controls.y, 0.0f) * 2.0f / 512.0f;
    float visibility = 0.0f;
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            const float3 direction = normalize(
                sample_direction +
                tangent * ((float)x * texel_radius) +
                bitangent * ((float)y * texel_radius)
            );
            // (One mip level: an explicit level takes no derivative, valid after the discard.)
            const float stored_depth = omni_shadow_texture.SampleLevel(
                omni_shadow_sampler,
                direction,
                0.0f
            );
            visibility += reference_depth <= stored_depth ? 1.0f : 0.0f;
        }
    }
    return visibility / 9.0f;
}
#endif

// BTBHGPUSceneLighting.spot_occluder_flags (secondary_directional_shadow_controls.z): bit 0 the sun only, bit 1 an
// orthographic spot matrix.
uint spot_occluder_mode()
{
    return (uint)(secondary_directional_shadow_controls.z + 0.5f);
}

float spot_visibility(
    float3 world_position,
    float3 normal
)
{
#if BTBH_LEAN && !BTBH_LEAN_SPOT_ONLY
    // (RFC 0022, production_model_lean.frag: no spot shadow; with the sun's on, the kaiju casts into the sun's map.)
    return 1.0f;
#else
    // unlit_enabled bit 8 (256: BTBH_GPU_SCENE_BATCH_RECEIVES_NO_SPOT_SHADOW, since 0.10.0): none received.
    if (spot_shadow_controls.x < 0.5f || (unlit_enabled & 256u) != 0u)
    {
        return 1.0f;
    }
#if BTBH_OMNI_SHADOWS
    if (spot_shadow_controls.z > 0.5f)
    {
        return omni_visibility(world_position, normal);
    }
#endif
    const float4 clip = mul(
        spot_shadow_view_projection,
        float4(world_position, 1.0f)
    );
    if (clip.w <= 0.0f)
    {
        return 1.0f;
    }
    const float3 projected = clip.xyz / clip.w;
    if (
        projected.x < -1.0f || projected.x > 1.0f ||
        projected.y < -1.0f || projected.y > 1.0f ||
        projected.z < 0.0f || projected.z > 1.0f
    )
    {
        return 1.0f;
    }
    const float2 uv = float2(
        projected.x * 0.5f + 0.5f,
        -projected.y * 0.5f + 0.5f
    );
    // (An orthographic map's light comes along spot_direction: BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC.)
    const float3 light = (spot_occluder_mode() & 2u) != 0u
        ? -stable_normalize(spot_direction_energy.xyz, float3(0.0f, -1.0f, 0.0f))
        : stable_normalize(
            spot_position_range.xyz - world_position,
            float3(0.0f, 1.0f, 0.0f)
        );
    const float normal_dot_light = saturate(dot(normal, light));
    const float bias =
        0.0001f + 0.0005f * (1.0f - normal_dot_light);
#if BTBH_LEAN_SPOT_ONLY
    // (RFC 0022: the spot's own map through its comparison binding.)
    return spot_shadow_visibility_pcf(
        uv,
        projected.z - bias,
        1.0f + max(spot_shadow_controls.y, 0.0f)
    );
#else
    return tent_shadow_visibility_3x3(
        spot_shadow_texture,
        spot_shadow_sampler,
        uv,
        projected.z - bias,
        1024.0f,
        1.0f + max(spot_shadow_controls.y, 0.0f)
    );
#endif
#endif
}
#endif

#if BTBH_DIRECTIONAL_SHADOWS
/* The share of the sun, fill and sky light the spot's own occluder takes where it shadows the
   receiver: spot_cutoffs.z of it within spot_cutoffs.w of the light. A lamp carried by a character
   then shadows the ground with the character; its own light, all the classic spot shadow removes, is
   a small part of daylight. Farther occluders (buildings in the cone) keep the classic shadow. */
float spot_occluder_share(
    float3 world_position,
    float visibility
)
{
#if BTBH_LEAN && !BTBH_LEAN_SPOT_ONLY
    return 0.0f;
#elif BTBH_LEAN_SPOT_ONLY
    // RFC 0022 (production_model_lean_spot.frag): the share of the sun the kaiju's own map takes, strength x
    // (1 - visibility), without the occluder gather and its reach test: Be The Bullet Hell v2's orthographic, sun-only
    // form, whose reach (2.5 times the map's depth) never eases (v2-render/src/kaiju_light.rs). The other modes draw
    // as that one (degrade).
    const float lean_strength = saturate(spot_cutoffs.z);
    if (lean_strength <= 0.0f || spot_cutoffs.w <= 0.0f || spot_shadow_controls.x < 0.5f ||
        spot_shadow_controls.z > 0.5f)
    {
        return 0.0f;
    }
    return lean_strength * (1.0f - visibility);
#else
    const float strength = saturate(spot_cutoffs.z);
    const float reach = spot_cutoffs.w;
    if (
        strength <= 0.0f || reach <= 0.0f || visibility >= 0.999f ||
        spot_shadow_controls.x < 0.5f || spot_shadow_controls.z > 0.5f
    )
    {
        return 0.0f;
    }
    const float4 clip = mul(
        spot_shadow_view_projection,
        float4(world_position, 1.0f)
    );
    if (clip.w <= 0.0f)
    {
        return 0.0f;
    }
    const float3 projected = clip.xyz / clip.w;
    if (
        projected.x < -1.0f || projected.x > 1.0f ||
        projected.y < -1.0f || projected.y > 1.0f ||
        projected.z < 0.0f || projected.z > 1.0f
    )
    {
        return 0.0f;
    }
    const float2 uv = float2(
        projected.x * 0.5f + 0.5f,
        -projected.y * 0.5f + 0.5f
    );
    /* The nearest occluder around the receiver, as a distance from the light: the spot shadow
       projection is perspective from a near plane of 0.05 to the light's range. */
    const float4 depths = spot_shadow_texture.Gather(spot_shadow_sampler, uv);
    const float nearest = min(min(depths.x, depths.y), min(depths.z, depths.w));
    const float near_plane = 0.05f;
    const float far_plane = max(spot_position_range.w, near_plane * 2.0f);
    float occluder_distance =
        near_plane * far_plane /
        max(far_plane - nearest * (far_plane - near_plane), 0.0001f);
    if ((spot_occluder_mode() & 2u) != 0u)
    {
        /* BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC: the depth runs linearly from 0 at the map's near plane, by the
           length of the matrix's depth row a world unit; the occluder's distance from that plane. */
        occluder_distance =
            nearest / max(length(spot_shadow_view_projection[2].xyz), 0.000001f);
    }
    /* Eased in over most of the reach: across the last quarter alone, a building the carrier walked up
       to darkened its whole shadow in a few steps (the shadow "jumped", play-test 2026-10-14). */
    const float close =
        1.0f - smoothstep(reach * 0.4f, reach, occluder_distance);
    return strength * (1.0f - visibility) * close;
#endif
}
#endif

float3 evaluate_irradiance_sh(float3 direction)
{
    const float x = direction.x;
    const float y = direction.y;
    const float z = direction.z;
    const float basis[9] = {
        0.2820948f,
        0.48860252f * y,
        0.48860252f * z,
        0.48860252f * x,
        1.0925485f * x * y,
        1.0925485f * y * z,
        0.31539157f * (3.0f * z * z - 1.0f),
        1.0925485f * x * z,
        0.54627424f * (x * x - y * y)
    };
    float3 irradiance = 0.0f;
    [unroll]
    for (uint index = 0u; index < 9u; ++index)
    {
        irradiance += irradiance_sh[index].rgb * basis[index];
    }
    return max(irradiance, 0.0f);
}

float3 sample_procedural_sky(float3 direction)
{
    direction = stable_normalize(
        direction,
        float3(0.0f, 1.0f, 0.0f)
    );
    const float vertical_angle =
        acos(clamp(direction.y, -1.0f, 1.0f));
    float3 color;
    if (direction.y >= 0.0f)
    {
        const float c =
            1.0f - vertical_angle / (3.14159265f * 0.5f);
        const float gradient = saturate(
            1.0f -
            pow(
                1.0f - c,
                1.0f / max(sky_horizon_curve.w, 0.001f)
            )
        );
        color = lerp(
            sky_horizon_curve.rgb,
            sky_top_energy.rgb,
            gradient
        ) * sky_top_energy.w;
    }
    else
    {
        const float c =
            (vertical_angle - 3.14159265f * 0.5f) /
            (3.14159265f * 0.5f);
        const float gradient = saturate(
            1.0f -
            pow(
                1.0f - c,
                1.0f / max(ground_horizon_curve.w, 0.001f)
            )
        );
        color = lerp(
            ground_horizon_curve.rgb,
            ground_bottom_energy.rgb,
            gradient
        ) * ground_bottom_energy.w;
    }

    if (
        sun_direction_size.w > 0.0f &&
        dot(sun_direction_size.xyz, sun_direction_size.xyz) >
            0.00000001f
    )
    {
        const float3 sun_direction = stable_normalize(
            sun_direction_size.xyz,
            float3(0.0f, -1.0f, 0.0f)
        );
        const float sun_angle = acos(clamp(
            dot(sun_direction, direction),
            -1.0f,
            1.0f
        ));
        const float3 sun = sun_color_energy.rgb *
            sun_color_energy.w;
        if (sun_angle < sun_direction_size.w)
        {
            return sun;
        }
        if (sun_angle < sun_direction_size.w * 10.0f)
        {
            const float c =
                (sun_angle - sun_direction_size.w) /
                (sun_direction_size.w * 9.0f);
            const float fade = saturate(
                1.0f -
                pow(
                    1.0f - c,
                    1.0f / max(procedural_controls.x, 0.001f)
                )
            );
            return lerp(sun, color, fade);
        }
    }
    return color;
}

float specular_occlusion(
    float normal_dot_view,
    float occlusion,
    float roughness
)
{
    return saturate(
        pow(
            normal_dot_view + occlusion,
            exp2(-16.0f * roughness - 1.0f)
        ) -
        1.0f +
        occlusion
    );
}

// A value through an out parameter, unchanged (btbh_unfused_product).
void btbh_pass(float3 value, out float3 copy)
{
    copy = value;
}

// RFC 0032 phase 2 (0.36.0): a x b, never fused into a multiply-add: SPIR-V NoContraction on this multiply alone. DXC's
// `precise` marks the arithmetic of a precise value's operands too, back to where they come out of a function's out
// parameter; btbh_pass is that, so the file's instructions are otherwise as before (its one NoContraction).
float3 btbh_unfused_product(float3 a, float3 b)
{
    float3 x;
    float3 y;
    btbh_pass(a, x);
    btbh_pass(b, y);
    precise float3 product = x * y;
    return product;
}

void evaluate_ambient_multiscattering(
    float3 irradiance,
    float3 radiance,
    float3 albedo,
    float metalness,
    float roughness,
    float3 f0,
    float normal_dot_view,
    out float3 ambient_diffuse_lighting,
    out float3 ambient_specular_lighting
)
{
    // (One mip level: an explicit level takes no derivative, valid after the discard.)
    const float2 brdf = brdf_lut_texture.SampleLevel(
        brdf_lut_sampler,
        float2(normal_dot_view, roughness),
        0.0f
    );
    const float3 single_scattering =
        f0 * brdf.x + brdf.y;
    const float essential_energy = brdf.x + brdf.y;
    const float missing_energy = 1.0f - essential_energy;
    const float3 average_fresnel =
        f0 + (1.0f - f0) / 21.0f;
    const float3 denominator = max(
        1.0f -
            (1.0f - essential_energy) * average_fresnel,
        0.000001f
    );
    const float3 multiple_scattering =
        single_scattering * average_fresnel / denominator;
    const float3 ambient_diffuse =
        multiple_scattering * missing_energy +
        albedo *
            (1.0f - metalness) *
            (1.0f - single_scattering);
    ambient_diffuse_lighting =
        irradiance * ambient_diffuse;
    // RFC 0032 phase 2 (0.36.0; Be The Bullet Hell v2's phone_high_night, 13 pixels a level apart). Where this term
    // goes straight into the ambient light's sum (shade_fragment's `lighting`: the files without the spot occluder's
    // ambient keep), this PC's driver (NVIDIA) fuses one of the sum's two products into a multiply-add: the diffuse
    // one in the colour, all and AO target sets, this one in the contact set, whose pipeline has no ambient_specular
    // target. Unfused, the contact set draws as the others, to the byte, and they draw as before (the mid tier
    // smoke's frames with the SH reflection). The files with the keep (the sun's or the spot's shadow in the full
    // tier, the spot's lean files) multiply both terms by it first and stay as they were: marking either product
    // there moves the all set's frames too, so their contact frames keep their own rounding where the keep is below
    // 1 (the CHANGELOG's Known line). The cascades' files never draw the contact set.
#if BTBH_RC_MATERIAL_OUTPUT || (BTBH_DIRECTIONAL_SHADOWS && (!BTBH_LEAN || BTBH_LEAN_SPOT_ONLY))
    ambient_specular_lighting =
        radiance * single_scattering;
#else
    ambient_specular_lighting =
        btbh_unfused_product(radiance, single_scattering);
#endif
}

// How the surface takes part in the horizon-based ambient occlusion (BTBHGPUSceneSSAOMode, unlit_enabled bits
// 3-4, bit 5 set while it runs), told to its passes by the length of the normal written (production_hbao.frag.hlsl;
// every other reader normalizes it): 1 takes it and casts it, 0.5 takes it only, 0.75 casts it only, 0.25 neither.
// Pixel water casts it only. Without the HBAO the normal is written whole.
float ssao_normal_scale()
{
    if ((unlit_enabled & 32u) == 0u)
    {
        return 1.0f;
    }
    uint mode = (unlit_enabled >> 3u) & 3u;
    if (ssao_water > 0.5f)
    {
        mode = mode == 0u || mode == 2u ? 2u : 3u;
    }
    return mode == 0u ? 1.0f : mode == 1u ? 0.5f : mode == 2u ? 0.75f : 0.25f;
}

FragmentOutput fragment_output(
    float4 color,
    float3 emission,
    float3 ambient_diffuse,
    float3 ambient_specular,
    float3 normal,
    float occlusion,
    float roughness
)
{
    FragmentOutput output;
    output.color = color;
    output.emission = float4(emission, 1.0f);
    output.ambient = float4(ambient_diffuse, 1.0f);
    output.normal = float4(
        normal * (0.5f * ssao_normal_scale()) + 0.5f,
        occlusion
    );
    output.ambient_specular = float4(
        ambient_specular,
        roughness
    );
    output.velocity = float4(0.0f, 0.0f, 0.0f, 0.0f);
    return output;
}

// The reflectivity the screen-space reflections weigh a surface by where no target carries its F0: the F0's
// luminance, in the ambient target's alpha (production_ssao_resolve.frag.hlsl's ssr_options.y), which nothing else
// reads there.
static const float3 btbh_reflectivity_luma = float3(0.2126f, 0.7152f, 0.0722f);

// unlit_enabled bit 6 (64: BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY, the cascades off, the reflections on): the
// ambient target's alpha carries the reflectivity and the emission target's marks unlit surfaces (1; lit ones 0), as
// the cascades' material targets do. Without it both alphas are 1, which the reflections take for unlit everywhere.
FragmentOutput with_surface_reflectivity(FragmentOutput output, float3 f0, bool unlit)
{
    if ((unlit_enabled & 64u) != 0u)
    {
        output.ambient.a = unlit ? 0.0f : dot(f0, btbh_reflectivity_luma);
        output.emission.a = unlit ? 1.0f : 0.0f;
    }
    return output;
}

#if BTBH_RC_MATERIAL_OUTPUT
/* The emission target's alpha marks unlit materials (1). A lit one's alpha is its light's directness (the share
   of it the sun and the spot cast) times this, below the HRC resolve's unlit test (0.5): the SSAO resolve's
   contact AO leaves direct light alone (rc_directness_scale there). */
static const float btbh_rc_directness_scale = 0.45f;
static const float3 btbh_rc_luma = float3(0.2126f, 0.7152f, 0.0722f);

FragmentOutput rc_material_output(
    float4 lit_color,
    float4 albedo,
    float3 emission,
    float3 normal,
    float occlusion,
    float roughness,
    float metalness,
    float3 f0,
    float directness,
    bool unlit
)
{
    FragmentOutput output;
    // An unlit receiver (unlit_enabled bit 2) keeps its albedo for the bounce light it takes, and
    // marks itself with 0.75 in the emission's alpha (unlit surfaces 1, lit ones 0).
    const bool receiver = unlit && (unlit_enabled & 4u) != 0u;
    const float3 source_emission = unlit && !receiver
        ? albedo.rgb + emission
        : emission;
    output.color = lit_color;
    output.ambient = unlit && !receiver
        ? float4(0.0f, 0.0f, 0.0f, 0.0f)
        : float4(albedo.rgb, unlit ? 0.0f : metalness);
    output.normal = float4(
        normal * (0.5f * ssao_normal_scale()) + 0.5f,
        unlit ? 1.0f : occlusion
    );
    output.ambient_specular = float4(
        f0,
        roughness
    );
    output.emission = float4(
        source_emission,
        receiver ? 0.75f : unlit ? 1.0f : saturate(directness) * btbh_rc_directness_scale
    );
    output.velocity = float4(0.0f, 0.0f, 0.0f, 0.0f);
    return output;
}

/* unlit_enabled bit 7 (128: BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO, additive cascades and the HBAO; since
   0.12.0 its contact mode and the SSAO too): the scene's own targets (`output`, fragment_output's, as without the
   cascades), so that the occlusion's resolve darkens what it darkens without them (the HBAO and the SSAO the ambient
   light alone), with the reflectivity in the ambient target's alpha for the reflections. The emission target
   carries what the additive resolve reads instead (production_hrc_resolve.comp.hlsl's albedo_in_emission): the
   albedo the bounce light lands on, times 1 - metalness (an unlit receiver's albedo; 0 for a source, as
   rc_material_output's albedo target holds, which the resolve's coarser samples blend into their neighbours'), and
   rc_material_output's marks in its alpha.
   unlit_enabled bit 10 (1024: the flag with the HBAO's contact mode, ssao_contact 1, since 0.12.0): the ambient
   target's rgb carries the emission instead (fragment_output's emission target, as without the cascades), which the
   contact mode keeps (production_hbao_resolve.frag.hlsl, its emission slot bound to the ambient target); it reads no
   ambient light. (Since 0.36.0, RFC 0032 phase 2, the other scene files take bit 10 without bit 7 so too: main.) */
FragmentOutput rc_scene_targets(
    FragmentOutput output,
    float4 albedo,
    float metalness,
    float3 f0,
    float directness,
    bool unlit
)
{
    const bool receiver = unlit && (unlit_enabled & 4u) != 0u;
    if ((unlit_enabled & 1024u) != 0u)
    {
        output.ambient.rgb = output.emission.rgb;
    }
    output.ambient.a = unlit ? 0.0f : dot(f0, btbh_reflectivity_luma);
    output.emission = float4(
        unlit && !receiver ? float3(0.0f, 0.0f, 0.0f) : albedo.rgb * (unlit ? 1.0f : 1.0f - metalness),
        receiver ? 0.75f : unlit ? 1.0f : saturate(directness) * btbh_rc_directness_scale
    );
    return output;
}
#endif

#include "production_surface_detail.hlsli"

// A pane's light at night (surface_wetness.y is its energy): about detail_parameters.y of the panes are lit,
// some storeys of a block more than others, each a warm, neutral or cool white at its own brightness. The light
// factor scales the share: as it falls, the lit panes go out one by one, each keeping its light until it does.
float3 btbh_window_light(float2 cell)
{
    const float energy = surface_wetness.y;
    const float share = detail_parameters.y * btbh_light_factor;
    if (energy <= 0.0f || share <= 0.0f)
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    const float storey = btbh_detail_hash(float2(floor(cell.x * 0.2f), cell.y) + float2(41.0f, 13.0f));
    if (btbh_detail_hash(cell + float2(7.0f, 29.0f)) >= share * (0.3f + 1.4f * storey))
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    const float tone = btbh_detail_hash(cell + float2(53.0f, 3.0f));
    const float3 color = tone < 0.55f
        ? float3(1.0f, 0.62f, 0.32f)
        : (tone < 0.85f ? float3(1.0f, 0.8f, 0.58f) : float3(0.72f, 0.84f, 1.0f));
    return color * energy * (0.5f + 0.5f * btbh_detail_hash(cell + float2(11.0f, 61.0f)));
}

// The facade's street darkening (patterns 3 and 7): faces darken toward the street, 0.8 at the flat world height
// 0 to 1 at a quarter of a render unit up, which grounds buildings on it. One function for both patterns, so
// pattern 7 draws byte for byte as pattern 3 with x and y at 0.
float btbh_street_darkening(float height)
{
    return lerp(0.8f, 1.0f, saturate(height * 4.0f));
}

#if BTBH_LEAN
// RFC 0022 phase 2 (since 0.25.0): apply_surface_detail's albedo from the renderer's baked array
// (production_detail_bake.frag.hlsl: the same functions, each layer a tile of whole periods, each level drawn at its
// own footprint), at the coordinates apply_surface_detail takes: the position times detail_parameters.z, its xz
// (ground, grass, paving), the facade's three planes weighted by the face normal, the glass wall's pane grid (its
// heading snapped to one of 16, as btbh_glass_pane), and the stains' broad lattice. The tints are the full shader's:
// the paving's from its coefficients (quadratic in x), the grass's drift from the broad layer, the street darkening
// and the glass's half as they are. A sample's level is the sampler's (trilinear, with the texture LOD bias as the full
// shader scales its footprint), so the joints, frames and octaves fade as apply_surface_detail's do. No bump, no lit
// windows, no lens glow.
static const float btbh_lean_tile = 8.0f;
static const float btbh_lean_broad_tile = 16.0f;
static const float btbh_lean_cells_layer = 0.0f;
static const float btbh_lean_paving_layer = 1.0f;
static const float btbh_lean_broad_layer = 2.0f;

float4 btbh_lean_detail_sample(float2 tile_position, float layer)
{
    return lean_detail_texture.SampleBias(
        lean_detail_sampler,
        float3(tile_position, layer),
        procedural_controls.w
    );
}

// The paving's tile (8 x 8 cells) varied block by block (v2's ask: at a distance, one tile repeating every 8 cells read
// as a grid across plazas). The bond is a running bond of 2 x 1 slabs, every other row half a slab along, so a straight
// border across the rows cuts half of them through a slab: a block is the tile's 32 whole slabs instead, 8 rows of 4,
// its odd rows a cell to the left of its even ones (an odd row's slabs straddle x = 8k), and its borders run along the
// joints. A hash of the block picks one of the bond's own symmetries, which map every slab onto a whole slab of the
// tile and every joint onto a joint: a mirror along the rows (x), one across them (the rows' order), and an offset of
// 0-7 rows and 0-7 cells along them whose parities match (differ when the rows are mirrored), so that the half-slab
// step between rows stays where it is. A quarter turn is not one (it would stand the slabs across the rows). So each
// block shows the tile's slabs in another order, with no slab cut at its border. The 7 bits come from a light integer
// hash of the block (three multiplies; btbh_detail_hash's first steps), 0 for block (0, 0): the tile as baked there.
// Its level is taken from the continuous position's derivatives (mirrors and offsets don't change it), so a quad
// across a border takes no coarse level.
float4 btbh_lean_paving_sample(float2 cells)
{
    const float row = floor(cells.y);
    const float odd = row - 2.0f * floor(row * 0.5f);
    const float2 block = floor(float2(cells.x + odd, cells.y) * (1.0f / btbh_lean_tile));
    const int2 block_index = (int2)block;
    uint hash = (uint)block_index.x * 0x8da6b343u ^ (uint)block_index.y * 0xd8163841u;
    hash ^= hash >> 15;
    hash *= 0x2c1b3c6du;
    const uint bits = hash >> 25u;
    const float2 flip = float2((bits & 1u) != 0u ? -1.0f : 1.0f, (bits & 2u) != 0u ? -1.0f : 1.0f);
    const uint row_offset = (bits >> 2u) & 7u;
    const uint slab_offset = ((bits >> 4u) & 6u) | ((row_offset + (bits >> 1u)) & 1u);
    const float2 sampled = (cells - block * btbh_lean_tile) * flip + float2((float)slab_offset, (float)row_offset);
    // The sampler's trilinear level at the untransformed position, with the texture LOD bias: 64 texels a cell.
    const float2 position_dx = btbh_position_dx.xz;
    const float2 position_dy = btbh_position_dy.xz;
    const float texels = detail_parameters.z * 64.0f;
    const float level = 0.5f * log2(max(
        max(dot(position_dx, position_dx), dot(position_dy, position_dy)) * (texels * texels),
        1.0e-20f
    )) + procedural_controls.w;
    return lean_detail_texture.SampleLevel(
        lean_detail_sampler,
        float3(sampled / btbh_lean_tile, btbh_lean_paving_layer),
        level
    );
}

void btbh_lean_surface_detail(float3 world_position, inout float4 albedo)
{
    const uint pattern = (uint)(detail_parameters.w + 0.5f);
    if (pattern == 0u || pattern == 6u)
    {
        return;
    }
    if (pattern == 7u)
    {
        albedo.rgb *= btbh_street_darkening(world_position.y);
        return;
    }
    const float x = detail_parameters.x;
    const float3 position = world_position * detail_parameters.z;
    // apply_surface_detail's face normal: the position's derivatives, taken at the top of shade_fragment.
    const float3 face = cross(btbh_position_dx, btbh_position_dy);
    const float face_area = length(face);
    const float3 face_normal = face_area > 0.0f ? face / face_area : float3(0.0f, 1.0f, 0.0f);
    if (pattern == 5u)
    {
        albedo.rgb *= btbh_glass_diffuse;
        const float heading = round(atan2(face_normal.z, face_normal.x) * (8.0f / 3.14159265f))
            * (3.14159265f / 8.0f);
        const float2 across = float2(-sin(heading), cos(heading));
        const float2 pane = float2(dot(world_position.xz, across), world_position.y) * detail_parameters.z;
        // (Sampled on every pixel of the draw, so the sample's derivatives are the quad's; level glass, which has no
        // panes, keeps its half.)
        const float4 panes = btbh_lean_detail_sample(pane / btbh_lean_tile, btbh_lean_cells_layer);
        if (length(face_normal.xz) >= 0.5f)
        {
            // 0.5 (1 + 2 x shade) lerp(0.6, 1, inside): the frames and the frames times the shade.
            const float frames = panes.g * 0.5f + 0.5f;
            const float shaded = panes.b - 0.5f;
            albedo.rgb *= max(frames + x * 2.0f * shaded, 0.0f);
        }
        return;
    }
    const float4 broad = btbh_lean_detail_sample(
        (position.xz * 0.083f + 5.17f) / btbh_lean_broad_tile,
        btbh_lean_broad_layer
    );
    const float stain = broad.r - 0.5f;
    float3 tint;
    if (pattern == 4u)
    {
        const float4 coded = btbh_lean_paving_sample(position.xz);
        const float c0 = coded.r * 0.3f + 0.7f;
        const float c1 = coded.g * 4.5f - 2.75f;
        const float c2 = coded.b * 4.5f - 2.25f;
        const float c3 = coded.a * 2.5f - 1.25f;
        // (1 + x (2 height + stain)) (1 + 2.4 x shade) (1 - 0.26 joint), expanded.
        tint = (c0 + x * (c1 + x * c2) + stain * x * (c0 + x * c3)).xxx;
    }
    else
    {
        float height;
        if (pattern == 3u)
        {
            float3 weights = abs(face_normal);
            weights *= weights;
            weights *= weights;
            weights /= max(weights.x + weights.y + weights.z, 0.0001f);
            height = weights.x * btbh_lean_detail_sample(position.zy / btbh_lean_tile, btbh_lean_cells_layer).r
                + weights.y * btbh_lean_detail_sample(position.xz / btbh_lean_tile, btbh_lean_cells_layer).r
                + weights.z * btbh_lean_detail_sample(position.xy / btbh_lean_tile, btbh_lean_cells_layer).r
                - 0.5f * (weights.x + weights.y + weights.z);
        }
        else
        {
            height = btbh_lean_detail_sample(position.xz / btbh_lean_tile, btbh_lean_cells_layer).r - 0.5f;
        }
        tint = float3(1.0f, 1.0f, 1.0f) + x * (2.0f * height + stain);
        if (pattern == 2u)
        {
            tint *= lerp(
                float3(1.0f, 1.0f, 1.0f) + x * float3(0.35f, 0.1f, -0.55f),
                float3(1.0f, 1.0f, 1.0f) + x * float3(-0.45f, 0.08f, 0.3f),
                broad.g
            );
        }
        else if (pattern == 3u)
        {
            tint *= btbh_street_darkening(world_position.y);
        }
    }
    albedo.rgb *= max(tint, float3(0.0f, 0.0f, 0.0f));
}
#endif

// Procedural surface detail (SurfaceDetail): albedo grain, broad stains and a bump, all from world-space
// noise. Returns the bump as a surface gradient (Mikkelsen) built from screen-space derivatives, so it
// needs no tangent frame. The frame and the triplanar weights use the face normal of the position
// derivatives, not the interpolated vertex normal, which some imported production map instances
// carry nearly in the surface plane. detail_parameters is per draw, so every branch here is uniform
// and the derivatives stay valid; it runs before any discard. Glass adds its lit panes to `emission`.
float3 apply_surface_detail(FragmentInput input, inout float4 albedo, inout float3 emission)
{
    const uint pattern = (uint)(detail_parameters.w + 0.5f);
    if (pattern == 0u)
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    if (pattern == 6u)
    {
        emission += albedo.rgb * (surface_wetness.y * btbh_light_factor) * btbh_lamp_lens_gain;
        return float3(0.0f, 0.0f, 0.0f);
    }
    if (pattern == 7u)
    {
        // The facade's weather (RFC 0009): pattern 3 with x and y at 0, without the noise. There its tint is
        // exactly 1 times the darkening and its bump 0; apply_surface_wetness wets both alike.
        albedo.rgb *= btbh_street_darkening(input.world_position.y);
        return float3(0.0f, 0.0f, 0.0f);
    }
    const float3 position = input.world_position * detail_parameters.z;
    // The texture LOD bias scales the footprint the same way, so the slabs, joints and grain fade for
    // the output's pixels rather than the render's while the temporal upscaler runs.
    const float footprint = max(length(ddx(position)), length(ddy(position)))
        * exp2(procedural_controls.w);
    const float3 position_dx = ddx(input.world_position);
    const float3 position_dy = ddy(input.world_position);
    const float3 face = cross(position_dx, position_dy);
    const float face_area = length(face);
    const float3 face_normal = face_area > 0.0f ? face / face_area : float3(0.0f, 1.0f, 0.0f);
    if (pattern == 5u)
    {
        // Flat panes take no bump: each a shade apart (blinds, curtains, what lies behind it) within darker
        // frames, and at night some lit from inside.
        albedo.rgb *= btbh_glass_diffuse;
        float2 cell;
        float inside;
        if (btbh_glass_pane(input.world_position, face_normal, footprint, cell, inside))
        {
            const float shade = btbh_detail_hash(cell + float2(17.0f, 5.0f)) - 0.5f;
            albedo.rgb *= max(
                (1.0f + detail_parameters.x * 2.0f * shade) * lerp(0.6f, 1.0f, inside),
                0.0f
            );
            emission += btbh_window_light(cell) * inside;
        }
        return float3(0.0f, 0.0f, 0.0f);
    }
    float height;
    float slab_shade = 0.0f;
    float joint = 0.0f;
    if (pattern == 3u)
    {
        float3 weights = abs(face_normal);
        weights *= weights;
        weights *= weights;
        weights /= max(weights.x + weights.y + weights.z, 0.0001f);
        height = weights.x * btbh_detail_fbm(position.zy, footprint)
            + weights.y * btbh_detail_fbm(position.xz, footprint)
            + weights.z * btbh_detail_fbm(position.xy, footprint);
    }
    else if (pattern == 4u)
    {
        // Slabs narrower than about three pixels fade into the plain grain, so far growth stages
        // do not shimmer.
        const float slab = btbh_paving_slab(position.xz, footprint, slab_shade);
        const float visible = saturate((0.34f - footprint) * 5.0f);
        slab_shade *= visible;
        joint = (1.0f - slab) * visible;
        height = btbh_detail_fbm(position.xz * 2.5f, footprint * 2.5f) * 0.35f - joint;
    }
    else
    {
        height = btbh_detail_fbm(position.xz, footprint);
    }
    // Broad stains a dozen cells wide never alias, so they stay at any distance (far growth stages
    // keep only these).
    const float stain = btbh_detail_noise(position.xz * 0.083f + 5.17f) - 0.5f;
    float3 tint = float3(1.0f, 1.0f, 1.0f) + detail_parameters.x * (2.0f * height + 1.0f * stain);
    if (pattern == 2u)
    {
        const float drift = saturate(btbh_detail_noise(position.xz * 0.041f + 11.3f) * 1.4f - 0.2f);
        tint *= lerp(
            float3(1.0f, 1.0f, 1.0f) + detail_parameters.x * float3(0.35f, 0.1f, -0.55f),
            float3(1.0f, 1.0f, 1.0f) + detail_parameters.x * float3(-0.45f, 0.08f, 0.3f),
            drift
        );
    }
    else if (pattern == 3u)
    {
        tint *= btbh_street_darkening(input.world_position.y);
    }
    else if (pattern == 4u)
    {
        // Each slab a shade apart; dirt settles in the joints.
        tint *= (1.0f + detail_parameters.x * 2.4f * slab_shade) * (1.0f - 0.26f * joint);
    }
    albedo.rgb *= max(tint, float3(0.0f, 0.0f, 0.0f));

    // Wet streets and walls (surface_wetness.x) show their grain up to 3.5 times as strongly, so the
    // light catches it; lawns keep theirs.
    const float wet_bump = pattern == 2u ? 1.0f : 1.0f + 2.5f * saturate(surface_wetness.x);
    const float bump = height * detail_parameters.y * wet_bump;
    // With the face normal the determinant is the pixel footprint area itself.
    const float3 r1 = cross(position_dy, face_normal);
    const float3 r2 = cross(face_normal, position_dx);
    // (Before the per-pixel return below, so every lane of the quad takes part.)
    const float bump_dx = ddx(bump);
    const float bump_dy = ddy(bump);
    if (face_area < 0.000000000001f)
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    return (bump_dx * r1 + bump_dy * r2) / face_area;
}

// Rain (surface_wetness.z, 0 dry ... 1 a downpour) on wet level ground (the ground and paving details): in each
// cell of two offset world grids a drop lands at its own spot and moment, then again elsewhere in the cell, and
// sends out a ring that widens and fades. Puddles ripple fully, the wet street between them at a third, so lamps
// and reflections waver in them. Returns the rings' surface gradient, as the detail's; rings thinner than about a
// pixel fade out, so far streets do not shimmer. surface_time drives it (it runs on while the game pauses, as the
// water does).
static const float btbh_rain_cells = 3.0f;
static const float btbh_rain_rate = 0.9f;
static const float btbh_rain_ring_radius = 0.45f;
static const float btbh_rain_ring_width = 0.12f;
static const float btbh_rain_tilt = 0.09f;

float3 btbh_rain_ripples(FragmentInput input)
{
    const float rain = saturate(surface_wetness.z) * saturate(surface_wetness.x * 2.0f);
    const uint pattern = (uint)(detail_parameters.w + 0.5f);
    if (rain <= 0.0f || (pattern != 1u && pattern != 4u))
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    const float3 position_dx = ddx(input.world_position);
    const float3 position_dy = ddy(input.world_position);
    const float3 face = cross(position_dx, position_dy);
    const float face_area = length(face);
    const float level = face_area > 0.0f ? abs(face.y) / face_area : 0.0f;
    const float footprint = max(length(position_dx.xz), length(position_dy.xz)) * btbh_rain_cells;
    const float visible = saturate((0.25f - footprint) * 8.0f) * saturate((level - 0.8f) * 10.0f);
    if (visible <= 0.0f)
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    const float puddle = smoothstep(
        0.42f,
        0.68f,
        btbh_detail_noise(input.world_position.xz * 0.35f + 3.1f)
    );
    float2 slope = float2(0.0f, 0.0f);
    [unroll]
    for (int layer = 0; layer < 2; ++layer)
    {
        const float2 grid = input.world_position.xz * btbh_rain_cells + float2(0.5f, 0.37f) * (float)layer;
        const float2 cell = floor(grid);
        const float cycle_time = surface_time * btbh_rain_rate
            + btbh_detail_hash(cell + float2(41.0f, 17.0f + 5.0f * (float)layer));
        const float cycle = floor(cycle_time);
        const float t = cycle_time - cycle;
        const float2 drop_cell = cell + float2(cycle * 17.0f, cycle * 31.0f);
        const float2 spot = float2(
            btbh_detail_hash(drop_cell + float2(13.0f + 7.0f * (float)layer, 3.0f)),
            btbh_detail_hash(drop_cell + float2(5.0f, 29.0f + 11.0f * (float)layer))
        ) * 0.6f + 0.2f;
        const float2 offset = grid - cell - spot;
        const float distance = length(offset);
        const float x = (distance - t * btbh_rain_ring_radius) / btbh_rain_ring_width;
        const float fade = (1.0f - t) * (1.0f - t);
        // The ring's height falls off as a Gaussian around its radius; this is its slope across it.
        const float across = -2.0f * x * exp(-x * x) * fade;
        slope += distance > 0.0001f ? offset / distance * across : float2(0.0f, 0.0f);
    }
    const float strength = rain * lerp(0.35f, 1.0f, puddle) * visible * btbh_rain_tilt / btbh_rain_ring_width;
    return float3(slope.x, 0.0f, slope.y) * strength;
}

// Wet ground (surface_wetness.x, the game's city at night): the ground and paving details turn glossy and a
// shade darker, in soft puddles a few render units across more than between them, so lights glint on the
// street. Only level faces get wet: the face normal from the position's derivatives, as the surface detail
// takes it (the interpolated normal does not say which way the ground faces). The facade's (patterns 3 and 7)
// steep faces turn a shade darker and semi-gloss instead. Returns the wet roughness.
#if BTBH_CEL
// RFC 0036's decision 24 (0.45.0): the share of the surface the wetness took (its roughness's lerp weight), which keeps
// its GGX lobe under the cel look's hard highlight (btbh_cel_light); 0 dry.
static float btbh_cel_wet = 0.0f;
#endif
float apply_surface_wetness(
    FragmentInput input,
    inout float4 albedo,
    float roughness
)
{
    // (RFC 0022 phase 2: the lean tier takes it too, since 0.25.0.)
    const float wetness = saturate(surface_wetness.x);
    const uint pattern = (uint)(detail_parameters.w + 0.5f);
    // (0.50.0: BTBHGPUSceneWetGround's darkening and mirror limit hold on level ground however wet it is.)
    const bool ground = (pattern == 1u || pattern == 4u) &&
        (wetness > 0.0f || surface_wetness.w > 0.0f || cloud_shape.w > 0.0f || lamp_controls.w > 0.0f);
    const bool wall = wetness > 0.0f && (pattern == 3u || pattern == 7u);
    if (!ground && !wall)
    {
        return roughness;
    }
    // (Runs after the alpha cut-off: the position's derivatives were taken at the top of shade_fragment.)
    const float3 face = cross(btbh_position_dx, btbh_position_dy);
    const float face_area = length(face);
    const float level = face_area > 0.0f ? abs(face.y) / face_area : 0.0f;
    if (wall)
    {
        // Walls darken a little and turn semi-gloss, the steep faces most.
        const float wall_wet = wetness * 0.5f * (1.0f - level);
        albedo.rgb *= lerp(1.0f, 0.85f, wall_wet);
#if BTBH_CEL
        btbh_cel_wet = wall_wet;
#endif
        return lerp(roughness, 0.3f, wall_wet);
    }
    const float up = saturate((level - 0.6f) * 2.5f);
    const float puddle = smoothstep(
        0.42f,
        0.68f,
        btbh_detail_noise(input.world_position.xz * 0.35f + 3.1f)
    );
    const float wet = wetness * up * lerp(0.6f, 1.0f, puddle);
    albedo.rgb *= lerp(1.0f, 0.7f, wet);
    // 0.50.0: the ground's own darkening, then the puddles' on top of it; neither changes the gloss. The dark water has a
    // narrower edge than the gloss: over the gloss's own it reads as a cloud's shadow.
    const float water = smoothstep(0.5f, 0.75f, puddle);
    albedo.rgb *= (1.0f - up * cloud_shape.w) * (1.0f - up * water * lamp_controls.w);
    // (The limit eases in from the slope the wet starts at: at up 0 it is as good as none.)
    btbh_mirror_limit = surface_wetness.w > 0.0f && up > 0.0f ? surface_wetness.w / (up * up) : 0.0f;
#if BTBH_CEL
    btbh_cel_wet = wet;
#endif
    return lerp(roughness, lerp(0.22f, 0.06f, puddle), wet);
}

#if !BTBH_LEAN
// RFC 0008: the batch's world detail, after the first set's samples and before apply_surface (so derivatives are
// valid, and a surface variant that replaces the albedo, normal or ORM, as water does, wins). Taken only when
// world_detail_mode.x isn't 0, a uniform: a batch without a detail fetches nothing. It multiplies the albedo,
// the occlusion and the roughness, and returns the surface gradient its normal map adds (added with the
// procedural detail's).
float3 apply_world_detail(FragmentInput input, float lod_bias, inout float4 albedo, inout float3 orm)
{
    const float3 position = input.world_position;
    const BTBHWorldDetailFrame frame = btbh_world_detail_frame(
        position,
        cross(ddx(position), ddy(position)),
        input.world_normal,
        camera_position.xyz - position,
        world_detail_controls.w,
        world_detail_tiles
    );
    const float2 coordinate = btbh_world_detail_coordinate(
        frame,
        btbh_world_detail_offset(input.instance_custom, world_detail_mode.y)
    );
    const uint maps = world_detail_mode.x;
    if ((maps & btbh_world_detail_map_orm) != 0u)
    {
        const float3 detail_orm = world_detail_orm_texture.SampleBias(
            world_detail_orm_sampler,
            coordinate,
            lod_bias
        ).rgb;
        orm.r *= detail_orm.r;
        orm.g *= detail_orm.g * world_detail_controls.z;
        if ((maps & btbh_world_detail_map_albedo_in_orm_blue) != 0u)
        {
            albedo.rgb *= detail_orm.b * world_detail_controls.x;
        }
    }
    if ((maps & btbh_world_detail_map_albedo) != 0u)
    {
        albedo.rgb *= world_detail_albedo_texture.SampleBias(
            world_detail_albedo_sampler,
            coordinate,
            lod_bias
        ).rgb * world_detail_controls.x;
    }
    float3 gradient = float3(0.0f, 0.0f, 0.0f);
    if ((maps & btbh_world_detail_map_normal) != 0u)
    {
        const float2 tilt = (world_detail_normal_texture.SampleBias(
            world_detail_normal_sampler,
            coordinate,
            lod_bias
        ).xy * 2.0f - 1.0f) * world_detail_controls.y;
        gradient = btbh_world_detail_gradient(frame, tilt);
    }
    return gradient;
}

// RFC 0009: the batch's world-detail table, taken instead of apply_world_detail when world_detail_mode.x has 16 (a
// uniform). The triangle's index (flat, from its vertices' joint slots) picks an entry: its tiles, scales, angle
// and two layers of one array, packed (the grey albedo in the ORM's blue). The frame, the seed's offset and the
// coordinate are apply_world_detail's, and so is the arithmetic: one entry draws to the bit as a packed detail
// with the same maps and floats. Every pixel samples both layers; an index at or past the count, or a layer of
// 255, swaps that map's change for none with a select, not a branch. Branching on the flat index instead (the same
// over a triangle) to skip a triangle without a detail was measured and isn't kept: on a frame of 2,000 instanced
// draws it saved under 0.011 ms with 85 % of the triangles on 255 and cost 0.018-0.035 ms where every triangle
// samples (RFC 0009, phase 2 notes).
float3 apply_world_detail_table(FragmentInput input, float lod_bias, inout float4 albedo, inout float3 orm)
{
    const uint index = btbh_world_detail_table_unpack(input.animated_model);
    const uint slot = btbh_world_detail_table_slot(index);
    const float4 tiles = world_detail_table_tiles[slot];
    const float4 controls = world_detail_table_controls[slot];
    const uint4 layers = world_detail_table_layers[slot];
    const float3 position = input.world_position;
    const BTBHWorldDetailFrame frame = btbh_world_detail_frame(
        position,
        cross(ddx(position), ddy(position)),
        input.world_normal,
        camera_position.xyz - position,
        controls.w,
        tiles
    );
    const float2 coordinate = btbh_world_detail_coordinate(
        frame,
        btbh_world_detail_offset(input.instance_custom, world_detail_mode.y)
    );
    const bool orm_on = btbh_world_detail_table_applies(index, world_detail_table_count.x, layers.y);
    const bool normal_on = btbh_world_detail_table_applies(index, world_detail_table_count.x, layers.x);
    const float3 detail_orm = world_detail_maps.SampleBias(
        world_detail_maps_sampler,
        float3(coordinate, (float)layers.y),
        lod_bias
    ).rgb;
    orm.r *= orm_on ? detail_orm.r : 1.0f;
    orm.g *= orm_on ? detail_orm.g * controls.z : 1.0f;
    albedo.rgb *= orm_on ? detail_orm.b * controls.x : 1.0f;
    const float2 tilt = (world_detail_maps.SampleBias(
        world_detail_maps_sampler,
        float3(coordinate, (float)layers.x),
        lod_bias
    ).xy * 2.0f - 1.0f) * controls.y;
    return normal_on ? btbh_world_detail_gradient(frame, tilt) : float3(0.0f, 0.0f, 0.0f);
}
#endif

#if BTBH_COVER
// RFC 0020: the cover's layer `layer` (0 or 1) laid by facing (production_cover.hlsli; btbh_gpu.h's "What a layer
// does"), after the normal is composed and turned to the side seen and before F0 is taken. vertex_normal: the vertex
// normal turned the same way. Runs after the discard: its only derivatives are btbh_position_dx and _dy, taken at the
// top of shade_fragment. see_through: the batch is drawn in the transparent pass (its alpha rises to the cover's).
void apply_cover(
    FragmentInput input,
    uint layer,
    bool see_through,
    float3 vertex_normal,
    inout float4 albedo,
    inout float3 emission,
    inout float3 normal,
    inout float occlusion,
    inout float roughness,
    inout float metalness
)
{
    float4 color_roughness = cover_color_roughness[layer];
    if ((cover_pattern[layer].y & btbh_cover_flag_tint) != 0u)
    {
        // 0.19.1: the batch's colour factor (its albedo bytes, the material colour the vertex shader multiplies by).
        const uint tint = world_detail_mode.w;
        color_roughness.rgb *= float3(tint & 0xffu, (tint >> 8u) & 0xffu, (tint >> 16u) & 0xffu) / 255.0f;
    }
    const float4 facing = cover_facing[layer];
    const float4 relief = cover_relief[layer];
    const uint pattern = cover_pattern[layer].x;
    const uint flags = cover_pattern[layer].y;
    const float3 facing_normal = stable_normalize(lerp(vertex_normal, normal, relief.y), vertex_normal);
    const float slope = acos(clamp(facing_normal.y, -1.0f, 1.0f));
    // Past the farthest the cover reaches (the noise at its most) it lays nothing: such a face (a wall under a roof's
    // snow) is left as it is, and no noise is worked out.
    [branch]
    if (slope >= facing.x + facing.z)
    {
        if ((flags & btbh_cover_flag_debug) != 0u)
        {
            albedo.rgb = float3(0.0f, 0.0f, 0.0f);
            emission = float3(0.0f, 0.0f, 0.0f);
        }
        return;
    }
    float noise = 0.0f;
    float spread = 0.0f;
    float2 gradient1 = float2(0.0f, 0.0f);
    float2 gradient2 = float2(0.0f, 0.0f);
    [branch]
    if (facing.z > 0.0f)
    {
        // The first octave's cells per pixel (at the output's pixels while the temporal upscaler runs, as the surface
        // detail takes them).
        const float footprint = facing.w *
            max(length(btbh_position_dx.xz), length(btbh_position_dy.xz)) * exp2(procedural_controls.w);
        noise = btbh_cover_noise(
            input.world_position.xz * facing.w,
            footprint,
            (flags & btbh_cover_flag_coarse) != 0u,
            gradient1,
            gradient2,
            spread
        );
    }
    // Where the noise is finer than a pixel the edge is averaged over what it lost (a far roof as patchy as a near
    // one, not solid).
    const float c = btbh_cover_edge(
        pattern,
        (facing.x + facing.z * noise - slope) * facing.y,
        facing.z * facing.y * spread
    );
    float3 cover_normal = vertex_normal;
    [branch]
    if (relief.x > 0.0f)
    {
        const float2 tilt = pattern == btbh_cover_pattern_snow
            ? gradient1 * 0.5f
            : (pattern == btbh_cover_pattern_sand ? gradient2 * 0.35f : (gradient1 + gradient2) * 0.6f);
        const float3 gradient = float3(tilt.x, 0.0f, tilt.y) * relief.x;
        cover_normal = stable_normalize(
            vertex_normal - (gradient - vertex_normal * dot(vertex_normal, gradient)),
            vertex_normal
        );
    }
    float cover_roughness = color_roughness.w;
#if BTBH_CEL
    float cover_wet = 0.0f;
#endif
    if (pattern == btbh_cover_pattern_mud && facing.z > 0.0f)
    {
        // Puddles where the noise is low (their share where it is finer than a pixel), glossier when the streets are
        // wet. Without noise (edge_noise_degrees 0) there are none.
        const float puddle = btbh_cover_puddle(noise, spread);
        cover_roughness = lerp(cover_roughness, 0.12f, puddle * (0.5f + 0.5f * saturate(surface_wetness.x)));
#if BTBH_CEL
        cover_wet = puddle * (0.5f + 0.5f * saturate(surface_wetness.x));
#endif
    }
    albedo.rgb = lerp(albedo.rgb, color_roughness.rgb * (1.0f + btbh_cover_grain(pattern) * noise), c);
    if (see_through)
    {
        albedo.a = max(albedo.a, c);
    }
    normal = stable_normalize(lerp(normal, cover_normal, c), normal);
    roughness = lerp(roughness, cover_roughness, c);
#if BTBH_CEL
    // RFC 0036's decision 24: the wet share follows the roughness: the street's wetness goes under the cover as its
    // roughness does, and MUD's puddles are wet (the share of the cover's roughness they took). The two shares add up
    // to the wet roughnesses' lerp weight in the blend.
    btbh_cel_wet = lerp(btbh_cel_wet, cover_wet, c);
#endif
    metalness = lerp(metalness, 0.0f, c);
    occlusion = lerp(occlusion, 1.0f, c);
    btbh_cover_glass_keep = 1.0f - c;
    if ((flags & btbh_cover_flag_debug) != 0u)
    {
        // BTBH_DEBUG_COVER=1: c in place of the colour (the first layer red, the second green).
        albedo.rgb = float3(0.0f, 0.0f, 0.0f);
        emission = layer == 0u ? float3(c, 0.0f, 0.0f) : float3(0.0f, c, 0.0f);
    }
}
#endif

#if BTBH_CEL
// RFC 0036 phase 1 (since 0.44.0): the cel look, for a draw with unlit_enabled bit 11 (btbh_gpu_scene_batch_cel: the
// opaque pass's lit draws of surface NONE, GLITTER_STATIC, DISSOLVE, SHATTER, GLITTER and RIM without
// BTBH_GPU_SCENE_BATCH_NO_CEL, a water flow, or a glass or lamp-lens detail) with slot 3's cel words. shade_fragment's
// work up to the view is shared; from there btbh_cel_shade draws the lit path's light in the look's terms, and the lit
// path after the branch is untouched. src/gpu/btbh_gpu_cel.h has the band's and the steps' arithmetic for the tests.
static const uint btbh_cel_draw_bit = 2048u;
// (0.45.0, decision 25: with bit 11 only) BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL: the band normal is the face's.
static const uint btbh_cel_face_normal_bit = 4096u;
static const uint btbh_cel_bands = 1u;
static const uint btbh_cel_hard_shadows = 2u;
static const uint btbh_cel_shadow_tint = 4u;
static const uint btbh_cel_specular = 8u;
static const uint btbh_cel_ambient = 16u;
static const uint btbh_cel_rim = 64u;
// BTBH_GPU_SCENE_SURFACE_RIM, whose batches keep their own rim instead of the look's.
static const uint btbh_cel_surface_rim = 7u;

// An edge of half-width w (above 0) round the threshold t, for x in 0..1, its ends kept inside 0..1: a threshold at 0
// (or 1), or within w of it, leaves x = 0 wholly below the edge (x = 1 wholly above), not at its middle
// (btbh_gpu_cel.h's btbh_cel_edge).
float btbh_cel_edge(float t, float w, float x)
{
    return smoothstep(max(t - w, 0.0f), min(t + w, 1.0f), x);
}

// The band at x (N.L times what the light keeps inside the band): the first shade below the first threshold, the second
// between, the third above the second threshold, each edge a btbh_cel_edge of half-width cel_bands.z. position: 0 in
// the darkest band, 1 in the lit one (btbh_gpu_cel.h's btbh_cel_band).
float btbh_cel_band(float x, out float position)
{
    const float w = cel_bands.z;
    const float first = btbh_cel_edge(cel_bands.x, w, x);
    const float second = btbh_cel_edge(cel_bands.y, w, x);
    position = 0.5f * (first + second);
    return cel_shades.x + (cel_shades.y - cel_shades.x) * first + (cel_shades.z - cel_shades.y) * second;
}

// An occlusion in cel_ambient.z levels: 0 as it is, 1 none (every occlusion reads 1), else the nearest of 1/n .. 1,
// the darkest floored at 1/n, so only an occlusion of 0 reads 0 (btbh_gpu_cel.h's btbh_cel_steps and btbh_cel_level).
float btbh_cel_steps(float value)
{
    const float steps = cel_ambient.z;
    if (steps <= 0.0f)
    {
        return value;
    }
    if (steps < 1.5f)
    {
        return 1.0f;
    }
    const float clamped = saturate(value);
    return clamped > 0.0f ? max(floor(clamped * steps + 0.5f), 1.0f) / steps : 0.0f;
}

// The GGX lobe evaluate_directional_light draws (its specular, with what the light keeps inside the band).
float3 btbh_cel_ggx(
    float normal_dot_light,
    float normal_dot_view,
    float normal_dot_half,
    float light_dot_half,
    float alpha,
    float3 f0,
    float band_visibility,
    float3 radiance
)
{
    const float distribution = distribution_ggx(normal_dot_half, alpha);
    const float geometry = geometry_ggx(normal_dot_light, normal_dot_view, alpha);
    const float f90 = saturate(50.0f * f0.g);
    const float3 fresnel = f0 + (f90 - f0) * schlick_fresnel(light_dot_half);
    return normal_dot_light * distribution * fresnel * geometry * legacy_default_light_specular * band_visibility *
        radiance;
}

// One light's diffuse and specular in the look's terms. The diffuse: BANDS, the diffuse colour times the band of
// N.L x band_visibility at the band's normal (Disney's retro-reflection terms dropped); else
// evaluate_directional_light's. The specular: SPECULAR, specular_strength x F0 where the GGX lobe over its peak passes
// the threshold, times the light's band position (no highlight where the light doesn't reach), and since 0.45.0
// (decision 24) times the lobe's peak over the knee's, min(1, cel_options.x / alpha^2), so a rough surface's is
// fainter, and toward the GGX lobe by the surface's wet share (btbh_cel_wet), so a wet street keeps its sheen at any
// strength; else evaluate_directional_light's lobe. band_visibility:
// what the light keeps inside the band (the sun's shadow, particles and clouds); visibility: outside it (a falloff, the
// spot's or the fill's shadow). position: the band position (without BANDS, saturate(N.L) x band_visibility); with
// keep_position whatever the light's energy (at 0 too), so SHADOW_TINT, which follows the sun's, doesn't jump when the
// sun fades out (RFC 0036's decision 22); without it 0 at energy 0, as no other light's position is read then.
void btbh_cel_light(
    float3 light_direction,
    float light_energy,
    float3 light_color,
    float3 albedo,
    float3 normal,
    float3 band_normal,
    float3 view,
    float roughness,
    float metalness,
    float3 f0,
    float band_visibility,
    float visibility,
    bool keep_position,
    out float3 diffuse,
    out float3 specular,
    out float position
)
{
    diffuse = 0.0f;
    specular = 0.0f;
    position = 0.0f;
    if (light_energy <= 0.0f && !keep_position)
    {
        return;
    }
    const uint flags = cel_flags.x;
    const float3 light = stable_normalize(-light_direction, float3(0.0f, 1.0f, 0.0f));
    const float normal_dot_light = dot(normal, light);
    // The band position first, the energy's test after it.
    float band = 0.0f;
    [branch]
    if ((flags & btbh_cel_bands) != 0u)
    {
        band = btbh_cel_band(saturate(dot(band_normal, light)) * band_visibility, position);
    }
    else
    {
        position = saturate(normal_dot_light) * band_visibility;
    }
    if (light_energy <= 0.0f)
    {
        return;
    }
    const float3 radiance = light_color * (light_energy * visibility);
    const float3 half_direction = stable_normalize(view + light, normal);
    const float normal_dot_view = max(dot(normal, view), 0.0001f);
    const float light_dot_half = max(dot(light, half_direction), 0.0f);
    const float normal_dot_half = max(dot(normal, half_direction), 0.0f);
    const float clamped_roughness = max(roughness, 0.02f);
    const float alpha = clamped_roughness * clamped_roughness;
    [branch]
    if ((flags & btbh_cel_bands) != 0u)
    {
        diffuse = albedo * (1.0f - metalness) * inverse_pi * band * radiance;
    }
    else
    {
        if (normal_dot_light > 0.0f)
        {
            const float fd90_minus_one = 2.0f * light_dot_half * light_dot_half * roughness - 0.5f;
            const float fd_view = 1.0f + fd90_minus_one * schlick_fresnel(normal_dot_view);
            const float fd_light = 1.0f + fd90_minus_one * schlick_fresnel(normal_dot_light);
            diffuse = albedo * (1.0f - metalness) * inverse_pi * fd_view * fd_light * normal_dot_light *
                band_visibility * radiance;
        }
    }
    [branch]
    if ((flags & btbh_cel_specular) != 0u)
    {
        // The GGX distribution over its peak: (a^2 / ((N.H)^2 (a^2 - 1) + 1))^2, 1 at the centre; its peak, 1 / a^2
        // (over pi), over the knee's: exactly 1 up to the knee (a compare, not the divide, which may be approximate
        // under fast math or Vulkan's 2.5 ulp: the frame of 0.44.0 there to the bit). The ratio is taken first so the
        // choice is a select: with the divide in it the ternary short-circuits into a branch.
        const float alpha_squared = alpha * alpha;
        const float lobe = alpha_squared / (normal_dot_half * normal_dot_half * (alpha_squared - 1.0f) + 1.0f);
        const float ratio = cel_options.x / alpha_squared;
        const float peak = alpha_squared <= cel_options.x ? 1.0f : ratio;
        specular = f0 * (cel_tint.w * peak * btbh_cel_edge(cel_shades.w, cel_bands.z, lobe * lobe) * position) *
            radiance;
        [branch]
        if (btbh_cel_wet > 0.0f && normal_dot_light > 0.0f)
        {
            specular = lerp(
                specular,
                btbh_cel_ggx(normal_dot_light, normal_dot_view, normal_dot_half, light_dot_half, alpha, f0,
                    band_visibility, radiance),
                btbh_cel_wet
            );
        }
    }
    else if (normal_dot_light > 0.0f)
    {
        specular = btbh_cel_ggx(normal_dot_light, normal_dot_view, normal_dot_half, light_dot_half, alpha, f0,
            band_visibility, radiance);
    }
}

// The lit path's light with the look (shade_fragment's, from the view on): the ambient (AMBIENT's flat sky and scaled
// reflection, AO_STEPS' occlusion), the sun (its visibility through HARD_SHADOWS' threshold, inside the band, with
// SPOT_OCCLUDER_SUN_ONLY the occluder's share too), the fill, the spot and the lamps through btbh_cel_light,
// SHADOW_TINT on the diffuse light (ambient, sun, fill), RIM's light on the albedo, then the point lights, emission and
// the outputs
// as shade_fragment's. The radiance cascades' bounce is the resolve's, added after, unbanded.
FragmentOutput btbh_cel_shade(
    FragmentInput input,
    float4 albedo_sample,
    float3 emission,
    float3 normal,
    float3 shadow_normal,
    float3 shadow_face_normal,
    float occlusion,
    float roughness,
    float metalness,
    float3 f0,
    float3 view
)
{
    const uint flags = cel_flags.x;
    // The band's normal: the interpolated one (normal_detail 0) to the shading one (1), so a normal map's detail
    // doesn't fray a band's edge; with BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL (decision 25) the face's own, from
    // the position's derivatives taken at the top of shade_fragment, on the interpolated normal's side.
    float3 band_normal;
    [branch]
    if ((unlit_enabled & btbh_cel_face_normal_bit) != 0u)
    {
        // (The cross product's squared length goes with a pixel's width in the world to the fourth power: about 1e-10
        // for 0.0036 units. stable_normalize's 1e-8 fell back to the interpolated normal on ground nearer than about
        // 11 units at 1080p; only a face without an area falls back here.)
        const float3 face_cross = cross(btbh_position_dx, btbh_position_dy);
        const float face_length_squared = dot(face_cross, face_cross);
        const float3 face = face_length_squared > 1e-30f ? face_cross * rsqrt(face_length_squared) : shadow_normal;
        band_normal = dot(face, shadow_normal) < 0.0f ? -face : face;
    }
    else
    {
        band_normal = stable_normalize(lerp(shadow_normal, normal, cel_bands.w), normal);
    }
    const float material_occlusion = btbh_cel_steps(occlusion);
    const float normal_dot_view = max(dot(normal, view), 0.0001f);
    float3 irradiance;
    float3 radiance;
    if (procedural_controls.y > 0.5f)
    {
        const float3 reflection = reflect(-view, normal);
        [branch]
        if ((flags & btbh_cel_ambient) != 0u)
        {
            // The sky's light toward its direction-free average (the SH's first term) as ambient_gradient goes to 0.
            irradiance = lerp(
                max(irradiance_sh[0].rgb * 0.2820948f, 0.0f),
                evaluate_irradiance_sh(band_normal),
                cel_ambient.x
            );
        }
        else
        {
            irradiance = evaluate_irradiance_sh(normal);
        }
        radiance = lerp(
            sample_procedural_sky(reflection),
            evaluate_irradiance_sh(reflection),
            roughness * roughness
        );
        irradiance *= ambient_color_energy.w * material_occlusion;
        radiance *= btbh_cel_steps(specular_occlusion(normal_dot_view, material_occlusion, roughness));
        if ((flags & btbh_cel_ambient) != 0u)
        {
            radiance *= cel_ambient.y;
        }
    }
    else
    {
        irradiance = ambient_color_energy.rgb * ambient_color_energy.w * material_occlusion;
        radiance = 0.0f;
    }
    float3 ambient_diffuse_lighting;
    float3 ambient_specular_lighting;
    evaluate_ambient_multiscattering(
        irradiance,
        radiance,
        albedo_sample.rgb,
        metalness,
        roughness,
        f0,
        normal_dot_view,
        ambient_diffuse_lighting,
        ambient_specular_lighting
    );
    ambient_specular_lighting *= btbh_mirror_keep(ambient_specular_lighting, irradiance);
#if BTBH_DIRECTIONAL_SHADOWS
    const float spot_shadow_visibility = spot_visibility(input.world_position, normal);
    const float spot_occluder = spot_occluder_share(input.world_position, spot_shadow_visibility);
    // (BTBHGPUSceneLighting.spot_occluder_ambient_share, as shade_fragment's.)
    const float spot_occluder_ambient_keep = 1.0f - spot_occluder *
        (secondary_directional_shadow_controls.w * (float)(spot_occluder_mode() & 1u));
    ambient_diffuse_lighting *= spot_occluder_ambient_keep;
    ambient_specular_lighting *= spot_occluder_ambient_keep;
    const bool spot_occluder_sun_only = (spot_occluder_mode() & 1u) != 0u;
    float sun_visibility = 0.0f;
    [branch]
    if (directional_shadow_controls.z < 0.5f ||
        min(dot(normal, directional_direction_energy.xyz), dot(band_normal, directional_direction_energy.xyz)) < 0.0f)
    {
        sun_visibility = primary_directional_visibility(
            input.world_position,
            shadow_normal,
            shadow_face_normal,
            false
        );
    }
    [branch]
    if (directional_shadow_controls.w > 0.5f)
    {
        sun_visibility *= btbh_particle_transmittance(
            particle_transmittance_texture,
            particle_transmittance_sampler,
            directional_shadow_view_projection,
            input.world_position
        );
    }
    sun_visibility *= btbh_cloud_light(input.world_position);
#else
    const float spot_shadow_visibility = 1.0f;
    const float spot_occluder = 0.0f;
    const bool spot_occluder_sun_only = false;
    float sun_visibility = btbh_cloud_light(input.world_position);
#endif
    [branch]
    if ((flags & btbh_cel_hard_shadows) != 0u)
    {
        sun_visibility = smoothstep(0.5f - cel_bands.z, 0.5f + cel_bands.z, sun_visibility);
    }
    // SPOT_OCCLUDER_SUN_ONLY: the occluder's share inside the sun's band, so its shadow bands as the sun's own.
    const float sun_band_visibility = spot_occluder_sun_only ? sun_visibility * (1.0f - spot_occluder) : sun_visibility;
    float3 sun_diffuse;
    float3 sun_specular;
    float sun_position;
    btbh_cel_light(
        directional_direction_energy.xyz,
        directional_direction_energy.w,
        directional_color.rgb,
        albedo_sample.rgb,
        normal,
        band_normal,
        view,
        roughness,
        metalness,
        f0,
        sun_band_visibility,
        1.0f,
        (flags & btbh_cel_shadow_tint) != 0u,
        sun_diffuse,
        sun_specular,
        sun_position
    );
    // (0.50.0, BTBHGPUSceneWetGround.mirror_limit: against the light the band leaves a matt white surface.)
    sun_specular *= btbh_mirror_keep(
        sun_specular,
        directional_color.rgb * (directional_direction_energy.w * inverse_pi * sun_position)
    );
    float3 fill_diffuse;
    float3 fill_specular;
    float fill_position;
    btbh_cel_light(
        secondary_directional_direction_energy.xyz,
        secondary_directional_direction_energy.w,
        secondary_directional_color.rgb,
        albedo_sample.rgb,
        normal,
        band_normal,
        view,
        roughness,
        metalness,
        f0,
        1.0f,
#if BTBH_DIRECTIONAL_SHADOWS
        secondary_directional_visibility(input.world_position, normal),
#else
        1.0f,
#endif
        false,
        fill_diffuse,
        fill_specular,
        fill_position
    );
    fill_specular *= btbh_mirror_keep(
        fill_specular,
        secondary_directional_color.rgb * (secondary_directional_direction_energy.w * inverse_pi * fill_position)
    );
    // SHADOW_TINT: the diffuse light toward the tint in the sun's darkest band.
    const float3 tint = (flags & btbh_cel_shadow_tint) != 0u ? lerp(cel_tint.xyz, 1.0f, sun_position) : 1.0f;
    ambient_diffuse_lighting *= tint;
    float3 lighting = ambient_diffuse_lighting + ambient_specular_lighting;
    const float3 sun_lighting = sun_diffuse * tint + sun_specular;
    lighting += sun_lighting;
    lighting += fill_diffuse * tint + fill_specular;
    if (!spot_occluder_sun_only)
    {
        lighting *= 1.0f - spot_occluder;
    }
    float3 spot_lighting = 0.0f;
    const float3 spot_delta = spot_position_range.xyz - input.world_position;
    const float spot_distance = length(spot_delta);
    if (spot_direction_energy.w > 0.0f && spot_position_range.w > 0.0f && spot_distance > 0.000001f)
    {
        const float3 to_spot = spot_delta / spot_distance;
        const float range_attenuation = pow(
            1.0f - saturate(spot_distance / spot_position_range.w),
            spot_color_falloff.w
        );
        const float theta = dot(
            to_spot,
            -stable_normalize(spot_direction_energy.xyz, float3(0.0f, -1.0f, 0.0f))
        );
        const float angular_attenuation = smoothstep(
            0.0f,
            1.0f,
            (theta - spot_cutoffs.y) / max(spot_cutoffs.x - spot_cutoffs.y, 0.0001f)
        );
        float3 spot_diffuse;
        float3 spot_specular;
        float spot_position;
        btbh_cel_light(
            -to_spot,
            spot_direction_energy.w,
            spot_color_falloff.rgb,
            albedo_sample.rgb,
            normal,
            band_normal,
            view,
            roughness,
            metalness,
            f0,
            1.0f,
            spot_shadow_visibility * range_attenuation * angular_attenuation,
            false,
            spot_diffuse,
            spot_specular,
            spot_position
        );
        spot_lighting = spot_diffuse + spot_specular;
    }
    lighting += spot_lighting;
    float3 lamp_lighting = 0.0f;
    const uint lamp_count = min((uint)(lamp_controls.x + 0.5f), (uint)BTBH_MAX_LAMPS);
    const float core_squared = max(lamp_controls.y * lamp_controls.y, 0.0001f);
    [loop]
    for (uint index = 0u; index < lamp_count; ++index)
    {
        const float4 lamp = lamp_position_reach[index];
        const float3 delta = lamp.xyz - input.world_position;
        const float distance_squared = dot(delta, delta);
        const float reach_squared = lamp.w * lamp.w;
        if (distance_squared >= reach_squared)
        {
            continue;
        }
        const float fade = 1.0f - distance_squared / reach_squared;
        float3 lamp_diffuse;
        float3 lamp_specular;
        float lamp_position;
        btbh_cel_light(
            -delta * rsqrt(max(distance_squared, 0.000001f)),
            lamp_color_energy[index].w,
            lamp_color_energy[index].rgb,
            albedo_sample.rgb,
            normal,
            band_normal,
            view,
            roughness,
            metalness,
            f0,
            1.0f,
            fade * fade * core_squared / (distance_squared + core_squared),
            false,
            lamp_diffuse,
            lamp_specular,
            lamp_position
        );
        lamp_lighting += lamp_diffuse + lamp_specular;
    }
    lighting += lamp_lighting;
    // RIM: a light on the albedo where the surface turns away from the view (not on SURFACE_RIM, which keeps its own).
    float3 rim_lighting = 0.0f;
    [branch]
    if ((flags & btbh_cel_rim) != 0u && surface_variant != btbh_cel_surface_rim)
    {
        const float softness = cel_ambient.w;
        rim_lighting = cel_rim.xyz * albedo_sample.rgb * ((1.0f - metalness) * inverse_pi * btbh_cel_edge(
            cel_rim.w,
            softness,
            1.0f - abs(dot(band_normal, view))
        ));
    }
    lighting += rim_lighting;
    lighting += ease_point_light(
        lighting,
        albedo_sample.rgb * (1.0f - metalness * 0.7f) * evaluate_point_lights(input.world_position, normal)
    );
#if BTBH_RC_MATERIAL_OUTPUT
    // (As shade_fragment's; the rim counts as direct light, and with SUN_ONLY the sun's light is past its occluder.)
    const float occludable_luma = dot(lighting - lamp_lighting, btbh_rc_luma);
    const float3 sun_direct = spot_occluder_sun_only ? sun_lighting : sun_lighting * (1.0f - spot_occluder);
    const float directness = occludable_luma > 0.000001f
        ? saturate(dot(sun_direct + spot_lighting + rim_lighting, btbh_rc_luma) / occludable_luma)
        : 0.0f;
    if ((unlit_enabled & 128u) != 0u)
    {
        return rc_scene_targets(
            fragment_output(
                float4(lighting + emission, albedo_sample.a),
                emission,
                ambient_diffuse_lighting,
                ambient_specular_lighting,
                normal,
                material_occlusion,
                roughness
            ),
            albedo_sample,
            metalness,
            f0,
            directness,
            false
        );
    }
    return rc_material_output(
        float4(lighting + emission, albedo_sample.a),
        albedo_sample,
        emission + lamp_lighting,
        normal,
        material_occlusion * (1.0f - spot_occluder),
        roughness,
        metalness,
        f0,
        directness,
        false
    );
#else
    return with_surface_reflectivity(
        fragment_output(
            float4(lighting + emission, albedo_sample.a),
            emission,
            ambient_diffuse_lighting,
            ambient_specular_lighting,
            normal,
            material_occlusion,
            roughness
        ),
        f0,
        false
    );
#endif
}
#endif

// BTBH_GPU_SCENE_BATCH_FLAGS3_EMISSION_LIMIT (since 0.52.0): bit 13 of unlit_enabled, set with a limit on the window only.
static const uint btbh_emission_limit_bit = 8192u;

// BTBHGPUSceneEmissionLimit: above the knee the strongest channel bends toward the limit, and one factor scales all
// three, so the colour stays. The cascades' source (production_rc_material_source.frag) keeps the whole light.
float3 btbh_limit_emission(float3 emission)
{
    const float knee = directional_color.w;
    const float strongest = max(emission.r, max(emission.g, emission.b));
    if ((unlit_enabled & btbh_emission_limit_bit) == 0u || strongest <= knee)
    {
        return emission;
    }
    const float room = secondary_directional_color.w - knee;
    return emission * ((knee + room * (1.0f - exp((knee - strongest) / room))) / strongest);
}

FragmentOutput shade_fragment(FragmentInput input)
{
    // Taken before any derivative, and discarded with the alpha cut-off below.
    const bool dug = btbh_dig_mask_hidden(
        dig_mask_texture,
        dig_mask_sampler,
        dig_mask_origin,
        dig_mask_scale,
        input.world_position
    );
    // The position's derivatives for the shading after the discard below (apply_surface_wetness), taken here in
    // uniform control flow.
    btbh_position_dx = ddx(input.world_position);
    btbh_position_dy = ddy(input.world_position);
#if BTBH_DIRECTIONAL_SHADOWS
    // The face's own normal, turned towards the camera (from the position's screen derivatives, taken
    // before anything can be discarded): the soft sun shadow takes its receiver plane from it.
    float3 shadow_face_normal = stable_normalize(
        cross(ddx(input.world_position), ddy(input.world_position)),
        stable_normalize(input.world_normal, float3(0.0f, 1.0f, 0.0f))
    );
    if (dot(shadow_face_normal, camera_position.xyz - input.world_position) < 0.0f)
    {
        shadow_face_normal = -shadow_face_normal;
    }
#endif
    const float lod_bias = procedural_controls.w;
    // The unlit relief's four albedo taps (used after the discard below), sampled here where their implicit
    // derivatives are valid; the same uniform conditions as there.
    float relief_left = 0.0f, relief_right = 0.0f, relief_up = 0.0f, relief_down = 0.0f;
    if ((unlit_enabled & 3u) != 0u && material_factors.x < 0.0f)
    {
        float texture_width;
        float texture_height;
        albedo_texture.GetDimensions(texture_width, texture_height);
        const float2 texel = float2(1.0f / texture_width, 1.0f / texture_height);
        const float3 luma = float3(0.299f, 0.587f, 0.114f);
        const float2 uv = input.texture_coordinate;
        // With the albedo's own mip bias (FSR 3's), so the relief reads the mip the albedo shows.
        relief_left = dot(albedo_texture.SampleBias(albedo_sampler, uv - float2(texel.x, 0.0f), lod_bias).rgb, luma);
        relief_right = dot(albedo_texture.SampleBias(albedo_sampler, uv + float2(texel.x, 0.0f), lod_bias).rgb, luma);
        relief_up = dot(albedo_texture.SampleBias(albedo_sampler, uv - float2(0.0f, texel.y), lod_bias).rgb, luma);
        relief_down = dot(albedo_texture.SampleBias(albedo_sampler, uv + float2(0.0f, texel.y), lod_bias).rgb, luma);
    }
#if !BTBH_WATER_FLOW
    const float4 raw_albedo_sample = albedo_texture.SampleBias(
        albedo_sampler,
        input.texture_coordinate,
        lod_bias
    );
#else
    // RFC 0035: a flowing batch reads its albedo (with its alpha) and its normal map at each phase's moved coordinate
    // and blends them (the normals renormalized: btbh_water_flow_normal_map); its emission and ORM keep the unmoved
    // coordinate. A uniform branch, so the samples' derivatives hold. A moved read takes the unmoved coordinate's
    // gradients (times 2^lod_bias, FSR 3's mip bias), not its own, whose derivatives would add the flow's shear and
    // blur the mips where the flow turns (RFC 0035's decision 13); a phase the flow doesn't move (a 0, a reset's age 0,
    // beyond the map) takes the plain files' own read, so a flow that moves nothing draws as none to the byte.
    float4 raw_albedo_sample;
    float3 mapped_normal;
    [branch]
    if (btbh_water_flow_on())
    {
        btbh_flow = btbh_water_flow(input.world_position.xz);
        const float4 still_albedo = albedo_texture.SampleBias(albedo_sampler, input.texture_coordinate, lod_bias);
        const float3 still_normal = normal_texture.SampleBias(
            normal_sampler,
            input.texture_coordinate,
            lod_bias
        ).xyz;
        const float bias_scale = exp2(lod_bias);
        const float2 gradient_x = ddx(input.texture_coordinate) * bias_scale;
        const float2 gradient_y = ddy(input.texture_coordinate) * bias_scale;
        float4 albedo0 = still_albedo;
        float4 albedo1 = still_albedo;
        float3 normal0 = still_normal;
        float3 normal1 = still_normal;
        [branch]
        if (any(btbh_flow.texture0 != 0.0f))
        {
            const float2 coordinate0 = input.texture_coordinate - btbh_flow.texture0;
            albedo0 = albedo_texture.SampleGrad(albedo_sampler, coordinate0, gradient_x, gradient_y);
            normal0 = normal_texture.SampleGrad(normal_sampler, coordinate0, gradient_x, gradient_y).xyz;
        }
        [branch]
        if (any(btbh_flow.texture1 != 0.0f))
        {
            const float2 coordinate1 = input.texture_coordinate - btbh_flow.texture1;
            albedo1 = albedo_texture.SampleGrad(albedo_sampler, coordinate1, gradient_x, gradient_y);
            normal1 = normal_texture.SampleGrad(normal_sampler, coordinate1, gradient_x, gradient_y).xyz;
        }
        raw_albedo_sample = btbh_water_flow_blend(albedo0, albedo1, btbh_flow.weight);
        mapped_normal = btbh_water_flow_normal_map(
            normal0 * 2.0f - 1.0f,
            normal1 * 2.0f - 1.0f,
            btbh_flow.weight
        );
    }
    else
    {
        raw_albedo_sample = albedo_texture.SampleBias(
            albedo_sampler,
            input.texture_coordinate,
            lod_bias
        );
        mapped_normal = normal_texture.SampleBias(
            normal_sampler,
            input.texture_coordinate,
            lod_bias
        ).xyz * 2.0f - 1.0f;
    }
#endif
    float4 albedo_sample = float4(
        raw_albedo_sample.rgb * input.color.rgb,
        raw_albedo_sample.a * input.color.a
    );
#if BTBH_WATER_FLOW
    // RFC 0035: the flow's foam takes the albedo toward white (the water surfaces add it to their crests' foam instead:
    // apply_surface).
    [branch]
    if (btbh_water_flow_on() && surface_variant != 2u && surface_variant != 9u)
    {
        albedo_sample.rgb = btbh_water_flow_blend(albedo_sample.rgb, float3(1.0f, 1.0f, 1.0f), btbh_flow.foam);
    }
#endif
    btbh_light_factor = btbh_instance_light_factor(unlit_enabled, input.instance_custom);
    float3 emission = emission_texture.SampleBias(
        emission_sampler,
        input.texture_coordinate,
        lod_bias
    ).rgb * emission_color_energy.rgb * (emission_color_energy.w * btbh_light_factor);
#if !BTBH_WATER_FLOW
    float3 mapped_normal = normal_texture.SampleBias(
        normal_sampler,
        input.texture_coordinate,
        lod_bias
    ).xyz * 2.0f - 1.0f;
#endif
    float3 orm = orm_texture.SampleBias(
        orm_sampler,
        input.texture_coordinate,
        lod_bias
    ).rgb;
    float3 world_gradient = float3(0.0f, 0.0f, 0.0f);
#if BTBH_LEAN
    // RFC 0022: no world detail or rain in the lean tier: the batch's own material and the surface variants it keeps;
    // since 0.25.0 the surface detail's albedo from the baked array, its samples before the discard (no bump).
    apply_surface(
        input,
        albedo_sample,
        emission,
        mapped_normal,
        orm
    );
    float3 detail_gradient = float3(0.0f, 0.0f, 0.0f);
    btbh_lean_surface_detail(input.world_position, albedo_sample);
#if BTBH_LEAN_LAMPS
    // RFC 0032: the lamp twins keep the lamp lens's glow (pattern 6, BTBHGPUSceneLighting.window_glow), as
    // apply_surface_detail adds it.
    if ((uint)(detail_parameters.w + 0.5f) == 6u)
    {
        emission += albedo_sample.rgb * (surface_wetness.y * btbh_light_factor) * btbh_lamp_lens_gain;
    }
#endif
#else
#if BTBH_WATER_FLOW
    // (RFC 0035: the water flow's bit alone samples no world detail.)
    if ((world_detail_mode.x & ~btbh_water_flow_map) != 0u)
#else
    if (world_detail_mode.x != 0u)
#endif
    {
        if ((world_detail_mode.x & btbh_world_detail_map_table) != 0u)
        {
            world_gradient = apply_world_detail_table(input, lod_bias, albedo_sample, orm);
        }
        else
        {
            world_gradient = apply_world_detail(input, lod_bias, albedo_sample, orm);
        }
    }
    apply_surface(
        input,
        albedo_sample,
        emission,
        mapped_normal,
        orm
    );
    const float3 detail_gradient = apply_surface_detail(input, albedo_sample, emission)
        + btbh_rain_ripples(input);
#endif
    emission = btbh_limit_emission(emission);
    // The only discard: the alpha cut-off, the dig mask and the coverage cut, after the last derivative.
#if BTBH_HEIGHT_FADE
    // RFC 0028: and the height fade's cut, by the instance's height and amount (custom y and z), the batch's band and
    // least opacity (surface_parameters1.zw) and the frame's phase (lamp_controls.z, 0, or 16 and up on a frame of
    // the temporal pattern: btbh_height_fade_cut), at the lifted, unbent world y.
    if (albedo_sample.a < alpha_cutoff || dug || btbh_coverage_cut ||
        btbh_height_fade_cut(input.pixel_position.xy, input.world_position.y, input.instance_custom,
            surface_parameters1.zw, (uint)lamp_controls.z))
#else
    if (albedo_sample.a < alpha_cutoff || dug || btbh_coverage_cut)
#endif
    {
        discard;
    }
    const float3 geometric_normal = stable_normalize(
        input.world_normal,
        float3(0.0f, 0.0f, 1.0f)
    );
    // A negative normal scale asks for relief from the albedo (unlit surfaces, below), not a
    // normal map.
    mapped_normal.xy *= max(material_factors.x, 0.0f);
    mapped_normal.z = sqrt(
        1.0f - saturate(dot(mapped_normal.xy, mapped_normal.xy))
    );
    float3 normal = stable_normalize(
        input.world_tangent * mapped_normal.x +
        input.world_bitangent * mapped_normal.y +
        input.world_normal * mapped_normal.z,
        geometric_normal
    );
#if BTBH_COVER
    normal = stable_normalize(normal - detail_gradient - world_gradient - btbh_surface_gradient, normal);
#else
    normal = stable_normalize(normal - detail_gradient - world_gradient, normal);
#endif
    // (0.28.0) One rule for static and skinned draws: a back face (seen from inside, or the far side of a
    // double-sided draw) turns its normal toward the viewer. Before 0.28.0 a skinned draw turned its front faces',
    // because the glTF path left its triangles counter-clockwise (inside out to the pipelines' clockwise fronts).
    const bool flip_normal = !input.is_front_face;
    if (flip_normal)
    {
        normal = -normal;
    }
    const float3 shadow_normal =
        flip_normal ? -geometric_normal : geometric_normal;
#if BTBH_COVER
    float occlusion =
        saturate(orm.r * material_factors.y);
    // (RFC 0020: still ice's roughness is its own; the batch's roughness factor doesn't scale it.)
    float roughness = apply_surface_wetness(
        input,
        albedo_sample,
        saturate(orm.g * (surface_variant == btbh_surface_ice ? 1.0f : material_factors.z))
    );
    float metalness = saturate(orm.b * material_factors.w);
    // RFC 0020: the cover (world_detail_mode.z bits 0-1: 1 the first layer, 2 the second; bit 2: the batch is
    // see-through), a uniform branch (a still-ice batch without a cover runs none of it).
    [branch]
    if ((world_detail_mode.z & 3u) != 0u)
    {
        apply_cover(
            input,
            (world_detail_mode.z & 3u) - 1u,
            (world_detail_mode.z & 4u) != 0u,
            shadow_normal,
            albedo_sample,
            emission,
            normal,
            occlusion,
            roughness,
            metalness
        );
    }
    // Glass (detail pattern 5) reflects like coated glass (as much as a cover leaves of it).
    const float3 f0 = max(
        lerp(float3(0.04f, 0.04f, 0.04f), albedo_sample.rgb, metalness),
        (uint)(detail_parameters.w + 0.5f) == 5u ? btbh_glass_reflectance * btbh_cover_glass_keep : 0.0f
    );
#else
    const float occlusion =
        saturate(orm.r * material_factors.y);
#if BTBH_LEAN
    // (RFC 0022: flat ice's roughness is its own, as the cover variants' still ice; the batch's factor doesn't
    // scale it.)
    const float roughness = apply_surface_wetness(
        input,
        albedo_sample,
        saturate(orm.g * (surface_variant == btbh_surface_ice ? 1.0f : material_factors.z))
    );
#else
#if BTBH_WATER_FLOW
    // (RFC 0035: the flow's foam is matte.)
    const float roughness = apply_surface_wetness(
        input,
        albedo_sample,
        btbh_water_flow_matte(saturate(orm.g * material_factors.z))
    );
#else
    const float roughness = apply_surface_wetness(
        input,
        albedo_sample,
        saturate(orm.g * material_factors.z)
    );
#endif
#endif
    const float metalness = saturate(orm.b * material_factors.w);
    // Glass (detail pattern 5) reflects like coated glass.
    const float3 f0 = max(
        lerp(float3(0.04f, 0.04f, 0.04f), albedo_sample.rgb, metalness),
        (uint)(detail_parameters.w + 0.5f) == 5u ? btbh_glass_reflectance : 0.0f
    );
#endif
#if BTBH_LEAN_LAMPS && BTBH_LEAN_LIGHTS_EARLY
    // RFC 0033 phase 2 (since 0.39.0): the point lights once, before the unlit and lit paths part, at the unlit path's
    // normal (its relief's, as below) or the lit one's: one loop in the file instead of two, and through the lit
    // path's shadow taps their sum instead of their inputs.
    float3 point_normal = normal;
    if ((unlit_enabled & 3u) != 0u && material_factors.x < 0.0f)
    {
        const float strength = -material_factors.x;
        point_normal = normalize(float3(
            -(relief_right - relief_left) * strength,
            1.0f,
            -(relief_down - relief_up) * strength
        ));
    }
    const float3 point_lighting = btbh_lean_point_lights(input.world_position, point_normal);
#endif
    // unlit_enabled: 1, 2 or 3 (bits 0-1), bit 2 (4): takes the radiance cascades' light, bits 3-5: how it takes
    // part in the horizon-based ambient occlusion (ssao_normal_scale).
    if ((unlit_enabled & 3u) != 0u)
    {
#if BTBH_DIRECTIONAL_SHADOWS
        // unlit_enabled 2: unlit, but darkened in the primary directional light's shadow; 3: the same, through
        // the soft filter's plain lookup.
        if ((unlit_enabled & 3u) >= 2u)
        {
            float shadow_visibility = primary_directional_visibility(
                input.world_position,
                normal,
                shadow_face_normal,
                (unlit_enabled & 3u) == 3u
            );
#if !BTBH_LEAN
            // RFC 0013 phase 2: the particles' shadow too (particle_shadow 2).
            [branch]
            if (directional_shadow_controls.w > 0.5f)
            {
                shadow_visibility *= btbh_particle_transmittance(
                    particle_transmittance_texture,
                    particle_transmittance_sampler,
                    directional_shadow_view_projection,
                    input.world_position
                );
            }
#endif
            albedo_sample.rgb *= lerp(
                BTBH_UNLIT_SHADOW_LIGHT,
                1.0f,
                shadow_visibility
            );
        }
#endif
        // Flashes light up unlit surfaces too (the ground under an explosion). A negative
        // normal_scale asks for relief from the texture's brightness (pixel art seen from above:
        // a horizontal surface with u along +X and v along +Z), which only the flashes show.
        float3 lit_normal = normal;
        if (material_factors.x < 0.0f)
        {
            // (The taps were sampled at the top of shade_fragment, before the discard.)
            const float strength = -material_factors.x;
            lit_normal = normalize(float3(
                -(relief_right - relief_left) * strength,
                1.0f,
                -(relief_down - relief_up) * strength
            ));
        }
        // A dark scene (point_light_count.y, how dark): unlit surfaces keep that much less of
        // their colour; the spot light lights them (with its shadow, and the relief), and their
        // pixels brighter than point_light_count.z glow on (lava, lamps).
        if (point_light_count.y > 0.0f)
        {
            const float darkness = saturate(point_light_count.y);
            float spot = 0.0f;
            const float3 spot_delta = spot_position_range.xyz - input.world_position;
            const float spot_distance = length(spot_delta);
#if BTBH_LEAN
            // (RFC 0022: no spot light in the lean tier.)
            if (false)
#else
            if (spot_direction_energy.w > 0.0f && spot_position_range.w > 0.0f && spot_distance > 0.000001f)
#endif
            {
                const float3 to_spot = spot_delta / spot_distance;
                const float range_attenuation = pow(
                    1.0f - saturate(spot_distance / spot_position_range.w),
                    spot_color_falloff.w
                );
                const float theta = dot(
                    to_spot,
                    -stable_normalize(spot_direction_energy.xyz, float3(0.0f, -1.0f, 0.0f))
                );
                const float angular = smoothstep(
                    0.0f,
                    1.0f,
                    (theta - spot_cutoffs.y) / max(spot_cutoffs.x - spot_cutoffs.y, 0.0001f)
                );
#if BTBH_DIRECTIONAL_SHADOWS
                const float spot_shadow = spot_visibility(input.world_position, normal);
#else
                const float spot_shadow = 1.0f;
#endif
                // (Less of the lamp than lit surfaces take: the pixel art holds its own light.)
                spot = 0.6f * spot_direction_energy.w * range_attenuation * angular * spot_shadow *
                    saturate(dot(lit_normal, to_spot) * 0.7f + 0.3f);
            }
            const float luminance = dot(albedo_sample.rgb, float3(0.299f, 0.587f, 0.114f));
            const float glow = 0.7f * saturate((luminance - point_light_count.z) * 4.0f);
            albedo_sample.rgb *= (1.0f - darkness) + darkness * glow + spot * spot_color_falloff.rgb;
        }
        albedo_sample.rgb += ease_point_light(
            albedo_sample.rgb,
#if BTBH_LEAN_LAMPS && BTBH_LEAN_LIGHTS_EARLY
            albedo_sample.rgb * point_lighting
#elif BTBH_LEAN_LAMPS
            albedo_sample.rgb * btbh_lean_point_lights(input.world_position, lit_normal)
#else
            albedo_sample.rgb * evaluate_point_lights(input.world_position, lit_normal)
#endif
        );
#if BTBH_RC_MATERIAL_OUTPUT
        if ((unlit_enabled & 128u) != 0u)
        {
            return rc_scene_targets(
                fragment_output(
                    float4(albedo_sample.rgb + emission, albedo_sample.a),
                    emission,
                    0.0f,
                    0.0f,
                    normal,
                    1.0f,
                    1.0f
                ),
                albedo_sample,
                metalness,
                f0,
                0.0f,
                true
            );
        }
        return rc_material_output(
            float4(albedo_sample.rgb + emission, albedo_sample.a),
            albedo_sample,
            emission,
            normal,
            1.0f,
            1.0f,
            metalness,
            f0,
            0.0f,
            true
        );
#else
        return with_surface_reflectivity(
            fragment_output(
                float4(albedo_sample.rgb + emission, albedo_sample.a),
                emission,
                0.0f,
                0.0f,
                normal,
                1.0f,
                1.0f
            ),
            f0,
            true
        );
#endif
    }
    const float3 view = stable_normalize(
        camera_position.xyz - input.world_position,
        -normal
    );

    const float total_energy =
        ambient_color_energy.w +
        directional_direction_energy.w +
        secondary_directional_direction_energy.w +
        spot_direction_energy.w +
        lamp_controls.x;
    if (total_energy <= 0.0f)
    {
#if BTBH_RC_MATERIAL_OUTPUT
        if ((unlit_enabled & 128u) != 0u)
        {
            return rc_scene_targets(
                fragment_output(
                    float4(albedo_sample.rgb + emission, albedo_sample.a),
                    emission,
                    0.0f,
                    0.0f,
                    normal,
                    occlusion,
                    roughness
                ),
                albedo_sample,
                metalness,
                f0,
                0.0f,
                false
            );
        }
        return rc_material_output(
            float4(albedo_sample.rgb + emission, albedo_sample.a),
            albedo_sample,
            emission,
            normal,
            occlusion,
            roughness,
            metalness,
            f0,
            0.0f,
            false
        );
#else
        return with_surface_reflectivity(
            fragment_output(
                float4(albedo_sample.rgb + emission, albedo_sample.a),
                emission,
                0.0f,
                0.0f,
                normal,
                occlusion,
                roughness
            ),
            f0,
            false
        );
#endif
    }
#if BTBH_CEL
    // RFC 0036 (since 0.44.0): a draw with the cel look (unlit_enabled bit 11) shades there instead: a uniform branch.
    [branch]
    if ((unlit_enabled & btbh_cel_draw_bit) != 0u)
    {
        return btbh_cel_shade(
            input,
            albedo_sample,
            emission,
            normal,
            shadow_normal,
#if BTBH_DIRECTIONAL_SHADOWS
            shadow_face_normal,
#else
            shadow_normal,
#endif
            occlusion,
            roughness,
            metalness,
            f0,
            view
        );
    }
#endif

#if BTBH_LEAN_LAMPS && BTBH_LEAN_LIGHTS_EARLY
    // RFC 0033 phase 2 (since 0.39.0): every light but the ambient first, before the ambient and the shadow taps (the
    // spot's, then the sun's): the lamps, the point lights' share, and the sun's and the fill's BRDF (the sun's
    // visibility applied after the taps, as its last factor). Through the taps the shader then holds their four sums
    // instead of the inputs they take, and the lamp loop runs before the ambient's terms are held. Added below in the
    // full shader's order, so the light is the same to the bit.
    const float3 lamp_lighting = btbh_lean_lamps(
        input.world_position,
        albedo_sample.rgb,
        normal,
        view,
        roughness,
        metalness,
        f0
    );
    const float3 point_added = albedo_sample.rgb * (1.0f - metalness * 0.7f) * point_lighting;
    const float3 sun_unshadowed = evaluate_directional_light(
        directional_direction_energy.xyz,
        directional_direction_energy.w,
        directional_color.rgb,
        albedo_sample.rgb,
        normal,
        view,
        roughness,
        metalness,
        f0,
        1.0f,
        true
    );
    const float3 fill_lighting = evaluate_directional_light(
        secondary_directional_direction_energy.xyz,
        secondary_directional_direction_energy.w,
        secondary_directional_color.rgb,
        albedo_sample.rgb,
        normal,
        view,
        roughness,
        metalness,
        f0,
#if BTBH_DIRECTIONAL_SHADOWS
        secondary_directional_visibility(
            input.world_position,
            normal
        ),
#else
        1.0f,
#endif
        true
    );
#endif
    const float normal_dot_view =
        max(dot(normal, view), 0.0001f);
    float3 irradiance;
    float3 radiance;
    if (procedural_controls.y > 0.5f)
    {
#if BTBH_LEAN
        // RFC 0022 phase 2 (since 0.25.0): the lean tier's ambient, the full shader's irradiance (all nine SH
        // coefficients), and an L1 SH reflection: the first four coefficients at the reflection (the same basis and
        // clamp as evaluate_irradiance_sh) times the specular occlusion, as the full shader's broad radiance; no
        // procedural sky.
        irradiance = evaluate_irradiance_sh(normal);
        irradiance *=
            ambient_color_energy.w * occlusion;
        const float3 reflection = reflect(-view, normal);
        radiance = max(
            irradiance_sh[0].rgb * 0.2820948f +
            irradiance_sh[1].rgb * (0.48860252f * reflection.y) +
            irradiance_sh[2].rgb * (0.48860252f * reflection.z) +
            irradiance_sh[3].rgb * (0.48860252f * reflection.x),
            0.0f
        );
        radiance *= specular_occlusion(
            normal_dot_view,
            occlusion,
            roughness
        );
#else
        const float3 reflection = reflect(-view, normal);
        irradiance = evaluate_irradiance_sh(normal);
        const float3 sharp_radiance =
            sample_procedural_sky(reflection);
        const float3 broad_radiance =
            evaluate_irradiance_sh(reflection);
        radiance = lerp(
            sharp_radiance,
            broad_radiance,
            roughness * roughness
        );
        irradiance *=
            ambient_color_energy.w * occlusion;
        radiance *= specular_occlusion(
            normal_dot_view,
            occlusion,
            roughness
        );
#endif
    }
    else
    {
        irradiance =
            ambient_color_energy.rgb *
            ambient_color_energy.w *
            occlusion;
        radiance = 0.0f;
    }
    float3 ambient_diffuse_lighting;
    float3 ambient_specular_lighting;
    evaluate_ambient_multiscattering(
        irradiance,
        radiance,
        albedo_sample.rgb,
        metalness,
        roughness,
        f0,
        normal_dot_view,
        ambient_diffuse_lighting,
        ambient_specular_lighting
    );
    ambient_specular_lighting *= btbh_mirror_keep(ambient_specular_lighting, irradiance);
#if BTBH_DIRECTIONAL_SHADOWS
    const float spot_shadow_visibility =
        spot_visibility(input.world_position, normal);
    const float spot_occluder =
        spot_occluder_share(input.world_position, spot_shadow_visibility);
    // BTBHGPUSceneLighting.spot_occluder_ambient_share (since 0.25.0, secondary_directional_shadow_controls.w, 0 to 1):
    // with BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY the occluder's share also takes that much of the ambient diffuse and
    // reflection, which keep 1 - share x it (at 0, all of them, as before). Without SUN_ONLY the share takes the
    // ambient whole with the sun and the fill below, and this is 1. (Arithmetic, no branch: the flag's bit as 0 or 1.)
    // production_model_lean.frag draws no occluder share (spot_occluder is 0 there): the factor would be exactly 1, so
    // it is left out of that file.
#if !BTBH_LEAN || BTBH_LEAN_SPOT_ONLY
    const float spot_occluder_ambient_keep = 1.0f - spot_occluder *
        (secondary_directional_shadow_controls.w * (float)(spot_occluder_mode() & 1u));
    ambient_diffuse_lighting *= spot_occluder_ambient_keep;
    ambient_specular_lighting *= spot_occluder_ambient_keep;
#endif
#else
    const float spot_shadow_visibility = 1.0f;
    const float spot_occluder = 0.0f;
#endif
    float3 lighting =
        ambient_diffuse_lighting +
        ambient_specular_lighting;
#if BTBH_DIRECTIONAL_SHADOWS
    // (The soft filter is looked up only where the sun reaches the surface at all: elsewhere it adds nothing.)
    float sun_visibility = 0.0f;
    [branch]
    if (directional_shadow_controls.z < 0.5f || dot(normal, directional_direction_energy.xyz) < 0.0f)
    {
        sun_visibility = primary_directional_visibility(
            input.world_position,
            shadow_normal,
            shadow_face_normal,
            false
        );
    }
#if !BTBH_LEAN
    // RFC 0013 phase 2: the particles' shadow on the surface (particle_shadow 2: a smoke column's on the street).
    [branch]
    if (directional_shadow_controls.w > 0.5f)
    {
        sun_visibility *= btbh_particle_transmittance(
            particle_transmittance_texture,
            particle_transmittance_sampler,
            directional_shadow_view_projection,
            input.world_position
        );
    }
#endif
#endif
#if BTBH_LEAN_LAMPS && BTBH_LEAN_LIGHTS_EARLY
    const float3 sun_lighting = sun_unshadowed * (
#if BTBH_DIRECTIONAL_SHADOWS
        sun_visibility * btbh_cloud_light(input.world_position)
#else
        btbh_cloud_light(input.world_position)
#endif
    );
    lighting += sun_lighting;
    lighting += fill_lighting;
#else
    const float3 sun_lighting = evaluate_directional_light(
        directional_direction_energy.xyz,
        directional_direction_energy.w,
        directional_color.rgb,
        albedo_sample.rgb,
        normal,
        view,
        roughness,
        metalness,
        f0,
#if BTBH_DIRECTIONAL_SHADOWS
        sun_visibility * btbh_cloud_light(input.world_position),
#else
        btbh_cloud_light(input.world_position),
#endif
        true
    );
    lighting += sun_lighting;
    lighting += evaluate_directional_light(
        secondary_directional_direction_energy.xyz,
        secondary_directional_direction_energy.w,
        secondary_directional_color.rgb,
        albedo_sample.rgb,
        normal,
        view,
        roughness,
        metalness,
        f0,
#if BTBH_DIRECTIONAL_SHADOWS
        secondary_directional_visibility(
            input.world_position,
            normal
        ),
#else
        1.0f,
#endif
        true
    );
#endif
    /* The sun, fill and sky dim where the spot's own occluder shadows them (see
       spot_occluder_share); the spot then adds its own light, shadowed as before. */
#if BTBH_DIRECTIONAL_SHADOWS
    // BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY: the sun's light alone.
    const bool spot_occluder_sun_only = (spot_occluder_mode() & 1u) != 0u;
#else
    const bool spot_occluder_sun_only = false;
#endif
    if (spot_occluder_sun_only)
    {
        lighting -= sun_lighting * spot_occluder;
    }
    else
    {
        lighting *= 1.0f - spot_occluder;
    }
    const float3 spot_lighting = evaluate_spot_light(
        input.world_position,
        albedo_sample.rgb,
        normal,
        view,
        roughness,
        metalness,
        f0,
        spot_shadow_visibility
    );
    lighting += spot_lighting;
#if BTBH_LEAN_LAMPS && !BTBH_LEAN_LIGHTS_EARLY
    // (RFC 0033 phase 3: the lamp twins' lamps, from their own tables.)
    const float3 lamp_lighting = btbh_lean_lamps(
        input.world_position,
        albedo_sample.rgb,
        normal,
        view,
        roughness,
        metalness,
        f0
    );
#elif !BTBH_LEAN_LAMPS
    const float3 lamp_lighting = evaluate_lamps(
        input.world_position,
        albedo_sample.rgb,
        normal,
        view,
        roughness,
        metalness,
        f0
    );
#endif
    lighting += lamp_lighting;
    lighting += ease_point_light(
        lighting,
#if BTBH_LEAN_LAMPS && BTBH_LEAN_LIGHTS_EARLY
        point_added
#elif BTBH_LEAN_LAMPS
        albedo_sample.rgb * (1.0f - metalness * 0.7f) * btbh_lean_point_lights(input.world_position, normal)
#else
        albedo_sample.rgb * (1.0f - metalness * 0.7f) * evaluate_point_lights(input.world_position, normal)
#endif
    );
#if BTBH_RC_MATERIAL_OUTPUT
    /* The cascades' light is scaled by this occlusion: the occluder's shadow keeps its share out of
       it too, or the resolve's max() fills the shadow back in. */
    /* The street lamps ride the emission target, which the resolve adds to the cascades' light: through the
       compose's max() a lamp on dark asphalt never outshone the cascades' wash. */
    /* The contact AO is the ambient light's shadow: it leaves the share of the rest of this light that the sun
       and the spot cast (its directness) alone, so sunlit walls keep their sun. */
    const float occludable_luma = dot(lighting - lamp_lighting, btbh_rc_luma);
    const float directness = occludable_luma > 0.000001f
        ? saturate(
            dot(sun_lighting * (1.0f - spot_occluder) + spot_lighting, btbh_rc_luma) / occludable_luma
        )
        : 0.0f;
    if ((unlit_enabled & 128u) != 0u)
    {
        return rc_scene_targets(
            fragment_output(
                float4(lighting + emission, albedo_sample.a),
                emission,
                ambient_diffuse_lighting,
                ambient_specular_lighting,
                normal,
                occlusion,
                roughness
            ),
            albedo_sample,
            metalness,
            f0,
            directness,
            false
        );
    }
    return rc_material_output(
        float4(lighting + emission, albedo_sample.a),
        albedo_sample,
        emission + lamp_lighting,
        normal,
        occlusion * (1.0f - spot_occluder),
        roughness,
        metalness,
        f0,
        directness,
        false
    );
#else
    return with_surface_reflectivity(
        fragment_output(
            float4(lighting + emission, albedo_sample.a),
            emission,
            ambient_diffuse_lighting,
            ambient_specular_lighting,
            normal,
            occlusion,
            roughness
        ),
        f0,
        false
    );
#endif
}

// Screen-space refraction (BTBH_GPU_SCENE_SURFACE_REFRACT), drawn in a pass of its own after the transparent
// one. It samples no material: the albedo slot carries the scene as it was before the first refracting batch,
// and the normal slot the opaque scene's distance from the camera when surface_parameters1.w is 1.
static const uint btbh_surface_refract = 10u;
// How far red and blue part from green at full dispersion, as a share of the displacement.
static const float btbh_refract_dispersion_spread = 0.35f;

float btbh_refract_noise(float2 position)
{
    const float2 cell = floor(position);
    const float2 f = position - cell;
    const float2 u = f * f * (3.0f - 2.0f * f);
    return lerp(
        lerp(btbh_detail_hash(cell), btbh_detail_hash(cell + float2(1.0f, 0.0f)), u.x),
        lerp(btbh_detail_hash(cell + float2(0.0f, 1.0f)), btbh_detail_hash(cell + float2(1.0f, 1.0f)), u.x),
        u.y
    );
}

// The flow's height field in noise cells: a slow layer and a finer one drifting another way, both bent by a
// slower warp, which makes the eddies.
float btbh_refract_field(float2 position, float time)
{
    const float2 warp = float2(
        btbh_refract_noise(position * 0.5f + float2(time * 0.13f, 3.7f)),
        btbh_refract_noise(position * 0.5f + float2(5.2f, -time * 0.11f))
    ) - 0.5f;
    const float2 warped = position + warp * 1.6f;
    return btbh_refract_noise(warped + float2(time * 0.35f, -time * 0.2f)) +
        0.5f * btbh_refract_noise(warped * 2.3f + float2(-time * 0.6f, time * 0.45f));
}

// A world-space direction as a direction on screen (pixels: x right, y down), through the position's
// screen-space derivatives; zero when it points along the view.
float2 btbh_refract_screen_direction(float3 direction, float3 position_dx, float3 position_dy)
{
    const float2 projected = float2(
        dot(direction, position_dx) / max(dot(position_dx, position_dx), 1.0e-12f),
        dot(direction, position_dy) / max(dot(position_dy, position_dy), 1.0e-12f)
    );
    const float length_squared = dot(projected, projected);
    return length_squared > 1.0e-12f ? projected * rsqrt(length_squared) : float2(0.0f, 0.0f);
}

FragmentOutput refract_fragment(FragmentInput input)
{
    float2 size;
    albedo_texture.GetDimensions(size.x, size.y);
    const float2 uv = input.pixel_position.xy / size;
    const float pixel_scale = size.y / 1080.0f;
    const float weight = saturate(input.color.a);
    const float3 position_dx = ddx(input.world_position);
    const float3 position_dy = ddy(input.world_position);

    // The flow, fixed in the world or, with the view coupling, shifted along the view direction.
    const float3 view = stable_normalize(
        input.world_position - camera_position.xyz,
        float3(0.0f, -1.0f, 0.0f)
    );
    const float flow_scale = max(surface_parameters0.z, 0.0f);
    const float time = surface_time * surface_parameters0.w;
    const float2 world = input.world_position.xz +
        view.xz / max(abs(view.y), 0.25f) * saturate(surface_parameters1.x);
    const float2 position = world * flow_scale;
    const float delta = 0.35f;
    const float2 gradient = float2(
        btbh_refract_field(position + float2(delta, 0.0f), time) -
            btbh_refract_field(position - float2(delta, 0.0f), time),
        btbh_refract_field(position + float2(0.0f, delta), time) -
            btbh_refract_field(position - float2(0.0f, delta), time)
    ) * (0.25f / delta);
    // Calm and unstable stretches: a slow, coarse mask scales the bend between a quarter and all of it.
    const float unrest = 0.25f + 0.75f * smoothstep(
        0.3f,
        0.75f,
        btbh_refract_noise(position * 0.17f + float2(time * 0.03f, -time * 0.02f))
    );
    const float gradient_length = length(gradient);
    float2 offset = gradient_length > 0.0f
        ? btbh_refract_screen_direction(float3(gradient.x, 0.0f, gradient.y), position_dx, position_dy) *
            (gradient_length * unrest * surface_parameters0.x)
        : float2(0.0f, 0.0f);
    // The normal push: a ring whose normals lean outward pushes the scene radially (a shockwave).
    offset += btbh_refract_screen_direction(
        stable_normalize(input.world_normal, float3(0.0f, 1.0f, 0.0f)),
        position_dx,
        position_dy
    ) * surface_parameters1.z;
    offset *= pixel_scale * weight;

    // Where the displaced sample lies nearer than this surface (a unit in front of it) the scene shows undisplaced.
    if (surface_parameters1.w > 0.5f)
    {
        const float surface_distance = length(input.world_position - camera_position.xyz);
        const float sample_distance =
            normal_texture.SampleLevel(normal_sampler, uv + offset / size, 0.0f).r;
        if (sample_distance < surface_distance * 0.995f)
        {
            offset = float2(0.0f, 0.0f);
        }
    }

    const float dispersion = saturate(surface_parameters0.y) * btbh_refract_dispersion_spread;
    const float2 offset_uv = offset / size;
    float3 color = float3(
        albedo_texture.SampleLevel(albedo_sampler, uv + offset_uv * (1.0f + dispersion), 0.0f).r,
        albedo_texture.SampleLevel(albedo_sampler, uv + offset_uv, 0.0f).g,
        albedo_texture.SampleLevel(albedo_sampler, uv + offset_uv * (1.0f - dispersion), 0.0f).b
    );
    // Thin chromatic lines where the bend changes fastest from one pixel to the next, tinted by its direction.
    const float steepness = length(ddx(offset)) + length(ddy(offset));
    const float line_amount = smoothstep(0.6f, 2.0f, steepness) * max(surface_parameters1.y, 0.0f);
    if (line_amount > 0.0f)
    {
        const float turn = atan2(offset.y, offset.x) * 0.15915494f;
        const float3 hue = 0.5f + 0.5f * cos(6.2831853f * (turn + float3(0.0f, 0.33f, 0.67f)));
        const float luminance = dot(color, float3(0.2126f, 0.7152f, 0.0722f));
        color += hue * line_amount * (luminance + 0.15f);
    }
    color *= input.color.rgb;

    FragmentOutput output;
    output.color = float4(color, 1.0f);
    // The transparent pass's second target is the reactive mask: the more the scene moves here, the less
    // the temporal upscaler should keep of its history (main scales it by the frame's reactive scale).
    output.ambient = float4(saturate(length(offset) / 6.0f), 0.0f, 0.0f, 0.0f);
    output.normal = float4(0.5f, 0.5f, 1.0f, 1.0f);
    output.ambient_specular = float4(0.0f, 0.0f, 0.0f, 1.0f);
    output.emission = float4(0.0f, 0.0f, 0.0f, 0.0f);
    output.velocity = float4(0.0f, 0.0f, 0.0f, 0.0f);
    return output;
}

#if BTBH_LEAN_COLOR_ONLY
// RFC 0022 (production_model_lean_spot.frag): the colour target alone; the renderer draws this file into pipelines with
// one colour target only (RFC 0032: production_model_lean_spot_targets.frag, BTBH_LEAN_COLOR_ONLY 0, into the others).
struct LeanColorOutput
{
    float4 color : SV_Target0;
};

LeanColorOutput main(FragmentInput input)
#else
FragmentOutput main(FragmentInput input)
#endif
{
#if BTBH_LEAN
    // RFC 0022: the renderer doesn't draw a REFRACT batch in a lean frame; one that reaches the shader draws nothing
    // (a uniform discard).
    const bool refracts = false;
    if (surface_variant == btbh_surface_refract)
    {
        discard;
    }
    FragmentOutput output = shade_fragment(input);
#else
    const bool refracts = surface_variant == btbh_surface_refract;
    FragmentOutput output;
    if (refracts)
    {
        output = refract_fragment(input);
    }
    else
    {
        output = shade_fragment(input);
    }
#if BTBH_SOFT_FADE
    {
        // RFC 0037: the soft fade where it meets the scene behind it, by its blend, as the fast unlit shader's: a
        // refraction's alpha (its blend is ALPHA: the scene seen through it, undisplaced, takes over), with the
        // reactive mask its displacement makes. A fragment it leaves whole (x or more in front of the scene, over the
        // background) is as without the bit.
        const float share = btbh_soft_fade_share(input.pixel_position);
        [branch]
        if (share < 1.0f)
        {
            if (soft_fade_options.x == 0u)
            {
                output.color.a *= share;
            }
            else if (soft_fade_options.x == 1u)
            {
                output.color *= share;
            }
            else
            {
                output.color = output.color * share + (1.0f - share);
            }
            if (refracts)
            {
                output.ambient.x *= share;
            }
        }
    }
#endif
#endif
#if !BTBH_RC_MATERIAL_OUTPUT && !BTBH_LEAN_COLOR_ONLY
    // RFC 0032 phase 2 (0.36.0): unlit_enabled bit 10 (1024) without bit 7, the HBAO's contact mode on a frame whose
    // opaque pass writes the colour, ambient and normal targets alone (the renderer's BTBH_GPU_SCENE_TARGETS_CONTACT):
    // the ambient target's rgb carries the emission (the emission target's, which that pass leaves out), which the
    // contact resolve keeps (its emission slot bound to the ambient target), as rc_scene_targets does under the
    // cascades. Nothing on such a frame reads the ambient light.
    if ((unlit_enabled & 1152u) == 1024u)
    {
        output.ambient.rgb = output.emission.rgb;
    }
#endif
    output.velocity = float4(
        btbh_temporal_velocity(input.motion_clip_xy, input.motion_clip_w),
        0.0f,
        0.0f
    );
    if (procedural_controls.z > 0.0f)
    {
        // The transparent pass's second target is the reactive mask, not the ambient light.
        output.ambient = float4(
            refracts
                ? saturate(output.ambient.x * procedural_controls.z)
                : btbh_temporal_reactive(output.color, procedural_controls.z),
            0.0f,
            0.0f,
            0.0f
        );
    }
#if BTBH_LEAN_COLOR_ONLY
    LeanColorOutput color_only;
    color_only.color = output.color;
    return color_only;
#else
    return output;
#endif
}
