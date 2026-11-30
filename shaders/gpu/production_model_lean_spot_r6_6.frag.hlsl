// DIAGNOSTIC (branch diag/lean-round6, RFC 0022's Round 6, not for release): production_model_lean_spot.frag with
// step 6: step 5 (the L2 ambient, an L1 SH reflection, the wetness's darkening and gloss, the surface detail's palette)
// and the street lamps on lit surfaces (evaluate_lamps as the full shader: diffuse and specular, unshadowed; no point
// lights). BTBH_GPU_DIAG_MODEL_FS=lean_spot_r6_6 draws every _lean_spot pipeline with it.
#define BTBH_LEAN 1
#define BTBH_LEAN_SPOT_ONLY 1
#define BTBH_OMNI_SHADOWS 0
#define BTBH_LEAN_R6 6
#include "production_model.frag.hlsl"
