/* RFC 0035 (0.43.0): the water flow map's C side (src/gpu/btbh_gpu_water_flow.h), without a GPU.
 * - The refusals: the flow's own fields (each named; their products that would overflow a float), its texture's
 *   kind, and what a batch with a flow may not be (since the twin design: still ice, a cover bit, the height fade's,
 *   the soft fade's and IN_VOLUMES too, whose files have no _flow twin).
 * - Whether a batch draws its flow (btbh_gpu_water_flow_active).
 * - The phases: p0 = fract(time / period), p1 = fract(p0 + 1/2), w = |1 - 2 p0|, in [0, 1); each phase weighs 0 at
 *   its own reset; negative times; a host's double clock passed as fmod(clock, k x period) keeps its phases, which
 *   the clock itself rounded to a float doesn't.
 * - The block: tiles, controls (the texture velocity with the batch's uv_scale, the speed, strength clamped), the
 *   mode bit added to what is there, the phases' ages, weight and foam (below 0 counts as 0).
 * - The shift (the shader's btbh_water_flow): a of 0 moves nothing, to the bit, and has no foam; a still texel (128)
 *   moves a 255th of the speed; the direction and the units of each displacement; the clamp to strength, which
 *   shortens the world displacement by the same share; the foam's share, clamped; the blend's continuity across a
 *   phase's reset (the jump weighs 0). */
#undef NDEBUG

#include "btbh_gpu_internal.h"
#include "btbh_gpu_water_flow.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t checks;

#define CHECK(condition)                                                              \
    do {                                                                              \
        checks += 1u;                                                                 \
        if (!(condition)) {                                                           \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            abort();                                                                  \
        }                                                                             \
    } while (0)

static bool near_value(float a, float b, float tolerance) {
    return fabsf(a - b) <= tolerance;
}

static bool names(const char *problem, const char *word) {
    return problem != NULL && strstr(problem, word) != NULL;
}

static BTBHGPUTexture flow_texture;

static BTBHGPUSceneWaterFlow valid_flow(void) {
    BTBHGPUSceneWaterFlow flow;
    memset(&flow, 0, sizeof(flow));
    flow.flow = &flow_texture;
    flow.world_to_uv[0] = 1.0f / 64.0f;
    flow.world_to_uv[1] = 1.0f / 32.0f;
    flow.world_to_uv[2] = 0.5f;
    flow.world_to_uv[3] = 0.25f;
    flow.texture_per_world[0] = 0.25f;
    flow.texture_per_world[1] = -0.25f;
    flow.speed_scale = 2.0f;
    flow.period = 1.5f;
    flow.strength = 0.5f;
    flow.foam = 0.75f;
    flow.time = 10.0f;
    return flow;
}

/* ---- the refusals ---- */

static void check_problems(void) {
    flow_texture.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    BTBHGPUSceneWaterFlow flow = valid_flow();
    CHECK(btbh_gpu_water_flow_problem(&flow) == NULL);
    /* Each field, alone. */
    flow.flow = NULL;
    CHECK(names(btbh_gpu_water_flow_problem(&flow), "flow (the flow map) is NULL"));
    flow = valid_flow();
    for (int index = 0; index < 4; ++index) {
        flow = valid_flow();
        flow.world_to_uv[index] = index % 2 == 0 ? NAN : -INFINITY;
        CHECK(names(btbh_gpu_water_flow_problem(&flow), "world_to_uv"));
    }
    for (int index = 0; index < 2; ++index) {
        flow = valid_flow();
        flow.texture_per_world[index] = INFINITY;
        CHECK(names(btbh_gpu_water_flow_problem(&flow), "texture_per_world"));
    }
    flow = valid_flow();
    flow.speed_scale = NAN;
    CHECK(names(btbh_gpu_water_flow_problem(&flow), "speed_scale"));
    /* period: finite and above 0. */
    const float bad_periods[] = { 0.0f, -0.0f, -1.0f, NAN, INFINITY, -INFINITY };
    for (size_t index = 0u; index < sizeof(bad_periods) / sizeof(bad_periods[0]); ++index) {
        flow = valid_flow();
        flow.period = bad_periods[index];
        CHECK(names(btbh_gpu_water_flow_problem(&flow), "period must be finite and above 0"));
    }
    flow = valid_flow();
    flow.period = 1.0e-30f;
    CHECK(btbh_gpu_water_flow_problem(&flow) == NULL);
    flow = valid_flow();
    flow.strength = NAN;
    CHECK(names(btbh_gpu_water_flow_problem(&flow), "strength"));
    flow = valid_flow();
    flow.foam = -INFINITY;
    CHECK(names(btbh_gpu_water_flow_problem(&flow), "foam"));
    flow = valid_flow();
    flow.time = INFINITY;
    CHECK(names(btbh_gpu_water_flow_problem(&flow), "time"));
    /* Finite fields whose products overflow: the world displacement (speed_scale x period). (Volatile: no constant
       overflow for the compiler to warn about.) */
    volatile float huge = 1.0e30f;
    volatile float large_factor = 1.0e10f;
    flow = valid_flow();
    flow.speed_scale = huge;
    flow.period = large_factor;
    CHECK(names(btbh_gpu_water_flow_problem(&flow), "speed_scale times period overflows a float"));
    flow = valid_flow();
    flow.flags = 1u;
    CHECK(names(btbh_gpu_water_flow_problem(&flow), "flags must be 0"));
    flow.flags = 0x80000000u;
    CHECK(names(btbh_gpu_water_flow_problem(&flow), "flags must be 0"));
    flow = valid_flow();
    flow.reserved[0] = 1u;
    CHECK(names(btbh_gpu_water_flow_problem(&flow), "reserved must be 0"));
    flow = valid_flow();
    flow.reserved[1] = 1u;
    CHECK(names(btbh_gpu_water_flow_problem(&flow), "reserved must be 0"));
    /* Allowed: any finite strength (clamped), foam below 0 (none), negative speeds, times and texture scales. */
    flow = valid_flow();
    flow.strength = -3.0f;
    flow.foam = -1.0f;
    flow.speed_scale = -2.0f;
    flow.time = -1000.0f;
    flow.texture_per_world[0] = 0.0f;
    CHECK(btbh_gpu_water_flow_problem(&flow) == NULL);
    flow.strength = 7.0f;
    CHECK(btbh_gpu_water_flow_problem(&flow) == NULL);

    /* The texture's kind. */
    BTBHGPUTexture texture;
    memset(&texture, 0, sizeof(texture));
    texture.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    CHECK(btbh_gpu_water_flow_texture_problem(&texture) == NULL);
    texture.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB;
    CHECK(names(btbh_gpu_water_flow_texture_problem(&texture), "sRGB"));
    texture.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    CHECK(names(btbh_gpu_water_flow_texture_problem(&texture), "isn't an RGBA8 UNORM texture"));
    texture.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    CHECK(names(btbh_gpu_water_flow_texture_problem(&texture), "isn't an RGBA8 UNORM texture"));
    texture.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    texture.layer_count = 3u;
    CHECK(names(btbh_gpu_water_flow_texture_problem(&texture), "2D array"));
    texture.layer_count = 0u;
    float height = 0.0f;
    texture.heights = &height;
    CHECK(names(btbh_gpu_water_flow_texture_problem(&texture), "heightfield"));
    texture.heights = NULL;
    CHECK(btbh_gpu_water_flow_texture_problem(&texture) == NULL);

    /* The batch: no world-detail texture, no table with maps, not REFRACT, LIT_PARTICLE, FX_CARD or ICE, no cover bit
       and no height fade. */
    flow = valid_flow();
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.water_flow = &flow;
    CHECK(btbh_gpu_water_flow_batch_problem(&batch) == NULL);
    BTBHGPUSceneWorldDetail detail;
    memset(&detail, 0, sizeof(detail));
    batch.world_detail = &detail;
    CHECK(btbh_gpu_water_flow_batch_problem(&batch) == NULL);   /* a detail without a texture draws nothing */
    BTBHGPUTexture *const textures[3] = { &texture, &texture, &texture };
    for (int map = 0; map < 3; ++map) {
        memset(&detail, 0, sizeof(detail));
        if (map == 0) {
            detail.albedo_texture = textures[map];
        } else if (map == 1) {
            detail.normal_texture = textures[map];
        } else {
            detail.orm_texture = textures[map];
        }
        CHECK(names(btbh_gpu_water_flow_batch_problem(&batch), "world_detail with a texture"));
    }
    batch.world_detail = NULL;
    BTBHGPUSceneWorldDetailTable table;
    memset(&table, 0, sizeof(table));
    batch.world_detail_table = &table;
    CHECK(btbh_gpu_water_flow_batch_problem(&batch) == NULL);   /* a table without maps draws nothing */
    table.map_layers = &texture;
    CHECK(names(btbh_gpu_water_flow_batch_problem(&batch), "world_detail_table with map_layers"));
    batch.world_detail_table = NULL;
    uint32_t allowed = 0u;
    for (uint32_t variant = 0u; variant < (uint32_t)BTBH_GPU_SCENE_SURFACE_COUNT; ++variant) {
        batch.surface_variant = (uint8_t)variant;
        const char *problem = btbh_gpu_water_flow_batch_problem(&batch);
        if (variant == BTBH_GPU_SCENE_SURFACE_REFRACT) {
            CHECK(names(problem, "REFRACT"));
            CHECK(!btbh_gpu_water_flow_active(&batch));
        } else if (variant == BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE) {
            CHECK(names(problem, "LIT_PARTICLE"));
            CHECK(!btbh_gpu_water_flow_active(&batch));
        } else if (variant == BTBH_GPU_SCENE_SURFACE_FX_CARD) {
            CHECK(names(problem, "FX_CARD"));
            CHECK(!btbh_gpu_water_flow_active(&batch));
        } else if (variant == BTBH_GPU_SCENE_SURFACE_ICE) {
            /* (Still ice draws with the cover files: refused outside a lean frame, which ignores the flow.) */
            CHECK(names(problem, "still ice (surface_variant ICE) draws with the cover files"));
            CHECK(btbh_gpu_water_flow_active(&batch));
        } else {
            CHECK(problem == NULL);
            CHECK(btbh_gpu_water_flow_active(&batch));
            allowed += 1u;
        }
    }
    CHECK(allowed == (uint32_t)BTBH_GPU_SCENE_SURFACE_COUNT - 4u);
    batch.surface_variant = BTBH_GPU_SCENE_SURFACE_WATER;
    CHECK(btbh_gpu_water_flow_active(&batch));
    /* The bits whose files have no _flow twin: either cover bit (whether or not the batch would take a cover), the
       height fade's, the soft fade's and IN_VOLUMES (whatever the batch); every other flags2 bit is allowed. */
    for (uint32_t bit = 0u; bit < 8u; ++bit) {
        batch.flags2 = (uint8_t)(1u << bit);
        const char *problem = btbh_gpu_water_flow_batch_problem(&batch);
        if (batch.flags2 == (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 ||
            batch.flags2 == (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1) {
            CHECK(names(problem, "a cover bit (flags2 COVER_0 or COVER_1)"));
        } else if (batch.flags2 == (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE) {
            CHECK(names(problem, "the height fade's bit (flags2 HEIGHT_FADE)"));
        } else if (batch.flags2 == (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE) {
            CHECK(names(problem, "the soft fade's bit (flags2 SOFT_FADE)"));
        } else if (batch.flags2 == (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES) {
            CHECK(names(problem, "flags2 IN_VOLUMES"));
        } else {
            CHECK(problem == NULL);
        }
    }
    batch.flags2 = 0u;
    /* The texture displacement (speed_scale x texture_per_world x the batch's uv_scale) times the period overflows. */
    {
        BTBHGPUSceneWaterFlow large = valid_flow();
        large.speed_scale = huge;
        large.texture_per_world[0] = large_factor;
        const BTBHGPUSceneWaterFlow *kept = batch.water_flow;
        batch.water_flow = &large;
        batch.uv_scale_x = 1.0f;
        batch.uv_scale_y = 1.0f;
        CHECK(btbh_gpu_water_flow_problem(&large) == NULL);
        CHECK(names(btbh_gpu_water_flow_batch_problem(&batch), "uv_scale and period overflows a float"));
        large.texture_per_world[0] = 1.0e-10f;
        CHECK(btbh_gpu_water_flow_batch_problem(&batch) == NULL);
        batch.water_flow = kept;
        batch.uv_scale_x = 0.0f;
        batch.uv_scale_y = 0.0f;
    }
    batch.water_flow = NULL;
    CHECK(!btbh_gpu_water_flow_active(&batch));
    CHECK(!btbh_gpu_water_flow_active(NULL));
    printf("refusals: each of the flow's fields, its texture's kind (sRGB, another format, an array, a heightfield), "
        "and a batch with a world-detail texture, a table with maps, REFRACT, LIT_PARTICLE, FX_CARD or ICE, a cover "
        "bit or the height fade's (%u surface variants take a flow)\n", allowed);
}

/* ---- the phases ---- */

static void check_phases(void) {
    float p0 = -1.0f;
    float p1 = -1.0f;
    float weight = -1.0f;
    /* Exact quarters. */
    const struct {
        float time;
        float period;
        float p0;
        float p1;
        float weight;
    } cases[] = {
        { 0.0f, 2.0f, 0.0f, 0.5f, 1.0f },
        { 0.5f, 2.0f, 0.25f, 0.75f, 0.5f },
        { 1.0f, 2.0f, 0.5f, 0.0f, 0.0f },
        { 1.5f, 2.0f, 0.75f, 0.25f, 0.5f },
        { 2.0f, 2.0f, 0.0f, 0.5f, 1.0f },
        { 7.0f, 2.0f, 0.5f, 0.0f, 0.0f },
        { -0.5f, 2.0f, 0.75f, 0.25f, 0.5f },
        { -2.0f, 2.0f, 0.0f, 0.5f, 1.0f },
        { 3.0f, 4.0f, 0.75f, 0.25f, 0.5f },
    };
    for (size_t index = 0u; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        btbh_gpu_water_flow_phases(cases[index].time, cases[index].period, &p0, &p1, &weight);
        CHECK(p0 == cases[index].p0 && p1 == cases[index].p1 && weight == cases[index].weight);
    }
    /* Over many times: both in [0, 1), half a cycle apart, the weight |1 - 2 p0|. Each phase weighs 0 at its own reset:
       phase 0 (weight 1 - w) at p0 = 0, phase 1 (w) at p1 = 0. */
    uint32_t samples = 0u;
    for (int step = -2000; step <= 2000; ++step) {
        const float time = (float)step * 0.0137f;
        btbh_gpu_water_flow_phases(time, 0.8f, &p0, &p1, &weight);
        CHECK(p0 >= 0.0f && p0 < 1.0f && p1 >= 0.0f && p1 < 1.0f);
        CHECK(weight >= 0.0f && weight <= 1.0f);
        CHECK(near_value(weight, fabsf(1.0f - 2.0f * p0), 1.0e-6f));
        const float apart = p1 - p0;
        CHECK(near_value(apart, 0.5f, 1.0e-6f) || near_value(apart, -0.5f, 1.0e-6f));
        if (p0 < 1.0e-3f) {
            CHECK(1.0f - weight < 3.0e-3f);
        }
        if (p1 < 1.0e-3f) {
            CHECK(weight < 3.0e-3f);
        }
        samples += 1u;
    }
    /* Hours on the host's clock: the fraction in double. 36,000.25 periods of 1 s (a float time of 36000.25 is
       exact). */
    btbh_gpu_water_flow_phases(36000.25f, 1.0f, &p0, &p1, &weight);
    CHECK(p0 == 0.25f && p1 == 0.75f && weight == 0.5f);
    /* A day on the host's double clock (86,400.003 s) with a period of 1.6 s: `time` is a float, which steps by
       0.0078 s there, so the clock passed as it is lands 0.003 s off (a 530th of the period: the displacement jitters
       from frame to frame); passed as fmod(clock, k x period) (k 1000), as the header asks, its phases are the clock's
       own to a millionth. */
    {
        const double clock = 86400.003;
        const float period = 1.6f;
        const double exact_cycles = clock / (double)period;
        const float exact = (float)(exact_cycles - floor(exact_cycles));
        btbh_gpu_water_flow_phases((float)fmod(clock, 1000.0 * (double)period), period, &p0, &p1, &weight);
        CHECK(near_value(p0, exact, 1.0e-6f));
        CHECK(near_value(weight, fabsf(1.0f - 2.0f * exact), 2.0e-6f));
        btbh_gpu_water_flow_phases((float)clock, period, &p0, &p1, &weight);
        CHECK(fabsf(p0 - exact) > 1.0e-3f);
    }
    /* A fraction that rounds to 1 as a float (1 - 1e-12) counts as 0, and its partner as a half. */
    btbh_gpu_water_flow_phases(-1.0e-12f, 1.0f, &p0, &p1, &weight);
    CHECK(p0 == 0.0f && p1 == 0.5f && weight == 1.0f);
    printf("phases: exact quarters, negative times, %u clocks in [0, 1) half a cycle apart whose resets weigh 0, "
        "and a day-long double clock kept through fmod(clock, k x period) (not as a float)\n", samples);
}

/* ---- the block ---- */

static void check_pack(void) {
    BTBHGPUSceneWaterFlow flow = valid_flow();
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.water_flow = &flow;
    batch.uv_scale_x = 2.0f;
    batch.uv_scale_y = 3.0f;
    float tiles[4] = { 9.0f, 9.0f, 9.0f, 9.0f };
    float controls[4] = { 9.0f, 9.0f, 9.0f, 9.0f };
    uint32_t mode[4] = { 0u, 7u, 8u, 9u };
    float phases[4] = { 9.0f, 9.0f, 9.0f, 9.0f };
    btbh_gpu_water_flow_pack(&batch, tiles, controls, mode, phases);
    CHECK(memcmp(tiles, flow.world_to_uv, sizeof(tiles)) == 0);
    CHECK(controls[0] == 2.0f * 0.25f * 2.0f);
    CHECK(controls[1] == 2.0f * -0.25f * 3.0f);
    CHECK(controls[2] == 2.0f);
    CHECK(controls[3] == 0.5f);
    CHECK(mode[0] == BTBH_GPU_WATER_FLOW_MAP && mode[1] == 7u && mode[2] == 8u && mode[3] == 9u);
    float p0 = 0.0f;
    float p1 = 0.0f;
    float weight = 0.0f;
    btbh_gpu_water_flow_phases(flow.time, flow.period, &p0, &p1, &weight);
    CHECK(phases[0] == p0 * flow.period && phases[1] == p1 * flow.period);
    CHECK(phases[2] == weight && phases[3] == 0.75f);
    /* 10 s of a 1.5 s period: p0 = 2/3, so phase 0 is 1 s old and phase 1 a quarter of a second. */
    CHECK(near_value(phases[0], 1.0f, 1.0e-5f) && near_value(phases[1], 0.25f, 1.0e-5f));
    CHECK(near_value(phases[2], 1.0f / 3.0f, 1.0e-5f));
    /* The bit joins what is there; strength clamps to 0..1; foam below 0 is 0. */
    mode[0] = 5u;
    flow.strength = 4.0f;
    flow.foam = -2.0f;
    btbh_gpu_water_flow_pack(&batch, tiles, controls, mode, phases);
    CHECK(mode[0] == (5u | BTBH_GPU_WATER_FLOW_MAP));
    CHECK(controls[3] == 1.0f && phases[3] == 0.0f);
    flow.strength = -4.0f;
    btbh_gpu_water_flow_pack(&batch, tiles, controls, mode, phases);
    CHECK(controls[3] == 0.0f);
    printf("block: tiles, the controls (the texture velocity with uv_scale, the speed, strength clamped), the mode "
        "bit, the phases' ages, weight and foam\n");
}

/* ---- the shift ---- */

static void check_shift(void) {
    const float controls[4] = { 0.5f, -1.5f, 2.0f, 0.75f };
    const float phases[4] = { 0.4f, 1.15f, 0.4666667f, 0.8f };
    BTBHGPUWaterFlowShift shift;
    /* a of 0: nothing moves, to the bit, and no foam, whatever the velocity and foam. */
    for (int texel = 0; texel < 256; texel += 5) {
        const float value = (float)texel / 255.0f;
        const float rgba[4] = { value, 1.0f - value, value, 0.0f };
        btbh_gpu_water_flow_shift(rgba, controls, phases, &shift);
        for (int phase = 0; phase < 2; ++phase) {
            for (int axis = 0; axis < 2; ++axis) {
                CHECK(shift.texture[phase][axis] == 0.0f && shift.world[phase][axis] == 0.0f);
            }
        }
        CHECK(shift.foam == 0.0f);
        CHECK(shift.weight == phases[2]);
    }
    /* A still texel in 8 bits (128, 128): a 255th of the speed along +x and +z. */
    const float still[4] = { 128.0f / 255.0f, 128.0f / 255.0f, 0.0f, 1.0f };
    btbh_gpu_water_flow_shift(still, controls, phases, &shift);
    CHECK(near_value(shift.world[0][0], 2.0f * 0.4f / 255.0f, 1.0e-6f));
    CHECK(near_value(shift.world[1][1], 2.0f * 1.15f / 255.0f, 1.0e-6f));
    CHECK(near_value(shift.texture[0][0], 0.5f * 0.4f / 255.0f, 1.0e-6f));
    CHECK(near_value(shift.texture[0][1], -1.5f * 0.4f / 255.0f, 1.0e-6f));
    /* Full flow along +x at a = 1: the world displacement is speed x age; the texture's is controls.x x age. */
    const float east[4] = { 1.0f, 0.5f, 0.0f, 1.0f };
    btbh_gpu_water_flow_shift(east, controls, phases, &shift);
    CHECK(near_value(shift.world[0][0], 2.0f * 0.4f, 1.0e-6f) && shift.world[0][1] == 0.0f);
    CHECK(near_value(shift.texture[0][0], 0.5f * 0.4f, 1.0e-6f) && shift.texture[0][1] == 0.0f);
    /* Phase 1 (1.15 s old) would move 0.575 repeats: within 0.75, kept. */
    CHECK(near_value(shift.texture[1][0], 0.575f, 1.0e-6f));
    CHECK(near_value(shift.world[1][0], 2.3f, 1.0e-5f));
    /* Along -z: texture v moves by -1.5 x -1 x age = +1.5 age; phase 1 (1.725 repeats) is cut to 0.75, its world
       displacement by the same share. */
    const float north[4] = { 0.5f, 0.0f, 0.0f, 1.0f };
    btbh_gpu_water_flow_shift(north, controls, phases, &shift);
    CHECK(near_value(shift.texture[0][1], 0.6f, 1.0e-6f));
    CHECK(near_value(shift.texture[1][1], 0.75f, 1.0e-6f));
    const float share = 0.75f / 1.725f;
    CHECK(near_value(shift.world[1][1], -2.0f * 1.15f * share, 1.0e-5f));
    CHECK(near_value(shift.world[0][1], -2.0f * 0.4f, 1.0e-6f));
    /* Half coverage halves the velocity; the foam is b x gain x a, clamped. */
    const float half[4] = { 1.0f, 0.5f, 1.0f, 0.5f };
    btbh_gpu_water_flow_shift(half, controls, phases, &shift);
    CHECK(near_value(shift.world[0][0], 0.4f, 1.0e-6f));
    CHECK(near_value(shift.foam, 0.4f, 1.0e-6f));
    float strong[4] = { 0.5f, 0.5f, 1.0f, 1.0f };
    float foamy[4] = { 0.0f, 0.0f, 0.0f, 0.8f };
    memcpy(foamy, phases, sizeof(foamy));
    foamy[3] = 5.0f;
    btbh_gpu_water_flow_shift(strong, controls, foamy, &shift);
    CHECK(shift.foam == 1.0f);
    strong[2] = 0.0f;
    btbh_gpu_water_flow_shift(strong, controls, foamy, &shift);
    CHECK(shift.foam == 0.0f);
    /* Strength 0: nothing moves. */
    const float stuck[4] = { 0.5f, -1.5f, 2.0f, 0.0f };
    btbh_gpu_water_flow_shift(east, stuck, phases, &shift);
    CHECK(shift.texture[0][0] == 0.0f && shift.world[1][0] == 0.0f);

    /* The blend across a phase's reset: a quantity read at each phase's displacement and blended by the weights moves
       on without a jump as the clock crosses either reset (the phase that jumps back weighs 0 there). */
    const float period = 1.0f;
    float previous = 0.0f;
    float previous0 = 0.0f;
    float largest_step = 0.0f;
    float largest_jump = 0.0f;
    for (int step = 0; step <= 4000; ++step) {
        const float time = (float)step * 0.0005f;
        float block_controls[4] = { 0.1f, 0.1f, 1.0f, 1.0f };
        float block_phases[4];
        float p0 = 0.0f;
        float p1 = 0.0f;
        float weight = 0.0f;
        btbh_gpu_water_flow_phases(time, period, &p0, &p1, &weight);
        block_phases[0] = p0 * period;
        block_phases[1] = p1 * period;
        block_phases[2] = weight;
        block_phases[3] = 0.0f;
        btbh_gpu_water_flow_shift(east, block_controls, block_phases, &shift);
        /* A texture of period 1 along u: sin(2 pi (u - shift)), at u = 0.05. */
        const float value0 = sinf(6.2831853f * (0.05f - shift.texture[0][0]));
        const float value1 = sinf(6.2831853f * (0.05f - shift.texture[1][0]));
        const float blended = value0 + (value1 - value0) * shift.weight;
        if (step > 0) {
            const float change = fabsf(blended - previous);
            largest_step = change > largest_step ? change : largest_step;
            const float jump = fabsf(value0 - previous0);
            largest_jump = jump > largest_jump ? jump : largest_jump;
        }
        previous = blended;
        previous0 = value0;
    }
    /* Each step moves 0.00005 repeats: the blend changes by far less than phase 0 alone at its reset (0.1 repeats
       back, from sin(2 pi (-0.05)) to sin(2 pi 0.05), about 0.6). */
    CHECK(largest_jump > 0.5f);
    CHECK(largest_step < 0.01f);
    printf("shift: a of 0 moves nothing (to the bit) and foams none, a still texel moves a 255th, the units, the clamp "
        "with its world share, the foam, and a blend with no jump at the resets (largest step %.5f; one phase alone "
        "jumps %.3f)\n", (double)largest_step, (double)largest_jump);
}

int main(void) {
    _Static_assert(sizeof(BTBHGPUSceneWaterFlow) == 64u || sizeof(void *) != 8u, "the flow is 64 bytes on 64-bit");
    /* The mode bit: past the world detail's five (1, 2, 4, 8, 16). */
    _Static_assert(BTBH_GPU_WATER_FLOW_MAP == 32u, "the flow's bit is world_detail_mode.x's 32");
    check_problems();
    check_phases();
    check_pack();
    check_shift();
    printf("btbh_gpu_water_flow_test: %u checks passed\n", checks);
    return 0;
}
