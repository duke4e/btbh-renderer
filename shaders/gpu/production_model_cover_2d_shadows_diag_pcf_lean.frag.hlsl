// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with BTBH_DIAG_PCF, BTBH_DIAG_NO_SURFACE, BTBH_DIAG_NO_LIGHTS, BTBH_DIAG_NO_SPOT, BTBH_DIAG_NO_FILL, BTBH_DIAG_NO_SOFT, BTBH_DIAG_CONST_ARRAYS, BTBH_DIAG_NO_PARTICLE_SHADOW:
// lean's cuts exactly, with the sun's shadow back as pcf. Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=pcf_lean (btbh_gpu_scene.c).
#define BTBH_DIAG_PCF 1
#define BTBH_DIAG_NO_SURFACE 1
#define BTBH_DIAG_NO_LIGHTS 1
#define BTBH_DIAG_NO_SPOT 1
#define BTBH_DIAG_NO_FILL 1
#define BTBH_DIAG_NO_SOFT 1
#define BTBH_DIAG_CONST_ARRAYS 1
#define BTBH_DIAG_NO_PARTICLE_SHADOW 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
