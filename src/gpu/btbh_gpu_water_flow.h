/* RFC 0035 (0.43.0): the water flow map (BTBHGPUSceneWaterFlow) in C.
 *
 * - How the scene checks a flow, its texture and the batch that has one (the refusals name the batch:
 *   btbh_gpu_scene.c), and packs it into the batch's second fragment uniform buffer (production_model.frag.hlsl,
 *   BatchExtension: world_detail_tiles, world_detail_controls, world_detail_mode.x's BTBH_GPU_WATER_FLOW_MAP and
 *   water_flow_phases).
 * - The phases from the host's clock, on the CPU in double.
 * - A copy of the shader's btbh_water_flow (each phase's displacement, its clamp, the weight and the foam's share),
 *   kept in step with it. Tests/btbh_gpu_water_flow_test.c checks it without a GPU, and
 *   Tests/btbh_gpu_water_flow_smoke.c checks the shader against it.
 *
 * Header-only (static inline): the scene and the tests include it, so the C core's source list doesn't change. */
#ifndef BTBH_GPU_WATER_FLOW_H
#define BTBH_GPU_WATER_FLOW_H

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"
#include "btbh_gpu_world_detail.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* world_detail_mode.x (production_model.frag.hlsl): the batch draws its water flow. Only with no world-detail map
   bit and no table (the scene refuses a flow beside either), so world_detail_tiles and world_detail_controls are the
   flow's. */
#define BTBH_GPU_WATER_FLOW_MAP 32u

/* The flags this release knows (none). */
#define BTBH_GPU_WATER_FLOW_KNOWN_FLAGS 0u

/* ------------------------------------------------------------------------------------------- the descriptor */

/* What is wrong with a flow's own fields, or NULL. Its texture's owner and kind are checked apart
   (btbh_gpu_water_flow_texture_problem and the scene's owner test). */
static inline const char *btbh_gpu_water_flow_problem(const BTBHGPUSceneWaterFlow *flow) {
    if (flow->flow == NULL) {
        return "flow (the flow map) is NULL";
    }
    for (int index = 0; index < 4; ++index) {
        if (!isfinite(flow->world_to_uv[index])) {
            return "world_to_uv must be finite";
        }
    }
    if (!isfinite(flow->texture_per_world[0]) || !isfinite(flow->texture_per_world[1])) {
        return "texture_per_world must be finite";
    }
    if (!isfinite(flow->speed_scale)) {
        return "speed_scale must be finite";
    }
    if (!isfinite(flow->period) || !(flow->period > 0.0f)) {
        return "period must be finite and above 0";
    }
    if (!isfinite(flow->strength)) {
        return "strength must be finite";
    }
    if (!isfinite(flow->foam)) {
        return "foam must be finite";
    }
    if (!isfinite(flow->time)) {
        return "time must be finite";
    }
    /* The shader's world displacement is speed_scale times an age below the period: it must stay finite too (an
       overflow to infinity would make a 0 times it NaN). */
    if (!isfinite(flow->speed_scale * flow->period)) {
        return "speed_scale times period overflows a float";
    }
    if ((flow->flags & ~BTBH_GPU_WATER_FLOW_KNOWN_FLAGS) != 0u) {
        return "flags must be 0";
    }
    if (flow->reserved[0] != 0u || flow->reserved[1] != 0u) {
        return "reserved must be 0";
    }
    return NULL;
}

/* What is wrong with the flow map's kind, or NULL: it must be a 2D RGBA8 UNORM texture (BTBH_GPU_TEXTURE_COLOR_SPACE_
   LINEAR: an sRGB one would decode its velocities as colours), not an array and not a heightfield. */
static inline const char *btbh_gpu_water_flow_texture_problem(const BTBHGPUTexture *texture) {
    if (btbh_gpu_texture_is_array(texture)) {
        return "flow is a 2D array texture (only world_detail_table.map_layers takes one)";
    }
    if (btbh_gpu_texture_is_heightfield(texture)) {
        return "flow is a heightfield (only height_lift.heightfield takes one)";
    }
    if (texture->format == SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB) {
        return "flow is an sRGB texture; it must be RGBA8 UNORM (BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR)";
    }
    if (texture->format != SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM) {
        return "flow isn't an RGBA8 UNORM texture";
    }
    return NULL;
}

/* What a batch with a flow may not be, or NULL (outside a lean frame: a lean frame ignores the flow and checks none of
   it). The flow map takes the world detail's albedo slot and its block, so a world_detail with a texture and a
   world_detail_table with map_layers are refused beside it; a refracting batch, a lit particle and an FX card sample no
   material of their own through the scene shader. The _flow twins are the six plain lit files' alone (RFC 0035's
   decision 10), so a batch that would draw with a cover file (a cover bit, still ice) or a _fade file (the height
   fade's bit) is refused too, and one with the soft fade's bit or IN_VOLUMES, whose looks only the fast unlit
   shader's _soft and _volumes files draw (decision 15). The packed controls times the longest age (the period) must
   stay finite (an overflow would make a 0 times it NaN). */
static inline const char *btbh_gpu_water_flow_batch_problem(const BTBHGPUSceneGeometryBatch *batch) {
    if (btbh_gpu_world_detail_maps(batch->world_detail) != 0u) {
        return "the batch has a world_detail with a texture too (the flow map takes its place); set one or the other";
    }
    if (batch->world_detail_table != NULL && batch->world_detail_table->map_layers != NULL) {
        return "the batch has a world_detail_table with map_layers too (the flow map takes the world detail's place); "
            "set one or the other";
    }
    if (batch->surface_variant == BTBH_GPU_SCENE_SURFACE_REFRACT) {
        return "a refracting batch (surface_variant REFRACT) samples no material to flow";
    }
    if (batch->surface_variant == BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE) {
        return "a lit particle (surface_variant LIT_PARTICLE) draws with its own shader, which takes no flow";
    }
    if (batch->surface_variant == BTBH_GPU_SCENE_SURFACE_FX_CARD) {
        return "an FX card (surface_variant FX_CARD) draws with its own shader, which takes no flow";
    }
    if (batch->surface_variant == BTBH_GPU_SCENE_SURFACE_ICE) {
        return "still ice (surface_variant ICE) draws with the cover files, which have no _flow twin";
    }
    if ((batch->flags2 & (BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1)) != 0u) {
        return "the batch has a cover bit (flags2 COVER_0 or COVER_1), and the cover files have no _flow twin";
    }
    if ((batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE) != 0u) {
        return "the batch has the height fade's bit (flags2 HEIGHT_FADE), and the _fade files have no _flow twin";
    }
    if ((batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE) != 0u) {
        return "the batch has the soft fade's bit (flags2 SOFT_FADE), which only the _soft files draw (the fast "
            "unlit shader's and the scene files' twins), and they have no _flow twin";
    }
    if ((batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES) != 0u) {
        return "the batch has flags2 IN_VOLUMES, whose look only the _volumes files draw, and they have no _flow twin";
    }
    const BTBHGPUSceneWaterFlow *flow = batch->water_flow;
    if (flow != NULL) {
        const float along_u = flow->speed_scale * flow->texture_per_world[0] * batch->uv_scale_x;
        const float along_v = flow->speed_scale * flow->texture_per_world[1] * batch->uv_scale_y;
        if (!isfinite(along_u * flow->period) || !isfinite(along_v * flow->period)) {
            return "speed_scale times texture_per_world, the batch's uv_scale and period overflows a float";
        }
    }
    return NULL;
}

/* Whether a batch has a flow to draw (the scene's btbh_gpu_scene_batch_flows: outside a lean frame, which draws it as
   with water_flow NULL). Only such a batch draws with a _flow twin (never the fast unlit shader), sets the bit and the
   block, binds the map and needs 0.43.0's shaders. A batch the scene refuses (btbh_gpu_water_flow_batch_problem) never
   gets this far; the variants are excluded here all the same. */
static inline bool btbh_gpu_water_flow_active(const BTBHGPUSceneGeometryBatch *batch) {
    return batch != NULL &&
        batch->water_flow != NULL &&
        batch->water_flow->flow != NULL &&
        batch->surface_variant != BTBH_GPU_SCENE_SURFACE_REFRACT &&
        batch->surface_variant != BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE &&
        batch->surface_variant != BTBH_GPU_SCENE_SURFACE_FX_CARD;
}

/* ----------------------------------------------------------------------------------------------- the phases */

/* The two phases at the host's clock (Vlachos, "Water Flow in Portal 2", SIGGRAPH 2010): phase 0's place in its cycle
   p0 = fract(time / period), phase 1's p1 = fract(p0 + 1/2), and phase 1's weight w = |1 - 2 p0| (phase 0 counts
   1 - w). Each phase weighs 0 at its own reset (p0 = 0 for phase 0, p0 = 1/2 for phase 1), so the jump back of its
   displacement never shows; the weights always sum to 1. In double, so a clock hours long keeps its fraction; p0 and
   p1 lie in [0, 1) (a fraction that rounds to 1 as a float counts as 0). */
static inline void btbh_gpu_water_flow_phases(
    float time,
    float period,
    float *phase0,
    float *phase1,
    float *weight
) {
    const double cycles = (double)time / (double)period;
    float p0 = (float)(cycles - floor(cycles));
    if (!(p0 < 1.0f) || !(p0 >= 0.0f)) {
        p0 = 0.0f;
    }
    double second = (double)p0 + 0.5;
    if (second >= 1.0) {
        second -= 1.0;
    }
    float p1 = (float)second;
    if (!(p1 < 1.0f)) {
        p1 = 0.0f;
    }
    *phase0 = p0;
    *phase1 = p1;
    *weight = (float)fabs(1.0 - 2.0 * (double)p0);
}

/* The batch extension's water-flow block (production_model.frag.hlsl, BatchExtension) for a batch that draws its flow
   (btbh_gpu_water_flow_active), after btbh_gpu_world_detail_pack, whose tiles and controls are 0 for such a batch:
   - tiles: world_to_uv (u scale, v scale, u offset, v offset);
   - controls: xy the texture's velocity at a unit of flow, in repeats a second (speed_scale x texture_per_world x the
     batch's uv_scale_x, _y); z speed_scale (world units a second); w strength, clamped to 0..1;
   - mode x: BTBH_GPU_WATER_FLOW_MAP added;
   - phases: x and y each phase's age in seconds (p0 and p1 times the period), z phase 1's weight, w the foam's gain
     (below 0 counts as 0).
   The flow must have passed btbh_gpu_water_flow_problem. */
static inline void btbh_gpu_water_flow_pack(
    const BTBHGPUSceneGeometryBatch *batch,
    float tiles[4],
    float controls[4],
    uint32_t mode[4],
    float phases[4]
) {
    const BTBHGPUSceneWaterFlow *flow = batch->water_flow;
    for (int index = 0; index < 4; ++index) {
        tiles[index] = flow->world_to_uv[index];
    }
    controls[0] = flow->speed_scale * flow->texture_per_world[0] * batch->uv_scale_x;
    controls[1] = flow->speed_scale * flow->texture_per_world[1] * batch->uv_scale_y;
    controls[2] = flow->speed_scale;
    controls[3] = flow->strength < 0.0f ? 0.0f : (flow->strength > 1.0f ? 1.0f : flow->strength);
    mode[0] |= BTBH_GPU_WATER_FLOW_MAP;
    float p0 = 0.0f;
    float p1 = 0.0f;
    float weight = 0.0f;
    btbh_gpu_water_flow_phases(flow->time, flow->period, &p0, &p1, &weight);
    phases[0] = p0 * flow->period;
    phases[1] = p1 * flow->period;
    phases[2] = weight;
    phases[3] = flow->foam > 0.0f ? flow->foam : 0.0f;
}

/* ----------------------------------------- the copy of production_model.frag's btbh_water_flow (keep in step) */

typedef struct BTBHGPUWaterFlowShift {
    /* Each phase's displacement in texture repeats, subtracted from the batch's texture coordinate. */
    float texture[2][2];
    /* The same displacement in world units along x and z, subtracted from the water surfaces' position. */
    float world[2][2];
    /* Phase 1's share of the blend (phase 0 takes 1 - weight). */
    float weight;
    /* How far the albedo goes to white (and the roughness to 1): b x foam x a, clamped to 0..1. */
    float foam;
} BTBHGPUWaterFlowShift;

/* The shift at a pixel whose flow map reads rgba (each 0..1), from the packed block's controls and phases: the velocity
   (rg x 2 - 1) x a; each phase's displacement the velocity times its age, in repeats (times controls xy) and in world
   units (times controls z); a displacement longer than strength repeats is scaled down to strength, and its world
   displacement with it. */
static inline void btbh_gpu_water_flow_shift(
    const float rgba[4],
    const float controls[4],
    const float phases[4],
    BTBHGPUWaterFlowShift *shift
) {
    const float velocity[2] = {
        (rgba[0] * 2.0f - 1.0f) * rgba[3],
        (rgba[1] * 2.0f - 1.0f) * rgba[3]
    };
    const float strength = controls[3];
    for (int phase = 0; phase < 2; ++phase) {
        const float age = phases[phase];
        float texture[2] = { velocity[0] * controls[0] * age, velocity[1] * controls[1] * age };
        float world[2] = { velocity[0] * (controls[2] * age), velocity[1] * (controls[2] * age) };
        const float length = sqrtf(texture[0] * texture[0] + texture[1] * texture[1]);
        const float keep = length > strength ? strength / length : 1.0f;
        for (int axis = 0; axis < 2; ++axis) {
            shift->texture[phase][axis] = texture[axis] * keep;
            shift->world[phase][axis] = world[axis] * keep;
        }
    }
    shift->weight = phases[2];
    const float foam = rgba[2] * phases[3] * rgba[3];
    shift->foam = foam < 0.0f ? 0.0f : (foam > 1.0f ? 1.0f : foam);
}

#endif
