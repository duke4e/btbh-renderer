// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_CONST_ARRAYS:
// no constant array left (the soft filter's taps, its blocker search, the SH basis). Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=constarrays (btbh_gpu_scene.c).
#define BTBH_DIAG_CONST_ARRAYS 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
