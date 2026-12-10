// RFC 0036 (since 0.44.0, decision 19): production_model_cover_rc_2d_shadows_fade.frag with the cel look
// (BTBH_CEL), which a frame whose cel look has a shading bit draws with where it would draw that file;
// every other frame draws production_model_cover_rc_2d_shadows_fade.frag, 0.43.0's to the byte.
#define BTBH_COVER 1
#define BTBH_DIRECTIONAL_SHADOWS 1
#define BTBH_OMNI_SHADOWS 0
#define BTBH_RC_MATERIAL_OUTPUT 1
#define BTBH_HEIGHT_FADE 1
#define BTBH_CEL 1
#include "production_model.frag.hlsl"
