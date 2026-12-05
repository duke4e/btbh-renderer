// Lit volumes (RFC 0019 phase 2, since 0.29.0): production_volume_froxel_global_cap.comp for a frame with an
// anchored field (BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT with the window's volume anchor set).
#define BTBH_VOLUME_GLOBAL_CAP 1
#define BTBH_VOLUME_ANCHOR 1
#include "production_volume_froxel.comp.hlsl"
