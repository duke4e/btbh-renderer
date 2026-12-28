/* Lit volumes (RFC 0019 phase 1) without a GPU: the public structs' layout, the setter's refusals of the numbers
 * (btbh_volume_check; the textures' kind is the GPU smoke's), and the CPU reference the shaders follow
 * (btbh_gpu_volumes.h): the slices and their inverse, the noise, the shapes and the records' inverse frames, the froxel
 * boxes, a uniform medium's integration against its closed form, the analytic tier's integrals against quadrature and
 * against the grid's integration of the same medium, the opacity cap, halves; what shows, from which the present tells
 * an empty frame (0.19.1); the global medium's own cap, its model and its parity with the composite's capped fog
 * (0.20.0). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_volumes.h"

#include <assert.h>
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(BTBH_GPU_SCENE_HAS_VOLUMES)
#error "BTBH_GPU_SCENE_HAS_VOLUMES"
#endif
#if !defined(BTBH_GPU_SCENE_HAS_VOLUME_FALLBACK_EMPTY)
#error "BTBH_GPU_SCENE_HAS_VOLUME_FALLBACK_EMPTY"
#endif
#if !defined(BTBH_GPU_SCENE_HAS_VOLUME_HAZE)
#error "BTBH_GPU_SCENE_HAS_VOLUME_HAZE"
#endif
_Static_assert(BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES == 8 && BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT == 16,
    "the volumes' prewarm flag and the field's height flag (0.19.1)");
_Static_assert(BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY == 4, "the empty frame's fallback reason (0.19.1)");
#if !defined(BTBH_GPU_SCENE_HAS_VOLUME_GLOBAL_CAP)
#error "BTBH_GPU_SCENE_HAS_VOLUME_GLOBAL_CAP"
#endif
_Static_assert(BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL == 16, "the global medium's own cap (0.20.0)");
#if !defined(BTBH_GPU_SCENE_HAS_VOLUME_PREWARM_SHARES)
#error "BTBH_GPU_SCENE_HAS_VOLUME_PREWARM_SHARES"
#endif
_Static_assert(BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES == 64, "the shares twin's prewarm (0.34.0, RFC 0030 phase 1b)");
_Static_assert((BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES & (BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL |
    BTBH_GPU_SCENE_VOLUMES_GLOBAL_UNLIT | BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES |
    BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL | BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS)) == 0,
    "PREWARM_SHARES shares no bit with the other volumes flags");
/* (The look-alikes: a volume's CLEARS_SHARE, BTBHGPUSceneVolume.flags, has the setting's PREWARM_SHARES value. On the
   setting's flags that value was refused through 0.33.0 and is the prewarm bit since 0.34.0, taken without a word.) */
_Static_assert((unsigned)BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE == (unsigned)BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES,
    "a volume's CLEARS_SHARE and the setting's PREWARM_SHARES are both 64: set each on its own struct");

_Static_assert(sizeof(BTBHGPUSceneVolume) == 128u, "BTBHGPUSceneVolume is 128 bytes");
_Static_assert(offsetof(BTBHGPUSceneVolume, center) == 0u, "center");
_Static_assert(offsetof(BTBHGPUSceneVolume, density) == 12u, "density");
_Static_assert(offsetof(BTBHGPUSceneVolume, axis_x) == 16u, "axis_x");
_Static_assert(offsetof(BTBHGPUSceneVolume, edge_softness) == 28u, "edge_softness");
_Static_assert(offsetof(BTBHGPUSceneVolume, axis_y) == 32u, "axis_y");
_Static_assert(offsetof(BTBHGPUSceneVolume, noise_strength) == 44u, "noise_strength");
_Static_assert(offsetof(BTBHGPUSceneVolume, axis_z) == 48u, "axis_z");
_Static_assert(offsetof(BTBHGPUSceneVolume, noise_frequency) == 60u, "noise_frequency");
_Static_assert(offsetof(BTBHGPUSceneVolume, albedo) == 64u, "albedo");
_Static_assert(offsetof(BTBHGPUSceneVolume, phase_g) == 76u, "phase_g");
_Static_assert(offsetof(BTBHGPUSceneVolume, emission) == 80u, "emission");
_Static_assert(offsetof(BTBHGPUSceneVolume, emission_falloff) == 92u, "emission_falloff");
_Static_assert(offsetof(BTBHGPUSceneVolume, noise_offset) == 96u, "noise_offset");
_Static_assert(offsetof(BTBHGPUSceneVolume, light_scale) == 108u, "light_scale");
_Static_assert(offsetof(BTBHGPUSceneVolume, shape) == 112u, "shape");
_Static_assert(offsetof(BTBHGPUSceneVolume, flags) == 113u, "flags");
_Static_assert(offsetof(BTBHGPUSceneVolume, reserved16) == 114u, "reserved16");
_Static_assert(offsetof(BTBHGPUSceneVolume, source) == 116u, "source");
_Static_assert(offsetof(BTBHGPUSceneVolume, reserved) == 120u, "reserved");
#if UINTPTR_MAX == 0xffffffffffffffffu
_Static_assert(sizeof(BTBHGPUSceneVolumeField) == 112u, "BTBHGPUSceneVolumeField is 112 bytes on 64-bit");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, texture) == 0u, "texture");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, previous_texture) == 8u, "previous_texture");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, world_rect) == 16u, "world_rect");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, bottom) == 32u, "bottom");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, top) == 36u, "top");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, top_softness) == 40u, "top_softness");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, density) == 44u, "density");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, profile_exponent) == 48u, "profile_exponent");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, albedo) == 52u, "albedo");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, phase_g) == 64u, "phase_g");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, emission) == 68u, "emission");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, anchor_height) == 80u, "anchor_height");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, noise_offset) == 84u, "noise_offset");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, noise_strength) == 96u, "noise_strength");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, noise_frequency) == 100u, "noise_frequency");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, write_blend) == 104u, "write_blend");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, channel) == 108u, "channel");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, flags) == 109u, "flags");
_Static_assert(offsetof(BTBHGPUSceneVolumeField, light_scale_256) == 110u, "light_scale_256 (0.19.1)");
_Static_assert(sizeof(BTBHGPUSceneVolumes) == 328u, "BTBHGPUSceneVolumes is 328 bytes on 64-bit");
_Static_assert(offsetof(BTBHGPUSceneVolumes, quality) == 0u, "quality");
_Static_assert(offsetof(BTBHGPUSceneVolumes, flags) == 1u, "flags");
_Static_assert(offsetof(BTBHGPUSceneVolumes, grid_width) == 2u, "grid_width");
_Static_assert(offsetof(BTBHGPUSceneVolumes, grid_depth) == 4u, "grid_depth");
_Static_assert(offsetof(BTBHGPUSceneVolumes, global_start) == 6u, "global_start (0.19.1)");
_Static_assert(offsetof(BTBHGPUSceneVolumes, global_ramp) == 7u, "global_ramp (0.19.1)");
_Static_assert(offsetof(BTBHGPUSceneVolumes, near_distance) == 8u, "near_distance");
_Static_assert(offsetof(BTBHGPUSceneVolumes, far_distance) == 12u, "far_distance");
_Static_assert(offsetof(BTBHGPUSceneVolumes, slice_curve) == 16u, "slice_curve");
_Static_assert(offsetof(BTBHGPUSceneVolumes, temporal_blend) == 20u, "temporal_blend");
_Static_assert(offsetof(BTBHGPUSceneVolumes, maximum_opacity) == 24u, "maximum_opacity");
_Static_assert(offsetof(BTBHGPUSceneVolumes, reactive_scale) == 28u, "reactive_scale");
_Static_assert(offsetof(BTBHGPUSceneVolumes, global_albedo) == 32u, "global_albedo");
_Static_assert(offsetof(BTBHGPUSceneVolumes, global_density) == 44u, "global_density");
_Static_assert(offsetof(BTBHGPUSceneVolumes, global_emission) == 48u, "global_emission");
_Static_assert(offsetof(BTBHGPUSceneVolumes, global_phase_g) == 60u, "global_phase_g");
_Static_assert(offsetof(BTBHGPUSceneVolumes, height_density) == 64u, "height_density");
_Static_assert(offsetof(BTBHGPUSceneVolumes, height_base) == 68u, "height_base");
_Static_assert(offsetof(BTBHGPUSceneVolumes, height_falloff) == 72u, "height_falloff");
_Static_assert(offsetof(BTBHGPUSceneVolumes, sky_scale) == 76u, "sky_scale");
_Static_assert(offsetof(BTBHGPUSceneVolumes, local_light_scale) == 80u, "local_light_scale");
_Static_assert(offsetof(BTBHGPUSceneVolumes, cascade_scale) == 84u, "cascade_scale");
_Static_assert(offsetof(BTBHGPUSceneVolumes, cascade_height) == 88u, "cascade_height");
_Static_assert(offsetof(BTBHGPUSceneVolumes, volume_count) == 92u, "volume_count");
_Static_assert(offsetof(BTBHGPUSceneVolumes, volumes) == 96u, "volumes");
_Static_assert(offsetof(BTBHGPUSceneVolumes, fields) == 104u, "fields");
#endif
_Static_assert(sizeof(BTBHGPUSceneVolumeReport) == 32u, "BTBHGPUSceneVolumeReport is 32 bytes");
_Static_assert(offsetof(BTBHGPUSceneVolumeReport, quality) == 0u, "quality");
_Static_assert(offsetof(BTBHGPUSceneVolumeReport, fallback_reason) == 1u, "fallback_reason");
_Static_assert(offsetof(BTBHGPUSceneVolumeReport, grid_width) == 2u, "grid_width");
_Static_assert(offsetof(BTBHGPUSceneVolumeReport, grid_height) == 4u, "grid_height");
_Static_assert(offsetof(BTBHGPUSceneVolumeReport, grid_depth) == 6u, "grid_depth");
_Static_assert(offsetof(BTBHGPUSceneVolumeReport, view_count) == 8u, "view_count");
_Static_assert(offsetof(BTBHGPUSceneVolumeReport, volumes_drawn) == 12u, "volumes_drawn");
_Static_assert(offsetof(BTBHGPUSceneVolumeReport, volumes_culled) == 16u, "volumes_culled");
_Static_assert(offsetof(BTBHGPUSceneVolumeReport, history_reset) == 20u, "history_reset");
_Static_assert(offsetof(BTBHGPUSceneVolumeReport, cpu_encode_milliseconds) == 24u, "cpu_encode_milliseconds");
_Static_assert(sizeof(BTBHVolumeRecord) == 128u, "a record is eight float4");
_Static_assert(sizeof(BTBHVolumeFroxelUniforms) == 3056u, "the froxel block");
/* (RFC 0019's second pass: the owner rule in the apply's and the analytic tier's blocks, the IN_VOLUMES block.) */
_Static_assert(sizeof(BTBHVolumeApplyUniforms) == 144u, "the apply block");
_Static_assert(sizeof(BTBHVolumeAnalyticUniforms) == 480u, "the analytic block");
_Static_assert(offsetof(BTBHVolumeAnalyticUniforms, owner_first) == 448u, "the analytic block's owner");
_Static_assert(sizeof(BTBHVolumeInUniforms) == 528u, "the IN_VOLUMES block");
_Static_assert(offsetof(BTBHVolumeInUniforms, analytic) == 48u, "the IN_VOLUMES block's analytic media");

static BTBHGPUSceneVolume volume_default(void) {
    BTBHGPUSceneVolume volume;
    memset(&volume, 0, sizeof(volume));
    volume.density = 1.0f;
    volume.axis_x[0] = 1.0f;
    volume.axis_y[1] = 1.0f;
    volume.axis_z[2] = 1.0f;
    volume.albedo[0] = 0.5f;
    volume.albedo[1] = 0.5f;
    volume.albedo[2] = 0.5f;
    return volume;
}

static BTBHGPUSceneVolumes volumes_default(BTBHGPUSceneVolume *list, uint32_t count) {
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    volumes.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    volumes.near_distance = 1.0f;
    volumes.far_distance = 50.0f;
    volumes.volumes = list;
    volumes.volume_count = count;
    return volumes;
}

static int refusals = 0;

/* The setting must be refused with a message holding `expected`. */
static void expect_refused(const BTBHGPUSceneVolumes *volumes, const char *expected) {
    char message[256];
    message[0] = '\0';
    const bool ok = btbh_volume_check(volumes, message, sizeof(message));
    if (ok || strstr(message, expected) == NULL) {
        fprintf(stderr, "expected a refusal naming \"%s\", got %s \"%s\"\n", expected, ok ? "acceptance" : "refusal",
            message);
        assert(false);
    }
    refusals += 1;
}

static void check_refusals(void) {
    BTBHGPUSceneVolume list[2] = {volume_default(), volume_default()};
    BTBHGPUSceneVolumes base = volumes_default(list, 2u);
    char message[256];
    assert(btbh_volume_check(&base, message, sizeof(message)));
    /* A zeroed setting is OFF and accepted (no far needed). */
    BTBHGPUSceneVolumes zero;
    memset(&zero, 0, sizeof(zero));
    assert(btbh_volume_check(&zero, message, sizeof(message)));
    BTBHGPUSceneVolumes v;
#define REFUSE(statement, expected) \
    do { \
        v = base; \
        BTBHGPUSceneVolume l[2] = {list[0], list[1]}; \
        v.volumes = l; \
        statement; \
        expect_refused(&v, expected); \
    } while (0)
    REFUSE(v.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_COUNT, "quality is unknown");
    /* (0.20.0: bit 4 is BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL; bit 2, the first 0.19.0 build's composite fold,
       stays refused, alone or with the known ones (since 0.33.0 bit 5 is ANALYTIC_SLABS, since 0.34.0 bit 6
       PREWARM_SHARES, since 0.51.0 bit 7 THIN_LAYERS).) */
    REFUSE(v.flags = 0x04u, "flags has an unknown bit");
    REFUSE(v.flags = 0x04u | BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL, "flags has an unknown bit");
    REFUSE(v.flags = 0x04u | BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS, "flags has an unknown bit");
    REFUSE(v.flags = 0x04u | BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS, "flags has an unknown bit");
    REFUSE(v.flags = 0x04u | BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES, "flags has an unknown bit");
    REFUSE(v.grid_width = 8u, "grid_width");
    REFUSE(v.grid_width = 300u, "grid_width");
    REFUSE(v.grid_depth = 4u, "grid_depth");
    REFUSE(v.grid_depth = 200u, "grid_depth");
    REFUSE(v.near_distance = -1.0f, "near_distance is below 0");
    REFUSE(v.far_distance = 1.0f, "far_distance is not above near_distance");
    REFUSE(v.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC; v.far_distance = 0.0f, "far_distance");
    REFUSE(v.far_distance = NAN, "far_distance is not finite");
    REFUSE(v.slice_curve = 1.5f, "slice_curve");
    REFUSE(v.temporal_blend = -0.1f, "temporal_blend");
    REFUSE(v.maximum_opacity = 2.0f, "maximum_opacity");
    REFUSE(v.reactive_scale = -1.0f, "reactive_scale");
    REFUSE(v.global_albedo[1] = 1.5f, "global_albedo");
    REFUSE(v.global_density = -0.5f, "global_density");
    REFUSE(v.global_emission[2] = -1.0f, "global_emission");
    REFUSE(v.global_phase_g = 0.99f, "global_phase_g");
    REFUSE(v.height_density = 1.0f, "height_falloff is not above 0");
    REFUSE(v.height_density = -1.0f, "height_density is below 0");
    REFUSE(v.height_falloff = -1.0f, "height_falloff is below 0");
    REFUSE(v.sky_scale = -1.0f, "sky_scale");
    REFUSE(v.local_light_scale = -1.0f, "local_light_scale");
    REFUSE(v.cascade_scale = -1.0f, "cascade_scale");
    REFUSE(v.cascade_height = INFINITY, "cascade_height is not finite");
    REFUSE(v.volume_count = BTBH_GPU_SCENE_MAX_VOLUMES + 1u, "volume_count");
    REFUSE(v.volumes = NULL, "volumes is NULL");
    REFUSE(l[1].shape = BTBH_GPU_SCENE_VOLUME_SHAPE_COUNT, "Volume 1: shape is unknown");
    /* (Since 0.32.0 0x20 is BTBH_GPU_SCENE_VOLUME_CHURN; since 0.33.0 0x40 is CLEARS_SHARE, with CLEARS only and a
       density of 1 at most; 0x80 stays refused.) */
    REFUSE(l[0].flags = 0x40u, "Volume 0: flags has CLEARS_SHARE without CLEARS");
    REFUSE(l[0].flags = BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE | BTBH_GPU_SCENE_VOLUME_CHURN,
        "Volume 0: flags has CLEARS_SHARE without CLEARS");
    REFUSE(l[1].flags = BTBH_GPU_SCENE_VOLUME_CLEARS | BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE; l[1].density = 1.01f,
        "Volume 1: density is above 1 with CLEARS_SHARE");
    REFUSE(l[1].flags = 0x80u | BTBH_GPU_SCENE_VOLUME_CHURN, "Volume 1: flags has an unknown bit");
    REFUSE(l[1].flags = 0x80u | BTBH_GPU_SCENE_VOLUME_CLEARS | BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE,
        "Volume 1: flags has an unknown bit");
    REFUSE(l[0].reserved16 = 2u, "Volume 0: reserved is not 0");
    REFUSE(l[0].reserved[1] = 2u, "Volume 0: reserved is not 0");
    REFUSE(l[0].source = 1u, "Volume 0: source is not 0");
    REFUSE(l[0].density = -1.0f, "Volume 0: density is below 0");
    REFUSE(l[0].edge_softness = 1.5f, "edge_softness");
    REFUSE(l[0].noise_strength = -0.5f, "noise_strength");
    REFUSE(l[0].noise_frequency = -0.5f, "noise_frequency");
    REFUSE(l[0].albedo[2] = 1.01f, "Volume 0: albedo");
    REFUSE(l[0].phase_g = -0.96f, "phase_g");
    REFUSE(l[0].emission[0] = -0.1f, "Volume 0: emission is below 0");
    REFUSE(l[0].emission_falloff = 2.0f, "emission_falloff");
    REFUSE(l[0].light_scale = -2.0f, "light_scale");
    REFUSE(l[0].center[1] = NAN, "Volume 0: center[1] is not finite");
    REFUSE(l[0].axis_z[2] = 0.0f, "Volume 0: its half-axes don't span space");
    REFUSE(l[0].axis_y[0] = 1.0f; l[0].axis_y[1] = 0.0f, "half-axes don't span space");
    REFUSE(l[0].density = 0.0f; l[0].flags = BTBH_GPU_SCENE_VOLUME_CLEARS; l[0].axis_x[0] = 0.0f, "span space");
    /* (Since 0.33.0 also a CLEARS_SHARE clearing at 0, which isn't counted: CLEARS checks its axes whatever its
       density, review 1.) */
    REFUSE(l[0].density = 0.0f; l[0].flags = BTBH_GPU_SCENE_VOLUME_CLEARS | BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE;
        l[0].axis_y[1] = 0.0f, "Volume 0: its half-axes don't span space");
    REFUSE(v.fields[0].density = 1.0f, "Volume field 0: top is not above bottom");
    REFUSE(v.fields[1].density = 1.0f; v.fields[1].top = 1.0f; v.fields[1].world_rect[2] = 1.0f, "Volume field 1: world_rect");
    REFUSE(v.fields[0].channel = 4u, "channel is above 3");
    /* (0x20 is ANCHOR_LIFT since 0.29.0: refused without ALONG_VIEW; 0x40 is ANCHOR_SLAB since 0.32.0, accepted in
       every combination; 0x80 is the first unknown bit.) */
    REFUSE(v.fields[0].flags = 0x20u, "Volume field 0: flags has ANCHOR_LIFT without ALONG_VIEW");
    REFUSE(v.fields[0].flags = 0x80u, "Volume field 0: flags has an unknown bit");
    REFUSE(v.fields[1].flags = 0x80u | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB, "Volume field 1: flags has an unknown bit");
    REFUSE(v.fields[0].previous_texture = (BTBHGPUTexture *)&v, "previous_texture is set without a texture");
    REFUSE(v.fields[0].density = -1.0f, "Volume field 0: density is below 0");
    REFUSE(v.fields[0].top_softness = -1.0f, "top_softness");
    REFUSE(v.fields[0].profile_exponent = 9.0f, "profile_exponent");
    REFUSE(v.fields[0].albedo[0] = 2.0f, "Volume field 0: albedo");
    REFUSE(v.fields[0].phase_g = 1.0f, "Volume field 0: phase_g");
    REFUSE(v.fields[0].emission[1] = -1.0f, "Volume field 0: emission");
    REFUSE(v.fields[0].noise_strength = 2.0f, "Volume field 0: noise_strength");
    REFUSE(v.fields[0].noise_frequency = -1.0f, "Volume field 0: noise_frequency");
    REFUSE(v.fields[0].write_blend = 1.5f, "write_blend");
    REFUSE(v.fields[1].anchor_height = NAN, "Volume field 1: anchor_height is not finite");
#undef REFUSE
    /* Accepted: a zero volume (skipped), a textureless field everywhere, a CLEARS volume with no density, the phase 2/3
       flags. */
    v = base;
    BTBHGPUSceneVolume accepted[3] = {volume_default(), volume_default(), volume_default()};
    memset(&accepted[0], 0, sizeof(accepted[0]));
    accepted[1].density = 0.0f;
    accepted[1].flags = BTBH_GPU_SCENE_VOLUME_CLEARS | BTBH_GPU_SCENE_VOLUME_SUN_SHADOW | BTBH_GPU_SCENE_VOLUME_HERO;
    v.volumes = accepted;
    v.volume_count = 3u;
    v.fields[0].density = 0.5f;
    v.fields[0].top = 2.0f;
    v.cascade_scale = 1.0f;
    assert(btbh_volume_check(&v, message, sizeof(message)));
    /* (Since 0.33.0: ANALYTIC_SLABS at every quality; CLEARS_SHARE with CLEARS at densities 0 and 1. Since 0.34.0
       PREWARM_SHARES at every quality, alone and with every other known bit: bits 0 to 6 but 2.) */
    for (uint8_t quality = 0u; quality < (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_COUNT; ++quality) {
        BTBHGPUSceneVolumes slabs = v;
        slabs.quality = quality;
        slabs.flags = BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS | BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL |
            BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL;
        assert(btbh_volume_check(&slabs, message, sizeof(message)));
        slabs.flags = BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES;
        assert(btbh_volume_check(&slabs, message, sizeof(message)));
        slabs.flags = 0x7bu;
        assert(btbh_volume_check(&slabs, message, sizeof(message)));
    }
    accepted[1].flags = BTBH_GPU_SCENE_VOLUME_CLEARS | BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE | BTBH_GPU_SCENE_VOLUME_CHURN;
    assert(btbh_volume_check(&v, message, sizeof(message)));
    accepted[1].density = 1.0f;
    assert(btbh_volume_check(&v, message, sizeof(message)));
    /* The setter: a NULL window. */
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_volumes(NULL, &base, &report) == BTBH_GPU_INVALID_ARGUMENT);
    assert(report.result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, "NULL") != NULL);
    BTBHGPUSceneVolumeReport volume_report;
    assert(btbh_gpu_window_scene_volume_report(NULL, &volume_report) == BTBH_GPU_INVALID_ARGUMENT);
    printf("refusals: %d, each naming its field\n", refusals);
}

static void check_slices(void) {
    for (int curve_step = 0; curve_step <= 4; ++curve_step) {
        const float curve = (float)curve_step * 0.25f;
        const float depth[4] = {0.5f, 80.0f, btbh_volume_curve(0.5f, 80.0f, curve), 0.0f};
        assert(fabsf(btbh_volume_depth_at(depth, 0.0f) - 0.5f) < 1.0e-5f);
        assert(fabsf(btbh_volume_depth_at(depth, 1.0f) - 80.0f) < 1.0e-3f);
        float last = 0.0f;
        for (int step = 0; step <= 64; ++step) {
            const float s = (float)step / 64.0f;
            const float z = btbh_volume_depth_at(depth, s);
            assert(z >= last);
            last = z;
            assert(fabsf(btbh_volume_slice_of(depth, z) - s) < 2.0e-5f);
        }
    }
    /* Curve 1 is exactly exponential: near * (far / near)^s. */
    const float depth[4] = {0.5f, 80.0f, btbh_volume_curve(0.5f, 80.0f, 1.0f), 0.0f};
    assert(fabsf(btbh_volume_depth_at(depth, 0.5f) - 0.5f * sqrtf(160.0f)) < 1.0e-3f);
    /* The grid's sizes per quality, the rows by the aspect. */
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    uint32_t grid[3];
    btbh_volume_grid_size(&volumes, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, 960u, 600u, grid);
    assert(grid[0] == 64u && grid[1] == 40u && grid[2] == 32u);
    btbh_volume_grid_size(&volumes, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM, 1920u, 1080u, grid);
    assert(grid[0] == 96u && grid[1] == 54u && grid[2] == 48u);
    btbh_volume_grid_size(&volumes, BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH, 3840u, 2160u, grid);
    assert(grid[0] == 160u && grid[1] == 90u && grid[2] == 64u);
    btbh_volume_grid_size(&volumes, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, 3840u, 2160u, grid);
    assert(grid[0] == 0u && grid[1] == 0u && grid[2] == 0u);
    volumes.grid_width = 16u;
    volumes.grid_depth = 8u;
    btbh_volume_grid_size(&volumes, BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH, 3840u, 400u, grid);
    assert(grid[0] == 16u && grid[1] == 8u && grid[2] == 8u);
    assert(btbh_volume_octaves(BTBH_GPU_SCENE_VOLUME_QUALITY_LOW) == 1u);
    assert(btbh_volume_octaves(BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM) == 2u);
    assert(btbh_volume_octaves(BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH) == 3u);
    printf("slices: depth and its inverse at five curves; the grid's sizes\n");
}

static void check_noise(void) {
    float low = 1.0f;
    float high = -1.0f;
    double sum = 0.0;
    const int count = 20000;
    for (int index = 0; index < count; ++index) {
        const float x = (float)(index % 97) * 0.731f - 30.0f;
        const float y = (float)(index % 89) * 0.517f - 20.0f;
        const float z = (float)(index % 83) * 0.613f - 25.0f;
        for (uint32_t octaves = 1u; octaves <= 3u; ++octaves) {
            const float n = btbh_volume_noise(x, y, z, octaves);
            assert(n >= -1.0f && n <= 1.0f);
            low = n < low ? n : low;
            high = n > high ? n : high;
            if (octaves == 1u) {
                sum += n;
            }
        }
        /* Continuous: a small step moves it little. */
        const float a = btbh_volume_value_noise(x, y, z);
        const float b = btbh_volume_value_noise(x + 1.0e-3f, y, z);
        assert(fabsf(a - b) < 0.01f);
    }
    assert(low < -0.6f && high > 0.6f);
    assert(fabs(sum / count) < 0.1);
    /* At lattice points the noise is the lattice's value. */
    assert(btbh_volume_value_noise(3.0f, -4.0f, 5.0f) == btbh_volume_lattice(3, -4, 5));
    /* The factor: max(0, 1 + strength n). */
    const float offset[3] = {0.0f, 0.0f, 0.0f};
    const float p[3] = {1.3f, 2.7f, -0.4f};
    const float n = btbh_volume_noise(1.3f, 2.7f, -0.4f, 2u);
    assert(fabsf(btbh_volume_noise_factor(0.5f, 1.0f, offset, p, 2u) - fmaxf(0.0f, 1.0f + 0.5f * n)) < 1.0e-6f);
    assert(btbh_volume_noise_factor(0.0f, 1.0f, offset, p, 2u) == 1.0f);
    printf("noise: within -1..1, mean %.3f, continuous, the lattice at integers\n", sum / count);
}

static void check_shapes(void) {
    BTBHGPUSceneVolume volume = volume_default();
    volume.center[0] = 2.0f;
    volume.center[1] = 1.0f;
    volume.center[2] = -3.0f;
    /* A turned, stretched frame. */
    const float c = cosf(0.6f);
    const float s = sinf(0.6f);
    volume.axis_x[0] = 3.0f * c;
    volume.axis_x[1] = 0.0f;
    volume.axis_x[2] = 3.0f * s;
    volume.axis_y[0] = 0.0f;
    volume.axis_y[1] = 1.5f;
    volume.axis_y[2] = 0.0f;
    volume.axis_z[0] = -2.0f * s;
    volume.axis_z[1] = 0.0f;
    volume.axis_z[2] = 2.0f * c;
    BTBHVolumeRecord record;
    btbh_volume_pack_record(&volume, &record);
    /* Each half-axis' end is at r = 1. */
    const float *axes[3] = {volume.axis_x, volume.axis_y, volume.axis_z};
    for (int axis = 0; axis < 3; ++axis) {
        const float p[3] = {
            volume.center[0] + axes[axis][0], volume.center[1] + axes[axis][1], volume.center[2] + axes[axis][2],
        };
        float r = 0.0f;
        (void)btbh_volume_shape_weight(&record, p, &r);
        assert(fabsf(r - 1.0f) < 1.0e-5f);
    }
    /* Ellipsoid: hard (1 inside), soft (fading), Gaussian (exp(-4.5 r^2)), box (the largest axis). */
    float r = 0.0f;
    const float half_way[3] = {volume.center[0] + 0.5f * volume.axis_x[0], volume.center[1],
        volume.center[2] + 0.5f * volume.axis_x[2]};
    assert(btbh_volume_shape_weight(&record, volume.center, &r) == 1.0f && r == 0.0f);
    assert(btbh_volume_shape_weight(&record, half_way, &r) == 1.0f);
    record.inverse_x[3] = 0.8f;
    const float soft = btbh_volume_shape_weight(&record, half_way, &r);
    assert(fabsf(soft - (1.0f - btbh_volume_smoothstep(0.2f, 1.0f, 0.5f))) < 1.0e-5f);
    record.info[0] = BTBH_GPU_SCENE_VOLUME_GAUSSIAN;
    assert(fabsf(btbh_volume_shape_weight(&record, half_way, &r) -
        (expf(-4.5f * 0.25f) - expf(-4.5f)) / (1.0f - expf(-4.5f))) < 1.0e-5f);
    /* It meets 0 at the shell without a step. */
    const float shell[3] = {volume.center[0] + 0.9999f * volume.axis_x[0], volume.center[1],
        volume.center[2] + 0.9999f * volume.axis_x[2]};
    assert(btbh_volume_shape_weight(&record, shell, &r) < 1.0e-4f);
    const float outside[3] = {volume.center[0] + 1.01f * volume.axis_x[0], volume.center[1],
        volume.center[2] + 1.01f * volume.axis_x[2]};
    assert(btbh_volume_shape_weight(&record, outside, &r) == 0.0f);
    record.info[0] = BTBH_GPU_SCENE_VOLUME_BOX;
    record.inverse_x[3] = 0.0f;
    const float corner[3] = {
        volume.center[0] + 0.9f * (volume.axis_x[0] + volume.axis_y[0] + volume.axis_z[0]),
        volume.center[1] + 0.9f * (volume.axis_x[1] + volume.axis_y[1] + volume.axis_z[1]),
        volume.center[2] + 0.9f * (volume.axis_x[2] + volume.axis_y[2] + volume.axis_z[2]),
    };
    assert(btbh_volume_shape_weight(&record, corner, &r) == 1.0f && fabsf(r - 0.9f) < 1.0e-5f);
    /* The noise frequency's default: one cell across the shortest half-axis (1.5). */
    assert(fabsf(record.inverse_z[3] - 1.0f / 1.5f) < 1.0e-6f);
    /* light_scale 0 is 1. */
    assert(record.noise_light[3] == 1.0f);
    /* Box packing. */
    record.info[2] = btbh_volume_box_pack(3u, 4u, 5u);
    record.info[3] = btbh_volume_box_pack(10u, 9u, 31u);
    assert(btbh_volume_box_holds(&record, 3u, 4u, 5u) && btbh_volume_box_holds(&record, 10u, 9u, 31u));
    assert(!btbh_volume_box_holds(&record, 2u, 4u, 5u) && !btbh_volume_box_holds(&record, 10u, 10u, 31u));
    printf("shapes: the inverse frame, the four weights, the box's bits\n");
}

/* A camera looking down at 45 degrees on the origin from 8 up and 8 back (the smokes'). */
static void camera(float view_projection[16], float position[3]) {
    const float eye[3] = {0.0f, 8.0f, 8.0f};
    float forward[3] = {0.0f, -0.70710678f, -0.70710678f};
    const float side[3] = {1.0f, 0.0f, 0.0f};
    const float up[3] = {0.0f, 0.70710678f, -0.70710678f};
    const float view[16] = {
        side[0], up[0], -forward[0], 0.0f,
        side[1], up[1], -forward[1], 0.0f,
        side[2], up[2], -forward[2], 0.0f,
        -btbh_volume_dot3(eye, side), -btbh_volume_dot3(eye, up), btbh_volume_dot3(eye, forward), 1.0f,
    };
    const float near_plane = 0.1f;
    const float far_plane = 60.0f;
    const float h = 1.0f / tanf(0.425f);
    const float aspect = 16.0f / 9.0f;
    const float r = far_plane / (near_plane - far_plane);
    const float projection[16] = {
        h / aspect, 0.0f, 0.0f, 0.0f, 0.0f, h, 0.0f, 0.0f, 0.0f, 0.0f, r, -1.0f, 0.0f, 0.0f, r * near_plane, 0.0f,
    };
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += projection[k * 4 + row] * view[column * 4 + k];
            }
            view_projection[column * 4 + row] = sum;
        }
    }
    memcpy(position, eye, sizeof(eye));
}

static void invert(const float m[16], float out[16]) {
    double a[4][8];
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            a[row][column] = m[column * 4 + row];
            a[row][column + 4] = row == column ? 1.0 : 0.0;
        }
    }
    for (int pivot = 0; pivot < 4; ++pivot) {
        int best = pivot;
        for (int row = pivot + 1; row < 4; ++row) {
            if (fabs(a[row][pivot]) > fabs(a[best][pivot])) {
                best = row;
            }
        }
        for (int column = 0; column < 8; ++column) {
            const double swap = a[pivot][column];
            a[pivot][column] = a[best][column];
            a[best][column] = swap;
        }
        const double scale = a[pivot][pivot];
        for (int column = 0; column < 8; ++column) {
            a[pivot][column] /= scale;
        }
        for (int row = 0; row < 4; ++row) {
            if (row != pivot) {
                const double factor = a[row][pivot];
                for (int column = 0; column < 8; ++column) {
                    a[row][column] -= factor * a[pivot][column];
                }
            }
        }
    }
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            out[column * 4 + row] = (float)a[row][column + 4];
        }
    }
}

static float no_field(void *context, uint32_t field, uint32_t which, float u, float v) {
    (void)context;
    (void)field;
    (void)which;
    (void)u;
    (void)v;
    return 0.0f;
}

/* A uniform, unlit, emissive medium down one column: the grid's integration against e^(-sigma L) and E (1 - T). */
static void check_integration(void) {
    float view_projection[16];
    float inverse[16];
    float position[3];
    camera(view_projection, position);
    invert(view_projection, inverse);
    const float near_distance = btbh_volume_camera_near(inverse, view_projection);
    assert(fabsf(near_distance - 0.1f) < 1.0e-3f);
    BTBHGPUSceneVolumes setting;
    memset(&setting, 0, sizeof(setting));
    BTBHVolumeFroxelUniforms u;
    memset(&u, 0, sizeof(u));
    memcpy(u.inverse_view_projection, inverse, sizeof(inverse));
    memcpy(u.view_projection, view_projection, sizeof(u.view_projection));
    memcpy(u.camera_position, position, sizeof(position));
    u.grid[0] = 16u;
    u.grid[1] = 9u;
    u.grid[2] = 32u;
    u.controls[1] = 1u;
    u.controls[2] = BTBH_VOLUME_CONTROL_NO_TEMPORAL | BTBH_VOLUME_CONTROL_GLOBAL_UNLIT;
    u.depth[0] = 1.0f;
    u.depth[1] = 21.0f;
    u.depth[2] = btbh_volume_curve(1.0f, 21.0f, 0.5f);
    u.global_albedo_density[3] = 0.2f;
    u.global_emission_g[0] = 0.8f;
    u.global_emission_g[1] = 0.4f;
    u.global_emission_g[2] = 0.1f;
    const uint32_t i = 7u;
    const uint32_t j = 4u;
    float history[32][4];
    float emission[32][4];
    for (uint32_t k = 0u; k < 32u; ++k) {
        btbh_volume_froxel(&u, NULL, i, j, k, 1.0f, no_field, NULL, history[k], emission[k]);
        assert(history[k][0] == 0.0f && fabsf(history[k][3] - 0.2f) < 1.0e-3f);
        assert(fabsf(emission[k][0] - 0.16f) < 1.0e-3f && emission[k][3] == 0.0f);
    }
    BTBHVolumeIntegrateUniforms integrate;
    memset(&integrate, 0, sizeof(integrate));
    memcpy(integrate.inverse_view_projection, inverse, sizeof(inverse));
    memcpy(integrate.view_projection, view_projection, sizeof(view_projection));
    memcpy(integrate.grid, u.grid, sizeof(u.grid));
    memcpy(integrate.depth, u.depth, sizeof(u.depth));
    float integrated[32][4];
    float local[32][4];
    btbh_volume_integrate_column(&integrate, i, j, &history[0][0], &emission[0][0], 4u, &integrated[0][0],
        &local[0][0]);
    BTBHVolumeRay ray;
    assert(btbh_volume_ray(inverse, view_projection, 2.0f * (7.5f / 16.0f) - 1.0f, 1.0f - 2.0f * (4.5f / 9.0f), &ray));
    const float per_depth = btbh_volume_ray_length_per_depth(&ray);
    for (uint32_t k = 0u; k < 32u; ++k) {
        const float z = btbh_volume_depth_at(u.depth, (float)(k + 1u) / 32.0f);
        const float length = (z - 1.0f) * per_depth;
        const float transmittance = expf(-history[k][3] * length);
        assert(fabsf(integrated[k][3] - transmittance) < 1.0e-4f);
        assert(fabsf(integrated[k][0] - (emission[k][0] / history[k][3]) * (1.0f - transmittance)) < 1.0e-4f);
        assert(local[k][0] == 1.0f);
    }
    /* The lookup: at near nothing, at a slice end its texel, below the first end a fade. */
    float w = 0.0f;
    float share = 0.0f;
    btbh_volume_lookup(u.depth, 32u, 1.0f, &w, &share);
    assert(share == 0.0f);
    btbh_volume_lookup(u.depth, 32u, btbh_volume_depth_at(u.depth, 5.0f / 32.0f), &w, &share);
    assert(share == 1.0f && fabsf(w - 4.5f / 32.0f) < 1.0e-4f);
    btbh_volume_lookup(u.depth, 32u, 100.0f, &w, &share);
    assert(share == 1.0f && fabsf(w - 31.5f / 32.0f) < 1.0e-6f);
    printf("integration: a uniform emissive medium down a column matches e^(-sigma L) and E (1 - T)\n");
}

/* The analytic tier's integrals against quadrature, and its uniform fog against the grid's. */
static void check_analytic(void) {
    const float height[4] = {0.3f, 1.0f, 0.7f, 0.0f};
    for (int angle = 0; angle < 5; ++angle) {
        const float dy = -0.9f + 0.45f * (float)angle;
        const float y0 = 3.0f;
        const float length = 12.0f;
        double sum = 0.0;
        const int steps = 20000;
        for (int step = 0; step < steps; ++step) {
            const float t = ((float)step + 0.5f) / (float)steps * length;
            const float exponent = fminf(-height[2] * (y0 + dy * t - height[1]), BTBH_VOLUME_HEIGHT_EXPONENT_LIMIT);
            sum += height[0] * exp(exponent) * (length / steps);
        }
        const float closed = btbh_volume_height_integral(height, y0, dy, length);
        assert(fabs(closed - sum) < 1.0e-3 * (1.0 + sum));
    }
    BTBHVolumeFieldUniforms field;
    memset(&field, 0, sizeof(field));
    field.profile[0] = -1.0f;
    field.profile[1] = 4.6f;
    field.profile[2] = 0.6f;
    for (int exponent = 0; exponent <= 2; ++exponent) {
        field.profile[3] = (float)exponent * 1.5f;
        for (int angle = 0; angle < 4; ++angle) {
            const float dy = -0.95f + 0.6f * (float)angle;
            const float y0 = 7.0f;
            const float length = 14.0f;
            double sum = 0.0;
            const int steps = 40000;
            for (int step = 0; step < steps; ++step) {
                const float t = ((float)step + 0.5f) / (float)steps * length;
                sum += btbh_volume_profile(&field, y0 + dy * t) * (length / steps);
            }
            const float closed = btbh_volume_profile_integral(&field, y0, dy, length);
            assert(fabs(closed - sum) < 2.0e-3 * (1.0 + sum));
        }
    }
    /* A uniform unlit emissive fog: the analytic pixel against the grid's column at a slice end. */
    float view_projection[16];
    float inverse[16];
    float position[3];
    camera(view_projection, position);
    invert(view_projection, inverse);
    BTBHVolumeAnalyticUniforms a;
    memset(&a, 0, sizeof(a));
    memcpy(a.inverse_view_projection, inverse, sizeof(inverse));
    memcpy(a.camera_position, position, sizeof(position));
    a.camera_position[3] = 1.0f;
    a.depth[0] = 1.0f;
    a.depth[1] = 21.0f;
    a.global_albedo_density[3] = 0.2f;
    a.global_emission_g[0] = 0.8f;
    a.height[3] = 1.0f;
    a.controls[0] = 1u;
    BTBHVolumeRay ray;
    assert(btbh_volume_ray(inverse, view_projection, 2.0f * (7.5f / 16.0f) - 1.0f, 1.0f - 2.0f * (4.5f / 9.0f), &ray));
    float z = 13.0f;
    float point[3];
    btbh_volume_ray_at(&ray, z, point);
    float out[4];
    btbh_volume_analytic(&a, point, z, no_field, NULL, out);
    const float length = (z - 1.0f) * btbh_volume_ray_length_per_depth(&ray);
    assert(fabsf(out[3] - expf(-0.2f * length)) < 1.0e-4f);
    assert(fabsf(out[0] - 0.8f * (1.0f - out[3])) < 1.0e-4f);
    /* The cap: at most 0.5 opacity, the light scaled with it. */
    a.camera_position[3] = 0.5f;
    float capped[4];
    btbh_volume_analytic(&a, point, z, no_field, NULL, capped);
    assert(fabsf(capped[3] - 0.5f) < 1.0e-6f && fabsf(capped[0] - out[0] * 0.5f / (1.0f - out[3])) < 1.0e-4f);
    printf("analytic: the height fog's and the profile's integrals against quadrature; a uniform fog against the "
           "grid's closed form; the cap\n");
}

/* RFC 0019's second pass: the column's ray from the camera far out against double precision; the history's slices'
   tolerance; the owner rule's halves; the IN_VOLUMES colour by blend. */
static void check_second_pass(void) {
    /* The ray: a camera 500 units out, a point 90 deep along a column, against the same in double. */
    const double eye[3] = {380.0, 9.0, -326.0};
    const double forward_raw[3] = {0.31, -0.62, -0.72};
    const double length = sqrt(forward_raw[0] * forward_raw[0] + forward_raw[1] * forward_raw[1] +
        forward_raw[2] * forward_raw[2]);
    const double forward[3] = {forward_raw[0] / length, forward_raw[1] / length, forward_raw[2] / length};
    double side[3] = {forward[1] * 0.0 - forward[2] * 1.0, forward[2] * 0.0 - forward[0] * 0.0,
        forward[0] * 1.0 - forward[1] * 0.0};
    const double side_length = sqrt(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
    side[0] /= side_length;
    side[1] /= side_length;
    side[2] /= side_length;
    const double up[3] = {side[1] * forward[2] - side[2] * forward[1], side[2] * forward[0] - side[0] * forward[2],
        side[0] * forward[1] - side[1] * forward[0]};
    const double near_plane = 0.2;
    const double far_plane = 400.0;
    const double h = 1.0 / tan(0.45);
    const double aspect = 16.0 / 9.0;
    const double r = far_plane / (near_plane - far_plane);
    double view[16] = {
        side[0], up[0], -forward[0], 0.0, side[1], up[1], -forward[1], 0.0, side[2], up[2], -forward[2], 0.0,
        -(eye[0] * side[0] + eye[1] * side[1] + eye[2] * side[2]),
        -(eye[0] * up[0] + eye[1] * up[1] + eye[2] * up[2]),
        eye[0] * forward[0] + eye[1] * forward[1] + eye[2] * forward[2], 1.0,
    };
    const double projection[16] = {
        h / aspect, 0.0, 0.0, 0.0, 0.0, h, 0.0, 0.0, 0.0, 0.0, r, -1.0, 0.0, 0.0, r * near_plane, 0.0,
    };
    float view_projection[16];
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            double sum = 0.0;
            for (int k = 0; k < 4; ++k) {
                sum += projection[k * 4 + row] * view[column * 4 + k];
            }
            view_projection[column * 4 + row] = (float)sum;
        }
    }
    float inverse[16];
    invert(view_projection, inverse);
    const float ndc[2] = {0.37f, -0.21f};
    BTBHVolumeRay ray;
    assert(btbh_volume_ray(inverse, view_projection, ndc[0], ndc[1], &ray));
    float far_point[3];
    btbh_volume_ray_at(&ray, 90.0f, far_point);
    /* In double: the camera-space ray through the ndc, at view depth 90. */
    const double camera_x = ndc[0] * aspect / h * 90.0;
    const double camera_y = ndc[1] / h * 90.0;
    double exact[3];
    for (int axis = 0; axis < 3; ++axis) {
        exact[axis] = eye[axis] + side[axis] * camera_x + up[axis] * camera_y + forward[axis] * 90.0;
    }
    double error = 0.0;
    for (int axis = 0; axis < 3; ++axis) {
        error += ((double)far_point[axis] - exact[axis]) * ((double)far_point[axis] - exact[axis]);
    }
    error = sqrt(error);
    /* The first build's: two points at ndc depth 0 and 0.5 (by the near plane), extrapolated. */
    float a_point[4];
    float b_point[4];
    btbh_volume_transform(inverse, ndc[0], ndc[1], 0.0f, 1.0f, a_point);
    btbh_volume_transform(inverse, ndc[0], ndc[1], 0.5f, 1.0f, b_point);
    float origin[3];
    float way[3];
    for (int axis = 0; axis < 3; ++axis) {
        origin[axis] = a_point[axis] / a_point[3];
        way[axis] = b_point[axis] / b_point[3] - origin[axis];
    }
    const float origin_depth = btbh_volume_view_depth(view_projection, origin);
    const float end[3] = {origin[0] + way[0], origin[1] + way[1], origin[2] + way[2]};
    const float step = btbh_volume_view_depth(view_projection, end) - origin_depth;
    double old_error = 0.0;
    for (int axis = 0; axis < 3; ++axis) {
        const double old = (double)(origin[axis] + way[axis] * ((90.0f - origin_depth) / step));
        old_error += (old - exact[axis]) * (old - exact[axis]);
    }
    old_error = sqrt(old_error);
    /* (The float matrix's own rounding leaves millimetres.) */
    assert(error < 5.0e-3 && error < old_error);
    /* The slices: a drifting near plane keeps the history, a real change doesn't. */
    const float a[3] = {0.1f, 24.0f, 2.74f};
    const float b[3] = {0.1f * (1.0f + 3.0e-6f), 24.0f, 2.74f * (1.0f - 2.0e-6f)};
    const float c[3] = {0.2f, 24.0f, 2.74f};
    assert(btbh_volume_same_slices(a, a) && btbh_volume_same_slices(a, b) && !btbh_volume_same_slices(a, c));
    /* The owner rule: two halves share no pixel and leave none, also on the line, whether the second plane is the first's
       exact negation or near it (turned and moved), and one view keeps its own half. */
    const float exact_first[4] = {-0.877582562f * 320.0f, -0.479425539f * 180.0f,
        0.877582562f * 160.0f + 0.479425539f * 90.0f, 0.0f};
    const float exact_second[4] = {-exact_first[0], -exact_first[1], -exact_first[2], 1.0f};
    const float near_second[4] = {-exact_first[0] * 1.0001f, -exact_first[1] * 0.9999f, -exact_first[2] + 0.3f, 1.0f};
    const float *seconds[2] = {exact_second, near_second};
    for (uint32_t pair = 0u; pair < 2u; ++pair) {
        uint32_t shared = 0u;
        uint32_t neither = 0u;
        for (uint32_t y = 0u; y < 180u; ++y) {
            for (uint32_t x = 0u; x < 320u; ++x) {
                const float u = ((float)x + 0.5f) / 320.0f;
                const float v = ((float)y + 0.5f) / 180.0f;
                /* View 0's draw (first w 0) and view 1's (first w 1), the same planes in view order. */
                float first0[4];
                float first1[4];
                memcpy(first0, exact_first, sizeof(first0));
                memcpy(first1, exact_first, sizeof(first1));
                first0[3] = 0.0f;
                first1[3] = 1.0f;
                const bool one = btbh_volume_owner_keeps(first0, seconds[pair], u, v);
                const bool two = btbh_volume_owner_keeps(first1, seconds[pair], u, v);
                shared += one && two ? 1u : 0u;
                neither += !one && !two ? 1u : 0u;
            }
        }
        assert(shared == 0u && neither == 0u);
    }
    /* On a tie the first view keeps the pixel; one view keeps its half (and zero planes everything). */
    const float tie_first0[4] = {1.0f, 0.0f, -0.5f, 0.0f};
    const float tie_first1[4] = {1.0f, 0.0f, -0.5f, 1.0f};
    const float tie_second[4] = {-1.0f, 0.0f, 0.5f, 1.0f};
    assert(btbh_volume_owner_keeps(tie_first0, tie_second, 0.5f, 0.3f));
    assert(!btbh_volume_owner_keeps(tie_first1, tie_second, 0.5f, 0.3f));
    const float lone[4] = {1.0f, 0.0f, -0.5f, 0.0f};
    const float none[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    assert(btbh_volume_owner_keeps(lone, none, 0.6f, 0.3f) && !btbh_volume_owner_keeps(lone, none, 0.4f, 0.3f));
    assert(btbh_volume_owner_keeps(none, none, 0.1f, 0.9f));
    /* The IN_VOLUMES colour, by blend: through (S, T). */
    const float colour[3] = {0.8f, 0.4f, 0.2f};
    const float media[4] = {0.1f, 0.2f, 0.3f, 0.5f};
    const float clear[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float out[3];
    btbh_volume_in_colour(BTBH_VOLUME_IN_BLEND_ALPHA, colour, 0.6f, media, out);
    assert(fabsf(out[0] - 0.5f) < 1.0e-6f && fabsf(out[2] - 0.4f) < 1.0e-6f);
    btbh_volume_in_colour(BTBH_VOLUME_IN_BLEND_PREMULTIPLIED, colour, 0.6f, media, out);
    assert(fabsf(out[0] - (0.4f + 0.06f)) < 1.0e-6f);
    btbh_volume_in_colour(BTBH_VOLUME_IN_BLEND_ADDITIVE, colour, 0.6f, media, out);
    assert(fabsf(out[1] - 0.2f) < 1.0e-6f);
    btbh_volume_in_colour(BTBH_VOLUME_IN_BLEND_MULTIPLIED, colour, 1.0f, media, out);
    assert(fabsf(out[0] - 0.9f) < 1.0e-6f && fabsf(out[2] - 0.6f) < 1.0e-6f);
    /* Without media every blend writes the colour as it is. */
    for (uint32_t blend = 0u; blend < 4u; ++blend) {
        btbh_volume_in_colour(blend, colour, 1.0f, clear, out);
        assert(fabsf(out[0] - colour[0]) < 1.0e-6f && fabsf(out[1] - colour[1]) < 1.0e-6f &&
            fabsf(out[2] - colour[2]) < 1.0e-6f);
    }
    /* The flags' bit 2 (the first build's composite fold, removed) is refused. */
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    volumes.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
    volumes.far_distance = 10.0f;
    volumes.flags = 1u << 2;
    char message[256];
    message[0] = '\0';
    assert(!btbh_volume_check(&volumes, message, sizeof(message)));
    printf("second pass: the ray from the camera 500 out %.4f units off at 90 deep (the first build's two points by the "
           "near plane: %.4f); slices within a thousandth keep the history; two halves, exactly or nearly negated, share "
           "and leave no pixel; the IN_VOLUMES colour by blend\n", error, old_error);
}

/* 0.19.1: what shows (btbh_volume_media_show, btbh_volume_shows), from which the present tells an empty frame. */
static void check_empty(void) {
    static const uint8_t qualities[4] = {
        BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW, BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM,
        BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH,
    };
    BTBHGPUSceneVolume list[1] = {volume_default()};
    BTBHGPUSceneVolumes volumes = volumes_default(list, 1u);
    /* Emission, albedo, phase, scales, a field's emission and a texture without a density: nothing shows. (The
       texture is never read: any pointer stands for one.) */
    volumes.global_emission[0] = 2.0f;
    volumes.global_albedo[1] = 0.8f;
    volumes.global_phase_g = 0.3f;
    volumes.sky_scale = 2.0f;
    volumes.height_base = 3.0f;
    volumes.height_falloff = 0.5f;
    volumes.fields[0].emission[2] = 1.0f;
    volumes.fields[0].texture = (BTBHGPUTexture *)(uintptr_t)64u;
    volumes.fields[0].flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW;
    volumes.fields[1].albedo[0] = 1.0f;
    for (uint32_t index = 0u; index < 4u; ++index) {
        assert(!btbh_volume_media_show(&volumes, qualities[index]));
    }
    /* Global fog, height fog, a field with a density (with a texture or without): from LOW up every one; at ANALYTIC
       the field only along the view. */
    BTBHGPUSceneVolumes shown = volumes;
    shown.global_density = 0.001f;
    for (uint32_t index = 0u; index < 4u; ++index) {
        assert(btbh_volume_media_show(&shown, qualities[index]));
    }
    shown = volumes;
    shown.height_density = 0.001f;
    for (uint32_t index = 0u; index < 4u; ++index) {
        assert(btbh_volume_media_show(&shown, qualities[index]));
    }
    shown = volumes;
    shown.fields[1].density = 0.2f;
    assert(!btbh_volume_media_show(&shown, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC));
    for (uint32_t index = 1u; index < 4u; ++index) {
        assert(btbh_volume_media_show(&shown, qualities[index]));
    }
    shown.fields[1].flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW;
    assert(btbh_volume_media_show(&shown, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC));
    shown = volumes;
    shown.fields[0].density = 0.2f;
    for (uint32_t index = 0u; index < 4u; ++index) {
        assert(btbh_volume_media_show(&shown, qualities[index]));
    }
    /* A local volume shows with a density and without CLEARS (a clearing's density and emission are ignored). */
    BTBHGPUSceneVolume volume = volume_default();
    assert(btbh_volume_shows(&volume));
    volume.emission[0] = 5.0f;
    volume.density = 0.0f;
    assert(!btbh_volume_shows(&volume) && !btbh_volume_counts(&volume));
    volume.flags = BTBH_GPU_SCENE_VOLUME_CLEARS;
    assert(!btbh_volume_shows(&volume) && btbh_volume_counts(&volume));
    volume.density = 1.0f;
    assert(!btbh_volume_shows(&volume));
    volume.flags = BTBH_GPU_SCENE_VOLUME_UNLIT;
    assert(btbh_volume_shows(&volume));
    printf("empty: emission, albedo and a texture without a density show nothing; global fog, height fog and a field "
           "with a density show (at ANALYTIC the field along the view only); a volume with a density shows unless it "
           "clears\n");
}

/* 0.19.1 (Be The Bullet Hell v2's asks): the global medium's start and ramp against quadrature, a field by height
   against a stack of thin sheets, the field's light scale, the new flags accepted. */
static float haze_quadrature(float density, const float height[4], float y0, float dy, float per_depth, float near,
    float length, float start, float ramp) {
    const uint32_t steps = 200000u;
    double sum = 0.0;
    for (uint32_t step = 0u; step < steps; ++step) {
        const float t = ((float)step + 0.5f) * length / (float)steps;
        const float z = near + t / per_depth;
        float sigma = density;
        if (height[0] > 0.0f) {
            float e = -height[2] * (y0 + dy * t - height[1]);
            e = e < BTBH_VOLUME_HEIGHT_EXPONENT_LIMIT ? e : BTBH_VOLUME_HEIGHT_EXPONENT_LIMIT;
            sigma += height[0] * expf(e);
        }
        sum += (double)(sigma * btbh_volume_haze_factor(start, ramp, z)) * (double)(length / (float)steps);
    }
    return (float)sum;
}

static void check_asks(void) {
    /* The start and the ramp: closed form against quadrature (a uniform medium and height fog above and below its base,
       rays up, down and level, the start before near, inside the segment and past it, with and without a ramp). */
    const float heights[3][4] = {{0.0f, 0.0f, 1.0f, 0.0f}, {0.3f, 1.0f, 0.6f, 0.0f}, {0.2f, 4.0f, 1.5f, 0.0f}};
    const float starts[5][2] = {{0.0f, 10.0f}, {6.0f, 0.0f}, {6.0f, 8.0f}, {1.0f, 30.0f}, {60.0f, 5.0f}};
    /* (Rays stay where the height fog's exponent is under its cap, e^30: btbh_volume_height_integral caps it at the
       segment's start only, as 0.19.0 did, so past the cap the closed form and a capped quadrature part.) */
    const float slopes[4] = {-0.4f, -0.05f, 0.0f, 0.4f};
    float worst = 0.0f;
    uint32_t cases = 0u;
    for (uint32_t h = 0u; h < 3u; ++h) {
        for (uint32_t k = 0u; k < 5u; ++k) {
            for (uint32_t d = 0u; d < 4u; ++d) {
                const float near = 2.0f;
                const float per_depth = 1.25f;
                const float length = 40.0f;
                const float y0 = 3.0f;
                const float closed = btbh_volume_haze_optical(0.02f, heights[h], y0, slopes[d], per_depth, near, length,
                    starts[k][0], starts[k][1]);
                const float numeric = haze_quadrature(0.02f, heights[h], y0, slopes[d], per_depth, near, length,
                    starts[k][0], starts[k][1]);
                const float error = fabsf(closed - numeric) / (fabsf(numeric) + 1.0e-3f);
                if (error > 2.0e-3f) {
                    fprintf(stderr, "haze case h%u k%u d%u: closed %.6f numeric %.6f\n", h, k, d, (double)closed,
                        (double)numeric);
                }
                worst = error > worst ? error : worst;
                cases += 1u;
            }
        }
    }
    assert(worst < 5.0e-5f);
    /* With neither, the analytic tier is the 0.19.0 formula exactly (the start's branch isn't taken). */
    BTBHVolumeAnalyticUniforms analytic;
    memset(&analytic, 0, sizeof(analytic));
    analytic.camera_position[1] = 8.0f;
    analytic.camera_position[3] = 1.0f;
    analytic.depth[0] = 1.0f;
    analytic.depth[1] = 40.0f;
    analytic.global_albedo_density[3] = 0.03f;
    analytic.height[0] = 0.2f;
    analytic.height[1] = 1.0f;
    analytic.height[2] = 0.8f;
    const float point[3] = {0.0f, 0.0f, -8.0f};
    float without[4];
    btbh_volume_analytic(&analytic, point, 11.0f, no_field, NULL, without);
    const float length = (11.0f - 1.0f) * (sqrtf(64.0f + 64.0f) / 11.0f);
    const float expected = expf(-(0.03f * length + btbh_volume_height_integral(analytic.height,
        8.0f - 1.0f * (sqrtf(64.0f + 64.0f) / 11.0f) * (8.0f / sqrtf(128.0f)), -8.0f / sqrtf(128.0f), length)));
    assert(fabsf(without[3] - expected) < 1.0e-4f);
    /* ... and a start halfway thins it. */
    analytic.depth[2] = 6.0f;
    analytic.depth[3] = 2.0f;
    float with_start[4];
    btbh_volume_analytic(&analytic, point, 11.0f, no_field, NULL, with_start);
    assert(with_start[3] > without[3] + 0.01f);
    /* A field by height against sheets: 4000 sheets of the field's profile (v2's fog of war: bottom -1, top 4.6, h^1.5,
       3 soft above), each dy thick and taking density * profile * dy from any ray that crosses it, for rays from 8 up
       to the ground at 10 angles, from near (the analytic tier's segment). */
    BTBHGPUSceneVolumeField fog;
    memset(&fog, 0, sizeof(fog));
    fog.bottom = -1.0f;
    fog.top = 4.6f;
    fog.top_softness = 3.0f;
    fog.density = 0.32f;
    fog.profile_exponent = 1.5f;
    fog.flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT |
        BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT;
    memset(&analytic, 0, sizeof(analytic));
    analytic.camera_position[1] = 8.0f;
    analytic.camera_position[3] = 1.0f;
    analytic.depth[0] = 0.5f;
    analytic.depth[1] = 200.0f;
    btbh_volume_pack_field(&fog, &analytic.fields[0]);
    float sheets_worst = 0.0f;
    float flat_ratio = 0.0f;
    for (uint32_t angle = 0u; angle < 10u; ++angle) {
        /* The ground point straight ahead along -z, at 3 to 30 units out (the view along the ray: depth = distance). */
        const float out = 3.0f + 3.0f * (float)angle;
        const float ground[3] = {0.0f, 0.0f, -out};
        const float distance = sqrtf(64.0f + out * out);
        const float z = distance;
        float result[4];
        btbh_volume_analytic(&analytic, ground, z, no_field, NULL, result);
        const float dy = -8.0f / distance;
        const float y_start = 8.0f + dy * analytic.depth[0];
        double sheets = 0.0;
        const uint32_t count = 4000u;
        const float bottom = fog.bottom;
        const float span = fog.top + fog.top_softness - bottom;
        for (uint32_t sheet = 0u; sheet < count; ++sheet) {
            const float y = bottom + ((float)sheet + 0.5f) * span / (float)count;
            if (y >= 0.0f && y <= y_start) {
                sheets += (double)(fog.density * btbh_volume_profile(&analytic.fields[0], y) * span / (float)count);
            }
        }
        const float field_optical = -logf(result[3]);
        const float error = fabsf(field_optical - (float)sheets) / (float)sheets;
        sheets_worst = error > sheets_worst ? error : sheets_worst;
        if (angle == 9u) {
            /* Without the flag the flattest ray takes 1 / |dy| times as much. */
            BTBHGPUSceneVolumeField by_length = fog;
            by_length.flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT;
            BTBHVolumeAnalyticUniforms plain = analytic;
            btbh_volume_pack_field(&by_length, &plain.fields[0]);
            float longer[4];
            btbh_volume_analytic(&plain, ground, z, no_field, NULL, longer);
            flat_ratio = -logf(longer[3]) / field_optical;
            assert(fabsf(flat_ratio - 1.0f / fabsf(dy)) < 0.01f * flat_ratio);
        }
    }
    assert(sheets_worst < 1.0e-4f);
    /* The light scale folds into the packed albedo: 0 is 1 to the bit, 512 twice, 64 a quarter. */
    BTBHGPUSceneVolumeField lit;
    memset(&lit, 0, sizeof(lit));
    lit.albedo[0] = 0.4f;
    lit.albedo[1] = 0.22f;
    lit.albedo[2] = 0.7f;
    BTBHVolumeFieldUniforms packed;
    btbh_volume_pack_field(&lit, &packed);
    assert(memcmp(packed.albedo_density, lit.albedo, sizeof(lit.albedo)) == 0);
    lit.light_scale_256 = 512u;
    btbh_volume_pack_field(&lit, &packed);
    assert(packed.albedo_density[0] == 0.8f && packed.albedo_density[1] == 0.44f && packed.albedo_density[2] == 1.4f);
    lit.light_scale_256 = 64u;
    btbh_volume_pack_field(&lit, &packed);
    assert(packed.albedo_density[0] == 0.1f && packed.albedo_density[2] == 0.175f);
    /* (The review) the light's limit: a medium lit past float's range (the light infinite) scatters 65504 a unit of
       opacity, not an infinity; one lit within it, what it did. */
    memset(&analytic, 0, sizeof(analytic));
    analytic.camera_position[1] = 8.0f;
    analytic.camera_position[3] = 1.0f;
    analytic.depth[0] = 1.0f;
    analytic.depth[1] = 40.0f;
    analytic.global_albedo_density[0] = 256.0f;
    analytic.global_albedo_density[1] = 256.0f;
    analytic.global_albedo_density[2] = 256.0f;
    analytic.global_albedo_density[3] = 0.05f;
    analytic.sky[0] = 0.3f;
    analytic.sky[1] = 0.3f;
    analytic.sky[2] = 0.3f;
    analytic.scales[0] = 1.0e38f;
    float limited[4];
    btbh_volume_analytic(&analytic, point, 11.0f, no_field, NULL, limited);
    const float limit = BTBH_VOLUME_LIGHT_LIMIT * (1.0f - limited[3]);
    assert(isfinite(limited[0]) && limited[0] <= limit && limited[0] >= 0.999999f * limit && limited[3] < 0.9f);
    analytic.scales[0] = 1.0f;
    btbh_volume_analytic(&analytic, point, 11.0f, no_field, NULL, limited);
    assert(limited[0] > 0.0f && limited[0] < 0.01f * BTBH_VOLUME_LIGHT_LIMIT);
    /* The new bits and bytes are accepted: the prewarm flag, the field's height flag, any start, ramp, light scale. */
    BTBHGPUSceneVolume list[1] = {volume_default()};
    BTBHGPUSceneVolumes volumes = volumes_default(list, 1u);
    volumes.flags = BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES;
    volumes.global_start = 255u;
    volumes.global_ramp = 255u;
    volumes.fields[0].flags = BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT;
    volumes.fields[0].light_scale_256 = 65535u;
    char message[256];
    message[0] = '\0';
    assert(btbh_volume_check(&volumes, message, sizeof(message)));
    printf("asks: the start and ramp's closed form within %.1e of quadrature (%u cases), the 0.19.0 formula without "
           "them; a field by height within %.1e of 4000 sheets at 10 angles (by length, the flattest ray takes %.2f "
           "times as much); the light scale folds into the albedo; the light stops at its limit; the new bits "
           "accepted\n", (double)worst, cases, (double)sheets_worst, (double)flat_ratio);
}

/* (The review of the asks) the ramp's height fog near level rays. The closed form (1 - e^-x (1 + x)) / x^2 cancelled
   just past the old series' limit, |x| 1e-3 (17 % off with a correctly rounded exp, below 0 with one 4-5 ulp off,
   which Vulkan allows): btbh_volume_height_ramp_integral against a double Simpson integral at slopes around 2e-4, at
   the new limit and past it; btbh_volume_ramp_shares, with e^-x up to 6 ulp off either way, against double closed
   forms over |x| from 1e-6 to 4. */
static double ramp_reference(const float height[4], float y0, float dy, float span, float c, float width) {
    const double k = (double)height[2] * (double)dy;
    const double e0 = -(double)height[2] * ((double)y0 - (double)height[1]);
    const uint32_t intervals = 4000u;
    const double h = (double)span / (double)intervals;
    double sum = 0.0;
    for (uint32_t index = 0u; index <= intervals; ++index) {
        const double u = h * (double)index;
        const double weight = index == 0u || index == intervals ? 1.0 : ((index % 2u) != 0u ? 4.0 : 2.0);
        sum += weight * (u + (double)c) * exp(-k * u);
    }
    return (double)height[0] * exp(e0) * sum * h / 3.0 / (double)width;
}

static double share_reference(double x, uint32_t which) {
    if (fabs(x) < 1.0e-2) {
        /* sum (-x)^n / (n + 1)! and sum (-x)^n (n + 1) / (n + 2)!. */
        double power = 1.0;
        double factorial = which == 0u ? 1.0 : 2.0;
        double sum = 0.0;
        for (uint32_t n = 0u; n < 14u; ++n) {
            sum += power * (which == 0u ? 1.0 : (double)(n + 1u)) / factorial;
            power *= -x;
            factorial *= (double)(n + 2u + which);
        }
        return sum;
    }
    const double e = exp(-x);
    return which == 0u ? -expm1(-x) / x : (-expm1(-x) - x * e) / (x * x);
}

static float exp_off_by(float x, int ulps) {
    float e = expf(x);
    for (int step = 0; step < (ulps < 0 ? -ulps : ulps); ++step) {
        e = nextafterf(e, ulps > 0 ? INFINITY : 0.0f);
    }
    return e;
}

static void check_ramp_precision(void) {
    const float height[4] = {0.3f, 1.0f, 0.6f, 0.0f};
    const float slopes[] = {1.0e-4f, 2.0e-4f, 2.7e-4f, 1.0e-3f, 0.0133f, 0.0666f, 0.0667f, 0.0668f, 0.2f, 0.6f};
    const float offsets[2] = {0.0f, 3.5f};
    const float widths[2] = {12.5f, 20.0f};
    float worst = 0.0f;
    uint32_t cases = 0u;
    for (uint32_t slope = 0u; slope < sizeof(slopes) / sizeof(slopes[0]); ++slope) {
        for (int sign = -1; sign <= 1; sign += 2) {
            const float dy = (float)sign * slopes[slope];
            for (uint32_t c = 0u; c < 2u; ++c) {
                for (uint32_t w = 0u; w < 2u; ++w) {
                    const float closed = btbh_volume_height_ramp_integral(height, 2.0f, dy, 12.5f, offsets[c],
                        widths[w]);
                    const double reference = ramp_reference(height, 2.0f, dy, 12.5f, offsets[c], widths[w]);
                    const float error = (float)(fabs((double)closed - reference) / reference);
                    if (error > 5.0e-6f) {
                        fprintf(stderr, "ramp dy %g c %g width %g: %.9g against %.9g\n", (double)dy,
                            (double)offsets[c], (double)widths[w], (double)closed, reference);
                    }
                    worst = error > worst ? error : worst;
                    cases += 1u;
                }
            }
        }
    }
    assert(worst < 5.0e-6f);
    /* The shares with e^-x off by up to 6 ulp, and the old closed form (its series below 1e-3) with the same e. */
    float sloppy_worst = 0.0f;
    float old_worst = 0.0f;
    for (uint32_t index = 0u; index <= 2400u; ++index) {
        const float magnitude = 1.0e-6f * powf(4.0e6f, (float)index / 2400.0f);
        for (int sign = -1; sign <= 1; sign += 2) {
            const float x = (float)sign * magnitude;
            const double reference[2] = {share_reference((double)x, 0u), share_reference((double)x, 1u)};
            for (int ulps = -6; ulps <= 6; ++ulps) {
                const float e = exp_off_by(-x, ulps);
                float shares[2];
                btbh_volume_ramp_shares(x, e, shares);
                for (uint32_t which = 0u; which < 2u; ++which) {
                    const float error = (float)(fabs((double)shares[which] - reference[which]) /
                        fabs(reference[which]));
                    sloppy_worst = error > sloppy_worst ? error : sloppy_worst;
                }
                if (fabsf(x) >= 1.0e-3f) {
                    const float old_share = (1.0f - e * (1.0f + x)) / (x * x);
                    const float error = (float)(fabs((double)old_share - reference[1]) / fabs(reference[1]));
                    old_worst = error > old_worst ? error : old_worst;
                }
            }
        }
    }
    assert(sloppy_worst < 2.0e-5f && old_worst > 0.5f);
    printf("ramp precision: the ramp's height fog within %.1e of a double integral (%u cases, slopes 1e-4 to 0.6 up "
           "and down, the series' limit at 0.0667); its shares within %.1e of double with exp up to 6 ulp off, where "
           "the closed form alone (0.19.1's first build past |x| 1e-3) was %.0f %% off\n", (double)worst, cases,
        (double)sloppy_worst, (double)old_worst * 100.0);
}

static void check_halves(void) {
    const float values[] = {0.0f, 1.0f, 0.1f, 0.333333f, 65504.0f, 6.1e-5f, 1.0e-6f, -2.5f, 1234.567f};
    for (size_t index = 0u; index < sizeof(values) / sizeof(values[0]); ++index) {
        const float back = btbh_volume_round_half(values[index]);
        assert(fabsf(back - values[index]) <= fabsf(values[index]) * 1.0e-3f + 6.0e-8f);
    }
    assert(btbh_volume_round_half(1.0e6f) == INFINITY);
    printf("halves: rounded to nearest\n");
}

/* ---- 0.20.0: the global medium's own cap (BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL) ---- */

/* The froxel block of check_integration's camera and grid (16 x 9 x 32, 1 to 21 deep), lit by a sun and the sky, with
   the global medium (global_density, height fog) and a textureless slab field everywhere (field 0) as asked: the
   global medium lit (albedo 0.8, g 0.2, a faint emission), the field lit with another albedo and phase and a warm
   emission, so that their colours differ. */
static BTBHVolumeFroxelUniforms cap_froxel_block(float global_density, float height_density, float field_density) {
    float view_projection[16];
    float inverse[16];
    float position[3];
    camera(view_projection, position);
    invert(view_projection, inverse);
    BTBHVolumeFroxelUniforms u;
    memset(&u, 0, sizeof(u));
    memcpy(u.inverse_view_projection, inverse, sizeof(inverse));
    memcpy(u.view_projection, view_projection, sizeof(u.view_projection));
    memcpy(u.camera_position, position, sizeof(position));
    u.grid[0] = 16u;
    u.grid[1] = 9u;
    u.grid[2] = 32u;
    u.controls[1] = 1u;
    u.controls[2] = BTBH_VOLUME_CONTROL_NO_TEMPORAL;
    u.depth[0] = 1.0f;
    u.depth[1] = 21.0f;
    u.depth[2] = btbh_volume_curve(1.0f, 21.0f, 0.5f);
    u.global_albedo_density[0] = 0.8f;
    u.global_albedo_density[1] = 0.82f;
    u.global_albedo_density[2] = 0.85f;
    u.global_albedo_density[3] = global_density;
    u.global_emission_g[0] = 0.01f;
    u.global_emission_g[1] = 0.012f;
    u.global_emission_g[2] = 0.02f;
    u.global_emission_g[3] = 0.2f;
    u.height[0] = height_density;
    u.height[1] = 0.5f;
    u.height[2] = 0.8f;
    u.scales[0] = 1.0f;
    u.scales[1] = 1.0f;
    u.sun_direction_energy[0] = 0.3f;
    u.sun_direction_energy[1] = -0.8f;
    u.sun_direction_energy[2] = -0.52f;
    u.sun_direction_energy[3] = 2.0f;
    u.sun_color[0] = 1.0f;
    u.sun_color[1] = 0.95f;
    u.sun_color[2] = 0.85f;
    u.sky[0] = 0.25f;
    u.sky[1] = 0.3f;
    u.sky[2] = 0.4f;
    BTBHGPUSceneVolumeField slab;
    memset(&slab, 0, sizeof(slab));
    slab.bottom = -1.0f;
    slab.top = 2.5f;
    slab.top_softness = 1.0f;
    slab.density = field_density;
    slab.profile_exponent = 1.0f;
    slab.albedo[0] = 0.9f;
    slab.albedo[1] = 0.6f;
    slab.albedo[2] = 0.3f;
    slab.phase_g = -0.3f;
    slab.emission[0] = 0.08f;
    slab.emission[1] = 0.03f;
    slab.emission[2] = 0.01f;
    btbh_volume_pack_field(&slab, &u.fields[0]);
    return u;
}

/* The model down a column by quadrature (doubles; each slice's extinction and source per unit length taken as even over
   it, as the pass takes them; `steps` steps a slice): the global medium's own T_g and light S_g (seen through T_g T_r),
   the rest's T_r and light S_r (seen through T_r max(T_g, 1 - cap)), the global medium's opacity seen through the rest
   A and its part while T_g is above 1 - cap, A_cap; at each slice end (S_r + S_g A_cap / A, T_r max(T_g, 1 - cap))
   past the cap. */
static void cap_quadrature(const float *scatter, const float *emission, const float *visibility, const float *lengths,
    uint32_t count, float cap, float *out) {
    double scattered_r[3] = {0.0, 0.0, 0.0};
    double scattered_g[3] = {0.0, 0.0, 0.0};
    double transmittance_r = 1.0;
    double transmittance_g = 1.0;
    double seen = 0.0;
    double seen_capped = 0.0;
    const double floor_g = 1.0 - (double)cap;
    const uint32_t steps = 4000u;
    for (uint32_t k = 0u; k < count; ++k) {
        const float *h = &scatter[k * 4u];
        const float *e = &emission[k * 4u];
        const bool folded = visibility[k * 4u + 2u] > 0.5f;
        const double sigma = h[3];
        const double sigma_g = folded ? (e[3] < h[3] ? e[3] : h[3]) : 0.0;
        const double sigma_r = sigma - sigma_g;
        double source_g[3];
        double source_r[3];
        for (int channel = 0; channel < 3; ++channel) {
            const double source = folded ? sigma * h[channel] : sigma * h[channel] + e[channel];
            source_g[channel] = folded ? sigma_g * e[channel] : 0.0;
            source_r[channel] = source - source_g[channel] > 0.0 ? source - source_g[channel] : 0.0;
        }
        const double dt = (double)lengths[k] / (double)steps;
        for (uint32_t step = 0u; step < steps; ++step) {
            /* (Midpoint: the transmittances at the step's middle.) */
            const double tg = transmittance_g * exp(-sigma_g * dt * 0.5);
            const double tr = transmittance_r * exp(-sigma_r * dt * 0.5);
            for (int channel = 0; channel < 3; ++channel) {
                scattered_g[channel] += tr * tg * source_g[channel] * dt;
                scattered_r[channel] += tr * (tg > floor_g ? tg : floor_g) * source_r[channel] * dt;
            }
            seen += tr * tg * sigma_g * dt;
            seen_capped += tg > floor_g ? tr * tg * sigma_g * dt : 0.0;
            transmittance_g *= exp(-sigma_g * dt);
            transmittance_r *= exp(-sigma_r * dt);
        }
        const double opacity_g = 1.0 - transmittance_g;
        const double scale = opacity_g > (double)cap && seen > 0.0 ? seen_capped / seen : 1.0;
        for (int channel = 0; channel < 3; ++channel) {
            out[k * 4u + (uint32_t)channel] = (float)(scattered_r[channel] + scattered_g[channel] * scale);
        }
        out[k * 4u + 3u] = (float)(transmittance_r * (transmittance_g > floor_g ? transmittance_g : floor_g));
    }
}

/* The global medium's own cap on the CPU reference: the flag's resolution; the grid's variants down columns against
   the plain passes (the global medium alone: btbh_volume_cap of the plain column; the rest alone: the plain column to
   the bit) and the model's quadrature (both); the analytic tier the same way, and continuous across the cap. */
static void check_global_cap(void) {
    /* The resolution: maximum_opacity with the flag when it caps (0 and 1 cap nothing: the setting draws as without the
       flag); the rest then uncapped. */
    BTBHGPUSceneVolumes setting;
    memset(&setting, 0, sizeof(setting));
    setting.maximum_opacity = 0.4f;
    assert(btbh_volume_global_cap(&setting) == 0.0f && btbh_volume_opacity_cap(&setting) == 0.4f);
    setting.flags = BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
    assert(btbh_volume_global_cap(&setting) == 0.4f && btbh_volume_opacity_cap(&setting) == 1.0f);
    setting.maximum_opacity = 0.0f;
    assert(btbh_volume_global_cap(&setting) == 0.0f && btbh_volume_opacity_cap(&setting) == 1.0f);
    setting.maximum_opacity = 1.0f;
    assert(btbh_volume_global_cap(&setting) == 0.0f && btbh_volume_opacity_cap(&setting) == 1.0f);
    setting.flags = 0u;
    assert(btbh_volume_global_cap(&setting) == 0.0f && btbh_volume_opacity_cap(&setting) == 1.0f);
    /* Accepted with the other bits. */
    BTBHGPUSceneVolume list[1] = {volume_default()};
    BTBHGPUSceneVolumes volumes = volumes_default(list, 1u);
    volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL | BTBH_GPU_SCENE_VOLUMES_GLOBAL_UNLIT |
        BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES | BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
    volumes.maximum_opacity = 0.4f;
    char message[256];
    message[0] = '\0';
    assert(btbh_volume_check(&volumes, message, sizeof(message)));

    /* The grid: three media down six columns, the plain passes against the variants (cap 0.35). */
    const float cap = 0.35f;
    const uint32_t columns[6][2] = {{0u, 0u}, {7u, 4u}, {15u, 8u}, {3u, 7u}, {12u, 2u}, {8u, 6u}};
    double alone_worst = 0.0;
    double mixed_worst = 0.0;
    float strongest_alone = 0.0f;
    float strongest_rest = 0.0f;
    float strongest_mixed = 0.0f;
    uint32_t engaged = 0u;
    for (uint32_t medium = 0u; medium < 3u; ++medium) {
        /* 0: the global medium alone (lit, height fog), 1: the rest alone (the slab), 2: both. */
        const BTBHVolumeFroxelUniforms u = cap_froxel_block(medium != 1u ? 0.05f : 0.0f,
            medium != 1u ? 0.12f : 0.0f, medium != 0u ? 0.35f : 0.0f);
        BTBHVolumeIntegrateUniforms integrate;
        memset(&integrate, 0, sizeof(integrate));
        memcpy(integrate.inverse_view_projection, u.inverse_view_projection, sizeof(u.inverse_view_projection));
        memcpy(integrate.view_projection, u.view_projection, sizeof(u.view_projection));
        memcpy(integrate.grid, u.grid, sizeof(u.grid));
        memcpy(integrate.depth, u.depth, sizeof(u.depth));
        BTBHVolumeIntegrateUniforms capped_integrate = integrate;
        capped_integrate.depth[3] = cap;
        for (uint32_t c = 0u; c < 6u; ++c) {
            const uint32_t i = columns[c][0];
            const uint32_t j = columns[c][1];
            float scatter[32][4];
            float emission[32][4];
            float scatter_v[32][4];
            float emission_v[32][4];
            float visibility[32][4];
            memset(visibility, 0, sizeof(visibility));
            for (uint32_t k = 0u; k < 32u; ++k) {
                btbh_volume_froxel(&u, NULL, i, j, k, 1.0f, no_field, NULL, scatter[k], emission[k]);
                btbh_volume_froxel_global_cap(&u, NULL, i, j, k, 1.0f, no_field, NULL, scatter_v[k], emission_v[k],
                    &visibility[k][1]);
            }
            float integrated[32][4];
            float local[32][4];
            float integrated_v[32][4];
            float local_v[32][4];
            btbh_volume_integrate_column(&integrate, i, j, &scatter[0][0], &emission[0][0], 4u, &integrated[0][0],
                &local[0][0]);
            btbh_volume_integrate_column_global_cap(&capped_integrate, i, j, &scatter_v[0][0], &emission_v[0][0],
                &visibility[0][0], 4u, &integrated_v[0][0], &local_v[0][0]);
            for (uint32_t k = 0u; k < 32u; ++k) {
                assert(local_v[k][0] == local[k][0]);
            }
            if (medium == 1u) {
                /* The rest alone: stored as without the variant, integrated to the bit as without it. */
                assert(memcmp(scatter_v, scatter, sizeof(scatter)) == 0);
                assert(memcmp(emission_v, emission, sizeof(emission)) == 0);
                for (uint32_t k = 0u; k < 32u; ++k) {
                    assert(visibility[k][1] == 0.0f && visibility[k][2] == 0.0f);
                }
                assert(memcmp(integrated_v, integrated, sizeof(integrated)) == 0);
                strongest_rest = 1.0f - integrated_v[31][3] > strongest_rest ? 1.0f - integrated_v[31][3]
                                                                              : strongest_rest;
                continue;
            }
            if (medium == 0u) {
                /* The global medium alone: every froxel its own (its source the froxel's, its extinction the whole),
                   the column btbh_volume_cap of the plain
                   one (within the folded light's rounding, half float's). */
                for (uint32_t k = 0u; k < 32u; ++k) {
                    assert(visibility[k][2] == 1.0f && visibility[k][1] == 0.0f &&
                        memcmp(scatter_v[k], emission_v[k], 4u * sizeof(float)) == 0);
                    float expected[4];
                    memcpy(expected, integrated[k], sizeof(expected));
                    btbh_volume_cap(cap, expected);
                    for (int channel = 0; channel < 4; ++channel) {
                        const double error = fabs((double)integrated_v[k][channel] - (double)expected[channel]) /
                            (fabs((double)expected[channel]) + 1.0e-3);
                        alone_worst = error > alone_worst ? error : alone_worst;
                    }
                    assert(1.0f - integrated_v[k][3] <= cap + 1.0e-6f);
                }
                engaged += 1.0f - integrated[31][3] > cap ? 1u : 0u;
                strongest_alone = 1.0f - integrated_v[31][3] > strongest_alone ? 1.0f - integrated_v[31][3]
                                                                               : strongest_alone;
                continue;
            }
            /* Both: against the model's quadrature on the variant's own froxels (only the integration counts). */
            float lengths[32];
            BTBHVolumeRay ray;
            assert(btbh_volume_ray(u.inverse_view_projection, u.view_projection,
                2.0f * (((float)i + 0.5f) / 16.0f) - 1.0f, 1.0f - 2.0f * (((float)j + 0.5f) / 9.0f), &ray));
            const float per_depth = btbh_volume_ray_length_per_depth(&ray);
            uint32_t mixed_froxels = 0u;
            for (uint32_t k = 0u; k < 32u; ++k) {
                lengths[k] = (btbh_volume_depth_at(u.depth, (float)(k + 1u) / 32.0f) -
                    btbh_volume_depth_at(u.depth, (float)k / 32.0f)) * per_depth;
                mixed_froxels += visibility[k][2] == 1.0f && emission_v[k][3] < scatter_v[k][3] ? 1u : 0u;
            }
            float model[32][4];
            cap_quadrature(&scatter_v[0][0], &emission_v[0][0], &visibility[0][0], lengths, 32u, cap, &model[0][0]);
            for (uint32_t k = 0u; k < 32u; ++k) {
                for (int channel = 0; channel < 4; ++channel) {
                    const double error = fabs((double)integrated_v[k][channel] - (double)model[k][channel]) /
                        (fabs((double)model[k][channel]) + 1.0e-3);
                    mixed_worst = error > mixed_worst ? error : mixed_worst;
                }
            }
            strongest_mixed = 1.0f - integrated_v[31][3] > strongest_mixed ? 1.0f - integrated_v[31][3]
                                                                           : strongest_mixed;
            /* (Every column crosses froxels holding both, below the slab's top.) */
            assert(mixed_froxels > 0u || j < 4u);
        }
    }
    /* The global medium's colour and extinction in a froxel it shares with a field of its albedo, phase and emission
       per density: the froxel's colour (its whole source per unit extinction) in every channel, and its own extinction
       (within half float's rounding). */
    double source_share_worst = 0.0;
    uint32_t shared_froxels = 0u;
    {
        BTBHVolumeFroxelUniforms u = cap_froxel_block(0.05f, 0.0f, 0.3f);
        BTBHGPUSceneVolumeField same;
        memset(&same, 0, sizeof(same));
        same.bottom = -1.0f;
        same.top = 2.5f;
        same.top_softness = 1.0f;
        same.density = 0.3f;
        same.profile_exponent = 1.0f;
        memcpy(same.albedo, u.global_albedo_density, sizeof(same.albedo));
        same.phase_g = u.global_emission_g[3];
        memcpy(same.emission, u.global_emission_g, sizeof(same.emission));
        btbh_volume_pack_field(&same, &u.fields[0]);
        for (uint32_t k = 0u; k < 32u; ++k) {
            float scatter_v[4];
            float emission_v[4];
            float stored[2] = {0.0f, 0.0f};
            btbh_volume_froxel_global_cap(&u, NULL, 7u, 6u, k, 1.0f, no_field, NULL, scatter_v, emission_v, stored);
            if (!(stored[1] == 1.0f && emission_v[3] < scatter_v[3])) {
                continue;
            }
            assert(fabs((double)emission_v[3] - 0.05) <= 0.05 * 1.0e-3);
            for (int channel = 0; channel < 3; ++channel) {
                const double error = fabs((double)emission_v[channel] / (double)scatter_v[channel] - 1.0);
                source_share_worst = error > source_share_worst ? error : source_share_worst;
            }
            shared_froxels += 1u;
        }
    }
    assert(shared_froxels >= 4u && source_share_worst < 1.0e-3);
    /* The cap engaged in most columns of the global medium alone; the rest alone and both pass it, uncapped. */
    assert(engaged >= 4u && strongest_alone <= cap + 1.0e-6f && strongest_alone > cap - 1.0e-4f);
    assert(strongest_rest > cap + 0.2f && strongest_mixed > cap + 0.2f);
    assert(alone_worst < 1.0e-3);
    assert(mixed_worst < 1.0e-5);

    /* The analytic tier: a uniform global medium (density dg, unlit, colour cg) and an along-view field everywhere
       (density dr, unlit, colour cr), cap 0.35, from 1 deep to a point 13 deep on a column's ray. */
    float view_projection[16];
    float inverse[16];
    float position[3];
    camera(view_projection, position);
    invert(view_projection, inverse);
    BTBHVolumeRay ray;
    assert(btbh_volume_ray(inverse, view_projection, 2.0f * (7.5f / 16.0f) - 1.0f, 1.0f - 2.0f * (4.5f / 9.0f), &ray));
    const float z = 13.0f;
    float point[3];
    btbh_volume_ray_at(&ray, z, point);
    const float length = (z - 1.0f) * btbh_volume_ray_length_per_depth(&ray);
    BTBHGPUSceneVolumeField everywhere;
    memset(&everywhere, 0, sizeof(everywhere));
    everywhere.bottom = -100.0f;
    everywhere.top = 100.0f;
    everywhere.emission[0] = 0.9f;
    everywhere.emission[1] = 0.3f;
    everywhere.emission[2] = 0.1f;
    everywhere.flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT;
    const float cg[3] = {0.5f, 0.6f, 0.8f};
    double analytic_worst = 0.0;
    float analytic_alone_worst = 0.0f;
    for (uint32_t medium = 0u; medium < 3u; ++medium) {
        for (uint32_t thickness = 0u; thickness < 4u; ++thickness) {
            const float dg = medium != 1u ? 0.01f + 0.03f * (float)thickness : 0.0f;
            const float dr = medium != 0u ? 0.02f + 0.04f * (float)thickness : 0.0f;
            BTBHVolumeAnalyticUniforms a;
            memset(&a, 0, sizeof(a));
            memcpy(a.inverse_view_projection, inverse, sizeof(inverse));
            memcpy(a.camera_position, position, sizeof(position));
            a.camera_position[3] = 1.0f;
            a.depth[0] = 1.0f;
            a.depth[1] = 21.0f;
            memcpy(a.global_emission_g, cg, sizeof(cg));
            a.global_albedo_density[3] = dg;
            a.height[3] = 1.0f;
            a.controls[0] = 1u;
            everywhere.density = dr;
            btbh_volume_pack_field(&everywhere, &a.fields[0]);
            float without[4];
            btbh_volume_analytic(&a, point, z, no_field, NULL, without);
            a.scales[1] = cap;
            float with[4];
            btbh_volume_analytic(&a, point, z, no_field, NULL, with);
            if (medium == 1u) {
                /* The rest alone: the pixel without the cap, to the bit. */
                assert(memcmp(with, without, sizeof(with)) == 0);
                continue;
            }
            if (medium == 0u) {
                /* The global medium alone: what maximum_opacity alone makes of it (the old cap on everything). */
                BTBHVolumeAnalyticUniforms old = a;
                old.scales[1] = 0.0f;
                old.camera_position[3] = cap;
                float capped[4];
                btbh_volume_analytic(&old, point, z, no_field, NULL, capped);
                for (int channel = 0; channel < 4; ++channel) {
                    const float error = fabsf(with[channel] - capped[channel]);
                    analytic_alone_worst = error > analytic_alone_worst ? error : analytic_alone_worst;
                }
                continue;
            }
            /* Both: the evenly mixed model by quadrature over the ray's share v. */
            const double tau_g = (double)dg * (double)length;
            const double tau_r = (double)dr * (double)length;
            const double floor_g = 1.0 - (double)cap;
            double s_g_capped = 0.0;
            double s_r = 0.0;
            const uint32_t steps = 200000u;
            /* (The global medium's light: what it sends short of the cap, over v up to v*.) */
            const double reach = tau_g > -log(floor_g) ? -log(floor_g) / tau_g : 1.0;
            for (uint32_t step = 0u; step < steps; ++step) {
                const double v = ((double)step + 0.5) / (double)steps;
                const double tg = exp(-v * tau_g);
                const double tr = exp(-v * tau_r);
                const double w = reach * v;
                s_g_capped += exp(-w * (tau_g + tau_r)) * tau_g * reach / (double)steps;
                s_r += (tg > floor_g ? tg : floor_g) * tr * tau_r / (double)steps;
            }
            const double t = exp(-tau_r) * (exp(-tau_g) > floor_g ? exp(-tau_g) : floor_g);
            for (int channel = 0; channel < 3; ++channel) {
                const double expected = s_g_capped * cg[channel] + s_r * everywhere.emission[channel];
                const double error = fabs((double)with[channel] - expected) / (expected + 1.0e-3);
                analytic_worst = error > analytic_worst ? error : analytic_worst;
            }
            const double error = fabs((double)with[3] - t) / (t + 1.0e-3);
            analytic_worst = error > analytic_worst ? error : analytic_worst;
        }
    }
    assert(analytic_alone_worst < 2.0e-6f);
    assert(analytic_worst < 1.0e-6);
    /* Continuous across the cap: the global medium's opacity just short of it and just past it, with the field. */
    float continuity = 0.0f;
    {
        const float tau_cap = -logf(1.0f - cap);
        float sides[2][4];
        for (uint32_t side = 0u; side < 2u; ++side) {
            BTBHVolumeAnalyticUniforms a;
            memset(&a, 0, sizeof(a));
            memcpy(a.inverse_view_projection, inverse, sizeof(inverse));
            memcpy(a.camera_position, position, sizeof(position));
            a.camera_position[3] = 1.0f;
            a.depth[0] = 1.0f;
            a.depth[1] = 21.0f;
            memcpy(a.global_emission_g, cg, sizeof(cg));
            a.global_albedo_density[3] = tau_cap / length * (side == 0u ? 0.9999f : 1.0001f);
            a.height[3] = 1.0f;
            a.scales[1] = cap;
            everywhere.density = 0.05f;
            btbh_volume_pack_field(&everywhere, &a.fields[0]);
            btbh_volume_analytic(&a, point, z, no_field, NULL, sides[side]);
        }
        for (int channel = 0; channel < 4; ++channel) {
            const float jump = fabsf(sides[1][channel] - sides[0][channel]);
            continuity = jump > continuity ? jump : continuity;
        }
        assert(continuity < 5.0e-5f);
    }
    printf("global cap: the flag's resolution; the grid's variants down 6 columns: the global medium alone the plain "
           "column capped within %.1e (opacity at most %.4f, the cap %.2f), the rest alone the plain column to the bit "
           "(opacity up to %.3f), both within %.1e of the model's quadrature (opacity up to %.3f); its colour in a "
           "like-coloured froxel within %.1e of the froxel's (%u froxels); the analytic tier alone within "
           "%.1e of maximum_opacity's cap, the rest alone to the bit, both within %.1e of the evenly mixed model, "
           "continuous across the cap (%.1e)\n",
        alone_worst, (double)strongest_alone, (double)cap, (double)strongest_rest, mixed_worst,
        (double)strongest_mixed, source_share_worst, shared_froxels, (double)analytic_alone_worst, analytic_worst,
        (double)continuity);
}

/* (The review's finding 1) haze in front of a field is not dimmed by haze the field hides: the global medium's light,
   past its cap, is what it sent short of the cap (A_cap / A of its light), so with a colour of 1 it never falls with
   depth. The reviewer's cases at cap 0.35, the haze white and unlit, the field black: haze to T_g 0.861, a field to
   T_r 0.1, then thick haze (the light goes 0.139, then 0.160 = 0.139 + 0.1 (0.861 - 0.65) and stays; the old scale
   took it down to 0.079); haze and field evenly mixed at equal densities (0.289 = (1 - 0.65^2) / 2 from the cap on; the
   old scale fell to 0.175), down a column of the grid's variant and at ANALYTIC. */
static void check_global_cap_review(void) {
    float view_projection[16];
    float inverse[16];
    float position[3];
    camera(view_projection, position);
    invert(view_projection, inverse);
    const float cap = 0.35f;
    BTBHVolumeIntegrateUniforms integrate;
    memset(&integrate, 0, sizeof(integrate));
    memcpy(integrate.inverse_view_projection, inverse, sizeof(inverse));
    memcpy(integrate.view_projection, view_projection, sizeof(view_projection));
    integrate.grid[0] = 16u;
    integrate.grid[1] = 9u;
    integrate.grid[2] = 32u;
    integrate.depth[0] = 1.0f;
    integrate.depth[1] = 21.0f;
    integrate.depth[2] = 0.0f;
    integrate.depth[3] = cap;
    BTBHVolumeRay ray;
    assert(btbh_volume_ray(inverse, view_projection, 2.0f * (7.5f / 16.0f) - 1.0f, 1.0f - 2.0f * (4.5f / 9.0f), &ray));
    const float per_depth = btbh_volume_ray_length_per_depth(&ray);
    float lengths[32];
    for (uint32_t k = 0u; k < 32u; ++k) {
        lengths[k] = (btbh_volume_depth_at(integrate.depth, (float)(k + 1u) / 32.0f) -
            btbh_volume_depth_at(integrate.depth, (float)k / 32.0f)) * per_depth;
    }
    float grid_fall[2] = {0.0f, 0.0f};
    float grid_end[2] = {0.0f, 0.0f};
    for (uint32_t which = 0u; which < 2u; ++which) {
        float scatter[32][4];
        float emission[32][4];
        float visibility[32][4];
        memset(scatter, 0, sizeof(scatter));
        memset(emission, 0, sizeof(emission));
        memset(visibility, 0, sizeof(visibility));
        for (uint32_t k = 0u; k < 32u; ++k) {
            if (which == 0u) {
                /* Slices 0-7 the haze to T_g 0.861, 8-11 the field to T_r 0.1, 12-31 the haze, 3 deep in all. */
                const bool field = k >= 8u && k < 12u;
                float span = 0.0f;
                for (uint32_t other = k < 8u ? 0u : (field ? 8u : 12u); other < (k < 8u ? 8u : (field ? 12u : 32u));
                     ++other) {
                    span += lengths[other];
                }
                const float depth = k < 8u ? -logf(0.861f) : (field ? logf(10.0f) : 3.0f);
                scatter[k][3] = depth / span;
                if (!field) {
                    for (int channel = 0; channel < 3; ++channel) {
                        scatter[k][channel] = 1.0f;
                        emission[k][channel] = 1.0f;
                    }
                    emission[k][3] = scatter[k][3];
                    visibility[k][2] = 1.0f;
                }
            } else {
                /* The two evenly mixed, each 3 deep over the column: half of every froxel's extinction the haze's
                   (its colour 1), its source the haze's alone. */
                float span = 0.0f;
                for (uint32_t other = 0u; other < 32u; ++other) {
                    span += lengths[other];
                }
                scatter[k][3] = 6.0f / span;
                for (int channel = 0; channel < 3; ++channel) {
                    scatter[k][channel] = 0.5f;
                    emission[k][channel] = 1.0f;
                }
                emission[k][3] = 0.5f * scatter[k][3];
                visibility[k][2] = 1.0f;
            }
        }
        float integrated[32][4];
        btbh_volume_integrate_column_global_cap(&integrate, 7u, 4u, &scatter[0][0], &emission[0][0], &visibility[0][0],
            4u, &integrated[0][0], NULL);
        /* The light at each slice end never falls (beyond rounding); from the cap on it is A_cap. */
        const float expected = which == 0u ? 0.139f + 0.1f * (0.861f - (1.0f - cap))
                                           : 0.5f * (1.0f - (1.0f - cap) * (1.0f - cap));
        for (uint32_t k = 1u; k < 32u; ++k) {
            const float fall = integrated[k - 1u][0] - integrated[k][0];
            grid_fall[which] = fall > grid_fall[which] ? fall : grid_fall[which];
        }
        grid_end[which] = integrated[31][0];
        assert(fabsf(integrated[31][0] - expected) < 2.0e-4f);
        assert(fabsf(integrated[31][3] - (which == 0u ? 0.1f : expf(-3.0f)) * (1.0f - cap)) < 1.0e-4f);
    }
    assert(grid_fall[0] < 1.0e-6f && grid_fall[1] < 1.0e-6f);
    /* ANALYTIC: the evenly mixed case along one ray, ever deeper. */
    BTBHVolumeRay axis;
    assert(btbh_volume_ray(inverse, view_projection, 0.0f, 0.0f, &axis));
    BTBHGPUSceneVolumeField black;
    memset(&black, 0, sizeof(black));
    black.bottom = -1000.0f;
    black.top = 1000.0f;
    black.density = 0.15f;
    black.flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT;
    BTBHVolumeAnalyticUniforms a;
    memset(&a, 0, sizeof(a));
    memcpy(a.inverse_view_projection, inverse, sizeof(inverse));
    memcpy(a.camera_position, position, sizeof(position));
    a.camera_position[3] = 1.0f;
    a.depth[0] = 1.0f;
    a.depth[1] = 60.0f;
    a.global_albedo_density[3] = 0.15f;
    a.global_emission_g[0] = 1.0f;
    a.global_emission_g[1] = 1.0f;
    a.global_emission_g[2] = 1.0f;
    a.height[3] = 1.0f;
    a.scales[1] = cap;
    a.controls[0] = 1u;
    btbh_volume_pack_field(&black, &a.fields[0]);
    float analytic_fall = 0.0f;
    float previous = 0.0f;
    float analytic_end = 0.0f;
    for (uint32_t index = 0u; index < 60u; ++index) {
        const float z = 1.5f + 0.95f * (float)index;
        float point[3];
        btbh_volume_ray_at(&axis, z, point);
        float out[4];
        btbh_volume_analytic(&a, point, z, no_field, NULL, out);
        analytic_fall = previous - out[0] > analytic_fall ? previous - out[0] : analytic_fall;
        previous = out[0];
        analytic_end = out[0];
    }
    const float mixed = 0.5f * (1.0f - (1.0f - cap) * (1.0f - cap));
    assert(analytic_fall < 1.0e-6f && fabsf(analytic_end - mixed) < 1.0e-5f);
    printf("global cap, the review's cases: haze, a field to 0.1, haze: the grid's light ends at %.4f (A_cap %.4f), "
           "never falling (by %.1e at most); haze and field evenly mixed: %.4f (%.4f), falling by %.1e at most; "
           "ANALYTIC evenly mixed %.5f (%.5f), falling by %.1e at most\n", (double)grid_end[0],
        (double)(0.139f + 0.1f * (0.861f - (1.0f - cap))), (double)grid_fall[0], (double)grid_end[1], (double)mixed,
        (double)grid_fall[1], (double)analytic_end, (double)mixed, (double)analytic_fall);
}

/* The HDR composite's capped distance fog at view depth d: min(1 - exp(-((d - start) density)^2), cap). */
static double composite_fog(double d, double start, double density, double cap) {
    const double x = d > start ? (d - start) * density : 0.0;
    const double amount = 1.0 - exp(-x * x);
    return amount < cap ? amount : cap;
}

/* Composite parity on the CPU reference: the 0.19.1 recipe (global_density 2 ramp density^2, the start the
   composite's, the ramp reaching far) with the flag and maximum_opacity = fog_maximum_opacity, unlit in the fog's
   colour, along the view's axis: the analytic tier at 40 depths and the grid's variants down the axis's column
   (17 x 9 x 48, even slices) at every slice end against the composite's capped fog (its amount and its colour times
   it). */
static void check_composite_parity(void) {
    const float far_distance = 24.0f;
    const uint8_t start_byte = 32u;
    const float start = far_distance * (float)start_byte / 255.0f;
    const float ramp = far_distance * (float)(255u - start_byte) / 255.0f;
    const float density = 0.12f;
    const float fog_cap = 0.45f;
    const float fog_colour[3] = {0.6f, 0.65f, 0.72f};
    BTBHGPUSceneVolumes setting;
    memset(&setting, 0, sizeof(setting));
    setting.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    setting.flags = BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL | BTBH_GPU_SCENE_VOLUMES_GLOBAL_UNLIT;
    setting.far_distance = far_distance;
    setting.near_distance = 0.5f;
    setting.maximum_opacity = fog_cap;
    setting.global_start = start_byte;
    setting.global_ramp = (uint8_t)(255u - start_byte);
    setting.global_density = 2.0f * ramp * density * density;
    memcpy(setting.global_emission, fog_colour, sizeof(fog_colour));
    char message[256];
    message[0] = '\0';
    assert(btbh_volume_check(&setting, message, sizeof(message)));
    float haze_start = 0.0f;
    float haze_ramp = 0.0f;
    btbh_volume_haze(&setting, &haze_start, &haze_ramp);
    const float global_cap = btbh_volume_global_cap(&setting);
    assert(global_cap == fog_cap && btbh_volume_opacity_cap(&setting) == 1.0f);
    float view_projection[16];
    float inverse[16];
    float position[3];
    camera(view_projection, position);
    invert(view_projection, inverse);
    /* The analytic tier, packed as the renderer packs it, at points on the axis (the view depth is the distance). */
    BTBHVolumeAnalyticUniforms a;
    memset(&a, 0, sizeof(a));
    memcpy(a.inverse_view_projection, inverse, sizeof(inverse));
    memcpy(a.camera_position, position, sizeof(position));
    a.camera_position[3] = btbh_volume_opacity_cap(&setting);
    a.depth[0] = setting.near_distance;
    a.depth[1] = setting.far_distance;
    a.depth[2] = haze_start;
    a.depth[3] = haze_ramp;
    memcpy(a.global_albedo_density, setting.global_albedo, sizeof(setting.global_albedo));
    a.global_albedo_density[3] = setting.global_density;
    memcpy(a.global_emission_g, setting.global_emission, sizeof(setting.global_emission));
    a.height[3] = 1.0f;
    a.scales[0] = 1.0f;
    a.scales[1] = global_cap;
    a.controls[0] = 1u;
    const float forward[3] = {0.0f, -0.70710678f, -0.70710678f};
    double analytic_worst = 0.0;
    uint32_t capped = 0u;
    for (uint32_t index = 0u; index < 40u; ++index) {
        const float d = setting.near_distance + (far_distance - setting.near_distance) * ((float)index + 0.5f) / 40.0f;
        const float point[3] = {position[0] + forward[0] * d, position[1] + forward[1] * d,
            position[2] + forward[2] * d};
        float out[4];
        btbh_volume_analytic(&a, point, d, no_field, NULL, out);
        const double amount = composite_fog(d, start, density, fog_cap);
        capped += amount >= (double)fog_cap ? 1u : 0u;
        analytic_worst = fmax(analytic_worst, fabs((double)out[3] - (1.0 - amount)));
        for (int channel = 0; channel < 3; ++channel) {
            analytic_worst = fmax(analytic_worst, fabs((double)out[channel] - fog_colour[channel] * amount));
        }
    }
    assert(capped >= 10u && capped <= 30u);
    assert(analytic_worst < 1.0e-6);
    /* The grid: the axis's column (17 x 9: column 8, row 4 is on it), even slices from near to far. */
    BTBHVolumeFroxelUniforms u;
    memset(&u, 0, sizeof(u));
    memcpy(u.inverse_view_projection, inverse, sizeof(inverse));
    memcpy(u.view_projection, view_projection, sizeof(u.view_projection));
    memcpy(u.camera_position, position, sizeof(position));
    u.grid[0] = 17u;
    u.grid[1] = 9u;
    u.grid[2] = 48u;
    u.controls[1] = 1u;
    u.controls[2] = BTBH_VOLUME_CONTROL_NO_TEMPORAL | BTBH_VOLUME_CONTROL_GLOBAL_UNLIT;
    u.depth[0] = setting.near_distance;
    u.depth[1] = setting.far_distance;
    u.depth[2] = btbh_volume_curve(setting.near_distance, setting.far_distance, 0.0f);
    u.global_albedo_density[3] = setting.global_density;
    memcpy(u.global_emission_g, setting.global_emission, sizeof(setting.global_emission));
    u.height[3] = haze_start;
    u.scales[0] = 1.0f;
    u.scales[3] = haze_ramp;
    BTBHVolumeIntegrateUniforms integrate;
    memset(&integrate, 0, sizeof(integrate));
    memcpy(integrate.inverse_view_projection, inverse, sizeof(inverse));
    memcpy(integrate.view_projection, view_projection, sizeof(view_projection));
    memcpy(integrate.grid, u.grid, sizeof(u.grid));
    memcpy(integrate.depth, u.depth, sizeof(u.depth));
    integrate.depth[3] = global_cap;
    float scatter[48][4];
    float emission[48][4];
    float visibility[48][4];
    memset(visibility, 0, sizeof(visibility));
    for (uint32_t k = 0u; k < 48u; ++k) {
        btbh_volume_froxel_global_cap(&u, NULL, 8u, 4u, k, 1.0f, no_field, NULL, scatter[k], emission[k],
            &visibility[k][1]);
    }
    float integrated[48][4];
    float local[48][4];
    btbh_volume_integrate_column_global_cap(&integrate, 8u, 4u, &scatter[0][0], &emission[0][0], &visibility[0][0], 4u,
        &integrated[0][0], &local[0][0]);
    double grid_worst = 0.0;
    for (uint32_t k = 0u; k < 48u; ++k) {
        const float d = btbh_volume_depth_at(u.depth, (float)(k + 1u) / 48.0f);
        const double amount = composite_fog(d, start, density, fog_cap);
        grid_worst = fmax(grid_worst, fabs((double)integrated[k][3] - (1.0 - amount)));
        for (int channel = 0; channel < 3; ++channel) {
            grid_worst = fmax(grid_worst, fabs((double)integrated[k][channel] - fog_colour[channel] * amount));
        }
    }
    assert(grid_worst < 5.0e-4);
    printf("composite parity: the recipe (start %.2f, ramp %.2f, density %.3f, cap %.2f) along the axis: the analytic "
           "tier within %.1e of the composite's capped fog at 40 depths (%u capped), the grid's column within %.1e at "
           "48 slice ends\n", (double)start, (double)ramp, (double)setting.global_density, (double)fog_cap,
        analytic_worst, capped, grid_worst);
}

/* ---- The heightfield anchor (RFC 0019 phase 2, since 0.29.0) ---- */

#if !defined(BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR)
#error "BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR"
#endif
_Static_assert(BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT == 32, "the field's anchor bit (0.29.0)");
_Static_assert(sizeof(BTBHVolumeAnchorUniforms) == 32u, "the anchor's block is two float4");
_Static_assert(sizeof(BTBHVolumeFroxelAnchorUniforms) == 3056u + 32u, "the froxel block, then the anchor's");
_Static_assert(sizeof(BTBHVolumeAnalyticAnchorUniforms) == 480u + 32u, "the analytic block, then the anchor's");
_Static_assert(offsetof(BTBHVolumeFroxelAnchorUniforms, anchor) == 3056u, "the anchor after the froxel block");
_Static_assert(offsetof(BTBHVolumeAnalyticAnchorUniforms, anchor) == 480u, "the anchor after the analytic block");

/* A heightfield of `width` x `height` samples (texel centres at (i + 0.5) / width), read bilinearly with clamped edges,
   as the GPU reads it. */
typedef struct AnchorField {
    const float *heights;
    uint32_t width;
    uint32_t height;
} AnchorField;

static float anchor_field_read(void *context, float u, float v) {
    const AnchorField *field = (const AnchorField *)context;
    const float x = u * (float)field->width - 0.5f;
    const float y = v * (float)field->height - 0.5f;
    const float fx = floorf(x);
    const float fy = floorf(y);
    const float tx = x - fx;
    const float ty = y - fy;
    int i0 = (int)fx;
    int j0 = (int)fy;
    int i1 = i0 + 1;
    int j1 = j0 + 1;
    const int last_i = (int)field->width - 1;
    const int last_j = (int)field->height - 1;
    i0 = i0 < 0 ? 0 : (i0 > last_i ? last_i : i0);
    i1 = i1 < 0 ? 0 : (i1 > last_i ? last_i : i1);
    j0 = j0 < 0 ? 0 : (j0 > last_j ? last_j : j0);
    j1 = j1 < 0 ? 0 : (j1 > last_j ? last_j : j1);
    const float a = field->heights[j0 * (int)field->width + i0];
    const float b = field->heights[j0 * (int)field->width + i1];
    const float c = field->heights[j1 * (int)field->width + i0];
    const float d = field->heights[j1 * (int)field->width + i1];
    const float top = a + (b - a) * tx;
    const float bottom = c + (d - c) * tx;
    return top + (bottom - top) * ty;
}

/* The lift for a lattice of samples a unit apart from (x0, z0): sample (i, j) at (x0 + i, z0 + j) (btbh_gpu.h's
   btbh_gpu_window_heightfield_create). */
static BTBHGPUSceneHeightLift anchor_lift(uint32_t width, uint32_t height, float x0, float z0) {
    BTBHGPUSceneHeightLift lift;
    memset(&lift, 0, sizeof(lift));
    lift.heightfield = (BTBHGPUTexture *)(uintptr_t)1u;
    lift.world_to_uv[0] = 1.0f / (float)width;
    lift.world_to_uv[1] = 1.0f / (float)height;
    lift.world_to_uv[2] = 0.5f / (float)width - x0 / (float)width;
    lift.world_to_uv[3] = 0.5f / (float)height - z0 / (float)height;
    return lift;
}

/* The ray's first meeting with the surface by fine even steps (half a millimetre along y, the crossing interpolated
   in the last), for the search's answer to be measured against. */
static float anchor_brute_t(const BTBHVolumeAnchorUniforms *a, float anchor, const float c[3], const float p[3],
    AnchorField *field) {
    const float d[3] = {p[0] - c[0], p[1] - c[1], p[2] - c[2]};
    const double step = 0.0005 / fabs((double)d[1]);
    float previous = btbh_volume_anchor_above(a, anchor, c, d, 0.0f, anchor_field_read, field);
    for (uint32_t n = 1u; n < 1000000u; ++n) {
        const float t = (float)(step * (double)n);
        const float f = btbh_volume_anchor_above(a, anchor, c, d, t, anchor_field_read, field);
        if (f <= 0.0f) {
            return t - (float)step * f / (f - previous);
        }
        previous = f;
    }
    return -1.0f;
}

static void check_anchor(void) {
    /* The refusal: ANCHOR_LIFT needs ALONG_VIEW. */
    {
        BTBHGPUSceneVolumes volumes;
        memset(&volumes, 0, sizeof(volumes));
        volumes.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
        volumes.far_distance = 50.0f;
        volumes.fields[0].density = 1.0f;
        volumes.fields[0].top = 1.0f;
        volumes.fields[0].flags = BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
        char message[256];
        assert(!btbh_volume_check(&volumes, message, sizeof(message)));
        assert(strstr(message, "ANCHOR_LIFT without ALONG_VIEW") != NULL);
        volumes.fields[0].flags |= BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW;
        assert(btbh_volume_check(&volumes, message, sizeof(message)));
        assert(btbh_volume_anchored(&volumes));
        volumes.fields[0].density = 0.0f;
        assert(!btbh_volume_anchored(&volumes));
        volumes.fields[1] = volumes.fields[0];
        volumes.fields[1].density = 0.5f;
        volumes.fields[1].flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW;
        assert(!btbh_volume_anchored(&volumes));
        volumes.fields[1].flags |= BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
        assert(btbh_volume_anchored(&volumes));
        /* (Bit 6 is ANCHOR_SLAB since 0.32.0; bit 7 stays refused.) */
        volumes.fields[1].flags = 1u << 7;
        assert(!btbh_volume_check(&volumes, message, sizeof(message)));
    }
    /* The block: the scale (0 is 1, a negative one turns the span over), the offset, the span widened. */
    {
        BTBHGPUSceneHeightLift lift = anchor_lift(4u, 4u, 0.0f, 0.0f);
        lift.height_offset = 1.5f;
        BTBHVolumeAnchorUniforms a;
        btbh_volume_pack_anchor(&lift, -2.0f, 3.0f, &a);
        assert(a.lift[0] == 1.0f && a.lift[1] == 1.5f);
        assert(fabsf(a.lift[2] - (-0.5f - 0.001f - 0.0001f * 4.5f)) < 1.0e-6f);
        assert(fabsf(a.lift[3] - (4.5f + 0.001f + 0.0001f * 4.5f)) < 1.0e-6f);
        assert(memcmp(a.uv, lift.world_to_uv, sizeof(a.uv)) == 0);
        lift.height_scale = -2.0f;
        btbh_volume_pack_anchor(&lift, -2.0f, 3.0f, &a);
        assert(a.lift[0] == -2.0f && a.lift[2] < -4.5f && a.lift[3] > 5.5f && a.lift[3] < 5.51f);
    }
    /* A flat heightfield lifts nothing: the plane's point, a millimetre at most off over the views of a camera 9 units
       up. */
    {
        float flat[16];
        for (uint32_t index = 0u; index < 16u; ++index) {
            flat[index] = 0.0f;
        }
        AnchorField field = {flat, 4u, 4u};
        const BTBHGPUSceneHeightLift lift = anchor_lift(4u, 4u, 0.0f, 0.0f);
        BTBHVolumeAnchorUniforms a;
        btbh_volume_pack_anchor(&lift, 0.0f, 0.0f, &a);
        BTBHVolumeFieldUniforms plane;
        memset(&plane, 0, sizeof(plane));
        plane.misc[1] = 0.35f;
        plane.info[1] = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW;
        BTBHVolumeFieldUniforms lifted = plane;
        lifted.info[1] |= BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
        const float c[3] = {1.0f, 9.0f, 12.0f};
        float worst = 0.0f;
        for (int k = 0; k < 64; ++k) {
            const float p[3] = {-6.0f + 0.2f * (float)k, 2.0f - 0.05f * (float)k, 3.0f - 0.1f * (float)k};
            float xz_plane[2];
            float xz_lifted[2];
            btbh_volume_field_point(&plane, c, p, xz_plane);
            btbh_volume_anchor_field_point(&lifted, &a, anchor_field_read, &field, c, p, xz_lifted);
            worst = fmaxf(worst, fmaxf(fabsf(xz_plane[0] - xz_lifted[0]), fabsf(xz_plane[1] - xz_lifted[1])));
            /* Without the bit, or without an anchor, the plane's point to the bit. */
            btbh_volume_anchor_field_point(&plane, &a, anchor_field_read, &field, c, p, xz_lifted);
            assert(xz_lifted[0] == xz_plane[0] && xz_lifted[1] == xz_plane[1]);
            btbh_volume_anchor_field_point(&lifted, NULL, anchor_field_read, &field, c, p, xz_lifted);
            assert(xz_lifted[0] == xz_plane[0] && xz_lifted[1] == xz_plane[1]);
        }
        assert(worst < 0.001f);
        printf("anchor: a flat heightfield reads the plane's point, %.6f at most off\n", (double)worst);
        /* (Review 1's N1) A large anchor_height over the flat heightfield still spans a step in float (the span
           widens by a ten-thousandth of it): the plane's point within float's precision there, not the point's own
           x, z. */
        /* (Past 32,768, where float's step, 0.0039, is wider than the lift's 2 mm span without the widening.) */
        const float anchors[3] = {-5.0e4f, 5.0e4f, 1.0e5f};
        for (uint32_t which = 0u; which < 3u; ++which) {
            BTBHVolumeFieldUniforms high = lifted;
            high.misc[1] = anchors[which];
            BTBHVolumeFieldUniforms high_plane = plane;
            high_plane.misc[1] = anchors[which];
            const float eye[3] = {1.0f, anchors[which] + 9.0f, 12.0f};
            const float p[3] = {-2.0f, anchors[which] + 2.0f, 3.0f};
            float xz_plane[2];
            float xz_lifted[2];
            btbh_volume_field_point(&high_plane, eye, p, xz_plane);
            btbh_volume_anchor_field_point(&high, &a, anchor_field_read, &field, eye, p, xz_lifted);
            const float off = fmaxf(fabsf(xz_plane[0] - xz_lifted[0]), fabsf(xz_plane[1] - xz_lifted[1]));
            const float span = fmaxf(fabsf(xz_plane[0] - p[0]), fabsf(xz_plane[1] - p[2]));
            printf("anchor: anchor_height %g over a flat heightfield, %.4f off the plane's point (p's own %.2f)\n",
                (double)anchors[which], (double)off, (double)span);
            assert(off < 0.05f && span > 1.0f);
        }
    }
    /* Two levels (0 for x < 8, 2.5 from x 10 on, a ramp between), a sample a unit, 24 x 16 from (-4, -4): every ray of
       a camera looking down meets the surface where fine steps find it, to half a millimetre in y. */
    {
        enum { W = 24, H = 16 };
        float heights[W * H];
        for (int j = 0; j < H; ++j) {
            for (int i = 0; i < W; ++i) {
                const float x = -4.0f + (float)i;
                heights[j * W + i] = x < 8.0f ? 0.0f : (x >= 10.0f ? 2.5f : 1.25f * (x - 8.0f));
            }
        }
        AnchorField field = {heights, W, H};
        const BTBHGPUSceneHeightLift lift = anchor_lift(W, H, -4.0f, -4.0f);
        BTBHVolumeAnchorUniforms a;
        btbh_volume_pack_anchor(&lift, 0.0f, 2.5f, &a);
        float worst = 0.0f;
        uint32_t rays = 0u;
        for (int k = 0; k < 200; ++k) {
            const float c[3] = {-2.0f + 0.1f * (float)k, 11.0f, 18.0f};
            const float p[3] = {c[0] + 1.5f - 0.02f * (float)k, 3.0f, 6.0f + 0.03f * (float)k};
            const float t = btbh_volume_anchor_t(&a, 0.0f, c, p, anchor_field_read, &field);
            const float brute = anchor_brute_t(&a, 0.0f, c, p, &field);
            assert(t >= 0.0f && brute >= 0.0f);
            const float dy = fabsf(p[1] - c[1]) * fabsf(t - brute);
            worst = fmaxf(worst, dy);
            const float d[3] = {p[0] - c[0], p[1] - c[1], p[2] - c[2]};
            assert(fabsf(btbh_volume_anchor_above(&a, 0.0f, c, d, t, anchor_field_read, &field)) < 0.0005f);
            rays += 1u;
        }
        assert(worst < 0.0005f);
        printf("anchor: two levels, %u rays, %.6f at most in y from fine steps\n", rays, (double)worst);
        /* A ray on level 2 (x 14) meets it at y 2.5 exactly; the plane y = 0 would have it 2.5 further on. */
        const float c[3] = {14.0f, 10.0f, 18.0f};
        const float p[3] = {14.0f, 9.0f, 17.0f};
        const float t = btbh_volume_anchor_t(&a, 0.0f, c, p, anchor_field_read, &field);
        assert(fabsf(c[1] + (p[1] - c[1]) * t - 2.5f) < 1.0e-4f);
        /* No meeting: a level ray, a rising one, a camera under the surface; the plane's rule there (p's own x, z). */
        const float level[3] = {13.0f, 10.0f, 17.0f};
        assert(btbh_volume_anchor_t(&a, 0.0f, c, level, anchor_field_read, &field) == -1.0f);
        const float rising[3] = {13.0f, 11.0f, 17.0f};
        assert(btbh_volume_anchor_t(&a, 0.0f, c, rising, anchor_field_read, &field) == -1.0f);
        const float under[3] = {14.0f, 1.0f, 8.0f};
        const float below[3] = {13.0f, 0.5f, 7.0f};
        assert(btbh_volume_anchor_t(&a, 0.0f, under, below, anchor_field_read, &field) == -1.0f);
        BTBHVolumeFieldUniforms lifted;
        memset(&lifted, 0, sizeof(lifted));
        lifted.info[1] = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
        float xz[2];
        btbh_volume_anchor_field_point(&lifted, &a, anchor_field_read, &field, under, below, xz);
        assert(xz[0] == below[0] && xz[1] == below[2]);
        /* The anchor height raises the whole surface: anchor_height 1 meets level 2 at 3.5. */
        const float raised = btbh_volume_anchor_t(&a, 1.0f, c, p, anchor_field_read, &field);
        assert(fabsf(c[1] + (p[1] - c[1]) * raised - 3.5f) < 1.0e-4f);
    }
    /* CHIMERA's sheet: an upper envelope never steeper than 0.55 a unit (its lid over a cliff's foot), seen from 30
       units up at 42 to 90 degrees down: the search lands within half a millimetre of fine steps. */
    {
        enum { N = 64 };
        float heights[N * N];
        for (int j = 0; j < N; ++j) {
            for (int i = 0; i < N; ++i) {
                const float level = (i / 16 + j / 21) % 3 == 0 ? 0.0f : ((i / 16 + j / 21) % 3 == 1 ? 2.0f : 4.0f);
                heights[j * N + i] = level;
            }
        }
        /* (The envelope, as fog.rs's, by passes until it no longer changes: 16 are enough here.) */
        for (int pass = 0; pass < 16; ++pass) {
            for (int j = 0; j < N; ++j) {
                for (int i = 0; i < N; ++i) {
                    float *h = &heights[j * N + i];
                    const float west = i > 0 ? heights[j * N + i - 1] : 0.0f;
                    const float north = j > 0 ? heights[(j - 1) * N + i] : 0.0f;
                    const float east = i + 1 < N ? heights[j * N + i + 1] : 0.0f;
                    const float south = j + 1 < N ? heights[(j + 1) * N + i] : 0.0f;
                    *h = fmaxf(*h, fmaxf(fmaxf(west, north), fmaxf(east, south)) - 0.55f);
                }
            }
        }
        AnchorField field = {heights, N, N};
        const BTBHGPUSceneHeightLift lift = anchor_lift(N, N, 0.0f, 0.0f);
        BTBHVolumeAnchorUniforms a;
        btbh_volume_pack_anchor(&lift, 0.0f, 4.0f, &a);
        float worst = 0.0f;
        for (int k = 0; k < 400; ++k) {
            const float angle = 0.733f + 0.0021f * (float)k;
            const float c[3] = {8.0f + 0.11f * (float)k, 30.0f, 60.0f};
            const float p[3] = {c[0] + 0.3f * sinf((float)k), c[1] - sinf(angle), c[2] - cosf(angle)};
            const float t = btbh_volume_anchor_t(&a, 0.12f, c, p, anchor_field_read, &field);
            const float brute = anchor_brute_t(&a, 0.12f, c, p, &field);
            assert(t >= 0.0f && brute >= 0.0f);
            worst = fmaxf(worst, fabsf(p[1] - c[1]) * fabsf(t - brute));
        }
        assert(worst < 0.0005f);
        printf("anchor: an envelope of three levels, 400 rays, %.6f at most in y from fine steps\n", (double)worst);
    }
}

/* The RFC's table: the noise at phase x against phase 0's, sum 4^-k cos(2 pi (k + 1) x) / sum 4^-k. */
static double churn_expected_table(double phase, uint32_t octaves) {
    double sum = 0.0;
    double weight = 0.0;
    double w = 1.0;
    for (uint32_t octave = 0u; octave < octaves; ++octave) {
        sum += w * cos(6.283185307179586 * (double)(octave + 1u) * phase);
        weight += w;
        w *= 0.25;
    }
    return sum / weight;
}

/* ---- The churn and the anchored slab (RFC 0029, since 0.32.0) ---- */

static double churn_pearson(const float *a, const float *b, size_t count) {
    double sa = 0.0;
    double sb = 0.0;
    for (size_t index = 0u; index < count; ++index) {
        sa += a[index];
        sb += b[index];
    }
    const double ma = sa / (double)count;
    const double mb = sb / (double)count;
    double saa = 0.0;
    double sbb = 0.0;
    double sab = 0.0;
    for (size_t index = 0u; index < count; ++index) {
        saa += (a[index] - ma) * (a[index] - ma);
        sbb += (b[index] - mb) * (b[index] - mb);
        sab += (a[index] - ma) * (b[index] - mb);
    }
    return sab / sqrt(saa * sbb);
}

static double churn_variance(const float *values, size_t count) {
    double sum = 0.0;
    for (size_t index = 0u; index < count; ++index) {
        sum += values[index];
    }
    const double mean = sum / (double)count;
    double squares = 0.0;
    for (size_t index = 0u; index < count; ++index) {
        squares += (values[index] - mean) * (values[index] - mean);
    }
    return squares / (double)count;
}

/* The noise at a phase from each octave's two parts (the a lattice's and the b lattice's value noise; the blend is
   linear in the lattice's values): sum 2^-k (c_k A_k + s_k B_k) / sum 2^-k. */
static void churn_combine(const float *parts, size_t count, uint32_t octaves, const BTBHVolumeChurnUniforms *block,
    float *out) {
    for (size_t index = 0u; index < count; ++index) {
        float sum = 0.0f;
        float weight = 0.0f;
        float amplitude = 1.0f;
        for (uint32_t octave = 0u; octave < octaves; ++octave) {
            const float *turn = btbh_volume_churn_octave_turn(block, octave);
            sum += amplitude * (turn[0] * parts[(index * 3u + octave) * 2u] +
                turn[1] * parts[(index * 3u + octave) * 2u + 1u]);
            weight += amplitude;
            amplitude *= 0.5f;
        }
        out[index] = sum / weight;
    }
}

static void check_churn(void) {
    /* The turn at whole phases is (1, 0) exactly, and the turned lattice there is btbh_volume_lattice's to the bit over
       10^6 corners. */
    static const float whole[5] = {0.0f, 1.0f, -3.0f, 1000.0f, -0.0f};
    for (uint32_t which = 0u; which < 5u; ++which) {
        for (uint32_t octave = 0u; octave < 3u; ++octave) {
            float turn[2];
            btbh_volume_churn_turn(whole[which], octave, turn);
            assert(turn[0] == 1.0f && turn[1] == 0.0f);
        }
    }
    uint32_t state = 7u;
    double sa = 0.0;
    double sb = 0.0;
    double saa = 0.0;
    double sbb = 0.0;
    double sab = 0.0;
    const uint32_t corners = 1000000u;
    const float identity[2] = {1.0f, 0.0f};
    const float pure_b[2] = {0.0f, 1.0f};
    for (uint32_t index = 0u; index < corners; ++index) {
        int32_t c[3];
        for (int axis = 0; axis < 3; ++axis) {
            state = state * 1664525u + 1013904223u;
            c[axis] = (int32_t)(state >> 11) - (1 << 20);
        }
        const float a = btbh_volume_lattice(c[0], c[1], c[2]);
        const float turned = btbh_volume_lattice_turned(c[0], c[1], c[2], identity);
        assert(memcmp(&a, &turned, sizeof(a)) == 0);
        const float b = btbh_volume_lattice_turned(c[0], c[1], c[2], pure_b);
        assert(b >= -255.0f / 256.0f && b <= 255.0f / 256.0f);
        sa += a;
        sb += b;
        saa += (double)a * a;
        sbb += (double)b * b;
        sab += (double)a * b;
    }
    const double n = (double)corners;
    const double r = (sab / n - sa / n * sb / n) /
        sqrt((saa / n - sa / n * sa / n) * (sbb / n - sb / n * sb / n));
    assert(fabs(r) < 0.005);
    /* Periodic in the phase: phase 0.25 + n turns as 0.25, to the bit. */
    for (uint32_t octave = 0u; octave < 3u; ++octave) {
        float quarter[2];
        btbh_volume_churn_turn(0.25f, octave, quarter);
        static const float wraps[3] = {1.25f, -2.75f, 1000.25f};
        for (uint32_t which = 0u; which < 3u; ++which) {
            float turn[2];
            btbh_volume_churn_turn(wraps[which], octave, turn);
            assert(memcmp(turn, quarter, sizeof(turn)) == 0);
        }
    }
    /* Over a 64^3 lattice of points 2.37 cells apart (each point's eight corners its own): each octave's a and b parts,
       the noise at a phase from them as btbh_volume_noise_turned gives it, its variance at 64 phases within 0.5 % of
       phase 0's and its correlation with phase 0's within 0.02 of the RFC's table, at one, two and three octaves. */
    const size_t count = 64u * 64u * 64u;
    float *points = malloc(count * 3u * sizeof(float));
    float *parts = malloc(count * 6u * sizeof(float));
    float *at_zero = malloc(count * sizeof(float));
    float *at_phase = malloc(count * sizeof(float));
    assert(points != NULL && parts != NULL && at_zero != NULL && at_phase != NULL);
    for (size_t index = 0u; index < count; ++index) {
        float *q = &points[index * 3u];
        q[0] = 0.31f + 2.37f * (float)(index % 64u);
        q[1] = 0.47f + 2.37f * (float)((index / 64u) % 64u);
        q[2] = 0.13f + 2.37f * (float)(index / 4096u);
        float scale = 1.0f;
        for (uint32_t octave = 0u; octave < 3u; ++octave) {
            const float shift = 17.31f * (float)octave;
            parts[(index * 3u + octave) * 2u] =
                btbh_volume_value_noise_turned(q[0] * scale + shift, q[1] * scale + shift, q[2] * scale + shift,
                    identity);
            parts[(index * 3u + octave) * 2u + 1u] =
                btbh_volume_value_noise_turned(q[0] * scale + shift, q[1] * scale + shift, q[2] * scale + shift,
                    pure_b);
            scale *= 2.0f;
        }
    }
    double worst_variance = 0.0;
    double worst_table = 0.0;
    double worst_linear = 0.0;
    double table[3][4];
    for (uint32_t octaves = 1u; octaves <= 3u; ++octaves) {
        BTBHVolumeChurnUniforms block;
        btbh_volume_pack_churn(NULL, NULL, 0u, 0u, &block);
        churn_combine(parts, count, octaves, &block, at_zero);
        const double variance_zero = churn_variance(at_zero, count);
        for (uint32_t step = 1u; step < 64u; ++step) {
            const BTBHGPUSceneVolumeChurn churn = {(float)step / 64.0f, 1u, 0u, 0u, {0u, 0u, 0u, 0u, 0u, 0u}};
            btbh_volume_pack_churn(&churn, NULL, 0u, 0u, &block);
            churn_combine(parts, count, octaves, &block, at_phase);
            worst_variance = fmax(worst_variance, fabs(churn_variance(at_phase, count) / variance_zero - 1.0));
            if (step % 4u == 0u && step <= 32u && (step & (step - 1u)) == 0u) {
                const double expected = churn_expected_table((double)step / 64.0, octaves);
                const double measured = churn_pearson(at_phase, at_zero, count);
                worst_table = fmax(worst_table, fabs(measured - expected));
                table[octaves - 1u][step == 4u ? 0 : (step == 8u ? 1 : (step == 16u ? 2 : 3))] = measured;
            }
            if (step == 23u) {
                /* (The parts' combination is the noise btbh_volume_noise_turned reads.) */
                for (size_t index = 0u; index < count; index += 997u) {
                    const float *q = &points[index * 3u];
                    const float direct = btbh_volume_noise_turned(q[0], q[1], q[2], octaves, &block);
                    worst_linear = fmax(worst_linear, fabs((double)direct - at_phase[index]));
                }
            }
        }
    }
    free(points);
    free(parts);
    free(at_zero);
    free(at_phase);
    printf("churn: whole phases turn (1, 0), the lattice to the bit over %u corners; a and b correlate %.5f; the "
           "variance at 64 phases within %.3f %% of phase 0's; against phase 0 at 1/16, 1/8, 1/4, 1/2: LOW %.3f %.3f "
           "%.3f %.3f, MEDIUM %.3f %.3f %.3f %.3f, HIGH %.3f %.3f %.3f %.3f (within %.4f of the table); the parts' "
           "blend within %.1e of the noise\n", corners, r, 100.0 * worst_variance, table[0][0], table[0][1],
        table[0][2], table[0][3], table[1][0], table[1][1], table[1][2], table[1][3], table[2][0], table[2][1],
        table[2][2], table[2][3], worst_table, worst_linear);
    assert(worst_variance < 0.005 && worst_table < 0.02 && worst_linear < 1.0e-5);
    /* The RFC's table itself (two places). */
    assert(fabs(churn_expected_table(1.0 / 16.0, 2u) - 0.88) < 0.005 && fabs(churn_expected_table(0.125, 3u) - 0.51) < 0.005);
    assert(fabs(churn_expected_table(0.25, 2u) + 0.20) < 0.005 && fabs(churn_expected_table(0.5, 3u) + 0.62) < 0.005);
    /* The setter's checks, the field flags the churn variants read, and when the frames run them. */
    BTBHGPUSceneVolumeChurn churn;
    memset(&churn, 0, sizeof(churn));
    churn.fields = 3u;
    assert(btbh_volume_churn_problem(&churn) == NULL);
    churn.phase = NAN;
    assert(strstr(btbh_volume_churn_problem(&churn), "phase") != NULL);
    churn.phase = -INFINITY;
    assert(strstr(btbh_volume_churn_problem(&churn), "phase") != NULL);
    churn.phase = 1.0e30f;
    assert(btbh_volume_churn_problem(&churn) == NULL);
    churn.fields = 4u;
    assert(strstr(btbh_volume_churn_problem(&churn), "fields") != NULL);
    churn.fields = 1u;
    churn.flags = 2u;
    assert(strstr(btbh_volume_churn_problem(&churn), "flags") != NULL);
    churn.flags = 0u;
    churn.reserved16 = 1u;
    assert(strstr(btbh_volume_churn_problem(&churn), "reserved16") != NULL);
    churn.reserved16 = 0u;
    churn.reserved[5] = 1u;
    assert(strstr(btbh_volume_churn_problem(&churn), "reserved") != NULL);
    churn.reserved[5] = 0u;
    BTBHGPUSceneVolumes volumes;
    memset(&volumes, 0, sizeof(volumes));
    volumes.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    volumes.far_distance = 50.0f;
    volumes.fields[0].density = 1.0f;
    volumes.fields[0].top = 1.0f;
    volumes.fields[0].noise_strength = 0.5f;
    char message[256];
    assert(btbh_volume_check(&volumes, message, sizeof(message)));
    assert(!btbh_volume_churn_runs(&volumes, NULL, true, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW));
    assert(btbh_volume_churn_runs(&volumes, &churn, false, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW));
    /* (At ANALYTIC only an ALONG_VIEW field counts.) */
    assert(!btbh_volume_churn_runs(&volumes, &churn, false, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC));
    volumes.fields[0].flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW;
    assert(btbh_volume_churn_runs(&volumes, &churn, false, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC));
    volumes.fields[0].flags = 0u;
    churn.fields = 2u;
    assert(!btbh_volume_churn_runs(&volumes, &churn, false, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW));
    churn.fields = 1u;
    volumes.fields[0].noise_strength = 0.0f;
    assert(!btbh_volume_churn_runs(&volumes, &churn, false, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW));
    /* (ANCHOR_SLAB: taken without ALONG_VIEW; with an anchor set it runs them, without one not.) */
    volumes.fields[0].flags = BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB;
    assert(btbh_volume_check(&volumes, message, sizeof(message)));
    assert(!btbh_volume_churn_runs(&volumes, NULL, false, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW));
    assert(btbh_volume_churn_runs(&volumes, NULL, true, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW));
    assert(!btbh_volume_churn_runs(&volumes, NULL, true, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC));
    volumes.fields[0].flags = BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB | BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW |
        BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT | BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT;
    assert(btbh_volume_check(&volumes, message, sizeof(message)));
    assert(btbh_volume_churn_runs(&volumes, NULL, true, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC));
    assert(btbh_volume_churn_field_flags(&volumes.fields[0], 0u, &churn, false) ==
        (BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT | BTBH_VOLUME_FIELD_CHURN));
    assert(btbh_volume_churn_field_flags(&volumes.fields[0], 1u, &churn, true) == volumes.fields[0].flags);
    volumes.fields[0].flags = 0u;
    volumes.fields[0].density = 0.0f;
    /* (A volume with the bit and a noise, drawn, from LOW up; not at ANALYTIC; not without the churn.) */
    BTBHGPUSceneVolume volume = volume_default();
    volume.noise_strength = 0.5f;
    volume.flags = BTBH_GPU_SCENE_VOLUME_CHURN;
    volumes.volumes = &volume;
    volumes.volume_count = 1u;
    assert(btbh_volume_check(&volumes, message, sizeof(message)));
    churn.fields = 0u;
    assert(btbh_volume_churn_runs(&volumes, &churn, false, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW));
    assert(!btbh_volume_churn_runs(&volumes, &churn, false, BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC));
    assert(!btbh_volume_churn_runs(&volumes, NULL, false, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW));
    volume.density = 0.0f;
    assert(!btbh_volume_churn_runs(&volumes, &churn, false, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW));
    volume.flags |= BTBH_GPU_SCENE_VOLUME_CLEARS;
    assert(btbh_volume_churn_runs(&volumes, &churn, false, BTBH_GPU_SCENE_VOLUME_QUALITY_LOW));
    printf("churn: the setter's checks; ANCHOR_SLAB taken in every combination; the frames that run the variants\n");
}

/* A heightfield's texels for the slab's tests: heights and slopes (heights a sample) as floats, a sample a unit from
   (x0, z0), bilinear, clamped. */
typedef struct SlabField {
    const float *texels;   /* 3 a sample */
    uint32_t width;
    uint32_t height;
} SlabField;

static void slab_texel(void *context, float u, float v, float texel[3]) {
    const SlabField *field = (const SlabField *)context;
    const float x = u * (float)field->width - 0.5f;
    const float y = v * (float)field->height - 0.5f;
    const float fx = floorf(x);
    const float fy = floorf(y);
    const float tx = x - fx;
    const float ty = y - fy;
    int i0 = (int)fx;
    int j0 = (int)fy;
    int i1 = i0 + 1;
    int j1 = j0 + 1;
    const int last_i = (int)field->width - 1;
    const int last_j = (int)field->height - 1;
    i0 = i0 < 0 ? 0 : (i0 > last_i ? last_i : i0);
    i1 = i1 < 0 ? 0 : (i1 > last_i ? last_i : i1);
    j0 = j0 < 0 ? 0 : (j0 > last_j ? last_j : j0);
    j1 = j1 < 0 ? 0 : (j1 > last_j ? last_j : j1);
    for (int channel = 0; channel < 3; ++channel) {
        const float a = field->texels[(j0 * (int)field->width + i0) * 3 + channel];
        const float b = field->texels[(j0 * (int)field->width + i1) * 3 + channel];
        const float c = field->texels[(j1 * (int)field->width + i0) * 3 + channel];
        const float d = field->texels[(j1 * (int)field->width + i1) * 3 + channel];
        const float top = a + (b - a) * tx;
        const float bottom = c + (d - c) * tx;
        texel[channel] = top + (bottom - top) * ty;
    }
}

/* The texels of heights h(x, z) at the lattice (x0 + i, z0 + j): the height and its central differences (one-sided at
   the edges), as btbh_gpu_window_heightfield_create writes them (without the halves). */
static void slab_fill(float *texels, uint32_t width, uint32_t height, float x0, float z0, float (*h)(float, float)) {
    for (uint32_t j = 0u; j < height; ++j) {
        for (uint32_t i = 0u; i < width; ++i) {
            const float x = x0 + (float)i;
            const float z = z0 + (float)j;
            float *texel = &texels[(j * width + i) * 3u];
            texel[0] = h(x, z);
            const float xl = i > 0u ? x - 1.0f : x;
            const float xh = i + 1u < width ? x + 1.0f : x;
            const float zl = j > 0u ? z - 1.0f : z;
            const float zh = j + 1u < height ? z + 1.0f : z;
            texel[1] = (h(xh, z) - h(xl, z)) / (xh - xl);
            texel[2] = (h(x, zh) - h(x, zl)) / (zh - zl);
        }
    }
}

static float slab_wave(float x, float z) {
    return 0.8f * sinf(0.3f * x) * cosf(0.2f * z) + 0.3f;
}

static float slab_tilt(float x, float z) {
    return 0.25f * x - 0.125f * z + 0.5f;
}

static float slab_zero(float x, float z) {
    (void)x;
    (void)z;
    return 0.0f;
}

static float slab_level(float x, float z) {
    (void)x;
    (void)z;
    return 1.5f;
}

static void check_slab(void) {
    enum { W = 32, H = 32 };
    static float texels[W * H * 3];
    const BTBHGPUSceneHeightLift lift = anchor_lift(W, H, -16.0f, -16.0f);
    SlabField field = {texels, W, H};
    /* The lift and its slopes: btbh_volume_slab_lift against fine sampling of the lift (a smooth wave, height_scale 2,
       offset 0.5). */
    slab_fill(texels, W, H, -16.0f, -16.0f, slab_wave);
    BTBHGPUSceneHeightLift scaled = lift;
    scaled.height_scale = 2.0f;
    scaled.height_offset = 0.5f;
    BTBHVolumeAnchorUniforms a;
    btbh_volume_pack_anchor(&scaled, -0.5f, 1.1f, &a);
    BTBHVolumeChurnUniforms block;
    btbh_volume_pack_churn(NULL, &scaled, W, H, &block);
    assert(block.turn[0][0] == 1.0f && block.turn[0][1] == 0.0f && block.turn[0][2] == 1.0f &&
        block.turn[1][0] == 1.0f && block.slab[0] == 2.0f && block.slab[1] == 2.0f);
    float worst_lift = 0.0f;
    float worst_slope = 0.0f;
    for (int k = 0; k < 400; ++k) {
        const float x = -12.0f + 0.061f * (float)k;
        const float z = -10.0f + 0.047f * (float)k;
        float slab[3];
        btbh_volume_slab_lift(&a, &block, slab_texel, &field, x, z, slab);
        float texel[3];
        slab_texel(&field, x * a.uv[0] + a.uv[2], z * a.uv[1] + a.uv[3], texel);
        worst_lift = fmaxf(worst_lift, fabsf(slab[0] - (2.0f * texel[0] + 0.5f)));
        /* (Against the lift's own derivative, by fine differences of its bilinear read, and the wave's: the slopes are
           central differences at the samples, blended between, so within the wave's curvature over a sample.) */
        const float e = 1.0e-3f;
        float plus[3];
        float minus[3];
        btbh_volume_slab_lift(&a, &block, slab_texel, &field, x + e, z, plus);
        btbh_volume_slab_lift(&a, &block, slab_texel, &field, x - e, z, minus);
        const float dx = (plus[0] - minus[0]) / (2.0f * e);
        btbh_volume_slab_lift(&a, &block, slab_texel, &field, x, z + e, plus);
        btbh_volume_slab_lift(&a, &block, slab_texel, &field, x, z - e, minus);
        const float dz = (plus[0] - minus[0]) / (2.0f * e);
        worst_slope = fmaxf(worst_slope, fmaxf(fabsf(slab[1] - dx), fabsf(slab[2] - dz)));
    }
    /* (The bound: the lift's own slope is a cell's difference, the texels' central differences blended; they part by
       up to height_scale x |h''| x half a sample, 2 x 0.072 x 0.5 here.) */
    assert(worst_lift < 1.0e-5f && worst_slope < 0.1f);
    /* A flat heightfield at 0 under ANCHOR_SLAB: the level profile, every froxel's medium to the bit; one at 1.5 with
       bottom and top lowered by 1.5: the level slab's, within 1e-6. */
    float view_projection[16];
    float position[3];
    camera(view_projection, position);
    BTBHVolumeFroxelUniforms u;
    memset(&u, 0, sizeof(u));
    float inverse[16];
    invert(view_projection, inverse);
    memcpy(u.inverse_view_projection, inverse, sizeof(inverse));
    memcpy(u.view_projection, view_projection, sizeof(u.view_projection));
    memcpy(u.camera_position, position, sizeof(position));
    u.grid[0] = 32u;
    u.grid[1] = 18u;
    u.grid[2] = 24u;
    u.controls[1] = 2u;
    u.depth[0] = 0.5f;
    u.depth[1] = 60.0f;
    u.depth[2] = btbh_volume_curve(0.5f, 60.0f, 0.5f);
    BTBHGPUSceneVolumeField level_field;
    memset(&level_field, 0, sizeof(level_field));
    level_field.bottom = -0.5f;
    level_field.top = 2.0f;
    level_field.top_softness = 1.5f;
    level_field.profile_exponent = 1.5f;
    level_field.density = 0.7f;
    level_field.noise_strength = 0.4f;
    level_field.noise_frequency = 0.6f;
    level_field.flags = BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT;
    btbh_volume_pack_field(&level_field, &u.fields[0]);
    BTBHVolumeFroxelUniforms slab_u = u;
    slab_u.fields[0].info[1] |= BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB;
    BTBHVolumeFroxelUniforms raised_u = slab_u;
    raised_u.fields[0].profile[0] -= 1.5f;
    raised_u.fields[0].profile[1] -= 1.5f;
    slab_fill(texels, W, H, -16.0f, -16.0f, slab_zero);
    static float level_texels[W * H * 3];
    slab_fill(level_texels, W, H, -16.0f, -16.0f, slab_level);
    SlabField level_slab = {level_texels, W, H};
    BTBHVolumeAnchorUniforms flat_anchor;
    btbh_volume_pack_anchor(&lift, 0.0f, 0.0f, &flat_anchor);
    BTBHVolumeAnchorUniforms raised_anchor;
    btbh_volume_pack_anchor(&lift, 1.5f, 1.5f, &raised_anchor);
    BTBHVolumeChurnUniforms flat_block;
    btbh_volume_pack_churn(NULL, &lift, W, H, &flat_block);
    const BTBHVolumeChurnRead flat_read = {&flat_block, &flat_anchor, slab_texel, &field};
    const BTBHVolumeChurnRead raised_read = {&flat_block, &raised_anchor, slab_texel, &level_slab};
    uint32_t froxels = 0u;
    uint32_t dense = 0u;
    float worst_raised = 0.0f;
    for (uint32_t k = 0u; k < u.grid[2]; ++k) {
        for (uint32_t j = 0u; j < u.grid[1]; ++j) {
            for (uint32_t i = 0u; i < u.grid[0]; ++i) {
                float p[3];
                if (!btbh_volume_froxel_point(u.inverse_view_projection, u.view_projection, u.grid, u.depth,
                        (float)i + 0.5f, (float)j + 0.5f, (float)k + 0.5f, p)) {
                    continue;
                }
                BTBHVolumeMedium plain;
                BTBHVolumeMedium flat_medium;
                BTBHVolumeMedium raised;
                btbh_volume_medium_at(&u, NULL, i, j, k, p, no_field, NULL, &plain);
                btbh_volume_medium_at_churned(&slab_u, NULL, i, j, k, p, no_field, NULL, &flat_read, &flat_medium);
                btbh_volume_medium_at_churned(&raised_u, NULL, i, j, k, p, no_field, NULL, &raised_read, &raised);
                assert(memcmp(&plain, &flat_medium, sizeof(plain)) == 0);
                worst_raised = fmaxf(worst_raised, fabsf(raised.extinction - plain.extinction));
                froxels += 1u;
                dense += plain.extinction > 0.01f ? 1u : 0u;
            }
        }
    }
    assert(froxels > 10000u && dense > froxels / 10u && worst_raised < 1.0e-6f);
    /* BY_HEIGHT on a plane tilted by the slopes (0.25 along x, -0.125 along z): a ray down through the slab takes
       density x its depth, whatever its angle (a fine march of the medium along it), where world |y| parts. */
    slab_fill(texels, W, H, -16.0f, -16.0f, slab_tilt);
    BTBHVolumeAnchorUniforms tilt_anchor;
    btbh_volume_pack_anchor(&lift, -4.0f, 6.0f, &tilt_anchor);
    BTBHVolumeChurnUniforms tilt_block;
    btbh_volume_pack_churn(NULL, &lift, W, H, &tilt_block);
    const BTBHVolumeChurnRead tilt_read = {&tilt_block, &tilt_anchor, slab_texel, &field};
    BTBHVolumeFroxelUniforms tilt_u = u;
    BTBHGPUSceneVolumeField sheet = level_field;
    sheet.top_softness = 0.0f;
    sheet.profile_exponent = 0.0f;
    sheet.noise_strength = 0.0f;
    sheet.flags = BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB;
    btbh_volume_pack_field(&sheet, &tilt_u.fields[0]);
    float worst_rate = 0.0f;
    float world_low = INFINITY;
    float world_high = 0.0f;
    for (int ray = 0; ray < 24; ++ray) {
        const float angle = 0.35f + 0.05f * (float)ray;
        const float heading = 0.4f * (float)ray;
        const float d[3] = {cosf(angle) * cosf(heading), -sinf(angle), cosf(angle) * sinf(heading)};
        const float start[3] = {-2.0f - 10.0f * d[0], 8.0f, -1.0f - 10.0f * d[2]};
        tilt_u.camera_position[0] = start[0];
        tilt_u.camera_position[1] = start[1];
        tilt_u.camera_position[2] = start[2];
        /* (March until the ray is well under the slab: 0.5 + 0.25 x - 0.125 z + bottom.) */
        double optical = 0.0;
        double world = 0.0;
        const float step = 0.001f;
        for (int n = 1; n < 500000; ++n) {
            const float t = step * ((float)n - 0.5f);
            const float p[3] = {start[0] + d[0] * t, start[1] + d[1] * t, start[2] + d[2] * t};
            BTBHVolumeMedium medium;
            btbh_volume_medium_at_churned(&tilt_u, NULL, 0u, 0u, 0u, p, no_field, NULL, &tilt_read, &medium);
            optical += (double)medium.extinction * step;
            const float ground = slab_tilt(p[0], p[2]);
            const float over = p[1] - ground;
            world += over >= sheet.bottom && over <= sheet.top ? (double)sheet.density * fabsf(d[1]) * step : 0.0;
            if (over < sheet.bottom - 0.5f) {
                break;
            }
        }
        worst_rate = fmaxf(worst_rate, fabsf((float)optical / (sheet.density * (sheet.top - sheet.bottom)) - 1.0f));
        world_low = fminf(world_low, (float)world);
        world_high = fmaxf(world_high, (float)world);
    }
    assert(worst_rate < 2.0e-3f && world_high / world_low > 1.3f);
    /* (Review 1) Off the heightfield along an axis (past its first or last sample, x -16 and 15 here) the clamped lift
       is level along it: that slope 0, the other kept; on it, both the tilt's. */
    {
        const float points[6][2] = {{-20.0f, 0.0f}, {15.5f, 3.0f}, {2.0f, -17.0f}, {2.0f, 15.2f}, {40.0f, -30.0f},
            {14.9f, -15.9f}};
        const float slopes[6][2] = {{0.0f, -0.125f}, {0.0f, -0.125f}, {0.25f, 0.0f}, {0.25f, 0.0f}, {0.0f, 0.0f},
            {0.25f, -0.125f}};
        for (uint32_t index = 0u; index < 6u; ++index) {
            float slab[3];
            btbh_volume_slab_lift(&tilt_anchor, &tilt_block, slab_texel, &field, points[index][0], points[index][1],
                slab);
            assert(fabsf(slab[1] - slopes[index][0]) < 1.0e-6f && fabsf(slab[2] - slopes[index][1]) < 1.0e-6f);
        }
        assert(tilt_block.slab[2] == 0.5f / (float)W && tilt_block.slab[3] == 0.5f / (float)H);
    }
    /* ANALYTIC: the tilted plane's closed form against a fine march along each pixel's ray (the plane through the read
       point tilted by its slopes is the tilt itself here). */
    BTBHVolumeAnalyticUniforms analytic;
    memset(&analytic, 0, sizeof(analytic));
    analytic.camera_position[0] = 1.0f;
    analytic.camera_position[1] = 9.0f;
    analytic.camera_position[2] = 12.0f;
    analytic.camera_position[3] = 1.0f;
    analytic.depth[0] = 0.5f;
    analytic.depth[1] = 60.0f;
    analytic.controls[0] = 1u;
    BTBHGPUSceneVolumeField along = sheet;
    along.top_softness = 1.0f;
    along.profile_exponent = 1.0f;
    along.emission[0] = 1.0f;
    along.density = 0.4f;
    along.flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT |
        BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB;
    btbh_volume_pack_field(&along, &analytic.fields[0]);
    along.flags |= BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT;
    along.density = 0.3f;
    btbh_volume_pack_field(&along, &analytic.fields[1]);
    double worst_march = 0.0;
    for (int k = 0; k < 64; ++k) {
        const float point[3] = {-6.0f + 0.2f * (float)k, slab_tilt(-6.0f + 0.2f * (float)k, -4.0f + 0.05f * (float)k) -
            0.75f, -4.0f + 0.05f * (float)k};
        const float *c = analytic.camera_position;
        float d[3] = {point[0] - c[0], point[1] - c[1], point[2] - c[2]};
        const float distance = sqrtf(btbh_volume_dot3(d, d));
        /* (The view depth along this ray: the distance, a camera looking along it.) */
        const float z = distance;
        float result[4];
        btbh_volume_analytic_churned(&analytic, &tilt_read, point, z, no_field, NULL, result);
        d[0] /= distance;
        d[1] /= distance;
        d[2] /= distance;
        double optical[2] = {0.0, 0.0};
        const int steps = 200000;
        const double length = (double)distance - 0.5;
        for (int n = 0; n < steps; ++n) {
            const double t = 0.5 + length * ((double)n + 0.5) / (double)steps;
            const double y = c[1] + d[1] * t;
            const double over = y - (double)slab_tilt((float)(c[0] + d[0] * t), (float)(c[2] + d[2] * t));
            for (uint32_t index = 0u; index < 2u; ++index) {
                const float profile = btbh_volume_profile(&analytic.fields[index], (float)over);
                double sigma = (double)analytic.fields[index].albedo_density[3] * profile;
                if (index == 1u) {
                    sigma *= fabs((double)d[1] - (0.25 * d[0] - 0.125 * d[2]));
                }
                optical[index] += sigma * length / (double)steps;
            }
        }
        const double expected = exp(-(optical[0] + optical[1]));
        worst_march = fmax(worst_march, fabs((double)result[3] - expected) / expected);
    }
    assert(worst_march < 1.0e-4);
    printf("slab: the lift within %.1e of the heightfield's, its slopes within %.3f of its derivative; a flat "
           "heightfield at 0 the level slab to the bit (%u froxels), one at 1.5 under a slab lowered by 1.5 within "
           "%.1e; BY_HEIGHT on a tilt, 24 rays within %.2f %% of density x depth (world |y| parts them by %.2fx); the "
           "analytic tilt within %.1e of a fine march\n", (double)worst_lift, (double)worst_slope, froxels,
        (double)worst_raised, 100.0 * (double)worst_rate, (double)(world_high / world_low), worst_march);
}

/* ---- RFC 0030 (0.33.0): the fallback's slabs, the lamps' share per field, a clearing's share ---- */

/* A field's profile along y0 + dy t, t in 0..length, by the midpoint rule (the closed form's check). */
static double fog_profile_march(const BTBHVolumeFieldUniforms *field, float y0, float dy, float length) {
    const uint32_t steps = 200000u;
    double sum = 0.0;
    for (uint32_t step = 0u; step < steps; ++step) {
        const double t = ((double)step + 0.5) * (double)length / (double)steps;
        sum += (double)btbh_volume_profile(field, (float)((double)y0 + (double)dy * t));
    }
    return sum * (double)length / (double)steps;
}

static void check_fog_asks(void) {
    /* Item 5: a textureless field that isn't ALONG_VIEW packs as one at its middle with the bit, at QUALITY_ANALYTIC
       (the renderer packs it there only); with ANCHOR_SLAB and an anchor also as ANCHOR_LIFT. */
    BTBHGPUSceneVolume none[1] = {volume_default()};
    BTBHGPUSceneVolumes v = volumes_default(none, 0u);
    v.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
    BTBHGPUSceneVolumeField *slab = &v.fields[0];
    slab->bottom = -2.0f;
    slab->top = 3.0f;
    slab->top_softness = 1.0f;
    slab->profile_exponent = 1.0f;
    slab->density = 0.4f;
    slab->emission[0] = 0.5f;
    slab->anchor_height = 7.0f;
    slab->noise_strength = 0.3f;
    slab->flags = BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT | BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB |
        BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT;
    BTBHGPUSceneVolumeField *textured = &v.fields[1];
    textured->texture = (BTBHGPUTexture *)(uintptr_t)64u;
    textured->world_rect[0] = -5.0f;
    textured->world_rect[1] = -5.0f;
    textured->world_rect[2] = 5.0f;
    textured->world_rect[3] = 5.0f;
    textured->top = 1.0f;
    textured->density = 0.3f;
    char message[256];
    assert(btbh_volume_check(&v, message, sizeof(message)));
    BTBHVolumeFieldUniforms before[2];
    BTBHVolumeFieldUniforms after[2];
    for (uint32_t index = 0u; index < 2u; ++index) {
        btbh_volume_pack_field(&v.fields[index], &before[index]);
        after[index] = before[index];
        btbh_volume_pack_analytic_slab(&v, index, true, &after[index]);
        assert(memcmp(&before[index], &after[index], sizeof(after[index])) == 0);
    }
    const uint8_t analytic = BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
    const uint8_t low = BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    assert(!btbh_volume_media_show(&v, analytic) && btbh_volume_media_show(&v, low));
    assert(!btbh_volume_churn_runs(&v, NULL, true, analytic) && btbh_volume_churn_runs(&v, NULL, true, low));
    v.flags |= BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS;
    assert(btbh_volume_field_analytic(&v, slab) && !btbh_volume_field_analytic(&v, textured));
    assert(btbh_volume_media_show(&v, analytic) && btbh_volume_media_show(&v, low));
    assert(btbh_volume_churn_runs(&v, NULL, true, analytic) && !btbh_volume_churn_runs(&v, NULL, false, analytic));
    /* (A churning slab without an anchor, the churn naming it and a noise_strength: at QUALITY_ANALYTIC the churn
       variant runs with the bit and not without it; from QUALITY_LOW up with it or without, review 1.) */
    BTBHGPUSceneVolumeChurn churn;
    memset(&churn, 0, sizeof(churn));
    churn.phase = 0.3f;
    churn.fields = 1u;
    assert(slab->noise_strength > 0.0f && btbh_volume_field_churns(slab, 0u, &churn));
    BTBHGPUSceneVolumes unflagged = v;
    unflagged.flags &= (uint8_t)~BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS;
    assert(btbh_volume_churn_runs(&v, &churn, false, analytic) &&
        !btbh_volume_churn_runs(&unflagged, &churn, false, analytic));
    assert(btbh_volume_churn_runs(&v, &churn, false, low) && btbh_volume_churn_runs(&unflagged, &churn, false, low));
    churn.fields = 2u;
    assert(!btbh_volume_churn_runs(&v, &churn, false, analytic));
    const uint32_t lifted = (uint32_t)slab->flags | BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW |
        BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
    for (uint32_t anchor = 0u; anchor < 2u; ++anchor) {
        after[0] = before[0];
        btbh_volume_pack_analytic_slab(&v, 0u, anchor == 1u, &after[0]);
        assert(after[0].misc[1] == 0.5f);
        assert(after[0].info[1] ==
            (anchor == 1u ? lifted : (lifted & ~(uint32_t)BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT)));
        /* (The block is the twin's: the same field with ALONG_VIEW (and ANCHOR_LIFT) and anchor_height its middle.) */
        BTBHGPUSceneVolumeField twin = *slab;
        twin.flags = (uint8_t)(anchor == 1u ? lifted : (uint32_t)twin.flags | BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW);
        twin.anchor_height = 0.5f;
        BTBHVolumeFieldUniforms twin_block;
        btbh_volume_pack_field(&twin, &twin_block);
        assert(memcmp(&twin_block, &after[0], sizeof(twin_block)) == 0);
        after[1] = before[1];
        btbh_volume_pack_analytic_slab(&v, 1u, anchor == 1u, &after[1]);
        assert(memcmp(&before[1], &after[1], sizeof(after[1])) == 0);
    }
    /* (An ALONG_VIEW field keeps its block, its own anchor_height.) */
    BTBHGPUSceneVolumes along = v;
    along.fields[0].flags |= BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW;
    BTBHVolumeFieldUniforms along_block;
    btbh_volume_pack_field(&along.fields[0], &along_block);
    BTBHVolumeFieldUniforms along_after = along_block;
    btbh_volume_pack_analytic_slab(&along, 0u, true, &along_after);
    assert(memcmp(&along_block, &along_after, sizeof(along_block)) == 0 && along_after.misc[1] == 7.0f);
    /* The closed form for the slab everywhere (BY_HEIGHT, a top-heavy profile and a soft top, unlit) against a march
       of the profile along the ray, the noise held (none). */
    BTBHVolumeAnalyticUniforms u;
    memset(&u, 0, sizeof(u));
    float view_projection[16];
    float eye[3];
    camera(view_projection, eye);
    invert(view_projection, u.inverse_view_projection);
    memcpy(u.camera_position, eye, sizeof(eye));
    u.camera_position[3] = 1.0f;
    u.depth[0] = 0.5f;
    u.depth[1] = 40.0f;
    v.fields[0].noise_strength = 0.0f;
    btbh_volume_pack_field(&v.fields[0], &u.fields[0]);
    btbh_volume_pack_analytic_slab(&v, 0u, false, &u.fields[0]);
    double worst = 0.0;
    uint32_t points = 0u;
    for (int row = 0; row < 7; ++row) {
        for (int column = 0; column < 9; ++column) {
            const float point[3] = {
                -8.0f + 2.0f * (float)column, -3.0f + 0.25f * (float)row, -18.0f + 2.0f * (float)row,
            };
            const float z = btbh_volume_view_depth(view_projection, point);
            float out[4];
            btbh_volume_analytic(&u, point, z, NULL, NULL, out);
            float d[3] = {point[0] - eye[0], point[1] - eye[1], point[2] - eye[2]};
            const float distance = sqrtf(btbh_volume_dot3(d, d));
            d[0] /= distance;
            d[1] /= distance;
            d[2] /= distance;
            const float per_depth = distance / z;
            const float length = ((z < u.depth[1] ? z : u.depth[1]) - u.depth[0]) * per_depth;
            const float y0 = eye[1] + d[1] * u.depth[0] * per_depth;
            const double expected = (double)slab->density * fog_profile_march(&u.fields[0], y0, d[1], length) *
                fabs((double)d[1]);
            const double got = -log((double)out[3]);
            worst = fmax(worst, fabs(got - expected) / (expected + 1.0e-3));
            points += 1u;
        }
    }
    assert(worst < 1.0e-4);
    /* Item 3: the setter's checks, the share's resolution, when the variants run, the reference. */
    BTBHGPUSceneVolumeLights lights;
    memset(&lights, 0, sizeof(lights));
    assert(btbh_volume_lights_check(&lights, message, sizeof(message)));
    /* (Since review 1 also a share above 65504, a half float's largest: a finite FLT_MAX overflowed the scattering.) */
    const float bad[6] = {NAN, INFINITY, -INFINITY, -0.5f, nextafterf(65504.0f, INFINITY), FLT_MAX};
    static const char *const bad_names[6] = {"is not finite", "is not finite", "is not finite", "is below 0",
        "is above 65504", "is above 65504"};
    for (uint32_t index = 0u; index < 2u; ++index) {
        for (uint32_t which = 0u; which < 6u; ++which) {
            BTBHGPUSceneVolumeLights wrong = lights;
            wrong.field_local_light_scale[index] = bad[which];
            assert(!btbh_volume_lights_check(&wrong, message, sizeof(message)));
            assert(strstr(message, bad_names[which]) != NULL);
            assert(strstr(message, index == 0u ? "[0]" : "[1]") != NULL);
        }
        BTBHGPUSceneVolumeLights largest = lights;
        largest.field_local_light_scale[index] = 65504.0f;
        assert(btbh_volume_lights_check(&largest, message, sizeof(message)));
    }
    for (uint32_t index = 0u; index < 6u; ++index) {
        BTBHGPUSceneVolumeLights wrong = lights;
        wrong.reserved[index] = 1u;
        assert(!btbh_volume_lights_check(&wrong, message, sizeof(message)) && strstr(message, "reserved") != NULL);
    }
    lights.field_local_light_scale[1] = 2.5f;
    assert(btbh_volume_field_share(NULL, 0u) == 1.0f && btbh_volume_field_share(&lights, 0u) == 1.0f &&
        btbh_volume_field_share(&lights, 1u) == 2.5f);
    BTBHGPUSceneVolumes lit = volumes_default(none, 0u);
    lit.fields[1].top = 2.0f;
    lit.fields[1].density = 0.5f;
    lit.fields[1].albedo[0] = 0.8f;
    lit.fields[1].albedo[1] = 0.8f;
    lit.fields[1].albedo[2] = 0.8f;
    assert(btbh_volume_shares_runs(&lit, &lights, low));
    assert(!btbh_volume_shares_runs(&lit, &lights, analytic) && !btbh_volume_shares_runs(&lit, NULL, low));
    BTBHGPUSceneVolumeLights ones = lights;
    ones.field_local_light_scale[1] = 1.0f;
    assert(!btbh_volume_shares_runs(&lit, &ones, low));
    BTBHGPUSceneVolumes dark = lit;
    dark.fields[1].flags = BTBH_GPU_SCENE_VOLUME_FIELD_NO_LOCAL_LIGHTS;
    assert(!btbh_volume_shares_runs(&dark, &lights, low));
    dark.fields[1].flags = BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT;
    assert(!btbh_volume_shares_runs(&dark, &lights, low));
    dark = lit;
    dark.fields[1].density = 0.0f;
    assert(!btbh_volume_shares_runs(&dark, &lights, low));
    /* (The reference: field 1 alone at share 3 under local_light_scale 1 against share 1 under 3; a field with
       NO_LOCAL_LIGHTS takes none whatever its share.) */
    BTBHVolumeFroxelUniforms f;
    memset(&f, 0, sizeof(f));
    memcpy(f.camera_position, eye, sizeof(eye));
    btbh_volume_pack_field(&lit.fields[1], &f.fields[1]);
    /* (A field packs its share slot, misc[3], as 0: only a frame that runs the shares variants writes it.) */
    assert(f.fields[1].misc[3] == 0.0f);
    f.sky[0] = 0.3f;
    f.sky[1] = 0.3f;
    f.sky[2] = 0.4f;
    f.scales[0] = 1.0f;
    f.lamp_controls[0] = 1.0f;
    f.lamp_controls[1] = 0.5f;
    const float lamp[8] = {0.5f, 1.0f, -1.0f, 6.0f, 1.0f, 0.8f, 0.6f, 4.0f};
    memcpy(f.lamp_position_reach[0], lamp, 4u * sizeof(float));
    memcpy(f.lamp_color_energy[0], &lamp[4], 4u * sizeof(float));
    f.point_controls[0] = 1.0f;
    const float point_light[8] = {-1.0f, 1.5f, 0.0f, 5.0f, 0.3f, 0.5f, 1.0f, 2.0f};
    memcpy(f.point_lights[0], point_light, 4u * sizeof(float));
    memcpy(f.point_lights[1], &point_light[4], 4u * sizeof(float));
    f.scales[2] = 1.5f;
    const float p[3] = {0.0f, 1.0f, 0.0f};
    const float view[3] = {0.0f, 0.70710678f, 0.70710678f};
    float lit_share[3];
    float lit_scale[3];
    float lit_plain[3];
    BTBHVolumeMedium medium;
    f.fields[1].misc[3] = 3.0f;
    f.scales[1] = 1.0f;
    btbh_volume_medium_at_shared(&f, NULL, 0u, 0u, 0u, p, NULL, NULL, NULL, true, &medium);
    btbh_volume_lit(&f, &medium, p, view, 1.0f, lit_share);
    f.fields[1].misc[3] = 1.0f;
    f.scales[1] = 3.0f;
    btbh_volume_medium_at_shared(&f, NULL, 0u, 0u, 0u, p, NULL, NULL, NULL, true, &medium);
    btbh_volume_lit(&f, &medium, p, view, 1.0f, lit_scale);
    f.scales[1] = 1.0f;
    btbh_volume_medium_at(&f, NULL, 0u, 0u, 0u, p, NULL, NULL, &medium);
    btbh_volume_lit(&f, &medium, p, view, 1.0f, lit_plain);
    for (int channel = 0; channel < 3; ++channel) {
        assert(fabsf(lit_share[channel] - lit_scale[channel]) <= 1.0e-6f * fabsf(lit_scale[channel]));
        assert(lit_share[channel] > 1.2f * lit_plain[channel]);
    }
    f.fields[1].info[1] = BTBH_GPU_SCENE_VOLUME_FIELD_NO_LOCAL_LIGHTS;
    float dark_share[3];
    float dark_plain[3];
    f.fields[1].misc[3] = 3.0f;
    btbh_volume_medium_at_shared(&f, NULL, 0u, 0u, 0u, p, NULL, NULL, NULL, true, &medium);
    btbh_volume_lit(&f, &medium, p, view, 1.0f, dark_share);
    btbh_volume_medium_at(&f, NULL, 0u, 0u, 0u, p, NULL, NULL, &medium);
    btbh_volume_lit(&f, &medium, p, view, 1.0f, dark_plain);
    assert(memcmp(dark_share, dark_plain, sizeof(dark_plain)) == 0);
    /* Item 2: a clearing's share counts above 0; a frame with one below 1 runs the variants; it thins by 1 - s w, 1
       as CLEARS to the bit. */
    BTBHGPUSceneVolume clearing = volume_default();
    clearing.shape = BTBH_GPU_SCENE_VOLUME_BOX;
    clearing.axis_x[0] = 4.0f;
    clearing.axis_y[1] = 4.0f;
    clearing.axis_z[2] = 4.0f;
    clearing.flags = BTBH_GPU_SCENE_VOLUME_CLEARS | BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE;
    clearing.density = 0.0f;
    assert(!btbh_volume_counts(&clearing) && !btbh_volume_shows(&clearing));
    clearing.density = 0.5f;
    assert(btbh_volume_counts(&clearing) && !btbh_volume_shows(&clearing) &&
        btbh_volume_clear_share(&clearing) == 0.5f);
    BTBHGPUSceneVolumes cleared = volumes_default(&clearing, 1u);
    assert(btbh_volume_shares_runs(&cleared, NULL, low) && !btbh_volume_shares_runs(&cleared, NULL, analytic));
    clearing.density = 1.0f;
    assert(!btbh_volume_shares_runs(&cleared, NULL, low));
    clearing.flags = BTBH_GPU_SCENE_VOLUME_CLEARS;
    clearing.density = 0.5f;
    assert(!btbh_volume_shares_runs(&cleared, NULL, low) && btbh_volume_clear_share(&clearing) == 1.0f);
    memset(&f, 0, sizeof(f));
    f.global_albedo_density[3] = 0.8f;
    f.grid[3] = 1u;
    f.controls[1] = 2u;
    /* (At a point on the clearing's soft edge, its noise on: w within 0..1.) */
    clearing.edge_softness = 0.5f;
    clearing.noise_strength = 0.3f;
    clearing.noise_frequency = 1.0f;
    const float edge_point[3] = {3.0f, 1.0f, 0.5f};
    static const float shares[4] = {0.0f, 0.25f, 0.5f, 1.0f};
    BTBHVolumeRecord record;
    BTBHVolumeMedium whole;
    clearing.flags = BTBH_GPU_SCENE_VOLUME_CLEARS;
    btbh_volume_pack_record(&clearing, &record);
    record.info[3] = btbh_volume_box_pack(1u, 1u, 1u);
    btbh_volume_medium_at(&f, &record, 0u, 0u, 0u, edge_point, NULL, NULL, &whole);
    const float w = 1.0f - whole.extinction / 0.8f;
    assert(w > 0.1f && w < 0.9f);
    for (uint32_t index = 0u; index < 4u; ++index) {
        clearing.flags = BTBH_GPU_SCENE_VOLUME_CLEARS | BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE;
        clearing.density = shares[index];
        btbh_volume_pack_record(&clearing, &record);
        record.center_density[3] = btbh_volume_clear_share(&clearing);
        record.info[3] = btbh_volume_box_pack(1u, 1u, 1u);
        btbh_volume_medium_at_shared(&f, &record, 0u, 0u, 0u, edge_point, NULL, NULL, NULL, true, &medium);
        assert(fabsf(medium.extinction - 0.8f * (1.0f - shares[index] * w)) <= 1.0e-6f);
    }
    assert(memcmp(&medium, &whole, sizeof(whole)) == 0);
    /* (Without the read's shares a clearing's density isn't read: the record of a half clearing thins whole.) */
    btbh_volume_medium_at(&f, &record, 0u, 0u, 0u, edge_point, NULL, NULL, &medium);
    record.center_density[3] = 0.5f;
    BTBHVolumeMedium unread;
    btbh_volume_medium_at(&f, &record, 0u, 0u, 0u, edge_point, NULL, NULL, &unread);
    assert(memcmp(&medium, &whole, sizeof(whole)) == 0 && memcmp(&unread, &whole, sizeof(whole)) == 0);
    printf("fog asks (RFC 0030): a slab packs as ALONG_VIEW at its middle with the bit at ANALYTIC (ANCHOR_LIFT with "
           "ANCHOR_SLAB and an anchor), the twin's block; a churning slab runs the churn variant at ANALYTIC with the "
           "bit only; its closed form within %.1e of a march over %u rays; the lights' refusals (above 65504 too); a "
           "share of 3 under scale 1 as scale 3; NO_LOCAL_LIGHTS ignores it; a clearing's share thins by 1 - s w, 1 "
           "as CLEARS to the bit\n", worst, points);
}

/* (0.51.0, BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS) sheets of 0.3 to 2 slices' thickness and a thin height fog, at 40 places
   among the slices: the optical depth in front of an opaque point (behind, within and ahead of the sheet) against
   quadrature, as a share of the sheet's own. */
static void check_thin_layers(void) {
    float view_projection[16];
    float inverse[16];
    float position[3];
    camera(view_projection, position);
    invert(view_projection, inverse);
    BTBHVolumeFroxelUniforms u;
    memset(&u, 0, sizeof(u));
    memcpy(u.inverse_view_projection, inverse, sizeof(inverse));
    memcpy(u.view_projection, view_projection, sizeof(u.view_projection));
    memcpy(u.camera_position, position, sizeof(position));
    u.grid[0] = 16u;
    u.grid[1] = 9u;
    u.grid[2] = 32u;
    u.controls[1] = 1u;
    u.depth[0] = 1.0f;
    u.depth[1] = 33.0f;   /* slices of 1 */
    u.depth[2] = btbh_volume_curve(1.0f, 33.0f, 0.0f);
    const uint32_t i = 7u;
    const uint32_t j = 4u;
    BTBHVolumeIntegrateUniforms integrate;
    memset(&integrate, 0, sizeof(integrate));
    memcpy(integrate.inverse_view_projection, inverse, sizeof(inverse));
    memcpy(integrate.view_projection, view_projection, sizeof(view_projection));
    memcpy(integrate.grid, u.grid, sizeof(u.grid));
    memcpy(integrate.depth, u.depth, sizeof(u.depth));
    static const char *const names[4] = {"ellipsoid", "box", "gaussian", "height fog"};
    static const float thicknesses[4] = {0.3f, 0.7f, 1.0f, 2.0f};
    for (uint32_t shape = 0u; shape < 4u; ++shape) {
        /* The worst error without the option, with it, and with the one knot of the global-cap variant. */
        double worst[3] = {0.0, 0.0, 0.0};
        for (uint32_t thickness = 0u; thickness < 4u; ++thickness) {
            for (uint32_t phase = 0u; phase < 40u; ++phase) {
                const float slice = 12.0f + (float)phase / 40.0f;
                float centre[3];
                float ahead[3];
                assert(btbh_volume_froxel_point(inverse, view_projection, u.grid, u.depth, (float)i + 0.5f,
                    (float)j + 0.5f, slice, centre));
                assert(btbh_volume_froxel_point(inverse, view_projection, u.grid, u.depth, (float)i + 0.5f,
                    (float)j + 0.5f, slice + 1.0f, ahead));
                const float drop = fabsf(ahead[1] - centre[1]);   /* the height a slice of the ray spans */
                assert(drop > 0.01f);
                BTBHGPUSceneVolume volume;
                memset(&volume, 0, sizeof(volume));
                memcpy(volume.center, centre, sizeof(centre));
                volume.shape = (uint8_t)(shape < 3u ? shape : 0u);
                volume.axis_x[0] = 400.0f;
                volume.axis_y[1] = 0.5f * thicknesses[thickness] * drop;
                volume.axis_z[2] = 400.0f;
                volume.density = 0.3f;
                volume.edge_softness = 0.5f;
                BTBHVolumeRecord record;
                btbh_volume_pack_record(&volume, &record);
                record.info[2] = btbh_volume_box_pack(0u, 0u, 0u);
                record.info[3] = btbh_volume_box_pack(15u, 8u, 31u);
                u.grid[3] = shape < 3u ? 1u : 0u;
                u.height[0] = shape < 3u ? 0.0f : 0.3f;
                u.height[1] = centre[1] - 0.5f * drop;
                u.height[2] = 4.0f / (thicknesses[thickness] * drop);
                /* The truth: the extinction at 4000 points down the ray, up to 3 slices past the centre. */
                enum { STEPS = 4000 };
                static double truth[STEPS + 1];
                const float last = slice + 3.0f;
                truth[0] = 0.0;
                for (int step = 0; step < STEPS; ++step) {
                    float p[3];
                    assert(btbh_volume_froxel_point(inverse, view_projection, u.grid, u.depth, (float)i + 0.5f,
                        (float)j + 0.5f, last * ((float)step + 0.5f) / (float)STEPS, p));
                    float r = 0.0f;
                    double sigma = shape < 3u ? 0.3 * (double)btbh_volume_shape_weight(&record, p, &r)
                                              : 0.3 * exp(-(double)u.height[2] * ((double)p[1] - (double)u.height[1]));
                    truth[step + 1] = truth[step] + sigma * (double)last / (double)STEPS;
                }
                float knots[32][3];
                for (uint32_t option = 0u; option < 2u; ++option) {
                    u.controls[2] = option == 0u ? 0u : BTBH_VOLUME_CONTROL_THIN;
                    float depth_to[33];
                    depth_to[0] = 0.0f;
                    for (uint32_t k = 0u; k < 32u; ++k) {
                        float p[3];
                        BTBHVolumeMedium medium;
                        assert(btbh_volume_froxel_point(inverse, view_projection, u.grid, u.depth, (float)i + 0.5f,
                            (float)j + 0.5f, (float)k + 0.5f, p));
                        btbh_volume_medium_at(&u, &record, i, j, k, p, no_field, NULL, &medium);
                        btbh_volume_thin_knots(&medium, knots[k]);
                        assert(knots[k][0] <= knots[k][1] + 1.0e-6f && knots[k][1] <= knots[k][2] + 1.0e-6f);
                        depth_to[k + 1u] = depth_to[k] + medium.extinction;
                    }
                    for (int at = -8; at <= 8; ++at) {
                        const float q = slice + 0.3f * (float)at;
                        const float z = btbh_volume_depth_at(u.depth, q / 32.0f);
                        const double place = (double)q / (double)last * (double)STEPS;
                        const double exact = truth[(int)place];
                        const double whole = truth[STEPS];
                        for (uint32_t knot = 0u; knot < (option == 0u ? 1u : 2u); ++knot) {
                            float w = 0.0f;
                            float share = 0.0f;
                            const uint32_t held = btbh_volume_thin_slice(u.depth, 32u, z);
                            if (option == 0u) {
                                btbh_volume_lookup(u.depth, 32u, z, &w, &share);
                            } else {
                                const float stored[3] = {knots[held][0], knots[held][1],
                                    knot == 0u ? knots[held][2] : knots[held][1]};
                                btbh_volume_lookup_thin(u.depth, 32u, z, knot == 0u ? 1.0f : 2.0f, stored, &w, &share);
                            }
                            assert(share == 1.0f);
                            const float boundary = w * 32.0f + 0.5f;
                            const uint32_t low = (uint32_t)boundary < 31u ? (uint32_t)boundary : 31u;
                            const double got = (double)depth_to[low] +
                                (double)(boundary - (float)low) * (double)(depth_to[low + 1u] - depth_to[low]);
                            const double error = fabs(got - exact) / whole;
                            worst[option + knot] = error > worst[option + knot] ? error : worst[option + knot];
                        }
                    }
                }
            }
        }
        printf("thin layers, %s of 0.3 to 2 slices: the optical depth before a point is off by up to %.0f %% of the "
               "sheet's without the option, %.1f %% with it, %.1f %% with the global cap's one knot\n", names[shape],
            100.0 * worst[0], 100.0 * worst[1], 100.0 * worst[2]);
        assert(worst[0] > (shape < 3u ? 3.0 : 0.15));
        assert(worst[1] < (shape < 3u ? 0.22 : 0.03) && worst[2] < 0.35);
    }
    /* Whole froxels: lit at the middle of what the slice holds, and with nothing thin in it as without the option. */
    u.grid[3] = 0u;
    u.height[0] = 0.0f;
    u.global_albedo_density[0] = 0.8f;
    u.global_albedo_density[3] = 0.2f;
    u.sky[0] = 1.0f;
    float plain[2][4];
    float thin[2][4];
    u.controls[2] = 0u;
    btbh_volume_froxel(&u, NULL, i, j, 9u, 1.0f, no_field, NULL, plain[0], plain[1]);
    u.controls[2] = BTBH_VOLUME_CONTROL_THIN;
    btbh_volume_froxel(&u, NULL, i, j, 9u, 1.0f, no_field, NULL, thin[0], thin[1]);
    assert(memcmp(plain, thin, sizeof(plain)) == 0 && plain[0][3] > 0.0f);
    const float even[3] = {0.25f, 0.5f, 0.75f};
    assert(btbh_volume_thin_share(0.0f, even) == 0.0f && btbh_volume_thin_share(1.0f, even) == 1.0f &&
        fabsf(btbh_volume_thin_share(0.6f, even) - 0.6f) < 1.0e-6f);
}

int main(void) {
    check_fog_asks();
    check_churn();
    check_slab();
    check_anchor();
    check_refusals();
    check_slices();
    check_noise();
    check_shapes();
    check_integration();
    check_analytic();
    check_halves();
    check_second_pass();
    check_empty();
    check_asks();
    check_ramp_precision();
    check_global_cap();
    check_global_cap_review();
    check_composite_parity();
    check_thin_layers();
    printf("volumes test passed\n");
    return 0;
}
