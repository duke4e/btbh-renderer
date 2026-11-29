// RFC 0021 phase 2 (since 0.22.0): the half-resolution reflections' temporal filter (BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION),
// production_ssao_resolve.frag.hlsl with BTBH_SSR_PASS 2, in 0.20.0's production_ssr_denoise.frag's place.
#define BTBH_SSR_PASS 2
#include "production_ssao_resolve.frag.hlsl"
