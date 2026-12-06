/* RFC 0028 (0.31.0): the dithered height fade's C copy (src/gpu/btbh_gpu_height_fade.h) and its refusals
 * (btbh_gpu_scene_height_fade_problem), without a GPU:
 * - a 4 x 4 block cuts round(16 s) of its pixels over a sweep of s (an exact half step keeps its pixel), and the cut
 *   sets grow with s, one pixel a step (the pattern SHATTER drops in, 1 - s its coverage);
 * - v2's A 0.2 at F 1 cuts 13 of 16; F 0.5 cuts 6;
 * - the band's ramp row by row; B 0 a hard edge at H (y = H cut, the float below H kept); with B above 0 y = H keeps;
 * - a NaN H or F cuts nothing; H +infinity nothing, -infinity the whole instance by F (1 - A); F outside 0..1 clamped;
 * - the phase moves the pattern, and over 16 phases every pixel is cut round(16 s) times;
 * - the temporal pattern (since 0.35.0): interleaved gradient noise turned by the golden ratio a frame, even over the
 *   pixels; every pixel cut within 2 times of 16 s in any 16 frames, a region s;
 * - the prepass's block (btbh_gpu_height_fade_pack);
 * - every refusal's text, the allowed batches, and the problem NULL for a batch without the bit. */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"
#include "btbh_gpu_height_fade.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static float nan_value(void) {
    const uint32_t bits = 0x7fc00000u;
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

/* The cut pixels of a 4 x 4 block at a share, as a mask (bit y * 4 + x). */
static uint32_t cut_mask(float s, uint32_t phase) {
    uint32_t mask = 0u;
    for (uint32_t y = 0u; y < 4u; ++y) {
        for (uint32_t x = 0u; x < 4u; ++x) {
            if (!btbh_gpu_height_fade_coverage_visible(1.0f - s, x + (phase & 3u), y + (phase >> 2u))) {
                mask |= 1u << (y * 4u + x);
            }
        }
    }
    return mask;
}

static uint32_t bits_set(uint32_t mask) {
    uint32_t count = 0u;
    while (mask != 0u) {
        count += mask & 1u;
        mask >>= 1u;
    }
    return count;
}

static void check_steps(void) {
    /* The thresholds are a permutation of (k + 0.5) / 16. */
    uint32_t seen = 0u;
    for (uint32_t y = 0u; y < 4u; ++y) {
        for (uint32_t x = 0u; x < 4u; ++x) {
            const float threshold = btbh_gpu_height_fade_threshold(x, y);
            const uint32_t k = (uint32_t)(threshold * 16.0f - 0.5f + 0.25f);
            assert(fabsf(threshold - ((float)k + 0.5f) / 16.0f) == 0.0f);
            assert((seen & (1u << k)) == 0u);
            seen |= 1u << k;
            /* (The pattern repeats every 4 pixels.) */
            assert(btbh_gpu_height_fade_threshold(x + 4u, y + 8u) == threshold);
        }
    }
    assert(seen == 0xffffu);
    /* round(16 s) cut over a sweep of s, the sets nested. */
    uint32_t previous = 0u;
    for (uint32_t step = 0u; step <= 1600u; ++step) {
        const float s = (float)step / 1600.0f;
        const uint32_t mask = cut_mask(s, 0u);
        const float scaled = 16.0f * s;
        const uint32_t expected = (uint32_t)floorf(scaled + 0.5f) - ((scaled - floorf(scaled)) == 0.5f ? 1u : 0u);
        if (bits_set(mask) != expected) {
            fprintf(stderr, "s %.6f: %u cut, expected %u\n", (double)s, bits_set(mask), expected);
        }
        assert(bits_set(mask) == expected);
        assert(btbh_gpu_height_fade_block_cuts(s) == expected);
        assert((mask & previous) == previous);
        previous = mask;
    }
    /* An exact half step keeps its pixel: s 0.5 / 16 cuts nothing, a hair above it one. */
    assert(btbh_gpu_height_fade_block_cuts(0.5f / 16.0f) == 0u);
    assert(btbh_gpu_height_fade_block_cuts(0.5f / 16.0f + 1.0e-6f) == 1u);
    /* The first pixel cut is the one SHATTER drops first (its threshold 15.5 / 16). */
    const uint32_t first = cut_mask(0.04f, 0u);
    assert(bits_set(first) == 1u);
    for (uint32_t bit = 0u; bit < 16u; ++bit) {
        if ((first & (1u << bit)) != 0u) {
            assert(btbh_gpu_height_fade_threshold(bit % 4u, bit / 4u) == 15.5f / 16.0f);
        }
    }
    puts("steps: a block cuts round(16 s) (an exact half keeps), nested as s grows, SHATTER's thresholds");
}

static void check_shares(void) {
    /* v2's A 0.2 at F 1, above H + B: s 0.8, 13 cut and 3 kept (0.1875 shows for the 0.2 asked). */
    const float s = btbh_gpu_height_fade_share(10.0f, 3.0f, 1.0f, 1.0f, 0.2f);
    assert(fabsf(s - 0.8f) < 1.0e-6f);
    assert(btbh_gpu_height_fade_block_cuts(s) == 13u);
    /* F 0.5: s 0.4, 6 cut. A 1: nothing. F 0: nothing. */
    assert(btbh_gpu_height_fade_block_cuts(btbh_gpu_height_fade_share(10.0f, 3.0f, 0.5f, 1.0f, 0.2f)) == 6u);
    assert(btbh_gpu_height_fade_share(10.0f, 3.0f, 1.0f, 1.0f, 1.0f) == 0.0f);
    assert(btbh_gpu_height_fade_share(10.0f, 3.0f, 0.0f, 1.0f, 0.2f) == 0.0f);
    /* The band's ramp, row by row (y from H to H + B in 32 rows): s = 0.8 (y - H) / B, the cut count its rounding. */
    for (uint32_t row = 0u; row <= 32u; ++row) {
        const float y = 3.0f + (float)row / 32.0f;
        const float share = btbh_gpu_height_fade_share(y, 3.0f, 1.0f, 1.0f, 0.2f);
        const float expected = 0.8f * ((y - 3.0f) / 1.0f);
        assert(fabsf(share - expected) < 1.0e-6f);
        if (row > 0u) {
            assert(share > btbh_gpu_height_fade_share(y - 1.0f / 32.0f, 3.0f, 1.0f, 1.0f, 0.2f));
        }
    }
    /* Below H nothing; y = H keeps with a band; B 0 a hard edge: y = H cut by F (1 - A), the float below it not. */
    assert(btbh_gpu_height_fade_share(2.9f, 3.0f, 1.0f, 1.0f, 0.2f) == 0.0f);
    assert(btbh_gpu_height_fade_share(3.0f, 3.0f, 1.0f, 1.0f, 0.2f) == 0.0f);
    assert(fabsf(btbh_gpu_height_fade_share(3.0f, 3.0f, 1.0f, 0.0f, 0.2f) - 0.8f) < 1.0e-6f);
    assert(btbh_gpu_height_fade_share(nextafterf(3.0f, 0.0f), 3.0f, 1.0f, 0.0f, 0.2f) == 0.0f);
    assert(fabsf(btbh_gpu_height_fade_share(1000.0f, 3.0f, 1.0f, 0.0f, 0.2f) - 0.8f) < 1.0e-6f);
    /* NaN H or F: nothing cut, at any pixel. H +infinity: nothing; -infinity: F (1 - A) everywhere. F clamped. */
    for (uint32_t y = 0u; y < 4u; ++y) {
        for (uint32_t x = 0u; x < 4u; ++x) {
            assert(!btbh_gpu_height_fade_cut(x, y, 10.0f, nan_value(), 1.0f, 1.0f, 0.0f, 0u));
            assert(!btbh_gpu_height_fade_cut(x, y, 10.0f, 3.0f, nan_value(), 1.0f, 0.0f, 0u));
            assert(!btbh_gpu_height_fade_cut(x, y, 10.0f, INFINITY, 1.0f, 1.0f, 0.0f, 0u));
            assert(!btbh_gpu_height_fade_cut(x, y, 10.0f, INFINITY, 1.0f, 0.0f, 0.0f, 0u));
            /* (A 0 at F 1: s 1 cuts every pixel.) */
            assert(btbh_gpu_height_fade_cut(x, y, -1.0e30f, -INFINITY, 1.0f, 1.0f, 0.0f, 0u));
            assert(!btbh_gpu_height_fade_cut(x, y, 10.0f, 3.0f, -2.0f, 1.0f, 0.0f, 0u));
        }
    }
    assert(fabsf(btbh_gpu_height_fade_share(-5.0f, -INFINITY, 1.0f, 1.0f, 0.2f) - 0.8f) < 1.0e-6f);
    assert(btbh_gpu_height_fade_share(10.0f, 3.0f, 7.0f, 1.0f, 0.2f) ==
        btbh_gpu_height_fade_share(10.0f, 3.0f, 1.0f, 1.0f, 0.2f));
    assert(btbh_gpu_height_fade_share(10.0f, 3.0f, -7.0f, 1.0f, 0.2f) == 0.0f);
    puts("shares: A 0.2 at F 1 cuts 13, F 0.5 6; the ramp row by row; B 0 a hard edge; NaN, infinities, F clamped");
}

static void check_phase(void) {
    /* The phase moves the pattern: phase p reads pixel (x + p % 4, y + p / 4). Over 16 phases each pixel is cut
       round(16 s) times, for every step of s. */
    for (uint32_t k = 0u; k <= 16u; ++k) {
        const float s = ((float)k + 0.25f) / 16.0f > 1.0f ? 1.0f : ((float)k + 0.25f) / 16.0f;
        const uint32_t expected = btbh_gpu_height_fade_block_cuts(s);
        for (uint32_t y = 0u; y < 4u; ++y) {
            for (uint32_t x = 0u; x < 4u; ++x) {
                uint32_t times = 0u;
                for (uint32_t phase = 0u; phase < 16u; ++phase) {
                    times += btbh_gpu_height_fade_cut(x, y, 10.0f, 10.0f - 1.0f, s, 1.0f, 0.0f, phase) ? 1u : 0u;
                }
                assert(times == expected);
            }
        }
        assert(bits_set(cut_mask(s, 5u)) == expected);
    }
    /* Phase 0 is the stable pattern; phase 1 is it moved one pixel. */
    for (uint32_t y = 0u; y < 4u; ++y) {
        for (uint32_t x = 0u; x < 4u; ++x) {
            assert(btbh_gpu_height_fade_cut(x, y, 10.0f, 3.0f, 1.0f, 1.0f, 0.5f, 1u) ==
                btbh_gpu_height_fade_cut(x + 1u, y, 10.0f, 3.0f, 1.0f, 1.0f, 0.5f, 0u));
        }
    }
    puts("phase: it moves the pattern; over 16 phases every pixel is cut round(16 s) times");
}

/* RFC 0028 phase 2 (0.35.0): the temporal pattern (btbh_gpu_height_fade_temporal_phase, btbh_gpu_height_fade_noise).
   Its phases are 16 + the noise's rotation in 65536ths: frame 0 unturned, each frame turned by the golden ratio (to the
   65536th). The noise is in [0, 1) at every turn and spread evenly over the pixels (a 64 x 64 region's 16 bins each
   hold a sixteenth of it within 1/512). s 0 cuts nothing and s 1 every pixel, exactly, at every turn. Every pixel is
   cut within 2 times of 16 s in any 16 frames in a row and within 1.5 times of 8 s in any 8, for shares across 0..1 in
   64ths, near the target's origin, mid-target and at a 4K target's far corner, the windows at seven starts from 0 to
   the count's last 16 before it wraps; and the region's share over 16 frames is s within 1/512. A NaN share (a NaN y
   with a band) is cut by the noise as by the stable pattern; a NaN y without a band cuts nothing. Phases 0..15 stay
   the 4 x 4 (check_phase). */
static void check_temporal_noise(void) {
    const double golden = 0.6180339887498949;
    assert(btbh_gpu_height_fade_temporal_phase(0u) == 16u);
    for (uint32_t frame = 0u; frame < 4096u; ++frame) {
        const uint32_t phase = btbh_gpu_height_fade_temporal_phase(frame);
        const uint32_t next = btbh_gpu_height_fade_temporal_phase(frame + 1u);
        assert(phase >= 16u && phase - 16u < 65536u && next >= 16u && next - 16u < 65536u);
        const double step = ((double)next - (double)phase) / 65536.0;
        assert(fabs((step - floor(step)) - golden) <= 1.0 / 65536.0);
    }
    static const uint32_t origins[3][2] = { { 0u, 0u }, { 1000u, 37u }, { 3776u, 2096u } };
    static const uint32_t starts[7] = { 0u, 1u, 7u, 100u, 1000u, 123457u, 0xfffffff0u };
    for (uint32_t o = 0u; o < 3u; ++o) {
        uint32_t bins[16];
        memset(bins, 0, sizeof(bins));
        for (uint32_t y = origins[o][1]; y < origins[o][1] + 64u; ++y) {
            for (uint32_t x = origins[o][0]; x < origins[o][0] + 64u; ++x) {
                const float noise = btbh_gpu_height_fade_noise(x, y, 16u);
                assert(noise >= 0.0f && noise < 1.0f);
                bins[(uint32_t)(noise * 16.0f)] += 1u;
            }
        }
        for (uint32_t bin = 0u; bin < 16u; ++bin) {
            assert(fabs((double)bins[bin] / 4096.0 - 1.0 / 16.0) <= 1.0 / 512.0);
        }
        /* The noise at the seven starts' turns, every pixel of the region: in [0, 1). */
        for (uint32_t index = 0u; index < 7u; ++index) {
            for (uint32_t frame = 0u; frame < 16u; ++frame) {
                const uint32_t phase = btbh_gpu_height_fade_temporal_phase(starts[index] + frame);
                for (uint32_t y = origins[o][1]; y < origins[o][1] + 64u; ++y) {
                    for (uint32_t x = origins[o][0]; x < origins[o][0] + 64u; ++x) {
                        const float noise = btbh_gpu_height_fade_noise(x, y, phase);
                        assert(noise >= 0.0f && noise < 1.0f);
                    }
                }
            }
        }
        for (uint32_t k = 0u; k <= 64u; ++k) {
            const float s = (float)k / 64.0f;
            for (uint32_t index = 0u; index < 7u; ++index) {
                uint32_t phases[16];
                for (uint32_t frame = 0u; frame < 16u; ++frame) {
                    phases[frame] = btbh_gpu_height_fade_temporal_phase(starts[index] + frame);
                }
                uint64_t total = 0u;
                for (uint32_t y = origins[o][1]; y < origins[o][1] + 64u; ++y) {
                    for (uint32_t x = origins[o][0]; x < origins[o][0] + 64u; ++x) {
                        uint32_t times = 0u;
                        uint32_t first8 = 0u;
                        for (uint32_t frame = 0u; frame < 16u; ++frame) {
                            const bool cut = btbh_gpu_height_fade_cut(x, y, 10.0f, 9.0f, s, 1.0f, 0.0f,
                                phases[frame]);
                            times += cut ? 1u : 0u;
                            first8 += cut && frame < 8u ? 1u : 0u;
                        }
                        assert(fabs((double)times - 16.0 * (double)s) < 2.0);
                        assert(fabs((double)first8 - 8.0 * (double)s) < 1.5);
                        /* The ends exactly: s 0 never cuts, s 1 always does. */
                        assert(k != 0u || times == 0u);
                        assert(k != 64u || times == 16u);
                        total += times;
                    }
                }
                assert(fabs((double)total / (16.0 * 4096.0) - (double)s) <= 1.0 / 512.0);
            }
        }
    }
    /* Every turn there is (q 0..65535) at sixteen pixels spread over a 4K target: the noise in [0, 1), s 0 cuts
       nothing, s 1 everything. */
    for (uint32_t q = 0u; q < 65536u; ++q) {
        for (uint32_t pixel = 0u; pixel < 16u; ++pixel) {
            const uint32_t x = (pixel * 977u + 13u) % 3840u;
            const uint32_t y = (pixel * 613u + 7u) % 2160u;
            const float noise = btbh_gpu_height_fade_noise(x, y, 16u + q);
            assert(noise >= 0.0f && noise < 1.0f);
            assert(!btbh_gpu_height_fade_cut(x, y, 10.0f, 9.0f, 0.0f, 1.0f, 0.0f, 16u + q));
            assert(btbh_gpu_height_fade_cut(x, y, 10.0f, 9.0f, 1.0f, 1.0f, 0.0f, 16u + q));
        }
    }
    /* A NaN share: a NaN y with a band B 1 makes s NaN (the saturate passes it); both patterns cut it, at every pixel
       of a block and every phase tried. Without a band a NaN y is below H (r 0): nothing cut. */
    {
        const float nan_y = nan_value();
        const uint32_t tried[4] = { 0u, 16u, btbh_gpu_height_fade_temporal_phase(5u), 16u + 65535u };
        for (uint32_t t = 0u; t < 4u; ++t) {
            for (uint32_t y = 0u; y < 8u; ++y) {
                for (uint32_t x = 0u; x < 8u; ++x) {
                    assert(btbh_gpu_height_fade_cut(x, y, nan_y, 3.0f, 1.0f, 1.0f, 0.2f, tried[t]));
                    assert(btbh_gpu_height_fade_cut(x, y, nan_y, 3.0f, 1.0f, 1.0f, 0.2f, tried[t]) ==
                        btbh_gpu_height_fade_cut(x, y, nan_y, 3.0f, 1.0f, 1.0f, 0.2f, 0u));
                    assert(!btbh_gpu_height_fade_cut(x, y, nan_y, 3.0f, 1.0f, 0.0f, 0.2f, tried[t]));
                }
            }
        }
    }
    puts("temporal noise: frame 0 unturned, a golden-ratio turn a frame; the noise in [0, 1) at every turn and even "
        "over the pixels; s 0 cuts nothing and s 1 everything; each pixel cut within 2 times of 16 s in any 16 frames "
        "(1.5 of 8 s in any 8), a region s within 1/512; a NaN share cut by both patterns");
}

static BTBHGPUSceneGeometryBatch faded_batch(void) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.material_slot = -1;
    batch.instance_count = 1u;
    batch.albedo_alpha = 255u;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_BACK;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    batch.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE;
    batch.surface_parameters1[2] = 0.15f;
    batch.surface_parameters1[3] = 0.2f;
    return batch;
}

static void expect_problem(const BTBHGPUSceneGeometryBatch *batch, const char *text) {
    const char *problem = btbh_gpu_scene_height_fade_problem(batch);
    if (problem == NULL || strstr(problem, text) == NULL) {
        fprintf(stderr, "refusal: expected \"%s\", got \"%s\"\n", text, problem != NULL ? problem : "(none)");
    }
    assert(problem != NULL && strstr(problem, text) != NULL);
}

static void check_refusals(void) {
    BTBHGPUSceneGeometryBatch batch = faded_batch();
    assert(btbh_gpu_scene_height_fade_problem(&batch) == NULL);
    assert(btbh_gpu_scene_height_fade_problem(NULL) == NULL);
    uint32_t refused = 0u;
#define REFUSE(change, text) \
    do { \
        batch = faded_batch(); \
        change; \
        expect_problem(&batch, text); \
        batch.flags2 = 0u; \
        assert(btbh_gpu_scene_height_fade_problem(&batch) == NULL); \
        refused += 1u; \
    } while (0)
    REFUSE(batch.transparency_enabled = 1u, "the transparent or refraction pass draws this batch");
    REFUSE(batch.blend_mode = BTBH_GPU_SCENE_BLEND_ADDITIVE, "the transparent or refraction pass draws this batch");
    REFUSE(batch.surface_variant = BTBH_GPU_SCENE_SURFACE_REFRACT, "the transparent or refraction pass draws this batch");
    REFUSE(batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL, "depth_compare isn't LESS");
    REFUSE(batch.depth_compare = BTBH_GPU_SCENE_DEPTH_EQUAL, "depth_compare isn't LESS");
    REFUSE(batch.stencil_reference = 3u, "the batch has a stencil");
    REFUSE(batch.alpha_cutoff = 0.5f, "alpha_cutoff is above 0");
    REFUSE(batch.dug_by = (const BTBHGPUSdfTerrain *)(uintptr_t)0x40u, "dug_by is set");
    REFUSE(batch.surface_variant = BTBH_GPU_SCENE_SURFACE_DISSOLVE, "the DISSOLVE and SHATTER surfaces don't fade");
    REFUSE(batch.surface_variant = BTBH_GPU_SCENE_SURFACE_SHATTER, "the DISSOLVE and SHATTER surfaces don't fade");
    REFUSE(batch.surface_variant = BTBH_GPU_SCENE_SURFACE_PIXEL_WATER, "the PIXEL_WATER and ICE surfaces don't fade");
    REFUSE(batch.surface_variant = BTBH_GPU_SCENE_SURFACE_ICE, "the PIXEL_WATER and ICE surfaces don't fade");
    REFUSE(batch.animation_library = (BTBHGPUAnimationLibrary *)(uintptr_t)0x40u,
        "an animated model doesn't fade");
    REFUSE(batch.animation_pose = (BTBHGPUAnimationPose *)(uintptr_t)0x40u, "an animated model doesn't fade");
    REFUSE(batch.flags = (uint8_t)BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT, "INSTANCE_UV_RECT is set");
    REFUSE(batch.surface_parameters1[2] = -0.01f, "the band, is below 0");
    REFUSE(batch.surface_parameters1[3] = -0.01f, "the least opacity, lies outside 0..1");
    REFUSE(batch.surface_parameters1[3] = 1.01f, "the least opacity, lies outside 0..1");
    /* A world detail with a texture, or a table with map_layers, seeded by custom y or z. */
    static BTBHGPUTexture texture;
    BTBHGPUSceneWorldDetail detail;
    memset(&detail, 0, sizeof(detail));
    detail.albedo_texture = &texture;
    BTBHGPUSceneWorldDetailTable table;
    memset(&table, 0, sizeof(table));
    table.map_layers = &texture;
    for (uint8_t seed = 0u; seed <= 4u; ++seed) {
        detail.seed_component = seed;
        table.seed_component = seed;
        for (uint32_t which = 0u; which < 2u; ++which) {
            batch = faded_batch();
            if (which == 0u) {
                batch.world_detail = &detail;
            } else {
                batch.world_detail_table = &table;
            }
            if (seed == 2u || seed == 3u) {
                expect_problem(&batch, "seeded by custom y or z");
                refused += 1u;
            } else {
                assert(btbh_gpu_scene_height_fade_problem(&batch) == NULL);
            }
        }
    }
    /* A detail without a texture, or a table without maps, draws nothing: its seed isn't read. */
    detail.albedo_texture = NULL;
    detail.seed_component = 2u;
    table.map_layers = NULL;
    table.seed_component = 3u;
    batch = faded_batch();
    batch.world_detail = &detail;
    batch.world_detail_table = &table;
    assert(btbh_gpu_scene_height_fade_problem(&batch) == NULL);
#undef REFUSE
    /* Allowed: the cover's bits, DEPTH_PREPASS, the light factor and GLITTER (custom x), lit and unlit, billboards,
       KEEP_ORDER, every other opaque surface, the band 0 and the least opacity 0 and 1. */
    uint32_t allowed = 0u;
    static const BTBHGPUSceneSurfaceVariant surfaces[] = {
        BTBH_GPU_SCENE_SURFACE_NONE, BTBH_GPU_SCENE_SURFACE_WATER, BTBH_GPU_SCENE_SURFACE_GLITTER,
        BTBH_GPU_SCENE_SURFACE_RIM, BTBH_GPU_SCENE_SURFACE_GLINTS, BTBH_GPU_SCENE_SURFACE_GLITTER_STATIC,
    };
    for (size_t index = 0u; index < sizeof(surfaces) / sizeof(surfaces[0]); ++index) {
        batch = faded_batch();
        batch.surface_variant = surfaces[index];
        batch.unlit_enabled = (uint8_t)(index % 3u);
        batch.billboard_mode = index % 2u == 0u ? BTBH_GPU_SCENE_BILLBOARD_DISABLED : BTBH_GPU_SCENE_BILLBOARD_Y_AXIS;
        batch.flags = (uint8_t)(BTBH_GPU_SCENE_BATCH_KEEP_ORDER | BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR);
        batch.flags2 |= (uint8_t)(BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 | BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS);
        batch.surface_parameters1[2] = index % 2u == 0u ? 0.0f : 3.0f;
        batch.surface_parameters1[3] = index % 2u == 0u ? 0.0f : 1.0f;
        assert(btbh_gpu_scene_height_fade_problem(&batch) == NULL);
        allowed += 1u;
    }
    /* A batch with both bits that the prepass can't draw names the prepass first (the present's order); the fade's own
       rules name the fade. */
    batch = faded_batch();
    batch.flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
    batch.alpha_cutoff = 0.5f;
    assert(btbh_gpu_scene_prepass_problem(&batch) != NULL);
    assert(btbh_gpu_scene_height_fade_problem(&batch) != NULL);
    batch.alpha_cutoff = 0.0f;
    batch.surface_variant = BTBH_GPU_SCENE_SURFACE_ICE;
    assert(btbh_gpu_scene_prepass_problem(&batch) == NULL);
    expect_problem(&batch, "PIXEL_WATER and ICE");
    printf("refusals: %u cases refuse a faded batch, %u materials don't, and nothing refuses a batch without the bit\n",
        refused, allowed);
}

static void check_pack(void) {
    BTBHGPUSceneGeometryBatch batch = faded_batch();
    BTBHGPUHeightFadeUniforms uniforms;
    btbh_gpu_height_fade_pack(&batch, 0u, &uniforms);
    assert(uniforms.controls[0] == 0.15f && uniforms.controls[1] == 0.2f && uniforms.controls[2] == 0.0f &&
        uniforms.controls[3] == 0.0f);
    btbh_gpu_height_fade_pack(&batch, 11u, &uniforms);
    assert(uniforms.controls[2] == 11.0f);
    assert(sizeof(BTBHGPUHeightFadeUniforms) == 16u);
    assert(btbh_gpu_height_fade(&batch));
    batch.flags2 = (uint8_t)(0xffu & ~(uint32_t)BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE);
    assert(!btbh_gpu_height_fade(&batch));
    puts("pack: the prepass's block holds B, A and the phase");
}

int main(void) {
    check_steps();
    check_shares();
    check_phase();
    check_temporal_noise();
    check_refusals();
    check_pack();
    puts("btbh_gpu_height_fade_test: ok");
    return 0;
}
