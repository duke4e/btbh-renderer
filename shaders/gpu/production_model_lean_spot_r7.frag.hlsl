// DIAGNOSTIC (branch diag/lean-round7, RFC 0022's Round 7, not for release): Round 6's step 5 with the palette
// replaced by the baked surface detail: production_model_lean_spot.frag with step 3 (the L2 ambient, an L1 SH
// reflection, the wetness's darkening and gloss; no ripples, no lamps) and BTBH_LEAN_R7_BAKED, the array the renderer
// bakes at load (production_detail_bake.frag) and binds at sampler slot 7. BTBH_GPU_DIAG_MODEL_FS=lean_spot_r7
// (trilinear) or lean_spot_r7_aniso (4x anisotropic) draws every _lean_spot pipeline with it.
#define BTBH_LEAN 1
#define BTBH_LEAN_SPOT_ONLY 1
#define BTBH_OMNI_SHADOWS 0
#define BTBH_LEAN_R6 3
#define BTBH_LEAN_R7_BAKED 1
#include "production_model.frag.hlsl"
