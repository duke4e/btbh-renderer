// RFC 0028 (since 0.31.0): production_model_cover_rc_2d_shadows.frag with the height fade (BTBH_HEIGHT_FADE), which a
// faded batch (BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE) that the depth prepass doesn't draw draws with where a frame
// picks production_model_cover_rc_2d_shadows.frag.
#define BTBH_COVER 1
#define BTBH_DIRECTIONAL_SHADOWS 1
#define BTBH_OMNI_SHADOWS 0
#define BTBH_RC_MATERIAL_OUTPUT 1
#define BTBH_HEIGHT_FADE 1
#include "production_model.frag.hlsl"
