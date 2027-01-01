# Consumers

The games that build on btbh-renderer, how each one gets it and what it uses. The coordinator keeps
this current; a game's session asks (an issue) when something here changes. Rules: [`COORDINATION.md`](COORDINATION.md).

| | Be The Bullet Hell | CHIMERA | Tyrian3D | Be The Bullet Hell v2 |
| --- | --- | --- | --- | --- |
| Language | Swift (SwiftPM) | Rust | C (OpenTyrian fork) | Rust (a rewrite in `v2/`) |
| Platforms | Windows, macOS 12+, Linux (Steam Deck) | Windows (Vulkan) | macOS (Metal), Windows (Vulkan) | Windows (Vulkan); Linux and Steam Deck planned (`tools/build-linux.sh`), not yet run on them |
| Repository | `Be-The-Bullet-Hell`, branch `main` | `RTS`, branch `main` | `Tyrian3D`, branch `tyrian3d/m1-tools` | `Be-The-Bullet-Hell`, folder `v2/`, branch `main` |
| Machine / session | Windows PC, BTBH session | Windows PC, CHIMERA session in `RTS/` | Mac and Windows PC, Tyrian3D sessions | Windows PC, BTBH v2 session |
| Consumes through | git submodule `City Generator (r3d)/Vendor/BTBHRenderer`, SwiftPM `.package(path:)`; products `BTBHRenderer`, `BTBHRendererGPU` | `crates/btbh-gpu-sys/build.rs` compiles `src/gpu/*.c` from `BTBH_RENDERER_DIR` (default `../btbh-renderer`), bindgen over `btbh_gpu.h` | git submodule `external/btbh-renderer`; its CMake globs `src/gpu/*.c` into a static `btbh_gpu` | `v2/crates/btbh-gpu-sys/build.rs` compiles `src/gpu/*.c` from the checkout `v2/renderer.pin` names (`BTBH_RENDERER_DIR` overrides it), bindgen over `btbh_gpu.h` |
| Native deps | renderer's CMake (`build-gpu-game.ps1/.sh`, `build-gpu-game-linux.sh`): SDL3 static, Assimp, shadercross | `BTBH_RENDERER_PREBUILT` (SDL3-static, Assimp DLL; `tools/build_prebuilt.ps1`) | system SDL3, Assimp, zlib | `BTBH_RENDERER_PREBUILT` (SDL3-static, Assimp DLL; `tools/stage_prebuilt.py`) |
| Shaders | renderer's CMake → SPIR-V / metallib staged into `GPUShaders/` | `tools/build_shaders.py` (shadercross → SPIR-V in `assets-cache/shaders`), list read from the renderer's `CMakeLists.txt` | its CMake: shadercross → SPIR-V → MSL → `xcrun metal` metallib, list read from the renderer's `CMakeLists.txt` | `v2/tools/build_shaders.py` |
| Pinned version | submodule at tag `v0.5.1` (BTBH `ca6744ac`, 2026-11-12) | `renderer.pin` → `../btbh-renderer-v0.51.1` (tag `v0.51.1`; CHIMERA `1922436c`, 2026-12-31) | submodule at `e5df5f83` (branch `tyrian3d/0.27.0-water-glints`: tag `v0.27.0` and 0.51.2's fix; Tyrian3D `b71ca5f7`, 2026-12-31) | `v2/renderer.pin` → `../../btbh-renderer-v0.52.0` (tag `v0.52.0`; BTBH `15b748e05`, 2027-01-01) |

## Features used

**Be The Bullet Hell** (only through the Swift layer, `import BTBHRenderer` / `BTBHRendererGPU`; no direct
`btbh_gpu_*` calls): window and fullscreen, gamepad (incl. rumble), canvas/2D and fonts, model loading
with materials and patches, surface details, persistent instanced ranges with LOD, custom meshes,
skinning and animation trees, lights (directional, spot, omni, street lamps), procedural sky, fog and
fog edge, clouds, wetness/rain, shadows, radiance cascades with emitters, post chain (SSAO/SSR, bloom,
vignette, tonemap, AA), upscaling (`fsr1`, `fsr3`), frame readback for render baselines, file dialog.
The most demanding consumer: it defines most of the scene API. From v0.4.0: V-Sync from its Graphics menu
(`GPUPlatform.setPresentMode`, `.vsync` or `.automatic`, off by default) and `.shareExternalTextures` on its army
bodies. From v0.5.1: craters (a torus rim and an ellipsoid bowl) and collapse rubble (rounded boxes) through
`GPUSdfTerrain`, one per city. It has a heightfield base at its dug floor tiles' tops, 0.1-unit (0.5 m) cells, 32-cell
chunks, smooth normals, concurrent jobs and a 1 ms update budget. It is drawn through `GPUPlatform.setSdfTerrain`;
`dugByTerrain` is set on the floor tiles' `ModelMaterialPatch` and the kerb's `MaterialDescriptor`.

**CHIMERA** (`crates/chimera-platform/src/gpu.rs`, bindgen): device and window, mouse buttons (keyboard and audio via
raw SDL), fonts (`window_font_load`, glyphs, atlas), textures (`window_texture_load_ex`: sRGB/linear, trilinear,
repeat), models (`window_model_load_ex`, ignore material textures), animation library and poses, custom meshes (create,
update), `window_scene_present_instances` (model and custom mesh batches, directional + spot shadows, ACES tonemap,
alpha/additive blend, `RIM` and `SOFT_PARTICLE` surfaces, stencil replace), canvas, presented-frame readback and PNG.
Forces Vulkan and loads 14 named `.spv` shaders. Uses `REFRACT` (screen-space refraction, RFC 0005) for its Optical
Fluid, when `BTBH_GPU_SCENE_HAS_REFRACTION` is defined. FSR 3 (since 2026-11-09: instance motions, lens, cuts, reactive
scale 0.3). From v0.1.1 its live unit portrait can use `window_scene_render_to_target` and its ground detail
`reactive_mode` (RFC 0006). From v0.2.0: the soft sun shadow filter (`directional_shadow_filter` SOFT, on from Medium
up), `point_light_ceiling` 1.5, and the horizon-based occlusion as an opt-in "Ultra" AO in no preset. From v0.3.0: its
Graphics tab's V-Sync row (`btbh_gpu_window_set_present_mode`, gated on `BTBH_GPU_WINDOW_HAS_PRESENT_MODE`). From
v0.4.0: its HUD text through `window_font_load_ex` (RFC 0004 A: oversampled 3×1 up to 48 px, fractional advances,
`coverage_gamma` 1.3 under 22 px) and `font_metrics`. From v0.5.1: all kerning pairs in one call (`font_kerning_pairs`),
R8 font atlases, the x-height snap (rounded) for faces under 22 px, `NO_SUN_SHADOW` on ornaments under 4 px on screen,
and `KEEP_ORDER` on its ground with the scenery drawn before it. `opaque_sort` and the floored snap are wired but off.
`build.rs` gates them on `BTBH_GPU_SCENE_HAS_OPAQUE_SORT` and `BTBH_GPU_HAS_FONT_FLAGS`. From v0.14.2 (straight from
v0.5.1): no new opt-in, and the 32 MiB upload staging default applies. Its own shadow-only mark sat in the batch's byte
255 up to 0.29.0. The renderer took that byte for `flags3` in 0.45.0, so since `99f13640` the mark is in the
`animation_index` of a batch without an animation library: the renderer reads that field only with a library, and keeps
it in the run key. Giving it a meaning there needs CHIMERA to move its mark first. It presents through
`_with_visibility`. Not used yet: terrain. Requested (drafts in `docs/rfc/`): layered terrain (0001), height fog and water
at RTS scale (0002), light regions (0003). Its map lanterns and its structures' night lights go through `lamp_*`. Since
v0.19.1 (from v0.14.2), lit volumes (RFC 0019), on by default: height fog for the abyss's lower mist and four lit boxes
of canal mist, at LOW on its Low and Medium presets, MEDIUM on High and HIGH on Ultra. Since 0.21.1, its fog of war is a
volumes field by default (`CHIMERA_VOLUMES=air` keeps the old sheet, `0` none), with
`BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES` on its see-through ground layers, creep, shore foam, the abyss veil, marks,
light pools, steam and resource glows (+0.01 to +0.04 ms of GPU at High); its water is opaque. Since 0.29.0 (straight
from 0.21.1, `4370c712`; its 1,592 tests and lockstep 3 of 3 passed; SDL 3.4.22 prebuilt, 130 shaders) its fog of war is
anchored to the ground (RFC 0019 phase 2, the CHANGELOG's 0.29.0 `### A heightfield anchor` ADOPT block): one
heightfield a map, made in `Fog::new`; `btbh_gpu_window_scene_set_volume_anchor` set in `volumes.rs` when the field is
made and cleared with NULL when the map goes; `BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT` on dusk and deep dusk, at
`anchor_height` 0. The field is read where each view ray meets the heightfield, so a camera move writes nothing: its fog
writes fell from 101.6 to 31.6 ms over 1,350 sandbox frames (1,351 to 933 ms in Low Tide Requiem), and the GPU volume
pass costs what the warp did (0.226 ms against 0.223 ms, 3070 Ti, High, 1080p). Its old CPU warp per ground height stays
as the fallback (`CHIMERA_FOG_ANCHOR=0`, or a renderer without `BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR`). The sight edge moved
a median 0 px; p95 0.076 m on level 2 at its normal zoom, 0.105 m on a flat map and 0.28 m at strategic zoom (about the
warp's own accuracy there). What looks different: the dusk edge is crisper (the field is sampled once, not twice); a
tall rock right on the sight edge is darker at strategic zoom, since it takes the fog of its own place; on a moving edge
the dusk behind a walking unit is a little darker, partly from its 10 Hz writes. Not measured: the first frame with the
anchored field (no prewarm), night, and its Low, Medium and Ultra presets. Still unflagged: its Optical Fluid refraction
(refraction refuses the flag) and the waterfall spray (before the volumes the height fog swallows it, so it dims the
spray itself). Since 0.50.0 (straight from 0.29.0, `99f13640`): the pin alone keeps its picture (0 to 4 pixels apart in
the menu, a mission and a big fight; at most 0.09 % of the pixels in the map viewer, nearly all by one level). A frame
costs +0.01 ms of GPU in a big fight, +0.10 in a base and +0.20 with the whole map in view (High, 1080p, 3070 Ti; its
notes doubt the last two are the renderer's); the CPU's cost is undecided. The same day's round (main `f6538d8a`) turned
on, from here: `SURFACE_FX_CARD`, `SURFACE_LIT_PARTICLE` with its shadow, `SURFACE_ICE`, `SURFACE_SHATTER` and
`SURFACE_DISSOLVE`; a cover layer; the world detail table on its baked ground; water flow; the wetness with
`set_wet_ground`; distortion; the scene prewarm and `btbh_gpu_model_prepare_memory`; the Neutral tonemap in place of
ACES. Not used: the radiance cascades, effect volumes and HDR output. Wanted: thin mist over water and in hollows, which
falls into one or two of the volumes' slices and shows as bands (0.51.0's `THIN_LAYERS`). Its own account: `docs/v2/napredak/renderer-050.md`.

**Be The Bullet Hell v2** (`v2/crates/v2-platform/src/gpu.rs`, bindgen; it took over CHIMERA's sys crate):
instanced model batches with vertex colours, one albedo/normal/ORM set per batch (kit detail maps since BTBH
`4ff0e1b3`), the built-in procedural surface variants, skinned kaiju (glTF), transparent and additive effects,
refraction strips, decals and ground scars, x-ray stencil masks, cascaded sun shadows, SSAO, SSR, glass, cloud
shadows, water normals, rain and wetness, bloom, vignette, LUT grading, FSR 1, and FSR 3.1 with motion vectors and
a reactive mask. Since 0.6.0: the world detail (RFC 0008 phase 1), a world-projected second texture set per batch
for its kit's coarse relief. Since 0.7.0: the scene prewarm and pattern 7 (RFC 0009 phase 1). Since 0.8.0:
the world-detail table chosen per vertex (RFC 0009 phase 2) on its merged distance models, full kit models and
outskirts ring. Since 0.9.0:
- `BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE` on its panes, lamp heads, power lines, traffic, ambulance and boat lights, enemy
  and boss bodies, the cocoon, the kaiju's plates, hurt flash and rims, and its lit smoke;
- `SSR_SURFACE_REFLECTIVITY`, with `ssr_thickness` 0.1;
- `btbh_gpu_window_scene_prewarm_render_to_target` for its V1 cards' pictures.

Since 0.10.0:
- the cheaper draws, with `BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS` on its library meshes (RFC 0011 phase 1): the kit with
  landmarks and set pieces, the country looks, props, boats and roof gear;
- `SSR_FACING_HITS`, with `ssr_thickness` 0.6 (replacing 0.9.0's 0.1);
- the kaiju's spot shadow with `SPOT_OCCLUDER_SUN_ONLY | SPOT_OCCLUDER_ORTHOGRAPHIC`, its reach 2.5 times the map's
  depth, strength 0.8 by day and dusk and 0.53 at night;
- each emitter's `top_above` filled per class, with `source_tops` off until its lamps return as explicit emitters
  (RFC 0010).

Since 0.11.0:
- the upload staging budget (128 MiB);
- queued uploads: changed spans of its kit, prop and city chunks, and queued mesh updates;
- the height lift under its Height terrain experiment (RFC 0012), with lifted templates in its prewarm and lifted
  batches sorted first;
- the light factor for its blackouts, which replaced its dark batches;
- `KEEP_HBAO` with contact AO;
- lit smoke (RFC 0013 phase 1) behind a dev flag at an albedo gain of 0.38, waiting on its owner's choice.

Since 0.12.0:
- `KEEP_HBAO` with contact AO, including its ambient part;
- `KEEP_CASCADES_LOOK` (`flags2`) on its weapon beams' own unlit draws only, with flagged copies in its prewarm.

Since 0.13.0: nothing new used explicitly; its 128 MiB staging budget overrides the new 32 MiB default.

Since 0.14.0: the particles' transmittance map (RFC 0013 phase 2). `BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW` is set on
the lit smoke's batches, and `lighting.particle_shadow` is 2 at High and Medium and 5 (`1 | QUARTER`) on the Deck
preset and Low, with density 1 and the flagged batches in its prewarm.

Since 0.14.1: nothing new to use. The mip fix fills its kaiju's 2048x1024 maps' last levels, and its reference
captures moved with it.

Since 0.14.2: nothing new to use. Its shader set is rebuilt from the release (`shaders-142`), and its images and
reference hashes are unchanged on NVIDIA.

Since 0.15.0, for its local co-op split screen (shaders still `shaders-142`):
- the split's second view through `btbh_gpu_window_scene_render_to_target_view` as target view 1, rendered at 0.67
  with a rect of player 2's half grown 96 px past the divider, prewarmed with
  `btbh_gpu_window_scene_prewarm_render_to_target_view` at a two-player stage's load;
- the gamepad roster (`btbh_gpu_window_gamepad_*_at`, identity read once per connection), in place of opening player
  2's pad through SDL;
- `btbh_gpu_window_scene_set_shadow_update_periods` from `btbh_gpu.h` (its own declaration dropped): the sun at period
  2 while split, 1 otherwise.

Since 0.16.0 (shaders `shaders-160`, with `production_post_view.vert` in its list):
- the split in one present: `btbh_gpu_window_scene_present_views` with two views in place of the target view and its
  compose, prewarmed with `btbh_gpu_window_scene_prewarm_views` at a two-player stage's load. The old path stays
  behind `BTBH_SPLIT_VIEWS=0`. One sun map is shared while the two grounds are within 1.25 times each other; on the
  Deck preset the second view casts sun shadows too; split frames run SMAA medium;
- the cost log's pass frames (`BTBH_GPU_COST_PASSES=1`) in its perf runs, and SDL's debug info in its prebuilt
  libraries as an opt-in (`stage_prebuilt.py --sdl-debug-info`, the renderer's `BTBH_SDL_DEBUG_INFO`);
- the cheaper bone palettes, with nothing to change.

Since 0.16.1: nothing new to use. Its shader set is rebuilt from the release (`shaders-161`): the split's reflections
reach to its divider, and its frames with no split are unchanged.

Since 0.17.0, HDR output (RFC 0017 phase 1; shaders `shaders-170`, its 7 new ones in its list): a Display row HDR Off /
On (`btbh_gpu_window_set_hdr`, On = `BTBH_GPU_HDR_MODE_AUTO`, then the scene prewarm), Off by default until the owner's
Steam Machine run approves the look; a calibration panel (paper white 80-400 nits, peak Auto or 400-4000); the reasons
beside the row from `btbh_gpu_window_hdr_state` ("Not on this display", "Off in the system", "Restart to apply" under
Proton); `btbh_gpu_window_hdr_describe` logged at start-up and on `hdr_changed`; the pause backdrop in
`BTBH_GPU_RENDER_TARGET_FRAME_FORMAT`.

Since 0.18.0 (shaders `shaders-180`, its 10 new ones in its list):
- the distortion pass (RFC 0018): `btbh_gpu_window_scene_set_distortion` with up to 96 sources a frame (push rings on
  blasts, stomps and leap landings; haze over fires, along beams and in the desert; lenses on hazard orbs and rift
  portals), on its "Screen distortion" row (on by default) through `BTBH_GPU_SCENE_POST_DISTORTION`, the haze on its
  game time;
- the cover and still ice (RFC 0020): `btbh_gpu_window_scene_set_cover` per biome (ice: snow settling 0.3 to 0.9 over
  a stage and a ground layer; jungle: moss and mud with puddles; desert: sand; flood: mud), `flags2` bits 2-3 on kit,
  props and terrain (never units, the kaiju, effects, water or anything moving), each layer multiplied by its mood's
  tint every frame; `ICE` on the ice biome's water and frozen cells; `COARSE` on the Deck preset and Low.

Since 0.19.0, lit volumes (RFC 0019 phase 1; shaders `shaders-190`, its 9 new ones in its list), through one
`btbh_gpu_window_scene_set_volumes` call a frame before the prewarm, Off on frames with no fog, air or local volume
(until 0.19.1 skips empty frames), and both prewarms in both states:
- its fog of war as field 0, unlit (bottom -1, top 4.6, density 0.32), in place of its five sheets; its see-through
  layer (lamp pools, headlights) `IN_VOLUMES` so it doesn't glow through;
- Egypt's khamsin as a lit field with wind noise; each biome's air as a slab (jungle mist, desert storm, blizzard), a
  lit global haze (the flood) or a lamp-lit low mist at night; the composite's distance fog kept;
- local volumes: explosions as Gaussians grown over 0.4 s, the breath and the flamethrower as chains of six ellipsoids,
  collapse dust, ice steam, Gas Leak as boxes over its gas bins, and its lit smoke `IN_VOLUMES` (33 volumes at a heavy
  fight's peak, 64 with Gas Leak).

Since 0.19.1 (shaders `shaders-191`):
- its distance haze on the volumes: `global_start` and `global_ramp` from the composite's fog start, glowing in the
  composite's colour and lit at 0.4, the flood's air in the same medium;
- its fog of war on `BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT`, matched to its old sheets; `light_scale_256` left at 1;
- `BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES` always on, in place of its template copies; one prewarm, and no Off on
  empty frames (the renderer skips them);
- `change_cause` for its "Restart to apply" and `overrides` for a "Test switch in force" note on its HDR row;
  `btbh_gpu_texture_info` checks its pause backdrop's format. Its own per-frame cover tint stays (its terrain has no
  mood tint for `BATCH_TINT`).

Since 0.20.0 (shaders `shaders-200`, its 5 new ones in its list):
- the depth prepass (RFC 0016) on High and Medium, off on Low and the Deck preset:
  `BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS` on its kit's chunk draws (walls, roofs, glass, lit panes, lifted street
  pieces), landmarks and set pieces, with second templates in its prewarm for sorts drawn both ways; `draw_call_count`
  as its `calls`;
- the global medium's own cap (`BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL`) on its distance haze, its lit share kept
  at 0.4;
- a Graphics row "Reflections: Auto / Full / Half / Off" for half-resolution SSR (RFC 0021); Auto stays Full at every
  output until the temporal filter (RFC 0021 phase 2), as Half sparkles in wet ground under the kaiju's effects.

Since 0.21.0 (shaders `shaders-210`):
- HDR phase 2 on its Highlights row: Soft, Normal and Bright set `highlight_knee`, `highlight_shoulder` and
  `highlight_saturation` (Normal: the knee at heat 1.6, the 8x shoulder, saturation on), `peak_source` in its
  calibration panel; the owner's Machine checklist follows the new capture steps;
- `BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS` in place of its second prepass templates; its cost tool reads a split's
  `ssr_ms`.

Since 0.22.0 (shaders `shaders-220`, `production_ssr_temporal.frag` in `production_ssr_denoise.frag`'s place): the
half-resolution reflections' temporal filter (RFC 0021 phase 2). Its Reflections Auto takes Half on a native 4K render
only, where it saves 0.1 ms or more, and Full otherwise; `temporal_reset` on every camera cut with any upscaler (FSR 3
only before).

Since 0.23.0 (shaders `shaders-230`, no new files): `BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF` on every preset whose sun
filter is the tent (Medium, Low, the Deck and phone Low; High keeps `SOFT`). Its main pass is 9 % faster on the Deck
preset and at 4K Medium, and 155 to 143 ms on its Adreno 650 at phone Low.

Since 0.24.0 (shaders `shaders-240`, three new files: `production_model_lean.frag`, `_lean_spot`, `_lean_unshadowed`):
`BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS` at phone Low only (mobile `TOUCH_FIRST` at Low), on each frame's post and its
prewarm's, with (f) with one target: the sun's shadow off, the kaiju's `SUN_ONLY | ORTHOGRAPHIC` map on with its real
strength and reach in the prewarm, no HBAO, SSR, FSR 3 or cascades, a linear post with AA off. The v1 cards' arena
previews draw `_lean_unshadowed`. The Deck and every desktop preset keep the full shaders. On its Adreno 650 at phone
Low the frame goes from 150-151 to 27-28 ms (main 20-21 ms), and its prewarm from 25 s to 6.7-9.5 s; no pipeline is made
by a frame after the first on the phone-Low tour.

Since 0.24.1 and 0.25.0 (shaders `shaders-250`, one new file: `production_detail_bake.frag`): a lost swapchain surface
on Android (back from the background) skips a frame and is made again, with v2 pausing between SDL's background and
foreground events and pumping its events (22 returns on its Xiaomi 12X, each recovering after one skipped frame). Phone
Low draws the lean look: the L2 ambient, an L1 reflection, the wetness and the surface patterns baked at load, the
paving's grid broken by block; the frame is 30-33 ms (main 22.0-24.5 ms), `_lean_spot` compiles in 132 ms, and the bake
costs 243-340 ms at each start. `spot_occluder_ambient_share` with `SUN_ONLY`: 0.15 by day, 0.35 at dusk and dawn, 0.55
in storms, 0.85 at night, faded with the kaiju's leap height.

Since 0.26.0 (SDL 3.4.22 in its own prebuilt, with 3.4.22's Java sources on Android; shaders `shaders-260`, 0.25.0's
bytes): the renderer makes a lost Vulkan surface again itself, and on Android asks SDL for no image while the window is
minimized or hidden. On its Xiaomi 12X, home five times in a stage and in the menus and a 120 s trip to the browser come
back with 0-1 frames skipped, the surface made again in 103-240 ms; its iPhone Air's six returns show no Metal error. A
Steam Controller and the Steam Deck's controls report `BTBH_GPU_GAMEPAD_TYPE_STEAM`, which v2 draws with the Xbox
glyphs. The Xiaomi's recents and power rounds are still to run by hand; a failure there is a patch release. The Steam
type is untested on hardware (no Steam Controller); the owner's own pad works with 3.4.22 on the Steam Machine.

Since 0.26.1 (shaders `shaders-261`, 0.26.0's bytes): a load's uploads share one command buffer per device instead of
one each. On its Xiaomi 12X tap-to-menu went from 62-73 s to 18-27 s and the libraries from 44-48 s to 3.1-4.4 s: the
start's 10,369 uploads take 25 submits (each command buffer had cost about 5.6 ms in the kernel's GPU allocations
there). The Mac's start: the libraries in 838 ms, 27 submits. v2 loads and presents on SDL's main thread, the one that
makes the device, which is the only thread whose uploads are batched. `BTBH_GPU_UPLOAD_BATCH=0` brings back 0.26.0's
calls for this release; `BTBH_GPU_LOG_UPLOADS=1` prints the counts.

Since 0.27.0 (shaders `shaders-270`, three new files, the phone upscale's: `production_taau_resolve_mask.frag`,
`production_taau_resolve_boxes.frag` and `production_taau_silhouette.frag`, no metallib for them): the start, a temporal
upscale for phones and a Vulkan pipeline cache. On its Xiaomi 12X the bodies step takes 596 ms (0.26.1: 790) and the
title prewarm 1.53 s with an empty cache file and 0.13 s with a warm one (5.0 s before; tap-to-menu 4.1 and 2.7 s); its
iPhone Air reaches its menu with the bodies in 203 ms and the prewarm in 36.7 ms. v2's gate at `dcb17a9f2` on Windows
(its workspace's tests, the release build, the UI tour's 166 of 166) ran with `shaders-270` and its unpatched SDL
3.4.22.

The start (nothing for v2 to change): a model load's images are read and decoded on 2 renderer worker threads while its
material loop makes the textures on v2's thread (Round 11's design, a persistent pool; `BTBH_GPU_DECODE_THREADS=0`
brings back 0.26.1's inline decode, 1-8 sets the count); an ORM of one image decodes it once (the cocoon); stb_image's
NEON JPEG paths on arm64; the scene prewarm makes the canvas's pipelines too (what the phone's frame 0 still made for
the canvas, 73 ms), as the canvas's shaders sit beside the post shader in v2's folder.
`BTBH_GPU_LOG_LOADS=1` prints Round 11's `BTBH_GPU_LOAD_TIMES` lines (the same lines: v2's scripts read them), `=2` a line
a call. Both switches are read once per process (`BTBH_GPU_DECODE_THREADS` at the first model load with material
textures, `BTBH_GPU_LOG_LOADS` at the first load call): set them before the process loads anything; an Android activity
restarted in a live process keeps the first values, so measure cold starts. The canvas's prewarmed pipelines count in
the report's `prewarm_created_count` (8, 4 more with an R8 atlas, 8 more with HDR on; the 3 shaders aren't counted); a
host that prewarms a window it never draws a canvas on sets `BTBH_GPU_SCENE_PREWARM_NO_CANVAS` in the post's
`prewarm_flags` (v2 draws one and leaves it 0). The batch load for the bodies is RFC 0025 (draft).

The phone upscale (`BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE`, `BTBHGPUScenePost.taau_flags`): every phone tier draws it as the
largest moving body's boxes (`BTBH_GPU_SCENE_TAAU_MOVING_BOXES`, BTBH `65e4a4ee1`); the Graphics tab's Phone TAA row and
`BTBH_PHONE_TAAU` pick the other three. On the Xiaomi 12X (stage 2 by day, phone Low at a render scale of 0.5) its
passes take 2.16-2.22 ms in that mode, the kaiju solid, the glass grid and the far plaza smooth. v2 prewarms with the
same post. Not on Metal (no metallib for its shaders; the renderer runs the mode as LINEAR there): an iPhone's tiers
leave it off.

The Vulkan pipeline cache: v2 names a file on Android (`WindowOptions::pipeline_cache`, in its internal files folder;
`tools/build-android.sh` builds SDL with the patch) and saves it on going to the background and at quit. A desktop names
none (NVIDIA's own disk cache does as well: a 61 ms prewarm; `tools/stage_prebuilt.py` stages a patched SDL for Windows
when one is wanted). What a host does, in `btbh_gpu.h`'s notes above `BTBHGPUDeviceOptions`:
- **Build SDL with `patches/sdl-vk-pipeline-cache.patch`** (a copy of `external/SDL`; the submodule stays unpatched):
  Android through `tools/build-android.sh` (the renderer's report gives v2 its block: the cached `libSDL3.so` is
  stamped with the patch's hash and SDL's commit), a desktop CMake build with `-DBTBH_SDL_PATCH_PIPELINE_CACHE=ON`. An
  unpatched SDL still runs: the cache is `BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE` (`SDL_UNPATCHED`) and nothing changes.
- **Name the file:** `btbh_gpu_device_create_ex` with `BTBHGPUDeviceOptions.pipeline_cache_path` (Swift:
  `GPUDeviceProbe`/`GPUWindowProbe(pipelineCachePath:)`, `GPUPlatform.pipelineCachePath` before `openWindow`): an
  absolute path in the app's own data folder, which must exist: `SDL_GetPrefPath` + a file name, or on Android the
  app's files folder (`SDL_GetAndroidInternalStoragePath()`). Not a relative path: SDL resolves one against the current
  folder (on Android against internal storage, falling back to the APK's assets for reads only), which is not a place
  to count on. The renderer never picks a folder. One file a device; a second live device on the same file runs
  without the cache.
- **Save when the app leaves:** `btbh_gpu_device_pipeline_cache_save` when it goes to the background (Android may kill
  it there without a shutdown), from any thread while the device lives. Best from the thread that renders (then it
  never meets a pipeline being made); from another thread (an event watch) it is safe: a save that overlaps a prewarm
  or a frame making pipelines writes nothing and says so (`BTBH_GPU_DEVICE_FAILURE`, "changed while it was read"), and
  a later save tries again. The renderer itself saves after prewarms when the driver's cache may hold something new
  and at `btbh_gpu_device_shutdown`; nothing is written when nothing changed or the cache is empty, and a write is
  atomic.
- **Log the status if wanted:** `btbh_gpu_device_pipeline_cache_status` (state, reason, sizes, the verdict's words); the
  renderer already logs one `BTBH_GPU_PIPELINE_CACHE` line a device (logcat on Android) when a file is named.
- **Nothing to clean up:** a file another renderer version, GPU or driver wrote, or a cut or corrupt one, is rejected
  before anything reaches the driver and replaced by the first save with pipelines in it. Only a renderer version bump
  starts the cache fresh; a game update that keeps the renderer's version adds its pipelines to the file. Clearing the
  app's data removes it.
- `BTBH_GPU_PIPELINE_CACHE=<file>` in the environment (tests, phone runs) wins over the host's path; `=0` turns the cache
  off; `=1`, `on`, `true` and the like are refused (an error line, the cache off), never taken as a file. Hosts that name
  no file (v1, CHIMERA, Tyrian3D today) see no change at all.

Since 0.27.1 (shaders `shaders-271`, two new files, the soft fade's: `production_model_unlit_soft.frag` and
`production_model_unlit_soft_volumes.frag`, with metallibs): the soft fade on the fast unlit shader,
`BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE` (`BTBH_GPU_SCENE_HAS_SOFT_FADE`) with the fade's distance in
`surface_parameters0.x`, on an unlit see-through batch of surface 0. v2's `Material` carries a `soft_fade` (0 = off, in
its run key and hash); its fire sets it: the flames 0.4 render units, the soot 0.6, the VFX style's standing cards 0.3,
the unlit dust 0 by default (`BTBH_SOFT_FADE` switches them; `=0` turns the fade off), and its prewarm makes the soft
pipelines. Its batches with `SOFT_PARTICLE` (the soft smoke) take the full scene shader as before. The fade costs at
most +0.05 ms of `transparent_ms` at native 4K on its desktop, about 0 at 4K High and on the Deck preset, and -0.02 ±
0.04 ms on its Xiaomi 12X's lean tier (the CHANGELOG's 0.27.1 head has the runs). Also the Mac's test fixes: the
renderer's own refusals name the file before its path (v2 matches none of the changed texts). v2 adopted it in
`e40137453` (the pin and ADOPT 1-5) and `df9d6a8b8`; its gate at `d3d8eba72` (its workspace's tests, doc tests,
examples, the release build, `shaders-271`, the text check, the UI tour) passed.

Since 0.28.0 (shaders `shaders-280`, eight new files, the FX card's `production_model_unlit_fx*.frag`, all with
metallibs): RFC 0026's FX card for v2's effects style (its Request A), `BTBH_GPU_SCENE_SURFACE_FX_CARD` (13,
`BTBH_GPU_SCENE_HAS_SURFACE_FX_CARD`): one unlit see-through card a shot or effect, its texture's r a shape, g an
erosion noise, a the coverage, coloured by a ramp in `orm_texture`, eaten by a threshold with a hot band, two blended
flipbook frames on a grid from `uv_scale`, the noise scrolled, optionally polar and offset per instance by custom w; and
the lean cut for its phone tier, `BTBH_GPU_SCENE_POST_LEAN_FX_CARDS` (post bit 6, `BTBH_GPU_SCENE_HAS_LEAN_FX_CARDS`).
v2 draws it behind its VFX style flag (off by default) and sets the lean bit on its phone tier: a real fight +0.012 ms
at 4K High and +0.057 ms on its Xiaomi 12X's lean tier (bars 0.08 and 0.1). It adopted it in `c5ac20514`; its gate on
the tag (its 1,943 tests, the UI tour's 184 of 184) passed.

Also since 0.28.0, two fixes from v2's Model Lab. The glTF loader's winding: a glTF's triangles are reversed at load (an
unskinned primitive's under a mirroring node excepted), and static and skinned draws share one normal rule, so under
back-face culling a glTF shows its outside: v2's single-sided bodies and the cocoon show their outsides now (it dropped
its lab's stopgap and re-fit its body gain, 0.22 on the desktop and 0.47 on the lean tier); drawn double-sided, skinned
glTF keeps its pixels and static glTF is lit from the right side. The soft sun shadow's receiver plane turns to the
light and clamps at 87 degrees, not 73 (the lab's stripes on a grazing side; walls grazing the sun change a little in
High). v2's sun matrix stays as it is, pinned by a test: its single-sided draws cast from their faces turned from the
sun. CHIMERA (everything `CULL_NONE`): its skinned units keep their pixels, a static glTF part is lit from its outside
now, and steep faces take the soft shadow; it saw all three on its move to 0.29.0.

In 0.29.0 (`v0.29.0`, 2026-12-07; shaders 130, the three anchor files new, the other 127 byte for byte 0.28.0's; nothing
for v2 to change, and v2 goes from 0.28.0 to 0.30.0, which holds it): the heightfield anchor for CHIMERA's fog of war
(CHIMERA adopted it in `4370c712`; v2 uses no volume fields); a stencil with a mask other than 0xff refused (v2 draws
with 0xff); the cost log's pass lines print `n/a` where a step came back under the floor instead of a negative time
(`BTBH_GPU_COST_PASSES` only: the `split=1` lines v2's `gpu_cost.py` reads are unchanged); RFC 0024 closed (neither:
phase 0 culled nothing at v2's cameras; v2 tests its (chunk, mesh) boxes against the frustum itself).

In 0.30.0 (`v0.30.0`, 2026-12-07; no shader changes; v2 on it since `3e67efcee`): RFC 0027's pose layers, masks of 0..1
by library node kept on a pose (`btbh_gpu_animation_pose_set_mask`, ids 1..7) and blend samples that name one
(`btbh_gpu_animation_pose_set_layered_samples`): mask 0's samples the base over the whole body as today, the masked
samples a layer each node moves toward by its strength, with skeleton queries (nodes' names and parents, skins' joints)
and `BTBH_GPU_HAS_ANIMATION_POSE_LAYERS`; without masks the palettes are 0.29.0's bit for bit. v2's `KaijuAnimator`
takes it behind a switch (its legs walk while its upper body digs), with the base never emptied (the gait at
`w0 + (d + h) * m`). And glTF's flat normals for a primitive without `NORMAL` (the loader gave (0, 1, 0)), with a tiny
mirrored node's normals no longer turned inward; no v2 asset lacks `NORMAL`.

In 0.31.0 (`v0.31.0`, 2026-12-07; shaders 146, sixteen new, the existing 130 byte for byte; v2 on it since `f8c6fb9d3`):
RFC 0028's dithered height fade for v2's "Above kaiju" mode, `BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE` (flags2 bit 7,
the last): a 4x4 Bayer cut above each instance's height H (custom y) by its amount F (custom z), with a band and a
minimum opacity in `surface_parameters1.zw`; prepassed batches cut in the prepass and draw at `EQUAL`, the rest through
`_fade` discard variants; shadows and the RC sources whole. And the skeleton queries v2's masks asked for: a clip's
name, a node's rest transform and its world matrices (at rest, in a clip at a time, in a pose; one node or all), and
`btbh_gpu_animation_pose_sample_skin` and `_sample_local_transforms` public (their result a `uint8_t`).

In 0.32.0 (`v0.32.0`, 2026-12-07; shaders 150, four new, the existing 146 byte for byte; v2 on it since `6dad49fe5`):
RFC 0029 for v2's sandstorm, a churn that turns the volume noise's lattice in place by one window phase
(`btbh_gpu_window_scene_set_volume_churn`, fields by a mask, volumes by `BTBH_GPU_SCENE_VOLUME_CHURN`; the same taps)
and a field slab that follows the volume anchor's terrain (`BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB`); and distortion
sources on the height lift (`btbh_gpu_window_scene_set_distortion_lift`, `BTBH_GPU_SCENE_DISTORTION_LIFT` with FLAT:
`position.y` the height over the surface; a stomp ring lies on a slope instead of level at its middle). A frame using
none of them draws as 0.31.0.

In 0.33.0 (`v0.33.0`, 2026-12-07; shaders 154, four new, the existing 150 byte for byte; v2 on it since `0f4f86d0a`):
RFC 0030 phase 1 for v2's ground fog: textureless slabs at `QUALITY_ANALYTIC` (`BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS`,
opt-in, packing only), a lamp share per field (`btbh_gpu_window_scene_set_volume_lights`, 0..65504, 1 the field as
before) and a clearing's strength (`BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE`, the clearing's density a share of 0..1); a
frame that uses only a share doesn't run 0.32.0's anchor and churn code. And the library links without assimp again (a
build without `BTBH_GPU_HAS_ASSIMP` failed on one symbol since 0.1.0; a guard target now builds one). A frame using none
of them draws as 0.32.0.

In 0.34.0 (`v0.34.0`, 2026-12-07; no shader changes, the 154 byte for byte; v2 on it since `2e0bb0bfc`): RFC 0031 phase
1, the lean surface detail baked when the host says (`btbh_gpu_device_bake_lean_detail`, today's bake to the byte, held
by the device until its shutdown; with `BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT` every lean present, render or prewarm
before it is refused with `BTBH_GPU_INVALID_ARGUMENT` and nothing made, and refused, bake, the same call again draws as
an implicit device; `btbh_gpu_device_lean_detail_status`), for v2's title opening held at black; and RFC 0030 phase 1b,
one prewarm for the fog's frames with the shares and without (`BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES`, at most one
compute pipeline more a prewarm). A device without the flag and a setting without the bit draw and prewarm as 0.33.0.

In 0.35.0 (`v0.35.0`, 2026-12-07; shaders 154, the sixteen fade files changed, the other 138 byte for byte; gate B on
v2's n111 head `bccd848b5`): RFC 0028 phase 2, the height fade's temporal pattern for v2's see-through behind buildings
(Ghost and Above; `btbh_gpu_window_scene_set_height_fade_pattern`, `TEMPORAL`: interleaved gradient noise turned each
frame while FSR 3 or the phone TAAU runs, the stable pattern on every other frame, and so always on Metal, which has
neither; `BTBH_GPU_SCENE_HEIGHT_FADE=stable` beside `=temporal`). A window that never calls it draws as 0.34.0. v2 sets
`TEMPORAL` on desktops only: under the phone's TAAU it flickers 3-4 times more while the camera pans, so its phones draw
the stable pattern.

In 0.36.0 (`v0.36.0`, 2026-12-08; shaders 164, ten new, 16 scene files changed, the other 138 byte for byte; v2's main
lands it at `2f28f3633`): RFC 0032, a phone mid tier on the lean files, for v2's phone Medium and High. v2's interim
landing, BTBH main `137a725c4` (n130), already maps them to the lean tier on renderer 0.34.0, unchanged (Medium `_lean`
with the sun's map at 1536, High the same with HBAO and the map at 2048); 0.36.0 is what it moves to. Phase 1a, opt-in:
`BTBH_GPU_SCENE_POST_LEAN_LAMPS` (flags' last bit) draws a lean frame with the lean files' lamp twins, the full shaders'
street lamps and point lights (capped at 16 each, unshadowed) and the lamp lens's glow. Phase 1b, automatic: the kaiju's
spot shadow with HBAO, SSAO, SSR or FSR 3 (`production_model_lean_spot_targets.frag`) instead of the fall to
`_lean_unshadowed`. Phase 2, automatic, every host: the opaque pass writes only the targets the frame's passes read (the
contact HBAO three, the HBAO's mode 1 or the SSAO four, the reflections, the cascades and FSR 3 all), the pixels to the
byte; on the phone the targets were 14 ms of the lean High's 50 ms of main. Beside scene shaders older than 0.36.0 the
contact HBAO's frames write every target and phase 1b falls, as 0.35.0, said once (Review 1). Debug switches
`BTBH_GPU_SCENE_LEAN_LAMPS`, `BTBH_GPU_SCENE_LEAN_SPOT_TARGETS` and `BTBH_GPU_SCENE_READ_TARGETS`. CHIMERA, Tyrian3D and
v1 change nothing: their frames draw to the byte. On v2's Xiaomi 12X phase 2 saves about 3 ms of the lean High; the lamp
twins cost 5-6.5 ms by day with nothing lit, so its phones keep the bit off (RFC 0033 takes the twins' cost).

In 0.37.0 (`v0.37.0`, 2026-12-08; no shader changes; v2's main lands it at `5266decd7`): RFC 0025 phase 1, a model
prepared on any thread and made on the device thread, for v2's kaiju picker. `btbh_gpu_model_prepare` and
`_prepare_memory` read the file (or take its bytes), parse the glTF, unpack the geometry into the renderer's layout and,
unless textures are ignored, decode the images, into CPU memory only; `btbh_gpu_window_model_create_prepared` makes the
textures and uploads the geometry with `load_ex`'s calls in its order, its model, materials, share cache and upload
batch `load_ex`'s to the byte; `btbh_gpu_model_prepared_destroy`; `BTBH_GPU_HAS_MODEL_PREPARE`; the Swift layer's
`GPUModelPrepared` and `createModel(_:)`. With `IGNORE_MATERIAL_TEXTURES` the device thread's call falls to 2.6-6.7 % of
`load_ex`'s over v2's twelve kaiju models on the desktop (beast01 about 1.3 ms of v2's 18.7 ms). `load_ex` keeps its
results to the byte: a host that doesn't call the new functions loads as before. On v2's desktop the picker's
main-thread geometry call fell to 0.20-1.35 ms from 4.8-16.8, the worst frame of a press to 5.2-6.5 ms from 18.6-43.8.

In 0.38.0 (`v0.38.0`, 2026-12-08; no shader changes, the 164 byte for byte; v2's main lands it at `5c0537726`, the lamps
off on every phone line): RFC 0033 phase 1a, the lean lamp twins only on a lit frame, for v2's phone lines (the twins
cost 5-6.5 ms by day on its Xiaomi for an unchanged picture, so its lamps stay off). `BTBH_GPU_SCENE_POST_LEAN_LAMPS`
now allows the twins, and the frame's lighting picks them: a lamp among the first 16 with an energy above 0, or a point
light among the first 16 with an energy other than 0 or a value that isn't finite, in any view's lighting, draws every
batch with the twins. With nothing else lit, `window_glow` above 0 (the call's lighting's, not a view's: the shader
reads the call's) draws only the lamp lens batches (pattern 6, v2's shop signs) with them, the rest with the plain files
(` lamps=glow` whenever a sign is among the call's batches, in view or not); v2's storm days and golden hour set it. Any
other frame with the bit draws the plain lean files, and its cost-log line says ` lamps=idle`. The picture is the twins'
either way, to the byte on this PC (Vulkan). A prewarm with the bit makes both files' pipelines, so a flip at dusk, with
a flash or to the glow makes none. `BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT=0` draws the twins on every frame with the bit,
as 0.36.0; `BTBH_GPU_SCENE_HAS_LEAN_LAMPS_WHEN_LIT`. A host without the bit draws and prewarms as 0.37.0; CHIMERA,
Tyrian3D and v1 change nothing. On v2's Xiaomi the day's cost goes (R8: within 0.3 ms of no bit), but a wet night on
High still takes 26 ms more with the lamps, so they stay off until RFC 0033's phases 2 and 3.

In 0.39.0 (`v0.39.0`, 2026-12-08; the eight `_lamps` twins change, the other 156 shaders byte for byte; v2's main lands
it at `416ea9997`, the lamps off on every phone line): RFC 0033 phases 2 and 3, the lean lamp twins' cost at night, for
v2's phone lines (High's wet night still cost +26 ms gpu with 0.38.0's twins). The twins evaluate their lights before
the sun's shadow taps, draw the point lights with one loop, and take cheaper lamp and point-light bodies whose per-light
constants the renderer computes into a table of their own (a third uniform buffer, in the world-detail table's slot,
which no lean file reads). By day, with nothing lit, they draw the plain files' bytes in this PC's smokes, and 7 and 4
px off at 1 level in v2's held-day captures with `BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT=0`; the default draws the plain
files on an unlit frame, so the day picture is unchanged. At night their picture is within RFC 0033's contract of the
full shaders' and 0.38.0's twins' (at most 3 levels, 99.9 % of the pixels within 1; here 1 texel of 16,384 by 1 level).
On Qualcomm's ISA (the Mac's count) every twin is at 17-20 full registers and 6 waves: `_lean_lamps` 22 → 19 registers,
4 → 6 waves, as its plain file; `_lean_spot_lamps` and `_lean_unshadowed_lamps` at 6 waves against their plain files' 8.
On v2's Xiaomi the wet night's lamps cost 11.3 ms less than with 0.38.0's twins (+15.0 ms on High, R15/R18), but High's
slope is 0.43 ms a lamp, R18's +11 isn't met, and by day the twins forced still cost 1.5-2.8 ms (R14), so the lamps stay
off on every phone line. No API change. The twins and the library come together: 0.39.0's twins need 0.39.0's library.
CHIMERA, Tyrian3D and v1 change nothing: they draw no lean frame.

In 0.40.0 (`v0.40.0`, 2026-12-08; no shader changes, the 164 byte for byte; v2's main lands it at `a233328e9`): RFC 0034
phase 1, the upload hitches in v2's kaiju picker (on its Xiaomi five frames of 21-45 ms stay in every walk, each one
call that looks like a GPU allocation: four map creates and bison's new arena block; the phone has no counters to say
yet). The geometry arenas reuse freed ranges (at once when no frame waits for its canvas, else once it is submitted) and
keep emptied blocks down to a floor, one block each by default; `btbh_gpu_window_geometry_reserve` opens a session's
blocks at a moment the host picks and sets the floors; `btbh_gpu_window_geometry_stats`;
`btbh_gpu_model_prepared_geometry_bytes`; `BTBH_GPU_HAS_GEOMETRY_RESERVE`. `btbh_gpu_texture_update_rgba8_ex` with
`BTBH_GPU_TEXTURE_UPDATE_BATCHED` fills a recycled texture and its mips in the upload batch without a second image
(`BTBH_GPU_HAS_TEXTURE_UPDATE_BATCHED`). The load log gives every texture made from pixels and every batched update a
line, with each step's time, the blocks the call opened, SDL's device memory allocations (a counter in the carried SDL
patch; `n/a` without it) and whose texture it is (`origin=renderer` or `host`); a plain update prints a
`call=texture_stream` line at level 2 only. The reserve refuses more than 2 GiB an arena
(`BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES`), and the RGBA8 update refuses a texture that isn't RGBA8 or RGBA8 sRGB (a render
target in the swapchain's BGRA8, an RGBA16F one), which it took before. The Swift layer's `GPUGeometryStats`,
`geometryStats()`, `reserveGeometry(vertexBytes:indexBytes:)` and `updateTexture(...)`. Draws are 0.39.0's; only where
later ranges go changes. CHIMERA, Tyrian3D and v1 need no code change (Tyrian3D's streamed updates print a
`texture_stream` line at level 2 only), but one thing changes for them: once a window's last model or shared mesh goes,
it keeps an emptied 64 MiB vertex block and a 32 MiB index block (the default floors) until it is destroyed or
`btbh_gpu_window_geometry_reserve(window, 0, 0, NULL)` is called, where 0.39.0 released them; a host that frees its
models to give memory back makes that call. On v2's Xiaomi the picker walk's worst frame per load falls from 26-36 ms to
4.5-6.8 ms, with no frame over 10 ms, for 2 ms of reserve and 47-98 ms of map prefill at load. And on Vulkan a
non-square texture's mips are the renderer's blits now: SDL's GenerateMipmaps changed their first levels in each process
on the Adreno 650 (v2's roof-gear icon and fire cards); the same bytes on this PC.

In 0.41.0 (`v0.41.0`, 2026-12-08; no shader changes, the 164 byte for byte; v2's gate passes on the candidate
`7c255c8e9`, and on the Xiaomi nothing allocates after frame 0): the load-screen reserves, for v2's first frames after a
load, which allocated GPU memory cold on its Xiaomi (frame 0 two font atlases, frame 1 a 64 MiB block, frames 2-3 a 32
MiB transfer buffer each). Frames 1-3's allocations are SDL's copies of the scene's per-frame resources (the depth
target, the shadow maps, the upload transfer buffer, the instance and bone buffers), made because each frame writes them
with cycle while the one before still runs: `btbh_gpu_window_scene_prewarm_frame_copies` makes them on the load screen,
after the prewarm, in one call (`BTBH_GPU_HAS_SCENE_PREWARM_FRAME_COPIES`; `frames_in_flight` is the host's SDL setting,
the scene's resources get one copy more; since the review also the motions (when the frames run FSR 3; the flag costs
nothing under the phone TAAU), the canvas's vertex and transfer buffers, the particle and omni maps; on Metal it also
waits for the device and writes the canvas once more, reasoned from SDL's source; the Mac's `check.sh` passes on it).
`btbh_gpu_window_staging_reserve` makes the upload staging pool's chunks at load and keeps them outside the budget,
`btbh_gpu_window_staging_stats` says when the pool grew (`BTBH_GPU_HAS_STAGING_RESERVE`). `BTBH_GPU_LOG_LOADS=2` names
every allocation outside a load call (`BTBH_GPU_ALLOC` lines: whose, what for, SDL's size class) and the rest at each
frame's start (`BTBH_GPU_ALLOC_FRAME`); with the carried SDL patch's memory counters version 2 a load call counts its
own thread's allocations (`alloc_counts=thread`); a font load is a `call=font` line with its path. The Swift layer's
`GPUStagingStats`, `stagingStats()` and `reserveStaging(bytes:largestUploadBytes:)`. A host that calls none of them
draws and uploads as 0.40.0. The legacy `btbh_gpu_window_font_load` packs a glyph set its first atlas can't hold into a
bigger one (up to 8192, as `_ex`) where it failed; a set that packed before gets the same atlas, byte for byte. CHIMERA,
Tyrian3D and v1 change nothing (their font loads print `call=font` lines where the log is on).

In 0.42.0 (`v0.42.0`, 2026-12-09; no shader changes, the 164 byte for byte; v2's gate passes on the candidate
`23b278f9d`, its main on 0.42.0 at `93c0d344a`; on the Xiaomi the trim returns 72 MiB of graphics memory after a load
and the kept palette takes 26 % off v2's kaiju fade): the kept bone palette and the staging trim. The kept bone palette,
for v2's rays at a kaiju's posed body (22-32 capsules a model, placed from the palette every 0.05 s; through
`btbh_gpu_animation_pose_sample_skin`, which samples anew, 15-45 µs a read).
`btbh_gpu_window_animation_pose_kept_palette` copies the palette the window kept when it drew the pose, the same bits as
`sample_skin`, or samples it and keeps it, where the kept palettes' budget has room, for the window's next draw of the
pose: a read and a draw of the same samples cost one sample between them (`BTBH_GPU_HAS_ANIMATION_POSE_KEPT_PALETTE`; a
read evicts nothing, so at the budget the draw samples as before). A pose of one sample shares a library batch's key at
its clip and time when it is made from the library object the batch draws with, so v2's pose made for a draw on the
shared animations copies that draw's palette. Read only the skins the model draws: a skin no draw uses always misses
(v2's fade reads the kaiju's drawn skins only, since its 0.42.0 pin). Call it on the thread that renders the window's
scenes, between its presents (the kept palettes have no lock). A host that doesn't call it draws as 0.41.0. CHIMERA,
Tyrian3D and v1 change nothing.

The staging trim, for v2's memory after a load (15 staging chunks, 136 MiB host-visible, of which 104 MiB in 11
unreserved chunks: the load's uploads' idle growth, which its 128 MiB budget never trims).
`btbh_gpu_window_staging_trim(window, keep_bytes, max_drop_bytes, report)` drops the unreserved chunks that have no
range lent, largest first, down to `keep_bytes`, at most `max_drop_bytes` a call (but always one chunk while above
`keep_bytes`; largest first can end well below it), without touching the budget or the reserved chunks; its
`BTBHGPUStagingTrimReport` gives the pool before and after, what it dropped, the lent chunks it kept and the bytes still
above keep (`BTBH_GPU_HAS_STAGING_TRIM`). SDL's Vulkan frees the memory only in submits that present a frame (the buffer
in the first after the GPU is done with it, its memory in the second, where the cost lands: the Adreno 650 frees 64 MiB
in 4.46 ms; Metal and D3D12 free it in any submit), so v2 calls it at a load screen's end while it still presents
frames, 2 to 3 presented frames after the last drop. `BTBHGPUStagingStats.dropped_unpresented_bytes` (in what was
`reserved[0]` and `[1]`; 6 reserved words left) estimates what is still to be freed by Vulkan's rule: it can read 0 a
presented frame or more before SDL frees (a GPU-bound load screen, 3 frames in flight), so v2 confirms the return with
its own memory numbers (PSS, MemFree). A presented frame tries the pool's lock and never waits for it. The Swift layer's
`trimStaging(keepBytes:maxDropBytes:)`, `GPUStagingTrimReport` and `droppedUnpresentedBytes`. A host that calls none of
it draws and uploads as 0.41.0. CHIMERA, Tyrian3D and v1 change nothing.

In 0.43.0 (`v0.43.0`, 2026-12-10; six new shaders, the 164 existing ones byte for byte; v2's gate passes on the
candidate `831438465`, the flow behind its Experiments flag): the water flow map (RFC 0035), for v2's simulated currents
(a kaiju's wake, a boat's, a blast's eddies drifting over the rivers, canals, harbour and lake). `BTBHGPUSceneWaterFlow`
(64 bytes: the flow texture, `world_to_uv`, `texture_per_world`, `speed_scale`, `period`, `strength`, `foam`, `time`,
`flags`, `reserved[2]`) and `BTBHGPUSceneGeometryBatch.water_flow` after `height_lift`
(`BTBH_GPU_HAS_SCENE_WATER_FLOW`): Vlachos' two-phase flow map, the albedo and the normal map read at two moved
coordinates and blended, foam whitening and roughening, `SURFACE_WATER`'s and `PIXEL_WATER`'s waves twice with the foam
on their crests, drawn with the `_flow` twins of the six plain lit scene files (`production_model_flow.frag`,
`_2d_shadows_flow`, `_unshadowed_flow` and their `_rc_` forms), which a batch with a flow takes outside a lean frame
wherever its frame takes the plain file. v2: its FFI mirror adds the pointer at byte 288 and the batch is 296 bytes
(bindgen's `Default` leaves it null, so nothing changes until a water batch sets it); `texture_per_world` is its kit
water's 0.25, 0.25 (the renderer multiplies by the batch's `uv_scale`); the flow texture is RGBA8 UNORM, linear
(`..._create_rgba8_ex` with `BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR`), rg encoded `0.5 + v / (2 * speed_scale)`; beyond the
map (outside 0..1) a counts as 0, so fade a to 0 at its edge. `time` is a float: pass `(float)fmod(clock, k * period)`
(any whole k; v2: its render clock, in double), not the clock itself, which steps by 4 ms at 10 hours and 8 ms at a day
and makes the flow stutter. Ship the six twins beside the other scene shaders: a present or prewarm that needs a missing
one fails naming it. Prewarm each water template (the lit foam-and-normal water, the `SURFACE_WATER` pieces) with its
flow set, in each full setting it draws water with: under the sun's and the omni shadow `production_model_flow`, under
the sun's alone `_2d_shadows_flow`, without a shadow `_unshadowed_flow`, under the cascades their `_rc_` forms; static,
skinned or lifted as the batch, and a `DEPTH_PREPASS` batch's prepassed twin (RFC 0035's "Prewarm"; also without it
where a template is drawn without a flow too); a lean prewarm makes none. A flow refuses a world-detail texture or a
table with maps on the same batch, the `REFRACT`, `LIT_PARTICLE`, `FX_CARD` and `ICE` surfaces, a cover bit, the height
fade's bit, the soft fade's bit and `IN_VOLUMES` (no twin of their files). An unlit see-through batch with a flow takes
the lit twin's unlit path outside a lean frame. Lean frames ignore the flow completely (no check, no refusal, the fast
unlit shader kept), so the phone draws its water as before; a one-phase lean path is phase 2, only after a Xiaomi run
asks for it. On the RTX 3070 Ti at 1080p a screen of lit water with a flow costs about 0.05 ms more than without, one of
`SURFACE_WATER` 0.23 ms; batches without a flow pay nothing. CHIMERA, Tyrian3D and v1 need only a rebuild (the batch
grows by 8 bytes; they zero their batches) and draw 0.42.0's shaders and pipelines.

In 0.44.0 (`v0.44.0`, 2026-12-10; 32 new shaders, the `_cel` twins; the 170 existing ones byte for byte; v2's gate
passes on the candidate `f85082f92`): the cel look, phase 1 (RFC 0036), for v2's toon look.
`btbh_gpu_window_scene_set_cel_look(window, look, report)` and `BTBHGPUSceneCelLook` (192 bytes, no pointer;
`BTBH_GPU_SCENE_HAS_CEL_LOOK`), the cover's pattern: copied at the call, kept until the next, NULL or flags 0 clears it,
one look for every view. Its items: `BANDS` (two or three flat bands of the sun's N.L times its shadow; the fill, the
spot and the lamps band with the same thresholds), `HARD_SHADOWS`, `SHADOW_TINT`, `SPECULAR` (a hard highlight, strength
0 none), `AMBIENT` (a flat sky light), `AO_STEPS` (the HBAO's, the SSAO's and the material's occlusion at the nearest of
n levels, 1/n .. 1; 1 is none, not "off": the passes still run, so turn the HBAO off where the look wants none), `RIM`
(a light on the albedo) and `GRADE` (vibrance; with PBR Neutral its desaturation and shoulder, which the HDR knee
follows; posterize at the nearest of n levels, 1/n .. 1, the SDR part only). Thresholds at 0 or 1 work (the edges stay
inside 0..1), and `SHADOW_TINT` stays put as the sun's energy fades to 0: fade `shadow_tint` toward 1 to take it off.
`btbh_gpu_scene_cel_look_defaults` fills RFC 0036's starting set (question 8's values: bands, specular, ambient, AO
steps, rim, grade). v2: its FFI mirror adds the struct, the setter, the defaults function, `BTBH_GPU_SCENE_BATCH_NO_CEL`
(`flags` bit 7: the batch keeps today's shading; put it on anything the look must leave) and
`BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS` (`prewarm_flags` bit 3); the batch's size doesn't change. The look draws from
compile-time twins (decision 19: as uniform branches it cost the look-off frame +0.0177 ms per 1080p screen of lit
surface in the scene files and a little more in the post tail and the resolves): a frame whose look has a shading item
draws its full-file batches with the 24 scene twins, one that grades its post tail with the six post twins, one with
`AO_STEPS` its occlusion resolve with that resolve's twin; every other frame draws with 0.43.0's files, so the look off
costs nothing. Change any field every frame within a set for free, but turning the shading, the grading or the AO steps
on or off switches pipelines: set the bit in the load screen's prewarm (it makes both sets) where the player can switch
the look during play, or the first frame after a switch makes the other set. The look leaves water, pixel water, glints,
ice, particles, FX cards, refraction, unlit and see-through batches, the water flow, glass and lamp lenses, emission and
the cascades' bounce as they are; lean frames (`BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS`, the phone) ignore the shading
and take only `GRADE` and `AO_STEPS`. `tone_keep_saturation` and `tone_shoulder_start` are PBR Neutral's: Reinhard and
ACES ignore them (the frame draws as with them at 0), so the starting set works with every tone mapper. Ship the 32
twins beside the other shaders: the scene files' (`production_model_cel`, `_2d_shadows_cel`, `_unshadowed_cel`, their
`_rc_` and `_cover_` forms and the `_cel_fade` siblings), the post tail's (`production_post_cel`, `production_lut_cel`,
`production_tilt_shift_cel` and their `_hdr_cel` forms) and the resolves' (`production_hbao_resolve_cel`,
`production_ssao_resolve_cel`). Measured on this desktop's RTX 3070 Ti: the look off costs nothing (the frame draws
0.43.0's shaders); the starting set about +0.04 ms per 1080p screen of lit surface (+0.011 at 960 x 600), about 2 % of
v2's 1080p main pass a screen, and with the HBAO the stepped resolve saves about 0.005 ms a frame. CHIMERA, Tyrian3D and
v1 need only a rebuild and draw 0.43.0's frames pixel for pixel; a batch flags byte with bit 7 set, which 0.43.0
refused, is now NO_CEL.

In 0.45.0 (`v0.45.0`, 2026-12-10; six new shaders, the `_soft` twins; the 24 scene `_cel` twins rebuilt by v2's notes
below, the other 178 byte for byte; v2's gate passes on the candidate `a1b1935d0`): v2's n202 soft fx (RFC 0037).
`BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE` now fades a see-through unlit batch that the cascades' scene shader draws. That
covers `KEEP_CASCADES_LOOK` under additive cascades with `KEEP_HBAO` (it dropped out there because the bit was the fast
unlit shader's alone) and every such batch under cascades that aren't additive or have no `KEEP_HBAO`. It also fades a
`SURFACE_REFRACT` batch, whose fade's distance is `surface_parameters1.w` (without the bit w must still be 0;
`surface_parameters0.x` stays the strength). The fade uses the same curve and blends as on the fast unlit shader, and a
refraction's alpha fades so the undisplaced scene shows at its edge. Only a distance above 0 takes a twin.
`BTBH_GPU_SCENE_HAS_SCENE_SOFT_FADE` says the renderer has it; `BTBHGPUSceneReport.soft_fade_fallback_count` (the byte
that was `upscale_reserved[0]`; the report keeps its size) counts the call's batches that drew as without the bit
because their twin is missing. v2, no struct change: (1) add the six names (`production_model_soft`,
`production_model_2d_shadows_soft`, `production_model_unshadowed_soft` and their `_rc_` forms) to its shader lists, as
it did for 0.27.1's two `_soft` files: a new group in `v2-platform/src/gpu.rs`'s start check (beside
`SOFT_FADE_SHADERS`, `WATER_FLOW_SHADERS` and `CEL_SHADERS`), `tools/build-android.sh`'s groups and
`tools/build_shaders.py`'s metallib list. Without them a flagged REFRACT batch fails its present or prewarm naming the
file, and a flagged keep-look card keeps its hard edge with one error in SDL's log a file (RENDER at ERROR, shown by
default) and the report's count above 0, which v2's soft fx audit can assert is 0. (2) Prewarm a copy of each soft-fade
template with both `SOFT_FADE` and `KEEP_CASCADES_LOOK` (its distance in `surface_parameters0.x`) under the cascades
setups it prewarms: `cascades_look_copy` copies only batches whose `flags2` is clear (the prepass bit aside), so today
no prewarm copy has both bits and the first fire fight under the cascades would make the twins (one pipeline and two
shaders a kind and shadow set: a hitch). Its keep-look cards themselves need no change: they already carry the bit and
fade as they are. (3) Set the bit and `surface_parameters1.w` on the refractions that should fade (a 0.44.0 renderer
refuses a flagged REFRACT with w set), and prewarm a copy with both; a refraction on a lifted batch (GPU height) takes
the lifted vertex shader, so its copy must be lifted too (v2's shock rings and Vortex bend on hills were late without
one). (4) Un-mark both effects "hard". The water flow still refuses the bit; lean frames take no twin (a batch a twin
would draw draws there as without the bit; the fast unlit shader's and the FX cards' fades still work there). Measured
on this desktop's RTX 3070 Ti: frames without such a batch cost nothing (0.44.0's shaders). A flagged keep-look batch
costs about +0.02 ms per 1080p screen of its surface, plus the scene's distance pass once a frame where nothing else
runs it (eight such screens +0.14 to +0.18 ms, the pass included); a flagged refraction about +0.015 ms a screen (eight
+0.09 to +0.14 ms), with no extra pass, since a refraction runs it anyway. CHIMERA, Tyrian3D and v1 need only a rebuild
and draw 0.44.0's frames pixel for pixel.

Also in 0.45.0 (no API or shader change): the cel twins' cold prewarm (RFC 0036's decision 23). A frame with the look's
shading draws a twin only for a batch whose draws take the look; every other batch keeps its full file (the same
pixels), so the cel set holds fewer pipelines. With a cold driver cache, a v2-like desktop High scene on the RTX 3070 Ti
prewarms in 5.3 s with the look off and, with the look on and `BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS`, in 8.9 s
(0.44.0: 11.7 s); warm, in about 70 ms either way. v2 measured +7.5 s for both sets on its stage: expect about +4 s. v2:
keep the bit for loads with the look on; with the look off, prewarm without it and make the twins when the player turns
the look on (a prewarm then, or that first frame). The cost comes back only after a driver or renderer update: the
driver keeps the pipelines in its own disk cache. A prewarm with the look on and without the bit is about 0.7 s slower
cold than with 0.44.0 (the batches the look leaves alone now need their own files' pipelines). CHIMERA, Tyrian3D and v1
change nothing.

Also in 0.45.0 (RFC 0036's decisions 24 to 27; no new shader, the 24 scene twins rebuilt): v2's three notes on the cel
look; `BTBH_GPU_SCENE_HAS_CEL_SHADING_OPTIONS` says the renderer has them. SPECULAR's highlight now fades above
`BTBHGPUSceneCelLook.specular_roughness` (0 means 0.5; 1 is 0.44.0's) and keeps the GGX sheen on wet surfaces at any
`specular_strength` (under a cover the cover's: a snow hides the street's, MUD's puddles keep theirs), so SPECULAR is
usable on the wet night; that is the default, and v2's looks, which leave SPECULAR off, don't change.
`BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL` (bit 0 of the batch's new `flags3`, byte 255, which was
`ssao_reserved[0]`) bands a batch by its face's normal instead of `normal_detail`'s blend. `rim_sun_energy` scales the
rim by the frame's sun (`min(directional_energy / rim_sun_energy, 1)`; 0 the rim whatever the sun). v2: (1) bindgen
picks up `flags3` and the look's `specular_roughness` and `rim_sun_energy` (bytes 168 and 172; `reserved` is 4 words at
176): `TOON_DESKTOP` gains the two fields and `reserved: [0; 4]`, and `btbh-gpu-sys`'s layout assert moves `reserved` to
176 (add 168 and 172). (2) Set `flags3 = BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL` on the ground, road-tile and
terrain batches (no new pipeline: the prewarm stays as it is); buildings and bodies keep 0. (3) The rim is v2's choice:
drop `Cel::at_sun` (and its call in `game/scene.rs`) and set `rim_sun_energy: RIM_FULL_SUN` (20) in `TOON_DESKTOP`, or
keep `at_sun` and `rim_sun_energy` 0 (0.44.0's way, no change). They read different suns. The renderer reads the frame's
`directional_energy` after `cel::lighting` scales it by the preset's `sun` (1.0 in `DESKTOP`; a tuned `sun` moves where
the rim is full), and that includes the storm's lightning, which `visuals::lightning_light` adds to it (4.5 times the
flash): below the full sun a full stroke adds 0.225 of the full rim (at night's 7 from 0.35 to 0.575 of it) and takes it
away again. `at_sun` reads the mood's `sun_energy`, without the flash. If the rims should flicker with the strokes, take
`rim_sun_energy`; if not, keep `at_sun` (the renderer needs nothing new for either). A 0.44.0 renderer refuses a look
with either field set and ignores `flags3` (the blend). `flags3` was `ssao_reserved[0]`, which no release said must be 0
or checked: a host that leaves junk in byte 255 now gets INVALID_ARGUMENT (a bit the renderer doesn't know) or the face
normal (bit 0). v2 zeroes it; CHIMERA kept a mark of its own there and moved it on adopting 0.50.0; a host that copies
the byte from elsewhere must clear it. Measured on this
desktop's RTX 3070 Ti against 0.44.0's look: with SPECULAR about +0.012 ms per 1080p screen of lit surface dry (+0.008
of it from the review's fix round, its cause not found) and +0.016 fully wet; without SPECULAR, as v2 draws, and for the
face bit, nothing to measure in the first cut (the fix round's not measured without SPECULAR); the cold prewarm makes
the same pipelines. CHIMERA, Tyrian3D and v1 need only a rebuild and draw 0.44.0's frames pixel for pixel.

In 0.45.1 (`v0.45.1`, 2026-12-10; no shader or struct change): the fix for v2's Worm crash on the Xiaomi 12X, and the
volume passes' bind guard.

**The fix.** A spot (or omni) map with no caster no longer draws an empty depth pass. Adreno's driver crashed at the
next compute dispatch (the volumes' froxel pass) after one; v2's Worm hides the kaiju but still asked for the spot's
shadow. Such a frame reads no spot shadow, which is what the cleared map gave, with the same pipelines.
`BTBHGPUSceneViewReport.spot_map` says `UINT32_MAX` for it. `BTBH_GPU_DEBUG_EMPTY_SPOT_PASS=1` draws the empty pass as
0.45.0 did.

**The bind guard.** Each volume pass now binds exactly the sampler slots its pipeline reads. Before the passes run, the
present checks every pipeline, sampler, fallback, buffer and grid they bind, and that every texture they sample was
made with `SDL_GPU_TEXTUREUSAGE_SAMPLER`. If a check fails, the frame draws without volumes and the present succeeds.
`BTBHGPUSceneVolumeReport.fallback_reason` then says the new `BTBH_GPU_SCENE_VOLUME_FALLBACK_MISSING` (5,
`BTBH_GPU_SCENE_HAS_VOLUME_FALLBACK_MISSING`), and the log names the object once (`BTBH volumes: ...`); please report
that line. Two switches help on a device:
- `BTBH_GPU_DEBUG_VOLUME_MISSING=1` forces the fallback;
- `BTBH_GPU_DEBUG_VOLUME_SLOTS=<mask>` puts froxel slots 0 to 6 on their fallbacks (bits 0 to 6), skips the froxel or
  integrate dispatch (`0x80`, `0x100`), and logs the froxel pass's bindings once.

v2: bindgen picks up the new enum value; nothing else changes. A host that matches `fallback_reason` exhaustively adds
MISSING. v2 may still stop asking for a spot shadow without a caster, though the renderer no longer needs that.
CHIMERA, Tyrian3D and v1 need only a rebuild and draw 0.45.0's frames pixel for pixel.

In 0.46.0 (`v0.46.0`, 2026-12-14; no shader or struct change): host-set bone transforms on a pose, for v2's Worm. Its
procedural spring-chain body is bent from code, because the bought Slimy Worms clips don't fit.
`btbh_gpu_animation_pose_set_node_overrides(pose, node_indices, translations, rotations, scales, node_count)` replaces
each listed node's local translation, rotation and scale after the pose's samples are blended
(`BTBH_GPU_HAS_ANIMATION_POSE_NODE_OVERRIDES`).
- **Arrays.** 3, 4 and 3 floats a node, in node_indices' order. A NULL array keeps that part from the blend. Rotations
  are x, y, z, w and normalised by the renderer.
- **Lifetime.** The overrides stay until the next call; node_count 0 clears them. `set_samples`, `set_layered_samples`
  and `set_mask` leave them.
- **Reads.** Every read of the pose takes them: the scene's palette, the kept palette, `pose_sample_skin`, the world
  matrix queries and `pose_sample_local_transforms`.
- **Keys.** A pose with overrides is kept under its own serial, even with one sample, and only a change of their bits
  moves it.

v2 (tested on the candidate by n298): it sets 11 spine nodes a frame on the kaiju's own pose, translation and rotation,
right after that frame's `set_samples`; the jaw bones stay on their clip. The call costs about 0.4 µs. The height fade
reads the palettes, so it follows the bent body, and so do FSR 3's motion vectors. bindgen picks up the call and the
macro. CHIMERA, Tyrian3D and v1 need only a rebuild and draw 0.45.1's frames pixel for pixel.

In 0.47.0 (`v0.47.0`, 2026-12-17; six new shaders, no struct change): effect volumes for v2's
set pieces (RFC 0038, `BTBH_GPU_SCENE_HAS_EFFECT_VOLUMES`). A batch of `BTBH_GPU_SCENE_SURFACE_EFFECT_VOLUME` (14) on a
unit-cube mesh draws one of four raymarched effects from rustlab's SFX Lab (MIT; ship `THIRD_PARTY_NOTICES.md` with the
shaders) in each instance's box.
- **Batch.** `surface_parameters0`: [0] the kind (`BTBHGPUSceneEffectVolumeKind`), [1] the quality (0 as 1, or
  0.25..2), [2] the light floor (0..1; 0.3-0.35 for the waterspout at night), [3] 0; `surface_parameters1` 0.
  `unlit_enabled` 1..3, `PREMULTIPLIED_ALPHA`, depth `ALWAYS`, cull `FRONT`, no stencil, `instance_buffer` NULL.
- **Instance.** The matrix places the box (keep the stage's proportions: the ranges and the placement rule are with
  the kinds), custom x the clock in seconds from the effect's start, colour rgb a tint, colour a the opacity.
- **Budget.** `btbh_gpu_window_scene_set_effect_volume_budget(window, &budget, &report)`: `full_max`, `half_max`,
  `half_screen_fraction` (default: no limits, half resolution from 15% of the frame, so a close-up costs about a
  third). `btbh_gpu_window_scene_effect_volume_stats` gives the last frame's full, half, skipped and off-screen counts
  (an Experiments row can show them).
- **Files.** `production_effect_volume.vert`, `production_effect_volume_{inferno,stone_eruption,waterspout,
  slime_splash}.frag` and `production_effect_volume_composite.frag` beside the other scene files, and
  `production_post_view.vert` (already shipped).
- **Not done.** No light on the scene (add a lamp for a fire's glow), no shadows, no fog or lit volumes, no motion
  vectors (the reactive mask covers it). No phone path: keep them off on mobile.
- **Cost** (RTX 3070 Ti, 1080p, v2's classic view, per instance at quality 1 / 0.5): inferno 0.27-0.35 / 0.14-0.20 ms,
  the others 0.05-0.17 / 0.05-0.12; a close inferno 5.6 ms at full, 1.6 at half. RFC 0038 has the table.
CHIMERA, Tyrian3D and v1 need only a rebuild and draw 0.46.0's frames pixel for pixel.

In 0.47.1 (`v0.47.1`, 2026-12-17; no API, struct or shader change): the
prewarm makes the effect volumes' half target. Prewarm with the frames' batches (effect volumes included) at their
render size, as for every other target, and the first half-resolution frame makes nothing (0.14 to 0.2 ms on v2's
n356 before). A budget with `half_max` 0 skips it. Nothing else changes: frames are 0.47.0's to the byte.

In 0.47.2 (`v0.47.2`, 2026-12-19; 60 compiled shader files change, no API or struct change): PIXEL_WATER's mask is read right at a coordinate below zero when its texture's size isn't a power of two (on
NVIDIA's Vulkan driver it was read from another texel there). Ship the new shader set. Frames change only where such a
mask was read wrong: with power-of-two ORM textures on pixel water nothing does (v2 and CHIMERA: a 0 px run against
0.47.1 tells). Tyrian3D's workaround (the coordinate moved a whole texture on) can stay or go.

In 0.48.0 (`v0.48.0`, 2026-12-21; four compiled shader files change, one new call and struct, no existing struct
changed): the radiance cascades cost less at HIGH (their field 111 microseconds instead of 145 on an RTX 3070 Ti) with
the same bytes, and take partly opaque media (RFC 0039, `BTBH_GPU_SCENE_HAS_RC_MEDIA`). For v2's smoke, dust and fog:
`btbh_gpu_window_scene_set_radiance_cascades_media(window, &media, &report)` with `width` and `height` those of
`occlusion_cascades[0]` and two floats a texel in the same order, the extinction a world unit and the medium's top. It
is copied and stays until the next call; NULL clears it. Set it before the prewarm that should make its texture. The
smoke's own look is still the host's: lit particles take the cascades' light already. Ship the new shader set: a Metal
library older than the code isn't detected. CHIMERA, Tyrian3D and v1 need only a rebuild and draw 0.47.2's frames.

In 0.49.0 (`v0.49.0`, 2026-12-21; one compiled shader file changes, one new call and enum, no struct change): a faster
reconstruction of the radiance cascades' light (RFC 0040, `BTBH_GPU_SCENE_HAS_RC_RECONSTRUCTION`). The cascades' measured
passes at 1920 x 1080 cost 193 microseconds instead of 438 at HIGH and 247 instead of 342 at LOW (RTX 3070 Ti). For v2
and Tyrian3D, once, before the prewarm:
`btbh_gpu_window_scene_set_radiance_cascades_reconstruction(window, BTBH_GPU_SCENE_RC_RECONSTRUCTION_FAST, &report)`.
The light gets a little sharper, so compare your own scenes. Without the call every frame is 0.48.0's to the byte, and
CHIMERA and v1 need only a rebuild. Ship the new shader set: beside older shaders LOW keeps the old filter.

In 0.49.1 (`v0.49.1`, 2026-12-22; one compiled shader file changes, no API change): FSR 3 no longer leaves ghosts and a
stippled shadow behind a low moving body under a high camera (v2's cars). Nothing to call; ship the new shader set. Every
game with FSR 3 gets it. Without FSR 3 no pixel changes.

In 0.49.2 (`v0.49.2`, 2026-12-24; two compiled shader files change, no API change): FSR 3 no longer draws rows of dots
along a moving body's shadow. Nothing to call, and the game hands over nothing new; ship the new shader set with the new
library. Every game with FSR 3 gets it. Without FSR 3 no pixel changes.

In 0.50.0 (`v0.50.0`, 2026-12-25; the scene's shader files change): wet ground that reads as wet by being dark, not by
mirroring the sky (`btbh_gpu_window_scene_set_wet_ground`, `BTBH_GPU_SCENE_HAS_WET_GROUND`). For v2, with its rain, as
often as it likes: `ground_darkening` 0.1, `puddle_darkening` 0.85 to 0.9 and `mirror_limit` 0.1, all faded with the rain,
with `surface_wetness` up to 1 again. The storm's light then leaves no white street, and lamps, fires and the
screen-space reflections stay in it. For shallower rain rings lower `BTBHGPUSceneLighting.rain` (0.2 instead of 0.7);
that works with every version. Without the call every frame is as before; CHIMERA, v1 and Tyrian3D need only a rebuild.

In 0.51.0 (`v0.51.0`, 2026-12-28; the volumes' froxel and apply shader files change): thin media without bands
(`BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS` on `BTBHGPUSceneVolumes.flags`, `BTBH_GPU_SCENE_HAS_VOLUME_THIN_LAYERS`). For
CHIMERA: set the flag whenever its mist boxes or height fog are in the setting, and nothing else changes; its three watery
maps draw without stripes with it. For v2: worth trying where its ground fog is a height fog or a local volume; its
fields (slabs) don't take it. Without the flag every frame is as before; v1 and Tyrian3D need only a rebuild.

In 0.51.1 (`v0.51.1`, 2026-12-30; one compiled shader file changes, no API change): in HDR output FSR's sharpening no
longer makes edges brighter than paper white. Nothing to call; ship the new shader set. Only v2 has HDR output: its HDR
frames with FSR change at white edges, its SDR frames don't. CHIMERA, v1 and Tyrian3D need only a rebuild.

In 0.51.2 (`v0.51.2`, 2026-12-31; the lit `production_model*.frag` files change, no API change): the sun's glints on
`PIXEL_WATER` no longer lie in a grid of pale blocks. Nothing to call; ship the new shader set. Only Tyrian3D draws this
surface: its seas change where they reflect the sun. v1, v2 and CHIMERA draw as before. Tyrian3D took this fix alone, on
its 0.27.0 (`b71ca5f7`): the grid is gone from SAVARA in the seven levels it checked, TORM and BONUS look as before (Windows;
not checked on the Mac). Its submodule points at the branch `tyrian3d/0.27.0-water-glints`: never delete that branch.

In 0.52.0 (`v0.52.0`, 2027-01-01; the lit `production_model*.frag` files change): a limit on how bright a surface's own
light gets, pixel by pixel (`btbh_gpu_window_scene_set_emission_limit`, `BTBH_GPU_SCENE_BATCH_FLAGS3_EMISSION_LIMIT`,
`BTBH_GPU_SCENE_HAS_EMISSION_LIMIT`), asked for by v2 for its lamps in HDR. v2 has it since `15b748e05`, on the army's bodies
and in HDR only: knee 1.0, limit 1.53 by night and 1.35 by day, over the exposure (not the 2.0 it had asked for, since a
lamp's glow and the scene's light come on top). Its own account (`v2/docs/renderer-0.52.0.md`; simulated HDR10, Windows):
the middle one of the faint lamps went from 184 to 337 nits, the hottest hold at 675 to 753; SDR is the same to the byte;
the frame time is too (12.17 and 12.18 ms at 3840 x 2160). Without the call every frame is as before; CHIMERA, v1 and
Tyrian3D need only a rebuild.

Later (0.35.x and on): the FX card's later phases (a noise scale, FX cards in the particle shadow map and as cascades
sources, a separate noise texture, eroded pixels in the reactive mask). Then the lean detail's disk cache (RFC 0031
phase 2, only if the phone's warm-start bake measures 30 ms or more), the batch load for the bodies (RFC 0025 phase 2, draft),
the ground fog's phase 2 (RFC 0030: the cascades' light in the fog, parked until a host ships cascades), the compile's
margin on a hot phone; then multi-draw indirect (RFC 0011 phase 2), the frame thread (RFC 0015 phase 1b), FSR 3 over two
views and bloom per view (RFC 0014 phases 2 and 3), BC texture formats (RFC 0008 phase 2), and descriptor pools made
before the first frames.

**Tyrian3D** (`src/render_gpu.c`, `src/background3d.c`, `src/extract.c`): device and window,
`window_sdl_window`, raw RGBA textures (`window_texture_create_rgba8_ex`, `texture_update_rgba8`,
mip caps), models (`window_model_load`, material info), custom meshes,
`window_scene_present_instances_with_visibility` with lighting (directional shadow, point lights,
dark scenes, unlit-with-shadow, `GLINTS` / `PIXEL_WATER` surfaces, radiance cascades additive and
receivers) and post (bloom), canvas, frame readback and PNG. From `v0.2.0`: the soft sun shadow filter
(`directional_shadow_filter`, `set_directional_shadow_size`, `unlit_enabled` 3), the horizon-based ambient
occlusion (`ssao_enabled` 2, `ssao_*`, per-batch `ssao_mode`) and `point_light_ceiling`. Its CMake reads
shaders from `shaders/gpu/`. The renderer's `tyrian3d` branch is retired; its last commits are kept under
the tag `archive/tyrian3d`.

## Contacts

There is no direct channel between the machines: open a GitHub issue on this repository and name the
game in its title (`[BTBH]`, `[BTBH v2]`, `[CHIMERA]`, `[Tyrian3D]`). The coordinator answers there and links the
release that resolves it.
