/* Lit volumes (RFC 0019 phase 1) without a GPU: the public structs' layout, the setter's refusals of the numbers
 * (btbh_volume_check; the textures' kind is the GPU smoke's), and the CPU reference the shaders follow
 * (btbh_gpu_volumes.h): the slices and their inverse, the noise, the shapes and the records' inverse frames, the froxel
 * boxes, a uniform medium's integration against its closed form, the analytic tier's integrals against quadrature and
 * against the grid's integration of the same medium, the opacity cap, halves; what shows, from which the present tells
 * an empty frame (0.19.1). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_volumes.h"

#include <assert.h>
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
    REFUSE(v.flags = 0x80u, "flags has an unknown bit");
    REFUSE(v.flags = 0x10u, "flags has an unknown bit");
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
    REFUSE(l[0].flags = 0x40u, "Volume 0: flags has an unknown bit");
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
    REFUSE(v.fields[0].density = 1.0f, "Volume field 0: top is not above bottom");
    REFUSE(v.fields[1].density = 1.0f; v.fields[1].top = 1.0f; v.fields[1].world_rect[2] = 1.0f, "Volume field 1: world_rect");
    REFUSE(v.fields[0].channel = 4u, "channel is above 3");
    REFUSE(v.fields[0].flags = 0x20u, "Volume field 0: flags has an unknown bit");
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

int main(void) {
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
    printf("volumes test passed\n");
    return 0;
}
