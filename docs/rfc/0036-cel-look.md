# RFC 0036: The cel look, an opt-in toon shading tier

- **Status:** Accepted, 2026-12-09; phase 1 (1a and 1b) built for 0.44.0 on `feature/0.44.0-cel-look`, in compile-time
  `_cel` twins rather than uniform branches (decision 19, measured: it supersedes decision 14 and the grading's and AO
  steps' branches), with the build's notes and costs in decision 20. v2 answered its twelve questions, and its
  coordinator decided the owner's five for the owner, who leaves technical calls to it ("Decisions"). The ink is planned
  for 0.45.0; its costs here are estimates (see "Cost"). Decision 23 (0.45.0) cuts the twins' cold prewarm; decisions
  24 to 27 (0.45.0) take v2's three notes on the look (the highlight's roughness and the wet sheen, a face band normal
  per batch, the rim with the sun).
- **Requested by:** Be The Bullet Hell v2 (its coordinator, 2026-12-09), for a cel-shaded look the game can switch on
  per frame
- **Affects:**
  - Be The Bullet Hell v2: adopts it (one setter call; a batch bit for anything that must keep today's shading).
  - Be The Bullet Hell (v1, Swift), CHIMERA and Tyrian3D: nothing. It is opt-in, and a window that never calls the
    setter draws today's frame pixel for pixel. They rebuild the shaders with the C core, as every release.
- **Issue:** none
- **Depends on:** nothing new. Line numbers are at v0.42.0 (`5c1ee681c`) in `btbh_gpu.h`
  (`include/btbh_gpu/btbh_gpu.h`), `scene.c` (`src/gpu/btbh_gpu_scene.c`), `model.frag`
  (`shaders/gpu/production_model.frag.hlsl`), `tonemap.hlsli`, `post.frag`, `hdr.hlsli`, `hbao_resolve.frag` and
  `hrc_resolve.comp` (all under `shaders/gpu/`, `production_` dropped). 0.43.0's water flow (RFC 0035, on
  `feature/0.43.0-water-flow`) rewrites about 420 lines of `model.frag`, grows `BatchExtension` by a float4 and the
  batch to 296 bytes; phase 1 lands on top of it, and its line numbers move with it.
- **Sources:** v2 at `380bbb8ff` (its main), which pins v0.42.0 (`V2\renderer.pin:5`; V2 is `Be-The-Bullet-Hell\v2`):
  its kaiju outline and x-ray (`crates\v2-render\src\scene.rs`), presets (`graphics.rs`), cascades
  (`v2-platform\src\radiance.rs`) and perf notes (`docs\perf-2026-11-27.md`, `docs\mobile.md`, `docs\coop.md`,
  `beat-the-bullet-hell.md`).
- **Measurements:** none new. The estimates start from measured passes: RFC 0017's bandwidth on this desktop (RTX 3070
  Ti), the distance pass's bench in the CHANGELOG (0.27.1), v2's per-pass tables and RFC 0033's register and wave
  counts on the Adreno 650.
- **Number:** 0036. 0034 (upload hitches) and 0035 (water flow) are on their own branches.

## Summary

- **Feasible, in two pieces.** The shading items (bands, hard specular, hard and tinted shadows, flat ambient, stepped
  AO, a scene rim, the grading) are **uniform branches** in files that exist: **no new file and no new pipeline**, so
  the look toggles per frame for free. The ink outlines are **one new fragment shader** (`production_cel_ink.frag`, 164
  outputs become 165) and **2 small pipelines** (up to 6 with the kaiju's own style), made on a load screen by a
  prewarm bit.
- **As built (0.44.0, decision 19):** measured, the branches cost the look-off frame more than allowed, so the look
  lives in 32 compile-time `_cel` twins (of the 24 full scene files, the post tail's six and the two occlusion
  resolves), which the frame picks; the 170 existing shaders keep 0.43.0's bytes. Turning the shading, the grading or
  the AO steps on or off switches pipeline sets (`BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS` makes both).
- **API:** `btbh_gpu_window_scene_set_cel_look(window, const BTBHGPUSceneCelLook *, report)`, the cover's pattern
  (copied at the call, kept until the next call, NULL clears). A 192-byte struct without pointers; `flags` 0 or NULL
  draws today's frame pixel for pixel. A batch opts out with `BTBH_GPU_SCENE_BATCH_NO_CEL` (`flags` bit 7). Defines:
  `BTBH_GPU_SCENE_HAS_CEL_LOOK`, then `BTBH_GPU_SCENE_HAS_CEL_INK`.
- **Uniforms:** the shading words (96 bytes) extend the cover's block in fragment slot 3, pushed once a pass; the
  grading's 16 bytes extend the post block. **Nothing pushed per batch grows**: the per-draw switch is a free bit
  (11) of `unlit_enabled`, which every batch pushes already.
- **The ink** runs at render size, after the opaque scene, its AO and the cascades and before the volumes and the
  transparent pass: FX, particles, water and glass draw over it, and FSR 3 and the TAAU resolve it with the jittered
  scene, so it needs no history of its own. It reads the scene distance (the soft particles' R32F pass), not the
  normal target, and draws no ink on planes at any angle (tile seams included).
- **Cost (estimates), everything on:** +0.08-0.23 ms at 1080p on this desktop's 3070 Ti (0.12-0.45 on a card with
  half its bandwidth), +0.1-0.3 ms on the Steam Machine (the owner's 1920 x 1080 from a 0.67 render), and on the
  phone 0 for phase 1 (the lean files ignore the shading items); the ink would cost the phone +0.8-1.5 ms (1.0-1.9
  with the kaiju group), and isn't built for it (decision 9).
- **Phases:** nothing in 0.43.0; **0.44.0** the shading and grading (3-5 days); **0.45.0** the ink and the kaiju
  group (5-8 days); the lean phone version only when the owner asks for it after a desktop play-test (3-5 days and
  phone rounds).
- **Conflicts:** the height fade's dither (handled by a one-pixel rule, look test needed), non-additive cascades,
  the lean lamp twins' early sun, band aliasing without derivatives, the HDR knee, the phone's register budget.

## Need

v2 wants a cel look as one scene-level setting, set per frame (or on a load screen where pipelines must be rebuilt),
with seven items: banded diffuse, a hard or no specular, ink outlines, hard and tinted shadows, flat ambient with
stepped or no AO, a scene rim light, and grading (saturation and vibrance, a tone curve that keeps flat colours,
optional posterize). It must apply to the lit city, terrain, the kaiju (skinned), enemies and props, and leave FX,
particles, UI, water, glass and emission as they are. It must not stall gameplay frames and must work with the height
fade (RFC 0028), the x-ray, soft particles, the radiance cascades, FSR 1, FSR 3, the TAAU and HDR.

v2 has a rule against new shader files of its own (`V2\docs\synergies.md:551`), so all the shader work is the
renderer's. Today v2 has no toon shading, no Sobel and no posterize anywhere. Two related things exist:

- **v2's kaiju outline:** four extra draws of the skinned model, shifted one pixel right, left, up and down in the
  screen plane (`scene.rs:3789-3802`): unlit, alpha blended, the player's colour times 0.9 (times 1 + 1.6 x frenzy) as
  emission, drawn where the stencil isn't 1 (the lit body writes 1, `scene.rs:3750`, `KAIJU_STENCIL` at 593-594).
  Width 2 px of a 1080-line render, alpha 0.85 (`scene.rs:605-616`). An option, default off ("Kaiju outline",
  `progress.rs:69-71`); a frenzy forces it on; the partner's is always on (`partner.rs:58-73`); rivals and the
  afterimage use stencil 2. It is a glow halo outside the body, not an ink line.
- **`BTBH_GPU_SCENE_SURFACE_RIM`** (`btbh_gpu.h` 687, `model.frag` 622-637): a self-lit rim per batch,
  `pow(1 - |N·V|, 2.5)` in a tint. v2's enemy ranks use it (`bodies.rs:1774,1799-1817`).

## Design

### The shape

- **One scene setter** carries the whole look (`BTBHGPUSceneCelLook`, below). Its bits switch the items one by one.
- **Which draws take it** is decided on the CPU per draw and passed as **bit 11 of `unlit_enabled`** (2048; bits 0-10
  are taken: the unlit mode, rc receiver, ssao mode, HBAO, SSR reflectivity, ambient targets, no spot shadow, light
  factor, contact; `scene.c` 22380-22399). The bit is set when the look has a shading bit and the draw is:
  - in the opaque pass (not the transparent pass, not refraction);
  - lit (unlit draws return early at `model.frag` 3345-3491 anyway);
  - of surface NONE, GLITTER_STATIC, DISSOLVE, SHATTER, GLITTER or RIM, and not WATER, PIXEL_WATER, GLINTS, ICE,
    LIT_PARTICLE, SOFT_PARTICLE, FX_CARD or REFRACT (`btbh_gpu.h` 664-834);
  - without `BTBH_GPU_SCENE_BATCH_NO_CEL`.
- **Per pixel**, inside a cel draw, the world detail's glass (pattern 5) and lamp lens (pattern 6) skip the look, and
  **emission is never banded** (it is added after `lighting`, at 3848, 3864 and 3878).
- **The ink** is a screen-space pass and doesn't know batches; see "The ink pass".

### Branch or variant

Every item in phase 1 is a **uniform branch**: bit 11 is constant over a draw and the look's flags over a pass, so the
branch costs a scalar test, never divergence. The other road, compile-time twins, would double the 24 full, cascades
and cover outputs (and their pipelines) and turn a per-frame toggle into a load-screen rebuild; it is kept only for
the lean files, whose register budget may need it (phase 3).

The branch's risk is the off path: a branch can change how the compiler schedules the unchanged code. RFC 0032 saw
NVIDIA fuse a product into a multiply-add and move pixels by one level (its decisions 29-31; `btbh_unfused_product` and
`btbh_pass` exist for this). Phase 1 keeps "off is today's frame" by the identity smoke (see "Identity") and the same
guards where a hash moves.

**As built (0.44.0):** the identity held, but the branches' off path cost the frame time (decision 19's numbers), so
the shading moved into compile-time twins of the 24 full scene files, and the grading and the AO steps into twins of
the post tail's six files and the two resolves; the files they twin keep 0.43.0's bytes, and the lean files are
untouched, as planned.

### 1. Banded diffuse

- **Hook:** `evaluate_directional_light` (`model.frag` 906-980): N·L at 927, Disney's diffuse at 949, the GGX lobe at
  970-974, `visibility` multiplied in at 979. The sun's call at 3734 passes `sun_visibility * btbh_cloud_light`; the
  fill at 3751-3768; the spot occluder subtracts the sun at 3779-3786 (SUN_ONLY) or scales all the light.
- **Approach:** with bit 11 and `BTBH_GPU_SCENE_CEL_BANDS`, the sun's diffuse is
  `diffuse_color * band(saturate(Nb·L) * v) * light * energy`, with `v` the visibility the caller passes (shadow,
  clouds, particle transmittance) and, with SPOT_OCCLUDER_SUN_ONLY, times `1 - spot_occluder` (the subtraction at 3781
  moves inside the band, so the occluder's shadow bands like the sun's own). Disney's retro-reflection terms are
  dropped: they shape the falloff the band replaces. `band(x)` is `band_shades[0]` below `band_thresholds[0]`,
  `[1]` between, `[2]` above `[1]`, each step a smoothstep of half-width `band_softness`; two bands use shades 0 and 2
  at threshold 0. Shades of 1 keep today's normalisation, so a fully lit face matches today's brightness.
- **The normal:** `Nb` blends the interpolated vertex normal (`normal_detail` 0) to the shading normal (1), so a normal
  map's brick doesn't fray the band edge. The rim (item 6) uses it too. Since 0.45.0 a batch can take its face's normal
  instead (decision 25).
- **Other lights:** the fill bands the same way (its own N·L, no shadow). The spot and the lamps band their N·L with
  the same thresholds and keep their smooth distance falloff (question 1). Point lights stay as they are.
- **No derivatives:** a band edge can't be widened by `fwidth`. The scene shader takes its derivatives at the top, in
  uniform control flow, before the discard (`model.frag` 458-461, 3122-3125), and nothing after may take its own. So
  the edge's width is the host's, in N·L units (0 means 1/32). Far bands alias a little; FSR 3, the TAAU, SMAA and
  FXAA smooth them as they do geometry.
- **Branch; no file, no pipeline. Cost:** two smoothsteps a light on a cel pixel, in place of Disney's two terms.

### 2. Specular

- **Hook:** the GGX lobe in `evaluate_directional_light` (970-974, `legacy_default_light_specular` 0.5); the spot's in
  `evaluate_spot_light` (1032); the lamps' in `evaluate_lamps` (1131).
- **Approach:** `BTBH_GPU_SCENE_CEL_SPECULAR` replaces the lobe with a hard highlight. With `h` the GGX distribution
  over its peak, `a^4 / ((N·H)^2 (a^2 - 1) + 1)^2` (1 at the centre; the material's roughness still sizes the spot),
  the highlight is `specular_strength * smoothstep(t - w, t + w, h) * F0 * lit * light`, with `t` the
  `specular_threshold`, `w` the band softness and `lit` the sun's band position (no highlight in shadow).
  **`specular_strength` 0 is "off"**, the other choice v2 asked for. Without the bit the lobe is today's. Since 0.45.0
  the highlight fades with the roughness above `specular_roughness`, and a wet surface keeps the lobe's sheen
  (decision 24).
- The sky's reflection is the ambient's (item 5). The lamps' specular follows the bit (question 1).
- **Branch; nothing new. Cost:** cheaper than the GGX lobe it replaces (no visibility term, no Fresnel power).

### 3. Ink outlines

See "The ink pass" below: one new file, its own pass.

### 4. Shadows

- **Hook:** `primary_directional_visibility` (1739) gives the filtered visibility at 3702; it reaches the band through
  the sun's call (3734).
- **Hard edge:** with bands on, the shadow is already inside the band (item 1), so its edge is a band edge.
  `BTBH_GPU_SCENE_CEL_HARD_SHADOWS` also thresholds the visibility itself, `smoothstep(0.5 - w, 0.5 + w, v)`, for a
  frame without bands or a shadow edge harder than the bands'. The tent and PCF filters stay: a threshold of a filtered
  visibility gives a clean, stable contour, where a single tap would stair-step at the map's texels.
- **Tint:** `BTBH_GPU_SCENE_CEL_SHADOW_TINT` multiplies the pixel's diffuse light (ambient, sun and fill; not emission,
  not specular) by `lerp(shadow_tint, 1, b)`, with `b` the sun's band position (0 in the darkest band, 1 in the lit
  one; without bands the thresholded visibility times N·L). Shadowed ground then takes the tint, not a grey.
- The spot's shadows stay as they are.
- **Branch; nothing new. Cost:** a few ALU.

### 5. Ambient and AO

- **Hooks:** the image-based ambient in `shade_fragment` (`if (procedural_controls.y > 0.5f)` at 3607: the SH
  irradiance at 3614 (lean) and 3632 (full), the sky's reflection at 3633; the flat branch at 3654),
  `evaluate_ambient_multiscattering` (2285-2342, called at 3661), `specular_occlusion` (2250); the HBAO resolve
  (`hbao_resolve.frag` 111-123) and `production_ssao_resolve.frag`.
- **Flat ambient:** `BTBH_GPU_SCENE_CEL_AMBIENT` takes `lerp(L0, SH(Nb), ambient_gradient)`: 0 the SH's direction-free
  average (flat), 1 the SH at the band's normal `Nb` (today's only with `normal_detail` 1). The SH already is the
  sky-to-ground gradient, so "a settable gradient" is that blend, not new colours (question 8). The sky's reflection is
  scaled by `ambient_reflection` (0 none). The flat branch (procedural sky off) is flat already.
- **AO:** `ao_steps` with `BTBH_GPU_SCENE_CEL_AO_STEPS`: 1 is none, not off (every occlusion reads 1; the passes still
  run), 2-8 quantise the visibility to that many levels (the nearest of 1/n .. 1, the darkest floored at 1/n: decision
  22). It applies in the HBAO and SSAO resolves (`hbao_options.z`, free; the SSAO resolve's block) and to the material's
  occlusion (the ORM's AO and `specular_occlusion`). 1 keeps the AO passes running and throws their result away; a host
  that wants none should turn HBAO off, which saves its passes (question 12).
- **Branch (scene shader) and uniform (resolves); nothing new. Cost:** the flat ambient skips the L2 SH (27
  multiply-adds); the steps a few ALU.

### 6. Rim light

- **Hook:** after the lamps (3800-3830), before `lighting + emission` (3848, 3864, 3878). SURFACE_RIM is 622-637.
- **Approach:** `BTBH_GPU_SCENE_CEL_RIM` adds
  `rim_color * rim_strength * smoothstep(rim_width - s, rim_width + s, 1 - |Nb·V|) * diffuse_color` to `lighting`: a
  light on the albedo, so it tonemaps, fogs and blooms as light does and the cascades' material files count it as
  direct light (question 11 offers self-lit instead). Batches drawn with SURFACE_RIM skip it and keep their own (v2's
  enemy ranks). It is scene-wide and needs no batch field, so it is not SURFACE_RIM. Since 0.45.0 `rim_sun_energy` can
  tie its strength to the sun's (decision 26).
- **Branch; nothing new. Cost:** about ten ALU.

### 7. Grading

- **Hooks:** `tonemap.hlsli`: `btbh_pbr_neutral_tone_map` (16-42: the compression's start 0.76 at 18, the
  desaturation 0.15 at 19), `btbh_apply_color_adjustment` (58-72: saturation at 71); `post.frag`: `output_color` (57-73,
  the dither at 72), `output_color_hdr` (80-106, `btbh_hdr_highlight` at 96); `hdr.hlsli` `btbh_hdr_highlight`
  (106-128); the CPU's knee in `src/gpu/btbh_gpu_hdr.h` (17-20, `BTBH_HDR_KNEE_OUTPUT_PBR_NEUTRAL` 0.76) and curve
  (69-76).
- **Approach** (`BTBH_GPU_SCENE_CEL_GRADE`):
  - **Saturation** is the Post's own field already (v2's `PostRig` sets 1.06, `v2-platform\src\light.rs:439-676`).
  - **Vibrance** after the saturation (71): `lerp(luma, c, 1 + vibrance * (1 - sat(c)))`, which lifts dull colours
    and leaves saturated ones.
  - **The tone curve** (PBR Neutral only; Reinhard and ACES ignore both fields, decision 21): `tone_keep_saturation` (0
    today's desaturation of 0.15, 1 none) and `tone_shoulder_start` (0 means 0.76; up to 0.95). Flat colours keep
    their hue and saturation further into the highlights. **The HDR knee follows the shoulder:** the CPU's knee
    (17-20) becomes the frame's shoulder and the curve (69-76) is recomputed, or HDR's highlight lift would start
    below where the SDR curve now compresses.
  - **Posterize:** `posterize_levels` 0 off, 2-32: in display space before the dither (72), the colour's value (its
    largest channel) quantised to the nearest of 1/n .. 1 (the darkest floored at 1/n, so only black stays black:
    decision 22), so hue stays. In HDR on the SDR value before the lift (96), so HDR highlights keep their gradient
    (question 7).
- **Where:** the six post-tail outputs (`post`, `lut`, `tilt_shift`, each SDR and HDR); one runs a frame. With a LUT
  the vibrance and the tone run in `btbh_prepare_lut_input` (`lut.frag` 62) before the table, the posterize after it.
- **Uniform; nothing new. Cost:** a few ALU in a pass that runs anyway.

### Where the RC bounce goes

The cascades' bounce is added after the scene (`hrc_resolve.comp` 298-310: `albedo * (1 - metal) * bounce * 2 *
strength`, with `saturate(dot(normal, light))` at 306), and the compose writes over the scene (`rc_compose.frag`
111-113). Phase 1 leaves it **unbanded, added after the bands**: soft bounce on top of hard bands, which reads as
fill. Banding it means the cel words in the resolve and its N·L banded at 306 (question 5). v2 runs additive
cascades (`v2-platform\src\radiance.rs:277,303`, `v2-render\src\radiance.rs:230`); non-additive cascades are a
conflict (see "Interactions").

## Uniform budget

| Words | Where | Pushed |
| --- | --- | --- |
| The shading items (24 words, padded to 112 bytes) | slot 3, after the cover's 128 bytes (240 in all) | once a pass |
| Which draws take the look | bit 11 of `unlit_enabled` in `MaterialPBR` | per batch already |
| AO steps in the resolves | `hbao_options.z` (free) and the SSAO resolve's block | once a pass |
| The grading (4 words, 16 bytes) | a float4 at byte 304 of the post block | once a pass |
| The ink (phase 2) | its own block, about 128 bytes | once a draw (2-4 a view) |

- **The shading words:** flags, band count, two thresholds, three shades, softness, normal detail; specular threshold
  and strength; the tint's three; ambient gradient and reflection; AO steps; the rim's colour, strength, width and
  softness; since 0.45.0 the highlight's knee (decision 24, a float4 of its own). Pushed where the cover's block is
  today (`cover_pushed`, `scene.c` 22849-22861).
- **The grading's float4:** vibrance, keep saturation, shoulder, posterize, after `hdr_misc` (the HDR block is 304
  bytes, `hdr_tone` at 272, `scene.c` 243-297). The SDR files declare the HDR tail as unused, as the LUT file does for
  its SDR build, so both classes push the same 320 bytes.
- **The ink's block:** thresholds, colour, thickness in render pixels, fade, and the view's projection and rect.
- **Slot 3:** the cover files declare it already (`SurfaceCover`, `model.frag` 288-299). The other full and cascades
  files declare the same block, the cover part unread, so their fragment uniform count goes from 3 to 4 (`scene.c`
  6055-6057; SDL's limit is 4). The block is pushed every opaque pass, look on or off, so the binding is always valid.
  The soft fade's push to slot 3 in the transparent pass (about 22940) resets `cover_pushed` today; the cel words ride
  the same flag.
- **Not `MaterialPBR`:** pushed per batch (3,168 bytes, `scene.c` 22447-22462), with about four spare words
  (`camera_position.w`, `surface_wetness.w`, `cloud_shape.w`, `lamp_controls.w`); appended words would sit after the
  shadow block's `#if` (350-369) at different offsets in shadowed and unshadowed files, and every batch would push 96
  more bytes.
- **Not `BatchExtension` (b1):** pushed per batch, and 0.43.0's flow grows it already.
- **The lean files** don't declare slot 3 in phase 1 (2 or 3 uniform buffers, unchanged).

## API

```c
/* RFC 0036: the cel look (since 0.44.0; the ink since 0.45.0). 192 bytes, no pointers, the same on 32 and 64 bits.
 * flags 0 draws today's frame pixel for pixel, as NULL does. Each bit turns on one item; the fields of an item whose
 * bit is clear are ignored (they must still be finite). Unknown bits, a field out of range or reserved not 0 fail the
 * setter with BTBH_GPU_INVALID_ARGUMENT, naming the field. */
typedef struct BTBHGPUSceneCelLook {
    uint32_t flags;                 /* BTBH_GPU_SCENE_CEL_* */
    uint32_t band_count;            /* 2 or 3; 0 means 3 */
    float band_thresholds[2];       /* where each brighter band starts, in N·L times visibility; ascending, 0..1 */
    float band_shades[3];           /* the light each band keeps, dark to lit (1 is today's at full light) */
    float band_softness;            /* the half-width of a band edge in N·L; 0 means 1/32 */
    float normal_detail;            /* 0 the vertex normal, 1 the shading normal (bands and rim) */
    float specular_threshold;       /* 0..1 of the lobe's peak */
    float specular_strength;        /* 0: no specular */
    float shadow_tint[3];           /* the diffuse light's colour in the darkest band (linear) */
    float ambient_gradient;         /* 0 flat (the SH's average), 1 the SH at the band's normal */
    float ambient_reflection;       /* the sky reflection's share, 0..1 */
    uint32_t ao_steps;              /* 1 none (the passes still run), 2..8 levels */
    float rim_color[3];
    float rim_strength;
    float rim_width;                /* where 1 - |N·V| starts the rim, 0..1; 0 means 0.6 */
    float rim_softness;             /* 0 means 0.05 */
    float vibrance;                 /* 0 none */
    float tone_keep_saturation;     /* 0 today's PBR Neutral desaturation, 1 none; ignored off PBR Neutral */
    float tone_shoulder_start;      /* 0 means today's 0.76; up to 0.95; ignored off PBR Neutral */
    uint32_t posterize_levels;      /* 0 off, 2..32 */
    float ink_color[3];            /* display-linear; the renderer divides by the frame's exposure */
    float ink_opacity;
    float ink_thickness;            /* output pixels; 0 means 1.5 */
    float ink_depth_threshold;      /* a relative depth jump; 0 means 0.03 */
    float ink_crease_degrees;       /* 0 means 45; 180 none */
    float ink_fade_start;           /* distance where the ink starts to fade; both 0: no fade */
    float ink_fade_end;
    uint32_t ink_group_stencil;     /* 1..255: the stencil value whose pixels take the group's style */
    float ink_group_color[3];
    float ink_group_opacity;        /* 0: the group draws no ink */
    float ink_group_thickness;      /* output pixels; 0 means ink_thickness */
    float specular_roughness;       /* since 0.45.0 (decision 24): 0 means 0.5; 1 every roughness at full */
    float rim_sun_energy;           /* since 0.45.0 (decision 26): 0 the rim whatever the sun */
    uint32_t reserved[4];           /* 0 */
} BTBHGPUSceneCelLook;

enum {
    BTBH_GPU_SCENE_CEL_BANDS = 1u << 0,
    BTBH_GPU_SCENE_CEL_HARD_SHADOWS = 1u << 1,
    BTBH_GPU_SCENE_CEL_SHADOW_TINT = 1u << 2,
    BTBH_GPU_SCENE_CEL_SPECULAR = 1u << 3,
    BTBH_GPU_SCENE_CEL_AMBIENT = 1u << 4,
    BTBH_GPU_SCENE_CEL_AO_STEPS = 1u << 5,
    BTBH_GPU_SCENE_CEL_RIM = 1u << 6,
    BTBH_GPU_SCENE_CEL_GRADE = 1u << 7,
    BTBH_GPU_SCENE_CEL_INK = 1u << 8,         /* phase 2: refused before 0.45.0 */
    BTBH_GPU_SCENE_CEL_INK_GROUP = 1u << 9    /* phase 2b: needs CEL_INK and a depth-stencil target */
};

/* Copied at the call and kept until the next call; NULL clears it. Applies to every later present_instances,
 * present_instances_with_visibility, present_views, render_to_target and target view of the window. */
BTBHGPUResult btbh_gpu_window_scene_set_cel_look(
    BTBHGPUWindow *window,
    const BTBHGPUSceneCelLook *look,
    BTBHGPUSceneReport *report);

#define BTBH_GPU_SCENE_HAS_CEL_LOOK 1   /* phase 1 */
#define BTBH_GPU_SCENE_HAS_CEL_INK 1    /* phase 2 */
#define BTBH_GPU_SCENE_HAS_CEL_SHADING_OPTIONS 1    /* 0.45.0: decisions 24 to 26 */

/* In the existing enums: */
BTBH_GPU_SCENE_BATCH_NO_CEL = 1u << 7,         /* BTBHGPUSceneGeometryBatch.flags: keeps today's shading */
BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL = 1u << 0,  /* .flags3 (0.45.0, decision 25): the face's band normal */
BTBH_GPU_SCENE_PREWARM_CEL_INK = 1u << 4       /* BTBHGPUScenePost.prewarm_flags: makes the ink's pipelines */
/* As built in phase 1 (decision 19): BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS = 1u << 3, both sets of
   pipelines (the plain files' and the _cel twins'). */
```

- **Why a setter, not Post or Lighting fields:** the history of both is fields in reserved bytes, and neither has the
  room. `BTBHGPUScenePost.flags` bits 0-7 are taken (LEAN_LAMPS is bit 7, `btbh_gpu.h` 2784) and one byte is spare
  (`temporal_reserved[1]`, 2416; `prewarm_flags` and `taau_flags` took the others). `BTBHGPUSceneLighting` keeps its
  3,340 bytes with two spare floats and a byte (`reserved` 2051, `secondary_reserved` 2055,
  `spot_occluder_reserved[1]` 2200), not 48 words. A pointer in either would grow the struct and every mirror (v2's
  Rust, v1's Swift). The cover (`btbh_gpu.h` 5622-5760, `set_cover` at 5747, `BTBH_GPU_SCENE_HAS_COVER` at 5756) and
  the volumes set the pattern: a setter, a struct without pointers, the same scope.
- **Per frame:** a call copies 192 bytes and checks them; calling it every frame is fine, and in phase 1 a change never
  touches a pipeline (as built, turning the shading, the grading or the AO steps on or off switches pipeline sets:
  decision 19). Phase 2's ink pipelines are made at the first inked frame (a small full-screen shader, a hitch well
  under a scene pipeline's, which took 78-123 ms on the phone, RFC 0022) or on a load screen with prewarm bit 4 (bit 3
  went to phase 1's both sets), which v2 should use.
- **The batch bit:** `flags` bit 7 is free (the checks at `scene.c` 7913-7921 accept bits 0-6; the enum ends at bit 6,
  `btbh_gpu.h` 1618). The header's note at 1855 says the next batch flag opens `ssao_reserved[0]` as a third flags
  byte, which passes over it (question B). The bit keeps the batch's shading; the ink, a screen-space pass, still
  outlines it (a host that wants no ink on something can give it a stencil value and a group with opacity 0).
- **Refusals:** INK_GROUP on a frame without a depth-stencil target, or a group stencil of 0, fails the present. The
  tone fields with Reinhard or ACES don't (decision 21): they are ignored, and the frame draws as with them at 0.
- **Lean frames** (`BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS`) ignore the shading items in phases 1 and 2 (documented
  in the header; the cost log has no tag for it); the grading, the AO steps and the ink apply there.

## The ink pass

### Its place in the frame

It runs **once a view at render size**, at the first transparent step, between the scene distance pass (`scene.c`
21852-21905) and the volume apply (21906). In time that is after the opaque draws, the cascades' compose (at the
opaque phase's end, 23110-23260), HBAO (21394), SSAO (21462), SSR (21654) and the distance pass, and before the volumes
and the transparent and refraction draws.

| Upscaler or AA | The ink is drawn | Then |
| --- | --- | --- |
| Native (v2's 1080p High: SMAA, CAS) | at output size | SMAA or FXAA smooth it with the scene |
| FSR 1, Lanczos, linear | at render size, no jitter | upscaled with the frame |
| FSR 3 | at render size, on the jittered scene | resolved into output with the scene; no history of its own |
| The TAAU (phone; linear present) | at render size, jittered | resolved at render size, then scaled |

- **What draws over it:** FX, particles, water, glass and every transparent batch (they keep their look and draw no
  ink); the volumes and the fog veil it with distance; bloom, the grading and the UI come after.
- **Jitter:** the ink is drawn from the same jittered depth as the colour under it, so FSR 3 and the TAAU see it as
  surface detail: it accumulates into an anti-aliased line instead of shimmering. It sits on the near side of each
  edge, on the surface whose motion vectors (FSR 3's velocity target) and boxes (the TAAU's moving bodies) carry it. A
  moving kaiju's ink aliases as much as its body does under the TAAU, no more.
- **SSR** traces before the ink (21654), so reflections show surfaces without ink; phase 2 checks that its history
  does too.

### What it reads

- **The scene distance** (R32F at render size, `production_scene_distance.frag`; the background is 10^6, 24-27), the
  pass soft particles and lit particles use. The ink turns it on where nothing else does. It doesn't sample the depth
  target: SDL's GPU API has no read-only depth attachment, and the group's stencil test needs that target bound.
- **Not the normal target:** it holds the shading normal (normal maps would ink every brick), exists only with the aux
  targets (`btbh_gpu.h` 2290-2329; v2's Low has none), and forcing a target on costs the phone about 3.5 ms each (RFC
  0032: five targets cost 14 ms over one).

### The edge test

- **Depth:** `z = distance / |ray|`, the view depth. `1/z` is affine in screen space on any plane, so its second
  difference along x and y is **zero on every plane at every angle**: floors, walls and tile seams (coplanar tiles)
  draw no ink, and grazing floors don't either, which a first difference would ink.
- **Silhouettes:** `|1/z(-r) + 1/z(+r) - 2/z(0)| * z(0)` against `ink_depth_threshold`. A step from `z` to `z + d`
  gives about `d / z`: a **relative** threshold, the same at any view distance (0.03: a 3 % jump). A 1 cm kit step at
  50 m gives 0.0002, no ink.
- **Creases:** the same second difference over the pixel's angular size is the change in the surface's slope; against
  a threshold from `ink_crease_degrees` (computed on the CPU; exact for a face-on fold, looser at grazing angles).
- **The near side only:** a pixel inks where it is the nearer side of the jump.
- **The one-pixel rule:** along each axis an edge counts only where both sides are at least two render pixels wide.
  The height fade's 4x4 Bayer cuts are one pixel wide along x and y at every amount (RFC 0028), and DISSOLVE's and
  alpha-cut foliage's noise mostly is, so they draw no ink. A real feature one pixel wide (a far pole) loses its ink,
  which it would alias anyway.
- **Thickness:** in output pixels, `r = ink_thickness * render_width / output_width` render pixels. Below one render
  pixel the ink is one pixel at the coverage's opacity (at a 0.5 render, 1.5 px is 0.75 px, at 75 %), which FSR 3
  spreads into about 1.5 output pixels. On the owner's Machine (0.67, decision 6) 1.5 px is 1.0 render pixel.
- **Fade:** opacity times `1 - smoothstep(ink_fade_start, ink_fade_end, distance)`, which also keeps far clutter quiet.
- **Taps:** the centre and two along each side of each axis, at r and 2r: 9 R32F loads, mostly from cache.
- **Blend:** `lerp(scene, ink_color / exposure, opacity)` (source alpha over, RGB only; the scene's alpha is kept, as
  the HBAO resolve keeps it, `scene.c` 3595-3612). A pixel without ink discards. Dividing by the exposure keeps black
  ink black at any exposure; a multiply would let HDR's brightest emission show through (20 times 0.05 is 1).

### Id edges

Not proposed. There is no id target (`model.frag` 400-409: colour, ambient, normal, ambient specular, emission,
velocity). One would be a seventh output: every scene file and target-set pipeline changes, Metal's 32-byte tile
budget is near full, and the phone pays about 3.5 ms for it. Depth and creases find almost every edge an id would;
what they miss is contact without a depth step (a kaiju's feet on the street, a prop against its wall). Phase 4, only
if asked.

### The kaiju's own style (phase 2b)

- **How:** the host's stencil. v2's lit kaiju writes 1 (`scene.rs:3750`). With `CEL_INK_GROUP` and
  `ink_group_stencil` 1 the pass binds the depth-stencil target (load and store, no writes, no depth test) and draws
  twice: stencil NOT_EQUAL 1 with the world's style, EQUAL 1 with the group's thickness, colour and opacity. Where the
  kaiju is in front, its edge pixels are its own and take its style; where a building hides it, the ink is the
  building's.
- **v2's outline:** its four shifted copies draw a glow halo outside the body, in the transparent pass, after the
  ink; the group's ink is a line on the body's own edge pixels. Together they read as a double line. The group costs no
  draws (v2's costs four skinned draws). Question 2 asks which v2 keeps.
- **The x-ray:** the kaiju hidden behind buildings has no ink (its pixels there are the buildings'); v2's x-ray fill
  (alpha 0.65, `scene.rs:1600-1628`) draws over the buildings' ink and its 2.5 px rim stays.

### Pipelines and files

- **One new file:** `production_cel_ink.frag` (164 shader outputs become 165), with the full-screen vertex shaders
  that exist (`production_post.vert`, `production_post_view.vert`).
- **Pipelines:** one colour format and, per device, one depth-stencil format (D24S8, else D32S8, `scene.c`
  6697-6720). Without the group: no depth-stencil, **2** (window and views). With it: NOT_EQUAL and EQUAL, **4 more,
  6** in all. `BTBH_GPU_SCENE_PREWARM_CEL_INK` (prewarm bit 4, after phase 1's CEL_BOTH_VARIANTS at bit 3, decision
  19) makes them on a load screen.

### Rejected: ink after the upscale

At output size the ink would have only render-size, jittered depth to read, so it would flicker by up to a render pixel
each frame; the fixes are an unjittered depth pass or an ink history of its own. It is four times the pixels at 4K
from 1080p, it draws over FX, particles, water and glass, and bloom and fog never see it. Folding it into the HDR
composite, which reads colour and depth already, costs no pass but draws after the transparents, so ink would cross
particles in front of an edge: kept only as a phone option (question 9; decision 9 builds no phone ink).

## Interactions

| With | What happens | Conflict |
| --- | --- | --- |
| The height fade (RFC 0028) | cut pixels are depth holes; the one-pixel rule drops their ink | a look test |
| The x-ray | drawn after the ink, over it (fill 0.65); hidden kaiju parts have no ink | none |
| Soft and lit particles | read the distance, which the ink doesn't write; draw over the ink | none |
| The RC bounce | added after the bands, unbanded (question 5) | none (v2 is additive) |
| Non-additive cascades | the compose's max() with the cascades' smooth light fills dark bands | yes, documented |
| FSR 3's reactive mask | the ink writes none and no velocity; the surface under it keeps its own | none |
| HDR | grading in both classes; ink divided by exposure | the knee must follow |
| Cover | changes the material before the light, so covered ground bands; slot 3 shared | none |
| ICE and SURFACE_RIM | ICE keeps its look; RIM batches band but skip the scene rim | none |
| World detail | material before light, bands apply; glass (5) and lamp lens (6) skip per pixel | none |
| The depth prepass | shading at EQUAL as today; the ink reads the distance pass | none |
| The lean files, the mid tier | ignore the shading items until phase 3 | phase 3 (below) |
| Band edges | no derivatives after the discard: the softness is the host's | far bands alias |
| DISSOLVE, SHATTER, cut-offs | holes as the fade's; mostly dropped by the one-pixel rule | a look test |

- **Non-additive cascades:** the scene's light and the cascades' meet in the compose's max(), so where the cascades'
  smooth light is brighter than a dark band it fills the band in. v2 is additive; a host with non-additive cascades
  gets a softer look, documented.
- **The lean lamp twins** (`BTBH_LEAN_LIGHTS_EARLY`) evaluate the sun unshadowed early (`model.frag` 3557-3598) and
  apply its visibility later, so a band can't include the shadow there without reordering them (phase 3).
- **The HDR knee** is a CPU constant today; with `tone_shoulder_start` it becomes the frame's (item 7).

## Identity

With NULL, `flags` 0 or the setter never called: bit 11 is never set, slot 3 is pushed but its cel words never read,
the grading's float4 is zero, no ink pass is recorded and the distance pass runs only where it does today. The shader
bytes change for 24 scene outputs, 6 post outputs and 2 resolves; the pixels must not. The smoke compares the frame
hashes with the look off against the previous release's on every scene file the frame bench reaches (NVIDIA on this
desktop, RADV and Metal in the release gate). Where a hash moves, the off path takes `btbh_unfused_product` or
`btbh_pass` as RFC 0032 did.

**As built (decision 19):** every existing output keeps its bytes (the 24 scene outputs, the six post outputs and the
two resolves among them), and 32 `_cel` twins carry the look (decision 20).

## Cost

All estimates. Bases: RFC 0017's 430 GB/s effective on this desktop's RTX 3070 Ti; the distance pass measured
(0.27.1's CHANGELOG): +0.044 ms at 2560 x 1440, +0.085 ms at 3840 x 2160, +0.015 ms at 960 x 600, so about 0.025-0.03
ms at 1080p; v2's main pass at 1080p render, 1.85-1.92 ms (its Machine replica on the 3070 Ti,
`beat-the-bullet-hell.md:542-574`).

**The ink at 1080p render on the 3070 Ti:** 9 R32F taps (about 4 B a pixel from memory, the rest from cache), and at
ink pixels (10-25 %) an RGBA16F read and write (16 B), so 6-8 B a pixel, 12-17 MB, 0.03-0.04 ms at 430 GB/s; with
the pass's own overhead and margin, **0.04-0.1 ms**. The group adds the depth-stencil load and store, 0.01-0.03 ms.
The ALU (about 100 a pixel) is under 0.01 ms.

**Phase 1:** the main pass's ALU grows a little on cel pixels (two smoothsteps a light, a rim) and shrinks a little
(no Disney terms, no GGX, no L2 SH with flat ambient): **0 to +3 %** of the main pass. Off: a scalar test a fragment,
about 0.

**Measured (0.44.0, decisions 19 and 20):** the look off costs nothing (the frame draws 0.43.0's shaders; as uniform
branches it cost +0.0177 ms per 1080p screen of lit surface); the starting set costs about +0.04 ms per 1080p screen of
lit surface on the 3070 Ti (+0.011 at 960 x 600), about 2 % of v2's main pass a screen, inside the estimate; with the
HBAO the stepped resolve saves about 0.005 ms a frame at 1080p (decision 22; 0.017 with the first build's levels).

### The Steam Machine (the owner's settings: 1920 x 1080 from a 0.67 render, 1286 x 724, FSR 3)

The owner's save on the Machine (decision 6): `gfx_base high`, 1920 x 1080 borderless, `gfx_scale 0.67`, FSR 3 as
upscaler and AA, HBAO High, the cascades High, full reflections, High shadows, a 144 fps cap, no vsync
(`beat-the-bullet-hell.md`'s 0.5 is out of date). No GPU figure for it is in v2's docs, and nothing is timed there
per pass. The factor assumed here is **2-2.5 times the 3070 Ti's milliseconds**, from Valve's announced GPU (a
semi-custom RDNA 3, 28 CUs at up to 2.45 GHz, 8 GB GDDR6; not in either repo, unverified on either side) and RFC
0017's "the PC's milliseconds times the bandwidth ratio". v2 times the 0.44.0 candidate on the Machine with its GPU
cost log at these settings and sends the per-pass numbers (decision 13).

The render is 0.45 times 1080p's pixels; the pixel costs below are the 1080p ones scaled by that, the fixed costs of a
pass kept.

| Item | 3070 Ti, 1286 x 724 render (ms) | The Machine (ms) |
| --- | ---: | ---: |
| Phase 1 shading (0 to 3 % of the main pass, about 0.45 of 1.85-1.92) | 0 to 0.03 | 0 to 0.07 |
| Grading, AO steps | under 0.01 | under 0.02 |
| The ink | 0.02-0.05 | 0.05-0.12 |
| The distance pass (where v2's lit smoke doesn't run it already) | 0.015-0.02 | 0.03-0.05 |
| The kaiju group | 0.005-0.015 | 0.01-0.04 |
| **All, ink on** | **0.04-0.12** | **0.1-0.3** |
| The ink at 1080p output instead (rejected) | 0.04-0.1 | 0.1-0.25 |

### A 1080p desktop (v2's High at 1080p: native, SMAA, CAS, HBAO, SSR; 3.57 ms a frame on the 3070 Ti)

| Item | 3070 Ti (ms) | A card with half its bandwidth, 1.5-2 times (ms) |
| --- | ---: | ---: |
| Phase 1 shading and grading | 0 to 0.07 | 0 to 0.14 |
| The ink, the distance pass, the group | 0.08-0.16 | 0.12-0.32 |
| **All** | **0.08-0.23 (2-6 % of the frame)** | **0.12-0.45** |

v2's Medium (0.67 with FSR 3, 1286 x 724) pays about 0.45 times the ink's and the shading's pixel costs.

### The phone (Xiaomi 12X, Adreno 650; lean files; every preset at 50 %, 1200 x 540)

Frames: Low 53-59 ms, Medium 69-85, High 100-127 (`mobile.md:323-328`).

| Item | Estimate (ms) | Basis |
| --- | ---: | --- |
| Phase 1 shading | 0 | the lean files ignore it |
| Grading, AO steps (High's HBAO) | under 0.1 | a few ALU in passes that run |
| The ink, its own pass | 0.5-1 | RFC 0022's estimate: 1-2 ms for two full-screen passes' load and store |
| The group's depth-stencil load and store | 0.2-0.4 | a third of a full-screen pass |
| The distance pass, if not running | 0.3-0.5 | one full-screen R32F pass |
| **Ink on, without the group** | **0.8-1.5 (1.5-3 % of Low)** | the ink and the distance pass |
| **Ink on, with the group** | **1.0-1.9** | the three |
| The ink at output size (rejected) | 2-4 | four times the pixels |
| The ink folded into the HDR composite | 0.2-0.5 | taps in a pass that runs, but over the transparents |
| Phase 3 bands in the lean files, at 20 registers or fewer | 0-0.5 | 6 waves kept (RFC 0033) |
| Phase 3, if a file crosses 21 registers | +5-6.5 | 4 waves: RFC 0033 measured this on the lamp twins |

The phone's deciding number is the register count of the lean files with the bands (phase 3), not the ink.

## Tests and benches

- **Identity** (above): look off, NULL, flags 0; and a cel frame whose every draw has NO_CEL equals the look off.
- **Each item:** a lit sphere under the sun shows at most `band_count` light levels (plus the soft edges); the hard
  highlight is one disc; `specular_strength` 0 draws no highlight; `ao_steps` 1 draws as the occlusion off (the
  passes still run); posterize gives at most n values a channel; vibrance leaves grey grey.
- **Exclusions to the byte:** water, pixel water, glints, ice, particles, FX cards, refraction, unlit and transparent
  batches, NO_CEL batches, emission, glass and lamp lenses draw as with the look off.
- **The ink:** a tiled floor at a grazing angle draws none; a box draws its silhouette and creases; the height fade's
  dither at every amount draws none; the group takes its style on stencil 1 only; with FSR 3 and the TAAU on a still
  camera, the resolved ink's change frame to frame stays under a bound.
- **Refusals:** unknown bits, out-of-range fields, reserved, INK before phase 2, the group without a depth-stencil
  target. The tone fields with Reinhard and ACES draw as with them at 0 (decision 21).
- **Benches:** the frame bench's `+cel` and `+cel-ink` at 4K High, the Deck preset and 1080p native, interleaved
  rounds under the machine's perf lock; v2's `tools/gpu_cost.py` on this desktop, the Machine (by eye and its frame
  time) and the phone.

## Phases and versions

1. **Phase 1a, the grading (0.44.0, decision 17).** The struct, the setter (only CEL_GRADE and
   CEL_AO_STEPS accepted), the post tail's float4, the HDR knee, the two resolves. It touches no scene file, so it
   doesn't collide with 0.43.0's water flow. **About 1-1.5 days.** Landing it beside the flow would give v2 a look test
   early, but would split the struct's first release from its main use; the recommendation is to keep 0.43.0 to the
   flow and land 1a with 1b.
2. **Phase 1b, the shading (0.44.0).** Bands, specular, shadows, ambient, rim, NO_CEL, bit 11, slot 3; the identity
   smoke on the 24 scene outputs. On top of 0.43.0's `model.frag`. **About 2.5-3.5 days** (with 1a, 3-5).
3. **Phase 2, the ink (0.45.0).** The pass, the new file, 2 pipelines, prewarm bit 4, the distance pass forced, the
   one-pixel rule, the stability test. **About 4-6 days.** **Phase 2b, the kaiju group:** the stencil draws, 4
   pipelines. **About 1-2 days.**
4. **Phase 3, the lean phone version (only when the owner asks for it after a desktop play-test, decision 9).** Bands,
   specular, rim and ambient in the 16 lean files under the uniform branch, with Qualcomm's compiler's register count
   checked on every file (RFC 0033's tool); lean cel twins where a file would cross 20 registers; the lamp twins' early
   sun reordered. **About 3-5 days and phone rounds.**
5. **Phase 4, only if asked:** an id target for contact edges.

## Not in this RFC

- An id target (phase 4 if asked); ink on transparents, particles, water or the UI.
- Per-material look parameters (bands per batch): the look is scene-level, with one opt-out bit.
- Hatching, halftone or paper textures; an inverted-hull outline (that is v2's kind of outline).
- A separate look per view in split screen (question 10).
- The lean files' shading (phase 3's own round).

## Questions

### For v2

Each has a default; phase 1 would be built with it.

1. **Spot and lamps:** band their N·L with the sun's thresholds, and let their specular follow CEL_SPECULAR?
   Default: yes, both.
2. **The kaiju's outline:** keep the four-copy halo, use the ink group, or both (a double line)? Default: the group for
   the cel line; the halo stays as the option and the frenzy's glow.
3. **"Above kaiju" with ink:** the one-pixel rule drops the dither's ink; is what remains at the fade's edge
   acceptable, or should the look go with the x-ray only? Default: both allowed; a look test decides.
4. **Ink colour:** a lerp to a colour (default), or a multiply that tints?
5. **The RC bounce:** unbanded after the bands (default), or banded?
6. **The Machine's render scale:** 0.5 (`beat-the-bullet-hell.md:519-520`) or 0.67 (`graphics.rs:733-735`)? It sets
   the ink's render-pixel width and the cost.
7. **Posterize in HDR:** the SDR part only (default), or the lifted highlights too?
8. **Starting values:** proposed 3 bands at 0.2 and 0.55, shades 0.35, 0.7, 1.0, softness 1/32, normal detail 0.3;
   specular threshold 0.5, strength 0.6; flat ambient (gradient 0.25), reflection 0.2; AO 3 steps; rim width 0.6,
   strength 0.4; vibrance 0.2, keep saturation 1, shoulder 0.85; ink 1.5 px, black, opacity 0.9, threshold 0.03,
   creases 45 degrees, fade 120-220 units. Or v2's own target?
9. **The phone:** ink at all (0.8-1.5 ms of a 53-59 ms Low frame), and phase 3? Default: ink allowed, phase 3 when
   the phone asks.
10. **Split screen:** one look for both views (default), or one per view?
11. **The rim:** a light on the albedo (default), or self-lit like SURFACE_RIM?
12. **AO off:** `ao_steps` 1 keeps the AO passes running for nothing; turn HBAO off where the look wants none.
    Default: as documented.

### For the owner

- **A. The branch:** uniform branches in the 24 full, cascades and cover outputs, guarded by the identity smoke and
  unfused products, rather than twins. Default: branches.
- **B. The batch bit:** `flags` bit 7 (free), or `ssao_reserved[0]` as a third flags byte as the header's note at
  1855 says? Default: `flags` bit 7, and the note corrected.
- **C. The ink's place:** render size, before the transparents. Default: as proposed.
- **D. Versions:** nothing in 0.43.0 (or 1a beside it), phase 1 in 0.44.0, the ink in 0.45.0. Default: as proposed.
- **E. The tone options for PBR Neutral only.** Default: yes.

## Decisions

Recorded 2026-12-09. Decisions 1 to 12 are v2's answers to its questions (its coordinator, for n205-cel-look); A to E
are the owner's questions, decided by v2's coordinator for the owner, who leaves technical calls to it.

1. **Spot and lamps:** banded with the sun's thresholds, and their specular follows CEL_SPECULAR, so the wet-lamp night
   reads as the day does.
2. **The kaiju's outline:** with the look on, the ink group draws the cel line and v2 drops its four-copy halo line
   (no double line). The halo stays as the option with the look off, and as the frenzy's glow.
3. **"Above kaiju" with ink:** both allowed. Above kaiju becomes v2's default for Behind buildings (n204), so phase
   2's look test must pass on it; if stray ink at the fade's edge is visible, the renderer says so and v2 picks.
4. **Ink colour:** a lerp to a colour. v2 sets a dark navy, not pure black, and tunes it from the captures.
5. **The cascades' bounce:** unbanded, added after the bands. The owner's Machine runs the cascades on High.
6. **The Machine's render scale:** 0.67 at 1920 x 1080 output with FSR 3 (the owner's save; "The Steam Machine"
   above). The 0.5 in `beat-the-bullet-hell.md` is out of date.
7. **Posterize in HDR:** the SDR part only.
8. **Starting values:** question 8's proposal is the built-in set. v2 tunes it in n205's "Cel look" experiment and
   sends its own set back if it differs.
9. **The phone:** no ink for now (phone Low is 53-59 ms and GPU-bound). The lean files ignore phase 1; phase 3 waits
   until the owner asks for it after a desktop play-test. The ink folded into the HDR composite isn't built.
10. **Split screen:** one look for both views.
11. **The rim:** a light on the albedo, not self-lit.
12. **AO off:** v2 turns the HBAO off itself where the look wants none; `ao_steps` 1 is not used to mean off.
13. **The Machine's GPU:** unverified on both sides. v2 times the 0.44.0 candidate on the Machine with its GPU cost
    log at decision 6's settings and sends the per-pass numbers.
14. **A, the branch:** uniform branches in the 24 full, cascades and cover outputs, guarded by the identity smoke and
    unfused products; no twins.
15. **B, the batch bit:** `BTBH_GPU_SCENE_BATCH_NO_CEL` is `flags` bit 7; phase 1b corrects the header's note at 1855
    (it sends the next batch flag to `ssao_reserved[0]`, overlooking `flags` bit 7).
16. **C, the ink's place:** render size, before the transparents.
17. **D, versions:** nothing in 0.43.0 (the water flow, RFC 0035); phase 1 (1a and 1b) in 0.44.0; the ink and the
    kaiju group (2 and 2b) in 0.45.0.
18. **E, the tone options:** for PBR Neutral only; refused with Reinhard and ACES. (Amended by decision 21: ignored,
    not refused.)
19. **The twins (0.44.0, 2026-12-10; supersedes decision 14, and the branches the grading and the AO steps were designed
    as).** v2's coordinator kept the branches only if the look-off frame stayed within about ±0.005 ms per 1080p screen
    of lit surface of 0.43.0's, and asked for compile-time twins otherwise, with the 170 existing outputs byte for byte.
    Measured on this desktop's RTX 3070 Ti with the cel smoke's bench (`BTBH_SMOKE_BENCH=cel`: eight coplanar
    screen-filling lit layers at LESS_EQUAL under the sun's soft shadow, PBR Neutral, the fastest of ten interleaved
    turns of 20 frames, the frame's difference over the layers; the build against 0.43.0's compiled shaders in a second
    window of the same library, and against its own shaders there as the control; pairs of runs interleaved under the
    machine's perf lock, no `v2-game.exe` before or after): with the shading as uniform branches in the 24 scene files,
    the look-off frame cost +0.0177 ms per 1080p screen against 0.43.0's shaders (six pairs, +0.0146 to +0.0188; three
    earlier single runs +0.0096 to +0.0229) where the control read +0.0017 (-0.0094 to +0.0056), and +0.0046 at 960 x
    600 against -0.0012: over the threshold. With those files twinned, the branches left in the post tail and the
    resolves read, a frame of one layer, baseline minus control per pair: the post tail alone +0.0024 ms at 1080p (eight
    pairs, sd 0.0022, seven of them above 0; 960 x 600 +0.0001); with the SSAO's resolve +0.0022 at 960 x 600 (six
    pairs, sd 0.0008; about +0.008 at 1080p by its pixels, where the SSAO's runs scatter by 0.03); with the HBAO's
    +0.0054 at 1080p (eight pairs, sd 0.0048), though the same bench reads +0.0062 (sd 0.0058) with every shader
    0.43.0's, and +0.0006 at 960 x 600. Small, and under the bench's resolution at 1080p with the HBAO, but above 0
    where it resolves, and the brief asked for the 170 outputs byte for byte with the twins. So the look lives in 32
    `_cel` twins (`BTBH_CEL 1` over the file each twins): the 24 full scene files' (`production_model.frag`, its
    `_2d_shadows`, `_unshadowed`, `_rc_` and `_cover_` siblings and the `_fade` forms of all twelve, which are
    `_cel_fade`; not the `_flow` twins, not the lean files), the post tail's six (`production_post`, `_lut`,
    `_tilt_shift` and their `_hdr` forms, `_cel` and `_hdr_cel`) and the two occlusion resolves'. A frame whose look has
    a shading item draws every batch a full file would draw with its twin (bit 11 still picks the cel draws there; the
    others take the twin's unchanged path, which the smoke holds to the plain file's bytes); one that grades (a grading
    word not 0) draws its LUT, tilt-shift and output passes with the post twins; one with `AO_STEPS` its resolve with
    the resolve's twin; every other frame draws with the files they twin, 0.43.0's to the byte. With the 32 twins the
    513 outputs 0.43.0 compiled are its own to the byte, and the look-off frame measured -0.0004 ms per 1080p screen
    beyond the control (six pairs, sd 0.0059; 960 x 600 -0.0001): nothing. The toggle is no longer free: turning the
    shading, the grading or the AO steps on or off moves the frame to the other set of pipelines, which its first frame
    makes unless a prewarm did; `BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS` (`prewarm_flags` bit 3) makes both, so phase
    2's ink takes prewarm bit 4.
20. **Phase 1 as built (0.44.0, 2026-12-10).** As designed, with decision 19's twins and these notes:
    - **The look on:** the starting set (bands, specular, ambient, AO steps, rim, grade) costs about +0.04 ms per 1080p
      screen of lit surface over the look off on the 3070 Ti (+0.0433 in twelve runs of the final build, +0.0394 to
      +0.0463; +0.0374 to +0.0381 in an earlier session; 960 x 600 +0.0106), about 2 % of v2's 1080p main pass
      (1.85-1.92 ms) a screen, inside the estimate's 0 to +3 %. With the HBAO the stepped resolve discards more pixels,
      so a one-layer frame is about 0.017 ms faster with the look on at 1080p (eight pairs; 0.009 at 960 x 600).
    - **Identity:** 609 compiled outputs: 0.43.0's 513 (`release/0.43.0` at `831438465`) byte for byte, and the 32
      twins' 96. The eleven identity smokes (scene flags, font, target, lift, prewarm, runs, RC tops, world detail, lit
      particle, SDF terrain, mesh queue) drew their 421 pictures in each of four modes (plain,
      `BTBH_GPU_SCENE_RUNS=verify`, runs off, views), 1684 in all, pixel for pixel as 0.43.0's library and shaders drew
      them.
    - **AO_STEPS is a shading bit:** the scene files step the material's occlusion (the ORM's and the specular
      occlusion's), so a look with any of BANDS, HARD_SHADOWS, SHADOW_TINT, SPECULAR, AMBIENT, AO_STEPS or RIM sets bit
      11 and takes the scene twins. A cel draw runs the lit path's tail in the look's terms (`btbh_cel_shade`); an item
      whose bit is clear takes today's formula there, in that path's order: the same light, not necessarily the same
      bytes.
    - **Lean frames:** the shading items are ignored (the lean files are 0.43.0's and a lean frame never takes a scene
      twin, decision 9); GRADE and AO_STEPS apply, with the post tail's and the resolves' twins.
    - **The posterize** quantises the display value (the largest channel; the others keep their ratio to it), so the
      test is "the largest channel at one of n levels", not "n values a channel"; a value from 1 up (an HDR file's
      blended highlight) stays as it is. (Decision 22 floors the darkest level at 1/n.) With `ao_steps` 1 the frame
      equals the same look's with the occlusion off, byte for byte, under HBAO and SSAO (decision 12's "not off" is
      about the passes' cost).
    - **The flags byte is full:** bit 7 was the last unknown bit; the four smokes that sent it as one (scene flags,
      scene target, lit particle, prewarm) take it as NO_CEL under `BTBH_GPU_SCENE_HAS_CEL_LOOK`.
21. **The tone fields off PBR Neutral (0.44.0, 2026-12-10; amends decision 18's "refused").** With Reinhard or ACES
    `tone_keep_saturation` and `tone_shoulder_start` are ignored, not refused: the frame draws as with them at 0
    (their grading words are packed as 0, and GRADE with only the tone fields set draws the plain post files there).
    The review found that the starting set (whose tone fields are 1 and 0.85) failed every Reinhard or ACES present,
    and v2 tunes the look with sliders: a field that does nothing off PBR Neutral shouldn't fail every present. A
    value out of its range or not finite is still refused by the setter, whatever the tone mapper.
22. **The review's fixes (0.44.0, 2026-12-10).** An independent review of the branch found these; the coordinator
    decided each:
    - **The sun's energy at 0 (B1):** the band position, which SHADOW_TINT follows, was 0 when the sun's energy was 0,
      so the tint popped onto every surface at the end of a day-to-night fade. With SHADOW_TINT the sun's is now
      computed before its energy test (the cost bullet below), from its direction and shadow (which don't depend on its
      energy), so the tint stays where the sun's shadow and the back faces put it and the fade is continuous (the smoke
      ramps the energy to 0 and finds no step over a level). A host fades the tint out by moving `shadow_tint` toward 1.
    - **Thresholds at 0 or 1 (R1):** an edge is `smoothstep(max(t - w, 0), min(t + w, 1), x)`, kept inside 0..1 (the
      bands, the highlight and the rim), so a threshold within `band_softness` of 0 or 1 puts x = 0 wholly in the
      darker side and x = 1 in the lighter: the edge narrows instead of leaving the ends half-way. Not refused: v2
      tunes these with sliders.
    - **The levels (N4):** the AO steps and the posterize take the nearest of n levels 1/n .. 1, the darkest
      floored at the first step: (0, 1.5/n) reads 1/n, ... [(n - 0.5)/n, 1] reads 1, and only 0 reads 0
      (`max(floor(v n + 0.5), 1) / n`; 0.44.0's first build took `floor(v n) / (n - 1)`, which sent the darkest bin to
      black). The nearest level keeps the frame's mean (the bins' tops, the other way to keep the darkest bin off
      black, would raise every pixel by half a step on average) and meets 1 continuously at the top; only the first
      bin is raised, to 1/n. `ao_steps` 1 still reads 1 everywhere.
    - **The setter** refuses on `btbh_cel_check`'s result, not on its message (N1); a missing view-resolve twin names
      the shaders to build ("build the shaders from 0.44.0 or later", N2). A prewarm that makes the twins also makes
      ones the frame may not draw (N3): harmless, left as it is.
    - **Other GPUs (R2):** the byte identity was measured on the 3070 Ti (Vulkan); `tools/check.sh` runs
      `btbh_gpu_scene_cel_look_smoke` with the other GPU tests, so v2's release gate on the Mac (Metal) runs it there.
    - **Coverage (R3):** the smoke draws the look through the LUT's and tilt-shift's twins (the vibrance applied once,
      grey kept, the posterize's levels), the HDR post twin (the posterize before the highlight lift), a depth
      prepass (the prepassed and EQUAL twins) and two views (the views' resolve twins).
    - **The cost, measured again** (the 3070 Ti, as in decision 20; no `v2-game.exe` before or after): the look on
      costs +0.0385 ms per 1080p screen of lit surface (twelve runs, +0.0337 to +0.0422; 960 x 600 +0.0116, the
      median of twelve), as before. B1's first form, every light's band before its energy test, cost +0.0574 (twelve
      runs, +0.0527 to +0.0606): the fill, off in the bench and in v2's scenes, paid for a band nobody reads. So only
      the sun keeps its position at energy 0, and only with SHADOW_TINT; the other lights return at energy 0 as
      before. With the HBAO a one-layer frame is about 0.005 ms faster with the look on at 1080p (eight runs, 0.003
      to 0.009; 0.0065 at 960 x 600), not 0.017: the nearest level reads 1 (and the resolve discards the pixel) only
      from (n - 0.5)/n up, where the first build's floor did from (n - 1)/n.
23. **The twins' cold prewarm (0.45.0, 2026-12-10; amends decision 19 and 22's N3).** v2 measured its prewarm on
    desktop High with the driver's cache emptied: 9.7 s with the look off (one set), 17.2 s with the look on and both
    sets (`BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS`, its policy while the look is on), 62-125 ms warm; each twin's
    pipeline 0.9-3.2 s. The coordinator asked for the cheapest cut of that +7.5 s that keeps the frame and the bytes.
    - **The time is the driver's.** The SPIR-V is compiled at build time (a shader loads in about 0.5 ms), and no
      VkPipelineCache plays on the desktop: SDL 3.4 makes its pipelines without one, and the renderer's own cache
      needs a named file and the patched SDL (v2 names one on Android only). The driver compiles each new pair of
      vertex and fragment shader for 0.6-3 s, and again for another colour-target layout (the opaque MRT, the
      transparent single target) or depth writes off (the prepassed batches), from a fraction of that to nearly as
      long; culling, the stencil and the depth test cost nothing.
    - **Where 0.44.0's went:** the cel set made a twin for every batch a full file draws, those the look leaves alone
      included (see-through batches, ICE's cover file, unlit and excluded surfaces): 36 twin pipelines on the bench's
      hills, where the look draws with 17.
    - **The cut: a twin only where a draw takes the look** (`btbh_gpu_scene_batch_cel_twin`: `btbh_gpu_scene_batch_cel`
      in the batch's own pass). Every other batch keeps its full file, which draws it as the twin's plain path does,
      byte for byte (the cel smoke's exclusions and NO_CEL checks); in frames and prewarms alike, so a prewarm makes no
      twin a frame won't draw (22's N3; the cel smoke's twins check fails under 0.44.0's routing). No shader changes:
      the 609 compiled outputs are 0.44.0's, and so are the frames' pixels (the cel smoke's 27 pictures). The frames
      are no slower: the look's own draws keep 0.44.0's pipelines, and a batch the look leaves alone draws faster with
      its own file than with the twin's plain path. The cel smoke's bench (`BTBH_CEL_BENCH_NO_CEL`: eight
      screen-filling lit layers at 1920x1080, the look on against off in each run; six interleaved pairs of 0.44.0's
      routing and this one, the same shaders) read the look-on frame at -0.018 ms with every layer taking the look
      (the same pipelines: noise, -0.031 to +0.018), -0.096 with every other layer NO_CEL (two pipelines alternating
      where 0.44.0 bound one) and -0.109 with every layer NO_CEL, which now draws as the look off does where 0.44.0's
      twins cost +0.114 (0.014 ms per screen).
    - **Measured** with the pipeline cache smoke's bench (`BTBH_CACHE_SMOKE_MODE=bench`, `BTBH_CACHE_BENCH`: Round 10's
      v2-like scene, v2's 24 kinds static, skinned and lifted, at desktop High: the full files, the sun's shadow with
      the kaiju spot, the HBAO, SMAA, `PREPASS_BOTH_VARIANTS`; `look` the starting set before the prewarm), on hills
      and on flat ground (no lifted batch), the RTX 3070 Ti; a fresh process a run, cold with
      `__GL_SHADER_DISK_CACHE_PATH` at a new empty folder (NVIDIA's Vulkan driver on Windows ignores
      `__GL_SHADER_DISK_CACHE=0`; the user's cache untouched), warm with the same folder again; 0.44.0's library
      against this one, four interleaved rounds under the machine's perf lock with no build, test or game running.
      Medians, cold, and in brackets over the same round's look off with one set (warm, 33-96 ms in every case):

      | Prewarm | Hills 0.44.0 | Hills 0.45.0 | Flat 0.44.0 | Flat 0.45.0 |
      |---|---|---|---|---|
      | Look off, one set | 5.28 s | the same | 3.30 s | the same |
      | Look on, both sets (v2's policy) | 11.66 s (+6.33) | 8.85 s (+3.53) | 7.92 s (+4.24) | 7.25 s (+3.26) |
      | Look off, both sets | 12.32 s (+6.99) | 9.23 s (+4.09) | 9.58 s (+5.58) | 7.08 s (+3.08) |
      | Look on, the twins' set only | 6.84 s (+1.57) | 7.54 s (+2.26) | 4.49 s (+1.19) | 5.39 s (+1.68) |

      On hills both sets are 124 pipelines before (36 twins) and 105 after (17); the twins' own creation 6.17 s
      before and 3.70 after (flat 4.26, 2.98). One set with the look off is 88 pipelines. The last row is
      slower: a batch that now keeps its file adds that file's first compile where 0.44.0 added a cheaper layout of a
      twin it compiled anyway. v2 doesn't prewarm that way (one set with the look off, both with it on).
    - **What is left:** on hills the look draws four (vertex shader, twin, depth writes) the driver compiles in about
      a second each. In one run (the second round's, whose twins took 4.05 s in all; the four rounds' median above is
      3.70 s, 3.13-4.05) the static batches' took 1.02 s, the prepassed ones' 0.97, the skinned 0.98 and the lifted
      0.90, 3.87 s of the 4.05; the rest of the set is under 90 ms a pipeline.
    - **Not taken: twins without the plain path.** With the cut every lit draw of a twin takes the look, so the
      plain lit path behind bit 11 is dead in the twins. Without it the `_2d_shadows` twin's SPIR-V is 304 KB (384 KB
      with it, its file's 290) and its four heavy compiles take 0.6-0.7 s: in a second session the hills' prewarm with
      the look on and both sets took +1.99 s over the look off's 4.00 s against +2.61 with the plain path (flat
      +1.54 against +2.05; the twins' creation 2.06 s against 2.74), and in a first 8.50 s against 0.44.0's 12.83
      (+2.98 against +7.39), with the last row no slower. But it draws the look slower: the cel smoke's bench (those
      twins against 0.44.0's in a second window, 12 interleaved pairs, run twice) read +0.0037 and +0.0043 ms
      per 1080p screen of lit surface beyond its same-shader control (+0.0021 and +0.0014 at 960 x 600), about a
      tenth of the look's +0.04. A cost paid every frame the look is on outweighs a cold compile paid once per driver
      or renderer update, so the twins keep the plain path. (The absolute times differ by up to 30 % between
      sessions with the machine's state, so each comparison is within one session, its variants interleaved.)
    - **Other ways, not taken:** a specialisation constant (SDL's GPU API has none, and a driver compiles each value as
      its own pipeline); the branch in the full files (decision 19's look-off cost); sharing the post tail's and the
      resolves' twins (0.1 s in all). Making the pipelines on several threads might hide most of what is left, and of
      the files' own 5.3 s, but SDL's pipeline creation isn't documented as thread-safe: not tried.
    - **For v2:** expect about +4 s instead of +7.5 on its stages with the look on (the bench's hills kept 56 % of
      the twins' cost), paid once after a driver or renderer update: the driver keeps the pipelines in its own disk
      cache, and the plain files are 0.43.0's bytes, so they are usually warm already. Keep
      `BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS` for loads with the look on (turning it off then makes nothing); with
      the look off, prewarm without it (as v2 does) and make the twins when the player turns the look on (a prewarm
      then, or that first frame).
24. **The highlight's roughness and the wet sheen (0.45.0, 2026-12-10; amends item 2).** v2's first note on the look:
    SPECULAR's hard highlight let the material's roughness size its disc but not its light, so rough paving under a
    low sun lit up in slabs at full strength; and with SPECULAR at strength 0 (no highlight) the wet night lost its
    streets' sheen, which the GGX lobe drew at the wet roughness. v2 kept SPECULAR off for both and said yes to both
    fixes.
    - **The roughness scale:** every light's highlight (the sun's, the fill's, the spot's and the lamps') is multiplied
      by `min(1, (specular_roughness / roughness)^4)`, the GGX lobe's peak (`1 / a^2`, `a = roughness^2`) over the
      knee's. Up to `specular_roughness` the highlight is 0.44.0's; above it, it fades as the lobe's peak does: at 0.8
      to 0.15 of it, the snow cover's 0.85 to 0.12, 1 to 0.06. `specular_roughness` is a new field of the look, 0..1;
      0 means 0.5, and 1 gives 0.44.0's highlight at every roughness (the scale is then 1 everywhere). The 1 is a
      compare (`a^2` at most the word `specular_roughness^4`, packed squared twice as the shader squares `a`), not the
      divide's result, which Metal's fast math or Vulkan's 2.5 ulp may leave a hair under 1: up to the knee the pixels
      are 0.44.0's on every GPU, not only where the divide is exact. The word is clamped to 1 (without SPECULAR the
      field isn't range-checked; a huge value packed `+inf` in the branch's first cut, `7f06c85cc`).
    - **A default, not a 0-means-off option:** the knee is on at 0.5 with the field at 0, and the starting set
      (`btbh_gpu_scene_cel_look_defaults`) writes 0.5. v2 agreed to the change, leaves SPECULAR off in its looks
      today (so none of its frames moves), and the unscaled highlight was the defect, not a style; a host that wants
      0.44.0's sets 1. Up to roughness 0.5 the pixels are 0.44.0's exactly (the scale is 1; 0.5^4 is exact): 26 of the
      cel smoke's 27 pictures are 0.44.0's to the byte, and the 27th, the cover file's street, is darker only where
      its snow (roughness 0.85) shows the highlight (13,456 of 25,600 pixels, by up to 26 levels).
    - **The wet sheen:** where the surface detail wets a surface (GROUND's and PAVING's level faces and puddles,
      FACADE's and FACADE_WEATHER's walls, with `BTBHGPUSceneLighting.surface_wetness`), the highlight moves toward
      the GGX lobe at the wet roughness, 0.44.0's own, by the wet share (the weight the wetness gives its roughness:
      `lerp(hard, ggx, wet)`). A wet street keeps its sheen at any `specular_strength`, 0 included, and a wet pixel at
      strength 4 shows the hard disc inside the sheen (the cel smoke's sheen pictures). A dry pixel's share is 0 and
      its highlight unchanged; a frame without wetness skips the branch.
    - **Under a cover** (RFC 0020) the share is the cover's, as the roughness is: `lerp(wet, puddles, c)`, `c` the
      cover's share. The street's wetness goes under the cover with its roughness, so a snow over a wet street draws
      the dry street's snow (the branch's first cut, `7f06c85cc`, kept the share and showed the puddles' pattern as a
      soft GGX sheen through the snow, by up to 8 levels at strength 0 in the cel smoke). MUD's own puddles (roughness
      0.12, half their share dry, all of it with the streets wet) are wet: their sheen stays at any strength, dry
      weather too. The two shares add up to the wet roughnesses' weight in the blend.
    - **Cost** (the cel smoke's bench, `BTBH_SMOKE_BENCH=cel` with `BTBH_CEL_BASELINE_SHADER_DIR` at `4b235fc3c`'s
      shaders: eight screen-filling lit layers at 1920 x 1080 with the sun's soft shadow, the look drawn by this build's
      twins and by `4b235fc3c`'s in one process; 12 interleaved runs of each case under the machine's perf lock, no
      `v2-game.exe` before or after, the RTX 3070 Ti; medians per 1080p screen of lit surface, beside a control of this
      build's twins in both windows at -0.0016, -0.0040 to +0.0016). The starting set, dry, +0.0047 ms (+0.0022 to
      +0.0083; the look itself costs +0.051): about +0.006 over the control, the knee (a divide and a compare a
      light) and the larger SPECULAR branch; the wet branch itself is free where nothing is wet (against the same twins
      without it the dry frames read within the control's noise). Wet (`surface_wetness` 1 on GROUND, every pixel),
      +0.0129 (+0.0077 to +0.0179): about +0.014, the GGX lobe drawn beside the hard highlight. Without SPECULAR (v2's
      looks), +0.0003 (-0.0013 to +0.0063): nothing to measure. At 960 x 600: +0.0019, +0.0040 and +0.0018 (the
      control -0.0003). Those are the first cut's (`7f06c85cc`). The fix round against it (the same bench at
      `7f06c85cc`'s shaders): dry +0.0066 (+0.0037 to +0.0095), the face bit on every layer +0.0076, wet +0.0010,
      beside a control of -0.0014: about +0.008 more dry with SPECULAR, so about +0.012 against `4b235fc3c`. The cause
      wasn't found. The bench's twins differ from the first cut's only in the face branch's threshold and the knee's
      select; variants with the old `min` knee or the threshold at 0 read the same, though the dry case never takes the
      face branch, and with the first cut's threshold (the twins `7f06c85cc`'s to the byte) the cases read with the
      control. A run's bias is about that large (that calibration run's control read -0.0053), but each fix-round
      run's control sat near 0: the cost looks real, perhaps the driver's code for the whole shader. Without SPECULAR,
      as v2 draws, the fix round wasn't measured again.
25. **A face band normal per batch (0.45.0, 2026-12-10; amends item 1's normal).** v2's second note: on its ground,
    road tiles and terrain the band edge frays where N·L sits near a threshold, because their normals wander: a normal
    map's at `normal_detail` 1, and at 0 the kit tiles' and the terrain's vertex normals, which lean to hide the tiles'
    seams and round the hills. Buildings and bodies want the shading normal, and no global band offset is needed. v2
    asked for a per-batch choice.
    - **The bit:** `BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL`, bit 0 of the batch's new `flags3` (byte 255,
      0.44.0's `ssao_reserved[0]`, the batch's last spare byte; it keeps its 296 bytes). With it the band normal is
      the face's: the cross product of the position's derivatives, which the shader takes at its top in uniform
      control flow already (the surface detail's wetness reads the same face), turned to the interpolated normal's
      side. It replaces the `normal_detail` blend wherever the band normal is read: every light's band, SHADOW_TINT's
      band position, AMBIENT's gradient and RIM. The highlight keeps the shading normal, as does everything outside
      the look.
    - **The face's length:** the cross product's squared length goes with a pixel's width in the world to the fourth
      power (about 1e-10 for 0.0036 units), so only a face without an area (`1e-30`) falls back to the interpolated
      normal. The branch's first cut (`7f06c85cc`) normalised it with `stable_normalize`, whose `1e-8` fell back on
      ground nearer than about 11 units at 1920 x 1080 and a 0.9 rad field of view (22 at 2160 lines): the tiles'
      checker again, and a ring where it switched. The cel smoke's 160 x 160 pictures hid it; it now draws the ground
      at a tenth of the size too (a pixel 0.0036 units wide), where that cut spreads the tiles over 65 levels.
    - **Where it applies:** where the look's shading does. Without a look, with NO_CEL, in a lean frame and on the
      batches the look leaves alone (decision 23) the bit changes nothing. It rides bit 12 of `unlit_enabled` beside
      bit 11 (decision 19), so it needs no file, twin or pipeline, and the prewarm's counts don't move. Other `flags3`
      bits are refused (INVALID_ARGUMENT), as in the other flag bytes.
    - **The effect:** a flat face takes one band whatever its normals. On the cel smoke's ground lit at the bands'
      threshold the green spreads over 65 levels with the blend (a normal-mapped plane at `normal_detail` 1, and
      tiles whose vertex normals lean about 11 degrees at 0) and over 1 with the face's, at either `normal_detail`.
      On curved terrain the bands follow the triangles: each face takes one band, so a band edge steps along the
      triangles' edges (the flat toon ground v2 asked for; `band_softness` doesn't soften a step between two faces).
    - **Not taken: a wider soft edge at grazing light.** It isn't free: the width can't come from `fwidth` (no
      derivatives after the discard, item 1), and a width from the light's angle costs a few instructions a light on
      every cel pixel and widens every surface's edges, the buildings' and bodies' too, not only the band edge on the
      ground. The face normal removes the fraying it would have hidden, so nothing needs it; `band_softness` stays
      the one width.
    - **Cost** (the same bench, the bit on every layer): +0.0013 ms per 1080p screen (-0.0031 to +0.0056) with the
      starting set, against +0.0047 without the bit; without SPECULAR -0.0008 (-0.0101 to +0.0027) against +0.0003. The
      face normal costs nothing beyond the blend (the fix round's threshold moves the dry case with and without the bit
      alike: decision 24's cost). A first form took the face from the sun's shadow's receiver plane
      (`shadow_face_normal`, which the shadowed files compute anyway) instead of the derivatives; it was about 0.002 ms
      per screen slower in every case (twelve interleaved runs of the two forms), so the face comes from the derivatives
      in every file.
26. **The rim with the sun (0.45.0, 2026-12-10; amends item 6).** v2's third note: the rim is a light of its own on the
    albedo, so under the night's moon it lit every roof and wall seen edge-on in a warm glow the sky doesn't have. v2
    scaled `rim_strength` by its mood's sun energy (`Cel::at_sun`, full from 20) and asked for it in the renderer, as
    an option. `rim_sun_energy`, a new field: 0 keeps the rim whatever the sun (0.44.0's); above 0 the rim's strength
    is multiplied by `min(sun / rim_sun_energy, 1)`, `sun` the frame's `BTBHGPUSceneLighting.directional_energy` as the
    frame draws it (after the host's own scaling). It is computed on the CPU into the rim's colour words, so the
    shaders don't change for it and it costs nothing on the GPU. At a sun of 0 the frame is the one without RIM (the
    cel smoke).
    - **The lightning:** `sun` is the frame's `directional_energy` with everything the host adds to it, and v2's storm
      adds 4.5 times its flash (`visuals::lightning_light`). A rim tied by `rim_sun_energy` brightens with each stroke
      below the full sun (0.225 of the full rim a full stroke: at night's 7 from 0.35 to 0.575 of it), where
      `Cel::at_sun` read the mood's `sun_energy` without the flash. The choice is v2's: `rim_sun_energy` at its
      `RIM_FULL_SUN` (20; the rims flicker with the strokes), or `at_sun` with `rim_sun_energy` 0 (0.44.0's way). The
      renderer needs nothing new for either; a flash-free sun of its own would be a new lighting field, not taken.
27. **The API, and 0.44.0 (0.45.0, 2026-12-10).** The look's two fields take its reserved words at 168 and 172
    (`reserved[6]` becomes `[4]`; the struct keeps 192 bytes, and 0 in both means 0.45.0's defaults: the knee at 0.5,
    the rim untied). Slot 3's cel block grows by a float4 in the twins only (`cel_options`, x the knee's
    `specular_roughness^4`: 24 words, 112 bytes, 240 with the cover's), so every other compiled output is 4b235fc3c's
    to the byte: 579 of the 627, and the 48 that differ are the 24 scene twins' SPIR-V and MSL (the post tail's and the
    resolves' twins don't change). `BTBH_GPU_SCENE_HAS_CEL_SHADING_OPTIONS` says a header has the three. A 0.44.0
    renderer:
    - **refuses** a look with `specular_roughness` or `rim_sun_energy` set: its setter refuses `reserved` not 0,
      naming it. That is wanted: drawing such a look without them would draw a look the host didn't ask for (the full
      rim at night), and the setter's error is loud and comes before any frame. A look with both at 0 draws on either.
    - **ignores** `flags3`: it never validated or read `ssao_reserved` (only the run key compared it), so it can't
      refuse the bit; it draws the batch with the blend, 0.44.0's look, which is safe.

    The other side of that: no release said `ssao_reserved` must be 0, or checked it, so a host that leaves junk in
    byte 255 gets INVALID_ARGUMENT (a bit the renderer doesn't know) or the face normal (bit 0) from 0.45.0. Every
    known host zeroes the batch; the header's `flags3` and CONSUMERS say to.
