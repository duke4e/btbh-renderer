// Lit volumes (RFC 0030, since 0.33.0): production_volume_froxel_global_cap_anchor_churn.comp for a frame with a
// field's share of the lamps (btbh_gpu_window_scene_set_volume_lights) or a clearing's share
// (BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE) and a churn or an anchor to read.
#define BTBH_VOLUME_GLOBAL_CAP 1
#define BTBH_VOLUME_ANCHOR 1
#define BTBH_VOLUME_CHURN 1
#define BTBH_VOLUME_SHARES 1
#include "production_volume_froxel.comp.hlsl"
