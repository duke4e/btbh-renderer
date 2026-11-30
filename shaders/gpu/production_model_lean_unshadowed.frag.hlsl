// RFC 0022 (since 0.24.0): production_model.frag's lean tier (BTBH_LEAN) without a shadow map. A lean frame
// (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS) with neither the sun's nor the spot's shadow drawn by a lean file draws
// every lit batch with it. Since 0.25.0 (RFC 0022 phase 2) the lean look: the L2 ambient, an L1 reflection, the
// wetness and the baked surface detail.
#define BTBH_LEAN 1
#define BTBH_DIRECTIONAL_SHADOWS 0
#include "production_model.frag.hlsl"
