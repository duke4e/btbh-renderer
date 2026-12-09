# RFC 0035: A per-batch water flow map

- **Status:** Built for 0.43.0 on `feature/0.43.0-water-flow` (from `master` at `5c1ee681c`, v0.42.0), 2026-12-09; not
  released. The coordinator's brief fixed the API, the validation, the binding and the shader's math; the
  implementer's decisions are below ("Decisions"). Phase 2 (a one-phase lean path for the phone) only after a Xiaomi
  run asks for it.
- **Requested by:** Be The Bullet Hell v2 (its agent n197-water-flow, `renderer-request.md`, 2026-12-09), through the
  coordinator, for the owner's flowing-water experiment.
- **Affects:**
  - Be The Bullet Hell v2: opts in. Its FFI mirror of `BTBHGPUSceneGeometryBatch` takes the new pointer at byte 288;
    the batch is 296 bytes on 64-bit.
  - CHIMERA, Tyrian3D and Be The Bullet Hell (v1, Swift): a rebuild (the batch grows by 8 bytes; every one of them
    builds the C core from the checkout whose header it compiles against, and zeroes its batches). No code change.
  - Shaders: the 24 full scene fragment files (`production_model.frag` and its shadow, cascade, cover and fade
    variants) change. The other 140 of the 164, the 20 lean files among them, are 0.42.0's to the byte (SPIR-V, MSL
    and reflection).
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

### Validation

A present (every present, `present_instances`, `_with_visibility`, `present_views`, `render_to_target` and its view
form) and a prewarm fail with `BTBH_GPU_INVALID_ARGUMENT`, the message naming the batch and `water_flow`, for:
- the flow's own fields: `flow` NULL; `world_to_uv`, `texture_per_world`, `speed_scale`, `strength`, `foam` or `time`
  not finite; `period` not finite or 0 or less; `flags` or `reserved` not 0;
- its texture: another window's or destroyed, a 2D array, a heightfield, sRGB, not RGBA8 UNORM;
- the batch: a `world_detail` with a texture or a `world_detail_table` with `map_layers` (the flow map takes the world
  detail's place in the shader; a detail without textures and a table without maps are fine); the `REFRACT`,
  `LIT_PARTICLE` and `FX_CARD` surfaces (they draw no material of their own in the scene shader).

Batches sharing one flow check it once per run, as a shared lift.

### Binding and uniforms

No new shader file, register or pipeline kind. A flowing batch's flow map goes in the world detail's albedo slot (t11,
t10 in the `_2d_shadows` files, t6 in the unshadowed ones) with the renderer's clamped, linear sampler. Its parameters
ride in `BatchExtension` (the scene fragment shaders' second uniform buffer), precomputed on the CPU
(`src/gpu/btbh_gpu_water_flow.h`):
- `world_detail_tiles`: `world_to_uv`;
- `world_detail_controls`: the texture velocity in repeats a second at a velocity of 1 (`speed_scale x
  texture_per_world x uv_scale`, x and y), `speed_scale` (z), `strength` clamped to 0..1 (w);
- `world_detail_mode.x`: a new bit, 32 (the world detail's are 1, 2, 4, 8 and 16; the present refuses a flow beside
  a world-detail texture or a table with maps, so the tiles and controls are the flow's);
- `water_flow_phases` (new, after `world_detail_mode`): phase 0's age `p0 x period`, phase 1's `p1 x period`, the
  weight `w`, and `max(foam, 0)`. The phases are computed in double from `time` (an hours-long clock keeps its
  fraction).

The lean files' block ends before `water_flow_phases` (`#if !BTBH_LEAN`), as 0.42.0's did: a lean batch pushes that
far only. Neither the fast unlit shader nor a lean file is given the flow: its phases are pushed as zeros there.

### The shader (Vlachos' two phases)

In `production_model.frag.hlsl`, all under `#if !BTBH_LEAN`, behind a uniform branch on the mode bit:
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

A flow that moves nothing draws as without it, to the byte: `a` 0 everywhere, or `speed_scale` 0. The blends are
`a + (b - a) x w`, so two equal samples give the first; the normals blend only where they differ; the foam's `r + (1 -
r) x 0` is `r`. The water surfaces' waves, evaluated twice, came out a level off at 3 pixels of 25,600 on this GPU (the
driver contracts the inlined copies differently), so they take the two evaluations only where the flow moves the
pixel (a per-pixel branch; no derivative is taken inside it) and the one of a batch without a flow elsewhere.

### Lean frames, the fast unlit shader, prewarm

- A lean frame (`BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS`) draws a flowing batch without its flow: the lean files read
  none and keep their bytes.
- The fast unlit shader reads no flow, so an unlit see-through batch with a flow draws with the scene shader's unlit
  path, as one with a world detail does (`btbh_gpu_scene_uses_fast_unlit_pipeline`), in a lean frame too (there with
  its lean file). Its pixels without a flow match the fast unlit shader's within a few levels (0 differed in the
  smoke). It costs the scene shader's price, so on a lean frame a host keeps the flow off its unlit see-through batches.
- No new pipeline: a flowing batch takes the pipelines it takes without a flow (that unlit one the scene shader's).
  Prewarm a template with the flow set to make that one; the prewarm checks the flow as a present does.
- Scene shaders from before 0.43.0 (SPIR-V) bind and draw a flowing batch without a word, so the present checks that
  the scene fragment file and the frame's variant name `water_flow_phases` (an `OpMemberName`) and fails, naming the
  file, when one doesn't. A Metal library isn't checked.
- The shadow maps, the depth prepass and the radiance cascades' material sources take the batch unmoved (its alpha
  cut-off there at the unmoved coordinate).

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
   new register in 24 files, and v2's water has no world detail.
7. **The water surfaces' waves twice only where the flow moves them** (see "Exactness").
8. **The lean tier ignores the flow** (the request's first option): the 20 lean files keep their bytes.
9. **`REFRACT`, `LIT_PARTICLE` and `FX_CARD` refused** rather than ignored: they draw no material of their own in the
   scene shader, so a flow there would show nothing.

## Cost

RTX 3070 Ti, Vulkan (`BTBH_SMOKE_BENCH=flow`, the machine's lock held): eight coplanar screen-filling water layers at
`LESS_EQUAL` (every layer shades every pixel) under the sun's soft shadow, lit (an albedo and a normal map) or
`SURFACE_WATER`, with and without a moving flow (a 256 x 256 map of swirls, foam 0.6), and without a flow through
0.42.0's shaders, in interleaved turns of 20 frames, the fastest of 10 turns; the difference over eight is a screen of
water's cost.

| Fastest frame of 10 turns, 1920 x 1080 (960 x 600) | Lit (an albedo and a normal map) | `SURFACE_WATER` |
| --- | --- | --- |
| Eight layers without a flow | 2.030 ms (0.626) | 2.999 ms (0.845) |
| Eight layers with a moving flow | 2.247 ms (0.658) | 4.662 ms (1.318) |
| Eight layers without a flow, 0.42.0's shaders | 1.854 ms (0.550) | 2.733 ms (0.840) |
| **A screen with a flow,** against without | **+0.027 ms** (+0.004) | **+0.208 ms** (+0.059) |
| **A screen without a flow,** against 0.42.0's shaders | **+0.022 ms** (+0.010) | **+0.033 ms** (+0.001) |

No other GPU work ran (another session's game had run on the GPU during the first try; that run was dropped, and
the others checked that none ran before and after). Repeated, a screen with a flow came out +0.024-0.029 ms (lit) and
+0.199-0.222 ms (`SURFACE_WATER`) at 1920 x 1080; a screen without a flow against 0.42.0's shaders, in four runs,
+0.022-0.031 ms (lit) and +0.017-0.033 ms (`SURFACE_WATER`). The build's shaders timed against themselves read -0.004
and -0.005 ms, and the experiments below that should read 0 read -0.014 to +0.016 ms: differences under about 0.015
ms a screen are noise.

Where the cost of a batch without a flow comes from (each experiment compiled into the `_2d_shadows` file and timed
against the build's): without the foam's whitening, without its roughening, or without the waves' second evaluation,
nothing measurable changes; without the flow's branch round the albedo and normal reads it all goes, but the compiler
then folds away the rest of the flow too. Two other shapes of those reads, each timed against 0.42.0's shaders in the
build's place, did no better: the unmoved reads first and the flow's two in a branch after them (two more reads on a
flowing pixel) +0.022 ms (lit) and +0.022 ms; phase 0's reads outside any branch, at a coordinate a branch moves,
+0.034-0.039 ms and +0.032-0.040 ms. So the shader keeps its shape. Without a flow the eight layers' frame is about
9.5 % slower than 0.42.0's (lit 1.854 → 2.030 ms, `SURFACE_WATER` 2.733 → 2.999 ms): each layer there shades every
pixel and the frame does little else. In v2's frames at 1080p, at one to three screens of lit overdraw, it comes to
some 0.02-0.09 ms on this GPU.

What it costs where:
- **Batches without a flow:** the branch above, about 0.02-0.03 ms a screen at 1080p on the RTX 3070 Ti; their pixels
  are 0.42.0's. The lean files are unchanged, so the phone pays nothing.
- **A flowing material:** one flow fetch (first mip), a second albedo and normal fetch, about 30 ALU a pixel.
- **A flowing water surface:** its waves twice (`SURFACE_WATER`'s are four noise sums each, `PIXEL_WATER`'s six
  waves), which is most of its cost.
- **CPU:** a 64-byte struct a frame, the phases in double once a batch, 16 more bytes of push per flowing batch.

## What the phone does

The phone draws with the lean files (RFC 0022's lean tier, and RFC 0032's mid tier on them), which ignore the flow: a
flowing batch draws as without it, and an unlit see-through one with its lean file instead of the fast unlit shader
(so keep the flow off there). v2 turns the experiment off on phone Low and at `QUALITY_ANALYTIC`, and runs a coarse
grid on the Xiaomi. A one-phase lean path (one flow fetch and one albedo and normal read, the phase's
reset hidden by the coverage falling to 0 at its end, as the request proposed) is phase 2, only after a Xiaomi run with
the coarse grid says the look is wanted there and the lean files' register budget (RFC 0033's 6-wave line) allows it.

## Tests

- `btbh_gpu_water_flow_test` (no GPU, 16,439 checks): every refusal's message; the phases (exact quarters, negative
  times, 4001 clocks whose resets weigh 0, an hour-long clock in double); the block; the C copy of the shader's
  displacements (a 0 moves nothing to the bit, 128 a 255th, the units, the clamp with its world share, the foam) and
  the blend's continuity across the resets (largest step 0.00001 where one phase alone jumps 0.6).
- `btbh_gpu_scene_order_test`: the batch's 296 bytes, `water_flow` after `height_lift`, in the run key, the macro.
- `btbh_gpu_water_flow_smoke` (hidden windows; with `BTBH_WATER_FLOW_BASELINE_SHADER_DIR` against 0.42.0's shaders):
  16 scenes without a flow (lit under every shadow and the cascades, see-through, unlit, unlit see-through,
  `SURFACE_WATER` under three shadows, `PIXEL_WATER`, `ICE`, a cover, the height fade, a world detail and a table)
  byte for byte as 0.42.0's shaders; a flow that moves nothing byte for byte as none; a nearly still one within 6
  levels; a moving flow against the plane without one, its `uv_offset` moved by the C copy's displacement (4 pixels
  differ by 1 level); the half period; the resets; a map flowing on one half; foam; 17 refusals; old shaders.
- The identity runs: the 11 smokes that dump their pictures (flags, font, target, lift, prewarm, runs, RC tops, world
  detail, lit particle, SDF, mesh queue), plain and under `BTBH_GPU_SCENE_RUNS=verify`: 842 pictures against 0.42.0's,
  none differ.

## Phases

- **Phase 1 (0.43.0, built):** the above.
- **Phase 2 (if asked, after a Xiaomi run):** the one-phase lean path.
