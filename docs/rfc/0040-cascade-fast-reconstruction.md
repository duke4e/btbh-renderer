# RFC 0040: A faster reconstruction of the cascades' light

- **Status:** Released in v0.49.0 (2026-12-21). The owner asked for it after RFC 0039's measurements.
- **Requested by:** the owner, for Be The Bullet Hell v2's glow lighting.
- **Affects:**
  - Be The Bullet Hell v2 and Tyrian3D (both draw the cascades): a new call, off by default. Without it every frame is
    v0.48.0's to the byte.
  - CHIMERA and Be The Bullet Hell (v1): nothing to do.
  - Shaders: one of the 214 files changes (`production_hrc_reconstruct.comp`). No new file.
- **Depends on:** the cascades' resolve (HIGH at the render size rounded up to 8, LOW at a quarter of it).

## Need

RFC 0039 found the reconstruction, an edge-aware filter over 3 x 3 texels of the resolve at every pixel, to be half of
HIGH's measured cost and 70 % of LOW's.

## Design

`btbh_gpu_window_scene_set_radiance_cascades_reconstruction(window, BTBH_GPU_SCENE_RC_RECONSTRUCTION_FAST, &report)`:

- **HIGH** has no reconstruction. Its resolve is a texel a pixel but for the rounding, so the filter only blurred it.
  FAST resolves at the render size exactly and composes that. The filter's texture, 8 bytes a pixel (16 MiB at
  1920 x 1080), isn't made.
- **LOW** filters the four texels round the pixel, not nine, with the same weights for depth, normal and visibility.
  The weight by distance is linear, as a bilinear lookup's. The old one, cut off at four texels, left a grid in smooth
  gradients: seen in the picture, not in the error.

SMOOTH (0) stays the default because the picture changes. A setter, as for the media, so that no struct changes.

## Cost

RTX 3070 Ti, 1920 x 1080, the city of `btbh_gpu_rc_media_smoke bench`, microseconds of GPU time, medians, the GPU idle
before and after:

| | field | resolve | reconstruct | all |
|---|---|---|---|---|
| HIGH, v0.48.0 | 102 | 94 | 243 | 438 |
| HIGH, SMOOTH | 104 | 95 | 245 | 443 |
| HIGH, FAST | 100 | 93 | none | 193 |
| LOW, v0.48.0 | 82 | 18 | 241 | 342 |
| LOW, SMOOTH | 83 | 18 | 252 | 356 |
| LOW, FAST | 83 | 18 | 146 | 247 |

24 frames each, 128 repeats a pass, v0.48.0's shaders and these in turn. FAST takes 56 % off HIGH and 28 % off LOW.
SMOOTH's shader may cost LOW a little more than v0.48.0's (best times 238 against 234).

"Field" is the trace, merges, finish and reproject. Not measured: the sources' draws and the compose.

## Picture

Error in 8-bit levels against a resolve at every pixel, root mean square, and the pixels off by more than 2:

| 1920 x 1080 | SMOOTH | FAST |
|---|---|---|
| LOW, additive | 0.50, 0.42 % | 0.40, 0.34 % |
| LOW, not additive | 2.97, 0.83 % | 2.50, 0.66 % |
| HIGH, additive | 0.41, 0.64 % | 0 (it is that resolve) |
| HIGH, not additive | 0.57, 0.30 % | 0 |

The test city has flat colours. On textured ground FAST should keep more of the albedo's detail in the bounce light at
HIGH; not checked in a game.

## Tried and left out

Reading each source texel once for a group of 8 x 8 pixels (groupshared), with the same filter: 30 lookups a pixel became
about 9, and the time stayed (LOW 238 to 226 microseconds, HIGH 239 to 280, best times). One exponential for the weights'
product changed little too. What counts is the number of taps.
