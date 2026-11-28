// RFC 0019 (lit volumes, QUALITY_ANALYTIC) with RFC 0018's distortion: production_hdr_composite_distort.frag laying the
// analytic media on the displaced scene before its fog.
#define BTBH_DISTORTION 1
#define BTBH_VOLUMES 1
#include "production_hdr_composite.frag.hlsl"
