// RFC 0022 (since 0.24.0): production_model.frag's lean tier (BTBH_LEAN) with the sun's shadow, through the comparison
// taps. A lean frame (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS) with the sun's shadow on draws every lit batch with it.
// Since 0.25.0 (RFC 0022 phase 2) the lean look: the L2 ambient, an L1 reflection, the wetness and the baked surface
// detail.
#define BTBH_LEAN 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
