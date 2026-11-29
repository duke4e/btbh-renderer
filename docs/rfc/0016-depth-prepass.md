# RFC 0016: A depth prepass: the occluders' depth first, so the opaque pass shades a pixel about once

- **Status:** Accepted, 2026-11-28: v2 took the recommendation on all 13 questions ("Decisions (v2, 2026-11-28)" at the
  end). After half-resolution SSR (RFC 0021) and before RFC 0011 phase 2 (multi-draw indirect), whose submit cost was
  measured on 2026-11-28 and is not real (decision 3 on its refresh). Phase 1 built for 0.20.0 (not released) on
  `feature/0.20.0-depth-prepass`, with depth writes off for prepassed batches (v2, 2026-11-29): "Phase 1 as built" at
  the end.
- **Requested by:** Be The Bullet Hell v2's order of renderer work (`CONSUMERS.md:156`, RFC 0011 decision 3). v2 asked
  for nothing more specific. Its perf round of 2026-11-27 measured the overdraw and reordered its kit to cut it
  (`v2/crates/v2-render/src/kitorder.rs:1-20`)
- **Affects:**
  - Be The Bullet Hell v2 adopts it (opt-in, per batch).
  - Be The Bullet Hell (v1, Swift), CHIMERA and Tyrian3D change nothing.
  - A frame with no flagged batch is byte for byte v0.19.0's.
  - No shader changes. No shader file is new: the prepass reuses the empty `production_shadow_fast.frag`, which every
    present already loads, so the shader list that CHIMERA, Tyrian3D and v2 read is unchanged.
- **Issue:** none; v2 answers through its session
- **Depends on:** nothing. It must be ordered with:
  - **RFC 0011 phase 2 (draw lists, accepted).** The two are neighbours. A prepass adds a draw for every prepassed
    geometry, and lists make that draw one indirect call per group ("MDI", below).
  - **RFC 0014's views (0.16.0).** The prepass holds each view in turn, as the opaque pass does.
  - **RFC 0015 phase 1b (the frame thread, not built).** Nothing more to copy: the bit lives in the batch.
  - **RFC 0012 (lift), 0019 (volumes), 0020 (cover).** Covered under "The frame today" and "Proposal".
- **Sources:**
  - Line references are this branch's base, master `9fa35bf1` (v0.19.0 plus a doc commit).
  - Short names: `scene.c` and `internal.h` for `src/gpu/btbh_gpu_*`; `btbh_gpu.h` for `include/btbh_gpu/btbh_gpu.h`;
    `model.vert` and `model.frag` for `shaders/gpu/production_model.*.hlsl`, other shaders by name under
    `shaders/gpu/`; `vulkan.c` for `external/SDL/src/gpu/vulkan/SDL_gpu_vulkan.c` (`release-3.4.2`).
  - v2: main `7921cfc8d`, paths under `v2/crates/`. Read only.
  - Measurements: the frame bench at `295511c5` on this branch (Windows 10, Ryzen 9 9950X, RTX 3070 Ti, driver 621.14,
    Vulkan), under the perf lock, as RFC 0011's "Submit cost measured" describes. Where this RFC says "estimate", the
    number is not measured.

## Need

What the player should see: the same picture, faster at 4K.

- **4K High is GPU-bound.**
  - Its frame (FSR 3 Quality, a 2560 x 1440 render) is about 8.1-8.3 ms of GPU in the boss fight. The opaque pass is
    3.5-3.7 ms of that (`kitorder.rs:14-16`).
  - At render scale 1 it is 14.1-14.5 ms, the opaque pass 6.0-6.4.
  - The CPU's 2.2-3.4 ms a frame doesn't limit it (RFC 0015's table).
- **About a third of the opaque pass's shading is thrown away.**
  - v2 measured this with RenderDoc's pixel history in the boss fight at 4K High: 1.47 shaded fragments a pixel, and
    1.53 more rejected by the depth test (`kitorder.rs:6-8`).
  - v2's kit order (nearest chunk first, a chunk's street after its buildings, lit panes before their glass) took that
    to 1.44, and the opaque pass at render scale 1 from 6.33 to 5.96 ms.
  - The rest is overdraw that no order removes: a piece's frames and sills over its own slab, inside one mesh, and
    chunks that overlap.
- **The Deck preset is the other way round.**
  - It renders 960 x 600, so shading is cheap and vertex work is most of the opaque pass (0.87 ms of a 1.1-1.3 ms frame
    in the bench).
  - It is CPU-bound on this PC. A prepass there would add vertex work and draws for little shading saved.
- **Why now.** 0.5.0 turned a prepass down ("Not added", `CHANGELOG.md:3613-3618`): "worth measuring again once the GPU
  can be timed per pass". The cost log times passes now, and the frame bench measures the gain below.

## The frame today

### The opaque pass's place

`btbh_gpu_window_scene_present_instances_internal` (`scene.c:12719-16358`) encodes the frame, for every entry point:
the present (`:16493`), `_with_visibility` (`:16406`), `present_views` (`:17218`) and the render to target (`:17960`).
In order:

| Step | Call site (`scene.c`) | Definition |
| --- | --- | --- |
| Opaque sort, per view | `:13265-13291` | `btbh_gpu_scene_opaque_order` `:6895-6956` |
| Pipelines | `:13293` | `btbh_gpu_scene_ensure_model_pipelines` `:11138` |
| Upload copy pass | `:13518-13560` | inline |
| Shadow maps: sun, a second view's sun, secondary, spot, a second view's spot; the omni's six faces | `:13620-13774` (omni `:13680-13709`) | `btbh_gpu_scene_render_directional_shadow` `:8844` |
| Particle transmittance | `:13815` | `:8739` |
| Frame targets, the depth texture among them | `:13855` | `btbh_gpu_scene_ensure_frame_targets` `:12481`; depth `:4829-4872` |
| Volumes' froxel compute | `:13920` | `:12238` |
| Geometry phases: 0 opaque, 1 transparent, 2 refraction | loop `:14133-15479`; render pass `:14494-14501` | inline |
| Between opaque and transparent: HBAO, SSAO with denoise and resolve (SSR rides the resolve), the distance pass, the volumes' apply | `:14160-14181`, `:14227`, `:14264`, `:14328`, `:14377-14430`, `:14440` | `:9706`, `:9192`, `:12358` |
| After the opaque pass: KEEP_HBAO's contact AO, RC emitters, RC material sources, the cascades | `:15330`, `:15369`, `:15374`, `:15403` | `:9706`, `radiance_cascades.c:2663`, `scene.c:9299`, `radiance_cascades.c:3922` |
| Distortion sources | `:15535` | `:11494` |
| Bloom, HDR composite, LUT, CAS, output, FXAA or SMAA | `:15544-15996` | |
| FSR 3, or FSR 1 | `:15997-16148` (`btbh_gpu_fsr3_encode` `:16030`), `:16163-16185` | `fsr3.c:893` |

There is no separate decal pass. Coplanar overlays are opaque batches with `LESS_EQUAL` and `KEEP_ORDER`
(`btbh_gpu.h:1706-1711`).

### What writes depth, and when

- **One depth texture.**
  - `D24_UNORM_S8_UINT`, else `D32_FLOAT_S8_UINT` (`scene.c:4516-4543`).
  - Render size, one sample, usage `DEPTH_STENCIL_TARGET | SAMPLER` (`:4829-4872`).
  - No copy of it is made. The distance pass writes a linear camera distance into an `R32_FLOAT` target (`:3121-3124`,
    `production_scene_distance.frag.hlsl:20-34`).
- **The opaque pass clears and writes it.** Depth and stencil are CLEAR then STORE, cleared to 1 and 0, with `cycle`
  (`scene.c:14010-14017`).
  - **Six colour targets:** scene colour, ambient, normal, ambient specular, emission, velocity (`:13955-14006`). Under
    FSR 3 it writes all six, with auxiliary outputs five, otherwise one (`:14007-14009`).
  - **Every opaque batch writes depth:** `enable_depth_write = !transparent` (`:2104-2109`).
  - **The compare is the batch's** `depth_compare` (`:2110`, mapping `:1867-1889`). Pipelines are cached by it
    (`:3666`).
- **Stencil writers and skippers** are opaque batches with a stencil variant (`:1923-1959`). The reference is set per
  batch (`:14866-14870`).
- **The transparent and refraction passes** load depth and stencil and only test (`:14490-14493`).
- **Particles** are transparent, so they write no depth. The transmittance map has no depth target (`:8759`).
- **The SDF terrain's patches** are ordinary custom meshes and write depth. Their aprons sink 0.05 cells under the
  host's ground (`sdf_terrain.c:29-31`).
- **Shadow maps** are their own `D32_FLOAT` textures, drawn by the only depth-only pipelines the renderer has
  (`scene.c:4257`, `:4414-4453`: five families per cull mode).

### Who reads depth

| Reader | Where | Shader |
| --- | --- | --- |
| SSAO, its denoise and resolve; SSR in the resolve | `scene.c:14219`, `:14255`, `:14298` | `production_ssao.frag.hlsl:59`, `_denoise:81`, `_resolve:118` (SSR `:387`, `:461-487`) |
| HBAO and its contact mode; per view | `:9743`, `:9750`; `:10353`, `:10360` | `production_hbao.frag.hlsl:55`, `:120`; `production_hbao_resolve.frag.hlsl:49`, `:86` |
| Radiance cascades' screen part | `:15415` into `radiance_cascades.c:3922` (reads `:3712`, `:3769`, `:3829`) | `production_hrc_resolve.comp.hlsl:228`, `production_hrc_reconstruct.comp.hlsl:57`, `:101`, `production_rc_compose.frag.hlsl:99` |
| Volumes' apply | `scene.c:12396` | `production_volume_apply.frag.hlsl:61`, `production_volume_analytic.frag.hlsl:58` |
| Distance pass | `:14393` | `production_scene_distance.frag.hlsl:22` |
| HDR composite (fog), with its distortion variant | `:15662` | `production_hdr_composite.frag.hlsl:58` |
| FSR 3 | `:16004`; `fsr3.c:990` | `production_fsr3_prepare_inputs.comp.hlsl` (standard depth, `fsr3.c:794`) |
| Soft particles, refraction, the lit particles' soft fade | the distance texture, not depth: `scene.c:15043`, `:15052`, `:8461` | `model.frag:561-567`, `:3184-3192`; `production_particle_lit.frag.hlsl:600-606` |

- **Not readers.**
  - The volumes' froxel grid binds no depth (`scene.c:12296-12313`).
  - Distortion sources aren't depth-tested in phase 1 (`scene.c:11506`; RFC 0018 question 8).
  - There is no decal path.
- **All of them run after the opaque pass** and read its final depth. A prepass leaves that depth unchanged (below), so
  none of them changes.

### Overdraw in v2-like scenes, measured

**The rasteriser.** The frame bench's `BTBH_FRAME_BENCH_OVERDRAW=1` rasterises the opaque draws' triangles on the CPU:
- render size, v2's -45 degree camera (`v2-render/src/camera.rs:66`; the bench looks down at 45 degrees too);
- back faces culled, pixel centres, depth `LESS`;
- it counts fragments, the ones that pass an exact per-pixel early-Z, and 2x2 quad lanes (four for each quad a
  triangle reaches with a passing fragment).

**The scene:** `kit4+arena`, 6,000 instances of 32 kit pieces (2.16 million triangles: slabs with frames, sills and
ledges) on a 64 x 48 city of lots, 1,505 draws, the ground last as v2 draws it (`v2-render/src/scene.rs:1942-1944`).

| Render | Fragments a covered pixel | Shaded, as submitted | Instances front to back | Back to front | The renderer's sort (batches of 4 scattered instances) | Ground first | After a prepass | Quad lanes: submitted, front to back, after a prepass |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Deck preset, 960 x 600 | 2.50 | 1.37 | 1.36 | 1.95 | 1.49 | 1.89 | 1.00 | 2.52, 2.30, 1.87 |
| 4K High, 2560 x 1440 | 2.45 | 1.36 | 1.34 | 1.92 | 1.47 | 1.86 | 1.00 | 1.98, 1.84, 1.48 |

- **The bench is v2-like.** Its 1.36-1.37 shaded fragments a pixel are close to v2's 1.44-1.47 at 4K High.
- **Order is nearly exhausted.** Instances sorted front to back gain 0.01-0.02. The rest is a piece's own frames over
  its slab, which only a prepass removes. The renderer's sort is worse than the submitted order here, because a batch
  of scattered instances sorts by its mean.
- **A prepass shades each pixel once.** With 2x2 quads it cuts the lanes the GPU runs by a quarter: 2.52 to 1.87, and
  1.98 to 1.48. Small triangles keep their partial quads, so it is not a third.

### Views and runs

- **Views (RFC 0014).** One opaque render pass holds every view in turn (`scene.c:14527-15302`; a second pass per view
  only under the cost log's split, `:14526-14574`):
  - each view has its frame block, with its clip plane in `surface_controls` (`btbh_gpu_scene_frame_uniforms` `:10420`,
    called at `:14610`, plane `:10483-10485`);
  - `model.vert:270-275` writes it as `SV_ClipDistance0`;
  - each view has its own opaque order (`:13279`).
- **Runs (RFC 0011).** The run key is `btbh_gpu_scene_batch_continues_run` (`scene.c:6052-6118`). The opaque pass
  resets its run state at its start (`:14518-14522`) and at each view (`:14578-14589`, `:14607`); a draw continues the
  run at `:14698-14702`. The shadow pass and the RC sources keep their own runs (`:8899`, `:9371`).
- **For a prepass,** both of these carry over as they are. The prepass is a geometry pass like the others: views in
  turn, with a run key of its own (below).

### Early-Z and depth-equal hazards

| Hazard | Today | For a prepass |
| --- | --- | --- |
| Alpha-tested surfaces: `alpha_cutoff` (glTF MASK materials, `v2-platform/src/gpu.rs:4044-4046`; v2's lit cracks, `v2-render/src/scars.rs:585`) | The opaque shader's only `discard`, after its last derivative (`model.frag:2589-2593`). No separate foliage shader: the city's trees sway through the SHATTER variant's wind, a vertex offset (`production_surface.hlsli:308-329`, `model.vert:161-167`) | A depth-only draw would need the cut too, so such batches stay out (refused when flagged) |
| The dig mask (`dug_by`) and SHATTER's coverage cut (per instance, where its custom y is above 0) | The same `discard` (`model.frag:2502`, `:460-465`); the shadow pass picks discard pipelines for them (`scene.c:7820-7826`, `:8955-8960`) | Out |
| DISSOLVE and SHATTER surfaces (variants 3 and 4) | Vertex offsets that move with time and the instance (`production_surface.hlsli:231-305`), and a cut that changes per instance | Out (with them the trees' wind, which only props use) |
| The cover (RFC 0020) | Fragment only, applied after the discard (`model.frag:2400`, `:2640`); depth and motion unchanged (RFC 0020, "What the cover changes") | No effect: covered batches may be prepassed |
| Skinned meshes | `production_animated_model.vert` reads the bone palette (`:16`, `:133-140`); never in a run (`scene.c:14698-14702`); an animated depth-only family exists for shadows (`:4442-4453`) | Possible, but the units and the kaiju are small occluders with costly vertex work, and the kaiju writes the stencil. Out in phase 1 |
| The height lift (RFC 0012) | The lifted vertex shaders sample the heightfield (`model.vert:220-234`); the sampler and block are bound per batch (`scene.c:14933-14957`); lifted batches cast no shadow (`height_lift.h:212-220`) | The prepass binds the same sampler and block: v2's lifted street pieces may be prepassed |
| World detail and the table | `production_model_detail_table.vert` adds an attribute; the position math is the same (`model.vert:79-84`, `:335-336`) | Each batch's prepass uses its own vertex shader, so there is no cross-shader invariance to rely on |
| Billboards, world curvature, FSR 3's jitter, the views' clip | All in the vertex shader from the frame and batch blocks (`model.vert:155-218`, `:270`; jitter `scene.c:12869-12876`) | The same blocks in both passes: the same positions |
| `SV_Depth`, depth bias, `precise`, `invariant` | None in any production shader or pipeline | Nothing breaks early-Z today. Invariance across the two pipelines is the open risk (Proposal, "Invariance") |
| Stencil | The kaiju writes `KAIJU_STENCIL`, its x-ray and outlines skip it (`v2-render/src/scene.rs:340`, `:1106-1130`, `:2569`) | Stencil batches stay out of the prepass. The kaiju's mark is written where it passes against the prepass's depth. v2 draws its buildings before the moving things, so that is where it passes today |
| Coplanar overlays (`LESS_EQUAL`, `KEEP_ORDER`) | Drawn after what they lie on | Unflagged, they test against the prepass's depth as they test against the opaque pass's today |

## Designs considered

### What draws in it

| | All eligible opaque batches | Batches the host flags (recommended) | Automatic, by screen size |
| --- | --- | --- | --- |
| What it costs | A second vertex pass over everything, units and props included | The flagged geometry's vertex work | Per batch bounds every frame |
| Who knows the occluders | Nobody | v2: its building kit, 62-88 % of the main draws (RFC 0011, "v2's case"), the big surfaces in view | The renderer, roughly |
| Zero value | A post flag that is 0 | The bit is 0 on every batch | A post flag |

### Where

- **A depth-only render pass of its own before the opaque pass (recommended).**
  - It clears depth and stencil and stores them. The opaque pass then loads them instead of clearing (without `cycle`)
    and clears its colour targets as before.
  - Its pipelines have no colour target, as the shadow maps' do (`scene.c:4414-4420`).
  - On desktop GPUs and RADV a pass boundary that keeps depth costs next to nothing, and the cost log times the pass
    apart.
- **The same render pass, colour writes masked.** The prepass pipelines would need the opaque pass's six target
  formats with a zero write mask, a family per target variant (`color_target_variant`, `scene.c:3676-3679`). It saves
  one pass boundary. Not worth it.

### The opaque pass's test for a prepassed batch

| | `EQUAL` | `LESS_EQUAL` (recommended) |
| --- | --- | --- |
| Shades | What the prepass left in front | The same: a farther fragment fails, the front one is equal and passes |
| If the two passes' depths differ by an ULP | A hole where it is larger or smaller | A hole only where the opaque pass's is larger |
| Pipelines | A new compare in the cache | `LESS_EQUAL` pipelines exist (`[depth]`, `scene.c:3666`); the prepassed batch takes them |
| Depth writes | Off, ideally | Phase 1 keeps them on and writes the same values, so no new pipeline dimension. Off is a measured follow-up |

### Invariance

- **What has to match.** The opaque pass must compute, for a prepassed batch, the depth the prepass wrote. The proposal
  draws both with the same vertex shader file (the batch's static vertex shader: as built, the prepass loads its own
  `SDL_GPUShader` from the same bytes, so the two pipelines hold two shader objects of one program), the same vertex
  layout, and the same frame and batch blocks.
- **What the driver may do.** It compiles the vertex stage once per pipeline. In the depth-only one it may drop the
  unused outputs. SPIR-V's `Invariant` on the position (or HLSL `precise` on its math, SPIR-V's `NoContraction`) would
  forbid any change to the position's math.
  But adding it changes every scene vertex shader for every game, and today's pictures by an ULP at most.
- **Recommended.** Phase 1 has no `precise`, so the default shaders don't change, and "as before at zero" holds to the
  byte. The tests look for holes on NVIDIA (Windows), RADV (v2 on the Deck) and Metal (the Mac session). If a platform
  shows any, phase 2 adds `precise` position variants used only by prepassed batches in both passes.

## Proposal

```c
/* BTBHGPUSceneGeometryBatch.flags2 (RFC 0016): */
    /* The batch's depth is drawn first, in a depth-only pass before the opaque pass, and the opaque pass then draws it
     * with depth LESS_EQUAL against that depth, so that it shades only where it is in front (RFC 0016). For the
     * opaque occluders that cover most of the frame (a city's buildings); everything else draws as before and tests
     * against that depth. The picture is the same, but where two surfaces lie at exactly the same depth: there the
     * later drawn of a prepassed surface and the other shows, where without the bit the first did. With two views
     * each view's prepass is its own (its camera, clip and visibility). btbh_gpu_window_scene_prewarm (and _views,
     * _render_to_target) makes its pipelines. Refused (the present fails with BTBH_GPU_INVALID_ARGUMENT, naming the
     * batch): a batch the transparent or refraction pass draws; depth_compare other than LESS; a stencil (a variant
     * other than the default); alpha_cutoff above 0; dug_by set; the DISSOLVE or SHATTER surface; a skinned model. A
     * frame with no batch with the bit runs no prepass and is byte for byte as before. */
    BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS = 1u << 4

/* Defined when BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS exists (RFC 0016). */
#define BTBH_GPU_SCENE_HAS_DEPTH_PREPASS 1
```

- **Zero value.** The bit is 0 in every zeroed batch: no prepass, no new pipeline, no new pass, byte for byte v0.19.0.
  An older core refuses the bit as unknown (`scene.c:5723-5728`), so a host checks the macro.
- **No struct grows.** The batch stays 288 bytes and no report changes size (question 11).
- **`BTBH_GPU_SCENE_PREPASS=0`** (read once a present; for measuring): the bit is ignored and every batch draws as
  without it. This is v2's A/B without a rebuild.

### The pass

1. **Which batches.** A batch with the bit takes part if the call's `scene_visibility` and the view's `visibility` let
   it in, as in the opaque pass (`scene.c:14687-14692`). A frame where none takes part encodes no prepass.
2. **The render pass.** After the shadow maps, the transmittance and the frame targets (`:13855`), and before the
   volumes' compute and the geometry phases:
   - "BTBH Scene Depth Prepass", the scene's depth texture as its target;
   - depth and stencil CLEAR to 1 and 0, STORE, `cycle` true, as the opaque pass's are now (`:14010-14017`);
   - no colour target.

   The opaque pass's depth target is then LOAD, `cycle` false, as the transparent pass's is (`:14490-14493`). Its colour
   targets clear as before.
3. **Each view in turn,** as in the opaque pass: its frame block with its camera, clip plane and jitter (`:14610`), and
   its visibility bytes. The order is the view's opaque order when the opaque sort runs, else the batches' order. Order
   doesn't change a depth-only result; front to back saves a little raster.
4. **Each flagged geometry** is drawn as in the opaque pass's vertex half:
   - the depth-only pipeline of its vertex shader (`production_model.vert`, `_detail_table`, `_lift`,
     `_detail_table_lift`) and cull mode;
   - the batch's vertex block, built as the opaque pass builds it;
   - the instance and motion storage buffers;
   - for a lifted batch, its heightfield sampler and lift block;
   - the vertex and index buffer; the draw with the batch's `first_instance` and `instance_count`.
5. **Its run key** is what the depth pass binds: the vertex shader, the cull mode, the instance buffer (or transient
   instances), the lift, the billboard mode, and the surface variant with its parameters (the surface block's time and
   parameters feed the vertex shader).
   - The vertex block's material fields (colour, UV transform) don't move a vertex. The prepass writes them as 0, so
     batches that differ only in material continue its run. A chunk's walls, glass and panes over one instance buffer
     are then one or two runs: walls take the table's vertex shader, glass doesn't.
   - `BTBH_GPU_SCENE_RUNS=verify` checks this key as it checks the others.
6. **The opaque pass** draws a flagged batch as before, but through its `LESS_EQUAL` pipeline (the `[depth]` index of
   the same cache). `flags2` is in the run key, so a flagged and an unflagged batch never share a run.

### What doesn't change

- **The final depth,** so every reader. The opaque pass leaves the depth the prepass wrote wherever a prepassed surface
  is in front (equal, writing the same value). Unflagged batches draw with their own compare and write where they are
  nearer, as before. The depth after the opaque pass is the nearest opaque surface either way, which SSAO, HBAO, SSR,
  the cascades, the volumes, the distance pass, the composite and FSR 3 read.
- **The stencil.** It is written only by the opaque pass's stencil batches, which are never prepassed. One thing
  changes: a stencil writer drawn before a prepassed surface that hides it no longer writes where it is hidden. That
  marks the visible silhouette. v2 draws its buildings before the kaiju already ("Hazards").
- **Motion vectors, the reactive mask, the cover, the volumes' in-scatter, the shadow maps and the transmittance map.**
  The prepass writes none of them.
- **The opaque sort** orders the opaque pass as before. A prepassed batch's order only decides exact ties.

### MDI (RFC 0011 phase 2)

- **The two are neighbours in v2's order,** and each raises the other's worth: lists make the prepass's draws cheap,
  and the prepass adds draws for lists to remove. A flagged list batch draws its list in the prepass: the same indirect
  commands, one `SDL_DrawGPUIndexedPrimitivesIndirect` per group, after one run's binds.
- **The cost without lists.** The prepass adds a draw per flagged geometry. On this PC that is about 0.05-0.1 µs in a
  prepass run: RFC 0011's 0.08-0.10 µs a draw in a run, with no fragment state. With lists it is about 0.2-0.4 µs a
  group, as in the opaque pass.
- **Whichever lands second** teaches the other's draw sites. This RFC first (RFC 0011 decision 3) adds a fifth site to
  phase 2's four (`0011-cheaper-draws.md`, "Encoding", step 2). Write the prepass's draw through one helper, so that
  phase 2 adds lists in one place.

### Prewarm, memory, the split

- **Prewarm.** `btbh_gpu_window_scene_prewarm` (`scene.c:16852`), `_views` (`:17263`) and `_render_to_target`
  (`:17730`) make, for each flagged batch:
  - the depth-only pipeline of its vertex shader and cull mode;
  - its `LESS_EQUAL` opaque pipeline;
  - so a prewarmed frame logs no lazy creation. The prepass family is at most 12 pipelines: 4 static vertex shaders x 3
    cull modes.
- **Memory.** No texture: the prepass writes the depth texture the frame already has. The pipelines only.
- **The split.** No more memory. Each view's prepass runs inside the one depth-only pass, clipped to its half, as its
  opaque draws are. A render into a target and a target view run it the same way (the same function).

### Reports and the cost log

- **The CPU.** The prepass's encode is in `cpu_geometry_encode_milliseconds`, and in each view report's.
- **Draw counts.** `primitive_draw_count` keeps counting the opaque, transparent and refraction passes' draws, so v2's
  `draw_calls` reads as before. The package telemetry counts the prepass's draws and runs.
- **The cost log.** With `BTBH_GPU_COST_LOG=1` the prepass is a split piece of its own: `prepass_ms=` in split frames,
  with `prepass_draws=` and `prepass_tris=` beside `main_*`.

## Minimal example

```c
#if defined(BTBH_GPU_SCENE_HAS_DEPTH_PREPASS)
/* The building kit's chunk draws: the big occluders. */
for (uint32_t i = 0; i < kit_batch_count; ++i) {
    batches[kit_first + i].flags2 |= BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
}
#endif
/* Everything else as before: the ground, decals, props, units, the kaiju, effects. */
```

In v2's Rust, `Material` gains `prepass: bool` (`v2-platform/src/gpu.rs:377-390`), set by the kit's chunk materials
when the graphics preset enables it. It goes into `flags2` where the cover's bits go.

## Cost

### Measured: an emulated prepass in the frame bench

The frame bench can't draw depth only, so `+pre` emulates a prepass:
- each opaque draw first draws as a cheap copy: unlit, untextured, casting nothing, same geometry, instances, vertex
  shader and cull;
- every copy goes before every original, and the originals then draw at `LESS_EQUAL`;
- `+preonly` draws the copies alone.

The copies still shade and write the colour targets, so this overprices the depth pass and measures exactly what the
opaque pass gains. Cost log, 30 rounds, medians with 90 % intervals, `kit4+arena` (1,505 draws, 2.16 million
triangles):

| | Deck preset (960 x 600) | 4K High (2560 x 1440, FSR 3) |
| --- | --- | --- |
| Opaque pass as submitted | 0.873 ms | 2.786 ms |
| Opaque pass after the prepass: `pre` - `preonly` | 0.784 ms: **-0.089 (-10 %)** | 2.299 ms: **-0.487 (-17 %)** |
| The emulated depth pass: `preonly` | 0.677 ms | 1.197 ms |
| Emulated total, against as submitted | +0.586 [+0.579, +0.591] | +0.707 [+0.687, +0.728] |
| A depth-only pass of the same triangles: the 2048² sun map's pass, which draws them all (`kit1+table+arena` against its `+noshadow`) | 0.27 ms | 0.22 ms |
| **A real prepass, net** (estimate: a depth-only cost of 0.25-0.35 ms) | **0.16-0.26 ms slower** | **0.14-0.24 ms faster** (2.5-4 % of the 5.6 ms frame) |
| Ground first instead of last, without a prepass | +0.072 ms | +0.345 ms |
| Instances sorted front to back (`kit1+f2b` against `kit1`) | -0.008 ms | – |
| Two views (the split), the emulated prepass | +0.574 ms (one view: +0.586) | – |

- **The real depth pass.** It costs between the sun map's depth-only pass and the emulation's copies:
  - the sun map draws the same triangles with the fast shadow vertex shader into 4.2 megapixels;
  - a camera prepass rasterises 2.5 fragments a pixel at 0.58 or 3.7 megapixels;
  - its vertex stage is the batch's own, with the unused outputs dropped by the driver.

  0.25-0.35 ms is the estimate. The implementation's bench mode measures it.
- **The CPU.** The emulation added 0.124 µs a prepassed draw on this PC: 0.040 prepare and 0.055 geometry encode
  (`kit4+arena+pre` against `kit4+arena`, the CPU mode), 0.19 ms for 1,505 draws. A real prepass skips the fragment state and runs on a looser key: about
  0.05-0.1 µs a draw, and 2.5-3.5 times that on a Deck.

### Estimates for v2

| | 4K High, FSR 3 Quality (2560 x 1440) | 4K at render scale 1 | Deck preset |
| --- | --- | --- | --- |
| Opaque pass now (boss fight) | 3.5-3.7 ms | 6.0-6.4 ms | about 0.9 ms in the bench on this PC |
| Shaded fragments a pixel | 1.44 to about 1.0 | 1.44 to about 1.0 | low resolution: little to gain |
| Opaque pass saved (the bench's 17 % at 1.36, scaled to 1.44) | 0.6-0.8 ms | 1.0-1.4 ms | about 0.1 ms |
| Prepass cost (the flagged kit's vertex work and raster) | 0.25-0.4 ms | 0.3-0.5 ms | 0.25-0.35 ms on this PC |
| **Net (estimate)** | **0.2-0.5 ms faster of 8.2** | **0.6-1.0 ms faster of 14.3** | **0.1-0.3 ms slower: leave it off** |
| CPU | +0.05-0.2 ms for 1,000-2,000 flagged draws (the GPU limits at 4K) | the same | it would add to a CPU-bound frame |

v2's own A/B decides (question 13). The prepass helps most where the opaque pass's pixels are expensive and the
triangles are not: high render scales, the full kit models, and rain and cover (more fragment work a pixel).

## Implementation

| Part | Days |
| --- | --- |
| Header: the bit, the macro, their documentation | 0.25 |
| Validation: the bit among the known ones (`scene.c:5723`), the refusals naming the batch (`btbh_gpu_scene_refuse_batch`, beside the cover's at `:5915-5921`) | 0.25 |
| Pipelines: the depth-only family (4 static vertex shaders x 3 cull modes, `production_shadow_fast.frag`, the scene's depth format), made lazily and by the three prewarms; the flagged batches' `LESS_EQUAL` opaque pipelines; the lazy creation log | 0.75 |
| The pass: its render pass, the opaque pass's depth LOAD, views in turn with their frame blocks and clips, the per-batch binds (vertex block with material fields zeroed, storage buffers, the lift's sampler and block), its run key and the verify mode's checks, the draws through one helper; renders into targets and target views | 1.25-1.5 |
| The cost log's split piece and counts, the package telemetry, `BTBH_GPU_SCENE_PREPASS=0` | 0.5 |
| `order_test.c`: the bit's value and macro, the refusals' predicate, the prepass key's fields | 0.25 |
| The new smoke (test plan 3) | 1.5 |
| The smokes' prepass mode (test plan 2) | 0.5 |
| The frame bench: `+prepass` (the bit) beside `+pre`; Deck, 4K and split runs | 0.5 |
| Identity runs (five modes, two builds), `check.ps1`, the Swift suite | 0.75 |
| CHANGELOG, implementation notes | 0.25 |
| **Total** | **about 6.75-7 days** |

- Phase 2, only if asked or if a platform shows holes:
  - `precise` position variants for prepassed batches: 1-1.5 days with their identity runs;
  - skinned batches through the animated depth-only family: 0.5 day;
  - alpha-tested and dug batches through a cut-only fragment shader that samples albedo alpha, the dig mask and the
    coverage: 1.5-2 days;
  - depth writes off in the opaque pass for prepassed batches: 0.5 day.

## Compatibility

- **Versioning.** Minor: a new bit and a macro. No struct grows; no shader file is new or changed.
- **Be The Bullet Hell v2 (Rust, bindgen).** Regenerated bindings carry the bit. Nothing changes until it sets it.
- **Be The Bullet Hell (v1, Swift), CHIMERA (Rust), Tyrian3D (C).** Nothing to change. Zeroed batches have the bit
  clear.
- **The shader list** in `CMakeLists.txt` is unchanged (`production_shadow_fast.frag` is loaded already).

## Platforms and testing

1. **Identity at zero, byte for byte.** This branch against v0.19.0's build: every smoke's images in the four modes
   (plain, `BTBH_SMOKE_SHARED_MESHES=1`, `BTBH_GPU_SCENE_RUNS=0`, runs verified), each also through `present_views`
   with one view. 0 px different, 0 run-verify mismatches. No smoke sets the bit.
2. **A prepass mode in every smoke** (`BTBH_SMOKE_PREPASS=1`): the present helper (`Tests/btbh_gpu_smoke_present.h`)
   flags every batch the rules allow. The images against the same smokes without it:
   - 0 px different but at coplanar ties. The smokes that have ties (the runs smoke's coplanar `LESS_EQUAL` decals over
     prepassed ground, for one) list their pixels.
   - A hole check: no pixel shows a farther surface or the clear colour where the plain image shows a prepassed
     surface.
   - Again with runs verified (0 mismatches) and with `BTBH_GPU_SCENE_PREPASS=0` (byte for byte the plain images).
3. **`btbh_gpu_scene_prepass_smoke`** (new):
   - **The scene.** A street of flagged kit pieces: every static vertex shader (plain, table, lift, table and lift),
     every cull mode, cover bits on some. Unflagged:
     - the ground, drawn first and last;
     - coplanar `LESS_EQUAL` decals over flagged and unflagged surfaces;
     - a stencil writer and a skipper;
     - alpha-cut, dug and dissolving batches;
     - a skinned model, transparent and refracting batches, lit and soft particles.
   - **The ways it is drawn:** submitted and sorted front to back; under FSR 3 (jitter) and FSR 1; two clipped views
     with their own visibility and their own sun map; a render into a target and a target view.
   - **The comparisons.** The scene colour, the depth's readers' outputs (SSAO and HBAO, SSR, the cascades, the volumes,
     the distance pass, the composite) and the velocity target, with the prepass on and off: byte for byte, except for
     listed ties.
   - **The bookkeeping:**
     - every refusal, each followed by a present that draws as before;
     - a prewarm, after which the lazy creation log names nothing;
     - the telemetry's prepass draws and runs;
     - the cost log line's `prepass_ms`.
4. **Native.** `order_test.c`: the bit's value, the macro, the refusal predicate on every field it reads, and the
   prepass key's fields (each one that moves a vertex breaks it, a material field doesn't).
5. **Bench.** The frame bench's `+prepass`:
   - against `+pre` and the plain frame, at the Deck preset, at 4K High, and split: GPU (`main_ms + prepass_ms`) and
     CPU (prepare, geometry);
   - `kit4+arena` and `kit4+table+arena+groundfirst`.
6. **Elsewhere.**
   - The Mac session's `check.sh` with the new smoke: Metal, and its hole check.
   - v2: the boss fight, the stage-3 fight and the title at 4K High, render scale 1, and the Deck preset, with
     `BTBH_GPU_SCENE_PREPASS=0` for the A/B; a RenderDoc pixel history of the opaque pass (about 1.0 shaded a pixel
     where the kit is in front).
   - The Deck itself through v2 (RADV's holes, if any).

## Alternatives

| Alternative | Why not (now) |
| --- | --- |
| **Better order only** (v2's kit order, the renderer's front-to-back sort) | Done, and close to exhausted: front to back gains 0.01-0.02 shaded a pixel in the bench. It can't reach a piece's frames over its own slab |
| **Every opaque batch, no flag** | A second vertex pass over units, props and effects that hide little; the kaiju and the units would pay skinning twice. The host knows its occluders |
| **A position-only vertex stream** (positions in a buffer of their own for the prepass) | Faster vertex fetch in the depth pass, but every custom mesh and model primitive gains a second layout, and a different vertex shader in the two passes is where invariance breaks. Only if the prepass turns out vertex-bound |
| **Same render pass, colour masked** | Pipelines for every colour target variant; saves one pass boundary that costs next to nothing on desktop and RADV |
| **`EQUAL`** | Stricter than `LESS_EQUAL` (a hole on either side of an ULP) and gains nothing |
| **Occlusion culling from the depth** (a Hi-Z pyramid, last frame's or the prepass's, culling draws on the GPU) | Needs compute-written indirect commands and a count from a buffer, which SDL 3.4 doesn't have. After RFC 0011 phase 2, if a second game asks (CHIMERA's culling note, `docs/rfc/README.md`) |
| **AO before the opaque pass from the prepass's depth** (the opaque pass reading the AO instead of the AO laid over it) | Would remove HBAO's blend passes, but changes how AO and the cascades compose (`scene.c:14160-14181`, `:15330`). An RFC of its own |
| **A visibility buffer or deferred shading** | Another renderer |

## Open questions for v2

Each has the renderer's recommendation; v2 answers per number.

1. **Which batches.** A per-batch bit, set by the host on its big occluders. Recommended: v2 flags its building kit's
   chunk draws (walls, roofs, glass, lit panes; the lifted street pieces too) and the big landmark and set-piece meshes.
   It leaves out the ground (drawn last, it hides nothing), decals and overlays, props, units, the kaiju and effects.
   Should anything else that covers much of the screen join (the moat's banks, the boulevard)?
2. **Presets.** Recommended: on at 4K High and Medium (the TV and the Steam Machine) and at render scale 1; off at the
   Deck preset and Low, where the bench says it is slower. v2's A/B decides each (question 13).
3. **The opaque pass's test.** Recommended: `LESS_EQUAL` for prepassed batches, depth writes kept on in phase 1
   (writing the same value); writes off later if measured. `EQUAL` not offered.
4. **Invariance.** Recommended: no `precise` in phase 1, so the default shaders and every image without the bit stay
   byte for byte. A hole check on NVIDIA, RADV (v2) and Metal (the Mac session); `precise` variants for prepassed
   batches only if a platform shows holes.
5. **Refusals.** A flagged batch the prepass can't draw is refused (`BTBH_GPU_INVALID_ARGUMENT`, naming the batch):
   transparent or refracting; a depth compare other than `LESS`; a stencil; `alpha_cutoff` above 0; `dug_by`;
   DISSOLVE or SHATTER; a skinned model. Recommended: refuse, as the cover's bits and RFC 0011's lists are refused,
   rather than ignore. A glTF MASK material that sets `alpha_cutoff` from its model's info (`gpu.rs:4044-4046`) and
   is flagged by mistake then fails loudly, instead of writing solid depth where its texels are cut.
6. **Skinned meshes.** Recommended: refused in phase 1. The units and the kaiju are small occluders whose vertex work
   (the bone palette) would double; the kaiju also writes the stencil. Phase 2 through the shadows' animated depth-only
   family if v2 asks.
7. **The stencil.** With a prepass the kaiju's mark is written where the kaiju passes against the prepass's depth.
   v2 draws its buildings before the moving things, so that is today's mark. Recommended: accept; v2 checks the x-ray
   and the outlines once.
8. **Exact ties.** Where a prepassed surface and another lie at exactly the same depth, the later drawn shows; today the
   first does. v2's reorder changed 12 pixels of 8.3 million this way (`kitorder.rs:9-10`). Its lit panes sit 0.002 in
   front of the glass, not on it. Recommended: accept.
9. **The order with MDI.** RFC 0011's submit cost isn't real, so this RFC comes first. Its draws go through one helper,
   so that RFC 0011 phase 2 adds lists in one place and the prepass then draws each list's groups. Recommended: yes.
10. **The split.** Each view's prepass in one depth-only pass, the views in turn, each with its camera, clip and
    visibility. Recommended: yes. Its cost doubles with the views, as the opaque pass's does.
11. **Reporting.** The prepass's encode in `cpu_geometry_encode_milliseconds`; its draws kept out of
    `primitive_draw_count`; the cost log's `prepass_ms`, `prepass_draws` and `prepass_tris`; telemetry counts. No struct
    grows. Recommended: yes. Does v2 want the prepass's draws in its `calls` field (RFC 0011's `draw_call_count`, when
    it lands)?
12. **Prewarm.** The three prewarms make the prepass's pipelines for flagged batches. Recommended: v2 sets the bit in
    the batches it prewarms with, per preset.
13. **Measuring.** `BTBH_GPU_SCENE_PREPASS=0` turns the bit off for an A/B. Recommended: v2 runs the boss fight, the
    stage-3 fight and the title at 4K High and at render scale 1 with the cost log (`main_ms + prepass_ms`, and the
    frame), and the Deck preset to confirm it stays off; then it keeps the presets where the frame gains 0.2 ms or more.

## Phases

1. **Phase 1:** the bit, the pass, the pipelines and prewarm, the refusals, the reports, the tests and the bench as
   above. About 7 days, after half-resolution SSR and before RFC 0011 phase 2.
2. **Phase 2, only if asked or measured:**
   - `precise` variants if a platform shows holes;
   - skinned and alpha-tested batches;
   - depth writes off for prepassed batches;
   - lists in the prepass, which arrive with RFC 0011 phase 2 itself.

## Decisions (v2, 2026-11-28)

v2 took the recommendation on all 13 questions; the order after 0.19.1 is RFC 0021, then this RFC, then RFC 0011
phase 2.

1. **Which batches:** the kit's chunk draws (walls, roofs, glass, lit panes, lifted street pieces), plus landmark and
   set-piece meshes. The moat's banks and the boulevard get the bit if they're separate big opaque meshes and the A/B
   shows a gain.
2. **Presets:** on at 4K High, Medium and render scale 1; off at the Deck preset and Low. The A/B decides each.
3. **The main pass's test:** `LESS_EQUAL`, with depth writes kept on in phase 1. Changed on 2026-11-29, after the
   first build's measurement: depth writes off for prepassed batches in phase 1 ("Phase 1 as built", item 7).
4. **Invariance:** no `precise` in phase 1. RADV's hole check needs the owner at the Machine: v2 deploys and captures
   with gamescopectl.
5. **Batches that can't be prepassed:** refused, not ignored.
6. **Skinned meshes:** refused in phase 1.
7. **The kaiju's stencil mark:** accepted; v2 checks the x-ray and the outlines.
8. **Exact depth ties:** accepted (the later-drawn surface wins).
9. **MDI:** one draw helper, so RFC 0011 phase 2's lists slot in later.
10. **The split:** each view's prepass in turn, in one pass.
11. **Reporting:** the prepass's draws count in `draw_call_count` (v2's `calls`), since they're real GPU calls; `draws`
    stays meshes. The cost log gets `prepass_ms`.
12. **Prewarm:** v2 sets the bit in its prewarm batches per preset.
13. **The A/B:** the boss fight, the stage-3 fight and the title at 4K High and at render scale 1 (main_ms + prepass_ms,
    and the frame), plus the Deck preset to confirm it stays off; the presets where the frame gains 0.2 ms or more keep
    it. `BTBH_GPU_SCENE_PREPASS=0` switches it off for the comparison.

## Phase 1 as built (feature/0.20.0-depth-prepass)

Built on `release/0.19.1` for 0.20.0, as the decisions above take the recommendation, but for decision 3: after the
first build's measurement v2 decided on 2026-11-29 that prepassed batches draw without depth writes in phase 1 (item 7).
Where the implementation departs from the text above or makes it precise, and why.

1. **The bit, the macro, the pass** as proposed: `BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS` is flags2 bit 4 (free
   after the cover's bits 2 and 3), `BTBH_GPU_SCENE_HAS_DEPTH_PREPASS` is defined with it. No shader, texture or public
   struct is new or grows; the depth-only pipelines pair each static vertex shader with the host's
   `production_shadow_fast.frag`, with the opaque pipelines' vertex input attribute for attribute and their resources.
   They and the opaque pass's pipelines for prepassed batches (item 7) live in a set the first flagged batch makes
   (`BTBHGPUScenePrepassPipelines`), so a host that flags nothing holds none.
2. **Where in the frame:** right before the opaque pass, after the volumes' froxel and integrate passes and their cost
   split, rather than before them (step 2 of "The pass"). The grid binds no depth, so the order changes nothing, and the
   cost log's `prepass` piece then holds the prepass alone.
3. **`draw_call_count`** (decision 11) is `BTBHGPUSceneReport`'s field at offset 36, the padding after
   `persistent_batch_count`, not RFC 0011's byte 556: 0.19.1's `prewarm_created_count` took that tail padding. The report
   keeps its 560 bytes and every field its place. It counts the opaque, transparent and refraction passes' draws (equal
   to `primitive_draw_count` without lists) and the prepass's. `BTBHGPUSceneViewReport` gets none: it has no padding, and
   growing it (32 to 40 bytes, as RFC 0011's decision 1 has it) is left to RFC 0011 phase 2, which grows the batch and
   needs regenerated bindings anyway; until then a view's prepass draws are its visible flagged geometries.
4. **The package telemetry** counts the prepass's run draws (`prepass_run_draw_count`, in its padding at 28, so it keeps
   its 112 bytes); its draws are `draw_call_count - primitive_draw_count`.
5. **The vertex block** is `btbh_gpu_scene_frame_uniforms`' with the view's arguments, then the batch's fields as the
   opaque pass writes them, but with the material colour, the UV transform, `unlit_enabled` and the UV rect at 0 and the
   instances' motion off (`temporal_controls.z` 0, the instance buffer in the motion slot): none moves a vertex, and the
   run key leaves them out.
6. **The run keys.** The prepass's (`btbh_gpu_scene_batch_continues_prepass_run`) compares the vertex shader the batch
   draws with (whether its table has maps and its lift a heightfield), not the table's pointer (nothing of a table is
   bound), and the lift's pointer only when it draws. The shared key (`btbh_gpu_scene_batch_continues_run`, the shadow
   pass's and the cascades' material source's) leaves flags2's DEPTH_PREPASS bit out: those passes draw a flagged batch
   as any other. The opaque pass's (`btbh_gpu_scene_batch_continues_opaque_run`) adds the bit while the prepass runs: a
   prepassed batch draws from its own pipeline and pushes its own alpha cut-off (item 7). With
   `BTBH_GPU_SCENE_PREPASS=0` the bit takes no part, so the runs, the telemetry and the draws are a frame's without it.
   (Until the review of 2026-11-29 the bit was in the shared key, so a flagged batch and its unflagged twin parted in
   every pass, and in the opaque pass under `PREPASS=0` too.)
7. **The opaque pass draws a prepassed batch with `LESS_EQUAL` and depth writes off** (v2's decision of 2026-11-29,
   replacing decision 3's "writes kept on in phase 1"). With writes on the scene shader's `discard` (its alpha cut-off,
   compiled into every scene fragment shader) keeps the depth test late, and the first build's opaque pass gained only
   16 % at 4K High; without writes the test runs early and it gains 44 % (item 14).
   - **Its pipelines** are a set of their own (`BTBHGPUScenePrepassPipelines.opaque`, `[the cover's fragment shader or
     not][vertex shader][shadow set][colour target variant][cull]`, at most 576): a prepassed batch is opaque (blend
     ALPHA, no transparency), has no stencil and never takes the fast unlit shader, so nothing else picks its pipeline.
     They are made, from a copy of the batch with `LESS_EQUAL` (`btbh_gpu_scene_opaque_pipeline_batch`), where its
     `LESS` ones would have been, by the present and the three prewarms; the lazy creation log names them `depth=le`
     (an ordinary `LESS_EQUAL` pipeline is `depth=le+w`). The smoke's kit makes 7 beside the prepass's 6.
   - **`LESS_EQUAL`, not `EQUAL`.** Where the two passes compute the same depth (invariance) both shade the same pixels:
     the nearest flagged surface equals the prepass's depth, everything behind it fails either way. Where they don't,
     `EQUAL` leaves a hole on either side of an ULP and `LESS_EQUAL` only where the opaque pass's depth came out farther.
     `LESS_EQUAL` also keeps the exact-tie rule of item 9 and is the reference's compare in the smoke, and early depth
     testing works for both. So `LESS_EQUAL`.
   - **The depth after the opaque pass** is the prepass's wherever a flagged surface is nearest, and an unflagged
     surface's where it is nearer (it still writes). With writes on, a flagged surface could only write the value
     already there (it passes only where its depth equals the prepass's), so the depth is the same to the bit, and so is
     everything that reads it after the opaque pass: SSAO and its denoise and resolve, the HBAO (with its contact mode),
     SSR in the resolve, the radiance cascades' screen passes, the volumes' apply, the distance pass (the soft
     particles' and the refraction's), the distortion's displaced composite and the fog, a coplanar decal's test, and
     FSR 3's depth input. The copy for the refraction copies colour only. The smoke holds all of them to the byte.
   - **The stencil:** prepassed batches have none (refused), and the prepass clears the stencil as the opaque pass did;
     unflagged stencil writers write in the opaque pass as before.
   - **`discard`:** the scene fragment shaders (`production_model*.frag`, the cover's, the cascades', the 2D-shadow and
     unshadowed variants: all `production_model.frag`) discard in one place, for the alpha cut-off, the dig mask and the
     shattering surface's coverage cut. A flagged batch has no `dug_by` and no SHATTER, and its cut-off is 0, so only a
     fragment whose albedo alpha (texture x vertex x instance x `albedo_alpha`) is negative could be discarded, and one
     the prepass drew would leave its depth without colour: a hole. So the opaque pass pushes a prepassed batch's
     cut-off as -FLT_MAX (since the reviews; no shader changes): every finite alpha is kept, under Metal's fast math too
     (which doesn't promise infinities, so not -infinity). What is still discarded is an alpha of -inf: a host's -inf,
     or a negative product past -FLT_MAX (a vertex alpha times an instance alpha of about 1.8e19 each), absurd inputs. A
     negative alpha then draws as alpha 0 does. Without the bit that fragment is discarded and what lies behind shows;
     with it the surface shows, since the prepass has drawn its depth and nothing behind can draw there (matching the
     unflagged look would need the alpha in the prepass: a fragment shader of its own). The smoke: a flagged plate at
     instance alpha -1 draws, to the byte, as the unflagged plate at alpha 0 (no magenta with the hole finder), where
     the unflagged plate at -1 lets the ground through over its 9,496 pixels. The cover adds no `discard` (it is laid
     after it) and neither does still ice.
8. **Refusals** apply with `BTBH_GPU_SCENE_PREPASS=0` too: the switch ignores the bit, the batches stay what the host
   gave. "A skinned model" is any batch with `animation_library` or `animation_pose`. Since 0.21.0 they are the
   presents' alone: the prewarms drop the bit from such a batch (item 16).
9. **Exact ties, made precise.** At an exact depth tie a flagged surface shows over a surface drawn before it, whatever
   that one's flag; a `LESS` surface drawn after it still doesn't show over it, a `LESS_EQUAL` one still does. So a
   prepassed frame is, to the byte, the frame that draws the flagged batches at `LESS_EQUAL` (with writes) without a
   prepass, but for the stencil (a writer drawn before a flagged surface that hides it marks nothing). Ties come from
   coplanar copies and also from surfaces that meet: along the line where a kit piece's frames enter its slab, or a wall
   meets the ground, the two depths round to the same 24-bit value in a pixel now and then. In the smoke's city at
   320 x 180 that is 0 to 10 pixels a frame.
10. **Invariance on NVIDIA (Windows, driver 621.14):** no `precise` (decision 4), and no hole or z-fighting found, with
    depth writes on (the first build) and off. The smoke holds every flagged frame to the `LESS_EQUAL` reference to the
    byte (a hole would show there) through five post chains, the opaque sort, FSR 3's jitter, the split, the lift and
    renders into targets. RADV (v2 on the Steam Machine and the Deck) and Metal (the Mac session's `check.sh`, which
    runs the new smoke) are still to be checked: items 12 and 15.
11. **The finders.** Two ways the passes can disagree on a platform that doesn't compute the same position in both
    pipelines, and one finder for each:
    - **Holes, `BTBH_DEBUG_PREPASS=1`** (read once a present): a frame that draws a prepass clears its scene colour to
      magenta (1, 0, 1) instead of its clear colour; nothing else changes. A pixel the prepass covered and the opaque
      pass didn't shade (the prepass's coverage reaching past the opaque pass's, or its depth nearer) keeps the
      magenta, because nothing behind the prepass's depth can draw there: a hole is magenta whatever lies behind it. A
      pixel no surface covers at all (the sky, past the ground's edge) is magenta too. The fog and the post chain act on
      it as on any pixel (the fog tints a far hole, FSR 3 accumulates a flickering one). No pipeline, shader or pass:
      the opaque pass's clear colour.
    - **Erosion, `BTBH_DEBUG_PREPASS=2`** (the delta review of 2026-11-29; read once a present or prewarm): the
      opaque pass draws prepassed batches with depth writes, from the ordinary `LESS_EQUAL` pipelines (the first
      build's, made only in this mode). Erosion is the other side of a mismatch, and new with depth writes off: the
      opaque pass shades a pixel the prepass didn't cover (a flagged piece's edge), leaves no depth there, and a
      farther surface drawn after it (the ground, an unflagged prop, a unit) paints over it. The edge loses a pixel,
      flickers under FSR 3, is never magenta and is gone with `BTBH_GPU_SCENE_PREPASS=0`; it isn't a tie (a `LESS`
      surface drawn after a flagged one never wins a tie). With writes the edge keeps its depth and its colour. Where
      the passes agree, writes store what is already there, so a mode-2 frame is the normal frame to the byte, ties
      included (both `LESS_EQUAL`): any pixel that differs between the two is erosion.
    - **The proof in the smoke** (`check_finders`): mode 2 is the normal frame to the byte, the ground first and last.
      A test-only offset moves the prepass's view by 0.6 pixel (`btbh_gpu_scene_set_prepass_test_offset`, internal,
      never set by the library): mode 1 then shows 2,752 magenta pixels inside the city, and the mode-2 frame differs
      from the normal one in 426 pixels along the flagged pieces' edges. In the city without the offset mode 1 turns
      only the sky magenta.
12. **Checking a platform** (v2's Machine checklist: gamescopectl captures of the kit on RADV; rewritten for 0.21.0 to
    the procedure v2 runs). Every capture is the same frame: the same build, scene and camera, held still, from
    launches in lockstep with one seed.
    - **Why not FSR 3.** 0.20.0's text diffed two FSR 3 captures (with `BTBH_FSR3_JITTER=off`, or the same frame of the
      jitter). That can't work: v2 found FSR 3's 4K frames aren't deterministic run to run, even with the jitter off,
      lockstep and one seed, so two launches of one frame already differ and a diff can't tell erosion from FSR 3's own
      variation. SMAA at render scale 1 is byte-exact run to run, so the checklist runs there. One cost: a still SMAA
      frame tests each edge at one sub-pixel phase, where FSR 3's jitter tests many over time, and a mismatch of an ulp
      or so shows only where an edge lands within that margin of a sample centre. So capture a few camera positions (or
      lockstep frames of a slow pan) to sample more phases, each with its own control pair.
    - **1. Control:** capture the frame twice with `BTBH_DEBUG_PREPASS` unset, in two launches, and diff them. They
      must be identical, to the byte: that proves the setup deterministic. If they differ, nothing below can be read;
      find what still moves (the camera, the clock, particles, a seed) first. The control's frame is the normal frame
      for step 3.
    - **2. Holes:** capture it with `BTBH_DEBUG_PREPASS=1`. Any magenta inside the city is a hole; the sky past the
      ground's edge is magenta anyway (no surface covers it). For comparison, the same frame with
      `BTBH_GPU_SCENE_PREPASS=0` (no prepass) shows no magenta anywhere.
    - **3. Erosion:** capture it with `BTBH_DEBUG_PREPASS=2` and diff it against the control's normal frame. Any
      differing pixel is erosion; a clean platform gives none, exact ties included (both frames draw them `LESS_EQUAL`).
      Mode 1 alone can't show erosion: an eroded edge isn't magenta.
    - **Where holes and erosion would show first:** the silhouettes of flagged pieces against the street and the sky
      (edge pixels: a magenta rim, or an eroded one in mode 2's diff); the lifted street pieces (the heightfield's fetch
      in `production_model_lift.vert` and `_detail_table_lift`: speckles over the street); the walls with a world-detail
      table against their glass (two vertex shaders side by side: seams along a pane's frame); far kit (small
      triangles: in play FSR 3's jitter moves their coverage, so a hole there flickers from frame to frame; the
      checklist's still SMAA frame shows it steady); the split's two views (the clip distance: along the line and in
      each half, with each view's camera); billboards (the camera's vectors), the cover's walls (its fragment shader
      variant).
    - **A hole** shows magenta with the finder, and without it the clear or fog colour, never a farther surface (the
      prepass's depth keeps everything behind out). It is gone with `BTBH_GPU_SCENE_PREPASS=0`.
    - **Erosion** shows a farther surface drawn after a flagged piece (the ground, a prop, a unit) through the piece's
      edge, a pixel wide (in play it flickers under FSR 3's jitter); never magenta, gone with
      `BTBH_GPU_SCENE_PREPASS=0`, and gone with `BTBH_DEBUG_PREPASS=2` (step 3's diff).
    - **Z-fighting** shows one of two surfaces' own colours, in stripes or speckles where they overlap or meet, and
      changes from frame to frame as the camera moves; it shows the same with `BTBH_GPU_SCENE_PREPASS=0`, and is never
      magenta.
    - **An exact tie** (item 9) shows the later-drawn flagged surface over the earlier one: a few pixels along lines
      where surfaces meet, steady while the camera holds still, never magenta; with `BTBH_GPU_SCENE_PREPASS=0` the
      earlier one shows there.
    - Any magenta inside the city with mode 1, or any pixel that mode 2 changes, means the platform's driver doesn't
      hold the position invariant across the two pipelines: phase 2's `precise` variants for prepassed batches.
13. **The tests** ("Platforms and testing"): item 3's smoke is `btbh_gpu_scene_prepass_smoke` (with a verify run and a
    cost-log run), item 4 is in `btbh_gpu_scene_order_test`. Item 2 (a prepass mode in every smoke) is not built: the
    new smoke's reference holds the flagged frames to the byte, where the other smokes could only allow ties by count.
    The frame bench gained `+prepass` (the bit on every kit draw, the ground without) and the presets `4k-native` (4K at
    render scale 1 through FSR 3) and `4k-plain` (native 4K, no upscaler); `tools/frame_bench_summary.py` takes
    `--group main+prepass` (a group a line doesn't print counts 0; a name no split line prints fails, as a mistyped
    one). After the review the smoke also holds:
    - a flagged and an unflagged neighbour, identical but for the bit (each wall piece's two halves): the shadow and
      cascade-source runs equal the plain frame's (7 and 2 run draws), the opaque pass parts them while the prepass
      runs (4 run draws to 0), and with `PREPASS=0` the runs, the pipeline binds, the draws and the pixels are the plain
      frame's;
    - the negative alpha of item 7;
    - the two finders of item 11, with the test-only mismatch;
    - the exact pipeline counts (6 and 7, the prewarm 13), also for `_prewarm_render_to_target` (13, then a render into
      the target makes nothing);
    - the `dug_by` refusal through the present and the prewarm (since 0.21.0 the present's alone: item 16);
    - the cost log's pass lines (`prepass_ms`, `prepass_tris`, `prepass_draws`) and model lines (`prepass_ktris`).

    Mutations it catches: the cut-off left at the batch's (the plate magenta: 9,496 pixels), the bit back in the shared
    key (the shadow runs 7 to 0), the opaque key without the bit (7,298 pixels off the reference; the verify mode names
    the pipeline and `alpha_cutoff`).
14. **The cost, measured:**

    The frame bench's kit (`kit4+arena`: 6,000 instances of the 32 kit pieces, 2.16 million triangles in 1,504 draws,
    the ground last; and `kit4+table+arena+groundfirst`), today's frame against `+prepass` (the bit on every kit draw)
    in one process, interleaved over 30 rounds of 8 frames; this PC (Windows 10, Ryzen 9 9950X, RTX 3070 Ti, driver
    621.14, Vulkan), under the perf lock, the build at `b6c1c902` (depth writes off). The opaque pass and the prepass
    from the cost log's split frames (the split's two views: `main_ms + view1_main_ms`), the frame from its whole frames
    (`gpu_ms`, `split=0`); paired medians, 90 % intervals in brackets. "Real" is the frame's net less the opaque pass's
    change (`prepass_ms` holds a split piece's submission floor, about 0.07 ms).

    | Setting | Opaque pass: today to with the prepass | `prepass_ms` | The depth-only pass, real | Frame today | **Frame, net** |
    | --- | --- | --- | --- | --- | --- |
    | 4K High (2560 x 1440, FSR 3), one view | 2.378 to 1.335 ms (-1.043 [-1.054, -1.037]) | 0.521 | 0.424 | 5.131 | **-0.619 [-0.641, -0.606]** |
    | 4K High, split | 2.078 to 1.559 (-0.527 [-0.543, -0.521]) | 0.521 | 0.465 | 3.129 | **-0.063 [-0.077, -0.052]** |
    | 4K at render scale 1 (3840 x 2160, FSR 3), one view | 3.838 to 2.226 (-1.614 [-1.624, -1.606]) | 0.526 | 0.456 | 7.979 | **-1.158 [-1.177, -1.146]** |
    | 4K at render scale 1, split | 3.341 to 2.192 (-1.149 [-1.155, -1.146]) | 0.530 | 0.488 | 4.374 | **-0.660 [-0.670, -0.654]** |
    | Native 4K (3840 x 2160, no upscaler), one view | 3.326 to 1.962 (-1.364 [-1.365, -1.356]) | 0.531 | 0.476 | 4.872 | **-0.887 [-0.899, -0.876]** |
    | Native 4K, split | 3.361 to 2.227 (-1.133 [-1.147, -1.124]) | 0.540 | 0.481 | 4.814 | **-0.652 [-0.658, -0.645]** |
    | Deck preset (960 x 600, FSR 1), one view | 0.815 to 0.666 (-0.153 [-0.163, -0.146]) | 0.502 | 0.446 | 1.259 | **+0.293 [+0.283, +0.300]** |
    | Deck preset, split | 1.304 to 1.271 (-0.033 [-0.046, -0.025]) | 0.520 | 0.455 | 1.690 | **+0.421 [+0.403, +0.431]** |
    | 4K High, ground first, table | 3.170 to 1.528 (-1.641 [-1.695, -1.622]) | 0.522 | 0.430 | 5.934 | **-1.211 [-1.262, -1.179]** |
    | Deck preset, ground first, table | 0.974 to 0.738 (-0.236 [-0.241, -0.233]) | 0.494 | 0.439 | 1.415 | **+0.204 [+0.200, +0.209]** |

    The first build (depth writes on, measured at `87cead1b`), the same runs and analysis: the opaque pass at 4K High
    2.388 to 2.001 (-0.390), the frame **+0.046** in one view and +0.227 split; render scale 1 -0.271 and -0.056; the
    Deck preset +0.385 and +0.435; 4K High with the ground first -0.365.

    After the review's fixes (the opaque run key, the cut-off), 4K High in one view again, twice: the opaque pass 2.387
    to 1.344 ms, the frame **-0.606** [-0.611, -0.588] and -0.589 [-0.612, -0.583]: the same within the noise (the
    kit's flagged draws still continue one opaque run; only the ground is unflagged).

    - **The depth-only pass costs 0.42-0.49 ms here,** not the 0.25-0.35 estimated ("Cost"). It is the same at 0.58 and
      at 8.3 megapixels, and with two views (each clips the other's half away), and it scales with the instances (600
      instances: about 0.04 ms), not with the draws (`kit32` and `kit1`: the same): the kit's small triangles' setup,
      about twice the sun map's pass over the same triangles with its position-only vertex shader.
    - **The CPU** (the Deck preset, 40 rounds): the prepass's 1,504 draws add 0.05 ms of geometry encode a frame (0.05
      µs a draw, [-0.02, 0.08]) and 0.007 ms of preparation: nearly all of them continue one run.
    - **The gate** (decision 13: keep a preset where the frame gains 0.2 ms or more), in this bench: on at 4K High in one
      view (-0.62 ms), at render scale 1 (-1.16, split -0.66) and at native 4K (-0.89, split -0.65); off at the Deck
      preset (+0.29, split +0.42) and, at -0.06, in 4K High's split. v2's own A/B with `BTBH_GPU_SCENE_PREPASS=0`
      decides, as decision 13 says: its pixels are dearer than the bench's (its 4K High opaque pass is 3.5-3.7 ms
      against 2.4).
15. **Open risk: invariance on RADV and Metal** (the review of 2026-11-29). Both passes draw a flagged batch from the
    same vertex shader file with the same inputs, state and blocks (the review traced each), so what is left is the
    driver compiling the vertex stage twice. NVIDIA (Windows) is proven by the smoke; RADV and Metal are not.
    - **RADV** (v2's Steam Machine and Deck): nothing to build. The strongest gate, if v2 can build the renderer's
      tests on the Machine: a Vulkan run of `btbh_gpu_scene_prepass_smoke` there, which holds every flagged frame to
      the writes-on `LESS_EQUAL` reference to the byte (holes and erosion alike, with every post chain, FSR 3 and the
      split). `tools/check.sh` is written for macOS and Linux (CMake, the vendored shadercross and DXC, SPIR-V and MSL
      everywhere and metallib only on macOS, then `ctest`, which runs the smoke), and the smoke's code has a Vulkan path
      for anything not Apple; but it has only been run on macOS, and v2's own Linux build is planned and not yet run
      (`CONSUMERS.md`), so whether it builds on the Machine today is unknown. Otherwise: v2's captures with both
      finders (item 12) before a preset ships with the bit; mode 1 alone can't show erosion.
    - **Metal, what invariance would take.** The shaders go HLSL to SPIR-V (DXC through shadercross) to MSL (SPIRV-Cross
      through shadercross, which sets only the MSL version, 2.4) to `xcrun metal -std=macos-metal2.4` with its default
      fast math and no `-fpreserve-invariance` (`CMakeLists.txt`, the metallib step). Today's MSL has
      `float4 gl_Position [[position]]` and nothing in `shaders/gpu` is `precise`. Two ways, both tried with
      shadercross on a small vertex shader:
      - `[[position, invariant]]`: SPIRV-Cross emits it when the SPIR-V position carries `Invariant` (MSL 2.1 and up),
        and then stops forwarding expressions into it. DXC never emits `Invariant` itself (`precise` gives
        `NoContraction`), but `[[vk::ext_decorate(18)]]` on an `out float4 position : SV_Position` parameter does
        (tried; DXC's source leaves struct members out, and the scene vertex shaders return the position in their
        output struct, so it would move to a parameter). Metal honours `invariant` only with `-fpreserve-invariance` on
        the `metal` command (Apple's spec; not checked here, no Mac), which would go on the files that use it.
      - `precise` on the position math: DXC marks it `NoContraction`, and SPIRV-Cross writes the marked adds,
        subtracts, multiplies and matrix products as `[[clang::optnone]]` helpers on `fma` (`spvFAdd`, `spvFMul`,
        `spvFMulMatrixVector`), which fast math can't fuse or reorder. A vector times a scalar stays a plain `*`, so it
        is partial. (SPIRV-Cross's `invariant_float_math` would do every operation, but shadercross doesn't expose it.)
    - **Other shaders' bytes.** Either way the change lands in the four static vertex shaders the prepass uses
      (`production_model.vert`, `_detail_table`, `_lift`, `_detail_table_lift`), which every scene pipeline uses: their
      SPIR-V and MSL change for every batch, flagged or not, on every platform (`Invariant` or `NoContraction` reach
      Vulkan too), and `-fpreserve-invariance` on the whole metallib loop would reach every Metal shader's compile.
      Confined to prepassed batches it is four variant shaders (the same sources with a define, as the `_hdr` ones)
      used only by the prepass's pipelines and the prepassed opaque ones, with the flag on those four files: phase 2's
      `precise` variants. Not built: it adds shaders and pipeline paths and changes the Vulkan pipelines proven on
      NVIDIA, and it can't be checked on this machine (no Mac); the gate below catches what it would fix.
    - **Gate:** before any Mac consumer sets the bit, the Mac session's `check.sh` must pass
      `btbh_gpu_scene_prepass_smoke` (the flagged frames held to the `LESS_EQUAL` reference to the byte: a hole fails
      it). If it fails, the variants above. No Mac consumer uses the bit today.
16. **The prewarms after 0.20.0** (0.21.0, `feature/0.21.0-small`; v2's asks after adopting 0.20.0, which sets the
    bit by material on templates that serve several kinds and presets):
    - **A prewarm drops the bit where the prepass can't draw the batch** (`BTBH_GPU_SCENE_HAS_PREWARM_DROPS_PREPASS`).
      `btbh_gpu_window_scene_prewarm`, `_prewarm_views`, `_prewarm_render_to_target` and its `_view` form no longer
      refuse a flagged batch on item 8's list (transparent or refracting, not `LESS`, a stencil, `alpha_cutoff`,
      `dug_by`, DISSOLVE or SHATTER, skinned): they prewarm it as without the bit, from a copy of the batches with those
      bits cleared (`btbh_gpu_scene_prewarm_internal`; made only when such a batch is there). The presents still refuse
      it (decision 5). The asymmetry is on purpose: a present draws what it is given, and a flagged batch it can't
      prepass fails loudly there; a prewarm makes pipelines only, and the one present that can draw such a batch draws
      it without the bit, so its unflagged pipelines are what a frame needs. With `BTBH_GPU_SCENE_PREPASS=0` the same.
    - **Both variants from one template, a flag on the prewarm call** (v2's choice over a batch bit):
      `BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS` in `BTBHGPUScenePost.prewarm_flags`. The prewarms had no options
      field, so the post gains one the way `opaque_sort` and `flags` came: in a reserved byte, `temporal_reserved[0]`
      (now `prewarm_flags`, `temporal_reserved[2]` after it; the post keeps its 432 bytes and every other field its
      place; `BTBH_GPU_SCENE_HAS_PREWARM_FLAGS`). Every prewarm takes a post, so the flag reaches all four, and
      `_prewarm_render_to_target` keeps it in its render post. Presents and renders ignore the byte, as they ignored
      the reserved one, so one post serves both; a prewarm refuses a bit it doesn't know (bit 1 up). With the flag a
      prepassed batch's pipelines without the bit are made too (`btbh_gpu_scene_ensure_model_pipelines`, beside the
      erosion finder's extra ones): its `LESS` opaque ones, from the batch itself, plain and covered as the batch
      takes them, so the template's kind draws with the bit, without it or both in one frame (the walls' neighbours)
      without a creation. `prewarm_created_count` counts them. In the smoke's kit the flag adds exactly what a prewarm
      of the unflagged scene adds after the flagged one, and one prewarm with it covers presents and renders of the
      flagged, the unflagged and the both-ways scene. A batch whose bit the prewarm dropped gets nothing more.
    - **Nothing changes for a game that uses neither:** no pipeline, allocation or wait; the copy and the extra
      pipelines exist only in a prewarm with a dropped bit or the flag.
    - **The tests:** `btbh_gpu_scene_prepass_smoke`'s `check_refusals` (the presents still refuse; the prewarms of the
      same batches pass), `check_prewarm_dropped` (a prewarm with the bit on every batch the prepass can't draw makes
      no prepass pipeline for them: a prewarm of the unflagged scene after it makes nothing, nor does its present; the
      flagged present is refused), `check_prewarm_both` and `check_presents_ignore_prewarm_flags` (with every prewarm
      bit set a present is the frame without, to the byte); `btbh_gpu_scene_order_test` holds the byte's place.
