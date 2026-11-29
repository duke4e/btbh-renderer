# RFC 0021: Half-resolution screen-space reflections: the trace at half the render size, evened out, and taken up by depth and normal over the scene

- **Status:** Accepted (2026-11-28): v2 took the recommendation on all 11 questions ("Decisions (v2, 2026-11-28)"
  at the end). For the release after 0.19.1, before RFC 0016 and RFC 0011 phase 2. Phase 1 implemented on
  `feature/0.20.0-half-res-ssr` (from `release/0.19.1`) for 0.20.0, not yet released; where it departs from this text,
  see "Phase 1 as built" (the end). Phase 2, the temporal filter v2 asked for after its test of 0.20.0, is
  [0021-phase2.md](0021-phase2.md): accepted 2026-11-29 (v2's answers), for 0.22.0.
- **Requested by:** Be The Bullet Hell v2. Its perf round of 2026-11-27 (`v2/docs/perf-2026-11-27.md:330`, item 3:
  "Trace SSR at half resolution with a depth-aware upscale ... -1 to -1.5 ms at 4K", for SSR and HBAO together) and
  its coordinator's handoff (`v2/docs/handoff-2026-11-25.md:16`: "Next at the renderer: 0.19.1 ..., then half-res SSR")
- **Affects:**
  - Be The Bullet Hell v2 adopts it (opt-in, a post flag).
  - Be The Bullet Hell (v1, Swift), CHIMERA and Tyrian3D change nothing. A frame without the flag runs today's passes
    and pipelines and draws the same image to the byte.
  - Three shader files are new (wrappers of the resolve's source). `production_ssao_resolve.frag.hlsl` gains `#if`
    blocks only, and its compiled bytes stay today's (checked in the experiment: all 105 SPIR-V files and their MSL kept
    their bytes, but for the three FSR 3 MSL files that differ in every build).
- **Issue:** none; v2 answers through its session
- **Depends on:** nothing. It only has to be ordered with:
  - **RFC 0014's scene views (0.16.0) and 0.16.1's margin and fade by the line.** The split keeps both.
  - **RFC 0020's cover and ice (0.18.0).** They change the roughness and normal the reflections read; nothing to change.
  - **RFC 0016 (a depth prepass, drafted beside this one).** If it lands a depth pyramid, the trace could step through
    it (phase 2 here). Nothing in phase 1 waits for it.
  - **0.19.1** takes no post flag bit, so bit 4 is free on master and on `release/0.19.1`.
- **Sources:**
  - Line references are master `9fa35bf1` (v0.19.0 plus a doc commit).
  - Short names: `scene.c` and `internal.h` for `src/gpu/btbh_gpu_*`; `btbh_gpu.h` for `include/btbh_gpu/btbh_gpu.h`;
    `resolve.frag` for `shaders/gpu/production_ssao_resolve.frag.hlsl`; `model.frag` for
    `shaders/gpu/production_model.frag.hlsl`; other shaders under `shaders/gpu/`.
  - v2: main `7921cfc8d`, paths under `v2/`. Read only.
  - Every GPU number marked measured is this PC's RTX 3070 Ti on Vulkan, through the cost log's pass frames
    (`BTBH_GPU_COST_LOG=1 BTBH_GPU_COST_PASSES=1`), under the machine's perf lock with no game running.
  - The pictures named here (`renderer-rfc0021-*.png`) and the experiment's patch (`renderer-rfc0021-experiment.patch`)
    are in the renderer sessions' notes folder, with `renderer-rfc0021-half-res-ssr.md`.

## Need

### What v2 measured

v2's perf round put the reflections third among its costs at 4K (`perf-2026-11-27.md:330`, `:451-453`):

| v2's cost log, the boss fight, this PC | 4K High (Auto: 2560 x 1440, FSR 3) | 4K at render scale 1 (FSR 3 as the AA) | Source |
| --- | --- | --- | --- |
| The reflections (`ssr`: the resolve with SSR) | **0.70 ms** | **1.49 ms** | `perf-2026-11-27.md:620` |
| HBAO (`ao`) | 0.52 | 1.11 | `:621` |
| The whole frame (unsplit frames) | 8.19 | 13.89 | `:643` |
| `ssr=0` (SSR off) | | ssao -1.41 ms | `:198` |
| The kit's glass roughened past 0.35 (`BTBH_KIT_GLASS=rough`: the panes trace nothing) | | ssao 2.68 -> 2.08 (-0.60) | `v2/crates/v2-render/src/scene.rs:1066-1069` |
| The split at 67 % (0.16.1) | 0.42-0.43 ms | | `perf-2026-11-27.md:701-702` |

- **Glass is 40 % of it.** About 0.6 of the 1.49 ms at scale 1 is the kit's window panes (roughness 0.12,
  `scene.rs:427`, `:455`); the rest is the river, the paving and streets where it rains, and the pass's fixed part.
- **Where it's on:** High and Medium (`v2/crates/v2-game/src/graphics.rs:314-315`). Low and the Deck preset run
  without it (`LOW`, `:317`, `:509-510`): the Deck preset pays nothing today, and the question there is whether half
  resolution makes the reflections affordable (question 3).
- **v2's settings:** intensity by mood (5 by day, `v2/crates/v2-game/src/visuals.rs:461`; 4, 7 and 4.8 in the
  others), `ssr_max_roughness` 0.35, `ssr_max_distance` 24, `ssr_thickness` 0.6 (`visuals.rs:939`),
  `SSR_SURFACE_REFLECTIVITY` and `SSR_FACING_HITS` (`v2/crates/v2-platform/src/light.rs:602-611`). The split runs
  FSR 1 with SMAA medium, native under Auto while it has room, else at 67 % (`v2/crates/v2-game/src/split_view.rs:1-11`).
- **What this RFC can give:** the reflections' half of v2's hope. Measured below: about 0.25-0.30 ms of v2's 0.70 at
  4K High, 0.6-0.7 of its 1.49 at native 4K. HBAO is a separate question (it already runs at half size).

### Measured on this PC: today's reflections in the frame bench

The frame bench (`Tests/btbh_gpu_frame_bench.c`) had no reflections and no split, so the experiment gave it options
(kept in the experiment's patch, not on this branch):

- `+ssr`: v2's settings above. `+floor`: the same with nothing glossy enough (`ssr_max_roughness` 0.0001), so every
  pixel takes the early exit: the pass's fixed part.
- The bench's city (2,000 draws of wall pieces with window frames, sills and ledges on 64 x 48 lots, the sun's shadow,
  8 lamps, HBAO) in RFC 0020's `cover-off` mode (a river across it, roughness 0.07), plus `+glass`: every fourth draw
  is v2's window glass (pattern 5, roughness 0.12 of the ORM's mean). The pieces' ORM is the bench's noise texture, so
  about a quarter of the wall texels fall under 0.35 and reflect in speckles. That is the **dry** scene.
- `+wet`: v2's rain (`surface_wetness` 1, the ground as v2's paving, pattern 4, with its puddles). `+smooth`: no noise
  ORM (matte walls, as v2's kit; the glass at 0.12 everywhere), with the rain.
- Presets: the bench's `deck` and `4k` (v2's 4K High), and new `native4k` (3840 x 2160, FSR 3 at scale 1) and `1440p`
  (2560 x 1440, native, SMAA). `+split`: `btbh_gpu_window_scene_present_views` with two cameras 40 units apart, split
  down the middle, FSR 1 with SMAA medium where the view had FSR 3 (native 4K: SMAA medium alone), as v2's split runs.

All runs 2026-11-28 between 23:03 and 23:24 under the perf lock, no game running: each preset's windows interleaved
over 40 rounds of 8 frames, about 70-75 pass frames a window (native 4K in groups of three or four windows: six 4K
windows page the 8 GB card's memory). Medians in ms, the 10th-90th percentiles in brackets.

| Setting (render, output) | Frame, no SSR | HBAO (`ao`) | `ssr` with nothing reflecting | **`ssr` today** | Frame, today minus no SSR |
| --- | --- | --- | --- | --- | --- |
| 4K High (2560 x 1440 FSR 3 to 3840 x 2160), one view | 5.394 | 0.349 | 0.112 | **0.902** (0.863-0.976) | +0.897 (+0.860..+0.966) |
| 4K High, split (FSR 1, SMAA medium) | 5.909 | 0.321 | 0.102 | **0.744** (0.722-0.773) | +0.702 |
| Native 4K (3840 x 2160, FSR 3 at scale 1), one view | 8.267 | 0.748 | 0.250 | **1.895** (1.830-1.977) | +1.917 (+1.821..+1.976) |
| Native 4K, split (SMAA medium) | 5.086 | 0.705 | 0.232 | **1.684** (1.625-1.774) | +1.717 |
| 1440p (2560 x 1440, SMAA), one view | 3.084 | 0.339 | 0.105 | **0.821** (0.796-0.865) | +0.830 |
| 1440p, split | 3.087 | 0.316 | 0.097 | **0.757** (0.736-0.783) | +0.774 |
| Deck preset (960 x 600 FSR 1 to 1280 x 800), one view | 1.378 | 0.061 | 0.014 | **0.155** (0.142-0.170) | +0.167 |
| Deck preset, split | 2.204 | 0.063 | 0.012 | **0.150** (0.141-0.161) | +0.151 |
| 4K High, rain; matte walls with rain | 5.629; - | 0.354; 0.349 | 0.125; 0.120 | **1.061; 1.031** | +1.064; +1.037 |
| 4K High split, rain | 4.123 | 0.322 | 0.096 | **0.927** | +0.936 |
| Native 4K, matte walls with rain | 8.907 | 0.757 | - | **2.251** | +2.279 |
| Deck preset, rain | 1.421 | 0.065 | 0.017 | **0.205** | +0.218 |

- **The bench is v2's order of size.** Today's `ssr` is 0.90 ms at 4K High and 1.90 at native 4K in the dry scene; v2
  measured 0.70 and 1.49 in its boss fight: 0.78 of the bench's at both sizes. So the bench's ratios carry over.
- **The fixed part is small.** With nothing reflecting the pass costs 0.10-0.13 ms at a 2560 x 1440 render, 0.23-0.25
  at native 4K, 0.01-0.02 at the Deck preset: an eighth of today's cost. Seven eighths is the march on the pixels that
  reflect, so the rays are what half resolution has to cut.
- **HBAO is a neighbour, not a partner:** 0.35 ms at a 2560 x 1440 render, 0.75 at native 4K, 0.06 at the Deck preset,
  the same with the reflections on, off or at half size.
- **The split** costs a little less than one view (each view's rays stop at the line), as v2's 0.42 against 0.70 says.
  **1440p** costs what 4K High does: the same render size, and FSR 3 doesn't touch the pass.

### What half resolution saves (the experiment)

The same runs with the reflections traced at half size (the design below, before its denoise) and, for comparison, at
quarter size. The trace stays in the `ssr` step; the upsample was timed as a step of its own. The denoise, measured in
a second run (23:21-23:23, the same conditions, against today's and half again), adds 0.020 ms at 4K High (0.031 in the
rain), 0.017 in its split, 0.036 at native 4K and 0.006 at the Deck preset.

| Setting | `ssr` today | **Half: trace + upsample** | Saved | Quarter | Frame, half minus no SSR |
| --- | --- | --- | --- | --- | --- |
| 4K High, one view | 0.902 | **0.475** (0.298 + 0.177) | **-0.43 (47 %)** | 0.331 | +0.472 (today +0.897) |
| 4K High, split | 0.744 | **0.437** (0.277 + 0.159) | -0.31 (41 %) | 0.298 | +0.406 |
| Native 4K, one view | 1.895 | **0.987** (0.628 + 0.359) | **-0.91 (48 %)** | 0.660 | +0.994 (today +1.917) |
| Native 4K, split | 1.684 | **0.897** (0.575 + 0.322) | -0.79 (47 %) | 0.607 | +0.914 |
| 1440p, one view | 0.821 | **0.459** (0.270 + 0.189) | -0.36 (44 %) | 0.344 | +0.472 |
| 1440p, split | 0.757 | **0.427** (0.268 + 0.159) | -0.33 (44 %) | 0.295 | +0.436 |
| Deck preset, one view | 0.155 | **0.103** (0.066 + 0.037) | -0.05 (34 %) | 0.078 | +0.117 |
| Deck preset, split | 0.150 | **0.095** (0.064 + 0.032) | -0.06 (37 %) | 0.075 | +0.105 |
| 4K High, rain; matte walls with rain | 1.061; 1.031 | **0.650; 0.659** (0.355 + 0.295; 0.347 + 0.312) | -0.41; -0.37 (39 %; 36 %) | 0.481; 0.502 | +0.645; +0.669 |
| 4K High split, rain | 0.927 | 0.592 (0.316 + 0.276) | -0.34 (36 %) | 0.446 | +0.607 |
| Native 4K, matte walls with rain | 2.251 | 1.328 (0.723 + 0.605) | -0.92 (41 %) | - | +1.340 |
| Deck preset, rain | 0.205 | 0.132 (0.081 + 0.051) | -0.07 (36 %) | 0.101 | +0.148 |

- **Half resolution takes 36-48 % off the reflections** at the 4K-class sizes, and about a third at the Deck preset.
  The frame moves by as much (paired by round), so nothing else pays for it.
- **Not three quarters:** the trace keeps a third of today's cost (a quarter of the rays, plus three gathers a texel
  over the whole frame), and the upsample adds 0.16-0.31 ms at a 2560 x 1440 render: every pixel near a traced texel
  works out four plane depths and reads four normals. Both have room (phase 1 counts half a day for cheaper weights);
  the costs here are as measured.
- **Quarter saves only 0.14-0.20 ms more than half** at 4K High, 0.33 at native 4K (the upsample doesn't shrink with
  it).

## What exists today

### The pass the reflections run in, and its neighbours

The reflections have no pass of their own. They ride the SSAO's resolve, a full-screen pass at the render size
(`resolve.frag`), which runs whether the SSAO does or not (`scene.c:10956-10963`). In the frame's order, between the
opaque and the transparent pass (`scene.c:14142-14376`):

| Step | Where | Size | With v2's settings (HBAO, SSR, no cascades) |
| --- | --- | --- | --- |
| The cascades' resolve and compose (`rc_screen` group) | before the post input is set; the scene's colour becomes their output | render | Off (v2's cascades are off in every preset, and a split never runs them) |
| **HBAO**: occlusion, denoise, resolve laid over the scene (`ao` step) | `scene.c:14142-14201`, `btbh_gpu_scene_encode_hbao` `:9706-9790` | half, half, render | Runs |
| SSAO and its denoise (`ssao_enabled` 1) | `scene.c:14225-14291` | half | Skipped: "Reflections alone skip the occlusion passes" |
| **The resolve with the reflections** (`ssr` step) | `scene.c:14292-14376`, `"BTBH SSAO Resolve"` at `:14346` | render | Runs for the reflections alone: `post_uniforms.ssao_enabled` is 0 (`:14060-14064`), the shader returns `scene + reflection` (`resolve.frag:619-623`) into `ssao_resolved_texture`, which becomes the post input (`scene.c:14366`) |
| The distance pass, then the transparent pass | `scene.c:14377-` | render | As before |

So in v2's setting the `ssr` step is the reflections' whole cost: the march on the pixels that reflect, plus a fixed
part on every pixel (the shader reads the depth, roughness and unlit mark first; the pass reads the scene's colour and
writes an RGBA16F copy of it, reflecting or not). HBAO shares nothing with it but the targets it reads. With the SSAO
(`ssao_enabled` 1, not v2) the same pass also lays the occlusion, and the cost log puts it in `ssr` too
(`internal.h:820-822`). With the cascades on, the reflections read the cascades' material targets for F0
(`ssr_options.x`, `scene.c:14066-14069`) and the resolve composes the contact AO (`resolve.frag:624-651`). The
reflection is added last either way.

### The trace

`screen_space_reflection` (`resolve.frag:387-571`), per render pixel:

| Step | Where | What it reads | At half resolution |
| --- | --- | --- | --- |
| Gate | `:396-408` | depth (sky: none); `ambient_specular.a`, the roughness (at or above `ssr_controls.y` = `ssr_max_roughness`: none); the emission's alpha (above 0.5: unlit, none) | The gate stays per render pixel, in the upsample: glass panes, puddles and ice cracks keep their full-resolution edges |
| The ray | `:409-414` | the normal; `flat_surface_normal` (`:348-360`) snaps it to the ground or a wall, and the ray leaves along the flat normal bent a quarter toward the shading normal; a ray straight back at the camera, or grazing its own surface, reflects nothing | Taken at one pixel of each 2 x 2 block |
| The march | `:415-522` | up to 24 steps from 0.12 render units, each 1.18 times the last, dithered per pixel (`:416-418`), out to `ssr_max_distance`; each step one bilinear read of the full-resolution depth (`:461`) | Unchanged, a quarter as many rays |
| The hit | `:462-517` | five halvings back to the crossing (`:470-484`); a hit within `ssr_thickness` behind the surface (`:488-489`) | Unchanged |
| `SSR_FACING_HITS` (0.10.0) | `:491-512` | the hit's normal: a surface facing along the ray is passed and the march goes on; the hit kept fades as its surface turns edge on and as the ray passes farther behind it (`hit_confidence`, `:507-511`) | Unchanged; the confidence travels with the hit's colour |
| Fades | `:527-541` | the screen's edge (within 1/12 of the frame), the march's end (from 60 % of the reach), the roughness (from half of `ssr_max_roughness`), and with two views 0.16.1's line fade | The edge, end and line fades belong to the ray: at half resolution. The roughness fade belongs to the pixel: in the upsample |
| Blur | `:542-555` | rough surfaces average five reads of the scene round the hit, the wider the farther (`roughness * t * 0.004`, at most 0.012 of the frame) | At the traced pixel's roughness |
| Weight | `:556-570` | F0: the cascades' (`ssr_options.x`), or under `SSR_SURFACE_REFLECTIVITY` the reflectivity in the ambient target's alpha (`ssr_options.y`), else 0.04; Schlick's Fresnel on the bent normal; times `ssr_intensity`, at most 0.5 | Per render pixel, in the upsample |

**`SSR_SURFACE_REFLECTIVITY` (0.9.0):** with it the opaque pass writes the F0's luminance to the ambient target's alpha
and marks unlit surfaces in the emission target's alpha (`model.frag:1874-1880`; unlit_enabled bit 64, set at
`scene.c:14785`). Without it, and without the cascades, every pixel reads as unlit and the pass returns early. Glass
(detail pattern 5) reflects as F0 0.12 (`model.frag:1995`, `:2653-2656`). The roughness is the target's alpha, written
for every opaque pixel (`model.frag:1858-1861`).

**The cover and still ice (0.18.0)** change only those inputs: a covered pixel's roughness moves to the layer's
(`model.frag:2486`; snow and sand are rough, so they never reflect), its normal toward the cover's relief (`:2485`), and
glass under it keeps only `1 - c` of its reflectance (`:2489`); mud's puddles go glossy, down to 0.12 in the rain
(`:2477-2479`). Still ice's clear plates are 0.06 and its cracks and frost 0.6 (`production_cover.hlsli:286`,
`:298-299`), each plate tilted by its own hash (`:241-257`): glossy plates parted by rough lines a pixel or a few wide.

**What the reflection feeds:** it is added to the opaque scene's colour before the transparent pass, so the transparent
and refracting batches, the HDR composite (fog, bloom), the grading, the anti-aliasing and FSR 3 see it as part of the
scene. It has no motion vector of its own (a pixel moves with its surface, not with what it reflects) and no entry in
FSR 3's reactive mask, which only the transparent pass writes.

### Inputs a reduced trace could read

| Input | Where | For a half-resolution trace |
| --- | --- | --- |
| The depth target | `D24_UNORM_S8_UINT`, or `D32_FLOAT_S8_UINT` where that is missing (`scene.c:4515-4537`); one mip (`:4858`); sampled with the linear `scene_color_sampler` | What today's march reads. Reading it from a quarter as many rays keeps every hit exact |
| HBAO's half-size target | `R16G16_FLOAT`, (w + 1) / 2 x (h + 1) / 2 (`scene.c:2888-2932`): the visibility and the view depth of one pixel of each block, by turns the block's nearest and farthest in a checkerboard (`production_hbao.frag.hlsl:88-115`, `:259`) | A half-size view depth exists, but only with `ssao_enabled` 2, as a 16-bit float (steps of 0.06 render units at 100 units out), and its checkerboard of nearest and farthest is made for the AO's upsample: alternate texels would step in and out of every edge |
| The SSAO's half-size targets | `R8_UNORM` (`scene.c:5032-5035`) | Occlusion only |
| A depth pyramid (HiZ) | None in the renderer | Would let the march take long steps through empty space; RFC 0016's prepass may bring one |

**So the trace reads the full-resolution depth:** no new resource, no new pass, no precision lost, and the march, its
thickness test and `SSR_FACING_HITS` stay exactly today's. A half-size depth or a pyramid is phase 2, only if the
march's reads ever show (they don't: below, the half-size trace is a third of today's cost for a quarter of the rays,
and the rest is the gathers and the upsample).

### Views (0.16.0, 0.16.1)

- **Clipped passes.** With two views each screen-space pass draws every view's full-screen triangle clipped to its half
  (`production_post_view.vert.hlsl`; `btbh_gpu_scene_render_fullscreen_views`, `scene.c:10276-10317`), with its own
  block: its matrices and its half as a plane in UV, `ssr_hit_options.yzw` (`scene.c:14104-14122`). The half-size SSAO
  and HBAO passes do the same at their size (`scene.c:14225-14245`, `:10319-10410`). Their view pipelines are a table
  (`BTBH_GPU_SCENE_VIEW_PIPELINE_*`, `scene.c:452-460`), made in `btbh_gpu_scene_ensure_view_pipelines`
  (`:10091-10170`).
- **Reads.** A read takes only what its own view drew: texel centres 0.625 render pixels inside the view's line
  (`view_own_side`, `resolve.frag:61-64`), filtered reads `0.5 + |nx| + |ny|` texels inside it (`line_margin`,
  `:102-106`). The SSAO's upsample skips the other view's taps and falls back to the band's own (`resolve.frag:284-303`).
- **The march by the line (0.16.1).** A step that would cross the line ends at the margin and is the last
  (`:437-456`, `view_side_in_clip` `:82-86`); a hit fades from 24 render pixels of the view's edge to nothing at the
  margin (`:532-541`).

### The rules to keep

- **Zero means as before:** a frame without the new flag runs today's passes and pipelines and draws the same bytes.
- **Unknown flag bits are refused** (`scene.c:7752-7757`), so a host can't set the flag on an older renderer unnoticed.
- **The cost log's steps** (`internal.h:819-845`): v2's parsers read `ssr_ms` and `ao_ms`.
- **The prewarm and the lazy creation log** (`btbh_gpu.h:2856-2866`): nothing made after the first frame.

## Designs considered

### What the trace reads

| | Reads | New | Hits | Verdict |
| --- | --- | --- | --- | --- |
| **(a) A quarter of the rays against the full-resolution depth (recommended)** | Today's march from one pixel of each 2 x 2 block | The half-size output | Exactly today's: same depth, thickness test and `SSR_FACING_HITS` | **Recommended**; the experiment is this design |
| (b) The same against a half-size depth (each block's nearest, 32-bit) | A quarter of the texels a step: fewer cache misses | A pass and a target (7.4 MB at 4K High) | A thin object one pixel wide is kept by the minimum but drawn twice as thick; a hit's depth is up to a block off | Phase 2, only if the march's reads dominate a later scene |
| (c) HBAO's half-size view depth | Free when HBAO runs | Nothing | 16-bit, and a checkerboard of each block's nearest and farthest | Rejected: only with `ssao_enabled` 2, and alternate texels step in and out of every edge |
| (d) A depth pyramid (HiZ) | Long steps through empty space | A pyramid pass | Exact | Later, if RFC 0016's prepass brings one |

### How the reflection gets back to full resolution

| | Cost at 4K High, on top of the trace (measured where a number is given) | Look | Verdict |
| --- | --- | --- | --- |
| Bilinear | Least | Wall colour bleeds onto the street at every contact, sky onto glass | Rejected |
| Depth-aware only (as the SSAO's upsample) | Small | Bleeds where a wall meets the street (the depths agree there) | Not alone |
| **Depth- and normal-aware, four taps** | 0.16-0.31 ms at a 2560 x 1440 render | Edges kept where the depth or the flat normal changes; the pixel's own gate, Fresnel and roughness fade at full resolution | **Recommended** |
| **A half-size denoise first** (3 x 3 texels under a tent, by depth) | +0.02-0.04 ms (+0.006 at the Deck preset) | Takes more than half of FSR 3's shimmer and two thirds of the holes away, for a little more blur (measured, under "Cost") | **Recommended, with the four taps** |
| A wider upsample (4 x 4 texels under a tent) | +0.20-0.40 ms | Shimmer and holes a little worse than with the denoise (0.76 % and 0.65 % against 0.55 % and 0.44 %) | Rejected: as dear as today's trace in the rain |
| The traced pixel turning through the block each frame, for FSR 3 to accumulate | As half | More flicker, not less (below) | Rejected |
| A temporal filter of the half-size reflections (reprojected history, clamped) | A pass and 7.4 MB | The usual cure for few rays | Phase 2, only if question 5 needs it |

**Where the upsample writes.** In v2's setting the resolve exists only for the reflections and copies the scene to add
them. The upsample instead draws over the post input with HBAO's resolve blend (`target + rgb`, its alpha kept;
`btbh_gpu_scene_hbao_over_blend`, `scene.c:2782`), and discards every pixel that doesn't reflect, so the full-size copy
goes too. It can't read the scene's colour while it draws over it, and doesn't need to: the trace already read the hits'
colours. (Today's full-resolution trace can't do the same: it reads the scene's colour at its hits.) With the SSAO or
the cascades' contact AO the resolve still has the occlusion to lay; it runs as today with the reflections' intensity 0
in its block (no march), and the upsample draws over its output. The resolve adds the reflection last, so the sum is
the same.

### Resolution

| | Rays | `ssr` at 4K High, dry / rain (measured) | Look at 4K High, rain (R's mean error over 6 x 6 output blocks) | Verdict |
| --- | --- | --- | --- | --- |
| Full (today) | 1 a pixel | 0.902 / 1.061 ms | - | |
| **Half each way, with the denoise** | 1/4 | **0.498 / 0.685** | 2.5 levels (half without the denoise: 2.2) | **Recommended** |
| Quarter each way | 1/16 | 0.331 / 0.481 | 4.0 levels; blocky at the Deck preset (`renderer-rfc0021-deck-rain.png`) | Rejected: 0.17-0.20 ms more saved than the proposal at 4K High, blocky, and FSR 3's shimmer three times half's |
| Checkerboard (every other pixel, the rest from its neighbours) | 1/2 | estimated 0.6-0.65 / 0.75-0.8 (the fixed part, half the march, a fill pass) | Closer to full than half | Rejected: half the saving of half resolution for a look v2 can't tell apart at 4K |

### The switch

| | An older renderer given it | Room | Verdict |
| --- | --- | --- | --- |
| **A post flag, bit 4 (recommended)** | Refused: unknown `flags` bits fail the present (`scene.c:7752-7757`) | Bits 4-7 are free (bit 3 is the distortion's) | **Recommended**: as `SSR_SURFACE_REFLECTIVITY` and `SSR_FACING_HITS` came |
| A quality byte in `temporal_reserved` (`btbh_gpu.h:1789`, three bytes) | Silently ignored: the bytes have never been read or checked | Values for half, quarter, checkerboard | Rejected: an older renderer would draw full resolution without a word, the bytes belong to the temporal block, and quarter and checkerboard aren't wanted |

## Proposal

```c
/* BTBHGPUScenePost.flags, appended after BTBH_GPU_SCENE_POST_DISTORTION: */
    /* Screen-space reflections traced at half the render size each way (RFC 0021, asked for by Be The Bullet Hell v2):
     * a quarter of the rays, each from a pixel of a 2 x 2 block that reflects, evened out over their neighbours. Every
     * pixel that reflects then takes them from the four texels round it, weighted by their depth and flat normal against
     * its own, with its own Fresnel, intensity and roughness fade: glass panes, puddles and ice cracks keep their
     * full-resolution edges, and what they reflect is half as sharp.
     * - Without SSR (ssr_intensity, ssr_max_roughness or ssr_max_distance 0) it changes nothing.
     * - With the SSAO (ssao_enabled 1) or the radiance cascades' contact AO, the resolve still lays the occlusion and
     *   the reflections are added over its result; otherwise the resolve doesn't run and they are added over the scene.
     * - Scene views: each view traces and takes up its own half; no read crosses the line, and the fade by the line is
     *   0.16.1's.
     * - With it the prewarm (and _prewarm_views) also makes its passes' pipelines and the half-size targets.
     * - Needs production_ssr_trace.frag, production_ssr_denoise.frag and production_ssr_upsample.frag beside the
     *   present's post fragment shader. A frame with SSR and the flag without them fails with BTBH_GPU_INVALID_ARGUMENT
     *   naming the file; so does a prewarm with the flag and SSR.
     * - Renders into targets (render_to_target, target views) take it too, at the target's render size. */
    BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION = 1u << 4

/* Defined when BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION exists (since 0.20.0). */
#define BTBH_GPU_SCENE_HAS_SSR_HALF_RESOLUTION 1
```

Nothing else in the API changes: the SSR's four floats keep their meaning, and the report gains nothing (the cost log
says which passes ran).

### What a frame with the flag does

**The trace** (`production_ssr_trace.frag`, at ceil(W / 2) x ceil(H / 2), into an RGBA16F target of that size):
- Each texel reads its block's four depths, roughnesses and unlit marks in three gathers at the block's shared corner.
- The first of the four, in the order top-left, bottom-right, top-right, bottom-left, that passes today's gate (not sky,
  smoother than `ssr_max_roughness`, not unlit, on its view's own side) is traced with today's march, hit test,
  `SSR_FACING_HITS`, blur and fades, from its own position, normal and dither.
- rgb: the hit's colour (blurred by that pixel's roughness) times the ray's own fades: the screen's edge, the march's end,
  the line between views, the facing hit's confidence. a: that pixel's view depth. A block with no pixel that reflects
  writes a = -1.
- The traced pixel is the same every frame (no turning with the frame or the jitter: question 6).

**The denoise** (`production_ssr_denoise.frag`, at the same size, into a second RGBA16F target): each texel that traced
takes the 3 x 3 texels round it under a tent (1, 1/2, 1/4), each weighted by `saturate(1 - |z_t - z_c| / (0.02 z_c +
0.02))` on the view depths, skipping texels that traced nothing or lie on the other view's half; a keeps the texel's
own depth.

**The upsample** (`production_ssr_upsample.frag`, at the render size, drawn over the post input with HBAO's resolve blend:
`target + rgb`, alpha kept):
- It reads the four texels round the pixel first, and discards when none traced a ray. One of them always holds the
  pixel's own block, so a pixel that reflects is never skipped here, and most of a city's pixels stop after four reads
  of a target a quarter the size.
- Then today's gate at the pixel itself (sky, roughness, unlit, and a ray straight back at the camera or grazing its
  surface): a pixel that fails it discards.
- Each texel's weight: bilinear, times `exp(-|z_t - z_p| / (0.01 z_p + 0.02))` with z_t the texel's view depth and z_p
  the view depth where the pixel's flat plane (its position, its snapped normal) meets the camera's ray through the
  texel's centre (so a slanted street or wall keeps its neighbours, and a step to another surface doesn't), times
  `(flat(n_t) . flat(n_p))^8` with n_t the normal target read bilinearly at the texel's centre (the block's average).
  Flat normals, so ripples, rain rings, puddles' bumps and the ice plates' tilts don't part neighbours. A texel on the
  other view's half, or in the band by the line, counts for nothing (`view_own_side`, as the SSAO's upsample). With no
  weight left the pixel discards: no reflection rather than a wrong one.
- The result times the pixel's own Fresnel (its F0 as today: the cascades', the reflectivity, or 0.04; its bent
  normal), `ssr_intensity`, the 0.5 cap and the roughness fade.

**With the SSAO or the cascades' contact AO** (`ssao_enabled` 1, or the cascades' mode 2 in the resolve): the resolve
runs as today with `ssr_controls.x` 0 in its block, so it marches nothing and adds nothing, and the upsample draws over
its output. v2 doesn't take this path.

**Scene views.** The three passes are drawn per view, clipped to its half (`btbh_gpu_scene_render_fullscreen_views`),
with its own block, as the SSAO's half-size passes are. The trace takes its candidate pixels from its own half only; the
march keeps 0.16.1's margin and last step, and the line fade (24 render pixels) is applied to the hit as today. The
denoise and the upsample take only their own half's texels. A reflection can reach a render pixel or two nearer the line
than at full resolution (a pixel within the margin takes its neighbours' rays), always the view's own, and under v2's
divider (8 output pixels a side).

**The cost log** puts the three passes in the `ssr` step, so `ssr_ms` stays "the reflections' cost" for v2's parsers.
With the SSAO the resolve stays in `ssr` too, as today.

**The prewarm** makes, when the post has the flag and SSR: the three pipelines (and their view variants for
`_prewarm_views`) and the two half-size targets at the prewarm's render size. The lazy creation log names them, marked
as the prewarm's (`prewarm_covers` 1), if a frame makes them.

**Memory:** two half-size targets, 8 bytes a texel each: 2.3 MB at the Deck preset (480 x 300), 8.3 MB at 1080p, 14.7 MB
at a 2560 x 1440 render (4K High, 1440p), 33 MB at a native 4K render. The full-size `ssao_resolved_texture` (made with
the other targets, `scene.c:4988`) is no longer written in v2's setting; phase 1 keeps allocating it (29.5 MB at
2560 x 1440, 66 MB at native 4K), and phase 2 can skip it, which more than pays for the two.

**Devices:** an RGBA16F colour target that can be sampled and blended into is what the scene's colour already needs
(HBAO's resolve blends into it); gathers are core in SPIR-V and MSL. No new capability, no fallback.

### Zero values and identity

- The flag is a new bit. A present without it runs today's resolve and pipelines and draws the same image to the byte.
- With it and SSR off, nothing runs that didn't: the same bytes too.
- `production_ssao_resolve.frag`'s compiled SPIR-V and MSL stay today's; the three new files are wrappers of its source
  (`#define BTBH_SSR_PASS 1`, `2` or `3`, then the `#include`), as the distortion's composite variants are.

## Minimal example

```c
/* v2's High preset at 4K, as today, with the reflections traced at half size: */
post.ssr_intensity = mood_ssr;              /* 5 by day */
post.ssr_max_roughness = 0.35f;
post.ssr_max_distance = 24.0f;
post.ssr_thickness = 0.6f;
post.flags |= BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY | BTBH_GPU_SCENE_POST_SSR_FACING_HITS;
#if defined(BTBH_GPU_SCENE_HAS_SSR_HALF_RESOLUTION)
if (reflections_half) {                      /* the preset's or the player's choice */
    post.flags |= BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION;   /* in the post given to the prewarm too */
}
#endif
/* ... btbh_gpu_window_scene_present_instances_with_visibility(...) or present_views(...), as every frame */
```

## Implementation

### Phase 1

| File | Change |
| --- | --- |
| `include/btbh_gpu/btbh_gpu.h` | The flag and the macro |
| `shaders/gpu/production_ssao_resolve.frag.hlsl` | `#if BTBH_SSR_PASS` blocks. Pass 0 (no define) is today's text and compiles to today's bytes; passes 1-3 swap `main` for the trace's, the denoise's and the upsample's, and t5 becomes the half-size target for 2 and 3. The march is shared with today's function if the bytes allow it (checked by hash, as 0.18.0 did); otherwise the trace keeps a copy, as the experiment does |
| `production_ssr_trace.frag.hlsl`, `production_ssr_denoise.frag.hlsl`, `production_ssr_upsample.frag.hlsl` (new) | Two-line wrappers |
| `src/gpu/btbh_gpu_scene.c` | Below |
| `CMakeLists.txt` | The three shaders in the list v2, CHIMERA and Tyrian3D read, with the resolve's source as their dependency |
| `Tests/btbh_gpu_frame_bench.c` | The experiment's options (`+ssr`, `+floor`, `+glass`, `+wet`, `+smooth`, `+split`, the `native4k` and `1440p` presets) and one for the flag, so later releases can measure the reflections |

In `scene.c`:
- **Setup** (`btbh_gpu_scene_prepare_frame`, `:10956-10963`): `ssr_half_active` = the flag and `ssr_active`;
  `ssao_resolve_active` becomes `ambient_occlusion_active || (ssr_active && !ssr_half_active)`.
- **Resources:** the two half-size targets beside HBAO's (made again at a new render size, released with the runtime);
  the three pipelines beside the resolve's (`btbh_gpu_scene_ensure_ssao_resolve_pipeline`, `:2935`, called at
  `:12576-12582`), the upsample with `btbh_gpu_scene_hbao_over_blend`; three entries in the view pipelines' table
  (`:452-460`, `:10116-10127`).
- **The passes** at `:14203`: with `ssr_half_active`, the cost step `SSR`, the trace into the first target, the denoise
  into the second, the upsample over `radiance_cascades_post_input` (which stays the post input); one view or clipped
  views. With the SSAO as well, the resolve first with `ssr_controls[0]` 0 in its block and the views' blocks.
- **The prewarm** (`btbh_gpu_scene_prewarm_internal`, `:16543`): the flag makes the same resources.
- **Refusals:** a missing trace, denoise or upsample shader names its file.

### Size

| Part | Days |
| --- | --- |
| The header, the setup, the targets, the pipelines (one view and views), the passes, the prewarm | 1.5 |
| The shaders: the resolve's blocks with its bytes kept, the trace, denoise and upsample from the experiment | 1 |
| The upsample's cheaper weights (the plane depth as a linear function of the screen, fewer normal reads) | 0.5 |
| The SSAO and contact-AO path (the resolve without its march, the upsample over it) | 0.5 |
| Tests (below) and the frame bench's options | 1.5 |
| CHANGELOG, the header's text, an independent review and its fixes | 1 |
| **Total** | **about 6 days** |

### Phase 2, only if asked

| Item | Estimate |
| --- | --- |
| Skip `ssao_resolved_texture` when nothing writes it (29.5 MB at a 2560 x 1440 render) | 0.5 day |
| A temporal filter of the half-size reflections, if question 5's look needs more than the denoise | 2 days and 7.4 MB |
| A half-size depth (each block's nearest) for the march, if a later scene shows the trace bound by its reads | 1 day |
| A march through RFC 0016's depth pyramid, if it lands | 2 days |

## Cost

Today against phase 1 (half with the denoise), measured in the bench's dry scene, and v2's in-game figure scaled by the
bench's ratio (v2's today is 0.78 of the bench's at both 4K sizes; in the rain the share saved is smaller, so the ranges
take both scenes):

| Setting | Bench today | Bench, phase 1 (trace + denoise and upsample) | Saved, bench | v2 today (measured) | v2, phase 1 (estimate) |
| --- | --- | --- | --- | --- | --- |
| 4K High, one view | 0.877-0.902 | **0.498** (0.299 + 0.199) | -0.38 to -0.40 (43 %); rain -0.37 of 1.06 | 0.70 | **about 0.40-0.45: -0.25 to -0.30 ms, 3-4 % of the 8.2 ms frame** |
| 4K High, split at 67 % | 0.744-0.763 | **0.450** (0.273 + 0.177) | -0.29 to -0.31 (40 %) | 0.42 | about 0.25: -0.17 |
| Native 4K, one view | 1.895-1.937 | **1.023** (0.635 + 0.388) | -0.87 to -0.91 (47 %); matte walls and rain -0.89 of 2.25 | 1.49 | **about 0.80-0.90: -0.6 to -0.7 ms, 4-5 % of the 13.9 ms frame** |
| Native 4K, split | 1.684 | about 0.93 (half 0.897 + the denoise) | -0.75 (45 %) | not measured | |
| 1440p (High), one view | 0.821 | about 0.48 (half 0.459 + the denoise) | -0.34 (41 %) | not measured; the render is 4K High's | |
| Deck preset, one view | 0.155-0.162 | **0.116** (0.070 + 0.046) | -0.04 to -0.05 (25-28 %) | 0 (SSR off) | **+0.12-0.14 ms on this PC (dry, rain); about 0.6-1.4 ms on a Deck-class APU** (5-10 times) |
| Deck preset, split | 0.150 | about 0.10 (half 0.095 + the denoise) | -0.05 | 0 (SSR off) | |
| Memory | `ssao_resolved_texture` | + two half-size targets (14.7 MB at 2560 x 1440) | | | phase 2 frees 29.5 MB |
| Pipelines | 1 (+1 views) | + 3 (+3 views), made by the prewarm | | | |
| CPU | | three draws instead of one (one per view each) | | | under 0.01 ms |

- **The look's price** (the experiment's pictures): at 4K High the reflection term after a 6 x 6 output blur is within
  2.0-2.9 levels of today's on average without the denoise and 2.2-2.5 with it (2-7 % of the reflecting blocks off by
  more than 8 levels, 0.1-0.5 % by more than 16), with 94-104 % of its brightness kept; at the Deck preset (3 x 3
  blocks) 5-6 levels. `renderer-rfc0021-4k-high-rain.png` and
  `renderer-rfc0021-deck-rain.png` show today's, the proposal's and quarter's side by side.
- **Holes:** of the pixels today reflects strongly (more than 16 levels), 0.44 % take almost none at 4K High with the
  denoise (1.3 % without it, 2.4-2.7 % at quarter), 2.4 % at the Deck preset (4.3-4.7 % without it, 11 % at quarter).
- **FSR 3's shimmer** (a still camera, FSR 3's jitter only, frame to frame over the reflecting pixels; the matte-walls
  scene; `renderer-rfc0021-fsr3-shimmer.png`):

  | | Mean change (levels) | 99th percentile | Pixels changing by more than 8 |
  | --- | --- | --- | --- |
  | No SSR | 0.26 | 1.9 | 0.03 % |
  | Today | 0.50 | 3.0 | 0.13 % |
  | Half, four taps | 0.72 | 9.6 | 1.25 % |
  | **Half with the denoise (proposed)** | **0.46** | **5.3** | **0.55 %** |
  | Half, 4 x 4 upsample | 0.52 | 6.7 | 0.76 % |
  | Half, the traced pixel turning each frame | 0.85 | 11.8 | 1.69 % |
  | Quarter | 1.59 | 26.6 | 4.74 % |

  With the noisy walls the same order holds (today 0.16 %, half 1.70 %, with the denoise 0.96 %). Without jitter (SMAA,
  FXAA, FSR 1, the split) a still frame doesn't change at all, at any resolution.

## Risks

| Risk | What then |
| --- | --- |
| FSR 3's jitter still makes the half-size reflections sparkle more than today's (0.55 % of the reflecting pixels against 0.13 % on the bench) | v2's look at 4K High on a still frame and a slow pan over glass and wet streets (question 5); the temporal filter in phase 2 if it shows |
| Thin reflected objects (poles, railings, bullets in a puddle) break up | A quarter of the rays find them. Accept (question 10), or keep full resolution where it matters |
| A reflecting feature thinner than a block, next to a different surface, takes its neighbours' rays | The block traces any pixel of it that reflects, so it is never left out; its colour is the block's ray, its weight its own |
| Holes: a pixel no texel matches takes no reflection | 0.44 % of the strongly reflecting pixels at 4K High, 2.4 % at the Deck preset (question 8) |
| The upsample's cost in scenes that reflect more than the bench (it grew from 0.18 to 0.31 ms at 4K High with the rain) | The cheaper weights are in phase 1's estimate; v2's cost log decides |
| The resolve's bytes change with the `#if` blocks | The hash check against the release before; the trace then keeps a copy of the march |
| The upsample draws over the post input, which it must not read in that pass | It doesn't (the experiment binds the emission target in the scene colour's slot); a future pass that needs both takes the copy back |
| Metal: gathers on a `depth2d` and the blend | Unverified until the Mac session's `check.sh` builds the metallibs and runs the smoke |
| The flag bit is shared with another RFC landing first | Bits 4-7 are free on master and `release/0.19.1`; settled at merge |

## Compatibility

- **Versioning:** minor (pre-1.0: "additive -> minor or patch"), the release after 0.19.1.
  - New: a post flag bit and a macro. No struct changes size; no default changes.
  - Three new shader files; the resolve's compiled bytes are unchanged.
- **Be The Bullet Hell v2 (Rust, bindgen):** regenerate the bindings; set the flag where its presets want it
  (`v2/crates/v2-platform/src/light.rs:602-611` builds the flags), in the prewarm's post too; take the three shaders from
  `CMakeLists.txt`'s list into its shader folder.
- **Be The Bullet Hell (v1, Swift), CHIMERA (Rust), Tyrian3D (C):** nothing. They rebuild their shaders with the C core
  as every release; they never set the flag, so they never load the new files.

## Platforms and testing

- **Native:** the public header test (C11, C++17); `btbh_gpu_scene_order_test` gains the flag's value; the flags
  smoke's unknown post bit moves from bit 4 to bit 5 (`Tests/btbh_gpu_scene_flags_smoke.c:2818-2826`).
- **GPU smoke, Windows/Vulkan (new `btbh_gpu_scene_ssr_half_smoke`, in check):**
  - **Identity at zero.** The flags, prewarm, runs, lit-particle, views, distortion, cover and volumes smokes' images,
    byte for byte against the release before, in the four modes (plain, shared meshes, no runs, runs verified), two
    ways: no flag; the flag with SSR off. The resolve's SPIR-V and MSL hashes equal the release before's. Run verify 0
    mismatches.
  - **The upsample against a reference.** A lit test scene at 512 x 512, no anti-aliasing, no upscale: a glossy floor
    (roughness 0.05) reflecting a wall of soft 32-pixel stripes; a checker of glossy and rough squares (16 pixels, 0.05
    and 0.6) on part of the floor; a glossy line one pixel wide; a wall standing on the floor.
    - The reference is the same frame without the flag. The flag's reflection term (the frame minus the frame without
      SSR) must be within 4 levels of the reference's in 99 % of the reflecting pixels away from edges, and its sum
      within 5 % of it.
    - The gate: on the rough squares the reflection is exactly 0; on the glossy squares it is within 4 levels of the
      reference up to their edge pixel (no fringe the size of a block).
    - The one-pixel line reflects (each block it crosses traces it).
    - The contact: within 3 pixels of where the wall meets the floor, no floor pixel takes the wall's own colour.
  - **The split line.** Two views, a vertical line through pixel centres and a diagonal at 30 degrees; view 0 sees a red
    copy of the test scene, view 1 a blue one:
    - no pixel of view 0's half takes any blue in its reflection term, nor view 1's any red;
    - farther than 24 render pixels from the line, each half equals its own one-view render with the flag, within 1
      level;
    - nearer, the reflection stays within 4 levels of the full-resolution split's but for the 2 pixels at the margin.
  - **FSR 3's trails and shimmer.** At 4K High's sizes, a 60-frame still and a 60-frame pan over a wet street and glass:
    no NaN; on the still, the frame-to-frame change of the reflecting pixels within twice today's (the bench: 0.55 %
    over 8 levels against 0.13 %); trails checked by eye with `BTBH_DEBUG_MOTION_VECTORS=2`.
  - **Prewarm.** With the flag and SSR in the prewarm, the first frame makes nothing (the lazy creation log is empty);
    without the flag in the prewarm, the log names the three pipelines and the targets, `prewarm_covers` 1.
  - **Refusals:** a missing trace, denoise or upsample shader fails the frame (and the prewarm) naming the file.
  - **The SSAO path:** with `ssao_enabled` 1 and the flag, a frame where nothing reflects is the frame without SSR to
    the byte.
- **The cost:** the frame bench's options at 4K High, native 4K, 1440p and the Deck preset, one view and split, dry and
  in the rain, with and without the flag, under the machine's perf lock; then v2's cost log in its boss fight.
- **macOS/Metal:** the Mac session's `check.sh` builds the metallibs and runs the smoke.
- **Linux and the Deck:** through v2.
- **Games:** v2's day and rain stages, the flood and ice biomes, at 4K High and native 4K, one view and split, with
  `tools/pixel_ab.py` and by eye; CHIMERA 0 px different; Be The Bullet Hell's Swift suite.

## Alternatives

- **Skip surfaces with low reflectivity** (v2's other idea, `perf-2026-11-27.md:330`): with intensity 5 a dielectric's
  0.04 already weighs 0.2 at the camera's angles, so there is little to skip without losing the wet streets, and glass
  (0.12) is the cost. Not pursued.
- **Fewer march steps at full resolution** (16 instead of 24): cuts the march by up to a third but loses hits at the
  reach v2 uses (24 cells), on the far reflections that the top-down camera shows most. Not pursued.
- **The upsample folded into the HDR composite:** the reflections would be added after the transparent pass, through
  smoke and effects. Rejected.
- **Quarter, checkerboard, a wider upsample, a turning traced pixel:** measured or estimated above; rejected.

## Open questions for v2

Each has the renderer's recommendation; v2 answers per number.

1. **A post flag, half only.** `BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION` (bit 4), refused by older renderers, rather
   than a quality byte with quarter and checkerboard values. Recommended: the flag. Quarter saves 0.17-0.20 ms more at
   4K High (0.3 at native 4K) but is blocky at the Deck preset and shimmers three times as much under FSR 3;
   checkerboard saves half as much as half resolution.
2. **Where it's on.** Recommended: on for High whenever the output is 4K (Auto's 67 % render, about -0.25 to -0.30 ms;
   native, about -0.6 to -0.7), where a half-size texel is 3 output pixels at Auto and 4 at native and the camera shows
   77-115 render pixels a cell. Off by default at 1440p and below, where the render is the output and the softer
   reflections show most. A Graphics row for the player ("Reflections: off / half / full") needs nothing more from the
   renderer. Medium (85 %, FSR 3) as High.
3. **The Deck preset.** SSR is off there today. With this RFC it would cost about 0.12-0.14 ms on this PC (dry, rain),
   so about 0.6-1.4 ms on a Deck-class APU, against v2's 1.2-1.5 ms GPU frame on this PC; at its 480 x 300 trace the
   reflections are soft and 2.4 % of the strongly reflecting pixels lose theirs (`renderer-rfc0021-deck-rain.png`).
   Recommended: keep it off on the Deck; revisit with the Machine's or a Deck's own cost log, wet stages first (the
   flood, the rain), if the look asks for it.
4. **The split.** Each view traces and takes up its own half; nothing crosses the line, the fade by the line stays
   0.16.1's 24 render pixels, and a reflection reaches a render pixel or two nearer the line, under the divider
   (`renderer-rfc0021-split-line.png`). Recommended: the split follows the one-view setting.
5. **FSR 3's shimmer.** With the denoise, a still frame's half-size reflections change by more than 8 levels in 0.55 %
   of the reflecting pixels from one frame to the next, against 0.13 % today (1.25 % without the denoise); their mean
   change is today's. The bench's reflections are noisier than v2's (random roughness on its walls), so v2's look
   decides. Recommended: v2 looks at a still and a slow pan at 4K High over wet streets and glass; if it sparkles, the
   temporal filter (phase 2, about 2 days, 7.4 MB) follows.
6. **The traced pixel turning through the block each frame**, so FSR 3 could accumulate all four: measured, it adds
   flicker (1.69 % of the pixels over 8 levels against 1.25 % fixed) and barely changes the still picture.
   Recommended: no; the traced pixel stays fixed.
7. **FSR 3's reactive mask.** Recommended: nothing. Reflections have never been reactive, and marking every reflecting
   pixel would throw away FSR 3's history on all glass and wet streets.
8. **A pixel no texel matches** (all its texels on other surfaces) takes no reflection rather than its neighbours':
   0.44 % of the strongly reflecting pixels at 4K High, 2.4 % at the Deck preset. Recommended: accept (no bleeding
   across silhouettes).
9. **The cost log.** Recommended: the three passes in `ssr`, no new step, so `ssr_ms` keeps meaning "the reflections" in
   v2's `tools/gpu_cost.py`.
10. **Thin things in the reflection.** A reflected pole or railing one or two pixels wide is found by a quarter of the
    rays: it may break up, and shimmer under FSR 3. Recommended: accept; v2 looks at a street's lamp posts in a puddle.
11. **The order.** Recommended: the release after 0.19.1, as v2's handoff lists it, before MDI; about 6 days.

## Decisions (v2, 2026-11-28)

v2 took the recommendation on all 11 questions; the order after 0.19.1 is this RFC, then RFC 0016, then RFC 0011
phase 2.

1. **A post flag, half only:** `BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION`, refused by older renderers.
2. **Where it's on:** High and Medium whenever the output is 4K; off at 1440p and below. v2 adds a Graphics row
   "Reflections: Auto / Full / Half / Off", Auto being that rule; it needs nothing more from the renderer.
3. **The Deck preset:** off. Revisited with the Machine's cost log, wet stages first, if the look asks.
4. **The split:** follows the one-view setting.
5. **FSR 3's shimmer:** v2 judges it by eye: a still and a slow pan at 4K High over wet streets and glass, and the flood
   biome. If it sparkles, v2 asks for the phase 2 temporal filter.
6. **The traced pixel:** stays fixed in its block.
7. **FSR 3's reactive mask:** nothing reactive.
8. **A pixel no texel matches:** takes no reflection rather than bleeding across a silhouette.
9. **The cost log:** all three passes in `ssr`, so `ssr_ms` keeps its meaning.
10. **Thin things in the reflection:** accepted; v2 looks at lamp posts in puddles.
11. **The order:** the release after 0.19.1, about 6 days.

## Phase 1 as built (feature/0.20.0-half-res-ssr)

Built on `feature/0.20.0-half-res-ssr` from `release/0.19.1` (`20a5aec3`) for 0.20.0, not yet released. The flag, the
three passes, the prewarm, the cost step, the views and the refusals are as proposed; where the implementation departs
from the text above, and why:

1. **The depth test is a plane's on both sides.** The trace stores, for its texel, the view depth at which the
   camera's ray through the block's centre meets the traced pixel's plane (not the traced pixel's own depth), and a
   pixel compares it with its own plane at the same point. Coplanar surfaces then agree to the depth target's and the
   half floats' rounding whatever their slope, so the tolerance is 0.4 % of the depth plus 0.02 under a tent (nothing
   from twice that) instead of 1 % plus 0.02 under an exponential, and an exponential never reaches zero (item 4). A
   plane's reciprocal view depth is affine on the screen: one matrix-vector product a pixel and two multiply-adds a
   texel, the size table's "cheaper weights" (the experiment worked out four ray-plane meetings, each three
   matrix-vector products).
2. **The normal weight is a class weight, on block-averaged normals.** The text's `(flat(n_t) . flat(n_p))^8` compared
   each texel's block-averaged normal with the pixel's own. Measured on the frame bench once nothing bled (item 4), it
   left 10.5 % of the strongly reflecting pixels without a reflection at the Deck preset and 1.3 % at 4K High: a wall's
   flat normal keeps the heading its normal map gives it pixel by pixel, and `^8` parts headings 25 degrees apart. As
   built every block has a class, its averaged and snapped normal (`ssr_block_class`), and texels weigh by how far
   their classes' heights lie apart (`saturate((0.6 - |y_a - y_b|) / 0.3)`): the ground, walls and ceilings part where
   they meet (where their planes agree); two walls part by their planes, and where they meet, at a crease, by a loose
   heading term (item 13). The denoise weighs by class too.
3. **Who has which class.** A pixel takes its block's class (for its plane and its weights), but its own flat normal
   where that is of another class: at a wall's foot a block straddling it averages to the ground's class, and the wall's
   pixels in it would take the street's rays. The trace takes the first pixel of the block's class, else the first whose
   class the block's matches at all (item 13), so the ray the street's pixels take there is the street's. (The smoke's
   contact test fails without either: the wall's last 3 pixels above the street took the street's red in 280 of 1005
   columns' pixels.)
4. **No bleeding means a fade, not a cliff.** The experiment's weights had a `1e-6` floor, so a pixel that no texel
   matched took its neighbours' average at full strength: it bled, which decision 8 rules out. As built a texel that
   doesn't match weighs nothing, and the result is the weighted sum over `max(sum of the weights, 1/16)`: a sixteenth (a
   corner texel's least bilinear share) takes a texel whole, less fades it, none discards. Holes therefore count more
   than the experiment's (which counted the bled pixels as filled): 0.0-0.3 % of the strongly reflecting pixels on the
   smoke's street (wet paving, water, ice, glass), 1.8 % on the frame bench at 4K High and 7.6 % at the Deck preset
   (1.7 % and 6.9 % before the review's fixes, item 13), whose walls carry a normal map of random noise (each texel
   tilted at random) that flips pixels' classes. The experiment's design measured on the same frames: 1.0 % and 4.5 %.
5. **"Nothing traced" is the targets' clear.** a holds minus the depth, and 1 (the full-screen pass's clear) where the
   block traced nothing, so texels outside a target view's rect, which the scissor leaves cleared, read as untraced.
6. **The pixels within 3/8 of a render pixel of the line between views take no reflection.** Both views draw them (the
   band of 0.16.0) and the upsample blends, so each view's would add up. None lie there on a line along pixel edges
   (v2's split at the frame's middle); on a line through pixel centres one column does.
7. **The march is a copy** in the trace (`ssr_trace_ray`): sharing it with `screen_space_reflection` gave the resolve
   the same MSL but SPIR-V with its constants in another order (63 instructions renumbered). The resolve's text keeps its
   `main` and the occlusion's helpers under `#if BTBH_SSR_PASS == 0`, and the three passes sit at its end: three new
   files (the wrappers), no new include.
8. **The trace's candidates also pass the ray's gate** (not straight back to the camera, not grazing): a block whose
   first glossy pixel's ray is degenerate traces the next.
9. **The frame bench's split** runs SMAA medium (1), as v2's split does; the experiment set 2 (high). The reflections'
   times don't depend on it. Its dump (`BTBH_FRAME_BENCH_DUMP`) is built only in the build tree
   (`BTBH_FRAME_BENCH_INTERNAL`), so the bench still builds against an older release's header.
10. **The flags smoke's unknown post bit** moves to bit 5; the identity runs' third way is `BTBH_SMOKE_SSR_HALF=1` (the
    flag on every present with SSR off).
11. **The cost, measured** (the frame bench on this PC's RTX 3070 Ti, Vulkan, under the perf lock with no game running,
    01:06-01:12 on 2026-11-29; four windows interleaved over 40 rounds of 8 frames: no SSR, SSR with nothing glossy
    enough, today's, the flag; the `ssr` step of about 60 pass frames a window, medians with the 10th-90th percentiles;
    the frame's paired difference against no SSR):

    | Setting | `ssr` today | **`ssr` with the flag** | Saved | RFC 0021's estimate | Frame, today / flag minus no SSR |
    | --- | --- | --- | --- | --- | --- |
    | 4K High (2560 x 1440, FSR 3 to 3840 x 2160), one view | 0.885 (0.864-0.922) | **0.499** (0.483-0.512) | -0.386 (44 %) | 0.498 | +0.883 / +0.486 |
    | 4K High, split (FSR 1, SMAA medium) | 0.779 (0.758-0.825) | **0.469** (0.442-0.487) | -0.310 (40 %) | 0.450 | +0.780 / +0.448 |
    | Native 4K (3840 x 2160, FSR 3 at scale 1), one view | 1.938 (1.853-2.009) | **1.025** (0.966-1.061) | -0.913 (47 %) | 1.023 | +1.916 / +0.992 |
    | Native 4K, split (SMAA medium) | 1.722 (1.613-1.821) | **0.963** (0.912-0.987) | -0.759 (44 %) | about 0.93 | +1.741 / +0.955 |
    | 1440p (2560 x 1440, SMAA medium), one view | 0.811 (0.784-0.856) | **0.481** (0.464-0.506) | -0.330 (41 %) | about 0.48 | +0.802 / +0.487 |
    | 1440p, split | 0.771 (0.750-0.810) | **0.463** (0.445-0.486) | -0.308 (40 %) | about 0.45 | +0.790 / +0.458 |
    | Deck preset (960 x 600, FSR 1 to 1280 x 800), one view | 0.157 (0.147-0.174) | **0.117** (0.107-0.135) | -0.040 (25 %) | 0.116 | +0.168 / +0.120 |
    | Deck preset, split | 0.153 (0.139-0.169) | **0.114** (0.100-0.131) | -0.039 (25 %) | about 0.10 | +0.164 / +0.117 |
    | 4K High, rain | 1.056 (1.039-1.072) | **0.703** (0.669-0.734) | -0.353 (33 %) | 0.685 | +1.049 / +0.687 |
    | 4K High split, rain | 0.916 (0.895-0.941) | **0.617** (0.605-0.639) | -0.299 (33 %) | about 0.61 | +0.923 / +0.615 |
    | Deck preset, rain | 0.211 (0.199-0.217) | **0.146** (0.130-0.169) | -0.065 (31 %) | about 0.14 | +0.216 / +0.153 |
    | 4K High, matte walls in the rain | 1.029 (1.011-1.073) | **0.649** (0.636-0.682) | -0.380 (37 %) | about 0.69 | +1.019 / +0.623 |
    | Native 4K, matte walls in the rain | 2.380 (2.199-2.485) | **1.367** (1.330-1.407) | -1.013 (43 %) | about 1.36 | +2.407 / +1.352 |

    The phase 1 estimate holds: 0.50 ms against 0.89 at 4K High (44 % off), 1.03 against 1.94 at native 4K (47 %), a
    quarter off at the Deck preset, a third in the rain. The frame moves by as much as the step. v2's own 0.70 ms at 4K
    High would come to about 0.39-0.47 (the bench's dry and rain ratios).
12. **The look and FSR 3's shimmer** (the frame bench's 4K High, its matte walls in the rain, still camera, the last two
    of 40 frames): the reflection term after a 6 x 6 blur is within 2.7 levels of today's on average (4.8 % of the blocks
    off by more than 8, 0.2 % by more than 16), 98 % of its brightness; frame to frame over the reflecting pixels:

    | | Mean change (levels) | 99th percentile | Over 8 levels |
    | --- | --- | --- | --- |
    | No SSR | 0.27 | 2.0 | 0.03 % |
    | Today | 0.53 | 3.2 | 0.18 % |
    | **The flag** | **0.56** | **7.0** | **0.83 %** |

    With the noisy walls: today 0.22 %, the flag 1.30 %. One pair of frames is a noisy measure: in a second run with
    the experiment's design beside it (its weights' floor, no classes) the flag gave 0.95 % and the experiment's design
    1.02 % (today 0.28 %). The smoke's street over 10 pairs: no SSR 0.02 %, today 0.05 %, the flag 0.15 % (mean change
    0.19 both). v2 judges it by eye (decision 5).
13. **Review fixes** (the independent review of `2148a8a0..ac2ab1c0`: nothing high or medium; these are its low and nit
    findings, fixed in later commits):
    - **The trace takes no pixel whose class the block's doesn't match at all** (`ssr_class_weight` 0), as the
      upsample's own-class test: such a texel is filed under the block's class, which only another surface could use.
      Rough paving at a glass storefront's foot averaged to the ground's class, traced its one glass pixel, and a glossy
      puddle a block away took what the glass reflected. The smoke's storefront case (a rough strip 0.02-0.32 units deep
      at the foot of the glossy red wall, the glossy blue floor beyond): the floor's first 4 pixels past the strip
      (1,080) take none of the blue; with the old rule 149 took more than 3 levels of it (up to 14).
    - **Two walls part at a building's corner** by a loose heading term, `saturate((dot(a.xz, b.xz) - 0.26) / 0.24)` for
      two walls' classes (1 within 60 degrees, 0 from 75): their planes meet along the crease, so the depth weight alone
      let a pixel or two take the other face's reflection. A normal map's wobble doesn't trip it between blocks (their
      classes are averages, snapped), though a pixel's own heading against its block's can trip on a strong normal map
      (the pixel then takes its own flat normal and no texel); and a 2 x 2 block straddling the corner itself averages
      to a heading between the faces, which matches both, so the second face may take the first face's reflection in a
      column a pixel wide, about half the time (a fix costs the four normal reads that the class-read item below
      measured; Known). The smoke's wall-foot and street checks are unchanged. The review's 45-60 degrees parted more of
      the frame bench's walls, whose normal map is random noise (holes below). Creases under 60 degrees, and a ramp
      against the street, still aren't parted (Known); no smoke case has a crease.
    - **Orthographic views weigh by the distance from the near plane.** `view_depth` (1 / |w|) is 1 everywhere under an
      orthographic projection, so every depth weight was 1 and a glossy car roof would take the street's texels. When
      `inverse_view_projection`'s last row is (0, 0, 0, w), the passes take the depth-buffer value times the depth range
      (the length of the inverse's z column), which is affine on the screen as a plane's reciprocal view depth is under a
      perspective, so the plane depths keep their one product a pixel. Chosen over refusing the flag (a top-down camera,
      as an RTS's may be, would lose the cheaper reflections for no reason: the full-resolution ones' thickness test is
      no better there) and over documenting it as perspective-only (it would bleed). The march's thickness test still
      assumes a perspective, as the full-resolution reflections' does (Known). The smoke's orthographic case (the
      reference scene with a wall banded by height under an orthographic camera looking down more steeply; the floor
      seen past the 0.8 units high box's top reflects the wall 1.6 units lower than the top does, two and a half of
      the bands' periods): the floor by the box 1.92 levels off the reference against 2.05 elsewhere; with view depths
      5.53 against 2.09.
    - **The half-size targets are read through a point sampler** (slot 5, a nearest, clamped sampler made with the
      targets), so a texel is read at its centre exactly whatever a GPU's sub-texel rounding: no neighbour's depth, and
      no "nothing traced" mark, mixes in. Not `Load`: the passes keep the resolve's seven sampled slots, which SDL GPU
      binds as texture-sampler pairs on every backend. The stored depth is clamped to 1e-4-6e4 (a traced mark, and
      within the half floats' range near a plane's horizon; a glossy surface farther than 6e4 render units then matches
      no texel and takes no reflection, Known), and a texel counts as traced only where `a` is a finite negative, tested
      on its bits (`ssr_traced`: `asuint(a) - 0x80000001 < 0x7f7fffff`), so a NaN or an infinity reads as untraced
      whatever a backend's fast math assumes (Metal's may fold the float test `!(a < 0)` to `a >= 0`); the denoise
      writes an untraced texel as the clear.
    - **Class reads by the line between views: documented, not clamped.** The review's fix (a block within 1.5 render
      pixels of the line averaging only its own-side, non-background pixels, `2c9eecc7`) cost the passes about 0.03 ms
      at 4K High (6 %) in frames of one view too, though none of their pixels took it: with it they took 0.513 ms,
      without it 0.490, the first build 0.475 (one view, one run). A one-read pick of the block's pixel farthest into
      the view's half (`f939e799`, `893e1a8e`) and a branch on the view plane's uniforms around it (0.512 against the
      plain read's 0.489) didn't take the cost back: the code's presence costs, presumably in registers, not its
      running. So the class is the first build's one bilinear read again (`4a50d4c6`), and the header and Known say
      that a block's class may take in the other view's normals by the line: holes or odd weights in a column a pixel
      or two wide, inside 0.16.1's fade, none on a split along pixel edges (v2's, down the middle). Colour and depth
      reads never cross it. A shader of the views' own (their clipped pipelines are apart already) could clamp it at no
      cost to one view. The background's and a target view's cleared outside's normals count in a block they share, as
      before.
    - **The half-size targets are kept** when frames run without the flag, as the HBAO's targets and the volumes' grids
      are: a prewarm's work, or a player's switch back in a settings menu, then costs no hitch. The header and the
      runtime's comment say so.
    - Nits: the cost steps' comments in `btbh_gpu_internal.h` name the three passes; the smoke's accessor takes NULL
      out-parameters; the header's wordings (the pixels both views draw lie within 1/4 of a render pixel, the 1/8 more
      is the rasterizer's margin; SSR's controls can't be below 0); `tools/check.sh`'s `SKIP_GPU_TESTS=1` list names
      the HDR, distortion, cover, volumes and SSR half smokes.

    Measured again on the final passes (`4a50d4c6`; 06:04:37-06:09:52 on 2026-11-29, under the perf lock; before each
    run the GPU idle, no game and no other agent's build or test running (two checks 10 s apart); the CPU partly busy
    with another project's background jobs, so only GPU times count; five windows interleaved over 40 rounds of 8
    frames: no SSR, today's, the flag, and the flag with `2c9eecc7`'s and `ac2ab1c0`'s passes; the `ssr` step's medians
    with the 10th-90th percentiles):

    | Setting | `ssr` today | The flag, first build (`ac2ab1c0`) | **The flag, with the fixes** | Saved | Frame, today / flag minus no SSR |
    | --- | --- | --- | --- | --- | --- |
    | 4K High, one view | 0.877 (0.846-0.910) | 0.476 (0.454-0.508) | **0.478** (0.459-0.504) | -0.399 (45 %) | +0.883 / +0.476 |
    | 4K High, split | 0.754 (0.743-0.785) | 0.453 (0.446-0.462) | **0.463** (0.451-0.475) | -0.291 (39 %) | +0.758 / +0.460 |
    | Deck preset, one view | 0.167 (0.158-0.175) | 0.120 (0.108-0.131) | **0.121** (0.113-0.129) | -0.046 (28 %) | +0.164 / +0.126 |
    | Deck preset, split | 0.160 (0.150-0.168) | 0.116 (0.107-0.126) | **0.115** (0.109-0.126) | -0.045 (28 %) | +0.156 / +0.112 |

    The fixes now cost nothing measurable (`2c9eecc7`'s passes in the same run: 0.514, 0.499, 0.128 and 0.125; with
    each of its fixes switched off at 4K High, one view: the view handling -0.029 ms, the heading term -0.009, the
    orthographic depth -0.007, all of them -0.036). The other settings of item 11 weren't measured again. Earlier
    measuring blocks (04:20 to 05:44) overlapped other agents' builds and tests and were dropped. Holes on the frame
    bench (its rain with matte walls, the strongly reflecting pixels that take nothing): 6.93 % at the Deck preset and
    1.69 % at 4K High in the first build, **7.58 % and 1.79 %** with the fixes (with the review's 45-60 degrees 7.85 %
    and 1.99 %, with no heading term 7.16 % and 1.70 %: the trace's class rule takes about 0.25 % at the Deck preset
    and the heading term 0.4 %); the bench is one view, which the class read by the line doesn't enter.
14. **The cost log's split frames get an `ssr` group** (0.21.0, `feature/0.21.0-small`, asked for by v2 after 0.20.0).
    Decision 9 put the three passes in the pass frames' `ssr` step, but the split frames (`split=1`, the lines v2's
    `tools/gpu_cost.py` reads per group) have no steps: one piece took everything from the occlusion to the reflections
    as `ssao_ms`, so half-resolution SSR's passes against the full-resolution resolve couldn't be read there. The
    grouping is the same in one view and with two views (the screen passes draw every view in one pass); the
    difference was only split frames against pass frames.
    - **Now** a split frame cuts its `ssao` piece where a pass frame's `ao` step ends, and times the reflections as
      `ssr_ms` (`BTBH_GPU_COST_GROUP_SSR`, after the prepass's group): exactly the pass frames' `ssr` step, so `ssr_ms`
      keeps the meaning decision 9 gave it, on both lines. With SSR at full resolution that is the SSAO's resolve (which
      also lays the occlusion when the SSAO runs); with the flag the trace, the filter (0.20.0's denoise until 0.22.0) and the upsample, with the
      resolve before them where the SSAO runs it. So `ssr_ms` with the flag less `ssr_ms` without is the reflections'
      change either way. Printed only on frames that drew reflections, as the volumes' and the prepass's groups are.
    - **What `ssao_ms` holds in split frames changes** on frames with SSR: the occlusion's passes alone (the HBAO, or
      the SSAO and its denoise; the SSAO's resolve only with SSR off), where 0.20.0's held the reflections too; with
      SSR and no occlusion it is 0, as on a frame with neither. Frames without SSR print what they printed before.
      0.20.0's `ssao_ms` is the new `ssao_ms + ssr_ms` (`frame_bench_summary.py --group ssao+ssr`).
    - **The pass frames** cut the same pieces as before (the `ao` step's end is now a group's split instead of a
      step's), so their lines and steps are unchanged. A split frame with both the occlusion and the reflections is cut
      once more where the occlusion didn't already have its own piece, so its `gpu_ms` (the sum of its pieces) carries
      one more submission floor (about 0.07 ms here), as the prepass's piece does; KEEP_HBAO's contact HBAO, laid
      before the cascades, always had its own piece, and there only the resolve's piece moves from `ssao` to `ssr`.
      Without the cost log the splits do nothing: no frame changes.
    - **The test:** `btbh_gpu_scene_prepass_smoke`'s cost-log run (`btbh_gpu_scene_prepass_smoke_cost_log`) presents
      phases with the SSAO and SSR at full and half resolution, in one view and two; with the contact HBAO and SSR at
      full and half resolution; with KEEP_HBAO's contact HBAO under the additive cascades and SSR; and with the HBAO and
      no SSR: every split line with SSR has `ssr_ms` and `ssao_ms` above 0, every one without SSR no `ssr_ms`.

## Phase 2: temporal filter (accepted, built for 0.22.0)

v2's test of the 0.20.0 candidate found red and gold blocks sparkling in wet ground under the kaiju's effects (decision
5), so it keeps Full and asks for the temporal filter. Phase 2 is [0021-phase2.md](0021-phase2.md): its measurements
(the cause, the candidates, the cost, why v2's scenes save 17 % where the bench saves 45 %), the proposal, v2's
decisions (accepted on 2026-11-29, for 0.22.0) and "Phase 2 as built" (`feature/0.22.0-ssr-temporal`).
