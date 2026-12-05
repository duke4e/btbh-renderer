# RFC 0024: Culling in the renderer: draws hidden behind the city, skipped by a test against an earlier frame's depth

- **Status:** Closed: neither (2026-12-05), after phase 0's first run. v2 ran the probe (`diag/occlusion-probe`
  e4b64d24) on its desktop at phone Low: nothing to cull at its cameras (the outcome below), so neither A nor B is
  built. The design stays here for a later camera or city that hides more. Drafted 2026-12-04, v2's answers the same day
  ("Decisions (v2, 2026-12-04)", at the end).
- **Requested by:** Be The Bullet Hell v2: occlusion culling of its kit chunks, after its phone round (Xiaomi 12X,
  Adreno 650, phone Low, renderer 0.25.0). Its far cut's commit (`95737eb8`) says what is left: "Stage 2's bigger saving
  [...] is behind its towers: occlusion culling's, the renderer's later item."
- **Affects:**
  - Be The Bullet Hell v2 adopts it (opt-in: a window setting, a visibility byte value per batch, a box per batch).
  - Be The Bullet Hell (v1, Swift), CHIMERA and Tyrian3D change nothing.
  - Additive: three calls, four structs, a visibility byte value (2) that is refused today, a `HAS_` macro. No struct
    grows; the batch keeps its 288 bytes and its last spare byte, which CHIMERA uses as a private mark ("What exists
    today").
  - Shaders: one new file, `production_occlusion_depth.frag` (127 to 128, with a metallib).
- **Issue:** none yet.
- **Depends on:** nothing built. Ordered with:
  - **RFC 0011 phase 2** (draw lists through indirect draws; accepted, not built): option B's draws are its lists; A
    doesn't need them.
  - **RFC 0015 phase 1b** (the frame thread; accepted, not built): with it the tests leave the host's thread, and the
    read-back is a frame older.
  - **RFC 0016** (the depth prepass, 0.20.0): a culled batch leaves it too. **RFC 0014** (views): a test per view.
  - **0.27.0's phone TAAU:** its box projection (bend, near-plane clip) and geometry bounds (per-joint boxes), reused.
- **Sources:** master `8574b0fb` (v0.28.0). Short names: `scene.c`, `canvas.c`, `window.c`, `internal.h` for
  `src/gpu/btbh_gpu_*`, `btbh_gpu.h` for `include/btbh_gpu/btbh_gpu.h`; SDL is `external/SDL` at `release-3.4.22`
  (`4efb4a0d`). v2 is BTBH main `aece8af6`, paths under `v2/crates/`; CHIMERA is RTS main `bb001c02`. Both read only.
  v2's phone numbers are from the coordinator's notes on its phone round and its far cut's commit. Every cost marked
  "estimate" is not measured.
- **Number:** 0024, held for culling since RFC 0025.

## Outcome (phase 0, 2026-12-05): neither

v2's desktop run of the probe (its branch `diag/n65-occlusion-probe` 2dd9ced54, `BTBH_PHONE_LOW=1`, 42 runs of 600
frames): the yield is nil, so the decision table's "neither" (under 10 % of the city's draws) holds without the phone's
M1-M7. The yield is the cameras' and the city's, not the GPU's: the phone's frames are the same.

- **Yield:** stage 2 at rest 0 of 662 kit draws culled; pans and the kaiju's camera 0-2.2 draws; chunk boxes 0 in every
  scene; instances 0-4.3 %. M9 (v2's height-field test, no latency) 0 chunks hidden. Nearly every chunk's box reaches
  past the screen's edge (the probe leaves such a box untested), and at v2's cameras the city behind its towers is
  rarely hidden whole.
- **Correctness:** read-backs usable in 25,072 of 25,200 frames, 1-4 frames old; culling against `DRY_RUN` changed 0.000
  % of the pixels (M9 too), captures repeating bit for bit; no magenta behind the kaiju or where it digs.
- **Cost:** 0.3-0.45 us a candidate (about three times the estimate) and the coarse levels 0.16-0.31 ms a new read-back:
  over the 0.3 ms bar on the desktop already.
- **What the probe met in v2's frames** (kept for a phase 1, if one ever comes): the automatic holes made every
  read-back unusable (nine static transient draws a frame with spheres over 30 cells reaching the near plane; v2 ran
  `NO_AUTO_HOLES` with its own movers); a turret tower's bind-pose bounds (+-240 x 403 at scale 1) made an 800-cell hole
  (v2 passed stand-pose extents); a hole wholly off screen but across the near plane still made a read-back unusable (v2
  dropped holes outside the frustum). A phase 1 would take holes from posed bounds, test them against the frustum first,
  and keep transient spheres out of the holes.
- **v2's own find:** 216-449 kit draws a frame (a third to a half) have their (chunk, mesh) box wholly outside the
  frustum; v2 tests whole chunks only. A per-draw frustum test on those boxes, in v2, should save about 1.2-1.9 ms of
  stage 2's main pass on the phone with no renderer change. v2 does it next; the phone (the Mac session) measures it and
  M8 (the Adreno's fixed cost a draw, 64 x 64 chunks against 32).

## Summary

- **What:** a batch the host marks as a candidate (its visibility byte 2, "drawn unless occluded") and gives a world box
  is left out of a view's geometry passes when that box, projected into an earlier frame's view, lies behind that
  frame's depth everywhere it would cover. Everything else draws as today.
- **The depth:** after the opaque pass, one fragment pass reduces the scene's depth to an RG32F texture of 1/8 the
  render size (each texel the farthest and the nearest depth of its 8 x 8 pixels), and a copy pass downloads it: 146 KiB
  at v2's phone Low. One for the frame, whatever the views.
- **No stall:** a ring of download buffers (frames in flight plus one), each with its frame's fence. A present takes
  the newest signalled one (`SDL_QueryGPUFence`; it never waits), 2-3 frames old on Android; the CPU builds the levels.
- **The test:** per candidate and per view, at the present's start: the box bent and projected with the old frame's
  view-projection; culled when every texel under its rectangle, grown by a parallax margin, is nearer than the box's
  nearest point. Per batch, not per instance.
- **Camera motion:** turning the camera changes no occlusion, only moving the eye does. The rectangle grows by the
  parallax that the eye's move gives the nearest depth under it; a move past `cut_distance`, a temporal reset or a
  host's reset culls nothing until a newer read-back arrives.
- **Popping guards:** what the old frame didn't see (off its screen, across its near plane) is drawn. Movers (transient
  or skinned opaque batches) never occlude: their old screen boxes are holes. The host names what changed (a fallen
  building), and those boxes are holes in older read-backs.
- **Shadows** are never culled by the camera (their arrays refuse byte 2). **Views:** each tests its own half of the
  shared depth with its own old camera. **Runs, the prepass:** a culled batch is skipped where a byte 0 is today.
- **Cost (estimates):** 0.1-0.2 ms of GPU on the Adreno (the depth read once), 0.1-0.35 ms of CPU on v2's main thread,
  against about 5.7 µs a culled draw. On the desktop a draw costs the GPU 2.5 ns: culling pays on the phone.
- **Measure first:** a diagnostic build run by v2 on the Xiaomi: the read-back's age and cost, the test's cost, the
  yield, the main pass saved, the pixels changed, the Adreno's fixed cost a draw, and v2's own height-field test on the
  same frames. Thresholds pick A, B, v2's test or neither.
- **v2's decisions:** per (chunk, mesh) boxes, per draw, phone Low only, the movers' holes and `changed` cells required,
  0.28 % of the pixels at rest.

## Need

v2 on its phone (Xiaomi 12X, Adreno 650, phone Low, renderer 0.25.0), stage 2's city:

| | |
| --- | --- |
| The main pass | 25.5 ms |
| Draws that are nearly invisible | 44 % of the city's draws, about 4 ms of the main pass |
| The main pass at render scale 0.25 | 18.2 ms: draw and vertex bound, not pixel bound |
| A far cut at 2x the camera's distance to its target | 1,310 city draws to 728, main 24.6 -> 21.3 ms: about 5.7 µs a draw |

- **v2 cuts by distance itself** (`v2-game/src/viewlod.rs` `CLASSIC_FAR_CUT`, phone Low's classic camera): 2.0 changed
  3.1 % of stage 1's pixels (its low suburb leaves the far blocks in sight), so v2 ships 2.5, which keeps about 1,240 of
  stage 2's 1,300 draws. Its note: "The far city behind stage 2's towers is the occluded kind: occlusion culling, not a
  distance, would take the rest."
- **How v2 draws its kit:** 32 x 32-cell chunks (`v2-render/src/kit.rs` `CHUNK`), each a persistent instance buffer,
  one draw per (visible chunk, mesh). A chunk keeps its draws and their material runs between frames
  (`kitruns.rs`), and the chunks go nearest first (`kitorder.rs`). v2 tests each chunk's box (its cells and half a
  cell of reach, from `base` to `top`) against the frustum (`v2-render/src/scene.rs`). Phones and the Deck draw lod1
  (37-43 % of the triangles); there are no coarser chunks and no second LOD. v2's own next quick win is 64 x 64 chunks
  at phone Low.
- **The ask:** occlusion culling of kit chunks.
- **"Nearly invisible" is an upper bound:** occlusion takes only what is wholly hidden. A draw of which a sliver shows
  stays. How much is wholly hidden, and stays so under a late read-back's margins, is the first thing to measure.
- **On the desktop** a draw in a run costs 2.5 ns of GPU and 0.12 µs of CPU (RFC 0011, "Submit cost measured"). The
  phone's 5.7 µs is the tiler's (a draw's vertices shaded in the binning pass, its commands walked again for each bin,
  an expectation M8 checks). Culling is a phone matter first.

## What exists today

### The host culls

- **Visibility arrays, one byte a batch, 0 or 1:** `scene_visibility` and `directional_shadow_visibility`
  (`btbh_gpu_window_scene_present_instances_with_visibility`, the renders into targets), and each view's `visibility`
  and `shadow_visibility` (`BTBHGPUSceneView`, `present_views`). A byte above 1 is refused (`scene.c`, the batch
  checks). The renderer culls nothing itself.
- **v2** works its arrays out per batch from world boxes (`v2-platform/src/views.rs`): a transient batch's box from its
  instances, a persistent buffer's from the box round all its instances' translations grown by the mesh's radius
  (`InstBox::of_mesh`), widened for the world's curvature (`v2-platform/src/gpu.rs`, `present_views_scene`).
- **CHIMERA** passes its shadow-only parts as 0 in the scene and 1 in the shadow, and culls on the CPU. It keeps a
  private mark in the batch's `ssao_reserved[0]` (`chimera-platform/src/gpu.rs` `SHADOW_ONLY`, 0x5d), the byte RFC 0026
  called the batch's last spare one. The renderer never reads it, and this RFC doesn't take it.

### Bounds the renderer knows

- **Meshes:** a model's and a custom mesh's box (`minimum`, `maximum`; a custom mesh's `bounds_valid`); since 0.27.0 a
  skinned primitive's box per joint (`joint_bounds`).
- **The phone TAAU's moving boxes (0.27.0):** a geometry's bounds per instance (under its palette, a billboard as a
  sphere, lifted by the heightfield's range), each corner bent by `world_curvature`, projected, and clipped at the near
  plane (`btbh_gpu_scene_taau_geometry`, `_instance_box`, `_box_of`). Only for transient instances: a persistent
  instance buffer keeps no CPU copy (`BTBHGPUInstanceBuffer`, `internal.h`), and the TAAU treats its batches as still
  (`btbh_gpu_scene_taau_moving_candidate`).

### The depth

- **Format:** `D24_UNORM_S8_UINT` where the device has it, else `D32_FLOAT_S8_UINT` (Apple GPUs); render size; sampled
  (`SAMPLER` usage); standard depth (0 near, 1 far, `LESS`). The opaque pass stores it, and SSAO or HBAO, SSR, the
  distance pass, the fog, the volumes and the upscalers read it later.
- **The prepass** (RFC 0016) draws the flagged batches' depth before the opaque pass. v2 runs it at High and Medium,
  not at Low or the Deck (`v2-game/src/graphics.rs` `PREPASS`): its phone has no prepass. Phone Low has no sun shadow
  either (only the kaiju casts, into its own map).

### Draws, runs, views

- **A geometry pass of a view** skips a batch whose call byte or view byte is 0 before anything else; runs compare a
  batch with the one the pass drew before it, so a skipped batch never breaks a run (`scene.c`, the geometry loop).
- **The opaque sort** works per view on the call's and the view's bytes combined (`runtime->view_visibility`).
- **The radiance cascades' material sources** draw every batch and read no visibility
  (`btbh_gpu_scene_encode_rc_material_sources`). The shadow maps read their own arrays.

### Frames in flight, fences, read-backs

- **Frames in flight:** 3 on Windows, Linux and Android, 2 on Apple (`window.c`; `BTBH_GPU_ALLOWED_FRAMES_IN_FLIGHT`).
- **The canvas** submits a frame without a fence unless frame telemetry or the cost log is on (`canvas.c`,
  `btbh_gpu_window_finish_pending_frame`), and cancels a frame it drops. Frame telemetry already polls fences without
  waiting and releases one only once signalled (SDL hands a released fence to the next submission at once). The cost
  log waits for every frame, so under it any read-back is one frame old.
- **Read-backs today wait** (`btbh_gpu_window_readback_presented_frame`): fine for a capture, not for every frame.
- **SDL 3.4.22:** a download transfer buffer is host-visible and coherent, and cached where the device has such memory
  (`SDL_gpu_vulkan.c`, the transfer buffer's memory type). No occlusion queries, no conditional rendering, and an
  indirect draw takes its count from the CPU (`SDL_DrawGPUIndexedPrimitivesIndirect`'s `draw_count`).

## Options

| | A: a CPU test against a read-back Hi-Z (proposed) | B: GPU Hi-Z, GPU culling, indirect draws |
| --- | --- | --- |
| Culls | a draw (a batch) | a draw, or each instance (compacted) |
| Late by | the read-back's age: 2-3 frames on Android, 1-2 on Apple | 1 frame (the last frame's pyramid on the GPU); 0 with a second phase after a render pass break, costly on a tiler |
| A culled draw | leaves the command stream | stays, as a draw of 0 instances: SDL 3.4 has no count from the GPU |
| GPU work | one reduction pass, a 146 KiB copy | a full pyramid, a culling dispatch, then a compute-to-draw barrier (a drain on a tiler) |
| CPU work | the tests, on the present's thread | none for the test; every draw still encoded |
| Needs first | nothing | RFC 0011 phase 2 (lists), bounds in a GPU buffer, compute that writes indirect arguments |
| Popping | the late read-back's, guarded ("Disocclusion and popping") | little |

The coordinator preferred A, and decided to measure its read-back and test cost on the Adreno before choosing. This
draft works A out in full and says what to measure; B stays an alternative until the numbers say otherwise.

## Proposal (option A)

### The frame, step by step

1. **At the present's start** (after the checks, before the preparation): poll the ring, take the newest finished
   read-back, build its coarser levels, and test every candidate in every view ("The test"). The result is each view's
   own visibility: the call's byte, the view's byte, and 0 where the test culled.
2. **Encode as today** with that visibility: the prepass, the opaque sort, the opaque, transparent and refraction
   passes, the TAAU's pick. Shadows and the cascades' sources keep their own arrays.
3. **After the last view's opaque pass:** the reduction pass and the download into the ring's next slot ("The Hi-Z").
   The slot keeps what the test will need: each view's view-projection (jittered as drawn), eye, half of the frame and
   `world_curvature`; the render size; the window's frame number; the movers' screen boxes.
4. **The canvas submits** the frame with a fence (`SDL_SubmitGPUCommandBufferAndAcquireFence`) when it holds a download,
   and hands the fence to the slot. A frame the canvas drops leaves its slot empty.

### The Hi-Z: where, at what size, in which pass

- **Source: the opaque pass's final depth,** every view's at once. Not the prepass's: v2's phone and Deck don't run it,
  and it holds only the flagged batches. One rule on every tier; the prepass as a source is a phase 2 option.
- **Size:** level 0 is ceil(render / 8) in each axis (`texel_pixels` 8; 4 and 16 allowed), RG32F: R the farthest depth
  of its 8 x 8 pixels, G the nearest. 16-bit floats are too coarse near depth 1, where the far city lies.

  | Render size | Level 0 | Bytes |
  | --- | --- | ---: |
  | v2's phone Low, 1608 x 724 | 201 x 91 | 146 KiB |
  | the Deck preset, 960 x 600 | 120 x 75 | 70 KiB |
  | 4K High, 2560 x 1440 | 320 x 180 | 450 KiB |

- **The pass,** "BTBH Scene Occlusion Depth": one render pass right after the opaque pass, before anything else reads
  the depth, one fullscreen triangle (the post vertex shader) into the RG32F target, `production_occlusion_depth.frag`:
  16 `GatherRed` taps a texel (64 depth samples), max and min. Clamped at the edges, so a partial block takes only its
  own pixels. Sampled, never `Load`ed: on Metal a texture that is only loaded is reflected as a storage texture
  (RFC 0026). Then a copy pass: `SDL_DownloadFromGPUTexture` into the slot's transfer buffer.
- **On a tiler** the depth is already stored for the passes after the opaque pass, so the reduction adds a small pass
  and a read of the depth, not a store. Where nothing read the depth as a texture before (phone Low may be such a
  frame), the first reader may pay the depth's decompression: part of what "Measure first" measures.
- **The coarser levels** are built on the CPU from level 0 (2 x 2 max and min), per view (below): about 25,000
  operations at phone Low.

### The read-back ring: no stall

- **Slots:** the device's frames in flight plus one (4 on Android, Windows and Linux; 3 on Apple), each a download
  transfer buffer of level 0's size, a fence and the frame's record. Made by the first frame with culling on, or by a
  prewarm with it; grown at a new render size.
- **Each present** queries the fences of the slots it wrote (`SDL_QueryGPUFence`). The newest signalled slot is mapped
  (no cycle), level 0 copied out, the buffer unmapped and the fence released; older signalled slots are released
  unread. It never calls `SDL_WaitForGPUFences`. No slot finished: nothing is culled this frame.
- **Writing:** the frame writes the next slot. If that slot's fence hasn't signalled (the GPU is more frames behind than
  the ring holds), the frame builds no Hi-Z and keeps its slot.
- **Age:** `frames_late` is the present's frame number less the slot's. A read-back older than `max_frames_late`
  (0: 4) culls nothing.
- **With frame telemetry on** the canvas acquires a fence already; the ring shares it. Under the cost log every frame
  waits, so read-backs are 1 frame old: measure latency without it.

### The test: per batch, bounds from the host or the mesh

- **Candidates:** a batch whose call byte or view byte is 2 (and neither is 0), in a view whose read-back is usable.
  Per batch, so per draw for v2's kit (a model batch's primitives share its box). Per instance only in option B: the
  renderer has no CPU copy of a persistent buffer, and compacting surviving instances into transient ones would upload
  them every frame.
- **Bounds:** the host's world box for the batch, from the frame call ("API"). A batch without one: from its transient
  instances and its geometry's bounds, as the TAAU's moving boxes (billboards, lift, palettes), unioned; a persistent
  batch without a box is never culled. A box must hold everything the batch draws, lifted and displaced included; the
  renderer bends it. v2 gives one box per (chunk, mesh) draw, built with the chunk's draws in `kitruns.rs` (decision
  1); phase 0 measures chunk boxes too, and v2 takes them if they cull nearly as much.
- **Per view**, against the read-back's record of that view:
  1. **Bend** the box by the old frame's `world_curvature`, conservatively: its y range widened by the bend's lowest
     and highest values over its footprint (the bend at its nearest and farthest points from the bend's centre).
     Bending the corners alone misses a box whose footprint holds the centre.
  2. **Project** its 8 corners with the old view-projection. A corner behind the near plane: drawn. Its rectangle in
     level-0 texels, and its nearest depth `z_box`.
  3. **Unknown is visible:** a rectangle reaching outside the old screen, or into the other view's half (or the band by
     the line both views draw), is drawn.
  4. **The parallax margin** ("Camera motion") grows the rectangle by `m` texels; a margin over 8 texels draws it.
  5. **The level:** the finest whose texels cover the grown rectangle with at most 4 x 4 of them.
  6. **Culled** when every one of those texels' R (farthest depth) is below `z_box` less `depth_bias`, and none is a
     hole.
- **Repeats are cheap:** a candidate whose box equals the previous one's, bit for bit, takes its result (a chunk's
  draws, if v2 gives chunk boxes).
- **Errors heal:** a batch wrongly culled is missing from that frame's depth; there the read-back holds what lies behind
  it, so its next test finds it visible and it draws again, `frames_late` later.

### Camera motion

- **Reprojection into the old frame** settles the camera's turn and zoom exactly: occlusion is along rays from the eye,
  and a turn only changes which rays the screen holds. A box the old screen didn't show is drawn (step 3).
- **What remains is the eye's move** `d` (its distance from the slot's eye). An occluder at distance `z_o` moves on the
  screen by about `f d / z_o` pixels against what lies behind it (`f` the old frame's pixels per unit of tangent).
  The rectangle grows by that for the nearest depth under it: `m = ceil(k f d / (z_near texel_pixels)) + 1`,
  `z_near` the nearest distance from the old eye among the texels under the grown rectangle (G, unprojected through
  the old view-projection's inverse): first with the rectangle grown by one texel, then with it grown by that first
  `m`, whose `m` is used. `k` (`margin_scale`, 0: 1.5) covers the eye's move along the view. The box's nearest point
  also moves `d` toward the old eye before the compare.
- **Cuts:** a view whose eye moved more than `cut_distance` (render units; 0: 4) since the slot's frame, the post's
  `temporal_reset`, the view's `BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET`, or the host's reset flag culls nothing until a
  read-back from that frame or later arrives (`frames_late` frames of drawing everything). A render size change needs
  nothing: the test works in the old frame's own texels.
- **What it costs in culls:** at v2's classic camera, an eye that moves 1.5 cells in three frames gives a tower 20 cells
  away about 45 pixels of margin at 724 lines (6 texels). A chunk deep behind the towers stays culled; one near an
  occluder's edge is drawn while the camera moves. Latency costs culls, not correctness.

### Disocclusion and popping

What the test alone can't know, and how each is guarded:

| Source of a late reveal | Guard |
| --- | --- |
| The eye's move (parallax) | the margin; past `cut_distance`, no culling until a fresh read-back |
| A region the old frame didn't show | drawn (off its screen, behind its near plane, the other view's half) |
| A mover that hid something and moved on (the kaiju, a rival, cars) | **holes**: at its own present each opaque batch of transient instances (the TAAU's movers) or with a pose has its instances' screen rectangles (a sphere each: the geometry's radius times the largest scale) stored with the slot, and the test treats texels under them as far. `BTBH_GPU_SCENE_OCCLUSION_HOST_HOLES` turns this off for a host that gives its movers' boxes itself (cheaper) |
| A persistent batch that moves, or anything else the rule misses | the frame's `holes`: world boxes stored like the movers'. v2's: traffic and boats (queued partial uploads), a toppling tower while it falls, debris; phase 0 lists every persistent buffer that moves (decision 5) |
| An occluder gone (a building collapsed, a cut slab) | the frame's `changed`: world boxes; every read-back older than that frame gets a hole under each, in its own projection. v2 passes every cell emptied that frame: toppled towers, fallen blocks, the cells the kaiju digs, every frame while it digs (decision 3) |
| Anything else | the frame's reset flag: nothing culled until that frame's own read-back returns. v2's resets: a stage's start, every camera cut it marks for the temporal histories (a camera kind's change, a replay seek, free-camera jumps, a respawn or teleport, the Seismograph round's intro framing), leaving a menu or the pause back into the run. v2's runtime kit LOD band is not a reset (decision 6) |

- **After a cut, not one frame of drawing everything but `frames_late` of them:** the first read-back taken after the
  cut returns that many frames later.
- **v2's bar (decision 3):** no late reveal behind the kaiju or through a collapse, so the automatic holes and the
  `changed` cells are required; a reveal 2-3 frames late far from the kaiju is acceptable; at rest at most 0.28 % of the
  pixels change. v2 judges it with `DRY_RUN` and `BTBH_DEBUG_OCCLUSION=1` before it ships.
- **The debug view:** `BTBH_DEBUG_OCCLUSION=1` draws culled batches anyway, magenta (a colour override, no new shader):
  a magenta pixel on screen is a false cull. `BTBH_GPU_OCCLUSION=0` (read once a present) checks the inputs, then culls
  nothing: v2's A/B without a rebuild.

### Shadows and views

- **Shadows are never culled by the camera's occlusion:** a batch hidden from the camera still casts. The sun map, the
  views' own sun maps, the spot and omni maps and the particle transmittance read their own arrays, which refuse byte
  2; `spot_shadow_visible` stays 0 or 1. The cascades' material sources read no visibility. (Phone Low draws no sun
  shadow; other tiers do.)
- **Views:** one Hi-Z for the frame, built after the last view's opaque pass; the slot keeps each view's camera and
  half. Each view builds its CPU levels from level 0 with the texels outside its half (and those its line crosses) set
  far, and tests with its own old camera, eye and cut. A batch may be culled in one view and drawn in the other.
- **Renders into targets** (`render_to_target` and its views) cull nothing in phase 1: byte 2 is taken as 1 there.

### Runs, the prepass, the sort, the TAAU

- **Runs:** a culled batch is skipped where a byte 0 is skipped, before the run's compare, so it never breaks a run; two
  equal batches around it may now continue one. What is drawn is drawn as before.
- **The prepass:** a culled batch leaves the prepass too (it reads the view's visibility). Its depth was hidden anyway,
  so the frame's depth is the same, and so is the next Hi-Z.
- **The opaque sort and the TAAU's pick** read the view's visibility, so culled batches leave them.
- **The cost log:** a frame's line gains `occl_tested=`, `occl_culled=`, `occl_late=`; a split frame `occlusion_ms`
  (the reduction and the copy); the CPU's read and test time go in the prepare.

### How a host opts in

- **Per window** (in effect per tier): `btbh_gpu_window_scene_set_occlusion_culling`, kept until the next call. While
  on, every present builds and reads back the Hi-Z, candidates or not. v2 turns it on at phone Low only; the Deck only
  if its own numbers say so; not the desktop (decision 4).
- **Per batch, per present:** the visibility byte 2, in the call's array (every view) or a view's (that view), and a box
  through `btbh_gpu_window_scene_set_occlusion_frame`, which the next present takes.
- **Off:** byte 2 is taken as 1, so a host can pass 2 always and switch culling by tier.

## API

```c
/* A box in world space, before world_curvature. Empty (a minimum above its maximum on any axis, or not finite): none.
 * 24 bytes. */
typedef struct BTBHGPUSceneBox {
    float minimum[3];
    float maximum[3];
} BTBHGPUSceneBox;

/* The visibility byte that makes a batch a candidate (RFC 0024): drawn unless the occlusion test hides it. Accepted in
 * scene_visibility (present_instances_with_visibility, present_views, render_to_target and its view form) and in a
 * view's visibility; taken as 1 where culling is off and in renders into targets. Refused in
 * directional_shadow_visibility and a view's shadow_visibility. A renderer before RFC 0024 refuses it. */
#define BTBH_GPU_SCENE_VISIBLE_UNLESS_OCCLUDED 2u

/* BTBHGPUSceneOcclusionCulling.flags. */
enum {
    BTBH_GPU_SCENE_OCCLUSION_ENABLED = 1u << 0,
    /* Build, read back and test, report what would be culled, cull nothing. */
    BTBH_GPU_SCENE_OCCLUSION_DRY_RUN = 1u << 1,
    /* Movers' holes come only from the frame's holes: transient and posed batches occlude like the rest. */
    BTBH_GPU_SCENE_OCCLUSION_HOST_HOLES = 1u << 2
};

/* The window's occlusion culling (btbh_gpu_window_scene_set_occlusion_culling). 32 bytes; a zeroed one is off. */
typedef struct BTBHGPUSceneOcclusionCulling {
    uint32_t flags;             /* BTBH_GPU_SCENE_OCCLUSION_* bits; 0: off */
    uint32_t max_frames_late;   /* a read-back older than this culls nothing; 0: 4 */
    uint32_t texel_pixels;      /* 4, 8 or 16 render pixels a level-0 texel; 0: 8 */
    float cut_distance;         /* render units the eye may move since the read-back's frame; 0: 4 */
    float margin_scale;         /* the parallax margin's k; 0: 1.5 */
    float depth_bias;           /* subtracted from the box's nearest depth (0..1 depth); 0: 1e-6 */
    uint32_t reserved[2];       /* 0 */
} BTBHGPUSceneOcclusionCulling;

/* Sets the window's occlusion culling (RFC 0024), copied at the call and kept until the next call. NULL or flags 0
 * turns it off and frees its ring and targets at the next present. While on, the scene presents
 * (present_instances, _with_visibility, present_views) build the frame's reduced depth after the opaque pass and
 * download it into a ring that no present waits for, and test candidates (BTBH_GPU_SCENE_VISIBLE_UNLESS_OCCLUDED)
 * against the newest finished read-back. Needs production_occlusion_depth.frag beside the present's post fragment
 * shader: a present without it fails, naming it. The prewarms make its pipeline and the ring. Refused with
 * BTBH_GPU_INVALID_ARGUMENT, nothing changed: an unknown flag, texel_pixels not 0, 4, 8 or 16, a float not finite or
 * below 0, reserved not 0. Call it on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_occlusion_culling(
    BTBHGPUWindow *window,
    const BTBHGPUSceneOcclusionCulling *culling,
    BTBHGPUSceneReport *report
);

/* BTBHGPUSceneOcclusionFrame.flags. */
enum {
    /* The view changed beyond what the test can follow (a stage, a camera kind, a teleport): nothing is culled until
     * this frame's own read-back returns. */
    BTBH_GPU_SCENE_OCCLUSION_FRAME_RESET = 1u << 0
};

/* The next scene present's occlusion inputs (btbh_gpu_window_scene_set_occlusion_frame). 56 bytes on 64-bit. */
typedef struct BTBHGPUSceneOcclusionFrame {
    const BTBHGPUSceneBox *bounds;   /* bounds_count boxes in the present's batch order; NULL: none */
    uint32_t bounds_count;           /* the present's batch_count when bounds isn't NULL */
    uint32_t flags;                  /* BTBH_GPU_SCENE_OCCLUSION_FRAME_* bits */
    const BTBHGPUSceneBox *holes;    /* movers this frame whose depth must never hide anything */
    uint32_t hole_count;
    uint32_t changed_count;
    const BTBHGPUSceneBox *changed;  /* what stood in earlier frames and doesn't now */
    uint32_t reserved[4];            /* 0 */
} BTBHGPUSceneOcclusionFrame;

/* Sets the window's next scene present's occlusion inputs (RFC 0024), copied at the call (24 bytes a box). That
 * present takes them and forgets them, culling or not; the one after has none unless this is called again (its
 * candidates without a box: transient ones from their instances, persistent ones drawn). A second call replaces the
 * first. A present refused before it begins leaves them set; a present whose bounds_count isn't its batch_count fails
 * with BTBH_GPU_INVALID_ARGUMENT. Refused, nothing kept: a count without its array, an unknown flag, reserved not 0,
 * more than 65,536 holes or changed boxes. */
BTBHGPUResult btbh_gpu_window_scene_set_occlusion_frame(
    BTBHGPUWindow *window,
    const BTBHGPUSceneOcclusionFrame *frame,
    BTBHGPUSceneReport *report
);

/* What the last scene present's occlusion did. 64 bytes. */
typedef struct BTBHGPUSceneOcclusionReport {
    uint64_t frame;                 /* the window's scene present count at that present */
    uint32_t frames_late;           /* its read-back's age; UINT32_MAX: none used */
    uint32_t cut_reason;            /* BTBH_GPU_SCENE_OCCLUSION_CUT_*: none, no read-back, too late, the eye's move,
                                       a temporal reset, a host reset */
    uint32_t candidate_count;       /* candidate tests, every view's */
    uint32_t tested_count;          /* of them with a box, on the old screen, within the margin's limit */
    uint32_t culled_count;
    uint32_t hole_count;            /* holes applied */
    double cpu_read_milliseconds;   /* the poll, the copy out, the CPU levels */
    double cpu_test_milliseconds;   /* the bounds, the holes, the tests */
    uint32_t reserved[4];
} BTBHGPUSceneOcclusionReport;

/* The last present's report, and with culled not NULL its result per batch (capacity at least its batch_count): bit v
 * set where view v culled the batch. */
BTBHGPUResult btbh_gpu_window_scene_occlusion_report(
    BTBHGPUWindow *window,
    BTBHGPUSceneOcclusionReport *report,
    uint8_t *culled,
    uint32_t capacity
);

/* Defined when the calls, structs and the visibility byte 2 above exist (RFC 0024). */
#define BTBH_GPU_SCENE_HAS_OCCLUSION_CULLING 1
```

- **Why the visibility byte and not a batch bit:** `flags2` has one bit left and the batch's spare byte is CHIMERA's
  mark. A candidate is a per-frame, per-view choice, which is what the visibility arrays already carry; a value that is
  refused today makes an older renderer fail loudly instead of drawing nothing special.
- **Why a frame call and not arguments:** the present calls (five of them, and the prewarms) can't grow. The distortion
  sources set the pattern (`btbh_gpu_window_scene_set_distortion`: copied, taken by the next present).
- **Zero values:** a window that never turns culling on draws byte for byte as 0.28.0 and makes nothing new; on with
  no candidate, the Hi-Z pass runs and the picture is the same.

## Minimal example (v2's kit at phone Low)

```c
/* Once, when the tier is set: */
BTBHGPUSceneOcclusionCulling culling = { .flags = BTBH_GPU_SCENE_OCCLUSION_ENABLED };
btbh_gpu_window_scene_set_occlusion_culling(window, tier_is_phone_low ? &culling : NULL, &report);

/* Each frame, beside the visibility array: a kit draw is a candidate with its box, the rest as before. */
for (uint32_t i = 0; i < batch_count; ++i) {
    if (draw[i].is_kit) {
        visibility[i] = BTBH_GPU_SCENE_VISIBLE_UNLESS_OCCLUDED;
        bounds[i] = draw[i].box;              /* the (chunk, mesh) draw's, kept with the chunk's draws */
    } else {
        visibility[i] = draw[i].shown;        /* 0 or 1 */
        bounds[i] = (BTBHGPUSceneBox){ {1, 1, 1}, {0, 0, 0} };   /* none */
    }
}
BTBHGPUSceneOcclusionFrame occlusion = {
    .bounds = bounds, .bounds_count = batch_count,
    .flags = stage_started || camera_kind_changed ? BTBH_GPU_SCENE_OCCLUSION_FRAME_RESET : 0u,
    .changed = fallen_cells, .changed_count = fallen_count,      /* the cells a collapse emptied this frame */
};
btbh_gpu_window_scene_set_occlusion_frame(window, &occlusion, &report);
btbh_gpu_window_scene_present_instances_with_visibility(/* ... */ batches, visibility, shadow_visibility,
    batch_count, /* ... */);
```

## Cost (estimates)

| | v2's phone Low (Adreno 650, Snapdragon 870) | The Deck preset (this desktop) | 4K High (this desktop) |
| --- | --- | --- | --- |
| Reduction pass (the depth read once: 4 bytes a render pixel) | 0.1-0.2 ms (4.7 MB at its bandwidth; its depth's compression may halve it) | under 0.01 ms | about 0.03 ms |
| Download (level 0) | 146 KiB, under 0.02 ms | 70 KiB | 450 KiB |
| CPU: poll, map, copy out | 0.02-0.04 ms from cached memory; 0.2-0.5 ms if uncached | under 0.01 ms | 0.01 ms |
| CPU: the levels, each view | 0.01-0.02 ms | under 0.01 ms | 0.01 ms |
| CPU: tests (1,310 candidates at 60-150 ns) | 0.08-0.2 ms | 0.02-0.05 ms | 0.02-0.05 ms |
| CPU: movers' holes (300-1,500 opaque instances at 20-50 ns) | 0.01-0.08 ms | under 0.02 ms | under 0.02 ms |
| Memory | the ring: 4 x 146 KiB; the reduced target; the CPU levels | | |

The CPU's part, 0.1-0.35 ms on the phone, runs on v2's main thread until RFC 0015's frame thread exists.

### What it saves

- **On the phone:** about 5.7 µs of GPU a culled draw (v2's far-cut measure, which counts the draw's vertices too), and
  about 0.12-0.4 µs of CPU encode (RFC 0011's desktop numbers times 1-3). If occlusion takes 300-580 of stage 2's 1,310
  draws (the far cut at 2.0 took 582, mostly behind the towers), the main pass loses 1.7-3.3 ms of its 25.5 while the
  camera rests, less while it moves (the margins). Net of the reduction pass: 1.5-3 ms, 6-12 % of the main pass. These
  are guesses until "Measure first".
- **On the desktop and the Deck:** a draw's GPU cost is 2.5 ns, so the saving is the encode (0.12-0.16 µs a draw,
  about 0.05-0.1 ms for 600 draws) and the hidden geometry's vertices: about what the test costs. Not turned on there
  (decision 4).
- **64 x 64 chunks** (v2's own next step) cut draws without any test, but coarser boxes are hidden less often. The two
  compete: the measurement takes both.

## Measure first (phase 0, before any implementation)

A diagnostic branch (`diag/occlusion-probe`, as Round 11's `_test` entry point): the reduction pass, the ring and the
test, turned on per window by a test-only call, and one test-only call that takes v2's boxes and returns what it would
cull. "The probe as built" (below) has its API and what each M reads.

v2's diagnostic build (built once this entry point exists, run by v2's Mac session on the Xiaomi: decision 7) gives
its kit draws' boxes, sets their bytes to 0 where the probe culls (or only counts with a dry run), and logs. All on the
Xiaomi 12X at phone Low, stage 2 (the towers) and stage 1 (the low suburb), frame 240 at rest as the far cut's measure,
and a scripted pan; 600 frames a run, the cost log off except where it says, 90 % bootstrap intervals, the far cut on
and off:

| # | What | How |
| --- | --- | --- |
| M1 | **The read-back's age** | `frames_late` over 600 frames, cost log off; with 3 and 2 frames in flight (`BTBH_GPU_ALLOWED_FRAMES_IN_FLIGHT`) |
| M2 | **Its GPU cost** | the cost log's pass frames: the reduction pass and the copy, `texel_pixels` 8 and 16 |
| M3 | **Its CPU cost** | `cpu_read_milliseconds`, and the transfer buffer's memory type (SDL's log of the memory type at creation: cached or not) |
| M4 | **The test's CPU cost** | `cpu_test_milliseconds` over N candidates: v2's 1,310 kit draws, its chunks alone (one box a chunk), and a synthetic 20,000 (what per-instance tests would be on the CPU); on a big core and pinned to a little one |
| M5 | **The yield** | draws culled at rest and in the pan, with per-(chunk, mesh) boxes and with chunk boxes, at 32 and 64-cell chunks |
| M6 | **The saving** | the main pass's GPU time (the cost log's split frames, v2's `tools/gpu_cost.py`), culling on against `BTBH_GPU_OCCLUSION=0`, interleaved runs. The cost log makes every read-back 1 frame old, so the saving is scaled by M5's yield at M1's age (cost log off) over its yield at 1 frame |
| M7 | **Popping** | the share of pixels changed against no culling (v2's far-cut method; its floor 0.17 %) at rest; in the pan, late reveals: draws culled that a later fresh read-back finds visible, and the magenta of `BTBH_DEBUG_OCCLUSION=1` in captures, behind the kaiju and through a collapse |
| M8 | **The Adreno's fixed cost a draw** | v2's 64 x 64 chunks against 32 x 32 at phone Low with the culling off: the same triangles in fewer draws; the main pass's change over the draws' change is the fixed part F of the 5.7 µs |
| M9 | **v2's height-field test** | in the same diagnostic branch: each chunk tested on the CPU against v2's 2.5D city height field (no latency); its yield on M5's frames and its CPU time against M4's (decision 8) |

**What decides:**

| Outcome | When |
| --- | --- |
| **A (phase 1)** | M6 saves at least 1.5 ms of stage 2's main pass, net of M2; M3 + M4 at most 0.3 ms on the main thread; M7 at most 0.28 % of the pixels at rest (the far cut's bar, decision 3), no late reveal behind the kaiju or through a collapse, and no magenta far from them that holds past one read-back in the pan |
| **B (a refresh of this RFC, after RFC 0011 phase 2)** | F (M8) is under a fifth of 5.7 µs, so that B's 0-instance draws keep most of the saving; **and** either M7 fails A's bar, or A's yield is held back by its latency or granularity: the yield at 1 frame late (cost log on) is at least 1.5 times the yield at M1's age, or per-instance culling (M5 at instance level, from the same depth offline) culls at least 1.5 times the draws' worth (decision 2: the only way to per-instance culling) |
| **v2's height-field test instead** | M9 takes most of A's yield (M5) within the CPU bar (0.3 ms): then renderer culling may not be needed (v2's call) |
| **Neither** | M5 culls under 10 % of the city's draws at rest (about 130, 0.75 ms): the nearly invisible draws are slivers, and the remedy is v2's: 64 x 64 chunks, merging, a coarser LOD |

### The probe as built (`diag/occlusion-probe`)

Test-only, in `btbh_gpu.h`'s "DIAGNOSTIC ONLY: RFC 0024 phase 0" section (so v2's bindgen sees it), in
`src/gpu/btbh_gpu_occlusion_probe.c`, `shaders/gpu/production_occlusion_depth.frag.hlsl` (128 shaders) and
`Tests/btbh_gpu_occlusion_probe_smoke.c`. Not the phase 1 API: no visibility byte 2, no frame call; v2's code writes
the bytes through the probe. A window that never turns it on draws byte for byte as 0.28.0 (identity, below).

```c
/* Once (phone Low): on, with the RFC's defaults (texel 8, 4 frames late, cut 4 units, k 1.5, bias 1e-6). */
BTBHGPUOcclusionProbeSettings settings = { .flags = BTBH_GPU_OCCLUSION_PROBE_ENABLED /* | _DRY_RUN */ };
btbh_gpu_window_occlusion_probe_configure_test(window, &settings);

/* Every frame, before its present: a box per batch in the present's order (kit draws; the rest empty), and the
 * present's own visibility array, zeroed where the probe culls (not with DRY_RUN or BTBH_DEBUG_OCCLUSION=1). */
BTBHGPUOcclusionProbeFrame frame = {
    .boxes = boxes, .box_count = batch_count, .eye = { eye.x, eye.y, eye.z },
    .flags = reset ? BTBH_GPU_OCCLUSION_PROBE_FRAME_RESET : 0u,     /* decision 6's resets */
    .visibility = scene_visibility, .culled = culled,               /* culled: per batch, for v2's own counts */
    .holes = moving_buffers, .hole_count = moving_count,            /* decision 5 */
    .changed = emptied_cells, .changed_count = emptied_count,      /* decision 3 */
};
BTBHGPUOcclusionProbeReport report;
btbh_gpu_window_occlusion_probe_test(window, &frame, &report);
btbh_gpu_window_scene_present_instances_with_visibility(/* ... */ batches, scene_visibility, /* ... */);

/* More box sets on the same frame (chunk boxes, instance boxes, a synthetic 20,000): nothing kept, no byte written. */
BTBHGPUOcclusionProbeFrame query = { .boxes = chunk_boxes, .box_count = n, .eye = { /* ... */ },
    .flags = BTBH_GPU_OCCLUSION_PROBE_FRAME_QUERY_ONLY, .culled = chunk_culled };
btbh_gpu_window_occlusion_probe_test(window, &query, &chunk_report);
```

- **What runs where:** every window frame of one unclipped view (`present_instances`, `_with_visibility`,
  `present_views` with one view) reduces the depth after the opaque pass (RG32F, R the farthest and G the nearest of
  each 8 x 8 block; RGBA32F where RG32F isn't a colour target) and downloads it into a slot of a 4-slot ring. The
  frame's submission (the canvas, the scene copy and capture) takes a fence for it, shares frame telemetry's (only
  queried), or, under the cost log, knows it finished. The call polls the fences and never waits; it copies the newest
  finished read-back out, builds the coarser levels, makes its holes far and tests. Renders into targets and frames of
  two views (co-op) build nothing: those frames count, and the next call reads an older read-back.
- **Movers' holes, automatic:** each opaque batch of transient instances (the TAAU's movers, and posed ones), a sphere
  an instance (the geometry's farthest corner times its largest scale, x 1.5 posed; one transform an instance), made
  at the frame's present. A lifted mover's lift isn't counted, and a posed batch over a persistent buffer gives none:
  pass those as `holes`. One that reaches across the near plane makes that read-back unusable (`CUT_UNUSABLE`).
- **The test** is the RFC's ("The test", "Camera motion"), with two simplifications: under world curvature a box is
  bent at a 3 x 3 x 3 grid of its points (not the conservative range), and the margin's nearest depth is unprojected
  at the rectangle's centre.
- **`BTBH_DEBUG_OCCLUSION=1`** (read by each call): no byte written, and the next frame draws what would have been
  culled magenta (albedo and emission, no texture; surface `NONE` batches only).

| M | What v2 reads |
| --- | --- |
| M1 | `report.frames_late` each call (its histogram over 600 frames), cost log off; `cut_reason` (`TOO_LATE` past 4) |
| M2 | the cost log's split frames: `occlusion_ms=` (the reduction and the download); `texel_pixels` 8 and 16 |
| M3 | `cpu_poll_milliseconds`, `cpu_copy_milliseconds` (with `readback_width` x `readback_height` x 8 bytes: a slow copy is uncached memory), `cpu_levels_milliseconds` |
| M4 | `cpu_test_milliseconds` over `candidate_count`, in the frame's call and in `QUERY_ONLY` calls (chunk boxes, a synthetic 20,000); `cpu_movers_milliseconds` (the movers' rectangles, at the read-back's present) |
| M5 | `culled_count` and `culled[]`: (chunk, mesh) boxes in the frame's call, chunk boxes and instance boxes in `QUERY_ONLY` calls, at 32 and 64-cell chunks; `tested_count` and `margin_texels` say what the margins cost while the camera moves |
| M6 | the cost log's `main_ms` with the probe culling against `DRY_RUN` (both build and read back; only the culled draws differ), interleaved; the cost log makes read-backs 1 frame old, so scale by M5's yield at M1's age |
| M7 | captures with the probe culling against `DRY_RUN` along the same camera path (the share of pixels changed); `BTBH_DEBUG_OCCLUSION=1` captures in the pan, behind the kaiju and through a collapse (magenta is a late reveal) |
| M8 | culling off (`DRY_RUN`, or the probe off), v2's 64 x 64 chunks against 32 x 32: `main_ms` over the draws' change |
| M9 | v2's own code, on the same frames |

**Verified here** (Windows, Vulkan, RTX 3070 Ti): `btbh_gpu_occlusion_probe_smoke` (1,097 checks; its `_cost_log` run,
every read-back 1 frame old and `occlusion_ms` on 11 split frames), `check.ps1` 81/81, identity plain against 0.28.0
(421 images, 0 pixels differ). **Only the Mac** can tell: the
shader's metallib (Metal builds it only on a Mac), the gather on a `D32_FLOAT_S8` depth through Metal, the smoke on
Metal. **Only the phone** can tell: everything M1-M8 measure; whether RG32F is a colour target there; whether SDL's
download memory is cached; what the first read of the depth costs (its decompression); the lag at 3 frames in flight on
a GPU-bound frame.

## Risks

- **Latency-induced popping.** 2-3 frames on Android at 25-40 fps is 50-120 ms. The guards make a still scene
  conservative; what can still pop is a mover without a hole, a change the host doesn't name, and a box that doesn't
  hold what the batch draws (the renderer can't check a host's box). Each shows magenta under `BTBH_DEBUG_OCCLUSION=1`.
- **Read-back on a tiler.** The reduction reads the stored depth (its decompression where nothing read it before);
  the download lands in host-visible memory that SDL prefers cached but may not get. A fence query is a cheap
  `vkGetFenceStatus`, and nothing waits. The new render pass sits between passes that are already separate. M1-M3
  measure it.
- **Metal (SDL's Metal backend, the renderer's Apple path) and MoltenVK.** Depth is `D32_FLOAT_S8` (no D24S8 on Apple
  GPUs): the reduction reads it as a float either way. The download is a blit into a shared buffer, readable after
  the command buffer completes (SDL's fence); 2 frames in flight, so read-backs are a frame younger. The gather reads a
  sampled texture (not `Load`, which Metal would renumber). MoltenVK is not on the renderer's path; a host that ran
  Vulkan through it would follow the Vulkan rules with MoltenVK's own frame pacing. The Mac runs the smoke.
- **CPU cost on the phone.** The tests run on v2's main thread, which a thermally throttled phone runs on whichever
  core it gets; M4 measures a little core too. If it fails the bar: chunk boxes (one test a chunk, repeats taken), or
  wait for the frame thread.
- **Coupled with the far cut and the LOD.** A LOD switch changes the occluders' shape (a `changed` or a reset, or the
  depth bias); v2's far cut removes far chunks first, so the two overlap and are measured together.

## Tests

- **`btbh_gpu_occlusion_test`** (new, CPU, on a header of the test's math): the bend's widened range against bending a
  dense grid of the box's points; projection, the near plane and the screen's edge; the level chosen; the margin
  against a brute-force parallax of a wall and a box behind it under eye moves; holes and `changed` boxes in older
  slots; each view's half; the cut rules; repeats; every refusal.
- **`btbh_gpu_scene_occlusion_smoke`** (new, GPU; a `_runs_verify` run; in `check.ps1`'s and `check.sh`'s GPU lists; a
  test hook that waits for the ring, so the age is fixed):
  - a wall and candidates behind it: culled once the read-back arrives, and the frame byte for byte as with culling
    off; one peeking past the edge drawn; one behind the near plane, one off the old screen drawn;
  - the camera moved within the margin: the frame the same as without culling; past `cut_distance`: nothing culled
    until a fresh read-back;
  - a transient mover in front of a candidate, then moved away: never culled behind it; with `HOST_HOLES` and no hole:
    culled late (the risk, asserted); a `changed` box over a removed wall: its candidates drawn the next frame;
  - two views through `present_views`: each culls in its own half only;
  - shadows: a culled caster still casts (the sun map read back the same); byte 2 refused in the shadow arrays;
  - byte 2 with culling off, and in `render_to_target`: drawn as 1; `DRY_RUN` draws everything and reports;
  - the prepass: a culled batch leaves it, the frame the same; runs across a culled batch: `_runs_verify` 0 mismatches;
  - the prewarm makes the pipeline and the ring; a missing shader file fails the present, naming it.
- **Identity:** culling never set, the eleven image smokes against 0.28.0's release in every identity mode: 0 pixels.
  The order test pins the new structs' sizes and offsets and the batch's 288 bytes.
- **Platforms:** Windows/Vulkan here; the Mac's `check.sh` (the metallib, Metal's download); the phone and Deck via v2.

## Compatibility

- **Versioning:** minor, additive, opt-in: new calls and structs, one shader file, and a byte value that was refused.
  A host built against it that sends byte 2 to an older renderer is refused loudly; it checks
  `BTBH_GPU_SCENE_HAS_OCCLUSION_CULLING`.
- **Be The Bullet Hell v2:** nothing changes until it opts in. To adopt: bump the pin and build the new shader (its
  `build_shaders.py` reads CMake's list); keep a box per kit draw with the chunk's draws (`kitruns.rs`); set byte 2 for
  kit draws; call the frame function before each present; mark resets and fallen cells; set culling on its phone tier
  (and others if measured).
- **Be The Bullet Hell (v1, Swift), CHIMERA, Tyrian3D:** nothing. CHIMERA's mark in `ssao_reserved[0]` stays its own.

## Alternatives

| Alternative | Why not (now) |
| --- | --- |
| **B: GPU Hi-Z, GPU culling, indirect draws** | Needs RFC 0011 phase 2 first, compute passes and a compute-to-draw barrier on a tiler, and its culled draws stay in the stream (no GPU count in SDL 3.4). Its strengths, little latency and per-instance culling, are what "Measure first" weighs |
| **Hardware occlusion queries, conditional rendering** | SDL 3.4's GPU API has neither |
| **The prepass's depth as the source** | v2's phone and Deck don't run the prepass. Where it runs it needs no movers' holes: phase 2 |
| **A full pyramid built and read back by the GPU** | More passes and bytes; the CPU builds the coarse levels from one level for less |
| **Reprojecting the old depth into the new view on the CPU** (a coverage buffer) | Every texel scattered each frame, holes to fill; reprojecting the boxes into the old view costs only the candidates |
| **Waiting for this frame's read-back** | A stall of a whole frame on a GPU-bound phone |
| **Hysteresis (cull after K occluded tests)** | Hides flicker at edges but doesn't prove a box hidden now; the margin does |
| **A `flags2` bit for candidates** | The last bit, for a per-frame, per-view choice that the visibility bytes already carry |
| **Bounds in the batch** | The batch would grow from 288 bytes, or take `ssao_reserved[0]`, which CHIMERA uses |
| **Renderer-kept boxes for persistent buffers** (a CPU copy of uploads) | Memory and a walk of each batch's range every frame; v2 has its boxes. Phase 2 if a host asks |
| **Per-instance culling on the CPU** (compacting into transient instances) | 96 bytes an instance uploaded every frame; B's domain |
| **More draws a chunk** (splitting a chunk's draws by sub-block, for finer culling) | v2 won't (decision 2) |
| **v2's own test from its city's height field** (the acoustics' field: a cell's height) | No latency, no read-back, exact for buildings, but blind to everything else and v2's code. Measured in phase 0 (M9, decision 8): if it takes most of A's yield within the CPU bar, renderer culling may not be needed |
| **A distance cut, bigger chunks** | v2 does both; complementary, measured together |

## Decisions (v2, 2026-12-04)

v2 answered the draft's eight questions the same day (relayed by the coordinator) and agrees with the plan: phase 0
first, then A, B or neither by the thresholds in "Measure first".

1. **Bounds:** one box per (chunk, mesh) draw for phase 1, built with the chunk's draws in `kitruns.rs`. Phase 0
   measures both kinds (M5); if chunk boxes give nearly the same yield, v2 takes the cheaper.
2. **Granularity:** per draw at 32-cell chunks. Per instance only if M5's instance-level yield reaches 1.5 times the
   draws', and then through B. v2 won't split chunks into more draws.
3. **Popping:** at rest at most 0.28 % of the pixels (the far cut's bar). No late reveals behind the kaiju or through
   collapses: the automatic holes for movers are required, and v2 passes `changed` for every cell emptied that frame
   (toppled towers, fallen blocks, the cells the kaiju digs, every frame while it digs). A reveal 2-3 frames late far
   from the kaiju is acceptable. v2 judges it with `DRY_RUN` and `BTBH_DEBUG_OCCLUSION=1` before shipping.
4. **Tiers:** phone Low only. The Deck only if its own numbers say so. Not the desktop.
5. **Movers:** phase 0 lists every persistent buffer that moves; v2 passes their boxes as `holes` (traffic and boats
   with queued partial uploads, a toppling tower while it falls, debris). Skinned and transient batches are covered by
   the automatic holes.
6. **Resets:** a stage's start; every camera cut v2 already marks for the temporal histories (since 0.22.0): a camera
   kind's change, a replay seek, free-camera jumps, a respawn or teleport, the Seismograph round's intro framing; and
   leaving a menu or the pause back into the run. Not a reset: v2's runtime kit LOD band.
7. **Phase 0:** yes. v2's Mac session runs M1-M8 on the Xiaomi 12X, including v2's 64 x 64 chunks for M5 and M8, from a
   v2 diagnostic branch built once the renderer's `diag/occlusion-probe` entry point exists.
8. **The height-field test:** v2 also tries a CPU test of each chunk against its own 2.5D city height field, with no
   latency, in the same diagnostic branch, and compares its yield on the same frames (M9). If it takes most of A's yield
   at the CPU-cost bar, renderer culling may not be needed.

No question is open. The next step is the renderer's phase-0 entry point (`diag/occlusion-probe`).

## Phases

- **Phase 0, measure (before any implementation):** the diagnostic branch and v2's run, "Measure first", with v2's
  height-field test beside it. It decides A, B, v2's own test or neither.
- **Phase 1, option A (if chosen):** as proposed, for the window's presents and views, on Vulkan and Metal; v2 turns it
  on at phone Low.
- **Phase 2 (each only if asked):** the prepass as the source where it runs; renderer-kept boxes for persistent buffers;
  culling in renders into targets; the tests on RFC 0015's frame thread once it exists.
- **Option B:** only if phase 0 points there, as a refresh of this RFC after RFC 0011 phase 2.
