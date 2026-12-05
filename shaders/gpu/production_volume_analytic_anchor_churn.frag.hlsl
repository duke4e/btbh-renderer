// Lit volumes (RFC 0029, since 0.32.0): production_volume_analytic_anchor.frag for a frame with a churning ALONG_VIEW
// field or an anchored slab along the view (btbh_gpu_window_scene_set_volume_churn,
// BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB).
#define BTBH_VOLUME_ANCHOR 1
#define BTBH_VOLUME_CHURN 1
#include "production_volume_analytic.frag.hlsl"
