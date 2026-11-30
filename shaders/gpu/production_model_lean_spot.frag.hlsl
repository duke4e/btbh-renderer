// RFC 0022 (since 0.24.0): production_model.frag's lean tier (BTBH_LEAN) with the spot's own map alone (option (f)):
// the sun's lookup compiled out, SV_Target0 the only output. A lean frame (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS)
// with the sun's shadow off and the spot's on with its occluder's share, into one colour target, draws every lit
// batch with it.
#define BTBH_LEAN 1
#define BTBH_LEAN_SPOT_ONLY 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
