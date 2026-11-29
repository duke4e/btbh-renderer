// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_PCF_RUNTIME, BTBH_DIAG_MARK_TENT:
// pcf_runtime with the sun's tent tinting what it shades (pcf_runtime_off_mark: the word 0, the tent runs, tinted; pcf_runtime_mark: the word 1, PCF, no tint). Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=pcf_runtime_mark (btbh_gpu_scene.c).
#define BTBH_DIAG_PCF_RUNTIME 1
#define BTBH_DIAG_MARK_TENT 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
