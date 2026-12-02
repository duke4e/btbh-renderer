// DIAGNOSTIC Round 9 (BTBH_GPU_DIAG_TAAU with BTBH_GPU_DIAG_UPSCALE=taau_depth, branch diag/phone-upscale-round9;
// not a release shader): the resolve with history=rgba16f, history_taps=1, neighbours=5, pass=compute, moving=velocity (production_taau_r9.hlsli).
#define TAAU_RGBA8 0
#define TAAU_TAPS 1
#define TAAU_NEIGHBOURS 5
#define TAAU_MOVING 1
#include "production_taau_r9.hlsli"
