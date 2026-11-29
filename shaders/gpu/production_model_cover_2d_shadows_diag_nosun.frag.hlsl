// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_NO_SUN:
// the sun's tent filter (Low's) lit, the soft filter, fill and spot kept. Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=nosun (btbh_gpu_scene.c).
#define BTBH_DIAG_NO_SUN 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
