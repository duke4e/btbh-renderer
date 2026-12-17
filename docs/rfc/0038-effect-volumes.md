# RFC 0038: Effect volumes

- **Status:** Released in v0.47.0 (2026-12-17; the candidate `2bace0acf` on `pilot/effect-volumes`, after the pilot
  `624062017`); the prewarm of the half target in v0.47.1 (2026-12-17). Accepted by
  Be The Bullet Hell v2 on the pilot's shots and costs (through the coordinator, 2026-12-16), with four asks: a cap on
  a close-up's cost and a per-frame budget, a light floor for the waterspout at night, the docs below, and a full gate
  before the tag. The design decisions are the renderer coordinator's.
- **Requested by:** Be The Bullet Hell v2 (burning buildings, the Worm's cave-in, the Tide's water column, the Goo's
  splash), behind an Experiments row so the owner can compare them on the Machine.
- **Affects:**
  - Be The Bullet Hell v2: a new surface variant (`BTBH_GPU_SCENE_SURFACE_EFFECT_VOLUME`, 14), a budget call and a
    stats query; ships six more shader files. Mobile keeps effect volumes off (no phone path yet).
  - CHIMERA, Tyrian3D and Be The Bullet Hell (v1): nothing (a rebuild draws v0.46.0's frames to the byte; a host that
    draws no effect volume opens none of the new files).
  - Shaders: six new files (`production_effect_volume.vert`, `production_effect_volume_{inferno,stone_eruption,
    waterspout,slime_splash}.frag`, `production_effect_volume_composite.frag`); every other file is v0.46.0's.
- **Depends on:** the soft fade's distance pass (0.27.1: each ray stops at the scene's surface), the FX card's soft
  binding layout (RFC 0026), the transparent pass's reactive mask (FSR 3 and the phone TAAU),
  `production_post_view.vert` (RFC 0014's per-view full-screen triangle).

## Need

v2 wants set-piece effects that read as volumes from its tilted cameras: a building on fire, stone thrust up by the
Worm, the Tide's water column, the Goo's splash. Cards (RFC 0026) read flat from above and from the side; particles
need many draws and an artist's flipbooks. rustlab's SFX Lab has four raymarched effects that read well at v2's scale,
under MIT.

## Design

An effect volume is a box (the unit cube, -0.5..0.5) whose back faces run a fragment shader that raymarches one effect
inside it, stops each ray at the scene's surface (the soft fade's scene distance) and blends premultiplied over the
scene in the transparent pass, in the batches' order. The four effects are ported by hand from WGSL to HLSL
(`shaders/gpu/sfx/`), one fragment file per kind; the noise lattice is SFX Lab's (64^3 bytes, xorshift32), made once
per runtime.

### The batch contract

- `surface_variant` `BTBH_GPU_SCENE_SURFACE_EFFECT_VOLUME`; the mesh a unit cube (a custom mesh or a model), not
  skinned.
- `surface_parameters0[0]` the **kind** (`BTBHGPUSceneEffectVolumeKind`: inferno, stone-eruption, waterspout,
  slime-splash).
- `surface_parameters0[1]` the **quality**: the march's step count's multiplier, 0 (as 1) or 0.25..2. The inferno's
  cost follows it; the others' barely move.
- `surface_parameters0[2]` the **light floor**, 0..1 (new for v2's ask): the effect's lit parts (stone, water, jelly)
  take at least this fraction of their own colours as light, so they read at night. 0 is the pilot's look (the
  scene's sun and ambient alone); 0.3-0.35 reads under v2's moon. The fire's own glow is emissive and ignores it.
- `surface_parameters0[3]` and `surface_parameters1` must be 0 (kept for later).
- `albedo_red..alpha` multiply every instance's colour (255 each for none).
- Each instance (the present's transient instances, 24 floats): the **matrix** places the box; **custom x** is the
  effect's **clock** in seconds, its own (start it at 0 when the effect starts; a float clock holds the motion for
  about an hour); **colour rgb** is a linear **tint** and brightness (above 1 allowed), **colour a** the **opacity**
  (0..1). custom y, z and w are reserved (write 0).
- The box maps linearly onto the kind's stage (its ranges are listed with the kinds in `btbh_gpu.h`, with the rule to
  stand an effect on the ground): keep its proportions to draw the effect undistorted. A world bend moves the box as a
  rigid body by its centre's bend.
- Needs `unlit_enabled` 1..3, `blend_mode` `PREMULTIPLIED_ALPHA`, `depth_compare` `ALWAYS` and `cull_mode` `FRONT`
  (the back faces, so that a camera inside the box still draws it), `instance_buffer` NULL, no stencil (reference 0,
  compare ALWAYS, fail and depth fail KEEP, pass REPLACE), no height lift, no world detail, none of the instance flags
  and none of `flags2`'s. Anything else fails the present and the prewarm with `BTBH_GPU_INVALID_ARGUMENT` ("GPU scene
  batch N: surface_variant EFFECT_VOLUME: ...").

### The budget (new for v2's ask)

```c
typedef struct BTBHGPUSceneEffectVolumeBudget {
    uint32_t full_max;              /* the most instances drawn at full resolution; UINT32_MAX: no limit */
    uint32_t half_max;              /* the most drawn at half resolution after those; UINT32_MAX: no limit */
    float half_screen_fraction;     /* 0..1; 0: none by size (only over full_max) */
    uint32_t flags;                 /* 0 */
    uint32_t reserved[4];           /* 0 */
} BTBHGPUSceneEffectVolumeBudget;
#define BTBH_GPU_SCENE_EFFECT_VOLUME_HALF_SCREEN_FRACTION_DEFAULT 0.15f

BTBHGPUResult btbh_gpu_window_scene_set_effect_volume_budget(BTBHGPUWindow *, const BTBHGPUSceneEffectVolumeBudget *,
    BTBHGPUSceneReport *);
void btbh_gpu_scene_effect_volume_budget_defaults(BTBHGPUSceneEffectVolumeBudget *);

typedef struct BTBHGPUSceneEffectVolumeStats {
    uint32_t full_count, half_count, skipped_count, off_screen_count;
    uint32_t reserved[4];
} BTBHGPUSceneEffectVolumeStats;
void btbh_gpu_window_scene_effect_volume_stats(const BTBHGPUWindow *, BTBHGPUSceneEffectVolumeStats *);
```

Each present weighs every instance of the effect volume batches it draws, on the CPU, from its matrix: the box's eight
corners after the world bend, projected by each view that lets the batch in.

- Off every view's screen (all corners behind the camera, or the corners' rectangle missing the frame): not drawn,
  counted `off_screen`, outside the budget.
- Its **fraction**: the largest share of the frame its screen rectangle covers in a view (a box the camera is in or
  beside counts as the whole frame). Its **distance**: the nearest showing view's camera to the box's centre.
- Ranked nearest first (ties in the batches' order, then the instances'). One with a fraction at or above
  `half_screen_fraction` (when that is above 0) wants half resolution, any other full. The first `full_max` wanting
  full draw at full resolution; the others, with those wanting half, draw at half up to `half_max`; the rest are
  skipped.
- The defaults: no limits, half resolution from 15% of the frame. So a close-up (a kaiju cam by a burning building)
  draws at half resolution without the host doing anything.
- Nothing carries over frames: an instance near the fraction may switch between full and half as the camera moves.
  The two look alike (the smoke's check: half against full within a tenth of what the effect adds to the frame).

### Half resolution

- A half-size target (the scene's colour format, half the render size each way, rounded up) is cleared and drawn
  before the transparent pass, per view, with the view's frame block and clip plane, the kind's half pipeline (no
  depth target: the rays stop at the scene distance), and a viewport of exactly half the render size, so each half
  pixel's ray is the full frame's through the same point.
- `production_effect_volume_composite.frag` (with `production_post_view.vert`'s triangle, in the view's half) lays it
  over the scene, bilinear, premultiplied, in the transparent pass at the view's first batch that has a half
  instance. Half-resolution instances keep their order among themselves, not with the transparent batches between
  them.
- Temporal frames: the composite writes the reactive mask from the composited alpha at the frame's reactive scale
  (none when every half batch is `REACTIVE_NONE`), as a transparent batch's.
- Two views: the composite's bilinear tap within a pixel of the split line reads the other view's half texels (a
  one-pixel seam at most).
- The prewarm (since 0.47.1, v2's ask after n356): a prewarm with an effect volume batch makes the half target at its
  render size and its sampler (not with `half_max` 0), which the first half-resolution frame made before (0.14 to
  0.2 ms). A frame at another render size makes the target again, marked `prewarm_covers` in the lazy creation log.

### What it does not do

- **Lights:** it lights nothing (no light of its own on the scene). For a fire's glow, add a lamp or a point light.
- **Shadows:** it casts none and takes none (its lit parts take the sun unshadowed).
- **Fog and volumes:** it takes no fog and no lit volumes; they don't see it either.
- **Motion vectors:** it writes none. FSR 3 and the phone TAAU take it through the reactive mask, from its alpha.
- Also: no radiance cascades source, no cover.

### Licence

The four effects and the noise lattice are ported from rustlab's SFX Lab (<https://github.com/octopus7/rustlab>,
Copyright (c) 2026 octopus7), under the MIT licence. The notice and the full licence text are in
[`THIRD_PARTY_NOTICES.md`](../../THIRD_PARTY_NOTICES.md); a product that ships the shader files ships the notice with
them (MIT asks for the copyright and permission notice in copies or substantial portions).

## Cost

RTX 3070 Ti, Windows, Vulkan, 1920x1080, rendered into a target, wall-clock time per frame (the GPU waited for at
each sample's start and end), the median of three interleaved samples of 48 frames. The scene: v2's classic camera
(yaw -60, pitch -45, a 45 degree lens, 21 units back) over a lit block of boxes (0.23 ms without effects). Two runs
agreed within 2% on every row but the mixed one (below).

Per instance, at v2's classic view (the effect's added time divided by the count):

| Kind | q1, 1 | q1, 5 | q1, 10 | q0.5, 1 | q0.5, 5 | q0.5, 10 |
|---|---|---|---|---|---|---|
| inferno | 0.35 ms | 0.30 | 0.27 | 0.20 | 0.16 | 0.14 |
| stone-eruption | 0.09 | 0.06 | 0.05 | 0.08 | 0.05 | 0.05 |
| waterspout | 0.17 | 0.12 | 0.10 | 0.12 | 0.08 | 0.07 |
| slime-splash | 0.13 | 0.06 | 0.05 | 0.11 | 0.06 | 0.05 |

One close up (a camera 4.2 units from it, the box well over 15% of the frame), quality 1, the effect's own time:

| Kind | Full resolution | Half resolution |
|---|---|---|
| inferno | 5.57 ms | 1.63 ms |
| stone-eruption | 1.13 | 0.34 |
| waterspout | 1.59 | 0.53 |
| slime-splash | 1.00 | 0.37 |

Ten infernos at the classic view, quality 1, by budget (the effects' time): all at full 2.72 ms; all at half
(`full_max` 0) 0.99; the four nearest at full and six skipped (`full_max` 4, `half_max` 0) 1.50; the four nearest at
full and the six others at half (`full_max` 4) 1.9-2.7, varying from run to run with the GPU's other load (the half
pass for the six far ones 0.4-0.6 ms, the composite about 0.06). Half resolution pays on large instances; for many
small far ones, skipping (`half_max`) or all at half (`full_max` 0) saves more than a mix.

The light floor costs nothing measurable (one `max` per lit sample). The budget's CPU part is eight corner projections
an instance a view and one sort.

## Decisions

1. **A real half-size pass, not a lower step count.** Quality already scales the steps (and the inferno's cost); the
   close-up's cost is the pixel count. A half-size target with one composite cuts it to about a third.
2. **The budget on the CPU, per frame, per instance**, from the transient instances' matrices, so the ranking needs
   no readback. That is why `instance_buffer` must be NULL.
3. **Ranked by distance, switched by screen share.** Distance is what a host means by "the important ones"; the
   screen share is what costs. A box the camera is in counts as the whole frame.
4. **No depth target in the half pass**: effect volumes test no depth (ALWAYS) and stop at the scene distance, so the
   half pass needs none. Hence no stencil.
5. **The composite at the view's first batch with a half instance**, not at each batch: one full-screen draw a view.
   Half-resolution instances lose their order against the transparent batches between them; v2's effects don't
   overlap other transparents in a way that shows it.
6. **The light floor as a fraction of the effect's own colour**, a `max` on the lit term: 0 is the pilot's look to the
   byte; it never darkens.
7. **The stats query**, so v2's Experiments row can show what the budget did.

## Platforms and testing

- Windows, Vulkan (RTX 3070 Ti): `btbh_gpu_effect_volume_smoke` (CTest; 22 checks in 0.47.0, with the validation
  layers):
  - the budget's defaults, refusals and ranking;
  - a batch's refusals (kind, quality, light floor, `[3]`, instance buffer, stencil);
  - a close inferno at half by default and at full with the fraction 0, the two within a quarter of what the effect
    adds;
  - skipped and behind the camera, the frame without the effect to the byte; a refused budget keeping the old one;
  - one batch's three instances at full, half and skipped against the nearer two, to the byte;
  - the light floor brightening a waterspout at night; a present refusing a floor past 1;
  - two views (present_views) and FSR 3 in hidden windows;
  - since 0.47.1 (26 checks): after a prewarm at a new render size the frame makes nothing a prewarm covers; without
    one it makes the half target, marked `prewarm_covers`.
- With a folder, the smoke renders the shots (v2's classic and top-down cameras, day and night, a close-up sheet, the
  light floor at night, full against half) and the bench above.
- macOS, Metal: the six files cross-compile to MSL in the Windows shader build (`check.ps1` checks SPIR-V and MSL for
  every file); not built into metallibs or run on a Mac. v2 keeps effect volumes off on mobile.

## Later

- A phone path: a flipbook bake of each effect (cards from the raymarch), for v2's mobile build.
- More effects from SFX Lab, on request.
