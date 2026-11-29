// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_PCF:
// the sun's tent through the comparison sampler, 2x2 (3x3 past 2 texels) bilinear comparison taps. Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=pcf (btbh_gpu_scene.c).
#define BTBH_DIAG_PCF 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
