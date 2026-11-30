// DIAGNOSTIC (branch diag/adreno-main-pass, not for release): production_model_cover_2d_shadows.frag with RFC 0022 round 5's
// lean_spot: lean_candidate with the kaiju's own map through 2x2 comparison taps (the fill's slot), as the sun's occluder share without the reach gather. Drawn in its place with BTBH_GPU_DIAG_MODEL_FS=lean_spot (btbh_gpu_scene.c).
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
#define BTBH_DIAG_PCF_SPOT 1
#define BTBH_DIAG_LEAN_SPOT_SHARE 1
#define BTBH_COVER 1
#define BTBH_OMNI_SHADOWS 0
#include "production_model.frag.hlsl"
