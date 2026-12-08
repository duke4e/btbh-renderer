# RFC 0033: The lean lamp twins' cost on the Adreno 650: the twins only on a lit frame, the lean file's wave count, and cheaper lamp and point-light bodies

- **Status:** Draft (2026-12-08) on `feature/rfc-0033-lean-lamp-cost`, branched from `release/0.37.0` at `366d4014a`.
  That commit's shaders are 0.36.0's (`020969b67`) to the byte. This is a design: nothing is built. The coordinator
  asked for the analysis, the options and the phases. v2 decides what is built.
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

  Nothing was compiled or measured on this PC for this draft: no shader changed.
- **Number:** 0033 follows 0032.

## Summary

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
- **The source's prime suspect for the 22nd register:**
  - **What stays alive.** Five scalars that `_lean` doesn't keep stay alive through the texture-heavy start of
    `shade_fragment`: the unlit relief's four albedo taps (`model.frag` 2969-2983) and the instance's light factor.
  - **Why they are there.** In `_lean` the taps are dead code: its point lights are compiled out. In the twins they
    live until the unlit branch (3193-3202). The light factor lives until the lens glow (3027).
  - **What decides.** Where the dump's highest register is first written and last read (Q1).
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
    those frames. This revises RFC 0032's decision 2 ("Never flip, revisited"). v2 can try it from its side today: set
    the bit per frame and prewarm both posts.
  - **1b. A diagnostic round.** Compile-only variants go through the Mac's Qualcomm route to find what holds the
    22nd register. One phone probe splits R3 into occupancy and code size. Neither ships.
- **Phase 2 (registers): every twin at 21 full registers or fewer on Qualcomm, so it keeps `_lean`'s 6 waves:**
  1. Byte-identical cuts first: the relief kept as two differences, the lens glow added before the surface detail,
     `[loop]` on the point lights.
  2. If v2 wants them, one-output lean files for v2's Medium. This is RFC 0032's question 4; Round 5 priced the
     unbound outputs at 5-6 ms.
  3. Half precision only if 1 and 2 aren't enough.

  Gate: with the twins forced, by day, no more than 1 ms over the plain file.
- **Phase 3 (each light's body, for the night):** lean-only copies of the light functions, within 1 level of
  today's.
  - The lamp body goes from 113 instructions with 7 transcendental operations to about 90 with 4.
  - The point light goes from 32 instructions with 3 to about 24 with 1, and none out of reach.
  - The CPU supplies the few per-light constants (option 1). This is minor, as the coordinator expected: one of the
    lamp's seven transcendental operations, one of the point light's three.
- **Open questions:**
  - **Answered.** "Does Qualcomm's compiler hoist?": no. It has no preamble, and each lamp's uniform reciprocal
    runs per pixel inside the rolled loop.
  - **Still open:**
    - which value holds the 22nd register (Q1);
    - whether Qualcomm keeps the per-pixel BRDF terms inside the lamp loop (Q1);
    - how often v2's day frames hand a point light (R11);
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

The Mac's reading of the twin's code:
- **The lamp pools** are one loop behind a uniform-predicated branch: 113 instructions a lamp (3 rsq, 4 rcp, 8 indirect
  constant reads) plus a 16-instruction inner loop.
- **The two point-light loops** are 32 instructions each.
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
- **The caveat:** whether Qualcomm's hardware setup follows the same rule, and whether its half registers count (the
  merged register file), is not proven. Q1 asks for the half registers, and R12 measures the effect directly.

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

**Qualcomm's growth, read against the source:**
- **Texture ops, +5:** the relief's four taps and its `GetDimensions`.
- **rsq, +4:** the lamp body's three, and the relief normal's `normalize`.
- **rcp, +14:** the lamp body's four and each point loop's two make 8. The easing's divides (two in each of its two
  calls, live once the added light can be other than 0) probably make most of the rest. Q1 settles it.
- **Loops, +3:** the lamp loop and the two point-light loops.

So the static counts are the loops' own per-iteration work, once each. Nothing needs a per-lamp table folded into the
constant file to explain them. Each lamp's uniform reciprocal (1/r²) is computed per pixel, inside the loop
("Turnip against Qualcomm" below).

### Registers: what the twins keep alive that `_lean` doesn't

The coordinator named four suspects: the pools' accumulators, the BRDF inputs, the normal map and the wetness. By the
source, only the first two are the twins' own. Two smaller items join them.

1. **The start of the shader (top to discard, 2943-3065), the likely peak:**
   - **What happens there.** The texture work happens there in both files: the albedo, emission, normal and ORM
     samples, the dig mask, and the baked detail's layers or the paving.
   - **What the twins add.** The relief's four taps (4 scalars) and the light factor (1 scalar). The factor is
     consumed by the emission at 2998 in both files, and again by the lens glow at 3027 in the twins.
   - **Why the taps can't move.** They are implicit-derivative samples, so a compiler can't sink them past the
     discard to where they are used.
   - **Why it may be the peak.** If `_lean`'s 20 is set here, with many fetches in flight, five scalars more (a vec4
     and a quarter) can push it to 22.
2. **The tail (past the fill, 3544-3557), the twins' own section:**
   - **The BRDF inputs** stay alive from the fill to the end of the point loop: the world position (3), albedo (3),
     normal (3), view (3), roughness, metalness and F0 (3). In `_lean` they die at the fill's BRDF.
   - **The outputs** stay alive in the multi-target files: the ambient's diffuse and specular (6), the emission (3),
     the alpha and the occlusion.
   - **The accumulators:**
     - In the lamp loop, the lamp sum (3) sits beside `lighting` (3).
     - In the point loop, the point sum (3) and `albedo (1 - 0.7 metalness)` (3) sit beside `lighting`.
     - The easing needs `lighting` as its base, so the point sum can't fold into it.
   - **The per-lamp temporaries:** the delta, d², the light vector, the half vector, three dot products and the BRDF's
     partials.

   By a count of the source, the lamp BRDF holds about 45-60 scalars (12-15 vec4). That is under 20 registers unless
   the compiler hoists the loop-invariant BRDF terms out of the loop (another 8-10 scalars: N·V, its Schlick term,
   alpha, f90, f90 − F0, `albedo (1 - metalness) / π`). Q1 asks whether it does.
3. **The normal map** is sampled at 2999-3003 and consumed at 3072-3081, in both files alike. The mapped normal then
   lives to the end in both: it is an output.
4. **The wetness** (`apply_surface_wetness`, 3136) reads the derivatives taken at 2952-2953 in both files. Its
   roughness lives to the end in both: an output.
5. **The unlit branch** holds fewer values than the lit tail: no view, no F0 and no ambient outputs. It is unlikely
   to be the peak.

**The working hypothesis:**
- **The claim.** `_lean`'s 20 is set at the start of the shader or in the sun's comparison taps (fetches in flight).
  The twins' 22 comes from the start's five new scalars, or from the tail if Qualcomm hoists the BRDF invariants.
- **The test.** In the dump, the first write and the last read of the highest register (r21) name the section that
  holds the peak (Q1). The ablation variants confirm it (Q2).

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

The ops are estimates from the source. Qualcomm's dump counts 113 instructions, 3 rsq and 4 rcp. The
transcendental column matches it exactly.

**What is truly per-lamp constant (option 1's question):**
- 1/r² (one of the seven transcendental operations), r², the energy test, and colour × energy.
- About 5 of the 113 instructions. Option 1 is minor for lamps, as the coordinator expected.

**What is per pixel but the same for every lamp:** N·V and its clamp, Schlick(N·V), alpha, f90, f90 − F0, and
`albedo (1 - metalness) / π`.
- **If Qualcomm recomputes them each iteration,** that is 15-20 of the 113.
- **Hoisting them is exact** (the same operations on the same operands), but it keeps 8-10 more scalars alive across
  both loops. It conflicts with phase 2's register goal, so it comes only after phase 2 leaves room.

**Can the 113 shrink?** Yes:

| Change | Saves a lamp, a pixel in reach | Identity |
|---|---|---|
| Drop the second normalize of a unit vector | 1 rsq, about 7 | The light vector's last bits: within 1 level |
| 1/r² from the CPU | 1 rcp, about 2 | The dump's rcp shows the driver divides as rcp then multiply; the CPU's 1/r² is correctly rounded, the GPU's rcp isn't: within 1 level |
| D and G under one reciprocal | 1 rcp, about 2 | Within 1 level |
| Colour × energy from the CPU, and a scalar-first combine (one vec3 multiply each for the diffuse and the specular) | about 6-8 | The multiplication order changes: within 1 level |
| The energy test gone (the CPU drops lamps of energy 0, keeping the order) | about 2 | Exact: such a lamp adds exactly 0 |
| **All of the above** | **113 to about 90; 3 rsq + 4 rcp to 2 + 2** | Within 1 level |
| And the same-for-every-lamp terms hoisted | to about 70-75 | Exact, but more registers |
| A Lambert diffuse for lamps (no Burley) | about 10 more | A look change on dry ground: rejected (RFC 0032 decision 4) |

### Each point light: 32 instructions

`evaluate_point_lights` (947-976) does the following:
- the vector to the light and its length (a square root), computed before the reach test, so every pixel pays it
  for every light;
- the test;
- `1 - d / radius`, a reciprocal of a per-light constant;
- the facing, `dot(normal, to_light / max(d, 1e-4)) · 0.7 + 0.3`, with a second reciprocal and a vec3 scale;
- falloff², times the energy, times the colour, added in.

It runs in two loops: the unlit path's and the lit one's.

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
    are inside the loop bodies, one of each statically, one per lamp per pixel dynamically. Q1 asks the Mac to
    confirm it from the operands of the lamp body's rcp.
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
    found the phone's picture identical.
  - **History.** The temporal history (FSR 3, the phone TAAU) sees the same picture across a flip.
  - **The energy rule is exact, light by light:**
    - **Lamps.** A lamp of energy 0 returns 0 at 882. The lighting already refuses negative or non-finite lamp values
      (`scene.c` 10057-10064).
    - **Point lights** aren't validated. The twins draw a negative energy as darkening, and a value that isn't finite
      as a NaN. Only an all-finite point light of energy 0 adds exactly nothing (`colour × 0`), so only such a light
      leaves the frame unlit. A frame with a broken point light keeps 0.36.0's twins and their pixels.
- **Why the renderer and not only v2.**
  - **v2 can do it today, no renderer change:** set the bit only on lit frames and prewarm both posts. This is the
    cheapest way to get R8's number.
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
| 4 | Register cuts (live ranges, accumulators, half precision) | **to about 0 if the twins reach 21** | the same | the fixed share, and the lights' latency | Exact for the reorders; within N levels for half precision | Fragile: the driver's allocator decides (RFC 0022: "codegen luck") | **Phase 2**, picked by the ablation |
| 5 | The lamp loop unrolled, or blocks packed into a loop | worse (2× code) | | 8 direct reads a lamp | Exact | Code size | **No**; `[loop]` on the point lights only |
| 6 | One-output lean files for one-target frames (v2's Medium): `_lean_color` and its twin | Plain and twins both gain Round 5's output saving (5-6 ms on `_lean_spot`) | | the same | Exact in colour | 4 files (with the `_fade` twins). The `#error` that ties `BTBH_LEAN_COLOR_ONLY` to the spot cut (`model.frag` 63-65) goes. Medium's plain frames change file. | **Phase 2b, if v2 wants it** (RFC 0032's question 4); A8 says what it frees |
| 7 | The unlit relief: two differences instead of four taps, or dropped from the twins | maybe a register | | | Two differences: exact. Dropped: changes unlit batches with a negative normal scale under point lights. | None, or a look change v2 may not have | **Phase 2a** (the differences); dropping it if v2 has no such batch |
| 8 | Lamps in a pass of their own, or a light texture on the ground | | | Removes the loop from the opaque pass | Look change | The pass needs albedo, roughness and normal targets (M1 prices a target at 3.5 ms), or loses the glints | **No** |
| 9 | A cheaper lamp BRDF (Lambert, no Burley) | | | about 10 instructions a lamp | Look change | RFC 0032's decision 4 | **No** (phase 3 keeps the BRDF) |

## Recommendation: phases

| Phase | What | Shaders | Picture | Release |
|---|---|---|---|---|
| 1a | The twins only on a lit frame; the prewarm makes both blocks; the switch | none | Exact | the next (0.38.0, if the coordinator places it there) |
| 1b | The diagnostic round: compile-only variants for Q2, the occupancy probe R12 | `diag/lean-lamp-cost`, not merged | none | with 1a |
| 2a | Byte-identical register cuts in the twins | the 8 twins | Exact on the desktop; phone within 1 level | after 1b |
| 2b | One-output `_lean_color` and `_lean_color_lamps` (and `_fade`) for one-target frames | 4 new | Exact in colour | if v2 asks |
| 2c | Half precision for the lights' sums and colours | the 8 twins | Within 2 levels at 99.5 % of pixels | only if 2a and 2b leave a twin over 21 |
| 3 | Lean-only lamp and point bodies; CPU constants | the 8 twins | Within 1 level | after 2 |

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
| A4 | A1 without the relief (`lit_normal` = the normal) |
| A5 | A1 with the relief held as two differences |
| A6 | A1 with the lens glow added right after `apply_surface`, before `btbh_lean_surface_detail` (which returns at once for pattern 6, so the albedo it reads is the same) |
| A7 | A5 + A6 + `[loop]` on both point-light loops: phase 2a as a whole |
| A8 | A1 and A0 with one output (`BTBH_LEAN_COLOR_ONLY 1` without the spot cut): option 6 |
| A9 | A1 with the lamp and point-light sums computed before the ambient, the final adds in the same order |
| A10 | A1 with the lights' sums, colours and BRDF scalars in half precision (`min16float`: RelaxedPrecision; mediump on the GLES route) |
| A11 | A1 with the lamp sum folded into `lighting` |
| A12 | A1 with phase 3's lamp and point bodies |
| A13 | `_lean` padded until Qualcomm's dump shows 22 full registers, with the same code otherwise: kept values read once at the end under a uniform condition no frame meets |

**Picture contract:** none (it isn't merged). The desktop smokes check A5, A6, A7 and A9 at 0 px against A1, so the
counts belong to exact cuts.

**Phone acceptance:**
- **R12 (A13 by day).** It says how much of R3 is occupancy.
- **R13.** The variants Q2 shows at 21 registers or fewer, by day with the twins forced, against A0.

**Compiler counts:** Q1 (from the dumps the Mac already has), Q2, Q3, T1.

### Phase 2: the twins at `_lean`'s waves

**What:** the cuts that Q2 and R13 show bring each twin to 21 full registers or fewer on Qualcomm, in this order.

1. **2a, exact:**
   - the relief as two differences (`relief_right - relief_left`, `relief_down - relief_up`, kept from 2983 instead
     of four taps);
   - the lens glow before the surface detail;
   - `[loop]` on `evaluate_point_lights`;
   - the reorder (A9), if Q2 shows it helps;
   - if v2 has no unlit batch with a negative normal scale (question 6), the relief dropped from the twins (A4).
2. **2b, if v2 wants it:** one-output `_lean_color` and `_lean_color_lamps` (and their `_fade` twins) for frames into
   one colour target: v2's Medium.
   - They answer RFC 0032's question 4.
   - The lean set gains a sun-into-one-target set, as `_lean_spot` is for the spot.
3. **2c, only if needed:** half precision (A10) or the folded lamp sum (A11), each with its contract below.

**A standing budget.** Every lean file stays at 21 full registers or fewer on Qualcomm's compiler. A later change to
a lean file reports Q4's columns for it.

**Picture contract:**
- **2a:** exact on the desktop (0 px against 0.36.0's twins). On the phone within 1 level: the driver may fuse
  multiply-adds differently.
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
  - 1/r² from the CPU;
  - D and G under one reciprocal;
  - colour × energy from the CPU, with a scalar-first combine;
  - zero-energy lamps dropped on the CPU, keeping the order.
- **The point light:**
  - the d² test first;
  - one rsq;
  - 1/r and colour × energy from the CPU.
- **The same-for-every-lamp terms** hoisted out of the loop, only if phase 2's build has a register to spare (Q4).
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
| **R8** | 1a | By day, nothing lit, High and Medium: the bit on against off (the phase 1a build). A third arm with `WHEN_LIT=0` reproduces R3. | Within 0.3 ms (R3: +6.5 / +5.0); no ` lamps=lean` on those frames |
| **R9** | 1a | R2's arms (a wet night, Medium, 8, 12 and 16 lamps): on against off | Within 0.5 ms of R2's deltas |
| **R10** | 1a | A dusk transition (lamps fading in) and a day with flashes: a frame-time trace; the lazy creation log; the prewarm's pipeline count and wall time, against 0.36.0's with the bit | 0 pipelines after the prewarm; the largest frame at a flip at most the lit steady state + 2 ms. Count and time recorded for v2 |
| **R11** | 1a | v2's ordinary day (its flashes, the kaiju's glow, fires; R3's "flashes only" path), a few minutes | The share of frames with ` lamps=lean` and the mean frame against the bit off. It decides how much phase 2 matters by day. |
| **R12** | 1b | By day, nothing lit: A13 (`_lean` at 22 registers) against A0 | Its Δ against R3's +5.0 / +6.4 main: about all of it means occupancy is the day's cost; much less means code size too |
| **R13** | 1b | By day, the twins forced: each variant Q2 shows at 21 registers or fewer (A7, A8, A4 likely) against A0 | 1 ms or less is phase 2's case |
| **R14** | 2 | By day, nothing lit, `WHEN_LIT=0`, High and Medium: twins against plain | **1 ms or less** (v2's threshold) |
| **R15** | 2 | R2's arms | 12 lamps: gpu +13 ms or less (R2: +17.7); the per-lamp slope no worse than R2's |
| **R16** | 2 | R5's captures: night, phone Medium, twins against no lamps and against the full tier; and against 0.36.0's twins | Exact cuts (2a, 2b): identical, or within 1 level. 2c: its contract. R5's 12.6 % and 25.4 % held |
| **R17** | 2b | Medium by day and at night: `_lean_color` against `_lean` (the bit off), and the twins against 0.36.0's | Recorded: the output saving on `_lean` (Round 5's 5-6 ms on `_lean_spot` is the guide) |
| **R18** | 3 | R2's and R4's arms against phase 2's build; R5's captures | 12 lamps at least 2 ms better; slopes about 0.35 ms a lamp and about 0.5 ms a point light or less; R5's measures held |

## Compiler counts to request

**Qualcomm** (the GLES binary route; the Mac):
- **Q1, now, from the dumps the Mac already has** (`~/gl036dump/{unset,_lamps}.0.asm`):
  1. The first write and the last read of the highest full register (r21.* in `_lamps`, r19.* in `unset`), with about
     10 instructions of context each: which section holds each file's peak.
  2. The highest half register in each.
  3. The lamp loop's body:
     - Is the "16-instruction inner loop" the skip over lamps out of reach (index, two reads, the distance, the test)?
     - Are the five-multiply chain of Schlick(N·V), alpha², f90 and `albedo (1 - m) / π` inside the 113 or before the
       loop?
     - Which of the 4 rcp reads only constant-file data (1/r²)?
  4. Each point-light loop's body: its cat4 instructions and indirect constant reads.
  5. Whether the four relief taps' results (texture ops near the top, under the `unlit_enabled` / `material_factors.x`
     condition) stay in registers until the unlit branch.
- **Q2, phase 1b, A0-A13:** non-nop instructions; highest full register + 1; highest half register + 1; waves by the
  rule; texture ops; loops; branches; cat4 count; the lamp body's and the point bodies' sizes.
- **Q3, phase 1b, the other files:** the same columns for `_lean_spot`, `_lean_unshadowed`, `_lean_spot_targets` and
  their `_lamps` twins, and for `_lean_fade` and `_lean_lamps_fade`. Only `_lean` and `_lean_lamps` are known. v2's
  High draws `_lean` into three targets; its kaiju-share frames draw `_lean_spot_targets`.
- **Q4, phases 2 and 3:** Q2's columns for each changed or new file. The gate is 21 full registers or fewer (6 waves),
  and the lamp and point bodies' sizes against Q1's.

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

1. **Does Qualcomm's compiler hoist?** Answered: no. It has no preamble, and the rolled loops compute each lamp's 1/r²
   per pixel. Turnip's preamble numbers don't apply to the phone.
2. **What holds the twin's 22nd register?** The hypothesis is the relief's four taps and the light factor, alive
   through the texture-heavy start of the shader. Q1(1) and Q2 decide.
3. **Does Qualcomm keep the per-pixel BRDF terms inside the lamp loop?** If it does, hoisting them saves 15-20
   instructions a lamp but costs registers (Q1(3)).
4. **Is Mesa's wave rule the A650's, and do half registers count?** R12 measures the effect directly.
5. **For v2: how often do your day frames hand a point light** (flashes, the kaiju's glow, fires)? If most do, phase
   1a saves little by day and phase 2 is the day's lever (R11).
6. **For v2: do you draw unlit batches with a negative normal scale** (the relief from the albedo) on the phone? If
   not, the twins can drop the relief: four scalars and five texture ops fewer, and no change to your picture.
7. **For v2: do you want one-output lean files for Medium** (phase 2b, RFC 0032's question 4)? They change the file
   Medium's plain frames draw with, not their pixels.
8. **For v2: is phase 3's within-1-level copy of the lamp and point-light math acceptable,** leaving RFC 0032's
   decision 4?
9. **For the coordinator: placement.** Phase 1a in 0.38.0 (no shader change) and phase 1b's diagnostic round with
   it.
