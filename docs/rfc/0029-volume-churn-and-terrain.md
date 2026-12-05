# RFC 0029: Volume churn and a field over the terrain: dust that boils in place, a slab on the hills

- **Status:** Accepted by v2 (2026-12-05): all eight defaults ("Decisions (v2, 2026-12-05)", at the end). Built for
  0.32.0 on `feature/0.32.0-volume-churn` (from `release/0.30.0` at `d6e88048`).
- **Requested by:** Be The Bullet Hell v2 on 2026-12-05, for its desert sandstorm, after the owner said the storm's
  brown clouds "look unrealistic when they move, and are very fast". v2 now draws lit, churning billows and drifts the
  slab at 0.96 cells a second (v2 `9e48e5896`, n78; its `docs/seventeenth-playtest-2026-11-28.md`, "The dust storm in
  motion"). Its two asks:
  - a noise that changes over time at no extra taps a froxel, on `BTBHGPUSceneVolumeField` and `BTBHGPUSceneVolume`
    (its example: a per-octave offset, `noise_octave_offset[3]`, added to octave k's sample point k times);
  - a field whose base follows the terrain at each point (also its `docs/volumes.md`, "For the renderer" item 4, n62,
    2026-12-04).
- **Affects:**
  - Be The Bullet Hell v2 adopts it: `v2-game/src/volumes.rs` (`slab_field`, `fog_field`) and
    `v2-platform/src/gpu.rs` (`Volume::raw`, `VolumeField::raw`, a churn and an anchor call).
  - CHIMERA, Be The Bullet Hell (v1, Swift) and Tyrian3D change nothing. CHIMERA's anchored fog of war keeps running
    0.29.0's anchor variants, whose bytes don't change.
  - Additive: one function and its 32-byte struct, a field flag bit, a volume flag bit, two `HAS_` macros and three
    shaders (130 to 133). No struct grows, and every existing shader keeps its bytes.
- **Depends on:** RFC 0019 phase 2's heightfield anchor (0.29.0, in `release/0.30.0`). Line numbers are `d6e88048`'s.
  Short names: `btbh_gpu.h` is `include/btbh_gpu/btbh_gpu.h`, `volumes.h` `src/gpu/btbh_gpu_volumes.h`, `scene.c`
  `src/gpu/btbh_gpu_scene.c`, and the shaders are in `shaders/gpu/` (`volume.hlsli` is `production_volume.hlsli`,
  `froxel.comp` is `production_volume_froxel.comp.hlsl`).

## Summary

- **The churn turns the noise's lattice in place.** Each lattice value is a turn of two random numbers from the hash
  it already computes: today's 24 bits `a` and the 8 bits it throws away, `b`. The value is
  `a cos(theta) + b sin(theta)`. Octave k turns `(k + 1)` times a turn of the host's phase. The sample points don't
  move, so nothing translates.
- **Every quality churns, LOW included.** The tap count is the same (eight hashes an octave); each corner costs about
  four more ALU operations. At a whole phase the turn is `(1, 0)`, today's lattice to the bit. The noise's variance is
  the same at every phase (no pulsing), and the pattern decorrelates within a quarter turn.
- **v2's per-octave offset is specified, not chosen.** It leaves octave 0 still, so it does nothing at `LOW`, the grid
  v2's phone Low, Deck and desktop Low run. At `MEDIUM` and `HIGH` it can change at most a fifth or a quarter of the
  pattern ("Why not v2's per-octave offset").
- **The churn is one phase a window,** set by a new call, `btbh_gpu_window_scene_set_volume_churn`, like 0.29.0's
  anchor. `BTBHGPUSceneVolumes` has no free byte, and a field has none either. The call's mask names the fields that
  churn; a local volume opts in with `BTBH_GPU_SCENE_VOLUME_CHURN` (volume flags bit 5).
- **The anchored slab:** a field with `BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB` (field flags bit 6) reads its profile
  at `y - lift(x, z)`. The lift is the window's volume anchor, `height_scale * h + height_offset`, the lift
  `BTBHGPUSceneHeightLift` gives a vertex there. So `bottom`, `top` and the soft top lie over the ground at every point.
  That is one bilinear heightfield read a froxel, with no search, shared by both fields.
- **It combines with everything:**
  - With `ALONG_VIEW` and `ANCHOR_LIFT` the texture is read as before, and the profile follows the ground under each
    point.
  - With `BY_HEIGHT` the density counts the height over the anchor that a ray crosses: the same texel's slopes give it
    for free.
  - Without an anchor set, the bit reads the level slab, to the byte.
  - Local volumes don't need it.
- **Three new shaders,** the anchor variants with `BTBH_VOLUME_CHURN`: `production_volume_froxel_anchor_churn.comp`,
  `production_volume_froxel_global_cap_anchor_churn.comp` and `production_volume_analytic_anchor_churn.frag`. They
  carry both features. A frame that uses neither runs the passes it ran before, and the 130 existing shaders' outputs
  keep 0.30.0's bytes.
- **Cost:** estimated under 0.005 ms at the Deck preset and about 0.02-0.03 ms at 4K `HIGH` on this PC. On the phone it
  is unmeasured, estimated at about 0.05 ms ("Cost").

## Need

**The storm slides.** v2's sandstorm is the window's second field. `v2-game/src/volumes.rs` `slab_field` (313-331),
from `data/biomes.ron` line 132, makes it a slab with no texture:
- `bottom` -0.5, `top` 3.0, soft 3.0, profile 0.5;
- noise 0.75 at 0.16 noise cells a unit (6.25-cell features);
- `noise_offset` = the clock x the wind x the frequency, the wind (0.77, 0.45, 0.59) cells a second: 0.96 across and
  0.45 up through the slab, so its dust forms at its foot and thins at its top.

The khamsin is the fog of war's field 0 with noise 0.45 at 0.12, drifting 0.82 cells a second and rising 0.45
(`fog_field`, 267-308, `khamsin_wind`). v2's billows are lit particles (`v2-render/src/smoke.rs`), not local volumes.

v2 measured the old storm sliding rigidly (a frame against the next, moved by the measured shift: 0.93 correlation at
0.1 s). Both fields can only drift, because the renderer's noise has one handle, `noise_offset`, and every octave reads
it:
- `volume.hlsli` `volume_noise` (159-175) reads octave k at `(p * f + o) * 2^k + 17.31 k` (168-169).
- `volume_noise_factor` (177-184) passes `p * f + o`.
- So a change of `o` moves every octave by `o / f` world units, and the dust translates whole.

The froxel pass reads it three times in `volume_medium_at` (`froxel.comp` 244-368): for the clearings (273), the
fields (327) and the local volumes (354-355). The analytic tier reads it once a ray for an `ALONG_VIEW` field
(`production_volume_analytic.hlsli` 115-116). Its C copy is `volumes.h` `btbh_volume_noise` (826-839).

**The slab floats.** A field's profile is level: `volume_profile` (`volume.hlsli` 228-247) compares the point's y with
`bottom` and `top`. v2 lays the slab at `f.ground + s.bottom` (`volumes.rs` 317), where `f.ground` is the Height
terrain's ground at the camera's target: one height for the map. The Height terrain (`v2-game/src/ground.rs` 495,
`Gpu::set_height_lift` at `height_scale` 1) runs from -0.1 to 11.1 cells, with slopes up to 0.25 round the start. On
it the storm thins over the hilltops and hangs more than half a cell over the valley floors. The jungle's mist, the
ice's blizzard, the night's mist and the ground fog are slabs too.

0.29.0's anchor (`btbh_gpu_window_scene_set_volume_anchor`, `btbh_gpu.h` 5242-5283) doesn't help:
- `ANCHOR_LIFT` (field flags bit 5) lifts only an `ALONG_VIEW` field's read plane.
- It is refused without `ALONG_VIEW` (`volumes.h` 468-470).
- The storm isn't `ALONG_VIEW`: it walls off where it ends.

## Design

### 1. The churn

#### Where it can live

- **(a) In `BTBHGPUSceneVolumes`: no room.** Its 328 bytes are named end to end, with no padding (`btbh_gpu.h`
  5037-5095).
  - Its last `reserved16` became `global_start` and `global_ramp` in 0.19.1.
  - `cascade_scale` and `cascade_height` are RFC 0019 phase 2's (accepted, not read yet).
  - Its flags byte has bits 5-7 free, but a phase is a float.
  - So a window-level churn takes a call of its own, as 0.29.0's anchor did (RFC 0019: "Not in the volumes struct").
    The call is additive, its state stays across `set_volumes` calls, and v2 says one rate fits every field it has.
- **(b) In reserved words: only for local volumes.** `BTBHGPUSceneVolume` (128 bytes, `btbh_gpu.h` 4939-4969) has
  `reserved16` and `reserved[2]`, refused unless 0 (`volumes.h` 401). `BTBHGPUSceneVolumeField` (112 bytes, 4996-5035)
  has none: `light_scale_256` took its last two in 0.19.1, and its flags byte has only bits 6 and 7 free.
  - So (b) can't serve the storm.
  - Even for a volume, a phase of its own would need its GPU record to carry three turns. The record is 128 bytes,
    eight `float4` (`volumes.h` 65-75, asserted at `scene.c` 393), and every froxel shader shares its layout. So
    either the record grows and the base shaders change bytes, or the variant binds a parallel buffer in a slot of its
    own. The window's phase and a flag bit need neither.
- **(c) Growing the structs in a breaking release** (the field to 128 bytes with a phase, `BTBHGPUSceneVolumes` to
  360) would compile for every host:
  - CHIMERA fills them as bindgen struct literals with `..Default::default()` (`RTS/crates/btbh-gpu-sys/src/lib.rs`
    133-192). It builds the C core from source at its pin (v0.21.1), so there is no binary ABI between them.
  - v2 does the same (`v2-platform/src/gpu.rs` 5534-5558 and 5611-5644).
  - The Swift layer (`Sources/`) has no volume type at all.
  - The renderer's smokes `memset` and assign (`btbh_gpu_volumes_smoke.c`, `btbh_gpu_volume_anchor_smoke.c`).

  But it buys per-field rates nobody asked for. It also costs a **Breaking** entry, the header's offset comments, and
  a per-field turn on the GPU. The field block (`VolumeField`, seven `float4`) is shared by all 15 shaders that read
  volumes, the nine `IN_VOLUMES` variants included, so it would grow or need a parallel block.

**Decision: (a) as a call.** One phase a window, the fields it churns named by the call, and a local volume opting in
by a flag bit. It is the cheapest option and keeps the taps. Growth waits for a breaking release with more reasons
(question 7).

#### What octave k does

Octave k (0 the coarsest; `LOW` runs k = 0, `MEDIUM` 0-1, `HIGH` 0-2: `volumes.h` 644-648):

```text
sample point (unchanged):  q_k = (p * f + o) * 2^k + 17.31 k
                           p the point, f noise_frequency (0: as today), o noise_offset
for each of the eight corners c of q_k's cell, h = volume_hash3(c)   (volume.hlsli 120-129, unchanged):
    a = (h & 0xffffff) * 2 / 2^24 - 1        today's lattice value (volume_lattice, 131-134)
    b = (h >> 24) * 2 / 256 - 255 / 256      the hash's top byte, unused today
    value = a * c_k + b * s_k
(c_k, s_k) = (cos theta_k, sin theta_k),  theta_k = 2 pi frac((k + 1) * phase)
n_k = the smoothstep-trilinear blend of the eight values (volume_value_noise, 136-157, unchanged)
n   = sum 2^-k n_k / sum 2^-k (unchanged); the density factor max(0, 1 + strength * n) (unchanged)
```

- **The pairs are the CPU's.** It computes `(c_k, s_k)` in double from the float phase, three pairs a frame. It gives
  exactly `(1, 0)` when `frac((k + 1) * phase)` is 0.
- **A field or volume that doesn't churn** takes `(1, 0)` in the variant, so its values are `a * 1 + b * 0 = a`,
  today's bits.
- **Same taps:** the same eight `volume_hash3` calls an octave. Each corner adds a shift, a conversion and two
  multiply-adds, about 20 % of the octave's ALU.
- **The variance is the same at every phase:** `Var(a c + b s) = Var(a) (c^2 + s^2 (1 - 2^-16))`. So the storm's
  contrast doesn't pulse. The CPU test also checks that `a` and `b` are uncorrelated over the hash.
- **The range widens** from -1..1 to `-sqrt 2..sqrt 2` at the corners, mid-turn. The densest spot of v2's storm
  (strength 0.75) can reach 2.06 times the density instead of 1.75. This is rare, and the mean is unchanged.
- **How fast it decorrelates:** octave k's values correlate with phase 0's as `cos theta_k`, and the octaves are
  independent. So the pattern at phase `x` correlates with phase 0's as follows:

  | Phase | `LOW` (one octave) | `MEDIUM` | `HIGH` |
  | --- | --- | --- | --- |
  | 1/16 | 0.92 | 0.88 | 0.86 |
  | 1/8 | 0.71 | 0.57 | 0.51 |
  | 1/4 | 0.00 | -0.20 | -0.19 |
  | 1/2 | -1.00 | -0.60 | -0.62 |

  - `LOW` is `cos 2 pi x`.
  - `MEDIUM` is `(cos 2 pi x + 0.25 cos 4 pi x) / 1.25`.
  - `HIGH` adds `0.0625 cos 6 pi x` and divides by 1.3125.
- **The cycle:** over a turn, a `LOW` pattern A passes through an unrelated B, its negative -A, then -B, and back to A.
  - The finer octaves turn faster, so at `MEDIUM` and `HIGH` the half turn is not a negative (-0.6).
  - With the drift on, each state is also displaced. At v2's 0.96 cells a second and a quarter turn every 6.5 s, -A
    lies about 12 cells (2 noise cells) from where A was. Question 3 covers it.
- **The host's rate:** a quarter turn in about the time the drift takes to cross a feature. For v2's storm (6.5 s a
  feature, its n78 figure) that is about 0.04 turns a second. v2 can keep or drop the slab's rise through itself.
- **The period:** the noise is periodic in the phase with period 1. So a host wraps it with `fract` (in double, or
  while it is small) and nothing changes on screen.
  - Past about 8,000 turns (57 hours at 0.04 turns a second) the float phase's step (2^-10) is coarser than a 60 Hz
    frame's change, so the churn would step.
  - Past 2^23 its fraction is 0.

#### Why not v2's per-octave offset

v2's form, exactly: octave k's point becomes `q_k + k * o`, with `o` the host's `noise_octave_offset[3]` in octave k's
own cells. Octave k then slides `k * o / (f * 2^k)` world units.

- **At `LOW` nothing moves.** Octave 0 has k = 0, and `LOW` is v2's grid at phone Low, Low and the Deck
  (`v2-game/src/graphics.rs` 803-806).
- **At `MEDIUM` and `HIGH` only the detail moves.** Octaves 1 and 2 both slide `o / (2 f)` world units, one layer over
  a still base. Octave 0 holds 80 % of the pattern's variance at `MEDIUM` (1 / 1.25) and 76 % at `HIGH` (1 / 1.3125).
  So the pattern's correlation with its start never falls below about 0.8 and 0.76: it slides detail over a fixed
  shape rather than churning.
- `k + 1` instead of `k` would move octave 0 too, but that is the slide `noise_offset` already makes.

The churn struct keeps 24 reserved bytes. If v2 wants the streaks as well, the offset fits there in a later minor, for
`MEDIUM` and `HIGH` (question 1).

#### The API

```c
/* The window's volume churn (RFC 0029, since 0.32.0). 32 bytes: phase 0, fields 4, flags 5, reserved16 6,
   reserved 8. */
typedef struct BTBHGPUSceneVolumeChurn {
    /* Turns, finite. Octave k (0 the coarsest) turns its lattice (k + 1) times a turn, so the noise at phase n + x is
       the noise at x for any whole n, and at a whole phase it is the noise without a churn, to the bit. The host moves
       it (its clock times a rate) and keeps it small: wrapping it at whole numbers changes nothing on screen. */
    float phase;
    uint8_t fields;          /* bit i: fields[i]'s noise churns (bits 0 and 1) */
    uint8_t flags;           /* 0 */
    uint16_t reserved16;     /* 0 */
    uint32_t reserved[6];    /* 0 */
} BTBHGPUSceneVolumeChurn;

/* Sets the window's volume churn: the noise of the fields `fields` names and of the local volumes with
   BTBH_GPU_SCENE_VOLUME_CHURN evolves in place as `phase` moves (RFC 0029). Copied; it stays until the next call, for
   every scene present and prewarm, with or without volumes set. NULL clears it. Refused with
   BTBH_GPU_INVALID_ARGUMENT, keeping the churn it had: a NULL window, a phase that isn't finite, a bit of fields above
   1, flags or reserved not 0. report may be NULL. Call it on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_volume_churn(BTBHGPUWindow *window, const BTBHGPUSceneVolumeChurn *churn,
                                                     BTBHGPUSceneReport *report);
#define BTBH_GPU_SCENE_HAS_VOLUME_CHURN 1

/* BTBHGPUSceneVolume.flags, after BTBH_GPU_SCENE_VOLUME_HERO (btbh_gpu.h 4936): */
    /* Since 0.32.0 (RFC 0029): its noise churns with the window's volume churn. */
    BTBH_GPU_SCENE_VOLUME_CHURN = 1u << 5
```

- **Fields opt in through the call's mask,** which saves the field flags' last free bit (bit 7) for later.
- **Local volumes opt in one by one,** by their flag: v2's blasts, steam and gas move their own `noise_offset` already.
- **A clearing (`CLEARS`) with the bit** churns its ragged edge (`froxel.comp` 273).
- **The churn doesn't make a frame draw:** an empty frame stays empty (`btbh_gpu.h` 5168-5191).

### 2. The anchored slab

#### The rule

```c
/* BTBHGPUSceneVolumeField.flags, after BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT (btbh_gpu.h 4993): */
    /* Since 0.32.0 (RFC 0029): bottom, top and the soft top lie over the window's volume anchor. At a point (x, y, z)
       the profile is read at y - lift(x, z), lift = height_scale * h(u, v) + height_offset, the lift the anchor gives
       a vertex at x, z (anchor_height plays no part). With a heightfield of world heights, bottom and top are heights
       over the ground. With BY_HEIGHT the density counts the height over the anchor a ray crosses. Without an anchor
       set the field is the level slab, to the byte. */
    BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB = 1u << 6
#define BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR_SLAB 1
```

- **The read:** one bilinear read of the anchor's heightfield at the point's x, z. It is the lift's own sampling
  (`production_volume_anchor.hlsli` `volume_anchor_above`, 25-31: clamped edges, off the heightfield its edges carry
  on). There is no search. (As built, after the implementation's review: the clamped lift is level along an axis past
  the heightfield's last samples, so the slope along it is 0 there, not the edge texel's: `BY_HEIGHT` and the analytic
  plane take the level slab at the edge's height off the map.)
  - Both fields share it: same point, same anchor.
  - The 0.29.0 search took 21 reads.
- **The profile:** `volume_profile(field, p.y - lift)` in place of `volume_profile(field, p.y)` (`froxel.comp` 308).
- **The texture and the noise are read as without the bit:** a field not `ALONG_VIEW` at the point's own x and z, and
  the noise at the point's own position. The dust is in the air: drifting over a hill, its pattern stays the world's.
- **The heightfield texel** (RGBA16F: the height, then its slopes along u and v in heights a sample, `btbh_gpu.h`
  5534-5548) gives the slopes `BY_HEIGHT` needs at no extra read.

#### With `ALONG_VIEW`, `ANCHOR_LIFT` and `BY_HEIGHT`

- **`ALONG_VIEW`:** allowed. The texture is still read once a ray, on the plane or, with `ANCHOR_LIFT`, on the anchor's
  surface. The profile follows the ground under each point of the ray, so a ray over a hill to a valley crosses the
  hill's slab too.
- **`ANCHOR_LIFT`:** allowed and independent. One anchor serves both: the lift's search places the read, and the
  slab's read places the profile. v2 could put its fog of war (`ALONG_VIEW`, `BY_HEIGHT`) on the hills this way.
- **Without `ALONG_VIEW`:** allowed (v2's storm). Not refused, unlike `ANCHOR_LIFT`.
- **`BY_HEIGHT`:** today `sigma *= |d.y|` (`froxel.comp` 330-336), with d the unit ray to the point.
  - On an anchored slab it becomes `|d.y - (dL/dx d.x + dL/dz d.z)|`: the rate at which the point's height over the
    anchor changes along the ray.
  - The slopes are the texel's g and b times `height_scale * width * world_to_uv[0]` (and the v counterparts). The CPU
    packs those two numbers.
  - So every ray that crosses the slab to the ground takes the same optical depth, on a hill's faces as on level
    ground. That is what `BY_HEIGHT` promises on level ground ("each sheet at height y, dy thick").
  - World `|d.y|` would fog a camera-facing slope more than the floor and the far slope less. At v2's 45-degree camera
    over its steepest slopes (0.25) that is about plus or minus 25 % (question 5).

#### `QUALITY_ANALYTIC` and the `IN_VOLUMES` variants

- **The analytic pass** draws only `ALONG_VIEW` fields, today and after (`production_volume_analytic.hlsli` 100).
  - An anchored `ALONG_VIEW` slab is the tilted plane through the field's read point (the anchor's height and slopes
    there): one read a pixel.
  - Its closed form (`volume_profile_integral`, `volume.hlsli` 361-403) then runs in height over that plane. The ray
    starts `y0 - (L0 + grad L . (x0 - x_read))` over it (`y0` and `x0` the start's height and x, z; `L0` the lift at
    the read point `x_read`) and rises `d.y - grad L . d.xz` a unit of its length.
  - `BY_HEIGHT` multiplies by that rate's magnitude.
  - The analytic pass churns its `ALONG_VIEW` fields' one-per-ray noise (read at `(x, anchor_height, z)`, 115-116).
  - The storm isn't `ALONG_VIEW`, so it isn't drawn at `ANALYTIC`, as today.
- **The `IN_VOLUMES` variants** (the nine `_volumes` shaders):
  - At `LOW` and up they read the integrated grid (`production_volume_in.hlsli` 47-55), so they take the churn and the
    slab with it.
  - At `ANALYTIC` they read every field as 0.30.0 does: level, unchurned, on its plane. They have no texture slot for
    the heightfield (the lit particle with both shadow maps uses 15 of 16), as 0.29.0 found for `ANCHOR_LIFT`. Taking
    only the churn would change all nine shaders' bytes for a tier v2 doesn't run.
  - So a transparent `IN_VOLUMES` batch at `ANALYTIC` over a churning `ALONG_VIEW` field sees the media in front of it
    unchurned (question 4).

#### The grid's extent and the history

- **The grid has no vertical extent of its own.** It is the view's frustum from `near_distance` to `far_distance`
  (`volume_froxel_point`, `volume.hlsli` 110-116), and no field is culled by height. So a slab lifted onto a hill is in
  the grid wherever the camera sees it, and the empty-frame test is unchanged.
- **Resolution:** the slab's edges are sampled at the froxel centres as a level slab's are.
  - At v2's classic camera on the `LOW` grid, a froxel is about 0.5 units across at the target and 2.5 units deep.
  - A slope steeper than the slab's thickness over a froxel's width steps by a froxel, as level ground under a level
    slab does today.
- **The history:** the grid keeps only the sun's visibility, blended at the froxel's centre through the last camera
  (`froxel.comp` 580-602). The extinction, the emission and the light are this frame's.
  - So neither a churning noise nor a slab on a moving anchor smears or lags. A new anchor shows at once, and the
    visibility's history is the sun's, not the medium's.
  - FSR 3's reactive mask takes the local volumes' opacity as before.

#### Local volumes

They don't need it. A volume is placed by its centre, and v2 already sets its dust, steam and blasts on the ground at
their place. A shape that bends over the terrain is a different feature, and nobody asked for it.

#### Validation and refusals

- `btbh_volume_check_field` (`volumes.h` 434-505) learns bit 6. Bit 7 stays refused. `ANCHOR_SLAB` is refused in no
  combination.
- `btbh_volume_check_one` (370-431) learns volume bit 5. Bits 6 and 7 stay refused.
- The churn's own refusals are the setter's (above).
- The anchor's refusals don't change (`btbh_gpu.h` 5270-5274).
- Without an anchor, the bit is accepted and changes nothing. A frame packs no anchor bit into a field when no anchor
  is set, so the churn variant never searches or reads the fallback heightfield it binds in the anchor's slot.

### 3. The passes

- **Three variants,** the anchor variants' sources with `BTBH_VOLUME_CHURN 1` over `BTBH_VOLUME_ANCHOR 1`:

  | File | Global cap | Slots |
  | --- | --- | --- |
  | `production_volume_froxel_anchor_churn.comp` | no | heightfield 6, records 7 |
  | `production_volume_froxel_global_cap_anchor_churn.comp` | yes | heightfield 6, records 7 |
  | `production_volume_analytic_anchor_churn.frag` | | heightfield 5 |

  - The slab needs the anchor's heightfield slot, so one variant a pass carries both features: three files, not six.
  - The name says it: the anchor's two uses (the lift, the slab) and the churn.
  - The new code sits under `#if BTBH_VOLUME_CHURN` in five files: `volume.hlsli` (`volume_lattice_turned`,
    `volume_noise_turned`), `froxel.comp`, `production_volume_analytic.frag.hlsl`, `production_volume_analytic.hlsli`
    and `production_volume_anchor.hlsli` (`volume_anchor_slab`: the lift and its slopes at x, z).
  - `CMakeLists.txt` lists the three files after 0.29.0's (417-422), with a dependency rule beside the anchor's
    (676-683), whose pattern doesn't match `_anchor_churn`.
- **Their block** is the anchor variant's (`BTBHVolumeFroxelAnchorUniforms`, `BTBHVolumeAnalyticAnchorUniforms`,
  `volumes.h` 192-204) followed by a 48-byte `BTBHVolumeChurnUniforms`:
  - `turn[2]`: (c0, s0, c1, s1), (c2, s2, 0, 0).
  - `slab`: the slopes' two scales, 0, 0.
  - A field that churns carries an internal bit (`1u << 8`) in its packed flags (`info[1]`, `btbh_volume_pack_field`,
    `volumes.h` 2206-2230). A volume carries its public bit 5 in its record's `info[1]` (2271). The record's layout
    doesn't change.
- **When they run:** a frame runs them when either holds:
  - the churn is set and names a field with a density and a `noise_strength`, or the setting has a volume with
    `BTBH_GPU_SCENE_VOLUME_CHURN` and a `noise_strength`;
  - an anchor is set and a field has a density and `ANCHOR_SLAB`.

  At `ANALYTIC` only the `ALONG_VIEW` fields count, and no volume. Otherwise:
  - a frame with an anchored field (`ANCHOR_LIFT`) runs 0.29.0's anchor variants (`scene.c` 15008-15010, 15107-15129,
    15204-15229);
  - every other frame runs the base passes.

  A whole phase still runs the variants when they apply, so a prewarm taken at phase 0 covers the frames after it.
- **Binding:** as the anchor variants (`scene.c` 15608-15664, 15729-15814). With a churn and no anchor, the
  heightfield slot takes the window's 1 x 1 `fallback_field`, never read.
- **Prewarms** make the variants for the churn, anchor and setting set when they run (set them first). A present or
  prewarm that needs a missing variant fails with `BTBH_GPU_INVALID_ARGUMENT`, naming it.
- **The CPU reference:** the C copies are `btbh_volume_lattice_turned`, `btbh_volume_noise_turned`,
  `btbh_volume_pack_churn` and `btbh_volume_slab_lift`. (As built: `btbh_volume_medium_at_churned` and
  `btbh_volume_analytic_churned` take the churn block with the anchor's block and a texel reader, a
  `BTBHVolumeChurnRead`; `btbh_volume_medium_at` (`volumes.h` 1284) and `btbh_volume_analytic_anchored` (2082) keep
  their signatures and read as today, so no caller changes.)
- **Views:** every view takes the one phase and the one anchor, each along its own camera.
- **Metal:** the MSL is generated and checked here. The metallibs and the smoke on Metal are the Mac's to run.

### How v2 would use it (its call)

- **The anchor:** once a stage, the lift it draws its ground with (`ground.rs` 495, `height_scale` 1, offset 0), through
  `btbh_gpu_window_scene_set_volume_anchor`.
- **The storm:** `slab_field` with `bottom: s.bottom`, `top: s.top` (no `f.ground`) and `ANCHOR_SLAB`. It hugs the
  hills and sits on the valley floors.
- **The fog of war and the ground fog** can take the bit too (both `BY_HEIGHT`, which then counts height over the
  ground).
- **Every frame:** `set_volume_churn` with `phase = fract(now * rate)` (about 0.04 turns a second, above) and
  `fields = 0b11`, for the storm and the khamsin. Its billows are lit particles and stay so. Its local volumes (dust,
  gas, steam, blasts) can take `BTBH_GPU_SCENE_VOLUME_CHURN` one by one.
- **The drift:** `noise_offset` keeps the wind's drift and can drift slower now that the shape evolves on its own.
- **Its switch:** under `BTBH_GPU_SCENE_HAS_VOLUME_CHURN` and `_ANCHOR_SLAB` and a switch of its own. With it off, the
  frames are 0.30.0's.

## Identity

- **Shaders: 130 before, 133 after.**
  - All 393 existing outputs (the 130 shaders' SPIR-V, MSL and reflection, and the three assets) are 0.30.0's byte
    for byte. The new code sits under a define, as 0.28.0's `BTBH_FX` and 0.29.0's `BTBH_VOLUME_ANCHOR` did.
  - That includes the three anchor variants and the nine `IN_VOLUMES` variants, which include `volume.hlsli` and
    `production_volume_analytic.hlsli`.
  - Five sources change text and compile as before: `production_volume.hlsli`, `production_volume_froxel.comp.hlsl`,
    `production_volume_analytic.frag.hlsl`, `production_volume_analytic.hlsli` and `production_volume_anchor.hlsli`.
  - Nine outputs are new (three shaders), plus three metallibs on the Mac.
- **A host that sets neither feature** runs the passes it ran, to the byte. Such a host:
  - never calls the setter, or clears it;
  - names no field with a noise and has no `CHURN` volume;
  - sets no `ANCHOR_SLAB`, or sets it without an anchor.

  The renderer's 20-run identity check against 0.30.0's images runs plain, shared meshes, no runs, runs verified, and
  the same four through `present_views` (421 images each). It expects 0 px different and 0 run-verify mismatches.
  `btbh_gpu_volumes_smoke` with `BTBH_VOLUMES_SMOKE_REFERENCE_SHADERS` set to 0.30.0's shaders expects 0 px.
- **Inside the variants, what doesn't use a feature reads as before:**
  - a field the churn doesn't name, a volume without the bit, and every field at a whole phase take the turn
    `(1, 0)`: today's lattice values, to the bit (`a * 1 + b * 0`);
  - a field without `ANCHOR_SLAB` reads its profile at its own y;
  - an `ANCHOR_LIFT` field searches as in the anchor variant.

  So a variant frame whose churn is at a whole phase and whose anchor is flat at 0 is expected to draw 0.30.0's frame
  to the byte. The smoke asserts it. A driver could contract the variant's shared arithmetic differently; then the
  smoke reports the largest difference, and the review sets the bound.
- **CHIMERA's anchored frames** keep `production_volume_froxel_anchor.comp` and its siblings, bytes and pixels.

## Cost

**The churn:** about four ALU operations a lattice corner, so 32 a froxel at `LOW`, 64 at `MEDIUM` and 96 at `HIGH`,
for each churning field and each churning local volume whose box holds the froxel. An octave of value noise is about
175 operations today (eight hashes of about 16 integer operations, the blends), so the noise costs about 20 % more.

**The slab:** one bilinear read a froxel (shared by the fields) and a few operations. At `ANALYTIC` it is one read a
pixel.

**The variants' fixed cost:** the heightfield's sampler and a block 48 bytes longer. 0.29.0 measured the anchor's
variant with its 21 reads a froxel at +0.014 ms at the Deck preset and +0.025 at 4K `HIGH`, so one read and the fixed
cost together stay under those.

| This PC (RTX 3070 Ti) | Deck (`LOW`, 64 x 40 x 32) | 1440p (`MEDIUM`, 96 x 54 x 48) | 4K (`HIGH`, 160 x 90 x 64) |
| --- | --- | --- | --- |
| v2's `volume_ms` today | 0.207 ms (the storm) | 0.276 (the ground fog) | 0.418 (the storm) |
| Estimate: churn on both fields, plus the slab | under +0.005 | about +0.01 | about +0.02-0.03 |

v2's figures are its n78 storm measure (seed 7's stage 3, the storm held) and, at 1440p, its ground-fog table
(`docs/volumes.md`).

**The phone** (v2's phone Low, the `LOW` grid at 64 x 29 x 32, 59,392 froxels, one octave):
- The Adreno 650 has no volume figure yet: RFC 0022's runs relayed no volume group.
- At roughly 18 times the 3070 Ti's time for the same ALU, the estimate is about +0.05 ms.
- The risk is the variant itself: it carries the anchor's search loop, unused by the storm, and the Adreno's compiler
  may give it more registers and less occupancy than the base pass.
- The Deck runs the same `LOW` grid.

**CPU and memory:**
- The setter copies 32 bytes.
- A frame takes three sine-cosine pairs in double and packs 48 bytes a view.
- The memory is the three variants' pipelines and nothing else.

**What to measure:**
- **The bench,** under the perf lock: `btbh_gpu_volumes_bench` with `BTBH_VOLUMES_BENCH_CHURN=1` and
  `BTBH_VOLUMES_BENCH_SLAB=1`, each paired with the same setting without. Report `volume_ms` medians of 520 frames over
  48 rounds, as 0.29.0, at the Deck preset (`LOW`), 1440p `MEDIUM`, 4K `HIGH` and 1440p `ANALYTIC`, one view and
  split.
- **The variants' fixed cost alone:** a churn at a whole phase against none.
- **v2's runs:** the storm stage at phone Low on the Xiaomi 12X, and on the Deck, `volume_ms` off and on in
  interleaved rounds.
- **If the phone is over the estimate:** the variant's register count.

## Tests

**CPU** (`Tests/btbh_gpu_volumes_test.c`):
- **The turn:**
  - at whole phases (0, 1, -3, 1000), `btbh_volume_lattice_turned` equals `btbh_volume_lattice` to the bit over 10^6
    corners;
  - `a` and `b` are uncorrelated over the hash (|r| under 0.005);
  - the noise's variance at 64 phases is within 0.5 % of phase 0's at one, two and three octaves;
  - phase 0.25 + n equals phase 0.25 for whole n;
  - the correlation table above holds within 0.02 over a 64^3 lattice of points.
- **The slab:**
  - `btbh_volume_slab_lift` against fine sampling of the lift;
  - a flat heightfield at 0 gives the level profile to the bit;
  - one at H, with `bottom` and `top` lowered by H, gives it within 1e-6;
  - the `BY_HEIGHT` rate on a plane tilted by the slopes;
  - the analytic tilted-plane closed form against a fine march along the ray (within 1e-4).
- **Refusals:** the setter's (NaN, Inf, field bit 2, flags, each reserved word, a NULL window); field bit 7 and volume
  bits 6 and 7 still refused; `ANCHOR_SLAB` accepted without `ALONG_VIEW`.

**GPU** (`Tests/btbh_gpu_volume_churn_smoke.c`, a new ctest target, 640 x 360, `NO_TEMPORAL`, the grid read through
`btbh_gpu_window_scene_volume_textures`, `btbh_gpu_internal.h` 1031-1039):

- **The churn changes the pattern without translating it.** The setting is one field with no texture (a slab
  everywhere), `UNLIT` with an emission, noise strength 0.5 (so the density stays linear in the noise) at 0.5 cells a
  unit. It is drawn at `LOW`, `MEDIUM` and `HIGH`. (As built: at 2 cells a unit. At 0.5 the slab holds about 1,600
  cells, and the grid's correlations, mean and deviation wandered by 5 % from one realisation of the lattice to the
  next, more than the bounds below.)
  - **Per froxel:** the extinction at phases 0.1, 0.37 and 0.8 matches `btbh_volume_medium_at` with the turn, at most
    0.1 % of froxels outside 1 % + 2e-3 (the anchor smoke's bound).
  - **Against a pure translation:** the frame at a quarter turn is compared with 81 frames without a churn, each with
    `noise_offset` moved by one point of a 9 x 9 grid in x and z (plus or minus one noise cell, in quarter cells). Its
    best Pearson correlation over the slab's froxels is at most 0.4 at each quality. A control frame, moved by one of
    the 81 offsets and not churned, finds its match at 0.999 or more.
  - **Over the phase:** the correlation with phase 0's grid at 1/16, 1/8, 1/4 and 1/2 turn lies within 0.05 of the
    table. The CPU's 3D search for the best shift (plus or minus two cells, eighths) finds it within an eighth of a cell
    of 0 at 1/16 turn: it evolves, it doesn't drift.
  - **No pulse:** the grid's mean and standard deviation of extinction at 16 phases are within 2 % of phase 0's.
- **The slab hugs a ridge.** The heightfield is the anchor smoke's two steep ridges on a rolling floor (world heights,
  `height_scale` 1). The field is a slab with no texture: `bottom` -0.25, `top` 0.5, a hard top, profile 0, `UNLIT`, no
  noise.
  - **Per froxel at `LOW` and `MEDIUM`:** the extinction against the smoke's own computation, independent of the C
    reference. That is density x [bottom <= y - L <= top], with L from the smoke's own bilinear read of the float
    heights rounded to halves. Mismatches are allowed only where a froxel's centre lies within 1e-3 of the slab's
    bottom or top over the surface, at most 0.1 %.
  - **The picture,** from the side: the fog's top edge in each column against the CPU's projection of the crest line
    lifted by 0.5, within half a froxel (the anchor smoke's grid bound). The same field without the bit puts its top
    under the crests and 0.5 over the floor's level, where the CPU puts it. (As built: not the picture; the per-froxel
    check above is exact where this one would allow half a froxel. The same field without the bit is checked per
    froxel against the level computation, and the anchored computation misses it by thousands of froxels.)
  - **`ANALYTIC`** (the same slab `ALONG_VIEW`): every pixel against the smoke's tilted-plane closed form, at most
    0.1 % outside 1 % + 2e-3.
  - **`BY_HEIGHT`:** the transmittance down to the ground over the camera-facing face, the far face and the floor
    agrees within a bound the first run sets (the slab's froxel sampling) and the review checks. With world `|y|` the
    smoke measures how far they part.
- **Negative controls:** each of these is expected at 0 px, and the identity of each is asserted ("Identity").
  - Against frames with neither feature: no churn; the churn cleared; a churn naming a field with `noise_strength` 0
    or with density 0; `fields` 0 with volumes that lack the bit; `ANCHOR_SLAB` without an anchor; an anchor whose
    heightfield was destroyed; `ANCHOR_LIFT` alone, which still runs `_anchor` (the lazy log names it, not
    `_anchor_churn`).
  - Against the frame without a churn: a whole phase (0, 1, -3), which runs the variant.
  - Against the level slab: a flat heightfield at 0.
  - Against the volume without its bit: a local volume without the bit beside a churning field, compared on its own
    extinction channel.
- **Refusals** through the public calls, each leaving the setting as it was.
- **Prewarm:** with a churn and a slab set, nothing is made after the prewarm at `ANALYTIC`, `LOW`, `MEDIUM` (one view
  and two) and with the global cap. Without the prewarm, the lazy log names the variant. A shader directory without
  the variant fails the frame that needs it, naming it.

**Release checks:**
- `check.ps1`, one target more;
- the 20-run identity, plain and runs verified (above);
- the 393 existing shader outputs against a 0.30.0 build's;
- the Swift suite (with the GPU tests), with no expectation changed;
- clang `-Wall -Wextra -Wpedantic -Werror` on the touched files and the smoke, natively and with `__APPLE__`;
- the bench (above).

## Not in this RFC

- **v2's per-octave offset,** unless question 1 asks for it. It fits the churn struct's reserved words later.
- **Per-field and per-volume phases or rates.** A local volume on its own clock needs its GPU record to carry its
  turns. That is a later minor if asked.
- **Domain warping, curl or 4D noise:** more taps.
- **The global height fog over the anchor.** v2's `height_base` is `f.ground + base` too. A flag on
  `BTBHGPUSceneVolumes.flags` (bit 5) could lift it by the same one read. That is a later minor if asked.
- **Local volumes that bend over the terrain.**
- **The `IN_VOLUMES` variants at `ANALYTIC` taking the churn or the slab** (no texture slot; nine shaders' bytes).
- **A heightfield per field, and struct growth.** A breaking release with more reasons can fold them in.
- **The Swift layer,** which has no volume API.

## Questions for v2

Each has a default. Answer only where you want otherwise.

1. **The churn's form: the lattice turn, not your per-octave offset.** Your offset leaves octave 0 still, so nothing
   churns at `LOW` (phone Low, Low, the Deck). At `MEDIUM` and `HIGH` it slides at most a fifth or a quarter of the
   pattern. Default: the turn. If you want the streaks too, the offset can follow in the churn's reserved words, for
   `MEDIUM` and `HIGH`.
2. **One phase a window,** through `btbh_gpu_window_scene_set_volume_churn`: fields named by its mask, local volumes by
   `BTBH_GPU_SCENE_VOLUME_CHURN`, no per-field rates (your storm and khamsin share one). Default: as here.
3. **The octaves turn at (k + 1) times the phase.** At `LOW` the pattern passes A, B, -A, -B over a turn; with the
   drift on, -A appears about 2 noise cells from A at your rate. If it shows, one of the hash's top bits can give each
   corner its own whole rate (the turn's `b` keeps seven bits). Default: (k + 1), one rate a corner.
4. **`QUALITY_ANALYTIC`:** the analytic pass churns its `ALONG_VIEW` fields and tilts their slab, while the
   `IN_VOLUMES` variants there read them level and unchurned. Your presets run the grid. Default: as here.
5. **`BY_HEIGHT` on an anchored slab** counts the height over the anchor a ray crosses, not the world's (the same fog on
   a slope's two faces as on the floor). Default: over the anchor.
6. **`ANCHOR_SLAB` combines freely:** without `ALONG_VIEW`, with `ANCHOR_LIFT`, with `BY_HEIGHT`. Without an anchor
   it is the level slab, and local volumes don't take it. Default: as here.
7. **Additive in 0.32.0:** a call and two flag bits, no struct growth. You rebuild against each pin, but CHIMERA's
   fields would carry a **Breaking** entry for nothing it uses. Default: additive.
8. **Version and shaders:** 0.32.0, three new variants (133 shaders). The 130 existing ones keep their bytes, and your
   frames with both features off are 0.30.0's to the pixel. Default: as here.

## Decisions (v2, 2026-12-05)

- **1-8: the defaults.** The lattice turn ("the better churn"), one phase a window, (k+1) a turn, the analytic pass
  churning and tilting while the `IN_VOLUMES` variants stay level at ANALYTIC, `BY_HEIGHT` over the anchor,
  `ANCHOR_SLAB` combining freely, additive, 0.32.0.
- **Its use:** the storm and the khamsin share one phase, driven by the storm's own clock (its integral, as the drift),
  wrapped with `fract`; the slab with the terrain's own `BTBHGPUSceneHeightLift` through
  `btbh_gpu_window_scene_set_volume_anchor`.
- **The risks, as v2 takes them:** the 2.06x peak judged in the storm's captures (v2 lowers its slab's noise amplitude
  if the rare peaks read as blotches); LOW's A, B, -A, -B cycle answered by a slower phase, not another knob; the
  Adreno's registers measured in v2's gate B with the churn and the slab on and off, the churn left off on the lean tier
  if it pays.
- **Order on v2's side:** 0.30.0, then 0.31.0's height fade, then this.
