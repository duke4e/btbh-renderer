// The phone TAAU's resolve (since 0.27.0, BTBH_GPU_SCENE_TAAU_MOVING_BOXES) with the moving draws' screen boxes in its
// block, no silhouette pass: inside a box, at its depths, the history is dropped (production_taau.hlsli).
#define TAAU_MOVING 3
#include "production_taau.hlsli"
