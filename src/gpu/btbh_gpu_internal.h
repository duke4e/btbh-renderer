#ifndef BTBH_GPU_INTERNAL_H
#define BTBH_GPU_INTERNAL_H

#include "btbh_gpu_package_internal.h"

#include <SDL3/SDL.h>

#include <stdbool.h>

/* A refusal that names a file by its path names the file first, then the whole path (since 0.27.1), so that a report
   cut at its 255 characters (a long build folder, such as macOS's TMPDIR) still names it. The name: the part of
   `path` after its last '/' or '\\', separators at its end kept with it ("a/b/" gives "b/"); the whole path when it is
   only separators; "(no path)" for NULL. */
static inline const char *btbh_gpu_path_name(const char *path) {
    if (path == NULL) {
        return "(no path)";
    }
    const char *end = path;
    while (*end != '\0') {
        ++end;
    }
    while (end > path && (end[-1] == '/' || end[-1] == '\\')) {
        --end;
    }
    /* (Only separators: `end` is `path`, and so is the name.) */
    const char *name = end;
    while (name > path && name[-1] != '/' && name[-1] != '\\') {
        --name;
    }
    return name;
}

/* A path in a refusal's text: "(no path)" for NULL. */
static inline const char *btbh_gpu_path_text(const char *path) {
    return path != NULL ? path : "(no path)";
}

/* One buffer of a window's geometry arena: model primitives, and custom meshes made with
   BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS (RFC 0011, since 0.10.0), take ranges of it instead of buffers of their own,
   so a frame binds a handful of buffers, not one or two per primitive (SDL tracks every bound buffer with a scan
   of the buffers its command buffer used, 2026-10-18). Since 0.40.0 (RFC 0034) a freed range is reused: it is free at
   once when the window holds no frame recorded and not yet submitted (pending_command), else retired until that frame
   is submitted or dropped (btbh_gpu_geometry_arena_settle); a range goes in the smallest free run that holds it. A
   block whose ranges are all gone is kept while the arena's free room without it would fall below the arena's floor,
   else released and taken out of the array (the array never holds a block without a buffer). */
typedef struct BTBHGPUGeometryRun {
    uint32_t offset;
    uint32_t size;
} BTBHGPUGeometryRun;

typedef struct BTBHGPUGeometryArena BTBHGPUGeometryArena;

typedef struct BTBHGPUGeometryBlock {
    SDL_GPUBuffer *buffer;
    BTBHGPUGeometryArena *arena;
    uint32_t capacity;
    uint32_t live;                  /* ranges placed and not freed */
    uint32_t retired;               /* ranges freed while a frame was pending: not free yet */
    uint64_t used_bytes;            /* the live ranges' bytes */
    BTBHGPUGeometryRun *runs;       /* the free runs, by offset; no two touch (a freed range merges) */
    uint32_t run_count;
    uint32_t run_capacity;
} BTBHGPUGeometryBlock;

typedef struct BTBHGPUGeometryRetired {
    BTBHGPUGeometryBlock *block;
    uint32_t offset;
    uint32_t size;
} BTBHGPUGeometryRetired;

struct BTBHGPUGeometryArena {
    BTBHGPUGeometryBlock **blocks;
    uint32_t block_count;
    uint32_t block_capacity;
    BTBHGPUGeometryRetired *retired;  /* ranges freed while a frame was pending */
    uint32_t retired_count;
    uint32_t retired_capacity;
    uint64_t retired_bytes;
    struct BTBHGPUWindow *window;     /* the owner: its pending frame retires a free */
    SDL_GPUBufferUsageFlags usage;
    uint32_t block_bytes;             /* a new block's size (a larger range gets a block of its own size) */
    uint64_t floor_bytes;             /* the free room kept in emptied blocks (a block by default; the reserve's) */
    uint64_t blocks_opened;
    uint64_t blocks_released;
};

#define BTBH_GPU_GEOMETRY_VERTEX_BLOCK_BYTES (64u * 1024u * 1024u)
#define BTBH_GPU_GEOMETRY_INDEX_BLOCK_BYTES (32u * 1024u * 1024u)

/* The window's two arenas made empty, with their owner, usage, block size and default floor (one block). At the
   window's creation. (btbh_gpu_model.c) */
void btbh_gpu_window_geometry_arenas_init(struct BTBHGPUWindow *window);
/* Copies `size` bytes into the arena: into the smallest free run that holds them at an offset that is a multiple of
   `alignment` (ties: the lowest block, then the lowest offset), or into a new block when none does; the offset is
   written to *offset. Returns the block (its live count raised), or NULL. A range bigger than the arena's block size
   gets a block of its own size. (btbh_gpu_model.c) */
BTBHGPUGeometryBlock *btbh_gpu_geometry_arena_upload(
    SDL_GPUDevice *device,
    BTBHGPUGeometryArena *arena,
    uint32_t alignment,
    const void *bytes,
    uint32_t size,
    uint32_t *offset
);
/* Copies `size` bytes into `buffer` at `offset`, without cycling it: the copy is ordered after the GPU's earlier use
   of the buffer and before its later use. False when the GPU failed. (Since 0.26.1 recorded into the device thread's
   upload batch, below, which is submitted before any later command buffer of that thread.) */
bool btbh_gpu_geometry_copy(
    SDL_GPUDevice *device,
    SDL_GPUBuffer *buffer,
    uint32_t offset,
    const void *bytes,
    uint32_t size
);
/* Frees a range btbh_gpu_geometry_arena_upload placed (its block, offset and size): free at once, or retired while the
   arena's window holds a pending frame. A block left empty may be released (the floor). `device` NULL (shut down): the
   range is forgotten and an emptied block's buffer with it, nothing released. */
void btbh_gpu_geometry_range_release(
    BTBHGPUGeometryBlock *block,
    uint32_t offset,
    uint32_t size,
    SDL_GPUDevice *device
);
/* The arena's retired ranges made free when its window holds no pending frame, then its emptied blocks trimmed to the
   floor. At the window's frame start, and inside the calls that read or place. */
void btbh_gpu_geometry_arena_settle(BTBHGPUGeometryArena *arena, SDL_GPUDevice *device);
/* Test-only (btbh_gpu_geometry_reuse_smoke, since 0.40.0's review): after `opens` more blocks every block open fails, as
   if SDL could not make the buffer (SDL's error says so); UINT32_MAX: never (the default). */
void btbh_gpu_geometry_test_fail_opens_after(uint32_t opens);

typedef struct BTBHGPUModelPrimitive {
    /* The arena blocks' buffers; the primitive's vertices start at vertex_base and its indices at first_index. */
    SDL_GPUBuffer *vertex_buffer;
    SDL_GPUBuffer *index_buffer;
    BTBHGPUGeometryBlock *vertex_block;
    BTBHGPUGeometryBlock *index_block;
    int32_t vertex_base;
    uint32_t first_index;
    /* (Since 0.40.0) The ranges' bytes in their blocks, for their release: the vertices' at vertex_base * 96, the
       indices' at first_index * 4. */
    uint32_t vertex_range_bytes;
    uint32_t index_range_bytes;
    float *positions;
    uint32_t *indices;
    uint32_t vertex_count;
    uint32_t index_count;
    int32_t material_slot;
    int32_t skin_index;
    /* (0.27.0, the phone TAAU's moving bodies) By joint index (the vertices' joint slots, which index the skin's joints
       and so the bone palette), the bounds of the vertices that joint weighs (weight above 0), in `positions`' space:
       6 floats a joint (min x, y, z, max x, y, z; min above max where no vertex is weighed). A skinned vertex is a
       blend, with weights that add up to 1, of its joints' palettes applied to it, so it lies in the bounds of the
       joints' boxes under their palettes. NULL (count 0) when it couldn't be made: the model's bounds under every joint
       stand in. */
    float *joint_bounds;
    uint32_t joint_bound_count;
} BTBHGPUModelPrimitive;

typedef struct BTBHGPUSceneRuntime BTBHGPUSceneRuntime;
typedef struct BTBHGPUCanvasRuntime BTBHGPUCanvasRuntime;
typedef struct BTBHGPUModelTextureShare BTBHGPUModelTextureShare;
typedef struct BTBHGPULazyCreationLog BTBHGPULazyCreationLog;
typedef struct BTBHGPUBonePaletteCache BTBHGPUBonePaletteCache;

#define BTBH_GPU_FRAME_TELEMETRY_CAPACITY 256u

/* The window's upload queue (since 0.11.0): BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED (RFC 0012's extra, whole and partial
   updates) and BTBH_GPU_INSTANCE_BUFFER_UPLOAD_QUEUED. An entry is one range of bytes for one destination: a custom
   mesh's vertices or indices, or an instance buffer (both of its buffers). */
typedef enum BTBHGPUUploadPart {
    BTBH_GPU_UPLOAD_MESH_VERTICES = 0,
    BTBH_GPU_UPLOAD_MESH_INDICES = 1,
    BTBH_GPU_UPLOAD_INSTANCES = 2
} BTBHGPUUploadPart;

/* One queued range: byte_count bytes at data_offset of the queue's bytes, for byte_offset of the destination (from the
   mesh's first vertex or first index in its buffers; from an instance buffer's start). Exactly one of mesh and
   instance_buffer is set while the entry is in its target's chain (both NULL once a whole update or the target's destroy
   dropped it); live is false once a later write replaced the range or it was dropped. next chains a target's entries,
   newest first: 1 + the index of the one before, 0 at the end. Every entry that names a target is in its chain. cycle: a whole update of a mesh with buffers of its own (SDL's cycling); every other range is
   written in place. */
typedef struct BTBHGPUUploadQueueEntry {
    BTBHGPUCustomMesh *mesh;
    BTBHGPUInstanceBuffer *instance_buffer;
    uint32_t next;
    uint32_t data_offset;
    uint32_t byte_offset;
    uint32_t byte_count;
    uint8_t part;
    bool cycle;
    bool live;
} BTBHGPUUploadQueueEntry;

/* A window's queued uploads (btbh_gpu_custom_mesh.c): what the next scene copies at the start of its command buffer
   (btbh_gpu_upload_queue_record), until a scene that copied them is kept (btbh_gpu_upload_queue_commit). Ranges that
   overlap carry the same bytes in the overlap (a later write patches the earlier ranges), so the order of their copies
   doesn't matter. copied_serial counts the scenes that copied any; pending_serial is the one whose frame waits for the
   canvas (window->pending_command), 0 when none does. pending_holds: that frame holds queued copies, or a write outside
   the queue recorded after its draws, so it is submitted even when the canvas drops it
   (btbh_gpu_upload_queue_finish_pending). */
typedef struct BTBHGPUUploadQueue {
    BTBHGPUUploadQueueEntry *entries;
    uint32_t entry_count;
    uint32_t entry_capacity;
    uint32_t live_count;
    uint8_t *bytes;
    uint32_t byte_count;
    uint32_t byte_capacity;
    uint32_t live_bytes;
    uint64_t copied_serial;
    uint64_t pending_serial;
    bool pending_holds;
    /* Set by btbh_gpu_upload_queue_record until the scene that recorded is kept or dropped. */
    bool recorded;
} BTBHGPUUploadQueue;

typedef struct BTBHGPUFrameTelemetryPending {
    SDL_GPUFence *fence;
    uint64_t frame_serial;
    uint64_t submit_started_ticks;
    double cpu_submit_milliseconds;
} BTBHGPUFrameTelemetryPending;

/* What a frame's presents read from its window (RFC 0015 phase 1a, since 0.16.1): read once, by the call that presents
   (btbh_gpu_window_frame_context_fill), and passed in, so the scene and canvas presents query neither the window nor its
   swapchain themselves (phase 1b fills it on the window's thread and encodes on another). Unthreaded it is filled by the
   SDL queries those presents made, so every frame is the same. A window the presents refuse leaves it zeroed. */
typedef struct BTBHGPUFrameContext {
    /* SDL_GetWindowSizeInPixels: the window's frame (and FSR 3's output) is drawn at this size; 0 x 0 when SDL gave no
       positive size. */
    uint32_t drawable_width;
    uint32_t drawable_height;
    /* SDL_GetWindowSize: the canvas projects its screen passes in it; 0 x 0 when SDL gave no positive size (the canvas
       then projects in the swapchain image's size). */
    uint32_t logical_width;
    uint32_t logical_height;
    /* SDL_GetGPUSwapchainTextureFormat: the swapchain image's format (with BTBH_GPU_HDR_SIMULATE, the simulated
       swapchain's while HDR is on). */
    SDL_GPUTextureFormat swapchain_format;
    /* RFC 0017 (since 0.17.0). frame_format: the window scene's last post targets and pipelines, the canvas's screen
       passes, a read-back frame and captures: the swapchain's in SDR, RGBA16F while HDR is on; a render into a target
       sets it to target_format (btbh_gpu_frame_context_for_target). target_format: render targets' (the SDR
       swapchain's, kept from the claim), which render_to_target writes and the canvas's target passes draw into. In SDR
       the three formats are equal. */
    SDL_GPUTextureFormat frame_format;
    SDL_GPUTextureFormat target_format;
    /* HDR: the window's frame is HDR (false for a render into a target); the peak over paper white (1 in SDR); the
       scene's heat into alpha (BTBH_GPU_HDR_DEBUG=heat); the knee's output override (BTBH_GPU_HDR_KNEE, 0: none) and
       the shoulder's scale over the knee (BTBH_GPU_HDR_SHOULDER, 0: none; before 0.21.0 the default scale was here). */
    bool hdr_active;
    bool hdr_debug_heat;
    float hdr_highlight_ratio;
    float hdr_knee_override;
    float hdr_shoulder_override;
    /* The host's highlight controls (RFC 0017 phase 2, since 0.21.0), latched with hdr_highlight_ratio: the knee and the
       shoulder in heat units, clamped (0: the default; btbh_hdr_resolve_tone), and the saturation, 0..1. */
    float hdr_highlight_knee;
    float hdr_highlight_shoulder;
    float hdr_highlight_saturation;
    /* The frame's paper white in nits and the extended-linear encode's scale (paper white / 80; 1 on Apple), latched
       with hdr_highlight_ratio at the frame's start (btbh_gpu_window_hdr_frame_start): the gain, the encode and the
       fold of one frame use the same numbers, and a nits change takes effect from the next frame. */
    float hdr_paper_white_nits;
    float hdr_linear_scale;
} BTBHGPUFrameContext;

/* A render into a target (render_to_target and its prewarm): the target format, no HDR (RFC 0017). */
static inline void btbh_gpu_frame_context_for_target(BTBHGPUFrameContext *frame_context)
{
    frame_context->frame_format = frame_context->target_format;
    frame_context->hdr_active = false;
    frame_context->hdr_debug_heat = false;
    frame_context->hdr_highlight_ratio = 1.0f;
}

struct BTBHGPUDevice {
    SDL_GPUDevice *gpu;
    bool owns_video_subsystem;
    bool shutdown;
    /* RFC 0022 phase 2 (since 0.25.0, btbh_gpu_scene.c btbh_gpu_scene_lean_detail_bake): the lean files' baked surface
       detail and its sampler, one for the device: baked by the first scene runtime that makes a lean pipeline, shared
       by every runtime that draws lean (a window's, its render into a target's, its target views'), each counted in
       lean_detail_users while it holds it; released with the last one (btbh_gpu_window_release_scene) or by the
       device's shutdown. NULL until then. Since 0.34.0 (RFC 0031) btbh_gpu_device_bake_lean_detail may bake it
       first, and the device then holds it too (one of the users, until its shutdown: no runtime's release releases
       it). Neither the pointers nor the count is atomic or locked: the renderer presents
       a device's windows from one thread. A frame thread (RFC 0015) that bakes, takes or gives it back must do so
       under a lock of the device's. */
    SDL_GPUTexture *lean_detail_texture;
    SDL_GPUSampler *lean_detail_sampler;
    uint32_t lean_detail_users;
    /* RFC 0031 phase 1 (since 0.34.0, btbh_gpu_scene.c): BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT (the lean calls refused
       until btbh_gpu_device_bake_lean_detail); the device's own hold on the array (set by that call, counted as one of
       lean_detail_users until the shutdown); the lean calls refused, and whether the first was logged; and the
       record btbh_gpu_device_lean_detail_status reads: source (BAKED once a bake made the array), the last bake's
       times and the device's last outcome's message (the rest is filled from the fields above when it is read). The
       same thread as the fields above. */
    bool lean_detail_explicit;
    bool lean_detail_device_held;
    bool lean_detail_refusal_logged;
    uint32_t lean_detail_refused_calls;
    BTBHGPULeanDetailStatus lean_detail_status;
    /* The frames in flight a claim set on SDL's device (SDL_SetGPUAllowedFramesInFlight; 0 until the first claim). SDL
       makes every claimed window's swapchain again when they are set (SDL_gpu_vulkan.c:10403-10424 in 3.4.22), so a
       claim sets them only when they change: a window whose surface SDL has flagged lost would otherwise get its new
       swapchain over the old one, which on Windows kills that window and fails the claim (the delta review's
       experiment D). Since the SDL 3.4.22 bump's delta review. */
    uint32_t allowed_frames_in_flight;
    /* Counted among the process's live devices (since 0.27.0, btbh_gpu_device.c): the last one's shutdown stops the
       model loads' decode workers (btbh_gpu_decode_pool_stop). */
    bool live_counted;
    /* The Vulkan pipeline cache (since 0.27.0, btbh_gpu_pipeline_cache.c): NULL when no file is named; else its state
       (an UNAVAILABLE one too, for the status), freed by the shutdown. */
    struct BTBHGPUPipelineCache *pipeline_cache;
};

struct BTBHGPUWindow {
    SDL_Window *window;
    BTBHGPUDevice *device;
    BTBHGPUTextureFormat swapchain_format;
    BTBHGPUPresentMode present_mode;
    /* What the host asked for (BTBHGPUWindowDescriptor.present_mode, btbh_gpu_window_set_present_mode);
       present_mode above is what the swapchain took. */
    BTBHGPUPresentMode requested_present_mode;
    BTBHGPUSwapchainComposition composition;
    bool owns_video_subsystem;
    bool claimed;
    bool should_close;
    bool cursor_visible;
    bool fullscreen_toggle;
    uint64_t last_frame_ticks;
    float mouse_delta_x;
    float mouse_delta_y;
    float mouse_wheel_x;
    float mouse_wheel_y;
    bool owns_gamepad_subsystem;
    /* The gamepad roster (since 0.15.0, btbh_gpu_window.c): one open pad per slot, NULL when the slot
       is empty, each with its own snapshot (instance_id 0 when empty). */
    SDL_Gamepad *gamepads[BTBH_GPU_GAMEPAD_CAPACITY];
    BTBHGPUGamepadSnapshot gamepad_snapshots[BTBH_GPU_GAMEPAD_CAPACITY];
    bool key_pressed[SDL_SCANCODE_COUNT];
    bool mouse_pressed[4];
    bool mouse_released[4];
    BTBHGPUTexture *texture_head;
    BTBHGPUFont *font_head;
    BTBHGPUModel *model_head;
    /* The model textures that BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES shares (btbh_gpu_model.c). */
    BTBHGPUModelTextureShare *model_texture_share_head;
    BTBHGPUGeometryArena vertex_arena;
    BTBHGPUGeometryArena index_arena;
    BTBHGPUInstanceBuffer *instance_buffer_head;
    BTBHGPUCustomMesh *custom_mesh_head;
    /* BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED and BTBH_GPU_INSTANCE_BUFFER_UPLOAD_QUEUED (since 0.11.0): the uploads queued
       for the next scene (btbh_gpu_custom_mesh.c). */
    BTBHGPUUploadQueue upload_queue;
    /* The SDF terrains attached to this window (btbh_gpu_window_sdf_terrain_attach). */
    BTBHGPUSdfTerrain *sdf_terrain_head;
    BTBHGPUSceneRuntime *scene_runtime;
    /* The scenes rendered to a target (btbh_gpu_window_scene_render_to_target): their own targets,
       shadow maps and history, so they never touch the window's frame (its FSR 3 history above all).
       Made by the first such scene. */
    BTBHGPUSceneRuntime *aside_scene_runtime;
    /* The target views that keep a runtime of their own (btbh_gpu_window_scene_render_to_target_view, since 0.15.0):
       view_id 1 in [0] and so on, each made by the view's first call and kept until it is released. */
    BTBHGPUSceneRuntime *target_view_runtimes[BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY];
    /* The skin palettes its scenes sampled, kept for later presents (since 0.16.0, btbh_gpu_model.c): shared by the
       window's frame and every scene it renders to a target, and (since 0.42.0) read and added to by
       btbh_gpu_window_animation_pose_kept_palette. Made by the first scene with a skinned geometry. */
    BTBHGPUBonePaletteCache *bone_palette_cache;
    BTBHGPUSceneTelemetryReport scene_telemetry;
    /* BTBH_GPU_SCENE_RUNS=verify (since 0.13.0, btbh_gpu_scene.c): the window's counts so far. */
    BTBHGPUSceneRunVerifyReport scene_run_verify;
    /* RFC 0032 phase 2 (0.36.0), for the smokes: the opaque pass's colour targets in the window's last scene frame, a
       present or a render into a target, whichever runtime drew it (0 before the first;
       btbh_gpu_window_scene_opaque_target_count), and whether its scene frames clear the opaque targets their set
       leaves out to a poison first (btbh_gpu_window_scene_set_target_poison). */
    uint32_t scene_last_opaque_target_count;
    bool scene_target_poison;
    /* 0.39.0, for the smokes: the see-through passes' splits in the window's last scene frame
       (BTBH_GPU_DEBUG_DEPTH_SPLIT; btbh_gpu_window_scene_depth_split_count). */
    uint32_t scene_last_depth_split_count;
    uint32_t scene_shadow_update_period_frames[3];
    uint32_t scene_directional_shadow_size[2];  /* the primary directional shadow map's; 0: the default */
    BTBHGPUCanvasRuntime *canvas_runtime;
    BTBHGPUTexture *presented_frame;
    bool presented_frame_readback_requested;
    SDL_GPUCommandBuffer *pending_command;
    SDL_GPUTexture *pending_swapchain;
    bool pending_scene_ready;
    SDL_GPUTransferBuffer *pending_scene_transfer;
    SDL_GPUBuffer *pending_instance_buffer;
    SDL_GPUBuffer *pending_bone_buffer;
    uint32_t pending_drawable_width;
    uint32_t pending_drawable_height;
    bool frame_telemetry_enabled;
    bool radiance_cascades_telemetry_enabled;
    uint64_t next_frame_telemetry_serial;
    BTBHGPUFrameTelemetryPending frame_telemetry_pending[
        BTBH_GPU_FRAME_TELEMETRY_CAPACITY
    ];
    uint32_t frame_telemetry_pending_count;
    /* The lazy creation log (since 0.11.0, btbh_gpu_device.c): made when it is first turned on. */
    BTBHGPULazyCreationLog *lazy_creation;
    /* The frames submitted so far (btbh_gpu_window_finish_pending_frame): the log's frame_index. */
    uint64_t submitted_frame_count;
    /* HDR output (RFC 0017, since 0.17.0; btbh_gpu_window.c). sdr_format: the SDR swapchain's format, kept from the
       claim (the target format). hdr_settings: as taken, after the debug switches. hdr_state: the last state filled.
       hdr_composition: the HDR composition in use (or simulated), SDR while HDR is off. */
    SDL_GPUTextureFormat sdr_format;
    BTBHGPUWindowHDRSettings hdr_settings;
    BTBHGPUWindowHDRState hdr_state;
    BTBHGPUSwapchainComposition hdr_composition;
    bool hdr_active;
    /* An SDL HDR or display event since the last frame start (AUTO re-checks there); hdr_changed: for the next poll's
       snapshot. */
    bool hdr_dirty;
    bool hdr_changed;
    /* The debug switches, read at the claim: BTBH_GPU_HDR_LOG, BTBH_GPU_HDR_DITHER (on unless 0), BTBH_GPU_HDR_DEBUG,
       BTBH_GPU_HDR_SIMULATE (0, or the composition it names), BTBH_GPU_HDR (-1: none, else the mode, with the
       composition hdr10/scrgb name), BTBH_GPU_HDR_NITS (0: none), BTBH_GPU_HDR_KNEE, BTBH_GPU_HDR_SHOULDER and (since
       0.21.0) BTBH_GPU_HDR_HSAT. */
    bool hdr_log;
    bool hdr_dither;
    bool hdr_debug_heat;
    bool under_wine;
    uint8_t hdr_simulate;
    /* BTBH_GPU_HDR_SIMULATE's display reports SDR (a test's knob, for Auto following an OS change). */
    bool hdr_simulate_os_sdr;
    int8_t hdr_override_mode;
    uint8_t hdr_override_composition;
    float hdr_override_paper_white;
    float hdr_override_peak;
    float hdr_knee_override;
    /* BTBH_GPU_HDR_SHOULDER (0: none; since 0.21.0 the host's highlight_shoulder or the default applies then). */
    float hdr_shoulder_override;
    /* BTBH_GPU_HDR_HSAT (since 0.21.0): the highlight saturation over the host's, 0..1; -1 when unset. */
    float hdr_saturation_override;
    /* BTBH_GPU_HDR_SIMULATE's display reports this peak (0: 1000; a test's knob, for the automatic peak's rule). */
    float hdr_simulate_peak;
    /* BTBH_GPU_HDR_SIMULATE's luminance model (a test's knob): 0 the host's (relative on Apple), 1 absolute nits, 2
       Apple's relative luminance (EDR headroom, no peak in nits). */
    uint8_t hdr_simulate_luminance;
    /* The tone mapper of the window's latest scene present (RFC 0017 phase 2, since 0.21.0): the state's knee from the
       tone mapper is that one's (hdr_scene_tone_known false before any). */
    bool hdr_scene_tone_known;
    uint32_t hdr_scene_tonemap_mode;
    float hdr_scene_tonemap_white;
    /* (RFC 0036, since 0.44.0: that present's cel look's compression start, btbh_cel_tone_start: 0 for the curve's.) */
    float hdr_scene_tone_start;
    /* The automatic peak took the Wine fallback (gamescope's 1499 as 800), logged once (since 0.21.0). */
    bool hdr_wine_peak_logged;
    uint32_t hdr_serial;
    uint32_t hdr_switch_count;
    double hdr_last_switch_milliseconds;
    /* A fallback that holds until the next switch (SWITCH_FAILED, LOST; else NONE), its words, and the event the last
       log line named. */
    uint8_t hdr_sticky_fallback;
    /* What made the state's latest change (BTBHGPUWindowHDRState.change_cause, since 0.19.1). */
    uint8_t hdr_cause;
    char hdr_message[128];
    char hdr_event[16];
    /* The SDL event (os, display) the next frame start's re-check answers. */
    char hdr_pending_event[16];
    /* The frame's HDR numbers (BTBHGPUFrameContext.hdr_*), latched at each frame's start; since 0.21.0 the host's
       highlight controls too (clamped; 0: the default). */
    float hdr_frame_ratio;
    float hdr_frame_paper_white;
    float hdr_frame_linear_scale;
    float hdr_frame_highlight_knee;
    float hdr_frame_highlight_shoulder;
    float hdr_frame_highlight_saturation;
    /* AUTO's silent re-check (SDL_GetTicks of the last), for lists that change with no SDL event (Wine). */
    uint64_t hdr_last_check_milliseconds;
    /* Consecutive failed swapchain acquires while HDR is on (BTBH_GPU_HDR_ACQUIRE_FAILURE_LIMIT falls back). */
    uint32_t hdr_acquire_failures;
    /* The encode pass could not be made from the shader reference: never tried again until a set_hdr switch; the window
       goes to SDR at the next frame's start (fallback SWITCH_FAILED), and why. */
    bool hdr_encode_failed;
    char hdr_encode_error[96];
    /* BTBH_GPU_HDR_SIMULATE: the encode's target in place of the swapchain image, at the drawable size. */
    BTBHGPUTexture *hdr_virtual_swapchain;
    /* The encode into RGB10A2 [0] and RGBA16F [1]; the fold of an HDR capture into sdr_format. */
    SDL_GPUGraphicsPipeline *hdr_encode_pipelines[2];
    SDL_GPUGraphicsPipeline *hdr_fold_pipeline;
    /* A shader path a present was given, and its format: the HDR passes' shaders are its siblings. */
    char shader_reference_path[1024];
    BTBHGPUShaderFormat shader_reference_format;
    /* Screen-space distortion (RFC 0018, since 0.18.0; btbh_gpu_scene.c): the sources
       btbh_gpu_window_scene_set_distortion set for the next scene present of the window's frame (copied), their count
       and clock; pending until that present takes them. */
    BTBHGPUSceneDistortionSource distortion_sources[BTBH_GPU_SCENE_MAX_DISTORTION_SOURCES];
    uint32_t distortion_source_count;
    double distortion_time;
    bool distortion_pending;
    /* The cover laid by facing (RFC 0020, since 0.18.0; btbh_gpu_scene.c): what btbh_gpu_window_scene_set_cover set
       (copied), kept until the next call, for every scene present and render into a target; cover_set false: none. */
    BTBHGPUSceneCover cover;
    bool cover_set;
    /* The cel look (RFC 0036 phase 1, since 0.44.0; btbh_gpu_scene.c, btbh_gpu_cel.h): what
       btbh_gpu_window_scene_set_cel_look set (copied), kept until the next call, for every scene present and render
       into a target; zeroed (flags 0): none. */
    BTBHGPUSceneCelLook cel_look;
    /* RFC 0038 (0.47.0): btbh_gpu_window_scene_set_effect_volume_budget's budget (the defaults while
       effect_volume_budget_set is false), and what the last scene present did with its effect volumes. */
    BTBHGPUSceneEffectVolumeBudget effect_volume_budget;
    bool effect_volume_budget_set;
    /* RFC 0039's media (btbh_gpu_window_scene_set_radiance_cascades_media): owned; NULL without. */
    float *rc_media_samples;
    uint32_t rc_media_width;
    uint32_t rc_media_height;
    uint64_t rc_media_revision;
    /* RFC 0040: btbh_gpu_window_scene_set_radiance_cascades_reconstruction's FAST. */
    bool rc_fast_reconstruction;
    /* Since 0.50.0: btbh_gpu_window_scene_set_wet_ground's (copied; zeroed: none), for every scene present and render
       into a target. */
    BTBHGPUSceneWetGround wet_ground;
    /* Since 0.52.0: btbh_gpu_window_scene_set_emission_limit's, kept the same way. */
    BTBHGPUSceneEmissionLimit emission_limit;
    BTBHGPUSceneEffectVolumeStats effect_volume_stats;
    /* Lit volumes (RFC 0019 phase 1; btbh_gpu_scene.c): what btbh_gpu_window_scene_set_volumes set (copied, its volumes
       into volume_list, which volumes.volumes then points at), kept until the next call, for the window's frames;
       volumes_set false: none. volume_report: what the window's last frame drew of them. */
    BTBHGPUSceneVolumes volumes;
    BTBHGPUSceneVolume volume_list[BTBH_GPU_SCENE_MAX_VOLUMES];
    bool volumes_set;
    BTBHGPUSceneVolumeReport volume_report;
    /* RFC 0019 phase 2 (since 0.29.0; btbh_gpu_scene.c): what btbh_gpu_window_scene_set_volume_anchor set (copied, its
       heightfield borrowed: btbh_gpu_window_volumes_forget_texture clears it), kept until the next call; heightfield
       NULL: none. */
    BTBHGPUSceneHeightLift volume_anchor;
    /* RFC 0029 (since 0.32.0; btbh_gpu_scene.c): what btbh_gpu_window_scene_set_volume_churn set (copied), kept until
       the next call; volume_churn_set false: none (NULL cleared it). */
    BTBHGPUSceneVolumeChurn volume_churn;
    bool volume_churn_set;
    /* RFC 0030 (since 0.33.0; btbh_gpu_scene.c): what btbh_gpu_window_scene_set_volume_lights set (copied), kept until
       the next call; volume_lights_set false: none (NULL cleared it). */
    BTBHGPUSceneVolumeLights volume_lights;
    bool volume_lights_set;
    /* RFC 0028 phase 2 (since 0.35.0; btbh_gpu_scene.c): what btbh_gpu_window_scene_set_height_fade_pattern set
       (BTBHGPUSceneHeightFadePattern: 0 STABLE, the default, or 1 TEMPORAL), kept until the next call. */
    uint8_t height_fade_pattern;
    /* RFC 0018 phase 2 (since 0.32.0; btbh_gpu_scene.c): what btbh_gpu_window_scene_set_distortion_lift set (copied,
       its heightfield borrowed: btbh_gpu_window_volumes_forget_texture clears it), kept until the next call;
       heightfield NULL: none. */
    BTBHGPUSceneHeightLift distortion_lift;
    /* A lost swapchain surface (0.24.1; btbh_gpu_window_acquire_swapchain, btbh_gpu_window_surface_frame_start).
       surface_lost: an acquire failed because the surface is gone (Android destroys it in the background); the frames
       are skipped, and SDL is not asked for an image, until a frame's start has made it again. surface_released: the
       window is released from the GPU device and its claim failed since (SDL has no swapchain for it), surface_format
       the swapchain's format from before the release (the frame context's meanwhile). surface_recreate_tried: a frame's
       start used the frame's one try since the last acquire, which clears it (or, surface_claim_blocked after a claim
       SDL didn't keep, counted it without trying). surface_skipped_frames: the frames skipped with OK since the loss,
       surface_failed_frames those failed past the bound; surface_shown_failures: the frames in a row that tried and
       stayed lost, counted at the try (an acquire that met the loss, a frame start's try that failed or was blocked),
       reset by a frame start that can't try (hidden, minimized, 0 x 0) and by an acquire that succeeds
       (BTBH_GPU_SWAPCHAIN_LOST_FRAME_LIMIT). surface_error: SDL's
       error at the loss; surface_recreate_error: why the last try failed (empty: none failed since the loss). The
       counts for the tests: losses, attempts and surfaces made again. pending_swapchain_skipped: the pending frame is
       such a skipped frame. */
    bool surface_lost;
    bool surface_released;
    bool surface_recreate_tried;
    bool surface_claim_blocked;
    bool pending_swapchain_skipped;
    /* The window's last present (canvas or present_clear) returned OK but skipped its frame for a lost surface
       (btbh_gpu_window_frame_skipped): cleared at each of those presents' start, set by its OK skip. */
    bool last_present_skipped;
    uint32_t surface_skipped_frames;
    uint32_t surface_failed_frames;
    uint32_t surface_shown_failures;
    uint32_t surface_lost_count;
    uint32_t surface_recreate_attempts;
    uint32_t surface_recreate_count;
    SDL_GPUTextureFormat surface_format;
    char surface_error[160];
    char surface_recreate_error[192];
    /* The test hooks (btbh_gpu_window_set_acquire_failure_test, _set_surface_lost_test, _set_surface_claim_test,
       _set_surface_hdr_refusal_test): the acquires still to fail (UINT32_MAX: all) and SDL's error they set (empty:
       none); the tries whose claim still fails, or with test_claim_unkept is undone as SDL 3.4.2's 0 x 0 claim is; the
       restore seeing the window's HDR composition as not offered. */
    uint32_t test_acquire_failures;
    char test_acquire_error[128];
    uint32_t test_claim_failures;
    bool test_claim_unkept;
    bool test_surface_refuses_hdr;
    /* (btbh_gpu_window_set_acquire_no_image_test, SDL 3.4.22 bump: the acquires still to return true with no image
       without asking SDL; the window read as on Android, btbh_gpu_window_acquire_swapchain's rules.) */
    uint32_t test_acquire_no_image;
    bool test_no_image_android;
    void (*test_no_image_sdl_state)(BTBHGPUWindow *window);
    /* (btbh_gpu_window_set_sdl_data_unreadable_test: btbh_gpu_window_sdl_remake answers UNKNOWN, as with an SDL whose
       window data the renderer doesn't know.) */
    bool test_sdl_data_unreadable;
    /* SDL's own surface re-make failed ("Failed to recreate Vulkan surface!"): SDL keeps the destroyed surface with its
       re-make flag set. From then on the renderer asks SDL nothing about the window's swapchain: every acquire fails
       without asking SDL (SDL's would destroy the surface again; BTBH_GPU_SDL_STALE_REASON), the setters keep their
       request, and the flag isn't read as a loss (the release would destroy it again too). Since the delta review it is
       never cleared: no image comes again. */
    bool sdl_surface_stale;
};

struct BTBHGPUTexture {
    BTBHGPUWindow *owner;
    BTBHGPUTexture *previous;
    BTBHGPUTexture *next;
    SDL_GPUTexture *texture;
    SDL_GPUSampler *sampler;
    SDL_GPUTextureFormat format;
    uint32_t width;
    uint32_t height;
    uint32_t mip_count;
    /* 0: a 2D texture. Otherwise a 2D array texture of this many layers (btbh_gpu_window_texture_array_*, RFC 0009),
       which only the slots that take an array accept (btbh_gpu_texture_is_array). */
    uint32_t layer_count;
    /* Made with SDL_GPU_TEXTUREUSAGE_COLOR_TARGET (a render target): a scene can be drawn into it. */
    bool color_target;
    /* RFC 0012 (since 0.11.0): a heightfield (btbh_gpu_window_heightfield_create), which only
       BTBHGPUSceneHeightLift.heightfield takes (btbh_gpu_texture_is_heightfield), and its heights on the CPU
       (width x height floats, row by row), for the opaque sort. NULL for every other texture. */
    float *heights;
    /* RFC 0019 phase 2 (since 0.29.0): a heightfield's lowest and highest sample as the GPU holds them (rounded to
       halves), which bound the volume anchor's search; 0 for every other texture. */
    float height_low;
    float height_high;
    /* Set while models share it (BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES): the share owns it,
       so btbh_gpu_texture_destroy leaves it alone; the last model that holds it frees it. */
    BTBHGPUModelTextureShare *share;
    /* (Since 0.40.0, the mips' debug switches, btbh_gpu_texture.c.) How its mips were last made (BTBHGPUMipsMade), and
       with BTBH_GPU_DEBUG_MIPS=cpu its level 0 (every layer's rows, tightly packed) for the CPU's chain; NULL
       otherwise. */
    uint8_t mips_made;
    uint8_t *debug_level0;
};

/* The mips' debug switches (since 0.40.0, btbh_gpu_texture.c; btbh_gpu.h before BTBHGPUSceneDepthCompare).
   BTBH_GPU_DEBUG_MIPS's modes: */
typedef enum BTBHGPUMipsMode {
    BTBH_GPU_MIPS_DEFAULT = 0, /* unset: SDL's GenerateMipmaps, but on Vulkan the renderer's blits for a texture whose
                                  sides differ */
    BTBH_GPU_MIPS_OWN = 1,     /* "own": on Vulkan the renderer's blits for every texture */
    BTBH_GPU_MIPS_CPU = 2,     /* "cpu": the chain on the CPU, uploaded */
    BTBH_GPU_MIPS_SDL = 3,     /* "sdl": SDL's GenerateMipmaps for every texture, then 0.14.1's blits again (the way
                                  before 0.40.0) */
    BTBH_GPU_MIPS_COUNT = 4
} BTBHGPUMipsMode;
/* How a texture's mips were made (BTBHGPUTexture.mips_made, the read-back's lines' mips=). */
typedef enum BTBHGPUMipsMade {
    BTBH_GPU_MIPS_MADE_NONE = 0,
    BTBH_GPU_MIPS_MADE_SDL = 1,
    BTBH_GPU_MIPS_MADE_OWN = 2,
    BTBH_GPU_MIPS_MADE_CPU = 3
} BTBHGPUMipsMade;
/* The device's line on stdout when either variable is set (not empty), once a process (btbh_gpu_device_create). */
void btbh_gpu_texture_debug_say(SDL_GPUDevice *device);
/* BTBH_GPU_DEBUG_TEXTURE_MIP_HASH's read-backs of the textures waiting on `device` whose uploads the calling thread
   recorded (`any_thread`: all of them), after submitting the thread's upload batch: a frame's start
   (btbh_gpu_upload_batch_frame_start, `when` "frame") and the device's shutdown (btbh_gpu_upload_batch_stop,
   "shutdown"); their lines say read=`when`. Nothing when none waits (one atomic read). */
void btbh_gpu_texture_mip_hash_settle(SDL_GPUDevice *device, bool any_thread, const char *when);
/* Test-only (btbh_gpu_texture_mips_smoke): forces BTBH_GPU_DEBUG_MIPS's mode (BTBHGPUMipsMode; -1: the variable's
   again); reads both variables again and starts the read-backs' count over; the last texture read back: its n and up
   to `capacity` of its levels' hashes (layer by layer, level by level), their count returned. */
void btbh_gpu_texture_mips_test_mode(int mode);
void btbh_gpu_texture_debug_test_reread(void);
uint32_t btbh_gpu_texture_mip_hash_test_last(uint32_t *serial, uint64_t *hashes, uint32_t capacity);

/* A texture that models loaded with BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES share: one per
   external image (or, for an ORM texture, pair of images) and format, kept in the window's list.
   Each material slot that holds it counts once; the last one released frees it, and the window's
   destroy frees what is left. */
struct BTBHGPUModelTextureShare {
    BTBHGPUWindow *owner;
    BTBHGPUModelTextureShare *previous;
    BTBHGPUModelTextureShare *next;
    BTBHGPUTexture *texture;
    /* Normalised resolved paths: the image (for an ORM texture, its occlusion image) and the ORM
       texture's metallic-roughness image. NULL where an ORM texture has no such image. */
    char *path;
    char *second_path;
    SDL_GPUTextureFormat format;
    bool composed_orm;
    uint32_t reference_count;
};

struct BTBHGPUModel {
    BTBHGPUWindow *owner;
    BTBHGPUModel *previous;
    BTBHGPUModel *next;
    BTBHGPUModelPrimitive *primitives;
    BTBHGPUModelMaterialInfo *materials;
    uint32_t primitive_count;
    uint32_t material_count;
    float minimum[3];
    float maximum[3];
    /* The source file's last two path components, for `BTBH_GPU_COST_LOG`'s per-model lines. */
    char debug_name[96];
};

struct BTBHGPUInstanceBuffer {
    BTBHGPUWindow *owner;
    BTBHGPUInstanceBuffer *previous;
    BTBHGPUInstanceBuffer *next;
    SDL_GPUBuffer *buffer;
    SDL_GPUBuffer *vertex_buffer;
    uint32_t capacity;
    uint32_t stride;
    uint32_t byte_capacity;
    uint32_t uploaded_prefix_byte_count;
    /* BTBH_GPU_INSTANCE_BUFFER_UPLOAD_QUEUED (since 0.11.0): 1 + its newest entry in the owner's upload_queue while
       uploads of it wait there (0: none), and the serial of the last scene that copied a queued upload of it (0:
       none). */
    uint32_t queue_head;
    uint64_t queue_copied_serial;
};

struct BTBHGPUCustomMesh {
    BTBHGPUWindow *owner;
    BTBHGPUCustomMesh *previous;
    BTBHGPUCustomMesh *next;
    SDL_GPUBuffer *vertex_buffer;
    SDL_GPUBuffer *index_buffer;
    uint32_t vertex_count;
    uint32_t index_count;
    uint32_t vertex_byte_count;
    /* Its vertices' positions' bounds, measured on create and update, for the opaque pass's front-to-back
       order (BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK); bounds_valid is false when a position isn't finite. */
    float minimum[3];
    float maximum[3];
    bool bounds_valid;
    /* The buffers' sizes in bytes: an update that fits reuses them (grow-only, since 0.5.0). For a shared mesh,
       the sizes of its ranges, which an update must fit. */
    uint32_t vertex_buffer_capacity;
    uint32_t index_buffer_capacity;
    /* BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS (RFC 0011, since 0.10.0): the window's arena blocks that vertex_buffer and
       index_buffer belong to (the mesh owns neither buffer; index_block is NULL without indices), and where its
       vertices (vertex_base, in vertices) and indices (first_index) start in them. Without the flag the blocks are
       NULL, and vertex_base and first_index 0. */
    BTBHGPUGeometryBlock *vertex_block;
    BTBHGPUGeometryBlock *index_block;
    int32_t vertex_base;
    uint32_t first_index;
    /* (Since 0.40.0) The shared ranges' offsets and bytes in their blocks, for their release. */
    uint32_t vertex_range_offset;
    uint32_t vertex_range_bytes;
    uint32_t index_range_offset;
    uint32_t index_range_bytes;
    /* BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED (since 0.11.0): 1 + its newest entry in the owner's upload_queue while
       updates of it wait there (0: none), and the serial of the last scene that copied a queued update of it (0:
       none). */
    uint32_t queue_head;
    uint64_t queue_copied_serial;
};

/* btbh_gpu_window_custom_mesh_create for a mesh with buffers of its own, its data queued (since 0.13.0, for the SDF
   terrain's chunks, btbh_gpu_custom_mesh.c): the buffers are made now, and the window's next scene (a present or a
   render into a target) copies the data into them before it draws, as it copies BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED's.
   Nothing draws the mesh before that scene. NULL, with the report's error, when the data is invalid, when the queue
   can't take it (BTBH_GPU_CUSTOM_MESH_QUEUE_MAX_BYTES) or when a buffer can't be made: the caller may make it the
   plain way then. */
BTBHGPUCustomMesh *btbh_gpu_window_custom_mesh_create_queued(
    BTBHGPUWindow *window,
    const void *vertices,
    uint32_t vertex_byte_count,
    uint32_t vertex_count,
    const uint32_t *indices,
    uint32_t index_count,
    BTBHGPUCustomMeshReport *report
);

/* The bounds of `vertex_count` custom mesh vertices' positions (the first three floats of each 24-float
   vertex); false, leaving minimum and maximum undefined, when one isn't finite. */
bool btbh_gpu_custom_mesh_bounds(
    const void *vertices,
    uint32_t vertex_count,
    float minimum[3],
    float maximum[3]
);
/* The window's upload queue (since 0.11.0, btbh_gpu_custom_mesh.c). For the scene that copies it (btbh_gpu_scene.c):
   - _size: the bytes the window's live queued ranges take in a transfer buffer, each at a multiple of 16 (0: nothing
     queued);
   - _write: packs them so at `destination` (a mapped transfer buffer, _size bytes);
   - _record: uploads them from `transfer` at `offset` (where _write's destination was) to their buffers in `copy`,
     cycling only a whole update of a mesh with buffers of its own; returns how many uploads;
   - _commit: the scene that recorded them is kept (its command buffer submitted, or waiting for the canvas when
     `pending`): the queue empties. Without a record it only notes that no queued copy waits in a pending frame. A
     scene that recorded and then failed calls nothing: the queue stays for the next one. */
uint32_t btbh_gpu_upload_queue_size(const BTBHGPUWindow *window);
void btbh_gpu_upload_queue_write(const BTBHGPUWindow *window, uint8_t *destination);
uint32_t btbh_gpu_upload_queue_record(
    BTBHGPUWindow *window,
    SDL_GPUCopyPass *copy,
    SDL_GPUTransferBuffer *transfer,
    uint32_t offset
);
void btbh_gpu_upload_queue_commit(BTBHGPUWindow *window, bool pending);
/* For the uploads (exactly one of `mesh` and `instance_buffer` set; the window is its owner):
   - _prepare: room for a range of `first_byte_count` bytes and one of `second_byte_count` (0: none); false, with
     `message` written ("<what>: ..."), when the queue would pass BTBH_GPU_CUSTOM_MESH_QUEUE_MAX_BYTES (*out_of_memory
     false) or memory runs out (true). Nothing changes on false, and the _push calls it made room for can't fail;
   - _push: queues `byte_count` bytes for `byte_offset` of the target's part: the earlier ranges of that part it
     covers are dropped, those it overlaps take its bytes there, and one that holds it entirely takes them instead of
     a new range;
   - _overwrite: a write outside the queue (submitted, or recorded into the frame waiting for the canvas) made after
     the queued ones: the same, without queueing anything;
   - _drop: every range of the target goes, and its entries forget it (a whole update replaces them, or the target is
     destroyed);
   - _pending_command: the frame waiting for the canvas, when it copied a queued upload of a target that scene
     `copied_serial` copied last; else NULL;
   - _note_pending_write: a write outside the queue was recorded into the frame waiting for the canvas. */
bool btbh_gpu_upload_queue_prepare(
    BTBHGPUWindow *window,
    uint32_t first_byte_count,
    uint32_t second_byte_count,
    const char *what,
    char *message,
    size_t message_size,
    bool *out_of_memory
);
void btbh_gpu_upload_queue_push(
    BTBHGPUWindow *window,
    BTBHGPUCustomMesh *mesh,
    BTBHGPUInstanceBuffer *instance_buffer,
    BTBHGPUUploadPart part,
    uint32_t byte_offset,
    const void *bytes,
    uint32_t byte_count,
    bool cycle
);
void btbh_gpu_upload_queue_overwrite(
    BTBHGPUWindow *window,
    BTBHGPUCustomMesh *mesh,
    BTBHGPUInstanceBuffer *instance_buffer,
    BTBHGPUUploadPart part,
    uint32_t byte_offset,
    const void *bytes,
    uint32_t byte_count
);
void btbh_gpu_upload_queue_drop(
    BTBHGPUWindow *window,
    BTBHGPUCustomMesh *mesh,
    BTBHGPUInstanceBuffer *instance_buffer
);
SDL_GPUCommandBuffer *btbh_gpu_upload_queue_pending_command(
    const BTBHGPUWindow *window,
    uint64_t copied_serial
);
void btbh_gpu_upload_queue_note_pending_write(BTBHGPUWindow *window);
/* The frame waiting for the canvas is finished, submitted or dropped (btbh_gpu_window_finish_pending_frame): true when
   it holds queued copies or writes recorded after its draws, so that it must be submitted; either way the queue
   forgets that frame. */
bool btbh_gpu_upload_queue_finish_pending(BTBHGPUWindow *window);
/* Drops the window's queued uploads and frees the queue (the window closes). */
void btbh_gpu_window_release_upload_queue(BTBHGPUWindow *window);
/* BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK (btbh_gpu.h says which batches it moves and by what key): the batches
   the opaque pass draws, as indices into `batches`, in the order it draws them. Writes them to `order` (room
   for batch_count) and returns how many; scratch has room for 2 * batch_count keys. `batches` must be valid
   (as the scene draw checks them) and `instances` hold their transient instances (24 floats each).
   move_less_equal: BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK_LESS_EQUAL, LESS_EQUAL batches move too. */
uint32_t btbh_gpu_scene_opaque_order(
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *scene_visibility,
    uint32_t batch_count,
    const float *instances,
    const float view_projection[16],
    bool move_less_equal,
    uint32_t *order,
    uint64_t *scratch
);

/* For the tests (since 0.16.0): the scene's bone palettes for `batches`, as a frame prepares them outside the temporal
   path (btbh_gpu_scene.c's btbh_gpu_scene_prepare_bones): each geometry's palette offset (UINT32_MAX unskinned), then
   the previous offsets (the same), and the palettes, freed by the caller. palette_cache is the window's kept palettes
   or NULL; *palette_hit_count the palettes copied from it. */
bool btbh_gpu_scene_prepare_bones_for_test(
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    BTBHGPUBonePaletteCache **palette_cache,
    uint32_t **bone_offsets,
    uint32_t *geometry_count,
    float **bone_matrices,
    uint32_t *bone_count,
    uint32_t *palette_hit_count
);

/* The phone TAAU (since 0.27.0, BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE), for its smoke: what the window's scene runtime holds
   and what its last frame did (btbh_gpu_window_scene_taau_state). */
typedef struct BTBHGPUTAAUState {
    /* The resolve's pipelines made: [0] the mask's, [1] the boxes' (BTBHGPUTAAUResolve). */
    bool resolve_made[2];
    /* The silhouette pass's pipelines made, a bit by vertex kind: 1 static, 2 skinned, 4 with a world-detail table,
       8 lifted, 16 lifted with a table. */
    uint32_t silhouette_kinds;
    /* The history (RGBA8), the composite (the frame's format) and the silhouette mask (R8), their sizes (0: none). */
    uint32_t history_width;
    uint32_t history_height;
    uint32_t composite_width;
    uint32_t composite_height;
    uint32_t mask_width;
    uint32_t mask_height;
    /* The last frame that ran the mode: whether it did (false after a frame that didn't), whether its resolve blended
       the history (false: it started one), the prepared geometries the CPU found moving of their own among those it
       looked at (without MOVING_ALL, a rigid geometry counts only when one of its instances was looked at whole and
       moved: one whose moving instances its bounds all ruled out isn't counted) and of them those it kept (without
       MOVING_ALL: the largest body's primitives), the moving bodies it ranked (without MOVING_ALL: the posed and other
       bodies, and the rigid instances looked at whole that moved), the kept body's area (render pixels), the pick's CPU
       time (nanoseconds), the draws its silhouette pass drew, and its boxes (count, and the instances they came from
       before merging). */
    bool ran;
    bool continued;
    /* The mode failed on the window: its frames run as LINEAR (BTBHGPUTAAURuntime.unavailable). */
    bool unavailable;
    uint32_t moving_geometries;
    uint32_t kept_geometries;
    uint32_t moving_bodies;
    float kept_area;
    uint64_t pick_nanoseconds;
    uint32_t silhouette_draws;
    uint32_t box_count;
    uint32_t box_sources;
    float boxes[16u * 8u];
    /* Without MOVING_ALL: the rigid instances the pick looked at whole (their motion and their box; the others were
       ruled out by their bound, or still). */
    uint32_t rigid_looked;
} BTBHGPUTAAUState;
/* Fills `state` (zeroed without a scene runtime). */
void btbh_gpu_window_scene_taau_state(const BTBHGPUWindow *window, BTBHGPUTAAUState *state);
/* For Tests/btbh_gpu_taau_bound_test.c: the pick's cheap bound of a rigid instance (a box local_minimum to
   local_maximum under `matrix`, column-major) against to_beat (false: it can't count, or can't beat to_beat; else
   *texels), the clipped screen box it bounds (BTBH_GPU_TAAU_BOX_FLOATS floats; false: off the screen or behind the near
   plane), and a matrix's 3 x 3's largest stretch as the pick takes it, all as btbh_gpu_scene.c computes them. */
bool btbh_gpu_scene_taau_rigid_bound_for_test(
    const float view_projection[16],
    const float curvature[4],
    uint32_t render_width,
    uint32_t render_height,
    const float local_minimum[3],
    const float local_maximum[3],
    const float matrix[16],
    float to_beat,
    float *texels
);
bool btbh_gpu_scene_taau_box_for_test(
    const float view_projection[16],
    const float curvature[4],
    uint32_t render_width,
    uint32_t render_height,
    const float local_minimum[3],
    const float local_maximum[3],
    const float matrix[16],
    float box[8]
);
float btbh_gpu_scene_taau_max_scale_for_test(const float matrix[16]);
/* The silhouette mask (R8 at the render size; NULL before a frame made one), for the smoke's read-back. */
SDL_GPUTexture *btbh_gpu_window_scene_taau_mask(const BTBHGPUWindow *window, uint32_t *width, uint32_t *height);

/* RFC 0011 phase 1b, the run key (btbh_gpu_scene.c): whether `batch` continues the run of `previous`, the batch the
   pass drew before it, so that it binds and pushes nothing but its vertex and index buffers. True when the two are
   equal, byte for byte, in every field but kind, model, custom_mesh, material_slot, first_instance and
   instance_count (padding isn't compared; a float compares by its bits), but flags2's cover bits, which compare as
   the cover `cover` makes of them (RFC 0020; NULL: none), and its DEPTH_PREPASS and BEFORE_VOLUMES bits, which aren't
   compared (RFC 0016 and RFC 0019: the geometry passes' key adds them), nor (RFC 0028, since 0.31.0) its HEIGHT_FADE
   bit (the shadow passes and the cascades' material sources draw a faded batch whole; the opaque pass's and the
   prepass's keys add it). The passes also require both geometries to be unskinned. */
bool btbh_gpu_scene_batch_continues_run(
    const BTBHGPUSceneGeometryBatch *previous,
    const BTBHGPUSceneGeometryBatch *batch,
    const BTBHGPUSceneCover *cover
);

/* RFC 0016, the opaque pass's run key, which the geometry phase's transparent and refraction passes use too
   (btbh_gpu_scene.c): btbh_gpu_scene_batch_continues_run and, with `prepass` (BTBH_GPU_SCENE_PREPASS isn't 0), the same
   flags2 DEPTH_PREPASS bit: a prepassed batch draws from its own pipeline and pushes its own alpha cut-off. RFC 0019
   (0.21.x): with `before_volumes` (the view draws its BEFORE_VOLUMES batches apart, before the volumes' apply), the
   same flags2 BEFORE_VOLUMES bit, so that a flagged and an unflagged batch never share a run across that split. RFC
   0028 (since 0.31.0): and always the same flags2 HEIGHT_FADE bit (a faded batch draws from its own pipeline, at EQUAL
   or from a _fade file). */
bool btbh_gpu_scene_batch_continues_opaque_run(
    const BTBHGPUSceneGeometryBatch *previous,
    const BTBHGPUSceneGeometryBatch *batch,
    const BTBHGPUSceneCover *cover,
    bool prepass,
    bool before_volumes
);

/* RFC 0019 (0.21.x, btbh_gpu_scene.c): why a batch with BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES can't carry it, or
   NULL (also NULL for a batch without the bit): a refracting batch, a batch the opaque pass draws, or IN_VOLUMES set
   too. The presents refuse such a batch; the prewarms drop the bit from it. */
const char *btbh_gpu_scene_before_volumes_problem(const BTBHGPUSceneGeometryBatch *batch);

/* RFC 0016, test-only (btbh_gpu_scene.c): a clip-space x offset the depth prepass adds to each view's view-projection
   (0, the default, adds none). btbh_gpu_scene_prepass_smoke sets it to make the two passes disagree on purpose, as a
   driver that doesn't hold the position invariant would, and proves that BTBH_DEBUG_PREPASS=1 shows the holes and
   BTBH_DEBUG_PREPASS=2 the erosion; nothing else sets it. Not thread-safe, not in the public header. */
void btbh_gpu_scene_set_prepass_test_offset(float clip_x);

/* 0.23.0, test-only (btbh_gpu_scene.c): with zero_map, makes a depth texture on the window's device (4 x 4 in 0.23.0;
   since 0.24.0 the size of the window's sun map, btbh_gpu_window_scene_set_directional_shadow_size), cleared to
   0, and binds it at the model shaders' slot 8 (the sun map's comparison binding: SOFT's and TENT_PCF's taps) in every
   scene pass of every window on that device (another device's passes bind their sun maps), until a call without
   zero_map, or that device's shutdown, releases it (a call with zero_map replaces one set before, on any device). Every
   comparison tap whose reference is above 0 then fails (one at or below 0, a receiver at the light's near plane, still
   passes LESS_OR_EQUAL): a frame drawn through the taps is fully shadowed, one drawn through TENT's gathers (slot 5)
   unchanged, so btbh_gpu_scene_shadow_pcf_smoke proves which path drew. Since 0.24.0 (RFC 0022) it also takes a lean
   frame's sun map at production_model_lean.frag's slot 5 (btbh_gpu_scene_lean_smoke). False when the texture can't be
   made or cleared (nothing set). Not thread-safe, not in the public header. */
bool btbh_gpu_scene_set_shadow_compare_test(BTBHGPUWindow *window, bool zero_map);
/* (btbh_gpu_device_shutdown, before it destroys `device`: the hook's texture released if it was made on `device`;
   NULL releases it whatever its device.) */
void btbh_gpu_scene_release_shadow_compare_test(SDL_GPUDevice *device);
/* RFC 0022 (since 0.24.0, btbh_gpu_scene.c): whether a post's BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS is taken: refused
   (false, the report set, BTBH_GPU_INVALID_ARGUMENT) with the radiance cascades on, unless BTBH_GPU_SCENE_LEAN=0 draws
   the frame without it; true without the bit. Presents, renders into a target and prewarms ask it after their other
   checks. */
bool btbh_gpu_scene_lean_post_valid(const BTBHGPUScenePost *post, BTBHGPUSceneReport *report);
/* RFC 0022 (btbh_gpu_scene.c): the lean file a lean frame's lit batches draw with: 0 production_model_lean.frag (the
   sun's shadow on, shadow_enabled[0]), 1 production_model_lean_spot.frag (the sun's off, the spot's 2D map on,
   shadow_enabled[2] and not spot_is_omni, its occluder's share able to act, spot_share: the strength and the reach
   above 0 in the call's or a view's lighting, and the opaque pass into one colour target, one_target), 2
   production_model_lean_unshadowed.frag (every other frame). The sun's off and the spot's share on into more targets
   takes 2 and says so on stdout, once a process, naming `frame` and its `target_count` targets (`targets`, what binds
   them); since 0.36.0 (RFC 0032) it takes 3, production_model_lean_spot_targets.frag, when `spot_targets` (the debug
   switch BTBH_GPU_SCENE_LEAN_SPOT_TARGETS not "0"), and says nothing. (The frame adds the _lamps bit, 4, after.) */
uint8_t btbh_gpu_scene_lean_set(
    const uint32_t shadow_enabled[3],
    bool spot_is_omni,
    bool spot_share,
    bool one_target,
    bool spot_targets,
    const char *frame,
    uint32_t target_count,
    const char *targets
);
/* RFC 0022 (since 0.24.0), test-only (btbh_gpu_scene.c): the scene runtimes of the window that hold the lean files'
   pipeline sets (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS), a bit each: 1 the window's frame, 2 its renders into a target
   (the aside runtime), 4 a kept target view's. 0 for a window that never drew or prewarmed a lean frame. */
uint32_t btbh_gpu_scene_lean_pipeline_runtimes(const BTBHGPUWindow *window);
/* RFC 0022 phase 2 (since 0.25.0), test-only (btbh_gpu_scene.c): the scene runtimes of the window that hold the
   device's baked surface detail (BTBHGPUDevice.lean_detail_texture), the same bits. 0 for a window that never made a
   lean pipeline. */
uint32_t btbh_gpu_scene_lean_detail_runtimes(const BTBHGPUWindow *window);

/* RFC 0016 (btbh_gpu_scene.c): why a batch with BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS can't be prepassed, or NULL
   (also NULL for a batch without the bit): drawn in the transparent or refraction pass, depth_compare other than LESS,
   a stencil, alpha_cutoff above 0, dug_by, the DISSOLVE or SHATTER surface, an animated model. */
const char *btbh_gpu_scene_prepass_problem(const BTBHGPUSceneGeometryBatch *batch);

/* RFC 0028 (btbh_gpu_scene.c, since 0.31.0): why a batch with BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE can't fade, or NULL
   (also NULL for a batch without the bit): the prepass's rules (drawn in the transparent or refraction pass,
   depth_compare other than LESS, a stencil, alpha_cutoff above 0, dug_by, the DISSOLVE or SHATTER surface), the
   PIXEL_WATER or ICE surface, an animated model, BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT, a world detail or table that
   draws seeded by custom y or z, a band (surface_parameters1.z) below 0, a least opacity (.w) outside 0..1. The
   presents refuse such a batch, naming "flags2 HEIGHT_FADE"; the prewarms drop the bit from it. */
const char *btbh_gpu_scene_height_fade_problem(const BTBHGPUSceneGeometryBatch *batch);

/* RFC 0028, test-only (btbh_gpu_scene.c, since 0.31.0): the depth compare a prepassed faded batch's opaque pipelines are
   made with, BTBH_GPU_SCENE_DEPTH_EQUAL (the default) but in btbh_gpu_height_fade_smoke's negative control, which sets
   BTBH_GPU_SCENE_DEPTH_LESS_EQUAL to show that the cut fragments then come through. The pipelines a runtime makes while
   it is set keep it (they are cached by slot, not by compare): set it around a fresh window's frames, and back. Not
   thread-safe, not in the public header. */
void btbh_gpu_scene_set_height_fade_test_compare(BTBHGPUSceneDepthCompare compare);

/* RFC 0016, the depth prepass's run key (btbh_gpu_scene.c): whether prepassed `batch` continues the prepass's run of
   `previous`, so that it binds and pushes nothing but its vertex and index buffers. The prepass binds the depth-only
   pipeline of the batch's static vertex shader (whether it has a world-detail table that draws, and a height lift
   that does) and cull mode, its instance buffer (or the call's transient instances), its height lift's heightfield
   and block, and pushes the vertex block's batch fields that move a vertex: the billboard mode and the surface variant
   with its time and parameters (the material's fields go as 0). Those fields are the key, compared byte for byte (a
   float by its bits); every other field, a table's own and the material's among them, doesn't break the run. RFC 0028
   (since 0.31.0): and the flags2 HEIGHT_FADE bit (a faded batch draws with production_prepass_fade.frag and pushes the
   fade's block, from surface_parameters1, which the key compares already). */
bool btbh_gpu_scene_batch_continues_prepass_run(
    const BTBHGPUSceneGeometryBatch *previous,
    const BTBHGPUSceneGeometryBatch *batch
);

/* BTBHGPUSceneGeometryBatch.detail_parameters as the present accepts them: finite; a pattern in [0, 7], rounded
   to the nearest whole number as the shader rounds it; patterns 1..6 with z above 0; pattern 7
   (BTBH_GPU_SCENE_DETAIL_FACADE_WEATHER) with x, y and z at 0. */
bool btbh_gpu_scene_detail_parameters_valid(const float detail_parameters[4]);

bool btbh_gpu_scene_uses_transparent_pass(
    BTBHGPUSceneBlendMode mode,
    bool transparency_enabled
);
/* RFC 0018 (0.19.1, btbh_gpu_scene.c): BTBH_DEBUG_DISTORTION's box for a view of a clipped frame of width x height
   (its clip-space plane), or false where no box fits in its half. */
bool btbh_gpu_scene_distortion_debug_box(
    const float clip_plane[4],
    uint32_t width,
    uint32_t height,
    SDL_Rect *box
);
bool btbh_gpu_scene_uses_fast_unlit_pipeline(
    const BTBHGPUSceneGeometryBatch *batch
);
/* A refracting batch (BTBH_GPU_SCENE_SURFACE_REFRACT) draws in the transparent pipeline with alpha blending
   and keeps surface_parameters1.w for the renderer (0), or since 0.45.0 (RFC 0037) for its soft fade's distance with
   BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE; any other batch passes. */
bool btbh_gpu_scene_refraction_valid(
    const BTBHGPUSceneGeometryBatch *batch
);
bool btbh_gpu_scene_lighting_valid(
    const BTBHGPUSceneLighting *lighting
);
void btbh_gpu_scene_resolve_blend_state(
    BTBHGPUSceneBlendMode mode,
    bool transparency_enabled,
    SDL_GPUColorTargetBlendState *state
);
void btbh_gpu_animation_slerp_shortest(
    const float lower[4],
    const float upper[4],
    float amount,
    float output[4]
);
bool btbh_gpu_model_assign_bone_weight(
    float joints[4],
    float weights[4],
    uint32_t bone_index,
    float influence
);
void btbh_gpu_model_pack_gltf_bone_weights(
    float joints[4],
    float weights[4]
);
void btbh_gpu_model_normalize_bone_weights(
    float joints[4],
    float weights[4]
);
void btbh_gpu_window_release_textures(BTBHGPUWindow *window);
/* The public format of an SDL texture format (BTBH_GPU_TEXTURE_FORMAT_INVALID outside BTBHGPUTextureFormat). */
BTBHGPUTextureFormat btbh_gpu_texture_format(SDL_GPUTextureFormat format);
void btbh_gpu_window_release_fonts(BTBHGPUWindow *window);
void btbh_gpu_window_release_models(BTBHGPUWindow *window);
void btbh_gpu_window_release_instance_buffers(BTBHGPUWindow *window);
void btbh_gpu_window_release_custom_meshes(BTBHGPUWindow *window);
void btbh_gpu_window_release_scene(BTBHGPUWindow *window);
/* Releases the runtimes of the scenes rendered to a target: render_to_target's and every target view's (the window's
   destroy). */
void btbh_gpu_window_release_aside_scene(BTBHGPUWindow *window);
/* The shadow maps one of the window's scene runtimes has drawn (each map a present or a render to a target updates
   counts once; since 0.15.0, for the smokes): the window's own (BTBH_GPU_SCENE_WINDOW_RUNTIME), render_to_target's (0)
   or a kept target view's (1 to BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY). -1 when that runtime doesn't exist. */
#define BTBH_GPU_SCENE_WINDOW_RUNTIME UINT32_MAX
int64_t btbh_gpu_window_scene_shadow_render_count(const BTBHGPUWindow *window, uint32_t view_id);
/* For the smokes' diagnostics (since 0.20.0, the radiance cascades on Metal): a texture a scene runtime's last frame
   drew, its name, size and format. */
#define BTBH_GPU_SCENE_HAS_CASCADE_TEXTURES 1
typedef struct BTBHGPUSceneDebugTexture {
    char name[32];
    SDL_GPUTexture *texture;
    uint32_t width;
    uint32_t height;
    SDL_GPUTextureFormat format;
} BTBHGPUSceneDebugTexture;
/* The textures the radiance cascades of one of the window's scene runtimes (view_id as for
   btbh_gpu_window_scene_shadow_render_count) read and wrote in its last frame, in the order the frame makes them: the
   scene's targets they read, then btbh_gpu_radiance_cascades_debug_textures's. Up to `capacity` filled; how many there
   are, 0 where that runtime doesn't exist or hasn't run the cascades. Read after a frame is drawn (a texture cycled
   within the frame reads as its last write). Never called by the renderer itself. */
uint32_t btbh_gpu_window_scene_cascade_textures(
    const BTBHGPUWindow *window,
    uint32_t view_id,
    BTBHGPUSceneDebugTexture *textures,
    uint32_t capacity
);
/* The cascades' own (btbh_gpu_radiance_cascades.c): the source field and its tops, the directional sources, the direct
   light, the occlusion field, the holographic cascades' acceleration atlases (one a level), radiance and quadrant
   atlases, the indirect light, its reconstruction and the composed frame. Up to `capacity` filled; how many there are. */
struct BTBHGPUSceneRadianceCascadesRuntime;
uint32_t btbh_gpu_radiance_cascades_debug_textures(
    const struct BTBHGPUSceneRadianceCascadesRuntime *runtime,
    SDL_GPUTextureFormat scene_color_format,
    BTBHGPUSceneDebugTexture *textures,
    uint32_t capacity
);
/* RFC 0018 (screen-space distortion, since 0.18.0), for the smokes: the window's offset field (RGBA16F) and its size,
   and its reactive mask (R8, FSR 3's); NULL and 0 where the window's runtime hasn't made them. */
void btbh_gpu_window_scene_distortion_textures(
    BTBHGPUWindow *window,
    SDL_GPUTexture **field,
    uint32_t *field_width,
    uint32_t *field_height,
    SDL_GPUTexture **reactive
);
/* RFC 0021 (half-resolution reflections, since 0.20.0), for the smokes: the window's half-size reflections, traced ([0])
   and (since 0.22.0, RFC 0021 phase 2) filtered into [1] and [2] by turns (RGBA16F), the blocks' classes ([3], RGBA16F),
   their size, and which of [1] and [2] the last frame's filter wrote (0: none yet); NULL and 0 where the window's runtime
   hasn't made them. Any out-parameter may be NULL. */
void btbh_gpu_window_scene_ssr_half_textures(
    BTBHGPUWindow *window,
    SDL_GPUTexture *textures[4],
    uint32_t *width,
    uint32_t *height,
    uint32_t *history
);
/* RFC 0021 phase 2 (since 0.22.0), for the smokes: the window's SSAO resolve output (render size), NULL while its runtime
   hasn't made it (a runtime whose frames trace the reflections at half size without the occlusion never does). */
SDL_GPUTexture *btbh_gpu_window_scene_ssao_resolved_texture(BTBHGPUWindow *window);
/* RFC 0019 (lit volumes), for the smokes: one view's grid (view 0 or 1): scatter, the froxels' scattered light per
   extinction and extinction (RGBA16F), the emission per unit length and the local volumes' extinction (RGBA16F), the
   integrated (scattered light, transmittance) (RGBA16F) and the local volumes' transmittance (RGBA8, in r), and the
   grid's size; NULL and 0 where the window's runtime hasn't made them. Read after a frame is drawn. */
void btbh_gpu_window_scene_volume_textures(
    BTBHGPUWindow *window,
    uint32_t view,
    SDL_GPUTexture **scatter,
    SDL_GPUTexture **emission,
    SDL_GPUTexture **integrated,
    SDL_GPUTexture **local,
    uint32_t grid[3]
);
/* RFC 0019, for the smokes: one view's blocks and the records the last frame packed (btbh_gpu_volumes.h's types, passed
   as void pointers' worth: include btbh_gpu_volumes.h to read them); NULL where the window has no runtime. */
struct BTBHVolumeFroxelUniforms;
struct BTBHVolumeIntegrateUniforms;
struct BTBHVolumeApplyUniforms;
struct BTBHVolumeAnalyticUniforms;
struct BTBHVolumeRecord;
void btbh_gpu_window_scene_volume_blocks(
    BTBHGPUWindow *window,
    uint32_t view,
    const struct BTBHVolumeFroxelUniforms **froxel,
    const struct BTBHVolumeIntegrateUniforms **integrate,
    const struct BTBHVolumeApplyUniforms **apply,
    const struct BTBHVolumeAnalyticUniforms **analytic,
    const struct BTBHVolumeRecord **records
);
/* RFC 0019 (since 0.20.0), for the smokes: the visibility texture (RGBA8) one view's last frame wrote: r the sun's
   visibility, and from the froxel pass's global-cap variant b 1 where a froxel holds the global medium and g then the
   local volumes' share of the rest's extinction (btbh_volume_froxel_global_cap); NULL where the window's runtime hasn't
   made it. Read after a frame is drawn. */
SDL_GPUTexture *btbh_gpu_window_scene_volume_visibility(BTBHGPUWindow *window, uint32_t view);
/* RFC 0019 (since 0.19.1), for the smokes: the volume passes (each view's froxel and integrate passes, the apply or the
   analytic pass) the window's last frame encoded; 0 on a frame that drew none, an empty one included, and where the
   window has no runtime. */
uint32_t btbh_gpu_window_scene_volume_passes(BTBHGPUWindow *window);
/* Since 0.45.1, for the smokes: whether the volumes read SDL's texture create info back (1), can't (2), or haven't
   looked yet (0, also where the window has no runtime). */
int btbh_gpu_window_scene_volume_info_peek(BTBHGPUWindow *window);
/* RFC 0029 (since 0.32.0), for the smokes: which variant of the froxel or analytic pass the window's last packed frame
   ran: 0 the pass without one, 1 the anchor variant (0.29.0), 2 the churn variant; since 0.33.0 (RFC 0030) 3 the froxel
   pass's shares variant (production_volume_froxel_shares.comp or its global-cap twin) and 4 its churn and shares
   variant (production_volume_froxel_anchor_churn_shares.comp or its twin); 0 where the window has no runtime. An empty
   frame packs nothing and leaves the last value. */
uint32_t btbh_gpu_window_scene_volume_variant(BTBHGPUWindow *window);
/* For the smokes: the window's scene colour target (the HDR picture before the post chain; after a frame, the opaque and
   transparent passes' result where neither the SSAO resolve nor the radiance cascades ran) and its format. */
SDL_GPUTexture *btbh_gpu_window_scene_color_texture(BTBHGPUWindow *window, SDL_GPUTextureFormat *format);
/* RFC 0019: btbh_gpu_texture_destroy's: drops the window's volume fields that name the texture. */
void btbh_gpu_window_volumes_forget_texture(BTBHGPUWindow *window, const BTBHGPUTexture *texture);
/* RFC 0020 (the cover, since 0.18.0), for the smokes: the window's opaque targets the screen-space passes read, at the
   render size: ambient (RGBA, the scene colour's format: the ambient light, or under the radiance cascades the albedo
   and metalness), ambient_specular (rgb the ambient specular or F0, a the roughness) and normal (RGBA8: the normal,
   a the occlusion), color_format the first two's; NULL and 0 where the window's runtime hasn't made them. Since 0.36.0
   (RFC 0032 phase 2) a frame writes only the targets its passes read (btbh_gpu_window_scene_opaque_target_count): the
   others keep an earlier frame's (BTBH_GPU_SCENE_READ_TARGETS=0 writes them all). */
void btbh_gpu_window_scene_material_targets(
    BTBHGPUWindow *window,
    SDL_GPUTexture **ambient,
    SDL_GPUTexture **ambient_specular,
    SDL_GPUTexture **normal,
    SDL_GPUTextureFormat *color_format,
    uint32_t *width,
    uint32_t *height
);
/* RFC 0032 phase 2 (0.36.0), for the smokes: how many colour targets the window's last scene frame (a present or a
   render into a target) drew its opaque pass into: 1 (the colour alone), 3 (the HBAO's contact mode: colour, ambient
   carrying the emission's rgb, normal), 4 (the occlusion's mode 1: and ambient_specular), 5 (all: the reflections, the
   cascades, BTBH_GPU_SCENE_READ_TARGETS=0) or 6 (with FSR 3's velocity); 0 before the first. */
#define BTBH_GPU_SCENE_HAS_TARGET_SETS 1
uint32_t btbh_gpu_window_scene_opaque_target_count(const BTBHGPUWindow *window);
/* 0.39.0, for the smokes: how many times BTBH_GPU_DEBUG_DEPTH_SPLIT ended a see-through pass and began another in the
   window's last scene frame (a present or a render into a target): 0 without the switch, and before the first. */
uint32_t btbh_gpu_window_scene_depth_split_count(const BTBHGPUWindow *window);
/* RFC 0032 phase 2 (0.36.0), for the smokes: enabled not 0, each later scene frame of the window first clears the
   opaque targets (ambient, normal, ambient_specular, emission) its opaque pass leaves out to values no scene writes, so
   that a pass that read one shows it; 0 (the default) leaves them as they are. Never called by the renderer itself. */
void btbh_gpu_window_scene_set_target_poison(BTBHGPUWindow *window, uint8_t enabled);
/* RFC 0014 (scene views, since 0.16.0): a view's half of the frame (BTBHGPUSceneView.clip, in output_width x
   output_height pixels) widened by a quarter of a render pixel (render_width x render_height), as the planes its passes
   test:
   clip_plane (a, b, c, 0) in clip space, a point drawn where a x + b y + c w >= 0 (surface_controls.yzw,
   production_post_view.vert's block); uv_plane (0, a, b, c) in UV units, a point (u, v) the view's where
   a u + b v + c >= 0 (BTBHGPUSceneHBAOUniforms.view, BTBHGPUPostUniforms.ssr_hit_options). A zero clip gives zero
   planes: the whole frame. */
void btbh_gpu_scene_view_planes(
    const float clip[3],
    uint32_t output_width,
    uint32_t output_height,
    uint32_t render_width,
    uint32_t render_height,
    float clip_plane[4],
    float uv_plane[4]
);
void btbh_gpu_window_release_canvas(BTBHGPUWindow *window);
uint32_t btbh_gpu_parse_allowed_frames_in_flight(const char *value);
/* The present mode a window takes for `requested` (a BTBHGPUPresentMode), given whether it supports
   IMMEDIATE and MAILBOX; every window supports VSYNC. BTBH_GPU_PRESENT_MODE_INVALID for a value
   that isn't a request. */
BTBHGPUPresentMode btbh_gpu_resolve_present_mode(
    int requested,
    bool supports_immediate,
    bool supports_mailbox
);
bool btbh_gpu_window_finish_pending_frame(
    BTBHGPUWindow *window,
    bool submit
);
bool btbh_gpu_window_blit_pending_scene(
    BTBHGPUWindow *window,
    SDL_GPUCommandBuffer *command,
    SDL_GPUTexture *destination,
    uint32_t destination_width,
    uint32_t destination_height
);
void btbh_gpu_window_scene_submission_finished(
    BTBHGPUWindow *window,
    bool submitted
);
void btbh_gpu_window_release_geometry_arenas(BTBHGPUWindow *window);
void btbh_gpu_window_scene_record_frame_completion(
    BTBHGPUWindow *window,
    double completion_milliseconds
);
/* `BTBH_GPU_COST_LOG=1`, a measurement tool (2026-10-16): each submitted frame waits for the GPU and prints
   one `BTBH_GPU_COST` line with the GPU's milliseconds for it and the triangles and draws each pass sent, split
   into the static city (draws from a persistent instance buffer, which only the city keeps) and the rest.
   The wait serializes the CPU and the GPU, so the frame rate of such a run means nothing. */
typedef enum BTBHGPUCostPass {
    BTBH_GPU_COST_PASS_MAIN = 0,
    BTBH_GPU_COST_PASS_SHADOW = 1,
    BTBH_GPU_COST_PASS_RC_SOURCE = 2,
    /* RFC 0016 (since 0.20.0): the depth prepass's draws (prepass_tris= and prepass_draws=, printed only by frames that
       drew one). */
    BTBH_GPU_COST_PASS_PREPASS = 3,
    BTBH_GPU_COST_PASS_COUNT = 4
} BTBHGPUCostPass;
bool btbh_gpu_cost_log_enabled(void);
void btbh_gpu_cost_record_draw(
    BTBHGPUCostPass pass,
    uint32_t element_count,
    uint32_t instance_count,
    bool static_city,
    const BTBHGPUModel *model,
    const BTBHGPUCustomMesh *custom_mesh
);
void btbh_gpu_model_set_debug_name(BTBHGPUModel *model, const char *path);
bool btbh_gpu_cost_skips_model(const BTBHGPUModel *model);
void btbh_gpu_cost_emit_frame(double gpu_milliseconds);
/* The cost log's per-pass split (2026-10-17): about every other frame is submitted in pieces, one per group of
   passes below, and each piece is waited for before the next is recorded, so its submit-to-fence time is the
   GPU's time for those passes alone; the line then carries `split=1` and `<group>_ms` per group, and gpu_ms is
   their sum. The other frames are submitted whole (`split=0`), so their gpu_ms shows what the split itself adds. */
typedef enum BTBHGPUCostGroup {
    BTBH_GPU_COST_GROUP_UPLOAD = 0,      /* the scene's instance, bone and motion upload */
    BTBH_GPU_COST_GROUP_SHADOW = 1,      /* sun, secondary and spot/omni shadow maps */
    BTBH_GPU_COST_GROUP_MAIN = 2,        /* the opaque geometry pass */
    BTBH_GPU_COST_GROUP_RC_SOURCE = 3,   /* radiance-cascade emitters and material sources */
    BTBH_GPU_COST_GROUP_RC_FIELD = 4,    /* HRC trace, merges, quadrant finish, temporal reprojection (probe space) */
    BTBH_GPU_COST_GROUP_RC_SCREEN = 5,   /* HRC resolve (internal size), reconstruction and compose (render size) */
    BTBH_GPU_COST_GROUP_SSAO = 6,        /* SSAO or HBAO, their denoise, and the SSAO's resolve where it lays the
                                            occlusion alone (SSR off); since 0.21.0 the reflections are the ssr
                                            group's (until then this group took them too) */
    BTBH_GPU_COST_GROUP_TRANSPARENT = 7, /* the soft-particle distance and the transparent/effects pass */
    BTBH_GPU_COST_GROUP_POST = 8,        /* bloom, HDR composite, LUT, CAS, tilt-shift, FXAA/SMAA, FSR, upscale */
    BTBH_GPU_COST_GROUP_UI = 9,          /* the canvas: the scene onto the swapchain, the UI */
    /* RFC 0014 (since 0.16.0): a frame of two scene views draws its second view's geometry in passes of their own; the
       first view's are main and transparent. Printed only when a frame drew a second view. */
    BTBH_GPU_COST_GROUP_VIEW1_MAIN = 10,
    BTBH_GPU_COST_GROUP_VIEW1_TRANSPARENT = 11,
    /* RFC 0019 (lit volumes): the grids' froxel and integrate passes after the shadow maps, and the apply pass before the
       transparent pass (the two pieces add up). Printed only when a frame drew volumes. */
    BTBH_GPU_COST_GROUP_VOLUME = 12,
    /* RFC 0016 (since 0.20.0): the depth prepass, before the opaque pass (prepass_ms: main_ms + prepass_ms is the opaque
       geometry's time). Printed only when a frame drew one. */
    BTBH_GPU_COST_GROUP_PREPASS = 13,
    /* Since 0.21.0 (asked for by Be The Bullet Hell v2, whose split frames couldn't tell the reflections from the
       occlusion): the screen-space reflections, the passes a pass frame's ssr step times (BTBH_GPU_COST_STEP_SSR): the
       SSAO's resolve where it adds them (it lays the occlusion too, with the SSAO), or RFC 0021's half-size trace,
       denoise and upsample with the SSAO's resolve before them where the SSAO runs it. So ssr_ms means what the pass
       frames' ssr_ms means, in one view and with two. Printed only when a frame drew reflections. */
    BTBH_GPU_COST_GROUP_SSR = 14,
    BTBH_GPU_COST_GROUP_COUNT = 15
} BTBHGPUCostGroup;
/* Starts a scene frame; with the cost log about every other one is split. */
void btbh_gpu_cost_begin_frame(SDL_GPUDevice *device);
/* Ends a scene frame that prints no line (since 0.16.0): copied or captured out, dropped, cancelled, or its canvas submit
   failed. Its split or pass state doesn't reach the next frame's line. */
void btbh_gpu_cost_abandon_frame(void);
/* In a split frame: submits `*command` (the passes of `finished_group`), waits for it and acquires the next
   command buffer into `*command`. False, with `*command` NULL, when the GPU failed either. Otherwise a no-op. */
bool btbh_gpu_cost_split(SDL_GPUCommandBuffer **command, BTBHGPUCostGroup finished_group);
/* The cost log's pass frames (since 0.16.0, `BTBH_GPU_COST_PASSES=1` with the log): about every other split frame (the
   sequence {k sqrt 2} >= 0.5 over the split frames) also cuts the post group at each pass (and the ssao and ssr
   groups, a step each), a piece a step below, and prints a `BTBH_GPU_COST_PASSES` line instead of its `BTBH_GPU_COST`
   line: each step's submit-to-fence time less the frame's submission floor (`floor_ms`, an empty command buffer's
   submit-to-fence time), so the steps of a group add up to about its time less one floor. Since 0.29.0 a step one of
   whose pieces came back under the floor prints `n/a` instead of a number (until then the negative difference): the
   floor and the piece are separate waits on the CPU's clock, so a step cheaper than their spread, or one that met
   another process's work on the GPU, can't be timed. The same for the line's prepass_ms. Every other time is a
   number at least 0, and a line without n/a reads as before. The other split frames and the whole ones print as
   before (their times are a piece's whole submit-to-fence time, never below 0). */
typedef enum BTBHGPUCostStep {
    BTBH_GPU_COST_STEP_NONE = -1,
    BTBH_GPU_COST_STEP_AO = 0,                           /* ssao: the HBAO or SSAO passes (and the SSAO's resolve
                                                            without reflections, SSR off) */
    BTBH_GPU_COST_STEP_SSR = 1,                          /* ssr (until 0.21.0 in ssao): the lighting resolve with
                                                            the reflections; with
                                                            BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION (RFC 0021) the
                                                            half-size reflections' trace, filter and upsample, after
                                                            the resolve where the SSAO runs it (with it) */
    BTBH_GPU_COST_STEP_BLOOM = 2,                        /* post: its downsample and upsample levels */
    BTBH_GPU_COST_STEP_COMPOSITE = 3,                    /* post: the HDR composite (fog, bloom, vignette) */
    BTBH_GPU_COST_STEP_LUT = 4,                          /* post: the LUT pass, with the grading */
    BTBH_GPU_COST_STEP_CAS = 5,
    BTBH_GPU_COST_STEP_OUTPUT = 6,                       /* post: the output pass (tone map, the grading without a
                                                            LUT), or tilt-shift with it */
    BTBH_GPU_COST_STEP_FXAA = 7,
    BTBH_GPU_COST_STEP_SMAA = 8,                         /* edges, weights, blend */
    BTBH_GPU_COST_STEP_FSR3_PREPARE_INPUTS = 9,          /* FSR 3's dispatches, with its clears */
    BTBH_GPU_COST_STEP_FSR3_LUMA_PYRAMID = 10,
    BTBH_GPU_COST_STEP_FSR3_SHADING_CHANGE_PYRAMID = 11,
    BTBH_GPU_COST_STEP_FSR3_SHADING_CHANGE = 12,
    BTBH_GPU_COST_STEP_FSR3_PREPARE_REACTIVITY = 13,
    BTBH_GPU_COST_STEP_FSR3_LUMA_INSTABILITY = 14,
    BTBH_GPU_COST_STEP_FSR3_ACCUMULATE = 15,
    BTBH_GPU_COST_STEP_FSR3_RCAS = 16,                   /* the RCAS after FSR 3 */
    BTBH_GPU_COST_STEP_FSR1_EASU = 17,
    BTBH_GPU_COST_STEP_FSR1_RCAS = 18,
    BTBH_GPU_COST_STEP_LANCZOS = 19,
    BTBH_GPU_COST_STEP_DISTORTION = 20,                  /* post: RFC 0018's source pass, before bloom (printed only
                                                            by the frames that draw it; the displaced composite stays
                                                            in composite) */
    BTBH_GPU_COST_STEP_TAAU_MOVING = 21,                 /* post (0.27.0): the phone TAAU's silhouette pass (printed
                                                            only by the frames that run it: not with the boxes) */
    BTBH_GPU_COST_STEP_TAAU_RESOLVE = 22,                /* post (0.27.0): the phone TAAU's resolve, history and
                                                            composite at once (printed only by the frames that run it) */
    BTBH_GPU_COST_STEP_COUNT = 23
} BTBHGPUCostStep;
/* In a pass frame: the passes recorded since the current step began go to it (submitted, waited for and the next
   command buffer acquired, as btbh_gpu_cost_split does), and `step` begins; a group's split ends the current step.
   `*submitted` (may be NULL) tells whether `*command` is a new command buffer, which holds no pushed uniforms. False,
   with `*command` NULL, when the GPU failed. Otherwise a no-op. */
bool btbh_gpu_cost_step(SDL_GPUCommandBuffer **command, BTBHGPUCostStep step, bool *submitted);
/* With the cost log, after each measured frame: keeps the GPU busy (`BTBH_GPU_COST_WARM_MS`, default 12) so the
   driver does not lower its clocks while the CPU prepares the next frame; `btbh_gpu_cost_wait_warm` waits for it
   before measured work is submitted. */
void btbh_gpu_cost_warm(SDL_GPUDevice *device);
void btbh_gpu_cost_wait_warm(void);
void btbh_gpu_cost_release_warm(void);
void btbh_gpu_window_release_frame_telemetry(
    BTBHGPUWindow *window
);
bool btbh_gpu_window_record_presented_frame(
    BTBHGPUWindow *window
);
SDL_GPUTexture *btbh_gpu_window_present_target(
    BTBHGPUWindow *window,
    const BTBHGPUFrameContext *frame_context
);
/* Fills `frame_context` from the window (BTBHGPUFrameContext; btbh_gpu_canvas.c): zeroed, with no query, for a window
   the presents refuse (NULL, without its device or not claimed). */
void btbh_gpu_window_frame_context_fill(
    const BTBHGPUWindow *window,
    BTBHGPUFrameContext *frame_context
);
/* HDR output (RFC 0017, since 0.17.0). */
/* SDL's error as the host left it, kept around the renderer's own probing (SDL's queries may set one), whole (since
   0.24.1: the acquire keeps it at every present, and SDL's error has no length limit): text when it fits, else
   long_text, SDL_strdup's copy (text keeps its first 511 bytes should the copy fail). Each save ends with one restore,
   or with a discard where the renderer's own error is the one to leave; both free long_text. */
typedef struct BTBHGPUHDRSavedError {
    char text[512];
    char *long_text;
} BTBHGPUHDRSavedError;
static inline void btbh_gpu_hdr_save_error(BTBHGPUHDRSavedError *saved) {
    const char *error = SDL_GetError();
    (void)SDL_strlcpy(saved->text, error, sizeof(saved->text));
    saved->long_text = SDL_strlen(error) >= sizeof(saved->text) ? SDL_strdup(error) : NULL;
}
static inline void btbh_gpu_hdr_discard_error(BTBHGPUHDRSavedError *saved) {
    SDL_free(saved->long_text);
    saved->long_text = NULL;
}
static inline void btbh_gpu_hdr_restore_error(BTBHGPUHDRSavedError *saved) {
    const char *text = saved->long_text != NULL ? saved->long_text : saved->text;
    if (text[0] != '\0') {
        (void)SDL_SetError("%s", text);
    } else {
        SDL_ClearError();
    }
    btbh_gpu_hdr_discard_error(saved);
}
/* Consecutive failed swapchain acquires in HDR after which the window falls back to SDR (fallback LOST), even while the
   swapchain still lists the composition. */
#define BTBH_GPU_HDR_ACQUIRE_FAILURE_LIMIT 3u
/* At a frame's start (a present with no frame pending; btbh_gpu_window.c): a failed encode falls back to SDR; an AUTO
   window takes a change an SDL HDR or display event flagged, re-checks SDL's lists every frame while a change is
   pending and once a second otherwise; then the frame's HDR numbers are latched. */
void btbh_gpu_window_hdr_frame_start(BTBHGPUWindow *window);
/* After a failed swapchain acquire while HDR is on: true when the window went back to SDR (fallback LOST, logged):
   the swapchain no longer offers its HDR composition, or BTBH_GPU_HDR_ACQUIRE_FAILURE_LIMIT acquires failed in a row;
   false otherwise (btbh_gpu_window.c). SDL's error is kept. */
bool btbh_gpu_window_hdr_acquire_failed(BTBHGPUWindow *window);
/* A lost swapchain surface (0.24.1). SDL 3.4.2's Vulkan backend makes a lost surface again only after a present met
   VK_ERROR_SURFACE_LOST_KHR; when the swapchain's own re-make meets it first (Android's home and back), every later
   acquire fails. The renderer releases the window from the GPU device and claims it again, which makes a new surface,
   and gives the new swapchain what the window had set. SDL 3.4.6+ (3939fb0) also flags the surface for its own re-make
   where vkAcquireNextImageKHR or vkQueuePresentKHR met the loss; since the SDL 3.4.22 bump the renderer takes that
   flag and makes the surface itself, on every platform (btbh_gpu_window_take_sdl_remake). */
/* The frames in a row that a lost surface may skip while they try to make it again (each counted at its try: a frame
   start's try that failed, the acquire that met the loss; one count a frame): the next one fails, and every one after
   it until an acquire succeeds (60, a second
   at 60 Hz; on Android the surface is made again at the first frame's start after the window shows: one skipped
   frame). A frame start that can't try (the window hidden, minimized or 0 x 0) starts the count again. */
#define BTBH_GPU_SWAPCHAIN_LOST_FRAME_LIMIT 60u
/* SDL 3.4.22 bump: whether SDL's Vulkan backend has a surface re-make pending for a window (its window data's
   needsSurfaceRecreate: set where vkAcquireNextImageKHR or vkQueuePresentKHR met VK_ERROR_SURFACE_LOST_KHR, cleared
   once its own re-make has worked). NONE also for a window not claimed, released, or on another backend; UNKNOWN for
   an SDL outside BTBH_GPU_SDL_WINDOW_HEAD_FIRST..LAST (the versions whose window data the renderer reads: the same
   first fields in every 3.4 tag from 3.4.2 to 3.4.22) or whose data doesn't hold what that layout must
   (btbh_gpu_window.c). btbh_gpu_surface_lost_smoke fails when the pinned SDL reads UNKNOWN: a bump past LAST must
   check SDL_gpu_vulkan.c's WindowData and move LAST. */
typedef enum BTBHGPUSDLRemake {
    BTBH_GPU_SDL_REMAKE_NONE = 0,
    BTBH_GPU_SDL_REMAKE_PENDING = 1,
    BTBH_GPU_SDL_REMAKE_UNKNOWN = 2
} BTBHGPUSDLRemake;
#define BTBH_GPU_SDL_WINDOW_HEAD_FIRST SDL_VERSIONNUM(3, 4, 2)
#define BTBH_GPU_SDL_WINDOW_HEAD_LAST SDL_VERSIONNUM(3, 4, 22)
#define BTBH_GPU_SDL_REMAKE_REASON \
    "SDL flagged the surface lost (a present or an acquire met VK_ERROR_SURFACE_LOST_KHR) and would make it again " \
    "itself"
/* The error of every present after SDL's own re-make failed (BTBHGPUWindow.sdl_surface_stale). */
#define BTBH_GPU_SDL_STALE_REASON \
    "SDL's own re-make of the window's surface failed (\"Failed to recreate Vulkan surface!\") and SDL keeps the " \
    "destroyed surface, which its next acquire would destroy again: SDL isn't asked for an image, and the window " \
    "can't present again"
BTBHGPUSDLRemake btbh_gpu_window_sdl_remake(const BTBHGPUWindow *window);
/* A surface re-make SDL has pending (btbh_gpu_window_sdl_remake PENDING, and SDL's own re-make hasn't failed on the
   window) taken by the renderer: the window's surface marked lost (BTBH_GPU_SDL_REMAKE_REASON), so that SDL isn't asked
   for an image or a swapchain until the renderer has released and claimed the window. True when the surface is lost
   (now or before); the callers that would call SDL_SetGPUSwapchainParameters keep the request for the restore then
   (set_present_mode, the HDR switch), and the frame's start (btbh_gpu_window_surface_frame_start) recovers it. */
bool btbh_gpu_window_take_sdl_remake(BTBHGPUWindow *window);
/* Whether the window can take a new surface: SDL reports it neither hidden nor minimized, and its size in pixels isn't
   0 (btbh_gpu_window.c). */
bool btbh_gpu_window_surface_showable(const BTBHGPUWindow *window);
typedef enum BTBHGPUSwapchainAcquire {
    /* SDL's image, or none (a minimized or hidden window: nothing to present, as before). */
    BTBH_GPU_SWAPCHAIN_ACQUIRED = 0,
    /* The surface is lost: no image, the frame skipped (its offscreen work submitted, nothing presented). */
    BTBH_GPU_SWAPCHAIN_SKIPPED = 1,
    /* SDL's acquire failed otherwise: SDL's error, the frame failed as before. */
    BTBH_GPU_SWAPCHAIN_FAILED = 2,
    /* The surface is still lost after BTBH_GPU_SWAPCHAIN_LOST_FRAME_LIMIT frames that tried: an error (SDL's error
       names it), the frame failed. */
    BTBH_GPU_SWAPCHAIN_LOST_FAILED = 3
} BTBHGPUSwapchainAcquire;
/* Every acquire of a window's swapchain image (btbh_gpu_canvas.c; the canvas present's and present_clear's): into
   window->pending_swapchain and pending_drawable_width/height, for window->pending_command. SDL's error is cleared
   before it (the host's comes back after a success or a skip), so only the acquire's own error is read. It clears the
   frame start's try (surface_recreate_tried), whatever it returns. A failure whose error
   names a lost surface (VK_ERROR_SURFACE_LOST_KHR from any Vulkan call, VK_ERROR_NATIVE_WINDOW_IN_USE_KHR, a surface
   that no longer presents) skips the frame, and so does every frame after it, without asking SDL, until a frame's start
   has made the surface again (btbh_gpu_window_surface_frame_start). Since the SDL 3.4.22 bump, so do (the rules at
   btbh_gpu_window_acquire_swapchain): a surface re-make SDL has pending (btbh_gpu_window_sdl_remake), before SDL is
   asked; an acquire with no image while SDL has one pending (SDL 3.4.6+'s answer to vkAcquireNextImageKHR's
   VK_ERROR_SURFACE_LOST_KHR), or, where SDL's flag can't be read, for a window that can show; and on Android a
   window SDL reports minimized or hidden, which SDL isn't asked for (the app is in the background). SDL's own failed
   re-make of a surface ("Failed to recreate Vulkan surface") isn't one: SDL destroyed that surface already and keeps
   its handle, so a release would destroy it again, and so would SDL's next acquire; it fails the frame, and every
   acquire after it fails without asking SDL (sdl_surface_stale, BTBH_GPU_SDL_STALE_REASON). The first image after a
   recovery says so with SDL_Log (logcat on Android), once a process, with the frames skipped. */
BTBHGPUSwapchainAcquire btbh_gpu_window_acquire_swapchain(BTBHGPUWindow *window);
/* At a frame's start (btbh_gpu_window_hdr_frame_start, before its HDR re-check: a present's, or a scene prewarm's;
   btbh_gpu_window.c): with the surface lost, the window shown, not minimized and not 0 x 0, and no try since the last
   acquire, makes it again: the window released from the GPU device and claimed again (a claim SDL didn't keep is
   released and blocks the tries until the window has been hidden, minimized or 0 x 0), then the present mode (chosen
   again for the host's request) and the HDR composition (RFC 0017; SDR, fallback LOST, when the new surface doesn't
   offer it) set, and the format checked against the claim's; the frames in flight are SDL's device setting, which the
   new swapchain keeps. A failure leaves the window released, counts toward the bound, and is tried at the next frame
   (after the next acquire: a present that fails before its acquire leaves the try standing). Hidden, minimized or
   0 x 0, the frame tries nothing, starts the bound's count again, and waits for the GPU (SDL cleans up after finished
   work there; the skipped frames ask it for no image). Nothing else depends on the swapchain: the renderer's targets,
   FSR 3's history and the HDR frame are its own textures. On Android the host must pump events between a skipped
   frame and its next present (see btbh_gpu_window_surface_showable). */
void btbh_gpu_window_surface_frame_start(BTBHGPUWindow *window);
/* 0.24.1, test-only (btbh_gpu_window.c), not thread-safe, not in the public header; btbh_gpu_surface_lost_smoke drives
   the recovery with them. UINT32_MAX for a count: every one until a call with 0.
   - _set_acquire_failure_test: the window's next `count` acquires that would ask SDL (none is asked while the surface
     is lost) fail without acquiring, with `error` as SDL's error (NULL or empty: none).
   - _set_surface_lost_test: the same with "vkAcquireNextImageKHR VK_ERROR_SURFACE_LOST_KHR (test)".
   - _set_surface_claim_test: the next `count` tries' claims fail ("the claim failed (test)"); with `unkept`, they
     succeed in SDL and are undone at once, as SDL 3.4.2's claim of a 0 x 0 surface returns true and keeps nothing.
   - _set_surface_hdr_refusal_test: the restore sees the window's HDR composition as not offered.
   - _set_acquire_no_image_test (SDL 3.4.22 bump): the next `count` acquires that would ask SDL return true with no
     image without asking it, after calling `sdl_state` (if not NULL) to leave SDL in the state its answer leaves:
     nothing for a hidden window or a 0 x 0 surface, the re-make flags for a surface vkAcquireNextImageKHR found lost
     (the smoke sets them in SDL's window data); with `android`, the window is read as on Android (not asked while SDL
     reports it minimized or hidden).
   - _set_sdl_data_unreadable_test (SDL 3.4.22 bump): btbh_gpu_window_sdl_remake answers UNKNOWN for the window. */
void btbh_gpu_window_set_acquire_failure_test(BTBHGPUWindow *window, uint32_t count, const char *error);
void btbh_gpu_window_set_acquire_no_image_test(
    BTBHGPUWindow *window,
    uint32_t count,
    bool android,
    void (*sdl_state)(BTBHGPUWindow *window)
);
void btbh_gpu_window_set_sdl_data_unreadable_test(BTBHGPUWindow *window, bool unreadable);
void btbh_gpu_window_set_surface_lost_test(BTBHGPUWindow *window, uint32_t count);
void btbh_gpu_window_set_surface_claim_test(BTBHGPUWindow *window, uint32_t count, bool unkept);
void btbh_gpu_window_set_surface_hdr_refusal_test(BTBHGPUWindow *window, bool refuse);
/* Keeps `path` as the reference for the HDR passes' shaders (their siblings), from a present's shader paths. */
void btbh_gpu_window_hdr_remember_shaders(BTBHGPUWindow *window, const char *path, BTBHGPUShaderFormat format);
/* After a window's scene present that succeeded (0.21.0, on the presenting thread): its post's tone mapper and white
   point, from which the HDR state's knee and shoulder in use come when they follow the tone mapper. A change refreshes
   those two fields of the state at once, with no new serial and no line (btbh_gpu_window.c). */
void btbh_gpu_window_hdr_note_tone_mapper(BTBHGPUWindow *window, const BTBHGPUScenePost *post);
/* A full-screen pass's pipeline (production_post.vert and `fragment_name`, both siblings of the shader reference) into
   target_format with one sampler and one fragment uniform block (btbh_gpu_canvas.c). NULL, with SDL's error or the
   reason in `message`, when there is no reference yet or the device refuses it. */
SDL_GPUGraphicsPipeline *btbh_gpu_window_hdr_create_pass_pipeline(
    BTBHGPUWindow *window,
    const char *fragment_name,
    SDL_GPUTextureFormat target_format,
    char *message,
    size_t message_capacity
);
/* Makes what an HDR frame's canvas present needs that doesn't depend on its batches: the frame texture at the drawable
   size, the encode pipeline, the canvas's RGBA16F pipelines (once the canvas has its shaders). For set_hdr's switch. */
void btbh_gpu_window_hdr_prewarm(BTBHGPUWindow *window);
/* Since 0.27.0 (Be The Bullet Hell v2's start: its canvas's pipelines were made by its first frame's canvas present,
   73 ms on its Adreno 650): a scene prewarm of the window (btbh_gpu_window_scene_prewarm and _prewarm_views, when it
   succeeds) also makes what the first canvas present would make that doesn't depend on its batches, when the window
   has no canvas yet and the canvas's production shaders sit beside the post fragment shader under their names
   (production_canvas.vert, production_canvas.frag, production_canvas_textured.frag, each with shader_format's
   extension; the HDR passes' shaders are found the same way): its pipelines for each blend mode, solid and textured,
   in the frame's target format; the coverage ones when the window holds a one-channel texture (an R8 font atlas); and
   the RGBA16F ones while HDR is on. Not with BTBH_GPU_SCENE_PREWARM_NO_CANVAS in the post's prewarm_flags (the scene
   prewarms don't call it then). Made through the same calls as the present's, counted as the prewarm's (its pipelines
   in prewarm_created_count: 8, and 4, 8 or 12 more). The first canvas
   present keeps them only when it is given those very paths and shader format and its target format is theirs;
   otherwise it releases them, never drawn with, and makes its own as before. A host whose canvas shaders are elsewhere
   keeps the lazy creation. Nothing it can't make changes the prewarm's result or SDL's error. */
void btbh_gpu_canvas_prewarm(
    BTBHGPUWindow *window,
    const BTBHGPUFrameContext *frame_context,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format
);
/* (Since the 0.41.0 review, btbh_gpu_window_scene_prewarm_frame_copies) The canvas's per-frame upload buffers, its
   vertex buffer and their transfer buffer, made for `vertex_count` vertices where missing or smaller, as a present of
   that many makes them (0: as they are); both NULL when the window has no canvas yet, or none made. False, with SDL's
   error, when one can't be made. (vertex_count * sizeof(BTBHGPUCanvasVertex) fits 32 bits: the caller checks.) */
bool btbh_gpu_canvas_frame_buffers(
    BTBHGPUWindow *window,
    uint32_t vertex_count,
    SDL_GPUBuffer **vertex_buffer,
    SDL_GPUTransferBuffer **transfer
);
/* Records the encode of the HDR frame `frame` into `destination` (the swapchain image, or the simulated one), both
   width x height, with the frame's latched numbers (btbh_gpu_canvas.c). False when it can't: no shader reference yet,
   or the pipeline could not be made (then remembered: hdr_encode_failed, never retried until a set_hdr switch). */
bool btbh_gpu_window_hdr_record_encode(
    BTBHGPUWindow *window,
    SDL_GPUCommandBuffer *command,
    SDL_GPUTexture *frame,
    SDL_GPUTexture *destination,
    SDL_GPUTextureFormat destination_format,
    uint32_t width,
    uint32_t height
);
/* BTBH_GPU_HDR_SIMULATE's encoded output, read back for the tests: width x height pixels of `bytes_per_pixel` (4 for
   HDR10's RGB10A2, 8 for scRGB's RGBA16F), rows packed (btbh_gpu_canvas.c). */
BTBHGPUResult btbh_gpu_window_readback_hdr_output(
    BTBHGPUWindow *window,
    void *pixels,
    uint32_t byte_capacity,
    uint32_t *width,
    uint32_t *height,
    uint32_t *bytes_per_pixel
);
void btbh_gpu_window_release_hdr(BTBHGPUWindow *window);
/* (btbh_gpu_animation_library_skin_joint_count is public since 0.30.0: btbh_gpu.h.) */
bool btbh_gpu_animation_library_sample_skin(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index,
    float time,
    uint32_t skin_index,
    float *matrices,
    uint32_t matrix_capacity
);
/* (btbh_gpu_animation_pose_sample_skin and btbh_gpu_animation_pose_sample_local_transforms are public since 0.31.0,
   the same functions, their result a uint8_t where it was a bool: btbh_gpu.h.) */
uint32_t btbh_gpu_animation_pose_skin_joint_count(
    const BTBHGPUAnimationPose *pose,
    uint32_t skin_index
);
/* The bytes the library's decoded arrays hold (since 0.16.0): key times, values, tracks, skins' joints and inverse
   bind matrices, the nodes' rest transforms. */
size_t btbh_gpu_animation_library_decoded_bytes(
    const BTBHGPUAnimationLibrary *library
);
/* For the tests (since 0.16.0): channel `channel_index` of clip `animation_index` at `time` into `value`, from the
   decoded arrays, as sampling a skin computes it before normalising a rotation; the floats a key's value doesn't
   write keep what `value` held. False when sampling skips the channel (no target node, a path other than
   translation, rotation and scale) or the clip can't be sampled. */
bool btbh_gpu_animation_library_sample_channel(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index,
    uint32_t channel_index,
    float time,
    float value[4]
);

/* The skin palettes kept across presents (since 0.16.0, btbh_gpu_model.c; BTBHGPUWindow.bone_palette_cache). A
   palette is sampled once and copied while its key comes back: a library's (by its serial, unique for the process's
   life), clip and time bits, or a blended pose's serial (new whenever its samples change); and the skin and its joint
   count. A pose of one sample takes its library's, clip's and time's key (its weight over itself is 1, so its palette
   is the library's to the bit). The cache counts uses: the window's frames (each one it finishes, its scenes rendered
   into targets in it), and one every 16 scenes rendered without a frame. A palette unused for
   BTBH_GPU_BONE_PALETTE_MAX_AGE uses goes, also while nothing skinned is drawn (a menu); once every palette is gone, so
   is the cache. Every block counts against BTBH_GPU_BONE_PALETTE_BUDGET matrices, a hard
   cap: the kept palettes' and the spare blocks' (evicted palettes' blocks, kept for palettes of their size, about as
   many as the last use stored). Past it the spares go first, then the palettes unused the longest; a palette that
   doesn't fit beside the current use's isn't kept, and nothing more is until the next use. */
#define BTBH_GPU_BONE_PALETTE_MAX_AGE 8u
#define BTBH_GPU_BONE_PALETTE_BUDGET 32768u
typedef struct BTBHGPUBonePaletteKey {
    uint64_t serial;
    /* UINT32_MAX for a blended pose. */
    uint32_t animation_index;
    uint32_t time_bits;
    uint32_t skin_index;
    uint32_t joint_count;
} BTBHGPUBonePaletteKey;
/* The key of a geometry's palette (`pose` when set, else `library` at the clip and time); false when it has none (a
   pose without samples). */
bool btbh_gpu_bone_palette_key(
    const BTBHGPUAnimationLibrary *library,
    const BTBHGPUAnimationPose *pose,
    uint32_t animation_index,
    float animation_time,
    uint32_t skin_index,
    uint32_t joint_count,
    BTBHGPUBonePaletteKey *key
);
/* Begins a use when the window finishes a frame (`frame`; btbh_gpu_window_finish_pending_frame and
   btbh_gpu_window_copy_pending_scene_texture, with `skinned` false), or a scene (btbh_gpu_scene_prepare_bones,
   `skinned` when it samples a skin; a new use after BTBH_GPU_BONE_PALETTE_SCENES_PER_USE scenes without a frame).
   Makes the cache in *slot for the first skinned scene; a new use drops the palettes unused too long. Without
   `skinned` it only ages the cache (nothing when there is none), frees it once it is empty, and returns NULL, as it
   does when the cache can't be made. */
#define BTBH_GPU_BONE_PALETTE_SCENES_PER_USE 16u
BTBHGPUBonePaletteCache *btbh_gpu_bone_palette_cache_begin(
    BTBHGPUBonePaletteCache **slot,
    bool frame,
    bool skinned
);
/* The palette kept under `key` (key->joint_count matrices), marked used; NULL when there is none. */
const float *btbh_gpu_bone_palette_cache_find(
    BTBHGPUBonePaletteCache *cache,
    const BTBHGPUBonePaletteKey *key
);
/* Keeps a copy of `matrices` (key->joint_count of them) under `key`, unless it is kept already or doesn't fit. */
void btbh_gpu_bone_palette_cache_store(
    BTBHGPUBonePaletteCache *cache,
    const BTBHGPUBonePaletteKey *key,
    const float *matrices
);
/* The store of btbh_gpu_window_animation_pose_kept_palette (since the 0.42.0 review): keeps a copy as
   btbh_gpu_bone_palette_cache_store does, but only in a spare block of its size or in matrices the budget has left. It
   frees no spare, evicts no palette and never marks the use full (it keeps nothing in a use a scene marked full), so a
   read can't push out a palette the next scene would copy or stop that scene's stores. True when it kept the copy. */
bool btbh_gpu_bone_palette_cache_store_if_room(
    BTBHGPUBonePaletteCache *cache,
    const BTBHGPUBonePaletteKey *key,
    const float *matrices
);
/* The palettes kept and their matrices, the matrices every block holds (the palettes' and the spare blocks': never
   more than BTBH_GPU_BONE_PALETTE_BUDGET), and every byte the cache holds (its slots, spare list and blocks). */
void btbh_gpu_bone_palette_cache_read(
    const BTBHGPUBonePaletteCache *cache,
    uint32_t *palette_count,
    size_t *matrix_count,
    size_t *block_matrix_count,
    size_t *bytes
);
void btbh_gpu_bone_palette_cache_destroy(BTBHGPUBonePaletteCache *cache);
bool btbh_gpu_model_compose_orm_rgba8(
    const uint8_t *occlusion_pixels,
    uint32_t occlusion_width,
    uint32_t occlusion_height,
    const uint8_t *metallic_roughness_pixels,
    uint32_t metallic_roughness_width,
    uint32_t metallic_roughness_height,
    uint8_t **composed_pixels,
    uint32_t *composed_width,
    uint32_t *composed_height
);
bool btbh_gpu_texture_decode_memory_rgba8(
    const uint8_t *encoded,
    size_t encoded_size,
    uint8_t **pixels,
    uint32_t *width,
    uint32_t *height
);
BTBHGPUTexture *btbh_gpu_window_texture_create_rgba8(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
);
/* One channel, width x height bytes (R8_UNORM): a font atlas baked with
   BTBH_GPU_FONT_FLAG_R8_ATLAS, which the canvas draws as coverage. */
BTBHGPUTexture *btbh_gpu_window_texture_create_r8(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
);
BTBHGPUTexture *btbh_gpu_window_texture_create_rgba8_mipmapped(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
);
/* (Since 0.40.0's review) The textures the renderer makes for itself from pixels: a font's atlas, a scene's fallback
   textures, FX grey ramp and SMAA lookup tables. Each is btbh_gpu_window_texture_create_rgba8, _r8 or
   btbh_gpu_window_texture_array_create_rgba8_ex, and its load-log line says origin=renderer (a host's: origin=host),
   so a reader of the log can't take it for a host's map. */
BTBHGPUTexture *btbh_gpu_renderer_texture_create_rgba8(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
);
BTBHGPUTexture *btbh_gpu_renderer_texture_create_r8(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
);
BTBHGPUTexture *btbh_gpu_renderer_texture_array_create_rgba8(
    BTBHGPUWindow *window,
    const uint8_t *const *layer_pixels,
    uint32_t width,
    uint32_t height,
    uint32_t layer_count,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureColorSpace color_space,
    BTBHGPUTextureReport *report
);
BTBHGPUTexture *btbh_gpu_window_texture_load_memory(
    BTBHGPUWindow *window,
    const uint8_t *encoded,
    size_t encoded_size,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
);
BTBHGPUTexture *btbh_gpu_window_texture_load_memory_format(
    BTBHGPUWindow *window,
    const uint8_t *encoded,
    size_t encoded_size,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    SDL_GPUTextureFormat format,
    BTBHGPUTextureReport *report
);
BTBHGPUTexture *btbh_gpu_window_texture_load_format(
    BTBHGPUWindow *window,
    const char *path,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    SDL_GPUTextureFormat format,
    BTBHGPUTextureReport *report
);
BTBHGPUTexture *btbh_gpu_window_texture_create_empty(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    SDL_GPUTextureFormat format,
    SDL_GPUTextureUsageFlags usage,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
);

/* Whether a texture is a 2D array (btbh_gpu_window_texture_array_*): a 2D slot refuses one (RFC 0009). */
static inline bool btbh_gpu_texture_is_array(const BTBHGPUTexture *texture) {
    return texture != NULL && texture->layer_count != 0u;
}

/* Whether a texture is a heightfield (btbh_gpu_window_heightfield_create): only a height lift takes one (RFC 0012). */
static inline bool btbh_gpu_texture_is_heightfield(const BTBHGPUTexture *texture) {
    return texture != NULL && texture->heights != NULL;
}

/* Every shader and pipeline the renderer makes goes through these three (since 0.7.0): they count what was made
   and the time it took, process-wide, so a test can tell whether a present made any (the prewarm smoke) and a
   measurement can tell how much of a frame went into making them. Call them through the macros below.
   `path` is the shader file (NULL when unknown) and `load_started_ticks` when reading it began (0: not timed), for
   the lazy creation log; `function` is the caller's (__func__). */
typedef struct BTBHGPUCreationStats {
    uint64_t shaders;
    uint64_t graphics_pipelines;
    uint64_t compute_pipelines;
    uint64_t nanoseconds;
} BTBHGPUCreationStats;
SDL_GPUShader *btbh_gpu_create_shader_from(
    SDL_GPUDevice *device,
    const SDL_GPUShaderCreateInfo *info,
    const char *path,
    uint64_t load_started_ticks,
    const char *function
);
SDL_GPUGraphicsPipeline *btbh_gpu_create_graphics_pipeline_at(
    SDL_GPUDevice *device,
    const SDL_GPUGraphicsPipelineCreateInfo *info,
    const char *function
);
SDL_GPUComputePipeline *btbh_gpu_create_compute_pipeline_from(
    SDL_GPUDevice *device,
    const SDL_GPUComputePipelineCreateInfo *info,
    const char *path,
    uint64_t load_started_ticks,
    const char *function
);
void btbh_gpu_creation_stats(BTBHGPUCreationStats *stats);

/* ---- The Vulkan pipeline cache (since 0.27.0, btbh_gpu_pipeline_cache.c; btbh_gpu.h's BTBHGPUDeviceOptions) ----
   Every pipeline is made through btbh_gpu_create_graphics_pipeline_at and _compute_pipeline_from, with the device's
   VkPipelineCache inside the patched SDL (patches/sdl-vk-pipeline-cache.patch); the renderer only loads its file
   before the first pipeline and saves it after. */
typedef struct BTBHGPUPipelineCache BTBHGPUPipelineCache;
/* Before SDL_CreateGPUDeviceWithProperties: the file (BTBH_GPU_PIPELINE_CACHE over `host_path`) and, for a Vulkan
   device, the patched SDL's creation property that makes its cache (an unpatched SDL ignores it). NULL when no file is
   named (nothing set: the device is made as before 0.27.0); else the state the device keeps, an OFF or UNAVAILABLE one
   too (for the status and its line). */
BTBHGPUPipelineCache *btbh_gpu_pipeline_cache_prepare(
    SDL_PropertiesID properties,
    BTBHGPUBackendRequest backend,
    const char *host_path
);
/* After the device was made and validated (before any pipeline): finds the patch's hook, reads the device's header
   from its empty cache, checks the file against it and hands its data over; logs the line. */
void btbh_gpu_pipeline_cache_open(BTBHGPUPipelineCache *cache, SDL_GPUDevice *gpu);
/* The outermost scene prewarm's end (btbh_gpu_prewarm_count_end) on `device`, which made `pipelines_made`. */
void btbh_gpu_pipeline_cache_prewarm_end(BTBHGPUDevice *device, uint32_t pipelines_made);
/* btbh_gpu_device_shutdown, before SDL_DestroyGPUDevice (or a failed creation): saves when pipelines were made since
   the last load or save, then frees it. NULL does nothing. */
void btbh_gpu_pipeline_cache_close(BTBHGPUPipelineCache *cache);
/* The file header's hash of the driver's data (64-bit words, FNV-1a's prime, an xorshift a word; tests make files
   with it). */
uint64_t btbh_gpu_pipeline_cache_hash(const void *bytes, size_t size);
/* The patch's get_data (vkGetPipelineCacheData: data NULL, the size into *size; else up to *size bytes, *size set to
   what was written; false on a failure, VK_INCOMPLETE included). */
typedef bool (SDLCALL *BTBHGPUPipelineCacheGetData)(SDL_GPUDevice *device, void *data, size_t *size);
/* Test-only (btbh_gpu_pipeline_cache_smoke): `get_data` in place of the patch's for the device's saves and size
   checks (NULL puts the patch's back); *original, when given, gets the patch's. False without a usable cache. */
bool btbh_gpu_pipeline_cache_test_get_data(
    BTBHGPUDevice *device,
    BTBHGPUPipelineCacheGetData get_data,
    BTBHGPUPipelineCacheGetData *original
);
/* A clock in SDL_GetTicksNS's nanoseconds. */
typedef uint64_t (SDLCALL *BTBHGPUPipelineCacheClock)(void);
/* Test-only (btbh_gpu_pipeline_cache_smoke): `clock` in place of SDL_GetTicksNS for the device's 2 s (the prewarms'
   save throttle and size look: the times of the last save and look, and a prewarm's now), so a loaded machine can't
   open a window a test means shut; NULL puts SDL_GetTicksNS back. Times taken before are kept: a clock that starts
   below them is the test's mistake. Durations stay on SDL_GetTicksNS. False without a usable cache. */
bool btbh_gpu_pipeline_cache_test_clock(BTBHGPUDevice *device, BTBHGPUPipelineCacheClock clock);
/* The file's layout (btbh_gpu.h): its header's bytes, the format's version. */
#define BTBH_GPU_PIPELINE_CACHE_HEADER_BYTES 48u
#define BTBH_GPU_PIPELINE_CACHE_FORMAT 2u
/* Saves after prewarms: at most every 2 s while they keep making pipelines (Round 10's throttle). */
#define BTBH_GPU_PIPELINE_CACHE_SAVE_INTERVAL_NS 2000000000ull
#define btbh_gpu_create_shader(device, info) \
    btbh_gpu_create_shader_from((device), (info), NULL, 0u, __func__)
#define btbh_gpu_create_graphics_pipeline(device, info) \
    btbh_gpu_create_graphics_pipeline_at((device), (info), __func__)
#define btbh_gpu_create_compute_pipeline(device, info) \
    btbh_gpu_create_compute_pipeline_from((device), (info), NULL, 0u, __func__)

/* The lazy creation log (since 0.11.0, btbh_gpu_window_lazy_creation_report; btbh_gpu_device.c). A present, a render
   to a target and a canvas present run inside a scope (btbh_gpu_lazy_creation_begin / _end). While the window's log
   is on (or BTBH_GPU_LOG_LAZY_CREATION=1), what the scope's thread makes in it is recorded: the shaders and pipelines
   through the functions above, and SDL's textures, samplers, buffers and transfer buffers through the macros below,
   which every file that includes this header calls in place of SDL's (the caller's __func__ names where). Off, a
   scope costs a flag test and the wrappers one atomic load more than SDL's own call. */
typedef struct BTBHGPULazyCreationScope {
    BTBHGPUWindow *window;   /* the window this scope records, NULL when it records nothing */
    BTBHGPUWindow *previous_window;
    SDL_ThreadID previous_thread;
    uint8_t previous_call;
    bool previous_in_prewarm_step;
} BTBHGPULazyCreationScope;
/* The timed SDL calls (BTBH_GPU_LAZY_CREATION_SLOW_CALL): recorded when one takes 1 ms or more over its usual time. */
typedef enum BTBHGPULazyTimedCall {
    BTBH_GPU_LAZY_CALL_SCENE_COMMAND_BUFFER = 0,
    BTBH_GPU_LAZY_CALL_SCENE_UPLOAD_MAP,
    BTBH_GPU_LAZY_CALL_TARGET_SUBMIT,
    BTBH_GPU_LAZY_CALL_CANVAS_COMMAND_BUFFER,
    BTBH_GPU_LAZY_CALL_SWAPCHAIN_ACQUIRE,
    BTBH_GPU_LAZY_CALL_CANVAS_UPLOAD_MAP,
    BTBH_GPU_LAZY_CALL_FRAME_SUBMIT,
    /* RFC 0017: SDL_SetGPUSwapchainParameters for an HDR switch (it waits for the GPU). */
    BTBH_GPU_LAZY_CALL_HDR_SWITCH,
    /* 0.24.1: a lost surface made again at a frame's start (the release's GPU wait, a surface, the swapchains). */
    BTBH_GPU_LAZY_CALL_SURFACE_RECREATE,
    BTBH_GPU_LAZY_CALL_COUNT
} BTBHGPULazyTimedCall;
void btbh_gpu_lazy_creation_begin(
    BTBHGPUWindow *window,
    uint8_t call,
    BTBHGPULazyCreationScope *scope
);
void btbh_gpu_lazy_creation_end(const BTBHGPULazyCreationScope *scope);
/* Brackets a step the present shares with the prewarm (btbh_gpu_scene_prepare_frame, _ensure_model_pipelines,
   _ensure_frame_targets): what is made inside is marked prewarm_covers. */
void btbh_gpu_lazy_creation_prewarm_step(bool entering);
/* SDL_GetTicksNS() while this thread's scope records, else 0: the start of a timed call. */
uint64_t btbh_gpu_lazy_creation_clock(void);
/* Ends a timed call started with btbh_gpu_lazy_creation_clock (nothing when started_ticks is 0). */
void btbh_gpu_lazy_creation_call_timed(BTBHGPULazyTimedCall call, uint64_t started_ticks);
/* Frees the window's log (btbh_gpu_window_destroy). */
void btbh_gpu_lazy_creation_release(BTBHGPUWindow *window);
/* The prewarm's count (0.19.1, BTBHGPUSceneReport.prewarm_created_count; btbh_gpu_device.c): what the wrappers above
   and below make on this thread between btbh_gpu_prewarm_count_begin and _end, by kind. Per thread (a C11
   thread-local), so loading on another thread doesn't count; nested scopes add into the outer one. With
   BTBH_GPU_LOG_LAZY_CREATION=1 each creation is printed as it is made ("BTBH_GPU_PREWARM_MADE", named as the lazy
   creation log names it, never kept in a window's log) and _end prints the counts ("BTBH_GPU_PREWARM"). Off, a
   creation costs one atomic load more. */
typedef struct BTBHGPUPrewarmCount {
    uint32_t shaders;
    uint32_t graphics_pipelines;
    uint32_t compute_pipelines;
    uint32_t samplers;
    uint32_t textures;
    uint32_t buffers;
    uint32_t transfer_buffers;
} BTBHGPUPrewarmCount;
typedef struct BTBHGPUPrewarmCountScope {
    BTBHGPUPrewarmCount count;
    BTBHGPUWindow *window;
    struct BTBHGPUPrewarmCountScope *previous;
    uint64_t started_ticks;
    bool listing;
    bool active;
} BTBHGPUPrewarmCountScope;
void btbh_gpu_prewarm_count_begin(BTBHGPUWindow *window, BTBHGPUPrewarmCountScope *scope);
/* Ends the scope begun on this thread; returns the GPU objects it made that a frame would keep: graphics and compute
   pipelines, samplers, textures and buffers (not shaders, released after their pipelines, nor upload buffers). `call`
   names the prewarm in the line. */
uint32_t btbh_gpu_prewarm_count_end(BTBHGPUPrewarmCountScope *scope, const char *call);
/* For measurements (the stage bench): a timed call is recorded when it takes `nanoseconds` over its usual time
   (default 1 ms); 0 records every timed call. */
void btbh_gpu_lazy_creation_set_call_threshold(uint64_t nanoseconds);
/* Test-only (btbh_gpu_lazy_creation_smoke): with `path`, names the handle `shader` by its file in the lazy log's shader
   table, as making a shader does while a scope records; then returns the name the table gives the handle ("?" when it
   has none). The handles may be made up: they stay in the table until a scope's end clears it. */
const char *btbh_gpu_lazy_creation_test_shader_name(const void *shader, const char *path);
SDL_GPUTexture *btbh_gpu_create_texture_at(
    SDL_GPUDevice *device,
    const SDL_GPUTextureCreateInfo *info,
    const char *function
);
SDL_GPUSampler *btbh_gpu_create_sampler_at(
    SDL_GPUDevice *device,
    const SDL_GPUSamplerCreateInfo *info,
    const char *function
);
SDL_GPUBuffer *btbh_gpu_create_buffer_at(
    SDL_GPUDevice *device,
    const SDL_GPUBufferCreateInfo *info,
    const char *function
);
SDL_GPUTransferBuffer *btbh_gpu_create_transfer_buffer_at(
    SDL_GPUDevice *device,
    const SDL_GPUTransferBufferCreateInfo *info,
    const char *function
);
/* (Since 0.41.0, the named allocations above) SDL's calls that may make another copy of a resource a submitted frame
   still uses (SDL's cycling): watched at BTBH_GPU_LOG_LOADS=2 when they ask to cycle, else SDL's calls as they are.
   The macros below route the core's calls here. */
SDL_GPURenderPass *btbh_gpu_begin_render_pass_at(
    SDL_GPUCommandBuffer *command,
    const SDL_GPUColorTargetInfo *color_targets,
    Uint32 color_target_count,
    const SDL_GPUDepthStencilTargetInfo *depth_target,
    const char *function
);
SDL_GPUComputePass *btbh_gpu_begin_compute_pass_at(
    SDL_GPUCommandBuffer *command,
    const SDL_GPUStorageTextureReadWriteBinding *textures,
    Uint32 texture_count,
    const SDL_GPUStorageBufferReadWriteBinding *buffers,
    Uint32 buffer_count,
    const char *function
);
void *btbh_gpu_map_transfer_buffer_at(
    SDL_GPUDevice *device,
    SDL_GPUTransferBuffer *transfer,
    bool cycle,
    const char *function
);
void btbh_gpu_upload_to_buffer_at(
    SDL_GPUCopyPass *copy,
    const SDL_GPUTransferBufferLocation *source,
    const SDL_GPUBufferRegion *destination,
    bool cycle,
    const char *function
);
void btbh_gpu_upload_to_texture_at(
    SDL_GPUCopyPass *copy,
    const SDL_GPUTextureTransferInfo *source,
    const SDL_GPUTextureRegion *destination,
    bool cycle,
    const char *function
);
/* Upload staging (since 0.11.0, btbh_gpu_device_set_upload_staging_budget): the uploads of textures
   (btbh_gpu_texture.c), of the geometry arena (models, shared custom meshes), of custom meshes with buffers of their
   own and of instance buffers take `size` bytes of a transfer buffer at *offset with btbh_gpu_staging_acquire (mapped
   without cycling: write at the mapped pointer plus *offset, and copy from *offset), submit their command buffer with
   btbh_gpu_staging_submit (which hands the range back) and hand it back unused with btbh_gpu_staging_abandon. With a
   budget, the range is part of a transfer buffer the pool keeps, which starts again once the GPU has finished the
   uploads that read it (fences, never waited for); without one (the default), each upload makes its own buffer
   (*offset 0) and releases it, as before. The _into forms take the command buffer an upload is recorded into
   instead (a frame waiting for the canvas, which someone else submits; NULL for one of its own): such an upload
   always makes its own buffer, released once recorded, since the pool never sees that submission's fence. The
   window's upload queue copies from the scene's own transfer buffer and takes nothing from the pool. */
SDL_GPUTransferBuffer *btbh_gpu_staging_acquire(SDL_GPUDevice *device, uint32_t size, uint32_t *offset);
SDL_GPUTransferBuffer *btbh_gpu_staging_acquire_into(
    SDL_GPUDevice *device,
    SDL_GPUCommandBuffer *into,
    uint32_t size,
    uint32_t *offset
);
bool btbh_gpu_staging_submit(SDL_GPUDevice *device, SDL_GPUCommandBuffer *command, SDL_GPUTransferBuffer *transfer);
/* Submits `command` (unless `into` is set: then only releases the buffers) and hands back up to 4 transfer buffers,
   NULL ones skipped. */
bool btbh_gpu_staging_submit_into(
    SDL_GPUDevice *device,
    SDL_GPUCommandBuffer *command,
    SDL_GPUCommandBuffer *into,
    SDL_GPUTransferBuffer *const *transfers,
    uint32_t transfer_count
);
void btbh_gpu_staging_abandon(SDL_GPUDevice *device, SDL_GPUTransferBuffer *transfer);
/* Releases the pool (btbh_gpu_device_shutdown, before the device goes). */
void btbh_gpu_staging_release_device(SDL_GPUDevice *device);
/* (Since 0.42.0, BTBHGPUStagingStats.dropped_unpresented_bytes) A frame that presents (btbh_gpu_canvas.c's
   btbh_gpu_window_finish_pending_frame, a swapchain image acquired) takes the pool's mark before its submit, and notes
   it once the submit has returned true: on Vulkan SDL frees what the pool dropped in such submits. Not pooled: `device`
   doesn't have the pool, or the mark found the pool's lock taken; the note then does nothing. Each tries the pool's
   lock once and skips when it is taken (the 0.42.0 review: another thread's upload holds it while it makes a chunk), so
   a frame never waits for it: the frame doesn't count, and the estimate only stays higher. */
typedef struct BTBHGPUStagingPresentMark {
    bool pooled;
    uint64_t dropped_bytes;
    uint64_t presented_bytes;
} BTBHGPUStagingPresentMark;
BTBHGPUStagingPresentMark btbh_gpu_staging_present_mark(SDL_GPUDevice *device);
void btbh_gpu_staging_note_presented(SDL_GPUDevice *device, const BTBHGPUStagingPresentMark *mark);
/* Upload batching (since 0.26.1, btbh_gpu_device.c; Be The Bullet Hell v2's Android start). The uploads a load makes
   (the geometry arena's copies, the textures made from pixels or files, the custom meshes with buffers of their own)
   are recorded into one command buffer per device, the "batch", in one copy pass, instead of a command buffer each:
   on the Adreno 650 each command buffer's acquire and begin allocates GPU memory through the kernel, about 5.6 ms an
   upload. The batch belongs to the thread that made the device (SDL: a command buffer is used and submitted only on
   the thread that acquired it); uploads on other threads submit their own command buffer, as before. The batch is
   submitted (a "flush"):
   - at BTBH_GPU_UPLOAD_BATCH_COPIES ranges, or at its staging caps, after the upload that reached one or before one
     that would pass it: the pool's bytes lent to its uploads at half the budget, or the pool's slots whose chunks
     hold its ranges at half the 16 (each such chunk pinned whole until the batch's fence), and its uploads' buffers
     of their own at half the budget (with no pool, BTBH_GPU_DEFAULT_UPLOAD_STAGING_BUDGET's bytes). (The 0.26.1
     reviews: counting staged bytes alone let chunks' unused tails pin every slot; counting chunks' capacity made one
     chunk of half the budget, a big texture's, submit every batch that took a small range from it.)
   - on its thread, when btbh_gpu_staging_acquire finds the pool busy while the batch holds chunks of it. On that
     thread every busy acquire, with or without an open batch, then tries the pool again, making room from chunks
     nothing is lent from (idle ones too small first, else ones the GPU may still read: SDL frees them after), so no
     upload of that thread, a streaming update's included, takes a buffer of its own while a chunk can be freed;
   - on its thread, before any other command buffer the core acquires and before any other submit (the macros below),
     before a read-back, at a frame's start (btbh_gpu_window_hdr_frame_start, where every present starts), before a
     wait for the GPU (SDL_WaitForGPUIdle, below; the scene prewarm's settling wait);
   - at the device's shutdown (from any thread: the device is going).
   So every later command buffer of the device's thread runs after the batch, as each upload's own did. A batched
   upload's success means its copy is recorded; it is submitted at the next flush. The pool's ranges recorded into it
   stay lent until it is submitted, then are read by its fence (btbh_gpu_staging_submit_into's rules); upload buffers
   of their own are released once recorded (SDL frees them after the batch has run).
   Every batch whose submit fails is logged (SDL_Log: its uploads, their copy ranges and SDL's error), and the next
   upload that would join a batch on that device fails with its message (its caller returns the usual failure);
   later ones batch again.
   BTBH_GPU_UPLOAD_BATCH=0, read when a device is made, turns it off for that device: 0.26.0's command buffer an
   upload. BTBH_GPU_LOG_UPLOADS=1 prints the counts below (a "BTBH_GPU_UPLOADS" line) at the first frame's start after
   a load's uploads, and at the device's shutdown. */
#define BTBH_GPU_UPLOAD_BATCH_COPIES 512u
typedef enum BTBHGPUUploadKind {
    BTBH_GPU_UPLOAD_KIND_ARENA = 0,       /* btbh_gpu_geometry_copy: a model's primitive, a shared mesh (batched) */
    BTBH_GPU_UPLOAD_KIND_TEXTURE,         /* a texture made from pixels or a file, an array, a heightfield, and since
                                             0.40.0 an update with BTBH_GPU_TEXTURE_UPDATE_BATCHED (batched) */
    BTBH_GPU_UPLOAD_KIND_CUSTOM_MESH,     /* a custom mesh's own buffers: made (batched), updated (not) */
    BTBH_GPU_UPLOAD_KIND_INSTANCE_BUFFER, /* an instance buffer's upload with a submission of its own (not batched) */
    BTBH_GPU_UPLOAD_KIND_OTHER,           /* texture updates without BTBH_GPU_TEXTURE_UPDATE_BATCHED, the BRDF table,
                                             the SDF terrain's mask (not batched) */
    BTBH_GPU_UPLOAD_KIND_COUNT
} BTBHGPUUploadKind;
typedef enum BTBHGPUUploadFlush {
    BTBH_GPU_UPLOAD_FLUSH_COUNT = 0,      /* BTBH_GPU_UPLOAD_BATCH_COPIES ranges */
    BTBH_GPU_UPLOAD_FLUSH_BYTES,          /* the staging caps */
    BTBH_GPU_UPLOAD_FLUSH_ACQUIRE,        /* before another command buffer */
    BTBH_GPU_UPLOAD_FLUSH_SUBMIT,         /* before another submit */
    BTBH_GPU_UPLOAD_FLUSH_READBACK,       /* before a read-back */
    BTBH_GPU_UPLOAD_FLUSH_FRAME,          /* at a frame's start */
    BTBH_GPU_UPLOAD_FLUSH_WAIT,           /* before a wait for the GPU */
    BTBH_GPU_UPLOAD_FLUSH_RELEASE,        /* at the device's shutdown */
    BTBH_GPU_UPLOAD_FLUSH_POOL,           /* the pool busy while the batch holds chunks of it */
    BTBH_GPU_UPLOAD_FLUSH_REASON_COUNT
} BTBHGPUUploadFlush;
/* The process's counts since it started (every device). */
typedef struct BTBHGPUUploadStats {
    uint64_t uploads[BTBH_GPU_UPLOAD_KIND_COUNT];     /* uploads made (recorded) */
    uint64_t own_submits[BTBH_GPU_UPLOAD_KIND_COUNT]; /* of those, each submitted in a command buffer of its own */
    uint64_t batches;                                 /* batches submitted, or failed */
    uint64_t flushes[BTBH_GPU_UPLOAD_FLUSH_REASON_COUNT];
    uint64_t failed_batches;
    uint64_t lost_uploads;                            /* uploads in the failed batches */
    uint64_t submits;                                 /* every command buffer the core submitted, the batches too */
    uint64_t pool_fallbacks;                          /* uploads the busy pool gave a buffer of their own */
    uint64_t pool_fallbacks_batch_open;               /* of those, while the thread's batch was open */
    uint32_t largest_batch;                           /* ranges */
    uint32_t largest_batch_chunks;                    /* the pool's chunks a batch held at most */
} BTBHGPUUploadStats;
typedef enum BTBHGPUUploadBatchUse {
    BTBH_GPU_UPLOAD_OWN = 0,     /* not batched: acquire, record and submit a command buffer of its own (0.26.0's) */
    BTBH_GPU_UPLOAD_BATCHED,     /* record into the copy pass given, then btbh_gpu_upload_batch_add */
    BTBH_GPU_UPLOAD_BATCH_FAILED /* fail the upload (hand its staging back): SDL's error says why */
} BTBHGPUUploadBatchUse;
/* btbh_gpu_device_create (the calling thread batches) and btbh_gpu_device_shutdown (submits an open batch, frees the
   device's slot; prints the counts line with BTBH_GPU_LOG_UPLOADS=1). */
void btbh_gpu_upload_batch_start(SDL_GPUDevice *device);
void btbh_gpu_upload_batch_stop(SDL_GPUDevice *device);
/* Before recording an upload whose staging ranges (`transfers`, NULL ones skipped; `staged_bytes` in all) are already
   written: whether to batch it, and then the batch's copy pass (opened as needed; flushed first when the upload's
   chunks or buffers would pass the caps). */
BTBHGPUUploadBatchUse btbh_gpu_upload_batch_begin(
    SDL_GPUDevice *device,
    SDL_GPUTransferBuffer *const *transfers,
    uint32_t transfer_count,
    uint32_t staged_bytes,
    SDL_GPUCopyPass **copy
);
/* The batch's command buffer with its copy pass ended, for blits after an upload (a texture's mips); the next upload
   opens a new pass. Only between btbh_gpu_upload_batch_begin's BTBH_GPU_UPLOAD_BATCHED and _add. */
SDL_GPUCommandBuffer *btbh_gpu_upload_batch_blit_command(SDL_GPUDevice *device);
/* Hands the recorded upload's transfer buffers (NULL ones skipped) to the batch and counts it; flushes at the caps. */
void btbh_gpu_upload_batch_add(
    SDL_GPUDevice *device,
    BTBHGPUUploadKind kind,
    SDL_GPUTransferBuffer *const *transfers,
    uint32_t transfer_count,
    uint32_t staged_bytes
);
/* Submits the calling thread's open batch of `device` (NULL: of every device), if any. */
void btbh_gpu_upload_batch_flush(SDL_GPUDevice *device, BTBHGPUUploadFlush reason);
/* A frame's start: the flush, then the counts line after a load (BTBH_GPU_LOG_UPLOADS=1). */
void btbh_gpu_upload_batch_frame_start(SDL_GPUDevice *device);
/* Counts an upload submitted in a command buffer of its own. */
void btbh_gpu_upload_count_own(BTBHGPUUploadKind kind);
void btbh_gpu_upload_stats(BTBHGPUUploadStats *stats);
/* Test-only (btbh_gpu_load_reserves_smoke, since the 0.41.0 review): the ranges lent from reserved chunks so far. */
uint64_t btbh_gpu_staging_test_reserved_lends(void);
/* Test-only (btbh_gpu_font_smoke, since 0.41.0's second review): false turns btbh_gpu_window_font_load's retry with a
   bigger atlas off (0.40.0's single try); true (the default) back on. */
void btbh_gpu_font_test_set_atlas_retry(bool on);
/* Test-only (btbh_gpu_upload_batch_smoke): whether the calling thread has an open batch on `device`; and the next
   batch's flush on `device` cancels its command buffer instead of submitting it, as a failed submit. */
bool btbh_gpu_upload_batch_test_open(SDL_GPUDevice *device);
void btbh_gpu_upload_batch_test_fail_next_submit(SDL_GPUDevice *device);
/* SDL_AcquireGPUCommandBuffer and SDL_WaitForGPUIdle in the core (the macros below): the calling thread's batch is
   submitted first. */
SDL_GPUCommandBuffer *btbh_gpu_acquire_command_buffer(SDL_GPUDevice *device);
bool btbh_gpu_wait_for_idle(SDL_GPUDevice *device);
/* The command buffers the core submitted since the last frame that presented (since 0.13.0, btbh_gpu_device.c): every
   SDL_SubmitGPUCommandBuffer and SDL_SubmitGPUCommandBufferAndAcquireFence in the core counts (the macros below), and
   btbh_gpu_note_command_buffers_settled (SDL took back what finished command buffers held: the canvas's submit of a
   frame with a swapchain image, or a wait for idle) starts it again from 0.
   btbh_gpu_window_scene_prewarm reads it. Since 0.26.1 they also submit the calling thread's upload batch first (above),
   whose own submits count too. */
bool btbh_gpu_submit_counted(SDL_GPUCommandBuffer *command);
SDL_GPUFence *btbh_gpu_submit_counted_and_acquire_fence(SDL_GPUCommandBuffer *command);
void btbh_gpu_note_command_buffers_settled(void);
uint32_t btbh_gpu_unpresented_submit_count(void);
#define SDL_SubmitGPUCommandBuffer(command) btbh_gpu_submit_counted(command)
#define SDL_SubmitGPUCommandBufferAndAcquireFence(command) btbh_gpu_submit_counted_and_acquire_fence(command)
#define SDL_AcquireGPUCommandBuffer(device) btbh_gpu_acquire_command_buffer(device)
#define SDL_WaitForGPUIdle(device) btbh_gpu_wait_for_idle(device)
#define SDL_CreateGPUTexture(device, info) btbh_gpu_create_texture_at((device), (info), __func__)
#define SDL_CreateGPUSampler(device, info) btbh_gpu_create_sampler_at((device), (info), __func__)
#define SDL_CreateGPUBuffer(device, info) btbh_gpu_create_buffer_at((device), (info), __func__)
#define SDL_CreateGPUTransferBuffer(device, info) btbh_gpu_create_transfer_buffer_at((device), (info), __func__)
#define SDL_BeginGPURenderPass(command, colors, color_count, depth) \
    btbh_gpu_begin_render_pass_at((command), (colors), (color_count), (depth), __func__)
#define SDL_BeginGPUComputePass(command, textures, texture_count, buffers, buffer_count) \
    btbh_gpu_begin_compute_pass_at((command), (textures), (texture_count), (buffers), (buffer_count), __func__)
#define SDL_MapGPUTransferBuffer(device, transfer, cycle) \
    btbh_gpu_map_transfer_buffer_at((device), (transfer), (cycle), __func__)
#define SDL_UploadToGPUBuffer(copy, source, destination, cycle) \
    btbh_gpu_upload_to_buffer_at((copy), (source), (destination), (cycle), __func__)
#define SDL_UploadToGPUTexture(copy, source, destination, cycle) \
    btbh_gpu_upload_to_texture_at((copy), (source), (destination), (cycle), __func__)

/* ---- A model load's images decoded on worker threads (since 0.27.0; btbh_gpu_texture.c runs the jobs,
   btbh_gpu_model.c queues and takes them; Be The Bullet Hell v2's start, Round 11's queue and take) ----
   A model load (btbh_gpu_window_model_load_ex) that loads its material textures first walks its materials as its
   material loop will (btbh_gpu_model_decode_queue) and queues every image source the loop would read and decode: an
   external file by its resolved path (its exact spelling), an embedded image by its bytes. It skips what the window's
   share cache will give the loop (what the cache holds, and what an earlier slot of the same model will have added), and
   anything the loop would refuse (no image, a data URI, a bad buffer view: the loop reports it as before). A source is
   queued once however many slots read it; the walk counts how often the loop will take it.
   The process's decode workers take the queued jobs in order and only read the file (SDL_IOFromFile) and call
   stb_image (RGBA8) into the job: they touch no window, device, texture or upload. The material loop then runs as before
   on the calling thread; where it would read and decode a source it takes the job's result instead (running a job no
   worker has started itself, else waiting for it), and makes every texture, upload and mip chain, and every ORM
   composition, on the calling thread in the same order with the same calls: 0.26.1's upload batch, which belongs to the
   device's thread, is untouched. A job's failure gives the loop the message it would have met itself (SDL's error,
   taken on the worker and set again on the calling thread, so SDL_GetError() after the failed load is 0.26.1's too, or
   stb_image's reason, a string literal). A job's pixels are freed once the loop has used them as often as the walk
   counted, or earlier while the load holds more than the bound below (a take after that decodes again on the calling
   thread: the same pixels, as 0.26.1 decoded each use). Every job of a load has run or been cancelled before its cgltf
   data is freed (embedded jobs point into cgltf's buffers), on every path of the load.
   The workers are a pool of SDL threads: made with the first load that has jobs while a device is live (since 0.37.0's
   review 1: a model prepared with no live device makes no set and decodes on its own thread), joined when the last
   device shuts down (btbh_gpu_decode_pool_stop, from btbh_gpu_device_shutdown), made again by a later load. So no
   worker outlives the devices: a host's SDL_Quit after them never meets one. Loads on several threads or
   devices share it: each load's own jobs are in its set, the calling thread runs any of them no worker has started, so
   a load never waits for another load's work.
   The bound (since the 0.27.0 reviews): a load's decoded pixels held and its reads and decodes in flight stay within
   BTBH_GPU_DECODE_AHEAD_BYTES as far as the workers go. A run in flight counts its need (btbh_gpu_texture.c's
   btbh_gpu_decode_need): the RGBA8 output and stb_image's working memory beside it, by format from the image's header
   (2.25x to 7.25x the output: 2.25x for a baseline JPEG and a PNG of 8 bits, 3.75x interlaced; 4.25x for a progressive
   JPEG, a PNG of 16 bits and the other formats; 5.25x for HDR; 7.25x for an interlaced PNG of 16 bits: stb 2.30's
   allocations as read from its code and measured, btbh_gpu_stb_decode_test), its padded planes and row buffers, a
   PNG's IDAT copy, the encoded file and stb's fixed state. A worker reads a file's head first (64 KiB: the header),
   sizes the run, and reserves it under the lock before it reads the rest: a run that wouldn't fit beside what the load
   holds and has in flight goes back to the front of the queue with only its head read (for a worker once the load has
   used some pixels, or for the calling thread when it needs it), and one whose header stb can't read from the head (or
   mustn't on a worker: a PNG whose chunks don't reach IDAT inside it) goes to the calling thread: an image whose
   header lies past its first 64 KiB is never decoded ahead. The calling thread reads and decodes what it needs
   whatever the bound, as 0.26.1 did (one image at a time, two for an ORM), its need counted too. Pixels kept for a
   later use are freed early while the load is past the bound (that use decodes again: a source read for several slots
   is decoded once only while it fits under the bound). So, by those allocations, a load's images take at most 0.26.1's
   peak plus the bound, and a 64 KiB head a worker reading one; an image bigger than the bound is only ever decoded by
   the calling thread (a worker reads its head once). The exception: a PNG whose zlib stream runs on past its image's
   bytes (trailing data, which stb accepts) doubles stb's inflate buffer, up to 3x (8 bits) or 6x (16 bits) where 2.25x
   or 4.25x is counted.
   BTBH_GPU_DECODE_THREADS (read once, at the first model load with material textures): unset or empty 2
   (BTBH_GPU_DECODE_THREADS_DEFAULT), 0 none (every image read and decoded on the calling thread, as 0.26.1), 1 to
   BTBH_GPU_DECODE_THREADS_MAX that many; anything else prints one error line (SDL_Log) and takes the default.
   Since 0.27.0, too: an ORM texture whose occlusion and metallic-roughness are the same image (the same glTF image, the
   same buffer view, or the same resolved path) decodes it once (0.26.1 decoded each view on its own); the composition
   reads both read-only, so its texels are the same. */
#define BTBH_GPU_DECODE_THREADS_DEFAULT 2u
#define BTBH_GPU_DECODE_THREADS_MAX 8u
#define BTBH_GPU_DECODE_AHEAD_BYTES (64u * 1024u * 1024u)
typedef struct BTBHGPUDecodeSet BTBHGPUDecodeSet;
typedef struct BTBHGPUDecodeResult {
    bool read_ok;               /* a file: read whole (an embedded image: true) */
    bool read_error_set;        /* the read failed on a worker that SDL set an error on: read_error holds it */
    char *read_error;           /* SDL's error, whole (the job's), when read_error_set */
    size_t encoded_size;
    const uint8_t *pixels;      /* stb_image's RGBA8 output (the set's), NULL when the decode failed */
    uint32_t width;
    uint32_t height;
    const char *failure;        /* stbi_failure_reason() where it ran (a string literal), when the decode failed */
} BTBHGPUDecodeResult;
/* The switch's worker count (0: none), read once. */
uint32_t btbh_gpu_decode_threads(void);
/* A load's empty set; NULL with no workers (BTBH_GPU_DECODE_THREADS=0) or no memory: every image is then read and
   decoded inline. */
BTBHGPUDecodeSet *btbh_gpu_decode_set_create(void);
/* Queues a source for the workers, or counts one more use of it when it is queued already (a file by its exact
   spelling, an embedded image by its first byte's address and its size; its bytes stay until the set is destroyed).
   False when it couldn't (no memory): the loop then reads and decodes it inline. */
bool btbh_gpu_decode_set_add_file(BTBHGPUDecodeSet *set, const char *path);
bool btbh_gpu_decode_set_add_memory(BTBHGPUDecodeSet *set, const uint8_t *bytes, size_t size);
/* The source's result once decoded (running it on the calling thread when no worker has started it); NULL when it was
   never queued (or set is NULL). Valid until it is given back. */
const BTBHGPUDecodeResult *btbh_gpu_decode_set_take_file(BTBHGPUDecodeSet *set, const char *path);
const BTBHGPUDecodeResult *btbh_gpu_decode_set_take_memory(BTBHGPUDecodeSet *set, const uint8_t *bytes, size_t size);
/* The loop is done with a taken result's pixels (the texture is made, the ORM composed). */
void btbh_gpu_decode_set_give_back(BTBHGPUDecodeSet *set, const BTBHGPUDecodeResult *result);
/* (Since 0.37.0, btbh_gpu_model_prepare) The caller's only take of a result is done, and it keeps the pixels: they are
   handed over (NULL when the decode failed; freed with btbh_gpu_decode_pixels_free) and leave the set's held bytes,
   so the bound no longer counts them; the rest of the result stays the set's. *read_here (may be NULL): the result's
   last read ran on the calling thread, so after a failed read SDL's error there is the read's own (a worker's is in
   read_error). */
uint8_t *btbh_gpu_decode_set_keep(BTBHGPUDecodeSet *set, const BTBHGPUDecodeResult *result, bool *read_here);
/* (Since 0.37.0, btbh_gpu_model_prepare without a set) A source read and decoded on the calling thread as a set's job
   runs there (a file by its path, else `size` bytes at `memory`), timed into the thread's load call as one: `result`
   says what happened (its read_error, set after a failed read to SDL's error there, is the caller's to free); its
   pixels are returned, the caller's (btbh_gpu_decode_pixels_free), NULL when the decode failed. */
uint8_t *btbh_gpu_decode_here(const char *path, const uint8_t *memory, size_t size, BTBHGPUDecodeResult *result);
/* Frees pixels from btbh_gpu_decode_set_keep or btbh_gpu_decode_here (stb_image's). */
void btbh_gpu_decode_pixels_free(uint8_t *pixels);
/* Cancels the set's jobs no worker has started, then waits for the running ones (cancelling any a worker gives back
   meanwhile), frees every job and its pixels. */
void btbh_gpu_decode_set_destroy(BTBHGPUDecodeSet *set);
/* The last device's shutdown: the workers finish their job and are joined (a load still running on another thread
   decodes the rest of its jobs itself). */
void btbh_gpu_decode_pool_stop(void);
/* Whether a device made by btbh_gpu_device_create is live (not yet shut down): the decode workers run only then (since
   0.37.0's review 1: a prepare made with no device decodes its images on its own thread, so no worker outlives the
   devices or SDL_Quit). btbh_gpu_device_shutdown lowers the count before it stops the pool. A prepare asks once, when
   it makes its decode set (btbh_gpu_decode_set_create): a device made while it runs isn't used by it. */
bool btbh_gpu_device_any_live(void);
/* btbh_gpu_window_texture_load_format's work after its read and decode, from a job's result: the same messages, then
   the same texture (btbh_gpu_window_texture_create_rgba8_format: the same calls, in the same order). */
BTBHGPUTexture *btbh_gpu_window_texture_load_decoded(
    BTBHGPUWindow *window,
    const BTBHGPUDecodeResult *result,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    SDL_GPUTextureFormat format,
    BTBHGPUTextureReport *report
);
/* The JPEG decode's SIMD in this build: "NEON" (arm64, STBI_NEON), "SSE2" (x86 with SSE2, found at run time with MSVC)
   or "C" (stb_image's generic path). (btbh_gpu_stb_decode_test.) */
const char *btbh_gpu_texture_decode_simd(void);
/* Test-only (btbh_gpu_decode_pool_smoke): the worker count to use from now on in place of the switch's (the pool is
   stopped first and made again by the next load that has jobs); the decoded-ahead bound in place of
   BTBH_GPU_DECODE_AHEAD_BYTES (0: BTBH_GPU_DECODE_AHEAD_BYTES; it also starts peak_bytes again); the need a run of
   these encoded bytes reserves (`file`: read from a file); and what the pool did since the process started. */
void btbh_gpu_decode_test_set_threads(uint32_t threads);
void btbh_gpu_decode_test_set_ahead_bytes(uint64_t bytes);
/* Test-only (btbh_gpu_model_prepare_smoke, since 0.37.0's delta review): while `hold` is set the workers start no job,
   so a load's or a prepare's take runs each of its jobs on the calling thread (the path a busy pool or the bound
   leaves to it); clearing it wakes them. A job a worker had started finishes. */
void btbh_gpu_decode_test_hold_workers(bool hold);
uint64_t btbh_gpu_decode_test_need(const uint8_t *encoded, size_t size, bool file);
typedef struct BTBHGPUDecodeTestStats {
    uint64_t sets;              /* loads that queued jobs */
    uint64_t jobs;              /* sources queued */
    uint64_t uses;              /* the takes the walks counted */
    uint64_t on_workers;        /* jobs a worker ran */
    uint64_t on_caller;         /* jobs the calling thread ran (no worker had started them) */
    uint64_t again;             /* takes after a job's pixels were freed (decoded again inline) */
    uint64_t cancelled;         /* jobs a set's end cancelled before they ran */
    uint64_t held_waits;        /* times a worker passed over a load's job for BTBH_GPU_DECODE_AHEAD_BYTES */
    uint64_t given_back;        /* jobs a worker gave back after their head: past the bound, or a header it can't read */
    uint64_t peak_bytes;        /* the most a load held and had in flight (pixels held, runs by their need) */
    uint64_t file_reads;        /* whole-file reads (a worker's head and rest count as one) */
    uint32_t threads_running;   /* the pool's threads now */
    uint32_t pool_starts;       /* times the pool made its threads */
    uint32_t pool_stops;        /* times it joined them */
} BTBHGPUDecodeTestStats;
void btbh_gpu_decode_test_stats(BTBHGPUDecodeTestStats *stats);

/* ---- The load log (since 0.27.0; btbh_gpu_texture.c, btbh_gpu_model.c; Round 11's breakdown for hosts' perf runs) ----
   BTBH_GPU_LOG_LOADS=1 (read once, at the first load call; anything but "1" or "2" is off) times every load call's steps
   on its calling thread (SDL_GetTicksNS): btbh_gpu_window_model_load_ex and _load, btbh_gpu_animation_library_load,
   btbh_gpu_window_texture_load_format and the public loads on it, btbh_gpu_window_texture_load_memory_format and its
   public load; since 0.37.0 btbh_gpu_model_prepare and _prepare_memory (on any thread, summed apart: below) and
   btbh_gpu_window_model_create_prepared. A call made inside another (a model's textures) counts in the outer one.
   The steps: the file reads
   (model files: glb, gltf and their buffers; image files), cgltf's parse, buffers and validation, the image decodes by
   format with their pixels, the CPU conversions (an ORM's composition, a decode's copy), the textures' creation (texture
   and sampler), their uploads' recording (staging, the copy into it, the copy pass; the upload batch's submits inside
   it counted apart too), their mips' recording, the geometry's unpacking and its uploads, the animations' decode; the
   decode workers' reads and decodes (summed apart: they run beside the calling thread's clock), the pool's queueing,
   the calling thread's waits and the sets' ends; the share cache's hits, misses and bytes; and which image sources were
   decoded (to name one decoded more than once). The sums since the last report are printed on stdout as lines that
   start with BTBH_GPU_LOAD_TIMES (Round 11's lines, which v2's scripts read) at the first frame's start after a load
   (btbh_gpu_upload_batch_frame_start) and at a device's shutdown; BTBH_GPU_LOG_LOADS=2 also prints a line a call. Off
   (the variable read once, at the first load call), each hook reads one atomic and no clock, and counts nothing. */
typedef enum BTBHGPULoadStep {
    BTBH_GPU_LOAD_STEP_READ_MODEL = 0,  /* cgltf's file reads: the model file and its external buffers */
    BTBH_GPU_LOAD_STEP_READ_IMAGE,      /* image files */
    BTBH_GPU_LOAD_STEP_PARSE,           /* cgltf_parse_file, its reads apart */
    BTBH_GPU_LOAD_STEP_BUFFERS,         /* cgltf_load_buffers, its reads apart */
    BTBH_GPU_LOAD_STEP_VALIDATE,        /* cgltf_validate */
    BTBH_GPU_LOAD_STEP_DECODE_PNG,      /* stb_image, by the encoded image's magic bytes */
    BTBH_GPU_LOAD_STEP_DECODE_JPEG,
    BTBH_GPU_LOAD_STEP_DECODE_OTHER,
    BTBH_GPU_LOAD_STEP_CONVERT,         /* an ORM's composition, a decode's copy */
    BTBH_GPU_LOAD_STEP_TEXTURE_CREATE,  /* the resource, SDL's texture and sampler */
    BTBH_GPU_LOAD_STEP_TEXTURE_UPLOAD,  /* staging, the copy into it, recording the upload (its batch submits too) */
    BTBH_GPU_LOAD_STEP_MIPS,            /* recording the mips' blits */
    BTBH_GPU_LOAD_STEP_GEOMETRY_DECODE, /* the primitives' vertices and indices unpacked (CPU) */
    BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD, /* their arena uploads */
    BTBH_GPU_LOAD_STEP_ANIMATION_DECODE,
    BTBH_GPU_LOAD_STEP_DECODE_QUEUE,    /* walking the materials, queueing the jobs (the pool's start the first time) */
    BTBH_GPU_LOAD_STEP_DECODE_WAIT,     /* the calling thread waiting for a worker's job */
    BTBH_GPU_LOAD_STEP_DECODE_STOP,     /* the set's end: its running jobs waited for, every job freed */
    BTBH_GPU_LOAD_STEP_BATCH_SUBMIT,    /* the upload batch's submits inside a load (inside the uploads above) */
    /* (Since 0.40.0, RFC 0034; each inside the step above it in the per-call line, never summed with the others.) */
    BTBH_GPU_LOAD_STEP_SAMPLER_CREATE,  /* SDL_CreateGPUSampler (inside TEXTURE_CREATE) */
    BTBH_GPU_LOAD_STEP_STAGING_COPY,    /* the staging bought and the pixels copied into it (inside TEXTURE_UPLOAD) */
    BTBH_GPU_LOAD_STEP_COUNT
} BTBHGPULoadStep;
/* Since 0.37.0 (RFC 0025 phase 1): a model's prepare (btbh_gpu_model_prepare and _prepare_memory, on any thread) is a
   call of its own whose sums are kept apart from the others' (the report's "prepared off the device thread" line: the
   device thread's lines keep their words and their sums), all but the decoded sources' list, which every call shares:
   the device thread's "decoded sources so far" counts the prepares' decodes too (btbh_gpu_load_decoded_source). A
   create (btbh_gpu_window_model_create_prepared) counts with the models in the summary lines; at level 2 its line says
   call=model_create (a prepare's call=model_prepare). */
typedef enum BTBHGPULoadCall {
    BTBH_GPU_LOAD_CALL_MODEL = 0,
    BTBH_GPU_LOAD_CALL_ANIMATIONS,
    BTBH_GPU_LOAD_CALL_TEXTURE,
    BTBH_GPU_LOAD_CALL_MODEL_PREPARE,
    BTBH_GPU_LOAD_CALL_MODEL_CREATE,
    /* (Since 0.41.0) btbh_gpu_window_font_load and _ex: counted with the textures in the summary lines; at level 2 its
       line says call=font with the font's path (its atlas's texture counts inside it). */
    BTBH_GPU_LOAD_CALL_FONT,
    BTBH_GPU_LOAD_CALL_COUNT
} BTBHGPULoadCall;
typedef enum BTBHGPULoadShare {
    BTBH_GPU_LOAD_SHARE_HIT = 0,   /* a slot given a shared texture (nothing read or decoded) */
    BTBH_GPU_LOAD_SHARE_MISS,      /* a texture made and handed to the share cache */
    BTBH_GPU_LOAD_SHARE_UNSHARED,  /* an external image loaded for one slot (sharing off) */
    BTBH_GPU_LOAD_SHARE_EMBEDDED,  /* an embedded image (never shared) */
    BTBH_GPU_LOAD_SHARE_COUNT
} BTBHGPULoadShare;
typedef struct BTBHGPULoadScope {
    bool timed;                 /* the log is on and this is the thread's outermost load call */
    uint8_t level;              /* 1 or 2 */
    BTBHGPULoadCall call;
    const char *path;
    uint64_t started;
    uint64_t ns[BTBH_GPU_LOAD_STEP_COUNT];
    uint64_t count[BTBH_GPU_LOAD_STEP_COUNT];
    uint64_t bytes[BTBH_GPU_LOAD_STEP_COUNT];
    uint64_t pixels[BTBH_GPU_LOAD_STEP_COUNT];
    uint64_t worker_ns[BTBH_GPU_LOAD_STEP_COUNT];  /* the decode workers' reads and decodes */
    uint32_t share[BTBH_GPU_LOAD_SHARE_COUNT];
    uint64_t share_bytes[BTBH_GPU_LOAD_SHARE_COUNT];  /* level 0's RGBA8 bytes */
    uint32_t decode_jobs;       /* jobs decoded */
    uint32_t decode_unused;     /* of those, the loop didn't take (a share made meanwhile, an earlier failure) */
    uint32_t decode_threads;
    /* (Since 0.40.0, RFC 0034) The texture updates in the call, the geometry arena blocks it opened, and SDL's device
       memory allocations and frees meanwhile (patches/sdl-vk-pipeline-cache.patch's counters; alloc_known false
       without them). The *_start fields are the counters at the call's start. */
    uint32_t texture_updates;
    bool line_only;             /* a streamed texture update: its line (call=texture_stream) at level 2, never summed */
    uint64_t blocks_opened;
    bool alloc_known;
    uint64_t allocs;
    uint64_t alloc_bytes;
    uint64_t alloc_ns;
    uint64_t frees;
    uint64_t allocs_start;
    uint64_t alloc_bytes_start;
    uint64_t alloc_ns_start;
    uint64_t frees_start;
    /* (Since 0.41.0) The counts are the calling thread's own (SDL's patch's memory counters version 2), else the
       device's (alloc_counts=thread or device); freed bytes (for the frame's catch-all); open in the catch-all's count
       (level 2, the thread's counts). */
    bool alloc_thread;
    bool alloc_open;
    uint64_t freed_bytes;
    uint64_t freed_bytes_start;
    /* (Since 0.40.0's review) A texture the renderer made for itself (btbh_gpu_renderer_texture_create_rgba8 and the
       others): its line says origin=renderer, else origin=host. */
    bool renderer_origin;
} BTBHGPULoadScope;
/* A load call's start and end (the outermost call of a thread is the timed one). */
void btbh_gpu_load_scope_begin(BTBHGPULoadScope *scope, BTBHGPULoadCall call, const char *path);
/* (Since 0.40.0's review) The timed call's window (NULL: not known, nothing changes): when its device isn't the one whose
   memory counters are attached (a second device live), the call's allocation fields say n/a. */
void btbh_gpu_load_scope_window(BTBHGPULoadScope *scope, const BTBHGPUWindow *window);
/* (Since 0.40.0, RFC 0034) In this thread's timed call: a geometry arena block opened; a texture update. */
void btbh_gpu_load_note_block_opened(void);
void btbh_gpu_load_note_texture_update(void);
/* (Since 0.40.0) patches/sdl-vk-pipeline-cache.patch's memory counters (SDL.gpu.device.vulkan.btbh_memory_counters),
   found on a device made (the first device that has them is the one counted) and forgotten before its SDL device is
   destroyed. The load calls diff them; without them the lines say n/a. */
void btbh_gpu_load_memory_counters_attach(SDL_GPUDevice *gpu);
void btbh_gpu_load_memory_counters_detach(SDL_GPUDevice *gpu);
/* Test-only: the attached counters now (false: none attached). */
bool btbh_gpu_load_memory_counters_read(uint64_t *allocations, uint64_t *allocated_bytes, uint64_t *frees);
/* (Since 0.41.0) SDL's memory counts: a device's (every thread's), or the calling thread's own (the patch's memory
   counters version 2: every device's allocations made on this thread). The last_* fields are the thread's last
   allocation's (0 in a device's): its block's bytes, the memory requirement of the resource whose binding made it, its
   memory type index, and its flags (1 host visible, 2 an image, else a buffer, 4 dedicated: a transfer buffer). */
typedef struct BTBHGPUMemoryCounts {
    uint64_t allocations;
    uint64_t allocated_bytes;
    uint64_t allocate_ns;
    uint64_t frees;
    uint64_t freed_bytes;
    uint64_t last_allocation_bytes;
    uint64_t last_request_bytes;
    uint32_t last_memory_type;
    uint32_t last_flags;
    /* The resources bound to memory (a creation, an SDL copy, a defragmentation's move: with room in a block or a new
       one), the last one's requirement and flags (as last_flags, and 8 for a new block), SDL's defragmentation moves:
       the thread's only. */
    uint64_t binds;
    uint64_t bound_bytes;
    uint64_t last_bind_bytes;
    uint64_t defrag_moves;
    uint32_t last_bind_flags;
} BTBHGPUMemoryCounts;
/* The calling thread's counts; false without them (an SDL patched before 0.41.0 or unpatched, Metal, D3D12, no
   device). */
bool btbh_gpu_memory_thread_counts(BTBHGPUMemoryCounts *counts);
/* The counted device's counts; false without counters, or when `gpu` (NULL: any) isn't the counted device. */
bool btbh_gpu_memory_device_counts(SDL_GPUDevice *gpu, BTBHGPUMemoryCounts *counts);

/* ---- Named allocations (since 0.41.0, BTBH_GPU_LOG_LOADS=2, for v2's first frames after a load screen) ----
   At level 2, with SDL's per-thread counters, every SDL call of the core that can make a GPU resource outside a timed
   load call is watched: the creations (btbh_gpu_create_texture_at and the others) and the calls with which SDL may make
   another copy of a resource a submitted frame still uses (its cycling: a render or compute pass's target with cycle,
   a mapped transfer buffer, a buffer upload's destination), and the core's submits (SDL's cleanup there: a block freed,
   its defragmentation's moves). When the calling thread's counters moved during the call (an allocation or a free; for
   a cycling call a binding too: a copy placed in a block with room; for a submit a defragmentation move), a line
   "BTBH_GPU_ALLOC frame= origin= purpose= site= allocs= alloc_mib= alloc_ms= frees= freed_mib= binds= bound_mib=
   defrag_moves= block_mib= type= host_visible= request_mib= request= size_class= what=" names it: the frames presented
   so far, whose resource (renderer or host), what it is for (staging_pool, staging_reserve, staging_own, scene_target,
   scene_buffer, first_draw_buffer, cycle, frame_copies, canvas_target, canvas_buffer, submit, ...), the function that
   made it, the bindings and defragmentation moves, the allocation's block and memory type, the resource that asked
   (the last allocation's, else the last binding's: its memory requirement, image or buffer, and SDL's size class:
   small, 2 MiB or less in a 16 MiB block; large, a block of its size rounded up to 64 MiB; dedicated, a transfer
   buffer's own), and the resource (what=, one token: kind,size,format,...; defrag or cleanup for a submit). At each frame's start (btbh_gpu_upload_batch_frame_start)
   the counted device's counts since the last report, less what the watches and the timed load calls counted (each its
   own thread's), are printed when anything is left: "BTBH_GPU_ALLOC_FRAME frame= since_frame= allocs= alloc_mib=
   alloc_ms= frees= freed_mib= this_thread_allocs= this_thread_alloc_mib= last_block_mib= last_request_mib=" (SDL's
   own: its uniform buffers, a descriptor pool's, a block freed at a submit; this_thread_* the frame thread's share). It
   waits while a watch or a timed call is open on another thread. Off, or below level 2, each watch reads one atomic. */
typedef struct BTBHGPUAllocWatch {
    bool active;
    BTBHGPUMemoryCounts start;
    BTBHGPUMemoryCounts last;  /* the thread's counts at the end */
    uint64_t allocations;
    uint64_t allocated_bytes;
    uint64_t allocate_ns;
    uint64_t frees;
    uint64_t freed_bytes;
    uint64_t binds;
    uint64_t bound_bytes;
    uint64_t defrag_moves;
} BTBHGPUAllocWatch;
/* Whether the log is at level 2 (named allocations on). */
bool btbh_gpu_alloc_log_on(void);
void btbh_gpu_alloc_watch_begin(BTBHGPUAllocWatch *watch);
/* Ends the watch: true when the thread allocated or freed during it (the counts then in the watch, added to the
   catch-all's sums); print the line with btbh_gpu_alloc_watch_print. */
bool btbh_gpu_alloc_watch_end(BTBHGPUAllocWatch *watch);
void btbh_gpu_alloc_watch_print(const BTBHGPUAllocWatch *watch, const char *origin, const char *purpose,
    const char *what, const char *function);
/* The purpose the calling thread's watches name from now on (NULL: their site's); returns the one before, to put back.
   And the current one. */
const char *btbh_gpu_alloc_purpose_swap(const char *purpose);
const char *btbh_gpu_alloc_purpose(void);
/* (Since the 0.41.0 review) While the calling thread holds its lines (hold true), its BTBH_GPU_ALLOC lines are kept,
   not written, for a caller that holds a spinlock (the staging pool's growth); btbh_gpu_alloc_print_held writes them
   once the lock is let go (nothing held: one thread-local read). */
void btbh_gpu_alloc_hold_lines(bool hold);
void btbh_gpu_alloc_print_held(void);
/* A frame's start (the catch-all, on the counted device's thread), a canvas present's end (the frame count). */
void btbh_gpu_alloc_frame_report(SDL_GPUDevice *gpu);
void btbh_gpu_alloc_frame_presented(void);
/* The core's resources made while the log is at level 2, by handle: what they are (one token), where they were made,
   for naming SDL's copies of them (btbh_gpu_device.c). */
void btbh_gpu_alloc_name_note(const void *resource, const char *what, const char *function);
bool btbh_gpu_alloc_name_find(const void *resource, char *out, size_t capacity);
/* Test-only: the last BTBH_GPU_ALLOC and BTBH_GPU_ALLOC_FRAME lines (empty: none yet) and how many were printed. */
void btbh_gpu_alloc_test_lines(char *named, char *frame, size_t capacity, uint64_t *named_lines,
    uint64_t *frame_lines);
/* Test-only: how many BTBH_GPU_ALLOC lines named an allocation or a binding (a creation or SDL's copy; not a free
   alone). */
uint64_t btbh_gpu_alloc_test_made_lines(void);
/* Test-only (btbh_gpu_geometry_reuse_smoke, since 0.40.0's review): the counted device and its counters exchanged with
   *gpu and *counters (any pointers: the counters are read as the patch's struct, never through gpu), so a test can
   stand a counted device in for a second one, or attach zeroed counters without the patch. Restore the pair after. */
void btbh_gpu_load_memory_counters_test_exchange(SDL_GPUDevice **gpu, void **counters);
/* Test-only (the same): the last line a call printed at level 2 (empty: none yet), cut to `capacity`. */
void btbh_gpu_load_test_last_line(char *out, size_t capacity);
void btbh_gpu_load_scope_end(BTBHGPULoadScope *scope, bool succeeded);
/* SDL_GetTicksNS() inside a timed call on this thread, else 0 (the hooks below then do nothing). */
uint64_t btbh_gpu_load_clock(void);
/* Adds the time since `since` (0: nothing) to `step`, with one to its count and `bytes` and `pixels` to its sums. */
void btbh_gpu_load_step(BTBHGPULoadStep step, uint64_t since, uint64_t bytes, uint64_t pixels);
/* The same with a time measured elsewhere: `worker` for the decode workers'. */
void btbh_gpu_load_step_ns(BTBHGPULoadStep step, uint64_t ns, uint64_t bytes, uint64_t pixels, bool worker);
/* The time `step` has summed so far in this thread's timed call (0 outside one). */
uint64_t btbh_gpu_load_step_total(BTBHGPULoadStep step);
/* The decode step of an encoded image (its magic bytes). */
BTBHGPULoadStep btbh_gpu_load_decode_step(const uint8_t *encoded, size_t size);
void btbh_gpu_load_share(BTBHGPULoadShare kind, uint64_t bytes);
/* An image source decoded in this thread's timed call: a path, or NULL for an image embedded in the call's model (told
   apart by its size). One list for every call, a prepare's too (since 0.37.0). */
void btbh_gpu_load_decoded_source(const char *path, size_t embedded_size);
/* The decode jobs' counts for the call's line. */
void btbh_gpu_load_decode_jobs(uint32_t jobs, uint32_t unused, uint32_t threads);
/* The frame's start (btbh_gpu_upload_batch_frame_start) and a device's shutdown: the sums since the last report. */
void btbh_gpu_load_times_report(bool shutdown);
/* Test-only (btbh_gpu_decode_pool_smoke): the level to use from now on in place of the switch's (0 off, 1, 2); the
   process's sums so far (every timed call) and the decoded sources' count (distinct, and how many were decoded more
   than once); forgetting them. */
void btbh_gpu_load_log_test_set_level(uint8_t level);
void btbh_gpu_load_times_totals(BTBHGPULoadScope *totals, uint32_t *calls, uint32_t *distinct_sources,
    uint32_t *repeated_sources);
/* Test-only (btbh_gpu_model_prepare_smoke, since 0.37.0): the prepares' sums so far, kept apart (above), and their
   count. */
void btbh_gpu_load_times_prepared(BTBHGPULoadScope *totals, uint32_t *calls);
void btbh_gpu_load_times_forget(void);

#endif
