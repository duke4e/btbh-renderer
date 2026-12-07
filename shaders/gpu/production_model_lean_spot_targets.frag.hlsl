// RFC 0032 phase 1b (since 0.36.0): production_model_lean_spot.frag's cut (BTBH_LEAN_SPOT_ONLY: the spot's own map
// alone, the sun's lookup compiled out) writing every colour target (BTBH_LEAN_COLOR_ONLY 0), as
// production_model_lean.frag and production_model_lean_unshadowed.frag do. A lean frame
// (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS) with the sun's shadow off and the spot's on with its occluder's share, into
// more than one colour target (HBAO, SSAO, SSR or FSR 3), draws every lit batch with it, so the kaiju keeps its shadow
// there (before 0.36.0 such a frame drew production_model_lean_unshadowed.frag); production_model_lean_spot.frag keeps
// the frames into one target.
#define BTBH_LEAN 1
#define BTBH_LEAN_SPOT_ONLY 1
#define BTBH_LEAN_COLOR_ONLY 0
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
