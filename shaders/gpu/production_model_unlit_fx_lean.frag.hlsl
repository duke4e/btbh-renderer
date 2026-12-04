// RFC 0026 (since 0.28.0): the FX cards' lean cut (BTBH_GPU_SCENE_POST_LEAN_FX_CARDS): BTBH_FX with BTBH_FX_LEAN, one
// frame tap at the nearest frame and the ramp's (no second frame, no noise tap: no scroll, polar mapping or custom w).
#define BTBH_FX 1
#define BTBH_FX_LEAN 1
#include "production_model_unlit.frag.hlsl"
