#ifndef PRODUCTION_EFFECT_VOLUME_STAGE_HLSLI
#define PRODUCTION_EFFECT_VOLUME_STAGE_HLSLI

// Effect volumes (RFC 0038, since 0.47.0): each effect's stage, the box its proxy maps to (the effect's own units; the originals' stage
// is about 1 across, the floor at y = 0), by BTBHGPUSceneEffectVolumeKind (surface_parameters0.x). The vertex shader
// reads it by the batch's kind, each fragment file by its own (SFX_EFFECT_KIND). The host's box keeps these
// proportions to draw an effect undistorted (btbh_gpu.h lists them).

#define BTBH_EFFECT_VOLUME_INFERNO 0
#define BTBH_EFFECT_VOLUME_STONE_ERUPTION 1
#define BTBH_EFFECT_VOLUME_WATERSPOUT 2
#define BTBH_EFFECT_VOLUME_SLIME_SPLASH 3

float3 btbh_effect_volume_stage_lo(float kind)
{
    const int k = int(kind + 0.5f);
    return k == BTBH_EFFECT_VOLUME_STONE_ERUPTION ? float3(-0.62f, -0.04f, -0.62f)
         : k == BTBH_EFFECT_VOLUME_WATERSPOUT ? float3(-0.48f, -0.07f, -0.48f)
         : k == BTBH_EFFECT_VOLUME_SLIME_SPLASH ? float3(-0.47f, -0.03f, -0.47f)
         : float3(-0.5f, 0.0f, -0.5f);
}

float3 btbh_effect_volume_stage_hi(float kind)
{
    const int k = int(kind + 0.5f);
    return k == BTBH_EFFECT_VOLUME_STONE_ERUPTION ? float3(0.62f, 1.0f, 0.62f)
         : k == BTBH_EFFECT_VOLUME_WATERSPOUT ? float3(0.48f, 0.75f, 0.48f)
         : k == BTBH_EFFECT_VOLUME_SLIME_SPLASH ? float3(0.47f, 0.8f, 0.47f)
         : float3(0.5f, 1.05f, 0.5f);
}

#endif
