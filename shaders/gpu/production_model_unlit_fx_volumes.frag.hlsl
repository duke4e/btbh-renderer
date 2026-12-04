// RFC 0026 (since 0.28.0): an FX card taking the media in front of it (BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES on a frame
// with volumes): BTBH_FX and BTBH_IN_VOLUMES, as production_model_unlit_volumes.frag.
#define BTBH_FX 1
#define BTBH_IN_VOLUMES 1
#include "production_model_unlit.frag.hlsl"
