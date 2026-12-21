# The HRC trial (experiment/hrc-trial, on 0.47.2)

Asked for by Be The Bullet Hell v2 on 2026-12-21, after two pages on holographic radiance cascades (HRC): "reciprocal
HRC" (no licence found: only its description was used, no code) and a 3D HRC. In no release. With nothing set it draws
as 0.47.2, byte for byte.

## Switches

Environment variables, read at every encode:

| Switch | Effect |
|---|---|
| `BTBH_GPU_HRC_FRESH=1` | Skips the two fans a frame with a history never reads. No byte changes. |
| `BTBH_GPU_HRC_TENT=1` or `2` | Three paths at even slopes in merge up, the bent ones at 1/8 (1) or 1/4 (2). |
| `btbh_gpu_window_scene_set_radiance_cascades_media` | Not a switch, a call: an extinction and a top a field texel. NULL: none. |
| `BTBH_GPU_HRC_REFERENCE=1`, `_BENCH=N`, `_DUMP=<file>` | Measuring tools; never for play. |

No existing struct changed. The trace and the finish take one texture more, so the shaders must be this branch's.

## Cost

RTX 3070 Ti, 1920x1080, a city of 24 houses, microseconds of GPU time, median (min) of 20 frames with a history, 256
repeats a pass, the GPU idle before and after. "Field" is trace, merges, finish and reproject. The sources' draws and the
compose are not measured.

| | trace | up | down | finish | resolve | reconstruct | field |
|---|---|---|---|---|---|---|---|
| Low, today | 37 | 5 | 13 | 26 | 19 | 237 | 83 (78) |
| Low, fresh | 36 | 5 | 12 | 25 | 18 | 238 | 83 (81) |
| Low, tent | 37 | 6 | 12 | 26 | 18 | 236 | 83 (80) |
| Low, media | 58 | 6 | 12 | 39 | 18 | 236 | 117 (113) |
| High, today | 65 | 18 | 33 | 25 | 93 | 239 | 145 (128) |
| High, fresh | 42 | 14 | 26 | 25 | 93 | 241 | 111 (97) |
| High, tent | 65 | 22 | 35 | 25 | 93 | 241 | 148 (132) |
| High, media | 96 | 18 | 33 | 34 | 93 | 240 | 185 (153) |

- Fresh fans: 24 % off High's field, 7 % off all of High's measured passes; nothing at Low, whose dispatches are too
  small to gain.
- The edge-aware reconstruction, a full-resolution pass, is half of High's measured cost and 70 % of Low's. Nothing asked
  for here touches it: it is where a cheaper glow has to come from.

## Error against brute force

`BTBH_GPU_HRC_REFERENCE` sends 512 rays a quadrant from every cell, in pieces as long as the finest level's. Occluders
too high to climb (how far a piece climbs depends on its length, which differs by level). Root mean square error over the
reference's mean, open texels, after the temporal filter:

| | today | tent 1/8 | tent 1/4 |
|---|---|---|---|
| Pillars, Low | 0.2524 | 0.2524 | 0.2524 |
| Pillars, High | 0.2992 | 0.3001 | 0.3016 |
| the same, far from the light | 0.1424 | 0.1479 | 0.1559 |
| City, Low | 1.1633 | 1.1627 | 1.1623 |
| City, High | 0.2791 | 0.2789 | 0.2787 |

The tent changes the city's error by about 0.1 % and makes the shadows behind High's pillars worse. By the stop rule it
is not worth having. A likely reason, not tested: our three finest levels are traced, not merged, and the field is small,
so few merges are left for it to correct. What does show in the dumps is a checkerboard between neighbouring cells,
strongest at Low, which the tent does not touch.

## The reciprocal pass: not built

One pass for both directions of a line needs one transmittance for both. Ours differs by direction: a piece's height is
where it starts (a roof or the ground), source tops test that height, and a source's opacity depends on the sky behind it
in the ray's direction. Making it symmetric changes how roofs and streets take light. The saving it was wanted for, not
running all four fans, is what the fresh fans give.

## Media

Light keeps exp(-extinction x distance). Behind a band two units deep the share left was 0.669, 0.246 and 0.018 at High for
extinctions 0.2, 0.7 and 2 (exact: 0.670, 0.247, 0.018), and within 0.01 at Low. In front of it nothing changes, and a
piece that starts above the medium's top passes over it. A clear medium draws the same bytes as none.

A cloud catches light through its own particles: lit particles (RFC 0013) already read the cascades' field. The cloud does
not scatter light back into the field.

## 3D HRC (part B, on paper): no prototype for v2

- Resolution. Over v2's 72 units, 32^3 is 2.25 units a voxel and 64^3 1.1: more than a 0.735 house is tall, and half a
  street of two units. Alleys and roofs, which our field with tops tells apart, would be gone.
- Memory. By the page's own formula and 38 bytes a slot (our reading of its coarsening): about 56 MiB at 32^3, 440 at
  64^3, 3.5 GiB at 128^3, the first size near today's half-unit texel. Our High's working set is 6.5 MiB.
- Time. The author's 0.85 ms at 32^3 and 4.5 ms at 64^3 (their machine) stand against 0.15 ms for our High field.
- What it would add, light by height and through openings, is hardly seen from v2's classic camera. It fits a small
  interior seen from inside.
