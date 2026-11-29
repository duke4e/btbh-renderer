// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_FLAT:
// the albedo texture times the vertex colour, nothing else. Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=flat (btbh_gpu_scene.c).
#define BTBH_DIAG_FLAT 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
