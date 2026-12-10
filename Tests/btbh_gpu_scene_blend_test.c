#include "btbh_gpu_internal.h"

#include <assert.h>
#include <math.h>
#include <string.h>

static void assert_factors(
    BTBHGPUSceneBlendMode mode,
    bool transparency_enabled,
    SDL_GPUBlendFactor source,
    SDL_GPUBlendFactor destination
) {
    SDL_GPUColorTargetBlendState state;
    btbh_gpu_scene_resolve_blend_state(
        mode,
        transparency_enabled,
        &state
    );
    assert(state.enable_blend);
    assert(state.color_blend_op == SDL_GPU_BLENDOP_ADD);
    assert(state.alpha_blend_op == SDL_GPU_BLENDOP_ADD);
    assert(state.src_color_blendfactor == source);
    assert(state.dst_color_blendfactor == destination);
    assert(state.src_alpha_blendfactor == source);
    assert(state.dst_alpha_blendfactor == destination);
}

static BTBHGPUSceneLighting valid_lighting(void) {
    BTBHGPUSceneLighting lighting = {0};
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    lighting.spot_outer_cutoff = 0.0f;
    return lighting;
}

static void test_omni_shadow_validation(void) {
    BTBHGPUSceneLighting lighting = valid_lighting();
    assert(btbh_gpu_scene_lighting_valid(&lighting));

    lighting.spot_shadow_is_omni = 2u;
    assert(!btbh_gpu_scene_lighting_valid(&lighting));

    lighting.spot_shadow_is_omni = 1u;
    lighting.spot_shadow_near = 0.05f;
    assert(btbh_gpu_scene_lighting_valid(&lighting));
    lighting.spot_shadow_near = 0.0f;
    assert(!btbh_gpu_scene_lighting_valid(&lighting));
    lighting.spot_shadow_near = lighting.spot_range;
    assert(!btbh_gpu_scene_lighting_valid(&lighting));

    lighting = valid_lighting();
    lighting.omni_shadow_view_projection[5][15] = NAN;
    assert(!btbh_gpu_scene_lighting_valid(&lighting));
}

/* The sun's filters (0.23.0: TENT_PCF, 2): each value below BTBH_GPU_SCENE_SHADOW_FILTER_COUNT is a valid lighting,
   with the shadow on or off; the count and above are refused, as the other enumerated fields' out-of-range values. */
static void test_shadow_filter_validation(void) {
    BTBHGPUSceneLighting lighting = valid_lighting();
    for (uint32_t enabled = 0u; enabled <= 1u; ++enabled) {
        lighting.directional_shadow_enabled = enabled;
        lighting.directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_TENT;
        assert(btbh_gpu_scene_lighting_valid(&lighting));
        lighting.directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_SOFT;
        assert(btbh_gpu_scene_lighting_valid(&lighting));
        lighting.directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF;
        assert(btbh_gpu_scene_lighting_valid(&lighting));
        lighting.directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_COUNT;
        assert(!btbh_gpu_scene_lighting_valid(&lighting));
        lighting.directional_shadow_filter = 255u;
        assert(!btbh_gpu_scene_lighting_valid(&lighting));
    }
}

/* The spot occluder's ambient share (0.25.0, the old ibl_reserved[0]): 0 to 1, with or without SUN_ONLY; not finite,
   below 0 or above 1 refused. */
static void test_ambient_share_validation(void) {
    BTBHGPUSceneLighting lighting = valid_lighting();
    static const float accepted[4] = {0.0f, 0.15f, 0.55f, 1.0f};
    static const float refused[5] = {-0.01f, 1.01f, 2.0f, -INFINITY, INFINITY};
    for (uint32_t flags = 0u; flags <= 3u; ++flags) {
        lighting.spot_occluder_flags = (uint8_t)flags;
        for (uint32_t index = 0u; index < 4u; ++index) {
            lighting.spot_occluder_ambient_share = accepted[index];
            assert(btbh_gpu_scene_lighting_valid(&lighting));
        }
        for (uint32_t index = 0u; index < 5u; ++index) {
            lighting.spot_occluder_ambient_share = refused[index];
            assert(!btbh_gpu_scene_lighting_valid(&lighting));
        }
        lighting.spot_occluder_ambient_share = NAN;
        assert(!btbh_gpu_scene_lighting_valid(&lighting));
    }
}

/* RFC 0022 (0.24.0): which lean file a lean frame draws with, by its shadows and its opaque pass's colour targets; and
   the bit's one refusal, the radiance cascades (BTBH_GPU_SCENE_LEAN=0 lifts it). RFC 0032 (0.36.0): spot_targets (the
   switch BTBH_GPU_SCENE_LEAN_SPOT_TARGETS unset or "1"), the spot's share into more than one target draws
   production_model_lean_spot_targets.frag (3) instead of falling to _lean_unshadowed. */
static uint8_t lean_set(const uint32_t shadows[3], bool omni, bool spot_share, bool one_target, bool spot_targets) {
    return btbh_gpu_scene_lean_set(shadows, omni, spot_share, one_target, spot_targets, "a test", 5u, "HBAO");
}

static void test_lean_tier(void) {
    static const uint32_t none[3] = {0u, 0u, 0u};
    static const uint32_t sun[3] = {1u, 0u, 0u};
    static const uint32_t fill[3] = {0u, 1u, 0u};
    static const uint32_t spot[3] = {0u, 0u, 1u};
    static const uint32_t sun_spot[3] = {1u, 0u, 1u};
    for (uint32_t cases = 0u; cases < 8u; ++cases) {
        const bool one_target = (cases & 1u) != 0u;
        const bool spot_share = (cases & 2u) != 0u;
        const bool spot_targets = (cases & 4u) != 0u;
        assert(lean_set(sun, false, spot_share, one_target, spot_targets) == 0u);
        assert(lean_set(sun_spot, false, spot_share, one_target, spot_targets) == 0u);
        assert(lean_set(sun_spot, true, spot_share, one_target, spot_targets) == 0u);
        assert(lean_set(none, false, spot_share, one_target, spot_targets) == 2u);
        assert(lean_set(fill, false, spot_share, one_target, spot_targets) == 2u);
        /* (The spot's omni cube: no lean file reads it.) */
        assert(lean_set(spot, true, spot_share, one_target, spot_targets) == 2u);
        /* (f): the spot's own map with a share its occluder can take, into one colour target; into more,
           _lean_spot_targets (RFC 0032), or with the switch at "0" degraded (decision 19); without the share (its
           strength or reach 0) the map would darken nothing (the lean tier draws no spot light): _lean_unshadowed. */
        assert(lean_set(spot, false, spot_share, one_target, spot_targets) ==
            (!spot_share ? 2u : (one_target ? 1u : (spot_targets ? 3u : 2u))));
    }
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_scene_lean_post_valid(&post, &report));
    post.radiance_cascades.tier = BTBH_GPU_SCENE_RC_LOW;
    assert(btbh_gpu_scene_lean_post_valid(&post, &report));
    post.flags = (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    assert(!btbh_gpu_scene_lean_post_valid(&post, &report));
    assert(report.result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, "radiance cascades") != NULL);
    SDL_Environment *environment = SDL_GetEnvironment();
    assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_LEAN", "0\r\n", true));
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_scene_lean_post_valid(&post, &report));
    assert(SDL_SetEnvironmentVariable(environment, "BTBH_GPU_SCENE_LEAN", "1", true));
    assert(!btbh_gpu_scene_lean_post_valid(&post, &report));
    assert(SDL_UnsetEnvironmentVariable(environment, "BTBH_GPU_SCENE_LEAN"));
    post.radiance_cascades.tier = BTBH_GPU_SCENE_RC_OFF;
    assert(btbh_gpu_scene_lean_post_valid(&post, &report));
}

int main(void) {
    test_omni_shadow_validation();
    test_shadow_filter_validation();
    test_ambient_share_validation();
    test_lean_tier();
    BTBHGPUSceneGeometryBatch batch = {0};
    batch.unlit_enabled = 1u;
    batch.transparency_enabled = 1u;
    assert(btbh_gpu_scene_uses_fast_unlit_pipeline(&batch));
    batch.surface_variant = 1u;
    assert(!btbh_gpu_scene_uses_fast_unlit_pipeline(&batch));
    batch.surface_variant = 0u;
    batch.transparency_enabled = 0u;
    assert(!btbh_gpu_scene_uses_fast_unlit_pipeline(&batch));
    batch.blend_mode = BTBH_GPU_SCENE_BLEND_ADDITIVE;
    assert(btbh_gpu_scene_uses_fast_unlit_pipeline(&batch));
    batch.unlit_enabled = 0u;
    assert(!btbh_gpu_scene_uses_fast_unlit_pipeline(&batch));

    /* RFC 0008: a batch drawing a world detail leaves the fast unlit pipeline (its shader samples none); a detail
       without textures draws as none, and keeps it. */
    static int texture_stand_in;
    BTBHGPUSceneWorldDetail detail = {0};
    detail.level_tile[0] = detail.level_tile[1] = 1.0f;
    detail.wall_tile[0] = detail.wall_tile[1] = 1.0f;
    batch.unlit_enabled = 1u;
    batch.world_detail = &detail;
    assert(btbh_gpu_scene_uses_fast_unlit_pipeline(&batch));
    detail.normal_texture = (BTBHGPUTexture *)(void *)&texture_stand_in;
    assert(!btbh_gpu_scene_uses_fast_unlit_pipeline(&batch));
    batch.world_detail = NULL;
    assert(btbh_gpu_scene_uses_fast_unlit_pipeline(&batch));
    batch.unlit_enabled = 0u;

    BTBHGPUSceneGeometryBatch refracting = {0};
    assert(btbh_gpu_scene_refraction_valid(&refracting));
    refracting.surface_variant = BTBH_GPU_SCENE_SURFACE_REFRACT;
    assert(!btbh_gpu_scene_refraction_valid(&refracting));
    refracting.transparency_enabled = 1u;
    assert(btbh_gpu_scene_refraction_valid(&refracting));
    assert(!btbh_gpu_scene_uses_fast_unlit_pipeline(&refracting));
    refracting.blend_mode = BTBH_GPU_SCENE_BLEND_ADDITIVE;
    assert(!btbh_gpu_scene_refraction_valid(&refracting));
    refracting.blend_mode = BTBH_GPU_SCENE_BLEND_ALPHA;
    refracting.surface_parameters1[3] = 1.0f;
    assert(!btbh_gpu_scene_refraction_valid(&refracting));
    /* RFC 0037 (0.45.0): with the soft fade's bit, w is its distance (any finite value: 0 or less fades nothing). */
    refracting.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE;
    assert(btbh_gpu_scene_refraction_valid(&refracting));
    refracting.surface_parameters1[3] = -2.0f;
    assert(btbh_gpu_scene_refraction_valid(&refracting));
    refracting.blend_mode = BTBH_GPU_SCENE_BLEND_ADDITIVE;
    assert(!btbh_gpu_scene_refraction_valid(&refracting));
    refracting.blend_mode = BTBH_GPU_SCENE_BLEND_ALPHA;
    refracting.flags2 = 0u;
    refracting.surface_parameters1[3] = 0.0f;
    assert(btbh_gpu_scene_refraction_valid(&refracting));

    assert(!btbh_gpu_scene_uses_transparent_pass(
        BTBH_GPU_SCENE_BLEND_ALPHA,
        false
    ));
    assert(btbh_gpu_scene_uses_transparent_pass(
        BTBH_GPU_SCENE_BLEND_ALPHA,
        true
    ));
    assert(btbh_gpu_scene_uses_transparent_pass(
        BTBH_GPU_SCENE_BLEND_ADDITIVE,
        false
    ));
    assert(btbh_gpu_scene_uses_transparent_pass(
        BTBH_GPU_SCENE_BLEND_MULTIPLIED,
        false
    ));
    assert(btbh_gpu_scene_uses_transparent_pass(
        BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA,
        false
    ));

    assert_factors(
        BTBH_GPU_SCENE_BLEND_ALPHA,
        true,
        SDL_GPU_BLENDFACTOR_SRC_ALPHA,
        SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA
    );
    assert_factors(
        BTBH_GPU_SCENE_BLEND_ADDITIVE,
        false,
        SDL_GPU_BLENDFACTOR_ONE,
        SDL_GPU_BLENDFACTOR_ONE
    );
    assert_factors(
        BTBH_GPU_SCENE_BLEND_ADDITIVE,
        true,
        SDL_GPU_BLENDFACTOR_SRC_ALPHA,
        SDL_GPU_BLENDFACTOR_ONE
    );
    assert_factors(
        BTBH_GPU_SCENE_BLEND_MULTIPLIED,
        false,
        SDL_GPU_BLENDFACTOR_DST_COLOR,
        SDL_GPU_BLENDFACTOR_ZERO
    );
    assert_factors(
        BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA,
        false,
        SDL_GPU_BLENDFACTOR_ONE,
        SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA
    );
    return 0;
}
