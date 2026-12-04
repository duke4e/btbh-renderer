#ifndef BTBH_GPU_FX_CARD_H
#define BTBH_GPU_FX_CARD_H

/* RFC 0026 (0.28.0): what a batch with BTBH_GPU_SCENE_SURFACE_FX_CARD may be, its grid, its block
 * (BTBHGPUSceneFxUniforms, the FX files' slot 1) and C copies of production_fx_card.hlsli's arithmetic (the frames, the
 * ramp's coordinate, the noise's offsets, the polar mapping and its gradients, the erosion, the colour by the blend) for
 * the native test and the smoke's references, as btbh_gpu_particle.h is for the lit particle. Header-only:
 * btbh_gpu_scene.c and the tests include it. */

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_world_detail.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* The largest whole number of columns or frames a grid takes (surface_parameters1.w, surface_parameters0.w, or what
   uv_scale gives), and z's steps a frame (z is taken to the nearest 1/4096). */
#define BTBH_GPU_FX_CARD_GRID_MAXIMUM 4096u
#define BTBH_GPU_FX_CARD_FRAME_STEPS 4096.0f
/* How the blend takes the card's colour (the block's options x): the soft fade's ways (btbh_gpu_scene.c's
   BTBH_GPU_SCENE_SOFT_FADE_*), straight alpha as it is, premultiplied the colour times the alpha, toward white. */
#define BTBH_GPU_FX_CARD_BLEND_STRAIGHT 0u
#define BTBH_GPU_FX_CARD_BLEND_PREMULTIPLIED 1u
#define BTBH_GPU_FX_CARD_BLEND_TOWARD_WHITE 2u

/* production_model_unlit.frag.hlsl's DigMask block in the FX files (fragment slot 1): the dig mask's block, then the
   card's (production_fx_card.hlsli says what each holds). 112 bytes in place of the dig mask's 32. */
typedef struct BTBHGPUSceneFxUniforms {
    float dig_mask_origin[4];
    float dig_mask_scale[4];
    /* xy one frame's size (uv_scale), zw the grid's corner (uv_offset). */
    float cell[4];
    /* x the columns, y the frame count (each 1..4096), z the band's width, w its gain (0 sent as 1). */
    float grid[4];
    /* xy frac(scroll * surface_time), worked out in double; z 1 with the polar mapping; w 1 when the batch scrolls or is
       polar (then every instance takes the noise tap; otherwise only one whose custom w isn't 0). */
    float noise[4];
    /* x (W - 1) / W, y 0.5 / W, z 1 / H, w H - 1, for a W x H ramp. */
    float ramp[4];
    /* x how the blend takes the colour (BTBH_GPU_FX_CARD_BLEND_*), yzw 0. */
    uint32_t options[4];
} BTBHGPUSceneFxUniforms;
_Static_assert(sizeof(BTBHGPUSceneFxUniforms) == 112u, "the FX card's block is 112 bytes");
_Static_assert(offsetof(BTBHGPUSceneFxUniforms, cell) == 32u, "the FX card's part follows the dig mask's 32 bytes");

static inline bool btbh_gpu_fx_card(const BTBHGPUSceneGeometryBatch *batch) {
    return batch->surface_variant == BTBH_GPU_SCENE_SURFACE_FX_CARD;
}

/* A whole number of cells from a cell's size: round(1 / size) (floor(1 / size + 0.5)), or UINT32_MAX past 4096 (a
   size of 0 or less never reaches here: uv_scale is refused first). */
static inline uint32_t btbh_gpu_fx_card_cells(float size) {
    const float cells = 1.0f / size;
    if (!(cells < (float)BTBH_GPU_FX_CARD_GRID_MAXIMUM + 0.5f)) {
        return UINT32_MAX;
    }
    return (uint32_t)floorf(cells + 0.5f);
}

/* The grid's columns: surface_parameters1.w, or round(1 / uv_scale_x) for 0 (UINT32_MAX past 4096). */
static inline uint32_t btbh_gpu_fx_card_columns(const BTBHGPUSceneGeometryBatch *batch) {
    return batch->surface_parameters1[3] > 0.0f
        ? (uint32_t)batch->surface_parameters1[3]
        : btbh_gpu_fx_card_cells(batch->uv_scale_x);
}

/* The frame count: surface_parameters0.w, or the columns times round(1 / uv_scale_y) for 0 (UINT32_MAX past 4096). */
static inline uint32_t btbh_gpu_fx_card_frame_count(const BTBHGPUSceneGeometryBatch *batch) {
    if (batch->surface_parameters0[3] > 0.0f) {
        return (uint32_t)batch->surface_parameters0[3];
    }
    const uint32_t columns = btbh_gpu_fx_card_columns(batch);
    const uint32_t rows = btbh_gpu_fx_card_cells(batch->uv_scale_y);
    if (columns == UINT32_MAX || rows == UINT32_MAX ||
        (uint64_t)columns * (uint64_t)rows > (uint64_t)BTBH_GPU_FX_CARD_GRID_MAXIMUM) {
        return UINT32_MAX;
    }
    return columns * rows;
}

static inline bool btbh_gpu_fx_card_whole(float value) {
    return value >= 0.0f && value <= (float)BTBH_GPU_FX_CARD_GRID_MAXIMUM && floorf(value) == value;
}

/* Why an FX card can't draw, or NULL: what it needs (unlit, the transparent pass, a frame's size), what reads the
   custom floats or draws it elsewhere, and its parameters' ranges. Each names its field. The batch's floats are finite
   here (the batch checks refuse any that isn't first), and its textures 2D (orm_texture is checked with the other
   slots: no array, no heightfield). */
static inline const char *btbh_gpu_fx_card_problem(const BTBHGPUSceneGeometryBatch *batch) {
    if (batch->unlit_enabled == 0u) {
        return "an FX card is unlit: unlit_enabled must be 1, 2 or 3";
    }
    if (batch->transparency_enabled == 0u && batch->blend_mode == BTBH_GPU_SCENE_BLEND_ALPHA) {
        return "an FX card is see-through: transparency_enabled must be 1 (or blend_mode other than "
            "BTBH_GPU_SCENE_BLEND_ALPHA)";
    }
    if (!(batch->uv_scale_x > 0.0f) || !(batch->uv_scale_y > 0.0f)) {
        return "uv_scale_x and uv_scale_y, one frame's size, must be above 0";
    }
    if (btbh_gpu_world_detail_maps(batch->world_detail) != 0u) {
        return "an FX card takes no world_detail with a texture";
    }
    if (batch->world_detail_table != NULL && batch->world_detail_table->map_layers != NULL) {
        return "an FX card takes no world_detail_table with map_layers";
    }
    if (((uint32_t)batch->flags & BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT) != 0u) {
        return "flags INSTANCE_UV_RECT reads the custom floats, which an FX card takes (its frames are the grid's)";
    }
    if (((uint32_t)batch->flags & BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR) != 0u) {
        return "flags INSTANCE_LIGHT_FACTOR reads custom x, an FX card's erosion threshold (scale the instance's colour "
            "instead)";
    }
    if (((uint32_t)batch->flags & BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW) != 0u) {
        return "flags PARTICLE_SHADOW: an FX card draws nothing into the particle transmittance map";
    }
    if (batch->surface_parameters0[1] < 0.0f || batch->surface_parameters0[1] > 1.0f) {
        return "surface_parameters0[1], the band's width, must be 0..1";
    }
    if (batch->surface_parameters0[2] < 0.0f) {
        return "surface_parameters0[2], the band's gain, must be 0 or more";
    }
    if (!btbh_gpu_fx_card_whole(batch->surface_parameters0[3])) {
        return "surface_parameters0[3], the frame count, must be a whole number 0..4096";
    }
    if (batch->surface_parameters1[2] != 0.0f && batch->surface_parameters1[2] != 1.0f) {
        return "surface_parameters1[2], the polar mapping, must be 0 or 1";
    }
    if (!btbh_gpu_fx_card_whole(batch->surface_parameters1[3])) {
        return "surface_parameters1[3], the grid's columns, must be a whole number 0..4096";
    }
    const uint32_t columns = btbh_gpu_fx_card_columns(batch);
    if (columns == 0u || columns == UINT32_MAX) {
        return "the grid's columns from uv_scale_x (round(1 / uv_scale_x), surface_parameters1[3] 0) must come to "
            "1..4096";
    }
    const uint32_t count = btbh_gpu_fx_card_frame_count(batch);
    if (count == 0u || count == UINT32_MAX) {
        return "the frame count from uv_scale (the columns times round(1 / uv_scale_y), surface_parameters0[3] 0) must "
            "come to 1..4096";
    }
    return NULL;
}

/* frac(scroll * time), worked out in double so that a long session doesn't step the scroll by float rounding; 0..1
   (a float may round it to 1, which the shader's wrap takes as 0). */
static inline float btbh_gpu_fx_card_scroll_offset(float scroll, float time) {
    const double product = (double)scroll * (double)time;
    return (float)(product - floor(product));
}

/* The block's card part for a batch (its dig mask's part is the caller's), its ramp W x H (the grey ramp's 2 x 1 for
   a NULL orm_texture), and how its blend takes the colour. */
static inline void btbh_gpu_fx_card_pack(
    const BTBHGPUSceneGeometryBatch *batch,
    uint32_t ramp_width,
    uint32_t ramp_height,
    uint32_t blend_way,
    BTBHGPUSceneFxUniforms *uniforms
) {
    uniforms->cell[0] = batch->uv_scale_x;
    uniforms->cell[1] = batch->uv_scale_y;
    uniforms->cell[2] = batch->uv_offset_x;
    uniforms->cell[3] = batch->uv_offset_y;
    uniforms->grid[0] = (float)btbh_gpu_fx_card_columns(batch);
    uniforms->grid[1] = (float)btbh_gpu_fx_card_frame_count(batch);
    uniforms->grid[2] = batch->surface_parameters0[1];
    uniforms->grid[3] = batch->surface_parameters0[2] > 0.0f ? batch->surface_parameters0[2] : 1.0f;
    uniforms->noise[0] = btbh_gpu_fx_card_scroll_offset(batch->surface_parameters1[0], batch->surface_time);
    uniforms->noise[1] = btbh_gpu_fx_card_scroll_offset(batch->surface_parameters1[1], batch->surface_time);
    uniforms->noise[2] = batch->surface_parameters1[2] == 1.0f ? 1.0f : 0.0f;
    uniforms->noise[3] = batch->surface_parameters1[0] != 0.0f || batch->surface_parameters1[1] != 0.0f ||
            batch->surface_parameters1[2] == 1.0f
        ? 1.0f
        : 0.0f;
    const float width = (float)(ramp_width > 0u ? ramp_width : 1u);
    const float height = (float)(ramp_height > 0u ? ramp_height : 1u);
    uniforms->ramp[0] = (width - 1.0f) / width;
    uniforms->ramp[1] = 0.5f / width;
    uniforms->ramp[2] = 1.0f / height;
    uniforms->ramp[3] = height - 1.0f;
    uniforms->options[0] = blend_way;
    uniforms->options[1] = 0u;
    uniforms->options[2] = 0u;
    uniforms->options[3] = 0u;
}

/* ------------------------------------------------------------------ C copies of production_fx_card.hlsli */

/* btbh_fx_card_finite: a NaN or an infinity 0 (on the bits), every other value kept. */
static inline float btbh_gpu_fx_card_finite(float value) {
    uint32_t bits;
    (void)memcpy(&bits, &value, sizeof(bits));
    return (bits & 0x7fffffffu) >= 0x7f800000u ? 0.0f : value;
}

/* btbh_fx_card_threshold: custom x, the erosion threshold: a NaN 0, +infinity 1 (nothing drawn), -infinity 0 (none),
   every other value kept. */
static inline float btbh_gpu_fx_card_threshold(float value) {
    uint32_t bits;
    (void)memcpy(&bits, &value, sizeof(bits));
    if (bits == 0x7f800000u) {
        return 1.0f;
    }
    return (bits & 0x7fffffffu) >= 0x7f800000u ? 0.0f : value;
}

/* btbh_fx_card_row: custom y, the ramp's row, clamped to 0..last: a NaN row 0, +infinity the last row, -infinity
   row 0. */
static inline float btbh_gpu_fx_card_row(float value, float last) {
    uint32_t bits;
    (void)memcpy(&bits, &value, sizeof(bits));
    float row = bits == 0x7f800000u ? last : ((bits & 0x7fffffffu) >= 0x7f800000u ? 0.0f : value);
    row = row < 0.0f ? 0.0f : (row > last ? last : row);
    return row;
}

/* The frames a z picks out of `count`: the first, the second (first + 1, the count's last into 0) and the second's
   share; the lean cut's nearest frame (z rounded) with no share. */
typedef struct BTBHGPUFxCardFrames {
    uint32_t first;
    uint32_t second;
    float blend;
} BTBHGPUFxCardFrames;

static inline BTBHGPUFxCardFrames btbh_gpu_fx_card_frames(float z, uint32_t count, bool lean) {
    float value = btbh_gpu_fx_card_finite(z);
    value = value < -16777216.0f ? -16777216.0f : (value > 16777216.0f ? 16777216.0f : value);
    const float steps = floorf(value * BTBH_GPU_FX_CARD_FRAME_STEPS + 0.5f) * (1.0f / BTBH_GPU_FX_CARD_FRAME_STEPS);
    const float whole = lean ? floorf(steps + 0.5f) : floorf(steps);
    const float n = (float)count;
    float first = whole - n * floorf(whole / n);
    first = first < 0.0f ? 0.0f : (first > n - 1.0f ? n - 1.0f : first);
    BTBHGPUFxCardFrames frames;
    frames.first = (uint32_t)first;
    frames.second = frames.first + 1u < count ? frames.first + 1u : 0u;
    frames.blend = lean ? 0.0f : steps - whole;
    return frames;
}

/* Frame k's cell in the grid (column, row): k mod c, k / c. */
static inline void btbh_gpu_fx_card_cell(uint32_t frame, uint32_t columns, uint32_t cell[2]) {
    cell[0] = frame % columns;
    cell[1] = frame / columns;
}

/* The ramp's coordinate for r and a row, on a W x H ramp: u on the texel centres ((r (W - 1) + 0.5) / W), v the row's
   centre, the row as btbh_gpu_fx_card_row takes it. */
static inline void btbh_gpu_fx_card_ramp_coordinate(float r, float row, uint32_t width, uint32_t height,
    float coordinate[2]) {
    const float w = (float)width;
    const float h = (float)height;
    const float clamped = btbh_gpu_fx_card_row(row, h - 1.0f);
    coordinate[0] = r * ((w - 1.0f) / w) + 0.5f / w;
    coordinate[1] = (clamped + 0.5f) * (1.0f / h);
}

/* Custom w's offset of the noise tap, (frac(w), frac(1.618 w)) texture widths (a NaN or an infinity 0); w 0 is no
   offset (and, without scroll or polar, no noise tap). */
static inline void btbh_gpu_fx_card_w_offset(float w, float offset[2]) {
    const float value = btbh_gpu_fx_card_finite(w);
    const float turned = 1.618f * value;
    offset[0] = value - floorf(value);
    offset[1] = turned - floorf(turned);
}

/* btbh_fx_card_polar: the card's own coordinate turned to (angle / 2 pi, 2 |l - 0.5|) (the angle in -0.5..0.5, 0 at
   the exact centre; the wrap comes later), and its gradients through the mapping by the chain rule. */
static inline void btbh_gpu_fx_card_polar(float coordinate[2], float gradient_x[2], float gradient_y[2]) {
    const float inverse_two_pi = 0.15915494309189535f;
    const float dx = coordinate[0] - 0.5f;
    const float dy = coordinate[1] - 0.5f;
    const float square = dx * dx + dy * dy;
    const float safe_square = square > 1.0e-12f ? square : 1.0e-12f;
    const float inverse_length = 1.0f / sqrtf(safe_square);
    const float angle = square > 0.0f ? atan2f(dy, dx) * inverse_two_pi : 0.0f;
    coordinate[0] = angle;
    coordinate[1] = 2.0f * square * inverse_length;
    const float angle_scale = inverse_two_pi / safe_square;
    const float gx[2] = { gradient_x[0], gradient_x[1] };
    const float gy[2] = { gradient_y[0], gradient_y[1] };
    gradient_x[0] = (dx * gx[1] - dy * gx[0]) * angle_scale;
    gradient_x[1] = 2.0f * (dx * gx[0] + dy * gx[1]) * inverse_length;
    gradient_y[0] = (dx * gy[1] - dy * gy[0]) * angle_scale;
    gradient_y[1] = 2.0f * (dx * gy[0] + dy * gy[1]) * inverse_length;
}

/* The noise tap's coordinate in the whole texture (0..1) for the card's own coordinate l (0..1 across one frame): l,
   polar-mapped with `polar`, plus the scroll's offset and custom w's, wrapped. */
static inline void btbh_gpu_fx_card_noise_coordinate(const float own[2], bool polar, const float scroll[2], float w,
    float coordinate[2]) {
    float point[2] = { own[0], own[1] };
    if (polar) {
        float unused_x[2] = { 0.0f, 0.0f };
        float unused_y[2] = { 0.0f, 0.0f };
        btbh_gpu_fx_card_polar(point, unused_x, unused_y);
    }
    float offset[2];
    btbh_gpu_fx_card_w_offset(w, offset);
    for (int axis = 0; axis < 2; ++axis) {
        const float value = point[axis] + (scroll[axis] + offset[axis]);
        coordinate[axis] = value - floorf(value);
    }
}

/* What erosion leaves of a fragment whose noise is g, at threshold t, its noise changing by `g_width` over a pixel:
   false where it is discarded; otherwise its edge (the fade in over one pixel's change) and its band (0..1, 1 at t)
   for a band of `width`. */
static inline bool btbh_gpu_fx_card_erosion(float g, float t, float g_width, float width, float *edge, float *band) {
    *edge = 1.0f;
    *band = 0.0f;
    if (!(t > 0.0f)) {
        return true;
    }
    if (g < t || t >= 1.0f) {
        return false;
    }
    const float step = g_width > 1.0f / 1024.0f ? g_width : 1.0f / 1024.0f;
    const float e = (g - t) / step;
    *edge = e < 0.0f ? 0.0f : (e > 1.0f ? 1.0f : e);
    if (width > 0.0f) {
        const float b = 1.0f - (g - t) / width;
        *band = b < 0.0f ? 0.0f : (b > 1.0f ? 1.0f : b);
    }
    return true;
}

/* The card's output from its sample's r and coverage (a times the colours' alphas), the ramp's colour at its
   coordinate, the colours' rgb, its edge and band, the band's gain (0 taken as 1) and its blend's way. */
static inline void btbh_gpu_fx_card_output(const float ramp[4], const float colour[3], float coverage, float edge,
    float band, float gain, uint32_t blend_way, float output[4]) {
    const float g = gain > 0.0f ? gain : 1.0f;
    const float alpha = coverage * ramp[3] * edge;
    for (int channel = 0; channel < 3; ++channel) {
        const float c = ramp[channel] * (1.0f + (g - 1.0f) * band) * colour[channel];
        output[channel] = blend_way == BTBH_GPU_FX_CARD_BLEND_PREMULTIPLIED
            ? c * alpha
            : (blend_way == BTBH_GPU_FX_CARD_BLEND_TOWARD_WHITE ? 1.0f + (c - 1.0f) * alpha : c);
    }
    output[3] = alpha;
}

#endif
