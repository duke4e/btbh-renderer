#ifndef BTBH_GPU_EFFECT_VOLUME_H
#define BTBH_GPU_EFFECT_VOLUME_H

/* PILOT (branch pilot/effect-volumes): BTBH_GPU_SCENE_SURFACE_EFFECT_VOLUME's checks, its files' names, the effects'
 * stages and the noise lattice the effects sample (rustlab's SFX Lab's, the same bytes). btbh_gpu_scene.c and the
 * effect volume smoke include it. */

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_height_lift.h"
#include "btbh_gpu_world_detail.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The noise lattice's side (64^3 R8, linear, repeat). */
#define BTBH_GPU_EFFECT_VOLUME_NOISE_SIDE 64u

static inline bool btbh_gpu_effect_volume(const BTBHGPUSceneGeometryBatch *batch) {
    return batch->surface_variant == BTBH_GPU_SCENE_SURFACE_EFFECT_VOLUME;
}

/* The batch's kind (surface_parameters0[0], whole and in range: btbh_gpu_effect_volume_problem checks it first). */
static inline uint32_t btbh_gpu_effect_volume_kind(const BTBHGPUSceneGeometryBatch *batch) {
    return (uint32_t)batch->surface_parameters0[0];
}

/* The kind's fragment file's stem: production_effect_volume_<stem>.frag. */
static inline const char *btbh_gpu_effect_volume_stem(uint32_t kind) {
    static const char *const stems[BTBH_GPU_SCENE_EFFECT_VOLUME_COUNT] = {
        "inferno",
        "stone_eruption",
        "waterspout",
        "slime_splash",
    };
    return kind < (uint32_t)BTBH_GPU_SCENE_EFFECT_VOLUME_COUNT ? stems[kind] : NULL;
}

/* The kind's stage (production_effect_volume_stage.hlsli's, the effect's own units): lo and hi, 3 floats each. */
static inline void btbh_gpu_effect_volume_stage(uint32_t kind, float lo[3], float hi[3]) {
    static const float stages[BTBH_GPU_SCENE_EFFECT_VOLUME_COUNT][6] = {
        { -0.5f, 0.0f, -0.5f, 0.5f, 1.05f, 0.5f },
        { -0.62f, -0.04f, -0.62f, 0.62f, 1.0f, 0.62f },
        { -0.48f, -0.07f, -0.48f, 0.48f, 0.75f, 0.48f },
        { -0.47f, -0.03f, -0.47f, 0.47f, 0.8f, 0.47f },
    };
    const uint32_t k = kind < (uint32_t)BTBH_GPU_SCENE_EFFECT_VOLUME_COUNT ? kind : 0u;
    for (uint32_t axis = 0u; axis < 3u; ++axis) {
        lo[axis] = stages[k][axis];
        hi[axis] = stages[k][3u + axis];
    }
}

/* Why an effect volume can't draw, or NULL. The batch's floats are finite here (the batch checks refuse any that
   isn't first). */
static inline const char *btbh_gpu_effect_volume_problem(const BTBHGPUSceneGeometryBatch *batch) {
    const float kind = batch->surface_parameters0[0];
    if (!(kind >= 0.0f) || kind >= (float)BTBH_GPU_SCENE_EFFECT_VOLUME_COUNT || (float)(uint32_t)kind != kind) {
        return "surface_parameters0[0], the effect's kind, must be a whole number below "
            "BTBH_GPU_SCENE_EFFECT_VOLUME_COUNT";
    }
    const float quality = batch->surface_parameters0[1];
    if (quality != 0.0f && (quality < 0.25f || quality > 2.0f)) {
        return "surface_parameters0[1], the quality, must be 0 (as 1) or 0.25..2";
    }
    if (batch->surface_parameters0[2] != 0.0f || batch->surface_parameters0[3] != 0.0f ||
        batch->surface_parameters1[0] != 0.0f || batch->surface_parameters1[1] != 0.0f ||
        batch->surface_parameters1[2] != 0.0f || batch->surface_parameters1[3] != 0.0f) {
        return "surface_parameters0[2..3] and surface_parameters1 must be 0";
    }
    if (batch->animation_library != NULL || batch->animation_pose != NULL) {
        return "an effect volume's box isn't skinned: animation_library and animation_pose must be NULL";
    }
    if (batch->unlit_enabled == 0u) {
        return "an effect volume is unlit: unlit_enabled must be 1, 2 or 3";
    }
    if (batch->blend_mode != BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA) {
        return "an effect volume blends premultiplied: blend_mode must be BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA";
    }
    if (batch->depth_compare != BTBH_GPU_SCENE_DEPTH_ALWAYS || batch->cull_mode != BTBH_GPU_SCENE_CULL_FRONT) {
        return "an effect volume draws its box's back faces untested (the scene's distance stops its rays): "
            "depth_compare must be BTBH_GPU_SCENE_DEPTH_ALWAYS and cull_mode BTBH_GPU_SCENE_CULL_FRONT";
    }
    if (btbh_gpu_height_lift_active(batch)) {
        return "an effect volume takes no height_lift (place its box)";
    }
    if (btbh_gpu_world_detail_maps(batch->world_detail) != 0u ||
        (batch->world_detail_table != NULL && batch->world_detail_table->map_layers != NULL)) {
        return "an effect volume takes no world_detail with a texture or world_detail_table with map_layers";
    }
    if (((uint32_t)batch->flags & (BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT | BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR |
            BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW)) != 0u) {
        return "an effect volume takes none of the instance flags (UV_RECT, LIGHT_FACTOR, PARTICLE_SHADOW): custom x is "
            "its clock";
    }
    if (batch->flags2 != 0u) {
        return "an effect volume takes none of flags2's bits (its rays stop at the scene without SOFT_FADE)";
    }
    return NULL;
}

/* SFX Lab's lattice (sfxlab/src/render.rs, Noise::new): 64^3 bytes, x fastest, then y, then z, each the top byte of
   a xorshift32 stream seeded 0x12ce45d7. */
static inline void btbh_gpu_effect_volume_noise_bytes(uint8_t *bytes) {
    uint32_t state = 0x12ce45d7u;
    const size_t count = (size_t)BTBH_GPU_EFFECT_VOLUME_NOISE_SIDE * BTBH_GPU_EFFECT_VOLUME_NOISE_SIDE *
        BTBH_GPU_EFFECT_VOLUME_NOISE_SIDE;
    for (size_t index = 0u; index < count; ++index) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        bytes[index] = (uint8_t)(state >> 24);
    }
}

#endif
