// RFC 0019: the fast unlit shader taking the media in front of it at its own depth, by its blend
// (BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES on a frame with volumes).
#define BTBH_IN_VOLUMES 1
#include "production_model_unlit.frag.hlsl"
