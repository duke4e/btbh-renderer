// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_COLOR_ONLY, BTBH_DIAG_NO_SHADOWS:
// color_only and noshadow together. Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=color_only_noshadow (btbh_gpu_scene.c).
#define BTBH_DIAG_COLOR_ONLY 1
#define BTBH_DIAG_NO_SHADOWS 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
