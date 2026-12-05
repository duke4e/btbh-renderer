// Lit volumes (RFC 0019 phase 2, since 0.29.0): production_volume_analytic.frag for a frame with an anchored field
// (BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT with the window's volume anchor set): its fields read on the heightfield.
#define BTBH_VOLUME_ANCHOR 1
#include "production_volume_analytic.frag.hlsl"
