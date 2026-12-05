# RFC 0028: A dithered height fade in the opaque pass, so the kaiju shows through the tops of tall buildings

- **Status:** Accepted by v2 (2026-12-05): all ten defaults, the `EQUAL` correction included ("Decisions (v2,
  2026-12-05)", before "As built"). Built for 0.31.0 on `feature/0.31.0-height-fade`.
- **Requested by:** Be The Bullet Hell v2, for its owner, on 2026-12-05, for a new camera mode, "Behind buildings: Above
  kaiju": fade only what stands at or above the player kaiju's highest point, so that only tall buildings' upper parts
  fade, precisely. v2's proposal: a batch flag; per instance a height H (custom y) and an amount F (custom z); a 4 x 4
  Bayer discard on the screen pixel at or above H, ramped over a band B up to F x (1 - A), A a least opacity; the kit's
  prepassed chunks cut in the prepass and dropped by the opaque pass's `LESS_EQUAL`; landmarks cut by a discard variant;
  shadows whole; FSR 3 and the TAA to resolve the dither. The shape was left to the renderer.
- **Affects:**
  - Be The Bullet Hell v2 adopts it (opt-in, per batch and per instance).
  - Be The Bullet Hell (v1, Swift), CHIMERA and Tyrian3D change nothing.
  - Additive: flags2 bit 7 (`BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE`, the byte's last), prewarm bit 2, a `HAS_` macro;
    under the bit `surface_parameters1.z` and `.w` gain a meaning. No struct grows; the batch keeps its 288 bytes.
  - Shaders: 16 new files, from 130 to 146, all with metallibs (121 to 137). The 130 existing outputs stay byte for
    byte.
- **Issue:** none yet.
- **Depends on:** nothing. Drafted from `release/0.30.0` at `4eed6f3a` on `feature/0.31.0-height-fade`; line numbers are
  that commit's. `scene.c` is `src/gpu/btbh_gpu_scene.c`, `btbh_gpu.h` is `include/btbh_gpu/btbh_gpu.h`, `model.vert`
  and `model.frag` are `shaders/gpu/production_model.vert.hlsl` and `.frag.hlsl`, `surface.hlsli` is
  `shaders/gpu/production_surface.hlsli`.

## Summary

- **A flags2 bit, two parameters, two custom floats.** `BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE` (bit 7) turns it on;
  `surface_parameters1.z` is the band B (world units) and `.w` the least opacity A; each instance's custom y is the
  height H and custom z the amount F. The batch has no free field that saves the bit: its one spare byte is the next
  flags byte either way, and the parameter slots can carry the numbers but not the switch ("The switch").
- **The rule.** A fragment whose world y (lifted, before the curvature: what the fragment shaders already receive) lies
  at or above H is cut where `s = F (1 - A) saturate((y - H) / B)` exceeds its pixel's place in a 4 x 4 ordered
  pattern on the render target's pixels: SHATTER's coverage pattern (`btbh_surface_coverage_visible`), unchanged. A
  share s of the pixels, to the nearest 1/16, then shows what is behind, the same pixels every frame. Below H the batch
  draws as without the bit, depth included.
- **Two paths, picked per batch and frame:**
  - **Prepassed** (DEPTH_PREPASS, and the prepass runs: v2's High and Medium). The prepass cuts, with a new depth-only
    fragment shader (`production_prepass_fade.frag`); the opaque pass then draws the batch at **`EQUAL`**, writes off,
    with today's scene files. v2's working assumption that `LESS_EQUAL` drops the cut fragments doesn't hold: a cut
    fragment lies in front of the depth the prepass left there, and `LESS_EQUAL` lets it through ("`LESS_EQUAL` doesn't
    drop them").
  - **Not prepassed** (Low, the Deck preset, the phone, Metal until RFC 0016's gate, `BTBH_GPU_SCENE_PREPASS=0`, a
    landmark without the bit). The scene shader cuts, in the one discard it has (`model.frag` 2995-2999), in fifteen
    `_fade` variants of the files a faded batch can reach.
- **Early depth testing.** The scene files discard already (the alpha cut), which keeps every depth-writing opaque
  draw's test late today (RFC 0016, "Phase 1 as built", item 7), so the fifteen variants change no draw's class. The
  one new discard on a depth-writing draw is the prepass's, for faded draws only; prepassed faded batches keep the
  early test in the opaque pass (`EQUAL` without writes, no fade code).
- **Rules:** a faded batch keeps the prepass's rules with or without it (opaque, depth `LESS`, no stencil,
  `alpha_cutoff` 0, no `dug_by`, not DISSOLVE or SHATTER, not skinned), and nothing else on it may read custom y or z.
  Refused with `BTBH_GPU_INVALID_ARGUMENT`, naming the batch; the prewarms drop the bit instead.
- **Whole elsewhere:** the sun's and the spot's shadow maps and the cascades' material sources draw a faded batch
  whole. Whatever reads the opaque pass's results (SSAO, HBAO, SSR, the volumes, the fog, the motion, FSR 3) sees at a
  cut pixel what is behind it.
- **FSR 3 and the TAA** anti-alias a stable pattern but don't blend it into a soft fade; a debug switch turns it with
  the frame for v2's look test (question 5).
- **Identity:** a host that never sets the bit gets 0.30.0's shaders (130 outputs) and frames to the byte, opens no new
  file and makes no new pipeline.
- **Cost:** about a dozen ALU per faded fragment. Prepassed, a late depth write in the prepass for faded draws and an
  opaque pass that shades each pixel once as before; otherwise, at a cut pixel, the faded surface's shading up to the
  discard and what now shows behind it. On the phone that can reach milliseconds for a large faded area ("Cost").

## Need

v2's new camera mode keeps the camera above and behind the player's kaiju, where tall buildings hide it. The owner
wants only what stands at or above the kaiju's highest point to fade: the street-level city stays solid and readable,
only the tops of tall buildings go see-through, and the line sits at the kaiju's height exactly.

Nothing today fades part of an opaque batch:
- `transparency_enabled` moves the whole batch into the transparent pass: no depth, no shadow (`btbh_gpu.h` 1490), no
  prepass, blended in the batches' order.
- DISSOLVE erodes whole instances with a rim (custom x, y, z), and the prepass refuses it.
- SHATTER's coverage cut (the ordered pattern this RFC reuses) comes with its collapse: the vertices move and custom y
  is its time.
- `alpha_cutoff` cuts by the albedo's alpha against one threshold a batch, with no height, and the prepass refuses it.

v2 accepted five working assumptions with the request: the flag (bit 7, or a field that spares it); H against the
lifted world y before the curvature; the kit cut in the prepass and dropped by `LESS_EQUAL`, landmarks by a discard
variant; a 4 x 4 Bayer pattern on the screen pixel; shadows ignoring it. This design keeps 1, 2, 4 and 5 and corrects
3's first half.

## Design

### What the code does today

**The vertex stage.** `model.vert` (every static scene vertex shader: `_detail_table`, `_lift` and
`_detail_table_lift` are it with defines) places a vertex by the instance's matrix and the wind (159-174), lifts it
under `BTBH_HEIGHT_LIFT` (222-236: `world_position.y += height_lift.x`), and bends only the clip position by the
curvature (272: `btbh_world_bend`; the previous position likewise, 312). The fragment shaders receive the lifted,
unbent position as `world_position` (TEXCOORD2, 331) and the custom floats as `instance_custom` (TEXCOORD5, 334), y and
z bit for bit (`btbh_instance_custom` turns only a NaN in x into 0: `surface.hlsli` 338-343). The skinned shader does
the same (`production_animated_model.vert.hlsl` 193, 255, 258). So the fragment stage already has y, H, F and its pixel
(SV_Position): **no vertex shader changes**.

**The scene shader's one discard.** `model.frag` discards in one place, after the last derivative:
`albedo_sample.a < alpha_cutoff || dug || btbh_coverage_cut` (2995-2999). Every scene fragment file is `model.frag` with
defines (the 2D-shadow and unshadowed siblings, the cascades' `_rc*`, the cover's `_cover*`, the lean `_lean*`), so all
fifteen carry it. With depth writes on, it keeps the opaque pass's depth test late: the prepassed opaque pass gained
16 % with writes and 44 % without (RFC 0016 item 7; the comment at `scene.c` 604-606).

**The pattern.** SHATTER's coverage cut (`model.frag` 383-384, 530-535) asks
`btbh_surface_coverage_visible(coverage, pixel)` (`surface.hlsli` 362-370): a 4 x 4 Bayer matrix on the pixel's two low
bits, thresholds (k + 0.5) / 16, a pixel kept where the coverage reaches its threshold. The fade calls it as it is.

**The prepass.** `btbh_gpu_scene_encode_prepass` (`scene.c` 16249-16442) draws each prepassed batch with its own static
vertex shader and the host's `production_shadow_fast.frag`, which is empty (`btbh_gpu_scene_ensure_prepass_pipeline`,
13886-14036, loads it with no resources, 13961-13971, into a pipeline at `LESS` with writes, 14022-14024). The opaque
pass then draws a prepassed batch from `BTBHGPUScenePrepassPipelines.opaque` (598-615; the lean frames' from
`BTBHGPUSceneLeanPipelines.prepassed`, 643-652), made from a copy at `LESS_EQUAL`
(`btbh_gpu_scene_opaque_pipeline_batch`, 11755-11770) without depth writes (`btbh_gpu_scene_create_model_pipeline`,
2622-2629), picked at 20655-20700, and pushes its cut-off as -FLT_MAX so the scene shader's discard can't leave a hole
(20551-20559).

**Alpha cuts and the prepass.** No prepass draw discards today. A present refuses DEPTH_PREPASS on every batch whose
fragments are cut, `alpha_cutoff` above 0, `dug_by`, DISSOLVE and SHATTER ("the depth-only pass would write them solid":
`btbh_gpu_scene_prepass_problem`, 7378-7412, named at 7533-7540). Those are "a batch the prepass can't draw" of
`BTBH_GPU_SCENE_HAS_PREWARM_DROPS_PREPASS`: the prewarms drop the bit and prewarm the batch unflagged
(`btbh_gpu_scene_prewarm_internal`, 22974-23058). The fade is the first cut the prepass makes.

**The batch's room.** flags2's bits 0-6 are taken (`btbh_gpu.h` 1582-1804: bit 6 the soft fade); bit 7 is the last.
The one spare byte is `ssao_reserved[0]` (byte 255; `Tests/btbh_gpu_scene_order_test.c` 26-31). On an opaque batch
`surface_parameters1.z` and `.w` are read by no shader for NONE, GLITTER_STATIC, WATER, GLITTER, RIM and GLINTS
(`model.frag` 405-792): PIXEL_WATER reads all of `surface_parameters1`, ICE both vectors, and SHATTER's wind
`.yzw` (`surface.hlsli` 308-331). Both are pushed already, to the fragment block (`model.frag` 251; `scene.c`
20573-20577) and in the prepass to the vertex block (16383-16384).

### The rule

For a fragment of a faded instance, with y its `world_position.y`, H = custom y, F = custom z,
B = `surface_parameters1.z` and A = `surface_parameters1.w`:

```hlsl
// shaders/gpu/production_height_fade.hlsli (new); its C copy is src/gpu/btbh_gpu_height_fade.h (new), as
// btbh_gpu_height_lift.h is the lift's.
bool btbh_height_fade_cut(float2 pixel, float y, float4 custom, float2 band_least, uint phase)
{
    // A NaN H or F cuts nothing (tested on the bits: Metal compiles with fast math).
    if (btbh_is_nan_bits(custom.y) || btbh_is_nan_bits(custom.z)) return false;
    const float r = band_least.x > 0.0f ? saturate((y - custom.y) / band_least.x) : (y >= custom.y ? 1.0f : 0.0f);
    const float s = saturate(custom.z) * (1.0f - band_least.y) * r;
    // phase: 0, or the frame's offset under BTBH_GPU_SCENE_HEIGHT_FADE=temporal ("The pattern under FSR 3").
    return !btbh_surface_coverage_visible(1.0f - s, pixel + float2(phase & 3u, phase >> 2u));
}
```

- **Below H** r and s are 0 and nothing is cut: the batch draws as without the bit, depth included. The band starts at
  0 at H and reaches F (1 - A) at H + B. B 0 is a hard edge at H.
- **The steps:** each 4 x 4 block cuts round(16 s) of its pixels (an exact half step keeps its pixel). v2's A = 0.2 at
  F = 1 cuts 13 and keeps 3: 0.1875 shows, for the 0.2 asked. Across the band s climbs through up to 13 steps; v2's
  0.15 cells is about 12 render pixels on a wall facing the camera at its 4K High camera (76.8 render pixels a cell).
- **The pattern** is SHATTER's, with `1 - s` as the coverage: the pixels SHATTER drops first as its coverage falls are
  cut first (any Bayer order spreads the cut as evenly). Its index is the render target's pixel, which the jitter
  doesn't move. (The draft said "in reverse order: the pixels SHATTER keeps longest are cut first"; the code above was
  always this, and the build is the code: see "As built".)
- **Out of range:** F is clamped to 0..1; H +infinity cuts nothing, -infinity cuts the whole instance by F (1 - A).

### The switch: a flags2 bit, its numbers in `surface_parameters1`

v2 preferred a field or a per-batch mode that spares the last bit. What the batch has:
- **`ssao_reserved[0]`**, its last spare byte. Spending it now or bit 7 now leaves the next batch flag the same eight
  bits: bit 7 and then this byte as a third flags byte, or this byte's other seven and then bit 7. The convention
  (`flags`, then `flags2`, each took a reserved byte when the one before was full) says bit 7 first.
- **Its padding** (a byte after `reactive_mode`, four after `material_slot`): not a field, and not reliably zero in
  hosts (a field-by-field fill, bindgen's padding).
- **`surface_parameters1.z` and `.w`** (above): free on every opaque surface but PIXEL_WATER and ICE. Good for the two
  numbers. Not for the switch: an opaque batch may hold anything there today (a template copied from PIXEL_WATER keeps
  its water's blue in `.z`), so "B above 0 turns it on" would move today's batches to new pipelines and cut them by
  custom y and z, which other hosts use for other things.
- **`alpha_cutoff`'s negative range** on a prepassed batch: refused for every batch already (`scene.c` 7203-7205), and
  it would tie the fade to the prepass.
- **`BTBHGPUSceneLighting.reserved` and `secondary_reserved`** (`btbh_gpu.h` 1913, 1917): a band and an opacity per
  frame, where v2 asked per batch, in the lighting struct.
- **A surface variant:** a batch has one, and a faded building keeps its own (RIM, GLINTS, WATER).

So **bit 7 is the switch** (question 2), and the next batch flag opens `ssao_reserved[0]` as `flags3`. B and A take
`surface_parameters1.z` and `.w`, refused on PIXEL_WATER and ICE.

### Two paths

#### `LESS_EQUAL` doesn't drop them (v2's assumption 3, checked)

The prepass writes, at each pixel, the nearest kept depth of the prepassed batches; where it cut a fragment of a faded
building, the depth there is what lies behind it (another prepassed surface, or the clear, 1). In the opaque pass the
faded batch's fragment at that pixel is nearer than that depth, so `LESS_EQUAL` passes it: the scene shader shades the
building there after all, without writing depth. If what lies behind is drawn before it in the opaque pass, the
building paints over it; if after, the later surface paints over the building (it tests against the prepass's farther
depth). Either way the pixel's depth stays what lies behind, under the building's colour where it won: SSAO, the fog,
SSR and FSR 3 would read a depth that isn't the pixel's surface. `LESS_EQUAL` drops only what lies behind the depth.

**`EQUAL` drops them.** A kept fragment of a prepassed batch is either the nearest at its pixel, and then the depth
there is its own (the prepass wrote it, and the opaque pass computes the same: RFC 0016's invariance, the same vertex
shader file, input and blocks in both passes), or lies behind, and then both compares fail. So `EQUAL` passes it
exactly where `LESS_EQUAL` does, and a cut one, in front of what is there, fails. Then the scene shader needs no discard
for prepassed batches. The renderer has the precedent: the phone TAAU's silhouette pass draws with the opaque pass's
vertex shaders at `EQUAL` without writes (`scene.c` 14061-14066: "back faces and alpha-cut holes fail EQUAL anyway").

`EQUAL` and `LESS_EQUAL` differ for a kept fragment in two cases, both documented in the header:
- **An ULP:** where the opaque pass computes a depth an ULP nearer than the prepass's, `LESS_EQUAL` shades and `EQUAL`
  leaves a hole (RFC 0016 chose `LESS_EQUAL` for this, item 7). The hole finder (`BTBH_DEBUG_PREPASS=1`) shows it
  magenta; NVIDIA holds the invariance (RFC 0016 item 10), RADV and Metal are its open gates (item 15).
- **A farther write before it:** an opaque batch drawn earlier in the opaque pass with a compare that passes a farther
  depth (`ALWAYS`, `GREATER`, `GREATER_EQUAL`, `NOT_EQUAL`) and depth writes leaves a farther depth over the faded
  building's kept pixel; `LESS_EQUAL` lets the building draw over it, as without the prepass, and `EQUAL` doesn't
  (question 7). Exact ties behave as at `LESS_EQUAL`.

#### The prepassed path

- **The prepass** draws a faded batch with `production_prepass_fade.frag` in place of `production_shadow_fast.frag`:
  SV_Position, `world_position` at location 2 and `instance_custom` at 5 (explicit `[[vk::location]]`, as
  `production_rc_material_source.frag` reads `model.vert`'s outputs at its lines 28-36), and one fragment block (b0,
  space3: B, A, the phase), pushed at a run's start. It discards the cut fragments; nothing else in the pass changes.
- **The opaque pass** draws the batch from a copy at `EQUAL`, writes off, with today's files (plain, cover, cascades,
  lean), its cut-off at -FLT_MAX as today. It shades what the prepass kept.
- **The finders:** `BTBH_DEBUG_PREPASS=1` shows a hole magenta as before; a cut pixel isn't one (the prepass didn't
  cover it), but where the sky is behind a faded top the finder's magenta shows through the cut pixels, as it shows the
  sky. `BTBH_DEBUG_PREPASS=2` leaves faded batches at `EQUAL` without writes: an `EQUAL` draw can't erode.

#### The other path

- **The scene shader cuts.** Under `BTBH_HEIGHT_FADE` the discard at `model.frag` 2996 gains a fourth term,
  `|| btbh_height_fade_cut(input.pixel_position.xy, input.world_position.y, input.instance_custom,
  surface_parameters1.zw, phase)`: after the last derivative, so the shading's derivatives stay valid (379-382), and
  still one discard.
- **The draw** keeps the batch's `LESS` with depth writes, from a fade set the prepassed set's shape.
- **Who takes it:** a faded batch without DEPTH_PREPASS, or with it on a frame whose prepass ignores it
  (`BTBH_GPU_SCENE_PREPASS=0`). For v2 today: Low and the Deck preset (`CONSUMERS.md`: the prepass "on High and Medium,
  off on Low and the Deck preset"), the phone (Low, lean), Metal (RFC 0016's gate keeps the prepass off there until the
  Mac's `check.sh` passes its smoke), and any landmark it doesn't prepass (`CONSUMERS.md` lists landmarks and set pieces
  among the flagged since 0.20.0; the request says landmarks have none: they fade either way).
- **Both paths cut the same pixels:** one include, one rule, the same varyings. The smoke holds them equal to the byte
  on this desktop; a platform that computes y differently in the two pipelines could differ in a pixel whose s lies
  within an ULP of a step.

### Early depth testing and the files

The fade lives only in files that only faded batches take. For each file a faded kit or landmark batch can reach:

| Today's file | Its fade file | Taken |
| --- | --- | --- |
| `production_shadow_fast.frag` | `production_prepass_fade.frag` | prepassed: the prepass |
| `production_model.frag` | `production_model_fade.frag` | otherwise: sun and omni shadows |
| `production_model_2d_shadows.frag` | `production_model_2d_shadows_fade.frag` | sun only |
| `production_model_unshadowed.frag` | `production_model_unshadowed_fade.frag` | unshadowed |
| `production_model_rc*.frag` (3) | `production_model_rc*_fade.frag` (3) | the cascades |
| `production_model_cover*.frag` (6) | `production_model_cover*_fade.frag` (6) | a cover layer on |
| `production_model_lean*.frag` (3) | `production_model_lean*_fade.frag` (3) | a lean frame |

(`btbh_gpu_scene_variant_fragment_shader_path`, `scene.c` 4575-4680, and `btbh_gpu_scene_lean_file_name`, 4682-4691,
pick today's files; the fade files are their siblings beside the host's fragment shader, and the prepass's beside its
fast shadow fragment shader.)

- **Not reached:** the fast unlit file and its soft, volumes and FX siblings, the lit particle's, the refraction (the
  transparent pass: a faded batch is opaque); the skinned vertex shader (refused); the shadow, transmittance and
  cascade-source files (whole by design). An opaque unlit batch draws with the scene files (unlit is a uniform mode),
  so with the same fifteen. No vertex shader is new.
- **Shaders: 130 before, 146 after** (16 in `BTBH_GPU_SHADER_SPECS`, `CMakeLists.txt` 261-423). **Metallibs: 121 to
  137**: the exclusions (775-784) are FSR 3's six passes and the phone TAAU's three, none of the sixteen. Each makes
  SPIR-V, MSL and reflection: the shader folder goes from 393 files to 441 with the three assets.
- **Each draw's depth test:**
  - unflagged: unchanged (no new file or pipeline);
  - faded, prepassed: the prepass's draw gains a discard with depth writes, so its write goes late (the coarse test may
    stay early where the GPU keeps it with a discard); its opaque draw is `EQUAL` without writes and no fade code, so
    its test stays early, as a prepassed draw's is today;
  - faded, not prepassed: the scene files' discard was there, so its test is late as today; one more term.
- **The prewarm:** a faded template makes, in place of its pipelines on its path, the same number of fade ones ("The
  pipelines and the prewarm"); with bit 2 its unfaded ones too.

### The pipelines and the prewarm

`BTBHGPUSceneHeightFadePipelines` (new), made with a runtime's first faded batch or a prewarm with one, so a host that
fades nothing holds none:
- `prepass[4][3]`: `production_prepass_fade.frag` by prepass kind (`btbh_gpu_scene_prepass_kind`) and cull: 12.
- `equal[2][4][3][8][3]`: today's files at `EQUAL` without writes, the prepassed set's shape (cover, vertex shader,
  shadow set, colour target variant, cull): 576.
- `faded[2][4][3][8][3]`: the fade files at `LESS` with writes, the same shape (the rules fix the blend, the depth and
  the stencil): 576.
- The lean twins of `equal` and `faded`, `[4][3][8][3]` each: 288 and 288.

1,740 pointers, about 14 KiB. The lazy creation log names them `depth=eq` and `fade`.

- **Prewarm:** a faded template makes the pipelines its path takes: prepassed, the fade depth-only one and the `EQUAL`
  ones in place of the plain depth-only one and the `LESS_EQUAL` ones; otherwise the fade files' in place of the `LESS`
  ones. `BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS` (bit 2, question 6) also makes its unfaded ones, so the
  mode's toggle creates nothing; with `PREWARM_PREPASS_BOTH_VARIANTS` a prepassed faded template also makes its
  unprepassed fade ones. A template the fade refuses has the bit dropped, as DEPTH_PREPASS's is.
- **Runs:** the bit joins the shared run key's apart bits (`scene.c` 7691-7692: the shadow pass and the cascades'
  sources draw a faded batch as any other); the opaque key (7759-7771) and the prepass key (7783-7799) compare it. B
  and A are in `surface_parameters1`, which every key compares: keep them on a template faded or not, and a faded
  batch and its unfaded twin continue one shadow run.
- **The cost log:** a frame's line ends with `fade_draws=` (the faded draws, both paths) on frames that drew one.

### Validation

The presents (`present_instances`, `_with_visibility`, `present_views`, `render_to_target` and its `_view` form) refuse
a faded batch with `BTBH_GPU_INVALID_ARGUMENT`, as "GPU scene batch N: flags2 HEIGHT_FADE: ..." (through
`btbh_gpu_scene_refuse_batch`, `scene.c` 7310-7319, after DEPTH_PREPASS's check at 7533-7540, so a batch with both bits
names the prepass for the rules they share), when:
1. the transparent or refraction pass draws it ("only an opaque batch fades: a see-through one shows what is behind it
   already");
2. `depth_compare` isn't `LESS`;
3. it has a stencil (anything but reference 0, `ALWAYS`, `KEEP`, `KEEP`, `REPLACE`);
4. `alpha_cutoff` is above 0;
5. `dug_by` is set;
6. its surface is DISSOLVE or SHATTER ("they read custom y and z and cut their own fragments");
7. its surface is PIXEL_WATER or ICE ("they read surface_parameters1.zw, the band and the least opacity");
8. it is an animated model (`animation_library` or `animation_pose`: question 4);
9. it has `BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT` ("it reads custom y and z");
10. its `world_detail` or `world_detail_table` is seeded by custom y or z (`seed_component` 2 or 3) and draws (a
    detail with a texture, a table with `map_layers`: only those read the seed; as built);
11. `surface_parameters1.z` (the band) is below 0, or `.w` (the least opacity) outside 0..1 (finite is checked for
    every batch already, 7215-7223).

Rules 2-5 are the prepass's: a faded batch keeps them with or without the prepass (question 3), so a template valid on
High stays valid on Low, and the fade's sets need no depth or stencil dimension. They apply with
`BTBH_GPU_SCENE_PREPASS=0` and `BTBH_GPU_SCENE_HEIGHT_FADE=0` too (the switches ignore the bits, not the batch).

- **The prewarms** drop the bit where a present would refuse it, and prewarm the batch as without it (as 22974-23058
  does for DEPTH_PREPASS and BEFORE_VOLUMES).
- **A missing fade file** fails the present or prewarm that needs it with `BTBH_GPU_INVALID_ARGUMENT`, naming it ("A
  faded batch's fragment shader, <file>, is missing (build the shaders from 0.31.0 or later): <path>", as built: the FX
  card's form, the file's name first), as an FX card's does:
  a solid building would hide, without a word, what v2 asked to show.
- **Allowed:** the cover bits, world details and tables seeded by x or w (v2's seed is w), the height lift,
  billboards, KEEP_ORDER, `INSTANCE_LIGHT_FACTOR` and GLITTER (custom x), lit and unlit, every other opaque surface.

### The lean tier

- **Prepassed** on a lean frame: today's lean files at `EQUAL`, from the lean twin of `equal`.
- **Not prepassed** (v2's phone Low): `production_model_lean_fade.frag`, `_lean_spot_fade` and `_lean_unshadowed_fade`.
  The lean files keep the scene shader's discard (the alpha cut and the dig mask: RFC 0022's list), so the term joins
  it with no new resource: their 8 samplers (7 unshadowed) and their blocks stay; `_lean_spot_fade` writes one colour
  target, as `_lean_spot`.
- The lean tier never falls back to the full shader (RFC 0022), and neither does a faded batch on a lean frame.
- Its cost is the faded area's, and the phone is where it shows ("Cost").

### Skinned batches

The skinned vertex shader passes the same position and custom floats (above), so a skinned batch could fade on the
other path with no new file, its pipelines a dimension of the fade sets. Buildings aren't skinned, and the kaiju is the
reference height. **Refused** (question 4); adding it later costs pipelines, not files.

### The pattern under FSR 3 and the TAA

- **Where it sits:** SV_Position is the render target's pixel; the jitter moves the projection, not the pixel grid.
  In the render-size picture the cut pixels are the same every frame, stable as asked. In the output, FSR 3 (and the
  phone TAAU, and FSR 1 and Lanczos spatially) places each render pixel at its jittered position: the holes move with
  the jitter by under a render pixel.
- **At rest** the accumulation rebuilds the pattern at the output size, its edges anti-aliased: a fine screen door of
  4-render-pixel period (6 output pixels at 4K High's 1.5 x), not a blend. A TAA blends only what changes from frame to
  frame, so "FSR 3 and the TAA resolve the dither" holds for its edges, not for the fade.
- **In motion** the pattern stays on the screen while the building moves under it. The opaque pass writes the batch's
  motion only where it draws, so a cut pixel holds what is behind's; but FSR 3 takes each pixel's motion from the
  nearest depth in its 3 x 3 neighbourhood (its dilation), the building's, so the background seen through the holes is
  reprojected with the building's motion: a slight smear behind a faded top while the camera moves. The opaque pass
  can't mark the reactive mask (the transparent pass's target alone: `model.frag` 3725-3736, `scene.c` 20588-20593).
- **The alternative, a pattern that turns:** the 4 x 4 matrix offset through its 16 places, one a frame, so each pixel
  is cut in round(16 s) of 16 frames and the accumulation averages to 1 - s: a soft fade at rest under FSR 3 and the
  phone TAAU. But it flickers at the frame rate without a temporal upscaler (SMAA, FXAA, FSR 1 at the Deck preset), and
  FSR 3's luma-instability pass may read it as instability. For v2's look test only:
  `BTBH_GPU_SCENE_HEIGHT_FADE=temporal` (read once a present) advances the phase each frame while a temporal upscaler
  runs, in the prepass fade block's z and, for the fade files, `MaterialPBR.lamp_controls.z` (reserved and 0 today:
  `model.frag` 275-276; `scene.c` 12861-12862 writes x and y). Default: stable (question 5).
- **Without an upscaler** (SMAA, FXAA) the pattern is as drawn; SMAA may find its edges and soften them a little.

### Shadows and everything that reads the pixels

- **The shadow maps:** the sun's (primary and secondary) and the spot's passes draw with their own files and pipelines
  (`btbh_gpu_scene_create_shadow_pipelines`, `scene.c` 5750-5984), never a fade file: shadows whole, as asked.
- **The cascades' material sources** (`btbh_gpu_scene_encode_rc_material_sources`, 11170): their own files, so a faded
  building's windows keep lighting the street through the cascades (question 8). The cascades' occlusion is the host's.
- **SSAO and HBAO** (19663-19867): at a cut pixel the depth and normal are what is behind. A faded top's kept pixels lie
  in front of its cut ones: HBAO's distance falloff and the denoise's depth weights keep a building far in front from
  darkening the background; one within the radius darkens it as any near occluder would. The smoke looks.
- **SSR** (19973-20052): rays pass through the cut pixels and stop on the kept ones, so the reflection of a faded top is
  dithered too; the half-size trace's temporal filter averages it a little.
- **The distance pass** (20120-20134): a dithered distance behind a faded top, so a soft particle in front of one fades
  against it with the pattern.
- **The volumes' apply, the fog, the cascades' screen passes:** per pixel, at its depth: what is behind is fogged and
  lit as itself.
- **Motion** (`model.frag` 3720-3724): written only where the batch draws.
- **FSR 3's reactive mask:** none from an opaque batch, faded or not (above).
- **Occlusion culling:** none in the renderer (RFC 0024 closed: "neither"); v2's frustum test is its own.
- **The phone TAAU's silhouette pass** (`scene.c` 17816, 22134; `EQUAL`): a faded draw it took as moving would mark its
  kept pixels only; v2's buildings don't move.
- **The cover:** part of the scene files: prepassed it draws at `EQUAL`, otherwise in its `_cover*_fade` files, so a
  faded top's snow fades with it.
- **Split views:** each view's prepass and opaque pass, the pattern continuous across the split line; one H per
  instance for both views (question 9). **Renders into targets:** the same; a target view's rect in its target's
  pixels.

### API

```c
/* BTBHGPUSceneGeometryBatch.flags2, after BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE: */
    /* RFC 0028 (since 0.31.0, asked for by Be The Bullet Hell v2 for its "Behind buildings: Above kaiju" camera): a
     * dithered height fade on an opaque batch. Each instance's custom y is a height H and custom z an amount F (clamped
     * to 0..1). A fragment whose world y (after height_lift, before world_curvature: the lifted, unbent y) lies at or
     * above H is cut where s = F (1 - A) r exceeds its pixel's place in a 4 x 4 ordered pattern on the render target's
     * pixels, r = saturate((y - H) / B) (B 0: 1 at or above H): a share s of the pixels, to the nearest 1/16, shows
     * what is behind, the same pixels every frame (the jitter moves the scene, not the pattern). Below H (and where s
     * is 0) the batch draws as without the bit, depth included. A NaN H or F cuts nothing. A cut fragment leaves no
     * colour, depth, motion or G-buffer value: everything that reads the frame sees what is behind it there.
     * surface_parameters1: z the band B in world units, 0 or more (0: a hard edge at H); w the least opacity A, 0..1
     *   (F 1 keeps about A of the pixels above H + B: 3 of 16 at A 0.2).
     * Where the batch has BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS and the prepass runs, the prepass cuts
     * (production_prepass_fade.frag) and the opaque pass draws the batch at EQUAL without depth writes (a kept pixel's
     * depth is the prepass's, a cut one's lies behind it); a platform whose two passes don't compute the same depth
     * shows a hole there (BTBH_DEBUG_PREPASS=1), and an opaque batch drawn before it that writes a farther depth (a
     * compare of ALWAYS, GREATER, GREATER_EQUAL or NOT_EQUAL) covers its kept pixels. Otherwise the opaque pass's scene
     * shader cuts, in its _fade files (production_model_fade.frag and the fourteen siblings of the files a frame picks:
     * the 2D-shadow and unshadowed ones, the cascades', the cover's, the lean ones), found beside the host's fragment
     * shader; a present or prewarm that needs a missing one fails with BTBH_GPU_INVALID_ARGUMENT, naming it.
     * Whole, as without the bit: the shadow maps (the sun's and the spot's), the radiance cascades' material sources.
     * Refused (the presents fail with BTBH_GPU_INVALID_ARGUMENT, naming the batch: "flags2 HEIGHT_FADE"): a batch the
     * transparent or refraction pass draws, depth_compare other than LESS, a stencil, alpha_cutoff above 0, dug_by, an
     * animated model, the DISSOLVE, SHATTER, PIXEL_WATER and ICE surfaces, BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT, a
     * world detail or table seeded by custom y or z (seed_component 2 or 3), a band below 0, a least opacity outside
     * 0..1. The prewarms drop the bit from such a batch instead. The batch's pipelines are its own (made by its first
     * frame or a prewarm: btbh_gpu_window_scene_prewarm and the other prewarms make them for a template with the bit,
     * and its unfaded ones too with BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS). BTBH_GPU_SCENE_HEIGHT_FADE=0
     * (read once a present or prewarm) checks the bit, then ignores it: every batch draws as without it, to the byte.
     * A renderer before 0.31.0 refuses the bit (unknown). */
    BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE = 1u << 7

/* Defined when BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE and BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS exist
   (RFC 0028, since 0.31.0). */
#define BTBH_GPU_SCENE_HAS_HEIGHT_FADE 1

/* BTBHGPUScenePost.prewarm_flags, after BTBH_GPU_SCENE_PREWARM_NO_CANVAS (bits 3 and up stay refused): */
    /* RFC 0028: for every template with BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE that the fade takes, the prewarm also
     * makes the pipelines it draws with without the bit, so one template covers its kind with the fade on and off. */
    BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS = 1u << 2
```

| Where | What | Was |
| --- | --- | --- |
| `BTBHGPUSceneGeometryBatch.flags2` (byte 254) | bit 7, `HEIGHT_FADE` | refused (unknown) |
| `surface_parameters1.z`, `.w` (opaque, with the bit) | the band B, the least opacity A | unread on those surfaces |
| custom y, z (with the bit) | H, F | as the batch's other flags leave them |
| `BTBHGPUScenePost.prewarm_flags` | bit 2 | refused |
| `BTBHGPUSceneGeometryBatch` | nothing | 288 bytes, `ssao_reserved[0]` the last spare |

**Zero values.** A batch without the bit draws as before, to the byte. With the bit and zeroed parameters and custom
floats (H 0, F 0, B 0, A 0) nothing is cut: F is 0.

### How v2 would use it (its call)

- In the mode, on the kit's chunk batches and the landmark batches in view: the bit; `surface_parameters1.z` 0.15 cells
  and `.w` 0.2 (kept on the templates whether the bit is on or not, so the shadow runs don't part).
- Each frame: H on every instance, the kaiju's highest world y this frame (its bounds' top); F 1 on the instances to
  fade and 0 on the rest. Keeping F on the buildings between the camera and the kaiju (rather than on every tall one)
  keeps the faded area, and on the phone its cost, small.
- Out of the mode: the bit off (an F of 0 draws the same pixels, but on the faded pipelines).
- The prewarm: the templates as today, with `BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS`.
- Its A/B: `BTBH_GPU_SCENE_HEIGHT_FADE=0`, and `=temporal` for the look test.

## Identity

1. **Shaders:** the 130 existing outputs (393 files with the three assets) byte for byte against 0.30.0's.
   `model.frag`'s `#if BTBH_HEIGHT_FADE` parts are dropped by the preprocessor in today's fifteen files;
   `surface.hlsli` doesn't change (the fade calls `btbh_surface_coverage_visible` as it is).
2. **Pixels:** the identity check against 0.30.0's build: 20 runs (the four modes with and without `present_views`,
   the cost log, SSR's half flag, uploads unbatched, the decode pool off, the patched SDL, cold and warm), 421 images
   each, 0 px different, 0 run-verify mismatches.
3. **Nothing made, nothing opened:** a present and a prewarm without the bit make no fade set or pipeline and open no
   fade file; the smoke counts the pipelines and shaders they make with the fade files present and removed.
4. **The bit with nothing to cut:** every instance at F 0, and `BTBH_GPU_SCENE_HEIGHT_FADE=0`, draw to the byte as
   without the bit, on both paths (prepassed: today's files at `EQUAL`, but for question 7's corner, which the smoke
   doesn't draw; otherwise the fade files, today's arithmetic but for the term). Pixels below H likewise.
5. **Not slower without it:** the frame bench's plain city with 0.30.0's library and 0.31.0's, windows alternating:
   equal within the run-to-run spread.
6. **The ABI:** the order test pins the batch's 288 bytes, flags2 at 254 and `ssao_reserved` at 255, the bit's 128,
   the prewarm bit's 4.

## Cost

### What a faded fragment does

| Where | Extra work |
| --- | --- |
| The prepass, a faded draw | the fade file (about 12 ALU: two bit tests, the ramp, the index); its depth write late |
| The opaque pass, prepassed | none: `EQUAL` fails a cut pixel early; what is behind shades there once instead |
| The opaque pass, not prepassed | the same 12 ALU in the discard; a cut fragment runs its shader up to the discard |
| What shows at a cut pixel | shaded as when nothing hid it |

Memory: 14 KiB of pointers with the first faded batch, pipelines as made. CPU: a 16-byte block a prepass run, a few
compares a batch in the checks.

### Estimates (the benches replace them)

v2 gave no bar. The estimates take a faded area, P render pixels above H at s = 13/16 (v2's A 0.2, F 1), and the
measured opaque passes: RFC 0016's kit bench on this desktop (RTX 3070 Ti) and v2's phone Low (`CONSUMERS.md`, 0.24.0:
the main pass 22.0-24.5 ms at 1608 x 724 on the Adreno 650).

- **Prepassed (4K High, 2560 x 1440).** The depth-only pass is triangle-bound (0.42-0.49 ms for 2.16 M triangles,
  "the same at 0.58 and at 8.3 megapixels"): today its empty fragment shader writes depth without shading. A faded draw
  now shades each of its prepass fragments: a quarter of the frame at a prepass overdraw of 2 is about 1.8 M fragments
  of a 12-ALU shader, about **+0.01-0.05 ms**, if the late write doesn't cost the faded draws their coarse culling. The
  opaque pass shades each pixel once as before, a cut one by what is behind instead of the building: **about
  neutral**.
- **Not prepassed, this desktop at the Deck preset (960 x 600).** The opaque pass is 0.815 ms there without the
  prepass, about 1.4 ns a pixel with its overdraw. A cut pixel costs the faded surface's shading up to the discard
  (the material's and the details' taps, perhaps 40 % of it) and what now shows behind (all of it, where the coarse test
  had culled it; nothing more where the late test let it be shaded anyway). A quarter of the frame faded: 0.12 M cut
  pixels, **+0.07-0.25 ms**. A real Deck, at about five times the time a pixel: **+0.3-1.2 ms** (a tenth of the
  frame: +0.13-0.5 ms).
- **Not prepassed, the phone's lean tier (1608 x 724).** About 20 ns a pixel of main pass: a tenth of the frame faded,
  0.095 M cut pixels, **+0.8-2.7 ms**; a quarter, +2-7 ms. This is the design's risk: v2's phone frame is 30-33 ms.
  The cost is the faded area's, which v2 sets per instance (F only between the camera and the kaiju); the bench says
  where it lands, and whether the phone should prepass its faded batches (question 1's other road: each cut pixel then
  shades once, for the faded batches' triangles twice and a depth store and load).
- **The ALU alone** (a faded pixel that isn't cut): 12 ALU in a shader of hundreds; under the noise.

### The benches

1. **The frame bench**, new modes beside RFC 0016's: `+fade` (the kit's tall pieces faded above a height, F 1, A 0.2,
   B 0.15 cells), with and without `+prepass`, and `+fade0` (the bit at F 0: the files' and pipelines' own cost). At
   `4k`, the Deck preset and `4k-native`; interleaved rounds of 8 frames, twice (the second reversed), under the
   machine's perf lock; `main_ms`, `prepass_ms`, `gpu_ms`; paired medians and 90 % intervals, as RFC 0016 item 14.
2. **v2's `tools/gpu_cost.py`**, the mode on and off in its fight: at 4K High and the Deck preset (this desktop), on a
   real Deck, and on the phone at Low (lean), with `BTBH_GPU_SCENE_HEIGHT_FADE=0` as the A/B; on the phone also with
   DEPTH_PREPASS on the faded batches.
3. **The phone's compiles:** a lean fade pipeline's, cold and warm cache (a lean scene pipeline took 78-123 ms,
   RFC 0022), and the prewarm with bit 2.

## Tests

- **`btbh_gpu_height_fade_test`** (new, CPU, a ctest target, so `check.ps1` and `check.sh` run it), on
  `src/gpu/btbh_gpu_height_fade.h`: the cut count of a 4 x 4 block is round(16 s) over a sweep of s; A 0.2 at F 1 cuts
  13; the band's ramp, row by row; B 0 a hard edge; y = H keeps; NaN H, NaN F, H at plus and minus infinity, F outside
  0..1; the pattern is SHATTER's with 1 - s as its coverage; the phase moves it and every pixel is cut round(16 s)
  times in 16 frames; every refusal's text (`btbh_gpu_scene_height_fade_problem`, through the internal header).
- **`btbh_gpu_height_fade_smoke`** (as built: `Tests/btbh_gpu_height_fade_smoke.c`; new, GPU, with a `_runs_verify`
  run and a `_cost_log` run, in `check.ps1`'s and `check.sh`'s GPU
  lists). A tower (a 1 x 8 x 1 box) on a ground plate, the sun's shadow on, a red box behind it in place of the kaiju,
  H 3, B 1, A 0.2, F 1; each pixel's world y from the unflagged frame's depth through the inverse view-projection,
  checked against the C copy:
  - **the cut height:** no tower pixel below H is cut, and the lowest cut one lies within a pixel's height above H;
  - **the band:** in each eighth of the band the cut share of whole 4 x 4 blocks is the C copy's within 1/16, and every
    pixel's state is the C copy's but within 1e-5 of a step (counted: 0 expected);
  - **the least opacity:** above H + B, 3 of 16 kept in every whole block; A 1 cuts nothing (to the byte as unflagged);
    F 0.5 cuts 6; one batch with faded and solid instances;
  - **under H:** every pixel off the cut ones equals the unflagged frame's to the byte (AO and SSR off);
  - **behind:** at a cut pixel the frame equals the one where the tower isn't drawn in the view but still casts
    (`scene_visibility` 0, its shadow visibility 1), to the byte;
  - **shadows unchanged:** the ground in the tower's sun and spot shadows equals the unflagged frame's to the byte;
  - **prepass and not:** the faded frame with DEPTH_PREPASS, without it and with `BTBH_GPU_SCENE_PREPASS=0` agree to the
    byte; `BTBH_DEBUG_PREPASS=1` shows no magenta over the tower against the ground; the test offset of RFC 0016
    (`btbh_gpu_scene_set_prepass_test_offset`) shows `EQUAL`'s holes magenta, as it shows `LESS_EQUAL`'s;
  - **the lift and the curvature:** the tower on a heightfield 2 units up cuts at lifted y = H; with `world_curvature`
    the cut stays at the same flat height;
  - **the files:** the 2D-shadow and unshadowed frames, additive and non-additive cascades, a cover layer, each lean
    set, prepassed and not: each takes its file (the lazy creation log) and cuts as the C copy;
  - **FSR 3:** two frames of different jitter cut the same render pixels; `=temporal` moves them through 16 phases;
  - **refusals:** each of "Validation", by a present (its text) and by a prewarm (dropped: it passes and makes the
    unflagged pipelines); a missing fade file fails, naming it;
  - **the prewarm:** faded templates on both paths, full and lean, with bit 2, then frames with the mode on and off make
    0 pipelines; a frame without the bit opens no fade file and makes no fade pipeline;
  - **runs:** a faded and an unfaded twin continue one shadow run and part in the prepass and the opaque pass;
    `_runs_verify` 0 mismatches; the cost log's `fade_draws`.
- **`btbh_gpu_scene_order_test`:** the bit, the prewarm bit, the macro, the batch's size and offsets.
- **`btbh_gpu_scene_flags_smoke`:** flags2 bit 7 accepted (refused before); prewarm bit 2 accepted, bit 3 refused.
- **The shader reflection test:** each fade file has its sibling's samplers and blocks (the fade reads nothing new);
  `production_prepass_fade.frag` has 0 samplers and 1 block; their MSL gives each resource its own index.
- **Identity:** "Identity", 1 to 6.
- **Platforms:** Windows/Vulkan runs all of it here. The Mac's `check.sh`: the sixteen metallibs, the smoke's Metal path
  (the NaN tests under fast math; the prepassed path only behind RFC 0016's gate). Linux, the Deck and the phone through
  v2.

## Not in this RFC

- **A fade in the shadow maps, the particle transmittance map or the cascades' sources:** they stay whole by design.
- **Transparent and skinned batches** (question 4): the first show what is behind them already.
- **A height per view** for split views (question 9).
- **Other shapes:** a cylinder or cone round the line of sight to the kaiju, a circle on the screen. Only a height.
- **An alpha-blended fade** (faded buildings through the transparent pass): no depth, no shadow, sorting.
- **The turning pattern as a public setting:** a debug switch only, until v2 picks it (question 5).
- **`precise` vertex variants** for the invariance (RFC 0016's phase 2): only if a platform shows holes.
- **Marking faded pixels in FSR 3's reactive mask:** the opaque pass can't write it.
- **The Swift layer:** v1 doesn't ask; a host can set the raw bit through its surfaces' `batchFlags2`.

## Questions for v2

Each has a default, and 0.31.0 would be built with it. Answer only where you want otherwise.

1. **Two paths:** prepassed faded batches cut in the prepass and draw at `EQUAL` (no discard in the scene shader), the
   rest cut in the scene shader's discard (15 fade files). The other road is the prepass alone (1 file): every faded
   batch would need DEPTH_PREPASS while it fades, on Low, the Deck preset, the phone and Metal too, where v2 keeps the
   prepass off (+0.29 ms at the Deck preset on this desktop, RFC 0016 item 14). Default: two paths.
2. **The switch:** flags2 bit 7, the batch's last bit (the next batch flag opens `ssao_reserved[0]` as `flags3`); B and
   A in `surface_parameters1.z` and `.w`, refused on PIXEL_WATER and ICE. Default: as proposed.
3. **The prepass's rules on every faded batch** (opaque, `LESS`, no stencil, `alpha_cutoff` 0, no `dug_by`, not
   DISSOLVE or SHATTER), prepassed or not, so a template valid on High is valid on Low. Does any landmark need a
   cut-off, a stencil or `dug_by`? Default: the prepass's rules.
4. **Skinned batches refused.** Default: refused.
5. **The pattern stable on the render target's pixels**, as asked. FSR 3 and the phone TAAU then anti-alias it but
   don't blend it into a soft fade; `BTBH_GPU_SCENE_HEIGHT_FADE=temporal` turns it with the frame for the look test.
   Default: stable, with the switch; a public option only if v2 picks the turning one.
6. **Prewarm bit 2** (`BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS`), so a faded template also makes its unfaded
   pipelines (the mode is a toggle). Default: yes.
7. **`EQUAL`'s corner:** an opaque batch drawn before a prepassed faded one, with a compare that passes a farther depth
   (`ALWAYS`, `GREATER`, `GREATER_EQUAL`, `NOT_EQUAL`) and depth writes, covers the faded batch's kept pixels where it
   wrote a farther depth. Does v2 draw such a batch in its opaque pass? Default: accepted, as the header documents.
8. **The cascades' sources ignore the fade** (a faded building's windows still light the street through them), as the
   shadows do. Default: ignore.
9. **Split views:** one H per instance for both views. Default: one H (v2 picks, the lower of two kaijus').
10. **Version:** 0.31.0, after 0.30.0. Default: 0.31.0.

## Decisions (v2, 2026-12-05)

- **1-10: the defaults**, with the `EQUAL` correction to v2's assumption 3 (the prepass's cut leaves the farther depth,
  which `LESS_EQUAL` would let the faded fragment through).
- **Landmarks:** CONSUMERS was right, the request's text wrong: v2's landmarks and set pieces ask for the prepass on
  High and Medium (v2-platform `gpu.rs` `Material::depth_prepass`), so they take the `EQUAL` path there and the discard
  path on Low, the Deck preset, the phone and Metal.
- **Risks taken:** "Above kaiju" is opt-in (the x-ray stays the default) and fades only the cells the rays pick; v2
  measures it on phone Low before offering it there and may hide it on the lean tier. v2 judges the stable dither with
  the owner and tries the temporal switch if it reads as a screen door. `EQUAL` on RADV and Metal rides on RFC 0016's
  open gates: v2's 0.31.0 gate adds a look at the mode on the Steam Machine (RADV), where the owner plays.

## As built (0.31.0)

Built on `feature/0.31.0-height-fade` with every default of "Questions for v2". Where it differs from the text above:

- **The pattern's order, in words only.** `btbh_height_fade_cut` is the code in "The rule", unchanged; the draft's prose
  called the order SHATTER's "in reverse" (the pixels SHATTER keeps longest cut first). With `1 - s` as the coverage the
  pixels SHATTER drops first are cut first. The text is corrected; nothing in the design depends on it.
- **Rule 10 (a seeded world detail or table)** refuses only a detail or table that draws (a detail with a texture, a
  table with `map_layers`), the ones whose shader reads the seed; a template with a seeded detail that draws nothing
  fades.
- **The missing file's message** takes the FX card's form: "A faded batch's fragment shader, <file>, is missing (build
  the shaders from 0.31.0 or later): <path>".
- **The custom floats are taken flat** (review 1): `production_prepass_fade.frag` and the `_fade` files declare
  `instance_custom` `nointerpolation` on the fragment input (the vertex shaders unchanged), as RFC 0026's FX card does.
  "What the code does today" holds that the fragment stage receives y and z "bit for bit": interpolated, a per-vertex
  value equal at the three corners comes back within a ULP, and an infinity as a NaN (measured on the RTX 3070 Ti), so
  H -infinity and F +infinity cut nothing and y = H wobbled. Flat, they arrive as set. Side effect: custom x and w (the
  light factor, GLITTER's level, a world detail's seed) are taken exactly in the `_fade` files too, so a faded batch
  drawn without the prepass matches its unfaded twin and the `EQUAL` path except where a value sits at a rounding
  edge; none in the smoke, whose towers' x and w are 0, where both paths stay byte-equal. Two edges: a custom x of
  +infinity is 1 to the light factor (the bit clamp in `production_light_factor.hlsli`) and above GLITTER's threshold
  in a `_fade` file, which lights the instance, while the interpolated files see a NaN and leave it dark: the discard
  path is lit, the `EQUAL` path and the unfaded twin dark. And a world detail's seed of 2^22 or more (either sign), or
  an infinite one, may give another detail offset (interpolated, a whole number that large may round to the next). In
  both the interpolated files are the ones off their own documented contract (custom x clamped to 0..1, only a NaN 0;
  a seed exact up to 2^24), which predates this branch. The existing 130 shaders' outputs are unchanged.
- **The smoke** is `Tests/btbh_gpu_height_fade_smoke.c` (CTest `btbh_gpu_height_fade_smoke`, `_runs_verify` and
  `_cost_log`). It renders into a target and reads each pixel of the tower's flat front face against the C copy at the
  world y where the camera's ray through the pixel's centre meets the face's plane (in double), not the depth through
  the inverse view-projection: the cut set to the pixel (none left out at 1e-5 of a step), the band in eighths of whole
  blocks at B 4 (at B 1 an eighth is 3.5 rows: no whole block), the least opacity, F 0.5, A 1 and F 0, a faded and an
  unfaded instance in one batch, the shadows, the lift, the tower drawn first and last, every file of the sixteen
  through both paths (the cover's and the cascades', each frame's cascades made afresh; under them the frame that hides
  the tower lights the ground round it differently, so "behind" is held at the cut pixels only),
  `BTBH_GPU_SCENE_HEIGHT_FADE=0` and `=temporal` (under FSR 3 in window frames: the frames move off the stable ones'),
  the refusals (`dug_by` and the skinned model in the CPU test only: they need a terrain and a rig), the prewarm, a
  folder without the fade files, runs and the cost log; since review 1 also NaN and the infinities in H and F on both
  paths, a prepassed faded batch under `BTBH_GPU_SCENE_PREPASS=0` (the prepass path's frame to the byte), two jitters
  under FSR 3 (the render-size scene colour of window frames: the same render pixels cut where the face covers them in
  both, above H + B) and two split views through `present_views` (each half the C copy's cut, the same cut set as one
  view's; the split frames themselves aren't the one-view frames to the byte, unflagged too). Not in it:
  `world_curvature`, and `BTBH_DEBUG_PREPASS`'s finders against a faded batch.
- **A test-only hook, `btbh_gpu_scene_set_height_fade_test_compare`** (`btbh_gpu_internal.h`), not in the draft: the
  smoke's negative control makes a prepassed faded batch's opaque pipelines at `LESS_EQUAL` with it and counts the cut
  fragments that come through (every one, with the tower drawn after what lies behind it), showing that the checks fail
  where "`LESS_EQUAL` doesn't drop them" says they would.
- **The CPU test** (`btbh_gpu_height_fade_test`, CTest `btbh_gpu_height_fade`) covers the C copy and every refusal's
  text; the order test the bit, the prewarm bit, the macro, the offsets and the three run keys; the shader reflection
  test (`btbh_gpu_phase2_shader_test`) each fade file's reflection against its sibling's, their flat custom floats
  (`user(locn5), flat` in the MSL) and the prepass file's resources and locations.
