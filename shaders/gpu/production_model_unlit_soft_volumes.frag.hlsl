// 0.27.1: the fast unlit shader with the soft fade (BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE) and the media in front of it
// at its own depth (BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES on a frame with volumes): the fade first, then the volumes.
// The scene's distance after the volumes' textures (t8), the fade's block after VolumeIn (b3).
#define BTBH_IN_VOLUMES 1
#define BTBH_SOFT_FADE 1
#include "production_model_unlit.frag.hlsl"
