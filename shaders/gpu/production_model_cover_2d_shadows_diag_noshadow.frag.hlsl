// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_NO_SHADOWS:
// every shadow lookup lit (1), none sampled. Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=noshadow (btbh_gpu_scene.c).
#define BTBH_DIAG_NO_SHADOWS 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
