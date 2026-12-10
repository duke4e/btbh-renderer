// RFC 0036 (since 0.44.0, decision 19): production_hbao_resolve.frag with the cel look's AO steps (BTBH_CEL), which
// a frame whose look has AO_STEPS draws with in its place; every other frame draws production_hbao_resolve.frag,
// 0.43.0's to the byte.
#define BTBH_CEL 1
#include "production_hbao_resolve.frag.hlsl"
