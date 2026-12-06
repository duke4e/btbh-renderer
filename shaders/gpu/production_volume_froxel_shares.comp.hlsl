// Lit volumes (RFC 0030, since 0.33.0): production_volume_froxel.comp for a frame with a field's share of the lamps
// (btbh_gpu_window_scene_set_volume_lights) or a clearing's share (BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE), and neither a
// churn nor an anchor to read: the base pass's slots and block, without the anchor's and the churn's code.
#define BTBH_VOLUME_SHARES 1
#include "production_volume_froxel.comp.hlsl"
