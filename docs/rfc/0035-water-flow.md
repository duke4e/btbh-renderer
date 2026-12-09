# RFC 0035: A per-batch water flow map

- **Status:** Built for 0.43.0 on `feature/0.43.0-water-flow` (from `master` at `5c1ee681c`, v0.42.0), 2026-12-09; not
  released. The coordinator's brief fixed the API, the validation, the binding and the shader's math; the
  implementer's decisions are below ("Decisions"). Reworked the same day as a compile-time twin (decision 10): the
  first build's one shader cost every lit batch 0.02-0.03 ms a 1080p screen without a flow, which the coordinator
  rejected for an off-by-default experiment. Phase 2 (a one-phase lean path for the phone) only after a Xiaomi run
  asks for it.
- **Requested by:** Be The Bullet Hell v2 (its agent n197-water-flow, `renderer-request.md`, 2026-12-09), through the
  coordinator, for the owner's flowing-water experiment.
- **Affects:**
  - Be The Bullet Hell v2: opts in. Its FFI mirror of `BTBHGPUSceneGeometryBatch` takes the new pointer at byte 288;
    the batch is 296 bytes on 64-bit. It prewarms its water templates with their flow (see "Prewarm").
  - CHIMERA, Tyrian3D and Be The Bullet Hell (v1, Swift): a rebuild (the batch grows by 8 bytes; every one of them
    builds the C core from the checkout whose header it compiles against, and zeroes its batches). No code change, no
    shader change: they draw 0.42.0's shaders and pipelines.
  - Shaders: six new files, the `_flow` twins of the six plain lit scene files (`production_model_flow.frag`,
    `_2d_shadows_flow`, `_unshadowed_flow`, `_rc_flow`, `_rc_2d_shadows_flow`, `_rc_unshadowed_flow`): 170 in all.
    The 164 existing ones are 0.42.0's to the byte (SPIR-V, MSL and reflection). All six make metallibs.
- **Depends on:** RFC 0012's pattern (a host-owned struct a batch points at, read during the present only) and RFC
  0008's world-detail slots, which the flow map borrows. RFC 0011 phase 2's planned `draw_list`, if it comes, goes
  after the flow at 296.

## Need

v2 simulates a 2D incompressible flow over its water in a window round the view (Leapfrog Flow Maps, Sun et al.,
SIGGRAPH 2025): a kaiju wading a river, a boat, a blast or a falling building leave eddies and wakes that drift for
seconds. Without a renderer change it can only show the flow with what lies on the water (an advected foam overlay,
flecks, debris): the water's own normal map, foam map and waves still drift uniformly underneath, so the overlay reads
as foam over still water. The look the owner wants needs the water shader to read the flow.

v2's water draws: the city's rivers, canals, harbour and lake and the outskirts' water are lit batches with an albedo
(the foam map) and a normal map, texture coordinate world x and z times 0.25, a uniform drift in `uv_offset`; the
collapsing pieces' water and the Mutagen Springs' film are `SURFACE_WATER`. Its field is 96 x 96 RGBA8 on the desktop
(2 samples a cell over 48 cells), 40 x 40 on a phone, updated 30 (15) times a second with
`btbh_gpu_texture_update_rgba8_ex(..., BTBH_GPU_TEXTURE_UPDATE_BATCHED)`; one flow for every water batch of a frame.

## Design

### API

```c
typedef struct BTBHGPUSceneWaterFlow {
    BTBHGPUTexture *flow;          /* RGBA8 UNORM 2D, linear: rg velocity, b foam, a coverage */
    float world_to_uv[4];          /* flow u = x * [0] + [2], v = z * [1] + [3] (the flat world, as the lift's) */
    float texture_per_world[2];    /* the mesh's texture coordinate per world unit along x and z, before uv_scale */
    float speed_scale;             /* world units a second at r or g = 1 (0.5 is still) */
    float period;                  /* seconds of one phase; above 0 */
    float strength;                /* the longest displacement a phase makes, in texture repeats (0..1, clamped) */
    float foam;                    /* the gain of b on the albedo (0: none; below 0 counts as 0) */
    float time;                    /* seconds, the host's clock */
    uint32_t flags;                /* 0 */
    uint32_t reserved[2];          /* 0 */
} BTBHGPUSceneWaterFlow;           /* 64 bytes on 64-bit */

/* BTBHGPUSceneGeometryBatch, after height_lift (288): the batch is 296 bytes. */
const BTBHGPUSceneWaterFlow *water_flow;  /* NULL: drawn as before, to the byte */

#define BTBH_GPU_HAS_SCENE_WATER_FLOW 1
```

The texture's channels are v2's: r and g the velocity along world x and z as `0.5 + v / (2 * speed_scale)` (128 is a
255th of `speed_scale`, not 0), b foam 0..1, a how much of the flow applies (1 in the simulated window, 0 outside,
where the batch draws as without a flow). Its own filter, wrap and mips are unused: the shader reads it through the
renderer's clamped, linear sampler at its first mip. `time` is in the struct (the request had none) so one flow, and
the batches' run, carries the clock; v2 passes its render clock.

### The twins

The flow is compiled into six files of its own, the `_flow` twins of the six plain lit scene files: the same source
(`production_model.frag.hlsl`) with `BTBH_WATER_FLOW 1`, every line of the flow under `#if BTBH_WATER_FLOW`. With 0
(every other file) the preprocessor leaves 0.42.0's source, so the 164 existing outputs are 0.42.0's to the byte.

| The frame (not a lean one) | The plain file | Its twin |
| --- | --- | --- |
| The sun's and the omni shadow | `production_model.frag` | `production_model_flow.frag` |
| The sun's shadow alone | `production_model_2d_shadows.frag` | `production_model_2d_shadows_flow.frag` |
| No shadow | `production_model_unshadowed.frag` | `production_model_unshadowed_flow.frag` |
| The cascades, both shadows | `production_model_rc.frag` | `production_model_rc_flow.frag` |
| The cascades, the sun's alone | `production_model_rc_2d_shadows.frag` | `production_model_rc_2d_shadows_flow.frag` |
| The cascades, no shadow | `production_model_rc_unshadowed.frag` | `production_model_rc_unshadowed_flow.frag` |

- A batch with a flow takes the twin wherever its frame would take the plain file: its lit and unlit paths, opaque and
  transparent, static, skinned and lifted, and a prepassed batch's opaque draw. Its sampler and uniform-buffer counts
  are the plain file's (reflection identical).
- The twins are found beside the host's fragment shader (`fragment_shader_path`) by those names. A present or prewarm
  that needs one that isn't there (a renderer's shaders from before 0.43.0) fails with `BTBH_GPU_INVALID_ARGUMENT`,
  naming it (`A flowing batch's fragment shader (a water_flow's _flow twin), <file>, is missing (build the shaders from
  0.43.0 or later): <path>`), for SPIR-V and Metal alike (the file's presence, not its contents, is checked).
- No cover, fade or lean twin. `production_model.frag.hlsl` refuses `BTBH_WATER_FLOW` with `BTBH_LEAN`, `BTBH_COVER` or
  `BTBH_HEIGHT_FADE` (`#error`); the present refuses a flow on a batch that would draw with a cover or `_fade` file
  (below).
- Their pipelines are their own (`BTBHGPUSceneWaterFlowPipelines`: [static, skinned, lifted] x [the three shadow sets]
  x the plain sets' colour target, blend, depth, transparency, cull, stencil and unlit dimensions, and the prepassed
  opaque twins), so a batch with a flow and one without never share a pipeline; the Vulkan driver's pipeline cache
  keys them by their own SPIR-V. Made by the first batch that draws one (a frame's or a prewarm's): a host that flows
  nothing holds none.

### Validation

Outside a lean frame, a present (every present, `present_instances`, `_with_visibility`, `present_views`,
`render_to_target` and its view form) and a prewarm fail with `BTBH_GPU_INVALID_ARGUMENT`, the message naming the batch
and `water_flow`, for:
- the flow's own fields: `flow` NULL; `world_to_uv`, `texture_per_world`, `speed_scale`, `strength`, `foam` or `time`
  not finite; `period` not finite or 0 or less; `flags` or `reserved` not 0;
- its texture: another window's or destroyed, a 2D array, a heightfield, sRGB, not RGBA8 UNORM;
- the batch: a `world_detail` with a texture or a `world_detail_table` with `map_layers` (the flow map takes the world
  detail's place in the shader; a detail without textures and a table without maps are fine); the `REFRACT`,
  `LIT_PARTICLE` and `FX_CARD` surfaces (they draw no material of their own in the scene shader); and, since the files
  they draw with have no twin, still ice (`SURFACE_ICE`: the cover files), a cover bit (`flags2` `COVER_0` or
  `COVER_1`, whether or not the window has a cover or the batch would take one) and the height fade's bit
  (`HEIGHT_FADE`: the `_fade` files);
- a missing twin (above).

Batches sharing one flow check it once per run, as a shared lift. A lean frame checks nothing of the flow (below).

### Binding and uniforms

No new register. A flowing batch's flow map goes in the world detail's albedo slot (t11, t10 in the `_2d_shadows`
files, t6 in the unshadowed ones) with the renderer's clamped, linear sampler. Its parameters ride in `BatchExtension`
(the scene fragment shaders' second uniform buffer), precomputed on the CPU (`src/gpu/btbh_gpu_water_flow.h`):
- `world_detail_tiles`: `world_to_uv`;
- `world_detail_controls`: the texture velocity in repeats a second at a velocity of 1 (`speed_scale x
  texture_per_world x uv_scale`, x and y), `speed_scale` (z), `strength` clamped to 0..1 (w);
- `world_detail_mode.x`: a new bit, 32 (`BTBH_GPU_WATER_FLOW_MAP`; the world detail's are 1, 2, 4, 8 and 16; the
  present refuses a flow beside a world-detail texture or a table with maps, so the tiles and controls are the flow's);
- `water_flow_phases` (after `world_detail_mode`, in the twins' block only): phase 0's age `p0 x period`, phase 1's
  `p1 x period`, the weight `w`, and `max(foam, 0)`. The phases are computed in double from `time` (an hours-long clock
  keeps its fraction).

Every other draw pushes the block up to `water_flow_phases`, as 0.42.0 did.

### The shader (Vlachos' two phases)

In `production_model.frag.hlsl`, all under `#if BTBH_WATER_FLOW` (the twins), behind a uniform branch on the mode bit:
1. `f` = the flow map at the flat world position (after the height lift, before `world_curvature`), first mip;
   `v = (f.rg x 2 - 1) x f.a`.
2. `p0 = fract(time / period)`, `p1 = fract(p0 + 1/2)`, `w = |1 - 2 p0|` (from the CPU).
3. Each phase moves the batch's texture coordinate (after `uv_scale` and `uv_offset`) back along the flow by its age:
   `uv_i = uv - v x controls.xy x age_i`; a displacement longer than `strength` repeats is shortened to it, and that
   phase's world displacement (`v x speed_scale x age_i`) with it.
4. The albedo (with its alpha) and the normal map are read at both coordinates and blended `a + (b - a) x w` (phase 1
   weighs `w`, phase 0 `1 - w`; a phase weighs 0 when its age jumps back to 0). The two normals are taken as the
   scene shader reads a normal map (xy read, z rebuilt), blended and renormalized. Emission and the ORM keep the
   unmoved coordinate.
5. Foam: after the blend the albedo goes toward white by `f.b x foam x f.a` (clamped to 0..1), and the roughness toward
   1 with it.
6. `SURFACE_WATER` (2) and `PIXEL_WATER` (9): their waves are evaluated at the flat world position less each phase's
   world displacement and blended by the same weights (`PIXEL_WATER`'s ripples and flecks too); the foam is added to
   the crests' foam instead of whitening the albedo. `PIXEL_WATER`'s footprint (its anti-aliasing) stays the unmoved
   position's.

### Exactness

A flow that moves nothing draws as without it, to the byte, though the twin draws it and the plain file the frame
without: `a` 0 everywhere, or `speed_scale` 0. The blends are `a + (b - a) x w`, so two equal samples give the first;
the normals blend only where they differ; the foam's `r + (1 - r) x 0` is `r`. The water surfaces' waves, evaluated
twice, came out a level off at 3 pixels of 25,600 on this GPU (the driver contracts the inlined copies differently),
so they take the two evaluations only where the flow moves the pixel (a per-pixel branch; no derivative is taken
inside it) and the one of a batch without a flow elsewhere. The unlit see-through plane, drawn with the lit twin's
unlit path where it had the fast unlit shader, came out byte for byte too in the smoke (0 pixels of 25,600).

### Lean frames and the fast unlit shader

- A lean frame (`BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS`) ignores the flow entirely: a batch with one draws as with
  `water_flow` NULL (its lean file; an unlit see-through one the fast unlit shader), and nothing of the flow is checked
  or refused there (an invalid flow, a flow on ice, beside a cover bit or the height fade draws). A lean prewarm makes
  no twin.
- The fast unlit shader has no twin: outside a lean frame an unlit see-through batch with a flow draws with the lit
  twin of the plain file its frame picks, which draws it with its unlit mode (as a world-detail batch does): the
  closest equivalent that shows the flow. With a flow that moves nothing it drew the fast unlit shader's pixels in the
  smoke (0 differed; a few levels are allowed). Such a batch ignores its cover bits as the fast unlit shader does, but
  a cover bit beside a flow is refused anyway (above).
- The shadow maps, the depth prepass and the radiance cascades' material sources take the batch unmoved (its alpha
  cut-off there at the unmoved coordinate).

### Prewarm

A prewarm (`btbh_gpu_window_scene_prewarm`, `_prewarm_views`, `_prewarm_render_to_target` and its `_view` form) of a
batch with a flow, outside a lean frame, makes its twin's pipelines; it checks the flow as a present does, so give it a
valid flow of the window (its values don't change the pipeline). Without it the first frame with a flow makes the
twin's pipeline then (a cold compile mid-game). What Be The Bullet Hell v2 prewarms, for each water template (its
lit water batches with the foam albedo and the normal map, and its `SURFACE_WATER` batches) with `water_flow` set, in
each full (not lean) setting its frames draw water with:
- under the sun's shadow and the omni shadow: `production_model_flow.frag`'s pipelines;
- under the sun's shadow alone: `production_model_2d_shadows_flow.frag`'s;
- with no shadow: `production_model_unshadowed_flow.frag`'s;
- under the radiance cascades: the `_rc_` twin of the one of those three its shadows pick;
- each by its vertex shader's kind (static, skinned, lifted: a water batch with a `height_lift` takes the lifted
  twins) and by its own blend, depth, transparency, cull and stencil (as without a flow), and a `DEPTH_PREPASS`
  water batch's prepassed opaque twin with it (the prepass's depth-only pipeline is the plain one).

A setting is the same call it prewarms today, with the water templates' flow pointer set: it makes the twins for
them and the plain pipelines for the batches without a flow. A template it also draws without a flow (the experiment
switched off in a session) needs its plain pipelines too: prewarm it once without the flow as well. Its lean settings
(the phone) prewarm as before, with a flow or without: they make no twin.

### Known

- In a lean frame `water_flow` still takes part in the run key (it is compared as a pointer, as 0.42.0 compares the
  other pointers a lean frame doesn't read, such as `world_detail`): two batches that differ only by their flow draw as
  two runs, an extra draw call with the same pixels. v2's water batches share one flow.

## Decisions

1. **The texture velocity from `texture_per_world` and `uv_scale`**, not from the texture coordinate's derivatives
   (v2's own suggestion): exact, no derivative, no per-pixel division; v2's kit water knows its 0.25.
2. **`time` in the struct.** One flow carries the clock for every batch that shares it; the phases are worked out once
   on the CPU in double.
3. **Normals as unit vectors, renormalized** (the brief's), not as surface gradients (the request's alternative). The
   z is rebuilt from xy before the blend, as the scene shader reads a normal map, so a map whose stored z isn't
   unit-length tilts as it does without a flow.
4. **`strength` clamps each phase's displacement** in texture repeats, and its world displacement by the same share,
   so a fast eddy smears no further than `strength` of a repeat.
5. **Foam on the material whitens and roughens; on the water surfaces it joins the crests' foam**, which keeps their
   own colour and roughness rules.
6. **The flow map in the world detail's albedo slot**, refused beside a world-detail texture or a table with maps: no
   new register, and v2's water has no world detail.
7. **The water surfaces' waves twice only where the flow moves them** (see "Exactness").
8. **The lean tier ignores the flow** (the request's first option): the lean files keep their bytes. Since decision 10
   it ignores it completely: no check, no refusal, the fast unlit shader kept.
9. **`REFRACT`, `LIT_PARTICLE` and `FX_CARD` refused** rather than ignored: they draw no material of their own in the
   scene shader, so a flow there would show nothing.
10. **A compile-time twin, not a branch in every scene file** (the coordinator's, after the first build). The first
    build put the flow in the 24 full scene files behind a uniform branch: batches without a flow drew 0.42.0's pixels,
    but the branch round the albedo and normal reads cost them 0.022-0.031 ms (lit) and 0.017-0.033 ms
    (`SURFACE_WATER`) a 1080p screen on the RTX 3070 Ti, in four runs (the eight-layer bench's frame about 9.5 %
    slower: lit 1.854 to 2.030 ms, `SURFACE_WATER` 2.733 to 2.999 ms), paid by every lit batch of every host, CHIMERA,
    Tyrian3D and v1 included, for an experiment that is off by default. Two other shapes of the reads did no better
    (+0.022 ms, and +0.032-0.040 ms). As twins the existing outputs are 0.42.0's to the byte and a batch without a flow
    pays nothing; a batch with one pays for six more files, their pipelines and a prewarm.
11. **Twins of the six plain lit files only.** Cover (12 files with their `_fade` forms), fade (6 more) and lean twins
    would be 18 or more files for looks v2's water doesn't take: the present refuses a flow beside a cover bit, the
    height fade's bit or still ice (which draws with the cover files), naming the batch and the bit, rather than draw
    it without its flow. The cover bits are refused as set, not as the frame would take them, so that a template is
    valid or not whatever the window's cover is.
12. **The unlit see-through batch takes the lit twin's unlit path** (the closest equivalent that shows the flow), as in
    the first build; no fast unlit twin. In a lean frame it keeps the fast unlit shader (the flow ignored).

## Cost

RTX 3070 Ti, Vulkan (`BTBH_SMOKE_BENCH=flow`, the machine's lock held, no v2-game running before or after a run):
eight coplanar screen-filling water layers at `LESS_EQUAL` (every layer shades every pixel) under the sun's soft
shadow, lit (an albedo and a normal map) or `SURFACE_WATER`, with and without a moving flow (a 256 x 256 map of swirls,
foam 0.6), and without a flow through 0.42.0's compiled shaders (in another window), in interleaved turns of 20
frames, the fastest of 10 turns; the difference over eight is a screen of water's cost. Three runs of the twins' build
(`9aaa3bbd0`):

| Fastest frame of 10 turns, 1920 x 1080 | Run 1 | Run 2 | Run 3 |
| --- | --- | --- | --- |
| Lit, without a flow | 1.871 ms | 1.868 ms | 1.896 ms |
| Lit, without a flow, 0.42.0's shaders | 1.834 ms | 1.841 ms | 1.878 ms |
| Lit, with a moving flow | 2.206 ms | 2.222 ms | 2.218 ms |
| `SURFACE_WATER`, without a flow | 2.820 ms | 2.840 ms | 2.834 ms |
| `SURFACE_WATER`, without a flow, 0.42.0's shaders | 2.791 ms | 2.813 ms | 2.763 ms |
| `SURFACE_WATER`, with a moving flow | 4.687 ms | 4.703 ms | 4.554 ms |
| **A screen without a flow against 0.42.0's shaders,** lit | **+0.005 ms** | **+0.003 ms** | **+0.002 ms** |
| **A screen without a flow against 0.42.0's shaders,** `SURFACE_WATER` | **+0.004 ms** | **+0.003 ms** | **+0.009 ms** |
| **A screen with a flow against without,** lit | **+0.042 ms** | **+0.044 ms** | **+0.040 ms** |
| **A screen with a flow against without,** `SURFACE_WATER` | **+0.233 ms** | **+0.233 ms** | **+0.215 ms** |

At 960 x 600: a screen without a flow against 0.42.0's shaders -0.001 to +0.003 ms (lit and `SURFACE_WATER`); with a
flow against without, lit +0.013 to +0.027 ms and `SURFACE_WATER` +0.063 to +0.070 ms.

- **Without a flow: 0 within the noise.** The frame draws 0.42.0's shaders (the same bytes) in pipelines made alike;
  +0.002 to +0.009 ms is within the bench's spread between its two windows and between runs (the first build's shaders
  timed against themselves read -0.004 and -0.005 ms; four runs of the first build spread 0.009 and 0.016 ms). The
  first build paid +0.022 to +0.031 ms (lit) and +0.017 to +0.033 ms (`SURFACE_WATER`) here (decision 10).
- **With a flow:** +0.040 to +0.044 ms a screen of lit water, +0.215 to +0.233 ms one of `SURFACE_WATER` (its waves
  twice). More than the first build's flow against no flow (+0.024 to +0.029 ms lit, +0.199 to +0.222 ms) because
  "without" is now 0.42.0's file, not one carrying the flow's branch; against 0.42.0's shaders a flowing screen costs
  about what it did: +0.042 to +0.048 ms lit and +0.224 to +0.237 ms `SURFACE_WATER` (the first build: +0.049 and
  +0.241 ms).

What it costs where:
- **Batches without a flow:** nothing. Their shaders are 0.42.0's to the byte and their pipelines the same; the C
  side's only work for them is a pointer test where it picks a pipeline and the push's size.
- **A flowing material:** one flow fetch (first mip), a second albedo and normal fetch, about 30 ALU a pixel.
- **A flowing water surface:** its waves twice (`SURFACE_WATER`'s are four noise sums each, `PIXEL_WATER`'s six
  waves), which is most of its cost.
- **Pipelines:** a flowing template's twins, made once (by a prewarm, or its first frame): as many as its plain
  pipelines for the settings it draws in. The smoke's prewarm of one scene with a flowing plane made 47 objects (its
  `prewarm_created_count`: the plain pipelines, the twin's and what else the frame's passes need).
- **CPU:** a 64-byte struct a frame, the phases in double once a batch, 16 more bytes of push per flowing batch.

## What the phone does

The phone draws with the lean files (RFC 0022's lean tier, and RFC 0032's mid tier on them), which ignore the flow
completely: a flowing batch draws as without it (an unlit see-through one keeps the fast unlit shader), nothing of the
flow is checked or refused, and a lean prewarm makes no twin, so v2 may keep its flows set on every tier (they only
split runs, "Known"). v2 turns the experiment off on phone Low and at `QUALITY_ANALYTIC`, and runs a coarse grid on
the Xiaomi. A one-phase lean path (one flow fetch and one albedo and normal read, the phase's reset hidden by the
coverage falling to 0 at its end, as the request proposed) is phase 2, as a lean twin of its own, only after a Xiaomi
run with the coarse grid says the look is wanted there and the lean files' register budget (RFC 0033's 6-wave line)
allows it.

## Tests

- The shaders: against 0.42.0's build, 495 of 495 outputs byte for byte (164 SPIR-V, 164 MSL, 164 reflection JSON,
  3 raw); the six twins' reflection is their plain files' (samplers 16, 15 and 10, three uniform buffers, the same
  inputs and outputs).
- `btbh_gpu_water_flow_test` (no GPU, 16,447 checks): every refusal's message (still ice, either cover bit and the
  height fade's among them, every other `flags2` bit allowed); the phases (exact quarters, negative times, 4001 clocks
  whose resets weigh 0, an hour-long clock in double); the block; the C copy of the shader's displacements (a 0 moves
  nothing to the bit, 128 a 255th, the units, the clamp with its world share, the foam) and the blend's continuity
  across the resets (largest step 0.00001 where one phase alone jumps 0.6).
- `btbh_gpu_scene_order_test`: the batch's 296 bytes, `water_flow` after `height_lift`, in the run key, the macro.
- `btbh_gpu_water_flow_smoke` (hidden windows; with `BTBH_WATER_FLOW_BASELINE_SHADER_DIR` against 0.42.0's shaders):
  16 scenes without a flow (lit under every shadow and the cascades, see-through, unlit, unlit see-through,
  `SURFACE_WATER` under three shadows, `PIXEL_WATER`, `ICE`, a cover, the height fade, a world detail and a table)
  byte for byte as 0.42.0's shaders; ice, the cover and the fade refuse a flow; in the other 13 a flow that moves
  nothing draws byte for byte as none (the unlit see-through plane too, on the lit twin where it had the fast unlit
  shader), a nearly still one within 6 levels; lean frames: 15 scenes (all but the cascades'), each with a moving
  flow, a nearly still one and two the full frames refuse, 60 frames byte for byte as without a flow, none refused; a
  moving flow against the plane without one, its `uv_offset` moved by the C copy's displacement (4 pixels differ by 1
  level); the half period; the resets; a map flowing on one half; foam; 20 refusals; the twins: a prewarm of a flowing
  batch makes its twin (the twins then removed from its copy of the shaders, its window draws the flow byte for byte
  as the shaders' own window), and a window without them fails the present naming the twin its frame picks (the sun's
  shadow, the omni's, none, the cascades) and draws without a flow, in a lean frame and through a lean prewarm.
- The identity runs: the 11 smokes that dump their pictures, plain and under `BTBH_GPU_SCENE_RUNS=verify` (22 runs a
  side, all exit 0), built once with 0.42.0's core (`btbh_gpu_scene.c` and `btbh_gpu.h` from `5c1ee681c`) and once with
  the twins' (`9aaa3bbd0`), over the same 0.42.0-identical shaders and test code: 842 pictures (778 PNG, 64 raw), 842
  the same, 0 differ; of their 24 logs 16 the same and 8 different only in timings, the dump folder and the sdf smoke's
  time-budgeted update count (the shader and pipeline counts the same). The 20 lean files are among the 164 that are
  0.42.0's bytes.

## Phases

- **Phase 1 (0.43.0, built):** the above, as twins (decision 10).
- **Phase 2 (if asked, after a Xiaomi run):** the one-phase lean path.
