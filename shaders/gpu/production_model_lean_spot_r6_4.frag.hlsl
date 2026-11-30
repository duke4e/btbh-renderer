// DIAGNOSTIC (branch diag/lean-round6, RFC 0022's Round 6, not for release): production_model_lean_spot.frag with
// steps 1-4, the L2 ambient, an L1 SH reflection, the surface wetness's darkening and gloss and the rain's ripples
// (btbh_rain_ripples). BTBH_GPU_DIAG_MODEL_FS=lean_spot_r6_4 draws every _lean_spot pipeline with it.
#define BTBH_LEAN 1
#define BTBH_LEAN_SPOT_ONLY 1
#define BTBH_OMNI_SHADOWS 0
#define BTBH_LEAN_R6 4
#include "production_model.frag.hlsl"
