// DIAGNOSTIC Round 8 (BTBH_GPU_DIAG_UPSCALE=taau_mv, branch diag/phone-upscale-round8; not a release shader):
// production_taau_resolve.comp reprojecting through FSR 3's motion vectors (the opaque pass's sixth colour target) at
// the nearest depth's texel, instead of the depth and the previous view-projection.
#define BTBH_TAAU_MOTION_VECTORS 1
#include "production_taau_resolve.comp.hlsl"
