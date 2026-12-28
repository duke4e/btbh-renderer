# RFC 0019: Lit volumetrics: one froxel grid for fog, fog of war and local volumes, lit by the scene's own lights

- **Status:** Accepted on 2026-11-28 for phase 1: v2 answered its 13 questions as recommended, and CHIMERA's session
  agreed on the technical side with one added requirement (the fog field interpolated between writes). CHIMERA's
  look (its questions 1, 3, 5) and its pin bump (9) wait for its author. See "Decisions". Phase 1 follows HDR
  output and the distortion pass. Phase 1 implemented on `feature/0.19.0-volumetrics` for 0.19.0, not yet released;
  where it departs from this text, see "Phase 1 as built"
- **Requested by:** the owner, through Be The Bullet Hell v2's coordinator (2026-11-28): recent SIGGRAPH volumetric
  work as one shared feature for both games, for fog and mist, weapons and fog of war, "and surely more places". The
  owner confirmed the source to build on: IO Interactive's Smolder (SIGGRAPH 2026). The Volumetric Gaussian Primitives
  paper (SIGGRAPH 2025) is a reference only
- **Affects:** Be The Bullet Hell v2 and CHIMERA adopt it, opt-in. Be The Bullet Hell (v1, Swift) and Tyrian3D have
  nothing to change. A window that never calls `btbh_gpu_window_scene_set_volumes` makes no new pass, pipeline or
  texture and draws byte for byte as before. Every game rebuilds the shaders with the C core, as every release:
  - four files change their SPIR-V and MSL but not their pictures: `production_particle_lit.frag`, its
    `_2d_shadows` and `_unshadowed` siblings, and `production_model_unlit.frag`. Each gains a slot and a branch that is
    not taken without volumes;
  - three shaders are new, with two includes (listed under "Phase 1").
- **Issue:** none yet. Both games answer the open questions at the end through their sessions
- **Depends on:**
  - Phase 1 depends on nothing.
  - Phase 2 draws into RFC 0013 phase 2's particle transmittance map (0.14.0) and reads RFC 0010's cascade field.
  - It works with RFC 0014's views (0.16.0), and with RFC 0015's frame thread (accepted), whose rule ("copy at the
    call") the setter follows.
  - If CHIMERA agrees, it supersedes RFC 0002 part A (analytic height fog). Part B (water) is untouched.
  - RFC 0017 (HDR output) has no commit yet on `rfc/0017-hdr-output`. Volumes write scene-linear light before the tone
    map, so they don't wait for it.
  - RFC 0018 (distortion) could later add heat haze around fire volumes.
- **Sources:**
  - **This repository:** master `c20c4d0b` (v0.16.1); every line reference below is that commit's. Short names:
    `scene.c` for `src/gpu/btbh_gpu_scene.c`, `internal.h` for `src/gpu/btbh_gpu_internal.h`, `btbh_gpu.h` for
    `include/btbh_gpu/btbh_gpu.h`.
  - **SDL:** 3.4.2's `SDL_gpu.h`.
  - **v2:** BTBH `6da975c4b`, paths under `v2/`.
  - **CHIMERA:** RTS `c1091ded`, paths under `RTS/`, read only.
  - **Smolder:**
    - A. Mueller, "Smolder: Real-Time Volumetric Effect Rendering in Glacier and 007 First Light", Advances in Real-Time
      Rendering in Games, Part II, SIGGRAPH 2026: <https://advances.realtimerendering.com/s2026/index.html>.
    - The slides with speaker notes: <https://advances.realtimerendering.com/s2026/content/AlexanderMueller_Smolder_Siggraph26.pdf>.
  - **Volumetric Gaussian Primitives:**
    - J. Condor, S. Speierer, L. Bode, A. Božič, S. Green, P. Didyk, A. Jarabo, "Don't Splat your Gaussians:
      Volumetric Ray-Traced Primitives for Modeling and Rendering Scattering and Emissive Media", ACM TOG 44(1), 2025,
      presented at SIGGRAPH 2025: <https://doi.org/10.1145/3711853>, <https://arxiv.org/abs/2405.15425>.
    - Project page: <https://arcanous98.github.io/projectPages/gaussianVolumes.html>.
    - Code: <https://github.com/facebookresearch/volumetric_primitives>.
    - SIGGRAPH 2025 session list: <https://www.kesen.realtimerendering.com/sig2025.html>.
  - **Background:**
    - B. Wronski, "Volumetric Fog", SIGGRAPH 2014 Advances:
      <https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf>.
    - S. Hillaire, "Physically Based and Unified Volumetric Rendering in Frostbite", SIGGRAPH 2015 Advances:
      <https://advances.realtimerendering.com/s2015/index.html>.
    - Unreal's heterogeneous volumes:
      <https://dev.epicgames.com/documentation/en-us/unreal-engine/heterogeneous-volumes-in-unreal-engine>.
    - Unity's 6-way lit smoke: <https://unity.com/blog/engine-platform/realistic-smoke-with-6-way-lighting-in-vfx-graph>.

## Need

### The request

- **What the owner wants:** lit volumes, integrated with the lighting, transparency and fog, shared by both games.
- **Named uses:** fog and mist, weapons, fog of war.

### Be The Bullet Hell v2

You play a kaiju destroying cities, top-down, in a bullet hell.

**Scale.** One world unit is one cell and a storey is 0.35 units (RFC 0010, "Need").

**What v2 wants volumes for:**
- **Biome atmosphere:** jungle morning mist, a monsoon flood's rain haze, desert dust storms, ice blizzards, night fog in
  lamp light.
- **Weapons and hazards:**
  - the Gas Leak mutator's clouds: "gas in the streets; fire or an explosion sets off a 3-cell explosion that spreads
    through the cloud" (`v2/docs/mutators.md:29`). Today they are flat green tiles;
  - smoke from fires and wrecks;
  - a flamethrower's and plasma's volume, explosions lit from inside, steam vents, collapse dust, the kaiju's breath.
- **Fog of war,** on in every run since the owner's play-tests (`v2/crates/v2-game/src/fog.rs:1-4`). The request asks
  for "a real volume over the unrevealed city that the kaiju's presence clears". Egypt's twist is the khamsin, "dust
  that settles back" (`v2/docs/night-round-2026-11-24.md:95`, `:369`).
- **Lighting:** the sun with its shadow, the 40 street lamps, and the radiance cascades (RC) field.

**Readability.** The game sets every source's density itself, because it gates enemy salience.

**Its fog of war today** (`v2/crates/v2-render/src/fog.rs:1-59`) is render-side only:
- A reveal value per cell lives in a texture, whose alpha is the fog's density, with a 32-cell margin.
- It is drawn as five see-through sheets from 0.25 to 4.6 cells up, to the tallest roof's height. Each sheet reads the
  texture where the view's ray meets the ground. That way the clear ground on screen is exactly the revealed ground,
  and a roof takes only the sheets above it.
- The reveal uploads at most every 0.1 s.
- It costs the GPU 0.005-0.03 ms at the Deck preset.
- The city, props, lamp pools and enemy bodies take the fog. What the fight draws after it doesn't: shots, weapons,
  hazards, telegraphs, blasts and pickups.
- Enemy salience was measured with it off and on (`fog.rs:26-35`).

**Budgets** (v2's perf round, `v2/docs/perf-2026-11-27.md:33-37`, `:139-182`; this PC: RTX 3070 Ti):
- **4K High:** render scale 1, with FSR 3 as the anti-aliasing. GPU 11.8-15.1 ms, of which post is 4.0-4.6 ms (mostly
  FSR 3 at full 4K).
- **The Deck preset:** the "Steam Machine's stand-in", 1280 x 800 at scale 0.75 (960 x 600 rendered), FSR 1, low
  shadows.
  - GPU 1.2-1.5 ms in play and 1.9 ms on the title.
  - The coordinator puts the whole frame at about 1.6-2.2 ms.
  - Nothing has run on the device itself yet.

### CHIMERA

An RTS after StarCraft II's co-op missions.

**Camera and map** (`RTS/crates/chimera-platform/src/camera.rs:40-61`):
- 28° lens, 56° pitch, 32 m of ground across the screen.
- The wheel zooms 0.6-1.6x, and "Wide zoom" reaches 142 m across. Strategic zoom shows the whole map, tilting to 78°.
- Maps are about 192 m square (`RTS/docs/v2/GDD.md:399`), in metres, on height levels 3.2 m apart. Abyss floors lie
  about 16 m down.

**Its fog of war today:**
- **The simulation:** 1 m cells, updated at 10 Hz. Each team holds a "visible now" bit and an "ever seen" bit per cell
  (`RTS/crates/chimera-sim/src/vision.rs:1-27`). Vision decides targeting and is lockstep state.
- **How it is drawn** (`RTS/crates/chimera-render/src/fog.rs:1-17`): a CPU mesh, a vertex a metre, re-uploaded at
  30 Hz.
  - Clear where units see. A cool dusk at 0.48 over ground seen before. Near-black at 0.8, with a drifting cloud, over
    ground never seen.
  - Drawn with `DEPTH_ALWAYS` and never steeper than the eye's line, so "every surface in the fog dims alike", cliff
    faces included.
  - It costs about 0.12 ms (`RTS/docs/v2/napredak/piksel.md:106`) and has no motion vectors under FSR 3.
- **The look the docs ask for:** SC2's dark teal: unexplored ground dark, but not dead black
  (`RTS/docs/v2/istrazivanje/mape-sc2.md:378`).

**Wanted, not built yet:**
- height fog, already asked for in RFC 0002 (`RTS/docs/v2/GDD.md:452`);
- low mist over the canal; mist, spray and volumetric light by the waterfall (`RTS/docs/v2/sadrzaj/misija-rez.md:748-751`);
- the Eclipse's *Shroud*, an 8 m dome of darkness (`RTS/docs/v2/sadrzaj/kimera-prva.md:306`);
- the Wandering Storm mutator, 9 m, today drawn as rings only;
- mutators in its catalogue: Fog Banks, Smoke Spite, the Gas Thrower and Gas Pods
  (`RTS/docs/v2/istrazivanje/mutatori.md:452`, `:653`, `:772`, `:774`).

**Faked today:** three abyss mist sheets, and transparent "puff" quads for lava steam and waterfall mist.

**Readability:** "Smoke thin and soon gone: a battle's units must stay readable through it"
(`RTS/crates/chimera-render/src/vfx.rs:641`).

**Platform and budget:**
- Windows and Vulkan only, with no handheld target.
- At 1440p its frame is about 7.5 ms on this PC, of which "Atmosphere" is 0.9 ms (`RTS/docs/v2/napredak/piksel.md:39-41`).
- CHIMERA uses neither RC nor lit particles.

### What the two games share

| Use | Game | Shape of the medium |
| --- | --- | --- |
| Fog of war | both | A 2D field the game writes per cell (1 cell, 1 m) over the map, as deep as the tallest roof (v2) or the abyss (CHIMERA). Read along the eye's ray so that cliffs and roofs dim alike. Its own colour first, lit later |
| Height and ground mist, abyss and canal mist, morning mist | both | Thickening below a height, with drifting noise |
| Rain haze, blizzard, dust storm, khamsin | v2 | Uniform or field-shaped, noisy, wind-driven |
| Smoke, steam, dust, gas clouds | both | Many small soft shapes or a street-shaped field, lit by the sun, the sky and the lamps |
| Explosions, flamethrower, plasma, breath | v2 (CHIMERA's blasts too) | Small emissive shapes, lit from inside, fast |
| Night fog in lamp light | both | Any of the above lit by the lamps and point lights (and, for v2, RC) |

## What exists today

### Fog

- **The distance fog and the world-edge fade** live in the HDR composite (`shaders/gpu/production_hdr_composite.frag.hlsl:40-72`).
  - The opacity is `1 - exp(-((view depth - start) * density)^2)`, capped at `fog_maximum_opacity`, lerped toward one
    colour.
  - It is applied at the depth of the opaque surface behind each pixel. Transparent pixels write no depth.
  - The background is skipped (`:45-48`). The scene pass clears it to the fog colour instead (`scene.c:11935-11948`).
- **The settings** are `BTBHGPUScenePost`'s `fog_*` fields (`btbh_gpu.h:1681-1708`). The composite runs when fog, bloom or
  the vignette is on (`scene.c:10301-10305`). Its uniforms are at `scene.c:253-261` and `:13467-13509`. With two views
  it runs per view through `production_post_view.vert` (`:13511-13535`).
- **Lit particles fog themselves at their own depth** (`shaders/gpu/production_particle_lit.frag.hlsl:507-525`, `:661-678`).
  They use a made-up colour that the composite's fog at the opaque depth then turns into the right one. That trick
  works only because the fog is a lerp toward a constant.
- **Height fog doesn't exist.** RFC 0002 part A, a draft, proposes it analytically in the composite.

### Lights a volume could take

All of these are in `BTBHGPUSceneLighting` (3,340 bytes, one reserved byte left at 3,339:
`Tests/btbh_gpu_scene_order_test.c:182-184`):

- **The sun:** direction, colour and energy. Its shadow is one map: 2048² by default, 256-8192 through
  `btbh_gpu_window_scene_set_directional_shadow_size` (`btbh_gpu.h:2641-2648`; `scene.c:28`).
  - It isn't cascaded. v2 fits the matrix to the ground its camera sees (RFC 0014, "Need").
  - `set_shadow_update_periods` redraws it every n frames, and receivers then read the retained matrix
    (`btbh_gpu.h:2649-2674`).
  - The sun's light is dimmed by the cloud layer's shadow (`btbh_cloud_light`).
- **The fill:** a secondary directional light with a 512² map.
- **The spot or omni light:** one at a time, with a 1024² map or a 6 x 512² cube (`scene.c:29-31`).
- **Street lamps:** `lamp_*`, up to 40, each lit through the BRDF (`btbh_gpu.h:1510-1517`). v2 uses all 40 at night, per
  view.
- **Point lights:** up to 32, shadowless, eased under `point_light_ceiling` (`btbh_gpu.h:1529-1537`). Explosions' flashes
  use them; CHIMERA adds one per blast, at most 32.
- **The sky:** nine SH terms and a procedural sky.
- **The lit particle shader holds a ready copy of all of this for a point in space** (`production_particle_lit.frag.hlsl`):
  - the sun through four comparison taps (`:272-302`), the fill (`:333`), the spot and omni (`:358`);
  - the lamps (`:423`), the point lights (`:450`), RC at the point's x and z (`:482-505`);
  - the sky's SH (`:191`), the clouds (`:217`), the particle transmittance map (`:607`).
  - A volume's lighting is the same list with a phase function in place of the wrap.

### Shadows that suit volumes

- **The particle transmittance map** (RFC 0013 phase 2, 0.14.0; `btbh_gpu.h:1595-1610`):
  - one RGBA16F map in sun space, at half or a quarter of the sun map's size;
  - it holds the optical depth τ, τ times depth, and the nearest depth, blended order-independently;
  - receivers read it as a slab: `T = exp(-τ · saturate((d - front) / (back - front)))`;
  - it is drawn every frame, after the shadow maps, with the matrix the receivers read (`scene.c:11809-11835`);
  - with `particle_shadow` 2 the opaque surfaces read it too, so a smoke column shadows the street.
- That is a cheap transmittance function in light space, the role Smolder's moment shadow maps play (below).

### The radiance cascades

- **The field is 2D.** It is a four-quadrant atlas of the light arriving at each texel from four directions, at street
  level (RFC 0010, "What the code does today").
- **Lit particles read it at their x and z**, scaled by `particle_cascade_origin.w`.
- **It is off on frames of two views** (`btbh_gpu.h:3000-3002`), and so is FSR 3.

### Transparency, particles, refraction

The frame's order (`scene.c:12106-12440`, RFC 0013 "The transparent pass"):

1. The opaque pass.
2. HBAO, RC and the SSAO/SSR resolve.
3. The distance pass, which writes R32F at the render size when soft or lit particles or refraction need it
   (`:12350-12398`).
4. The refraction copy (`:12399-12425`).
5. The transparent pass, which writes the colour and FSR 3's reactive mask (`:12426-12438`).
6. The refraction pass.
7. Bloom (`:13384-13466`), on the image before fog.
8. The HDR composite.

What each kind of transparent batch can read:
- **Lit particles** have their own shader with ten of SDL's sixteen sampler slots.
- **The fast unlit shader** that draws most unlit transparent batches uses three slots
  (`production_model_unlit.frag.hlsl:1-7`).
- **The full scene shader** uses all sixteen. `SOFT_PARTICLE` and refracting batches draw with it (RFC 0013, "What the
  last slot costs").

### Post, FSR 3, HDR

- **Bloom** reads the image after the transparent pass and before the composite.
- **FSR 3** reads depth, the opaque pass's motion vectors and the R8 reactive mask (`scene.c:4793-4840`, `:13779`).
  Transparent batches write `alpha · temporal_reactive_scale` into the mask (CHIMERA 0.3).
- **At the Deck preset v2 runs FSR 1.** No temporal filter runs at all there.
- **Everything before the tone map is scene-linear RGBA16F**, which is where RFC 0017's HDR output will start.

### Views

- **`btbh_gpu_window_scene_present_views`** (0.16.0) draws two cameras, each clipped to a half-plane.
- **Per view:** the opaque and transparent passes, the screen-space passes, the distance pass and the composite.
- **Shared, or per view:** a view's own sun and spot maps, and its own transmittance map (`scene.c:11782-11808`).
- **Per view's lighting:** lamps, point lights and the spot.

### Compute, formats and slots

- **Compute shaders:** RC and FSR 3 already run as compute, at `[numthreads(8, 8, 1)]`. They are found beside the post
  shaders (`scene.c:7640`).
- **No shader in the renderer uses wave intrinsics or `groupshared`** (grep of `shaders/gpu/`).
- **Formats:** SDL 3.4.2 guarantees R16G16B16A16_FLOAT for sampling, colour targets and storage on every backend
  (`SDL_gpu.h`, `SDL_GPUTextureFormat`'s notes). 3D textures exist (`SDL_GPU_TEXTURETYPE_3D`). Whether a 3D texture
  takes storage use is a query (`SDL_GPUTextureSupportsFormat`).

### Cost log, prewarm, lazy creation

- **The cost log** (`BTBH_GPU_COST_LOG=1`) splits the GPU frame into groups (`internal.h:621-639`): upload, shadow,
  main, rc_source, rc_field, rc_screen, ssao, transparent, post, ui, and the two view-1 groups. Pass frames cut ssao and
  post into steps (`internal.h:653-678`).
- **The prewarm makes everything a frame needs.** The lazy creation log names what a frame made that a prewarm would
  have (`btbh_gpu.h:3089-3169`). v2's rule: no pipeline after frame 1.

## The two sources

### Smolder (IO Interactive, SIGGRAPH 2026)

**What I could read:**
- The course page lists the talk: Alexander Mueller, Advances in Real-Time Rendering in Games, Part II, 21 July 2026,
  with a PDF and a PPTX.
- I read the PDF's text: the speaker notes for all 113 pages, extracted with `pdftotext`.
- I read the performance table on page 107, which is an image.
- I did not inspect the other slides' images (diagrams, screenshots) or the 265 MB PPTX.
- No video is listed, and I found no IOI blog post. Secondary pages (fan wikis, a benchmark site) add nothing technical.

Everything below is from the notes unless marked as inference.

**What it is.** A volumetric effects framework for Glacier, shipped in *007 First Light*. It is meant to be generic and
fully integrated with the lighting, transparency and volumetric fog, so that volumes are ordinary VFX. Glacier already
had froxel fog. Smolder adds local volumes on top of it.

- **The abandoned first attempt** was GPU particles as density spheres, software-rasterized in compute into moment-based
  OIT at several mip scales. It failed:
  - moderately sized particles each covered hundreds to thousands of pixels, and a large effect had hundreds of
    thousands of them;
  - the result was dotty or blurry, with depth artefacts at the mip seams;
  - shadows cost too much, and effects were hard to author.
- **The shipped representation:** effects simulated offline (EmberGen, Houdini), exported as OpenVDB and packed into a
  one-level sparse grid.
  - Bricks are 4³, stored as 5³ with duplicated borders. Voxels are 4 bits, with a min and max per brick.
  - The brick index is 16 bits, and an occupancy bitmask is walked for empty space.
  - Each asset carries a tiny prebaked GI-occlusion grid.
  - Animated frame sequences, over 450 of them. NanoVDB was rejected for its register pressure.
- **Rendering:** a per-pixel compute raymarch in 8x4 or 8x8 groups, heavy on wave intrinsics.
  - Each group builds ray segments from up to four overlapping volume bounds, sorted in-wave (a ballot rank sort).
  - The step follows the voxel size, and the march exits early when transmittance reaches about 0.
- **Lighting:**
  - Sun cascades (3 covering 25 m, a static scrolling one over 200 m, a low-res global map).
  - A new clustered light list with per-use bitmasks, culled again by the segments (7-8 lights per cluster in their
    example). Projector textures.
  - **Volumetric shadows** are MBOIT-style moments: 4 x 16-bit, from 64² to 1k², omni lights in one octahedral map.
    - Opaque, transparent and froxel fog all sample them, with one bilinear tap and an early-out on the 0th moment.
      This costs about 30 % of a normal shadow lookup.
    - Beer shadow maps were tried and self-shadowed too poorly.
    - Every light gets volume shadows by default. Lights that touch no volume are culled, leaving 10-20, rendered in
      async compute, which the speaker calls about free on consoles.
  - **GI** comes from DDGI probes, sampled at one position per volume, two directions, times the baked occlusion.
  - One generic phase function. No multiple-scattering approximation is mentioned.
  - **Colour and emission** are listed as future work.
- **Integration as shipped,** a "hacky" single integration depth:
  1. The froxel fog is applied to opaque as before.
  2. OIT moments are generated.
  3. Smolder marches and keeps a depth where it becomes fairly opaque, jittered by blue noise.
  4. Fog up to that depth is taken out of the background, Smolder's transmittance is applied, and the fog is put back.
     Smolder's light is attenuated by fog and transparency at that depth.
  5. Its moments are added to the OIT moments before the resolve.

  Their ideal, unified transmittance across all three systems (as they believe Remedy did in Alan Wake 2) was not built.
- **Temporal:** no filter of its own; per-pixel blue noise and the frame's TAA or upscaler.
  - FSR 3 needed Smolder in its reactive mask; without it the ghosting was heavy.
  - DLSS needed strictly per-pixel noise.
- **Resolution:** half and quarter resolution were tried and dropped: poor upsampling, ghosting, and broken per-pixel
  noise. Instead a wave drops its lighting rate to half, then a quarter, once transmittance across the wave falls under
  a threshold, sharing samples through LDS. This saved about 50 % in heavy smoke.
- **Cost:** at settings equivalent to the PS5's, without the async shadow cost, scaling almost exactly linearly with
  the pixel count.
  - The table on page 107, three scenes each:

    | GPU, resolution | Scenes 1 / 2 / 3 |
    | --- | --- |
    | RTX 3060, 1080p | 1.23 / 1.08 / 3.46 ms |
    | RX 6700 XT, 1080p | 0.78 / 0.64 / 1.97 ms |
    | RTX 5060 Ti, 1080p | 0.64 / 0.63 / 1.82 ms |
    | RTX 5060 Ti, 4K | 2.41 / 2.01 / 7.16 ms |

  - Memory reached a few hundred MB for resident animations. A half-resolution mip from the packer cuts it by
    80-85 % on Series S and the lowest PC settings.
  - It shipped on Steam Deck and Series S, but the talk gives no timings for them.

**What fits this renderer:**
- the layering: a froxel grid for the big media, local volumes on top, and transparency taking both at its own depth;
- lighting through the frame's own lights and shadow maps;
- one light-space transmittance map read by opaque, transparent and fog alike, which this renderer already has;
- GI from the existing probe field at a coarse rate;
- the reactive mask for FSR 3;
- a lighting rate lowered where little shows through.

**What doesn't fit, as built:**
- **The asset pipeline.** VDB simulation and an offline packer. Neither game has one, and Smolder's memory is
  hundreds of MB.
- **Wave intrinsics everywhere.** SDL GPU doesn't report subgroup support, and the MSL path is untested here.
  `groupshared` does the same jobs portably.
- **No temporal filter of its own.** That relies on a temporal AA: v2's Deck preset runs FSR 1, which accumulates
  nothing, so per-pixel noise would stay noise there.
- **Per-pixel cost at 4K native** (v2's High). By analogy with the 5060 Ti row (a GPU of about the 3070 Ti's
  class; my inference), 2-7 ms. That is too much for the base layer, which must also draw a fog of war over most of the
  screen in every run.

### Volumetric Gaussian Primitives (Condor et al., TOG 2025, SIGGRAPH 2025)

I read the paper from its PDF, linked from the project page. I found no other SIGGRAPH 2025 paper of that title; this is
the one the name points to.

- **The primitive:** an un-normalized kernel (a Gaussian truncated at 3σ, or Epanechnikov) with one cross-section,
  emission and phase.
  - Extinction is `Σ σᵢ Kᵢ(x)`, so overlapping primitives add.
  - Transmittance along a ray is closed-form (erf for the Gaussian).
- **Rendering:** a volumetric path tracer on OptiX hardware ray tracing, over ellipsoid shells meshed as icospheres.
  Segments come from re-casting at each hit: no sorting, exact order.
  - Lit results take minutes: a cloud of 2.6k-16.2k primitives at 1024 spp on an RTX 3080 took 11.7-26.3 minutes.
  - The real-time numbers are emission-only radiance fields: 28-53 fps on an RTX A6000.
- **Assets** are fitted from VDB grids by optimization, from 15 minutes to several hours. They are compact: 107-639
  KB against a 480 MB VDB.
- **Limits:** a degenerate BVH under big overlapping kernels, lost sharpness, density-only variation.

**Fit (my inference):** poor as a base. It needs hardware ray tracing, which SDL GPU doesn't expose, its lighting is
offline, and its assets come from an optimizer, not an artist.

**What this RFC takes from it:**
- the Gaussian kernel as a volume shape that adds where volumes overlap;
- its closed-form line integral, for phase 2's sun-space optical depth and the analytic tier;
- the argument that a few analytic primitives can stand in for a heavy grid.

Smolder's own failed first attempt (analytic spheres, rasterized) is the warning against going further down that road.

### Techniques considered

| Technique | Strength | Cost and limits here | Used |
| --- | --- | --- | --- |
| Froxel grid (Wronski 2014, Hillaire 2015): a camera-aligned 3D grid, lit per froxel, integrated front to back, applied with one 3D lookup | Resolution-independent cost; big and soft media; many lights; one lookup per opaque or transparent pixel; its own temporal filter | Low xy resolution, so halos at thin silhouettes and soft local detail. Wronski's 160x90x64 grid cost about 1.1 ms (the notes don't name the platform; the game shipped on 2013 consoles, about a Deck's class) | Phase 1, as the base layer Smolder sits on |
| Smolder's per-pixel raymarch of local volumes | Crisp close-up detail; exact segments | Cost scales with pixels (2-7 ms at 4K on a 5060 Ti); needs a temporal AA; VDB assets | Phase 3, as hero volumes at High, procedural first |
| Analytic media in the composite (RFC 0002 A) | About free; exact per pixel | Unlit; height fog and ground-read fields only | Phase 1's ANALYTIC tier and fallback |
| Particles lit as volumes (RFC 0013's lit particles; Frostbite's particle voxelization) | Already built; high frequency; cheap | Billboards, not volumes. Voxelizing them into the grid needs image atomics, which SDL GPU lacks for floats | Kept as the high-frequency layer, inside the volumes (`IN_VOLUMES`) |
| 6-way lit flipbooks (Unity) | Lit-sprite cost, baked lighting | An asset pipeline per effect; flat up close | A game's choice, as lit particles |
| Volumetric Gaussian primitives | Compact, exact, adds on overlap | Hardware RT, offline lighting, fitted assets | The Gaussian shape and its closed form only |
| Sheets, as today (v2's five, CHIMERA's lid) | Cheap and tuned | No light, no volume, CPU work, no motion vectors | Replaced, if the games agree |
| A 3D fog-of-war texture | Any shape | Both games' vision is 2D; 3D uploads cost (v2's texture update submits its own command buffer) | No: a 2D field and a height profile |

### Choice

**Smolder's architecture, built bottom-up for these budgets.**
- **Phase 1** is the layer Smolder assumes, which this renderer lacks: a froxel grid.
  - It holds the global and height fog, two game-written fields (fog of war, gas) and up to 128 analytic local volumes.
  - It is lit by the scene's own sun and shadow map, sky, lamps and point lights, with emission.
  - It is applied to the opaque image before the transparent pass, and transparent batches can take it at their own
    depth.
- **Phase 2** adds Smolder's shared light-space transmittance (the particle transmittance map, drawn by volumes too), its
  coarse GI (RC) and the remaining lights.
- **Phase 3** is Smolder's core, per-pixel raymarched hero volumes, for High, once phase 1's numbers are in.

## Proposal

### The pipeline

Every frame that has volumes (steps 2 and 3 run once per view):

1. **Shadow group, unchanged.** The sun, fill and spot maps, and the particle transmittance map. From phase 2 the
   volumes flagged `SUN_SHADOW` draw into that map too.
2. **Volume group (new):** right after the shadow maps, before the opaque pass. It reads no frame target.
   - **Froxel pass** (compute, `production_volume_froxel.comp`). Per froxel:
     1. a jittered sample position;
     2. the density of every medium there: global, height, the fields, and the local volumes whose froxel range holds
        it;
     3. their scattering-weighted albedo, phase and emission;
     4. the lighting;
     5. the temporal blend.
     It writes in-scattered light per unit length and extinction into an RGBA16F 3D texture.
   - **Integrate pass** (compute, `production_volume_integrate.comp`). Front to back along each column, energy-conserving
     (Hillaire 2015). It writes in-scatter and transmittance, `(S, T)`, per slice, plus the local volumes' own opacity
     (R16F, for the reactive mask).
3. **Apply pass (new),** after the distance pass and before the refraction copy and the transparent pass.
   - A fullscreen draw (`production_volume_apply.frag`; `production_post_view.vert` with views) reads depth and fetches
     `(S, T)` trilinearly at that depth.
   - It blends `dst · T + S` over the opaque image (colour `ONE`, `SRC_ALPHA`, with T in alpha).
   - It writes the reactive mask from the local opacity.
   - The background takes the grid's whole column.
4. **Transparent pass.** An unflagged transparent batch draws over the volumes, as v2's fight effects draw over its
   fog of war today. A batch with `BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES` fetches `(S, T)` at its own depth.
   - Alpha blending outputs `T·X + S` with its alpha.
   - Additive blending outputs `T·X`.
   - The result is exact for any number of layers drawn back to front: the light between the camera and the puff is
     added, and what it hides is taken away.
5. **Bloom, the HDR composite and the rest, unchanged.** Bloom sees the volumes' light, so lamp halos and fire cores
   bloom. The distance fog still applies in the composite at the opaque depth (see "Integration").

Under the ANALYTIC tier, steps 2 and 4's fetch are replaced by a closed-form evaluation per pixel (below).

### The media

All positions and lengths are world (render) units; densities are extinction per unit.

- **The global medium:**
  - a uniform density, plus an exponential height fog `height_density · exp(-height_falloff · (y - height_base))`, with
    one albedo, phase g and emission;
  - its sun-ward transmittance is closed-form, so it self-shadows the sun's light at no cost.
- **Two fields** (`fields[2]`), each a 2D texture the game writes, over a world x/z rectangle:
  - **The texture:** an RGBA8 texture made with `btbh_gpu_window_texture_create_rgba8_ex` and updated with
    `btbh_gpu_texture_update_rgba8`. One channel is read, so one texture can carry the fog of war in one channel and the
    gas in another. `INVERT` reads `1 - texel`, so a "revealed" texture works as is. A NULL texture with a density is a
    uniform field inside the rectangle: a mist slab or a blizzard with noise.
  - **The height profile:** from `bottom` to `top`, fading over `top_softness` above, nothing below. By default it is
    even through the slab. `profile_exponent` moves the density toward the top (`h^k`), so the fog of war can read as a
    lid over the blocks, as v2's sheets do, rather than a haze that thins on the towers.
  - **Where the texture is read:**
    - **`ALONG_VIEW`:** where the eye's ray meets the plane `y = anchor_height`. Every sample along a pixel's ray takes
      that one value, so the clear ground on screen is exactly the revealed ground, and a roof takes only the fog above
      it. This is what v2's parallax sheets and CHIMERA's lid each built by hand. The froxel grid's density still follows
      `y`, so a roof takes less than the street.
    - **Otherwise:** at the sample's own x and z, for a real volume such as a dust storm that walls off where it ends.
  - **Noise:** 3D noise at the sample's own position, offset by the host (`noise_offset`: wind, drift). The renderer
    keeps no time.
- **Local volumes** (`volumes`, up to 128): an ellipsoid, a box or a Gaussian, at a centre, with three half-axis
  vectors (any orientation and scale).
  - **Shapes:**
    - `ELLIPSOID` fades over `edge_softness` toward its shell.
    - `BOX` fades over the same share per axis.
    - `GAUSSIAN` is `exp(-4.5 r²)` inside the shell, which is 3σ (the VGP kernel).
  - **Density and colour:** the core's density, albedo, HG phase g, and emission with `emission_falloff` (0 even, 1
    strongest at the core and none at the shell: an explosion lit from inside).
  - **Noise:** strength, frequency and offset.
  - **`light_scale`** scales the light it scatters, not its emission. Readability without touching opacity.
  - **Emission** is the radiance an opaque, black core shows by itself (the source term is `density · emission`), so
    a thin volume glows less than a thick one.
  - Overlapping volumes add, as VGP's kernels do. Albedo and g are weighted by each one's scattering.
  - **Flags:**
    - `UNLIT`: no light, emission only;
    - `NO_LOCAL_LIGHTS`: sun, sky and RC only;
    - `CLEARS`: inside its shape it removes the global medium and the fields, its own density only shaping it. The
      kaiju's presence, a vent parting mist, a breath through fog;
    - `SUN_SHADOW`: phase 2;
    - `HERO`: phase 3.
  - **Culling:** the CPU computes each volume's froxel box per view from its bounding box. The froxel pass tests the
    box first, so a froxel pays only for the volumes that reach it.

### Lighting

Per froxel, at its jittered sample, once for the mixture: scattering-weighted albedo and g, then `light_scale`.

| Light | Phase 1 | Phase 2 |
| --- | --- | --- |
| Sun | Its energy and colour × the sun map's visibility (one comparison tap at LOW and MEDIUM, four at HIGH; the jitter and the temporal blend do the filtering) × the cloud layer's shadow × the height fog's closed-form sun-ward transmittance × HG(g) | × the particle transmittance map's slab T (volumes' self-shadow, lit smoke's shadow) |
| Sky | The SH's first band (the sky's mean), × `sky_scale` | Unchanged |
| Lamps (40), point lights (32) | Each in reach: its falloff as the lit particle's × HG(g), × `local_light_scale`; the point lights eased under `point_light_ceiling` | Unchanged |
| Fill | – | Its colour × its 512 map, one tap |
| Spot, omni | – | Its cone and range × its map (one gather, one cube tap) |
| RC | – | The four quadrants at the froxel's x and z, averaged (isotropic), × `cascade_scale`, fading with height over `cascade_height` |
| Emission | `density · emission` (with its falloff and noise) | Unchanged |

- **`UNLIT` media** take emission only. Their colour is exactly the game's, as the sheets' is today.
- **The lighting code is the lit particle shader's.** It moves into `production_volume_light.hlsli`, which both include.
  The lit particle's pictures must not change (proven byte for byte, "Platforms and testing").
- **Multiple scattering** isn't modelled beyond the sky term, as in Smolder.

### Integration

- **Opaque surfaces and the background.** The apply pass fogs them before the transparent pass, as Smolder's froxel fog
  is applied before its blur, refraction and OIT. The background takes the column to `far_distance`.
- **Transparent batches.**
  - Unflagged ones draw over the volumes. That is v2's layering today (shots, telegraphs, discs, pickups unfogged) and
    the readable default.
  - `IN_VOLUMES` batches take the volumes at their own depth, as above.
  - **Phase 1 honours the flag** where the batch draws with the lit particle shader (a free slot: t10, t9 and t5 in the
    three variants) or the fast unlit shader (t3). Under the full scene shader it does nothing (no slot is free; RFC 0013
    "What the last slot costs"). Phase 2 frees one there, for `SOFT_PARTICLE` and refraction.
- **Lit particles** keep their distance-fog trick and add the volumes' `T` and `S` at their own depth. That is v2's lit
  smoke inside gas, or in a dust storm.
- **Refraction.** The copy is taken after the apply, so a refracting batch displaces the fogged scene. Its own depth
  takes no volume in phase 1 (full scene shader).
- **SSR, HBAO and SSAO** run before the apply and are unchanged: wet streets don't reflect the fog.
- **The distance fog stays** in the composite after the transparent pass, at the opaque depth.
  - With volumes in front of a far, fogged surface the order is slightly wrong: the far haze is laid over the volume's
    light instead of under it.
  - Hosts that adopt volumes should move their haze into the lit global medium (open questions).
- **Bloom** takes the volumes' light. A fire core or a lamp halo blooms, and fog in front of a lamp head dims its bloom,
  as it should.
- **FSR 3.**
  - The apply writes `local opacity · reactive_scale` into the reactive mask, with `MAX` blending, before the
    transparent pass loads it.
  - Only local volumes count. The fog of war and the height fog are static over the ground, so they keep FSR 3's
    accumulation.
  - Volumes have no motion vectors of their own. The ground's motion under them is right, which CHIMERA's sheet lacks
    today.
- **FSR 1, SMAA, FXAA:** nothing to do. The grid is smooth and noise-free when sampled.
- **HDR output (RFC 0017).** Volumes are scene-linear light before the tone map. Emission above 1 carries into bloom and
  will carry into an HDR output unchanged.
- **World curvature** (`post.world_curvature`) bends vertices only. Volumes are placed in the drawn space, as the
  composite's fog is. Neither game uses it.

### Temporal stability

- **Each view keeps a history:** its last froxels' lit radiance per unit extinction, plus the extinction it was lit at.
- **Each frame:**
  - the froxel's sample is jittered within the froxel along a Halton sequence on the window's frame count (the
    renderer's own, independent of FSR 3's jitter);
  - it is reprojected through the view's previous view-projection;
  - then blended: `lit = lerp(history, current, temporal_blend)`, at 0.1 by default.
- **Density and emission are never accumulated.** They are evaluated fresh each frame, so an explosion growing over
  0.3 s has no trail.
- **The light's history is dropped** where the extinction changed by more than half, or the history falls outside the
  last grid.
- **This is the one place the design departs from Smolder,** which keeps no temporal filter of its own. The grid must
  be stable at the Deck preset, where FSR 1 accumulates nothing.
- **A view starts a new history** on `post->temporal_reset`, on its own `BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET`, when its
  grid's size or quality changes, after a frame without volumes, and always with `BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL`
  (captures and tests).

### Views

- **Each view gets its own grid and history.** They are camera-aligned and cover its whole frame in phase 1; phase 2
  fits them to its half.
- **Each view uses its own lamps, point lights, spot, sun map and transmittance map,** as its geometry does
  (`BTBHGPUSceneView.lighting`).
- **The apply runs clipped per view,** as the composite's views pipeline does.
- **Media and volumes are the frame's,** shared.
- **With two views RC is off,** so phase 2's RC light is too.

Two grids cost twice the froxel passes. At the Deck preset that is about 0.02 ms (below).

### Quality tiers and budgets

The grid's x count is fixed by the tier, and y follows the render aspect (`round(x · height / width)`). A host may
override x and the depth count.

| Tier | Grid (16:9) | Sun taps | Noise octaves | Meant for |
| --- | --- | --- | --- | --- |
| `ANALYTIC` | none: the apply evaluates the global medium and the `ALONG_VIEW` fields in closed form per pixel; local volumes and non-`ALONG_VIEW` fields aren't drawn | none (unshadowed) | 1, at the anchor point | The fallback on a device without 3D RGBA16F storage (reported); a host's floor where only the fog of war and the height fog must show |
| `LOW` | 64 x 36 x 32 (64 x 40 x 32 at the Deck's 16:10) | 1 | 1 | v2's Deck preset and Low; CHIMERA's Low and Medium |
| `MEDIUM` | 96 x 54 x 48 | 1 | 2 | v2's Medium; CHIMERA's High |
| `HIGH` | 160 x 90 x 64 | 4 | 3 | v2's High at 4K; CHIMERA's Ultra |
| `HIGH` + hero (phase 3) | as HIGH, plus flagged volumes raymarched per pixel | 4 | 3 | v2's High, close-up effects |

**GPU targets,** in this PC's cost log for one view. These are estimates to be measured in phase 1, not measurements:

| Tier, setting | Froxel + integrate | Apply | Target total | Share of that setting's GPU frame |
| --- | --- | --- | --- | --- |
| `ANALYTIC`, 1440p | – | about 0.02 ms (in the apply's place) | ≤ 0.03 ms | under 1 % of a 7.5 ms frame |
| `LOW`, v2 Deck (960 x 600 rendered) | about 0.02-0.03 ms (82k froxels) | about 0.02 ms | **≤ 0.10 ms** | about 5-7 % of 1.4-2.2 ms |
| `MEDIUM`, 1080p-1440p | about 0.05-0.08 ms (249k froxels) | about 0.05-0.08 ms | **≤ 0.25 ms** | about 3 % of CHIMERA's frame |
| `HIGH`, v2 4K native + FSR 3 | about 0.15-0.25 ms (922k froxels) | about 0.2-0.3 ms (8.3 Mpx, bandwidth-bound) | **≤ 0.6 ms** | about 4-5 % of 12-15 ms |
| Hero volumes (phase 3), 4K | – | per pixel, covered pixels only | **≤ +1.0 ms** with hero volumes on a quarter of the screen | – |

**How the targets are hit:**
- **Grid cost is independent of resolution,** fixed per tier.
- **Depth slices sit between `near_distance` and `far_distance`.** For a top-down camera the game sets them to bracket
  its ground, so the 32-64 slices land where the action is. `slice_curve` blends linear and exponential spacing.
- **Empty froxels skip the lighting.** Volumes are culled per froxel by their CPU-computed boxes.
- **One shadow tap, smoothed over time,** in place of a filter.
- **The apply is one depth read, one trilinear 3D fetch and one blend.** It discards where T is about 1 and S about 0,
  so a frame mostly free of volumes writes little. At 4K it is bandwidth-bound, which is why it may later fold into the
  SSAO resolve (phase 2) where that runs.
- **Hero volumes (phase 3)** march only covered pixels and drop their lighting rate in dense smoke (Smolder's trick, via
  `groupshared`).

**On the real device:**
- The Deck preset is a stand-in run on the 3070 Ti, so a real device's numbers are a multiple of these.
- My inference only, from FLOPS and bandwidth: a Steam Deck's GPU is roughly 7-13 times slower, putting `LOW` at
  roughly 0.3-0.7 ms there.
- A faster "Steam Machine" GPU would be less.
- The measurement is open question v2-3.

**Memory per view** (three RGBA16F 3D textures and one R16F, ping-pong history included): `LOW` 2 MiB, `MEDIUM` 6.5 MiB,
`HIGH` 24 MiB. A second view doubles it. Add a 16 KiB storage buffer for the volumes and its transfer buffer, made
once.

### API

Additive. No existing struct grows. One new bit in `BTBHGPUSceneGeometryBatch.flags2` (byte 254, bit 1). Sizes and
offsets are for 64-bit, checked with `ctypes` against the C layout rules; `BTBHGPUSceneVolume` has no pointer, so it is
the same on 32-bit.

```c
#define BTBH_GPU_SCENE_MAX_VOLUMES 128u
#define BTBH_GPU_SCENE_VOLUME_FIELD_COUNT 2u

/* BTBHGPUSceneVolumes.quality: what the window's scene presents draw. */
typedef enum BTBHGPUSceneVolumeQuality {
    BTBH_GPU_SCENE_VOLUME_QUALITY_OFF = 0,       /* nothing (as without the call) */
    BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC = 1,  /* closed form per pixel: the global medium, ALONG_VIEW fields; no shadow */
    BTBH_GPU_SCENE_VOLUME_QUALITY_LOW = 2,       /* the grid, 64 wide, 32 deep */
    BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM = 3,    /* 96 wide, 48 deep */
    BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH = 4,      /* 160 wide, 64 deep */
    BTBH_GPU_SCENE_VOLUME_QUALITY_COUNT = 5
} BTBHGPUSceneVolumeQuality;

/* BTBHGPUSceneVolumes.flags. */
enum {
    /* Each frame afresh: no history (captures, tests, a scripted shot). */
    BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL = 1u << 0,
    /* The global medium takes no light: its emission only. */
    BTBH_GPU_SCENE_VOLUMES_GLOBAL_UNLIT = 1u << 1
};

/* BTBHGPUSceneVolume.shape. */
typedef enum BTBHGPUSceneVolumeShape {
    BTBH_GPU_SCENE_VOLUME_ELLIPSOID = 0,  /* full inside, fading over edge_softness toward the shell */
    BTBH_GPU_SCENE_VOLUME_BOX = 1,        /* full inside, fading over edge_softness toward each face */
    BTBH_GPU_SCENE_VOLUME_GAUSSIAN = 2,   /* exp(-4.5 r^2) inside the shell (r = 1 is 3 sigma); edge_softness unused */
    BTBH_GPU_SCENE_VOLUME_SHAPE_COUNT = 3
} BTBHGPUSceneVolumeShape;

/* BTBHGPUSceneVolume.flags. */
enum {
    BTBH_GPU_SCENE_VOLUME_UNLIT = 1u << 0,            /* no light: its emission only */
    BTBH_GPU_SCENE_VOLUME_NO_LOCAL_LIGHTS = 1u << 1,  /* the sun, the sky (and RC, phase 2) only */
    /* Inside its shape the global medium and the fields thin by the shape's weight (1 - w); its density, albedo and
       emission are ignored, its noise shapes the clearing. */
    BTBH_GPU_SCENE_VOLUME_CLEARS = 1u << 2,
    /* Phase 2: casts its sun-ward optical depth into the particle transmittance map (with particle_shadow set). Phase 1
       accepts it and draws nothing more. */
    BTBH_GPU_SCENE_VOLUME_SUN_SHADOW = 1u << 3,
    /* Phase 3: raymarched per pixel at QUALITY_HIGH. Phase 1 accepts it and draws the volume in the grid, as every
       tier below HIGH will. */
    BTBH_GPU_SCENE_VOLUME_HERO = 1u << 4
};

/* A local volume. 128 bytes, no pointer. A volume of density 0 is skipped (not refused). */
typedef struct BTBHGPUSceneVolume {
    float center[3];          /*   0: world position */
    float density;            /*  12: extinction per render unit at the core, >= 0 */
    float axis_x[3];          /*  16: half-axis vectors (direction times half-extent), world units; with density > 0  */
    float edge_softness;      /*  28:   the three must span space (determinant not ~0); 0..1, the share of the     */
    float axis_y[3];          /*  32:   half-extent over which ELLIPSOID and BOX fade out (0: a hard edge)         */
    float noise_strength;     /*  44: 0..1: how much the noise carves the density (0: none) */
    float axis_z[3];          /*  48 */
    float noise_frequency;    /*  60: noise cells per render unit (0: one cell across the shortest half-axis) */
    float albedo[3];          /*  64: single-scattering albedo, linear, 0..1 */
    float phase_g;            /*  76: Henyey-Greenstein asymmetry, -0.95..0.95 (0 isotropic) */
    float emission[3];        /*  80: linear radiance an opaque, black core shows (energy folded in), >= 0 */
    float emission_falloff;   /*  92: 0..1: 0 even, 1 strongest at the core and none at the shell */
    float noise_offset[3];    /*  96: where the noise is read from, moved by the host (wind, rise, churn) */
    float light_scale;        /* 108: scales the light it scatters, not its emission (0: 1) */
    uint8_t shape;            /* 112: BTBHGPUSceneVolumeShape */
    uint8_t flags;            /* 113: BTBH_GPU_SCENE_VOLUME_* */
    uint16_t reserved16;      /* 114: 0 */
    uint32_t source;          /* 116: phase 3 (a 3D density texture's index); 0 */
    uint32_t reserved[2];     /* 120: 0 */
} BTBHGPUSceneVolume;

/* BTBHGPUSceneVolumeField.flags. */
enum {
    /* Read where the eye's ray meets y = anchor_height, so every sample along a pixel's ray takes one value (fog of war:
       the clear ground on screen is the revealed ground; cliffs and roofs dim alike). Else at the sample's own x, z. */
    BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW = 1u << 0,
    BTBH_GPU_SCENE_VOLUME_FIELD_INVERT = 1u << 1,           /* 1 - texel (a "revealed" texture as it is) */
    BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT = 1u << 2,            /* its emission only: the game's own colour */
    BTBH_GPU_SCENE_VOLUME_FIELD_NO_LOCAL_LIGHTS = 1u << 3   /* the sun, the sky (and RC, phase 2) only */
};

/* A medium the game shapes with a 2D texture over the world. 104 bytes on 64-bit. Zeroed (texture NULL, density 0): no
   field. */
typedef struct BTBHGPUSceneVolumeField {
    /* An RGBA8 texture of this window (btbh_gpu_window_texture_create_rgba8_ex, linear colour space; arrays and
       heightfields refused), borrowed: keep it alive while the setting names it. NULL with a density: 1 everywhere inside
       world_rect (all four 0: everywhere), a mist slab or a blizzard. */
    BTBHGPUTexture *texture;  /*   0 */
    float world_rect[4];      /*   8: min x, min z, max x, max z the texture spans (texel centres inset half a texel);
                                      0 outside it */
    float bottom;             /*  24: world y the medium starts at */
    float top;                /*  28: world y it reaches full density at, > bottom */
    float top_softness;       /*  32: render units above top over which it fades out (0: a hard top) */
    float density;            /*  36: extinction per render unit at a texel of 1, at top, >= 0 */
    /* How the density climbs from bottom to top: density * h^profile_exponent, h = (y - bottom) / (top - bottom);
       0 even through the slab (a real volume, thinning only above top), 1-2 top-heavy (a lid, like v2's sheets), 0..8 */
    float profile_exponent;   /*  40 */
    float albedo[3];          /*  44 */
    float phase_g;            /*  56 */
    float emission[3];        /*  60: an UNLIT field's colour, a lit one's glow */
    float anchor_height;      /*  72: ALONG_VIEW's plane (world y) */
    float noise_offset[3];    /*  76 */
    float noise_strength;     /*  88: 0..1 */
    float noise_frequency;    /*  92: cells per render unit (0: 1) */
    uint8_t channel;          /*  96: 0..3, the texel's r, g, b or a */
    uint8_t flags;            /*  97: BTBH_GPU_SCENE_VOLUME_FIELD_* */
    uint8_t reserved[6];      /*  98: 0 */
} BTBHGPUSceneVolumeField;

/* What the window's scene presents draw as volumes (btbh_gpu_window_scene_set_volumes). 312 bytes on 64-bit. Zeroed:
   QUALITY_OFF. Zero means the default noted for every field below. */
typedef struct BTBHGPUSceneVolumes {
    uint8_t quality;            /*   0: BTBHGPUSceneVolumeQuality */
    uint8_t flags;              /*   1: BTBH_GPU_SCENE_VOLUMES_* */
    uint16_t grid_width;        /*   2: froxels across (16..256; 0: the quality's) */
    uint16_t grid_depth;        /*   4: slices (8..128; 0: the quality's) */
    uint16_t reserved16;        /*   6: 0 */
    float near_distance;        /*   8: view depth the grid starts at (0: the camera's near plane) */
    float far_distance;         /*  12: view depth it ends at, > near (required from LOW up); surfaces past it take the
                                       whole column */
    float slice_curve;          /*  16: 0 linear .. 1 exponential slice spacing */
    float temporal_blend;       /*  20: the new frame's share of the light (0: 0.1; 1: no history) */
    float maximum_opacity;      /*  24: the most any pixel loses to the volumes, 0..1 (0: 1), in-scatter scaled with it */
    float reactive_scale;       /*  28: FSR 3's reactive mask from local volumes' opacity (0: none) */
    float global_albedo[3];     /*  32 */
    float global_density;       /*  44: uniform extinction everywhere in the grid */
    float global_emission[3];   /*  48 */
    float global_phase_g;       /*  60 */
    float height_density;       /*  64: extra extinction at height_base, growing below it */
    float height_base;          /*  68: world y */
    float height_falloff;       /*  72: 1 / render units (> 0 with height_density) */
    float sky_scale;            /*  76: the sky's share (0: 1) */
    float local_light_scale;    /*  80: the lamps', point lights' (and spot's) share (0: 1) */
    float cascade_scale;        /*  84: phase 2: RC's share (0: none); phase 1 validates and ignores it */
    float cascade_height;       /*  88: phase 2: render units over which RC's light fades upward (0: 1) */
    uint32_t volume_count;      /*  92: 0..BTBH_GPU_SCENE_MAX_VOLUMES */
    const BTBHGPUSceneVolume *volumes;                          /*  96: volume_count of them, copied at the call */
    BTBHGPUSceneVolumeField fields[BTBH_GPU_SCENE_VOLUME_FIELD_COUNT]; /* 104, 208 */
} BTBHGPUSceneVolumes;

/* What the last frame's volumes ran (btbh_gpu_window_scene_volume_report). 32 bytes. */
typedef struct BTBHGPUSceneVolumeReport {
    uint8_t quality;             /*  0: what ran: the asked quality, ANALYTIC on a fallback, OFF when none drew */
    uint8_t fallback_reason;     /*  1: BTBH_GPU_SCENE_VOLUME_FALLBACK_* */
    uint16_t grid_width;         /*  2 */
    uint16_t grid_height;        /*  4 */
    uint16_t grid_depth;         /*  6 */
    uint32_t view_count;         /*  8 */
    uint32_t volumes_drawn;      /* 12: local volumes that reached some view's grid */
    uint32_t volumes_culled;     /* 16: outside every grid, density 0, or not drawn at ANALYTIC */
    uint32_t history_reset;      /* 20: 1 when a view started a new history this frame */
    double cpu_encode_milliseconds; /* 24 */
} BTBHGPUSceneVolumeReport;

enum {
    BTBH_GPU_SCENE_VOLUME_FALLBACK_NONE = 0,
    BTBH_GPU_SCENE_VOLUME_FALLBACK_DEVICE = 1,            /* no 3D RGBA16F storage texture: ANALYTIC instead */
    BTBH_GPU_SCENE_VOLUME_FALLBACK_RENDER_TO_TARGET = 2,  /* renders into targets draw no volumes (phase 1) */
    BTBH_GPU_SCENE_VOLUME_FALLBACK_DEBUG_VIEW = 3         /* RC's debug views skip them, as they skip the composite */
};

/* Sets the volumes the window's following scene presents (present_instances, _with_visibility, present_views) and
   prewarms draw. It copies the struct and its volumes at the call; field textures are borrowed by handle. The setting
   stays until the next call; NULL (or QUALITY_OFF) turns volumes off, freeing nothing until the window is destroyed.
   Call it between frames, before btbh_gpu_window_scene_prewarm(_views) for each setting a preset uses. Renders into
   targets ignore it (phase 1). Returns BTBH_GPU_OK, or BTBH_GPU_INVALID_ARGUMENT naming the field or the volume's index
   and changing nothing (below). */
BTBHGPUResult btbh_gpu_window_scene_set_volumes(BTBHGPUWindow *window, const BTBHGPUSceneVolumes *volumes);

/* The last scene present's volumes. NULL window or report: BTBH_GPU_INVALID_ARGUMENT. */
BTBHGPUResult btbh_gpu_window_scene_volume_report(BTBHGPUWindow *window, BTBHGPUSceneVolumeReport *report);

/* BTBHGPUSceneGeometryBatch.flags2, byte 254, bit 1 (bit 0 is KEEP_CASCADES_LOOK): */
    /* A transparent batch takes the volumes in front of it at its own depth (alpha: T * colour + S; additive:
       T * colour). Without it a transparent batch draws over them. Honoured where the batch draws with the lit
       particle shader or the fast unlit shader (phase 1); elsewhere it draws as without it (phase 2 frees a slot in the
       full scene shader). Changes nothing on frames without volumes. Refused on a batch drawn in the opaque pass. */
    BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES = 1u << 1

/* Defined when btbh_gpu_window_scene_set_volumes, btbh_gpu_window_scene_volume_report, their structs and
   BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES exist. */
#define BTBH_GPU_SCENE_HAS_VOLUMES 1
```

**Refusals** (`BTBH_GPU_INVALID_ARGUMENT`, "GPU scene volumes: ..." naming the field, or the volume or field by
index; the window's setting is left as it was):
- **The frame's settings:**
  - `quality` at or past `COUNT`, or a flag bit the renderer doesn't know;
  - a `reserved` field or `source` that isn't 0;
  - from `LOW` up, `far_distance` ≤ `near_distance`;
  - a `grid_width` outside 16-256 or a `grid_depth` outside 8-128 when not 0;
  - `slice_curve`, `temporal_blend` or `maximum_opacity` outside 0..1;
  - `height_falloff` ≤ 0 with `height_density` > 0;
  - a negative density, emission, scale or reactive scale;
  - any value that isn't finite.
- **The volumes:**
  - `volume_count` above 128, or `volumes` NULL with a count;
  - a `shape` at or past `COUNT`;
  - an albedo outside 0..1, `phase_g` outside -0.95..0.95, `edge_softness`, `noise_strength` or `emission_falloff`
    outside 0..1;
  - with density > 0 (or `CLEARS`), half-axes that don't span space.
- **The fields:**
  - a texture that isn't an RGBA8 2D texture of this window (an array, a heightfield, a render target, another window's);
  - a field with a texture or density whose `world_rect` is empty (min ≥ max, unless all four are 0 with a NULL
    texture);
  - `top` ≤ `bottom`, or a `profile_exponent` outside 0..8;
  - `channel` above 3.
- **At the present** (the present fails, naming the path, as for the particle shadow's shaders): a volume shader missing
  beside the post shaders, or (with `IN_VOLUMES` batches) a lit particle or fast unlit shader of an older release that
  doesn't name the volume texture. Metal libraries aren't checked.

**Zero values and opt-in:**
- **No call, or `NULL`, or `QUALITY_OFF`:** no pass, pipeline, texture or buffer is made, and every frame is byte for
  byte as before.
- **The four changed shaders** bind a fallback for their new slot and skip its branch.
- **A batch's `IN_VOLUMES` bit** changes nothing on a frame without volumes.

**The prewarm.**
- `btbh_gpu_window_scene_prewarm` and `_views` read the window's setting. They make the volume pipelines (two compute,
  the apply plain and per view, with and without the reactive target), the grids for its quality and view count, and
  the volumes' buffer.
- Changing `volume_count`, the media or the field textures makes nothing.
- A frame that needs what no prewarm made logs it with `prewarm_covers` 1.

**The cost log.**
- **A new group `volume`:** the froxel and integrate passes after the shadow maps, plus the apply before the transparent
  pass. Both pieces add to it.
- It is printed only on frames that drew volumes, as the view-1 groups are, so every existing line keeps its format.
- Its passes are labelled "BTBH Volume Froxels", "BTBH Volume Integrate" and "BTBH Volume Apply (Views)" for captures.

## Minimal example

```c
#if defined(BTBH_GPU_SCENE_HAS_VOLUMES)
/* Once per setting, before the prewarm; again whenever something moves (a few hundred bytes, copied). */
BTBHGPUSceneVolume blast;
memset(&blast, 0, sizeof(blast));
blast.center[0] = x; blast.center[1] = 0.6f; blast.center[2] = z;
blast.density = 3.0f;
blast.axis_x[0] = 1.2f; blast.axis_y[1] = 1.0f; blast.axis_z[2] = 1.2f;   /* grown by the game over 0.4 s */
blast.albedo[0] = 0.30f; blast.albedo[1] = 0.28f; blast.albedo[2] = 0.26f;
blast.emission[0] = 6.0f; blast.emission[1] = 2.4f; blast.emission[2] = 0.6f;
blast.emission_falloff = 1.0f;
blast.noise_strength = 0.5f;
blast.noise_offset[1] = -rise;                     /* the host's time: the churn rises */
blast.shape = BTBH_GPU_SCENE_VOLUME_GAUSSIAN;      /* plus a point light at its centre, as today */

BTBHGPUSceneVolumes volumes;
memset(&volumes, 0, sizeof(volumes));
volumes.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
volumes.near_distance = 2.0f;
volumes.far_distance = 90.0f;                      /* brackets the ground the camera sees */
volumes.height_density = 0.05f; volumes.height_base = 0.0f; volumes.height_falloff = 1.5f;   /* ground mist */
volumes.global_albedo[0] = volumes.global_albedo[1] = volumes.global_albedo[2] = 0.9f;
/* The fog of war: the game's reveal texture, alpha = fog, one texel a cell, 32 cells of margin. */
volumes.fields[0].texture = reveal;
volumes.fields[0].world_rect[0] = -32.0f; volumes.fields[0].world_rect[1] = -32.0f;
volumes.fields[0].world_rect[2] = map_w + 32.0f; volumes.fields[0].world_rect[3] = map_h + 32.0f;
volumes.fields[0].bottom = -1.0f; volumes.fields[0].top = 4.6f; volumes.fields[0].top_softness = 0.6f;
volumes.fields[0].density = 0.63f;                 /* profile_exponent 0: even through the slab */
volumes.fields[0].emission[0] = 0.02f; volumes.fields[0].emission[1] = 0.025f; volumes.fields[0].emission[2] = 0.04f;
volumes.fields[0].channel = 3;
volumes.fields[0].flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT;
volumes.volumes = &blast;
volumes.volume_count = 1u;
btbh_gpu_window_scene_set_volumes(window, &volumes);
/* lit smoke batches: batch.flags2 |= BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES; then prewarm and present as before */
#endif
```

With an even slab at density 0.63, a near-vertical ray over the street crosses about 4.9 cells of fog (4.6 plus half the
softness). The street keeps `exp(-0.63 · 4.9) ≈ 0.046` of its light, a 5-storey roof (1.75 cells) about 0.14, and a
12-storey tower's roof (4.2) about 0.64. v2's sheets keep 0.045, 0.09 and 0.2 (`v2/crates/v2-render/src/fog.rs:51-56`):
- **The street matches.**
- **The roofs come out lighter,** because a real volume thins with height while the sheets put most of their alpha in
  a 0.8 lid at 4.6. A `profile_exponent` of about 1-2 moves the density up toward that look.
- **Matching the sheets exactly is one tuning pass** (open question v2-1).

## Implementation

### Phase 1: the grid, the analytic tier, transparency (one release)

**Renderer:**
- **The API and its contract test.** Static asserts on the layouts and every refusal above, in
  `Tests/btbh_gpu_scene_order_test.c` and a new `Tests/btbh_gpu_volumes_test.c`.
- **The setter's copy into the window,** taken by the next present. Under RFC 0015's frame thread it is part of what a
  frame copies at its submit.
- **The CPU side per frame and view.** The tier's grid size, the slice depths, and each volume's inverse axes and froxel
  box. The volumes that reach the view go into a storage buffer in the frame's upload.
- **`production_volume.hlsli`:** shapes, noise, fields with their profile and `ALONG_VIEW` read, the height fog and its
  sun-ward closed form, the slice mapping, and the analytic integrals (the height fog's, a slab's chord).
- **`production_volume_light.hlsli`:** the lit particle's light functions, moved, with HG in place of the wrap.
  `production_particle_lit*.frag` include it unchanged in effect.
- **`production_volume_froxel.comp`** at `[numthreads(4, 4, 4)]` and **`production_volume_integrate.comp`** at
  `[numthreads(8, 8, 1)]`, looping over the slices. No wave intrinsics.
- **`production_volume_apply.frag`:** grid or analytic, with the cap and the reactive output. Plain and with
  `production_post_view.vert`.
- **The present's steps.** The volume group after the shadow split. The apply after the SSAO/SSR resolve and the
  distance pass, reading depth as the composite does, with the reactive target written first and the transparent pass
  loading it.
- **The changed shaders.** The lit particle variants (t10, t9 and t5) and `production_model_unlit.frag` (t3) gain:
  - the integrated grid;
  - a uniform block of their own: the grid's mapping, alpha or additive, and at `ANALYTIC` the media's closed-form
    parameters;
  - the `IN_VOLUMES` branch.
- **Views:** a grid and history per view, and the apply per view clipped.
- **The prewarm, the lazy creation log, the cost log's `volume` group and the report.**
- **The fallback:** `SDL_GPUTextureSupportsFormat(R16G16B16A16_FLOAT, 3D, SAMPLER | COMPUTE_STORAGE_WRITE)` false runs
  `ANALYTIC` and says so.
- **The CMake shader list:** the three new shaders (`production_volume_froxel.comp`, `production_volume_integrate.comp`,
  `production_volume_apply.frag`). The two includes are read by them.

**Estimate:** 9-13 days, measurements and identity runs included. v2's adoption: 2-3 days (the fog of war's field,
presets, prewarm). CHIMERA's: 2-3 days, after moving its pin from 0.14.2.

### Phase 2: shared shadows, the remaining lights, the last slot

- **`SUN_SHADOW` volumes draw into the particle transmittance map.** A quad over each volume's sun-space footprint carries
  its optical depth along the sun ray: closed-form for `GAUSSIAN` (VGP's line integral), the chord times the edge falloff
  for `ELLIPSOID` and `BOX`.
  - With `particle_shadow` set, volumes then self-shadow (the grid reads the map), shadow lit particles, and with readers
    2 shadow the street.
  - The map is drawn on frames with a casting volume even without a flagged batch.
  - This is Smolder's shared light-space transmittance on the renderer's existing slab model. Moment maps (4 x 16-bit,
    as Smolder) only if the slab shows its limits.
- **The rest of the lights.** RC in-scatter (`cascade_scale`, `cascade_height`), the fill, and the spot or omni light
  with its map.
- **A free slot in the full scene shader,** for `IN_VOLUMES` on `SOFT_PARTICLE` and refraction (RFC 0013's options: the
  sun map's comparison binding on `GatherCmp`, or the world detail's three maps as one array).
- **Fields that follow the ground:** an optional heightfield (RFC 0012's `BTBHGPUSceneHeightLift` heightfield) as
  `ALONG_VIEW`'s surface, for v2's Height terrain hills. Built in 0.29.0 for CHIMERA: "Phase 2: the heightfield
  anchor" below.
- **Grids fitted to each view's half.** The apply folded into the SSAO resolve where that runs, if 4K's numbers ask for
  it.
- **If asked:**
  - a stencil exemption (pixels with given stencil bits take a share of the volumes) for enemy salience;
  - volumes in renders into targets.
- **Estimate:** 6-9 days.

### Phase 3: hero volumes (Smolder's core), at High

- **What it draws:** volumes flagged `HERO`, raymarched per pixel at the render size at `HIGH`. Below `HIGH` they stay in
  the grid. Procedural (the same shapes with stronger noise and domain warping) first.
- **Optional density sources:** small dense 3D textures, through a new 3D texture call, as flipbook frames (`source`).
- **Per-tile segments.** Each 8x8 tile gathers up to four hero bounds in `groupshared` and sorts them there. The step
  follows the source's voxel size or the shape's.
- **Lighting rate.** Lighting at full rate, dropping to 2x2 then 4x4 shared samples in a tile once the tile's
  transmittance falls below a threshold (Smolder's 50 % saving).
- **Lighting:** the same lights, with phase 2's transmittance map as their shadow.
- **Noise and temporal:** per-pixel blue-noise start offsets only under FSR 3, and no temporal filter of their own.
- **Compositing:** Smolder's single integration depth, inside the grid. The grid's fog up to that depth comes out of the
  background and goes back over the hero's light.
- **Estimate:** 10-15 days, after phase 1's 4K numbers.

### Phase 4, only if a game asks

- Smolder's sparse 4³-brick flipbooks from OpenVDB, with a packer under `tools/`;
- moment shadow maps for the lamps and point lights;
- injecting lit particles into the grid.

## Platforms and testing

- **Windows, Vulkan (RTX 3070 Ti), on every phase:**
  - **Identity without volumes:** `check.ps1`, and the four modes (plain, shared meshes, no runs, runs verified), 421
    images a mode, 0 px different against 0.16.1. Also through `present_views` with one view.
  - **This proves the four changed shaders** draw as before with the new slot's fallback.
- **A new readback smoke** (`Tests/btbh_gpu_volumes_smoke.c`). Its scenes:
  - a height-fog bank at dusk with a row of lamps (halos), and a sun shaft through a gap (the shadow map);
  - an `ALONG_VIEW` field revealing a disc, compared per pixel at `ANALYTIC` with a C copy of the closed form (as
    `btbh_gpu_particle.h` copies the lit particle's), and at `LOW` within a tolerance;
  - an emissive Gaussian with a point light, and a `CLEARS` volume in a fog;
  - lit particles with and without `IN_VOLUMES` in front of, inside and behind a volume;
  - two views split.
- **Checks in the smoke:**
  - temporal stability: a still camera for 60 frames, frame-to-frame RMS under a threshold after 10, and a growing volume
    leaving no trail;
  - the reactive mask under FSR 3;
  - the prewarm leaving the lazy creation log empty after frame 1 for each tier;
  - the cost log's `volume` group.
- **Contract test:** layouts and refusals.
- **macOS, Metal:**
  - the smoke on Apple silicon (compute with 3D storage, a comparison sampler in compute);
  - Be The Bullet Hell v1's references unchanged (it sets nothing).
- **Linux, Vulkan (Deck):** when v2 first runs there. v2's Deck-preset measurement on the device itself (open question
  v2-3).
- **The games:**
  - v2: before and after its fog of war (salience numbers, the readability pass), the Deck preset and 4K High under
    the perf lock, and its golden hashes with volumes off.
  - CHIMERA: before and after its fog of war and abyss, at its presets and at strategic zoom.

## Cost

| Item | Off | On |
| --- | --- | --- |
| GPU | Nothing | Per tier, above: ≤ 0.10 ms at the Deck preset, ≤ 0.25 at Medium, ≤ 0.6 at 4K High (estimates to measure) |
| CPU per frame | Nothing (the setting's test) | Under 0.02 ms: per view, each volume's box (128 at most), the buffer's upload (16 KiB at most) |
| CPU per call | – | The copy: 312 bytes + 128 per volume |
| Memory | Nothing | Per view 2 / 6.5 / 24 MiB (LOW / MEDIUM / HIGH), the 16 KiB buffer; ANALYTIC none |
| Shaders | The four changed files: one uniform test, a fallback binding | One 3D fetch per opaque pixel (the apply), per `IN_VOLUMES` fragment |
| Pipelines | None | 2 compute and 2-4 graphics, all made by the prewarm |

## Risks

- **Froxel halos.** A thin silhouette in front of a dense volume takes a froxel's blur (15 px at the Deck preset, 24 at
  4K). Softened by the jitter. This is the price of the base layer, and hero volumes in phase 3 are the answer up close.
- **Ghosting.** The grid's light history plus FSR 3's at 4K. Mitigations:
  - fresh density and emission every frame;
  - history dropped on change;
  - local volumes in the reactive mask;
  - `temporal_blend` and `NO_TEMPORAL` as escape hatches.
- **Banding in thin height fog** across 32 slices at `LOW`. Mitigated by `slice_curve`, `near` and `far` bracketing the
  ground, and the jitter.
  - **Since 0.51.0** `BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS` (CHIMERA's mist over water, a sheet about a slice thick): the
    froxel pass takes the height fog and the local volumes as averages over the slice and writes the shares gathered by
    the slice's quarters into the visibility texture's free channels (g, b, a; the global-cap variant a alone, the share
    by the half), and the apply pass reads where in its slice's media a pixel lies instead of where in its depth. A
    sheet of 0.3 to 2 slices at 40 places among them: its optical depth ahead of a point is off by up to 344 % of the
    whole without the bit, 9 % with it (20 % for a Gaussian, 25 to 32 % with the one share). The fields and the clearings
    are still taken at the slice's middle, and the `IN_VOLUMES` variants don't read the shares.
- **The fog of war's anchor plane on hills.** `ALONG_VIEW` reads at one height, so on v2's Height terrain the ground and
  the plane part by the hill's height. Phase 2's heightfield anchor fixes it. Flat stages are exact.
  - **CHIMERA on v0.21.1** (2026-11-29, measured on its shots; its field read on the one plane y = 0.35): the sight
    edge moves toward the camera by about 4.0 m on its terrain level 2 and 0.15 m on level 0. It remaps the field
    texture per ground height on the CPU meanwhile; a heightfield anchor here would remove that. Done in 0.29.0
    ("Phase 2: the heightfield anchor").
- **The sun map covers only what v2 fits it to.** A volume outside the map is taken as lit, and a tall column may leave
  its depth range (clamped).
- **The four changed shaders.** Their SPIR-V changes, and the identity runs must prove their pictures don't.
- **4K apply bandwidth.** About 0.2-0.3 ms at 8.3 Mpx. The folding into the SSAO resolve is held back for that.
- **Metal.** Compute on 3D storage textures and comparison sampling in compute are new for this renderer there.
- **The real device.** The budgets are this PC's. The Steam Machine's numbers aren't known until v2 runs on it.
- **Readability.**
  - Lit fog can lower enemy salience. The game keeps every density, plus `maximum_opacity` and `light_scale`.
  - Night lamps lighting an unrevealed fog of war would show the city's lights. Both games choose `UNLIT` or
    `NO_LOCAL_LIGHTS` there.
  - CHIMERA must keep passing no light of a unit its player can't see.
- **Determinism.** The renderer feeds nothing back. The noise is a pure function of position and the host's offset;
  only the light's history depends on the frame sequence (`NO_TEMPORAL` for exact captures).

## Compatibility

- **Versioning:** minor, additive, opt-in. New functions, structs, enums, a macro and one free bit of `flags2`. No struct
  grows.
- **Be The Bullet Hell (v1, Swift):** nothing. The Swift layer doesn't expose volumes (it can later).
- **Tyrian3D:** nothing. It rebuilds the shaders.
- **CHIMERA:** nothing until it adopts. Adopting means moving `renderer.pin` from 0.14.2 to the release, adding the three
  new shader names to its list of 14, and setting the fields.
- **v2:** nothing until it adopts. Its shader list is read from `CMakeLists.txt`.

## Alternatives

In short; the table under "Techniques considered" gives the reasons.

- **VGP as the base:** needs hardware ray tracing and offline lighting.
- **Smolder's per-pixel march alone:** cost at 4K native, and noise at the Deck preset without a temporal AA.
- **The analytic height fog alone (RFC 0002 A):** unlit, no local volumes. It stays as the `ANALYTIC` tier.
- **A 3D fog-of-war texture:** both games' vision is 2D.
- **Putting volumes in `BTBHGPUScenePost`:** no room left without growing it. A setter keeps the existing structs and
  frames untouched, and suits the frame thread's copy at the call.
- **New present functions with a volumes argument:** five variants to double.

## Open questions for v2

Each has a recommended answer; v2's session answers through the coordinator.

1. **Fog of war.**
   - Should field 0 replace the five sheets? It would be `ALONG_VIEW` at street level, reading the reveal texture's
     alpha, with bottom -1, top 4.6 cells, softness about 0.6 and density about 0.63.
   - An even slab, which fogs the towers' tops less than today, or a lid with `profile_exponent` 1-2, like the sheets?
   - Unlit with today's `FogLook` colour, or lit?
   - **Recommended:** replace the sheets. Start `UNLIT` with today's colour, and a `profile_exponent` tuned so that the
     street, roof and tower values match the sheets (0.045, 0.09, 0.2) and the salience numbers (`fog.rs:26-35`) carry
     over. Then try the even slab, and lit with `NO_LOCAL_LIGHTS` at night, in a play-test.
2. **The khamsin.**
   - Dust in the fog of war's own field (dust-coloured, lit, wind-driven noise, the game closing it behind the kaiju), or
     a second field?
   - **Recommended:** Egypt's field 0 turns dust-coloured and lit with drifting noise. A second, non-`ALONG_VIEW` field
     only if the owner wants dust in revealed ground too.
3. **Tiers per preset, and the device.**
   - **Recommended:** High = `HIGH`, Medium = `MEDIUM`, Low and the Deck preset = `LOW`, with `ANALYTIC` as the fallback.
     Never `OFF` in a run, since the fog of war is always on.
   - Hold the Deck preset to ≤ 0.10 ms on this PC.
   - Can v2 measure the Deck preset on the Steam Machine (or a Steam Deck) once phase 1 lands? The budgets above can't be
     trusted on the device until it does.
4. **Effects over or in the volumes.**
   - **Recommended:**
     - shots, telegraphs, discs and pickups stay over (unflagged), as today's layering;
     - the lit smoke and the flamethrower and plasma puffs take `IN_VOLUMES`;
     - the soft-particle effects, under the full scene shader, wait for phase 2.
5. **The Gas Leak.**
   - **Recommended:**
     - **The gas:** field 1 from a channel of the same RGBA8 texture, set per street cell by the game, green-tinted,
       bottom 0, top about 0.5 cells, with a little emission at night;
     - **The chain explosion:** emissive Gaussian volumes plus point lights, the game clearing the cells it burns.
6. **Weapons and hazards.** The plan is:
   - flamethrower, plasma and breath as chains of 4-8 emissive ellipsoids along the stream;
   - explosions as an emissive Gaussian with `emission_falloff` 1 and a point light, grown over 0.3-0.5 s;
   - steam vents and collapse dust as noisy ellipsoids;
   - fire and wreck smoke as lit particles with `IN_VOLUMES`, or volumes where they read better.

   Is 128 volumes a frame enough at v2's peak (a late run, Air Raid)? **Recommended:** keep 128, and v2 counts its peak.
7. **Biome atmosphere.** The renderer ships no presets.
   - **Recommended,** for v2 to set per biome and time of day:
     - jungle morning mist: height fog plus a uniform mist field (NULL texture, slab 0-0.8 cells, noise);
     - monsoon haze: the global density, lit;
     - desert dust storm: a world field with noise;
     - blizzard: a uniform field with fast noise plus the global density;
     - night fog: height fog lit by the 40 lamps.
8. **Salience.**
   - Is per-source density plus `maximum_opacity` and `light_scale` enough?
   - **Recommended:** yes for phase 1. Measure with the readability pass, and ask for phase 2's stencil exemption (enemy
     bodies taking a share of the volumes) only if the numbers drop.
9. **Split screen.**
   - Each view gets its own grid, about +0.02 ms at the Deck preset. RC is off in split frames, as today.
   - **Recommended:** accept.
10. **FSR 3 at 4K.**
    - **Recommended:** `reactive_scale` 0.3 from local volumes only, `temporal_blend` 0.1. Tune in the play-test.
11. **The distance haze.**
    - **Recommended:** where volumes run, turn the composite's distance fog off and use `global_density` (lit by sun and
      sky) instead, which avoids its misordering over near volumes.
12. **Hero volumes (phase 3)** for the breath and close explosions at High.
    - **Recommended:** decide after phase 1's 4K numbers.
13. **Renders into targets** (the V1 cards' pictures).
    - **Recommended:** no volumes there.

## Decisions (v2, 2026-11-28)

v2 took the recommendation on all 13 questions:

1. **Fog of war:** one renderer field replaces the five sheets, unlit with today's colour, the profile matched to 0.045
   / 0.09 / 0.2. v2 re-measures salience before it switches over, and tries a lit night version in a play-test.
2. **Khamsin:** Egypt's fog field turns dust-coloured and lit, with wind noise. No second field for now.
3. **Tiers:** High = HIGH, Medium = MEDIUM, Low and Deck = LOW, never off in a run. There is no Steam Deck to measure
   on: v2 deploys a bench build to the Steam Machine once phase 1 lands and the owner starts it, so the device number is
   the Machine at the Deck preset (and at its own), not a real Deck.
4. **Over or in:** shots, telegraphs, discs and pickups draw over the volumes; lit smoke and flamethrower and plasma
   puffs opt in; soft particles wait for phase 2.
5. **Gas Leak:** a second channel of the same texture. Until then v2's stopgap is a soft low haze of smoke sprites.
6. **128 volumes a frame.** v2 ranks its sources (nearest the kaiju, largest and newest first) and culls past 128
   itself, and counts its peak in a late stage-5 fight with a heavy build.
7. **Biome atmosphere** is v2's, per biome and time of day; the renderer ships no presets. v2's biomes (jungle and mud,
   desert, ice, monsoon flood) move their mist, haze, storms and blizzard onto volumes when phase 1 lands.
8. **Salience:** per-source density, an opacity cap and a light scale for phase 1; a stencil exemption for enemy bodies
   only if salience drops.
9. **Split screen:** a grid per view, no radiance cascades in split frames.
10. **FSR 3:** reactive scale 0.3 from local volumes, history blend 0.1, tuned in the play-test.
11. **Distance haze:** the composite's distance fog is off where volumes run, the lit global fog instead; v2 checks the
    far city's haze still reads the same in captures.
12. **Hero volumes:** decided after phase 1's 4K numbers.
13. **No volumes in renders into targets.**

Order (v2): HDR output (0.17.0), the distortion pass (RFC 0018), then this RFC's phase 1.

## Open questions for CHIMERA

Each has a recommended answer; CHIMERA's session answers through the coordinator.

1. **Fog of war in the renderer.**
   - The plan is two fields from one RGBA8 texture CHIMERA writes at 10 Hz with its eased values, 1 m texels:
     - "never seen" in one channel: near-black teal, 0.8, drifting noise;
     - "seen, not in sight" in another: dusk, 0.48.
   - Both `ALONG_VIEW`, `UNLIT`, with a slab from the abyss floor (about -20 m) to above the highest level.
   - The 500 m frame round the map: a world rect with margin texels at "never seen", or keep the frame mesh.
   - **Recommended:** yes. It replaces the CPU sheet and its 30 Hz upload (about 0.12 ms GPU). Every line of sight then
     dims alike by construction, as the lid does, and FSR 3 sees the ground's motion under the fog.
2. **Effects and lights in the fog.**
   - Should the renderer dim them?
   - **Recommended:** no. Keep `Fog::clear` and the "only what the player sees" rule game-side, since vision is
     simulation state. Effects stay unflagged.
3. **Height fog.**
   - The global medium's height fog (`height_density`, `height_base`, `height_falloff`, per-biome colour), in place of
     RFC 0002 part A, at every preset (`ANALYTIC` included).
   - Drop the three abyss sheets.
   - Canal mist as a few box volumes.
   - **Recommended:** yes. Mark RFC 0002 A superseded and keep its part B (water).
4. **Local volumes.**
   - Wanted: the *Shroud* (an 8 m dark ellipsoid, albedo about 0.05, high density, 5 s), the Wandering Storm (9 m,
     moving), lava steam, waterfall mist with sun shafts, the Ichor Font's steam, and Fog Banks and Smoke Spite once
     built. Combat smoke stays sprites.
   - **Recommended:** yes. Expect under 20 a view.
5. **Presets.**
   - **Recommended:** Low and Medium = `LOW`, High = `MEDIUM`, Ultra = `HIGH`.
     - Once the fog of war is the renderer's, quality is never `OFF` in a match. `ANALYTIC` is the floor, on a device
       without 3D storage: fog of war and height fog, but no local volumes, so the *Shroud* wouldn't show. That is why
       Low takes `LOW`, at ≤ 0.10 ms.
     - The "Atmosphere" toggle then zeroes the lit media and noise the game sets, not the quality.
   - At strategic zoom `far_distance` follows the zoom, and the cost doesn't grow (the grid is fixed).
6. **Sight-blocking clouds** (fog tides, Fog Banks, Smoke Spite).
   - **Recommended:** the simulation decides and the renderer only draws them. A spectator's switch of team means the game
     rewrites the field.
7. **Light regions (RFC 0003).**
   - **Recommended:** volumes take the frame's one lighting. A per-region tint of the volumes waits for RFC 0003.
8. **Lamps.**
   - Volumes take `lamp_*` and the point lights, so CHIMERA's night structure lights should move to `lamp_*` (as the RFC
     index's note and `CONSUMERS.md` already ask) to light the fog.
   - **Recommended:** move them. The fog of war's fields stay `UNLIT` (question 1), so no light shows through them.
9. **Adopting.**
   - It means a pin past 0.16.1 and three more shader names in its list.
   - **Recommended:** adopt with phase 1's release, at the fog of war and the abyss first.

## Decisions (CHIMERA, 2026-11-28)

CHIMERA's session agreed technically to 1-4 and 6-8; the look (1, 3, 5) and the pin bump (9) are its author's call,
asked by its session.

1. **Fog of war in the renderer: yes, with constraints** (from `crates/chimera-render/src/fog.rs`):
   - The values stay: seen `[0.012, 0.022, 0.045]` at 0.48, never seen `[0.014, 0.017, 0.028]` at 0.8, unlit.
   - CHIMERA eases per cell on the CPU (fast into sight, slow out of it) and writes at 10 Hz. **Phase 1 keeps the
     field's last two writes and blends them by a factor the game passes each frame**, so edges don't step; without
     it CHIMERA keeps writing at 30 Hz.
   - Every line of sight crosses the field once, so cliff faces and rim props dim alike (today's slope 0.55 and
     `DEPTH_ALWAYS`); the along-ray read gives it.
   - The 500 m frame round the map stays a mesh with its depth test (the outskirts' land, stacks and walls draw over
     it); margin texels only if they keep that.
2. **The game keeps vision** (`Fog::clear`, "only what the player sees"): it is lockstep simulation state.
3. **Height fog replaces the three abyss sheets and canal mist becomes box volumes**, RFC 0002 part A superseded and
   part B kept, technically agreed; CHIMERA's author decides from before/after shots of the abyss and canals.
4. **The local volumes' list is agreed;** combat smoke stays sprites; under 20 a view is plausible.
5. **Presets:** the author's call. The mapping (Low and Medium = LOW, High = MEDIUM, Ultra = HIGH, never off in a match;
   the Atmosphere toggle zeroes the lit fog and noise) is fine from the session's side.
6. **The simulation decides sight blocking;** the renderer only draws, and a spectate switch rewrites the field.
7. **One lighting a frame** until RFC 0003.
8. **Lamps: nothing to move.** CHIMERA's map lanterns and its structures' night lights already go through `lamp_*`
   (`crates/chimera-render/src/lanterns.rs`, `scene.rs`'s lamps, `LAMP_CORE` 2.5), so they light the fog as they are.
9. **Adopting:** the author decides the bump past 0.14.2 (which also brings HDR output and the distortion pass) and
   wants screenshots of contrast and the night look before and after. CHIMERA would adopt in one step after phase 1:
   the fog of war and the abyss first, plus the three shader names.

## Phase 1 as built (feature/0.19.0-volumetrics)

Where the implementation departs from the text above, and why.

1. **`IN_VOLUMES` is built as shader variants; no existing shader changes.** A transparent batch with
   `BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES` that the lit particle or the fast unlit shader draws takes, on a frame with
   volumes, the shader's `_volumes` variant: `production_particle_lit_volumes.frag`, `_2d_shadows_volumes`,
   `_unshadowed_volumes` and `production_model_unlit_volumes.frag`, their sources with `BTBH_IN_VOLUMES 1` (the sources
   gain preprocessor blocks only; the four files compile to the bytes they had) and `production_volume_in.hlsli`. The
   variants read the view's integrated grid at the fragment's own depth (pixel uv, view depth) with the apply's lookup,
   or at `ANALYTIC` the media in closed form (`production_volume_analytic.hlsli`, shared with the analytic pass), and
   write straight alpha `colour * T + S`, premultiplied `colour * T + alpha * S`, additive `colour * T`, multiplied
   `lerp(1, colour, T)` (the exact `c * dst + S (1 - c)` isn't a multiply; this fades a filter into the fog in front of
   it, where drawing it as before darkened the fog's light by `c`). The lit particle takes the media before its fog.
   Their textures follow each shader's own (the grid and the four field textures) and their block takes fragment slot
   2 (`BTBHVolumeInUniforms`, 528 bytes, the view's, its blend set per batch). After either push the transparent pass
   drops its cache of the world-detail table it last pushed into slot 2 (the review's high finding: a table batch after
   an `IN_VOLUMES` puff read the puff's block as its entries). On a frame without volumes the bit changes nothing, to
   the byte (the batch draws with the plain shader); an opaque-pass batch with the bit is refused; it is silently
   ignored on a soft particle, a batch the full scene shader draws, and an unlit batch under the radiance cascades
   unless the fast unlit shader draws it (`ADDITIVE_CASCADES_KEEP_HBAO`'s transparent part, without
   `KEEP_CASCADES_LOOK`). The variants draw on pipelines of their own (`BTBHGPUSceneVolumePipelines`, made lazily or by
   the prewarm for a batch with the bit while volumes are set). `production_volume_light.hlsli` wasn't needed: the
   variants keep the lit particle's own light code.
2. **`ANALYTIC` has its own pass before the transparent pass, as the RFC has it.** Shots, telegraphs, discs and pickups
   stay over the volumes at every tier (v2's decision 4, binding). A fold into the HDR composite was built and measured
   (`85585022`: 0.151 ms against the pass's 0.199 at 1440p with bloom on, nothing saved with the composite otherwise
   off) and removed (`6c4328bf`), on the review's findings: it laid the media over every transparent batch, the
   made-up colour of an `IN_VOLUMES` batch divided by the transmittance behind it (unbounded behind opaque fog of war:
   gone, or past RGBA16F to infinity and NaN in bloom, FSR 3 and the history), and bloom read the scene before it, so an
   emissive behind opaque fog of war bloomed through. Flags bit 2 is refused again; the composite's source is 0.18.0's,
   to the byte.
3. **The setter takes a report:** `btbh_gpu_window_scene_set_volumes(window, volumes, report)`, as the cover's and the
   distortion's setters do; the report's message names the refused field. `report` may be NULL.
4. **CHIMERA's two-write blend** (its decision 1): `BTBHGPUSceneVolumeField` gained `previous_texture` (offset 8) and
   `write_blend` (104), so the field is 112 bytes (was 104) and `BTBHGPUSceneVolumes` 328 (was 312), fields at 104 and
   216. The field is read as `lerp(previous_texture, texture, write_blend)`, both bilinear, before INVERT. A
   `previous_texture` must be of `texture`'s size and needs a `texture`; `write_blend` is 0..1. Destroying
   `previous_texture` clears it alone (the field reads `texture`); destroying `texture` drops the field.
5. **Only the sun's visibility is kept over frames.** The first build blended the froxels' whole light with the last
   frame's, which trailed moving volumes (their light reprojected from where they were) and lagged a lamp that
   switched. Now each froxel's extinction, emission and its light from the sky, lamps and point lights are the frame's
   own; the sun map's share is read at a point jittered within the froxel (Halton 2, 3, 5 over 64 frames) and blended
   with the last frame's at the reprojected point (`temporal_blend`, RGBA8 ping-pong per view). Lighting is computed at
   the froxel's centre. The kept value is dithered by half an 8-bit level (a hash of the froxel and the frame), so that
   a small `temporal_blend` reaches its value on average instead of stalling about 0.02 short (the review's; cheaper
   than a 16-bit format, which would also have to join the device check). A history is kept while near, far and the
   curve's constant stay within a relative thousandth (a near plane taken from the camera, `near_distance` 0, drifts in
   its last bits as the camera moves: the first build reset the history on most moving frames there).
6. **The Gaussian is continuous at its shell:** `(exp(-4.5 r^2) - exp(-4.5)) / (1 - exp(-4.5))`, 1 at the centre and 0
   at r = 1. The truncated `exp(-4.5 r^2)` stepped by 0.011 at the shell, which the grid and the CPU reference disagreed
   on at the froxels it crossed.
7. **A column's ray starts at the camera:** the camera is the inverse view-projection's third column, the direction the
   unit way to the column's point on the far plane, the depth step its view depth per unit. The first build took two
   points by the near plane (ndc depth 0 and 0.5) and extrapolated them to `far_distance`, which put far froxels
   centimetres off with the camera hundreds of units out (the native test: 11.7 mm at 90 deep with the camera 500 out,
   now 3.7 mm, the float matrix's own rounding).
8. **Nine shaders, not three:** `production_volume_froxel.comp`, `production_volume_integrate.comp`,
   `production_volume_apply.frag`, `production_volume_apply_reactive.frag` (FSR 3's mask as a second target),
   `production_volume_analytic.frag` and the four `IN_VOLUMES` variants. Three includes: `production_volume.hlsli`,
   `production_volume_analytic.hlsli`, `production_volume_in.hlsli`. 105 shaders are built; the 96 before compile to
   the same SPIR-V.
9. **Memory is 36 bytes a froxel a view:** scatter and emission RGBA16F (written by the froxel pass), two RGBA8
   visibility textures (the ping-pong), integrated RGBA16F and the local volumes' transmittance in RGBA8 (RGBA8 for
   the storage format's support). `LOW` 64 x 36 x 32: 2.5 MiB; `MEDIUM` 96 x 54 x 48: 8.5 MiB; `HIGH` 160 x 90 x 64:
   31.6 MiB; a second view doubles it. The records' buffer and its transfer buffer are 32 KiB each (256 records: 128 a
   view). (Since 0.19.1 these figures hold: until then the grids were written with `cycle` true and SDL kept a copy of
   each written texture per frame in flight, item 17; the records go up through four transfer buffers, 128 KiB.)
10. **Fallback reasons:** NONE 0, DEVICE 1, DEBUG_VIEW 2, ORTHOGRAPHIC 3 (a view that isn't perspective draws none:
    the slices need a view depth). There is no RENDER_TO_TARGET reason: renders into targets never draw volumes and
    don't touch the window's report or the grids' history.
11. **The device check** asks for both 3D RGBA16F and 3D RGBA8 with sampler and compute storage write;
    `BTBH_DEBUG_VOLUMES_NO_STORAGE=1` forces the ANALYTIC fallback for the tests.
12. **Each pixel takes one view's apply.** The apply (and the analytic pass) blends in place, so the views' widened
    clip planes (a quarter pixel each way, so that no pixel is drawn by neither) fogged the pixels by an angled split
    line twice (the review's). The pass now discards a pixel another view owns: with two views the pixel is the view's
    whose half's plane gives it the larger signed distance, the first view's on a tie (`btbh_volume_owner_keeps`). Both
    draws evaluate the same two sums from both planes in view order, so exactly one keeps each pixel whatever the pair,
    the second's plane exactly the first's negation or not (the second review's: the first fix relied on exact
    negation, which the API only asks for). One view keeps its own half; the widened hardware clip only bounds the
    triangle. Otherwise the apply doesn't discard: where T is about 1 and S about 0 the blend changes nothing.
13. **The cost log:** the grids' piece follows the shadow split; the apply is its own piece after the distance pass
    (which stays in `transparent_ms`), so `volume_ms` is two pieces (one with the analytic pass) and carries their
    submit floors.
14. **Contract tests** are in `Tests/btbh_gpu_volumes_test.c` (layouts, 62 refusals, the CPU reference
    `src/gpu/btbh_gpu_volumes.h`), not in `btbh_gpu_scene_order_test.c`.

**Measured cost** (this PC, RTX 3070 Ti, the cost log under the perf lock, 13:39-13:41 and 13:47 for MEDIUM at 1440p
again, on `85585022`; `Tests/btbh_gpu_volumes_bench.c`: a 48 x 48 city, the sun with its map, 40 lamps, 32 point
lights, global and height fog, an along-view fog of war over most of the city, a mist slab and 24 noisy local volumes;
`volume_ms` less its pieces' submit floor (0.054-0.061 ms each); medians with the 10th-90th percentiles; 24 rounds of 8
frames a configuration; `6c4328bf` changed no pass's work on the GPU beyond the IN_VOLUMES variants and the apply's
owner test (one more comparison a pixel with two views), so these stand):

| Tier, setting | One view | Split | Target, one view | Frame, one view, off |
| --- | --- | --- | --- | --- |
| `ANALYTIC`, 2560 x 1440, its own pass, bloom on | 0.199 ms (0.190-0.212) | 0.192 | ≤ 0.03 | 5.60 ms |
| `LOW`, the Deck preset (960 x 600 to 1280 x 800, FSR 1) | **0.069** (0.057-0.091) | 0.124 | ≤ 0.10 | 2.51 |
| `MEDIUM`, 1920 x 1080 | **0.169** (0.156-0.210) | 0.294 | ≤ 0.25 | 4.11 |
| `MEDIUM`, 2560 x 1440 | **0.198** (0.182-0.280) | 0.333 | ≤ 0.25 | 5.38 |
| `HIGH`, v2's 4K High (2560 x 1440 to 3840 x 2160, FSR 3) | **0.468** (0.450-0.548) | 0.844 | ≤ 0.6 | 8.56 |
| `HIGH`, 3840 x 2160 native, FSR 3 | **0.573** (0.551-0.639) | 0.931 | ≤ 0.6 | 14.33 |

- **The grid's tiers meet their one-view targets** (the first build's figures were within 0.02 ms of these: 0.079,
  0.167, 0.216, 0.496, 0.586). MEDIUM at 1440p's 90th percentile (0.28) is another process on the GPU during both runs
  (the GPU was 37 % busy when the lock was taken). A split frame draws two grids: 1.6 to 1.8 times one view.
- **`ANALYTIC` doesn't reach 0.03:** 0.2 ms at 1440p. Its own pass reads and blends the RGBA16F scene colour (about
  0.05 ms) and evaluates the closed-form media per pixel (about 0.05 ms for the fog of war's noise, 0.09 for the two
  segments' integrals, the field's texels and three phases; measured with the fold, item 2). If v2 or CHIMERA need it
  cheaper, phase 2's path is a quarter-size media pass upsampled by depth (or a baked field and noise).
- Whole frames agree (on less off, one view): 0.181 (ANALYTIC), 0.073 (LOW), 0.161 (MEDIUM 1080p), 0.468 and 0.477
  (HIGH).

After v2's tests of 0.19.0 (0.19.1, `feature/0.19.1-empty-volumes`):

15. **An empty frame runs no volume pass.** v2 keeps its volumes on for a whole run, so a stage without fog paid the
    grid every frame: on its stage-3 fight with an empty setting, the `volume` group took 0.133 ms at the Deck preset,
    0.261 at 4K High and 0.212 at 4K at `MEDIUM`.
    - **What empty means:** at the quality the frame runs (`ANALYTIC` on the device fallback), the setting has no
      `global_density`, no `height_density`, no field with a `density` and no local volume with a `density`, not
      `CLEARS`, that reaches a view's grid. A field counts with a texture or without one (a slab); at `ANALYTIC` only an
      `ALONG_VIEW` field counts and no local volume does, the tier drawing neither of the others. Every medium emits
      density times its emission, so emission alone shows nothing; a clearing only thins the global medium and the
      fields. A field's texture isn't read to decide, nor its rectangle placed: a field with a density counts. The CPU
      reference is `btbh_volume_media_show` and `btbh_volume_shows` (`btbh_gpu_volumes.h`). The present asks before the
      grids: a setting with no density anywhere isn't even packed, and otherwise the pack's culling decides (the records
      of local volumes that show, over the views that draw).
    - **What the frame does:** it turns the frame's volumes off, as a frame whose views draw none already did. No
      froxel, integrate, apply (or reactive apply) or analytic pass runs, the cost log has no `volume` group, the
      transparent pass clears FSR 3's reactive mask, and `IN_VOLUMES` batches draw with their plain pipelines. The frame
      is the frame without volumes to the byte: the smoke checks `LOW`, `MEDIUM`, `HIGH` and `ANALYTIC`, one view,
      split, and every kind of `IN_VOLUMES` quad. Without the skip the opaque picture was already the same (T is 1 and S
      0 exactly), but the `IN_VOLUMES` quads were not: 10 of the smoke's pixels differed.
    - **No new pipeline:** the plain pipeline is the batch's own, made by every frame with volumes and by the prewarm,
      so frames that switch between empty and drawn make nothing, and no shader changes. An empty frame still runs the
      ensures as a drawn one does, so its grids, pipelines and buffers are made once and kept through an empty stretch,
      and a prewarm with an empty setting covers the frames that draw at its quality and grid.
    - **History:** first built to drop every view's history on an empty frame, as after a frame without volumes; the
      review's finding 1 made it keep it (item 18).
    - **The report:** `BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY` (4) in `fallback_reason`, quality `OFF`, no grid or view,
      every volume in `volumes_culled`, and `cpu_encode_milliseconds` what deciding took. The struct is still 32 bytes;
      `BTBH_GPU_SCENE_HAS_VOLUME_FALLBACK_EMPTY` names the value. `EMPTY` takes the place of `DEVICE`, and of
      `ORTHOGRAPHIC` when nothing could show at all.
    - **The whole frame decides:** a split with something to draw in one view draws both views' grids.
    - **Measured** (the volumes bench's new `BTBH_VOLUMES_BENCH_SET=empty`, this PC's RTX 3070 Ti, under the perf lock,
      24 rounds of 8 frames, the paired on-off medians with the 10th-90th percentiles; before is `cb815f34`'s renderer
      with the same bench):

      | Empty setting | One view, before | One view, after | Split, before | Split, after |
      | --- | --- | --- | --- | --- |
      | `LOW`, the Deck preset (960 x 600 to 1280 x 800) | 0.041 ms (0.031-0.053) | 0.002 (-0.004-0.011) | 0.062 | -0.001 |
      | `HIGH`, 4K High (2560 x 1440 to 3840 x 2160, FSR 3) | 0.212 (0.145-0.279) | 0.029 (-0.022-0.070) | 0.279 | -0.009 |
      | `MEDIUM`, the same 4K | 0.140 (0.080-0.198) | 0.023 (-0.047-0.105) | 0.147 | -0.009 |

      With the cost log, the empty setting's `volume_ms` (two pieces, their submit floors included, as v2 read it) was
      0.159 ms at the Deck preset and 0.321 at 4K High (v2: 0.133 and 0.261) and is now absent; the whole frame's
      on-off delta went from 0.034 to 0.002 ms and from 0.149 to -0.005 (both noise). After the change every "on" frame
      of the empty runs reported `EMPTY` (560 of 560), with a CPU encode below 0.0001 ms (the smoke's worst 0.004). The
      typical setting (height fog and six volumes) costs what it did: 0.056 and 0.059 ms at the Deck preset, 0.334 and
      0.326 at 4K High, before and after.
16. **The CPU encode, measured; its time leaves out the cost log's wait.** The bench prints the report's
    `cpu_encode_milliseconds` of every "on" frame (medians, one view, ms, before / after; a split adds 0.005-0.01):

    | Setting | Steady | Reset (the first after an "off" sample) | The window's first grid frame |
    | --- | --- | --- | --- |
    | Empty, `LOW`, the Deck preset | 0.013 / 0.0000 | 0.030 / none (no history) | 0.54 / 0.0002 |
    | Empty, `HIGH`, 4K High | 0.017 / 0.0000 | 0.050 / none | 0.58 / 0.0003 |
    | Empty, `MEDIUM`, 4K | 0.012 / 0.0000 | 0.028 / none | 0.32 / 0.0001 |
    | Typical, `LOW`, the Deck preset | 0.014 / 0.012 | 0.034 / 0.023 | 0.44 / 0.50 |
    | Typical, `HIGH`, 4K High | 0.016 / 0.016 | 0.044 / 0.044 | 0.52 / 0.65 |

    - **Steady and reset frames have nothing to cut:** a temporary probe (not kept) timed the pack at 2-4 us, the
      records' upload at 2-4 us and each pass's encode at 10-60 us. A reset frame differs from a steady one only in the
      history it binds (the fallback instead of the last visibility); its extra 0.01-0.03 ms has no counterpart in the
      renderer's code, and is most likely code and data gone cold over the "off" frames.
    - **v2's 0.41-0.52 ms is the window's first grid frame,** not the history reset: the probe put 0.48 ms of it in the
      froxel pass's first encode, whose renderer side is the same on every frame, so it is SDL's work on its first use
      of the pipeline and the grids (its descriptor pools, the textures' first transitions), which the renderer can't do
      earlier. The next frames pay it again until SDL has encoded these passes in each of its command buffers (0.1-1.3
      ms in the bench, which keeps many frames in flight; item 17's probe found it in the binds, pushes and dispatches),
      and until item 17 SDL also made cycled copies of the grid textures and the records' buffers on them.
    - **The cost log's wait:** with `BTBH_GPU_COST_LOG=1` the encode's time took in the log's split after the grids'
      passes (a submit and a wait for the GPU): the steady medians were 0.10-0.30 ms at the Deck preset and 4K High, the
      GPU's time. The time now stops before the split: 0.036-0.040 ms with the log on (0.012-0.016 without it, the log's
      waits leaving the caches colder).
    - **The copies:** the grids' textures were written with `cycle` true, so SDL kept one copy of each per frame in
      flight and made them on a grid's next frames. Fixed: item 17.
17. **The grids are written without cycling** (a 0.19.0 bug, found measuring item 16). The froxel pass wrote `scatter`,
    `emission` and the visibility it writes, the integrate pass `integrated` and `local`, each with `cycle` true, and
    the records' upload wrote the records' buffer with `cycle` true; the records' transfer buffer was mapped with
    `cycle` true. SDL 3.4.2 makes a new texture or buffer for a cycled write whenever the last one is still referenced
    by a command buffer it hasn't retired (`VULKAN_INTERNAL_CycleActiveTexture`, `_CycleActiveBuffer`; Metal's
    `METAL_INTERNAL_PrepareTextureForWrite` the same), and keeps it: a grid's second frame made a whole second grid
    (`HIGH`: 29.5 MiB a view, and the other visibility's copy the frame after: the grid's 31.6 MiB again), and a flow
    SDL doesn't throttle (a hidden window, a bench that submits frames back to back) one a frame in flight.
    - **Now:** the five textures and the records' buffer are written with `cycle` false. On Vulkan SDL begins every
      storage write (and the copy into the buffer) with the barrier from the resource's default use whether it cycles or
      not (`VULKAN_INTERNAL_PrepareTextureSubresourceForWrite`: "always do barrier because of layout transitions"), so
      the GPU waits on nothing it didn't wait on before. That barrier comes from the sampler use, whose stages are the
      vertex and fragment shaders: the reads in fragment shaders (the apply, the `IN_VOLUMES` variants) are ordered by
      it directly, and the reads in compute (the integrate pass's of `scatter` and `emission`, the froxel pass's of the
      last visibility) through the barriers those passes end with (`VULKAN_EndComputePass` takes their own outputs from
      compute to the vertex and fragment stages: the two barriers chain), which every froxel and integrate pass emits.
      The ping-pong history is never read and written in one pass (`visibility[visibility_index]`, or the fallback, is
      read; the other is written). On Metal SDL makes textures and buffers without a hazard-tracking mode, so tracked,
      on one command queue: a write is ordered after the encoders that read the resource before it (not run here).
    - **The records' transfer buffer** can't simply stop cycling: the CPU writes it while the last frame's copy may
      still read it, and SDL doesn't wait. So there are four, used in turn (`BTBH_GPU_SCENE_VOLUME_RECORD_TRANSFERS`):
      more than the 3 frames in flight SDL allows a window its swapchain throttles, so there the one a frame maps is
      no longer in flight. A hidden or minimized window's frames aren't throttled: a slot may still be in flight
      there, so each is mapped with `cycle` true, and SDL then makes a 32 KiB copy (into an existing small page). The
      ensure (and so the prewarm) makes all four.
    - **Measured** (the bench's new `BTBH_VOLUMES_BENCH_FIRST`: a new grid, a prewarm, 8 frames with canvas presents,
      each frame's volume CPU and the process's local video memory from DXGI; 5 fresh processes a configuration, under
      the perf lock; SDL takes video memory in 16 MiB pages for resources up to 2 MiB and 64 MiB ones above):

      | New grid, 8 frames, memory after each against the prewarm | Before (`cycle` true) | After |
      | --- | --- | --- |
      | `HIGH`, 4K High, two frames in flight (`FIRST_WAIT=2`) | +70 MiB from frame 2, every run | +6 MiB |
      | `LOW`, the Deck preset, two frames in flight | +2 MiB | +2 MiB (its copies, 3 MB, fit in pages already there) |
      | `HIGH`, 4K High, unthrottled (a hidden window's presents) | +334 MiB, every run | +142 to +208 (other passes) |

      The steady GPU cost of the full setting (the bench's rounds) is the same: 0.072 and 0.069 ms at the Deck preset,
      0.488 and 0.496 at 4K High, one view; 0.129 and 0.133, 0.842 and 0.850 split (before and after), within noise.
    - **What the fix doesn't change:** the volume CPU of a grid's first frames. At two frames in flight frames 1 and 2
      take 0.25-1 ms, before and after, and frames 3-8 0.01-0.05. A probe (not kept) put it in the binds, pushes and
      dispatches of a command buffer SDL hadn't encoded these passes in yet (its uniform buffers and descriptor pools,
      filled once a command buffer; 0.1-2.8 ms then, 3 us after), which every pass of the renderer pays; the froxel
      pass's begin, where SDL made the copies, now takes 1-4 us. Only a prewarm that encoded the passes in each of SDL's
      command buffers could take it earlier.
    - **Test:** the smoke draws 6 frames of a moving camera with the history (`HIGH`, `IN_VOLUMES` quads) on two fresh
      prewarmed windows, one waiting for each frame and one submitting all six back to back: every frame is the same to
      the byte, and the back-to-back window makes nothing after its first frame. What SDL allocates inside can't be seen
      through its API, so the memory and the CPU above are the bench's.
18. **The review's fixes** (an independent review of `ed39d820`; nothing serious).
    - **The history is kept through empty frames** (its finding 1). 0.19.0 ran the grid on frames whose volumes were all
      culled, so the sun's visibility history (the only thing kept: it doesn't depend on the medium, the scattering is
      each frame's) came back converged; item 15's first build dropped it, so each return from empty (a puff crossing
      the frustum's edge, a pulsing density reaching 0) re-settled the god rays over about 20 frames.
      `btbh_gpu_scene_finish_volumes` now keeps every view's history on an empty frame: nothing wrote the grid, so the
      last visibility, camera and slices are the last drawn frame's, and the frame that draws reprojects them through
      its camera as it does any history. Empty frames advance the jitter's frame count, as 0.19.0's did.
      - **The bound:** 60 empty frames in a row (`BTBH_GPU_SCENE_VOLUME_EMPTY_HISTORY_FRAMES`, 1 s at 60 Hz). A history
        settles over about 20 frames at the default blend, so a stale one fades as fast as a fresh one converges, but
        shadows that moved meanwhile (the kaiju, a falling block, the sun) would show at first; past a second a fresh
        start is the better bet, as after Off. A frame count, not a time, so that it is deterministic and needs no
        frame time. A camera cut on an empty frame drops it too; the frame that draws drops it on its own rules (a new
        grid, a resize or quality change that changes it, near, far or curve past a thousandth, `NO_TEMPORAL`, a cut).
      - **Measured** (the smoke; `BTBH_DEBUG_VOLUMES_NO_EMPTY_SKIP=1` runs 0.19.0's path, its empty frames running the
        grid): the sun straight down through a plate onto a box of local volume, 16 drawn frames, 10 empty (the box out
        of every grid), 1 drawn; the last frame's HDR picture differs from 0.19.0's by 0.00015 on average and 0.010 at
        most, where the same frame with its history reset (item 15's first build) differs by 0.0013 and 0.089. 60 empty
        frames keep the history, 61 drop it, and so does a cut on an empty frame.
    - **`DEVICE` stays in the report** (finding 2): on a device without 3D storage, where `ANALYTIC` can't draw what the
      setting would show at the asked quality (local volumes, fields not along the view), the frame is still empty
      (no pass) but says `DEVICE` with quality `ANALYTIC` and `view_count` 0, as a game testing for `DEVICE` expects.
    - **Views with no slices** (finding 6): near past far in every view (a camera near over a tiny `far_distance`) with
      only local volumes reports `EMPTY` (it said reason 0); with a global medium or a field nothing draws either, and
      the reason stays 0, as before.
    - **Docs and tests** (findings 3-5): the CHANGELOG says the empty frame changes behaviour for games with volumes on;
      item 17's ring reads "more than the 3 frames SDL allows a window its swapchain throttles": a hidden or minimized
      window's frames aren't throttled, a slot may still be in flight there, and the map's `cycle` true keeps it correct
      at the price of a 32 KiB copy; the smoke's split empty frames carry the `IN_VOLUMES` quads.
19. **v2's volume asks** (after 0.19.0's release; v2 builds from `v0.19.0`). Four additions and a CPU question, all in
    reserved bytes and bits, no struct changing size: a game that sets none of them draws 0.19.0's frames (and 0.19.1's
    empty ones) to the byte and makes no new pipeline, allocation or wait. `BTBH_GPU_SCENE_HAS_VOLUME_HAZE` names them.
    The shaders that change bytes: `production_volume_froxel.comp`, `production_volume_analytic.frag`, and the
    `IN_VOLUMES` variants that hold the analytic tier (`production_particle_lit_volumes.frag`, its `_2d_shadows_volumes`
    and `_unshadowed_volumes` siblings, `production_model_unlit_volumes.frag`); with the new fields at 0 they draw what
    0.19.0's do (the smoke: 0 pixels differ over grid, analytic and `IN_VOLUMES` frames).
    - **The global medium's start and ramp** (`global_start` and `global_ramp`, offsets 6 and 7, the old `reserved16`).
      v2 draws its distance haze with the composite's fog and wanted its volumes to carry it, lit and shadowed like the
      rest of the medium. Two bytes only, so fractions of `far_distance` in 255ths (at 400 m, steps of 1.6 m): the
      global medium (uniform and height fog) is 0 before `far * start / 255` and rises linearly to its full density over
      `far * ramp / 255` of view depth (a step without a ramp). The froxel pass multiplies it by
      `saturate((z - start) / ramp)` at each froxel's view depth (`mul(view_projection, p).w`, so a split's views each
      take their own); the analytic tier, and so the `IN_VOLUMES` variants at `ANALYTIC`, integrate it in closed form,
      splitting the segment at the start and the ramp's end: nothing before, the uniform part's
      `density * t^2 / (2 * width)` and the height fog's ramp-weighted exponential (`volume_height_ramp_integral`, with
      a series where the exponent is small) over the ramp, 0.19.0's formula past it. Both run in a branch taken only
      with a start or a ramp, so without them the shaders compute what they did. Not shaped: the fields, the local
      volumes and the height fog's dimming of the sun (the medium between a point and the sun, not the camera).
      - **Matching the composite's fog:** its opacity at view depth `d` is `1 - exp(-((d - s) * k)^2)` (`s` the
        `fog_start_distance`, `k` the `fog_density`); a medium rising as `D * (z - s) / R` has optical depth
        `D * (d - s)^2 / (2 * R)` along the view's axis up to `s + R`, so `global_density = 2 * R * k^2` with the ramp
        reaching `far_distance` (`global_ramp = 255 - global_start`) gives the same opacity at the screen's centre. Off
        the axis a ray crosses `1 / cos` more of it (1.15 at the edge of a 60-degree vertical field, 1.54 in a 16:9
        frame's corners), which the composite's fog, a function of depth, doesn't count. `fog_maximum_opacity`
        corresponds to `maximum_opacity` (which caps every medium), the edge fade has no counterpart, and the background
        takes the haze up to `far_distance` where the composite leaves it to the clear colour. The volumes' haze is lit
        (albedo, phase, the sun's shadow, the sky) where the composite's is a flat colour: a game moving its haze into
        the volumes turns the composite's down for the same frames.
    - **Fields by height** (`BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT`, field flag bit 4). v2 drew its fog of war as
      stacked horizontal sheets, which fog a ray by the height it crosses; a field counts the length, so the top of the
      screen, where rays run flatter and longer, fogged more (the smoke's ground: 0.963 of it fogged in the top tenth of
      the screen, 0.752 in the bottom one, where sheets fog 0.695 everywhere). The flag multiplies the field's
      extinction by the ray's `|y|` (the froxel pass by the camera-to-froxel direction's, the analytic tier by the
      ray's), and `integral of sigma(y(t)) * |dy/dt| dt` is `integral of sigma(y) dy`, the sheets' sum, at any angle.
      Emission is per unit of density, so the field's own light follows it; a level ray takes nothing, as from sheets.
      With `ALONG_VIEW` the texel is still read where the ray meets `anchor_height`.
    - **A field's light scale** (`light_scale_256`, offset 110, the old `reserved[2]`): the field's scattered light is
      its albedo times the light everywhere the shaders read it, so the renderer packs `albedo * light_scale_256 / 256`
      (0 packs the albedo's own bits) and no shader changes. The albedo is still checked against 0..1; the product may
      pass 1.
    - **No global light scale:** `BTBHGPUSceneVolumes` has no bytes left once the start and the ramp took `reserved16`,
      and `cascade_scale` and `cascade_height` belong to phase 2. `global_albedo` reaches 1, `sky_scale` and
      `local_light_scale` scale those lights for every medium and `global_emission` brightens the haze; a scale on the
      sun's light for the global medium waits for a struct change.
    - **The prewarm of the `IN_VOLUMES` variants** (`BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES`, volumes flag bit 3; bit
      2, the first build's composite fold, stays refused so that an old binding's value still fails). v2 sets the bit on
      some lit smoke draws and not on others of the same kind, so its templates didn't cover them. During a prewarm with
      the flag, the model pipelines' ensure treats every batch as having the bit, and its own rules pick those that take
      a variant (a lit particle not skinned, a batch the fast unlit shader draws in the transparent pass); an opaque
      batch isn't refused, as it doesn't carry the bit. `prewarm_created_count` counts what it made. Presents ignore the
      flag, so a frame pays nothing for it.
    - **The renderer's CPU** (v2: "renderer cpu" +0.115 ms at 4K High with volumes on). v2's figure is the scene
      report's prepare, upload, shadow, geometry and post encode (`v2-platform`'s `gpu.rs`); the grids' passes are
      encoded outside these (the volume report's `cpu_encode_milliseconds`), the apply pass and the `IN_VOLUMES` draws
      inside the geometry encode. The bench's new puffs and shots measured it with the typical setting (height fog and
      six volumes) and 6 lit smoke puffs among 40 fast unlit shots (medians of 192 frames, ms, volumes off / on):

      | v2's sum | The Deck preset, one view | split | 4K High, one view | split |
      | --- | --- | --- | --- | --- |
      | Puffs without `IN_VOLUMES` | 0.0689 / 0.0699 | 0.0852 / 0.0825 | 0.0961 / 0.0995 | 0.0926 / 0.0918 |
      | Puffs with `IN_VOLUMES` | 0.0665 / 0.0611 | 0.0812 / 0.0784 | 0.0915 / 0.0960 | 0.0844 / 0.0879 |
      | The grids' encode (outside the sum) | 0.009-0.012 | 0.014-0.016 | 0.010-0.011 | 0.016 |

      With the cost log off, nothing near 0.115 ms: the geometry encode grows by 0.001-0.005 ms (the apply's encode and
      the variants' binds), the puffs' bit costs nothing measurable, and the rest is noise. With the log on it did: the
      log's splits inside the geometry phase (the SSAO's, the apply's, the second view's) submit and wait for the GPU,
      and the phase's timer took them in, so volumes, which add the apply's split, added 0.10 ms at the Deck preset and
      0.155 at 4K High. `btbh_gpu_scene_cost_split` now times itself and the phase leaves its splits out (0.023 and
      0.010 remain with the log, the waits leaving the caches colder). That is the likeliest source of v2's figure;
      nothing else cheap showed.
    - **Measured** (the volumes bench under the perf lock, 24 rounds of 8 frames, paired on-off medians of the full
      setting with each ask, one view / split, ms; the start and the ramp at 64 and 191, both fields' light scale 512):

      | | Full | Start and ramp | Fog of war by height | Light scale |
      | --- | --- | --- | --- | --- |
      | `LOW`, the Deck preset | 0.070 / 0.129 | 0.071 / 0.121 | 0.074 / 0.130 | 0.072 / 0.132 |
      | `HIGH`, 4K High | 0.491 / 0.824 | 0.443 / 0.714 | 0.488 / 0.841 | 0.492 / 0.825 |
      | `ANALYTIC`, 1440p, one view | 0.212 | 0.231 | 0.215 | (no shader change) |

      Each within the others' 10th-90th percentiles: the asks cost nothing measurable.
    - **Tests:** the volumes test checks the start and the ramp's closed form against a 200000-step quadrature (a
      uniform medium and height fog above and below its base, rays up, level and down, the start before near, inside the
      segment and past it, with and without a ramp: 60 cases, within 5e-6 relative), that without them the analytic tier
      is 0.19.0's formula, a field by height against 4000 sheets of v2's fog of war profile at 10 angles (within 1e-5
      relative; by length the flattest ray takes 3.88 times as much), the light scale's packing (0 the albedo's bits,
      512 twice, 64 a quarter) and the new bits accepted. The smoke draws each on the GPU against the CPU reference: the
      start and the ramp at `LOW` (froxels, integration, the apply), `ANALYTIC` and the `IN_VOLUMES` quads at both, the
      near ground clearer (22.2 % of the fog without them); the fog of war by height per tenth of the screen against a
      CPU sum over sheets (0.695 in every tenth, worst 0.0002 at `ANALYTIC`, 0.0004 at `LOW`); a light scale of 512
      drawing as the albedo doubled and 256 as 0, to the byte, at `LOW` and `ANALYTIC`; the prewarm flag making 52
      things where its absence makes 48 (the four `_volumes` pipelines of its batches), after which frames with the bit
      make 0 (12 without the flag); and, against the shaders before the asks, five frames (grid `LOW` and `HIGH`,
      `ANALYTIC`, `IN_VOLUMES` quads at `LOW` and `ANALYTIC`) with the new fields at 0: 0 pixels differ.
20. **The review's fixes (volume asks)** (an independent review of `13d1d6d2..3dd19286`; nothing serious).
    - **The ramp's height fog near level rays** (its finding 1). Over the ramp the height fog's optical depth is
      `c * span * (1 - e^-x) / x + span^2 * (1 - e^-x (1 + x)) / x^2` at `x = falloff * dy * span`; item 19's build took
      the closed forms past `|x|` 1e-3, where the second cancels (it loses `ulp(e^-x) / x^2`): 17 % off just past the
      limit with a correctly rounded exp, and below 0 with one 4-5 ulp off, which Vulkan allows (`exp`: 3 + 2|x| ulp).
      That is a band of near-level rays at `ANALYTIC` (and the `IN_VOLUMES` variants there) with height fog and a start
      or ramp: with `height_falloff` 0.005 and a 50 m ramp, rays 0.1-0.35 degrees below the horizon. Both shares now
      take their series to `x^7` below `|x|` 0.5 (`btbh_volume_ramp_shares`, `volume_ramp_shares`; within 2e-7 there)
      and the closed forms above it, where an exp 6 ulp off moves them by under 1e-5 (a float emulation over `|x|` from
      1e-6 to 4 put the cutoff and the degree there: 0.1 with the series to `x^4` left 1.3e-4). The volumes test checks
      the ramp against a double Simpson integral at slopes 1e-4 to 0.6, up and down, around the old and the new limits
      (within 9.7e-7 in 80 cases; the old form failed it, 5.9 % off at slope -2e-4), and the shares with exp up to 6 ulp
      off either way against double (within 6.7e-6, where the old closed form was 151 % off). Its other asks' asserts
      now hold them near their measured size (the start and ramp's closed form within 5e-5 of quadrature, measured
      7.2e-7; by height within 1e-4 of the sheets, measured 5.2e-6).
    - **The CPU timers leave out every wait of the cost log** (findings 2 and 3). Item 19 took the log's splits out of
      the geometry phase only. The second view's timer still held the split before it, so a view could take longer than
      the frame; a pass frame's steps (`BTBH_GPU_COST_PASSES=1`: AO and SSR in the geometry phase, each post step,
      FSR 3's) still counted, and so did the cascades' `RC_SOURCE` and `RC_FIELD` splits and, in the upload's timer, the
      log's frame start (it waits out its warming and the GPU: about 10 ms). Now `btbh_gpu_cost_submit_piece`, which
      every split and step goes through, and `btbh_gpu_cost_begin_frame` add their time to one counter, and the upload,
      geometry, per-view, cascades and post timers leave out what it grew by inside them (`btbh_gpu_cost_less_waits`);
      the runtime's own split counter goes. Without the log nothing changes. Measured with the volumes bench's typical
      setting with 6 lit smoke puffs among 40 shots (medians of 192 frames, under the perf lock): with the cost log on,
      the upload 0.021 ms against 10.44-10.65 before (the log's frame start), the sum v2 reads 0.15-0.22 ms against
      10.6-10.9, and the geometry encode's volumes on-off difference 0.010 / 0.013 ms at the Deck preset and
      0.024 / 0.024 at 4K High (one view / split), 0.021 / 0.016 and 0.013 / 0.016 with pass frames; without the log as
      before (v2's sum 0.067-0.110 ms, volumes on within 0.01 of off).
    - **Only the `IN_VOLUMES` pipelines a present draws** (finding 4). A present draws a variant only in the transparent
      pass, which writes no auxiliary output, but with the outputs on (TAA, FSR 3, SSAO, HBAO, cascades) the model
      pipelines' ensure made a fast unlit batch's variant with them too: since 0.19.0 for the batches with the bit
      (their first frame, their prewarm), and with `PREWARM_IN_VOLUMES` for every eligible batch. The lit particle's
      slot ignores the outputs, so only fast unlit kinds paid. Now the variant is made without them alone; what a
      present picks doesn't change, so no present makes anything after the prewarm. In the smoke (its 12 quads: 3 fast
      unlit kinds and a lit particle), without the outputs the flag's prewarm adds 4 pipelines (52 against 48), with
      FSR 3 also 4 (95 against 91; 7 before the fix), and a prewarm of the batches with the bit the same; frames with
      the bit then make 0, and a first frame with the bit and no prewarm makes 12 things with FSR 3 (21 before).
    - **The light's limit** (finding 5). A field's `light_scale_256` reaches 256 times, and a volume's `light_scale`,
      `sky_scale` and `local_light_scale` have no bound, so a lit medium could scatter past half float's 65504; where a
      GPU's stores to half float round to infinity (Vulkan leaves it to the implementation), the scatter grid or the
      picture took an Inf, which the temporal history and bloom spread. The froxel pass now writes at most 65504 of
      scattered light per unit of extinction (`VOLUME_LIGHT_LIMIT`), so the integrated light is at most that per unit of
      opacity (it is the light weighted by each slice's share of the opacity), and the analytic tier clamps its light at
      65504 times its opacity: a pixel's blend `dst T + S` then stays within `max(dst, 65504)`. Below the limit the
      values are the same bits, so the reference-shader smoke still finds 0 pixels different. Emission isn't limited.
      The volumes test checks the CPU reference with an infinite light; the smoke draws a slab at `light_scale_256`
      65535 under `sky_scale` 1000 and 1e38 at `LOW` and `ANALYTIC`: finite, the slab at 65472. On this PC the old
      shaders' picture is finite too (the RTX 3070 Ti's stores to half float saturate, infinities included), so the case
      shows the guarantee, not a failure here.
    - **Docs** (findings 6-8): the header and the CHANGELOG state where the composite fog's match ends (off the axis;
      the background, which the volumes haze up to `far_distance` and the composite doesn't fog; surfaces past
      `far_distance`, which the volumes stop hazing; a start in steps of `far_distance / 255`), the froxel and analytic
      blocks' comments name the start and ramp lanes, and the header and the CHANGELOG say that the old reserved bytes
      aren't refused any more, so a host must zero them.
    - **Shaders that change bytes again:** `production_volume_froxel.comp` (the limit),
      `production_volume_analytic.frag` and the four `IN_VOLUMES` variants (the ramp's series and the limit). Measured
      again (the volumes bench under the perf lock, paired on-off medians, one view / split): the full setting at the
      Deck preset 0.071 / 0.130 ms, with the start and the ramp (64, 191) 0.070 / 0.118; at 4K High 0.477 / 0.833 and
      0.447 / 0.720; `ANALYTIC` at 1440p 0.204 and 0.226 (one view). The asks measured 0.070 / 0.129, 0.071 / 0.121,
      0.491 / 0.824, 0.443 / 0.714, 0.212 and 0.231: the same within noise.
21. **The global medium's own cap** (`BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL`, volumes flag bit 4;
    `BTBH_GPU_SCENE_HAS_VOLUME_GLOBAL_CAP`; 0.20.0, asked for by Be The Bullet Hell v2, on `feature/0.20.0-haze-cap`).
    With item 19's start and ramp v2 carries its distance haze on the volumes, but past the farthest ground in view the
    global medium keeps thickening out to `far_distance`, and v2 couldn't follow its HDR composite's
    `fog_maximum_opacity`: `maximum_opacity` would cap the haze, but it caps every medium, the fog of war and the local
    volumes too, so v2 lit the haze at 0.4 instead. With the bit, `maximum_opacity` caps the global medium alone
    (`global_density` and the height fog) and the fields and the local volumes take no cap, as with `maximum_opacity` 0.
    `maximum_opacity` 0 or 1 caps nothing, with the bit or without it, so such a setting runs the plain passes. Bit 2
    stays refused, and so does every bit from 5 up.
    - **Where the cap applied:** once, at the end of each pixel's ray, on the integrated `(S, T)` of every medium
      together (`volume_cap`: the opacity `1 - T` held at the cap, `S` scaled by `cap / (1 - T)`): in the apply pass on
      the grid read at the pixel's depth, in the `IN_VOLUMES` variants on the grid read at their own, and at the end of
      the analytic tier's closed form (the analytic pass and the variants at `ANALYTIC`). The froxel and integrate
      passes never saw it. A cap on one medium needs that medium apart from the rest along the ray, which neither the
      integrated grid (one `(S, T)` per slice end) nor the analytic tier's sum keeps.
    - **The model:** along a ray, the global medium's own transmittance `T_g` (its optical depth alone) and the rest's
      `T_r`; the global medium's light `S_g` seen through both, as without the bit, and the rest's `S_r` seen through
      `T_r` and through `T_g` held at `1 - cap` once it gets there (`max(T_g, 1 - cap)`); and the global medium's
      opacity seen through the rest, `A` (the integral of `T_r T_g sigma_g`, the light it would send of a colour of 1),
      with `A_cap`, the part of `A` gathered while `T_g` is above `1 - cap`. Short of the cap the pixel takes
      `S_r + S_g` and `T_r T_g`; past it `S_r + S_g * A_cap / A` and `T_r * (1 - cap)`: the global medium's light is
      what it sent short of the cap, its colour averaged over all of it as `maximum_opacity` averages it, so the haze a
      field hides doesn't dim the haze in front of the field, and for a colour that doesn't change the haze's light
      never falls with depth (item 22: the first build took `S_g * min(1, cap / (1 - T_g))`). Where `T_r` doesn't change
      over the global medium, `A_cap / A` is `cap / (1 - T_g)`, `maximum_opacity`'s rule. So the global medium alone is
      exactly what `maximum_opacity` makes of it alone (`dst (1 - cap) + colour * cap` once it reaches the cap: for a
      medium of the fog's colour, the composite's capped fog); the rest alone is the frame of `maximum_opacity` 0; a
      field entirely behind thick haze shows through it at `1 - cap` (`lerp(the field over dst, the haze, cap)`, what
      the composite's fog laid over the volumes made of v2's fog of war), and a field in front of the haze dims the
      capped haze behind it. The global medium's light is scaled, not cut where its opacity reaches the cap (which would
      keep the near haze's light alone), because that is what `maximum_opacity` does to light, as v2 asked.
    - **The grid: two variants, the same memory.** `production_volume_froxel_global_cap.comp` and
      `production_volume_integrate_global_cap.comp` are the two passes' sources with `BTBH_VOLUME_GLOBAL_CAP 1` (the
      sources gain preprocessor blocks only: without the define they compile to the bytes they had). A setting whose
      global medium caps (`btbh_volume_global_cap`: the bit, and `maximum_opacity` above 0 and below 1) runs them
      instead of the plain pair, made by its frames and its prewarm (only the pair a setting runs is made). The
      integrate pass needs, per froxel, the global medium's extinction and its source apart from the rest's, and the
      grid's only free channels are in RGBA8 textures (the visibility's g, b and a, the local transmittance's), too
      coarse for a light. So where a froxel holds the global medium the froxel variant folds the emission into the
      light: `scatter.rgb` holds the froxel's whole source per unit extinction (light and emission, held at 65504),
      `emission.rgb` the global medium's colour (its source per unit of its own extinction) and `emission.a` its
      extinction (half float), and the local volumes' share of the rest's extinction (the fields' and theirs), which
      only FSR 3's reactive mask reads, goes in 255ths into the visibility texture's g, with 1 in its b (each frame's
      own; the next frame's history reads r alone). A froxel without the global medium is stored as without the variant
      (b 0), so a field alone integrates to the bit as without the bit; a froxel of the global medium alone stores its
      source and extinction in both, so the rest's is exactly 0. (Item 22: the first build stored the global medium's
      share of the extinction in 255ths and its source per unit of the whole extinction.) The global medium's light is
      its albedo times every light the froxel takes (it takes the lamps and the point lights, those eased as the
      froxel's are, `btbh_volume_lit_global`): exact where the media in a froxel share a phase and every lit one takes
      the local lights. The integrate variant samples the visibility the froxel pass wrote (a third sampler, after that
      pass has ended, as it samples `scatter` and `emission`) and keeps `S_g`, `T_g`, `S_r` and `T_r` in registers down
      the column, with `A` and `A_cap` (two scalars; a slice adds `T_r T_g sigma_g` times the whole extinction's share
      of it to `A`, and to `A_cap` its part short of the cap, `t_cap x0(sigma t_cap)` in the crossing slice): within a
      slice the global medium's light is dimmed by the whole extinction, the rest's by the whole extinction while the
      global medium is short of its cap and by its own alone after (in the slice where it gets there, from that point
      on, each part in closed form with item 20's series), so the media taken as even over each slice are integrated
      exactly; each slice end takes the combination above, with the integrate block's `depth.w` as the cap (the plain
      pass never reads it). No texture is added or grows. The apply pass and the `IN_VOLUMES` variants read the grid
      with cap 1 (their blocks' cap is `btbh_volume_opacity_cap`, 1 with the bit) and don't change.
    - **`ANALYTIC`:** the tier takes the media as evenly mixed along the ray (it already weights their colours by their
      optical depths), so over the ray's share `v` the global medium's transmittance is `e^(-v tau_g)`, held at
      `1 - cap` from `v* = -ln(1 - cap) / tau_g`, and the fields' light is their colour times `tau_r` times the integral
      of `max(e^(-v tau_g), 1 - cap) e^(-v tau_r)` over `v`, in closed form
      (`v* x0(v* tau) + (1 - cap) e^(-v* tau_r) (1 - v*) x0((1 - v*) tau_r)`, `x0(x) = (1 - e^-x) / x`, item 20's series
      near 0); the global medium's light is what it sent short of the cap, its colour times its opacity seen through the
      fields up to `v*`, `tau_g v* x0(v* tau)` (it meets the uncapped light at `v* = 1`, and is the colour times the cap
      without fields); `T = e^(-tau_r) (1 - cap)`. The block's `scales[1]` carries the cap (0 without the bit). Short of
      the cap the branch isn't taken and the pixel is the one without it, to the bit, and the closed form meets it
      there.
    - **Composite parity:** with item 19's recipe (`global_density = 2 * ramp * fog_density^2`, the composite's start,
      the ramp reaching `far_distance`) and the bit with `maximum_opacity = fog_maximum_opacity`, the haze's opacity
      along the view's axis is `min(1 - exp(-((d - s) * k)^2), cap)`, the composite's capped fog, at every depth short
      of `far_distance`, for a `fog_maximum_opacity` above 0 (at 0 the composite draws no fog, where `maximum_opacity` 0
      caps nothing: a game draws no global medium then); item 19's limits stay (off the axis, the background, past
      `far_distance`, the start's steps).
    - **The bit off:** the plain froxel and integrate passes compile to the bytes they had. The analytic tier's shaders
      (`production_volume_analytic.frag` and the four `IN_VOLUMES` variants) gain a branch on the block's cap and keep
      the three media's colours in registers; with the cap 0 the branch isn't taken. No uniform push is added: the
      integrate pass pushes the same block, the `IN_VOLUMES` block (fragment slot 2, which also holds the world-detail
      table and resets `pushed_table` after each push) carries the new cap in lanes it had, and the apply and analytic
      passes push their own slot 0.
    - **Shaders that change bytes** (against the base build's, compiled by the same `shadercross`, SPIR-V and MSL):
      `production_volume_analytic.frag` and the four `IN_VOLUMES` variants; the two variants are new. With the bit off
      they draw what the base build's do: the smoke's reference-shader check, five frames (grid `LOW` and `HIGH`,
      `ANALYTIC`, `IN_VOLUMES` quads at `LOW` and `ANALYTIC`), 0 pixels differ, and 0 with `maximum_opacity` 0.25.
    - **Measured** (the first build; item 22 measured the fixed one) (the volumes bench under the perf lock with the GPU
      and CPU idle, the full setting with the start and ramp at 64 and 191, `maximum_opacity` 0.35; one view / split,
      ms; a second session on a fresh lock, the first having possibly overlapped another build): the bit against the
      same volumes without it, paired over the whole frame, 0.006 / 0.007 at the Deck preset (`LOW`; 0.006 / 0.006 over
      48 rounds), 0.051 / 0.021 at 4K High (`HIGH`, FSR 3; 0.058 / 0.034 over 48 rounds, the 10th percentiles near 0)
      and 0.005 / -0.001 at `ANALYTIC` (1440p); the grid's passes by themselves (the cost log's `volume_ms`, three runs)
      gain -0.006 to 0.023 at 4K High (0.017-0.041 split, two grids) and -0.004 to 0.004 at the Deck preset (0.008-0.016
      split). Against none, the volumes cost 0.072 / 0.129, 0.459 / 0.735 and 0.243 / 0.227 with the bit, 0.067 / 0.120,
      0.449 / 0.727 and 0.236 / 0.225 without it, and 0.073 / 0.125, 0.466 / 0.745 and 0.228 / 0.221 without it on the
      base build's shaders: with the bit off nothing costs more.
    - **Tests:** the volumes test checks the bit's refusals and resolution; down six columns, the grid's variants
      against the plain passes (the global medium alone: the plain column's `btbh_volume_cap` within 4.9e-4, the folded
      light's half-float rounding; the rest alone: the plain column to the bit) and against the model's quadrature with
      both (within 5.3e-6; 2.4e-3 before the crossing slice took its closed form); a like-coloured field's froxels
      giving the global medium the froxel's colour and its own extinction; the analytic tier the same way
      (`maximum_opacity`'s cap alone within 2e-6, the old pixel to the bit for the rest, within 1.7e-7 of the evenly
      mixed model's quadrature, continuous across the cap); and composite parity along the axis, the analytic tier
      within 6.6e-8 of the composite's capped fog at 40 depths and the grid's column within 9.7e-5 at 48 slice ends. The
      smoke draws the grid case with the bit at `LOW` and `HIGH` against the CPU reference (every froxel, the
      visibility's g and b, every capped column, the picture), `ANALYTIC` and the `IN_VOLUMES` quads at `LOW` and
      `ANALYTIC`; the global medium alone with the bit as `maximum_opacity` alone draws it (within 0.0010) and capped;
      the haze's light never falling down any column of two `LOW` grids in the reviewer's shapes; a field alone as
      `maximum_opacity` 0 draws it (to the byte on the RTX 3070 Ti; within a level allowed elsewhere), where
      `maximum_opacity` alone cuts every pixel; the bit with `maximum_opacity` 0 or 1 drawing the plain frames and
      making no variant; the composite's capped fog at the screen's centre at four densities, within 0.0008 at `LOW` and
      `HIGH` and 0.0005 at `ANALYTIC`; the prewarm covering the variants; and a shader directory without the integrate
      variant failing a capping frame, naming it.
22. **The review's fixes (global cap)** (an independent review of `b409560c..0330b801`; nothing high).
    - **Haze in front of a field was dimmed by haze the field hides** (its finding 1, medium). Item 21's first build
      scaled the global medium's light by `cap / (1 - T_g)`, and `T_g` keeps falling behind a field even where the field
      hides that haze: past the cap the pixel's haze light fell with depth while its transmittance stayed put. At cap
      0.35 with white haze and a black field, haze to `T_g` 0.861, a field to `T_r` 0.1 and thick haze took it 0.139,
      0.155, then down to 0.079 (where `maximum_opacity` alone rose from 0.053 to 0.079), and haze and field evenly
      mixed at equal densities from 0.289 at the cap to 0.175 (v2's fog of war on grazing horizon rays, and the analytic
      tier's own assumption): a darker band of haze at the horizon, outlines showing through a dense field. Now the
      light is scaled by `A_cap / A` (the reviewer's suggestion): `A` is the global medium's opacity seen through the
      rest, the integral of `T_r T_g sigma_g`, and `A_cap` its part while `T_g` is above `1 - cap`. Where `T_r` doesn't
      change over the global medium the two scales are the same, so the global medium alone is still `volume_cap` of it,
      the rest alone the old frame, a field behind the haze at `1 - cap` and composite parity as before; for a colour
      that doesn't change the haze's light is `A_cap` past the cap, which never falls (0.160 and 0.289 in the two cases,
      and a white medium keeps its energy). The grid keeps the two in registers (a slice adds `T_r T_g sigma_g` times
      the whole extinction's share of it to `A`, and to `A_cap` all of it short of the cap, none past it,
      `t_cap x0(sigma t_cap)` in the crossing slice, which it already had); `ANALYTIC` takes the closed form
      `colour_g tau_g v* x0(v* tau)`, which meets the uncapped light at `v* = 1` and is the colour times the cap without
      fields. The smoke's new check on the GPU, every column of two `LOW` grids in the reviewer's shapes, then found the
      light still falling a little (52 of 2304 columns, by up to 0.0013) where a thin haze meets a dense slab: the
      froxel variant stored the global medium's share of the extinction in 255ths, which there is off by up to a fifth
      of the haze's part, while its source was exact, so `S_g` and `A` parted. The variant now stores the global
      medium's colour (its source per unit of its own extinction) and its extinction in half float in the emission
      texture, so that `S_g` is its colour times `A` to the rounding, and the local volumes' share of the rest's
      extinction (only FSR 3's reactive mask reads it) takes the visibility's g in 255ths, with b marking a froxel that
      holds the global medium (any of it now; the first build ignored a share below half a 255th). A froxel without it
      is stored as before. The grid's memory is still the same. The two variants, the analytic pass and the four
      `IN_VOLUMES` variants change (still 5 of the 105 against the base build, the two variants new).
    - **"Emission isn't limited"** (finding 2): with the bit, a froxel holding the global medium stores its emission
      with its light per unit extinction and holds the sum at 65504; the header's Light paragraph, the flag's text and
      `BTBH_VOLUME_LIGHT_LIMIT` now say so.
    - **The parity recipe at 0** (finding 3): the composite's `fog_maximum_opacity` 0 draws no fog where
      `maximum_opacity` 0 caps nothing, so the recipe holds for a `fog_maximum_opacity` above 0; the header (at
      `global_start`), the CHANGELOG and item 21 say to draw no global medium at 0.
    - **A field alone "to the byte"** (finding 5): true on the RTX 3070 Ti (Vulkan), where it was checked; with the bit
      a field alone runs the variant modules, which repeat the plain pass's light, and DXC emits no `NoContraction`, so
      another driver may fuse them differently and land a level away. The docs say where it holds, and the smoke now
      allows a level (it counts the pixels: 0 here).
    - **Rounding in mixed froxels** (finding 4, no action asked): the rest's source is the froxel's less the haze's, two
      half floats, so up to about 2^-11 of the haze's source a mixed slice can pass into the rest, uncapped, growing
      with the haze's optical depth past the cap: about 0.45 % of the capped haze's light at 10 and about 1.4 % at 30.
      Left as it is, in the CHANGELOG's Known.
    - **Checked and measured again** (on `fa64eedf`): `check.ps1` 55/55 (107 shaders), the Swift suite 306 tests (2
      skipped, 0 failures), identity against 0.16.0's build in the four modes, through `present_views` and with the cost
      log and its pass frames (421 images a run, 0 px different, 0 run-verify mismatches), the views smoke in the four
      modes, the volumes, HDR, distortion and cover smokes, and the reference-shader check with the bit off (10 frames,
      0 px); the shaders that change bytes are the same five, the two variants new. The reviewer's cases on the CPU
      reference: the light ends at 0.1601 and 0.2888 down a grid column and at 0.2888 at `ANALYTIC`, never falling,
      where the first build's reference fell from 0.1559 to 0.0807, from 0.2845 to 0.1837 and from 0.2809 to 0.1750; the
      GPU's two `LOW` grids in the reviewer's shapes, 0 falls in 2,304 columns each. The cost (the volumes bench under
      the perf lock, the GPU idle, another project's jobs keeping the CPU busy; one view / split, ms): the bit against
      the same volumes without it 0.008 / 0.014 at the Deck preset, 0.074 / 0.037 at 4K High (0.064 / 0.053 over 48
      rounds) and 0.005 / 0.000 at `ANALYTIC`; the grid's passes alone about 0.01 / 0.03 at 4K High and 0.01 / 0.015 at
      the Deck preset; with the bit off the same as the base build's shaders (0.078 / 0.133 against 0.080 / 0.135, 0.450
      / 0.735 against 0.444 / 0.730, 0.238 / 0.228 against 0.234 / 0.223).
    - **The delta review** (of `0330b801..396650be`; nothing high or medium): the local volumes' share for FSR 3's
      reactive mask is now of the rest's extinction (the fields' and theirs), so the haze doesn't use up its 8 bits; the
      scale's guard is `min(A_cap / max(A, 1e-30), 1)`, which a denormal `A` can't push past 1; four comments that still
      gave the visibility's g the global medium's share are fixed; and the docs say that the rounding passed into the
      rest grows with the haze's optical depth past the cap and that `ANALYTIC`'s global medium alone is the cap within
      2e-6. Only the two variants change bytes.
23. **Ground layers under the volumes: `BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES`** (flags2 bit 5,
    `BTBH_GPU_SCENE_HAS_BEFORE_VOLUMES`; 0.21.1, asked for by CHIMERA, on `feature/0.21.x-before-volumes` (released as 0.21.1)). CHIMERA's
    fog of war is a volumes field, which fogs the opaque picture; but most of its ground is see-through layers drawn
    over the opaque ground (grass, paths, sand, earth, ash, snow, shore foam, creep, and decals and marks: scorch,
    tracks, build footprints). They draw in the transparent pass, after the apply, with the full scene shader, where
    `IN_VOLUMES` is ignored, so they stayed bright and the fog of war barely read. The fix CHIMERA's author agreed to
    is a batch flag; no shader changes.
    - **What it does:** on a frame that draws volumes, the flagged transparent batches draw after the opaque pass and
      before the apply (the grid's, or `ANALYTIC`'s pass), in a pass of their own ("BTBH Forward Transparent Draws
      (before volumes)"), and the apply then fogs them with the ground under them. The apply reads the opaque depth
      (transparent batches write none), which for a layer lying on the ground is the ground's.
    - **The limit, documented:** right only for what lies on an opaque surface. A batch that floats is fogged at the
      depth behind it, by the media between it and that surface too (over the sky, out to `far_distance`); for
      something above the ground that should take only the media in front of it `IN_VOLUMES` is the bit, where its
      shader takes it. CHIMERA wants the floor's fog for one floating thing, its abyss veil (the lightest sheet under
      the rim: a soft-particle, unlit, see-through batch), so soft particles take the bit as every transparent kind but
      a refracting one does.
    - **Soft particles before the volumes:** the soft fade reads the scene's distance (`production_scene_distance`,
      per view for a split), which the first transparent step draws before both passes (with the occlusion and the
      reflections), whatever the tier; the apply writes neither the depth nor the distance, so the batch fades the same
      before the volumes as after them.
    - **Frames that draw no volumes** (none set, `OFF`, an empty frame, `FALLBACK_EMPTY`, a view that isn't
      perspective; renders into targets; the cascades' debug views): the bit changes nothing, to the byte, in the
      batches' order (the frame's steps are the phases as before). With two views, a view that draws no volumes draws
      its flagged batches in the transparent pass in their order; a frame whose views let in no flagged batch draws no
      extra pass.
    - **Order:** the flagged batches keep their order among themselves (the host sorts its layers) and come before
      every unflagged transparent batch, wherever they stand in the array: they lie under the apply, the rest over it.
      A host flags together the see-through batches that lie on one another (foam flagged on see-through water that
      isn't would draw under the water).
    - **The frame's structure:** the geometry phase loop runs one more step on such a frame: the opaque pass; then the
      first transparent step, which runs what came before the transparent pass (the HBAO, the SSAO and its resolve, the
      half-size reflections, the distance pass) and draws the flagged batches; then the second, which runs the apply
      and draws the rest; then refraction. Everything the transparent pass gives a batch it gets in the first pass too:
      the same target (the scene colour as the transparent pass sees it: `scene_color_texture`, the SSAO's resolve, or
      the cascades' composed picture, the very texture the apply reads and blends into), the same depth (loaded,
      tested, not written), the same pipelines (no auxiliary outputs, under FSR 3 the reactive mask as second target),
      the soft particles' distance (the distance pass ran just before), the lit particles' block and light. Motion
      vectors are the opaque pass's alone, refraction copies the picture after both passes, distortion is a post pass,
      and the radiance cascades' debug views draw no transparent batch: none of them changes.
    - **The cost:** one more render pass on such frames, the scene colour, depth and stencil (and under FSR 3 the
      reactive mask) loaded and stored once more, and the depth's layout taken from attachment to sampled and back once
      more (for the apply). The apply can't share the first pass: it samples the depth the pass has bound. With the
      cost log the pass is in the transparent group, and the split before the apply, which closed the distance pass's
      piece, is left out (the first pass's own split closes it with its draws), so a one-view frame has as many pieces
      as before and a two-view one has one more (the first pass's split between the views).
    - **FSR 3's reactive mask:** the first pass clears it and marks it; the apply, which used to clear it, now loads
      it when the first pass ran and adds its marks; the transparent pass loads it. Every writer keeps the strongest
      (`MAX`), so the mask is the frame's with the batches unflagged, to the byte.
    - **The slot caches:** the first pass is a pass of the loop, so it starts each view with every cache empty (the
      table's, the cover's, the lift's, the lit particles' block and the run's batch; the bound pipeline and buffers are reset
      per pass, not per view),
      as the transparent pass after the apply does; nothing pushed before a pass is taken for something in it.
    - **Refused** (the presents fail with `BTBH_GPU_INVALID_ARGUMENT`, naming the batch), volumes set or not: a batch
      the opaque pass draws (as `IN_VOLUMES` there), a refracting batch, and the bit with `IN_VOLUMES` (contradictory).
      **The prewarms drop it** from such a batch and prewarm it as without it, as 0.21.0's do the prepass bit; the bit
      makes no pipeline of its own, so a template with it prewarms what the batch needs.
    - **Runs:** the bit is apart from the shared run key, as the prepass bit is (it changes nothing a pass binds or
      pushes): without the split a flagged batch continues its unflagged twin's run, so the frame's runs are its
      unflagged twin's. The geometry passes' key compares it in a view that draws its flagged batches apart, so a
      flagged and an unflagged batch never share a run across the split (each pass draws one side anyway).
    - **Tests:** the order test holds what may carry the bit and the run key; the volumes smoke draws ground layers
      (sand, lit grass, a multiplied scorch mark, added foam, an unflagged quad, and a soft unlit veil floating over the
      floor): without volumes the flagged frame is the unflagged one to the byte (none, `OFF`, `EMPTY`, orthographic,
      split, a render into a target); with them, at `LOW`, `HIGH` and `ANALYTIC`, every pixel is the layered frame times
      `T` plus `S` at the ground's depth from the CPU reference (0 outliers of 172,800 values, where the same layers
      unflagged give about 22,600); the order among flagged and before unflagged; the veil's fade from its own frame's
      distance (each frame after one that left another distance in the texture), one view and two; split views (an
      angled line, two cameras, a view without volumes beside one with them); refraction's copy (an identity refraction
      over the layers shows them fogged, one view and two); the reactive mask to the byte; refusals and the
      prewarm's drop; runs under verify; a prewarm without the bit (58 objects, as many as with it) after which the
      flagged frames make nothing. Mutations of the core (no split; the apply clearing the mask; the distance pass after
      the new pass; a view without volumes parting) each fail their check.
    - **Checked:** `check.ps1` 59/59; the Swift suite 306 tests (2 skipped, 0 failures, after two source probes followed
      the resolve's new condition); identity in four modes, through `present_views` and with the cost log and its pass
      frames (421 images a run, 0 px different, 0 run-verify mismatches); the views smoke in four modes; shader bytes
      unchanged.
    - **Measured** (the volumes bench under the perf lock, the GPU idle, the full setting with 24 overlapping ground
      layers, `BTBH_VOLUMES_BENCH_LAYERS=24,pair`; flagged less unflagged, paired medians of 24 rounds, two runs and a
      48-round third at 4K High; one view / split, ms): the Deck preset (`LOW`) -0.001 and -0.005 / -0.009 and 0.003;
      4K High (`HIGH`, FSR 3) 0.021, 0.037 and 0.029 / 0.011, 0.009 and 0.006. Nothing measurable at the Deck preset,
      about 0.03 ms at 4K High with one view. A tile-based GPU's cost of the extra load and store isn't measured.

## Phase 2: the heightfield anchor (0.29.0, `feature/0.29.0-volume-height-anchor`)

The first piece of phase 2, asked for by CHIMERA ("Fields that follow the ground" above). The rest of phase 2 is
unchanged.

**Why.** CHIMERA reads its fog of war (two `ALONG_VIEW` fields) where the eye's ray meets the plane y = 0.35. On its
terrain level 2 that puts the sight edge about 4.0 m toward the camera, 0.15 m on level 0 ("Risks"). It works round it
on the CPU: `RTS/crates/chimera-render/src/fog_warp.rs` rewrites both field writes for the camera, each texel taking the
fog where the eye's line through it meets its sheet (secant steps a texel), anew whenever the camera moves.

**What CHIMERA's ground is, and what it can hand over.** Custom meshes (`chimera-render/src/terrain.rs`): no height lift
(RFC 0012) and no SDF terrain (RFC 0007). The heightfield it has is its fog sheet's: `fog.rs`'s `framed_heights` plus
`LIFT` (0.12 m), the ground's upper envelope a metre a vertex, never steeper than 0.55 a metre, its edge never under the
frame at 0.35. That is exactly the surface `fog_warp.rs` marches today (`Warp::new`'s `sheet`, with the warp's margin
and its collar down to the plane), on the field texture's own lattice. It is static per map: one
`btbh_gpu_window_heightfield_create` per map.

### The decision

- **The API (additive; no struct grows, nothing renumbered):**
  - `btbh_gpu_window_scene_set_volume_anchor(window, const BTBHGPUSceneHeightLift *anchor, report)`: the window's one
    anchor, RFC 0012's lift struct as it is (heightfield, `world_to_uv`, `height_scale`, `height_offset`). Copied; the
    heightfield borrowed (destroying it clears the anchor); NULL, or a NULL heightfield, clears it. It stays across
    `btbh_gpu_window_scene_set_volumes` calls: CHIMERA sets its volumes every frame and the anchor once per map.
  - `BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT` (field flags bit 5, refused without `ALONG_VIEW`): the field's plane
    y = `anchor_height` is lifted by the anchor as a lift lifts a vertex, so the texture is read where the eye's ray
    first meets y = `anchor_height` + `height_scale` · h(u, v) + `height_offset`. With world heights in the heightfield,
    `anchor_height` is 0.
  - `BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR`.
  - **Not in the volumes struct:** the field is 112 bytes with no free byte but flag bits, and the setting 328 with no
    pointer-sized hole; a heightfield per field would grow both. A game has one ground: one anchor a window.
- **The search (`production_volume_anchor.hlsli`; `btbh_volume_anchor_t` in `btbh_gpu_volumes.h` its C copy):**
  - The span: the part of the ray between the surface's lowest and highest heights. The heightfield's lowest and
    highest halves are kept at its creation, then scaled, offset and widened by a millimetre and a ten-thousandth of
    their size and of `anchor_height`'s (so that float keeps a span over a flat heightfield at any height; past about
    1e6 units the search loses float precision as the plane's read does).
  - 16 even steps over the span find the first one under the surface; 4 Illinois false-position steps refine the
    crossing within it; the last bracket's line gives t. That is 21 bilinear reads of the RGBA16F heightfield, the
    lift's own sampling (clamped edges). A ground drawn with the same lift meets the surface at its vertices and
    wherever a lifted cell is planar; between vertices the lifted mesh is linear and the surface bilinear, so on a
    curved cell they part by the bilinear's bulge (CHIMERA's sheet is a metre a vertex, its cells nearly planar).
  - Two fields with the same `anchor_height` share one search (CHIMERA's two do).
  - On CHIMERA's sheet, never steeper than its lines of sight (0.55 against 0.9), a ray's height over the surface falls
    monotonically: one crossing, which the steps can't step over. The C copy lands within 6 µm of fine steps (the
    volumes test, a three-level envelope seen from 30 m up); the smoke's sight edge lies within 0.1 px of the CPU's
    projection at `ANALYTIC`. Over the smoke's two steep ridges (15 % of the rays cross the surface more than once)
    99.2 % of the rays' points lie within 1 cm of a 2,000-step march's first crossing; the rest pass over a crest
    thinner than a step.
  - On a general heightfield a feature thinner than a step (a sixteenth of the span along the ray) can be stepped over,
    and a later crossing is taken.
- **Off the heightfield, and without one:**
  - Off its rectangle the edges carry on (clamped, as the lift's).
  - Where the ray never meets the surface (it runs level, it rises from under it, the camera is under it) the field is
    read at the point's own x and z, the plane's rule where its ray runs level or away.
  - Without an anchor (never set, cleared, its heightfield destroyed) a field with the bit reads its plane, and frames
    with no anchored field run the passes they ran before, to the byte.
- **The passes:** variants, as the global cap's. A frame with an anchored field (a density, `ALONG_VIEW`, the bit, an
  anchor set) runs `production_volume_froxel_anchor.comp` (with the global cap
  `production_volume_froxel_global_cap_anchor.comp`) or `production_volume_analytic_anchor.frag`. The heightfield takes
  the froxel pass's seventh sampler (the records move to binding 7) and the analytic pass's sixth. The anchor's 32-byte
  block follows the pass's own block. Every other frame binds and pushes what it did; the 384 existing shader files are
  0.28.0's to the byte. The integrate and apply passes don't change: the grid carries the anchored density.
- **Views:** every view takes the one anchor along its own camera's rays.
- **The analytic tier:** per pixel in the analytic pass's variant. The `IN_VOLUMES` variants read the anchored fields
  from the grid at `LOW` and up, but at `ANALYTIC` on their plane. The heightfield would be their sixteenth slot (the
  lit particle with both shadow maps uses 15 of the 16 a stage has) and change the nine `_volumes` shaders' code for a
  tier CHIMERA doesn't run (it runs `LOW` and up).
- **Metal:** the three variants' MSL is generated and checked here (the froxel variant: textures and samplers 0 to 6,
  the records at buffer 1; the analytic one: 0 to 5). Their metallibs and the smoke on Metal are the Mac's to run.
- **Cost** (the renderer's cost log's `volume_ms` on this PC, the volumes bench with CHIMERA's two anchored fields over a
  lid nearly every froxel reads, paired with the same volumes on their plane, medians of 520 frames, one view / split):
  the Deck preset (`LOW`) +0.014 / +0.006 ms over 0.23 / 0.28; 1440p `MEDIUM` (CHIMERA's High) +0.013 / +0.001 over
  0.36 / 0.50; 4K `HIGH` (CHIMERA's Ultra) +0.025 / +0.025 over 0.73 / 1.16; 1440p `ANALYTIC` +0.104 / +0.108 over
  0.38 (every pixel searches). The whole frame moves within its noise. CPU: an O(1) setter and a 32-byte block a frame;
  the heightfield's lowest and highest are found once at its creation. No memory but the variants' pipelines.

### Alternatives

1. **A height channel in the field texture** (8 bits in b or a): no new binding, so the `IN_VOLUMES` variants would
   take it at `ANALYTIC` too. But 8-bit heights (8 cm steps over CHIMERA's 20 m), a scale and offset with no field to
   hold them, and the heights written again with every fog write. Rejected.
2. **A heightfield per field:** struct growth for nothing CHIMERA needs. Rejected.
3. **CHIMERA's warp on the GPU** (a compute pass per field and camera rewriting the texture): an extra pass, texture and
   history per field and view, and the warp's single-root assumption built in. Rejected.
4. **The SDF terrain:** sphere-tracing an SDF per froxel costs more, and CHIMERA doesn't use it. A host on an SDF
   terrain can bake its heights into a heightfield.
5. **Secant steps from the plane's point** (`fog_warp.rs`'s): fewer reads on a monotone sheet, but no bracket: on a
   general heightfield it can settle on a later crossing or leave the span. The even steps cost a fixed 21 reads.
6. **One search a froxel column** (all slices of a column share the ray; `groupshared` in the froxel pass): about 48
   times fewer searches at `MEDIUM`. Not needed at the measured cost; kept for later.
