// RFC 0032 (since 0.36.0): production_model_lean_spot_targets.frag's lamp twin, with the street lamps and point lights
// (BTBH_LEAN_LAMPS): the full shader's lamp and point-light light (since 0.39.0, RFC 0033 phases 2 and 3, from
// their own functions and light table, within a level), unshadowed, the first 16 of each
// (BTBH_GPU_SCENE_LEAN_MAX_LAMPS, BTBH_GPU_SCENE_LEAN_MAX_POINT_LIGHTS), and the lamp lens's glow. A lean frame with
// BTBH_GPU_SCENE_POST_LEAN_LAMPS that picks production_model_lean_spot_targets.frag draws every lit batch with it
// instead.
#define BTBH_LEAN 1
#define BTBH_LEAN_SPOT_ONLY 1
#define BTBH_LEAN_COLOR_ONLY 0
#define BTBH_OMNI_SHADOWS 0
#define BTBH_LEAN_LAMPS 1
#include "production_model.frag.hlsl"
