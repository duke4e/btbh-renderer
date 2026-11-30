// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_unshadowed.frag with RFC 0022 round 5's
// lean_unshadowed: lean_candidate without any shadow lookup. Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=lean_unshadowed (btbh_gpu_scene.c).
#define BTBH_DIAG_PCF 1
#define BTBH_DIAG_NO_WORLD_DETAIL 1
#define BTBH_DIAG_NO_SURFACE_DETAIL 1
#define BTBH_DIAG_NO_RAIN_WET 1
#define BTBH_DIAG_NO_COVER_APPLY 1
#define BTBH_DIAG_NO_CLOUDS 1
#define BTBH_DIAG_NO_REFRACTION 1
#define BTBH_DIAG_REFRACT_DISCARD 1
#define BTBH_DIAG_LEAN_SURFACES 1
#define BTBH_DIAG_NO_LIGHTS 1
#define BTBH_DIAG_NO_FILL 1
#define BTBH_DIAG_NO_SOFT 1
#define BTBH_DIAG_CONST_ARRAYS 1
#define BTBH_DIAG_NO_PARTICLE_SHADOW 1
#define BTBH_DIAG_SH_L1 1
#define BTBH_DIAG_NO_SPOT_LIGHT 1
#define BTBH_DIAG_NO_SHADOWS 1
#define BTBH_COVER 1
#define BTBH_DIRECTIONAL_SHADOWS 0
#include "production_model.frag.hlsl"
