/* RFC 0028 (0.31.0): the dithered height fade (BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE), shared by the core and the
 * native tests, as btbh_gpu_height_lift.h is the lift's:
 * - a C copy of production_height_fade.hlsli's cut, and of the pattern it calls (production_surface.hlsli's
 *   btbh_surface_coverage_visible, SHATTER's 4 x 4 ordered pattern), in the shader's float arithmetic and order. The
 *   GPU may divide through a reciprocal, so a share within a few ULP of a step can fall on either side there;
 * - the prepass's fade block (production_prepass_fade.frag.hlsl, cbuffer HeightFade).
 * The refusals are btbh_gpu_scene_height_fade_problem (btbh_gpu_internal.h), beside the prepass's. */
#ifndef BTBH_GPU_HEIGHT_FADE_H
#define BTBH_GPU_HEIGHT_FADE_H

#include "btbh_gpu/btbh_gpu.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* The prepass's fade block: x the band B, y the least opacity A (the batch's surface_parameters1.z and .w), z the phase
   (0 but on a frame of the temporal pattern: btbh_gpu_height_fade_temporal_phase), w 0. */
typedef struct BTBHGPUHeightFadeUniforms {
    float controls[4];
} BTBHGPUHeightFadeUniforms;

static inline void btbh_gpu_height_fade_pack(
    const BTBHGPUSceneGeometryBatch *batch,
    uint32_t phase,
    BTBHGPUHeightFadeUniforms *out
) {
    out->controls[0] = batch->surface_parameters1[2];
    out->controls[1] = batch->surface_parameters1[3];
    out->controls[2] = (float)phase;
    out->controls[3] = 0.0f;
}

static inline bool btbh_gpu_height_fade(const BTBHGPUSceneGeometryBatch *batch) {
    return (batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE) != 0u;
}

/* Whether a float is a NaN, on its bits (as the shader tests it). */
static inline bool btbh_gpu_height_fade_nan(float value) {
    uint32_t bits = 0u;
    memcpy(&bits, &value, sizeof(bits));
    return (bits & 0x7fffffffu) > 0x7f800000u;
}

/* btbh_surface_coverage_visible's threshold at pixel (x, y) (the render target's whole pixel: SV_Position truncated),
   (k + 0.5) / 16 with k the pixel's place in the 4 x 4 Bayer matrix, its two low bits a side. */
static inline float btbh_gpu_height_fade_threshold(uint32_t x, uint32_t y) {
    const uint32_t px = x & 3u;
    const uint32_t py = y & 3u;
    const uint32_t low = ((px & 1u) ^ (py & 1u)) * 2u + (py & 1u);
    const uint32_t high = ((px >> 1u) ^ (py >> 1u)) * 2u + (py >> 1u);
    return ((float)(low * 4u + high) + 0.5f) / 16.0f;
}

/* btbh_surface_coverage_visible: kept where the coverage reaches the pixel's threshold. */
static inline bool btbh_gpu_height_fade_coverage_visible(float coverage, uint32_t x, uint32_t y) {
    return coverage >= btbh_gpu_height_fade_threshold(x, y);
}

static inline float btbh_gpu_height_fade_saturate(float value) {
    return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}

/* The share s = F (1 - A) r the fade cuts at world y: r = saturate((y - H) / B), or with B 0 1 at or above H and 0
   below; F = saturate(amount). 0 for a NaN H or F. In the shader's order. */
static inline float btbh_gpu_height_fade_share(float y, float height, float amount, float band, float least) {
    if (btbh_gpu_height_fade_nan(height) || btbh_gpu_height_fade_nan(amount)) {
        return 0.0f;
    }
    const float r = band > 0.0f
        ? btbh_gpu_height_fade_saturate((y - height) / band)
        : (y >= height ? 1.0f : 0.0f);
    return btbh_gpu_height_fade_saturate(amount) * (1.0f - least) * r;
}

/* RFC 0028 phase 2 (since 0.35.0): production_height_fade.hlsli's btbh_height_fade_noise at pixel (x, y), phase 16 and
   up: interleaved gradient noise (Jimenez 2014) at the whole pixel turned by (phase - 16) / 65536, in [0, 1). In the
   shader's float order; the GPU may fuse a multiply and an add, so a share within a few ULP of a pixel's noise can fall
   on either side there. */
static inline float btbh_gpu_height_fade_noise(uint32_t x, uint32_t y, uint32_t phase) {
    const float inner = (float)x * 0.06711056f + (float)y * 0.00583715f;
    const float scaled = 52.9829189f * (inner - floorf(inner));
    const float noise = scaled - floorf(scaled);
    const float turned = noise + (float)(phase - 16u) * (1.0f / 65536.0f);
    return turned - floorf(turned);
}

/* production_height_fade.hlsli's btbh_height_fade_cut at pixel (x, y): phase 0..15 the 4 x 4 pattern read at the pixel
   moved by the phase (x by phase & 3, y by phase >> 2; 0 the stable pattern), 16 and up the temporal pattern's noise,
   compared as the shader does: the coverage 1 - s against 1 - the noise, so s 0 cuts nothing and s 1 every pixel, and
   a NaN s (a NaN y with a band above 0: the saturate passes it) fails both patterns' compares alike and is cut. */
static inline bool btbh_gpu_height_fade_cut(
    uint32_t x,
    uint32_t y,
    float world_y,
    float height,
    float amount,
    float band,
    float least,
    uint32_t phase
) {
    if (btbh_gpu_height_fade_nan(height) || btbh_gpu_height_fade_nan(amount)) {
        return false;
    }
    const float s = btbh_gpu_height_fade_share(world_y, height, amount, band, least);
    const float coverage = 1.0f - s;
    if (phase >= 16u) {
        return !(coverage >= 1.0f - btbh_gpu_height_fade_noise(x, y, phase));
    }
    return !btbh_gpu_height_fade_coverage_visible(coverage, x + (phase & 3u), y + (phase >> 2u));
}

/* RFC 0028 phase 2 (since 0.35.0): the phase of the temporal pattern's frame `frame` (the window's count of the
   presents that drew it: btbh_gpu_window_scene_set_height_fade_pattern's TEMPORAL, or
   BTBH_GPU_SCENE_HEIGHT_FADE=temporal, while a temporal upscaler runs): 16 + the noise's rotation in 65536ths,
   frac(frame g) with g the golden ratio's fraction (a Weyl sequence: each pixel's thresholds over the frames are the
   best-spread sequence there is, so any 16 frames in a row cut a pixel within 2 times of 16 s, any 8 within 1.5 of 8
   s). Frame 0 is the noise unturned (16). The count wraps after 2^32 frames (over two years at 60 Hz) with one uneven
   step: a 16-frame window across it cuts a pixel within about 3 times of 16 s. */
static inline uint32_t btbh_gpu_height_fade_temporal_phase(uint32_t frame) {
    const double turn = (double)frame * 0.6180339887498949;
    return 16u + (uint32_t)((turn - floor(turn)) * 65536.0);
}

/* How many of a 4 x 4 block's pixels a share s cuts: those whose threshold 1 - s falls short of (round(16 s), an exact
   half step keeping its pixel). */
static inline uint32_t btbh_gpu_height_fade_block_cuts(float s) {
    uint32_t cuts = 0u;
    for (uint32_t y = 0u; y < 4u; ++y) {
        for (uint32_t x = 0u; x < 4u; ++x) {
            cuts += btbh_gpu_height_fade_coverage_visible(1.0f - s, x, y) ? 0u : 1u;
        }
    }
    return cuts;
}

#endif
