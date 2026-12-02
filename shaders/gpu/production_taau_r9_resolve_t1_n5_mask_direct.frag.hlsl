// DIAGNOSTIC Round 9b (BTBH_GPU_DIAG_TAAU with BTBH_GPU_DIAG_UPSCALE=taau_depth, branch diag/phone-upscale-round9;
// not a release shader): the resolve with history_taps=1, neighbours=5, pass=fragment, moving=mask or silhouette, output=direct: the history and the frame's composite at once (either history format) (production_taau_r9.hlsli).
#define TAAU_FRAGMENT 1
#define TAAU_TAPS 1
#define TAAU_NEIGHBOURS 5
#define TAAU_MOVING 2
#define TAAU_DIRECT 1
#include "production_taau_r9.hlsli"
