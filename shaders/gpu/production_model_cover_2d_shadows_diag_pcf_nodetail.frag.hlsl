// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_PCF, BTBH_DIAG_NO_SURFACE_DETAIL:
// pcf without the procedural surface detail (apply_surface_detail). Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=pcf_nodetail (btbh_gpu_scene.c).
#define BTBH_DIAG_PCF 1
#define BTBH_DIAG_NO_SURFACE_DETAIL 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
