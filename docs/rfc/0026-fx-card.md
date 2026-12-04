# RFC 0026: An FX card: one unlit card coloured by a ramp, eaten by noise and flipbooked, on the fast unlit pipeline

- **Status:** Accepted by v2 (2026-12-03), for 0.28.0. v2 answered the draft's six questions the same day ("Decisions
  (v2, 2026-12-03)", at the end): the budget is the FX card's extra cost, with a real Deck's bar at 0.15 ms; its card
  sizes; custom w read now as a per-instance noise offset; the rest as drafted. Nothing built: the implementation starts
  once 0.27.1 (the soft fade, which it builds on) is on master.
- **Requested by:** Be The Bullet Hell v2, "Request A" in its effects style plan (`v2/docs/vfx-style.md` on branch
  `land-n40`, `d7f5a6be`, read only), for the VFX style experiment: hits, statuses, zones, pads and its projectiles.
- **Affects:**
  - Be The Bullet Hell v2 adopts it (opt-in, per batch, and per frame for the phone's cut).
  - Be The Bullet Hell (v1, Swift), CHIMERA and Tyrian3D change nothing.
  - Additive: one surface variant (`BTBH_GPU_SCENE_SURFACE_FX_CARD`, 13), one post bit
    (`BTBH_GPU_SCENE_POST_LEAN_FX_CARDS`, bit 6), two `HAS_` macros. No struct grows; the batch keeps its 288 bytes.
  - Shaders: 8 new files, from 119 (after 0.27.1) to 127. The 119 existing outputs stay byte for byte.
- **Issue:** none yet.
- **Depends on:** 0.27.1's soft fade (`BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE`, on the unmerged
  `feature/0.27.1-soft-fade`, tip `e1db0964`): `surface_parameters0.x` is its distance, and its shader pattern (a define
  on `production_model_unlit.frag.hlsl`, pipeline sets of its own, the blend's three ways) is the one this RFC follows.
  Drafted from master `6326e4b3` (v0.27.0 and docs) with that branch read beside it. Function names below are that
  branch's (`scene.c` is `src/gpu/btbh_gpu_scene.c`, `btbh_gpu.h` is `include/btbh_gpu/btbh_gpu.h`, `unlit.frag` is
  `shaders/gpu/production_model_unlit.frag.hlsl`).
- **Number:** 0023 is held for the lean post and 0024 for culling, so after 0025 this is 0026.

## Summary

- **A surface variant, not a flags2 bit:** `BTBH_GPU_SCENE_SURFACE_FX_CARD` (13). A variant always draws with its own
  files, wherever it draws, so an FX card never reaches a shader that would show its noise channel as colour. It
  spends no flags2 bit (one is left after the soft fade), the run key needs nothing new, and the prewarm takes it as
  it takes the lit particle: by the template's variant.
- **The card:** a transparent, unlit card drawn by `production_model_unlit_fx.frag`, a define on the fast unlit
  shader's source. Its texture holds a shape's intensity in R, an erosion noise in G and the coverage in A. Colour is
  ramp(R, row) times the instance's colour; alpha is A times the ramp's alpha. A per-instance threshold discards where
  G is below it, and a band above it walks toward the ramp's hot end with a gain. Two blended flipbook taps; the noise
  scrolls on `surface_time`, optionally in polar coordinates, and each instance may offset it so that a crowd doesn't
  erode alike.
- **The ramp** comes from the batch's `orm_texture` field, which the fast unlit path never reads. In the shader it
  takes register t1, the emission texture's (an FX card has no emission), so every variant keeps the fast unlit
  shader's sampler and block counts and Metal indices. The renderer samples it through a clamp-linear sampler of its
  own, at mip 0. A NULL ramp draws a built-in grey ramp.
- **Parameters:** `surface_parameters0` x the soft fade (0.27.1, unchanged), y the band's width, z its gain, w the frame
  count; `surface_parameters1` xy the noise's scroll, z the polar mapping, w the grid's columns. One frame's size is
  `uv_scale`, the grid's corner `uv_offset`. The four custom floats per instance: the threshold, the ramp row, the
  frame and its blend, and the noise's offset (0: none).
- **Refused** with `BTBH_GPU_INVALID_ARGUMENT`, naming the batch: `INSTANCE_UV_RECT`, `INSTANCE_LIGHT_FACTOR`,
  `PARTICLE_SHADOW`, a lit or opaque FX card, a world detail with a texture, a table with `map_layers`, a parameter out
  of range. DISSOLVE, SHATTER and GLITTER can't combine with it: a batch has one variant.
- **The phone's cut (v2's choice):** `BTBH_GPU_SCENE_POST_LEAN_FX_CARDS` in `BTBHGPUScenePost.flags` draws every FX
  card that frame with a lean file: one frame tap and the ramp tap (the fast unlit shader's two), no blend, no scroll,
  no polar. A prewarm with the bit makes the lean pipelines. Without an FX card, the bit changes nothing.
- **Cost:** the full card reads two textures more than the fast unlit shader at worst (the second frame, the noise),
  the lean card none more. No new pass. v2's bars are the FX card's extra cost over the same cards on the fast unlit
  shader; the estimates meet them on the desktop and a real Deck, and on the phone with the lean cut ("Cost"). The
  benches decide.
- **Identity:** a host that never draws variant 13 gets 0.27.1's frames, byte for byte, and loads no new file.
  "Identity" says how that is proven.

## Need

v2's effects style plan (2026-12-03) wants its effects to read "through shape, motion, a hot core with the colour
falling off outward, and light on the floor". It gets the references' look today with layers and baked frames:

- **Ramps by layers.** A body card in the body colour and a smaller core card in the core colour, two instances a
  shot. "Good for 2-3 steps, not a per-pixel ramp; costs an instance a layer."
- **Erosion baked.** Four frames of noise scrolled tailward in the texture, picked per instance with `uv_rect`:
  "visible repeats in a crowd, no erosion over a lifetime".
- **Flipbooks without a blend** between two frames.
- **Scroll by the CPU** (`uv_offset` per draw, `uv_rect` per instance); polar effects as baked textures turned per
  instance.

The `DISSOLVE` surface erodes a mesh, but on the full scene shader with a fixed orange rim: not usable on the unlit
cards that v2 keeps on the fast unlit shader for cost.

Request A asks for one card that does all of it, so that "one card does it, the palette is data (the balance pass edits
a texture row, not code), and every family (hits, statuses, zones, pads) shares one texture and one batch". Its budget:
two texture taps more than the fast unlit shader, no new pass; at most 0.08 ms for 1,500 projectile-size cards at 4K
High, 0.03 ms on the Deck, 0.1 ms in the phone's lean tier on the Adreno 650, or else the lean tier draws a plain card.

## What exists today

### The fast unlit shader

- **Who takes it.** `btbh_gpu_scene_uses_fast_unlit_pipeline`: an unlit batch (`unlit_enabled` 1 to 3), drawn in the
  transparent pass (`transparency_enabled`, or a blend other than `ALPHA`), with surface `NONE`, no world detail with a
  texture and no table with `map_layers`. `btbh_gpu_scene_batch_fast_unlit` adds the cascades: without them, or under
  additive cascades with `KEEP_HBAO` and without `KEEP_CASCADES_LOOK`. Everywhere else the scene shader draws the batch.
- **What it reads** (`unlit.frag`): t0 the albedo, t1 the emission, t2 the dig mask (sampled only when the batch is
  dug); b0 the material block (`MaterialPBR`, whose layout it shares with the full shader: `surface_variant`,
  `surface_time` and both `surface_parameters` are in it, unread), b1 the dig mask's block. Its `_volumes` variant adds
  t3-t7 and b2; 0.27.1's `_soft` variant adds the scene's distance (t3, or t8 after the volumes') and its block (b2, or
  b3). So the four variants have 3, 8, 4 and 9 samplers and 2, 3, 3 and 4 blocks. Two texture reads a fragment: the
  emission texture is always sampled, the runtime's fallback texture when the batch has none.
- **How it is keyed.** The fast unlit pipelines are the last index (`fast_unlit`) of the shared model pipeline arrays
  (`btbh_gpu_scene_pipeline_slot`); the `_volumes` ones are in `BTBHGPUSceneVolumePipelines`. 0.27.1's soft fade went
  beside them: `BTBHGPUSceneSoftFadePipelines`, `unlit[static, skinned, lifted][plain, volumes]`, each a set
  `[temporal][blend][depth][transparent][cull][stencil]` (1,152 pointers, 9 KiB), only the transparent pass's targets.
  The bit is "honoured where the fast unlit shader draws" (`btbh_gpu_scene_batch_soft_fade`) and silently ignored
  elsewhere.
- **The run key** (`btbh_gpu_scene_batch_continues_run`) compares the textures (`orm_texture` included), `uv_scale` and
  `uv_offset`, `surface_variant`, `surface_time`, both `surface_parameters`, `flags` and `flags2` (but the cover,
  prepass and before-volumes bits).
- **The prewarm** makes each template's pipelines by the same predicates.

### The custom floats

Four floats per instance (`custom`), passed to every fragment shader (`instance_custom`, TEXCOORD5). The vertex shader
turns a NaN in x into 0 (`btbh_instance_custom`). DISSOLVE reads x, y and z; SHATTER y; GLITTER x; `INSTANCE_UV_RECT`
all four; `INSTANCE_LIGHT_FACTOR` x. The header refuses the overlaps.

### Limits that shape the design

- **SDL's GPU API:** 16 samplers and 4 uniform blocks per stage (`MAX_TEXTURE_SAMPLERS_PER_STAGE`,
  `MAX_UNIFORM_BUFFERS_PER_STAGE` in `external/SDL/src/gpu/SDL_sysgpu.h`). The soft fade's `_soft_volumes` variant
  already uses all four blocks, so an FX block can't be a fifth.
- **Metal (MSL):** SDL binds `[[texture(n)]]` and `[[sampler(n)]]` in the order of the sampled textures, storage
  textures after them (`SDL_gpu.h`); the shaders' registers give that order. A texture that is only loaded, never
  sampled, is reflected as a storage texture and renumbered (CMake's note on FSR 3's passes; the soft fade samples its
  distance with `SampleLevel` for this reason). Metal compiles with fast math: a NaN test on floats can fold away, so
  0.20.0's light factor tests a NaN on its bits.
- **No specialization constants** in SDL 3.4.2: a compile-time choice is a file (RFC 0022).
- **`flags2`:** bits 0 to 6 are taken (bit 6 by the soft fade); bit 7 is the last. The batch's only other spare byte is
  `ssao_reserved[0]`.
- **`BTBHGPUScenePost.flags`:** bits 0 to 5 are taken (bit 5 by the lean scene shaders); bits 6 and 7 are free.
- **Host textures** from pixels or files are RGBA8, linear or sRGB (`btbh_gpu_window_texture_create_rgba8_ex`,
  `btbh_gpu_window_texture_load_ex`). Brightness above 1 comes from the instance's colour (four floats) or a gain.

## Decisions already made

These came with the request and are built on here:

1. **The soft fade keeps `surface_parameters0.x`.** The FX parameters take `surface_parameters0.yzw` and
   `surface_parameters1`.
2. **The custom floats are the FX card's.** It reads x, y and z, so `INSTANCE_UV_RECT` and `INSTANCE_LIGHT_FACTOR` are
   refused on it, as the header refuses the overlaps it has.
3. **Metal gets these shaders:** all eight files make a metallib (none is excluded, unlike 0.27.0's phone TAAU).
4. **It ships in 0.28.0**, not 0.27.1.

## Proposal

### A surface variant, not a flags2 bit

| | A flags2 bit (the soft fade's way) | A surface variant (proposed) |
| --- | --- | --- |
| What it spends | flags2 bit 7, the byte's last; the next batch bit needs `ssao_reserved[0]` | an enum value (13); `COUNT` becomes 14 |
| Where it draws | "honoured where the fast unlit shader draws". Under cascades without `KEEP_HBAO` (or with `KEEP_CASCADES_LOOK`) the cascades' scene shader would draw the card and show its noise as green, unless the bit made an exception to its own rule | always with its own files, in the transparent pass, with or without the cascades, as `LIT_PARTICLE` always takes its own |
| Its parameters | surface `NONE`'s `surface_parameters0.yzw` and `surface_parameters1` gain a meaning under one bit | per variant, as for `ICE` and `LIT_PARTICLE` |
| DISSOLVE, SHATTER, GLITTER | refusals to write and test | impossible: a batch has one variant |
| Pipeline key | its own sets beside the fast unlit ones | the same |
| Run key | compares `flags2` already | compares `surface_variant` and the parameters already |
| Prewarm | a template's bit | a template's variant |
| With the soft fade | two bits that combine | `SOFT_FADE` honoured on variant 13 too (a rule that grows by one case) |
| An older renderer | ignores nothing: refuses bit 7 (unknown) | refuses variant 13 (at or past `COUNT`) |

The variant is the better fit: what decides is where the card draws. A bit is a modifier of a shader that would draw
the batch anyway; an FX card can't be drawn by any other shader, so it is a surface, as the lit particle is. The
predicate `btbh_gpu_scene_uses_fast_unlit_pipeline` stays as it is (surface `NONE` only), which keeps every existing
batch's path byte for byte. v2 agreed ("Decisions").

### API

```c
typedef enum BTBHGPUSceneSurfaceVariant {
    /* ... NONE (0) to ICE (12) as before ... */
    /* An FX card (RFC 0026, since 0.28.0, asked for by Be The Bullet Hell v2): a see-through unlit card coloured along
     * a ramp, eaten by noise and flipbooked, drawn with production_model_unlit_fx.frag (its _soft, _volumes and
     * _soft_volumes siblings; the _lean ones with BTBH_GPU_SCENE_POST_LEAN_FX_CARDS), found beside the host's fragment
     * shader: a present or prewarm that draws one without its file fails, naming it. In the transparent pass, with or
     * without the radiance cascades (it never takes their scene shader).
     * - Its texture (albedo_texture): r the shape's intensity, g an erosion noise, a the coverage; b isn't read.
     * - Its ramp (orm_texture): a 2D texture of this window, a row a palette, read at (r, row) through the renderer's
     *   own clamped, linear sampler at mip 0 (the texture's own sampler and mips are unused), its value taken as linear
     *   (a linear texture is read as stored; an sRGB one is decoded). NULL: a grey ramp (r, r, r, 1).
     * - Colour = ramp.rgb times the vertex's, the instance's and the material's colours; alpha = a times ramp.a times
     *   theirs. The blend takes them as the fast unlit shader's output: straight alpha (ALPHA; ADDITIVE with
     *   transparency) as they are, premultiplied (PREMULTIPLIED_ALPHA; ADDITIVE without transparency) the colour times
     *   the alpha, MULTIPLIED the colour toward white by the alpha.
     * - The instance's custom floats: x the erosion threshold t (0 or less: none; 1 or more: nothing drawn; a NaN 0),
     *   y the ramp's row (clamped to the ramp's rows; between two whole rows it blends them; a NaN 0), z the frame and
     *   its blend (the whole part the frame, the fraction the share of the next one, both wrapped to the frame count; a
     *   NaN 0), w the noise's offset (0: none; otherwise the noise tap reads g moved by (w, frac(1.618 w)) texture
     *   widths, so that cards at one threshold and frame erode apart; a NaN or an infinity 0).
     * - Erosion (t above 0): a fragment whose noise is below t is discarded; above it the card fades in over one
     *   pixel's change of the noise (an anti-aliased edge); within surface_parameters0.y of t (the band) its ramp
     *   coordinate moves toward the ramp's hot end (r = 1) and its colour is multiplied by up to surface_parameters0.z.
     * - The frames: one frame is uv_scale in size, the grid's corner is uv_offset, frame k is column k mod c and row
     *   k / c of the grid (c the columns). Two taps blended by z's fraction; frame count - 1 blends into frame 0.
     * - The noise: with no scroll, no polar mapping and custom w 0, g comes from the frame taps. With any of them, one
     *   more tap reads g over the whole texture at the card's own coordinate (0..1 across one frame), turned to
     *   (angle / 2 pi, radius) with the polar mapping, plus the scroll times surface_time and w's offset, wrapped.
     * surface_parameters0: x the soft fade's distance (with BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE, as on the fast unlit
     *   shader; otherwise unused); y the band's width in noise units, 0..1 (0: no band); z the band's gain at the edge,
     *   0 or more (0 means 1); w the frame count, a whole number 0..4096 (0: the columns times round(1 / uv_scale_y)).
     * surface_parameters1: x, y the noise's scroll in texture widths a second; z the polar mapping, 0 off or 1 on;
     *   w the grid's columns, a whole number 0..4096 (0: round(1 / uv_scale_x)).
     * Needs unlit_enabled 1 to 3 (all three draw alike), the transparent pass (transparency_enabled 1, or a blend other
     * than ALPHA), uv_scale_x and uv_scale_y above 0, no world_detail with a texture, no world_detail_table with
     * map_layers, an orm_texture that is a plain 2D texture (not an array or a heightfield), neither
     * BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT nor BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR (they read the custom
     * floats) nor BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW, and the parameters above in range: otherwise the present fails
     * with BTBH_GPU_INVALID_ARGUMENT, naming the batch and the field. Static, skinned and lifted cards, billboards and
     * flat cards, dug cards, stencils and every depth compare draw as on the fast unlit shader.
     * Honoured as on the fast unlit shader: BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE, _IN_VOLUMES, _BEFORE_VOLUMES,
     * reactive_mode (FSR 3's and the phone TAAU's reactive mask from the final alpha), alpha_cutoff (taken on the
     * coverage, a times the colours' alphas, before the ramp). Ignored: the emission (texture, colour, energy), the
     * normal texture, normal_scale, occlusion, roughness, metalness, detail_parameters, rc_receiver, the cover bits and
     * BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK. It casts no shadow (it is transparent) and is never a source of
     * the radiance cascades' light (as if it had BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE). */
    BTBH_GPU_SCENE_SURFACE_FX_CARD = 13,
    BTBH_GPU_SCENE_SURFACE_COUNT = 14
} BTBHGPUSceneSurfaceVariant;

/* Defined when BTBH_GPU_SCENE_SURFACE_FX_CARD exists (RFC 0026, since 0.28.0). */
#define BTBH_GPU_SCENE_HAS_SURFACE_FX_CARD 1

/* BTBHGPUScenePost.flags, after BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: */
    /* The FX cards' lean cut (RFC 0026, since 0.28.0, asked for by Be The Bullet Hell v2 for its phone tier): every
     * BTBH_GPU_SCENE_SURFACE_FX_CARD batch the frame draws takes production_model_unlit_fx_lean.frag (its _soft,
     * _volumes and _soft_volumes siblings) in place of the full FX files: one frame tap at the nearest frame (z
     * rounded, no blend), erosion and its band from that frame's noise (no scroll, no polar mapping, no custom w
     * offset: no noise tap) and the ramp tap: the fast unlit shader's two texture reads. Everything else as the full
     * files. Every call that takes a post takes it (presents, views, renders into targets, the prewarms, which then
     * make the lean FX pipelines in place of the full ones). On a frame without an FX card the bit changes nothing, to
     * the byte. Independent of BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS, and allowed with the radiance cascades. The
     * debug switch BTBH_GPU_SCENE_LEAN_FX ("1" as with the bit, "0" as without; read by each present, render into a
     * target and prewarm) overrides it. A renderer before 0.28.0 refuses the bit (an unknown bit). */
    BTBH_GPU_SCENE_POST_LEAN_FX_CARDS = 1u << 6

/* Defined when BTBH_GPU_SCENE_POST_LEAN_FX_CARDS exists (RFC 0026, since 0.28.0). */
#define BTBH_GPU_SCENE_HAS_LEAN_FX_CARDS 1
```

The name follows the RFC's title; the request wrote `SURFACE_FX`, and `_CARD` says what it draws. Either is fine.

0.27.1's `SOFT_FADE` comment changes in one place: the bit is honoured where the fast unlit shader **or the FX files**
draw the batch.

| Where | What | Was |
| --- | --- | --- |
| `BTBHGPUSceneSurfaceVariant` | `FX_CARD` 13, `COUNT` 14 | `COUNT` 13 |
| `BTBHGPUScenePost.flags` (a byte) | bit 6 | free (bit 7 stays free) |
| `BTBHGPUSceneGeometryBatch` (288 bytes) | nothing | |

**Zero values.** A batch that doesn't use variant 13 draws as before, to the byte, and so does a frame with bit 6 and
no FX card. An FX batch with zeroed parameters and zeroed custom floats draws frame 0 of a grid taken from `uv_scale`,
coloured by the ramp's row 0, with no erosion, no band, no scroll and no polar mapping.

### The parameters

| Field | Meaning | Range (refused outside) | 0 means |
| --- | --- | --- | --- |
| `surface_parameters0.x` | the soft fade's distance (0.27.1, with `SOFT_FADE`) | as 0.27.1: any finite | no fade |
| `surface_parameters0.y` | the band's width w, in noise units | 0..1 | no band |
| `surface_parameters0.z` | the band's gain at the edge | 0 or more | 1 |
| `surface_parameters0.w` | the frame count | a whole number, 0..4096 | columns x round(1 / `uv_scale_y`) |
| `surface_parameters1.x`, `.y` | the noise's scroll, texture widths a second | finite | still |
| `surface_parameters1.z` | the polar mapping | 0 or 1 (2 and up kept for later modes) | off |
| `surface_parameters1.w` | the grid's columns | a whole number, 0..4096 | round(1 / `uv_scale_x`) |
| `uv_scale_x`, `_y` | one frame's size in uv | above 0 | (refused) |
| `uv_offset_x`, `_y` | the grid's corner | finite | the texture's corner |
| `surface_time` | seconds, for the scroll | finite | |
| custom x | the erosion threshold t | any (a NaN 0) | no erosion |
| custom y | the ramp's row | any, clamped to 0..rows - 1 (a NaN 0) | row 0 |
| custom z | frame + blend | any, wrapped (a NaN 0) | frame 0 |
| custom w | the noise's offset, (w, frac(1.618 w)) texture widths | any finite (a NaN or an infinity 0); (0, 1] is enough | no offset |

The frame count may be below the grid's cells (a 6-frame loop in a 4 x 2 grid). A derived columns or frame count of 0
(a `uv_scale` of about 2 or more) is refused. The request had the band in `.x` and `.y`, the scroll in `.zw` and polar
in `surface_parameters1.x`; the soft fade took `.x`, so everything moved one slot along, and the frame count and the
columns took the two left over.

### The card's colour, step by step

One fragment of the full card (`BTBH_FX`):

1. **The frames.** `tc` is the frame-0 coordinate the vertex shader gives (`uv * uv_scale + uv_offset`). From custom z
   (its bits checked for a NaN, then taken to the nearest 1/4096 so that a constant interpolated across the card is
   exact): `k = floor(z) mod n`, `f = frac(z)`, `k2 = (k + 1) mod n`, n the frame count. Tap A at
   `tc + (k mod c, k / c) * uv_scale`; tap B at k2's cell when `f > 0` and `n > 1` (a branch, the same for the whole
   instance). `s = lerp(A, B, f)`: R the shape, G the noise, A the coverage.
2. **The noise.** With no scroll, no polar mapping and custom w 0, `g = s.g`. Otherwise (`fx_noise.w`, or w not 0: a
   branch, the same for the whole instance) one more tap: the card's own coordinate `l = (tc - uv_offset) / uv_scale`
   (0..1 across one frame), or with the polar mapping `(angle / 2 pi, 2 |l - 0.5|)`, plus the scroll's offset and w's
   (w's bits checked first: a NaN or an infinity is 0), wrapped: `g = G(frac(l' + scroll + (w, frac(1.618 w))))` over
   the whole texture, through `SampleGrad` with explicit gradients ("Scroll and polar").
3. **Before any discard**, `fwidth(g)` (derivatives are undefined in a quad after a discard), as the fast unlit shader
   samples its emission before its discard.
4. **The coverage cut.** `a = s.a * colour.a`; below `alpha_cutoff`, or dug, discard (as the fast unlit shader's test on
   its albedo's alpha).
5. **Erosion** (t above 0): `g < t`, or t at 1 or more, discards. Then the edge `e = saturate((g - t) / max(fwidth(g),
   1/1024))` and the band `b = w > 0 ? saturate(1 - (g - t) / w) : 0`. With t at 0 or less, `e = 1` and `b = 0`.
6. **The ramp**, one tap at mip 0: `r = lerp(s.r, 1, b)`; u is `r` moved onto the texel centres
   (`(r (W - 1) + 0.5) / W`), so that 0 and 1 are the first and last texels exactly; v is
   `(clamp(row, 0, H - 1) + 0.5) / H`.
7. **Colour and alpha:** `c = ramp.rgb * (1 + (gain - 1) b) * colour.rgb`, `alpha = a * ramp.a * e`.
8. **By the blend** (the soft fade's three ways, `btbh_gpu_scene_soft_fade_blend`): straight alpha `(c, alpha)`;
   premultiplied `(c * alpha, alpha)`; multiplied `(lerp(1, c, alpha), alpha)`.
9. **Then as the fast unlit shader:** the soft fade (its `_soft` files), the volumes in front (its `_volumes` files),
   the reactive mask from the final alpha, zeros in the other outputs, the motion.

So an FX card's output is in the form the fast unlit shader's is, for its blend, and everything after it is that
shader's code, unchanged.

### The ramp

- **The API slot is `orm_texture`, as v2 asked, and it is free:** the fast unlit path never binds the ORM texture
  (`material_sampler_count` is 2 for a fast unlit batch: the albedo and the emission), and neither do the FX files.
- **The shader register is t1, the emission's.** The fast unlit shader has no ORM register to take. A new one after the
  dig mask (t3) would shift the volumes' and the distance's registers in the FX files and add a fourth texture read to
  the full card. An FX card has no emission (its colour is the ramp's), so the ramp takes the emission's place. Every
  FX file then has the sampler count of the fast unlit file it mirrors (3, 4, 8, 9), the same order, and on Metal the
  same `[[texture(n)]]` and `[[sampler(n)]]` indices; the C side changes one entry of the list it binds. The ramp is
  sampled (`SampleLevel`), never only loaded, so the reflection keeps it a sampled texture. 9 samplers at most, of
  Metal's 16.
- **The sampler:** the renderer's own, clamped and linear, at mip 0 (made with the FX sets). Not the texture's: v2 makes
  its textures with `REPEAT`, under which r = 1 would blend the hot end with the cold one at the core, a quiet error.
  Mip 0 always: r changes fast across a card, and its derivative would pick a coarse mip of the ramp, the wrong colours.
- **sRGB or linear:** the value is taken as linear either way. A linear texture (v2's plan: 64 x 16, linear RGBA) is
  read as authored; an sRGB one is decoded by the hardware, which suits a palette picked in sRGB. Alpha is never
  decoded. Without mips (`generate_mipmaps` 0): they would be unused.
- **No ramp (NULL):** a built-in 2 x 1 linear ramp, black to white with alpha 1, made with the FX sets: the colour is r
  times the colours, the alpha a. A card always draws; a missing palette shows grey instead of failing frames.
- **Its rows** are the texture's height; the renderer reads the width and height from the texture. A fractional row
  blends two palettes (a status changing element), for free.

### The flipbook

- **The grid lives on the batch:** one frame is `uv_scale`, the corner `uv_offset` (v2's "uv = one frame's size"),
  the columns `surface_parameters1.w` and the frame count `surface_parameters0.w`, each 0 for "from `uv_scale`". The
  explicit columns let a flipbook sit in part of a larger atlas; the count lets a loop be shorter than its grid.
- **The wrap:** k and k2 are taken mod n, so frame n - 1 blends into frame 0: a loop authored seamless plays seamless.
  A one-shot flipbook keeps z in 0..n - 1 itself (at n - 1 the fraction is 0 and tap B isn't read).
- **One frame, or a whole z:** one tap.
- **Precision:** z is taken to the nearest 1/4096, so a host keeps z below 4,096 (it wraps z itself).

### Erosion and the band

- **A discard, not alpha-to-zero.** Both leave the colour target exactly as it was (`dst * 1 + 0`, `dst * 1`), in every
  blend, and both leave the reactive mask unmarked there, since v2 asked for the mask from the final alpha and an
  eroded fragment's is 0. The discard skips the ramp's read and the blend for eroded fragments and needs no per-blend
  case. It costs no new class of work: the fast unlit shader already discards (`alpha_cutoff`, the dig mask), and the
  transparent pass writes no depth, so early depth tests stay on.
- **The edge** fades over one pixel's change of G above t, by the blend's way, so a moving threshold doesn't crawl
  under FSR 3 or the phone TAAU. A band narrower than one pixel's change of G is mostly in that fade: keep w above it.
- **The band in one ramp tap:** it moves the ramp coordinate toward 1 and multiplies by the gain, instead of a second
  read of the ramp's hot end.
- **With premultiplied blending** (v2's rule for anything with a body), the band brightens what the card adds while the
  card still covers what is behind it by its alpha: a hot rim that stays coloured over a sunlit street. **With additive
  blending** it only adds: over a bright street it washes out, as v2's light rule 3 says of added flames. **Straight
  alpha** takes the band's colour above 1 into the HDR target. **Multiplied** brightens toward white with the gain (no
  use seen; allowed).
- **Reactive mask:** from the final alpha, as asked: an eroded or edge-faded fragment marks less. A pixel the card
  stopped covering since the last frame is unmarked, as for any card that moves. If v2 sees FSR 3 trails where cards
  erode fast, the remedy is marking the mask from the coverage before erosion, which needs alpha-to-zero for those
  fragments (they must still write the mask): a later option, not in 0.28.0.

### Scroll and polar

- **The noise's offset** is `frac(scroll * surface_time)`, worked out on the CPU in double for each batch, so that a
  long session doesn't step the scroll by float rounding in the shader. `surface_time` is the host's float; a host that
  runs for hours should wrap it, as for `REFRACT`'s flow.
- **The noise tap reads G over the whole texture**, one tile across the card: a scrolling, polar or offset card's G
  channel is one tiling noise image (for a one-frame grid, just the texture's G). Without scroll, polar or an offset,
  G comes from the frame taps. Keeping the tap off the frame cells avoids seams at the cells' edges, where the filter
  would read the next cell. v2 authors one tiling noise in G across each family's atlas, independent of the shape
  cells, at the cards' aspect (its tails are 2:1), so a card shows the same noise whichever way it reads it.
- **The per-instance offset (custom w).** Crowds of shots and hits start at one threshold and one frame, and an offset
  of the frame alone leaves cards on the same frame eroding alike. So w moves the noise tap by `(w, frac(1.618 w))`
  texture widths (the golden ratio's fraction, so that nearby values of w part in both directions):
  - **w = 0 means no offset.** On a batch without scroll or polar it also means no noise tap: the instance draws as
    without the parameter, to the byte. Any w other than 0 takes the noise tap, as scroll and polar do, so the batch's
    choice (`fx_noise.w`) becomes a branch per instance (coherent: w is the same across an instance).
  - **Where:** after the polar mapping and the scroll, before the wrap: `frac(l' + scroll + offset)`. So a polar card's
    offset turns its rings and moves them outward, as a scroll would, and the wrap stays the only jump.
  - **The gradients don't change:** the offset is a constant across the instance, so `SampleGrad`'s gradients stay
    those of `l'` (the frame coordinate's, or the chain rule's through the polar mapping): the same mip as at w = 0,
    shifted.
  - **On a grid of several frames without scroll or polar**, an instance with w 0 reads G from its frame's cell and one
    with w not 0 reads the whole texture's G across the card: with a noise over the whole atlas (v2's), the second shows
    the noise at the scale of the texture, not of a cell. Give every instance of such a batch a w (a random w in (0, 1]
    is enough), or none.
  - **Range:** any finite w; the offset wraps, so (0, 1] gives every value. A NaN or an infinity counts as 0 (tested on
    its bits, for Metal's fast math).
- **The polar mapping** is centred on the frame's centre (l = (0.5, 0.5)); the radius is 1 at the inscribed circle,
  above 1 in the corners (wrapped like any coordinate). The angle is 0 along +u and grows toward +v. At the exact
  centre the angle is taken as 0 (Metal's fast math gives no guarantee for atan2(0, 0)). Scroll x turns the noise,
  scroll y moves it outward or inward: a turning ring or a vortex.
- **The seam at angle 0:** the angle's value wraps from 1 to 0; with a tiling noise the values match across it. The
  implicit derivatives would see the jump and pick the coarsest mip along the seam line, so the tap uses `SampleGrad`
  with gradients worked out from the frame coordinate's (`ddx(tc)`, `ddy(tc)`), which never see a wrap:
  - **Recommended: the chain rule through the mapping.** With `d = l - 0.5` and `dl = ddx(l)` (and the same for y):
    `d(angle / 2 pi)/dx = (d.x dl.y - d.y dl.x) / (2 pi |d|^2)` and `d(radius)/dx = 2 (d . dl) / |d|`. Right at the
    seam, right toward the rim (where the noise is stretched around the circle), and toward the coarsest mip at the
    centre, where a polar noise's texels converge and would otherwise shimmer. About 10 more ALU, polar cards only.
  - **The cheaper fallback:** the non-polar coordinate's gradients. Seam-free too, but one to two mip levels off near
    the rim and aliased at the centre.
  - Without the polar mapping the scrolled (or offset) coordinate's gradients are `ddx(tc) / uv_scale` (the wrap of
    `frac` is the only jump).

### The phone's lean cut (v2's choice: in the renderer, per tier, by a post bit)

v2 prefers the renderer-side fallback, chosen per tier through a post flag, so that it keeps one draw path for FX cards
on every tier. This RFC adopts that.

- **The flag:** `BTBH_GPU_SCENE_POST_LEAN_FX_CARDS`, bit 6 of `BTBHGPUScenePost.flags` (a byte; bit 7 stays free). A
  frame's choice, as the lean scene shaders are: v2's phone Low would set both, but each works without the other (the
  budget may hold on the Adreno without the cut, and the cut may suit a weak desktop). With the radiance cascades it is
  allowed: the FX files never take the cascades' shader.
- **What the lean files draw:** tap A at the nearest frame (`round(z) mod n`, no tap B), G from that frame (no noise
  tap, so no scroll, no polar mapping and no custom w offset: same-frame cards erode alike there), the ramp tap, the
  erosion, the edge and the band. Two texture reads, the
  fast unlit shader's count, and about 15 ALU fewer than the worst full card without polar. The card keeps its hot
  core: the ramp is a 4 KiB texture that stays in the texture cache, as the emission fallback the fast unlit shader
  reads today does. v2 wrote "the ramp's body colour"; that would be one colour a card for the same two reads, so it
  isn't proposed (v2 agreed: decision 5).
- **Files, not a uniform switch.** RFC 0022 measured on this phone that code a frame never runs still costs registers
  (7 ms in a small shader: 67 ms against 60), and Qualcomm's guide ranks a compile-time constant above a uniform. So the
  cut is four files of its own: `production_model_unlit_fx_lean.frag` and its `_soft`, `_volumes` and `_soft_volumes`
  siblings, the full files' source with `BTBH_FX_LEAN`. A host whose phone never draws a soft or in-volume FX card can
  leave those two out of its phone package: files are looked for only when a card needs one.
- **The prewarm:** every prewarm reads the post's bit (and `BTBH_GPU_SCENE_LEAN_FX`) as the presents do, and makes, for
  an FX template, the lean pipelines with the bit and the full ones without it. A host that switches tiers within a
  session (a settings change) prewarms once each way, or takes the compiles at the switch (a lean scene pipeline took
  78-123 ms on the phone, RFC 0022; an FX pipeline is smaller; 0.27.0's pipeline cache keeps them across runs). No new
  prewarm flag.
- **Pipelines:** a second FX set (`BTBHGPUSceneFxPipelines`, another 108 KiB of pointers), made by the first lean FX
  card or a lean prewarm, so a desktop host never holds it.
- **What it does to identity:**
  - Without the bit: nothing reads it; the FX cards draw with the full files.
  - With the bit and no FX card in the frame: byte for byte as without it (it only picks FX pipelines). Checked.
  - With the bit, an FX card that uses nothing the cut drops (one frame or a whole z, no scroll, no polar, w 0) draws
    the same within one level (1/255) as with the full files: the same arithmetic in a different program. Checked.
  - Otherwise the lean card is a different picture by design (snapped frames, still noise, no offset), with its own
    reference in the smoke.
- **The cost log** ends a frame's line with `fx=lean` when it drew a lean FX card, as a lean frame's ends with
  `tier=lean`.

The host-drawn alternative is under "Alternatives".

### Interactions

| With | What happens |
| --- | --- |
| **0.27.1's soft fade** (`SOFT_FADE`) | Honoured: the `_soft` FX files fade by `surface_parameters0.x` after the erosion's edge, by the blend's way, with the same curve, distance pass and per-view camera. A frame with such a card (x above 0) runs the distance pass, once, shared as before. Where the fade is whole the fragment is as without the bit |
| **`IN_VOLUMES`** | Honoured: the `_volumes` FX files, the fade first, then the media in front, at the card's depth. `BEFORE_VOLUMES`: drawn in that pass. Both on a frame with volumes, as on the fast unlit shader |
| **The cover bits** | Ignored, as on a batch the fast unlit shader draws (`btbh_gpu_scene_batch_takes_cover` gains the FX case): the card draws, runs and prewarms as without them. v2: its cards never take the city's cover |
| **The radiance cascades, as its shader** | None: the FX files with or without the cascades, `KEEP_HBAO` or not; `KEEP_CASCADES_LOOK` ignored (v2: only its weapon beams use it, and they stay plain fast unlit cards). Under non-additive cascades an unlit batch otherwise takes their scene shader (point lights, dark scene); an FX card doesn't. The FX sets hold the transparent pass's targets only, as the soft fade's, which the implementation confirms under non-additive cascades (the soft fade never draws there) |
| **The radiance cascades, as a source** | Never (`btbh_gpu_scene_batch_material_source` gains the FX case): the source pass would draw the noise channel as colour. v2: fine; its unlit cards are receivers, not sources (v2-platform's `rc_role`), and its shots' and gems' light comes from explicit emitters, the street's from decal pools. `rc_receiver` is ignored on an FX card, as the fast unlit shader takes no bounce light under `KEEP_HBAO` |
| **`PARTICLE_SHADOW`** | Refused (the existing rule takes `NONE`, `SOFT_PARTICLE` and `LIT_PARTICLE` only). The map's shaders read frame 0's alpha without erosion: a later phase if v2 wants FX smoke to shadow; its smoke is a lit particle |
| **Skinned and lifted cards** | Drawn: the FX sets keep the soft fade's three kinds, with the same vertex shaders, which pass the custom floats (the light factor reads them on skinned batches today). No new file. Uses: auras on bodies (v2's package B), zones on a heightfield (package C). A lifted card can't be a billboard (the lift's own rule) |
| **`INSTANCE_UV_RECT`, `INSTANCE_LIGHT_FACTOR`** | Refused (decision 2): the frame grid replaces the rect |
| **DISSOLVE, SHATTER, GLITTER** | Impossible with one variant per batch |
| **Split views** (`present_views`, target views) | Nothing view-dependent but the soft fade's and the volumes', per view as today. The FX block is per batch |
| **FSR 3, the phone TAAU** | The reactive mask from the final alpha; `reactive_mode` as any batch; no motion of its own (the scroll and the frames are texture changes, as on any card). The jitter's sub-pixel moves reach the edge's `fwidth` as any derivative |
| **The depth prepass** | Refused by its rule (a transparent batch) |
| **Fog, HDR, distortion, the lean scene shaders** | As the fast unlit shader: the composite fogs at the depth behind; colour above 1 reaches the HDR output; distortion is its own pass; the lean scene shaders leave unlit transparent batches alone |
| **Renders into targets** | As windows: the post's bit, the soft fade, the volumes |
| **The run key** | Unchanged: it compares `surface_variant`, `surface_time`, both parameter vectors, `orm_texture`, `uv_scale` and `uv_offset` already. Two FX batches equal in all of them continue one run and push the same block |

### Files and totals

| File | What |
| --- | --- |
| `shaders/gpu/production_fx_card.hlsli` | New: the frames, the noise tap and its gradients, the erosion, the band, the ramp, the blend's way |
| `shaders/gpu/production_model_unlit.frag.hlsl` | `#if BTBH_FX` parts: t1 the ramp in place of the emission, the FX vectors after the dig mask's in its block (b1), the FX colour in place of the albedo's and the emission's. Its own outputs and its siblings' don't change (the preprocessor drops the parts) |
| `production_model_unlit_fx.frag.hlsl` | New: `BTBH_FX` |
| `production_model_unlit_fx_soft.frag.hlsl` | New: `BTBH_FX`, `BTBH_SOFT_FADE` |
| `production_model_unlit_fx_volumes.frag.hlsl` | New: `BTBH_FX`, `BTBH_IN_VOLUMES` |
| `production_model_unlit_fx_soft_volumes.frag.hlsl` | New: all three |
| `production_model_unlit_fx_lean*.frag.hlsl` (four) | New: the same four with `BTBH_FX_LEAN` |
| `CMakeLists.txt` | The eight in `BTBH_GPU_SHADER_SPECS` (127 shaders), their dependencies; metallibs for all (no exclusion); the tests |
| `src/gpu/btbh_gpu_scene.c` | Below |
| `include/btbh_gpu/btbh_gpu.h` | The variant, the post bit, two macros, `SOFT_FADE`'s comment |
| `Sources/BTBHRendererGPU/*.swift` | `GPUSceneSurfaceVariant.fxCard` (13), an `fx_card` surface shader |

Shaders: 119 after 0.27.1, plus 4 full and 4 lean FX files: **127**. Each FX file has the samplers and blocks of the
fast unlit file it mirrors: 3 and 2, 4 and 3 (`_soft`), 8 and 3 (`_volumes`), 9 and 4 (`_soft_volumes`).

**The block.** No fifth block is possible (`_soft_volumes` has four), so the FX vectors follow the dig mask's in slot 1,
in the FX files only. The C side pushes 112 bytes there for an FX card instead of the dig mask's 32:

```c
/* RFC 0026: slot 1 of the FX files: the dig mask's block, then the card's. */
typedef struct BTBHGPUSceneFxUniforms {
    float dig_mask_origin[4];
    float dig_mask_scale[4];
    float cell[4];        /* xy one frame's size (uv_scale), zw the grid's corner (uv_offset) */
    float grid[4];        /* x the columns, y the frame count, z the band's width, w its gain (0 taken as 1) */
    float noise[4];       /* xy frac(scroll * surface_time) in double, z 1 polar, w 1 when the batch scrolls or is polar
                             (then every instance takes the noise tap; otherwise only one whose custom w isn't 0) */
    float ramp[4];        /* x (W - 1) / W, y 0.5 / W, z 1 / H, w H - 1 */
    uint32_t options[4];  /* x the blend's way (BTBH_GPU_SCENE_SOFT_FADE_*'s values), yzw 0 */
} BTBHGPUSceneFxUniforms;  /* 112 bytes, asserted; a run layout for the run verifier */
```

### The core

- **Checks** in the batch checks every present and prewarm runs: the refusals above, each naming the batch and the
  field ("GPU scene batch N: surface_variant FX_CARD: ...").
- **Predicates:** `btbh_gpu_scene_batch_fx_card`; `btbh_gpu_scene_batch_soft_fade` and the volumes' test take it beside
  the fast unlit one; `btbh_gpu_scene_batch_takes_cover` and `btbh_gpu_scene_batch_material_source` leave it out;
  `btbh_gpu_scene_batches_have_soft_fade` counts an FX card with the bit and x above 0.
- **Pipelines:** `BTBHGPUSceneFxPipelines`: `unlit[static, skinned, lifted][plain, volumes][plain, soft]`, each set as
  the soft fade's (`[temporal][blend][depth][transparent][cull][stencil]`): 12 sets, 108 KiB of pointers, made by a
  scene runtime's first FX card or a prewarm with one; the lean set likewise. With them the ramp's sampler and the grey
  ramp. A host that draws no FX card holds none of it.
- **Files:** looked for when a pipeline needs one; a missing file fails the present or prewarm, naming it ("An FX
  card's fragment shader is missing (build the shaders from 0.28.0 or later): <path>"), as for a lit particle. An FX
  card can't fall back: no other shader can draw it. Frames without one never look.
- **Binding:** the fast unlit list with the ramp in entry 1 (through the FX sampler), the block in slot 1; the soft
  fade's and the volumes' as theirs.

### Swift

v1 doesn't ask for it. To keep the enum in step: `GPUSceneSurfaceVariant.fxCard` (13), and an `fx_card` surface shader
classified as `lit_particle` is: `u_fadeDistance` (with the soft fade's bit when above 0), `u_bandWidth`, `u_bandGain`,
`u_frames`, `u_scroll`, `u_polar`, `u_columns`, the ramp from the material's ORM texture. No Swift API for the post bit.

## Minimal example

v2's comets, one card a shot in place of a body card and a core card:

```c
BTBHGPUSceneGeometryBatch shots = {0};
shots.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
shots.custom_mesh = quad;
shots.albedo_texture = comet_atlas;          /* 2 x 2 frames: r the shape, g a tiling noise, a the coverage; REPEAT */
shots.orm_texture = palettes;                /* 64 x 16, linear RGBA8, no mips: a row an element */
shots.albedo_red = shots.albedo_green = shots.albedo_blue = shots.albedo_alpha = 255;
shots.uv_scale_x = 0.5f; shots.uv_scale_y = 0.5f;                 /* one frame: a 2 x 2 grid, 4 frames */
shots.blend_mode = BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA;
shots.transparency_enabled = 1;
shots.unlit_enabled = 1;
shots.billboard_mode = BTBH_GPU_SCENE_BILLBOARD_Y_AXIS;
shots.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
shots.surface_variant = BTBH_GPU_SCENE_SURFACE_FX_CARD;
shots.surface_time = game_seconds;            /* wrapped by the game */
shots.surface_parameters0[0] = 0.4f;          /* the soft fade, with the bit below */
shots.surface_parameters0[1] = 0.08f;         /* the band's width */
shots.surface_parameters0[2] = 2.5f;          /* its gain */
shots.surface_parameters1[1] = -1.2f;         /* the noise flows tailward */
shots.flags2 = BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE;

/* Each instance: its matrix, its colour (the light budget's factor, linear, may pass 1), and */
instance.custom[0] = age / life;                              /* eaten away as it ends */
instance.custom[1] = (float)element;                          /* the palette's row */
instance.custom[2] = fmodf(age * fire_frame_rate, 4.0f);      /* frame and blend */
instance.custom[3] = shot_random01;                           /* the noise's offset, in (0, 1]: crowds erode apart */

post.flags |= tier_is_phone_low ? BTBH_GPU_SCENE_POST_LEAN_FX_CARDS : 0u;
```

## Identity

With the feature unused nothing changes. How that is proven, as 0.27.1 proved its bit:

1. **Shaders:** the 119 existing shaders' outputs (SPIR-V, MSL, reflection) byte for byte against 0.27.1's, the fast
   unlit file and its three siblings among them. The `BTBH_FX` parts are dropped by the preprocessor there.
2. **Pixels:** the eleven image smokes against 0.27.1's release commit, pixel by pixel, in every mode the identity tool
   runs (plain, shared meshes, runs off, runs verify, each also through `present_views`; with the cost log and its pass
   frames): 0 pixels differ.
3. **The post bit alone:** the same smokes with `BTBH_GPU_SCENE_POST_LEAN_FX_CARDS` in their post, and with
   `BTBH_GPU_SCENE_LEAN_FX=1`: 0 pixels differ.
4. **Nothing made, nothing opened:** a present and a prewarm without an FX card (with the bit and without) make no FX
   set, sampler, grey ramp or pipeline and open no FX file. The smoke counts the pipelines and shaders they make with
   the FX files in the shader folder and with the files taken out: the same counts (0.27.1's check for its own files).
5. **Not slower without it:** the frame bench's plain city and its fire built against 0.27.1's library and 0.28.0's,
   windows alternating, the cost log's `transparent_ms` and `gpu_ms` at the Deck preset and 4K, and the CPU's geometry
   encode (`BTBH_FRAME_BENCH_CPU=1`): equal within the run-to-run spread (0.27.1's method).
6. **The ABI:** the order test pins the batch's 288 bytes and its offsets, the post's size and `flags`' offset,
   `FX_CARD` 13, `COUNT` 14, the bit's 64.

## Cost

### What a fragment does

| | Texture reads | ALU (estimate) |
| --- | --- | --- |
| The fast unlit shader | 2 (albedo, emission) | about 15 |
| FX, one frame or a whole z, no noise tap | 2 (frame, ramp) | about 35 |
| FX, two frames blended | 3 | about 40 |
| FX, two frames and the noise tap (scroll, or custom w not 0: the worst) | **4: two more** | about 45 |
| FX with polar | 4 (the noise through `SampleGrad`, as with the scroll) | about 65 |
| The lean cut | 2 | about 30 |

The dig mask's read, when dug, adds one to each, as today. Memory: 108 KiB of pointers per scene runtime that draws FX
cards (another 108 with the lean cut), one sampler, an 8-byte ramp. CPU: the checks and, at a run's start, the block
(two doubles' products and their fractions). No pass, no target.

### Against v2's bars (estimates; the benches below replace them)

**The bars** (v2, 2026-12-03) are the FX card's **extra** cost over the same cards drawn with the fast unlit shader,
not the cards' whole cost:

| Where | Bar (extra) |
| --- | ---: |
| 4K High (2560 x 1440 rendered, FSR 3), this desktop (RTX 3070 Ti) | 0.08 ms |
| the Deck preset (960 x 600 rendered, a 1280 x 800 window), this desktop | 0.03 ms |
| a real Steam Deck, at the Deck preset's render size (no v2 number so far is from one) | 0.15 ms |
| the phone's lean tier, Adreno 650 (v2's Low: 1608 x 724) | 0.1 ms |

A tier whose measure goes over sets the lean cut's post bit (a choice per tier): the phone's does from the start, the
Deck's would if a real Deck measures over 0.15 ms.

**The anchor** is 0.27.1's fire bench on this desktop (RTX 3070 Ti, Vulkan): 600 premultiplied fast unlit cards cost
0.184 ms for 10.8 M fragments at v2's 4K High, about **17 ps a fragment**, most of it the blend into the RGBA16F target.
The soft fade's extra read and matrix didn't show beside that blend.

**The cards** (v2's answer 2): at v2's camera a cell is 76.8 render pixels at 4K High's 1440p. A comet's body card
covers P = 5,600 (kinetic) to 8,700 (fire) render pixels, about 6,000 on average, and the core card it folds in another
28 % of that. In a crowd (any scene with 1,500 cards) the crowd factor shortens the tails to 0.6: P about 2,000-3,100.
So the two scenes: **1,500 cards at P = 2,000** (the crowd) and **300 cards at P = 6,000** (a few hundred full
cards). The worst card (two frames and the noise tap) does two reads and about 30 ALU more than the fast unlit
shader: by the published peak rates about 10 ps a fragment on this desktop, assuming none of it hides under the blend.
Other render sizes scale P by their pixels.

| Where | Render size | 1,500 cards at P = 2,000 | 300 cards at P = 6,000 | Bar |
| --- | --- | ---: | ---: | ---: |
| 4K High (this desktop) | 2560 x 1440 | 3.0 M fragments: **+0.030 ms** | 1.8 M: **+0.018 ms** | 0.08 ms |
| native 4K (this desktop) | 3840 x 2160 | 6.8 M: +0.068 ms | 4.1 M: +0.041 ms | (none) |
| the Deck preset (this desktop) | 960 x 600 | 0.47 M: **+0.005 ms** | 0.28 M: **+0.003 ms** | 0.03 ms |
| a real Steam Deck (published peaks: ~1/7 of the texture rate, ~1/13 of the ALU: ~75 ps) | 960 x 600 | 0.47 M: **+0.035 ms** | 0.28 M: **+0.021 ms** | 0.15 ms |
| the phone, lean cut (~15 ALU more at ~25 ps) | 1608 x 724 | 0.95 M: **about +0.024 ms** | 0.57 M: **about +0.014 ms** | 0.1 ms |
| the phone, full card (100-200 ps, the least certain) | 1608 x 724 | 0.95 M: +0.095 to +0.19 ms | 0.57 M: +0.057 to +0.11 ms | 0.1 ms |

- **On these estimates every bar holds** with the full card on the desktop (4K High at about 40 % of its bar, the Deck
  preset at a sixth) and on a real Deck (about a quarter of 0.15 ms), and on the phone with the lean cut (about a
  quarter of 0.1 ms). The full card on the phone straddles its bar, which is why v2's phone tier sets the cut; the A/B
  says whether it must.
- **v2's cross-check:** its 2,000-shot stress cost about +0.17 ms of transparent pass at 4K High over the old needles:
  about 10 M fragments at 17 ps, about 5,000 render pixels a shot with its core and every fourth floor pool. Its card
  sizes and the 17 ps anchor agree.
- **Folding the layers pays some of it back** (not counted against the bars, which compare the same cards): the core
  card's 28 % of a body card goes, with its blend at about 17 ps a fragment. In the crowd that is about 0.014 ms at 4K
  High, about half the FX card's estimated extra there.
- **The phone's row is the least certain:** no per-fragment number of the fast unlit shader exists on the Adreno 650.
  v2's own measure is the better anchor: its 2,000-shot stress at phone lean drew the transparent pass in 0.209 ms in
  the old look and 0.226 in the style. If the shots' cards are S of that pass, the full FX card adds at most about S
  (its reads double) less the core layer's share. The lean cut adds only its ALU (the same reads).
- **Polar** cards add about 20 ALU more, on the few cards that turn.
- **The VFX gallery's camera** stands at 0.55 of the game's distance, so its cards are 3.3 times the area (P about
  18,000-30,000): a bench or capture there scales P by (its render pixels a cell / 76.8)^2.

### The benches

1. **The renderer's frame bench**, new modes beside 0.27.1's fire: `fx-off`; `fx-plain` (the same cards, one a shot,
   on the fast unlit shader); `fx-layers` (v2's style today: per shot a body card and a core card at 28 % of its area,
   fast unlit, premultiplied); `fx` (one FX card a shot: two frames blended, the noise scrolled and offset by a w per
   card, erosion with a band); `fx-polar`; `fx-lean` (the post bit).
   By default the crowd, **1,500 cards at P = 2,000**; with `+near`, **300 cards at P = 6,000**. The cards are sized
   from v2's 76.8 render pixels a cell at the `4k` preset, and the bench prints their fragments, so that a result
   scales to other sizes. At `4k` (v2's 4K High), the Deck preset and `4k-native`; 90 rounds of 8 frames, the windows
   interleaved and run twice (the second reversed), under the machine's perf lock; the cost log's `transparent_ms`,
   each round's difference (`fx` - `fx-plain` is the bars' extra, `fx` - `fx-layers` the net against today's look), its
   median and a 90 % bootstrap interval, as 0.27.1 did.
2. **v2's `tools/gpu_cost.py`** on its fight and its 2,000-shot stress, the layered style against the FX style, GPU
   frame and transparent pass medians over 600 frames: at 4K High and the Deck preset (this desktop); on a real Steam
   Deck (its bar 0.15 ms; over it, the Deck tier sets the lean bit); on the phone (Xiaomi 12X, Adreno 650) at phone lean
   with `BTBH_GPU_SCENE_LEAN_FX=0` and `=1` (the full and the lean card, one build).
3. **The phone's compiles:** an FX pipeline's compile time, full and lean, with 0.27.0's pipeline cache cold and warm;
   and, if the Mac session can, their registers from Qualcomm's compiler (RFC 0022's way).

## Tests

- **`btbh_gpu_fx_card_test`** (new, CPU, on a header of the FX math as `btbh_gpu_particle.h` is for the lit particle):
  the frame and its blend from z (the wrap at n, a negative z, a NaN, the 1/4096 step, z past 4,096); the ramp's u on
  texel centres and its row's v; the noise offset in double against float at `surface_time` 36,000 s; custom w's offset
  (w, frac(1.618 w)) and its NaN, infinity and 0; the polar mapping and its gradient against finite differences,
  continuous across the seam, with w's offset after it (the gradient unchanged by w); the grid's derivation (columns
  and count 0); every parameter rule and its message; the block's layout and size.
- **`btbh_gpu_scene_fx_card_smoke`** (new, GPU; with a `_runs_verify` run; in `check.ps1`'s and `check.sh`'s GPU lists),
  each check against the CPU's reference:
  - the ramp: a known texture and ramp, every blend (premultiplied, additive with and without transparency, straight
    alpha, multiplied over a light floor), rows 0, 1 and the last, a row of 1.5, a row out of range, an instance colour
    of 3 (HDR), a NULL ramp (grey), a ramp made sRGB and one made `REPEAT` (r = 1 stays the hot end);
  - erosion: a G gradient at t = 0 (to the byte as no erosion), 0.5 (the line within a pixel of the CPU's), 1 (nothing
    drawn), a NaN t; the band's width and gain; the edge's fade;
  - the flipbook: a 2 x 2 grid of distinct frames at z = 0, 1.5 and 3.5 (frame 3 into frame 0), a 3-frame loop in a
    2 x 2 grid, a grid in a corner of a larger atlas (`uv_offset`, explicit columns), z NaN and negative;
  - the scroll: the offset at a given `surface_time`, against the CPU's;
  - custom w: w = 0 to the byte as without it (no noise tap on a batch without scroll or polar); w = 0.25 and 0.7 the
    noise moved by the CPU's offset, with and without scroll, with polar (after the mapping, before the wrap); two cards
    on one frame at one threshold with different w eroding apart; the mip the same as at w = 0 (the offset moves no
    gradient: a still card's pixels against the CPU's shifted reference); a NaN and an infinity as 0;
  - polar: across the seam no line (each pixel against its neighbours within the noise's own gradient), the centre
    without a NaN on any backend;
  - with `SOFT_FADE`: the fade against 0.27.1's curve, and the pixels it leaves whole as without the bit, to the byte;
  - `IN_VOLUMES` and `BEFORE_VOLUMES` with analytic volumes; two views through `present_views`;
  - static, skinned and lifted cards;
  - the cover bits ignored (0 px); under additive cascades with `KEEP_HBAO`, without it, and non-additive: the same
    card; the cascades' field the same with the card as without it (never a source);
  - FSR 3: the reactive mask equal to the final alpha times the scale (read back), and `reactive_mode` NONE;
  - every refusal, by present and by prewarm, naming the batch and the field;
  - the lean cut: its reference (frames snapped, the noise still, w ignored), a card using nothing it drops within
    1/255 of the full card, the bit on a frame without FX cards 0 px, `BTBH_GPU_SCENE_LEAN_FX` both ways;
  - the prewarm: FX templates (full and lean, soft, volumes, temporal), then their frames make 0 pipelines and 0
    shaders; a frame without FX cards makes and opens nothing new;
  - a missing FX file fails the FX card's present, naming it; frames without FX cards are unaffected;
  - runs: two equal FX batches in one run, a different ramp parting them, the `_runs_verify` run 0 mismatches.
- **`btbh_gpu_scene_order_test`:** the enum, the post bit, the macros, the sizes and offsets.
- **`btbh_gpu_scene_flags_smoke`:** post bit 6 accepted, bit 7 refused.
- **The shader reflection test:** the eight files' samplers (3, 4, 8, 9) and blocks (2, 3, 3, 4); their MSL gives every
  texture, sampler and buffer its own index.
- **Identity:** "Identity", 1 to 6.
- **Platforms:** Windows/Vulkan runs all of it here. The Mac runs `check.sh` (the eight metallibs compiled, the smoke's
  Metal path, the polar centre under fast math) and the Swift suite. Linux, the Deck and the phone through v2.

## Compatibility

- **Versioning:** minor (0.28.0): an enum value and a post bit, as earlier releases took them; no struct grows.
  `COUNT` goes from 13 to 14; a host that used `COUNT` as a past-the-end value is refused at 14 as it was at 13.
- **Shaders:** 8 new files (127); the fast unlit shader's source gains `#if` parts, its outputs and its siblings' stay
  byte for byte. A host built against 0.28.0 run on an older library is refused loudly (variant 13 past `COUNT`, bit 6
  unknown) instead of drawing the noise as colour.
- **Be The Bullet Hell v2:** nothing changes until it opts in. To adopt: bump the pin; its `build_shaders.py` reads
  CMake's list and builds the eight files (all make metallibs: nothing new for `NO_METALLIB`); bake its FX atlases (r a
  shape per cell, g one tiling noise over the whole texture at the cards' aspect, a the coverage) and its palette ramp;
  replace the body and core layers with one FX card, a w per card; set the post bit on its phone tier (and on the
  Deck's if a real Deck measures over 0.15 ms); prewarm its FX kinds.
- **Be The Bullet Hell (v1, Swift):** nothing; the enum's case and the `fx_card` surface are there if it wants them.
- **CHIMERA, Tyrian3D:** nothing.

## Alternatives

| Alternative | Why not |
| --- | --- |
| **A flags2 bit** (`FLAGS2_FX`, the soft fade's way) | Its last bit; "honoured where the fast unlit shader draws" leaves the cascades' scene shader drawing the noise as colour, unless the bit breaks its own rule; surface `NONE`'s parameters would gain a meaning under a bit; the other variants' exclusions become refusals. See "A surface variant, not a flags2 bit" |
| **A branch in the full scene shader** (as `DISSOLVE`) | v2 keeps its cards on the fast unlit shader for cost; the full shader on 1,500 cards is the wrong price |
| **The ramp at a new register** (t3, keeping the emission) | A third read beyond the request's two; the volumes' and the distance's registers would move in the FX files. An FX card has no use for an emission |
| **The ramp through the texture's own sampler** | Under `REPEAT` (v2's textures) r = 1 blends into r = 0's colour at the core. The renderer's clamped sampler makes one rule |
| **Refuse a NULL ramp** | A failed load would fail frames; a grey card shows the bug and keeps the frame |
| **Erosion as alpha-to-zero** | Exact too, but blends and reads the ramp for every eroded fragment, needs a case per blend, and gives the same reactive mask when the mask is from the final alpha. Its one gain, marking eroded pixels from the coverage before erosion, is a later option if FSR 3 trails show |
| **The band as a second ramp read** (the hot end) | One read more; moving the coordinate toward 1 does it in one |
| **The noise tap in the current frame's cell** | The filter reads the neighbouring cell across a cell's edge (a seam in a scrolling or polar noise), and the noise would jump at frame changes. The whole texture's G wraps cleanly |
| **A noise texture of its own** (the normal texture's field) | Independent tiling and scale, but another binding and texture; v2 put the noise in G. The field stays free on an FX card for a later phase |
| **Custom w unread** (the request and the draft) | v2's answer 3: crowds of shots and hits start at one threshold and one frame, and the frame alone leaves same-frame cards eroding alike. w now offsets the noise |
| **A frame offset per instance alone** (z) | The same: cards on one frame read one noise |
| **The non-polar gradients for polar cards** | Seam-free and about 10 ALU cheaper, but one to two mips off near the rim and aliased at the centre. Kept as the fallback if polar cards cost too much |
| **The host draws a plain fast unlit card on the lean tier** (v2's first idea, "or else the lean tier draws a plain fast-unlit card with the ramp's body colour") | Rejected by v2's preference (one draw path). Its trade-offs: v2 keeps two draw paths per effect and picks one per tier; the plain card needs colour textures or a second atlas (the FX texture's channels aren't colours), and the body colour a lookup on the CPU; v2 prewarms two kinds per tier; the renderer adds nothing (no files, no pipelines, identity trivial). The renderer-side cut costs four files and a pipeline set, and keeps v2 to one path, one texture and one prewarm per kind |
| **The lean cut as a uniform switch in the FX files** | No new files, no second set, a tier switch free; but on the Adreno a branch never taken still costs its registers (RFC 0022: 7 ms in a small shader). Worth measuring beside the files in the phone's A/B; the files are the safe default |
| **The lean cut tied to `LEAN_SCENE_SHADERS`** | No new bit, but one choice would set the other: v2 may need the cut without the lean scene shaders, or the reverse |
| **A per-batch lean bit** | flags2's last bit, for what is a frame's choice |
| **The lean cut with one body colour** (v2's words) | The same two reads as the lean cut with the ramp, and the card loses its hot core. A further cut if the phone shows the ramp read matters |
| **Refuse skinned and lifted cards** | They cost no file and no pipeline until used; auras on bodies and zones on heightfields are v2's packages B and C |
| **FX cards as cascade sources** (the source pass drawing the ramp's colour) | A source variant to write and test; v2's cards are receivers, its floor light decals and explicit emitters (decision 4) |

## Decisions (v2, 2026-12-03)

v2 accepted the draft's design points first (relayed by the coordinator): among the seven, the slots as this RFC places
them, a surface variant rather than a flags2 bit, and the refusals of the combinations. On the phone's fallback it
preferred the renderer-side option, chosen per tier through a post flag, so that it keeps one draw path for FX cards on
every tier: adopted as `BTBH_GPU_SCENE_POST_LEAN_FX_CARDS`, with the host-drawn plain card under "Alternatives".

It then answered the six open questions (`D:\btbh-checks\n40-vfx-style\rfc0026-answers.md`, on `78f6b2dc`):

1. **The budget** is the FX card's extra cost over the same cards on the fast unlit shader, not their whole cost. The
   Deck's 0.03 ms was the Deck preset on this desktop (RTX 3070 Ti, a 1280 x 800 window): no v2 number so far is from a
   real Deck. **A real Deck's bar is 0.15 ms extra at the Deck preset's render size;** if it measures over, the Deck
   tier sets the lean cut's post bit too, a choice per tier. "Cost" is restated against these bars.
2. **The cards' size** at 4K High (2560 x 1440 rendered): a cell at v2's camera is 76.8 render pixels. A comet's body
   card covers about 5,600 (kinetic) to 8,700 (fire), about 6,000 on average; the core card it folds in is another
   28 % of that. In a crowd (any 1,500-card scene) the tails drop to 0.6: P about 2,000-3,100. **Bench at P = 2,000 for
   1,500 cards and P = 6,000 for a few hundred** ("The benches": 300 with `+near`). v2's cross-check: the 2,000-shot
   stress cost about +0.17 ms of transparent pass at 4K High, about 10 M fragments at 17 ps, about 5,000 render
   pixels a shot with its pools. The VFX gallery's camera is at 0.55 of the distance: 3.3 times the area.
3. **Custom w is read now,** as a per-instance offset of the noise: w not 0 takes the noise tap, moved by
   (w, frac(1.618 w)) texture widths before the wrap. Crowds of shots and hits start at one threshold, and a frame
   offset alone leaves same-frame cards eroding alike. As specified here: w = 0 is no offset (and no tap where nothing
   else asks for one); the offset comes after the polar mapping and before the wrap; it moves no gradient ("Scroll and
   polar"). The lean cut has no noise tap, so it ignores w.
4. **Never a cascades source: fine.** v2's unlit cards are receivers, not sources (v2-platform's `rc_role`); no style
   card is a source; its shots' and gems' light comes from explicit emitters, the street's from decal pools.
5. **The lean cut keeps the full ramp per pixel: agreed.** It keeps the hot core, the style's first balance rule (only
   the core nears white).
6. **One tiling noise in G over the whole texture suits v2:** a tileable noise per family atlas, independent of the
   shape cells, authored at the cards' aspect (the tails are 2:1); no per-cell noise. The polar mapping on the frame's
   centre is what rings and sigils need. A noise scale (tiles across a card) is welcome later, not needed for 0.28.0
   ("Phases").

**The departures from the request,** confirmed: (a) the cover bits and `KEEP_CASCADES_LOOK` ignored on an FX card (its
cards never take the city's cover; only its weapon beams use `KEEP_CASCADES_LOOK`, and they stay plain fast unlit
cards); (b) never a cascades source.

No question is open. The implementation starts once 0.27.1 (the soft fade) is on master.

## Phases

One phase, for 0.28.0, after 0.27.1 is on master. Later, each only if v2 asks: a noise scale (tiles of the noise
across a card; v2 would welcome it, not needed for 0.28.0), FX cards in the particle transmittance map, FX cards as
cascade sources, a noise texture of its own, marking eroded pixels in the reactive mask.
