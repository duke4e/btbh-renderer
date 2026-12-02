#ifndef BTBH_GPU_FSR3_H
#define BTBH_GPU_FSR3_H

/* AMD FidelityFX Super Resolution 3.1 temporal upscaler (FidelityFX SDK v2.0.0, FSR 3.1.5) driven as
   the renderer's own SDL GPU compute passes: the SDK itself needs native D3D12 or Vulkan command
   lists, so its HLSL (shaders/gpu/fsr3) runs here with the dispatch sequence of AMD's
   ffx_fsr3upscaler.cpp. No frame generation. */

#include "btbh_gpu/btbh_gpu.h"

#include <SDL3/SDL.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum BTBHGPUFSR3Pipeline {
    BTBH_GPU_FSR3_PIPELINE_PREPARE_INPUTS = 0,
    BTBH_GPU_FSR3_PIPELINE_LUMA_PYRAMID,
    BTBH_GPU_FSR3_PIPELINE_SHADING_CHANGE_PYRAMID,
    BTBH_GPU_FSR3_PIPELINE_SHADING_CHANGE,
    BTBH_GPU_FSR3_PIPELINE_PREPARE_REACTIVITY,
    BTBH_GPU_FSR3_PIPELINE_LUMA_INSTABILITY,
    BTBH_GPU_FSR3_PIPELINE_ACCUMULATE,
    BTBH_GPU_FSR3_PIPELINE_DEBUG_VIEW,
    BTBH_GPU_FSR3_PIPELINE_CLEAR,
    BTBH_GPU_FSR3_PIPELINE_MOTION_VIEW,
    BTBH_GPU_FSR3_PIPELINE_COUNT
} BTBHGPUFSR3Pipeline;

typedef enum BTBHGPUFSR3DebugView {
    BTBH_GPU_FSR3_DEBUG_NONE = 0,
    /* The frame under its motion vectors and reactive mask (production_fsr3_motion_view). */
    BTBH_GPU_FSR3_DEBUG_MOTION_VECTORS = 1,
    /* AMD's debug view of the upscaler's own buffers. */
    BTBH_GPU_FSR3_DEBUG_UPSCALER = 2,
    /* How far each pixel is from the previous frame's colour where its motion vector points. */
    BTBH_GPU_FSR3_DEBUG_MOTION_ERROR = 3
} BTBHGPUFSR3DebugView;

/* cbFSR3Upscaler in fsr3/btbh_fsr3_callbacks_hlsl.h (AMD's Fsr3UpscalerConstants). */
typedef struct BTBHGPUFSR3Constants {
    int32_t render_size[2];
    int32_t previous_frame_render_size[2];
    int32_t upscale_size[2];
    int32_t previous_frame_upscale_size[2];
    int32_t max_render_size[2];
    int32_t max_upscale_size[2];
    float device_to_view_depth[4];
    float jitter_offset[2];
    float previous_frame_jitter_offset[2];
    float motion_vector_scale[2];
    float downscale_factor[2];
    float motion_vector_jitter_cancellation[2];
    float tan_half_fov;
    float jitter_phase_count;
    float delta_time;
    float delta_pre_exposure;
    float view_space_to_meters_factor;
    float frame_index;
    float velocity_factor;
    float reactiveness_scale;
    float shading_change_scale;
    float accumulation_added_per_frame;
    float min_disocclusion_accumulation;
    float padding[3];
} BTBHGPUFSR3Constants;

typedef struct BTBHGPUFSR3Runtime {
    SDL_GPUComputePipeline *pipelines[BTBH_GPU_FSR3_PIPELINE_COUNT];
    SDL_GPUSampler *point_sampler;
    SDL_GPUSampler *linear_sampler;
    /* Render-resolution resources, allocated at render_capacity so dynamic resolution below it
       keeps the history (FSR's MaxRenderSize). */
    SDL_GPUTexture *dilated_depth;
    SDL_GPUTexture *dilated_motion_vectors;
    SDL_GPUTexture *reconstructed_previous_depth;
    /* Farthest depth in prepare inputs, then luma instability (FSR's INTERMEDIATE_FP16x1). */
    SDL_GPUTexture *intermediate;
    SDL_GPUTexture *luma[2];
    SDL_GPUTexture *accumulation[2];
    SDL_GPUTexture *luma_history[2];
    SDL_GPUTexture *dilated_reactive_masks;
    /* Half the render capacity. */
    SDL_GPUTexture *shading_change;
    SDL_GPUTexture *spd_mips;
    SDL_GPUTexture *farthest_depth_mip1;
    uint32_t spd_levels;
    uint32_t render_capacity_width;
    uint32_t render_capacity_height;
    /* Output-resolution resources. */
    SDL_GPUTexture *internal_upscaled[2];
    SDL_GPUTexture *new_locks;
    SDL_GPUTexture *output;
    uint32_t output_width;
    uint32_t output_height;
    /* One texel. */
    SDL_GPUTexture *spd_atomic;
    SDL_GPUTexture *frame_info;
    SDL_GPUTexture *default_exposure;
    SDL_GPUTexture *default_transparency;
    BTBHGPUFSR3Constants constants;
    bool resources_need_clear;
    bool history_valid;
    bool unavailable;
    bool logged_failure;
    uint32_t resource_frame_index;
    uint32_t jitter_index;
    float jitter_x;
    float jitter_y;
} BTBHGPUFSR3Runtime;

typedef struct BTBHGPUFSR3Inputs {
    SDL_GPUTexture *color;
    SDL_GPUTexture *depth;
    SDL_GPUTexture *motion_vectors;
    SDL_GPUTexture *reactive;
    /* The previous frame's colour, for BTBH_GPU_FSR3_DEBUG_MOTION_ERROR. */
    SDL_GPUTexture *previous_color;
    uint32_t render_width;
    uint32_t render_height;
    uint32_t output_width;
    uint32_t output_height;
    float camera_near;
    float camera_far;
    float vertical_fov_radians;
    float frame_seconds;
    float view_space_to_meters;
    /* Pixels of motion that light the motion-vector debug view fully. */
    float debug_motion_pixels;
    bool reset;
    BTBHGPUFSR3DebugView debug_view;
} BTBHGPUFSR3Inputs;

/* Loads the pipelines (once) and sizes the resources for this frame. False when the upscaler
   cannot run on this device; message says why. */
bool btbh_gpu_fsr3_prepare(
    SDL_GPUDevice *device,
    BTBHGPUFSR3Runtime *runtime,
    const char *shader_reference_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    uint32_t output_width,
    uint32_t output_height,
    char *message,
    size_t message_capacity
);

/* Advances the jitter sequence and returns this frame's sub-pixel offset in render pixels (x right,
   y down); the projection takes (2 x / width, -2 y / height) in clip space. */
void btbh_gpu_fsr3_next_jitter(
    BTBHGPUFSR3Runtime *runtime,
    uint32_t render_width,
    uint32_t output_width,
    float *jitter_x,
    float *jitter_y
);

/* Encodes the upscaler's passes for this frame into runtime->output (RGBA16F, the output size). `*command` may be
   replaced: the cost log's pass frames (btbh_gpu_cost_step) submit it between the dispatches, and it is NULL after a
   failed split. */
bool btbh_gpu_fsr3_encode(
    SDL_GPUCommandBuffer **command,
    BTBHGPUFSR3Runtime *runtime,
    const BTBHGPUFSR3Inputs *inputs
);

/* The next frame starts a new history. */
void btbh_gpu_fsr3_invalidate_history(BTBHGPUFSR3Runtime *runtime);

void btbh_gpu_fsr3_release(
    SDL_GPUDevice *device,
    BTBHGPUFSR3Runtime *runtime
);

/* AMD's ffxFsr3UpscalerGetJitterPhaseCount: 8 times the square of the upscale ratio. */
int32_t btbh_gpu_fsr3_jitter_phase_count(
    uint32_t render_width,
    uint32_t output_width
);

/* AMD's Halton(2, 3) jitter, -0.5..0.5 render pixels, for index modulo phase_count. */
void btbh_gpu_fsr3_jitter_offset(
    int32_t index,
    int32_t phase_count,
    float *jitter_x,
    float *jitter_y
);

/* ---- The phone TAAU (since 0.27.0, BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE) ----
   Its history and its resolve, a fullscreen fragment pass (production_taau_resolve_mask.frag or _boxes.frag with
   production_post.vert, whose pipelines the scene makes for the frame's format and keeps here): the frame blended into an
   RGBA8 history at the render size, and the frame's composite written beside it (production_taau.hlsli). It takes FSR 3's
   jitter (btbh_gpu_fsr3_next_jitter on the scene's FSR 3 runtime, at a ratio of 1) and the scene's depth. Round 9b's
   resolve (diag/phone-upscale-round9) for the options Be The Bullet Hell v2 measured on its phone. */

/* The resolve's two variants: the silhouette pass's mask, or the moving draws' boxes in its block. */
typedef enum BTBHGPUTAAUResolve {
    BTBH_GPU_TAAU_RESOLVE_MASK = 0,
    BTBH_GPU_TAAU_RESOLVE_BOXES = 1,
    BTBH_GPU_TAAU_RESOLVE_COUNT = 2
} BTBHGPUTAAUResolve;

/* The boxes the box resolve's block holds at most (TAAU_BOXES in production_taau.hlsli), the floats of a box (its UV
   rectangle: min x, min y, max x, max y; its depth range: nearest, farthest; two unused), and the screen's tiles
   (TAAU_TILES_X x TAAU_TILES_Y): each tile's 16 bits say which boxes touch it, so a pixel tests those alone. */
#define BTBH_GPU_TAAU_BOXES 16u
#define BTBH_GPU_TAAU_BOX_FLOATS 8u
#define BTBH_GPU_TAAU_TILES_X 16u
#define BTBH_GPU_TAAU_TILES_Y 8u

typedef struct BTBHGPUTAAURuntime {
    /* The resolve's pipelines by BTBHGPUTAAUResolve, made by the scene (NULL until a frame or prewarm needs one) for
       resolve_composite_format, the frame's format they write the composite in; released here. */
    SDL_GPUGraphicsPipeline *resolve[BTBH_GPU_TAAU_RESOLVE_COUNT];
    SDL_GPUTextureFormat resolve_composite_format;
    /* A resolve whose file is missing or whose pipeline failed: not tried again (the scene says it once, and the mode
       runs as LINEAR). */
    bool resolve_failed[BTBH_GPU_TAAU_RESOLVE_COUNT];
    SDL_GPUSampler *point_sampler;
    SDL_GPUSampler *linear_sampler;
    /* RGBA8 at the render size: rgb the picture, a the weight it has accumulated (at 1/32); written in turn. */
    SDL_GPUTexture *history[2];
    uint32_t width;
    uint32_t height;
    uint32_t write_index;
    /* The frames resolved (the dither's seed). */
    uint32_t frame;
    bool history_valid;
    /* Whether the last encode blended a history (false: it started one, from a reset or a frame that didn't resolve). */
    bool continued;
    /* An encode failed: the mode runs as LINEAR from then on (said once, with logged_failure). */
    bool unavailable;
    bool logged_failure;
} BTBHGPUTAAURuntime;

typedef struct BTBHGPUTAAUInputs {
    /* The frame (its post chain's result in the frame's format) and the scene's depth, at the render size. */
    SDL_GPUTexture *color;
    SDL_GPUTexture *depth;
    /* The silhouette pass's R8 mask at the render size (BTBH_GPU_TAAU_RESOLVE_MASK). */
    SDL_GPUTexture *mask;
    /* The frame's composite, the render size in the frame's format: the resolve's second target. */
    SDL_GPUTexture *composite;
    uint32_t width;
    uint32_t height;
    /* This frame's jitter in render pixels (FSR 3's: x right, y down). */
    float jitter_x;
    float jitter_y;
    /* Both without the jitter (column-major, clip = matrix x position): the previous frame's view-projection and the
       inverse of this frame's. */
    float previous_view_projection[16];
    float inverse_view_projection[16];
    bool reset;
    /* BTBH_GPU_TAAU_RESOLVE_BOXES: the boxes, BTBH_GPU_TAAU_BOX_FLOATS floats each (at most BTBH_GPU_TAAU_BOXES taken). */
    const float *boxes;
    uint32_t box_count;
} BTBHGPUTAAUInputs;

/* Makes the samplers and sizes the history (RGBA8, the render size; made again at a new size, the history then
   starting anew). False with the message when it can't. */
bool btbh_gpu_taau_prepare(
    SDL_GPUDevice *device,
    BTBHGPUTAAURuntime *runtime,
    uint32_t width,
    uint32_t height,
    char *message,
    size_t message_capacity
);

/* Encodes the resolve (`resolve`'s pipeline, which must be made) into the next history texture and the composite;
   returns the history texture written, NULL when it failed (SDL's error says why). */
SDL_GPUTexture *btbh_gpu_taau_encode(
    SDL_GPUCommandBuffer *command,
    BTBHGPUTAAURuntime *runtime,
    BTBHGPUTAAUResolve resolve,
    const BTBHGPUTAAUInputs *inputs
);

/* The next frame starts a new history. */
void btbh_gpu_taau_invalidate_history(BTBHGPUTAAURuntime *runtime);

void btbh_gpu_taau_release(
    SDL_GPUDevice *device,
    BTBHGPUTAAURuntime *runtime
);

#endif
