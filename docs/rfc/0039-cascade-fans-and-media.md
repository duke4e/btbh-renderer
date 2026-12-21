# RFC 0039: The cascades' two fresh fans, and partly opaque media

- **Status:** Released in v0.48.0 (2026-12-21). The owner took the recommendation of the trial (`experiment/hrc-trial`):
  these two, not the tent and not a 3D HRC.
- **Requested by:** Be The Bullet Hell v2, for its glow lighting (through the coordinator, 2026-12-21), after two pages
  on holographic radiance cascades (HRC): "reciprocal HRC" (no licence found: only its description was used, no code)
  and a 3D HRC.
- **Affects:**
  - Be The Bullet Hell v2: a new call for smoke, dust and fog in the glow's light; cheaper cascades at HIGH.
  - CHIMERA, Tyrian3D and Be The Bullet Hell (v1): nothing to do. Frames are v0.47.2's to the byte.
  - Shaders: four of the 214 files change (`production_hrc_trace`, `_merge_up`, `_merge_down`, `_finish`). No new file.
- **Depends on:** the cascades' temporal history (its two phases), source tops (RFC 0010).

## The fresh fans

With a valid history the finish reads two of the four fans a frame, rotations {0, 2} or {1, 3} in turn, but the trace
and the merges computed all four. They now work on those two: the dispatches are half as high and their rows are moved
onto the fresh fans' (`production_hrc_fresh_fans.hlsli`). No fan reads another's rows, so no byte of the picture or of
the history changes. The first frame, and any without a history (a plain render into a target), still does all four.
Beside shaders older than 0.48.0 (SPIR-V) every frame does all four, as before.

## The media

`btbh_gpu_window_scene_set_radiance_cascades_media` takes an extinction and a top for every texel of the occlusion
field. Light keeps exp(-extinction x distance) of itself. A ray piece that starts above the medium's top passes over it,
as over a source with a top. The march's steps stay as they are, since they decide what it sees of the sources, and the
medium is summed inside each step in parts of a texel at most: a clear medium draws the same bytes as none.

A setter with an array, not a field of `BTBHGPUSceneRadianceCascades` or a list of discs: no struct changes, and the
host already fills arrays of this shape for the occlusion.

A cloud catches light through its own particles: lit particles (RFC 0013) already read the cascades' field. The cloud
does not scatter light back into the field.

Behind a band two units deep the share of light left, for extinctions 0.2, 0.7 and 2 (exact: 0.670, 0.247, 0.018), was
0.669, 0.246 and 0.018 at HIGH, and 0.677, 0.256 and 0.020 at LOW.

## Cost

RTX 3070 Ti, 1920 x 1080, a city of 24 houses, microseconds of GPU time, median of 20 frames, 256 repeats a pass, the
GPU idle before and after (`btbh_gpu_rc_media_smoke bench 256`). "Field" is the trace, merges, finish and reproject.

| | trace | up | down | finish | resolve | reconstruct | field |
|---|---|---|---|---|---|---|---|
| LOW, four fans | 37 | 5 | 13 | 26 | 19 | 237 | 83 |
| LOW, two | 36 | 5 | 12 | 25 | 18 | 238 | 83 |
| HIGH, four fans | 65 | 18 | 33 | 25 | 93 | 239 | 145 |
| HIGH, two | 42 | 14 | 26 | 25 | 93 | 241 | 111 |

- Two fans take 24 % off HIGH's field and 7 % off all its measured passes, and nothing measurable off LOW.
- Media, measured with all four fans: 40 microseconds more at HIGH, 34 at LOW.
- The edge-aware reconstruction, a full-resolution pass, is half of HIGH's measured cost and 70 % of LOW's: a cheaper
  glow has to come from there. Not measured: the sources' draws and the compose.

## Tried and left out

- **The tent** (three paths at even slopes in merge up). Root mean square error over the reference's mean, against 512
  rays a quadrant from every cell, today / tent 1/8 / tent 1/4: city LOW 1.1633 / 1.1627 / 1.1623, city HIGH 0.2791 /
  0.2789 / 0.2787, pillars HIGH 0.2992 / 0.3001 / 0.3016 (far from the light 0.1424 / 0.1479 / 0.1559). It changes
  almost nothing in the city and makes the pillars' shadows worse. A likely reason, not tested: our three finest levels
  are traced, not merged, so few merges are left for it to correct.
- **The reciprocal pass** (one pass for both directions of a line). Our transmittance depends on the direction: a piece's
  height is where it starts, source tops test that height, and a source's opacity depends on the sky behind it. Making it
  symmetric changes how roofs and streets take light.
- **A 3D HRC.** Over v2's 72 units 64^3 is 1.1 units a voxel, taller than a 0.735 house, so the alleys and roofs the
  field tells apart today are gone. By the page's formula (our reading) it needs about 440 MiB, against 6.5 for HIGH, and
  its author measured 4.5 ms, against about 0.15 ms for HIGH's field.

## Known, not touched

A checkerboard between neighbouring cells of the raw field, strongest at LOW, was there before (0.47.2) and stays.
