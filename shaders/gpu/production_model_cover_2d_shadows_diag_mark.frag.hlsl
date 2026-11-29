// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_MARK_TENT:
// today's shader with the sun's tent tinting what it shades. Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=mark (btbh_gpu_scene.c).
#define BTBH_DIAG_MARK_TENT 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
