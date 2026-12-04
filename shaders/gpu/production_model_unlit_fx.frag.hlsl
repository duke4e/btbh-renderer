// RFC 0026 (since 0.28.0): an FX card (BTBH_GPU_SCENE_SURFACE_FX_CARD), the fast unlit shader with BTBH_FX: the ramp in
// the emission's place (t1), the card's block after the dig mask's (b1), the card's colour in place of the albedo's and
// the emission's (production_fx_card.hlsli).
#define BTBH_FX 1
#include "production_model_unlit.frag.hlsl"
