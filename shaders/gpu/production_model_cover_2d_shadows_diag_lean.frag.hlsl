// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_NO_SHADOWS, BTBH_DIAG_NO_LIGHTS, BTBH_DIAG_NO_SURFACE, BTBH_DIAG_CONST_ARRAYS:
// noshadow, nolights, nosurface and constarrays together: the PBR core alone. Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=lean (btbh_gpu_scene.c).
#define BTBH_DIAG_NO_SHADOWS 1
#define BTBH_DIAG_NO_LIGHTS 1
#define BTBH_DIAG_NO_SURFACE 1
#define BTBH_DIAG_CONST_ARRAYS 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
