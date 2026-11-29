// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_PCF, BTBH_DIAG_NO_COVER_APPLY:
// pcf without the cover (only the cover variant differs from pcf). Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=pcf_nocover (btbh_gpu_scene.c).
#define BTBH_DIAG_PCF 1
#define BTBH_DIAG_NO_COVER_APPLY 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
