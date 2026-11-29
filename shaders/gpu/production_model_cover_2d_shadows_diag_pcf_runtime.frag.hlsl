// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_PCF_RUNTIME:
// today's tent and the PCF tent both compiled in, the PCF one taken when the frame's word asks (pcf_runtime sets it, pcf_runtime_off doesn't). Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=pcf_runtime (btbh_gpu_scene.c).
#define BTBH_DIAG_PCF_RUNTIME 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
