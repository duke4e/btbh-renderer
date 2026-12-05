// Lit volumes (RFC 0029, since 0.32.0): production_volume_froxel_global_cap_anchor.comp for a frame with a churning
// field or volume, or an anchored slab (btbh_gpu_window_scene_set_volume_churn, BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB).
#define BTBH_VOLUME_GLOBAL_CAP 1
#define BTBH_VOLUME_ANCHOR 1
#define BTBH_VOLUME_CHURN 1
#include "production_volume_froxel.comp.hlsl"
