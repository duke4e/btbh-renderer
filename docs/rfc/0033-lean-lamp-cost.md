# RFC 0033: The lean lamp twins' cost on the Adreno 650: the twins only on a lit frame, the lean file's wave count, and cheaper lamp and point-light bodies

- **Status:** Draft (2026-12-08) on `feature/rfc-0033-lean-lamp-cost`, branched from `release/0.37.0` at `366d4014a`.
  That commit's shaders are 0.36.0's (`020969b67`) to the byte. The coordinator asked for the analysis, the options
  and the phases. v2 decides what is built.
  - **Phase 1a is built** on `feature/0.38.0-lean-lamps-when-lit` (from `release/0.37.0` at `bbd54be28`), for 0.38.0:
    see "Phase 1a: as built".
  - **Phases 2 (2a's register cut) and 3 are built** on `feature/0.39.0-lean-lamp-cost` (from `release/0.38.0` at
    `f42151f87`), for 0.39.0, after the phone's phase 1a runs: see "Phases 2 and 3: as built". The independent
    review's ten nits are fixed there or written down ("Known (0.39.0)"). Phase 1b's round, 2b and 2c are designs.
  - **Q2 is answered** (the Mac, from Qualcomm's ISA, 2026-12-08): every twin passes its gates, at 17-20 full
    registers and 6 waves. `_lean_lamps` goes from 22 registers to 19, under its plain file's 20, and from 4 waves to
    6. See "Q2: Qualcomm's counts (answered)". The phone runs R15, R18, R14 and R10 are next.
  - **Q1 is answered** (the Mac, from Qualcomm's ISA, 2026-12-08): the register peak sits in the sun's shadow PCF, not
    at the start of the shader. The analysis, phase 2 and phase 3 below take it in.
  - **v2 answered questions 5-8** (2026-12-08). It takes phase 1a's bit when it ships and builds no host-side copy
    meanwhile.
- **Requested by:** Be The Bullet Hell v2, through the coordinator (2026-12-08). v2 ran 0.36.0's lamp twins on its
  phone (RFC 0032's R2-R6) and keeps the lamps off on every phone line: by day they cost 5-6.5 ms and change nothing
  in the picture. It would turn them on if they cost less than about 1 ms by day.
- **Affects:**
  - Be The Bullet Hell v2:
    - Phase 1 asks nothing of it, but its prewarm with the bit makes the plain files' pipelines too.
    - Phase 2's one-output files, if taken, change the file its phone Medium's plain frames draw with, not their
      pixels.
    - Phase 3 moves its lamp-lit pixels by up to 1 level.
  - CHIMERA, Tyrian3D and Be The Bullet Hell (v1, Swift) change nothing: they draw no lean frame.
  - Shaders:
    - Phase 1: none. All 164 files keep their bytes.
    - Phase 2: the eight lamp twins, plus four one-output files if 2b is taken.
    - Phase 3: the eight twins.
- **Depends on:**
  - RFC 0032: phase 1a's twins, and its decisions 2, 4, 5 and 7, which this RFC revisits.
  - RFC 0022: the lean files; Round 5's price of unbound outputs; Round 6's lamp step.
- **Sources:** this repository at `366d4014a`. Every line number below is from that commit. Short names, as in RFC
  0032: `model.frag` is `shaders/gpu/production_model.frag.hlsl`, `scene.c` is `src/gpu/btbh_gpu_scene.c`, `btbh_gpu.h`
  is `include/btbh_gpu/btbh_gpu.h`.
- **Measurements:**
  1. **v2's phone runs.** The kaiju bench on the Xiaomi 12X (Adreno 650, Qualcomm's driver), with the shaders of the
     0.36.0 candidate `020969b67`. The coordinator relayed them on 2026-12-08. R2-R6 are RFC 0032's names.
  2. **Qualcomm's own compiler.** The Mac sent the 0.36.0 shaders through spirv-cross to ES 3.20. The Xiaomi's driver
     (V@0502.0) compiled them; the binary was read back with `glGetProgramBinary` and disassembled with Mesa's
     `ir3-disasm -g FD650`. Relayed the same day. These numbers outweigh (3).
  3. **Mesa's Turnip** under drm-shim as an FD650 (R6). Indicative only.
  4. **Q1, Qualcomm's ISA read for liveness** (the Mac, 2026-12-08): the same binaries (`unset` is `_lean`, `_lamps`
     is `_lean_lamps`), `ir3-disasm`'s listing read for each register's first write and last read, and a component-level
     liveness pass (approximate: no control-flow graph). Instruction numbers below (`l1269` and so on) are that
     listing's.

  Nothing was compiled or measured on this PC for the draft: no shader changed. Phase 1a's verification ran on this
  PC (an RTX 3070 Ti, Vulkan): "Phase 1a: as built".
- **Number:** 0033 follows 0032.

## Summary

- **As built** (the design follows below as it was written):
  - **0.38.0, phase 1a:** the twins only on a lit frame. By day on the phone within ±0.3 ms of the bit off; at High's
    wet night still +26 ms gpu.
  - **0.39.0, phases 2 and 3:** the lights before the sun's taps (A14's way) with one point-light loop and the relief
    kept; cheaper lamp and point-light bodies with their constants in a table of the twins' own. On Qualcomm's ISA
    (Q2) every twin is at 17-20 full registers and 6 waves (`_lean_lamps` 22 → 19, 4 → 6 waves), the lamp body 94-98
    instructions with 3 transcendentals (113 with 7 before), the point body 28 with 1 (32 with 3). The picture: by
    day the plain file's bytes in this PC's smokes, but 7 and 4 px off at 1 level in v2's held-day captures with
    `WHEN_LIT=0` ("Known (0.39.0)"; the default draws the plain file on an unlit frame, so the day picture is
    unchanged); at night within phase 3's contract. The phone's timings are next.
- **The cost:**
  - **At a wet night** (Medium, 12 lamps), the twins add 17.4 ms to the frame (49.5 to 66.9 ms), all of it in the
    opaque pass.
  - **By day, with nothing lit,** they add 5.0 ms on Medium and 6.5 ms on High. The picture is the same.
- **Why, by Qualcomm's compiler:**
  - **Registers.** `_lean_lamps` uses 22 full registers, `_lean` 20. Mesa's A650 rule (waves = 2 × floor(64 /
    registers)) fits every pair measured so far. By it the twin runs 4 waves and `_lean` 6: the twin is one register
    over the 6-wave line, which is 21.
  - **No light, still the cost.** With nothing lit the twin runs only its guards. The day's cost is the third of the
    waves it loses, plus its larger code: 2,187 instructions against 1,743.
  - **Loops and preamble.** Qualcomm keeps all three light loops as loops and has no preamble. Turnip's unrolling and
    hoisting don't happen on the phone.
- **What holds the 22nd register (Q1, from Qualcomm's ISA):**
  - **Where the peak is.** Not in the lamp code. In both files the highest register is set in the second copy of the
    sun's 9-tap shadow PCF (3 × 3 comparison taps, the tent weights, the weighted sum normalised by `rcp(wx · wy)`).
  - **What the twin adds there.** It keeps 49 components live through that peak against `_lean`'s 37: 12 more, three
    vec4. They are the lamp loop's inputs, computed before the PCF and read only after it: a copy of the world
    position, the lamp count, and the loop's per-pixel invariants (Schlick's (1 - N·V)^5, the roughness clamp, alpha²
    and 1 - alpha², f90 and f90 - F0, albedo / π).
  - **The draft's suspect was wrong.** The unlit relief's four taps stay live for about 1,450 instructions, through the
    first PCF copy, but not across the peak. Dropping the relief (v2 has no batch that needs it) is still fine, but it
    isn't the register fix.
  - **So the lever** is to keep those inputs out of the PCF: compute them after it, or let less be hoisted before it.
    One register less at the peak (4 components of the 12) gives back `_lean`'s 6 waves.
- **Where a lit night's 17.7 ms (gpu) go, roughly:**
  - about 5 ms: the fixed cost (R3);
  - about 8.2 ms: the point lights (R4, about 14 of them);
  - about 4.5-5.9 ms: the 12 lamps (R2's slope is 0.43-0.49 ms a lamp).

  The point lights are the largest lit share. Their body is only 32 instructions, but it holds 3 transcendental
  operations and many pixels are within reach.
- **Phase 1 (cheap, measurable, no shader change):**
  - **1a. The twins only on a lit frame.** The bit allows the twins. The renderer draws them only when the frame's
    lighting lights something they draw: a lamp among the first 16 with an energy above 0, a point light among the
    first 16 that can add anything, or the lens's glow. A prewarm with the bit makes both blocks of pipelines, so no
    flip compiles. Every other frame draws the plain file, whose picture is the twin's, so R3's 5-6.5 ms go to 0 on
    those frames. This revises RFC 0032's decision 2 ("Never flip, revisited"). Built for 0.38.0; v2 takes the bit
    when it ships and builds no host-side copy meanwhile.
  - **1b. A diagnostic round.** Compile-only variants go through the Mac's Qualcomm route: the ways of keeping the
    light loops' inputs out of the PCF (A14, A15) with the other cuts, each counted. One phone probe splits R3 into
    occupancy and code size. Neither ships.
- **Phase 2 (registers): every twin at 21 full registers or fewer on Qualcomm, so it keeps `_lean`'s 6 waves:**
  1. Byte-identical cuts first, aimed at the PCF peak: the lights evaluated before the sun's shadow (their sums carried
     across it, the final adds in today's order), or their per-pixel invariants computed after it; `[loop]` on the
     point lights. Dropping the unlit relief rides along (v2 never needs it), for its texture ops, not the peak.
  2. If v2 wants them, one-output lean files for v2's Medium. This is RFC 0032's question 4; Round 5 priced the
     unbound outputs at 5-6 ms. v2 takes them per phone line if Medium's picture is identical and an R-run shows a
     gain.
  3. Half precision only if 1 and 2 aren't enough.

  Gate: with the twins forced, by day, no more than 1 ms over the plain file.
- **Phase 3 (each light's body, for the night):** lean-only copies of the light functions, within 1 level of
  today's (v2: acceptable).
  - The lamp body goes from 113 instructions with 7 transcendental operations to about 90 with 4.
  - The point light goes from 32 instructions with 3 to about 24 with 1, and none out of reach.
  - The CPU supplies the per-light constants (option 1). Q1 found exactly two reciprocals that read only constants: 1/r²
    per lamp and 1/radius per point light. This is minor, as the coordinator expected: one of the lamp's seven
    transcendental operations, one of the point light's three.
- **Open questions:**
  - **Answered:**
    - "Does Qualcomm's compiler hoist?" Not into a preamble: it has none. Within the shader it does: the lamp loop's
      per-pixel invariants are computed once, before the loop, and that is what costs the register (Q1). Each lamp's
      1/r² still runs per pixel inside the loop.
    - Which value holds the 22nd register: the lamp loop's inputs, live through the PCF (Q1).
    - v2's day point lights: none on a quiet day; VFX flashes at half energy in combat, often but for a few frames
      each (question 5).
    - v2's unlit relief, one-output files and phase 3's math (questions 6-8).
  - **Still open:**
    - how much of v2's combat day draws the twins under phase 1a (R8, R11);
    - whether the occupancy is the day's whole cost (R12).

## Need

### What v2 measured (0.36.0's twins, the kaiju bench, the Xiaomi 12X)

**R2, a wet night, Medium, twins on against off.** All of it is in the main (opaque) pass. The transparent pass, the
post and the volumes don't move.

| Lamps lit | Frame Δ | gpu Δ | main Δ |
|---|---|---|---|
| 8 | | +15.5 | +15.7 |
| 12 | +17.4 (49.5 to 66.9) | +17.7 | +17.4 |
| 16 | | +19.4 | +19.1 |

**R3, by day, nothing lit, twins against the plain lean file.** The picture is identical. High: +6.5 ms (main +6.4).
Medium: +5.0 ms.

**R4, the point-light cap** (12 lamp pools lit; on average 14.4 point lights, at most 18):

| Cap | Result |
|---|---|
| none | frame 66.9 ms, gpu 68.07 ms |
| 16 | the same |
| 12 | 0.8 ms less |
| 8 | 2.5 ms less |
| 0 | gpu 59.90 ms (8.2 ms less) |

That is about 0.7 ms a light for the first 8 and about 0.3 ms a light for lights 9-16.

**R5, the look.** Counting pixels that differ by more than 2 levels:
- the lamps change 12.6 % of the pixels, against no lamps;
- against the full tier, the frame with lamps differs in 25.4 %, the frame without them in 35.5 %.

So the twins bring the lean frame about halfway to the full tier: fire lighting the kaiju and the ground, lamp pools
on the parked cars.

**v2's decision:** the lamps stay off on every phone line. It would turn them on if they cost less than about 1 ms by
day.

### What the compilers say

**Qualcomm** (the Xiaomi's driver through the GLES binary route, disassembled by `ir3-disasm`):

| | `_lean` | `_lean_lamps` |
|---|---|---|
| Non-nop instructions | 1,743 | 2,187 (+444) |
| Highest full register + 1 | 20 | 22 |
| Waves (Mesa's A650 rule) | 6 | 4 |
| Texture ops | 36 | 41 |
| Branches | 102 | 124 |
| Loops | 1 | 4 |
| rsq / rcp (static) | 12 / 46 | 16 / 60 |
| Preamble | none | none |

The Mac's reading of the twin's code (corrected by Q1):
- **The lamp pools** are one loop behind a uniform early-out at 0 lamps: 113 instructions a lamp (3 rsq, 4 rcp, 8
  indirect constant reads). The "16-instruction inner loop" of the first reading isn't a loop: it is the N·L ≤ 0
  branch back to a shared zero stub (l3671 to l3805). A lamp out of reach branches straight to the increment (l3809).
- **The point-light loop** is 32 instructions and appears twice (l1406-1461 and l2699-2754), each copy followed by a
  test of `unlit_enabled` bit 32 (`and.b rX, r14.z, 32`). The Mac reads it as one loop duplicated across that branch.
  By the source the two copies are the two call sites, the unlit path's (3249) and the lit path's (3556), and bit 32 is
  the outputs' HBAO normal scale (`ssao_normal_scale`, 2175), which follows each path. Either way a pixel runs one copy.
- **At 0 lamps and 0 lights,** the extra per-pixel work is the guards alone.

**Turnip** (R6, indicative):

| File | Waves | Full regs | Instructions | Preamble | Code (B) | Loops | Spills | Consts |
|---|---|---|---|---|---|---|---|---|
| `_lean` | 10 | 12 | 1,472 | 613 | 3,328 | 0 | 0 | 88 |
| `_lean_fade` | 10 | 12 | 1,574 | 635 | 3,428 | 0 | 0 | 88 |
| `_lean_lamps` | 6 | 21 | 2,531 | 1,969 | 7,136 | 1 | 0 | 244 |
| `_lean_lamps_fade` | 6 | 21 | 2,641 | 1,958 | 7,172 | 1 | 0 | 244 |

What Turnip did differently:
- It unrolled the bounded light loops but one: about 16 lamp blocks, each behind a uniform flag and a branch.
- It hoisted the iterations' uniform math into its preamble: 41 rsq, 75 rcp.

What the comparison shows:
- **The same growth.** Qualcomm's per-pixel growth (+444) matches Turnip's main-body growth (+449). It doesn't match
  main plus preamble (about +1,700).
- **The wrong side of the line.** Turnip put the twin one register under the 6-wave line, Qualcomm one over. This RFC
  decides on Qualcomm's numbers.

**Mesa's A650 rule:**
- **The rule:** waves = 2 × floor(64 / full registers).
- **The fit:** it matches every pair in RFC 0022's tables and in both tables above: 9 → 14, 12 → 10, 16 → 8, 20 → 6,
  21 → 6, 22 → 4, 32 → 4.
- **The lines:** up to 16 registers, 8 waves; up to 21, 6; up to 32, 4.
- **For the lean files:** `_lean` sits one register under the 6-wave line. The twin is one over it. Anything that
  holds the twin to 21 gives back the waves `_lean` has.
- **The caveat:** whether Qualcomm's hardware follows the same rule is not proven; R12 measures the effect directly.
  The half registers don't change either count (Q1: `_lean_lamps`'s highest aliases a full register's half, `_lean`'s
  is a short temporary).

### Where a lit night's cost goes (an estimate from R2-R4)

| Part | gpu ms at 12 lamps | From |
|---|---|---|
| The twins' fixed cost (occupancy, code) | about 5 | R3 (Medium, by day) |
| The point lights (about 14) | about 8.2 | R4: gpu 68.07 at no cap, 59.90 at cap 0 |
| The 12 lamps | about 4.5-5.9 | The rest of R2's +17.7; R2's slope, 0.43-0.49 ms a lamp |
| **Total** | **+17.7** | R2 |

How to read this:
- **The fixed cost** may differ at night: R3 measured it by day.
- **The point lights** are the largest lit share, at about 0.7 ms a light for the first 8. That is far more than 32
  instructions would cost at full rate over the frame's pixels. Two things expose it:
  - each in-reach pixel takes three transcendental operations in a dependent chain (a square root and two
    reciprocals);
  - at 4 waves there is little to hide their latency with.

  So the waves matter at night too. Phase 2 lowers the lights' cost as well as the fixed cost.

### What RFC 0032 decided, and why

- **Decision 2: the bit picks the twins, not the lamp count.** Picking by count would flip the files at dusk or with
  a flash. Each flip would make pipelines the prewarm hadn't made: a cold compile mid-game, 78-123 ms each on the
  phone. With the bit, the host decides and prewarms with it. The header says so: the files "never flip with dusk or
  a flash" (`btbh_gpu.h` 2684-2687).
- **Decision 4: the full shaders' functions, not a cheaper copy.** The lamps go through the same BRDF, so the wet
  street keeps its glints.
- **Decision 5: the caps.** 16 lamps and 16 point lights, `min(count, 16)` in the shader. "The loop is dynamic, so
  the cap costs no registers." Qualcomm confirms the loops stay loops.
- **Decision 7: what the twins keep,** among it "an unlit surface's relief from its albedo".
- **Decision 10: siblings, not a uniform switch in the six plain files.** A switch would put the loops' code and
  registers in every lean frame. R3 shows that cost lands on the twins the same way.

## Analysis: the cost, from the source

### What the twins add to the lean file

Everything below sits under `BTBH_LEAN_LAMPS` or depends on the counts it opens (`model.frag` 950-958, 1104-1113).
Everything else in `shade_fragment` is the same code in both files.

| Where (`model.frag`) | What | Runs on a frame with nothing lit |
|---|---|---|
| 2969-2983 | The unlit relief's four albedo taps and the texture's size, under `(unlit_enabled & 3) != 0 && material_factors.x < 0`. Dead in `_lean` (its `lit_normal` feeds a loop of 0); alive in the twins until the unlit branch (3193-3202). | Only on unlit batches with a negative normal scale |
| 3022-3029 | The lamp lens's glow (pattern 6): `emission += albedo · (window_glow · light factor) · 8`, after the surface detail | A multiply-add on pattern 6; adds 0 by day |
| 3247-3250 | The point lights on unlit surfaces (`evaluate_point_lights` with `lit_normal`, eased) | The loop's guard; the easing returns its 0 |
| 3544-3553 | The lamps (`evaluate_lamps`, `[loop]`, the first 16) | The guard |
| 3554-3557 | The point lights on lit surfaces, times `albedo (1 - 0.7 metalness)`, eased under the ceiling | The guard; the easing |

**Qualcomm's growth, read against the source (Q1 confirms the parts it traced):**
- **Texture ops, +5:** the relief's four taps and its `GetDimensions` (Q1: `getsize` and four `samb`, on a path the
  uniform condition skips).
- **rsq, +4:** the lamp body's three (the light vector, `stable_normalize`'s second normalize of it, the half vector),
  and the relief normal's `normalize`.
- **rcp, +14:** the lamp body's four, each point copy's two (Q1: `rcp(max(d, eps))` and 1/radius, beside a `sqrt`) and
  the relief path's two (1/size) make 10. The easing's divides (two in each of its two calls, live once the added light
  can be other than 0) probably make the other four; Q1 didn't trace them.
- **Loops, +3:** the lamp loop and the two point-light copies.

So the static counts are the loops' own per-iteration work, once each. Nothing needs a per-lamp table folded into the
constant file to explain them. Each lamp's uniform reciprocal (1/r²) is computed per pixel, inside the loop (Q1;
"Turnip against Qualcomm" below).

### Registers: what the twins keep alive that `_lean` doesn't

The draft read the source for suspects and guessed that the peak sat at the shader's start, where the unlit relief's
four taps are. Q1 read the liveness from Qualcomm's binary (approximate: component level, no control-flow graph) and
found otherwise.

**Where the peak is.** In both files, in the sun's 9-tap PCF (`tent_shadow_visibility_pcf`, by way of
`primary_directional_visibility`): nine comparison taps, the tent weights, and the weighted sum normalised by
`rcp(wx · wy)`.
- The shader holds the PCF twice: the unlit path's (3164, for an unlit batch that takes the sun's shadow; l1269-1322)
  and the lit path's (3460). The peak is in the lit path's.
- `_lean_lamps`: r21 is first written at l2015 (`add.f r21.x, r3.y, (2.0)`, a tent offset) and last read at l2151 (the
  weight sum; the normalise follows at l3308). 49 components are live across l2005-2160.
- `_lean`: r19 is written at l1869 (the weight sum) and last read at l1910. 37 components are live across l1755-1913.
- The difference is 12 components: three vec4.

**What the twin keeps there.** Q1's list of the twin's extras, each read only after the PCF, by the light loops:
- a copy of the world position (r1.w, r2.x, r2.y), made at l1625-1643 and read at l2503-2505 for each lamp's delta
  (`lamp_position_reach[i].xyz - P`);
- the lamp count (r13.w, `c39.x`);
- the lamp loop's per-pixel invariants, read in its setup (l2454-2462) and one inside it (l2543): Schlick's
  (1 - N·V)^5, the roughness clamp, alpha² and 1 - alpha², f90 and f90 - F0, `albedo / π`;
- three values that the lit path's point loop reads at l2762-2767.

In the source all of these belong to `evaluate_lamps` and `evaluate_point_lights`, called after the sun's visibility
(3544-3557). Qualcomm hoists the lamp loop's invariants out of the loop (none is in the 113 instructions) and computes
them, with the copy of the world position, before the PCF, so they stay live through it.

**What Q1 rules out:**
- **The relief's four taps** (the draft's suspect). Each is reduced at once to a scalar (r6.w, r7.x, r7.y, r7.z). The
  taps sit near the start (l107-113, on a path the uniform condition skips) and the four scalars live until l1572-1579
  (r7.x until l1651): about 1,450 instructions, through the unlit path's PCF but not across the peak.
- **The shader's start:** the light factor and the start's fetches don't set the highest register in either file.
- **The half registers.** `_lean_lamps`'s highest, hr32 (`cov.s32s16 hr32.x, c226.y` at l79, a uniform int held until
  l799), aliases r16.x's half: it adds nothing beyond r21. `_lean`'s hr5 is a short bool temporary (l48-53).
- **The tail's accumulators and the per-lamp temporaries** (the lamp sum beside `lighting`, the BRDF's partials): they
  don't set the highest register.

**The lever (phase 2).** Keep the light loops' inputs out of the PCF: compute them after it, or let less be hoisted
before it. Under Mesa's rule one register less at the peak (4 of the 12 components) gives back `_lean`'s 6 waves.
Phase 1b's A14 and A15 try two ways.

### Each lamp: Qualcomm's 113 instructions, from the source

`evaluate_lamps` (1094-1143) calls `evaluate_directional_light` (869-943) once for each lamp within reach. Its parts:

| Part | Source | Ops (estimate) | Transcendental | What kind |
|---|---|---|---|---|
| The lamp's data | `lamp_position_reach[i]`, `lamp_color_energy[i]` | 8 indirect reads | | per lamp |
| The reach test | `delta`, `d²`, `r² = w·w`, compare | ~8 | | `r²` per-lamp constant |
| Fade and falloff | `1 - d²/r²`, `fade² core² / (d² + core²)` | ~7 | rcp(r²), rcp(d² + core²) | **1/r² per-lamp constant**; `core²` per draw, already outside the loop |
| Direction | `-delta · rsqrt(max(d², 1e-6))` (1130) | ~5 | rsq | per pixel |
| Energy test | `light_energy <= 0` (882) | ~2 | | per-lamp constant |
| A second normalize | `stable_normalize(-light_direction)` (886): the vector is already unit length | ~8 | rsq | **redundant** |
| N·L test | dot, compare | ~4 | | per pixel |
| Half vector | `stable_normalize(view + light)` (895) | ~10 | rsq | per pixel |
| N·V, L·H, N·H | dots, clamps | ~10 | | **N·V the same for every lamp** |
| Burley diffuse | `fd90`, two Schlick terms, `albedo (1 - m) / π ·` … | ~16 | | **Schlick(N·V) and `albedo (1 - m) / π` the same for every lamp** |
| GGX D | `distribution_ggx` (846) | ~6 | rcp | **alpha the same for every lamp** |
| Smith G | `geometry_ggx` (855) | ~6 | rcp | per pixel |
| Fresnel | `f0 + (f90 - f0) · Schlick(L·H)` | ~10 | | **f90 and f90 − F0 the same for every lamp** |
| Combine | `(diffuse + specular) · colour · energy · falloff`, `+=` | ~12 | | `colour · energy` per-lamp constant (but the multiplication order matters) |

The ops are estimates from the source; they count the same-for-every-lamp terms in the rows where the source computes
them, but Qualcomm computes those before the loop (Q1). Qualcomm's dump counts 113 instructions, 3 rsq and 4 rcp. The
transcendental column matches it exactly.

Q1's trace of one iteration (a do-while):
1. Table A (the position, the reach) and the reach test, which branches to the increment.
2. Table B: the energy (0 or less skips) and the colour.
3. The light vector's rsq, then `stable_normalize`'s length test and its second rsq (Q1 calls it a cone test against
   `c214.w`; by the source it is the test against 1e-8, 886). N·L ≤ 0 jumps to the shared zero stub.
4. The half vector's rsq, N·H, D's rcp, G's rcp, the per-lamp Schlick (1 - L·H)^5 mixed with the hoisted f90 - F0.
5. The falloff, (1 - d²/r²)² over (d² + core²), with its rcp.

**What is truly per-lamp constant (option 1's question):**
- 1/r² (one of the seven transcendental operations), r², the energy test, and colour × energy.
- About 5 of the 113 instructions. Option 1 is minor for lamps, as the coordinator expected.

**What is per pixel but the same for every lamp:** N·V and its clamp, Schlick(N·V), alpha, f90, f90 − F0, and
`albedo (1 - metalness) / π`. Qualcomm already hoists them: they are computed once a pixel, before the loop, and none
is in the 113 (Q1). That hoist is what holds the 22nd register ("Registers" above), so hoisting saves nothing more
here, and phase 2 may move them later instead.

**Can the 113 shrink?** Yes:

| Change | Saves a lamp, a pixel in reach | Identity |
|---|---|---|
| Drop the second normalize of a unit vector | 1 rsq, about 7 | The light vector's last bits: within 1 level |
| 1/r² from the CPU | 1 rcp, about 2 | The dump's rcp shows the driver divides as rcp then multiply; the CPU's 1/r² is correctly rounded, the GPU's rcp isn't: within 1 level |
| D and G under one reciprocal | 1 rcp, about 2 | Within 1 level |
| Colour × energy from the CPU, and a scalar-first combine (one vec3 multiply each for the diffuse and the specular) | about 6-8 | The multiplication order changes: within 1 level |
| The energy test gone (the CPU drops lamps of energy 0, keeping the order) | about 2 | Exact: such a lamp adds exactly 0 |
| **All of the above** | **113 to about 90; 3 rsq + 4 rcp to 2 + 2** | Within 1 level |
| The same-for-every-lamp terms hoisted | nothing: Qualcomm already does (Q1) | |
| A Lambert diffuse for lamps (no Burley) | about 10 more | A look change on dry ground: rejected (RFC 0032 decision 4) |

### Each point light: 32 instructions

`evaluate_point_lights` (947-976) does the following:
- the vector to the light and its length (a square root), computed before the reach test, so every pixel pays it
  for every light;
- the test;
- `1 - d / radius`, a reciprocal of a per-light constant;
- the facing, `dot(normal, to_light / max(d, 1e-4)) · 0.7 + 0.3`, with a second reciprocal and a vec3 scale;
- falloff², times the energy, times the colour, added in.

It runs in two loops: the unlit path's and the lit one's. Q1: each copy reads 8 constants indirectly a light (two
tables, the index from 118 in steps of 2) and takes three cat4 operations: a `sqrt` (the distance), `rcp(max(d, eps))`
and 1/radius, which reads only constants. The body is branchless (the reach is a `sel` on d < r), so every pixel pays
all three for every light.

The rewrite:
- **Test first.** Test d² against r² before anything transcendental, so out-of-reach pixels pay none.
- **One rsq.** It gives both the distance (`d² · rsq`) and the direction. Scale the dot product instead of the
  vector.
- **From the CPU:** 1/r, and colour × energy.

32 instructions go to about 24 for a pixel in reach. The square root and two reciprocals go to one rsq, and to none
out of reach. The result is within 1 level: the rounding of the distance changes.

### Turnip against Qualcomm

- **What Turnip did:**
  - It unrolled the bounded light loops but one.
  - It hoisted each unrolled block's uniform math (such as 1/r² and 1/radius, once per block) into its preamble:
    1,969 instructions against 613.
  - Its uniform math therefore cost nothing per pixel.
- **What Qualcomm does:**
  - It keeps the three loops and has no preamble. The same math runs per pixel, once per iteration.
  - So the coordinator's guess, that Qualcomm "probably folds them into the const file", isn't needed: the reciprocals
    are inside the loop bodies, one of each statically, one per lamp per pixel dynamically. Q1 confirms it: the lamp
    body's `mov r11.y, c<a0.x+19>; mul r11.y, r11.y, r11.y; … rcp r11.y` is 1/r², and the point body's 1/radius is the
    same kind. These are the only two reciprocals of constants alone; the other rcp take per-pixel values.
- **Two different shapes.** Turnip's loops are unrolled, Qualcomm's rolled. Phase 2 adds `[loop]` to the point-light
  loops so that both compilers see the same shape. T1 checks that Turnip then keeps all three rolled.
- **What Turnip is still good for:** the instruction growth of a change, as a quick parity check. Not the registers,
  the waves or anything uniform.

### Unrolled or rolled (option 5)

- **Unrolled.** Unrolling the lamps on Qualcomm would turn 8 indirect constant reads a lamp into direct ones. It would
  add about 15 × 113 ≈ 1,700 instructions to each twin, so the code would roughly double. Code size is half of what
  the day's cost is suspected to be.
- **Packing blocks into a loop.** That is the reverse direction, and Qualcomm's shape already.
- **Verdict:** keep the loops, mark the point lights `[loop]` as the lamps are, and leave unrolling pairs of lamps as
  a later experiment for the night only.

## Never flip, revisited (RFC 0032's decision 2)

**The proposal:** the bit allows the twins, and the frame's lighting picks them.
- **Lit:** a frame with the bit draws the twins when any lighting it draws with lights something the twins draw:
  - a lamp among the first `BTBH_GPU_SCENE_LEAN_MAX_LAMPS` with an energy above 0;
  - a point light among the first `BTBH_GPU_SCENE_LEAN_MAX_POINT_LIGHTS` with an energy other than 0, or with any
    value that isn't finite;
  - or `window_glow` above 0 (the lens's glow on pattern 6).
- **Which lightings:** each view's own, or the call's, the way `btbh_gpu_scene_lean_spot_share` reads them
  (`scene.c` 14220).
- **Not lit:** the frame draws the plain file.
- **Prewarm:** a prewarm with the bit makes both blocks of pipelines.

How it answers each reason behind decision 2:

- **Prewarm and compiles.**
  - **No compile at a flip.** The prewarm with the bit makes both the plain files' and the twins' pipelines for its
    set, so a flip at dusk or with a flash compiles nothing. This is RFC 0030 phase 1b's pattern: one prewarm that
    covers frames with and without a feature.
  - **The price.** The plain block on top of the twins' block: twice v2's lean pipelines, at 0.08-0.15 s each cold on
    the phone (RFC 0022, Round 6), less once the driver's cache is warm. R10 records the count and the wall time.
- **Pipeline switches.** A frame uses one block or the other, never both, so no batch binds more than it does today.
  A present of views takes the union: if any view is lit, the whole frame draws the twins.
- **Hitches.**
  - **Compiles:** none once prewarmed. A host that never prewarmed with the bit compiles at its first lit frame, as
    0.36.0 compiled at its first frame with the bit.
  - **The frame-time step.** A flip changes the frame's cost by the twins' fixed cost (R3: 5-6.5 ms) plus the light's
    own. A flash by day shows as that step for the flash's frames. Phase 2 makes the step small.
- **The picture.**
  - **Identical when nothing is lit.** Every term the twins add is exactly 0: the loops run zero times, the easing
    returns its zero input, and the lens glow adds `albedo × 0`.
  - **Measured.** The mid-tier smoke's "the bit changes nothing where it can't act" is 0 px on the desktop, and R3
    found the phone's picture identical. Phase 1a's smoke compares the two files directly: "Phase 1a: as built".
  - **History.** The temporal history (FSR 3, the phone TAAU) sees the same picture across a flip.
  - **The energy rule is exact, light by light:**
    - **Lamps.** A lamp of energy 0 returns 0 at 882. The lighting already refuses negative or non-finite lamp values
      (`scene.c` 10057-10064).
    - **Point lights** aren't validated. The twins draw a negative energy as darkening, and a value that isn't finite
      as a NaN. Only an all-finite point light of energy 0 adds exactly nothing (`colour × 0`), so only such a light
      leaves the frame unlit. A frame with a broken point light keeps 0.36.0's twins and their pixels.
- **Why the renderer and not only v2.**
  - **v2 could do it without a renderer change:** set the bit only on lit frames and prewarm both posts. It chose not
    to (question 9): it takes the renderer's bit.
  - **What the renderer's version adds:** the test stays in step with what the twins draw (the caps, the energies,
    the lens glow, every view), and one prewarm covers both blocks.
- **A/B.** `BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT=0` draws the twins on every frame with the bit, as 0.36.0 did.

The header's promise changes. A frame with the bit and nothing lit now draws the plain file, with the same pixels. The
host still decides when the twins are possible, and the prewarm still knows every pipeline a frame can use.

## Options weighed

| # | Option | Day (nothing lit) | Day (a flash) | Night | Identity | Cost and risk | Verdict |
|---|---|---|---|---|---|---|---|
| 1 | Per-light constants from the CPU | 0 | small | Lamps: 1 rcp and about 4 ALU a lamp-pixel; points: 1 rcp a light-pixel | Within 1 level | Where to put them: the arrays' tails the twins never read in a lean frame (`lamp_position_reach[16..]`, `point_lights[32..]`), so no layout change. Check that no file in a lean frame reads those slots. | **Phase 3**, with the bodies |
| 2 | Twins by kind (lamps only, points only, both) | 0 with phase 1 | A points-only twin may keep `_lean`'s 20 registers (its loop needs no view, roughness or F0) | none | Exact | 8 more files (4 shadow sets × fade), a third block of pipelines, a third prewarm set. Lamps-only twins have no use: a lamp-lit night has fires and neons. | **Only points-only, only if** Q2's A3 stays at 21 or fewer, phase 2 can't get the combined twin there, and R11 shows days often have point lights |
| 3 | The plain file on a frame that lights nothing | **R3's cost to 0** | none (the twins draw) | none | Exact | The prewarm makes twice the lean pipelines. The frame-time step at a flip. | **Phase 1a** |
| 3b | The same per batch: a batch beyond every light's reach draws the plain file | 0 | most batches stay plain | Saves the far batches' fixed cost | Exact, if the bounds are conservative | The world box must hold the curvature, the height lift and the skinned pose (`btbh_gpu.h` 961-1026). Lens-glow batches stay twins at night. More pipeline switches within a frame. | Later, after phase 2's numbers |
| 4 | Register cuts: the light loops' inputs kept out of the sun's PCF (Q1's 12 components), then accumulators, half precision | **to about 0 if the twins reach 21** | the same | the fixed share, and the lights' latency | Exact for the reorders; within N levels for half precision | Fragile: the driver's scheduler and allocator decide (RFC 0022: "codegen luck"), but Q1 names the values to move | **Phase 2**, picked by the ablation |
| 5 | The lamp loop unrolled, or blocks packed into a loop | worse (2× code) | | 8 direct reads a lamp | Exact | Code size | **No**; `[loop]` on the point lights only |
| 6 | One-output lean files for one-target frames (v2's Medium): `_lean_color` and its twin | Plain and twins both gain Round 5's output saving (5-6 ms on `_lean_spot`) | | the same | Exact in colour | 4 files (with the `_fade` twins). The `#error` that ties `BTBH_LEAN_COLOR_ONLY` to the spot cut (`model.frag` 63-65) goes. Medium's plain frames change file. | **Phase 2b, if v2 wants it** (RFC 0032's question 4); A8 says what it frees |
| 7 | The unlit relief dropped from the twins (or held as two differences) | none at the peak (Q1: its taps aren't live across it); five texture ops and two rcp fewer on its path | | | Dropped: changes only unlit batches with a negative normal scale under point lights, which v2 never draws (question 6). Two differences: exact. | A documented difference from the full shaders | **Phase 2a**, dropped (v2's answer); not the register fix |
| 8 | Lamps in a pass of their own, or a light texture on the ground | | | Removes the loop from the opaque pass | Look change | The pass needs albedo, roughness and normal targets (M1 prices a target at 3.5 ms), or loses the glints | **No** |
| 9 | A cheaper lamp BRDF (Lambert, no Burley) | | | about 10 instructions a lamp | Look change | RFC 0032's decision 4 | **No** (phase 3 keeps the BRDF) |

## Recommendation: phases

| Phase | What | Shaders | Picture | Release |
|---|---|---|---|---|
| 1a | The twins only on a lit frame; the prewarm makes both blocks; the switch | none | Exact | the next (0.38.0, if the coordinator places it there) |
| 1b | The diagnostic round: compile-only variants for Q2, the occupancy probe R12 | `diag/lean-lamp-cost`, not merged | none | with 1a |
| 2a | Byte-identical register cuts in the twins | the 8 twins | Exact on the desktop; phone within 1 level | built for 0.39.0 with phase 3 (the lights before the taps, the relief kept; "Phases 2 and 3: as built"). The reorder alone is exact; shipped with phase 3, the twins are under phase 3's contract. Q2: 17-20 registers, 6 waves |
| 2b | One-output `_lean_color` and `_lean_color_lamps` (and `_fade`) for one-target frames | 4 new | Exact in colour | if v2 asks |
| 2c | Half precision for the lights' sums and colours | the 8 twins | Within 2 levels at 99.5 % of pixels | only if 2a and 2b leave a twin over 21 |
| 3 | Lean-only lamp and point bodies; CPU constants | the 8 twins | Within 1 level | built for 0.39.0 with 2a (the constants in a table of the twins' own). Q2: the lamp body 94-98 instructions with 3 cat4, the point body 28 with 1 |

### Phase 1a: the twins only on a lit frame

**What:**
- **The lit test.** `btbh_gpu_scene_lean_lamps_lit(lighting, views, view_count)` goes beside
  `btbh_gpu_scene_lean_spot_share` (`scene.c` 14220). It applies the test above to each lighting the frame draws with.
- **The setup.** `btbh_gpu_scene_prepare_frame` (14885-14888) sets `BTBH_GPU_SCENE_LEAN_LAMPS` only when the bit is
  set and either the frame is lit or the switch is `0`.
- **The prewarm.** A prewarm with the bit ensures both blocks (`lean_pipelines[0]` and `[1]`, `scene.c` 942) for its
  set and targets.
- **The cost log.** ` lamps=lean` as now. A frame with the bit drawn plain says ` lamps=idle`.
- **The switch.** `BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT`, read as the other switches are.
- **No shader change.**

**The header** (the bit's comment, `btbh_gpu.h` 2684-2687). The bullet "The bit picks the twins, not the lamp count"
becomes:

```c
     * - The bit allows the twins; the frame's lighting picks them (RFC 0033, since 0.38.0): a frame with the bit draws
     *   with the twins when a lighting it draws with (each view's, or the call's) lights something they draw: a lamp
     *   among the first BTBH_GPU_SCENE_LEAN_MAX_LAMPS with an energy above 0, a point light among the first
     *   BTBH_GPU_SCENE_LEAN_MAX_POINT_LIGHTS with an energy other than 0 or a value that isn't finite, or window_glow
     *   above 0. Otherwise it draws with the plain files, whose picture is the same. A prewarm with the bit
     *   makes both files' pipelines, so a flip at dusk or with a flash makes none. The debug switch
     *   BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT=0 draws the twins on every frame with the bit, as 0.36.0 did.
```

and `#define BTBH_GPU_SCENE_HAS_LEAN_LAMPS_WHEN_LIT 1`.

**Picture contract:** byte-identical to 0.36.0 on every frame.
- An unlit frame draws the plain file, whose pixels are the twins'.
- A lit frame draws the same twin file as 0.36.0.
- All 164 SPIR-V and MSL outputs are 0.36.0's to the byte.

**Identity tests and smokes:**
- **The base comparison.** A base build of `366d4014a` against the branch: every scene smoke (plain, shared, no runs,
  verify), the views, the lean, lean look, height fade, TAAU, FX card, cover, prepass, half-resolution SSR, PCF, soft
  fade and distortion smokes, 0 px. Two arms: the switch unset, and at `0`.
- **The shader outputs,** compared file by file: 0 bytes changed.
- **`btbh_gpu_scene_mid_tier_smoke` gains:**
  - **Nothing lit.** Bit set, no lamps or point lights, `window_glow` 0: the plain file draws. The lazy log names
    `production_model_lean*.frag` without `_lamps`, and the cost line says ` lamps=idle`. The frame is 0 px against
    the bit unset and against the switch at `0`.
  - **Each trigger alone** draws the twin, 0 px against the switch at `0`:
    - one lamp;
    - one point light;
    - `window_glow` alone, with a lens batch.
  - **What doesn't count:**
    - 16 lamps of energy 0 and a seventeenth lit: the plain file (beyond the cap);
    - an all-finite point light of energy 0: the plain file.
  - **What does count:** a point light of negative energy draws the twin, and so does one with a value that isn't
    finite. Each frame is 0 px against the switch at `0`.
  - **Views.** One lit view and one unlit: the twins.
  - **Prewarms.** A prewarm with the bit makes both blocks. Then a sequence of unlit, lit, unlit and dusk-like frames
    (lamps fading in from energy 0) makes 0 pipelines: through a present, a present of views, a render into a target
    and a target view. A prewarm without the bit still makes the plain block only.
  - **The switch's values:** `0`, `0` with CR LF, `1`, another value, unset.

**Phone acceptance (the Mac):**
- R8, R9, R10, R11 ("Phone runs").
- The gates:
  - **R8:** by day with nothing lit, bit on against bit off within 0.3 ms (R3: +5.0 / +6.5).
  - **R9:** the night within 0.5 ms of R2.
  - **R10:** 0 pipelines made after the prewarm.

**Compiler counts:** none: no shader changes.

### Phase 1a: as built (0.38.0)

On `feature/0.38.0-lean-lamps-when-lit`, from `release/0.37.0` at `bbd54be28`. As designed above; what the design left
open:
- **`scene.c`:**
  - `btbh_gpu_scene_lighting_lights_lamps` (one lighting) and `btbh_gpu_scene_lean_lamps_lit` (the frame) beside
    `btbh_gpu_scene_lean_spot_share`. The frame's lightings: the call's `window_glow` (views carry no glow of their
    own), then each view's lighting, or the call's for a view without one or for a frame without views.
  - `btbh_gpu_scene_prepare_frame` takes the test's answer. With the bit allowed (`BTBH_GPU_SCENE_LEAN_LAMPS` read as
    before), it sets `BTBH_GPU_SCENE_LEAN_LAMPS` in the lean set when the frame is lit or the switch is `0`, else marks
    the setup `lean_lamps_idle` (the cost log). `lean_lamps_both` says the lighting picks.
  - `btbh_gpu_scene_prewarm_batches`: with `lean_lamps_both`, after the setup's own block, the other one (the same set
    with the lamps bit flipped): its files checked, then `btbh_gpu_scene_ensure_model_pipelines`. A missing twin fails
    the prewarm, naming it, as in 0.36.0.
  - The cost log's lamps mark is four-valued (none, ` lamps=lean`, ` lamps=idle`, ` lamps=glow`), kept by a frozen
    frame and by the scene views' swap as before.
- **The lens's glow by batch** (the 0.38.0 review's I2, after the design above). v2 feeds `window_glow` from its
  mood's `panes`, 0.3 on a storm's day and in its golden hour, so a frame rule would draw the twins on every frame of
  those days. The test answers three ways (`BTBH_GPU_SCENE_LAMPS_DARK`, `_GLOW`, `_LIT`): lit by a lamp or a point
  light, the whole frame takes the twins as designed; lit by the call's `window_glow` alone, the setup is marked
  `lean_lamps_glow` when one of the call's batches (drawn or not) is a lamp lens (`detail_parameters[3]` strictly
  between 5 and 7: pattern 6, validated finite 0..7), and `btbh_gpu_scene_batch_lean_set` adds the lamps bit for those
  batches alone, at the one ensure site and the one draw site (the fade, prepassed and plain pipeline slots). It is
  exact batch by batch:
  - `window_glow` (`surface_wetness.y`) is read in three places in `production_model.frag.hlsl`: the full tier's
    window light (2353) and pattern 6 (2549), and the lean twins' `#if BTBH_LEAN_LAMPS` pattern-6 block (3055-3061).
    So the plain lean files ignore it for every pattern, and in a twin only a pattern-6 batch reads it.
  - The pattern is the batch's (one `detail_parameters` per draw), and a run merges only batches with the same
    detail (`BTBH_GPU_SCENE_RUN_SAME`), so a run never mixes a lens batch with another.
  - The prewarm needs nothing new: it never sets the glow mark and makes both blocks for every batch.
  - The price: the draw binds a pipeline on a change, so a glow frame binds at most one more each time the draw order
    passes between a lens batch and another. A glow frame with a lens batch and a missing twin fails naming it.
- **The caps' line** (the review's nit 1): said by the first lean frame with the bit that has more lamps or point
  lights than the caps, lit, idle or glow, as in 0.36.0. Gated on the lamps bit alone, a frame whose first 16 are dark
  and a seventeenth lit would draw the plain file and never say that the seventeenth isn't drawn.
- **The header:** the bit's bullet (the lens's glow by batch, the caps' line), `window_glow`'s, the cost log's (the
  batches counted in view or not), and `BTBH_GPU_SCENE_HAS_LEAN_LAMPS_WHEN_LIT`.
- **The frame bench:** +lens (every 16th draw a lamp lens, `window_glow` at least 0.3) gives R8's glow case on the
  desktop (` lamps=glow` at `BTBH_FRAME_BENCH_LAMPS=0`); without it the frame has no lens batch, so its light modes'
  `window_glow` lights nothing the twins draw there (` lamps=idle`).
- **The smoke:** 0.36.0's checks run with the switch at `0`, so they keep testing the twins whatever their scenes'
  lighting; phase 1a's run with it unset ("Identity tests and smokes" above, all built). The witness of which file a
  frame drew is a render through a target view whose runtime was released first: the lazy creation log names every
  pipeline it makes, the plain files' and the twins' counted apart.
- **Not covered by the rule, on purpose:** a point light counts wherever it is, and a lens batch among the call's
  batches makes it a glow frame whether or not it is in view. Both keep 0.36.0's pixels; only the cost is the twins'.
  The delta review's N2 asked whether to skip hidden lens batches: the ensure takes every batch the call passes and
  the renderer culls no model batch on the CPU (only the host's and the views' visibility hide one), so testing it
  there would change which pipelines a lazy frame makes. The rule stays; the header, the comments and the cost log's
  words say "among the call's batches, drawn or not", and the smoke's cost log checks a frame whose lens batches are
  all hidden (` lamps=glow`).

**Verified on this PC** (Windows 10, Vulkan, RTX 3070 Ti, driver 621.14):
- **The plain file against the twin with nothing lit** (the identity phase 1a rests on; NVIDIA may fuse a product
  differently in two files, as gate A's 13 pixels showed in 0.36.0): 63 8-bit frames (the target sets' daylight
  scenes: three shadows, seven AO and reflection kinds, as a render into a target, a present and a present of two
  views) and 64 half-float frames of gate A's SH reflection scene (four lights, four AO kinds, four views; the scene
  colour before the tone map): **0 frames apart, 0 texels, 0 units in the last place**, no pair drawn again. With the
  bit, each the same bytes as without it.
- **A storm's day** (the same frames with five lens batches added, a lamp's head and a sign of each kind v2's come in:
  faded, prepassed, faded and prepassed, transparent; `window_glow` 0.3: the lens batches with their twins, the rest
  with the plain file) against the switch at `0` (every batch the twin): **0 frames apart, 0 texels** in the 63 8-bit
  frames, **0 units in the last place** in the 64 half-float frames. The glow shows: at least 508 texels in each 8-bit
  frame but the HBAO's debug view (it shows the occlusion), 28,124 in each half-float frame.
- **A lit frame** (each trigger, the lens's glow with and without a lamp, the night in each lean set, two views with
  one lit) is the switch-at-`0` frame to the byte.
- **Which file:** every case of the rule as listed above, and the switch's values; for the glow, a lens batch beside a
  plain one draws both files (also with a lamp of energy 0), with a lamp lit the twin alone, and `window_glow` with no
  lens batch, or with a glass (pattern 5) or facade weather (pattern 7) batch alone, the plain file. A sign of each
  kind (the delta review's N1) beside a plain batch draws both files, its twin in its own slot: faded, `_lamps_fade`
  at LESS with writes; prepassed, `_lamps` at LESS_EQUAL; faded and prepassed, `_lamps` at EQUAL; transparent,
  `_lamps`. Each frame is the switch-at-`0` frame to the byte.
- **Prewarms:** by day and at night, the window's, views', render-into-a-target and target-view prewarms with the bit in
  six sets, each with a storm's lens batches (a lamp's head and the four signs; `_lean`, `_lean_spot_targets`,
  `_lean_spot`, `_lean_unshadowed`, and FSR 3's `_lean` and `_lean_spot_targets` through window presents), made 483
  objects; then a day of flips (unlit, the night, unlit, dusk from energy 0 to 3, a flash, a storm's day, unlit) through
  presents, views, renders and the target view made 0 objects, the lazy log 0 in each set. A window's prewarm of the
  sun's frame by day: 66 objects without the bit, 74 with it, 66 with it and the switch at `0`.
- **Against `bbd54be28`:** the scene smokes in four modes and the views in two (421 pictures each), the other
  picture smokes (683 pictures) and the mid tier smoke's 401 dumps, the switch unset and at `0`: 0 differ, but frames
  that differ from run to run in the base build too (the half-resolution SSR smoke's two FSR 3 pictures; in one run,
  the contact set's five-target frames under the kaiju's ambient share in two views, a unit in the last place in 12
  and 10 texels). The 495 shader outputs byte for byte. All of it made again after the review's fixes: the same
  outcome.
- **`check.ps1`:** passes, 95 of 95 tests, 164 shaders with SPIR-V and MSL, the public headers C11 and C++17 with
  `/W4 /WX` (after the review's fixes, a first run lost the TAAU smoke's two-window determinism in one variant, a
  smoke without the bit; it passed alone three times and in the next run). After the delta review's nits (the signs,
  the hidden lens batches, the words, the bench's +lens), 95 of 95 at the first run.

**What only the phone can prove** (the Mac, on the Xiaomi):
- **R8:** that the day's 5.0-6.5 ms go on a frame with nothing lit (bit on against off), and that those frames' lines
  say ` lamps=idle`; and on a storm's day (`window_glow` 0.3, the signs the only lens batches), how much of it goes
  (` lamps=glow`). Such a frame logs ` lamps=glow` whenever a sign is among the batches v2 passes, in view or not, and
  ` lamps=idle` without one, so R8 splits the frames by the line's word, not by the mood. This PC's GPU isn't a tiler
  and shows no such cost (`btbh_gpu_frame_bench`'s +lens gives the case on the desktop).
- **R10:** the prewarm's count and wall time with both blocks on the Adreno, 0 pipelines made at a dusk and at flashes,
  and the frame-time step at a flip.
- **R11:** how much of v2's ordinary combat day draws the twins (its day flashes), which decides how much phase 2
  matters by day. The mood goes with each run (a clear day, a storm's day, the golden hour), as it decides whether
  ` lamps=glow` can show; the shares are counted by the line's word.
- And whether Qualcomm's compiler draws the plain file and the twin to the same bytes (R3 saw the same picture).

### Phase 1b: the diagnostic round (not merged)

**What:** a branch, `diag/lean-lamp-cost`, carries the variants of `_lean_lamps` below. The swap is
`BTBH_GPU_DIAG_MODEL_FS=<variant>`, as Round 6 did on `diag/lean-round6`. The caps' `#define`s gain `#ifndef` guards
there. The branch's SPIR-V goes to the Mac's GLES route and to Turnip.

| Variant | What it isolates |
|---|---|
| A0 | `_lean`, as shipped |
| A1 | `_lean_lamps`, as shipped |
| A2 | lamps only (the point lights' cap 0) |
| A3 | point lights only (the lamps' cap 0): option 2's points-only twin |
| A4 | A1 without the relief (`lit_normal` = the normal): phase 2a's drop. Q1 says its taps aren't at the peak; Q2 counts what it saves |
| A5 | (Dropped: v2 needs no relief, question 6, so A4 replaces the two differences.) |
| A6 | A1 with the lens glow added right after `apply_surface`, before `btbh_lean_surface_detail` (which returns at once for pattern 6, so the albedo it reads is the same): the light factor's live range. Q1 puts the peak elsewhere; a cheap check |
| A7 | A4 + A6 + A14 or A15 (whichever Q2 shows lower) + `[loop]` on both point-light copies: phase 2a as a whole |
| A8 | A1 and A0 with one output (`BTBH_LEAN_COLOR_ONLY 1` without the spot cut): option 6 |
| A9 | A1 with the lamp and point-light sums computed before the ambient, the final adds in the same order |
| A10 | A1 with the lights' sums, colours and BRDF scalars in half precision (`min16float`: RelaxedPrecision; mediump on the GLES route) |
| A11 | A1 with the lamp sum folded into `lighting` |
| A12 | A1 with phase 3's lamp and point bodies |
| A13 | `_lean` padded until Qualcomm's dump shows 22 full registers, with the same code otherwise: kept values read once at the end under a uniform condition no frame meets |
| A14 | A1 with the lamps and point lights evaluated before the sun's visibility (3460): their two sums (6 components) carried across the PCF instead of their inputs (12), the final adds in today's order (Q1's lever, one way) |
| A15 | A1 with the lamp loop's inputs computed after the PCF: the invariants and the world position made to depend on the sun's visibility (a term that is exactly 0, from a uniform), or computed inside the loop (hoisting less: about 15-20 instructions a lamp more) (Q1's lever, the other way) |
| A16 | A1 with one point-light call site: the unlit and lit paths' normal and factor selected first, then one call (code size: one copy of the loop fewer; a pixel runs one copy either way) |

**Picture contract:** none (it isn't merged). The desktop smokes check A6, A9, A14, A15 and A16 at 0 px against A1,
and A4 and A7 at 0 px but on an unlit batch with a negative normal scale, so the counts belong to exact cuts.

**Phone acceptance:**
- **R12 (A13 by day).** It says how much of R3 is occupancy.
- **R13.** The variants Q2 shows at 21 registers or fewer, by day with the twins forced, against A0.

**Compiler counts:** Q2, Q3, T1 (Q1 is answered).

### Phase 2: the twins at `_lean`'s waves

**What:** the cuts that Q2 and R13 show bring each twin to 21 full registers or fewer on Qualcomm, in this order.

1. **2a, exact but for the relief:**
   - **the register fix:** the light loops' inputs kept out of the sun's PCF, by A14 (the lights evaluated before it,
     their sums carried across) or A15 (the inputs computed after it), whichever Q2 shows lower;
   - `[loop]` on `evaluate_point_lights`;
   - the relief dropped from the twins (A4; v2 never draws an unlit batch with a negative normal scale, question 6):
     five texture ops and two rcp fewer on that path, not the register fix. **The guard:** the header says that the
     lean files draw such a batch without its relief (point lights take its flat normal) while the full shaders keep
     it, and a lean frame with the bit that draws one says so on stdout once a process. No clamp, so the full tier
     keeps the relief. (v2 offered a host-side assert or clamp; the renderer's way is the documented line.);
   - the lens glow before the surface detail (A6), the reorder (A9) and one point-light call site (A16), each if Q2
     shows it helps.
2. **2b, if v2 wants it:** one-output `_lean_color` and `_lean_color_lamps` (and their `_fade` twins) for frames into
   one colour target: v2's Medium.
   - They answer RFC 0032's question 4.
   - The lean set gains a sun-into-one-target set, as `_lean_spot` is for the spot.
3. **2c, only if needed:** half precision (A10) or the folded lamp sum (A11), each with its contract below.

**A standing budget.** Every lean file stays at 21 full registers or fewer on Qualcomm's compiler. A later change to
a lean file reports Q4's columns for it.

**Picture contract:**
- **2a:** exact on the desktop (0 px against 0.36.0's twins) but on an unlit batch with a negative normal scale under a
  point light (the relief, dropped). On the phone within 1 level: the driver may fuse multiply-adds differently.
  (As built in 0.39.0: the relief is kept, and the reorder alone is exact in this PC's checks, the twins with
  `BTBH_LEAN_LIGHTS_EARLY=1` the bytes of the same bodies at 0, night and day, by the review's check. v2's held-day
  captures show 7 and 4 px at 1 level against the plain file ("Known (0.39.0)"). Shipped with phase 3, the twins are
  held to phase 3's contract.)
- **2b:** the colour 0 px against the five-output file, in every lean set, on the desktop.
- **2c:** against 0.36.0's twins, no pixel more than 2 levels off at 99.5 % of the pixels (8-bit, R5's measure).
  R5's share against the full tier no worse than 25.4 % + 0.5.

**Identity tests and smokes:**
- **The other files.** The plain lean files and every non-twin file keep their bytes (outputs compared file by file).
  Only the twins change, plus the four new files for 2b.
- **The twins at night.** The mid-tier smoke's "the twins against the full shaders at night, 0 texels apart" stays
  for 2a and 2b, and takes 2c's contract if 2c is built.
- **2b's new frames.** A one-target lean frame draws `_lean_color*`: the lazy log names it. Its colour is 0 px against
  `BTBH_GPU_SCENE_READ_TARGETS=0`'s five-output frame. The prewarms make it, and the later frames make 0 pipelines.

**Phone acceptance:**
- **R14,** the v2 gate: by day with the twins forced (the switch at `0`), twins against plain, 1 ms or less, on High
  and Medium (R3: +6.5 / +5.0).
- **R15,** the night: 12 lamps, twins on against off, gpu +13 ms or less (R2: +17.7). The per-lamp slope from 8 to 16
  lamps no worse than R2's.
- **R16,** the look.
- **R17,** 2b only: Medium's plain frames, `_lean_color` against `_lean`.

**Compiler counts:** Q4 for each changed and new file; T1 for parity.

### Phase 3: each light's body

**What:**
- **Lean-only functions,** `btbh_lean_lamp_light` and `btbh_lean_point_light`, in the twins only. The full shaders
  keep theirs, byte for byte.
- **The lamp:**
  - drop the second normalize;
  - 1/r² from the CPU (Q1: the lamp's one reciprocal of constants alone);
  - D and G under one reciprocal;
  - colour × energy from the CPU, with a scalar-first combine;
  - zero-energy lamps dropped on the CPU, keeping the order.
- **The point light:**
  - the d² test first;
  - one rsq;
  - 1/radius (Q1: the point light's one reciprocal of constants alone) and colour × energy from the CPU.
- **The same-for-every-lamp terms** stay where phase 2 puts them: Qualcomm already hoists them out of the loop (Q1).
- **The constants** go in the arrays' tails that the twins never read in a lean frame, filled only on frames that draw
  the twins. The renderer checks that no file in a lean frame reads those slots first.
- This leaves RFC 0032's decision 4 ("the full shaders' functions, not a cheaper copy"): the twins keep the same BRDF
  (Burley and GGX) and falloffs, arranged differently.

**Picture contract:**
- **Against 0.36.0's twins and against the full tier at night:** no pixel more than 1 level off at 99.9 % of the
  pixels, at most 3 levels anywhere (8-bit).
- **On the phone (R18):** R5's measures:
  - the lamps against no lamps still change at least 12 % of the pixels;
  - against the full tier, no worse than 25.4 % + 0.5.

**Identity tests and smokes:**
- **A new night scene in the mid-tier smoke:**
  - **The scene:** a lamp grid over a wet, normal-mapped plane, point lights of several radii (one covering the whole
    view), and an unlit pixel-art patch under a point light.
  - **The checks:** the twins against the full shaders and against 0.36.0's twin captures, within the contract.
- **The full shaders and the plain lean files** keep their bytes.
- **The block layout** is unchanged: the `_Static_assert`s on `BTBHGPUSceneFragmentUniforms` (`scene.c` 184-189) and
  the run-verify field list (8579-8624) hold. The tails' contents are checked on a twin frame and left untouched on a
  plain one.

**Phone acceptance:**
- **R18,** gated relative to phase 2's build: 12 lamps at night, at least 2 ms better.
- **The slopes:** about 0.35 ms a lamp or less (R2: 0.43-0.49), about 0.5 ms or less for each of the first 8 point
  lights (R4: about 0.7).
- **The look:** R5's.

**Compiler counts:** Q4 (the lamp and point bodies' sizes and their transcendental counts).

### Phases 2 and 3: as built (0.39.0)

On `feature/0.39.0-lean-lamp-cost`, from `release/0.38.0` at `f42151f87`. The coordinator asked for both phases at once
after the phone's phase 1a runs (2026-12-08):
- **By day it works:** held, drifting, storm and golden days, High and Medium within ±0.3 ms of the bit off, 0 lazy
  pipelines in 44 runs.
- **At night it doesn't pay:** High's wet night (322 street lamps handed in, so the first 16 drawn) costs 88.5-88.9 ms
  gpu with the bit against 62.1-62.7 without, +26 ms gpu and +26 ms on the main pass.
- **The prewarm** with the bit takes 13.9-15.0 s against 9.1-9.8 s with the default cache; the twins compile about 1 s
  slower than WL0's 10.0-10.7.
- **Metal (0.38.0's twins, the Mac's phase 1a round; 0.39.0's twins aren't measured on Metal):** the plain file
  against the twin, 0 texels at 8 bits, 38 of 128 half-float pairs at 1 ULP or less.

v2 turned the lamps off on all its phone lines again. High's wet night is the number to beat.

#### Phase 2 as built: 2a's register cut by A14's way, with A16 and `[loop]`

- **The lights before the taps** (`BTBH_LEAN_LIGHTS_EARLY`, 1 in the files; `model.frag`):
  - **The point lights** once, before the unlit and lit paths part, at the unlit path's normal (its relief's when
    `material_factors.x` < 0) or the lit path's. That is A16: one copy of the loop in the file instead of two.
  - **At the lit path's start**, after the total-energy early-out and before the ambient, four sums: the lamps, the
    point lights' share (`albedo × (1 - 0.7 metalness) × light`), the sun's BRDF at a visibility of 1, and the fill's
    BRDF (unshadowed in the lean files: `secondary_directional_visibility` is 1 there).
  - **After the taps:** the sun's sum times its visibility times the cloud light, then the full shader's adds in its
    order: the sun, the fill, the occluder's dimming, the spot, the lamps, the point lights' easing.
  - So the spot's and the sun's taps hold four sums (12 components) where 0.38.0 held the lamp loop's and the sun's
    inputs. With no lamp and no point light the twin draws the plain file's bytes in this PC's smokes (their day
    frames), but not quite in v2's held-day captures with `WHEN_LIT=0`: 7 and 4 px at 1 level ("Known (0.39.0)").
- **Why not A15** (the inputs computed after the PCF):
  - DXC shares the lamp loop's prologue with the sun's BRDF: Schlick of N·V, alpha, f90 - F0, 1 - metalness, N·V.
    So while the sun's BRDF stays after the taps, those terms stay live through them whatever the source order.
  - A variant with the lamps after the taps and the rest early (E1) held more across the PCF in SPIR-V than A14.
    One with only the lamps early (E2) moved the peak into the lamp loop.
- **The relief is kept,** not dropped as 2a proposed. Q1 put its taps off the peak, and keeping it keeps the twins
  exact on an unlit batch with a negative normal scale, so there is no documented difference and no line.
- **`BTBH_LEAN_LIGHTS_EARLY=0`** keeps 0.38.0's places with phase 3's bodies (A12), for the compiler counts (Q2/Q4)
  only. No file is built with it.
- **Not built:** 2b (one-output files) and 2c (half precision). Q2 put every twin at 6 waves without them; they wait
  for the phone's runs (2b also for v2's R17).

#### Phase 3 as built

- **The tables:** a third uniform buffer, not the arrays' tails the design named.
  - **Why not the tails:** a lean frame's lit particles draw with the full particle files, which read MaterialPBR's
    lamp and point-light tables from the same block, all 40 lamps and 32 point lights. So no slot of those arrays is
    free in a lean frame.
  - **`LeanLights`** (`b2, space3`, 1,056 bytes, `model.frag`): the counts; the core radius² (at least 0.0001, as
    `evaluate_lamps`); per lamp its position and reach², then its colour × energy and 1/reach²; per point light its
    position and radius² (-1 for a radius of 0 or less), then its colour × energy and 1/radius.
  - **16 slots of each, whatever the caps** (`BTBH_LEAN_LIGHT_SLOTS` in the shader, `BTBH_GPU_SCENE_LEAN_LIGHT_SLOTS`
    in `scene.c`; the review's N10): the caps only bound the loops and what is filled, so the block keeps its 1,056
    bytes. A twin compiled with both caps at 0 (phase 1b's A2 and A3) compiles and keeps the same layout (its MSL's
    `lean_lamps[32]` and `lean_points[32]`, three uniform buffers).
  - **It takes the world-detail table's slot,** which no lean file reads (the twins compile the table out). The plain
    lean files keep two uniform buffers; the twins' pipelines are made with three.
  - **`scene.c`:**
    - `BTBHGPUSceneLeanLightUniforms`, with static asserts on its layout.
    - `btbh_gpu_scene_lean_lights` fills it for each pass step of each view, from the view's lighting (or the
      call's), when the frame's lean set has the lamps (or a glow frame's lens batches take them).
    - It is pushed to fragment slot 2 before the view's first twin batch, and again after another push takes the slot:
      a volume's `in_uniforms`, a world-detail table, the soft fade's.
    - The run verify checks its fields.
  - **What the CPU drops:** the first 16 of each, in their order, without those that add nothing: a lamp of energy 0
    or reach 0; an all-finite point light of energy 0 or radius 0 or less. A point light with a value that isn't
    finite is kept, so it draws as the full shader draws it. Phase 1a's lit test is unchanged. A lamp of reach 0 or a
    point light of radius 0 still counts as lit there and is dropped here; it adds nothing either way.
- **The lamp** (`btbh_lean_lamps`):
  - The terms that are the same for every lamp come once a pixel: N·V, Schlick of N·V, alpha, the specular's scale,
    f90 and f90 - F0, albedo × (1 - metalness) / π.
  - Each lamp:
    - the reach tested on d²;
    - the direction from one rsqrt, with no second normalize. Its clamp is d² ≥ 1e-14 (the review's N7; 1e-6 in the
      first build), where `evaluate_lamps`'s second normalize stops renormalising, so a lamp within 1e-3 units of the
      shaded point lights it as the full shader does. Only within 1e-7 units does it differ ("Known (0.39.0)");
    - 1/reach² from the CPU;
    - the falloff's core and GGX's D and G under one division;
    - the diffuse and the specular each a scalar times a colour, times colour × energy from the CPU.
  - Burley and GGX as before (decision 4's BRDF).
- **The point light** (`btbh_lean_point_lights`): the reach tested on d² first; one rsqrt for the distance and the
  facing (the dot product scaled, not the vector); 1/radius and colour × energy from the CPU. `[loop]`.

#### The counts on this PC

SPIR-V (shadercross's DXC), and NVIDIA's own compiler through `VK_KHR_pipeline_executable_properties` (RTX 3070 Ti,
driver 621.14). They show the direction; Qualcomm's register allocator decides the phone (Q2).

| File | SPIR-V instructions in functions: 0.38.0, 0.39.0 | Components live across the lit path's last taps: plain file, 0.38.0's twin, 0.39.0's | NVIDIA registers / binary bytes: 0.38.0, 0.39.0 |
|---|---|---|---|
| `_lean_lamps` | 2,819, **2,722** (`_lean` 2,406) | 74, 82, **77** | 64 / 37,888, **64 / 36,992** (`_lean` 56) |
| `_lean_lamps_fade` | 2,932, **2,835** | | 64 / 39,040, **63 / 36,992** |
| `_lean_spot_lamps` | 2,266, **2,172** (`_lean_spot` 1,853) | 40, 48, **42** | 56 / 29,568, **55 / 28,672** (`_lean_spot` 52) |
| `_lean_spot_lamps_fade` | 2,379, **2,285** | | 56 / 30,848, **56 / 29,696** |
| `_lean_spot_targets_lamps` | 2,516, **2,422** (`_lean_spot_targets` 2,103) | 74, 82, **80** | 63 / 33,280, **56 / 31,744** (plain 56) |
| `_lean_spot_targets_lamps_fade` | 2,629, **2,535** | | 63 / 33,792, **56 / 32,512** |
| `_lean_unshadowed_lamps` | 2,163, **2,072** (`_lean_unshadowed` 1,750) | (no taps) | 64 / 29,952, **59 / 28,160** (plain 56) |
| `_lean_unshadowed_lamps_fade` | 2,276, **2,185** | | 64 / 30,464, **56 / 29,568** |

- **The light loops** (`_lean_lamps`' SPIR-V, labels and branches left out):
  - three loops become two (one point-light copy);
  - the lamp body goes from 100 instructions with 3 rsqrt and 4 divisions to 78 with 2 rsqrt and 1 division;
  - the point-light body stays at 29 instructions, a length and 2 divisions becoming 1 rsqrt and none.
- **The plain lean files and every other file** keep their bytes: 468 of the 495 outputs, all but the twins' 24 and the
  three FSR 3 passes' MSL (0.39.0's separate MSL 3.1 fix).
- **`BTBH_LEAN_LIGHTS_EARLY=0`** (A12, phase 3 alone): 2,790 / 2,237 / 2,487 / 2,134 instructions, 82 / 48 / 82
  components across the taps, NVIDIA 63 / 56 / 64 / 62 registers for `_lean_lamps`, `_spot_lamps`,
  `_spot_targets_lamps` and `_unshadowed_lamps`. So phase 3 alone moves nothing at the taps, and phase 2 is what
  does.

#### The picture on this PC

- **A night at the caps** (the mid tier smoke's `check_lamp_cost`):
  - **The scene:** 16 lamps and 16 point lights over the wet slab, a glossy lit cube, an unlit cube under a point
    light and a faded tower (the `_fade` twins). Since the review: the unlit cube in relief (a 16 × 16 pixel-art
    albedo, normal scale -2; N2), unlit 2 in `_lean_lamps`' set and 1 in the others.
  - **The lights:** reaches and radii from under a unit to one over the whole view; lamps from 0.3 units over the slab
    (inside the core radius) to 2.5; a lamp and a point light of energy 0 among them; a point light of negative energy.
  - **Against the full shaders:** in each of the four sets, the twin is 1 texel of 16,384 apart, by 1 level.
  - **Against 0.38.0's twins** (`BTBH_MID_TIER_SMOKE_REFERENCE` at the base build's shaders, by hand): the same, 1
    texel by 1 level. The contract allows 16 texels over 1 level and 3 levels anywhere.
- **The same night at dusk** (a sun of 0.5 with its taps or the kaiju's share; N3): against the full shaders 0 texels
  in the unshadowed and sun sets, 13 and 15 texels by 1 level in the two spot sets (0 over 1). Against 0.38.0's twins
  0, 0, 0 and 1 texel: the spot sets' texels are the lean spot cut's own at dusk, not the lamps'.
- **Two views with their own lights** (a present of two views, view 1 with eleven lamps and nine point lights moved
  1.1 units; N4): 0 texels against the full shaders' frame in each set. View 1's lights are 6,699 texels apart from
  view 0's in that frame, so a table filled from view 0 would show.
- **The caps' frame** of 16 dark lamps and point lights and a lit 17th, drawn by the twin (N1): the plain file's bytes,
  and those of the same lights at 16 of each.
- **The same scenes by day** (no lamps, the sun's shadow, the kaiju's share, with HBAO): the twin is the plain file's
  bytes and 0.38.0's twin's bytes, in each set.
- **0.36.0's mid tier checks** (12 lamps, 6 point lights, the lens's glow, the caps, the runs): 0 texels apart against
  the full shaders, as before.
- **The review round's twins against `767a82200`'s** (the reference at that build's shaders): night, dusk and day the
  same bytes in each set. N7's clamp changes no pixel of these scenes.
- **The new checks catch what they're for** (mutations run by hand, then reverted):
  - the table dropping the dark lights before capping fails N1's frame (5,695 texels);
  - the point lights' relief tested on `unlit_enabled & 1` fails N2's night in the sun's set (884 texels, 48 levels).
- **So the phase 2 contract holds on this PC's smokes as well as phase 3's:** exact by day, within a level at night
  and at dusk. In v2's held-day captures with `WHEN_LIT=0` (NVIDIA desktop) the day is 7 and 4 px off at 1 level:
  phase 3's contract, not 2a's exactness ("Known (0.39.0)").

#### Identity against `f42151f87` (this PC)

- **The shaders, after the review's round:** 468 of the 495 outputs byte for byte, all but the eight twins' 24 and the
  three FSR 3 passes' MSL (the separate MSL 3.1 fix). Against `767a82200` the twins' SPIR-V and MSL change (16 files),
  their reflection doesn't. The SPIR-V's only change is the lamp direction's clamp constant.
- **The pictures with the bit off** (`767a82200`'s run; the review's round changes only the twins, comments and the
  table's declared sizes, the same 16, so nothing drawn without the twins changes):
- **The scene smokes:** 421 pictures in each of six modes (plain, shared, no runs, runs verify, views plain, views
  verify), 0 differ.
- **The other picture smokes:** 700 pictures, the mid tier's 657 among them, 0 differ, but for the half-resolution SSR
  smoke's two FSR 3 pictures, which differ between two runs of the same build too.
- **The mid tier's 640 half-float frames** of gate A's SH reflection: 0 differ, but three. Those are 0.38.0's run's
  own odd frames: the contact set under the kaiju's ambient share, the twin's all-targets frames in views 1-3, 7-12
  texels at 1 ULP from that run's plain file. In this run all 128 pairs of twin and plain frames are the same bytes.
- **The counts:** the prewarms' and the flips' 40 object and pipeline counts in the mid tier smoke are 0.38.0's (483
  objects with the bit at night, then 0).
- **`check.ps1`:** passes, 95 of 95 tests, 164 shaders with SPIR-V and MSL, the public headers C11 and C++17 with
  `/W4 /WX`. Its first run failed `btbh_gpu_phase2_shaders`, which pinned the twins' reflection at 2 uniform buffers;
  it now expects 3. After the review's round: 95 of 95 again.

#### Q2: Qualcomm's counts (answered)

**How it was asked** (Q4's columns for phases 2 and 3): the branch's build outputs at `767a82200`
(`generated/btbh_gpu/shaders/`): the eight twins, the four plain lean files, and four compile-only A12 variants (phase 3
alone) built from the same sources with `-DBTBH_LEAN_LIGHTS_EARLY=0`, for example:
```
shadercross shaders/gpu/production_model_lean_lamps.frag.hlsl -s HLSL -d SPIRV -t fragment -e main \
    -I shaders/gpu -DBTBH_LEAN_LIGHTS_EARLY=0 -o production_model_lean_lamps_early0.frag.spv
```
The gate: each twin at 21 full registers or fewer, or at least at its plain file's; the lamp body under Q1's 113
instructions with 7 transcendentals, the point body under 32 with 3.

**The answer** (the Mac, 2026-12-08, relayed by v2): **every gate passes for all eight twins.**
- **How it was counted:**
  - All 16 files' SHA-256 prefixes match this PC's. The Mac built them with the 0.38.0 check build's shadercross and
    the CMake command line.
  - The route was Q1's: spirv-cross to GLSL ES 3.20 (the dummy samplers folded), the Xiaomi's driver (Adreno 650,
    V@0502.0) through `glGetProgramBinary`, then `ir3-disasm -g FD650`. All 16 compile and link.
  - The rules were Q1's:
    - waves = floor(64 / footprint) × 2, where footprint = max(full, ceil(half / 2));
    - the liveness window runs from 85 lines before the second PCF's first `saml` to 20 lines after its last.
  - Re-running the method on Q1's dumps gives Q1's numbers exactly (37 / 49, 113 / 7, 32 / 3).
- **The headline:**
  - **Registers:** the twins use 17-20 full registers.
  - **Bodies:** the lamp body is 94-98 instructions with 3 cat4; the point body is 28 with 1.
  - **Point loops:** one copy instead of two.
  - **`_lean_lamps`:** 22 → 19 full registers, under the plain file's 20, and 4 → 6 waves, the plain file's. It holds
    39 components through the second PCF copy (`_lean` 37, 0.36.0's twin 49).

| File | instr | non-nop | full | half | waves | tex | branches | cat4 | lamp body / cat4 | point body / cat4 × copies | live at the 2nd PCF |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `_lean` | 2302 | 1743 | 20 | 6 | 6 | 36 | 102 | 75 | – | – | 37 |
| `_lean_lamps` | 2742 | 2081 | **19** | 33 | **6** | 41 | 112 | 90 | 96 / 3 | 28 / 1 × 1 | 39 |
| `_lean_lamps_fade` | 2809 | 2117 | **19** | 33 | **6** | 41 | 114 | 91 | 95 / 3 | 28 / 1 × 1 | 38 |
| `_lean_lamps` early0 (A12) | 2833 | 2150 | 22 | 33 | 4 | 41 | 123 | 91 | 95 / 3 | 28 / 1 × 2 | 47 |
| `_lean_spot` | 1779 | 1342 | 16 | 25 | 8 | 20 | 74 | 52 | – | – | n/a |
| `_lean_spot_lamps` | 2167 | 1607 | **17** | 29 | **6** | 25 | 85 | 67 | 94 / 3 | 28 / 1 × 1 | n/a |
| `_lean_spot_lamps_fade` | 2260 | 1664 | **17** | 29 | **6** | 25 | 87 | 68 | 95 / 3 | 28 / 1 × 1 | n/a |
| `_lean_spot_lamps` early0 | 2264 | 1686 | 19 | 29 | 6 | 25 | 93 | 68 | 88 / 3 | 28 + 26 / 1 × 2 | n/a |
| `_lean_spot_targets` | 1975 | 1510 | 19 | 31 | 6 | 20 | 98 | 54 | – | – | n/a |
| `_lean_spot_targets_lamps` | 2381 | 1801 | **19** | 32 | **6** | 25 | 109 | 69 | 98 / 3 | 28 / 1 × 1 | n/a |
| `_lean_spot_targets_lamps_fade` | 2471 | 1860 | **20** | 32 | **6** | 25 | 111 | 70 | 98 / 3 | 28 / 1 × 1 | n/a |
| `_lean_spot_targets_lamps` early0 | 2457 | 1863 | 21 | 33 | 6 | 25 | 119 | 70 | 98 / 3 | 28 / 1 × 2 | n/a |
| `_lean_unshadowed` | 1668 | 1266 | 16 | 6 | 8 | 16 | 84 | 45 | – | – | n/a |
| `_lean_unshadowed_lamps` | 2061 | 1544 | **18** | 32 | **6** | 21 | 95 | 60 | 95 / 3 | 28 / 1 × 1 | n/a |
| `_lean_unshadowed_lamps_fade` | 2133 | 1582 | **19** | 32 | **6** | 21 | 97 | 61 | 95 / 3 | 28 / 1 × 1 | n/a |
| `_lean_unshadowed_lamps` early0 | 2162 | 1619 | 21 | 36 | 6 | 21 | 105 | 61 | 85 / 3 | 28 / 1 × 2 | n/a |

- tex and branches are counted as in Q1. cat4 counts rcp, rsq, sqrt, log2, exp2, sin and cos.
- "n/a": the spot shadow is 4 `saml` taps on s#7, and the unshadowed files have no PCF.

**The Mac's notes:**
1. **The loop bodies.** The lamp loop has 2 rsq and 1 rcp (Q1: 3 rsq, 4 rcp). The point loop has 1 rsq (Q1: 2 rcp,
   1 sqrt). The loops were found from the GLSL: the first `for` walks `lean_points[]`, the second `lean_lamps[]`.
2. **Phase 2 (EARLY=1) is the saving.** The shipped twins keep one point-loop copy; early0 and 0.36.0's twin keep
   two. That is what brings `_lean_lamps` from 22 registers to 19, from 4 waves to 6, and from 47 live components to
   39. Phase 3 alone (early0) leaves `_lean_lamps` at 22 and 4 waves, as this PC's SPIR-V proxy said.
3. **Waves against each plain file.** `_lean_lamps` and `_lean_spot_targets_lamps` (and their `_fade` twins) keep
   their plain files' 6 waves. **`_lean_spot_lamps` and `_lean_unshadowed_lamps` (and their `_fade` twins) run 6
   waves against their plain files' 8**: keeping 8 would take 16 full registers or fewer, and they have 17-19. The
   gate (21 or fewer) holds, but by day with the twins forced (R14) those two sets may still cost more than their
   plain files. Phase 1a draws their plain files on a frame that lights nothing.
4. **Plain `_lean`.** Its ISA is 0.36.0's (2302 / 1743 / 20 / 37), though its SPIR-V differs (d7125c49 against
   7aae4367).
5. **Backward branches:**
   - Every file has one short backward branch, which the plain file also has. It is base code, not lamp code; the
     early0 builds lack it.
   - **`_lean_spot_targets_lamps_fade` alone has one more,** at 403-523: an unconditional `jump #l1612` back over a
     78-instruction block with sin, cos, sqrt and 1 tex, on the fade path, before the lights. No other file has it,
     and the Mac flags it in case the fade twins matter.
   - **This PC's reading:** in SPIR-V that file has the same two loops (`OpLoopMerge`) as `_lean_spot_targets_lamps`,
     and the height fade's code has no sin, cos or texture read. So the jump is the driver's block placement of base
     code, not a loop of ours. The file still passes at 20 registers and 6 waves. Worth a look only if R15 or R14
     shows the `_fade` twin slower than its sibling.
6. **0.39.0's final twins** differ from the counted `767a82200` files in one constant only. That is the lamp
   direction's clamp, 1e-6 → 1e-14 (the review's N7). Their SPIR-V is otherwise instruction for instruction the
   same (2722 / 2835 / 2172 / 2285 / 2422 / 2535 / 2072 / 2185), and NVIDIA's registers and binary sizes are
   unchanged. So Q2's counts stand for them.

**Next, on the phone:**
- R15 and R18 on High's wet night (+26 ms gpu is the number to beat);
- R14 by day with `WHEN_LIT=0` (the twins' fixed cost, notably for the two sets at 6 waves against 8);
- R10's prewarm time with the bit.

The Mac's files are on the Mac, in `~/.cache/btbh-mac/q2/`.

#### Known (0.39.0)

- **A lamp within 1e-7 units of the shaded point** (d² ≤ 1e-14; the review's N7):
  - `evaluate_lamps` falls back to straight up there (its second normalize); the twin's direction is shorter
    instead, 0 at the lamp itself, so it adds less or nothing.
  - Matching it would take a select per lamp in the body Q2 counted. So the twin keeps one constant: 1e-14, not 1e-6.
    From 1e-7 to 1e-3 units it now lights the point as the full shader does; the first build left a dark dot there.
  - Within 1e-7 units of a lamp, a pixel's world position is a measure-zero case.
- **Colour × energy on the CPU** (the review's N8):
  - The table holds each light's colour × energy as one float product. The full shaders multiply the weight first.
  - So a colour × energy past FLT_MAX (about 3.4e38) is inf in the twin where the full shader's light may stay
    finite. The lighting bounds no energy from above; no scene comes near it. Written down in `scene.c` rather than
    guarded.
- **The comparison with an earlier build's twins is manual** (the review's N6). `BTBH_MID_TIER_SMOKE_REFERENCE=<dir>`
  draws the night, dusk and day with that folder's twins and holds them to the contract. CTest doesn't set it, so
  "within 1 level of 0.38.0's twins" rests on runs by hand, recorded here and in the CHANGELOG. The checks against
  the full shaders run in CTest.
- **By day the twins aren't everywhere the plain file's bytes** (v2's n165):
  - **What v2 saw:** on a held day with `BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT=0` (the twins on every frame, nothing lit),
    its NVIDIA desktop captures show 7 px (flat) and 4 px (hills), each 1 level: a texel or two on roofs near the
    kaiju. 0.38.0's twins drew the plain bytes there; this PC's smokes see the same bytes.
  - **Within the contract** (phase 3's). With the default (phase 1a) an unlit frame draws the plain file, so nothing
    changes for v2.
  - **The source keeps the plain file's order.** The twin's day path computes the sun's BRDF at a visibility of 1 and
    multiplies by the same visibility after the taps (x · 1 · v is x · v exactly). It then adds the sun, the fill, the
    spot, the lamps and the point lights in the plain file's order. So the texels are the compiler's: the moved code
    is contracted (fused multiply-adds) or scheduled differently, which SPIR-V allows. That fits v2's guess: the sun's
    sum moved before the taps, and contracted differently there.
- **Only on Windows** (Vulkan, RTX 3070 Ti). 0.39.0's twins aren't drawn on Metal yet (the mid tier smoke on the Mac
  would). NVIDIA keeps `_lean_lamps` at 64 registers; Qualcomm's count is Q2's.

## Phone runs (for the Mac, on the Xiaomi 12X)

RFC 0032's R1-R7 keep their names. These continue from R8.

- **Setup.** The kaiju bench, as for R2-R5. Hot or cold as R2-R3 were.
- **Columns.** frame, gpu and main ms. The cost line's ` lamps=` marks, counted.
- **The switches:**
  - `BTBH_GPU_SCENE_LEAN_LAMPS` (`1` / `0`): the twins with or without the bit, as in RFC 0032;
  - `BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT` (`0`: always the twins, as 0.36.0): phase 1a's;
  - v2's own lamp count (`BTBH_LAMPS_LIT`) and point-light cap knobs, as in R2 and R4;
  - `BTBH_GPU_DIAG_MODEL_FS` on `diag/lean-lamp-cost` (phase 1b).

| Run | Phase | Arms | Pass |
|---|---|---|---|
| **R8** | 1a | By day, nothing lit, High and Medium: the bit on against off (the phase 1a build). A third arm with `WHEN_LIT=0` reproduces R3. A storm's day too, its frames split by the line's word, not the mood (` lamps=glow` whenever a sign is among the batches passed, in view or not). | Within 0.3 ms (R3: +6.5 / +5.0); no ` lamps=lean` on those frames |
| **R9** | 1a | R2's arms (a wet night, Medium, 8, 12 and 16 lamps): on against off | Within 0.5 ms of R2's deltas |
| **R10** | 1a | A dusk transition (lamps fading in) and a day with flashes: a frame-time trace; the lazy creation log; the prewarm's pipeline count and wall time, against 0.36.0's with the bit | 0 pipelines after the prewarm; the largest frame at a flip at most the lit steady state + 2 ms. Count and time recorded for v2 |
| **R11** | 1a | v2's ordinary day (its flashes, the kaiju's glow, fires; R3's "flashes only" path), a few minutes | The share of frames with ` lamps=lean` and the mean frame against the bit off. It decides how much phase 2 matters by day. |
| **R12** | 1b | By day, nothing lit: A13 (`_lean` at 22 registers) against A0 | Its Δ against R3's +5.0 / +6.4 main: about all of it means occupancy is the day's cost; much less means code size too |
| **R13** | 1b | By day, the twins forced: each variant Q2 shows at 21 registers or fewer (A7, A14, A15, A8 likely) against A0 | 1 ms or less is phase 2's case |
| **R14** | 2 | By day, nothing lit, `WHEN_LIT=0`, High and Medium: twins against plain | **1 ms or less** (v2's threshold) |
| **R15** | 2 | R2's arms | 12 lamps: gpu +13 ms or less (R2: +17.7); the per-lamp slope no worse than R2's |
| **R16** | 2 | R5's captures: night, phone Medium, twins against no lamps and against the full tier; and against 0.36.0's twins | Exact cuts (2a, 2b): identical, or within 1 level. 2c: its contract. R5's 12.6 % and 25.4 % held |
| **R17** | 2b | Medium by day and at night: `_lean_color` against `_lean` (the bit off), and the twins against 0.36.0's | Recorded: the output saving on `_lean` (Round 5's 5-6 ms on `_lean_spot` is the guide) |
| **R18** | 3 | R2's and R4's arms against phase 2's build; R5's captures | 12 lamps at least 2 ms better; slopes about 0.35 ms a lamp and about 0.5 ms a point light or less; R5's measures held |

## Compiler counts to request

**Qualcomm** (the GLES binary route; the Mac):
- **Q1: answered** (the Mac, 2026-12-08: "Registers", "Each lamp" and "Each point light" above). The peak is in the
  lit path's sun PCF, not the lamp code; the twin keeps 12 components more through it, the light loops' inputs; the
  relief's taps aren't live there; the half registers add nothing; the lamp loop's invariants are computed before the
  loop; 1/r² and 1/radius are the only reciprocals of constants alone; the "inner loop" is the N·L ≤ 0 branch to a
  shared zero stub; the point loop has two copies.
- **Q2, phase 1b, A0-A16:** non-nop instructions; highest full register + 1; highest half register + 1; waves by the
  rule; texture ops; loops; branches; cat4 count; the lamp body's and the point bodies' sizes.
- **Q3, phase 1b, the other files:** the same columns for `_lean_spot`, `_lean_unshadowed`, `_lean_spot_targets` and
  their `_lamps` twins, and for `_lean_fade` and `_lean_lamps_fade`. Only `_lean` and `_lean_lamps` are known. v2's
  High draws `_lean` into three targets; its kaiju-share frames draw `_lean_spot_targets`. (Answered for the plain files
  and 0.39.0's twins by the 0.39.0 count above; `_lean_fade` stays uncounted.)
- **Q4, phases 2 and 3:** Q2's columns for each changed or new file. The gate is 21 full registers or fewer (6 waves),
  and the lamp and point bodies' sizes against Q1's. **Answered for 0.39.0** (the Mac, 2026-12-08, asked as "Q2"):
  every twin at 17-20 full registers and 6 waves, the lamp body 94-98 instructions with 3 cat4, the point body 28 with
  1 in one copy; `_spot_lamps` and `_unshadowed_lamps` at 6 waves against their plain files' 8. "Q2: Qualcomm's
  counts (answered)" in "Phases 2 and 3: as built". A later change to a lean file reports these columns again.

**Turnip** (drm-shim, FD650):
- **T1, phases 1b and 2:** A0, A1, A7 and A12: waves, full registers, instructions, preamble, loops. Does Turnip keep
  all three light loops rolled once the point lights have `[loop]`? Parity only: no decision rests on Turnip.

## Identity

- **Phase 1a:** every frame as 0.36.0's, to the byte, with the switch unset or at `0`. All 164 shader outputs byte
  for byte.
- **Phase 2:**
  - the plain lean files and every non-twin file byte for byte;
  - 2a's twins 0 px against 0.36.0's on the desktop;
  - 2b's new files 0 px in colour;
  - 2c within its contract.
- **Phase 3:** the full shaders and the plain lean files byte for byte. The twins within 1 level at 99.9 % of the
  pixels, at most 3 levels.
- **As built (0.39.0, 2a and 3 together):** every file but the eight twins (and the three FSR 3 passes' MSL, the
  separate fix) byte for byte against 0.38.0. The twins by day: the plain files' bytes in this PC's smokes, 7 and 4 px
  at 1 level in v2's held-day captures with `WHEN_LIT=0` (the default draws the plain files on an unlit frame, so the
  day picture is unchanged). At night and at dusk within phase 3's contract of the full shaders and of 0.38.0's twins
  ("The picture on this PC").

## Compatibility

- **Phase 1a:** source and binary compatible: no struct or enum changes, one `HAS_` macro.
  - **Behaviour change 1:** a frame with the bit and nothing lit now draws the plain files. The pixels are the same.
  - **Behaviour change 2:** a prewarm with the bit now makes both blocks.
  - v2 needs no change. A host that wants 0.36.0's behaviour sets the switch to `0`.
- **Phase 2:** shader changes only. 2b adds four files. A host that ships its own shader list adds them. Without
  them, a one-target lean frame falls back to `_lean` with a line on stdout, as RFC 0032's decision 26 does for its
  file.
- **Phase 3:** the twins' lamp-lit and point-lit pixels move within 1 level.

## Not in this RFC

- **`_lean` at 8 waves.** It would need 16 full registers or fewer, against 20: a lean-tier change for every phone
  preset, measured on its own.
- **A cheaper lean sun filter** (RFC 0032's question 3).
- **The full shaders' lamps.** They keep their functions. Phase 3's arrangement could be offered there later, with
  its own identity note for every host.
- **Folding lamps and point lights into one list** (a breaking change, noted since CHIMERA's map-look note).

## Questions

1. **Does Qualcomm's compiler hoist?** Answered: not into a preamble (it has none), and the rolled loops compute each
   lamp's 1/r² per pixel. Within the shader it does: the lamp loop's invariants are computed once a pixel, before the
   loop (Q1). Turnip's preamble numbers don't apply to the phone.
2. **What holds the twin's 22nd register?** Answered (Q1): the light loops' inputs (a copy of the world position, the
   lamp count, the lamp loop's invariants), live through the lit path's sun PCF: 49 components there against
   `_lean`'s 37. Not the relief's taps, which the draft suspected.
3. **Does Qualcomm keep the per-pixel BRDF terms inside the lamp loop?** Answered (Q1): no. It computes them once a
   pixel, before the loop and before the PCF, which is what costs the register.
4. **Is Mesa's wave rule the A650's, and do half registers count?** The half registers: answered (Q1), they add
   nothing to either file. The rule: R12 measures the effect directly.
5. **For v2: how often do your day frames hand a point light?** Answered (v2, 2026-12-08):
   - By day only two sources hand point lights: the end scene's own lights, and the VFX flashes (explosion, electric,
     cold_burst, acid_splash) at half energy. The kaiju's glow, breath, fire jets, vortices, burning cells and neon
     signs are dark-hours only.
   - A quiet day frame has none. In a fight blasts flash often, so a sizeable share of combat frames has one for a few
     frames each (not measured). Under phase 1a those frames draw the twins.
   - If R8 or R11 shows that matters, v2 can stop sending day flashes on its phone lines (its `OFF_FLASHES` path).
6. **For v2: do you draw unlit batches with a negative normal scale** (the relief from the albedo) on the phone?
   Answered (v2): never. The kit's normal scales are positive, and the kaiju passes glTF's `normalTexture.scale` (1.0
   by default). The twins can drop the relief in phase 2. If a guard is wanted, v2 suggests a host-side assert or
   clamp, documented; phase 2a takes a documented difference and a line once a process.
7. **For v2: do you want one-output lean files for Medium** (phase 2b, RFC 0032's question 4)? Answered (v2): yes, if
   the picture is identical on Medium's lines and an R-run shows a gain (R17). v2 adopts them per phone line.
8. **For v2: is phase 3's within-1-level copy of the lamp and point-light math acceptable,** leaving RFC 0032's
   decision 4? Answered (v2): acceptable.
9. **For the coordinator: placement.** Answered for phase 1a: 0.38.0 ("Phase 1a: as built"). v2 takes its bit when it
   ships and builds no host-side copy meanwhile. Phases 2 (2a) and 3: 0.39.0, together, after the phone's phase 1a
   runs ("Phases 2 and 3: as built"). Phase 1b's round is still to place.
