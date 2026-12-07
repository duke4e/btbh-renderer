// RFC 0028 (since 0.31.0) and RFC 0032 (since 0.36.0): production_model_lean_spot_targets_lamps.frag with the height
// fade (BTBH_HEIGHT_FADE), which a faded batch (BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE) that the depth prepass doesn't
// draw draws with where a frame picks production_model_lean_spot_targets_lamps.frag.
#define BTBH_LEAN 1
#define BTBH_LEAN_SPOT_ONLY 1
#define BTBH_LEAN_COLOR_ONLY 0
#define BTBH_OMNI_SHADOWS 0
#define BTBH_LEAN_LAMPS 1
#define BTBH_HEIGHT_FADE 1
#include "production_model.frag.hlsl"
