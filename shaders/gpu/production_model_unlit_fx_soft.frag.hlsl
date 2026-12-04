// RFC 0026 (since 0.28.0): an FX card with the soft fade (BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE): BTBH_FX and
// BTBH_SOFT_FADE, the fade after the card's colour, as on production_model_unlit_soft.frag.
#define BTBH_FX 1
#define BTBH_SOFT_FADE 1
#include "production_model_unlit.frag.hlsl"
