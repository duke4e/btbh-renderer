#include "btbh_gpu_internal.h"

#include <assert.h>
#include <math.h>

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

int main(void) {
    test_omni_shadow_validation();
    test_shadow_filter_validation();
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
