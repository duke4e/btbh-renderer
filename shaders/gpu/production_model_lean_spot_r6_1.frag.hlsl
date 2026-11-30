// DIAGNOSTIC (branch diag/lean-round6, RFC 0022's Round 6, not for release): production_model_lean_spot.frag with
// step 1, the L2 ambient (all nine SH coefficients, as the full shader's irradiance; still no reflection).
// BTBH_GPU_DIAG_MODEL_FS=lean_spot_r6_1 draws every _lean_spot pipeline with it.
#define BTBH_LEAN 1
#define BTBH_LEAN_SPOT_ONLY 1
#define BTBH_OMNI_SHADOWS 0
#define BTBH_LEAN_R6 1
#include "production_model.frag.hlsl"
