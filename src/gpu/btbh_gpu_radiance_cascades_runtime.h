#ifndef BTBH_GPU_RADIANCE_CASCADES_RUNTIME_H
#define BTBH_GPU_RADIANCE_CASCADES_RUNTIME_H

#include "btbh_gpu_radiance_cascades.h"
#include "btbh_gpu_holographic_radiance_cascades.h"

#include <SDL3/SDL.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct BTBHGPUSceneRadianceCascadesRuntime {
    BTBHGPUSceneRadianceCascadesState state;
    SDL_GPUComputePipeline *hrc_trace_pipeline;
    SDL_GPUComputePipeline *hrc_merge_up_pipeline;
    SDL_GPUComputePipeline *hrc_merge_down_pipeline;
    SDL_GPUComputePipeline *hrc_reproject_pipeline;
    SDL_GPUComputePipeline *hrc_finish_pipeline;
    SDL_GPUComputePipeline *hrc_blur_pipeline;
    SDL_GPUComputePipeline *hrc_resolve_pipeline;
    SDL_GPUComputePipeline *hrc_reconstruct_pipeline;
    SDL_GPUGraphicsPipeline *source_pipeline;
    SDL_GPUGraphicsPipeline *directional_source_pipeline;
    SDL_GPUGraphicsPipeline *direct_light_pipeline;
    SDL_GPUGraphicsPipeline *material_source_pipelines[2];
    SDL_GPUGraphicsPipeline *compose_pipeline;
    SDL_GPUSampler *sampler;
    /* RFC 0039: reads the acceleration and radiance atlases when only two of the four fans were written. */
    SDL_GPUSampler *hrc_point_sampler;
    /* RFC 0039: the trace shader is 0.48.0's or later (btbh_gpu_scene_check_rc_shader): it knows the fresh fans and the
       media. */
    bool shaders_have_media;
    SDL_GPUDevice *gpu_device;
    /* RFC 0039's media: the window's samples (not owned), and the texture they were last uploaded to. */
    const float *media_samples;
    uint32_t media_width;
    uint32_t media_height;
    uint64_t media_revision;
    SDL_GPUTexture *media_texture;
    SDL_GPUTransferBuffer *media_transfer_buffer;
    uint32_t media_texture_width;
    uint32_t media_texture_height;
    uint64_t media_uploaded_revision;
    SDL_GPUBuffer *emitter_buffer;
    /* RFC 0010: each emitter's top, one float in the records' order (0 with source_tops 0), for production_rc_source.
       The transfer buffer holds the records, then the tops from emitter_capacity records on. */
    SDL_GPUBuffer *emitter_top_buffer;
    SDL_GPUTransferBuffer *emitter_transfer_buffer;
    uint32_t emitter_capacity;
    uint32_t emitter_count;
    uint32_t directional_emitter_count;
    uint32_t emitter_upload_size;
    SDL_GPUTexture *source_field_texture;
    /* RFC 0010: R16F at the source field's size, the highest top of the sources in each texel (MAX blend; cleared to
       BTBH_GPU_RC_SOURCE_TOP_NONE). Made, cleared, written and bound whatever source_tops says; read with it on. */
    SDL_GPUTexture *source_top_texture;
    SDL_GPUTexture *directional_source_texture;
    SDL_GPUTexture *direct_light_texture;
    SDL_GPUTexture *fallback_cube_texture;
    uint32_t source_field_width;
    uint32_t source_field_height;
    BTBHGPUHolographicRadianceCascadesLayout hrc_layout;
    SDL_GPUTexture *hrc_acceleration_textures[BTBH_GPU_HRC_MAX_LEVELS];
    SDL_GPUTexture *hrc_radiance_textures[2];
    SDL_GPUTexture *hrc_quadrant_textures[3];
    SDL_GPUTexture *occlusion_textures[
        BTBH_GPU_RC_MAX_OCCLUSION_CASCADES
    ];
    SDL_GPUTransferBuffer *occlusion_transfer_buffers[
        BTBH_GPU_RC_MAX_OCCLUSION_CASCADES
    ];
    uint32_t occlusion_widths[BTBH_GPU_RC_MAX_OCCLUSION_CASCADES];
    uint32_t occlusion_heights[BTBH_GPU_RC_MAX_OCCLUSION_CASCADES];
    uint64_t occlusion_revisions[BTBH_GPU_RC_MAX_OCCLUSION_CASCADES];
    uint32_t occlusion_transfer_capacities[
        BTBH_GPU_RC_MAX_OCCLUSION_CASCADES
    ];
    uint32_t occlusion_upload_widths[
        BTBH_GPU_RC_MAX_OCCLUSION_CASCADES
    ];
    uint32_t occlusion_upload_heights[
        BTBH_GPU_RC_MAX_OCCLUSION_CASCADES
    ];
    uint64_t occlusion_pending_revisions[
        BTBH_GPU_RC_MAX_OCCLUSION_CASCADES
    ];
    uint32_t occlusion_upload_pending_mask;
    SDL_GPUTexture *indirect_texture;
    SDL_GPUTexture *hrc_reconstructed_texture; /* NULL while resolve_per_pixel */
    /* RFC 0040: the window's choice, set before a prepare; and with it at HIGH, the resolve composed as it is. */
    bool fast_reconstruction;
    bool resolve_per_pixel;
    SDL_GPUTexture *composed_texture;
    uint32_t internal_width;
    uint32_t internal_height;
    uint32_t render_width;
    uint32_t render_height;
    float auto_frame_budget_milliseconds;
    BTBHGPUSceneRadianceCascadesPassTelemetry pass_telemetry;
    uint32_t hrc_history_generation;
    uint32_t hrc_temporal_phase;
    uint32_t hrc_history_read_index;
    float hrc_history_origin_x;
    float hrc_history_origin_z;
    float hrc_history_cell_size;
    bool hrc_history_valid;
    bool logged_failure;
} BTBHGPUSceneRadianceCascadesRuntime;

void btbh_gpu_radiance_cascades_runtime_initialize(
    BTBHGPUSceneRadianceCascadesRuntime *runtime
);

void btbh_gpu_radiance_cascades_runtime_release(
    SDL_GPUDevice *device,
    BTBHGPUSceneRadianceCascadesRuntime *runtime
);

bool btbh_gpu_radiance_cascades_runtime_prepare(
    SDL_GPUDevice *device,
    BTBHGPUSceneRadianceCascadesRuntime *runtime,
    const BTBHGPUSceneRadianceCascades *config,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    SDL_GPUTextureFormat scene_color_format,
    uint32_t render_width,
    uint32_t render_height,
    char *message,
    size_t message_capacity
);

/* `*command` may be replaced: the cost log's per-pass split submits it between the probe-space and the per-pixel
   passes (`btbh_gpu_cost_split`), and it is NULL after a failed split. */
bool btbh_gpu_radiance_cascades_runtime_encode(
    SDL_GPUCommandBuffer **command,
    BTBHGPUSceneRadianceCascadesRuntime *runtime,
    const BTBHGPUSceneRadianceCascades *config,
    const BTBHGPUSceneLighting *lighting,
    const float inverse_view_projection[16],
    SDL_GPUTexture *scene_texture,
    SDL_GPUTexture *ambient_texture,
    SDL_GPUTexture *ambient_specular_texture,
    SDL_GPUTexture *emission_texture,
    /* BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO: the opaque pass wrote the scene's own ambient targets, and the
       albedo times 1 - metalness to the emission target's rgb (additive cascades only). */
    bool albedo_in_emission,
    SDL_GPUTexture *normal_texture,
    SDL_GPUTexture *depth_texture,
    SDL_GPUTexture *hero_omni_shadow_texture,
    const float hero_omni_shadow_position_range[4],
    float hero_omni_shadow_near,
    float hero_omni_shadow_softness,
    SDL_GPUTexture **composed_texture,
    /* A target view's rect at the render size (since 0.15.0): the compose shades it alone and clears the rest; NULL
       shades every pixel, as before. */
    const SDL_Rect *compose_scissor
);

bool btbh_gpu_radiance_cascades_runtime_encode_emitters(
    SDL_GPUCommandBuffer *command,
    BTBHGPUSceneRadianceCascadesRuntime *runtime,
    const BTBHGPUSceneRadianceCascades *config
);

bool btbh_gpu_radiance_cascades_runtime_encode_fallback_debug(
    SDL_GPUCommandBuffer *command,
    BTBHGPUSceneRadianceCascadesRuntime *runtime,
    SDL_GPUTexture *scene_texture,
    SDL_GPUTexture **composed_texture
);

void btbh_gpu_radiance_cascades_runtime_record_completion(
    BTBHGPUSceneRadianceCascadesRuntime *runtime,
    double completion_milliseconds
);

void btbh_gpu_radiance_cascades_runtime_invalidate_history(
    BTBHGPUSceneRadianceCascadesRuntime *runtime
);

#endif
