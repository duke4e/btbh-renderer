// RFC 0037 (since 0.45.0): production_model_rc_2d_shadows.frag with the soft fade (BTBH_SOFT_FADE), which a batch with
// BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE draws with where its frame picks production_model_rc_2d_shadows.frag for it: a
// REFRACT batch, or one of the fast unlit kind that the cascades' scene shader draws.
#define BTBH_DIRECTIONAL_SHADOWS 1
#define BTBH_OMNI_SHADOWS 0
#define BTBH_RC_MATERIAL_OUTPUT 1
#define BTBH_SOFT_FADE 1
#include "production_model.frag.hlsl"
