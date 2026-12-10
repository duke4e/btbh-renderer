/* The opaque pass's front-to-back order (BTBHGPUScenePost.opaque_sort, btbh_gpu_scene_opaque_order) and the
 * batch flags' layout, without a GPU: which batches sort, which keep their place, and the depth they sort by.
 * Also which procedural detail parameters the present accepts (btbh_gpu_scene_detail_parameters_valid): the
 * patterns' names, and RFC 0009's pattern 7 with x, y and z at 0. And the layouts of RFC 0009 phase 2's
 * world-detail table, its entry and the batch it is appended to. And RFC 0011's run key
 * (btbh_gpu_scene_batch_continues_run): every byte of the batch flipped in turn, which fields break a run and which
 * don't, and the shared-mesh flag's constants. And RFC 0012's height lift: its struct's layout, the batch's pointer
 * at 280 (288 bytes), the queued mesh updates' constants, and a lifted batch's sort key. And RFC 0013's variant, batch
 * bit and macros. And 0.12.0's second batch flags byte (flags2, byte 254), in the run key, whose cover bits (RFC 0020)
 * compare as the window's layers make them. And RFC 0019's BEFORE_VOLUMES bit (0.21.x): what may carry it, and its
 * place in the run key. And RFC 0035's water flow (0.43.0): its struct's layout, the batch's pointer at 288 (296
 * bytes), in the run key. */
#undef NDEBUG

#include "btbh_gpu_internal.h"

#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* The released layouts (0.4.0, 64-bit): the new fields took reserved bytes. */
#if UINTPTR_MAX == UINT64_MAX
/* 0.4.0 was 256 bytes; RFC 0007 appends dug_by after the reserved bytes. */
_Static_assert(offsetof(BTBHGPUSceneGeometryBatch, dug_by) == 256u, "dug_by is appended after 0.4.0's 256 bytes");
_Static_assert(offsetof(BTBHGPUSceneGeometryBatch, ssao_mode) == 252u, "ssao_mode keeps its place");
_Static_assert(offsetof(BTBHGPUSceneGeometryBatch, flags) == 253u, "flags is the old ssao_reserved[0]");
/* 0.12.0: the batch flags' second byte is the old ssao_reserved[0] (254); the last byte stays reserved. */
_Static_assert(offsetof(BTBHGPUSceneGeometryBatch, flags2) == 254u, "flags2 is the old ssao_reserved[0]");
/* 0.45.0: the third byte is the last one, the old ssao_reserved[0] (255). */
_Static_assert(offsetof(BTBHGPUSceneGeometryBatch, flags3) == 255u, "flags3 is the old ssao_reserved[0]");
_Static_assert(sizeof(((BTBHGPUSceneGeometryBatch *)0)->flags3) == 1u, "flags3 is one byte");
/* RFC 0008 appends world_detail after 0.5.0's 264 bytes; dug_by keeps its place. */
_Static_assert(offsetof(BTBHGPUSceneGeometryBatch, world_detail) == 264u, "world_detail is appended at 264");
/* RFC 0009 phase 2 (0.8.0) appends world_detail_table after 0.6.0's and 0.7.0's 272 bytes. */
_Static_assert(offsetof(BTBHGPUSceneGeometryBatch, world_detail_table) == 272u,
    "world_detail_table is appended at 272");
/* RFC 0012 (0.11.0) appends height_lift after 0.8.0's to 0.10.0's 280 bytes. */
_Static_assert(offsetof(BTBHGPUSceneGeometryBatch, height_lift) == 280u, "height_lift is appended at 280");
/* RFC 0035 (0.43.0) appends water_flow after 0.11.0's to 0.42.0's 288 bytes. */
_Static_assert(offsetof(BTBHGPUSceneGeometryBatch, water_flow) == 288u, "water_flow is appended at 288");
_Static_assert(sizeof(BTBHGPUSceneGeometryBatch) == 296u, "the batch grows from 288 to 296 bytes");
_Static_assert(sizeof(BTBHGPUSceneWaterFlow) == 64u, "BTBHGPUSceneWaterFlow is 64 bytes");
_Static_assert(offsetof(BTBHGPUSceneWaterFlow, flow) == 0u, "flow");
_Static_assert(offsetof(BTBHGPUSceneWaterFlow, world_to_uv) == 8u, "world_to_uv");
_Static_assert(offsetof(BTBHGPUSceneWaterFlow, texture_per_world) == 24u, "texture_per_world");
_Static_assert(offsetof(BTBHGPUSceneWaterFlow, speed_scale) == 32u, "speed_scale");
_Static_assert(offsetof(BTBHGPUSceneWaterFlow, period) == 36u, "period");
_Static_assert(offsetof(BTBHGPUSceneWaterFlow, strength) == 40u, "strength");
_Static_assert(offsetof(BTBHGPUSceneWaterFlow, foam) == 44u, "foam");
_Static_assert(offsetof(BTBHGPUSceneWaterFlow, time) == 48u, "time");
_Static_assert(offsetof(BTBHGPUSceneWaterFlow, flags) == 52u, "flags");
_Static_assert(offsetof(BTBHGPUSceneWaterFlow, reserved) == 56u, "reserved");
_Static_assert(sizeof(BTBHGPUSceneHeightLift) == 40u, "BTBHGPUSceneHeightLift is 40 bytes");
_Static_assert(offsetof(BTBHGPUSceneHeightLift, heightfield) == 0u, "heightfield");
_Static_assert(offsetof(BTBHGPUSceneHeightLift, world_to_uv) == 8u, "world_to_uv");
_Static_assert(offsetof(BTBHGPUSceneHeightLift, height_scale) == 24u, "height_scale");
_Static_assert(offsetof(BTBHGPUSceneHeightLift, height_offset) == 28u, "height_offset");
_Static_assert(offsetof(BTBHGPUSceneHeightLift, flags) == 32u, "flags");
_Static_assert(offsetof(BTBHGPUSceneHeightLift, reserved) == 36u, "reserved");
_Static_assert(sizeof(BTBHGPUSceneWorldDetailTable) == 24u, "BTBHGPUSceneWorldDetailTable is 24 bytes");
_Static_assert(offsetof(BTBHGPUSceneWorldDetailTable, map_layers) == 0u, "map_layers");
_Static_assert(offsetof(BTBHGPUSceneWorldDetailTable, entries) == 8u, "entries");
_Static_assert(offsetof(BTBHGPUSceneWorldDetailTable, entry_count) == 16u, "entry_count");
_Static_assert(offsetof(BTBHGPUSceneWorldDetailTable, seed_component) == 20u, "seed_component");
_Static_assert(offsetof(BTBHGPUSceneWorldDetailTable, flags) == 21u, "flags");
_Static_assert(offsetof(BTBHGPUSceneWorldDetailTable, reserved) == 22u, "reserved");
#endif
/* On any target: the entry is 36 bytes of floats and bytes, aligned to 4, and its eight floats are
   BTBHGPUSceneWorldDetail's, at that struct's offsets minus its three pointers (24 bytes on 64-bit). */
_Static_assert(sizeof(BTBHGPUSceneWorldDetailTableEntry) == 36u, "BTBHGPUSceneWorldDetailTableEntry is 36 bytes");
_Static_assert(_Alignof(BTBHGPUSceneWorldDetailTableEntry) == 4u, "the entry is aligned to 4");
#define BTBH_ENTRY_AT_DETAIL(field) \
    (offsetof(BTBHGPUSceneWorldDetailTableEntry, field) == \
        offsetof(BTBHGPUSceneWorldDetail, field) - offsetof(BTBHGPUSceneWorldDetail, level_tile))
_Static_assert(BTBH_ENTRY_AT_DETAIL(level_tile) && offsetof(BTBHGPUSceneWorldDetailTableEntry, level_tile) == 0u,
    "level_tile");
_Static_assert(BTBH_ENTRY_AT_DETAIL(wall_tile) && offsetof(BTBHGPUSceneWorldDetailTableEntry, wall_tile) == 8u,
    "wall_tile");
_Static_assert(BTBH_ENTRY_AT_DETAIL(albedo_scale) && offsetof(BTBHGPUSceneWorldDetailTableEntry, albedo_scale) == 16u,
    "albedo_scale");
_Static_assert(BTBH_ENTRY_AT_DETAIL(normal_scale) && offsetof(BTBHGPUSceneWorldDetailTableEntry, normal_scale) == 20u,
    "normal_scale");
_Static_assert(BTBH_ENTRY_AT_DETAIL(roughness_scale) &&
    offsetof(BTBHGPUSceneWorldDetailTableEntry, roughness_scale) == 24u, "roughness_scale");
_Static_assert(BTBH_ENTRY_AT_DETAIL(level_degrees) &&
    offsetof(BTBHGPUSceneWorldDetailTableEntry, level_degrees) == 28u, "level_degrees");
#undef BTBH_ENTRY_AT_DETAIL
_Static_assert(offsetof(BTBHGPUSceneWorldDetailTableEntry, normal_layer) == 32u, "normal_layer");
_Static_assert(offsetof(BTBHGPUSceneWorldDetailTableEntry, orm_layer) == 33u, "orm_layer");
_Static_assert(offsetof(BTBHGPUSceneWorldDetailTableEntry, flags) == 34u, "flags");
_Static_assert(offsetof(BTBHGPUSceneWorldDetailTableEntry, reserved) == 35u, "reserved");
/* The table's pointer follows world_detail; its constants and the vertex's index float. */
_Static_assert(
    offsetof(BTBHGPUSceneGeometryBatch, world_detail_table) ==
        offsetof(BTBHGPUSceneGeometryBatch, world_detail) + sizeof(void *),
    "world_detail_table follows world_detail"
);
_Static_assert(BTBH_GPU_SCENE_WORLD_DETAIL_TABLE_MAX_ENTRIES == 8u, "eight entries (RFC 0009, decision 1)");
_Static_assert(BTBH_GPU_SCENE_WORLD_DETAIL_NO_LAYER == 255u, "255 is none (decision 5)");
_Static_assert(BTBH_GPU_CUSTOM_MESH_VERTEX_FLOATS == 24u, "the vertex is 24 floats");
_Static_assert(BTBH_GPU_CUSTOM_MESH_DETAIL_INDEX_FLOAT * sizeof(float) == 64u, "the index is joints.x, byte 64");
_Static_assert(BTBH_GPU_TEXTURE_ARRAY_MAX_LAYERS == 256u, "Vulkan's guaranteed maxImageArrayLayers");
#if !defined(BTBH_GPU_SCENE_HAS_WORLD_DETAIL_TABLE) || !defined(BTBH_GPU_HAS_TEXTURE_ARRAYS)
#error "BTBH_GPU_SCENE_HAS_WORLD_DETAIL_TABLE and BTBH_GPU_HAS_TEXTURE_ARRAYS are defined with the table"
#endif
#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(BTBHGPUSceneWorldDetail) == 64u, "BTBHGPUSceneWorldDetail is 64 bytes");
_Static_assert(offsetof(BTBHGPUSceneWorldDetail, albedo_texture) == 0u, "albedo_texture");
_Static_assert(offsetof(BTBHGPUSceneWorldDetail, normal_texture) == 8u, "normal_texture");
_Static_assert(offsetof(BTBHGPUSceneWorldDetail, orm_texture) == 16u, "orm_texture");
_Static_assert(offsetof(BTBHGPUSceneWorldDetail, level_tile) == 24u, "level_tile");
_Static_assert(offsetof(BTBHGPUSceneWorldDetail, wall_tile) == 32u, "wall_tile");
_Static_assert(offsetof(BTBHGPUSceneWorldDetail, albedo_scale) == 40u, "albedo_scale");
_Static_assert(offsetof(BTBHGPUSceneWorldDetail, normal_scale) == 44u, "normal_scale");
_Static_assert(offsetof(BTBHGPUSceneWorldDetail, roughness_scale) == 48u, "roughness_scale");
_Static_assert(offsetof(BTBHGPUSceneWorldDetail, level_degrees) == 52u, "level_degrees");
_Static_assert(offsetof(BTBHGPUSceneWorldDetail, seed_component) == 56u, "seed_component");
_Static_assert(offsetof(BTBHGPUSceneWorldDetail, flags) == 57u, "flags");
_Static_assert(offsetof(BTBHGPUSceneWorldDetail, reserved) == 58u, "reserved");
#endif
/* On any target: the pointer follows dug_by, and the packed flag is bit 0. */
_Static_assert(
    offsetof(BTBHGPUSceneGeometryBatch, world_detail) ==
        offsetof(BTBHGPUSceneGeometryBatch, dug_by) + sizeof(void *),
    "world_detail follows dug_by"
);
_Static_assert(BTBH_GPU_SCENE_WORLD_DETAIL_ALBEDO_IN_ORM_BLUE == 1u, "the packed layout is bit 0");
#if !defined(BTBH_GPU_SCENE_HAS_WORLD_DETAIL)
#error "BTBH_GPU_SCENE_HAS_WORLD_DETAIL is defined with the world detail"
#endif
/* RFC 0009 phase 1: the patterns' names, and pattern 7, with no struct changed. */
_Static_assert(BTBH_GPU_SCENE_DETAIL_NONE == 0 && BTBH_GPU_SCENE_DETAIL_GROUND == 1 &&
    BTBH_GPU_SCENE_DETAIL_GRASS == 2 && BTBH_GPU_SCENE_DETAIL_FACADE == 3 && BTBH_GPU_SCENE_DETAIL_PAVING == 4 &&
    BTBH_GPU_SCENE_DETAIL_GLASS == 5 && BTBH_GPU_SCENE_DETAIL_LAMP_LENS == 6, "the patterns keep their numbers");
_Static_assert(BTBH_GPU_SCENE_DETAIL_FACADE_WEATHER == 7, "the facade's weather is pattern 7");
#if !defined(BTBH_GPU_SCENE_HAS_FACADE_WEATHER)
#error "BTBH_GPU_SCENE_HAS_FACADE_WEATHER is defined with pattern 7"
#endif
#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(BTBHGPUScenePost) == 432u, "BTBHGPUScenePost keeps its size");
_Static_assert(offsetof(BTBHGPUScenePost, ssao_debug_view) == 425u, "ssao_debug_view keeps its place");
_Static_assert(offsetof(BTBHGPUScenePost, opaque_sort) == 426u, "opaque_sort is the old ssao_reserved[0]");
_Static_assert(offsetof(BTBHGPUScenePost, flags) == 427u, "flags is the old ssao_reserved[0]");
/* 0.21.0: the prewarms' options take the byte after temporal_reset, the old temporal_reserved[0]. */
_Static_assert(offsetof(BTBHGPUScenePost, prewarm_flags) == offsetof(BTBHGPUScenePost, temporal_reset) + 1u,
    "prewarm_flags is the old temporal_reserved[0]");
/* 0.27.0: the phone TAAU's options take the next, the old temporal_reserved[0] of the two left. */
_Static_assert(offsetof(BTBHGPUScenePost, taau_flags) == offsetof(BTBHGPUScenePost, temporal_reset) + 2u,
    "taau_flags is the old temporal_reserved[0] of the two");
_Static_assert(offsetof(BTBHGPUScenePost, temporal_reserved) == offsetof(BTBHGPUScenePost, temporal_reset) + 3u &&
    sizeof(((BTBHGPUScenePost *)0)->temporal_reserved) == 1u, "temporal_reserved keeps the last byte");
_Static_assert(offsetof(BTBHGPUScenePost, world_curvature) == offsetof(BTBHGPUScenePost, temporal_reset) + 4u,
    "world_curvature keeps its place");
#endif
_Static_assert(BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS == 1, "the prewarm's both-variants option is bit 0");
/* 0.27.0: the phone TAAU's mode after FSR 3, and its two options. */
_Static_assert(BTBH_GPU_SCENE_UPSCALE_FSR3 == 3 && BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE == 4,
    "the phone TAAU is upscale mode 4");
_Static_assert(BTBH_GPU_SCENE_TAAU_MOVING_ALL == 1 && BTBH_GPU_SCENE_TAAU_MOVING_BOXES == 2, "the phone TAAU's bits");
_Static_assert(sizeof(((BTBHGPUScenePost *)0)->taau_flags) == 1u, "taau_flags is a byte");
#if !defined(BTBH_GPU_SCENE_HAS_TAAU_PHONE)
#error "BTBH_GPU_SCENE_HAS_TAAU_PHONE is defined with the phone TAAU (0.27.0)"
#endif
#if !defined(BTBH_GPU_SCENE_HAS_PREWARM_FLAGS) || !defined(BTBH_GPU_SCENE_HAS_PREWARM_DROPS_PREPASS)
#error "BTBH_GPU_SCENE_HAS_PREWARM_FLAGS and BTBH_GPU_SCENE_HAS_PREWARM_DROPS_PREPASS are defined (0.21.0)"
#endif
/* 0.27.0: the prewarms leave the canvas out with bit 1. */
_Static_assert(BTBH_GPU_SCENE_PREWARM_NO_CANVAS == 2, "the prewarm's no-canvas option is bit 1");
#if !defined(BTBH_GPU_SCENE_HAS_PREWARM_NO_CANVAS)
#error "BTBH_GPU_SCENE_HAS_PREWARM_NO_CANVAS is defined (0.27.0)"
#endif
/* 0.9.0: a batch flag and the post flags, in bytes that were there. */
_Static_assert(BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW == 1 && BTBH_GPU_SCENE_BATCH_KEEP_ORDER == 2 &&
    BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE == 4, "the batch flags keep their bits");
_Static_assert(BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO == 1 && BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY == 2,
    "the post flags' bits");
_Static_assert(sizeof(((BTBHGPUScenePost *)0)->flags) == 1u, "the post flags are a byte");
/* RFC 0014 (0.16.0): the scene views' structs (bindgen and Swift read them), the constant, the flag and the cascades'
   fallback reason, appended. */
#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(BTBHGPUSceneView) == 144u, "BTBHGPUSceneView is 144 bytes");
_Static_assert(offsetof(BTBHGPUSceneView, view_projection) == 0u, "view_projection");
_Static_assert(offsetof(BTBHGPUSceneView, right) == 64u, "right");
_Static_assert(offsetof(BTBHGPUSceneView, up) == 76u, "up");
_Static_assert(offsetof(BTBHGPUSceneView, position) == 88u, "position");
_Static_assert(offsetof(BTBHGPUSceneView, clip) == 100u, "clip");
_Static_assert(offsetof(BTBHGPUSceneView, visibility) == 112u, "visibility");
_Static_assert(offsetof(BTBHGPUSceneView, shadow_visibility) == 120u, "shadow_visibility");
_Static_assert(offsetof(BTBHGPUSceneView, lighting) == 128u, "lighting");
_Static_assert(offsetof(BTBHGPUSceneView, flags) == 136u, "flags");
_Static_assert(offsetof(BTBHGPUSceneView, reserved) == 140u, "reserved");
#endif
_Static_assert(sizeof(BTBHGPUSceneViewReport) == 32u, "BTBHGPUSceneViewReport is 32 bytes");
_Static_assert(offsetof(BTBHGPUSceneViewReport, primitive_draw_count) == 0u, "primitive_draw_count");
_Static_assert(offsetof(BTBHGPUSceneViewReport, instance_count) == 4u, "instance_count");
_Static_assert(offsetof(BTBHGPUSceneViewReport, sun_map) == 8u, "sun_map");
_Static_assert(offsetof(BTBHGPUSceneViewReport, spot_map) == 12u, "spot_map");
_Static_assert(offsetof(BTBHGPUSceneViewReport, cpu_opaque_order_milliseconds) == 16u, "the order's time");
_Static_assert(offsetof(BTBHGPUSceneViewReport, cpu_geometry_encode_milliseconds) == 24u, "the encode's time");
_Static_assert(BTBH_GPU_SCENE_MAX_VIEWS == 2u, "two views");
_Static_assert(BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET == 1u, "the cut is bit 0");
_Static_assert(BTBH_GPU_SCENE_RC_FALLBACK_VIEWS == 8, "the views' fallback reason is appended after 7");
_Static_assert(BTBH_GPU_SCENE_RC_FALLBACK_INVALID_CONFIGURATION == 7, "the reasons before it keep their values");
#if !defined(BTBH_GPU_SCENE_HAS_VIEWS)
#error "BTBH_GPU_SCENE_HAS_VIEWS is defined with the views"
#endif
#if !defined(BTBH_GPU_SCENE_HAS_BATCH_NO_RC_SOURCE) || !defined(BTBH_GPU_SCENE_HAS_ADDITIVE_CASCADES_KEEP_HBAO) ||     !defined(BTBH_GPU_SCENE_HAS_SSR_SURFACE_REFLECTIVITY) || !defined(BTBH_GPU_HAS_SCENE_RENDER_TO_TARGET_PREWARM)
#error "0.9.0's HAS_ macros are defined with their features"
#endif

/* RFC 0011 (0.10.0): the shared-mesh flag and its macro. */
_Static_assert(BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS == 1u, "the shared-buffers flag is bit 0");
#if !defined(BTBH_GPU_HAS_SHARED_MESH_BUFFERS)
#error "BTBH_GPU_HAS_SHARED_MESH_BUFFERS is defined with btbh_gpu_window_custom_mesh_create_ex"
#endif

/* 0.10.0 (Be The Bullet Hell v2's findings and its kaiju shadow): a post flag, a batch flag and the spot occluder's
   flags, in bits and bytes that were there. Batch bits 3 and 4 stay free for RFC 0013's draft. */
_Static_assert(BTBH_GPU_SCENE_POST_SSR_FACING_HITS == 4, "SSR_FACING_HITS is post bit 2");
/* RFC 0021 (0.20.0): the half-resolution reflections take post bit 4 (bit 3 is RFC 0018's distortion), in the byte
   that was there: BTBHGPUScenePost keeps its size. */
#if !defined(BTBH_GPU_SCENE_HAS_SSR_HALF_RESOLUTION)
#error "BTBH_GPU_SCENE_HAS_SSR_HALF_RESOLUTION is defined with BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION"
#endif
_Static_assert(BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION == 16, "SSR_HALF_RESOLUTION is post bit 4");
_Static_assert(BTBH_GPU_SCENE_POST_DISTORTION == 8, "DISTORTION is post bit 3");
_Static_assert(BTBH_GPU_SCENE_BATCH_RECEIVES_NO_SPOT_SHADOW == 32, "RECEIVES_NO_SPOT_SHADOW is batch bit 5");
_Static_assert(BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY == 1 && BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC == 2,
    "the spot occluder's flags' bits");
_Static_assert(sizeof(BTBHGPUSceneLighting) == 3340u, "BTBHGPUSceneLighting keeps its size");
_Static_assert(offsetof(BTBHGPUSceneLighting, directional_shadow_filter) == 3336u, "the shadow filter keeps its place");
_Static_assert(offsetof(BTBHGPUSceneLighting, spot_occluder_flags) == 3338u,
    "spot_occluder_flags is the old directional_shadow_reserved[1]");
#if !defined(BTBH_GPU_SCENE_HAS_SSR_FACING_HITS) || !defined(BTBH_GPU_SCENE_HAS_BATCH_RECEIVES_NO_SPOT_SHADOW) || \
    !defined(BTBH_GPU_SCENE_HAS_SPOT_OCCLUDER_FLAGS)
#error "0.10.0's HAS_ macros are defined with their features"
#endif

/* RFC 0012 (0.11.0): the lift's pointer follows the table's; its flag, limits and macro; the queued mesh updates'. */
_Static_assert(
    offsetof(BTBHGPUSceneGeometryBatch, height_lift) ==
        offsetof(BTBHGPUSceneGeometryBatch, world_detail_table) + sizeof(void *),
    "height_lift follows world_detail_table"
);
/* RFC 0035 (0.43.0): the water flow's pointer follows the lift's; its macro. */
_Static_assert(
    offsetof(BTBHGPUSceneGeometryBatch, water_flow) ==
        offsetof(BTBHGPUSceneGeometryBatch, height_lift) + sizeof(void *),
    "water_flow follows height_lift"
);
#if !defined(BTBH_GPU_HAS_SCENE_WATER_FLOW)
#error "0.43.0's BTBH_GPU_HAS_SCENE_WATER_FLOW is defined with BTBHGPUSceneWaterFlow"
#endif
_Static_assert(BTBH_GPU_SCENE_HEIGHT_LIFT_KEEP_NORMALS == 1u, "KEEP_NORMALS is bit 0");
_Static_assert(BTBH_GPU_HEIGHTFIELD_MAX_SIZE == 4096u, "a heightfield is at most 4096 a side");
_Static_assert(BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED == 1u, "the queued-update flag is bit 0");
_Static_assert(BTBH_GPU_CUSTOM_MESH_QUEUE_MAX_BYTES == 268435456u, "the queue holds 256 MiB");
#if !defined(BTBH_GPU_SCENE_HAS_HEIGHT_LIFT) || !defined(BTBH_GPU_HAS_QUEUED_MESH_UPDATES)
#error "0.11.0's HAS_ macros are defined with their features"
#endif
_Static_assert(BTBH_GPU_INSTANCE_BUFFER_UPLOAD_QUEUED == 1u, "the queued-upload flag is bit 0");
_Static_assert(BTBH_GPU_INSTANCE_BUFFER_UPLOAD_NO_CYCLE == 2u, "the in-place upload flag is bit 1");
#if !defined(BTBH_GPU_HAS_QUEUED_INSTANCE_UPLOADS) || !defined(BTBH_GPU_HAS_PARTIAL_MESH_UPDATES)
#error "0.11.0's queued uploads and partial mesh updates define their HAS_ macros"
#endif

/* RFC 0013 phase 1 (0.11.0): the lit particle is variant 11 (the count 12), the UV rect batch bit 3. Phase 2 (0.14.0):
   the particle shadow is batch bit 4 and the lighting's byte 3,337 (particle_shadow, which was
   directional_shadow_reserved[0]). No struct grows. */
_Static_assert(BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE == 11, "LIT_PARTICLE is variant 11");
/* RFC 0020 (0.18.0): still ice is variant 12 (the count 13); the cover's bits are flags2 bits 2 and 3 (bit 1 is RFC
   0019's); a layer is 64 bytes and the cover 136, with no pointer. No struct grows. */
_Static_assert(BTBH_GPU_SCENE_SURFACE_ICE == 12, "ICE is variant 12 (the count 13 until 0.28.0's FX card)");
_Static_assert(BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 == 4u && BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1 == 8u,
    "the cover's bits are flags2 bits 2 and 3");
_Static_assert(sizeof(BTBHGPUSceneCoverLayer) == 64u, "a cover layer is 64 bytes");
_Static_assert(offsetof(BTBHGPUSceneCoverLayer, amount) == 12u, "amount");
_Static_assert(offsetof(BTBHGPUSceneCoverLayer, slope_degrees) == 16u, "slope_degrees");
_Static_assert(offsetof(BTBHGPUSceneCoverLayer, edge_degrees) == 20u, "edge_degrees");
_Static_assert(offsetof(BTBHGPUSceneCoverLayer, edge_noise_degrees) == 24u, "edge_noise_degrees");
_Static_assert(offsetof(BTBHGPUSceneCoverLayer, noise_scale) == 28u, "noise_scale");
_Static_assert(offsetof(BTBHGPUSceneCoverLayer, roughness) == 32u, "roughness");
_Static_assert(offsetof(BTBHGPUSceneCoverLayer, bump) == 36u, "bump");
_Static_assert(offsetof(BTBHGPUSceneCoverLayer, normal_influence) == 40u, "normal_influence");
_Static_assert(offsetof(BTBHGPUSceneCoverLayer, base_height) == 44u, "base_height");
_Static_assert(offsetof(BTBHGPUSceneCoverLayer, base_fade) == 48u, "base_fade");
_Static_assert(offsetof(BTBHGPUSceneCoverLayer, wind) == 52u, "wind");
_Static_assert(offsetof(BTBHGPUSceneCoverLayer, pattern) == 60u, "pattern");
_Static_assert(offsetof(BTBHGPUSceneCoverLayer, flags) == 61u, "flags");
_Static_assert(offsetof(BTBHGPUSceneCoverLayer, reserved) == 62u, "reserved");
_Static_assert(sizeof(BTBHGPUSceneCover) == 136u, "the cover is 136 bytes");
_Static_assert(offsetof(BTBHGPUSceneCover, layers) == 0u && sizeof(((BTBHGPUSceneCover *)0)->layers) == 128u,
    "the two layers at 0 and 64");
_Static_assert(offsetof(BTBHGPUSceneCover, flags) == 128u, "flags");
_Static_assert(offsetof(BTBHGPUSceneCover, reserved) == 132u, "reserved");
_Static_assert(BTBH_GPU_SCENE_COVER_LAYER_COUNT == 2u && BTBH_GPU_SCENE_COVER_PATTERN_COUNT == 3 &&
    BTBH_GPU_SCENE_COVER_MUD == 2 && BTBH_GPU_SCENE_COVER_LAYER_COARSE == 1u, "the cover's enums");
#if !defined(BTBH_GPU_SCENE_HAS_COVER) || !defined(BTBH_GPU_SCENE_HAS_SURFACE_ICE)
#error "RFC 0020 phase 1 defines its HAS_ macros"
#endif
_Static_assert(BTBH_GPU_SCENE_SURFACE_REFRACT == 10, "the variants before it keep their numbers");
_Static_assert(BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT == 8, "INSTANCE_UV_RECT is batch bit 3");
#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(BTBHGPUSceneGeometryBatch) == 296u && offsetof(BTBHGPUSceneGeometryBatch, flags) == 253u,
    "the batch keeps its size (288 bytes then, 296 since 0.43.0) and its flags' byte");
#endif
_Static_assert(offsetof(BTBHGPUSceneLighting, particle_shadow) == 3337u && sizeof(BTBHGPUSceneLighting) == 3340u,
    "phase 2's byte is 3,337, and the lighting keeps its 3,340 bytes");
_Static_assert(sizeof(((BTBHGPUSceneLighting *)0)->particle_shadow) == 1u, "particle_shadow is a byte");
_Static_assert(BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW == 16, "PARTICLE_SHADOW is batch bit 4");
_Static_assert(BTBH_GPU_SCENE_PARTICLE_SHADOW_OFF == 0 && BTBH_GPU_SCENE_PARTICLE_SHADOW_PARTICLES == 1 &&
    BTBH_GPU_SCENE_PARTICLE_SHADOW_GROUND == 2 && BTBH_GPU_SCENE_PARTICLE_SHADOW_READERS == 3 &&
    BTBH_GPU_SCENE_PARTICLE_SHADOW_QUARTER == 4, "particle_shadow's values");
#if !defined(BTBH_GPU_SCENE_HAS_LIT_PARTICLE) || !defined(BTBH_GPU_SCENE_HAS_INSTANCE_UV_RECT)
#error "RFC 0013's HAS_ macros are defined with their features"
#endif
#if !defined(BTBH_GPU_SCENE_HAS_PARTICLE_SHADOW)
#error "RFC 0013 phase 2's HAS_ macro is defined with its features"
#endif

/* 0.11.0 (Be The Bullet Hell v2's blackouts): the instance's light factor is batch bit 6, after RECEIVES_NO_SPOT_SHADOW
   (bit 5) and clear of RFC 0013's bits 3 and 4. Bit 7 stays free. */
_Static_assert(BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR == 64, "INSTANCE_LIGHT_FACTOR is batch bit 6");
_Static_assert((BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR & (BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW |
    BTBH_GPU_SCENE_BATCH_KEEP_ORDER | BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE | BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT |
    BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW | BTBH_GPU_SCENE_BATCH_RECEIVES_NO_SPOT_SHADOW)) == 0,
    "the light factor's bit is its own");
#if !defined(BTBH_GPU_SCENE_HAS_INSTANCE_LIGHT_FACTOR)
#error "BTBH_GPU_SCENE_HAS_INSTANCE_LIGHT_FACTOR is defined with the flag"
#endif

/* 0.12.0 (Be The Bullet Hell v2's beams and glows under KEEP_HBAO): the batch flags' second byte, a byte that was there
   (batch bit 7 stays free, bit 4 is RFC 0013 phase 2's since 0.14.0), and its first bit. */
_Static_assert(sizeof(((BTBHGPUSceneGeometryBatch *)0)->flags2) == 1u, "flags2 is a byte");
_Static_assert(BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK == 1, "KEEP_CASCADES_LOOK is flags2 bit 0");
#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(BTBHGPUSceneGeometryBatch) == 296u && offsetof(BTBHGPUSceneGeometryBatch, flags2) == 254u,
    "the batch keeps its size (288 bytes then, 296 since 0.43.0); flags2 is byte 254");
#endif
#if !defined(BTBH_GPU_SCENE_HAS_BATCH_KEEP_CASCADES_LOOK)
#error "BTBH_GPU_SCENE_HAS_BATCH_KEEP_CASCADES_LOOK is defined with flags2 and its bit"
#endif

/* RFC 0016 (0.20.0): the depth prepass is flags2 bit 4, after the cover's bits; the report's draw_call_count takes the
   padding after persistent_batch_count and the telemetry's prepass_run_draw_count the padding before its first double,
   so neither grows and every other field keeps its place. */
_Static_assert(BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS == 16u, "DEPTH_PREPASS is flags2 bit 4");
_Static_assert((BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS & (BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK |
    BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 |
    BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1)) == 0, "the prepass's bit is its own");
#if !defined(BTBH_GPU_SCENE_HAS_DEPTH_PREPASS)
#error "BTBH_GPU_SCENE_HAS_DEPTH_PREPASS is defined with the bit and draw_call_count"
#endif
_Static_assert(BTBH_GPU_COST_PASS_PREPASS == 3 && BTBH_GPU_COST_PASS_COUNT == 4, "the cost log's prepass pass");
_Static_assert(BTBH_GPU_COST_GROUP_PREPASS == 13, "the cost log's prepass group");
/* 0.21.0: the reflections' own group in split frames, after the prepass's. */
_Static_assert(BTBH_GPU_COST_GROUP_SSR == 14 && BTBH_GPU_COST_GROUP_COUNT == 15, "the cost log's ssr group");
#if UINTPTR_MAX == UINT64_MAX
_Static_assert(offsetof(BTBHGPUSceneReport, persistent_batch_count) == 32u, "persistent_batch_count keeps its place");
_Static_assert(offsetof(BTBHGPUSceneReport, draw_call_count) == 36u, "draw_call_count is the padding at 36");
_Static_assert(offsetof(BTBHGPUSceneReport, cpu_prepare_milliseconds) == 40u, "cpu_prepare_milliseconds keeps its place");
_Static_assert(offsetof(BTBHGPUSceneReport, prewarm_created_count) == 556u, "prewarm_created_count keeps its place");
_Static_assert(sizeof(BTBHGPUSceneReport) == 560u, "the report keeps its 560 bytes");
_Static_assert(offsetof(BTBHGPUSceneTelemetryReport, geometry_pipeline_bind_skip_count) == 24u, "the last count before it");
_Static_assert(offsetof(BTBHGPUSceneTelemetryReport, prepass_run_draw_count) == 28u, "prepass_run_draw_count at 28");
_Static_assert(offsetof(BTBHGPUSceneTelemetryReport, cpu_prepare_setup_milliseconds) == 32u, "the doubles keep theirs");
_Static_assert(offsetof(BTBHGPUSceneTelemetryReport, animation_palette_cache_hit_count) == 108u, "the last field too");
_Static_assert(sizeof(BTBHGPUSceneTelemetryReport) == 112u, "the telemetry keeps its 112 bytes");
#endif

/* RFC 0019 (0.21.x): BEFORE_VOLUMES is flags2 bit 5, the first free one after the prepass's. */
_Static_assert(BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES == 32u, "BEFORE_VOLUMES is flags2 bit 5");
_Static_assert((BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES & (BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK |
    BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 |
    BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1 | BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS)) == 0, "the bit is its own");
#if !defined(BTBH_GPU_SCENE_HAS_BEFORE_VOLUMES)
#error "BTBH_GPU_SCENE_HAS_BEFORE_VOLUMES is defined with the bit"
#endif

/* 0.27.1: the fast unlit shader's soft fade is flags2 bit 6, the first free one after BEFORE_VOLUMES: the batch keeps its
   288 bytes and flags2 its byte (bit 7 stays free). */
_Static_assert(BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE == 64u, "SOFT_FADE is flags2 bit 6");
_Static_assert((BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE & (BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK |
    BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 |
    BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1 | BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS |
    BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES)) == 0, "the bit is its own");
#if !defined(BTBH_GPU_SCENE_HAS_SOFT_FADE)
#error "BTBH_GPU_SCENE_HAS_SOFT_FADE is defined with the bit"
#endif
#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(BTBHGPUSceneGeometryBatch) == 296u,
    "the batch keeps its size (288 bytes then, 296 since 0.43.0)");
_Static_assert(offsetof(BTBHGPUSceneGeometryBatch, flags2) == 254u, "flags2 keeps its byte");
#endif

/* RFC 0028 (0.31.0): the dithered height fade is flags2 bit 7, the byte's last: the batch keeps its 288 bytes, flags2
   its byte 254 and ssao_reserved its byte 255 (the last spare, the next batch flag's byte); the prewarm's option is
   bit 2 of prewarm_flags. */
_Static_assert(BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE == 128u, "HEIGHT_FADE is flags2 bit 7");
_Static_assert((BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE & (BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK |
    BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 |
    BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1 | BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS |
    BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES | BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE)) == 0, "the bit is its own");
_Static_assert(BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS == 4, "the prewarm's height fade option is bit 2");
_Static_assert((BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS & (BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS |
    BTBH_GPU_SCENE_PREWARM_NO_CANVAS)) == 0, "the option is its own");
#if !defined(BTBH_GPU_SCENE_HAS_HEIGHT_FADE)
#error "BTBH_GPU_SCENE_HAS_HEIGHT_FADE is defined with the bit (0.31.0)"
#endif
/* RFC 0028 phase 2 (0.35.0): the pattern is a window setting (btbh_gpu_window_scene_set_height_fade_pattern), not a
   batch bit: STABLE 0 (the default, a window that never calls it), TEMPORAL 1. */
_Static_assert(BTBH_GPU_SCENE_HEIGHT_FADE_PATTERN_STABLE == 0 && BTBH_GPU_SCENE_HEIGHT_FADE_PATTERN_TEMPORAL == 1,
    "the patterns' values");
#if !defined(BTBH_GPU_SCENE_HAS_HEIGHT_FADE_TEMPORAL)
#error "BTBH_GPU_SCENE_HAS_HEIGHT_FADE_TEMPORAL is defined with the call (0.35.0)"
#endif
#if !defined(BTBH_GPU_HAS_MODEL_PREPARE)
#error "BTBH_GPU_HAS_MODEL_PREPARE is defined with btbh_gpu_model_prepare and its create (0.37.0)"
#endif
/* RFC 0034 phase 1 (0.40.0): the geometry arenas' reserve and stats, a prepared model's bytes; a texture update in the
   upload batch. The stats keep their layout (a host may read it from another language). */
#if !defined(BTBH_GPU_HAS_GEOMETRY_RESERVE)
#error "BTBH_GPU_HAS_GEOMETRY_RESERVE is defined with btbh_gpu_window_geometry_reserve and its stats (0.40.0)"
#endif
#if !defined(BTBH_GPU_HAS_TEXTURE_UPDATE_BATCHED)
#error "BTBH_GPU_HAS_TEXTURE_UPDATE_BATCHED is defined with btbh_gpu_texture_update_rgba8_ex (0.40.0)"
#endif
_Static_assert(BTBH_GPU_TEXTURE_UPDATE_BATCHED == 1, "the batched update's flag is bit 0");
_Static_assert(BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES == 2147483648ull, "the reserve's cap is 2 GiB an arena");
_Static_assert(sizeof(BTBHGPUGeometryStats) == 8u + 16u * 8u + 8u * 4u && offsetof(BTBHGPUGeometryStats,
    vertex_capacity_bytes) == 8u && offsetof(BTBHGPUGeometryStats, reserved) == 136u, "the stats' layout");
#if !defined(BTBH_GPU_HAS_STAGING_RESERVE) || !defined(BTBH_GPU_HAS_SCENE_PREWARM_FRAME_COPIES)
#error "BTBH_GPU_HAS_STAGING_RESERVE and BTBH_GPU_HAS_SCENE_PREWARM_FRAME_COPIES are defined (0.41.0)"
#endif
_Static_assert(BTBH_GPU_STAGING_RESERVE_MAX_BYTES == 536870912ull && BTBH_GPU_STAGING_RESERVE_MAX_CHUNKS == 8u,
    "the staging reserve's caps: 512 MiB, 8 chunks");
_Static_assert(sizeof(BTBHGPUStagingStats) == 96u && offsetof(BTBHGPUStagingStats, pooled_bytes) == 8u &&
    offsetof(BTBHGPUStagingStats, chunks_dropped) == 56u && offsetof(BTBHGPUStagingStats, dropped_unpresented_bytes) ==
    64u && offsetof(BTBHGPUStagingStats, reserved) == 72u,
    "the staging stats' layout (0.42.0's dropped_unpresented_bytes in what was reserved[0] and [1])");
/* 0.42.0: the staging trim and its report. */
#if !defined(BTBH_GPU_HAS_STAGING_TRIM)
#error "BTBH_GPU_HAS_STAGING_TRIM is defined with btbh_gpu_window_staging_trim (0.42.0)"
#endif
_Static_assert(sizeof(BTBHGPUStagingTrimReport) == 248u && offsetof(BTBHGPUStagingTrimReport, after) == 96u &&
    offsetof(BTBHGPUStagingTrimReport, dropped_chunks) == 192u &&
    offsetof(BTBHGPUStagingTrimReport, lent_chunks_kept) == 196u &&
    offsetof(BTBHGPUStagingTrimReport, dropped_bytes) == 200u &&
    offsetof(BTBHGPUStagingTrimReport, bytes_above_keep) == 208u &&
    offsetof(BTBHGPUStagingTrimReport, reserved) == 216u,
    "the staging trim report's layout");
_Static_assert(sizeof(BTBHGPUSceneFrameCopiesDesc) == 32u && offsetof(BTBHGPUSceneFrameCopiesDesc, flags) == 16u &&
    offsetof(BTBHGPUSceneFrameCopiesDesc, canvas_vertex_count) == 20u &&
    offsetof(BTBHGPUSceneFrameCopiesDesc, particle_shadow) == 24u &&
    offsetof(BTBHGPUSceneFrameCopiesDesc, reserved) == 28u &&
    BTBH_GPU_SCENE_FRAME_COPIES_TEMPORAL_MOTIONS == 1u && BTBH_GPU_SCENE_FRAME_COPIES_OMNI_SHADOW == 2u,
    "the frame copies' desc's layout (flags, canvas_vertex_count and particle_shadow in what was reserved[0] to [2])");
#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(BTBHGPUSceneGeometryBatch) == 296u, "the batch keeps its size (0.31.0: 288; 296 since 0.43.0)");
_Static_assert(offsetof(BTBHGPUSceneGeometryBatch, flags2) == 254u &&
    offsetof(BTBHGPUSceneGeometryBatch, flags3) == 255u, "flags2 and flags3 (the last spare byte) keep their places");
#endif

/* 0.23.0: the sun's tent through comparison taps is the shadow filter's third value, in the byte that was there. */
_Static_assert(BTBH_GPU_SCENE_SHADOW_FILTER_TENT == 0 && BTBH_GPU_SCENE_SHADOW_FILTER_SOFT == 1 &&
    BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF == 2 && BTBH_GPU_SCENE_SHADOW_FILTER_COUNT == 3,
    "the shadow filters' values");
#if !defined(BTBH_GPU_SCENE_HAS_SHADOW_FILTER_TENT_PCF)
#error "BTBH_GPU_SCENE_HAS_SHADOW_FILTER_TENT_PCF is defined with the value"
#endif

/* RFC 0022 (0.24.0): the lean scene shaders take post bit 5, in the byte that was there: BTBHGPUScenePost keeps its
   size, and every bit before keeps its value. Bits 6 and 7 stay free. */
_Static_assert(BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS == 32, "LEAN_SCENE_SHADERS is post bit 5");
_Static_assert(BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO == 1 &&
    BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY == 2 &&
    BTBH_GPU_SCENE_POST_SSR_FACING_HITS == 4 && BTBH_GPU_SCENE_POST_DISTORTION == 8 &&
    BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION == 16, "the post bits before it keep their values");
_Static_assert(sizeof(((BTBHGPUScenePost *)0)->flags) == 1u && BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS <= 0xff,
    "it fits the post's flags byte");
#if !defined(BTBH_GPU_SCENE_HAS_LEAN_SCENE_SHADERS)
#error "BTBH_GPU_SCENE_HAS_LEAN_SCENE_SHADERS is defined with the bit"
#endif

/* RFC 0026 (0.28.0): the FX card is surface variant 13 (the count 14), its lean cut post bit 6, in the byte that was
   there (bit 7 stays free); no struct grows: the batch keeps its 288 bytes, the post its 432 and flags its byte. */
_Static_assert(BTBH_GPU_SCENE_SURFACE_FX_CARD == 13 && BTBH_GPU_SCENE_SURFACE_COUNT == 14, "FX_CARD is variant 13");
_Static_assert(BTBH_GPU_SCENE_POST_LEAN_FX_CARDS == 64, "LEAN_FX_CARDS is post bit 6");
_Static_assert((BTBH_GPU_SCENE_POST_LEAN_FX_CARDS & (BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO |
    BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY | BTBH_GPU_SCENE_POST_SSR_FACING_HITS |
    BTBH_GPU_SCENE_POST_DISTORTION | BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION |
    BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS)) == 0, "the bit is its own");
_Static_assert(sizeof(((BTBHGPUScenePost *)0)->flags) == 1u && BTBH_GPU_SCENE_POST_LEAN_FX_CARDS <= 0xff,
    "it fits the post's flags byte");
#if !defined(BTBH_GPU_SCENE_HAS_SURFACE_FX_CARD) || !defined(BTBH_GPU_SCENE_HAS_LEAN_FX_CARDS)
#error "BTBH_GPU_SCENE_HAS_SURFACE_FX_CARD and BTBH_GPU_SCENE_HAS_LEAN_FX_CARDS are defined with them"
#endif
#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(BTBHGPUSceneGeometryBatch) == 296u, "the batch keeps its size (0.28.0: 288; 296 since 0.43.0)");
#endif
_Static_assert(sizeof(BTBHGPUScenePost) == 432u && offsetof(BTBHGPUScenePost, flags) == 427u,
    "the post keeps its 432 bytes and flags its byte (0.28.0)");

/* RFC 0022 phase 2 (0.25.0): spot_occluder_ambient_share takes the float that was ibl_reserved[0], after window_glow:
   BTBHGPUSceneLighting keeps its 3,340 bytes and every other field its place. */
_Static_assert(offsetof(BTBHGPUSceneLighting, window_glow) == 360u &&
    offsetof(BTBHGPUSceneLighting, spot_occluder_ambient_share) == 364u &&
    offsetof(BTBHGPUSceneLighting, directional_shadow_view_projection) == 368u,
    "the ambient share is the old ibl_reserved[0]");
_Static_assert(sizeof(((BTBHGPUSceneLighting *)0)->spot_occluder_ambient_share) == 4u, "the ambient share is a float");
_Static_assert(sizeof(BTBHGPUSceneLighting) == 3340u, "BTBHGPUSceneLighting keeps its size");
#if !defined(BTBH_GPU_SCENE_HAS_SPOT_OCCLUDER_AMBIENT_SHARE)
#error "BTBH_GPU_SCENE_HAS_SPOT_OCCLUDER_AMBIENT_SHARE is defined with the field"
#endif

#define MAX_INSTANCES 32u

static float instances[MAX_INSTANCES][24];
static uint32_t instance_count;

/* An instance at (x, y, z), scaled by s; returns its index. */
static uint32_t add_instance(float x, float y, float z, float s) {
    assert(instance_count < MAX_INSTANCES);
    float *record = instances[instance_count];
    memset(record, 0, 24u * sizeof(float));
    record[0] = s;
    record[5] = s;
    record[10] = s;
    record[12] = x;
    record[13] = y;
    record[14] = z;
    record[15] = 1.0f;
    return instance_count++;
}

static BTBHGPUModel model;
static BTBHGPUCustomMesh mesh;

/* An opaque, sortable model batch (depth LESS, no stencil) over `count` instances from `first`. */
static BTBHGPUSceneGeometryBatch opaque(uint32_t first, uint32_t count) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
    batch.model = &model;
    batch.material_slot = -1;
    batch.first_instance = first;
    batch.instance_count = count;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    return batch;
}

/* A camera at the origin looking down -z (right-handed, depth 0..1): clip w is the distance in front. */
static void perspective(float view_projection[16]) {
    const float near_plane = 0.1f;
    const float far_plane = 100.0f;
    const float r = far_plane / (near_plane - far_plane);
    const float matrix[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * near_plane, 0.0f,
    };
    memcpy(view_projection, matrix, sizeof(matrix));
}

/* The same view, orthographic: clip w is 1, clip z grows with the distance. */
static void orthographic(float view_projection[16]) {
    const float range = 1.0f / (0.1f - 100.0f);
    const float matrix[16] = {
        0.1f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.1f, 0.0f, 0.0f,
        0.0f, 0.0f, range, 0.0f,
        0.0f, 0.0f, range * 0.1f, 1.0f,
    };
    memcpy(view_projection, matrix, sizeof(matrix));
}

/* FRONT_TO_BACK_LESS_EQUAL for order_of: LESS_EQUAL batches move too. */
static bool move_less_equal;

static uint32_t order_of(
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *visibility,
    uint32_t count,
    const float view_projection[16],
    uint32_t *order
) {
    uint64_t scratch[64];
    assert(count * 2u <= 64u);
    for (uint32_t index = 0u; index < count; ++index) {
        order[index] = UINT32_MAX;
    }
    return btbh_gpu_scene_opaque_order(
        batches,
        visibility,
        count,
        &instances[0][0],
        view_projection,
        move_less_equal,
        order,
        scratch
    );
}

static void assert_order(const uint32_t *order, uint32_t count, const uint32_t *expected, uint32_t expected_count) {
    if (count != expected_count || memcmp(order, expected, sizeof(uint32_t) * count) != 0) {
        fprintf(stderr, "order:");
        for (uint32_t index = 0u; index < count; ++index) {
            fprintf(stderr, " %u", order[index]);
        }
        fprintf(stderr, " (expected");
        for (uint32_t index = 0u; index < expected_count; ++index) {
            fprintf(stderr, " %u", expected[index]);
        }
        fprintf(stderr, ")\n");
    }
    assert(count == expected_count);
    assert(memcmp(order, expected, sizeof(uint32_t) * count) == 0);
}

/* ---- RFC 0011: the run key ---- */

/* Every field of the batch in order, and whether a batch that differs from the one before it only there continues
   its run: its geometry (kind, model, custom_mesh, material_slot) and its instance range (first_instance,
   instance_count) may differ; nothing else may. */
typedef struct RunField {
    const char *name;
    size_t offset;
    size_t size;
    bool continues;
} RunField;

#define RUN_FIELD(field, continues) \
    { #field, offsetof(BTBHGPUSceneGeometryBatch, field), sizeof(((BTBHGPUSceneGeometryBatch *)0)->field), continues }
static const RunField run_fields[] = {
    RUN_FIELD(kind, true),
    RUN_FIELD(model, true),
    RUN_FIELD(custom_mesh, true),
    RUN_FIELD(animation_library, false),
    RUN_FIELD(animation_pose, false),
    RUN_FIELD(animation_index, false),
    RUN_FIELD(animation_time, false),
    RUN_FIELD(material_slot, true),
    RUN_FIELD(instance_buffer, false),
    RUN_FIELD(first_instance, true),
    RUN_FIELD(instance_count, true),
    RUN_FIELD(albedo_texture, false),
    RUN_FIELD(albedo_red, false),
    RUN_FIELD(albedo_green, false),
    RUN_FIELD(albedo_blue, false),
    RUN_FIELD(albedo_alpha, false),
    RUN_FIELD(uv_scale_x, false),
    RUN_FIELD(uv_scale_y, false),
    RUN_FIELD(uv_offset_x, false),
    RUN_FIELD(uv_offset_y, false),
    RUN_FIELD(normal_texture, false),
    RUN_FIELD(orm_texture, false),
    RUN_FIELD(normal_scale, false),
    RUN_FIELD(occlusion, false),
    RUN_FIELD(roughness, false),
    RUN_FIELD(metalness, false),
    RUN_FIELD(emission_texture, false),
    RUN_FIELD(emission_red, false),
    RUN_FIELD(emission_green, false),
    RUN_FIELD(emission_blue, false),
    RUN_FIELD(emission_alpha, false),
    RUN_FIELD(emission_energy, false),
    RUN_FIELD(blend_mode, false),
    RUN_FIELD(billboard_mode, false),
    RUN_FIELD(depth_compare, false),
    RUN_FIELD(alpha_cutoff, false),
    RUN_FIELD(stencil_compare, false),
    RUN_FIELD(cull_mode, false),
    RUN_FIELD(stencil_fail, false),
    RUN_FIELD(stencil_depth_fail, false),
    RUN_FIELD(stencil_pass, false),
    RUN_FIELD(stencil_reference, false),
    RUN_FIELD(stencil_mask, false),
    RUN_FIELD(transparency_enabled, false),
    RUN_FIELD(unlit_enabled, false),
    RUN_FIELD(spot_shadow_visible, false),
    RUN_FIELD(rc_receiver, false),
    RUN_FIELD(reactive_mode, false),
    RUN_FIELD(surface_variant, false),
    RUN_FIELD(surface_time, false),
    RUN_FIELD(surface_parameters0, false),
    RUN_FIELD(surface_parameters1, false),
    RUN_FIELD(detail_parameters, false),
    RUN_FIELD(ssao_mode, false),
    RUN_FIELD(flags, false),
    RUN_FIELD(flags2, false),
    RUN_FIELD(flags3, false),
    RUN_FIELD(dug_by, false),
    RUN_FIELD(world_detail, false),
    RUN_FIELD(world_detail_table, false),
    RUN_FIELD(height_lift, false),
    RUN_FIELD(water_flow, false),
};
#undef RUN_FIELD
#define RUN_FIELD_COUNT (sizeof(run_fields) / sizeof(run_fields[0]))

/* A batch with something in every field (the pointers are never followed). */
static BTBHGPUSceneGeometryBatch run_batch(void) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    uint8_t *bytes = (uint8_t *)&batch;
    for (size_t field = 0u; field < RUN_FIELD_COUNT; ++field) {
        for (size_t byte = 0u; byte < run_fields[field].size; ++byte) {
            bytes[run_fields[field].offset + byte] = (uint8_t)(17u + 31u * field + 7u * byte);
        }
    }
    return batch;
}

static void check_run_key(void) {
    /* The fields cover the batch, in order, with only padding (less than a pointer) between them and none after. */
    size_t covered = 0u;
    size_t padding = 0u;
    size_t end = 0u;
    for (size_t field = 0u; field < RUN_FIELD_COUNT; ++field) {
        assert(run_fields[field].offset >= end);
        assert(run_fields[field].offset - end < sizeof(void *));
        padding += run_fields[field].offset - end;
        covered += run_fields[field].size;
        end = run_fields[field].offset + run_fields[field].size;
    }
    assert(end == sizeof(BTBHGPUSceneGeometryBatch));
    assert(covered + padding == sizeof(BTBHGPUSceneGeometryBatch));

    const BTBHGPUSceneGeometryBatch base = run_batch();
    assert(btbh_gpu_scene_batch_continues_run(&base, &base, NULL));
    BTBHGPUSceneGeometryBatch copy = base;
    assert(btbh_gpu_scene_batch_continues_run(&base, &copy, NULL));

    /* Every byte flipped in turn, either way round. */
    uint32_t breaking = 0u;
    uint32_t keeping = 0u;
    for (size_t byte = 0u; byte < sizeof(BTBHGPUSceneGeometryBatch); ++byte) {
        bool expected = true;   /* padding */
        const char *name = "padding";
        for (size_t field = 0u; field < RUN_FIELD_COUNT; ++field) {
            if (byte >= run_fields[field].offset && byte < run_fields[field].offset + run_fields[field].size) {
                expected = run_fields[field].continues;
                name = run_fields[field].name;
            }
        }
        BTBHGPUSceneGeometryBatch flipped = base;
        ((uint8_t *)&flipped)[byte] ^= 0xa5u;
        const bool forward = btbh_gpu_scene_batch_continues_run(&base, &flipped, NULL);
        const bool backward = btbh_gpu_scene_batch_continues_run(&flipped, &base, NULL);
        if (forward != expected || backward != expected) {
            fprintf(stderr, "run key: byte %u (%s): %s, expected %s\n", (unsigned)byte, name,
                forward ? "continues" : "breaks", expected ? "continues" : "breaks");
        }
        assert(forward == expected && backward == expected);
        if (expected) {
            keeping += 1u;
        } else {
            breaking += 1u;
        }
    }

    /* All six at once still continue; any one other field with them breaks. */
    BTBHGPUSceneGeometryBatch moved = base;
    moved.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
    moved.model = (BTBHGPUModel *)(uintptr_t)0x1234u;
    moved.custom_mesh = NULL;
    moved.material_slot = 3;
    moved.first_instance = 900u;
    moved.instance_count = 77u;
    assert(btbh_gpu_scene_batch_continues_run(&base, &moved, NULL));
    moved.stencil_reference ^= 1u;
    assert(!btbh_gpu_scene_batch_continues_run(&base, &moved, NULL));

    /* Floats compare by their bits: -0 and +0 differ (conservatively), the same NaN is the same. */
    BTBHGPUSceneGeometryBatch zero = base;
    BTBHGPUSceneGeometryBatch negative_zero = base;
    zero.roughness = 0.0f;
    negative_zero.roughness = -0.0f;
    assert(!btbh_gpu_scene_batch_continues_run(&zero, &negative_zero, NULL));
    zero.roughness = NAN;
    negative_zero.roughness = zero.roughness;
    assert(btbh_gpu_scene_batch_continues_run(&zero, &negative_zero, NULL));
    /* RFC 0020: the cover bits compare as the cover the window's layers make of them. With no cover, or the bit's
       layer off, a batch with a bit continues one without; with it on, they part, and so do the two layers. */
    BTBHGPUSceneGeometryBatch plain = base;
    plain.flags2 = (uint8_t)(base.flags2 &
        ~(uint32_t)(BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1));
    BTBHGPUSceneGeometryBatch covered0 = plain;
    BTBHGPUSceneGeometryBatch covered1 = plain;
    covered0.flags2 = (uint8_t)(plain.flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0);
    covered1.flags2 = (uint8_t)(plain.flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1);
    BTBHGPUSceneCover cover;
    memset(&cover, 0, sizeof(cover));
    assert(btbh_gpu_scene_batch_continues_run(&plain, &covered0, NULL));
    assert(btbh_gpu_scene_batch_continues_run(&covered0, &covered1, &cover));
    cover.layers[0].amount = 0.5f;
    assert(!btbh_gpu_scene_batch_continues_run(&plain, &covered0, &cover));
    assert(btbh_gpu_scene_batch_continues_run(&plain, &covered1, &cover));
    assert(!btbh_gpu_scene_batch_continues_run(&covered0, &covered1, &cover));
    cover.layers[1].amount = 0.5f;
    assert(!btbh_gpu_scene_batch_continues_run(&plain, &covered1, &cover));
    assert(!btbh_gpu_scene_batch_continues_run(&covered0, &covered1, &cover));
    assert(btbh_gpu_scene_batch_continues_run(&covered0, &covered0, &cover));
    /* 0.19.1: a batch that can't take a cover ignores its bits, so with the layers on it still continues the run of one
       without them: the fast unlit shader's (unlit, see-through, no surface variant), both bits too; a lit particle; a
       refracting batch. */
    BTBHGPUSceneGeometryBatch fast_plain = plain;
    fast_plain.unlit_enabled = 1u;
    fast_plain.transparency_enabled = 1u;
    fast_plain.surface_variant = BTBH_GPU_SCENE_SURFACE_NONE;
    fast_plain.world_detail = NULL;
    fast_plain.world_detail_table = NULL;
    fast_plain.water_flow = NULL;
    BTBHGPUSceneGeometryBatch fast_bits = fast_plain;
    fast_bits.flags2 = (uint8_t)(fast_plain.flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0);
    assert(btbh_gpu_scene_batch_continues_run(&fast_plain, &fast_bits, &cover));
    fast_bits.flags2 = (uint8_t)(fast_plain.flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 |
        BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1);
    assert(btbh_gpu_scene_batch_continues_run(&fast_plain, &fast_bits, &cover));
    /* (Opaque, the same unlit batch takes the scene shader and its cover: the bit parts it.) */
    BTBHGPUSceneGeometryBatch opaque_plain = fast_plain;
    opaque_plain.transparency_enabled = 0u;
    opaque_plain.blend_mode = BTBH_GPU_SCENE_BLEND_ALPHA;
    BTBHGPUSceneGeometryBatch opaque_bits = opaque_plain;
    opaque_bits.flags2 = (uint8_t)(opaque_plain.flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1);
    assert(!btbh_gpu_scene_batch_continues_run(&opaque_plain, &opaque_bits, &cover));
    for (int variant = 0; variant < 2; ++variant) {
        BTBHGPUSceneGeometryBatch other_plain = plain;
        other_plain.surface_variant =
            variant == 0 ? BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE : BTBH_GPU_SCENE_SURFACE_REFRACT;
        other_plain.transparency_enabled = 1u;
        BTBHGPUSceneGeometryBatch other_bits = other_plain;
        other_bits.flags2 = (uint8_t)(other_plain.flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0);
        assert(btbh_gpu_scene_batch_continues_run(&other_plain, &other_bits, &cover));
    }
    /* The other flags2 bits still part them. */
    covered1 = plain;
    covered1.flags2 = (uint8_t)(plain.flags2 ^ BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK);
    assert(!btbh_gpu_scene_batch_continues_run(&plain, &covered1, NULL));
    /* (0.27.1: the soft fade's bit too: a flagged batch draws from its own pipeline and pushes its own block.) */
    covered1 = plain;
    covered1.flags2 = (uint8_t)(plain.flags2 ^ BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE);
    assert(!btbh_gpu_scene_batch_continues_run(&plain, &covered1, NULL));
    /* (RFC 0026, 0.28.0: an FX card parts a run from the same batch on another surface, and two equal FX cards with
       another ramp part too: the run key compares surface_variant and orm_texture.) */
    covered1 = plain;
    covered1.surface_variant = BTBH_GPU_SCENE_SURFACE_FX_CARD;
    assert(!btbh_gpu_scene_batch_continues_run(&plain, &covered1, NULL));
    BTBHGPUSceneGeometryBatch other_ramp = covered1;
    other_ramp.orm_texture = (BTBHGPUTexture *)(uintptr_t)0x80u;
    assert(btbh_gpu_scene_batch_continues_run(&covered1, &covered1, NULL));
    assert(!btbh_gpu_scene_batch_continues_run(&covered1, &other_ramp, NULL));
    printf("run key: the cover bits as the layers make them (a bit whose layer is off continues a run; 0.19.1: so do "
        "the ignored bits of a fast unlit batch, a lit particle and a refracting batch)\n");
    printf("run key:%u fields over %u bytes (%u of padding); %u bytes break a run, %u keep it (the six fields "
        "and padding)\n", (unsigned)RUN_FIELD_COUNT, (unsigned)sizeof(BTBHGPUSceneGeometryBatch), (unsigned)padding,
        breaking, keeping);
}

/* ---- RFC 0016: the depth prepass's refusals and run key ---- */

/* What may carry BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS (btbh_gpu_scene_prepass_problem): an opaque, static batch
   drawn with LESS and no stencil, whose fragments are all kept. Every refused field alone refuses it; a batch without
   the bit is never refused for them; every other material may be flagged. */
static void check_prepass_refusals(void) {
    BTBHGPUSceneGeometryBatch flagged = opaque(0u, 1u);
    flagged.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
    assert(btbh_gpu_scene_prepass_problem(&flagged) == NULL);
    assert(btbh_gpu_scene_prepass_problem(NULL) == NULL);
    /* Allowed: the cover's bits, a table, a lift, a billboard, unlit, KEEP_ORDER, emission, the surfaces that move no
       vertex and cut no fragment, no shadow, a persistent instance buffer, any cull mode. */
    static BTBHGPUTexture texture;
    static BTBHGPUSceneWorldDetailTable table;
    static BTBHGPUSceneHeightLift lift;
    table.map_layers = &texture;
    lift.heightfield = &texture;
    uint32_t allowed_count = 0u;
    for (int allowed = 0; allowed < 13; ++allowed) {
        BTBHGPUSceneGeometryBatch batch = flagged;
        switch (allowed) {
            case 0: batch.flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0; break;
            case 1: batch.world_detail_table = &table; break;
            case 2: batch.height_lift = &lift; break;
            case 3: batch.billboard_mode = BTBH_GPU_SCENE_BILLBOARD_Y_AXIS; break;
            case 4: batch.unlit_enabled = 1u; break;
            case 5: batch.flags = (uint8_t)(BTBH_GPU_SCENE_BATCH_KEEP_ORDER | BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW); break;
            case 6: batch.emission_energy = 3.0f; break;
            case 7: batch.surface_variant = BTBH_GPU_SCENE_SURFACE_GLINTS; break;
            case 8: batch.surface_variant = BTBH_GPU_SCENE_SURFACE_WATER; break;
            case 9: batch.surface_variant = BTBH_GPU_SCENE_SURFACE_ICE; break;
            case 10: batch.instance_buffer = (BTBHGPUInstanceBuffer *)(uintptr_t)0x40u; break;
            case 11: batch.cull_mode = BTBH_GPU_SCENE_CULL_FRONT; break;
            default: batch.world_detail_table = &table; batch.height_lift = &lift; break;
        }
        assert(btbh_gpu_scene_prepass_problem(&batch) == NULL);
        allowed_count += 1u;
    }
    /* Refused, each alone. */
    uint32_t refused = 0u;
    for (int field = 0; field < 16; ++field) {
        BTBHGPUSceneGeometryBatch batch = flagged;
        switch (field) {
            case 0: batch.transparency_enabled = 1u; break;
            case 1: batch.blend_mode = BTBH_GPU_SCENE_BLEND_ADDITIVE; break;
            case 2: batch.blend_mode = BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA; break;
            case 3: batch.surface_variant = BTBH_GPU_SCENE_SURFACE_REFRACT; batch.transparency_enabled = 1u; break;
            case 4: batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL; break;
            case 5: batch.depth_compare = BTBH_GPU_SCENE_DEPTH_ALWAYS; break;
            case 6: batch.depth_compare = BTBH_GPU_SCENE_DEPTH_EQUAL; break;
            case 7: batch.stencil_reference = 1u; break;
            case 8:
                batch.stencil_compare = BTBH_GPU_SCENE_DEPTH_NOT_EQUAL;
                batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_KEEP;
                batch.stencil_reference = 1u;
                break;
            case 9: batch.stencil_fail = BTBH_GPU_SCENE_STENCIL_ZERO; break;
            case 10: batch.alpha_cutoff = 0.5f; break;
            case 11: batch.dug_by = (const BTBHGPUSdfTerrain *)(uintptr_t)0x40u; break;
            case 12: batch.surface_variant = BTBH_GPU_SCENE_SURFACE_DISSOLVE; break;
            case 13: batch.surface_variant = BTBH_GPU_SCENE_SURFACE_SHATTER; break;
            case 14: batch.animation_library = (BTBHGPUAnimationLibrary *)(uintptr_t)0x40u; break;
            default: batch.animation_pose = (BTBHGPUAnimationPose *)(uintptr_t)0x40u; break;
        }
        const char *problem = btbh_gpu_scene_prepass_problem(&batch);
        if (problem == NULL) {
            fprintf(stderr, "prepass refusal %d: accepted\n", field);
        }
        assert(problem != NULL);
        refused += 1u;
        /* Without the bit, nothing to refuse. */
        batch.flags2 = 0u;
        assert(btbh_gpu_scene_prepass_problem(&batch) == NULL);
    }
    /* The smallest cut-off above 0 is refused too. */
    flagged.alpha_cutoff = 1.0e-30f;
    assert(btbh_gpu_scene_prepass_problem(&flagged) != NULL);
    printf("prepass refusals: %u cases refuse a flagged batch, %u materials don't, and nothing refuses a batch without "
        "the bit\n", refused, allowed_count);
}

/* The prepass's run key (btbh_gpu_scene_batch_continues_prepass_run): every byte flipped in turn but the table's and the
   lift's pointers (the key follows them): the cull mode, the instance buffer, the billboard mode and the surface variant
   with its time and parameters break a run, every other field keeps it (the material, the geometry, the stencil, the
   other flags). Then the table and the lift by what the prepass binds: whether a table draws (the vertex shader), not
   which; whether a lift draws, and which. */
static void check_prepass_key(void) {
    static BTBHGPUTexture field;
    static BTBHGPUTexture maps;
    BTBHGPUSceneHeightLift lift_a;
    BTBHGPUSceneHeightLift lift_b;
    BTBHGPUSceneHeightLift flat;
    memset(&lift_a, 0, sizeof(lift_a));
    memset(&lift_b, 0, sizeof(lift_b));
    memset(&flat, 0, sizeof(flat));
    lift_a.heightfield = &field;
    lift_b.heightfield = &field;
    BTBHGPUSceneWorldDetailTable table_a;
    BTBHGPUSceneWorldDetailTable table_b;
    BTBHGPUSceneWorldDetailTable bare;
    memset(&table_a, 0, sizeof(table_a));
    memset(&table_b, 0, sizeof(table_b));
    memset(&bare, 0, sizeof(bare));
    table_a.map_layers = &maps;
    table_b.map_layers = &maps;
    table_b.seed_component = 2u;
    BTBHGPUSceneGeometryBatch base = run_batch();
    base.world_detail_table = &table_a;
    base.height_lift = &lift_a;
    base.surface_variant = BTBH_GPU_SCENE_SURFACE_GLINTS;
    assert(btbh_gpu_scene_batch_continues_prepass_run(&base, &base));
    /* (RFC 0028, 0.31.0: flags2 breaks too, by its HEIGHT_FADE bit, bit 7, which the flip by 0xa5 turns; its other bits
       keep the run, below.) */
    static const char *const key_fields[] = {
        "cull_mode", "instance_buffer", "billboard_mode", "surface_variant", "surface_time", "surface_parameters0",
        "surface_parameters1", "flags2",
    };
    uint32_t breaking = 0u;
    uint32_t keeping = 0u;
    for (size_t byte = 0u; byte < sizeof(BTBHGPUSceneGeometryBatch); ++byte) {
        const char *name = "padding";
        for (size_t field_index = 0u; field_index < RUN_FIELD_COUNT; ++field_index) {
            if (byte >= run_fields[field_index].offset &&
                byte < run_fields[field_index].offset + run_fields[field_index].size) {
                name = run_fields[field_index].name;
            }
        }
        if (strcmp(name, "world_detail_table") == 0 || strcmp(name, "height_lift") == 0) {
            continue;
        }
        bool expected = true;
        for (size_t key = 0u; key < sizeof(key_fields) / sizeof(key_fields[0]); ++key) {
            if (strcmp(name, key_fields[key]) == 0) {
                expected = false;
            }
        }
        BTBHGPUSceneGeometryBatch flipped = base;
        ((uint8_t *)&flipped)[byte] ^= 0xa5u;
        const bool forward = btbh_gpu_scene_batch_continues_prepass_run(&base, &flipped);
        const bool backward = btbh_gpu_scene_batch_continues_prepass_run(&flipped, &base);
        if (forward != expected || backward != expected) {
            fprintf(stderr, "prepass key: byte %u (%s): %s, expected %s\n", (unsigned)byte, name,
                forward ? "continues" : "breaks", expected ? "continues" : "breaks");
        }
        assert(forward == expected && backward == expected);
        if (expected) {
            keeping += 1u;
        } else {
            breaking += 1u;
        }
    }
    /* The table: another one that draws continues (the same vertex shader, nothing of it bound); one without maps
       (production_model.vert's), or none, breaks; none and one without maps are the same. */
    BTBHGPUSceneGeometryBatch other = base;
    other.world_detail_table = &table_b;
    assert(btbh_gpu_scene_batch_continues_prepass_run(&base, &other));
    other.world_detail_table = &bare;
    assert(!btbh_gpu_scene_batch_continues_prepass_run(&base, &other));
    other.world_detail_table = NULL;
    assert(!btbh_gpu_scene_batch_continues_prepass_run(&base, &other));
    BTBHGPUSceneGeometryBatch tableless = base;
    tableless.world_detail_table = &bare;
    assert(btbh_gpu_scene_batch_continues_prepass_run(&tableless, &other));
    /* The lift: another lift that draws breaks (its heightfield and block are bound), one without a heightfield or none
       breaks against a drawn one, and those two are the same. */
    other = base;
    other.height_lift = &lift_b;
    assert(!btbh_gpu_scene_batch_continues_prepass_run(&base, &other));
    other.height_lift = &flat;
    assert(!btbh_gpu_scene_batch_continues_prepass_run(&base, &other));
    BTBHGPUSceneGeometryBatch unlifted = base;
    unlifted.height_lift = NULL;
    assert(btbh_gpu_scene_batch_continues_prepass_run(&unlifted, &other));
    /* A chunk's walls (a table) and glass (none) over one buffer: two runs, whatever their materials. */
    BTBHGPUSceneGeometryBatch wall = base;
    wall.height_lift = NULL;
    BTBHGPUSceneGeometryBatch wall2 = wall;
    wall2.roughness = 0.9f;
    wall2.albedo_texture = (BTBHGPUTexture *)(uintptr_t)0x80u;
    wall2.flags2 ^= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0;
    BTBHGPUSceneGeometryBatch glass = wall;
    glass.world_detail_table = NULL;
    glass.emission_energy = 4.0f;
    assert(btbh_gpu_scene_batch_continues_prepass_run(&wall, &wall2));
    assert(!btbh_gpu_scene_batch_continues_prepass_run(&wall2, &glass));
    /* The shared run key (the shadow pass's, the cascades' source's) leaves the bit out: a flagged batch and its unflagged
       twin continue one run, with a cover too. The opaque pass's adds it while the prepass runs, and not with
       BTBH_GPU_SCENE_PREPASS=0; every other difference still breaks both. */
    BTBHGPUSceneGeometryBatch twin = wall;
    twin.flags2 = (uint8_t)(wall.flags2 & ~(uint32_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS);
    BTBHGPUSceneGeometryBatch flagged = twin;
    flagged.flags2 = (uint8_t)(twin.flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS);
    BTBHGPUSceneCover cover;
    memset(&cover, 0, sizeof(cover));
    cover.layers[0].amount = 0.5f;
    for (uint32_t covered = 0u; covered < 2u; ++covered) {
        const BTBHGPUSceneCover *layers = covered == 1u ? &cover : NULL;
        assert(btbh_gpu_scene_batch_continues_run(&twin, &flagged, layers));
        assert(btbh_gpu_scene_batch_continues_run(&flagged, &twin, layers));
        assert(btbh_gpu_scene_batch_continues_opaque_run(&twin, &flagged, layers, false, false));
        assert(btbh_gpu_scene_batch_continues_opaque_run(&flagged, &twin, layers, false, false));
        assert(!btbh_gpu_scene_batch_continues_opaque_run(&twin, &flagged, layers, true, false));
        assert(!btbh_gpu_scene_batch_continues_opaque_run(&flagged, &twin, layers, true, false));
        assert(btbh_gpu_scene_batch_continues_opaque_run(&flagged, &flagged, layers, true, false));
        assert(btbh_gpu_scene_batch_continues_opaque_run(&twin, &twin, layers, true, false));
        BTBHGPUSceneGeometryBatch rough = flagged;
        rough.roughness = 0.25f;
        assert(!btbh_gpu_scene_batch_continues_run(&twin, &rough, layers));
        assert(!btbh_gpu_scene_batch_continues_opaque_run(&flagged, &rough, layers, false, false));
        assert(!btbh_gpu_scene_batch_continues_opaque_run(&flagged, &rough, layers, true, false));
        BTBHGPUSceneGeometryBatch other_bit = flagged;
        other_bit.flags2 = (uint8_t)(flagged.flags2 ^ BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES);
        assert(!btbh_gpu_scene_batch_continues_run(&flagged, &other_bit, layers));
    }
    /* RFC 0028 (0.31.0): the height fade's bit. The shared key leaves it out (the shadow passes and the cascades' sources
       draw a faded batch whole), so a faded batch and its unfaded twin continue one shadow run; the opaque key compares
       it always (with the prepass or without: the faded batch draws at EQUAL or from a _fade file), and so does the
       prepass's (production_prepass_fade.frag and its block). The prepass key's other flags2 bits keep a run. */
    BTBHGPUSceneGeometryBatch unfaded = wall;
    unfaded.flags2 = (uint8_t)(wall.flags2 & ~(uint32_t)BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE);
    BTBHGPUSceneGeometryBatch faded = unfaded;
    faded.flags2 = (uint8_t)(unfaded.flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE);
    for (uint32_t covered = 0u; covered < 2u; ++covered) {
        const BTBHGPUSceneCover *layers = covered == 1u ? &cover : NULL;
        assert(btbh_gpu_scene_batch_continues_run(&unfaded, &faded, layers));
        assert(btbh_gpu_scene_batch_continues_run(&faded, &unfaded, layers));
        for (uint32_t prepass = 0u; prepass < 2u; ++prepass) {
            assert(!btbh_gpu_scene_batch_continues_opaque_run(&unfaded, &faded, layers, prepass == 1u, false));
            assert(!btbh_gpu_scene_batch_continues_opaque_run(&faded, &unfaded, layers, prepass == 1u, false));
            assert(btbh_gpu_scene_batch_continues_opaque_run(&faded, &faded, layers, prepass == 1u, false));
        }
    }
    assert(!btbh_gpu_scene_batch_continues_prepass_run(&unfaded, &faded));
    assert(!btbh_gpu_scene_batch_continues_prepass_run(&faded, &unfaded));
    assert(btbh_gpu_scene_batch_continues_prepass_run(&faded, &faded));
    BTBHGPUSceneGeometryBatch faded_other_bits = faded;
    faded_other_bits.flags2 ^= (uint8_t)(BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 | BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS |
        BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK);
    assert(btbh_gpu_scene_batch_continues_prepass_run(&faded, &faded_other_bits));
    printf("prepass key: %u bytes break a run, %u keep it (the table and the lift by what draws); the shared key ignores "
        "the bit, the opaque key compares it while the prepass runs; the height fade's bit parts the opaque and prepass "
        "runs, not the shared one\n", breaking, keeping);
}

/* ---- RFC 0019 (0.21.x): BEFORE_VOLUMES's refusals and run key ---- */

/* What may carry BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES (btbh_gpu_scene_before_volumes_problem): any batch the
   transparent pass draws, but with IN_VOLUMES; not an opaque or a refracting batch. A batch without the bit is never
   refused for them. Then the run key: the shared key leaves the bit out (the shadow pass, the cascades' source, and a
   frame that draws no volumes, which draws a flagged batch as it draws it unflagged), and the geometry passes' key
   compares it while a view draws its flagged batches apart. */
static void check_before_volumes(void) {
    BTBHGPUSceneGeometryBatch layer = opaque(0u, 1u);
    layer.transparency_enabled = 1u;
    layer.unlit_enabled = 1u;
    layer.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES;
    assert(btbh_gpu_scene_before_volumes_problem(&layer) == NULL);
    assert(btbh_gpu_scene_before_volumes_problem(NULL) == NULL);
    /* Allowed: every transparent kind (lit or unlit, each blend, the particles, the cover, the cascades' look, a table,
       a lift, a stencil, LESS_EQUAL, the prepass's bit, which the prepass refuses on its own). */
    static BTBHGPUTexture texture;
    static BTBHGPUSceneWorldDetailTable table;
    static BTBHGPUSceneHeightLift lift;
    table.map_layers = &texture;
    lift.heightfield = &texture;
    uint32_t allowed = 0u;
    for (int kind = 0; kind < 14; ++kind) {
        BTBHGPUSceneGeometryBatch batch = layer;
        switch (kind) {
            case 0: batch.unlit_enabled = 0u; break;
            case 1: batch.transparency_enabled = 0u; batch.blend_mode = BTBH_GPU_SCENE_BLEND_ADDITIVE; break;
            case 2: batch.transparency_enabled = 0u; batch.blend_mode = BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA; break;
            case 3: batch.transparency_enabled = 0u; batch.blend_mode = BTBH_GPU_SCENE_BLEND_MULTIPLIED; break;
            case 4: batch.surface_variant = BTBH_GPU_SCENE_SURFACE_SOFT_PARTICLE; break;
            case 5: batch.surface_variant = BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE; batch.unlit_enabled = 0u; break;
            case 6: batch.flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1; batch.unlit_enabled = 0u; break;
            case 7: batch.flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK; break;
            case 8: batch.world_detail_table = &table; break;
            case 9: batch.height_lift = &lift; break;
            case 10: batch.stencil_reference = 1u; break;
            case 11: batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL; break;
            case 12: batch.flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS; break;
            default: batch.surface_variant = BTBH_GPU_SCENE_SURFACE_WATER; batch.unlit_enabled = 0u; break;
        }
        assert(btbh_gpu_scene_before_volumes_problem(&batch) == NULL);
        allowed += 1u;
    }
    /* Refused, each alone: opaque (its blend ALPHA without transparency, unlit or lit), refracting, IN_VOLUMES. */
    uint32_t refused = 0u;
    for (int field = 0; field < 5; ++field) {
        BTBHGPUSceneGeometryBatch batch = layer;
        const char *expected = NULL;
        switch (field) {
            case 0: batch.transparency_enabled = 0u; expected = "the opaque pass draws this batch"; break;
            case 1: batch.transparency_enabled = 0u; batch.unlit_enabled = 0u;
                expected = "the opaque pass draws this batch"; break;
            case 2: batch.surface_variant = BTBH_GPU_SCENE_SURFACE_REFRACT; expected = "refracting"; break;
            case 3: batch.surface_variant = BTBH_GPU_SCENE_SURFACE_REFRACT; batch.transparency_enabled = 0u;
                expected = "refracting"; break;
            default: batch.flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES; expected = "IN_VOLUMES"; break;
        }
        const char *problem = btbh_gpu_scene_before_volumes_problem(&batch);
        if (problem == NULL || strstr(problem, expected) == NULL) {
            fprintf(stderr, "before volumes: case %d: %s\n", field, problem != NULL ? problem : "(accepted)");
        }
        assert(problem != NULL && strstr(problem, expected) != NULL);
        /* Without the bit the same batch is never refused for it. */
        batch.flags2 &= (uint8_t)~(uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES;
        assert(btbh_gpu_scene_before_volumes_problem(&batch) == NULL);
        refused += 1u;
    }
    /* The run key: a flagged layer and its unflagged twin continue one run in the shared key (with a cover too) and in
       the geometry passes' key unless the view draws its flagged batches apart; every other difference breaks both. */
    BTBHGPUSceneGeometryBatch twin = layer;
    twin.flags2 = 0u;
    BTBHGPUSceneCover cover;
    memset(&cover, 0, sizeof(cover));
    cover.layers[1].amount = 0.5f;
    for (uint32_t covered = 0u; covered < 2u; ++covered) {
        const BTBHGPUSceneCover *layers = covered == 1u ? &cover : NULL;
        for (uint32_t prepass = 0u; prepass < 2u; ++prepass) {
            assert(btbh_gpu_scene_batch_continues_run(&twin, &layer, layers));
            assert(btbh_gpu_scene_batch_continues_run(&layer, &twin, layers));
            assert(btbh_gpu_scene_batch_continues_opaque_run(&twin, &layer, layers, prepass == 1u, false));
            assert(btbh_gpu_scene_batch_continues_opaque_run(&layer, &twin, layers, prepass == 1u, false));
            assert(!btbh_gpu_scene_batch_continues_opaque_run(&twin, &layer, layers, prepass == 1u, true));
            assert(!btbh_gpu_scene_batch_continues_opaque_run(&layer, &twin, layers, prepass == 1u, true));
            assert(btbh_gpu_scene_batch_continues_opaque_run(&layer, &layer, layers, prepass == 1u, true));
            assert(btbh_gpu_scene_batch_continues_opaque_run(&twin, &twin, layers, prepass == 1u, true));
            BTBHGPUSceneGeometryBatch tinted = layer;
            tinted.albedo_green = 7u;
            assert(!btbh_gpu_scene_batch_continues_run(&layer, &tinted, layers));
            assert(!btbh_gpu_scene_batch_continues_opaque_run(&layer, &tinted, layers, prepass == 1u, false));
            assert(!btbh_gpu_scene_batch_continues_opaque_run(&layer, &tinted, layers, prepass == 1u, true));
            BTBHGPUSceneGeometryBatch other_bit = layer;
            other_bit.flags2 = (uint8_t)(layer.flags2 ^ BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK);
            assert(!btbh_gpu_scene_batch_continues_run(&layer, &other_bit, layers));
        }
    }
    printf("before volumes: %u transparent kinds take the bit, %u batches refused it (opaque, refracting, IN_VOLUMES); "
        "the shared key ignores it, the geometry passes' key compares it while a view draws the flagged batches "
        "apart\n", allowed, refused);
}

/* RFC 0014: a view's clip line, in output pixels, as the planes its passes test (btbh_gpu_scene_view_planes): a point
   on the view's side of the line in pixels is on its side in clip space and in UV units, at any render size; the line
   is widened by a quarter of a render pixel; a zero clip gives zero planes. */
static float clip_side(const float plane[4], float x, float y, float width, float height) {
    const float x_ndc = 2.0f * x / width - 1.0f;
    const float y_ndc = 1.0f - 2.0f * y / height;
    /* (w = 1, and any w > 0 keeps the sign.) */
    return plane[0] * x_ndc + plane[1] * y_ndc + plane[2];
}

static float uv_side(const float plane[4], float x, float y, float width, float height) {
    return plane[1] * (x / width) + plane[2] * (y / height) + plane[3];
}

static void check_view_planes(void) {
    float clip_plane[4];
    float uv_plane[4];
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    btbh_gpu_scene_view_planes(zero, 1920u, 1080u, 1920u, 1080u, clip_plane, uv_plane);
    for (int index = 0; index < 4; ++index) {
        assert(clip_plane[index] == 0.0f && uv_plane[index] == 0.0f);
    }
    /* A vertical split at x = 960 of a 1920 x 1080 frame rendered at 1280 x 720: the right half (1, 0, -960). The
       widening is a quarter of a render pixel, 0.375 output pixels. */
    const float right[3] = {1.0f, 0.0f, -960.0f};
    btbh_gpu_scene_view_planes(right, 1920u, 1080u, 1280u, 720u, clip_plane, uv_plane);
    assert(clip_plane[3] == 0.0f && uv_plane[0] == 0.0f);
    assert(fabsf(clip_side(clip_plane, 961.0f, 500.0f, 1920.0f, 1080.0f) - (1.0f + 0.375f)) < 1.0e-3f);
    assert(clip_side(clip_plane, 959.7f, 10.0f, 1920.0f, 1080.0f) > 0.0f);
    assert(clip_side(clip_plane, 959.5f, 10.0f, 1920.0f, 1080.0f) < 0.0f);
    assert(fabsf(uv_side(uv_plane, 961.0f, 500.0f, 1920.0f, 1080.0f) - 1.375f) < 1.0e-3f);
    /* The complementary half overlaps it by half a render pixel (0.75 output pixels) across the line. */
    const float left[3] = {-1.0f, 0.0f, 960.0f};
    float left_clip[4];
    float left_uv[4];
    btbh_gpu_scene_view_planes(left, 1920u, 1080u, 1280u, 720u, left_clip, left_uv);
    for (float x = 950.0f; x < 970.0f; x += 0.0625f) {
        const bool in_right = clip_side(clip_plane, x, 300.0f, 1920.0f, 1080.0f) >= 0.0f;
        const bool in_left = clip_side(left_clip, x, 300.0f, 1920.0f, 1080.0f) >= 0.0f;
        assert(in_right || in_left);
        if (fabsf(fabsf(x - 960.0f) - 0.375f) < 0.01f) {
            /* (On the widened edge itself float rounding decides.) */
            continue;
        }
        assert((in_right && in_left) == (fabsf(x - 960.0f) < 0.375f));
        assert(in_right == (uv_side(uv_plane, x, 300.0f, 1920.0f, 1080.0f) >= 0.0f));
        assert(in_left == (uv_side(left_uv, x, 300.0f, 1920.0f, 1080.0f) >= 0.0f));
    }
    /* A diagonal at 30 degrees through the middle: away from the line, the same side in pixels, clip space and UV
       units. */
    const float c = cosf(0.5235988f);
    const float s = sinf(0.5235988f);
    const float diagonal[3] = {c, s, -(c * 960.0f + s * 540.0f)};
    btbh_gpu_scene_view_planes(diagonal, 1920u, 1080u, 1920u, 1080u, clip_plane, uv_plane);
    for (float y = 0.5f; y < 1080.0f; y += 37.0f) {
        for (float x = 0.5f; x < 1920.0f; x += 41.0f) {
            const float pixels = diagonal[0] * x + diagonal[1] * y + diagonal[2];
            if (fabsf(pixels) < 0.5f) {
                continue;
            }
            assert((pixels >= 0.0f) == (clip_side(clip_plane, x, y, 1920.0f, 1080.0f) >= 0.0f));
            assert((pixels >= 0.0f) == (uv_side(uv_plane, x, y, 1920.0f, 1080.0f) >= 0.0f));
        }
    }
    /* A fifth of a pixel out across the line (along its normal), still in; a third of a pixel out, not. */
    assert(clip_side(clip_plane, 960.0f - 0.2f * c, 540.0f - 0.2f * s, 1920.0f, 1080.0f) > 0.0f);
    assert(clip_side(clip_plane, 960.0f - 0.33f * c, 540.0f - 0.33f * s, 1920.0f, 1080.0f) < 0.0f);
    printf("scene views: the clip line as planes in clip space and UV units, widened by a quarter render pixel\n");
}

int main(void) {
    memset(&model, 0, sizeof(model));
    model.minimum[0] = -1.0f;
    model.minimum[1] = -1.0f;
    model.minimum[2] = -1.0f;
    model.maximum[0] = 1.0f;
    model.maximum[1] = 1.0f;
    model.maximum[2] = 1.0f;
    memset(&mesh, 0, sizeof(mesh));

    float view_projection[16];
    perspective(view_projection);
    uint32_t order[16];

    /* Far to near, as given: drawn near to far. Off to the side doesn't matter, only the depth. */
    const uint32_t far = add_instance(0.0f, 0.0f, -30.0f, 1.0f);
    const uint32_t middle = add_instance(25.0f, 0.0f, -20.0f, 1.0f);
    const uint32_t near = add_instance(0.0f, -3.0f, -10.0f, 1.0f);
    {
        const BTBHGPUSceneGeometryBatch batches[3] = {
            opaque(far, 1u), opaque(middle, 1u), opaque(near, 1u),
        };
        const uint32_t expected[3] = {2u, 1u, 0u};
        assert_order(order, order_of(batches, NULL, 3u, view_projection, order), expected, 3u);
    }

    /* Equal depths keep the order given (stable), behind and ahead of others. */
    const uint32_t near_twin = add_instance(-4.0f, 2.0f, -10.0f, 1.0f);
    {
        const BTBHGPUSceneGeometryBatch batches[4] = {
            opaque(far, 1u), opaque(near_twin, 1u), opaque(middle, 1u), opaque(near, 1u),
        };
        const uint32_t expected[4] = {1u, 3u, 2u, 0u};
        assert_order(order, order_of(batches, NULL, 4u, view_projection, order), expected, 4u);
    }

    /* A batch sorts by its instances' mean depth: 10 and 30 make 20, between 15 and 25 (its nearest
       instance would sort it first, its farthest last). */
    {
        const uint32_t pair = add_instance(0.0f, 0.0f, -30.0f, 2.0f);
        const uint32_t pair_near = add_instance(0.0f, 0.0f, -10.0f, 0.5f);
        assert(pair_near == pair + 1u);
        const uint32_t at15 = add_instance(0.0f, 0.0f, -15.0f, 1.0f);
        const uint32_t at25 = add_instance(0.0f, 0.0f, -25.0f, 1.0f);
        const BTBHGPUSceneGeometryBatch batches[3] = {
            opaque(at25, 1u), opaque(pair, 2u), opaque(at15, 1u),
        };
        const uint32_t expected[3] = {2u, 1u, 0u};
        assert_order(order, order_of(batches, NULL, 3u, view_projection, order), expected, 3u);
    }

    /* The geometry's bounds count, not just the instance's origin: a model centred 25 units deeper. */
    {
        BTBHGPUModel deep = model;
        deep.minimum[2] = -26.0f;
        deep.maximum[2] = -24.0f;
        BTBHGPUSceneGeometryBatch batches[2] = {opaque(near, 1u), opaque(middle, 1u)};
        batches[0].model = &deep; /* centre at z = -35 */
        const uint32_t expected[2] = {1u, 0u};
        assert_order(order, order_of(batches, NULL, 2u, view_projection, order), expected, 2u);
    }

    /* A custom mesh sorts by its vertices' bounds; without valid bounds it keeps its place. */
    {
        mesh.minimum[0] = -1.0f;
        mesh.minimum[1] = -1.0f;
        mesh.minimum[2] = -1.0f;
        mesh.maximum[0] = 1.0f;
        mesh.maximum[1] = 1.0f;
        mesh.maximum[2] = 1.0f;
        mesh.bounds_valid = true;
        BTBHGPUSceneGeometryBatch batches[3] = {opaque(far, 1u), opaque(middle, 1u), opaque(near, 1u)};
        batches[0].kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
        batches[0].model = NULL;
        batches[0].custom_mesh = &mesh;
        const uint32_t sorted[3] = {2u, 1u, 0u};
        assert_order(order, order_of(batches, NULL, 3u, view_projection, order), sorted, 3u);
        mesh.bounds_valid = false;
        const uint32_t kept[3] = {0u, 2u, 1u};
        assert_order(order, order_of(batches, NULL, 3u, view_projection, order), kept, 3u);
    }

    /* Transparent, refracting and hidden batches aren't in the opaque pass at all; they don't split runs. */
    {
        BTBHGPUSceneGeometryBatch batches[6] = {
            opaque(far, 1u), opaque(middle, 1u), opaque(near, 1u),
            opaque(near, 1u), opaque(near, 1u), opaque(near, 1u),
        };
        batches[1].transparency_enabled = 1u;
        batches[3].blend_mode = BTBH_GPU_SCENE_BLEND_ADDITIVE;
        batches[4].transparency_enabled = 1u;
        batches[4].surface_variant = BTBH_GPU_SCENE_SURFACE_REFRACT;
        const uint8_t visibility[6] = {1u, 1u, 1u, 1u, 1u, 0u};
        const uint32_t expected[2] = {2u, 0u};
        assert_order(order, order_of(batches, visibility, 6u, view_projection, order), expected, 2u);
    }

    /* Batches whose picture depends on what was drawn before keep their place, and nothing crosses them:
       depth compares other than LESS, stencil writes and tests, KEEP_ORDER, persistent instances. */
    {
        BTBHGPUInstanceBuffer persistent;
        memset(&persistent, 0, sizeof(persistent));
        for (uint32_t pin = 0u; pin < 8u; ++pin) {
            /* far, near, [pinned far], far, near: each run sorts on its own. */
            BTBHGPUSceneGeometryBatch batches[5] = {
                opaque(far, 1u), opaque(near, 1u), opaque(far, 1u), opaque(far, 1u), opaque(near, 1u),
            };
            BTBHGPUSceneGeometryBatch *pinned = &batches[2];
            switch (pin) {
                case 0u: pinned->depth_compare = BTBH_GPU_SCENE_DEPTH_ALWAYS; break;
                case 1u: pinned->depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL; break;
                case 2u: pinned->depth_compare = BTBH_GPU_SCENE_DEPTH_GREATER; break;
                case 3u: pinned->stencil_reference = 1u; break; /* writes its reference */
                case 4u:
                    pinned->stencil_reference = 1u;
                    pinned->stencil_mask = 0xffu;
                    pinned->stencil_compare = BTBH_GPU_SCENE_DEPTH_NOT_EQUAL;
                    pinned->stencil_pass = BTBH_GPU_SCENE_STENCIL_KEEP;
                    break;
                case 5u: pinned->flags = BTBH_GPU_SCENE_BATCH_KEEP_ORDER; break;
                case 6u: pinned->instance_buffer = &persistent; pinned->first_instance = 0u; break;
                default: pinned->flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW; break; /* sorts */
            }
            const uint32_t kept[5] = {1u, 0u, 2u, 4u, 3u};
            const uint32_t sorted[5] = {1u, 4u, 0u, 2u, 3u};
            assert_order(
                order,
                order_of(batches, NULL, 5u, view_projection, order),
                pin < 7u ? kept : sorted,
                5u
            );
        }
    }

    /* FRONT_TO_BACK_LESS_EQUAL: LESS_EQUAL batches sort too, together with LESS ones; KEEP_ORDER and the
       other compares still keep their place. */
    {
        /* far, [LESS_EQUAL near], [LESS_EQUAL far], far, near */
        BTBHGPUSceneGeometryBatch batches[5] = {
            opaque(far, 1u), opaque(near, 1u), opaque(far, 1u), opaque(far, 1u), opaque(near, 1u),
        };
        batches[1].depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
        batches[2].depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
        const uint32_t kept[5] = {0u, 1u, 2u, 4u, 3u};
        assert_order(order, order_of(batches, NULL, 5u, view_projection, order), kept, 5u);
        move_less_equal = true;
        const uint32_t sorted[5] = {1u, 4u, 0u, 2u, 3u};
        assert_order(order, order_of(batches, NULL, 5u, view_projection, order), sorted, 5u);
        batches[2].flags = BTBH_GPU_SCENE_BATCH_KEEP_ORDER;
        const uint32_t pinned[5] = {1u, 0u, 2u, 4u, 3u};
        assert_order(order, order_of(batches, NULL, 5u, view_projection, order), pinned, 5u);
        batches[2].flags = 0u;
        batches[2].depth_compare = BTBH_GPU_SCENE_DEPTH_GREATER;
        assert_order(order, order_of(batches, NULL, 5u, view_projection, order), pinned, 5u);
        move_less_equal = false;
    }

    /* Behind the camera (negative depth) comes first; an orthographic view sorts by clip z. */
    {
        const uint32_t behind = add_instance(0.0f, 0.0f, 5.0f, 1.0f);
        const BTBHGPUSceneGeometryBatch batches[4] = {
            opaque(far, 1u), opaque(near, 1u), opaque(behind, 1u), opaque(middle, 1u),
        };
        const uint32_t expected[4] = {2u, 1u, 3u, 0u};
        assert_order(order, order_of(batches, NULL, 4u, view_projection, order), expected, 4u);
        float ortho[16];
        orthographic(ortho);
        assert_order(order, order_of(batches, NULL, 4u, ortho, order), expected, 4u);
    }

    /* Many batches (the merge sort past its insertion runs): ascending, ties in the order given. */
    {
        enum { MANY = 40 };
        BTBHGPUSceneGeometryBatch batches[MANY];
        const uint32_t firsts[3] = {far, middle, near};
        for (uint32_t index = 0u; index < MANY; ++index) {
            batches[index] = opaque(firsts[(index * 7u) % 3u], 1u);
        }
        uint32_t many_order[MANY];
        uint64_t scratch[2 * MANY];
        const uint32_t count = btbh_gpu_scene_opaque_order(
            batches, NULL, MANY, &instances[0][0], view_projection, false, many_order, scratch);
        assert(count == MANY);
        for (uint32_t index = 1u; index < MANY; ++index) {
            const uint32_t previous = many_order[index - 1u];
            const uint32_t current = many_order[index];
            const float previous_z = instances[batches[previous].first_instance][14];
            const float current_z = instances[batches[current].first_instance][14];
            assert(previous_z > current_z || (previous_z == current_z && previous < current));
        }
    }

    /* The procedural detail's parameters: a pattern rounds to the nearest whole number, as the shader rounds it. */
    {
        typedef struct DetailCase {
            float parameters[4];
            bool accepted;
            const char *what;
        } DetailCase;
        const DetailCase cases[] = {
            { { 0.0f, 0.0f, 0.0f, 0.0f }, true, "a zeroed batch" },
            { { 0.3f, 0.02f, 0.0f, 0.0f }, true, "none ignores x, y and z" },
            { { 0.0f, 0.0f, 0.0f, 0.49f }, true, "0.49 is none" },
            { { 0.2f, 0.02f, 3.0f, 1.0f }, true, "the ground" },
            { { 0.0f, 0.0f, 6.0f, 3.0f }, true, "a facade with x = y = 0 (0.6.0's preview of pattern 7)" },
            { { 0.07f, 0.0f, 6.0f, 3.0f }, true, "a facade" },
            { { 0.0f, 0.0f, 0.0f, 3.0f }, false, "a facade with z 0" },
            { { 0.0f, 0.0f, 1.0f, 6.0f }, true, "a lamp's lens" },
            { { 0.0f, 0.0f, 0.0f, 6.0f }, false, "a lamp's lens with z 0" },
            { { 0.0f, 0.0f, 1.0f, 6.49f }, true, "6.49 is a lamp's lens" },
            { { 0.0f, 0.0f, 0.0f, 7.0f }, true, "pattern 7" },
            { { -0.0f, -0.0f, -0.0f, 7.0f }, true, "pattern 7 with negative zeros" },
            { { 0.0f, 0.0f, 0.0f, 6.5f }, true, "6.5 is pattern 7" },
            { { 0.0f, 0.0f, 1.0f, 6.5f }, false, "6.5 with z set" },
            { { 0.0f, 0.0f, 6.0f, 7.0f }, false, "pattern 7 with z 6" },
            { { 0.07f, 0.0f, 0.0f, 7.0f }, false, "pattern 7 with x set" },
            { { 0.0f, 0.01f, 0.0f, 7.0f }, false, "pattern 7 with y set" },
            { { 0.0f, 0.0f, -1.0f, 7.0f }, false, "pattern 7 with a negative z" },
            { { 0.0f, 0.0f, 0.0f, 7.25f }, false, "past 7" },
            { { 0.0f, 0.0f, 1.0f, 8.0f }, false, "pattern 8" },
            { { 0.0f, 0.0f, 1.0f, -0.25f }, false, "a negative pattern" },
            { { 0.0f, 0.0f, 0.0f, NAN }, false, "a NaN pattern" },
            { { NAN, 0.0f, 0.0f, 7.0f }, false, "pattern 7 with a NaN x" },
            { { 0.2f, 0.02f, INFINITY, 1.0f }, false, "an infinite z" },
        };
        for (size_t index = 0u; index < sizeof(cases) / sizeof(cases[0]); ++index) {
            const bool accepted = btbh_gpu_scene_detail_parameters_valid(cases[index].parameters);
            if (accepted != cases[index].accepted) {
                fprintf(stderr, "detail parameters: %s %s\n", cases[index].what,
                    accepted ? "accepted" : "refused");
            }
            assert(accepted == cases[index].accepted);
        }
        printf("detail parameters: %u cases (pattern 7 only with x, y and z at 0; nothing past 7)\n",
            (unsigned)(sizeof(cases) / sizeof(cases[0])));
    }

    /* RFC 0012: a lifted batch's centres are lifted by its heightfield's CPU heights where they stand. A camera
       looking straight down (clip w is the height below it): of two batches at y = -10 and -5, the first is lifted by
       a field that rises along x to 7 under it, so it sorts first (-3). Without its heightfield it keeps y = -10. */
    {
        float down[16];
        memset(down, 0, sizeof(down));
        down[0] = 1.0f;
        down[6] = 1.0f;
        down[9] = 0.5f;
        down[7] = -1.0f;  /* row 3: w = -y */
        const uint32_t low = add_instance(4.0f, -10.0f, 0.0f, 1.0f);
        const uint32_t high = add_instance(-4.0f, -5.0f, 0.0f, 1.0f);
        /* A 2 x 2 field over x in [-8, 8] (texel centres at -4 and 4): heights 0 at x = -4, 7 at x = 4. */
        static float heights[4] = { 0.0f, 7.0f, 0.0f, 7.0f };
        BTBHGPUTexture field;
        memset(&field, 0, sizeof(field));
        field.width = 2u;
        field.height = 2u;
        field.heights = heights;
        BTBHGPUSceneHeightLift lift;
        memset(&lift, 0, sizeof(lift));
        lift.heightfield = &field;
        lift.world_to_uv[0] = 1.0f / 16.0f;
        lift.world_to_uv[1] = 1.0f / 16.0f;
        lift.world_to_uv[2] = 0.5f;
        lift.world_to_uv[3] = 0.5f;
        BTBHGPUSceneGeometryBatch batches[2] = { opaque(low, 1u), opaque(high, 1u) };
        const uint32_t unlifted[2] = { 1u, 0u };
        assert_order(order, order_of(batches, NULL, 2u, down, order), unlifted, 2u);
        batches[0].height_lift = &lift;
        const uint32_t lifted[2] = { 0u, 1u };
        assert_order(order, order_of(batches, NULL, 2u, down, order), lifted, 2u);
        /* height_scale and height_offset: 7 * 0.5 - 1 = 2.5 under it, -7.5: back behind. */
        lift.height_scale = 0.5f;
        lift.height_offset = -1.0f;
        assert_order(order, order_of(batches, NULL, 2u, down, order), unlifted, 2u);
        lift.heightfield = NULL;
        assert_order(order, order_of(batches, NULL, 2u, down, order), unlifted, 2u);
        printf("height lift: a lifted batch sorts by its lifted centre\n");
    }

    check_run_key();
    check_prepass_refusals();
    check_prepass_key();
    check_before_volumes();
    check_view_planes();

    printf("scene opaque order test passed\n");
    return 0;
}
