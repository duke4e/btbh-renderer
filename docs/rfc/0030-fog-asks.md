# RFC 0030: The fog's four asks: slabs at the fallback, the lamps per field, a clearing's share, the windows' light

- **Status:** Phase 1 built for 0.33.0 (2026-12-06) on `feature/0.33.0-fog-asks` (from `release/0.32.0` at
  `cd6c9da6`), with every default ("Decisions (v2, 2026-12-06)"; what differs from the design: "As built, phase 1").
  Phase 2 (item 1) is parked: **phase 2, when a host ships cascades** (v2 ships them off in every preset and has no
  plan to turn them on). v2's order, relayed by its coordinator on 2026-12-06: item 5 (correctness first), item 1 (the
  biggest look), item 3, item 2. v2 asked that items 5 and 3, and 2 if it fits, ship first if item 1 is much bigger. It
  is ("Phasing"), and item 2 fits without a layout break. v2 then put item 5 last of phase 1, kept as a fallback.
  **Phase 1b** (0.34.0, on `feature/0.34.0-prewarm-shares` from `release/0.33.0` at `1a8a2098a`): a prewarm flag that
  makes the setting's shares twin too ("Phase 1b: prewarming the shares twin", at the end).
- **Requested by:** Be The Bullet Hell v2, its `docs/volumes.md` "For the renderer" (293-313), items 1, 2, 3 and 5,
  written for its ground fog (2026-11-30). Item 4, a field over the terrain, was RFC 0029's (0.32.0). The numbers
  below are v2's.
- **Affects:**
  - Be The Bullet Hell v2 adopts it: `v2-platform/src/gpu.rs` (`Volumes::raw`'s flags, `Volume::raw`'s, a light
    call), `v2-game/src/volumes.rs` (`atmosphere`: the fog's lamps move from the frame onto its field) and
    `v2-game/src/ground_fog.rs` (`FogFeed::clear`: the wake thins in place).
  - CHIMERA (pinned at v0.21.1), Be The Bullet Hell (v1, Swift) and Tyrian3D change nothing.
  - Additive. Phase 1: one function and its 32-byte struct, a volumes flag bit, a volume flag bit, two `HAS_` macros
    and two shaders (150 to 152; as built three macros and four shaders, 154). Phase 2: `_cascades` variants of phase
    1's as built, probably four (158; at least the churn shares pair's two, 156), `cascade_scale` and `cascade_height`
    read at last, the light struct's first reserved word named. No struct grows, and every existing shader keeps its
    bytes.
- **Depends on:** RFC 0019 (the volumes, and phase 2's cascade fields in `BTBHGPUSceneVolumes`), RFC 0029 (0.32.0's
  churn variants, which phase 1's variants extend) and the radiance cascades (RFC 0010's field, phase 2).
- **Sources:** this repository at `cd6c9da6` (every line number below is its); v2 at BTBH `b44fff3f0`, paths under
  `v2/`; CHIMERA at RTS `df8c41ba`, read only. Short names as RFC 0029's: `btbh_gpu.h` is
  `include/btbh_gpu/btbh_gpu.h`, `volumes.h` `src/gpu/btbh_gpu_volumes.h`, `scene.c` `src/gpu/btbh_gpu_scene.c`,
  `internal.h` `src/gpu/btbh_gpu_internal.h`, `rc.c` `src/gpu/btbh_gpu_radiance_cascades.c`; the shaders are in
  `shaders/gpu/` (`volume.hlsli` is `production_volume.hlsli`, `froxel.comp` `production_volume_froxel.comp.hlsl`,
  `analytic.hlsli` `production_volume_analytic.hlsli`, `particle_lit.frag` `production_particle_lit.frag.hlsl`).

## Summary

- **Order and phasing.** v2's order is 5, 1, 3, 2. Phase 1 (0.33.0) ships 5, 3 and 2: item 5 is CPU only, and 3 and 2
  are a multiply each in the froxel pass's shares variants (as built, two pairs: "As built, phase 1"). Phase 2 would
  ship 1: it reads another subsystem's texture, moves the grid's passes in the frame, takes a texture slot, and its
  tests need the cascades running. **Parked by v2 (2026-12-06): phase 2, when a host ships cascades.** Its design below
  stays as the plan for that day.
- **Item 5, the device fallback's slabs** (`BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS`, volumes flags bit 5). With the bit,
  `QUALITY_ANALYTIC` draws a field with no texture that isn't `ALONG_VIEW` as if it were, read at the slab's middle
  height. The renderer only packs the analytic block differently: no shader changes, and the `IN_VOLUMES` variants
  take the slab too. Opt-in, because ANALYTIC leaving such fields out is documented behaviour.
- **Item 3, the lamps' share per field** (`btbh_gpu_window_scene_set_volume_lights`). A window-level table gives each
  field a share of the lamps and point lights, times the frame's `local_light_scale`. The field struct has no free
  byte; the GPU's field block has one (`misc.w`). The global medium and the local volumes keep the frame's scale.
- **Item 2, a clearing's strength** (`BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE`, volume flags bit 6). With `CLEARS`, the
  volume's `density` (0..1) is the share it thins. The bit is needed because `density` is ignored on a clearing today
  but not always 0: the renderer's own churn smoke sets 0.9.
- **Phase 1's passes:** two variants, `production_volume_froxel_anchor_churn_shares.comp` and its global-cap twin.
  They are 0.32.0's churn variants with `BTBH_VOLUME_SHARES`, with the same slots and block. The shares ride in the
  field block's free float and the clearing's record. ANALYTIC needs none: it draws no lamps and no local volumes.
  (As built: two more, `production_volume_froxel_shares.comp` and its global-cap twin, the base pass with the shares
  and without the anchor's and the churn's code, for frames with neither; 154 shaders.)
- **Item 1, the cascades' light** (phase 2, parked until a host ships cascades). The froxel pass reads the cascades'
  filtered quadrant atlas, the texture lit particles read, at the froxel's x and z. Each quadrant goes through the
  medium's phase, and the light fades with height over `cascade_height` above a base (the volume anchor's lift, or a
  world height). It is a local light: the media that take lamps take it, and item 3's shares scale it. On those frames
  the grid's passes move after the cascades' compose, so the light is this frame's. Variants with
  `BTBH_VOLUME_CASCADES`: two on the design's pair (154); on phase 1 as built, probably four, one on each shares
  variant (158; at least two, 156).
- **Two findings for v2:**
  - ANALYTIC is reached only on a device without 3D RGBA16F storage, or when asked. Its phone Low and the Deck run the
    `LOW` grid (its own `docs/volumes.md` 252-257), so item 5 changes no frame v2 has measured.
  - v2 ships the cascades off in every preset (`graphics.rs` 545-560, `PRESET_RC`), and the lean tier refuses them.
    So item 1 lights the fog only where its glow row turns them on.
- **Cost:** phase 1 about nothing on the grid beyond the churn variants' fixed cost; at ANALYTIC a field more a pixel
  (about 0.005 ms at 1440p, 0.1 ms with an anchored slab's search). Phase 2: four taps a lit froxel, estimated under
  0.005 ms at the Deck preset and about 0.01 ms at 4K `HIGH`.

## Need

### The device fallback leaves the slabs out (item 5)

What `QUALITY_ANALYTIC` draws at `cd6c9da6`, after 0.32.0:

- **The global medium and the height fog,** in closed form along each pixel's ray (`analytic.hlsli`
  `volume_analytic_segment`, 178-280), with 0.19.1's start and ramp and 0.20.0's own cap.
- **The `ALONG_VIEW` fields, and only those** (`analytic.hlsli` 120). Each is read once a ray where the ray meets
  `y = anchor_height` (`volume.hlsli` `volume_field_point`, 317-335): one texel and one noise value. These multiply the
  profile's closed form along the ray (`volume_profile_integral`, 428).
  - Since 0.29.0 an `ANCHOR_LIFT` field is read where the ray meets the anchor's surface (`_anchor`).
  - Since 0.32.0 the churn variant turns their noise and tilts an `ANCHOR_SLAB` field's plane (`_anchor_churn`).
- **The light:** the sky and the unshadowed sun, each medium's colour flat along the ray (233-264). There are no lamps,
  no point lights, no shadow map, no local volumes and no clearings.
- **The `IN_VOLUMES` variants** at ANALYTIC read the same block, every field level and unchurned (RFC 0029, question 4).

The empty-frame rule agrees: at ANALYTIC only an `ALONG_VIEW` field shows (`volumes.h` `btbh_volume_media_show`,
382-394; the header's empty-frame text, `btbh_gpu.h` 5358-5381; `BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY`, 5287-5298).

v2's slabs are textureless fields that aren't `ALONG_VIEW`, with `world_rect` all 0 (everywhere). They are
`slab_field` (`v2-game/src/volumes.rs` 313-331: the desert's storm, the jungle's mist, the ice's blizzard, the ground
fog) and the night mist (227-237). At ANALYTIC every one of them is gone; the fog of war (field 0, `ALONG_VIEW`) stays.

**When a frame runs ANALYTIC:** when the host asks for it, or on the `DEVICE` fallback. The fallback is a device that
can't make the grid's 3D RGBA16F and RGBA8 storage textures (`scene.c` `btbh_gpu_scene_volume_storage`, 13410-13423).

v2's presets ask `LOW` and up (`v2-game/src/graphics.rs` 803-806). Its phone Low runs the `LOW` grid too ("no
fallback needed", its `docs/volumes.md` 254-257), and the Deck runs `LOW` (806). So the storms and mists are lost only
on a device without those textures, none of the ones v2 has measured, or under `BTBH_VOLUMES_PROBE=analytic`. Item 5
is a fix for such devices. It doesn't change a frame v2 has captured.

### One lamp scale for every medium (item 3)

- **Where the scale applies:** `froxel.comp` `volume_light` multiplies the lamps and the point lights by `scales.y`
  (546-547), the setting's `local_light_scale` (`scene.c` 15914, 16019). It does so for every medium that takes local
  lights:
  - the global medium, always (312-313);
  - a field without `NO_LOCAL_LIGHTS` (386-387);
  - a local volume without it (416-418).
- **Why it can't be folded:** `volume_medium_add` (237-260) sums each medium's scattering into `scatter`, and into
  `scatter_local` when it takes local lights. `volume_lit` (562-578) then lights the sum once a froxel. So a share per
  medium has to weight that medium's `scatter_local`. It can't be folded into the albedo, as a field's
  `light_scale_256` is (`volumes.h` 2570-2574), because that scales the sun and the sky too.
- **v2:** the ground fog's lamps are x2 at dusk, x3 at night and x1 by day (its `docs/volumes.md` 180). They are the
  frame's `local_light_scale` (`v2-game/src/volumes.rs` 228 and 261; `NIGHT_LAMPS` 3.0, line 79). That lifts the lamps
  in everything else that takes them: the blasts' smoke (`v2-render/src/volumes.rs`, `no_local_lights: !b.lit`), the
  dust when its tune takes them, the gas, and the haze (the global medium).
- **Room in the structs:**
  - `BTBHGPUSceneVolumeField` is 112 bytes named end to end (`btbh_gpu.h` 5190-5225). `light_scale_256` took its last
    reserved bytes in 0.19.1, and its flags have bit 7 free.
  - `BTBHGPUSceneVolumes` (328 bytes, 5233-5285) has no free byte; its flags have bits 5-7 free (5081).
  - The GPU's field block has one float no shader reads: `misc.w` (`volumes.h` 78-86, packed 0 at 2563-2588).

### A clearing thins only by its shape (item 2)

- **The shader:** `froxel.comp` (279-299) thins the global medium and the fields by `1 - saturate(w)` (297), with w
  the shape's weight times its noise. The header says a clearing's density is ignored (`btbh_gpu.h` 5097-5100). The
  renderer packs it into the record's `center_density.w` (`volumes.h` 2593) and no shader reads it for a clearing.
- **Validation:** any finite `density` of 0 or more is accepted on a `CLEARS` volume (`btbh_volume_check_one`,
  396-460).
- **v2:** `FogFeed::clear` (`v2-game/src/ground_fog.rs` 235-300) fades the kaiju's wake by shrinking it: `across`
  times `k = (1 - age / WAKE_S)^0.7` (291). Its clearings have density 0 (`..Volume::default()`, 265-277).
- **Who sets a density on a clearing today:**
  - v2: 0.
  - CHIMERA: it has no clearings (`crates/btbh-gpu-sys/src/lib.rs` 133-151 builds boxes, flags `UNLIT` or 0).
  - The renderer's volumes smoke: 0 (`Tests/btbh_gpu_volumes_smoke.c` 815-816, 2444-2445).
  - The renderer's churn smoke: 0.9 (`Tests/btbh_gpu_volume_churn_smoke.c` `volumes_fill`, 465-486, with `CLEARS` at
    1542 and 1546).

  So `density` can't change its meaning on a clearing without a switch.

### The windows don't light the fog (item 1)

- **The fields reserved for it:** `cascade_scale` and `cascade_height` are in `BTBHGPUSceneVolumes` at 84 and 88
  (`btbh_gpu.h` 5280-5281, "accepted and not read yet").
  - They are validated (`volumes.h` 606-609).
  - RFC 0019 planned them: its Lighting table (509) and phase 2's "rest of the lights" (956), "the four quadrants at
    the froxel's x and z, averaged (isotropic), x `cascade_scale`, fading with height over `cascade_height`".
  - v2 and CHIMERA leave both 0 (`..Default::default()`: v2's `gpu.rs` 2449-2480, CHIMERA's `lib.rs` 152-168).
- **What the cascades leave:** a 2D field drawn from above, with no vertical extent.
  - Their light per field texel, arriving from four directions, is an RGBA16F quadrant atlas. There are three (`rc.c`
    2205-2214): [0] is this frame's finish, and [1] and [2] the filtered history by turns (3587-3594).
  - After the compose, `hrc_history_read_index` names this frame's filtered atlas, with its origin and cell
    (3855-3862).
  - Lit particles read it at their x and z, through the wrap for each of four directions, times twice
    `indirect_intensity` (`particle_lit.frag` 518-549). It is bound at their t4 (`scene.c` 10625-10636); the field is in
    `btbh_gpu_scene_particle_frame` (10532-10584).
- **The froxel pass runs before the cascades:**
  - The grids are encoded after the shadow maps (`scene.c` 19957-19960).
  - The cascades run at the end of the opaque step (21907-21995).
  - The volumes' apply runs in the first transparent step (20784-20797).
- **When the cascades are off:**
  - frames of two views (`BTBH_GPU_SCENE_RC_FALLBACK_VIEWS`), the radiance cascades' debug views, and the lean tier
    (v2's `graphics.rs` 902-904);
  - in v2, every preset: `PRESET_RC` is all `Off` ("All off on main", `graphics.rs` 545-560), because its glow row's
    Low costs 22-32 % of the GPU frame. The lit windows, signs, plates and gems glow by their emission and bloom then,
    and light nothing.

## Design

### Phasing

- **Phase 1, 0.33.0:** items 5, 3 and 2.
  - Item 5 is a packing rule and a flag.
  - Items 3 and 2 are a multiply each, in one pair of froxel variants that need no new block, slot or include.
  - About three or four days with the tests.
- **Phase 2 (planned for 0.34.0; parked by v2 on 2026-12-06 until a host ships cascades):** item 1.
  - It reads the cascades' atlas, a texture of another subsystem with its own lifetime and fallbacks.
  - It moves the grid's passes within the frame on the frames that read it.
  - It takes a sampler slot and a block, and adds an include.
  - Its smoke has to run the cascades.
  - About five to seven days.
- **The order inside the phases is v2's.** Phase 2's variants are phase 1's with one more define, so phase 1's two
  shaders keep their bytes in 0.34.0.

### Phase 1 (0.33.0)

#### 1. The device fallback's slabs (v2's item 5)

```c
/* BTBHGPUSceneVolumes.flags, after BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL (btbh_gpu.h 5080): */
    /* Since 0.33.0 (RFC 0030, asked for by Be The Bullet Hell v2): at QUALITY_ANALYTIC (asked, or on the DEVICE
       fallback) a field with a density, no texture and no ALONG_VIEW (a slab: mist, a storm, a ground fog) is drawn
       too, as an ALONG_VIEW field at its middle: its noise and world_rect are read once a ray, where the eye's ray
       meets y = (bottom + top) / 2, and its profile is integrated along the ray in closed form. With ANCHOR_SLAB and
       the window's volume anchor set, it is read where the ray first meets the anchor's surface lifted by that middle,
       and the slab is the plane tilted there (RFC 0029). The IN_VOLUMES variants take it level. A world_rect's walls
       lean along the view. From QUALITY_LOW up the bit changes nothing. Without it such a field isn't drawn at
       QUALITY_ANALYTIC, as before. */
    BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS = 1u << 5
    /* (Bits 6 and 7: refused.) */
```

- **No shader changes. The packing does it.** On a frame at ANALYTIC with the bit, after the churn's flags
  (`scene.c` 15900-15906), each such field's block in the analytic block gets:
  - `info[1] |= ALONG_VIEW`;
  - `misc[1] = (bottom + top) / 2`, its read plane;
  - and, with `ANCHOR_SLAB` and the anchor set, `| ANCHOR_LIFT`, so that the churn variant searches the surface.

  The froxel block isn't packed on such frames; the analytic block (16072-16102) and the `IN_VOLUMES` copy (16121) are.
- **What it draws:**
  - For a slab everywhere (`world_rect` all 0, v2's) the closed form along the ray is exact: the profile's integral,
    and `BY_HEIGHT`'s `|y|` rate.
  - The noise is read once a ray, at the middle plane. That is the approximation every `ALONG_VIEW` field already
    makes at ANALYTIC: the banks keep their size and place, but don't vary along the ray.
  - `INVERT` on a slab with no texture gives 0, as on the grid.
- **The middle plane:** the noise only needs a point in the slab, and the middle lies inside it whatever its profile.
  A ray that never meets it (a camera inside the slab looking up) reads at its own end point (`volume_field_point`'s
  rule).
- **An anchored slab** (`ANCHOR_SLAB`, the anchor set): the internal `ANCHOR_LIFT` makes the churn variant search where
  the ray meets `lift + middle`. RFC 0029's tilted plane is then taken there.
  - Without the search, the read point would be where the ray meets the level middle. On v2's hills that can be
    several cells off, and the plane through it would put the slab at the wrong height.
  - The search costs what 0.29.0 measured at ANALYTIC (`Cost`).
- **Light:** at ANALYTIC the slab takes the sky and the unshadowed sun, as every field there. The night fog's lamp pools
  are the grid's.
- **The `IN_VOLUMES` variants** read the same block (`in->analytic`), so a lit smoke puff inside the slab is fogged by
  what lies in front of it. They read it level and unchurned, with no anchor (RFC 0029's rule there).
- **What counts:**
  - With the bit, `btbh_volume_media_show` counts such a field at ANALYTIC, so a frame of only a slab draws instead of
    reporting `EMPTY`.
  - `btbh_volume_churn_runs` counts it too, so an anchored or churning slab runs the churn variant.
  - A helper, `btbh_volume_field_analytic(volumes, field)` (`ALONG_VIEW`, or the bit with no texture), replaces the
    two `ALONG_VIEW` tests (`volumes.h` 386-389, 1361).
- **What stays out:** a field with a texture that isn't `ALONG_VIEW`, the local volumes and the clearings. The bit's
  name says slabs. The same packing would draw a textured field, but its walls would smear along the view ("Not in
  this RFC").
- **Validation:** bit 5 is accepted at every quality, and bits 6 and 7 stay refused (`volumes.h` 561-563).

#### 2. The lamps' share per field (v2's item 3)

##### Where it can live

- **(a) A window-level table, set by a call: chosen.** Two floats, one a field, in a 32-byte struct with reserved words
  (phase 2 names one). It is state like 0.29.0's anchor and 0.32.0's churn: copied, kept across `set_volumes`, and
  cleared by NULL. v2 sets it when the look changes (a stage, the hour), not every frame.
- **(b) A call like `set_volume_churn` that names fields by mask with one scale:** the same bytes, but one scale for
  every named field. It can't give the khamsin's lit field 0 and the ground fog's field 1 different shares. With two
  fields a table is the simpler mask. A mask form only wins with many fields, or if it named the local volumes by a
  flag; but the volume flags have two bits left, and item 2 takes one.
- **(c) Growing the field struct** (112 to 128 bytes, `BTBHGPUSceneVolumes` 328 to 360):
  - It would compile for every host. CHIMERA fills the field as a bindgen struct literal with `..Default::default()`
    (`lib.rs` 169-190) and builds the C core from source at its pin. v2 does the same (`gpu.rs` `VolumeField::raw`,
    5755-5790). The Swift layer has no volume type. The renderer's smokes `memset`.
  - The GPU block needn't grow, since `misc.w` is free.
  - But it is a layout break (a **Breaking** entry, the header's offset comments, the tests' `_Static_assert`s) that
    CHIMERA would carry for nothing it uses. v2's coordinator asked for what packs cleanly instead.
- **(d) Reusing `light_scale_256`** with field flag bit 7 meaning "lamps only":
  - v2's ground fog needs both at once: "Light it scatters" x1.3, x0.7, x1 and "Lamps" x2, x3, x1 (its
    `docs/volumes.md` 179-180).
  - It would also spend the field's last flag bit.
- **(e) A share per local volume instead** (`BTBHGPUSceneVolume` has 10 reserved bytes): v2 would keep x3 on the frame
  and set its locals to a third. That is inverted, and the GPU record has no free word (eight `float4`, `volumes.h`
  65-75), so the record would grow for every froxel shader.

##### The API

```c
/* The window's volume light shares (RFC 0030, since 0.33.0): btbh_gpu_window_scene_set_volume_lights. 32 bytes:
   field_local_light_scale 0, reserved 8. */
typedef struct BTBHGPUSceneVolumeLights {
    /* fields[i]'s share of the lamps and point lights, times BTBHGPUSceneVolumes.local_light_scale: finite, >= 0
       (0: 1, as without the call). A field that takes no local light (UNLIT, NO_LOCAL_LIGHTS) takes none whatever its
       share. The global medium and the local volumes take local_light_scale alone. */
    float field_local_light_scale[BTBH_GPU_SCENE_VOLUME_FIELD_COUNT];
    uint32_t reserved[6];     /* 0 (RFC 0030 phase 2 names reserved[0]) */
} BTBHGPUSceneVolumeLights;

/* Sets the window's volume light shares (RFC 0030, since 0.33.0, asked for by Be The Bullet Hell v2, whose night fog
   took its lamps x3 and lifted them in its smoke and gas with it). Copied; it stays until the next call, for every
   scene present and prewarm, with or without volumes set. NULL clears it. It doesn't make a frame draw. Refused with
   BTBH_GPU_INVALID_ARGUMENT, keeping the shares it had: a NULL window, a share that isn't finite or is below 0, a
   reserved word not 0. report may be NULL. Call it on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_volume_lights(BTBHGPUWindow *window, const BTBHGPUSceneVolumeLights *lights,
                                                      BTBHGPUSceneReport *report);
#define BTBH_GPU_SCENE_HAS_VOLUME_LIGHTS 1
```

##### The rule

- A field's lamps and point lights are `local_light_scale x share` (`share` 1 for 0), the lamps unchanged in falloff
  and phase.
- The point lights are still eased under `point_light_ceiling` against the froxel's whole light (`volume_lit`,
  `volume_ease_points`, 550-578). A share lifts what goes in; the ceiling still bounds what comes out.
- The sun, the sky and the emission don't change. Neither does the mixture's phase: its g is weighted by the medium's
  whole scattering, as today.
- **In the shares variants** `volume_medium_add` takes a `local_share`: `field.misc.w` for a field, 1 for the global
  medium and the volumes. It adds `s * local_share` to `scatter_local` and `s` to `scatter` and the phase's weight.
- **The packing:** a frame that runs the shares variants packs each field's resolved share into `misc[3]`
  (`btbh_volume_pack_field`, `volumes.h` 2563-2588). Every other frame packs 0 there, as before.
- **Phase 2:** the cascades' light joins the lamps there, so a field's share scales it too (question 7).

#### 3. A clearing's strength (v2's item 2)

##### The options

- **(a) `density` as the share, switched on by a volume flag bit: chosen.** The ask, exactly, with no layout change
  and no meaning changed for a host that doesn't set the bit. It spends bit 6, and leaves bit 7.
- **(b) `density` as the share with no bit,** 0 meaning the whole clearing (today's) and 1 and up the same:
  - The renderer's churn smoke would change: its clearings have 0.9.
  - So would any host that left a density on a clearing, which the header has always allowed.
  - A wake fading toward 0 would jump to the whole clearing at 0, so the host would have to drop it first.
- **(c) A share in `reserved16`** (0 meaning whole): the same jump at 0, and a field the ask didn't name.

The coordinator's note was that item 2 can wait rather than force a layout break. (a) breaks nothing, so it ships
in phase 1.

##### The API

```c
/* BTBHGPUSceneVolume.flags, after BTBH_GPU_SCENE_VOLUME_CHURN (btbh_gpu.h 5109): */
    /* Since 0.33.0 (RFC 0030, asked for by Be The Bullet Hell v2), with CLEARS (refused without it): density, 0..1, is
       the share the clearing thins. Inside its shape the global medium and the fields thin by
       1 - density * saturate(w), w its shape's weight times its noise. 1 is CLEARS without the bit; 0 thins nothing
       (the volume is skipped, as a volume of density 0 is, and counted in volumes_culled). So a clearing can fade in
       place. */
    BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE = 1u << 6
    /* (Bit 7: refused.) */
```

- **Refused:** bit 6 without `CLEARS`; with it, a `density` above 1. 0..1 is checked as `edge_softness` is.
- **Counted:** a `CLEARS_SHARE` volume of density 0 doesn't count (`btbh_volume_counts`, `volumes.h` 364-366), so it
  isn't packed.
- **In the shares variants** the clearing's line (`froxel.comp` 297) becomes
  `clear *= 1.0f - saturate(w) * record.center_density.w`.
  - A frame that runs them packs a clearing's share there: its density with the bit, 1 without.
  - Every other frame packs the host's density there, as 0.32.0 does, unread.
- **It combines with everything:** with `CHURN` (the ragged edge turns), with any shape, and with several clearings
  (their factors multiply, as today).

#### 4. The passes (phase 1)

- **Two variants,** 0.32.0's churn variants with `BTBH_VOLUME_SHARES 1`:

  | File | Defines | Slots |
  | --- | --- | --- |
  | `production_volume_froxel_anchor_churn_shares.comp` | anchor, churn, shares | heightfield 6, records 7 |
  | `production_volume_froxel_global_cap_anchor_churn_shares.comp` | global cap, anchor, churn, shares | the same |

  - **Their block is the churn variants'** (`BTBHVolumeFroxelChurnUniforms`, `volumes.h` 218-222): the shares ride in
    the field block's `misc.w` and the clearing record's `center_density.w`. They have the same seven samplers and the
    same bindings (`scene.c` 15684, 16229-16263).
  - **The superset, as RFC 0029 did:** a frame that uses the shares without a churn or an anchor still runs the turn
    at `(1, 0)` and binds the window's 1 x 1 fallback field in the heightfield's slot, never read. Without it, two
    more pairs (shares alone, shares with the anchor) would be needed. v2, the only user, runs the churn variants once
    it adopts 0.32.0.
  - **The source:** the new code sits under `#if BTBH_VOLUME_SHARES` in `froxel.comp` alone, at the clearing's line
    and `volume_medium_add`. There is an `#error` without `BTBH_VOLUME_CHURN`, as the churn has one without the anchor
    (41-43).
  - **CMake:** the two specs go after 0.32.0's (`CMakeLists.txt` 446-451), with a dependency rule beside 738-746. That
    rule's pattern, `anchor_churn\.(comp|frag)$`, doesn't match `_shares`.
- **No analytic variant:** ANALYTIC draws no lamps, no point lights and no local volumes.
- **When they run:** from `LOW` up, when either holds:
  - the light call gives a share other than 1 to a field with a density that is lit and takes local lights;
  - the setting has a drawn `CLEARS_SHARE` volume with a density below 1.

  Otherwise the frame runs what 0.32.0 runs: the churn variants, the anchor variants, or the base passes. A share of 1
  (or 0) and a clearing at 1 run nothing new, so a host prewarms with the shares it will use set.
- **`scene.c`:**
  - `btbh_gpu_scene_volume_shares_runs` sits beside `_churn_runs` (15560).
  - The ensure (15659-15690) picks the variant.
  - The packing (15847-16132) treats a shares frame as a churn frame: the anchor's block or the fallback field, the
    churn block and the fields' churn flags. It adds the shares.
  - The encode (16200-16207) picks the pipeline.
- **Prewarms** make the variants for the setting, shares and churn set when they run. A present or prewarm that needs
  a missing variant fails with `BTBH_GPU_INVALID_ARGUMENT`, naming it.
- **The C reference:**
  - `btbh_volume_medium_at_churned` (`volumes.h` 1575-1692) reads the shares when its read says so: a new `shares`
    member of `BTBHVolumeChurnRead` (1452-1457), false in every existing caller. So `btbh_volume_medium_at` and its
    callers read as today.
  - New helpers: `btbh_volume_shares_runs`, `btbh_volume_field_share` and `btbh_volume_clear_share`.
- **Metal:** the MSL is generated and checked here. The metallibs and the smoke on Metal are the Mac's to run.

#### How v2 would use phase 1

- **The fallback's slabs:** `ANALYTIC_SLABS` on every setting, as it sets `PREWARM_IN_VOLUMES` (`gpu.rs` 2451-2457).
  It costs nothing at `LOW` and up.
- **The lamps:**
  - `local_light_scale` becomes the locals' and the haze's (1, or its choice).
  - `set_volume_lights` gives field 1 the ground fog's x2, x3 or x1 (`a.lamps`) or the night mist's `NIGHT_LAMPS`, when
    the stage or the hour sets it. NULL clears it on other stages.
- **The wake:** at its full size with `CLEARS_SHARE` and density `k` (`ground_fog.rs` 291-296), instead of `across * k`.
  The blasts' rings can open and fill the same way.
- **Its switch:** each under its `HAS_` macro and a switch of its own. With them off, the frames are 0.32.0's.

### Phase 2 (parked: when a host ships cascades): the cascades' light in the volumes (v2's item 1)

Parked by v2 on 2026-12-06 ("Decisions (v2, 2026-12-06)"): every shipped v2 preset has the cascades off. The design
below is the plan for the day a host ships them; "0.34.0" in it reads as that release.

#### Which cascade, at what height

- **The texture:** the cascades' filtered quadrant atlas, `hrc_quadrant_textures[hrc_history_read_index]` after this
  frame's compose (`rc.c` 3855-3862), the one the lit particles read. The holographic cascades' coarser levels are
  merged into it (`production_hrc_merge_up`, `_merge_down`, `_finish`), so no other cascade is needed. It is RGBA16F,
  four rows of the field's size: one row a direction.
- **The height:** the field is flat, drawn from above.
  - Its light at a texel is what a receiver there takes: on the street; on a roof with `source_tops`, where a ray
    passes over sources lower than its start (`btbh_gpu.h` 1156-1183).
  - So the volume takes it at full strength at and below a base, and fading upward over `cascade_height`.

#### The read

```text
cell  = (p.xz - origin) / cell_size       origin, cell: hrc_history_origin_x/z, hrc_history_cell_size (this frame's)
                                          0 outside [0, width) x [0, height): source_field_width/height
uv    = saturate((cell - 0.5 tops + 0.5) / (width, height))   tops: 1 with source_tops (as the particles read it)
q_k   = atlas(uv.x, (k + uv.y) / 4), k = 0..3
d_k   = (+-0.83844, 0.54499, 0), (0, 0.54499, +-0.83844)       quadrant k's direction (particle_lit.frag 520-525)
C(p)  = 2 indirect_intensity * cascade_scale * fade(p) * (1/4) sum_k q_k * phase(g, dot(-d_k, view))
fade  = 1 for h <= 0, saturate(1 - h / H) above, h = p.y - base, H = cascade_height (0: 1)
base  = cascade_base, plus the volume anchor's lift at p.xz when one is set (RFC 0029's slab read, shared)
```

- **The phase:** `volume_phase` is 4 pi times Henyey-Greenstein, so 1 at g = 0. There C is the four quadrants' mean,
  times the particles' factor (2 x `indirect_intensity`). With a forward g the fog glows toward the windows the eye
  looks at. RFC 0019 said "averaged (isotropic)"; the phase costs four evaluations (question 7).
- **A local light:** C joins the lamps after their scale (`froxel.comp` 546):
  - The media that take lamps take it: not `UNLIT`, not `NO_LOCAL_LIGHTS`, and the global medium when lit.
  - Item 3's field shares scale it.
  - It isn't eased, as the lamps aren't, and it stops at 65504 with the rest. The global-cap variant's own colour
    takes it with the lamps (`volume_lit_global`, 597-621).
- **The base:** `cascade_base`, world y, is the light struct's `reserved[0]`, named in 0.34.0:

  ```c
      /* (Since 0.34.0, RFC 0030 phase 2, was reserved[0]) the height the cascades' light fades upward from, over
         cascade_height (BTBHGPUSceneVolumes): world y; with the window's volume anchor set, over the anchor's lift at
         each x, z (0: the lift itself). Finite. */
      float cascade_base;
      uint32_t reserved[5];
  ```

  Without the call the base is world y 0 (or the anchor's lift). Zero bits are 0.0f, so a host that zeroed
  `reserved[0]` reads as before.
- **`cascade_scale` and `cascade_height`** are read from 0.34.0: the rule above replaces the header's "accepted and
  not read yet". A host that set them early would change. None of the three games does.

#### When it is read, and the frame's order

- **(a) This frame's light: chosen.** On a frame that reads the cascades, the grid's passes (`scene.c` 19957-19960)
  are encoded after the cascades' compose (21991-21993), before the first transparent step.
  - Nothing between the two places reads the grid: the opaque pass doesn't, and the apply, the `BEFORE_VOLUMES` batches
    and the `IN_VOLUMES` batches come later.
  - The packing stays where it is. The cascade block is filled at the encode from the runtime, as
    `btbh_gpu_scene_particle_frame` fills the particles'.
  - If the cascades' dispatch fails that frame (21994-22010), the variant runs with scale 0 and the fallback texture:
    phase 1's frame.
  - Other frames keep 0.33.0's order.
- **(b) Last frame's light, read where the grid runs today.** At that point `hrc_quadrant_textures[read_index]` holds
  last frame's filtered atlas, which this frame's cascades only read. This needs no move, but:
  - the light is a frame late, at last frame's origin;
  - an invalidation (`rc.c` 4019-4020) or a tier change that remakes the atlases leaves it stale or undefined, so the
    read would need the cascades' generation and layout checked;
  - this frame's lit particles take a different frame's light than the fog around them.

#### Slots, block and variants

- **Slots:** the froxel pass samples six textures (`froxel.comp` 47-60), seven with the heightfield (76), and the
  records' buffer comes after them. SDL allows sixteen a stage (RFC 0019: the lit particle uses "ten of SDL's
  sixteen").
  - The cascades' variant binds the atlas at t7 with the cascades' sampler (`radiance_cascades.sampler`).
  - The records move to t8, as 0.29.0 moved them from 6 to 7. That is eight samplers.
- **Block:** a 48-byte `BTBHVolumeCascadeUniforms` after the churn block:
  - `field`: origin x, origin z, 1 / cell, the scale `2 * indirect_intensity * cascade_scale`;
  - `size`: width, height, 1 with `source_tops`, 1 / H;
  - `base`: `cascade_base`, 1 with the anchor, 0, 0.
- **Files:** `production_volume_froxel_anchor_churn_shares_cascades.comp` and its global-cap twin, phase 1's with
  `BTBH_VOLUME_CASCADES 1`. Their code is a new include, `production_volume_cascades.hlsli`, read under the define in
  `froxel.comp`. 152 to 154. (On phase 1 as built, 154 shaders, probably four files, the shares-only pair's
  `_cascades` too for the same Adreno reason: 158; at least the churn shares pair's two, 156.)
- **When they run:** all of these hold:
  - the frame is at `LOW` or up;
  - `cascade_scale` is above 0, and so is `indirect_intensity`;
  - the cascades run this frame (`setup.radiance_cascades_active`, `scene.c` 13894-13897: one view, not the lean tier,
    not a debug view, a tier on);
  - a medium that takes local lights shows: a lit global medium, a lit field with a density, or a lit drawn local
    volume.
- **Neither ANALYTIC nor split frames:** ANALYTIC takes no lamps and no cascades; a split frame has no cascades. The
  `IN_VOLUMES` variants take the light from the grid.
- **The history:** the grid keeps only the sun's visibility (`froxel.comp` 634-656). The cascades' light is this
  frame's, filtered over frames by the cascades' own temporal pass.
- **`BTBH_GPU_SCENE_HAS_VOLUME_CASCADES`** marks 0.34.0.

## Identity

- **Shaders: 150 now, 152 after phase 1, 154 after phase 2.** (As built: 154 after phase 1, and 156 to 158 after
  phase 2.)
  - **The existing outputs keep 0.32.0's bytes:** all 453 of them (the 150 shaders' SPIR-V, MSL and reflection, and
    the three assets).
    - Phase 1 changes one source's text, `froxel.comp`, under `BTBH_VOLUME_SHARES`.
    - Item 5 changes no shader.
    - Phase 2 adds `BTBH_VOLUME_CASCADES` code to `froxel.comp` and a new include. 0.33.0's 465 outputs keep their
      bytes (its 154 shaders as built, three outputs each, and the three assets; 459 for the design's 152).
  - That includes the six existing froxel files, which include `froxel.comp`.
- **A host that sets none of the new things** packs the same blocks and records and runs the passes it ran, to the
  byte. Such a host:
  - sets no bit 5 in the volumes' flags;
  - makes no light call, or clears it, or gives shares of 0 or 1;
  - sets no `CLEARS_SHARE`;
  - leaves `cascade_scale` at 0.

  The renderer's 20-run identity check against 0.32.0's images (plain, shared meshes, no runs, runs verified, and the
  same four through `present_views`) expects 0 px different and 0 run-verify mismatches. `btbh_gpu_volumes_smoke` with
  `BTBH_VOLUMES_SMOKE_REFERENCE_SHADERS` set to 0.32.0's shaders expects 0 px.
- **Inside the variants, what doesn't use a feature reads as before:**
  - a share of 1 and a clearing without the bit multiply by 1;
  - a cascade scale of 0 adds 0.

  So a shares frame that uses neither is the churn variants' frame, and a cascades frame at scale 0 is the shares
  frame. This holds to the byte where the driver's compiler contracts the variant's arithmetic as the base pass's. As
  0.32.0 found (`btbh_gpu.h` 5526-5530), that was measured with Vulkan on one driver and is unverified on Metal.
- **Item 5's identity:** with the bit, a textureless slab draws exactly what the same field with `ALONG_VIEW` and
  `anchor_height = (bottom + top) / 2` draws (and `ANCHOR_LIFT` for an anchored one), because the packed block is the
  same. The smoke asserts it to the byte, in the output and the HDR target.
- **Who changes:** v2's frames, only where it sets the new things. CHIMERA's frames don't change.

## Cost

**Phase 1:**

- **Item 5,** at ANALYTIC: one field more a pixel. That is no texel, one noise value (ANALYTIC's one octave) and the
  closed form: estimated about +0.005 ms at 1440p, against the pass's 0.2 ms (RFC 0019, 1348).
  - An anchored slab also searches the anchor's surface a pixel: 0.29.0 measured that search at +0.104 ms at 1440p
    ANALYTIC (RFC 0019, 1993-1997).
  - At `LOW` and up the bit costs nothing.
- **Items 3 and 2:** a multiply a field and a multiply a clearing, a froxel.
  - The variants' fixed cost is the churn variants', which they carry: the turned noise even at `(1, 0)` (about 20 %
    more noise ALU on every noisy medium), the heightfield's sampler and a longer block. RFC 0029 estimated under
    0.005 ms at the Deck preset and 0.02-0.03 ms at 4K `HIGH` (churn and slab on); it wasn't measured.
  - For v2, which runs the churn variants anyway once it adopts 0.32.0, the shares add about nothing.
- **CPU:** the setter copies 32 bytes; a frame packs two floats and a clearing's share.
- **Memory:** the two variants' pipelines.

**Phase 2:** four bilinear RGBA16F taps, four phase evaluations and at most one heightfield read a lit froxel. The
read is shared with the anchored slab's when there is one.

| This PC (RTX 3070 Ti) | Deck (`LOW`, 64 x 40 x 32) | 1440p (`MEDIUM`, 96 x 54 x 48) | 4K (`HIGH`, 160 x 90 x 64) |
| --- | --- | --- | --- |
| Estimate: the cascades' light in the fog | under +0.005 ms | about +0.005 | about +0.01 |

- **The basis:** 0.29.0's anchor search, 21 reads a froxel, measured +0.014 ms at the Deck preset and +0.025 at 4K
  `HIGH` (RFC 0019, 1993-1997). Four taps are about a fifth of that.
- **The move** changes no work, only where the grid's passes sit in the command buffer on those frames.
- **The cascades themselves aren't the fog's cost:** v2's glow row's Low costs 22-32 % of its GPU frame
  (`graphics.rs` 545-559).
- **The phone:** v2's phone Low runs the lean tier, which refuses the cascades, so phase 2 costs nothing there.
  Phase 1 costs the churn variant's registers (RFC 0029's risk, measured in v2's gate B).

**What to measure,** under the perf lock: `btbh_gpu_volumes_bench`, each case paired with the same setting without it.
Report `volume_ms` medians of 520 frames over 48 rounds, as 0.29.0, at the Deck preset (`LOW`), 1440p `MEDIUM`, 4K
`HIGH` and 1440p `ANALYTIC`, one view and split.

- `BTBH_VOLUMES_BENCH_SHARES=pair`: both fields with a share, and four clearings at half.
- `BTBH_VOLUMES_BENCH_ANALYTIC_SLAB=pair`, at `ANALYTIC`: a slab with the bit, against its `ALONG_VIEW` twin (the frame
  without the bit draws nothing of it).
- Phase 2: `BTBH_VOLUMES_BENCH_CASCADES=pair`, with the cascades on and a row of emitters, `cascade_scale` 1 against 0.

**Risks:**

- **Item 5 helps a device v2 hasn't got.** Its presets, phone Low and the Deck all run the grid. If v2 meant a path
  that does run ANALYTIC, it isn't in its code at `b44fff3f0`.
- **Item 1 lights nothing in v2's shipped presets.** The cascades are off in all four, and the lean tier refuses them.
  The look v2 wants needs the glow row on, at its 22-32 % cost.
- **The superset's fixed cost:** a frame with only a share runs the churn and anchor code (a fallback heightfield, the
  turn at `(1, 0)`). On the Adreno that may cost registers, as RFC 0029 warned.
- **Phase 2's move:** a second place where the grid is encoded, on the frames that read the cascades. The smoke
  covers both orders and the cascades' failure path.
- **Metal:** the variants' identity (shares at 1, scale 0) is unverified there, as 0.32.0's churn variants' is.

## Tests

**CPU** (`Tests/btbh_gpu_volumes_test.c`):

- **Item 5:**
  - The packing: with the bit at ANALYTIC a textureless field not `ALONG_VIEW` packs `ALONG_VIEW` and its middle. With
    `ANCHOR_SLAB` and an anchor it also packs `ANCHOR_LIFT`.
  - Packed as 0.32.0, byte for byte: without the bit, at `LOW`, a textured field, and an `ALONG_VIEW` field.
  - `btbh_volume_media_show` and `btbh_volume_churn_runs` at ANALYTIC, with and without the bit.
  - The analytic closed form for a slab everywhere, against a fine march along the ray with the noise held, within
    1e-4.
- **Item 3:**
  - The setter's refusals: NaN, infinity, a negative share, each reserved word, a NULL window.
  - `btbh_volume_shares_runs`.
  - The reference, with no other medium: field 1 at share 3 under `local_light_scale` 1, against share 1 under
    `local_light_scale` 3, within 1e-6 relative.
  - A `NO_LOCAL_LIGHTS` field ignores its share.
- **Item 2:**
  - Refusals: bit 6 without `CLEARS`; a density above 1 with it; bit 7.
  - A density of 1 thins as `CLEARS` does, to the bit; a density of 0 isn't counted; the thinning is `1 - s w` for s in
    0..1.
- **Phase 2:** `C(p)` against the particles' read of the same atlas (the field's cells, the half-texel shift with
  tops); the fade at, below and above the base; the anchor's lift added; the phase at g 0 is the mean.

**GPU** (`Tests/btbh_gpu_volume_shares_smoke.c`, a new ctest target, 640 x 360, `NO_TEMPORAL`, the grid read through
`btbh_gpu_window_scene_volume_textures`, `internal.h` 1059-1067):

- **Item 5,** at ANALYTIC asked and on the `DEVICE` path (`BTBH_DEBUG_VOLUMES_NO_STORAGE=1`):
  - The slab with the bit draws its `ALONG_VIEW` twin's frame to the byte, in the output and the HDR target.
  - Every pixel against `btbh_volume_analytic`, at most 0.1 % outside 1 % + 2e-3.
  - The report: `EMPTY` without the bit for a setting of only the slab; drawn with it.
  - An anchored slab on the anchor smoke's ridges: against the smoke's own tilted plane at the searched point.
  - An `IN_VOLUMES` quad inside the slab is fogged by it with the bit, and not without it.
- **Item 3:**
  - Per froxel against the C reference, at `LOW` and `MEDIUM`.
  - Share 3 under scale 1 against scale 3, within the half float's rounding.
  - The lamps' pool in the fog brightens, and a local volume beside it doesn't.
- **Item 2:**
  - Per froxel against the C reference at densities 0.25, 0.5 and 0.75.
  - The transmittance through the clearing's core falls as its density does.
  - Density 1 against `CLEARS` alone: 0 texels. Density 0 against no volume: 0 texels.
- **Negative controls**, each 0 px against 0.32.0's frames, and running the passes 0.32.0 ran (the lazy log names no
  `_shares`):
  - no call; the call cleared; shares of 0 and of 1;
  - `CLEARS_SHARE` at density 1;
  - bit 5 at `LOW`;
  - bit 5 with only an `ALONG_VIEW` field.
- **Prewarm:** with the shares and a half clearing set, nothing is made after the prewarm at `LOW`, `MEDIUM` (one view
  and two) and with the global cap. Without the prewarm, the lazy log names the variant. A shader directory without it
  fails the frame that needs it, naming it.

**GPU, phase 2** (`Tests/btbh_gpu_volume_cascades_smoke.c`): the cascades on, a row of emitters beside a lit slab.

- **Per froxel:** the atlas read back (`btbh_gpu_window_scene_cascade_textures`, `internal.h` 1016-1021), the expected
  light computed on the CPU, at most 0.1 % of froxels outside 1 % + 2e-3.
- **The fade:** none above `base + H`; full below the base; over the anchor's lift with an anchor.
- **The phase:** at g 0.6 the side toward the emitters is brighter.
- **Controls:**
  - scale 0 is the shares frame to the byte;
  - a split frame takes none;
  - a failed dispatch of the cascades draws the shares frame (a new test hook, `BTBH_DEBUG_RC_FAIL_DISPATCH=1`, as
    `BTBH_DEBUG_VOLUMES_NO_STORAGE` is one);
  - `NO_LOCAL_LIGHTS` media take none.

**Release checks:**

- `check.ps1`, one target more each phase;
- the 20-run identity, plain and runs verified;
- the 453 existing outputs against a 0.32.0 build's (465 against 0.33.0's for phase 2: its 154 shaders as built);
- the Swift suite with the GPU tests, with no expectation changed;
- clang `-Wall -Wextra -Wpedantic -Werror` on the touched files and the smokes, natively and with `__APPLE__`;
- the bench (above).

## Not in this RFC

- **Textured fields that aren't `ALONG_VIEW` at ANALYTIC.** The same packing would draw them, with their walls smeared
  along the view. A later minor if asked.
- **Local volumes, clearings, lamps or point lights at ANALYTIC.**
- **A lamp share for the global medium or for each local volume.** The light struct's reserved words can take a global
  share. A per-volume share needs a word the GPU record hasn't got.
- **A cascades' share per field,** apart from item 3's share. Reserved words, if asked.
- **The cascades at ANALYTIC, and the windows' light without the cascades** (for instance a blurred emission field
  drawn from above). The latter is a separate RFC if v2 wants the night fog lit while the cascades stay off.
- **The `IN_VOLUMES` variants at ANALYTIC taking the anchor** (no slot; RFC 0029).
- **Growing the field struct.** A breaking release with more reasons can fold the shares in.
- **The Swift layer,** which has no volume API.

## Questions for v2

Each has a default. Answer only where you want otherwise. v2 answered on 2026-12-06 ("Decisions (v2, 2026-12-06)"):
every default, phase 2 parked; each question's decision follows it.

1. **Order and phasing.** Phase 1 in 0.33.0: items 5, 3 and 2. Phase 2 in 0.34.0: item 1, which reads the cascades,
   moves the grid in the frame and needs the cascades in its tests. Default: as here.
   **Decided:** phase 1 in 0.33.0, built; phase 2 parked, "phase 2, when a host ships cascades".
2. **Item 5 opts in** through `BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS` (volumes flags bit 5), set on every setting.
   - It reads each slab once a ray at its middle height, over the anchor for an anchored slab.
   - The `IN_VOLUMES` variants take it level.
   - Textured fields not along the view stay out.

   Your presets, phone Low and the Deck run the grid, so it changes none of your measured frames. Default: as here.
   The alternative is to make it automatic, with no bit. Then every host's ANALYTIC frames with such a slab change:
   only yours and the renderer's smoke have one.
   **Decided:** the default (opt-in, packing only), item 5 the lowest of phase 1's three, kept as a fallback for a
   device without 3D RGBA16F storage.
3. **Item 3's home:** `btbh_gpu_window_scene_set_volume_lights`, a share for each field, times `local_light_scale`, 0
   meaning 1, kept until the next call. The alternatives:
   - a mask with one scale, which can't tell your two fields apart;
   - growing the field struct, a layout break.

   Default: the table.
   **Decided:** the table.
4. **What a share scales:** a field's lamps and point lights (and from phase 2 the cascades' light). The global
   medium (your haze) and the local volumes keep `local_light_scale` alone, so at night you would set it to 1 and give
   field 1 its x3. Default: as here.
   **Decided:** as here (the cascades' part parked with phase 2).
5. **Item 2 takes a bit:** `BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE` (volume flags bit 6). With it, `density` 0..1 is the
   share, and 0 skips the volume. The alternative: `density` as the share with no bit, 0 meaning the whole clearing as
   today. That changes any host's clearing that carries a density, and a fade must drop the volume before 0. Default:
   the bit.
   **Decided:** the bit.
6. **The cascades' light is this frame's:** on the frames that read it, the grid's passes move after the cascades'
   compose. The alternative: read last frame's atlas before the cascades run, with no move, a frame late, with the
   cascades' generation checked. Default: this frame's.
   **Decided:** the default, parked with phase 2.
7. **The cascades' light is a local light seen through the phase:**
   - each quadrant goes through the medium's phase at its direction (the mean at g 0);
   - the media that take lamps take it, and item 3's shares scale it.

   RFC 0019 said isotropic. Default: the phase, and a local light.
   **Decided:** the default, parked with phase 2.
8. **The height fade:** linear from a base to `cascade_height` above it (0: 1 unit). The base is the volume anchor's
   lift where one is set, plus `cascade_base` (the light struct's first reserved word, named in 0.34.0; world y without
   an anchor). Default: as here.
   **Decided:** the default, parked with phase 2.
9. **The cascades are off in every preset you ship** (`graphics.rs` `PRESET_RC`; the lean tier refuses them; split
   frames have none). Item 1 lights the fog only where your glow row turns them on. Default: build it as asked in
   phase 2. A source of the windows' light without the cascades would be its own RFC.
   **Decided:** v2 has no plan to turn the cascades on in a shipped preset: phase 2 is parked until a host ships them.
10. **Additive, and the shader count:** 0.33.0 adds a call, two flag bits and two variants (152); 0.34.0 adds two more
    (154) and reads `cascade_scale` and `cascade_height` at last. The existing shaders keep their bytes, and your
    frames with the new things unset are 0.32.0's to the pixel. Default: as here.
    **Decided:** additive, as here; as built phase 1 adds four variants (154, "As built, phase 1"), and phase 2's
    variants (probably four on those, 158; at least two, 156) wait with it.

## Decisions (v2, 2026-12-06)

v2 answered through its coordinator on 2026-12-06:

1. **Phase 1 goes ahead with every default** (questions 2 to 5 and 10). Item 5 is confirmed as the lowest priority of
   the three: it stays opt-in and packing only, a fallback for a device without 3D RGBA16F storage. v2's phone Low and
   the Deck run the `LOW` grid.
2. **Phase 2 (item 1) is deferred indefinitely:** every shipped v2 preset has the cascades off, and v2 has no plan to
   turn them on. It is parked as **phase 2, when a host ships cascades**; its design (questions 6 to 9) stays as the
   plan for that day.
3. **The Adreno concern** ("Risks", the superset's fixed cost): if it can be done cleanly, a frame that uses only the
   shares, or only `CLEARS_SHARE`, should not pay for 0.32.0's anchor and churn code, as a separate permutation or a
   uniform branch that compiles out, with the shader count kept reasonable. v2's gate B measures the registers and the
   cost with the shares on and off either way. Built as a separate permutation ("As built, phase 1").

## As built, phase 1 (0.33.0)

Built on `feature/0.33.0-fog-asks` with every default. Where the build differs from the design above:

- **Four variants, not two: 154 shaders** (v2's third answer, the Adreno concern). The design's superset ran 0.32.0's
  anchor and churn code on a frame with only a share or only `CLEARS_SHARE`. As built a frame packs and runs:

  | Frame | Variant | Slots, block |
  | --- | --- | --- |
  | shares, no churn and no anchor | `production_volume_froxel_shares.comp` (`_global_cap_shares` with the global cap) | the base pass's (records 6, `BTBHVolumeFroxelUniforms`) |
  | shares with a churn or an anchored field | `production_volume_froxel_anchor_churn_shares.comp` (`_global_cap_anchor_churn_shares`) | the churn variant's (heightfield 6, records 7, `BTBHVolumeFroxelChurnUniforms`) |

  A separate permutation, not a uniform branch: a branch on a uniform doesn't compile out, and a GPU allocates
  registers for the longest path either way, so only a variant without the code spares them. The shares-only pair is
  the base pass plus the shares' few operations (SPIR-V 61,028 and 62,668 bytes, against the churn shares pair's 73,536
  and 75,176).
  An anchored `ALONG_VIEW` field with a share runs the churn shares variant at the turn `(1, 0)`, as 0.32.0's churn
  without an anchor runs its superset; no `_anchor_shares` pair. The `#error` is now "the shares with the anchor need
  the churn".
- **The field's share is added after `volume_medium_add`, as what it takes beyond 1:**
  `scatter_local += sigma * albedo * (misc.w - 1)` for a lit field that takes local lights, `volume_medium_add` itself
  unchanged (the design passed a `local_share` into it). The first build multiplied `s * local_share` inside it: a share
  of 1 then left 1 of 68,096 froxels outside the shared field one half-float step off the frame without the call (the
  driver contracted the variant's sum otherwise than the base pass's). Adding `s * 0` after the unchanged sum leaves it
  the base pass's whatever the compiler contracts. The C reference does the same (`btbh_volume_medium_add_share`).
- **Three `HAS_` macros, one a feature:** `BTBH_GPU_SCENE_HAS_VOLUME_ANALYTIC_SLABS`, `_HAS_VOLUME_LIGHTS` and
  `_HAS_VOLUME_CLEARS_SHARE` ("How v2 would use phase 1": each under its own switch).
- **The C reference's names:** `btbh_volume_lights_check` (a message naming the word, instead of `_problem`),
  `btbh_volume_field_share`, `btbh_volume_clear_share`, `btbh_volume_shares_runs`, `btbh_volume_field_analytic`,
  `btbh_volume_pack_analytic_slab`, `btbh_volume_medium_add_share`, and `btbh_volume_froxel_churned` and
  `btbh_volume_froxel_global_cap_churned` (the froxel and its global-cap form with a `BTBHVolumeChurnRead` and the
  shares; the old names call them with `NULL` and false).
- **The shares are an argument, not a member of `BTBHVolumeChurnRead`:** `btbh_volume_medium_at_shared(..., read,
  shares, out)`, which `btbh_volume_medium_at_churned` calls with false. A new member would leave the existing smokes'
  and tests' positional initializers (`{&block, NULL, NULL, NULL}`) one short, which clang's `-Wextra`
  (`-Wmissing-field-initializers`) refuses with `-Werror`, the Mac build's flags.
- **The smoke** is `btbh_gpu_volume_shares_smoke` as planned; the bench's `BTBH_VOLUMES_BENCH_SHARES` and
  `_ANALYTIC_SLAB` cases aren't built (gate B measures on v2's side).
- **After review 1** (of `8adf7562`):
  - **A share above 65504 is refused** (a half float's largest), with those the design refused, keeping the shares
    it had. A finite share as large as `FLT_MAX` overflowed `sigma * albedo * (share - 1)` to infinity, and infinity
    times a froxel no lamp reaches is NaN, which the half texel turns to 65504 (and a GPU's `min` of NaN is
    undefined).
  - **A clearing's half-axes are checked with `CLEARS` whatever its density.** A `CLEARS_SHARE` clearing at 0 isn't
    counted (`btbh_volume_counts`), so the first build took one whose half-axes don't span space; the header always
    said a `CLEARS` volume's must.
  - **A `CLEARS_SHARE` clearing runs the variants when it is counted, even if culled** (outside every view's grid),
    as 0.32.0's churning volume does; the header and the CHANGELOG said "drawn".
  - **The planned controls are built** ("Tests", item 5's negative controls): the bit from `LOW` up (the frame, the
    grid and the fields' blocks without it, to the byte, with the shares and without), and the bit on a setting of
    `ALONG_VIEW` fields only at `ANALYTIC` (the frame and the analytic block). Also an anchored `ALONG_VIEW` field with
    a share at `MEDIUM` (the churn shares variant without a churn, against the reference with the anchor), a churning
    slab at `ANALYTIC` without an anchor (the churn variant with the bit, not without), and `CLEARS` clearings alone
    in the shares variant (the base pass's frame).

## Phase 1b: prewarming the shares twin (0.34.0)

Asked for by Be The Bullet Hell v2 after 0.33.0, through its coordinator: a prewarm flag that also makes the setting's
shares twin, so that one prewarm of the ordinary setting makes every froxel variant its frames can run, with the shares
or without. Its use is the day ground fog's stages, where a wake's `CLEARS_SHARE` clearing runs the shares variant on
the frames it fades (k between 0 and 1) and not on the others. Until now a host prewarmed two settings by hand (0.33.0's
ADOPT, step 5).

### The API

```c
/* BTBHGPUSceneVolumes.flags, after BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS: */
    BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES = 1u << 6
    /* (Bit 7: refused.) */
#define BTBH_GPU_SCENE_HAS_VOLUME_PREWARM_SHARES 1
```

- **What it makes:** a prewarm (`btbh_gpu_window_scene_prewarm`, `_prewarm_views`) with the volumes set makes, beside
  the froxel variant the setting runs as set, the one it runs the other way round with the shares. The churn, the
  anchor and the cap are the setting's; only the shares change from frame to frame. So the twin is:

  | The setting runs | The twin |
  | --- | --- |
  | the base pass (`_global_cap`) | `production_volume_froxel_shares.comp` (`_global_cap_shares`) |
  | the anchor or the churn variant | `production_volume_froxel_anchor_churn_shares.comp` (`_global_cap_anchor_churn_shares`) |
  | a shares variant (a share or a clearing's share set) | the pass it runs without them: the base, anchor or churn variant |

  Both ways round, so a prewarm that happens while a wake fades (the shares running) still covers the frames after it.
  It is at most one compute pipeline more a prewarm (0 where it exists); `prewarm_created_count` counts it.
- **What it doesn't cover:** a frame that turns on a churn or an anchor the prewarmed setting didn't run, as without
  the bit. One such case is easy to miss: a `CLEARS_SHARE` clearing with `BTBH_GPU_SCENE_VOLUME_CHURN` (a churn set, a
  noise) that is in the setting only while it thins, or at density 0 otherwise (where it doesn't count). The setting
  without it runs no churn, so its twin is `_shares` while the thinning frame runs `_anchor_churn_shares`, and the
  other way round. v2 never sets `CHURN` on a volume (`gpu.rs` `Volume::raw`), so v2 is unaffected.
- **Where shares can't run, it makes nothing:** at `QUALITY_ANALYTIC`, asked or on the `DEVICE` fallback, the grid
  doesn't run and neither does the twin. The bit is taken at every quality, not refused: the fallback is the device's,
  found at the frame, after the host set the setting, so a refusal would refuse the whole setting on such a device (or
  make every host test for it first). `ANALYTIC_SLABS` and `PREWARM_IN_VOLUMES` are taken at every quality too.
- **A missing file:** the twin's file is needed beside the post fragment shader, as a frame that runs it needs it. A
  prewarm that can't load it fails with `BTBH_GPU_INVALID_ARGUMENT`, naming it. The twin is the prewarm's last step
  (after the scene's pipelines and targets, the volumes' grids and passes, the distance pass, the Vulkan settle wait and
  the canvas's pipelines), so such a prewarm has made everything a prewarm without the bit makes: the setting's own
  frames make nothing lazily. Its report keeps the scene's fields (`drawable_width`/`height`, `batch_count`,
  `prepared_geometry_count`, `upscale_mode`), which every other failure leaves at 0; the header's prewarm says so.
- **Presents ignore it.** No frame changes and no shader changes. Without the bit a prewarm makes what 0.33.0's made.
- **A look-alike:** its value, 64, is also `BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE`'s, a volume's flag. That value on the
  setting's flags was refused through 0.33.0 and is this bit since 0.34.0, taken without a word. The header says so at
  both, and the volumes test asserts they are equal.
- **Where it lives** (the volumes flags' bit 6; bit 7 and bit 2, the first 0.19.0 build's removed fold, stay free, and
  `BTBHGPUSceneVolumes` has no reserved word):
  - **(a) A volumes flag: chosen.** The twin belongs to the setting (its churn, anchor and cap), and the volumes' only
    prewarm option already lives there (`PREWARM_IN_VOLUMES`, 0.19.1). v2 sets it where it sets that one, on every
    setting (`gpu.rs` `Gpu::set_volumes`).
  - **(b) The post's `prewarm_flags` (bit 3),** where 0.21.0's and 0.31.0's `_BOTH_VARIANTS` twins of batches live. It
    would spare the volumes byte (two bits left after this one), but every prewarm call would have to carry a volume
    option, and a host that sets the volumes in one place and prewarms in another would keep them in step by hand.
  - **(c) Always (no bit):** every host with volumes (CHIMERA too) would make a pipeline more at every prewarm, and
    0.33.0's prewarm wouldn't be kept for a host that doesn't ask.

### As built

- `btbh_gpu_scene.c`: `btbh_gpu_scene_ensure_volume_froxel` makes the froxel pass's pipeline for the setting's
  churn, anchor and cap with the shares or without (taken out of `btbh_gpu_scene_ensure_volumes`, which makes the
  frame's, as before). `btbh_gpu_scene_prewarm_batches` says, after its settle wait, whether a twin is due and at which
  quality (with the bit, the volumes active, at the frames' quality); `btbh_gpu_window_scene_prewarm` and
  `_prewarm_views` make it after the canvas's pipelines, last (`btbh_gpu_scene_ensure_volume_twin`: the same choice
  with the shares flipped, from `QUALITY_LOW` up). The renders to a target don't ask (their volumes never run).
  `btbh_volume_check` takes bit 6.
- **Tests** (`btbh_gpu_volume_shares_smoke`, Vulkan, RTX 3070 Ti): seven settings (plain at `LOW` with a clearing's
  share; at `MEDIUM` the global cap with a field's share, churned with a clearing's share, anchored with a clearing's
  share, an anchored field's share, the global cap churned and the global cap anchored with a clearing's share), each
  way round, a window with the bit against one without:
  - with the bit the other state's frames (one view, two) make 0 things; without it 1, naming the twin's file (the
    global cap's `_global_cap_anchor_churn_shares` with the churn and with the anchor, and the other way round
    `_global_cap_anchor_churn` and `_global_cap_anchor`);
  - the bit's prewarms make exactly one object more (58 against 57);
  - every frame is the frame without the bit to the byte: 0 px, 0 HDR px, 0 grid texels, the froxel block equal;
    the two states' frames differ (427 to 10,387 px), so the comparison sees the shares.

  Then:
  - **`_prewarm_views` alone** (two views, no prewarm of one; plain and the global cap anchored): the frames of two
    views with the shares and without make 0 pipelines with the bit; without it 1, the twin (57 objects against 56).
  - **The bit set late:** after a prewarm without it, the prewarms with it make exactly 1 object, then 0; the other
    state's frames make nothing (each way round).
  - **Presents ignore it:** with the bit and no prewarm, each of the seven settings in each state (14) draws its first
    frames (one view, two) making what it makes without the bit, entry for entry by name (994 entries, at most 71 a
    window, every one compared, none dropped), none naming the twin, 0 px and 0 HDR px.
  - At `ANALYTIC` asked and on the `DEVICE` fallback the bit makes nothing: 41 objects with it and without, the frames
    with the shares make 0 either way, 0 px; the same setting at `LOW` makes one more (58 against 57; the control).
  - **A missing file:** without a shares variant's file the ordinary setting's prewarm with the bit fails naming it;
    without the bit, or at `ANALYTIC` (asked, the fallback), it succeeds. In windows of their own both prewarms with
    the bit (one view, two) fail naming it having made 57 objects, as many as without the bit, and the first frames
    without a share after them make no pipeline and nothing of the volumes', as after the prewarms without the bit; a
    window not prewarmed makes 9 pipelines and 29 things of the volumes' there (the control).

  The volumes test: bit 6 taken at every quality, alone and with every other known bit; bit 7 refused alone and with
  bits 4, 5 and 6; `CLEARS_SHARE` and `PREWARM_SHARES` asserted equal (the look-alike).
- **For v2:** set `BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES` on every setting, beside `PREWARM_IN_VOLUMES`, under
  `BTBH_GPU_SCENE_HAS_VOLUME_PREWARM_SHARES`. 0.33.0's step 5 goes: v2's second prewarm with the other setting
  (`present.rs`, under `VolumeFeed::warms_both`, with `apply_other`, at BTBH `0f4f86d0a`). A renderer before 0.34.0
  refuses the bit, the whole setting with it. One behaviour changes: v2's second prewarm only warned when it failed
  (`present.rs` 138), but its main prewarm returns its error (`?`, 125), so with the bit a twin that fails fails that
  prewarm and `Game::frame` returns the error. The risk is low: v2 lists all four shares files (`gpu.rs` 1768-1771,
  `VOLUME_SHARES_SHADERS`), so a folder without them is refused at the start.
