# RFC 0022: A lean scene shader tier for phones and Low

- **Status:** Phase 1 implemented in v0.24.0 (2026-11-30): (f) with one target is Be The Bullet Hell v2's phone Low.
  Phase 2, the lean look, implemented in v0.25.0 (2026-12-01; "Phase 2 (0.25.0)", at the end): Round 6's step 5 with
  Round 7's baked surface detail, the paving's grid broken by block, `spot_occluder_ambient_share`; v2's phone passed
  the compile gate (`_lean_spot` 132 ms, `_lean_unshadowed` 114 ms).
  Accepted (2026-11-30): v2 answered all 17 questions ("Decisions (v2, 2026-11-30)" at the end). Round 5 ran on
  diag `f5d0b855` ("Round 5 results"). Both options meet the 33 ms frame with the phone post:
  - (f) with one target, the kaiju's own map alone: 28-29 ms;
  - B, the unshadowed file with a kaiju blob: 29-30 ms.

  **Picked (v2, 2026-11-30): (f) with one target,** phone Low's default. The owner asked v2 to settle the open
  questions, and no other pick came. It keeps the kaiju's crisp own shadow, which matters for readability. All three
  files ship (`_lean`, `_lean_unshadowed`, `_lean_spot`), so v2 can switch per device class later (decision 18). A,
  with the buildings' shadows, stays the fallback only.

  Drafted on `rfc/0022-lean-tier`, from master `49f57a09` (v0.22.0 plus docs). For 0.24.0, after 0.23.0 (the PCF
  tent opt-in; the fast hash was parked). Built on `feature/0.24.0-lean-tier` ("Phase 1 as built", at the end).
- **Requested by:** Be The Bullet Hell v2, on Android. On the Xiaomi 12X (Adreno 650) v2's Low preset draws its main
  pass in 277-283 ms with 0.22.0, and 165 ms with 0.23.0's PCF tent. The owner's decision, relayed by v2 from the Mac
  session: "We can also reduce the number of shaders; playability matters more than beauty." On phones the owner
  accepts a much leaner look for frame rate. The target is the leanest set that keeps the game readable: enemy
  salience, attack telegraphs and the kaiju. Visual parity is not a goal.
  - **One hard requirement** comes from the owner's look check of `pcf_lean_noibl` (frame 240). Losing the paving
    pattern and the ground grain is fine. But that cut also lost the kaiju's shadow on the ground, while the buildings
    kept theirs. **The lean set must keep body shadows:** the kaiju's (its spot shadow) and the enemies' ground
    shadows.
- **Affects:**
  - Be The Bullet Hell v2 adopts it (opt-in, per frame).
  - Be The Bullet Hell (v1, Swift), CHIMERA and Tyrian3D change nothing.
  - A frame without the new bit is byte for byte 0.23.0's. No existing shader file changes a byte.
  - Three new shader files join the list in `CMakeLists.txt`. Every host that reads that
    list builds them, and only a host that sets the bit loads them.
- **Issue:** none; v2 answers through its session.
- **Depends on:**
  - **0.23.0's PCF tent** (`feature/0.23.0-shadow-pcf`, `BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF`). The lean tier reads
    the sun through the same comparison taps.
  - **The fast hash** (`feature/0.23.0-fast-hash`, parked: not in 0.23.0). It doesn't matter to the lean tier: no
    surface noise is left in it.
  - It must be ordered with RFC 0011 phase 2 (MDI) and the rest of v2's list. The coordinator's plan puts this RFC
    first.
- **Sources:**
  - **The Adreno diagnostic** (`diag/adreno-main-pass`, tip `caa2b991`, worktree `btbh-renderer-wt-adreno`; not for
    release). Its report is `renderer-adreno-diag.md` in the renderer sessions' notes folder. Every phone number here
    comes from its four rounds or from 0.23.0's phone guard, and is relayed through `renderer-coordinator-status.md`.
    Nothing was measured again for this RFC.
  - **The phone runs:** Xiaomi 12X (2112123AG), Android 13, Adreno 650, Qualcomm Vulkan driver 512.502 (2021-10-04).
    v2's bench at Low, stage 2, a 1608 x 724 render (2400 x 1080 at 0.67, FSR 1), `BTBH_GPU_COST` medians of
    `main_ms`.
  - **The Mac's render-scale run** (relayed by the coordinator on 2026-11-30) used v2 main `6741d016`, which already
    has world detail off on phones, with the round-4 diagnostic renderer and the same bench. Low renders 665 lines
    there (about 0.62 of 1080). It gives main, post and frame ms ("Expected phone cost"). Its Low and round 3's Low
    differ (render size, world detail), so this RFC keeps them in separate tables.
  - **Registers:** Qualcomm's compiler output, from the Mac session through GLES (ir3-disasm) and from the Vulkan
    pipeline cache (`vkGetPipelineCacheData`); Turnip (Mesa ir3 on drm-shim) where marked. Turnip is indicative only.
  - **v2:** main at the tip read on 2026-11-30, read only; paths under `v2/crates/`.
  - **Line references:** this branch's base, master `49f57a09`. Short names: `scene.c` for
    `src/gpu/btbh_gpu_scene.c`, `btbh_gpu.h` for `include/btbh_gpu/btbh_gpu.h`, `model.frag` for
    `shaders/gpu/production_model.frag.hlsl`.
  - **Labels:** "measured" means a phone number. "Estimate" means not measured. In the readability table, "sure"
    means read in v2's code, and "inferred" means concluded from it without running it.

## Summary

- **The cause.** The main pass costs per pixel, in the size of one fragment shader. On Qualcomm's compiler the full
  scene shader holds up to 48 registers, the a6xx maximum. 0.23.0's PCF tent takes that to 36-40, and the main pass to
  165 ms. A compile-time cut of the same shader with the PBR core and the sun's PCF shadow alone (`pcf_lean_noibl`)
  draws the same bench in 42 ms (round 3; 38-39 at v2's current phone Low). Its relatives draw it in 60 ms with the
  image-based ambient (`pcf_lean`) and 18 ms with nothing but albedo (`flat`). The shadowless `lean` cut holds 23
  registers on Qualcomm; Round 5's lean cuts hold 15-20.
- **Why compile-time.** SDL 3.4.2's GPU API has no specialization constants, so each tier is a shader file of its own,
  built from `model.frag` with defines. Uniform branches don't remove code from the register count. Qualcomm's Adreno
  shader guide says that an uber-shader's static branches "often increase GPR count". The diagnostic shows it on the
  phone: code that never runs at Low (the fill's tent, the soft filter, the particle read) still costs 7 ms in a small
  shader (67 against 60).
- **The proposal.**
  - A frame-level opt-in, `BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS` (post flags bit 5), and
    `BTBH_GPU_SCENE_HAS_LEAN_SCENE_SHADERS`.
  - With it, every batch that would draw with a `production_model*.frag` lit shader draws with a new lean file. **The
    files are three, with (f) with one target picked** ("Variants"):
    - `production_model_lean.frag`: the sun's shadow through PCF (A, the fallback; any lean frame with the sun on);
    - `production_model_lean_unshadowed.frag`: no shadow map at all (B);
    - with (f) only, `production_model_lean_spot.frag`: the kaiju's own map through PCF, the sun's lookup compiled
      out, one colour target.
  - The lean shader keeps everything readability needs: the material core, emission, the unlit modes, the alpha
    cut-off, the dig mask, the rim surface (ranks, boss tells, hit flashes), the wreck's shatter, dissolve, soft
    particles, the sun and the fill, and the body shadows (below).
  - It compiles out the rest: world and surface detail, rain and wetness, clouds, cover, water's waves, refraction,
    the street lamps and point lights, the spot *light*, the fill's and the omni shadow, the soft filter, and the
    sky's image-based ambient. Ambient becomes a 4-coefficient SH term read from the existing uniform block.
  - A batch that asks for something the lean tier lacks **degrades**: it draws without it. It never falls back to the
    full shader, which would bring its 1.9-2.4 s compiles and its 36-40 registers back onto the screen.
- **Body shadows (the owner's requirement).**
  - **Enemies:** at Low, enemy bodies cast no sun shadow, by v2's own rule. Their ground shadow is a soft disc,
    drawn by the fast unlit shader, which this RFC doesn't touch. So the discs are in every lean frame.
  - **The kaiju:** `pcf_lean_noibl` lost its shadow because the kaiju casts only into its own map, and that cut drops
    the spot. Options, with costs:
    - **(c) Into the sun's map** (v2's `ShadowMode::Off`): the shape along the sun, coarser, at **no shader cost**. It
      can be checked on the phone today with `BTBH_KAIJU_SHADOW=off` and the existing `pcf_lean_noibl` build.
    - **(b) The spot through PCF** in the lean file: today's crisp shadow, at an estimated +4-10 ms (+8 measured on the
      full shader). It needs no 16th sampler: the lean files bind 8, and the full omni shader is untouched.
    - **(f) The own map alone,** with the sun's shadow off: (b)'s crisp kaiju shadow without the buildings' shadows,
      on the way to 30 fps.
    - **(a) The 9-gather tent:** the same picture as (b) within 1/255, at about twice its cost on the full shader.
      Not recommended.
    - **(d) A blob, or (e) a projected shadow:** the only kaiju shadow the unshadowed file can have.
  - **Decided (v2, Questions 4 and 5):** the target is about 30 fps. The shipping option is (f) if Round 5 puts its
    frame at 33 ms or less with the phone post, else B if that one gets there. With the sun's shadow on (A, the
    fallback), the kaiju takes (c), and (b) only if the owner wants it crisp. The Mac shows the owner (c) first,
    through the no-build check.
  - **Round 5 (measured, with the phone post):** both make it. (f) with one target draws a 28-29 ms frame and B a
    29-30 ms one; A with (c) draws 43-44. v2 recommends (f) with one target, pending the owner's pick.
- **Expected cost on the phone** (before Round 5). These are measured by the Mac at v2's current phone Low (665
  lines, world detail off), with today's post:
  - `pcf_lean_noibl`: main 38-39 ms, frame 51-52 (about 20 fps);
  - `pcf` (0.23.0's shader): main 144-145, frame 158;
  - `flat`: main 12, frame 28.
  - The lean candidate with (c) is estimated at main 38-43 and frame 51-56. With (b) on, main is about 42-53.
  - **About 12 ms of the main pass doesn't depend on resolution:** 1.2M triangles in about 1,380 draws.
  - **Post is about 10 ms and nearly fixed:** still 6 at a quarter scale.
  - A lean pipeline compiles in about 0.08 s on the phone, against 1.9-2.4 s.
- **30 fps.** At Low, today's frame floor is `flat`'s 28 ms, which leaves about 5 ms of shading under 33. So about
  30 fps needs a cheaper post (estimated 10 → 3-5 ms, mostly without renderer work) **and** lean shading well under
  `pcf_lean_noibl`'s 26 ms above `flat`. That points to the kaiju's own map alone, without the sun's ((f), estimated
  main 22-34), or the unshadowed file with blobs (estimated 18-26). Both keep the body shadows and give up the
  buildings'. v2 decided: (f) if it reaches a frame of 33 ms or less with the phone post in Round 5, else B.
- **A cheaper post for phones** has its own section. At Low, FSR 1's EASU and RCAS run at the 2400 x 1080 output, and
  the rest runs at the render size. v2's `BTBH_GPU_SCENE_UPSCALE_LINEAR` drops the output-size passes, and AA off
  drops FXAA. v2 takes both at phone Low now (decision 14). A fused post pass is renderer work for later.
- **Round 5 is done.** The tier then takes about 8-9.5 days with (f) with one target, or about 7.5-8 with B.

## Need

What the player should see on a phone: the same fight, readable, at a playable frame rate.

- **Today a phone fight is a slideshow.**
  - 0.22.0's main pass alone is 277-283 ms at Low. Post (about 9-10), transparent (3) and the shadow maps (1.7) come
    on top: about 3.4 fps.
  - 0.23.0's PCF tent, which v2 will set on every preset, takes the main pass to 165 ms: about 5.6 fps.
  - v2 already turned world detail off at Low on phones (`v2-game/src/graphics.rs:629-638`), and its Low now renders
    665 lines. There the Mac measured `pcf` at 144-145 ms of main pass and a 158 ms frame: about 6.3 fps.
- **The fixed part is small for today's shader.** The first phone report's two numbers (0.21.0: 284 ms at 1.16 Mpix,
  86 ms at 0.16 Mpix) give about 54 ms + 198 ms a Mpix. So a lower render scale alone can't save today's shader. It is
  the shader. For the lean shaders the picture turns: the Mac's run puts 12 ms of geometry and 10 ms of post under
  every frame (Item 6).
- **What must survive** is listed under "What carries readability in v2" below. All of it is either cheap shading
  that the lean tier keeps, or drawn by shaders the lean tier doesn't touch. The body shadows (the kaiju's and the
  enemies') are a hard requirement of the owner's.

## The measurements (the diagnostic, not re-measured)

### The bench, and the drift between rounds

Each round re-took its own baseline. The baselines moved: unset 250 (round 1), 248 (round 2), 283/284 (round 3),
277 (round 4, the same at the end). The rounds ran on the same stage and preset. The likely causes are the phone's
thermal state and the stage's time of day (the sun's tent takes 4 taps by day and 9 at night), but neither was
established. So **numbers within a round compare cleanly. Numbers across rounds carry about ±13 %.** Below, each
number names its round.

### Where the time went

The main fragment shader, `production_model_2d_shadows.frag`, is the one every lit batch of v2 draws with at Low and
High. Its cover sibling takes covered batches and still ice. (Sun shadow always on, `v2-platform/src/light.rs:351`; the
kaiju's spot never omni; cascades off at every preset, `v2-game/src/graphics.rs:368`.)

| Variant (what is compiled out) | Round | `main_ms` | SPIR-V instructions |
| --- | --- | --- | --- |
| unset (0.22.0) | 3 / 4 | 283 / 277 | 13,609 |
| 0.23.0 TENT, no opt-in (`b0e1a114`, `SHADOW_PCF=0`) | guard | 178 | the `pcf_runtime` shape (72,480 words) |
| 0.23.0 TENT_PCF (`SHADOW_PCF=1`) | guard | 165 | same file |
| `pcf` (the sun's tent as comparison taps) | 3 / 4 | 172 / 165 | 13,134 |
| `pcf_nosurface` | 3 | 91 | 5,939 |
| `pcf_nosurface_nolights` | 3 | 83 | 5,609 |
| `pcf_nosurface_nolights_nospot` | 3 | 67 | 4,618 |
| `pcf_lean` (+ no fill, soft filter, particle read, search array) | 3 | 60 | 2,205 |
| **`pcf_lean_noibl`** (+ flat ambient instead of SH and sky) | 3 | **42** | 1,933 |
| `lean` (no shadow at all, IBL kept) | 1 | 28 | 1,593 |
| `flat` (albedo times vertex colour) | 1 | 18 | 180 |

### The parts, priced

Each part is measured as a cut from a shader that has the others. The cuts don't add up: removing one part relieves
the same register limit that removing another does.

| Part | Cut from | Saves (ms) | Round |
| --- | --- | --- | --- |
| World detail (single and table) | `pcf` 165 | 22 | 4 |
| Procedural surface detail (paving, glass panes, lit windows, lenses, facade weather) | `pcf` | 12 | 4 |
| Surface variants (glitter, water, dissolve, shatter, rim, glints, pixel water, ice: 14 of the 19 loops are water's) | `pcf` | 12 | 4 |
| Rain and wetness | `pcf` | 6 | 4 |
| Cloud shadows | `pcf` | 6 | 4 |
| Refraction | `pcf` | 3 | 4 |
| Cover | `pcf` | 0 (the stage has none; not measured on a covered one) | 4 |
| All of the surface code at once | `pcf` 172 | 81 | 3 |
| The spot shadow and the occluder share | `pcf` 172 | 16-17 (`pcf_nospot` 155; 16 in the coordinator's split of `pcf`) | 3 |
| The spot shadow through PCF instead of its tent | `pcf` 165 | 8 (`pcf_spot`) | 4 |
| Street lamps and point lights | `pcf` 172 / `pcf_nosurface` 91 | 6 / 8 (7 in the coordinator's split) | 3 |
| Code that never runs at Low (fill tent, soft filter, particle read, the search array) | 67 | 7 | 3 |
| The image-based ambient (SH irradiance, the procedural sky, the SH reflection) | `pcf_lean` 60 | 18 | 3 |
| The sun's PCF shadow, inside a small shader | `lean` 28 vs `pcf_lean` 60 | about 28-32 (across rounds 1 and 3) | 1, 3 |
| Six outputs against one (Low binds one) | unset 250 / `pcf` 158 | 82 / 5 | 1, 2 |

What the parts are, from Qualcomm's compiler (the Mac, GLES):
- About a fifth of the full shader is `btbh_detail_hash` (`production_surface.hlsli:68`).
- Its 32-bit integer multiplies cost 3 instructions each, and `pcf` has about 580 of them, all in the surface code.
- That is why the surface parts all cost and why 0.23.0's fast hash helps several at once. The lean tier removes the
  surface code entirely, so the hash question doesn't reach it.

### Registers and compile time

| Shader | Qualcomm, highest register | Turnip registers / waves |
| --- | --- | --- |
| unset (0.22.0) | 48 (the maximum; no spills) | 32 / 4 |
| `pcf` | 35 (GLES) / 40 (Vulkan) | 16 / 8 |
| `pcf_runtime` (0.23.0's shape) | 48 (GLES) / 37 (Vulkan) | 32 / 4 |
| 0.23.0 `b0e1a114` | 36 (cover 38) | |
| `noshadow` | 33 | 9 / 14 |
| `pcf_nosurface_nolights_nospot` | | 12 / 10 |
| `lean` | 23 | 9 / 14 |

- **Codegen luck.** On Qualcomm's Vulkan compiler, the run-time shape of 0.23.0's TENT is about 100 ms faster than
  0.22.0's, with the same tent visibly running (`pcf_runtime_off_mark` 182 against `mark` 291). GLES shows the same
  code, so this is the driver's register allocation, and it is fragile. This is one more reason the lean tier must not
  move a byte of the full files.
- **Pipeline compile on the phone:** 1.9 s for the full shader and 2.4 s for its cover variant (0.23.0's guard), and
  about 0.08 s for a lean pipeline (the Mac's timings, relayed). The figures are per pipeline as the Mac timed them.
  Whether the driver reuses one fragment shader's compile across pipelines that share it isn't known.
- **No pipeline cache.** SDL 3.4.2 creates Vulkan pipelines without one
  (`external/SDL/src/gpu/vulkan/SDL_gpu_vulkan.c:6628`, `VK_NULL_HANDLE`). Only the driver's own cache, if any, carries
  compiles across runs.

### Why the tier is compile-time

- **SDL 3.4.2 has no specialization constants** (`SDL_gpu.h` has no such field). A compile-time choice is a file.
- **Qualcomm's guide** ranks constants best to worst: compile-time constant, then uniform, then computed.
- **The phone agrees where it can be tested.** The never-run code's 7 ms is the cleanest case: it is the price of code
  that no pixel runs at Low.
- **Where a uniform branch was enough, it shipped.** That is 0.23.0's PCF tent: `pcf_runtime` 174 ≈ `pcf` 172. The
  remaining gap, 165 against 42, is code size and registers, which no uniform can remove.

## What carries readability in v2

"Lean file" means the batch draws with the lean tier's shader. "Fast unlit" means `production_model_unlit.frag`,
which the lean tier doesn't touch. The renderer gives a batch the fast unlit shader when it is unlit, transparent, has
surface variant 0 and has no world detail (`scene.c:1967-1981`). v2 makes every non-opaque material transparent
(`v2-platform/src/gpu.rs:4077`, `:4125`).

| What | How v2 draws it | Shader | In the lean tier | Confidence |
| --- | --- | --- | --- | --- |
| Enemy ranks (veteran, elite, boss, hull, biome), the boss's states (armour, punish "hit me now", wind-up tell), hit flashes (strong, soft), frozen bodies, the loot crawler | `SURFACE_RIM` materials with tint, strength and glow (`v2-render/src/bodies.rs:26-67`, `:883-938`) | lean file | **kept** (a pow and two normalizes, no loop) | sure |
| Enemy body colour | white albedo times the role colour (instance colour) | lean file | kept (core) | sure |
| **Enemies' ground shadows** at Low: a soft disc under each body, 1.45 times its radius, alpha 0.4 in the `enemy_disc` colour (frost-blue when frozen), smaller and fainter under a body in the air. Bodies cast no sun shadow at Low: "the disc under each stays" | unlit, alpha, surface 0 (`v2-render/src/scene.rs:3520-3557`, `:322-323`, `:177-180`); `casts_shadow: self.body_shadows` (`scene.rs:3010`, `:744-746`), false at `Shadows::Low` (`v2-game/src/main.rs:9471`, `graphics.rs:226-229`) | fast unlit | untouched: in every lean frame | sure |
| Enemies' sun shadows (Medium and High shadow quality only) | bodies cast into the sun's map | the sun's map, read by the lit shader | `_lean` would receive them at no shader cost; v2 decided against it on phones (decision 16: the discs only) | sure (code) |
| Attack telegraphs (circle, lane, line: fill and edge) | unlit alpha decals, gain 1.5 to reach the bloom (`v2-render/src/vfx.rs:855-905`) | fast unlit | untouched | sure |
| Hit and blast flipbooks, scars; scorches and stains | unlit alpha billboards and decals (`vfx.rs:909-933`, `scars.rs:510-516`, `:644`); scorches and stains not traced | fast unlit | untouched | sure for the flipbooks and scars, inferred for the rest |
| The kaiju's x-ray fill and rim, its outline, the afterimage's rim | unlit alpha models with the stencil (`scene.rs:1120-1144`, `:2612-2620`, `:2734-2743`) | fast unlit | untouched (the stencil is pipeline state) | sure |
| The kaiju's body, hurt flash (albedo pulled to red, danger glow), frenzy glow | lit, emission and instance tint (`scene.rs:2573-2596`) | lean file | kept (core) | sure |
| The kaiju's plates (the charge meter, flares, level pulses) | lit, emission through the masked emission texture (`scene.rs:2597-2606`, `bodies.rs:116-119`) | lean file | kept (core) | sure |
| **The kaiju's shadow** standing | its own spot map along the sun, crisp; the occluder share takes the sun (`v2-render/src/kaiju_light.rs:15-27`, `:224-248`). It stays out of the sun's map unless asked (`scene.rs:2586`, `:756-759`) | lean file | **kept, required:** (c) the kaiju in the sun's map, or (b) the spot through PCF (Item 4) | sure (code); the owner saw it missing in `pcf_lean_noibl` |
| The kaiju's shadow in a leap | a dark soft disc on the ground, 1.15 times its radius, alpha 0.62, smaller and fainter the higher it is (`scene.rs:172-180`, `:3547-3552`) | fast unlit | untouched | sure |
| Wrecks (flatten, crumble, sink, char, an early orange flash) | `SURFACE_SHATTER`; the flattening is the vertex shader's, the flash, the char and the dithered cut the fragment's (`bodies.rs:84-108`, `:932`) | lean file | **kept** | sure |
| Shots and glows (hostile shots mark the kaiju's stencil) | unlit opaque (`scene.rs:1076-1077`, `:3081-3083`) | lean file, unlit branch | kept | inferred |
| Smoke | unlit soft particles (`SURFACE_SOFT_PARTICLE`, `v2-render/src/smoke.rs:510-512`) and lit particles (`SURFACE_LIT_PARTICLE`, their own shader) | lean file / `production_particle_lit*` | kept / untouched | inferred |
| Night lighting: 8 lamp clusters, the kaiju's glow as a point light, 6 fires, blast flashes at any hour | `lamp_*` and `point_lights` (`v2-game/src/main.rs:12188-12277`; caps at Low `graphics.rs:551`) | lean file | **compiled out** (Question 6) | sure (code); the readability role is inferred: atmosphere and feedback, not a cue of its own |
| Water, still ice, cover (snow, sand, mud) | `SURFACE_WATER`, `SURFACE_ICE`, the cover bits (`scene.rs:1968-1972`, `:2103`, `:3455`) | lean file | degraded (Question 7) | sure (code); whether ice must read apart from open water is v2's call |
| Refraction (an effect's heat or shock) | `SURFACE_REFRACT` (`vfx.rs:1838-1857`) | lean file | not drawn (Question 7) | inferred |
| HUD | canvas | canvas shaders | untouched | sure |

So every cue the game names for readability is either kept in the lean file (rims, flashes, tells, wrecks, plates,
emission, the kaiju's shadow) or drawn by shaders this RFC doesn't change (telegraphs, the enemies' discs, the
kaiju's leap shadow, the x-ray, the outline, decals, the HUD). What the lean tier removes is lighting and surface
richness: night pools, wet streets, grain, clouds, snow, water's waves, and with the unshadowed file the buildings'
shadows.

## Proposal

### The lean set

The tier is one switch, `BTBH_LEAN 1`, in `model.frag`. Each removed part becomes an `#if !BTBH_LEAN` around code
that exists today, the same places the diagnostic cut (`BTBH_DIAG_*`, which stays on its branch). The two new files
are two lines each, as the cover files are.

| Part | Phone cost of the part (measured, round) | Readability role | Lean tier |
| --- | --- | --- | --- |
| Albedo texture times vertex and instance colour, alpha cut-off, normal map, ORM | in `flat` 18 / `pcf_lean_noibl` 42 | the bodies' colours and shapes | **kept** |
| Emission (texture times colour times energy), the instance light factor | core | plates, flashes, glows, lit panes | **kept** |
| Unlit modes 1-3, unlit darkness and glow threshold, the unlit relief | core | shots, glows, smoke | **kept** |
| The dig mask (RFC 0007) | core | holes in the ground (gameplay) | **kept** |
| The sun: diffuse and GGX, its PCF shadow on lit and unlit-shadowed surfaces (0.23.0's taps whatever the filter) | about 28-32 for the shadow (1, 3) | the buildings' shadows; the kaiju's with (c); the enemies' if v2 lets them cast | **kept** in `_lean`, gone in `_lean_unshadowed` |
| The kaiju's own (spot) shadow as the occluder share of the sun, through 2x2 or 3x3 comparison taps, no gather, no reach test | 8 as PCF on the full shader (4); in the lean shader estimated +4-10 when on | **the kaiju's shadow** (the owner's requirement) | **kept** in `_lean` (Item 4: on with (b), off with (c)) |
| The fill light, unshadowed | in `pcf_lean_noibl` | the bodies' dark side | **kept** |
| Ambient: SH L1 from the first four of the existing nine coefficients (Question 3) | replaces the 18 of the IBL; estimate +0-2 over `pcf_lean_noibl`'s flat term | the time of day's colour, up against down | **new, small** |
| The BRDF LUT's multiscatter | in `pcf_lean_noibl` | energy | **kept** (as measured) |
| `SURFACE_RIM`, `SURFACE_SHATTER`, `SURFACE_DISSOLVE`, `SURFACE_SOFT_PARTICLE` | part of the 12 of all variants; estimate +1-3 together (no loop among them) | ranks, tells, flashes, wrecks, deaths, smoke | **kept** |
| `SURFACE_ICE` as flat ice: albedo lifted by its own `surface_parameters0.z` and its roughness, no plates or cracks | estimate under 1 | frozen water apart from open water | **kept, simplified** |
| The six outputs, written as today (the pipeline drops what isn't bound) | in every measured cut | HBAO, FSR 3 motion, the Deck | **kept** (Question 8 on a one-output file) |
| World detail (single and table) | 22 (4) | look | **out** |
| Procedural surface detail (all patterns) | 12 (4) | look (night windows, lenses) | **out** |
| Water's, pixel water's and glints' waves, both glitters | most of the variants' 12 (4) | look | **out** (degrade: the base material) |
| Rain and wetness | 6 (4) | look | **out** (dry) |
| Cloud shadows | 6 (4) | look (they also mottle the ground under the telegraphs) | **out** |
| Refraction | 3 (4) | an effect's shimmer | **out** (not drawn) |
| Cover (snow, sand, mud) | 0 measured (4), uncovered stage | a biome's look | **out** (degrade) |
| Street lamps (full BRDF) and point lights (diffuse) | 6-8 (3) | night pools, fire and blast light | **out** (Question 6) |
| The spot's tent (3x3 gathers) and its occluder gather; the spot *light* | 16-17 for the tent and share (3) | none: v2's spot light has no energy | **out** (the shadow stays through PCF, above) |
| The fill's shadow, the omni shadow, the soft filter, the particle transmittance read, the search array | 7 for the never-run ones (3) | none at Low | **out** |
| The procedural sky's reflection and the SH reflection (ambient specular) | in the IBL's 18 (3) | sheen | **out** (0) |

### A batch that asks for a compiled-out feature: degrade, never fall back

**Recommended: degrade.** In a lean frame, every batch that would draw with a lit `production_model*.frag` draws with
a lean file, whatever it asks for. A feature the lean tier lacks is drawn without it:

| The batch asks for | It draws as |
| --- | --- |
| world detail, a table, surface detail patterns, wetness, rain, clouds | its own material: base albedo, normal map and ORM, dry, no cloud shadow |
| `SURFACE_WATER`, `PIXEL_WATER`, `GLINTS`, `GLITTER`, `GLITTER_STATIC` | `SURFACE_NONE` with its own material (water: the asset's colour and roughness, the sun's highlight) |
| `SURFACE_ICE` | flat ice (above) |
| a cover layer | no cover |
| `SURFACE_REFRACT` | **nothing**. The batch isn't drawn, and the refraction copy isn't made when no batch draws it. Drawn as a lit surface it would show a blob where the shimmer was (the diagnostic's `pcf_norefract` did). |
| the spot's shadow in another mode than v2's (a perspective map, the classic spot shadow on the spot's own light) | the occluder share of the sun through the comparison taps, without the reach test: v2's orthographic, sun-only form (`kaiju_light.rs:240-246`) |
| the omni shadow, the fill's shadow, the particle shadow on surfaces | lit by that light |
| SOFT or TENT | the sun through the PCF taps at the tent's radius (TENT_PCF's picture, within 1 level of the tent) |
| lamps, point lights | unlit by them |

- **Why not fall back to the full shader.** A fallback would pull the heavy shader back in, per batch. One water batch,
  one covered roof or one detailed street would make its full pipeline (1.9-2.4 s on the phone, mid-fight if not
  prewarmed) and shade its pixels at the full shader's 36-40 registers. A river or a snowy plaza covers a good share
  of the screen, so the frame's cost would depend on the stage, not the tier. With the owner's priority, a predictable
  frame beats a faithful water batch.
- **What degrades is cosmetic.** Water still reads as water (its colour), and ice keeps a look of its own. Nothing in
  the readability table degrades. The body shadows are kept (Item 4), not degraded.
- **Nothing is refused** but radiance cascades (below). A host can't make a lean frame fail by what it draws: a frame
  with the sun's shadow off, the spot's on and more than one colour target degrades too (decision 19, "Variants").

### Ambient (item 3)

**Recommended: an L1 term from the existing SH, diffuse only.**

```hlsl
// BTBH_LEAN: the irradiance from the first four of the nine coefficients the frame already holds (MaterialPBR
// irradiance_sh, model.frag:191), with the same basis constants as evaluate_irradiance_sh.
irradiance = max(irradiance_sh[0].rgb * 0.2820948f
               + irradiance_sh[1].rgb * (0.48860252f * normal.y)
               + irradiance_sh[2].rgb * (0.48860252f * normal.z)
               + irradiance_sh[3].rgb * (0.48860252f * normal.x), 0.0f)
           * ambient_color_energy.w * occlusion;   // when ibl is on; the flat colour otherwise, as today
radiance = 0.0f;
```

- **What it keeps:** the sky's colour from above and the ground's from below, and the dusk sky's tilt. v2's
  projection convolves band 2 by a quarter (`v2-platform/src/light.rs:96`), so the dropped band carries little of the
  irradiance.
- **What it drops:** the procedural sky's evaluation at the reflection (two `acos` and up to three `pow`), the second
  SH evaluation and the specular occlusion. They are the IBL's 18 ms (round 3) less what the L1 costs back. The L1
  costs 12 multiply-adds (estimate +0-2 ms over `pcf_lean_noibl`'s flat term; Round 5 prices it).
- **No host change, no uniform change.** The coefficients are in the block today.
- **Why not flat** (`pcf_lean_noibl` as measured):
  - The flat branch lights with `ambient_color_energy.rgb`. v2 sets it to white (`light.rs:329-332`) and lets the SH
    carry the colour, so a flat lean frame would be colourless and brighter than today's.
  - A flat term needs v2 to set a colour per mood, or the renderer to read the SH's L0 alone. L0 alone is the cheapest
    choice, and Round 5 prices it as `lean_l0`.
  - Flat also loses up against down, which is what gives a body its form under a top-down camera.
- **Why not keep the IBL:** 18 ms, a third of the lean frame, for sheen.

### Body shadows (item 4, the owner's hard requirement)

The owner's look check of `pcf_lean_noibl` (frame 240): the kaiju's ground shadow was gone, and the buildings' stayed.
The lean set must keep the kaiju's shadow and the enemies' ground shadows.

**Why the kaiju's went.** v2 draws the kaiju into its own map only (`scene.rs:2586`:
`(spot, sun) = (kaiju_shadow, !kaiju_shadow || kaiju_in_sun_map)`, and `kaiju_in_sun_map` is false by default). Its
visible shadow is the spot's *occluder share*: where the own map shadows, the share takes `strength` of the sun (0.8 by
day and dusk, 0.53 at night; `v2-game/src/kaiju_light.rs:141-146`). The spot's own light has no energy
(`v2-render/src/kaiju_light.rs:235`). `pcf_lean_noibl` compiles out the spot, so nothing drew the kaiju's shadow.

**The enemies' ground shadows are not at risk.**
- At Low, enemy bodies cast no sun shadow: `body_shadows` is `Shadows::bodies_cast()`, false at Low
  (`v2-game/src/main.rs:9471`, `graphics.rs:226-229`; `scene.rs:744-746`, `:3010`).
- Their ground shadow is the soft disc under each body (`scene.rs:3520-3557`):
  - 1.45 times the body's radius, alpha 0.4, in the `enemy_disc` colour;
  - smaller and fainter under a body in the air (`air_shadow`, `scene.rs:177-180`);
  - frost-blue under a frozen one.
- It is unlit, alpha-blended, surface 0, with no world detail, so it draws with the fast unlit shader
  (`scene.c:1967-1981`), which this RFC doesn't change. It is in every lean frame, as it was in `pcf_lean_noibl`'s.
- **If v2 wants the bodies' own shadows on phones** (Question 16), it lets them cast at Low there. `_lean` then
  receives them through the sun's PCF lookup it already does for the buildings, at no shader cost. The shadow pass
  pays for drawing the skinned bodies into the 1024 map, which is unmeasured on the phone. `_lean_unshadowed` keeps
  the discs only.

**The kaiju's options:**

| Option | Main-pass shading (phone) | Shadow pass | Look | Metal | In `_lean_unshadowed` |
| --- | --- | --- | --- | --- | --- |
| **(c) The kaiju cast into the sun's map** (v2's `ShadowMode::Off`: "the kaiju casts into the sun's map like everything else", `v2-render/src/kaiju_light.rs:66-67`) | **0**: `_lean` reads the sun's map for the buildings already | the kaiju moves from its own map into the sun's; the own map's draw goes (about even, an estimate) | its shape along the sun, as v2 had it before 2026-11-22. Coarser: about 0.065 cells a texel at 1024 over the Deck's view against the own map's 0.009 (`kaiju_light.rs:17-19`), still about 85 texels along a body 5.5 cells long. A full sun shadow instead of the 0.8 / 0.53 share, so darker, like the towers' | nothing new | no |
| **(b) The kaiju's own map through PCF** in `_lean`: the occluder share from 2x2 comparison taps (3x3 above a 2-texel radius), the construction of the diagnostic's `pcf_spot`, without its occluder gather and reach test | **estimate +4-10 ms** when on. Measured on the full shader: `pcf_spot` 157 against `pcf` 165 and about 149 without the spot (rounds 3, 4) | as today | today's crisp shadow: `pcf_spot` matched the tent within 1/255 (70 of 25,600 pixels) on desktop | `_lean` binds 8 samplers (the spot's map through the comparison sampler is the 8th) of Metal's 16. The 16th-sampler problem is the full omni shader's alone, and this RFC doesn't change the full shaders | no (see (f)) |
| **(f) The kaiju's own map alone**: (b) with the sun's shadow off (v2 turns `directional_shadow_enabled` off; today it is always 1, `v2-platform/src/light.rs:351`) | estimate: the unshadowed file's 6-14 above `flat`, plus 4-8 | the sun's map isn't drawn; the kaiju's is | the kaiju's crisp shadow, the enemies' discs, no building shadows | as (b) | it is its own file, `_lean_spot`, with one colour target (Round 5: the uniform-off sun cost 9-10 ms) |
| **(a) The kaiju's own map through today's 3x3 gather tent** and the occluder gather | estimate +10-20 ms. Measured on the full shader: 16-17 (round 3). It puts back a 36-value gather block, the shape the diagnostic's proxy tied to the shadow side's cost (r 0.92) | as today | today's, exactly | the plain binding: also 8 samplers | no |
| **(d) A blob:** v2's leap shadow (a dark soft disc, 1.15 times the radius, alpha 0.62; `scene.rs:172-180`, `:3547-3552`) drawn while the kaiju stands too | about 0 (fast unlit, one disc) | none | a round dark mark: grounded, but no shape and no sun direction | nothing new | **yes** |
| **(e) A projected shadow:** the kaiju drawn again, flattened onto the ground along the sun, unlit dark alpha | about 0 shading; a second skinned draw in the 12 ms resolution-independent part (estimate +0.3-1) | none | its silhouette on flat ground; wrong over buildings and slopes; overlapping triangles double the alpha, and the renderer's stencil either writes or tests, not both (`scene.rs:1129-1131`) | nothing new | yes, but not recommended |

**Recommended:**
1. **With the sun's shadow on (`_lean`): (c).** It has no shader cost and a body-shaped shadow that follows the sun
   like the buildings'. It can be checked on the phone **today** without a build: `pcf_lean_noibl` with
   `BTBH_KAIJU_SHADOW=off` in `btbh-env.txt` (`v2-game/src/kaiju_light.rs:148-175`,
   `v2-render/src/kaiju_light.rs:76-83`).
2. **If the owner's look check wants the crisp own-map shadow back: (b).** The spot comes back in `_lean` through PCF,
   behind its uniform enable, at an estimated +4-10 ms. Round 5 prices it with the spot on and with it off: v2 then
   draws (c), and the compiled-in spot must cost nothing.
3. **On the way to 30 fps: (f) or (d).** Both keep the body shadows and give up the buildings'. (f) keeps the
   kaiju's crisp shape; (d) costs nothing in the shader. The owner picks after Round 5.
4. **Not recommended:** (a), which gives (b)'s picture at about twice its cost; and (e), whose artifacts the renderer
   can't fix with one stencil.

**Decided (v2, 2026-11-30, decisions 4, 5 and 16):**
- **The order of preference** is (f), then B, then A:
  - **(f) ships** if Round 5 measures its frame at 33 ms or less with the phone post. It keeps a real kaiju shadow.
  - **B ships** if (f) misses and B makes it.
  - **A ships only as the fallback,** if the owner accepts neither look. Under A the kaiju takes (c), and (b) only if
    the owner wants it crisp.
- **The Mac runs the no-build check of (c)** and shows the owner.
- **Not (a) and not (e).**
- **The enemies keep their discs only,** without body sun shadows.
- Since (f) is preferred, the kaiju's own map through PCF (the code of (b) and (f)) is part of phase 1.

Not decided: what happens if neither (f) nor B reaches 33 ms. The coordinator takes Round 5's numbers back to v2
then.

In v2's orthographic, sun-only mode the occluder's reach is 2.5 times the map's depth and never eases
(`v2-render/src/kaiju_light.rs:22-25`), so the lean spot drops the reach gather: the share is
`strength x (1 - visibility)` on the sun.

### Variants: (f) with one target, picked

Round 5 ("Round 5 results" below) settled the shapes:
- **A spot compiled in but turned off costs 6-7 ms** (run 6 against run 5). So `_lean` doesn't carry the spot: it is
  `lean_candidate`'s shape, the sun alone, with the kaiju through (c).
- **A sun skipped by its uniform costs 9-10 ms** (run 2 against run 1). So (f) gets its own file.
- **One output saves 5-6 ms** (run 4 against run 1). So (f)'s file declares one colour target.

| File | Option | Defines | Taken when | Outputs | Samplers |
| --- | --- | --- | --- | --- | --- |
| `production_model_lean.frag` | A, the fallback; any lean frame with the sun's shadow on | `BTBH_LEAN 1`, `BTBH_OMNI_SHADOWS 0` | the sun's shadow is on | six, as today | 7: albedo, emission, normal, ORM, BRDF LUT, the sun's map through the comparison sampler, the dig mask |
| `production_model_lean_unshadowed.frag` | B; any lean frame without a shadow | `BTBH_LEAN 1`, `BTBH_DIRECTIONAL_SHADOWS 0` | no shadow is on | six | 6 |
| `production_model_lean_spot.frag` | **(f), picked: phone Low's default** | `BTBH_LEAN 1`, `BTBH_LEAN_SPOT_ONLY 1` (the sun's lookup compiled out), `SV_Target0` alone | the sun's shadow is off, the spot's is on, and the pipeline binds one colour target | one | 7: the first five, the spot's map through the comparison sampler, the dig mask |

**Picked (v2, 2026-11-30, decision 18): (f) with one target, all three files.** Round 5's frame is 28-29 ms (run 4).
B's file ships too (any lean frame without a shadow takes it), so v2 can choose per device class later. B alone would
have been `_lean` and `_lean_unshadowed`, without the third file and the kaiju's PCF code (29-30 ms, run 3).

How the renderer picks, with all three files:
- **The sun's shadow on:** `_lean`. A spot also on isn't drawn (degrade), because under A the kaiju takes (c).
  A with (b) (run 7, 52 ms) would be a fourth file of `lean_spot`'s shape, and none is planned.
- **The sun's off, the spot's on, one colour target:** `_lean_spot`. v2's phone Low binds one target (LINEAR upscale,
  no HBAO, no SSR).
- **The sun's off, the spot's on, more targets** (HBAO, SSR, FSR 3's motion): **degraded** (decision 19). Every lit
  batch draws with `_lean_unshadowed`, without the kaiju's own-map shadow, and a line on stdout says so once a process
  (the frame, its colour targets and what binds them). No file draws the kaiju's shadow there, and a six-output twin
  would be a fourth file. The proposal had refused it with `BTBH_GPU_INVALID_ARGUMENT`; v2 chose to degrade, by
  decision 2: a frame that fails is worse for a host than a missing shadow. v2's phone Low never meets it.
- **No shadow on:** `_lean_unshadowed`.

The renderer already picks the shadowed sibling when any of the sun, fill or spot shadow is on
(`scene.c:11794-11797`). The lean pick adds which of the sun or the spot is on, and the pipeline's colour target count
(the parked `feature/0.23.0-single-target` chooses by that count too).

Variant axes not made:

| Axis | Today's files | Lean |
| --- | --- | --- |
| Omni shadows | `production_model.frag` | none: an omni frame draws `_lean` without the cube (degrade) |
| Cover and still ice | six `production_model_cover*` | none: no cover, flat ice in the lean file |
| Radiance cascades | three `_rc*` and three `_cover_rc*` | none: a lean frame with the cascades is refused (Question 9) |
| One colour target | (parked: `feature/0.23.0-single-target`) | `_lean_spot` only, (f)'s file (Round 5: -5 to -6 ms). `_lean` and `_lean_unshadowed` keep six outputs (a one-target B wasn't measured) |
| Soft, tent, PCF | one file, three filters | one path: PCF |

So **3 files (or 2 with B) take the place of 12** in a lean frame (the 12 lit `production_model*.frag`, cover
included). The unlit and volume shaders are as today.

### The API

```c
/* BTBHGPUScenePost.flags (btbh_gpu.h, after BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION) */
    /* The lean scene shaders (RFC 0022, since 0.24.0, asked for by Be The Bullet Hell v2 for phones): every batch that
     * would draw with a lit production_model*.frag draws with production_model_lean.frag (the frame's sun shadow on),
     * production_model_lean_spot.frag (the sun's off and the spot's on, one colour target) or
     * production_model_lean_unshadowed.frag (no shadow) instead. These are compile-time cuts of the same shader, about
     * a quarter of its cost on an Adreno 650. They keep the material, emission, the unlit modes, the alpha cut-off, the
     * dig mask, the sun (its shadow through the comparison taps, whatever directional_shadow_filter says) and the fill,
     * the spot's shadow as the occluder share of the sun (through the comparison taps, without the reach test), an
     * ambient from the first four irradiance_sh coefficients, and the RIM, SHATTER, DISSOLVE and SOFT_PARTICLE
     * surfaces. They draw without everything else: world and surface detail, wetness, rain, cloud shadows, the cover,
     * water's waves and the other surfaces (ICE as a flat lift), the lamps and point lights, the spot light, the fill,
     * omni and particle shadows, the sky's reflection. A REFRACT batch isn't drawn. No batch falls back to the full
     * shaders.
     * - Unlit transparent batches (production_model_unlit.frag), lit particles and the volumes draw as before.
     * - Every call that takes a post takes it: presents, views, renders into targets, and the prewarms, which make the
     *   lean pipelines in place of the full ones.
     * - With the radiance cascades on, the present (and a prewarm) fails with BTBH_GPU_INVALID_ARGUMENT. A frame with
     *   the sun's shadow off, the spot's on and more than one colour target draws with
     *   production_model_lean_unshadowed.frag, without the spot's shadow, and says so once on stdout (decision 19).
     * - Needs the lean files beside the present's fragment shader: a frame with the flag without one fails with
     *   BTBH_GPU_INVALID_ARGUMENT naming the file. A renderer before 0.24.0 refuses the flag (an unknown bit). */
    BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS = 1u << 5

/* Defined when BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS exists (RFC 0022, since 0.24.0). */
#define BTBH_GPU_SCENE_HAS_LEAN_SCENE_SHADERS 1
```

- **A post bit, not a lighting field:**
  - The post's flags byte has three free bits.
  - All nine scene entry points take a post, prewarms included (`btbh_gpu.h:3190-3781`).
  - The tier belongs to the frame. The lighting can differ per view (RFC 0014), and the tier must not.
  - The lighting's last free byte goes to 0.23.0's `surface_hash`.
- **Its zero value** is "as before". No struct grows.
- **The debug switch** follows 0.23.0's pattern: `BTBH_GPU_SCENE_LEAN=1` draws a frame as if the bit were set, and `=0`
  as if it were clear. It is read with `SDL_getenv` once per present and prewarm, and logged on stdout while set (at
  most 8 lines a process). It lets the phone A/B without a game change.
- **The cost log** line gets `tier=lean` on lean frames, so a phone's numbers say what they measured.

### Shaders and bindings

- **Its own resource list.** The lean files declare and read only what they use, renumbered from 0. That gives 7
  samplers for `_lean` and `_lean_spot`, and 6 unshadowed, against 15-16 today, with the same three uniform blocks
  declared (as built, they read two: "As built"). The spot's map gets a comparison binding of its own: today's full
  shaders read it only through the plain sampler at slot 7 (0.23.0's report), and the occluder gather that needs the
  plain one is gone. The C side builds the lean list from the same sources as today's.
  - The diagnostic's cuts kept today's 15 samplers through a never-taken keep-alive branch that reads every texture
    once. The production files don't carry it. So the measured numbers include a block the production files won't
    have. That should not make them slower, and the phone guard checks it.
- **No uniform change.** The lean files read a subset of `MaterialPBR`: the L1 ambient's coefficients,
  `ambient_color_energy`, the sun with its shadow matrix and softness, the spot's matrix, softness and occluder
  strength, the fill, and the material and surface parameters. They don't read 0.23.0's `shadow_filter_controls`: the
  lean files always take the PCF taps. The C side fills the block as it does for a full frame.
- **Today's files stay byte for byte.** Every lean line is under `#if BTBH_LEAN` (0 by default). Every existing
  SPIR-V, MSL and reflection file must compile to the same bytes as before (checked as 0.23.0 did). This matters
  beyond identity: the "codegen luck" above means a moved byte can cost 100 ms on Qualcomm.
- **CMake:** the lean files join `BTBH_GPU_SHADER_SPECS` (`CMakeLists.txt:231-355`) and the dependency rule that
  names `model.frag` (`:387-400`, a `^production_model_lean` match). That makes 113 shaders, against 0.23.0's 110.

### Pipelines, prewarm and compile time

- **The pipeline sets:**
  - The lean pipelines live in sets of their own, keyed exactly as today's lit sets: vertex kind (static, skinned,
    lifted, table, table and lifted) times shadow set (sun, none) times today's axes (colour targets, blend, depth,
    transparency, cull, stencil).
  - The prepassed opaque twins (RFC 0016) get lean twins.
  - The sets are allocated on the first lean frame or prewarm, as the cover's are (`runtime->cover_pipelines`,
    `scene.c:4034-4047`). A host that never sets the bit allocates nothing.
- **The count doesn't grow.** A lean frame needs one lean pipeline where today's frame needs one full one, so a phone
  that only draws lean makes the same number of lit pipelines, each about 25 times faster to compile:
  - about 0.08 s against 1.9 s (2.4 s covered);
  - for N lit pipelines in v2's Low prewarm, about 0.08 N s against about 2 N s. With N = 30 (an assumption; v2's
    number is Question 12) that is 2.4 s against a minute;
  - the full lit pipelines are never made in a lean-only run.
- **Prewarm:** a prewarm with the bit makes the lean pipelines, and one without it makes the full ones.
  - A game that switches presets at run time prewarms each preset with its own post, as v2 already does per preset
    (`btbh_gpu.h:3279-3280`).
  - The lazy creation log names a lean pipeline a frame made without a prewarm, as it does today's.
- **Memory:** nothing new but the pipeline objects. No target or texture.

### Metal and iOS

- **The files.** The lean files go through shadercross to MSL and `xcrun metal` like every scene shader. The Mac
  session's `check.sh` builds and runs the lean smoke.
- **v2 has an iOS entry point** (`v2-game/src/main.rs:782-786`). Whether it has run on an iPhone isn't in the data.
- **Samplers.** Metal allows 16 per stage, and the lean files declare 7, 7 and 6, so they stay well under the limit,
  the kaiju's spot comparison binding included. The 16th-sampler problem is the full omni shader's alone (Item 4), and
  this RFC doesn't change the full shaders.
- **The comparison taps** are the ones 0.23.0's TENT_PCF and today's soft filter use (`SampleCmpLevelZero`, a linear
  comparison sampler on the sun's D32 map; the spot's map is D32 too). 0.23.0 hasn't yet run them on Metal (its report
  says so), so the lean smoke on the Mac is the first Metal run of that path for opaque surfaces at Low.
- **Apple's GPUs** don't have Adreno's register cliff in the same form, so the gain there is unmeasured. Any gain is
  less ALU and a smaller shader to compile at pipeline creation. Metal's fast math doesn't touch anything the lean
  tier adds (the L1 sum and the PCF weights are plain arithmetic).
- **Not this RFC:** SDL 3.4.2's Metal backend spins in `METAL_WaitForFences` (the Mac session's report: 51 % CPU
  against 27 % with a short sleep). On a phone that is heat, and it is the queued SDL bump's business. A lean frame
  doesn't change it.

### The hosts' shader lists

| Host | How it gets shaders (`CONSUMERS.md:14`) | Change |
| --- | --- | --- |
| Be The Bullet Hell v2 | `v2/tools/build_shaders.py`, the list read from `CMakeLists.txt`; packed into `game.tar` on Android | none to the script: the lean files come with the list (about 10k words of SPIR-V each, an estimate from the diagnostic's `lean` at 1,593 instructions and 9,720 words); iOS takes their metallib as it takes the others' |
| CHIMERA | `tools/build_shaders.py`, the list read from `CMakeLists.txt` | builds two or three files it never loads; its loader names its files |
| Tyrian3D | its CMake, the list read from `CMakeLists.txt` | the same |
| Be The Bullet Hell (v1) | the renderer's CMake | the same |

A separate list only v2 reads was considered. It would make every host's script learn a second list for two small
files, so it is not recommended.

### Hosts that don't opt in

- **Renderer side:** with the bit clear (and no `BTBH_GPU_SCENE_LEAN` set), the selection path is today's
  (`scene.c:4107-4208`). No lean set is allocated and no lean file is opened.
- **Shader side:** the 110 existing files are byte-identical in SPIR-V, MSL and reflection JSON. FSR 3's three MSL
  files are the known exception: they differ from build to build anyway.
- **Proof:** the identity suite (test plan 1) gives 0 px different and 0 run-verify mismatches on NVIDIA Vulkan, and
  the Mac's `check.sh` covers Metal.
- CHIMERA's look, cost and pipelines are 0.23.0's byte for byte. The same holds for v1 and Tyrian3D.

## Minimal example

```c
BTBHGPUScenePost post = /* v2's Low post */;
#if defined(BTBH_GPU_SCENE_HAS_LEAN_SCENE_SHADERS)
if (on_a_phone && preset_is_low) {
    post.flags |= BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
}
#endif
/* the same post for btbh_gpu_window_scene_prewarm at load, and for every present */
```

v2's side at phone Low (decisions 4, 5, 11 and 14):
- **The flag** at Low on phones only (Android and iOS).
- **The phone post:** `upscale_mode` LINEAR and AA off.
- **The shadows,** by Round 5's pick:
  - (f): the sun's shadow off (`directional_shadow_enabled = 0`), the kaiju's own map on, so nothing changes in
    `kaiju_light.rs`;
  - or B: both off, with the kaiju's leap disc drawn while it stands too, option (d);
  - or the fallback A: the kaiju in the sun's map, option (c) (`ShadowMode::Off`, as `BTBH_KAIJU_SHADOW=off` does
    today), and its own map, option (b), only if the owner wants it crisp.

The enemies' discs need nothing: they are drawn as today.

## The rest of the frame at Low, and a cheaper post for phones (item 5)

### What else is in the frame

- **Post** is about 10 ms in the Mac's run (below) and nearly fixed: 8 at half scale, still 6 at a quarter scale.
- **The rest** (the frame less the main pass and post) is about 3 ms in the same run: transparent, shadow maps, the
  UI and uploads together. 0.21.0's relayed split was transparent 3 and shadow maps 1.7.
  - **Transparent:** lit particles (`production_particle_lit_2d_shadows.frag`), unlit effects, and lit transparent
    batches. The last take the lean file automatically.
  - **Shadow maps:** the sun's 1024 map and the kaiju's own. With (c) only the sun's is drawn, with (f) only the
    kaiju's, and with the unshadowed file neither.
  - No volume group (`VolumeQuality::Low`) was relayed.
- **Geometry: about 12 ms of the main pass doesn't depend on resolution** (the Mac). That is 1.2M triangles in about
  1,380 draws, already with distance models, and `flat` measures it: 12 ms at Low and at a quarter scale. It is
  v2's to cut (Question 17). Since v2 `17464ebab`, phones draw distance models at every preset, and the Mac is trying
  a phone LOD bias (decision 17).
  - Inferred: `pcf_lean_noibl`'s main pass barely moved from Low to half scale (38-39 → 37), while 0.23.0's shader
    did (144-145 → 106). At 1.2M triangles over 0.4-1 Mpix, every small triangle shades at least a whole 2x2 quad.
    So the lean pass may be bound by triangles as much as by pixels, and fewer triangles may cut its shading too. The
    Mac's half-scale point is one run; a repeat would settle it.

### Where the post passes run at Low

The code (`scene.c:17415-18098`) runs these steps for v2's Low: FSR 1, FXAA, no CAS
(`v2-game/src/graphics.rs:11-12`, `:551`).

| Step (the cost log's pass-frame step) | Size | Where |
| --- | --- | --- |
| Bloom: its downsample and upsample levels | the render size and below | `scene.c:17415` |
| HDR composite: fog, bloom, vignette | render | `:17538-17672` (`render_scissor`) |
| LUT, the grading (when `lut_enabled`) | render | `:17675-17695` |
| CAS | render (off at Low) | `:17696-17718` |
| Output: the tone map, or tilt-shift with it | render | `:17719-17765` |
| FXAA | render (its metrics are `render_width` and `render_height`) | `:17766-17789` |
| **FSR 1 EASU** | **output, 2400 x 1080** | `:18043-18067` (`output_scissor`) |
| **FSR 1 RCAS** | **output** | `:18068-18091` |
| (The UI group, not post: the canvas copies the scene onto the swapchain, then draws the UI) | output | |

- **The Mac's post numbers** are 10 ms at Low, 8 at half scale and 6 at a quarter. A two-point fit gives about 5.2 ms
  that doesn't change with the render and 4.8 ms that does at Low. The fit predicts 8.3 at half scale, against the
  measured 8.
- The fixed part fits the two output-size passes over 2.6 Mpix. That is an inference; the pass frames would tell
  (`BTBH_GPU_COST_PASSES=1`, `btbh_gpu_internal.h:967-995`).

### What a phone post drops

| Cut | Who | Saves at Low (estimate) | Look |
| --- | --- | --- | --- |
| **The output-size passes:** `BTBH_GPU_SCENE_UPSCALE_LINEAR` (0) makes no EASU, no RCAS and no output-size target, and the canvas's scene copy, which every mode has, stretches the render (`scene.c:13685-13708`; `btbh_gpu.h:819-829`) | **v2**, no renderer work: its Upscaler is FSR 1 or FSR 3 today (`v2-game/src/graphics.rs:175-196`) | most of the fixed 5.2: about 4-5 | softer, no RCAS sharpening |
| A lower-resolution swapchain (the Mac is looking at it) | v2 / SDL | about the same, plus a smaller canvas copy | the UI at that size too |
| FXAA off (v2's AA row Off) | v2 | about 0.5-1.5 | stair-steps at 665 lines |
| Tilt-shift off on phones | v2 | its pass where a camera uses it | |
| Bloom with fewer levels | renderer | about 0.5-1 | Telegraph edges are tuned to reach the bloom (`TELEGRAPH_GAIN`, `vfx.rs:48-49`), so bloom stays, cheaper; off is v2's row |
| **A fused lean post pass:** composite, LUT and output in one shader, one render-size target written instead of three | renderer | about 1-2 (two full-screen passes' load and store) | the same picture |

So post goes from 10 ms to **about 3-5 with v2's cuts alone** (LINEAR, FXAA off) and to about 2-3 with the fused
pass. These are estimates.

**Recommended:**
- **Now:** v2 tries LINEAR and AA off on the phone, with one `BTBH_GPU_COST_PASSES=1` run, to time each step. No
  renderer work is needed.
- **Later:** the renderer's part (the fused pass, fewer bloom levels) as a small RFC 0023, or as this RFC's phase 2 if
  v2 prefers, once the pass frames show what is left. Lean lit particles belong there too, if transparent matters
  then.

**Decided (v2, decision 14):** LINEAR and AA off at phone Low, now, on v2's side; the softer look is accepted. The
Mac is also trying a lower-resolution swapchain. RFC 0023's fused pass is welcome later. Round 5 runs with this post.

## Expected phone cost (item 6)

### Measured: the Mac's render-scale run

The Xiaomi 12X, v2 main `6741d016` (world detail off on phones), the round-4 diagnostic renderer, the same bench. Low
renders 665 lines (about 0.62 scale). Measured, as relayed:

| Variant | Render | `main_ms` | `post_ms` | Frame (ms) |
| --- | --- | --- | --- | --- |
| `pcf` (about 0.23.0's TENT_PCF: `pcf_runtime` 174 against `pcf` 172 in round 3) | Low, 665 lines | 144-145 | 10 | 158 |
| `pcf` | 0.5 | 106 | 8 | 116 |
| `pcf_lean` | Low | 58 | 10 | 72 |
| **`pcf_lean_noibl`** | **Low** | **38-39** | **10** | **51-52 (about 20 fps)** |
| `pcf_lean_noibl` | 0.5, 540 lines | 37 | 8 | 50 |
| `pcf_lean_noibl` | 0.25, 270 lines | 23 | 6 | 33 (about 30 fps) |
| `flat` | Low / 0.25 | 12 / 12 | | 28 / 26 |

- **About 12 ms of the main pass doesn't depend on resolution:** `flat` at both scales.
- **Post is about 10 ms and nearly fixed** (above).
- **The frame's floor at Low with today's post is `flat`'s 28 ms.** That leaves about 5 ms of shading under 30 fps'
  33.3. `pcf_lean_noibl` shades 26-27 ms above `flat`.
- **A quarter scale reaches 33 ms,** but at 270 lines. Nobody has judged readability at that size, so it is not
  recommended without the owner's look. Half scale doesn't help the lean pass (37).
- **The body shadows:** this run's `pcf_lean_noibl` frames lack the kaiju's shadow (the owner's frame 240). (c) puts
  it back at no shader cost.

### Estimated: the options at v2's phone Low (665 lines)

Main pass plus post plus about 3 ms of the rest (about 2 without the sun's map). "Phone post" is the 3-5 ms above.

| Option | Body shadows | `main_ms` | Frame, today's post | Frame, phone post |
| --- | --- | --- | --- | --- |
| `pcf` (about 0.23.0's shader) | all | 144-145 (measured) | 158 (measured), 6.3 fps | about 150 |
| **A. `_lean`, the kaiju in the sun's map (c)** | kaiju (sun map), enemies' discs, buildings | **38-43**: `pcf_lean_noibl` plus 0-4 for the L1 and the kept surfaces | **51-56, 18-20 fps** | 44-51, 20-23 fps |
| A with the IBL | the same | 58-62 (`pcf_lean` 58 measured) | 71-75 | |
| A, the kaiju's own map through PCF (b) | kaiju crisp, discs, buildings | 42-53 | 55-66, 15-18 fps | 48-61 |
| A with the point-light loop (Question 6) | as A | 41-51 | 54-64 | |
| **(f) the kaiju's own map alone, the sun's off** | kaiju crisp, discs; no buildings | **22-34**: B plus 4-8 for the spot | 34-46, 22-29 fps | **27-41, 24-37 fps** |
| **B. `_lean_unshadowed` and (d) the blob** | kaiju blob, discs; no buildings | **18-26**: between `flat` 12 and `pcf_lean_noibl` 38-39, the sun's PCF being most of the latter's shading (rounds 1 and 3) | 30-38, 26-33 fps | **23-33, 30-43 fps** |
| floor: `flat` | | 12 (measured) | 28 (measured) | about 18-20 |

**30 fps (33.3 ms):**
- **A doesn't reach it** at Low, with any post: its sun shadow alone is about the 26 ms the frame can't spare.
- **(f) or B with a phone post can.** Both keep the body shadows the owner requires (the kaiju's, crisp or a blob, and
  the enemies' discs) and give up the buildings' shadows. v2 decided (decision 5): (f) if Round 5 measures its frame
  at 33 ms or less with the phone post, else B; A only as the fallback if the owner accepts neither look.
- **A lower render scale** doesn't buy the lean pass much between 0.62 and 0.5 (37 against 38-39). A quarter scale
  does, at a size nobody has judged.
- **Fewer triangles** cut the 12 ms floor, and maybe part of the shading (Question 17).
- Round 3's 1608 x 724 numbers (world detail on in v2's kit) gave the same picture: `pcf_lean_noibl` 42 against
  `flat` 18.

## Round 5 (before building): the shadow option, picked by its frame

Updated for v2's decisions. Round 5 picks the shadow option by **the whole frame with the phone post**, against
33 ms. The diagnostic branch builds it before any production code. It already has every cut as a define, so this is
about half to three quarters of a day there and one phone session.
- The cuts are `production_model[_cover]_2d_shadows_diag_<name>`, as before, with today's 15-sampler layout and its
  keep-alive.
- The kaiju's own map is read through the comparison sampler in the fill's slot (t6/s6), which the C side binds for
  these names as it does for `pcf_spot`.

**First, before any build (decision 13):** the Mac runs `pcf_lean_noibl` with `BTBH_KAIJU_SHADOW=off` in
`btbh-env.txt` and shows the owner. That is option (c), the kaiju through the sun's map: the fallback A's look. Its
`main_ms` should equal `pcf_lean_noibl`'s 38-39.

**The run conditions, for every run:**
- the Xiaomi 12X at v2's phone Low: 0.62 scale, 665 lines (decision 15);
- world detail off, distance models at every preset (v2 `17464ebab`);
- **the phone post:** `upscale_mode` LINEAR and AA off (decision 14);
- the same bench (stage 2, and the title);
- medians of `main_ms`, `post_ms`, the shadow group and the frame;
- for each cut, the Vulkan register maximum (`vkGetPipelineCacheData`) and one pipeline's compile time.

**What v2 provides as dev switches,** read once like `BTBH_KAIJU_SHADOW`:
- the sun's shadow off with the kaiju's own map kept. `directional_shadow_enabled` is always 1 today
  (`v2-platform/src/light.rs:351`), and (f)'s frame must not draw the sun's map;
- the kaiju's leap disc drawn while it stands too, for B.

| `BTBH_GPU_DIAG_MODEL_FS=` | What is compiled in | Runs | Answers |
| --- | --- | --- | --- |
| `lean_candidate` | `pcf_lean_noibl` plus the L1 ambient, the four kept surfaces (rim, shatter, dissolve, soft particle), flat ice; no spot light | the sun on, `BTBH_KAIJU_SHADOW=off` | the fallback A with (c) |
| `lean_spot` | the candidate plus the kaiju's own map through 2x2 / 3x3 comparison taps, as the occluder share of the sun without the reach gather | (1) the sun on, the spot on; (2) **the sun off** (v2's switch), the spot on; (3) the sun on, `BTBH_KAIJU_SHADOW=off` | (1) A with (b); (2) (f) through the two-map file; (3) the spot compiled in but off: it must match `lean_candidate`, or the spot costs every frame |
| `lean_spot_only` | `lean_spot` with the sun's lookup compiled out | the sun off, the spot on | **(f)'s frame**; against `lean_spot` (2), a third file (`_lean_spot`) only if the gap is 3 ms or more (decision 8) |
| `lean_unshadowed` | the candidate without any shadow lookup | no shadow maps (the sun off and `BTBH_KAIJU_SHADOW=off`), v2's standing blob | **B's frame** |
| `lean_color_only` | `lean_spot_only` with `SV_Target0` alone | as `lean_spot_only` | a one-target file only if it saves 3 ms or more (decision 8) |

- **`lean_unshadowed`'s frame has no shadow map, so the renderer picks `production_model_unshadowed.frag`.** The diag's
  swap covers only the `_2d_shadows` bases today, and logs "no diagnostic cut covers" for any other. So either the
  diag adds an unshadowed base for this cut (preferred), or the run keeps the sun's map drawn and B's frame is taken
  as the measured frame less the shadow group's ms. Either way, the report says which.
- **Dropped from the earlier list:** `lean_l0` (decision 3 took the L1) and `lean_points` (decision 6: only if night
  fails).
- **The pick (decision 5):**
  - **(f)** if `lean_spot_only`'s frame is 33 ms or less and the owner accepts its look;
  - **else B** if `lean_unshadowed`'s is;
  - **A** (`lean_candidate` with (c), or `lean_spot` (1) with (b)) only if the owner accepts neither look.
  - If neither (f) nor B reaches 33 ms, the coordinator takes the numbers back to v2. That case isn't decided.
- **Alongside, on v2's and the Mac's side:**
  - phone captures of night readability (decision 6) and of ice against open water (decision 7), with the picked
    option;
  - the lit-pipeline count at phone Low (decision 12);
  - the lower-resolution swapchain (decision 14) and the phone LOD bias (decision 17).

## Round 5 results (diag `f5d0b855`, 2026-11-30)

Relayed by the coordinator.
- **Setup:** the Xiaomi 12X; v2 `187ea6cf` (its phone post, relayed as "phone post B"; world detail off; distance
  models); Low, 0.62 scale, 665 lines; the bench.
- **Repeats:** each run was done twice, interleaved, and the pairs agree within 1 ms. The phone was at 43.6 °C.
- **Columns:** frame, main and shadow-group ms; the Vulkan pipeline's full registers (half registers in brackets), its
  instructions, and one pipeline's compile time on the phone.

| Run | Option | Frame (ms) | Main (ms) | Shadow (ms) | Registers (half) | Instructions | Compile |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 1. `lean_spot_only`, the sun's shadow off | **(f)** | 34 | 26 | 0.6 | 18 (5) | 1,468 | 102 ms |
| 2. `lean_spot`, the sun's shadow off | (f) through the two-map file | 43-44 | 37 | 0.6-0.7 | 20 (5) | 2,106 | 144 ms |
| 3. `lean_unshadowed` (the swap named `production_model_unshadowed.frag`; no shadow map) | **B** | **29-30** | 22 | 0.1 | 16 (4) | 1,127 | 78 ms |
| 4. `lean_color_only`, the sun's shadow off | **(f) with one target** | **28-29** | 21 | 0.6-0.7 | 15 (21) | 1,300 | 89 ms |
| 5. `lean_candidate`, `BTBH_KAIJU_SHADOW=off` | **A with (c)** | 43-44 | 35-36 | 1.6-1.7 | 19 (6) | 1,835 | 123 ms |
| 6. `lean_spot`, `BTBH_KAIJU_SHADOW=off` | A, the spot compiled in but off | 50 | 42 | 1.6 | | | |
| 7. `lean_spot`, no switches | A with (b) | 52 | 43-44 | 1.6-1.7 | | | |

**What it shows:**
- **(f) gets its own file.** Run 2 is 9-10 ms over run 1: the sun skipped by its uniform still costs. That is more
  than decision 8's 3 ms.
- **The one-target file pays.** Run 4 is 5-6 ms under run 1, so (f) with one target is about 28-29 ms. That is also
  more than 3 ms.
- **A spot compiled in but turned off isn't free.** Run 6 is 6-7 ms over run 5 in both rounds. `lean_spot` has 271
  more instructions and one more register than `lean_candidate`, so the files differ by more than the switch. On this
  driver, code behind an off uniform still costs in a small shader, as the RFC's compile-time case argued (the
  never-run code's 7 ms). So `_lean` is `lean_candidate`'s shape, without the spot.
- **The registers and compiles:** every lean cut sits at 15-20 full registers, against 36-48 for the full shaders, and
  compiles in 78-144 ms, against 1.9-3 s.
- **The shadow group** is 0.6 ms with the kaiju's map alone, 0.1 with no map, and 1.6-1.7 with the sun's.
- **Against the RFC's estimates:**

  | Option | Main: estimated / measured | Frame: estimated / measured |
  | --- | --- | --- |
  | (f) | 22-34 / 26 (21 with one target) | 27-41 / 34 (28-29 with one target) |
  | B | 18-26 / 22 | 23-33 / 29-30 |
  | A with (c) | 38-43 / 35-36 | 44-51 / 43-44 |
  | A with (b) | 42-53 / 43-44 | 48-61 / 52 |

- **The looks at frame 240,** as relayed:
  - (f) has the kaiju's crisp own shadow, and the buildings have none;
  - B has no shadows, and its blob under the kaiju is faint at this camera;
  - A has everything.
- **The pick:** both (f) with one target (28-29 ms) and B (29-30 ms) meet decision 5's frame of 33 ms or less. That
  leaves about 4-5 ms and 3-4 ms of headroom. **v2 recommends (f) with one target, pending the owner's pick.** If the
  owner prefers B, v2 darkens the blob.
- **Not measured:** a long session's thermal drift. The phone was at 43.6 °C, and the diagnostic's baselines drifted
  by about 13 % between rounds. The phone guard runs the picked option long enough to show its steady frame.

**What this changes in the proposal:**
- **The file list** is pending the owner's pick ("Variants"): three files with (f) with one target, two with B.
- **`_lean` drops the spot.** A with (b) would need a fourth file, and none is planned.
- **The pick added a proposed refusal:** with (f), a lean frame with the sun off, the spot on and more than one colour
  target was to be refused. Decision 19 replaced it: such a frame degrades to `_lean_unshadowed`.
- **The work changes** by the option (Implementation). (f) adds the one-target file's pipelines (one colour target
  only). B drops the kaiju's PCF code.
- **The phone guard's reference** is Round 5's frame for the picked option: 28-29 ms for (f) with one target, or
  29-30 for B, with 33 ms as the bound.

## Implementation

| Part | Days |
| --- | --- |
| Round 5 on `diag/adreno-main-pass` (done: `f5d0b855`) | 0 |
| `model.frag`: `BTBH_LEAN` around today's code (the diagnostic's cuts, as one switch), the L1 ambient, flat ice, the lean resource list; the two files; CMake | 1-1.5 |
| With (f) only: `production_model_lean_spot.frag`: the kaiju's own map through PCF, its comparison binding, the share from the taps without the reach gather, the sun's lookup compiled out, `SV_Target0` alone; its pipelines only for one-colour-target variants; the pick by sun, spot and target count, and the degrade to `_lean_unshadowed` with more targets (decision 19). With B, this row goes | 0.75-1.25 |
| C: the bit, its validation (the cascades' refusal), the macro; the debug switch and its line; `tier=lean` in the cost line | 0.5 |
| C: the lean pipeline sets (lazy, every vertex kind, both shadow sets, the prepass twins), the lean sampler list in every pass that binds scene samplers (main, transparent, views, targets), the selection in `variant_fragment_shader_path` and the slot lookup, refraction skipped, the missing-file error | 1.5-2 |
| The prewarms (window, views, targets), renders into targets, views; the lazy creation log | 0.5 |
| `btbh_gpu_scene_lean_smoke` (test plan 2), the order and blend tests, the reflection checks for the two files | 2 |
| Identity runs (four modes, through views, with the cost log), `check.ps1`, the Swift suite, clang as `__APPLE__` | 0.75 |
| Header, CHANGELOG, the RFC's "as built" | 0.5 |
| **Total** (Round 5 done) | **about 8-9.5 days with (f) with one target, about 7.5-8 with B**, plus the phone guard and the Mac's check |

## Compatibility

- **Versioning:** minor. A new post bit, a macro and two or three new shader files. No struct grows, no uniform layout
  changes, no existing shader changes a byte.
- **Be The Bullet Hell v2 (Rust, bindgen):** regenerated bindings carry the bit and the macro. Nothing changes until
  it sets the bit. Its shader build takes the lean files from the list.
- **Be The Bullet Hell (v1, Swift), CHIMERA (Rust), Tyrian3D (C):** nothing to change. Their builds produce two more
  files they never load.
- **Older renderers** refuse the bit (unknown bits fail the present), so a host checks
  `BTBH_GPU_SCENE_HAS_LEAN_SCENE_SHADERS`.

## Platforms and testing

1. **Identity for hosts that don't opt in, byte for byte.**
   - **Shader bytes:** every existing shader's SPIR-V, MSL and reflection JSON against the pre-change build. FSR 3's MSL
     is the known exception. Only the lean files are new.
   - **Images:** the identity suite against the references, in plain, shared meshes, runs off and runs verified; the
     same four through `present_views`; plain and verify with `BTBH_GPU_COST_LOG=1 BTBH_GPU_COST_PASSES=1`. Each gives
     421 images, 0 px different and 0 run-verify mismatches. The views smoke passes in all four modes. No smoke sets
     the bit.
   - **Also:** `check.ps1` and the Swift suite (NVIDIA Vulkan), and the Mac's `check.sh` (Metal).
2. **`btbh_gpu_scene_lean_smoke`** (new; in `check.ps1` and `check.sh`):
   - **Kept means kept.** Some scenes are lit by emission alone (no sun, no ambient): every rim rank and boss state,
     both flashes, shatter at its stages, dissolve, the plates' masked emission, unlit modes 1-3, the light factor.
     There the lean frames must equal the full shader's within 1 level. These are the readability features, compared
     where the lighting can't differ.
   - **Body shadows** (the owner's requirement):
     - a skinned caster drawn into the sun's map, standing on a slab: its shadow is in the lean frame, in the same
       texels as the full shader's TENT_PCF frame within 2 levels (option (c));
     - the same caster drawn into the spot's own orthographic map with v2's occluder flags (sun-only, orthographic)
       and share: the lean frame's shadow equals the full shader's within 2 levels (option (b)). With the sun off, it
       is still there (option (f));
     - a frame where the spot's map is off draws exactly as the frame without the spot (the uniform enable).
   - **Lit scenes:**
     - the sun's PCF shadow on lit and unlit-shadowed slabs (0.23.0's checks: within 2 levels of TENT_PCF's frame
       wherever the ambient is the same);
     - the L1 ambient against an analytic reference at six normals;
     - the dig mask's holes and the alpha cut-off at the same pixels as the full shader's.
   - **Degraded means drawn, not broken.** A water, glitter, detailed, wet, cloudy or covered batch equals the same
     batch without the feature, byte for byte. Flat ice is lifted by its parameter. A REFRACT batch draws nothing, and
     no refraction copy is made.
   - **Pipelines:**
     - a lean prewarm, then lean frames, make 0 objects;
     - a lean frame opens no full lit file;
     - a full frame after a lean prewarm makes the full ones lazily, and the lazy log names them.
   - **Refusals:** the bit with the cascades, in present, render into a target and both prewarms; a missing lean file
     fails naming it. Each refusal is followed by a present that draws as before.
   - **The debug switch:** `1`, `0` and other values each give their expected frame to the byte.
   - **Dumps:** `BTBH_LEAN_SMOKE_DUMP` writes the pictures.
3. **The phone guard** (v2 and the Mac, Xiaomi 12X, v2's bench at Low, stage 2 and the title):
   - **`main_ms` and the frame,** at phone Low with the phone post (LINEAR, AA off):
     - with `BTBH_GPU_SCENE_LEAN=1` and the picked shadow option, against its Round 5 cut. **The frame must be
       33 ms or less** for (f) or B (decision 5);
     - with `=0`, against 0.23.0's 165 / 178.
   - **The Vulkan register maximum** of the lean pipelines, from `vkGetPipelineCacheData` and the disassembler, as for
     0.23.0. It should be at or under Round 5's candidate. `=0`'s pipelines must keep 0.23.0's 36 (cover 38): a
     candidate whose full shaders move off 0.23.0's registers doesn't ship.
   - **The compile time** of one lean pipeline.
   - **Readability on the phone,** by v2 and the owner, at day, dusk, night and storm: enemies of every rank, a boss's
     tells and punish window, hit flashes, wrecks, every telegraph shape, the x-ray, and the kaiju's plates, outline
     and hurt flash. **The body shadows, a gate:** the kaiju's shadow standing and in a leap, and the enemies' ground
     discs, standing and in the air. Screenshots go side by side with `=0`, frame 240 included.
4. **Desktop.** The frame bench at the Deck preset with the bit, under the machine's perf lock: the main pass
   (expected lower) and the CPU (unchanged).

## Alternatives

| Alternative | Why not |
| --- | --- |
| **More uniform opt-ins on the full shader** (as 0.23.0's PCF and fast hash) | They shipped where they help. What is left, 165 against 42 ms, is code size and registers, which a uniform can't remove (the never-run code's 7 ms). Turning every surface feature off at run time on the full shader is estimated at about 125-140 ms: the 22, 6 and 6 of world detail, clouds and wetness, not additive |
| **Specialization constants** | SDL 3.4.2's GPU API has none |
| **A fallback to the full shader per batch** | Pulls the 1.9-2.4 s compiles and the 36-40 registers back in, by stage; see "degrade" |
| **Lean variants per feature** (lean water, lean cover, lean cascades) | Each is another file and set of pipelines, against the owner's "fewer shaders". Two or three files cover v2's phone frame |
| **Keeping today's 15-sampler layout in the lean files** (the diagnostic's keep-alive) | A never-taken block reading every texture, in the shader whose registers are the point; and resources declared for nothing |
| **A lower render scale alone** | v2's knob, and it helps the full shader (`pcf` 144-145 → 106 at half scale), but it barely helps the lean one (38-39 → 37). A quarter scale reaches 30 fps only at 270 lines |
| **Dropping the kaiju's shadow with the spot** (what `pcf_lean_noibl` does) | Fails the owner's look check (frame 240): body shadows are required |
| **GLES on Android** | SDL GPU has no GLES backend (the Mac) |
| **A newer driver** | None for this phone (the Mac) |
| **A visibility buffer or deferred shading** | Another renderer |

## Open questions for v2

Each has the renderer's recommendation; v2 answers per number.

1. **The lean set.** Kept: the material core, emission, unlit modes, the alpha cut-off, the dig mask, the sun with its
   PCF shadow and the fill, the kaiju's own map through PCF, the L1 ambient, `RIM`, `SHATTER`, `DISSOLVE`,
   `SOFT_PARTICLE` and flat `ICE`. Out: everything else in the table. Recommended: accept. Does any lit cue v2 relies
   on fall outside the kept list?
2. **Degrade or fall back.** Recommended: degrade, for everything; a `REFRACT` batch isn't drawn; no batch ever takes
   the full shader in a lean frame.
3. **Ambient.** Recommended: the L1 term from the first four SH coefficients, diffuse only (estimate +0-2 ms over the
   flat term). Alternatives: L0 alone (the cheapest; Round 5's `lean_l0`), or the IBL kept (+18 ms).
4. **The kaiju's shadow (required).** Recommended:
   - **(c):** v2 sets `ShadowMode::Off` under the lean tier, so the kaiju casts into the sun's map. It costs no shader
     time, and the owner can check it today with `pcf_lean_noibl` and `BTBH_KAIJU_SHADOW=off`.
   - **(b) if that look isn't enough:** the kaiju's own map through PCF in `_lean` (estimate +4-10 ms). It needs no
     16th sampler: the lean files bind 8, and the full shaders don't change.
   - Not (a), the 9-gather tent: the same picture at about twice (b)'s cost. Not (e), a projected shadow: double
     alpha, and wrong off flat ground.
5. **The road to 30 fps.** Recommended: build both files and let Round 5 and the owner's look decide between:
   - **(f):** `_lean` with the sun's shadow off and the kaiju's own map on (estimate main 22-34);
   - **B:** `_lean_unshadowed` with v2's leap disc drawn under the standing kaiju too (estimate 18-26).

   Either way the enemies keep their discs, and the buildings lose their shadows. A, with the buildings' shadows
   (38-43), stays about 20 fps.
6. **Lamps and point lights.** Recommended: out. Night keeps its sun or moon, the L1 ambient and every emissive cue.
   If night play suffers, the point-light loop alone goes back in (diffuse, estimate +3-8 ms), and v2 feeds its lamp
   clusters through it.
7. **Water, ice, cover, refraction.** Recommended: water flat in its own colour; ice as a flat lift, where v2 checks
   that frozen water reads apart from open water in the ice biome; no cover, where v2 may tint its kit per biome
   through the instance colour if a biome loses its identity; refraction not drawn, or moved to RFC 0018's
   distortion if its cue matters.
8. **How many files.** Recommended: two. No lean cover, omni, cascades or one-target file. A one-target file only if
   Round 5's `lean_color_only` saves 3 ms or more. A spot-only third file only if Round 5 shows the uniform-off sun
   costs 3 ms or more against `lean_spot_only`.
9. **Radiance cascades with the bit.** Recommended: refused (`BTBH_GPU_INVALID_ARGUMENT`); v2 hides its glow-lighting
   row while the lean tier is on.
10. **The API.** Recommended:
    - the post bit `BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS` and `BTBH_GPU_SCENE_HAS_LEAN_SCENE_SHADERS`;
    - the debug switch `BTBH_GPU_SCENE_LEAN=1/0`, and `tier=lean` in the cost line;
    - a missing lean file fails the frame, naming it.
11. **Where v2 turns it on.** Recommended: Low on phones (`mobile::TOUCH_FIRST`, Android and iOS). Desktop Low and the
    Deck keep the full shaders unless their own A/B shows a gain the owner wants for that look. The Deck's GPU isn't
    register-starved the way the Adreno is, and it keeps HBAO, which the lean files support.
12. **Prewarm.** Recommended: v2 prewarms only the tier its preset draws. How many lit pipelines does its Low prewarm
    make on the phone today (`prewarm_created_count` and the lazy creation log)? The RFC's compile-time estimate
    assumes 30.
13. **Round 5 first.** Recommended: yes. First the no-build check of (c), then seven cuts on the diagnostic branch and
    one phone session, before any production code.
14. **A cheaper post for phones.** At Low, FSR 1's EASU and RCAS run at the 2400 x 1080 output (about 5 of post's
    10 ms by the Mac's scales). The composite, LUT, output and FXAA run at the render size. Recommended:
    - **now, on v2's side:** `upscale_mode` LINEAR (no output-size pass; the canvas stretches the render) and AA off
      at Low on phones, measured with `BTBH_GPU_COST_PASSES=1` (estimate 10 → 3-5 ms);
    - **later, on the renderer's:** a fused composite, LUT and output pass and fewer bloom levels (estimate 2-3 ms), as
      a small RFC 0023, once the pass frames show what is left. Bloom stays, because the telegraphs' edges are tuned
      to reach it.

    Does v2 accept LINEAR's softer upscale on phones? Or does it want the lower-resolution swapchain the Mac is
    looking at, which also lowers the UI's resolution?
15. **The phone's render scale.** Recommended: keep Low's 0.62 (665 lines). Half scale doesn't speed the lean pass
    (37 against 38-39), and a quarter scale (270 lines) reaches 30 fps only at a size nobody has judged for
    readability. Should the Mac repeat the half-scale point?
16. **Enemies' sun shadows on phones.** At Low the bodies cast none, by v2's own rule (`Shadows::bodies_cast`), and
    their ground discs carry the cue. Recommended: keep it so. If the owner's look check wants the bodies' own
    shadows, v2 lets them cast at Low on phones. `_lean` receives them at no shader cost, and the shadow pass's
    added cost is then v2's to measure.
17. **Triangles.** The main pass's 12 ms floor is 1.2M triangles in about 1,380 draws, and the lean pass may be bound
    by triangles as much as pixels (Item 5). Recommended: v2 tries a phone LOD bias (fewer kit triangles at Low on
    phones) in the same bench, since it may cut both the floor and part of the shading.

## Decisions (v2, 2026-11-30)

v2 answered all 17 questions, relayed by the coordinator. The owner's priority is playability over looks on phones,
and the target is about 30 fps on the Xiaomi 12X at Low. The proposal text above follows these answers.

1. **The lean set:** the kept list is accepted.
2. **Degrade, never fall back:** accepted. A refracting batch isn't drawn.
3. **Ambient:** the SH L1 diffuse term is accepted.
4. **The kaiju's shadow:** (c) first. The Mac runs the no-build look check (`pcf_lean_noibl`, `BTBH_KAIJU_SHADOW=off`)
   and shows the owner. (b) only if the owner wants it crisp. Not (a) or (e).
5. **The road to 30 fps:** whichever of (f) and B reaches a frame of 33 ms or less with the phone post in Round 5.
   - Prefer (f), since it keeps a real kaiju shadow.
   - Take B if (f) misses.
   - Ship A only as the fallback, if neither look is acceptable to the owner.
6. **Lamps and point lights:** out. v2 checks night readability on phone captures; if that fails, the point-light
   loop comes back.
7. **Water, ice, cover, refraction:** water flat, ice a flat lift, no cover, no refraction. Accepted; v2 checks ice
   against open water.
8. **Files:** two. A third only if Round 5 shows a gain of 3 ms or more (one-target, or spot-only).
9. **Radiance cascades with the flag:** refused, accepted. v2 hides its glow row in a lean frame.
10. **The API:** accepted as proposed:
    - post bit 5, `BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS`;
    - the macro `BTBH_GPU_SCENE_HAS_LEAN_SCENE_SHADERS`;
    - the debug switch `BTBH_GPU_SCENE_LEAN`;
    - `tier=lean` in the cost line;
    - a missing lean file fails the frame.
11. **Where:** phone Low only, on Android and iOS. Desktop Low and the Deck keep the full shaders; v2 may A/B the Deck
    later.
12. **Prewarm:** only the tier in use, accepted. The Mac sends v2's lit-pipeline count at phone Low.
13. **Order:** Round 5 first, with the (c) check before it. Accepted.
14. **The phone post:** LINEAR and AA off at phone Low, now, on v2's side; the softer look is accepted. The Mac is also
    trying a lower-resolution swapchain. RFC 0023's fused pass is welcome later.
15. **Render scale:** stays 0.62.
16. **Enemies:** keep the discs only, with no body sun shadows.
17. **Phone LOD bias:** the Mac tries one on v2's side. Phones now draw distance models at every preset (v2
    `17464ebab`).
18. **The shadow option (after Round 5):** (f) with one target is phone Low's default. It ran 28-29 ms on the Xiaomi
    and keeps the kaiju's crisp own shadow, which matters for readability. Settled by v2, whom the owner asked to settle
    the open questions; no pick came back from the Mac. The renderer ships all three files (`_lean`,
    `_lean_unshadowed`, `_lean_spot`), so v2 can switch per device class later. The candidate's guard: the phone frame
    at 33 ms or less with the phone post, the registers, the cold compile, and the Mac's check.
19. **Degrade, don't refuse (during the build):** a lean frame with the sun's shadow off, the spot's shadow on and more
    than one colour target (HBAO, SSR or FSR 3's motion bound) is not refused. Every lit batch in it draws with
    `production_model_lean_unshadowed.frag`, without the kaiju's shadow, and a line on stdout says so once a process
    (which frame, and that the kaiju's own-map shadow isn't drawn because `_lean_spot` has one colour target). v2's
    reason is decision 2, degrade and never fall back: a frame failing with `BTBH_GPU_INVALID_ARGUMENT` is worse for a
    host than a missing shadow. The bit's only refusal is the radiance cascades' (and a missing lean file's error).

What the decisions change in the proposal:
- **The shipping shadow option** is picked by Round 5's frame (decision 5), with A as the fallback only.
- **The kaiju's own map through PCF** is part of phase 1, since (f) needs it.
- **Round 5 runs with the phone post** and judges the whole frame against 33 ms. `lean_l0` and `lean_points` leave it.
- **The phone guard** gates on the frame, not only on `main_ms`.

## Phases

1. **Phase 0, done:** the Mac's render-scale run (Item 6) and Round 5 (diag `f5d0b855`, "Round 5 results"). (f) with
   one target (28-29 ms) and B (29-30 ms) both meet the 33 ms frame. **Picked: (f) with one target** (decision 18).
2. **Phase 1:** the lean tier as above, for 0.24.0, with the picked option's files and body shadows. About 8-9.5
   days with (f) with one target, or 7.5-8 with B. Then the phone guard (the frame at 33 ms or less, against Round 5's
   number) and the Mac's check.
3. **Alongside, on v2's side:** the phone post's LINEAR upscale and AA off (decision 14, now), a phone LOD bias
   (decision 17), the dev switches Round 5 needs, and the night and ice captures (decisions 6 and 7).
4. **Later, only if asked or measured:**
   - the point-light loop in the lean files (Question 6);
   - a one-target or a spot-only lean file (Question 8);
   - the renderer's lean post and lean lit particles (RFC 0023, Question 14).

## Phase 1 as built (feature/0.24.0-lean-tier)

Built on `feature/0.24.0-lean-tier` from `4ad8658e` (master's v0.23.0, `8a546618`, and this document) for 0.24.0. The
tier is as proposed, with (f) with one target picked (decision 18), all three files and decision 19's degrade. Where
the build departs from the text above, or settles what it left open, and why:

1. **One switch, three two-line files.** `BTBH_LEAN` (0 by default) in `model.frag` wraps the cuts, and
   `BTBH_LEAN_SPOT_ONLY` makes `_lean_spot`: the spot map's taps at the sun's slot, the sun's lookup compiled out,
   `SV_Target0` alone. `#error`s refuse what has no lean form (the omni map, the cover, the cascades). The five
   surfaces the lean files drop (`GLITTER_STATIC`, `WATER`, `GLITTER`, `GLINTS`, `PIXEL_WATER`) end their condition
   with `BTBH_LEAN_OUT`, `&& false` in the lean files and nothing in the others. `production_model_lean.frag` defines
   `BTBH_LEAN 1` and `BTBH_OMNI_SHADOWS 0`; `_lean_unshadowed` `BTBH_LEAN 1` and `BTBH_DIRECTIONAL_SHADOWS 0`;
   `_lean_spot` `BTBH_LEAN 1`, `BTBH_LEAN_SPOT_ONLY 1` and `BTBH_OMNI_SHADOWS 0`. `CMakeLists.txt` lists 113 shaders,
   and the three depend on `model.frag` and its includes, as the other scene shaders do.
2. **The files are Round 5's cuts.** Each was compiled in four steps, each step diffed with the SPIR-V ids taken out:
   - D0: the diagnostic's cut, recompiled here, gives the diagnostic build's file byte for byte;
   - D1: D0 without the never-taken keep-alive branch;
   - P1: the production file without the flat ice;
   - P0: the production file as built.

   | File | D0 → D1 | D1 → P1 | P1 → P0 |
   | --- | --- | --- | --- |
   | `_lean` (`lean_candidate`) | the keep-alive's 14 plain samples go | the bindings renumbered from 0 (8 unread textures and their samplers left undeclared), `MaterialPBR` member 42 (`shadow_filter_controls`, offset 3152) declared, and the sun map's `GetDimensions` reads the comparison binding (2 call sites) | the flat ice (+42 instructions) |
   | `_lean_unshadowed` (`lean_unshadowed`) | the keep-alive's 10 plain samples go | four world-detail resources left undeclared | the flat ice (+42) |
   | `_lean_spot` (`lean_color_only`) | the keep-alive's 13 plain samples and 2 comparison taps go | the bindings renumbered (8 unread textures and their samplers left undeclared), the spot map's comparison binding at t5, member 42 declared | the flat ice (+42) |

   Words and function instructions, D0 / D1 / P0:
   - `_lean`: 11,082 / 10,571 / 10,441 words, and 1,871 / 1,772 / 1,814 instructions (18 comparison taps);
   - `_lean_unshadowed`: 7,437 / 7,074 / 7,101 words, and 1,186 / 1,116 / 1,158 instructions;
   - `_lean_spot`: 8,381 / 7,874 / 7,740 words, and 1,321 / 1,223 / 1,265 instructions (4 taps).

   The full `production_model_2d_shadows.frag` has 72,480 words and 13,955 instructions; `_unshadowed` 46,336 and 9,001.
   P1's function code is D1's, instruction for instruction. The flat ice is the same 42-instruction block in the three.
3. **Resources:**
   - t0-t4 as in every scene shader: albedo, emission, normal, ORM and the BRDF lookup.
   - `_lean`: t5 the sun map's comparison binding (`LESS_OR_EQUAL`, linear) and t6 the dig mask: 7 samplers.
   - `_lean_spot`: t5 the spot map through the same comparison sampler, and t6 the dig mask: 7.
   - `_lean_unshadowed`: t5 the dig mask: 6.

   The full shaders' plain shadow maps (their slots 5-7) aren't bound. The cuts keep the `WorldDetailTable` block
   declared (set 3, binding 2), as Round 5's did, but read only the material block and the batch extension. The
   reflection says 2 uniform buffers, so the pipelines are made with 2, and a lean batch's table isn't pushed. The
   text above said "three uniform blocks declared": three are declared, two are read.
4. **Flat ice is the non-cover base's,** added in `model.frag`'s surface switch (`btbh_ice_defaults`, from
   `production_cover.hlsli`): the albedo times 1 plus `surface_parameters0.z`, clamped at 1, a flat normal, and ORM
   (1, `surface_parameters1.z`, 0). Where they are 0, ICE's defaults: a 0.5 lift and 0.06 roughness. Its roughness is
   its own, not scaled by the batch's factor, as the cover variants' still ice; its occlusion takes the batch's
   factor. The glass pattern's F0 rule and the shader's own `REFRACT` discard stay, as in the measured cut. The C side
   doesn't draw a `REFRACT` batch at all and makes no refraction copy in a lean frame.
5. **The sun's tent:** `_lean` always takes the comparison taps (`tent_shadow_visibility_pcf`). `SOFT` and `TENT` draw
   as `TENT_PCF`, and the map's size is read from the comparison binding: the same texture.
6. **The spot's share in `_lean_spot`:** `spot_occluder_shadow_strength` times the spot map's shadow, through 2 x 2
   comparison taps on the 1024 map (`spot_shadow_visibility_pcf`, the diagnostic's `btbh_diag_pcf_spot_visibility`).
   It drops the occluder's distance test and its gather, so the reach only has to be above 0. It is 0 when the
   spot's shadow is off and for a batch with `BTBH_GPU_SCENE_BATCH_RECEIVES_NO_SPOT_SHADOW`, as in the full shader.
7. **The pick, a frame's** (`btbh_gpu_scene_lean_set`):
   - the sun's shadow on: `_lean`;
   - the sun's off, the spot's 2D map on with an occluder share that can act (`spot_occluder_shadow_strength` and
     `spot_occluder_shadow_reach` above 0), and the opaque pass into one colour target (no HBAO, SSAO, SSR or FSR 3):
     `_lean_spot`;
   - anything else: `_lean_unshadowed`. That includes the spot in its omni mode (no lean file has the cube), a spot
     without the share (the lean files draw no spot light, so its map would darken nothing: since the review, L2), and
     decision 19's frame with more targets, which is said on stdout once a process.

   A render into a target and a present of views pick by their own targets and shadows. The share is read from the
   lightings the frame's views draw with: the call's, or a view's own in `present_views` and its prewarm, any of them
   with the share taking `_lean_spot` (since the delta review, D1). A view whose own share is 0 draws none in it: the
   shader takes each view's from its own uniforms. A prewarm picks as its frame, so it needs the frame's real share
   (D2).
8. **Pipelines:** `BTBHGPUSceneLeanPipelines`, allocated by the first lean frame or prewarm that needs one (a host
   that never sets the bit holds none and opens no lean file):
   - three sets, one for each file, in every vertex kind's array;
   - the depth prepass's twins;
   - `_lean_spot`'s set holds pipelines with one colour target only.

   Fast unlit batches, lit particles, the volumes and unlit transparent batches keep the full sets, so they draw as
   before. The lazy creation log names the lean pipelines by their files.
9. **Validation and the switch:** with the radiance cascades on, the bit fails the present, the present of views, a
   render into a target and the three prewarms with `BTBH_GPU_INVALID_ARGUMENT`. `BTBH_GPU_SCENE_LEAN=0` lifts that
   refusal (the frame draws the full shaders). `=1` leaves a frame with the cascades to the full shaders rather than
   refuse a post that didn't ask. The frame's own read of the switch never draws lean with the cascades, whatever the
   validation's read said (since the review, L3). The switch is 0.23.0's pattern: read by each present, render and
   prewarm; trailing spaces, tabs, CRs and LFs ignored; a line while it is set, again when what it does changes, at
   most 8 times a process. A missing lean file fails the frame or prewarm, naming the file. A file that loads is read
   once a path (any shader format); a missing one is looked for again by each frame until it is there.
10. **The cost log:** `tier=lean` ends the frame's line, the pass frame's (`BTBH_GPU_COST_PASSES`) and a render into a
    target's (`BTBH_GPU_COST_TARGET`). The window's frame notes it once the present has committed its frame, and a
    dropped or failed frame clears it, so a later canvas-only frame's line never carries it (since the review, L1).
11. **A test hook moved:** `btbh_gpu_scene_set_shadow_compare_test`'s depth texture, cleared to 0, is now the window's
    sun map size instead of 4 x 4. `_lean` reads the map's size from its comparison binding, and a 4 x 4 map made its
    bias too large to shadow anything. 0.23.0's smoke passes unchanged.
12. **The flags smoke doesn't render with the bit** (it only checks that bit 6 is the unknown one), so no identity
    smoke draws a lean frame.
13. **Measured** (Windows, Vulkan, RTX 3070 Ti):
    - **Checks:** `check.ps1` 61/61 (113 shaders), the Swift suite 306 tests (2 skipped, 0 failures; two shader-text
      checks updated for the lean code), clang 19.1.5 `-Wall -Wextra -Wpedantic -Werror` natively and as `__APPLE__`
      on the touched tests: clean.
    - **Identity:** against 0.16.0's reference images, in the four modes, through `present_views`, and plain and verify
      with the cost log and its pass frames: 421 images each, 0 px different, 0 run-verify mismatches. The views smoke
      passes in the four modes.
    - **Shader bytes against 0.23.0** (this machine's build of `8a546618`): 330 of 333 files the same in SPIR-V, MSL and
      reflection. The 3 that differ are FSR 3's MSL files, which differ from build to build.
    - **`btbh_gpu_scene_lean_smoke`:**
      - kept features: 0 levels from the full shader in all three files;
      - the sun's PCF: 0 from the full shader's `TENT_PCF` frame, at most 1 level from `TENT` (6-15 texels);
      - (c), the skinned body in the sun's map: 3,722 shadow texels, 0 levels;
      - (f), the kaiju's own map: 471 shadow texels, at most 1 level (4 texels);
      - L1: 0 levels from the CPU's reference at six normals;
      - the cut-off's and the dig mask's holes: the same texels;
      - every degrade: the same bytes;
      - decision 19's frame: the spot-off frame's bytes, the line once, and no `_lean_spot` pipeline among the 27 made.
    - **The cost** (the frame bench, the Deck preset with v2's Low sun map, `TENT_PCF`; two windows of one process, 50
      rounds of 16 frames, both orders twice, under the perf lock): the main pass 0.766-0.786 ms with the full
      shaders, 0.699-0.711 with the lean ones. The medians of the rounds' differences are -0.065 to -0.075 ms (about
      9 %), against +0.002 for two full windows. The CPU (`BTBH_FRAME_BENCH_CPU=1`, both orders twice): `prepare`
      0.061-0.063 ms against 0.063-0.064, and the present 0.75-0.82 against 0.81-0.83, within the runs' spread.
14. **Not measured here:** the phone with these files (the phone guard, "Platforms and testing" 3) and Metal (the
    Mac's `check.sh`: the first run of the lean files' MSL and of the taps there).
15. **After the independent review** (0 high, 0 medium, 9 low; fixed in `c2b3356f`, `90191555`, `e7ed7a07` and the
    docs' commit):
    - **L1:** the window frame's `tier=lean` is noted once its present has committed the frame, and
      `btbh_gpu_cost_abandon_frame` clears it: a dropped or failed lean present, then a canvas-only frame, gives a line
      without it. The smoke's `_cost_log` run checks it, and fails on 2b2334bd's behaviour (a mutant: the dropped
      frame's canvas line said `tier=lean`).
    - **L2:** `_lean_spot` only with an occluder share that can act (item 7). A spot without one draws with
      `_lean_unshadowed`, which the smoke shows through the lazy creation log.
    - **L3:** `btbh_gpu_scene_lean_tier` returns `flag && !cascades` when the switch is unset or not recognised, so
      a frame never draws lean with the cascades, whatever the validation's own read of the switch said.
    - **L4:** each degrade case asserts that the full shaders draw the feature: 1,009 to 12,077 texels apart. The
      omni case has a lit spot and its six faces (it was vacuous: no spot energy), and the spot light is a case of its
      own. Flat ice's full guard compares the ice against its unlifted batch. No case had to be dropped.
    - **L5:** the kept features run on a window of their own, whose lazy creation log names the lean file each case
      drew with, and no other lean or full lit file.
    - **L6:** `btbh_gpu_scene_lean_smoke_runs_verify` (CMake's `_verify_smoke` list), the main window's run report
      checked: 0 mismatches.
    - **L7:** a window's lean present (160 x 90, copied out) is the same scene rendered into a target of its size, to
      the byte (0 of 14,400 texels), with `_lean` and `_lean_spot`; it differs from the full present. FSR 3, in the
      `_cost_log` run: a lean prewarm with FSR 3's post made 58 objects (`_lean`) and 8 ((f), degraded: its line says
      6 colour targets, FSR 3), and 4 lean frames after it drew, made 0, and said `tier=lean`.
    - **L8, L9:** lines over 120 rewrapped (this item 5, `CMakeLists.txt`, the smoke, `_lean_unshadowed`'s comment;
      the lean files' outputs unchanged); the docs say a missing lean file is looked for again by each frame, ICE's
      defaults, clamp and occlusion, and the present of views among the refusals.
    - **Checks:** `check.ps1` 63/63; the Swift suite 306 tests (2 skipped, 0 failures); clang clean natively and as
      `__APPLE__`; identity again in the four modes, through `present_views` and with the cost log: 421 images each,
      0 px different, 0 run-verify mismatches, no line with `tier=lean`; the views smoke in the four modes; the
      shaders: 330 of 333 files as 0.23.0's (FSR 3's three MSL files apart), the three lean files byte for byte
      2b2334bd's.
16. **After the delta review** (of `14503c32`: 0 high, 1 medium, 3 low; fixed in `af0b588d`, `56c478f4` and the
    docs' commit):
    - **D1 (medium):** L2's pick read the share from the call's lighting alone, so a lean `present_views` whose
      views carry the share while the call's lighting has none drew `_lean_unshadowed` in every view, without the
      kaiju's shadow. `btbh_gpu_scene_lean_spot_share` now takes any lighting the views draw with (item 7), in
      presents and in the views' prewarm. The smoke's views check:
      - the call's share 0 and the views' 0.8 draws `_lean_spot` (the lazy creation log), 682 texels apart from the
        spot-off frame;
      - the call's 0.8 and the views' 0 draws `_lean_unshadowed`, the spot-off frame's bytes;
      - a view with the share beside one without: the first half 290 texels apart from the spot-off frame (and the
        both-shares frame's), the second half the spot-off frame's (its share 0 in the shader);
      - a lean prewarm of the views with their share makes 47 objects, and their frame makes 0 after it.

      It fails on the call-only pick (a mutant: the reverse case made a `_lean_spot` pipeline).
    - **D2:** the header and the CHANGELOG tell hosts that a lean prewarm picks as its frame, so it needs the spot's
      real share, not 0 placeholders.
    - **D3:** each FSR 3 lean present in the `_cost_log` run asserts that its report's `upscale_mode` is FSR 3 (4 of
      4).
    - **D4:** the smoke's header comment and three CHANGELOG fragments rewrapped, the words kept.
    - **Checks:** `check.ps1` 63/63; the Swift suite 306 tests (2 skipped, 0 failures); clang clean natively and as
      `__APPLE__`; identity again (the ten runs): 421 images each, 0 px different, 0 run-verify mismatches, no line
      with `tier=lean`; the views smoke in the four modes; the shaders as after item 15 (330 of 333 as 0.23.0's, the
      lean files 2b2334bd's).

## Phase 2 (0.25.0)

Phase 1 left the lean files with an L1 ambient, dry, and without the surface patterns. On the phone, v2 found the
ground warmer and plainer than the full shaders' and dusk orange, the storm dry, and glass about twice as bright (the
lean files skipped `apply_surface_detail`, so glass lost its x 0.5 diffuse and its frames). Phase 2 measured what
comes back at what cost, in two diagnostic rounds on `_lean_spot` (phone Low's file), and builds v2's pick into all
three lean files, with v2's two asks after it. Built on `feature/0.25.0-lean-look`, from master `e5a23bcf` (v0.24.0
and CONSUMERS).

### Round 6 (`diag/lean-round6`, `7e08b9e4`)

Six `_lean_spot` variants, each a part of the full shader more (`BTBH_LEAN_R6` 1-6), swapped in by
`BTBH_GPU_DIAG_MODEL_FS=lean_spot_r6_<n>`:

| Step | Adds | Function instructions (SPIR-V; `_lean_spot` 1,265) | Phone, hot: Δ main by day / wet night; registers |
| --- | --- | --- | --- |
| 1 | the L2 ambient (all nine SH coefficients, diffuse) | 1,303 | +0.0; 13 |
| 2 | 1 + an L1 SH reflection times the specular occlusion | 1,343 | +0.9; 15 |
| 3 | 2 + the wetness's darkening and gloss | 1,532 | +2.0 / +2.1; 15 |
| 4 | 3 + the rain's ripples | 1,900 | +5.1 / +6.8; **17** |
| 5 | 3 + the patterns' mean albedo (a closed form at the pixel's footprint) | 1,703 | +2.6 / +2.3; 15 |
| 6 | 5 + the street lamps | 1,859 | +3.1 / +6.6; 15 |

On the Windows desktop each step was within 0 levels of the full shader's own term (step 5's means within 1.5 levels).
On the phone (v2 and the Mac, Xiaomi 12X, hot, 41-44 °C, against 22.6 ms by day and 23.2-23.5 at a wet night) the
cold compiles were 88-143 ms. Step 4 failed v2's bar on registers (17 against 16) and cost; step 6 on cost (the lamps
+4.3 ms at a wet night). Dusk's orange went with step 2's reflection, the storm's sheen came back with step 3, and
glass came closer to the full shaders' with step 5.

### Round 7 (`diag/lean-round7`, `512ad945`)

Step 5 with its palette replaced by the surface detail baked at load: three layers of 512 x 512 RGBA8 with their mips
(4,194,300 bytes), drawn on the GPU by `production_detail_bake.frag` from the full shader's own pattern functions (moved
verbatim to `production_surface_detail.hlsli`), each level at its own footprint, so a trilinear sample is the full
shader's pattern averaged over the pixel. The tints are stored as their coefficients in x, so filtering them is exact.
On the desktop the close-ups were within 1-6 levels of the full shader (step 5: 4-35), the means within 0.07-1.68
levels, and the glass's shimmer fell by 45 % and the paving's by 20 %. On the phone (hot): +1.2 ms main over step 5 (4x
anisotropic +1.8), 15 full and 25 half registers, 1,755 instructions, a cold compile of 147 / 136 ms (median / least),
and a bake of 254-289 ms. No glass weave at a distance, the paving still frame to frame; aniso gained little.

### Decisions (v2, 2026-11-30, after Rounds 6 and 7)

20. **The lean look for 0.25.0 is Round 6's step 5 with Round 7's bake, trilinear:** the L2 ambient (diffuse), the L1
    SH reflection with the specular occlusion, the wetness's darkening and gloss, and the surface detail from the baked
    array, sampled trilinear. No ripples and no lamps (steps 4 and 6). All three lean files take it, so the look
    stays alike where v2 draws `_lean_unshadowed` (the v1 cards' arena previews) and `_lean`. The phone guard measures
    all three; only `_lean_spot`'s numbers come from the rounds.
21. **The bake is production.** The renderer bakes the array the first time a lean frame or prewarm makes a lean
    pipeline in a window runtime, binds it after the dig mask, and releases it with the runtime. A host that never
    sets the bit bakes nothing, makes no bake pipeline and opens no bake shader. The first bake in a process says on
    stdout what it baked. A missing bake shader fails the lean frame with `BTBH_GPU_INVALID_ARGUMENT` naming it, as a
    missing lean file does.
22. **v2's ask 1: break the paving's grid.** At a distance the paving's tile (8 x 8 cells, every 4 of v2's units) read
    as a regular grid across plazas and wide streets. The tile's sampling varies per block, a hash of the block picking
    the transform, with no extra layer or fetch and the cold compile kept flat. Block borders must fall on joints (no
    slab cut), and the level comes from the continuous position (no coarse level at a border).
23. **v2's ask 2: a partial ambient share for the kaiju's occluder** (Round 6 found the kaiju's night shadow losing
    contrast once the ambient came back: `SUN_ONLY` takes the sun alone, which is weak at night). A new float in the
    scene lighting, `spot_occluder_ambient_share` (0 to 1): with `BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY` the occluder's
    share also takes that much of the ambient diffuse and reflection; without it everything dims fully, as before.
    In the full shaders and the lean files; 0 draws as before, to the byte. v2 sets about 0.5-0.6 at night and in
    storms, 0.1-0.2 by day.
24. **The airborne kaiju:** a full ambient share throws a hard silhouette along the light, detached from the body, when
    the kaiju leaps. The host fades `spot_occluder_ambient_share` with the occluder's height above the ground, which
    it knows; the lean files then need no depth read and no sampler. v2: share x (1 - height / the leap's peak),
    clamped.
25. **Two small items from v2:** a frozen frame's cost line (`present_frozen` with a fresh scene in v2) says
    `tier=lean` when its scene drew lean; the lazy creation log's printed `prewarm=` becomes `prewarm_covers=` (it
    read as "made by a prewarm"; it means a prewarm would have made it).

### Phase 2 as built (`feature/0.25.0-lean-look`)

Where the build departs from the decisions above, or settles what they left open, and why:

1. **One look for the three files.** The look's code sits in `model.frag` where the cuts were, under `BTBH_LEAN`, with
   no switch of its own: the ambient block (the full shader's `evaluate_irradiance_sh`, and the L1 reflection with
   `specular_occlusion`, as Round 6's step 2), `apply_surface_wetness` without its lean cut, and
   `btbh_lean_surface_detail` (Round 7's `btbh_r7_baked_detail`) after `apply_surface` in the lean branch. Compiled
   without the paving's blocks and the share, `_lean_spot` has r7's function code, instruction for instruction
   (1,798): only names and bindings differ.
2. **The resources:** the baked array (`Texture2DArray`) and its sampler after the dig mask: slot 7 in `_lean` and
   `_lean_spot` (8 samplers), 6 in `_lean_unshadowed` (7). The pipelines take the counts
   (`btbh_gpu_scene_lean_sampler_count`), and every lean batch binds the device's array (item 3).
3. **The bake** (`btbh_gpu_scene_lean_detail_bake`) is Round 7's, without its switch, and once a device (after the
   review, item 14: decision 21 said "in a window runtime"): called by `btbh_gpu_scene_ensure_model_pipeline` before a
   runtime's first lean pipeline (a frame's or a prewarm's; before the lean sets are made, so a failed bake leaves
   none), it gives the runtime the device's array (`BTBHGPUDevice.lean_detail_texture` and `_sampler`, counted in
   `lean_detail_users`), baking it first if the device has none: `production_detail_bake.frag` beside the lean file
   and the call's own post vertex shader, 30 draws in a command buffer of its own that it waits for, the array and a
   trilinear, repeat-wrapped sampler. Every runtime that draws lean on the device (the window's, its render into a
   target's, its target views') shares it and gives it back with the scene; the last one, or the device's shutdown,
   releases it. So v2's two runtimes at phone Low (the window's, and the V1 cards' pictures' aside runtime) bake once:
   about 0.27 s and 4.19 MB less on the phone. The once-a-process line is an atomic flag. Until the device has baked,
   the frame's lean check (`btbh_gpu_scene_check_lean_shader`) reads both shaders through the runtime's shader-check
   cache and fails the frame or prewarm, naming the missing one; once baked it reads neither. The check also refuses
   a SPIR-V lean file that names its resources but not `lean_detail_texture` (0.24.0's, say, left beside the new
   bake shader), naming it, rather than draw the old look; a module stripped of every name (OpName) isn't refused,
   since it can't be told apart (after the delta review), and a metallib is taken by its name alone. The device's
   array and its count aren't atomic or locked: the renderer presents a device's windows from one thread, and a
   frame thread (RFC 0015) must bake, take and give it back under a lock of the device's.
4. **The paving's blocks** (`btbh_lean_paving_sample`): the running bond's symmetries are the translations by
   (dx, dy) cells with dx and dy of the same parity, the mirror along the rows (x to -x, with an even shift), and the
   mirror across them (the rows' order reversed, with an odd shift); a quarter turn isn't one, since the slabs are 2 x
   1 along the rows. A straight border across the rows cuts every other row's slabs (an odd row's slabs straddle
   x = 8k), so a block is the tile's 32 whole slabs: its odd rows start a cell to the left. Seven bits of a hash of the
   block (three integer multiplies, `btbh_detail_hash`'s first steps; 0 for block (0, 0), which draws the tile as baked)
   pick the mirrors (2), the row offset (0-7) and the cell offset (0-7, its parity set by the row offset and the
   mirror across): 128 transforms. Every one maps the bond onto itself, so the joints stay the world's and no slab is
   cut at a border; the slabs' shades and the relief's grain are the tile's, in another order. Applied to the cell
   position less the block's origin (precision far from the origin).
5. **The paving's level:** `SampleLevel` with the level the sampler would take at the untransformed position:
   `0.5 log2(max(|dxz|², |dyz|²) (64 z)²)` plus the texture LOD bias, from the position derivatives `shade_fragment`
   takes already (so no derivative instruction is added). The mirrors and offsets don't change it, so a quad across a
   border takes the level its neighbours take. `SampleGrad` was the other way; Adreno's explicit-gradient sampling is
   reported slow (Round 7's decision 10), and an ALU level costs a few instructions. The other patterns keep Round 7's
   `SampleBias`.
6. **The share's place:** the float that was `ibl_reserved[0]` (byte 364), the IBL block's last reserved float, as
   `surface_wetness` and `window_glow` took that block's floats before (since 0.10.0 the lighting's free bytes went the
   same way: `particle_shadow`, `spot_occluder_flags`); the struct keeps its 3,340 bytes. Validated as
   `spot_occluder_shadow_strength` is (finite, 0 to 1), read per view, written to the fragment block's
   `secondary_directional_shadow_controls.w`, which was 0, beside the occluder's flags in `.z`.
7. **The share in the shader:** right after the occluder's share, `ambient_diffuse_lighting` and
   `ambient_specular_lighting` take `1 - share x spot_occluder_ambient_share` with `SUN_ONLY` (1 without it), before
   they make the lighting; the `SUN_ONLY` and plain paths below are as before. At 0 the factor is exactly 1, so the
   frame is 0.24.0's to the byte. The ambient's targets (HBAO's and the reflections' resolve) take the dimmed values, so
   their resolve dims what the colour dims. The files without the shadow block (the unshadowed full shaders,
   `_lean_unshadowed`) don't have it. In `_lean` (no occluder: `spot_occluder` is 0) it compiled at first to 2
   instructions, since IEEE rules don't fold 0 x w; after the review it is compiled out of that file
   (`#if !BTBH_LEAN || BTBH_LEAN_SPOT_ONLY`), the factor having been exactly 1 there, so `_lean` draws the same bytes.
8. **The frozen frame:** `btbh_gpu_window_capture_pending_scene_texture` submits the scene outside the canvas but
   leaves it the window's pending frame, whose line the canvas prints; it now keeps the frame's tier across the cost
   state it drops. `btbh_gpu_window_copy_pending_scene_texture` takes the scene from the canvas, and its canvas-only
   line still says nothing (0.24.0's L1).
9. **`prewarm_covers=`** in the lazy creation log's SDL_Log line and the stage bench's `STAGE lazy` line; the earlier
   CHANGELOG entries keep the key they shipped with.
10. **The Swift layer** takes no new property: it doesn't expose `spot_occluder_flags`, so a Swift host's occluder
    never has `SUN_ONLY` and the share would do nothing. Its lighting starts zeroed, so the share is 0.
11. **Tests:** the lean look has a smoke of its own (`btbh_gpu_scene_lean_look_smoke`), carrying Round 6's and 7's
    checks into production with the three files, the blocks and the share. The lean smoke's L1 check retires (L2 takes
    its place), its degrades follow the look, and its cost-log run checks the frozen frame. Each new paving and share
    check, and the frozen frame's, fails on a mutant (item 12). Two of them came from mutants that passed at first:
    the seams' views sit a pixel off the cells (aligned, the borders ran between 2 x 2 quads, and a level taken from
    the transformed position's own derivatives drew the same), and since a border across a slab moves no joint, a
    whole-slab check compares each slab's two halves (straight borders had passed the joints-alone check).

12. **Measured** (Windows, Vulkan, RTX 3070 Ti; the CHANGELOG's 0.25.0 block has the details):
    - **Checks:** `check.ps1` 64/64 (114 shaders), the Swift suite 306 tests (2 skipped, 0 failures), clang clean
      natively and as `__APPLE__`; identity against 0.24.0 in the ten runs (the four modes, through `present_views`,
      with the cost log): 421 images each, 0 px different, 0 run-verify mismatches, no `tier=lean` and no bake; the
      views smoke in the four modes. 311 of the 339 shader files are 0.24.0's bytes (the 28 others: FSR 3's three MSL
      files, the eight full shaders with the shadow block for the share, the three lean files), and `_lean_spot`
      compiled without the blocks and the share is r7's code.
    - **The bake:** 1.2-14 ms with the driver's pipeline cache warm, 66-114 ms cold (Round 7's phone: 254-289 ms).
    - **The look against the full shaders** (the look smoke), in each of the three files: the L2 ambient at six
      normals, the L1 reflection and the wet and dry ground 0 levels apart; the rain not drawn; the wet paving darker
      and its highlight 160 levels above the median against 116 dry (the full shader's 160 and 121); the bake up close
      within Round 7's bounds (1-11 levels near the origin); in `_lean_spot` the means over large surfaces 0.00-1.68
      levels apart, and the shimmer below the full shader's (glass -45 %, paving -10 %).
    - **The paving's blocks:** with the joints alone (x 0, a pixel off the cells so that the borders cross 2 x 2
      quads) the lean frame is within 1-3 levels of the full shader at 64, 16 and 4 pixels a cell, and its texels on
      the blocks' borders are no further from it than the others (mean 0.000-0.139 against 0.008-0.433). Each slab's
      two halves are as alike as the full shader's (the largest step 8.7 levels against 10.7). The tile's period: the
      autocorrelation at 8 cells (4 of v2's units) stands -0.009 to +0.013 above the lattice's own lags, as the full
      shader's (-0.005 to +0.003), where Round 7's sampling stood +0.148 to +0.188 (the grid v2 saw). Mutants fail
      these checks: no blocks (the period), straight borders (whole slabs: 133.5), a broken offset parity and a level
      from the transformed position's own derivatives (the seams: 27 and 26.5 levels).
    - **The ambient share:** the full shader and `_lean_spot` alike keep 0.600 and 0.200 of the ambient in the
      shadow at 0.5 and 1 (the occluder's share 0.8), touch nothing outside it, take the ambient alone with the sun
      on, change nothing without `SUN_ONLY`, and leave the fill out (share 1 with `SUN_ONLY` brighter than without it
      by the fill's 0.8). `_lean` and `_lean_unshadowed`: no change.
    - **Sizes** (`_lean_spot`): r7's 1,798 function instructions, 1,863 built (+57 the blocks, +8 the share); `_lean`
      2,409 and `_lean_unshadowed` 1,751 (from 1,814 and 1,158); the full shaders with the shadow block +8 each (the
      share), the others unchanged. No sample, loop or branch added past r7's.
    - **The cost** (the frame bench's `main_ms`, the Deck preset, `_lean`, against 0.24.0's lean files in the same
      process): +0.002 to +0.003 ms on the bench's own scene, which draws no baked pattern, and +0.018 to +0.021 ms
      (about 2.5 %) with v2's glass and wet paving. The phone's is Round 7's +1.2 ms main over step 5.
13. **Not measured here:** the phone and Metal (the Mac's `check.sh`). The phone guard: the frame, main and registers
    of all three lean files; the full shaders' 36 / 38 registers with the share 0; the bake's time on the stdout line
    (once a device now); captures of the paving at a distance and of the kaiju's night shadow with the share. Its
    cold compile of `_lean_spot` and `_lean_unshadowed` is a release gate (item 14): at most about 0.15 s each.
14. **After the independent review** (0 high, 1 medium, 7 low; `b440f85f`, `d9d044e5`, `962ea02e` and the docs'
    commit):
    - **M1 (medium):** only r7 was compiled on the phone (1,798 instructions: 147 / 136 ms against about 0.15 s), and
      both phone Low files are at that size or over it: `_lean_spot` 1,863 (+47 % on 0.24.0), `_lean_unshadowed`
      1,751 (+51 %; the V1 cards' pictures), `_lean` 2,407 (+33 %). The guard's cold compile of the first two is a
      release gate. Where each file's instructions come from, each feature added in turn from 0.24.0's look:

      | Feature | `_lean_spot` | `_lean_unshadowed` | `_lean` |
      | --- | ---: | ---: | ---: |
      | 0.24.0 | 1,265 | 1,158 | 1,814 |
      | + L2 ambient | +38 | +38 | +38 |
      | + L1 reflection | +40 | +43 | +43 |
      | + wetness | +189 | +189 | +189 |
      | + the baked detail's sampling | +266 | +266 | +266 |
      | + the paving's blocks | +57 | +57 | +57 |
      | + the share | +8 | 0 | 0 |

      Taken out of 0.25.0 alone: L2 -51, the reflection -41 to -43, the wetness -187, the baked detail with its
      blocks -323, the blocks -57, the share -8 (`_lean_spot`). If the phone misses, the baked detail and the wetness
      are the parts to weigh; a `_lean_unshadowed` without them would cost the cards' pictures the look's parity
      (decision 20), v2's call. The one cheap cut that leaves the pictures the same was taken: the share compiled out
      of `_lean` (item 7).
    - **L6:** the bake is once a device (item 3), not once a runtime as decision 21 put it: v2's window and its cards'
      aside runtime at phone Low would each have baked 4.19 MB for about 0.27 s.
    - **L1, L2, L7:** a stale SPIR-V lean file is refused, naming it; the bake draws with the call's post vertex
      shader; the array is taken before the lean sets are made (item 3).
    - **L3, L4:** item 7's `_lean` and the header's and CHANGELOG's slips. **L5:** the tests the CHANGELOG lists:
      the bake through every kind of runtime, a prewarm without the bake shader, the bake shader's reflection, the
      share with HBAO (which couldn't fail until the delta review, item 15), and a period check that fails the
      no-blocks mutant at v2's x too.
    - **Checks:** `check.ps1` 64/64, the Swift suite 306 tests (2 skipped, 0 failures), clang clean natively and as
      `__APPLE__`, identity in the ten runs (421 images each, 0 px different, 0 run-verify mismatches, no `tier=lean`
      and no bake line), the views smoke in the four modes; the shaders as the CHANGELOG says; every public struct the
      same size and alignment as at `e5a23bcf`.
15. **After the delta review** (of `7388be91`: 0 high, 0 medium, 3 low):
    - **DL1:** the share's HBAO check drew an open slab, where HBAO occludes nothing, so it couldn't fail. It now draws
      the kaiju's box, and over the texels fully in the shadow that HBAO darkens by 10 % or more it holds that share 0.5
      keeps 0.6 of the light with HBAO too, and that HBAO takes the same part at share 0.5 as at share 0 (104 texels
      fully in the shadow, 27 of them darkened 30.4 % by HBAO, where share 0.5 keeps 0.600 of the light with HBAO and
      HBAO takes 30.4 % at share 0.5 as at share 0; outside the shadow the share-0 frame's bytes). A mutant whose HBAO
      targets get the ambient from before the share fails it (it keeps 0.471 there, HBAO taking 38.4 % of the share-0.5
      light against 23.0 % of the share-0 light).
    - **DL2:** the stale-file refusal (item 3) skips a module stripped of every name, which it can't tell apart; a
      dug batch still needs the dig mask's name. The header says SPIR-V lean files keep their debug names.
    - **DL3:** two 121-column lines rewrapped; and item 3 notes that the device's array and its count aren't atomic.
    - **Checks:** `check.ps1` 64/64; clang 19 `-Werror` clean natively and as `__APPLE__` on the eight touched C files;
      identity in the plain and verify modes, each through `present_instances` and `present_views`: 421 images each, 0
      px different, 0 run-verify mismatches.
