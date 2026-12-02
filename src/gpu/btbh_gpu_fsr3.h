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

/* DIAGNOSTIC Round 8 (BTBH_GPU_DIAG_UPSCALE, branch diag/phone-upscale-round8): which FSR 3 the runtime runs. The
   caller sets BTBHGPUFSR3Runtime.variant before btbh_gpu_fsr3_prepare; BASE (0, a zeroed runtime) is FSR 3 as
   released.
   - LITE (fsr3_lite): the accumulate pass with cheaper kernels (production_fsr3_accumulate_lite.comp), and the shading
     change at FSR 3.1's own scale 0 (fShadingChangeScale), so its pyramid and pass, whose only reader multiplies
     them by that scale, are skipped (prepare_reactivity reads a cleared texel in their place).
   (fsr3_half, the accumulate with FidelityFX's FFX_HALF path, is dropped: SDL_shadercross's DXC fails on it.) */
typedef enum BTBHGPUFSR3Variant {
    BTBH_GPU_FSR3_VARIANT_BASE = 0,
    BTBH_GPU_FSR3_VARIANT_LITE = 1,
    BTBH_GPU_FSR3_VARIANT_COUNT = 2
} BTBHGPUFSR3Variant;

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
    /* DIAGNOSTIC Round 8: the variant this frame runs (set by the caller), and each variant's accumulate pipeline,
       made the first time a frame asks for it ([BASE] unused: pipelines[ACCUMULATE]). */
    BTBHGPUFSR3Variant variant;
    SDL_GPUComputePipeline *variant_accumulate[BTBH_GPU_FSR3_VARIANT_COUNT];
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

/* ---- DIAGNOSTIC Round 8 (BTBH_GPU_DIAG_UPSCALE=taau_depth or taau_mv, branch diag/phone-upscale-round8) ----
   A small temporal upscale of the renderer's own in two passes: production_taau_resolve.comp (or _mv) reprojects, clamps
   and blends into a history at the output size, and the scene's FSR 1 RCAS pass sharpens it. It takes FSR 3's jitter
   (btbh_gpu_fsr3_next_jitter on the scene's FSR 3 runtime) and the scene's depth; taau_depth reprojects through the
   previous view-projection, taau_mv through FSR 3's motion vectors. */
/* ---- DIAGNOSTIC Round 9 (BTBH_GPU_DIAG_TAAU with BTBH_GPU_DIAG_UPSCALE=taau_depth, branch diag/phone-upscale-round9) ----
   The knob's cheaper options for taau_depth (the scene parses BTBH_GPU_DIAG_TAAU into it). Its zero value with sharpen
   set is Round 8's taau_depth, and so is every value whose `r9` is false. */
typedef enum BTBHGPUTAAUMoving {
    BTBH_GPU_TAAU_MOVING_NONE = 0,
    /* The moving pass writes the moving draws' screen motion (RG16F at the render size); the resolve reprojects by it. */
    BTBH_GPU_TAAU_MOVING_VELOCITY = 1,
    /* The moving pass marks where a draw moves of its own (R8); the resolve drops the history there. */
    BTBH_GPU_TAAU_MOVING_MASK = 2,
    /* DIAGNOSTIC Round 9b: no moving pass. The CPU projects the bounds of the draws moving of their own into up to
       BTBH_GPU_TAAU_R9_BOXES screen rectangles and depth ranges in the resolve's block; the resolve drops the history
       where a pixel lies in a rectangle and its depth in that box's range. */
    BTBH_GPU_TAAU_MOVING_BOX = 3,
    /* DIAGNOSTIC Round 9b: the moving pass as the mask's, but only the draws the CPU finds moving of their own, drawn
       without their previous pose (temporal_controls.w 0) by a fragment shader that reads nothing: every texel they
       cover is marked; the resolve reads it as the mask. */
    BTBH_GPU_TAAU_MOVING_SILHOUETTE = 4,
    BTBH_GPU_TAAU_MOVING_COUNT = 5
} BTBHGPUTAAUMoving;

/* DIAGNOSTIC Round 9b: the resolve's moving variants (none, velocity, mask, box: silhouette reads its mask as the mask's),
   the boxes its block holds at most (TAAU_BOXES in production_taau_r9.hlsli) and their floats (rectangle, depth range
   and two unused, a box). */
#define BTBH_GPU_TAAU_R9_RESOLVE_MOVING 4u
#define BTBH_GPU_TAAU_R9_BOXES 16u
#define BTBH_GPU_TAAU_R9_BOX_FLOATS 8u
/* (Round 9b: the screen's tiles for the boxes, TAAU_TILES_X x TAAU_TILES_Y: each tile's 16 bits say which boxes touch
   it, so a pixel tests those alone.) */
#define BTBH_GPU_TAAU_R9_TILES_X 16u
#define BTBH_GPU_TAAU_R9_TILES_Y 8u

/* DIAGNOSTIC Round 9b: which of the moving draws the moving pass (or the boxes) takes: all; the skinned ones; the
   transient batches' instances (the static vertex shaders); the moving pass's heaviest draw alone (its indices, or
   vertices, times its instances: a kaiju among an army of small bodies), for a moving pass only. */
typedef enum BTBHGPUTAAUMovingDraws {
    BTBH_GPU_TAAU_MOVING_DRAWS_ALL = 0,
    BTBH_GPU_TAAU_MOVING_DRAWS_SKINNED = 1,
    BTBH_GPU_TAAU_MOVING_DRAWS_TRANSIENT = 2,
    BTBH_GPU_TAAU_MOVING_DRAWS_LARGEST = 3
} BTBHGPUTAAUMovingDraws;

typedef struct BTBHGPUTAAUKnob {
    /* Anything not Round 8's: the frame runs Round 9's paths (false: Round 8's taau_depth as it was). */
    bool r9;
    /* history=rgba8 (RGBA8 in place of RGBA16F). */
    bool history_rgba8;
    /* history_taps=1 (one bilinear tap in place of Catmull-Rom's 5). */
    bool one_tap;
    /* neighbours=5 (the cross in place of the 3 x 3). */
    bool cross;
    /* pass=fragment (a fullscreen fragment pass in place of the compute pass). */
    bool fragment;
    /* size=render (the history at the render size, then the frame's LINEAR upscale). */
    bool render_size;
    /* sharpen=rcas (Round 8's; false: none). */
    bool sharpen;
    /* BTBHGPUTAAUMoving. */
    uint8_t moving;
    /* DIAGNOSTIC Round 9b: output=direct (no output pass: with sharpen=none the fragment resolve writes the frame's
       composite as its second target; for size=render with RCAS, RCAS reads the render-size history bilinearly). */
    bool direct;
    /* DIAGNOSTIC Round 9b: BTBHGPUTAAUMovingDraws. */
    uint8_t moving_draws;
} BTBHGPUTAAUKnob;

typedef struct BTBHGPUTAAURuntime {
    /* [0] from the depth, [1] from the motion vectors. */
    SDL_GPUComputePipeline *resolve[2];
    SDL_GPUSampler *point_sampler;
    SDL_GPUSampler *linear_sampler;
    /* RGBA16F at the output size: rgb the picture, a the weight it has accumulated; written in turn. */
    SDL_GPUTexture *history[2];
    uint32_t output_width;
    uint32_t output_height;
    uint32_t write_index;
    bool history_valid;
    bool unavailable;
    bool logged_failure;
    /* DIAGNOSTIC Round 9: the knob's compute resolves by [history_rgba8][one_tap][cross][moving] (Round 8's own at
       [0][0][0][0] is resolve[0], never made here), and its fragment resolves by the same keys, made by the scene with
       production_post.vert for the history's format (btbh_gpu_scene's, released here). The history's format and use
       while Round 9 made it (0: Round 8's), the frames it resolved (the dither's seed), and whether a Round 9 failure was
       said. (Round 9b: by the resolve's moving variant, btbh_gpu_taau_r9_resolve_moving; the fragment ones also by
       output=direct, whose second target is r9_direct_format, the frame's format they were made for.) */
    SDL_GPUComputePipeline *r9_compute[2][2][2][BTBH_GPU_TAAU_R9_RESOLVE_MOVING];
    SDL_GPUGraphicsPipeline *r9_fragment[2][2][2][BTBH_GPU_TAAU_R9_RESOLVE_MOVING][2];
    SDL_GPUTextureFormat r9_direct_format;
    SDL_GPUTextureFormat r9_history_format;
    SDL_GPUTextureUsageFlags r9_history_usage;
    uint32_t r9_frame;
    bool r9_logged_failure;
} BTBHGPUTAAURuntime;

typedef struct BTBHGPUTAAUInputs {
    SDL_GPUTexture *color;
    SDL_GPUTexture *depth;
    /* NULL: from the depth. */
    SDL_GPUTexture *motion_vectors;
    uint32_t render_width;
    uint32_t render_height;
    uint32_t output_width;
    uint32_t output_height;
    /* This frame's jitter in render pixels (FSR 3's: x right, y down). */
    float jitter_x;
    float jitter_y;
    /* Both without the jitter (column-major, clip = matrix x position): the previous frame's view-projection and the
       inverse of this frame's. */
    float previous_view_projection[16];
    float inverse_view_projection[16];
    bool reset;
    /* DIAGNOSTIC Round 9: the moving pass's target at the render size (velocity or mask; NULL without one). */
    SDL_GPUTexture *moving;
    /* DIAGNOSTIC Round 9b: output=direct's second target, the frame's composite at the history's size (NULL without
       it); moving=box's boxes, BTBH_GPU_TAAU_R9_BOX_FLOATS floats each. */
    SDL_GPUTexture *composite;
    const float *boxes;
    uint32_t box_count;
} BTBHGPUTAAUInputs;

/* Loads the resolve's pipeline (the motion-vector one with `motion_vectors`) and sizes the history. False with the
   message when it cannot run. */
bool btbh_gpu_taau_prepare(
    SDL_GPUDevice *device,
    BTBHGPUTAAURuntime *runtime,
    const char *shader_reference_path,
    BTBHGPUShaderFormat shader_format,
    bool motion_vectors,
    uint32_t output_width,
    uint32_t output_height,
    char *message,
    size_t message_capacity
);

/* Encodes the resolve into the next history texture, returned (NULL when it failed). */
SDL_GPUTexture *btbh_gpu_taau_encode(
    SDL_GPUCommandBuffer *command,
    BTBHGPUTAAURuntime *runtime,
    const BTBHGPUTAAUInputs *inputs
);

void btbh_gpu_taau_invalidate_history(BTBHGPUTAAURuntime *runtime);

/* DIAGNOSTIC Round 9: the resolve file the knob runs, without its extension (Round 8's production_taau_resolve.comp
   for the shader keys at Round 8's values and pass=compute). */
void btbh_gpu_taau_r9_resolve_name(const BTBHGPUTAAUKnob *knob, char *name, size_t capacity);

/* DIAGNOSTIC Round 9: the knob's history format (RGBA8 or RGBA16F). */
SDL_GPUTextureFormat btbh_gpu_taau_r9_history_format(const BTBHGPUTAAUKnob *knob);

/* DIAGNOSTIC Round 9b: the resolve's moving variant of the knob (0 none, 1 velocity, 2 mask (mask and silhouette), 3
   box). */
uint32_t btbh_gpu_taau_r9_resolve_moving(const BTBHGPUTAAUKnob *knob);

/* DIAGNOSTIC Round 9b: whether the knob's fragment resolve writes the frame's composite too (output=direct with
   sharpen=none: a second target). */
bool btbh_gpu_taau_r9_resolve_direct(const BTBHGPUTAAUKnob *knob);

/* DIAGNOSTIC Round 9: loads the knob's compute resolve (pass=compute) and sizes the history at output_width x
   output_height (the render size for size=render) in the knob's format, for its pass. pass=fragment's pipeline is the
   scene's (r9_fragment). False with the message when it cannot run. */
bool btbh_gpu_taau_prepare_r9(
    SDL_GPUDevice *device,
    BTBHGPUTAAURuntime *runtime,
    const char *shader_reference_path,
    BTBHGPUShaderFormat shader_format,
    const BTBHGPUTAAUKnob *knob,
    uint32_t output_width,
    uint32_t output_height,
    char *message,
    size_t message_capacity
);

/* DIAGNOSTIC Round 9: encodes the knob's resolve (its compute pass, or pass=fragment's fullscreen draw) into the next
   history texture, returned (NULL when it failed). inputs->output_* is the history's size; inputs->moving the moving
   pass's target when the knob has one. */
SDL_GPUTexture *btbh_gpu_taau_encode_r9(
    SDL_GPUCommandBuffer *command,
    BTBHGPUTAAURuntime *runtime,
    const BTBHGPUTAAUInputs *inputs,
    const BTBHGPUTAAUKnob *knob
);

void btbh_gpu_taau_release(
    SDL_GPUDevice *device,
    BTBHGPUTAAURuntime *runtime
);

#endif
