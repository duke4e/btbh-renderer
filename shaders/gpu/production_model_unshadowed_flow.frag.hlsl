// RFC 0035 (since 0.43.0): production_model_unshadowed.frag with the water flow (BTBH_WATER_FLOW), which a batch with a
// water_flow (BTBHGPUSceneWaterFlow) draws with outside a lean frame where its frame picks
// production_model_unshadowed.frag.
#define BTBH_DIRECTIONAL_SHADOWS 0
#define BTBH_WATER_FLOW 1
#include "production_model.frag.hlsl"
