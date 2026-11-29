// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_PCF, BTBH_DIAG_NO_SURFACE_VARIANTS:
// pcf without the surface variants (apply_surface). Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=pcf_novariants (btbh_gpu_scene.c).
#define BTBH_DIAG_PCF 1
#define BTBH_DIAG_NO_SURFACE_VARIANTS 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
