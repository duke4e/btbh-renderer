#include "btbh_gpu_internal.h"
#include "btbh_gpu_hdr.h"
#include "btbh_gpu_radiance_cascades_runtime.h"
#include "btbh_gpu_fsr3.h"
#include "btbh_gpu_sdf_terrain_internal.h"
#include "btbh_gpu_world_detail.h"
#include "btbh_gpu_height_lift.h"
#include "btbh_gpu_particle.h"
#include "btbh_gpu_distortion.h"
#include "btbh_gpu_cover.h"
#include "btbh_gpu_volumes.h"

#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BTBH_GPU_MODEL_VERTEX_STRIDE 96u
#define BTBH_GPU_MODEL_NORMAL_OFFSET 12u
#define BTBH_GPU_MODEL_TANGENT_OFFSET 32u
#define BTBH_GPU_MODEL_COLOR_OFFSET 48u
#define BTBH_GPU_MODEL_JOINTS_OFFSET 64u
#define BTBH_GPU_MODEL_WEIGHTS_OFFSET 80u
#define BTBH_GPU_SCENE_INSTANCE_FLOATS 24u
#define BTBH_GPU_SCENE_INSTANCE_STRIDE \
    (BTBH_GPU_SCENE_INSTANCE_FLOATS * sizeof(float))
#define BTBH_GPU_DIRECTIONAL_SHADOW_MAP_SIZE 512u
/* The primary directional light (the sun) covers the whole view: 16 MB of D32. */
#define BTBH_GPU_PRIMARY_DIRECTIONAL_SHADOW_MAP_SIZE 2048u
#define BTBH_GPU_SPOT_SHADOW_MAP_SIZE 1024u
#define BTBH_GPU_OMNI_SHADOW_MAP_SIZE 512u
#define BTBH_GPU_OMNI_SHADOW_FACE_COUNT 6u
#define BTBH_GPU_SCENE_TRANSPARENCY_COUNT 2u
#define BTBH_GPU_SCENE_UNLIT_VARIANT_COUNT 2u
#define BTBH_GPU_SCENE_STENCIL_VARIANT_COUNT 3u
/* Bits: 1 auxiliary geometry outputs, 2 radiance cascades, 4 temporal upscaling. */
#define BTBH_GPU_SCENE_COLOR_TARGET_VARIANT_COUNT 8u
#define BTBH_GPU_SCENE_SMAA_QUALITY_COUNT 2u
#define BTBH_GPU_SCENE_ANTI_ALIASING_FXAA 3u
#define BTBH_GPU_SCENE_ANTI_ALIASING_MAX 3u
#define BTBH_GPU_SCENE_UPSCALE_MODE_MAX \
    BTBH_GPU_SCENE_UPSCALE_FSR3
#define BTBH_GPU_SCENE_PATH_CAPACITY 1024u
#define BTBH_GPU_SCENE_SHADOW_SPOT 2u
#define BTBH_GPU_SCENE_SSAO_RC_CONTACT_MODE 2u
/* BTBH_GPU_SCENE_REACTIVE_NONE: a reactive scale that rounds full alpha to 0 in the R8 mask. */
#define BTBH_GPU_SCENE_REACTIVE_NONE_SCALE 1.0e-6f

/* RFC 0009: what a scene fragment shader file samples, read from its SPIR-V names (btbh_gpu_scene_check_scene_shader).
   Six variants, and room for a host that switches shader directories; RFC 0013 adds the static vertex shaders a
   batch with the UV rect draws with (up to five), and its phase 2 the two shadowed lit particle shaders. */
#define BTBH_GPU_SCENE_SHADER_CHECK_CAPACITY 24u
typedef struct BTBHGPUSceneShaderCheck {
    char *path;
    bool has_dig_mask;
    bool has_world_detail;
    bool has_world_detail_table;
    /* RFC 0010: the radiance cascades' trace shader reads the sources' tops (btbh_gpu_scene_check_rc_shader). */
    bool has_source_top;
    /* RFC 0013: a static vertex shader reads the instance's UV rect (btbh_gpu_scene_check_uv_rect_shaders). */
    bool has_instance_uv_rect;
    /* RFC 0013 phase 2: a lit particle or scene fragment shader reads the particle transmittance map
       (btbh_gpu_scene_check_particle_shadow_shaders). */
    bool has_particle_transmittance;
    /* RFC 0014: a vertex shader writes a clip distance (its SPIR-V declares the ClipDistance capability;
       btbh_gpu_scene_check_view_shaders). */
    bool has_clip_distance;
    /* RFC 0020: a scene fragment shader takes the cover and still ice (it names the cover's block;
       btbh_gpu_scene_check_cover_shaders). */
    bool has_cover;
    /* RFC 0022 phase 2 (since 0.25.0): a lean file samples the baked surface detail
       (btbh_gpu_scene_check_lean_shader). */
    bool has_lean_detail;
} BTBHGPUSceneShaderCheck;

typedef enum BTBHGPUSceneStencilVariant {
    BTBH_GPU_SCENE_STENCIL_DISABLED = 0,
    BTBH_GPU_SCENE_STENCIL_WRITE_REFERENCE = 1,
    BTBH_GPU_SCENE_STENCIL_NOT_EQUAL_KEEP = 2
} BTBHGPUSceneStencilVariant;

typedef struct BTBHGPUSceneUniforms {
    float view_projection[16];
    float camera_right[4];
    float camera_up[4];
    float camera_position[4];
    float material_color[4];
    float uv_transform[4];
    float ambient_color_energy[4];
    float directional_direction_energy[4];
    float directional_color[4];
    float secondary_directional_direction_energy[4];
    float secondary_directional_color[4];
    uint32_t bone_offset;
    uint32_t billboard_mode;
    uint32_t unlit_enabled;
    uint32_t surface_variant;
    float surface_controls[4];
    float surface_parameters0[4];
    float surface_parameters1[4];
    /* The world curvature this frame and the previous temporal frame drew with (BTBHGPUScenePost). */
    float world_curvature[4];
    float previous_world_curvature[4];
    /* Temporal upscaling (production_temporal.hlsli): the previous frame's view-projection without
       jitter; x, y the clip-space jitter, z 1 when the draw's instances carry their motion, w 1
       while the upscaler runs. */
    float previous_view_projection[16];
    float temporal_controls[4];
    /* The bone palette the previous temporal frame drew this geometry's skin with
       (bones[previous_bone_offset + joint]); bone_offset when that frame had none. */
    uint32_t previous_bone_offset;
    /* RFC 0013: 1 for a batch with BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT (production_temporal.hlsli's
       BTBH_TEMPORAL_UNIFORMS_STATIC; the skinned shaders' first reserved word). */
    uint32_t instance_uv_rect;
    uint32_t temporal_reserved[2];
} BTBHGPUSceneUniforms;

typedef struct BTBHGPUSceneFragmentUniforms {
    float camera_position[4];
    float ambient_color_energy[4];
    float directional_direction_energy[4];
    float directional_color[4];
    float secondary_directional_direction_energy[4];
    float secondary_directional_color[4];
    float spot_position_range[4];
    float spot_direction_energy[4];
    float spot_color_falloff[4];
    float spot_cutoffs[4];
    float material_factors[4];
    float emission_color_energy[4];
    uint32_t unlit_enabled;
    float alpha_cutoff;
    uint32_t surface_variant;
    float surface_time;
    float surface_parameters0[4];
    float surface_parameters1[4];
    float irradiance_sh[9][4];
    float ground_bottom_energy[4];
    float ground_horizon_curve[4];
    float sky_top_energy[4];
    float sky_horizon_curve[4];
    float sun_color_energy[4];
    float sun_direction_size[4];
    float procedural_controls[4];
    float detail_parameters[4];
    /* x the surface wetness, y the window glow, z the rain (BTBHGPUSceneLighting), w reserved. */
    float surface_wetness[4];
    /* Cloud shadows (BTBHGPUSceneLighting): xy the layer's drift, z noise cells per render unit, w the share of
       the sun they take; cloud_shape x the sky's share under clouds, y their edges' width, z the layer's
       height, w reserved. */
    float cloud_controls[4];
    float cloud_shape[4];
    /* x the street lamps in use, y their core radius (BTBHGPUSceneLighting), zw reserved. */
    float lamp_controls[4];
    float lamp_position_reach[BTBH_GPU_SCENE_MAX_LAMPS][4];
    float lamp_color_energy[BTBH_GPU_SCENE_MAX_LAMPS][4];
    float point_light_count[4];
    float point_lights[BTBH_GPU_SCENE_POINT_LIGHTS * 2][4];
    float directional_shadow_view_projection[16];
    float secondary_directional_shadow_view_projection[16];
    float spot_shadow_view_projection[16];
    float directional_shadow_controls[4];
    float secondary_directional_shadow_controls[4];
    float spot_shadow_controls[4];
    float omni_shadow_position_range[4];
    /* (0.23.0) x 1 with BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF: the sun's tent through the comparison taps
       (production_model.frag.hlsl primary_directional_visibility); yzw reserved, 0. Last, so that every field before
       it keeps its offset: a shader from before 0.23.0, whose block ends at omni_shadow_position_range, reads what it
       read (and draws TENT). Pushed with the rest of the shadow block, only while the frame's shadows are on. */
    float shadow_filter_controls[4];
} BTBHGPUSceneFragmentUniforms;
/* The block's layout is the shaders' MaterialPBR, word for word: the new word where production_model.frag.hlsl reads it,
   and the whole under SDL's 4 KiB uniform section (MAX_UBO_SECTION_SIZE, the range Vulkan binds), past which a shadowed
   shader would read outside what is bound. */
_Static_assert(
    offsetof(BTBHGPUSceneFragmentUniforms, shadow_filter_controls) == 3152u &&
        sizeof(BTBHGPUSceneFragmentUniforms) == 3168u,
    "the scene fragment block: shadow_filter_controls at 3152, 3168 bytes in all"
);
_Static_assert(sizeof(BTBHGPUSceneFragmentUniforms) <= 4096u, "the scene fragment block stays within 4 KiB");

/* RFC 0007: where an SDF terrain's dig mask lies (production_dig_mask.hlsli); zero for a batch without one. */
typedef struct BTBHGPUSceneDigMaskUniforms {
    float origin[4];
    float scale[4];
} BTBHGPUSceneDigMaskUniforms;

/* The scene fragment shaders' second uniform buffer (production_model.frag.hlsl BatchExtension): the dig mask's
   placement, then RFC 0008's world detail (btbh_gpu_world_detail_pack); all zero for a batch without them. The
   fast unlit, radiance-cascade source and shadow shaders declare the dig mask's part only and read just that. */
typedef struct BTBHGPUSceneBatchExtensionUniforms {
    BTBHGPUSceneDigMaskUniforms dig_mask;
    float world_detail_tiles[4];
    float world_detail_controls[4];
    uint32_t world_detail_mode[4];
} BTBHGPUSceneBatchExtensionUniforms;

typedef struct BTBHGPUShadowUniforms {
    float light_view_projection[16];
    float camera_right[4];
    float camera_up[4];
    uint32_t bone_offset;
    uint32_t billboard_mode;
    uint32_t surface_variant;
    float surface_time;
    float surface_parameters0[4];
    float surface_parameters1[4];
} BTBHGPUShadowUniforms;

typedef struct BTBHGPUPostUniforms {
    float inverse_resolution[2];
    float tonemap_white;
    float cas_sharpness;
    float focus_point[2];
    float focus_direction[2];
    float focus_half_width;
    float maximum_radius_pixels;
    float blur_curve;
    float highlight_threshold;
    float highlight_gain;
    uint32_t lut_enabled;
    uint32_t cas_enabled;
    uint32_t tilt_shift_enabled;
    uint32_t ssao_enabled;
    uint32_t tonemap_mode;
    float exposure;
    float contrast;
    float inverse_view_projection[16];
    float projection_scale_y;
    float saturation;
    /* Screen-space reflections (production_ssao_resolve.frag.hlsl): x 1 when the specular target carries the
       surface's F0 (the cascades' material targets), y reserved; the view-projection the rays project with;
       the intensity, roughest reflecting surface, ray reach and hit thickness (BTBHGPUScenePost). */
    float ssr_options[2];
    float view_projection[16];
    float ssr_controls[4];
    /* The AO's radius and strength, its contact strength and direct share (BTBHGPUScenePost). */
    float ao_controls[4];
    /* The reflections' hits (since 0.10.0): x 1 for BTBH_GPU_SCENE_POST_SSR_FACING_HITS; yzw 0. */
    float ssr_hit_options[4];
} BTBHGPUPostUniforms;

/* RFC 0017: the HDR post tail's block (production_post.frag.hlsl and production_tilt_shift.frag.hlsl with
   BTBH_HDR_OUTPUT): the post block, then the highlight gain's numbers (hdr_tone: P, the knee m_k, the shoulder tau, the
   tail's peak P^(1/2.2); hdr_misc: x 1 to write the scene's heat into alpha). The shaders read hdr_tone at byte 272. */
typedef struct BTBHGPUPostHDRUniforms {
    BTBHGPUPostUniforms post;
    float hdr_tone[4];
    float hdr_misc[4];
} BTBHGPUPostHDRUniforms;
SDL_COMPILE_TIME_ASSERT(btbh_gpu_post_uniforms_size, sizeof(BTBHGPUPostUniforms) == 272u);
SDL_COMPILE_TIME_ASSERT(btbh_gpu_post_hdr_uniforms_size, sizeof(BTBHGPUPostHDRUniforms) == 304u);

/* RFC 0021 phase 2 (since 0.22.0): the temporal filter's block (production_ssao_resolve.frag.hlsl with BTBH_SSR_PASS 2):
   the half passes' post block, then the view-projection the history was drawn with and the history's controls (x 1
   when the view's history is valid, y the share of this frame, z the clamp's width in deviations, w 0). */
typedef struct BTBHGPUSSRTemporalUniforms {
    BTBHGPUPostUniforms post;
    float previous_view_projection[16];
    float history[4];
} BTBHGPUSSRTemporalUniforms;
SDL_COMPILE_TIME_ASSERT(btbh_gpu_ssr_temporal_uniforms_size, sizeof(BTBHGPUSSRTemporalUniforms) == 352u);
/* The filter's blend and clamp (RFC 0021 phase 2's decision 3: fixed, no knob). */
#define BTBH_GPU_SCENE_SSR_HISTORY_SHARE 0.125f
#define BTBH_GPU_SCENE_SSR_HISTORY_CLAMP 1.0f

/* The horizon-based ambient occlusion's passes (BTBHGPUScenePost.ssao_enabled 2, production_hbao.hlsli). */
typedef struct BTBHGPUSceneHBAOUniforms {
    float inverse_view_projection[16];
    /* ssao_radius, ssao_intensity, ssao_power, ssao_bias. */
    float controls[4];
    /* What it darkens (1 ambient, 2 with the radiance cascades, 3 contact), the debug view (bit 0). */
    uint32_t options[4];
    /* The projection's y scale. */
    float view[4];
} BTBHGPUSceneHBAOUniforms;

#define BTBH_GPU_SCENE_HBAO_CONTACT_MODE 3u

typedef struct BTBHGPUSceneSMAAUniforms {
    float metrics[4];
} BTBHGPUSceneSMAAUniforms;

/* RFC 0017: RCAS's HDR variant (production_upscale_fsr_rcas_hdr.frag): the metrics, then x the HDR tail's peak. */
typedef struct BTBHGPUSceneRCASHDRUniforms {
    float metrics[4];
    float hdr_peak[4];
} BTBHGPUSceneRCASHDRUniforms;

/* RFC 0017: the post tail's pipelines that write the frame format, one set a class (SDR, HDR): output, tilt-shift,
   LUT, CAS, FSR 1's EASU and RCAS, Lanczos, SMAA's blend, FXAA. */
typedef struct BTBHGPUSceneTailPipelines {
    SDL_GPUGraphicsPipeline *post;
    SDL_GPUGraphicsPipeline *lut;
    SDL_GPUGraphicsPipeline *cas;
    SDL_GPUGraphicsPipeline *tilt_shift;
    SDL_GPUGraphicsPipeline *lanczos;
    SDL_GPUGraphicsPipeline *easu;
    SDL_GPUGraphicsPipeline *rcas;
    SDL_GPUGraphicsPipeline *smaa_blend;
    SDL_GPUGraphicsPipeline *fxaa;
} BTBHGPUSceneTailPipelines;

/* Bloom mip chain below the render resolution: level 0 is half size. */
#define BTBH_GPU_SCENE_BLOOM_LEVELS 6u

typedef struct BTBHGPUSceneBloomUniforms {
    float source_texel_threshold[4];
    float pass_parameters[4];
} BTBHGPUSceneBloomUniforms;

/* Soft particles: the opaque scene's distance from the camera per pixel. */
typedef struct BTBHGPUSceneDistanceUniforms {
    float inverse_view_projection[16];
    float camera_position[4];
} BTBHGPUSceneDistanceUniforms;

typedef struct BTBHGPUSceneCompositeUniforms {
    float inverse_view_projection[16];
    float fog_color_density[4];
    float fog_shape[4];
    float bloom_parameters[4];
    float vignette_parameters[4];
    float fog_edge_bounds[4];
    float fog_edge[4];
} BTBHGPUSceneCompositeUniforms;

/* RFC 0018 (screen-space distortion, since 0.18.0): the displaced composite's block (production_hdr_composite.frag with
   BTBH_DISTORTION): the composite's, then 1 / the render size, the sum's clamp (render pixels) and the reactive mask's
   scale; the view's half as a plane in UV units (RFC 0014's, zero with one view); the debug view. */
typedef struct BTBHGPUSceneDistortionCompositeUniforms {
    BTBHGPUSceneCompositeUniforms composite;
    float distortion_frame[4];
    float distortion_view_plane[4];
    float distortion_debug[4];
} BTBHGPUSceneDistortionCompositeUniforms;

/* RFC 0018: the source pass's vertex block (production_distortion.vert), 3,968 bytes: the view's matrix and its half's
   clip-space plane, then up to BTBH_DISTORTION_SOURCES_PER_DRAW records. Pushed whole (zeros past the draw's
   sources), so no read of the block passes what was pushed. */
typedef struct BTBHGPUSceneDistortionPassUniforms {
    float view_projection[16];
    float clip_plane[4];
    float reserved[12];
    BTBHDistortionRecord sources[BTBH_DISTORTION_SOURCES_PER_DRAW];
} BTBHGPUSceneDistortionPassUniforms;
_Static_assert(sizeof(BTBHDistortionRecord) == 64u, "a distortion record is four float4");
_Static_assert(sizeof(BTBHGPUSceneDistortionPassUniforms) == 3968u, "the source pass's block stays under 4 KiB");

/* The displaced composite's pipelines: production_post.vert with production_hdr_composite_distort.frag, with
   _distort_reactive.frag (FSR 3: two targets), and production_post_view.vert with the first (scene views). */
enum {
    BTBH_GPU_SCENE_DISTORTION_COMPOSITE_PLAIN = 0,
    BTBH_GPU_SCENE_DISTORTION_COMPOSITE_REACTIVE = 1,
    BTBH_GPU_SCENE_DISTORTION_COMPOSITE_VIEWS = 2,
    BTBH_GPU_SCENE_DISTORTION_COMPOSITE_COUNT = 3
};

/* RFC 0019 (lit volumes, phase 1): the apply pass's pipelines, each for the grid (production_volume_apply.frag, with
   _reactive.frag under FSR 3) and the analytic tier (production_volume_analytic.frag, which writes no reactive mask):
   production_post.vert, and production_post_view.vert for scene views. */
enum {
    BTBH_GPU_SCENE_VOLUME_APPLY_PLAIN = 0,
    BTBH_GPU_SCENE_VOLUME_APPLY_REACTIVE = 1,
    BTBH_GPU_SCENE_VOLUME_APPLY_VIEWS = 2,
    BTBH_GPU_SCENE_VOLUME_APPLY_COUNT = 3
};
_Static_assert(sizeof(BTBHVolumeRecord) == 128u, "a volume record is eight float4");
_Static_assert(sizeof(BTBHVolumeFieldUniforms) == 112u, "a volume field's block is seven float4");
_Static_assert(sizeof(BTBHVolumeFroxelUniforms) == 3056u, "the froxel pass's block");
_Static_assert(sizeof(BTBHVolumeInUniforms) % 16u == 0u, "the IN_VOLUMES block is whole float4");
_Static_assert(sizeof(BTBHVolumeFroxelUniforms) % 16u == 0u && sizeof(BTBHVolumeAnalyticUniforms) % 16u == 0u &&
    sizeof(BTBHVolumeApplyUniforms) % 16u == 0u && sizeof(BTBHVolumeIntegrateUniforms) % 16u == 0u,
    "the volumes' blocks are whole float4");

/* RFC 0019: one view's grid. The froxel pass writes scatter (the light scattered per unit extinction, extinction),
   emission (per unit length, the local volumes' extinction) and visibility[1 - visibility_index] (the sun map's share,
   blended with visibility[visibility_index], the last frame's, in r); the integrate pass integrated (scattered light,
   transmittance) and local (the local volumes' transmittance in r). The history is valid when the last frame drew this
   view's grid at the same size and slices (previous_depth: near, far, the curve's constant), its camera then
   previous_view_projection. Since 0.19.1 empty frames keep it (they write nothing of the grid), empty_frames of them
   since the last drawn one, at most BTBH_GPU_SCENE_VOLUME_EMPTY_HISTORY_FRAMES. */
typedef struct BTBHGPUSceneVolumeView {
    SDL_GPUTexture *scatter;
    SDL_GPUTexture *emission;
    SDL_GPUTexture *visibility[2];
    SDL_GPUTexture *integrated;
    SDL_GPUTexture *local;
    uint32_t grid[3];
    uint32_t visibility_index;
    bool history_valid;
    uint32_t empty_frames;
    float previous_view_projection[16];
    float previous_depth[4];
} BTBHGPUSceneVolumeView;

/* RFC 0019 (since 0.19.1): the records' transfer buffers, one a frame in turn: more than the 3 frames in flight SDL
   allows a window whose frames its swapchain throttles (SDL_SetGPUAllowedFramesInFlight), so that there the one a
   frame maps is no longer in flight and SDL makes no copy of it. A hidden or minimized window's frames aren't
   throttled: there a slot can still be in flight, and the map's cycle true keeps it correct (SDL makes a 32 KiB
   copy). */
#define BTBH_GPU_SCENE_VOLUME_RECORD_TRANSFERS 4u
/* RFC 0019 (since 0.19.1): the most empty frames in a row a view's history outlives (1 s at 60 Hz): past them the next
   frame that draws starts afresh, as after a frame without volumes, so that shadows that moved meanwhile (the sun, the
   casters) don't linger in its god rays for the 20 or so frames a history takes to settle. */
#define BTBH_GPU_SCENE_VOLUME_EMPTY_HISTORY_FRAMES 60u

/* RFC 0019: what the window's volumes made (by the first frame that draws them, or a prewarm with them set), and what a
   frame packs: each view's records (the window's volumes culled by its grid, with their froxel boxes) one after the
   other in the storage buffer (record_first, record_count), the views' blocks. storage: whether the device makes 3D
   RGBA16F and RGBA8 storage textures. Since 0.19.1 nothing of it is written with cycle true (SDL kept a copy of each
   grid texture, and of the records' buffers, per frame in flight, made on a grid's next frames) but the records'
   transfer buffers, which take turns (record_transfer_next). */
typedef struct BTBHGPUSceneVolumeRuntime {
    BTBHGPUSceneVolumeView views[BTBH_GPU_SCENE_MAX_VIEWS];
    SDL_GPUComputePipeline *froxel_pipeline;
    SDL_GPUComputePipeline *integrate_pipeline;
    /* Since 0.20.0: the two passes' global-cap variants (BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL capping), made
       by a setting that runs them instead of the two above. */
    SDL_GPUComputePipeline *froxel_global_cap_pipeline;
    SDL_GPUComputePipeline *integrate_global_cap_pipeline;
    SDL_GPUGraphicsPipeline *apply_pipelines[BTBH_GPU_SCENE_VOLUME_APPLY_COUNT];
    SDL_GPUGraphicsPipeline *analytic_pipelines[BTBH_GPU_SCENE_VOLUME_APPLY_COUNT];
    SDL_GPUSampler *linear_sampler;
    SDL_GPUSampler *nearest_sampler;
    SDL_GPUSampler *compare_sampler;
    SDL_GPUTexture *fallback_field;
    SDL_GPUTexture *fallback_shadow;
    SDL_GPUTexture *fallback_history;
    SDL_GPUBuffer *record_buffer;
    SDL_GPUTransferBuffer *record_transfers[BTBH_GPU_SCENE_VOLUME_RECORD_TRANSFERS];
    uint32_t record_transfer_next;
    BTBHVolumeRecord records[BTBH_VOLUME_RECORD_CAPACITY];
    uint32_t record_first[BTBH_GPU_SCENE_MAX_VIEWS];
    uint32_t record_count[BTBH_GPU_SCENE_MAX_VIEWS];
    BTBHVolumeFroxelUniforms froxel_uniforms[BTBH_GPU_SCENE_MAX_VIEWS];
    BTBHVolumeIntegrateUniforms integrate_uniforms[BTBH_GPU_SCENE_MAX_VIEWS];
    BTBHVolumeApplyUniforms apply_uniforms[BTBH_GPU_SCENE_MAX_VIEWS];
    BTBHVolumeAnalyticUniforms analytic_uniforms[BTBH_GPU_SCENE_MAX_VIEWS];
    /* The IN_VOLUMES variants' blocks, each view's (its blend set per batch). */
    BTBHVolumeInUniforms in_uniforms[BTBH_GPU_SCENE_MAX_VIEWS];
    uint64_t frame_index;
    /* The volume passes (froxel, integrate, apply or analytic) the window's last frame encoded, for the smokes (since
       0.19.1: 0 on an empty frame). */
    uint32_t encoded_passes;
    /* 0: not asked yet, 1: yes, 2: no. */
    int storage;
    /* Since 0.19.1: whether empty frames skip their passes (btbh_gpu_scene_volume_empty_skip), as storage. */
    int empty_skip;
} BTBHGPUSceneVolumeRuntime;

/* One skinned pose's bone palette as a temporal frame drew it (the next frame's previous palette). */
typedef struct BTBHGPUSceneTemporalPalette {
    const BTBHGPUAnimationPose *pose;
    uint32_t skin_index;
    uint32_t joint_count;
    uint32_t first_matrix;
} BTBHGPUSceneTemporalPalette;

/* RFC 0012: one set of static model pipelines, indexed as model_pipelines. */
typedef SDL_GPUGraphicsPipeline *BTBHGPUSceneModelPipelineSet[
    BTBH_GPU_SCENE_COLOR_TARGET_VARIANT_COUNT
][
    BTBH_GPU_SCENE_BLEND_COUNT
][BTBH_GPU_SCENE_DEPTH_COUNT]
[BTBH_GPU_SCENE_TRANSPARENCY_COUNT]
[BTBH_GPU_SCENE_CULL_COUNT]
[BTBH_GPU_SCENE_STENCIL_VARIANT_COUNT]
[BTBH_GPU_SCENE_UNLIT_VARIANT_COUNT];

/* RFC 0012: the lifted static batches' pipelines (production_model_lift.vert, production_model_detail_table_lift.vert),
   [0 without a world-detail table, 1 with][0 the sun's and the omni shadow, 1 the sun's only, 2 unshadowed]. Made by
   the first lifted batch (btbh_gpu_scene_ensure_model_pipeline), so a host that lifts nothing never holds them. */
typedef struct BTBHGPUSceneLiftPipelines {
    BTBHGPUSceneModelPipelineSet sets[2][3];
} BTBHGPUSceneLiftPipelines;

/* RFC 0020: the cover variants' pipelines (production_model_cover*.frag, drawn by a batch whose cover layer is on and
   by a still-ice batch), [0 static, 1 skinned, 2 with a world-detail table, 3 lifted, 4 lifted with a table][0 the
   sun's and the omni shadow, 1 the sun's only, 2 unshadowed], indexed within as model_pipelines (never fast unlit).
   Made by the first such batch, or a prewarm with a batch that has a cover bit or is still ice, so a host that covers
   nothing never holds them. */
typedef struct BTBHGPUSceneCoverPipelines {
    BTBHGPUSceneModelPipelineSet sets[5][3];
} BTBHGPUSceneCoverPipelines;

/* RFC 0019: the IN_VOLUMES variants' pipelines (BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES on a frame with volumes): the
   fast unlit shader's (production_model_unlit_volumes.frag) [0 static, 1 skinned, 2 lifted], indexed within as
   model_pipelines (fast unlit only), and the lit particle's (production_particle_lit*_volumes.frag) as
   lit_particle_pipelines. Made by the first such batch, or a prewarm with volumes set and a batch with the bit. */
typedef struct BTBHGPUSceneVolumePipelines {
    BTBHGPUSceneModelPipelineSet unlit[3];
    SDL_GPUGraphicsPipeline *lit_particle[3][2]
        [BTBH_GPU_SCENE_DEPTH_COUNT]
        [BTBH_GPU_SCENE_CULL_COUNT]
        [BTBH_GPU_SCENE_STENCIL_VARIANT_COUNT];
} BTBHGPUSceneVolumePipelines;

/* RFC 0016: the depth prepass's static vertex shaders (btbh_gpu_scene_prepass_kind). */
#define BTBH_GPU_SCENE_PREPASS_KIND_COUNT 4u

/* RFC 0016: the depth prepass's pipelines: a static vertex shader with production_shadow_fast.frag, no colour target,
   the scene's depth format, depth LESS with writes, no stencil test, [0 production_model.vert, 1
   production_model_detail_table.vert, 2 production_model_lift.vert, 3 production_model_detail_table_lift.vert][cull].
   And the opaque pass's for prepassed batches (opaque): the scene pipelines they would draw with, but with depth
   LESS_EQUAL and depth writes off (v2's decision of 2026-11-29, in phase 1: the prepass wrote the depth, and with writes
   on the scene shader's discard kept the depth test late), [0 the plain fragment shaders, 1 the cover's][vertex shader,
   as above][0 the sun's and the omni shadow, 1 the sun's only, 2 unshadowed][colour target variant, as
   model_pipelines][cull]: such a batch is opaque (blend ALPHA, no transparency), has no stencil and never takes the fast
   unlit shader, so nothing else picks its pipeline. Made by the first frame (or prewarm) with a batch that draws in the
   prepass, so a host that flags nothing never holds them. */
typedef struct BTBHGPUScenePrepassPipelines {
    SDL_GPUGraphicsPipeline *pipelines[BTBH_GPU_SCENE_PREPASS_KIND_COUNT][BTBH_GPU_SCENE_CULL_COUNT];
    SDL_GPUGraphicsPipeline *opaque[2][BTBH_GPU_SCENE_PREPASS_KIND_COUNT][3]
        [BTBH_GPU_SCENE_COLOR_TARGET_VARIANT_COUNT][BTBH_GPU_SCENE_CULL_COUNT];
} BTBHGPUScenePrepassPipelines;

/* RFC 0022 (since 0.24.0, BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS): the lean file a lean frame's lit batches draw with
   (btbh_gpu_scene_lean_set), the lean pipelines' shadow set. LEAN_OFF: not a lean frame. */
typedef enum BTBHGPUSceneLeanSet {
    /* production_model_lean.frag: the sun's shadow on. */
    BTBH_GPU_SCENE_LEAN_SUN = 0,
    /* production_model_lean_spot.frag: the sun's off, the spot's 2D map on, the opaque pass into one colour target. */
    BTBH_GPU_SCENE_LEAN_SPOT = 1,
    /* production_model_lean_unshadowed.frag: every other lean frame. */
    BTBH_GPU_SCENE_LEAN_UNSHADOWED = 2,
    BTBH_GPU_SCENE_LEAN_SET_COUNT = 3,
    BTBH_GPU_SCENE_LEAN_OFF = 3
} BTBHGPUSceneLeanSet;
_Static_assert(BTBH_GPU_SCENE_LEAN_OFF == BTBH_GPU_SCENE_LEAN_SET_COUNT && BTBH_GPU_SCENE_LEAN_OFF <= 255,
    "a lean set, or LEAN_OFF past them, in BTBHGPUSceneFrameSetup.lean_set's byte");
_Static_assert(BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS == 32u && (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS &
    (BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO | BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY |
     BTBH_GPU_SCENE_POST_SSR_FACING_HITS | BTBH_GPU_SCENE_POST_DISTORTION |
     BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION)) == 0u, "the lean scene shaders take post bit 5, a bit of their own");

/* RFC 0022: the lean files' pipelines, [0 static, 1 skinned, 2 with a world-detail table, 3 lifted, 4 lifted with a
   table][BTBHGPUSceneLeanSet], indexed within as model_pipelines (never fast unlit, whose batches keep the full sets),
   and the prepassed batches' opaque twins (BTBHGPUScenePrepassPipelines.opaque's: [vertex shader][lean set][colour
   target variant][cull]). The spot's set holds pipelines with one colour target only (btbh_gpu_scene_lean_set). Made by
   the first lean frame or prewarm with a batch that draws one, so a host that never sets the flag holds none. */
typedef struct BTBHGPUSceneLeanPipelines {
    BTBHGPUSceneModelPipelineSet sets[5][BTBH_GPU_SCENE_LEAN_SET_COUNT];
    SDL_GPUGraphicsPipeline *prepassed[BTBH_GPU_SCENE_PREPASS_KIND_COUNT][BTBH_GPU_SCENE_LEAN_SET_COUNT]
        [BTBH_GPU_SCENE_COLOR_TARGET_VARIANT_COUNT][BTBH_GPU_SCENE_CULL_COUNT];
} BTBHGPUSceneLeanPipelines;

typedef struct BTBHGPUSceneRunVerify BTBHGPUSceneRunVerify;

/* RFC 0014 (scene views, since 0.16.0): the screen-space passes that read a view's camera, drawn clipped to each view's
   half (production_post_view.vert with the pass's own fragment shader). */
typedef enum BTBHGPUSceneViewPipeline {
    BTBH_GPU_SCENE_VIEW_PIPELINE_SSAO = 0,
    BTBH_GPU_SCENE_VIEW_PIPELINE_SSAO_DENOISE = 1,
    BTBH_GPU_SCENE_VIEW_PIPELINE_SSAO_RESOLVE = 2,
    BTBH_GPU_SCENE_VIEW_PIPELINE_HBAO = 3,
    BTBH_GPU_SCENE_VIEW_PIPELINE_HBAO_DENOISE = 4,
    BTBH_GPU_SCENE_VIEW_PIPELINE_HBAO_RESOLVE = 5,
    BTBH_GPU_SCENE_VIEW_PIPELINE_DISTANCE = 6,
    BTBH_GPU_SCENE_VIEW_PIPELINE_COMPOSITE = 7,
    /* RFC 0021 (since 0.20.0): the half-size reflections' passes (BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION). */
    BTBH_GPU_SCENE_VIEW_PIPELINE_SSR_TRACE = 8,
    BTBH_GPU_SCENE_VIEW_PIPELINE_SSR_TEMPORAL = 9,   /* (0.20.0's denoise until 0.22.0) */
    BTBH_GPU_SCENE_VIEW_PIPELINE_SSR_UPSAMPLE = 10,
    BTBH_GPU_SCENE_VIEW_PIPELINE_COUNT = 11
} BTBHGPUSceneViewPipeline;

/* RFC 0021 (since 0.20.0): the half-size reflections' passes for one view (BTBHGPUSceneRuntime.ssr_half_pipelines),
   in the order they run. */
typedef enum BTBHGPUSceneSSRHalfPass {
    BTBH_GPU_SCENE_SSR_HALF_TRACE = 0,
    BTBH_GPU_SCENE_SSR_HALF_TEMPORAL = 1,   /* (0.20.0's denoise until 0.22.0, RFC 0021 phase 2) */
    BTBH_GPU_SCENE_SSR_HALF_UPSAMPLE = 2,
    BTBH_GPU_SCENE_SSR_HALF_COUNT = 3
} BTBHGPUSceneSSRHalfPass;

struct BTBHGPUSceneRuntime {
    SDL_GPUGraphicsPipeline *model_pipelines[
        BTBH_GPU_SCENE_COLOR_TARGET_VARIANT_COUNT
    ][
        BTBH_GPU_SCENE_BLEND_COUNT
    ][BTBH_GPU_SCENE_DEPTH_COUNT]
    [BTBH_GPU_SCENE_TRANSPARENCY_COUNT]
    [BTBH_GPU_SCENE_CULL_COUNT]
    [BTBH_GPU_SCENE_STENCIL_VARIANT_COUNT]
    [BTBH_GPU_SCENE_UNLIT_VARIANT_COUNT];
    SDL_GPUGraphicsPipeline *animated_model_pipelines[
        BTBH_GPU_SCENE_COLOR_TARGET_VARIANT_COUNT
    ][
        BTBH_GPU_SCENE_BLEND_COUNT
    ][BTBH_GPU_SCENE_DEPTH_COUNT]
    [BTBH_GPU_SCENE_TRANSPARENCY_COUNT]
    [BTBH_GPU_SCENE_CULL_COUNT]
    [BTBH_GPU_SCENE_STENCIL_VARIANT_COUNT]
    [BTBH_GPU_SCENE_UNLIT_VARIANT_COUNT];
    SDL_GPUGraphicsPipeline *non_omni_shadowed_model_pipelines[
        BTBH_GPU_SCENE_COLOR_TARGET_VARIANT_COUNT
    ][
        BTBH_GPU_SCENE_BLEND_COUNT
    ][BTBH_GPU_SCENE_DEPTH_COUNT]
    [BTBH_GPU_SCENE_TRANSPARENCY_COUNT]
    [BTBH_GPU_SCENE_CULL_COUNT]
    [BTBH_GPU_SCENE_STENCIL_VARIANT_COUNT]
    [BTBH_GPU_SCENE_UNLIT_VARIANT_COUNT];
    SDL_GPUGraphicsPipeline
        *non_omni_shadowed_animated_model_pipelines[
            BTBH_GPU_SCENE_COLOR_TARGET_VARIANT_COUNT
        ][
            BTBH_GPU_SCENE_BLEND_COUNT
        ][BTBH_GPU_SCENE_DEPTH_COUNT]
        [BTBH_GPU_SCENE_TRANSPARENCY_COUNT]
        [BTBH_GPU_SCENE_CULL_COUNT]
        [BTBH_GPU_SCENE_STENCIL_VARIANT_COUNT]
        [BTBH_GPU_SCENE_UNLIT_VARIANT_COUNT];
    SDL_GPUGraphicsPipeline *unshadowed_model_pipelines[
        BTBH_GPU_SCENE_COLOR_TARGET_VARIANT_COUNT
    ][
        BTBH_GPU_SCENE_BLEND_COUNT
    ][BTBH_GPU_SCENE_DEPTH_COUNT]
    [BTBH_GPU_SCENE_TRANSPARENCY_COUNT]
    [BTBH_GPU_SCENE_CULL_COUNT]
    [BTBH_GPU_SCENE_STENCIL_VARIANT_COUNT]
    [BTBH_GPU_SCENE_UNLIT_VARIANT_COUNT];
    SDL_GPUGraphicsPipeline *unshadowed_animated_model_pipelines[
        BTBH_GPU_SCENE_COLOR_TARGET_VARIANT_COUNT
    ][
        BTBH_GPU_SCENE_BLEND_COUNT
    ][BTBH_GPU_SCENE_DEPTH_COUNT]
    [BTBH_GPU_SCENE_TRANSPARENCY_COUNT]
    [BTBH_GPU_SCENE_CULL_COUNT]
    [BTBH_GPU_SCENE_STENCIL_VARIANT_COUNT]
    [BTBH_GPU_SCENE_UNLIT_VARIANT_COUNT];
    /* RFC 0009: a static batch with a world-detail table draws with production_model_detail_table.vert, which
       reads each vertex's table index; the other static batches' production_model.vert doesn't (a sixth vertex
       attribute made every static draw dearer). Their pipelines, as model_pipelines, non_omni_shadowed_ and
       unshadowed_model_pipelines. */
    SDL_GPUGraphicsPipeline *table_model_pipelines[
        BTBH_GPU_SCENE_COLOR_TARGET_VARIANT_COUNT
    ][
        BTBH_GPU_SCENE_BLEND_COUNT
    ][BTBH_GPU_SCENE_DEPTH_COUNT]
    [BTBH_GPU_SCENE_TRANSPARENCY_COUNT]
    [BTBH_GPU_SCENE_CULL_COUNT]
    [BTBH_GPU_SCENE_STENCIL_VARIANT_COUNT]
    [BTBH_GPU_SCENE_UNLIT_VARIANT_COUNT];
    SDL_GPUGraphicsPipeline *non_omni_shadowed_table_model_pipelines[
        BTBH_GPU_SCENE_COLOR_TARGET_VARIANT_COUNT
    ][
        BTBH_GPU_SCENE_BLEND_COUNT
    ][BTBH_GPU_SCENE_DEPTH_COUNT]
    [BTBH_GPU_SCENE_TRANSPARENCY_COUNT]
    [BTBH_GPU_SCENE_CULL_COUNT]
    [BTBH_GPU_SCENE_STENCIL_VARIANT_COUNT]
    [BTBH_GPU_SCENE_UNLIT_VARIANT_COUNT];
    SDL_GPUGraphicsPipeline *unshadowed_table_model_pipelines[
        BTBH_GPU_SCENE_COLOR_TARGET_VARIANT_COUNT
    ][
        BTBH_GPU_SCENE_BLEND_COUNT
    ][BTBH_GPU_SCENE_DEPTH_COUNT]
    [BTBH_GPU_SCENE_TRANSPARENCY_COUNT]
    [BTBH_GPU_SCENE_CULL_COUNT]
    [BTBH_GPU_SCENE_STENCIL_VARIANT_COUNT]
    [BTBH_GPU_SCENE_UNLIT_VARIANT_COUNT];
    BTBHGPUSceneLiftPipelines *lift_pipelines;
    BTBHGPUSceneCoverPipelines *cover_pipelines;
    BTBHGPUSceneVolumePipelines *volume_pipelines;
    /* RFC 0016: NULL until a flagged batch made them. */
    BTBHGPUScenePrepassPipelines *prepass_pipelines;
    /* RFC 0022: NULL until a lean frame or prewarm made one. */
    BTBHGPUSceneLeanPipelines *lean_pipelines;
    /* RFC 0022 phase 2 (since 0.25.0): whether the runtime holds the device's baked surface detail
       (BTBHGPUDevice.lean_detail_texture and _sampler, counted in its lean_detail_users), which its first lean pipeline
       (a frame's or a prewarm's) takes, baking it if the device has none (btbh_gpu_scene_lean_detail_bake); false
       until then, so a runtime that never draws lean holds nothing of it. Bound after the dig mask to every lean
       batch; given back with the runtime (btbh_gpu_window_release_scene). */
    bool lean_detail_held;
    /* RFC 0013: the lit particles' pipelines (production_model.vert with production_particle_lit.frag, its
       _2d_shadows or its _unshadowed sibling), [0 the sun's and the omni shadow, 1 the sun's only, 2 unshadowed]
       [1 while the temporal upscaler runs][depth][cull][stencil]: always transparent with straight alpha, so their
       colour targets are the transparent pass's alone. */
    SDL_GPUGraphicsPipeline *lit_particle_pipelines[3][2]
        [BTBH_GPU_SCENE_DEPTH_COUNT]
        [BTBH_GPU_SCENE_CULL_COUNT]
        [BTBH_GPU_SCENE_STENCIL_VARIANT_COUNT];
    /* RFC 0013 phase 2: the particle transmittance map (RGBA16F in sun space, half or a quarter of the sun map's size)
       and its pipeline (production_particle_transmittance.vert and .frag), made by the first frame (or prewarm) that
       draws it, so a host that never sets BTBHGPUSceneLighting.particle_shadow holds neither. */
    SDL_GPUTexture *particle_transmittance_texture;
    uint32_t particle_transmittance_width;
    uint32_t particle_transmittance_height;
    SDL_GPUGraphicsPipeline *particle_transmittance_pipeline;
    SDL_GPUGraphicsPipeline
        *shadow_pipelines[BTBH_GPU_SCENE_CULL_COUNT];
    SDL_GPUGraphicsPipeline
        *fast_shadow_pipelines[BTBH_GPU_SCENE_CULL_COUNT];
    SDL_GPUGraphicsPipeline
        *non_discard_shadow_pipelines[BTBH_GPU_SCENE_CULL_COUNT];
    SDL_GPUGraphicsPipeline
        *animated_shadow_pipelines[BTBH_GPU_SCENE_CULL_COUNT];
    SDL_GPUGraphicsPipeline
        *animated_non_discard_shadow_pipelines[
            BTBH_GPU_SCENE_CULL_COUNT
        ];
    SDL_GPUGraphicsPipeline *ssao_pipeline;
    SDL_GPUGraphicsPipeline *ssao_denoise_pipeline;
    SDL_GPUGraphicsPipeline *ssao_resolve_pipeline;
    SDL_GPUGraphicsPipeline *hbao_pipeline;
    SDL_GPUGraphicsPipeline *hbao_denoise_pipeline;
    SDL_GPUGraphicsPipeline *hbao_resolve_pipeline;
    SDL_GPUGraphicsPipeline *post_lut_pipeline;
    SDL_GPUGraphicsPipeline *post_cas_pipeline;
    SDL_GPUGraphicsPipeline *post_tilt_shift_pipeline;
    SDL_GPUGraphicsPipeline *upscale_lanczos_pipeline;
    SDL_GPUGraphicsPipeline *upscale_fsr_easu_pipeline;
    SDL_GPUGraphicsPipeline *upscale_fsr_rcas_pipeline;
    SDL_GPUGraphicsPipeline *post_pipeline;
    SDL_GPUGraphicsPipeline *smaa_edge_pipelines[
        BTBH_GPU_SCENE_SMAA_QUALITY_COUNT
    ];
    SDL_GPUGraphicsPipeline *smaa_weight_pipelines[
        BTBH_GPU_SCENE_SMAA_QUALITY_COUNT
    ];
    SDL_GPUGraphicsPipeline *smaa_blend_pipeline;
    SDL_GPUGraphicsPipeline *fxaa_pipeline;
    SDL_GPUGraphicsPipeline *bloom_downsample_pipeline;
    SDL_GPUGraphicsPipeline *bloom_upsample_pipeline;
    SDL_GPUGraphicsPipeline *hdr_composite_pipeline;
    SDL_GPUGraphicsPipeline *scene_distance_pipeline;
    /* RFC 0017 (since 0.17.0): the post tail's frame-format pipelines above (BTBHGPUSceneTailPipelines) are the class
       tail_hdr says (the HDR variants into RGBA16F when true); tail_stash holds the other class's, so switching back
       and forth makes nothing anew. tail_format: the format the tail's targets and pipelines were made in (invalid
       until the first frame). */
    bool tail_hdr;
    SDL_GPUTextureFormat tail_format;
    BTBHGPUSceneTailPipelines tail_stash;
    /* Per batch of the scene being drawn: its dug_by terrain's dig mask, or a NULL texture (RFC 0007). */
    BTBHGPUSdfTerrainMaskBinding *dig_bindings;
    uint32_t dig_binding_capacity;
    /* The scene fragment shaders checked for the dig mask, the world detail and the world-detail table
       (btbh_gpu_scene_check_scene_shader), and whether they sample them: each path is read once (the variant a
       present draws with changes with its shadows and the radiance cascades). */
    BTBHGPUSceneShaderCheck scene_shader_checks[BTBH_GPU_SCENE_SHADER_CHECK_CAPACITY];
    uint32_t scene_shader_check_next;
    BTBHGPUTexture *fallback_texture;
    BTBHGPUTexture *normal_fallback_texture;
    /* RFC 0009: a 1x1, one-layer array in the world-detail table's slot of a batch without a table (the slot's
       view must be an array even where nothing samples it). */
    BTBHGPUTexture *fallback_array_texture;
    BTBHGPUTexture *smaa_area_texture;
    BTBHGPUTexture *smaa_search_texture;
    SDL_GPUTexture *brdf_lut_texture;
    SDL_GPUSampler *brdf_lut_sampler;
    SDL_GPUTexture *depth_texture;
    SDL_GPUTexture *scene_color_texture;
    /* The scene as it was before the first refracting batch (BTBH_GPU_SCENE_SURFACE_REFRACT); made on the
       first frame that draws one. */
    SDL_GPUTexture *refraction_texture;
    uint32_t refraction_width;
    uint32_t refraction_height;
    SDL_GPUTexture *ambient_texture;
    SDL_GPUTexture *ambient_specular_texture;
    SDL_GPUTexture *normal_texture;
    SDL_GPUTexture *emission_texture;
    SDL_GPUTexture *ssao_texture;
    SDL_GPUTexture *ssao_denoised_texture;
    SDL_GPUTexture *ssao_resolved_texture;
    /* The horizon-based occlusion's half-resolution visibility and view depth, before and after its denoise. */
    SDL_GPUTexture *hbao_texture;
    SDL_GPUTexture *hbao_denoised_texture;
    uint32_t hbao_width;
    uint32_t hbao_height;
    /* RFC 0021 (since 0.20.0, BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION), made by the first frame with the flag and SSR
       (or a prewarm with them), so a host that never sets it holds none of it: the reflections traced ([0]) and, since
       0.22.0 (RFC 0021 phase 2), filtered into [1] and [2] by turns (the history), at half the render size each way,
       rounded up (RGBA16F: production_ssao_resolve.frag.hlsl's BTBH_SSR_PASS blocks say what a texel holds), the blocks'
       classes the trace writes beside [0] (RGBA16F, the class itself), the point sampler the filter and the upsample read
       them with (a texel centre exactly, no neighbour mixed in), and their passes' pipelines for one view
       (BTBHGPUSceneSSRHalfPass; the clipped ones are view_pipelines'). Kept when a frame runs without the flag, as the
       HBAO's targets and the volumes' grids are (so that what a prewarm made, or a player's switch back, comes without
       a hitch); the targets are made anew at a new render size, and everything goes with the runtime. */
    SDL_GPUTexture *ssr_half_textures[3];
    SDL_GPUTexture *ssr_half_class_texture;
    uint32_t ssr_half_width;
    uint32_t ssr_half_height;
    SDL_GPUSampler *ssr_half_sampler;
    SDL_GPUGraphicsPipeline *ssr_half_pipelines[BTBH_GPU_SCENE_SSR_HALF_COUNT];
    /* RFC 0021 phase 2 (since 0.22.0): the temporal filter's history. ssr_half_history: the target ([1] or [2]) the
       last frame's filter wrote (0: none yet); ssr_half_history_views: the view count of the scene frame that wrote it,
       0 when there is none to take (no frame yet; a scene frame since without the flag or SSR, or one that didn't run
       the passes to the end; one dropped before it was submitted; new targets); that frame's render size (another drops
       it, though the targets, half its size, may stay); per view, the half's plane in UV units (the view's uv_plane: a
       change of the views' halves drops it), the view-projection it drew with (FSR 3's jitter in it) and, for an
       orthographic one, its depth range (the history's plane depths are in it). A render into a target runs in a
       runtime of its own and keeps none. */
    uint32_t ssr_half_history;
    uint32_t ssr_half_history_views;
    uint32_t ssr_half_history_render_width;
    uint32_t ssr_half_history_render_height;
    float ssr_half_history_planes[BTBH_GPU_SCENE_MAX_VIEWS][4];
    float ssr_half_previous_view_projection[BTBH_GPU_SCENE_MAX_VIEWS][16];
    float ssr_half_previous_depth_range[BTBH_GPU_SCENE_MAX_VIEWS];
    /* RFC 0021 phase 2 (since 0.22.0): ssao_resolved_texture's size, 0 x 0 while it isn't made (a runtime whose frames
       trace the reflections at half size without the occlusion never writes it, so never makes it). */
    uint32_t ssao_resolved_width;
    uint32_t ssao_resolved_height;
    SDL_GPUTexture *scene_distance_texture;
    uint32_t scene_distance_width;
    uint32_t scene_distance_height;
    SDL_GPUTexture *post_ping_texture;
    SDL_GPUTexture *post_pong_texture;
    SDL_GPUTexture *final_color_texture;
    SDL_GPUTexture *upscaled_color_texture;
    /* FSR1's RCAS output, the size of upscaled_color_texture. */
    SDL_GPUTexture *sharpened_color_texture;
    SDL_GPUTexture *composite_color_texture;
    SDL_GPUTexture *post_color_texture;
    SDL_GPUTexture *smaa_edges_texture;
    SDL_GPUTexture *smaa_weights_texture;
    SDL_GPUTexture *bloom_down_textures[BTBH_GPU_SCENE_BLOOM_LEVELS];
    /* The last level has no upsample: its downsample is the widest blur. */
    SDL_GPUTexture *bloom_up_textures[BTBH_GPU_SCENE_BLOOM_LEVELS];
    uint32_t bloom_level_width[BTBH_GPU_SCENE_BLOOM_LEVELS];
    uint32_t bloom_level_height[BTBH_GPU_SCENE_BLOOM_LEVELS];
    uint32_t bloom_width;
    uint32_t bloom_height;
    SDL_GPUTexture *directional_shadow_textures[3];
    uint32_t directional_shadow_width;
    uint32_t directional_shadow_height;
    SDL_GPUTexture *omni_shadow_texture;
    SDL_GPUSampler *directional_shadow_sampler;
    /* The primary map's comparison sampler (2x2 percentage-closer filtering by the hardware), for the
       soft sun shadow filter and (since 0.23.0) BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF. The fill's and the spot's maps
       have none: their tents gather. */
    SDL_GPUSampler *directional_shadow_compare_sampler;
    SDL_GPUSampler *scene_color_sampler;
    SDL_GPUBuffer *instance_buffer;
    SDL_GPUBuffer *instance_vertex_buffer;
    SDL_GPUBuffer *bone_buffer;
    SDL_GPUTransferBuffer *upload_transfer;
    uint32_t depth_width;
    uint32_t depth_height;
    SDL_GPUTextureFormat depth_format;
    SDL_GPUTextureFormat scene_color_format;
    uint32_t scene_color_width;
    uint32_t scene_color_height;
    uint32_t smaa_width;
    uint32_t smaa_height;
    uint32_t upscale_width;
    uint32_t upscale_height;
    uint32_t composite_width;
    uint32_t composite_height;
    uint32_t instance_capacity;
    uint32_t bone_capacity;
    uint32_t upload_capacity;
    uint64_t shadow_frame_serial;
    float retained_shadow_view_projection[3][16];
    float retained_omni_shadow_view_projection[
        BTBH_GPU_OMNI_SHADOW_FACE_COUNT
    ][16];
    float retained_omni_shadow_position_range[4];
    uint8_t retained_shadow_ready[3];
    uint8_t retained_shadow_active[3];
    uint8_t retained_spot_shadow_is_omni;
    uint8_t omni_shadow_unavailable;
    BTBHGPUSceneRadianceCascadesRuntime radiance_cascades;
    /* Temporal upscaling (FSR 3.1): motion vectors written by the opaque pass, the reactive mask
       written by the transparent pass (both at the render size), each transient instance's motion,
       and the previous frame's view-projection (without jitter) while it rendered temporally. */
    BTBHGPUFSR3Runtime fsr3;
    SDL_GPUTexture *velocity_texture;
    SDL_GPUTexture *reactive_texture;
    uint32_t temporal_target_width;
    uint32_t temporal_target_height;
    SDL_GPUBuffer *motion_buffer;
    uint32_t motion_capacity;
    float temporal_previous_view_projection[16];
    float temporal_previous_world_curvature[4];
    bool temporal_previous_valid;
    bool temporal_debug_view_read;
    bool temporal_jitter_disabled;
    /* BTBH_FSR3_MIP_BIAS: a fixed texture LOD bias under FSR 3 instead of AMD's formula ("off" is 0). */
    bool temporal_lod_bias_overridden;
    float temporal_lod_bias_override;
    /* The bone palettes the previous temporal frame drew, by animation pose and skin, so skinned limbs
       get their own motion vectors (matrices: 16 floats each). */
    BTBHGPUSceneTemporalPalette *temporal_palettes;
    uint32_t temporal_palette_count;
    uint32_t temporal_palette_capacity;
    float *temporal_palette_matrices;
    uint32_t temporal_palette_matrix_capacity;
    BTBHGPUFSR3DebugView temporal_debug_view;
    /* The previous frame's colour for the motion-error debug view. */
    SDL_GPUTexture *temporal_previous_color;
    uint32_t temporal_previous_color_width;
    uint32_t temporal_previous_color_height;
    /* BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK, per frame: the opaque pass's batches in drawing order, where
       each batch's geometries start among the prepared ones (their bone offsets), and the sort's keys (twice
       opaque_order_capacity). */
    uint32_t *opaque_order;
    uint32_t *opaque_geometry_base;
    uint64_t *opaque_order_keys;
    uint32_t opaque_order_capacity;
    /* BTBH_GPU_SCENE_RUNS=verify (since 0.13.0): what the pass encoding batches holds, made by the first present in
       the mode. */
    BTBHGPUSceneRunVerify *run_verify;
    /* The shadow maps this runtime has drawn, each map a frame updates once (btbh_gpu_window_scene_shadow_render_count,
       for the smokes; since 0.15.0). Never reset. */
    uint64_t shadow_render_count;
    /* A target view's rect (since 0.15.0): a 1x1 texture in the target's format, cleared to the call's clear colour
       and blitted over the target outside the rect (btbh_gpu_scene_fill_outside_rect). Made by the first render (or
       prewarm) with a rect into a target of that format. */
    SDL_GPUTexture *target_clear_texture;
    SDL_GPUTextureFormat target_clear_format;
    /* RFC 0014 (scene views, since 0.16.0), made by the first frame of views that needs them (or
       btbh_gpu_window_scene_prewarm_views): the clipped screen-space passes' pipelines; the second view's own sun map
       ([0], at the sun map's size) and spot map ([1]), with their retained matrices and state as retained_shadow_*
       keeps view 0's, and its own particle transmittance map; the second view's opaque order, and the scene's and each
       view's visibility combined for the sorts (2 x view_order_capacity bytes). */
    SDL_GPUGraphicsPipeline *view_pipelines[BTBH_GPU_SCENE_VIEW_PIPELINE_COUNT];
    SDL_GPUTexture *view_shadow_textures[2];
    uint32_t view_shadow_width;
    uint32_t view_shadow_height;
    float view_retained_shadow_view_projection[2][16];
    uint8_t view_retained_shadow_ready[2];
    uint8_t view_retained_shadow_active[2];
    SDL_GPUTexture *view_particle_transmittance_texture;
    uint32_t view_particle_transmittance_width;
    uint32_t view_particle_transmittance_height;
    uint32_t *view_opaque_order;
    uint8_t *view_visibility;
    uint32_t view_order_capacity;
    /* RFC 0018 (screen-space distortion, since 0.18.0), made by the first frame that draws a source (or a prewarm with
       BTBH_GPU_SCENE_POST_DISTORTION): the offset field (RGBA16F at half the render size, rounded up), the source
       pass's pipeline and the displaced composite's (BTBH_GPU_SCENE_DISTORTION_COMPOSITE_*). Per frame: each view's
       records (btbh_distortion_pack) and their count. debug_view: BTBH_DEBUG_DISTORTION=1, read once. */
    SDL_GPUTexture *distortion_field;
    uint32_t distortion_field_width;
    uint32_t distortion_field_height;
    SDL_GPUGraphicsPipeline *distortion_source_pipeline;
    SDL_GPUGraphicsPipeline *distortion_composite_pipelines[BTBH_GPU_SCENE_DISTORTION_COMPOSITE_COUNT];
    BTBHDistortionRecord distortion_records[BTBH_GPU_SCENE_MAX_VIEWS][BTBH_GPU_SCENE_MAX_DISTORTION_SOURCES];
    uint32_t distortion_record_counts[BTBH_GPU_SCENE_MAX_VIEWS];
    int distortion_debug_view;
    /* RFC 0019 (lit volumes, phase 1). */
    BTBHGPUSceneVolumeRuntime volumes;
};

/* A target view's rect (BTBHGPUSceneTargetView, since 0.15.0): the part of the target a scene rendered into it shades,
   in the target's pixels (output) and mapped to the render size (render: scaled, rounded outward, clamped). Each pass
   limits itself to it at its own target's size (btbh_gpu_scene_scissor_at). Inactive (or NULL): every pixel, as
   before; a rect that covers the whole target is inactive too. */
typedef struct BTBHGPUSceneScissor {
    bool active;
    uint32_t output_width;
    uint32_t output_height;
    uint32_t render_width;
    uint32_t render_height;
    SDL_Rect output;
    SDL_Rect render;
} BTBHGPUSceneScissor;

/* [start, start + length) of `from` pixels in `to` pixels: scaled, rounded outward and clamped (at least one pixel for
   a length of 1 or more and a start inside `from`). */
static void btbh_gpu_scene_scale_span(
    uint32_t start,
    uint32_t length,
    uint32_t from,
    uint32_t to,
    int *first,
    int *count
) {
    uint64_t low = ((uint64_t)start * to) / from;
    uint64_t high = (((uint64_t)start + length) * to + from - 1u) / from;
    if (high > to) {
        high = to;
    }
    if (low >= high) {
        low = high > 0u ? high - 1u : 0u;
    }
    *first = (int)low;
    *count = (int)(high - low);
}

/* The rect a pass into a target of width x height made from the render size limits itself to (SDL_SetGPUScissor): the
   render-size rect, or that rect scaled to the target's size (the SSAO's and HBAO's half size, bloom's levels), rounded
   outward. NULL when the scene shades every pixel. */
static const SDL_Rect *btbh_gpu_scene_scissor_at(
    const BTBHGPUSceneScissor *scissor,
    uint32_t width,
    uint32_t height,
    SDL_Rect *storage
) {
    if (scissor == NULL || !scissor->active || width == 0u || height == 0u) {
        return NULL;
    }
    if (width == scissor->render_width && height == scissor->render_height) {
        return &scissor->render;
    }
    btbh_gpu_scene_scale_span(
        (uint32_t)scissor->render.x,
        (uint32_t)scissor->render.w,
        scissor->render_width,
        width,
        &storage->x,
        &storage->w
    );
    btbh_gpu_scene_scale_span(
        (uint32_t)scissor->render.y,
        (uint32_t)scissor->render.h,
        scissor->render_height,
        height,
        &storage->y,
        &storage->h
    );
    return storage;
}

/* The rect a pass at the output size (the upscalers') limits itself to: the view's own, in the target's pixels. NULL
   when the scene shades every pixel. */
static const SDL_Rect *btbh_gpu_scene_output_scissor(const BTBHGPUSceneScissor *scissor) {
    return scissor != NULL && scissor->active ? &scissor->output : NULL;
}

static bool btbh_gpu_scene_shadow_resources_ready(
    const BTBHGPUSceneRuntime *runtime
) {
    if (runtime == NULL ||
        runtime->directional_shadow_textures[0] == NULL ||
        runtime->directional_shadow_textures[1] == NULL ||
        runtime->directional_shadow_textures[2] == NULL ||
        runtime->directional_shadow_sampler == NULL ||
        runtime->directional_shadow_compare_sampler == NULL) {
        return false;
    }
    for (uint32_t cull_index = 0u;
         cull_index < BTBH_GPU_SCENE_CULL_COUNT;
         ++cull_index) {
        if (
            runtime->shadow_pipelines[cull_index] == NULL ||
            runtime->fast_shadow_pipelines[cull_index] == NULL ||
            runtime->non_discard_shadow_pipelines[cull_index] == NULL ||
            runtime->animated_shadow_pipelines[cull_index] == NULL ||
            runtime
                ->animated_non_discard_shadow_pipelines[cull_index] ==
                    NULL
        ) {
            return false;
        }
    }
    return true;
}

uint8_t btbh_gpu_window_scene_shadow_resources_ready(
    const BTBHGPUWindow *window
) {
    return window != NULL &&
        btbh_gpu_scene_shadow_resources_ready(window->scene_runtime)
            ? 1u
            : 0u;
}

uint8_t btbh_gpu_window_scene_set_shadow_update_periods(
    BTBHGPUWindow *window,
    uint32_t directional_frames,
    uint32_t secondary_directional_frames,
    uint32_t spot_frames
) {
    if (window == NULL ||
        directional_frames < 1u || directional_frames > 60u ||
        secondary_directional_frames < 1u ||
            secondary_directional_frames > 60u ||
        spot_frames < 1u || spot_frames > 60u) {
        return 0u;
    }
    window->scene_shadow_update_period_frames[0] = directional_frames;
    window->scene_shadow_update_period_frames[1] =
        secondary_directional_frames;
    window->scene_shadow_update_period_frames[2] = spot_frames;
    return 1u;
}

uint8_t btbh_gpu_window_scene_set_directional_shadow_size(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height
) {
    if (window == NULL ||
        width < 256u || width > 8192u ||
        height < 256u || height > 8192u) {
        return 0u;
    }
    window->scene_directional_shadow_size[0] = width;
    window->scene_directional_shadow_size[1] = height;
    return 1u;
}

uint8_t btbh_gpu_window_scene_read_telemetry(
    const BTBHGPUWindow *window,
    BTBHGPUSceneTelemetryReport *report
) {
    if (window == NULL || report == NULL) {
        return 0u;
    }
    *report = window->scene_telemetry;
    return 1u;
}

uint8_t btbh_gpu_window_scene_read_run_verify(
    const BTBHGPUWindow *window,
    BTBHGPUSceneRunVerifyReport *report
) {
    if (window == NULL || report == NULL) {
        return 0u;
    }
    *report = window->scene_run_verify;
    return 1u;
}

void btbh_gpu_window_scene_record_frame_completion(
    BTBHGPUWindow *window,
    double completion_milliseconds
) {
    if (window == NULL || window->scene_runtime == NULL) {
        return;
    }
    btbh_gpu_radiance_cascades_runtime_record_completion(
        &window->scene_runtime->radiance_cascades,
        completion_milliseconds
    );
}

static int btbh_gpu_cost_log_state = -1;
/* [pass][0 the rest, 1 the static city] */
static uint64_t btbh_gpu_cost_triangles[BTBH_GPU_COST_PASS_COUNT][2];
static uint64_t btbh_gpu_cost_draws[BTBH_GPU_COST_PASS_COUNT][2];

bool btbh_gpu_cost_log_enabled(void) {
    if (btbh_gpu_cost_log_state < 0) {
        const char *value = SDL_getenv("BTBH_GPU_COST_LOG");
        btbh_gpu_cost_log_state =
            value != NULL && strcmp(value, "1") == 0 ? 1 : 0;
    }
    return btbh_gpu_cost_log_state == 1;
}

/* `BTBH_GPU_COST_SKIP_MODEL=<text>` (measurement, with the cost log): models whose file name contains the
   text are not drawn in any pass, which measures what a cheaper version of them could save at most. */
static int btbh_gpu_cost_skip_state = -1;
static char btbh_gpu_cost_skip_text[96];

bool btbh_gpu_cost_skips_model(const BTBHGPUModel *model) {
    if (btbh_gpu_cost_skip_state < 0) {
        const char *value = SDL_getenv("BTBH_GPU_COST_SKIP_MODEL");
        btbh_gpu_cost_skip_state = value != NULL && value[0] != '\0' ? 1 : 0;
        if (btbh_gpu_cost_skip_state == 1) {
            (void)snprintf(btbh_gpu_cost_skip_text, sizeof(btbh_gpu_cost_skip_text), "%s", value);
        }
    }
    return btbh_gpu_cost_skip_state == 1 &&
        model != NULL &&
        strstr(model->debug_name, btbh_gpu_cost_skip_text) != NULL;
}

/* Per model (or custom mesh) over `BTBH_GPU_COST_MODEL_FRAMES` frames: the triangles each pass drew of it. */
#define BTBH_GPU_COST_MODEL_CAPACITY 4096u
#define BTBH_GPU_COST_MODEL_FRAMES 600u
#define BTBH_GPU_COST_MODEL_TOP 30u
typedef struct BTBHGPUCostModelEntry {
    const void *key;
    char name[96];
    uint64_t triangles[BTBH_GPU_COST_PASS_COUNT];
    uint64_t main_instances;
    uint32_t triangles_per_instance;
    bool static_city;
} BTBHGPUCostModelEntry;
static BTBHGPUCostModelEntry btbh_gpu_cost_models[BTBH_GPU_COST_MODEL_CAPACITY];
static uint32_t btbh_gpu_cost_model_frames;

static BTBHGPUCostModelEntry *btbh_gpu_cost_model_entry(
    const BTBHGPUModel *model,
    const BTBHGPUCustomMesh *custom_mesh,
    bool static_city
) {
    const void *key = model != NULL ? (const void *)model : (const void *)custom_mesh;
    if (key == NULL) {
        return NULL;
    }
    uint32_t slot = (uint32_t)(((uintptr_t)key >> 4) * 2654435761u) % BTBH_GPU_COST_MODEL_CAPACITY;
    for (uint32_t probe = 0u; probe < BTBH_GPU_COST_MODEL_CAPACITY; ++probe) {
        BTBHGPUCostModelEntry *entry = &btbh_gpu_cost_models[slot];
        if (entry->key == key) {
            return entry;
        }
        if (entry->key == NULL) {
            entry->key = key;
            entry->static_city = static_city;
            uint64_t triangles = 0u;
            if (model != NULL) {
                for (uint32_t index = 0u; index < model->primitive_count; ++index) {
                    triangles += model->primitives[index].index_count > 0u
                        ? model->primitives[index].index_count / 3u
                        : model->primitives[index].vertex_count / 3u;
                }
                (void)snprintf(entry->name, sizeof(entry->name), "%s", model->debug_name);
            } else {
                triangles = custom_mesh->index_count > 0u
                    ? custom_mesh->index_count / 3u
                    : custom_mesh->vertex_count / 3u;
                (void)snprintf(entry->name, sizeof(entry->name), "custom-mesh-%uv", custom_mesh->vertex_count);
            }
            entry->triangles_per_instance = (uint32_t)triangles;
            return entry;
        }
        slot = (slot + 1u) % BTBH_GPU_COST_MODEL_CAPACITY;
    }
    return NULL;
}

void btbh_gpu_cost_record_draw(
    BTBHGPUCostPass pass,
    uint32_t element_count,
    uint32_t instance_count,
    bool static_city,
    const BTBHGPUModel *model,
    const BTBHGPUCustomMesh *custom_mesh
) {
    if (!btbh_gpu_cost_log_enabled() || btbh_gpu_cost_skips_model(model)) {
        return;
    }
    const uint64_t triangles = (uint64_t)(element_count / 3u) * (uint64_t)instance_count;
    btbh_gpu_cost_triangles[pass][static_city ? 1 : 0] += triangles;
    btbh_gpu_cost_draws[pass][static_city ? 1 : 0] += 1u;
    BTBHGPUCostModelEntry *entry = btbh_gpu_cost_model_entry(model, custom_mesh, static_city);
    if (entry != NULL) {
        entry->triangles[pass] += triangles;
        if (pass == BTBH_GPU_COST_PASS_MAIN) {
            entry->main_instances += instance_count;
        }
    }
}

static int btbh_gpu_cost_model_compare(const void *left, const void *right) {
    const BTBHGPUCostModelEntry *a = left;
    const BTBHGPUCostModelEntry *b = right;
    const uint64_t total_a = a->triangles[0] + a->triangles[1] + a->triangles[2];
    const uint64_t total_b = b->triangles[0] + b->triangles[1] + b->triangles[2];
    return total_a < total_b ? 1 : (total_a > total_b ? -1 : 0);
}

/* Prints the models that drew the most triangles, per frame, and starts a new window. Draws of one model
   with several primitives count each primitive's draw as instances, so main_instances is draws x instances. RFC 0016:
   the rank counts the main, shadow and cascade-source triangles as before (the depth prepass's would rank a flagged
   model twice for one picture), and a model the prepass drew adds prepass_ktris at its line's end (a line without
   keeps 0.19.1's fields). */
static void btbh_gpu_cost_emit_models(void) {
    static BTBHGPUCostModelEntry sorted[BTBH_GPU_COST_MODEL_CAPACITY];
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < BTBH_GPU_COST_MODEL_CAPACITY; ++index) {
        if (btbh_gpu_cost_models[index].key != NULL) {
            sorted[count++] = btbh_gpu_cost_models[index];
        }
    }
    qsort(sorted, count, sizeof(sorted[0]), btbh_gpu_cost_model_compare);
    const double frames = (double)BTBH_GPU_COST_MODEL_FRAMES;
    for (uint32_t index = 0u; index < count && index < BTBH_GPU_COST_MODEL_TOP; ++index) {
        const BTBHGPUCostModelEntry *entry = &sorted[index];
        char prepass[48] = "";
        if (entry->triangles[BTBH_GPU_COST_PASS_PREPASS] > 0u) {
            (void)snprintf(prepass, sizeof(prepass), " prepass_ktris=%.1f",
                (double)entry->triangles[BTBH_GPU_COST_PASS_PREPASS] / frames / 1000.0);
        }
        (void)fprintf(
            stdout,
            "BTBH_GPU_COST_MODEL rank=%u city=%d tris_per_instance=%u main_instance_draws=%.1f "
            "main_ktris=%.1f shadow_ktris=%.1f rc_ktris=%.1f name=%s%s\n",
            index + 1u,
            entry->static_city ? 1 : 0,
            entry->triangles_per_instance,
            (double)entry->main_instances / frames,
            (double)entry->triangles[BTBH_GPU_COST_PASS_MAIN] / frames / 1000.0,
            (double)entry->triangles[BTBH_GPU_COST_PASS_SHADOW] / frames / 1000.0,
            (double)entry->triangles[BTBH_GPU_COST_PASS_RC_SOURCE] / frames / 1000.0,
            entry->name,
            prepass
        );
    }
    SDL_zeroa(btbh_gpu_cost_models);
}

/* The per-pass split (see `BTBHGPUCostGroup`): the device is set while the current frame is split. */
static const char *const btbh_gpu_cost_group_names[BTBH_GPU_COST_GROUP_COUNT] = {
    "upload", "shadow", "main", "rc_src", "rc_field", "rc_screen", "ssao", "transparent", "post", "ui",
    "view1_main", "view1_transparent", "volume", "prepass", "ssr"
};
static SDL_GPUDevice *btbh_gpu_cost_split_device;
static uint64_t btbh_gpu_cost_frame_serial;
static double btbh_gpu_cost_group_milliseconds[BTBH_GPU_COST_GROUP_COUNT];
/* The radiance-cascade emitters (gameplay lights) the frame drew into the source field and the direct light. */
static uint32_t btbh_gpu_cost_rc_emitters;

/* The pass frames (see `BTBHGPUCostStep`, since 0.16.0): whether the current split frame is one, the step its passes
   go to now, each step's time less the floor, the floor, the pieces submitted and their time. */
static const char *const btbh_gpu_cost_step_names[BTBH_GPU_COST_STEP_COUNT] = {
    "ao", "ssr", "bloom", "composite", "lut", "cas", "output", "fxaa", "smaa",
    "fsr3_prepare_inputs", "fsr3_luma_pyramid", "fsr3_shading_change_pyramid", "fsr3_shading_change",
    "fsr3_prepare_reactivity", "fsr3_luma_instability", "fsr3_accumulate", "fsr3_rcas",
    "fsr1_easu", "fsr1_rcas", "lanczos", "distortion"
};
/* RFC 0018: whether the current pass frame drew the distortion's source pass (its step is printed only then, so a line
   without distortion keeps 0.17.0's fields). */
static bool btbh_gpu_cost_distortion_step;
static int btbh_gpu_cost_passes_state = -1;
static uint64_t btbh_gpu_cost_split_serial;
static bool btbh_gpu_cost_pass_frame;
static int btbh_gpu_cost_current_step = BTBH_GPU_COST_STEP_NONE;
static double btbh_gpu_cost_step_milliseconds[BTBH_GPU_COST_STEP_COUNT];
static double btbh_gpu_cost_floor_milliseconds;
static uint32_t btbh_gpu_cost_pieces;
static double btbh_gpu_cost_pieces_milliseconds;
/* (Since 0.19.1) the time the cost log has spent waiting so far: its frames' starts (the warming it waits out, the GPU
   idle, a pass frame's submission floor) and each piece it submits and waits for (btbh_gpu_cost_submit_piece: every
   split and every pass frame's step). 0 without the log. A CPU timer that holds any of them leaves out what this grew
   by inside it (btbh_gpu_cost_less_waits), so that the log's waits never count as encoding. */
static uint64_t btbh_gpu_cost_waited_nanoseconds;

/* The nanoseconds since `started_ticks`, less the cost log's waits since `waited_at_start` (the counter then). */
static uint64_t btbh_gpu_cost_less_waits(uint64_t started_ticks, uint64_t waited_at_start) {
    const uint64_t elapsed = SDL_GetTicksNS() - started_ticks;
    const uint64_t waited = btbh_gpu_cost_waited_nanoseconds - waited_at_start;
    return elapsed > waited ? elapsed - waited : 0u;
}

static bool btbh_gpu_cost_passes_enabled(void) {
    if (btbh_gpu_cost_passes_state < 0) {
        const char *value = SDL_getenv("BTBH_GPU_COST_PASSES");
        btbh_gpu_cost_passes_state = value != NULL && strcmp(value, "1") == 0 ? 1 : 0;
    }
    return btbh_gpu_cost_passes_state == 1;
}

/* Warm clocks (2026-10-17). Waiting for every frame leaves the GPU idle while the CPU prepares the next one
   (about 60 % of a fight's frame on the RTX 3070 Ti), and the driver lowers its clocks at that load: a boss run
   measured 1605 MHz, the same run without enemies 1065 MHz with the memory at half its speed, so a cheaper frame
   looked hardly cheaper. After each measured frame the log therefore keeps the GPU busy for about
   `BTBH_GPU_COST_WARM_MS` (default 12, 0 = off) with blits between two scratch textures, and the next frame waits
   for the GPU to go idle before it submits anything, so they never overlap the measured work. */
#define BTBH_GPU_COST_WARM_SIZE 2048u
#define BTBH_GPU_COST_WARM_CALIBRATION_BLITS 64u
static double btbh_gpu_cost_warm_target_milliseconds = -1.0;
static SDL_GPUDevice *btbh_gpu_cost_warm_device;
static SDL_GPUTexture *btbh_gpu_cost_warm_textures[2];
static SDL_GPUFence *btbh_gpu_cost_warm_fence;
static double btbh_gpu_cost_warm_blit_milliseconds;
static uint32_t btbh_gpu_cost_warm_frames;

static double btbh_gpu_cost_warm_milliseconds(void) {
    if (btbh_gpu_cost_warm_target_milliseconds < 0.0) {
        const char *value = SDL_getenv("BTBH_GPU_COST_WARM_MS");
        const double parsed = value != NULL && value[0] != '\0' ? SDL_strtod(value, NULL) : 12.0;
        btbh_gpu_cost_warm_target_milliseconds = parsed >= 0.0 && parsed <= 100.0 ? parsed : 12.0;
    }
    return btbh_gpu_cost_warm_target_milliseconds;
}

static SDL_GPUFence *btbh_gpu_cost_submit_warm_blits(SDL_GPUDevice *device, uint32_t count) {
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    if (command == NULL) {
        return NULL;
    }
    SDL_GPUBlitInfo blit;
    SDL_zero(blit);
    blit.source.w = BTBH_GPU_COST_WARM_SIZE;
    blit.source.h = BTBH_GPU_COST_WARM_SIZE;
    blit.destination.w = BTBH_GPU_COST_WARM_SIZE;
    blit.destination.h = BTBH_GPU_COST_WARM_SIZE;
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
    blit.filter = SDL_GPU_FILTER_LINEAR;
    for (uint32_t index = 0u; index < count; ++index) {
        blit.source.texture = btbh_gpu_cost_warm_textures[index & 1u];
        blit.destination.texture = btbh_gpu_cost_warm_textures[(index + 1u) & 1u];
        SDL_BlitGPUTexture(command, &blit);
    }
    return SDL_SubmitGPUCommandBufferAndAcquireFence(command);
}

void btbh_gpu_cost_wait_warm(void) {
    if (btbh_gpu_cost_warm_fence == NULL) {
        return;
    }
    (void)SDL_WaitForGPUFences(btbh_gpu_cost_warm_device, true, &btbh_gpu_cost_warm_fence, 1u);
    SDL_ReleaseGPUFence(btbh_gpu_cost_warm_device, btbh_gpu_cost_warm_fence);
    btbh_gpu_cost_warm_fence = NULL;
}

void btbh_gpu_cost_warm(SDL_GPUDevice *device) {
    if (device == NULL || btbh_gpu_cost_warm_milliseconds() <= 0.0) {
        return;
    }
    btbh_gpu_cost_wait_warm();
    if (btbh_gpu_cost_warm_textures[0] == NULL) {
        SDL_GPUTextureCreateInfo info;
        SDL_zero(info);
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        info.width = BTBH_GPU_COST_WARM_SIZE;
        info.height = BTBH_GPU_COST_WARM_SIZE;
        info.layer_count_or_depth = 1u;
        info.num_levels = 1u;
        btbh_gpu_cost_warm_device = device;
        btbh_gpu_cost_warm_textures[0] = SDL_CreateGPUTexture(device, &info);
        btbh_gpu_cost_warm_textures[1] = SDL_CreateGPUTexture(device, &info);
        if (btbh_gpu_cost_warm_textures[0] == NULL || btbh_gpu_cost_warm_textures[1] == NULL) {
            btbh_gpu_cost_release_warm();
            btbh_gpu_cost_warm_target_milliseconds = 0.0;
            return;
        }
    }
    /* The blits' cost, measured now and every 600 frames: at first the GPU may still run at idle clocks. */
    if (btbh_gpu_cost_warm_frames % BTBH_GPU_COST_MODEL_FRAMES == 0u) {
        const uint64_t started_ticks = SDL_GetTicksNS();
        btbh_gpu_cost_warm_fence =
            btbh_gpu_cost_submit_warm_blits(device, BTBH_GPU_COST_WARM_CALIBRATION_BLITS);
        if (btbh_gpu_cost_warm_fence == NULL) {
            btbh_gpu_cost_release_warm();
            btbh_gpu_cost_warm_target_milliseconds = 0.0;
            return;
        }
        btbh_gpu_cost_wait_warm();
        btbh_gpu_cost_warm_blit_milliseconds = SDL_max(
            (double)(SDL_GetTicksNS() - started_ticks) / 1000000.0 /
                (double)BTBH_GPU_COST_WARM_CALIBRATION_BLITS,
            0.001
        );
        (void)fprintf(
            stdout,
            "BTBH_GPU_COST_WARM blit_ms=%.4f target_ms=%.1f\n",
            btbh_gpu_cost_warm_blit_milliseconds,
            btbh_gpu_cost_warm_milliseconds()
        );
    }
    btbh_gpu_cost_warm_frames += 1u;
    const double blits = btbh_gpu_cost_warm_milliseconds() / btbh_gpu_cost_warm_blit_milliseconds;
    btbh_gpu_cost_warm_fence = btbh_gpu_cost_submit_warm_blits(
        device,
        (uint32_t)SDL_clamp(blits, 1.0, 20000.0)
    );
}

void btbh_gpu_cost_release_warm(void) {
    if (btbh_gpu_cost_warm_device == NULL) {
        return;
    }
    btbh_gpu_cost_wait_warm();
    for (uint32_t index = 0u; index < 2u; ++index) {
        if (btbh_gpu_cost_warm_textures[index] != NULL) {
            SDL_ReleaseGPUTexture(btbh_gpu_cost_warm_device, btbh_gpu_cost_warm_textures[index]);
            btbh_gpu_cost_warm_textures[index] = NULL;
        }
    }
    btbh_gpu_cost_warm_device = NULL;
}

/* A pass frame's submission floor: an empty command buffer's submit-to-fence time, the median of three, with the GPU
   idle as before each piece (0 when the GPU failed). */
static double btbh_gpu_cost_measure_floor(SDL_GPUDevice *device) {
    double samples[3] = {0.0, 0.0, 0.0};
    for (uint32_t index = 0u; index < 3u; ++index) {
        SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
        if (command == NULL) {
            return 0.0;
        }
        const uint64_t submit_started_ticks = SDL_GetTicksNS();
        SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
        if (fence == NULL) {
            return 0.0;
        }
        (void)SDL_WaitForGPUFences(device, true, &fence, 1u);
        samples[index] = (double)(SDL_GetTicksNS() - submit_started_ticks) / 1000000.0;
        SDL_ReleaseGPUFence(device, fence);
    }
    const double low = SDL_min(samples[0], samples[1]);
    const double high = SDL_max(samples[0], samples[1]);
    return SDL_max(low, SDL_min(high, samples[2]));
}

/* RFC 0022 (since 0.24.0): the window's scene frame drew the lean tier (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS): its
   frame line (or pass frame's) ends with tier=lean, so a phone's numbers say what they measured. Set by a present of
   the window's frame once it has committed its frame (a failed present never sets it); cleared by the line, and by
   btbh_gpu_cost_abandon_frame (each frame's start, and a frame dropped or submitted outside the canvas: the next line,
   a canvas-only frame's included, isn't the lean frame's; a render into a target's aside keeps it, as the split
   state; since 0.25.0 btbh_gpu_window_capture_pending_scene_texture keeps it, since the frame it captures stays the
   window's pending frame and the canvas prints its line: a frozen frame). A render into a target sets
   btbh_gpu_cost_lean_target for its own line (BTBH_GPU_COST_TARGET), in the same call. A frame without the tier keeps
   its lines as before. */
static bool btbh_gpu_cost_lean_frame;
static bool btbh_gpu_cost_lean_target;

void btbh_gpu_cost_abandon_frame(void) {
    btbh_gpu_cost_split_device = NULL;
    btbh_gpu_cost_pass_frame = false;
    btbh_gpu_cost_current_step = BTBH_GPU_COST_STEP_NONE;
    btbh_gpu_cost_lean_frame = false;
}

void btbh_gpu_cost_begin_frame(SDL_GPUDevice *device) {
    btbh_gpu_cost_abandon_frame();
    if (!btbh_gpu_cost_log_enabled()) {
        return;
    }
    const uint64_t wait_started_ticks = SDL_GetTicksNS();
    /* The warming blits and any upload submitted since end before the frame's first measured submit. */
    btbh_gpu_cost_wait_warm();
    (void)SDL_WaitForGPUIdle(device);
    SDL_zeroa(btbh_gpu_cost_group_milliseconds);
    btbh_gpu_cost_frame_serial += 1u;
    /* About every other frame, but in the golden-ratio sequence ({n / phi} >= 0.5), which has no period: work
       that alternates frame by frame (the shadow maps update every second frame, staggered; the cascades'
       temporal phase) then falls on split and whole frames alike. */
    if ((btbh_gpu_cost_frame_serial * UINT64_C(0x9E3779B97F4A7C15)) >> 63 != 0u) {
        btbh_gpu_cost_split_device = device;
        if (btbh_gpu_cost_passes_enabled()) {
            /* Of the split frames about every other one is a pass frame, in the sequence {k sqrt(2)} >= 0.5 over
               them (another irrational, so that it follows neither the frames' parity nor their sequence). */
            btbh_gpu_cost_split_serial += 1u;
            btbh_gpu_cost_pass_frame =
                (btbh_gpu_cost_split_serial * UINT64_C(0x6A09E667F3BCC908)) >> 63 != 0u;
        }
        if (btbh_gpu_cost_pass_frame) {
            SDL_zeroa(btbh_gpu_cost_step_milliseconds);
            btbh_gpu_cost_distortion_step = false;
            btbh_gpu_cost_pieces = 0u;
            btbh_gpu_cost_pieces_milliseconds = 0.0;
            btbh_gpu_cost_floor_milliseconds = btbh_gpu_cost_measure_floor(device);
        }
    }
    btbh_gpu_cost_waited_nanoseconds += SDL_GetTicksNS() - wait_started_ticks;
}

/* In a split frame: submits `*command`, waits for it (its submit-to-fence time into `*milliseconds`, 0 when the submit
   failed) and acquires the next command buffer. False, with `*command` NULL, when the GPU failed either. */
static bool btbh_gpu_cost_submit_piece(SDL_GPUCommandBuffer **command, double *milliseconds) {
    SDL_GPUDevice *device = btbh_gpu_cost_split_device;
    *milliseconds = 0.0;
    const uint64_t submit_started_ticks = SDL_GetTicksNS();
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(*command);
    *command = NULL;
    if (fence == NULL) {
        btbh_gpu_cost_waited_nanoseconds += SDL_GetTicksNS() - submit_started_ticks;
        return false;
    }
    (void)SDL_WaitForGPUFences(device, true, &fence, 1u);
    *milliseconds = (double)(SDL_GetTicksNS() - submit_started_ticks) / 1000000.0;
    SDL_ReleaseGPUFence(device, fence);
    btbh_gpu_cost_pieces += 1u;
    btbh_gpu_cost_pieces_milliseconds += *milliseconds;
    *command = SDL_AcquireGPUCommandBuffer(device);
    btbh_gpu_cost_waited_nanoseconds += SDL_GetTicksNS() - submit_started_ticks;
    return *command != NULL;
}

bool btbh_gpu_cost_split(SDL_GPUCommandBuffer **command, BTBHGPUCostGroup finished_group) {
    if (btbh_gpu_cost_split_device == NULL) {
        return true;
    }
    double milliseconds = 0.0;
    const bool split = btbh_gpu_cost_submit_piece(command, &milliseconds);
    btbh_gpu_cost_group_milliseconds[finished_group] += milliseconds;
    if (btbh_gpu_cost_current_step != BTBH_GPU_COST_STEP_NONE) {
        /* A pass frame: the group's last step ends here. */
        btbh_gpu_cost_step_milliseconds[btbh_gpu_cost_current_step] +=
            milliseconds - btbh_gpu_cost_floor_milliseconds;
        btbh_gpu_cost_current_step = BTBH_GPU_COST_STEP_NONE;
    }
    return split;
}

bool btbh_gpu_cost_step(SDL_GPUCommandBuffer **command, BTBHGPUCostStep step, bool *submitted) {
    if (submitted != NULL) {
        *submitted = false;
    }
    if (btbh_gpu_cost_split_device == NULL ||
        !btbh_gpu_cost_pass_frame ||
        (int)step == btbh_gpu_cost_current_step) {
        return true;
    }
    if (step == BTBH_GPU_COST_STEP_DISTORTION) {
        btbh_gpu_cost_distortion_step = true;
    }
    if (btbh_gpu_cost_current_step == BTBH_GPU_COST_STEP_NONE) {
        /* A group's first step: it began at the group's split, with nothing recorded since. */
        btbh_gpu_cost_current_step = (int)step;
        return true;
    }
    double milliseconds = 0.0;
    const bool split = btbh_gpu_cost_submit_piece(command, &milliseconds);
    btbh_gpu_cost_step_milliseconds[btbh_gpu_cost_current_step] += milliseconds - btbh_gpu_cost_floor_milliseconds;
    btbh_gpu_cost_current_step = (int)step;
    if (submitted != NULL) {
        *submitted = true;
    }
    return split;
}

/* RFC 0022: notes the lean tier for the window frame's line (btbh_gpu_cost_lean_frame, `window_frame`) or the render
   into a target's (btbh_gpu_cost_lean_target). */
static void btbh_gpu_cost_note_lean_tier(bool window_frame, bool lean) {
    if (window_frame) {
        btbh_gpu_cost_lean_frame = lean;
    } else {
        btbh_gpu_cost_lean_target = lean;
    }
}

/* RFC 0016: the depth prepass's triangles and draws for a frame's line and a pass frame's, only on frames that drew
   one (a frame without keeps its line as before); "" otherwise. */
static void btbh_gpu_cost_prepass_fields(char *out, size_t capacity) {
    out[0] = '\0';
    const uint64_t draws =
        btbh_gpu_cost_draws[BTBH_GPU_COST_PASS_PREPASS][0] + btbh_gpu_cost_draws[BTBH_GPU_COST_PASS_PREPASS][1];
    if (draws > 0u) {
        (void)snprintf(
            out,
            capacity,
            " prepass_tris=%llu prepass_draws=%llu",
            (unsigned long long)(btbh_gpu_cost_triangles[BTBH_GPU_COST_PASS_PREPASS][0] +
                btbh_gpu_cost_triangles[BTBH_GPU_COST_PASS_PREPASS][1]),
            (unsigned long long)draws
        );
    }
}

/* A pass frame's line (see `BTBHGPUCostStep`): gpu_ms and pieces count every piece, the canvas's last one too. RFC 0016:
   on a frame that drew a depth prepass, its piece's time less the floor (prepass_ms, as the steps'), its triangles
   and its draws at the line's end. */
static void btbh_gpu_cost_emit_passes(double canvas_milliseconds) {
    char steps[1024];
    int length = 0;
    steps[0] = '\0';
    for (uint32_t step = 0u; step < BTBH_GPU_COST_STEP_COUNT; ++step) {
        if (step == BTBH_GPU_COST_STEP_DISTORTION && !btbh_gpu_cost_distortion_step) {
            continue;
        }
        if (length >= 0 && (size_t)length < sizeof(steps)) {
            length += snprintf(
                steps + length,
                sizeof(steps) - (size_t)length,
                " %s_ms=%.4f",
                btbh_gpu_cost_step_names[step],
                btbh_gpu_cost_step_milliseconds[step]
            );
        }
    }
    char prepass[128] = "";
    btbh_gpu_cost_prepass_fields(prepass, sizeof(prepass));
    if (prepass[0] != '\0') {
        char fields[96];
        (void)snprintf(fields, sizeof(fields), " prepass_ms=%.4f%s",
            btbh_gpu_cost_group_milliseconds[BTBH_GPU_COST_GROUP_PREPASS] - btbh_gpu_cost_floor_milliseconds, prepass);
        (void)snprintf(prepass, sizeof(prepass), "%s", fields);
    }
    (void)fprintf(
        stdout,
        "BTBH_GPU_COST_PASSES gpu_ms=%.4f pieces=%u floor_ms=%.4f%s%s%s\n",
        btbh_gpu_cost_pieces_milliseconds + canvas_milliseconds,
        btbh_gpu_cost_pieces + 1u,
        btbh_gpu_cost_floor_milliseconds,
        steps,
        prepass,
        btbh_gpu_cost_lean_frame ? " tier=lean" : ""
    );
    (void)fflush(stdout);
}

void btbh_gpu_cost_emit_frame(double gpu_milliseconds) {
    btbh_gpu_cost_model_frames += 1u;
    if (btbh_gpu_cost_model_frames == BTBH_GPU_COST_MODEL_FRAMES) {
        btbh_gpu_cost_model_frames = 0u;
        btbh_gpu_cost_emit_models();
    }
    if (btbh_gpu_cost_split_device != NULL && btbh_gpu_cost_pass_frame) {
        /* A pass frame prints its own line instead of the frame's (its groups hold the extra pieces). */
        btbh_gpu_cost_emit_passes(gpu_milliseconds);
        btbh_gpu_cost_split_device = NULL;
        btbh_gpu_cost_pass_frame = false;
        btbh_gpu_cost_current_step = BTBH_GPU_COST_STEP_NONE;
        SDL_zeroa(btbh_gpu_cost_triangles);
        SDL_zeroa(btbh_gpu_cost_draws);
        btbh_gpu_cost_rc_emitters = 0u;
        btbh_gpu_cost_lean_frame = false;
        return;
    }
    /* A split frame's last piece is the canvas's; its gpu_ms is the sum of the pieces. */
    char groups[512] = "split=0";
    if (btbh_gpu_cost_split_device != NULL) {
        btbh_gpu_cost_group_milliseconds[BTBH_GPU_COST_GROUP_UI] += gpu_milliseconds;
        gpu_milliseconds = 0.0;
        int length = snprintf(groups, sizeof(groups), "split=1");
        for (uint32_t group = 0u; group < BTBH_GPU_COST_GROUP_COUNT; ++group) {
            gpu_milliseconds += btbh_gpu_cost_group_milliseconds[group];
            if (group >= BTBH_GPU_COST_GROUP_VIEW1_MAIN && btbh_gpu_cost_group_milliseconds[group] == 0.0) {
                /* (RFC 0014's second view's groups, RFC 0019's volumes, RFC 0016's prepass and, since 0.21.0, the
                   reflections: only on frames that drew them.) */
                continue;
            }
            if (length > 0 && (size_t)length < sizeof(groups)) {
                length += snprintf(
                    groups + length,
                    sizeof(groups) - (size_t)length,
                    " %s_ms=%.4f",
                    btbh_gpu_cost_group_names[group],
                    btbh_gpu_cost_group_milliseconds[group]
                );
            }
        }
        btbh_gpu_cost_split_device = NULL;
    }
    /* RFC 0016: the depth prepass's triangles and draws, at the line's end. */
    char prepass[96] = "";
    btbh_gpu_cost_prepass_fields(prepass, sizeof(prepass));
    (void)fprintf(
        stdout,
        "BTBH_GPU_COST gpu_ms=%.4f %s "
        "main_city_tris=%llu main_other_tris=%llu "
        "shadow_city_tris=%llu shadow_other_tris=%llu "
        "rc_city_tris=%llu rc_other_tris=%llu "
        "main_city_draws=%llu main_other_draws=%llu "
        "shadow_city_draws=%llu shadow_other_draws=%llu rc_emitters=%u%s%s\n",
        gpu_milliseconds,
        groups,
        (unsigned long long)btbh_gpu_cost_triangles[BTBH_GPU_COST_PASS_MAIN][1],
        (unsigned long long)btbh_gpu_cost_triangles[BTBH_GPU_COST_PASS_MAIN][0],
        (unsigned long long)btbh_gpu_cost_triangles[BTBH_GPU_COST_PASS_SHADOW][1],
        (unsigned long long)btbh_gpu_cost_triangles[BTBH_GPU_COST_PASS_SHADOW][0],
        (unsigned long long)btbh_gpu_cost_triangles[BTBH_GPU_COST_PASS_RC_SOURCE][1],
        (unsigned long long)btbh_gpu_cost_triangles[BTBH_GPU_COST_PASS_RC_SOURCE][0],
        (unsigned long long)btbh_gpu_cost_draws[BTBH_GPU_COST_PASS_MAIN][1],
        (unsigned long long)btbh_gpu_cost_draws[BTBH_GPU_COST_PASS_MAIN][0],
        (unsigned long long)btbh_gpu_cost_draws[BTBH_GPU_COST_PASS_SHADOW][1],
        (unsigned long long)btbh_gpu_cost_draws[BTBH_GPU_COST_PASS_SHADOW][0],
        btbh_gpu_cost_rc_emitters,
        prepass,
        btbh_gpu_cost_lean_frame ? " tier=lean" : ""
    );
    (void)fflush(stdout);
    SDL_zeroa(btbh_gpu_cost_triangles);
    SDL_zeroa(btbh_gpu_cost_draws);
    btbh_gpu_cost_rc_emitters = 0u;
    btbh_gpu_cost_lean_frame = false;
}

/* The triangles a pass has drawn since the last frame's line, the city's and the rest. */
static uint64_t btbh_gpu_cost_pass_triangles(BTBHGPUCostPass pass) {
    return btbh_gpu_cost_triangles[pass][0] + btbh_gpu_cost_triangles[pass][1];
}

/* With the cost log (since 0.16.0), a scene rendered into a target (btbh_gpu_window_scene_render_to_target and _view,
   which submit their own command buffer) is submitted with the GPU idle and waited for, and one `BTBH_GPU_COST_TARGET`
   line a call gives its GPU time (submit to fence, in one piece: never split), the view's id (`none` without a view),
   the target's and the render's sizes, and the triangles its main and shadow passes drew since `main_triangles` and
   `shadow_triangles` were read (they also count in the next frame's line, as before; that line's time doesn't hold
   the render's). It waits for the warming the last frame's line left, and warms nothing itself: the host frame's one
   warming (after its line) covers the host's own gap between frames, and what follows a render here is the next call's
   encoding, the same short gap as between a split frame's pieces (measured: a frame after a target render costs what
   one without does). False, with SDL's error set, when the submit failed. */
static bool btbh_gpu_cost_submit_target(
    SDL_GPUDevice *device,
    SDL_GPUCommandBuffer *command,
    const BTBHGPUSceneTargetView *view,
    const BTBHGPUTexture *target,
    uint32_t render_width,
    uint32_t render_height,
    uint64_t main_triangles,
    uint64_t shadow_triangles
) {
    btbh_gpu_cost_wait_warm();
    (void)SDL_WaitForGPUIdle(device);
    const uint64_t lazy_started_ticks = btbh_gpu_lazy_creation_clock();
    const uint64_t submit_started_ticks = SDL_GetTicksNS();
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    btbh_gpu_lazy_creation_call_timed(BTBH_GPU_LAZY_CALL_TARGET_SUBMIT, lazy_started_ticks);
    if (fence == NULL) {
        return false;
    }
    (void)SDL_WaitForGPUFences(device, true, &fence, 1u);
    const double gpu_milliseconds = (double)(SDL_GetTicksNS() - submit_started_ticks) / 1000000.0;
    SDL_ReleaseGPUFence(device, fence);
    char view_id[16] = "none";
    if (view != NULL) {
        (void)snprintf(view_id, sizeof(view_id), "%u", view->view_id);
    }
    (void)fprintf(
        stdout,
        "BTBH_GPU_COST_TARGET gpu_ms=%.4f view=%s target=%ux%u render=%ux%u main_tris=%llu shadow_tris=%llu%s\n",
        gpu_milliseconds,
        view_id,
        target->width,
        target->height,
        render_width,
        render_height,
        (unsigned long long)(btbh_gpu_cost_pass_triangles(BTBH_GPU_COST_PASS_MAIN) - main_triangles),
        (unsigned long long)(btbh_gpu_cost_pass_triangles(BTBH_GPU_COST_PASS_SHADOW) - shadow_triangles),
        btbh_gpu_cost_lean_target ? " tier=lean" : ""
    );
    (void)fflush(stdout);
    btbh_gpu_cost_lean_target = false;
    return true;
}

static uint32_t btbh_gpu_scene_shadow_update_period(
    const BTBHGPUWindow *window,
    uint32_t shadow_index
) {
    const uint32_t period =
        window->scene_shadow_update_period_frames[shadow_index];
    return period >= 1u && period <= 60u ? period : 1u;
}

void btbh_gpu_window_scene_submission_finished(
    BTBHGPUWindow *window,
    bool submitted
) {
    if (submitted || window == NULL || window->scene_runtime == NULL) {
        return;
    }
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    btbh_gpu_radiance_cascades_runtime_invalidate_history(
        &runtime->radiance_cascades
    );
    runtime->shadow_frame_serial = 0u;
    (void)memset(
        runtime->retained_shadow_ready,
        0,
        sizeof(runtime->retained_shadow_ready)
    );
    (void)memset(
        runtime->retained_shadow_active,
        0,
        sizeof(runtime->retained_shadow_active)
    );
    /* (RFC 0014: and a second view's own maps.) */
    (void)memset(runtime->view_retained_shadow_ready, 0, sizeof(runtime->view_retained_shadow_ready));
    (void)memset(runtime->view_retained_shadow_active, 0, sizeof(runtime->view_retained_shadow_active));
    /* (RFC 0021 phase 2: and the half-size reflections' history, which the dropped frame recorded as the next's to take:
       its target the GPU never wrote.) */
    runtime->ssr_half_history_views = 0u;
}

static void btbh_gpu_scene_cancel_submission(
    BTBHGPUWindow *window,
    SDL_GPUCommandBuffer *command
) {
    if (command != NULL) {
        (void)SDL_CancelGPUCommandBuffer(command);
    }
    btbh_gpu_cost_abandon_frame();
    btbh_gpu_window_scene_submission_finished(window, false);
}

static void btbh_gpu_scene_error(
    BTBHGPUSceneReport *report,
    BTBHGPUResult result,
    const char *message
) {
    report->result = result;
    (void)snprintf(
        report->message,
        sizeof(report->message),
        "%s",
        message != NULL ? message : ""
    );
}

/* `btbh_gpu_cost_split` for the scene: false, with the frame cancelled and the error set, when it failed. */
static bool btbh_gpu_scene_cost_split(
    BTBHGPUWindow *window,
    SDL_GPUCommandBuffer **command,
    BTBHGPUCostGroup finished_group,
    BTBHGPUSceneReport *report
) {
    if (btbh_gpu_cost_split(command, finished_group)) {
        return true;
    }
    btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
    btbh_gpu_scene_cancel_submission(window, *command);
    *command = NULL;
    return false;
}

/* `btbh_gpu_cost_step` for the scene, the same way. */
static bool btbh_gpu_scene_cost_step(
    BTBHGPUWindow *window,
    SDL_GPUCommandBuffer **command,
    BTBHGPUCostStep step,
    BTBHGPUSceneReport *report
) {
    if (btbh_gpu_cost_step(command, step, NULL)) {
        return true;
    }
    btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
    btbh_gpu_scene_cancel_submission(window, *command);
    *command = NULL;
    return false;
}

static bool btbh_gpu_scene_invert_matrix4(
    const float matrix[16],
    float inverse[16]
) {
    double augmented[4][8];
    for (uint32_t row = 0u; row < 4u; ++row) {
        for (uint32_t column = 0u; column < 4u; ++column) {
            const float value = matrix[column * 4u + row];
            if (!isfinite(value)) {
                return false;
            }
            augmented[row][column] = (double)value;
            augmented[row][column + 4u] =
                row == column ? 1.0 : 0.0;
        }
    }
    for (uint32_t pivot_column = 0u;
         pivot_column < 4u;
         ++pivot_column) {
        uint32_t pivot_row = pivot_column;
        double pivot_magnitude =
            fabs(augmented[pivot_row][pivot_column]);
        for (uint32_t candidate = pivot_column + 1u;
             candidate < 4u;
             ++candidate) {
            const double candidate_magnitude =
                fabs(augmented[candidate][pivot_column]);
            if (candidate_magnitude > pivot_magnitude) {
                pivot_row = candidate;
                pivot_magnitude = candidate_magnitude;
            }
        }
        if (!isfinite(pivot_magnitude) ||
            pivot_magnitude <= 1.0e-12) {
            return false;
        }
        if (pivot_row != pivot_column) {
            for (uint32_t column = 0u; column < 8u; ++column) {
                const double temporary =
                    augmented[pivot_column][column];
                augmented[pivot_column][column] =
                    augmented[pivot_row][column];
                augmented[pivot_row][column] = temporary;
            }
        }
        const double pivot =
            augmented[pivot_column][pivot_column];
        for (uint32_t column = 0u; column < 8u; ++column) {
            augmented[pivot_column][column] /= pivot;
        }
        for (uint32_t row = 0u; row < 4u; ++row) {
            if (row == pivot_column) {
                continue;
            }
            const double factor =
                augmented[row][pivot_column];
            for (uint32_t column = 0u; column < 8u; ++column) {
                augmented[row][column] -=
                    factor * augmented[pivot_column][column];
            }
        }
    }
    for (uint32_t row = 0u; row < 4u; ++row) {
        for (uint32_t column = 0u; column < 4u; ++column) {
            const double value = augmented[row][column + 4u];
            if (!isfinite(value) ||
                value < -(double)FLT_MAX ||
                value > (double)FLT_MAX) {
                return false;
            }
            inverse[column * 4u + row] = (float)value;
        }
    }
    return true;
}

static SDL_GPUShaderFormat btbh_gpu_scene_shader_format(
    BTBHGPUShaderFormat format
) {
    switch (format) {
        case BTBH_GPU_SHADER_FORMAT_SPIRV:
            return SDL_GPU_SHADERFORMAT_SPIRV;
        case BTBH_GPU_SHADER_FORMAT_METALLIB:
            return SDL_GPU_SHADERFORMAT_METALLIB;
        case BTBH_GPU_SHADER_FORMAT_INVALID:
        default:
            return SDL_GPU_SHADERFORMAT_INVALID;
    }
}

static SDL_GPUShader *btbh_gpu_scene_load_shader(
    SDL_GPUDevice *device,
    const char *path,
    const char *entrypoint,
    SDL_GPUShaderFormat format,
    SDL_GPUShaderStage stage,
    uint32_t storage_buffer_count,
    uint32_t sampler_count,
    uint32_t uniform_buffer_count,
    BTBHGPUSceneReport *report
) {
    const uint64_t load_started_ticks = btbh_gpu_lazy_creation_clock();
    size_t byte_count = 0u;
    void *bytes = SDL_LoadFile(path, &byte_count);
    if (bytes == NULL || byte_count == 0u) {
        SDL_free(bytes);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            path
        );
        return NULL;
    }
    SDL_GPUShaderCreateInfo info;
    SDL_zero(info);
    info.code = bytes;
    info.code_size = byte_count;
    info.entrypoint = entrypoint;
    info.format = format;
    info.stage = stage;
    info.num_storage_buffers = storage_buffer_count;
    info.num_samplers = sampler_count;
    info.num_uniform_buffers = uniform_buffer_count;
    SDL_GPUShader *shader = btbh_gpu_create_shader_from(device, &info, path, load_started_ticks, NULL);
    SDL_free(bytes);
    if (shader == NULL) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
    }
    return shader;
}

bool btbh_gpu_scene_uses_transparent_pass(
    BTBHGPUSceneBlendMode mode,
    bool transparency_enabled
) {
    return transparency_enabled ||
        mode != BTBH_GPU_SCENE_BLEND_ALPHA;
}

bool btbh_gpu_scene_uses_fast_unlit_pipeline(
    const BTBHGPUSceneGeometryBatch *batch
) {
    /* production_model_unlit.frag samples no world detail (RFC 0008) and no table (RFC 0009): a batch drawing one
       takes the full shader. */
    return batch != NULL &&
        batch->unlit_enabled != 0u &&
        batch->surface_variant == 0u &&
        !btbh_gpu_world_detail_active(batch) &&
        !btbh_gpu_world_detail_table_active(batch) &&
        btbh_gpu_scene_uses_transparent_pass(
            batch->blend_mode,
            batch->transparency_enabled != 0u
        );
}

bool btbh_gpu_scene_refraction_valid(
    const BTBHGPUSceneGeometryBatch *batch
) {
    return batch != NULL &&
        (batch->surface_variant != BTBH_GPU_SCENE_SURFACE_REFRACT ||
         (batch->transparency_enabled == 1u &&
          batch->blend_mode == BTBH_GPU_SCENE_BLEND_ALPHA &&
          batch->surface_parameters1[3] == 0.0f));
}

void btbh_gpu_scene_resolve_blend_state(
    BTBHGPUSceneBlendMode mode,
    bool transparency_enabled,
    SDL_GPUColorTargetBlendState *state
) {
    SDL_zero(*state);
    state->enable_blend = true;
    state->color_blend_op = SDL_GPU_BLENDOP_ADD;
    state->alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    switch (mode) {
        case BTBH_GPU_SCENE_BLEND_ADDITIVE:
            state->src_color_blendfactor =
                transparency_enabled
                    ? SDL_GPU_BLENDFACTOR_SRC_ALPHA
                    : SDL_GPU_BLENDFACTOR_ONE;
            state->dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            break;
        case BTBH_GPU_SCENE_BLEND_MULTIPLIED:
            state->src_color_blendfactor =
                SDL_GPU_BLENDFACTOR_DST_COLOR;
            state->dst_color_blendfactor =
                SDL_GPU_BLENDFACTOR_ZERO;
            break;
        case BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA:
            state->src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            state->dst_color_blendfactor =
                SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            break;
        case BTBH_GPU_SCENE_BLEND_ALPHA:
        default:
            state->src_color_blendfactor =
                SDL_GPU_BLENDFACTOR_SRC_ALPHA;
            state->dst_color_blendfactor =
                SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            break;
    }
    state->src_alpha_blendfactor =
        state->src_color_blendfactor;
    state->dst_alpha_blendfactor =
        state->dst_color_blendfactor;
}

static SDL_GPUCompareOp btbh_gpu_scene_depth_compare(
    BTBHGPUSceneDepthCompare compare
) {
    switch (compare) {
        case BTBH_GPU_SCENE_DEPTH_ALWAYS:
            return SDL_GPU_COMPAREOP_ALWAYS;
        case BTBH_GPU_SCENE_DEPTH_LESS_EQUAL:
            return SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        case BTBH_GPU_SCENE_DEPTH_GREATER:
            return SDL_GPU_COMPAREOP_GREATER;
        case BTBH_GPU_SCENE_DEPTH_NOT_EQUAL:
            return SDL_GPU_COMPAREOP_NOT_EQUAL;
        case BTBH_GPU_SCENE_DEPTH_EQUAL:
            return SDL_GPU_COMPAREOP_EQUAL;
        case BTBH_GPU_SCENE_DEPTH_GREATER_EQUAL:
            return SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
        case BTBH_GPU_SCENE_DEPTH_NEVER:
            return SDL_GPU_COMPAREOP_NEVER;
        case BTBH_GPU_SCENE_DEPTH_LESS:
        default:
            return SDL_GPU_COMPAREOP_LESS;
    }
}

static SDL_GPUCullMode btbh_gpu_scene_cull_mode(
    BTBHGPUSceneCullMode mode
) {
    switch (mode) {
        case BTBH_GPU_SCENE_CULL_FRONT:
            return SDL_GPU_CULLMODE_FRONT;
        case BTBH_GPU_SCENE_CULL_BACK:
            return SDL_GPU_CULLMODE_BACK;
        case BTBH_GPU_SCENE_CULL_NONE:
        default:
            return SDL_GPU_CULLMODE_NONE;
    }
}

static SDL_GPUStencilOp btbh_gpu_scene_stencil_operation(
    BTBHGPUSceneStencilOperation operation
) {
    switch (operation) {
        case BTBH_GPU_SCENE_STENCIL_ZERO:
            return SDL_GPU_STENCILOP_ZERO;
        case BTBH_GPU_SCENE_STENCIL_REPLACE:
            return SDL_GPU_STENCILOP_REPLACE;
        case BTBH_GPU_SCENE_STENCIL_INCREMENT_CLAMP:
            return SDL_GPU_STENCILOP_INCREMENT_AND_CLAMP;
        case BTBH_GPU_SCENE_STENCIL_DECREMENT_CLAMP:
            return SDL_GPU_STENCILOP_DECREMENT_AND_CLAMP;
        case BTBH_GPU_SCENE_STENCIL_KEEP:
        default:
            return SDL_GPU_STENCILOP_KEEP;
    }
}

static bool btbh_gpu_scene_stencil_variant(
    const BTBHGPUSceneGeometryBatch *batch,
    BTBHGPUSceneStencilVariant *variant
) {
    if (batch == NULL || variant == NULL) {
        return false;
    }
    const bool default_operations =
        batch->stencil_fail == BTBH_GPU_SCENE_STENCIL_KEEP &&
        batch->stencil_depth_fail == BTBH_GPU_SCENE_STENCIL_KEEP;
    if (
        batch->stencil_reference == 0u &&
        batch->stencil_compare == BTBH_GPU_SCENE_DEPTH_ALWAYS &&
        default_operations &&
        batch->stencil_pass == BTBH_GPU_SCENE_STENCIL_REPLACE
    ) {
        *variant = BTBH_GPU_SCENE_STENCIL_DISABLED;
        return true;
    }
    if (
        batch->stencil_compare == BTBH_GPU_SCENE_DEPTH_ALWAYS &&
        default_operations &&
        batch->stencil_pass == BTBH_GPU_SCENE_STENCIL_REPLACE
    ) {
        *variant = BTBH_GPU_SCENE_STENCIL_WRITE_REFERENCE;
        return true;
    }
    if (
        batch->stencil_compare == BTBH_GPU_SCENE_DEPTH_NOT_EQUAL &&
        default_operations &&
        batch->stencil_pass == BTBH_GPU_SCENE_STENCIL_KEEP
    ) {
        *variant = BTBH_GPU_SCENE_STENCIL_NOT_EQUAL_KEEP;
        return true;
    }
    return false;
}

static bool btbh_gpu_scene_create_model_pipeline(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *fragment_shader_path,
    BTBHGPUShaderFormat project_format,
    bool animated,
    bool lifted,
    uint32_t fragment_sampler_count,
    uint32_t fragment_uniform_buffer_count,
    bool auxiliary_geometry_outputs,
    bool temporal,
    const BTBHGPUSceneGeometryBatch *batch,
    BTBHGPUSceneStencilVariant stencil_variant,
    /* RFC 0016: a prepassed batch's opaque pipeline, which tests against the prepass's depth and writes none. */
    bool depth_writes_off,
    SDL_GPUGraphicsPipeline **pipeline,
    BTBHGPUSceneReport *report
) {
    SDL_GPUDevice *device = window->device->gpu;
    const SDL_GPUShaderFormat format =
        btbh_gpu_scene_shader_format(project_format);
    const char *entrypoint =
        project_format == BTBH_GPU_SHADER_FORMAT_METALLIB
            ? "main0"
            : "main";
    SDL_GPUShader *vertex_shader = btbh_gpu_scene_load_shader(
        device,
        vertex_shader_path,
        entrypoint,
        format,
        SDL_GPU_SHADERSTAGE_VERTEX,
        /* Instances, the bone palette when animated, and the instances' motion; RFC 0012: a lifted static shader's
           heightfield (one sampler) and its block (a second uniform buffer). */
        animated ? 3u : 2u,
        lifted ? 1u : 0u,
        lifted ? 2u : 1u,
        report
    );
    if (vertex_shader == NULL) {
        return false;
    }
    SDL_GPUShader *fragment_shader = btbh_gpu_scene_load_shader(
        device,
        fragment_shader_path,
        entrypoint,
        format,
        SDL_GPU_SHADERSTAGE_FRAGMENT,
        0u,
        fragment_sampler_count,
        /* the material, an SDF terrain's dig mask (RFC 0007) with the world detail (RFC 0008), and the world-detail
           table (RFC 0009; not in the fast unlit shader) */
        fragment_uniform_buffer_count,
        report
    );
    if (fragment_shader == NULL) {
        SDL_ReleaseGPUShader(device, vertex_shader);
        return false;
    }

    SDL_GPUColorTargetDescription color_targets[6];
    SDL_GPUVertexBufferDescription vertex_buffer;
    SDL_GPUVertexAttribute attributes[7];
    SDL_GPUGraphicsPipelineCreateInfo info;
    SDL_zeroa(color_targets);
    SDL_zero(vertex_buffer);
    SDL_zeroa(attributes);
    SDL_zero(info);

    color_targets[0].format =
        window->scene_runtime->scene_color_format;
    color_targets[0].blend_state.color_write_mask = 0x0fu;
    color_targets[1].format =
        window->scene_runtime->scene_color_format;
    color_targets[1].blend_state.color_write_mask = 0x0fu;
    color_targets[2].format =
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    color_targets[2].blend_state.color_write_mask = 0x0fu;
    color_targets[3].format =
        window->scene_runtime->scene_color_format;
    color_targets[3].blend_state.color_write_mask = 0x0fu;
    color_targets[4].format =
        window->scene_runtime->scene_color_format;
    color_targets[4].blend_state.color_write_mask = 0x0fu;
    color_targets[5].format = SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
    color_targets[5].blend_state.color_write_mask = 0x03u;
    vertex_buffer.slot = 0u;
    vertex_buffer.pitch = BTBH_GPU_MODEL_VERTEX_STRIDE;
    vertex_buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vertex_buffer.instance_step_rate = 0u;
    attributes[0].location = 0u;
    attributes[0].buffer_slot = 0u;
    attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attributes[0].offset = 0u;
    attributes[1].location = 1u;
    attributes[1].buffer_slot = 0u;
    attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
    attributes[1].offset = BTBH_GPU_MODEL_COLOR_OFFSET;
    attributes[2].location = 2u;
    attributes[2].buffer_slot = 0u;
    attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    attributes[2].offset = 24u;
    attributes[3].location = 3u;
    attributes[3].buffer_slot = 0u;
    attributes[3].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attributes[3].offset = BTBH_GPU_MODEL_NORMAL_OFFSET;
    attributes[4].location = 4u;
    attributes[4].buffer_slot = 0u;
    attributes[4].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
    attributes[4].offset = animated
        ? BTBH_GPU_MODEL_JOINTS_OFFSET
        : BTBH_GPU_MODEL_TANGENT_OFFSET;
    if (!animated) {
        /* RFC 0009: the joint slot's first float, the world-detail table index, which only
           production_model_detail_table.vert (a table batch's) declares. Every static pipeline describes it:
           production_model.vert, and a static vertex shader from before 0.8.0, leave it unread, which costs
           nothing (measured). */
        attributes[5].location = 5u;
        attributes[5].buffer_slot = 0u;
        attributes[5].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT;
        attributes[5].offset = BTBH_GPU_MODEL_JOINTS_OFFSET;
    }
    if (animated) {
        attributes[5].location = 5u;
        attributes[5].buffer_slot = 0u;
        attributes[5].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
        attributes[5].offset = BTBH_GPU_MODEL_WEIGHTS_OFFSET;
        attributes[6].location = 6u;
        attributes[6].buffer_slot = 0u;
        attributes[6].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
        attributes[6].offset = BTBH_GPU_MODEL_TANGENT_OFFSET;
    }

    info.vertex_shader = vertex_shader;
    info.fragment_shader = fragment_shader;
    info.vertex_input_state.vertex_buffer_descriptions = &vertex_buffer;
    info.vertex_input_state.num_vertex_buffers = 1u;
    info.vertex_input_state.vertex_attributes = attributes;
    info.vertex_input_state.num_vertex_attributes = animated ? 7u : 6u;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode =
        btbh_gpu_scene_cull_mode(batch->cull_mode);
    info.rasterizer_state.front_face =
        SDL_GPU_FRONTFACE_CLOCKWISE;
    info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
    info.depth_stencil_state.enable_depth_test = true;
    info.depth_stencil_state.enable_depth_write =
        !btbh_gpu_scene_uses_transparent_pass(
            batch->blend_mode,
            batch->transparency_enabled != 0u
        ) && !depth_writes_off;
    info.depth_stencil_state.compare_op =
        btbh_gpu_scene_depth_compare(batch->depth_compare);
    if (stencil_variant != BTBH_GPU_SCENE_STENCIL_DISABLED) {
        SDL_GPUStencilOpState stencil;
        SDL_zero(stencil);
        stencil.compare_op =
            btbh_gpu_scene_depth_compare(batch->stencil_compare);
        stencil.fail_op =
            btbh_gpu_scene_stencil_operation(batch->stencil_fail);
        stencil.depth_fail_op =
            btbh_gpu_scene_stencil_operation(
                batch->stencil_depth_fail
            );
        stencil.pass_op =
            btbh_gpu_scene_stencil_operation(batch->stencil_pass);
        info.depth_stencil_state.front_stencil_state = stencil;
        info.depth_stencil_state.back_stencil_state = stencil;
        info.depth_stencil_state.compare_mask = batch->stencil_mask;
        info.depth_stencil_state.write_mask = batch->stencil_mask;
        info.depth_stencil_state.enable_stencil_test = true;
    }
    const bool transparent =
        btbh_gpu_scene_uses_transparent_pass(
            batch->blend_mode,
            batch->transparency_enabled != 0u
        );
    info.target_info.color_target_descriptions = color_targets;
    /* While the temporal upscaler runs the opaque pass adds the motion vectors (6 targets) and the
       transparent pass the reactive mask (2). */
    info.target_info.num_color_targets = temporal
        ? (transparent ? 2u : 6u)
        : (auxiliary_geometry_outputs ? 5u : 1u);
    info.target_info.depth_stencil_format =
        window->scene_runtime->depth_format;
    info.target_info.has_depth_stencil_target = true;

    if (
        batch->transparency_enabled != 0u ||
        batch->blend_mode != BTBH_GPU_SCENE_BLEND_ALPHA
    ) {
        btbh_gpu_scene_resolve_blend_state(
            batch->blend_mode,
            batch->transparency_enabled != 0u,
            &color_targets[0].blend_state
        );
    } else {
        SDL_zero(color_targets[0].blend_state);
    }
    color_targets[0].blend_state.color_write_mask = 0x0fu;
    color_targets[1].blend_state.color_write_mask =
        transparent ? 0u : 0x0fu;
    color_targets[2].blend_state.color_write_mask =
        transparent ? 0u : 0x0fu;
    color_targets[3].blend_state.color_write_mask =
        transparent ? 0u : 0x0fu;
    color_targets[4].blend_state.color_write_mask =
        transparent ? 0u : 0x0fu;
    color_targets[5].blend_state.color_write_mask =
        transparent ? 0u : 0x03u;
    if (temporal && transparent) {
        /* The reactive mask keeps the strongest effect drawn over each pixel. */
        SDL_zero(color_targets[1]);
        color_targets[1].format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
        color_targets[1].blend_state.enable_blend = true;
        color_targets[1].blend_state.color_blend_op = SDL_GPU_BLENDOP_MAX;
        color_targets[1].blend_state.alpha_blend_op = SDL_GPU_BLENDOP_MAX;
        color_targets[1].blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        color_targets[1].blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        color_targets[1].blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        color_targets[1].blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        color_targets[1].blend_state.color_write_mask = 0x01u;
    }
    *pipeline = btbh_gpu_create_graphics_pipeline(device, &info);
    SDL_ReleaseGPUShader(device, fragment_shader);
    SDL_ReleaseGPUShader(device, vertex_shader);
    if (*pipeline == NULL) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    return true;
}

static bool btbh_gpu_scene_sibling_path(
    const char *reference,
    const char *filename,
    char output[BTBH_GPU_SCENE_PATH_CAPACITY]
);

static bool btbh_gpu_scene_ensure_post_pipeline(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *fragment_shader_path,
    BTBHGPUShaderFormat project_format,
    SDL_GPUTextureFormat swapchain_format,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (runtime->post_pipeline != NULL) {
        return true;
    }
    /* RFC 0017: the HDR class's output pass is production_post_hdr.frag, the host's output shader's sibling. */
    char hdr_fragment_path[BTBH_GPU_SCENE_PATH_CAPACITY];
    if (runtime->tail_hdr) {
        if (!btbh_gpu_scene_sibling_path(
                fragment_shader_path,
                project_format == BTBH_GPU_SHADER_FORMAT_METALLIB
                    ? "production_post_hdr.frag.metallib"
                    : "production_post_hdr.frag.spv",
                hdr_fragment_path
            )) {
            btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, "The HDR output shader's path is too long");
            return false;
        }
        fragment_shader_path = hdr_fragment_path;
    }
    SDL_GPUDevice *device = window->device->gpu;
    const SDL_GPUShaderFormat format =
        btbh_gpu_scene_shader_format(project_format);
    const char *entrypoint =
        project_format == BTBH_GPU_SHADER_FORMAT_METALLIB
            ? "main0"
            : "main";
    SDL_GPUShader *vertex_shader = btbh_gpu_scene_load_shader(
        device,
        vertex_shader_path,
        entrypoint,
        format,
        SDL_GPU_SHADERSTAGE_VERTEX,
        0u,
        0u,
        0u,
        report
    );
    if (vertex_shader == NULL) {
        return false;
    }
    SDL_GPUShader *fragment_shader = btbh_gpu_scene_load_shader(
        device,
        fragment_shader_path,
        entrypoint,
        format,
        SDL_GPU_SHADERSTAGE_FRAGMENT,
        0u,
        1u,
        1u,
        report
    );
    if (fragment_shader == NULL) {
        SDL_ReleaseGPUShader(device, vertex_shader);
        return false;
    }
    SDL_GPUColorTargetDescription color_target;
    SDL_GPUGraphicsPipelineCreateInfo info;
    SDL_zero(color_target);
    SDL_zero(info);
    color_target.format = swapchain_format;
    color_target.blend_state.color_write_mask = 0x0fu;
    info.vertex_shader = vertex_shader;
    info.fragment_shader = fragment_shader;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.front_face =
        SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
    info.target_info.color_target_descriptions = &color_target;
    info.target_info.num_color_targets = 1u;
    runtime->post_pipeline =
        btbh_gpu_create_graphics_pipeline(device, &info);
    SDL_ReleaseGPUShader(device, fragment_shader);
    SDL_ReleaseGPUShader(device, vertex_shader);
    if (runtime->post_pipeline == NULL) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    return true;
}

static bool btbh_gpu_scene_sibling_path(
    const char *reference,
    const char *filename,
    char output[BTBH_GPU_SCENE_PATH_CAPACITY]
) {
    if (reference == NULL || filename == NULL || output == NULL) {
        return false;
    }
    const char *slash = strrchr(reference, '/');
    const char *backslash = strrchr(reference, '\\');
    const char *separator = slash;
    if (backslash != NULL &&
        (separator == NULL || backslash > separator)) {
        separator = backslash;
    }
    const size_t directory_length = separator == NULL
        ? 0u
        : (size_t)(separator - reference + 1);
    const size_t filename_length = strlen(filename);
    if (directory_length + filename_length + 1u >
        BTBH_GPU_SCENE_PATH_CAPACITY) {
        return false;
    }
    if (directory_length > 0u) {
        (void)memcpy(output, reference, directory_length);
    }
    (void)memcpy(
        output + directory_length,
        filename,
        filename_length + 1u
    );
    return true;
}

/* blend: how the pass's output is blended into its target (NULL: it replaces it). vertex_uniform_count: the vertex
   shader's uniform blocks (0 for production_post.vert; 1 for RFC 0014's production_post_view.vert).
   second_target_format: a second colour target's (RFC 0021 phase 2, since 0.22.0: the half-size reflections' trace
   writes the blocks' classes beside them), never blended; SDL_GPU_TEXTUREFORMAT_INVALID for one target. */
static bool btbh_gpu_scene_create_fullscreen_pipeline_staged(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *fragment_shader_path,
    BTBHGPUShaderFormat project_format,
    SDL_GPUTextureFormat target_format,
    SDL_GPUTextureFormat second_target_format,
    uint32_t fragment_sampler_count,
    const SDL_GPUColorTargetBlendState *blend,
    uint32_t vertex_uniform_count,
    SDL_GPUGraphicsPipeline **pipeline,
    BTBHGPUSceneReport *report
) {
    SDL_GPUDevice *device = window->device->gpu;
    const SDL_GPUShaderFormat format =
        btbh_gpu_scene_shader_format(project_format);
    const char *entrypoint =
        project_format == BTBH_GPU_SHADER_FORMAT_METALLIB
            ? "main0"
            : "main";
    SDL_GPUShader *vertex_shader = btbh_gpu_scene_load_shader(
        device,
        vertex_shader_path,
        entrypoint,
        format,
        SDL_GPU_SHADERSTAGE_VERTEX,
        0u,
        0u,
        vertex_uniform_count,
        report
    );
    if (vertex_shader == NULL) {
        return false;
    }
    SDL_GPUShader *fragment_shader = btbh_gpu_scene_load_shader(
        device,
        fragment_shader_path,
        entrypoint,
        format,
        SDL_GPU_SHADERSTAGE_FRAGMENT,
        0u,
        fragment_sampler_count,
        1u,
        report
    );
    if (fragment_shader == NULL) {
        SDL_ReleaseGPUShader(device, vertex_shader);
        return false;
    }
    SDL_GPUColorTargetDescription color_targets[2];
    SDL_GPUGraphicsPipelineCreateInfo info;
    SDL_zeroa(color_targets);
    SDL_zero(info);
    color_targets[0].format = target_format;
    if (blend != NULL) {
        color_targets[0].blend_state = *blend;
    } else {
        color_targets[0].blend_state.color_write_mask = 0x0fu;
    }
    color_targets[1].format = second_target_format;
    color_targets[1].blend_state.color_write_mask = 0x0fu;
    info.vertex_shader = vertex_shader;
    info.fragment_shader = fragment_shader;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.front_face =
        SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
    info.target_info.color_target_descriptions = color_targets;
    info.target_info.num_color_targets = second_target_format != SDL_GPU_TEXTUREFORMAT_INVALID ? 2u : 1u;
    *pipeline = btbh_gpu_create_graphics_pipeline(device, &info);
    SDL_ReleaseGPUShader(device, fragment_shader);
    SDL_ReleaseGPUShader(device, vertex_shader);
    if (*pipeline == NULL) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    return true;
}

static bool btbh_gpu_scene_create_fullscreen_pipeline_blended(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *fragment_shader_path,
    BTBHGPUShaderFormat project_format,
    SDL_GPUTextureFormat target_format,
    uint32_t fragment_sampler_count,
    const SDL_GPUColorTargetBlendState *blend,
    SDL_GPUGraphicsPipeline **pipeline,
    BTBHGPUSceneReport *report
) {
    return btbh_gpu_scene_create_fullscreen_pipeline_staged(
        window,
        vertex_shader_path,
        fragment_shader_path,
        project_format,
        target_format,
        SDL_GPU_TEXTUREFORMAT_INVALID,
        fragment_sampler_count,
        blend,
        0u,
        pipeline,
        report
    );
}

static bool btbh_gpu_scene_create_fullscreen_pipeline(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *fragment_shader_path,
    BTBHGPUShaderFormat project_format,
    SDL_GPUTextureFormat target_format,
    uint32_t fragment_sampler_count,
    SDL_GPUGraphicsPipeline **pipeline,
    BTBHGPUSceneReport *report
) {
    return btbh_gpu_scene_create_fullscreen_pipeline_blended(
        window,
        vertex_shader_path,
        fragment_shader_path,
        project_format,
        target_format,
        fragment_sampler_count,
        NULL,
        pipeline,
        report
    );
}

static bool btbh_gpu_scene_ensure_post_stage_pipelines(
    BTBHGPUWindow *window,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    SDL_GPUTextureFormat swapchain_format,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (runtime->post_lut_pipeline != NULL &&
        runtime->post_cas_pipeline != NULL &&
        runtime->post_tilt_shift_pipeline != NULL) {
        return true;
    }
    const char *extension =
        shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB
            ? "metallib"
            : "spv";
    char filename[128];
    char path[BTBH_GPU_SCENE_PATH_CAPACITY];

    if (runtime->post_lut_pipeline == NULL) {
        (void)snprintf(
            filename,
            sizeof(filename),
            runtime->tail_hdr ? "production_lut_hdr.frag.%s" : "production_lut.frag.%s",
            extension
        );
        if (!btbh_gpu_scene_sibling_path(
                post_fragment_shader_path,
                filename,
                path
            ) ||
            !btbh_gpu_scene_create_fullscreen_pipeline(
                window,
                post_vertex_shader_path,
                path,
                shader_format,
                SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
                2u,
                &runtime->post_lut_pipeline,
                report
            )) {
            return false;
        }
    }
    if (runtime->post_cas_pipeline == NULL) {
        (void)snprintf(
            filename,
            sizeof(filename),
            runtime->tail_hdr ? "production_cas_hdr.frag.%s" : "production_cas.frag.%s",
            extension
        );
        if (!btbh_gpu_scene_sibling_path(
                post_fragment_shader_path,
                filename,
                path
            ) ||
            !btbh_gpu_scene_create_fullscreen_pipeline(
                window,
                post_vertex_shader_path,
                path,
                shader_format,
                SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
                1u,
                &runtime->post_cas_pipeline,
                report
            )) {
            return false;
        }
    }
    if (runtime->post_tilt_shift_pipeline == NULL) {
        (void)snprintf(
            filename,
            sizeof(filename),
            runtime->tail_hdr ? "production_tilt_shift_hdr.frag.%s" : "production_tilt_shift.frag.%s",
            extension
        );
        if (!btbh_gpu_scene_sibling_path(
                post_fragment_shader_path,
                filename,
                path
            ) ||
            !btbh_gpu_scene_create_fullscreen_pipeline(
                window,
                post_vertex_shader_path,
                path,
                shader_format,
                swapchain_format,
                1u,
                &runtime->post_tilt_shift_pipeline,
                report
            )) {
            return false;
        }
    }
    return true;
}

/* Bloom and the HDR composite are created on first use, so frames that leave
 * fog, bloom and vignette off never load their shaders. */
static bool btbh_gpu_scene_ensure_hdr_composite_pipelines(
    BTBHGPUWindow *window,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (runtime->bloom_downsample_pipeline != NULL &&
        runtime->bloom_upsample_pipeline != NULL &&
        runtime->hdr_composite_pipeline != NULL) {
        return true;
    }
    const char *extension =
        shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB
            ? "metallib"
            : "spv";
    const struct {
        const char *name;
        uint32_t sampler_count;
        SDL_GPUGraphicsPipeline **pipeline;
    } stages[] = {
        {"production_bloom_downsample.frag", 1u, &runtime->bloom_downsample_pipeline},
        {"production_bloom_upsample.frag", 2u, &runtime->bloom_upsample_pipeline},
        {"production_hdr_composite.frag", 3u, &runtime->hdr_composite_pipeline},
    };
    char filename[128];
    char path[BTBH_GPU_SCENE_PATH_CAPACITY];
    for (size_t index = 0u; index < sizeof(stages) / sizeof(stages[0]); ++index) {
        if (*stages[index].pipeline != NULL) {
            continue;
        }
        (void)snprintf(
            filename,
            sizeof(filename),
            "%s.%s",
            stages[index].name,
            extension
        );
        if (!btbh_gpu_scene_sibling_path(
                post_fragment_shader_path,
                filename,
                path
            ) ||
            !btbh_gpu_scene_create_fullscreen_pipeline(
                window,
                post_vertex_shader_path,
                path,
                shader_format,
                SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
                stages[index].sampler_count,
                stages[index].pipeline,
                report
            )) {
            return false;
        }
    }
    return true;
}

static bool btbh_gpu_scene_ensure_upscale_pipeline(
    BTBHGPUWindow *window,
    const char *shader_name,
    SDL_GPUGraphicsPipeline **pipeline,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    SDL_GPUTextureFormat swapchain_format,
    BTBHGPUSceneReport *report
) {
    if (*pipeline != NULL) {
        return true;
    }
    const char *extension =
        shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB
            ? "metallib"
            : "spv";
    char filename[128];
    char path[BTBH_GPU_SCENE_PATH_CAPACITY];
    (void)snprintf(
        filename,
        sizeof(filename),
        "%s.frag.%s",
        shader_name,
        extension
    );
    return btbh_gpu_scene_sibling_path(
            post_fragment_shader_path,
            filename,
            path
        ) &&
        btbh_gpu_scene_create_fullscreen_pipeline(
            window,
            post_vertex_shader_path,
            path,
            shader_format,
            swapchain_format,
            1u,
            pipeline,
            report
        );
}

static bool btbh_gpu_scene_ensure_upscale_pipelines(
    BTBHGPUWindow *window,
    uint8_t upscale_mode,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    SDL_GPUTextureFormat swapchain_format,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (upscale_mode == BTBH_GPU_SCENE_UPSCALE_LANCZOS) {
        return btbh_gpu_scene_ensure_upscale_pipeline(
            window, "production_upscale_lanczos",
            &runtime->upscale_lanczos_pipeline,
            post_vertex_shader_path, post_fragment_shader_path,
            shader_format, swapchain_format, report
        );
    }
    return btbh_gpu_scene_ensure_upscale_pipeline(
            window, "production_upscale_fsr_easu",
            &runtime->upscale_fsr_easu_pipeline,
            post_vertex_shader_path, post_fragment_shader_path,
            shader_format, swapchain_format, report
        ) &&
        btbh_gpu_scene_ensure_upscale_pipeline(
            window,
            runtime->tail_hdr ? "production_upscale_fsr_rcas_hdr" : "production_upscale_fsr_rcas",
            &runtime->upscale_fsr_rcas_pipeline,
            post_vertex_shader_path, post_fragment_shader_path,
            shader_format, swapchain_format, report
        );
}

static bool btbh_gpu_scene_load_smaa_lookup(
    BTBHGPUWindow *window,
    const char *path,
    uint32_t width,
    uint32_t height,
    uint32_t channels,
    BTBHGPUTextureFilter filter,
    BTBHGPUTexture **texture,
    BTBHGPUSceneReport *report
) {
    size_t source_size = 0u;
    uint8_t *source = SDL_LoadFile(path, &source_size);
    const size_t pixel_count = (size_t)width * (size_t)height;
    if (source == NULL ||
        source_size != pixel_count * (size_t)channels) {
        SDL_free(source);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            path
        );
        return false;
    }
    uint8_t *rgba = SDL_malloc(pixel_count * 4u);
    if (rgba == NULL) {
        SDL_free(source);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            "Could not allocate SMAA lookup expansion"
        );
        return false;
    }
    for (size_t index = 0u; index < pixel_count; ++index) {
        rgba[index * 4u] = source[index * channels];
        rgba[index * 4u + 1u] =
            channels > 1u ? source[index * channels + 1u] : 0u;
        rgba[index * 4u + 2u] = 0u;
        rgba[index * 4u + 3u] = 255u;
    }
    BTBHGPUTextureReport texture_report;
    *texture = btbh_gpu_window_texture_create_rgba8(
        window,
        rgba,
        width,
        height,
        filter,
        BTBH_GPU_TEXTURE_WRAP_CLAMP,
        &texture_report
    );
    SDL_free(rgba);
    SDL_free(source);
    if (*texture == NULL) {
        btbh_gpu_scene_error(
            report,
            texture_report.result,
            texture_report.message
        );
        return false;
    }
    return true;
}

static void btbh_gpu_scene_release_hbao_pipelines(
    BTBHGPUSceneRuntime *runtime,
    SDL_GPUDevice *device
) {
    SDL_GPUGraphicsPipeline **pipelines[] = {
        &runtime->hbao_pipeline,
        &runtime->hbao_denoise_pipeline,
        &runtime->hbao_resolve_pipeline
    };
    for (size_t index = 0u;
         index < sizeof(pipelines) / sizeof(pipelines[0]);
         ++index) {
        if (*pipelines[index] != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(device, *pipelines[index]);
            *pipelines[index] = NULL;
        }
    }
}

/* The HBAO resolve's blend: target = src.rgb + target * src.a, its alpha kept. */
static SDL_GPUColorTargetBlendState btbh_gpu_scene_hbao_over_blend(void) {
    SDL_GPUColorTargetBlendState over;
    SDL_zero(over);
    over.enable_blend = true;
    over.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    over.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    over.color_blend_op = SDL_GPU_BLENDOP_ADD;
    over.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    over.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    over.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    over.color_write_mask =
        SDL_GPU_COLORCOMPONENT_R |
        SDL_GPU_COLORCOMPONENT_G |
        SDL_GPU_COLORCOMPONENT_B;
    over.enable_color_write_mask = true;
    return over;
}

/* The horizon-based ambient occlusion's three passes (ssao_enabled 2): the occlusion and its denoise at half
   the resolution, and the resolve laid over the opaque scene (target = src.rgb + target * src.a, its alpha
   kept). */
static bool btbh_gpu_scene_ensure_hbao_pipelines(
    BTBHGPUWindow *window,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (runtime->hbao_pipeline != NULL &&
        runtime->hbao_denoise_pipeline != NULL &&
        runtime->hbao_resolve_pipeline != NULL) {
        return true;
    }
    SDL_GPUDevice *device = window->device->gpu;
    btbh_gpu_scene_release_hbao_pipelines(runtime, device);
    const SDL_GPUColorTargetBlendState over = btbh_gpu_scene_hbao_over_blend();
    const char *const names[3] = {
        "production_hbao.frag",
        "production_hbao_denoise.frag",
        "production_hbao_resolve.frag"
    };
    const SDL_GPUTextureFormat formats[3] = {
        SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT,
        SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT,
        runtime->scene_color_format
    };
    const uint32_t sampler_counts[3] = { 2u, 1u, 6u };
    SDL_GPUGraphicsPipeline **pipelines[3] = {
        &runtime->hbao_pipeline,
        &runtime->hbao_denoise_pipeline,
        &runtime->hbao_resolve_pipeline
    };
    const char *extension =
        shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB
            ? "metallib"
            : "spv";
    for (uint32_t index = 0u; index < 3u; ++index) {
        char path[BTBH_GPU_SCENE_PATH_CAPACITY];
        char filename[128];
        (void)snprintf(
            filename,
            sizeof(filename),
            "%s.%s",
            names[index],
            extension
        );
        if (!btbh_gpu_scene_sibling_path(
                post_fragment_shader_path,
                filename,
                path
            ) ||
            !btbh_gpu_scene_create_fullscreen_pipeline_blended(
                window,
                post_vertex_shader_path,
                path,
                shader_format,
                formats[index],
                sampler_counts[index],
                index == 2u ? &over : NULL,
                pipelines[index],
                report
            )) {
            btbh_gpu_scene_release_hbao_pipelines(runtime, device);
            return false;
        }
    }
    return true;
}

static void btbh_gpu_scene_release_hbao_targets(
    BTBHGPUSceneRuntime *runtime,
    SDL_GPUDevice *device
) {
    if (runtime->hbao_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->hbao_texture);
        runtime->hbao_texture = NULL;
    }
    if (runtime->hbao_denoised_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->hbao_denoised_texture);
        runtime->hbao_denoised_texture = NULL;
    }
    runtime->hbao_width = 0u;
    runtime->hbao_height = 0u;
}

/* The horizon-based occlusion's two targets, at half the render resolution: the visibility and the view depth. */
static bool btbh_gpu_scene_ensure_hbao_targets(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t half_width = (width + 1u) / 2u;
    const uint32_t half_height = (height + 1u) / 2u;
    if (runtime->hbao_texture != NULL &&
        runtime->hbao_denoised_texture != NULL &&
        runtime->hbao_width == half_width &&
        runtime->hbao_height == half_height) {
        return true;
    }
    btbh_gpu_scene_release_hbao_targets(runtime, device);
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
    info.usage =
        SDL_GPU_TEXTUREUSAGE_COLOR_TARGET |
        SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = half_width;
    info.height = half_height;
    info.layer_count_or_depth = 1u;
    info.num_levels = 1u;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    runtime->hbao_texture = SDL_CreateGPUTexture(device, &info);
    runtime->hbao_denoised_texture = SDL_CreateGPUTexture(device, &info);
    if (runtime->hbao_texture == NULL ||
        runtime->hbao_denoised_texture == NULL) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        btbh_gpu_scene_release_hbao_targets(runtime, device);
        return false;
    }
    runtime->hbao_width = half_width;
    runtime->hbao_height = half_height;
    return true;
}

/* RFC 0021 (since 0.20.0): the half-size reflections' shaders (BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION), each
   production_ssao_resolve.frag.hlsl with its BTBH_SSR_PASS, beside the post fragment shader (since 0.22.0 the temporal
   filter in 0.20.0's production_ssr_denoise.frag's place). */
static const char *const btbh_gpu_scene_ssr_half_shader_names[BTBH_GPU_SCENE_SSR_HALF_COUNT] = {
    "production_ssr_trace.frag",
    "production_ssr_temporal.frag",
    "production_ssr_upsample.frag",
};

static void btbh_gpu_scene_release_ssr_half_targets(BTBHGPUSceneRuntime *runtime, SDL_GPUDevice *device) {
    for (uint32_t index = 0u; index < 3u; ++index) {
        if (runtime->ssr_half_textures[index] != NULL) {
            SDL_ReleaseGPUTexture(device, runtime->ssr_half_textures[index]);
            runtime->ssr_half_textures[index] = NULL;
        }
    }
    if (runtime->ssr_half_class_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->ssr_half_class_texture);
        runtime->ssr_half_class_texture = NULL;
    }
    runtime->ssr_half_width = 0u;
    runtime->ssr_half_height = 0u;
    /* (RFC 0021 phase 2: the history goes with its targets.) */
    runtime->ssr_half_history = 0u;
    runtime->ssr_half_history_views = 0u;
}

/* RFC 0021: the half-size reflections' pipelines for one view (production_post.vert with each pass's shader, the
   resolve's seven samplers: the trace into RGBA16F and (since 0.22.0) the blocks' classes into RGBA16F beside it, the
   temporal filter into RGBA16F, the upsample over the opaque scene with the HBAO resolve's blend, target + rgb with its
   alpha kept), the point sampler they read the targets with, and the targets (four RGBA16F, the last the classes, at the
   render size halved, rounded up, as the HBAO's; made anew when that changes, which drops the history), made where
   missing. The pipelines come first, so a missing shader (BTBH_GPU_INVALID_ARGUMENT, the message its path) leaves
   nothing else made. False, with the report set, when one can't be made. */
static bool btbh_gpu_scene_ensure_ssr_half(
    BTBHGPUWindow *window,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    SDL_GPUDevice *device = window->device->gpu;
    const char *extension = shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "metallib" : "spv";
    const SDL_GPUColorTargetBlendState over = btbh_gpu_scene_hbao_over_blend();
    for (uint32_t pass = 0u; pass < BTBH_GPU_SCENE_SSR_HALF_COUNT; ++pass) {
        if (runtime->ssr_half_pipelines[pass] != NULL) {
            continue;
        }
        char filename[128];
        char path[BTBH_GPU_SCENE_PATH_CAPACITY];
        (void)snprintf(filename, sizeof(filename), "%s.%s", btbh_gpu_scene_ssr_half_shader_names[pass], extension);
        if (!btbh_gpu_scene_sibling_path(post_fragment_shader_path, filename, path)) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_INVALID_ARGUMENT,
                "The half-resolution reflections' shader path is too long"
            );
            return false;
        }
        const bool upsample = pass == (uint32_t)BTBH_GPU_SCENE_SSR_HALF_UPSAMPLE;
        if (!btbh_gpu_scene_create_fullscreen_pipeline_staged(
                window,
                post_vertex_shader_path,
                path,
                shader_format,
                upsample ? runtime->scene_color_format : SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
                pass == (uint32_t)BTBH_GPU_SCENE_SSR_HALF_TRACE ? SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT
                                                                : SDL_GPU_TEXTUREFORMAT_INVALID,
                7u,
                upsample ? &over : NULL,
                0u,
                &runtime->ssr_half_pipelines[pass],
                report
            )) {
            return false;
        }
    }
    if (runtime->ssr_half_sampler == NULL) {
        SDL_GPUSamplerCreateInfo sampler_info;
        SDL_zero(sampler_info);
        sampler_info.min_filter = SDL_GPU_FILTER_NEAREST;
        sampler_info.mag_filter = SDL_GPU_FILTER_NEAREST;
        sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        sampler_info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler_info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler_info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        runtime->ssr_half_sampler = SDL_CreateGPUSampler(device, &sampler_info);
        if (runtime->ssr_half_sampler == NULL) {
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
            return false;
        }
    }
    const uint32_t half_width = (render_width + 1u) / 2u;
    const uint32_t half_height = (render_height + 1u) / 2u;
    if (runtime->ssr_half_textures[0] != NULL &&
        runtime->ssr_half_textures[1] != NULL &&
        runtime->ssr_half_textures[2] != NULL &&
        runtime->ssr_half_class_texture != NULL &&
        runtime->ssr_half_width == half_width &&
        runtime->ssr_half_height == half_height) {
        return true;
    }
    btbh_gpu_scene_release_ssr_half_targets(runtime, device);
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = half_width;
    info.height = half_height;
    info.layer_count_or_depth = 1u;
    info.num_levels = 1u;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    for (uint32_t index = 0u; index < 4u; ++index) {
        /* ([3]: the blocks' classes.) */
        info.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        SDL_GPUTexture *texture = SDL_CreateGPUTexture(device, &info);
        if (index < 3u) {
            runtime->ssr_half_textures[index] = texture;
        } else {
            runtime->ssr_half_class_texture = texture;
        }
        if (texture == NULL) {
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
            btbh_gpu_scene_release_ssr_half_targets(runtime, device);
            return false;
        }
    }
    runtime->ssr_half_width = half_width;
    runtime->ssr_half_height = half_height;
    return true;
}

static bool btbh_gpu_scene_ensure_ssao_resolve_pipeline(
    BTBHGPUWindow *window,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (runtime->ssao_pipeline != NULL &&
        runtime->ssao_denoise_pipeline != NULL &&
        runtime->ssao_resolve_pipeline != NULL) {
        return true;
    }
    SDL_GPUDevice *device = window->device->gpu;
    if (runtime->ssao_pipeline != NULL) {
        SDL_ReleaseGPUGraphicsPipeline(
            device,
            runtime->ssao_pipeline
        );
        runtime->ssao_pipeline = NULL;
    }
    if (runtime->ssao_resolve_pipeline != NULL) {
        SDL_ReleaseGPUGraphicsPipeline(
            device,
            runtime->ssao_resolve_pipeline
        );
        runtime->ssao_resolve_pipeline = NULL;
    }
    if (runtime->ssao_denoise_pipeline != NULL) {
        SDL_ReleaseGPUGraphicsPipeline(
            device,
            runtime->ssao_denoise_pipeline
        );
        runtime->ssao_denoise_pipeline = NULL;
    }
    char path[BTBH_GPU_SCENE_PATH_CAPACITY];
    char filename[128];
    const char *extension =
        shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB
            ? "metallib"
            : "spv";
    (void)snprintf(
        filename,
        sizeof(filename),
        "production_ssao.frag.%s",
        extension
    );
    if (!btbh_gpu_scene_sibling_path(
            post_fragment_shader_path,
            filename,
            path
        ) ||
        !btbh_gpu_scene_create_fullscreen_pipeline(
            window,
            post_vertex_shader_path,
            path,
            shader_format,
            SDL_GPU_TEXTUREFORMAT_R8_UNORM,
            2u,
            &runtime->ssao_pipeline,
            report
    )) {
        return false;
    }
    (void)snprintf(
        filename,
        sizeof(filename),
        "production_ssao_denoise.frag.%s",
        extension
    );
    if (!btbh_gpu_scene_sibling_path(
            post_fragment_shader_path,
            filename,
            path
        ) ||
        !btbh_gpu_scene_create_fullscreen_pipeline(
            window,
            post_vertex_shader_path,
            path,
            shader_format,
            SDL_GPU_TEXTUREFORMAT_R8_UNORM,
            3u,
            &runtime->ssao_denoise_pipeline,
            report
        )) {
        SDL_ReleaseGPUGraphicsPipeline(
            device,
            runtime->ssao_pipeline
        );
        runtime->ssao_pipeline = NULL;
        return false;
    }
    (void)snprintf(
        filename,
        sizeof(filename),
        "production_ssao_resolve.frag.%s",
        extension
    );
    if (!btbh_gpu_scene_sibling_path(
            post_fragment_shader_path,
            filename,
            path
        ) ||
        !btbh_gpu_scene_create_fullscreen_pipeline(
            window,
            post_vertex_shader_path,
            path,
            shader_format,
            runtime->scene_color_format,
            7u,
            &runtime->ssao_resolve_pipeline,
            report
    )) {
        SDL_ReleaseGPUGraphicsPipeline(
            device,
            runtime->ssao_denoise_pipeline
        );
        SDL_ReleaseGPUGraphicsPipeline(
            device,
            runtime->ssao_pipeline
        );
        runtime->ssao_denoise_pipeline = NULL;
        runtime->ssao_pipeline = NULL;
        return false;
    }
    return true;
}

static bool btbh_gpu_scene_ensure_scene_distance_pipeline(
    BTBHGPUWindow *window,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (runtime->scene_distance_pipeline != NULL) {
        return true;
    }
    char path[BTBH_GPU_SCENE_PATH_CAPACITY];
    char filename[128];
    (void)snprintf(
        filename,
        sizeof(filename),
        "production_scene_distance.frag.%s",
        shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB
            ? "metallib"
            : "spv"
    );
    return btbh_gpu_scene_sibling_path(
            post_fragment_shader_path,
            filename,
            path
        ) &&
        btbh_gpu_scene_create_fullscreen_pipeline(
            window,
            post_vertex_shader_path,
            path,
            shader_format,
            SDL_GPU_TEXTUREFORMAT_R32_FLOAT,
            1u,
            &runtime->scene_distance_pipeline,
            report
        );
}

static bool btbh_gpu_scene_ensure_scene_distance_target(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (runtime->scene_distance_texture != NULL &&
        runtime->scene_distance_width == width &&
        runtime->scene_distance_height == height) {
        return true;
    }
    SDL_GPUDevice *device = window->device->gpu;
    if (runtime->scene_distance_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->scene_distance_texture);
        runtime->scene_distance_texture = NULL;
    }
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
    info.usage =
        SDL_GPU_TEXTUREUSAGE_COLOR_TARGET |
        SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1u;
    info.num_levels = 1u;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    runtime->scene_distance_texture = SDL_CreateGPUTexture(device, &info);
    if (runtime->scene_distance_texture == NULL) {
        runtime->scene_distance_width = 0u;
        runtime->scene_distance_height = 0u;
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    runtime->scene_distance_width = width;
    runtime->scene_distance_height = height;
    return true;
}

/* The copy refracting batches sample: the HDR scene at the render size. */
static bool btbh_gpu_scene_ensure_refraction_target(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (runtime->refraction_texture != NULL &&
        runtime->refraction_width == width &&
        runtime->refraction_height == height) {
        return true;
    }
    SDL_GPUDevice *device = window->device->gpu;
    if (runtime->refraction_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->refraction_texture);
        runtime->refraction_texture = NULL;
    }
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    info.usage =
        SDL_GPU_TEXTUREUSAGE_COLOR_TARGET |
        SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1u;
    info.num_levels = 1u;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    runtime->refraction_texture = SDL_CreateGPUTexture(device, &info);
    if (runtime->refraction_texture == NULL) {
        runtime->refraction_width = 0u;
        runtime->refraction_height = 0u;
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    runtime->refraction_width = width;
    runtime->refraction_height = height;
    return true;
}

/* Soft particles fade where they meet the scene behind them; the distance pass runs only on
   frames that draw one. */
static bool btbh_gpu_scene_batches_have_soft_particles(
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count
) {
    for (uint32_t index = 0u; index < batch_count; ++index) {
        if (batches[index].surface_variant ==
                BTBH_GPU_SCENE_SURFACE_SOFT_PARTICLE &&
            btbh_gpu_scene_uses_transparent_pass(
                batches[index].blend_mode,
                batches[index].transparency_enabled != 0u
            )) {
            return true;
        }
    }
    return false;
}

/* RFC 0013: lit particles read the scene's distance (their soft fade and their fog's make-up), so the distance pass
   runs on frames that draw one. */
static bool btbh_gpu_scene_batches_have_lit_particles(
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count
) {
    for (uint32_t index = 0u; index < batch_count; ++index) {
        if (btbh_gpu_particle_lit(&batches[index])) {
            return true;
        }
    }
    return false;
}

/* RFC 0013 phase 2: a batch draws into the particle transmittance map (with particle_shadow set and the sun's shadow
   on, the map is drawn this frame). */
static bool btbh_gpu_scene_batches_have_particle_shadow(
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count
) {
    for (uint32_t index = 0u; index < batch_count; ++index) {
        if (btbh_gpu_particle_shadow(&batches[index])) {
            return true;
        }
    }
    return false;
}

/* Refracting batches draw in a pass of their own after the transparent one, over a copy of the scene. */
static bool btbh_gpu_scene_batches_have_refraction(
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const uint8_t *scene_visibility
) {
    for (uint32_t index = 0u; index < batch_count; ++index) {
        if (batches[index].surface_variant ==
                BTBH_GPU_SCENE_SURFACE_REFRACT &&
            (scene_visibility == NULL || scene_visibility[index] != 0u)) {
            return true;
        }
    }
    return false;
}

static bool btbh_gpu_scene_ensure_brdf_lookup(
    BTBHGPUWindow *window,
    const char *fragment_shader_path,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (
        runtime->brdf_lut_texture != NULL &&
        runtime->brdf_lut_sampler != NULL
    ) {
        return true;
    }

    char path[BTBH_GPU_SCENE_PATH_CAPACITY];
    if (!btbh_gpu_scene_sibling_path(
            fragment_shader_path,
            "brdf_lut_512_rg16_float.raw",
            path
        )) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "Could not resolve the BRDF lookup path"
        );
        return false;
    }
    size_t source_size = 0u;
    void *source_pixels = SDL_LoadFile(path, &source_size);
    const uint32_t width = 512u;
    const uint32_t height = 512u;
    const uint32_t byte_count =
        width * height * 2u * (uint32_t)sizeof(uint16_t);
    if (source_pixels == NULL || source_size != byte_count) {
        SDL_free(source_pixels);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            path
        );
        return false;
    }

    SDL_GPUDevice *device = window->device->gpu;
    if (!SDL_GPUTextureSupportsFormat(
            device,
            SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT,
            SDL_GPU_TEXTURETYPE_2D,
            SDL_GPU_TEXTUREUSAGE_SAMPLER
        )) {
        SDL_free(source_pixels);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_MISSING_CAPABILITY,
            "GPU scene requires an RG16 float BRDF lookup texture"
        );
        return false;
    }

    SDL_GPUTextureCreateInfo texture_info;
    SDL_zero(texture_info);
    texture_info.type = SDL_GPU_TEXTURETYPE_2D;
    texture_info.format = SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
    texture_info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    texture_info.width = width;
    texture_info.height = height;
    texture_info.layer_count_or_depth = 1u;
    texture_info.num_levels = 1u;
    texture_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture *texture =
        SDL_CreateGPUTexture(device, &texture_info);

    SDL_GPUSamplerCreateInfo sampler_info;
    SDL_zero(sampler_info);
    sampler_info.min_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mag_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampler_info.address_mode_u =
        SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_v =
        SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_w =
        SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    SDL_GPUSampler *sampler =
        SDL_CreateGPUSampler(device, &sampler_info);

    SDL_GPUTransferBufferCreateInfo transfer_info;
    SDL_zero(transfer_info);
    transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    transfer_info.size = byte_count;
    SDL_GPUTransferBuffer *transfer =
        SDL_CreateGPUTransferBuffer(device, &transfer_info);
    if (texture == NULL || sampler == NULL || transfer == NULL) {
        SDL_free(source_pixels);
        if (transfer != NULL) {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
        }
        if (sampler != NULL) {
            SDL_ReleaseGPUSampler(device, sampler);
        }
        if (texture != NULL) {
            SDL_ReleaseGPUTexture(device, texture);
        }
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }

    void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    if (mapped == NULL) {
        SDL_free(source_pixels);
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        SDL_ReleaseGPUSampler(device, sampler);
        SDL_ReleaseGPUTexture(device, texture);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    (void)memcpy(mapped, source_pixels, byte_count);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_free(source_pixels);

    SDL_GPUCommandBuffer *command =
        SDL_AcquireGPUCommandBuffer(device);
    SDL_GPUCopyPass *copy = command != NULL
        ? SDL_BeginGPUCopyPass(command)
        : NULL;
    if (copy == NULL) {
        if (command != NULL) {
            (void)SDL_CancelGPUCommandBuffer(command);
        }
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        SDL_ReleaseGPUSampler(device, sampler);
        SDL_ReleaseGPUTexture(device, texture);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    SDL_GPUTextureTransferInfo upload;
    SDL_zero(upload);
    upload.transfer_buffer = transfer;
    upload.pixels_per_row = width;
    upload.rows_per_layer = height;
    SDL_GPUTextureRegion destination;
    SDL_zero(destination);
    destination.texture = texture;
    destination.w = width;
    destination.h = height;
    destination.d = 1u;
    SDL_UploadToGPUTexture(copy, &upload, &destination, false);
    SDL_EndGPUCopyPass(copy);
    const bool submitted = SDL_SubmitGPUCommandBuffer(command);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    if (!submitted) {
        SDL_ReleaseGPUSampler(device, sampler);
        SDL_ReleaseGPUTexture(device, texture);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    runtime->brdf_lut_texture = texture;
    runtime->brdf_lut_sampler = sampler;
    return true;
}

static bool btbh_gpu_scene_ensure_smaa_resources(
    BTBHGPUWindow *window,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    SDL_GPUTextureFormat swapchain_format,
    uint8_t quality,
    BTBHGPUSceneReport *report
) {
    if (quality < 1u ||
        quality > BTBH_GPU_SCENE_SMAA_QUALITY_COUNT) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "Invalid SMAA quality"
        );
        return false;
    }
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    const char *extension = shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB
        ? "metallib"
        : "spv";
    char path[BTBH_GPU_SCENE_PATH_CAPACITY];
    if (runtime->smaa_area_texture == NULL) {
        if (!btbh_gpu_scene_sibling_path(
                post_fragment_shader_path,
                "smaa_area_160x560_rg8.raw",
                path
            ) ||
            !btbh_gpu_scene_load_smaa_lookup(
                window,
                path,
                160u,
                560u,
                2u,
                BTBH_GPU_TEXTURE_FILTER_LINEAR,
                &runtime->smaa_area_texture,
                report
            )) {
            return false;
        }
    }
    if (runtime->smaa_search_texture == NULL) {
        if (!btbh_gpu_scene_sibling_path(
                post_fragment_shader_path,
                "smaa_search_64x16_r8.raw",
                path
            ) ||
            !btbh_gpu_scene_load_smaa_lookup(
                window,
                path,
                64u,
                16u,
                1u,
                BTBH_GPU_TEXTURE_FILTER_NEAREST,
                &runtime->smaa_search_texture,
                report
            )) {
            return false;
        }
    }
    const uint32_t index = (uint32_t)quality - 1u;
    const char *quality_name = quality == 1u ? "medium" : "high";
    if (runtime->smaa_edge_pipelines[index] == NULL) {
        char filename[128];
        (void)snprintf(
            filename,
            sizeof(filename),
            "production_smaa_edge_%s.frag.%s",
            quality_name,
            extension
        );
        if (!btbh_gpu_scene_sibling_path(
                post_fragment_shader_path,
                filename,
                path
            ) ||
            !btbh_gpu_scene_create_fullscreen_pipeline(
                window,
                post_vertex_shader_path,
                path,
                shader_format,
                SDL_GPU_TEXTUREFORMAT_R8G8_UNORM,
                1u,
                &runtime->smaa_edge_pipelines[index],
                report
            )) {
            return false;
        }
    }
    if (runtime->smaa_weight_pipelines[index] == NULL) {
        char filename[128];
        (void)snprintf(
            filename,
            sizeof(filename),
            "production_smaa_weights_%s.frag.%s",
            quality_name,
            extension
        );
        if (!btbh_gpu_scene_sibling_path(
                post_fragment_shader_path,
                filename,
                path
            ) ||
            !btbh_gpu_scene_create_fullscreen_pipeline(
                window,
                post_vertex_shader_path,
                path,
                shader_format,
                SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                3u,
                &runtime->smaa_weight_pipelines[index],
                report
            )) {
            return false;
        }
    }
    if (runtime->smaa_blend_pipeline == NULL) {
        char filename[128];
        (void)snprintf(
            filename,
            sizeof(filename),
            "production_smaa_blend.frag.%s",
            extension
        );
        if (!btbh_gpu_scene_sibling_path(
                post_fragment_shader_path,
                filename,
                path
            ) ||
            !btbh_gpu_scene_create_fullscreen_pipeline(
                window,
                post_vertex_shader_path,
                path,
                shader_format,
                swapchain_format,
                2u,
                &runtime->smaa_blend_pipeline,
                report
            )) {
            return false;
        }
    }
    return true;
}

static bool btbh_gpu_scene_ensure_fxaa_pipeline(
    BTBHGPUWindow *window,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    SDL_GPUTextureFormat swapchain_format,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (runtime->fxaa_pipeline != NULL) {
        return true;
    }
    const char *extension = shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB
        ? "metallib"
        : "spv";
    char filename[128];
    (void)snprintf(
        filename,
        sizeof(filename),
        "production_fxaa.frag.%s",
        extension
    );
    char path[BTBH_GPU_SCENE_PATH_CAPACITY];
    if (!btbh_gpu_scene_sibling_path(
            post_fragment_shader_path,
            filename,
            path
        ) ||
        !btbh_gpu_scene_create_fullscreen_pipeline(
            window,
            post_vertex_shader_path,
            path,
            shader_format,
            swapchain_format,
            1u,
            &runtime->fxaa_pipeline,
            report
        )) {
        return false;
    }
    return true;
}

/* Whether a batch draws with the fast unlit shader (production_model_unlit.frag, btbh_gpu_scene_uses_fast_unlit_pipeline:
   a transparent unlit batch): without the radiance cascades, and under them with cascades_fast_unlit
   (BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO under additive cascades: since 0.10.0 with the HBAO, since 0.11.0
   with any ambient occlusion or none, BTBHGPUSceneFrameSetup.cascades_fast_unlit). The fast shader takes no point
   light, no dark scene and no sun shadow; the cascades' scene shader does, so under the flag the transparent pass draws
   as without the cascades (Be The Bullet Hell v2's additive night overlays by its neon point lights came out up to 200
   levels brighter). Cascades without the flag keep the scene shader, as before; so does, under the flag, a batch with
   BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK (since 0.12.0: v2's beams and glows keep the cascades' look). */
static bool btbh_gpu_scene_batch_fast_unlit(
    const BTBHGPUSceneGeometryBatch *batch,
    bool radiance_cascades_active,
    bool cascades_fast_unlit
) {
    return (!radiance_cascades_active ||
            (cascades_fast_unlit &&
             (batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK) == 0u)) &&
        btbh_gpu_scene_uses_fast_unlit_pipeline(batch);
}

/* BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK where it changes something: a batch the fast unlit shader would draw
   under KEEP_HBAO's transparent part (cascades_fast_unlit) draws with the cascades' scene shader instead, and with the
   fragment block it has under the cascades without KEEP_HBAO (the flag's scene-target bits cleared). */
static bool btbh_gpu_scene_batch_keeps_cascades_look(
    const BTBHGPUSceneGeometryBatch *batch,
    bool cascades_fast_unlit
) {
    return cascades_fast_unlit &&
        (batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK) != 0u &&
        btbh_gpu_scene_uses_fast_unlit_pipeline(batch);
}

static uint32_t btbh_gpu_scene_prepass_kind(const BTBHGPUSceneGeometryBatch *batch);

/* RFC 0016: a prepassed batch's opaque pipeline (BTBHGPUScenePrepassPipelines.opaque), in the set the batch's prepass
   pipeline made (btbh_gpu_scene_ensure_prepass_pipeline runs first). cover: it draws with the cover variant. RFC 0022:
   lean_set (a BTBHGPUSceneLeanSet), in a lean frame its lean twin (BTBHGPUSceneLeanPipelines.prepassed, NULL until the
   lean sets were made; a prepassed batch is opaque and never fast unlit). */
static SDL_GPUGraphicsPipeline **btbh_gpu_scene_prepassed_pipeline_slot(
    BTBHGPUSceneRuntime *runtime,
    bool auxiliary_geometry_outputs,
    bool temporal,
    bool radiance_cascades_active,
    bool shadows_active,
    bool omni_shadows_active,
    const BTBHGPUSceneGeometryBatch *batch,
    bool cover,
    uint32_t lean_set
) {
    const uint32_t color_target_variant =
        (temporal ? 4u : 0u) +
        (radiance_cascades_active ? 2u : 0u) +
        (auxiliary_geometry_outputs ? 1u : 0u);
    if (lean_set != BTBH_GPU_SCENE_LEAN_OFF) {
        if (runtime->lean_pipelines == NULL) {
            return NULL;
        }
        return &runtime->lean_pipelines->prepassed[btbh_gpu_scene_prepass_kind(batch)][lean_set]
            [color_target_variant][(uint32_t)batch->cull_mode];
    }
    const uint32_t shadow_set = !shadows_active ? 2u : (omni_shadows_active ? 0u : 1u);
    return &runtime->prepass_pipelines->opaque[cover ? 1u : 0u][btbh_gpu_scene_prepass_kind(batch)][shadow_set]
        [color_target_variant][(uint32_t)batch->cull_mode];
}

static SDL_GPUGraphicsPipeline **btbh_gpu_scene_pipeline_slot(
    BTBHGPUSceneRuntime *runtime,
    bool auxiliary_geometry_outputs,
    bool temporal,
    bool radiance_cascades_active,
    bool cascades_fast_unlit,
    bool shadows_active,
    bool omni_shadows_active,
    bool animated,
    const BTBHGPUSceneGeometryBatch *batch,
    BTBHGPUSceneStencilVariant stencil_variant,
    bool cover,
    bool volumes,
    /* RFC 0022: a BTBHGPUSceneLeanSet; in a lean frame a lit batch's pipeline is its lean set's (cover ignored). */
    uint32_t lean_set
) {
    const uint32_t blend = (uint32_t)batch->blend_mode;
    const uint32_t depth = (uint32_t)batch->depth_compare;
    const uint32_t transparent =
        (uint32_t)batch->transparency_enabled;
    const uint32_t cull = (uint32_t)batch->cull_mode;
    const uint32_t stencil = (uint32_t)stencil_variant;
    const uint32_t fast_unlit = btbh_gpu_scene_batch_fast_unlit(
        batch,
        radiance_cascades_active,
        cascades_fast_unlit
    ) ? 1u : 0u;
    const uint32_t color_target_variant =
        (temporal ? 4u : 0u) +
        (radiance_cascades_active ? 2u : 0u) +
        (auxiliary_geometry_outputs ? 1u : 0u);
    if (volumes) {
        /* RFC 0019: the IN_VOLUMES variants' pipelines (a lit particle's or a fast unlit batch's); NULL until the first
           batch that draws one made their sets (btbh_gpu_scene_ensure_model_pipeline). */
        BTBHGPUSceneVolumePipelines *sets = runtime->volume_pipelines;
        if (sets == NULL) {
            return NULL;
        }
        if (!animated && btbh_gpu_particle_lit(batch)) {
            const uint32_t shadow_set = !shadows_active ? 2u : (omni_shadows_active ? 0u : 1u);
            return &sets->lit_particle[shadow_set][temporal ? 1u : 0u][depth][cull][stencil];
        }
        const uint32_t kind = animated ? 1u : (btbh_gpu_height_lift_active(batch) ? 2u : 0u);
        return &sets->unlit[kind][color_target_variant][blend][depth][transparent][cull][stencil][fast_unlit];
    }
    if (!animated && btbh_gpu_particle_lit(batch)) {
        /* RFC 0013: a lit particle's pipeline (always transparent, straight alpha, never lifted or with a table). */
        const uint32_t shadow_set = !shadows_active ? 2u : (omni_shadows_active ? 0u : 1u);
        return &runtime->lit_particle_pipelines[shadow_set][temporal ? 1u : 0u][depth][cull][stencil];
    }
    if (lean_set != BTBH_GPU_SCENE_LEAN_OFF && fast_unlit == 0u) {
        /* RFC 0022: the lean files' pipelines; NULL until the first batch that draws one made their sets
           (btbh_gpu_scene_ensure_model_pipeline). A fast unlit batch keeps the full sets' slot. */
        if (runtime->lean_pipelines == NULL) {
            return NULL;
        }
        const bool table = !animated && btbh_gpu_world_detail_table_active(batch);
        const uint32_t kind = animated
            ? 1u
            : (btbh_gpu_height_lift_active(batch) ? (table ? 4u : 3u) : (table ? 2u : 0u));
        return &runtime->lean_pipelines->sets[kind][lean_set]
            [color_target_variant][blend][depth][transparent]
            [cull][stencil][0];
    }
    if (cover) {
        /* RFC 0020: the cover variants' pipelines; NULL until the first batch that draws one made their sets
           (btbh_gpu_scene_ensure_model_pipeline). */
        if (runtime->cover_pipelines == NULL) {
            return NULL;
        }
        const bool table = !animated && btbh_gpu_world_detail_table_active(batch);
        const uint32_t kind = animated
            ? 1u
            : (btbh_gpu_height_lift_active(batch) ? (table ? 4u : 3u) : (table ? 2u : 0u));
        const uint32_t shadow_set = !shadows_active ? 2u : (omni_shadows_active ? 0u : 1u);
        return &runtime->cover_pipelines->sets[kind][shadow_set]
            [color_target_variant][blend][depth][transparent]
            [cull][stencil][fast_unlit];
    }
    if (!animated && btbh_gpu_height_lift_active(batch)) {
        /* RFC 0012: production_model_lift.vert's and production_model_detail_table_lift.vert's pipelines; NULL until
           the first lifted batch made their sets (btbh_gpu_scene_ensure_model_pipeline). */
        if (runtime->lift_pipelines == NULL) {
            return NULL;
        }
        const uint32_t table = btbh_gpu_world_detail_table_active(batch) ? 1u : 0u;
        const uint32_t shadow_set = !shadows_active ? 2u : (omni_shadows_active ? 0u : 1u);
        return &runtime->lift_pipelines->sets[table][shadow_set]
            [color_target_variant][blend][depth][transparent]
            [cull][stencil][fast_unlit];
    }
    if (!animated && btbh_gpu_world_detail_table_active(batch)) {
        /* RFC 0009: production_model_detail_table.vert's pipelines (never fast unlit). */
        if (!shadows_active) {
            return &runtime->unshadowed_table_model_pipelines
                [color_target_variant][blend][depth][transparent]
                [cull][stencil][fast_unlit];
        }
        return omni_shadows_active
            ? &runtime->table_model_pipelines
                [color_target_variant][blend][depth][transparent]
                [cull][stencil][fast_unlit]
            : &runtime->non_omni_shadowed_table_model_pipelines
                [color_target_variant][blend][depth][transparent]
                [cull][stencil][fast_unlit];
    }
    if (shadows_active) {
        if (!omni_shadows_active) {
            return animated
                ? &runtime->non_omni_shadowed_animated_model_pipelines
                    [color_target_variant][blend][depth][transparent]
                    [cull][stencil][fast_unlit]
                : &runtime->non_omni_shadowed_model_pipelines
                    [color_target_variant][blend][depth][transparent]
                    [cull][stencil][fast_unlit];
        }
        return animated
            ? &runtime->animated_model_pipelines
                [color_target_variant][blend][depth][transparent]
                [cull][stencil][fast_unlit]
            : &runtime->model_pipelines
                [color_target_variant][blend][depth][transparent]
                [cull][stencil][fast_unlit];
    }
    return animated
        ? &runtime->unshadowed_animated_model_pipelines
            [color_target_variant][blend][depth][transparent]
            [cull][stencil][fast_unlit]
        : &runtime->unshadowed_model_pipelines
            [color_target_variant][blend][depth][transparent]
            [cull][stencil][fast_unlit];
}

/* The scene fragment shader a batch that doesn't take the fast unlit pipeline draws with: the host's fragment shader
   (the sun's and the omni shadow), its production_model_2d_shadows sibling (the sun's only) or the host's unshadowed
   one; with the radiance cascades, the production_model_rc* sibling of that. False with the report set when a path
   is too long. */
static bool btbh_gpu_scene_variant_fragment_shader_path(
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    BTBHGPUShaderFormat project_format,
    bool shadows_active,
    bool omni_shadows_active,
    bool radiance_cascades_active,
    bool cover,
    char path[BTBH_GPU_SCENE_PATH_CAPACITY],
    BTBHGPUSceneReport *report
) {
    const char *extension =
        project_format == BTBH_GPU_SHADER_FORMAT_METALLIB
            ? "metallib"
            : "spv";
    if (cover) {
        /* RFC 0020: the cover variant of the shader the frame's shadows and cascades pick, beside the host's fragment
           shader. */
        const char *cover_name = radiance_cascades_active
            ? (!shadows_active
                ? "production_model_cover_rc_unshadowed"
                : (omni_shadows_active ? "production_model_cover_rc" : "production_model_cover_rc_2d_shadows"))
            : (!shadows_active
                ? "production_model_cover_unshadowed"
                : (omni_shadows_active ? "production_model_cover" : "production_model_cover_2d_shadows"));
        char filename[128];
        (void)snprintf(filename, sizeof(filename), "%s.frag.%s", cover_name, extension);
        if (!btbh_gpu_scene_sibling_path(fragment_shader_path, filename, path)) {
            btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, "Cover fragment shader path is too long");
            return false;
        }
        return true;
    }
    const char *selected_fragment_shader_path =
        shadows_active
            ? fragment_shader_path
            : unshadowed_fragment_shader_path;
    char non_omni_fragment_shader_path[
        BTBH_GPU_SCENE_PATH_CAPACITY
    ];
    if (shadows_active && !omni_shadows_active) {
        char filename[128];
        (void)snprintf(
            filename,
            sizeof(filename),
            "production_model_2d_shadows.frag.%s",
            extension
        );
        if (!btbh_gpu_scene_sibling_path(
                fragment_shader_path,
                filename,
                non_omni_fragment_shader_path
            )) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_INVALID_ARGUMENT,
                "2D-shadow fragment shader path is too long"
            );
            return false;
        }
        selected_fragment_shader_path =
            non_omni_fragment_shader_path;
    }
    if (radiance_cascades_active) {
        char filename[128];
        const char *rc_fragment_name = !shadows_active
            ? "production_model_rc_unshadowed.frag.%s"
            : (omni_shadows_active
                ? "production_model_rc.frag.%s"
                : "production_model_rc_2d_shadows.frag.%s");
        (void)snprintf(
            filename,
            sizeof(filename),
            rc_fragment_name,
            extension
        );
        if (!btbh_gpu_scene_sibling_path(
                selected_fragment_shader_path,
                filename,
                path
            )) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_INVALID_ARGUMENT,
                "RC material fragment shader path is too long"
            );
            return false;
        }
        return true;
    }
    const size_t length = strlen(selected_fragment_shader_path);
    if (length + 1u > BTBH_GPU_SCENE_PATH_CAPACITY) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "Fragment shader path is too long"
        );
        return false;
    }
    (void)memcpy(path, selected_fragment_shader_path, length + 1u);
    return true;
}

/* RFC 0022: the lean file a lean set draws with (BTBHGPUSceneLeanSet), its name and its samplers: the first five,
   the lean set's shadow map through the comparison sampler (none unshadowed), the dig mask, and (since 0.25.0) the
   baked surface detail (production_model.frag.hlsl's BTBH_LEAN resource list). */
static const char *btbh_gpu_scene_lean_file_name(uint32_t lean_set) {
    return lean_set == BTBH_GPU_SCENE_LEAN_SUN
        ? "production_model_lean.frag"
        : (lean_set == BTBH_GPU_SCENE_LEAN_SPOT
            ? "production_model_lean_spot.frag"
            : "production_model_lean_unshadowed.frag");
}

static uint32_t btbh_gpu_scene_lean_sampler_count(uint32_t lean_set) {
    return lean_set == BTBH_GPU_SCENE_LEAN_UNSHADOWED ? 7u : 8u;
}

/* RFC 0022: the lean file's path, beside the host's fragment shader. False with the report set when it is too long. */
static bool btbh_gpu_scene_lean_fragment_shader_path(
    const char *fragment_shader_path,
    BTBHGPUShaderFormat project_format,
    uint32_t lean_set,
    char path[BTBH_GPU_SCENE_PATH_CAPACITY],
    BTBHGPUSceneReport *report
) {
    char filename[128];
    (void)snprintf(
        filename,
        sizeof(filename),
        "%s.%s",
        btbh_gpu_scene_lean_file_name(lean_set),
        project_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "metallib" : "spv"
    );
    if (!btbh_gpu_scene_sibling_path(fragment_shader_path, filename, path)) {
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, "Lean fragment shader path is too long");
        return false;
    }
    return true;
}

/* RFC 0022 phase 2 (since 0.25.0): the lean files' surface detail (production_model.frag.hlsl's
   btbh_lean_surface_detail reads it): three layers of 512 x 512 RGBA8 (0 the cells and panes, 1 the paving's
   coefficients, 2 the broad stains), ten levels each, 4,194,300 bytes. */
#define BTBH_GPU_SCENE_LEAN_DETAIL_SIZE 512u
#define BTBH_GPU_SCENE_LEAN_DETAIL_LAYERS 3u
#define BTBH_GPU_SCENE_LEAN_DETAIL_LEVELS 10u

/* RFC 0022 phase 2: the bake's two shaders: production_detail_bake.frag beside `fragment_shader_path` (a lean file's
   or the host's: the same folder; it is a scene shader, built and shipped with the lean files) and the call's own post
   vertex shader, whose full-screen triangle it draws with ([0] the fragment shader's path, [1] the vertex shader's).
   False with the report set when the first is too long. */
static bool btbh_gpu_scene_lean_detail_paths(
    const char *fragment_shader_path,
    const char *post_vertex_shader_path,
    BTBHGPUShaderFormat project_format,
    char paths[2][BTBH_GPU_SCENE_PATH_CAPACITY],
    BTBHGPUSceneReport *report
) {
    const char *extension = project_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "metallib" : "spv";
    char filename[64];
    (void)snprintf(filename, sizeof(filename), "production_detail_bake.frag.%s", extension);
    const size_t vertex_length = strlen(post_vertex_shader_path);
    if (!btbh_gpu_scene_sibling_path(fragment_shader_path, filename, paths[0]) ||
        vertex_length >= BTBH_GPU_SCENE_PATH_CAPACITY) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "The lean surface detail's bake shader path is too long"
        );
        return false;
    }
    memcpy(paths[1], post_vertex_shader_path, vertex_length + 1u);
    return true;
}

/* RFC 0022 phase 2 (since 0.25.0): gives the runtime (window->scene_runtime) the device's baked surface detail
   (BTBHGPUDevice.lean_detail_texture and _sampler), baking it first when the device has none: once a device, by the
   first lean pipeline of any of its runtimes (a frame's or a prewarm's, a window's, a render into a target's or a
   target view's), the others sharing it (each counted in lean_detail_users until btbh_gpu_window_release_scene gives
   it back; the last one releases it). The bake draws every level of every layer with production_detail_bake.frag
   (beside the lean file) and the call's post vertex shader's triangle into the array, 30 draws in a command buffer of
   its own that it waits for, and makes the sampler, repeat-wrapped and trilinear. The first bake in a process says one
   line on stdout: the layers, size, levels, bytes and time taken (the shaders, pipeline, array and sampler made; the
   GPU's draws waited for). The frame's check (btbh_gpu_scene_check_lean_shader) has found both files. False with the
   report set when one can't be made (the frame or prewarm then fails, its runtime holding nothing). */
static bool btbh_gpu_scene_lean_detail_bake(
    BTBHGPUWindow *window,
    const char *fragment_shader_path,
    const char *post_vertex_shader_path,
    BTBHGPUShaderFormat project_format,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    BTBHGPUDevice *owner = window->device;
    if (runtime->lean_detail_held) {
        return true;
    }
    if (owner->lean_detail_texture != NULL) {
        /* (Baked already, by another runtime of the device: shared.) */
        owner->lean_detail_users += 1u;
        runtime->lean_detail_held = true;
        return true;
    }
    SDL_GPUDevice *device = owner->gpu;
    const uint64_t started_ticks = SDL_GetTicksNS();
    char paths[2][BTBH_GPU_SCENE_PATH_CAPACITY];
    if (!btbh_gpu_scene_lean_detail_paths(fragment_shader_path, post_vertex_shader_path, project_format, paths,
            report)) {
        return false;
    }
    const SDL_GPUShaderFormat format = btbh_gpu_scene_shader_format(project_format);
    const char *entrypoint = project_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "main0" : "main";
    SDL_GPUShader *vertex_shader = btbh_gpu_scene_load_shader(
        device, paths[1], entrypoint, format, SDL_GPU_SHADERSTAGE_VERTEX, 0u, 0u, 0u, report);
    if (vertex_shader == NULL) {
        return false;
    }
    /* (The fragment stage: its block, the layer, the level's size and the points a texel averages.) */
    SDL_GPUShader *fragment_shader = btbh_gpu_scene_load_shader(
        device, paths[0], entrypoint, format, SDL_GPU_SHADERSTAGE_FRAGMENT, 0u, 0u, 1u, report);
    if (fragment_shader == NULL) {
        SDL_ReleaseGPUShader(device, vertex_shader);
        return false;
    }
    SDL_GPUColorTargetDescription color_target;
    SDL_GPUGraphicsPipelineCreateInfo pipeline_info;
    SDL_zero(color_target);
    SDL_zero(pipeline_info);
    color_target.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    pipeline_info.vertex_shader = vertex_shader;
    pipeline_info.fragment_shader = fragment_shader;
    pipeline_info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipeline_info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pipeline_info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipeline_info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pipeline_info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
    pipeline_info.target_info.color_target_descriptions = &color_target;
    pipeline_info.target_info.num_color_targets = 1u;
    pipeline_info.target_info.has_depth_stencil_target = false;
    SDL_GPUGraphicsPipeline *pipeline = btbh_gpu_create_graphics_pipeline(device, &pipeline_info);
    SDL_ReleaseGPUShader(device, fragment_shader);
    SDL_ReleaseGPUShader(device, vertex_shader);
    if (pipeline == NULL) {
        btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
        return false;
    }
    SDL_GPUTextureCreateInfo texture_info;
    SDL_zero(texture_info);
    texture_info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
    texture_info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    texture_info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    texture_info.width = BTBH_GPU_SCENE_LEAN_DETAIL_SIZE;
    texture_info.height = BTBH_GPU_SCENE_LEAN_DETAIL_SIZE;
    texture_info.layer_count_or_depth = BTBH_GPU_SCENE_LEAN_DETAIL_LAYERS;
    texture_info.num_levels = BTBH_GPU_SCENE_LEAN_DETAIL_LEVELS;
    texture_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture *texture = SDL_CreateGPUTexture(device, &texture_info);
    SDL_GPUSamplerCreateInfo sampler_info;
    SDL_zero(sampler_info);
    sampler_info.min_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mag_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    sampler_info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    sampler_info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    sampler_info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    sampler_info.min_lod = 0.0f;
    sampler_info.max_lod = (float)(BTBH_GPU_SCENE_LEAN_DETAIL_LEVELS - 1u);
    SDL_GPUSampler *sampler = texture != NULL ? SDL_CreateGPUSampler(device, &sampler_info) : NULL;
    if (texture == NULL || sampler == NULL) {
        btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
        if (texture != NULL) {
            SDL_ReleaseGPUTexture(device, texture);
        }
        SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
        return false;
    }
    const uint64_t made_ticks = SDL_GetTicksNS();
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    bool drawn = command != NULL;
    uint64_t bytes = 0u;
    for (uint32_t layer = 0u; drawn && layer < BTBH_GPU_SCENE_LEAN_DETAIL_LAYERS; ++layer) {
        for (uint32_t level = 0u; drawn && level < BTBH_GPU_SCENE_LEAN_DETAIL_LEVELS; ++level) {
            const uint32_t size = BTBH_GPU_SCENE_LEAN_DETAIL_SIZE >> level;
            bytes += (uint64_t)size * size * 4u;
            SDL_GPUColorTargetInfo target;
            SDL_zero(target);
            target.texture = texture;
            target.mip_level = level;
            target.layer_or_depth_plane = layer;
            target.load_op = SDL_GPU_LOADOP_DONT_CARE;
            target.store_op = SDL_GPU_STOREOP_STORE;
            target.cycle = false;
            SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(command, &target, 1u, NULL);
            if (pass == NULL) {
                drawn = false;
                break;
            }
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            const SDL_GPUViewport viewport = {0.0f, 0.0f, (float)size, (float)size, 0.0f, 1.0f};
            SDL_SetGPUViewport(pass, &viewport);
            /* bake_controls (the layer, the level's size, 4 x 4 points a texel but 1 at level 0) and detail_parameters
               (z 1: btbh_glass_pane's pane a unit). */
            const float controls[8] = {
                (float)layer, (float)size, level == 0u ? 1.0f : 4.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
            };
            SDL_PushGPUFragmentUniformData(command, 0u, controls, (uint32_t)sizeof(controls));
            SDL_DrawGPUPrimitives(pass, 3u, 1u, 0u, 0u);
            SDL_EndGPURenderPass(pass);
        }
    }
    SDL_GPUFence *fence = command != NULL ? SDL_SubmitGPUCommandBufferAndAcquireFence(command) : NULL;
    drawn = drawn && fence != NULL && SDL_WaitForGPUFences(device, true, &fence, 1u);
    if (fence != NULL) {
        SDL_ReleaseGPUFence(device, fence);
    }
    SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    if (!drawn) {
        btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
        SDL_ReleaseGPUSampler(device, sampler);
        SDL_ReleaseGPUTexture(device, texture);
        return false;
    }
    const uint64_t done_ticks = SDL_GetTicksNS();
    owner->lean_detail_texture = texture;
    owner->lean_detail_sampler = sampler;
    owner->lean_detail_users = 1u;
    runtime->lean_detail_held = true;
    static SDL_AtomicInt said;
    if (SDL_CompareAndSwapAtomicInt(&said, 0, 1)) {
        (void)fprintf(
            stdout,
            "BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: baked the lean surface detail: %u layers of %u x %u RGBA8, %u "
            "mips each, %llu bytes (%.2f MB), in %.2f ms (shaders, pipeline, array and sampler %.2f ms; the GPU's %u "
            "draws, waited for, %.2f ms); sampled trilinear (said once a process)\n",
            (unsigned)BTBH_GPU_SCENE_LEAN_DETAIL_LAYERS,
            (unsigned)BTBH_GPU_SCENE_LEAN_DETAIL_SIZE,
            (unsigned)BTBH_GPU_SCENE_LEAN_DETAIL_SIZE,
            (unsigned)BTBH_GPU_SCENE_LEAN_DETAIL_LEVELS,
            (unsigned long long)bytes,
            (double)bytes / 1000000.0,
            (double)(done_ticks - started_ticks) / 1000000.0,
            (double)(made_ticks - started_ticks) / 1000000.0,
            (unsigned)(BTBH_GPU_SCENE_LEAN_DETAIL_LAYERS * BTBH_GPU_SCENE_LEAN_DETAIL_LEVELS),
            (double)(done_ticks - made_ticks) / 1000000.0
        );
        (void)fflush(stdout);
    }
    return true;
}

/* RFC 0012's name check: a lifted batch needs production_model_lift.vert (or production_model_detail_table_lift.vert),
   files new in 0.11.0, beside the host's static vertex shader. A missing one fails the present with its path; a
   SPIR-V one must name the heightfield (height_lift_field: SPIR-V keeps its resources' names), so that a file of
   that name that doesn't lift isn't drawn with. Read when a lifted pipeline is made (once per pipeline). */
static bool btbh_gpu_scene_check_lift_shader(
    const char *path,
    BTBHGPUShaderFormat project_format,
    BTBHGPUSceneReport *report
) {
    size_t byte_count = 0u;
    uint8_t *bytes = (uint8_t *)SDL_LoadFile(path, &byte_count);
    char message[sizeof(report->message)];
    if (bytes == NULL || byte_count == 0u) {
        SDL_free(bytes);
        (void)snprintf(
            message,
            sizeof(message),
            "A batch has a height_lift, and its vertex shader is missing (build the shaders from 0.11.0 or later): %s",
            path
        );
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
        return false;
    }
    static const char name[] = "height_lift_field";
    bool named = project_format != BTBH_GPU_SHADER_FORMAT_SPIRV;
    for (size_t offset = 0u; !named && offset + sizeof(name) - 1u <= byte_count; ++offset) {
        named = memcmp(bytes + offset, name, sizeof(name) - 1u) == 0;
    }
    SDL_free(bytes);
    if (!named) {
        (void)snprintf(
            message,
            sizeof(message),
            "A batch has a height_lift, and its vertex shader doesn't read a heightfield (build the shaders from "
            "0.11.0 or later): %s",
            path
        );
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
        return false;
    }
    return true;
}

/* RFC 0013's name check: a lit particle needs production_particle_lit.frag (or its _2d_shadows or _unshadowed
   sibling), files new in 0.11.0, beside the host's fragment shader. A missing one fails the present with its path;
   a SPIR-V one must name the scene's distance (particle_scene_distance), so that a file of that name that isn't the
   lit particle isn't drawn with. Read when its pipeline is made (once per pipeline). */
static bool btbh_gpu_scene_check_particle_shader(
    const char *path,
    BTBHGPUShaderFormat project_format,
    BTBHGPUSceneReport *report
) {
    size_t byte_count = 0u;
    uint8_t *bytes = (uint8_t *)SDL_LoadFile(path, &byte_count);
    char message[sizeof(report->message)];
    if (bytes == NULL || byte_count == 0u) {
        SDL_free(bytes);
        (void)snprintf(
            message,
            sizeof(message),
            "A lit particle's fragment shader is missing (build the shaders from 0.11.0 or later): %s",
            path
        );
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
        return false;
    }
    static const char name[] = "particle_scene_distance";
    bool named = project_format != BTBH_GPU_SHADER_FORMAT_SPIRV;
    for (size_t offset = 0u; !named && offset + sizeof(name) - 1u <= byte_count; ++offset) {
        named = memcmp(bytes + offset, name, sizeof(name) - 1u) == 0;
    }
    SDL_free(bytes);
    if (!named) {
        (void)snprintf(
            message,
            sizeof(message),
            "A lit particle's fragment shader doesn't draw lit particles (build the shaders from 0.11.0 or later): %s",
            path
        );
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
        return false;
    }
    return true;
}

static bool btbh_gpu_scene_ensure_model_pipeline(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    BTBHGPUShaderFormat project_format,
    bool auxiliary_geometry_outputs,
    bool temporal,
    bool radiance_cascades_active,
    bool cascades_fast_unlit,
    bool shadows_active,
    bool omni_shadows_active,
    bool animated,
    const BTBHGPUSceneGeometryBatch *batch,
    bool cover,
    bool volumes,
    /* RFC 0016: a prepassed batch (`batch` its copy with LESS_EQUAL): its opaque pipeline without depth writes, in the
       prepass's set. */
    bool prepassed,
    /* RFC 0022: the frame's BTBHGPUSceneLeanSet (BTBH_GPU_SCENE_LEAN_OFF but in a lean frame). */
    uint32_t lean_set,
    /* RFC 0022 phase 2 (since 0.25.0): the call's post vertex shader, which the lean surface detail's bake draws
       with. */
    const char *post_vertex_shader_path,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneStencilVariant stencil_variant;
    if (!btbh_gpu_scene_stencil_variant(batch, &stencil_variant)) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "Unsupported GPU scene stencil material state"
        );
        return false;
    }
    /* RFC 0022: in a lean frame a batch the lit scene shaders would draw draws with its lean file (not a lit particle,
       an IN_VOLUMES variant or a fast unlit batch). */
    const bool lean =
        lean_set != BTBH_GPU_SCENE_LEAN_OFF &&
        !volumes &&
        !(!animated && btbh_gpu_particle_lit(batch)) &&
        !btbh_gpu_scene_batch_fast_unlit(batch, radiance_cascades_active, cascades_fast_unlit);
    const uint32_t batch_lean_set = lean ? lean_set : (uint32_t)BTBH_GPU_SCENE_LEAN_OFF;
    SDL_GPUGraphicsPipeline **slot = prepassed
        ? btbh_gpu_scene_prepassed_pipeline_slot(
            window->scene_runtime,
            auxiliary_geometry_outputs,
            temporal,
            radiance_cascades_active,
            shadows_active,
            omni_shadows_active,
            batch,
            cover,
            batch_lean_set
        )
        : btbh_gpu_scene_pipeline_slot(
            window->scene_runtime,
            auxiliary_geometry_outputs,
            temporal,
            radiance_cascades_active,
            cascades_fast_unlit,
            shadows_active,
            omni_shadows_active,
            animated,
            batch,
            stencil_variant,
            cover,
            volumes,
            batch_lean_set
        );
    if (slot != NULL && *slot != NULL) {
        return true;
    }
    /* RFC 0022 phase 2 (since 0.25.0): a lean pipeline reads the baked surface detail after the dig mask: the runtime
       takes the device's here, by its first lean pipeline, baking it if the device has none; before the lean sets are
       made, so that a failed bake leaves none. */
    if (lean && !btbh_gpu_scene_lean_detail_bake(window, fragment_shader_path, post_vertex_shader_path, project_format,
            report)) {
        return false;
    }
    if (slot == NULL && lean) {
        /* RFC 0022: the first batch that draws a lean file makes the lean sets. */
        window->scene_runtime->lean_pipelines =
            (BTBHGPUSceneLeanPipelines *)calloc(1u, sizeof(BTBHGPUSceneLeanPipelines));
        if (window->scene_runtime->lean_pipelines == NULL) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_PLATFORM_FAILURE,
                "Could not allocate the lean scene shaders' pipelines"
            );
            return false;
        }
        slot = prepassed
            ? btbh_gpu_scene_prepassed_pipeline_slot(
                window->scene_runtime,
                auxiliary_geometry_outputs,
                temporal,
                radiance_cascades_active,
                shadows_active,
                omni_shadows_active,
                batch,
                cover,
                batch_lean_set
            )
            : btbh_gpu_scene_pipeline_slot(
                window->scene_runtime,
                auxiliary_geometry_outputs,
                temporal,
                radiance_cascades_active,
                cascades_fast_unlit,
                shadows_active,
                omni_shadows_active,
                animated,
                batch,
                stencil_variant,
                cover,
                volumes,
                batch_lean_set
            );
    }
    if (slot == NULL && volumes) {
        /* RFC 0019: the first batch that draws an IN_VOLUMES variant makes their sets. */
        window->scene_runtime->volume_pipelines =
            (BTBHGPUSceneVolumePipelines *)calloc(1u, sizeof(BTBHGPUSceneVolumePipelines));
        if (window->scene_runtime->volume_pipelines == NULL) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_PLATFORM_FAILURE,
                "Could not allocate the IN_VOLUMES variants' pipelines"
            );
            return false;
        }
        slot = btbh_gpu_scene_pipeline_slot(
            window->scene_runtime,
            auxiliary_geometry_outputs,
            temporal,
            radiance_cascades_active,
            cascades_fast_unlit,
            shadows_active,
            omni_shadows_active,
            animated,
            batch,
            stencil_variant,
            cover,
            volumes,
            batch_lean_set
        );
    }
    if (!animated && btbh_gpu_particle_lit(batch)) {
        /* RFC 0013: production_particle_lit.frag (its _2d_shadows or _unshadowed sibling by the frame's shadows),
           beside the host's fragment shader, after the host's static vertex shader. Its textures: the albedo, the
           normal, the scene's distance, the emission, the cascades' atlas, then the sun's (comparison), the fill's
           and the spot's maps and the omni cube as the variant has them; its uniforms the material and the frame's
           block. */
        char particle_path[BTBH_GPU_SCENE_PATH_CAPACITY];
        char filename[128];
        (void)snprintf(
            filename,
            sizeof(filename),
            !shadows_active
                ? (volumes ? "production_particle_lit_unshadowed_volumes.frag.%s" : "production_particle_lit_unshadowed.frag.%s")
                : (omni_shadows_active
                    ? (volumes ? "production_particle_lit_volumes.frag.%s" : "production_particle_lit.frag.%s")
                    : (volumes ? "production_particle_lit_2d_shadows_volumes.frag.%s"
                        : "production_particle_lit_2d_shadows.frag.%s")),
            project_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "metallib" : "spv"
        );
        if (!btbh_gpu_scene_sibling_path(fragment_shader_path, filename, particle_path)) {
            btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, "Lit particle fragment shader path is too long");
            return false;
        }
        if (!btbh_gpu_scene_check_particle_shader(particle_path, project_format, report)) {
            return false;
        }
        return btbh_gpu_scene_create_model_pipeline(
            window,
            vertex_shader_path,
            particle_path,
            project_format,
            false,
            false,
            /* (RFC 0013 phase 2: the shadowed variants' last, the particle transmittance map. RFC 0019: the IN_VOLUMES
               variants' five more, the grid and the fields, and their block.) */
            (!shadows_active ? 5u : (omni_shadows_active ? 10u : 9u)) + (volumes ? 5u : 0u),
            volumes ? 3u : 2u,
            /* Transparent: the pass's own targets, with the auxiliary outputs or without. */
            false,
            temporal,
            batch,
            stencil_variant,
            false,
            slot,
            report
        );
    }
    const bool lifted = !animated && btbh_gpu_height_lift_active(batch);
    if (slot == NULL && cover) {
        /* RFC 0020: the first batch that draws a cover variant makes their sets. */
        window->scene_runtime->cover_pipelines =
            (BTBHGPUSceneCoverPipelines *)calloc(1u, sizeof(BTBHGPUSceneCoverPipelines));
        if (window->scene_runtime->cover_pipelines == NULL) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_PLATFORM_FAILURE,
                "Could not allocate the cover variants' pipelines"
            );
            return false;
        }
        slot = btbh_gpu_scene_pipeline_slot(
            window->scene_runtime,
            auxiliary_geometry_outputs,
            temporal,
            radiance_cascades_active,
            cascades_fast_unlit,
            shadows_active,
            omni_shadows_active,
            animated,
            batch,
            stencil_variant,
            cover,
            volumes,
            batch_lean_set
        );
    }
    if (slot == NULL) {
        /* RFC 0012: the first lifted batch makes the lifted pipelines' sets (only a lifted batch finds none). */
        window->scene_runtime->lift_pipelines =
            (BTBHGPUSceneLiftPipelines *)calloc(1u, sizeof(BTBHGPUSceneLiftPipelines));
        if (window->scene_runtime->lift_pipelines == NULL) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_PLATFORM_FAILURE,
                "Could not allocate the lifted batches' pipelines"
            );
            return false;
        }
        slot = btbh_gpu_scene_pipeline_slot(
            window->scene_runtime,
            auxiliary_geometry_outputs,
            temporal,
            radiance_cascades_active,
            cascades_fast_unlit,
            shadows_active,
            omni_shadows_active,
            animated,
            batch,
            stencil_variant,
            cover,
            volumes,
            batch_lean_set
        );
    }
    const bool fast_unlit = btbh_gpu_scene_batch_fast_unlit(
        batch,
        radiance_cascades_active,
        cascades_fast_unlit
    );
    char variant_fragment_shader_path[
        BTBH_GPU_SCENE_PATH_CAPACITY
    ];
    if (lean
            ? !btbh_gpu_scene_lean_fragment_shader_path(
                fragment_shader_path,
                project_format,
                lean_set,
                variant_fragment_shader_path,
                report
            )
            : !btbh_gpu_scene_variant_fragment_shader_path(
                fragment_shader_path,
                unshadowed_fragment_shader_path,
                project_format,
                shadows_active,
                omni_shadows_active,
                radiance_cascades_active,
                cover,
                variant_fragment_shader_path,
                report
            )) {
        return false;
    }
    const char *selected_fragment_shader_path =
        variant_fragment_shader_path;
    char fast_unlit_fragment_shader_path[
        BTBH_GPU_SCENE_PATH_CAPACITY
    ];
    if (fast_unlit) {
        const char *extension =
            project_format == BTBH_GPU_SHADER_FORMAT_METALLIB
                ? "metallib"
                : "spv";
        char filename[128];
        (void)snprintf(
            filename,
            sizeof(filename),
            volumes ? "production_model_unlit_volumes.frag.%s" : "production_model_unlit.frag.%s",
            extension
        );
        if (!btbh_gpu_scene_sibling_path(
                selected_fragment_shader_path,
                filename,
                fast_unlit_fragment_shader_path
            )) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_INVALID_ARGUMENT,
                "Fast unlit fragment shader path is too long"
            );
            return false;
        }
        selected_fragment_shader_path =
            fast_unlit_fragment_shader_path;
    }
    /* RFC 0009: a static batch with a world-detail table reads its vertices' table index with
       production_model_detail_table.vert, beside the host's production_model.vert; a host without that file
       can't draw a table (the shader load fails with its path). RFC 0012: a lifted static batch draws with
       production_model_lift.vert, or production_model_detail_table_lift.vert with a table, from there too; a host
       without the file can't draw a lift (btbh_gpu_scene_check_lift_shader names it). */
    const char *selected_vertex_shader_path =
        animated ? animated_vertex_shader_path : vertex_shader_path;
    char table_vertex_shader_path[
        BTBH_GPU_SCENE_PATH_CAPACITY
    ];
    if (lifted || (!animated && btbh_gpu_world_detail_table_active(batch))) {
        char filename[128];
        (void)snprintf(
            filename,
            sizeof(filename),
            lifted
                ? (btbh_gpu_world_detail_table_active(batch)
                    ? "production_model_detail_table_lift.vert.%s"
                    : "production_model_lift.vert.%s")
                : "production_model_detail_table.vert.%s",
            project_format == BTBH_GPU_SHADER_FORMAT_METALLIB
                ? "metallib"
                : "spv"
        );
        if (!btbh_gpu_scene_sibling_path(
                vertex_shader_path,
                filename,
                table_vertex_shader_path
            )) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_INVALID_ARGUMENT,
                lifted
                    ? "Lifted vertex shader path is too long"
                    : "World-detail table vertex shader path is too long"
            );
            return false;
        }
        selected_vertex_shader_path = table_vertex_shader_path;
    }
    if (lifted && !btbh_gpu_scene_check_lift_shader(selected_vertex_shader_path, project_format, report)) {
        return false;
    }
    return btbh_gpu_scene_create_model_pipeline(
        window,
        selected_vertex_shader_path,
        selected_fragment_shader_path,
        project_format,
        animated,
        lifted,
        /* Each variant's textures, then an SDF terrain's dig mask (RFC 0007), then the world detail's three
           (RFC 0008) and the world-detail table's array (RFC 0009), then in the shadowed variants the particle
           transmittance map (RFC 0013 phase 2: the full variant's 16th and last); the last five not in the fast unlit
           shader. */
        fast_unlit
            ? (volumes ? 8u : 3u)
            : (lean
                /* (RFC 0022: the lean files' own list, btbh_gpu_scene_lean_sampler_count.) */
                ? btbh_gpu_scene_lean_sampler_count(lean_set)
                : (shadows_active
                    ? (omni_shadows_active ? 16u : 15u)
                    : 10u)),
        /* (RFC 0020: the cover variants' fourth, the cover's block. RFC 0019: the fast unlit IN_VOLUMES variant's five more
           textures, the grid and the fields, and its third block. RFC 0022: the lean files read the material's and the
           dig mask's, not the world-detail table's.) */
        fast_unlit ? (volumes ? 3u : 2u) : (lean ? 2u : (cover ? 4u : 3u)),
        auxiliary_geometry_outputs,
        temporal,
        batch,
        stencil_variant,
        prepassed,
        slot,
        report
    );
}

static bool btbh_gpu_scene_create_shadow_pipelines(
    BTBHGPUWindow *window,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    BTBHGPUShaderFormat project_format,
    BTBHGPUSceneReport *report
) {
    SDL_GPUDevice *device = window->device->gpu;
    const SDL_GPUShaderFormat format =
        btbh_gpu_scene_shader_format(project_format);
    const char *entrypoint =
        project_format == BTBH_GPU_SHADER_FORMAT_METALLIB
            ? "main0"
            : "main";
    SDL_GPUShader *shadow_vertex_shader = btbh_gpu_scene_load_shader(
        device,
        shadow_vertex_shader_path,
        entrypoint,
        format,
        SDL_GPU_SHADERSTAGE_VERTEX,
        1u,
        0u,
        1u,
        report
    );
    if (shadow_vertex_shader == NULL) {
        return false;
    }
    SDL_GPUShader *animated_shadow_vertex_shader =
        btbh_gpu_scene_load_shader(
            device,
            animated_shadow_vertex_shader_path,
            entrypoint,
            format,
            SDL_GPU_SHADERSTAGE_VERTEX,
            2u,
            0u,
            1u,
            report
        );
    if (animated_shadow_vertex_shader == NULL) {
        SDL_ReleaseGPUShader(device, shadow_vertex_shader);
        return false;
    }
    /* Its texture and uniforms are an SDF terrain's dig mask (RFC 0007). */
    SDL_GPUShader *shadow_fragment_shader =
        btbh_gpu_scene_load_shader(
            device,
            shadow_fragment_shader_path,
            entrypoint,
            format,
            SDL_GPU_SHADERSTAGE_FRAGMENT,
            0u,
            1u,
            1u,
            report
        );
    if (shadow_fragment_shader == NULL) {
        SDL_ReleaseGPUShader(
            device,
            animated_shadow_vertex_shader
        );
        SDL_ReleaseGPUShader(device, shadow_vertex_shader);
        return false;
    }
    SDL_GPUShader *fast_shadow_vertex_shader =
        btbh_gpu_scene_load_shader(
            device,
            fast_shadow_vertex_shader_path,
            entrypoint,
            format,
            SDL_GPU_SHADERSTAGE_VERTEX,
            0u,
            0u,
            1u,
            report
        );
    if (fast_shadow_vertex_shader == NULL) {
        SDL_ReleaseGPUShader(device, shadow_fragment_shader);
        SDL_ReleaseGPUShader(device, animated_shadow_vertex_shader);
        SDL_ReleaseGPUShader(device, shadow_vertex_shader);
        return false;
    }
    SDL_GPUShader *fast_shadow_fragment_shader =
        btbh_gpu_scene_load_shader(
            device,
            fast_shadow_fragment_shader_path,
            entrypoint,
            format,
            SDL_GPU_SHADERSTAGE_FRAGMENT,
            0u,
            0u,
            0u,
            report
        );
    if (fast_shadow_fragment_shader == NULL) {
        SDL_ReleaseGPUShader(device, fast_shadow_vertex_shader);
        SDL_ReleaseGPUShader(device, shadow_fragment_shader);
        SDL_ReleaseGPUShader(device, animated_shadow_vertex_shader);
        SDL_ReleaseGPUShader(device, shadow_vertex_shader);
        return false;
    }
    SDL_GPUVertexBufferDescription vertex_buffers[2];
    SDL_GPUVertexAttribute shadow_attributes[3];
    SDL_GPUVertexAttribute fast_shadow_attributes[5];
    SDL_GPUGraphicsPipelineCreateInfo info;
    SDL_zeroa(vertex_buffers);
    SDL_zeroa(shadow_attributes);
    SDL_zeroa(fast_shadow_attributes);
    SDL_zero(info);
    vertex_buffers[0].slot = 0u;
    vertex_buffers[0].pitch = BTBH_GPU_MODEL_VERTEX_STRIDE;
    vertex_buffers[0].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vertex_buffers[0].instance_step_rate = 0u;
    vertex_buffers[1].slot = 1u;
    vertex_buffers[1].pitch = BTBH_GPU_SCENE_INSTANCE_STRIDE;
    vertex_buffers[1].input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;
    vertex_buffers[1].instance_step_rate = 0u;
    shadow_attributes[0].location = 0u;
    shadow_attributes[0].buffer_slot = 0u;
    shadow_attributes[0].format =
        SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    shadow_attributes[0].offset = 0u;
    shadow_attributes[1].location = 2u;
    shadow_attributes[1].buffer_slot = 0u;
    shadow_attributes[1].format =
        SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
    shadow_attributes[1].offset = BTBH_GPU_MODEL_JOINTS_OFFSET;
    shadow_attributes[2].location = 3u;
    shadow_attributes[2].buffer_slot = 0u;
    shadow_attributes[2].format =
        SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
    shadow_attributes[2].offset = BTBH_GPU_MODEL_WEIGHTS_OFFSET;
    fast_shadow_attributes[0] = shadow_attributes[0];
    for (uint32_t column = 0u; column < 4u; ++column) {
        fast_shadow_attributes[column + 1u].location = column + 1u;
        fast_shadow_attributes[column + 1u].buffer_slot = 1u;
        fast_shadow_attributes[column + 1u].format =
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
        fast_shadow_attributes[column + 1u].offset =
            column * 4u * sizeof(float);
    }
    info.vertex_shader = shadow_vertex_shader;
    info.fragment_shader = shadow_fragment_shader;
    info.vertex_input_state.vertex_buffer_descriptions = vertex_buffers;
    info.vertex_input_state.num_vertex_buffers = 1u;
    info.vertex_input_state.vertex_attributes = shadow_attributes;
    info.vertex_input_state.num_vertex_attributes = 1u;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.front_face =
        SDL_GPU_FRONTFACE_CLOCKWISE;
    info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    info.depth_stencil_state.enable_depth_test = true;
    info.depth_stencil_state.enable_depth_write = true;
    info.target_info.num_color_targets = 0u;
    info.target_info.depth_stencil_format =
        SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    info.target_info.has_depth_stencil_target = true;
    for (uint32_t cull_index = 0u;
         cull_index < BTBH_GPU_SCENE_CULL_COUNT;
         ++cull_index) {
        info.rasterizer_state.cull_mode =
            btbh_gpu_scene_cull_mode((BTBHGPUSceneCullMode)cull_index);
        info.vertex_shader = shadow_vertex_shader;
        info.fragment_shader = shadow_fragment_shader;
        info.vertex_input_state.num_vertex_attributes = 1u;
        window->scene_runtime->shadow_pipelines[cull_index] =
            btbh_gpu_create_graphics_pipeline(device, &info);
        info.fragment_shader = fast_shadow_fragment_shader;
        window->scene_runtime
            ->non_discard_shadow_pipelines[cull_index] =
                btbh_gpu_create_graphics_pipeline(device, &info);
        info.vertex_shader = fast_shadow_vertex_shader;
        info.vertex_input_state.num_vertex_buffers = 2u;
        info.vertex_input_state.vertex_attributes =
            fast_shadow_attributes;
        info.vertex_input_state.num_vertex_attributes = 5u;
        window->scene_runtime->fast_shadow_pipelines[cull_index] =
            btbh_gpu_create_graphics_pipeline(device, &info);
        info.vertex_shader = animated_shadow_vertex_shader;
        info.fragment_shader = shadow_fragment_shader;
        info.vertex_input_state.num_vertex_buffers = 1u;
        info.vertex_input_state.vertex_attributes = shadow_attributes;
        info.vertex_input_state.num_vertex_attributes = 3u;
        window->scene_runtime
            ->animated_shadow_pipelines[cull_index] =
                btbh_gpu_create_graphics_pipeline(device, &info);
        info.fragment_shader = fast_shadow_fragment_shader;
        window->scene_runtime
            ->animated_non_discard_shadow_pipelines[cull_index] =
                btbh_gpu_create_graphics_pipeline(device, &info);
        if (
            window->scene_runtime->shadow_pipelines[cull_index] == NULL ||
            window->scene_runtime
                ->fast_shadow_pipelines[cull_index] == NULL ||
            window->scene_runtime
                ->non_discard_shadow_pipelines[cull_index] == NULL ||
            window->scene_runtime
                ->animated_shadow_pipelines[cull_index] == NULL ||
            window->scene_runtime
                ->animated_non_discard_shadow_pipelines[cull_index] ==
                    NULL
        ) {
            SDL_ReleaseGPUShader(
                device,
                fast_shadow_fragment_shader
            );
            SDL_ReleaseGPUShader(device, fast_shadow_vertex_shader);
            SDL_ReleaseGPUShader(
                device,
                animated_shadow_vertex_shader
            );
            SDL_ReleaseGPUShader(device, shadow_vertex_shader);
            SDL_ReleaseGPUShader(device, shadow_fragment_shader);
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_DEVICE_FAILURE,
                SDL_GetError()
            );
            return false;
        }
    }
    SDL_ReleaseGPUShader(device, fast_shadow_fragment_shader);
    SDL_ReleaseGPUShader(device, fast_shadow_vertex_shader);
    SDL_ReleaseGPUShader(device, animated_shadow_vertex_shader);
    SDL_ReleaseGPUShader(device, shadow_vertex_shader);
    SDL_ReleaseGPUShader(device, shadow_fragment_shader);
    return true;
}

static bool btbh_gpu_scene_ensure_runtime(
    BTBHGPUWindow *window,
    BTBHGPUSceneReport *report
) {
    if (window->scene_runtime != NULL) {
        return true;
    }
    window->scene_runtime = (BTBHGPUSceneRuntime *)calloc(
        1u,
        sizeof(BTBHGPUSceneRuntime)
    );
    if (window->scene_runtime == NULL) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_PLATFORM_FAILURE,
            "Could not allocate the GPU scene runtime"
        );
        return false;
    }
    btbh_gpu_radiance_cascades_runtime_initialize(
        &window->scene_runtime->radiance_cascades
    );
    SDL_GPUDevice *device = window->device->gpu;
    const SDL_GPUTextureUsageFlags depth_usage =
        SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET |
        SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (SDL_GPUTextureSupportsFormat(
            device,
            SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT,
            SDL_GPU_TEXTURETYPE_2D,
            depth_usage
        )) {
        window->scene_runtime->depth_format =
            SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT;
    } else if (SDL_GPUTextureSupportsFormat(
            device,
            SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT,
            SDL_GPU_TEXTURETYPE_2D,
            depth_usage
        )) {
        window->scene_runtime->depth_format =
            SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;
    } else {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_MISSING_CAPABILITY,
            "GPU scene requires a depth-stencil texture format"
        );
        btbh_gpu_window_release_scene(window);
        return false;
    }
    const SDL_GPUTextureUsageFlags scene_color_usage =
        SDL_GPU_TEXTUREUSAGE_COLOR_TARGET |
        SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (SDL_GPUTextureSupportsFormat(
            device,
            SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
            SDL_GPU_TEXTURETYPE_2D,
            scene_color_usage
        )) {
        window->scene_runtime->scene_color_format =
            SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    } else {
        window->scene_runtime->scene_color_format =
            SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    }
    const uint8_t white_pixel[4] = {255u, 255u, 255u, 255u};
    BTBHGPUTextureReport texture_report;
    window->scene_runtime->fallback_texture =
        btbh_gpu_window_texture_create_rgba8(
            window,
            white_pixel,
            1u,
            1u,
            BTBH_GPU_TEXTURE_FILTER_NEAREST,
            BTBH_GPU_TEXTURE_WRAP_CLAMP,
            &texture_report
        );
    if (window->scene_runtime->fallback_texture == NULL) {
        btbh_gpu_scene_error(
            report,
            texture_report.result,
            texture_report.message
        );
        btbh_gpu_window_release_scene(window);
        return false;
    }
    const uint8_t normal_pixel[4] = {127u, 127u, 255u, 0u};
    window->scene_runtime->normal_fallback_texture =
        btbh_gpu_window_texture_create_rgba8(
            window,
            normal_pixel,
            1u,
            1u,
            BTBH_GPU_TEXTURE_FILTER_NEAREST,
            BTBH_GPU_TEXTURE_WRAP_CLAMP,
            &texture_report
        );
    if (window->scene_runtime->normal_fallback_texture == NULL) {
        btbh_gpu_scene_error(
            report,
            texture_report.result,
            texture_report.message
        );
        btbh_gpu_window_release_scene(window);
        return false;
    }
    const uint8_t *const fallback_layers[1] = { white_pixel };
    window->scene_runtime->fallback_array_texture =
        btbh_gpu_window_texture_array_create_rgba8_ex(
            window,
            fallback_layers,
            1u,
            1u,
            1u,
            0u,
            BTBH_GPU_TEXTURE_FILTER_NEAREST,
            BTBH_GPU_TEXTURE_WRAP_CLAMP,
            BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
            &texture_report
        );
    if (window->scene_runtime->fallback_array_texture == NULL) {
        btbh_gpu_scene_error(
            report,
            texture_report.result,
            texture_report.message
        );
        btbh_gpu_window_release_scene(window);
        return false;
    }
    SDL_GPUSamplerCreateInfo sampler_info;
    SDL_zero(sampler_info);
    sampler_info.min_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mag_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampler_info.address_mode_u =
        SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_v =
        SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_w =
        SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    window->scene_runtime->scene_color_sampler =
        SDL_CreateGPUSampler(device, &sampler_info);
    if (window->scene_runtime->scene_color_sampler == NULL) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        btbh_gpu_window_release_scene(window);
        return false;
    }
    return true;
}

static bool btbh_gpu_scene_ensure_shadow_resources(
    BTBHGPUWindow *window,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    SDL_GPUDevice *device = window->device->gpu;
    /* The primary directional map's size: as set (btbh_gpu_window_scene_set_directional_shadow_size), made
       anew when that changes. */
    const uint32_t primary_width =
        window->scene_directional_shadow_size[0] != 0u
            ? window->scene_directional_shadow_size[0]
            : BTBH_GPU_PRIMARY_DIRECTIONAL_SHADOW_MAP_SIZE;
    const uint32_t primary_height =
        window->scene_directional_shadow_size[1] != 0u
            ? window->scene_directional_shadow_size[1]
            : BTBH_GPU_PRIMARY_DIRECTIONAL_SHADOW_MAP_SIZE;
    if (runtime->directional_shadow_textures[0] != NULL &&
        (runtime->directional_shadow_width != primary_width ||
         runtime->directional_shadow_height != primary_height)) {
        SDL_ReleaseGPUTexture(
            device,
            runtime->directional_shadow_textures[0]
        );
        runtime->directional_shadow_textures[0] = NULL;
        runtime->retained_shadow_ready[0] = 0u;
    }
    if (btbh_gpu_scene_shadow_resources_ready(runtime)) {
        return true;
    }
    if (runtime->shadow_pipelines[0] == NULL &&
        !btbh_gpu_scene_create_shadow_pipelines(
            window,
            fast_shadow_vertex_shader_path,
            fast_shadow_fragment_shader_path,
            shadow_vertex_shader_path,
            animated_shadow_vertex_shader_path,
            shadow_fragment_shader_path,
            shader_format,
            report
        )) {
        btbh_gpu_window_release_scene(window);
        return false;
    }

    SDL_GPUTextureCreateInfo shadow_info;
    SDL_zero(shadow_info);
    shadow_info.type = SDL_GPU_TEXTURETYPE_2D;
    shadow_info.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    shadow_info.usage =
        SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET |
        SDL_GPU_TEXTUREUSAGE_SAMPLER;
    shadow_info.layer_count_or_depth = 1u;
    shadow_info.num_levels = 1u;
    shadow_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    const uint32_t shadow_map_widths[3] = {
        primary_width,
        BTBH_GPU_DIRECTIONAL_SHADOW_MAP_SIZE,
        BTBH_GPU_SPOT_SHADOW_MAP_SIZE
    };
    const uint32_t shadow_map_heights[3] = {
        primary_height,
        BTBH_GPU_DIRECTIONAL_SHADOW_MAP_SIZE,
        BTBH_GPU_SPOT_SHADOW_MAP_SIZE
    };
    for (uint32_t index = 0u; index < 3u; ++index) {
        if (runtime->directional_shadow_textures[index] != NULL) {
            continue;
        }
        shadow_info.width = shadow_map_widths[index];
        shadow_info.height = shadow_map_heights[index];
        runtime->directional_shadow_textures[index] =
            SDL_CreateGPUTexture(device, &shadow_info);
        if (runtime->directional_shadow_textures[index] == NULL) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_DEVICE_FAILURE,
                SDL_GetError()
            );
            btbh_gpu_window_release_scene(window);
            return false;
        }
    }
    runtime->directional_shadow_width = primary_width;
    runtime->directional_shadow_height = primary_height;
    SDL_GPUSamplerCreateInfo sampler_info;
    SDL_zero(sampler_info);
    sampler_info.min_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mag_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mipmap_mode =
        SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampler_info.address_mode_u =
        SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_v =
        SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_w =
        SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    if (runtime->directional_shadow_sampler == NULL) {
        runtime->directional_shadow_sampler =
            SDL_CreateGPUSampler(device, &sampler_info);
    }
    /* The same with a comparison: a tap passes where its depth is at most the stored one (lit), the
       four texels round it compared and filtered. */
    sampler_info.enable_compare = true;
    sampler_info.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    if (runtime->directional_shadow_compare_sampler == NULL) {
        runtime->directional_shadow_compare_sampler =
            SDL_CreateGPUSampler(device, &sampler_info);
    }
    if (runtime->directional_shadow_sampler == NULL ||
        runtime->directional_shadow_compare_sampler == NULL) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        btbh_gpu_window_release_scene(window);
        return false;
    }
    return true;
}

static bool btbh_gpu_scene_ensure_omni_shadow_texture(
    BTBHGPUWindow *window
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (runtime->omni_shadow_texture != NULL) {
        return true;
    }
    if (runtime->omni_shadow_unavailable != 0u) {
        return false;
    }

    SDL_GPUDevice *device = window->device->gpu;
    const SDL_GPUTextureUsageFlags usage =
        SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET |
        SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (!SDL_GPUTextureSupportsFormat(
            device,
            SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
            SDL_GPU_TEXTURETYPE_CUBE,
            usage
        )) {
        runtime->omni_shadow_unavailable = 1u;
        SDL_LogWarn(
            SDL_LOG_CATEGORY_RENDER,
            "Omni shadows disabled: sampled D32 cube textures are "
            "unavailable"
        );
        return false;
    }

    SDL_GPUTextureCreateInfo shadow_info;
    SDL_zero(shadow_info);
    shadow_info.type = SDL_GPU_TEXTURETYPE_CUBE;
    shadow_info.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    shadow_info.usage = usage;
    shadow_info.width = BTBH_GPU_OMNI_SHADOW_MAP_SIZE;
    shadow_info.height = BTBH_GPU_OMNI_SHADOW_MAP_SIZE;
    shadow_info.layer_count_or_depth = BTBH_GPU_OMNI_SHADOW_FACE_COUNT;
    shadow_info.num_levels = 1u;
    shadow_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    runtime->omni_shadow_texture =
        SDL_CreateGPUTexture(device, &shadow_info);
    if (runtime->omni_shadow_texture == NULL) {
        runtime->omni_shadow_unavailable = 1u;
        SDL_LogWarn(
            SDL_LOG_CATEGORY_RENDER,
            "Omni shadows disabled: %s",
            SDL_GetError()
        );
        return false;
    }
    return true;
}

static bool btbh_gpu_scene_ensure_depth(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    SDL_GPUDevice *device = window->device->gpu;
    if (runtime->depth_texture != NULL &&
        runtime->depth_width == width &&
        runtime->depth_height == height) {
        return true;
    }
    if (runtime->depth_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->depth_texture);
        runtime->depth_texture = NULL;
    }
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = runtime->depth_format;
    info.usage =
        SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET |
        SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1u;
    info.num_levels = 1u;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    runtime->depth_texture = SDL_CreateGPUTexture(device, &info);
    if (runtime->depth_texture == NULL) {
        runtime->depth_width = 0u;
        runtime->depth_height = 0u;
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    runtime->depth_width = width;
    runtime->depth_height = height;
    return true;
}

static bool btbh_gpu_scene_ensure_color(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    SDL_GPUDevice *device = window->device->gpu;
    if (runtime->scene_color_texture != NULL &&
        runtime->ambient_texture != NULL &&
        runtime->ambient_specular_texture != NULL &&
        runtime->normal_texture != NULL &&
        runtime->emission_texture != NULL &&
        runtime->ssao_texture != NULL &&
        runtime->ssao_denoised_texture != NULL &&
        runtime->scene_color_width == width &&
        runtime->scene_color_height == height) {
        return true;
    }
    if (runtime->scene_color_texture != NULL) {
        SDL_ReleaseGPUTexture(
            device,
            runtime->scene_color_texture
        );
        runtime->scene_color_texture = NULL;
    }
    if (runtime->ambient_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->ambient_texture);
        runtime->ambient_texture = NULL;
    }
    if (runtime->ambient_specular_texture != NULL) {
        SDL_ReleaseGPUTexture(
            device,
            runtime->ambient_specular_texture
        );
        runtime->ambient_specular_texture = NULL;
    }
    if (runtime->normal_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->normal_texture);
        runtime->normal_texture = NULL;
    }
    if (runtime->emission_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->emission_texture);
        runtime->emission_texture = NULL;
    }
    if (runtime->ssao_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->ssao_texture);
        runtime->ssao_texture = NULL;
    }
    if (runtime->ssao_denoised_texture != NULL) {
        SDL_ReleaseGPUTexture(
            device,
            runtime->ssao_denoised_texture
        );
        runtime->ssao_denoised_texture = NULL;
    }
    /* (RFC 0021 phase 2, since 0.22.0: the SSAO resolve's output is made apart, btbh_gpu_scene_ensure_ssao_resolved,
       but goes with the targets at a new size as before.) */
    if (runtime->ssao_resolved_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->ssao_resolved_texture);
        runtime->ssao_resolved_texture = NULL;
    }
    runtime->ssao_resolved_width = 0u;
    runtime->ssao_resolved_height = 0u;
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = runtime->scene_color_format;
    info.usage =
        SDL_GPU_TEXTUREUSAGE_COLOR_TARGET |
        SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1u;
    info.num_levels = 1u;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    runtime->scene_color_texture =
        SDL_CreateGPUTexture(device, &info);
    if (runtime->scene_color_texture == NULL) {
        runtime->scene_color_width = 0u;
        runtime->scene_color_height = 0u;
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    runtime->ambient_texture = SDL_CreateGPUTexture(device, &info);
    if (runtime->ambient_texture == NULL) {
        SDL_ReleaseGPUTexture(device, runtime->scene_color_texture);
        runtime->scene_color_texture = NULL;
        runtime->scene_color_width = 0u;
        runtime->scene_color_height = 0u;
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    runtime->ambient_specular_texture =
        SDL_CreateGPUTexture(device, &info);
    if (runtime->ambient_specular_texture == NULL) {
        SDL_ReleaseGPUTexture(device, runtime->ambient_texture);
        SDL_ReleaseGPUTexture(device, runtime->scene_color_texture);
        runtime->ambient_texture = NULL;
        runtime->scene_color_texture = NULL;
        runtime->scene_color_width = 0u;
        runtime->scene_color_height = 0u;
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    runtime->normal_texture = SDL_CreateGPUTexture(device, &info);
    if (runtime->normal_texture == NULL) {
        SDL_ReleaseGPUTexture(
            device,
            runtime->ambient_specular_texture
        );
        SDL_ReleaseGPUTexture(device, runtime->ambient_texture);
        SDL_ReleaseGPUTexture(device, runtime->scene_color_texture);
        runtime->ambient_specular_texture = NULL;
        runtime->ambient_texture = NULL;
        runtime->scene_color_texture = NULL;
        runtime->scene_color_width = 0u;
        runtime->scene_color_height = 0u;
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    info.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
    info.width = (width + 1u) / 2u;
    info.height = (height + 1u) / 2u;
    runtime->ssao_texture = SDL_CreateGPUTexture(device, &info);
    if (runtime->ssao_texture == NULL) {
        SDL_ReleaseGPUTexture(device, runtime->normal_texture);
        SDL_ReleaseGPUTexture(
            device,
            runtime->ambient_specular_texture
        );
        SDL_ReleaseGPUTexture(device, runtime->ambient_texture);
        SDL_ReleaseGPUTexture(device, runtime->scene_color_texture);
        runtime->normal_texture = NULL;
        runtime->ambient_specular_texture = NULL;
        runtime->ambient_texture = NULL;
        runtime->scene_color_texture = NULL;
        runtime->scene_color_width = 0u;
        runtime->scene_color_height = 0u;
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    runtime->ssao_denoised_texture =
        SDL_CreateGPUTexture(device, &info);
    if (runtime->ssao_denoised_texture == NULL) {
        SDL_ReleaseGPUTexture(device, runtime->ssao_texture);
        SDL_ReleaseGPUTexture(device, runtime->normal_texture);
        SDL_ReleaseGPUTexture(
            device,
            runtime->ambient_specular_texture
        );
        SDL_ReleaseGPUTexture(device, runtime->ambient_texture);
        SDL_ReleaseGPUTexture(device, runtime->scene_color_texture);
        runtime->ssao_texture = NULL;
        runtime->normal_texture = NULL;
        runtime->ambient_specular_texture = NULL;
        runtime->ambient_texture = NULL;
        runtime->scene_color_texture = NULL;
        runtime->scene_color_width = 0u;
        runtime->scene_color_height = 0u;
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    info.format = runtime->scene_color_format;
    info.width = width;
    info.height = height;
    runtime->emission_texture = SDL_CreateGPUTexture(device, &info);
    if (runtime->emission_texture == NULL) {
        SDL_ReleaseGPUTexture(device, runtime->ssao_denoised_texture);
        SDL_ReleaseGPUTexture(device, runtime->ssao_texture);
        SDL_ReleaseGPUTexture(device, runtime->normal_texture);
        SDL_ReleaseGPUTexture(device, runtime->ambient_specular_texture);
        SDL_ReleaseGPUTexture(device, runtime->ambient_texture);
        SDL_ReleaseGPUTexture(device, runtime->scene_color_texture);
        runtime->ssao_denoised_texture = NULL;
        runtime->ssao_texture = NULL;
        runtime->normal_texture = NULL;
        runtime->ambient_specular_texture = NULL;
        runtime->ambient_texture = NULL;
        runtime->scene_color_texture = NULL;
        runtime->scene_color_width = 0u;
        runtime->scene_color_height = 0u;
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    runtime->scene_color_width = width;
    runtime->scene_color_height = height;
    return true;
}

/* RFC 0021 phase 2 (since 0.22.0): the SSAO resolve's output (the scene's colour format at the render size), made where
   missing at the frame's size. Its frames' targets used to make it with the scene's colour; since 0.22.0 a frame whose
   reflections are traced at half size without the occlusion (nothing writes it) doesn't make it (29.5 MB at a 2560 x 1440
   render), and every other frame makes it where the targets did (its runtime's first frame, a new render size), so a
   frame without the half flag makes it when it did. Once made it is kept, as the targets are. */
static bool btbh_gpu_scene_ensure_ssao_resolved(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (runtime->ssao_resolved_texture != NULL &&
        runtime->ssao_resolved_width == width &&
        runtime->ssao_resolved_height == height) {
        return true;
    }
    SDL_GPUDevice *device = window->device->gpu;
    if (runtime->ssao_resolved_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->ssao_resolved_texture);
        runtime->ssao_resolved_texture = NULL;
    }
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = runtime->scene_color_format;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1u;
    info.num_levels = 1u;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    runtime->ssao_resolved_texture = SDL_CreateGPUTexture(device, &info);
    if (runtime->ssao_resolved_texture == NULL) {
        runtime->ssao_resolved_width = 0u;
        runtime->ssao_resolved_height = 0u;
        btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
        return false;
    }
    runtime->ssao_resolved_width = width;
    runtime->ssao_resolved_height = height;
    return true;
}

/* The opaque pass's motion vectors (RG16F, UV units) and the transparent pass's reactive mask (R8),
   at the render size, while the temporal upscaler runs. */
static bool btbh_gpu_scene_ensure_temporal_targets(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    SDL_GPUDevice *device = window->device->gpu;
    if (runtime->velocity_texture != NULL &&
        runtime->reactive_texture != NULL &&
        runtime->temporal_target_width == width &&
        runtime->temporal_target_height == height) {
        return true;
    }
    if (runtime->velocity_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->velocity_texture);
        runtime->velocity_texture = NULL;
    }
    if (runtime->reactive_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->reactive_texture);
        runtime->reactive_texture = NULL;
    }
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
    info.usage =
        SDL_GPU_TEXTUREUSAGE_COLOR_TARGET |
        SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1u;
    info.num_levels = 1u;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    runtime->velocity_texture = SDL_CreateGPUTexture(device, &info);
    info.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
    runtime->reactive_texture = SDL_CreateGPUTexture(device, &info);
    if (runtime->velocity_texture == NULL ||
        runtime->reactive_texture == NULL) {
        if (runtime->velocity_texture != NULL) {
            SDL_ReleaseGPUTexture(device, runtime->velocity_texture);
            runtime->velocity_texture = NULL;
        }
        if (runtime->reactive_texture != NULL) {
            SDL_ReleaseGPUTexture(device, runtime->reactive_texture);
            runtime->reactive_texture = NULL;
        }
        runtime->temporal_target_width = 0u;
        runtime->temporal_target_height = 0u;
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    runtime->temporal_target_width = width;
    runtime->temporal_target_height = height;
    return true;
}

static SDL_GPUTexture *btbh_gpu_scene_create_smaa_target(
    SDL_GPUDevice *device,
    uint32_t width,
    uint32_t height,
    SDL_GPUTextureFormat format
) {
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage =
        SDL_GPU_TEXTUREUSAGE_COLOR_TARGET |
        SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1u;
    info.num_levels = 1u;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    return SDL_CreateGPUTexture(device, &info);
}

static bool btbh_gpu_scene_ensure_upscaled_color_target(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    bool sharpened,
    SDL_GPUTextureFormat swapchain_format,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    SDL_GPUDevice *device = window->device->gpu;
    if (runtime->upscaled_color_texture != NULL &&
        runtime->upscale_width == width &&
        runtime->upscale_height == height &&
        (!sharpened || runtime->sharpened_color_texture != NULL)) {
        return true;
    }
    if (runtime->upscaled_color_texture != NULL) {
        SDL_ReleaseGPUTexture(
            device,
            runtime->upscaled_color_texture
        );
        runtime->upscaled_color_texture = NULL;
    }
    if (runtime->sharpened_color_texture != NULL) {
        SDL_ReleaseGPUTexture(
            device,
            runtime->sharpened_color_texture
        );
        runtime->sharpened_color_texture = NULL;
    }
    if (sharpened) {
        runtime->sharpened_color_texture =
            btbh_gpu_scene_create_smaa_target(
                device,
                width,
                height,
                swapchain_format
            );
        if (runtime->sharpened_color_texture == NULL) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_DEVICE_FAILURE,
                SDL_GetError()
            );
            return false;
        }
    }
    runtime->upscale_width = 0u;
    runtime->upscale_height = 0u;
    runtime->upscaled_color_texture =
        btbh_gpu_scene_create_smaa_target(
            device,
            width,
            height,
            swapchain_format
        );
    if (runtime->upscaled_color_texture == NULL) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    runtime->upscale_width = width;
    runtime->upscale_height = height;
    return true;
}

static bool btbh_gpu_scene_ensure_anti_aliasing_targets(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    bool post_color_enabled,
    bool smaa_enabled,
    SDL_GPUTextureFormat swapchain_format,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    SDL_GPUDevice *device = window->device->gpu;
    if (runtime->final_color_texture != NULL &&
        runtime->post_ping_texture != NULL &&
        runtime->post_pong_texture != NULL &&
        runtime->smaa_width == width &&
        runtime->smaa_height == height &&
        (!post_color_enabled ||
         runtime->post_color_texture != NULL) &&
        (!smaa_enabled ||
         (runtime->smaa_edges_texture != NULL &&
          runtime->smaa_weights_texture != NULL))) {
        return true;
    }
    if (runtime->smaa_width != width ||
        runtime->smaa_height != height) {
        if (runtime->final_color_texture != NULL) {
            SDL_ReleaseGPUTexture(device, runtime->final_color_texture);
            runtime->final_color_texture = NULL;
        }
        if (runtime->post_color_texture != NULL) {
            SDL_ReleaseGPUTexture(device, runtime->post_color_texture);
            runtime->post_color_texture = NULL;
        }
        if (runtime->post_ping_texture != NULL) {
            SDL_ReleaseGPUTexture(device, runtime->post_ping_texture);
            runtime->post_ping_texture = NULL;
        }
        if (runtime->post_pong_texture != NULL) {
            SDL_ReleaseGPUTexture(device, runtime->post_pong_texture);
            runtime->post_pong_texture = NULL;
        }
        if (runtime->smaa_edges_texture != NULL) {
            SDL_ReleaseGPUTexture(device, runtime->smaa_edges_texture);
            runtime->smaa_edges_texture = NULL;
        }
        if (runtime->smaa_weights_texture != NULL) {
            SDL_ReleaseGPUTexture(device, runtime->smaa_weights_texture);
            runtime->smaa_weights_texture = NULL;
        }
    }
    if (runtime->final_color_texture == NULL) {
        runtime->final_color_texture =
            btbh_gpu_scene_create_smaa_target(
                device,
                width,
                height,
                swapchain_format
            );
    }
    if (runtime->post_ping_texture == NULL) {
        runtime->post_ping_texture = btbh_gpu_scene_create_smaa_target(
            device,
            width,
            height,
            SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT
        );
    }
    if (runtime->post_pong_texture == NULL) {
        runtime->post_pong_texture = btbh_gpu_scene_create_smaa_target(
            device,
            width,
            height,
            SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT
        );
    }
    if (post_color_enabled &&
        runtime->post_color_texture == NULL) {
        runtime->post_color_texture = btbh_gpu_scene_create_smaa_target(
            device,
            width,
            height,
            swapchain_format
        );
    }
    if (smaa_enabled && runtime->smaa_edges_texture == NULL) {
        runtime->smaa_edges_texture = btbh_gpu_scene_create_smaa_target(
            device,
            width,
            height,
            SDL_GPU_TEXTUREFORMAT_R8G8_UNORM
        );
    }
    if (smaa_enabled && runtime->smaa_weights_texture == NULL) {
        runtime->smaa_weights_texture = btbh_gpu_scene_create_smaa_target(
            device,
            width,
            height,
            SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM
        );
    }
    if (runtime->final_color_texture == NULL ||
        runtime->post_ping_texture == NULL ||
        runtime->post_pong_texture == NULL ||
        (post_color_enabled &&
         runtime->post_color_texture == NULL) ||
        (smaa_enabled &&
         (runtime->smaa_edges_texture == NULL ||
          runtime->smaa_weights_texture == NULL))) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return false;
    }
    runtime->smaa_width = width;
    runtime->smaa_height = height;
    return true;
}

static void btbh_gpu_scene_release_bloom_targets(
    SDL_GPUDevice *device,
    BTBHGPUSceneRuntime *runtime
) {
    for (uint32_t level = 0u; level < BTBH_GPU_SCENE_BLOOM_LEVELS; ++level) {
        if (runtime->bloom_down_textures[level] != NULL) {
            SDL_ReleaseGPUTexture(device, runtime->bloom_down_textures[level]);
            runtime->bloom_down_textures[level] = NULL;
        }
        if (runtime->bloom_up_textures[level] != NULL) {
            SDL_ReleaseGPUTexture(device, runtime->bloom_up_textures[level]);
            runtime->bloom_up_textures[level] = NULL;
        }
        runtime->bloom_level_width[level] = 0u;
        runtime->bloom_level_height[level] = 0u;
    }
    runtime->bloom_width = 0u;
    runtime->bloom_height = 0u;
}

/* Allocated only on a render size change, never per frame. */
static bool btbh_gpu_scene_ensure_bloom_targets(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    SDL_GPUDevice *device = window->device->gpu;
    if (runtime->bloom_down_textures[0] != NULL &&
        runtime->bloom_width == width &&
        runtime->bloom_height == height) {
        return true;
    }
    btbh_gpu_scene_release_bloom_targets(device, runtime);
    uint32_t level_width = width > 1u ? width / 2u : 1u;
    uint32_t level_height = height > 1u ? height / 2u : 1u;
    for (uint32_t level = 0u; level < BTBH_GPU_SCENE_BLOOM_LEVELS; ++level) {
        runtime->bloom_level_width[level] = level_width;
        runtime->bloom_level_height[level] = level_height;
        runtime->bloom_down_textures[level] = btbh_gpu_scene_create_smaa_target(
            device,
            level_width,
            level_height,
            SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT
        );
        if (level + 1u < BTBH_GPU_SCENE_BLOOM_LEVELS) {
            runtime->bloom_up_textures[level] = btbh_gpu_scene_create_smaa_target(
                device,
                level_width,
                level_height,
                SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT
            );
        }
        if (runtime->bloom_down_textures[level] == NULL ||
            (level + 1u < BTBH_GPU_SCENE_BLOOM_LEVELS &&
             runtime->bloom_up_textures[level] == NULL)) {
            btbh_gpu_scene_release_bloom_targets(device, runtime);
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_DEVICE_FAILURE,
                SDL_GetError()
            );
            return false;
        }
        level_width = level_width > 1u ? level_width / 2u : 1u;
        level_height = level_height > 1u ? level_height / 2u : 1u;
    }
    runtime->bloom_width = width;
    runtime->bloom_height = height;
    return true;
}

static uint32_t btbh_gpu_scene_buffer_capacity(
    uint32_t required
) {
    uint32_t capacity = 256u;
    while (capacity < required && capacity <= UINT32_MAX / 2u) {
        capacity *= 2u;
    }
    return capacity >= required ? capacity : required;
}

static bool btbh_gpu_scene_ensure_upload_buffers(
    BTBHGPUWindow *window,
    uint32_t instance_bytes,
    uint32_t bone_bytes,
    uint32_t transfer_bytes
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    SDL_GPUDevice *device = window->device->gpu;
    SDL_GPUBufferCreateInfo buffer_info;
    SDL_GPUTransferBufferCreateInfo transfer_info;
    SDL_zero(buffer_info);
    SDL_zero(transfer_info);
    buffer_info.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
    if (
        instance_bytes > 0u &&
        (runtime->instance_buffer == NULL ||
         runtime->instance_vertex_buffer == NULL ||
         runtime->instance_capacity < instance_bytes)
    ) {
        if (runtime->instance_buffer != NULL) {
            SDL_ReleaseGPUBuffer(device, runtime->instance_buffer);
        }
        if (runtime->instance_vertex_buffer != NULL) {
            SDL_ReleaseGPUBuffer(
                device,
                runtime->instance_vertex_buffer
            );
        }
        runtime->instance_buffer = NULL;
        runtime->instance_vertex_buffer = NULL;
        runtime->instance_capacity =
            btbh_gpu_scene_buffer_capacity(instance_bytes);
        buffer_info.size = runtime->instance_capacity;
        runtime->instance_buffer =
            SDL_CreateGPUBuffer(device, &buffer_info);
        if (runtime->instance_buffer == NULL) {
            runtime->instance_capacity = 0u;
            return false;
        }
        buffer_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        runtime->instance_vertex_buffer =
            SDL_CreateGPUBuffer(device, &buffer_info);
        if (runtime->instance_vertex_buffer == NULL) {
            SDL_ReleaseGPUBuffer(device, runtime->instance_buffer);
            runtime->instance_buffer = NULL;
            runtime->instance_capacity = 0u;
            return false;
        }
        buffer_info.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
    }
    if (
        bone_bytes > 0u &&
        (
            runtime->bone_buffer == NULL ||
            runtime->bone_capacity < bone_bytes
        )
    ) {
        if (runtime->bone_buffer != NULL) {
            SDL_ReleaseGPUBuffer(device, runtime->bone_buffer);
        }
        runtime->bone_capacity =
            btbh_gpu_scene_buffer_capacity(bone_bytes);
        buffer_info.size = runtime->bone_capacity;
        runtime->bone_buffer = SDL_CreateGPUBuffer(
            device,
            &buffer_info
        );
        if (runtime->bone_buffer == NULL) {
            runtime->bone_capacity = 0u;
            return false;
        }
    }
    if (
        transfer_bytes > 0u &&
        (runtime->upload_transfer == NULL ||
         runtime->upload_capacity < transfer_bytes)
    ) {
        if (runtime->upload_transfer != NULL) {
            SDL_ReleaseGPUTransferBuffer(
                device,
                runtime->upload_transfer
            );
        }
        runtime->upload_capacity =
            btbh_gpu_scene_buffer_capacity(transfer_bytes);
        transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        transfer_info.size = runtime->upload_capacity;
        runtime->upload_transfer =
            SDL_CreateGPUTransferBuffer(device, &transfer_info);
        if (runtime->upload_transfer == NULL) {
            runtime->upload_capacity = 0u;
            return false;
        }
    }
    return true;
}

static bool btbh_gpu_scene_ensure_motion_buffer(
    BTBHGPUWindow *window,
    uint32_t motion_bytes
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (motion_bytes == 0u ||
        (runtime->motion_buffer != NULL &&
         runtime->motion_capacity >= motion_bytes)) {
        return true;
    }
    SDL_GPUDevice *device = window->device->gpu;
    if (runtime->motion_buffer != NULL) {
        SDL_ReleaseGPUBuffer(device, runtime->motion_buffer);
        runtime->motion_buffer = NULL;
    }
    SDL_GPUBufferCreateInfo info;
    SDL_zero(info);
    info.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
    runtime->motion_capacity = btbh_gpu_scene_buffer_capacity(motion_bytes);
    info.size = runtime->motion_capacity;
    runtime->motion_buffer = SDL_CreateGPUBuffer(device, &info);
    if (runtime->motion_buffer == NULL) {
        runtime->motion_capacity = 0u;
        return false;
    }
    return true;
}

bool btbh_gpu_scene_detail_parameters_valid(const float detail_parameters[4]) {
    const float pattern = detail_parameters[3];
    if (!isfinite(detail_parameters[0]) ||
        !isfinite(detail_parameters[1]) ||
        !isfinite(detail_parameters[2]) ||
        !isfinite(pattern) ||
        pattern < 0.0f ||
        pattern > (float)BTBH_GPU_SCENE_DETAIL_FACADE_WEATHER) {
        return false;
    }
    if (pattern < 0.5f) {
        return true;
    }
    if (pattern < 6.5f) {
        /* Ground, grass, facade, paving, glass, a lamp's lens: noise cells (or panes) per render unit. */
        return detail_parameters[2] > 0.0f;
    }
    /* The facade's weather: x, y and z mean nothing yet, so they stay free for later. */
    return detail_parameters[0] == 0.0f &&
        detail_parameters[1] == 0.0f &&
        detail_parameters[2] == 0.0f;
}

/* check_instances false (btbh_gpu_window_scene_prewarm, which reads no instances): the instance ranges go
   unchecked. */
static bool btbh_gpu_scene_validate_batches(
    BTBHGPUWindow *window,
    uint32_t transient_instance_count,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *scene_visibility,
    const uint8_t *directional_shadow_visibility,
    uint32_t batch_count,
    bool check_instances
) {
    for (uint32_t index = 0u; index < batch_count; ++index) {
        const BTBHGPUSceneGeometryBatch *batch = &batches[index];
        const bool valid_geometry =
            (batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL &&
                batch->model != NULL &&
                batch->model->owner == window &&
                batch->model->primitives != NULL) ||
            (batch->kind == BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH &&
                batch->custom_mesh != NULL &&
                batch->custom_mesh->owner == window &&
                batch->custom_mesh->vertex_buffer != NULL);
        const bool has_animation =
            batch->animation_pose != NULL ||
            batch->animation_library != NULL;
        const bool valid_animation =
            !has_animation ||
            (
                batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL &&
                (
                    batch->animation_pose != NULL ||
                    isfinite(batch->animation_time)
                )
            );
        const bool valid_material =
            batch->blend_mode >= BTBH_GPU_SCENE_BLEND_ALPHA &&
            batch->blend_mode < BTBH_GPU_SCENE_BLEND_COUNT &&
            batch->billboard_mode >=
                BTBH_GPU_SCENE_BILLBOARD_DISABLED &&
            batch->billboard_mode <= BTBH_GPU_SCENE_BILLBOARD_Y_AXIS &&
            batch->depth_compare >= BTBH_GPU_SCENE_DEPTH_ALWAYS &&
            batch->depth_compare < BTBH_GPU_SCENE_DEPTH_COUNT &&
            batch->stencil_compare >= BTBH_GPU_SCENE_DEPTH_ALWAYS &&
            batch->stencil_compare < BTBH_GPU_SCENE_DEPTH_COUNT &&
            batch->cull_mode >= BTBH_GPU_SCENE_CULL_NONE &&
            batch->cull_mode < BTBH_GPU_SCENE_CULL_COUNT &&
            batch->stencil_fail >= BTBH_GPU_SCENE_STENCIL_KEEP &&
            batch->stencil_fail <
                BTBH_GPU_SCENE_STENCIL_OPERATION_COUNT &&
            batch->stencil_depth_fail >=
                BTBH_GPU_SCENE_STENCIL_KEEP &&
            batch->stencil_depth_fail <
                BTBH_GPU_SCENE_STENCIL_OPERATION_COUNT &&
            batch->stencil_pass >= BTBH_GPU_SCENE_STENCIL_KEEP &&
            batch->stencil_pass <
                BTBH_GPU_SCENE_STENCIL_OPERATION_COUNT &&
            batch->transparency_enabled <= 1u &&
            batch->unlit_enabled <= 3u &&
            (scene_visibility == NULL ||
             scene_visibility[index] <= 1u) &&
            (directional_shadow_visibility == NULL ||
             directional_shadow_visibility[index] <= 1u) &&
            batch->spot_shadow_visible <= 1u &&
            batch->reactive_mode < BTBH_GPU_SCENE_REACTIVE_COUNT &&
            batch->surface_variant >=
                BTBH_GPU_SCENE_SURFACE_NONE &&
            batch->surface_variant <
                BTBH_GPU_SCENE_SURFACE_COUNT &&
            btbh_gpu_scene_refraction_valid(batch) &&
            isfinite(batch->alpha_cutoff) &&
            batch->alpha_cutoff >= 0.0f &&
            batch->alpha_cutoff <= 1.0f &&
            isfinite(batch->emission_energy) &&
            isfinite(batch->normal_scale) &&
            isfinite(batch->occlusion) &&
            isfinite(batch->roughness) &&
            isfinite(batch->metalness) &&
            isfinite(batch->uv_scale_x) &&
            isfinite(batch->uv_scale_y) &&
            isfinite(batch->uv_offset_x) &&
            isfinite(batch->uv_offset_y) &&
            isfinite(batch->surface_time) &&
            isfinite(batch->surface_parameters0[0]) &&
            isfinite(batch->surface_parameters0[1]) &&
            isfinite(batch->surface_parameters0[2]) &&
            isfinite(batch->surface_parameters0[3]) &&
            isfinite(batch->surface_parameters1[0]) &&
            isfinite(batch->surface_parameters1[1]) &&
            isfinite(batch->surface_parameters1[2]) &&
            isfinite(batch->surface_parameters1[3]) &&
            batch->ssao_mode < BTBH_GPU_SCENE_SSAO_MODE_COUNT &&
            (batch->flags & ~(uint32_t)(
                BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW |
                BTBH_GPU_SCENE_BATCH_KEEP_ORDER |
                BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE |
                BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT |
                BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW |
                BTBH_GPU_SCENE_BATCH_RECEIVES_NO_SPOT_SHADOW |
                BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR
            )) == 0u &&
            (batch->flags2 & ~(uint32_t)(
                BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK |
                BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES |
                BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 |
                BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1 |
                BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS |
                BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES
            )) == 0u &&
            btbh_gpu_scene_detail_parameters_valid(batch->detail_parameters) &&
            (batch->albedo_texture == NULL ||
             (batch->albedo_texture->owner == window &&
              batch->albedo_texture->texture != NULL &&
              batch->albedo_texture->sampler != NULL)) &&
            (batch->emission_texture == NULL ||
             (batch->emission_texture->owner == window &&
              batch->emission_texture->texture != NULL &&
              batch->emission_texture->sampler != NULL)) &&
            (batch->normal_texture == NULL ||
             (batch->normal_texture->owner == window &&
              batch->normal_texture->texture != NULL &&
              batch->normal_texture->sampler != NULL)) &&
            (batch->orm_texture == NULL ||
             (batch->orm_texture->owner == window &&
              batch->orm_texture->texture != NULL &&
             batch->orm_texture->sampler != NULL));
        BTBHGPUSceneStencilVariant stencil_variant;
        const bool valid_stencil =
            btbh_gpu_scene_stencil_variant(
                batch,
                &stencil_variant
            );
        const bool valid_material_slot =
            (batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL &&
                batch->model != NULL &&
                (batch->material_slot < 0 ||
                 (uint32_t)batch->material_slot <
                    batch->model->material_count)) ||
            (batch->kind == BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH &&
                batch->material_slot < 0);
        const bool uses_persistent_instances =
            batch->instance_buffer != NULL;
        const bool valid_instance_buffer =
            !uses_persistent_instances ||
            (batch->instance_buffer->owner == window &&
             batch->instance_buffer->buffer != NULL &&
             batch->instance_buffer->vertex_buffer != NULL &&
             batch->instance_buffer->stride ==
                BTBH_GPU_SCENE_INSTANCE_FLOATS * sizeof(float));
        const uint32_t available_instance_count =
            uses_persistent_instances && valid_instance_buffer
                ? batch->instance_buffer->uploaded_prefix_byte_count /
                    batch->instance_buffer->stride
                : transient_instance_count;
        if (!valid_geometry ||
            !valid_animation ||
            !valid_material ||
            !valid_stencil ||
            !valid_material_slot ||
            !valid_instance_buffer ||
            (check_instances &&
             (batch->instance_count == 0u ||
              batch->first_instance > available_instance_count ||
              batch->instance_count >
                  available_instance_count - batch->first_instance))) {
            return false;
        }
    }
    return true;
}

static bool btbh_gpu_scene_texture_usable(const BTBHGPUWindow *window, const BTBHGPUTexture *texture) {
    return texture == NULL ||
        (texture->owner == window && texture->texture != NULL && texture->sampler != NULL);
}

static void btbh_gpu_scene_refuse_batch(
    BTBHGPUSceneReport *report,
    uint32_t batch_index,
    const char *what,
    const char *problem
) {
    char message[sizeof(report->message)];
    (void)snprintf(message, sizeof(message), "GPU scene batch %u: %s: %s", batch_index, what, problem);
    btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
}

/* RFC 0020 (0.19.1): whether a batch's cover bits (BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0, _1) count. A lit particle and a
   refracting batch draw no material, and a batch the fast unlit shader would draw (unlit, in the transparent pass, no
   surface variant, no world detail texture, no table with map_layers; under the cascades too, where the scene shader
   may draw it) has no cover variant: such a batch ignores the bits, in presents and prewarms alike (0.18.0 refused
   them, so a fast unlit kind that inherited a bit from a template failed the prewarm). It draws, runs and prewarms as
   without them. Every cover decision goes through btbh_gpu_scene_cover_mode. */
static bool btbh_gpu_scene_batch_takes_cover(const BTBHGPUSceneGeometryBatch *batch) {
    return !btbh_gpu_particle_lit(batch) &&
        batch->surface_variant != BTBH_GPU_SCENE_SURFACE_REFRACT &&
        !btbh_gpu_scene_uses_fast_unlit_pipeline(batch);
}

/* RFC 0020: btbh_cover_batch_mode (the layer a batch's bit picks while that layer is on, and whether it is see-through)
   for a batch that takes a cover; 0 for one that ignores its bits (btbh_gpu_scene_batch_takes_cover). The bits first: a
   batch without a bit, or whose layer is off, runs none of the batch checks (review N3). */
static uint32_t btbh_gpu_scene_cover_mode(
    const BTBHGPUSceneCover *cover,
    const BTBHGPUSceneGeometryBatch *batch,
    bool see_through
) {
    const uint32_t mode = btbh_cover_batch_mode(cover, batch, see_through);
    return mode != 0u && btbh_gpu_scene_batch_takes_cover(batch) ? mode : 0u;
}

/* RFC 0020: whether a batch has cover bits that count (the prewarm makes such a batch's cover pipelines whether its
   layer is on or not). */
static bool btbh_gpu_scene_batch_cover_bits(const BTBHGPUSceneGeometryBatch *batch) {
    return (batch->flags2 & (BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1)) != 0u &&
        btbh_gpu_scene_batch_takes_cover(batch);
}

/* RFC 0020: whether a batch draws with the cover variant of the scene shader (production_model_cover*.frag) this
   frame: its bit's layer is on (and it takes a cover), or it is still ice. Every other batch draws with the shaders as
   before. */
static bool btbh_gpu_scene_batch_cover_variant(
    const BTBHGPUSceneCover *cover,
    const BTBHGPUSceneGeometryBatch *batch
) {
    return batch->surface_variant == BTBH_GPU_SCENE_SURFACE_ICE || btbh_gpu_scene_cover_mode(cover, batch, false) != 0u;
}

/* RFC 0020: why a batch can't take the cover's bits it has, or NULL: both bits, on a batch that takes a cover. (A batch
   that takes none ignores its bits, both included: btbh_gpu_scene_batch_takes_cover.) */
static const char *btbh_gpu_scene_cover_problem(const BTBHGPUSceneGeometryBatch *batch) {
    const uint32_t bits =
        batch->flags2 & (uint32_t)(BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1);
    if (bits == 0u || !btbh_gpu_scene_batch_takes_cover(batch)) {
        return NULL;
    }
    if (bits == (uint32_t)(BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1)) {
        return "COVER_0 and COVER_1 are both set; a batch takes one layer";
    }
    return NULL;
}

/* RFC 0016: why a batch with BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS can't be prepassed (btbh_gpu_internal.h). What
   the depth-only pass draws must be what the opaque pass draws: the same depth from the same vertex shader, with every
   fragment kept. What is left of the scene shader's one discard, a negative albedo alpha below the cut-off 0, the opaque
   pass turns off for a prepassed batch (its alpha_cutoff pushed as -FLT_MAX: every finite alpha is kept). */
const char *btbh_gpu_scene_prepass_problem(const BTBHGPUSceneGeometryBatch *batch) {
    if (batch == NULL || (batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS) == 0u) {
        return NULL;
    }
    if (batch->surface_variant == BTBH_GPU_SCENE_SURFACE_REFRACT ||
        btbh_gpu_scene_uses_transparent_pass(batch->blend_mode, batch->transparency_enabled != 0u)) {
        return "the transparent or refraction pass draws this batch (only an opaque batch is prepassed)";
    }
    if (batch->depth_compare != BTBH_GPU_SCENE_DEPTH_LESS) {
        return "depth_compare isn't LESS (the opaque pass draws a prepassed batch with LESS_EQUAL)";
    }
    BTBHGPUSceneStencilVariant stencil_variant;
    if (!btbh_gpu_scene_stencil_variant(batch, &stencil_variant) ||
        stencil_variant != BTBH_GPU_SCENE_STENCIL_DISABLED) {
        return "the batch has a stencil (a prepassed batch keeps reference 0, compare ALWAYS, KEEP, KEEP, REPLACE)";
    }
    if (batch->alpha_cutoff > 0.0f) {
        return "alpha_cutoff is above 0 (its fragments are cut, and the depth-only pass would write them solid)";
    }
    if (batch->dug_by != NULL) {
        return "dug_by is set (its fragments are cut where the terrain digs)";
    }
    if (batch->surface_variant == BTBH_GPU_SCENE_SURFACE_DISSOLVE ||
        batch->surface_variant == BTBH_GPU_SCENE_SURFACE_SHATTER) {
        return "the DISSOLVE and SHATTER surfaces aren't prepassed (their vertices move and their fragments are cut)";
    }
    if (batch->animation_library != NULL || batch->animation_pose != NULL) {
        return "an animated model isn't prepassed (its skinning would run twice; RFC 0016 phase 1)";
    }
    return NULL;
}

/* RFC 0019 (0.21.x): why a batch can't carry BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES (btbh_gpu_internal.h), or NULL.
   The bit moves a batch of the transparent pass to a pass of its own before the volumes' apply; a batch drawn anywhere
   else has no place there, and IN_VOLUMES asks for the opposite. */
const char *btbh_gpu_scene_before_volumes_problem(const BTBHGPUSceneGeometryBatch *batch) {
    if (batch == NULL || (batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES) == 0u) {
        return NULL;
    }
    if (batch->surface_variant == BTBH_GPU_SCENE_SURFACE_REFRACT) {
        return "a refracting batch draws in the refraction pass, after the volumes, from a copy of the picture";
    }
    if (!btbh_gpu_scene_uses_transparent_pass(batch->blend_mode, batch->transparency_enabled != 0u)) {
        return "the opaque pass draws this batch, and the volumes are laid over it (only a transparent batch draws "
            "before them)";
    }
    if ((batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES) != 0u) {
        return "IN_VOLUMES is set too: it takes the volumes at the batch's own depth, over them; set one";
    }
    return NULL;
}

/* RFC 0008: each batch's world detail, and RFC 0009: its world-detail table, and no array texture in a 2D slot.
   RFC 0012: its height lift, and no heightfield in any other slot. RFC 0013: what a lit particle and a batch with the
   UV rect may be; and (0.11.0) one with the light factor; and (phase 2, 0.14.0) one with the particle shadow. Batches
   often share a detail, a table or a lift, so a run of batches pointing at the same one checks it once.
   directional_shadow_visibility: the _with_visibility calls' array, or NULL. views (RFC 0014, view_count of them; NULL
   with 0): a lifted batch's byte in a view's shadow_visibility, which picks the casters of that view's sun map, follows
   the rule directional_shadow_visibility's does. False with the report naming the batch and the fault. */
static bool btbh_gpu_scene_validate_world_details(
    const BTBHGPUWindow *window,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *directional_shadow_visibility,
    const BTBHGPUSceneView *views,
    uint32_t view_count,
    uint32_t batch_count,
    BTBHGPUSceneReport *report
) {
    static const char array_in_2d_slot[] =
        "is a 2D array texture (only world_detail_table.map_layers takes one)";
    static const char heightfield_in_slot[] =
        "is a heightfield (only height_lift.heightfield takes one)";
    const BTBHGPUSceneWorldDetail *checked = NULL;
    const BTBHGPUSceneWorldDetailTable *checked_table = NULL;
    const BTBHGPUSceneHeightLift *checked_lift = NULL;
    for (uint32_t index = 0u; index < batch_count; ++index) {
        const BTBHGPUSceneGeometryBatch *batch = &batches[index];
        const char *const slot_names[4] = { "albedo_texture", "normal_texture", "orm_texture", "emission_texture" };
        const BTBHGPUTexture *const slots[4] = {
            batch->albedo_texture, batch->normal_texture, batch->orm_texture, batch->emission_texture
        };
        for (uint32_t slot = 0u; slot < 4u; ++slot) {
            /* (One test for both kinds a 2D slot refuses: this loop runs for every batch of every present.) */
            const BTBHGPUTexture *texture = slots[slot];
            if (texture != NULL && (texture->layer_count != 0u || texture->heights != NULL)) {
                btbh_gpu_scene_refuse_batch(report, index, slot_names[slot],
                    texture->layer_count != 0u ? array_in_2d_slot : heightfield_in_slot);
                return false;
            }
        }
        if (btbh_gpu_particle_lit(batch)) {
            const char *problem = btbh_gpu_particle_lit_problem(batch);
            if (problem != NULL) {
                btbh_gpu_scene_refuse_batch(report, index, "surface_variant LIT_PARTICLE", problem);
                return false;
            }
        }
        if (btbh_gpu_particle_uv_rect(batch)) {
            const char *problem = btbh_gpu_particle_uv_rect_problem(batch);
            if (problem != NULL) {
                btbh_gpu_scene_refuse_batch(report, index, "flags INSTANCE_UV_RECT", problem);
                return false;
            }
        }
        if (btbh_gpu_scene_light_factor(batch)) {
            const char *problem = btbh_gpu_scene_light_factor_problem(batch);
            if (problem != NULL) {
                btbh_gpu_scene_refuse_batch(report, index, "flags INSTANCE_LIGHT_FACTOR", problem);
                return false;
            }
        }
        if (btbh_gpu_particle_shadow(batch)) {
            const char *problem = btbh_gpu_particle_shadow_problem(batch);
            if (problem != NULL) {
                btbh_gpu_scene_refuse_batch(report, index, "flags PARTICLE_SHADOW", problem);
                return false;
            }
        }
        /* RFC 0019: IN_VOLUMES on a batch the transparent pass draws only (the volumes are laid over the opaque pass). */
        if ((batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES) != 0u &&
            !btbh_gpu_scene_uses_transparent_pass(batch->blend_mode, batch->transparency_enabled != 0u)) {
            btbh_gpu_scene_refuse_batch(report, index, "flags2 IN_VOLUMES",
                "the opaque pass draws this batch, and the volumes are laid over it (only a transparent batch takes them)");
            return false;
        }
        /* RFC 0019 (0.21.x): what may draw before the volumes (refused, as IN_VOLUMES on an opaque batch is). */
        if ((batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES) != 0u) {
            const char *problem = btbh_gpu_scene_before_volumes_problem(batch);
            if (problem != NULL) {
                btbh_gpu_scene_refuse_batch(report, index, "flags2 BEFORE_VOLUMES", problem);
                return false;
            }
        }
        /* RFC 0016: what may be prepassed (refused rather than ignored: a batch the prepass can't draw fails loudly). */
        if ((batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS) != 0u) {
            const char *problem = btbh_gpu_scene_prepass_problem(batch);
            if (problem != NULL) {
                btbh_gpu_scene_refuse_batch(report, index, "flags2 DEPTH_PREPASS", problem);
                return false;
            }
        }
        /* RFC 0020: what may take the cover's bits, and still ice's parameters. */
        if ((batch->flags2 & (BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1)) != 0u) {
            const char *problem = btbh_gpu_scene_cover_problem(batch);
            if (problem != NULL) {
                btbh_gpu_scene_refuse_batch(report, index, "flags2 COVER", problem);
                return false;
            }
        }
        if (batch->surface_variant == BTBH_GPU_SCENE_SURFACE_ICE) {
            const char *problem = btbh_ice_parameters_problem(batch);
            if (problem != NULL) {
                btbh_gpu_scene_refuse_batch(report, index, "surface_variant ICE", problem);
                return false;
            }
        }
        const BTBHGPUSceneWorldDetail *detail = batch->world_detail;
        if (detail != NULL && detail != checked) {
            const char *problem = btbh_gpu_world_detail_problem(detail);
            if (problem == NULL &&
                (!btbh_gpu_scene_texture_usable(window, detail->albedo_texture) ||
                 !btbh_gpu_scene_texture_usable(window, detail->normal_texture) ||
                 !btbh_gpu_scene_texture_usable(window, detail->orm_texture))) {
                problem = "a texture belongs to another window or was destroyed";
            }
            if (problem == NULL &&
                (btbh_gpu_texture_is_array(detail->albedo_texture) ||
                 btbh_gpu_texture_is_array(detail->normal_texture) ||
                 btbh_gpu_texture_is_array(detail->orm_texture))) {
                problem = "a texture is a 2D array texture (only world_detail_table.map_layers takes one)";
            }
            if (problem == NULL &&
                (btbh_gpu_texture_is_heightfield(detail->albedo_texture) ||
                 btbh_gpu_texture_is_heightfield(detail->normal_texture) ||
                 btbh_gpu_texture_is_heightfield(detail->orm_texture))) {
                problem = "a texture is a heightfield (only height_lift.heightfield takes one)";
            }
            if (problem != NULL) {
                btbh_gpu_scene_refuse_batch(report, index, "world_detail", problem);
                return false;
            }
            checked = detail;
        }
        const BTBHGPUSceneWorldDetailTable *table = batch->world_detail_table;
        if (table != NULL && table != checked_table) {
            const BTBHGPUTexture *maps = table->map_layers;
            const char *problem = NULL;
            if (maps != NULL && !btbh_gpu_scene_texture_usable(window, maps)) {
                problem = "map_layers belongs to another window or was destroyed";
            } else if (maps != NULL && !btbh_gpu_texture_is_array(maps)) {
                problem = "map_layers is a 2D texture; it must be an array (btbh_gpu_window_texture_array_*)";
            }
            uint32_t entry = UINT32_MAX;
            if (problem == NULL) {
                problem = btbh_gpu_world_detail_table_problem(table, maps != NULL ? maps->layer_count : 0u, &entry);
            }
            if (problem != NULL) {
                if (entry != UINT32_MAX) {
                    char what[64];
                    (void)snprintf(what, sizeof(what), "world_detail_table entry %u", entry);
                    btbh_gpu_scene_refuse_batch(report, index, what, problem);
                } else {
                    btbh_gpu_scene_refuse_batch(report, index, "world_detail_table", problem);
                }
                return false;
            }
            checked_table = table;
        }
        /* One or the other: a table with maps and a detail with a texture would each want the world detail's
           place in the shader (the RFC refuses rather than let one win). */
        if (table != NULL && table->map_layers != NULL && btbh_gpu_world_detail_maps(detail) != 0u) {
            btbh_gpu_scene_refuse_batch(report, index, "world_detail_table",
                "the batch has a world_detail with a texture too; set one or the other");
            return false;
        }
        /* RFC 0012: the lift itself (once per run of batches sharing it), then what a lifted batch may be. */
        const BTBHGPUSceneHeightLift *lift = batch->height_lift;
        if (lift == NULL) {
            continue;
        }
        if (lift != checked_lift) {
            const char *problem = btbh_gpu_height_lift_problem(lift);
            if (problem == NULL && lift->heightfield != NULL) {
                if (!btbh_gpu_scene_texture_usable(window, lift->heightfield)) {
                    problem = "heightfield belongs to another window or was destroyed";
                } else if (!btbh_gpu_texture_is_heightfield(lift->heightfield)) {
                    problem = "heightfield isn't one (btbh_gpu_window_heightfield_create)";
                }
            }
            if (problem != NULL) {
                btbh_gpu_scene_refuse_batch(report, index, "height_lift", problem);
                return false;
            }
            checked_lift = lift;
        }
        if (lift->heightfield != NULL) {
            const char *problem = btbh_gpu_height_lift_batch_problem(
                batch,
                directional_shadow_visibility != NULL ? directional_shadow_visibility[index] : 1u
            );
            const char *what = "height_lift";
            for (uint32_t view = 0u; problem == NULL && view < view_count; ++view) {
                if (views[view].shadow_visibility != NULL) {
                    problem = btbh_gpu_height_lift_batch_problem(batch, views[view].shadow_visibility[index]);
                    what = view == 0u
                        ? "height_lift (view 0's shadow_visibility)"
                        : "height_lift (view 1's shadow_visibility)";
                }
            }
            if (problem != NULL) {
                btbh_gpu_scene_refuse_batch(report, index, what, problem);
                return false;
            }
        }
    }
    return true;
}

static bool btbh_gpu_scene_batch_uses_geometry(
    const BTBHGPUSceneGeometryBatch *batch,
    uint32_t geometry_index
) {
    return
        batch->kind != BTBH_GPU_SCENE_GEOMETRY_MODEL ||
        batch->material_slot < 0 ||
        batch->model->primitives[geometry_index].material_slot ==
            batch->material_slot;
}

/* RFC 0011 phase 1b, the run key: whether `batch` continues the run of `previous`, the batch drawn before it in the
   same pass. True when they are equal, byte for byte, in every field but their geometry (kind, model, custom_mesh,
   material_slot) and their instance range (first_instance, instance_count); a float compares by its bits (-0 and
   +0 differ), and padding isn't compared. Everything a pass binds or pushes for a batch other than its vertex and
   index buffers and its draw comes from those fields, from the pass and from what the fields point at (which a
   present doesn't change), so a batch that continues a run binds and pushes nothing new. The passes never let a
   skinned geometry start or continue a run: its bone offsets are its own. RFC 0020: flags2's cover bits compare as
   the cover the window's layers make of them (btbh_gpu_scene_cover_mode with `cover`; NULL: none), so a batch whose
   layer is off, or one that ignores its bits (0.19.1: a fast unlit kind), joins the run of one without the bits: it
   draws with the same pipeline and pushes the same. RFC 0016: flags2's DEPTH_PREPASS bit isn't compared: the shadow
   pass and the cascades' material source draw a flagged batch as any other, and the opaque pass compares it itself, only
   while the prepass runs (btbh_gpu_scene_batch_continues_opaque_run). RFC 0019 (0.21.x): nor is BEFORE_VOLUMES, which
   changes nothing a pass binds or pushes for the batch, only the pass that draws it; the geometry passes compare it
   while a frame draws the flagged batches apart (btbh_gpu_scene_batch_continues_opaque_run). */
bool btbh_gpu_scene_batch_continues_run(
    const BTBHGPUSceneGeometryBatch *previous,
    const BTBHGPUSceneGeometryBatch *batch,
    const BTBHGPUSceneCover *cover
) {
#define BTBH_GPU_SCENE_RUN_SAME(field) (memcmp(&previous->field, &batch->field, sizeof(batch->field)) == 0)
    const uint8_t apart_bits = (uint8_t)(BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1 |
        BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS | BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES);
    return
        (previous->flags2 & (uint8_t)~apart_bits) == (batch->flags2 & (uint8_t)~apart_bits) &&
        btbh_gpu_scene_cover_mode(cover, previous, false) == btbh_gpu_scene_cover_mode(cover, batch, false) &&
        BTBH_GPU_SCENE_RUN_SAME(instance_buffer) &&
        BTBH_GPU_SCENE_RUN_SAME(albedo_texture) &&
        BTBH_GPU_SCENE_RUN_SAME(normal_texture) &&
        BTBH_GPU_SCENE_RUN_SAME(orm_texture) &&
        BTBH_GPU_SCENE_RUN_SAME(emission_texture) &&
        BTBH_GPU_SCENE_RUN_SAME(world_detail) &&
        BTBH_GPU_SCENE_RUN_SAME(world_detail_table) &&
        BTBH_GPU_SCENE_RUN_SAME(height_lift) &&
        BTBH_GPU_SCENE_RUN_SAME(dug_by) &&
        BTBH_GPU_SCENE_RUN_SAME(albedo_red) &&
        BTBH_GPU_SCENE_RUN_SAME(albedo_green) &&
        BTBH_GPU_SCENE_RUN_SAME(albedo_blue) &&
        BTBH_GPU_SCENE_RUN_SAME(albedo_alpha) &&
        BTBH_GPU_SCENE_RUN_SAME(uv_scale_x) &&
        BTBH_GPU_SCENE_RUN_SAME(uv_scale_y) &&
        BTBH_GPU_SCENE_RUN_SAME(uv_offset_x) &&
        BTBH_GPU_SCENE_RUN_SAME(uv_offset_y) &&
        BTBH_GPU_SCENE_RUN_SAME(normal_scale) &&
        BTBH_GPU_SCENE_RUN_SAME(occlusion) &&
        BTBH_GPU_SCENE_RUN_SAME(roughness) &&
        BTBH_GPU_SCENE_RUN_SAME(metalness) &&
        BTBH_GPU_SCENE_RUN_SAME(emission_red) &&
        BTBH_GPU_SCENE_RUN_SAME(emission_green) &&
        BTBH_GPU_SCENE_RUN_SAME(emission_blue) &&
        BTBH_GPU_SCENE_RUN_SAME(emission_alpha) &&
        BTBH_GPU_SCENE_RUN_SAME(emission_energy) &&
        BTBH_GPU_SCENE_RUN_SAME(blend_mode) &&
        BTBH_GPU_SCENE_RUN_SAME(billboard_mode) &&
        BTBH_GPU_SCENE_RUN_SAME(depth_compare) &&
        BTBH_GPU_SCENE_RUN_SAME(alpha_cutoff) &&
        BTBH_GPU_SCENE_RUN_SAME(stencil_compare) &&
        BTBH_GPU_SCENE_RUN_SAME(cull_mode) &&
        BTBH_GPU_SCENE_RUN_SAME(stencil_fail) &&
        BTBH_GPU_SCENE_RUN_SAME(stencil_depth_fail) &&
        BTBH_GPU_SCENE_RUN_SAME(stencil_pass) &&
        BTBH_GPU_SCENE_RUN_SAME(stencil_reference) &&
        BTBH_GPU_SCENE_RUN_SAME(stencil_mask) &&
        BTBH_GPU_SCENE_RUN_SAME(transparency_enabled) &&
        BTBH_GPU_SCENE_RUN_SAME(unlit_enabled) &&
        BTBH_GPU_SCENE_RUN_SAME(spot_shadow_visible) &&
        BTBH_GPU_SCENE_RUN_SAME(rc_receiver) &&
        BTBH_GPU_SCENE_RUN_SAME(reactive_mode) &&
        BTBH_GPU_SCENE_RUN_SAME(surface_variant) &&
        BTBH_GPU_SCENE_RUN_SAME(surface_time) &&
        BTBH_GPU_SCENE_RUN_SAME(surface_parameters0) &&
        BTBH_GPU_SCENE_RUN_SAME(surface_parameters1) &&
        BTBH_GPU_SCENE_RUN_SAME(detail_parameters) &&
        BTBH_GPU_SCENE_RUN_SAME(ssao_mode) &&
        BTBH_GPU_SCENE_RUN_SAME(flags) &&
        BTBH_GPU_SCENE_RUN_SAME(ssao_reserved) &&
        BTBH_GPU_SCENE_RUN_SAME(animation_library) &&
        BTBH_GPU_SCENE_RUN_SAME(animation_pose) &&
        BTBH_GPU_SCENE_RUN_SAME(animation_index) &&
        BTBH_GPU_SCENE_RUN_SAME(animation_time);
#undef BTBH_GPU_SCENE_RUN_SAME
}

/* RFC 0016: the opaque pass's run key (btbh_gpu_internal.h): the shared one and, while the prepass runs, the same
   DEPTH_PREPASS bit (a prepassed batch draws from its own pipeline, LESS_EQUAL without depth writes, and pushes its own
   alpha cut-off). With BTBH_GPU_SCENE_PREPASS=0 the bit is ignored here too, so the runs are a frame's without it.
   RFC 0019 (0.21.x): the geometry passes' key (the transparent ones use it too), with before_volumes (the view draws
   its BEFORE_VOLUMES batches apart, before the volumes), the same BEFORE_VOLUMES bit; otherwise the runs are a frame's
   without it. */
bool btbh_gpu_scene_batch_continues_opaque_run(
    const BTBHGPUSceneGeometryBatch *previous,
    const BTBHGPUSceneGeometryBatch *batch,
    const BTBHGPUSceneCover *cover,
    bool prepass,
    bool before_volumes
) {
    const uint8_t bit = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
    const uint8_t before_bit = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES;
    return
        (!prepass || (previous->flags2 & bit) == (batch->flags2 & bit)) &&
        (!before_volumes || (previous->flags2 & before_bit) == (batch->flags2 & before_bit)) &&
        btbh_gpu_scene_batch_continues_run(previous, batch, cover);
}

/* RFC 0016: the static vertex shader a batch draws with, as btbh_gpu_scene_ensure_model_pipeline picks it for an
   unanimated batch, and the depth prepass's pipeline index: 0 production_model.vert, 1 production_model_detail_table.vert
   (a table with map_layers), 2 production_model_lift.vert (a lift with a heightfield), 3
   production_model_detail_table_lift.vert. */
static uint32_t btbh_gpu_scene_prepass_kind(const BTBHGPUSceneGeometryBatch *batch) {
    return (btbh_gpu_height_lift_active(batch) ? 2u : 0u) + (btbh_gpu_world_detail_table_active(batch) ? 1u : 0u);
}

/* RFC 0016, the depth prepass's run key (btbh_gpu_internal.h). */
bool btbh_gpu_scene_batch_continues_prepass_run(
    const BTBHGPUSceneGeometryBatch *previous,
    const BTBHGPUSceneGeometryBatch *batch
) {
#define BTBH_GPU_SCENE_RUN_SAME(field) (memcmp(&previous->field, &batch->field, sizeof(batch->field)) == 0)
    return
        btbh_gpu_scene_prepass_kind(previous) == btbh_gpu_scene_prepass_kind(batch) &&
        (!btbh_gpu_height_lift_active(batch) || BTBH_GPU_SCENE_RUN_SAME(height_lift)) &&
        BTBH_GPU_SCENE_RUN_SAME(cull_mode) &&
        BTBH_GPU_SCENE_RUN_SAME(instance_buffer) &&
        BTBH_GPU_SCENE_RUN_SAME(billboard_mode) &&
        BTBH_GPU_SCENE_RUN_SAME(surface_variant) &&
        BTBH_GPU_SCENE_RUN_SAME(surface_time) &&
        BTBH_GPU_SCENE_RUN_SAME(surface_parameters0) &&
        BTBH_GPU_SCENE_RUN_SAME(surface_parameters1);
#undef BTBH_GPU_SCENE_RUN_SAME
}

/* BTBH_GPU_SCENE_RUNS, read once a present (RFC 0011). Unset (or any other value): runs on. "0", a measurement tool:
   every batch binds and pushes its whole state again, as before 0.10.0 (the frame's uniforms are still filled once a
   pass). "verify" (since 0.13.0), a debug mode: runs on, and every draw that continues a run also rebuilds what it
   would push and bind without the run and compares that with what the pass holds (BTBHGPUSceneRunVerify below). */
typedef enum BTBHGPUSceneRunsMode {
    BTBH_GPU_SCENE_RUNS_ON = 0,
    BTBH_GPU_SCENE_RUNS_OFF = 1,
    BTBH_GPU_SCENE_RUNS_VERIFY = 2
} BTBHGPUSceneRunsMode;

static BTBHGPUSceneRunsMode btbh_gpu_scene_runs_mode(void) {
    const char *value = SDL_getenv("BTBH_GPU_SCENE_RUNS");
    if (value == NULL) {
        return BTBH_GPU_SCENE_RUNS_ON;
    }
    if (strcmp(value, "0") == 0) {
        return BTBH_GPU_SCENE_RUNS_OFF;
    }
    return strcmp(value, "verify") == 0 ? BTBH_GPU_SCENE_RUNS_VERIFY : BTBH_GPU_SCENE_RUNS_ON;
}

/* ------------------------------------------------------------------------- BTBH_GPU_SCENE_RUNS=verify (0.13.0) */

/* A pass that encodes batches holds one BTBHGPUSceneRunVerify while the mode is on (NULL otherwise, and then every
   helper below is the SDL call it wraps). The pass routes the pushes and binds a batch makes for its run through the
   helpers. A draw that starts a run (or draws without one) records what it pushes and binds; a draw that continues a
   run runs the same code with `checking` set, and each helper compares instead of pushing or binding: the uniform
   blocks byte for byte at the size they would be pushed with, the vertex and fragment samplers, the vertex storage
   buffers, the stencil reference and the pipeline. The pass leaves the state it caches (the pipeline bound, the
   table, lift and particle block pushed, run_batch) as it was. A difference is a run key that misses a field the
   pass reads: it is logged (SDL_Log, the pass, the batch and the field; the first
   BTBH_GPU_SCENE_RUN_VERIFY_LOG_LIMIT per window) and counted (the scene telemetry's run_verify_* for a present, and
   btbh_gpu_window_scene_read_run_verify over the window's life, scenes rendered into a target included). The frame
   is the frame with runs on: a checking draw pushes and binds nothing. */
#define BTBH_GPU_SCENE_RUN_VERIFY_BLOCK_CAPACITY 4096u
#define BTBH_GPU_SCENE_RUN_VERIFY_VERTEX_SLOTS 2u
#define BTBH_GPU_SCENE_RUN_VERIFY_FRAGMENT_SLOTS 4u
#define BTBH_GPU_SCENE_RUN_VERIFY_SAMPLERS 16u
#define BTBH_GPU_SCENE_RUN_VERIFY_STORAGE_BUFFERS 4u
#define BTBH_GPU_SCENE_RUN_VERIFY_LOG_LIMIT 64u
/* The helpers that wrap the SDL calls are always inlined, so that with the mode off a push or bind costs one test of
   `verify` more; the checks themselves stay out of line. */
#if defined(_MSC_VER)
#define BTBH_GPU_SCENE_RUN_INLINE static __forceinline
#define BTBH_GPU_SCENE_RUN_NOINLINE static __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
#define BTBH_GPU_SCENE_RUN_INLINE static inline __attribute__((always_inline))
#define BTBH_GPU_SCENE_RUN_NOINLINE static __attribute__((noinline))
#else
#define BTBH_GPU_SCENE_RUN_INLINE static inline
#define BTBH_GPU_SCENE_RUN_NOINLINE static
#endif

/* A uniform block's fields by offset, so that a difference names the first field it touches. */
typedef struct BTBHGPUSceneRunVerifyField {
    const char *name;
    uint32_t offset;
} BTBHGPUSceneRunVerifyField;

typedef struct BTBHGPUSceneRunVerifyLayout {
    const char *name;
    const BTBHGPUSceneRunVerifyField *fields;
    uint32_t field_count;
} BTBHGPUSceneRunVerifyLayout;

#define BTBH_GPU_SCENE_RUN_FIELD(type, field) { #field, (uint32_t)offsetof(type, field) }
#define BTBH_GPU_SCENE_RUN_LAYOUT(name, fields) { name, fields, (uint32_t)(sizeof(fields) / sizeof(fields[0])) }

static const BTBHGPUSceneRunVerifyField btbh_gpu_scene_run_vertex_fields[] = {
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, view_projection),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, camera_right),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, camera_up),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, camera_position),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, material_color),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, uv_transform),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, ambient_color_energy),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, directional_direction_energy),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, directional_color),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, secondary_directional_direction_energy),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, secondary_directional_color),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, bone_offset),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, billboard_mode),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, unlit_enabled),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, surface_variant),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, surface_controls),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, surface_parameters0),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, surface_parameters1),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, world_curvature),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, previous_world_curvature),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, previous_view_projection),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, temporal_controls),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, previous_bone_offset),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, instance_uv_rect),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneUniforms, temporal_reserved),
};

static const BTBHGPUSceneRunVerifyField btbh_gpu_scene_run_fragment_fields[] = {
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, camera_position),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, ambient_color_energy),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, directional_direction_energy),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, directional_color),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, secondary_directional_direction_energy),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, secondary_directional_color),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, spot_position_range),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, spot_direction_energy),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, spot_color_falloff),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, spot_cutoffs),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, material_factors),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, emission_color_energy),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, unlit_enabled),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, alpha_cutoff),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, surface_variant),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, surface_time),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, surface_parameters0),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, surface_parameters1),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, irradiance_sh),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, ground_bottom_energy),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, ground_horizon_curve),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, sky_top_energy),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, sky_horizon_curve),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, sun_color_energy),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, sun_direction_size),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, procedural_controls),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, detail_parameters),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, surface_wetness),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, cloud_controls),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, cloud_shape),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, lamp_controls),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, lamp_position_reach),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, lamp_color_energy),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, point_light_count),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, point_lights),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, directional_shadow_view_projection),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, secondary_directional_shadow_view_projection),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, spot_shadow_view_projection),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, directional_shadow_controls),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, secondary_directional_shadow_controls),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, spot_shadow_controls),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, omni_shadow_position_range),
    /* (0.23.0.) */
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneFragmentUniforms, shadow_filter_controls),
};

static const BTBHGPUSceneRunVerifyField btbh_gpu_scene_run_extension_fields[] = {
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneBatchExtensionUniforms, dig_mask.origin),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneBatchExtensionUniforms, dig_mask.scale),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneBatchExtensionUniforms, world_detail_tiles),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneBatchExtensionUniforms, world_detail_controls),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneBatchExtensionUniforms, world_detail_mode),
};

static const BTBHGPUSceneRunVerifyField btbh_gpu_scene_run_shadow_fields[] = {
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUShadowUniforms, light_view_projection),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUShadowUniforms, camera_right),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUShadowUniforms, camera_up),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUShadowUniforms, bone_offset),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUShadowUniforms, billboard_mode),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUShadowUniforms, surface_variant),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUShadowUniforms, surface_time),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUShadowUniforms, surface_parameters0),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUShadowUniforms, surface_parameters1),
};

static const BTBHGPUSceneRunVerifyField btbh_gpu_scene_run_dig_fields[] = {
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneDigMaskUniforms, origin),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneDigMaskUniforms, scale),
};

static const BTBHGPUSceneRunVerifyField btbh_gpu_scene_run_lift_fields[] = {
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUHeightLiftUniforms, uv),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUHeightLiftUniforms, scale),
};

static const BTBHGPUSceneRunVerifyField btbh_gpu_scene_run_table_fields[] = {
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUWorldDetailTableUniforms, tiles),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUWorldDetailTableUniforms, controls),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUWorldDetailTableUniforms, layers),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUWorldDetailTableUniforms, count),
};

/* (RFC 0019: the IN_VOLUMES variants' block, fragment slot 2.) */
static const BTBHGPUSceneRunVerifyField btbh_gpu_scene_run_volume_in_fields[] = {
    BTBH_GPU_SCENE_RUN_FIELD(BTBHVolumeInUniforms, frame),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHVolumeInUniforms, grid),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHVolumeInUniforms, pixel),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHVolumeInUniforms, analytic),
};

/* (RFC 0020, 0.18.0: the cover's block, fragment slot 3.) */
static const BTBHGPUSceneRunVerifyField btbh_gpu_scene_run_cover_fields[] = {
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUCoverUniforms, color_roughness),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUCoverUniforms, facing),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUCoverUniforms, relief),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUCoverUniforms, pattern),
};

static const BTBHGPUSceneRunVerifyField btbh_gpu_scene_run_particle_fields[] = {
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneParticleFrameUniforms, inverse_view_projection),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneParticleFrameUniforms, controls),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneParticleFrameUniforms, fog_color_density),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneParticleFrameUniforms, fog_shape),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneParticleFrameUniforms, fog_edge_bounds),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneParticleFrameUniforms, fog_edge),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneParticleFrameUniforms, cascade_origin),
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneParticleFrameUniforms, cascade_field),
    /* (RFC 0013 phase 2, 0.14.0.) */
    BTBH_GPU_SCENE_RUN_FIELD(BTBHGPUSceneParticleFrameUniforms, shadow_controls),
};

static const BTBHGPUSceneRunVerifyLayout btbh_gpu_scene_run_vertex_layout =
    BTBH_GPU_SCENE_RUN_LAYOUT("BTBHGPUSceneUniforms", btbh_gpu_scene_run_vertex_fields);
static const BTBHGPUSceneRunVerifyLayout btbh_gpu_scene_run_fragment_layout =
    BTBH_GPU_SCENE_RUN_LAYOUT("BTBHGPUSceneFragmentUniforms", btbh_gpu_scene_run_fragment_fields);
static const BTBHGPUSceneRunVerifyLayout btbh_gpu_scene_run_extension_layout =
    BTBH_GPU_SCENE_RUN_LAYOUT("BTBHGPUSceneBatchExtensionUniforms", btbh_gpu_scene_run_extension_fields);
static const BTBHGPUSceneRunVerifyLayout btbh_gpu_scene_run_shadow_layout =
    BTBH_GPU_SCENE_RUN_LAYOUT("BTBHGPUShadowUniforms", btbh_gpu_scene_run_shadow_fields);
static const BTBHGPUSceneRunVerifyLayout btbh_gpu_scene_run_dig_layout =
    BTBH_GPU_SCENE_RUN_LAYOUT("BTBHGPUSceneDigMaskUniforms", btbh_gpu_scene_run_dig_fields);
static const BTBHGPUSceneRunVerifyLayout btbh_gpu_scene_run_lift_layout =
    BTBH_GPU_SCENE_RUN_LAYOUT("BTBHGPUHeightLiftUniforms", btbh_gpu_scene_run_lift_fields);
static const BTBHGPUSceneRunVerifyLayout btbh_gpu_scene_run_table_layout =
    BTBH_GPU_SCENE_RUN_LAYOUT("BTBHGPUWorldDetailTableUniforms", btbh_gpu_scene_run_table_fields);
static const BTBHGPUSceneRunVerifyLayout btbh_gpu_scene_run_particle_layout =
    BTBH_GPU_SCENE_RUN_LAYOUT("BTBHGPUSceneParticleFrameUniforms", btbh_gpu_scene_run_particle_fields);
static const BTBHGPUSceneRunVerifyLayout btbh_gpu_scene_run_cover_layout =
    BTBH_GPU_SCENE_RUN_LAYOUT("BTBHGPUCoverUniforms", btbh_gpu_scene_run_cover_fields);
static const BTBHGPUSceneRunVerifyLayout btbh_gpu_scene_run_volume_in_layout =
    BTBH_GPU_SCENE_RUN_LAYOUT("BTBHVolumeInUniforms", btbh_gpu_scene_run_volume_in_fields);

#undef BTBH_GPU_SCENE_RUN_LAYOUT
#undef BTBH_GPU_SCENE_RUN_FIELD

/* What the pass holds: the last block pushed to each uniform slot and the last bindings, in this pass. */
typedef struct BTBHGPUSceneRunVerifyBlock {
    const BTBHGPUSceneRunVerifyLayout *layout;
    uint32_t size;  /* 0: nothing pushed to the slot in this pass */
    uint8_t data[BTBH_GPU_SCENE_RUN_VERIFY_BLOCK_CAPACITY];
} BTBHGPUSceneRunVerifyBlock;

struct BTBHGPUSceneRunVerify {
    BTBHGPUWindow *window;
    BTBHGPUSceneTelemetryReport *telemetry;
    const char *pass_name;
    uint32_t batch_index;
    bool checking;
    BTBHGPUSceneRunVerifyBlock vertex_uniforms[BTBH_GPU_SCENE_RUN_VERIFY_VERTEX_SLOTS];
    BTBHGPUSceneRunVerifyBlock fragment_uniforms[BTBH_GPU_SCENE_RUN_VERIFY_FRAGMENT_SLOTS];
    SDL_GPUTextureSamplerBinding vertex_samplers[BTBH_GPU_SCENE_RUN_VERIFY_SAMPLERS];
    uint32_t vertex_sampler_count;
    SDL_GPUTextureSamplerBinding fragment_samplers[BTBH_GPU_SCENE_RUN_VERIFY_SAMPLERS];
    uint32_t fragment_sampler_count;
    SDL_GPUBuffer *vertex_storage_buffers[BTBH_GPU_SCENE_RUN_VERIFY_STORAGE_BUFFERS];
    uint32_t vertex_storage_buffer_count;
    uint8_t stencil_reference;
    bool stencil_reference_set;
};

/* The window's state for this present when the mode is on, made the first time (NULL when it is off, or when it
   can't be made: the present then draws with runs, unchecked). */
static BTBHGPUSceneRunVerify *btbh_gpu_scene_run_verify_prepare(
    BTBHGPUWindow *window,
    BTBHGPUSceneRuntime *runtime,
    BTBHGPUSceneTelemetryReport *telemetry,
    BTBHGPUSceneRunsMode mode
) {
    if (mode != BTBH_GPU_SCENE_RUNS_VERIFY || window == NULL || runtime == NULL) {
        return NULL;
    }
    if (runtime->run_verify == NULL) {
        runtime->run_verify = (BTBHGPUSceneRunVerify *)calloc(1u, sizeof(*runtime->run_verify));
        if (runtime->run_verify == NULL) {
            return NULL;
        }
    }
    runtime->run_verify->window = window;
    runtime->run_verify->telemetry = telemetry;
    return runtime->run_verify;
}

/* A pass that encodes batches begins: it holds nothing yet. */
static void btbh_gpu_scene_run_verify_begin_pass(BTBHGPUSceneRunVerify *verify, const char *pass_name) {
    if (verify == NULL) {
        return;
    }
    verify->pass_name = pass_name;
    verify->checking = false;
    for (uint32_t slot = 0u; slot < BTBH_GPU_SCENE_RUN_VERIFY_VERTEX_SLOTS; ++slot) {
        verify->vertex_uniforms[slot].size = 0u;
    }
    for (uint32_t slot = 0u; slot < BTBH_GPU_SCENE_RUN_VERIFY_FRAGMENT_SLOTS; ++slot) {
        verify->fragment_uniforms[slot].size = 0u;
    }
    verify->vertex_sampler_count = 0u;
    verify->fragment_sampler_count = 0u;
    verify->vertex_storage_buffer_count = 0u;
    verify->stencil_reference_set = false;
}

/* A geometry's batch state: recorded (it starts a run or has none) or checked (it continues one). */
BTBH_GPU_SCENE_RUN_INLINE void btbh_gpu_scene_run_verify_draw(
    BTBHGPUSceneRunVerify *verify,
    uint32_t batch_index,
    bool checking
) {
    if (verify == NULL) {
        return;
    }
    verify->batch_index = batch_index;
    verify->checking = checking;
    if (checking) {
        verify->telemetry->run_verify_draw_count += 1u;
        verify->window->scene_run_verify.checked_draw_count += 1u;
    }
}

BTBH_GPU_SCENE_RUN_NOINLINE void btbh_gpu_scene_run_verify_mismatch(
    BTBHGPUSceneRunVerify *verify,
    const char *what,
    const char *detail
) {
    verify->telemetry->run_verify_mismatch_count += 1u;
    BTBHGPUSceneRunVerifyReport *totals = &verify->window->scene_run_verify;
    totals->mismatch_count += 1u;
    if (totals->mismatch_count <= BTBH_GPU_SCENE_RUN_VERIFY_LOG_LIMIT) {
        SDL_Log(
            "BTBH_GPU_SCENE_RUNS=verify: mismatch in the %s pass, batch %u: %s%s%s",
            verify->pass_name != NULL ? verify->pass_name : "scene",
            verify->batch_index,
            what,
            detail != NULL && detail[0] != '\0' ? ": " : "",
            detail != NULL ? detail : ""
        );
        if (totals->mismatch_count == BTBH_GPU_SCENE_RUN_VERIFY_LOG_LIMIT) {
            SDL_Log(
                "BTBH_GPU_SCENE_RUNS=verify: %u mismatches logged; the window counts the rest without logging them",
                BTBH_GPU_SCENE_RUN_VERIFY_LOG_LIMIT
            );
        }
    }
}

/* Records a block about to be pushed (true: push it), or compares it with the block the slot holds (false). */
BTBH_GPU_SCENE_RUN_NOINLINE bool btbh_gpu_scene_run_verify_block(
    BTBHGPUSceneRunVerify *verify,
    BTBHGPUSceneRunVerifyBlock *held,
    const char *stage,
    uint32_t slot,
    const void *data,
    uint32_t size,
    const BTBHGPUSceneRunVerifyLayout *layout
) {
    const uint32_t kept = size < BTBH_GPU_SCENE_RUN_VERIFY_BLOCK_CAPACITY ? size : BTBH_GPU_SCENE_RUN_VERIFY_BLOCK_CAPACITY;
    if (!verify->checking) {
        (void)memcpy(held->data, data, kept);
        held->size = size;
        held->layout = layout;
        return true;
    }
    char what[160];
    char detail[256];
    (void)snprintf(what, sizeof(what), "%s uniform slot %u (%s)", stage, slot, layout != NULL ? layout->name : "block");
    if (held->size == 0u) {
        btbh_gpu_scene_run_verify_mismatch(verify, what, "the run's first batch pushed none");
        return false;
    }
    if (held->size != size || held->layout != layout) {
        (void)snprintf(
            detail,
            sizeof(detail),
            "%u bytes (%s) against the %u held (%s)",
            size,
            layout != NULL ? layout->name : "block",
            held->size,
            held->layout != NULL ? held->layout->name : "block"
        );
        btbh_gpu_scene_run_verify_mismatch(verify, what, detail);
        return false;
    }
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t first = 0u;
    while (first < kept && bytes[first] == held->data[first]) {
        first += 1u;
    }
    if (first == kept) {
        return false;
    }
    const char *field = "?";
    uint32_t field_offset = 0u;
    if (layout != NULL) {
        for (uint32_t index = 0u; index < layout->field_count; ++index) {
            if (layout->fields[index].offset <= first) {
                field = layout->fields[index].name;
                field_offset = layout->fields[index].offset;
            }
        }
    }
    (void)snprintf(detail, sizeof(detail), "%s (+%u), byte %u of %u", field, first - field_offset, first, size);
    btbh_gpu_scene_run_verify_mismatch(verify, what, detail);
    return false;
}

BTBH_GPU_SCENE_RUN_INLINE void btbh_gpu_scene_run_push_vertex_uniforms(
    BTBHGPUSceneRunVerify *verify,
    SDL_GPUCommandBuffer *command,
    uint32_t slot,
    const void *data,
    uint32_t size,
    const BTBHGPUSceneRunVerifyLayout *layout
) {
    if (verify != NULL && slot < BTBH_GPU_SCENE_RUN_VERIFY_VERTEX_SLOTS &&
        !btbh_gpu_scene_run_verify_block(verify, &verify->vertex_uniforms[slot], "vertex", slot, data, size, layout)) {
        return;
    }
    SDL_PushGPUVertexUniformData(command, slot, data, size);
}

BTBH_GPU_SCENE_RUN_INLINE void btbh_gpu_scene_run_push_fragment_uniforms(
    BTBHGPUSceneRunVerify *verify,
    SDL_GPUCommandBuffer *command,
    uint32_t slot,
    const void *data,
    uint32_t size,
    const BTBHGPUSceneRunVerifyLayout *layout
) {
    if (verify != NULL && slot < BTBH_GPU_SCENE_RUN_VERIFY_FRAGMENT_SLOTS &&
        !btbh_gpu_scene_run_verify_block(verify, &verify->fragment_uniforms[slot], "fragment", slot, data, size, layout)) {
        return;
    }
    SDL_PushGPUFragmentUniformData(command, slot, data, size);
}

/* Records bindings from slot 0 about to be made (true: make them), or compares them with those held (false). */
BTBH_GPU_SCENE_RUN_NOINLINE bool btbh_gpu_scene_run_verify_bindings(
    BTBHGPUSceneRunVerify *verify,
    void *held,
    uint32_t *held_count,
    const void *bindings,
    uint32_t count,
    size_t binding_size,
    uint32_t capacity,
    const char *what
) {
    const uint32_t kept = count < capacity ? count : capacity;
    if (!verify->checking) {
        (void)memcpy(held, bindings, binding_size * kept);
        *held_count = count;
        return true;
    }
    if (*held_count != count) {
        char detail[96];
        (void)snprintf(detail, sizeof(detail), "%u bound against the %u held", count, *held_count);
        btbh_gpu_scene_run_verify_mismatch(verify, what, detail);
        return false;
    }
    for (uint32_t index = 0u; index < kept; ++index) {
        if (memcmp(
                (const uint8_t *)bindings + binding_size * index,
                (const uint8_t *)held + binding_size * index,
                binding_size
            ) != 0) {
            char detail[64];
            (void)snprintf(detail, sizeof(detail), "slot %u differs", index);
            btbh_gpu_scene_run_verify_mismatch(verify, what, detail);
            return false;
        }
    }
    return false;
}

BTBH_GPU_SCENE_RUN_INLINE void btbh_gpu_scene_run_bind_fragment_samplers(
    BTBHGPUSceneRunVerify *verify,
    SDL_GPURenderPass *pass,
    const SDL_GPUTextureSamplerBinding *bindings,
    uint32_t count
) {
    if (verify != NULL &&
        !btbh_gpu_scene_run_verify_bindings(
            verify,
            verify->fragment_samplers,
            &verify->fragment_sampler_count,
            bindings,
            count,
            sizeof(bindings[0]),
            BTBH_GPU_SCENE_RUN_VERIFY_SAMPLERS,
            "fragment samplers"
        )) {
        return;
    }
    SDL_BindGPUFragmentSamplers(pass, 0u, bindings, count);
}

BTBH_GPU_SCENE_RUN_INLINE void btbh_gpu_scene_run_bind_vertex_samplers(
    BTBHGPUSceneRunVerify *verify,
    SDL_GPURenderPass *pass,
    const SDL_GPUTextureSamplerBinding *bindings,
    uint32_t count
) {
    if (verify != NULL &&
        !btbh_gpu_scene_run_verify_bindings(
            verify,
            verify->vertex_samplers,
            &verify->vertex_sampler_count,
            bindings,
            count,
            sizeof(bindings[0]),
            BTBH_GPU_SCENE_RUN_VERIFY_SAMPLERS,
            "vertex samplers"
        )) {
        return;
    }
    SDL_BindGPUVertexSamplers(pass, 0u, bindings, count);
}

BTBH_GPU_SCENE_RUN_INLINE void btbh_gpu_scene_run_bind_vertex_storage_buffers(
    BTBHGPUSceneRunVerify *verify,
    SDL_GPURenderPass *pass,
    SDL_GPUBuffer *const *buffers,
    uint32_t count
) {
    if (verify != NULL &&
        !btbh_gpu_scene_run_verify_bindings(
            verify,
            verify->vertex_storage_buffers,
            &verify->vertex_storage_buffer_count,
            buffers,
            count,
            sizeof(buffers[0]),
            BTBH_GPU_SCENE_RUN_VERIFY_STORAGE_BUFFERS,
            "vertex storage buffers"
        )) {
        return;
    }
    SDL_BindGPUVertexStorageBuffers(pass, 0u, buffers, count);
}

/* Records the stencil reference about to be set (true: set it), or compares it with the one held (false). */
BTBH_GPU_SCENE_RUN_NOINLINE bool btbh_gpu_scene_run_verify_stencil(BTBHGPUSceneRunVerify *verify, uint8_t reference) {
    if (!verify->checking) {
        verify->stencil_reference = reference;
        verify->stencil_reference_set = true;
        return true;
    }
    if (!verify->stencil_reference_set || verify->stencil_reference != reference) {
        char detail[64];
        (void)snprintf(detail, sizeof(detail), "%u against the %u held", reference, verify->stencil_reference);
        btbh_gpu_scene_run_verify_mismatch(verify, "stencil reference", detail);
    }
    return false;
}

BTBH_GPU_SCENE_RUN_INLINE void btbh_gpu_scene_run_set_stencil_reference(
    BTBHGPUSceneRunVerify *verify,
    SDL_GPURenderPass *pass,
    uint8_t reference
) {
    if (verify != NULL && !btbh_gpu_scene_run_verify_stencil(verify, reference)) {
        return;
    }
    SDL_SetGPUStencilReference(pass, reference);
}

/* A checking draw's pipeline against the one the pass has bound (a recording draw binds as the pass always did). */
static void btbh_gpu_scene_run_verify_pipeline(
    BTBHGPUSceneRunVerify *verify,
    const SDL_GPUGraphicsPipeline *pipeline,
    const SDL_GPUGraphicsPipeline *bound
) {
    if (pipeline != bound) {
        btbh_gpu_scene_run_verify_mismatch(verify, "pipeline", "another pipeline than the one bound");
    }
}

/* The buffers and ranges a batch's geometry draws from: a model's primitive, or a custom mesh, in buffers of its own
   (vertex_base and first_index 0) or in the window's shared ones (BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS, RFC 0011). */
typedef struct BTBHGPUSceneGeometryDraw {
    SDL_GPUBuffer *vertex_buffer;
    SDL_GPUBuffer *index_buffer;
    uint32_t vertex_count;
    uint32_t index_count;
    uint32_t first_index;
    int32_t vertex_base;
} BTBHGPUSceneGeometryDraw;

static BTBHGPUSceneGeometryDraw btbh_gpu_scene_geometry_draw(
    const BTBHGPUSceneGeometryBatch *batch,
    uint32_t geometry_index
) {
    BTBHGPUSceneGeometryDraw draw;
    if (batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL) {
        const BTBHGPUModelPrimitive *primitive = &batch->model->primitives[geometry_index];
        draw.vertex_buffer = primitive->vertex_buffer;
        draw.index_buffer = primitive->index_buffer;
        draw.vertex_count = primitive->vertex_count;
        draw.index_count = primitive->index_count;
        draw.first_index = primitive->first_index;
        draw.vertex_base = primitive->vertex_base;
    } else {
        const BTBHGPUCustomMesh *mesh = batch->custom_mesh;
        draw.vertex_buffer = mesh->vertex_buffer;
        draw.index_buffer = mesh->index_buffer;
        draw.vertex_count = mesh->vertex_count;
        draw.index_count = mesh->index_count;
        draw.first_index = mesh->first_index;
        draw.vertex_base = mesh->vertex_base;
    }
    return draw;
}

typedef struct BTBHGPUSceneAnimationSample {
    const BTBHGPUAnimationLibrary *library;
    const BTBHGPUAnimationPose *pose;
    uint32_t animation_index;
    uint32_t animation_time_bits;
    uint32_t skin_index;
    uint32_t joint_count;
    uint32_t bone_offset;
} BTBHGPUSceneAnimationSample;

static uint32_t btbh_gpu_scene_float_bits(float value) {
    uint32_t bits = 0u;
    (void)memcpy(&bits, &value, sizeof(bits));
    return bits;
}

/* ---- The opaque pass's front-to-back order (BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK) ---- */

/* The opaque pass draws a batch that is neither transparent nor refracting (as the geometry phases sort them). */
static bool btbh_gpu_scene_batch_draws_opaque(
    const BTBHGPUSceneGeometryBatch *batch
) {
    return batch->surface_variant != BTBH_GPU_SCENE_SURFACE_REFRACT &&
        !btbh_gpu_scene_uses_transparent_pass(
            batch->blend_mode,
            batch->transparency_enabled != 0u
        );
}

/* Whether the order may move an opaque batch: with depth LESS and the stencil off, what it leaves in the
   targets doesn't depend on what was drawn before it (the nearest surface shows, whoever drew first), and the
   host didn't pin it. LESS_EQUAL too when the host asked (FRONT_TO_BACK_LESS_EQUAL: it pins coplanar overlays
   itself). Its depth must be known too (btbh_gpu_scene_batch_view_depth). */
static bool btbh_gpu_scene_batch_movable(
    const BTBHGPUSceneGeometryBatch *batch,
    bool move_less_equal
) {
    BTBHGPUSceneStencilVariant stencil_variant;
    return (batch->flags & BTBH_GPU_SCENE_BATCH_KEEP_ORDER) == 0u &&
        (batch->depth_compare == BTBH_GPU_SCENE_DEPTH_LESS ||
         (move_less_equal && batch->depth_compare == BTBH_GPU_SCENE_DEPTH_LESS_EQUAL)) &&
        btbh_gpu_scene_stencil_variant(batch, &stencil_variant) &&
        stencil_variant == BTBH_GPU_SCENE_STENCIL_DISABLED &&
        batch->instance_buffer == NULL;
}

/* The view depth a batch sorts by: of its geometry's bounds' centre, through each of its transient instances,
   averaged (depth is affine in the position, so this is the depth of the instances' mean centre). A lifted batch's
   centres are lifted by its heightfield's CPU heights where they stand (RFC 0012). False when it can't be known
   cheaply: instances in a persistent buffer, a custom mesh without valid bounds. */
static bool btbh_gpu_scene_batch_view_depth(
    const BTBHGPUSceneGeometryBatch *batch,
    const float *instances,
    const float depth_row[4],
    float *depth
) {
    const float *minimum = NULL;
    const float *maximum = NULL;
    if (batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL) {
        minimum = batch->model->minimum;
        maximum = batch->model->maximum;
    } else if (batch->custom_mesh->bounds_valid) {
        minimum = batch->custom_mesh->minimum;
        maximum = batch->custom_mesh->maximum;
    }
    if (minimum == NULL ||
        instances == NULL ||
        batch->instance_buffer != NULL ||
        batch->instance_count == 0u) {
        return false;
    }
    const float centre[3] = {
        0.5f * (minimum[0] + maximum[0]),
        0.5f * (minimum[1] + maximum[1]),
        0.5f * (minimum[2] + maximum[2])
    };
    /* The instance transform is column-major (translation in 12-14), as the vertex shader reads it. */
    const float *record =
        instances + (size_t)batch->first_instance * BTBH_GPU_SCENE_INSTANCE_FLOATS;
    const BTBHGPUSceneHeightLift *lift = btbh_gpu_height_lift_active(batch) ? batch->height_lift : NULL;
    double sum = 0.0;
    for (uint32_t index = 0u; index < batch->instance_count; ++index) {
        const float x = record[0] * centre[0] + record[4] * centre[1] +
            record[8] * centre[2] + record[12];
        float y = record[1] * centre[0] + record[5] * centre[1] +
            record[9] * centre[2] + record[13];
        const float z = record[2] * centre[0] + record[6] * centre[1] +
            record[10] * centre[2] + record[14];
        if (lift != NULL) {
            y += btbh_gpu_height_lift_height(lift, lift->heightfield->heights, lift->heightfield->width,
                lift->heightfield->height, x, z);
        }
        sum += (double)(depth_row[0] * x + depth_row[1] * y +
            depth_row[2] * z + depth_row[3]);
        record += BTBH_GPU_SCENE_INSTANCE_FLOATS;
    }
    const float mean = (float)(sum / (double)batch->instance_count);
    if (!isfinite(mean)) {
        return false;
    }
    *depth = mean;
    return true;
}

/* Sorts `count` keys ascending: insertion sort in runs of 16, then bottom-up merges through `buffer`. */
static void btbh_gpu_scene_sort_keys(
    uint64_t *keys,
    uint64_t *buffer,
    uint32_t count
) {
    const size_t run = 16u;
    for (size_t start = 0u; start < count; start += run) {
        const size_t end = SDL_min(start + run, (size_t)count);
        for (size_t index = start + 1u; index < end; ++index) {
            const uint64_t key = keys[index];
            size_t slot = index;
            while (slot > start && keys[slot - 1u] > key) {
                keys[slot] = keys[slot - 1u];
                slot -= 1u;
            }
            keys[slot] = key;
        }
    }
    uint64_t *source = keys;
    uint64_t *target = buffer;
    for (size_t width = run; width < count; width *= 2u) {
        for (size_t start = 0u; start < count; start += 2u * width) {
            const size_t middle = SDL_min(start + width, (size_t)count);
            const size_t end = SDL_min(start + 2u * width, (size_t)count);
            size_t left = start;
            size_t right = middle;
            size_t out = start;
            while (left < middle && right < end) {
                target[out++] = source[left] <= source[right]
                    ? source[left++]
                    : source[right++];
            }
            while (left < middle) {
                target[out++] = source[left++];
            }
            while (right < end) {
                target[out++] = source[right++];
            }
        }
        uint64_t *swap = source;
        source = target;
        target = swap;
    }
    if (source != keys) {
        (void)memcpy(keys, source, sizeof(uint64_t) * count);
    }
}

/* Sorts the run of movable batches gathered in keys[0..run_count) and appends it to the order. */
static uint32_t btbh_gpu_scene_flush_opaque_run(
    uint64_t *keys,
    uint64_t *buffer,
    uint32_t run_count,
    uint32_t *order,
    uint32_t order_count
) {
    btbh_gpu_scene_sort_keys(keys, buffer, run_count);
    for (uint32_t index = 0u; index < run_count; ++index) {
        order[order_count++] = (uint32_t)(keys[index] & UINT32_MAX);
    }
    return order_count;
}

uint32_t btbh_gpu_scene_opaque_order(
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *scene_visibility,
    uint32_t batch_count,
    const float *instances,
    const float view_projection[16],
    bool move_less_equal,
    uint32_t *order,
    uint64_t *scratch
) {
    /* Perspective: clip w grows with the distance in front of the camera. Orthographic (clip w constant):
       clip z does (0 near to 1 far, as the LESS test reads it). The matrix is column-major. */
    const uint32_t row =
        fabsf(view_projection[3]) + fabsf(view_projection[7]) +
            fabsf(view_projection[11]) > 0.0f
            ? 3u
            : 2u;
    const float depth_row[4] = {
        view_projection[row],
        view_projection[4u + row],
        view_projection[8u + row],
        view_projection[12u + row]
    };
    uint64_t *keys = scratch;
    uint64_t *buffer = scratch + batch_count;
    uint32_t order_count = 0u;
    uint32_t run_count = 0u;
    for (uint32_t index = 0u; index < batch_count; ++index) {
        const BTBHGPUSceneGeometryBatch *batch = &batches[index];
        if ((scene_visibility != NULL && scene_visibility[index] == 0u) ||
            !btbh_gpu_scene_batch_draws_opaque(batch)) {
            continue;
        }
        float depth = 0.0f;
        if (btbh_gpu_scene_batch_movable(batch, move_less_equal) &&
            btbh_gpu_scene_batch_view_depth(batch, instances, depth_row, &depth)) {
            /* The key: the depth's bits ordered as the floats are, then the index (stable, and unique). */
            const uint32_t bits = btbh_gpu_scene_float_bits(depth);
            const uint32_t ordered =
                (bits & 0x80000000u) != 0u ? ~bits : bits | 0x80000000u;
            keys[run_count++] = ((uint64_t)ordered << 32u) | index;
            continue;
        }
        /* It keeps its place: the run before it sorts on its own. */
        order_count = btbh_gpu_scene_flush_opaque_run(
            keys,
            buffer,
            run_count,
            order,
            order_count
        );
        run_count = 0u;
        order[order_count++] = index;
    }
    return btbh_gpu_scene_flush_opaque_run(
        keys,
        buffer,
        run_count,
        order,
        order_count
    );
}

static bool btbh_gpu_scene_ensure_opaque_order(
    BTBHGPUSceneRuntime *runtime,
    uint32_t batch_count
) {
    if (batch_count <= runtime->opaque_order_capacity) {
        return true;
    }
    if ((size_t)batch_count > SIZE_MAX / (2u * sizeof(uint64_t))) {
        return false;
    }
    uint32_t *order = (uint32_t *)realloc(
        runtime->opaque_order,
        sizeof(uint32_t) * batch_count
    );
    if (order == NULL) {
        return false;
    }
    runtime->opaque_order = order;
    uint32_t *geometry_base = (uint32_t *)realloc(
        runtime->opaque_geometry_base,
        sizeof(uint32_t) * batch_count
    );
    if (geometry_base == NULL) {
        return false;
    }
    runtime->opaque_geometry_base = geometry_base;
    uint64_t *keys = (uint64_t *)realloc(
        runtime->opaque_order_keys,
        2u * sizeof(uint64_t) * batch_count
    );
    if (keys == NULL) {
        return false;
    }
    runtime->opaque_order_keys = keys;
    runtime->opaque_order_capacity = batch_count;
    return true;
}

static bool btbh_gpu_scene_animation_sample_matches(
    const BTBHGPUSceneAnimationSample *sample,
    const BTBHGPUSceneGeometryBatch *batch,
    uint32_t skin_index,
    uint32_t joint_count
) {
    if (
        sample->skin_index != skin_index ||
        sample->joint_count != joint_count
    ) {
        return false;
    }
    if (batch->animation_pose != NULL) {
        return sample->pose == batch->animation_pose;
    }
    return
        sample->pose == NULL &&
        sample->library == batch->animation_library &&
        sample->animation_index == batch->animation_index &&
        sample->animation_time_bits ==
            btbh_gpu_scene_float_bits(batch->animation_time);
}

/* Where the frame's samples are looked up (since 0.16.0; a scan of every sample before): a hash of what
   btbh_gpu_scene_animation_sample_matches compares, the pose alone for a batch with one. */
static uint32_t btbh_gpu_scene_animation_sample_hash(
    const BTBHGPUSceneGeometryBatch *batch,
    uint32_t skin_index,
    uint32_t joint_count
) {
    uint64_t hash = 0u;
    if (batch->animation_pose != NULL) {
        hash = (uint64_t)(uintptr_t)batch->animation_pose;
    } else {
        hash = (uint64_t)(uintptr_t)batch->animation_library ^
            ((((uint64_t)batch->animation_index << 32u) |
              btbh_gpu_scene_float_bits(batch->animation_time)) *
             0x9e3779b97f4a7c15ull);
    }
    hash = (hash ^ (((uint64_t)skin_index << 32u) | joint_count)) *
        0xbf58476d1ce4e5b9ull;
    hash ^= hash >> 31u;
    hash *= 0x94d049bb133111ebull;
    hash ^= hash >> 29u;
    return (uint32_t)hash;
}

/* Temporal frames: points each skinned geometry's previous offset at its pose's palette from the previous
   temporal frame, appended after this frame's palettes (matrices has room for twice the current bones),
   then keeps this frame's pose palettes for the next. A pose without one keeps its current palette, so
   its skeleton draws no motion of its own. */
static void btbh_gpu_scene_apply_temporal_palettes(
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneAnimationSample *samples,
    uint32_t sample_count,
    const uint32_t *offsets,
    uint32_t *previous_offsets,
    uint32_t geometry_count,
    float *matrices,
    uint32_t *bone_index
) {
    for (uint32_t sample_index = 0u; sample_index < sample_count; ++sample_index) {
        const BTBHGPUSceneAnimationSample *sample = &samples[sample_index];
        if (sample->pose == NULL) {
            continue;
        }
        for (uint32_t entry_index = 0u;
             entry_index < runtime->temporal_palette_count;
             ++entry_index) {
            const BTBHGPUSceneTemporalPalette *entry =
                &runtime->temporal_palettes[entry_index];
            if (entry->pose != sample->pose ||
                entry->skin_index != sample->skin_index ||
                entry->joint_count != sample->joint_count) {
                continue;
            }
            if (sample->joint_count > UINT32_MAX - *bone_index) {
                break;
            }
            (void)memcpy(
                &matrices[(size_t)*bone_index * 16u],
                &runtime->temporal_palette_matrices[(size_t)entry->first_matrix * 16u],
                (size_t)sample->joint_count * 16u * sizeof(float)
            );
            for (uint32_t geometry = 0u; geometry < geometry_count; ++geometry) {
                if (offsets[geometry] == sample->bone_offset) {
                    previous_offsets[geometry] = *bone_index;
                }
            }
            *bone_index += sample->joint_count;
            break;
        }
    }

    uint32_t palette_count = 0u;
    size_t matrix_count = 0u;
    for (uint32_t sample_index = 0u; sample_index < sample_count; ++sample_index) {
        if (samples[sample_index].pose != NULL) {
            palette_count += 1u;
            matrix_count += samples[sample_index].joint_count;
        }
    }
    runtime->temporal_palette_count = 0u;
    if (palette_count == 0u || matrix_count > UINT32_MAX) {
        return;
    }
    if (runtime->temporal_palette_capacity < palette_count) {
        BTBHGPUSceneTemporalPalette *grown = realloc(
            runtime->temporal_palettes,
            (size_t)palette_count * sizeof(*grown)
        );
        if (grown == NULL) {
            return;
        }
        runtime->temporal_palettes = grown;
        runtime->temporal_palette_capacity = palette_count;
    }
    if (runtime->temporal_palette_matrix_capacity < matrix_count) {
        float *grown = realloc(
            runtime->temporal_palette_matrices,
            matrix_count * 16u * sizeof(float)
        );
        if (grown == NULL) {
            return;
        }
        runtime->temporal_palette_matrices = grown;
        runtime->temporal_palette_matrix_capacity = (uint32_t)matrix_count;
    }
    uint32_t first_matrix = 0u;
    for (uint32_t sample_index = 0u; sample_index < sample_count; ++sample_index) {
        const BTBHGPUSceneAnimationSample *sample = &samples[sample_index];
        if (sample->pose == NULL) {
            continue;
        }
        (void)memcpy(
            &runtime->temporal_palette_matrices[(size_t)first_matrix * 16u],
            &matrices[(size_t)sample->bone_offset * 16u],
            (size_t)sample->joint_count * 16u * sizeof(float)
        );
        BTBHGPUSceneTemporalPalette *entry =
            &runtime->temporal_palettes[runtime->temporal_palette_count];
        entry->pose = sample->pose;
        entry->skin_index = sample->skin_index;
        entry->joint_count = sample->joint_count;
        entry->first_matrix = first_matrix;
        runtime->temporal_palette_count += 1u;
        first_matrix += sample->joint_count;
    }
}

/* bone_offsets holds each geometry's palette offset (UINT32_MAX when it is not skinned), then, at
   geometry_count + index, the palette the previous temporal frame drew it with (the same offset outside
   temporal frames). temporal_runtime is the runtime while the frame renders temporally, NULL otherwise.
   palette_cache is the window's kept palettes (since 0.16.0; NULL: every palette is sampled): a sample whose palette
   is kept copies it, and a sampled palette is kept. */
static bool btbh_gpu_scene_prepare_bones(
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    uint32_t **bone_offsets,
    uint32_t *geometry_count,
    float **bone_matrices,
    uint32_t *bone_count,
    bool detailed_telemetry,
    BTBHGPUSceneTelemetryReport *telemetry,
    BTBHGPUSceneRuntime *temporal_runtime,
    BTBHGPUBonePaletteCache **palette_cache_slot
) {
    const uint64_t count_started_ticks = detailed_telemetry
        ? SDL_GetTicksNS()
        : 0u;
    uint32_t total_geometry_count = 0u;
    uint32_t total_animated_geometry_count = 0u;
    uint32_t total_bone_count = 0u;
    for (uint32_t batch_index = 0u;
         batch_index < batch_count;
         batch_index += 1u) {
        const BTBHGPUSceneGeometryBatch *batch = &batches[batch_index];
        const uint32_t batch_geometry_count =
            batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                ? batch->model->primitive_count
                : 1u;
        for (uint32_t primitive_index = 0u;
             primitive_index < batch_geometry_count;
             primitive_index += 1u) {
            if (!btbh_gpu_scene_batch_uses_geometry(
                    batch,
                    primitive_index
                )) {
                continue;
            }
            if (total_geometry_count == UINT32_MAX) {
                return false;
            }
            total_geometry_count += 1u;
            if (
                batch->animation_pose == NULL &&
                batch->animation_library == NULL
            ) {
                continue;
            }
            const int32_t skin_index =
                batch->model->primitives[primitive_index].skin_index;
            if (skin_index < 0) {
                continue;
            }
            const uint32_t joint_count =
                batch->animation_pose != NULL
                    ? btbh_gpu_animation_pose_skin_joint_count(
                        batch->animation_pose,
                        (uint32_t)skin_index
                    )
                    : btbh_gpu_animation_library_skin_joint_count(
                        batch->animation_library,
                        (uint32_t)skin_index
                    );
            if (
                joint_count == 0u ||
                joint_count > UINT32_MAX - total_bone_count
            ) {
                return false;
            }
            total_animated_geometry_count += 1u;
            total_bone_count += joint_count;
        }
    }
    const uint64_t count_finished_ticks = detailed_telemetry
        ? SDL_GetTicksNS()
        : 0u;
    if (detailed_telemetry) {
        telemetry->cpu_prepare_bone_count_milliseconds =
            (double)(count_finished_ticks - count_started_ticks) /
            1000000.0;
    }
    /* Temporal frames also hold the previous palettes: at most one per current one. */
    const size_t matrix_capacity =
        (size_t)total_bone_count * (temporal_runtime != NULL ? 2u : 1u);
    if (
        total_geometry_count == 0u ||
        (size_t)total_geometry_count >
            SIZE_MAX / (sizeof(uint32_t) * 2u) ||
        (size_t)total_animated_geometry_count >
            SIZE_MAX / sizeof(BTBHGPUSceneAnimationSample) ||
        matrix_capacity >
            SIZE_MAX / (sizeof(float) * 16u)
    ) {
        return false;
    }
    uint32_t *offsets = malloc(
        (size_t)total_geometry_count * 2u * sizeof(*offsets)
    );
    float *matrices = total_bone_count > 0u
        ? malloc(
            matrix_capacity *
            sizeof(float) *
            16u
        )
        : NULL;
    BTBHGPUSceneAnimationSample *samples =
        total_animated_geometry_count > 0u
            ? malloc(
                (size_t)total_animated_geometry_count *
                sizeof(*samples)
            )
            : NULL;
    /* The samples' hash table: a power of two of slots, at least twice the animated geometries, UINT32_MAX empty. */
    size_t sample_table_size = 16u;
    while (sample_table_size < (size_t)total_animated_geometry_count * 2u &&
           sample_table_size <= SIZE_MAX / (2u * sizeof(uint32_t))) {
        sample_table_size *= 2u;
    }
    uint32_t *sample_table =
        total_animated_geometry_count > 0u &&
                sample_table_size >= (size_t)total_animated_geometry_count * 2u &&
                sample_table_size <= UINT32_MAX
            ? malloc(sample_table_size * sizeof(*sample_table))
            : NULL;
    if (
        offsets == NULL ||
        (total_bone_count > 0u && matrices == NULL) ||
        (
            total_animated_geometry_count > 0u &&
            (samples == NULL || sample_table == NULL)
        )
    ) {
        free(sample_table);
        free(samples);
        free(matrices);
        free(offsets);
        return false;
    }
    const uint32_t sample_table_mask = (uint32_t)(sample_table_size - 1u);
    BTBHGPUBonePaletteCache *palette_cache = NULL;
    if (total_animated_geometry_count > 0u) {
        (void)memset(sample_table, 0xff, sample_table_size * sizeof(*sample_table));
        palette_cache = btbh_gpu_bone_palette_cache_begin(palette_cache_slot, false, true);
    } else if (palette_cache_slot != NULL && *palette_cache_slot != NULL) {
        /* No skin: the kept palettes still age (a target-only host's scenes count uses too). */
        (void)btbh_gpu_bone_palette_cache_begin(palette_cache_slot, false, false);
    }
    const uint64_t allocation_finished_ticks = detailed_telemetry
        ? SDL_GetTicksNS()
        : 0u;
    if (detailed_telemetry) {
        telemetry->cpu_prepare_bone_allocate_milliseconds =
            (double)(
                allocation_finished_ticks - count_finished_ticks
            ) /
            1000000.0;
    }

    uint32_t geometry_index = 0u;
    uint32_t bone_index = 0u;
    uint32_t sample_count = 0u;
    uint32_t palette_hit_count = 0u;
    bool valid = true;
    for (uint32_t batch_index = 0u;
         valid && batch_index < batch_count;
         batch_index += 1u) {
        const BTBHGPUSceneGeometryBatch *batch = &batches[batch_index];
        const uint32_t batch_geometry_count =
            batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                ? batch->model->primitive_count
                : 1u;
        for (uint32_t primitive_index = 0u;
             valid && primitive_index < batch_geometry_count;
             primitive_index += 1u) {
            if (!btbh_gpu_scene_batch_uses_geometry(
                    batch,
                    primitive_index
                )) {
                continue;
            }
            offsets[geometry_index] = UINT32_MAX;
            if (
                batch->animation_pose != NULL ||
                batch->animation_library != NULL
            ) {
                const int32_t skin_index =
                    batch->model->primitives[primitive_index].skin_index;
                if (skin_index >= 0) {
                    const uint32_t joint_count =
                        batch->animation_pose != NULL
                            ? btbh_gpu_animation_pose_skin_joint_count(
                                batch->animation_pose,
                                (uint32_t)skin_index
                            )
                            : btbh_gpu_animation_library_skin_joint_count(
                                batch->animation_library,
                                (uint32_t)skin_index
                            );
                    /* The frame's sample it shares (at most one matches: a sample is added only when none does), or
                       the empty slot it takes. */
                    uint32_t table_slot = btbh_gpu_scene_animation_sample_hash(
                        batch,
                        (uint32_t)skin_index,
                        joint_count
                    ) & sample_table_mask;
                    uint32_t matching_sample = UINT32_MAX;
                    while (sample_table[table_slot] != UINT32_MAX) {
                        if (btbh_gpu_scene_animation_sample_matches(
                                &samples[sample_table[table_slot]],
                                batch,
                                (uint32_t)skin_index,
                                joint_count
                            )) {
                            matching_sample = sample_table[table_slot];
                            break;
                        }
                        table_slot = (table_slot + 1u) & sample_table_mask;
                    }
                    if (matching_sample != UINT32_MAX) {
                        offsets[geometry_index] =
                            samples[matching_sample].bone_offset;
                    } else {
                        offsets[geometry_index] = bone_index;
                        float *palette = &matrices[(size_t)bone_index * 16u];
                        BTBHGPUBonePaletteKey palette_key;
                        const bool keyed =
                            palette_cache != NULL &&
                            btbh_gpu_bone_palette_key(
                                batch->animation_library,
                                batch->animation_pose,
                                batch->animation_index,
                                batch->animation_time,
                                (uint32_t)skin_index,
                                joint_count,
                                &palette_key
                            );
                        const float *kept = keyed
                            ? btbh_gpu_bone_palette_cache_find(palette_cache, &palette_key)
                            : NULL;
                        if (kept != NULL) {
                            (void)memcpy(
                                palette,
                                kept,
                                (size_t)joint_count * 16u * sizeof(float)
                            );
                            palette_hit_count += 1u;
                        } else {
                            valid = batch->animation_pose != NULL
                                ? btbh_gpu_animation_pose_sample_skin(
                                    batch->animation_pose,
                                    (uint32_t)skin_index,
                                    palette,
                                    joint_count
                                )
                                : btbh_gpu_animation_library_sample_skin(
                                    batch->animation_library,
                                    batch->animation_index,
                                    batch->animation_time,
                                    (uint32_t)skin_index,
                                    palette,
                                    joint_count
                                );
                            if (valid && keyed) {
                                btbh_gpu_bone_palette_cache_store(
                                    palette_cache,
                                    &palette_key,
                                    palette
                                );
                            }
                        }
                        if (valid) {
                            BTBHGPUSceneAnimationSample *sample =
                                &samples[sample_count];
                            sample->library =
                                batch->animation_library;
                            sample->pose = batch->animation_pose;
                            sample->animation_index =
                                batch->animation_index;
                            sample->animation_time_bits =
                                btbh_gpu_scene_float_bits(
                                    batch->animation_time
                                );
                            sample->skin_index =
                                (uint32_t)skin_index;
                            sample->joint_count = joint_count;
                            sample->bone_offset = bone_index;
                            sample_table[table_slot] = sample_count;
                            sample_count += 1u;
                            bone_index += joint_count;
                        }
                    }
                }
            }
            geometry_index += 1u;
        }
    }
    free(sample_table);
    if (!valid) {
        free(samples);
        free(matrices);
        free(offsets);
        return false;
    }
    uint32_t *previous_offsets = offsets + total_geometry_count;
    (void)memcpy(
        previous_offsets,
        offsets,
        (size_t)total_geometry_count * sizeof(*offsets)
    );
    if (temporal_runtime != NULL) {
        btbh_gpu_scene_apply_temporal_palettes(
            temporal_runtime,
            samples,
            sample_count,
            offsets,
            previous_offsets,
            total_geometry_count,
            matrices,
            &bone_index
        );
    }
    const uint64_t sample_finished_ticks = detailed_telemetry
        ? SDL_GetTicksNS()
        : 0u;
    if (detailed_telemetry) {
        telemetry->cpu_prepare_bone_sample_milliseconds =
            (double)(
                sample_finished_ticks - allocation_finished_ticks
            ) /
            1000000.0;
    }
    free(samples);
    *bone_offsets = offsets;
    *geometry_count = total_geometry_count;
    *bone_matrices = matrices;
    *bone_count = bone_index;
    telemetry->animated_geometry_count = total_animated_geometry_count;
    telemetry->animation_sample_count = sample_count;
    telemetry->animation_palette_cache_hit_count = palette_hit_count;
    telemetry->bone_matrix_count = bone_index;
    return true;
}

bool btbh_gpu_scene_prepare_bones_for_test(
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    BTBHGPUBonePaletteCache **palette_cache,
    uint32_t **bone_offsets,
    uint32_t *geometry_count,
    float **bone_matrices,
    uint32_t *bone_count,
    uint32_t *palette_hit_count
) {
    BTBHGPUSceneTelemetryReport telemetry;
    SDL_zero(telemetry);
    const bool prepared = btbh_gpu_scene_prepare_bones(
        batches,
        batch_count,
        bone_offsets,
        geometry_count,
        bone_matrices,
        bone_count,
        false,
        &telemetry,
        NULL,
        palette_cache
    );
    if (palette_hit_count != NULL) {
        *palette_hit_count = telemetry.animation_palette_cache_hit_count;
    }
    return prepared;
}

bool btbh_gpu_scene_lighting_valid(
    const BTBHGPUSceneLighting *lighting
) {
    if (lighting == NULL ||
        !isfinite(lighting->ambient_red) ||
        !isfinite(lighting->ambient_green) ||
        !isfinite(lighting->ambient_blue) ||
        !isfinite(lighting->ambient_energy) ||
        lighting->ambient_energy < 0.0f ||
        !isfinite(lighting->directional_x) ||
        !isfinite(lighting->directional_y) ||
        !isfinite(lighting->directional_z) ||
        !isfinite(lighting->directional_energy) ||
        lighting->directional_energy < 0.0f ||
        !isfinite(lighting->directional_red) ||
        !isfinite(lighting->directional_green) ||
        !isfinite(lighting->directional_blue) ||
        !isfinite(lighting->secondary_directional_x) ||
        !isfinite(lighting->secondary_directional_y) ||
        !isfinite(lighting->secondary_directional_z) ||
        !isfinite(lighting->secondary_directional_energy) ||
        lighting->secondary_directional_energy < 0.0f ||
        !isfinite(lighting->secondary_directional_red) ||
        !isfinite(lighting->secondary_directional_green) ||
        !isfinite(lighting->secondary_directional_blue) ||
        !isfinite(lighting->spot_position_x) ||
        !isfinite(lighting->spot_position_y) ||
        !isfinite(lighting->spot_position_z) ||
        !isfinite(lighting->spot_range) ||
        lighting->spot_range < 0.0f ||
        !isfinite(lighting->spot_direction_x) ||
        !isfinite(lighting->spot_direction_y) ||
        !isfinite(lighting->spot_direction_z) ||
        !isfinite(lighting->spot_energy) ||
        lighting->spot_energy < 0.0f ||
        !isfinite(lighting->spot_red) ||
        !isfinite(lighting->spot_green) ||
        !isfinite(lighting->spot_blue) ||
        !isfinite(lighting->spot_falloff) ||
        lighting->spot_falloff <= 0.0f ||
        !isfinite(lighting->spot_inner_cutoff) ||
        !isfinite(lighting->spot_outer_cutoff) ||
        lighting->spot_inner_cutoff <= lighting->spot_outer_cutoff ||
        !isfinite(lighting->spot_occluder_shadow_strength) ||
        lighting->spot_occluder_shadow_strength < 0.0f ||
        lighting->spot_occluder_shadow_strength > 1.0f ||
        !isfinite(lighting->spot_occluder_shadow_reach) ||
        lighting->spot_occluder_shadow_reach < 0.0f ||
        /* (Since 0.25.0, in what was ibl_reserved[0]: hosts that zeroed the struct pass.) */
        !isfinite(lighting->spot_occluder_ambient_share) ||
        lighting->spot_occluder_ambient_share < 0.0f ||
        lighting->spot_occluder_ambient_share > 1.0f ||
        lighting->ibl_enabled > 1u ||
        lighting->directional_shadow_enabled > 1u ||
        lighting->directional_shadow_filter >=
            BTBH_GPU_SCENE_SHADOW_FILTER_COUNT ||
        (lighting->spot_occluder_flags & ~(uint32_t)(
            BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY |
            BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC
        )) != 0u ||
        !btbh_gpu_particle_shadow_setting_valid(lighting->particle_shadow) ||
        !isfinite(lighting->point_light_ceiling) ||
        lighting->point_light_ceiling < 0.0f ||
        !isfinite(lighting->directional_shadow_softness) ||
        lighting->directional_shadow_softness < 0.0f ||
        lighting->secondary_directional_shadow_enabled > 1u ||
        !isfinite(lighting->secondary_directional_shadow_softness) ||
        lighting->secondary_directional_shadow_softness < 0.0f ||
        lighting->spot_shadow_enabled > 1u ||
        !isfinite(lighting->spot_shadow_softness) ||
        lighting->spot_shadow_softness < 0.0f ||
        lighting->spot_shadow_is_omni > 1u ||
        (lighting->spot_shadow_is_omni != 0u &&
         (!isfinite(lighting->spot_shadow_near) ||
          lighting->spot_shadow_near <= 0.0f ||
          lighting->spot_shadow_near >= lighting->spot_range)) ||
        lighting->lamp_count > BTBH_GPU_SCENE_MAX_LAMPS ||
        !isfinite(lighting->lamp_core_radius) ||
        lighting->lamp_core_radius < 0.0f ||
        !isfinite(lighting->window_glow) ||
        lighting->window_glow < 0.0f ||
        !isfinite(lighting->cloud_strength) ||
        lighting->cloud_strength < 0.0f ||
        lighting->cloud_strength > 1.0f ||
        !isfinite(lighting->cloud_coverage) ||
        lighting->cloud_coverage < 0.0f ||
        lighting->cloud_coverage > 1.0f ||
        !isfinite(lighting->cloud_softness) ||
        lighting->cloud_softness < 0.0f ||
        !isfinite(lighting->cloud_frequency) ||
        lighting->cloud_frequency < 0.0f ||
        !isfinite(lighting->cloud_height) ||
        !isfinite(lighting->cloud_offset[0]) ||
        !isfinite(lighting->cloud_offset[1]) ||
        !isfinite(lighting->rain) ||
        lighting->rain < 0.0f ||
        lighting->rain > 1.0f) {
        return false;
    }
    for (uint32_t lamp = 0u; lamp < lighting->lamp_count; lamp += 1u) {
        for (size_t component = 0u; component < 4u; component += 1u) {
            if (!isfinite(lighting->lamp_position_reach[lamp][component]) ||
                !isfinite(lighting->lamp_color_energy[lamp][component])) {
                return false;
            }
        }
        if (lighting->lamp_position_reach[lamp][3] < 0.0f ||
            lighting->lamp_color_energy[lamp][3] < 0.0f) {
            return false;
        }
    }
    for (size_t index = 0u; index < 16u; index += 1u) {
        if (!isfinite(
                lighting->directional_shadow_view_projection[index]
            ) ||
            !isfinite(
                lighting
                    ->secondary_directional_shadow_view_projection[index]
            ) ||
            !isfinite(
                lighting->spot_shadow_view_projection[index]
            )) {
            return false;
        }
    }
    for (size_t face = 0u;
         face < BTBH_GPU_OMNI_SHADOW_FACE_COUNT;
         face += 1u) {
        for (size_t index = 0u; index < 16u; index += 1u) {
            if (!isfinite(
                    lighting->omni_shadow_view_projection[face][index]
                )) {
                return false;
            }
        }
    }
    for (size_t index = 0u; index < 27u; index += 1u) {
        if (!isfinite(lighting->irradiance_sh[index])) {
            return false;
        }
    }
    const float procedural_values[] = {
        lighting->ground_bottom_red,
        lighting->ground_bottom_green,
        lighting->ground_bottom_blue,
        lighting->ground_energy,
        lighting->ground_horizon_red,
        lighting->ground_horizon_green,
        lighting->ground_horizon_blue,
        lighting->ground_horizon_curve,
        lighting->sky_top_red,
        lighting->sky_top_green,
        lighting->sky_top_blue,
        lighting->sky_energy,
        lighting->sky_horizon_red,
        lighting->sky_horizon_green,
        lighting->sky_horizon_blue,
        lighting->sky_horizon_curve,
        lighting->sun_red,
        lighting->sun_green,
        lighting->sun_blue,
        lighting->sun_energy,
        lighting->sun_direction_x,
        lighting->sun_direction_y,
        lighting->sun_direction_z,
        lighting->sun_size_radians,
        lighting->sun_curve
    };
    for (size_t index = 0u;
         index < sizeof(procedural_values) / sizeof(procedural_values[0]);
         index += 1u) {
        if (!isfinite(procedural_values[index])) {
            return false;
        }
    }
    return true;
}

static bool btbh_gpu_scene_post_valid(
    const BTBHGPUScenePost *post
) {
    return post != NULL &&
        isfinite(post->tonemap_white) &&
        post->tonemap_white > 0.0f &&
        isfinite(post->exposure) &&
        post->exposure >= 0.0f &&
        isfinite(post->contrast) &&
        post->contrast >= 0.0f &&
        isfinite(post->saturation) &&
        post->saturation >= 0.0f &&
        isfinite(post->cas_sharpness) &&
        post->cas_sharpness >= 0.0f &&
        post->cas_sharpness <= 1.0f &&
        isfinite(post->focus_point_x) &&
        isfinite(post->focus_point_y) &&
        isfinite(post->focus_direction_x) &&
        isfinite(post->focus_direction_y) &&
        isfinite(post->focus_half_width) &&
        post->focus_half_width >= 0.0f &&
        post->focus_half_width < 1.0f &&
        isfinite(post->maximum_radius_pixels) &&
        post->maximum_radius_pixels >= 0.0f &&
        isfinite(post->blur_curve) &&
        post->blur_curve > 0.0f &&
        isfinite(post->highlight_threshold) &&
        isfinite(post->highlight_gain) &&
        post->lut_enabled <= 1u &&
        post->cas_enabled <= 1u &&
        post->tilt_shift_enabled <= 1u &&
        post->ssao_enabled <= 2u &&
        (post->ssao_enabled != 2u ||
         (isfinite(post->ssao_radius) &&
          post->ssao_radius >= 0.0f &&
          isfinite(post->ssao_intensity) &&
          post->ssao_intensity >= 0.0f &&
          isfinite(post->ssao_power) &&
          post->ssao_power >= 0.0f &&
          isfinite(post->ssao_bias) &&
          post->ssao_bias >= 0.0f &&
          post->ssao_contact <= 1u &&
          post->ssao_debug_view <= 1u)) &&
        isfinite(post->ssr_intensity) && post->ssr_intensity >= 0.0f &&
        isfinite(post->ssr_max_roughness) && post->ssr_max_roughness >= 0.0f &&
        isfinite(post->ssr_max_distance) && post->ssr_max_distance >= 0.0f &&
        isfinite(post->ssr_thickness) && post->ssr_thickness >= 0.0f &&
        isfinite(post->ao_radius) && post->ao_radius >= 0.0f &&
        isfinite(post->ao_intensity) && post->ao_intensity >= 0.0f &&
        isfinite(post->ao_contact_strength) && post->ao_contact_strength >= 0.0f &&
        post->ao_contact_strength <= 1.0f &&
        isfinite(post->ao_direct_share) && post->ao_direct_share >= 0.0f &&
        post->ao_direct_share <= 1.0f &&
        post->tonemap_mode < BTBH_GPU_SCENE_TONEMAP_COUNT &&
        post->anti_aliasing <= BTBH_GPU_SCENE_ANTI_ALIASING_MAX &&
        post->upscale_mode <= BTBH_GPU_SCENE_UPSCALE_MODE_MAX &&
        post->mirror_horizontal <= 1u &&
        post->opaque_sort < BTBH_GPU_SCENE_OPAQUE_SORT_COUNT &&
        (post->flags & ~(uint32_t)(
            BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO |
            BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY |
            BTBH_GPU_SCENE_POST_SSR_FACING_HITS |
            BTBH_GPU_SCENE_POST_DISTORTION |
            BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION |
            BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS
        )) == 0u &&
        (post->upscale_mode != BTBH_GPU_SCENE_UPSCALE_FSR3 ||
         (isfinite(post->temporal_camera_near) &&
          isfinite(post->temporal_camera_far) &&
          post->temporal_camera_near > 0.0f &&
          post->temporal_camera_far > post->temporal_camera_near &&
          isfinite(post->temporal_vertical_fov) &&
          post->temporal_vertical_fov > 0.0f &&
          post->temporal_vertical_fov < 3.14159265f &&
          isfinite(post->temporal_frame_seconds) &&
          post->temporal_frame_seconds >= 0.0f &&
          isfinite(post->temporal_meters_per_unit) &&
          post->temporal_meters_per_unit >= 0.0f &&
          isfinite(post->temporal_reactive_scale) &&
          post->temporal_reactive_scale >= 0.0f &&
          post->temporal_reset <= 1u)) &&
        (post->lut_enabled == 0u ||
         post->lut_texture != NULL) &&
        !btbh_gpu_texture_is_array(post->lut_texture) &&
        !btbh_gpu_texture_is_heightfield(post->lut_texture) &&
        post->fog_enabled <= 1u &&
        post->bloom_enabled <= 1u &&
        post->vignette_enabled <= 1u &&
        post->fog_edge_enabled <= 1u &&
        (post->fog_edge_enabled == 0u ||
         (isfinite(post->fog_edge_bounds[0]) &&
          isfinite(post->fog_edge_bounds[1]) &&
          isfinite(post->fog_edge_bounds[2]) &&
          isfinite(post->fog_edge_bounds[3]) &&
          post->fog_edge_bounds[2] > post->fog_edge_bounds[0] &&
          post->fog_edge_bounds[3] > post->fog_edge_bounds[1] &&
          isfinite(post->fog_edge_fade_distance) &&
          post->fog_edge_fade_distance > 0.0f &&
          isfinite(post->fog_edge_clear_distance) &&
          post->fog_edge_clear_distance >= 0.0f)) &&
        isfinite(post->fog_color[0]) && post->fog_color[0] >= 0.0f &&
        isfinite(post->fog_color[1]) && post->fog_color[1] >= 0.0f &&
        isfinite(post->fog_color[2]) && post->fog_color[2] >= 0.0f &&
        isfinite(post->fog_density) && post->fog_density >= 0.0f &&
        isfinite(post->fog_start_distance) &&
        post->fog_start_distance >= 0.0f &&
        isfinite(post->fog_maximum_opacity) &&
        post->fog_maximum_opacity >= 0.0f &&
        post->fog_maximum_opacity <= 1.0f &&
        isfinite(post->bloom_intensity) && post->bloom_intensity >= 0.0f &&
        isfinite(post->bloom_threshold) && post->bloom_threshold >= 0.0f &&
        isfinite(post->bloom_soft_knee) &&
        post->bloom_soft_knee >= 0.0f &&
        post->bloom_soft_knee <= 1.0f &&
        isfinite(post->bloom_scatter) &&
        post->bloom_scatter >= 0.0f &&
        post->bloom_scatter <= 1.0f &&
        /* The vignette's fields only count when it is on, so a zeroed struct stays valid. */
        (post->vignette_enabled == 0u ||
         (isfinite(post->vignette_intensity) &&
          post->vignette_intensity >= 0.0f &&
          post->vignette_intensity <= 1.0f &&
          isfinite(post->vignette_smoothness) &&
          post->vignette_smoothness > 0.0f &&
          post->vignette_smoothness <= 1.0f));
}

static bool btbh_gpu_scene_surface_requires_shadow_discard(
    uint32_t surface_variant
) {
    return
        surface_variant == BTBH_GPU_SCENE_SURFACE_DISSOLVE ||
        surface_variant == BTBH_GPU_SCENE_SURFACE_SHATTER;
}

static bool btbh_gpu_scene_surface_uses_fast_shadow_vertex(
    uint32_t surface_variant
) {
    return
        surface_variant == BTBH_GPU_SCENE_SURFACE_NONE ||
        surface_variant == BTBH_GPU_SCENE_SURFACE_GLITTER_STATIC ||
        surface_variant == BTBH_GPU_SCENE_SURFACE_GLITTER ||
        surface_variant == BTBH_GPU_SCENE_SURFACE_RIM;
}

/* RFC 0007: each batch's dig mask for this scene (the dug_by terrain attached to this window, once it has a mask). */
static bool btbh_gpu_scene_prepare_dig_bindings(
    const BTBHGPUWindow *window,
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count
) {
    if (batch_count > runtime->dig_binding_capacity) {
        BTBHGPUSdfTerrainMaskBinding *bindings = (BTBHGPUSdfTerrainMaskBinding *)realloc(
            runtime->dig_bindings,
            sizeof(BTBHGPUSdfTerrainMaskBinding) * batch_count
        );
        if (bindings == NULL) {
            return false;
        }
        runtime->dig_bindings = bindings;
        runtime->dig_binding_capacity = batch_count;
    }
    for (uint32_t index = 0u; index < batch_count; ++index) {
        BTBHGPUSdfTerrainMaskBinding *binding = &runtime->dig_bindings[index];
        memset(binding, 0, sizeof(*binding));
        if (batches[index].dug_by != NULL &&
            !btbh_gpu_sdf_terrain_mask_binding(batches[index].dug_by, window, binding)) {
            memset(binding, 0, sizeof(*binding));
        }
    }
    return true;
}

/* Whether a shader file's bytes contain `name` (SPIR-V keeps its resources' names, OpName). */
static bool btbh_gpu_scene_bytes_name(const uint8_t *bytes, size_t byte_count, const char *name) {
    const size_t name_length = strlen(name);
    for (size_t offset = 0u; offset + name_length <= byte_count; ++offset) {
        if (memcmp(bytes + offset, name, name_length) == 0) {
            return true;
        }
    }
    return false;
}

/* RFC 0014: whether a SPIR-V module declares the ClipDistance capability (OpCapability, opcode 17, two words, operand
   32). The capabilities come first, after the five-word header. */
static bool btbh_gpu_scene_spirv_has_clip_distance(const uint8_t *bytes, size_t byte_count) {
    const size_t word_count = byte_count / 4u;
    uint32_t word = 0u;
    if (word_count < 5u) {
        return false;
    }
    (void)memcpy(&word, bytes, sizeof(word));
    if (word != 0x07230203u) {
        return false;
    }
    size_t index = 5u;
    while (index < word_count) {
        (void)memcpy(&word, bytes + index * 4u, sizeof(word));
        const uint32_t length = word >> 16u;
        if ((word & 0xffffu) != 17u || length < 2u || index + 1u >= word_count) {
            return false;
        }
        uint32_t capability = 0u;
        (void)memcpy(&capability, bytes + (index + 1u) * 4u, sizeof(capability));
        if (capability == 32u) {
            return true;
        }
        index += length;
    }
    return false;
}

/* What a scene fragment shader file names (btbh_gpu_scene_check_scene_shader): read once per path and kept in
   runtime->scene_shader_checks. NULL when the file can't be read (the shader load then reports it). */
static const BTBHGPUSceneShaderCheck *btbh_gpu_scene_shader_check(BTBHGPUSceneRuntime *runtime, const char *path) {
    for (uint32_t check = 0u; check < BTBH_GPU_SCENE_SHADER_CHECK_CAPACITY; ++check) {
        const char *checked = runtime->scene_shader_checks[check].path;
        if (checked != NULL && strcmp(checked, path) == 0) {
            return &runtime->scene_shader_checks[check];
        }
    }
    size_t byte_count = 0u;
    uint8_t *bytes = (uint8_t *)SDL_LoadFile(path, &byte_count);
    if (bytes == NULL) {
        return NULL;
    }
    BTBHGPUSceneShaderCheck fresh;
    fresh.has_dig_mask = btbh_gpu_scene_bytes_name(bytes, byte_count, "dig_mask_texture");
    fresh.has_world_detail = btbh_gpu_scene_bytes_name(bytes, byte_count, "world_detail_normal_texture");
    fresh.has_world_detail_table = btbh_gpu_scene_bytes_name(bytes, byte_count, "world_detail_maps");
    fresh.has_source_top = btbh_gpu_scene_bytes_name(bytes, byte_count, "source_top_texture");
    fresh.has_instance_uv_rect = btbh_gpu_scene_bytes_name(bytes, byte_count, "instance_uv_rect");
    fresh.has_particle_transmittance = btbh_gpu_scene_bytes_name(bytes, byte_count, "particle_transmittance_texture");
    fresh.has_clip_distance = btbh_gpu_scene_spirv_has_clip_distance(bytes, byte_count);
    fresh.has_cover = btbh_gpu_scene_bytes_name(bytes, byte_count, "cover_color_roughness");
    fresh.has_lean_detail = btbh_gpu_scene_bytes_name(bytes, byte_count, "lean_detail_texture");
    SDL_free(bytes);
    const size_t path_length = strlen(path);
    fresh.path = (char *)malloc(path_length + 1u);
    if (fresh.path == NULL) {
        return NULL;
    }
    memcpy(fresh.path, path, path_length + 1u);
    BTBHGPUSceneShaderCheck *slot = &runtime->scene_shader_checks[runtime->scene_shader_check_next];
    runtime->scene_shader_check_next = (runtime->scene_shader_check_next + 1u) % BTBH_GPU_SCENE_SHADER_CHECK_CAPACITY;
    free(slot->path);
    *slot = fresh;
    return slot;
}

/* Older scene shaders bind and draw a batch whose features they don't know without a word: the extra bindings are
   ones they never read. RFC 0007: a dug batch (dug_by) needs 0.5.0's shaders or later, or the ground shows undug
   over its crater patches. RFC 0008: a batch that draws a world detail needs 0.6.0's, or the detail is ignored.
   RFC 0009: a batch that draws a world-detail table needs 0.8.0's, or the table is ignored. So the scene's fragment
   shader must name dig_mask_texture, world_detail_normal_texture or world_detail_maps: SPIR-V keeps the names of its
   resources (OpName). Two files are read: the host's fragment shader, as before 0.8.0, and (from 0.8.0) the variant
   the present draws with for its shadows and radiance cascades (production_model_2d_shadows, the unshadowed one,
   production_model_rc*), when that is another file; a stale variant beside a current fragment shader is refused
   too. Each path is read once. Metal libraries aren't checked, nor the fast unlit shader, which no detailed batch
   takes. False, with the report set, when one doesn't; the files' other faults are left to the shader load, which
   reports them with the path. */
static bool btbh_gpu_scene_check_scene_shader(
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    bool shadows_active,
    bool omni_shadows_active,
    bool radiance_cascades_active,
    BTBHGPUSceneReport *report
) {
    if (shader_format != BTBH_GPU_SHADER_FORMAT_SPIRV || fragment_shader_path == NULL ||
        unshadowed_fragment_shader_path == NULL) {
        return true;
    }
    bool dug = false;
    bool detailed = false;
    bool tabled = false;
    for (uint32_t index = 0u; index < batch_count && !(dug && detailed && tabled); ++index) {
        dug = dug || batches[index].dug_by != NULL;
        detailed = detailed || btbh_gpu_world_detail_active(&batches[index]);
        tabled = tabled || btbh_gpu_world_detail_table_active(&batches[index]);
    }
    if (!dug && !detailed && !tabled) {
        return true;
    }
    char variant_path[BTBH_GPU_SCENE_PATH_CAPACITY];
    if (!btbh_gpu_scene_variant_fragment_shader_path(
            fragment_shader_path,
            unshadowed_fragment_shader_path,
            shader_format,
            shadows_active,
            omni_shadows_active,
            radiance_cascades_active,
            false,
            variant_path,
            report
        )) {
        return false;
    }
    const char *const paths[2] = { fragment_shader_path, variant_path };
    const uint32_t path_count = strcmp(fragment_shader_path, variant_path) != 0 ? 2u : 1u;
    for (uint32_t which = 0u; which < path_count; ++which) {
        const BTBHGPUSceneShaderCheck *checked = btbh_gpu_scene_shader_check(runtime, paths[which]);
        if (checked == NULL) {
            continue;
        }
        char message[sizeof(report->message)];
        if (dug && !checked->has_dig_mask) {
            (void)snprintf(
                message,
                sizeof(message),
                "A batch has dug_by, and the scene shaders don't sample the dig mask (build them from 0.5.0 or later): "
                "%s",
                paths[which]
            );
            btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
            return false;
        }
        if (detailed && !checked->has_world_detail) {
            (void)snprintf(
                message,
                sizeof(message),
                "A batch has a world_detail, and the scene shaders don't sample it (build them from 0.6.0 or later): "
                "%s",
                paths[which]
            );
            btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
            return false;
        }
        if (tabled && !checked->has_world_detail_table) {
            (void)snprintf(
                message,
                sizeof(message),
                "A batch has a world_detail_table, and the scene shaders don't sample it (build them from 0.8.0 or "
                "later): %s",
                paths[which]
            );
            btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
            return false;
        }
    }
    return true;
}

/* RFC 0010: older radiance-cascade shaders draw a frame with BTBHGPUSceneRadianceCascades.source_tops on without a
   word (the tops texture and the switch go unread), so every source would light every height. With the switch on and
   the cascades running, the trace shader beside the post shaders (production_hrc_trace.comp, built with its
   siblings) must name source_top_texture. Read once per path, as the scene shaders are; Metal libraries aren't
   checked. False, with the report set (BTBH_GPU_INVALID_ARGUMENT, the path), when it doesn't. */
static bool btbh_gpu_scene_check_rc_shader(
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUScenePost *post,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    bool radiance_cascades_active,
    BTBHGPUSceneReport *report
) {
    if (!radiance_cascades_active || post->radiance_cascades.source_tops == 0u ||
        shader_format != BTBH_GPU_SHADER_FORMAT_SPIRV || post_fragment_shader_path == NULL) {
        return true;
    }
    char trace_path[BTBH_GPU_SCENE_PATH_CAPACITY];
    if (!btbh_gpu_scene_sibling_path(post_fragment_shader_path, "production_hrc_trace.comp.spv", trace_path)) {
        return true;
    }
    const BTBHGPUSceneShaderCheck *checked = btbh_gpu_scene_shader_check(runtime, trace_path);
    if (checked == NULL || checked->has_source_top) {
        return true;
    }
    char message[sizeof(report->message)];
    (void)snprintf(
        message,
        sizeof(message),
        "radiance_cascades.source_tops is on, and the radiance-cascade shaders don't read the sources' tops (build "
        "them from 0.10.0 or later): %s",
        trace_path
    );
    btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
    return false;
}

/* Whether a batch is a source of the radiance cascades' light through their material pass
   (btbh_gpu_scene_encode_rc_material_sources): unlit and no receiver, or with an emission; never with
   BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE, never refracting, and (RFC 0013) never a lit particle. */
static bool btbh_gpu_scene_batch_material_source(const BTBHGPUSceneGeometryBatch *batch) {
    return (batch->flags & BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE) == 0u &&
        batch->surface_variant != BTBH_GPU_SCENE_SURFACE_REFRACT &&
        !btbh_gpu_particle_lit(batch) &&
        ((batch->unlit_enabled != 0u && batch->rc_receiver == 0u) ||
         (batch->emission_energy > 0.0f &&
          (batch->emission_red != 0u ||
           batch->emission_green != 0u ||
           batch->emission_blue != 0u)));
}

/* RFC 0013: older static vertex shaders draw a batch with BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT without a word,
   showing the whole atlas on every instance. So each vertex shader such a batch draws with must name
   instance_uv_rect (SPIR-V keeps a block's member names): the host's production_model.vert, or its table or lifted
   sibling, and with the cascades on, for a batch that is their source, production_rc_material_source.vert beside the
   post vertex shader. Each path is read once, as the scene shaders are; Metal libraries aren't checked. A file that
   can't be read is left to the shader load (or the lift's check), which names it. False, with the report set
   (BTBH_GPU_INVALID_ARGUMENT, the path), when one doesn't name it. */
static bool btbh_gpu_scene_check_uv_rect_shaders(
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const char *vertex_shader_path,
    const char *post_vertex_shader_path,
    BTBHGPUShaderFormat shader_format,
    bool radiance_cascades_active,
    BTBHGPUSceneReport *report
) {
    if (shader_format != BTBH_GPU_SHADER_FORMAT_SPIRV || vertex_shader_path == NULL) {
        return true;
    }
    /* Bit 0 production_model.vert, 1 the table's, 2 the lifted, 3 the lifted table's, 4 the cascades' source. */
    uint32_t wanted = 0u;
    for (uint32_t index = 0u; index < batch_count; ++index) {
        const BTBHGPUSceneGeometryBatch *batch = &batches[index];
        if (!btbh_gpu_particle_uv_rect(batch)) {
            continue;
        }
        const bool lifted = btbh_gpu_height_lift_active(batch);
        const bool tabled = btbh_gpu_world_detail_table_active(batch);
        wanted |= 1u << ((lifted ? 2u : 0u) + (tabled ? 1u : 0u));
        if (radiance_cascades_active && btbh_gpu_scene_batch_material_source(batch)) {
            wanted |= 1u << 4u;
        }
    }
    static const char *const names[5] = {
        NULL,
        "production_model_detail_table.vert.spv",
        "production_model_lift.vert.spv",
        "production_model_detail_table_lift.vert.spv",
        "production_rc_material_source.vert.spv",
    };
    for (uint32_t which = 0u; which < 5u; ++which) {
        if ((wanted & (1u << which)) == 0u) {
            continue;
        }
        char path[BTBH_GPU_SCENE_PATH_CAPACITY];
        if (which == 0u) {
            const size_t length = strlen(vertex_shader_path);
            if (length + 1u > sizeof(path)) {
                continue;
            }
            (void)memcpy(path, vertex_shader_path, length + 1u);
        } else if (!btbh_gpu_scene_sibling_path(
                which == 4u ? post_vertex_shader_path : vertex_shader_path,
                names[which],
                path
            )) {
            continue;
        }
        const BTBHGPUSceneShaderCheck *checked = btbh_gpu_scene_shader_check(runtime, path);
        if (checked == NULL || checked->has_instance_uv_rect) {
            continue;
        }
        char message[sizeof(report->message)];
        (void)snprintf(
            message,
            sizeof(message),
            "A batch's UV rect (INSTANCE_UV_RECT) isn't read by its vertex shader (build the shaders from 0.11.0 or "
            "later): %s",
            path
        );
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
        return false;
    }
    return true;
}

/* RFC 0013 phase 2: older lit particle and scene shaders would draw a frame with the particle transmittance map without
   a word (its binding goes unread), so no puff or street would take the smoke's shadow. On a frame that draws the map
   (particle_shadow_active), the lit particles' shader (production_particle_lit.frag or its _2d_shadows sibling, beside
   the host's fragment shader), when a lit particle draws, and with particle_shadow 2 the scene fragment shaders (the
   host's and the variant the frame draws with, as btbh_gpu_scene_check_scene_shader reads them) must name
   particle_transmittance_texture. Each path is read once; Metal libraries aren't checked; a file that can't be read is
   left to the shader load, which names it. False, with the report set (BTBH_GPU_INVALID_ARGUMENT, the path), when one
   doesn't name it. */
static bool btbh_gpu_scene_check_particle_shadow_shaders(
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    bool particle_shadow_active,
    uint8_t particle_shadow,
    bool shadows_active,
    bool omni_shadows_active,
    bool radiance_cascades_active,
    /* RFC 0022: a lean frame, whose scene shaders don't read the map (particle_shadow 2 degrades): the lit particles'
       alone. */
    bool lean,
    BTBHGPUSceneReport *report
) {
    if (!particle_shadow_active || shader_format != BTBH_GPU_SHADER_FORMAT_SPIRV || fragment_shader_path == NULL ||
        unshadowed_fragment_shader_path == NULL) {
        return true;
    }
    char message[sizeof(report->message)];
    if (btbh_gpu_scene_batches_have_lit_particles(batches, batch_count)) {
        char particle_path[BTBH_GPU_SCENE_PATH_CAPACITY];
        const char *name = omni_shadows_active
            ? "production_particle_lit.frag.spv"
            : "production_particle_lit_2d_shadows.frag.spv";
        if (btbh_gpu_scene_sibling_path(fragment_shader_path, name, particle_path)) {
            const BTBHGPUSceneShaderCheck *checked = btbh_gpu_scene_shader_check(runtime, particle_path);
            if (checked != NULL && !checked->has_particle_transmittance) {
                (void)snprintf(
                    message,
                    sizeof(message),
                    "particle_shadow is set, and a lit particle shader doesn't read its map (build the shaders from "
                    "0.14.0 or later): %s",
                    particle_path
                );
                btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
                return false;
            }
        }
    }
    if (lean || (particle_shadow & BTBH_GPU_SCENE_PARTICLE_SHADOW_READERS) != BTBH_GPU_SCENE_PARTICLE_SHADOW_GROUND) {
        return true;
    }
    char variant_path[BTBH_GPU_SCENE_PATH_CAPACITY];
    if (!btbh_gpu_scene_variant_fragment_shader_path(
            fragment_shader_path,
            unshadowed_fragment_shader_path,
            shader_format,
            shadows_active,
            omni_shadows_active,
            radiance_cascades_active,
            false,
            variant_path,
            report
        )) {
        return false;
    }
    const char *const paths[2] = { fragment_shader_path, variant_path };
    const uint32_t path_count = strcmp(fragment_shader_path, variant_path) != 0 ? 2u : 1u;
    for (uint32_t which = 0u; which < path_count; ++which) {
        const BTBHGPUSceneShaderCheck *checked = btbh_gpu_scene_shader_check(runtime, paths[which]);
        if (checked == NULL || checked->has_particle_transmittance) {
            continue;
        }
        (void)snprintf(
            message,
            sizeof(message),
            "particle_shadow is 2, and a scene shader doesn't read its map (build the shaders from 0.14.0 or later): "
            "%s",
            paths[which]
        );
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
        return false;
    }
    return true;
}

/* RFC 0020: a frame that draws a covered batch (its bit's layer on) or a still-ice one draws them with the cover
   variant of the scene fragment shader its shadows and cascades pick (production_model_cover*.frag, beside the host's
   fragment shader), which must name cover_color_roughness, the cover's block: a file that doesn't (a stale or foreign
   one) would draw them without the cover, and shaders from before 0.18.0 have no such file. A prewarm checks it also
   for a batch with a cover bit whose layer is off (it makes that batch's cover pipelines too). Each path is read once;
   a Metal library is only checked for being there. False, with the report set (BTBH_GPU_INVALID_ARGUMENT, the path),
   when the file doesn't name the block or is missing. */
static bool btbh_gpu_scene_check_cover_shaders(
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneCover *cover,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    bool prewarm,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    bool shadows_active,
    bool omni_shadows_active,
    bool radiance_cascades_active,
    BTBHGPUSceneReport *report
) {
    if ((shader_format != BTBH_GPU_SHADER_FORMAT_SPIRV && shader_format != BTBH_GPU_SHADER_FORMAT_METALLIB) ||
        fragment_shader_path == NULL || unshadowed_fragment_shader_path == NULL || batches == NULL) {
        return true;
    }
    bool needed = false;
    for (uint32_t index = 0u; index < batch_count && !needed; ++index) {
        needed = btbh_gpu_scene_cover_mode(cover, &batches[index], false) != 0u ||
            batches[index].surface_variant == BTBH_GPU_SCENE_SURFACE_ICE ||
            (prewarm && btbh_gpu_scene_batch_cover_bits(&batches[index]));
    }
    if (!needed) {
        return true;
    }
    char variant_path[BTBH_GPU_SCENE_PATH_CAPACITY];
    if (!btbh_gpu_scene_variant_fragment_shader_path(
            fragment_shader_path,
            unshadowed_fragment_shader_path,
            shader_format,
            shadows_active,
            omni_shadows_active,
            radiance_cascades_active,
            true,
            variant_path,
            report
        )) {
        return false;
    }
    const BTBHGPUSceneShaderCheck *checked = shader_format == BTBH_GPU_SHADER_FORMAT_SPIRV
        ? btbh_gpu_scene_shader_check(runtime, variant_path)
        : NULL;
    const bool missing = checked == NULL && !SDL_GetPathInfo(variant_path, NULL);
    if (missing || (checked != NULL && !checked->has_cover)) {
        char message[sizeof(report->message)];
        (void)snprintf(
            message,
            sizeof(message),
            "A covered or still-ice batch's cover shader %s (build the shaders from 0.18.0 or later): %s",
            missing ? "is missing" : "doesn't name the cover's block",
            variant_path
        );
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
        return false;
    }
    return true;
}

/* The file name at the end of `path` (after its last '/' or '\\'). */
static const char *btbh_gpu_scene_path_name(const char *path) {
    const char *name = path;
    for (const char *at = path; *at != '\0'; ++at) {
        if (*at == '/' || *at == '\\') {
            name = at + 1;
        }
    }
    return name;
}

/* RFC 0022: a lean frame (or prewarm) draws its lit batches with the lean file its lean set picks
   (btbh_gpu_scene_lean_fragment_shader_path), new in 0.24.0, beside the host's fragment shader: a missing one fails it,
   naming the file; a SPIR-V one must name the dig mask (dig_mask_texture) when a batch is dug. Read once a path when it
   loads (the scene shaders' checks keep only files that do: a missing one is looked for again by each frame until it
   is there), whatever the format, whatever the batches; it is the only scene fragment shader a lean frame
   reads for its lit batches (it reads no full one: a world detail, a table, a cover or particle_shadow 2 degrades).
   Since 0.25.0 a SPIR-V lean file must sample the baked surface detail (lean_detail_texture): an older one (0.24.0's,
   beside the new bake shader) fails it the same way, naming it, rather than draw the old look. And until the device
   has baked the surface detail (`baked`: BTBHGPUDevice.lean_detail_texture), the bake's two shaders
   (btbh_gpu_scene_lean_detail_paths: production_detail_bake.frag beside the lean file, and the call's post vertex
   shader): a missing one fails it the same way, naming the file.
   False, with the report set (BTBH_GPU_INVALID_ARGUMENT, the path), when one is missing or the lean file doesn't. */
static bool btbh_gpu_scene_check_lean_shader(
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const char *fragment_shader_path,
    const char *post_vertex_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t lean_set,
    bool baked,
    BTBHGPUSceneReport *report
) {
    char path[BTBH_GPU_SCENE_PATH_CAPACITY];
    if (!btbh_gpu_scene_lean_fragment_shader_path(fragment_shader_path, shader_format, lean_set, path, report)) {
        return false;
    }
    const BTBHGPUSceneShaderCheck *checked = btbh_gpu_scene_shader_check(runtime, path);
    bool dug = false;
    for (uint32_t index = 0u; index < batch_count && !dug; ++index) {
        dug = batches[index].dug_by != NULL;
    }
    const bool spirv = shader_format == BTBH_GPU_SHADER_FORMAT_SPIRV;
    if (checked == NULL || (spirv && dug && !checked->has_dig_mask)) {
        char message[sizeof(report->message)];
        (void)snprintf(
            message,
            sizeof(message),
            "BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: the lean scene shader %s (build the shaders from 0.24.0 or "
            "later): %s",
            checked == NULL ? "is missing" : "doesn't sample the dig mask",
            path
        );
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
        return false;
    }
    if (spirv && !checked->has_lean_detail) {
        /* RFC 0022 phase 2 (since 0.25.0): a lean file from before 0.25.0 (no baked surface detail), named first so
           that a long path cut short in the report still names it. */
        const char *name = btbh_gpu_scene_path_name(path);
        char message[sizeof(report->message)];
        (void)snprintf(
            message,
            sizeof(message),
            "BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: %s, the lean scene shader, doesn't sample the baked surface detail "
            "(build the shaders from 0.25.0 or later): %s",
            name,
            path
        );
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
        return false;
    }
    /* RFC 0022 phase 2 (since 0.25.0): until the device has baked the surface detail, the bake's two shaders, read the
       same way (the post vertex shader is the call's own, which every present reads too). */
    if (!baked) {
        char bake_paths[2][BTBH_GPU_SCENE_PATH_CAPACITY];
        if (!btbh_gpu_scene_lean_detail_paths(fragment_shader_path, post_vertex_shader_path, shader_format, bake_paths,
                report)) {
            return false;
        }
        for (uint32_t which = 0u; which < 2u; ++which) {
            if (btbh_gpu_scene_shader_check(runtime, bake_paths[which]) == NULL) {
                /* (Its file name first, so that a long path cut short in the report still names it.) */
                const char *name = btbh_gpu_scene_path_name(bake_paths[which]);
                char message[sizeof(report->message)];
                (void)snprintf(
                    message,
                    sizeof(message),
                    "BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: %s, the lean surface detail's bake shader, is missing "
                    "(build the shaders from 0.25.0 or later): %s",
                    name,
                    bake_paths[which]
                );
                btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
                return false;
            }
        }
    }
    return true;
}

static void btbh_gpu_scene_dig_uniforms(
    const BTBHGPUSdfTerrainMaskBinding *binding,
    BTBHGPUSceneDigMaskUniforms *uniforms
) {
    memset(uniforms, 0, sizeof(*uniforms));
    if (binding->texture != NULL) {
        memcpy(uniforms->origin, binding->origin, sizeof(uniforms->origin));
        memcpy(uniforms->scale, binding->scale, sizeof(uniforms->scale));
    }
}

/* The dig mask's texture for a batch, or the fallback texture where it has none (its uniforms then say so). */
static SDL_GPUTextureSamplerBinding btbh_gpu_scene_dig_sampler(
    const BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSdfTerrainMaskBinding *binding
) {
    SDL_GPUTextureSamplerBinding sampler;
    SDL_zero(sampler);
    if (binding->texture != NULL) {
        sampler.texture = binding->texture;
        sampler.sampler = binding->sampler;
    } else {
        sampler.texture = runtime->fallback_texture->texture;
        sampler.sampler = runtime->fallback_texture->sampler;
    }
    return sampler;
}

/* RFC 0008: a batch's three world-detail textures (albedo, normal, ORM), or the fallbacks where it lacks one (its
   uniforms then say so, and they are never sampled). */
static void btbh_gpu_scene_world_detail_samplers(
    const BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneGeometryBatch *batch,
    SDL_GPUTextureSamplerBinding samplers[3]
) {
    const BTBHGPUSceneWorldDetail *detail =
        btbh_gpu_world_detail_active(batch) ? batch->world_detail : NULL;
    const BTBHGPUTexture *textures[3] = {
        detail != NULL && detail->albedo_texture != NULL ? detail->albedo_texture : runtime->fallback_texture,
        detail != NULL && detail->normal_texture != NULL ? detail->normal_texture : runtime->normal_fallback_texture,
        detail != NULL && detail->orm_texture != NULL ? detail->orm_texture : runtime->fallback_texture,
    };
    for (uint32_t index = 0u; index < 3u; ++index) {
        SDL_zero(samplers[index]);
        samplers[index].texture = textures[index]->texture;
        samplers[index].sampler = textures[index]->sampler;
    }
}

/* RFC 0013: the lit particles' block for a pass (production_particle_lit.frag.hlsl's ParticleFrame): the frame's
   inverse view-projection and render size, whether the scene's distance is bound, the HDR composite's fog when it
   fogs (hdr_composite_active and the post's fog on), and the radiance cascades' field when they lit this frame
   (their light, this frame's, is in hrc_quadrant_textures[hrc_history_read_index] once their compose ran), and (phase
   2) whether the particle transmittance map is drawn this frame. */
static void btbh_gpu_scene_particle_frame(
    const BTBHGPUSceneRuntime *runtime,
    const BTBHGPUScenePost *post,
    const float inverse_view_projection[16],
    uint32_t render_width,
    uint32_t render_height,
    bool scene_distance_ready,
    bool hdr_composite_active,
    bool radiance_cascades_lit,
    bool particle_shadow_active,
    BTBHGPUSceneParticleFrameUniforms *frame
) {
    SDL_zerop(frame);
    /* RFC 0013 phase 2: the particle transmittance map, drawn this frame (BTBHGPUSceneLighting.particle_shadow 1 or
       2). */
    frame->shadow_controls[0] = particle_shadow_active ? 1.0f : 0.0f;
    (void)memcpy(frame->inverse_view_projection, inverse_view_projection, sizeof(frame->inverse_view_projection));
    frame->controls[0] = 1.0f / (float)render_width;
    frame->controls[1] = 1.0f / (float)render_height;
    frame->controls[2] = scene_distance_ready ? 1.0f : 0.0f;
    frame->controls[3] = hdr_composite_active && post->fog_enabled != 0u ? 1.0f : 0.0f;
    frame->fog_color_density[0] = post->fog_color[0];
    frame->fog_color_density[1] = post->fog_color[1];
    frame->fog_color_density[2] = post->fog_color[2];
    frame->fog_color_density[3] = post->fog_density;
    frame->fog_shape[0] = post->fog_start_distance;
    frame->fog_shape[1] = post->fog_maximum_opacity;
    frame->fog_shape[2] = post->fog_enabled != 0u ? 1.0f : 0.0f;
    for (uint32_t edge = 0u; edge < 4u; ++edge) {
        frame->fog_edge_bounds[edge] = post->fog_edge_bounds[edge];
    }
    frame->fog_edge[0] = post->fog_edge_fade_distance;
    frame->fog_edge[1] = post->fog_enabled != 0u && post->fog_edge_enabled != 0u ? 1.0f : 0.0f;
    frame->fog_edge[2] = post->fog_edge_clear_distance;
    const BTBHGPUSceneRadianceCascadesRuntime *cascades = &runtime->radiance_cascades;
    const uint32_t read_index = cascades->hrc_history_read_index;
    if (radiance_cascades_lit &&
        cascades->hrc_history_valid &&
        read_index <= 2u &&
        cascades->hrc_quadrant_textures[read_index] != NULL &&
        cascades->sampler != NULL &&
        cascades->hrc_history_cell_size > 0.0f &&
        cascades->source_field_width != 0u &&
        cascades->source_field_height != 0u &&
        post->radiance_cascades.indirect_intensity > 0.0f) {
        frame->cascade_origin[0] = cascades->hrc_history_origin_x;
        frame->cascade_origin[1] = cascades->hrc_history_origin_z;
        frame->cascade_origin[2] = 1.0f / cascades->hrc_history_cell_size;
        frame->cascade_origin[3] = 2.0f * post->radiance_cascades.indirect_intensity;
        frame->cascade_field[0] = (float)cascades->source_field_width;
        frame->cascade_field[1] = (float)cascades->source_field_height;
        frame->cascade_field[2] = post->radiance_cascades.source_tops != 0u ? 1.0f : 0.0f;
    }
}

/* RFC 0013: a lit particle's textures, in production_particle_lit.frag's slots: the albedo, the normal (rg) and
   thickness (b), the scene's distance (a fallback never read without it), the emission, the cascades' quadrant atlas
   (a fallback never read when they didn't light this frame), then the variant's shadow maps: the sun's through the
   comparison sampler, the fill's and the spot's, and the omni cube; then (RFC 0013 phase 2) the particle
   transmittance map, or a fallback never read when the frame draws none. sun_map, spot_map and transmittance_map: the
   view's (RFC 0014: view 0's, runtime->directional_shadow_textures[0] and [2] and particle_transmittance_texture, or a
   second view's own). */
static void btbh_gpu_scene_bind_lit_particle(
    BTBHGPUSceneRunVerify *verify,
    SDL_GPURenderPass *pass,
    const BTBHGPUSceneRuntime *runtime,
    const BTBHGPUTexture *albedo,
    const BTBHGPUTexture *normal,
    const BTBHGPUTexture *emission,
    bool scene_distance_ready,
    bool radiance_cascades_lit,
    bool shadows_active,
    bool omni_shadows_active,
    bool particle_shadow_active,
    SDL_GPUTexture *sun_map,
    SDL_GPUTexture *spot_map,
    SDL_GPUTexture *transmittance_map,
    const SDL_GPUTextureSamplerBinding *volume_bindings,
    uint32_t volume_binding_count
) {
    SDL_GPUTextureSamplerBinding samplers[16];
    SDL_zeroa(samplers);
    samplers[0].texture = albedo->texture;
    samplers[0].sampler = albedo->sampler;
    samplers[1].texture = normal->texture;
    samplers[1].sampler = normal->sampler;
    samplers[2].texture = scene_distance_ready
        ? runtime->scene_distance_texture
        : runtime->fallback_texture->texture;
    /* (Nearest and clamped: the fallback's sampler. The shader reads the texel at its pixel.) */
    samplers[2].sampler = runtime->fallback_texture->sampler;
    samplers[3].texture = emission->texture;
    samplers[3].sampler = emission->sampler;
    const BTBHGPUSceneRadianceCascadesRuntime *cascades = &runtime->radiance_cascades;
    const uint32_t read_index = cascades->hrc_history_read_index;
    const bool cascade_light =
        radiance_cascades_lit &&
        read_index <= 2u &&
        cascades->hrc_quadrant_textures[read_index] != NULL &&
        cascades->sampler != NULL;
    samplers[4].texture = cascade_light
        ? cascades->hrc_quadrant_textures[read_index]
        : runtime->fallback_texture->texture;
    samplers[4].sampler = cascade_light ? cascades->sampler : runtime->scene_color_sampler;
    uint32_t count = 5u;
    if (shadows_active) {
        samplers[5].texture = sun_map;
        samplers[5].sampler = runtime->directional_shadow_compare_sampler;
        samplers[6].texture = runtime->directional_shadow_textures[1];
        samplers[6].sampler = runtime->directional_shadow_sampler;
        samplers[7].texture = spot_map;
        samplers[7].sampler = runtime->directional_shadow_sampler;
        count = 8u;
        if (omni_shadows_active) {
            samplers[8].texture = runtime->omni_shadow_texture;
            samplers[8].sampler = runtime->directional_shadow_sampler;
            count = 9u;
        }
        samplers[count].texture = particle_shadow_active
            ? transmittance_map
            : runtime->fallback_texture->texture;
        samplers[count].sampler = particle_shadow_active
            ? runtime->directional_shadow_sampler
            : runtime->fallback_texture->sampler;
        count += 1u;
    }
    /* RFC 0019: the IN_VOLUMES variants' grid and fields after the variant's own. */
    for (uint32_t index = 0u; index < volume_binding_count && count < 16u; ++index) {
        samplers[count] = volume_bindings[index];
        count += 1u;
    }
    btbh_gpu_scene_run_bind_fragment_samplers(verify, pass, samplers, count);
}

/* RFC 0019: the IN_VOLUMES variants' textures (production_volume_in.hlsli): the view's integrated grid (the 3D fallback
   without one), then the four field textures (their fallback where a field has none). Returns how many it wrote. */
static uint32_t btbh_gpu_scene_volume_in_bindings(
    const BTBHGPUWindow *window,
    const BTBHGPUSceneRuntime *runtime,
    uint32_t view_index,
    uint8_t mode,
    SDL_GPUTextureSamplerBinding out[5]
) {
    const BTBHGPUSceneVolumeRuntime *volumes = &runtime->volumes;
    uint32_t count = 0u;
    out[count].texture = mode == (uint8_t)BTBH_VOLUME_IN_GRID && volumes->views[view_index].integrated != NULL
        ? volumes->views[view_index].integrated
        : volumes->fallback_history;
    out[count].sampler = volumes->linear_sampler;
    count += 1u;
    for (uint32_t field = 0u; field < BTBH_GPU_SCENE_VOLUME_FIELD_COUNT; ++field) {
        const BTBHGPUTexture *textures[2] = {
            window->volumes.fields[field].texture, window->volumes.fields[field].previous_texture,
        };
        for (uint32_t which = 0u; which < 2u; ++which) {
            out[count].texture = textures[which] != NULL && textures[which]->texture != NULL
                ? textures[which]->texture
                : volumes->fallback_field;
            out[count].sampler = volumes->linear_sampler;
            count += 1u;
        }
    }
    return count;
}

/* RFC 0019: how an IN_VOLUMES variant takes a batch's blend (production_volume_in.hlsli's VOLUME_IN_BLEND_*). */
static uint32_t btbh_gpu_scene_volume_in_blend(const BTBHGPUSceneGeometryBatch *batch) {
    switch (batch->blend_mode) {
    case BTBH_GPU_SCENE_BLEND_ALPHA:
        return BTBH_VOLUME_IN_BLEND_ALPHA;
    case BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA:
        return BTBH_VOLUME_IN_BLEND_PREMULTIPLIED;
    case BTBH_GPU_SCENE_BLEND_ADDITIVE:
        return BTBH_VOLUME_IN_BLEND_ADDITIVE;
    default:
        return BTBH_VOLUME_IN_BLEND_MULTIPLIED;
    }
}

/* RFC 0013 phase 2: production_particle_transmittance.vert.hlsl's TransmittanceUniforms (the vertex block; 112
   bytes). The fragment block is four floats: the optical depth's scale and the alpha cutoff. */
typedef struct BTBHGPUSceneTransmittanceUniforms {
    float light_view_projection[16];
    float material_color[4];
    float uv_transform[4];
    /* x the billboard mode, y 1 with the UV rect, zw 0 */
    uint32_t options[4];
} BTBHGPUSceneTransmittanceUniforms;

/* RFC 0013 phase 2's name check: the map's shaders, production_particle_transmittance.vert and .frag, are new in 0.14.0
   and sit beside the host's static vertex shader. A missing one fails the present with its path; a SPIR-V one must
   name its block's member (transmittance_options, transmittance_controls), so that a file of that name that doesn't
   draw the map isn't drawn with. Read when the map's pipeline is made (once). */
static bool btbh_gpu_scene_check_transmittance_shader(
    const char *path,
    const char *name,
    BTBHGPUShaderFormat project_format,
    BTBHGPUSceneReport *report
) {
    size_t byte_count = 0u;
    uint8_t *bytes = (uint8_t *)SDL_LoadFile(path, &byte_count);
    char message[sizeof(report->message)];
    if (bytes == NULL || byte_count == 0u) {
        SDL_free(bytes);
        (void)snprintf(
            message,
            sizeof(message),
            "A particle shadow's map shader is missing (build the shaders from 0.14.0 or later): %s",
            path
        );
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
        return false;
    }
    const bool named =
        project_format != BTBH_GPU_SHADER_FORMAT_SPIRV || btbh_gpu_scene_bytes_name(bytes, byte_count, name);
    SDL_free(bytes);
    if (!named) {
        (void)snprintf(
            message,
            sizeof(message),
            "A particle shadow's map shader doesn't draw the map (build the shaders from 0.14.0 or later): %s",
            path
        );
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
        return false;
    }
    return true;
}

/* RFC 0013 phase 2: the particle transmittance map and its pipeline, made where missing on a frame that draws the map
   (BTBHGPUSceneFrameSetup.particle_shadow_active; `particle_shadow` the lighting's byte): shared by the present and
   the prewarms through btbh_gpu_scene_ensure_model_pipelines.
   The map is RGBA16F at half the sun map's size each way, or a quarter (BTBH_GPU_SCENE_PARTICLE_SHADOW_QUARTER), made
   anew when that changes. Its pipeline draws the flagged batches with no depth target, the colour blended ADD (one,
   one) and the alpha MIN, culling nothing. False, with the report set, when one can't be made. */
static bool btbh_gpu_scene_ensure_particle_shadow(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    BTBHGPUShaderFormat project_format,
    bool particle_shadow_active,
    uint8_t particle_shadow,
    BTBHGPUSceneReport *report
) {
    if (!particle_shadow_active) {
        return true;
    }
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t width = btbh_gpu_particle_shadow_size(runtime->directional_shadow_width, particle_shadow);
    const uint32_t height = btbh_gpu_particle_shadow_size(runtime->directional_shadow_height, particle_shadow);
    if (runtime->particle_transmittance_texture != NULL &&
        (runtime->particle_transmittance_width != width || runtime->particle_transmittance_height != height)) {
        SDL_ReleaseGPUTexture(device, runtime->particle_transmittance_texture);
        runtime->particle_transmittance_texture = NULL;
    }
    if (runtime->particle_transmittance_texture == NULL) {
        SDL_GPUTextureCreateInfo info;
        SDL_zero(info);
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = width;
        info.height = height;
        info.layer_count_or_depth = 1u;
        info.num_levels = 1u;
        info.sample_count = SDL_GPU_SAMPLECOUNT_1;
        runtime->particle_transmittance_texture = SDL_CreateGPUTexture(device, &info);
        if (runtime->particle_transmittance_texture == NULL) {
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
            return false;
        }
        runtime->particle_transmittance_width = width;
        runtime->particle_transmittance_height = height;
    }
    if (runtime->particle_transmittance_pipeline != NULL) {
        return true;
    }
    const char *extension = project_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "metallib" : "spv";
    char vertex_path[BTBH_GPU_SCENE_PATH_CAPACITY];
    char fragment_path[BTBH_GPU_SCENE_PATH_CAPACITY];
    char filename[128];
    (void)snprintf(filename, sizeof(filename), "production_particle_transmittance.vert.%s", extension);
    const bool vertex_named = btbh_gpu_scene_sibling_path(vertex_shader_path, filename, vertex_path);
    (void)snprintf(filename, sizeof(filename), "production_particle_transmittance.frag.%s", extension);
    if (!vertex_named || !btbh_gpu_scene_sibling_path(vertex_shader_path, filename, fragment_path)) {
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, "Particle transmittance shader path is too long");
        return false;
    }
    if (!btbh_gpu_scene_check_transmittance_shader(vertex_path, "transmittance_options", project_format, report) ||
        !btbh_gpu_scene_check_transmittance_shader(fragment_path, "transmittance_controls", project_format, report)) {
        return false;
    }
    const SDL_GPUShaderFormat format = btbh_gpu_scene_shader_format(project_format);
    const char *entrypoint = project_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "main0" : "main";
    /* The vertex stage: the instances, the block; the fragment stage: the albedo, its block. */
    SDL_GPUShader *vertex_shader = btbh_gpu_scene_load_shader(
        device, vertex_path, entrypoint, format, SDL_GPU_SHADERSTAGE_VERTEX, 1u, 0u, 1u, report);
    if (vertex_shader == NULL) {
        return false;
    }
    SDL_GPUShader *fragment_shader = btbh_gpu_scene_load_shader(
        device, fragment_path, entrypoint, format, SDL_GPU_SHADERSTAGE_FRAGMENT, 0u, 1u, 1u, report);
    if (fragment_shader == NULL) {
        SDL_ReleaseGPUShader(device, vertex_shader);
        return false;
    }
    SDL_GPUColorTargetDescription color_target;
    SDL_GPUVertexBufferDescription vertex_buffer;
    SDL_GPUVertexAttribute attributes[3];
    SDL_GPUGraphicsPipelineCreateInfo info;
    SDL_zero(color_target);
    SDL_zero(vertex_buffer);
    SDL_zeroa(attributes);
    SDL_zero(info);
    color_target.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    color_target.blend_state.enable_blend = true;
    color_target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color_target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color_target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    color_target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color_target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color_target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_MIN;
    color_target.blend_state.color_write_mask = 0x0fu;
    vertex_buffer.slot = 0u;
    vertex_buffer.pitch = BTBH_GPU_MODEL_VERTEX_STRIDE;
    vertex_buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    attributes[0].location = 0u;
    attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attributes[0].offset = 0u;
    attributes[1].location = 1u;
    attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
    attributes[1].offset = BTBH_GPU_MODEL_COLOR_OFFSET;
    attributes[2].location = 2u;
    attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    attributes[2].offset = 24u;
    info.vertex_shader = vertex_shader;
    info.fragment_shader = fragment_shader;
    info.vertex_input_state.vertex_buffer_descriptions = &vertex_buffer;
    info.vertex_input_state.num_vertex_buffers = 1u;
    info.vertex_input_state.vertex_attributes = attributes;
    info.vertex_input_state.num_vertex_attributes = 3u;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_CLOCKWISE;
    info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
    info.target_info.color_target_descriptions = &color_target;
    info.target_info.num_color_targets = 1u;
    info.target_info.has_depth_stencil_target = false;
    runtime->particle_transmittance_pipeline = btbh_gpu_create_graphics_pipeline(device, &info);
    SDL_ReleaseGPUShader(device, fragment_shader);
    SDL_ReleaseGPUShader(device, vertex_shader);
    if (runtime->particle_transmittance_pipeline == NULL) {
        btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
        return false;
    }
    return true;
}

/* RFC 0013 phase 2: the particle transmittance map, drawn after the shadow maps with the sun map's matrix (the one the
   receivers read). Cleared to (0, 0, 0, 1); each batch with BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW (that its
   directional_shadow_visibility byte lets in) draws its instances there, with its albedo, colour, UV transform and
   rect, as production_particle_transmittance.vert lays them out. False, with SDL's error set, when the pass failed.
   map: runtime->particle_transmittance_texture, or (RFC 0014) a second view's own. */
static bool btbh_gpu_scene_render_particle_transmittance(
    SDL_GPUCommandBuffer *command,
    BTBHGPUSceneRuntime *runtime,
    SDL_GPUTexture *map,
    const float light_view_projection[16],
    SDL_GPUBuffer *transient_instance_buffer,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *directional_shadow_visibility,
    uint32_t batch_count
) {
    SDL_GPUColorTargetInfo target;
    SDL_zero(target);
    target.texture = map;
    target.clear_color.r = 0.0f;
    target.clear_color.g = 0.0f;
    target.clear_color.b = 0.0f;
    target.clear_color.a = 1.0f;
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    target.cycle = true;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(command, &target, 1u, NULL);
    if (pass == NULL) {
        return false;
    }
    SDL_BindGPUGraphicsPipeline(pass, runtime->particle_transmittance_pipeline);
    BTBHGPUSceneTransmittanceUniforms uniforms;
    SDL_zero(uniforms);
    (void)memcpy(uniforms.light_view_projection, light_view_projection, sizeof(uniforms.light_view_projection));
    SDL_GPUBuffer *bound_index_buffer = NULL;
    for (uint32_t batch_index = 0u; batch_index < batch_count; ++batch_index) {
        const BTBHGPUSceneGeometryBatch *batch = &batches[batch_index];
        if (!btbh_gpu_particle_shadow(batch) ||
            (directional_shadow_visibility != NULL && directional_shadow_visibility[batch_index] == 0u)) {
            continue;
        }
        uniforms.material_color[0] = (float)batch->albedo_red / 255.0f;
        uniforms.material_color[1] = (float)batch->albedo_green / 255.0f;
        uniforms.material_color[2] = (float)batch->albedo_blue / 255.0f;
        uniforms.material_color[3] = (float)batch->albedo_alpha / 255.0f;
        uniforms.uv_transform[0] = batch->uv_scale_x;
        uniforms.uv_transform[1] = batch->uv_scale_y;
        uniforms.uv_transform[2] = batch->uv_offset_x;
        uniforms.uv_transform[3] = batch->uv_offset_y;
        uniforms.options[0] = (uint32_t)batch->billboard_mode;
        uniforms.options[1] = btbh_gpu_particle_uv_rect(batch) ? 1u : 0u;
        SDL_PushGPUVertexUniformData(command, 0u, &uniforms, (uint32_t)sizeof(uniforms));
        const float controls[4] = {
            btbh_gpu_particle_lit(batch) && batch->surface_parameters1[3] > 0.0f ? batch->surface_parameters1[3] : 1.0f,
            batch->alpha_cutoff,
            0.0f,
            0.0f,
        };
        SDL_PushGPUFragmentUniformData(command, 0u, controls, (uint32_t)sizeof(controls));
        const BTBHGPUTexture *albedo =
            batch->albedo_texture != NULL ? batch->albedo_texture : runtime->fallback_texture;
        SDL_GPUTextureSamplerBinding albedo_binding;
        SDL_zero(albedo_binding);
        albedo_binding.texture = albedo->texture;
        albedo_binding.sampler = albedo->sampler;
        SDL_BindGPUFragmentSamplers(pass, 0u, &albedo_binding, 1u);
        SDL_GPUBuffer *instance_buffer =
            batch->instance_buffer != NULL ? batch->instance_buffer->buffer : transient_instance_buffer;
        SDL_BindGPUVertexStorageBuffers(pass, 0u, &instance_buffer, 1u);
        const uint32_t geometry_count =
            batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL ? batch->model->primitive_count : 1u;
        for (uint32_t geometry_index = 0u; geometry_index < geometry_count; ++geometry_index) {
            if (!btbh_gpu_scene_batch_uses_geometry(batch, geometry_index)) {
                continue;
            }
            const BTBHGPUSceneGeometryDraw geometry = btbh_gpu_scene_geometry_draw(batch, geometry_index);
            SDL_GPUBufferBinding vertex_binding;
            SDL_zero(vertex_binding);
            vertex_binding.buffer = geometry.vertex_buffer;
            SDL_BindGPUVertexBuffers(pass, 0u, &vertex_binding, 1u);
            if (geometry.index_buffer != NULL && geometry.index_count > 0u) {
                if (geometry.index_buffer != bound_index_buffer) {
                    SDL_GPUBufferBinding index_binding;
                    SDL_zero(index_binding);
                    index_binding.buffer = geometry.index_buffer;
                    SDL_BindGPUIndexBuffer(pass, &index_binding, SDL_GPU_INDEXELEMENTSIZE_32BIT);
                    bound_index_buffer = geometry.index_buffer;
                }
                SDL_DrawGPUIndexedPrimitives(
                    pass,
                    geometry.index_count,
                    batch->instance_count,
                    geometry.first_index,
                    geometry.vertex_base,
                    batch->first_instance
                );
            } else {
                SDL_DrawGPUPrimitives(
                    pass,
                    geometry.vertex_count,
                    batch->instance_count,
                    (uint32_t)geometry.vertex_base,
                    batch->first_instance
                );
            }
        }
    }
    SDL_EndGPURenderPass(pass);
    return true;
}

static bool btbh_gpu_scene_render_directional_shadow(
    SDL_GPUCommandBuffer *command,
    BTBHGPUSceneRuntime *runtime,
    uint32_t shadow_index,
    SDL_GPUTexture *shadow_texture,
    const float light_view_projection[16],
    const float camera_right[3],
    const float camera_up[3],
    SDL_GPUBuffer *transient_instance_buffer,
    SDL_GPUBuffer *transient_instance_vertex_buffer,
    SDL_GPUBuffer *bone_buffer,
    const uint32_t *bone_offsets,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *directional_shadow_visibility,
    /* RFC 0014: in the spot map, the batches a view's own map takes besides spot_shadow_visible (NULL: every one). */
    const uint8_t *spot_visibility,
    uint32_t batch_count,
    uint8_t shadow_layer,
    bool cycle_texture,
    bool bind_telemetry,
    BTBHGPUSceneTelemetryReport *telemetry,
    bool runs_enabled,
    BTBHGPUSceneRunVerify *verify
) {
    SDL_GPUDepthStencilTargetInfo depth_target;
    SDL_zero(depth_target);
    depth_target.texture = shadow_texture;
    depth_target.clear_depth = 1.0f;
    depth_target.load_op = SDL_GPU_LOADOP_CLEAR;
    depth_target.store_op = SDL_GPU_STOREOP_STORE;
    depth_target.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth_target.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth_target.cycle = cycle_texture;
    depth_target.layer = shadow_layer;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(
        command,
        NULL,
        0u,
        &depth_target
    );
    if (pass == NULL) {
        return false;
    }
    btbh_gpu_scene_run_verify_begin_pass(verify, "shadow");

    uint32_t geometry_cursor = 0u;
    SDL_GPUGraphicsPipeline *bound_pipeline = NULL;
    SDL_GPUBuffer *bound_index_buffer = NULL;
    bool shadow_uniform_bound = false;
    /* The dig mask last given to the fragment-stage pipelines in this pass (RFC 0007). */
    bool dig_bound = false;
    SDL_GPUTexture *bound_dig_texture = NULL;
    /* RFC 0011: the batch whose uniforms, pipeline, dig mask and storage buffers the pass holds (NULL before the first
       draw and after a skinned geometry); a batch that continues its run binds and pushes none of them. The frame's
       part of the shadow uniforms is filled once. */
    const BTBHGPUSceneGeometryBatch *run_batch = NULL;
    BTBHGPUShadowUniforms uniforms;
    (void)memset(&uniforms, 0, sizeof(uniforms));
    (void)memcpy(
        uniforms.light_view_projection,
        light_view_projection,
        sizeof(uniforms.light_view_projection)
    );
    (void)memcpy(
        uniforms.camera_right,
        camera_right,
        sizeof(float) * 3u
    );
    (void)memcpy(
        uniforms.camera_up,
        camera_up,
        sizeof(float) * 3u
    );
    for (uint32_t batch_index = 0u;
         batch_index < batch_count;
         ++batch_index) {
        const BTBHGPUSceneGeometryBatch *batch = &batches[batch_index];
        SDL_GPUBuffer *batch_instance_buffer =
            batch->instance_buffer != NULL
                ? batch->instance_buffer->buffer
                : transient_instance_buffer;
        const uint32_t geometry_count =
            batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                ? batch->model->primitive_count
                : 1u;
        for (uint32_t geometry_index = 0u;
             geometry_index < geometry_count;
             ++geometry_index) {
            if (!btbh_gpu_scene_batch_uses_geometry(
                    batch,
                    geometry_index
                )) {
                continue;
            }
            const uint32_t bone_offset =
                bone_offsets[geometry_cursor];
            geometry_cursor += 1u;
            /* The casters: opaque batches; in the spot (or omni) map those with spot_shadow_visible, in the
               directional ones those the visibility bytes and BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW let in. */
            if (batch->transparency_enabled != 0u ||
                (shadow_index == BTBH_GPU_SCENE_SHADOW_SPOT
                    ? batch->spot_shadow_visible == 0u ||
                        (spot_visibility != NULL && spot_visibility[batch_index] == 0u)
                    : ((directional_shadow_visibility != NULL &&
                        directional_shadow_visibility[batch_index] == 0u) ||
                       (batch->flags & BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW) != 0u))) {
                continue;
            }
            const bool animated = bone_offset != UINT32_MAX;
            /* A dug batch (RFC 0007) takes the pipeline with a fragment stage once its terrain has a mask, so it
               casts no shadow over the crater. */
            const BTBHGPUSdfTerrainMaskBinding *dig = &runtime->dig_bindings[batch_index];
            const bool dug = dig->texture != NULL;
            const bool requires_shadow_discard =
                btbh_gpu_scene_surface_requires_shadow_discard(
                    batch->surface_variant
                ) || dug;
            const bool uses_fast_shadow =
                !animated &&
                !dug &&
                btbh_gpu_scene_surface_uses_fast_shadow_vertex(
                    batch->surface_variant
                ) &&
                batch->billboard_mode ==
                    BTBH_GPU_SCENE_BILLBOARD_DISABLED;
            const bool continues_run =
                runs_enabled &&
                !animated &&
                run_batch != NULL &&
                (run_batch == batch || btbh_gpu_scene_batch_continues_run(run_batch, batch, NULL));
            /* BTBH_GPU_SCENE_RUNS=verify: a draw that continues the run rebuilds its state and compares it. */
            const bool run_check = continues_run && verify != NULL;
            if (continues_run) {
                telemetry->shadow_run_draw_count += 1u;
                if (bind_telemetry) {
                    telemetry->shadow_pipeline_bind_skip_count += 1u;
                }
            }
            if (!continues_run || run_check) {
                btbh_gpu_scene_run_verify_draw(verify, batch_index, run_check);
                if (uses_fast_shadow) {
                    if (!shadow_uniform_bound) {
                        /* (The fast shadow shader reads the block's first 64 bytes, the light's matrix.) */
                        btbh_gpu_scene_run_push_vertex_uniforms(
                            verify,
                            command,
                            0u,
                            light_view_projection,
                            sizeof(float) * 16u,
                            &btbh_gpu_scene_run_shadow_layout
                        );
                        shadow_uniform_bound = true;
                    }
                } else {
                    uniforms.bone_offset = animated ? bone_offset : 0u;
                    uniforms.billboard_mode =
                        (uint32_t)batch->billboard_mode;
                    uniforms.surface_variant =
                        (uint32_t)batch->surface_variant;
                    uniforms.surface_time = batch->surface_time;
                    (void)memcpy(
                        uniforms.surface_parameters0,
                        batch->surface_parameters0,
                        sizeof(uniforms.surface_parameters0)
                    );
                    (void)memcpy(
                        uniforms.surface_parameters1,
                        batch->surface_parameters1,
                        sizeof(uniforms.surface_parameters1)
                    );
                    btbh_gpu_scene_run_push_vertex_uniforms(
                        verify,
                        command,
                        0u,
                        &uniforms,
                        sizeof(uniforms),
                        &btbh_gpu_scene_run_shadow_layout
                    );
                    shadow_uniform_bound = true;
                }
                SDL_GPUGraphicsPipeline *shadow_pipeline = NULL;
                if (animated) {
                    shadow_pipeline = requires_shadow_discard
                        ? runtime->animated_shadow_pipelines[
                            batch->cull_mode
                        ]
                        : runtime
                            ->animated_non_discard_shadow_pipelines[
                                batch->cull_mode
                            ];
                } else {
                    shadow_pipeline = uses_fast_shadow
                        ? runtime->fast_shadow_pipelines[
                            batch->cull_mode
                        ]
                        : requires_shadow_discard
                            ? runtime->shadow_pipelines[
                                batch->cull_mode
                            ]
                            : runtime->non_discard_shadow_pipelines[
                                batch->cull_mode
                            ];
                }
                if (run_check) {
                    btbh_gpu_scene_run_verify_pipeline(verify, shadow_pipeline, bound_pipeline);
                } else if (shadow_pipeline != bound_pipeline) {
                    SDL_BindGPUGraphicsPipeline(pass, shadow_pipeline);
                    bound_pipeline = shadow_pipeline;
                    if (bind_telemetry) {
                        telemetry->shadow_pipeline_bind_count += 1u;
                    }
                } else if (bind_telemetry) {
                    telemetry->shadow_pipeline_bind_skip_count += 1u;
                }
                if (!uses_fast_shadow && requires_shadow_discard &&
                    (!dig_bound || bound_dig_texture != dig->texture)) {
                    BTBHGPUSceneDigMaskUniforms dig_uniforms;
                    btbh_gpu_scene_dig_uniforms(dig, &dig_uniforms);
                    btbh_gpu_scene_run_push_fragment_uniforms(
                        verify,
                        command,
                        0u,
                        &dig_uniforms,
                        (uint32_t)sizeof(dig_uniforms),
                        &btbh_gpu_scene_run_dig_layout
                    );
                    const SDL_GPUTextureSamplerBinding dig_sampler = btbh_gpu_scene_dig_sampler(runtime, dig);
                    btbh_gpu_scene_run_bind_fragment_samplers(verify, pass, &dig_sampler, 1u);
                    if (!run_check) {
                        dig_bound = true;
                        bound_dig_texture = dig->texture;
                    }
                }
                if (animated) {
                    SDL_GPUBuffer *storage_buffers[2] = {
                        batch_instance_buffer,
                        bone_buffer
                    };
                    btbh_gpu_scene_run_bind_vertex_storage_buffers(
                        verify,
                        pass,
                        storage_buffers,
                        2u
                    );
                } else if (!uses_fast_shadow) {
                    btbh_gpu_scene_run_bind_vertex_storage_buffers(
                        verify,
                        pass,
                        &batch_instance_buffer,
                        1u
                    );
                }
                if (run_check) {
                    verify->checking = false;
                } else {
                    run_batch = animated ? NULL : batch;
                }
            }
            const BTBHGPUSceneGeometryDraw geometry =
                btbh_gpu_scene_geometry_draw(batch, geometry_index);
            SDL_GPUBuffer *vertex_buffer = geometry.vertex_buffer;
            SDL_GPUBuffer *index_buffer = geometry.index_buffer;
            const uint32_t vertex_count = geometry.vertex_count;
            const uint32_t index_count = geometry.index_count;
            const uint32_t first_index = geometry.first_index;
            const int32_t vertex_base = geometry.vertex_base;
            SDL_GPUBufferBinding vertex_bindings[2];
            SDL_zeroa(vertex_bindings);
            vertex_bindings[0].buffer = vertex_buffer;
            uint32_t vertex_binding_count = 1u;
            if (uses_fast_shadow) {
                vertex_bindings[1].buffer =
                    batch->instance_buffer != NULL
                        ? batch->instance_buffer->vertex_buffer
                        : transient_instance_vertex_buffer;
                vertex_bindings[1].offset =
                    batch->first_instance *
                    BTBH_GPU_SCENE_INSTANCE_STRIDE;
                vertex_binding_count = 2u;
            }
            SDL_BindGPUVertexBuffers(
                pass,
                0u,
                vertex_bindings,
                vertex_binding_count
            );
            const uint32_t draw_first_instance =
                uses_fast_shadow ? 0u : batch->first_instance;
            if (btbh_gpu_cost_skips_model(
                    batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                        ? batch->model
                        : NULL
                )) {
                /* BTBH_GPU_COST_SKIP_MODEL: not drawn (measurement). */
            } else if (index_buffer != NULL && index_count > 0u) {
                /* SDL tracks every index bind with a scan of the buffers the command buffer used so far, and the
                   binding outlives pipeline changes within a pass: consecutive draws of one geometry (a model's
                   instance ranges, an enemy's batches) bind it once (2026-10-17). */
                if (index_buffer != bound_index_buffer) {
                    SDL_GPUBufferBinding index_binding;
                    SDL_zero(index_binding);
                    index_binding.buffer = index_buffer;
                    SDL_BindGPUIndexBuffer(
                        pass,
                        &index_binding,
                        SDL_GPU_INDEXELEMENTSIZE_32BIT
                    );
                    bound_index_buffer = index_buffer;
                }
                SDL_DrawGPUIndexedPrimitives(
                    pass,
                    index_count,
                    batch->instance_count,
                    first_index,
                    vertex_base,
                    draw_first_instance
                );
            } else {
                SDL_DrawGPUPrimitives(
                    pass,
                    vertex_count,
                    batch->instance_count,
                    (uint32_t) vertex_base,
                    draw_first_instance
                );
            }
            btbh_gpu_cost_record_draw(
                BTBH_GPU_COST_PASS_SHADOW,
                index_buffer != NULL && index_count > 0u
                    ? index_count
                    : vertex_count,
                batch->instance_count,
                batch->instance_buffer != NULL,
                batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                    ? batch->model
                    : NULL,
                batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                    ? NULL
                    : batch->custom_mesh
            );
        }
    }
    SDL_EndGPURenderPass(pass);
    return true;
}

/* A fullscreen pass into `target`, cleared first. scissor: the rect it shades (a target view's, at the target's
   size; since 0.15.0), the rest keeping the clear; NULL shades every pixel. */
static bool btbh_gpu_scene_render_fullscreen(
    SDL_GPUCommandBuffer *command,
    const char *debug_label,
    SDL_GPUGraphicsPipeline *pipeline,
    SDL_GPUTexture *target,
    const void *uniforms,
    uint32_t uniform_size,
    SDL_GPUTextureSamplerBinding *samplers,
    uint32_t sampler_count,
    const SDL_Rect *scissor
) {
    SDL_InsertGPUDebugLabel(command, debug_label);
    SDL_GPUColorTargetInfo color_target;
    SDL_zero(color_target);
    color_target.texture = target;
    color_target.clear_color.r = 0.0f;
    color_target.clear_color.g = 0.0f;
    color_target.clear_color.b = 0.0f;
    color_target.clear_color.a = 1.0f;
    color_target.load_op = SDL_GPU_LOADOP_CLEAR;
    color_target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(
        command,
        &color_target,
        1u,
        NULL
    );
    if (pass == NULL) {
        return false;
    }
    if (scissor != NULL) {
        SDL_SetGPUScissor(pass, scissor);
    }
    if (uniforms != NULL && uniform_size > 0u) {
        SDL_PushGPUFragmentUniformData(
            command,
            0u,
            uniforms,
            uniform_size
        );
    }
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    if (samplers != NULL && sampler_count > 0u) {
        SDL_BindGPUFragmentSamplers(
            pass,
            0u,
            samplers,
            sampler_count
        );
    }
    SDL_DrawGPUPrimitives(pass, 3u, 1u, 0u, 0u);
    SDL_EndGPURenderPass(pass);
    return true;
}

/* RFC 0021 phase 2 (since 0.22.0): btbh_gpu_scene_render_fullscreen into two targets, the second cleared to (0, 0, 1, 0)
   (the half-size reflections' trace and its classes). */
static bool btbh_gpu_scene_render_fullscreen_pair(
    SDL_GPUCommandBuffer *command,
    const char *debug_label,
    SDL_GPUGraphicsPipeline *pipeline,
    SDL_GPUTexture *target,
    SDL_GPUTexture *second,
    const void *uniforms,
    uint32_t uniform_size,
    SDL_GPUTextureSamplerBinding *samplers,
    uint32_t sampler_count,
    const SDL_Rect *scissor
) {
    SDL_InsertGPUDebugLabel(command, debug_label);
    SDL_GPUColorTargetInfo color_targets[2];
    SDL_zeroa(color_targets);
    color_targets[0].texture = target;
    color_targets[0].clear_color.a = 1.0f;
    color_targets[0].load_op = SDL_GPU_LOADOP_CLEAR;
    color_targets[0].store_op = SDL_GPU_STOREOP_STORE;
    color_targets[1].texture = second;
    color_targets[1].clear_color.b = 1.0f;
    color_targets[1].load_op = SDL_GPU_LOADOP_CLEAR;
    color_targets[1].store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(command, color_targets, 2u, NULL);
    if (pass == NULL) {
        return false;
    }
    if (scissor != NULL) {
        SDL_SetGPUScissor(pass, scissor);
    }
    SDL_PushGPUFragmentUniformData(command, 0u, uniforms, uniform_size);
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_BindGPUFragmentSamplers(pass, 0u, samplers, sampler_count);
    SDL_DrawGPUPrimitives(pass, 3u, 1u, 0u, 0u);
    SDL_EndGPURenderPass(pass);
    return true;
}

/* As btbh_gpu_scene_render_fullscreen, drawn over what target holds (a blended pipeline). */
static bool btbh_gpu_scene_render_fullscreen_over(
    SDL_GPUCommandBuffer *command,
    const char *debug_label,
    SDL_GPUGraphicsPipeline *pipeline,
    SDL_GPUTexture *target,
    const void *uniforms,
    uint32_t uniform_size,
    SDL_GPUTextureSamplerBinding *samplers,
    uint32_t sampler_count,
    const SDL_Rect *scissor
) {
    SDL_InsertGPUDebugLabel(command, debug_label);
    SDL_GPUColorTargetInfo color_target;
    SDL_zero(color_target);
    color_target.texture = target;
    color_target.load_op = SDL_GPU_LOADOP_LOAD;
    color_target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(
        command,
        &color_target,
        1u,
        NULL
    );
    if (pass == NULL) {
        return false;
    }
    if (scissor != NULL) {
        SDL_SetGPUScissor(pass, scissor);
    }
    if (uniforms != NULL && uniform_size > 0u) {
        SDL_PushGPUFragmentUniformData(
            command,
            0u,
            uniforms,
            uniform_size
        );
    }
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    if (samplers != NULL && sampler_count > 0u) {
        SDL_BindGPUFragmentSamplers(
            pass,
            0u,
            samplers,
            sampler_count
        );
    }
    SDL_DrawGPUPrimitives(pass, 3u, 1u, 0u, 0u);
    SDL_EndGPURenderPass(pass);
    return true;
}

static bool btbh_gpu_scene_encode_rc_material_sources(
    SDL_GPUCommandBuffer *command,
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneRadianceCascades *config,
    const float camera_right[3],
    const float camera_up[3],
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const uint32_t *bone_offsets,
    uint32_t prepared_geometry_count,
    SDL_GPUBuffer *transient_instance_buffer,
    SDL_GPUBuffer *bone_buffer,
    bool runs_enabled,
    uint32_t *run_draw_count,
    BTBHGPUSceneRunVerify *verify
) {
    if (command == NULL || runtime == NULL || config == NULL ||
        (batches == NULL && batch_count > 0u) ||
        (bone_offsets == NULL && prepared_geometry_count > 0u) ||
        runtime->radiance_cascades.source_field_texture == NULL ||
        runtime->radiance_cascades.source_top_texture == NULL ||
        runtime->radiance_cascades.material_source_pipelines[0] == NULL ||
        runtime->radiance_cascades.material_source_pipelines[1] == NULL ||
        runtime->radiance_cascades.source_field_width == 0u ||
        runtime->radiance_cascades.source_field_height == 0u) {
        return false;
    }
    float origin_x = 0.0f;
    float origin_z = 0.0f;
    float cell_size = 1.0f;
    if (config->occlusion_cascade_count > 0u) {
        origin_x = config->occlusion_cascades[0].origin_world_x;
        origin_z = config->occlusion_cascades[0].origin_world_z;
        cell_size = config->occlusion_cascades[0].cell_size;
    } else {
        origin_x = -0.5f *
            (float)runtime->radiance_cascades.source_field_width;
        origin_z = -0.5f *
            (float)runtime->radiance_cascades.source_field_height;
    }
    const float inverse_world_width = 1.0f /
        ((float)runtime->radiance_cascades.source_field_width * cell_size);
    const float inverse_world_height = 1.0f /
        ((float)runtime->radiance_cascades.source_field_height * cell_size);

    /* The source field and (RFC 0010) the sources' tops, both as the emitter pass left them. */
    SDL_GPUColorTargetInfo targets[2];
    SDL_zeroa(targets);
    targets[0].texture = runtime->radiance_cascades.source_field_texture;
    targets[0].load_op = SDL_GPU_LOADOP_LOAD;
    targets[0].store_op = SDL_GPU_STOREOP_STORE;
    targets[1].texture = runtime->radiance_cascades.source_top_texture;
    targets[1].load_op = SDL_GPU_LOADOP_LOAD;
    targets[1].store_op = SDL_GPU_STOREOP_STORE;
    SDL_InsertGPUDebugLabel(command, "BTBH RC Material Sources");
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(
        command,
        targets,
        2u,
        NULL
    );
    if (pass == NULL) {
        return false;
    }
    btbh_gpu_scene_run_verify_begin_pass(verify, "cascade material source");

    uint32_t geometry_cursor = 0u;
    SDL_GPUGraphicsPipeline *bound_pipeline = NULL;
    SDL_GPUBuffer *bound_index_buffer = NULL;
    /* RFC 0011: the batch whose uniforms, storage buffers, dig mask and samplers the pass holds (NULL before the first
       draw and after a skinned geometry); a batch that continues its run binds and pushes none of them. The frame's
       part of the vertex uniforms is filled once. */
    const BTBHGPUSceneGeometryBatch *run_batch = NULL;
    BTBHGPUSceneUniforms uniforms;
    (void)memset(&uniforms, 0, sizeof(uniforms));
    (void)memcpy(
        uniforms.camera_right,
        camera_right,
        sizeof(float) * 3u
    );
    (void)memcpy(
        uniforms.camera_up,
        camera_up,
        sizeof(float) * 3u
    );
    uniforms.ambient_color_energy[0] = origin_x;
    uniforms.ambient_color_energy[1] = origin_z;
    uniforms.ambient_color_energy[2] = inverse_world_width;
    uniforms.ambient_color_energy[3] = inverse_world_height;
    for (uint32_t batch_index = 0u;
         batch_index < batch_count;
         ++batch_index) {
        const BTBHGPUSceneGeometryBatch *batch = &batches[batch_index];
        /* BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE: no source, whatever it shows (since 0.9.0); nor is a lit particle
           (RFC 0013), with an emission or without. Its geometries still count below, for the bone offsets. */
        const bool material_emits = btbh_gpu_scene_batch_material_source(batch);
        SDL_GPUBuffer *batch_instance_buffer =
            batch->instance_buffer != NULL
                ? batch->instance_buffer->buffer
                : transient_instance_buffer;
        const uint32_t geometry_count =
            batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                ? batch->model->primitive_count
                : 1u;
        for (uint32_t geometry_index = 0u;
             geometry_index < geometry_count;
             ++geometry_index) {
            if (!btbh_gpu_scene_batch_uses_geometry(
                    batch,
                    geometry_index
                )) {
                continue;
            }
            const uint32_t bone_offset = bone_offsets[geometry_cursor];
            geometry_cursor += 1u;
            if (!material_emits) {
                continue;
            }
            const bool animated = bone_offset != UINT32_MAX;
            SDL_GPUGraphicsPipeline *pipeline =
                runtime->radiance_cascades.material_source_pipelines[
                    animated ? 1u : 0u
                ];
            if (pipeline != bound_pipeline) {
                SDL_BindGPUGraphicsPipeline(pass, pipeline);
                bound_pipeline = pipeline;
            }
            const bool continues_run =
                runs_enabled &&
                !animated &&
                run_batch != NULL &&
                (run_batch == batch || btbh_gpu_scene_batch_continues_run(run_batch, batch, NULL));
            /* BTBH_GPU_SCENE_RUNS=verify: a draw that continues the run rebuilds its state and compares it. */
            const bool run_check = continues_run && verify != NULL;
            if (continues_run) {
                *run_draw_count += 1u;
            }
            if (!continues_run || run_check) {
                btbh_gpu_scene_run_verify_draw(verify, batch_index, run_check);
                uniforms.material_color[0] =
                    (float)batch->albedo_red / 255.0f;
                uniforms.material_color[1] =
                    (float)batch->albedo_green / 255.0f;
                uniforms.material_color[2] =
                    (float)batch->albedo_blue / 255.0f;
                uniforms.material_color[3] =
                    (float)batch->albedo_alpha / 255.0f;
                uniforms.uv_transform[0] = batch->uv_scale_x;
                uniforms.uv_transform[1] = batch->uv_scale_y;
                uniforms.uv_transform[2] = batch->uv_offset_x;
                uniforms.uv_transform[3] = batch->uv_offset_y;
                uniforms.bone_offset = animated ? bone_offset : 0u;
                /* RFC 0013: the source's texture coordinate takes the instance's UV rect too. */
                uniforms.instance_uv_rect = btbh_gpu_particle_uv_rect(batch) ? 1u : 0u;
                uniforms.billboard_mode = (uint32_t)batch->billboard_mode;
                uniforms.unlit_enabled = (uint32_t)batch->unlit_enabled;
                uniforms.surface_variant = (uint32_t)batch->surface_variant;
                uniforms.surface_controls[0] = batch->surface_time;
                (void)memcpy(
                    uniforms.surface_parameters0,
                    batch->surface_parameters0,
                    sizeof(uniforms.surface_parameters0)
                );
                (void)memcpy(
                    uniforms.surface_parameters1,
                    batch->surface_parameters1,
                    sizeof(uniforms.surface_parameters1)
                );
                btbh_gpu_scene_run_push_vertex_uniforms(
                    verify,
                    command,
                    0u,
                    &uniforms,
                    (uint32_t)sizeof(uniforms),
                    &btbh_gpu_scene_run_vertex_layout
                );

                BTBHGPUSceneFragmentUniforms fragment_uniforms;
                (void)memset(
                    &fragment_uniforms,
                    0,
                    sizeof(fragment_uniforms)
                );
                fragment_uniforms.emission_color_energy[0] =
                    (float)batch->emission_red / 255.0f;
                fragment_uniforms.emission_color_energy[1] =
                    (float)batch->emission_green / 255.0f;
                fragment_uniforms.emission_color_energy[2] =
                    (float)batch->emission_blue / 255.0f;
                fragment_uniforms.emission_color_energy[3] =
                    batch->emission_energy;
                /* Bit 9 (512): BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR (since 0.11.0), the instance's custom x
                   scales its emission here too (production_light_factor.hlsli). */
                fragment_uniforms.unlit_enabled =
                    (uint32_t)batch->unlit_enabled |
                    (batch->rc_receiver != 0u ? 4u : 0u) |
                    (btbh_gpu_scene_light_factor(batch) ? 512u : 0u);
                fragment_uniforms.alpha_cutoff = batch->alpha_cutoff;
                fragment_uniforms.surface_variant =
                    batch->surface_variant ==
                            BTBH_GPU_SCENE_SURFACE_SOFT_PARTICLE
                        ? (uint32_t)BTBH_GPU_SCENE_SURFACE_NONE
                        : (uint32_t)batch->surface_variant;
                fragment_uniforms.surface_time = batch->surface_time;
                btbh_gpu_scene_run_push_fragment_uniforms(
                    verify,
                    command,
                    0u,
                    &fragment_uniforms,
                    (uint32_t)offsetof(
                        BTBHGPUSceneFragmentUniforms,
                        surface_parameters0
                    ),
                    &btbh_gpu_scene_run_fragment_layout
                );

                SDL_GPUBuffer *storage_buffers[2] = {
                    batch_instance_buffer,
                    bone_buffer
                };
                btbh_gpu_scene_run_bind_vertex_storage_buffers(
                    verify,
                    pass,
                    storage_buffers,
                    animated ? 2u : 1u
                );
                BTBHGPUTexture *albedo_texture =
                    batch->albedo_texture != NULL
                        ? batch->albedo_texture
                        : runtime->fallback_texture;
                BTBHGPUTexture *emission_texture =
                    batch->emission_texture != NULL
                        ? batch->emission_texture
                        : runtime->fallback_texture;
                const BTBHGPUSdfTerrainMaskBinding *dig = &runtime->dig_bindings[batch_index];
                BTBHGPUSceneDigMaskUniforms dig_uniforms;
                btbh_gpu_scene_dig_uniforms(dig, &dig_uniforms);
                btbh_gpu_scene_run_push_fragment_uniforms(
                    verify,
                    command,
                    1u,
                    &dig_uniforms,
                    (uint32_t)sizeof(dig_uniforms),
                    &btbh_gpu_scene_run_dig_layout
                );
                SDL_GPUTextureSamplerBinding samplers[3];
                SDL_zeroa(samplers);
                samplers[0].texture = albedo_texture->texture;
                samplers[0].sampler = albedo_texture->sampler;
                samplers[1].texture = emission_texture->texture;
                samplers[1].sampler = emission_texture->sampler;
                samplers[2] = btbh_gpu_scene_dig_sampler(runtime, dig);
                btbh_gpu_scene_run_bind_fragment_samplers(verify, pass, samplers, 3u);
                if (run_check) {
                    verify->checking = false;
                } else {
                    run_batch = animated ? NULL : batch;
                }
            }

            const BTBHGPUSceneGeometryDraw geometry =
                btbh_gpu_scene_geometry_draw(batch, geometry_index);
            SDL_GPUBuffer *vertex_buffer = geometry.vertex_buffer;
            SDL_GPUBuffer *index_buffer = geometry.index_buffer;
            const uint32_t vertex_count = geometry.vertex_count;
            const uint32_t index_count = geometry.index_count;
            const uint32_t first_index = geometry.first_index;
            const int32_t vertex_base = geometry.vertex_base;
            SDL_GPUBufferBinding vertex_binding;
            SDL_zero(vertex_binding);
            vertex_binding.buffer = vertex_buffer;
            SDL_BindGPUVertexBuffers(pass, 0u, &vertex_binding, 1u);
            if (btbh_gpu_cost_skips_model(
                    batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                        ? batch->model
                        : NULL
                )) {
                /* BTBH_GPU_COST_SKIP_MODEL: not drawn (measurement). */
            } else if (index_buffer != NULL && index_count > 0u) {
                /* SDL tracks every index bind with a scan of the buffers the command buffer used so far, and the
                   binding outlives pipeline changes within a pass: consecutive draws of one geometry (a model's
                   instance ranges, an enemy's batches) bind it once (2026-10-17). */
                if (index_buffer != bound_index_buffer) {
                    SDL_GPUBufferBinding index_binding;
                    SDL_zero(index_binding);
                    index_binding.buffer = index_buffer;
                    SDL_BindGPUIndexBuffer(
                        pass,
                        &index_binding,
                        SDL_GPU_INDEXELEMENTSIZE_32BIT
                    );
                    bound_index_buffer = index_buffer;
                }
                SDL_DrawGPUIndexedPrimitives(
                    pass,
                    index_count,
                    batch->instance_count,
                    first_index,
                    vertex_base,
                    batch->first_instance
                );
            } else {
                SDL_DrawGPUPrimitives(
                    pass,
                    vertex_count,
                    batch->instance_count,
                    (uint32_t) vertex_base,
                    batch->first_instance
                );
            }
            btbh_gpu_cost_record_draw(
                BTBH_GPU_COST_PASS_RC_SOURCE,
                index_buffer != NULL && index_count > 0u
                    ? index_count
                    : vertex_count,
                batch->instance_count,
                batch->instance_buffer != NULL,
                batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                    ? batch->model
                    : NULL,
                batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                    ? NULL
                    : batch->custom_mesh
            );
        }
    }
    SDL_EndGPURenderPass(pass);
    return geometry_cursor == prepared_geometry_count;
}

/* What a scene frame turns on, worked out from its settings and batches by btbh_gpu_scene_prepare_frame. */
typedef struct BTBHGPUSceneFrameSetup {
    bool radiance_cascades_active;
    bool radiance_cascades_fallback_debug;
    bool temporal_active;
    int temporal_window_width;
    uint8_t upscale_mode;
    uint8_t anti_aliasing;
    bool ambient_occlusion_active;
    bool hbao_active;
    bool ssr_active;
    /* RFC 0021 (since 0.20.0): the reflections are traced at half the render size in passes of their own
       (BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION with SSR on); the SSAO's resolve then runs only for the occlusion. */
    bool ssr_half_active;
    bool ssao_resolve_active;
    bool bloom_active;
    bool hdr_composite_active;
    bool soft_particles_active;
    /* RFC 0013: a batch is a lit particle (the distance pass runs). */
    bool lit_particles_active;
    bool refraction_active;
    bool auxiliary_geometry_outputs;
    uint32_t shadow_enabled[3];
    bool omni_shadows_active;
    bool shadows_active;
    /* RFC 0013 phase 2: the particle transmittance map is drawn this frame (BTBHGPUSceneLighting.particle_shadow's
       readers not 0, the sun's shadow on, a batch with BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW), and its setting (who
       reads it, its size). Off, nothing of it is made, drawn or bound but the scene shaders' fallback. */
    bool particle_shadow_active;
    uint8_t particle_shadow;
    /* BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO where it applies (the HBAO, since 0.12.0 its contact mode and the
       SSAO too): the opaque pass writes the scene's own ambient targets under the cascades (unlit_enabled bit 7 for
       production_model_rc*.frag), the cascades' resolve takes the albedo from the emission target, and the occlusion's
       resolve and the SSR read them as without the cascades. */
    bool scene_ambient_targets;
    /* Its contact mode (ssao_contact 1 with the HBAO, since 0.12.0): the opaque pass writes the emission to the
       ambient target's rgb (unlit_enabled bit 10), and the HBAO's passes run before the cascades' (over the scene they
       compose with their bounce light, which they then leave undarkened), their contact resolve keeping the emission
       from the ambient target. */
    bool scene_contact_targets;
    /* BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO's transparent part (with any ambient occlusion since 0.11.0; it
       needed the HBAO's in 0.10.0): under additive cascades, transparent unlit batches take the fast unlit shader, as
       without the cascades (btbh_gpu_scene_batch_fast_unlit). True wherever scene_ambient_targets is. */
    bool cascades_fast_unlit;
    /* BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY where it applies (the reflections on, the cascades off): the
       opaque pass writes the reflectivity to the ambient target's alpha and marks unlit surfaces in the emission
       target's (unlit_enabled bit 6), and the SSR reads them. */
    bool ssr_surface_reflectivity;
    /* RFC 0014: a clipped frame of scene views asked for the radiance cascades, and runs without them
       (BTBH_GPU_SCENE_RC_FALLBACK_VIEWS). */
    bool radiance_cascades_held_for_views;
    /* RFC 0014: the frame is drawn clipped (two views, or one with a clip). */
    bool views_clipped;
    /* RFC 0018 (since 0.18.0): the distortion's source pass and displaced composite run. Set by
       btbh_gpu_scene_prepare_frame where the post has BTBH_GPU_SCENE_POST_DISTORTION (the window's frame only, not in
       the cascades' debug views): a prewarm makes what they need. The present keeps it only when the frame draws a
       source. */
    bool distortion_active;
    /* RFC 0020 (since 0.18.0): the window's cover (NULL: none) and its block (btbh_cover_pack, BTBH_DEBUG_COVER read
       once a present), the same for every pass and view of the frame. */
    const BTBHGPUSceneCover *cover;
    BTBHGPUCoverUniforms cover_uniforms;
    /* RFC 0019 (lit volumes, phase 1): the window's volumes are drawn (set with a quality, the window's frame, not the
       cascades' debug views), at volume_quality (the setting's, or ANALYTIC on a device without 3D storage textures:
       volume_fallback), for volume_view_count views (the present's or the prewarm's, set after
       btbh_gpu_scene_prepare_frame). */
    bool volumes_active;
    uint8_t volume_quality;
    uint8_t volume_fallback;
    uint32_t volume_view_count;
    /* RFC 0019: how IN_VOLUMES batches take them (BTBH_VOLUME_IN_*: the grid or the analytic media). */
    uint8_t volume_in_mode;
    /* RFC 0016: batches with BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS draw in the depth prepass (BTBH_GPU_SCENE_PREPASS
       isn't 0; read once a present or prewarm). Off, the bit is ignored (btbh_gpu_scene_batch_prepassed). */
    bool prepass;
    /* RFC 0016's finders, BTBH_DEBUG_PREPASS (read once a present or prewarm): 1 the hole finder (a frame that draws a
       prepass clears its scene colour to magenta instead of its clear colour), 2 the erosion finder (prepassed batches
       draw in the opaque pass with depth writes on, from the ordinary LESS_EQUAL pipelines, made only then); 0 off. */
    uint8_t prepass_debug;
    /* RFC 0016, BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS in a prewarm's post (since 0.21.0; set by the prewarm
       after btbh_gpu_scene_prepare_frame, false in a present): a prepassed batch's pipelines without the bit are made
       too. */
    bool prewarm_prepass_both_variants;
    /* 0.23.0: the sun's filter the frame draws with, the lighting's directional_shadow_filter after the debug switch
       BTBH_GPU_SCENE_SHADOW_PCF (btbh_gpu_scene_shadow_filter; read once a present or prewarm). */
    uint8_t shadow_filter;
    /* RFC 0022 (since 0.24.0): the lean file the frame's lit batches draw with (a BTBHGPUSceneLeanSet,
       btbh_gpu_scene_lean_set), BTBH_GPU_SCENE_LEAN_OFF when the frame draws the full shaders: the post's
       BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS after the debug switch BTBH_GPU_SCENE_LEAN (btbh_gpu_scene_lean_tier; read
       once a present or prewarm). */
    uint8_t lean_set;
} BTBHGPUSceneFrameSetup;

enum {
    BTBH_GPU_SCENE_PREPASS_DEBUG_OFF = 0,
    BTBH_GPU_SCENE_PREPASS_DEBUG_HOLES = 1,
    BTBH_GPU_SCENE_PREPASS_DEBUG_EROSION = 2
};

/* RFC 0016, test-only (btbh_gpu_internal.h): a clip-space x offset the depth prepass adds to each view's
   view-projection, 0 but in btbh_gpu_scene_prepass_smoke's proof that the finders see a mismatch between the passes. */
static float btbh_gpu_scene_prepass_test_clip_offset;

void btbh_gpu_scene_set_prepass_test_offset(float clip_x) {
    btbh_gpu_scene_prepass_test_clip_offset = clip_x;
}

/* 0.23.0, test-only (btbh_gpu_internal.h): a 4 x 4 depth texture cleared to 0, which the scene pass binds at the model
   shaders' slot 8 (the sun map's comparison binding, which SOFT and TENT_PCF read) in place of the sun map while it is
   set, in the passes of the device it was made on only (btbh_gpu_scene_shadow_compare_test_texture); NULL, the
   default, binds the sun map. With it every comparison tap whose reference is above 0 fails (a receiver at the light's
   near plane, with a reference at or below 0, would still pass LESS_OR_EQUAL), so a frame drawn through the taps is
   fully shadowed and one drawn through TENT's gathers (slot 5) is unchanged: btbh_gpu_scene_shadow_pcf_smoke tells
   which path drew. The device it was made on, for its release, which that device's shutdown makes too
   (btbh_gpu_scene_release_shadow_compare_test). */
static SDL_GPUTexture *btbh_gpu_scene_compare_test_texture;
static SDL_GPUDevice *btbh_gpu_scene_compare_test_device;

void btbh_gpu_scene_release_shadow_compare_test(SDL_GPUDevice *device) {
    if (btbh_gpu_scene_compare_test_texture != NULL &&
        (device == NULL || device == btbh_gpu_scene_compare_test_device)) {
        SDL_ReleaseGPUTexture(btbh_gpu_scene_compare_test_device, btbh_gpu_scene_compare_test_texture);
        btbh_gpu_scene_compare_test_texture = NULL;
        btbh_gpu_scene_compare_test_device = NULL;
    }
}

uint32_t btbh_gpu_scene_lean_pipeline_runtimes(const BTBHGPUWindow *window) {
    if (window == NULL) {
        return 0u;
    }
    uint32_t runtimes = 0u;
    if (window->scene_runtime != NULL && window->scene_runtime->lean_pipelines != NULL) {
        runtimes |= 1u;
    }
    if (window->aside_scene_runtime != NULL && window->aside_scene_runtime->lean_pipelines != NULL) {
        runtimes |= 2u;
    }
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY; ++index) {
        if (window->target_view_runtimes[index] != NULL &&
            window->target_view_runtimes[index]->lean_pipelines != NULL) {
            runtimes |= 4u;
        }
    }
    return runtimes;
}

uint32_t btbh_gpu_scene_lean_detail_runtimes(const BTBHGPUWindow *window) {
    if (window == NULL) {
        return 0u;
    }
    uint32_t runtimes = 0u;
    if (window->scene_runtime != NULL && window->scene_runtime->lean_detail_held) {
        runtimes |= 1u;
    }
    if (window->aside_scene_runtime != NULL && window->aside_scene_runtime->lean_detail_held) {
        runtimes |= 2u;
    }
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY; ++index) {
        if (window->target_view_runtimes[index] != NULL &&
            window->target_view_runtimes[index]->lean_detail_held) {
            runtimes |= 4u;
        }
    }
    return runtimes;
}

/* The hook's texture where a pass of `device` binds slot 8, or NULL (the sun map). (RFC 0022: and a lean frame's sun
   map at slot 5.) */
static SDL_GPUTexture *btbh_gpu_scene_shadow_compare_test_texture(SDL_GPUDevice *device) {
    return btbh_gpu_scene_compare_test_device == device ? btbh_gpu_scene_compare_test_texture : NULL;
}

bool btbh_gpu_scene_set_shadow_compare_test(BTBHGPUWindow *window, bool zero_map) {
    btbh_gpu_scene_release_shadow_compare_test(NULL);
    if (!zero_map) {
        return true;
    }
    if (window == NULL || window->device == NULL || window->device->gpu == NULL) {
        return false;
    }
    SDL_GPUDevice *device = window->device->gpu;
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    /* (Since 0.24.0 the window's sun map's size, which RFC 0022's lean files read from the binding: their depth bias is
       then the sun map's. 0.23.0's was 4 x 4; the full shaders read the size from slot 5, the real map.) */
    info.width = window->scene_directional_shadow_size[0] != 0u
        ? window->scene_directional_shadow_size[0]
        : BTBH_GPU_PRIMARY_DIRECTIONAL_SHADOW_MAP_SIZE;
    info.height = window->scene_directional_shadow_size[1] != 0u
        ? window->scene_directional_shadow_size[1]
        : BTBH_GPU_PRIMARY_DIRECTIONAL_SHADOW_MAP_SIZE;
    info.layer_count_or_depth = 1u;
    info.num_levels = 1u;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture *texture = SDL_CreateGPUTexture(device, &info);
    if (texture == NULL) {
        return false;
    }
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    if (command == NULL) {
        SDL_ReleaseGPUTexture(device, texture);
        return false;
    }
    SDL_GPUDepthStencilTargetInfo depth;
    SDL_zero(depth);
    depth.texture = texture;
    depth.clear_depth = 0.0f;
    depth.load_op = SDL_GPU_LOADOP_CLEAR;
    depth.store_op = SDL_GPU_STOREOP_STORE;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(command, NULL, 0u, &depth);
    if (pass != NULL) {
        SDL_EndGPURenderPass(pass);
    }
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    const bool cleared = pass != NULL && fence != NULL && SDL_WaitForGPUFences(device, true, &fence, 1u);
    if (fence != NULL) {
        SDL_ReleaseGPUFence(device, fence);
    }
    if (!cleared) {
        SDL_ReleaseGPUTexture(device, texture);
        return false;
    }
    btbh_gpu_scene_compare_test_texture = texture;
    btbh_gpu_scene_compare_test_device = device;
    return true;
}

/* RFC 0016: whether a batch draws in the depth prepass (and then at LESS_EQUAL in the opaque pass) this frame: it has
   the bit, and BTBH_GPU_SCENE_PREPASS doesn't ignore it. The present refuses, and (since 0.21.0) the prewarms drop the
   bit from, the batches the prepass can't draw (btbh_gpu_scene_prepass_problem), so such a batch is opaque, static,
   LESS and without a stencil. */
static bool btbh_gpu_scene_batch_prepassed(const BTBHGPUSceneFrameSetup *setup, const BTBHGPUSceneGeometryBatch *batch) {
    return setup->prepass && (batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS) != 0u;
}

/* RFC 0016: the batch a prepassed batch's opaque pipelines are made from: a copy with depth LESS_EQUAL, in `storage`
   (btbh_gpu_scene_ensure_model_pipeline then makes them without depth writes, in the prepass's set); any other batch as
   it is. */
static const BTBHGPUSceneGeometryBatch *btbh_gpu_scene_opaque_pipeline_batch(
    const BTBHGPUSceneFrameSetup *setup,
    const BTBHGPUSceneGeometryBatch *batch,
    BTBHGPUSceneGeometryBatch *storage
) {
    if (!btbh_gpu_scene_batch_prepassed(setup, batch)) {
        return batch;
    }
    *storage = *batch;
    storage->depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
    return storage;
}

/* The horizon-based occlusion's passes (BTBHGPUScenePost.ssao_enabled 2): the HBAO at half resolution, its denoise,
   and its resolve laid over `target` (production_hbao_resolve.frag's blend). mode: what it darkens (1 the ambient
   light, BTBH_GPU_SCENE_SSAO_RC_CONTACT_MODE with the radiance cascades, BTBH_GPU_SCENE_HBAO_CONTACT_MODE contact);
   kept_emission: the texture whose rgb the contact mode keeps (the emission target, or the ambient target under
   KEEP_HBAO's contact part, which carries the emission there). scissor: a target view's rect (since 0.15.0), NULL for
   every pixel. False, with SDL's error set, when a pass failed. */
static bool btbh_gpu_scene_encode_hbao(
    SDL_GPUCommandBuffer *command,
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUScenePost *post,
    const float inverse_view_projection[16],
    float projection_scale_y,
    uint32_t mode,
    SDL_GPUTexture *kept_emission,
    SDL_GPUTexture *target,
    const BTBHGPUSceneScissor *scissor
) {
    SDL_Rect half_rect;
    SDL_Rect render_rect;
    const SDL_Rect *half_scissor =
        btbh_gpu_scene_scissor_at(scissor, runtime->hbao_width, runtime->hbao_height, &half_rect);
    const SDL_Rect *render_scissor = btbh_gpu_scene_scissor_at(
        scissor,
        runtime->scene_color_width,
        runtime->scene_color_height,
        &render_rect
    );
    BTBHGPUSceneHBAOUniforms hbao_uniforms;
    SDL_zero(hbao_uniforms);
    (void)memcpy(
        hbao_uniforms.inverse_view_projection,
        inverse_view_projection,
        sizeof(hbao_uniforms.inverse_view_projection)
    );
    hbao_uniforms.controls[0] = post->ssao_radius;
    hbao_uniforms.controls[1] = post->ssao_intensity;
    hbao_uniforms.controls[2] = post->ssao_power;
    hbao_uniforms.controls[3] = post->ssao_bias;
    hbao_uniforms.options[0] = mode;
    hbao_uniforms.options[1] = post->ssao_debug_view != 0u ? 1u : 0u;
    hbao_uniforms.view[0] = projection_scale_y;
    SDL_GPUTextureSamplerBinding hbao_samplers[2];
    SDL_zeroa(hbao_samplers);
    hbao_samplers[0].texture = runtime->depth_texture;
    hbao_samplers[1].texture = runtime->normal_texture;
    SDL_GPUTextureSamplerBinding denoise_sampler;
    SDL_zero(denoise_sampler);
    denoise_sampler.texture = runtime->hbao_texture;
    SDL_GPUTextureSamplerBinding hbao_resolve_samplers[6];
    SDL_zeroa(hbao_resolve_samplers);
    hbao_resolve_samplers[0].texture = runtime->depth_texture;
    hbao_resolve_samplers[1].texture = runtime->ambient_texture;
    hbao_resolve_samplers[2].texture = runtime->normal_texture;
    hbao_resolve_samplers[3].texture =
        runtime->ambient_specular_texture;
    hbao_resolve_samplers[4].texture =
        runtime->hbao_denoised_texture;
    hbao_resolve_samplers[5].texture = kept_emission;
    hbao_samplers[0].sampler = runtime->scene_color_sampler;
    hbao_samplers[1].sampler = runtime->scene_color_sampler;
    denoise_sampler.sampler = runtime->scene_color_sampler;
    for (uint32_t index = 0u; index < 6u; ++index) {
        hbao_resolve_samplers[index].sampler =
            runtime->scene_color_sampler;
    }
    return btbh_gpu_scene_render_fullscreen(
            command,
            "BTBH HBAO",
            runtime->hbao_pipeline,
            runtime->hbao_texture,
            &hbao_uniforms,
            (uint32_t)sizeof(hbao_uniforms),
            hbao_samplers,
            2u,
            half_scissor
        ) &&
        btbh_gpu_scene_render_fullscreen(
            command,
            "BTBH HBAO Denoise",
            runtime->hbao_denoise_pipeline,
            runtime->hbao_denoised_texture,
            &hbao_uniforms,
            (uint32_t)sizeof(hbao_uniforms),
            &denoise_sampler,
            1u,
            half_scissor
        ) &&
        btbh_gpu_scene_render_fullscreen_over(
            command,
            "BTBH HBAO Resolve",
            runtime->hbao_resolve_pipeline,
            target,
            &hbao_uniforms,
            (uint32_t)sizeof(hbao_uniforms),
            hbao_resolve_samplers,
            6u,
            render_scissor
        );
}

/* ---- RFC 0014: scene views (btbh_gpu_window_scene_present_views, since 0.16.0) ---- */

/* One view of a frame as the present draws it: its camera with the frame's jitter, the lighting and visibility it
   reads, its half of the frame as the passes test it, the shadow maps it reads, its opaque order and what it drew. */
typedef struct BTBHGPUSceneViewFrame {
    const BTBHGPUSceneView *view;
    float view_projection[16];
    float inverse_view_projection[16];
    float projection_scale_y;
    float previous_view_projection[16];
    /* The view's lighting (its spot, lamps and point lights), or the call's. */
    const BTBHGPUSceneLighting *lighting;
    /* The view's own visibility (NULL: every batch the call's lets in); for its sort, the two combined. */
    const uint8_t *visibility;
    const uint8_t *order_visibility;
    /* btbh_gpu_scene_view_planes: zero for the whole frame. */
    float clip_plane[4];
    float uv_plane[4];
    /* The maps it reads: view 0's (slot 0) or its own (slot 1), and their matrices as the receivers read them. */
    uint32_t sun_slot;
    uint32_t spot_slot;
    SDL_GPUTexture *sun_map;
    SDL_GPUTexture *spot_map;
    SDL_GPUTexture *transmittance_map;
    const float *sun_matrix;
    const float *spot_matrix;
    uint32_t *opaque_order;
    uint32_t opaque_order_count;
    /* What it drew (BTBHGPUSceneViewReport). */
    uint32_t draw_count;
    uint32_t instance_count;
    double order_milliseconds;
    uint64_t encode_nanoseconds;
} BTBHGPUSceneViewFrame;

void btbh_gpu_scene_view_planes(
    const float clip[3],
    uint32_t output_width,
    uint32_t output_height,
    uint32_t render_width,
    uint32_t render_height,
    float clip_plane[4],
    float uv_plane[4]
) {
    SDL_memset(clip_plane, 0, sizeof(float) * 4u);
    SDL_memset(uv_plane, 0, sizeof(float) * 4u);
    if ((clip[0] == 0.0f && clip[1] == 0.0f && clip[2] == 0.0f) ||
        output_width == 0u || output_height == 0u || render_width == 0u || render_height == 0u) {
        return;
    }
    const double width = (double)output_width;
    const double height = (double)output_height;
    /* A quarter of a render pixel: the plane's normal measured in render pixels (output pixels scaled by output / render
       each way), so a line at any angle and any render scale grows by a quarter of a pixel of the frame the passes draw.
       Two complementary halves then overlap in a band half a pixel wide: a pixel centre within a quarter pixel of the
       line is drawn by both views (at most one pixel a row across a vertical line, none for a line on a pixel
       boundary), and none is drawn by neither, with room for the float error of the two views' clip distances
       (about 1e-4 pixel at 4K). (RFC 0014 widened by half a pixel: a line on a pixel boundary, as a vertical split
       at the frame's middle, then gave a band two pixels wide.) */
    const double normal_x = (double)clip[0] * width / (double)render_width;
    const double normal_y = (double)clip[1] * height / (double)render_height;
    const double widened = (double)clip[2] + 0.25 * sqrt(normal_x * normal_x + normal_y * normal_y);
    /* x = (x_ndc + 1) W / 2 and y = (1 - y_ndc) H / 2 (SDL's NDC: +y up, pixel rows down): times clip w. */
    clip_plane[0] = (float)((double)clip[0] * width * 0.5);
    clip_plane[1] = (float)(-(double)clip[1] * height * 0.5);
    clip_plane[2] = (float)((double)clip[0] * width * 0.5 + (double)clip[1] * height * 0.5 + widened);
    /* x = u W, y = v H. */
    uv_plane[1] = (float)((double)clip[0] * width);
    uv_plane[2] = (float)((double)clip[1] * height);
    uv_plane[3] = (float)widened;
}

/* Whether a frame of these views (valid) is drawn clipped: two views, or one whose clip isn't zero. One unclipped view
   is the present's frame. */
static bool btbh_gpu_scene_views_clipped(const BTBHGPUSceneView *views, uint32_t view_count) {
    return view_count > 1u ||
        (view_count == 1u && (views[0].clip[0] != 0.0f || views[0].clip[1] != 0.0f || views[0].clip[2] != 0.0f));
}

/* btbh_gpu_window_scene_present_views' (and its prewarm's) refusals of its views (btbh_gpu.h). visibility_count: the
   batches their visibility bytes cover (0: not read). False, with the report set (BTBH_GPU_INVALID_ARGUMENT, naming the
   view), when one is refused. */
static bool btbh_gpu_scene_views_valid(
    const BTBHGPUSceneView *views,
    uint32_t view_count,
    uint32_t visibility_count,
    BTBHGPUSceneReport *report
) {
    char message[sizeof(report->message)];
    if (views == NULL || view_count == 0u || view_count > BTBH_GPU_SCENE_MAX_VIEWS) {
        (void)snprintf(
            message,
            sizeof(message),
            "Invalid GPU scene views: views NULL, or a count of 0 or above %u",
            (unsigned)BTBH_GPU_SCENE_MAX_VIEWS
        );
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
        return false;
    }
    for (uint32_t index = 0u; index < view_count; ++index) {
        const BTBHGPUSceneView *view = &views[index];
        const char *fault = NULL;
        bool finite = true;
        for (uint32_t element = 0u; element < 16u; ++element) {
            finite = finite && isfinite(view->view_projection[element]);
        }
        for (uint32_t axis = 0u; axis < 3u; ++axis) {
            finite = finite && isfinite(view->right[axis]) && isfinite(view->up[axis]) && isfinite(view->position[axis]);
        }
        float inverse[16];
        const float projection_scale_y = sqrtf(
            view->view_projection[1] * view->view_projection[1] +
            view->view_projection[5] * view->view_projection[5] +
            view->view_projection[9] * view->view_projection[9]
        );
        if (!finite) {
            fault = "its view_projection, right, up or position isn't finite";
        } else if (!btbh_gpu_scene_invert_matrix4(view->view_projection, inverse) ||
                   !isfinite(projection_scale_y) ||
                   projection_scale_y <= 0.0f) {
            fault = "its view-projection matrix is not invertible";
        } else if (!isfinite(view->clip[0]) || !isfinite(view->clip[1]) || !isfinite(view->clip[2])) {
            fault = "its clip isn't finite";
        } else if (view->clip[0] == 0.0f && view->clip[1] == 0.0f && (view_count > 1u || view->clip[2] != 0.0f)) {
            /* (clip[0] and clip[1] 0 with clip[2] not: no line, the whole frame or none of it.) */
            fault = view_count > 1u
                ? "two views need each a clip line (clip[0] or clip[1] not 0)"
                : "its clip has no line (clip[0] and clip[1] 0) but clip[2] isn't 0: all zero for the whole frame";
        } else if ((view->flags & ~(uint32_t)BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET) != 0u || view->reserved != 0u) {
            fault = "an unknown flag, or reserved isn't 0";
        } else if (view->lighting != NULL && !btbh_gpu_scene_lighting_valid(view->lighting)) {
            fault = "its lighting is invalid";
        } else {
            for (uint32_t batch = 0u; batch < visibility_count && fault == NULL; ++batch) {
                if ((view->visibility != NULL && view->visibility[batch] > 1u) ||
                    (view->shadow_visibility != NULL && view->shadow_visibility[batch] > 1u)) {
                    fault = "a visibility or shadow_visibility byte is above 1";
                }
            }
        }
        if (fault != NULL) {
            (void)snprintf(message, sizeof(message), "GPU scene view %u: %s", (unsigned)index, fault);
            btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
            return false;
        }
    }
    return true;
}

/* The second view's own sun and spot maps for a frame of these views: a view whose matrix differs from view 0's (byte
   for byte) has its own, when the frame draws that map (the call's sun or spot shadow on; never for an omni spot,
   whose map is the call's). */
static void btbh_gpu_scene_view_own_maps(
    const BTBHGPUSceneView *views,
    uint32_t view_count,
    const BTBHGPUSceneLighting *lighting,
    const uint32_t shadow_enabled[3],
    bool *own_sun,
    bool *own_spot
) {
    *own_sun = false;
    *own_spot = false;
    if (view_count < 2u) {
        return;
    }
    const BTBHGPUSceneLighting *first = views[0].lighting != NULL ? views[0].lighting : lighting;
    const BTBHGPUSceneLighting *second = views[1].lighting != NULL ? views[1].lighting : lighting;
    *own_sun =
        shadow_enabled[0] != 0u &&
        memcmp(
            first->directional_shadow_view_projection,
            second->directional_shadow_view_projection,
            sizeof(first->directional_shadow_view_projection)
        ) != 0;
    *own_spot =
        shadow_enabled[2] != 0u &&
        lighting->spot_shadow_is_omni == 0u &&
        memcmp(
            first->spot_shadow_view_projection,
            second->spot_shadow_view_projection,
            sizeof(first->spot_shadow_view_projection)
        ) != 0;
}

/* A clipped frame's vertex shaders must write the clip distance (this release's production_model.vert, its table and
   lifted siblings, production_animated_model.vert): SPIR-V that doesn't would draw every view over the whole frame. Each
   one a geometry of the frame draws with is read once (bone_offsets: btbh_gpu_scene_prepare_bones'), and
   production_post_view.vert beside the post vertex shader must exist (and, in SPIR-V, clip): read once too, in either
   format (a split frame stats no file). Metal libraries aren't otherwise read. False, with the report set
   (BTBH_GPU_INVALID_ARGUMENT, the path), when one doesn't. */
static bool btbh_gpu_scene_check_view_shaders(
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const uint32_t *bone_offsets,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *post_vertex_shader_path,
    BTBHGPUShaderFormat shader_format,
    BTBHGPUSceneReport *report
) {
    char message[sizeof(report->message)];
    char post_view_path[BTBH_GPU_SCENE_PATH_CAPACITY];
    if (!btbh_gpu_scene_sibling_path(
            post_vertex_shader_path,
            shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB
                ? "production_post_view.vert.metallib"
                : "production_post_view.vert.spv",
            post_view_path
        )) {
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, "Scene views' post vertex shader path is too long");
        return false;
    }
    /* (Kept by path in runtime->scene_shader_checks, as the clip distance's test: only a missing file is looked for
       again.) */
    if (btbh_gpu_scene_shader_check(runtime, post_view_path) == NULL) {
        (void)snprintf(
            message,
            sizeof(message),
            "Scene views need production_post_view.vert beside the post vertex shader (build the shaders from 0.16.0 "
            "or later): %s",
            post_view_path
        );
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
        return false;
    }
    if (shader_format != BTBH_GPU_SHADER_FORMAT_SPIRV) {
        return true;
    }
    /* Bit 0 production_model.vert, 1 the table's, 2 the lifted, 3 the lifted table's, 4 the skinned, 5 the post view. */
    uint32_t wanted = 1u << 5u;
    uint32_t cursor = 0u;
    for (uint32_t index = 0u; index < batch_count; ++index) {
        const BTBHGPUSceneGeometryBatch *batch = &batches[index];
        const uint32_t geometry_count =
            batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL ? batch->model->primitive_count : 1u;
        for (uint32_t geometry = 0u; geometry < geometry_count; ++geometry) {
            if (!btbh_gpu_scene_batch_uses_geometry(batch, geometry)) {
                continue;
            }
            if (bone_offsets[cursor++] != UINT32_MAX) {
                wanted |= 1u << 4u;
            } else {
                wanted |= 1u << ((btbh_gpu_height_lift_active(batch) ? 2u : 0u) +
                    (btbh_gpu_world_detail_table_active(batch) ? 1u : 0u));
            }
        }
    }
    static const char *const names[4] = {
        NULL,
        "production_model_detail_table.vert.spv",
        "production_model_lift.vert.spv",
        "production_model_detail_table_lift.vert.spv",
    };
    for (uint32_t which = 0u; which < 6u; ++which) {
        if ((wanted & (1u << which)) == 0u) {
            continue;
        }
        char path[BTBH_GPU_SCENE_PATH_CAPACITY];
        const char *given = which == 0u ? vertex_shader_path : (which == 4u ? animated_vertex_shader_path : NULL);
        if (which == 5u) {
            (void)memcpy(path, post_view_path, strlen(post_view_path) + 1u);
        } else if (given != NULL) {
            const size_t length = strlen(given);
            if (length + 1u > sizeof(path)) {
                continue;
            }
            (void)memcpy(path, given, length + 1u);
        } else if (!btbh_gpu_scene_sibling_path(vertex_shader_path, names[which], path)) {
            continue;
        }
        const BTBHGPUSceneShaderCheck *checked = btbh_gpu_scene_shader_check(runtime, path);
        if (checked == NULL || checked->has_clip_distance) {
            continue;
        }
        (void)snprintf(
            message,
            sizeof(message),
            "Scene views need vertex shaders that write the clip distance (build the shaders from 0.16.0 or later): %s",
            path
        );
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, message);
        return false;
    }
    return true;
}

/* The clipped screen-space passes' pipelines a clipped frame with these settings draws with, made where missing:
   production_post_view.vert with the SSAO's three (with the SSAO resolve), the HBAO's three, the distance pass's (when
   a batch needs it: a missing one only leaves distance_ready false, as the present's own), the HDR composite's and
   (RFC 0021) the half-size reflections' three. False, with the report set, when one can't be made. */
static bool btbh_gpu_scene_ensure_view_pipelines(
    BTBHGPUWindow *window,
    const BTBHGPUSceneFrameSetup *setup,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    bool *distance_ready,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    const char *extension = shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "metallib" : "spv";
    char vertex_path[BTBH_GPU_SCENE_PATH_CAPACITY];
    char filename[128];
    (void)snprintf(filename, sizeof(filename), "production_post_view.vert.%s", extension);
    if (!btbh_gpu_scene_sibling_path(post_vertex_shader_path, filename, vertex_path)) {
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, "Scene views' post vertex shader path is too long");
        return false;
    }
    const SDL_GPUColorTargetBlendState over = btbh_gpu_scene_hbao_over_blend();
    const SDL_GPUTextureFormat one = SDL_GPU_TEXTUREFORMAT_INVALID;
    const struct {
        const char *name;
        SDL_GPUTextureFormat format;
        SDL_GPUTextureFormat second;
        uint32_t sampler_count;
        bool over;
        bool wanted;
    } passes[BTBH_GPU_SCENE_VIEW_PIPELINE_COUNT] = {
        {"production_ssao.frag", SDL_GPU_TEXTUREFORMAT_R8_UNORM, one, 2u, false, setup->ssao_resolve_active},
        {"production_ssao_denoise.frag", SDL_GPU_TEXTUREFORMAT_R8_UNORM, one, 3u, false, setup->ssao_resolve_active},
        {"production_ssao_resolve.frag", runtime->scene_color_format, one, 7u, false, setup->ssao_resolve_active},
        {"production_hbao.frag", SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, one, 2u, false, setup->hbao_active},
        {"production_hbao_denoise.frag", SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, one, 1u, false, setup->hbao_active},
        {"production_hbao_resolve.frag", runtime->scene_color_format, one, 6u, true, setup->hbao_active},
        {"production_scene_distance.frag", SDL_GPU_TEXTUREFORMAT_R32_FLOAT, one, 1u, false,
            setup->soft_particles_active || setup->refraction_active || setup->lit_particles_active},
        {"production_hdr_composite.frag", SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, one, 3u, false,
            setup->hdr_composite_active},
        /* RFC 0021: the half-size reflections' trace (since 0.22.0 with the classes beside it), temporal filter (0.20.0's
           denoise until 0.22.0) and upsample (btbh_gpu_scene_ensure_ssr_half's). */
        {"production_ssr_trace.frag", SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, 7u,
            false, setup->ssr_half_active},
        {"production_ssr_temporal.frag", SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, one, 7u, false,
            setup->ssr_half_active},
        {"production_ssr_upsample.frag", runtime->scene_color_format, one, 7u, true, setup->ssr_half_active},
    };
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_VIEW_PIPELINE_COUNT; ++index) {
        if (!passes[index].wanted || runtime->view_pipelines[index] != NULL) {
            continue;
        }
        char fragment_path[BTBH_GPU_SCENE_PATH_CAPACITY];
        (void)snprintf(filename, sizeof(filename), "%s.%s", passes[index].name, extension);
        BTBHGPUSceneReport pass_report;
        SDL_zero(pass_report);
        const bool made =
            btbh_gpu_scene_sibling_path(post_fragment_shader_path, filename, fragment_path) &&
            btbh_gpu_scene_create_fullscreen_pipeline_staged(
                window,
                vertex_path,
                fragment_path,
                shader_format,
                passes[index].format,
                passes[index].second,
                passes[index].sampler_count,
                passes[index].over ? &over : NULL,
                1u,
                &runtime->view_pipelines[index],
                &pass_report
            );
        if (made) {
            continue;
        }
        if (index == BTBH_GPU_SCENE_VIEW_PIPELINE_DISTANCE) {
            /* (As the present's own distance pass: soft particles then draw unfaded.) */
            continue;
        }
        if (pass_report.result != BTBH_GPU_OK) {
            btbh_gpu_scene_error(report, pass_report.result, pass_report.message);
        } else {
            btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, "Scene views' post shader path is too long");
        }
        return false;
    }
    if (distance_ready != NULL) {
        *distance_ready = runtime->view_pipelines[BTBH_GPU_SCENE_VIEW_PIPELINE_DISTANCE] != NULL;
    }
    return true;
}

/* The second view's own maps, made where missing (own_sun, own_spot), and its particle transmittance map with its own
   sun map on a frame that draws the map: the sun map at the primary map's size and the transmittance map at its share
   of it, made anew when that changes (their retained state then starts afresh). The shadow resources exist
   (btbh_gpu_scene_prepare_frame). False, with the report set, when one can't be made. */
static bool btbh_gpu_scene_ensure_view_shadow_maps(
    BTBHGPUWindow *window,
    bool own_sun,
    bool own_spot,
    bool particle_shadow_active,
    uint8_t particle_shadow,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    SDL_GPUDevice *device = window->device->gpu;
    if (runtime->view_shadow_textures[0] != NULL &&
        (runtime->view_shadow_width != runtime->directional_shadow_width ||
         runtime->view_shadow_height != runtime->directional_shadow_height)) {
        SDL_ReleaseGPUTexture(device, runtime->view_shadow_textures[0]);
        runtime->view_shadow_textures[0] = NULL;
        runtime->view_retained_shadow_ready[0] = 0u;
    }
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.layer_count_or_depth = 1u;
    info.num_levels = 1u;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    if (own_sun && runtime->view_shadow_textures[0] == NULL) {
        info.width = runtime->directional_shadow_width;
        info.height = runtime->directional_shadow_height;
        runtime->view_shadow_textures[0] = SDL_CreateGPUTexture(device, &info);
        if (runtime->view_shadow_textures[0] == NULL) {
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
            return false;
        }
        runtime->view_shadow_width = info.width;
        runtime->view_shadow_height = info.height;
        runtime->view_retained_shadow_ready[0] = 0u;
    }
    if (own_spot && runtime->view_shadow_textures[1] == NULL) {
        info.width = BTBH_GPU_SPOT_SHADOW_MAP_SIZE;
        info.height = BTBH_GPU_SPOT_SHADOW_MAP_SIZE;
        runtime->view_shadow_textures[1] = SDL_CreateGPUTexture(device, &info);
        if (runtime->view_shadow_textures[1] == NULL) {
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
            return false;
        }
        runtime->view_retained_shadow_ready[1] = 0u;
    }
    if (!own_sun || !particle_shadow_active) {
        return true;
    }
    const uint32_t width = btbh_gpu_particle_shadow_size(runtime->directional_shadow_width, particle_shadow);
    const uint32_t height = btbh_gpu_particle_shadow_size(runtime->directional_shadow_height, particle_shadow);
    if (runtime->view_particle_transmittance_texture != NULL &&
        (runtime->view_particle_transmittance_width != width ||
         runtime->view_particle_transmittance_height != height)) {
        SDL_ReleaseGPUTexture(device, runtime->view_particle_transmittance_texture);
        runtime->view_particle_transmittance_texture = NULL;
    }
    if (runtime->view_particle_transmittance_texture == NULL) {
        SDL_GPUTextureCreateInfo map_info;
        SDL_zero(map_info);
        map_info.type = SDL_GPU_TEXTURETYPE_2D;
        map_info.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        map_info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        map_info.width = width;
        map_info.height = height;
        map_info.layer_count_or_depth = 1u;
        map_info.num_levels = 1u;
        map_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
        runtime->view_particle_transmittance_texture = SDL_CreateGPUTexture(device, &map_info);
        if (runtime->view_particle_transmittance_texture == NULL) {
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
            return false;
        }
        runtime->view_particle_transmittance_width = width;
        runtime->view_particle_transmittance_height = height;
    }
    return true;
}

/* Room for the second view's opaque order and the views' combined visibility (batch_count each). */
static bool btbh_gpu_scene_ensure_view_order(BTBHGPUSceneRuntime *runtime, uint32_t batch_count) {
    if (batch_count <= runtime->view_order_capacity) {
        return true;
    }
    uint32_t *order = (uint32_t *)realloc(runtime->view_opaque_order, sizeof(uint32_t) * batch_count);
    if (order == NULL) {
        return false;
    }
    runtime->view_opaque_order = order;
    uint8_t *visibility = (uint8_t *)realloc(runtime->view_visibility, 2u * (size_t)batch_count);
    if (visibility == NULL) {
        return false;
    }
    runtime->view_visibility = visibility;
    runtime->view_order_capacity = batch_count;
    return true;
}

/* btbh_gpu_scene_render_fullscreen_views with a second target (RFC 0021 phase 2, since 0.22.0: the half-size
   reflections' trace and its classes; NULL for none), cleared to (0, 0, 1, 0) first (the classes' clear: a wall's). */
static bool btbh_gpu_scene_render_fullscreen_views_pair(
    SDL_GPUCommandBuffer *command,
    const char *debug_label,
    SDL_GPUGraphicsPipeline *pipeline,
    SDL_GPUTexture *target,
    SDL_GPUTexture *second,
    bool over,
    const void *blocks,
    uint32_t block_size,
    size_t block_stride,
    SDL_GPUTextureSamplerBinding *samplers,
    uint32_t sampler_count,
    const BTBHGPUSceneViewFrame *views,
    uint32_t view_count
) {
    SDL_InsertGPUDebugLabel(command, debug_label);
    SDL_GPUColorTargetInfo color_targets[2];
    SDL_zeroa(color_targets);
    color_targets[0].texture = target;
    color_targets[0].clear_color.a = 1.0f;
    color_targets[0].load_op = over ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
    color_targets[0].store_op = SDL_GPU_STOREOP_STORE;
    color_targets[1].texture = second;
    color_targets[1].clear_color.b = 1.0f;
    color_targets[1].load_op = SDL_GPU_LOADOP_CLEAR;
    color_targets[1].store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(command, color_targets, second != NULL ? 2u : 1u, NULL);
    if (pass == NULL) {
        return false;
    }
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    if (samplers != NULL && sampler_count > 0u) {
        SDL_BindGPUFragmentSamplers(pass, 0u, samplers, sampler_count);
    }
    for (uint32_t index = 0u; index < view_count; ++index) {
        SDL_PushGPUVertexUniformData(command, 0u, views[index].clip_plane, (uint32_t)sizeof(views[index].clip_plane));
        SDL_PushGPUFragmentUniformData(
            command,
            0u,
            (const uint8_t *)blocks + block_stride * index,
            block_size
        );
        SDL_DrawGPUPrimitives(pass, 3u, 1u, 0u, 0u);
    }
    SDL_EndGPURenderPass(pass);
    return true;
}

/* btbh_gpu_scene_render_fullscreen for a clipped frame: one pass into `target` (cleared first, or loaded for a blended
   pipeline: over), where each view draws its full-screen triangle clipped to its half (production_post_view.vert's block,
   its clip_plane) with its own fragment block (blocks + view * block_stride, block_size bytes). */
static bool btbh_gpu_scene_render_fullscreen_views(
    SDL_GPUCommandBuffer *command,
    const char *debug_label,
    SDL_GPUGraphicsPipeline *pipeline,
    SDL_GPUTexture *target,
    bool over,
    const void *blocks,
    uint32_t block_size,
    size_t block_stride,
    SDL_GPUTextureSamplerBinding *samplers,
    uint32_t sampler_count,
    const BTBHGPUSceneViewFrame *views,
    uint32_t view_count
) {
    return btbh_gpu_scene_render_fullscreen_views_pair(command, debug_label, pipeline, target, NULL, over, blocks,
        block_size, block_stride, samplers, sampler_count, views, view_count);
}

/* RFC 0018 (0.19.1): where BTBH_DEBUG_DISTORTION shows a view's field on a clipped frame: a box in the frame's corner
   deepest in the view's half (its clip plane, as production_post_view.vert takes it: drawn where x * plane.x + y *
   plane.y + plane.z >= 0 in NDC), a third of the frame each way, or a quarter, a fifth or a sixth where a third doesn't
   lie wholly in the half. False where none does (the view shows no box). */
bool btbh_gpu_scene_distortion_debug_box(
    const float clip_plane[4],
    uint32_t width,
    uint32_t height,
    SDL_Rect *box
) {
    /* NDC corners: top left, top right, bottom left, bottom right (+y up). */
    static const float corners[4][2] = { { -1.0f, 1.0f }, { 1.0f, 1.0f }, { -1.0f, -1.0f }, { 1.0f, -1.0f } };
    uint32_t best = 0u;
    float best_distance = -INFINITY;
    for (uint32_t corner = 0u; corner < 4u; ++corner) {
        const float distance =
            clip_plane[0] * corners[corner][0] + clip_plane[1] * corners[corner][1] + clip_plane[2];
        if (distance > best_distance) {
            best_distance = distance;
            best = corner;
        }
    }
    for (uint32_t divisor = 3u; divisor <= 6u; ++divisor) {
        const int box_width = (int)(width / divisor);
        const int box_height = (int)(height / divisor);
        if (box_width < 8 || box_height < 8) {
            return false;
        }
        const int x = corners[best][0] < 0.0f ? 0 : (int)width - box_width;
        const int y = corners[best][1] > 0.0f ? 0 : (int)height - box_height;
        bool inside = true;
        for (uint32_t corner = 0u; corner < 4u && inside; ++corner) {
            const float px = (float)(x + ((corner & 1u) != 0u ? box_width : 0));
            const float py = (float)(y + ((corner & 2u) != 0u ? box_height : 0));
            const float ndc_x = 2.0f * px / (float)width - 1.0f;
            const float ndc_y = 1.0f - 2.0f * py / (float)height;
            inside = clip_plane[0] * ndc_x + clip_plane[1] * ndc_y + clip_plane[2] >= 0.0f;
        }
        if (inside) {
            box->x = x;
            box->y = y;
            box->w = box_width;
            box->h = box_height;
            return true;
        }
    }
    return false;
}

/* RFC 0018 (0.19.1): the distortion composite of a clipped frame with BTBH_DEBUG_DISTORTION. Each view draws its half as
   without the debug view (`blocks`, the debug flag clear), then its field in its box (btbh_gpu_scene_distortion_debug_box;
   `debug_blocks`, the flag set): the viewport is the box, so the triangle's texture coordinates span the whole frame
   there, and the view's clip plane, taken in the box, keeps its half of the field. The scene stays visible round it. */
static bool btbh_gpu_scene_render_distortion_debug_views(
    SDL_GPUCommandBuffer *command,
    SDL_GPUGraphicsPipeline *pipeline,
    SDL_GPUTexture *target,
    uint32_t target_width,
    uint32_t target_height,
    const BTBHGPUSceneDistortionCompositeUniforms *blocks,
    const BTBHGPUSceneDistortionCompositeUniforms *debug_blocks,
    SDL_GPUTextureSamplerBinding *samplers,
    uint32_t sampler_count,
    const BTBHGPUSceneViewFrame *views,
    uint32_t view_count
) {
    if (!btbh_gpu_scene_render_fullscreen_views(
            command,
            "BTBH HDR Composite Views (distortion)",
            pipeline,
            target,
            false,
            blocks,
            (uint32_t)sizeof(blocks[0]),
            sizeof(blocks[0]),
            samplers,
            sampler_count,
            views,
            view_count
        )) {
        return false;
    }
    SDL_InsertGPUDebugLabel(command, "BTBH HDR Composite Views (BTBH_DEBUG_DISTORTION boxes)");
    SDL_GPUColorTargetInfo color_target;
    SDL_zero(color_target);
    color_target.texture = target;
    color_target.load_op = SDL_GPU_LOADOP_LOAD;
    color_target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(command, &color_target, 1u, NULL);
    if (pass == NULL) {
        return false;
    }
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_BindGPUFragmentSamplers(pass, 0u, samplers, sampler_count);
    for (uint32_t index = 0u; index < view_count; ++index) {
        SDL_Rect box;
        if (!btbh_gpu_scene_distortion_debug_box(views[index].clip_plane, target_width, target_height, &box)) {
            continue;
        }
        const SDL_GPUViewport viewport = {
            (float)box.x, (float)box.y, (float)box.w, (float)box.h, 0.0f, 1.0f
        };
        SDL_SetGPUViewport(pass, &viewport);
        SDL_SetGPUScissor(pass, &box);
        SDL_PushGPUVertexUniformData(command, 0u, views[index].clip_plane, (uint32_t)sizeof(views[index].clip_plane));
        SDL_PushGPUFragmentUniformData(command, 0u, &debug_blocks[index], (uint32_t)sizeof(debug_blocks[index]));
        SDL_DrawGPUPrimitives(pass, 3u, 1u, 0u, 0u);
    }
    SDL_EndGPURenderPass(pass);
    return true;
}

/* btbh_gpu_scene_encode_hbao for a clipped frame: each pass draws every view clipped to its half, with its own
   matrices and its half's plane (BTBHGPUSceneHBAOUniforms.view yzw), so that no tap crosses the line. */
static bool btbh_gpu_scene_encode_hbao_views(
    SDL_GPUCommandBuffer *command,
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneViewFrame *views,
    uint32_t view_count,
    uint32_t mode,
    SDL_GPUTexture *kept_emission,
    SDL_GPUTexture *target
) {
    BTBHGPUSceneHBAOUniforms blocks[BTBH_GPU_SCENE_MAX_VIEWS];
    SDL_zeroa(blocks);
    for (uint32_t index = 0u; index < view_count; ++index) {
        BTBHGPUSceneHBAOUniforms *block = &blocks[index];
        (void)memcpy(
            block->inverse_view_projection,
            views[index].inverse_view_projection,
            sizeof(block->inverse_view_projection)
        );
        block->controls[0] = post->ssao_radius;
        block->controls[1] = post->ssao_intensity;
        block->controls[2] = post->ssao_power;
        block->controls[3] = post->ssao_bias;
        block->options[0] = mode;
        block->options[1] = post->ssao_debug_view != 0u ? 1u : 0u;
        block->view[0] = views[index].projection_scale_y;
        block->view[1] = views[index].uv_plane[1];
        block->view[2] = views[index].uv_plane[2];
        block->view[3] = views[index].uv_plane[3];
    }
    SDL_GPUTextureSamplerBinding hbao_samplers[2];
    SDL_zeroa(hbao_samplers);
    hbao_samplers[0].texture = runtime->depth_texture;
    hbao_samplers[1].texture = runtime->normal_texture;
    SDL_GPUTextureSamplerBinding denoise_sampler;
    SDL_zero(denoise_sampler);
    denoise_sampler.texture = runtime->hbao_texture;
    SDL_GPUTextureSamplerBinding resolve_samplers[6];
    SDL_zeroa(resolve_samplers);
    resolve_samplers[0].texture = runtime->depth_texture;
    resolve_samplers[1].texture = runtime->ambient_texture;
    resolve_samplers[2].texture = runtime->normal_texture;
    resolve_samplers[3].texture = runtime->ambient_specular_texture;
    resolve_samplers[4].texture = runtime->hbao_denoised_texture;
    resolve_samplers[5].texture = kept_emission;
    hbao_samplers[0].sampler = runtime->scene_color_sampler;
    hbao_samplers[1].sampler = runtime->scene_color_sampler;
    denoise_sampler.sampler = runtime->scene_color_sampler;
    for (uint32_t index = 0u; index < 6u; ++index) {
        resolve_samplers[index].sampler = runtime->scene_color_sampler;
    }
    return btbh_gpu_scene_render_fullscreen_views(
            command,
            "BTBH HBAO Views",
            runtime->view_pipelines[BTBH_GPU_SCENE_VIEW_PIPELINE_HBAO],
            runtime->hbao_texture,
            false,
            blocks,
            (uint32_t)sizeof(blocks[0]),
            sizeof(blocks[0]),
            hbao_samplers,
            2u,
            views,
            view_count
        ) &&
        btbh_gpu_scene_render_fullscreen_views(
            command,
            "BTBH HBAO Denoise Views",
            runtime->view_pipelines[BTBH_GPU_SCENE_VIEW_PIPELINE_HBAO_DENOISE],
            runtime->hbao_denoised_texture,
            false,
            blocks,
            (uint32_t)sizeof(blocks[0]),
            sizeof(blocks[0]),
            &denoise_sampler,
            1u,
            views,
            view_count
        ) &&
        btbh_gpu_scene_render_fullscreen_views(
            command,
            "BTBH HBAO Resolve Views",
            runtime->view_pipelines[BTBH_GPU_SCENE_VIEW_PIPELINE_HBAO_RESOLVE],
            target,
            true,
            blocks,
            (uint32_t)sizeof(blocks[0]),
            sizeof(blocks[0]),
            resolve_samplers,
            6u,
            views,
            view_count
        );
}

/* The frame's part of the geometry passes' two uniform blocks for one view (RFC 0011 phase 1c: filled once a pass, each
   batch writes its own fields over it; RFC 0014: once a view): its camera and its half (surface_controls.yzw), the
   call's light and shadows' settings, the view's spot light, lamps and point lights (view_lighting), and the shadow
   matrices it reads (sun_matrix, spot_matrix: its maps' as the receivers read them). */
static void btbh_gpu_scene_frame_uniforms(
    const BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUSceneLighting *view_lighting,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneFrameSetup *setup,
    const float view_projection[16],
    const float camera_right[3],
    const float camera_up[3],
    const float camera_position[3],
    const float previous_view_projection[16],
    const float previous_world_curvature[4],
    const float temporal_controls[4],
    float temporal_lod_bias,
    const float clip_plane[4],
    const float *sun_matrix,
    const float *spot_matrix,
    BTBHGPUSceneUniforms *uniforms,
    BTBHGPUSceneFragmentUniforms *fragment_uniforms
) {
    const uint32_t *shadow_enabled = setup->shadow_enabled;
    (void)memset(uniforms, 0, sizeof(*uniforms));
    (void)memcpy(
        uniforms->view_projection,
        view_projection,
        sizeof(uniforms->view_projection)
    );
    (void)memcpy(
        uniforms->camera_right,
        camera_right,
        sizeof(float) * 3u
    );
    (void)memcpy(
        uniforms->camera_up,
        camera_up,
        sizeof(float) * 3u
    );
    (void)memcpy(
        uniforms->camera_position,
        camera_position,
        sizeof(float) * 3u
    );
    uniforms->ambient_color_energy[0] = lighting->ambient_red;
    uniforms->ambient_color_energy[1] = lighting->ambient_green;
    uniforms->ambient_color_energy[2] = lighting->ambient_blue;
    uniforms->ambient_color_energy[3] = lighting->ambient_energy;
    uniforms->directional_direction_energy[0] = lighting->directional_x;
    uniforms->directional_direction_energy[1] = lighting->directional_y;
    uniforms->directional_direction_energy[2] = lighting->directional_z;
    uniforms->directional_direction_energy[3] = lighting->directional_energy;
    uniforms->directional_color[0] = lighting->directional_red;
    uniforms->directional_color[1] = lighting->directional_green;
    uniforms->directional_color[2] = lighting->directional_blue;
    uniforms->directional_color[3] = 1.0f;
    uniforms->secondary_directional_direction_energy[0] = lighting->secondary_directional_x;
    uniforms->secondary_directional_direction_energy[1] = lighting->secondary_directional_y;
    uniforms->secondary_directional_direction_energy[2] = lighting->secondary_directional_z;
    uniforms->secondary_directional_direction_energy[3] = lighting->secondary_directional_energy;
    uniforms->secondary_directional_color[0] = lighting->secondary_directional_red;
    uniforms->secondary_directional_color[1] = lighting->secondary_directional_green;
    uniforms->secondary_directional_color[2] = lighting->secondary_directional_blue;
    uniforms->secondary_directional_color[3] = 1.0f;
    /* RFC 0014: the view's half (all zero for the whole frame: the vertex shaders then clip nothing). */
    uniforms->surface_controls[1] = clip_plane[0];
    uniforms->surface_controls[2] = clip_plane[1];
    uniforms->surface_controls[3] = clip_plane[2];
    (void)memcpy(
        uniforms->previous_view_projection,
        previous_view_projection,
        sizeof(uniforms->previous_view_projection)
    );
    (void)memcpy(
        uniforms->world_curvature,
        post->world_curvature,
        sizeof(uniforms->world_curvature)
    );
    (void)memcpy(
        uniforms->previous_world_curvature,
        previous_world_curvature,
        sizeof(uniforms->previous_world_curvature)
    );
    (void)memcpy(
        uniforms->temporal_controls,
        temporal_controls,
        sizeof(uniforms->temporal_controls)
    );
    (void)memset(fragment_uniforms, 0, sizeof(*fragment_uniforms));
    (void)memcpy(
        fragment_uniforms->camera_position,
        camera_position,
        sizeof(float) * 3u
    );
    (void)memcpy(
        fragment_uniforms->ambient_color_energy,
        uniforms->ambient_color_energy,
        sizeof(fragment_uniforms->ambient_color_energy)
    );
    (void)memcpy(
        fragment_uniforms->directional_direction_energy,
        uniforms->directional_direction_energy,
        sizeof(fragment_uniforms->directional_direction_energy)
    );
    (void)memcpy(
        fragment_uniforms->directional_color,
        uniforms->directional_color,
        sizeof(fragment_uniforms->directional_color)
    );
    (void)memcpy(
        fragment_uniforms->secondary_directional_direction_energy,
        uniforms->secondary_directional_direction_energy,
        sizeof(fragment_uniforms->secondary_directional_direction_energy)
    );
    (void)memcpy(
        fragment_uniforms->secondary_directional_color,
        uniforms->secondary_directional_color,
        sizeof(fragment_uniforms->secondary_directional_color)
    );
    fragment_uniforms->spot_position_range[0] = view_lighting->spot_position_x;
    fragment_uniforms->spot_position_range[1] = view_lighting->spot_position_y;
    fragment_uniforms->spot_position_range[2] = view_lighting->spot_position_z;
    fragment_uniforms->spot_position_range[3] = view_lighting->spot_range;
    fragment_uniforms->spot_direction_energy[0] = view_lighting->spot_direction_x;
    fragment_uniforms->spot_direction_energy[1] = view_lighting->spot_direction_y;
    fragment_uniforms->spot_direction_energy[2] = view_lighting->spot_direction_z;
    fragment_uniforms->spot_direction_energy[3] = view_lighting->spot_energy;
    fragment_uniforms->spot_color_falloff[0] = view_lighting->spot_red;
    fragment_uniforms->spot_color_falloff[1] = view_lighting->spot_green;
    fragment_uniforms->spot_color_falloff[2] = view_lighting->spot_blue;
    fragment_uniforms->spot_color_falloff[3] = view_lighting->spot_falloff;
    fragment_uniforms->spot_cutoffs[0] = view_lighting->spot_inner_cutoff;
    fragment_uniforms->spot_cutoffs[1] = view_lighting->spot_outer_cutoff;
    fragment_uniforms->spot_cutoffs[2] = view_lighting->spot_occluder_shadow_strength;
    fragment_uniforms->spot_cutoffs[3] = view_lighting->spot_occluder_shadow_reach;
    {
        const uint32_t point_count = SDL_min(
            view_lighting->point_light_count,
            (uint32_t)BTBH_GPU_SCENE_POINT_LIGHTS
        );
        fragment_uniforms->point_light_count[0] = (float)point_count;
        for (uint32_t light = 0u; light < point_count; ++light) {
            (void)memcpy(
                fragment_uniforms->point_lights[light * 2u],
                &view_lighting->point_lights[light][0],
                4u * sizeof(float)
            );
            (void)memcpy(
                fragment_uniforms->point_lights[light * 2u + 1u],
                &view_lighting->point_lights[light][4],
                4u * sizeof(float)
            );
        }
    }
    for (size_t coefficient = 0u; coefficient < 9u; coefficient += 1u) {
        for (size_t channel = 0u; channel < 3u; channel += 1u) {
            fragment_uniforms->irradiance_sh[coefficient][channel] =
                lighting->irradiance_sh[coefficient * 3u + channel];
        }
    }
    fragment_uniforms->ground_bottom_energy[0] = lighting->ground_bottom_red;
    fragment_uniforms->ground_bottom_energy[1] = lighting->ground_bottom_green;
    fragment_uniforms->ground_bottom_energy[2] = lighting->ground_bottom_blue;
    fragment_uniforms->ground_bottom_energy[3] = lighting->ground_energy;
    fragment_uniforms->ground_horizon_curve[0] = lighting->ground_horizon_red;
    fragment_uniforms->ground_horizon_curve[1] = lighting->ground_horizon_green;
    fragment_uniforms->ground_horizon_curve[2] = lighting->ground_horizon_blue;
    fragment_uniforms->ground_horizon_curve[3] = lighting->ground_horizon_curve;
    fragment_uniforms->sky_top_energy[0] = lighting->sky_top_red;
    fragment_uniforms->sky_top_energy[1] = lighting->sky_top_green;
    fragment_uniforms->sky_top_energy[2] = lighting->sky_top_blue;
    fragment_uniforms->sky_top_energy[3] = lighting->sky_energy;
    fragment_uniforms->sky_horizon_curve[0] = lighting->sky_horizon_red;
    fragment_uniforms->sky_horizon_curve[1] = lighting->sky_horizon_green;
    fragment_uniforms->sky_horizon_curve[2] = lighting->sky_horizon_blue;
    fragment_uniforms->sky_horizon_curve[3] = lighting->sky_horizon_curve;
    fragment_uniforms->sun_color_energy[0] = lighting->sun_red;
    fragment_uniforms->sun_color_energy[1] = lighting->sun_green;
    fragment_uniforms->sun_color_energy[2] = lighting->sun_blue;
    fragment_uniforms->sun_color_energy[3] = lighting->sun_energy;
    fragment_uniforms->sun_direction_size[0] = lighting->sun_direction_x;
    fragment_uniforms->sun_direction_size[1] = lighting->sun_direction_y;
    fragment_uniforms->sun_direction_size[2] = lighting->sun_direction_z;
    fragment_uniforms->sun_direction_size[3] = lighting->sun_size_radians;
    fragment_uniforms->procedural_controls[0] = lighting->sun_curve;
    fragment_uniforms->procedural_controls[1] = (float)lighting->ibl_enabled;
    fragment_uniforms->procedural_controls[3] = temporal_lod_bias;
    fragment_uniforms->surface_wetness[0] =
        isfinite(lighting->surface_wetness)
            ? fminf(fmaxf(lighting->surface_wetness, 0.0f), 1.0f)
            : 0.0f;
    fragment_uniforms->surface_wetness[1] =
        isfinite(lighting->window_glow)
            ? fmaxf(lighting->window_glow, 0.0f)
            : 0.0f;
    fragment_uniforms->surface_wetness[2] =
        isfinite(lighting->rain)
            ? fminf(fmaxf(lighting->rain, 0.0f), 1.0f)
            : 0.0f;
    fragment_uniforms->cloud_controls[0] = lighting->cloud_offset[0];
    fragment_uniforms->cloud_controls[1] = lighting->cloud_offset[1];
    fragment_uniforms->cloud_controls[2] = lighting->cloud_frequency;
    fragment_uniforms->cloud_controls[3] = lighting->cloud_strength;
    fragment_uniforms->cloud_shape[0] = lighting->cloud_coverage;
    fragment_uniforms->cloud_shape[1] = lighting->cloud_softness;
    fragment_uniforms->cloud_shape[2] = lighting->cloud_height;
    {
        const uint32_t lamp_count =
            view_lighting->lamp_count < BTBH_GPU_SCENE_MAX_LAMPS
                ? view_lighting->lamp_count
                : BTBH_GPU_SCENE_MAX_LAMPS;
        fragment_uniforms->lamp_controls[0] = (float)lamp_count;
        fragment_uniforms->lamp_controls[1] = view_lighting->lamp_core_radius;
        if (lamp_count > 0u) {
            (void)memcpy(
                fragment_uniforms->lamp_position_reach,
                view_lighting->lamp_position_reach,
                sizeof(float) * 4u * lamp_count
            );
            (void)memcpy(
                fragment_uniforms->lamp_color_energy,
                view_lighting->lamp_color_energy,
                sizeof(float) * 4u * lamp_count
            );
        }
    }
    /* The dark scene's controls ride in the point lights' header. */
    fragment_uniforms->point_light_count[1] = lighting->unlit_darkness;
    fragment_uniforms->point_light_count[2] = lighting->unlit_glow_threshold;
    fragment_uniforms->point_light_count[3] = SDL_max(lighting->point_light_ceiling, 0.0f);
    const float *secondary_shadow_matrix =
        runtime->retained_shadow_ready[1] != 0u
            ? runtime->retained_shadow_view_projection[1]
            : lighting->secondary_directional_shadow_view_projection;
    (void)memcpy(
        fragment_uniforms->directional_shadow_view_projection,
        sun_matrix,
        sizeof(fragment_uniforms->directional_shadow_view_projection)
    );
    (void)memcpy(
        fragment_uniforms->secondary_directional_shadow_view_projection,
        secondary_shadow_matrix,
        sizeof(fragment_uniforms->secondary_directional_shadow_view_projection)
    );
    (void)memcpy(
        fragment_uniforms->spot_shadow_view_projection,
        spot_matrix,
        sizeof(fragment_uniforms->spot_shadow_view_projection)
    );
    fragment_uniforms->directional_shadow_controls[0] = (float)shadow_enabled[0];
    fragment_uniforms->directional_shadow_controls[1] = lighting->directional_shadow_softness;
    fragment_uniforms->directional_shadow_controls[2] =
        lighting->directional_shadow_filter == BTBH_GPU_SCENE_SHADOW_FILTER_SOFT ? 1.0f : 0.0f;
    /* RFC 0013 phase 2: the surfaces the sun shadows read the particle transmittance map (particle_shadow 2). */
    fragment_uniforms->directional_shadow_controls[3] =
        setup->particle_shadow_active &&
                (setup->particle_shadow & BTBH_GPU_SCENE_PARTICLE_SHADOW_READERS) ==
                    BTBH_GPU_SCENE_PARTICLE_SHADOW_GROUND
            ? 1.0f
            : 0.0f;
    fragment_uniforms->secondary_directional_shadow_controls[0] = (float)shadow_enabled[1];
    fragment_uniforms->secondary_directional_shadow_controls[1] = lighting->secondary_directional_shadow_softness;
    /* BTBHGPUSceneLighting.spot_occluder_flags (since 0.10.0), as a whole number. */
    fragment_uniforms->secondary_directional_shadow_controls[2] = (float)view_lighting->spot_occluder_flags;
    /* BTBHGPUSceneLighting.spot_occluder_ambient_share (since 0.25.0; validated 0 to 1, 0 as before): the ambient the
       occluder's share takes with BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY. */
    fragment_uniforms->secondary_directional_shadow_controls[3] = view_lighting->spot_occluder_ambient_share;
    fragment_uniforms->spot_shadow_controls[0] = (float)shadow_enabled[2];
    fragment_uniforms->spot_shadow_controls[1] = view_lighting->spot_shadow_softness;
    fragment_uniforms->spot_shadow_controls[2] = (float)runtime->retained_spot_shadow_is_omni;
    fragment_uniforms->spot_shadow_controls[3] = view_lighting->spot_shadow_near;
    if (runtime->retained_shadow_ready[2] != 0u &&
        runtime->retained_spot_shadow_is_omni != 0u) {
        (void)memcpy(
            fragment_uniforms->omni_shadow_position_range,
            runtime->retained_omni_shadow_position_range,
            sizeof(fragment_uniforms->omni_shadow_position_range)
        );
    } else {
        fragment_uniforms->omni_shadow_position_range[0] = lighting->spot_position_x;
        fragment_uniforms->omni_shadow_position_range[1] = lighting->spot_position_y;
        fragment_uniforms->omni_shadow_position_range[2] = lighting->spot_position_z;
        fragment_uniforms->omni_shadow_position_range[3] = lighting->spot_range;
    }
    /* 0.23.0: the sun's tent through the comparison taps (BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, or TENT under
       BTBH_GPU_SCENE_SHADOW_PCF=1: setup->shadow_filter); 0, the gathers, for TENT, and SOFT never reaches the tent. */
    fragment_uniforms->shadow_filter_controls[0] =
        setup->shadow_filter == (uint8_t)BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF ? 1.0f : 0.0f;
}

/* The first part of a scene frame, shared by the present and btbh_gpu_window_scene_prewarm so that the two make
   the same things: the window's scene runtime and BRDF lookup, the radiance cascades' and FSR 3's pipelines and
   resources, the shadow maps and their pipelines, SMAA's or FXAA's, and what the frame turns on (`setup`). It
   draws nothing and leaves a frame's state alone (FSR 3's jitter and history, the retained shadow maps).
   output_width: 0 for the window's frame, else a render target's width (never temporal). views_clipped (RFC 0014): a
   frame of two scene views, or one clipped, which runs neither the radiance cascades nor FSR 3. False, with the report
   set, when it failed (a failed shadow setup releases the window's scene). */
/* RFC 0017: swaps the runtime's tail pipelines with its stash. */
static void btbh_gpu_scene_swap_tail_pipelines(BTBHGPUSceneRuntime *runtime) {
    BTBHGPUSceneTailPipelines held;
    held.post = runtime->post_pipeline;
    held.lut = runtime->post_lut_pipeline;
    held.cas = runtime->post_cas_pipeline;
    held.tilt_shift = runtime->post_tilt_shift_pipeline;
    held.lanczos = runtime->upscale_lanczos_pipeline;
    held.easu = runtime->upscale_fsr_easu_pipeline;
    held.rcas = runtime->upscale_fsr_rcas_pipeline;
    held.smaa_blend = runtime->smaa_blend_pipeline;
    held.fxaa = runtime->fxaa_pipeline;
    runtime->post_pipeline = runtime->tail_stash.post;
    runtime->post_lut_pipeline = runtime->tail_stash.lut;
    runtime->post_cas_pipeline = runtime->tail_stash.cas;
    runtime->post_tilt_shift_pipeline = runtime->tail_stash.tilt_shift;
    runtime->upscale_lanczos_pipeline = runtime->tail_stash.lanczos;
    runtime->upscale_fsr_easu_pipeline = runtime->tail_stash.easu;
    runtime->upscale_fsr_rcas_pipeline = runtime->tail_stash.rcas;
    runtime->smaa_blend_pipeline = runtime->tail_stash.smaa_blend;
    runtime->fxaa_pipeline = runtime->tail_stash.fxaa;
    runtime->tail_stash = held;
}

static void btbh_gpu_scene_release_tail_set(SDL_GPUDevice *device, BTBHGPUSceneTailPipelines *set) {
    SDL_GPUGraphicsPipeline **pipelines[9] = {
        &set->post, &set->lut, &set->cas, &set->tilt_shift, &set->lanczos, &set->easu, &set->rcas,
        &set->smaa_blend, &set->fxaa
    };
    for (uint32_t index = 0u; index < 9u; ++index) {
        if (*pipelines[index] != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(device, *pipelines[index]);
            *pipelines[index] = NULL;
        }
    }
}

/* RFC 0017: the post tail in the frame's class and format. An SDR window's first frame sets them and changes nothing.
   A switch between SDR and HDR swaps the pipelines with the stash and drops the frame-format targets (final, post,
   upscaled, sharpened colour, the motion-error copy), which the frame makes again. */
static void btbh_gpu_scene_select_tail_class(
    BTBHGPUWindow *window,
    bool hdr,
    SDL_GPUTextureFormat frame_format
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (runtime->tail_format == frame_format && runtime->tail_hdr == hdr) {
        return;
    }
    if (runtime->tail_format != SDL_GPU_TEXTUREFORMAT_INVALID) {
        SDL_GPUDevice *device = window->device->gpu;
        if (runtime->tail_hdr != hdr) {
            btbh_gpu_scene_swap_tail_pipelines(runtime);
        } else {
            /* The same class in another format (an SDR swapchain that changed format): its pipelines anew. The class's
               set goes to the stash and is released there; the other class's comes back to the stash. */
            btbh_gpu_scene_swap_tail_pipelines(runtime);
            btbh_gpu_scene_release_tail_set(device, &runtime->tail_stash);
            btbh_gpu_scene_swap_tail_pipelines(runtime);
        }
        SDL_GPUTexture **targets[5] = {
            &runtime->final_color_texture,
            &runtime->post_color_texture,
            &runtime->upscaled_color_texture,
            &runtime->sharpened_color_texture,
            &runtime->temporal_previous_color
        };
        for (uint32_t index = 0u; index < 5u; ++index) {
            if (*targets[index] != NULL) {
                SDL_ReleaseGPUTexture(device, *targets[index]);
                *targets[index] = NULL;
            }
        }
        runtime->composite_color_texture = NULL;
        runtime->smaa_width = 0u;
        runtime->smaa_height = 0u;
        runtime->upscale_width = 0u;
        runtime->upscale_height = 0u;
        runtime->temporal_previous_color_width = 0u;
        runtime->temporal_previous_color_height = 0u;
        /* FSR 3's history (and the motion palette's) holds the other class's values: it starts again. */
        runtime->temporal_previous_valid = false;
    }
    runtime->tail_hdr = hdr;
    runtime->tail_format = frame_format;
}

/* RFC 0019: whether the device makes the grid's 3D storage textures (RGBA16F and RGBA8, sampled and written by compute),
   asked once a runtime; BTBH_DEBUG_VOLUMES_NO_STORAGE=1 says no (the ANALYTIC fallback, for tests). */
static bool btbh_gpu_scene_volume_storage(SDL_GPUDevice *device, BTBHGPUSceneRuntime *runtime) {
    if (runtime->volumes.storage == 0) {
        const SDL_GPUTextureUsageFlags usage =
            SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE;
        const char *debug = SDL_getenv("BTBH_DEBUG_VOLUMES_NO_STORAGE");
        const bool supported =
            !(debug != NULL && debug[0] == '1') &&
            SDL_GPUTextureSupportsFormat(device, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTURETYPE_3D,
                usage) &&
            SDL_GPUTextureSupportsFormat(device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTURETYPE_3D, usage);
        runtime->volumes.storage = supported ? 1 : 2;
    }
    return runtime->volumes.storage == 1;
}

/* RFC 0019 (since 0.19.1): whether an empty frame skips the volumes' passes, asked once a runtime;
   BTBH_DEBUG_VOLUMES_NO_EMPTY_SKIP=1 says no (0.19.0's path: an empty frame runs its grid or analytic pass and drops
   the history after it, for tests). */
static bool btbh_gpu_scene_volume_empty_skip(BTBHGPUSceneRuntime *runtime) {
    if (runtime->volumes.empty_skip == 0) {
        const char *debug = SDL_getenv("BTBH_DEBUG_VOLUMES_NO_EMPTY_SKIP");
        runtime->volumes.empty_skip = debug != NULL && debug[0] == '1' ? 2 : 1;
    }
    return runtime->volumes.empty_skip == 1;
}

/* 0.23.0: BTBH_GPU_SCENE_SHADOW_PCF, a debug switch read with SDL_getenv once a present, render into a target or
   prewarm (to try BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF on a device without changing the host). Its value is taken
   without trailing spaces, tabs, CRs and LFs (an environment file written with CRLF): "1" draws the sun's tent through
   the comparison taps where the lighting asks for TENT, "0" through the gathers where it asks for TENT_PCF; SOFT stays
   SOFT, and any other value is ignored. While it is set (not empty), a line on stdout, as the cost log's lines, says its
   value, whether it is recognised, the lighting's filter and what the frame draws, the sun's shadow off included; again
   when one of those changes, at most 8 times a process. A filter out of range was refused before this
   (btbh_gpu_scene_lighting_valid). */
static uint8_t btbh_gpu_scene_shadow_filter(uint8_t requested, bool sun_shadow) {
    static const char *const names[BTBH_GPU_SCENE_SHADOW_FILTER_COUNT] = {"TENT", "SOFT", "TENT_PCF"};
    /* The last state said, plus 1 (0: none yet), and the lines said. */
    static SDL_AtomicInt said_state;
    static SDL_AtomicInt said_count;
    const char *value = SDL_getenv("BTBH_GPU_SCENE_SHADOW_PCF");
    if (value == NULL || value[0] == '\0') {
        return requested;
    }
    size_t length = strlen(value);
    while (length > 0u && (value[length - 1u] == ' ' || value[length - 1u] == '\t' || value[length - 1u] == '\r' ||
                           value[length - 1u] == '\n')) {
        length -= 1u;
    }
    /* 1 forces TENT_PCF over TENT, 2 TENT over TENT_PCF, 0 not recognised. */
    const int recognised = length == 1u && value[0] == '1' ? 1 : (length == 1u && value[0] == '0' ? 2 : 0);
    uint8_t filter = requested;
    if (recognised == 1 && requested == (uint8_t)BTBH_GPU_SCENE_SHADOW_FILTER_TENT) {
        filter = (uint8_t)BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF;
    } else if (recognised == 2 && requested == (uint8_t)BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF) {
        filter = (uint8_t)BTBH_GPU_SCENE_SHADOW_FILTER_TENT;
    }
    const int state = 1 + recognised + 3 * ((int)requested + 3 * ((int)filter + 3 * (sun_shadow ? 1 : 0)));
    if (SDL_SetAtomicInt(&said_state, state) != state && SDL_GetAtomicInt(&said_count) < 8 &&
        SDL_AddAtomicInt(&said_count, 1) < 8) {
        const char *draws = !sun_shadow
            ? "the sun's shadow is off, so neither tent draws"
            : (filter == (uint8_t)BTBH_GPU_SCENE_SHADOW_FILTER_SOFT
                ? "the soft filter draws, which the switch leaves"
                : (filter == (uint8_t)BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF
                    ? "the sun's tent draws through the comparison taps (TENT_PCF)"
                    : "the sun's tent draws through the gathers (TENT)"));
        (void)fprintf(
            stdout,
            "BTBH_GPU_SCENE_SHADOW_PCF=%.*s: %s; the lighting asks for %s, %s%s (said when this changes, at most 8 "
            "times a process)\n",
            (int)(length < 32u ? length : 32u),
            value,
            recognised == 1 ? "recognised (TENT -> TENT_PCF)"
                : (recognised == 2 ? "recognised (TENT_PCF -> TENT)" : "not 0 or 1, ignored"),
            requested < (uint8_t)BTBH_GPU_SCENE_SHADOW_FILTER_COUNT ? names[requested] : "?",
            draws,
            sun_shadow && filter != requested ? " instead" : ""
        );
        (void)fflush(stdout);
    }
    return filter;
}

/* RFC 0022 (since 0.24.0): the debug switch BTBH_GPU_SCENE_LEAN, read with SDL_getenv (a present, render into a target
   or prewarm reads it as it validates its post and again as it prepares its frame), its value taken without trailing
   spaces, tabs, CRs and LFs (an environment file written with CRLF): 1 for "1" (draw as with
   BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS), 2 for "0" (as without it), 0 unset, empty or another value (ignored).
   `length` takes the value's length without them (0 when unset). */
static int btbh_gpu_scene_lean_switch(const char **value, size_t *length) {
    *value = SDL_getenv("BTBH_GPU_SCENE_LEAN");
    *length = 0u;
    if (*value == NULL || (*value)[0] == '\0') {
        return 0;
    }
    size_t trimmed = strlen(*value);
    while (trimmed > 0u && ((*value)[trimmed - 1u] == ' ' || (*value)[trimmed - 1u] == '\t' ||
                            (*value)[trimmed - 1u] == '\r' || (*value)[trimmed - 1u] == '\n')) {
        trimmed -= 1u;
    }
    *length = trimmed;
    return trimmed == 1u && (*value)[0] == '1' ? 1 : (trimmed == 1u && (*value)[0] == '0' ? 2 : 0);
}

/* RFC 0022: whether a post's BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS is refused: with the radiance cascades on
   (radiance_cascades.tier not BTBH_GPU_SCENE_RC_OFF; the lean files have no cascades variant), unless
   BTBH_GPU_SCENE_LEAN=0 draws the frame as without the flag. False, with the report set (BTBH_GPU_INVALID_ARGUMENT),
   when it is. */
bool btbh_gpu_scene_lean_post_valid(const BTBHGPUScenePost *post, BTBHGPUSceneReport *report) {
    if ((post->flags & BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS) == 0u ||
        post->radiance_cascades.tier == BTBH_GPU_SCENE_RC_OFF) {
        return true;
    }
    const char *value = NULL;
    size_t length = 0u;
    if (btbh_gpu_scene_lean_switch(&value, &length) == 2) {
        return true;
    }
    btbh_gpu_scene_error(
        report,
        BTBH_GPU_INVALID_ARGUMENT,
        "BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS with the radiance cascades on (radiance_cascades.tier isn't "
        "BTBH_GPU_SCENE_RC_OFF): the lean scene shaders have no cascades variant (RFC 0022)"
    );
    return false;
}

/* RFC 0022: whether a frame draws the lean tier: the post's flag, after BTBH_GPU_SCENE_LEAN
   (btbh_gpu_scene_lean_switch; "1" leaves a frame with the radiance cascades on, `cascades`, to the full shaders).
   Never with the cascades, whatever the switch says when read here: btbh_gpu_scene_lean_post_valid refuses the flag
   with them (but with "0") in its own read, and a lean frame must not run on another value read here. While the switch
   is set (not empty), a line on stdout, as the cost log's lines and BTBH_GPU_SCENE_SHADOW_PCF's, says its value,
   whether it is recognised, whether the post has the flag and what the frame draws; again when one of those changes,
   at most 8 times a process. */
static bool btbh_gpu_scene_lean_tier(bool flag, bool cascades) {
    /* The last state said, plus 1 (0: none yet), and the lines said. */
    static SDL_AtomicInt said_state;
    static SDL_AtomicInt said_count;
    const char *value = NULL;
    size_t length = 0u;
    const int recognised = btbh_gpu_scene_lean_switch(&value, &length);
    if (value == NULL || value[0] == '\0') {
        return flag && !cascades;
    }
    const bool lean = recognised == 2 ? false : ((recognised == 1 || flag) && !cascades);
    const int state = 1 + recognised + 3 * ((flag ? 1 : 0) + 2 * ((cascades ? 1 : 0) + 2 * (lean ? 1 : 0)));
    if (SDL_SetAtomicInt(&said_state, state) != state && SDL_GetAtomicInt(&said_count) < 8 &&
        SDL_AddAtomicInt(&said_count, 1) < 8) {
        (void)fprintf(
            stdout,
            "BTBH_GPU_SCENE_LEAN=%.*s: %s; the post %s BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS, the frame draws the %s "
            "scene shaders%s (said when this changes, at most 8 times a process)\n",
            (int)(length < 32u ? length : 32u),
            value,
            recognised == 1 ? "recognised (the lean tier)"
                : (recognised == 2 ? "recognised (the full shaders)" : "not 0 or 1, ignored"),
            flag ? "has" : "hasn't",
            lean ? "lean" : "full",
            recognised == 1 && cascades
                ? ": the radiance cascades are on, which the lean tier doesn't draw"
                : (lean != flag ? " instead" : "")
        );
        (void)fflush(stdout);
    }
    return lean;
}

/* RFC 0022: the lean file a lean frame's lit batches draw with (BTBHGPUSceneLeanSet): production_model_lean.frag with
   the sun's shadow on; production_model_lean_spot.frag with the sun's off and the spot's 2D map on (not the omni cube)
   with a share its occluder can take (`spot_share`: spot_occluder_shadow_strength and _reach above 0 in a lighting the
   frame's views draw with; the lean tier draws no spot light, so without the share the spot map would darken nothing)
   when the opaque pass draws into one colour target (`one_target`: no HBAO, SSAO, SSR or FSR 3); otherwise
   production_model_lean_unshadowed.frag. A frame with the sun's off and the spot's share on into more colour targets
   draws its lit batches without the spot's shadow (_lean_spot writes one target; a six-target twin would be a fourth
   file): decided by Be The Bullet Hell v2 (RFC 0022, decision 19: degrade, don't refuse), and said on stdout once a
   process, naming the frame (`frame`) and what binds the targets (`targets`, `target_count` of them). */
uint8_t btbh_gpu_scene_lean_set(
    const uint32_t shadow_enabled[3],
    bool spot_is_omni,
    bool spot_share,
    bool one_target,
    const char *frame,
    uint32_t target_count,
    const char *targets
) {
    if (shadow_enabled[0] != 0u) {
        return (uint8_t)BTBH_GPU_SCENE_LEAN_SUN;
    }
    if (shadow_enabled[2] == 0u || spot_is_omni || !spot_share) {
        return (uint8_t)BTBH_GPU_SCENE_LEAN_UNSHADOWED;
    }
    if (one_target) {
        return (uint8_t)BTBH_GPU_SCENE_LEAN_SPOT;
    }
    static SDL_AtomicInt said;
    if (SDL_CompareAndSwapAtomicInt(&said, 0, 1)) {
        (void)fprintf(
            stdout,
            "BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: %s with the sun's shadow off and the spot's on draws "
            "into %u colour targets (%s), and production_model_lean_spot.frag into one: its lit batches draw "
            "with production_model_lean_unshadowed.frag, without the spot's own-map shadow (said once a process)\n",
            frame,
            (unsigned)target_count,
            targets
        );
        (void)fflush(stdout);
    }
    return (uint8_t)BTBH_GPU_SCENE_LEAN_UNSHADOWED;
}

/* RFC 0022: whether the spot occluder's share can act in the frame (spot_occluder_shadow_strength and
   spot_occluder_shadow_reach above 0) in a lighting its views draw with: each view's own, or the call's for a view
   without one; the call's when there are no views (a prewarm without them). A view whose own share is 0 draws none in
   _lean_spot either: the shader takes each view's from its own uniforms. */
static bool btbh_gpu_scene_lean_spot_share(
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUSceneView *views,
    uint32_t view_count
) {
    if (views == NULL || view_count == 0u) {
        return lighting->spot_occluder_shadow_strength > 0.0f && lighting->spot_occluder_shadow_reach > 0.0f;
    }
    for (uint32_t index = 0u; index < view_count; ++index) {
        const BTBHGPUSceneLighting *view_lighting = views[index].lighting != NULL ? views[index].lighting : lighting;
        if (view_lighting->spot_occluder_shadow_strength > 0.0f && view_lighting->spot_occluder_shadow_reach > 0.0f) {
            return true;
        }
    }
    return false;
}

static bool btbh_gpu_scene_prepare_frame(
    BTBHGPUWindow *window,
    const BTBHGPUFrameContext *frame_context,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    uint32_t output_width,
    bool views_clipped,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *scene_visibility,
    uint32_t batch_count,
    /* (RFC 0022: a prewarm's frame, for the lean tier's line.) */
    bool prewarm,
    /* (RFC 0022: the spot occluder's share can act in a lighting the frame's views draw with:
       btbh_gpu_scene_lean_spot_share.) */
    bool spot_share,
    BTBHGPUSceneFrameSetup *setup,
    BTBHGPUSceneReport *report
) {
    if (!btbh_gpu_scene_ensure_runtime(
            window,
            report
        )) {
        return false;
    }
    if (!btbh_gpu_scene_ensure_brdf_lookup(
            window,
            fragment_shader_path,
            report
        )) {
        return false;
    }
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    /* RFC 0017: the tail in this frame's class and format (an SDR frame: as before). */
    btbh_gpu_scene_select_tail_class(window, frame_context->hdr_active, frame_context->frame_format);
    char radiance_cascades_message[256];
    radiance_cascades_message[0] = '\0';
    /* RFC 0014: a clipped frame of views runs no cascades. Their state and resources stay as they were; their history
       starts afresh on the next frame that runs them (dropped by the present once such a frame is drawn: not here, which
       a prewarm and a refused present pass through too). */
    const bool radiance_cascades_held =
        views_clipped && post->radiance_cascades.tier != BTBH_GPU_SCENE_RC_OFF;
    const bool radiance_cascades_ready =
        !radiance_cascades_held &&
        btbh_gpu_radiance_cascades_runtime_prepare(
            window->device->gpu,
            &runtime->radiance_cascades,
            &post->radiance_cascades,
            post_vertex_shader_path,
            post_fragment_shader_path,
            shader_format,
            runtime->scene_color_format,
            render_width,
            render_height,
            radiance_cascades_message,
            sizeof(radiance_cascades_message)
        );
    if (!radiance_cascades_ready &&
        !radiance_cascades_held &&
        !runtime->radiance_cascades.logged_failure) {
        SDL_LogWarn(
            SDL_LOG_CATEGORY_RENDER,
            "Radiance Cascades disabled: %s",
            radiance_cascades_message[0] != '\0'
                ? radiance_cascades_message
                : "unknown setup failure"
        );
        runtime->radiance_cascades.logged_failure = true;
    }
    const bool radiance_cascades_active =
        radiance_cascades_ready &&
        btbh_gpu_radiance_cascades_effective_tier(
            &runtime->radiance_cascades.state
        ) != BTBH_GPU_SCENE_RC_OFF;
    const bool radiance_cascades_fallback_debug =
        !radiance_cascades_ready &&
        !radiance_cascades_held &&
        post->radiance_cascades.debug_view ==
            BTBH_GPU_SCENE_RC_DEBUG_FALLBACK_REASON &&
        runtime->radiance_cascades.compose_pipeline != NULL &&
        runtime->radiance_cascades.sampler != NULL &&
        runtime->radiance_cascades.composed_texture != NULL;
    const bool radiance_cascades_debug_output =
        (radiance_cascades_active ||
         radiance_cascades_fallback_debug) &&
        post->radiance_cascades.debug_view !=
            BTBH_GPU_SCENE_RC_DEBUG_NONE;
    /* Temporal upscaling (FSR 3.1): the projection takes a sub-pixel jitter, the opaque pass writes
       motion vectors and the transparent pass a reactive mask, and the upscaler replaces FXAA and
       FSR 1 after the post chain. A device without its storage formats or shaders keeps FSR 1. Its output is the
       window's drawable size (the frame context's). */
    int temporal_window_width = 0;
    int temporal_window_height = 0;
    const bool temporal_requested =
        post->upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3 &&
        !radiance_cascades_debug_output &&
        output_width == 0u &&
        !views_clipped &&
        frame_context->drawable_width != 0u;
    if (temporal_requested) {
        temporal_window_width = (int)frame_context->drawable_width;
        temporal_window_height = (int)frame_context->drawable_height;
    }
    bool temporal_active = false;
    if (temporal_requested) {
        char temporal_message[256];
        temporal_active = btbh_gpu_fsr3_prepare(
            window->device->gpu,
            &runtime->fsr3,
            post_fragment_shader_path,
            shader_format,
            render_width,
            render_height,
            (uint32_t)temporal_window_width,
            (uint32_t)temporal_window_height,
            temporal_message,
            sizeof(temporal_message)
        );
        if (!temporal_active && !runtime->fsr3.logged_failure) {
            SDL_LogWarn(
                SDL_LOG_CATEGORY_RENDER,
                "FSR 3 upscaling unavailable, using FSR 1: %s",
                temporal_message
            );
            runtime->fsr3.logged_failure = true;
        }
    }
    const uint8_t upscale_mode =
        post->upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3 && !temporal_active
            ? (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR1
            : post->upscale_mode;
    const uint8_t anti_aliasing = temporal_active ? 0u : post->anti_aliasing;
    const bool ambient_occlusion_active =
        post->ssao_enabled == 1u &&
        !radiance_cascades_debug_output;
    /* ssao_enabled 2: the horizon-based occlusion (its own passes, laid over the opaque scene). */
    const bool hbao_active =
        post->ssao_enabled == 2u &&
        !radiance_cascades_debug_output;
    /* Reflections ride the SSAO resolve, which then runs without the occlusion passes too. */
    const bool ssr_active =
        post->ssr_intensity > 0.0f &&
        post->ssr_max_roughness > 0.0f &&
        post->ssr_max_distance > 0.0f &&
        !radiance_cascades_debug_output;
    /* RFC 0021: BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION traces them at half size in passes of their own, and the resolve
       runs only for the occlusion (with SSR off the flag changes nothing). */
    const bool ssr_half_active =
        ssr_active &&
        (post->flags & BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION) != 0u;
    const bool ssao_resolve_active =
        ambient_occlusion_active || (ssr_active && !ssr_half_active);
    /* RC debug views show raw buffers, so they skip the HDR composite. */
    const bool bloom_active =
        post->bloom_enabled != 0u &&
        !radiance_cascades_debug_output;
    const bool hdr_composite_active =
        (post->fog_enabled != 0u ||
         post->bloom_enabled != 0u ||
         post->vignette_enabled != 0u) &&
        !radiance_cascades_debug_output;
    const bool soft_particles_active =
        batch_count > 0u &&
        batches != NULL &&
        btbh_gpu_scene_batches_have_soft_particles(batches, batch_count);
    const bool lit_particles_active =
        batch_count > 0u &&
        batches != NULL &&
        btbh_gpu_scene_batches_have_lit_particles(batches, batch_count);
    const bool refraction_active =
        batch_count > 0u &&
        batches != NULL &&
        btbh_gpu_scene_batches_have_refraction(
            batches,
            batch_count,
            scene_visibility
        );
    const bool auxiliary_geometry_outputs =
        ssao_resolve_active || ssr_half_active || hbao_active || radiance_cascades_active ||
        temporal_active;
    uint32_t shadow_enabled[3] = {
        lighting->directional_shadow_enabled,
        lighting->secondary_directional_shadow_enabled,
        lighting->spot_shadow_enabled
    };
    const bool requested_shadows_active =
        shadow_enabled[0] != 0u ||
        shadow_enabled[1] != 0u ||
        shadow_enabled[2] != 0u;
    if (requested_shadows_active &&
        !btbh_gpu_scene_ensure_shadow_resources(
            window,
            fast_shadow_vertex_shader_path,
            fast_shadow_fragment_shader_path,
            shadow_vertex_shader_path,
            animated_shadow_vertex_shader_path,
            shadow_fragment_shader_path,
            shader_format,
            report
        )) {
        return false;
    }
    const bool omni_shadow_requested =
        shadow_enabled[2] != 0u &&
        lighting->spot_shadow_is_omni != 0u;
    const bool omni_shadows_active =
        omni_shadow_requested &&
        btbh_gpu_scene_ensure_omni_shadow_texture(window);
    if (omni_shadow_requested && !omni_shadows_active) {
        shadow_enabled[2] = 0u;
    }
    const bool shadows_active =
        shadow_enabled[0] != 0u ||
        shadow_enabled[1] != 0u ||
        shadow_enabled[2] != 0u;

    if (anti_aliasing >= 1u &&
        anti_aliasing <= BTBH_GPU_SCENE_SMAA_QUALITY_COUNT &&
        !btbh_gpu_scene_ensure_smaa_resources(
            window,
            post_vertex_shader_path,
            post_fragment_shader_path,
            shader_format,
            frame_context->frame_format,
            anti_aliasing,
            report
        )) {
        return false;
    }
    if (anti_aliasing == BTBH_GPU_SCENE_ANTI_ALIASING_FXAA &&
        !btbh_gpu_scene_ensure_fxaa_pipeline(
            window,
            post_vertex_shader_path,
            post_fragment_shader_path,
            shader_format,
            frame_context->frame_format,
            report
        )) {
        return false;
    }

    SDL_zerop(setup);
    setup->radiance_cascades_active = radiance_cascades_active;
    setup->radiance_cascades_fallback_debug = radiance_cascades_fallback_debug;
    setup->temporal_active = temporal_active;
    setup->temporal_window_width = temporal_window_width;
    setup->upscale_mode = upscale_mode;
    setup->anti_aliasing = anti_aliasing;
    setup->ambient_occlusion_active = ambient_occlusion_active;
    setup->hbao_active = hbao_active;
    setup->ssr_active = ssr_active;
    setup->ssr_half_active = ssr_half_active;
    setup->ssao_resolve_active = ssao_resolve_active;
    setup->bloom_active = bloom_active;
    setup->hdr_composite_active = hdr_composite_active;
    setup->soft_particles_active = soft_particles_active;
    setup->lit_particles_active = lit_particles_active;
    setup->refraction_active = refraction_active;
    setup->auxiliary_geometry_outputs = auxiliary_geometry_outputs;
    (void)memcpy(setup->shadow_enabled, shadow_enabled, sizeof(setup->shadow_enabled));
    setup->omni_shadows_active = omni_shadows_active;
    setup->shadows_active = shadows_active;
    /* RFC 0013 phase 2: the map needs the sun's map (its matrix and size) and a batch to draw. */
    setup->particle_shadow = lighting->particle_shadow;
    setup->particle_shadow_active =
        (lighting->particle_shadow & BTBH_GPU_SCENE_PARTICLE_SHADOW_READERS) != 0u &&
        shadow_enabled[0] != 0u &&
        batch_count > 0u &&
        batches != NULL &&
        btbh_gpu_scene_batches_have_particle_shadow(batches, batch_count);
    /* Since 0.12.0 with the HBAO in either mode and with the SSAO (0.9.0 to 0.11.0: the HBAO, ssao_contact 0). With no
       ambient occlusion nothing darkens the scene, which the cascades then only add their bounce light to: the flag's
       transparent part alone (cascades_fast_unlit). */
    setup->scene_ambient_targets =
        (hbao_active || ambient_occlusion_active) &&
        radiance_cascades_active &&
        post->radiance_cascades.additive != 0u &&
        (post->flags & BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO) != 0u;
    /* (ssao_contact's mode keeps the emission target's rgb, which the cascades' resolve reads the albedo from here.) */
    setup->scene_contact_targets =
        setup->scene_ambient_targets &&
        hbao_active &&
        post->ssao_contact != 0u;
    setup->cascades_fast_unlit =
        radiance_cascades_active &&
        post->radiance_cascades.additive != 0u &&
        (post->flags & BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO) != 0u;
    setup->ssr_surface_reflectivity =
        ssr_active &&
        !radiance_cascades_active &&
        (post->flags & BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY) != 0u;
    setup->radiance_cascades_held_for_views = radiance_cascades_held;
    setup->views_clipped = views_clipped;
    setup->distortion_active =
        (post->flags & BTBH_GPU_SCENE_POST_DISTORTION) != 0u &&
        output_width == 0u &&
        !radiance_cascades_debug_output;
    setup->cover = window->cover_set ? &window->cover : NULL;
    /* RFC 0019: the window's volumes, at a quality the device can draw. */
    setup->volumes_active =
        window->volumes_set &&
        window->volumes.quality != (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_OFF &&
        output_width == 0u &&
        !radiance_cascades_debug_output;
    setup->volume_quality = setup->volumes_active ? window->volumes.quality : (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_OFF;
    setup->volume_fallback = (uint8_t)BTBH_GPU_SCENE_VOLUME_FALLBACK_NONE;
    if (setup->volume_quality >= (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_LOW &&
        !btbh_gpu_scene_volume_storage(window->device->gpu, runtime)) {
        setup->volume_quality = (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
        setup->volume_fallback = (uint8_t)BTBH_GPU_SCENE_VOLUME_FALLBACK_DEVICE;
    }
    setup->volume_view_count = 1u;
    setup->volume_in_mode = !setup->volumes_active
        ? (uint8_t)BTBH_VOLUME_IN_NONE
        : (setup->volume_quality >= (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_LOW
            ? (uint8_t)BTBH_VOLUME_IN_GRID
            : (uint8_t)BTBH_VOLUME_IN_ANALYTIC);
    const char *cover_debug = SDL_getenv("BTBH_DEBUG_COVER");
    btbh_cover_pack(setup->cover, cover_debug != NULL && cover_debug[0] == '1', &setup->cover_uniforms);
    /* RFC 0016: BTBH_GPU_SCENE_PREPASS=0 ignores BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS (for measuring). */
    const char *prepass = SDL_getenv("BTBH_GPU_SCENE_PREPASS");
    setup->prepass = !(prepass != NULL && strcmp(prepass, "0") == 0);
    const char *prepass_debug = SDL_getenv("BTBH_DEBUG_PREPASS");
    setup->prepass_debug = (uint8_t)(prepass_debug == NULL ? BTBH_GPU_SCENE_PREPASS_DEBUG_OFF
        : (strcmp(prepass_debug, "1") == 0 ? BTBH_GPU_SCENE_PREPASS_DEBUG_HOLES
            : (strcmp(prepass_debug, "2") == 0 ? BTBH_GPU_SCENE_PREPASS_DEBUG_EROSION
                : BTBH_GPU_SCENE_PREPASS_DEBUG_OFF)));
    /* 0.23.0: the sun's filter, after BTBH_GPU_SCENE_SHADOW_PCF. */
    setup->shadow_filter = btbh_gpu_scene_shadow_filter(lighting->directional_shadow_filter, shadow_enabled[0] != 0u);
    /* RFC 0022: the lean tier, after BTBH_GPU_SCENE_LEAN, and its file by the frame's shadows, the spot occluder's
       share (`spot_share`: in any lighting the frame's views draw with) and the opaque pass's colour targets
       (btbh_gpu_scene_create_model_pipeline's: one without the auxiliary outputs and FSR 3). A lean frame draws no
       REFRACT batch, so it makes no refraction copy. */
    setup->lean_set = (uint8_t)BTBH_GPU_SCENE_LEAN_OFF;
    if (btbh_gpu_scene_lean_tier(
            (post->flags & BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS) != 0u,
            post->radiance_cascades.tier != BTBH_GPU_SCENE_RC_OFF
        )) {
        char targets[64];
        (void)snprintf(
            targets,
            sizeof(targets),
            "%s%s%s%s",
            temporal_active ? "FSR 3, " : "",
            hbao_active ? "HBAO, " : "",
            ambient_occlusion_active ? "SSAO, " : "",
            ssr_active ? "SSR, " : ""
        );
        const size_t targets_length = strlen(targets);
        if (targets_length >= 2u) {
            targets[targets_length - 2u] = '\0';
        }
        const char *frame = output_width != 0u
            ? (prewarm ? "a prewarm of renders into a target" : "a render into a target")
            : (views_clipped
                ? (prewarm ? "a prewarm of views" : "a present of views")
                : (prewarm ? "a prewarm" : "a present"));
        setup->lean_set = btbh_gpu_scene_lean_set(
            shadow_enabled,
            lighting->spot_shadow_is_omni != 0u,
            spot_share,
            !auxiliary_geometry_outputs && !temporal_active,
            frame,
            temporal_active ? 6u : 5u,
            targets
        );
        setup->refraction_active = false;
    }
    return true;
}

/* RFC 0016: the depth prepass's pipeline for a prepassed batch (btbh_gpu_scene_prepass_kind's vertex shader and its cull
   mode), made where missing: the static vertex shader the opaque pass draws the batch with, picked as
   btbh_gpu_scene_ensure_model_pipeline picks it (beside the host's vertex shader; a lifted one checked by name), with
   the same resources and vertex input, so that both passes run the same vertex code on the same data; the host's
   production_shadow_fast.frag (no resources, writes nothing); no colour target; the scene's depth and stencil format;
   depth LESS with writes, no stencil test, the batch's cull mode. False with the report set when a shader can't be
   loaded or the pipeline made. */
static bool btbh_gpu_scene_ensure_prepass_pipeline(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    BTBHGPUShaderFormat project_format,
    const BTBHGPUSceneGeometryBatch *batch,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    const uint32_t kind = btbh_gpu_scene_prepass_kind(batch);
    const uint32_t cull = (uint32_t)batch->cull_mode;
    if (runtime->prepass_pipelines != NULL && runtime->prepass_pipelines->pipelines[kind][cull] != NULL) {
        return true;
    }
    if (runtime->prepass_pipelines == NULL) {
        runtime->prepass_pipelines =
            (BTBHGPUScenePrepassPipelines *)calloc(1u, sizeof(BTBHGPUScenePrepassPipelines));
        if (runtime->prepass_pipelines == NULL) {
            btbh_gpu_scene_error(report, BTBH_GPU_PLATFORM_FAILURE, "Could not allocate the depth prepass's pipelines");
            return false;
        }
    }
    const bool lifted = btbh_gpu_height_lift_active(batch);
    const bool table = btbh_gpu_world_detail_table_active(batch);
    const char *selected_vertex_shader_path = vertex_shader_path;
    char static_vertex_shader_path[BTBH_GPU_SCENE_PATH_CAPACITY];
    if (lifted || table) {
        /* (As btbh_gpu_scene_ensure_model_pipeline picks an unanimated batch's.) */
        char filename[128];
        (void)snprintf(
            filename,
            sizeof(filename),
            lifted
                ? (table ? "production_model_detail_table_lift.vert.%s" : "production_model_lift.vert.%s")
                : "production_model_detail_table.vert.%s",
            project_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "metallib" : "spv"
        );
        if (!btbh_gpu_scene_sibling_path(vertex_shader_path, filename, static_vertex_shader_path)) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_INVALID_ARGUMENT,
                lifted ? "Lifted vertex shader path is too long" : "World-detail table vertex shader path is too long"
            );
            return false;
        }
        selected_vertex_shader_path = static_vertex_shader_path;
    }
    if (lifted && !btbh_gpu_scene_check_lift_shader(selected_vertex_shader_path, project_format, report)) {
        return false;
    }
    SDL_GPUDevice *device = window->device->gpu;
    const SDL_GPUShaderFormat format = btbh_gpu_scene_shader_format(project_format);
    const char *entrypoint = project_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "main0" : "main";
    /* (The resources btbh_gpu_scene_create_model_pipeline declares for a static vertex shader.) */
    SDL_GPUShader *vertex_shader = btbh_gpu_scene_load_shader(
        device,
        selected_vertex_shader_path,
        entrypoint,
        format,
        SDL_GPU_SHADERSTAGE_VERTEX,
        2u,
        lifted ? 1u : 0u,
        lifted ? 2u : 1u,
        report
    );
    if (vertex_shader == NULL) {
        return false;
    }
    SDL_GPUShader *fragment_shader = btbh_gpu_scene_load_shader(
        device,
        fast_shadow_fragment_shader_path,
        entrypoint,
        format,
        SDL_GPU_SHADERSTAGE_FRAGMENT,
        0u,
        0u,
        0u,
        report
    );
    if (fragment_shader == NULL) {
        SDL_ReleaseGPUShader(device, vertex_shader);
        return false;
    }
    /* (btbh_gpu_scene_create_model_pipeline's static vertex input, attribute for attribute.) */
    SDL_GPUVertexBufferDescription vertex_buffer;
    SDL_GPUVertexAttribute attributes[6];
    SDL_GPUGraphicsPipelineCreateInfo info;
    SDL_zero(vertex_buffer);
    SDL_zeroa(attributes);
    SDL_zero(info);
    vertex_buffer.slot = 0u;
    vertex_buffer.pitch = BTBH_GPU_MODEL_VERTEX_STRIDE;
    vertex_buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vertex_buffer.instance_step_rate = 0u;
    attributes[0].location = 0u;
    attributes[0].buffer_slot = 0u;
    attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attributes[0].offset = 0u;
    attributes[1].location = 1u;
    attributes[1].buffer_slot = 0u;
    attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
    attributes[1].offset = BTBH_GPU_MODEL_COLOR_OFFSET;
    attributes[2].location = 2u;
    attributes[2].buffer_slot = 0u;
    attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    attributes[2].offset = 24u;
    attributes[3].location = 3u;
    attributes[3].buffer_slot = 0u;
    attributes[3].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attributes[3].offset = BTBH_GPU_MODEL_NORMAL_OFFSET;
    attributes[4].location = 4u;
    attributes[4].buffer_slot = 0u;
    attributes[4].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
    attributes[4].offset = BTBH_GPU_MODEL_TANGENT_OFFSET;
    attributes[5].location = 5u;
    attributes[5].buffer_slot = 0u;
    attributes[5].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT;
    attributes[5].offset = BTBH_GPU_MODEL_JOINTS_OFFSET;
    info.vertex_shader = vertex_shader;
    info.fragment_shader = fragment_shader;
    info.vertex_input_state.vertex_buffer_descriptions = &vertex_buffer;
    info.vertex_input_state.num_vertex_buffers = 1u;
    info.vertex_input_state.vertex_attributes = attributes;
    info.vertex_input_state.num_vertex_attributes = 6u;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = btbh_gpu_scene_cull_mode(batch->cull_mode);
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_CLOCKWISE;
    info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
    info.depth_stencil_state.enable_depth_test = true;
    info.depth_stencil_state.enable_depth_write = true;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    info.target_info.num_color_targets = 0u;
    info.target_info.depth_stencil_format = runtime->depth_format;
    info.target_info.has_depth_stencil_target = true;
    runtime->prepass_pipelines->pipelines[kind][cull] = btbh_gpu_create_graphics_pipeline(device, &info);
    SDL_ReleaseGPUShader(device, fragment_shader);
    SDL_ReleaseGPUShader(device, vertex_shader);
    if (runtime->prepass_pipelines->pipelines[kind][cull] == NULL) {
        btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
        return false;
    }
    return true;
}

/* The model pipelines a frame's batches need (each geometry's, and a transparent one's without the auxiliary
   outputs too), and (RFC 0013 phase 2) the particle transmittance map's, made where missing: shared by the present and
   btbh_gpu_window_scene_prewarm. bone_offsets is
   btbh_gpu_scene_prepare_bones' (UINT32_MAX for a geometry drawn without bones). opaque_geometry_base, when not
   NULL, gets where each batch's geometries start among them (for the opaque order). RFC 0016: a prepassed batch
   (btbh_gpu_scene_batch_prepassed) takes its depth prepass pipeline (fast_shadow_fragment_shader_path's fragment
   shader) and, instead of its LESS ones, its opaque pipelines with LESS_EQUAL and depth writes off, in presents and
   prewarms alike; a prewarm with BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS (since 0.21.0) makes its LESS ones
   too. */
static bool btbh_gpu_scene_ensure_model_pipelines(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    /* RFC 0022 phase 2 (since 0.25.0): the call's, for the lean surface detail's bake. */
    const char *post_vertex_shader_path,
    BTBHGPUShaderFormat shader_format,
    const BTBHGPUSceneFrameSetup *setup,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const uint32_t *bone_offsets,
    uint32_t prepared_geometry_count,
    uint32_t *opaque_geometry_base,
    bool prewarm,
    BTBHGPUSceneReport *report
) {
    uint32_t pipeline_geometry_cursor = 0u;
    for (uint32_t batch_index = 0u;
         batch_index < batch_count;
         ++batch_index) {
        const BTBHGPUSceneGeometryBatch *batch = &batches[batch_index];
        const uint32_t geometry_count =
            batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                ? batch->model->primitive_count
                : 1u;
        if (opaque_geometry_base != NULL) {
            opaque_geometry_base[batch_index] =
                pipeline_geometry_cursor;
        }
        /* RFC 0020: the pipelines a batch draws with: the cover variant's where its layer is on or it is still ice, the
           plain one otherwise. A prewarm makes both for a batch with a cover bit (its layer may be on or off by the
           frame), and the cover variant's alone for still ice. */
        const bool ice = batch->surface_variant == BTBH_GPU_SCENE_SURFACE_ICE;
        const bool cover_bits = btbh_gpu_scene_batch_cover_bits(batch);
        const bool cover_drawn = btbh_gpu_scene_batch_cover_variant(setup->cover, batch);
        /* RFC 0022: a lean frame has no cover variant: a covered or still-ice batch draws with its lean file (no cover,
           flat ice), and a REFRACT batch isn't drawn. */
        const bool lean = setup->lean_set != BTBH_GPU_SCENE_LEAN_OFF;
        const bool want_cover = !lean && (cover_drawn || (prewarm && cover_bits));
        const bool want_plain = lean
            ? batch->surface_variant != BTBH_GPU_SCENE_SURFACE_REFRACT
            : !ice && (!cover_drawn || prewarm);
        /* RFC 0019: a batch with IN_VOLUMES that the lit particle or the fast unlit shader draws takes their _volumes
           variant on a frame with volumes (and the plain pipeline when a frame's views draw none). Since 0.19.1 a
           prewarm with BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES makes the variant for every such batch, with the bit
           or not. */
        const bool in_volumes_bit = (batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES) != 0u ||
            (prewarm && window->volumes_set &&
                (window->volumes.flags & BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES) != 0u);
        /* RFC 0016: a prepassed batch's depth-only pipeline, and its opaque pipelines with LESS_EQUAL (the copy). */
        BTBHGPUSceneGeometryBatch prepassed_storage;
        const BTBHGPUSceneGeometryBatch *pipeline_batch =
            btbh_gpu_scene_opaque_pipeline_batch(setup, batch, &prepassed_storage);
        if (pipeline_batch != batch &&
            !btbh_gpu_scene_ensure_prepass_pipeline(
                window,
                vertex_shader_path,
                fast_shadow_fragment_shader_path,
                shader_format,
                batch,
                report
            )) {
            return false;
        }
        for (uint32_t geometry_index = 0u;
             geometry_index < geometry_count;
             ++geometry_index) {
            if (!btbh_gpu_scene_batch_uses_geometry(
                    batch,
                    geometry_index
                )) {
                continue;
            }
            const bool animated =
                bone_offsets[pipeline_geometry_cursor] != UINT32_MAX;
            pipeline_geometry_cursor += 1u;
            const bool want_volumes =
                in_volumes_bit &&
                setup->volumes_active &&
                ((!animated && btbh_gpu_particle_lit(batch)) ||
                 btbh_gpu_scene_batch_fast_unlit(batch, setup->radiance_cascades_active, setup->cascades_fast_unlit));
            for (uint32_t variant = 0u; variant < 3u; ++variant) {
                const bool cover = variant == 1u;
                const bool volumes = variant == 2u;
                if (variant == 0u ? !want_plain : (cover ? !want_cover : !want_volumes)) {
                    continue;
                }
                /* RFC 0019: a present draws an IN_VOLUMES variant only in the transparent pass, which has no auxiliary
                   outputs, so (since 0.19.1) only that pipeline is made for it (0.19.0 also made one with them). */
                const bool variant_auxiliary_outputs = setup->auxiliary_geometry_outputs && !volumes;
                if (!btbh_gpu_scene_ensure_model_pipeline(
                        window,
                        vertex_shader_path,
                        animated_vertex_shader_path,
                        fragment_shader_path,
                        unshadowed_fragment_shader_path,
                        shader_format,
                        variant_auxiliary_outputs,
                        setup->temporal_active,
                        setup->radiance_cascades_active,
                        setup->cascades_fast_unlit,
                        setup->shadows_active,
                        setup->omni_shadows_active,
                        animated,
                        pipeline_batch,
                        cover,
                        volumes,
                        pipeline_batch != batch,
                        setup->lean_set,
                        post_vertex_shader_path,
                        report
                    )) {
                    return false;
                }
                /* RFC 0016, BTBH_DEBUG_PREPASS=2 (the erosion finder): the prepassed batch's LESS_EQUAL pipelines with
                   depth writes too (the first build's, the ordinary ones), made only in that mode. */
                if (pipeline_batch != batch &&
                    setup->prepass_debug == BTBH_GPU_SCENE_PREPASS_DEBUG_EROSION &&
                    !btbh_gpu_scene_ensure_model_pipeline(
                        window,
                        vertex_shader_path,
                        animated_vertex_shader_path,
                        fragment_shader_path,
                        unshadowed_fragment_shader_path,
                        shader_format,
                        variant_auxiliary_outputs,
                        setup->temporal_active,
                        setup->radiance_cascades_active,
                        setup->cascades_fast_unlit,
                        setup->shadows_active,
                        setup->omni_shadows_active,
                        animated,
                        pipeline_batch,
                        cover,
                        volumes,
                        false,
                        setup->lean_set,
                        post_vertex_shader_path,
                        report
                    )) {
                    return false;
                }
                /* RFC 0016, BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS (since 0.21.0; prewarms only): the prepassed
                   batch's pipelines as without the bit too, from the batch itself (LESS, in the ordinary set), for the
                   frames that draw its kind unflagged. */
                if (pipeline_batch != batch &&
                    prewarm &&
                    setup->prewarm_prepass_both_variants &&
                    !btbh_gpu_scene_ensure_model_pipeline(
                        window,
                        vertex_shader_path,
                        animated_vertex_shader_path,
                        fragment_shader_path,
                        unshadowed_fragment_shader_path,
                        shader_format,
                        variant_auxiliary_outputs,
                        setup->temporal_active,
                        setup->radiance_cascades_active,
                        setup->cascades_fast_unlit,
                        setup->shadows_active,
                        setup->omni_shadows_active,
                        animated,
                        batch,
                        cover,
                        volumes,
                        false,
                        setup->lean_set,
                        post_vertex_shader_path,
                        report
                    )) {
                    return false;
                }
                if (
                    variant_auxiliary_outputs &&
                    btbh_gpu_scene_uses_transparent_pass(
                        batch->blend_mode,
                        batch->transparency_enabled != 0u
                    ) &&
                    !btbh_gpu_scene_ensure_model_pipeline(
                        window,
                        vertex_shader_path,
                        animated_vertex_shader_path,
                        fragment_shader_path,
                        unshadowed_fragment_shader_path,
                        shader_format,
                        false,
                        setup->temporal_active,
                        setup->radiance_cascades_active,
                        setup->cascades_fast_unlit,
                        setup->shadows_active,
                        setup->omni_shadows_active,
                        animated,
                        batch,
                        cover,
                        volumes,
                        false,
                        setup->lean_set,
                        post_vertex_shader_path,
                        report
                    )
                ) {
                    return false;
                }
            }
        }
    }
    if (pipeline_geometry_cursor != prepared_geometry_count) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            "GPU scene pipeline preparation changed during submission"
        );
        return false;
    }
    /* RFC 0013 phase 2: the particle transmittance map and its pipeline, on a frame that draws it. */
    return btbh_gpu_scene_ensure_particle_shadow(
        window,
        vertex_shader_path,
        shader_format,
        setup->particle_shadow_active,
        setup->particle_shadow,
        report
    );
}

/* The frame's targets at its render (and drawable) size and the post chain's pipelines, made where missing: shared
   by the present and btbh_gpu_window_scene_prewarm. The drawable size is output_width x output_height, or the
   window's in pixels (the frame context's) when output_width is 0. scene_distance_ready says whether the soft
   particles' and the refraction's distance pass can run (a missing pass never fails the frame). False when a target or
   a pipeline is missing, with the report set where it said why. */
/* RFC 0018: a pipeline of the distortion's: its vertex and fragment shaders with these resources, into these targets
   (no depth). A shader that can't be loaded fails with BTBH_GPU_INVALID_ARGUMENT naming it. */
static bool btbh_gpu_scene_create_distortion_pipeline(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    uint32_t vertex_uniform_count,
    const char *fragment_shader_path,
    uint32_t fragment_sampler_count,
    uint32_t fragment_uniform_count,
    BTBHGPUShaderFormat project_format,
    const SDL_GPUColorTargetDescription *targets,
    uint32_t target_count,
    SDL_GPUGraphicsPipeline **pipeline,
    BTBHGPUSceneReport *report
) {
    SDL_GPUDevice *device = window->device->gpu;
    const SDL_GPUShaderFormat format = btbh_gpu_scene_shader_format(project_format);
    const char *entrypoint = project_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "main0" : "main";
    SDL_GPUShader *vertex_shader = btbh_gpu_scene_load_shader(device, vertex_shader_path, entrypoint, format,
        SDL_GPU_SHADERSTAGE_VERTEX, 0u, 0u, vertex_uniform_count, report);
    if (vertex_shader == NULL) {
        return false;
    }
    SDL_GPUShader *fragment_shader = btbh_gpu_scene_load_shader(device, fragment_shader_path, entrypoint, format,
        SDL_GPU_SHADERSTAGE_FRAGMENT, 0u, fragment_sampler_count, fragment_uniform_count, report);
    if (fragment_shader == NULL) {
        SDL_ReleaseGPUShader(device, vertex_shader);
        return false;
    }
    SDL_GPUGraphicsPipelineCreateInfo info;
    SDL_zero(info);
    info.vertex_shader = vertex_shader;
    info.fragment_shader = fragment_shader;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
    info.target_info.color_target_descriptions = targets;
    info.target_info.num_color_targets = target_count;
    *pipeline = btbh_gpu_create_graphics_pipeline(device, &info);
    SDL_ReleaseGPUShader(device, fragment_shader);
    SDL_ReleaseGPUShader(device, vertex_shader);
    if (*pipeline == NULL) {
        btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
        return false;
    }
    return true;
}

/* RFC 0018: what a frame that draws distortion sources needs, made where missing: the offset field at half the render
   size (rounded up; made anew when that changes), the source pass's pipeline (production_distortion.vert beside the
   post vertex shader, production_distortion.frag beside the post fragment shader; additive into the field) and the
   displaced composite's in the frame's form (clipped for scene views, FSR 3's with the reactive mask, else the plain
   one). Shared by the present (a frame with sources) and the prewarm (the post's BTBH_GPU_SCENE_POST_DISTORTION). */
static bool btbh_gpu_scene_ensure_distortion(
    BTBHGPUWindow *window,
    const BTBHGPUSceneFrameSetup *setup,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t field_width = (render_width + 1u) / 2u;
    const uint32_t field_height = (render_height + 1u) / 2u;
    if (runtime->distortion_field != NULL &&
        (runtime->distortion_field_width != field_width || runtime->distortion_field_height != field_height)) {
        SDL_ReleaseGPUTexture(device, runtime->distortion_field);
        runtime->distortion_field = NULL;
    }
    if (runtime->distortion_field == NULL) {
        SDL_GPUTextureCreateInfo info;
        SDL_zero(info);
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = field_width;
        info.height = field_height;
        info.layer_count_or_depth = 1u;
        info.num_levels = 1u;
        info.sample_count = SDL_GPU_SAMPLECOUNT_1;
        runtime->distortion_field = SDL_CreateGPUTexture(device, &info);
        if (runtime->distortion_field == NULL) {
            runtime->distortion_field_width = 0u;
            runtime->distortion_field_height = 0u;
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
            return false;
        }
        runtime->distortion_field_width = field_width;
        runtime->distortion_field_height = field_height;
    }
    const char *extension = shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "metallib" : "spv";
    char filename[128];
    char vertex_path[BTBH_GPU_SCENE_PATH_CAPACITY];
    char fragment_path[BTBH_GPU_SCENE_PATH_CAPACITY];
    if (runtime->distortion_source_pipeline == NULL) {
        SDL_GPUColorTargetDescription target;
        SDL_zero(target);
        target.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        target.blend_state.enable_blend = true;
        target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.color_write_mask = 0x0fu;
        char vertex_name[128];
        (void)snprintf(vertex_name, sizeof(vertex_name), "production_distortion.vert.%s", extension);
        (void)snprintf(filename, sizeof(filename), "production_distortion.frag.%s", extension);
        if (!btbh_gpu_scene_sibling_path(post_vertex_shader_path, vertex_name, vertex_path) ||
            !btbh_gpu_scene_sibling_path(post_fragment_shader_path, filename, fragment_path)) {
            btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, "The distortion's shader path is too long");
            return false;
        }
        if (!btbh_gpu_scene_create_distortion_pipeline(window, vertex_path, 1u, fragment_path, 0u, 0u, shader_format,
                &target, 1u, &runtime->distortion_source_pipeline, report)) {
            return false;
        }
    }
    const uint32_t form = setup->views_clipped
        ? (uint32_t)BTBH_GPU_SCENE_DISTORTION_COMPOSITE_VIEWS
        : (setup->temporal_active
            ? (uint32_t)BTBH_GPU_SCENE_DISTORTION_COMPOSITE_REACTIVE
            : (uint32_t)BTBH_GPU_SCENE_DISTORTION_COMPOSITE_PLAIN);
    if (runtime->distortion_composite_pipelines[form] == NULL) {
        SDL_GPUColorTargetDescription targets[2];
        SDL_zeroa(targets);
        targets[0].format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        targets[0].blend_state.color_write_mask = 0x0fu;
        /* FSR 3's reactive mask keeps the strongest value written over each pixel (as the transparent pass's). */
        targets[1].format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
        targets[1].blend_state.enable_blend = true;
        targets[1].blend_state.color_blend_op = SDL_GPU_BLENDOP_MAX;
        targets[1].blend_state.alpha_blend_op = SDL_GPU_BLENDOP_MAX;
        targets[1].blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        targets[1].blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        targets[1].blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        targets[1].blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        targets[1].blend_state.color_write_mask = 0x01u;
        const bool reactive = form == (uint32_t)BTBH_GPU_SCENE_DISTORTION_COMPOSITE_REACTIVE;
        const bool views = form == (uint32_t)BTBH_GPU_SCENE_DISTORTION_COMPOSITE_VIEWS;
        (void)snprintf(
            filename,
            sizeof(filename),
            reactive ? "production_hdr_composite_distort_reactive.frag.%s" : "production_hdr_composite_distort.frag.%s",
            extension
        );
        const char *composite_vertex_path = post_vertex_shader_path;
        if (views) {
            char view_name[128];
            (void)snprintf(view_name, sizeof(view_name), "production_post_view.vert.%s", extension);
            if (!btbh_gpu_scene_sibling_path(post_vertex_shader_path, view_name, vertex_path)) {
                btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, "The distortion's shader path is too long");
                return false;
            }
            composite_vertex_path = vertex_path;
        }
        if (!btbh_gpu_scene_sibling_path(post_fragment_shader_path, filename, fragment_path)) {
            btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, "The distortion's shader path is too long");
            return false;
        }
        if (!btbh_gpu_scene_create_distortion_pipeline(window, composite_vertex_path, views ? 1u : 0u, fragment_path,
                4u, 1u, shader_format, targets, reactive ? 2u : 1u, &runtime->distortion_composite_pipelines[form],
                report)) {
            return false;
        }
    }
    return true;
}

/* RFC 0018: each view's records of the window's taken sources (btbh_distortion_pack: culled by the view's frustum and
   by its half of the frame, clamped, at this render size), into the runtime's; the sources drawn in any view. The halves
   are the planes the passes clip to (btbh_gpu_scene_view_planes at the frame's drawable size: the window's frame). */
static uint32_t btbh_gpu_scene_pack_distortion(
    const BTBHGPUWindow *window,
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneViewFrame *views,
    uint32_t view_count,
    uint32_t drawable_width,
    uint32_t drawable_height,
    uint32_t render_width,
    uint32_t render_height
) {
    uint32_t drawn = 0u;
    float clip_planes[BTBH_GPU_SCENE_MAX_VIEWS][4];
    SDL_zeroa(clip_planes);
    for (uint32_t view = 0u; view < view_count; ++view) {
        float uv_plane[4];
        btbh_gpu_scene_view_planes(views[view].view->clip, drawable_width, drawable_height, render_width,
            render_height, clip_planes[view], uv_plane);
    }
    SDL_zeroa(runtime->distortion_record_counts);
    for (uint32_t index = 0u; index < window->distortion_source_count; ++index) {
        bool any = false;
        for (uint32_t view = 0u; view < view_count; ++view) {
            BTBHDistortionRecord *record =
                &runtime->distortion_records[view][runtime->distortion_record_counts[view]];
            if (btbh_distortion_pack(&window->distortion_sources[index], views[view].view_projection,
                    clip_planes[view], views[view].view->right, views[view].view->up, render_width, render_height,
                    window->distortion_time, record)) {
                runtime->distortion_record_counts[view] += 1u;
                any = true;
            }
        }
        drawn += any ? 1u : 0u;
    }
    return drawn;
}

/* RFC 0018: the source pass, one render pass that clears the field and draws each view's records, a draw per
   BTBH_DISTORTION_SOURCES_PER_DRAW of them, clipped to its half. False when the pass could not begin. */
static bool btbh_gpu_scene_encode_distortion_sources(
    SDL_GPUCommandBuffer *command,
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneViewFrame *views,
    uint32_t view_count
) {
    SDL_InsertGPUDebugLabel(command, "BTBH Distortion Sources");
    SDL_GPUColorTargetInfo target;
    SDL_zero(target);
    target.texture = runtime->distortion_field;
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(command, &target, 1u, NULL);
    if (pass == NULL) {
        return false;
    }
    SDL_BindGPUGraphicsPipeline(pass, runtime->distortion_source_pipeline);
    BTBHGPUSceneDistortionPassUniforms block;
    for (uint32_t view = 0u; view < view_count; ++view) {
        const uint32_t count = runtime->distortion_record_counts[view];
        for (uint32_t first = 0u; first < count; first += BTBH_DISTORTION_SOURCES_PER_DRAW) {
            const uint32_t draw_count = SDL_min(count - first, BTBH_DISTORTION_SOURCES_PER_DRAW);
            SDL_zero(block);
            (void)memcpy(block.view_projection, views[view].view_projection, sizeof(block.view_projection));
            (void)memcpy(block.clip_plane, views[view].clip_plane, sizeof(block.clip_plane));
            (void)memcpy(block.sources, &runtime->distortion_records[view][first],
                sizeof(BTBHDistortionRecord) * draw_count);
            SDL_PushGPUVertexUniformData(command, 0u, &block, (uint32_t)sizeof(block));
            SDL_DrawGPUPrimitives(pass, 6u, draw_count, 0u, 0u);
        }
    }
    SDL_EndGPURenderPass(pass);
    return true;
}

/* RFC 0018: btbh_gpu_scene_render_fullscreen with FSR 3's reactive mask as a second target, loaded (the transparent
   pass's values) and blended by the pipeline (max). */
static bool btbh_gpu_scene_render_fullscreen_reactive(
    SDL_GPUCommandBuffer *command,
    const char *debug_label,
    SDL_GPUGraphicsPipeline *pipeline,
    SDL_GPUTexture *target,
    SDL_GPUTexture *reactive,
    const void *uniforms,
    uint32_t uniform_size,
    SDL_GPUTextureSamplerBinding *samplers,
    uint32_t sampler_count,
    const SDL_Rect *scissor
) {
    SDL_InsertGPUDebugLabel(command, debug_label);
    SDL_GPUColorTargetInfo color_targets[2];
    SDL_zeroa(color_targets);
    color_targets[0].texture = target;
    color_targets[0].clear_color.a = 1.0f;
    color_targets[0].load_op = SDL_GPU_LOADOP_CLEAR;
    color_targets[0].store_op = SDL_GPU_STOREOP_STORE;
    color_targets[1].texture = reactive;
    color_targets[1].load_op = SDL_GPU_LOADOP_LOAD;
    color_targets[1].store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(command, color_targets, 2u, NULL);
    if (pass == NULL) {
        return false;
    }
    if (scissor != NULL) {
        SDL_SetGPUScissor(pass, scissor);
    }
    SDL_PushGPUFragmentUniformData(command, 0u, uniforms, uniform_size);
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_BindGPUFragmentSamplers(pass, 0u, samplers, sampler_count);
    SDL_DrawGPUPrimitives(pass, 3u, 1u, 0u, 0u);
    SDL_EndGPURenderPass(pass);
    return true;
}

/* ---- RFC 0019 (lit volumes, phase 1) ---- */

static void btbh_gpu_scene_release_volume_view(SDL_GPUDevice *device, BTBHGPUSceneVolumeView *view) {
    SDL_GPUTexture *textures[6] = {
        view->scatter, view->emission, view->visibility[0], view->visibility[1], view->integrated, view->local,
    };
    for (uint32_t index = 0u; index < 6u; ++index) {
        if (textures[index] != NULL) {
            SDL_ReleaseGPUTexture(device, textures[index]);
        }
    }
    SDL_zerop(view);
}

/* Frees what the window's volumes made (the window's release). */
static void btbh_gpu_scene_release_volumes(SDL_GPUDevice *device, BTBHGPUSceneVolumeRuntime *volumes) {
    for (uint32_t view = 0u; view < BTBH_GPU_SCENE_MAX_VIEWS; ++view) {
        btbh_gpu_scene_release_volume_view(device, &volumes->views[view]);
    }
    if (volumes->froxel_pipeline != NULL) {
        SDL_ReleaseGPUComputePipeline(device, volumes->froxel_pipeline);
    }
    if (volumes->integrate_pipeline != NULL) {
        SDL_ReleaseGPUComputePipeline(device, volumes->integrate_pipeline);
    }
    if (volumes->froxel_global_cap_pipeline != NULL) {
        SDL_ReleaseGPUComputePipeline(device, volumes->froxel_global_cap_pipeline);
    }
    if (volumes->integrate_global_cap_pipeline != NULL) {
        SDL_ReleaseGPUComputePipeline(device, volumes->integrate_global_cap_pipeline);
    }
    for (uint32_t form = 0u; form < BTBH_GPU_SCENE_VOLUME_APPLY_COUNT; ++form) {
        if (volumes->apply_pipelines[form] != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(device, volumes->apply_pipelines[form]);
        }
        if (volumes->analytic_pipelines[form] != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(device, volumes->analytic_pipelines[form]);
        }
    }
    SDL_GPUSampler *samplers[3] = {volumes->linear_sampler, volumes->nearest_sampler, volumes->compare_sampler};
    for (uint32_t index = 0u; index < 3u; ++index) {
        if (samplers[index] != NULL) {
            SDL_ReleaseGPUSampler(device, samplers[index]);
        }
    }
    SDL_GPUTexture *textures[3] = {volumes->fallback_field, volumes->fallback_shadow, volumes->fallback_history};
    for (uint32_t index = 0u; index < 3u; ++index) {
        if (textures[index] != NULL) {
            SDL_ReleaseGPUTexture(device, textures[index]);
        }
    }
    if (volumes->record_buffer != NULL) {
        SDL_ReleaseGPUBuffer(device, volumes->record_buffer);
    }
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_VOLUME_RECORD_TRANSFERS; ++index) {
        if (volumes->record_transfers[index] != NULL) {
            SDL_ReleaseGPUTransferBuffer(device, volumes->record_transfers[index]);
        }
    }
    const int storage = volumes->storage;
    const int empty_skip = volumes->empty_skip;
    SDL_zerop(volumes);
    volumes->storage = storage;
    volumes->empty_skip = empty_skip;
}

/* A volume shader beside the post fragment shader (stem: its name without the extension). */
static bool btbh_gpu_scene_volume_path(
    const char *reference,
    const char *stem,
    BTBHGPUShaderFormat shader_format,
    char path[BTBH_GPU_SCENE_PATH_CAPACITY],
    BTBHGPUSceneReport *report
) {
    char filename[128];
    (void)snprintf(filename, sizeof(filename), "%s.%s", stem,
        shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "metallib" : "spv");
    if (!btbh_gpu_scene_sibling_path(reference, filename, path)) {
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, "The volumes' shader path is too long");
        return false;
    }
    return true;
}

/* One of the volumes' compute pipelines: a missing file fails with BTBH_GPU_INVALID_ARGUMENT naming it. */
static SDL_GPUComputePipeline *btbh_gpu_scene_volume_compute_pipeline(
    SDL_GPUDevice *device,
    const char *path,
    BTBHGPUShaderFormat shader_format,
    uint32_t sampler_count,
    uint32_t storage_buffer_count,
    uint32_t storage_texture_count,
    uint32_t threads_x,
    uint32_t threads_y,
    uint32_t threads_z,
    BTBHGPUSceneReport *report
) {
    const uint64_t load_started_ticks = btbh_gpu_lazy_creation_clock();
    size_t byte_count = 0u;
    void *bytes = SDL_LoadFile(path, &byte_count);
    if (bytes == NULL || byte_count == 0u) {
        SDL_free(bytes);
        btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, path);
        return NULL;
    }
    SDL_GPUComputePipelineCreateInfo info;
    SDL_zero(info);
    info.code = bytes;
    info.code_size = byte_count;
    info.entrypoint = shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "main0" : "main";
    info.format = btbh_gpu_scene_shader_format(shader_format);
    info.num_samplers = sampler_count;
    info.num_readonly_storage_buffers = storage_buffer_count;
    info.num_readwrite_storage_textures = storage_texture_count;
    info.num_uniform_buffers = 1u;
    info.threadcount_x = threads_x;
    info.threadcount_y = threads_y;
    info.threadcount_z = threads_z;
    SDL_GPUComputePipeline *pipeline =
        btbh_gpu_create_compute_pipeline_from(device, &info, path, load_started_ticks, NULL);
    SDL_free(bytes);
    if (pipeline == NULL) {
        btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
    }
    return pipeline;
}

/* The apply pass's pipeline: dst * T + S over the scene colour (colour ONE, SRC_ALPHA; its alpha kept), and FSR 3's
   reactive mask (the strongest value kept) when reactive. */
static bool btbh_gpu_scene_volume_apply_pipeline(
    BTBHGPUWindow *window,
    const char *vertex_path,
    uint32_t vertex_uniform_count,
    const char *fragment_path,
    uint32_t sampler_count,
    bool reactive,
    BTBHGPUShaderFormat project_format,
    SDL_GPUGraphicsPipeline **pipeline,
    BTBHGPUSceneReport *report
) {
    SDL_GPUDevice *device = window->device->gpu;
    const SDL_GPUShaderFormat format = btbh_gpu_scene_shader_format(project_format);
    const char *entrypoint = project_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "main0" : "main";
    SDL_GPUShader *vertex_shader = btbh_gpu_scene_load_shader(device, vertex_path, entrypoint, format,
        SDL_GPU_SHADERSTAGE_VERTEX, 0u, 0u, vertex_uniform_count, report);
    if (vertex_shader == NULL) {
        return false;
    }
    SDL_GPUShader *fragment_shader = btbh_gpu_scene_load_shader(device, fragment_path, entrypoint, format,
        SDL_GPU_SHADERSTAGE_FRAGMENT, 0u, sampler_count, 1u, report);
    if (fragment_shader == NULL) {
        SDL_ReleaseGPUShader(device, vertex_shader);
        return false;
    }
    SDL_GPUColorTargetDescription targets[2];
    SDL_zeroa(targets);
    targets[0].format = window->scene_runtime->scene_color_format;
    targets[0].blend_state.enable_blend = true;
    targets[0].blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    targets[0].blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    targets[0].blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    targets[0].blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    targets[0].blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    targets[0].blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    targets[0].blend_state.color_write_mask = 0x0fu;
    targets[1].format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
    targets[1].blend_state.enable_blend = true;
    targets[1].blend_state.color_blend_op = SDL_GPU_BLENDOP_MAX;
    targets[1].blend_state.alpha_blend_op = SDL_GPU_BLENDOP_MAX;
    targets[1].blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    targets[1].blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    targets[1].blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    targets[1].blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    targets[1].blend_state.color_write_mask = 0x01u;
    SDL_GPUGraphicsPipelineCreateInfo info;
    SDL_zero(info);
    info.vertex_shader = vertex_shader;
    info.fragment_shader = fragment_shader;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
    info.target_info.color_target_descriptions = targets;
    info.target_info.num_color_targets = reactive ? 2u : 1u;
    *pipeline = btbh_gpu_create_graphics_pipeline(device, &info);
    SDL_ReleaseGPUShader(device, fragment_shader);
    SDL_ReleaseGPUShader(device, vertex_shader);
    if (*pipeline == NULL) {
        btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
        return false;
    }
    return true;
}

/* A 3D texture of a grid's size. */
static SDL_GPUTexture *btbh_gpu_scene_volume_texture(
    SDL_GPUDevice *device,
    SDL_GPUTextureFormat format,
    const uint32_t grid[3],
    bool storage
) {
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_3D;
    info.format = format;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | (storage ? SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE : 0u);
    info.width = grid[0];
    info.height = grid[1];
    info.layer_count_or_depth = grid[2];
    info.num_levels = 1u;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    return SDL_CreateGPUTexture(device, &info);
}

/* What a frame (or prewarm) that draws the window's volumes needs, made where missing: the samplers and fallbacks; at
   the grid's qualities the froxel and integrate pipelines (since 0.20.0 their global-cap variants instead for a global
   medium capping on its own), the records' buffers and each view's grid at the quality's
   size for this render size (made anew, its history dropped, when that changes); the apply pass's pipeline in the
   frame's form (scene views, FSR 3's reactive mask, or plain). */
static bool btbh_gpu_scene_ensure_volumes(
    BTBHGPUWindow *window,
    const BTBHGPUSceneFrameSetup *setup,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    BTBHGPUSceneVolumeRuntime *volumes = &runtime->volumes;
    SDL_GPUDevice *device = window->device->gpu;
    if (volumes->linear_sampler == NULL || volumes->nearest_sampler == NULL || volumes->compare_sampler == NULL) {
        SDL_GPUSamplerCreateInfo sampler_info;
        SDL_zero(sampler_info);
        sampler_info.min_filter = SDL_GPU_FILTER_LINEAR;
        sampler_info.mag_filter = SDL_GPU_FILTER_LINEAR;
        sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        sampler_info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler_info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler_info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        if (volumes->linear_sampler == NULL) {
            volumes->linear_sampler = SDL_CreateGPUSampler(device, &sampler_info);
        }
        sampler_info.enable_compare = true;
        sampler_info.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        if (volumes->compare_sampler == NULL) {
            volumes->compare_sampler = SDL_CreateGPUSampler(device, &sampler_info);
        }
        sampler_info.enable_compare = false;
        sampler_info.min_filter = SDL_GPU_FILTER_NEAREST;
        sampler_info.mag_filter = SDL_GPU_FILTER_NEAREST;
        if (volumes->nearest_sampler == NULL) {
            volumes->nearest_sampler = SDL_CreateGPUSampler(device, &sampler_info);
        }
        if (volumes->linear_sampler == NULL || volumes->nearest_sampler == NULL || volumes->compare_sampler == NULL) {
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
            return false;
        }
    }
    if (volumes->fallback_field == NULL) {
        SDL_GPUTextureCreateInfo info;
        SDL_zero(info);
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = 1u;
        info.height = 1u;
        info.layer_count_or_depth = 1u;
        info.num_levels = 1u;
        volumes->fallback_field = SDL_CreateGPUTexture(device, &info);
        if (volumes->fallback_field == NULL) {
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
            return false;
        }
    }
    const bool grid = setup->volume_quality >= (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    char path[BTBH_GPU_SCENE_PATH_CAPACITY];
    if (volumes->fallback_history == NULL) {
        /* (The grid's history before it has one, and the IN_VOLUMES variants' grid slot without a grid.) */
        const uint32_t one[3] = {1u, 1u, 1u};
        volumes->fallback_history =
            btbh_gpu_scene_volume_texture(device, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, one, false);
        if (volumes->fallback_history == NULL) {
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
            return false;
        }
    }
    if (grid) {
        if (volumes->fallback_shadow == NULL) {
            SDL_GPUTextureCreateInfo info;
            SDL_zero(info);
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.format = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
            info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
            info.width = 1u;
            info.height = 1u;
            info.layer_count_or_depth = 1u;
            info.num_levels = 1u;
            volumes->fallback_shadow = SDL_CreateGPUTexture(device, &info);
        }
        if (volumes->fallback_shadow == NULL) {
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
            return false;
        }
        /* (Since 0.20.0 a global medium capping on its own runs the two passes' global-cap variants instead: only the
           pair the setting runs is made, so a setting without the flag makes what it did.) */
        const bool global_cap = btbh_volume_global_cap(&window->volumes) > 0.0f;
        SDL_GPUComputePipeline **froxel = global_cap ? &volumes->froxel_global_cap_pipeline : &volumes->froxel_pipeline;
        SDL_GPUComputePipeline **integrate =
            global_cap ? &volumes->integrate_global_cap_pipeline : &volumes->integrate_pipeline;
        if (*froxel == NULL) {
            if (!btbh_gpu_scene_volume_path(post_fragment_shader_path,
                    global_cap ? "production_volume_froxel_global_cap.comp" : "production_volume_froxel.comp",
                    shader_format, path, report)) {
                return false;
            }
            *froxel = btbh_gpu_scene_volume_compute_pipeline(device, path, shader_format, 6u, 1u,
                3u, BTBH_VOLUME_FROXEL_GROUP, BTBH_VOLUME_FROXEL_GROUP, BTBH_VOLUME_FROXEL_GROUP, report);
            if (*froxel == NULL) {
                return false;
            }
        }
        if (*integrate == NULL) {
            if (!btbh_gpu_scene_volume_path(post_fragment_shader_path,
                    global_cap ? "production_volume_integrate_global_cap.comp" : "production_volume_integrate.comp",
                    shader_format, path, report)) {
                return false;
            }
            /* (The variant also samples the froxel pass's visibility: three samplers.) */
            *integrate = btbh_gpu_scene_volume_compute_pipeline(device, path, shader_format, global_cap ? 3u : 2u, 0u,
                2u, BTBH_VOLUME_INTEGRATE_GROUP, BTBH_VOLUME_INTEGRATE_GROUP, 1u, report);
            if (*integrate == NULL) {
                return false;
            }
        }
        if (volumes->record_buffer == NULL) {
            SDL_GPUBufferCreateInfo info;
            SDL_zero(info);
            info.usage = SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ;
            info.size = (uint32_t)sizeof(volumes->records);
            volumes->record_buffer = SDL_CreateGPUBuffer(device, &info);
        }
        for (uint32_t index = 0u; index < BTBH_GPU_SCENE_VOLUME_RECORD_TRANSFERS; ++index) {
            if (volumes->record_transfers[index] == NULL) {
                SDL_GPUTransferBufferCreateInfo info;
                SDL_zero(info);
                info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
                info.size = (uint32_t)sizeof(volumes->records);
                volumes->record_transfers[index] = SDL_CreateGPUTransferBuffer(device, &info);
            }
            if (volumes->record_transfers[index] == NULL) {
                btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
                return false;
            }
        }
        if (volumes->record_buffer == NULL) {
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
            return false;
        }
        uint32_t size[3];
        btbh_volume_grid_size(&window->volumes, setup->volume_quality, render_width, render_height, size);
        const uint32_t view_count = SDL_min(SDL_max(setup->volume_view_count, 1u), BTBH_GPU_SCENE_MAX_VIEWS);
        for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
            BTBHGPUSceneVolumeView *view = &volumes->views[view_index];
            if (view->scatter != NULL && memcmp(view->grid, size, sizeof(size)) != 0) {
                btbh_gpu_scene_release_volume_view(device, view);
            }
            if (view->scatter == NULL) {
                view->scatter =
                    btbh_gpu_scene_volume_texture(device, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, size, true);
                view->emission =
                    btbh_gpu_scene_volume_texture(device, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, size, true);
                view->visibility[0] =
                    btbh_gpu_scene_volume_texture(device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, size, true);
                view->visibility[1] =
                    btbh_gpu_scene_volume_texture(device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, size, true);
                view->integrated =
                    btbh_gpu_scene_volume_texture(device, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, size, true);
                view->local = btbh_gpu_scene_volume_texture(device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, size, true);
                memcpy(view->grid, size, sizeof(size));
                view->visibility_index = 0u;
                view->history_valid = false;
                if (view->scatter == NULL || view->emission == NULL || view->visibility[0] == NULL ||
                    view->visibility[1] == NULL || view->integrated == NULL || view->local == NULL) {
                    btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
                    btbh_gpu_scene_release_volume_view(device, view);
                    return false;
                }
            }
        }
    }
    const uint32_t form = setup->views_clipped
        ? (uint32_t)BTBH_GPU_SCENE_VOLUME_APPLY_VIEWS
        : (grid && setup->temporal_active
            ? (uint32_t)BTBH_GPU_SCENE_VOLUME_APPLY_REACTIVE
            : (uint32_t)BTBH_GPU_SCENE_VOLUME_APPLY_PLAIN);
    SDL_GPUGraphicsPipeline **pipeline = grid ? &volumes->apply_pipelines[form] : &volumes->analytic_pipelines[form];
    if (*pipeline == NULL) {
        const bool views = form == (uint32_t)BTBH_GPU_SCENE_VOLUME_APPLY_VIEWS;
        const bool reactive = form == (uint32_t)BTBH_GPU_SCENE_VOLUME_APPLY_REACTIVE;
        char vertex_path[BTBH_GPU_SCENE_PATH_CAPACITY];
        const char *apply_vertex_path = post_vertex_shader_path;
        if (views) {
            char view_name[128];
            (void)snprintf(view_name, sizeof(view_name), "production_post_view.vert.%s",
                shader_format == BTBH_GPU_SHADER_FORMAT_METALLIB ? "metallib" : "spv");
            if (!btbh_gpu_scene_sibling_path(post_vertex_shader_path, view_name, vertex_path)) {
                btbh_gpu_scene_error(report, BTBH_GPU_INVALID_ARGUMENT, "The volumes' shader path is too long");
                return false;
            }
            apply_vertex_path = vertex_path;
        }
        const char *stem = !grid
            ? "production_volume_analytic.frag"
            : (reactive ? "production_volume_apply_reactive.frag" : "production_volume_apply.frag");
        if (!btbh_gpu_scene_volume_path(post_fragment_shader_path, stem, shader_format, path, report) ||
            !btbh_gpu_scene_volume_apply_pipeline(window, apply_vertex_path, views ? 1u : 0u, path,
                !grid ? 5u : (reactive ? 3u : 2u), reactive, shader_format, pipeline, report)) {
            return false;
        }
    }
    return true;
}

/* The Halton sequence's n-th value in a base (the lighting sample's jitter). */
static float btbh_gpu_scene_volume_halton(uint64_t index, uint32_t base) {
    float fraction = 1.0f;
    float result = 0.0f;
    uint64_t value = index;
    while (value > 0u) {
        fraction /= (float)base;
        result += fraction * (float)(value % base);
        value /= base;
    }
    return result;
}

/* What one frame's volumes draw, worked out by btbh_gpu_scene_pack_volumes: the views that draw them (view_mask's bits;
   a view that isn't perspective, or whose near distance reaches past far, draws none) and the report's numbers. shown
   (since 0.19.1): the records over those views of local volumes that show (btbh_volume_shows); empty: the present
   found nothing to draw (btbh_gpu.h's empty frame). */
typedef struct BTBHGPUSceneVolumeFrame {
    uint32_t view_mask;
    uint32_t drawn;
    uint32_t culled;
    uint32_t shown;
    bool history_reset;
    bool orthographic;
    bool empty;
} BTBHGPUSceneVolumeFrame;

/* Since 0.19.1: whether any of the window's local volumes can show at a quality (btbh_volume_shows; none at ANALYTIC,
   which draws no local volume), before the views cull them. */
static bool btbh_gpu_scene_volume_list_shows(const BTBHGPUWindow *window, uint8_t quality) {
    if (quality < (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_LOW) {
        return false;
    }
    for (uint32_t index = 0u; index < window->volumes.volume_count; ++index) {
        if (btbh_volume_shows(&window->volume_list[index])) {
            return true;
        }
    }
    return false;
}

/* Each view's records (the window's volumes, culled by its grid, with their froxel boxes) and blocks, from the window's
   setting, the call's lighting (the sun, the sky, the clouds) and each view's (its lamps and point lights, its sun
   map's matrix). */
static void btbh_gpu_scene_pack_volumes(
    BTBHGPUWindow *window,
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneFrameSetup *setup,
    const BTBHGPUSceneView *views,
    const BTBHGPUSceneViewFrame *view_frames,
    uint32_t view_count,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    uint32_t render_width,
    uint32_t render_height,
    BTBHGPUSceneVolumeFrame *frame
) {
    const BTBHGPUSceneVolumes *setting = &window->volumes;
    BTBHGPUSceneVolumeRuntime *volumes = &runtime->volumes;
    SDL_zerop(frame);
    const bool grid = setup->volume_quality >= (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    const bool no_temporal = (setting->flags & BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL) != 0u;
    uint32_t size[3];
    btbh_volume_grid_size(setting, setup->volume_quality, render_width, render_height, size);
    const uint32_t octaves = btbh_volume_octaves(setup->volume_quality);
    float jitter[3] = {0.0f, 0.0f, 0.0f};
    if (!no_temporal) {
        const uint64_t index = (volumes->frame_index % 64u) + 1u;
        jitter[0] = btbh_gpu_scene_volume_halton(index, 2u) - 0.5f;
        jitter[1] = btbh_gpu_scene_volume_halton(index, 3u) - 0.5f;
        jitter[2] = btbh_gpu_scene_volume_halton(index, 5u) - 0.5f;
    }
    BTBHVolumeFieldUniforms fields[BTBH_GPU_SCENE_VOLUME_FIELD_COUNT];
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_VOLUME_FIELD_COUNT; ++index) {
        btbh_volume_pack_field(&setting->fields[index], &fields[index]);
    }
    float sky[3];
    btbh_volume_sky(lighting, sky);
    const float sky_scale = setting->sky_scale > 0.0f ? setting->sky_scale : 1.0f;
    const float local_scale = setting->local_light_scale > 0.0f ? setting->local_light_scale : 1.0f;
    /* (Since 0.20.0 BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL: the global medium's own cap, which the integrate
       pass's variant and the analytic tier take, leaving 1 for the rest; without it maximum_opacity caps
       everything.) */
    const float global_cap = btbh_volume_global_cap(setting);
    const float cap = btbh_volume_opacity_cap(setting);
    const float blend = setting->temporal_blend > 0.0f ? setting->temporal_blend : BTBH_VOLUME_DEFAULT_BLEND;
    /* (Since 0.19.1: the global medium's start and ramp as view depths; both 0 without them.) */
    float haze_start = 0.0f;
    float haze_ramp = 0.0f;
    btbh_volume_haze(setting, &haze_start, &haze_ramp);
    uint8_t drawn_anywhere[BTBH_GPU_SCENE_MAX_VOLUMES];
    SDL_zeroa(drawn_anywhere);
    uint32_t record_cursor = 0u;
    SDL_zeroa(volumes->in_uniforms);
    for (uint32_t view_index = 0u; view_index < view_count && view_index < BTBH_GPU_SCENE_MAX_VIEWS; ++view_index) {
        volumes->record_first[view_index] = record_cursor;
        volumes->record_count[view_index] = 0u;
        const float *view_projection = views[view_index].view_projection;
        float inverse[16];
        if (!btbh_volume_perspective(view_projection) ||
            !btbh_gpu_scene_invert_matrix4(view_projection, inverse)) {
            frame->orthographic = true;
            continue;
        }
        const float near_distance = setting->near_distance > 0.0f
            ? setting->near_distance
            : btbh_volume_camera_near(inverse, view_projection);
        if (!(near_distance > 0.0f) || !(setting->far_distance > near_distance)) {
            continue;
        }
        const float depth[4] = {
            near_distance,
            setting->far_distance,
            btbh_volume_curve(near_distance, setting->far_distance, setting->slice_curve),
            blend,
        };
        frame->view_mask |= 1u << view_index;
        BTBHGPUSceneVolumeView *view = &volumes->views[view_index];
        const BTBHGPUSceneViewFrame *view_frame = &view_frames[view_index];
        const BTBHGPUSceneLighting *view_lighting = view_frame->lighting;
        if (grid) {
            for (uint32_t index = 0u; index < setting->volume_count; ++index) {
                const BTBHGPUSceneVolume *volume = &window->volume_list[index];
                if (!btbh_volume_counts(volume)) {
                    continue;
                }
                uint32_t low = 0u;
                uint32_t high = 0u;
                if (!btbh_volume_box(volume, view_projection, size, depth, &low, &high)) {
                    continue;
                }
                BTBHVolumeRecord *record = &volumes->records[record_cursor];
                btbh_volume_pack_record(volume, record);
                record->info[2] = low;
                record->info[3] = high;
                record_cursor += 1u;
                volumes->record_count[view_index] += 1u;
                drawn_anywhere[index] = 1u;
                frame->shown += btbh_volume_shows(volume) ? 1u : 0u;
            }
            /* The history: the last frame's grid at this size and these slices, unbroken. */
            const bool history_valid =
                !no_temporal &&
                view->history_valid &&
                post->temporal_reset == 0u &&
                (views[view_index].flags & BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET) == 0u &&
                btbh_volume_same_slices(view->previous_depth, depth);
            if (!history_valid) {
                frame->history_reset = true;
            }
            BTBHVolumeFroxelUniforms *u = &volumes->froxel_uniforms[view_index];
            SDL_zerop(u);
            memcpy(u->inverse_view_projection, inverse, sizeof(inverse));
            memcpy(u->view_projection, view_projection, sizeof(u->view_projection));
            memcpy(u->previous_view_projection, history_valid ? view->previous_view_projection : view_projection,
                sizeof(u->previous_view_projection));
            memcpy(u->camera_position, views[view_index].position, sizeof(float) * 3u);
            u->camera_position[3] = history_valid ? 1.0f : 0.0f;
            u->grid[0] = size[0];
            u->grid[1] = size[1];
            u->grid[2] = size[2];
            u->grid[3] = volumes->record_count[view_index];
            u->controls[0] = volumes->record_first[view_index];
            u->controls[1] = octaves;
            /* (The kept visibility's dither, by the frame.) */
            u->controls[3] = (uint32_t)(volumes->frame_index & 0xffffu);
            const bool shadow = lighting->directional_shadow_enabled != 0u && setup->shadow_enabled[0] != 0u &&
                view_frame->sun_map != NULL && view_frame->sun_matrix != NULL;
            u->controls[2] = (no_temporal ? BTBH_VOLUME_CONTROL_NO_TEMPORAL : 0u) |
                ((setting->flags & BTBH_GPU_SCENE_VOLUMES_GLOBAL_UNLIT) != 0u ? BTBH_VOLUME_CONTROL_GLOBAL_UNLIT : 0u) |
                (shadow ? BTBH_VOLUME_CONTROL_SHADOW : 0u) |
                (setup->volume_quality >= (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH ? BTBH_VOLUME_CONTROL_FOUR_TAPS : 0u);
            memcpy(u->depth, depth, sizeof(depth));
            memcpy(u->jitter, jitter, sizeof(jitter));
            memcpy(u->global_albedo_density, setting->global_albedo, sizeof(setting->global_albedo));
            u->global_albedo_density[3] = setting->global_density;
            memcpy(u->global_emission_g, setting->global_emission, sizeof(setting->global_emission));
            u->global_emission_g[3] = setting->global_phase_g;
            u->height[0] = setting->height_density;
            u->height[1] = setting->height_base;
            u->height[2] = setting->height_falloff;
            u->height[3] = haze_start;
            u->scales[3] = haze_ramp;
            u->scales[0] = sky_scale;
            u->scales[1] = local_scale;
            u->scales[2] = SDL_max(lighting->point_light_ceiling, 0.0f);
            memcpy(u->fields, fields, sizeof(fields));
            u->sun_direction_energy[0] = lighting->directional_x;
            u->sun_direction_energy[1] = lighting->directional_y;
            u->sun_direction_energy[2] = lighting->directional_z;
            u->sun_direction_energy[3] = lighting->directional_energy;
            u->sun_color[0] = lighting->directional_red;
            u->sun_color[1] = lighting->directional_green;
            u->sun_color[2] = lighting->directional_blue;
            if (shadow) {
                memcpy(u->sun_shadow_matrix, view_frame->sun_matrix, sizeof(u->sun_shadow_matrix));
                u->shadow_controls[0] = 1.0f / (float)SDL_max(runtime->directional_shadow_width, 1u);
                u->shadow_controls[1] = 1.0f / (float)SDL_max(runtime->directional_shadow_height, 1u);
            }
            u->cloud_controls[0] = lighting->cloud_offset[0];
            u->cloud_controls[1] = lighting->cloud_offset[1];
            u->cloud_controls[2] = lighting->cloud_frequency;
            u->cloud_controls[3] = lighting->cloud_strength;
            u->cloud_shape[0] = lighting->cloud_coverage;
            u->cloud_shape[1] = lighting->cloud_softness;
            u->cloud_shape[2] = lighting->cloud_height;
            memcpy(u->sky, sky, sizeof(sky));
            const uint32_t lamp_count = SDL_min(view_lighting->lamp_count, BTBH_GPU_SCENE_MAX_LAMPS);
            u->lamp_controls[0] = (float)lamp_count;
            u->lamp_controls[1] = view_lighting->lamp_core_radius;
            if (lamp_count > 0u) {
                memcpy(u->lamp_position_reach, view_lighting->lamp_position_reach, sizeof(float) * 4u * lamp_count);
                memcpy(u->lamp_color_energy, view_lighting->lamp_color_energy, sizeof(float) * 4u * lamp_count);
            }
            const uint32_t point_count = SDL_min(view_lighting->point_light_count, (uint32_t)BTBH_GPU_SCENE_POINT_LIGHTS);
            u->point_controls[0] = (float)point_count;
            for (uint32_t light = 0u; light < point_count; ++light) {
                memcpy(u->point_lights[light * 2u], &view_lighting->point_lights[light][0], 4u * sizeof(float));
                memcpy(u->point_lights[light * 2u + 1u], &view_lighting->point_lights[light][4], 4u * sizeof(float));
            }
            BTBHVolumeIntegrateUniforms *integrate = &volumes->integrate_uniforms[view_index];
            SDL_zerop(integrate);
            memcpy(integrate->inverse_view_projection, inverse, sizeof(inverse));
            memcpy(integrate->view_projection, view_projection, sizeof(integrate->view_projection));
            memcpy(integrate->grid, u->grid, sizeof(integrate->grid));
            memcpy(integrate->depth, depth, sizeof(depth));
            if (global_cap > 0.0f) {
                /* (The variant's cap; the pass without it never reads depth.w.) */
                integrate->depth[3] = global_cap;
            }
            BTBHVolumeApplyUniforms *apply = &volumes->apply_uniforms[view_index];
            SDL_zerop(apply);
            memcpy(apply->inverse_view_projection, inverse, sizeof(inverse));
            memcpy(apply->grid, u->grid, sizeof(apply->grid));
            memcpy(apply->depth, depth, sizeof(depth));
            apply->depth[3] = cap;
            apply->controls[0] = setting->reactive_scale;
        } else {
            BTBHVolumeAnalyticUniforms *a = &volumes->analytic_uniforms[view_index];
            SDL_zerop(a);
            memcpy(a->inverse_view_projection, inverse, sizeof(inverse));
            memcpy(a->camera_position, views[view_index].position, sizeof(float) * 3u);
            a->camera_position[3] = cap;
            a->depth[0] = near_distance;
            a->depth[1] = setting->far_distance;
            a->depth[2] = haze_start;
            a->depth[3] = haze_ramp;
            memcpy(a->global_albedo_density, setting->global_albedo, sizeof(setting->global_albedo));
            a->global_albedo_density[3] = setting->global_density;
            memcpy(a->global_emission_g, setting->global_emission, sizeof(setting->global_emission));
            a->global_emission_g[3] = setting->global_phase_g;
            a->height[0] = setting->height_density;
            a->height[1] = setting->height_base;
            a->height[2] = setting->height_falloff;
            a->height[3] = (setting->flags & BTBH_GPU_SCENE_VOLUMES_GLOBAL_UNLIT) != 0u ? 1.0f : 0.0f;
            a->scales[0] = sky_scale;
            a->scales[1] = global_cap;
            memcpy(a->fields, fields, sizeof(fields));
            a->sun_direction_energy[0] = lighting->directional_x;
            a->sun_direction_energy[1] = lighting->directional_y;
            a->sun_direction_energy[2] = lighting->directional_z;
            a->sun_direction_energy[3] = lighting->directional_energy;
            a->sun_color[0] = lighting->directional_red;
            a->sun_color[1] = lighting->directional_green;
            a->sun_color[2] = lighting->directional_blue;
            memcpy(a->sky, sky, sizeof(sky));
            a->controls[0] = octaves;
        }
        /* RFC 0019: the IN_VOLUMES variants' block (its blend set per batch): the mode, the grid's mapping and slices,
           1 / the render size, the cap, and the analytic media (their matrix and camera in every mode). */
        BTBHVolumeInUniforms *in = &volumes->in_uniforms[view_index];
        in->frame[0] = setup->volume_in_mode;
        in->frame[2] = size[2];
        in->grid[0] = depth[0];
        in->grid[1] = depth[1];
        in->grid[2] = depth[2];
        in->pixel[0] = 1.0f / (float)SDL_max(render_width, 1u);
        in->pixel[1] = 1.0f / (float)SDL_max(render_height, 1u);
        in->pixel[2] = cap;
        if (grid) {
            memcpy(in->analytic.inverse_view_projection, inverse, sizeof(inverse));
            memcpy(in->analytic.camera_position, views[view_index].position, sizeof(float) * 3u);
            in->analytic.camera_position[3] = cap;
            in->analytic.depth[0] = near_distance;
            in->analytic.depth[1] = setting->far_distance;
        } else {
            in->analytic = volumes->analytic_uniforms[view_index];
        }
    }
    for (uint32_t index = 0u; index < setting->volume_count; ++index) {
        if (drawn_anywhere[index] != 0u) {
            frame->drawn += 1u;
        } else {
            frame->culled += 1u;
        }
    }
}

/* A field's texture for the passes (its own or the fallback, never read without one). */
static SDL_GPUTexture *btbh_gpu_scene_volume_field_texture(const BTBHGPUSceneVolumeRuntime *volumes,
    const BTBHGPUTexture *texture) {
    return texture != NULL && texture->texture != NULL ? texture->texture : volumes->fallback_field;
}

/* The grids: the records' upload, then per view drawing them the froxel pass and the integrate pass. False, with SDL's
   error set, when a pass failed.
   Since 0.19.1 nothing here is written with cycle true but the records' transfer buffer (one of the ring's, which a
   game's frames in flight never still hold): SDL kept a copy of every grid texture and of the records' buffer per
   frame in flight, made on a grid's next frames and kept (at two in flight, the grid's memory twice over). Without
   cycling SDL orders each write after the reads before it: on Vulkan every storage write begins with the texture's
   (or the buffer's) barrier from its default use, the same as when it cycled, and a compute pass's sampled reads (the
   integrate pass's of scatter and emission, the froxel pass's of the last visibility) are ordered before the next
   frame's writes by the barriers that pass's own writes end with (compute to the vertex and fragment stages, which the
   next write's barrier waits on); on Metal the textures and buffers are hazard-tracked on the one queue. The ping-pong
   history is never read and written by one pass: the froxel pass reads visibility[visibility_index] (or the fallback)
   and writes the other; since 0.20.0 the integrate pass's global-cap variant samples that other one after the froxel
   pass has ended, as it samples scatter and emission. */
static bool btbh_gpu_scene_encode_volume_grids(
    SDL_GPUCommandBuffer *command,
    BTBHGPUWindow *window,
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneViewFrame *view_frames,
    uint32_t view_count,
    uint32_t view_mask
) {
    BTBHGPUSceneVolumeRuntime *volumes = &runtime->volumes;
    SDL_GPUDevice *device = window->device->gpu;
    uint32_t record_total = 0u;
    for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
        if ((view_mask & (1u << view_index)) != 0u) {
            record_total = SDL_max(record_total, volumes->record_first[view_index] + volumes->record_count[view_index]);
        }
    }
    if (record_total > 0u) {
        SDL_GPUTransferBuffer *transfer = volumes->record_transfers[volumes->record_transfer_next];
        volumes->record_transfer_next = (volumes->record_transfer_next + 1u) % BTBH_GPU_SCENE_VOLUME_RECORD_TRANSFERS;
        void *mapped = SDL_MapGPUTransferBuffer(device, transfer, true);
        if (mapped == NULL) {
            return false;
        }
        memcpy(mapped, volumes->records, sizeof(BTBHVolumeRecord) * record_total);
        SDL_UnmapGPUTransferBuffer(device, transfer);
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
        if (copy == NULL) {
            return false;
        }
        SDL_GPUTransferBufferLocation source;
        SDL_zero(source);
        source.transfer_buffer = transfer;
        SDL_GPUBufferRegion destination;
        SDL_zero(destination);
        destination.buffer = volumes->record_buffer;
        destination.size = (uint32_t)(sizeof(BTBHVolumeRecord) * record_total);
        SDL_UploadToGPUBuffer(copy, &source, &destination, false);
        SDL_EndGPUCopyPass(copy);
    }
    const BTBHGPUSceneVolumes *setting = &window->volumes;
    /* (Since 0.20.0: a global medium capping on its own runs both passes' global-cap variants; the integrate pass's
       also samples the visibility the froxel pass just wrote, whose b marks the froxels holding the global medium and g
       then the local volumes' share of the rest's extinction.) */
    const bool global_cap = btbh_volume_global_cap(setting) > 0.0f;
    SDL_GPUComputePipeline *froxel_pipeline =
        global_cap ? volumes->froxel_global_cap_pipeline : volumes->froxel_pipeline;
    SDL_GPUComputePipeline *integrate_pipeline =
        global_cap ? volumes->integrate_global_cap_pipeline : volumes->integrate_pipeline;
    for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
        if ((view_mask & (1u << view_index)) == 0u) {
            continue;
        }
        BTBHGPUSceneVolumeView *view = &volumes->views[view_index];
        const BTBHVolumeFroxelUniforms *u = &volumes->froxel_uniforms[view_index];
        const uint32_t write = 1u - view->visibility_index;
        SDL_InsertGPUDebugLabel(command, view_index == 0u ? "BTBH Volume Froxels" : "BTBH Volume Froxels View 1");
        SDL_GPUStorageTextureReadWriteBinding outputs[3];
        SDL_zeroa(outputs);
        outputs[0].texture = view->scatter;
        outputs[0].cycle = false;
        outputs[1].texture = view->emission;
        outputs[1].cycle = false;
        outputs[2].texture = view->visibility[write];
        outputs[2].cycle = false;
        SDL_GPUComputePass *pass = SDL_BeginGPUComputePass(command, outputs, 3u, NULL, 0u);
        if (pass == NULL) {
            return false;
        }
        SDL_GPUTextureSamplerBinding samplers[6];
        SDL_zeroa(samplers);
        for (uint32_t field = 0u; field < BTBH_GPU_SCENE_VOLUME_FIELD_COUNT; ++field) {
            samplers[field * 2u].texture = btbh_gpu_scene_volume_field_texture(volumes, setting->fields[field].texture);
            samplers[field * 2u].sampler = volumes->linear_sampler;
            samplers[field * 2u + 1u].texture =
                btbh_gpu_scene_volume_field_texture(volumes, setting->fields[field].previous_texture);
            samplers[field * 2u + 1u].sampler = volumes->linear_sampler;
        }
        samplers[4].texture =
            u->camera_position[3] > 0.5f ? view->visibility[view->visibility_index] : volumes->fallback_history;
        samplers[4].sampler = volumes->linear_sampler;
        samplers[5].texture = (u->controls[2] & BTBH_VOLUME_CONTROL_SHADOW) != 0u
            ? view_frames[view_index].sun_map
            : volumes->fallback_shadow;
        samplers[5].sampler = volumes->compare_sampler;
        SDL_BindGPUComputePipeline(pass, froxel_pipeline);
        SDL_BindGPUComputeSamplers(pass, 0u, samplers, 6u);
        SDL_BindGPUComputeStorageBuffers(pass, 0u, &volumes->record_buffer, 1u);
        SDL_PushGPUComputeUniformData(command, 0u, u, (uint32_t)sizeof(*u));
        SDL_DispatchGPUCompute(
            pass,
            (u->grid[0] + BTBH_VOLUME_FROXEL_GROUP - 1u) / BTBH_VOLUME_FROXEL_GROUP,
            (u->grid[1] + BTBH_VOLUME_FROXEL_GROUP - 1u) / BTBH_VOLUME_FROXEL_GROUP,
            (u->grid[2] + BTBH_VOLUME_FROXEL_GROUP - 1u) / BTBH_VOLUME_FROXEL_GROUP
        );
        SDL_EndGPUComputePass(pass);
        SDL_InsertGPUDebugLabel(command, view_index == 0u ? "BTBH Volume Integrate" : "BTBH Volume Integrate View 1");
        SDL_GPUStorageTextureReadWriteBinding integrated[2];
        SDL_zeroa(integrated);
        integrated[0].texture = view->integrated;
        integrated[0].cycle = false;
        integrated[1].texture = view->local;
        integrated[1].cycle = false;
        pass = SDL_BeginGPUComputePass(command, integrated, 2u, NULL, 0u);
        if (pass == NULL) {
            return false;
        }
        SDL_GPUTextureSamplerBinding inputs[3];
        SDL_zeroa(inputs);
        inputs[0].texture = view->scatter;
        inputs[0].sampler = volumes->nearest_sampler;
        inputs[1].texture = view->emission;
        inputs[1].sampler = volumes->nearest_sampler;
        inputs[2].texture = view->visibility[write];
        inputs[2].sampler = volumes->nearest_sampler;
        SDL_BindGPUComputePipeline(pass, integrate_pipeline);
        SDL_BindGPUComputeSamplers(pass, 0u, inputs, global_cap ? 3u : 2u);
        const BTBHVolumeIntegrateUniforms *integrate = &volumes->integrate_uniforms[view_index];
        SDL_PushGPUComputeUniformData(command, 0u, integrate, (uint32_t)sizeof(*integrate));
        SDL_DispatchGPUCompute(
            pass,
            (integrate->grid[0] + BTBH_VOLUME_INTEGRATE_GROUP - 1u) / BTBH_VOLUME_INTEGRATE_GROUP,
            (integrate->grid[1] + BTBH_VOLUME_INTEGRATE_GROUP - 1u) / BTBH_VOLUME_INTEGRATE_GROUP,
            1u
        );
        SDL_EndGPUComputePass(pass);
        volumes->encoded_passes += 2u;
    }
    return true;
}

/* The apply pass over `target` (the opaque picture, before the transparent pass): each view drawing volumes, clipped to
   its half for scene views; FSR 3's reactive mask cleared and written first when `reactive` (the transparent pass then
   loads it). RFC 0019 (0.21.x): `reactive_loaded`, the mask was written before the apply (the BEFORE_VOLUMES batches'
   pass): it is loaded instead of cleared, and the apply's marks join it (both keep the strongest). False, with SDL's
   error set, when the pass failed. */
static bool btbh_gpu_scene_encode_volume_apply(
    SDL_GPUCommandBuffer *command,
    BTBHGPUWindow *window,
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneFrameSetup *setup,
    SDL_GPUTexture *target,
    bool reactive,
    bool reactive_loaded,
    const BTBHGPUSceneViewFrame *view_frames,
    uint32_t view_count,
    uint32_t view_mask
) {
    BTBHGPUSceneVolumeRuntime *volumes = &runtime->volumes;
    const bool grid = setup->volume_quality >= (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    const uint32_t form = setup->views_clipped
        ? (uint32_t)BTBH_GPU_SCENE_VOLUME_APPLY_VIEWS
        : (reactive ? (uint32_t)BTBH_GPU_SCENE_VOLUME_APPLY_REACTIVE : (uint32_t)BTBH_GPU_SCENE_VOLUME_APPLY_PLAIN);
    SDL_GPUGraphicsPipeline *pipeline = grid ? volumes->apply_pipelines[form] : volumes->analytic_pipelines[form];
    SDL_InsertGPUDebugLabel(command, setup->views_clipped ? "BTBH Volume Apply Views" : "BTBH Volume Apply");
    SDL_GPUColorTargetInfo targets[2];
    SDL_zeroa(targets);
    targets[0].texture = target;
    targets[0].load_op = SDL_GPU_LOADOP_LOAD;
    targets[0].store_op = SDL_GPU_STOREOP_STORE;
    targets[1].texture = runtime->reactive_texture;
    targets[1].load_op = reactive_loaded ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
    targets[1].store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(command, targets, reactive ? 2u : 1u, NULL);
    if (pass == NULL) {
        return false;
    }
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    const BTBHGPUSceneVolumes *setting = &window->volumes;
    for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
        if ((view_mask & (1u << view_index)) == 0u) {
            continue;
        }
        SDL_GPUTextureSamplerBinding samplers[5];
        SDL_zeroa(samplers);
        samplers[0].texture = runtime->depth_texture;
        samplers[0].sampler = volumes->nearest_sampler;
        uint32_t sampler_count = 1u;
        if (grid) {
            samplers[1].texture = volumes->views[view_index].integrated;
            samplers[1].sampler = volumes->linear_sampler;
            samplers[2].texture = volumes->views[view_index].local;
            samplers[2].sampler = volumes->linear_sampler;
            sampler_count = reactive ? 3u : 2u;
        } else {
            for (uint32_t field = 0u; field < BTBH_GPU_SCENE_VOLUME_FIELD_COUNT; ++field) {
                samplers[1u + field * 2u].texture =
                    btbh_gpu_scene_volume_field_texture(volumes, setting->fields[field].texture);
                samplers[1u + field * 2u].sampler = volumes->linear_sampler;
                samplers[2u + field * 2u].texture =
                    btbh_gpu_scene_volume_field_texture(volumes, setting->fields[field].previous_texture);
                samplers[2u + field * 2u].sampler = volumes->linear_sampler;
            }
            sampler_count = 5u;
        }
        SDL_BindGPUFragmentSamplers(pass, 0u, samplers, sampler_count);
        /* The pixels this view owns (btbh_volume_owner_keeps): with two views the one whose half's plane gives the pixel
           the larger signed distance, the first on a tie, from both views' planes in view order (so that both draws make
           the same sums and exactly one keeps each pixel, whatever the pair); one view its own half. The hardware clip
           below is widened by a quarter pixel and only bounds the triangle. */
        float owner_first[4] = {0.0f, 0.0f, 0.0f, (float)view_index};
        float owner_second[4] = {0.0f, 0.0f, 0.0f, view_count > 1u ? 1.0f : 0.0f};
        if (setup->views_clipped) {
            SDL_PushGPUVertexUniformData(command, 0u, view_frames[view_index].clip_plane,
                (uint32_t)sizeof(view_frames[view_index].clip_plane));
            owner_first[0] = view_frames[0].uv_plane[1];
            owner_first[1] = view_frames[0].uv_plane[2];
            owner_first[2] = view_frames[0].view->clip[2];
            if (view_count > 1u) {
                owner_second[0] = view_frames[1].uv_plane[1];
                owner_second[1] = view_frames[1].uv_plane[2];
                owner_second[2] = view_frames[1].view->clip[2];
            }
        } else {
            owner_second[3] = 0.0f;
        }
        if (grid) {
            BTBHVolumeApplyUniforms apply = volumes->apply_uniforms[view_index];
            memcpy(apply.owner_first, owner_first, sizeof(owner_first));
            memcpy(apply.owner_second, owner_second, sizeof(owner_second));
            SDL_PushGPUFragmentUniformData(command, 0u, &apply, (uint32_t)sizeof(apply));
        } else {
            BTBHVolumeAnalyticUniforms analytic = volumes->analytic_uniforms[view_index];
            memcpy(analytic.owner_first, owner_first, sizeof(owner_first));
            memcpy(analytic.owner_second, owner_second, sizeof(owner_second));
            SDL_PushGPUFragmentUniformData(command, 0u, &analytic, (uint32_t)sizeof(analytic));
        }
        SDL_DrawGPUPrimitives(pass, 3u, 1u, 0u, 0u);
    }
    SDL_EndGPURenderPass(pass);
    volumes->encoded_passes += 1u;
    return true;
}

/* After a frame of the window's: each view that drew its grid keeps its sun visibility as the next frame's history (the
   camera, the slices); every other view's history is dropped. Since 0.19.1 an empty frame (empty) keeps every view's
   history for the next frame that draws: the visibility doesn't depend on the medium, and nothing wrote the grid, so
   the last visibility, camera and slices are still the last drawn frame's, reprojected by the frame that draws (0.19.0
   ran the grid on such frames and kept it converged). It is dropped past BTBH_GPU_SCENE_VOLUME_EMPTY_HISTORY_FRAMES
   empty frames, and on a camera cut (post->temporal_reset, the view's BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET); the frame
   that draws drops it on its own rules (a new grid, other slices, NO_TEMPORAL, a cut). An empty frame advances the
   jitter's frame count, as 0.19.0's did. */
static void btbh_gpu_scene_finish_volumes(
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneFrameSetup *setup,
    const BTBHGPUSceneView *views,
    uint32_t view_count,
    const BTBHGPUScenePost *post,
    uint32_t view_mask,
    bool empty
) {
    BTBHGPUSceneVolumeRuntime *volumes = &runtime->volumes;
    const bool grid = setup->volumes_active && setup->volume_quality >= (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    for (uint32_t view_index = 0u; view_index < BTBH_GPU_SCENE_MAX_VIEWS; ++view_index) {
        BTBHGPUSceneVolumeView *view = &volumes->views[view_index];
        if (empty) {
            const bool cut = post->temporal_reset != 0u ||
                (view_index < view_count && (views[view_index].flags & BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET) != 0u);
            if (view->history_valid && !cut && view->empty_frames < BTBH_GPU_SCENE_VOLUME_EMPTY_HISTORY_FRAMES) {
                view->empty_frames += 1u;
            } else {
                view->history_valid = false;
            }
            continue;
        }
        if (!grid || (view_mask & (1u << view_index)) == 0u || view->scatter == NULL) {
            view->history_valid = false;
            continue;
        }
        view->visibility_index = 1u - view->visibility_index;
        view->history_valid = true;
        view->empty_frames = 0u;
        memcpy(view->previous_view_projection, views[view_index].view_projection,
            sizeof(view->previous_view_projection));
        memcpy(view->previous_depth, volumes->froxel_uniforms[view_index].depth, sizeof(view->previous_depth));
    }
    if (setup->volumes_active || empty) {
        volumes->frame_index += 1u;
    }
}

static bool btbh_gpu_scene_ensure_frame_targets(
    BTBHGPUWindow *window,
    const BTBHGPUFrameContext *frame_context,
    const BTBHGPUSceneFrameSetup *setup,
    const BTBHGPUScenePost *post,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    uint32_t output_width,
    uint32_t output_height,
    uint32_t *drawable_width_out,
    uint32_t *drawable_height_out,
    bool *scene_distance_ready,
    BTBHGPUSceneReport *report
) {
    int drawable_width_value = (int)output_width;
    int drawable_height_value = (int)output_height;
    if (output_width == 0u) {
        drawable_width_value = (int)frame_context->drawable_width;
        drawable_height_value = (int)frame_context->drawable_height;
    }
    const bool drawable_size_available =
        drawable_width_value > 0 &&
        drawable_height_value > 0;
    const uint32_t drawable_width =
        drawable_size_available
            ? (uint32_t)drawable_width_value
            : 0u;
    const uint32_t drawable_height =
        drawable_size_available
            ? (uint32_t)drawable_height_value
            : 0u;
    *drawable_width_out = drawable_width;
    *drawable_height_out = drawable_height;
    const bool targets_ready =
        drawable_size_available &&
        drawable_width != 0u &&
        drawable_height != 0u &&
        btbh_gpu_scene_ensure_depth(
            window,
            render_width,
            render_height,
            report
        ) &&
        btbh_gpu_scene_ensure_color(
            window,
            render_width,
            render_height,
            report
        ) &&
        /* RFC 0021 phase 2 (since 0.22.0): the SSAO resolve's output, which nothing writes in a frame whose reflections
           are traced at half size without the occlusion (made where the targets made it otherwise). */
        ((setup->ssr_half_active && !setup->ssao_resolve_active) ||
         btbh_gpu_scene_ensure_ssao_resolved(
             window,
             render_width,
             render_height,
             report
         )) &&
        btbh_gpu_scene_ensure_anti_aliasing_targets(
            window,
            render_width,
            render_height,
            setup->anti_aliasing != 0u ||
                post->mirror_horizontal != 0u,
            setup->anti_aliasing >= 1u &&
                setup->anti_aliasing <=
                    BTBH_GPU_SCENE_SMAA_QUALITY_COUNT,
            frame_context->frame_format,
            report
        ) &&
        (!setup->temporal_active ||
         btbh_gpu_scene_ensure_temporal_targets(
             window,
             render_width,
             render_height,
             report
         )) &&
        (setup->upscale_mode == BTBH_GPU_SCENE_UPSCALE_LINEAR ||
         (!setup->temporal_active &&
          render_width == drawable_width &&
          render_height == drawable_height) ||
         (btbh_gpu_scene_ensure_upscale_pipelines(
              window,
              setup->temporal_active
                  ? (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR1
                  : setup->upscale_mode,
              post_vertex_shader_path,
              post_fragment_shader_path,
              shader_format,
              frame_context->frame_format,
              report
          ) &&
          btbh_gpu_scene_ensure_upscaled_color_target(
              window,
              drawable_width,
              drawable_height,
              setup->upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR1 ||
                  setup->temporal_active,
              frame_context->frame_format,
              report
          ))) &&
        (!setup->ssao_resolve_active ||
         btbh_gpu_scene_ensure_ssao_resolve_pipeline(
             window,
             post_vertex_shader_path,
             post_fragment_shader_path,
             shader_format,
              report
          )) &&
        (!setup->hbao_active ||
         (btbh_gpu_scene_ensure_hbao_pipelines(
              window,
              post_vertex_shader_path,
              post_fragment_shader_path,
              shader_format,
              report
          ) &&
          btbh_gpu_scene_ensure_hbao_targets(
              window,
              render_width,
              render_height,
              report
          ))) &&
        /* RFC 0021: the half-size reflections' pipelines and targets. */
        (!setup->ssr_half_active ||
         btbh_gpu_scene_ensure_ssr_half(
             window,
             post_vertex_shader_path,
             post_fragment_shader_path,
             shader_format,
             render_width,
             render_height,
             report
         )) &&
        btbh_gpu_scene_ensure_post_stage_pipelines(
            window,
            post_vertex_shader_path,
            post_fragment_shader_path,
            shader_format,
            frame_context->frame_format,
            report
        ) &&
        (!setup->hdr_composite_active ||
         btbh_gpu_scene_ensure_hdr_composite_pipelines(
             window,
             post_vertex_shader_path,
             post_fragment_shader_path,
             shader_format,
             report
         )) &&
        (!setup->bloom_active ||
         btbh_gpu_scene_ensure_bloom_targets(
             window,
             render_width,
             render_height,
             report
         )) &&
        btbh_gpu_scene_ensure_post_pipeline(
            window,
            post_vertex_shader_path,
            post_fragment_shader_path,
            shader_format,
            frame_context->frame_format,
            report
        ) &&
        /* The refracting batches' copy of the scene. */
        (!setup->refraction_active ||
         btbh_gpu_scene_ensure_refraction_target(
             window,
             render_width,
             render_height,
             report
         )) &&
        /* RFC 0018: the offset field and the distortion's pipelines. */
        (!setup->distortion_active ||
         btbh_gpu_scene_ensure_distortion(
             window,
             setup,
             post_vertex_shader_path,
             post_fragment_shader_path,
             shader_format,
             render_width,
             render_height,
             report
         )) &&
        /* RFC 0019: the volumes' pipelines, grids and buffers. */
        (!setup->volumes_active ||
         btbh_gpu_scene_ensure_volumes(
             window,
             setup,
             post_vertex_shader_path,
             post_fragment_shader_path,
             shader_format,
             render_width,
             render_height,
             report
         ));
    /* Without the distance pass soft particles simply draw unfaded; a missing pass never fails
       the frame. */
    BTBHGPUSceneReport scene_distance_report;
    SDL_zero(scene_distance_report);
    /* Refraction reads the distance too: a displaced sample nearer than the refracting surface (a unit in
       front of it) falls back to the undisplaced one. So do lit particles (RFC 0013): their soft fade, and their fog
       made up for the composite's at the depth behind them. */
    *scene_distance_ready =
        (setup->soft_particles_active || setup->refraction_active || setup->lit_particles_active) &&
        btbh_gpu_scene_ensure_scene_distance_pipeline(
            window,
            post_vertex_shader_path,
            post_fragment_shader_path,
            shader_format,
            &scene_distance_report
        ) &&
        btbh_gpu_scene_ensure_scene_distance_target(
            window,
            render_width,
            render_height,
            &scene_distance_report
        );
    return targets_ready;
}

/* A present's camera arguments as its one view (RFC 0014: the present draws views); false, the view zeroed, when one of
   them is NULL (the present then refuses the call, as before). */
static bool btbh_gpu_scene_camera_view(
    const float view_projection[16],
    const float camera_right[3],
    const float camera_up[3],
    const float camera_position[3],
    BTBHGPUSceneView *view
) {
    SDL_zerop(view);
    if (view_projection == NULL || camera_right == NULL || camera_up == NULL || camera_position == NULL) {
        return false;
    }
    (void)memcpy(view->view_projection, view_projection, sizeof(view->view_projection));
    (void)memcpy(view->right, camera_right, sizeof(view->right));
    (void)memcpy(view->up, camera_up, sizeof(view->up));
    (void)memcpy(view->position, camera_position, sizeof(view->position));
    return true;
}

/* RFC 0017: RCAS's block, with the HDR tail's peak while the frame is HDR. */
static const void *btbh_gpu_scene_rcas_uniforms(
    const BTBHGPUFrameContext *frame_context,
    const BTBHGPUSceneSMAAUniforms *rcas,
    BTBHGPUSceneRCASHDRUniforms *hdr
) {
    if (!frame_context->hdr_active) {
        return rcas;
    }
    (void)memcpy(hdr->metrics, rcas->metrics, sizeof(hdr->metrics));
    return hdr;
}

/* ---- RFC 0019 (0.21.x): the batches drawn before the volumes (BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES) ---- */

/* Whether a frame that draws volumes in the views of view_mask draws a pass of BEFORE_VOLUMES batches before their
   apply: a flagged batch (the presents refused it unless the transparent pass draws it) that the call's visibility and
   one of those views let in. Without one the frame draws its transparent batches as before. */
static bool btbh_gpu_scene_before_volumes_takes_part(
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const uint8_t *scene_visibility,
    const BTBHGPUSceneViewFrame *view_frames,
    uint32_t view_count,
    uint32_t view_mask
) {
    for (uint32_t index = 0u; index < batch_count; ++index) {
        if ((batches[index].flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES) == 0u ||
            (scene_visibility != NULL && scene_visibility[index] == 0u)) {
            continue;
        }
        for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
            if ((view_mask & (1u << view_index)) != 0u &&
                (view_frames[view_index].visibility == NULL || view_frames[view_index].visibility[index] != 0u)) {
                return true;
            }
        }
    }
    return false;
}

/* ---- RFC 0016: the depth prepass (BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS) ---- */

/* Whether a frame draws a depth prepass: a prepassed batch (btbh_gpu_scene_batch_prepassed) that the call's visibility
   and some view's let in. Without one the frame encodes no prepass, and the opaque pass clears the depth as before. */
static bool btbh_gpu_scene_prepass_takes_part(
    const BTBHGPUSceneFrameSetup *setup,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const uint8_t *scene_visibility,
    const BTBHGPUSceneViewFrame *view_frames,
    uint32_t view_count
) {
    if (!setup->prepass) {
        return false;
    }
    for (uint32_t index = 0u; index < batch_count; ++index) {
        if ((batches[index].flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS) == 0u ||
            (scene_visibility != NULL && scene_visibility[index] == 0u)) {
            continue;
        }
        for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
            if (view_frames[view_index].visibility == NULL || view_frames[view_index].visibility[index] != 0u) {
                return true;
            }
        }
    }
    return false;
}

/* One prepassed geometry's draw, the prepass's only draw site (RFC 0016 decision 9: RFC 0011 phase 2's lists will draw
   their groups' indirect commands here, after the run's binds): its vertex and index buffers where the pass hasn't bound
   them, then the draw over the batch's instances, counted in the cost log's prepass. BTBH_GPU_COST_SKIP_MODEL's models
   aren't drawn, as in the other passes. */
static void btbh_gpu_scene_prepass_draw(
    SDL_GPURenderPass *pass,
    const BTBHGPUSceneGeometryBatch *batch,
    uint32_t geometry_index,
    SDL_GPUBuffer **bound_vertex_buffer,
    SDL_GPUBuffer **bound_index_buffer
) {
    const BTBHGPUSceneGeometryDraw geometry = btbh_gpu_scene_geometry_draw(batch, geometry_index);
    if (geometry.vertex_buffer != *bound_vertex_buffer) {
        SDL_GPUBufferBinding vertex_binding;
        SDL_zero(vertex_binding);
        vertex_binding.buffer = geometry.vertex_buffer;
        SDL_BindGPUVertexBuffers(pass, 0u, &vertex_binding, 1u);
        *bound_vertex_buffer = geometry.vertex_buffer;
    }
    const BTBHGPUModel *model = batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL ? batch->model : NULL;
    if (btbh_gpu_cost_skips_model(model)) {
        return;
    }
    const bool indexed = geometry.index_buffer != NULL && geometry.index_count > 0u;
    if (indexed) {
        if (geometry.index_buffer != *bound_index_buffer) {
            SDL_GPUBufferBinding index_binding;
            SDL_zero(index_binding);
            index_binding.buffer = geometry.index_buffer;
            SDL_BindGPUIndexBuffer(pass, &index_binding, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            *bound_index_buffer = geometry.index_buffer;
        }
        SDL_DrawGPUIndexedPrimitives(
            pass,
            geometry.index_count,
            batch->instance_count,
            geometry.first_index,
            geometry.vertex_base,
            batch->first_instance
        );
    } else {
        SDL_DrawGPUPrimitives(
            pass,
            geometry.vertex_count,
            batch->instance_count,
            (uint32_t)geometry.vertex_base,
            batch->first_instance
        );
    }
    btbh_gpu_cost_record_draw(
        BTBH_GPU_COST_PASS_PREPASS,
        indexed ? geometry.index_count : geometry.vertex_count,
        batch->instance_count,
        batch->instance_buffer != NULL,
        model,
        model == NULL ? batch->custom_mesh : NULL
    );
}

/* The depth prepass ("BTBH Scene Depth Prepass"), before the opaque pass: the scene's depth and stencil cleared (to 1
   and 0, stored, cycled, as the opaque pass cleared them before), and each view in turn (its frame block: camera, clip,
   jitter; its visibility; its opaque order when the opaque sort runs, else the batches' order) drawing its prepassed
   batches' geometries with their depth-only pipelines (btbh_gpu_scene_ensure_prepass_pipeline). Each batch pushes the
   vertex block the opaque pass pushes for it (btbh_gpu_scene_frame_uniforms with the view's arguments, then the batch's
   fields), with the material's fields (colour, UV transform, unlit, the UV rect) and the instances' motion at 0, which
   move no vertex; binds its instance buffer (in the motion slot too, unread), and a lifted batch its heightfield and
   lift block. Runs follow btbh_gpu_scene_batch_continues_prepass_run (checked under BTBH_GPU_SCENE_RUNS=verify as the
   "prepass" pass). The pass holds its own slot caches (the lift's block), reset at each view; the opaque pass after it
   resets its own, so nothing it pushes is taken for something else. Adds each view's encode to its view frame and its
   draws to *draw_count. False, with SDL's error set, when the render pass can't begin. */
static bool btbh_gpu_scene_encode_prepass(
    SDL_GPUCommandBuffer *command,
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUSceneFrameSetup *setup,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneView *views,
    BTBHGPUSceneViewFrame *view_frames,
    uint32_t view_count,
    const float previous_world_curvature[4],
    const float temporal_controls[4],
    float temporal_lod_bias,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const uint8_t *scene_visibility,
    bool opaque_sorted,
    SDL_GPUBuffer *transient_instance_buffer,
    const SDL_Rect *render_scissor,
    bool runs_enabled,
    BTBHGPUSceneRunVerify *run_verify,
    BTBHGPUSceneTelemetryReport *telemetry,
    uint32_t *draw_count
) {
    SDL_GPUDepthStencilTargetInfo depth_target;
    SDL_zero(depth_target);
    depth_target.texture = runtime->depth_texture;
    depth_target.clear_depth = 1.0f;
    depth_target.clear_stencil = 0u;
    depth_target.load_op = SDL_GPU_LOADOP_CLEAR;
    depth_target.store_op = SDL_GPU_STOREOP_STORE;
    depth_target.stencil_load_op = SDL_GPU_LOADOP_CLEAR;
    depth_target.stencil_store_op = SDL_GPU_STOREOP_STORE;
    depth_target.cycle = true;
    SDL_InsertGPUDebugLabel(command, "BTBH Scene Depth Prepass");
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(command, NULL, 0u, &depth_target);
    if (pass == NULL) {
        return false;
    }
    if (render_scissor != NULL) {
        /* A target view's rect: the depth is cleared whole, the draws touch the rect alone (as the opaque pass's). */
        SDL_SetGPUScissor(pass, render_scissor);
    }
    btbh_gpu_scene_run_verify_begin_pass(run_verify, "prepass");
    SDL_GPUGraphicsPipeline *bound_pipeline = NULL;
    SDL_GPUBuffer *bound_vertex_buffer = NULL;
    SDL_GPUBuffer *bound_index_buffer = NULL;
    for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
        BTBHGPUSceneViewFrame *const view_frame = &view_frames[view_index];
        const uint64_t view_started_ticks = SDL_GetTicksNS();
        const uint64_t view_waited = btbh_gpu_cost_waited_nanoseconds;
        /* The view's frame block, as the opaque pass fills it (its fragment part is dropped). */
        BTBHGPUSceneUniforms uniforms;
        BTBHGPUSceneFragmentUniforms fragment_uniforms;
        btbh_gpu_scene_frame_uniforms(
            runtime,
            lighting,
            view_frame->lighting,
            post,
            setup,
            view_frame->view_projection,
            views[view_index].right,
            views[view_index].up,
            views[view_index].position,
            view_frame->previous_view_projection,
            previous_world_curvature,
            temporal_controls,
            temporal_lod_bias,
            view_frame->clip_plane,
            view_frame->sun_matrix,
            view_frame->spot_matrix,
            &uniforms,
            &fragment_uniforms
        );
        if (btbh_gpu_scene_prepass_test_clip_offset != 0.0f) {
            /* Test-only (btbh_gpu_scene_set_prepass_test_offset): the prepass's view moved in clip space, as the jitter
               moves it (the matrix is column-major). */
            for (uint32_t column = 0u; column < 4u; ++column) {
                uniforms.view_projection[column * 4u + 0u] +=
                    btbh_gpu_scene_prepass_test_clip_offset * uniforms.view_projection[column * 4u + 3u];
            }
        }
        /* The batch whose state the pass holds in this view, and the lift whose block vertex uniform slot 1 holds. */
        const BTBHGPUSceneGeometryBatch *run_batch = NULL;
        const BTBHGPUSceneHeightLift *pushed_lift = NULL;
        const uint32_t view_batch_count = opaque_sorted ? view_frame->opaque_order_count : batch_count;
        for (uint32_t position = 0u; position < view_batch_count; ++position) {
            const uint32_t batch_index = opaque_sorted ? view_frame->opaque_order[position] : position;
            const BTBHGPUSceneGeometryBatch *batch = &batches[batch_index];
            if (!btbh_gpu_scene_batch_prepassed(setup, batch) ||
                (scene_visibility != NULL && scene_visibility[batch_index] == 0u) ||
                (view_frame->visibility != NULL && view_frame->visibility[batch_index] == 0u)) {
                continue;
            }
            SDL_GPUBuffer *instance_buffer =
                batch->instance_buffer != NULL ? batch->instance_buffer->buffer : transient_instance_buffer;
            const uint32_t geometry_count =
                batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL ? batch->model->primitive_count : 1u;
            for (uint32_t geometry_index = 0u; geometry_index < geometry_count; ++geometry_index) {
                if (!btbh_gpu_scene_batch_uses_geometry(batch, geometry_index)) {
                    continue;
                }
                const bool continues_run =
                    runs_enabled &&
                    run_batch != NULL &&
                    (run_batch == batch || btbh_gpu_scene_batch_continues_prepass_run(run_batch, batch));
                const bool run_check = continues_run && run_verify != NULL;
                if (continues_run) {
                    telemetry->prepass_run_draw_count += 1u;
                }
                if (!continues_run || run_check) {
                    btbh_gpu_scene_run_verify_draw(run_verify, batch_index, run_check);
                    /* The opaque pass's vertex block for the batch, but for what moves no vertex. */
                    SDL_zeroa(uniforms.material_color);
                    SDL_zeroa(uniforms.uv_transform);
                    uniforms.bone_offset = 0u;
                    uniforms.previous_bone_offset = 0u;
                    uniforms.billboard_mode = (uint32_t)batch->billboard_mode;
                    uniforms.instance_uv_rect = 0u;
                    uniforms.unlit_enabled = 0u;
                    uniforms.surface_variant = (uint32_t)batch->surface_variant;
                    uniforms.surface_controls[0] = batch->surface_time;
                    (void)memcpy(uniforms.surface_parameters0, batch->surface_parameters0,
                        sizeof(uniforms.surface_parameters0));
                    (void)memcpy(uniforms.surface_parameters1, batch->surface_parameters1,
                        sizeof(uniforms.surface_parameters1));
                    uniforms.temporal_controls[2] = 0.0f;
                    btbh_gpu_scene_run_push_vertex_uniforms(
                        run_verify,
                        command,
                        0u,
                        &uniforms,
                        (uint32_t)sizeof(uniforms),
                        &btbh_gpu_scene_run_vertex_layout
                    );
                    SDL_GPUGraphicsPipeline *pipeline = runtime->prepass_pipelines->pipelines
                        [btbh_gpu_scene_prepass_kind(batch)][(uint32_t)batch->cull_mode];
                    if (run_check) {
                        btbh_gpu_scene_run_verify_pipeline(run_verify, pipeline, bound_pipeline);
                    } else if (pipeline != bound_pipeline) {
                        SDL_BindGPUGraphicsPipeline(pass, pipeline);
                        bound_pipeline = pipeline;
                    }
                    SDL_GPUBuffer *storage_buffers[2] = { instance_buffer, instance_buffer };
                    btbh_gpu_scene_run_bind_vertex_storage_buffers(run_verify, pass, storage_buffers, 2u);
                    if (btbh_gpu_height_lift_active(batch)) {
                        /* RFC 0012: the lifted vertex shader's heightfield and block, as the opaque pass binds them. */
                        const BTBHGPUTexture *field = batch->height_lift->heightfield;
                        SDL_GPUTextureSamplerBinding field_binding;
                        SDL_zero(field_binding);
                        field_binding.texture = field->texture;
                        field_binding.sampler = field->sampler;
                        btbh_gpu_scene_run_bind_vertex_samplers(run_verify, pass, &field_binding, 1u);
                        if (batch->height_lift != pushed_lift) {
                            BTBHGPUHeightLiftUniforms lift_uniforms;
                            btbh_gpu_height_lift_pack(batch->height_lift, field->width, field->height, &lift_uniforms);
                            btbh_gpu_scene_run_push_vertex_uniforms(
                                run_verify,
                                command,
                                1u,
                                &lift_uniforms,
                                (uint32_t)sizeof(lift_uniforms),
                                &btbh_gpu_scene_run_lift_layout
                            );
                            if (!run_check) {
                                pushed_lift = batch->height_lift;
                            }
                        }
                    }
                    if (run_check) {
                        run_verify->checking = false;
                    } else {
                        run_batch = batch;
                    }
                }
                btbh_gpu_scene_prepass_draw(pass, batch, geometry_index, &bound_vertex_buffer, &bound_index_buffer);
                *draw_count += 1u;
            }
        }
        view_frame->encode_nanoseconds += btbh_gpu_cost_less_waits(view_started_ticks, view_waited);
    }
    SDL_EndGPURenderPass(pass);
    return true;
}

static BTBHGPUResult btbh_gpu_window_scene_present_instances_internal(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    /* The cameras (RFC 0014, since 0.16.0): one view for the present and a render into a target, built from its camera
       arguments (NULL when one of them was NULL, which is refused as before); up to BTBH_GPU_SCENE_MAX_VIEWS for
       btbh_gpu_window_scene_present_views (views_call: its views are refused as that call refuses them, and
       view_reports, when not NULL, takes view_count entries). */
    const BTBHGPUSceneView *views,
    uint32_t view_count,
    bool views_call,
    BTBHGPUSceneViewReport *view_reports,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const float *instances,
    uint32_t transient_instance_count,
    uint32_t logical_instance_count,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *scene_visibility,
    const uint8_t *directional_shadow_visibility,
    uint32_t batch_count,
    uint8_t clear_red,
    uint8_t clear_green,
    uint8_t clear_blue,
    uint8_t clear_alpha,
    /* The size the finished scene is upscaled (or not) to: the window's drawable size when zero,
       else a render target's (btbh_gpu_window_scene_render_to_target, never temporal). */
    uint32_t output_width,
    uint32_t output_height,
    /* A target view's rect (since 0.15.0): the part of a render target the scene shades. NULL for the window's frame
       and every other present: every pixel. */
    const BTBHGPUSceneScissor *scissor,
    /* What the frame reads from the window (RFC 0015 phase 1a, since 0.16.1): filled by the call, so the present queries
       neither the window nor its swapchain. */
    const BTBHGPUFrameContext *frame_context,
    BTBHGPUSceneReport *report
) {
    if (report == NULL) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    (void)memset(report, 0, sizeof(*report));
    if (window != NULL) {
        (void)memset(
            &window->scene_telemetry,
            0,
            sizeof(window->scene_telemetry)
        );
    }
    const uint64_t prepare_started_ticks = SDL_GetTicksNS();
    const bool detailed_prepare_telemetry =
        window != NULL && window->frame_telemetry_enabled;
    const BTBHGPUSceneRunsMode runs_mode = btbh_gpu_scene_runs_mode();
    const bool runs_enabled = runs_mode != BTBH_GPU_SCENE_RUNS_OFF;
    if (window != NULL &&
        (window->pending_scene_ready ||
         window->pending_command != NULL)) {
        if (window->pending_command != NULL) {
            (void)btbh_gpu_window_finish_pending_frame(window, false);
        } else {
            window->pending_scene_ready = false;
        }
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "GPU scene frame was not finalized by Canvas2D"
        );
        return report->result;
    }
    if (views_call) {
        if (view_reports != NULL && view_count >= 1u && view_count <= BTBH_GPU_SCENE_MAX_VIEWS) {
            (void)memset(view_reports, 0, sizeof(*view_reports) * view_count);
        }
        if (!btbh_gpu_scene_views_valid(views, view_count, batches != NULL ? batch_count : 0u, report)) {
            return report->result;
        }
    }
    if (window == NULL ||
        window->window == NULL ||
        window->device == NULL ||
        window->device->gpu == NULL ||
        !window->claimed ||
        vertex_shader_path == NULL ||
        animated_vertex_shader_path == NULL ||
        fast_shadow_vertex_shader_path == NULL ||
        fast_shadow_fragment_shader_path == NULL ||
        shadow_vertex_shader_path == NULL ||
        animated_shadow_vertex_shader_path == NULL ||
        shadow_fragment_shader_path == NULL ||
        fragment_shader_path == NULL ||
        unshadowed_fragment_shader_path == NULL ||
        post_vertex_shader_path == NULL ||
        post_fragment_shader_path == NULL ||
        render_width == 0u ||
        render_height == 0u ||
        views == NULL ||
        view_count == 0u ||
        !isfinite(views[0].position[0]) ||
        !isfinite(views[0].position[1]) ||
        !isfinite(views[0].position[2]) ||
        !btbh_gpu_scene_lighting_valid(lighting) ||
        !btbh_gpu_scene_post_valid(post) ||
        (instances == NULL && transient_instance_count > 0u) ||
        (post != NULL &&
         post->temporal_instance_motions != NULL &&
         post->temporal_instance_motion_count != transient_instance_count) ||
        logical_instance_count == 0u ||
        batches == NULL ||
        batch_count == 0u ||
        btbh_gpu_scene_shader_format(shader_format) ==
            SDL_GPU_SHADERFORMAT_INVALID ||
        (uint64_t)transient_instance_count *
            BTBH_GPU_SCENE_INSTANCE_FLOATS * sizeof(float) > UINT32_MAX ||
        !btbh_gpu_scene_validate_batches(
            window,
            transient_instance_count,
            batches,
            scene_visibility,
            directional_shadow_visibility,
            batch_count,
            true
        )) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "Invalid GPU model instance scene submission"
        );
        return report->result;
    }
    if (!btbh_gpu_scene_validate_world_details(window, batches, directional_shadow_visibility, views, view_count,
            batch_count, report) ||
        !btbh_gpu_scene_lean_post_valid(post, report)) {
        return report->result;
    }
    /* View 0's camera (the present's own); RFC 0014: a clipped frame (two views, or one clipped) draws each view clipped
       to its half, with neither the radiance cascades nor FSR 3. */
    const float *requested_view_projection = views[0].view_projection;
    const float *camera_right = views[0].right;
    const float *camera_up = views[0].up;
    const bool views_clipped = btbh_gpu_scene_views_clipped(views, view_count);
    /* The scene renders with this view-projection: the requested one, plus a sub-pixel jitter
       while the temporal upscaler runs. */
    float view_projection[16];
    (void)memcpy(
        view_projection,
        requested_view_projection,
        sizeof(view_projection)
    );
    float inverse_view_projection[16];
    const float projection_scale_y = sqrtf(
        view_projection[1] * view_projection[1] +
        view_projection[5] * view_projection[5] +
        view_projection[9] * view_projection[9]
    );
    if (!btbh_gpu_scene_invert_matrix4(
            view_projection,
            inverse_view_projection
        ) ||
        !isfinite(projection_scale_y) ||
        projection_scale_y <= 0.0f) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "GPU scene view-projection matrix is not invertible"
        );
        return report->result;
    }
    /* RFC 0018: the window's frame takes the distortion sources set for it, drawn or not; a render into a target leaves
       them for the frame. */
    const bool distortion_taken = output_width == 0u && window->distortion_pending;
    if (output_width == 0u) {
        window->distortion_pending = false;
    }
    window->radiance_cascades_telemetry_enabled =
        post->radiance_cascades.tier == BTBH_GPU_SCENE_RC_AUTO && !views_clipped;
    BTBHGPUSceneFrameSetup setup;
    /* (The lazy creation log: what the present makes in the steps it shares with the prewarm, a prewarm makes.) */
    btbh_gpu_lazy_creation_prewarm_step(true);
    const bool frame_prepared = btbh_gpu_scene_prepare_frame(
            window,
            frame_context,
            fast_shadow_vertex_shader_path,
            fast_shadow_fragment_shader_path,
            shadow_vertex_shader_path,
            animated_shadow_vertex_shader_path,
            shadow_fragment_shader_path,
            fragment_shader_path,
            post_vertex_shader_path,
            post_fragment_shader_path,
            shader_format,
            render_width,
            render_height,
            output_width,
            views_clipped,
            lighting,
            post,
            batches,
            scene_visibility,
            batch_count,
            false,
            btbh_gpu_scene_lean_spot_share(lighting, views, view_count),
            &setup,
            report
        );
    btbh_gpu_lazy_creation_prewarm_step(false);
    if (!frame_prepared) {
        return report->result;
    }
    /* (RFC 0022: the cost log's tier=lean, for a render into a target's own line; the window's frame notes it once
       the frame is committed, below.) */
    if (output_width != 0u) {
        btbh_gpu_cost_note_lean_tier(false, setup.lean_set != (uint8_t)BTBH_GPU_SCENE_LEAN_OFF);
    }
    setup.volume_view_count = view_count;
    BTBHGPUSceneTelemetryReport *telemetry =
        &window->scene_telemetry;
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    /* BTBH_GPU_SCENE_RUNS=verify (since 0.13.0): NULL unless the mode is on. */
    BTBHGPUSceneRunVerify *const run_verify =
        btbh_gpu_scene_run_verify_prepare(window, runtime, telemetry, runs_mode);
    const bool radiance_cascades_active = setup.radiance_cascades_active;
    const bool radiance_cascades_fallback_debug =
        setup.radiance_cascades_fallback_debug;
    const bool temporal_active = setup.temporal_active;
    const int temporal_window_width = setup.temporal_window_width;
    const uint8_t upscale_mode = setup.upscale_mode;
    const uint8_t anti_aliasing = setup.anti_aliasing;
    const bool ambient_occlusion_active = setup.ambient_occlusion_active;
    const bool hbao_active = setup.hbao_active;
    const bool ssr_active = setup.ssr_active;
    const bool ssr_half_active = setup.ssr_half_active;
    const bool ssao_resolve_active = setup.ssao_resolve_active;
    const bool bloom_active = setup.bloom_active;
    const bool hdr_composite_active = setup.hdr_composite_active;
    const bool refraction_active = setup.refraction_active;
    const bool auxiliary_geometry_outputs = setup.auxiliary_geometry_outputs;
    const uint32_t *shadow_enabled = setup.shadow_enabled;
    const bool omni_shadows_active = setup.omni_shadows_active;
    const bool shadows_active = setup.shadows_active;
    const bool scene_ambient_targets = setup.scene_ambient_targets;
    const bool scene_contact_targets = setup.scene_contact_targets;
    /* KEEP_HBAO's contact part lays the HBAO over the opaque scene before the cascades compose it with their bounce
       light; its debug view (the occlusion alone, in grey) stays after them, as without the flag. */
    const bool hbao_before_cascades = scene_contact_targets && post->ssao_debug_view == 0u;
    const bool cascades_fast_unlit = setup.cascades_fast_unlit;
    const bool ssr_surface_reflectivity = setup.ssr_surface_reflectivity;
    if (!runtime->temporal_debug_view_read) {
        /* BTBH_DEBUG_MOTION_VECTORS=1 shows the upscaler's inputs, =2 the motion vectors' reprojection
           error; BTBH_FSR3_DEBUG_VIEW=1 AMD's view. */
        const char *motion_view = SDL_getenv("BTBH_DEBUG_MOTION_VECTORS");
        const char *upscaler_view = SDL_getenv("BTBH_FSR3_DEBUG_VIEW");
        runtime->temporal_debug_view =
            motion_view != NULL && motion_view[0] == '1'
                ? BTBH_GPU_FSR3_DEBUG_MOTION_VECTORS
                : (motion_view != NULL && motion_view[0] == '2'
                    ? BTBH_GPU_FSR3_DEBUG_MOTION_ERROR
                    : (upscaler_view != NULL && upscaler_view[0] == '1'
                        ? BTBH_GPU_FSR3_DEBUG_UPSCALER
                        : BTBH_GPU_FSR3_DEBUG_NONE));
        /* BTBH_FSR3_JITTER=off renders without the sub-pixel jitter (to read the motion-error view). */
        const char *jitter_mode = SDL_getenv("BTBH_FSR3_JITTER");
        runtime->temporal_jitter_disabled =
            jitter_mode != NULL && strcmp(jitter_mode, "off") == 0;
        /* BTBH_FSR3_MIP_BIAS=<bias> or =off fixes the texture LOD bias (A/B captures). */
        const char *lod_bias = SDL_getenv("BTBH_FSR3_MIP_BIAS");
        runtime->temporal_lod_bias_overridden = false;
        if (lod_bias != NULL && strcmp(lod_bias, "off") == 0) {
            runtime->temporal_lod_bias_overridden = true;
            runtime->temporal_lod_bias_override = 0.0f;
        } else if (lod_bias != NULL && lod_bias[0] != '\0') {
            char *end = NULL;
            const float value = strtof(lod_bias, &end);
            if (end != lod_bias && isfinite(value)) {
                runtime->temporal_lod_bias_overridden = true;
                runtime->temporal_lod_bias_override = value;
            }
        }
        runtime->temporal_debug_view_read = true;
    }
    /* Under FSR 3 the material textures and the procedural surface detail pick their detail for the
       output size, not the render size (AMD's guide: log2(render width / display width) - 1, so -1 at
       a render scale of 1 and -2 at 50 %): the upscaler accumulates the jittered frames into that
       detail, which a render-size LOD had already blurred away (paving faded at 50 %). */
    float temporal_lod_bias = 0.0f;
    if (temporal_active) {
        temporal_lod_bias = runtime->temporal_lod_bias_overridden
            ? runtime->temporal_lod_bias_override
            : log2f((float)render_width / (float)temporal_window_width) - 1.0f;
        temporal_lod_bias = fmaxf(-4.0f, fminf(0.0f, temporal_lod_bias));
    }
    const bool temporal_motion_ready =
        temporal_active &&
        post->temporal_instance_motions != NULL &&
        transient_instance_count > 0u;
    float temporal_controls[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float previous_view_projection[16];
    (void)memcpy(
        previous_view_projection,
        requested_view_projection,
        sizeof(previous_view_projection)
    );
    float previous_world_curvature[4];
    (void)memcpy(
        previous_world_curvature,
        post->world_curvature,
        sizeof(previous_world_curvature)
    );
    if (temporal_active) {
        const bool temporal_reset =
            post->temporal_reset != 0u ||
            !runtime->temporal_previous_valid;
        if (temporal_reset) {
            btbh_gpu_fsr3_invalidate_history(&runtime->fsr3);
        } else {
            (void)memcpy(
                previous_view_projection,
                runtime->temporal_previous_view_projection,
                sizeof(previous_view_projection)
            );
            (void)memcpy(
                previous_world_curvature,
                runtime->temporal_previous_world_curvature,
                sizeof(previous_world_curvature)
            );
        }
        float jitter_x = 0.0f;
        float jitter_y = 0.0f;
        btbh_gpu_fsr3_next_jitter(
            &runtime->fsr3,
            render_width,
            (uint32_t)temporal_window_width,
            &jitter_x,
            &jitter_y
        );
        if (runtime->temporal_jitter_disabled) {
            jitter_x = 0.0f;
            jitter_y = 0.0f;
            runtime->fsr3.jitter_x = 0.0f;
            runtime->fsr3.jitter_y = 0.0f;
        }
        /* AMD's convention: the jitter is in render pixels (y down), the projection moves by
           (2 x / width, -2 y / height) in clip space. */
        temporal_controls[0] = 2.0f * jitter_x / (float)render_width;
        temporal_controls[1] = -2.0f * jitter_y / (float)render_height;
        temporal_controls[3] = 1.0f;
        for (uint32_t column = 0u; column < 4u; ++column) {
            view_projection[column * 4u + 0u] +=
                temporal_controls[0] * view_projection[column * 4u + 3u];
            view_projection[column * 4u + 1u] +=
                temporal_controls[1] * view_projection[column * 4u + 3u];
        }
        if (!btbh_gpu_scene_invert_matrix4(
                view_projection,
                inverse_view_projection
            )) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_INVALID_ARGUMENT,
                "GPU scene jittered view-projection matrix is not invertible"
            );
            return report->result;
        }
    }
    /* RFC 0014: each view as the passes draw it. View 0 is the camera above; another view's matrices were checked with
       the views (a clipped frame is never temporal: no jitter, no previous matrix of its own). */
    BTBHGPUSceneViewFrame view_frames[BTBH_GPU_SCENE_MAX_VIEWS];
    SDL_zeroa(view_frames);
    for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
        BTBHGPUSceneViewFrame *frame = &view_frames[view_index];
        frame->view = &views[view_index];
        frame->lighting = views[view_index].lighting != NULL ? views[view_index].lighting : lighting;
        frame->visibility = views[view_index].visibility;
        frame->order_visibility = scene_visibility;
        if (view_index == 0u) {
            (void)memcpy(frame->view_projection, view_projection, sizeof(frame->view_projection));
            (void)memcpy(frame->inverse_view_projection, inverse_view_projection, sizeof(frame->inverse_view_projection));
            frame->projection_scale_y = projection_scale_y;
            (void)memcpy(
                frame->previous_view_projection,
                previous_view_projection,
                sizeof(frame->previous_view_projection)
            );
        } else {
            const float *matrix = views[view_index].view_projection;
            (void)memcpy(frame->view_projection, matrix, sizeof(frame->view_projection));
            (void)btbh_gpu_scene_invert_matrix4(frame->view_projection, frame->inverse_view_projection);
            frame->projection_scale_y = sqrtf(matrix[1] * matrix[1] + matrix[5] * matrix[5] + matrix[9] * matrix[9]);
            (void)memcpy(frame->previous_view_projection, matrix, sizeof(frame->previous_view_projection));
        }
    }
    /* RFC 0018: each view's distortion records (culled by its frustum, clamped), where the post asks for them; the frame
       runs the distortion only when it draws a source. */
    uint32_t distortion_drawn = 0u;
    if (setup.distortion_active) {
        distortion_drawn = distortion_taken
            ? btbh_gpu_scene_pack_distortion(window, runtime, view_frames, view_count, frame_context->drawable_width,
                frame_context->drawable_height, render_width, render_height)
            : 0u;
        setup.distortion_active = distortion_drawn > 0u;
    }
    const bool distortion_active = setup.distortion_active;

    uint32_t *bone_offsets = NULL;
    uint32_t prepared_geometry_count = 0u;
    float *bone_matrices = NULL;
    uint32_t bone_count = 0u;
    const uint64_t bones_started_ticks = detailed_prepare_telemetry
        ? SDL_GetTicksNS()
        : 0u;
    if (detailed_prepare_telemetry) {
        telemetry->cpu_prepare_setup_milliseconds =
            (double)(bones_started_ticks - prepare_started_ticks) /
            1000000.0;
    }
    if (!temporal_active ||
        post->temporal_reset != 0u ||
        !runtime->temporal_previous_valid) {
        runtime->temporal_palette_count = 0u;
    }
    if (
        !btbh_gpu_scene_prepare_bones(
            batches,
            batch_count,
            &bone_offsets,
            &prepared_geometry_count,
            &bone_matrices,
            &bone_count,
            detailed_prepare_telemetry,
            telemetry,
            temporal_active ? runtime : NULL,
            window != NULL ? &window->bone_palette_cache : NULL
        ) ||
        bone_count > UINT32_MAX / (sizeof(float) * 16u) ||
        !btbh_gpu_scene_prepare_dig_bindings(window, runtime, batches, batch_count)
    ) {
        free(bone_matrices);
        free(bone_offsets);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "Could not prepare GPU animation pose"
        );
        return report->result;
    }
    /* (RFC 0022: a lean frame reads its lean file, not the scene shaders.) */
    if ((setup.lean_set != (uint8_t)BTBH_GPU_SCENE_LEAN_OFF
            ? !btbh_gpu_scene_check_lean_shader(
                runtime,
                batches,
                batch_count,
                fragment_shader_path,
                post_vertex_shader_path,
                shader_format,
                setup.lean_set,
                window->device->lean_detail_texture != NULL,
                report
            )
            : !btbh_gpu_scene_check_scene_shader(
                runtime,
                batches,
                batch_count,
                fragment_shader_path,
                unshadowed_fragment_shader_path,
                shader_format,
                setup.shadows_active,
                setup.omni_shadows_active,
                setup.radiance_cascades_active,
                report
            )) ||
        !btbh_gpu_scene_check_rc_shader(
            runtime,
            post,
            post_fragment_shader_path,
            shader_format,
            setup.radiance_cascades_active,
            report
        ) ||
        !btbh_gpu_scene_check_uv_rect_shaders(
            runtime,
            batches,
            batch_count,
            vertex_shader_path,
            post_vertex_shader_path,
            shader_format,
            setup.radiance_cascades_active,
            report
        ) ||
        !btbh_gpu_scene_check_particle_shadow_shaders(
            runtime,
            batches,
            batch_count,
            fragment_shader_path,
            unshadowed_fragment_shader_path,
            shader_format,
            setup.particle_shadow_active,
            setup.particle_shadow,
            setup.shadows_active,
            setup.omni_shadows_active,
            setup.radiance_cascades_active,
            setup.lean_set != (uint8_t)BTBH_GPU_SCENE_LEAN_OFF,
            report
        ) ||
        (setup.lean_set == (uint8_t)BTBH_GPU_SCENE_LEAN_OFF &&
         !btbh_gpu_scene_check_cover_shaders(
            runtime,
            setup.cover,
            batches,
            batch_count,
            false,
            fragment_shader_path,
            unshadowed_fragment_shader_path,
            shader_format,
            setup.shadows_active,
            setup.omni_shadows_active,
            setup.radiance_cascades_active,
            report
        )) ||
        (views_clipped &&
         !btbh_gpu_scene_check_view_shaders(
            runtime,
            batches,
            batch_count,
            bone_offsets,
            vertex_shader_path,
            animated_vertex_shader_path,
            post_vertex_shader_path,
            shader_format,
            report
        ))) {
        free(bone_matrices);
        free(bone_offsets);
        return report->result;
    }
    const uint64_t bones_finished_ticks = detailed_prepare_telemetry
        ? SDL_GetTicksNS()
        : 0u;
    if (detailed_prepare_telemetry) {
        telemetry->cpu_prepare_bones_milliseconds =
            (double)(bones_finished_ticks - bones_started_ticks) /
            1000000.0;
    }
    /* BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK(_LESS_EQUAL): the opaque pass draws in this order. The bone offsets
       stay laid out as the batches were given, so it also notes where each batch's geometries start among them. */
    const bool opaque_sorted =
        post->opaque_sort != BTBH_GPU_SCENE_OPAQUE_SORT_SUBMITTED;
    /* RFC 0014: each view sorts its own batches (the call's visibility and its own), by its own camera. */
    const bool view_orders = opaque_sorted && (view_count > 1u || views[0].visibility != NULL);
    if (opaque_sorted &&
        (!btbh_gpu_scene_ensure_opaque_order(runtime, batch_count) ||
         (view_orders && !btbh_gpu_scene_ensure_view_order(runtime, batch_count)))) {
        free(bone_matrices);
        free(bone_offsets);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_PLATFORM_FAILURE,
            "Could not allocate the GPU scene's opaque order"
        );
        return report->result;
    }
    for (uint32_t view_index = 0u; opaque_sorted && view_index < view_count; ++view_index) {
        BTBHGPUSceneViewFrame *frame = &view_frames[view_index];
        const uint64_t order_started_ticks = SDL_GetTicksNS();
        const uint8_t *view_visibility = views[view_index].visibility;
        if (view_visibility != NULL && scene_visibility == NULL) {
            frame->order_visibility = view_visibility;
        } else if (view_visibility != NULL) {
            uint8_t *combined = runtime->view_visibility + (size_t)view_index * runtime->view_order_capacity;
            for (uint32_t batch_index = 0u; batch_index < batch_count; ++batch_index) {
                combined[batch_index] =
                    scene_visibility[batch_index] != 0u && view_visibility[batch_index] != 0u ? 1u : 0u;
            }
            frame->order_visibility = combined;
        }
        frame->opaque_order = view_index == 0u ? runtime->opaque_order : runtime->view_opaque_order;
        frame->opaque_order_count = btbh_gpu_scene_opaque_order(
            batches,
            frame->order_visibility,
            batch_count,
            instances,
            views[view_index].view_projection,
            post->opaque_sort == BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK_LESS_EQUAL,
            frame->opaque_order,
            runtime->opaque_order_keys
        );
        frame->order_milliseconds = (double)(SDL_GetTicksNS() - order_started_ticks) / 1000000.0;
    }
    btbh_gpu_lazy_creation_prewarm_step(true);
    const bool pipelines_ready = btbh_gpu_scene_ensure_model_pipelines(
            window,
            vertex_shader_path,
            animated_vertex_shader_path,
            fast_shadow_fragment_shader_path,
            fragment_shader_path,
            unshadowed_fragment_shader_path,
            post_vertex_shader_path,
            shader_format,
            &setup,
            batches,
            batch_count,
            bone_offsets,
            prepared_geometry_count,
            opaque_sorted ? runtime->opaque_geometry_base : NULL,
            false,
            report
        );
    btbh_gpu_lazy_creation_prewarm_step(false);
    if (!pipelines_ready) {
        free(bone_matrices);
        free(bone_offsets);
        return report->result;
    }
    /* RFC 0014: which maps a second view has of its own, and for a clipped frame its screen-space passes' pipelines and
       those maps (made where missing). */
    bool own_sun = false;
    bool own_spot = false;
    btbh_gpu_scene_view_own_maps(views, view_count, lighting, setup.shadow_enabled, &own_sun, &own_spot);
    bool view_distance_ready = false;
    if (views_clipped) {
        btbh_gpu_lazy_creation_prewarm_step(true);
        const bool views_ready =
            btbh_gpu_scene_ensure_view_pipelines(
                window,
                &setup,
                post_vertex_shader_path,
                post_fragment_shader_path,
                shader_format,
                &view_distance_ready,
                report
            ) &&
            btbh_gpu_scene_ensure_view_shadow_maps(
                window,
                own_sun,
                own_spot,
                setup.particle_shadow_active,
                setup.particle_shadow,
                report
            );
        btbh_gpu_lazy_creation_prewarm_step(false);
        if (!views_ready) {
            free(bone_matrices);
            free(bone_offsets);
            return report->result;
        }
    }
    const uint64_t pipelines_finished_ticks = detailed_prepare_telemetry
        ? SDL_GetTicksNS()
        : 0u;
    if (detailed_prepare_telemetry) {
        telemetry->cpu_prepare_pipelines_milliseconds =
            (double)(
                pipelines_finished_ticks - bones_finished_ticks
            ) /
            1000000.0;
    }

    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t instance_bytes =
        transient_instance_count *
        BTBH_GPU_SCENE_INSTANCE_FLOATS *
        (uint32_t)sizeof(float);
    const uint32_t bone_bytes =
        bone_count * (uint32_t)(sizeof(float) * 16u);
    if (bone_bytes > UINT32_MAX - instance_bytes) {
        free(bone_matrices);
        free(bone_offsets);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "GPU scene upload exceeds buffer limits"
        );
        return report->result;
    }
    const uint32_t motion_bytes = temporal_motion_ready
        ? transient_instance_count * 4u * (uint32_t)sizeof(float)
        : 0u;
    if (motion_bytes > UINT32_MAX - instance_bytes - bone_bytes) {
        free(bone_matrices);
        free(bone_offsets);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "GPU scene upload exceeds buffer limits"
        );
        return report->result;
    }
    /* The window's upload queue (since 0.11.0: BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED, BTBH_GPU_INSTANCE_BUFFER_UPLOAD_QUEUED)
       goes in the same transfer, after the instances, bones and motions (at a multiple of 16), and in the same copy
       pass. Without any, the transfer is as before. */
    const uint32_t mesh_queue_bytes = btbh_gpu_upload_queue_size(window);
    const uint32_t scene_upload_bytes = instance_bytes + bone_bytes + motion_bytes;
    const uint32_t mesh_queue_offset = mesh_queue_bytes > 0u
        ? (scene_upload_bytes + 15u) & ~15u
        : scene_upload_bytes;
    if (mesh_queue_bytes > 0u &&
        (scene_upload_bytes > UINT32_MAX - 15u || mesh_queue_bytes > UINT32_MAX - mesh_queue_offset)) {
        free(bone_matrices);
        free(bone_offsets);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "GPU scene upload exceeds buffer limits"
        );
        return report->result;
    }
    const uint32_t transfer_bytes = mesh_queue_bytes > 0u
        ? mesh_queue_offset + mesh_queue_bytes
        : scene_upload_bytes;
    if (!btbh_gpu_scene_ensure_upload_buffers(
            window,
            instance_bytes,
            bone_bytes,
            transfer_bytes
        ) ||
        !btbh_gpu_scene_ensure_motion_buffer(window, motion_bytes)) {
        free(bone_matrices);
        free(bone_offsets);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return report->result;
    }
    SDL_GPUBuffer *transient_instance_buffer = instance_bytes > 0u
        ? runtime->instance_buffer
        : NULL;
    SDL_GPUBuffer *transient_instance_vertex_buffer =
        instance_bytes > 0u
            ? runtime->instance_vertex_buffer
            : NULL;
    SDL_GPUBuffer *bone_buffer = bone_bytes > 0u
        ? runtime->bone_buffer
        : NULL;
    SDL_GPUBuffer *motion_buffer = motion_bytes > 0u
        ? runtime->motion_buffer
        : NULL;
    SDL_GPUTransferBuffer *transfer = runtime->upload_transfer;
    const uint64_t buffers_finished_ticks = detailed_prepare_telemetry
        ? SDL_GetTicksNS()
        : 0u;
    if (detailed_prepare_telemetry) {
        telemetry->cpu_prepare_buffers_milliseconds =
            (double)(
                buffers_finished_ticks - pipelines_finished_ticks
            ) /
            1000000.0;
    }
    report->cpu_prepare_milliseconds =
        (double)(
            (
                detailed_prepare_telemetry
                    ? buffers_finished_ticks
                    : SDL_GetTicksNS()
            ) -
            prepare_started_ticks
        ) /
        1000000.0;
    const uint64_t upload_started_ticks = SDL_GetTicksNS();
    /* (Since 0.19.1 the upload's time leaves out the cost log's frame start: it waits for its warming and the GPU.) */
    const uint64_t upload_waited = btbh_gpu_cost_waited_nanoseconds;
    if (transfer_bytes > 0u) {
        const uint64_t map_started_ticks = btbh_gpu_lazy_creation_clock();
        void *mapped = SDL_MapGPUTransferBuffer(device, transfer, true);
        btbh_gpu_lazy_creation_call_timed(BTBH_GPU_LAZY_CALL_SCENE_UPLOAD_MAP, map_started_ticks);
        if (mapped == NULL) {
            free(bone_matrices);
            free(bone_offsets);
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_DEVICE_FAILURE,
                SDL_GetError()
            );
            return report->result;
        }
        if (instance_bytes > 0u) {
            (void)memcpy(mapped, instances, instance_bytes);
        }
        if (bone_bytes > 0u) {
            (void)memcpy(
                (uint8_t *)mapped + instance_bytes,
                bone_matrices,
                bone_bytes
            );
        }
        if (motion_bytes > 0u) {
            (void)memcpy(
                (uint8_t *)mapped + instance_bytes + bone_bytes,
                post->temporal_instance_motions,
                motion_bytes
            );
        }
        if (mesh_queue_bytes > 0u) {
            btbh_gpu_upload_queue_write(window, (uint8_t *)mapped + mesh_queue_offset);
        }
        SDL_UnmapGPUTransferBuffer(device, transfer);
    }
    free(bone_matrices);
    bone_matrices = NULL;

    const uint64_t command_started_ticks = btbh_gpu_lazy_creation_clock();
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    btbh_gpu_lazy_creation_call_timed(BTBH_GPU_LAZY_CALL_SCENE_COMMAND_BUFFER, command_started_ticks);
    if (command == NULL) {
        free(bone_offsets);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return report->result;
    }
    /* (A scene rendered to a target is no frame of its own in the cost log: its triangles count in the frame
       it is drawn for, its time in a line of its own, btbh_gpu_cost_submit_target.) */
    if (output_width == 0u) {
        btbh_gpu_cost_begin_frame(device);
    }
    if (transfer_bytes > 0u) {
        SDL_InsertGPUDebugLabel(command, "BTBH Scene Upload");
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
        if (copy == NULL) {
            btbh_gpu_scene_cancel_submission(window, command);
            free(bone_offsets);
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_DEVICE_FAILURE,
                SDL_GetError()
            );
            return report->result;
        }
        SDL_GPUTransferBufferLocation source;
        SDL_GPUBufferRegion destination;
        SDL_zero(source);
        SDL_zero(destination);
        source.transfer_buffer = transfer;
        if (transient_instance_buffer != NULL) {
            destination.buffer = transient_instance_buffer;
            destination.size = instance_bytes;
            SDL_UploadToGPUBuffer(copy, &source, &destination, true);
            destination.buffer = transient_instance_vertex_buffer;
            SDL_UploadToGPUBuffer(copy, &source, &destination, true);
        }
        if (bone_buffer != NULL) {
            source.offset = instance_bytes;
            destination.buffer = bone_buffer;
            destination.size = bone_bytes;
            SDL_UploadToGPUBuffer(copy, &source, &destination, true);
        }
        if (motion_buffer != NULL) {
            source.offset = instance_bytes + bone_bytes;
            destination.buffer = motion_buffer;
            destination.size = motion_bytes;
            SDL_UploadToGPUBuffer(copy, &source, &destination, true);
        }
        if (mesh_queue_bytes > 0u) {
            /* Before anything draws: every pass of this scene sees the queued data. */
            (void)btbh_gpu_upload_queue_record(window, copy, transfer, mesh_queue_offset);
        }
        SDL_EndGPUCopyPass(copy);
    }
    report->cpu_upload_milliseconds =
        (double)btbh_gpu_cost_less_waits(upload_started_ticks, upload_waited) /
        1000000.0;
    if (!btbh_gpu_scene_cost_split(
            window,
            &command,
            BTBH_GPU_COST_GROUP_UPLOAD,
            report
        )) {
        free(bone_offsets);
        return report->result;
    }

    /* The maps by slot (RFC 0014): slot 0 is view 0's (the present's, read by every view that shares it), slot 1 a second
       view's own. View 0's sun and spot matrices are its lighting's (the call's without one); the secondary and omni
       maps are always the call's. A map's casters: the view's shadow_visibility when the map is its own (NULL: the
       call's directional_shadow_visibility for the sun, every spot caster for the spot), the call's when it is shared;
       its billboard casters face its view's camera. */
    const float *sun_matrices[2] = {
        view_frames[0].lighting->directional_shadow_view_projection,
        view_frames[view_count - 1u].lighting->directional_shadow_view_projection
    };
    const float *spot_matrices[2] = {
        view_frames[0].lighting->spot_shadow_view_projection,
        view_frames[view_count - 1u].lighting->spot_shadow_view_projection
    };
    const uint8_t *sun_casters[2] = {
        (view_count > 1u && !own_sun) || views[0].shadow_visibility == NULL
            ? directional_shadow_visibility
            : views[0].shadow_visibility,
        views[view_count - 1u].shadow_visibility != NULL
            ? views[view_count - 1u].shadow_visibility
            : directional_shadow_visibility
    };
    const uint8_t *spot_casters[2] = {
        (view_count > 1u && !own_spot) || lighting->spot_shadow_is_omni != 0u
            ? NULL
            : views[0].shadow_visibility,
        views[view_count - 1u].shadow_visibility
    };
    const uint32_t shadow_update_periods[3] = {
        btbh_gpu_scene_shadow_update_period(window, 0u),
        btbh_gpu_scene_shadow_update_period(window, 1u),
        btbh_gpu_scene_shadow_update_period(window, 2u)
    };
    /* The maps in the order the update periods count them: a second view's own sun map right after view 0's, its own
       spot map after view 0's, so that two maps of a kind take turns. Without a second view's maps, as before 0.16.0:
       primary, secondary, spot. */
    static const uint32_t shadow_map_kinds[5] = { 0u, 0u, 1u, 2u, 2u };
    static const uint32_t shadow_map_slots[5] = { 0u, 1u, 0u, 0u, 1u };
    static const char *shadow_debug_labels[5] = {
        "BTBH Shadow Primary",
        "BTBH Shadow Primary View 1",
        "BTBH Shadow Secondary",
        "BTBH Shadow Local",
        "BTBH Shadow Local View 1"
    };
    uint32_t active_shadow_ordinal = 0u;
    const uint64_t shadow_started_ticks = SDL_GetTicksNS();
    for (uint32_t shadow_map = 0u;
         shadow_map < 5u;
         ++shadow_map) {
        const uint32_t shadow_index = shadow_map_kinds[shadow_map];
        const uint32_t shadow_slot = shadow_map_slots[shadow_map];
        const uint32_t view_map = shadow_index == 0u ? 0u : 1u;
        uint8_t *retained_active = shadow_slot == 0u
            ? &runtime->retained_shadow_active[shadow_index]
            : &runtime->view_retained_shadow_active[view_map];
        uint8_t *retained_ready = shadow_slot == 0u
            ? &runtime->retained_shadow_ready[shadow_index]
            : &runtime->view_retained_shadow_ready[view_map];
        float *retained_matrix = shadow_slot == 0u
            ? runtime->retained_shadow_view_projection[shadow_index]
            : runtime->view_retained_shadow_view_projection[view_map];
        const bool map_enabled =
            shadow_enabled[shadow_index] != 0u &&
            (shadow_slot == 0u || (shadow_index == 0u ? own_sun : own_spot));
        if (!map_enabled) {
            *retained_active = 0u;
            continue;
        }
        const uint32_t shadow_update_period =
            shadow_update_periods[shadow_index];
        const uint32_t update_phase =
            active_shadow_ordinal % shadow_update_period;
        active_shadow_ordinal += 1u;
        const bool force_update =
            *retained_active == 0u ||
            *retained_ready == 0u ||
            (shadow_slot == 0u &&
             shadow_index == BTBH_GPU_SCENE_SHADOW_SPOT &&
             runtime->retained_spot_shadow_is_omni !=
                (uint8_t)(lighting->spot_shadow_is_omni != 0u));
        *retained_active = 1u;
        const bool should_update =
            force_update ||
            shadow_update_period == 1u ||
            runtime->shadow_frame_serial % shadow_update_period ==
                update_phase;
        if (!should_update) {
            continue;
        }
        SDL_InsertGPUDebugLabel(
            command,
            shadow_debug_labels[shadow_map]
        );
        bool shadow_rendered = true;
        const bool omni_shadow =
            shadow_slot == 0u &&
            shadow_index == BTBH_GPU_SCENE_SHADOW_SPOT &&
            lighting->spot_shadow_is_omni != 0u;
        const float *map_camera_right = shadow_slot == 0u ? camera_right : views[view_count - 1u].right;
        const float *map_camera_up = shadow_slot == 0u ? camera_up : views[view_count - 1u].up;
        const float *map_matrix = shadow_index == 0u
            ? sun_matrices[shadow_slot]
            : (shadow_index == 1u
                ? lighting->secondary_directional_shadow_view_projection
                : spot_matrices[shadow_slot]);
        if (omni_shadow) {
            for (uint32_t face = 0u;
                 face < BTBH_GPU_OMNI_SHADOW_FACE_COUNT;
                 ++face) {
                if (!btbh_gpu_scene_render_directional_shadow(
                        command,
                        runtime,
                        shadow_index,
                        runtime->omni_shadow_texture,
                        lighting->omni_shadow_view_projection[face],
                        camera_right,
                        camera_up,
                        transient_instance_buffer,
                        transient_instance_vertex_buffer,
                        bone_buffer,
                        bone_offsets,
                        batches,
                        directional_shadow_visibility,
                        NULL,
                        batch_count,
                        (uint8_t)face,
                        face == 0u,
                        detailed_prepare_telemetry,
                        telemetry,
                        runs_enabled,
                        run_verify
                    )) {
                    shadow_rendered = false;
                    break;
                }
            }
        } else {
            shadow_rendered = btbh_gpu_scene_render_directional_shadow(
                command,
                runtime,
                shadow_index,
                shadow_slot == 0u
                    ? runtime->directional_shadow_textures[shadow_index]
                    : runtime->view_shadow_textures[view_map],
                map_matrix,
                map_camera_right,
                map_camera_up,
                transient_instance_buffer,
                transient_instance_vertex_buffer,
                bone_buffer,
                bone_offsets,
                batches,
                shadow_index == 0u ? sun_casters[shadow_slot] : directional_shadow_visibility,
                shadow_index == BTBH_GPU_SCENE_SHADOW_SPOT ? spot_casters[shadow_slot] : NULL,
                batch_count,
                0u,
                true,
                detailed_prepare_telemetry,
                telemetry,
                runs_enabled,
                run_verify
            );
        }
        if (!shadow_rendered) {
            btbh_gpu_scene_cancel_submission(window, command);
            free(bone_offsets);
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_DEVICE_FAILURE,
                SDL_GetError()
            );
            return report->result;
        }
        if (omni_shadow) {
            (void)memcpy(
                runtime->retained_omni_shadow_view_projection,
                lighting->omni_shadow_view_projection,
                sizeof(runtime->retained_omni_shadow_view_projection)
            );
            runtime->retained_omni_shadow_position_range[0] =
                lighting->spot_position_x;
            runtime->retained_omni_shadow_position_range[1] =
                lighting->spot_position_y;
            runtime->retained_omni_shadow_position_range[2] =
                lighting->spot_position_z;
            runtime->retained_omni_shadow_position_range[3] =
                lighting->spot_range;
        } else {
            (void)memcpy(
                retained_matrix,
                map_matrix,
                sizeof(runtime->retained_shadow_view_projection[0])
            );
        }
        if (shadow_slot == 0u && shadow_index == BTBH_GPU_SCENE_SHADOW_SPOT) {
            runtime->retained_spot_shadow_is_omni =
                (uint8_t)omni_shadow;
        }
        *retained_ready = 1u;
        runtime->shadow_render_count += 1u;
    }
    runtime->shadow_frame_serial += 1u;
    /* The maps each view reads (RFC 0014: view 0's, or a second view's own), and their matrices as the receivers read
       them: the retained one when the map is kept over several frames. */
    for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
        BTBHGPUSceneViewFrame *frame = &view_frames[view_index];
        frame->sun_slot = view_index > 0u && own_sun ? 1u : 0u;
        frame->spot_slot = view_index > 0u && own_spot ? 1u : 0u;
        frame->sun_map = frame->sun_slot != 0u
            ? runtime->view_shadow_textures[0]
            : runtime->directional_shadow_textures[0];
        frame->spot_map = frame->spot_slot != 0u
            ? runtime->view_shadow_textures[1]
            : runtime->directional_shadow_textures[2];
        frame->transmittance_map = frame->sun_slot != 0u
            ? runtime->view_particle_transmittance_texture
            : runtime->particle_transmittance_texture;
        frame->sun_matrix = frame->sun_slot != 0u
            ? (runtime->view_retained_shadow_ready[0] != 0u
                ? runtime->view_retained_shadow_view_projection[0]
                : sun_matrices[1])
            : (runtime->retained_shadow_ready[0] != 0u
                ? runtime->retained_shadow_view_projection[0]
                : sun_matrices[0]);
        frame->spot_matrix = frame->spot_slot != 0u
            ? (runtime->view_retained_shadow_ready[1] != 0u
                ? runtime->view_retained_shadow_view_projection[1]
                : spot_matrices[1])
            : (runtime->retained_shadow_ready[2] != 0u
                ? runtime->retained_shadow_view_projection[2]
                : spot_matrices[0]);
    }
    if (setup.particle_shadow_active) {
        /* RFC 0013 phase 2: the particle transmittance map, with the sun matrix the receivers read (the retained one
           when the sun's map is kept over several frames), redrawn every frame (the puffs move). RFC 0014: a second
           view with a sun map of its own has its own transmittance map too. */
        for (uint32_t sun_slot = 0u; sun_slot < (own_sun ? 2u : 1u); ++sun_slot) {
            SDL_InsertGPUDebugLabel(
                command,
                sun_slot == 0u ? "BTBH Particle Transmittance" : "BTBH Particle Transmittance View 1"
            );
            if (!btbh_gpu_scene_render_particle_transmittance(
                    command,
                    runtime,
                    sun_slot == 0u
                        ? runtime->particle_transmittance_texture
                        : runtime->view_particle_transmittance_texture,
                    view_frames[sun_slot == 0u ? 0u : view_count - 1u].sun_matrix,
                    transient_instance_buffer,
                    batches,
                    sun_casters[sun_slot],
                    batch_count
                )) {
                btbh_gpu_scene_cancel_submission(window, command);
                free(bone_offsets);
                btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
                return report->result;
            }
        }
    }
    if (shadows_active) {
        report->cpu_shadow_encode_milliseconds =
            (double)(SDL_GetTicksNS() - shadow_started_ticks) /
            1000000.0;
    }
    if (!btbh_gpu_scene_cost_split(
            window,
            &command,
            BTBH_GPU_COST_GROUP_SHADOW,
            report
        )) {
        free(bone_offsets);
        return report->result;
    }

    uint32_t drawable_width = 0u;
    uint32_t drawable_height = 0u;
    bool scene_distance_ready = false;
    report->cpu_swapchain_acquire_milliseconds = 0.0;
    const uint64_t target_ensure_started_ticks = SDL_GetTicksNS();
    btbh_gpu_lazy_creation_prewarm_step(true);
    const bool targets_ready = btbh_gpu_scene_ensure_frame_targets(
        window,
        frame_context,
        &setup,
        post,
        post_vertex_shader_path,
        post_fragment_shader_path,
        shader_format,
        render_width,
        render_height,
        output_width,
        output_height,
        &drawable_width,
        &drawable_height,
        &scene_distance_ready,
        report
    );
    btbh_gpu_lazy_creation_prewarm_step(false);
    report->cpu_target_ensure_milliseconds =
        (double)(SDL_GetTicksNS() - target_ensure_started_ticks) /
        1000000.0;
    if (!targets_ready) {
        if (report->result == BTBH_GPU_OK) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_WINDOW_FAILURE,
                SDL_GetError()
            );
        }
        btbh_gpu_scene_cancel_submission(window, command);
        free(bone_offsets);
        return report->result;
    }
    /* RFC 0014: each view's half as its passes test it, at this drawable size (zero planes: the whole frame). A clipped
       frame's distance pass draws with its clipped pipeline. */
    for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
        btbh_gpu_scene_view_planes(
            views[view_index].clip,
            drawable_width,
            drawable_height,
            render_width,
            render_height,
            view_frames[view_index].clip_plane,
            view_frames[view_index].uv_plane
        );
    }
    if (views_clipped) {
        scene_distance_ready = scene_distance_ready && view_distance_ready;
    }
    /* RFC 0019: the volumes' grids (each view's records and blocks, the froxel and integrate passes), after the shadow
       maps; the apply pass lays them over the opaque picture before the transparent pass. Since 0.19.1 an empty frame
       (btbh_gpu.h: nothing of the setting shows at the frame's quality, or nothing that shows reaches a view's grid)
       draws as a frame without volumes: no pass, IN_VOLUMES batches on their plain pipelines. What the setting made
       stays (the ensures above made it as for a frame that draws), and btbh_gpu_scene_finish_volumes keeps every view's
       history for the next frame that draws (for a while). A setting with nothing that can show isn't packed; a frame
       whose views have no slices (near past far) and only local volumes is empty too. */
    BTBHGPUSceneVolumeFrame volume_frame;
    SDL_zero(volume_frame);
    const uint64_t volume_started_ticks = SDL_GetTicksNS();
    if (output_width == 0u) {
        runtime->volumes.encoded_passes = 0u;
    }
    if (setup.volumes_active) {
        const bool skip = btbh_gpu_scene_volume_empty_skip(runtime);
        const bool media_show = btbh_volume_media_show(&window->volumes, setup.volume_quality);
        if (skip && !media_show && !btbh_gpu_scene_volume_list_shows(window, setup.volume_quality)) {
            volume_frame.empty = true;
        } else {
            btbh_gpu_scene_pack_volumes(window, runtime, &setup, views, view_frames, view_count, lighting, post,
                render_width, render_height, &volume_frame);
            volume_frame.empty = skip && !media_show && volume_frame.shown == 0u &&
                (volume_frame.view_mask != 0u || !volume_frame.orthographic);
        }
        if (volume_frame.view_mask == 0u || volume_frame.empty) {
            setup.volumes_active = false;
        }
    }
    const bool volumes_active = setup.volumes_active;
    /* RFC 0019: how this frame's IN_VOLUMES batches take them (none when no view draws volumes). */
    const uint8_t volume_in_mode = volumes_active ? setup.volume_in_mode : (uint8_t)BTBH_VOLUME_IN_NONE;
    const bool volume_grids = volumes_active && setup.volume_quality >= (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    if (volume_grids &&
        !btbh_gpu_scene_encode_volume_grids(command, window, runtime, view_frames, view_count,
            volume_frame.view_mask)) {
        btbh_gpu_scene_cancel_submission(window, command);
        free(bone_offsets);
        btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
        return report->result;
    }
    /* (Since 0.19.1 the CPU's time stops before the cost log's split, which waits for the GPU.) */
    double volume_encode_milliseconds = (double)(SDL_GetTicksNS() - volume_started_ticks) / 1000000.0;
    if (volume_grids && !btbh_gpu_scene_cost_split(window, &command, BTBH_GPU_COST_GROUP_VOLUME, report)) {
        free(bone_offsets);
        return report->result;
    }
    /* RFC 0019: the apply pass wrote FSR 3's reactive mask (the transparent pass then loads it); since 0.21.x also the
       BEFORE_VOLUMES batches' pass before it (the apply then loads it too). */
    bool reactive_mask_written = false;
    /* A target view's rect (since 0.15.0) for the passes at the render size, at half of it (the SSAO's and the
       HBAO's) and at the output size (the upscalers'); all NULL without one. The shadow maps are never limited. */
    SDL_Rect render_scissor_rect;
    SDL_Rect half_scissor_rect;
    SDL_Rect level_scissor_rect;
    const SDL_Rect *render_scissor =
        btbh_gpu_scene_scissor_at(scissor, render_width, render_height, &render_scissor_rect);
    const SDL_Rect *half_scissor = btbh_gpu_scene_scissor_at(
        scissor,
        (render_width + 1u) / 2u,
        (render_height + 1u) / 2u,
        &half_scissor_rect
    );
    /* (A render into a target has the target's size as its drawable size.) */
    const SDL_Rect *output_scissor = btbh_gpu_scene_output_scissor(scissor);

    SDL_GPUColorTargetInfo color_targets[6];
    SDL_GPUDepthStencilTargetInfo depth_target;
    SDL_zeroa(color_targets);
    SDL_zero(depth_target);
    color_targets[0].texture =
        window->scene_runtime->scene_color_texture;
    float scene_clear[3] = {
        (float)clear_red / 255.0f,
        (float)clear_green / 255.0f,
        (float)clear_blue / 255.0f,
    };
    /* With fog the cleared background is the horizon. It is cleared to the
     * fog colour here, in float precision, instead of being fogged by the
     * composite: transparent effects write no depth, so over the background
     * the composite could not tell them apart and would paint them over. */
    if (hdr_composite_active && post->fog_enabled != 0u) {
        const float fog_background = post->fog_edge_enabled != 0u
            ? 1.0f
            : post->fog_maximum_opacity;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            scene_clear[channel] +=
                (post->fog_color[channel] - scene_clear[channel]) *
                fog_background;
        }
    }
    color_targets[0].clear_color.r = scene_clear[0];
    color_targets[0].clear_color.g = scene_clear[1];
    color_targets[0].clear_color.b = scene_clear[2];
    color_targets[0].clear_color.a = (float)clear_alpha / 255.0f;
    color_targets[0].load_op = SDL_GPU_LOADOP_CLEAR;
    color_targets[0].store_op = SDL_GPU_STOREOP_STORE;
    color_targets[1].texture =
        window->scene_runtime->ambient_texture;
    color_targets[1].clear_color.a = 1.0f;
    color_targets[1].load_op = SDL_GPU_LOADOP_CLEAR;
    color_targets[1].store_op = SDL_GPU_STOREOP_STORE;
    color_targets[2].texture =
        window->scene_runtime->normal_texture;
    color_targets[2].clear_color.r = 0.5f;
    color_targets[2].clear_color.g = 0.5f;
    color_targets[2].clear_color.b = 1.0f;
    color_targets[2].clear_color.a = 1.0f;
    color_targets[2].load_op = SDL_GPU_LOADOP_CLEAR;
    color_targets[2].store_op = SDL_GPU_STOREOP_STORE;
    color_targets[3].texture =
        window->scene_runtime->ambient_specular_texture;
    color_targets[3].clear_color.a = 1.0f;
    color_targets[3].load_op = SDL_GPU_LOADOP_CLEAR;
    color_targets[3].store_op = SDL_GPU_STOREOP_STORE;
    color_targets[4].texture =
        window->scene_runtime->emission_texture;
    color_targets[4].load_op = SDL_GPU_LOADOP_CLEAR;
    color_targets[4].store_op = SDL_GPU_STOREOP_STORE;
    color_targets[5].texture = window->scene_runtime->velocity_texture;
    color_targets[5].load_op = SDL_GPU_LOADOP_CLEAR;
    color_targets[5].store_op = SDL_GPU_STOREOP_STORE;
    const uint32_t color_target_count = temporal_active
        ? 6u
        : (auxiliary_geometry_outputs ? 5u : 1u);
    depth_target.texture = window->scene_runtime->depth_texture;
    depth_target.clear_depth = 1.0f;
    depth_target.clear_stencil = 0u;
    depth_target.load_op = SDL_GPU_LOADOP_CLEAR;
    depth_target.store_op = SDL_GPU_STOREOP_STORE;
    depth_target.stencil_load_op = SDL_GPU_LOADOP_CLEAR;
    depth_target.stencil_store_op = SDL_GPU_STOREOP_STORE;
    depth_target.cycle = true;

    SDL_InsertGPUDebugLabel(command, "BTBH Scene Geometry");
    uint32_t primitive_draw_count = 0u;
    uint64_t geometry_encode_nanoseconds = 0u;
    /* RFC 0016: the depth prepass, on a frame with a prepassed batch that a view lets in (its encode counts as geometry,
       its GPU time in the cost log's prepass group). The opaque pass then loads the depth and stencil it cleared and
       wrote. A frame without draws as before. */
    uint32_t prepass_draw_count = 0u;
    if (btbh_gpu_scene_prepass_takes_part(&setup, batches, batch_count, scene_visibility, view_frames, view_count)) {
        const uint64_t prepass_started_ticks = SDL_GetTicksNS();
        const uint64_t prepass_waited = btbh_gpu_cost_waited_nanoseconds;
        if (!btbh_gpu_scene_encode_prepass(
                command,
                runtime,
                &setup,
                lighting,
                post,
                views,
                view_frames,
                view_count,
                previous_world_curvature,
                temporal_controls,
                temporal_lod_bias,
                batches,
                batch_count,
                scene_visibility,
                opaque_sorted,
                transient_instance_buffer,
                render_scissor,
                runs_enabled,
                run_verify,
                telemetry,
                &prepass_draw_count
            )) {
            btbh_gpu_scene_cancel_submission(window, command);
            free(bone_offsets);
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
            return report->result;
        }
        geometry_encode_nanoseconds += btbh_gpu_cost_less_waits(prepass_started_ticks, prepass_waited);
        if (!btbh_gpu_scene_cost_split(window, &command, BTBH_GPU_COST_GROUP_PREPASS, report)) {
            free(bone_offsets);
            return report->result;
        }
        depth_target.load_op = SDL_GPU_LOADOP_LOAD;
        depth_target.stencil_load_op = SDL_GPU_LOADOP_LOAD;
        depth_target.cycle = false;
        if (setup.prepass_debug == BTBH_GPU_SCENE_PREPASS_DEBUG_HOLES) {
            /* BTBH_DEBUG_PREPASS=1, the hole finder: the scene colour starts magenta. A pixel the prepass covered and the
               opaque pass didn't shade (a hole: the flagged surface's depth came out farther there than its prepass's)
               keeps it, since nothing behind the prepass's depth can draw there; so does a pixel nothing at all covers
               (past the ground's edge, the sky). Everything else draws as without it. */
            color_targets[0].clear_color.r = 1.0f;
            color_targets[0].clear_color.g = 0.0f;
            color_targets[0].clear_color.b = 1.0f;
        }
    }
    SDL_GPUTexture *radiance_cascades_post_input =
        runtime->scene_color_texture;
    /* RFC 0013: the cascades ran this frame (not their fallback view): the lit particles take their light. */
    bool radiance_cascades_lit = false;
    double radiance_cascades_encode_milliseconds = 0.0;
    const bool hero_omni_shadow_ready =
        omni_shadows_active &&
        runtime->retained_shadow_ready[2] != 0u &&
        runtime->retained_spot_shadow_is_omni != 0u;
    BTBHGPUPostUniforms post_uniforms;
    (void)memset(&post_uniforms, 0, sizeof(post_uniforms));
    post_uniforms.inverse_resolution[0] =
        1.0f / (float)render_width;
    post_uniforms.inverse_resolution[1] =
        1.0f / (float)render_height;
    post_uniforms.tonemap_white = post->tonemap_white;
    post_uniforms.cas_sharpness = post->cas_sharpness;
    post_uniforms.focus_point[0] = post->focus_point_x;
    post_uniforms.focus_point[1] = post->focus_point_y;
    post_uniforms.focus_direction[0] = post->focus_direction_x;
    post_uniforms.focus_direction[1] = post->focus_direction_y;
    post_uniforms.focus_half_width = post->focus_half_width;
    post_uniforms.maximum_radius_pixels =
        post->maximum_radius_pixels;
    post_uniforms.blur_curve = post->blur_curve;
    post_uniforms.highlight_threshold =
        post->highlight_threshold;
    post_uniforms.highlight_gain = post->highlight_gain;
    post_uniforms.lut_enabled = post->lut_enabled;
    post_uniforms.cas_enabled = post->cas_enabled;
    /* 2: the tilt-shift blur turns its kernel the same way at every pixel. Its per-pixel random turn
       is noise fixed to the screen, which the temporal upscaler cannot reproject with the city: it
       left stripes over everything the blur touched while the camera moved; the jitter now smooths
       the fixed kernel over the frames instead. */
    post_uniforms.tilt_shift_enabled = post->tilt_shift_enabled != 0u
        ? (temporal_active ? 2u : 1u)
        : 0u;
    /* BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO with the SSAO (since 0.12.0): the ambient light, from the scene's
       own targets, as without the cascades. */
    post_uniforms.ssao_enabled = ambient_occlusion_active
        ? (radiance_cascades_active && !scene_ambient_targets
            ? BTBH_GPU_SCENE_SSAO_RC_CONTACT_MODE
            : 1u)
        : 0u;
    post_uniforms.ssr_options[0] =
        radiance_cascades_active && !scene_ambient_targets ? 1.0f : 0.0f;
    post_uniforms.ssr_options[1] =
        scene_ambient_targets || ssr_surface_reflectivity ? 1.0f : 0.0f;
    (void)memcpy(
        post_uniforms.view_projection,
        view_projection,
        sizeof(post_uniforms.view_projection)
    );
    if (post->ao_radius > 0.0f) {
        post_uniforms.ao_controls[0] = post->ao_radius;
        post_uniforms.ao_controls[1] = post->ao_intensity;
        post_uniforms.ao_controls[2] = post->ao_contact_strength;
        post_uniforms.ao_controls[3] = post->ao_direct_share;
    } else {
        /* A host that leaves the AO controls zeroed gets the fixed values they replaced. */
        post_uniforms.ao_controls[0] = 1.0f;
        post_uniforms.ao_controls[1] = 0.4f;
        post_uniforms.ao_controls[2] = 0.75f;
        post_uniforms.ao_controls[3] = 0.2f;
    }
    if (ssr_active) {
        post_uniforms.ssr_controls[0] = post->ssr_intensity;
        post_uniforms.ssr_controls[1] = post->ssr_max_roughness;
        post_uniforms.ssr_controls[2] = post->ssr_max_distance;
        post_uniforms.ssr_controls[3] = post->ssr_thickness;
        post_uniforms.ssr_hit_options[0] =
            (post->flags & BTBH_GPU_SCENE_POST_SSR_FACING_HITS) != 0u ? 1.0f : 0.0f;
    }
    post_uniforms.tonemap_mode = post->tonemap_mode;
    post_uniforms.exposure = post->exposure;
    post_uniforms.contrast = post->contrast;
    (void)memcpy(
        post_uniforms.inverse_view_projection,
        inverse_view_projection,
        sizeof(post_uniforms.inverse_view_projection)
    );
    post_uniforms.projection_scale_y = projection_scale_y;
    post_uniforms.saturation = post->saturation;
    /* RFC 0014: each view's block for a clipped frame's SSAO passes and reflections: its matrices and its half
       (ssr_hit_options yzw). The grading and output passes read none of them and take view 0's block. */
    BTBHGPUPostUniforms view_post_uniforms[BTBH_GPU_SCENE_MAX_VIEWS];
    for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
        BTBHGPUPostUniforms *block = &view_post_uniforms[view_index];
        const BTBHGPUSceneViewFrame *frame = &view_frames[view_index];
        *block = post_uniforms;
        (void)memcpy(block->view_projection, frame->view_projection, sizeof(block->view_projection));
        (void)memcpy(
            block->inverse_view_projection,
            frame->inverse_view_projection,
            sizeof(block->inverse_view_projection)
        );
        block->projection_scale_y = frame->projection_scale_y;
        block->ssr_hit_options[1] = frame->uv_plane[1];
        block->ssr_hit_options[2] = frame->uv_plane[2];
        block->ssr_hit_options[3] = frame->uv_plane[3];
    }
    /* RFC 0021: the half-size reflections' blocks, the frame's ([0]) and each view's ([1 + view]), with the SSR's
       intensity; the resolve's blocks keep none (it then runs only with the SSAO, laying the occlusion, and marches
       nothing). Filled only on such frames. */
    BTBHGPUPostUniforms ssr_half_uniforms[1u + BTBH_GPU_SCENE_MAX_VIEWS];
    if (ssr_half_active) {
        ssr_half_uniforms[0] = post_uniforms;
        post_uniforms.ssr_controls[0] = 0.0f;
        for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
            ssr_half_uniforms[1u + view_index] = view_post_uniforms[view_index];
            view_post_uniforms[view_index].ssr_controls[0] = 0.0f;
        }
    }
    /* RFC 0021 phase 2 (since 0.22.0): the reflections' history is taken only by the scene frame right after the one
       that wrote it. Every scene frame drops it here, and the half-size passes, below, take what it was and write it
       anew when they run to the end: a frame without the flag or SSR, or one that stops on the way, leaves none for the
       next (nor does one dropped before it is submitted: btbh_gpu_window_scene_submission_finished). */
    const uint32_t ssr_history_views = runtime->ssr_half_history_views;
    runtime->ssr_half_history_views = 0u;
    /* Phases: opaque, transparent, and on frames that draw one, refraction (a transparent pass over a copy of
       the scene so far). The radiance cascades' debug views (since 0.10.0) take the opaque pass alone: the
       transparent and refracting batches drew over the view (Be The Bullet Hell v2's additive night overlays read
       as the cascades' light). */
    const bool radiance_cascades_debug_output =
        (radiance_cascades_active || radiance_cascades_fallback_debug) &&
        post->radiance_cascades.debug_view != BTBH_GPU_SCENE_RC_DEBUG_NONE;
    const uint32_t geometry_phase_count = radiance_cascades_debug_output
        ? 1u
        : BTBH_GPU_SCENE_TRANSPARENCY_COUNT + (refraction_active ? 1u : 0u);
    /* RFC 0019 (0.21.x, BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES): on a frame that lays volumes over the picture and
       has a flagged batch in a view that draws them, the transparent phase is drawn in two passes, the flagged batches
       before the volumes' apply (the step after the opaque one, which also runs what comes before the transparent pass:
       the occlusion, the reflections, the distance pass) and the rest after it (the step after that, which runs the
       apply first). Each view that draws volumes parts its batches so; a view that draws none draws its flagged ones in
       the second pass, in their order. Every other frame has its steps and phases as before. */
    const bool before_volumes_split =
        volumes_active &&
        geometry_phase_count > 1u &&
        btbh_gpu_scene_before_volumes_takes_part(batches, batch_count, scene_visibility, view_frames, view_count,
            volume_frame.view_mask);
    const uint32_t geometry_step_count = geometry_phase_count + (before_volumes_split ? 1u : 0u);
    for (uint32_t geometry_step = 0u;
         geometry_step < geometry_step_count;
         ++geometry_step) {
        /* (RFC 0019, 0.21.x: the step that draws the BEFORE_VOLUMES batches is a transparent phase; the steps after it
           are the phases they were. Without the split the step is the phase.) */
        const bool before_volumes_step = before_volumes_split && geometry_step == 1u;
        const uint32_t transparency_phase =
            before_volumes_split && geometry_step > 1u ? geometry_step - 1u : geometry_step;
        const uint64_t geometry_phase_started_ticks = SDL_GetTicksNS();
        /* (Since 0.19.1 the phase's time leaves out the cost log's waits inside it, the splits (the SSAO's, the
           volumes' apply's, the second view's) and a pass frame's steps (AO, SSR): they counted as geometry encode.) */
        const uint64_t geometry_phase_waited = btbh_gpu_cost_waited_nanoseconds;
        const bool transparent_phase = transparency_phase != 0u;
        const bool refraction_phase =
            transparency_phase == BTBH_GPU_SCENE_TRANSPARENCY_COUNT;
        const bool phase_auxiliary_geometry_outputs =
            !transparent_phase && auxiliary_geometry_outputs;
        /* (What comes before the transparent pass runs once, at the first transparent step.) */
        const bool first_transparent_step = geometry_step == 1u;
        if (first_transparent_step && hbao_active && !hbao_before_cascades) {
            /* The horizon-based occlusion, laid over the opaque scene before the transparent pass (under KEEP_HBAO
               with its contact mode, before the cascades instead: below). Under KEEP_HBAO without contact AO: the
               ambient light, from the scene's own targets. */
            const uint32_t hbao_mode =
                post->ssao_contact != 0u
                    ? BTBH_GPU_SCENE_HBAO_CONTACT_MODE
                    : (radiance_cascades_active && !scene_ambient_targets
                        ? BTBH_GPU_SCENE_SSAO_RC_CONTACT_MODE
                        : 1u);
            SDL_GPUTexture *hbao_kept_emission =
                scene_contact_targets ? runtime->ambient_texture : runtime->emission_texture;
            /* (The cost log's pass frames: the occlusion's step.) */
            if (!btbh_gpu_scene_cost_step(window, &command, BTBH_GPU_COST_STEP_AO, report)) {
                free(bone_offsets);
                return report->result;
            }
            /* (RFC 0014: a clipped frame's passes draw each view clipped to its half.) */
            if (!(views_clipped
                    ? btbh_gpu_scene_encode_hbao_views(
                        command,
                        runtime,
                        post,
                        view_frames,
                        view_count,
                        hbao_mode,
                        hbao_kept_emission,
                        radiance_cascades_post_input
                    )
                    : btbh_gpu_scene_encode_hbao(
                        command,
                        runtime,
                        post,
                        inverse_view_projection,
                        projection_scale_y,
                        hbao_mode,
                        hbao_kept_emission,
                        radiance_cascades_post_input,
                        scissor
                    ))) {
                btbh_gpu_scene_cancel_submission(window, command);
                free(bone_offsets);
                btbh_gpu_scene_error(
                    report,
                    BTBH_GPU_DEVICE_FAILURE,
                    SDL_GetError()
                );
                return report->result;
            }
            /* (The occlusion's own piece. The reflections after it, the SSAO resolve's or the half-size ones of RFC
               0021, are the ssr group's since 0.21.0, as they are the pass frames' ssr step; until then this piece
               took them too.) */
            if (!btbh_gpu_scene_cost_split(
                    window,
                    &command,
                    BTBH_GPU_COST_GROUP_SSAO,
                    report
                )) {
                free(bone_offsets);
                return report->result;
            }
        }
        /* RFC 0021: the scene the half-size reflections' trace reads its hits from: the opaque scene as the SSAO's resolve
           reads it (before its occlusion), as the resolve's own reflections do. */
        SDL_GPUTexture *const ssr_half_scene = radiance_cascades_post_input;
        if (first_transparent_step && ssao_resolve_active) {
            /* Ambient occlusion darkens the opaque scene only: resolved before the
               transparent pass, an effect drawn over a dark corner keeps its light. */
            bool ssao_ok = true;
            /* (The cost log's pass frames: the occlusion's step, then the reflections' for the resolve.) */
            if (!btbh_gpu_scene_cost_step(
                    window,
                    &command,
                    ambient_occlusion_active ? BTBH_GPU_COST_STEP_AO : BTBH_GPU_COST_STEP_SSR,
                    report
                )) {
                free(bone_offsets);
                return report->result;
            }
            SDL_GPUTextureSamplerBinding ssao_samplers[2];
            SDL_zeroa(ssao_samplers);
            ssao_samplers[0].texture = runtime->depth_texture;
            ssao_samplers[0].sampler =
                runtime->scene_color_sampler;
            ssao_samplers[1].texture = runtime->normal_texture;
            ssao_samplers[1].sampler =
                runtime->scene_color_sampler;
            /* Reflections alone skip the occlusion passes: the resolve then reads no occlusion. RFC 0014: a clipped
               frame's passes draw each view clipped to its half, with its own block. */
            ssao_ok = !ambient_occlusion_active || (views_clipped
                ? btbh_gpu_scene_render_fullscreen_views(
                    command,
                    "BTBH SSAO Views",
                    runtime->view_pipelines[BTBH_GPU_SCENE_VIEW_PIPELINE_SSAO],
                    runtime->ssao_texture,
                    false,
                    view_post_uniforms,
                    (uint32_t)sizeof(view_post_uniforms[0]),
                    sizeof(view_post_uniforms[0]),
                    ssao_samplers,
                    2u,
                    view_frames,
                    view_count
                )
                : btbh_gpu_scene_render_fullscreen(
                    command,
                    "BTBH SSAO",
                    runtime->ssao_pipeline,
                    runtime->ssao_texture,
                    &post_uniforms,
                    (uint32_t)sizeof(post_uniforms),
                    ssao_samplers,
                    2u,
                    half_scissor
                ));
            SDL_GPUTextureSamplerBinding denoise_samplers[3];
            SDL_zeroa(denoise_samplers);
            denoise_samplers[0].texture = runtime->depth_texture;
            denoise_samplers[0].sampler =
                runtime->scene_color_sampler;
            denoise_samplers[1].texture = runtime->normal_texture;
            denoise_samplers[1].sampler =
                runtime->scene_color_sampler;
            denoise_samplers[2].texture = runtime->ssao_texture;
            denoise_samplers[2].sampler =
                runtime->scene_color_sampler;
            if (ssao_ok && ambient_occlusion_active) {
                ssao_ok = views_clipped
                    ? btbh_gpu_scene_render_fullscreen_views(
                        command,
                        "BTBH SSAO Denoise Views",
                        runtime->view_pipelines[BTBH_GPU_SCENE_VIEW_PIPELINE_SSAO_DENOISE],
                        runtime->ssao_denoised_texture,
                        false,
                        view_post_uniforms,
                        (uint32_t)sizeof(view_post_uniforms[0]),
                        sizeof(view_post_uniforms[0]),
                        denoise_samplers,
                        3u,
                        view_frames,
                        view_count
                    )
                    : btbh_gpu_scene_render_fullscreen(
                        command,
                        "BTBH SSAO Denoise",
                        runtime->ssao_denoise_pipeline,
                        runtime->ssao_denoised_texture,
                        &post_uniforms,
                        (uint32_t)sizeof(post_uniforms),
                        denoise_samplers,
                        3u,
                        half_scissor
                    );
            }
            SDL_GPUTextureSamplerBinding resolve_samplers[7];
            SDL_zeroa(resolve_samplers);
            resolve_samplers[0].texture =
                radiance_cascades_post_input;
            resolve_samplers[0].sampler =
                runtime->scene_color_sampler;
            resolve_samplers[1].texture = runtime->depth_texture;
            resolve_samplers[1].sampler =
                runtime->scene_color_sampler;
            resolve_samplers[2].texture = runtime->ambient_texture;
            resolve_samplers[2].sampler =
                runtime->scene_color_sampler;
            resolve_samplers[3].texture = runtime->normal_texture;
            resolve_samplers[3].sampler =
                runtime->scene_color_sampler;
            resolve_samplers[4].texture =
                runtime->ambient_specular_texture;
            resolve_samplers[4].sampler =
                runtime->scene_color_sampler;
            resolve_samplers[5].texture =
                runtime->ssao_denoised_texture;
            resolve_samplers[5].sampler =
                runtime->scene_color_sampler;
            resolve_samplers[6].texture = runtime->emission_texture;
            resolve_samplers[6].sampler =
                runtime->scene_color_sampler;
            /* (Since 0.21.0 a split frame's ssao group ends where a pass frame's ao step does, after the occlusion's
               passes, when the resolve then adds the reflections: the resolve is the ssr group's, as the ssr
               step's.) */
            if (ssao_ok &&
                ambient_occlusion_active &&
                ssr_active &&
                !btbh_gpu_scene_cost_split(
                    window,
                    &command,
                    BTBH_GPU_COST_GROUP_SSAO,
                    report
                )) {
                free(bone_offsets);
                return report->result;
            }
            if (ssao_ok &&
                !btbh_gpu_scene_cost_step(
                    window,
                    &command,
                    ssr_active ? BTBH_GPU_COST_STEP_SSR : BTBH_GPU_COST_STEP_AO,
                    report
                )) {
                free(bone_offsets);
                return report->result;
            }
            if (ssao_ok) {
                ssao_ok = views_clipped
                    ? btbh_gpu_scene_render_fullscreen_views(
                        command,
                        "BTBH SSAO Resolve Views",
                        runtime->view_pipelines[BTBH_GPU_SCENE_VIEW_PIPELINE_SSAO_RESOLVE],
                        runtime->ssao_resolved_texture,
                        false,
                        view_post_uniforms,
                        (uint32_t)sizeof(view_post_uniforms[0]),
                        sizeof(view_post_uniforms[0]),
                        resolve_samplers,
                        7u,
                        view_frames,
                        view_count
                    )
                    : btbh_gpu_scene_render_fullscreen(
                        command,
                        "BTBH SSAO Resolve",
                        runtime->ssao_resolve_pipeline,
                        runtime->ssao_resolved_texture,
                        &post_uniforms,
                        (uint32_t)sizeof(post_uniforms),
                        resolve_samplers,
                        7u,
                        render_scissor
                    );
            }
            if (!ssao_ok) {
                btbh_gpu_scene_cancel_submission(window, command);
                free(bone_offsets);
                btbh_gpu_scene_error(
                    report,
                    BTBH_GPU_DEVICE_FAILURE,
                    SDL_GetError()
                );
                return report->result;
            }
            radiance_cascades_post_input = runtime->ssao_resolved_texture;
            /* (RFC 0021: the half-size reflections' split, below, takes the resolve too. With SSR the resolve is the
               ssr group's, since 0.21.0.) */
            if (!ssr_half_active &&
                !btbh_gpu_scene_cost_split(
                    window,
                    &command,
                    ssr_active ? BTBH_GPU_COST_GROUP_SSR : BTBH_GPU_COST_GROUP_SSAO,
                    report
                )) {
                free(bone_offsets);
                return report->result;
            }
        }
        if (first_transparent_step && ssr_half_active) {
            /* RFC 0021 (BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION): the reflections traced at half the render size (and,
               since 0.22.0, each block's class beside them), filtered with their history at that size (RFC 0021 phase
               2, in 0.20.0's denoise's place), and taken up over the opaque scene (over the SSAO's resolve where it ran,
               which then laid the occlusion alone), before the transparent pass as the resolve's own; all three in the
               cost log's ssr step and (since 0.21.0) its ssr group. RFC 0014: a clipped frame draws each pass clipped
               to each view's half, with the view's block. */
            if (!btbh_gpu_scene_cost_step(window, &command, BTBH_GPU_COST_STEP_SSR, report)) {
                free(bone_offsets);
                return report->result;
            }
            /* The history: the filter reads the target the frame before wrote ([1] or [2]) and writes the other. Each
               view takes its half's where that frame drew the same views on the same halves at the same render size, the
               view isn't reset (temporal_reset, BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET) and this isn't a render into a
               target (output_width nonzero: a runtime of its own, which keeps none). */
            const bool keeps_history = output_width == 0u;
            const uint32_t history_read = runtime->ssr_half_history == 2u ? 2u : 1u;
            const uint32_t history_written = history_read == 2u ? 1u : 2u;
            BTBHGPUSSRTemporalUniforms temporal_uniforms[1u + BTBH_GPU_SCENE_MAX_VIEWS];
            const uint32_t temporal_blocks = views_clipped ? view_count : 1u;
            for (uint32_t block_index = 0u; block_index < temporal_blocks; ++block_index) {
                /* ([0]: the frame's block, one view; [1 + view]: each view's, clipped.) */
                const uint32_t slot = views_clipped ? 1u + block_index : 0u;
                BTBHGPUSSRTemporalUniforms *block = &temporal_uniforms[slot];
                block->post = ssr_half_uniforms[slot];
                const bool view_valid =
                    keeps_history &&
                    ssr_history_views == view_count &&
                    runtime->ssr_half_history_render_width == render_width &&
                    runtime->ssr_half_history_render_height == render_height &&
                    post->temporal_reset == 0u &&
                    (views[block_index].flags & (uint32_t)BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET) == 0u &&
                    memcmp(
                        runtime->ssr_half_history_planes[block_index],
                        view_frames[block_index].uv_plane,
                        sizeof(runtime->ssr_half_history_planes[block_index])
                    ) == 0;
                (void)memcpy(
                    block->previous_view_projection,
                    view_valid ? runtime->ssr_half_previous_view_projection[block_index] : block->post.view_projection,
                    sizeof(block->previous_view_projection)
                );
                block->history[0] = view_valid ? 1.0f : 0.0f;
                block->history[1] = BTBH_GPU_SCENE_SSR_HISTORY_SHARE;
                block->history[2] = BTBH_GPU_SCENE_SSR_HISTORY_CLAMP;
                block->history[3] = view_valid ? runtime->ssr_half_previous_depth_range[block_index] : 0.0f;
            }
            /* The resolve's seven slots (production_ssao_resolve.frag.hlsl). The trace reads the hits' colour in slot 0
               and nothing in slot 5; the filter reads the trace in slot 5, the history in slot 0 and the classes in slot 3;
               the upsample reads the filtered reflections in slot 5 and the classes in slot 0, where the scene would
               stand: it draws over the scene, which it mustn't read. A pass never samples its own targets. The half-size
               targets go through the point sampler: each texel read at its centre, exactly. */
            SDL_GPUTexture *const trace_texture = runtime->ssr_half_textures[0];
            SDL_GPUTexture *const history_in = runtime->ssr_half_textures[history_read];
            SDL_GPUTexture *const history_out = runtime->ssr_half_textures[history_written];
            SDL_GPUTexture *const class_texture = runtime->ssr_half_class_texture;
            SDL_GPUTextureSamplerBinding ssr_half_samplers[7];
            SDL_zeroa(ssr_half_samplers);
            ssr_half_samplers[0].texture = ssr_half_scene;
            ssr_half_samplers[1].texture = runtime->depth_texture;
            ssr_half_samplers[2].texture = runtime->ambient_texture;
            ssr_half_samplers[3].texture = runtime->normal_texture;
            ssr_half_samplers[4].texture = runtime->ambient_specular_texture;
            ssr_half_samplers[5].texture = history_in;
            ssr_half_samplers[6].texture = runtime->emission_texture;
            for (uint32_t slot = 0u; slot < 7u; ++slot) {
                ssr_half_samplers[slot].sampler = runtime->scene_color_sampler;
            }
            ssr_half_samplers[5].sampler = runtime->ssr_half_sampler;
            bool ssr_half_ok = views_clipped
                ? btbh_gpu_scene_render_fullscreen_views_pair(
                    command,
                    "BTBH SSR Half Trace Views",
                    runtime->view_pipelines[BTBH_GPU_SCENE_VIEW_PIPELINE_SSR_TRACE],
                    trace_texture,
                    class_texture,
                    false,
                    &ssr_half_uniforms[1],
                    (uint32_t)sizeof(ssr_half_uniforms[0]),
                    sizeof(ssr_half_uniforms[0]),
                    ssr_half_samplers,
                    7u,
                    view_frames,
                    view_count
                )
                : btbh_gpu_scene_render_fullscreen_pair(
                    command,
                    "BTBH SSR Half Trace",
                    runtime->ssr_half_pipelines[BTBH_GPU_SCENE_SSR_HALF_TRACE],
                    trace_texture,
                    class_texture,
                    &ssr_half_uniforms[0],
                    (uint32_t)sizeof(ssr_half_uniforms[0]),
                    ssr_half_samplers,
                    7u,
                    half_scissor
                );
            /* The filter: the trace's texels (5), the history (0) and the classes (3), all through the point sampler. */
            ssr_half_samplers[0].texture = history_in;
            ssr_half_samplers[0].sampler = runtime->ssr_half_sampler;
            ssr_half_samplers[3].texture = class_texture;
            ssr_half_samplers[3].sampler = runtime->ssr_half_sampler;
            ssr_half_samplers[5].texture = trace_texture;
            ssr_half_ok = ssr_half_ok && (views_clipped
                ? btbh_gpu_scene_render_fullscreen_views(
                    command,
                    "BTBH SSR Half Temporal Views",
                    runtime->view_pipelines[BTBH_GPU_SCENE_VIEW_PIPELINE_SSR_TEMPORAL],
                    history_out,
                    false,
                    &temporal_uniforms[1],
                    (uint32_t)sizeof(temporal_uniforms[0]),
                    sizeof(temporal_uniforms[0]),
                    ssr_half_samplers,
                    7u,
                    view_frames,
                    view_count
                )
                : btbh_gpu_scene_render_fullscreen(
                    command,
                    "BTBH SSR Half Temporal",
                    runtime->ssr_half_pipelines[BTBH_GPU_SCENE_SSR_HALF_TEMPORAL],
                    history_out,
                    &temporal_uniforms[0],
                    (uint32_t)sizeof(temporal_uniforms[0]),
                    ssr_half_samplers,
                    7u,
                    half_scissor
                ));
            /* The upsample: the classes in slot 0 (point), the normals back in 3, the filtered reflections in 5. */
            ssr_half_samplers[0].texture = class_texture;
            ssr_half_samplers[3].texture = runtime->normal_texture;
            ssr_half_samplers[3].sampler = runtime->scene_color_sampler;
            ssr_half_samplers[5].texture = history_out;
            ssr_half_ok = ssr_half_ok && (views_clipped
                ? btbh_gpu_scene_render_fullscreen_views(
                    command,
                    "BTBH SSR Half Upsample Views",
                    runtime->view_pipelines[BTBH_GPU_SCENE_VIEW_PIPELINE_SSR_UPSAMPLE],
                    radiance_cascades_post_input,
                    true,
                    &ssr_half_uniforms[1],
                    (uint32_t)sizeof(ssr_half_uniforms[0]),
                    sizeof(ssr_half_uniforms[0]),
                    ssr_half_samplers,
                    7u,
                    view_frames,
                    view_count
                )
                : btbh_gpu_scene_render_fullscreen_over(
                    command,
                    "BTBH SSR Half Upsample",
                    runtime->ssr_half_pipelines[BTBH_GPU_SCENE_SSR_HALF_UPSAMPLE],
                    radiance_cascades_post_input,
                    &ssr_half_uniforms[0],
                    (uint32_t)sizeof(ssr_half_uniforms[0]),
                    ssr_half_samplers,
                    7u,
                    render_scissor
                ));
            if (!ssr_half_ok) {
                btbh_gpu_scene_cancel_submission(window, command);
                free(bone_offsets);
                btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
                return report->result;
            }
            /* The history this frame leaves: its target, its views and render size, each view's half, its
               view-projection as drawn (the trace's block's: FSR 3's jitter in it) and its depth range (an orthographic
               one's: the length the shader's ssr_depth_range takes of the inverse's third column). */
            runtime->ssr_half_history = history_written;
            if (keeps_history) {
                runtime->ssr_half_history_views = view_count;
                runtime->ssr_half_history_render_width = render_width;
                runtime->ssr_half_history_render_height = render_height;
                for (uint32_t view_index = 0u; view_index < view_count && view_index < BTBH_GPU_SCENE_MAX_VIEWS;
                     ++view_index) {
                    const uint32_t slot = views_clipped ? 1u + view_index : 0u;
                    const float *inverse = ssr_half_uniforms[slot].inverse_view_projection;
                    runtime->ssr_half_previous_depth_range[view_index] =
                        sqrtf(inverse[8] * inverse[8] + inverse[9] * inverse[9] + inverse[10] * inverse[10]);
                    (void)memcpy(
                        runtime->ssr_half_history_planes[view_index],
                        view_frames[view_index].uv_plane,
                        sizeof(runtime->ssr_half_history_planes[view_index])
                    );
                    (void)memcpy(
                        runtime->ssr_half_previous_view_projection[view_index],
                        ssr_half_uniforms[slot].view_projection,
                        sizeof(runtime->ssr_half_previous_view_projection[view_index])
                    );
                }
            }
            /* (The ssr group, since 0.21.0: the three passes and the resolve before them where the SSAO ran it.) */
            if (!btbh_gpu_scene_cost_split(window, &command, BTBH_GPU_COST_GROUP_SSR, report)) {
                free(bone_offsets);
                return report->result;
            }
        }
        if (first_transparent_step && scene_distance_ready) {
            /* (RFC 0014: each view's distance from its own camera.) */
            BTBHGPUSceneDistanceUniforms distance_uniforms[BTBH_GPU_SCENE_MAX_VIEWS];
            SDL_zeroa(distance_uniforms);
            for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
                (void)memcpy(
                    distance_uniforms[view_index].inverse_view_projection,
                    view_frames[view_index].inverse_view_projection,
                    sizeof(distance_uniforms[view_index].inverse_view_projection)
                );
                distance_uniforms[view_index].camera_position[0] = views[view_index].position[0];
                distance_uniforms[view_index].camera_position[1] = views[view_index].position[1];
                distance_uniforms[view_index].camera_position[2] = views[view_index].position[2];
            }
            SDL_GPUTextureSamplerBinding distance_sampler;
            SDL_zero(distance_sampler);
            distance_sampler.texture = runtime->depth_texture;
            distance_sampler.sampler = runtime->scene_color_sampler;
            if (!(views_clipped
                    ? btbh_gpu_scene_render_fullscreen_views(
                        command,
                        "BTBH Scene Distance Views",
                        runtime->view_pipelines[BTBH_GPU_SCENE_VIEW_PIPELINE_DISTANCE],
                        runtime->scene_distance_texture,
                        false,
                        distance_uniforms,
                        (uint32_t)sizeof(distance_uniforms[0]),
                        sizeof(distance_uniforms[0]),
                        &distance_sampler,
                        1u,
                        view_frames,
                        view_count
                    )
                    : btbh_gpu_scene_render_fullscreen(
                        command,
                        "BTBH Scene Distance",
                        runtime->scene_distance_pipeline,
                        runtime->scene_distance_texture,
                        &distance_uniforms[0],
                        (uint32_t)sizeof(distance_uniforms[0]),
                        &distance_sampler,
                        1u,
                        render_scissor
                    ))) {
                btbh_gpu_scene_cancel_submission(window, command);
                free(bone_offsets);
                btbh_gpu_scene_error(
                    report,
                    BTBH_GPU_DEVICE_FAILURE,
                    SDL_GetError()
                );
                return report->result;
            }
        }
        if (transparency_phase == 1u && !before_volumes_step && volumes_active) {
            /* RFC 0019: the volumes over the opaque picture (the distance pass's time stays the transparent group's).
               (0.21.x: after the BEFORE_VOLUMES batches' pass, whose own split ended the transparent group's piece, the
               volumes are laid over them too, into the same target.) */
            if (!before_volumes_split &&
                !btbh_gpu_scene_cost_split(window, &command, BTBH_GPU_COST_GROUP_TRANSPARENT, report)) {
                free(bone_offsets);
                return report->result;
            }
            const uint64_t apply_started_ticks = SDL_GetTicksNS();
            const bool volume_reactive =
                temporal_active && setup.volume_quality >= (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
            if (!btbh_gpu_scene_encode_volume_apply(command, window, runtime, &setup, radiance_cascades_post_input,
                    volume_reactive, reactive_mask_written, view_frames, view_count, volume_frame.view_mask)) {
                btbh_gpu_scene_cancel_submission(window, command);
                free(bone_offsets);
                btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
                return report->result;
            }
            reactive_mask_written = reactive_mask_written || volume_reactive;
            volume_encode_milliseconds += (double)(SDL_GetTicksNS() - apply_started_ticks) / 1000000.0;
            if (!btbh_gpu_scene_cost_split(window, &command, BTBH_GPU_COST_GROUP_VOLUME, report)) {
                free(bone_offsets);
                return report->result;
            }
        }
        if (refraction_phase) {
            if (!btbh_gpu_scene_ensure_refraction_target(
                    window,
                    render_width,
                    render_height,
                    report
                )) {
                btbh_gpu_scene_cancel_submission(window, command);
                free(bone_offsets);
                return report->result;
            }
            /* The refracting batches see the scene as the transparent pass left it. */
            SDL_GPUBlitInfo refraction_copy;
            SDL_zero(refraction_copy);
            refraction_copy.source.texture = radiance_cascades_post_input;
            refraction_copy.source.w = render_width;
            refraction_copy.source.h = render_height;
            refraction_copy.destination.texture = runtime->refraction_texture;
            refraction_copy.destination.w = render_width;
            refraction_copy.destination.h = render_height;
            refraction_copy.load_op = SDL_GPU_LOADOP_DONT_CARE;
            refraction_copy.filter = SDL_GPU_FILTER_NEAREST;
            SDL_BlitGPUTexture(command, &refraction_copy);
        }
        SDL_GPUColorTargetInfo transparent_targets[2];
        SDL_zeroa(transparent_targets);
        transparent_targets[0].texture = radiance_cascades_post_input;
        transparent_targets[0].load_op = SDL_GPU_LOADOP_LOAD;
        transparent_targets[0].store_op = SDL_GPU_STOREOP_STORE;
        transparent_targets[1].texture = runtime->reactive_texture;
        /* The refraction pass adds to the transparent pass's reactive mask, and the transparent pass to the volumes'
           (RFC 0019; 0.21.x: and to the BEFORE_VOLUMES batches', which the first of the two passes clears). */
        transparent_targets[1].load_op = refraction_phase || reactive_mask_written
            ? SDL_GPU_LOADOP_LOAD
            : SDL_GPU_LOADOP_CLEAR;
        transparent_targets[1].store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo transparent_depth_target = depth_target;
        transparent_depth_target.load_op = SDL_GPU_LOADOP_LOAD;
        transparent_depth_target.stencil_load_op = SDL_GPU_LOADOP_LOAD;
        transparent_depth_target.cycle = false;
        SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(
            command,
            transparent_phase ? transparent_targets : color_targets,
            transparent_phase
                ? (temporal_active ? 2u : 1u)
                : color_target_count,
            transparent_phase ? &transparent_depth_target : &depth_target
        );
        if (pass == NULL) {
            btbh_gpu_scene_cancel_submission(window, command);
            free(bone_offsets);
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_DEVICE_FAILURE,
                SDL_GetError()
            );
            return report->result;
        }
        if (render_scissor != NULL) {
            /* A target view's rect: the opaque pass cleared every target whole; the draws shade the rect alone. */
            SDL_SetGPUScissor(pass, render_scissor);
        }
        const char *const pass_name =
            !transparent_phase
                ? "opaque"
                : (refraction_phase ? "refraction" : (before_volumes_step ? "before volumes" : "transparent"));
        btbh_gpu_scene_run_verify_begin_pass(run_verify, pass_name);
        SDL_GPUGraphicsPipeline *bound_model_pipeline = NULL;
        SDL_GPUBuffer *bound_index_buffer = NULL;
        /* RFC 0011: the vertex buffer bound last. */
        SDL_GPUBuffer *bound_vertex_buffer = NULL;
        /* RFC 0014: the pass holds every view in turn, each clipped to its half, with its own frame block, batches,
           order and maps; a view's first batch binds and pushes all it needs. Under BTBH_GPU_COST_LOG's split frames a
           second view draws in a pass of its own (the targets loaded), so that the log times the views apart. */
        const bool view_cost_split = view_count > 1u && btbh_gpu_cost_split_device != NULL;
        for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
        BTBHGPUSceneViewFrame *const view_frame = &view_frames[view_index];
        const uint64_t view_started_ticks = SDL_GetTicksNS();
        /* (Since 0.19.1 a view's time leaves out the cost log's split before the second view.) */
        const uint64_t view_waited = btbh_gpu_cost_waited_nanoseconds;
        if (view_index > 0u && view_cost_split) {
            SDL_EndGPURenderPass(pass);
            if (!btbh_gpu_scene_cost_split(
                    window,
                    &command,
                    transparent_phase
                        ? BTBH_GPU_COST_GROUP_TRANSPARENT
                        : BTBH_GPU_COST_GROUP_MAIN,
                    report
                )) {
                free(bone_offsets);
                return report->result;
            }
            const SDL_GPUColorTargetInfo *phase_targets = transparent_phase ? transparent_targets : color_targets;
            const uint32_t phase_target_count = transparent_phase
                ? (temporal_active ? 2u : 1u)
                : color_target_count;
            SDL_GPUColorTargetInfo continued_targets[6];
            SDL_zeroa(continued_targets);
            for (uint32_t target = 0u; target < phase_target_count; ++target) {
                continued_targets[target] = phase_targets[target];
                continued_targets[target].load_op = SDL_GPU_LOADOP_LOAD;
                continued_targets[target].cycle = false;
            }
            SDL_GPUDepthStencilTargetInfo continued_depth =
                transparent_phase ? transparent_depth_target : depth_target;
            continued_depth.load_op = SDL_GPU_LOADOP_LOAD;
            continued_depth.stencil_load_op = SDL_GPU_LOADOP_LOAD;
            continued_depth.cycle = false;
            pass = SDL_BeginGPURenderPass(command, continued_targets, phase_target_count, &continued_depth);
            if (pass == NULL) {
                btbh_gpu_scene_cancel_submission(window, command);
                free(bone_offsets);
                btbh_gpu_scene_error(
                    report,
                    BTBH_GPU_DEVICE_FAILURE,
                    SDL_GetError()
                );
                return report->result;
            }
            btbh_gpu_scene_run_verify_begin_pass(run_verify, pass_name);
            bound_model_pipeline = NULL;
            bound_index_buffer = NULL;
            bound_vertex_buffer = NULL;
        }
        /* RFC 0009: the world-detail table whose block the fragment uniform slot 2 holds in this pass. Pushed data
           stays for the command buffer's later draws, and only table batches read the slot, so a run of batches
           sharing a table pushes its 400 bytes once. */
        const BTBHGPUSceneWorldDetailTable *pushed_table = NULL;
        /* RFC 0020: whether fragment uniform slot 3 holds the cover's block in this pass (pushed before the first
           covered batch; only covered batches read it). */
        bool cover_pushed = false;
        /* RFC 0012: the height lift whose block the vertex uniform slot 1 holds in this pass, pushed as the table's
           is: once per run of lifted batches sharing it. */
        const BTBHGPUSceneHeightLift *pushed_lift = NULL;
        /* RFC 0013: the lit particles' block, the same for every one in the pass (RFC 0014: in the view), and whether
           fragment uniform slot 1 holds it (every other batch pushes its own block there). */
        BTBHGPUSceneParticleFrameUniforms particle_frame;
        SDL_zero(particle_frame);
        bool particle_frame_pushed = false;
        if (transparent_phase && setup.lit_particles_active) {
            btbh_gpu_scene_particle_frame(
                runtime,
                post,
                view_frame->inverse_view_projection,
                render_width,
                render_height,
                scene_distance_ready,
                hdr_composite_active,
                radiance_cascades_lit,
                setup.particle_shadow_active,
                &particle_frame
            );
        }
        /* RFC 0011: the batch whose state the pass holds (phase 1b; NULL before the first draw and after a skinned
           geometry), and the frame's part of both uniform blocks, filled once a pass (phase 1c; RFC 0014: once a view):
           each batch writes its own fields over it before it pushes them. */
        const BTBHGPUSceneGeometryBatch *run_batch = NULL;
        BTBHGPUSceneUniforms uniforms;
        BTBHGPUSceneFragmentUniforms fragment_uniforms;
        btbh_gpu_scene_frame_uniforms(
            runtime,
            lighting,
            view_frame->lighting,
            post,
            &setup,
            view_frame->view_projection,
            views[view_index].right,
            views[view_index].up,
            views[view_index].position,
            view_frame->previous_view_projection,
            previous_world_curvature,
            temporal_controls,
            temporal_lod_bias,
            view_frame->clip_plane,
            view_frame->sun_matrix,
            view_frame->spot_matrix,
            &uniforms,
            &fragment_uniforms
        );
        SDL_InsertGPUDebugLabel(
            command,
            !transparent_phase
                ? "BTBH Opaque Draws"
                : (refraction_phase
                    ? "BTBH Refraction Draws"
                    : (before_volumes_step
                        ? "BTBH Forward Transparent Draws (before volumes)"
                        : "BTBH Forward Transparent Draws"))
        );
        /* RFC 0019 (0.21.x): this view draws its BEFORE_VOLUMES batches apart, in the pass before the volumes' apply
           (it draws volumes on a frame that parts them), and its other transparent batches in the pass after it. A view
           that draws no volumes draws them all in the second pass, in their order, and nothing in the first. */
        const bool view_before_volumes =
            before_volumes_split && (volume_frame.view_mask & (1u << view_index)) != 0u;
        uint32_t geometry_cursor = 0u;
        /* Sorted, the opaque pass walks its own batches in their order (the view's), each from its first geometry's
           place among the prepared ones; otherwise every pass walks all batches as given. */
        const bool phase_ordered = opaque_sorted && !transparent_phase;
        const uint32_t phase_batch_count =
            phase_ordered ? view_frame->opaque_order_count : batch_count;
        for (uint32_t phase_index = 0u;
             phase_index < phase_batch_count;
             ++phase_index) {
        const uint32_t batch_index = phase_ordered
            ? view_frame->opaque_order[phase_index]
            : phase_index;
        if (phase_ordered) {
            geometry_cursor = runtime->opaque_geometry_base[batch_index];
        }
        const BTBHGPUSceneGeometryBatch *batch = &batches[batch_index];
        SDL_GPUBuffer *batch_instance_buffer =
            batch->instance_buffer != NULL
                ? batch->instance_buffer->buffer
                : transient_instance_buffer;
        const uint32_t geometry_count =
            batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                ? batch->model->primitive_count
                : 1u;
        /* (RFC 0014: the view's instances count each batch it draws once.) */
        bool batch_drawn_in_view = false;
        for (uint32_t geometry_index = 0u;
             geometry_index < geometry_count;
            ++geometry_index) {
            if (!btbh_gpu_scene_batch_uses_geometry(
                    batch,
                    geometry_index
                )) {
                continue;
            }
            const uint32_t bone_offset =
                bone_offsets[geometry_cursor];
            const uint32_t previous_bone_offset =
                bone_offsets[prepared_geometry_count + geometry_cursor];
            geometry_cursor += 1u;
            const bool batch_refracts =
                batch->surface_variant == BTBH_GPU_SCENE_SURFACE_REFRACT;
            const uint32_t batch_transparency_phase =
                batch_refracts
                    ? BTBH_GPU_SCENE_TRANSPARENCY_COUNT
                    : (btbh_gpu_scene_uses_transparent_pass(
                          batch->blend_mode,
                          batch->transparency_enabled != 0u
                      ) ? 1u : 0u);
            /* (RFC 0019, 0.21.x: in a view that parts them, the BEFORE_VOLUMES batches draw in the first transparent
               pass alone, and the others in the second. Only a batch the transparent pass draws may carry the bit.) */
            const bool drawn_before_volumes =
                (batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES) != 0u && view_before_volumes;
            if ((scene_visibility != NULL &&
                 scene_visibility[batch_index] == 0u) ||
                (view_frame->visibility != NULL &&
                 view_frame->visibility[batch_index] == 0u) ||
                batch_transparency_phase != transparency_phase ||
                (transparency_phase == 1u && drawn_before_volumes != before_volumes_step)) {
                continue;
            }
            const bool animated = bone_offset != UINT32_MAX;
            /* RFC 0011 phase 1b: a geometry whose batch continues the run (btbh_gpu_scene_batch_continues_run) finds
               its uniforms, stencil reference, pipeline, storage buffers and samplers bound by the run's first batch,
               and binds only its vertex and index buffers. */
            const bool continues_run =
                runs_enabled &&
                !animated &&
                run_batch != NULL &&
                (run_batch == batch ||
                 btbh_gpu_scene_batch_continues_opaque_run(run_batch, batch, setup.cover, setup.prepass,
                     view_before_volumes));
            /* BTBH_GPU_SCENE_RUNS=verify: a draw that continues the run rebuilds its state and compares it. */
            const bool run_check = continues_run && run_verify != NULL;
            if (continues_run) {
                telemetry->geometry_run_draw_count += 1u;
                if (detailed_prepare_telemetry) {
                    telemetry->geometry_pipeline_bind_skip_count += 1u;
                }
            }
            if (!continues_run || run_check) {
                btbh_gpu_scene_run_verify_draw(run_verify, batch_index, run_check);
                uniforms.material_color[0] =
                    (float)batch->albedo_red / 255.0f;
                uniforms.material_color[1] =
                    (float)batch->albedo_green / 255.0f;
                uniforms.material_color[2] =
                    (float)batch->albedo_blue / 255.0f;
                uniforms.material_color[3] =
                    (float)batch->albedo_alpha / 255.0f;
                uniforms.uv_transform[0] = batch->uv_scale_x;
                uniforms.uv_transform[1] = batch->uv_scale_y;
                uniforms.uv_transform[2] = batch->uv_offset_x;
                uniforms.uv_transform[3] = batch->uv_offset_y;
                uniforms.bone_offset = animated ? bone_offset : 0u;
                uniforms.previous_bone_offset =
                    animated ? previous_bone_offset : 0u;
                uniforms.billboard_mode =
                    (uint32_t)batch->billboard_mode;
                /* RFC 0013: BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT (0 for every other batch, as the reserved word was). */
                uniforms.instance_uv_rect = btbh_gpu_particle_uv_rect(batch) ? 1u : 0u;
                uniforms.unlit_enabled =
                    (uint32_t)batch->unlit_enabled;
                uniforms.surface_variant =
                    (uint32_t)batch->surface_variant;
                uniforms.surface_controls[0] =
                    batch->surface_time;
                (void)memcpy(
                    uniforms.surface_parameters0,
                    batch->surface_parameters0,
                    sizeof(uniforms.surface_parameters0)
                );
                (void)memcpy(
                    uniforms.surface_parameters1,
                    batch->surface_parameters1,
                    sizeof(uniforms.surface_parameters1)
                );
                /* Persistent instances (the static city) have no motion of their own. */
                const bool batch_motion =
                    temporal_motion_ready && batch->instance_buffer == NULL;
                uniforms.temporal_controls[2] = batch_motion ? 1.0f : 0.0f;
                btbh_gpu_scene_run_push_vertex_uniforms(
                    run_verify,
                    command,
                    0u,
                    &uniforms,
                    sizeof(uniforms),
                    &btbh_gpu_scene_run_vertex_layout
                );
                /* (RFC 0013: a lit particle without a normal_texture is flat; the fallback's rg is 127/255.) */
                fragment_uniforms.material_factors[0] =
                    btbh_gpu_particle_lit(batch) && batch->normal_texture == NULL
                        ? 0.0f
                        : batch->normal_scale;
                fragment_uniforms.material_factors[1] =
                    batch->occlusion;
                fragment_uniforms.material_factors[2] =
                    batch->roughness;
                fragment_uniforms.material_factors[3] =
                    batch->metalness;
                fragment_uniforms.emission_color_energy[0] =
                    (float)batch->emission_red / 255.0f;
                fragment_uniforms.emission_color_energy[1] =
                    (float)batch->emission_green / 255.0f;
                fragment_uniforms.emission_color_energy[2] =
                    (float)batch->emission_blue / 255.0f;
                fragment_uniforms.emission_color_energy[3] =
                    batch->emission_energy;
                fragment_uniforms.unlit_enabled =
                    uniforms.unlit_enabled |
                    (batch->rc_receiver != 0u ? 4u : 0u) |
                    (hbao_active
                        ? 32u | ((uint32_t)batch->ssao_mode << 3u)
                        : 0u) |
                    (ssr_surface_reflectivity ? 64u : 0u) |
                    (scene_ambient_targets &&
                     !btbh_gpu_scene_batch_keeps_cascades_look(batch, cascades_fast_unlit)
                        ? (scene_contact_targets ? 128u | 1024u : 128u)
                        : 0u) |
                    ((batch->flags &
                      BTBH_GPU_SCENE_BATCH_RECEIVES_NO_SPOT_SHADOW) != 0u
                        ? 256u
                        : 0u) |
                    /* BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR (since 0.11.0): the instance's custom x scales its
                       light (production_light_factor.hlsli; the fast unlit shader reads it too). */
                    (btbh_gpu_scene_light_factor(batch) ? 512u : 0u);
                /* RFC 0016: a prepassed batch's cut-off is 0 (refused above it), so the scene shader's discard could
                   only take a fragment whose albedo alpha is negative (host data), and one the prepass drew would leave
                   its depth with no colour: a hole. -FLT_MAX keeps every finite alpha (finite, unlike an infinity, under
                   Metal's fast math too); what it leaves is an alpha of -inf: a host's -inf, or a negative product past
                   -FLT_MAX (a vertex alpha times an instance alpha of about 1.8e19 each), absurd inputs. The batch's
                   own run (btbh_gpu_scene_batch_continues_opaque_run) pushes it. */
                fragment_uniforms.alpha_cutoff = btbh_gpu_scene_batch_prepassed(&setup, batch)
                    ? -FLT_MAX
                    : batch->alpha_cutoff;
                fragment_uniforms.surface_variant =
                    batch->surface_variant ==
                            BTBH_GPU_SCENE_SURFACE_SOFT_PARTICLE &&
                        !(transparent_phase && scene_distance_ready)
                        ? (uint32_t)BTBH_GPU_SCENE_SURFACE_NONE
                        : (uint32_t)batch->surface_variant;
                fragment_uniforms.surface_time =
                    batch->surface_time;
                (void)memcpy(
                    fragment_uniforms.surface_parameters0,
                    batch->surface_parameters0,
                    sizeof(fragment_uniforms.surface_parameters0)
                );
                (void)memcpy(
                    fragment_uniforms.surface_parameters1,
                    batch->surface_parameters1,
                    sizeof(fragment_uniforms.surface_parameters1)
                );
                if (batch_refracts) {
                    /* Reserved for the host: 1 tells the shader the normal slot carries the scene's distance. */
                    fragment_uniforms.surface_parameters1[3] =
                        scene_distance_ready ? 1.0f : 0.0f;
                }
                /* The reactive mask's scale: the frame's, unless this batch stays out of the mask (a
                   transparent layer that should be accumulated like the opaque scene, such as ground
                   detail drawn over its base). The shader writes the mask only for a positive scale (at
                   zero the pass's second target keeps the shading's ambient term), so "none" is a scale
                   too small to reach the mask's first step (1/255 of full alpha). */
                fragment_uniforms.procedural_controls[2] =
                    transparent_phase && temporal_active
                        ? (batch->reactive_mode == BTBH_GPU_SCENE_REACTIVE_NONE
                            ? BTBH_GPU_SCENE_REACTIVE_NONE_SCALE
                            : post->temporal_reactive_scale)
                        : 0.0f;
                (void)memcpy(
                    fragment_uniforms.detail_parameters,
                    batch->detail_parameters,
                    sizeof(fragment_uniforms.detail_parameters)
                );
                btbh_gpu_scene_run_push_fragment_uniforms(
                    run_verify,
                    command,
                    0u,
                    &fragment_uniforms,
                    shadows_active
                        ? (uint32_t)sizeof(fragment_uniforms)
                        : (uint32_t)offsetof(
                            BTBHGPUSceneFragmentUniforms,
                            directional_shadow_view_projection
                        ),
                    &btbh_gpu_scene_run_fragment_layout
                );
                BTBHGPUSceneStencilVariant stencil_variant;
                if (!btbh_gpu_scene_stencil_variant(
                        batch,
                        &stencil_variant
                    )) {
                    SDL_EndGPURenderPass(pass);
                    btbh_gpu_scene_cancel_submission(window, command);
                    free(bone_offsets);
                    btbh_gpu_scene_error(
                        report,
                        BTBH_GPU_INVALID_ARGUMENT,
                        "Unsupported GPU scene stencil material state"
                    );
                    return report->result;
                }
                btbh_gpu_scene_run_set_stencil_reference(
                    run_verify,
                    pass,
                    batch->stencil_reference
                );
                /* RFC 0019: an IN_VOLUMES batch the lit particle or the fast unlit shader draws, on a frame whose views
                   draw volumes, takes their _volumes variant. */
                const bool batch_volume_variant =
                    volume_in_mode != (uint8_t)BTBH_VOLUME_IN_NONE &&
                    transparent_phase &&
                    (batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES) != 0u &&
                    ((!animated && btbh_gpu_particle_lit(batch)) ||
                     btbh_gpu_scene_batch_fast_unlit(batch, radiance_cascades_active, cascades_fast_unlit));
                /* RFC 0016: a prepassed batch draws with LESS_EQUAL and no depth writes: it shades where the depth its
                   prepass wrote is its own, and leaves that depth as it is. BTBH_DEBUG_PREPASS=2 (the erosion finder):
                   with depth writes, from the ordinary LESS_EQUAL pipeline (a copy of the batch at LESS_EQUAL). Where
                   the two passes agree that writes the depth already there, so the frame is the same to the byte; a
                   pixel the opaque pass covers and the prepass didn't then keeps the flagged surface's depth, where
                   without it a farther surface drawn later shows through (erosion). */
                const bool prepassed_batch = btbh_gpu_scene_batch_prepassed(&setup, batch);
                const bool erosion_finder =
                    prepassed_batch && setup.prepass_debug == BTBH_GPU_SCENE_PREPASS_DEBUG_EROSION;
                BTBHGPUSceneGeometryBatch erosion_batch;
                if (erosion_finder) {
                    erosion_batch = *batch;
                    erosion_batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
                }
                SDL_GPUGraphicsPipeline *model_pipeline = prepassed_batch && !erosion_finder
                    ? *btbh_gpu_scene_prepassed_pipeline_slot(
                        window->scene_runtime,
                        phase_auxiliary_geometry_outputs,
                        temporal_active,
                        radiance_cascades_active,
                        shadows_active,
                        omni_shadows_active,
                        batch,
                        btbh_gpu_scene_batch_cover_variant(setup.cover, batch),
                        setup.lean_set
                    )
                    : *btbh_gpu_scene_pipeline_slot(
                        window->scene_runtime,
                        phase_auxiliary_geometry_outputs,
                        temporal_active,
                        radiance_cascades_active,
                        cascades_fast_unlit,
                        shadows_active,
                        omni_shadows_active,
                        animated,
                        erosion_finder ? &erosion_batch : batch,
                        stencil_variant,
                        btbh_gpu_scene_batch_cover_variant(setup.cover, batch),
                        batch_volume_variant,
                        setup.lean_set
                    );
                if (run_check) {
                    btbh_gpu_scene_run_verify_pipeline(run_verify, model_pipeline, bound_model_pipeline);
                } else if (model_pipeline != bound_model_pipeline) {
                    SDL_BindGPUGraphicsPipeline(pass, model_pipeline);
                    bound_model_pipeline = model_pipeline;
                    if (detailed_prepare_telemetry) {
                        telemetry->geometry_pipeline_bind_count += 1u;
                    }
                } else if (detailed_prepare_telemetry) {
                    telemetry->geometry_pipeline_bind_skip_count += 1u;
                }
                /* The motion slot takes the instance buffer when the draw has no motion; the shader
                   then never reads it. */
                SDL_GPUBuffer *batch_motion_buffer = batch_motion
                    ? motion_buffer
                    : batch_instance_buffer;
                if (animated) {
                    SDL_GPUBuffer *storage_buffers[3] = {
                        batch_instance_buffer,
                        bone_buffer,
                        batch_motion_buffer
                    };
                    btbh_gpu_scene_run_bind_vertex_storage_buffers(
                        run_verify,
                        pass,
                        storage_buffers,
                        3u
                    );
                } else {
                    SDL_GPUBuffer *storage_buffers[2] = {
                        batch_instance_buffer,
                        batch_motion_buffer
                    };
                    btbh_gpu_scene_run_bind_vertex_storage_buffers(
                        run_verify,
                        pass,
                        storage_buffers,
                        2u
                    );
                    if (btbh_gpu_height_lift_active(batch)) {
                        /* RFC 0012: the lifted vertex shader's heightfield and block (an unlifted batch binds
                           neither; its shader reads neither). */
                        const BTBHGPUTexture *field = batch->height_lift->heightfield;
                        SDL_GPUTextureSamplerBinding field_binding;
                        SDL_zero(field_binding);
                        field_binding.texture = field->texture;
                        field_binding.sampler = field->sampler;
                        btbh_gpu_scene_run_bind_vertex_samplers(run_verify, pass, &field_binding, 1u);
                        if (batch->height_lift != pushed_lift) {
                            BTBHGPUHeightLiftUniforms lift_uniforms;
                            btbh_gpu_height_lift_pack(batch->height_lift, field->width, field->height, &lift_uniforms);
                            btbh_gpu_scene_run_push_vertex_uniforms(
                                run_verify,
                                command,
                                1u,
                                &lift_uniforms,
                                (uint32_t)sizeof(lift_uniforms),
                                &btbh_gpu_scene_run_lift_layout
                            );
                            if (!run_check) {
                                pushed_lift = batch->height_lift;
                            }
                        }
                    }
                }
                BTBHGPUTexture *texture = batch->albedo_texture != NULL
                    ? batch->albedo_texture
                    : window->scene_runtime->fallback_texture;
                BTBHGPUTexture *emission_texture =
                    batch->emission_texture != NULL
                        ? batch->emission_texture
                        : window->scene_runtime->fallback_texture;
                BTBHGPUTexture *normal_texture =
                    batch->normal_texture != NULL
                        ? batch->normal_texture
                        : window->scene_runtime->normal_fallback_texture;
                BTBHGPUTexture *orm_texture =
                    batch->orm_texture != NULL
                        ? batch->orm_texture
                        : window->scene_runtime->fallback_texture;
                SDL_GPUTextureSamplerBinding volume_bindings[5];
                SDL_zeroa(volume_bindings);
                if (btbh_gpu_particle_lit(batch)) {
                    /* RFC 0013: the lit particle's textures (production_particle_lit.frag's), and the pass's particle
                       block in fragment slot 1 when another batch's block took it since. */
                    btbh_gpu_scene_bind_lit_particle(
                        run_verify,
                        pass,
                        runtime,
                        texture,
                        normal_texture,
                        emission_texture,
                        scene_distance_ready,
                        radiance_cascades_lit,
                        shadows_active,
                        omni_shadows_active,
                        setup.particle_shadow_active,
                        view_frame->sun_map,
                        view_frame->spot_map,
                        view_frame->transmittance_map,
                        volume_bindings,
                        batch_volume_variant
                            ? btbh_gpu_scene_volume_in_bindings(window, runtime, view_index, volume_in_mode,
                                volume_bindings)
                            : 0u
                    );
                    if (batch_volume_variant) {
                        BTBHVolumeInUniforms in_uniforms = runtime->volumes.in_uniforms[view_index];
                        in_uniforms.frame[1] = btbh_gpu_scene_volume_in_blend(batch);
                        btbh_gpu_scene_run_push_fragment_uniforms(
                            run_verify,
                            command,
                            2u,
                            &in_uniforms,
                            (uint32_t)sizeof(in_uniforms),
                            &btbh_gpu_scene_run_volume_in_layout
                        );
                        /* (Fragment slot 2 held the last table batch's entries: the next one pushes its own again.) */
                        if (!run_check) {
                            pushed_table = NULL;
                        }
                    }
                    if (!particle_frame_pushed) {
                        btbh_gpu_scene_run_push_fragment_uniforms(
                            run_verify,
                            command,
                            1u,
                            &particle_frame,
                            (uint32_t)sizeof(particle_frame),
                            &btbh_gpu_scene_run_particle_layout
                        );
                        if (!run_check) {
                            particle_frame_pushed = true;
                        }
                    }
                } else {
                    SDL_GPUTextureSamplerBinding samplers[16];
                    SDL_zeroa(samplers);
                    samplers[0].texture = texture->texture;
                    samplers[0].sampler = texture->sampler;
                    samplers[1].texture = emission_texture->texture;
                    samplers[1].sampler = emission_texture->sampler;
                    samplers[2].texture = normal_texture->texture;
                    samplers[2].sampler = normal_texture->sampler;
                    if (transparent_phase &&
                        scene_distance_ready &&
                        batch->surface_variant ==
                            BTBH_GPU_SCENE_SURFACE_SOFT_PARTICLE) {
                        /* A soft particle has no normal map; the slot carries the scene's distance. */
                        samplers[2].texture = runtime->scene_distance_texture;
                        samplers[2].sampler = runtime->scene_color_sampler;
                    }
                    if (batch_refracts) {
                        /* Refraction samples no material: the albedo slot carries the scene copy, the normal
                           slot the scene's distance. */
                        samplers[0].texture = runtime->refraction_texture;
                        samplers[0].sampler = runtime->scene_color_sampler;
                        if (scene_distance_ready) {
                            samplers[2].texture = runtime->scene_distance_texture;
                            samplers[2].sampler = runtime->scene_color_sampler;
                        }
                    }
                    samplers[3].texture = orm_texture->texture;
                    samplers[3].sampler = orm_texture->sampler;
                    samplers[4].texture = runtime->brdf_lut_texture;
                    samplers[4].sampler = runtime->brdf_lut_sampler;
                    /* (RFC 0014: the view's sun and spot maps, view 0's or its own.) */
                    samplers[5].texture = view_frame->sun_map;
                    samplers[5].sampler =
                        runtime->directional_shadow_sampler;
                    samplers[6].texture =
                        runtime->directional_shadow_textures[1];
                    samplers[6].sampler =
                        runtime->directional_shadow_sampler;
                    samplers[7].texture = view_frame->spot_map;
                    samplers[7].sampler =
                        runtime->directional_shadow_sampler;
                    /* The primary map again, through the comparison sampler (the soft sun shadow filter's taps, and
                       since 0.23.0 BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF's); a test's zero map in its place
                       (btbh_gpu_scene_set_shadow_compare_test, NULL but in btbh_gpu_scene_shadow_pcf_smoke). */
                    SDL_GPUTexture *compare_test_texture =
                        btbh_gpu_scene_shadow_compare_test_texture(window->device->gpu);
                    samplers[8].texture = compare_test_texture != NULL
                        ? compare_test_texture
                        : view_frame->sun_map;
                    samplers[8].sampler =
                        runtime->directional_shadow_compare_sampler;
                    if (omni_shadows_active) {
                        samplers[9].texture = runtime->omni_shadow_texture;
                        samplers[9].sampler =
                            runtime->directional_shadow_sampler;
                    }
                    /* Each variant's textures, then an SDF terrain's dig mask (RFC 0007), then the world detail's three
                       (RFC 0008) and the world-detail table's array (RFC 0009; these four not in the fast unlit shader),
                       with their placement in the fragment uniform slot 1, and a table's entries in slot 2. */
                    const bool batch_fast_unlit = btbh_gpu_scene_batch_fast_unlit(
                        batch,
                        radiance_cascades_active,
                        cascades_fast_unlit
                    );
                    /* RFC 0022: a lean frame's lit batch binds the lean files' list: the first five, the lean set's
                       shadow map through the comparison sampler (the sun's, a test's zero map in its place as above, or
                       the spot's own; none unshadowed), the dig mask, and since 0.25.0 the baked surface detail; none
                       of the world detail's or the table's, and no cover. */
                    const bool batch_lean = setup.lean_set != (uint8_t)BTBH_GPU_SCENE_LEAN_OFF && !batch_fast_unlit;
                    if (batch_lean && setup.lean_set != (uint8_t)BTBH_GPU_SCENE_LEAN_UNSHADOWED) {
                        samplers[5].texture = setup.lean_set == (uint8_t)BTBH_GPU_SCENE_LEAN_SUN
                            ? (compare_test_texture != NULL ? compare_test_texture : view_frame->sun_map)
                            : view_frame->spot_map;
                        samplers[5].sampler = runtime->directional_shadow_compare_sampler;
                    }
                    const uint32_t material_sampler_count =
                        batch_fast_unlit
                            ? 2u
                            : (batch_lean
                                ? btbh_gpu_scene_lean_sampler_count(setup.lean_set) - 2u
                                : (shadows_active
                                    ? (omni_shadows_active ? 10u : 9u)
                                    : 5u));
                    const BTBHGPUSdfTerrainMaskBinding *dig = &runtime->dig_bindings[batch_index];
                    samplers[material_sampler_count] = btbh_gpu_scene_dig_sampler(runtime, dig);
                    uint32_t bound_sampler_count = material_sampler_count + 1u;
                    if (batch_lean) {
                        /* RFC 0022 phase 2: the device's baked surface detail, which the runtime's first lean
                           pipeline took (the fallback array stands in only if it is somehow missing). */
                        const bool detail_held =
                            runtime->lean_detail_held && window->device->lean_detail_texture != NULL;
                        samplers[bound_sampler_count].texture = detail_held
                            ? window->device->lean_detail_texture
                            : runtime->fallback_array_texture->texture;
                        samplers[bound_sampler_count].sampler = detail_held
                            ? window->device->lean_detail_sampler
                            : runtime->fallback_array_texture->sampler;
                        bound_sampler_count += 1u;
                    }
                    BTBHGPUSceneBatchExtensionUniforms extension_uniforms;
                    btbh_gpu_scene_dig_uniforms(dig, &extension_uniforms.dig_mask);
                    btbh_gpu_world_detail_pack(
                        batch,
                        extension_uniforms.world_detail_tiles,
                        extension_uniforms.world_detail_controls,
                        extension_uniforms.world_detail_mode
                    );
                    /* RFC 0020: the batch's cover in world_detail_mode.z (its layer when that layer is on, else 0:
                       the shader runs none of the cover), and the window's layers in fragment slot 3 before the pass's
                       first covered batch. (A covered batch never takes the fast unlit shader: a batch it would draw
                       ignores its bits.) */
                    extension_uniforms.world_detail_mode[2] = batch_lean
                        ? 0u
                        : btbh_gpu_scene_cover_mode(setup.cover, batch, transparent_phase);
                    /* (0.19.1: the batch's colour factor for a layer with BATCH_TINT; 0, as before, otherwise.) */
                    extension_uniforms.world_detail_mode[3] = btbh_cover_batch_tint(
                        setup.cover,
                        batch,
                        extension_uniforms.world_detail_mode[2]
                    );
                    if (extension_uniforms.world_detail_mode[2] != 0u && !cover_pushed) {
                        btbh_gpu_scene_run_push_fragment_uniforms(
                            run_verify,
                            command,
                            3u,
                            &setup.cover_uniforms,
                            (uint32_t)sizeof(setup.cover_uniforms),
                            &btbh_gpu_scene_run_cover_layout
                        );
                        if (!run_check) {
                            cover_pushed = true;
                        }
                    }
                    if (!batch_fast_unlit && !batch_lean) {
                        btbh_gpu_scene_world_detail_samplers(runtime, batch, &samplers[bound_sampler_count]);
                        bound_sampler_count += 3u;
                        const BTBHGPUTexture *maps = btbh_gpu_world_detail_table_active(batch)
                            ? batch->world_detail_table->map_layers
                            : runtime->fallback_array_texture;
                        samplers[bound_sampler_count].texture = maps->texture;
                        samplers[bound_sampler_count].sampler = maps->sampler;
                        bound_sampler_count += 1u;
                        if (shadows_active) {
                            /* RFC 0013 phase 2: the particle transmittance map (particle_shadow 2), or the fallback,
                               never sampled, in the shadowed variants' last slot. */
                            const bool ground_reads_map =
                                setup.particle_shadow_active &&
                                (setup.particle_shadow & BTBH_GPU_SCENE_PARTICLE_SHADOW_READERS) ==
                                    BTBH_GPU_SCENE_PARTICLE_SHADOW_GROUND;
                            samplers[bound_sampler_count].texture = ground_reads_map
                                ? view_frame->transmittance_map
                                : runtime->fallback_texture->texture;
                            samplers[bound_sampler_count].sampler = ground_reads_map
                                ? runtime->directional_shadow_sampler
                                : runtime->fallback_texture->sampler;
                            bound_sampler_count += 1u;
                        }
                        if (btbh_gpu_world_detail_table_active(batch) && batch->world_detail_table != pushed_table) {
                            /* Only a table batch pushes the block, when its table isn't the one pushed last; the others
                               never read the slot. */
                            BTBHGPUWorldDetailTableUniforms table_uniforms;
                            btbh_gpu_world_detail_table_pack(batch->world_detail_table, &table_uniforms);
                            btbh_gpu_scene_run_push_fragment_uniforms(
                                run_verify,
                                command,
                                2u,
                                &table_uniforms,
                                (uint32_t)sizeof(table_uniforms),
                                &btbh_gpu_scene_run_table_layout
                            );
                            if (!run_check) {
                                pushed_table = batch->world_detail_table;
                            }
                        }
                    }
                    if (batch_fast_unlit && batch_volume_variant) {
                        /* RFC 0019: the fast unlit IN_VOLUMES variant's textures after the dig mask, and its block. */
                        bound_sampler_count += btbh_gpu_scene_volume_in_bindings(window, runtime, view_index,
                            volume_in_mode, &samplers[bound_sampler_count]);
                        BTBHVolumeInUniforms in_uniforms = runtime->volumes.in_uniforms[view_index];
                        in_uniforms.frame[1] = btbh_gpu_scene_volume_in_blend(batch);
                        btbh_gpu_scene_run_push_fragment_uniforms(
                            run_verify,
                            command,
                            2u,
                            &in_uniforms,
                            (uint32_t)sizeof(in_uniforms),
                            &btbh_gpu_scene_run_volume_in_layout
                        );
                        /* (Fragment slot 2 held the last table batch's entries: the next one pushes its own again.) */
                        if (!run_check) {
                            pushed_table = NULL;
                        }
                    }
                    btbh_gpu_scene_run_push_fragment_uniforms(
                        run_verify,
                        command,
                        1u,
                        &extension_uniforms,
                        batch_fast_unlit
                            ? (uint32_t)sizeof(extension_uniforms.dig_mask)
                            : (uint32_t)sizeof(extension_uniforms),
                        &btbh_gpu_scene_run_extension_layout
                    );
                    btbh_gpu_scene_run_bind_fragment_samplers(
                        run_verify,
                        pass,
                        samplers,
                        bound_sampler_count
                    );
                    if (!run_check) {
                        particle_frame_pushed = false;
                    }
                }
                if (run_check) {
                    run_verify->checking = false;
                } else {
                    run_batch = animated ? NULL : batch;
                }
            }
            const BTBHGPUSceneGeometryDraw geometry =
                btbh_gpu_scene_geometry_draw(batch, geometry_index);
            SDL_GPUBuffer *vertex_buffer = geometry.vertex_buffer;
            SDL_GPUBuffer *index_buffer = geometry.index_buffer;
            const uint32_t vertex_count = geometry.vertex_count;
            const uint32_t index_count = geometry.index_count;
            const uint32_t first_index = geometry.first_index;
            const int32_t vertex_base = geometry.vertex_base;
            if (vertex_buffer != bound_vertex_buffer) {
                SDL_GPUBufferBinding vertex_binding;
                SDL_zero(vertex_binding);
                vertex_binding.buffer = vertex_buffer;
                SDL_BindGPUVertexBuffers(
                    pass,
                    0u,
                    &vertex_binding,
                    1u
                );
                bound_vertex_buffer = vertex_buffer;
            }
            if (btbh_gpu_cost_skips_model(
                    batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                        ? batch->model
                        : NULL
                )) {
                /* BTBH_GPU_COST_SKIP_MODEL: not drawn (measurement). */
            } else if (index_buffer != NULL && index_count > 0u) {
                /* SDL tracks every index bind with a scan of the buffers the command buffer used so far, and the
                   binding outlives pipeline changes within a pass: consecutive draws of one geometry (a model's
                   instance ranges, an enemy's batches) bind it once (2026-10-17). */
                if (index_buffer != bound_index_buffer) {
                    SDL_GPUBufferBinding index_binding;
                    SDL_zero(index_binding);
                    index_binding.buffer = index_buffer;
                    SDL_BindGPUIndexBuffer(
                        pass,
                        &index_binding,
                        SDL_GPU_INDEXELEMENTSIZE_32BIT
                    );
                    bound_index_buffer = index_buffer;
                }
                SDL_DrawGPUIndexedPrimitives(
                    pass,
                    index_count,
                    batch->instance_count,
                    first_index,
                    vertex_base,
                    batch->first_instance
                );
            } else {
                SDL_DrawGPUPrimitives(
                    pass,
                    vertex_count,
                    batch->instance_count,
                    (uint32_t) vertex_base,
                    batch->first_instance
                );
            }
            btbh_gpu_cost_record_draw(
                BTBH_GPU_COST_PASS_MAIN,
                index_buffer != NULL && index_count > 0u
                    ? index_count
                    : vertex_count,
                batch->instance_count,
                batch->instance_buffer != NULL,
                batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                    ? batch->model
                    : NULL,
                batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL
                    ? NULL
                    : batch->custom_mesh
            );
            primitive_draw_count += 1u;
            view_frame->draw_count += 1u;
            if (!batch_drawn_in_view) {
                view_frame->instance_count += batch->instance_count;
                batch_drawn_in_view = true;
            }
        }
        }
        if (!phase_ordered && geometry_cursor != prepared_geometry_count) {
            SDL_EndGPURenderPass(pass);
            btbh_gpu_scene_cancel_submission(window, command);
            free(bone_offsets);
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_DEVICE_FAILURE,
                "GPU scene geometry preparation changed during submission"
            );
            return report->result;
        }
        view_frame->encode_nanoseconds += btbh_gpu_cost_less_waits(view_started_ticks, view_waited);
        }
        SDL_EndGPURenderPass(pass);
        if (before_volumes_step && temporal_active) {
            /* (RFC 0019, 0.21.x: the BEFORE_VOLUMES batches' pass cleared FSR 3's reactive mask and wrote it.) */
            reactive_mask_written = true;
        }
        geometry_encode_nanoseconds += btbh_gpu_cost_less_waits(geometry_phase_started_ticks, geometry_phase_waited);
        if (!btbh_gpu_scene_cost_split(
                window,
                &command,
                view_cost_split
                    ? (transparent_phase
                        ? BTBH_GPU_COST_GROUP_VIEW1_TRANSPARENT
                        : BTBH_GPU_COST_GROUP_VIEW1_MAIN)
                    : (transparent_phase
                        ? BTBH_GPU_COST_GROUP_TRANSPARENT
                        : BTBH_GPU_COST_GROUP_MAIN),
                report
            )) {
            free(bone_offsets);
            return report->result;
        }

        if (!transparent_phase && hbao_before_cascades) {
            /* BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO with the HBAO's contact mode (since 0.12.0): laid over
               the opaque scene before the cascades add their bounce light to it, which it then leaves as it is; the
               emission it keeps rides the ambient target (unlit_enabled bit 10). */
            if (!btbh_gpu_scene_cost_step(window, &command, BTBH_GPU_COST_STEP_AO, report)) {
                free(bone_offsets);
                return report->result;
            }
            if (!btbh_gpu_scene_encode_hbao(
                    command,
                    runtime,
                    post,
                    inverse_view_projection,
                    projection_scale_y,
                    BTBH_GPU_SCENE_HBAO_CONTACT_MODE,
                    runtime->ambient_texture,
                    radiance_cascades_post_input,
                    scissor
                )) {
                btbh_gpu_scene_cancel_submission(window, command);
                free(bone_offsets);
                btbh_gpu_scene_error(
                    report,
                    BTBH_GPU_DEVICE_FAILURE,
                    SDL_GetError()
                );
                return report->result;
            }
            if (!btbh_gpu_scene_cost_split(
                    window,
                    &command,
                    BTBH_GPU_COST_GROUP_SSAO,
                    report
                )) {
                free(bone_offsets);
                return report->result;
            }
        }
        if (!transparent_phase &&
            (radiance_cascades_active ||
             radiance_cascades_fallback_debug)) {
            const uint64_t radiance_cascades_started_ticks =
                SDL_GetTicksNS();
            /* (Since 0.19.1 the cascades' time leaves out the cost log's splits inside it, RC_SOURCE and RC_FIELD.) */
            const uint64_t radiance_cascades_waited = btbh_gpu_cost_waited_nanoseconds;
            SDL_GPUTexture *composed_texture = NULL;
            bool radiance_cascades_encoded = false;
            if (radiance_cascades_active) {
                const bool source_field_encoded =
                    btbh_gpu_radiance_cascades_runtime_encode_emitters(
                        command,
                        &runtime->radiance_cascades,
                        &post->radiance_cascades
                    ) &&
                    btbh_gpu_scene_encode_rc_material_sources(
                        command,
                        runtime,
                        &post->radiance_cascades,
                        camera_right,
                        camera_up,
                        batches,
                        batch_count,
                        bone_offsets,
                        prepared_geometry_count,
                        transient_instance_buffer,
                        bone_buffer,
                        runs_enabled,
                        &telemetry->rc_source_run_draw_count,
                        run_verify
                    );
                btbh_gpu_cost_rc_emitters =
                    runtime->radiance_cascades.emitter_count;
                if (!btbh_gpu_scene_cost_split(
                        window,
                        &command,
                        BTBH_GPU_COST_GROUP_RC_SOURCE,
                        report
                    )) {
                    free(bone_offsets);
                    return report->result;
                }
                radiance_cascades_encoded =
                    source_field_encoded &&
                    btbh_gpu_radiance_cascades_runtime_encode(
                    &command,
                    &runtime->radiance_cascades,
                    &post->radiance_cascades,
                    lighting,
                    inverse_view_projection,
                    runtime->scene_color_texture,
                    runtime->ambient_texture,
                    runtime->ambient_specular_texture,
                    runtime->emission_texture,
                    scene_ambient_targets,
                    runtime->normal_texture,
                    runtime->depth_texture,
                    hero_omni_shadow_ready
                        ? runtime->omni_shadow_texture
                        : NULL,
                    runtime->retained_omni_shadow_position_range,
                    lighting->spot_shadow_near,
                    lighting->spot_shadow_softness,
                    &composed_texture,
                    render_scissor
                    );
            } else {
                radiance_cascades_encoded =
                    btbh_gpu_radiance_cascades_runtime_encode_fallback_debug(
                    command,
                    &runtime->radiance_cascades,
                    runtime->scene_color_texture,
                    &composed_texture
                    );
            }
            if (command == NULL) {
                /* The cost log's split inside the cascades failed. */
                btbh_gpu_scene_error(
                    report,
                    BTBH_GPU_DEVICE_FAILURE,
                    SDL_GetError()
                );
                btbh_gpu_scene_cancel_submission(window, NULL);
                free(bone_offsets);
                return report->result;
            }
            if (radiance_cascades_encoded) {
                radiance_cascades_post_input = composed_texture;
                radiance_cascades_lit = radiance_cascades_active;
            } else if (radiance_cascades_active) {
                btbh_gpu_radiance_cascades_runtime_invalidate_history(
                    &runtime->radiance_cascades
                );
                btbh_gpu_radiance_cascades_mark_failure(
                    &runtime->radiance_cascades.state,
                    BTBH_GPU_SCENE_RC_FALLBACK_DISPATCH_FAILED
                );
                if (!runtime->radiance_cascades.logged_failure) {
                    SDL_LogWarn(
                        SDL_LOG_CATEGORY_RENDER,
                        "Radiance Cascades disabled after dispatch failure: %s",
                        SDL_GetError()
                    );
                    runtime->radiance_cascades.logged_failure = true;
                }
            }
            radiance_cascades_encode_milliseconds =
                (double)btbh_gpu_cost_less_waits(radiance_cascades_started_ticks, radiance_cascades_waited) /
                1000000.0;
            if (!btbh_gpu_scene_cost_split(
                    window,
                    &command,
                    BTBH_GPU_COST_GROUP_RC_SCREEN,
                    report
                )) {
                free(bone_offsets);
                return report->result;
            }
        }
    }
    report->cpu_geometry_encode_milliseconds =
        (double)geometry_encode_nanoseconds / 1000000.0;
    btbh_gpu_radiance_cascades_status(
        &runtime->radiance_cascades.state,
        runtime->radiance_cascades.internal_width,
        runtime->radiance_cascades.internal_height,
        radiance_cascades_encode_milliseconds,
        &report->radiance_cascades
    );
    report->radiance_cascades.pass_telemetry =
        runtime->radiance_cascades.pass_telemetry;
    if (setup.radiance_cascades_held_for_views) {
        /* RFC 0014: asked for, and not run in a clipped frame of views. */
        report->radiance_cascades.requested_tier = post->radiance_cascades.tier;
        report->radiance_cascades.active_tier = BTBH_GPU_SCENE_RC_OFF;
        report->radiance_cascades.pending_tier = BTBH_GPU_SCENE_RC_OFF;
        report->radiance_cascades.fallback_reason = BTBH_GPU_SCENE_RC_FALLBACK_VIEWS;
        report->radiance_cascades.internal_width = 0u;
        report->radiance_cascades.internal_height = 0u;
        report->radiance_cascades.cpu_encode_milliseconds = 0.0;
        SDL_zero(report->radiance_cascades.pass_telemetry);
    }

    const uint64_t post_started_ticks = SDL_GetTicksNS();
    /* (Since 0.19.1 the post's time leaves out a pass frame's steps inside it, FSR 3's too.) */
    const uint64_t post_waited = btbh_gpu_cost_waited_nanoseconds;
    /* RFC 0017: an HDR frame's LUT, CAS, tilt-shift and output passes take the post block followed by the highlight
       gain's numbers (P, the knee, the shoulder, the tail's peak; the heat into alpha for BTBH_GPU_HDR_DEBUG, and since
       0.21.0 the highlight saturation); RCAS takes the tail's peak. An SDR frame's take the post block, as before. The
       block is pushed whole by each pass (btbh_gpu_scene_render_fullscreen keeps no copy), so nothing caches it. */
    BTBHGPUPostHDRUniforms post_hdr_uniforms;
    const void *post_stage_uniforms = &post_uniforms;
    uint32_t post_stage_uniform_size = (uint32_t)sizeof(post_uniforms);
    BTBHGPUSceneRCASHDRUniforms rcas_hdr_uniforms;
    SDL_zero(rcas_hdr_uniforms);
    if (frame_context->hdr_active) {
        SDL_zero(post_hdr_uniforms);
        post_hdr_uniforms.post = post_uniforms;
        const float ratio = frame_context->hdr_highlight_ratio > 1.0f ? frame_context->hdr_highlight_ratio : 1.0f;
        /* The knee and shoulder (0.21.0: the debug switches, else the host's, else the tone mapper's knee and 8 times
           it), all latched at the frame's start. */
        float knee_input = 0.0f;
        float shoulder = 0.0f;
        btbh_hdr_resolve_tone(
            post->tonemap_mode,
            post->tonemap_white,
            frame_context->hdr_knee_override,
            frame_context->hdr_shoulder_override,
            frame_context->hdr_highlight_knee,
            frame_context->hdr_highlight_shoulder,
            &knee_input,
            &shoulder
        );
        post_hdr_uniforms.hdr_tone[0] = ratio;
        post_hdr_uniforms.hdr_tone[1] = knee_input;
        post_hdr_uniforms.hdr_tone[2] = shoulder;
        post_hdr_uniforms.hdr_tone[3] = powf(ratio, 1.0f / BTBH_HDR_DISPLAY_GAMMA);
        post_hdr_uniforms.hdr_misc[0] = frame_context->hdr_debug_heat ? 1.0f : 0.0f;
        /* (0.21.0: hdr_misc.y was unused, and 0.) */
        post_hdr_uniforms.hdr_misc[1] = frame_context->hdr_highlight_saturation;
        post_stage_uniforms = &post_hdr_uniforms;
        post_stage_uniform_size = (uint32_t)sizeof(post_hdr_uniforms);
        rcas_hdr_uniforms.hdr_peak[0] = post_hdr_uniforms.hdr_tone[3];
    }
    SDL_GPUTexture *post_input = radiance_cascades_post_input;
    bool fullscreen_ok = true;
    /* (The cost log's pass frames take a step a pass, or a few (bloom's levels, SMAA's three), from here to FSR 1 or
       Lanczos: btbh_gpu_cost_step, which may replace `command`.) */
    if (distortion_active) {
        /* RFC 0018: the sources into the offset field, which the composite then reads (a frame with sources runs the
           composite, whatever fog, bloom and the vignette say). */
        fullscreen_ok = btbh_gpu_cost_step(&command, BTBH_GPU_COST_STEP_DISTORTION, NULL) &&
            btbh_gpu_scene_encode_distortion_sources(command, runtime, view_frames, view_count);
        report->distortion_sources_drawn = fullscreen_ok ? (uint8_t)SDL_min(distortion_drawn, 255u) : 0u;
        if (runtime->distortion_debug_view == 0) {
            const char *debug = SDL_getenv("BTBH_DEBUG_DISTORTION");
            runtime->distortion_debug_view = debug != NULL && debug[0] == '1' ? 2 : 1;
        }
    }
    if (fullscreen_ok && (hdr_composite_active || distortion_active)) {
        SDL_GPUTexture *bloom_texture = NULL;
        if (bloom_active) {
            fullscreen_ok = btbh_gpu_cost_step(&command, BTBH_GPU_COST_STEP_BLOOM, NULL);
            /* Downsample from the HDR image; level 0 also thresholds. The
             * image is not exposed yet, so the threshold (in exposed units)
             * is divided by the exposure the grading stage applies later. */
            const float bloom_threshold =
                post->bloom_threshold / fmaxf(post->exposure, 1.0e-4f);
            BTBHGPUSceneBloomUniforms bloom_uniforms;
            SDL_GPUTexture *source = post_input;
            uint32_t source_width = render_width;
            uint32_t source_height = render_height;
            for (uint32_t level = 0u;
                 fullscreen_ok && level < BTBH_GPU_SCENE_BLOOM_LEVELS;
                 ++level) {
                (void)memset(&bloom_uniforms, 0, sizeof(bloom_uniforms));
                bloom_uniforms.source_texel_threshold[0] = 1.0f / (float)source_width;
                bloom_uniforms.source_texel_threshold[1] = 1.0f / (float)source_height;
                bloom_uniforms.source_texel_threshold[2] = bloom_threshold;
                bloom_uniforms.source_texel_threshold[3] = post->bloom_soft_knee;
                bloom_uniforms.pass_parameters[0] = level == 0u ? 1.0f : 0.0f;
                SDL_GPUTextureSamplerBinding source_sampler;
                SDL_zero(source_sampler);
                source_sampler.texture = source;
                source_sampler.sampler = runtime->scene_color_sampler;
                fullscreen_ok = btbh_gpu_scene_render_fullscreen(
                    command,
                    "BTBH Bloom Downsample",
                    runtime->bloom_downsample_pipeline,
                    runtime->bloom_down_textures[level],
                    &bloom_uniforms,
                    (uint32_t)sizeof(bloom_uniforms),
                    &source_sampler,
                    1u,
                    btbh_gpu_scene_scissor_at(
                        scissor,
                        runtime->bloom_level_width[level],
                        runtime->bloom_level_height[level],
                        &level_scissor_rect
                    )
                );
                source = runtime->bloom_down_textures[level];
                source_width = runtime->bloom_level_width[level];
                source_height = runtime->bloom_level_height[level];
            }
            /* Upsample back to level 0, blending each wider blur into the
             * finer level by the scatter amount. */
            uint32_t lower_level = BTBH_GPU_SCENE_BLOOM_LEVELS - 1u;
            SDL_GPUTexture *lower = runtime->bloom_down_textures[lower_level];
            for (uint32_t step = BTBH_GPU_SCENE_BLOOM_LEVELS - 1u;
                 fullscreen_ok && step > 0u;
                 --step) {
                const uint32_t level = step - 1u;
                (void)memset(&bloom_uniforms, 0, sizeof(bloom_uniforms));
                bloom_uniforms.source_texel_threshold[0] =
                    1.0f / (float)runtime->bloom_level_width[lower_level];
                bloom_uniforms.source_texel_threshold[1] =
                    1.0f / (float)runtime->bloom_level_height[lower_level];
                bloom_uniforms.pass_parameters[1] = post->bloom_scatter;
                SDL_GPUTextureSamplerBinding upsample_samplers[2];
                SDL_zeroa(upsample_samplers);
                upsample_samplers[0].texture = lower;
                upsample_samplers[0].sampler = runtime->scene_color_sampler;
                upsample_samplers[1].texture = runtime->bloom_down_textures[level];
                upsample_samplers[1].sampler = runtime->scene_color_sampler;
                fullscreen_ok = btbh_gpu_scene_render_fullscreen(
                    command,
                    "BTBH Bloom Upsample",
                    runtime->bloom_upsample_pipeline,
                    runtime->bloom_up_textures[level],
                    &bloom_uniforms,
                    (uint32_t)sizeof(bloom_uniforms),
                    upsample_samplers,
                    2u,
                    btbh_gpu_scene_scissor_at(
                        scissor,
                        runtime->bloom_level_width[level],
                        runtime->bloom_level_height[level],
                        &level_scissor_rect
                    )
                );
                lower = runtime->bloom_up_textures[level];
                lower_level = level;
            }
            bloom_texture = lower;
        }
        BTBHGPUSceneCompositeUniforms composite_uniforms;
        (void)memset(&composite_uniforms, 0, sizeof(composite_uniforms));
        (void)memcpy(
            composite_uniforms.inverse_view_projection,
            inverse_view_projection,
            sizeof(composite_uniforms.inverse_view_projection)
        );
        composite_uniforms.fog_color_density[0] = post->fog_color[0];
        composite_uniforms.fog_color_density[1] = post->fog_color[1];
        composite_uniforms.fog_color_density[2] = post->fog_color[2];
        composite_uniforms.fog_color_density[3] = post->fog_density;
        composite_uniforms.fog_shape[0] = post->fog_start_distance;
        composite_uniforms.fog_shape[1] = post->fog_maximum_opacity;
        composite_uniforms.fog_shape[2] = post->fog_enabled != 0u ? 1.0f : 0.0f;
        for (uint32_t edge = 0u; edge < 4u; ++edge) {
            composite_uniforms.fog_edge_bounds[edge] = post->fog_edge_bounds[edge];
        }
        composite_uniforms.fog_edge[0] = post->fog_edge_fade_distance;
        composite_uniforms.fog_edge[2] = post->fog_edge_clear_distance;
        composite_uniforms.fog_edge[1] =
            post->fog_enabled != 0u && post->fog_edge_enabled != 0u ? 1.0f : 0.0f;
        composite_uniforms.bloom_parameters[0] = post->bloom_intensity;
        composite_uniforms.bloom_parameters[1] = bloom_texture != NULL ? 1.0f : 0.0f;
        composite_uniforms.vignette_parameters[0] = post->vignette_intensity;
        composite_uniforms.vignette_parameters[1] = post->vignette_smoothness;
        composite_uniforms.vignette_parameters[2] =
            (float)render_width / (float)render_height;
        composite_uniforms.vignette_parameters[3] =
            post->vignette_enabled != 0u ? 1.0f : 0.0f;
        SDL_GPUTextureSamplerBinding composite_samplers[4];
        SDL_zeroa(composite_samplers);
        composite_samplers[0].texture = post_input;
        composite_samplers[0].sampler = runtime->scene_color_sampler;
        composite_samplers[1].texture = runtime->depth_texture;
        composite_samplers[1].sampler = runtime->scene_color_sampler;
        composite_samplers[2].texture = bloom_texture != NULL
            ? bloom_texture
            : runtime->fallback_texture->texture;
        composite_samplers[2].sampler = runtime->scene_color_sampler;
        fullscreen_ok = fullscreen_ok && btbh_gpu_cost_step(&command, BTBH_GPU_COST_STEP_COMPOSITE, NULL);
        /* The LUT stage always writes post_ping, so the composite uses pong. */
        if (fullscreen_ok && distortion_active) {
            /* RFC 0018: the scene displaced by the field (production_hdr_composite_distort.frag): the sum's clamp at
               64 pixels of a 1080-line frame; under FSR 3 the reactive mask too; each view's half for scene views. */
            composite_samplers[3].texture = runtime->distortion_field;
            composite_samplers[3].sampler = runtime->scene_color_sampler;
            BTBHGPUSceneDistortionCompositeUniforms distortion_uniforms;
            SDL_zero(distortion_uniforms);
            distortion_uniforms.composite = composite_uniforms;
            distortion_uniforms.distortion_frame[0] = 1.0f / (float)render_width;
            distortion_uniforms.distortion_frame[1] = 1.0f / (float)render_height;
            distortion_uniforms.distortion_frame[2] =
                BTBH_DISTORTION_SUM_LIMIT * (float)render_height / BTBH_DISTORTION_REFERENCE_LINES;
            distortion_uniforms.distortion_frame[3] = temporal_active ? post->temporal_reactive_scale : 0.0f;
            distortion_uniforms.distortion_debug[0] = runtime->distortion_debug_view == 2 ? 1.0f : 0.0f;
            /* (Each view's block; 0.19.1: declared here for the debug boxes too.) */
            BTBHGPUSceneDistortionCompositeUniforms view_distortion_uniforms[BTBH_GPU_SCENE_MAX_VIEWS];
            if (views_clipped) {
                for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
                    view_distortion_uniforms[view_index] = distortion_uniforms;
                    (void)memcpy(
                        view_distortion_uniforms[view_index].composite.inverse_view_projection,
                        view_frames[view_index].inverse_view_projection,
                        sizeof(view_distortion_uniforms[view_index].composite.inverse_view_projection)
                    );
                    (void)memcpy(
                        view_distortion_uniforms[view_index].distortion_view_plane,
                        view_frames[view_index].uv_plane,
                        sizeof(view_distortion_uniforms[view_index].distortion_view_plane)
                    );
                }
            }
            if (views_clipped && runtime->distortion_debug_view == 2) {
                /* 0.19.1: BTBH_DEBUG_DISTORTION on a clipped frame shows each view's field in a box in a corner of
                   its half, the scene round it (it drew over both halves, hiding the scene). */
                BTBHGPUSceneDistortionCompositeUniforms debug_uniforms[BTBH_GPU_SCENE_MAX_VIEWS];
                for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
                    debug_uniforms[view_index] = view_distortion_uniforms[view_index];
                    view_distortion_uniforms[view_index].distortion_debug[0] = 0.0f;
                }
                fullscreen_ok = btbh_gpu_scene_render_distortion_debug_views(
                    command,
                    runtime->distortion_composite_pipelines[BTBH_GPU_SCENE_DISTORTION_COMPOSITE_VIEWS],
                    runtime->post_pong_texture,
                    render_width,
                    render_height,
                    view_distortion_uniforms,
                    debug_uniforms,
                    composite_samplers,
                    4u,
                    view_frames,
                    view_count
                );
            } else if (views_clipped) {
                fullscreen_ok = btbh_gpu_scene_render_fullscreen_views(
                    command,
                    "BTBH HDR Composite Views (distortion)",
                    runtime->distortion_composite_pipelines[BTBH_GPU_SCENE_DISTORTION_COMPOSITE_VIEWS],
                    runtime->post_pong_texture,
                    false,
                    view_distortion_uniforms,
                    (uint32_t)sizeof(view_distortion_uniforms[0]),
                    sizeof(view_distortion_uniforms[0]),
                    composite_samplers,
                    4u,
                    view_frames,
                    view_count
                );
            } else if (temporal_active) {
                fullscreen_ok = btbh_gpu_scene_render_fullscreen_reactive(
                    command,
                    "BTBH HDR Composite (distortion, reactive)",
                    runtime->distortion_composite_pipelines[BTBH_GPU_SCENE_DISTORTION_COMPOSITE_REACTIVE],
                    runtime->post_pong_texture,
                    runtime->reactive_texture,
                    &distortion_uniforms,
                    (uint32_t)sizeof(distortion_uniforms),
                    composite_samplers,
                    4u,
                    render_scissor
                );
            } else {
                fullscreen_ok = btbh_gpu_scene_render_fullscreen(
                    command,
                    "BTBH HDR Composite (distortion)",
                    runtime->distortion_composite_pipelines[BTBH_GPU_SCENE_DISTORTION_COMPOSITE_PLAIN],
                    runtime->post_pong_texture,
                    &distortion_uniforms,
                    (uint32_t)sizeof(distortion_uniforms),
                    composite_samplers,
                    4u,
                    render_scissor
                );
            }
        } else if (fullscreen_ok && views_clipped) {
            /* RFC 0014: each view's fog (its distance and the world-edge fade) at its own depth, from its own camera;
               bloom and the vignette are the frame's. */
            BTBHGPUSceneCompositeUniforms view_composite_uniforms[BTBH_GPU_SCENE_MAX_VIEWS];
            for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
                view_composite_uniforms[view_index] = composite_uniforms;
                (void)memcpy(
                    view_composite_uniforms[view_index].inverse_view_projection,
                    view_frames[view_index].inverse_view_projection,
                    sizeof(view_composite_uniforms[view_index].inverse_view_projection)
                );
            }
            fullscreen_ok = btbh_gpu_scene_render_fullscreen_views(
                command,
                "BTBH HDR Composite Views",
                runtime->view_pipelines[BTBH_GPU_SCENE_VIEW_PIPELINE_COMPOSITE],
                runtime->post_pong_texture,
                false,
                view_composite_uniforms,
                (uint32_t)sizeof(view_composite_uniforms[0]),
                sizeof(view_composite_uniforms[0]),
                composite_samplers,
                3u,
                view_frames,
                view_count
            );
        } else if (fullscreen_ok) {
            fullscreen_ok = btbh_gpu_scene_render_fullscreen(
                command,
                "BTBH HDR Composite",
                runtime->hdr_composite_pipeline,
                runtime->post_pong_texture,
                &composite_uniforms,
                (uint32_t)sizeof(composite_uniforms),
                composite_samplers,
                3u,
                render_scissor
            );
        }
        post_input = runtime->post_pong_texture;
    }
    SDL_GPUTexture *post_stage_input = post_input;
    if (fullscreen_ok && post->lut_enabled != 0u) {
        SDL_GPUTextureSamplerBinding lut_samplers[2];
        SDL_zeroa(lut_samplers);
        lut_samplers[0].texture = post_stage_input;
        lut_samplers[0].sampler = runtime->scene_color_sampler;
        lut_samplers[1].texture = post->lut_texture->texture;
        lut_samplers[1].sampler = post->lut_texture->sampler;
        fullscreen_ok = btbh_gpu_cost_step(&command, BTBH_GPU_COST_STEP_LUT, NULL) &&
            btbh_gpu_scene_render_fullscreen(
            command,
            "BTBH Post LUT",
            runtime->post_lut_pipeline,
            runtime->post_ping_texture,
            post_stage_uniforms,
            post_stage_uniform_size,
            lut_samplers,
            2u,
            render_scissor
        );
        post_stage_input = runtime->post_ping_texture;
    }
    if (fullscreen_ok && post->cas_enabled != 0u) {
        SDL_GPUTexture *cas_target =
            post_stage_input == runtime->post_ping_texture
                ? runtime->post_pong_texture
                : runtime->post_ping_texture;
        SDL_GPUTextureSamplerBinding cas_sampler;
        SDL_zero(cas_sampler);
        cas_sampler.texture = post_stage_input;
        cas_sampler.sampler = runtime->scene_color_sampler;
        fullscreen_ok = btbh_gpu_cost_step(&command, BTBH_GPU_COST_STEP_CAS, NULL) &&
            btbh_gpu_scene_render_fullscreen(
            command,
            "BTBH Post CAS",
            runtime->post_cas_pipeline,
            cas_target,
            post_stage_uniforms,
            post_stage_uniform_size,
            &cas_sampler,
            1u,
            render_scissor
        );
        post_stage_input = cas_target;
    }
    bool production_output_rendered = false;
    if (fullscreen_ok && post->tilt_shift_enabled != 0u) {
        SDL_GPUTexture *tilt_shift_target =
            anti_aliasing != 0u
                ? runtime->post_color_texture
                : runtime->final_color_texture;
        SDL_GPUTextureSamplerBinding tilt_shift_sampler;
        SDL_zero(tilt_shift_sampler);
        tilt_shift_sampler.texture = post_stage_input;
        tilt_shift_sampler.sampler = runtime->scene_color_sampler;
        fullscreen_ok = btbh_gpu_cost_step(&command, BTBH_GPU_COST_STEP_OUTPUT, NULL) &&
            btbh_gpu_scene_render_fullscreen(
            command,
            "BTBH Post Tilt Shift + Output",
            runtime->post_tilt_shift_pipeline,
            tilt_shift_target,
            post_stage_uniforms,
            post_stage_uniform_size,
            &tilt_shift_sampler,
            1u,
            render_scissor
        );
        production_output_rendered = fullscreen_ok;
    }

    SDL_GPUTextureSamplerBinding post_sampler;
    SDL_zero(post_sampler);
    post_sampler.texture = post_stage_input;
    post_sampler.sampler = runtime->scene_color_sampler;
    SDL_GPUTexture *post_target =
        anti_aliasing != 0u
            ? runtime->post_color_texture
            : runtime->final_color_texture;
    if (fullscreen_ok && !production_output_rendered) {
        fullscreen_ok = btbh_gpu_cost_step(&command, BTBH_GPU_COST_STEP_OUTPUT, NULL) &&
            btbh_gpu_scene_render_fullscreen(
            command,
            "BTBH Production Output",
            runtime->post_pipeline,
            post_target,
            post_stage_uniforms,
            post_stage_uniform_size,
            &post_sampler,
            1u,
            render_scissor
        );
    }
    if (fullscreen_ok &&
        anti_aliasing == BTBH_GPU_SCENE_ANTI_ALIASING_FXAA) {
        BTBHGPUSceneSMAAUniforms fxaa_uniforms;
        fxaa_uniforms.metrics[0] = 1.0f / (float)render_width;
        fxaa_uniforms.metrics[1] = 1.0f / (float)render_height;
        fxaa_uniforms.metrics[2] = (float)render_width;
        fxaa_uniforms.metrics[3] = (float)render_height;
        SDL_GPUTextureSamplerBinding fxaa_sampler;
        SDL_zero(fxaa_sampler);
        fxaa_sampler.texture = runtime->post_color_texture;
        fxaa_sampler.sampler = runtime->scene_color_sampler;
        fullscreen_ok = btbh_gpu_cost_step(&command, BTBH_GPU_COST_STEP_FXAA, NULL) &&
            btbh_gpu_scene_render_fullscreen(
            command,
            "BTBH FXAA",
            runtime->fxaa_pipeline,
            runtime->final_color_texture,
            &fxaa_uniforms,
            (uint32_t)sizeof(fxaa_uniforms),
            &fxaa_sampler,
            1u,
            render_scissor
        );
    }
    if (fullscreen_ok &&
        anti_aliasing >= 1u &&
        anti_aliasing <= BTBH_GPU_SCENE_SMAA_QUALITY_COUNT) {
        BTBHGPUSceneSMAAUniforms smaa_uniforms;
        smaa_uniforms.metrics[0] = 1.0f / (float)render_width;
        smaa_uniforms.metrics[1] = 1.0f / (float)render_height;
        smaa_uniforms.metrics[2] = (float)render_width;
        smaa_uniforms.metrics[3] = (float)render_height;
        const uint32_t quality_index =
            (uint32_t)anti_aliasing - 1u;

        SDL_GPUTextureSamplerBinding edge_sampler;
        SDL_zero(edge_sampler);
        edge_sampler.texture = runtime->post_color_texture;
        edge_sampler.sampler = runtime->scene_color_sampler;
        fullscreen_ok = btbh_gpu_cost_step(&command, BTBH_GPU_COST_STEP_SMAA, NULL) &&
            btbh_gpu_scene_render_fullscreen(
            command,
            "BTBH SMAA Edge",
            runtime->smaa_edge_pipelines[quality_index],
            runtime->smaa_edges_texture,
            &smaa_uniforms,
            (uint32_t)sizeof(smaa_uniforms),
            &edge_sampler,
            1u,
            render_scissor
        );

        SDL_GPUTextureSamplerBinding weight_samplers[3];
        SDL_zeroa(weight_samplers);
        weight_samplers[0].texture = runtime->smaa_edges_texture;
        weight_samplers[0].sampler = runtime->scene_color_sampler;
        weight_samplers[1].texture =
            runtime->smaa_area_texture->texture;
        weight_samplers[1].sampler =
            runtime->smaa_area_texture->sampler;
        weight_samplers[2].texture =
            runtime->smaa_search_texture->texture;
        weight_samplers[2].sampler =
            runtime->smaa_search_texture->sampler;
        if (fullscreen_ok) {
            fullscreen_ok = btbh_gpu_scene_render_fullscreen(
                command,
                "BTBH SMAA Weights",
                runtime->smaa_weight_pipelines[quality_index],
                runtime->smaa_weights_texture,
                &smaa_uniforms,
                (uint32_t)sizeof(smaa_uniforms),
                weight_samplers,
                3u,
                render_scissor
            );
        }

        SDL_GPUTextureSamplerBinding blend_samplers[2];
        SDL_zeroa(blend_samplers);
        blend_samplers[0].texture = runtime->post_color_texture;
        blend_samplers[0].sampler = runtime->scene_color_sampler;
        blend_samplers[1].texture = runtime->smaa_weights_texture;
        blend_samplers[1].sampler = runtime->scene_color_sampler;
        if (fullscreen_ok) {
            fullscreen_ok = btbh_gpu_scene_render_fullscreen(
                command,
                "BTBH SMAA Blend",
                runtime->smaa_blend_pipeline,
                runtime->final_color_texture,
                &smaa_uniforms,
                (uint32_t)sizeof(smaa_uniforms),
                blend_samplers,
                2u,
                render_scissor
            );
        }
    }
    runtime->composite_color_texture =
        runtime->final_color_texture;
    runtime->composite_width = render_width;
    runtime->composite_height = render_height;
    if (fullscreen_ok &&
        post->mirror_horizontal != 0u &&
        !temporal_active) {
        /* A same-size nearest blit mirrors pixel x to width - 1 - x
         * exactly. Anti-aliasing has already consumed
         * post_color_texture, so it holds the mirrored image, and the
         * capture, upscale and composite all read the mirrored frame. */
        SDL_GPUBlitInfo mirror_blit;
        SDL_zero(mirror_blit);
        mirror_blit.source.texture = runtime->final_color_texture;
        mirror_blit.source.w = render_width;
        mirror_blit.source.h = render_height;
        mirror_blit.destination.texture = runtime->post_color_texture;
        mirror_blit.destination.w = render_width;
        mirror_blit.destination.h = render_height;
        mirror_blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
        mirror_blit.flip_mode = SDL_FLIP_HORIZONTAL;
        mirror_blit.filter = SDL_GPU_FILTER_NEAREST;
        SDL_InsertGPUDebugLabel(command, "BTBH Scene Mirror");
        SDL_BlitGPUTexture(command, &mirror_blit);
        runtime->composite_color_texture =
            runtime->post_color_texture;
    }
    if (fullscreen_ok && temporal_active) {
        /* FSR 3.1 accumulates the jittered frames at the output size, the FSR 1 RCAS pass sharpens
           the result into the swapchain format, and Mirror Curse mirrors it last (the history and
           motion vectors stay unmirrored). */
        BTBHGPUFSR3Inputs fsr3_inputs;
        SDL_zero(fsr3_inputs);
        fsr3_inputs.color = runtime->final_color_texture;
        fsr3_inputs.depth = runtime->depth_texture;
        fsr3_inputs.motion_vectors = runtime->velocity_texture;
        fsr3_inputs.reactive = runtime->reactive_texture;
        fsr3_inputs.render_width = render_width;
        fsr3_inputs.render_height = render_height;
        fsr3_inputs.output_width = drawable_width;
        fsr3_inputs.output_height = drawable_height;
        fsr3_inputs.camera_near = post->temporal_camera_near;
        fsr3_inputs.camera_far = post->temporal_camera_far;
        fsr3_inputs.vertical_fov_radians = post->temporal_vertical_fov;
        fsr3_inputs.frame_seconds = post->temporal_frame_seconds;
        fsr3_inputs.view_space_to_meters = post->temporal_meters_per_unit;
        fsr3_inputs.debug_motion_pixels = 8.0f;
        fsr3_inputs.debug_view = runtime->temporal_debug_view;
        const bool motion_error_view =
            runtime->temporal_debug_view == BTBH_GPU_FSR3_DEBUG_MOTION_ERROR;
        if (motion_error_view &&
            runtime->temporal_previous_color != NULL &&
            runtime->temporal_previous_color_width == render_width &&
            runtime->temporal_previous_color_height == render_height) {
            fsr3_inputs.previous_color = runtime->temporal_previous_color;
        }
        /* (The cost log's pass frames take a step a dispatch: the encode may replace `command`.) */
        bool fsr3_encoded =
            drawable_width == runtime->fsr3.output_width &&
            drawable_height == runtime->fsr3.output_height &&
            btbh_gpu_fsr3_encode(&command, &runtime->fsr3, &fsr3_inputs);
        if (command == NULL) {
            /* The cost log's split inside the upscaler failed: the frame fails below. */
            fsr3_encoded = false;
            fullscreen_ok = false;
        } else if (!fsr3_encoded) {
            /* The frame goes out at the render size (the canvas scales it) and later frames use
               FSR 1, rather than the scene failing. */
            SDL_LogWarn(
                SDL_LOG_CATEGORY_RENDER,
                "FSR 3 upscaling failed, using FSR 1 from now on: %s",
                SDL_GetError()
            );
            runtime->fsr3.unavailable = true;
            runtime->fsr3.logged_failure = true;
        }
        if (fsr3_encoded && !btbh_gpu_cost_step(&command, BTBH_GPU_COST_STEP_FSR3_RCAS, NULL)) {
            fsr3_encoded = false;
            fullscreen_ok = false;
        }
        if (fsr3_encoded &&
            runtime->temporal_debug_view == BTBH_GPU_FSR3_DEBUG_NONE) {
            BTBHGPUSceneSMAAUniforms rcas_uniforms;
            rcas_uniforms.metrics[0] = 1.0f / (float)drawable_width;
            rcas_uniforms.metrics[1] = 1.0f / (float)drawable_height;
            rcas_uniforms.metrics[2] = (float)drawable_width;
            rcas_uniforms.metrics[3] = (float)drawable_height;
            SDL_GPUTextureSamplerBinding rcas_sampler;
            SDL_zero(rcas_sampler);
            rcas_sampler.texture = runtime->fsr3.output;
            rcas_sampler.sampler = runtime->scene_color_sampler;
            fullscreen_ok = btbh_gpu_scene_render_fullscreen(
                command,
                "BTBH FSR3 RCAS",
                runtime->upscale_fsr_rcas_pipeline,
                runtime->sharpened_color_texture,
                btbh_gpu_scene_rcas_uniforms(frame_context, &rcas_uniforms, &rcas_hdr_uniforms),
                frame_context->hdr_active
                    ? (uint32_t)sizeof(rcas_hdr_uniforms)
                    : (uint32_t)sizeof(rcas_uniforms),
                &rcas_sampler,
                1u,
                output_scissor
            );
        } else if (fsr3_encoded && fullscreen_ok) {
            SDL_GPUBlitInfo debug_blit;
            SDL_zero(debug_blit);
            debug_blit.source.texture = runtime->fsr3.output;
            debug_blit.source.w = drawable_width;
            debug_blit.source.h = drawable_height;
            debug_blit.destination.texture = runtime->sharpened_color_texture;
            debug_blit.destination.w = drawable_width;
            debug_blit.destination.h = drawable_height;
            debug_blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
            debug_blit.filter = SDL_GPU_FILTER_NEAREST;
            SDL_BlitGPUTexture(command, &debug_blit);
        }
        if (fsr3_encoded && fullscreen_ok && motion_error_view) {
            if (runtime->temporal_previous_color == NULL ||
                runtime->temporal_previous_color_width != render_width ||
                runtime->temporal_previous_color_height != render_height) {
                if (runtime->temporal_previous_color != NULL) {
                    SDL_ReleaseGPUTexture(device, runtime->temporal_previous_color);
                }
                runtime->temporal_previous_color = btbh_gpu_scene_create_smaa_target(
                    device,
                    render_width,
                    render_height,
                    frame_context->frame_format
                );
                runtime->temporal_previous_color_width = render_width;
                runtime->temporal_previous_color_height = render_height;
            }
            SDL_GPUCopyPass *previous_copy = runtime->temporal_previous_color != NULL
                ? SDL_BeginGPUCopyPass(command)
                : NULL;
            if (previous_copy != NULL) {
                SDL_GPUTextureLocation copy_source;
                SDL_GPUTextureLocation copy_target;
                SDL_zero(copy_source);
                SDL_zero(copy_target);
                copy_source.texture = runtime->final_color_texture;
                copy_target.texture = runtime->temporal_previous_color;
                SDL_CopyGPUTextureToTexture(
                    previous_copy,
                    &copy_source,
                    &copy_target,
                    render_width,
                    render_height,
                    1u,
                    false
                );
                SDL_EndGPUCopyPass(previous_copy);
            }
        }
        if (fsr3_encoded && fullscreen_ok) {
            runtime->composite_color_texture =
                runtime->sharpened_color_texture;
            runtime->composite_width = drawable_width;
            runtime->composite_height = drawable_height;
        }
        if (fsr3_encoded && fullscreen_ok && post->mirror_horizontal != 0u) {
            SDL_GPUBlitInfo mirror_blit;
            SDL_zero(mirror_blit);
            mirror_blit.source.texture = runtime->sharpened_color_texture;
            mirror_blit.source.w = drawable_width;
            mirror_blit.source.h = drawable_height;
            mirror_blit.destination.texture = runtime->upscaled_color_texture;
            mirror_blit.destination.w = drawable_width;
            mirror_blit.destination.h = drawable_height;
            mirror_blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
            mirror_blit.flip_mode = SDL_FLIP_HORIZONTAL;
            mirror_blit.filter = SDL_GPU_FILTER_NEAREST;
            SDL_InsertGPUDebugLabel(command, "BTBH Scene Mirror");
            SDL_BlitGPUTexture(command, &mirror_blit);
            runtime->composite_color_texture =
                runtime->upscaled_color_texture;
        }
    }
    if (fullscreen_ok &&
        upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR1 &&
        (render_width != drawable_width ||
         render_height != drawable_height)) {
        BTBHGPUSceneSMAAUniforms easu_uniforms;
        easu_uniforms.metrics[0] = 1.0f / (float)render_width;
        easu_uniforms.metrics[1] = 1.0f / (float)render_height;
        easu_uniforms.metrics[2] = (float)render_width;
        easu_uniforms.metrics[3] = (float)render_height;
        SDL_GPUTextureSamplerBinding easu_sampler;
        SDL_zero(easu_sampler);
        easu_sampler.texture = runtime->composite_color_texture;
        easu_sampler.sampler = runtime->scene_color_sampler;
        fullscreen_ok = btbh_gpu_cost_step(&command, BTBH_GPU_COST_STEP_FSR1_EASU, NULL) &&
            btbh_gpu_scene_render_fullscreen(
            command,
            "BTBH FSR1 EASU",
            runtime->upscale_fsr_easu_pipeline,
            runtime->upscaled_color_texture,
            &easu_uniforms,
            (uint32_t)sizeof(easu_uniforms),
            &easu_sampler,
            1u,
            output_scissor
        );
        BTBHGPUSceneSMAAUniforms rcas_uniforms;
        rcas_uniforms.metrics[0] = 1.0f / (float)drawable_width;
        rcas_uniforms.metrics[1] = 1.0f / (float)drawable_height;
        rcas_uniforms.metrics[2] = (float)drawable_width;
        rcas_uniforms.metrics[3] = (float)drawable_height;
        SDL_GPUTextureSamplerBinding rcas_sampler;
        SDL_zero(rcas_sampler);
        rcas_sampler.texture = runtime->upscaled_color_texture;
        rcas_sampler.sampler = runtime->scene_color_sampler;
        fullscreen_ok = fullscreen_ok &&
            btbh_gpu_cost_step(&command, BTBH_GPU_COST_STEP_FSR1_RCAS, NULL) &&
            btbh_gpu_scene_render_fullscreen(
            command,
            "BTBH FSR1 RCAS",
            runtime->upscale_fsr_rcas_pipeline,
            runtime->sharpened_color_texture,
            btbh_gpu_scene_rcas_uniforms(frame_context, &rcas_uniforms, &rcas_hdr_uniforms),
            frame_context->hdr_active
                ? (uint32_t)sizeof(rcas_hdr_uniforms)
                : (uint32_t)sizeof(rcas_uniforms),
            &rcas_sampler,
            1u,
            output_scissor
        );
        if (fullscreen_ok) {
            runtime->composite_color_texture =
                runtime->sharpened_color_texture;
            runtime->composite_width = drawable_width;
            runtime->composite_height = drawable_height;
        }
    }
    if (fullscreen_ok &&
        upscale_mode == BTBH_GPU_SCENE_UPSCALE_LANCZOS &&
        (render_width != drawable_width ||
         render_height != drawable_height)) {
        BTBHGPUSceneSMAAUniforms upscale_uniforms;
        upscale_uniforms.metrics[0] =
            1.0f / (float)render_width;
        upscale_uniforms.metrics[1] =
            1.0f / (float)render_height;
        upscale_uniforms.metrics[2] = (float)render_width;
        upscale_uniforms.metrics[3] = (float)render_height;
        SDL_GPUTextureSamplerBinding upscale_sampler;
        SDL_zero(upscale_sampler);
        upscale_sampler.texture = runtime->composite_color_texture;
        upscale_sampler.sampler = runtime->scene_color_sampler;
        fullscreen_ok = btbh_gpu_cost_step(&command, BTBH_GPU_COST_STEP_LANCZOS, NULL) &&
            btbh_gpu_scene_render_fullscreen(
            command,
            "BTBH Lanczos Upscale",
            runtime->upscale_lanczos_pipeline,
            runtime->upscaled_color_texture,
            &upscale_uniforms,
            (uint32_t)sizeof(upscale_uniforms),
            &upscale_sampler,
            1u,
            output_scissor
        );
        if (fullscreen_ok) {
            runtime->composite_color_texture =
            runtime->upscaled_color_texture;
            runtime->composite_width = drawable_width;
            runtime->composite_height = drawable_height;
        }
    }
    report->cpu_post_encode_milliseconds =
        (double)btbh_gpu_cost_less_waits(post_started_ticks, post_waited) /
        1000000.0;
    if (!fullscreen_ok) {
        btbh_gpu_scene_cancel_submission(window, command);
        free(bone_offsets);
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_DEVICE_FAILURE,
            SDL_GetError()
        );
        return report->result;
    }
    if (!btbh_gpu_scene_cost_split(
            window,
            &command,
            BTBH_GPU_COST_GROUP_POST,
            report
        )) {
        free(bone_offsets);
        return report->result;
    }

    /* Only an unbroken run of temporal frames reprojects; any other frame restarts the history. */
    runtime->temporal_previous_valid = temporal_active;
    /* RFC 0019: the volumes' histories, and the window's report (the window's frame only). */
    if (output_width == 0u) {
        btbh_gpu_scene_finish_volumes(runtime, &setup, views, view_count, post,
            volumes_active ? volume_frame.view_mask : 0u, volume_frame.empty);
        BTBHGPUSceneVolumeReport *volume_report = &window->volume_report;
        SDL_zerop(volume_report);
        if (volumes_active) {
            uint32_t grid_size[3] = {0u, 0u, 0u};
            btbh_volume_grid_size(&window->volumes, setup.volume_quality, render_width, render_height, grid_size);
            volume_report->quality = setup.volume_quality;
            volume_report->fallback_reason = setup.volume_fallback;
            volume_report->grid_width = (uint16_t)grid_size[0];
            volume_report->grid_height = (uint16_t)grid_size[1];
            volume_report->grid_depth = (uint16_t)grid_size[2];
            for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
                volume_report->view_count += (volume_frame.view_mask >> view_index) & 1u;
            }
            volume_report->volumes_drawn = volume_frame.drawn;
            volume_report->volumes_culled = volume_frame.culled;
            volume_report->history_reset =
                setup.volume_quality >= (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_LOW && volume_frame.history_reset
                    ? 1u
                    : 0u;
            volume_report->cpu_encode_milliseconds = volume_encode_milliseconds;
        } else if (window->volumes_set && window->volumes.quality != (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_OFF) {
            /* (Since 0.19.1 an empty frame says so, with the CPU it took to find out; one the device's ANALYTIC
               fallback empties, its setting showing at the asked quality, says DEVICE, with ANALYTIC.) */
            const bool device_empty = volume_frame.empty &&
                setup.volume_fallback == (uint8_t)BTBH_GPU_SCENE_VOLUME_FALLBACK_DEVICE &&
                (btbh_volume_media_show(&window->volumes, window->volumes.quality) ||
                    btbh_gpu_scene_volume_list_shows(window, window->volumes.quality));
            volume_report->quality = device_empty ? (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC : 0u;
            volume_report->fallback_reason = device_empty
                ? (uint8_t)BTBH_GPU_SCENE_VOLUME_FALLBACK_DEVICE
                : (volume_frame.empty
                    ? (uint8_t)BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY
                    : (volume_frame.orthographic
                        ? (uint8_t)BTBH_GPU_SCENE_VOLUME_FALLBACK_ORTHOGRAPHIC
                        : (radiance_cascades_debug_output ? (uint8_t)BTBH_GPU_SCENE_VOLUME_FALLBACK_DEBUG_VIEW : 0u)));
            volume_report->volumes_culled = window->volumes.volume_count;
            volume_report->cpu_encode_milliseconds = volume_frame.empty ? volume_encode_milliseconds : 0.0;
        }
    }
    /* RFC 0014: a clipped frame of views, drawn, leaves the cascades' history behind (the next frame that runs them
       starts a new one); a refused one, or a prewarm, keeps it. */
    if (setup.radiance_cascades_held_for_views) {
        btbh_gpu_radiance_cascades_runtime_invalidate_history(&runtime->radiance_cascades);
    }
    if (temporal_active) {
        (void)memcpy(
            runtime->temporal_previous_view_projection,
            requested_view_projection,
            sizeof(runtime->temporal_previous_view_projection)
        );
        (void)memcpy(
            runtime->temporal_previous_world_curvature,
            post->world_curvature,
            sizeof(runtime->temporal_previous_world_curvature)
        );
    }
    window->pending_command = command;
    window->pending_scene_ready = true;
    /* (RFC 0022: the window's frame line says tier=lean only for a frame committed here.) */
    if (output_width == 0u) {
        btbh_gpu_cost_note_lean_tier(true, setup.lean_set != (uint8_t)BTBH_GPU_SCENE_LEAN_OFF);
    }
    /* The queued uploads this scene copied are done with (a scene for the window waits for the canvas; one for a
       target is submitted by the caller). */
    btbh_gpu_upload_queue_commit(window, output_width == 0u);
    free(bone_offsets);

    report->result = BTBH_GPU_OK;
    report->drawable_width = drawable_width;
    report->drawable_height = drawable_height;
    report->batch_count = batch_count;
    report->primitive_draw_count = primitive_draw_count;
    /* RFC 0016: every draw call of the geometry passes, the depth prepass's among them. */
    report->draw_call_count = primitive_draw_count + prepass_draw_count;
    report->prepared_geometry_count = prepared_geometry_count;
    uint32_t persistent_batch_count = 0u;
    for (uint32_t index = 0u; index < batch_count; ++index) {
        if (batches[index].instance_buffer != NULL) {
            persistent_batch_count += 1u;
        }
    }
    report->instance_count = logical_instance_count;
    report->transient_instance_count = transient_instance_count;
    report->persistent_batch_count = persistent_batch_count;
    /* What ran: FSR 3 only while it is available (a failed encode turns it off from then on). */
    report->upscale_mode =
        upscale_mode == (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR3 &&
            runtime->fsr3.unavailable
            ? (uint8_t)BTBH_GPU_SCENE_UPSCALE_FSR1
            : upscale_mode;
    if (view_reports != NULL) {
        /* RFC 0014: what each view drew, and the maps it read (UINT32_MAX without the shadow). */
        for (uint32_t view_index = 0u; view_index < view_count; ++view_index) {
            const BTBHGPUSceneViewFrame *frame = &view_frames[view_index];
            BTBHGPUSceneViewReport *view_report = &view_reports[view_index];
            view_report->primitive_draw_count = frame->draw_count;
            view_report->instance_count = frame->instance_count;
            view_report->sun_map = shadow_enabled[0] != 0u
                ? (frame->sun_slot != 0u ? view_index : 0u)
                : UINT32_MAX;
            view_report->spot_map = shadow_enabled[2] != 0u
                ? (frame->spot_slot != 0u ? view_index : 0u)
                : UINT32_MAX;
            view_report->cpu_opaque_order_milliseconds = frame->order_milliseconds;
            view_report->cpu_geometry_encode_milliseconds = (double)frame->encode_nanoseconds / 1000000.0;
        }
    }
    report->message[0] = '\0';
    return report->result;
}

BTBHGPUResult btbh_gpu_window_scene_present_instances_with_visibility(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const float view_projection[16],
    const float camera_right[3],
    const float camera_up[3],
    const float camera_position[3],
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const float *instances,
    uint32_t transient_instance_count,
    uint32_t logical_instance_count,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *scene_visibility,
    const uint8_t *directional_shadow_visibility,
    uint32_t batch_count,
    uint8_t clear_red,
    uint8_t clear_green,
    uint8_t clear_blue,
    uint8_t clear_alpha,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneView camera_view;
    const bool camera_given =
        btbh_gpu_scene_camera_view(view_projection, camera_right, camera_up, camera_position, &camera_view);
    /* RFC 0017: the HDR passes' shader reference, then the frame's start inside the log's scope (an AUTO window takes
       an HDR change there, and the log names the switch's wait and what it makes). */
    btbh_gpu_window_hdr_remember_shaders(window, post_fragment_shader_path, shader_format);
    BTBHGPULazyCreationScope lazy_scope;
    btbh_gpu_lazy_creation_begin(window, BTBH_GPU_LAZY_CREATION_CALL_SCENE_PRESENT, &lazy_scope);
    btbh_gpu_window_hdr_frame_start(window);
    BTBHGPUFrameContext frame_context;
    btbh_gpu_window_frame_context_fill(window, &frame_context);
    const BTBHGPUResult result = btbh_gpu_window_scene_present_instances_internal(
        window,
        vertex_shader_path,
        animated_vertex_shader_path,
        fast_shadow_vertex_shader_path,
        fast_shadow_fragment_shader_path,
        shadow_vertex_shader_path,
        animated_shadow_vertex_shader_path,
        shadow_fragment_shader_path,
        fragment_shader_path,
        unshadowed_fragment_shader_path,
        post_vertex_shader_path,
        post_fragment_shader_path,
        shader_format,
        render_width,
        render_height,
        camera_given ? &camera_view : NULL,
        1u,
        false,
        NULL,
        lighting,
        post,
        instances,
        transient_instance_count,
        logical_instance_count,
        batches,
        scene_visibility,
        directional_shadow_visibility,
        batch_count,
        clear_red,
        clear_green,
        clear_blue,
        clear_alpha,
        0u,
        0u,
        NULL,
        &frame_context,
        report
    );
    if (result == BTBH_GPU_OK) {
        /* (0.21.0: the HDR state's knee from the tone mapper is the latest window present's; recorded here, on the
           calling thread, not by the frame's recording.) */
        btbh_gpu_window_hdr_note_tone_mapper(window, post);
    }
    btbh_gpu_lazy_creation_end(&lazy_scope);
    return result;
}

BTBHGPUResult btbh_gpu_window_scene_present_instances(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const float view_projection[16],
    const float camera_right[3],
    const float camera_up[3],
    const float camera_position[3],
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const float *instances,
    uint32_t transient_instance_count,
    uint32_t logical_instance_count,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    uint8_t clear_red,
    uint8_t clear_green,
    uint8_t clear_blue,
    uint8_t clear_alpha,
    BTBHGPUSceneReport *report
) {
    BTBHGPUSceneView camera_view;
    const bool camera_given =
        btbh_gpu_scene_camera_view(view_projection, camera_right, camera_up, camera_position, &camera_view);
    /* RFC 0017: the HDR passes' shader reference, then the frame's start inside the log's scope (an AUTO window takes
       an HDR change there, and the log names the switch's wait and what it makes). */
    btbh_gpu_window_hdr_remember_shaders(window, post_fragment_shader_path, shader_format);
    BTBHGPULazyCreationScope lazy_scope;
    btbh_gpu_lazy_creation_begin(window, BTBH_GPU_LAZY_CREATION_CALL_SCENE_PRESENT, &lazy_scope);
    btbh_gpu_window_hdr_frame_start(window);
    BTBHGPUFrameContext frame_context;
    btbh_gpu_window_frame_context_fill(window, &frame_context);
    const BTBHGPUResult result = btbh_gpu_window_scene_present_instances_internal(
        window,
        vertex_shader_path,
        animated_vertex_shader_path,
        fast_shadow_vertex_shader_path,
        fast_shadow_fragment_shader_path,
        shadow_vertex_shader_path,
        animated_shadow_vertex_shader_path,
        shadow_fragment_shader_path,
        fragment_shader_path,
        unshadowed_fragment_shader_path,
        post_vertex_shader_path,
        post_fragment_shader_path,
        shader_format,
        render_width,
        render_height,
        camera_given ? &camera_view : NULL,
        1u,
        false,
        NULL,
        lighting,
        post,
        instances,
        transient_instance_count,
        logical_instance_count,
        batches,
        NULL,
        NULL,
        batch_count,
        clear_red,
        clear_green,
        clear_blue,
        clear_alpha,
        0u,
        0u,
        NULL,
        &frame_context,
        report
    );
    if (result == BTBH_GPU_OK) {
        /* (0.21.0: the HDR state's knee from the tone mapper is the latest window present's; recorded here, on the
           calling thread, not by the frame's recording.) */
        btbh_gpu_window_hdr_note_tone_mapper(window, post);
    }
    btbh_gpu_lazy_creation_end(&lazy_scope);
    return result;
}

/* Makes what the next scene presents would make the first time they draw these batches with these settings,
   through the present's own steps (btbh_gpu_scene_prepare_frame, btbh_gpu_scene_ensure_model_pipelines,
   btbh_gpu_scene_ensure_frame_targets), and draws nothing: for output_width x output_height (0: the window's
   drawable size, as the present's own argument). btbh_gpu_window_scene_prewarm runs it for the window's frames,
   btbh_gpu_window_scene_prewarm_render_to_target in the window's aside runtime with a render's post settings, and
   (RFC 0014) btbh_gpu_window_scene_prewarm_views with views (NULL for the others; checked): a clipped frame's
   settings, its pipelines and a second view's own maps. batches: btbh_gpu_scene_prewarm_internal's (RFC 0016: the
   flagged batches the prepass can't draw without the bit). */
static BTBHGPUResult btbh_gpu_scene_prewarm_batches(
    BTBHGPUWindow *window,
    const BTBHGPUFrameContext *frame_context,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    uint32_t output_width,
    uint32_t output_height,
    const BTBHGPUSceneView *views,
    uint32_t view_count,
    BTBHGPUSceneReport *report
) {
    if (report == NULL) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    (void)memset(report, 0, sizeof(*report));
    const bool views_clipped = views != NULL && btbh_gpu_scene_views_clipped(views, view_count);
    if (window == NULL ||
        window->window == NULL ||
        window->device == NULL ||
        window->device->gpu == NULL ||
        !window->claimed ||
        vertex_shader_path == NULL ||
        animated_vertex_shader_path == NULL ||
        fast_shadow_vertex_shader_path == NULL ||
        fast_shadow_fragment_shader_path == NULL ||
        shadow_vertex_shader_path == NULL ||
        animated_shadow_vertex_shader_path == NULL ||
        shadow_fragment_shader_path == NULL ||
        fragment_shader_path == NULL ||
        unshadowed_fragment_shader_path == NULL ||
        post_vertex_shader_path == NULL ||
        post_fragment_shader_path == NULL ||
        render_width == 0u ||
        render_height == 0u ||
        !btbh_gpu_scene_lighting_valid(lighting) ||
        !btbh_gpu_scene_post_valid(post) ||
        batches == NULL ||
        batch_count == 0u ||
        btbh_gpu_scene_shader_format(shader_format) ==
            SDL_GPU_SHADERFORMAT_INVALID ||
        !btbh_gpu_scene_validate_batches(
            window,
            0u,
            batches,
            NULL,
            NULL,
            batch_count,
            false
        )) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "Invalid GPU scene prewarm"
        );
        return report->result;
    }
    if (window->pending_scene_ready || window->pending_command != NULL) {
        /* The frame's scene waits for its canvas: its targets must stay as they are until then. */
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "GPU scene prewarm while the frame's scene waits for its canvas"
        );
        return report->result;
    }
    if (!btbh_gpu_scene_validate_world_details(window, batches, NULL, NULL, 0u, batch_count, report) ||
        !btbh_gpu_scene_lean_post_valid(post, report)) {
        return report->result;
    }
    BTBHGPUSceneFrameSetup setup;
    if (!btbh_gpu_scene_prepare_frame(
            window,
            frame_context,
            fast_shadow_vertex_shader_path,
            fast_shadow_fragment_shader_path,
            shadow_vertex_shader_path,
            animated_shadow_vertex_shader_path,
            shadow_fragment_shader_path,
            fragment_shader_path,
            post_vertex_shader_path,
            post_fragment_shader_path,
            shader_format,
            render_width,
            render_height,
            output_width,
            views_clipped,
            lighting,
            post,
            batches,
            NULL,
            batch_count,
            true,
            btbh_gpu_scene_lean_spot_share(lighting, views, view_count),
            &setup,
            report
        )) {
        return report->result;
    }
    /* RFC 0019: the volumes' grids for the views given. */
    setup.volume_view_count = views != NULL ? view_count : 1u;
    /* RFC 0016 (since 0.21.0): BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS, the prepassed batches' unflagged pipelines
       too. */
    setup.prewarm_prepass_both_variants =
        (post->prewarm_flags & (uint8_t)BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS) != 0u;
    /* Which geometries are skinned, as the present finds them (the poses are sampled and dropped; no temporal
       palette is kept). */
    uint32_t *bone_offsets = NULL;
    uint32_t prepared_geometry_count = 0u;
    float *bone_matrices = NULL;
    uint32_t bone_count = 0u;
    BTBHGPUSceneTelemetryReport telemetry;
    SDL_zero(telemetry);
    if (!btbh_gpu_scene_prepare_bones(
            batches,
            batch_count,
            &bone_offsets,
            &prepared_geometry_count,
            &bone_matrices,
            &bone_count,
            false,
            &telemetry,
            NULL,
            NULL
        )) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "Could not prepare GPU animation pose"
        );
        return report->result;
    }
    free(bone_matrices);
    /* (RFC 0022: a lean frame reads its lean file, not the scene shaders.) */
    if ((setup.lean_set != (uint8_t)BTBH_GPU_SCENE_LEAN_OFF
            ? !btbh_gpu_scene_check_lean_shader(
                window->scene_runtime,
                batches,
                batch_count,
                fragment_shader_path,
                post_vertex_shader_path,
                shader_format,
                setup.lean_set,
                window->device->lean_detail_texture != NULL,
                report
            )
            : !btbh_gpu_scene_check_scene_shader(
                window->scene_runtime,
                batches,
                batch_count,
                fragment_shader_path,
                unshadowed_fragment_shader_path,
                shader_format,
                setup.shadows_active,
                setup.omni_shadows_active,
                setup.radiance_cascades_active,
                report
            )) ||
        !btbh_gpu_scene_check_rc_shader(
            window->scene_runtime,
            post,
            post_fragment_shader_path,
            shader_format,
            setup.radiance_cascades_active,
            report
        ) ||
        !btbh_gpu_scene_check_uv_rect_shaders(
            window->scene_runtime,
            batches,
            batch_count,
            vertex_shader_path,
            post_vertex_shader_path,
            shader_format,
            setup.radiance_cascades_active,
            report
        ) ||
        !btbh_gpu_scene_check_particle_shadow_shaders(
            window->scene_runtime,
            batches,
            batch_count,
            fragment_shader_path,
            unshadowed_fragment_shader_path,
            shader_format,
            setup.particle_shadow_active,
            setup.particle_shadow,
            setup.shadows_active,
            setup.omni_shadows_active,
            setup.radiance_cascades_active,
            setup.lean_set != (uint8_t)BTBH_GPU_SCENE_LEAN_OFF,
            report
        ) ||
        (setup.lean_set == (uint8_t)BTBH_GPU_SCENE_LEAN_OFF &&
         !btbh_gpu_scene_check_cover_shaders(
            window->scene_runtime,
            setup.cover,
            batches,
            batch_count,
            true,
            fragment_shader_path,
            unshadowed_fragment_shader_path,
            shader_format,
            setup.shadows_active,
            setup.omni_shadows_active,
            setup.radiance_cascades_active,
            report
        )) ||
        !btbh_gpu_scene_ensure_model_pipelines(
            window,
            vertex_shader_path,
            animated_vertex_shader_path,
            fast_shadow_fragment_shader_path,
            fragment_shader_path,
            unshadowed_fragment_shader_path,
            post_vertex_shader_path,
            shader_format,
            &setup,
            batches,
            batch_count,
            bone_offsets,
            prepared_geometry_count,
            NULL,
            true,
            report
        )) {
        free(bone_offsets);
        return report->result;
    }
    if (views_clipped) {
        /* RFC 0014: a clipped frame's shaders, pipelines and the second view's own maps, as the present decides them. */
        bool own_sun = false;
        bool own_spot = false;
        btbh_gpu_scene_view_own_maps(views, view_count, lighting, setup.shadow_enabled, &own_sun, &own_spot);
        if (!btbh_gpu_scene_check_view_shaders(
                window->scene_runtime,
                batches,
                batch_count,
                bone_offsets,
                vertex_shader_path,
                animated_vertex_shader_path,
                post_vertex_shader_path,
                shader_format,
                report
            ) ||
            !btbh_gpu_scene_ensure_view_pipelines(
                window,
                &setup,
                post_vertex_shader_path,
                post_fragment_shader_path,
                shader_format,
                NULL,
                report
            ) ||
            !btbh_gpu_scene_ensure_view_shadow_maps(
                window,
                own_sun,
                own_spot,
                setup.particle_shadow_active,
                setup.particle_shadow,
                report
            )) {
            free(bone_offsets);
            return report->result;
        }
    }
    free(bone_offsets);
    uint32_t drawable_width = 0u;
    uint32_t drawable_height = 0u;
    bool scene_distance_ready = false;
    if (!btbh_gpu_scene_ensure_frame_targets(
            window,
            frame_context,
            &setup,
            post,
            post_vertex_shader_path,
            post_fragment_shader_path,
            shader_format,
            render_width,
            render_height,
            output_width,
            output_height,
            &drawable_width,
            &drawable_height,
            &scene_distance_ready,
            report
        )) {
        if (report->result == BTBH_GPU_OK) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_WINDOW_FAILURE,
                SDL_GetError()
            );
        }
        return report->result;
    }
    /* Since 0.13.0, on Vulkan: when the core submitted command buffers since the device's last presented frame (a
       level's uploads, renders into targets, the prewarm's own uploads), wait for the GPU once, here. SDL 3.4 gives every
       command buffer a descriptor-set cache from a pool (last in, first out) and takes the caches back only in a submit
       that presents, or in a wait. A load's uploads emptied the pool, so the first frame after it drew with a new, empty
       cache and made a descriptor pool for each layout it bound, 15 for a scene: about 0.5 ms, and 24 ms once when the
       driver stalled in one. The wait gives every cache back, those the frames filled on top. Without such submissions
       nothing waits. */
    if (btbh_gpu_unpresented_submit_count() > 0u) {
        const char *driver = SDL_GetGPUDeviceDriver(window->device->gpu);
        if (driver != NULL && strcmp(driver, "vulkan") == 0) {
            (void)SDL_WaitForGPUIdle(window->device->gpu);
            btbh_gpu_note_command_buffers_settled();
        }
    }
    report->result = BTBH_GPU_OK;
    report->drawable_width = drawable_width;
    report->drawable_height = drawable_height;
    report->batch_count = batch_count;
    report->prepared_geometry_count = prepared_geometry_count;
    report->upscale_mode = setup.upscale_mode;
    report->message[0] = '\0';
    return report->result;
}

/* btbh_gpu_scene_prewarm_batches with the prewarm's own rules on top (since 0.21.0, asked for by Be The Bullet Hell
   v2):
   - the post's prewarm_flags: a bit this renderer doesn't know is refused (presents never read the byte);
   - RFC 0016: a batch with BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS that the prepass can't draw
     (btbh_gpu_scene_prepass_problem) is prewarmed without the bit, where the present refuses it (decision 5): the only
     present that can draw it draws it unflagged. The batches go on as a copy with those bits dropped, made only when
     there is such a batch (a prewarm without one allocates nothing new).
   - RFC 0019 (0.21.x): the same for BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES on a batch that can't carry it
     (btbh_gpu_scene_before_volumes_problem: opaque, refracting, or with IN_VOLUMES, which stays). The bit makes no
     pipeline of its own, so a batch that can carry it is prewarmed with it as without it. */
static BTBHGPUResult btbh_gpu_scene_prewarm_internal(
    BTBHGPUWindow *window,
    const BTBHGPUFrameContext *frame_context,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    uint32_t output_width,
    uint32_t output_height,
    const BTBHGPUSceneView *views,
    uint32_t view_count,
    BTBHGPUSceneReport *report
) {
    if (report == NULL) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    if (post != NULL && (post->prewarm_flags & (uint8_t)~(uint8_t)BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS) != 0u) {
        (void)memset(report, 0, sizeof(*report));
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "Invalid GPU scene prewarm: post prewarm_flags has a bit this renderer doesn't know"
        );
        return report->result;
    }
    BTBHGPUSceneGeometryBatch *dropped = NULL;
    if (batches != NULL) {
        for (uint32_t index = 0u; index < batch_count; ++index) {
            const bool drop_prepass = (batches[index].flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS) != 0u &&
                btbh_gpu_scene_prepass_problem(&batches[index]) != NULL;
            const bool drop_before_volumes =
                (batches[index].flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES) != 0u &&
                btbh_gpu_scene_before_volumes_problem(&batches[index]) != NULL;
            if (!drop_prepass && !drop_before_volumes) {
                continue;
            }
            if (dropped == NULL) {
                dropped = (BTBHGPUSceneGeometryBatch *)malloc((size_t)batch_count * sizeof(*dropped));
                if (dropped == NULL) {
                    (void)memset(report, 0, sizeof(*report));
                    btbh_gpu_scene_error(
                        report,
                        BTBH_GPU_PLATFORM_FAILURE,
                        "Could not allocate the GPU scene prewarm's batches"
                    );
                    return report->result;
                }
                (void)memcpy(dropped, batches, (size_t)batch_count * sizeof(*dropped));
            }
            if (drop_prepass) {
                dropped[index].flags2 &= (uint8_t)~(uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
            }
            if (drop_before_volumes) {
                dropped[index].flags2 &= (uint8_t)~(uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES;
            }
        }
    }
    const BTBHGPUResult result = btbh_gpu_scene_prewarm_batches(
        window,
        frame_context,
        vertex_shader_path,
        animated_vertex_shader_path,
        fast_shadow_vertex_shader_path,
        fast_shadow_fragment_shader_path,
        shadow_vertex_shader_path,
        animated_shadow_vertex_shader_path,
        shadow_fragment_shader_path,
        fragment_shader_path,
        unshadowed_fragment_shader_path,
        post_vertex_shader_path,
        post_fragment_shader_path,
        shader_format,
        render_width,
        render_height,
        lighting,
        post,
        dropped != NULL ? dropped : batches,
        batch_count,
        output_width,
        output_height,
        views,
        view_count,
        report
    );
    free(dropped);
    return result;
}

/* 0.19.1: a prewarm's end: the GPU objects it made (btbh_gpu_prewarm_count_end) in its report's
   prewarm_created_count, whatever its result (a call that fails part way keeps what it made, and says so). */
static BTBHGPUResult btbh_gpu_scene_prewarm_counted(
    BTBHGPUPrewarmCountScope *scope,
    const char *call,
    BTBHGPUSceneReport *report,
    BTBHGPUResult result
) {
    const uint32_t made = btbh_gpu_prewarm_count_end(scope, call);
    if (report != NULL) {
        report->prewarm_created_count = made;
    }
    return result;
}

BTBHGPUResult btbh_gpu_window_scene_prewarm(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    BTBHGPUSceneReport *report
) {
    /* (0.19.1: what it makes is counted, for its report's prewarm_created_count.) */
    BTBHGPUPrewarmCountScope count_scope;
    btbh_gpu_prewarm_count_begin(window, &count_scope);
    /* RFC 0017: the HDR passes' shader reference, and a frame's start (an AUTO window takes an HDR change). */
    btbh_gpu_window_hdr_remember_shaders(window, post_fragment_shader_path, shader_format);
    btbh_gpu_window_hdr_frame_start(window);
    if (window != NULL && window->hdr_active) {
        /* RFC 0017: an HDR window's frame texture, encode, fold and canvas RGBA16F pipelines too. */
        btbh_gpu_window_hdr_prewarm(window);
    }
    BTBHGPUFrameContext frame_context;
    btbh_gpu_window_frame_context_fill(window, &frame_context);
    const BTBHGPUResult result = btbh_gpu_scene_prewarm_internal(
        window,
        &frame_context,
        vertex_shader_path,
        animated_vertex_shader_path,
        fast_shadow_vertex_shader_path,
        fast_shadow_fragment_shader_path,
        shadow_vertex_shader_path,
        animated_shadow_vertex_shader_path,
        shadow_fragment_shader_path,
        fragment_shader_path,
        unshadowed_fragment_shader_path,
        post_vertex_shader_path,
        post_fragment_shader_path,
        shader_format,
        render_width,
        render_height,
        lighting,
        post,
        batches,
        batch_count,
        0u,
        0u,
        NULL,
        0u,
        report
    );
    return btbh_gpu_scene_prewarm_counted(&count_scope, "prewarm", report, result);
}

/* RFC 0019: whether a field texture is one the volumes take: a linear RGBA8 2D texture of this window. */
static const char *btbh_gpu_scene_volume_texture_problem(const BTBHGPUWindow *window, const BTBHGPUTexture *texture) {
    if (texture->owner != window) {
        return "is not this window's";
    }
    if (texture->layer_count != 0u || texture->heights != NULL || texture->color_target ||
        texture->format != SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM || texture->texture == NULL) {
        return "is not a linear RGBA8 2D texture (btbh_gpu_window_texture_create_rgba8_ex, linear colour space)";
    }
    return NULL;
}

/* RFC 0019 (lit volumes, phase 1): btbh_gpu.h. */
BTBHGPUResult btbh_gpu_window_scene_set_volumes(
    BTBHGPUWindow *window,
    const BTBHGPUSceneVolumes *volumes,
    BTBHGPUSceneReport *report
) {
    char message[256];
    message[0] = '\0';
    if (window == NULL) {
        (void)snprintf(message, sizeof(message), "Volumes: the window is NULL");
    } else if (volumes != NULL && btbh_volume_check(volumes, message, sizeof(message))) {
        for (uint32_t index = 0u; index < BTBH_GPU_SCENE_VOLUME_FIELD_COUNT && message[0] == '\0'; ++index) {
            const BTBHGPUSceneVolumeField *field = &volumes->fields[index];
            const char *problem = NULL;
            if (field->texture != NULL) {
                problem = btbh_gpu_scene_volume_texture_problem(window, field->texture);
                if (problem != NULL) {
                    (void)snprintf(message, sizeof(message), "Volume field %u: texture %s", index, problem);
                    break;
                }
            }
            if (field->previous_texture != NULL) {
                problem = btbh_gpu_scene_volume_texture_problem(window, field->previous_texture);
                if (problem == NULL && (field->previous_texture->width != field->texture->width ||
                        field->previous_texture->height != field->texture->height)) {
                    problem = "is not of texture's size";
                }
                if (problem != NULL) {
                    (void)snprintf(message, sizeof(message), "Volume field %u: previous_texture %s", index, problem);
                    break;
                }
            }
        }
    }
    if (message[0] != '\0') {
        if (report != NULL) {
            report->result = BTBH_GPU_INVALID_ARGUMENT;
            (void)snprintf(report->message, sizeof(report->message), "%s", message);
        }
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    if (volumes == NULL || volumes->quality == (uint8_t)BTBH_GPU_SCENE_VOLUME_QUALITY_OFF) {
        window->volumes_set = false;
        SDL_zero(window->volumes);
    } else {
        window->volumes = *volumes;
        if (volumes->volume_count > 0u) {
            (void)memcpy(window->volume_list, volumes->volumes, sizeof(*volumes->volumes) * volumes->volume_count);
        }
        window->volumes.volumes = window->volume_list;
        window->volumes_set = true;
    }
    if (report != NULL) {
        report->result = BTBH_GPU_OK;
        report->message[0] = '\0';
    }
    return BTBH_GPU_OK;
}

BTBHGPUResult btbh_gpu_window_scene_volume_report(
    BTBHGPUWindow *window,
    BTBHGPUSceneVolumeReport *report
) {
    if (window == NULL || report == NULL) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    *report = window->volume_report;
    return BTBH_GPU_OK;
}

/* RFC 0019: a texture going away leaves the window's volumes (btbh_gpu_texture_destroy): a field whose texture it is is
   dropped from the setting; one whose previous_texture it is reads its texture alone from then on. */
void btbh_gpu_window_volumes_forget_texture(BTBHGPUWindow *window, const BTBHGPUTexture *texture) {
    if (window == NULL || texture == NULL) {
        return;
    }
    for (uint32_t index = 0u; index < BTBH_GPU_SCENE_VOLUME_FIELD_COUNT; ++index) {
        BTBHGPUSceneVolumeField *field = &window->volumes.fields[index];
        if (field->texture == texture) {
            SDL_zerop(field);
        } else if (field->previous_texture == texture) {
            /* (The older write going first: the field reads texture alone.) */
            field->previous_texture = NULL;
        }
    }
}

void btbh_gpu_window_scene_volume_textures(
    BTBHGPUWindow *window,
    uint32_t view,
    SDL_GPUTexture **scatter,
    SDL_GPUTexture **emission,
    SDL_GPUTexture **integrated,
    SDL_GPUTexture **local,
    uint32_t grid[3]
) {
    BTBHGPUSceneRuntime *runtime = window != NULL ? window->scene_runtime : NULL;
    const BTBHGPUSceneVolumeView *volume_view =
        runtime != NULL && view < BTBH_GPU_SCENE_MAX_VIEWS ? &runtime->volumes.views[view] : NULL;
    *scatter = volume_view != NULL ? volume_view->scatter : NULL;
    *emission = volume_view != NULL ? volume_view->emission : NULL;
    *integrated = volume_view != NULL ? volume_view->integrated : NULL;
    *local = volume_view != NULL ? volume_view->local : NULL;
    for (uint32_t axis = 0u; axis < 3u; ++axis) {
        grid[axis] = volume_view != NULL ? volume_view->grid[axis] : 0u;
    }
}

void btbh_gpu_window_scene_volume_blocks(
    BTBHGPUWindow *window,
    uint32_t view,
    const BTBHVolumeFroxelUniforms **froxel,
    const BTBHVolumeIntegrateUniforms **integrate,
    const BTBHVolumeApplyUniforms **apply,
    const BTBHVolumeAnalyticUniforms **analytic,
    const BTBHVolumeRecord **records
) {
    BTBHGPUSceneRuntime *runtime = window != NULL ? window->scene_runtime : NULL;
    const bool ok = runtime != NULL && view < BTBH_GPU_SCENE_MAX_VIEWS;
    *froxel = ok ? &runtime->volumes.froxel_uniforms[view] : NULL;
    *integrate = ok ? &runtime->volumes.integrate_uniforms[view] : NULL;
    *apply = ok ? &runtime->volumes.apply_uniforms[view] : NULL;
    *analytic = ok ? &runtime->volumes.analytic_uniforms[view] : NULL;
    *records = ok ? runtime->volumes.records : NULL;
}

SDL_GPUTexture *btbh_gpu_window_scene_volume_visibility(BTBHGPUWindow *window, uint32_t view) {
    BTBHGPUSceneRuntime *runtime = window != NULL ? window->scene_runtime : NULL;
    if (runtime == NULL || view >= BTBH_GPU_SCENE_MAX_VIEWS) {
        return NULL;
    }
    /* (After a frame the one it wrote is the next frame's history: visibility_index.) */
    const BTBHGPUSceneVolumeView *volume_view = &runtime->volumes.views[view];
    return volume_view->visibility[volume_view->visibility_index];
}

uint32_t btbh_gpu_window_scene_volume_passes(BTBHGPUWindow *window) {
    BTBHGPUSceneRuntime *runtime = window != NULL ? window->scene_runtime : NULL;
    return runtime != NULL ? runtime->volumes.encoded_passes : 0u;
}

SDL_GPUTexture *btbh_gpu_window_scene_color_texture(BTBHGPUWindow *window, SDL_GPUTextureFormat *format) {
    BTBHGPUSceneRuntime *runtime = window != NULL ? window->scene_runtime : NULL;
    *format = runtime != NULL ? runtime->scene_color_format : SDL_GPU_TEXTUREFORMAT_INVALID;
    return runtime != NULL ? runtime->scene_color_texture : NULL;
}

/* RFC 0014 (since 0.16.0): the present with views (btbh_gpu.h). */
BTBHGPUResult btbh_gpu_window_scene_set_distortion(
    BTBHGPUWindow *window,
    const BTBHGPUSceneDistortionSource *sources,
    uint32_t source_count,
    float time_seconds,
    BTBHGPUSceneReport *report
) {
    char message[256];
    message[0] = '\0';
    if (window == NULL) {
        (void)snprintf(message, sizeof(message), "Distortion: the window is NULL");
    } else if (sources == NULL && source_count > 0u) {
        (void)snprintf(message, sizeof(message), "Distortion: sources is NULL with source_count %u", source_count);
    } else if (source_count > BTBH_GPU_SCENE_MAX_DISTORTION_SOURCES) {
        (void)snprintf(
            message,
            sizeof(message),
            "Distortion: source_count %u is above BTBH_GPU_SCENE_MAX_DISTORTION_SOURCES (%u)",
            source_count,
            BTBH_GPU_SCENE_MAX_DISTORTION_SOURCES
        );
    } else if (!isfinite(time_seconds)) {
        (void)snprintf(message, sizeof(message), "Distortion: time_seconds is not finite");
    } else {
        for (uint32_t index = 0u; index < source_count; ++index) {
            if (!btbh_distortion_source_check(&sources[index], index, message, sizeof(message))) {
                break;
            }
        }
    }
    if (message[0] != '\0') {
        if (window != NULL) {
            window->distortion_pending = false;
            window->distortion_source_count = 0u;
        }
        if (report != NULL) {
            report->result = BTBH_GPU_INVALID_ARGUMENT;
            (void)snprintf(report->message, sizeof(report->message), "%s", message);
        }
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    if (source_count > 0u) {
        (void)memcpy(window->distortion_sources, sources, sizeof(*sources) * source_count);
    }
    window->distortion_source_count = source_count;
    window->distortion_time = (double)time_seconds;
    window->distortion_pending = source_count > 0u;
    if (report != NULL) {
        report->result = BTBH_GPU_OK;
        report->message[0] = '\0';
    }
    return BTBH_GPU_OK;
}

/* RFC 0020 (since 0.18.0): the cover (btbh_gpu.h). */
BTBHGPUResult btbh_gpu_window_scene_set_cover(
    BTBHGPUWindow *window,
    const BTBHGPUSceneCover *cover,
    BTBHGPUSceneReport *report
) {
    char message[256];
    message[0] = '\0';
    if (window == NULL) {
        (void)snprintf(message, sizeof(message), "Cover: the window is NULL");
    } else {
        (void)btbh_cover_check(cover, message, sizeof(message));
    }
    if (message[0] != '\0') {
        if (report != NULL) {
            report->result = BTBH_GPU_INVALID_ARGUMENT;
            (void)snprintf(report->message, sizeof(report->message), "%s", message);
        }
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    if (cover != NULL) {
        window->cover = *cover;
    } else {
        SDL_zero(window->cover);
    }
    window->cover_set = cover != NULL;
    if (report != NULL) {
        report->result = BTBH_GPU_OK;
        report->message[0] = '\0';
    }
    return BTBH_GPU_OK;
}

void btbh_gpu_window_scene_material_targets(
    BTBHGPUWindow *window,
    SDL_GPUTexture **ambient,
    SDL_GPUTexture **ambient_specular,
    SDL_GPUTexture **normal,
    SDL_GPUTextureFormat *color_format,
    uint32_t *width,
    uint32_t *height
) {
    const BTBHGPUSceneRuntime *runtime = window != NULL ? window->scene_runtime : NULL;
    *color_format = runtime != NULL ? runtime->scene_color_format : SDL_GPU_TEXTUREFORMAT_INVALID;
    *ambient = runtime != NULL ? runtime->ambient_texture : NULL;
    *ambient_specular = runtime != NULL ? runtime->ambient_specular_texture : NULL;
    *normal = runtime != NULL ? runtime->normal_texture : NULL;
    *width = runtime != NULL ? runtime->scene_color_width : 0u;
    *height = runtime != NULL ? runtime->scene_color_height : 0u;
}

void btbh_gpu_window_scene_distortion_textures(
    BTBHGPUWindow *window,
    SDL_GPUTexture **field,
    uint32_t *field_width,
    uint32_t *field_height,
    SDL_GPUTexture **reactive
) {
    const BTBHGPUSceneRuntime *runtime = window != NULL ? window->scene_runtime : NULL;
    *field = runtime != NULL ? runtime->distortion_field : NULL;
    *field_width = runtime != NULL ? runtime->distortion_field_width : 0u;
    *field_height = runtime != NULL ? runtime->distortion_field_height : 0u;
    *reactive = runtime != NULL ? runtime->reactive_texture : NULL;
}

void btbh_gpu_window_scene_ssr_half_textures(
    BTBHGPUWindow *window,
    SDL_GPUTexture *textures[4],
    uint32_t *width,
    uint32_t *height,
    uint32_t *history
) {
    const BTBHGPUSceneRuntime *runtime = window != NULL ? window->scene_runtime : NULL;
    if (textures != NULL) {
        for (uint32_t index = 0u; index < 3u; ++index) {
            textures[index] = runtime != NULL ? runtime->ssr_half_textures[index] : NULL;
        }
        textures[3] = runtime != NULL ? runtime->ssr_half_class_texture : NULL;
    }
    if (width != NULL) {
        *width = runtime != NULL ? runtime->ssr_half_width : 0u;
    }
    if (height != NULL) {
        *height = runtime != NULL ? runtime->ssr_half_height : 0u;
    }
    if (history != NULL) {
        *history = runtime != NULL ? runtime->ssr_half_history : 0u;
    }
}

SDL_GPUTexture *btbh_gpu_window_scene_ssao_resolved_texture(BTBHGPUWindow *window) {
    return window != NULL && window->scene_runtime != NULL ? window->scene_runtime->ssao_resolved_texture : NULL;
}

BTBHGPUResult btbh_gpu_window_scene_present_views(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUSceneView *views,
    uint32_t view_count,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const float *instances,
    uint32_t transient_instance_count,
    uint32_t logical_instance_count,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *scene_visibility,
    const uint8_t *directional_shadow_visibility,
    uint32_t batch_count,
    uint8_t clear_red,
    uint8_t clear_green,
    uint8_t clear_blue,
    uint8_t clear_alpha,
    BTBHGPUSceneViewReport *view_reports,
    BTBHGPUSceneReport *report
) {
    /* RFC 0017: the HDR passes' shader reference, then the frame's start inside the log's scope (an AUTO window takes
       an HDR change there, and the log names the switch's wait and what it makes). */
    btbh_gpu_window_hdr_remember_shaders(window, post_fragment_shader_path, shader_format);
    BTBHGPULazyCreationScope lazy_scope;
    btbh_gpu_lazy_creation_begin(window, BTBH_GPU_LAZY_CREATION_CALL_SCENE_PRESENT, &lazy_scope);
    btbh_gpu_window_hdr_frame_start(window);
    BTBHGPUFrameContext frame_context;
    btbh_gpu_window_frame_context_fill(window, &frame_context);
    const BTBHGPUResult result = btbh_gpu_window_scene_present_instances_internal(
        window,
        vertex_shader_path,
        animated_vertex_shader_path,
        fast_shadow_vertex_shader_path,
        fast_shadow_fragment_shader_path,
        shadow_vertex_shader_path,
        animated_shadow_vertex_shader_path,
        shadow_fragment_shader_path,
        fragment_shader_path,
        unshadowed_fragment_shader_path,
        post_vertex_shader_path,
        post_fragment_shader_path,
        shader_format,
        render_width,
        render_height,
        views,
        view_count,
        true,
        view_reports,
        lighting,
        post,
        instances,
        transient_instance_count,
        logical_instance_count,
        batches,
        scene_visibility,
        directional_shadow_visibility,
        batch_count,
        clear_red,
        clear_green,
        clear_blue,
        clear_alpha,
        0u,
        0u,
        NULL,
        &frame_context,
        report
    );
    if (result == BTBH_GPU_OK) {
        /* (0.21.0: the HDR state's knee from the tone mapper is the latest window present's; recorded here, on the
           calling thread, not by the frame's recording.) */
        btbh_gpu_window_hdr_note_tone_mapper(window, post);
    }
    btbh_gpu_lazy_creation_end(&lazy_scope);
    return result;
}

/* RFC 0014 (since 0.16.0): the prewarm for views (btbh_gpu.h): the views refused as the present refuses them, then the
   window's prewarm with them. */
BTBHGPUResult btbh_gpu_window_scene_prewarm_views(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUSceneView *views,
    uint32_t view_count,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    BTBHGPUSceneReport *report
) {
    if (report == NULL) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    (void)memset(report, 0, sizeof(*report));
    if (!btbh_gpu_scene_views_valid(views, view_count, 0u, report)) {
        return report->result;
    }
    /* (0.19.1: what it makes is counted, for its report's prewarm_created_count.) */
    BTBHGPUPrewarmCountScope count_scope;
    btbh_gpu_prewarm_count_begin(window, &count_scope);
    /* RFC 0017: the HDR passes' shader reference, and a frame's start (an AUTO window takes an HDR change). */
    btbh_gpu_window_hdr_remember_shaders(window, post_fragment_shader_path, shader_format);
    btbh_gpu_window_hdr_frame_start(window);
    if (window != NULL && window->hdr_active) {
        /* RFC 0017: an HDR window's frame texture, encode, fold and canvas RGBA16F pipelines too. */
        btbh_gpu_window_hdr_prewarm(window);
    }
    BTBHGPUFrameContext frame_context;
    btbh_gpu_window_frame_context_fill(window, &frame_context);
    const BTBHGPUResult result = btbh_gpu_scene_prewarm_internal(
        window,
        &frame_context,
        vertex_shader_path,
        animated_vertex_shader_path,
        fast_shadow_vertex_shader_path,
        fast_shadow_fragment_shader_path,
        shadow_vertex_shader_path,
        animated_shadow_vertex_shader_path,
        shadow_fragment_shader_path,
        fragment_shader_path,
        unshadowed_fragment_shader_path,
        post_vertex_shader_path,
        post_fragment_shader_path,
        shader_format,
        render_width,
        render_height,
        lighting,
        post,
        batches,
        batch_count,
        0u,
        0u,
        views,
        view_count,
        report
    );
    return btbh_gpu_scene_prewarm_counted(&count_scope, "prewarm_views", report, result);
}

/* A target btbh_gpu_window_scene_render_to_target can render into (and its prewarm make ready): a 2D render
   target of this window. */
static bool btbh_gpu_scene_render_target_usable(
    const BTBHGPUWindow *window,
    const BTBHGPUTexture *target
) {
    return target != NULL &&
        target->owner == window &&
        target->texture != NULL &&
        target->color_target &&
        !btbh_gpu_texture_is_array(target) &&
        !btbh_gpu_texture_is_heightfield(target) &&
        target->width != 0u &&
        target->height != 0u;
}

/* The post settings a scene rendered into `target` runs with (btbh_gpu_window_scene_render_to_target, and its
   prewarm). Never temporal: FSR 3 runs as FSR 1, and the instance motions and the reset don't apply. The upscalers
   only enlarge: a render at the target's size or bigger is scaled bilinearly (a render twice the target's size is
   halved exactly), with no sharpening. */
static BTBHGPUScenePost btbh_gpu_scene_render_target_post(
    const BTBHGPUScenePost *post,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUTexture *target
) {
    BTBHGPUScenePost target_post = *post;
    if (target_post.upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3) {
        target_post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR1;
    }
    if (render_width >= target->width && render_height >= target->height) {
        target_post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    }
    target_post.temporal_instance_motions = NULL;
    target_post.temporal_instance_motion_count = 0u;
    target_post.temporal_reset = 0u;
    return target_post;
}

/* What a scene rendered into a target swaps out of the window while it runs (btbh_gpu_scene_enter_aside). */
typedef struct BTBHGPUSceneAsideSwap {
    BTBHGPUSceneRuntime *window_runtime;
    BTBHGPUSceneRuntime **slot;
    BTBHGPUSceneTelemetryReport window_telemetry;
    bool window_radiance_cascades_telemetry;
    /* The cost log's frame state (a failed render inside the aside cancels, which clears it). */
    SDL_GPUDevice *window_cost_split_device;
    bool window_cost_pass_frame;
    int window_cost_current_step;
    /* (RFC 0022: the window frame's tier=lean, kept across the render.) */
    bool window_cost_lean_frame;
} BTBHGPUSceneAsideSwap;

/* The runtime in `slot` in place of the window's own (btbh_gpu_window_scene_render_to_target and its prewarm: the
   window's aside runtime; since 0.15.0 a kept target view's, its own): its own scene targets, shadow maps, pipelines
   and (never temporal) state, so that the window's are neither read nor written. The cost log's splits are off
   meanwhile. btbh_gpu_scene_leave_aside puts the window's back. */
static void btbh_gpu_scene_enter_aside(
    BTBHGPUWindow *window,
    BTBHGPUSceneRuntime **slot,
    BTBHGPUSceneAsideSwap *swap
) {
    swap->window_runtime = window->scene_runtime;
    swap->slot = slot;
    swap->window_telemetry = window->scene_telemetry;
    swap->window_radiance_cascades_telemetry = window->radiance_cascades_telemetry_enabled;
    swap->window_cost_split_device = btbh_gpu_cost_split_device;
    swap->window_cost_pass_frame = btbh_gpu_cost_pass_frame;
    swap->window_cost_current_step = btbh_gpu_cost_current_step;
    swap->window_cost_lean_frame = btbh_gpu_cost_lean_frame;
    btbh_gpu_cost_abandon_frame();
    window->scene_runtime = *slot;
}

static void btbh_gpu_scene_leave_aside(BTBHGPUWindow *window, const BTBHGPUSceneAsideSwap *swap) {
    /* (The runtime may have been made, or released by a failure, in the call.) */
    *swap->slot = window->scene_runtime;
    window->scene_runtime = swap->window_runtime;
    window->scene_telemetry = swap->window_telemetry;
    window->radiance_cascades_telemetry_enabled = swap->window_radiance_cascades_telemetry;
    btbh_gpu_cost_split_device = swap->window_cost_split_device;
    btbh_gpu_cost_pass_frame = swap->window_cost_pass_frame;
    btbh_gpu_cost_current_step = swap->window_cost_current_step;
    btbh_gpu_cost_lean_frame = swap->window_cost_lean_frame;
}

/* Where the runtime a render into a target uses lives (since 0.15.0): render_to_target's, for no view or view_id 0;
   else the target view's own (the view is valid). */
static BTBHGPUSceneRuntime **btbh_gpu_scene_target_view_slot(
    BTBHGPUWindow *window,
    const BTBHGPUSceneTargetView *view
) {
    return view == NULL || view->view_id == 0u
        ? &window->aside_scene_runtime
        : &window->target_view_runtimes[view->view_id - 1u];
}

/* Whether a render into `target` takes `view` (since 0.15.0): a view_id up to the capacity, the reserved fields zero
   and a rect (both sizes nonzero) inside the target. No view is fine. */
static bool btbh_gpu_scene_target_view_valid(
    const BTBHGPUSceneTargetView *view,
    const BTBHGPUTexture *target
) {
    if (view == NULL) {
        return true;
    }
    if (view->view_id > BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY) {
        return false;
    }
    for (uint32_t index = 0u; index < 3u; ++index) {
        if (view->reserved[index] != 0u) {
            return false;
        }
    }
    if (view->scissor_width != 0u && view->scissor_height != 0u &&
        ((uint64_t)view->scissor_x + view->scissor_width > target->width ||
         (uint64_t)view->scissor_y + view->scissor_height > target->height)) {
        return false;
    }
    return true;
}

/* The scissor of a render at render_width x render_height into `target` with `view`'s rect (since 0.15.0): inactive
   without a rect, and for one that covers the whole target. mirrored (BTBHGPUScenePost.mirror_horizontal): the render
   size's passes run before the mirror's blit, so their rect is mirrored too, and lands on the view's once mirrored.
   The view is valid; a render size of 0 is refused later, before the rect is used. */
static BTBHGPUSceneScissor btbh_gpu_scene_target_scissor(
    const BTBHGPUSceneTargetView *view,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUTexture *target,
    bool mirrored
) {
    BTBHGPUSceneScissor scissor;
    SDL_zero(scissor);
    if (view == NULL ||
        view->scissor_width == 0u ||
        view->scissor_height == 0u ||
        (view->scissor_x == 0u &&
         view->scissor_y == 0u &&
         view->scissor_width == target->width &&
         view->scissor_height == target->height)) {
        return scissor;
    }
    scissor.active = true;
    scissor.output_width = target->width;
    scissor.output_height = target->height;
    scissor.render_width = render_width;
    scissor.render_height = render_height;
    scissor.output.x = (int)view->scissor_x;
    scissor.output.y = (int)view->scissor_y;
    scissor.output.w = (int)view->scissor_width;
    scissor.output.h = (int)view->scissor_height;
    if (render_width != 0u && render_height != 0u) {
        btbh_gpu_scene_scale_span(
            view->scissor_x,
            view->scissor_width,
            target->width,
            render_width,
            &scissor.render.x,
            &scissor.render.w
        );
        btbh_gpu_scene_scale_span(
            view->scissor_y,
            view->scissor_height,
            target->height,
            render_height,
            &scissor.render.y,
            &scissor.render.h
        );
        if (mirrored) {
            scissor.render.x = (int)render_width - (scissor.render.x + scissor.render.w);
        }
    }
    return scissor;
}

/* The 1x1 texture a target view's rect fills the target with outside it (since 0.15.0), in the target's format; NULL,
   with SDL's error set, when it can't be made. */
static SDL_GPUTexture *btbh_gpu_scene_create_target_clear_texture(
    SDL_GPUDevice *device,
    SDL_GPUTextureFormat format
) {
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = 1u;
    info.height = 1u;
    info.layer_count_or_depth = 1u;
    info.num_levels = 1u;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    return SDL_CreateGPUTexture(device, &info);
}

/* Whether `runtime` (NULL: not made yet) holds the fill texture for a target of `format`. */
static bool btbh_gpu_scene_has_target_clear_texture(
    const BTBHGPUSceneRuntime *runtime,
    SDL_GPUTextureFormat format
) {
    return runtime != NULL && runtime->target_clear_texture != NULL && runtime->target_clear_format == format;
}

/* Gives `runtime` its fill texture (made for `format`), releasing one of another format. */
static void btbh_gpu_scene_install_target_clear_texture(
    SDL_GPUDevice *device,
    BTBHGPUSceneRuntime *runtime,
    SDL_GPUTexture *texture,
    SDL_GPUTextureFormat format
) {
    if (runtime->target_clear_texture != NULL) {
        SDL_ReleaseGPUTexture(device, runtime->target_clear_texture);
    }
    runtime->target_clear_texture = texture;
    runtime->target_clear_format = format;
}

/* The fill texture in the window's current scene runtime (the prewarm's), made where missing or of another format.
   False, with the report set, when it can't be made. */
static bool btbh_gpu_scene_ensure_target_clear_texture(
    BTBHGPUWindow *window,
    SDL_GPUTextureFormat format,
    BTBHGPUSceneReport *report
) {
    if (btbh_gpu_scene_has_target_clear_texture(window->scene_runtime, format)) {
        return true;
    }
    SDL_GPUDevice *device = window->device->gpu;
    SDL_GPUTexture *texture = btbh_gpu_scene_create_target_clear_texture(device, format);
    if (texture == NULL) {
        btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
        return false;
    }
    btbh_gpu_scene_install_target_clear_texture(device, window->scene_runtime, texture, format);
    return true;
}

/* Fills `target` outside `rect` (in its pixels) with the clear colour (since 0.15.0), after the finished scene was
   blitted into it whole: the 1x1 texture is cleared to the colour and blitted, unfiltered, over each of the four bands
   round the rect. A clear stores the colour as the target's format does (an 8-bit UNORM target: these bytes; an sRGB
   one: their sRGB encoding). False when the clear's pass can't begin. */
static bool btbh_gpu_scene_fill_outside_rect(
    SDL_GPUCommandBuffer *command,
    BTBHGPUSceneRuntime *runtime,
    const BTBHGPUTexture *target,
    const SDL_Rect *rect,
    uint8_t clear_red,
    uint8_t clear_green,
    uint8_t clear_blue,
    uint8_t clear_alpha
) {
    SDL_GPUColorTargetInfo clear;
    SDL_zero(clear);
    clear.texture = runtime->target_clear_texture;
    clear.clear_color.r = (float)clear_red / 255.0f;
    clear.clear_color.g = (float)clear_green / 255.0f;
    clear.clear_color.b = (float)clear_blue / 255.0f;
    clear.clear_color.a = (float)clear_alpha / 255.0f;
    clear.load_op = SDL_GPU_LOADOP_CLEAR;
    clear.store_op = SDL_GPU_STOREOP_STORE;
    clear.cycle = true;
    SDL_InsertGPUDebugLabel(command, "BTBH Scene To Target Outside Rect");
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(command, &clear, 1u, NULL);
    if (pass == NULL) {
        return false;
    }
    SDL_EndGPURenderPass(pass);
    const uint32_t right = (uint32_t)rect->x + (uint32_t)rect->w;
    const uint32_t bottom = (uint32_t)rect->y + (uint32_t)rect->h;
    /* x, y, w, h: above the rect, below it (full width), left of it and right of it (its height). */
    const uint32_t bands[4][4] = {
        {0u, 0u, target->width, (uint32_t)rect->y},
        {0u, bottom, target->width, target->height - bottom},
        {0u, (uint32_t)rect->y, (uint32_t)rect->x, (uint32_t)rect->h},
        {right, (uint32_t)rect->y, target->width - right, (uint32_t)rect->h},
    };
    for (uint32_t band = 0u; band < 4u; ++band) {
        if (bands[band][2] == 0u || bands[band][3] == 0u) {
            continue;
        }
        SDL_GPUBlitInfo blit;
        SDL_zero(blit);
        blit.source.texture = runtime->target_clear_texture;
        blit.source.w = 1u;
        blit.source.h = 1u;
        blit.destination.texture = target->texture;
        blit.destination.x = bands[band][0];
        blit.destination.y = bands[band][1];
        blit.destination.w = bands[band][2];
        blit.destination.h = bands[band][3];
        blit.load_op = SDL_GPU_LOADOP_LOAD;
        blit.filter = SDL_GPU_FILTER_NEAREST;
        SDL_BlitGPUTexture(command, &blit);
    }
    return true;
}

/* btbh_gpu_window_scene_prewarm for a render into `target`: the prewarm's steps in the runtime that render uses (the
   window's aside runtime, or a kept target view's own since 0.15.0), with the render's post settings and the target's
   size, as the render runs the present's; and for a view with a rect, its fill texture. */
static BTBHGPUResult btbh_gpu_scene_prewarm_to_target_internal(
    BTBHGPUWindow *window,
    BTBHGPUTexture *target,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const BTBHGPUSceneTargetView *view,
    BTBHGPUSceneReport *report
) {
    if (report == NULL) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    (void)memset(report, 0, sizeof(*report));
    if (window == NULL ||
        window->window == NULL ||
        window->device == NULL ||
        window->device->gpu == NULL ||
        !window->claimed ||
        post == NULL ||
        !btbh_gpu_scene_render_target_usable(window, target)) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "Invalid GPU scene prewarm for a render target"
        );
        return report->result;
    }
    if (!btbh_gpu_scene_target_view_valid(view, target)) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "Invalid GPU scene target view (its id, a reserved field or its rect)"
        );
        return report->result;
    }
    const BTBHGPUScenePost target_post =
        btbh_gpu_scene_render_target_post(post, render_width, render_height, target);
    const BTBHGPUSceneScissor scissor = btbh_gpu_scene_target_scissor(
        view,
        render_width,
        render_height,
        target,
        target_post.mirror_horizontal != 0u
    );
    BTBHGPUFrameContext frame_context;
    btbh_gpu_window_frame_context_fill(window, &frame_context);
    /* RFC 0017: a render into a target is SDR, in the target format. */
    btbh_gpu_frame_context_for_target(&frame_context);
    BTBHGPUSceneAsideSwap swap;
    btbh_gpu_scene_enter_aside(window, btbh_gpu_scene_target_view_slot(window, view), &swap);
    BTBHGPUResult result = btbh_gpu_scene_prewarm_internal(
        window,
        &frame_context,
        vertex_shader_path,
        animated_vertex_shader_path,
        fast_shadow_vertex_shader_path,
        fast_shadow_fragment_shader_path,
        shadow_vertex_shader_path,
        animated_shadow_vertex_shader_path,
        shadow_fragment_shader_path,
        fragment_shader_path,
        unshadowed_fragment_shader_path,
        post_vertex_shader_path,
        post_fragment_shader_path,
        shader_format,
        render_width,
        render_height,
        lighting,
        &target_post,
        batches,
        batch_count,
        target->width,
        target->height,
        NULL,
        0u,
        report
    );
    if (result == BTBH_GPU_OK &&
        scissor.active &&
        !btbh_gpu_scene_ensure_target_clear_texture(window, target->format, report)) {
        result = report->result;
    }
    btbh_gpu_scene_leave_aside(window, &swap);
    return result;
}

BTBHGPUResult btbh_gpu_window_scene_prewarm_render_to_target(
    BTBHGPUWindow *window,
    BTBHGPUTexture *target,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    BTBHGPUSceneReport *report
) {
    /* (0.19.1: what it makes is counted, for its report's prewarm_created_count.) */
    BTBHGPUPrewarmCountScope count_scope;
    btbh_gpu_prewarm_count_begin(window, &count_scope);
    const BTBHGPUResult result = btbh_gpu_scene_prewarm_to_target_internal(
        window,
        target,
        vertex_shader_path,
        animated_vertex_shader_path,
        fast_shadow_vertex_shader_path,
        fast_shadow_fragment_shader_path,
        shadow_vertex_shader_path,
        animated_shadow_vertex_shader_path,
        shadow_fragment_shader_path,
        fragment_shader_path,
        unshadowed_fragment_shader_path,
        post_vertex_shader_path,
        post_fragment_shader_path,
        shader_format,
        render_width,
        render_height,
        lighting,
        post,
        batches,
        batch_count,
        NULL,
        report
    );
    return btbh_gpu_scene_prewarm_counted(&count_scope, "prewarm_render_to_target", report, result);
}

BTBHGPUResult btbh_gpu_window_scene_prewarm_render_to_target_view(
    BTBHGPUWindow *window,
    BTBHGPUTexture *target,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const BTBHGPUSceneTargetView *view,
    BTBHGPUSceneReport *report
) {
    /* (0.19.1: what it makes is counted, for its report's prewarm_created_count.) */
    BTBHGPUPrewarmCountScope count_scope;
    btbh_gpu_prewarm_count_begin(window, &count_scope);
    const BTBHGPUResult result = btbh_gpu_scene_prewarm_to_target_internal(
        window,
        target,
        vertex_shader_path,
        animated_vertex_shader_path,
        fast_shadow_vertex_shader_path,
        fast_shadow_fragment_shader_path,
        shadow_vertex_shader_path,
        animated_shadow_vertex_shader_path,
        shadow_fragment_shader_path,
        fragment_shader_path,
        unshadowed_fragment_shader_path,
        post_vertex_shader_path,
        post_fragment_shader_path,
        shader_format,
        render_width,
        render_height,
        lighting,
        post,
        batches,
        batch_count,
        view,
        report
    );
    return btbh_gpu_scene_prewarm_counted(&count_scope, "prewarm_render_to_target_view", report, result);
}

/* A scene drawn into a render target apart from the window's frame (a unit's portrait). It renders
   with another runtime in place of the window's own: its own scene targets at this render size, its
   own shadow maps and its own (never temporal) state. So the window's runtime (the FSR 3 history, the
   previous view-projection and bone palettes, the retained shadow maps, the radiance cascades' history)
   is neither read nor written, and its targets keep the frame's size. Models, meshes, textures and
   instance buffers are the window's, shared. The finished scene, upscaled to the target's size (FSR 1
   or Lanczos as asked, else bilinear), is blitted into the target and submitted here.
   view (since 0.15.0, btbh_gpu_window_scene_render_to_target_view; NULL for render_to_target): view_id 0 renders with
   the window's aside runtime, every call afresh, as render_to_target; 1 and up with the view's own runtime, kept from
   call to call (its retained shadow maps, its shadow frame count and its cascades' history). Its rect limits the
   passes (BTBHGPUSceneScissor), and the target is filled with the clear colour outside it. */
static BTBHGPUResult btbh_gpu_scene_render_to_target_internal(
    BTBHGPUWindow *window,
    BTBHGPUTexture *target,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const float view_projection[16],
    const float camera_right[3],
    const float camera_up[3],
    const float camera_position[3],
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const float *instances,
    uint32_t transient_instance_count,
    uint32_t logical_instance_count,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *scene_visibility,
    const uint8_t *directional_shadow_visibility,
    uint32_t batch_count,
    uint8_t clear_red,
    uint8_t clear_green,
    uint8_t clear_blue,
    uint8_t clear_alpha,
    const BTBHGPUSceneTargetView *view,
    BTBHGPUSceneReport *report
) {
    if (report == NULL) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    (void)memset(report, 0, sizeof(*report));
    if (window == NULL ||
        window->window == NULL ||
        window->device == NULL ||
        window->device->gpu == NULL ||
        !window->claimed ||
        post == NULL ||
        !btbh_gpu_scene_render_target_usable(window, target)) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "GPU scene cannot render into that target"
        );
        return report->result;
    }
    if (!btbh_gpu_scene_target_view_valid(view, target)) {
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "Invalid GPU scene target view (its id, a reserved field or its rect)"
        );
        return report->result;
    }
    if (window->pending_scene_ready || window->pending_command != NULL) {
        /* The frame's scene waits for its canvas; rendering now would drop it. */
        btbh_gpu_scene_error(
            report,
            BTBH_GPU_INVALID_ARGUMENT,
            "GPU scene to a target while the frame's scene waits for its canvas"
        );
        return report->result;
    }
    const BTBHGPUScenePost target_post =
        btbh_gpu_scene_render_target_post(post, render_width, render_height, target);
    const BTBHGPUSceneScissor scissor = btbh_gpu_scene_target_scissor(
        view,
        render_width,
        render_height,
        target,
        target_post.mirror_horizontal != 0u
    );
    const bool kept = view != NULL && view->view_id != 0u;
    BTBHGPUFrameContext frame_context;
    btbh_gpu_window_frame_context_fill(window, &frame_context);
    /* RFC 0017: a render into a target is SDR, in the target format. */
    btbh_gpu_frame_context_for_target(&frame_context);
    BTBHGPULazyCreationScope lazy_scope;
    btbh_gpu_lazy_creation_begin(window, BTBH_GPU_LAZY_CREATION_CALL_RENDER_TO_TARGET, &lazy_scope);
    BTBHGPUSceneAsideSwap swap;
    btbh_gpu_scene_enter_aside(window, btbh_gpu_scene_target_view_slot(window, view), &swap);
    /* A rect's fill texture, made before the present: a present that returns OK has committed the window's upload
       queue (its copies are in the command buffer), so nothing after it may cancel that command buffer. Made apart
       from the runtime (which the present may make first), and handed to it once the present succeeded; released if
       the present refused or failed, so that a refused call leaves the window as it was. (What
       btbh_gpu_window_scene_prewarm_render_to_target_view makes for a view with a rect.) */
    SDL_GPUTexture *fresh_clear_texture = NULL;
    if (scissor.active && !btbh_gpu_scene_has_target_clear_texture(window->scene_runtime, target->format)) {
        btbh_gpu_lazy_creation_prewarm_step(true);
        fresh_clear_texture = btbh_gpu_scene_create_target_clear_texture(window->device->gpu, target->format);
        btbh_gpu_lazy_creation_prewarm_step(false);
        if (fresh_clear_texture == NULL) {
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, SDL_GetError());
            btbh_gpu_scene_leave_aside(window, &swap);
            btbh_gpu_lazy_creation_end(&lazy_scope);
            return report->result;
        }
    }
    BTBHGPUSceneView camera_view;
    const bool camera_given =
        btbh_gpu_scene_camera_view(view_projection, camera_right, camera_up, camera_position, &camera_view);
    if (!kept) {
        /* Each such scene starts afresh: no shadow map kept from the last one (whatever the window's shadow
           update periods), no radiance-cascade history (two portraits are two pictures). A kept view's runtime
           keeps both, as the window's does from frame to frame. */
        btbh_gpu_window_scene_submission_finished(window, false);
    }
    /* (The cost log's line for this call counts the triangles drawn from here.) */
    const uint64_t cost_main_triangles = btbh_gpu_cost_pass_triangles(BTBH_GPU_COST_PASS_MAIN);
    const uint64_t cost_shadow_triangles = btbh_gpu_cost_pass_triangles(BTBH_GPU_COST_PASS_SHADOW);
    const BTBHGPUResult result =
        btbh_gpu_window_scene_present_instances_internal(
            window,
            vertex_shader_path,
            animated_vertex_shader_path,
            fast_shadow_vertex_shader_path,
            fast_shadow_fragment_shader_path,
            shadow_vertex_shader_path,
            animated_shadow_vertex_shader_path,
            shadow_fragment_shader_path,
            fragment_shader_path,
            unshadowed_fragment_shader_path,
            post_vertex_shader_path,
            post_fragment_shader_path,
            shader_format,
            render_width,
            render_height,
            camera_given ? &camera_view : NULL,
            1u,
            false,
            NULL,
            lighting,
            &target_post,
            instances,
            transient_instance_count,
            logical_instance_count,
            batches,
            scene_visibility,
            directional_shadow_visibility,
            batch_count,
            clear_red,
            clear_green,
            clear_blue,
            clear_alpha,
            target->width,
            target->height,
            scissor.active ? &scissor : NULL,
            &frame_context,
            report
        );
    if (result == BTBH_GPU_OK) {
        BTBHGPUSceneRuntime *runtime = window->scene_runtime;
        SDL_GPUCommandBuffer *command = window->pending_command;
        window->pending_command = NULL;
        window->pending_scene_ready = false;
        if (fresh_clear_texture != NULL) {
            btbh_gpu_scene_install_target_clear_texture(
                window->device->gpu,
                runtime,
                fresh_clear_texture,
                target->format
            );
            fresh_clear_texture = NULL;
        }
        /* The composite is at the target's size after an upscale, else at the render size: a blit
           scales it (bilinearly; a render twice the target's size is halved exactly). */
        SDL_GPUBlitInfo blit;
        SDL_zero(blit);
        blit.source.texture = runtime->composite_color_texture;
        blit.source.w = runtime->composite_width;
        blit.source.h = runtime->composite_height;
        blit.destination.texture = target->texture;
        blit.destination.w = target->width;
        blit.destination.h = target->height;
        blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
        blit.filter = runtime->composite_width == target->width &&
                runtime->composite_height == target->height
            ? SDL_GPU_FILTER_NEAREST
            : SDL_GPU_FILTER_LINEAR;
        SDL_InsertGPUDebugLabel(command, "BTBH Scene To Target");
        SDL_BlitGPUTexture(command, &blit);
        /* A target view's rect: outside it, the clear colour (the blit filtered across its border). If the fill's
           pass can't begin, what was recorded is still submitted, as a frame holding queued uploads is when the canvas
           drops it (btbh_gpu_window_finish_pending_frame): the queue was committed with this command buffer. The call
           then fails, the target holding the scene but not the fill. */
        char fill_error[256];
        fill_error[0] = '\0';
        if (scissor.active &&
            !btbh_gpu_scene_fill_outside_rect(
                command,
                runtime,
                target,
                &scissor.output,
                clear_red,
                clear_green,
                clear_blue,
                clear_alpha
            )) {
            (void)snprintf(fill_error, sizeof(fill_error), "GPU scene could not fill outside the rect: %s",
                SDL_GetError());
        }
        bool submitted = false;
        if (btbh_gpu_cost_log_enabled()) {
            /* The cost log times it alone (since 0.16.0): BTBH_GPU_COST_TARGET. */
            submitted = btbh_gpu_cost_submit_target(
                window->device->gpu,
                command,
                view,
                target,
                render_width,
                render_height,
                cost_main_triangles,
                cost_shadow_triangles
            );
        } else {
            const uint64_t submit_started_ticks = btbh_gpu_lazy_creation_clock();
            submitted = SDL_SubmitGPUCommandBuffer(command);
            btbh_gpu_lazy_creation_call_timed(BTBH_GPU_LAZY_CALL_TARGET_SUBMIT, submit_started_ticks);
        }
        btbh_gpu_window_scene_submission_finished(window, submitted);
        if (!submitted) {
            btbh_gpu_scene_error(
                report,
                BTBH_GPU_DEVICE_FAILURE,
                SDL_GetError()
            );
        } else if (fill_error[0] != '\0') {
            btbh_gpu_scene_error(report, BTBH_GPU_DEVICE_FAILURE, fill_error);
        }
    }
    if (fresh_clear_texture != NULL) {
        /* The present refused or failed: the texture made for it goes. */
        SDL_ReleaseGPUTexture(window->device->gpu, fresh_clear_texture);
    }
    btbh_gpu_scene_leave_aside(window, &swap);
    btbh_gpu_lazy_creation_end(&lazy_scope);
    return report->result;
}

BTBHGPUResult btbh_gpu_window_scene_render_to_target(
    BTBHGPUWindow *window,
    BTBHGPUTexture *target,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const float view_projection[16],
    const float camera_right[3],
    const float camera_up[3],
    const float camera_position[3],
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const float *instances,
    uint32_t transient_instance_count,
    uint32_t logical_instance_count,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *scene_visibility,
    const uint8_t *directional_shadow_visibility,
    uint32_t batch_count,
    uint8_t clear_red,
    uint8_t clear_green,
    uint8_t clear_blue,
    uint8_t clear_alpha,
    BTBHGPUSceneReport *report
) {
    return btbh_gpu_scene_render_to_target_internal(
        window,
        target,
        vertex_shader_path,
        animated_vertex_shader_path,
        fast_shadow_vertex_shader_path,
        fast_shadow_fragment_shader_path,
        shadow_vertex_shader_path,
        animated_shadow_vertex_shader_path,
        shadow_fragment_shader_path,
        fragment_shader_path,
        unshadowed_fragment_shader_path,
        post_vertex_shader_path,
        post_fragment_shader_path,
        shader_format,
        render_width,
        render_height,
        view_projection,
        camera_right,
        camera_up,
        camera_position,
        lighting,
        post,
        instances,
        transient_instance_count,
        logical_instance_count,
        batches,
        scene_visibility,
        directional_shadow_visibility,
        batch_count,
        clear_red,
        clear_green,
        clear_blue,
        clear_alpha,
        NULL,
        report
    );
}

BTBHGPUResult btbh_gpu_window_scene_render_to_target_view(
    BTBHGPUWindow *window,
    BTBHGPUTexture *target,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const float view_projection[16],
    const float camera_right[3],
    const float camera_up[3],
    const float camera_position[3],
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const float *instances,
    uint32_t transient_instance_count,
    uint32_t logical_instance_count,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *scene_visibility,
    const uint8_t *directional_shadow_visibility,
    uint32_t batch_count,
    uint8_t clear_red,
    uint8_t clear_green,
    uint8_t clear_blue,
    uint8_t clear_alpha,
    const BTBHGPUSceneTargetView *view,
    BTBHGPUSceneReport *report
) {
    return btbh_gpu_scene_render_to_target_internal(
        window,
        target,
        vertex_shader_path,
        animated_vertex_shader_path,
        fast_shadow_vertex_shader_path,
        fast_shadow_fragment_shader_path,
        shadow_vertex_shader_path,
        animated_shadow_vertex_shader_path,
        shadow_fragment_shader_path,
        fragment_shader_path,
        unshadowed_fragment_shader_path,
        post_vertex_shader_path,
        post_fragment_shader_path,
        shader_format,
        render_width,
        render_height,
        view_projection,
        camera_right,
        camera_up,
        camera_position,
        lighting,
        post,
        instances,
        transient_instance_count,
        logical_instance_count,
        batches,
        scene_visibility,
        directional_shadow_visibility,
        batch_count,
        clear_red,
        clear_green,
        clear_blue,
        clear_alpha,
        view,
        report
    );
}

BTBHGPUTexture *btbh_gpu_window_capture_pending_scene_texture(
    BTBHGPUWindow *window,
    BTBHGPUTextureReport *report
) {
    if (report == NULL) {
        return NULL;
    }
    (void)memset(report, 0, sizeof(*report));
    if (
        window == NULL ||
        window->window == NULL ||
        window->device == NULL ||
        window->device->gpu == NULL ||
        !window->pending_scene_ready ||
        window->scene_runtime == NULL ||
        window->scene_runtime->composite_color_texture == NULL ||
        window->scene_runtime->composite_width == 0u ||
        window->scene_runtime->composite_height == 0u
    ) {
        report->result = BTBH_GPU_INVALID_ARGUMENT;
        (void)snprintf(
            report->message,
            sizeof(report->message),
            "%s",
            "GPU scene frame is not available for capture"
        );
        return NULL;
    }

    if (window->pending_command != NULL) {
        SDL_GPUCommandBuffer *scene_command =
            window->pending_command;
        window->pending_command = NULL;
        /* (Submitted outside the canvas: no split or pass pieces for this frame's cost-log line. The scene stays the
           window's pending frame, whose line the canvas still prints, so it keeps its tier: since 0.25.0, a frozen
           frame made from a lean present says tier=lean.) */
        const bool lean_frame = btbh_gpu_cost_lean_frame;
        btbh_gpu_cost_abandon_frame();
        btbh_gpu_cost_lean_frame = lean_frame;
        if (!SDL_SubmitGPUCommandBuffer(scene_command)) {
            btbh_gpu_cost_lean_frame = false;
            window->pending_scene_ready = false;
            btbh_gpu_window_scene_submission_finished(
                window,
                false
            );
            report->result = BTBH_GPU_DEVICE_FAILURE;
            (void)snprintf(
                report->message,
                sizeof(report->message),
                "%s",
                SDL_GetError()
            );
            return NULL;
        }
    }

    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    SDL_GPUDevice *device = window->device->gpu;
    /* The composite's format: the frame format the tail was made in (RFC 0017: RGBA16F while HDR is on). */
    const SDL_GPUTextureFormat capture_format =
        runtime->tail_format != SDL_GPU_TEXTUREFORMAT_INVALID
            ? runtime->tail_format
            : SDL_GetGPUSwapchainTextureFormat(device, window->window);
    BTBHGPUTexture *capture = btbh_gpu_window_texture_create_empty(
        window,
        runtime->composite_width,
        runtime->composite_height,
        capture_format,
        SDL_GPU_TEXTUREUSAGE_SAMPLER |
            SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
        BTBH_GPU_TEXTURE_FILTER_LINEAR,
        BTBH_GPU_TEXTURE_WRAP_CLAMP,
        report
    );
    if (capture == NULL) {
        return NULL;
    }

    SDL_GPUCommandBuffer *command =
        SDL_AcquireGPUCommandBuffer(device);
    if (command == NULL) {
        btbh_gpu_texture_destroy(capture);
        report->result = BTBH_GPU_DEVICE_FAILURE;
        (void)snprintf(
            report->message,
            sizeof(report->message),
            "%s",
            SDL_GetError()
        );
        return NULL;
    }
    SDL_InsertGPUDebugLabel(command, "BTBH Scene Capture");
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
    if (copy == NULL) {
        (void)SDL_CancelGPUCommandBuffer(command);
        btbh_gpu_texture_destroy(capture);
        report->result = BTBH_GPU_DEVICE_FAILURE;
        (void)snprintf(
            report->message,
            sizeof(report->message),
            "%s",
            SDL_GetError()
        );
        return NULL;
    }
    SDL_GPUTextureLocation source;
    SDL_GPUTextureLocation destination;
    SDL_zero(source);
    SDL_zero(destination);
    source.texture = runtime->composite_color_texture;
    destination.texture = capture->texture;
    SDL_CopyGPUTextureToTexture(
        copy,
        &source,
        &destination,
        runtime->composite_width,
        runtime->composite_height,
        1u,
        false
    );
    SDL_EndGPUCopyPass(copy);
    if (!SDL_SubmitGPUCommandBuffer(command)) {
        btbh_gpu_texture_destroy(capture);
        report->result = BTBH_GPU_DEVICE_FAILURE;
        (void)snprintf(
            report->message,
            sizeof(report->message),
            "%s",
            SDL_GetError()
        );
        return NULL;
    }

    report->result = BTBH_GPU_OK;
    report->width = capture->width;
    report->height = capture->height;
    report->mip_count = 1u;
    report->message[0] = '\0';
    return capture;
}

bool btbh_gpu_window_blit_pending_scene(
    BTBHGPUWindow *window,
    SDL_GPUCommandBuffer *command,
    SDL_GPUTexture *destination,
    uint32_t destination_width,
    uint32_t destination_height
) {
    if (
        window == NULL ||
        command == NULL ||
        destination == NULL ||
        destination_width == 0u ||
        destination_height == 0u ||
        !window->pending_scene_ready ||
        window->scene_runtime == NULL ||
        window->scene_runtime->composite_color_texture == NULL ||
        window->scene_runtime->composite_width == 0u ||
        window->scene_runtime->composite_height == 0u
    ) {
        return false;
    }

    SDL_GPUBlitInfo blit;
    SDL_zero(blit);
    blit.source.texture =
        window->scene_runtime->composite_color_texture;
    blit.source.w = window->scene_runtime->composite_width;
    blit.source.h = window->scene_runtime->composite_height;
    blit.destination.texture = destination;
    blit.destination.w = destination_width;
    blit.destination.h = destination_height;
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
    blit.filter = SDL_GPU_FILTER_LINEAR;
    SDL_InsertGPUDebugLabel(command, "BTBH Scene Composite");
    SDL_BlitGPUTexture(command, &blit);
    return true;
}

/* RFC 0017: the composite's format (the frame format the window's tail was made in). */
static SDL_GPUTextureFormat btbh_gpu_scene_composite_format(const BTBHGPUWindow *window) {
    return window->scene_runtime->tail_format != SDL_GPU_TEXTUREFORMAT_INVALID
        ? window->scene_runtime->tail_format
        : SDL_GetGPUSwapchainTextureFormat(window->device->gpu, window->window);
}

/* RFC 0017: a copy's destination: the composite's format (copied), the target format under an HDR frame (folded), or
   RGBA16F under an SDR frame (blitted) when it is a colour target (a FRAME_FORMAT render target, a capture): 0.16.1
   refused every other format, and a blit needs a colour target. */
static bool btbh_gpu_scene_copy_destination_allowed(const BTBHGPUWindow *window, const BTBHGPUTexture *destination) {
    const SDL_GPUTextureFormat composite = btbh_gpu_scene_composite_format(window);
    if (destination->format == composite) {
        return true;
    }
    if (composite == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT) {
        return destination->format == window->sdr_format && destination->color_target;
    }
    return destination->format == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT && destination->color_target;
}

/* RFC 0017: the composite into `destination` of another format: the fold (production_hdr_fold.frag) for an HDR frame
   into an SDR target, a blit for an SDR frame into RGBA16F. */
static bool btbh_gpu_scene_convert_composite(
    BTBHGPUWindow *window,
    SDL_GPUCommandBuffer *command,
    BTBHGPUTexture *destination,
    SDL_GPUTextureFormat composite_format
) {
    BTBHGPUSceneRuntime *runtime = window->scene_runtime;
    if (composite_format != SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT) {
        SDL_GPUBlitInfo blit;
        SDL_zero(blit);
        blit.source.texture = runtime->composite_color_texture;
        blit.source.w = destination->width;
        blit.source.h = destination->height;
        blit.destination.texture = destination->texture;
        blit.destination.w = destination->width;
        blit.destination.h = destination->height;
        blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
        blit.filter = SDL_GPU_FILTER_NEAREST;
        SDL_BlitGPUTexture(command, &blit);
        return true;
    }
    if (window->hdr_fold_pipeline == NULL) {
        char message[256];
        window->hdr_fold_pipeline = btbh_gpu_window_hdr_create_pass_pipeline(
            window,
            "production_hdr_fold.frag",
            window->sdr_format,
            message,
            sizeof(message)
        );
        if (window->hdr_fold_pipeline == NULL) {
            SDL_SetError("%s", message);
            return false;
        }
    }
    SDL_GPUColorTargetInfo color_target;
    SDL_zero(color_target);
    color_target.texture = destination->texture;
    color_target.load_op = SDL_GPU_LOADOP_DONT_CARE;
    color_target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(command, &color_target, 1u, NULL);
    if (pass == NULL) {
        return false;
    }
    /* The frame's peak, latched at its start with the one its gain used. */
    const float fold_parameters[4] = {
        BTBH_HDR_FOLD_KNEE,
        window->hdr_frame_ratio > 1.0f ? window->hdr_frame_ratio : 1.0f,
        0.0f,
        0.0f
    };
    SDL_PushGPUFragmentUniformData(command, 0u, fold_parameters, (uint32_t)sizeof(fold_parameters));
    SDL_BindGPUGraphicsPipeline(pass, window->hdr_fold_pipeline);
    SDL_GPUTextureSamplerBinding sampler;
    SDL_zero(sampler);
    sampler.texture = runtime->composite_color_texture;
    sampler.sampler = runtime->scene_color_sampler;
    SDL_BindGPUFragmentSamplers(pass, 0u, &sampler, 1u);
    SDL_DrawGPUPrimitives(pass, 3u, 1u, 0u, 0u);
    SDL_EndGPURenderPass(pass);
    return true;
}

/* Copies the finished scene into `destination` (a capture of the same size and format) and
   releases the frame, so another scene can render before the canvas presents. The frame is
   submitted here; the canvas then composites only what renders after it. */
BTBHGPUResult btbh_gpu_window_copy_pending_scene_texture(
    BTBHGPUWindow *window,
    BTBHGPUTexture *destination,
    BTBHGPUTextureReport *report
) {
    if (report == NULL) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    (void)memset(report, 0, sizeof(*report));
    if (
        window == NULL ||
        window->window == NULL ||
        window->device == NULL ||
        window->device->gpu == NULL ||
        !window->pending_scene_ready ||
        window->scene_runtime == NULL ||
        window->scene_runtime->composite_color_texture == NULL ||
        destination == NULL ||
        destination->owner != window ||
        destination->texture == NULL ||
        btbh_gpu_texture_is_array(destination) ||
        btbh_gpu_texture_is_heightfield(destination) ||
        destination->width != window->scene_runtime->composite_width ||
        destination->height != window->scene_runtime->composite_height ||
        !btbh_gpu_scene_copy_destination_allowed(window, destination)
    ) {
        report->result = BTBH_GPU_INVALID_ARGUMENT;
        (void)snprintf(
            report->message,
            sizeof(report->message),
            "%s",
            "GPU scene frame cannot be copied into that texture"
        );
        return report->result;
    }

    SDL_GPUDevice *device = window->device->gpu;
    SDL_GPUCommandBuffer *command = window->pending_command;
    window->pending_command = NULL;
    /* (Submitted outside the canvas: no cost-log line for this frame.) */
    btbh_gpu_cost_abandon_frame();
    if (command == NULL) {
        command = SDL_AcquireGPUCommandBuffer(device);
    }
    window->pending_scene_ready = false;
    if (command == NULL) {
        btbh_gpu_window_scene_submission_finished(window, false);
        report->result = BTBH_GPU_DEVICE_FAILURE;
        (void)snprintf(
            report->message,
            sizeof(report->message),
            "%s",
            SDL_GetError()
        );
        return report->result;
    }
    SDL_InsertGPUDebugLabel(command, "BTBH Scene Copy");
    const SDL_GPUTextureFormat composite_format = btbh_gpu_scene_composite_format(window);
    bool copy_recorded = true;
    SDL_GPUCopyPass *copy = NULL;
    if (destination->format != composite_format) {
        /* RFC 0017: an HDR frame into an SDR target is folded under paper white; an SDR frame into RGBA16F is blitted
           (the same values). */
        copy_recorded = btbh_gpu_scene_convert_composite(window, command, destination, composite_format);
    } else {
        copy = SDL_BeginGPUCopyPass(command);
        copy_recorded = copy != NULL;
    }
    if (copy != NULL) {
        SDL_GPUTextureLocation source;
        SDL_GPUTextureLocation target;
        SDL_zero(source);
        SDL_zero(target);
        source.texture = window->scene_runtime->composite_color_texture;
        target.texture = destination->texture;
        SDL_CopyGPUTextureToTexture(
            copy,
            &source,
            &target,
            destination->width,
            destination->height,
            1u,
            false
        );
        SDL_EndGPUCopyPass(copy);
    }
    const bool submitted = SDL_SubmitGPUCommandBuffer(command);
    if (submitted) {
        window->submitted_frame_count += 1u;
    }
    /* A frame of the window's: a new use of its kept palettes (since 0.16.0). */
    if (window->bone_palette_cache != NULL) {
        (void)btbh_gpu_bone_palette_cache_begin(&window->bone_palette_cache, true, false);
    }
    btbh_gpu_window_scene_submission_finished(window, submitted);
    if (!copy_recorded || !submitted) {
        report->result = BTBH_GPU_DEVICE_FAILURE;
        (void)snprintf(
            report->message,
            sizeof(report->message),
            "%s",
            SDL_GetError()
        );
        return report->result;
    }
    report->result = BTBH_GPU_OK;
    report->width = destination->width;
    report->height = destination->height;
    report->mip_count = 1u;
    return report->result;
}

static void btbh_gpu_scene_release_pipeline_array(
    SDL_GPUDevice *device,
    SDL_GPUGraphicsPipeline **pipelines,
    size_t count
) {
    for (size_t index = 0u; index < count; ++index) {
        if (pipelines[index] != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                pipelines[index]
            );
        }
    }
}

void btbh_gpu_window_release_scene(BTBHGPUWindow *window) {
    if (window == NULL || window->scene_runtime == NULL) {
        return;
    }
    SDL_GPUDevice *device =
        window->device != NULL && !window->device->shutdown
            ? window->device->gpu
            : NULL;
    if (device != NULL) {
        btbh_gpu_cost_release_warm();
        btbh_gpu_radiance_cascades_runtime_release(
            device,
            &window->scene_runtime->radiance_cascades
        );
        btbh_gpu_fsr3_release(device, &window->scene_runtime->fsr3);
        btbh_gpu_scene_release_hbao_pipelines(window->scene_runtime, device);
        btbh_gpu_scene_release_hbao_targets(window->scene_runtime, device);
        /* RFC 0021: the half-size reflections' targets and one-view pipelines (the clipped ones: view_pipelines). */
        btbh_gpu_scene_release_ssr_half_targets(window->scene_runtime, device);
        if (window->scene_runtime->ssr_half_sampler != NULL) {
            SDL_ReleaseGPUSampler(device, window->scene_runtime->ssr_half_sampler);
        }
        btbh_gpu_scene_release_pipeline_array(
            device,
            window->scene_runtime->ssr_half_pipelines,
            BTBH_GPU_SCENE_SSR_HALF_COUNT
        );
        btbh_gpu_scene_release_tail_set(device, &window->scene_runtime->tail_stash);
        if (window->scene_runtime->temporal_previous_color != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->temporal_previous_color
            );
        }
        if (window->scene_runtime->velocity_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->velocity_texture
            );
        }
        if (window->scene_runtime->reactive_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->reactive_texture
            );
        }
        if (window->scene_runtime->motion_buffer != NULL) {
            SDL_ReleaseGPUBuffer(
                device,
                window->scene_runtime->motion_buffer
            );
        }
        if (window->scene_runtime->upload_transfer != NULL) {
            SDL_ReleaseGPUTransferBuffer(
                device,
                window->scene_runtime->upload_transfer
            );
        }
        if (window->scene_runtime->bone_buffer != NULL) {
            SDL_ReleaseGPUBuffer(
                device,
                window->scene_runtime->bone_buffer
            );
        }
        if (window->scene_runtime->instance_buffer != NULL) {
            SDL_ReleaseGPUBuffer(
                device,
                window->scene_runtime->instance_buffer
            );
        }
        if (window->scene_runtime->instance_vertex_buffer != NULL) {
            SDL_ReleaseGPUBuffer(
                device,
                window->scene_runtime->instance_vertex_buffer
            );
        }
        if (window->scene_runtime->brdf_lut_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->brdf_lut_texture
            );
        }
        if (window->scene_runtime->target_clear_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->target_clear_texture
            );
        }
        if (window->scene_runtime->brdf_lut_sampler != NULL) {
            SDL_ReleaseGPUSampler(
                device,
                window->scene_runtime->brdf_lut_sampler
            );
        }
        if (window->scene_runtime->depth_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->depth_texture
            );
        }
        if (window->scene_runtime->scene_color_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->scene_color_texture
            );
        }
        if (window->scene_runtime->ambient_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->ambient_texture
            );
        }
        if (
            window->scene_runtime->ambient_specular_texture != NULL
        ) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->ambient_specular_texture
            );
        }
        if (window->scene_runtime->normal_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->normal_texture
            );
        }
        if (window->scene_runtime->emission_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->emission_texture
            );
        }
        if (window->scene_runtime->ssao_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->ssao_texture
            );
        }
        if (window->scene_runtime->ssao_denoised_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->ssao_denoised_texture
            );
        }
        if (window->scene_runtime->ssao_resolved_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->ssao_resolved_texture
            );
        }
        if (window->scene_runtime->scene_distance_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->scene_distance_texture
            );
        }
        if (window->scene_runtime->particle_transmittance_texture != NULL) {
            SDL_ReleaseGPUTexture(device, window->scene_runtime->particle_transmittance_texture);
        }

        /* RFC 0014: the clipped passes' pipelines and a second view's own maps. */
        btbh_gpu_scene_release_pipeline_array(
            device,
            window->scene_runtime->view_pipelines,
            BTBH_GPU_SCENE_VIEW_PIPELINE_COUNT
        );
        for (uint32_t map = 0u; map < 2u; ++map) {
            if (window->scene_runtime->view_shadow_textures[map] != NULL) {
                SDL_ReleaseGPUTexture(device, window->scene_runtime->view_shadow_textures[map]);
            }
        }
        if (window->scene_runtime->view_particle_transmittance_texture != NULL) {
            SDL_ReleaseGPUTexture(device, window->scene_runtime->view_particle_transmittance_texture);
        }
        if (window->scene_runtime->refraction_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->refraction_texture
            );
        }
        /* RFC 0019: the volumes' pipelines, grids and buffers. */
        btbh_gpu_scene_release_volumes(device, &window->scene_runtime->volumes);
        /* RFC 0018: the offset field and the distortion's pipelines. */
        if (window->scene_runtime->distortion_field != NULL) {
            SDL_ReleaseGPUTexture(device, window->scene_runtime->distortion_field);
        }
        if (window->scene_runtime->distortion_source_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(device, window->scene_runtime->distortion_source_pipeline);
        }
        btbh_gpu_scene_release_pipeline_array(
            device,
            window->scene_runtime->distortion_composite_pipelines,
            BTBH_GPU_SCENE_DISTORTION_COMPOSITE_COUNT
        );
        if (window->scene_runtime->post_ping_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->post_ping_texture
            );
        }
        if (window->scene_runtime->post_pong_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->post_pong_texture
            );
        }
        if (window->scene_runtime->final_color_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->final_color_texture
            );
        }
        if (window->scene_runtime->upscaled_color_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->upscaled_color_texture
            );
        }
        if (window->scene_runtime->sharpened_color_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->sharpened_color_texture
            );
        }
        if (window->scene_runtime->post_color_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->post_color_texture
            );
        }
        if (window->scene_runtime->smaa_edges_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->smaa_edges_texture
            );
        }
        if (window->scene_runtime->smaa_weights_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->smaa_weights_texture
            );
        }
        btbh_gpu_scene_release_bloom_targets(device, window->scene_runtime);
        if (window->scene_runtime->scene_color_sampler != NULL) {
            SDL_ReleaseGPUSampler(
                device,
                window->scene_runtime->scene_color_sampler
            );
        }
        if (
            window->scene_runtime->directional_shadow_sampler != NULL
        ) {
            SDL_ReleaseGPUSampler(
                device,
                window->scene_runtime->directional_shadow_sampler
            );
        }
        if (
            window->scene_runtime->directional_shadow_compare_sampler !=
                NULL
        ) {
            SDL_ReleaseGPUSampler(
                device,
                window->scene_runtime->directional_shadow_compare_sampler
            );
        }
        for (uint32_t index = 0u; index < 3u; ++index) {
            if (
                window->scene_runtime
                    ->directional_shadow_textures[index] != NULL
            ) {
                SDL_ReleaseGPUTexture(
                    device,
                    window->scene_runtime
                        ->directional_shadow_textures[index]
                );
            }
        }
        if (window->scene_runtime->omni_shadow_texture != NULL) {
            SDL_ReleaseGPUTexture(
                device,
                window->scene_runtime->omni_shadow_texture
            );
        }
        for (uint32_t cull_index = 0u;
             cull_index < BTBH_GPU_SCENE_CULL_COUNT;
             ++cull_index) {
            if (
                window->scene_runtime
                    ->shadow_pipelines[cull_index] != NULL
            ) {
                SDL_ReleaseGPUGraphicsPipeline(
                    device,
                    window->scene_runtime
                        ->shadow_pipelines[cull_index]
                );
            }
            if (
                window->scene_runtime
                    ->fast_shadow_pipelines[cull_index] != NULL
            ) {
                SDL_ReleaseGPUGraphicsPipeline(
                    device,
                    window->scene_runtime
                        ->fast_shadow_pipelines[cull_index]
                );
            }
            if (
                window->scene_runtime
                    ->non_discard_shadow_pipelines[cull_index] != NULL
            ) {
                SDL_ReleaseGPUGraphicsPipeline(
                    device,
                    window->scene_runtime
                        ->non_discard_shadow_pipelines[cull_index]
                );
            }
            if (
                window->scene_runtime
                    ->animated_shadow_pipelines[cull_index] != NULL
            ) {
                SDL_ReleaseGPUGraphicsPipeline(
                    device,
                    window->scene_runtime
                        ->animated_shadow_pipelines[cull_index]
                );
            }
            if (
                window->scene_runtime
                    ->animated_non_discard_shadow_pipelines[
                        cull_index
                    ] != NULL
            ) {
                SDL_ReleaseGPUGraphicsPipeline(
                    device,
                    window->scene_runtime
                        ->animated_non_discard_shadow_pipelines[
                            cull_index
                        ]
                );
            }
        }
        if (window->scene_runtime->post_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->post_pipeline
            );
        }
        if (window->scene_runtime->post_lut_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->post_lut_pipeline
            );
        }
        if (window->scene_runtime->post_cas_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->post_cas_pipeline
            );
        }
        if (window->scene_runtime->post_tilt_shift_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->post_tilt_shift_pipeline
            );
        }
        if (window->scene_runtime->upscale_lanczos_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->upscale_lanczos_pipeline
            );
        }
        if (window->scene_runtime->upscale_fsr_easu_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->upscale_fsr_easu_pipeline
            );
        }
        if (window->scene_runtime->upscale_fsr_rcas_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->upscale_fsr_rcas_pipeline
            );
        }
        if (window->scene_runtime->ssao_resolve_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->ssao_resolve_pipeline
            );
        }
        if (window->scene_runtime->scene_distance_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->scene_distance_pipeline
            );
        }
        if (window->scene_runtime->particle_transmittance_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(device, window->scene_runtime->particle_transmittance_pipeline);
        }
        if (window->scene_runtime->ssao_denoise_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->ssao_denoise_pipeline
            );
        }
        if (window->scene_runtime->ssao_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->ssao_pipeline
            );
        }
        btbh_gpu_scene_release_pipeline_array(
            device,
            window->scene_runtime->smaa_edge_pipelines,
            BTBH_GPU_SCENE_SMAA_QUALITY_COUNT
        );
        btbh_gpu_scene_release_pipeline_array(
            device,
            window->scene_runtime->smaa_weight_pipelines,
            BTBH_GPU_SCENE_SMAA_QUALITY_COUNT
        );
        if (window->scene_runtime->smaa_blend_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->smaa_blend_pipeline
            );
        }
        if (window->scene_runtime->fxaa_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->fxaa_pipeline
            );
        }
        if (window->scene_runtime->bloom_downsample_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->bloom_downsample_pipeline
            );
        }
        if (window->scene_runtime->bloom_upsample_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->bloom_upsample_pipeline
            );
        }
        if (window->scene_runtime->hdr_composite_pipeline != NULL) {
            SDL_ReleaseGPUGraphicsPipeline(
                device,
                window->scene_runtime->hdr_composite_pipeline
            );
        }
        const size_t pipeline_count =
            BTBH_GPU_SCENE_COLOR_TARGET_VARIANT_COUNT *
            BTBH_GPU_SCENE_BLEND_COUNT *
            BTBH_GPU_SCENE_DEPTH_COUNT *
            BTBH_GPU_SCENE_TRANSPARENCY_COUNT *
            BTBH_GPU_SCENE_CULL_COUNT *
            BTBH_GPU_SCENE_STENCIL_VARIANT_COUNT *
            BTBH_GPU_SCENE_UNLIT_VARIANT_COUNT;
        btbh_gpu_scene_release_pipeline_array(
            device,
            &window->scene_runtime
                ->model_pipelines[0][0][0][0][0][0][0],
            pipeline_count
        );
        btbh_gpu_scene_release_pipeline_array(
            device,
            &window->scene_runtime
                ->animated_model_pipelines[0][0][0][0][0][0][0],
            pipeline_count
        );
        btbh_gpu_scene_release_pipeline_array(
            device,
            &window->scene_runtime
                ->non_omni_shadowed_model_pipelines
                    [0][0][0][0][0][0][0],
            pipeline_count
        );
        btbh_gpu_scene_release_pipeline_array(
            device,
            &window->scene_runtime
                ->non_omni_shadowed_animated_model_pipelines
                    [0][0][0][0][0][0][0],
            pipeline_count
        );
        btbh_gpu_scene_release_pipeline_array(
            device,
            &window->scene_runtime
                ->unshadowed_model_pipelines[0][0][0][0][0][0][0],
            pipeline_count
        );
        btbh_gpu_scene_release_pipeline_array(
            device,
            &window->scene_runtime
                ->unshadowed_animated_model_pipelines
                    [0][0][0][0][0][0][0],
            pipeline_count
        );
        btbh_gpu_scene_release_pipeline_array(
            device,
            &window->scene_runtime
                ->table_model_pipelines[0][0][0][0][0][0][0],
            pipeline_count
        );
        btbh_gpu_scene_release_pipeline_array(
            device,
            &window->scene_runtime
                ->non_omni_shadowed_table_model_pipelines
                    [0][0][0][0][0][0][0],
            pipeline_count
        );
        btbh_gpu_scene_release_pipeline_array(
            device,
            &window->scene_runtime
                ->unshadowed_table_model_pipelines
                    [0][0][0][0][0][0][0],
            pipeline_count
        );
        if (window->scene_runtime->lift_pipelines != NULL) {
            for (uint32_t table = 0u; table < 2u; ++table) {
                for (uint32_t shadow_set = 0u; shadow_set < 3u; ++shadow_set) {
                    btbh_gpu_scene_release_pipeline_array(
                        device,
                        &window->scene_runtime->lift_pipelines->sets[table][shadow_set][0][0][0][0][0][0][0],
                        pipeline_count
                    );
                }
            }
        }
        if (window->scene_runtime->volume_pipelines != NULL) {
            /* RFC 0019: the IN_VOLUMES variants'. */
            for (uint32_t kind = 0u; kind < 3u; ++kind) {
                btbh_gpu_scene_release_pipeline_array(
                    device,
                    &window->scene_runtime->volume_pipelines->unlit[kind][0][0][0][0][0][0][0],
                    pipeline_count
                );
            }
            btbh_gpu_scene_release_pipeline_array(
                device,
                &window->scene_runtime->volume_pipelines->lit_particle[0][0][0][0][0],
                sizeof(window->scene_runtime->volume_pipelines->lit_particle) / sizeof(SDL_GPUGraphicsPipeline *)
            );
        }
        if (window->scene_runtime->cover_pipelines != NULL) {
            for (uint32_t kind = 0u; kind < 5u; ++kind) {
                for (uint32_t shadow_set = 0u; shadow_set < 3u; ++shadow_set) {
                    btbh_gpu_scene_release_pipeline_array(
                        device,
                        &window->scene_runtime->cover_pipelines->sets[kind][shadow_set][0][0][0][0][0][0][0],
                        pipeline_count
                    );
                }
            }
        }
        btbh_gpu_scene_release_pipeline_array(
            device,
            &window->scene_runtime->lit_particle_pipelines[0][0][0][0][0],
            sizeof(window->scene_runtime->lit_particle_pipelines) / sizeof(SDL_GPUGraphicsPipeline *)
        );
        if (window->scene_runtime->prepass_pipelines != NULL) {
            /* RFC 0016: the depth prepass's. */
            btbh_gpu_scene_release_pipeline_array(
                device,
                &window->scene_runtime->prepass_pipelines->pipelines[0][0],
                sizeof(window->scene_runtime->prepass_pipelines->pipelines) / sizeof(SDL_GPUGraphicsPipeline *)
            );
            btbh_gpu_scene_release_pipeline_array(
                device,
                &window->scene_runtime->prepass_pipelines->opaque[0][0][0][0][0],
                sizeof(window->scene_runtime->prepass_pipelines->opaque) / sizeof(SDL_GPUGraphicsPipeline *)
            );
        }
        if (window->scene_runtime->lean_pipelines != NULL) {
            /* RFC 0022: the lean files'. */
            btbh_gpu_scene_release_pipeline_array(
                device,
                &window->scene_runtime->lean_pipelines->sets[0][0][0][0][0][0][0][0][0],
                sizeof(window->scene_runtime->lean_pipelines->sets) / sizeof(SDL_GPUGraphicsPipeline *)
            );
            btbh_gpu_scene_release_pipeline_array(
                device,
                &window->scene_runtime->lean_pipelines->prepassed[0][0][0][0],
                sizeof(window->scene_runtime->lean_pipelines->prepassed) / sizeof(SDL_GPUGraphicsPipeline *)
            );
        }
    }
    free(window->scene_runtime->prepass_pipelines);
    window->scene_runtime->prepass_pipelines = NULL;
    free(window->scene_runtime->lean_pipelines);
    window->scene_runtime->lean_pipelines = NULL;
    free(window->scene_runtime->lift_pipelines);
    window->scene_runtime->lift_pipelines = NULL;
    free(window->scene_runtime->cover_pipelines);
    window->scene_runtime->cover_pipelines = NULL;
    free(window->scene_runtime->volume_pipelines);
    window->scene_runtime->volume_pipelines = NULL;
    if (window->scene_runtime->fallback_texture != NULL) {
        btbh_gpu_texture_destroy(
            window->scene_runtime->fallback_texture
        );
    }
    if (window->scene_runtime->normal_fallback_texture != NULL) {
        btbh_gpu_texture_destroy(
            window->scene_runtime->normal_fallback_texture
        );
    }
    if (window->scene_runtime->fallback_array_texture != NULL) {
        btbh_gpu_texture_destroy(
            window->scene_runtime->fallback_array_texture
        );
    }
    if (window->scene_runtime->smaa_area_texture != NULL) {
        btbh_gpu_texture_destroy(
            window->scene_runtime->smaa_area_texture
        );
    }
    if (window->scene_runtime->smaa_search_texture != NULL) {
        btbh_gpu_texture_destroy(
            window->scene_runtime->smaa_search_texture
        );
    }
    /* RFC 0022 phase 2 (since 0.25.0): the runtime gives back the device's baked surface detail; the last runtime that
       held it releases it (a device shut down has released it already). */
    if (window->scene_runtime->lean_detail_held && window->device != NULL) {
        BTBHGPUDevice *owner = window->device;
        owner->lean_detail_users = owner->lean_detail_users > 0u ? owner->lean_detail_users - 1u : 0u;
        if (owner->lean_detail_users == 0u && device != NULL) {
            if (owner->lean_detail_sampler != NULL) {
                SDL_ReleaseGPUSampler(device, owner->lean_detail_sampler);
            }
            if (owner->lean_detail_texture != NULL) {
                SDL_ReleaseGPUTexture(device, owner->lean_detail_texture);
            }
            owner->lean_detail_sampler = NULL;
            owner->lean_detail_texture = NULL;
        }
        window->scene_runtime->lean_detail_held = false;
    }
    window->pending_scene_ready = false;
    free(window->scene_runtime->dig_bindings);
    free(window->scene_runtime->temporal_palettes);
    free(window->scene_runtime->temporal_palette_matrices);
    free(window->scene_runtime->opaque_order);
    free(window->scene_runtime->opaque_geometry_base);
    free(window->scene_runtime->opaque_order_keys);
    free(window->scene_runtime->view_opaque_order);
    free(window->scene_runtime->view_visibility);
    free(window->scene_runtime->run_verify);
    for (uint32_t check = 0u; check < BTBH_GPU_SCENE_SHADER_CHECK_CAPACITY; ++check) {
        free(window->scene_runtime->scene_shader_checks[check].path);
    }
    free(window->scene_runtime);
    window->scene_runtime = NULL;
}

/* Releases the runtime in `slot`, one a scene rendered to a target uses (render_to_target's, a target view's); the
   window's own runtime and its pending frame stay as they are. */
static void btbh_gpu_scene_release_runtime_slot(BTBHGPUWindow *window, BTBHGPUSceneRuntime **slot) {
    if (*slot == NULL) {
        return;
    }
    BTBHGPUSceneRuntime *window_runtime = window->scene_runtime;
    const bool pending_scene_ready = window->pending_scene_ready;
    window->scene_runtime = *slot;
    btbh_gpu_window_release_scene(window);
    *slot = NULL;
    window->scene_runtime = window_runtime;
    window->pending_scene_ready = pending_scene_ready;
}

/* Releases the runtimes of the scenes rendered to a target: btbh_gpu_window_scene_render_to_target's and every target
   view's (since 0.15.0); the window's own runtime and its pending frame stay as they are. */
void btbh_gpu_window_release_aside_scene(BTBHGPUWindow *window) {
    if (window == NULL) {
        return;
    }
    btbh_gpu_scene_release_runtime_slot(window, &window->aside_scene_runtime);
    for (uint32_t view = 0u; view < BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY; ++view) {
        btbh_gpu_scene_release_runtime_slot(window, &window->target_view_runtimes[view]);
    }
}

BTBHGPUResult btbh_gpu_window_scene_release_target_view(
    BTBHGPUWindow *window,
    uint32_t view_id
) {
    if (window == NULL || view_id > BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    btbh_gpu_scene_release_runtime_slot(
        window,
        view_id == 0u
            ? &window->aside_scene_runtime
            : &window->target_view_runtimes[view_id - 1u]
    );
    return BTBH_GPU_OK;
}

int64_t btbh_gpu_window_scene_shadow_render_count(const BTBHGPUWindow *window, uint32_t view_id) {
    if (window == NULL) {
        return -1;
    }
    const BTBHGPUSceneRuntime *runtime = NULL;
    if (view_id == BTBH_GPU_SCENE_WINDOW_RUNTIME) {
        runtime = window->scene_runtime;
    } else if (view_id == 0u) {
        runtime = window->aside_scene_runtime;
    } else if (view_id <= BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY) {
        runtime = window->target_view_runtimes[view_id - 1u];
    }
    return runtime != NULL ? (int64_t)runtime->shadow_render_count : -1;
}

uint32_t btbh_gpu_window_scene_cascade_textures(
    const BTBHGPUWindow *window,
    uint32_t view_id,
    BTBHGPUSceneDebugTexture *textures,
    uint32_t capacity
) {
    if (window == NULL || (textures == NULL && capacity > 0u)) {
        return 0u;
    }
    const BTBHGPUSceneRuntime *runtime = NULL;
    if (view_id == BTBH_GPU_SCENE_WINDOW_RUNTIME) {
        runtime = window->scene_runtime;
    } else if (view_id == 0u) {
        runtime = window->aside_scene_runtime;
    } else if (view_id <= BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY) {
        runtime = window->target_view_runtimes[view_id - 1u];
    }
    if (runtime == NULL ||
        btbh_gpu_radiance_cascades_debug_textures(&runtime->radiance_cascades, runtime->scene_color_format, NULL, 0u) ==
            0u) {
        return 0u;
    }
    const struct {
        const char *name;
        SDL_GPUTexture *texture;
        SDL_GPUTextureFormat format;
    } targets[5] = {
        { "scene_color", runtime->scene_color_texture, runtime->scene_color_format },
        { "ambient", runtime->ambient_texture, runtime->scene_color_format },
        { "ambient_specular", runtime->ambient_specular_texture, runtime->scene_color_format },
        { "emission", runtime->emission_texture, runtime->scene_color_format },
        { "normal", runtime->normal_texture, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM },
    };
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < 5u; ++index) {
        if (targets[index].texture == NULL || runtime->scene_color_width == 0u || runtime->scene_color_height == 0u) {
            continue;
        }
        if (count < capacity) {
            BTBHGPUSceneDebugTexture *entry = &textures[count];
            (void)snprintf(entry->name, sizeof(entry->name), "%s", targets[index].name);
            entry->texture = targets[index].texture;
            entry->width = runtime->scene_color_width;
            entry->height = runtime->scene_color_height;
            entry->format = targets[index].format;
        }
        count += 1u;
    }
    return count + btbh_gpu_radiance_cascades_debug_textures(
        &runtime->radiance_cascades,
        runtime->scene_color_format,
        count < capacity ? &textures[count] : NULL,
        count < capacity ? capacity - count : 0u
    );
}
