#ifndef BTBH_GPU_VOLUMES_H
#define BTBH_GPU_VOLUMES_H

/* Lit volumes on the CPU (RFC 0019 phase 1): the reference the shaders (production_volume.hlsli,
   production_volume_froxel.comp, production_volume_integrate.comp, production_volume_apply.frag and
   production_volume_analytic.frag) follow, used by the renderer (the setter's checks of the numbers, the grid's size,
   each view's volume records and froxel boxes, the blocks the passes take) and by the tests (each froxel, each column's
   integration, each pixel against the GPU's). Header only, no SDL. */

#include "btbh_gpu/btbh_gpu.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* The froxel pass's threads a group (production_volume_froxel.comp) and the integrate pass's (one per column). */
#define BTBH_VOLUME_FROXEL_GROUP 4u
#define BTBH_VOLUME_INTEGRATE_GROUP 8u
/* The grid's limits (a host's grid_width, grid_depth) and the rows' (they follow the render aspect). */
#define BTBH_VOLUME_GRID_MIN_WIDTH 16u
#define BTBH_VOLUME_GRID_MAX_WIDTH 256u
#define BTBH_VOLUME_GRID_MIN_DEPTH 8u
#define BTBH_VOLUME_GRID_MAX_DEPTH 128u
#define BTBH_VOLUME_GRID_MIN_HEIGHT 8u
#define BTBH_VOLUME_GRID_MAX_HEIGHT 256u
/* A froxel box packs each corner as 10 bits a coordinate (the grid is at most 256 x 256 x 128). */
#define BTBH_VOLUME_BOX_BITS 10u
/* The sun visibility's blend with the last frame's when temporal_blend is 0. */
#define BTBH_VOLUME_DEFAULT_BLEND 0.1f
/* The height fog's exponent is capped (its density at most e^30 times height_density). */
#define BTBH_VOLUME_HEIGHT_EXPONENT_LIMIT 30.0f
/* The sun-ward height fog takes a sun no lower than this (its sine). */
#define BTBH_VOLUME_SUN_MIN_RISE 0.02f
/* The Gaussian's exponent: exp(-4.5 r^2), r = 1 at 3 sigma; lowered by its value there (and scaled back to 1 at the
   centre) so that it meets 0 at the shell without a step. */
#define BTBH_VOLUME_GAUSSIAN_K 4.5f
#define BTBH_VOLUME_GAUSSIAN_FLOOR 0.011108996538242f
/* A slice curve's constant below this is taken as even slices. */
#define BTBH_VOLUME_CURVE_EPSILON 1.0e-4f
/* An extinction below this is empty: no light, and the column's step is the source times the length. */
#define BTBH_VOLUME_EMPTY 1.0e-6f
/* The views' records: each view's culled list in the storage buffer, after the one before. */
#define BTBH_VOLUME_RECORD_CAPACITY (BTBH_GPU_SCENE_MAX_VOLUMES * BTBH_GPU_SCENE_MAX_VIEWS)

#define BTBH_VOLUME_PI 3.14159265358979f
#define BTBH_VOLUME_INVERSE_PI 0.318309886183791f
/* (Since 0.19.1) the most light a medium scatters a unit of opacity, the froxels' and the analytic tier's: half float's
   largest, so that the RGBA16F scatter grid and the HDR target stay finite whatever the light scales (a field's
   light_scale_256, a volume's light_scale, sky_scale, local_light_scale) make of it. Emission isn't limited, but
   for (since 0.20.0) the global-cap variant's froxels holding the global medium, which store it with the light per
   unit extinction and hold the sum at this (btbh_volume_froxel_global_cap). */
#define BTBH_VOLUME_LIGHT_LIMIT 65504.0f

/* BTBHVolumeFroxelUniforms.controls[2]'s bits. */
#define BTBH_VOLUME_CONTROL_NO_TEMPORAL 1u
#define BTBH_VOLUME_CONTROL_GLOBAL_UNLIT 2u
#define BTBH_VOLUME_CONTROL_SHADOW 4u
#define BTBH_VOLUME_CONTROL_FOUR_TAPS 8u
/* (Since 0.51.0) BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS. */
#define BTBH_VOLUME_CONTROL_THIN 16u
#define BTBH_VOLUME_THIN_STEPS 8u

/* BTBHVolumeFieldUniforms.info[1] is the field's flags; info[2] 1 with a texture, info[3] 1 with a previous one. */

/* One local volume as the froxel pass reads it (production_volume_froxel.comp's VolumeRecord): 128 bytes. */
typedef struct BTBHVolumeRecord {
    float center_density[4];     /* center xyz, density */
    float inverse_x[4];          /* the inverse frame's first row (local x = row . (p - center)), edge_softness */
    float inverse_y[4];          /* its second row, noise_strength */
    float inverse_z[4];          /* its third row, noise_frequency (resolved) */
    float albedo_g[4];           /* albedo rgb, phase_g */
    float emission_falloff[4];   /* emission rgb, emission_falloff */
    float noise_light[4];        /* noise_offset xyz, light_scale (resolved) */
    uint32_t info[4];            /* shape, flags, the froxel box's corners (btbh_volume_box_pack) */
} BTBHVolumeRecord;

/* One field as the passes read it: 7 float4 (112 bytes). */
typedef struct BTBHVolumeFieldUniforms {
    float rect[4];               /* min x, min z, max x, max z (all 0 without a texture: everywhere) */
    float profile[4];            /* bottom, top, top_softness, profile_exponent */
    float albedo_density[4];     /* albedo rgb, density (0: no field) */
    float emission_g[4];         /* emission rgb, phase_g */
    float noise[4];              /* noise_offset xyz, noise_strength */
    /* noise_frequency (resolved), anchor_height, write_blend, 0 (since 0.33.0, in a frame that runs the froxel pass's
       shares variants, the field's share of the lamps and point lights: btbh_volume_field_share) */
    float misc[4];
    uint32_t info[4];            /* channel, flags, has texture, has previous texture */
} BTBHVolumeFieldUniforms;

/* The froxel pass's block (production_volume_froxel.comp's FroxelUniforms), one per view: 3,056 bytes. */
typedef struct BTBHVolumeFroxelUniforms {
    float inverse_view_projection[16];   /* the view's camera, as the host gave it (no FSR 3 jitter) */
    float view_projection[16];
    float previous_view_projection[16];  /* its last frame's (the history's) */
    float camera_position[4];            /* xyz, w 1 when the history is valid */
    uint32_t grid[4];                    /* width, height, depth, the view's record count */
    uint32_t controls[4];                /* the view's first record, noise octaves, BTBH_VOLUME_CONTROL_* bits, 0 */
    float depth[4];                      /* near, far, the slice curve's constant (btbh_volume_curve), temporal blend */
    float jitter[4];                     /* the sun map's sample offset in froxels (x, y, slice), 0 */
    float global_albedo_density[4];
    float global_emission_g[4];
    /* height_density, height_base, height_falloff, the global medium's start (a view depth, since 0.19.1; 0 without) */
    float height[4];
    /* sky_scale, local_light_scale (resolved), point_light_ceiling, the global medium's ramp (since 0.19.1; 0: none) */
    float scales[4];
    BTBHVolumeFieldUniforms fields[BTBH_GPU_SCENE_VOLUME_FIELD_COUNT];
    float sun_direction_energy[4];       /* the light's travel direction, its energy */
    float sun_color[4];
    float sun_shadow_matrix[16];         /* the view's sun map's matrix as its receivers read it */
    float shadow_controls[4];            /* 1 / map width, 1 / map height, 0, 0 */
    float cloud_controls[4];             /* the lighting's cloud_offset xy, cloud_frequency, cloud_strength */
    float cloud_shape[4];                /* cloud_coverage, cloud_softness, cloud_height, 0 */
    float sky[4];                        /* the sky's light (rgb, resolved: btbh_volume_sky) */
    float lamp_controls[4];              /* lamp count, lamp core radius */
    float lamp_position_reach[BTBH_GPU_SCENE_MAX_LAMPS][4];
    float lamp_color_energy[BTBH_GPU_SCENE_MAX_LAMPS][4];
    float point_controls[4];             /* point light count */
    float point_lights[BTBH_GPU_SCENE_POINT_LIGHTS * 2][4];
} BTBHVolumeFroxelUniforms;

/* The integrate pass's block (production_volume_integrate.comp). */
typedef struct BTBHVolumeIntegrateUniforms {
    float inverse_view_projection[16];
    float view_projection[16];
    uint32_t grid[4];
    /* near, far, the curve's constant; w the froxel block's temporal blend (unread), or since 0.20.0 for the global-cap
       variant (production_volume_integrate_global_cap.comp) the global medium's own cap (btbh_volume_global_cap) */
    float depth[4];
} BTBHVolumeIntegrateUniforms;

/* The grid's apply pass's block (production_volume_apply.frag, and _reactive). */
typedef struct BTBHVolumeApplyUniforms {
    float inverse_view_projection[16];
    uint32_t grid[4];
    /* near, far, the curve's constant, the opacity cap (resolved: btbh_volume_opacity_cap, 1 with the global medium's
       own cap, which the integrate pass's variant takes) */
    float depth[4];
    /* reactive_scale; (since 0.51.0) the slices' profile, 0 none, 1 three knots, 2 the global-cap variant's one; 0, 0 */
    float controls[4];
    /* The pixels this view's apply owns (btbh_volume_owner_keeps): the first and the second view's planes. */
    float owner_first[4];
    float owner_second[4];
} BTBHVolumeApplyUniforms;

/* The analytic tier's block (production_volume_analytic.frag). */
typedef struct BTBHVolumeAnalyticUniforms {
    float inverse_view_projection[16];
    float camera_position[4];            /* xyz, w the opacity cap (resolved: btbh_volume_opacity_cap) */
    float depth[4];                      /* near, far, the global medium's start and ramp (since 0.19.1; 0 without) */
    float global_albedo_density[4];
    float global_emission_g[4];
    float height[4];                     /* density, base, falloff, 1 with GLOBAL_UNLIT */
    /* sky_scale (resolved), the global medium's own cap (since 0.20.0: btbh_volume_global_cap; 0 without), 0, 0 */
    float scales[4];
    BTBHVolumeFieldUniforms fields[BTBH_GPU_SCENE_VOLUME_FIELD_COUNT];
    float sun_direction_energy[4];
    float sun_color[4];
    float sky[4];
    uint32_t controls[4];                /* noise octaves, 0, 0, 0 */
    /* The analytic pass's pixels (btbh_volume_owner_keeps); unread by the IN_VOLUMES variants. */
    float owner_first[4];
    float owner_second[4];
} BTBHVolumeAnalyticUniforms;

/* BTBHVolumeInUniforms.frame[0], the IN_VOLUMES variants' mode (production_volume_in.hlsli's VOLUME_IN_*), and [1] the
   batch's blend as they take it. */
enum {
    BTBH_VOLUME_IN_NONE = 0,
    BTBH_VOLUME_IN_GRID = 1,
    BTBH_VOLUME_IN_ANALYTIC = 2,
    BTBH_VOLUME_IN_BLEND_ALPHA = 0,
    BTBH_VOLUME_IN_BLEND_PREMULTIPLIED = 1,
    BTBH_VOLUME_IN_BLEND_ADDITIVE = 2,
    BTBH_VOLUME_IN_BLEND_MULTIPLIED = 3
};

/* The IN_VOLUMES variants' block, the view's (production_volume_in.hlsli; fragment slot 2): the mode, the blend, the
   grid's slices; the grid's near, far and curve's constant; 1 / the render size and the opacity cap; and the analytic
   media (their inverse_view_projection and camera in every mode). */
typedef struct BTBHVolumeInUniforms {
    uint32_t frame[4];
    float grid[4];
    float pixel[4];
    BTBHVolumeAnalyticUniforms analytic;
} BTBHVolumeInUniforms;

/* (RFC 0019 phase 2, since 0.29.0) The heightfield anchor's block (production_volume_anchor.hlsli), which the anchor
   variants read after their pass's own block: uv the lift's world_to_uv; lift its height scale (0 resolved to 1), its
   height offset, and the lowest and highest lift its heightfield gives (btbh_volume_pack_anchor). */
typedef struct BTBHVolumeAnchorUniforms {
    float uv[4];
    float lift[4];
} BTBHVolumeAnchorUniforms;

/* The froxel pass's anchor variants' block (production_volume_froxel_anchor.comp and
   production_volume_froxel_global_cap_anchor.comp): the froxel block, then the anchor's. */
typedef struct BTBHVolumeFroxelAnchorUniforms {
    BTBHVolumeFroxelUniforms froxel;
    BTBHVolumeAnchorUniforms anchor;
} BTBHVolumeFroxelAnchorUniforms;

/* The analytic pass's anchor variant's block (production_volume_analytic_anchor.frag): the analytic block, then the
   anchor's. */
typedef struct BTBHVolumeAnalyticAnchorUniforms {
    BTBHVolumeAnalyticUniforms analytic;
    BTBHVolumeAnchorUniforms anchor;
} BTBHVolumeAnalyticAnchorUniforms;

/* (RFC 0029, since 0.32.0) The churn's block (production_volume_anchor.hlsli's volume_churn_turn and
   volume_churn_slab), which the churn variants read after the anchor's: turn[0] octave 0's (cos, sin) and octave 1's,
   turn[1] octave 2's and 0, 0 ((1, 0) each without a churn); slab the anchored slab's slope scales along x and z (what
   the heightfield texel's slopes, in heights a sample, are multiplied by to give dL/dx and dL/dz), then half a texel
   in u and in v (past the last texel centres the slopes are 0) (btbh_volume_pack_churn). 48 bytes. */
typedef struct BTBHVolumeChurnUniforms {
    float turn[2][4];
    float slab[4];
} BTBHVolumeChurnUniforms;

/* The froxel pass's churn variants' block (production_volume_froxel_anchor_churn.comp and
   production_volume_froxel_global_cap_anchor_churn.comp): the froxel block, the anchor's, the churn's. */
typedef struct BTBHVolumeFroxelChurnUniforms {
    BTBHVolumeFroxelUniforms froxel;
    BTBHVolumeAnchorUniforms anchor;
    BTBHVolumeChurnUniforms churn;
} BTBHVolumeFroxelChurnUniforms;

/* The analytic pass's churn variant's block (production_volume_analytic_anchor_churn.frag): the analytic block, the
   anchor's, the churn's. */
typedef struct BTBHVolumeAnalyticChurnUniforms {
    BTBHVolumeAnalyticUniforms analytic;
    BTBHVolumeAnchorUniforms anchor;
    BTBHVolumeChurnUniforms churn;
} BTBHVolumeAnalyticChurnUniforms;

/* ---- Small helpers ---- */

static inline float btbh_volume_dot3(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static inline float btbh_volume_clamp(float value, float low, float high) {
    return value < low ? low : (value > high ? high : value);
}

static inline float btbh_volume_saturate(float value) {
    return btbh_volume_clamp(value, 0.0f, 1.0f);
}

static inline float btbh_volume_smoothstep(float edge0, float edge1, float x) {
    const float t = btbh_volume_saturate((x - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

/* m (column-major, m[column * 4 + row]) times (x, y, z, w). */
static inline void btbh_volume_transform(const float m[16], float x, float y, float z, float w, float out[4]) {
    for (int row = 0; row < 4; ++row) {
        out[row] = m[0 * 4 + row] * x + m[1 * 4 + row] * y + m[2 * 4 + row] * z + m[3 * 4 + row] * w;
    }
}

/* The view depth of a world point: its clip w (perspective: the distance along the camera's axis). */
static inline float btbh_volume_view_depth(const float view_projection[16], const float p[3]) {
    return view_projection[3] * p[0] + view_projection[7] * p[1] + view_projection[11] * p[2] + view_projection[15];
}

/* Whether a view-projection is perspective: its clip w grows along the view (an orthographic one's is constant). */
static inline bool btbh_volume_perspective(const float view_projection[16]) {
    const float w = fabsf(view_projection[3]) + fabsf(view_projection[7]) + fabsf(view_projection[11]);
    return w > 1.0e-6f;
}

/* Float to half (round to nearest even), as the GPU stores an RGBA16F texel. */
static inline uint16_t btbh_volume_float_to_half(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    const uint32_t sign = (bits >> 16) & 0x8000u;
    const uint32_t exponent = (bits >> 23) & 0xffu;
    uint32_t mantissa = bits & 0x7fffffu;
    if (exponent == 0xffu) {
        return (uint16_t)(sign | 0x7c00u | (mantissa != 0u ? 0x200u : 0u));
    }
    const int32_t e = (int32_t)exponent - 127 + 15;
    if (e >= 31) {
        return (uint16_t)(sign | 0x7c00u);
    }
    if (e <= 0) {
        if (e < -10) {
            return (uint16_t)sign;
        }
        mantissa |= 0x800000u;
        const uint32_t shift = (uint32_t)(14 - e);
        uint32_t half_mantissa = mantissa >> shift;
        const uint32_t remainder = mantissa & ((1u << shift) - 1u);
        const uint32_t halfway = 1u << (shift - 1u);
        if (remainder > halfway || (remainder == halfway && (half_mantissa & 1u) != 0u)) {
            half_mantissa += 1u;
        }
        return (uint16_t)(sign | half_mantissa);
    }
    uint32_t half = sign | ((uint32_t)e << 10) | (mantissa >> 13);
    const uint32_t remainder = mantissa & 0x1fffu;
    if (remainder > 0x1000u || (remainder == 0x1000u && (half & 1u) != 0u)) {
        half += 1u;
    }
    return (uint16_t)half;
}

static inline float btbh_volume_half_to_float(uint16_t half) {
    const uint32_t sign = (uint32_t)(half & 0x8000u) << 16;
    const uint32_t exponent = (half >> 10) & 0x1fu;
    const uint32_t mantissa = half & 0x3ffu;
    uint32_t bits;
    if (exponent == 0u) {
        if (mantissa == 0u) {
            bits = sign;
        } else {
            const float value = (float)mantissa * (1.0f / 16777216.0f);
            return sign != 0u ? -value : value;
        }
    } else if (exponent == 31u) {
        bits = sign | 0x7f800000u | (mantissa << 13);
    } else {
        bits = sign | ((exponent + 112u) << 23) | (mantissa << 13);
    }
    float result;
    memcpy(&result, &bits, sizeof(result));
    return result;
}

static inline float btbh_volume_round_half(float value) {
    return btbh_volume_half_to_float(btbh_volume_float_to_half(value));
}

/* ---- The setter's checks (the numbers; the textures are the renderer's) ---- */

static inline bool btbh_volume_finite3(const float v[3]) {
    return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]);
}

static inline bool btbh_volume_unit3(const float v[3]) {
    return v[0] >= 0.0f && v[0] <= 1.0f && v[1] >= 0.0f && v[1] <= 1.0f && v[2] >= 0.0f && v[2] <= 1.0f;
}

static inline bool btbh_volume_nonnegative3(const float v[3]) {
    return v[0] >= 0.0f && v[1] >= 0.0f && v[2] >= 0.0f;
}

/* The determinant of the frame whose columns are the three half-axes. */
static inline float btbh_volume_determinant(const BTBHGPUSceneVolume *volume) {
    const float *a = volume->axis_x;
    const float *b = volume->axis_y;
    const float *c = volume->axis_z;
    return a[0] * (b[1] * c[2] - b[2] * c[1]) - b[0] * (a[1] * c[2] - a[2] * c[1]) +
        c[0] * (a[1] * b[2] - a[2] * b[1]);
}

/* Whether the half-axes span space: the determinant against the product of their lengths (a sliver of a thousandth). */
static inline bool btbh_volume_axes_span(const BTBHGPUSceneVolume *volume) {
    const float la = sqrtf(btbh_volume_dot3(volume->axis_x, volume->axis_x));
    const float lb = sqrtf(btbh_volume_dot3(volume->axis_y, volume->axis_y));
    const float lc = sqrtf(btbh_volume_dot3(volume->axis_z, volume->axis_z));
    const float scale = la * lb * lc;
    return scale > 1.0e-12f && fabsf(btbh_volume_determinant(volume)) > 1.0e-3f * scale;
}

/* A volume drawn: a density, or CLEARS (since 0.33.0, with CLEARS_SHARE a density too: a share of 0 thins nothing). */
static inline bool btbh_volume_counts(const BTBHGPUSceneVolume *volume) {
    return volume->density > 0.0f || ((volume->flags & BTBH_GPU_SCENE_VOLUME_CLEARS) != 0u &&
        (volume->flags & BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE) == 0u);
}

/* ---- What shows (since 0.19.1: the empty frame, btbh_gpu.h's btbh_gpu_window_scene_set_volumes) ---- */

/* A local volume that shows where it reaches a grid: a density, and not CLEARS (a clearing only thins the global medium
   and the fields; its density and emission are ignored). */
static inline bool btbh_volume_shows(const BTBHGPUSceneVolume *volume) {
    return volume->density > 0.0f && (volume->flags & BTBH_GPU_SCENE_VOLUME_CLEARS) == 0u;
}

/* (Since 0.33.0, RFC 0030) Whether QUALITY_ANALYTIC draws a field, its density aside: ALONG_VIEW, or with
   BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS no texture (a slab, packed as ALONG_VIEW at its middle:
   btbh_volume_pack_analytic_slab). A field with a texture and without ALONG_VIEW stays out. */
static inline bool btbh_volume_field_analytic(const BTBHGPUSceneVolumes *volumes,
    const BTBHGPUSceneVolumeField *field) {
    return (field->flags & BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW) != 0u ||
        ((volumes->flags & BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS) != 0u && field->texture == NULL);
}

/* Whether a setting's global medium or fields show anything at a quality, wherever the views look: a global or height
   fog density, or a field with a density (with a texture or without one, a slab; whatever its texture holds, wherever
   its world_rect lies); at QUALITY_ANALYTIC only a field the tier draws (btbh_volume_field_analytic: ALONG_VIEW, and
   since 0.33.0 with BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS a slab). Every medium emits density times its emission, so
   without a density its emission shows nothing either. A frame is empty when these show nothing and no local volume
   that shows (btbh_volume_shows) reaches a view's grid (at QUALITY_ANALYTIC none counts: the tier draws no local
   volume). */
static inline bool btbh_volume_media_show(const BTBHGPUSceneVolumes *volumes, uint8_t quality) {
    if (volumes->global_density > 0.0f || volumes->height_density > 0.0f) {
        return true;
    }
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_VOLUME_FIELD_COUNT; ++index) {
        const BTBHGPUSceneVolumeField *field = &volumes->fields[index];
        if (field->density > 0.0f && (quality >= (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_LOW ||
                btbh_volume_field_analytic(volumes, field))) {
            return true;
        }
    }
    return false;
}

static inline bool btbh_volume_check_one(const BTBHGPUSceneVolume *volume, uint32_t index, char *message,
    size_t capacity) {
    const struct {
        const char *name;
        float value;
    } floats[] = {
        {"center[0]", volume->center[0]}, {"center[1]", volume->center[1]}, {"center[2]", volume->center[2]},
        {"density", volume->density}, {"axis_x[0]", volume->axis_x[0]}, {"axis_x[1]", volume->axis_x[1]},
        {"axis_x[2]", volume->axis_x[2]}, {"edge_softness", volume->edge_softness}, {"axis_y[0]", volume->axis_y[0]},
        {"axis_y[1]", volume->axis_y[1]}, {"axis_y[2]", volume->axis_y[2]}, {"noise_strength", volume->noise_strength},
        {"axis_z[0]", volume->axis_z[0]}, {"axis_z[1]", volume->axis_z[1]}, {"axis_z[2]", volume->axis_z[2]},
        {"noise_frequency", volume->noise_frequency}, {"albedo[0]", volume->albedo[0]},
        {"albedo[1]", volume->albedo[1]}, {"albedo[2]", volume->albedo[2]}, {"phase_g", volume->phase_g},
        {"emission[0]", volume->emission[0]}, {"emission[1]", volume->emission[1]},
        {"emission[2]", volume->emission[2]}, {"emission_falloff", volume->emission_falloff},
        {"noise_offset[0]", volume->noise_offset[0]}, {"noise_offset[1]", volume->noise_offset[1]},
        {"noise_offset[2]", volume->noise_offset[2]}, {"light_scale", volume->light_scale},
    };
    for (size_t field = 0u; field < sizeof(floats) / sizeof(floats[0]); ++field) {
        if (!isfinite(floats[field].value)) {
            (void)snprintf(message, capacity, "Volume %u: %s is not finite", index, floats[field].name);
            return false;
        }
    }
    /* (Since 0.32.0 CHURN, bit 5; since 0.33.0 CLEARS_SHARE, bit 6, with CLEARS only; bit 7 stays refused.) */
    const uint32_t known = BTBH_GPU_SCENE_VOLUME_UNLIT | BTBH_GPU_SCENE_VOLUME_NO_LOCAL_LIGHTS |
        BTBH_GPU_SCENE_VOLUME_CLEARS | BTBH_GPU_SCENE_VOLUME_SUN_SHADOW | BTBH_GPU_SCENE_VOLUME_HERO |
        BTBH_GPU_SCENE_VOLUME_CHURN | BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE;
    const bool clears_share = (volume->flags & BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE) != 0u;
    const char *problem = NULL;
    if (volume->shape >= (uint8_t)BTBH_GPU_SCENE_VOLUME_SHAPE_COUNT) {
        problem = "shape is unknown";
    } else if ((volume->flags & ~known) != 0u) {
        problem = "flags has an unknown bit";
    } else if (clears_share && (volume->flags & BTBH_GPU_SCENE_VOLUME_CLEARS) == 0u) {
        problem = "flags has CLEARS_SHARE without CLEARS";
    } else if (volume->reserved16 != 0u || volume->reserved[0] != 0u || volume->reserved[1] != 0u) {
        problem = "reserved is not 0";
    } else if (volume->source != 0u) {
        problem = "source is not 0 (RFC 0019 phase 3's)";
    } else if (volume->density < 0.0f) {
        problem = "density is below 0";
    } else if (clears_share && volume->density > 1.0f) {
        problem = "density is above 1 with CLEARS_SHARE";
    } else if (volume->edge_softness < 0.0f || volume->edge_softness > 1.0f) {
        problem = "edge_softness is outside 0..1";
    } else if (volume->noise_strength < 0.0f || volume->noise_strength > 1.0f) {
        problem = "noise_strength is outside 0..1";
    } else if (volume->noise_frequency < 0.0f) {
        problem = "noise_frequency is below 0";
    } else if (!btbh_volume_unit3(volume->albedo)) {
        problem = "albedo is outside 0..1";
    } else if (volume->phase_g < -0.95f || volume->phase_g > 0.95f) {
        problem = "phase_g is outside -0.95..0.95";
    } else if (!btbh_volume_nonnegative3(volume->emission)) {
        problem = "emission is below 0";
    } else if (volume->emission_falloff < 0.0f || volume->emission_falloff > 1.0f) {
        problem = "emission_falloff is outside 0..1";
    } else if (volume->light_scale < 0.0f) {
        problem = "light_scale is below 0";
    } else if ((btbh_volume_counts(volume) || (volume->flags & BTBH_GPU_SCENE_VOLUME_CLEARS) != 0u) &&
        !btbh_volume_axes_span(volume)) {
        /* (A density, or CLEARS whatever its density: since 0.33.0 also a CLEARS_SHARE clearing at 0, which isn't
           counted, review 1.) */
        problem = "its half-axes don't span space";
    }
    if (problem != NULL) {
        (void)snprintf(message, capacity, "Volume %u: %s", index, problem);
        return false;
    }
    return true;
}

/* A field's numbers (its textures' kind and size are the renderer's to check). */
static inline bool btbh_volume_check_field(const BTBHGPUSceneVolumeField *field, uint32_t index, char *message,
    size_t capacity) {
    const struct {
        const char *name;
        float value;
    } floats[] = {
        {"world_rect[0]", field->world_rect[0]}, {"world_rect[1]", field->world_rect[1]},
        {"world_rect[2]", field->world_rect[2]}, {"world_rect[3]", field->world_rect[3]}, {"bottom", field->bottom},
        {"top", field->top}, {"top_softness", field->top_softness}, {"density", field->density},
        {"profile_exponent", field->profile_exponent}, {"albedo[0]", field->albedo[0]},
        {"albedo[1]", field->albedo[1]}, {"albedo[2]", field->albedo[2]}, {"phase_g", field->phase_g},
        {"emission[0]", field->emission[0]}, {"emission[1]", field->emission[1]},
        {"emission[2]", field->emission[2]}, {"anchor_height", field->anchor_height},
        {"noise_offset[0]", field->noise_offset[0]}, {"noise_offset[1]", field->noise_offset[1]},
        {"noise_offset[2]", field->noise_offset[2]}, {"noise_strength", field->noise_strength},
        {"noise_frequency", field->noise_frequency}, {"write_blend", field->write_blend},
    };
    for (size_t entry = 0u; entry < sizeof(floats) / sizeof(floats[0]); ++entry) {
        if (!isfinite(floats[entry].value)) {
            (void)snprintf(message, capacity, "Volume field %u: %s is not finite", index, floats[entry].name);
            return false;
        }
    }
    /* (Since 0.29.0 ANCHOR_LIFT, which needs ALONG_VIEW; since 0.32.0 ANCHOR_SLAB, refused in no combination; bit 7
       stays refused.) */
    const uint32_t known = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_INVERT |
        BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT | BTBH_GPU_SCENE_VOLUME_FIELD_NO_LOCAL_LIGHTS |
        BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT |
        BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB;
    const bool rect_zero = field->world_rect[0] == 0.0f && field->world_rect[1] == 0.0f &&
        field->world_rect[2] == 0.0f && field->world_rect[3] == 0.0f;
    const bool rect_area = field->world_rect[2] > field->world_rect[0] && field->world_rect[3] > field->world_rect[1];
    const bool used = field->density > 0.0f || field->texture != NULL;
    const char *problem = NULL;
    if ((field->flags & ~known) != 0u) {
        problem = "flags has an unknown bit";
    } else if ((field->flags & BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT) != 0u &&
               (field->flags & BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW) == 0u) {
        problem = "flags has ANCHOR_LIFT without ALONG_VIEW";
    } else if (field->channel > 3u) {
        problem = "channel is above 3";
    } else if (field->previous_texture != NULL && field->texture == NULL) {
        problem = "previous_texture is set without a texture";
    } else if (field->density < 0.0f) {
        problem = "density is below 0";
    } else if (field->top_softness < 0.0f) {
        problem = "top_softness is below 0";
    } else if (field->profile_exponent < 0.0f || field->profile_exponent > 8.0f) {
        problem = "profile_exponent is outside 0..8";
    } else if (!btbh_volume_unit3(field->albedo)) {
        problem = "albedo is outside 0..1";
    } else if (field->phase_g < -0.95f || field->phase_g > 0.95f) {
        problem = "phase_g is outside -0.95..0.95";
    } else if (!btbh_volume_nonnegative3(field->emission)) {
        problem = "emission is below 0";
    } else if (field->noise_strength < 0.0f || field->noise_strength > 1.0f) {
        problem = "noise_strength is outside 0..1";
    } else if (field->noise_frequency < 0.0f) {
        problem = "noise_frequency is below 0";
    } else if (field->write_blend < 0.0f || field->write_blend > 1.0f) {
        problem = "write_blend is outside 0..1";
    } else if (used && !(field->top > field->bottom)) {
        problem = "top is not above bottom";
    } else if (field->texture != NULL && !rect_area) {
        problem = "world_rect has no area";
    } else if (used && field->texture == NULL && !rect_zero && !rect_area) {
        problem = "world_rect has no area (all four 0 is everywhere)";
    }
    if (problem != NULL) {
        (void)snprintf(message, capacity, "Volume field %u: %s", index, problem);
        return false;
    }
    return true;
}

/* The setting's numbers: true, or false with `message` naming the field (the textures aren't looked at). */
static inline bool btbh_volume_check(const BTBHGPUSceneVolumes *volumes, char *message, size_t capacity) {
    const struct {
        const char *name;
        float value;
    } floats[] = {
        {"near_distance", volumes->near_distance}, {"far_distance", volumes->far_distance},
        {"slice_curve", volumes->slice_curve}, {"temporal_blend", volumes->temporal_blend},
        {"maximum_opacity", volumes->maximum_opacity}, {"reactive_scale", volumes->reactive_scale},
        {"global_albedo[0]", volumes->global_albedo[0]}, {"global_albedo[1]", volumes->global_albedo[1]},
        {"global_albedo[2]", volumes->global_albedo[2]}, {"global_density", volumes->global_density},
        {"global_emission[0]", volumes->global_emission[0]}, {"global_emission[1]", volumes->global_emission[1]},
        {"global_emission[2]", volumes->global_emission[2]}, {"global_phase_g", volumes->global_phase_g},
        {"height_density", volumes->height_density}, {"height_base", volumes->height_base},
        {"height_falloff", volumes->height_falloff}, {"sky_scale", volumes->sky_scale},
        {"local_light_scale", volumes->local_light_scale}, {"cascade_scale", volumes->cascade_scale},
        {"cascade_height", volumes->cascade_height},
    };
    for (size_t entry = 0u; entry < sizeof(floats) / sizeof(floats[0]); ++entry) {
        if (!isfinite(floats[entry].value)) {
            (void)snprintf(message, capacity, "Volumes: %s is not finite", floats[entry].name);
            return false;
        }
    }
    /* (Bit 2 is free: the first build's composite fold, removed, refused as unknown. Since 0.33.0 ANALYTIC_SLABS, bit
       5, at every quality; since 0.34.0 PREWARM_SHARES, bit 6, at every quality, so a volume's CLEARS_SHARE (64 too)
       put here by mistake is taken as it; since 0.51.0 THIN_LAYERS, bit 7, at every quality.) */
    const uint32_t known = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL | BTBH_GPU_SCENE_VOLUMES_GLOBAL_UNLIT |
        BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES | BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL |
        BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS | BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES |
        BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS;
    const char *problem = NULL;
    if (volumes->quality >= (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_COUNT) {
        problem = "quality is unknown";
    } else if ((volumes->flags & ~known) != 0u) {
        problem = "flags has an unknown bit";
    } else if (volumes->grid_width != 0u &&
               (volumes->grid_width < BTBH_VOLUME_GRID_MIN_WIDTH || volumes->grid_width > BTBH_VOLUME_GRID_MAX_WIDTH)) {
        problem = "grid_width is outside 16..256";
    } else if (volumes->grid_depth != 0u &&
               (volumes->grid_depth < BTBH_VOLUME_GRID_MIN_DEPTH || volumes->grid_depth > BTBH_VOLUME_GRID_MAX_DEPTH)) {
        problem = "grid_depth is outside 8..128";
    } else if (volumes->near_distance < 0.0f) {
        problem = "near_distance is below 0";
    } else if (volumes->quality != (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_OFF &&
               !(volumes->far_distance > volumes->near_distance)) {
        problem = "far_distance is not above near_distance";
    } else if (volumes->slice_curve < 0.0f || volumes->slice_curve > 1.0f) {
        problem = "slice_curve is outside 0..1";
    } else if (volumes->temporal_blend < 0.0f || volumes->temporal_blend > 1.0f) {
        problem = "temporal_blend is outside 0..1";
    } else if (volumes->maximum_opacity < 0.0f || volumes->maximum_opacity > 1.0f) {
        problem = "maximum_opacity is outside 0..1";
    } else if (volumes->reactive_scale < 0.0f) {
        problem = "reactive_scale is below 0";
    } else if (!btbh_volume_unit3(volumes->global_albedo)) {
        problem = "global_albedo is outside 0..1";
    } else if (volumes->global_density < 0.0f) {
        problem = "global_density is below 0";
    } else if (!btbh_volume_nonnegative3(volumes->global_emission)) {
        problem = "global_emission is below 0";
    } else if (volumes->global_phase_g < -0.95f || volumes->global_phase_g > 0.95f) {
        problem = "global_phase_g is outside -0.95..0.95";
    } else if (volumes->height_density < 0.0f) {
        problem = "height_density is below 0";
    } else if (volumes->height_density > 0.0f && !(volumes->height_falloff > 0.0f)) {
        problem = "height_falloff is not above 0 with a height_density";
    } else if (volumes->height_falloff < 0.0f) {
        problem = "height_falloff is below 0";
    } else if (volumes->sky_scale < 0.0f) {
        problem = "sky_scale is below 0";
    } else if (volumes->local_light_scale < 0.0f) {
        problem = "local_light_scale is below 0";
    } else if (volumes->cascade_scale < 0.0f) {
        problem = "cascade_scale is below 0";
    } else if (volumes->cascade_height < 0.0f) {
        problem = "cascade_height is below 0";
    } else if (volumes->volume_count > BTBH_GPU_SCENE_MAX_VOLUMES) {
        problem = "volume_count is above BTBH_GPU_SCENE_MAX_VOLUMES (128)";
    } else if (volumes->volumes == NULL && volumes->volume_count > 0u) {
        problem = "volumes is NULL with a volume_count";
    }
    if (problem != NULL) {
        (void)snprintf(message, capacity, "Volumes: %s", problem);
        return false;
    }
    for (uint32_t index = 0u; index < volumes->volume_count; ++index) {
        if (!btbh_volume_check_one(&volumes->volumes[index], index, message, capacity)) {
            return false;
        }
    }
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_VOLUME_FIELD_COUNT; ++index) {
        if (!btbh_volume_check_field(&volumes->fields[index], index, message, capacity)) {
            return false;
        }
    }
    return true;
}

/* ---- The grid ---- */

/* The grid's width, height and depth for a quality at a render size (0s for OFF and ANALYTIC). */
static inline void btbh_volume_grid_size(const BTBHGPUSceneVolumes *volumes, uint8_t quality, uint32_t render_width,
    uint32_t render_height, uint32_t grid[3]) {
    grid[0] = 0u;
    grid[1] = 0u;
    grid[2] = 0u;
    uint32_t width = 0u;
    uint32_t depth = 0u;
    switch (quality) {
    case BTBH_GPU_SCENE_VOLUME_QUALITY_LOW:
        width = 64u;
        depth = 32u;
        break;
    case BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM:
        width = 96u;
        depth = 48u;
        break;
    case BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH:
        width = 160u;
        depth = 64u;
        break;
    default:
        return;
    }
    if (volumes->grid_width != 0u) {
        width = volumes->grid_width;
    }
    if (volumes->grid_depth != 0u) {
        depth = volumes->grid_depth;
    }
    const float aspect = render_width > 0u ? (float)render_height / (float)render_width : 0.5625f;
    uint32_t height = (uint32_t)floorf((float)width * aspect + 0.5f);
    height = height < BTBH_VOLUME_GRID_MIN_HEIGHT ? BTBH_VOLUME_GRID_MIN_HEIGHT : height;
    height = height > BTBH_VOLUME_GRID_MAX_HEIGHT ? BTBH_VOLUME_GRID_MAX_HEIGHT : height;
    grid[0] = width;
    grid[1] = height;
    grid[2] = depth;
}

/* The noise octaves of a quality. */
static inline uint32_t btbh_volume_octaves(uint8_t quality) {
    return quality >= (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH
        ? 3u
        : (quality == (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM ? 2u : 1u);
}

/* The slice curve's constant: slice_curve * ln(far / near). */
static inline float btbh_volume_curve(float near_distance, float far_distance, float slice_curve) {
    if (!(near_distance > 0.0f) || !(far_distance > near_distance)) {
        return 0.0f;
    }
    return slice_curve * logf(far_distance / near_distance);
}

/* The view depth at s (0..1 across the slices): near + (far - near) (e^{c s} - 1) / (e^c - 1), even for c ~ 0. */
static inline float btbh_volume_depth_at(const float depth[4], float s) {
    const float near_distance = depth[0];
    const float far_distance = depth[1];
    const float c = depth[2];
    if (c < BTBH_VOLUME_CURVE_EPSILON) {
        return near_distance + (far_distance - near_distance) * s;
    }
    return near_distance + (far_distance - near_distance) * (expf(c * s) - 1.0f) / (expf(c) - 1.0f);
}

/* Its inverse: where a view depth lies across the slices (0 at near, 1 at far). */
static inline float btbh_volume_slice_of(const float depth[4], float z) {
    const float near_distance = depth[0];
    const float far_distance = depth[1];
    const float c = depth[2];
    const float t = (z - near_distance) / (far_distance - near_distance);
    if (c < BTBH_VOLUME_CURVE_EPSILON) {
        return t;
    }
    return logf(1.0f + t * (expf(c) - 1.0f)) / c;
}

/* The camera's near plane's view depth (where clip z is 0 on the axis), for near_distance 0. */
static inline float btbh_volume_camera_near(const float inverse_view_projection[16], const float view_projection[16]) {
    float h[4];
    btbh_volume_transform(inverse_view_projection, 0.0f, 0.0f, 0.0f, 1.0f, h);
    if (h[3] == 0.0f) {
        return 0.0f;
    }
    const float p[3] = {h[0] / h[3], h[1] / h[3], h[2] / h[3]};
    return btbh_volume_view_depth(view_projection, p);
}

/* Whether two frames' slices are the same for the history (near, far, the curve's constant): within a relative 1e-3,
   so that a near plane taken from the camera (near_distance 0), whose last bits drift as the camera moves, keeps the
   history; a real change of the near plane or the range is far larger. */
static inline bool btbh_volume_same_slices(const float a[3], const float b[3]) {
    for (int index = 0; index < 3; ++index) {
        const float scale = fabsf(a[index]) > fabsf(b[index]) ? fabsf(a[index]) : fabsf(b[index]);
        if (!(fabsf(a[index] - b[index]) <= 1.0e-3f * scale)) {
            return false;
        }
    }
    return true;
}

/* A grid column's ray from the camera: origin the camera (the inverse's third column, clip (0, 0, 1, 0)), direction the
   unit way to the column's point on the far plane (ndc depth 1; with an infinite far plane the inverse's direction),
   origin_depth its view depth (0) and depth_step the view depth gained per unit along it. Built from the camera and a
   far point rather than from two points by the near plane, so that a point far along it carries no extrapolated
   error (the review's: centimetres at 90 units with the camera 500 out). */
typedef struct BTBHVolumeRay {
    float origin[3];
    float direction[3];     /* unit length */
    float origin_depth;
    float depth_step;       /* the view depth gained per unit along direction */
} BTBHVolumeRay;

static inline bool btbh_volume_ray(const float inverse_view_projection[16], const float view_projection[16],
    float ndc_x, float ndc_y, BTBHVolumeRay *ray) {
    float c[4];
    float f[4];
    btbh_volume_transform(inverse_view_projection, 0.0f, 0.0f, 1.0f, 0.0f, c);
    btbh_volume_transform(inverse_view_projection, ndc_x, ndc_y, 1.0f, 1.0f, f);
    if (c[3] == 0.0f) {
        return false;
    }
    for (int axis = 0; axis < 3; ++axis) {
        ray->origin[axis] = c[axis] / c[3];
    }
    float direction[3];
    for (int axis = 0; axis < 3; ++axis) {
        direction[axis] = fabsf(f[3]) > 1.0e-20f ? f[axis] / f[3] - ray->origin[axis] : f[axis];
    }
    const float length = sqrtf(btbh_volume_dot3(direction, direction));
    if (!(length > 0.0f)) {
        return false;
    }
    float row[3] = {view_projection[3], view_projection[7], view_projection[11]};
    float step = (row[0] * direction[0] + row[1] * direction[1] + row[2] * direction[2]) / length;
    const float sign = step < 0.0f ? -1.0f : 1.0f;
    for (int axis = 0; axis < 3; ++axis) {
        ray->direction[axis] = sign * direction[axis] / length;
    }
    step *= sign;
    ray->origin_depth = btbh_volume_view_depth(view_projection, ray->origin);
    ray->depth_step = step;
    return ray->depth_step > 1.0e-12f;
}

/* The point of the ray at view depth z. */
static inline void btbh_volume_ray_at(const BTBHVolumeRay *ray, float z, float out[3]) {
    const float t = (z - ray->origin_depth) / ray->depth_step;
    out[0] = ray->origin[0] + ray->direction[0] * t;
    out[1] = ray->origin[1] + ray->direction[1] * t;
    out[2] = ray->origin[2] + ray->direction[2] * t;
}

/* The world length along the ray per unit of view depth. */
static inline float btbh_volume_ray_length_per_depth(const BTBHVolumeRay *ray) {
    return sqrtf(btbh_volume_dot3(ray->direction, ray->direction)) / ray->depth_step;
}

/* A froxel's sample in the world: its column's ray at (i + 0.5 + jx) / W, (j + 0.5 + jy) / H (y down from the top, as a
   texture), at the view depth of slice (k + 0.5 + jz) / D. */
static inline bool btbh_volume_froxel_point(const float inverse_view_projection[16], const float view_projection[16],
    const uint32_t grid[3], const float depth[4], float i, float j, float k, float out[3]) {
    const float u = i / (float)grid[0];
    const float v = j / (float)grid[1];
    BTBHVolumeRay ray;
    if (!btbh_volume_ray(inverse_view_projection, view_projection, 2.0f * u - 1.0f, 1.0f - 2.0f * v, &ray)) {
        return false;
    }
    btbh_volume_ray_at(&ray, btbh_volume_depth_at(depth, k / (float)grid[2]), out);
    return true;
}

/* ---- Noise (production_volume.hlsli's volume_noise) ---- */

static inline uint32_t btbh_volume_hash3(int32_t x, int32_t y, int32_t z) {
    uint32_t hash = (uint32_t)x * 0x8da6b343u ^ (uint32_t)y * 0xd8163841u ^ (uint32_t)z * 0xcb1ab31fu;
    hash ^= hash >> 15;
    hash *= 0x2c1b3c6du;
    hash ^= hash >> 12;
    hash *= 0x297a2d39u;
    hash ^= hash >> 15;
    return hash;
}

/* -1..1 at an integer lattice point. */
static inline float btbh_volume_lattice(int32_t x, int32_t y, int32_t z) {
    return (float)(btbh_volume_hash3(x, y, z) & 0x00ffffffu) * (2.0f / 16777216.0f) - 1.0f;
}

/* Value noise in -1..1, trilinear between the lattice's values through a smoothstep. */
static inline float btbh_volume_value_noise(float x, float y, float z) {
    const float fx = floorf(x);
    const float fy = floorf(y);
    const float fz = floorf(z);
    const int32_t ix = (int32_t)fx;
    const int32_t iy = (int32_t)fy;
    const int32_t iz = (int32_t)fz;
    const float tx = x - fx;
    const float ty = y - fy;
    const float tz = z - fz;
    const float wx = tx * tx * (3.0f - 2.0f * tx);
    const float wy = ty * ty * (3.0f - 2.0f * ty);
    const float wz = tz * tz * (3.0f - 2.0f * tz);
    const float c000 = btbh_volume_lattice(ix, iy, iz);
    const float c100 = btbh_volume_lattice(ix + 1, iy, iz);
    const float c010 = btbh_volume_lattice(ix, iy + 1, iz);
    const float c110 = btbh_volume_lattice(ix + 1, iy + 1, iz);
    const float c001 = btbh_volume_lattice(ix, iy, iz + 1);
    const float c101 = btbh_volume_lattice(ix + 1, iy, iz + 1);
    const float c011 = btbh_volume_lattice(ix, iy + 1, iz + 1);
    const float c111 = btbh_volume_lattice(ix + 1, iy + 1, iz + 1);
    const float x00 = c000 + (c100 - c000) * wx;
    const float x10 = c010 + (c110 - c010) * wx;
    const float x01 = c001 + (c101 - c001) * wx;
    const float x11 = c011 + (c111 - c011) * wx;
    const float y0 = x00 + (x10 - x00) * wy;
    const float y1 = x01 + (x11 - x01) * wy;
    return y0 + (y1 - y0) * wz;
}

/* octaves of value noise, each at twice the frequency and half the amplitude of the one before and moved by 17.31
   cells a step, normalised to -1..1. */
static inline float btbh_volume_noise(float x, float y, float z, uint32_t octaves) {
    float sum = 0.0f;
    float weight = 0.0f;
    float amplitude = 1.0f;
    float scale = 1.0f;
    for (uint32_t octave = 0u; octave < octaves; ++octave) {
        const float shift = 17.31f * (float)octave;
        sum += amplitude * btbh_volume_value_noise(x * scale + shift, y * scale + shift, z * scale + shift);
        weight += amplitude;
        amplitude *= 0.5f;
        scale *= 2.0f;
    }
    return weight > 0.0f ? sum / weight : 0.0f;
}

/* The noise's factor on a density: max(0, 1 + strength * n). */
static inline float btbh_volume_noise_factor(float strength, float frequency, const float offset[3], const float p[3],
    uint32_t octaves) {
    if (strength <= 0.0f) {
        return 1.0f;
    }
    const float n = btbh_volume_noise(p[0] * frequency + offset[0], p[1] * frequency + offset[1],
        p[2] * frequency + offset[2], octaves);
    const float factor = 1.0f + strength * n;
    return factor > 0.0f ? factor : 0.0f;
}

/* ---- The churn's noise (RFC 0029, since 0.32.0: production_volume.hlsli's volume_lattice_turned and
   volume_noise_turned) ---- */

/* The lattice value at an integer point turned by (c, s) = turn: a c + b s, a today's value (the hash's low 24 bits,
   btbh_volume_lattice's) and b the hash's top byte in -255/256..255/256. (1, 0) is btbh_volume_lattice's value to the
   bit. */
static inline float btbh_volume_lattice_turned(int32_t x, int32_t y, int32_t z, const float turn[2]) {
    const uint32_t hash = btbh_volume_hash3(x, y, z);
    const float a = (float)(hash & 0x00ffffffu) * (2.0f / 16777216.0f) - 1.0f;
    const float b = (float)(hash >> 24) * (2.0f / 256.0f) - (255.0f / 256.0f);
    return a * turn[0] + b * turn[1];
}

/* btbh_volume_value_noise with the lattice turned. */
static inline float btbh_volume_value_noise_turned(float x, float y, float z, const float turn[2]) {
    const float fx = floorf(x);
    const float fy = floorf(y);
    const float fz = floorf(z);
    const int32_t ix = (int32_t)fx;
    const int32_t iy = (int32_t)fy;
    const int32_t iz = (int32_t)fz;
    const float tx = x - fx;
    const float ty = y - fy;
    const float tz = z - fz;
    const float wx = tx * tx * (3.0f - 2.0f * tx);
    const float wy = ty * ty * (3.0f - 2.0f * ty);
    const float wz = tz * tz * (3.0f - 2.0f * tz);
    const float c000 = btbh_volume_lattice_turned(ix, iy, iz, turn);
    const float c100 = btbh_volume_lattice_turned(ix + 1, iy, iz, turn);
    const float c010 = btbh_volume_lattice_turned(ix, iy + 1, iz, turn);
    const float c110 = btbh_volume_lattice_turned(ix + 1, iy + 1, iz, turn);
    const float c001 = btbh_volume_lattice_turned(ix, iy, iz + 1, turn);
    const float c101 = btbh_volume_lattice_turned(ix + 1, iy, iz + 1, turn);
    const float c011 = btbh_volume_lattice_turned(ix, iy + 1, iz + 1, turn);
    const float c111 = btbh_volume_lattice_turned(ix + 1, iy + 1, iz + 1, turn);
    const float x00 = c000 + (c100 - c000) * wx;
    const float x10 = c010 + (c110 - c010) * wx;
    const float x01 = c001 + (c101 - c001) * wx;
    const float x11 = c011 + (c111 - c011) * wx;
    const float y0 = x00 + (x10 - x00) * wy;
    const float y1 = x01 + (x11 - x01) * wy;
    return y0 + (y1 - y0) * wz;
}

/* Octave k's turn in a churn block: turn[0]'s xy for octave 0, its zw for octave 1, turn[1]'s xy for octave 2 (and up:
   the qualities run at most three). */
static inline const float *btbh_volume_churn_octave_turn(const BTBHVolumeChurnUniforms *churn, uint32_t octave) {
    return octave == 0u ? &churn->turn[0][0] : (octave == 1u ? &churn->turn[0][2] : &churn->turn[1][0]);
}

/* btbh_volume_noise with each octave's lattice turned by the churn block's turn (NULL: btbh_volume_noise). */
static inline float btbh_volume_noise_turned(float x, float y, float z, uint32_t octaves,
    const BTBHVolumeChurnUniforms *churn) {
    if (churn == NULL) {
        return btbh_volume_noise(x, y, z, octaves);
    }
    float sum = 0.0f;
    float weight = 0.0f;
    float amplitude = 1.0f;
    float scale = 1.0f;
    for (uint32_t octave = 0u; octave < octaves; ++octave) {
        const float shift = 17.31f * (float)octave;
        sum += amplitude * btbh_volume_value_noise_turned(x * scale + shift, y * scale + shift, z * scale + shift,
            btbh_volume_churn_octave_turn(churn, octave));
        weight += amplitude;
        amplitude *= 0.5f;
        scale *= 2.0f;
    }
    return weight > 0.0f ? sum / weight : 0.0f;
}

/* btbh_volume_noise_factor with the churn (NULL: btbh_volume_noise_factor). */
static inline float btbh_volume_noise_factor_turned(float strength, float frequency, const float offset[3],
    const float p[3], uint32_t octaves, const BTBHVolumeChurnUniforms *churn) {
    if (churn == NULL) {
        return btbh_volume_noise_factor(strength, frequency, offset, p, octaves);
    }
    if (strength <= 0.0f) {
        return 1.0f;
    }
    const float n = btbh_volume_noise_turned(p[0] * frequency + offset[0], p[1] * frequency + offset[1],
        p[2] * frequency + offset[2], octaves, churn);
    const float factor = 1.0f + strength * n;
    return factor > 0.0f ? factor : 0.0f;
}

/* Octave k's turn for a phase: (cos, sin) of 2 pi frac((k + 1) phase), in double from the float phase; exactly (1, 0)
   where that fraction is 0 (a whole phase). */
static inline void btbh_volume_churn_turn(float phase, uint32_t octave, float out[2]) {
    const double turns = (double)(octave + 1u) * (double)phase;
    const double fraction = turns - floor(turns);
    if (!(fraction > 0.0) || !(fraction < 1.0)) {
        out[0] = 1.0f;
        out[1] = 0.0f;
        return;
    }
    const double theta = 6.283185307179586476925 * fraction;
    out[0] = (float)cos(theta);
    out[1] = (float)sin(theta);
}

/* The cloud layer's 2D value noise (production_surface.hlsli's btbh_detail_noise). */
static inline float btbh_volume_cloud_hash(float x, float y) {
    const int32_t cx = (int32_t)x;
    const int32_t cy = (int32_t)y;
    uint32_t hash = (uint32_t)cx * 0x8da6b343u ^ (uint32_t)cy * 0xd8163841u;
    hash ^= hash >> 15;
    hash *= 0x2c1b3c6du;
    hash ^= hash >> 12;
    hash *= 0x297a2d39u;
    hash ^= hash >> 15;
    return (float)(hash & 0x00ffffffu) * (1.0f / 16777216.0f);
}

static inline float btbh_volume_cloud_noise(float x, float y) {
    const float cx = floorf(x);
    const float cy = floorf(y);
    const float fx = x - cx;
    const float fy = y - cy;
    const float wx = fx * fx * (3.0f - 2.0f * fx);
    const float wy = fy * fy * (3.0f - 2.0f * fy);
    const float a = btbh_volume_cloud_hash(cx, cy);
    const float b = btbh_volume_cloud_hash(cx + 1.0f, cy);
    const float c = btbh_volume_cloud_hash(cx, cy + 1.0f);
    const float d = btbh_volume_cloud_hash(cx + 1.0f, cy + 1.0f);
    const float top = a + (b - a) * wx;
    const float bottom = c + (d - c) * wx;
    return top + (bottom - top) * wy;
}

/* The share of the sun a cloud layer's shadow leaves at a point (production_model.frag's btbh_cloud_light). */
static inline float btbh_volume_cloud_light(const BTBHVolumeFroxelUniforms *u, const float p[3]) {
    const float strength = u->cloud_controls[3];
    const float to_sun[3] = {-u->sun_direction_energy[0], -u->sun_direction_energy[1], -u->sun_direction_energy[2]};
    if (strength <= 0.0f || to_sun[1] <= 0.05f) {
        return 1.0f;
    }
    const float rise = u->cloud_shape[2] - p[1] > 0.0f ? u->cloud_shape[2] - p[1] : 0.0f;
    const float lx = (p[0] + to_sun[0] * (rise / to_sun[1]) + u->cloud_controls[0]) * u->cloud_controls[2];
    const float ly = (p[2] + to_sun[2] * (rise / to_sun[1]) + u->cloud_controls[1]) * u->cloud_controls[2];
    const float density = 0.5f * btbh_volume_cloud_noise(lx, ly) +
        0.3f * btbh_volume_cloud_noise(lx * 2.13f + 17.3f, ly * 2.13f + 5.9f) +
        0.2f * btbh_volume_cloud_noise(lx * 4.37f + 3.1f, ly * 4.37f + 23.7f);
    const float threshold = 1.0f - u->cloud_shape[0];
    const float cover = btbh_volume_smoothstep(threshold - u->cloud_shape[1], threshold + u->cloud_shape[1], density);
    return 1.0f - strength * cover;
}

/* ---- Shapes, profiles, phase ---- */

/* Henyey-Greenstein's phase times 4 pi (1 at every angle for g = 0); cos_theta between the light's travel and the way to
   the eye. */
static inline float btbh_volume_phase(float g, float cos_theta) {
    const float g2 = g * g;
    float d = 1.0f + g2 - 2.0f * g * cos_theta;
    d = d > 1.0e-4f ? d : 1.0e-4f;
    return (1.0f - g2) / (d * sqrtf(d));
}

/* A volume's weight at p (0 outside), and r (its distance from the centre in its own frame; BOX the largest axis). */
static inline float btbh_volume_shape_weight(const BTBHVolumeRecord *record, const float p[3], float *r_out) {
    const float d[3] = {
        p[0] - record->center_density[0], p[1] - record->center_density[1], p[2] - record->center_density[2],
    };
    const float q[3] = {
        btbh_volume_dot3(record->inverse_x, d), btbh_volume_dot3(record->inverse_y, d),
        btbh_volume_dot3(record->inverse_z, d),
    };
    const uint32_t shape = record->info[0];
    const float edge = record->inverse_x[3];
    float weight = 0.0f;
    float r = 0.0f;
    if (shape == (uint32_t)BTBH_GPU_SCENE_VOLUME_BOX) {
        const float ax = fabsf(q[0]);
        const float ay = fabsf(q[1]);
        const float az = fabsf(q[2]);
        r = ax > ay ? (ax > az ? ax : az) : (ay > az ? ay : az);
        if (r < 1.0f) {
            weight = 1.0f;
            if (edge > 0.0f) {
                weight = (1.0f - btbh_volume_smoothstep(1.0f - edge, 1.0f, ax)) *
                    (1.0f - btbh_volume_smoothstep(1.0f - edge, 1.0f, ay)) *
                    (1.0f - btbh_volume_smoothstep(1.0f - edge, 1.0f, az));
            }
        }
    } else {
        const float r2 = btbh_volume_dot3(q, q);
        r = sqrtf(r2);
        if (r2 < 1.0f) {
            if (shape == (uint32_t)BTBH_GPU_SCENE_VOLUME_GAUSSIAN) {
                weight = (expf(-BTBH_VOLUME_GAUSSIAN_K * r2) - BTBH_VOLUME_GAUSSIAN_FLOOR) /
                    (1.0f - BTBH_VOLUME_GAUSSIAN_FLOOR);
            } else {
                weight = edge > 0.0f ? 1.0f - btbh_volume_smoothstep(1.0f - edge, 1.0f, r) : 1.0f;
            }
        }
    }
    *r_out = r;
    return weight;
}

/* A field's height profile at y: (y - bottom) / (top - bottom) to the profile_exponent up to top, fading over
   top_softness above. */
static inline float btbh_volume_profile(const BTBHVolumeFieldUniforms *field, float y) {
    const float bottom = field->profile[0];
    const float top = field->profile[1];
    const float softness = field->profile[2];
    const float exponent = field->profile[3];
    if (y < bottom) {
        return 0.0f;
    }
    if (y <= top) {
        if (exponent <= 0.0f) {
            return 1.0f;
        }
        return powf((y - bottom) / (top - bottom), exponent);
    }
    if (softness <= 0.0f) {
        return 0.0f;
    }
    return 1.0f - btbh_volume_smoothstep(top, top + softness, y);
}

/* Where a field's texture is read for a point p (camera at c): its own x, z, or (ALONG_VIEW) where the ray from c
   through p meets y = anchor (its own x, z when the ray runs level or away from the plane). */
static inline void btbh_volume_field_point(const BTBHVolumeFieldUniforms *field, const float c[3], const float p[3],
    float out[2]) {
    out[0] = p[0];
    out[1] = p[2];
    if ((field->info[1] & BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW) == 0u) {
        return;
    }
    const float anchor = field->misc[1];
    const float dy = p[1] - c[1];
    if (fabsf(dy) < 1.0e-6f) {
        return;
    }
    const float t = (anchor - c[1]) / dy;
    if (!(t > 0.0f)) {
        return;
    }
    out[0] = c[0] + (p[0] - c[0]) * t;
    out[1] = c[2] + (p[2] - c[2]) * t;
}

/* A field's texture coordinate for a world x, z; false outside world_rect (or with a texture-less field everywhere when
   its rect is zero: *uv untouched, true). */
static inline bool btbh_volume_field_uv(const BTBHVolumeFieldUniforms *field, const float xz[2], float uv[2]) {
    const float *rect = field->rect;
    if (field->info[2] == 0u && rect[0] == 0.0f && rect[1] == 0.0f && rect[2] == 0.0f && rect[3] == 0.0f) {
        uv[0] = 0.5f;
        uv[1] = 0.5f;
        return true;
    }
    uv[0] = (xz[0] - rect[0]) / (rect[2] - rect[0]);
    uv[1] = (xz[1] - rect[1]) / (rect[3] - rect[1]);
    return uv[0] >= 0.0f && uv[0] <= 1.0f && uv[1] >= 0.0f && uv[1] <= 1.0f;
}

/* A field's texel value (its channel, filtered, blended between its writes, inverted) at uv: the tests' copy of the GPU's
   read. Returns 0..1. */
typedef float (*BTBHVolumeFieldReader)(void *context, uint32_t field, uint32_t which, float u, float v);

static inline float btbh_volume_field_value(const BTBHVolumeFieldUniforms *field, uint32_t index, const float uv[2],
    BTBHVolumeFieldReader reader, void *context) {
    float value = 1.0f;
    if (field->info[2] != 0u) {
        value = reader(context, index, 0u, uv[0], uv[1]);
        if (field->info[3] != 0u) {
            const float previous = reader(context, index, 1u, uv[0], uv[1]);
            value = previous + (value - previous) * field->misc[2];
        }
    }
    if ((field->info[1] & BTBH_GPU_SCENE_VOLUME_FIELD_INVERT) != 0u) {
        value = 1.0f - value;
    }
    return value;
}

/* ---- The heightfield anchor (RFC 0019 phase 2, since 0.29.0: BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT) ---- */

/* The even steps that find the first step of an anchored field's ray under the surface, and the false-position steps
   (Illinois) that refine the crossing within it (production_volume_anchor.hlsli's VOLUME_ANCHOR_STEPS and _REFINE). */
#define BTBH_VOLUME_ANCHOR_STEPS 16u
#define BTBH_VOLUME_ANCHOR_REFINE 4u
/* How far the search's span reaches past the lift's lowest and highest (world units, plus this share of the larger's
   size): the GPU's filtering never leaves it, and a flat heightfield (lowest = highest) still spans a step. */
#define BTBH_VOLUME_ANCHOR_MARGIN 0.001f
#define BTBH_VOLUME_ANCHOR_MARGIN_SHARE 0.0001f

/* The anchor's block from a lift (its checks passed, a heightfield set) and its heightfield's lowest and highest sample
   as the GPU holds them. */
static inline void btbh_volume_pack_anchor(const BTBHGPUSceneHeightLift *lift, float low, float high,
    BTBHVolumeAnchorUniforms *out) {
    memset(out, 0, sizeof(*out));
    memcpy(out->uv, lift->world_to_uv, sizeof(out->uv));
    const float scale = lift->height_scale == 0.0f ? 1.0f : lift->height_scale;
    float lowest = scale * low + lift->height_offset;
    float highest = scale * high + lift->height_offset;
    if (lowest > highest) {
        const float swap = lowest;
        lowest = highest;
        highest = swap;
    }
    const float margin = BTBH_VOLUME_ANCHOR_MARGIN +
        BTBH_VOLUME_ANCHOR_MARGIN_SHARE * fmaxf(fabsf(lowest), fabsf(highest));
    out->lift[0] = scale;
    out->lift[1] = lift->height_offset;
    out->lift[2] = lowest - margin;
    out->lift[3] = highest + margin;
}

/* Whether a field is read on the anchor's surface: a density, ALONG_VIEW and ANCHOR_LIFT. A frame with one, and an
   anchor set, runs the anchor variants. */
static inline bool btbh_volume_field_anchored(const BTBHGPUSceneVolumeField *field) {
    const uint32_t both = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
    return field->density > 0.0f && (field->flags & both) == both;
}

static inline bool btbh_volume_anchored(const BTBHGPUSceneVolumes *volumes) {
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_VOLUME_FIELD_COUNT; ++index) {
        if (btbh_volume_field_anchored(&volumes->fields[index])) {
            return true;
        }
    }
    return false;
}

/* The heightfield's h at (u, v), read bilinearly with clamped edges: the tests' copy of the GPU's read. */
typedef float (*BTBHVolumeHeightReader)(void *context, float u, float v);

/* How far the ray c + t d lies above the anchored surface y = anchor + scale * h + offset at t. */
static inline float btbh_volume_anchor_above(const BTBHVolumeAnchorUniforms *a, float anchor, const float c[3],
    const float d[3], float t, BTBHVolumeHeightReader height, void *context) {
    const float x = c[0] + d[0] * t;
    const float z = c[2] + d[2] * t;
    const float h = height(context, x * a->uv[0] + a->uv[2], z * a->uv[1] + a->uv[3]);
    return c[1] + d[1] * t - (anchor + a->lift[0] * h + a->lift[1]);
}

/* Where the ray c + t (p - c) first meets the surface y = anchor + scale * h(x, z) + offset: its t (0 or more), or -1
   where it doesn't (it runs level; it starts under the surface; it leaves the lift's heights without meeting it). The
   search spans the part of the ray within the lift's heights (anchor plus lift[2]..lift[3], widened by
   BTBH_VOLUME_ANCHOR_MARGIN_SHARE of |anchor|, so that a large anchor_height over a flat heightfield keeps a span in
   float): BTBH_VOLUME_ANCHOR_STEPS even steps find the first under the surface, BTBH_VOLUME_ANCHOR_REFINE Illinois
   false-position steps refine the crossing in that step, and the last bracket's line gives t. production_volume_anchor
   .hlsli's volume_anchor_t. */
static inline float btbh_volume_anchor_t(const BTBHVolumeAnchorUniforms *a, float anchor, const float c[3],
    const float p[3], BTBHVolumeHeightReader height, void *context) {
    const float d[3] = {p[0] - c[0], p[1] - c[1], p[2] - c[2]};
    if (fabsf(d[1]) < 1.0e-6f) {
        return -1.0f;
    }
    const float slack = BTBH_VOLUME_ANCHOR_MARGIN_SHARE * fabsf(anchor);
    const float t_low = (anchor + a->lift[2] - slack - c[1]) / d[1];
    const float t_high = (anchor + a->lift[3] + slack - c[1]) / d[1];
    const float t0 = fmaxf(fminf(t_low, t_high), 0.0f);
    const float t1 = fmaxf(t_low, t_high);
    if (!(t1 > t0)) {
        return -1.0f;
    }
    float ta = t0;
    float fa = btbh_volume_anchor_above(a, anchor, c, d, t0, height, context);
    if (!(fa > 0.0f)) {
        return fa == 0.0f ? t0 : -1.0f;
    }
    float tb = t1;
    float fb = 0.0f;
    bool found = false;
    for (uint32_t step = 1u; step <= BTBH_VOLUME_ANCHOR_STEPS; ++step) {
        const float t = t0 + (t1 - t0) * ((float)step / (float)BTBH_VOLUME_ANCHOR_STEPS);
        const float f = btbh_volume_anchor_above(a, anchor, c, d, t, height, context);
        if (f <= 0.0f) {
            tb = t;
            fb = f;
            found = true;
            break;
        }
        ta = t;
        fa = f;
    }
    if (!found) {
        return -1.0f;
    }
    int side = 0;
    for (uint32_t step = 0u; step < BTBH_VOLUME_ANCHOR_REFINE; ++step) {
        const float t = ta + (tb - ta) * fa / (fa - fb);
        const float f = btbh_volume_anchor_above(a, anchor, c, d, t, height, context);
        if (f > 0.0f) {
            ta = t;
            fa = f;
            if (side == 1) {
                fb *= 0.5f;
            }
            side = 1;
        } else {
            tb = t;
            fb = f;
            if (side == -1) {
                fa *= 0.5f;
            }
            side = -1;
        }
    }
    return ta + (tb - ta) * fa / (fa - fb);
}

/* Where an anchored field (ANCHOR_LIFT with ALONG_VIEW) is read for p, the camera at c: where the ray meets the
   anchor's surface, or (no meeting) p's own x and z, as the plane's rule where the ray runs level or away from it. Any
   other field: btbh_volume_field_point. */
static inline void btbh_volume_anchor_field_point(const BTBHVolumeFieldUniforms *field,
    const BTBHVolumeAnchorUniforms *a, BTBHVolumeHeightReader height, void *context, const float c[3], const float p[3],
    float out[2]) {
    const uint32_t both = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
    if (a == NULL || (field->info[1] & both) != both) {
        btbh_volume_field_point(field, c, p, out);
        return;
    }
    const float t = btbh_volume_anchor_t(a, field->misc[1], c, p, height, context);
    if (t >= 0.0f) {
        out[0] = c[0] + (p[0] - c[0]) * t;
        out[1] = c[2] + (p[2] - c[2]) * t;
    } else {
        out[0] = p[0];
        out[1] = p[2];
    }
}

/* ---- The churn and the anchored slab (RFC 0029, since 0.32.0: btbh_gpu_window_scene_set_volume_churn,
   BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB) ---- */

/* The churn variants' own bit in a field's packed flags (BTBHVolumeFieldUniforms.info[1], above the public byte): the
   churn names the field (production_volume_anchor.hlsli's VOLUME_FIELD_CHURN). A volume carries its public
   BTBH_GPU_SCENE_VOLUME_CHURN in its record's info[1]. */
#define BTBH_VOLUME_FIELD_CHURN 256u

/* The heightfield's texel at (u, v), read bilinearly with clamped edges: its height, then its slopes along u and v in
   heights a sample (btbh_gpu_window_heightfield_create's RGBA16F): the tests' copy of the GPU's read. */
typedef void (*BTBHVolumeAnchorTexelReader)(void *context, float u, float v, float texel[3]);

/* The churn's setter's checks: NULL, or a reason. */
static inline const char *btbh_volume_churn_problem(const BTBHGPUSceneVolumeChurn *churn) {
    if (!isfinite(churn->phase)) {
        return "phase is not finite";
    }
    if ((churn->fields & ~3u) != 0u) {
        return "fields has a bit above 1 (two fields)";
    }
    if (churn->flags != 0u) {
        return "flags is not 0";
    }
    if (churn->reserved16 != 0u) {
        return "reserved16 is not 0";
    }
    for (uint32_t index = 0u; index < 6u; ++index) {
        if (churn->reserved[index] != 0u) {
            return "reserved is not 0";
        }
    }
    return NULL;
}

/* Whether a field churns: a churn that names it, a density and a noise_strength. */
static inline bool btbh_volume_field_churns(const BTBHGPUSceneVolumeField *field, uint32_t index,
    const BTBHGPUSceneVolumeChurn *churn) {
    return churn != NULL && (churn->fields & (1u << index)) != 0u && field->density > 0.0f &&
        field->noise_strength > 0.0f;
}

/* Whether a frame at `quality` runs the churn variants: with a churn set, a field it churns (btbh_volume_field_churns;
   at QUALITY_ANALYTIC one the tier draws, btbh_volume_field_analytic: ALONG_VIEW, or since 0.33.0 a slab with
   BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS) or, from QUALITY_LOW up, a volume drawn (btbh_volume_counts) with
   BTBH_GPU_SCENE_VOLUME_CHURN and a noise_strength; with an anchor set, a field with a density and ANCHOR_SLAB (at
   QUALITY_ANALYTIC one the tier draws). Every other frame runs the passes it ran before. */
static inline bool btbh_volume_churn_runs(const BTBHGPUSceneVolumes *volumes, const BTBHGPUSceneVolumeChurn *churn,
    bool anchor_set, uint8_t quality) {
    const bool grid = quality >= (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_VOLUME_FIELD_COUNT; ++index) {
        const BTBHGPUSceneVolumeField *field = &volumes->fields[index];
        if (!grid && !btbh_volume_field_analytic(volumes, field)) {
            continue;
        }
        if (btbh_volume_field_churns(field, index, churn)) {
            return true;
        }
        if (anchor_set && field->density > 0.0f && (field->flags & BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB) != 0u) {
            return true;
        }
    }
    if (churn != NULL && grid && volumes->volumes != NULL) {
        for (uint32_t index = 0u; index < volumes->volume_count; ++index) {
            const BTBHGPUSceneVolume *volume = &volumes->volumes[index];
            if ((volume->flags & BTBH_GPU_SCENE_VOLUME_CHURN) != 0u && volume->noise_strength > 0.0f &&
                btbh_volume_counts(volume)) {
                return true;
            }
        }
    }
    return false;
}

/* The churn block: each octave's turn for the churn's phase ((1, 0) without a churn: btbh_volume_churn_turn), and with
   an anchor (its checks passed, a heightfield of width x height samples) the slab's slope scales,
   height_scale (0: 1) * world_to_uv[0] * width along x and the v counterpart along z, and half a texel in u and in v
   (0.5 / width, 0.5 / height: past the last texel centres, where the clamped read is level, the slopes are 0). */
static inline void btbh_volume_pack_churn(const BTBHGPUSceneVolumeChurn *churn, const BTBHGPUSceneHeightLift *anchor,
    uint32_t field_width, uint32_t field_height, BTBHVolumeChurnUniforms *out) {
    memset(out, 0, sizeof(*out));
    const float phase = churn != NULL ? churn->phase : 0.0f;
    btbh_volume_churn_turn(phase, 0u, &out->turn[0][0]);
    btbh_volume_churn_turn(phase, 1u, &out->turn[0][2]);
    btbh_volume_churn_turn(phase, 2u, &out->turn[1][0]);
    if (anchor != NULL && field_width > 0u && field_height > 0u) {
        const float scale = anchor->height_scale == 0.0f ? 1.0f : anchor->height_scale;
        out->slab[0] = scale * anchor->world_to_uv[0] * (float)field_width;
        out->slab[1] = scale * anchor->world_to_uv[1] * (float)field_height;
        out->slab[2] = 0.5f / (float)field_width;
        out->slab[3] = 0.5f / (float)field_height;
    }
}

/* A field's packed flags in a frame that runs the churn variants: the churn's own bit where the churn names the field
   (BTBH_VOLUME_FIELD_CHURN); without an anchor set neither anchor bit (so the variant never searches or reads the
   fallback in the heightfield's slot: the plane and the level slab, as without the bits). */
static inline uint32_t btbh_volume_churn_field_flags(const BTBHGPUSceneVolumeField *field, uint32_t index,
    const BTBHGPUSceneVolumeChurn *churn, bool anchor_set) {
    uint32_t flags = field->flags;
    if (!anchor_set) {
        flags &= ~(uint32_t)(BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB);
    }
    if (churn != NULL && (churn->fields & (1u << index)) != 0u) {
        flags |= BTBH_VOLUME_FIELD_CHURN;
    }
    return flags;
}

/* The anchored slab at a world (x, z): out[0] the lift, scale * h + offset (the anchor's lift[0] and lift[1], as
   btbh_volume_anchor_above lifts its plane), out[1] and out[2] its slopes dL/dx and dL/dz (the texel's slopes times
   the churn block's slab scales; 0 along an axis past the last texel centres, u outside
   [slab[2], 1 - slab[2]] or v outside [slab[3], 1 - slab[3]], where the clamped read is level: review 1).
   production_volume_anchor.hlsli's volume_anchor_slab. */
static inline void btbh_volume_slab_lift(const BTBHVolumeAnchorUniforms *a, const BTBHVolumeChurnUniforms *churn,
    BTBHVolumeAnchorTexelReader texel, void *context, float x, float z, float out[3]) {
    float t[3];
    const float u = x * a->uv[0] + a->uv[2];
    const float v = z * a->uv[1] + a->uv[3];
    texel(context, u, v, t);
    const bool inside_u = u >= churn->slab[2] && u <= 1.0f - churn->slab[2];
    const bool inside_v = v >= churn->slab[3] && v <= 1.0f - churn->slab[3];
    out[0] = a->lift[0] * t[0] + a->lift[1];
    out[1] = inside_u ? t[1] * churn->slab[0] : 0.0f;
    out[2] = inside_v ? t[2] * churn->slab[1] : 0.0f;
}

/* (The search's height reader from a texel reader: the texel's height.) */
typedef struct BTBHVolumeTexelHeight {
    BTBHVolumeAnchorTexelReader texel;
    void *context;
} BTBHVolumeTexelHeight;

static inline float btbh_volume_texel_height(void *context, float u, float v) {
    const BTBHVolumeTexelHeight *reader = (const BTBHVolumeTexelHeight *)context;
    float t[3];
    reader->texel(reader->context, u, v, t);
    return t[0];
}

/* The churn variants' reading of the anchor in the C reference: the anchor's block and its heightfield through
   `texel` (NULL anchor: none, as a frame without one packs), and the churn block (NULL: no churn and no slab, the
   passes without the variants). (Since 0.33.0 the froxel pass's shares variants are read with a `shares` argument
   beside it: btbh_volume_medium_at_shared.) */
typedef struct BTBHVolumeChurnRead {
    const BTBHVolumeChurnUniforms *churn;
    const BTBHVolumeAnchorUniforms *anchor;
    BTBHVolumeAnchorTexelReader texel;
    void *context;
} BTBHVolumeChurnRead;

/* ---- The lamps' share per field and a clearing's share (RFC 0030, since 0.33.0:
   btbh_gpu_window_scene_set_volume_lights, BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE) ---- */

/* The largest share the setter takes: a half float's largest (the grid's texels are halves; review 1). It keeps the
   share finite for any real density: a larger finite one, FLT_MAX, overflows the scattering to infinity, and infinity
   times a froxel no lamp reaches (0) is NaN. It doesn't bound the product: an absurd density (a field's sigma * albedo
   past about 1e33) can still overflow at 65504, as a huge local_light_scale already could (the delta review). */
#define BTBH_VOLUME_SHARE_MAX 65504.0f

/* The light shares' setter's checks: true, or false with `message` naming the word. */
static inline bool btbh_volume_lights_check(const BTBHGPUSceneVolumeLights *lights, char *message, size_t capacity) {
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_VOLUME_FIELD_COUNT; ++index) {
        const float share = lights->field_local_light_scale[index];
        if (!isfinite(share) || share < 0.0f || share > BTBH_VOLUME_SHARE_MAX) {
            (void)snprintf(message, capacity, "Volume lights: field_local_light_scale[%u] is %s", index,
                !isfinite(share) ? "not finite" : (share < 0.0f ? "below 0" : "above 65504"));
            return false;
        }
    }
    for (uint32_t index = 0u; index < 6u; ++index) {
        if (lights->reserved[index] != 0u) {
            (void)snprintf(message, capacity, "Volume lights: reserved[%u] is not 0", index);
            return false;
        }
    }
    return true;
}

/* A field's share of the lamps and point lights: its field_local_light_scale (0: 1); 1 without the call. */
static inline float btbh_volume_field_share(const BTBHGPUSceneVolumeLights *lights, uint32_t index) {
    if (lights == NULL) {
        return 1.0f;
    }
    const float share = lights->field_local_light_scale[index];
    return share > 0.0f ? share : 1.0f;
}

/* A clearing's share as the shares variants read it from its record's density: its density with CLEARS_SHARE, 1
   without (CLEARS alone thins by its whole weight). */
static inline float btbh_volume_clear_share(const BTBHGPUSceneVolume *volume) {
    return (volume->flags & BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE) != 0u ? volume->density : 1.0f;
}

/* Whether a frame at `quality` runs the froxel pass's shares variants: from QUALITY_LOW up (QUALITY_ANALYTIC draws no
   lamps and no clearings), a share other than 1 (btbh_volume_field_share) for a field with a density, lit and taking
   local lights, or a CLEARS_SHARE clearing counted (btbh_volume_counts: a density above 0; even if culled, outside
   every view's grid) with a density below 1. Every other frame runs the passes it ran before. */
static inline bool btbh_volume_shares_runs(const BTBHGPUSceneVolumes *volumes, const BTBHGPUSceneVolumeLights *lights,
    uint8_t quality) {
    if (quality < (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_LOW) {
        return false;
    }
    const uint32_t dark = BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT | BTBH_GPU_SCENE_VOLUME_FIELD_NO_LOCAL_LIGHTS;
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_VOLUME_FIELD_COUNT; ++index) {
        const BTBHGPUSceneVolumeField *field = &volumes->fields[index];
        if (field->density > 0.0f && (field->flags & dark) == 0u && btbh_volume_field_share(lights, index) != 1.0f) {
            return true;
        }
    }
    if (volumes->volumes != NULL) {
        const uint32_t both = BTBH_GPU_SCENE_VOLUME_CLEARS | BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE;
        for (uint32_t index = 0u; index < volumes->volume_count; ++index) {
            const BTBHGPUSceneVolume *volume = &volumes->volumes[index];
            if ((volume->flags & both) == both && btbh_volume_counts(volume) && volume->density < 1.0f) {
                return true;
            }
        }
    }
    return false;
}

/* ---- The global medium's start and ramp (since 0.19.1: global_start, global_ramp) ---- */

/* The start and the ramp as view depths: far_distance * value / 255. Both 0: none. */
static inline void btbh_volume_haze(const BTBHGPUSceneVolumes *volumes, float *start, float *ramp) {
    *start = volumes->far_distance * (float)volumes->global_start / 255.0f;
    *ramp = volumes->far_distance * (float)volumes->global_ramp / 255.0f;
}

/* ---- The global medium's own cap (since 0.20.0: BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL) ---- */

/* The global medium's own cap: maximum_opacity with the flag where it caps anything (above 0, below 1); 0 otherwise,
   when the setting draws as without the flag, on the same passes. */
static inline float btbh_volume_global_cap(const BTBHGPUSceneVolumes *volumes) {
    if ((volumes->flags & BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL) == 0u || !(volumes->maximum_opacity > 0.0f) ||
        !(volumes->maximum_opacity < 1.0f)) {
        return 0.0f;
    }
    return volumes->maximum_opacity;
}

/* The cap every medium takes at the end (the apply's, the analytic tier's and the IN_VOLUMES variants'):
   maximum_opacity (0: 1), or 1 with the global medium's own cap, which leaves the fields and the local volumes
   uncapped. */
static inline float btbh_volume_opacity_cap(const BTBHGPUSceneVolumes *volumes) {
    if (btbh_volume_global_cap(volumes) > 0.0f) {
        return 1.0f;
    }
    return volumes->maximum_opacity > 0.0f ? volumes->maximum_opacity : 1.0f;
}

/* The global medium's share at view depth z: from 0 at start to 1 at start + ramp, linearly (a step at start without a
   ramp). Only asked with a start or a ramp. */
static inline float btbh_volume_haze_factor(float start, float ramp, float z) {
    if (ramp > 0.0f) {
        return btbh_volume_saturate((z - start) / ramp);
    }
    return z >= start ? 1.0f : 0.0f;
}

/* (Since 0.19.1, BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT) the share of a unit of length that is a unit of height on the
   ray from c through p: the ray direction's |y|. */
static inline float btbh_volume_by_height(const float c[3], const float p[3]) {
    const float d[3] = {p[0] - c[0], p[1] - c[1], p[2] - c[2]};
    const float length = sqrtf(btbh_volume_dot3(d, d));
    return length > 1.0e-6f ? fabsf(d[1]) / length : 1.0f;
}

/* The height fog's optical depth along a segment (density * exp(-falloff (y - base)), capped as the grid's). */
static inline float btbh_volume_height_integral(const float height[4], float y0, float dy, float length) {
    if (!(height[0] > 0.0f)) {
        return 0.0f;
    }
    float e0 = -height[2] * (y0 - height[1]);
    e0 = e0 < BTBH_VOLUME_HEIGHT_EXPONENT_LIMIT ? e0 : BTBH_VOLUME_HEIGHT_EXPONENT_LIMIT;
    const float k = height[2] * dy;
    if (fabsf(k * length) < 1.0e-4f) {
        return height[0] * expf(e0) * length;
    }
    return height[0] * expf(e0) * (1.0f - expf(-k * length)) / k;
}

/* ---- The medium at a point ---- */

typedef struct BTBHVolumeMedium {
    float extinction;          /* sigma_t */
    float scatter[3];          /* sum of lit media's density * albedo * light_scale */
    float scatter_local[3];    /* those that take the local lights */
    float phase_weight;        /* sum of density * mean albedo, for the phase */
    float phase_sum;           /* sum of that times g */
    float emission[3];         /* sum of density * emission (emission per unit length) */
    float local_extinction;    /* the local volumes' share of sigma_t */
    /* (Since 0.20.0, for the global-cap variant) the global medium's share of sigma_t. */
    float global_extinction;
    /* (Since 0.51.0, BTBH_VOLUME_CONTROL_THIN) the extinction taken over the slice (the height fog's, the local
       volumes'), its parts gathered by the slice's quarters and its moment (times the way through the slice, 0..1). */
    float thin_extinction;
    float thin_knots[3];
    float thin_moment;
} BTBHVolumeMedium;

/* (Since 0.51.0, BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS) a volume over a slice, from start on along way (the whole slice):
   its average weight, that times its average r, its weight's moment and the parts of the average gathered by the
   slice's quarters. The part of the slice inside the shape is cut in BTBH_VOLUME_THIN_STEPS, each taken at its middle
   and shared out over the quarters it spans, so a sheet far thinner than the slice counts in full. */
typedef struct BTBHVolumeThin {
    float weight;
    float weight_r;
    float moment;
    float knots[3];
} BTBHVolumeThin;

static inline void btbh_volume_thin_weight(const BTBHVolumeRecord *record, const float start[3], const float way[3],
    BTBHVolumeThin *out) {
    memset(out, 0, sizeof(*out));
    const float d[3] = {start[0] - record->center_density[0], start[1] - record->center_density[1],
        start[2] - record->center_density[2]};
    const float a[3] = {btbh_volume_dot3(record->inverse_x, d), btbh_volume_dot3(record->inverse_y, d),
        btbh_volume_dot3(record->inverse_z, d)};
    const float b[3] = {btbh_volume_dot3(record->inverse_x, way), btbh_volume_dot3(record->inverse_y, way),
        btbh_volume_dot3(record->inverse_z, way)};
    float t0 = 0.0f;
    float t1 = 1.0f;
    if (record->info[0] == (uint32_t)BTBH_GPU_SCENE_VOLUME_BOX) {
        for (int axis = 0; axis < 3; ++axis) {
            if (fabsf(b[axis]) > 1.0e-7f) {
                const float u0 = (-1.0f - a[axis]) / b[axis];
                const float u1 = (1.0f - a[axis]) / b[axis];
                t0 = fmaxf(t0, fminf(u0, u1));
                t1 = fminf(t1, fmaxf(u0, u1));
            } else if (fabsf(a[axis]) >= 1.0f) {
                t1 = -1.0f;
            }
        }
    } else {
        const float bb = btbh_volume_dot3(b, b);
        const float ab = btbh_volume_dot3(a, b);
        const float root = ab * ab - bb * (btbh_volume_dot3(a, a) - 1.0f);
        if (!(bb > 0.0f) || root <= 0.0f) {
            return;
        }
        t0 = fmaxf(t0, (-ab - sqrtf(root)) / bb);
        t1 = fminf(t1, (-ab + sqrtf(root)) / bb);
    }
    const float step = (t1 - t0) / (float)BTBH_VOLUME_THIN_STEPS;
    if (!(step > 0.0f)) {
        return;
    }
    for (uint32_t index = 0u; index < BTBH_VOLUME_THIN_STEPS; ++index) {
        const float from = t0 + step * (float)index;
        const float t = from + 0.5f * step;
        const float p[3] = {start[0] + way[0] * t, start[1] + way[1] * t, start[2] + way[2] * t};
        float r = 0.0f;
        const float w = btbh_volume_shape_weight(record, p, &r) * step;
        out->weight += w;
        out->weight_r += w * r;
        out->moment += w * t;
        for (int knot = 0; knot < 3; ++knot) {
            out->knots[knot] += w * btbh_volume_saturate((0.25f * (float)(knot + 1) - from) / step);
        }
    }
}

/* (Since 0.51.0) the shares of the medium's extinction gathered by the slice's quarters, what isn't taken over the
   slice even in it. */
static inline void btbh_volume_thin_knots(const BTBHVolumeMedium *medium, float knots[3]) {
    const float rest = fmaxf(medium->extinction - medium->thin_extinction, 0.0f);
    for (int knot = 0; knot < 3; ++knot) {
        const float even = 0.25f * (float)(knot + 1);
        knots[knot] = medium->extinction > BTBH_VOLUME_EMPTY
            ? btbh_volume_saturate((medium->thin_knots[knot] + rest * even) / medium->extinction)
            : even;
    }
}

/* (Since 0.51.0) where in a slice's share of the media a point f (0..1) of the way through it lies: knots joined by
   straight lines (the apply pass's volume_thin_share). */
static inline float btbh_volume_thin_share(float f, const float knots[3]) {
    const float x = btbh_volume_saturate(f) * 4.0f;
    if (x < 1.0f) {
        return knots[0] * x;
    }
    if (x < 2.0f) {
        return knots[0] + (knots[1] - knots[0]) * (x - 1.0f);
    }
    return x < 3.0f ? knots[1] + (knots[2] - knots[1]) * (x - 2.0f) : knots[2] + (1.0f - knots[2]) * (x - 3.0f);
}

/* (Since 0.51.0) the point a froxel is lit at: with BTBH_VOLUME_CONTROL_THIN the middle of what its slice holds, else
   its centre p, left as it is. */
static inline void btbh_volume_thin_point(const BTBHVolumeFroxelUniforms *u, uint32_t i, uint32_t j, uint32_t k,
    const BTBHVolumeMedium *medium, float p[3]) {
    if ((u->controls[2] & BTBH_VOLUME_CONTROL_THIN) == 0u || !(medium->extinction > BTBH_VOLUME_EMPTY)) {
        return;
    }
    const float rest = fmaxf(medium->extinction - medium->thin_extinction, 0.0f);
    const float middle = btbh_volume_saturate((medium->thin_moment + 0.5f * rest) / medium->extinction);
    (void)btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, u->grid, u->depth, (float)i + 0.5f,
        (float)j + 0.5f, (float)k + middle, p);
}

static inline void btbh_volume_medium_add(BTBHVolumeMedium *medium, float sigma, const float albedo[3], float g,
    const float emission[3], float light_scale, bool lit, bool local_lights) {
    if (sigma <= 0.0f) {
        return;
    }
    medium->extinction += sigma;
    medium->emission[0] += sigma * emission[0];
    medium->emission[1] += sigma * emission[1];
    medium->emission[2] += sigma * emission[2];
    if (!lit) {
        return;
    }
    const float s[3] = {sigma * albedo[0] * light_scale, sigma * albedo[1] * light_scale,
        sigma * albedo[2] * light_scale};
    medium->scatter[0] += s[0];
    medium->scatter[1] += s[1];
    medium->scatter[2] += s[2];
    if (local_lights) {
        medium->scatter_local[0] += s[0];
        medium->scatter_local[1] += s[1];
        medium->scatter_local[2] += s[2];
    }
    const float weight = (s[0] + s[1] + s[2]) * (1.0f / 3.0f);
    medium->phase_weight += weight;
    medium->phase_sum += weight * g;
}

/* (Since 0.33.0, RFC 0030) a field's share of the lamps and point lights, after btbh_volume_medium_add took it at 1:
   what it takes beyond 1, sigma * albedo * (share - 1), joins scatter_local when it is lit and takes local lights (the
   shares variants' order, so that a share of 1 adds 0 and leaves the sum the pass's without them). */
static inline void btbh_volume_medium_add_share(BTBHVolumeMedium *medium, float sigma, const float albedo[3], bool lit,
    bool local_lights, float share) {
    if (!(sigma > 0.0f) || !lit || !local_lights) {
        return;
    }
    medium->scatter_local[0] += sigma * albedo[0] * (share - 1.0f);
    medium->scatter_local[1] += sigma * albedo[1] * (share - 1.0f);
    medium->scatter_local[2] += sigma * albedo[2] * (share - 1.0f);
}

/* A froxel box: each corner's coordinates in BTBH_VOLUME_BOX_BITS bits. */
static inline uint32_t btbh_volume_box_pack(uint32_t x, uint32_t y, uint32_t z) {
    return x | (y << BTBH_VOLUME_BOX_BITS) | (z << (2u * BTBH_VOLUME_BOX_BITS));
}

static inline bool btbh_volume_box_holds(const BTBHVolumeRecord *record, uint32_t i, uint32_t j, uint32_t k) {
    const uint32_t mask = (1u << BTBH_VOLUME_BOX_BITS) - 1u;
    const uint32_t low = record->info[2];
    const uint32_t high = record->info[3];
    return i >= (low & mask) && i <= (high & mask) &&
        j >= ((low >> BTBH_VOLUME_BOX_BITS) & mask) && j <= ((high >> BTBH_VOLUME_BOX_BITS) & mask) &&
        k >= ((low >> (2u * BTBH_VOLUME_BOX_BITS)) & mask) && k <= ((high >> (2u * BTBH_VOLUME_BOX_BITS)) & mask);
}

/* (Since 0.32.0) the churn a record's noise takes in the churn variants: the read's churn block with
   BTBH_GPU_SCENE_VOLUME_CHURN, NULL (unturned: (1, 0), today's values) otherwise. */
static inline const BTBHVolumeChurnUniforms *btbh_volume_record_churn(const BTBHVolumeRecord *record,
    const BTBHVolumeChurnRead *read) {
    return read != NULL && read->churn != NULL && (record->info[1] & BTBH_GPU_SCENE_VOLUME_CHURN) != 0u
        ? read->churn
        : NULL;
}

/* The medium at froxel (i, j, k)'s centre p: the global medium and the fields (thinned by CLEARS volumes), the local
   volumes whose box holds the froxel. Since 0.32.0 (RFC 0029) as the churn variants take it with `read` (NULL: the
   passes without them): a field with BTBH_VOLUME_FIELD_CHURN and a volume with BTBH_GPU_SCENE_VOLUME_CHURN turned by
   its churn block; with its anchor, an ANCHOR_LIFT field read on the anchor's surface and an ANCHOR_SLAB field's
   profile read over the anchor (and BY_HEIGHT counting the height over it). Since 0.33.0 (RFC 0030) with `shares`
   as the shares variants take it (false: the passes without them): a clearing thins by 1 - share * saturate(w), its
   share its record's density (btbh_volume_clear_share), and a field's scattering joins the local lights' times its
   block's misc[3] (btbh_volume_medium_add_share). */
static inline void btbh_volume_medium_at_shared(const BTBHVolumeFroxelUniforms *u, const BTBHVolumeRecord *records,
    uint32_t i, uint32_t j, uint32_t k, const float p[3], BTBHVolumeFieldReader reader, void *context,
    const BTBHVolumeChurnRead *read, bool shares, BTBHVolumeMedium *out) {
    memset(out, 0, sizeof(*out));
    /* (Since 0.51.0: the slice's near end and the way through it, for what is taken over it.) */
    bool thin_layers = (u->controls[2] & BTBH_VOLUME_CONTROL_THIN) != 0u;
    float slice_start[3] = {0.0f, 0.0f, 0.0f};
    float slice_way[3] = {0.0f, 0.0f, 0.0f};
    if (thin_layers) {
        float end[3] = {0.0f, 0.0f, 0.0f};
        thin_layers = btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, u->grid, u->depth,
                (float)i + 0.5f, (float)j + 0.5f, (float)k, slice_start) &&
            btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, u->grid, u->depth,
                (float)i + 0.5f, (float)j + 0.5f, (float)k + 1.0f, end);
        for (int axis = 0; axis < 3; ++axis) {
            slice_way[axis] = end[axis] - slice_start[axis];
        }
    }
    const uint32_t octaves = u->controls[1];
    const uint32_t first = u->controls[0];
    const uint32_t count = u->grid[3];
    float clear = 1.0f;
    for (uint32_t index = 0u; index < count; ++index) {
        const BTBHVolumeRecord *record = &records[first + index];
        if ((record->info[1] & BTBH_GPU_SCENE_VOLUME_CLEARS) == 0u || !btbh_volume_box_holds(record, i, j, k)) {
            continue;
        }
        float r = 0.0f;
        float w = btbh_volume_shape_weight(record, p, &r);
        if (w > 0.0f) {
            w *= btbh_volume_noise_factor_turned(record->inverse_y[3], record->inverse_z[3], record->noise_light, p,
                octaves, btbh_volume_record_churn(record, read));
            if (shares) {
                /* (Since 0.33.0: the clearing's share, its record's density.) */
                clear *= 1.0f - btbh_volume_saturate(w) * record->center_density[3];
            } else {
                clear *= 1.0f - btbh_volume_saturate(w);
            }
        }
    }
    /* (Since 0.32.0: the anchor as the churn variants read it.) */
    const bool anchored = read != NULL && read->anchor != NULL && read->texel != NULL;
    BTBHVolumeTexelHeight texel_height = {anchored ? read->texel : NULL, anchored ? read->context : NULL};
    float slab[3] = {0.0f, 0.0f, 0.0f};
    if (anchored && read->churn != NULL &&
        ((u->fields[0].info[1] | u->fields[1].info[1]) & BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB) != 0u) {
        btbh_volume_slab_lift(read->anchor, read->churn, read->texel, read->context, p[0], p[2], slab);
    }
    const float camera[3] = {u->camera_position[0], u->camera_position[1], u->camera_position[2]};
    const bool global_lit = (u->controls[2] & BTBH_VOLUME_CONTROL_GLOBAL_UNLIT) == 0u;
    float global = u->global_albedo_density[3];
    if (u->height[0] > 0.0f && thin_layers) {
        /* (Since 0.51.0: the height fog's average over the slice, and its parts by the quarters.) */
        out->thin_extinction = btbh_volume_height_integral(u->height, slice_start[1], slice_way[1], 1.0f);
        for (int knot = 0; knot < 3; ++knot) {
            out->thin_knots[knot] = btbh_volume_height_integral(u->height, slice_start[1], slice_way[1],
                0.25f * (float)(knot + 1));
        }
        global += out->thin_extinction;
    } else if (u->height[0] > 0.0f) {
        float exponent = -u->height[2] * (p[1] - u->height[1]);
        exponent = exponent < BTBH_VOLUME_HEIGHT_EXPONENT_LIMIT ? exponent : BTBH_VOLUME_HEIGHT_EXPONENT_LIMIT;
        global += u->height[0] * expf(exponent);
    }
    float thin_scale = clear;
    /* (Since 0.19.1: the start and the ramp, height[3] and scales[3], at the point's view depth.) */
    if (u->height[3] > 0.0f || u->scales[3] > 0.0f) {
        const float haze =
            btbh_volume_haze_factor(u->height[3], u->scales[3], btbh_volume_view_depth(u->view_projection, p));
        global *= haze;
        thin_scale *= haze;
    }
    /* (The height fog's moment from its parts: a quarter's at its middle.) */
    out->thin_extinction *= thin_scale;
    for (int knot = 0; knot < 3; ++knot) {
        out->thin_knots[knot] *= thin_scale;
    }
    out->thin_moment = 0.875f * out->thin_extinction -
        0.25f * (out->thin_knots[0] + out->thin_knots[1] + out->thin_knots[2]);
    btbh_volume_medium_add(out, global * clear, u->global_albedo_density, u->global_emission_g[3],
        u->global_emission_g, 1.0f, global_lit, true);
    /* (Since 0.20.0: the global medium's own share, which the global-cap variant stores.) */
    if (global * clear > 0.0f) {
        out->global_extinction = global * clear;
    }
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_VOLUME_FIELD_COUNT; ++index) {
        const BTBHVolumeFieldUniforms *field = &u->fields[index];
        if (!(field->albedo_density[3] > 0.0f)) {
            continue;
        }
        const uint32_t flags = field->info[1];
        const bool slabbed = anchored && read->churn != NULL &&
            (flags & BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB) != 0u;
        const float profile = btbh_volume_profile(field, slabbed ? p[1] - slab[0] : p[1]);
        if (profile <= 0.0f) {
            continue;
        }
        float xz[2];
        float uv[2];
        if (anchored) {
            btbh_volume_anchor_field_point(field, read->anchor, btbh_volume_texel_height, &texel_height, camera, p, xz);
        } else {
            btbh_volume_field_point(field, camera, p, xz);
        }
        if (!btbh_volume_field_uv(field, xz, uv)) {
            continue;
        }
        const float value = btbh_volume_field_value(field, index, uv, reader, context);
        if (value <= 0.0f) {
            continue;
        }
        const BTBHVolumeChurnUniforms *field_churn =
            read != NULL && (flags & BTBH_VOLUME_FIELD_CHURN) != 0u ? read->churn : NULL;
        const float noise = btbh_volume_noise_factor_turned(field->noise[3], field->misc[0], field->noise, p, octaves,
            field_churn);
        float sigma = field->albedo_density[3] * value * profile * noise * clear;
        if ((flags & BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT) != 0u) {
            if (slabbed) {
                /* (Since 0.32.0: the height over the anchor crossed, |d.y - grad L . d.xz|.) */
                const float d[3] = {p[0] - camera[0], p[1] - camera[1], p[2] - camera[2]};
                const float length = sqrtf(btbh_volume_dot3(d, d));
                sigma *= length > 1.0e-6f ? fabsf(d[1] - (slab[1] * d[0] + slab[2] * d[2])) / length : 1.0f;
            } else {
                sigma *= btbh_volume_by_height(camera, p);
            }
        }
        btbh_volume_medium_add(out, sigma, field->albedo_density, field->emission_g[3], field->emission_g, 1.0f,
            (flags & BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT) == 0u,
            (flags & BTBH_GPU_SCENE_VOLUME_FIELD_NO_LOCAL_LIGHTS) == 0u);
        if (shares) {
            /* (Since 0.33.0: the field's share of the lamps and point lights, its block's misc[3].) */
            btbh_volume_medium_add_share(out, sigma, field->albedo_density,
                (flags & BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT) == 0u,
                (flags & BTBH_GPU_SCENE_VOLUME_FIELD_NO_LOCAL_LIGHTS) == 0u, field->misc[3]);
        }
    }
    for (uint32_t index = 0u; index < count; ++index) {
        const BTBHVolumeRecord *record = &records[first + index];
        if ((record->info[1] & BTBH_GPU_SCENE_VOLUME_CLEARS) != 0u || !btbh_volume_box_holds(record, i, j, k)) {
            continue;
        }
        float r = 0.0f;
        float w = 0.0f;
        float noise_point[3] = {p[0], p[1], p[2]};
        BTBHVolumeThin thin;
        memset(&thin, 0, sizeof(thin));
        if (thin_layers) {
            /* (Since 0.51.0: the volume's average over the slice, its noise at the middle of what the slice holds.) */
            btbh_volume_thin_weight(record, slice_start, slice_way, &thin);
            w = thin.weight;
            r = w > 0.0f ? thin.weight_r / w : 0.0f;
            for (int axis = 0; w > 0.0f && axis < 3; ++axis) {
                noise_point[axis] = slice_start[axis] + slice_way[axis] * (thin.moment / w);
            }
        } else {
            w = btbh_volume_shape_weight(record, p, &r);
        }
        if (w <= 0.0f) {
            continue;
        }
        const float noise = btbh_volume_noise_factor_turned(record->inverse_y[3], record->inverse_z[3],
            record->noise_light, noise_point, octaves, btbh_volume_record_churn(record, read));
        const float sigma = record->center_density[3] * w * noise;
        if (sigma <= 0.0f) {
            continue;
        }
        const float glow = 1.0f - record->emission_falloff[3] * r;
        const float emission[3] = {
            record->emission_falloff[0] * glow, record->emission_falloff[1] * glow, record->emission_falloff[2] * glow,
        };
        const uint32_t flags = record->info[1];
        btbh_volume_medium_add(out, sigma, record->albedo_g, record->albedo_g[3], emission, record->noise_light[3],
            (flags & BTBH_GPU_SCENE_VOLUME_UNLIT) == 0u, (flags & BTBH_GPU_SCENE_VOLUME_NO_LOCAL_LIGHTS) == 0u);
        out->local_extinction += sigma;
        const float volume_scale = record->center_density[3] * noise;
        out->thin_extinction += volume_scale * thin.weight;
        out->thin_moment += volume_scale * thin.moment;
        for (int knot = 0; knot < 3; ++knot) {
            out->thin_knots[knot] += volume_scale * thin.knots[knot];
        }
    }
}

/* The medium as the churn variants take it (btbh_volume_medium_at_shared without the shares). */
static inline void btbh_volume_medium_at_churned(const BTBHVolumeFroxelUniforms *u, const BTBHVolumeRecord *records,
    uint32_t i, uint32_t j, uint32_t k, const float p[3], BTBHVolumeFieldReader reader, void *context,
    const BTBHVolumeChurnRead *read, BTBHVolumeMedium *out) {
    btbh_volume_medium_at_shared(u, records, i, j, k, p, reader, context, read, false, out);
}

/* The medium as the passes without the churn variants take it (btbh_volume_medium_at_churned without a read). */
static inline void btbh_volume_medium_at(const BTBHVolumeFroxelUniforms *u, const BTBHVolumeRecord *records,
    uint32_t i, uint32_t j, uint32_t k, const float p[3], BTBHVolumeFieldReader reader, void *context,
    BTBHVolumeMedium *out) {
    btbh_volume_medium_at_churned(u, records, i, j, k, p, reader, context, NULL, out);
}

/* ---- Light ---- */

/* The height fog's transmittance from p to the sun (a sun at least BTBH_VOLUME_SUN_MIN_RISE high). */
static inline float btbh_volume_height_sun_transmittance(const BTBHVolumeFroxelUniforms *u, const float p[3]) {
    if (!(u->height[0] > 0.0f)) {
        return 1.0f;
    }
    float rise = -u->sun_direction_energy[1];
    rise = rise > BTBH_VOLUME_SUN_MIN_RISE ? rise : BTBH_VOLUME_SUN_MIN_RISE;
    float exponent = -u->height[2] * (p[1] - u->height[1]);
    exponent = exponent < BTBH_VOLUME_HEIGHT_EXPONENT_LIMIT ? exponent : BTBH_VOLUME_HEIGHT_EXPONENT_LIMIT;
    const float optical = u->height[0] * expf(exponent) / (u->height[2] * rise);
    return expf(-optical);
}

/* The sky's light a medium takes (rgb): the irradiance SH's mean with image-based lighting, else the ambient colour, both
   times ambient_energy. */
static inline void btbh_volume_sky(const BTBHGPUSceneLighting *lighting, float out[3]) {
    if (lighting->ibl_enabled != 0u) {
        for (int channel = 0; channel < 3; ++channel) {
            const float mean = 0.2820948f * lighting->irradiance_sh[channel];
            out[channel] = (mean > 0.0f ? mean : 0.0f) * lighting->ambient_energy;
        }
    } else {
        out[0] = lighting->ambient_red * lighting->ambient_energy;
        out[1] = lighting->ambient_green * lighting->ambient_energy;
        out[2] = lighting->ambient_blue * lighting->ambient_energy;
    }
}

/* The light a point receives, before its scattering: sun_and_sky (sun at `sun_visibility` and the sky) and local (the
   lamps and point lights, times local_light_scale); `view` the unit way from p to the eye. The point lights are eased
   against the rest by `base_luminance` as a lit surface eases them (the caller's medium-weighted luminance). */
static inline void btbh_volume_light(const BTBHVolumeFroxelUniforms *u, const float p[3], const float view[3], float g,
    float sun_visibility, float sun_and_sky[3], float lamps[3], float points[3]) {
    for (int channel = 0; channel < 3; ++channel) {
        sun_and_sky[channel] = u->sky[channel] * u->scales[0];
        lamps[channel] = 0.0f;
        points[channel] = 0.0f;
    }
    const float energy = u->sun_direction_energy[3];
    if (energy > 0.0f) {
        float travel[3] = {u->sun_direction_energy[0], u->sun_direction_energy[1], u->sun_direction_energy[2]};
        const float length = sqrtf(btbh_volume_dot3(travel, travel));
        if (length > 1.0e-8f) {
            travel[0] /= length;
            travel[1] /= length;
            travel[2] /= length;
            const float phase = btbh_volume_phase(g, btbh_volume_dot3(travel, view));
            const float shade = sun_visibility * btbh_volume_cloud_light(u, p) * btbh_volume_height_sun_transmittance(u, p);
            for (int channel = 0; channel < 3; ++channel) {
                sun_and_sky[channel] += u->sun_color[channel] * energy * shade * phase * BTBH_VOLUME_INVERSE_PI;
            }
        }
    }
    const uint32_t lamp_count = (uint32_t)(u->lamp_controls[0] + 0.5f) < BTBH_GPU_SCENE_MAX_LAMPS
        ? (uint32_t)(u->lamp_controls[0] + 0.5f)
        : BTBH_GPU_SCENE_MAX_LAMPS;
    const float core = u->lamp_controls[1];
    const float core_squared = core * core > 0.0001f ? core * core : 0.0001f;
    for (uint32_t index = 0u; index < lamp_count; ++index) {
        const float *lamp = u->lamp_position_reach[index];
        const float delta[3] = {lamp[0] - p[0], lamp[1] - p[1], lamp[2] - p[2]};
        const float distance_squared = btbh_volume_dot3(delta, delta);
        const float reach_squared = lamp[3] * lamp[3];
        const float lamp_energy = u->lamp_color_energy[index][3];
        if (distance_squared >= reach_squared || lamp_energy <= 0.0f) {
            continue;
        }
        const float fade = 1.0f - distance_squared / reach_squared;
        const float falloff = fade * fade * core_squared / (distance_squared + core_squared);
        const float distance = sqrtf(distance_squared);
        const float to_lamp[3] = {
            distance > 1.0e-4f ? delta[0] / distance : 0.0f,
            distance > 1.0e-4f ? delta[1] / distance : 1.0f,
            distance > 1.0e-4f ? delta[2] / distance : 0.0f,
        };
        const float travel[3] = {-to_lamp[0], -to_lamp[1], -to_lamp[2]};
        const float phase = btbh_volume_phase(g, btbh_volume_dot3(travel, view));
        for (int channel = 0; channel < 3; ++channel) {
            lamps[channel] += u->lamp_color_energy[index][channel] * lamp_energy * falloff * phase *
                BTBH_VOLUME_INVERSE_PI;
        }
    }
    const uint32_t point_count = (uint32_t)(u->point_controls[0] + 0.5f) < BTBH_GPU_SCENE_POINT_LIGHTS
        ? (uint32_t)(u->point_controls[0] + 0.5f)
        : BTBH_GPU_SCENE_POINT_LIGHTS;
    for (uint32_t index = 0u; index < point_count; ++index) {
        const float *position_radius = u->point_lights[index * 2u];
        const float delta[3] = {position_radius[0] - p[0], position_radius[1] - p[1], position_radius[2] - p[2]};
        const float distance = sqrtf(btbh_volume_dot3(delta, delta));
        if (distance >= position_radius[3]) {
            continue;
        }
        const float *color_energy = u->point_lights[index * 2u + 1u];
        const float falloff = 1.0f - distance / position_radius[3];
        const float to_light[3] = {
            delta[0] / (distance > 1.0e-4f ? distance : 1.0e-4f),
            delta[1] / (distance > 1.0e-4f ? distance : 1.0e-4f),
            delta[2] / (distance > 1.0e-4f ? distance : 1.0e-4f),
        };
        const float travel[3] = {-to_light[0], -to_light[1], -to_light[2]};
        const float phase = btbh_volume_phase(g, btbh_volume_dot3(travel, view));
        for (int channel = 0; channel < 3; ++channel) {
            points[channel] += color_energy[channel] * color_energy[3] * falloff * falloff * phase;
        }
    }
    for (int channel = 0; channel < 3; ++channel) {
        lamps[channel] *= u->scales[1];
        points[channel] *= u->scales[1];
    }
}

/* The point lights' light added to a medium already this bright (its luminance), eased under the ceiling (the scene's
   ease_point_light). */
static inline void btbh_volume_ease_points(float ceiling, float base_luminance, float added[3]) {
    const float added_luminance = 0.299f * added[0] + 0.587f * added[1] + 0.114f * added[2];
    if (ceiling <= 0.0f || added_luminance <= 0.0001f) {
        return;
    }
    float room = ceiling - base_luminance;
    room = room > ceiling * 0.2f ? room : ceiling * 0.2f;
    const float scale = room * (1.0f - expf(-added_luminance / room)) / added_luminance;
    added[0] *= scale;
    added[1] *= scale;
    added[2] *= scale;
}

/* A froxel's lit radiance per unit extinction (rgb; 0 for an empty one) from its medium, lit at p with `view` to the
   eye. */
static inline void btbh_volume_lit(const BTBHVolumeFroxelUniforms *u, const BTBHVolumeMedium *medium, const float p[3],
    const float view[3], float sun_visibility, float out[3]) {
    out[0] = 0.0f;
    out[1] = 0.0f;
    out[2] = 0.0f;
    if (!(medium->extinction > BTBH_VOLUME_EMPTY) ||
        !(medium->scatter[0] > 0.0f || medium->scatter[1] > 0.0f || medium->scatter[2] > 0.0f)) {
        return;
    }
    const float g = medium->phase_weight > 0.0f ? medium->phase_sum / medium->phase_weight : 0.0f;
    float sun_and_sky[3];
    float lamps[3];
    float points[3];
    btbh_volume_light(u, p, view, g, sun_visibility, sun_and_sky, lamps, points);
    float base[3];
    float added[3];
    for (int channel = 0; channel < 3; ++channel) {
        base[channel] = medium->scatter[channel] * sun_and_sky[channel] +
            medium->scatter_local[channel] * lamps[channel];
        added[channel] = medium->scatter_local[channel] * points[channel];
    }
    const float inverse = 1.0f / medium->extinction;
    const float base_luminance = (0.299f * base[0] + 0.587f * base[1] + 0.114f * base[2]) * inverse;
    float added_per[3] = {added[0] * inverse, added[1] * inverse, added[2] * inverse};
    btbh_volume_ease_points(u->scales[2], base_luminance, added_per);
    for (int channel = 0; channel < 3; ++channel) {
        out[channel] = fminf(base[channel] * inverse + added_per[channel], BTBH_VOLUME_LIGHT_LIMIT);
    }
}

/* (Since 0.20.0, the global-cap variant) the ease's factor on the point lights' light: btbh_volume_ease_points' scale
   (1 where it leaves the light alone). */
static inline float btbh_volume_ease_factor(float ceiling, float base_luminance, const float added[3]) {
    const float added_luminance = 0.299f * added[0] + 0.587f * added[1] + 0.114f * added[2];
    if (ceiling <= 0.0f || added_luminance <= 0.0001f) {
        return 1.0f;
    }
    float room = ceiling - base_luminance;
    room = room > ceiling * 0.2f ? room : ceiling * 0.2f;
    return room * (1.0f - expf(-added_luminance / room)) / added_luminance;
}

/* (Since 0.20.0, the global-cap variant) a froxel's lit radiance per unit extinction (btbh_volume_lit's, into `lit`)
   and the global medium's per unit of its own extinction (`global_lit`): its albedo times every light the froxel takes
   (the global medium takes the lamps and the point lights, those eased as the froxel's are); 0 for an unlit global
   medium, none in the froxel, or an empty froxel. */
static inline void btbh_volume_lit_global(const BTBHVolumeFroxelUniforms *u, const BTBHVolumeMedium *medium,
    const float p[3], const float view[3], float sun_visibility, float lit[3], float global_lit[3]) {
    btbh_volume_lit(u, medium, p, view, sun_visibility, lit);
    global_lit[0] = 0.0f;
    global_lit[1] = 0.0f;
    global_lit[2] = 0.0f;
    if (!(medium->extinction > BTBH_VOLUME_EMPTY) ||
        !(medium->scatter[0] > 0.0f || medium->scatter[1] > 0.0f || medium->scatter[2] > 0.0f) ||
        (u->controls[2] & BTBH_VOLUME_CONTROL_GLOBAL_UNLIT) != 0u || !(medium->global_extinction > 0.0f)) {
        return;
    }
    const float g = medium->phase_weight > 0.0f ? medium->phase_sum / medium->phase_weight : 0.0f;
    float sun_and_sky[3];
    float lamps[3];
    float points[3];
    btbh_volume_light(u, p, view, g, sun_visibility, sun_and_sky, lamps, points);
    float base[3];
    float added[3];
    for (int channel = 0; channel < 3; ++channel) {
        base[channel] = medium->scatter[channel] * sun_and_sky[channel] +
            medium->scatter_local[channel] * lamps[channel];
        added[channel] = medium->scatter_local[channel] * points[channel];
    }
    const float inverse = 1.0f / medium->extinction;
    const float base_luminance = (0.299f * base[0] + 0.587f * base[1] + 0.114f * base[2]) * inverse;
    const float added_per[3] = {added[0] * inverse, added[1] * inverse, added[2] * inverse};
    const float ease = btbh_volume_ease_factor(u->scales[2], base_luminance, added_per);
    for (int channel = 0; channel < 3; ++channel) {
        global_lit[channel] = u->global_albedo_density[channel] *
            (sun_and_sky[channel] + lamps[channel] + points[channel] * ease);
    }
}

/* ---- One froxel, one column (the reference of the two compute passes) ---- */

/* The froxel pass at (i, j, k) for a given sun visibility (the sun map's share, which the GPU reads at a jittered point
   and blends with the last frame's; 1 without a shadow): scatter = (light scattered per unit extinction, extinction),
   emission = (emission per unit length, the local volumes' extinction), as the GPU stores them (halves). Since 0.33.0
   (RFC 0030) as a variant takes it with `read` and `shares` (btbh_volume_medium_at_shared; NULL and false: the pass
   without one). */
static inline void btbh_volume_froxel_churned(const BTBHVolumeFroxelUniforms *u, const BTBHVolumeRecord *records,
    uint32_t i, uint32_t j, uint32_t k, float sun_visibility, BTBHVolumeFieldReader reader, void *context,
    const BTBHVolumeChurnRead *read, bool shares, float scatter[4], float emission[4]) {
    const uint32_t grid[3] = {u->grid[0], u->grid[1], u->grid[2]};
    float p[3];
    memset(scatter, 0, 4u * sizeof(float));
    memset(emission, 0, 4u * sizeof(float));
    if (!btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, grid, u->depth, (float)i + 0.5f,
            (float)j + 0.5f, (float)k + 0.5f, p)) {
        return;
    }
    BTBHVolumeMedium medium;
    btbh_volume_medium_at_shared(u, records, i, j, k, p, reader, context, read, shares, &medium);
    btbh_volume_thin_point(u, i, j, k, &medium, p);
    float view[3] = {u->camera_position[0] - p[0], u->camera_position[1] - p[1], u->camera_position[2] - p[2]};
    const float length = sqrtf(btbh_volume_dot3(view, view));
    if (length > 1.0e-6f) {
        view[0] /= length;
        view[1] /= length;
        view[2] /= length;
    } else {
        view[0] = 0.0f;
        view[1] = 1.0f;
        view[2] = 0.0f;
    }
    float lit[3];
    btbh_volume_lit(u, &medium, p, view, sun_visibility, lit);
    scatter[0] = btbh_volume_round_half(lit[0]);
    scatter[1] = btbh_volume_round_half(lit[1]);
    scatter[2] = btbh_volume_round_half(lit[2]);
    scatter[3] = btbh_volume_round_half(medium.extinction);
    emission[0] = btbh_volume_round_half(medium.emission[0]);
    emission[1] = btbh_volume_round_half(medium.emission[1]);
    emission[2] = btbh_volume_round_half(medium.emission[2]);
    emission[3] = btbh_volume_round_half(medium.local_extinction);
}

static inline void btbh_volume_froxel(const BTBHVolumeFroxelUniforms *u, const BTBHVolumeRecord *records, uint32_t i,
    uint32_t j, uint32_t k, float sun_visibility, BTBHVolumeFieldReader reader, void *context, float scatter[4],
    float emission[4]) {
    btbh_volume_froxel_churned(u, records, i, j, k, sun_visibility, reader, context, NULL, false, scatter, emission);
}

/* (Since 0.20.0) the local volumes' share of the rest's extinction (the fields' and theirs: not the global medium's,
   which would take up the 8 bits) as the global-cap variant stores it in a froxel holding the global medium: in 255ths
   (the visibility texture's g, RGBA8), rounded; 0 without a rest. */
static inline float btbh_volume_local_share(const BTBHVolumeMedium *medium) {
    const float rest = medium->extinction - medium->global_extinction;
    if (!(rest > 0.0f)) {
        return 0.0f;
    }
    return floorf(btbh_volume_saturate(medium->local_extinction / rest) * 255.0f + 0.5f) * (1.0f / 255.0f);
}

/* (Since 0.20.0, BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL) the froxel pass's global-cap variant
   (production_volume_froxel_global_cap.comp) at (i, j, k). A froxel without the global medium is btbh_volume_froxel's,
   and visibility_gb (the visibility texture's g and b) 0. In one holding it the grid has no more channels, so the
   emission folds into the light: scatter = (the whole source per unit extinction, light and emission, at most 65504;
   extinction), emission = (the global medium's colour: its source per unit of its own extinction, at most 65504; its
   extinction, in half float), visibility_gb = (the local volumes' share of the rest's extinction,
   btbh_volume_local_share; 1); the rest's source is the whole less the global medium's. A froxel of the global medium
   alone stores its source in both, so that the rest's is 0 to the bit. (Since the review: the first build stored the
   global medium's share of the extinction in 255ths and its source per unit of the whole extinction; in a thin haze in
   a dense field the rounded share and the source parted, and its light fell with depth past the cap.) Since 0.33.0
   (RFC 0030) as a variant takes it with `read` and `shares` (btbh_volume_medium_at_shared; NULL and false: the pass
   without one). */
static inline void btbh_volume_froxel_global_cap_churned(const BTBHVolumeFroxelUniforms *u,
    const BTBHVolumeRecord *records, uint32_t i, uint32_t j, uint32_t k, float sun_visibility,
    BTBHVolumeFieldReader reader, void *context, const BTBHVolumeChurnRead *read, bool shares, float scatter[4],
    float emission[4], float visibility_gb[2]) {
    const uint32_t grid[3] = {u->grid[0], u->grid[1], u->grid[2]};
    float p[3];
    memset(scatter, 0, 4u * sizeof(float));
    memset(emission, 0, 4u * sizeof(float));
    visibility_gb[0] = 0.0f;
    visibility_gb[1] = 0.0f;
    if (!btbh_volume_froxel_point(u->inverse_view_projection, u->view_projection, grid, u->depth, (float)i + 0.5f,
            (float)j + 0.5f, (float)k + 0.5f, p)) {
        return;
    }
    BTBHVolumeMedium medium;
    btbh_volume_medium_at_shared(u, records, i, j, k, p, reader, context, read, shares, &medium);
    btbh_volume_thin_point(u, i, j, k, &medium, p);
    float view[3] = {u->camera_position[0] - p[0], u->camera_position[1] - p[1], u->camera_position[2] - p[2]};
    const float length = sqrtf(btbh_volume_dot3(view, view));
    if (length > 1.0e-6f) {
        view[0] /= length;
        view[1] /= length;
        view[2] /= length;
    } else {
        view[0] = 0.0f;
        view[1] = 1.0f;
        view[2] = 0.0f;
    }
    float lit[3];
    float global_lit[3];
    btbh_volume_lit_global(u, &medium, p, view, sun_visibility, lit, global_lit);
    float stored_scatter[3] = {lit[0], lit[1], lit[2]};
    float stored_emission[4] = {medium.emission[0], medium.emission[1], medium.emission[2], medium.local_extinction};
    if (medium.global_extinction > 0.0f) {
        const float inverse = 1.0f / medium.extinction;
        for (int channel = 0; channel < 3; ++channel) {
            stored_scatter[channel] =
                fminf(lit[channel] + medium.emission[channel] * inverse, BTBH_VOLUME_LIGHT_LIMIT);
        }
        for (int channel = 0; channel < 3; ++channel) {
            stored_emission[channel] = medium.global_extinction >= medium.extinction
                ? stored_scatter[channel]
                : fminf(global_lit[channel] + u->global_emission_g[channel], BTBH_VOLUME_LIGHT_LIMIT);
        }
        stored_emission[3] = medium.global_extinction;
        visibility_gb[0] = btbh_volume_local_share(&medium);
        visibility_gb[1] = 1.0f;
    }
    for (int channel = 0; channel < 3; ++channel) {
        scatter[channel] = btbh_volume_round_half(stored_scatter[channel]);
    }
    for (int channel = 0; channel < 4; ++channel) {
        emission[channel] = btbh_volume_round_half(stored_emission[channel]);
    }
    scatter[3] = btbh_volume_round_half(medium.extinction);
}

static inline void btbh_volume_froxel_global_cap(const BTBHVolumeFroxelUniforms *u, const BTBHVolumeRecord *records,
    uint32_t i, uint32_t j, uint32_t k, float sun_visibility, BTBHVolumeFieldReader reader, void *context,
    float scatter[4], float emission[4], float visibility_gb[2]) {
    btbh_volume_froxel_global_cap_churned(u, records, i, j, k, sun_visibility, reader, context, NULL, false, scatter,
        emission, visibility_gb);
}

/* The integrate pass down column (i, j): scatter and emission as the froxel pass wrote them (4 floats a froxel, slice
   k at [k * stride]), integrated (S rgb, T) and local (the local volumes' T) per slice, each at the slice's far end. */
static inline void btbh_volume_integrate_column(const BTBHVolumeIntegrateUniforms *u, uint32_t i, uint32_t j,
    const float *scatter, const float *emission, size_t stride, float *integrated, float *local) {
    const uint32_t depth_count = u->grid[2];
    BTBHVolumeRay ray;
    const float u_coordinate = ((float)i + 0.5f) / (float)u->grid[0];
    const float v_coordinate = ((float)j + 0.5f) / (float)u->grid[1];
    const bool ok = btbh_volume_ray(u->inverse_view_projection, u->view_projection, 2.0f * u_coordinate - 1.0f,
        1.0f - 2.0f * v_coordinate, &ray);
    const float length_per_depth = ok ? btbh_volume_ray_length_per_depth(&ray) : 0.0f;
    float scattered[3] = {0.0f, 0.0f, 0.0f};
    float transmittance = 1.0f;
    float local_transmittance = 1.0f;
    for (uint32_t k = 0u; k < depth_count; ++k) {
        const float *h = scatter + (size_t)k * stride;
        const float *e = emission + (size_t)k * stride;
        const float z0 = btbh_volume_depth_at(u->depth, (float)k / (float)depth_count);
        const float z1 = btbh_volume_depth_at(u->depth, (float)(k + 1u) / (float)depth_count);
        const float step = (z1 - z0) * length_per_depth;
        const float sigma = h[3];
        float slice_transmittance = 1.0f;
        float slice[3];
        for (int channel = 0; channel < 3; ++channel) {
            const float source = sigma * h[channel] + e[channel];
            slice[channel] = source * step;
        }
        if (sigma > BTBH_VOLUME_EMPTY) {
            slice_transmittance = expf(-sigma * step);
            const float share = (1.0f - slice_transmittance) / sigma;
            for (int channel = 0; channel < 3; ++channel) {
                slice[channel] = (sigma * h[channel] + e[channel]) * share;
            }
        }
        for (int channel = 0; channel < 3; ++channel) {
            scattered[channel] += transmittance * slice[channel];
        }
        transmittance *= slice_transmittance;
        local_transmittance *= expf(-e[3] * step);
        float *out = integrated + (size_t)k * stride;
        out[0] = scattered[0];
        out[1] = scattered[1];
        out[2] = scattered[2];
        out[3] = transmittance;
        if (local != NULL) {
            local[(size_t)k * stride] = local_transmittance;
        }
    }
}

/* The apply pass's lookup: where a pixel's view depth z lies in the integrated grid, as a continuous slice boundary q
   (0 at near: nothing yet; texel k holds boundary k + 1); and the w texture coordinate the shader fetches at, with the
   share of that fetch (below boundary 1 the value fades to nothing ahead of it). */
static inline void btbh_volume_lookup(const float depth[4], uint32_t depth_count, float z, float *w, float *share) {
    float q = btbh_volume_slice_of(depth, z) * (float)depth_count;
    q = btbh_volume_clamp(q, 0.0f, (float)depth_count);
    const float boundary = q > 1.0f ? q : 1.0f;
    *w = (boundary - 0.5f) / (float)depth_count;
    *share = q < 1.0f ? q : 1.0f;
}

/* (Since 0.51.0) the lookup with the apply block's controls[1] at 1 or 2: the slice holding view depth z, whose texel of
   the froxel pass's visibility (nearest along z) holds the profile (stored: its g, b, a), then the lookup at the share
   of that slice's media in front of z. */
static inline uint32_t btbh_volume_thin_slice(const float depth[4], uint32_t depth_count, float z) {
    const float q = btbh_volume_clamp(btbh_volume_slice_of(depth, z) * (float)depth_count, 0.0f, (float)depth_count);
    const uint32_t slice = (uint32_t)q;
    return slice < depth_count ? slice : depth_count - 1u;
}

static inline void btbh_volume_lookup_thin(const float depth[4], uint32_t depth_count, float z, float control,
    const float stored[3], float *w, float *share) {
    const float knots[3] = {
        control > 1.5f ? 0.5f * stored[2] : stored[0], control > 1.5f ? stored[2] : stored[1],
        control > 1.5f ? 0.5f + 0.5f * stored[2] : stored[2],
    };
    float q = btbh_volume_clamp(btbh_volume_slice_of(depth, z) * (float)depth_count, 0.0f, (float)depth_count);
    const float slice = (float)btbh_volume_thin_slice(depth, depth_count, z);
    q = slice + btbh_volume_thin_share(q - slice, knots);
    const float boundary = q > 1.0f ? q : 1.0f;
    *w = (boundary - 0.5f) / (float)depth_count;
    *share = q < 1.0f ? q : 1.0f;
}

/* The pixels a view's full-screen pass owns (production_volume.hlsli's volume_owner_keeps): first and second are the
   first and the second view's halves as planes a u + b v + c (their clips in output pixels at the pixel's uv), w of
   first the drawing view's index, w of second 1 with two views. With two views the pixel is the one whose plane gives
   the larger signed distance, the first view's on a tie, whatever the pair (both draws evaluate the same two sums, so
   exactly one keeps each pixel; the hardware clip, widened by a quarter pixel, only bounds the triangle). One view keeps
   its own half (zero planes: every pixel). */
static inline bool btbh_volume_owner_keeps(const float first[4], const float second[4], float u, float v) {
    const float a = first[0] * u + first[1] * v + first[2];
    if (second[3] < 0.5f) {
        return a >= 0.0f;
    }
    const float b = second[0] * u + second[1] * v + second[2];
    return first[3] < 0.5f ? a >= b : b > a;
}

/* The colour an IN_VOLUMES fragment writes (production_volume_in.hlsli's volume_in_colour), seen through the media (S,
   T) in front of it, by its blend: straight alpha colour * T + S, premultiplied colour * T + alpha * S, additive
   colour * T, multiplied lerp(1, colour, T). */
static inline void btbh_volume_in_colour(uint32_t blend, const float colour[3], float alpha, const float media[4],
    float out[3]) {
    for (int channel = 0; channel < 3; ++channel) {
        if (blend == BTBH_VOLUME_IN_BLEND_ALPHA) {
            out[channel] = colour[channel] * media[3] + media[channel];
        } else if (blend == BTBH_VOLUME_IN_BLEND_PREMULTIPLIED) {
            out[channel] = colour[channel] * media[3] + alpha * media[channel];
        } else if (blend == BTBH_VOLUME_IN_BLEND_ADDITIVE) {
            out[channel] = colour[channel] * media[3];
        } else {
            out[channel] = 1.0f - media[3] * (1.0f - colour[channel]);
        }
    }
}

/* The opacity cap: (S, T) scaled so that 1 - T is at most cap. */
static inline void btbh_volume_cap(float cap, float result[4]) {
    const float opacity = 1.0f - result[3];
    if (opacity > cap && opacity > 1.0e-6f) {
        const float scale = cap / opacity;
        result[0] *= scale;
        result[1] *= scale;
        result[2] *= scale;
        result[3] = 1.0f - cap;
    }
}

/* ---- The analytic tier (production_volume_analytic.frag) ---- */

/* The integral of a field's profile along the segment from y0, rising dy per unit length, over `length` units. */
static inline float btbh_volume_profile_integral(const BTBHVolumeFieldUniforms *field, float y0, float dy,
    float length) {
    if (fabsf(dy) < 1.0e-5f) {
        return btbh_volume_profile(field, y0) * length;
    }
    float ya = y0;
    float yb = y0 + dy * length;
    if (ya > yb) {
        const float swap = ya;
        ya = yb;
        yb = swap;
    }
    const float bottom = field->profile[0];
    const float top = field->profile[1];
    const float softness = field->profile[2];
    const float exponent = field->profile[3];
    float sum = 0.0f;
    /* The slab: (y - bottom) / span to the exponent, integrated in y. */
    const float a = ya > bottom ? ya : bottom;
    const float b = yb < top ? yb : top;
    if (b > a) {
        const float span = top - bottom;
        const float ha = (a - bottom) / span;
        const float hb = (b - bottom) / span;
        sum += span * (powf(hb, exponent + 1.0f) - powf(ha, exponent + 1.0f)) / (exponent + 1.0f);
    }
    /* The soft top: 1 - smoothstep, whose integral over u is u - u^3 + u^4 / 2. */
    if (softness > 0.0f) {
        const float c = ya > top ? ya : top;
        const float d = yb < top + softness ? yb : top + softness;
        if (d > c) {
            const float uc = (c - top) / softness;
            const float ud = (d - top) / softness;
            const float fc = uc - uc * uc * uc + 0.5f * uc * uc * uc * uc;
            const float fd = ud - ud * ud * ud + 0.5f * ud * ud * ud * ud;
            sum += softness * (fd - fc);
        }
    }
    return sum / fabsf(dy);
}

/* (Since 0.19.1) the ramp's two shares of a segment whose exponent changes by x along it: shares[0] =
   (1 - e^-x) / x and shares[1] = (1 - e^-x (1 + x)) / x^2, from e = e^-x as the caller computed it. Their closed forms
   cancel as x nears 0 (the second loses ulp(e) / x^2: 17 % at x = 1e-3 with a correctly rounded exp, and less than
   nothing with an exp a few ulp off, as Vulkan allows), so below |x| 0.5 they take their series to x^7 (within 2e-7
   there) and leave e alone; above it an e off by 6 ulp moves them by under 1e-5. */
#define BTBH_VOLUME_RAMP_SERIES_LIMIT 0.5f
static inline void btbh_volume_ramp_shares(float x, float e, float shares[2]) {
    if (fabsf(x) < BTBH_VOLUME_RAMP_SERIES_LIMIT) {
        shares[0] = 1.0f + x * (-1.0f / 2.0f + x * (1.0f / 6.0f + x * (-1.0f / 24.0f + x * (1.0f / 120.0f +
            x * (-1.0f / 720.0f + x * (1.0f / 5040.0f + x * (-1.0f / 40320.0f)))))));
        shares[1] = 1.0f / 2.0f + x * (-1.0f / 3.0f + x * (1.0f / 8.0f + x * (-1.0f / 30.0f + x * (1.0f / 144.0f +
            x * (-1.0f / 840.0f + x * (1.0f / 5760.0f + x * (-1.0f / 45360.0f)))))));
    } else {
        shares[0] = (1.0f - e) / x;
        shares[1] = (1.0f - e * (1.0f + x)) / (x * x);
    }
}

/* (Since 0.19.1) the height fog's part over a ramp: its optical depth from y0 over `span` units along the ray (rising
   dy a unit), each point times its share of the ramp, (u + c) / width at u units in; the exponent capped at y0 as
   btbh_volume_height_integral caps it. The integral of (u + c) e^(-k u) over the span is c span shares[0] +
   span^2 shares[1] at x = k span (btbh_volume_ramp_shares). */
static inline float btbh_volume_height_ramp_integral(const float height[4], float y0, float dy, float span, float c,
    float width) {
    if (!(height[0] > 0.0f) || !(span > 0.0f)) {
        return 0.0f;
    }
    float e0 = -height[2] * (y0 - height[1]);
    e0 = e0 < BTBH_VOLUME_HEIGHT_EXPONENT_LIMIT ? e0 : BTBH_VOLUME_HEIGHT_EXPONENT_LIMIT;
    const float x = height[2] * dy * span;
    float shares[2];
    btbh_volume_ramp_shares(x, expf(-x), shares);
    const float integral = c * span * shares[0] + span * span * shares[1];
    return height[0] * expf(e0) * integral / width;
}

/* (Since 0.19.1) the global medium's optical depth over the segment from view depth near (at y0, rising dy a unit of
   length, per_depth units of length a unit of view depth) over `length` units, shaped by the start and the ramp (view
   depths): nothing before the start, a linear rise over the ramp, everything after. */
static inline float btbh_volume_haze_optical(float density, const float height[4], float y0, float dy, float per_depth,
    float near_distance, float length, float start, float ramp) {
    const float ta = (start - near_distance) * per_depth;
    const float width = ramp * per_depth;
    const float a = btbh_volume_clamp(ta, 0.0f, length);
    const float b = btbh_volume_clamp(ta + width, 0.0f, length);
    float optical = density * (length - b) + btbh_volume_height_integral(height, y0 + dy * b, dy, length - b);
    if (b > a && width > 0.0f) {
        optical += density * ((b - ta) * (b - ta) - (a - ta) * (a - ta)) / (2.0f * width);
        optical += btbh_volume_height_ramp_integral(height, y0 + dy * a, dy, b - a, a - ta, width);
    }
    return optical;
}

/* (Since 0.20.0, BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL) the integrate pass's global-cap variant
   (production_volume_integrate_global_cap.comp) down column (i, j), the cap in u->depth[3]: scatter and emission as
   the variant's froxel pass wrote them, visibility its visibility texture (4 floats a froxel too; b 1 where the froxel
   holds the global medium, g then the local volumes' share of the rest's extinction: btbh_volume_froxel_global_cap).
   Each
   slice splits into the global medium (in such a froxel, emission's extinction and its colour times it) and the
   rest. Front to back it keeps the
   global medium's own transmittance T_g and light S_g (seen through T_g and the rest's T_r), and the rest's T_r and
   light S_r, seen through T_r and through T_g held at 1 - cap once it gets there: within a slice the rest's light is
   dimmed by the whole extinction while T_g is above 1 - cap and by its own alone after (in the slice where T_g gets
   there, from the point where it does, each part in closed form). It also keeps the global medium's opacity seen
   through the rest, A (the integral of T_r T_g sigma_g: the light it sends of a colour of 1), and A_cap, A's part while
   T_g is above 1 - cap (since the review: before it, the global medium's light was scaled by cap / (1 - T_g), so the
   haze a field hid still dimmed the haze in front of the field). Each slice's far end takes
   (S_r + S_g * A_cap / A, T_r * max(T_g, 1 - cap)) once T_g is below 1 - cap, (S_r + S_g, T_r T_g) before: the global
   medium alone is btbh_volume_cap of the column without the cap (A_cap / A is then cap / (1 - T_g), as wherever T_r
   doesn't change over the global medium), the rest alone the column without it (to the bit: its froxels are stored as
   without the variant), and with a colour of 1 the global medium's light is A_cap, which never falls with depth. local
   is the local volumes' transmittance, as btbh_volume_integrate_column's. */
static inline void btbh_volume_integrate_column_global_cap(const BTBHVolumeIntegrateUniforms *u, uint32_t i,
    uint32_t j, const float *scatter, const float *emission, const float *visibility, size_t stride, float *integrated,
    float *local) {
    const uint32_t depth_count = u->grid[2];
    BTBHVolumeRay ray;
    const float u_coordinate = ((float)i + 0.5f) / (float)u->grid[0];
    const float v_coordinate = ((float)j + 0.5f) / (float)u->grid[1];
    const bool ok = btbh_volume_ray(u->inverse_view_projection, u->view_projection, 2.0f * u_coordinate - 1.0f,
        1.0f - 2.0f * v_coordinate, &ray);
    const float length_per_depth = ok ? btbh_volume_ray_length_per_depth(&ray) : 0.0f;
    const float cap = u->depth[3];
    const float floor_g = 1.0f - cap;
    float scattered_r[3] = {0.0f, 0.0f, 0.0f};
    float scattered_g[3] = {0.0f, 0.0f, 0.0f};
    float transmittance_r = 1.0f;
    float transmittance_g = 1.0f;
    float seen_haze = 0.0f;
    float seen_haze_capped = 0.0f;
    float local_transmittance = 1.0f;
    for (uint32_t k = 0u; k < depth_count; ++k) {
        const float *h = scatter + (size_t)k * stride;
        const float *e = emission + (size_t)k * stride;
        const float local_share = visibility[(size_t)k * stride + 1u];
        const bool folded = visibility[(size_t)k * stride + 2u] > 0.5f;
        const float z0 = btbh_volume_depth_at(u->depth, (float)k / (float)depth_count);
        const float z1 = btbh_volume_depth_at(u->depth, (float)(k + 1u) / (float)depth_count);
        const float step = (z1 - z0) * length_per_depth;
        const float sigma = h[3];
        const float sigma_g = folded ? (e[3] < sigma ? e[3] : sigma) : 0.0f;
        const float sigma_r = sigma - sigma_g;
        const float sigma_local = folded ? local_share * sigma_r : e[3];
        float source_r[3];
        float source_g[3];
        for (int channel = 0; channel < 3; ++channel) {
            const float source = folded ? sigma * h[channel] : sigma * h[channel] + e[channel];
            source_g[channel] = folded ? sigma_g * e[channel] : 0.0f;
            source_r[channel] = fmaxf(source - source_g[channel], 0.0f);
        }
        /* (Each part empty below BTBH_VOLUME_EMPTY, as the column without the cap takes the whole.) */
        const float slice_t_r = sigma_r > BTBH_VOLUME_EMPTY ? expf(-sigma_r * step) : 1.0f;
        const float slice_t_g = sigma_g > BTBH_VOLUME_EMPTY ? expf(-sigma_g * step) : 1.0f;
        /* The rest's light: dimmed within the slice by everything while the global medium is short of its cap, by the
           rest alone once it is there (where the slice starts, or from where in the slice it gets there). */
        const bool at_cap = transmittance_g <= floor_g;
        const float sigma_for_r = at_cap ? sigma_r : sigma;
        float slice_r[3];
        for (int channel = 0; channel < 3; ++channel) {
            slice_r[channel] = source_r[channel] * step;
        }
        if (sigma_for_r > BTBH_VOLUME_EMPTY) {
            const float share_r = (1.0f - expf(-sigma_for_r * step)) / sigma_for_r;
            for (int channel = 0; channel < 3; ++channel) {
                slice_r[channel] = source_r[channel] * share_r;
            }
        }
        /* The whole extinction's share of the slice (the global medium's light and opacity take it) and its part short
           of the cap. */
        const float slice_share = sigma > BTBH_VOLUME_EMPTY ? (1.0f - expf(-sigma * step)) / sigma : step;
        float slice_share_capped = at_cap ? 0.0f : slice_share;
        if (!at_cap && transmittance_g * slice_t_g < floor_g) {
            /* It gets there t_cap into the slice: up to there everything dims the rest's light, then the rest alone,
               seen through 1 - cap (relative to T_g where the slice starts). */
            const float t_cap = logf(transmittance_g / floor_g) / sigma_g;
            float shares[2];
            const float x_front = sigma * t_cap;
            btbh_volume_ramp_shares(x_front, expf(-x_front), shares);
            const float front = t_cap * shares[0];
            const float x_back = sigma_r * (step - t_cap);
            btbh_volume_ramp_shares(x_back, expf(-x_back), shares);
            const float back = expf(-sigma_r * t_cap) * (step - t_cap) * shares[0];
            for (int channel = 0; channel < 3; ++channel) {
                slice_r[channel] = source_r[channel] * (front + (floor_g / transmittance_g) * back);
            }
            slice_share_capped = front;
        }
        const float seen_r = transmittance_r * (transmittance_g > floor_g ? transmittance_g : floor_g);
        const float seen_g = transmittance_r * transmittance_g;
        for (int channel = 0; channel < 3; ++channel) {
            scattered_r[channel] += seen_r * slice_r[channel];
            scattered_g[channel] += seen_g * (source_g[channel] * slice_share);
        }
        seen_haze += seen_g * sigma_g * slice_share;
        seen_haze_capped += seen_g * sigma_g * slice_share_capped;
        transmittance_r *= slice_t_r;
        transmittance_g *= slice_t_g;
        local_transmittance *= expf(-sigma_local * step);
        const float opacity_g = 1.0f - transmittance_g;
        float scale = 1.0f;
        float capped_g = transmittance_g;
        if (opacity_g > cap && opacity_g > 1.0e-6f) {
            scale = fminf(seen_haze_capped / fmaxf(seen_haze, 1.0e-30f), 1.0f);
            capped_g = floor_g;
        }
        float *out = integrated + (size_t)k * stride;
        out[0] = scattered_r[0] + scattered_g[0] * scale;
        out[1] = scattered_r[1] + scattered_g[1] * scale;
        out[2] = scattered_r[2] + scattered_g[2] * scale;
        out[3] = transmittance_r * capped_g;
        if (local != NULL) {
            local[(size_t)k * stride] = local_transmittance;
        }
    }
}

/* (Since 0.20.0, BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL) the analytic tier's pixel where the global medium
   (optical depth optical[0], flat colour colour[0]) passes its own cap and the fields (optical[1], optical[2]) take
   none. The tier takes the media as evenly mixed along the ray, as it takes their colours, so over the ray's share v
   (0..1) the global medium's own transmittance is e^(-v tau_g), held at 1 - cap from v* = -ln(1 - cap) / tau_g on, and
   the fields' light is their colour times tau_r times the integral of max(e^(-v tau_g), 1 - cap) e^(-v tau_r) dv over
   0..1, v* x0(v* tau) + (1 - cap) e^(-v* tau_r) (1 - v*) x0((1 - v*) tau_r) with x0(x) = (1 - e^-x) / x (the ramp's
   first share, its series near 0); the global medium's light is what it sends short of the cap, its colour times its
   opacity seen through the fields up to v*, tau_g v* x0(v* tau) (since the review: it was its light without the cap
   times cap / (1 - e^-tau_g), which the haze beyond v* dimmed; the two are the same without fields);
   T = e^(-tau_r) (1 - cap). The light is held at 65504 a unit of opacity, as the tier's. */
static inline void btbh_volume_analytic_global_capped(const float optical[3], const float colour[3][3], float cap,
    float out[4]) {
    const float tau_g = optical[0];
    const float tau_r = optical[1] + optical[2];
    const float total = tau_g + tau_r;
    const float reach = -logf(1.0f - cap) / tau_g;
    float shares[2];
    const float x_front = reach * total;
    btbh_volume_ramp_shares(x_front, expf(-x_front), shares);
    const float front = reach * shares[0];
    const float x_back = (1.0f - reach) * tau_r;
    btbh_volume_ramp_shares(x_back, expf(-x_back), shares);
    const float through = front + (1.0f - cap) * expf(-reach * tau_r) * (1.0f - reach) * shares[0];
    const float transmittance = expf(-tau_r) * (1.0f - cap);
    for (int channel = 0; channel < 3; ++channel) {
        const float light_g = (optical[0] * colour[0][channel]) * front;
        const float light_r = (optical[1] * colour[1][channel] + optical[2] * colour[2][channel]) * through;
        out[channel] = fminf(light_g + light_r, BTBH_VOLUME_LIGHT_LIMIT * (1.0f - transmittance));
    }
    out[3] = transmittance;
}

/* One pixel at the analytic tier: (S rgb, T) for the segment of the eye's ray from view depth near to `z` (the surface,
   or far for the background); `point` any world point on the ray beyond the camera (the surface's). Since 0.20.0 the
   global medium takes its own cap (u->scales[1], btbh_volume_global_cap; 0: none) where it passes it
   (btbh_volume_analytic_global_capped); short of it the pixel is the one without the cap, to the bit. Since 0.29.0
   (production_volume_analytic_anchor.frag) with `anchor` an ANCHOR_LIFT field is read where the ray meets the
   anchor's surface (btbh_volume_anchor_field_point, its heightfield through `height`); NULL: on its plane. Since
   0.32.0 (RFC 0029, the churn variant, production_volume_analytic_anchor_churn.frag) with `read` (NULL: the passes
   without it) an ALONG_VIEW field with BTBH_VOLUME_FIELD_CHURN has its one noise read turned, and one with ANCHOR_SLAB
   is the slab over the plane through its read point tilted by the anchor's slopes there: the ray starts
   y0 - (L0 + grad L . (x0 - x_read)) over it and rises d.y - grad L . d.xz a unit of its length, BY_HEIGHT times that
   rise's magnitude. */
static inline void btbh_volume_analytic_core(const BTBHVolumeAnalyticUniforms *u,
    const BTBHVolumeAnchorUniforms *anchor, BTBHVolumeHeightReader height, void *height_context,
    const BTBHVolumeChurnRead *read, const float point[3], float z, BTBHVolumeFieldReader reader, void *context,
    float out[4]) {
    out[0] = 0.0f;
    out[1] = 0.0f;
    out[2] = 0.0f;
    out[3] = 1.0f;
    const float camera[3] = {u->camera_position[0], u->camera_position[1], u->camera_position[2]};
    float direction[3] = {point[0] - camera[0], point[1] - camera[1], point[2] - camera[2]};
    const float point_distance = sqrtf(btbh_volume_dot3(direction, direction));
    if (!(point_distance > 1.0e-6f) || !(z > 0.0f)) {
        return;
    }
    direction[0] /= point_distance;
    direction[1] /= point_distance;
    direction[2] /= point_distance;
    /* The view depth grows with the distance along the ray in proportion. */
    const float per_depth = point_distance / z;
    const float near_distance = u->depth[0];
    const float far_distance = u->depth[1];
    const float end = z < far_distance ? z : far_distance;
    if (!(end > near_distance)) {
        return;
    }
    const float start_distance = near_distance * per_depth;
    const float length = (end - near_distance) * per_depth;
    const float start[3] = {
        camera[0] + direction[0] * start_distance, camera[1] + direction[1] * start_distance,
        camera[2] + direction[2] * start_distance,
    };
    const uint32_t octaves = u->controls[0];
    float optical[3] = {0.0f, 0.0f, 0.0f};
    float colour[3][3];
    memset(colour, 0, sizeof(colour));
    float sun_travel[3] = {u->sun_direction_energy[0], u->sun_direction_energy[1], u->sun_direction_energy[2]};
    const float sun_length = sqrtf(btbh_volume_dot3(sun_travel, sun_travel));
    const float to_eye[3] = {-direction[0], -direction[1], -direction[2]};
    if (sun_length > 1.0e-8f) {
        sun_travel[0] /= sun_length;
        sun_travel[1] /= sun_length;
        sun_travel[2] /= sun_length;
    }
    const float sun_cos = btbh_volume_dot3(sun_travel, to_eye);
    /* 0: the global medium, 1 and 2: the fields. */
    if (u->depth[2] > 0.0f || u->depth[3] > 0.0f) {
        /* (Since 0.19.1: the start and the ramp, depth[2] and depth[3].) */
        optical[0] = btbh_volume_haze_optical(u->global_albedo_density[3], u->height, start[1], direction[1],
            per_depth, near_distance, length, u->depth[2], u->depth[3]);
    } else {
        optical[0] = u->global_albedo_density[3] * length +
            btbh_volume_height_integral(u->height, start[1], direction[1], length);
    }
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_VOLUME_FIELD_COUNT; ++index) {
        const BTBHVolumeFieldUniforms *field = &u->fields[index];
        if (!(field->albedo_density[3] > 0.0f) ||
            (field->info[1] & BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW) == 0u) {
            continue;
        }
        float xz[2];
        btbh_volume_anchor_field_point(field, anchor, height, height_context, camera, point, xz);
        float uv[2];
        if (!btbh_volume_field_uv(field, xz, uv)) {
            continue;
        }
        const float value = btbh_volume_field_value(field, index, uv, reader, context);
        const float anchor_point[3] = {xz[0], field->misc[1], xz[1]};
        const BTBHVolumeChurnUniforms *field_churn =
            read != NULL && (field->info[1] & BTBH_VOLUME_FIELD_CHURN) != 0u ? read->churn : NULL;
        const float noise = btbh_volume_noise_factor_turned(field->noise[3], field->misc[0], field->noise,
            anchor_point, octaves, field_churn);
        float y0 = start[1];
        float rise = direction[1];
        if (read != NULL && read->churn != NULL && read->anchor != NULL && read->texel != NULL &&
            (field->info[1] & BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB) != 0u) {
            float slab[3];
            btbh_volume_slab_lift(read->anchor, read->churn, read->texel, read->context, xz[0], xz[1], slab);
            y0 = start[1] - (slab[0] + slab[1] * (start[0] - xz[0]) + slab[2] * (start[2] - xz[1]));
            rise = direction[1] - (slab[1] * direction[0] + slab[2] * direction[2]);
        }
        optical[index + 1u] = field->albedo_density[3] * value * noise *
            btbh_volume_profile_integral(field, y0, rise, length);
        if ((field->info[1] & BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT) != 0u) {
            optical[index + 1u] *= fabsf(rise);
        }
    }
    /* Each medium's flat colour: emission, plus albedo times the sky and the unshadowed sun when lit. */
    for (uint32_t medium = 0u; medium < 3u; ++medium) {
        const float *albedo = medium == 0u ? u->global_albedo_density : u->fields[medium - 1u].albedo_density;
        const float *emission_g = medium == 0u ? u->global_emission_g : u->fields[medium - 1u].emission_g;
        const bool lit = medium == 0u
            ? u->height[3] < 0.5f
            : (u->fields[medium - 1u].info[1] & BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT) == 0u;
        for (int channel = 0; channel < 3; ++channel) {
            colour[medium][channel] = emission_g[channel];
            if (lit) {
                float light = u->sky[channel] * u->scales[0];
                if (sun_length > 1.0e-8f && u->sun_direction_energy[3] > 0.0f) {
                    light += u->sun_color[channel] * u->sun_direction_energy[3] *
                        btbh_volume_phase(emission_g[3], sun_cos) * BTBH_VOLUME_INVERSE_PI;
                }
                colour[medium][channel] += albedo[channel] * light;
            }
        }
    }
    const float total = optical[0] + optical[1] + optical[2];
    if (!(total > 0.0f)) {
        return;
    }
    /* (Since 0.20.0: the global medium's own cap, scales[1].) */
    const float global_cap = u->scales[1];
    if (global_cap > 0.0f && 1.0f - expf(-optical[0]) > global_cap) {
        btbh_volume_analytic_global_capped(optical, (const float(*)[3])colour, global_cap, out);
        return;
    }
    const float transmittance = expf(-total);
    const float opacity = 1.0f - transmittance;
    for (int channel = 0; channel < 3; ++channel) {
        out[channel] = fminf(opacity * (optical[0] * colour[0][channel] + optical[1] * colour[1][channel] +
            optical[2] * colour[2][channel]) / total, BTBH_VOLUME_LIGHT_LIMIT * opacity);
    }
    out[3] = transmittance;
    btbh_volume_cap(u->camera_position[3], out);
}

static inline void btbh_volume_analytic_anchored(const BTBHVolumeAnalyticUniforms *u,
    const BTBHVolumeAnchorUniforms *anchor, BTBHVolumeHeightReader height, void *height_context, const float point[3],
    float z, BTBHVolumeFieldReader reader, void *context, float out[4]) {
    btbh_volume_analytic_core(u, anchor, height, height_context, NULL, point, z, reader, context, out);
}

/* (Since 0.32.0, RFC 0029) one pixel as the analytic pass's churn variant draws it
   (production_volume_analytic_anchor_churn.frag): `read` its churn block and, with an anchor, the anchor's block and
   heightfield (an ANCHOR_LIFT field read on the surface, an ANCHOR_SLAB field tilted over it). */
static inline void btbh_volume_analytic_churned(const BTBHVolumeAnalyticUniforms *u, const BTBHVolumeChurnRead *read,
    const float point[3], float z, BTBHVolumeFieldReader reader, void *context, float out[4]) {
    const bool anchored = read != NULL && read->anchor != NULL && read->texel != NULL;
    BTBHVolumeTexelHeight texel_height = {anchored ? read->texel : NULL, anchored ? read->context : NULL};
    btbh_volume_analytic_core(u, anchored ? read->anchor : NULL, anchored ? btbh_volume_texel_height : NULL,
        &texel_height, read, point, z, reader, context, out);
}

/* One pixel at the analytic tier without an anchor (production_volume_analytic.frag): every ALONG_VIEW field on its
   plane. */
static inline void btbh_volume_analytic(const BTBHVolumeAnalyticUniforms *u, const float point[3], float z,
    BTBHVolumeFieldReader reader, void *context, float out[4]) {
    btbh_volume_analytic_anchored(u, NULL, NULL, NULL, point, z, reader, context, out);
}

/* ---- Packing (the renderer's, from the host's setting) ---- */

/* A field's block, from the host's field (the texture flags are the renderer's to set: has_texture, has_previous); its
   albedo times its light scale (since 0.19.1). */
static inline void btbh_volume_pack_field(const BTBHGPUSceneVolumeField *field, BTBHVolumeFieldUniforms *out) {
    memset(out, 0, sizeof(*out));
    memcpy(out->rect, field->world_rect, sizeof(out->rect));
    out->profile[0] = field->bottom;
    out->profile[1] = field->top;
    out->profile[2] = field->top_softness;
    out->profile[3] = field->profile_exponent;
    /* (Since 0.19.1 the light scale is folded in: the albedo only scales the light the field scatters.) */
    const float light_scale = field->light_scale_256 != 0u ? (float)field->light_scale_256 / 256.0f : 1.0f;
    out->albedo_density[0] = field->albedo[0] * light_scale;
    out->albedo_density[1] = field->albedo[1] * light_scale;
    out->albedo_density[2] = field->albedo[2] * light_scale;
    out->albedo_density[3] = field->density;
    memcpy(out->emission_g, field->emission, sizeof(field->emission));
    out->emission_g[3] = field->phase_g;
    memcpy(out->noise, field->noise_offset, sizeof(field->noise_offset));
    out->noise[3] = field->noise_strength;
    out->misc[0] = field->noise_frequency > 0.0f ? field->noise_frequency : 1.0f;
    out->misc[1] = field->anchor_height;
    out->misc[2] = field->write_blend;
    out->info[0] = field->channel;
    out->info[1] = field->flags;
    out->info[2] = field->texture != NULL ? 1u : 0u;
    out->info[3] = field->texture != NULL && field->previous_texture != NULL ? 1u : 0u;
}

/* (Since 0.33.0, RFC 0030, BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS) a field's block in a frame at QUALITY_ANALYTIC: a
   slab the bit draws (a field without a texture and without ALONG_VIEW) packs as an ALONG_VIEW field read at its
   middle, (bottom + top) / 2, and, with ANCHOR_SLAB and the window's volume anchor set (`anchor_set`), as ANCHOR_LIFT
   too, so that the churn variant searches the anchor's surface lifted by that middle and tilts the slab there. The
   block is then the one of the same field with ALONG_VIEW (and ANCHOR_LIFT) and anchor_height at its middle. Every
   other field, and every field without the bit, keeps its block. */
static inline void btbh_volume_pack_analytic_slab(const BTBHGPUSceneVolumes *volumes, uint32_t index, bool anchor_set,
    BTBHVolumeFieldUniforms *out) {
    const BTBHGPUSceneVolumeField *field = &volumes->fields[index];
    if ((volumes->flags & BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS) == 0u || field->texture != NULL ||
        (field->flags & BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW) != 0u) {
        return;
    }
    out->info[1] |= BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW;
    out->misc[1] = (field->bottom + field->top) * 0.5f;
    if (anchor_set && (field->flags & BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB) != 0u) {
        out->info[1] |= BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
    }
}

/* A volume's record, without its froxel box (btbh_volume_box). */
static inline void btbh_volume_pack_record(const BTBHGPUSceneVolume *volume, BTBHVolumeRecord *out) {
    memset(out, 0, sizeof(*out));
    memcpy(out->center_density, volume->center, sizeof(volume->center));
    out->center_density[3] = volume->density;
    /* The inverse of the frame whose columns are the half-axes: its rows are the cofactor rows over the determinant. */
    const float *a = volume->axis_x;
    const float *b = volume->axis_y;
    const float *c = volume->axis_z;
    const float determinant = btbh_volume_determinant(volume);
    const float inverse = determinant != 0.0f ? 1.0f / determinant : 0.0f;
    out->inverse_x[0] = (b[1] * c[2] - b[2] * c[1]) * inverse;
    out->inverse_x[1] = (b[2] * c[0] - b[0] * c[2]) * inverse;
    out->inverse_x[2] = (b[0] * c[1] - b[1] * c[0]) * inverse;
    out->inverse_y[0] = (c[1] * a[2] - c[2] * a[1]) * inverse;
    out->inverse_y[1] = (c[2] * a[0] - c[0] * a[2]) * inverse;
    out->inverse_y[2] = (c[0] * a[1] - c[1] * a[0]) * inverse;
    out->inverse_z[0] = (a[1] * b[2] - a[2] * b[1]) * inverse;
    out->inverse_z[1] = (a[2] * b[0] - a[0] * b[2]) * inverse;
    out->inverse_z[2] = (a[0] * b[1] - a[1] * b[0]) * inverse;
    out->inverse_x[3] = volume->edge_softness;
    out->inverse_y[3] = volume->noise_strength;
    float frequency = volume->noise_frequency;
    if (!(frequency > 0.0f)) {
        const float la = sqrtf(btbh_volume_dot3(a, a));
        const float lb = sqrtf(btbh_volume_dot3(b, b));
        const float lc = sqrtf(btbh_volume_dot3(c, c));
        float shortest = la < lb ? la : lb;
        shortest = shortest < lc ? shortest : lc;
        frequency = shortest > 1.0e-6f ? 1.0f / shortest : 1.0f;
    }
    out->inverse_z[3] = frequency;
    memcpy(out->albedo_g, volume->albedo, sizeof(volume->albedo));
    out->albedo_g[3] = volume->phase_g;
    memcpy(out->emission_falloff, volume->emission, sizeof(volume->emission));
    out->emission_falloff[3] = volume->emission_falloff;
    memcpy(out->noise_light, volume->noise_offset, sizeof(volume->noise_offset));
    out->noise_light[3] = volume->light_scale > 0.0f ? volume->light_scale : 1.0f;
    out->info[0] = volume->shape;
    out->info[1] = volume->flags;
}

/* A volume's froxel box in one view (inclusive corners), or false where it reaches no froxel: the eight corners of its
   world bounding box projected; a corner behind the near distance spreads the box over the whole frame (its depths
   still bound it). */
static inline bool btbh_volume_box(const BTBHGPUSceneVolume *volume, const float view_projection[16],
    const uint32_t grid[3], const float depth[4], uint32_t *low, uint32_t *high) {
    float extent[3];
    for (int axis = 0; axis < 3; ++axis) {
        extent[axis] = fabsf(volume->axis_x[axis]) + fabsf(volume->axis_y[axis]) + fabsf(volume->axis_z[axis]);
    }
    float u_min = 2.0f;
    float u_max = -1.0f;
    float v_min = 2.0f;
    float v_max = -1.0f;
    float z_min = INFINITY;
    float z_max = -INFINITY;
    bool spread = false;
    for (int corner = 0; corner < 8; ++corner) {
        const float p[3] = {
            volume->center[0] + ((corner & 1) != 0 ? extent[0] : -extent[0]),
            volume->center[1] + ((corner & 2) != 0 ? extent[1] : -extent[1]),
            volume->center[2] + ((corner & 4) != 0 ? extent[2] : -extent[2]),
        };
        float clip[4];
        btbh_volume_transform(view_projection, p[0], p[1], p[2], 1.0f, clip);
        z_min = clip[3] < z_min ? clip[3] : z_min;
        z_max = clip[3] > z_max ? clip[3] : z_max;
        if (!(clip[3] > depth[0] * 0.5f) || !(clip[3] > 1.0e-6f)) {
            spread = true;
            continue;
        }
        const float u = 0.5f * clip[0] / clip[3] + 0.5f;
        const float v = 0.5f - 0.5f * clip[1] / clip[3];
        u_min = u < u_min ? u : u_min;
        u_max = u > u_max ? u : u_max;
        v_min = v < v_min ? v : v_min;
        v_max = v > v_max ? v : v_max;
    }
    if (z_max < depth[0] || z_min > depth[1]) {
        return false;
    }
    if (spread) {
        u_min = 0.0f;
        u_max = 1.0f;
        v_min = 0.0f;
        v_max = 1.0f;
    }
    if (u_max < 0.0f || u_min > 1.0f || v_max < 0.0f || v_min > 1.0f) {
        return false;
    }
    const float width = (float)grid[0];
    const float height = (float)grid[1];
    const float slices = (float)grid[2];
    const int32_t x0 = (int32_t)btbh_volume_clamp(floorf(u_min * width), 0.0f, width - 1.0f);
    const int32_t x1 = (int32_t)btbh_volume_clamp(floorf(u_max * width), 0.0f, width - 1.0f);
    const int32_t y0 = (int32_t)btbh_volume_clamp(floorf(v_min * height), 0.0f, height - 1.0f);
    const int32_t y1 = (int32_t)btbh_volume_clamp(floorf(v_max * height), 0.0f, height - 1.0f);
    const float s0 = btbh_volume_slice_of(depth, z_min > depth[0] ? z_min : depth[0]);
    const float s1 = btbh_volume_slice_of(depth, z_max < depth[1] ? z_max : depth[1]);
    const int32_t k0 = (int32_t)btbh_volume_clamp(floorf(s0 * slices), 0.0f, slices - 1.0f);
    const int32_t k1 = (int32_t)btbh_volume_clamp(floorf(s1 * slices), 0.0f, slices - 1.0f);
    *low = btbh_volume_box_pack((uint32_t)x0, (uint32_t)y0, (uint32_t)k0);
    *high = btbh_volume_box_pack((uint32_t)x1, (uint32_t)y1, (uint32_t)k1);
    return true;
}

#endif
