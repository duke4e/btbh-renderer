# RFC 0037: The soft fade on refraction and the cascades' look

- **Status:** Built for 0.45.0 on `feature/0.44.0-soft-fx`, 2026-12-10; not released: it goes into `release/0.45.0`
  (v2's 0.44.0 gate passed without it). The branch started from release/0.44.0's candidate `f85082f92`; v0.44.0 is
  `d0bc6a77c` (that candidate plus the version and the docs), merged into the branch with master's next CHANGELOG line
  (`da721ca5b`). The coordinator's brief asked for the two effects and fixed the rules (no cost on frames that don't
  use them, compile-time twins where they can be); decisions 1-8 are the implementer's, and 5, 7 and 9-11 were revised
  or added after an independent review (0 bugs, 3 risks, 4 doc errors, 5 nits), with the coordinator's decisions on
  its risks.
- **Requested by:** Be The Bullet Hell v2 (n202, "soft fx"), through the coordinator: v2 marks both effects "hard"
  until they land (repro: `BTBH_RC=low` in a fire fight).
- **Affects:**
  - Be The Bullet Hell v2: sets `BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE` where it wants the fade (its keep-look cards
    already carry it) and, on a REFRACT batch, the fade's distance in `surface_parameters1.w`. No struct change.
  - CHIMERA, Tyrian3D and Be The Bullet Hell (v1): nothing (a rebuild draws v0.44.0's frames to the byte).
  - Shaders: six new files, the `_soft` twins of the six plain and cascades scene files; the 202 others are
    v0.44.0's to the byte (SPIR-V, MSL and reflection). All six make metallibs.
  - `BTBHGPUSceneReport`: `soft_fade_fallback_count` in the byte that was `upscale_reserved[0]` (the report keeps its
    560 bytes).
- **Depends on:** the soft fade (0.27.1: its curve, blends, distance pass and missing-file fallback), RFC 0035's
  decision 10 and RFC 0036's decision 19 (opt-in looks in compile-time twins), RFC 0035's precedent of a twin reading
  its own texture in the world detail's albedo slot.

## Need

`BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE` (0.27.1) fades a batch only where the fast unlit shader (or, since 0.28.0, an
FX file) draws it; everywhere else the bit is silently ignored. Two of v2's effects fall in "everywhere else":

1. **The cascades' look.** Under additive cascades with `KEEP_HBAO` a see-through unlit batch draws with the fast
   unlit shader, and fades; with `KEEP_CASCADES_LOOK` (v2's fire cards, beams and glow sources) it draws with the
   cascades' scene shader (`production_model_rc*.frag`) instead, which has no such fade:
   `btbh_gpu_scene_batch_fast_unlit` is false for it, so `btbh_gpu_scene_batch_soft_fade` drops the bit, and
   `btbh_gpu_scene_batches_have_soft_fade` doesn't count it (no distance pass for it either). The same holds under
   cascades that aren't additive or have no `KEEP_HBAO`, where the scene shader draws every such batch.
2. **Refraction.** `SURFACE_REFRACT` draws its own fragment (`refract_fragment`) in the scene shader; nothing there
   reads the soft fade, and `surface_parameters1.w` must be 0 (the renderer uses the uniform's w for its own flag).

## Design

- **Six `_soft` twins** of `production_model.frag.hlsl` with `BTBH_SOFT_FADE 1`: `production_model_soft.frag`,
  `_2d_shadows_soft`, `_unshadowed_soft` and their `_rc_` forms. Every line of the fade is under `#if BTBH_SOFT_FADE`,
  so every other file is the same source as before. The fade runs after the surface's shading (or `refract_fragment`)
  with the fast unlit shader's curve and blend ways (`f = saturate((s - d) / x)`; ALPHA and ADDITIVE with transparency
  fade the alpha, PREMULTIPLIED and ADDITIVE without the colour and alpha, MULTIPLIED toward white); a refraction also
  scales its reactive value. `f` 1 leaves the fragment untouched, so pixels outside the band are the plain file's.
- **Who takes a twin** (`btbh_gpu_scene_batch_soft_twin`): a batch with the bit, outside a lean frame and without a
  water flow, that is REFRACT, or of the fast unlit kind and drawn by the cascades' scene shader this frame. It takes
  the twin of the file the frame picks for it (by its shadows and cascades), on pipelines of its own
  (`BTBHGPUSceneSoftTwinPipelines`: [static, skinned, table, lifted, lifted table] x [plain, cascades] x [the three
  shadow sets] x the transparent passes' sets), made by the first such batch or a prewarm with one.
- **Bindings:** the fade's block (`SoftFade`: the inverse view-projection, the camera, the pixel scale with the fade's
  distance and whether it fades, the blend way) in fragment slot 3, which the plain and cascades files leave free; the
  scene's distance in the world detail's albedo slot (the files already use all 16 samplers, and neither kind of batch
  reads a world detail). The distance pass runs for a frame with such a batch (`btbh_gpu_scene_batches_have_soft_fade`
  counts it).
- **REFRACT's distance** is `surface_parameters1.w`, valid only with the bit (without it w must still be 0); the
  renderer keeps overwriting the uniform's w with its own flag.

## Decisions

1. **Twins, not a branch.** The never-taken branch cost the 0.43.0 lit shader 0.022-0.031 ms a 1080p screen; the
   twins keep every existing output's bytes, so a frame without a twin batch draws exactly v0.44.0's work.
2. **Generalised beyond `KEEP_CASCADES_LOOK`.** Every batch of the fast unlit kind that the cascades' scene shader
   draws fades (non-additive cascades, cascades without `KEEP_HBAO`): the cause is the same, and the smoke's old
   "ignored under the cascades" checks now check the fade.
3. **REFRACT's distance in `surface_parameters1.w`.** v2's note pointed at `surface_parameters0.x`, which is the
   refraction's strength; every other parameter is the refraction's too, and w was reserved (0, refused otherwise), so
   the bit makes w the distance and a renderer before 0.45.0 refuses a flagged REFRACT batch with w set rather than
   drawing it wrong. `BTBH_GPU_SCENE_HAS_SCENE_SOFT_FADE` says the renderer has it.
4. **A refraction fades its alpha** (its blend is ALPHA): the undisplaced scene behind takes over at the edge, which is
   the soft edge v2 wants; its reactive value fades with it.
5. **A missing twin: REFRACT fails, the cascades' kind falls back, loudly** (revised after the review's R1 and R3).
   v2 already sets the bit on its keep-look cards, so shaders from before 0.45.0 must keep drawing them: such a batch
   draws as without the bit, to the byte. That fallback was silent (SDL's RENDER category at WARN, which SDL hides),
   so a package that misses the six files would lose the fade unseen: now one error in SDL's log for each missing file
   (RENDER at ERROR, shown by default) names it and says to build the shaders from 0.45.0, and the call's report
   counts the batch (decision 11). No renderer before 0.45.0 draws a flagged REFRACT with its distance (it refuses w
   set), so a missing REFRACT twin can only be a packaging error: it fails the present or prewarm naming the file, as
   the `_flow` and `_cel` twins do. The runtime notes each missing file (not looked for again, so the frames after pay
   nothing more), and the distance pass counts a twin batch unless the twin its own frame picks is missing (the
   first build turned it off for every twin once any was missing).
6. **Cel frames take the plain files' twins.** The cel look applies only to the opaque pass's lit draws; the
   transparent and refraction passes draw a `_cel` twin's pixels as the plain file's. A twin's draw pushes its block in
   slot 3, where the `_cel` twins read their words, so it marks that slot stale and the next `_cel` draw pushes again.
   No `_cel_soft` files.
7. **The flow keeps refusing the bit** (there is no `_flow_soft` twin, and a flow batch is lit: neither kind here).
   Lean frames take no twin (no lean twin file; the lean tier draws no REFRACT): a batch a twin would draw draws there
   as without the bit. The fast unlit shader's fade and the FX lean cut's still work in lean frames.
8. **No volumes twin.** `IN_VOLUMES` is ignored where the scene shader draws a batch (these batches included, as
   before), and `BEFORE_VOLUMES` refuses REFRACT; a flagged batch keeps its fade either way.
9. **Only a distance above 0 takes a twin.** With the bit and a distance of 0 or less the batch draws, and prewarms,
   with the file's own pipeline, as without the bit: no twin pipeline that fades nothing, and nothing to miss.
10. **The prewarm isn't derived** (the review's R2). A keep-look card drew with the cascades file's own pipeline before
    0.45.0, so v2's prewarm copies (which keep a batch's flags2 clear) don't have both bits, and the first frame that
    draws a flagged keep-look card makes its twin: a hitch. The renderer can't tell from a prewarm copy without the bit
    whether the frames will set it, and making the twin for every keep-look or soft batch would make pipelines nobody
    uses, so the host prewarms a copy with both bits (`SOFT_FADE | KEEP_CASCADES_LOOK`, its distance above 0) under
    the cascades setups it draws in, and its refractions with the bit and w: the header and CONSUMERS say so.
11. **The fallback is counted** in `BTBHGPUSceneReport.soft_fade_fallback_count` (the byte that was
    `upscale_reserved[0]`, as `distortion_sources_drawn` took the one before it): the call's batches that would take a
    missing twin, at most 255, so a host's audit can assert 0. No public struct grows.

## Cost

`BTBH_SMOKE_BENCH=soft` on the RTX 3070 Ti (eight screen-filling layers at 1920 x 1080, unflagged and flagged frames
interleaved, six runs under the perf lock): a frame without a twin batch draws 0.44.0's shaders, so it costs nothing
on the GPU (the identity runs pixel for pixel). Flagged, a keep-look layer costs +0.018 to +0.022 ms per 1080p screen,
the scene's distance pass included (the frame +0.14 to +0.18 ms for eight); a frame that already runs the pass (v2's
soft fire cards) doesn't pay it again. A REFRACT layer costs +0.011 to +0.018 ms a screen (five runs of six; the frame
+0.09 to +0.14 ms for eight): the twin's fade alone, since a refraction reads the distance and runs the pass with or
without the bit. The review's fix round changed no shader (no new bench).

## Tests

`btbh_gpu_scene_soft_fade_smoke` (the REFRACT and cascades cases, each shadow set, each blend, the cel frame, the
prewarm, a distance of 0 and -2 taking no twin, a twin's run continuing; the missing files: REFRACT's render and
prewarm failing, the keep-look card's falling back and counted, one twin missing with the others still fading),
`btbh_gpu_phase2_shader_test` (the twins' four blocks and samplers), `btbh_gpu_scene_blend_test` (REFRACT's w with and
without the bit), `btbh_gpu_distortion_test` (the report's layout), the shader outputs against v0.44.0's and the
identity smokes. Not covered: a lean frame with a twin batch, the reactive mask's fade read back, a twin in two views
or a target view, slot 3 restored for a covered see-through batch after a twin in a cel frame.
