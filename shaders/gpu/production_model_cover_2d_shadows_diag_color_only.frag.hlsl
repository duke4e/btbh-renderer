// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_COLOR_ONLY:
// the full shading with SV_Target0 the only output declared. Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=color_only (btbh_gpu_scene.c).
#define BTBH_DIAG_COLOR_ONLY 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
