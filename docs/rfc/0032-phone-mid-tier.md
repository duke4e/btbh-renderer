# RFC 0032: A phone mid tier on the lean files: lamp twins with the street lamps and point lights, the kaiju's spot shadow with AO, and the opaque pass into only the targets its frame reads

- **Status:** Built for 0.36.0 (2026-12-07) on `feature/0.36.0-phone-mid-tier` (from `release/0.35.0` at
  `a12d287d7`, which holds the 0.34.0 and 0.35.0 candidates). Phases 1a (lamps), 1b (`_lean_spot`'s targets) and 2
  (the opaque pass writes only the targets the frame's passes read) are built. The draft described phase 2 and gated it
  on a phone measurement; the coordinator brought it into 0.36.0 the same day with the Xiaomi's measurements of what
  the targets cost ("What the targets cost on the phone"). The coordinator's brief asked the implementer to decide the
  open questions and record them here ("Decisions"). An independent review of `572ea1bd9` found no blockers, one
  important finding (older scene shaders under a 0.36.0 core) and seven nits, all taken: decisions 25 to 28. Its delta
  review of `52d6edde8` found two nits, both taken in decision 25 (the cache's scope, a marker path too long). v2's
  gate A found 13 pixels of a contact HBAO night frame a level apart from the frame with every target: the compiler
  fused the other product of a sum there (decisions 29 to 31).
- **Requested by:** Be The Bullet Hell v2, through the coordinator (2026-12-07). Its phone (Xiaomi 12X, Adreno 650,
  Qualcomm's driver 512.502) can play only the lean tier (RFC 0022). v2 agreed to a lean-based mid tier and chose what
  phone Medium must add over Low, in this order: (1) the street lamps and point lights at night, (2) the kaiju's spot
  shadow together with AO, (3) at lower priority, the water and glints surfaces ("Not in this RFC").
- **v2's interim landing:** BTBH main `137a725c4` (n130) maps phone Medium and High to the lean tier on renderer 0.34.0,
  unchanged: Medium draws `_lean` (the sun's map at 1536, one colour target), High the same with HBAO (the sun's map
  at 2048, five targets). This RFC's phases are what it moves to.
- **Affects:**
  - Be The Bullet Hell v2 adopts it: `v2-platform/src/light.rs` (where it sets
    `BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS`: the new bit beside it on phone Medium) and its prewarm. Phases 1b and 2
    need nothing from it: its lamps and point lights are already in the lighting it hands every lean frame, and its
    posts pick the targets.
  - CHIMERA, Tyrian3D and Be The Bullet Hell (v1, Swift) change nothing. They draw no lean frame; phase 2 draws their
    frames to the byte, with fewer targets where they run the occlusion alone.
  - Additive, but for one documented behaviour change (phase 1b). One post bit (7, the last of `flags`), two caps,
    two `HAS_` macros, three debug switches, ten new shaders (164). Of the 154 existing shaders, 138 keep their bytes;
    the 16 scene files that write the auxiliary targets and aren't the cascades' gain phase 2's uniform branch.
- **Depends on:** RFC 0022 (phases 1 and 2: the lean files, their sets and the baked surface detail) and RFC 0028
  (the `_fade` twins every lean file has). RFC 0031's bake is unchanged.
- **Sources:** this repository at `a12d287d7` (every line number below is its, unless "as built" says otherwise); v2
  at BTBH `604898172` and `137a725c4`, paths under `v2/`, read only. Short names: `btbh_gpu.h` is
  `include/btbh_gpu/btbh_gpu.h`, `scene.c` `src/gpu/btbh_gpu_scene.c`, `model.frag`
  `shaders/gpu/production_model.frag.hlsl`.
- **Measurements:** the Mac's bisect on the Xiaomi (v2, 2026-12-07) and Mesa's Turnip as an A650 (indicative), both
  from the coordinator's brief; the Mac's measurements of the targets on the Xiaomi (R32, 2026-12-07, relayed by the
  coordinator); RFC 0022's Round 5 (`f5d0b855`) and Round 6 (`7e08b9e4`) on the phone. This PC's numbers (an RTX
  3070 Ti, Vulkan) are under "As built"; they don't transfer to the Adreno.
- **Number:** 0032 follows 0031.

## Summary

- **Phase 1a, lamps (opt-in):** a post bit, `BTBH_GPU_SCENE_POST_LEAN_LAMPS` (`1u << 7`). On a lean frame it draws
  every lit batch with the lean file's **lamp twin**: the same cut plus the full shaders' street lamps and point
  lights, unshadowed, through the full shaders' own functions (`evaluate_lamps`, `evaluate_point_lights`,
  `ease_point_light`: the same BRDF, falloff, colour and easing), and the lamp lens's glow at night.
  - Capped at compile time: the first `BTBH_GPU_SCENE_LEAN_MAX_LAMPS` (16) lamps and the first
    `BTBH_GPU_SCENE_LEAN_MAX_POINT_LIGHTS` (16) point lights. More are not refused: the rest aren't drawn, and stdout
    says so once a process.
  - The loops run on the frame's counts, so a frame without lamps runs none (a uniform branch). No texture read is
    added but the full shaders' own for the point lights on an unlit batch with a negative `normal_scale` (its relief
    from the albedo: four taps, behind that uniform condition). The lean frame without the bit draws as today, to the
    byte.
  - The bit alone picks the twins (not the lamp count), so the host's prewarm knows what the frame draws.
- **Phase 1b, the kaiju's shadow with AO (automatic):** a frame with the sun's shadow off, the spot's share on and more
  than one colour target (HBAO, SSAO, SSR or FSR 3) fell to `_lean_unshadowed` and dropped the kaiju's shadow
  (RFC 0022, decision 19). It now draws with `production_model_lean_spot_targets.frag`, `_lean_spot`'s cut that writes
  the targets, so HBAO and SSAO run with the kaiju's shadow. `_lean_spot` (one target) stays as it is, byte for byte:
  one output saved 5-6 ms on the phone (Round 5). `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0` restores the fall for A/B.
- **Phase 2, the targets the frame reads (automatic, both tiers):** the opaque pass writes the colour alone without a
  reader (as before); with the HBAO's contact mode alone (v2's High) the colour, ambient and normal (3 targets); with
  the HBAO's mode 1 or the SSAO alone those and the specular ambient (4); with the reflections, the cascades or FSR 3
  all five or six, as before. The pixels are the same to the byte on this PC, but in one rare case (decision 30).
  Phase 1b's file takes the same sets, so the kaiju's frame with the contact HBAO writes three targets.
  `BTBH_GPU_SCENE_READ_TARGETS=0` writes them all for A/B.
- **Files:** the lamp twins of `_lean`, `_lean_spot` and `_lean_unshadowed`, `_lean_spot_targets` and its lamp twin,
  each with its `_fade` twin: ten new shaders (154 to 164). Phase 2 adds no file.
- **Debug switches:** `BTBH_GPU_SCENE_LEAN_LAMPS`, `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS` and
  `BTBH_GPU_SCENE_READ_TARGETS`, read as `BTBH_GPU_SCENE_LEAN` is ("1" on, "0" off), so v2 can A/B each on the phone
  without a rebuild.

## Need

### What v2's phone can play

Its Medium and High presets draw the full scene shaders, and the opaque pass takes about 9x the lean tier's time at
800 x 450. The Mac's bisect on 2026-12-07 (fog night, Medium):

| Arm | main_ms |
|---|---|
| Medium | 279 |
| lamps 0 | 253 |
| sun off | 251 |
| day | 215 |
| all four off | 182 |
| lean | 21 |

Mesa's Turnip as an A650 (indicative):

| Shader | Instructions | Waves | Registers | Texture ops |
|---|---|---|---|---|
| `production_model_2d_shadows` | 7,803 | 4 | 32 | 188 |
| `_lean_spot` | 916 | 8 | 8 | 13 |
| `_lean` | 1,468 | 10 | 12 | 27 |
| `_unshadowed` | 3,446 | 14 | 9 | 16 |

The full tier's size is the cost. The Adreno runs both sides of divergent branches, so the full tier's switches save
little: with lamps, sun, night and its four options off it still takes 182 ms. A mid tier must start from the lean
files and add only what phone Medium asks for.

### What the targets cost on the phone

The Mac R32 on the Xiaomi 12X (Adreno 650), 2026-12-07: fog night, the classic camera, Medium (12 lamps), 800 x 450,
lockstep, 35-36 °C, the GPU capped at 490 MHz. The APK is v2 main `604898172` with a local patch that lets the lean
tier keep the sun, HBAO and SSR (in v2, SSAO is the same pass as HBAO). The file and the target count are from the
prewarm log.

| Arm | File, targets | frame ms | gpu ms | main ms |
|---|---|---|---|---|
| full-on | `_2d_shadows`, 5 | 320-324 | 292 | 260 |
| full-off (AO and SSR off) | `_2d_shadows`, 1 | 221 | 193 | 167 |
| full-noshadow | `_unshadowed`, 5 | 251 | 221 | 193 |
| lean-spot | `_lean_spot`, 1 | 69 | 44 | 19.3-20.0 |
| lean + HBAO + SSR (sun off) | `_lean_unshadowed`, 5 | 85 | 60 | 31.0 |
| lean-sun | `_lean`, 1 | 88 | 63 | 36.05 |
| lean-sun + HBAO | `_lean`, 5 | 104 | 77 | 50.25 (the AO pass 3.4) |
| lean-sun + SSR | `_lean`, 5 | 103 | 75 | 49.72 (the SSR pass 2.0) |

The shadow pass took 1.45 ms with the sun and 0.3-0.5 without; the volumes 8.4-10; the transparent pass and the post
the same in every arm.

- **M1, the targets:** the full tier into one target instead of five saves 93 ms of main; the lean tier into five
  instead of one adds 14 ms (36 to 50), whether HBAO or SSR is the reason. The same file draws both arms, so this is
  what the bound targets cost, apart from the file's outputs. After the shader itself, the five-target opaque pass is
  the biggest single cost.
- **M2, the full tier's shadows:** `_unshadowed` into five targets takes 193 ms against `_2d_shadows`' 260: the full
  tier's shadow paths cost about 67 ms.
- **M3, on top of `_lean_spot`** (20 ms of main): the lean sun's shadow (`_lean`) adds 16.5 ms of main and 1.1 ms of
  shadow pass; HBAO then adds 14.2 ms of main and its pass's 3.4 ms; or SSR adds 13.7 ms and its pass's 2.0 ms.
- So v2's phone Medium today (`_lean`, one target) is about 88 ms a frame, High (`_lean` with HBAO, five targets)
  about 104, Low (`_lean_spot`) 69. Most of High's step over Medium is the targets (M1), not the occlusion's pass.

### What the lean files lack that phone Medium wants

1. **The street lamps and point lights.** The lean files compile both loops out (`model.frag` 924-950: `count = 0u`
   in `evaluate_point_lights`; 1068-1113: in `evaluate_lamps`). A lean night is lit by the ambient and the sun
   alone, so v2's lamp-lit streets go dark and its fires and flashes light nothing.
2. **The kaiju's spot shadow with AO.** `_lean_spot` (the sun's shadow off, the spot's 2D map with an occluder share)
   writes one colour target. A frame with HBAO, SSAO, SSR or FSR 3 needs five (six under FSR 3), so it falls to
   `_lean_unshadowed`, drops the kaiju's shadow and says so once on stdout (`btbh_gpu_scene_lean_set`,
   `scene.c` 13896-13937). v2's Medium runs HBAO (`graphics.rs` 804-807), so phone Medium on the lean files would lose
   the kaiju's shadow, which RFC 0022 made a hard requirement.
3. **Targets nobody reads** (M1). Every frame with a reader writes all five targets (`auxiliary_geometry_outputs`),
   though the HBAO reads three of them at most and its contact mode two.

### The full tier's lamps

- **Data** (`BTBHGPUSceneLighting`, `btbh_gpu.h` 2090-2126): `lamp_count` (up to `BTBH_GPU_SCENE_MAX_LAMPS`, 40;
  more is refused), `lamp_core_radius`, and per lamp a position, a reach, a linear colour and an energy;
  `point_light_count` (up to `BTBH_GPU_SCENE_POINT_LIGHTS`, 32, silently clamped there) and per point light a
  position, a radius, a colour and an energy, with `point_light_ceiling`. The fragment uniforms already carry all of
  it on lean frames (`lamp_controls`, `lamp_position_reach[40]`, `lamp_color_energy[40]`, `point_light_count`,
  `point_lights[64]`; `model.frag` 284-291).
- **Lamps** (`evaluate_lamps`): a `[loop]` over the frame's lamps (the cap 40). A lamp beyond its reach is skipped;
  otherwise `fade = 1 - d²/r²` and `falloff = fade² core² / (d² + core²)` scale the sun's own BRDF
  (`evaluate_directional_light`: Burley diffuse and GGX) toward the lamp. So the surface's normal and roughness (its
  wetness) shape the light: soft pools on dry ground, glints and streaks on wet ground. Unshadowed.
- **Point lights** (`evaluate_point_lights`): diffuse, a linear falloff squared times a softened facing
  (`saturate(dot · 0.7 + 0.3)`), on lit surfaces times `albedo (1 - 0.7 metalness)` and eased under the ceiling
  (`ease_point_light`); on unlit surfaces they brighten the albedo (the same easing), with a relief from the albedo's
  brightness where `normal_scale` is negative. Unshadowed.
- **What rides on lamps:** the lamp lens's glow (surface detail pattern 6: `emission += albedo · surface_wetness.y ·
  light factor · 8`, `model.frag` 2486), which the lean files drop (`btbh_lean_surface_detail` returns for pattern 6).
  The glass's lit windows (pattern 5) take the same `surface_wetness.y` but aren't lamps: per-pane hashes that the
  baked array doesn't hold.
- **v2's use** (`main.rs` 7600-7725, `light_the_night`): lamps at dusk and night, the nearest standing ones to the
  camera's target first, clustered (2.6 cells); Low 8, Medium 12, High 16 (`graphics.rs` 804-807); reach 5 (more for
  a cluster), energy 8, core radius 0.35. Point lights: the end scene's, the kaiju's glow, the breath, the jets, the
  vortices, the fires (nearest first; Medium 8), the flashes, the ground fog's lights, then the neons (up to 8, added
  last in `visuals.rs` `light_mood`).
- **What lamps cost on the phone:** Round 6's step 6 put the full shaders' `evaluate_lamps` (the cap 40) into
  `_lean_spot`. The registers stayed at 15. It added 0.5 ms by day and 4.3 ms at a wet night with Low's 8 lamps.

### Who reads the opaque pass's targets

The opaque pass's outputs (`model.frag`'s `FragmentOutput`): 0 the colour, 1 the ambient (diffuse), 2 the normal
(RGBA8), 3 the specular ambient (its alpha the roughness), 4 the emission, 5 the motion (RG16F, FSR 3). The others are
the scene colour's format (RGBA16F where it can be a render target). Every reader, from its shader and its bindings
(`scene.c`):

| Reader | ambient (1) | normal (2) | specular ambient (3) | emission (4) | motion (5) |
|---|---|---|---|---|---|
| The HBAO's trace and denoise | | yes | | | |
| The HBAO's resolve, mode 1 (`ssao_contact` 0, no cascades) | rgb | yes | rgba | | |
| The HBAO's resolve, contact (mode 3, `ssao_contact` 1) or the cascades' contact (mode 2) | | yes | | rgb | |
| The HBAO's debug view (`ssao_debug_view`) | | yes | | | |
| The SSAO's passes | | yes | | | |
| The SSAO's resolve, mode 1 | rgb | yes | rgba | | |
| The SSAO's resolve under the cascades (mode 2) | | | | rgba | |
| The reflections (the SSAO's resolve, or the half-resolution passes) | a (with the reflectivity) | yes | rgba | a | |
| The radiance cascades | yes | yes | yes | yes | |
| FSR 3 | | | | | rg |

Nothing else reads them: the phone TAAU, the distortion, the refraction copy, the volumes, the bloom and the composite
read the colour and the depth. The emission's alpha marks unlit surfaces for the reflections
(`SSR_SURFACE_REFLECTIVITY`); the ambient's alpha carries the reflectivity then.

## Decisions

Decided by the implementer (the coordinator's brief: "decide open questions yourself, record them in the RFC's
Decisions"), phase 2's with the coordinator's measurements. v2 may overrule any of them.

### Phase 1a and 1b

1. **Lamps are a post bit, `BTBH_GPU_SCENE_POST_LEAN_LAMPS` (`1u << 7`), not a lighting field.** The tier is a post
   choice already (`LEAN_SCENE_SHADERS`, `LEAN_FX_CARDS`), and every call that takes a post (presents, views, renders
   into targets, the prewarms) takes it the same way. A lighting field would split the tier's choice between two
   structs, and views have their own lighting, so a frame's file would depend on which view's lighting asked. It is
   `flags`' last bit; the next post option takes `temporal_reserved[0]` as a second flags byte.
2. **The bit picks the lamp twins; the lamp count doesn't.** A frame with the bit draws the twins even with no lamp
   and no point light (its loops run zero times). The renderer could pick by count, but a flash by day (a point light)
   or dusk would then flip the frame's files, and each flip would make pipelines the prewarm didn't (a cold compile
   mid-game: 78-123 ms each on the phone). With the bit, the host decides (v2: phone Medium) and prewarms with it.
   The day's cost of the empty loops is what Round 6 measured by day (0.5 ms with 40 lamps compiled in); R3 measures
   it for the twins.
   **Revised in 0.38.0** ([RFC 0033](0033-lean-lamp-cost.md) phase 1a, "Phase 1a: as built"): R3 put the twins at
   5.0-6.5 ms by day for an unchanged picture, so the bit now allows the twins and the frame's lighting picks them. A
   lamp or point light among the first 16 that can add light draws every batch with the twins; `window_glow` alone
   draws only the lamp lens batches with them; any other frame draws the plain lean files, to the byte. A prewarm with
   the bit makes both blocks, so the flips this decision feared compile nothing. `BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT=0`
   restores this decision's rule.
3. **Without the lean tier the bit does nothing.** The full shaders draw lamps anyway. It isn't refused, so a host
   can keep it set while it switches tiers; on a full frame it changes nothing, to the byte. It is independent of
   `LEAN_FX_CARDS`, and refused with the radiance cascades only as the lean tier is (decision 19 of RFC 0022 stays).
4. **The full shaders' functions, not a cheaper copy.** The twins call `evaluate_lamps`, `evaluate_point_lights` and
   `ease_point_light` as the full shaders do, so a lamp-lit street reads as in the full tier: the same BRDF, falloff,
   colour and easing. Round 6 measured this code inside `_lean_spot` at 15 registers (unchanged). A cheaper lamp (a
   Lambert term without GGX) was considered: it would lose the wet street's glints, v2's reason for lamps through the
   BRDF. It can be offered later if the Xiaomi's numbers (R2) ask for it.
5. **The caps: 16 lamps and 16 point lights** (`BTBH_GPU_SCENE_LEAN_MAX_LAMPS`,
   `BTBH_GPU_SCENE_LEAN_MAX_POINT_LIGHTS`, in the shader as `min(count, 16)`).
   - Lamps: v2's Low uses 8, Medium 12 and High 16, so 16 draws every preset's lamps. The full tier's 40 would let a
     host put 2.5x High's worst case through a phone shader; Round 6 measured about 0.5 ms a lamp at a wet night.
   - Point lights: half the full tier's 32. v2's order puts the kaiju, its breath and jets, the fires (nearest first)
     and the flashes before the neons, so the first 16 are the ones that matter on a busy night. A point light costs a
     few ALU where it doesn't reach and a few more where it does: cheaper than a lamp, but not free on the phone.
   - The loop is dynamic, so the cap costs no registers; it bounds the worst case. Raising it later is a shader change
     under the same API (the macros' values grow).
6. **More than the caps: degrade, don't refuse** (RFC 0022's decision 2 and 19). The first 16 of each are drawn, the
   rest aren't, and a line on stdout says so once a process (the frame, the counts and the caps). The lighting's own
   limits are unchanged: more than 40 lamps is refused, point lights are clamped at 32.
7. **What the twins keep of the full tier's lamp look:** the lamps through the BRDF with the surface's normal map and
   its wetness's roughness; the point lights on lit and unlit surfaces (an unlit surface's relief from its albedo
   included); the easing under the ceiling; the lamp lens's glow at night (pattern 6: one multiply-add on the emission,
   no texture). **What they don't:** the full tier's procedural bump, world detail and rain ripples, which break the
   lamps' highlights on wet ground (the twins' streaks are smoother); the glass's lit windows (not lamps, and they need
   per-pane hashes); the dark scene's spot term on unlit surfaces and the spot light (the lean tier draws no spot
   light); shadows (lamps and point lights have none in the full tier either).
8. **Phase 1b is automatic** (the brief's recommendation). The fall was a documented limitation that only a lean frame
   with the sun's shadow off, the spot's share on and more targets met; v2 is the only lean host, and its phone Low
   never meets it. Every other frame stays byte for byte. `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0` restores the fall and
   its stdout line for A/B.
9. **A sibling file, not a change to `_lean_spot`.** `production_model_lean_spot_targets.frag` is `_lean_spot`'s cut
   (`BTBH_LEAN_SPOT_ONLY`) writing every output (`BTBH_LEAN_COLOR_ONLY 0`). `_lean_spot` keeps its one output (Round 5:
   5-6 ms on the phone) and its bytes; the renderer draws the sibling for every colour target variant of the new set
   (three to six, or the transparent pass's one or two), as `_lean` and `_lean_unshadowed` are drawn.
10. **The twins are siblings too.** Ten new files rather than a uniform switch in the old six: a switch compiled in
    would put the loops' code and registers in every lean frame (the Adreno runs both sides), and the six keep their
    phone measurements.
11. **Debug switches:** `BTBH_GPU_SCENE_LEAN_LAMPS` ("1" as with the bit, "0" as without) and
    `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS` ("0" the old fall, "1" the new set), read with SDL_getenv by each present, render
    into a target and prewarm, as `BTBH_GPU_SCENE_LEAN_FX` is. Another value is ignored. No stdout line of their own:
    the cost log and the lazy creation log name what a frame drew.
12. **The cost log:** a lean frame drawn with the twins ends its line with ` lamps=lean` after ` tier=lean`, as
    ` fx=lean` marks the FX cards' cut.
13. **Swift:** no API. The Swift layer never exposed the lean tier (v1 draws no lean frame). Swift's tests check the
    new constants as Swift imports them.

### Phase 2

14. **Built in 0.36.0, in both tiers, automatic.** M1 answered the draft's gate: on the lean tier the bound targets
    are 14 ms of High's 50 ms of main, on the full tier 93 ms. The mechanism is the same for every scene file, so both
    tiers take it. It is not opt-in: the pixels are the same to the byte (decision 18), so no host has a reason to
    keep the old targets but A/B (decision 19).
15. **The sets are prefixes of the outputs, four of them** (`BTBHGPUSceneTargetSet`, internal): COLOR (target 0),
    CONTACT (0-2), AO (0-3) and ALL (0-4, and 5 under FSR 3). SDL_GPU binds a pipeline's colour targets from 0 up, and
    a pipeline with fewer colour targets drops the trailing outputs, as the colour-only pipelines always have. So a
    set is a count, and only the readers' unions that are prefixes need a set of their own. The order of the outputs
    gives the occlusion its prefixes; the reflections need the emission's alpha (4), the cascades all four and FSR 3
    the motion (5), so they take ALL. Four sets, not 2^5 masks: two colour target variants more (eight to ten, decision
    20), and no file more.
16. **The contact HBAO's emission rides in the ambient target.** The contact resolve reads the normal and the
    emission's rgb, and the emission is target 4: without a change the contact set would be all five, and v2's High
    runs the contact mode (`visuals.rs` 1533: `ssao_enabled 2, ssao_contact 1`). On CONTACT's opaque pass the renderer
    sets `unlit_enabled` bit 10 (1024) without bit 7, and the scene files (not the cascades') copy the emission's rgb to
    the ambient target in `main` (a uniform branch); the contact resolve's emission slot binds the ambient target.
    That is what the cascades' files have done for KEEP_HBAO's contact mode since 0.12.0 (bits 7 and 10), so the
    resolve is unchanged. Nothing else on such a frame reads the ambient (decision 17). The alternative, moving the
    emission to output 1, would change every file's outputs and every reader's bindings for the same gain. The cost:
    16 files' bytes change (9 to 11 SPIR-V instructions each, a uniform branch and a copy), and the phone's `_lean`
    numbers (88 ms) should be taken again with them (R7).
17. **The frame's set is the union of its readers** (`btbh_gpu_scene_opaque_target_set`): COLOR without a reader;
    ALL with the temporal upscaler, the cascades or the reflections (or `BTBH_GPU_SCENE_READ_TARGETS=0`); else CONTACT
    for the HBAO's contact mode and AO for its mode 1 or the SSAO. The HBAO's debug view reads the normal alone and
    takes its mode's set. The transparent pass keeps its one or two targets.
18. **Exact, not close.** A target the frame leaves out is one no pass of it reads, so the pixels can't change; the
    contact mode's ambient carries exactly the emission's rgb, and a pixel no opaque draw covers holds the clears'
    rgb, 0 in both targets. The smoke checks it to the byte with the left-out targets poisoned
    (`btbh_gpu_window_scene_set_target_poison`, internal), in both tiers and both shadows, every reader's set. No pass
    reads a left-out target, but the compiler sees the pipeline's targets: v2's gate A found a sum it rounds
    otherwise when a target is left out (decisions 29-30).
19. **`BTBH_GPU_SCENE_READ_TARGETS=0`** writes all the targets as 0.35.0 did, for A/B on the phone; "1", unset or
    another value, the frame's set. Read with SDL_getenv by each present, render into a target and prewarm, trailing
    spaces, tabs, CRs and LFs ignored, as the other switches.
20. **The pipelines:** CONTACT and AO are colour target variants 8 and 9 of the scene's pipeline sets (0 to 7 as
    before: the auxiliary bit 1, the cascades 2, the temporal upscaler 4; the two new ones run with neither). Each
    pipeline is still made by the first batch or prewarm that needs it, so a frame makes only its set's; the slots
    (pointers) grow by a quarter ("As built", Memory).
21. **The prewarm makes the frame's set:** it computes the set from the same setup and post as the frame (the same
    function), so the frames after it make no pipeline. A host that switches the occlusion's mode (contact against
    mode 1) or the reflections prewarms each post, as for any other post change.
22. **Targets written that nothing reads, documented and kept:**
    - FSR 3 without the occlusion, the reflections and the cascades writes targets 1 to 4 for nothing: the motion is
      output 5, after them. Moving it to output 1 would change every file's outputs and the readers' bindings; FSR 3
      isn't a phone path. Noted as a later option (Questions).
    - The reflections without `SSR_SURFACE_REFLECTIVITY` read neither the ambient's rgb nor its alpha, nor the
      emission's rgb; with it, the ambient's rgb and the emission's rgb stay unread. Their set is ALL either way (the
      emission's alpha is target 4).
    - The HBAO's debug view reads the normal alone: CONTACT writes the ambient for nothing, AO the ambient and the
      specular ambient.
    - The smoke-only views of the targets (`btbh_gpu_window_scene_material_targets`, the cascades' debug textures)
      show an earlier frame's contents in a target the frame left out.
23. **Phase 1b takes the frame's set.** `_lean_spot_targets` writes every output and its pipeline binds the frame's
    set, so the kaiju's frame with the contact HBAO writes three targets, with mode 1 or the SSAO four, with the
    reflections or FSR 3 five or six. One file covers them (the set is the pipeline's, not the file's), as the
    coordinator asked ("`_lean_spot` with HBAO/SSAO should write only what HBAO/SSAO read").
24. **Not phase 2: the file's outputs.** Round 5 measured that a lean file's unbound outputs still cost (`_lean_spot`
    with six outputs into one target: 5-6 ms over the one-output file). Phase 2 drops bound targets (M1's part); files
    whose outputs match each set would take the rest, at three more files a lean file. Not built: it multiplies the
    files, and R7 says first what phase 2 leaves. The same holds for `_lean` and `_lean_unshadowed` into one target
    (v2's Medium): a one-output twin as `_lean_spot`'s (Questions).

### Review 1 (an independent review of `572ea1bd9`)

25. **A guard for older scene shaders (the review's I1).** A 0.35.0 scene file ignores bit 10, so under a 0.36.0 core a
    CONTACT frame would draw the contact resolve's kept light from the ambient light: no error, a wrong picture. With
    0.35.0's shaders and the marker added by hand (so that the guard passes), the smoke's sun frame is 2,217 texels
    off the frame with every target, by up to 29 levels, about as many texels as the contact HBAO itself darkens
    (2,466). The guard:
    - **What it checks:** whether `production_model_lean_spot_targets.frag` (`.spv` or `.metallib`) is beside the call's
      fragment shader (`btbh_gpu_scene_shaders_0360`).
    - **Cost:** one `SDL_GetPathInfo` per scene runtime (the window's, a render into a target's, a target view's) for
      the last fragment shader path it was asked with. The answer is kept, a miss too (the runtime keeps the fragment
      shader's path and format it last looked at, one entry: a runtime asked with two paths in turn looks again at
      each switch, which no host does). It is asked only by a frame that would take CONTACT or phase 1b's file, so no
      other frame pays even the path compare. No new file.
    - **A path too long:** a fragment shader path too long to keep counts as 0.36.0's, since its loads refuse it. One
      that fits but whose marker's path beside it doesn't counts as older (delta review D2): ALL, the pixels exact
      either way, only phase 2's saving lost on such a path.
    - **Without the marker** the frame takes ALL instead of CONTACT. That is 0.35.0's targets, which those shaders
      draw exactly. AO stays: it needs no shader change. One line on stdout, once a process.
    - **Prewarms and frames agree:** both ask in `btbh_gpu_scene_prepare_frame`, with the same runtime and path.

    **Why this marker:**
    - Every host builds the renderer's whole shader list, so every 0.36.0 set has the file:
      - v2 reads the list from the renderer's `CMakeLists.txt` (`v2/tools/build_shaders.py`, BTBH `3e80078a2`);
      - CHIMERA does the same (`tools/build_shaders.py`, RTS `81fec3e6`), though it draws no lean frame;
      - Tyrian3D builds the list in its CMake (`CMakeLists.txt` 51-83, `4a9c41aa`);
      - v1 is pinned at 0.5.1.

      So no host without lean frames loses CONTACT. A host that ships a subset without the file loses only phase 2's
      saving on contact frames, never a pixel.
    - **A marker inside the 16 changed files** was weighed and not taken:
      - **SPIR-V:** the renderer reads resource and block-member names (`BTBHGPUSceneShaderCheck`), so they would need
        a resource or member named only under phase 2's `#if`. That is a binding or layout change in 16 files, for a
        check.
      - **Metallibs and stripped SPIR-V:** a name can't be read in either (this renderer checks metallibs only for
        being there, and `has_names` marks a stripped module).
    - **A full-tier marker file** would be a new file.
    - **The file is phase 1b's own,** so decision 26's fallback and this guard ask one question.
    - **The gap:** a hand-mixed folder (0.36.0's file, older scene files) still passes. CHANGELOG's Known says so, and
      the stamp is the check.
26. **Phase 1b beside older shaders takes 0.35.0's fall (N6).** Before, its missing file failed the frame
    (`BTBH_GPU_INVALID_ARGUMENT`) where 0.35.0 had degraded with a line. It now draws `_lean_unshadowed` with 0.35.0's
    line and decision 25's. The lamp twins stay refused when missing: the host asked for them with the bit, which an
    older renderer refuses too.
27. **A batch the transparent pass draws takes only its colour-target pipeline (N3).** Every frame draws such a batch
    (`btbh_gpu_scene_uses_transparent_pass`, a refracting one too) in the transparent pass alone, into the colour
    target. 0.35.0 also made it an opaque-set pipeline, and so did `572ea1bd9` with phase 2's set. Nothing drew with
    it. The second `btbh_gpu_scene_ensure_model_pipeline` call, which passed `false` as the set (N4), is gone with it.
    The smoke's target sets now hold a glass cube. Their prewarms, then 0 objects made by presents, views and renders,
    check that no frame wants the other pipeline.
28. **The prewarm follows the readers (N1).** Since phase 2, `ssao_enabled`, `ssao_contact` and the reflections being on
    (all three of `ssr_intensity`, `ssr_max_roughness` and `ssr_max_distance` above 0) choose the opaque pass's
    pipelines. The header says it beside the per-pixel table, `ssr_intensity` and `ssao_contact`: a host that changes
    one at run time, an intensity faded to 0 included, prewarms the new post. v2 prewarms again on a gfx or reflections
    change (`game/present.rs` 148), and its moods' SSR values are all above 0.

### v2's gate A (`phone_high_night`)

v2's gate A on this PC (its adoption branch n147 at `5c48b78a0`, pinning `020969b67`): 26 of 27 scenes 0 px against
the base. `phone_high_night` (the lean High at night: `_lean`, the contact HBAO) had 13 pixels one level of green
lower on a dark wall, and 0 with `BTBH_GPU_SCENE_READ_TARGETS=0`.

29. **The compiler's rounding, not a reader.**
    - **No pass reads a left-out target.** Poisoned, they change no frame. The 13 pixels are the contact set's own
      opaque pass rounding the ambient light otherwise.
    - **The sum.** `shade_fragment`'s `lighting = ambient_diffuse_lighting + ambient_specular_lighting` adds two
      products, `irradiance * ambient_diffuse` and the SH reflection's `radiance * single_scattering`. NVIDIA's
      compiler fuses one of them into the add: the one with fewer other uses, the first on a tie. In the colour, all
      and AO sets that is the diffuse one. In the contact set it is the specular one, whose other use, target 3, the
      pipeline leaves out.
    - **Why the smoke missed it.** It shows only with the SH ambient (`ibl_enabled`): without it `radiance` is 0, and
      both roundings give the same bytes. The 84 frames had it off.
    - **The fix.** `radiance * single_scattering` is one multiply that a compiler may not fuse (SPIR-V NoContraction,
      `btbh_unfused_product`). Every set then fuses the diffuse product, as the colour, all and AO sets always did: the
      contact set's frames are theirs, and theirs are 0.35.0's. v2's `phone_high_night` (its gate A build, these
      shaders): the contact set against `BTBH_GPU_SCENE_READ_TARGETS=0` 0 px, against gate A's base capture 0 px; v2's
      32 scenes, the shaders before against after: 13 px in `phone_high_night` alone.
    - **DXC's `precise` reaches back.** It also marks the arithmetic of its operands, back through in-parameters: a
      plain `precise` (on the sum, or on the product through an in-parameter helper) marked 10 and 17 operations, far
      more of the file's arithmetic than the one product. The helper passes each operand through a function's
      out-parameter (`btbh_pass`), where the marking stops: one decoration, the functions' instructions as before.
      In MSL, SPIRV-Cross writes the product as `spvFMul`, `fma(a, b, 0)` in an `[[clang::optnone]]` function.
    - **Where.** The files whose sum takes the products as they are: `_unshadowed`, `_cover_unshadowed`, `_lean`,
      `_lean_unshadowed`, the lamp twins of the last two, and the six files' `_fade` twins (12). The cascades' files
      never draw the contact set, so they keep their bytes.
    - **Not taken: NoContraction on the add.** It rounds both products in every set, on any compiler, but it moved the
      colour, all and AO sets off 0.35.0's frames (v2's identity: 1 to 7 px in about 12 scenes).
30. **The keep files are left as they are (Known).** The full tier's files with the sun's or the spot's shadow
    (`production_model`, `_2d_shadows`, `_cover`, `_cover_2d_shadows`) and `_lean_spot_targets` multiply both terms by
    `spot_occluder_ambient_keep` before the sum. Unfusing either product there moved the all set's frames under the
    kaiju's share off 0.35.0's. Where the keep is exactly 1 (no share, or outside the occluder's shadow) every set
    agrees to the byte. Below 1, the contact set's frames are a unit in the last place of the half-float colour apart
    in a few texels: 56 texels in the smoke's 12 such frames of 1280 x 720, seldom a level after the tone map. On the
    phone that is the kaiju's frame under its ambient share with the contact HBAO.
31. **The check, and this PC's own noise.**
    - **What it draws.** The mid tier smoke draws 384 frames with the SH reflection: target_scene with `ibl_enabled`
      and a night sky's nine coefficients, a metal slab, a dark glossy wall and a metal cube. That is the three tiers,
      four lights (the sun's shadow, none, the kaiju's share with its ambient share at 0 and at 0.5), four frame kinds
      and four views, at 1280 x 720. It compares the half-float scene colour before the tone map, the set's frame
      against the frame with every target.
    - **Before and after the fix.** Before it, 699 texels were apart in the 20 contact frames of `_lean`,
      `_lean_unshadowed` and `_unshadowed`, up to 2 units. After it, 0, but decision 30's 24 frames.
    - **The driver's noise.** This PC's driver now and then draws a pipeline's frame again a unit in the last place
      apart, in a few texels, for a second or so, with nothing made and no call changed (0.14.2's Known, and the
      CHANGELOG's). Looping the same frames, it came under three of the four lights, in the plain lean files and their
      twins, with phase 2's sets and with every target. So a pair that differs is drawn again, up to 16 times 200 ms
      apart, and counts only when every try differs. The fused product differed on every try.
    - **One transfer buffer.** The read-backs share one transfer buffer. With one made and released for each, the
      process grew by its 7 MB a read-back: SDL's Vulkan backend frees released resources at a submit that takes a
      swapchain image, and these presents take none.

## Design

### Phasing

| Phase | What | Release |
|---|---|---|
| 1a | The lamp twins, the bit, the caps, the debug switch, the cost log's mark | 0.36.0 |
| 1b | `_lean_spot_targets` and its twins, the new set, the debug switch | 0.36.0 |
| 2 | The opaque pass writes only the targets the frame's passes read, both tiers, the debug switch | 0.36.0 |

### Phase 1a: the lamp twins

#### API

```c
enum {
    /* ... */
    BTBH_GPU_SCENE_POST_LEAN_FX_CARDS = 1u << 6,
    /* RFC 0032 (since 0.36.0): with BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS, the lean files' lamp twins: the street
       lamps and point lights, capped and unshadowed. */
    BTBH_GPU_SCENE_POST_LEAN_LAMPS = 1u << 7
};

/* Defined when BTBH_GPU_SCENE_POST_LEAN_LAMPS exists (RFC 0032, since 0.36.0). */
#define BTBH_GPU_SCENE_HAS_LEAN_LAMPS 1
/* The lamps and point lights the lean files' lamp twins draw: the first of the lighting's (RFC 0032). */
#define BTBH_GPU_SCENE_LEAN_MAX_LAMPS 16u
#define BTBH_GPU_SCENE_LEAN_MAX_POINT_LIGHTS 16u
/* Defined when a lean frame with the sun's shadow off and the spot's share on draws the kaiju's shadow into more
   than one colour target (RFC 0032 phase 1b, since 0.36.0). */
#define BTBH_GPU_SCENE_HAS_LEAN_SPOT_TARGETS 1
```

A renderer before 0.36.0 refuses bit 7 (an unknown bit): a host built against 0.36.0's header that sets it on an
older renderer fails the frame with `BTBH_GPU_INVALID_ARGUMENT`, as with every earlier bit.

#### Shaders

Two macros in `model.frag`, both 0 by default, so every existing file preprocesses as before:

- `BTBH_LEAN_LAMPS` (0 or 1, lean files only): the loops' counts become `min(lamp count, 16)` and `min(point light
  count, 16)` instead of 0, and the lean branch of `shade_fragment` adds the lamp lens's glow for pattern 6.
- `BTBH_LEAN_COLOR_ONLY` (defaults to `BTBH_LEAN_SPOT_ONLY`): whether `main` returns `SV_Target0` alone. The spot cut
  writing every target sets it to 0.

| File | Defines | Taken when |
|---|---|---|
| `production_model_lean_lamps.frag` | `_lean`'s, `BTBH_LEAN_LAMPS 1` | the sun's shadow on, with the bit |
| `production_model_lean_spot_lamps.frag` | `_lean_spot`'s, `BTBH_LEAN_LAMPS 1` | the spot's share into one target, with the bit |
| `production_model_lean_unshadowed_lamps.frag` | `_lean_unshadowed`'s, `BTBH_LEAN_LAMPS 1` | every other lean frame, with the bit |
| `production_model_lean_spot_targets.frag` | `_lean_spot`'s, `BTBH_LEAN_COLOR_ONLY 0` | phase 1b's frame |
| `production_model_lean_spot_targets_lamps.frag` | the same, `BTBH_LEAN_LAMPS 1` | phase 1b's frame, with the bit |

Each has a `_fade` twin (`BTBH_HEIGHT_FADE 1`), as every lean file has since 0.31.0. Their resources are their base
file's: the twins add no texture, sampler or uniform block (the lamps are in the fragment uniforms already), so the
sampler counts (8 shadowed, 7 unshadowed) and the bindings are their base set's. The Metal metallibs are built from
the same list.

#### Which file a frame draws

`BTBHGPUSceneLeanSet` (internal) gains `SPOT_TARGETS` (3) and a lamps bit (4): the frame's set is its shadow set
(sun, spot, unshadowed or spot targets, `btbh_gpu_scene_lean_set` as today, plus phase 1b) with the bit when the post
has `BTBH_GPU_SCENE_POST_LEAN_LAMPS` after `BTBH_GPU_SCENE_LEAN_LAMPS`. Eight sets; `LEAN_OFF` moves to 8. Every
place that reads the set (the file's name, its `_fade` twin's, the sampler count and bindings, the pipelines' slots)
takes the shadow set from its low two bits, and the file from both.

#### Pipelines and the prewarm

- The lean pipelines are made lazily as today, in two blocks: one without the lamps (made by the first lean batch
  without the bit) and one with them (made by the first with it), each of the four shadow sets, so a lean host that
  never sets the bit holds no lamp pointer. The height fade's lean sets grow to eight (1,740 to 2,700 pointers; 3,372
  with phase 2's two colour target variants, about 26 KiB, made by the first faded batch as today).
- A lean prewarm picks its set exactly as the frame does: the same shadows, spot share, targets and bit. A prewarm
  with the bit makes the twins' pipelines, and the frames with the same post make no pipeline after it (the lazy
  creation log names none). A host that draws some frames with the bit and some without prewarms both.

#### The degrade above the caps

Per frame (each view's lighting, or the call's), when the set has the lamps bit and a lighting has more than 16 lamps
or 16 point lights, a line on stdout once a process: the frame, the counts, the caps, and that the rest aren't drawn.

#### The cost log

A lean frame drawn with the twins (its window frame, pass frame or render into a target) ends its line with
` lamps=lean`, after ` tier=lean`.

### Phase 1b: `_lean_spot` into the targets

`btbh_gpu_scene_lean_set` returns `SPOT_TARGETS` where it fell to `UNSHADOWED`: the sun's shadow off, the spot's 2D
map on with an occluder share, and the opaque pass into more than one colour target. The set's file,
`production_model_lean_spot_targets.frag` (or its twin), draws the kaiju's shadow as `_lean_spot` does and writes the
six outputs; the pipeline binds what its colour target variant has (phase 2's three or four with the occlusion alone,
five with the reflections or the cascades, six under FSR 3, two in FSR 3's transparent pass, one in a transparent pass
without it). Its samplers and bindings are `_lean_spot`'s (the spot's map at 5).

With `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0` the frame falls to `_lean_unshadowed` as in 0.35.0, with the same stdout
line (which now names the frame's target count, phase 2's). With the switch unset or "1", that line isn't said.

The targets' contents are what `_lean_spot` computes and dropped: the colour, the ambient (diffuse and specular), the
normal, the emission and (FSR 3) the motion, as `_lean` and `_lean_unshadowed` write them. HBAO and SSAO read them as
they read those files'.

### Phase 2: the targets the frame reads

#### The sets

| Set | Targets | Colour targets | Bytes a pixel (RGBA16F; RGBA8) | The frame's readers |
|---|---|---|---|---|
| COLOR | the colour | 1 | 8; 4 | none (as before) |
| CONTACT | the colour, the ambient (carrying the emission's rgb), the normal | 3 | 20; 12 | the HBAO's contact mode alone |
| AO | the colour, the ambient, the normal, the specular ambient | 4 | 28; 16 | the HBAO's mode 1, or the SSAO, alone |
| ALL | all five, and the motion under FSR 3 | 5 or 6 | 36 or 40; 20 or 24 | the reflections, the cascades, FSR 3, or `BTBH_GPU_SCENE_READ_TARGETS=0` |

The occlusion's debug view takes its mode's set. With the reflections on, the occlusion runs in their resolve, so the
set is ALL whatever the occlusion; with the cascades on, KEEP_HBAO's contact path keeps its own targets (ALL, bits 7
and 10 in the cascades' files) as before.

#### How a frame takes it

- `btbh_gpu_scene_opaque_target_set` (decision 17) runs in the frame's setup, beside `auxiliary_geometry_outputs`
  (which stays: it says whether any reader runs). The setup keeps the set; the opaque pass's colour target count and
  every opaque pipeline's colour target variant come from it (`btbh_gpu_scene_color_target_variant`,
  `btbh_gpu_scene_color_target_count`), the transparent pass's from COLOR as before.
- The opaque pass binds the set's targets alone (SDL_GPU's attachments are contiguous from 0). The targets it leaves
  out keep what they held; no pass of the frame reads them.
- CONTACT: the opaque draws' `unlit_enabled` takes bit 10 without bit 7 (decision 16); `main` in every scene file but
  the cascades' and `_lean_spot`'s one-output cut then does `output.ambient.rgb = output.emission.rgb`; the HBAO's
  resolve binds the ambient target in its emission slot.
- A lean frame's set (phase 1b's `btbh_gpu_scene_lean_set`) counts the opaque pass's targets from the frame's set, so
  "into more than one colour target" is CONTACT, AO or ALL.
- The prewarm takes the set from the same setup; the volumes' pipelines stay COLOR's.

#### The shaders

`model.frag`'s `main`, after the shading and before the motion, under `!BTBH_RC_MATERIAL_OUTPUT &&
!BTBH_LEAN_COLOR_ONLY`:

```hlsl
if ((unlit_enabled & 1152u) == 1024u)
{
    output.ambient.rgb = output.emission.rgb;
}
```

Bit 10 without bit 7 was never set before 0.36.0 (the cascades' contact path sets both, for the cascades' files), so a
frame without CONTACT takes the branch's other side everywhere. The files it changes: `production_model`,
`_2d_shadows`, `_unshadowed`, `_cover`, `_cover_2d_shadows`, `_cover_unshadowed`, `_lean`, `_lean_unshadowed` and
their eight `_fade` twins (16 of 154; SPIR-V and MSL). The cascades' files, `_lean_spot`, the fast unlit files (which
draw only transparent batches) and every other shader keep their bytes.

Since v2's gate A (decision 29), `evaluate_ambient_multiscattering` ends with the SH reflection's product unfused in
the files without the spot occluder's keep and the cascades' outputs:

```hlsl
#if BTBH_RC_MATERIAL_OUTPUT || (BTBH_DIRECTIONAL_SHADOWS && (!BTBH_LEAN || BTBH_LEAN_SPOT_ONLY))
    ambient_specular_lighting = radiance * single_scattering;
#else
    ambient_specular_lighting = btbh_unfused_product(radiance, single_scattering);
#endif
```

`btbh_unfused_product` passes `a` and `b` through `btbh_pass` (an out-parameter copy) and returns
`precise float3 product = x * y`: in SPIR-V one NoContraction on that OpFMul. It changes 8 of the 16 files above
(`_unshadowed`, `_cover_unshadowed`, `_lean`, `_lean_unshadowed`, their `_fade` twins) and the four lamp twins of
`_lean` and `_lean_unshadowed`.

#### The smoke's hooks (internal)

- `btbh_gpu_window_scene_opaque_target_count`: the colour targets the window's last opaque pass drew into (1, 3, 4, 5
  or 6; a render into a target counts too).
- `btbh_gpu_window_scene_set_target_poison`: before each opaque pass with fewer than five targets, clear the left-out
  targets to values no frame writes, so a reader of one would show it.

### Metal and Vulkan

The ten files are built like the six lean files: SPIR-V for Vulkan, MSL and a metallib for Metal, from the same
list. Their resources are their base file's, so the Metal indices follow. Phase 2's branch is plain arithmetic on a
uniform in both. This PC can't run Metal; the Mac's gate checks them.

## Identity

- **Every frame without the bit draws as 0.35.0 to the byte, but phase 1b's.** That frame (lean, the sun's shadow
  off, the spot's share on, more than one colour target) now draws the kaiju's shadow; with
  `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0` it draws as 0.35.0 to the byte.
- **Phase 2 draws every frame to the byte on this PC** (decisions 18 and 29), with or without
  `BTBH_GPU_SCENE_READ_TARGETS=0`, but the contact set's frames under the spot occluder's keep below 1 (decision 30).
- **138 of the 154 existing shaders' SPIR-V and MSL are 0.35.0's to the byte.** The 16 others take phase 2's branch,
  and 8 of them the unfused product (above). Phase 1's code is under `BTBH_LEAN_LAMPS` and `BTBH_LEAN_COLOR_ONLY`,
  which the existing files don't set (`BTBH_LEAN_COLOR_ONLY` defaults to `BTBH_LEAN_SPOT_ONLY`, so `_lean_spot`
  preprocesses as before).
- **Checked** as the 0.35.0 report did: a base build of `a12d287d7` against this branch with the bit unset, 0 px across
  the scene smokes (plain, shared, no runs, verify), the views (plain, verify), the lean, lean look, height fade, TAAU,
  FX card, cover, prepass, half-resolution SSR, PCF, soft fade and distortion smokes; in three arms: phase 1b's switch
  at 0, both switches at 0, and neither (where only the lean smoke's phase 1b picture may differ). The shader outputs
  are compared file by file ("As built").

## Cost

- **Indicative (this PC):** the SPIR-V instruction counts of the twins and `_lean_spot_targets` against `_lean_spot`
  and `_lean`; a short bench on the RTX 3070 Ti under the perf lock: lean against lean with 12 lamps at night;
  `_lean_spot` into one target against `_lean_spot_targets` into five, four and three; the contact HBAO into three
  targets against five, both tiers. Recorded under "As built". Desktop numbers don't transfer to the Adreno.
- **Expected on the phone:**
  - Lamps: about Round 6's step 6 (0.5 ms by day, about 0.5 ms a lamp at a wet night); the point lights less a light.
  - Phase 2, from M1 (the bound targets, the same file): the lean tier's 14 ms for four targets more than one, so
    about 7-8 ms saved on v2's High (the contact mode, three targets instead of five: 20 bytes a pixel instead of 36)
    and 3.5-4 ms on a mode-1 or SSAO frame (four); the full tier's 93 ms in proportion. Estimates, linear in the
    targets or their bytes; R7 measures them.
  - Phase 1b's frame with the contact HBAO: `_lean_spot` into three targets instead of one, about 7 ms more on M1's
    rate, plus the HBAO's pass (3.4 ms): what phone Medium asks for.
- The Mac's measurements on the Xiaomi decide.

## Options weighed

| Option | For | Against |
|---|---|---|
| **A post bit and lamp twins (picked)** | The host picks; the prewarm knows; old files keep their bytes | Ten more files |
| A lighting field (a lamp mode) | Next to the lamps' data | Splits the tier's choice; views' lightings differ |
| Lamps compiled into the existing lean files, switched by a uniform | No new files | Every lean frame pays the code and registers (the Adreno runs both sides); the six files' bytes and measurements change |
| Pick the twins by the frame's lamp count | No bit | Files flip with flashes and dusk: lazy pipelines mid-game |
| A cheaper lamp (Lambert, no GGX) | Fewer ALU | Loses the wet street's glints; v2 asked for the full tier's look |
| Phase 1b opt-in | No behaviour change | The fall was a limitation nobody wants; v2 is the only lean host |
| Phase 1b by changing `_lean_spot` to six outputs | One file fewer | Loses Round 5's 5-6 ms on phone Low's one-target frames |
| **Phase 2 by prefix sets and the contact mode's emission in the ambient (picked)** | Four sets, no file more; v2's High at three targets | 16 files' bytes change (a uniform branch) |
| Phase 2 by a mask of targets (2^n colour target variants) | Any union | Up to 32 variants a pipeline set; SDL_GPU's attachments are contiguous, so a gap still binds a target |
| Phase 2 with the outputs reordered (the emission at 1, the motion at 2) | No branch; FSR 3 alone at two targets | Every file's outputs and every reader's bindings change |
| Phase 2 by the pipelines' write masks | No count change | The targets stay bound: the tiler still keeps and stores them (M1's cost) |
| Files whose outputs match each set | Round 5's unbound-output cost too | Three more files a lean file; measure phase 2 first (decision 24) |

## Tests

`btbh_gpu_scene_mid_tier_smoke` (in `tools/check.ps1` and `tools/check.sh`):

- **Lamps lit at night, near the full tier:** a night scene (no sun, no ambient, no image-based lighting) with lamps
  and point lights over lit ground. The lean frame with the bit against the full frame: within a stated tolerance
  (measured at build, with its margin). Without the bit: no lamp light at all.
- **The bit changes nothing where it can't act:** a lean frame with the bit, no lamp and no point light against the
  lean frame without it, and a full frame with the bit against the full frame without it, 0 px.
- **The caps:** a seventeenth lamp and a seventeenth point light, each alone on its patch: lit in the full tier, dark
  in the twins; the stdout line once.
- **Refusals stay:** the radiance cascades with the lean flag and the bit (refused); 41 lamps (refused); a frame with
  the bit whose twin file is missing (refused, naming the file).
- **Phase 1b:** the kaiju's shadow with HBAO and with SSAO on: present with the new set, absent with
  `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0`; the auxiliary targets sane (the normal and ambient targets the lean frame
  writes as `_lean_unshadowed` writes them, but in the kaiju's shadow); the lazy log names `_lean_spot_targets`.
- **Phase 2:** every reader's set (no AO, the contact HBAO, its debug view, the HBAO's mode 1, the SSAO, the
  reflections, the contact HBAO with the reflections) in the full tier, the lean tier and the lean tier with the bit,
  with the sun's shadow and with the kaiju's share (phase 1b's file), over a lit cube, a glowing one and an unlit one
  with an emission: the frame with the left-out targets poisoned against `BTBH_GPU_SCENE_READ_TARGETS=0`, to the byte;
  the colour target counts (1, 3, 3, 4, 4, 5, 5; all 5 with the switch); the contact HBAO not idle; the switch's
  values ("0", "0" with CR LF, "1", another, unset); the prewarms of every set (window, views, renders into targets),
  then 0 pipelines made by the frames. Review 1 (N5):
  - a glass cube in every target-set scene (the transparent pass over the opaque targets);
  - the contact HBAO and mode 1 in a present and in a present of two views;
  - the reflections at half resolution, alone and with the contact HBAO (every target).
- **v2's gate A, the SH reflection** (decisions 29-31): the three tiers, four lights (the sun's shadow, none, the
  kaiju's share with its ambient share at 0 and at 0.5), no AO, the contact HBAO, its mode 1 and the SSAO, four views
  each, with `ibl_enabled` and a night sky over a metal slab, a dark glossy wall and a metal cube, at 1280 x 720: the
  set's half-float scene colour against the frame with every target, to the byte but decision 30's frames (at most 2
  units in the last place, in fewer than one texel in ten thousand). A pair apart is drawn again, up to 16 times.
  With `BTBH_MID_TIER_SMOKE_DUMP=<dir>` each frame's colour is written there, for comparing builds.
- **Review 1, older scene shaders** (decisions 25-26):
  - **The folder:** a copy of the folder without `production_model_lean_spot_targets.frag`, or
    `BTBH_MID_TIER_STALE_SHADERS=<dir>`.
  - **The contact HBAO and its debug view** write every target. Each frame, its left-out targets poisoned, is the frame
    with all of them, to the byte.
  - **Mode 1 and the SSAO** keep their four.
  - **Phase 1b's frame** takes the old fall: the spot-off frame, to the byte.
  - **The line** is said once.
  - **The prewarms** of those frames, then 0 objects made.
  - **The missing-files check** now fails phase 1b's frame with the bit for its missing lamp twin, naming
    `production_model_lean_spot_targets_lamps.frag`.
- **The `_fade` twins cut** (a faded batch with the bit and in phase 1b's frame).
- **The prewarm:** with the bit, with phase 1b's frame, and both: the frames after it make 0 lazy pipelines.
- **The switches:** each "1" and "0" against the bit.
- The lean smoke's check of the old fall reads `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS` and checks the fall with "0", the new
  set without it (its line names four targets, five with `BTBH_GPU_SCENE_READ_TARGETS=0`); the flags smoke takes
  bit 7; the height fade smoke's file list grows by five; Swift's tests check the constants, and its four source tests
  that pinned the opaque pass's target count and variants pin phase 2's (`GPUWindowProbeTests`' two,
  `GPUTemporalUpscaleTests`' and `RadianceCascadesTests`' one each). The frame bench takes
  `+lamps`, `+contact`, `+alltargets`, `+noao`, `+spot` and `BTBH_FRAME_BENCH_LAMPS`.

## Compatibility

- Source and binary compatible: one new enum value in an existing enum, new macros, no struct change.
- A host built against 0.36.0 that sets bit 7 on an older renderer is refused (an unknown bit). v2 guards it with
  `BTBH_GPU_SCENE_HAS_LEAN_LAMPS` at build time and its pinned renderer.
- Phase 1b changes one frame's pixels for the better; `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0` gives 0.35.0's.
- Phase 2 changes no pixel. Its CONTACT set needs 0.36.0's scene shaders: a 0.35.0 scene file would leave the
  ambient's rgb where the resolve wants the emission. Since Review 1 the core looks for 0.36.0's marker file and, beside
  older shaders, draws those frames as 0.35.0, exactly, with a line (decision 25). Phase 1b's frame takes 0.35.0's fall
  there (decision 26). Hosts build the shaders with the renderer, as every release since 0.31.0 asked; a hand-mixed
  folder isn't caught.
- A host that ships its own shader list adds the ten files. Without them, the lamps' frames fail, naming the file;
  without `production_model_lean_spot_targets.frag`, the contact frames write every target and phase 1b's frame falls
  back (decisions 25-26).
- On a Metal device of the 32-byte families (Apple2, Apple3), the occlusion alone now takes 20 or 28 bytes a pixel
  (32 if the tile layout rounds the normal up); by Apple's tables that fits, but it is not checked on one, so the
  header's advice to turn the occlusion off there stands.

## Not in this RFC

- **Item 3, the water and glints surfaces in the lean files.** Lower priority; the coordinator asked to be consulted
  before it starts. World detail and cover stay off on phones.
- The glass's lit windows and the dark scene's spot term in the lean files.
- Folding the lamps and point lights into one light list (a breaking change, noted since CHIMERA's map-look note).
- A cheaper lean sun filter (M3: the lean sun's shadow costs 16.5 ms of main over `_lean_spot`; fewer taps could be a
  later phase).
- Files whose outputs match each set, and a one-output `_lean` (decision 24).

## Phone measurements (for v2's Mac on the Xiaomi)

Renamed from the draft's M1-M6, so that M1-M3 are the measurements above.

- **R1 (the draft's M1, phase 2's gate): answered** by M1 (2026-12-07): the lean tier's five targets cost 14 ms over
  one. Phase 2 is built.
- **R2 (lamps):** phone Medium at a wet night: main_ms with `BTBH_GPU_SCENE_LEAN_LAMPS=1` against `=0`, at 8, 12 and
  16 lamps (v2's `BTBH_LAMPS_LIT`).
- **R3 (the day's cost):** the same by day (no lamp; flashes only).
- **R4 (point lights):** a busy night (fires, flashes, neons) at 16 point lights against few.
- **R5 (the look):** phone Medium on the lean files with both against the full tier's Medium, at night, screenshots.
- **R6 (registers):** Turnip's instruction counts, waves and registers for the ten files, and for `_lean` and
  `_lean_unshadowed` with phase 2's branch against 0.35.0's.
- **R7 (phase 2):** v2's High (`_lean` with the contact HBAO): main_ms with `BTBH_GPU_SCENE_READ_TARGETS=0` (five
  targets) against unset (three); the same with the HBAO's mode 1 (four); `_lean` into one target (Medium) on 0.36.0
  against 0.35.0 (the branch's cost, expected none); and phase 1b's frame with the contact HBAO (`_lean_spot_targets`
  into three) against `_lean_spot` into one.

## Questions

1. **The point-light cap (decision 5):** v2's neons come last, so a busy night draws fires and flashes before neons.
   Should the mid tier put neons earlier, or should the cap rise to 24 or 32 after R4?
2. **The day:** keep the bit set on phone Medium all day (one prewarm, R3's cost), or set it at dusk (two prewarms)?
3. **A cheaper lean sun filter** (M3's 16.5 ms): fewer taps for the lean sun, a later phase if v2 wants Medium nearer
   Low.
4. **Outputs that match the sets** (decision 24): if R7 leaves a large share of M1's 14 ms, lean files with three or
   four outputs, and a one-output `_lean` for Medium.
5. **FSR 3's targets** (decision 22): the motion moved to output 1, if a host runs FSR 3 without the occlusion on a
   tiler.

## As built (0.36.0)

### Verify

- `tools/check.ps1` (with `--parallel 8`) and the Swift suite: the numbers are in the release's CHANGELOG entry.
- `btbh_gpu_scene_mid_tier_smoke`:
  - **Phase 2:** 84 frames each to the byte against all the targets (3 tiers x 2 shadows x 7 readers, the poisoned set
    against the switch at 0), and 48 more since Review 1 (the full and lean tiers, the contact HBAO and the HBAO's mode
    1 by a present and by two views, the reflections at half resolution with and without the contact HBAO; the scene
    holds a glass cube). The contact HBAO 2,466 texels from the frame without AO (2,580 before the glass cube). The
    target sets' prewarms 153 objects, then 0 made by presents, views and renders.
  - **v2's gate A, the SH reflection (decisions 29-31):** 384 frames of 1280 x 720, 0 texels apart where they should
    be the same bytes; decision 30's 24 frames 56 texels apart, at most 1 unit in the last place. Before the fix
    (0.36.0's `e0e40e1b9` shaders): 699 texels apart in 20 contact frames, up to 2 units. In 9 runs 0 to 2 pairs a run
    were the same bytes only on a second try (decision 31), and none took more.
  - **Older scene shaders (Review 1):** a copy of the shaders without `production_model_lean_spot_targets.frag`: 36
    frames as 0.35.0's targets and fall, each to the byte against the frame with every target (the contact HBAO and
    its debug view write all five), the line said once; the prewarms 130 objects, then 0 made. The same run with
    0.35.0's own shaders (`a12d287d7`'s build) as the folder passes too. With 0.35.0's shaders and the marker added by
    hand, the guard is fooled and the contact frame is 2,217 texels off, by up to 29 levels (decision 25).
  - **Phase 1:** the twins against the full shaders at night 0 texels apart (lamps, point lights, the sun's shadow, the
    kaiju's share, the lens's glow); phase 1b against the full shaders largest 1 level, 7 texels (at most 3 levels);
    the prewarms 0 lazy.

### Identity against `a12d287d7`

Base build of `a12d287d7` and this branch, the bit unset, each smoke's dumps compared pixel by pixel:

| Arm | Scene smokes (plain, shared, no runs, verify; 421 pictures each) | Views (plain, verify) | Lean (62) | The 10 other smokes |
|---|---|---|---|---|
| `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0` | 0 px | 0 px | 0 px | 0 px |
| Neither switch (the default) | 0 px | 0 px | `f-hbao-lean` 820 px (phase 1b's kaiju shadow), the other 61 0 px | 0 px |
| Both switches at 0 | 0 px | 0 px | 0 px | 0 px |

The 10 other smokes: height fade (174), TAAU (20), lean look (124), FX card (87), cover (25), prepass (11), half-
resolution SSR (28), PCF (48), soft fade (84), distortion (20). The half-resolution SSR smoke's two FSR 3 pictures
(`fsr3-pan-half`, `fsr3-still-half`) differ from run to run in every arm, and so does the base build against itself
(25,509 and 31,112 px in two runs): the reflections and FSR 3 on NVIDIA (0.21.0's Known), not this change. They are
outside the 0 px above.

Shader outputs (SPIR-V and MSL) against the base: the 10 new files' 20 outputs, the 16 changed names' 32 (phase 2's
branch); every other output byte for byte, the cascades' files and `_lean_spot` among them.

Review 1's commit (the guard, a transparent batch's one pipeline; no shader changed), its three arms re-run against
the same base captures: the same table. The FSR 3 pictures this time: 15,454 and 13,206 px
(`BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0`), 15,294 and 12,926 (the default), 7,044 and 5,429 (both switches at 0).

### Cost (RTX 3070 Ti, Vulkan; indicative, not the Adreno)

SPIR-V instructions (the functions' bodies; texture ops are sample instructions in the code, not per pixel):

| File | Instructions | in functions | texture ops | 0.35.0 in functions |
|---|---|---|---|---|
| `_lean_spot` | 2,291 | 1,853 | 18 | 1,853 |
| `_lean_spot_targets` | 2,576 | 2,103 | 18 | new |
| `_lean_spot_lamps` | 2,709 | 2,266 | 22 | new |
| `_lean_spot_targets_lamps` | 2,994 | 2,516 | 22 | new |
| `_lean` | 2,871 | 2,406 | 32 | 2,397 |
| `_lean_lamps` | 3,289 | 2,819 | 36 | new |
| `_lean_unshadowed` | 2,175 | 1,750 | 14 | 1,741 |
| `_lean_unshadowed_lamps` | 2,593 | 2,163 | 18 | new |
| `_unshadowed` | 9,659 | 9,003 | 24 | 8,992 |
| `_2d_shadows` | 14,996 | 13,987 | 230 | 13,976 |

The lamp twins add about 413 instructions in functions (the two loops, the BRDF, the easing, the lens's glow) and
four texture ops: the unlit relief's albedo taps (decision 7), behind their uniform condition. `_lean_spot_targets`
adds 250 over `_lean_spot` (the five outputs and phase 2's branch). Phase 2's branch adds 9 (lean) to 11 (full). The
unfused product (decision 29) adds one decoration, outside the functions, to `_lean`, `_lean_unshadowed`, their lamp
twins and `_unshadowed` (and `_cover_unshadowed`, the `_fade` twins).

The frame bench (`btbh_gpu_frame_bench`, the Deck preset: 2,001 draws, 2.2 million triangles at 960 x 600, FSR 1,
HBAO, FXAA), 30 rounds interleaved, under the perf lock; main_ms, the paired median against each run's first arm:

| Run | Arm | main_ms | against the first |
|---|---|---|---|
| 1 (8 lamps, the sun's shadow) | `+lean` (the HBAO's mode 1: 4 targets) | 0.712 | |
| | `+lean+lamps` | 0.726 | +0.015 |
| | `+lean+alltargets` (5) | 0.717 | +0.004 |
| 2 | `+lean+contact` (3) | 0.712 | |
| | `+lean+contact+alltargets` (5) | 0.721 | +0.009 |
| 3 (the full tier) | `+contact` (3) | 0.824 | |
| | `+contact+alltargets` (5) | 0.862 | +0.038 |
| | no option (mode 1, 4) | 0.861 | +0.036 |
| | `+alltargets` (mode 1, 5) | 0.867 | +0.046 |
| 4 (`+spot`: the kaiju's share, the sun's shadow off) | `+lean+spot+noao`: `_lean_spot`, 1 target | 0.699 | |
| | `+lean+spot+alltargets`: `_lean_spot_targets`, 5 | 0.715 | +0.016 |
| | `+lean+spot`: `_lean_spot_targets`, 4 | 0.707 | +0.010 |
| | `+lean+spot+contact`: `_lean_spot_targets`, 3 | 0.704 | +0.006 |
| 5 (12 lamps at night, `BTBH_FRAME_BENCH_LAMPS=12`) | `+lean+night` | 0.716 | |
| | `+lean+night+lamps` | 0.744 | +0.027 |

On this GPU the targets cost little (it isn't a tiler and 960 x 600 is small): the full tier's two targets more are
5 %, the lean tier's 1-2.5 %. The phone's M1 is the measure.

### Memory

The scene's pipeline sets take two colour target variants more (eight to ten): a model pipeline set's slots go from
9,216 to 11,520 pointers, the window runtime's inline pipeline arrays from about 663 KB to 829 KB, the height fade's
pipelines from 2,700 to 3,372 pointers (1,740 in 0.35.0, before phase 1a's lamp sets). Pipelines are made as before, by the first batch or prewarm that needs one.
