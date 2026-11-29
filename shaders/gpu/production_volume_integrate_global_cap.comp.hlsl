// Lit volumes (RFC 0019, since 0.20.0): production_volume_integrate.comp for a global medium with its own cap
// (BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL), which caps the global medium's opacity alone along each column.
#define BTBH_VOLUME_GLOBAL_CAP 1
#include "production_volume_integrate.comp.hlsl"
