#ifndef BTBH_GPU_CEL_H
#define BTBH_GPU_CEL_H

/* The cel look on the CPU (RFC 0036 phase 1, since 0.44.0): the setter's checks, the starting set, the words the scene
   files' _cel twins read in fragment slot 3 after the cover's (BTBHGPUCelUniforms), the post tail's grading float4
   and the resolves' AO steps, used by the renderer and the tests; and the shaders' arithmetic
   (production_model.frag.hlsl's cel path, production_tonemap.hlsli's grade, the output passes' posterize, the resolves'
   steps) in the same order, for the tests. Header only, no SDL. */

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_cover.h"

#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* The items the scene files draw (all but GRADE), phase 1's bits and phase 2's (refused). */
#define BTBH_CEL_SHADING_BITS \
    ((uint32_t)(BTBH_GPU_SCENE_CEL_BANDS | BTBH_GPU_SCENE_CEL_HARD_SHADOWS | BTBH_GPU_SCENE_CEL_SHADOW_TINT | \
        BTBH_GPU_SCENE_CEL_SPECULAR | BTBH_GPU_SCENE_CEL_AMBIENT | BTBH_GPU_SCENE_CEL_AO_STEPS | \
        BTBH_GPU_SCENE_CEL_RIM))
#define BTBH_CEL_PHASE1_BITS (BTBH_CEL_SHADING_BITS | (uint32_t)BTBH_GPU_SCENE_CEL_GRADE)
#define BTBH_CEL_PHASE2_BITS ((uint32_t)(BTBH_GPU_SCENE_CEL_INK | BTBH_GPU_SCENE_CEL_INK_GROUP))
/* The zero values' meanings. */
#define BTBH_CEL_DEFAULT_BAND_COUNT 3u
#define BTBH_CEL_DEFAULT_BAND_SOFTNESS (1.0f / 32.0f)
#define BTBH_CEL_DEFAULT_RIM_WIDTH 0.6f
#define BTBH_CEL_DEFAULT_RIM_SOFTNESS 0.05f
/* specular_roughness 0's meaning (0.45.0, decision 24): the hard highlight full up to roughness 0.5. */
#define BTBH_CEL_DEFAULT_SPECULAR_ROUGHNESS 0.5f
/* PBR Neutral's own compression start and desaturation (production_tonemap.hlsli). */
#define BTBH_CEL_PBR_NEUTRAL_START (0.8f - 0.04f)
#define BTBH_CEL_PBR_NEUTRAL_DESATURATION 0.15f
#define BTBH_CEL_SHOULDER_MAX 0.95f
/* The fields' ranges. */
#define BTBH_CEL_SHADE_MAX 4.0f
#define BTBH_CEL_SOFTNESS_MAX 0.5f
#define BTBH_CEL_STRENGTH_MAX 16.0f
#define BTBH_CEL_TINT_MAX 2.0f
#define BTBH_CEL_AO_STEPS_MAX 8u
#define BTBH_CEL_POSTERIZE_MAX 32u
/* MaterialPBR.unlit_enabled bit 11: the draw takes the look (production_model.frag.hlsl's btbh_cel_draw). */
#define BTBH_CEL_DRAW_BIT 2048u
/* MaterialPBR.unlit_enabled bit 12, with bit 11 only (0.45.0, decision 25): the batch's band normal is its face's
   (BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL; production_model.frag.hlsl's btbh_cel_face_normal_bit). */
#define BTBH_CEL_FACE_NORMAL_BIT 4096u
/* BTBHGPUSceneGeometryBatch.detail_parameters[3]'s glass and lamp lens, which keep today's look. */
#define BTBH_CEL_DETAIL_GLASS 5u
#define BTBH_CEL_DETAIL_LAMP_LENS 6u

/* The look's words in the _cel twins' fragment slot 3, after the cover's 128 bytes (production_model.frag.hlsl's
   SurfaceCover, cel_*). 112 bytes (96 in 0.44.0). All zero with no shading bit. */
typedef struct BTBHGPUCelUniforms {
    uint32_t flags[4];      /* x the look's shading bits; yzw 0 */
    float bands[4];         /* x, y the thresholds (y = x with two bands), z the edges' half-width, w normal detail */
    float shades[4];        /* xyz the three bands' shades (two bands: [0], [2], [2]), w the specular threshold */
    float tint[4];          /* xyz the shadow tint, w the specular strength */
    /* x the gradient, y the reflection, z the AO steps (0 without AO_STEPS), w the rim's softness */
    float ambient[4];
    float rim[4];           /* xyz the rim's colour times its strength (times the sun's share), w its width */
    /* x the highlight's knee, specular_roughness^4 (decision 24: the strength times min(1, x / roughness^4)); yzw 0
       (since 0.45.0) */
    float options[4];
} BTBHGPUCelUniforms;

/* Fragment slot 3 of the _cel twins (decision 19): the cover's block, then the look's. 240 bytes (224 in 0.44.0),
   pushed whole once a pass. */
typedef struct BTBHGPUCoverCelUniforms {
    BTBHGPUCoverUniforms cover;
    BTBHGPUCelUniforms cel;
} BTBHGPUCoverCelUniforms;

/* ---------------------------------------------------------------------------------------------- the setter's checks */

typedef struct BTBHCelRange {
    const char *name;
    float value;
    float low;
    float high;
    uint32_t bits;          /* the items whose bit makes the range apply (0: always finite only) */
} BTBHCelRange;

/* Why a look is refused, or true (NULL clears: always taken). message names the field. */
static inline bool btbh_cel_check(const BTBHGPUSceneCelLook *look, char *message, size_t capacity) {
    if (look == NULL) {
        return true;
    }
    if ((look->flags & BTBH_CEL_PHASE2_BITS) != 0u) {
        (void)snprintf(message, capacity, "Cel look: flags %s is RFC 0036 phase 2's (0.45.0) and is refused in this "
            "release", (look->flags & (uint32_t)BTBH_GPU_SCENE_CEL_INK) != 0u ? "INK" : "INK_GROUP");
        return false;
    }
    if ((look->flags & ~BTBH_CEL_PHASE1_BITS) != 0u) {
        (void)snprintf(message, capacity, "Cel look: flags has an unknown bit (0x%x)",
            (unsigned)(look->flags & ~BTBH_CEL_PHASE1_BITS));
        return false;
    }
    const uint32_t bands = (uint32_t)BTBH_GPU_SCENE_CEL_BANDS;
    const uint32_t hard = (uint32_t)BTBH_GPU_SCENE_CEL_HARD_SHADOWS;
    const uint32_t tint = (uint32_t)BTBH_GPU_SCENE_CEL_SHADOW_TINT;
    const uint32_t specular = (uint32_t)BTBH_GPU_SCENE_CEL_SPECULAR;
    const uint32_t ambient = (uint32_t)BTBH_GPU_SCENE_CEL_AMBIENT;
    const uint32_t rim = (uint32_t)BTBH_GPU_SCENE_CEL_RIM;
    const uint32_t grade = (uint32_t)BTBH_GPU_SCENE_CEL_GRADE;
    const BTBHCelRange ranges[] = {
        {"band_thresholds[0]", look->band_thresholds[0], 0.0f, 1.0f, bands},
        {"band_thresholds[1]", look->band_thresholds[1], 0.0f, 1.0f, bands},
        {"band_shades[0]", look->band_shades[0], 0.0f, BTBH_CEL_SHADE_MAX, bands},
        {"band_shades[1]", look->band_shades[1], 0.0f, BTBH_CEL_SHADE_MAX, bands},
        {"band_shades[2]", look->band_shades[2], 0.0f, BTBH_CEL_SHADE_MAX, bands},
        {"band_softness", look->band_softness, 0.0f, BTBH_CEL_SOFTNESS_MAX, bands | hard | specular},
        {"normal_detail", look->normal_detail, 0.0f, 1.0f, bands | ambient | rim},
        {"specular_threshold", look->specular_threshold, 0.0f, 1.0f, specular},
        {"specular_strength", look->specular_strength, 0.0f, BTBH_CEL_STRENGTH_MAX, specular},
        {"specular_roughness", look->specular_roughness, 0.0f, 1.0f, specular},
        {"shadow_tint[0]", look->shadow_tint[0], 0.0f, BTBH_CEL_TINT_MAX, tint},
        {"shadow_tint[1]", look->shadow_tint[1], 0.0f, BTBH_CEL_TINT_MAX, tint},
        {"shadow_tint[2]", look->shadow_tint[2], 0.0f, BTBH_CEL_TINT_MAX, tint},
        {"ambient_gradient", look->ambient_gradient, 0.0f, 1.0f, ambient},
        {"ambient_reflection", look->ambient_reflection, 0.0f, 1.0f, ambient},
        {"rim_color[0]", look->rim_color[0], 0.0f, 1.0f, rim},
        {"rim_color[1]", look->rim_color[1], 0.0f, 1.0f, rim},
        {"rim_color[2]", look->rim_color[2], 0.0f, 1.0f, rim},
        {"rim_strength", look->rim_strength, 0.0f, BTBH_CEL_STRENGTH_MAX, rim},
        {"rim_width", look->rim_width, 0.0f, 1.0f, rim},
        {"rim_softness", look->rim_softness, 0.0f, BTBH_CEL_SOFTNESS_MAX, rim},
        {"rim_sun_energy", look->rim_sun_energy, 0.0f, FLT_MAX, rim},
        {"vibrance", look->vibrance, -1.0f, 1.0f, grade},
        {"tone_keep_saturation", look->tone_keep_saturation, 0.0f, 1.0f, grade},
        {"tone_shoulder_start", look->tone_shoulder_start, 0.0f, BTBH_CEL_SHOULDER_MAX, grade},
        {"ink_color[0]", look->ink_color[0], 0.0f, 0.0f, 0u},
        {"ink_color[1]", look->ink_color[1], 0.0f, 0.0f, 0u},
        {"ink_color[2]", look->ink_color[2], 0.0f, 0.0f, 0u},
        {"ink_opacity", look->ink_opacity, 0.0f, 0.0f, 0u},
        {"ink_thickness", look->ink_thickness, 0.0f, 0.0f, 0u},
        {"ink_depth_threshold", look->ink_depth_threshold, 0.0f, 0.0f, 0u},
        {"ink_crease_degrees", look->ink_crease_degrees, 0.0f, 0.0f, 0u},
        {"ink_fade_start", look->ink_fade_start, 0.0f, 0.0f, 0u},
        {"ink_fade_end", look->ink_fade_end, 0.0f, 0.0f, 0u},
        {"ink_group_color[0]", look->ink_group_color[0], 0.0f, 0.0f, 0u},
        {"ink_group_color[1]", look->ink_group_color[1], 0.0f, 0.0f, 0u},
        {"ink_group_color[2]", look->ink_group_color[2], 0.0f, 0.0f, 0u},
        {"ink_group_opacity", look->ink_group_opacity, 0.0f, 0.0f, 0u},
        {"ink_group_thickness", look->ink_group_thickness, 0.0f, 0.0f, 0u},
    };
    for (size_t field = 0u; field < sizeof(ranges) / sizeof(ranges[0]); ++field) {
        const BTBHCelRange *range = &ranges[field];
        if (!isfinite(range->value)) {
            (void)snprintf(message, capacity, "Cel look: %s is not finite", range->name);
            return false;
        }
        if ((look->flags & range->bits) != 0u && (range->value < range->low || range->value > range->high)) {
            (void)snprintf(message, capacity, "Cel look: %s is outside %g..%g", range->name, (double)range->low,
                (double)range->high);
            return false;
        }
    }
    if ((look->flags & bands) != 0u) {
        if (look->band_count != 0u && look->band_count != 2u && look->band_count != 3u) {
            (void)snprintf(message, capacity, "Cel look: band_count %u is not 0, 2 or 3", (unsigned)look->band_count);
            return false;
        }
        if (look->band_count != 2u && look->band_thresholds[1] < look->band_thresholds[0]) {
            (void)snprintf(message, capacity, "Cel look: band_thresholds[1] is below band_thresholds[0]");
            return false;
        }
    }
    if ((look->flags & (uint32_t)BTBH_GPU_SCENE_CEL_AO_STEPS) != 0u &&
        (look->ao_steps < 1u || look->ao_steps > BTBH_CEL_AO_STEPS_MAX)) {
        (void)snprintf(message, capacity, "Cel look: ao_steps %u is outside 1..%u", (unsigned)look->ao_steps,
            (unsigned)BTBH_CEL_AO_STEPS_MAX);
        return false;
    }
    if ((look->flags & grade) != 0u && look->posterize_levels != 0u &&
        (look->posterize_levels < 2u || look->posterize_levels > BTBH_CEL_POSTERIZE_MAX)) {
        (void)snprintf(message, capacity, "Cel look: posterize_levels %u is not 0 or 2..%u",
            (unsigned)look->posterize_levels, (unsigned)BTBH_CEL_POSTERIZE_MAX);
        return false;
    }
    for (size_t index = 0u; index < sizeof(look->reserved) / sizeof(look->reserved[0]); ++index) {
        if (look->reserved[index] != 0u) {
            (void)snprintf(message, capacity, "Cel look: reserved[%u] is not 0", (unsigned)index);
            return false;
        }
    }
    return true;
}

/* RFC 0036's starting set (its decision 8; btbh_gpu_scene_cel_look_defaults). */
static inline void btbh_cel_defaults(BTBHGPUSceneCelLook *look) {
    memset(look, 0, sizeof(*look));
    look->flags = (uint32_t)(BTBH_GPU_SCENE_CEL_BANDS | BTBH_GPU_SCENE_CEL_SPECULAR | BTBH_GPU_SCENE_CEL_AMBIENT |
        BTBH_GPU_SCENE_CEL_AO_STEPS | BTBH_GPU_SCENE_CEL_RIM | BTBH_GPU_SCENE_CEL_GRADE);
    look->band_count = 3u;
    look->band_thresholds[0] = 0.2f;
    look->band_thresholds[1] = 0.55f;
    look->band_shades[0] = 0.35f;
    look->band_shades[1] = 0.7f;
    look->band_shades[2] = 1.0f;
    look->band_softness = BTBH_CEL_DEFAULT_BAND_SOFTNESS;
    look->normal_detail = 0.3f;
    look->specular_threshold = 0.5f;
    look->specular_strength = 0.6f;
    look->specular_roughness = BTBH_CEL_DEFAULT_SPECULAR_ROUGHNESS;
    look->shadow_tint[0] = 1.0f;
    look->shadow_tint[1] = 1.0f;
    look->shadow_tint[2] = 1.0f;
    look->ambient_gradient = 0.25f;
    look->ambient_reflection = 0.2f;
    look->ao_steps = 3u;
    look->rim_color[0] = 1.0f;
    look->rim_color[1] = 1.0f;
    look->rim_color[2] = 1.0f;
    look->rim_strength = 0.4f;
    look->rim_width = BTBH_CEL_DEFAULT_RIM_WIDTH;
    look->rim_softness = BTBH_CEL_DEFAULT_RIM_SOFTNESS;
    look->vibrance = 0.2f;
    look->tone_keep_saturation = 1.0f;
    look->tone_shoulder_start = 0.85f;
    look->posterize_levels = 0u;
    look->ink_color[0] = 0.0f;
    look->ink_color[1] = 0.0f;
    look->ink_color[2] = 0.0f;
    look->ink_opacity = 0.9f;
    look->ink_thickness = 1.5f;
    look->ink_depth_threshold = 0.03f;
    look->ink_crease_degrees = 45.0f;
    look->ink_fade_start = 120.0f;
    look->ink_fade_end = 220.0f;
}

/* ------------------------------------------------------------------------------------------- what a frame takes */

/* The look's shading bits (0: no scene file reads its words, and no draw sets BTBH_CEL_DRAW_BIT). */
static inline uint32_t btbh_cel_shading(const BTBHGPUSceneCelLook *look) {
    return look != NULL ? look->flags & BTBH_CEL_SHADING_BITS : 0u;
}

/* RIM's share at a sun of `sun_energy` (BTBHGPUSceneLighting.directional_energy): 1 with rim_sun_energy 0, else
   min(1, sun_energy / rim_sun_energy) (decision 26), 0 for a sun of 0 or less. */
static inline float btbh_cel_rim_sun(const BTBHGPUSceneCelLook *look, float sun_energy) {
    if (look == NULL || !(look->rim_sun_energy > 0.0f)) {
        return 1.0f;
    }
    return sun_energy >= look->rim_sun_energy ? 1.0f : fmaxf(sun_energy / look->rim_sun_energy, 0.0f);
}

/* The words of fragment slot 3's cel part for a frame whose sun's energy is `sun_energy`, all zero with no shading
   bit. */
static inline void btbh_cel_pack(const BTBHGPUSceneCelLook *look, float sun_energy, BTBHGPUCelUniforms *uniforms) {
    memset(uniforms, 0, sizeof(*uniforms));
    const uint32_t shading = btbh_cel_shading(look);
    if (shading == 0u) {
        return;
    }
    const bool two = look->band_count == 2u;
    uniforms->flags[0] = shading;
    uniforms->bands[0] = look->band_thresholds[0];
    uniforms->bands[1] = two ? look->band_thresholds[0] : look->band_thresholds[1];
    uniforms->bands[2] = look->band_softness > 0.0f ? look->band_softness : BTBH_CEL_DEFAULT_BAND_SOFTNESS;
    uniforms->bands[3] = look->normal_detail;
    uniforms->shades[0] = look->band_shades[0];
    uniforms->shades[1] = two ? look->band_shades[2] : look->band_shades[1];
    uniforms->shades[2] = look->band_shades[2];
    uniforms->shades[3] = look->specular_threshold;
    uniforms->tint[0] = look->shadow_tint[0];
    uniforms->tint[1] = look->shadow_tint[1];
    uniforms->tint[2] = look->shadow_tint[2];
    uniforms->tint[3] = look->specular_strength;
    uniforms->ambient[0] = look->ambient_gradient;
    uniforms->ambient[1] = look->ambient_reflection;
    uniforms->ambient[2] = (shading & (uint32_t)BTBH_GPU_SCENE_CEL_AO_STEPS) != 0u ? (float)look->ao_steps : 0.0f;
    uniforms->ambient[3] = look->rim_softness > 0.0f ? look->rim_softness : BTBH_CEL_DEFAULT_RIM_SOFTNESS;
    /* (Decision 26: the strength times the sun's share, exactly 1 without rim_sun_energy or at its sun and up.) */
    const float rim_strength = look->rim_strength * btbh_cel_rim_sun(look, sun_energy);
    uniforms->rim[0] = look->rim_color[0] * rim_strength;
    uniforms->rim[1] = look->rim_color[1] * rim_strength;
    uniforms->rim[2] = look->rim_color[2] * rim_strength;
    uniforms->rim[3] = look->rim_width > 0.0f ? look->rim_width : BTBH_CEL_DEFAULT_RIM_WIDTH;
    /* (Clamped to 1: without SPECULAR the field is unchecked and the word unused, and a huge value would pack +inf.
       Squared twice, as the shader squares the roughness's alpha: a roughness at the knee compares equal.) */
    const float knee = look->specular_roughness > 0.0f ? fminf(look->specular_roughness, 1.0f)
                                                       : BTBH_CEL_DEFAULT_SPECULAR_ROUGHNESS;
    const float knee_squared = knee * knee;
    uniforms->options[0] = knee_squared * knee_squared;
}

/* The post tail's grading float4 for a frame tone-mapped with `tonemap_mode` (after hdr_misc, byte 304 of the post
   block): x vibrance, y keep saturation, z the compression's start (0: PBR Neutral's own), w the posterize levels; all
   zero without GRADE (the passes then grade as before). y and z are PBR Neutral's: with Reinhard or ACES they are 0
   whatever the look holds (decision 21: ignored there, not refused), so such a frame draws as with them at 0. */
static inline void btbh_cel_grade_pack(const BTBHGPUSceneCelLook *look, uint32_t tonemap_mode, float grade[4]) {
    memset(grade, 0, 4u * sizeof(float));
    if (look == NULL || (look->flags & (uint32_t)BTBH_GPU_SCENE_CEL_GRADE) == 0u) {
        return;
    }
    const bool neutral = tonemap_mode == (uint32_t)BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
    grade[0] = look->vibrance;
    grade[1] = neutral ? look->tone_keep_saturation : 0.0f;
    grade[2] = neutral ? look->tone_shoulder_start : 0.0f;
    grade[3] = (float)look->posterize_levels;
}

/* RFC 0036 decision 19: the frame draws the post tail's _cel twins (a grading word isn't 0); otherwise the plain files,
   which grade as 0.43.0's did (GRADE with every word 0 draws the same frame, and so does GRADE with only the tone
   fields under Reinhard or ACES). */
static inline bool btbh_cel_grades(const BTBHGPUSceneCelLook *look, uint32_t tonemap_mode) {
    float grade[4];
    btbh_cel_grade_pack(look, tonemap_mode, grade);
    return grade[0] != 0.0f || grade[1] != 0.0f || grade[2] != 0.0f || grade[3] != 0.0f;
}

/* PBR Neutral's compression start the frame grades with, above 0 when the look moves it (GRADE and a shoulder); 0 for
   its own (and for the other tone mappers, which ignore the field: decision 21). */
static inline float btbh_cel_tone_start(const BTBHGPUSceneCelLook *look, uint32_t tonemap_mode) {
    if (look == NULL || (look->flags & (uint32_t)BTBH_GPU_SCENE_CEL_GRADE) == 0u ||
        tonemap_mode != (uint32_t)BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL) {
        return 0.0f;
    }
    return look->tone_shoulder_start;
}

/* The resolves' AO steps (hbao_options.z, the SSAO resolve's ao_resolve.x): 0 none, else 1..8. Not 0: the frame
   draws the resolves' _cel twins (decision 19), which read them; 0, the plain files. */
static inline uint32_t btbh_cel_ao_steps(const BTBHGPUSceneCelLook *look) {
    return look != NULL && (look->flags & (uint32_t)BTBH_GPU_SCENE_CEL_AO_STEPS) != 0u ? look->ao_steps : 0u;
}

/* ------------------------------------------------------------------------- the shaders' arithmetic, for the tests */

static inline float btbh_cel_saturate(float value) {
    return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}

static inline float btbh_cel_smoothstep(float low, float high, float x) {
    const float t = btbh_cel_saturate((x - low) / (high - low));
    return t * t * (3.0f - 2.0f * t);
}

/* An edge of half-width w (above 0) round the threshold t, for x in 0..1 (production_model.frag.hlsl's btbh_cel_edge):
   its ends kept inside 0..1, so a threshold at 0 (or 1), or within w of it, leaves x = 0 wholly below the edge (x = 1
   wholly above) instead of at its middle. */
static inline float btbh_cel_edge(float t, float w, float x) {
    return btbh_cel_smoothstep(fmaxf(t - w, 0.0f), fminf(t + w, 1.0f), x);
}

/* SPECULAR's strength scale at `roughness` (production_model.frag.hlsl's btbh_cel_light, decision 24): the GGX lobe's
   peak over the knee's, 1 while alpha^2 is at most options[0] (a compare: exactly 1 up to the knee whatever the
   divide's precision), then options[0] / alpha^2, alpha the roughness clamped to 0.02 and squared; so
   min(1, (knee / roughness)^4). */
static inline float btbh_cel_specular_scale(const BTBHGPUCelUniforms *uniforms, float roughness) {
    const float clamped = fmaxf(roughness, 0.02f);
    const float alpha = clamped * clamped;
    const float alpha_squared = alpha * alpha;
    return alpha_squared <= uniforms->options[0] ? 1.0f : uniforms->options[0] / alpha_squared;
}

/* The band at x (N.L times the visibility): the light kept, and its position (0 in the darkest band, 1 in the lit one)
   in *position (production_model.frag.hlsl's btbh_cel_band). */
static inline float btbh_cel_band(const BTBHGPUCelUniforms *uniforms, float x, float *position) {
    const float w = uniforms->bands[2];
    const float first = btbh_cel_edge(uniforms->bands[0], w, x);
    const float second = btbh_cel_edge(uniforms->bands[1], w, x);
    if (position != NULL) {
        *position = 0.5f * (first + second);
    }
    return uniforms->shades[0] + (uniforms->shades[1] - uniforms->shades[0]) * first +
        (uniforms->shades[2] - uniforms->shades[1]) * second;
}

/* A value in 0..1 in n levels, 1/n .. 1: the nearest (a half up), the darkest floored at the first step, so
   (0, 1.5/n) reads 1/n, ... [(n - 0.5)/n, 1] reads 1 and only 0 reads 0 (the darkest bin is never black unless its
   input is). The cel look's AO steps and posterize (RFC 0036's decision 22: max(floor(v n + 0.5), 1) / n, not
   floor(v n) / (n - 1), which made the darkest bin black; the nearest level keeps the frame's mean, where the bins'
   tops would raise it by half a step). */
static inline float btbh_cel_level(float value, float levels) {
    const float clamped = btbh_cel_saturate(value);
    if (!(clamped > 0.0f)) {
        return 0.0f;
    }
    return fmaxf(floorf(clamped * levels + 0.5f), 1.0f) / levels;
}

/* An occlusion in `steps` levels (production_model.frag.hlsl's and the resolves' btbh_cel_steps): 0 as it is, 1 none
   (every occlusion reads 1; the passes still run), else btbh_cel_level's n levels. */
static inline float btbh_cel_steps(float value, float steps) {
    if (steps <= 0.0f) {
        return value;
    }
    if (steps < 1.5f) {
        return 1.0f;
    }
    return btbh_cel_level(value, steps);
}

/* The display colour (0..1) with its value (largest channel) in `levels` levels (btbh_cel_level's: 1/n .. 1, black only
   for black), the hue kept (the output passes' btbh_cel_posterize); levels 0 leaves it, and so does a value from 1 up
   (an HDR file's blended highlight). */
static inline void btbh_cel_posterize(float color[3], float levels) {
    if (levels < 1.5f) {
        return;
    }
    const float value = fmaxf(color[0], fmaxf(color[1], color[2]));
    if (!(value > 0.0f) || value >= 1.0f) {
        return;
    }
    const float stepped = btbh_cel_level(value, levels);
    for (int channel = 0; channel < 3; ++channel) {
        color[channel] *= stepped / value;
    }
}

/* Vibrance after the saturation (production_tonemap.hlsli's btbh_cel_vibrance): lerp(luma, c, 1 + v (1 - s(c))), s
   the colour's saturation (max - min) / max; saturated to 0..1. Grey stays grey. */
static inline void btbh_cel_vibrance(float color[3], float vibrance) {
    const float largest = fmaxf(color[0], fmaxf(color[1], color[2]));
    const float smallest = fminf(color[0], fminf(color[1], color[2]));
    const float saturation = largest > 1.0e-6f ? (largest - smallest) / largest : 0.0f;
    const float luminance = 0.2126f * color[0] + 0.7152f * color[1] + 0.0722f * color[2];
    const float amount = 1.0f + vibrance * (1.0f - saturation);
    for (int channel = 0; channel < 3; ++channel) {
        color[channel] = btbh_cel_saturate(luminance + (color[channel] - luminance) * amount);
    }
}

#endif
