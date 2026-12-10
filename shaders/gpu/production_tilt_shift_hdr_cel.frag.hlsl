// RFC 0036 (since 0.44.0, decision 19): production_tilt_shift_hdr.frag with the cel look's grading (BTBH_CEL), which
// a frame whose look grades (GRADE, a word not 0) draws with in its place; every other frame draws
// production_tilt_shift_hdr.frag, 0.43.0's to the byte.
#define BTBH_HDR_OUTPUT 1
#define BTBH_CEL 1
#include "production_tilt_shift.frag.hlsl"
