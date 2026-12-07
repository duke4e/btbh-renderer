# RFC 0032: A phone mid tier on the lean files: lamp twins with the street lamps and point lights, and the kaiju's spot shadow into every colour target

- **Status:** Draft (2026-12-07), to be built for 0.36.0 on `feature/0.36.0-phone-mid-tier` (from `release/0.35.0` at
  `a12d287d7`, which holds the 0.34.0 and 0.35.0 candidates). The coordinator's brief asked the implementer to decide
  the open questions and record them here ("Decisions"). Phase 1a (lamps) and phase 1b (`_lean_spot`'s targets) are
  built in 0.36.0. Phase 2 (write only the targets the frame's posts read) is described, not built: gated by M1.
- **Requested by:** Be The Bullet Hell v2, through the coordinator (2026-12-07). Its phone (Xiaomi 12X, Adreno 650,
  Qualcomm's driver 512.502) can play only the lean tier (RFC 0022). v2 is mapping phone Medium and High to the lean
  tier for now, agreed to a lean-based mid tier, and chose what phone Medium must add over Low, in this order: (1) the
  street lamps and point lights at night, (2) the kaiju's spot shadow together with AO, (3) at lower priority, the
  water and glints surfaces ("Not in this RFC").
- **Affects:**
  - Be The Bullet Hell v2 adopts it: `v2-platform/src/light.rs` (where it sets
    `BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS`: the new bit beside it on phone Medium) and its prewarm. Nothing else
    changes for it: its lamps and point lights are already in the lighting it hands every lean frame.
  - CHIMERA, Tyrian3D and Be The Bullet Hell (v1, Swift) change nothing. They draw no lean frame.
  - Additive, but for one documented behaviour change (phase 1b). One post bit (7, the last of `flags`), two caps,
    two `HAS_` macros, two debug switches, ten new shaders (164). The 154 existing shaders keep their bytes.
- **Depends on:** RFC 0022 (phases 1 and 2: the lean files, their sets and the baked surface detail) and RFC 0028
  (the `_fade` twins every lean file has). RFC 0031's bake is unchanged.
- **Sources:** this repository at `a12d287d7` (every line number below is its); v2 at BTBH `604898172`, paths under
  `v2/`, read only. Short names: `btbh_gpu.h` is `include/btbh_gpu/btbh_gpu.h`, `scene.c` `src/gpu/btbh_gpu_scene.c`,
  `model.frag` `shaders/gpu/production_model.frag.hlsl`.
- **Measurements:** the Mac's bisect on the Xiaomi (v2, 2026-12-07) and Mesa's Turnip as an A650 (indicative), both
  from the coordinator's brief; RFC 0022's Round 5 (`f5d0b855`) and Round 6 (`7e08b9e4`) on the phone. This PC's
  numbers (an RTX 3070 Ti, Vulkan) are added under "As built"; they don't transfer to the Adreno.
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
    added. The lean frame without the bit draws as today, to the byte.
  - The bit alone picks the twins (not the lamp count), so the host's prewarm knows what the frame draws.
- **Phase 1b, the kaiju's shadow with AO (automatic):** a frame with the sun's shadow off, the spot's share on and more
  than one colour target (HBAO, SSAO, SSR or FSR 3) fell to `_lean_unshadowed` and dropped the kaiju's shadow
  (RFC 0022, decision 19). It now draws with `production_model_lean_spot_targets.frag`, `_lean_spot`'s cut that writes
  every target, so HBAO and SSAO run with the kaiju's shadow. `_lean_spot` (one target) stays as it is, byte for byte:
  one output saved 5-6 ms on the phone (Round 5). `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0` restores the fall for A/B.
- **Files:** the lamp twins of `_lean`, `_lean_spot` and `_lean_unshadowed`, `_lean_spot_targets` and its lamp twin,
  each with its `_fade` twin: ten new shaders (154 to 164).
- **Phase 2 (described, gated by M1):** the opaque pass writes only the targets the frame's posts read, in both tiers
  (for example, an HBAO frame reads no emission target).
- **Debug switches:** `BTBH_GPU_SCENE_LEAN_LAMPS` and `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS`, read as
  `BTBH_GPU_SCENE_LEAN` is ("1" on, "0" off), so v2 can A/B both on the phone without a rebuild.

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

### What the lean files lack that phone Medium wants

1. **The street lamps and point lights.** The lean files compile both loops out (`model.frag` 924-950: `count = 0u`
   in `evaluate_point_lights`; 1068-1113: in `evaluate_lamps`). A lean night is lit by the ambient and the sun
   alone, so v2's lamp-lit streets go dark and its fires and flashes light nothing.
2. **The kaiju's spot shadow with AO.** `_lean_spot` (the sun's shadow off, the spot's 2D map with an occluder share)
   writes one colour target. A frame with HBAO, SSAO, SSR or FSR 3 needs five (six under FSR 3), so it falls to
   `_lean_unshadowed`, drops the kaiju's shadow and says so once on stdout (`btbh_gpu_scene_lean_set`,
   `scene.c` 13896-13937). v2's Medium runs HBAO (`graphics.rs` 804-807), so phone Medium on the lean files would lose
   the kaiju's shadow, which RFC 0022 made a hard requirement.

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
  (`ease_point_light`); on unlit surfaces they brighten the albedo (the same easing). Unshadowed.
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

## Decisions

Decided by the implementer (the coordinator's brief: "decide open questions yourself, record them in the RFC's
Decisions"). v2 may overrule any of them.

1. **Lamps are a post bit, `BTBH_GPU_SCENE_POST_LEAN_LAMPS` (`1u << 7`), not a lighting field.** The tier is a post
   choice already (`LEAN_SCENE_SHADERS`, `LEAN_FX_CARDS`), and every call that takes a post (presents, views, renders
   into targets, the prewarms) takes it the same way. A lighting field would split the tier's choice between two
   structs, and views have their own lighting, so a frame's file would depend on which view's lighting asked. It is
   `flags`' last bit; the next post option takes `temporal_reserved[0]` as a second flags byte.
2. **The bit picks the lamp twins; the lamp count doesn't.** A frame with the bit draws the twins even with no lamp
   and no point light (its loops run zero times). The renderer could pick by count, but a flash by day (a point light)
   or dusk would then flip the frame's files, and each flip would make pipelines the prewarm didn't (a cold compile
   mid-game: 78-123 ms each on the phone). With the bit, the host decides (v2: phone Medium) and prewarms with it.
   The day's cost of the empty loops is what Round 6 measured by day (0.5 ms with 40 lamps compiled in); M3 measures
   it for the twins.
3. **Without the lean tier the bit does nothing.** The full shaders draw lamps anyway. It isn't refused, so a host
   can keep it set while it switches tiers; on a full frame it changes nothing, to the byte. It is independent of
   `LEAN_FX_CARDS`, and refused with the radiance cascades only as the lean tier is (decision 19 of RFC 0022 stays).
4. **The full shaders' functions, not a cheaper copy.** The twins call `evaluate_lamps`, `evaluate_point_lights` and
   `ease_point_light` as the full shaders do, so a lamp-lit street reads as in the full tier: the same BRDF, falloff,
   colour and easing. Round 6 measured this code inside `_lean_spot` at 15 registers (unchanged). A cheaper lamp (a
   Lambert term without GGX) was considered: it would lose the wet street's glints, v2's reason for lamps through the
   BRDF. It can be offered later if the Xiaomi's numbers (M2) ask for it.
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
   its wetness's roughness; the point lights on lit and unlit surfaces; the easing under the ceiling; the lamp lens's
   glow at night (pattern 6: one multiply-add on the emission, no texture). **What they don't:** the full tier's
   procedural bump, world detail and rain ripples, which break the lamps' highlights on wet ground (the twins' streaks
   are smoother); the glass's lit windows (not lamps, and they need per-pane hashes); the dark scene's spot term on
   unlit surfaces and the spot light (the lean tier draws no spot light); shadows (lamps and point lights have none in
   the full tier either).
8. **Phase 1b is automatic** (the brief's recommendation). The fall was a documented limitation that only a lean frame
   with the sun's shadow off, the spot's share on and more targets met; v2 is the only lean host, and its phone Low
   never meets it. Every other frame stays byte for byte. `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0` restores the fall and
   its stdout line for A/B.
9. **A sibling file, not a change to `_lean_spot`.** `production_model_lean_spot_targets.frag` is `_lean_spot`'s cut
   (`BTBH_LEAN_SPOT_ONLY`) writing every target (`BTBH_LEAN_COLOR_ONLY 0`). `_lean_spot` keeps its one output (Round 5:
   5-6 ms on the phone) and its bytes; the renderer draws the sibling for every colour target variant of the new set
   (five, six, or the transparent pass's one or two), as `_lean` and `_lean_unshadowed` are drawn.
10. **The twins are siblings too.** Ten new files rather than a uniform switch in the old six: a switch compiled in
    would put the loops' code and registers in every lean frame (the Adreno runs both sides), and the six keep their
    bytes and their phone measurements.
11. **Debug switches:** `BTBH_GPU_SCENE_LEAN_LAMPS` ("1" as with the bit, "0" as without) and
    `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS` ("0" the old fall, "1" the new set), read with SDL_getenv by each present, render
    into a target and prewarm, as `BTBH_GPU_SCENE_LEAN_FX` is. Another value is ignored. No stdout line of their own:
    the cost log and the lazy creation log name what a frame drew.
12. **The cost log:** a lean frame drawn with the twins ends its line with ` lamps=lean` after ` tier=lean`, as
    ` fx=lean` marks the FX cards' cut.
13. **Swift:** no API. The Swift layer never exposed the lean tier (v1 draws no lean frame). Swift's tests check the
    new constants as Swift imports them.

## Design

### Phasing

| Phase | What | Release |
|---|---|---|
| 1a | The lamp twins, the bit, the caps, the debug switch, the cost log's mark | 0.36.0 |
| 1b | `_lean_spot_targets` and its twins, the new set, the debug switch | 0.36.0 |
| 2 | The opaque pass writes only the targets the frame's posts read | gated by M1 |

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
  never sets the bit holds no lamp pointer. The height fade's lean sets grow to eight (1,740 to 2,700 pointers, about
  21 KiB, made by the first faded batch as today).
- A lean prewarm picks its set exactly as the frame does: the same shadows, spot share, targets and bit. A prewarm
  with the bit makes the twins' pipelines, and the frames with the same post make no pipeline after it (the lazy
  creation log names none). A host that draws some frames with the bit and some without prewarms both.

#### The degrade above the caps

Per frame (each view's lighting, or the call's), when the set has the lamps bit and a lighting has more than 16 lamps
or 16 point lights, a line on stdout once a process: the frame, the counts, the caps, and that the rest aren't drawn.

#### The cost log

A lean frame drawn with the twins (its window frame, pass frame or render into a target) ends its line with
` lamps=lean`, after ` tier=lean`.

### Phase 1b: `_lean_spot` into every colour target

`btbh_gpu_scene_lean_set` returns `SPOT_TARGETS` where it fell to `UNSHADOWED`: the sun's shadow off, the spot's 2D
map on with an occluder share, and the opaque pass into more than one colour target. The set's file,
`production_model_lean_spot_targets.frag` (or its twin), draws the kaiju's shadow as `_lean_spot` does and writes the
six outputs; the pipeline binds what its colour target variant has (five with the auxiliary outputs, six under FSR 3,
two in FSR 3's transparent pass, one in a transparent pass without it). Its samplers and bindings are `_lean_spot`'s
(the spot's map at 5).

With `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0` the frame falls to `_lean_unshadowed` as in 0.35.0, with the same stdout
line. With the switch unset or "1", that line isn't said.

The targets' contents are what `_lean_spot` computes and dropped: the colour, the ambient (diffuse and specular), the
normal, the emission and (FSR 3) the motion, as `_lean` and `_lean_unshadowed` write them. HBAO and SSAO read them as
they read those files'.

### Phase 2 (described, not built): write only the targets the posts read

Today the opaque pass writes the five auxiliary targets whenever any post needs one (`auxiliary_geometry_outputs`:
SSAO's resolve, HBAO, the half-resolution SSR, the cascades or FSR 3). The posts read different subsets (`scene.c`):

- HBAO reads the normal (its trace) and the ambient, the normal and the ambient specular (its resolve).
- SSAO's resolve and the half-resolution SSR read those three and the emission.
- FSR 3 reads the motion (its sixth target) and the colour.

So an HBAO frame, v2's Medium, writes an emission target that nothing reads. Phase 2 would give the colour target
variants a mask of the targets the frame reads and write only those, in both tiers. It multiplies the pipelines by
the masks in use (a few, not 32) and changes every scene file's outputs (a compile-time output mask, or the pipeline's
write masks with the outputs still exported). Its gain is the phone's cost of the targets it drops, which Round 5 put
at 5-6 ms for five against one; dropping one of five is a fraction of that. **Gated by M1:** the Xiaomi's opaque
pass with `_lean_spot_targets` into five targets against `_lean_spot` into one. If the five cost little more than the
one, phase 2 isn't worth its pipelines.

### Metal and Vulkan

The ten files are built like the six lean files: SPIR-V for Vulkan, MSL and a metallib for Metal, from the same
list. Their resources are their base file's, so the Metal indices follow. This PC can't run Metal; the Mac's gate
checks them.

## Identity

- **Every frame without the bit draws as 0.35.0 to the byte, but phase 1b's.** That frame (lean, the sun's shadow
  off, the spot's share on, more than one colour target) now draws the kaiju's shadow; with
  `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0` it draws as 0.35.0 to the byte.
- **The 154 existing shaders' SPIR-V and MSL are 0.35.0's to the byte.** `model.frag`'s new code is under
  `BTBH_LEAN_LAMPS` and `BTBH_LEAN_COLOR_ONLY`, which the existing files don't set (`BTBH_LEAN_COLOR_ONLY` defaults to
  `BTBH_LEAN_SPOT_ONLY`, so `_lean_spot` preprocesses as before).
- **Checked** as the 0.35.0 report did: a base build of `a12d287d7` against this branch with the bit unset and
  `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0`, 0 px across the scene smokes (plain, shared, no runs, verify), the views
  (plain, verify), the lean smoke, the height fade smoke and the TAAU smoke; then without the switch, where only the
  lean smoke's phase 1b pictures may differ. The shader outputs are compared file by file.

## Cost

- **Indicative (this PC):** the SPIR-V instruction counts of the twins and `_lean_spot_targets` against `_lean_spot`
  and `_lean`; a short bench on the RTX 3070 Ti under the perf lock (lean against lean with 12 lamps at night;
  `_lean_spot` into one target against `_lean_spot_targets` into five with HBAO). Recorded under "As built". Desktop
  numbers don't transfer to the Adreno.
- **Expected on the phone:** the lamps about Round 6's step 6 (0.5 ms by day, about 0.5 ms a lamp at a wet night),
  the point lights less a light; `_lean_spot_targets` into five about Round 5's 5-6 ms over `_lean_spot` into one,
  plus the HBAO pass itself (both are what phone Medium asks for). The Mac's measurements on the Xiaomi decide.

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

## Tests

A smoke, `btbh_gpu_scene_mid_tier_smoke` (in `tools/check.ps1` and `tools/check.sh`):

- **Lamps lit at night, near the full tier:** a night scene (no sun, no ambient, no image-based lighting) with lamps
  and point lights over lit ground. The lean frame with the bit against the full frame: within a stated tolerance
  (measured at build, with its margin). Without the bit: no lamp light at all.
- **The bit changes nothing where it can't act:** a lean frame with the bit, no lamp and no point light against the
  lean frame without it (the tolerance measured; 0 px expected), and a full frame with the bit against the full frame
  without it, 0 px.
- **The caps:** a seventeenth lamp and a seventeenth point light, each alone on its patch: lit in the full tier, dark
  in the twins; the stdout line once.
- **Refusals stay:** the radiance cascades with the lean flag and the bit (refused); 41 lamps (refused); a frame with
  the bit whose twin file is missing (refused, naming the file).
- **Phase 1b:** the kaiju's shadow with HBAO and with SSAO on: present with the new set, absent with
  `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0`; the auxiliary targets sane (the normal and ambient targets the lean frame
  writes as `_lean_unshadowed` writes them, but in the kaiju's shadow); the lazy log names `_lean_spot_targets`.
- **The `_fade` twins cut** (a faded batch with the bit and in phase 1b's frame).
- **The prewarm:** with the bit, with phase 1b's frame, and both: the frames after it make 0 lazy pipelines.
- **The switches:** each "1" and "0" against the bit.
- The lean smoke's check of the old fall reads `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS` and checks the fall with "0", the new
  set without it; the flags smoke takes bit 7; the height fade smoke's file list grows by five; Swift's tests check the
  constants.

## Compatibility

- Source and binary compatible: one new enum value in an existing enum, new macros, no struct change.
- A host built against 0.36.0 that sets bit 7 on an older renderer is refused (an unknown bit). v2 guards it with
  `BTBH_GPU_SCENE_HAS_LEAN_LAMPS` at build time and its pinned renderer.
- Phase 1b changes one frame's pixels for the better; `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0` gives 0.35.0's.
- A host that ships its own shader list adds the ten files (the lean frames that need one fail, naming it, without).

## Not in this RFC

- **Item 3, the water and glints surfaces in the lean files.** Lower priority; the coordinator asked to be consulted
  before it starts. World detail and cover stay off on phones.
- The glass's lit windows and the dark scene's spot term in the lean files.
- Folding the lamps and point lights into one light list (a breaking change, noted since CHIMERA's map-look note).

## Phone measurements (for v2's Mac on the Xiaomi)

- **M1 (phase 2's gate):** phone Medium's post with HBAO, the sun's shadow off, the kaiju's share on: main_ms with
  the new set (`_lean_spot_targets`, five targets) against the same frame without HBAO (`_lean_spot`, one target), and
  against `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0` (`_lean_unshadowed`, five targets).
- **M2 (lamps):** phone Medium at a wet night: main_ms with `BTBH_GPU_SCENE_LEAN_LAMPS=1` against `=0`, at 8, 12 and
  16 lamps (v2's `BTBH_LAMPS_LIT`).
- **M3 (the day's cost):** the same by day (no lamp; flashes only).
- **M4 (point lights):** a busy night (fires, flashes, neons) at 16 point lights against few.
- **M5 (the look):** phone Medium on the lean files with both against the full tier's Medium, at night, screenshots.
- **M6 (registers):** Turnip's instruction counts, waves and registers for the ten files.

## Questions

1. **The point-light cap (decision 5):** v2's neons come last, so a busy night draws fires and flashes before neons.
   Should the mid tier put neons earlier, or should the cap rise to 24 or 32 after M4?
2. **The day:** keep the bit set on phone Medium all day (one prewarm, M3's cost), or set it at dusk (two prewarms)?
