/* A frame like Be The Bullet Hell v2's city at its Steam Deck preset, for measuring what a change costs the opaque
 * pass (RFC 0009 phase 2's follow-up: the static draws without a world-detail table must cost what 0.7.0's did).
 *
 * About 2,000 draws of instanced kit pieces (a wall slab with a grid of window frames, sills and ledges: 8 to 40
 * small boxes, 96 to 480 triangles a piece, 1 to 5 instances a draw), ~2.2 million triangles at 960x600 under a
 * soft sun shadow and 8 lamps, upscaled with FSR 1 to 1280x800, HBAO and FXAA; pattern 7 on the pieces. The GPU's
 * time comes from the core's cost log (BTBH_GPU_COST_LOG=1, set here): about every other frame is submitted in
 * pieces, and main_ms is the opaque pass alone.
 *
 * It uses only the public API, so it builds against an older release's header and library too (0.7.0's: compile
 * this file with that checkout's include directory and link its btbh_gpu library), which compares the cores.
 *
 * Environment:
 * - BTBH_FRAME_BENCH_DIRS: shader directories separated by '|', one hidden window each (default: the build's);
 *   their turns are interleaved, each round in another order.
 * - BTBH_FRAME_BENCH_ROUNDS (default 30), BTBH_FRAME_BENCH_FRAMES (frames a turn, default 8),
 *   BTBH_FRAME_BENCH_DRAWS (default 2000).
 * - BTBH_FRAME_BENCH_MODES (0.8.0 and later): one for every window, or one for all, separated by '|': none (the
 *   default), table (every piece's draw has a world-detail table of 8 entries over 16 512^2 layers; the slabs and
 *   ledges on entries 0..7, the frames and sills on 255, as v2's merged models carry their metal and frames),
 *   table-all (the frames on entry 3 too), table-none (every triangle on 255), table-off (a table without
 *   map_layers).
 * - RFC 0011's ring (0.10.0's bench; it builds against 0.9.0 too): a mode "ring" with '+' options adds, after the
 *   frame's draws and its ground, Be The Bullet Hell v2's outskirts ring as it measured it: 257 batches, a ground and
 *   128 building pieces, each a wall and its glass, every one a distinct custom mesh (24 to 144 vertices), in 8
 *   chunks of 16 pieces with a persistent instance buffer each (1 to 3 instances a piece), no sun shadow of their
 *   own. Options: +table (world detail on: the frame's draws and the ring's walls take the table of mode table, so
 *   the walls' static vertex shader differs from the glass's), +sorted (each chunk's walls, then its glass;
 *   otherwise a wall, its glass, the next wall: interleaved), +arena (the ring's meshes in the shared geometry
 *   buffers, BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS; ignored before 0.10.0), +noruns (BTBH_GPU_SCENE_RUNS=0 around this
 *   window's presents; nothing before 0.10.0), +one (every ring batch draws the first wall's mesh: v2's "one shared
 *   mesh").
 *   Every frame of a ring window alternates with the ring and without it (the frame's draws alone). The other modes
 *   take +noruns too, and +arena for the 32 kit pieces (table+noruns, table+arena), for the GPU's time.
 * - The radiance cascades (0.10.0's bench; it builds against 0.9.0 too): a mode with +rc turns them on as Be The
 *   Bullet Hell v2 runs them at night: additive, tier High over 256^2 texels of half a unit (+low: tier Low over 128^2
 *   of a unit), an occlusion field of 2 x 2 unit blocks on the 3 unit lots (0.385 to 3.535 high, v2's way: 0 inside,
 *   the distance to the nearest inside texel outside), every 10th draw glowing (a material source) and 32 disk
 *   emitters at 0.55. +tops sets RFC 0010's source_tops (emitters' top_above 0; ignored before 0.10.0). The cost
 *   log's rc_src_ms, rc_field_ms and rc_screen_ms time the cascades' passes (frame_bench_summary.py --group).
 * - RFC 0012's lift (0.11.0's bench): lift (every piece's draw lifted by a heightfield of 193 x 145 samples, one a
 *   unit, over the city: hills up to about 3 units), lift-keep (the same with KEEP_NORMALS), lift-flat (the same
 *   draws without a lift). In all three the pieces cast no shadow (a lifted batch casts none), so lift - lift-flat is
 *   what the lift costs. Before 0.11.0 lift and lift-keep draw as lift-flat.
 * - RFC 0013's smoke (0.11.0's bench): smoke-off, smoke-soft and smoke-lit add Be The Bullet Hell v2's burning fight to the
 *   frame: 170 puffs of a 2 x 2 atlas of 128-pixel cells (5 columns of 12 over fires, 110 low ones scattered), sorted
 *   far to near, straight alpha capped at 0.5, their discs about 5.6 % of the screen's height (printed: the share of
 *   the screen they cover, the deepest stack, the lights in reach of a puff), by 6 fire and 4 neon point lights and
 *   16 lamps (the frame's 8 and a second row: v2's High preset at night).
 *   smoke-soft draws them as v2 does before RFC 0013 (soft particles, unlit, a batch per cell and tilt: 10 draws),
 *   smoke-lit as one lit particle batch with the UV rect, a normal and thickness atlas, the soft fade and the
 *   transmission; smoke-off draws none (the same lights). The cost log's transparent_ms holds the distance pass and
 *   the puffs. Before 0.11.0 smoke-lit draws as smoke-off.
 * - RFC 0013 phase 2's particle shadow (0.14.0's bench): smoke-shadow is smoke-lit with the batch's
 *   BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW and particle_shadow 1 (the map pass, in shadow_ms, and the lit particles'
 *   read, in transparent_ms); smoke-ground with particle_shadow 2 (the ground's read too, in main_ms); +quarter the map
 *   at a quarter of the sun map's size instead of half. All 170 puffs draw into the map. Before 0.14.0 both draw as
 *   smoke-lit.
 * - BTBH_FRAME_BENCH_PRESET=high (0.14.0's bench): 1920 x 1080, rendered at that size (no upscaling), instead of the
 *   Deck preset's 960 x 600 upscaled to 1280 x 800. BTBH_FRAME_BENCH_SUN_MAP=<size>: the sun map's size (256 to 8192;
 *   default the renderer's 2048). BTBH_FRAME_BENCH_PRESET=4k (0.18.0's bench): Be The Bullet Hell v2's 4K High, 3840 x
 *   2160 from a 2560 x 1440 render (FSR 3 Quality, which replaces the anti-aliasing; FSR 1 where the device lacks it).
 *   BTBH_FRAME_BENCH_PRESET=4k-native (0.20.0's bench; or native4k, below): the same at render scale 1, 3840 x 2160
 *   through FSR 3; and 4k-plain: native 4K, 3840 x 2160 rendered at that size with no upscaler (the Deck preset's
 *   other settings).
 * - RFC 0018's distortion (0.18.0's bench): dist-none, dist-off, dist-typical and dist-worst add bloom (v2's 0.6: its
 *   frames run the HDR composite) and: dist-none nothing more; dist-off BTBH_GPU_SCENE_POST_DISTORTION with no source;
 *   dist-typical the flag and, each frame, 2 flat rings (radius 18, width 6, 16 px, chroma 0.3), 6 facing haze discs
 *   (radius 12, 2.5 px) and 4 facing lenses (radius 7, 8 px, chroma 0.5) over the middle of the city, 15 % of the
 *   frame; dist-worst a flat haze disc over the whole frame (radius 160, 2 px) and 20 overlapping flat rings (radius
 *   24, width 10, 18 px, chroma 0.3): 91 % of the frame, 1.8 layers on average. With BTBH_GPU_COST_PASSES=1 the pass frames give the source pass
 *   (distortion_ms) and the composite (composite_ms) apart. Before 0.18.0 the dist modes draw as dist-none.
 * - RFC 0020's cover and still ice (0.18.0's bench): cover-off, cover-bits, cover-full, cover-coarse and cover-ice add
 *   a river across the city (a lit strip on the ground, 200 x 12 units, Be The Bullet Hell v2's water material:
 *   roughness 0.07) and: cover-off nothing more; cover-bits BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 on every kit piece and
 *   the ground, no layer set (the cover off); cover-full the bit and a snow layer (v2's starting values: amount 0.8,
 *   slope 55, edge 6, noise 14 degrees at 1.6 cells a unit, bump 0.4); cover-coarse the same with
 *   BTBH_GPU_SCENE_COVER_LAYER_COARSE; cover-ice the river as still ice (frost 0.35, the other parameters their
 *   defaults) and no cover. Before 0.18.0 they all draw as cover-off. 0.19.1's options for cover-full and
 *   cover-coarse, to take COARSE's saving apart: +tiny (amount 0.001, no noise: every covered face draws with the
 *   cover variant and leaves at its early-out, the variant's fixed cost), +nobump (bump 0: no relief), +nonoise
 *   (edge_noise_degrees 0: no noise at all, a clean line), +walls (amount 0.25: level faces only, so the roofs and the
 *   ground take it and the walls leave early).
 * - RFC 0021's reflections (0.20.0's bench), options for any mode (usually cover-off, for its river): +ssr turns on Be The
 *   Bullet Hell v2's screen-space reflections (its day's intensity 5, max roughness 0.35, reach 24, thickness 0.6,
 *   SSR_SURFACE_REFLECTIVITY and SSR_FACING_HITS); with it +floor leaves nothing glossy enough (max roughness 0.0001:
 *   the pass's fixed part) and +half traces them at half size (BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION; nothing before
 *   0.20.0). +glass makes every fourth piece's draw v2's window glass (pattern 5, roughness 0.19 of the noise ORM),
 *   +wet adds v2's rain (surface_wetness 1, the ground v2's paving, pattern 4, with its puddles), +smooth drops the
 *   pieces' noise ORM (matte walls as v2's kit; the glass 0.12 everywhere), +split draws two views of cameras 40 units
 *   apart, split down the middle (btbh_gpu_window_scene_present_views, as BTBH_FRAME_BENCH_VIEWS=2 below but with its
 *   own cameras; for its window it wins over VIEWS), with FSR 1 (none when the render is the output) and SMAA medium
 *   where the preset has FSR 3, as v2's split runs. The cost log's pass frames time the reflections in ssr_ms (and
 *   since 0.21.0 its split frames too, as their ssr group, apart from ssao_ms).
 *   BTBH_FRAME_BENCH_PRESET=native4k: 4k-native's other name, 3840 x 2160 from a 3840 x 2160 render (FSR 3 at scale
 *   1); =1440p: 2560 x 1440 rendered at that size (no upscale), SMAA medium. In the build tree,
 *   BTBH_FRAME_BENCH_DUMP=<dir> also writes, after the timed rounds, each window's last two frames of 40 (still
 *   camera; w<n>p_<mode>.png then w<n>_<mode>.png, '+' as '_'): FSR 3's frame-to-frame change.
 * - RFC 0021 phase 2's scene (0.22.0's bench): +kaiju adds Be The Bullet Hell v2's kaiju effects in miniature: 24 gold
 *   and 8 red emissive cubes (emission 8 and 10, 0.8 to 1.6 units) circling low over the river and the street (radius 3
 *   to 11, 0.5 to 3.5 units up, 0.5 to 1.4 radians a second at 60 frames a second, each frame a step: the windows stay in
 *   step), a gold point light at their middle and their motions for FSR 3 (temporal_instance_motions); it sinks the
 *   pieces within 16 units of the effects' middle (a plaza, as round v2's kaiju) and every batch's surface_time follows
 *   the frames (the water's waves, the rain's rings). +night turns the sun and the sky down (0.08 and 0.05); +rain sets
 *   the lighting's rain to 1; +close puts the camera at v2's scale (about 76 render pixels a unit at a 1440-line render:
 *   from (0, 14, 23) at (0, 0, 9), the effects' middle; with +split the two views' cameras 4 units apart); +pan moves the
 *   camera along x (8 units each way over 240 frames, 2 with +close). v2's rain under the kaiju:
 *   none+wet+smooth+glass+kaiju+night+rain+close. In the build tree BTBH_FRAME_BENCH_DUMP_SEQ=<n> dumps the last n of the
 *   40 dump frames instead of two (w<n>_f<k>_<mode>.png; tools/frame_bench_flicker.py measures their sparkle) and
 *   BTBH_FRAME_BENCH_DUMP_CROP=x,y,w,h crops them (output pixels).
 * - The sun's filters (0.23.0's bench), options for any mode: +tent draws the sun's shadow with the tent filter (Be The
 *   Bullet Hell v2's Low preset's) instead of the soft one, +pcf with BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF (the tent
 *   through comparison taps; +tent before 0.23.0), +wide at softness 2 (v2's night: the tent's radius 3 texels, 9 taps
 *   with +pcf) instead of 1. With BTBH_FRAME_BENCH_SUN_MAP=1024, v2's Low sun map. main_ms holds the difference.
 * - The lean scene shaders (0.24.0's bench, RFC 0022), an option for any mode: +lean sets
 *   BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS in the window's post (every present): the lit batches draw
 *   with production_model_lean.frag (the sun's shadow on, as the modes have it). Before 0.24.0 it draws as without it.
 *   main_ms holds the difference; the cost log's lines end with tier=lean. With +lean, +lamps (0.36.0's bench, RFC 0032
 *   phase 1a) sets BTBH_GPU_SCENE_POST_LEAN_LAMPS too: the lean files light the frame's lamps and point lights (capped,
 *   unshadowed) instead of leaving them out; the cost log's lines end with lamps=lean. Before 0.36.0 it draws as +lean.
 *   Since 0.38.0 (RFC 0033 phase 1a) a frame that lights nothing the twins draw (no lamp or point light lit, and no
 *   window_glow with a lamp lens batch among its batches) draws the plain files, its lines ending with lamps=idle;
 *   BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT=0 draws the twins anyway, as 0.36.0 did. The frame has no lamp lens batch
 *   without +lens, so the light modes' window_glow lights nothing there (with BTBH_FRAME_BENCH_LAMPS=0: lamps=idle).
 *   +lens (0.38.0's bench, an option for any mode) makes every 16th draw a lamp lens (pattern 6, Be The Bullet Hell
 *   v2's shop signs) and sets window_glow to at least 0.3 (v2's storm by day): with +lean+lamps,
 *   BTBH_FRAME_BENCH_LAMPS=0 and no point lights (not the smoke modes), the lens's glow alone lights the frame, the
 *   lens draws take the twins, the rest the plain files, and the lines end with lamps=glow (the R8 timings' glow
 *   case). Before 0.38.0 it only adds the lens pieces and the glow.
 * - The opaque pass's target sets (0.36.0's bench, RFC 0032 phase 2), options for any mode: +contact sets the HBAO's
 *   contact mode (ssao_contact 1, Be The Bullet Hell v2's High; the opaque pass then writes 3 colour targets instead of
 *   the HBAO's 4), +alltargets sets BTBH_GPU_SCENE_READ_TARGETS=0 around this window's presents (all 5 targets, as
 *   0.35.0 wrote them). main_ms holds the difference. Before 0.36.0 +alltargets changes nothing. For RFC 0032's lean
 *   files, also for any mode: +noao turns the HBAO off (the opaque pass into the colour target alone); +spot turns the
 *   sun's shadow off and draws the kaiju's spot share over the whole city instead (the spot's map through the sun map's
 *   view, orthographic, its occluders taking 0.8 of the sun's light: BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY), so a lean
 *   frame draws production_model_lean_spot.frag into one target (+noao) or, since 0.36.0,
 *   production_model_lean_spot_targets.frag into the AO's (before 0.36.0 production_model_lean_unshadowed.frag);
 *   BTBH_FRAME_BENCH_LAMPS=<n> (0 to 16, default 8): the frame's lamps, the 8 and then a second row (v2's Medium 12).
 * - The light factor (0.11.0's bench): light-off, light and light-mixed light the frame's draws as Be The Bullet Hell
 *   v2's lit kit at night: every piece's draw glows (emission 1.5) and every fourth is glass (pattern 5, half its
 *   panes lit, under window_glow 1.5) instead of pattern 7. light flags every draw with
 *   BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR at custom x 1 (the same pixels as light-off: light - light-off is what
 *   the flag costs); light-mixed at 1, 0.5 and 0 by instance (a district going dark). Before 0.11.0 both draw as
 *   light-off.
 * - The phone TAAU (0.27.0's bench, BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE): BTBH_FRAME_BENCH_PRESET=4k-half (3840 x 2160
 *   from 1920 x 1080) and deck-half (1280 x 800 from 640 x 400): render scale 50 % through FSR 3 with the HBAO off, Be
 *   The Bullet Hell v2's phone Low post (Round 8's diagnostic presets). Window options for any preset: +linear puts
 *   LINEAR in the preset's upscale, +taau the phone TAAU (its default: the silhouette pass of the largest moving body),
 *   +taau_all with BTBH_GPU_SCENE_TAAU_MOVING_ALL, +taau_box with BTBH_GPU_SCENE_TAAU_MOVING_BOXES, +taau_box_all with
 *   both; each turns the anti-aliasing off (as FSR 3 does), and with +kaiju gives the mode the cubes' motions. The pass
 *   frames (BTBH_GPU_COST_PASSES=1) time its taau_moving and taau_resolve steps.
 * - 0.27.1's fire (the soft fade on the fast unlit shader, BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE): fire-off, fire and
 *   fire-soft add Be The Bullet Hell v2's flames: 600 unlit premultiplied cards (12 fires of 50 in a ring 5 units round
 *   the camera's target, billboards 0.4 to 1.2 units, their feet in the street), 4 batches of a 4-cell atlas (v2's fire
 *   texture's cells), each far to near; fire-soft sets the bit on them (a fade of 0.6, v2's smoke's), fire draws them
 *   without it, fire-off draws none. +dist adds one small SOFT_PARTICLE card in every window, so that the distance pass
 *   runs in all three (fire-soft - fire is then the fade's own per-fragment cost). Printed: the share of the render the
 *   cards' quads cover (once, 3 and 10 deep), the deepest stack and their fragments, before the depth test. The cost
 *   log's transparent_ms holds the distance pass and the cards. With +close the cards are at v2's scale (about 76
 *   render pixels a unit at 1440 lines); +plaza clears +kaiju's plaza round them (the pieces within 16 units sunk out
 *   of sight), so that no building hides them. Before 0.27.1 fire-soft draws as fire.
 * - 0.28.0's FX cards (RFC 0026, BTBH_GPU_SCENE_SURFACE_FX_CARD): fx-off, fx-plain, fx-layers, fx, fx-polar and fx-lean
 *   add Be The Bullet Hell v2's shots as billboards round the camera's target (a disc 7 units round it, 0.3 to 2 units
 *   up), by default the crowd: 1,500 cards of 2,000 render pixels each at the 4k preset (v2's 4K High, 2560 x 1440
 *   rendered: v2's 76.8 render pixels a cell at +close), with +near 300 cards of 6,000; every card sized by its distance
 *   so that it covers that many pixels at 1440 lines (other presets scale with their pixels), one batch far to near.
 *   fx-plain draws them as fast unlit premultiplied cards (a 2 x 2 atlas of 128-pixel comets), fx-layers as v2's style
 *   today (per shot a body card and a core card at 28 % of its area, two batches), fx as one FX card each (a 2 x 2 atlas:
 *   r the shape, g a tiling noise, a the coverage; a 64 x 16 ramp; two frames blended, the noise scrolled tailward and
 *   offset by a w per card, erosion with a band), fx-polar the same with the polar mapping, fx-lean the same with
 *   BTBH_GPU_SCENE_POST_LEAN_FX_CARDS; fx-off draws none. fx - fx-plain is the FX card's extra cost (v2's bars), fx -
 *   fx-layers the net against today's look. Printed: the cards' fragments (their quads before the depth test) and per
 *   card. The cost log's transparent_ms holds them. Use +close (v2's camera scale) and +plaza (no building hides them).
 *   Before 0.28.0 fx, fx-polar and fx-lean draw nothing (as fx-off).
 * - BTBH_FRAME_BENCH_CPU=1: no cost log; after each present a line "BENCH cpu <window> <round> ring=<0|1>
 *   prepare=<ms> shadow=<ms> geometry=<ms> present=<ms> draws=<n>" with the scene report's CPU fields and the
 *   present call's wall clock (tools/frame_bench_cpu.py summarises them). Since 0.19.0's bench (RFC 0011 phase 2's
 *   submit-cost measurement) the line goes after the canvas present and adds upload=, acquire= and post= (the report's
 *   other CPU fields) and canvas= (the canvas present's wall clock, which submits the frame).
 * - BTBH_FRAME_BENCH_SUBMIT=1 (0.19.0's bench, with BTBH_FRAME_BENCH_CPU=1): each window's frame telemetry on
 *   (btbh_gpu_window_set_frame_telemetry_enabled), and after each canvas present the bench waits for the frame's fence
 *   (btbh_gpu_window_finish_frame_telemetry, outside every timed span), so every frame starts with the GPU idle. The
 *   line adds submit= (SDL_SubmitGPUCommandBufferAndAcquireFence's wall clock: vkEndCommandBuffer, vkQueueSubmit and
 *   SDL's clean-up of finished command buffers; a hidden window presents nothing) and gpu= (the fence's completion,
 *   from the submit's start: the GPU's frame, since the GPU starts idle).
 * - The kit (0.19.0's bench, RFC 0011 phase 2 and RFC 0016): a mode "kit<k>" with '+' options replaces the frame's
 *   draws by BTBH_FRAME_BENCH_INSTANCES (default 6000) instances of the 32 kit pieces in a fixed order, piece after
 *   piece (each piece's instances on random lots, the same for every k), cut into draws of k instances each (kit1:
 *   6,000 draws; kit4: 1,504; kit32: 192), then the ground. The GPU gets the same triangles in the same order whatever
 *   k is, so differences between k are what a draw costs (tools/frame_bench_kit.py pairs the windows round by round).
 *   One material, so every draw after the first continues a run; options:
 *   +table (the world-detail table of mode table), +arena (the pieces in the shared geometry buffers), +mat2 (every
 *   other draw's roughness 0.72: every draw starts a run), +noshadow (the kit casts no sun or spot shadow, as most of
 *   v2's kit), +noruns, +groundfirst (the ground before the kit), +f2b (the opaque sort front to back,
 *   BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK; the kit's draws are movable), and RFC 0016's emulated prepass: +pre (each
 *   opaque draw first as a cheap copy, unlit, untextured, casting nothing, all copies before every original; the
 *   originals then draw with depth LESS_EQUAL and shade only what is in front: an upper bound of a depth prepass's
 *   cost, as the copies still shade and write the colour targets), +preonly (the copies alone). And (0.20.0's bench)
 *   RFC 0016's real one: +prepass (BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS on every kit draw, the ground without it;
 *   the cost log's prepass_ms is the depth-only pass, main_ms the opaque pass after it; nothing before 0.20.0).
 * - BTBH_FRAME_BENCH_VIEWS=2 (0.19.0's bench; 0.16.0 and later): every window presents two views
 *   (btbh_gpu_window_scene_present_views), Be The Bullet Hell v2's co-op split: two cameras 16 units apart, the frame
 *   split vertically at its middle, every batch drawn in both views (no culling by view). Two views run FSR 1 and no
 *   cascades. "BENCH views <n>" follows the preset line. A window with +split (above) draws through the same present
 *   path with that option's cameras (40 units apart) and its upscaler and SMAA instead.
 * - BTBH_FRAME_BENCH_SAMPLE=<hz> (0.19.0's bench, Windows): a sampling profiler (Tests/btbh_gpu_bench_sampler.h) over
 *   each timed frame's scene and canvas presents, tagged by window; its tables follow "BENCH done". Build with /Zi and
 *   /DEBUG and BTBH_SDL_DEBUG_INFO=ON for names. The sampled run's timings mean nothing.
 * - BTBH_FRAME_BENCH_OVERDRAW=1 (0.19.0's bench, RFC 0016): no frames; for each window, the opaque draws' triangles
 *   rasterised on the CPU at the render size from the camera (back faces culled, pixel centres, depth LESS), printing
 *   "BENCH overdraw ..." lines: the pixels covered, the fragments rasterised (depth complexity) and the fragments that
 *   pass the depth test (an exact per-pixel early-Z) in the submitted order, in instances sorted front to back and
 *   back to front, and in the renderer's front-to-back sort of the batches; with 2x2 quads (the lanes a GPU shades:
 *   four for each quad a triangle reaches with a passing fragment), and after a depth prepass (a depth-equal pass).
 *
 * Output: "BENCH window <n> <directory> ..." per window, "BENCH turn <window> <round>" before each turn, then the
 * core's "BTBH_GPU_COST gpu_ms=... split=1 ... main_ms=..." lines (split=0: the whole frame). tools/
 * frame_bench_summary.py pairs each window's turns with the first window's in the same round, skips each turn's
 * first frames and drops rounds another process slowed. With no device it is skipped (77). */
#include "btbh_gpu/btbh_gpu.h"
#if defined(BTBH_FRAME_BENCH_INTERNAL)
/* (BTBH_FRAME_BENCH_DUMP reads the frame back through the core's texture and SDL's GPU calls: the build tree's bench
   only. A bench built against an older release's header leaves it out.) */
#include "btbh_gpu_internal.h"
#include <SDL3/SDL_gpu.h>
#endif

#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "btbh_gpu_bench_sampler.h"

#define BENCH_SKIP 77
/* The Deck preset's sizes; BTBH_FRAME_BENCH_PRESET=high takes 1920 x 1080 for both. */
static uint32_t BENCH_WIDTH = 1280u;
static uint32_t BENCH_HEIGHT = 800u;
static uint32_t BENCH_RENDER_WIDTH = 960u;
static uint32_t BENCH_RENDER_HEIGHT = 600u;
#define BENCH_MAX_RENDER_PIXELS (3840u * 2160u)
#define BENCH_PIECES 32u
#define BENCH_MAX_WINDOWS 10u
#define BENCH_FLOATS 24u
#define RING_CHUNKS 8u
#define RING_CHUNK_PIECES 16u
#define RING_PIECES (RING_CHUNKS * RING_CHUNK_PIECES)
#define RING_MESHES (2u * RING_PIECES + 1u)
#define RING_CHUNK_INSTANCES (3u * RING_CHUNK_PIECES)
#define BENCH_RC_EMITTERS 32u
#define BENCH_RC_FIELD 256u

#if defined(__APPLE__)
#define BENCH_SHADER_EXTENSION ".metallib"
#define BENCH_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_METALLIB
#define BENCH_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define BENCH_SHADER_EXTENSION ".spv"
#define BENCH_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_SPIRV
#define BENCH_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

static const char *const scene_shader_names[11] = {
    "production_model.vert",
    "production_animated_model.vert",
    "production_shadow_fast.vert",
    "production_shadow_fast.frag",
    "production_shadow.vert",
    "production_animated_shadow.vert",
    "production_shadow.frag",
    "production_model.frag",
    "production_model_unshadowed.frag",
    "production_post.vert",
    "production_post.frag",
};

static const char *const canvas_shader_names[3] = {
    "production_canvas.vert",
    "production_canvas.frag",
    "production_canvas_textured.frag",
};

typedef struct BenchRing {
    bool enabled;
    bool table;
    bool sorted;
    bool arena;
    bool runs_off;
    bool one;
    BTBHGPUCustomMesh *meshes[RING_MESHES];   /* walls, then glass, then the ground */
    BTBHGPUInstanceBuffer *chunks[RING_CHUNKS + 1u];
    uint32_t batch_count;
} BenchRing;

/* The kit mode (0.19.0's bench): k instances a draw over a fixed instance set. */
typedef struct BenchKit {
    bool enabled;
    uint32_t per_draw;
    uint32_t instances;
    bool table;
    bool mat2;
    bool no_shadow;
    bool ground_first;
    bool f2b;
    bool pre;
    bool pre_only;
    bool prepass;              /* RFC 0016's depth prepass: the bit on every kit draw (not the ground) */
    uint32_t pre_count;        /* the batches before the originals: the emulated prepass's copies */
    uint32_t original_count;   /* the originals (with +pre after the copies; with +preonly 0) */
} BenchKit;

/* A mesh's positions and indices kept on the CPU, for the overdraw count. */
typedef struct BenchMeshCopy {
    float *positions;          /* 3 floats a vertex */
    uint32_t vertex_count;
    uint32_t *indices;
    uint32_t index_count;
    float centre[3];           /* of its bounds */
} BenchMeshCopy;

#define SMOKE_PUFFS 170u
#define SMOKE_COLUMNS 5u
#define SMOKE_COLUMN_PUFFS 12u
#define SMOKE_LIGHTS 6u
#define SMOKE_NEON 4u
/* 0.27.1's fire: FIRE_SPOTS fires of FIRE_SPOT_CARDS cards. */
#define FIRE_SPOTS 12u
#define FIRE_SPOT_CARDS 50u
#define FIRE_CARDS (FIRE_SPOTS * FIRE_SPOT_CARDS)
/* 0.28.0's FX cards: the crowd's cards and +near's, and their pixels each at 1440 render lines. */
#define FX_CROWD_CARDS 1500u
#define FX_NEAR_CARDS 300u
#define FX_CROWD_PIXELS 2000.0f
#define FX_NEAR_PIXELS 6000.0f
/* RFC 0021 phase 2 (0.22.0's bench): +kaiju's cubes. */
#define KAIJU_GOLD 24u
#define KAIJU_RED 8u

typedef struct BenchWindow {
    BTBHGPUWindow *window;
    char mode[160];
    /* RFC 0013's smoke: 0 none, 1 smoke-off, 2 smoke-soft, 3 smoke-lit, 4 smoke-shadow, 5 smoke-ground. */
    int smoke;
    /* RFC 0013 phase 2: +quarter, the particle transmittance map at a quarter of the sun map's size. */
    bool smoke_quarter;
    /* 0.27.1's fire: 0 none, 1 fire-off, 2 fire, 3 fire-soft; +dist (a soft particle in every window); its atlas. */
    int fire;
    bool fire_distance;
    bool plaza;
    BTBHGPUTexture *fire_atlas;
    /* 0.28.0's FX cards (RFC 0026): 0 none, 1 fx-off, 2 fx-plain, 3 fx-layers, 4 fx, 5 fx-polar, 6 fx-lean; +near; the
       FX atlas and its ramp, and the plain cards' atlas. */
    int fx;
    bool fx_near;
    BTBHGPUTexture *fx_atlas;
    BTBHGPUTexture *fx_ramp;
    BTBHGPUTexture *fx_plain_atlas;
    /* The light factor: 0 none, 1 light-off, 2 light, 3 light-mixed. */
    int light;
    /* RFC 0018's distortion: 0 none, 1 dist-none (bloom), 2 dist-off (and the flag), 3 dist-typical, 4 dist-worst. */
    int distortion;
    /* RFC 0020's cover: 0 none, 1 cover-off (the river), 2 cover-full, 3 cover-coarse, 4 cover-ice, 5 cover-bits. */
    int cover;
    /* RFC 0021: v2's reflections (+ssr), glass on a quarter of the pieces (+glass), the rain (+wet), traced at half
       size (+half), two views (+split). */
    bool ssr;
    bool ssr_glass;
    bool ssr_wet;
    bool ssr_half;
    bool split;
    /* RFC 0021 phase 2 (0.22.0's bench): +kaiju's cubes (their mesh, first instance, the frame they are at, the motions
       FSR 3 takes), +pan and +close. */
    bool kaiju;
    bool pan;
    bool close;
    BTBHGPUCustomMesh *cube;
    uint32_t kaiju_first;
    uint32_t anim_frame;
    float *motions;
    BTBHGPUCustomMesh *river;
    BTBHGPUTexture *smoke_atlas;
    BTBHGPUTexture *smoke_normals;
    BTBHGPUCustomMesh *puff;
    BenchRing ring;
    BenchKit kit;
    BenchMeshCopy piece_copies[BENCH_PIECES];
    BenchMeshCopy ground_copy;
    bool rc;
    bool rc_low;
    bool rc_tops;
    float *occlusion;
    BTBHGPUSceneRadianceEmitter emitters[BENCH_RC_EMITTERS];
    char scene_shaders[11][1024];
    char canvas_shaders[3][1024];
    BTBHGPUCustomMesh *pieces[BENCH_PIECES];
    BTBHGPUCustomMesh *ground;
    BTBHGPUTexture *albedo;
    BTBHGPUTexture *normal;
    BTBHGPUTexture *orm;
#if defined(BTBH_GPU_SCENE_HAS_WORLD_DETAIL_TABLE)
    BTBHGPUTexture *maps;
    BTBHGPUSceneWorldDetailTable table;
    BTBHGPUSceneWorldDetailTableEntry entries[8];
#endif
#if defined(BTBH_GPU_SCENE_HAS_HEIGHT_LIFT)
    BTBHGPUTexture *field;
    BTBHGPUSceneHeightLift lift;
#endif
    float *instances;
    uint32_t instance_count;
    BTBHGPUSceneGeometryBatch *batches;
    uint32_t batch_count;
    uint64_t triangles;
} BenchWindow;

static uint32_t bench_random(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8u;
}

static float bench_unit(uint32_t *state) {
    return (float)(bench_random(state) & 0xffffu) / 65535.0f;
}

static int bench_env_int(const char *name, int fallback, int low, int high) {
    const char *text = SDL_getenv(name);
    const int value = text != NULL && text[0] != 0 ? atoi(text) : fallback;
    return value < low ? low : (value > high ? high : value);
}

/* The `index`th of a '|'-separated list (the last one past its end), or `fallback`. */
static void bench_list_item(const char *list, uint32_t index, const char *fallback, char *out, size_t capacity) {
    if (list == NULL || list[0] == 0) {
        (void)snprintf(out, capacity, "%s", fallback);
        return;
    }
    const char *at = list;
    for (uint32_t skipped = 0u; skipped < index; ++skipped) {
        const char *bar = strchr(at, '|');
        if (bar == NULL) {
            break;
        }
        at = bar + 1;
    }
    const char *end = strchr(at, '|');
    const size_t length = end != NULL ? (size_t)(end - at) : strlen(at);
    (void)snprintf(out, capacity, "%.*s", (int)length, at);
}

static void multiply(const float a[16], const float b[16], float out[16]) {
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += a[k * 4 + row] * b[column * 4 + k];
            }
            out[column * 4 + row] = sum;
        }
    }
}

static void normalize3(float v[3]) {
    const float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    v[0] /= length;
    v[1] /= length;
    v[2] /= length;
}

static void cross3(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static float dot3(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

typedef struct BenchCamera {
    float view_projection[16];
    float right[3];
    float up[3];
    float position[3];
} BenchCamera;

static bool bench_cpu_mode;
/* BTBH_FRAME_BENCH_SUBMIT=1: frame telemetry on, each frame's fence waited for after its canvas present. */
static bool bench_submit_mode;
/* Two views, one present path (btbh_gpu_window_scene_present_views) with either pair of cameras:
   BTBH_FRAME_BENCH_VIEWS=2 gives every window the co-op split's (16 units apart); a window's +split (RFC 0021) v2's
   split's (40 units apart), which wins over VIEWS for that window. */
static uint32_t bench_view_count = 1u;
static BenchCamera bench_view_cameras[2];
static BenchCamera bench_split_cameras[2];
/* BTBH_FRAME_BENCH_SAMPLE: the sampler runs. */
static bool bench_sampling;

/* Column-major, right-handed, depth 0..1 (the renderer's convention). */
static BenchCamera look_at(const float eye[3], const float centre[3], float fov_y, float aspect) {
    BenchCamera camera;
    memset(&camera, 0, sizeof(camera));
    const float near_plane = 1.0f;
    const float far_plane = 400.0f;
    float forward[3] = { centre[0] - eye[0], centre[1] - eye[1], centre[2] - eye[2] };
    normalize3(forward);
    const float world_up[3] = { 0.0f, 1.0f, 0.0f };
    float side[3];
    cross3(forward, world_up, side);
    normalize3(side);
    float up[3];
    cross3(side, forward, up);
    const float view[16] = {
        side[0], up[0], -forward[0], 0.0f,
        side[1], up[1], -forward[1], 0.0f,
        side[2], up[2], -forward[2], 0.0f,
        -dot3(eye, side), -dot3(eye, up), dot3(eye, forward), 1.0f,
    };
    const float h = 1.0f / tanf(0.5f * fov_y);
    const float r = far_plane / (near_plane - far_plane);
    const float projection[16] = {
        h / aspect, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * near_plane, 0.0f,
    };
    multiply(projection, view, camera.view_projection);
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(camera.position));
    return camera;
}

/* One of two views' cameras: the camera at `eye` looking at `centre`, both moved `shift` along x (the same angle and
   lens; the window's aspect). */
static BenchCamera shifted_camera(const float eye[3], const float centre[3], float shift) {
    const float moved_eye[3] = { eye[0] + shift, eye[1], eye[2] };
    const float moved_centre[3] = { centre[0] + shift, centre[1], centre[2] };
    return look_at(moved_eye, moved_centre, 0.9f, (float)BENCH_WIDTH / (float)BENCH_HEIGHT);
}

/* An axis-aligned box (centre, half sizes), 24 vertices and 36 indices, its outsides front faces; every vertex's
   joints.x (BTBH_GPU_CUSTOM_MESH_DETAIL_INDEX_FLOAT from 0.8.0) is `index`. */
static void add_box(float *vertices, uint32_t *vertex_count, uint32_t *indices, uint32_t *index_count,
    const float centre[3], const float half[3], float index) {
    static const float faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 },
    };
    for (uint32_t face = 0u; face < 6u; ++face) {
        const float *n = faces[face];
        const float u[3] = { n[1], n[2], n[0] };
        float v[3];
        cross3(n, u, v);
        const uint32_t base = *vertex_count;
        for (uint32_t corner = 0u; corner < 4u; ++corner) {
            const float su = (corner == 1u || corner == 2u) ? 1.0f : -1.0f;
            const float sv = corner >= 2u ? 1.0f : -1.0f;
            float *vertex = &vertices[(size_t)(*vertex_count) * BENCH_FLOATS];
            memset(vertex, 0, BENCH_FLOATS * sizeof(float));
            for (int axis = 0; axis < 3; ++axis) {
                vertex[axis] = centre[axis] + half[axis] * (n[axis] + su * u[axis] + sv * v[axis]);
                vertex[3 + axis] = n[axis];
                vertex[8 + axis] = u[axis];
            }
            vertex[6] = 0.5f * su + 0.5f;
            vertex[7] = 0.5f * sv + 0.5f;
            vertex[11] = 1.0f;
            for (int channel = 12; channel < 16; ++channel) {
                vertex[channel] = 1.0f;
            }
            vertex[16] = index;
            vertex[20] = 1.0f;
            *vertex_count += 1u;
        }
        const uint32_t wound[6] = { base, base + 2u, base + 1u, base, base + 3u, base + 2u };
        memcpy(&indices[*index_count], wound, sizeof(wound));
        *index_count += 6u;
    }
}

static uint32_t piece_columns(uint32_t piece) {
    return 2u + piece % 4u;
}

static uint32_t piece_rows(uint32_t piece) {
    return 2u + (piece / 4u) % 5u;
}

static uint32_t piece_boxes(uint32_t piece) {
    return 1u + piece_columns(piece) * piece_rows(piece) * 2u + piece_rows(piece);
}

static BTBHGPUCustomMesh *bench_mesh(BTBHGPUWindow *window, const float *vertices, uint32_t vertex_count,
    const uint32_t *indices, uint32_t index_count, bool arena);

/* Keeps a mesh's positions and indices (BENCH_FLOATS a vertex, the position first) for the overdraw count. */
static void keep_copy(BenchMeshCopy *copy, const float *vertices, uint32_t vertex_count, const uint32_t *indices,
    uint32_t index_count) {
    copy->positions = malloc((size_t)vertex_count * 3u * sizeof(float));
    copy->indices = malloc((size_t)index_count * sizeof(uint32_t));
    if (copy->positions == NULL || copy->indices == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    float low[3] = { 1.0e30f, 1.0e30f, 1.0e30f };
    float high[3] = { -1.0e30f, -1.0e30f, -1.0e30f };
    for (uint32_t vertex = 0u; vertex < vertex_count; ++vertex) {
        for (int axis = 0; axis < 3; ++axis) {
            const float value = vertices[(size_t)vertex * BENCH_FLOATS + (size_t)axis];
            copy->positions[(size_t)vertex * 3u + (size_t)axis] = value;
            low[axis] = fminf(low[axis], value);
            high[axis] = fmaxf(high[axis], value);
        }
    }
    for (int axis = 0; axis < 3; ++axis) {
        copy->centre[axis] = 0.5f * (low[axis] + high[axis]);
    }
    memcpy(copy->indices, indices, (size_t)index_count * sizeof(uint32_t));
    copy->vertex_count = vertex_count;
    copy->index_count = index_count;
}

/* Kit piece p: a wall slab and its ledges on class p % 8 (or on `frame_index` with `all_frame`), a frame and a sill
   per window on `frame_index`; `arena`: in the shared geometry buffers (from 0.10.0); `copy`: its CPU copy. */
static BTBHGPUCustomMesh *make_piece(BTBHGPUWindow *window, uint32_t piece, float frame_index, bool all_frame,
    bool arena, BenchMeshCopy *copy) {
    const uint32_t columns = piece_columns(piece);
    const uint32_t rows = piece_rows(piece);
    const uint32_t boxes = piece_boxes(piece);
    float *vertices = calloc((size_t)boxes * 24u * BENCH_FLOATS, sizeof(float));
    uint32_t *indices = calloc((size_t)boxes * 36u, sizeof(uint32_t));
    if (vertices == NULL || indices == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    uint32_t vertex_count = 0u;
    uint32_t index_count = 0u;
    const float width = 2.0f;
    const float height = 3.0f;
    const float wall_index = all_frame ? frame_index : (float)(piece % 8u);
    const float slab_centre[3] = { 0.0f, 0.5f * height, 0.0f };
    const float slab_half[3] = { 0.5f * width, 0.5f * height, 0.15f };
    add_box(vertices, &vertex_count, indices, &index_count, slab_centre, slab_half, wall_index);
    for (uint32_t row = 0u; row < rows; ++row) {
        const float y = height * ((float)row + 0.5f) / (float)rows;
        for (uint32_t column = 0u; column < columns; ++column) {
            const float x = -0.5f * width + width * ((float)column + 0.5f) / (float)columns;
            const float frame_centre[3] = { x, y, 0.17f };
            const float frame_half[3] = { 0.3f * width / (float)columns, 0.3f * height / (float)rows, 0.03f };
            add_box(vertices, &vertex_count, indices, &index_count, frame_centre, frame_half, frame_index);
            const float sill_centre[3] = { x, y - 0.33f * height / (float)rows, 0.2f };
            const float sill_half[3] = { 0.34f * width / (float)columns, 0.02f, 0.06f };
            add_box(vertices, &vertex_count, indices, &index_count, sill_centre, sill_half, frame_index);
        }
        const float ledge_centre[3] = { 0.0f, y + 0.45f * height / (float)rows, 0.2f };
        const float ledge_half[3] = { 0.5f * width, 0.03f, 0.05f };
        add_box(vertices, &vertex_count, indices, &index_count, ledge_centre, ledge_half, wall_index);
    }
    BTBHGPUCustomMesh *mesh = bench_mesh(window, vertices, vertex_count, indices, index_count, arena);
    keep_copy(copy, vertices, vertex_count, indices, index_count);
    free(vertices);
    free(indices);
    return mesh;
}

static uint8_t *noise_pixels(uint32_t size, uint32_t seed) {
    uint8_t *pixels = malloc((size_t)size * size * 4u);
    if (pixels == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    uint32_t state = seed;
    for (size_t i = 0u; i < (size_t)size * size * 4u; ++i) {
        pixels[i] = (i % 4u) == 3u ? 255u : (uint8_t)(96u + bench_random(&state) % 128u);
    }
    return pixels;
}

static BTBHGPUTexture *noise_texture(BTBHGPUWindow *window, uint32_t seed, BTBHGPUTextureColorSpace color_space) {
    uint8_t *pixels = noise_pixels(256u, seed);
    BTBHGPUTextureReport report;
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, 256u, 256u, 1u,
        BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT, color_space, &report);
    free(pixels);
    if (texture == NULL) {
        fprintf(stderr, "texture: %s\n", report.message);
        exit(1);
    }
    return texture;
}

static void fill_batch(BTBHGPUSceneGeometryBatch *batch, BTBHGPUCustomMesh *mesh, uint32_t first, uint32_t count) {
    memset(batch, 0, sizeof(*batch));
    batch->kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch->custom_mesh = mesh;
    batch->material_slot = -1;
    batch->first_instance = first;
    batch->instance_count = count;
    batch->albedo_red = 255u;
    batch->albedo_green = 255u;
    batch->albedo_blue = 255u;
    batch->albedo_alpha = 255u;
    batch->uv_scale_x = 1.0f;
    batch->uv_scale_y = 1.0f;
    batch->normal_scale = 1.0f;
    batch->roughness = 0.7f;
    batch->occlusion = 1.0f;
    batch->depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch->cull_mode = BTBH_GPU_SCENE_CULL_BACK;
    batch->stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    batch->spot_shadow_visible = 1u;
}

/* The ground's batch and instance at the bench's cursors. */
static void add_ground(BenchWindow *bench) {
    BTBHGPUSceneGeometryBatch *ground = &bench->batches[bench->batch_count++];
    fill_batch(ground, bench->ground, bench->instance_count, 1u);
    float *instance = &bench->instances[(size_t)bench->instance_count++ * BENCH_FLOATS];
    memset(instance, 0, BENCH_FLOATS * sizeof(float));
    instance[0] = 1.0f;
    instance[5] = 1.0f;
    instance[10] = 1.0f;
    instance[15] = 1.0f;
    instance[16] = 0.45f;
    instance[17] = 0.45f;
    instance[18] = 0.42f;
    instance[19] = 1.0f;
    bench->triangles += 12u;
}

/* The kit mode: kit.instances instances of the 32 pieces, piece after piece, on random lots drawn in that order (the
   same for every k), cut into draws of kit.per_draw; the ground before or after; +pre's copies before everything. */
static void build_kit(BenchWindow *bench) {
    BenchKit *kit = &bench->kit;
    const uint32_t total = kit->instances;
    const uint32_t capacity = 2u * (total + 2u) + 16u;
    bench->instances = calloc(((size_t)total + 2u) * BENCH_FLOATS, sizeof(float));
    bench->batches = calloc(capacity, sizeof(BTBHGPUSceneGeometryBatch));
    BTBHGPUSceneGeometryBatch *originals = calloc(total + 2u, sizeof(BTBHGPUSceneGeometryBatch));
    if (bench->instances == NULL || bench->batches == NULL || originals == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    uint32_t state = 12345u;
    if (kit->ground_first) {
        add_ground(bench);
    }
    uint32_t draw = 0u;
    for (uint32_t piece = 0u; piece < BENCH_PIECES; ++piece) {
        const uint32_t count = total / BENCH_PIECES + (piece < total % BENCH_PIECES ? 1u : 0u);
        const uint32_t first = bench->instance_count;
        for (uint32_t index = 0u; index < count; ++index) {
            const uint32_t lot = bench_random(&state) % (64u * 48u);
            const float x = -96.0f + 3.0f * (float)(lot % 64u) + bench_unit(&state);
            const float z = -72.0f + 3.0f * (float)(lot / 64u) + bench_unit(&state);
            const float y = 3.0f * (float)(bench_random(&state) % 4u);
            const float yaw = 1.5707963f * (float)(bench_random(&state) % 4u);
            float *instance = &bench->instances[(size_t)bench->instance_count++ * BENCH_FLOATS];
            instance[0] = cosf(yaw);
            instance[2] = -sinf(yaw);
            instance[5] = 1.0f;
            instance[8] = sinf(yaw);
            instance[10] = cosf(yaw);
            instance[12] = x;
            instance[13] = y;
            instance[14] = z;
            instance[15] = 1.0f;
            instance[16] = 0.6f + 0.4f * bench_unit(&state);
            instance[17] = 0.6f + 0.4f * bench_unit(&state);
            instance[18] = 0.6f + 0.4f * bench_unit(&state);
            instance[19] = 1.0f;
            instance[23] = (float)(lot % 97u);
            bench->triangles += (uint64_t)piece_boxes(piece) * 12u;
        }
        for (uint32_t start = 0u; start < count; start += kit->per_draw) {
            const uint32_t n = count - start < kit->per_draw ? count - start : kit->per_draw;
            BTBHGPUSceneGeometryBatch *batch = &bench->batches[bench->batch_count++];
            fill_batch(batch, bench->pieces[piece], first + start, n);
            batch->albedo_texture = bench->albedo;
            batch->normal_texture = bench->normal;
            batch->orm_texture = bench->orm;
            batch->detail_parameters[3] = 7.0f;
            if (kit->mat2 && draw % 2u == 1u) {
                batch->roughness = 0.72f;
            }
            if (kit->no_shadow) {
                batch->flags |= BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
                batch->spot_shadow_visible = 0u;
            }
#if defined(BTBH_GPU_SCENE_HAS_WORLD_DETAIL_TABLE)
            if (kit->table) {
                batch->world_detail_table = &bench->table;
            }
#endif
#if defined(BTBH_GPU_SCENE_HAS_DEPTH_PREPASS)
            if (kit->prepass) {
                batch->flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
            }
#endif
            draw += 1u;
        }
    }
    if (!kit->ground_first) {
        add_ground(bench);
    }
    kit->original_count = bench->batch_count;
    kit->pre_count = 0u;
    if (kit->pre || kit->pre_only) {
        /* The emulated prepass: every original's cheap copy first (unlit, no textures or pattern, white, casting
           nothing; the same geometry, instances, vertex shader and cull), then the originals at LESS_EQUAL. */
        memcpy(originals, bench->batches, bench->batch_count * sizeof(BTBHGPUSceneGeometryBatch));
        const uint32_t count = bench->batch_count;
        for (uint32_t index = 0u; index < count; ++index) {
            BTBHGPUSceneGeometryBatch copy = originals[index];
            copy.unlit_enabled = 1u;
            copy.albedo_texture = NULL;
            copy.normal_texture = NULL;
            copy.orm_texture = NULL;
            memset(copy.detail_parameters, 0, sizeof(copy.detail_parameters));
            copy.roughness = 0.7f;
            copy.flags |= BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
            copy.spot_shadow_visible = 0u;
            bench->batches[index] = copy;
        }
        kit->pre_count = count;
        if (kit->pre) {
            for (uint32_t index = 0u; index < count; ++index) {
                BTBHGPUSceneGeometryBatch original = originals[index];
                original.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
                bench->batches[count + index] = original;
            }
            bench->batch_count = 2u * count;
        } else {
            kit->original_count = 0u;
        }
    }
    free(originals);
}

/* The draws: kit piece (draw % 32) with 1..5 instances on the lots of a 64 x 48 city, then the ground. */
static bool mode_has(const char *mode, const char *option);

static void build_frame(BenchWindow *bench, uint32_t draws) {
    if (bench->kit.enabled) {
        build_kit(bench);
        return;
    }
    const char *mode = bench->mode;
    uint32_t state = 12345u;
    bench->instances = calloc(((size_t)draws * 5u + 2u + SMOKE_PUFFS + FIRE_CARDS + 1u + 2u * FX_CROWD_CARDS) *
        BENCH_FLOATS, sizeof(float));
    bench->batches = calloc((size_t)draws + 1u + 2u * RING_PIECES + 1u + 28u, sizeof(BTBHGPUSceneGeometryBatch));
    if (bench->instances == NULL || bench->batches == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    for (uint32_t draw = 0u; draw < draws; ++draw) {
        const uint32_t piece = draw % BENCH_PIECES;
        const uint32_t count = 1u + bench_random(&state) % 5u;
        BTBHGPUSceneGeometryBatch *batch = &bench->batches[bench->batch_count++];
        fill_batch(batch, bench->pieces[piece], bench->instance_count, count);
        batch->albedo_texture = bench->albedo;
        batch->normal_texture = bench->normal;
        batch->orm_texture = bench->orm;
        batch->detail_parameters[3] = 7.0f;   /* the facade's weather (0.7.0) */
        if (mode_has(mode, "smooth")) {
            /* (RFC 0021: no noise ORM, so the walls are uniformly matte as v2's kit.) */
            batch->orm_texture = NULL;
        }
#if defined(BTBH_GPU_SCENE_HAS_COVER)
        if (bench->cover == 2 || bench->cover == 3 || bench->cover == 5) {
            batch->flags2 = (uint8_t)(batch->flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0);
        }
#endif
        if (bench->ssr_glass && draw % 4u == 1u) {
            /* v2's window glass by day (SurfaceLook::detailed: pattern 5, roughness 0.12 of the ORM's mean). */
            batch->detail_parameters[0] = 0.0f;
            batch->detail_parameters[1] = 0.06f;
            batch->detail_parameters[2] = 3.0f;
            batch->detail_parameters[3] = 5.0f;
            batch->roughness = 0.19f;
            if (mode_has(mode, "smooth")) {
                /* v2's glass without the bench's noise ORM: roughness 0.12 everywhere. */
                batch->orm_texture = NULL;
                batch->roughness = 0.12f;
            }
        }
        if (bench->light != 0) {
            /* v2's lit kit at night: a glow on every piece, glass on every fourth. */
            batch->emission_red = 255u;
            batch->emission_green = 190u;
            batch->emission_blue = 120u;
            batch->emission_energy = 1.5f;
            if (draw % 4u == 0u) {
                batch->detail_parameters[1] = 0.5f;
                batch->detail_parameters[2] = 3.0f;
                batch->detail_parameters[3] = 5.0f;
            }
#if defined(BTBH_GPU_SCENE_HAS_INSTANCE_LIGHT_FACTOR)
            if (bench->light >= 2) {
                batch->flags |= BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR;
            }
#endif
        }
        if (mode_has(mode, "lens") && draw % 16u == 2u) {
            /* (0.38.0, RFC 0033: +lens, a lamp lens, v2's shop sign: its colour shines with window_glow.) */
            batch->detail_parameters[2] = 3.0f;
            batch->detail_parameters[3] = 6.0f;
        }
        if (bench->rc && draw % 10u == 0u) {
            /* A glow: a material source of the cascades. */
            batch->emission_red = 255u;
            batch->emission_green = 190u;
            batch->emission_blue = 120u;
            batch->emission_energy = 2.0f;
        }
#if defined(BTBH_GPU_SCENE_HAS_WORLD_DETAIL_TABLE)
        if (strncmp(mode, "table", 5) == 0 || bench->ring.table) {
            batch->world_detail_table = &bench->table;
        }
#else
        (void)mode;
#endif
        if (strncmp(mode, "lift", 4) == 0) {
            /* (A lifted batch casts no shadow; lift-flat draws the same without the lift.) */
            batch->flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
            batch->spot_shadow_visible = 0u;
#if defined(BTBH_GPU_SCENE_HAS_HEIGHT_LIFT)
            if (strncmp(mode, "lift-flat", 9) != 0) {
                batch->height_lift = &bench->lift;
            }
#endif
        }
        for (uint32_t instance_index = 0u; instance_index < count; ++instance_index) {
            const uint32_t lot = bench_random(&state) % (64u * 48u);
            const float x = -96.0f + 3.0f * (float)(lot % 64u) + bench_unit(&state);
            const float z = -72.0f + 3.0f * (float)(lot / 64u) + bench_unit(&state);
            float y = 3.0f * (float)(bench_random(&state) % 4u);
            const float yaw = 1.5707963f * (float)(bench_random(&state) % 4u);
            if ((bench->kaiju || bench->plaza) && (x * x + (z - 9.0f) * (z - 9.0f)) < 16.0f * 16.0f) {
                /* (RFC 0021 phase 2: +kaiju clears a plaza round its effects, the pieces sunk out of sight; 0.27.1:
                   +plaza the same for the fire.) */
                y = -60.0f;
            }
            float *instance = &bench->instances[(size_t)bench->instance_count++ * BENCH_FLOATS];
            instance[0] = cosf(yaw);
            instance[2] = -sinf(yaw);
            instance[5] = 1.0f;
            instance[8] = sinf(yaw);
            instance[10] = cosf(yaw);
            instance[12] = x;
            instance[13] = y;
            instance[14] = z;
            instance[15] = 1.0f;
            instance[16] = 0.6f + 0.4f * bench_unit(&state);
            instance[17] = 0.6f + 0.4f * bench_unit(&state);
            instance[18] = 0.6f + 0.4f * bench_unit(&state);
            instance[19] = 1.0f;
            instance[23] = (float)(lot % 97u);   /* the lot's seed in custom.w */
            if (bench->light != 0) {
                /* The light factor in custom x: 1, or (light-mixed) 1, 0.5 and 0 by instance. */
                instance[20] = bench->light == 3 ? 0.5f * (float)(bench->instance_count % 3u) : 1.0f;
            }
            bench->triangles += (uint64_t)piece_boxes(piece) * 12u;
        }
    }
    BTBHGPUSceneGeometryBatch *ground = &bench->batches[bench->batch_count++];
    fill_batch(ground, bench->ground, bench->instance_count, 1u);
    if (bench->ssr_wet) {
        /* v2's paving (pattern 4: slabs, joints, wet puddles). */
        ground->detail_parameters[0] = 0.05f;
        ground->detail_parameters[1] = 0.003f;
        ground->detail_parameters[2] = 2.0f;
        ground->detail_parameters[3] = 4.0f;
    }
    float *instance = &bench->instances[(size_t)bench->instance_count++ * BENCH_FLOATS];
    instance[0] = 1.0f;
    instance[5] = 1.0f;
    instance[10] = 1.0f;
    instance[15] = 1.0f;
    instance[16] = 0.45f;
    instance[17] = 0.45f;
    instance[18] = 0.42f;
    instance[19] = 1.0f;
    bench->triangles += 12u;
    if (bench->cover != 0) {
#if defined(BTBH_GPU_SCENE_HAS_COVER)
        if (bench->cover == 2 || bench->cover == 3 || bench->cover == 5) {
            ground->flags2 = (uint8_t)(ground->flags2 | BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0);
        }
#endif
        /* The river: v2's water material (lit, roughness 0.07, receive-only, no shadow), or still ice. */
        BTBHGPUSceneGeometryBatch *river = &bench->batches[bench->batch_count++];
        fill_batch(river, bench->river, bench->instance_count, 1u);
        river->roughness = 0.07f;
        river->flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
        river->spot_shadow_visible = 0u;
        river->ssao_mode = BTBH_GPU_SCENE_SSAO_RECEIVE_ONLY;
#if defined(BTBH_GPU_SCENE_HAS_SURFACE_ICE)
        if (bench->cover == 4) {
            river->surface_variant = BTBH_GPU_SCENE_SURFACE_ICE;
            river->surface_parameters1[0] = 0.35f;
        }
#endif
        float *water = &bench->instances[(size_t)bench->instance_count++ * BENCH_FLOATS];
        water[0] = 1.0f;
        water[5] = 1.0f;
        water[10] = 1.0f;
        water[15] = 1.0f;
        water[16] = 0.55f;
        water[17] = 0.68f;
        water[18] = 0.78f;
        water[19] = 1.0f;
        bench->triangles += 12u;
    }
    if (bench->kaiju) {
        /* RFC 0021 phase 2: the kaiju's effects, 24 gold cubes then 8 red (their places set each frame). */
        bench->kaiju_first = bench->instance_count;
        for (uint32_t part = 0u; part < 2u; ++part) {
            BTBHGPUSceneGeometryBatch *glow = &bench->batches[bench->batch_count++];
            fill_batch(glow, bench->cube, bench->instance_count, part == 0u ? KAIJU_GOLD : KAIJU_RED);
            glow->emission_red = 255u;
            glow->emission_green = part == 0u ? 190u : 60u;
            glow->emission_blue = part == 0u ? 60u : 30u;
            glow->emission_energy = part == 0u ? 8.0f : 10.0f;
            glow->flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
            glow->spot_shadow_visible = 0u;
            for (uint32_t index = 0u; index < (part == 0u ? KAIJU_GOLD : KAIJU_RED); ++index) {
                float *glow_instance = &bench->instances[(size_t)bench->instance_count++ * BENCH_FLOATS];
                memset(glow_instance, 0, BENCH_FLOATS * sizeof(float));
                glow_instance[16] = 1.0f;
                glow_instance[17] = part == 0u ? 0.8f : 0.3f;
                glow_instance[18] = part == 0u ? 0.3f : 0.2f;
                glow_instance[19] = 1.0f;
                bench->triangles += 12u;
            }
        }
    }
}

/* RFC 0021 phase 2: the kaiju cubes' places at `frame` (a step of 1/60 s), and each one's motion since the frame
   before into `motions` (four floats an instance, the rest zero). */
static void kaiju_place(BenchWindow *bench, uint32_t frame) {
    const float time = (float)frame / 60.0f;
    for (uint32_t index = 0u; index < KAIJU_GOLD + KAIJU_RED; ++index) {
        float *instance = &bench->instances[(size_t)(bench->kaiju_first + index) * BENCH_FLOATS];
        const float radius = 3.0f + 8.0f * (float)((index * 7u) % 11u) / 10.0f;
        const float speed = (index % 2u == 0u ? 1.0f : -1.0f) * (0.5f + 0.9f * (float)((index * 5u) % 9u) / 8.0f);
        const float phase = 0.618f * 6.2831853f * (float)index;
        const float size = index < KAIJU_GOLD ? 0.8f + 0.4f * (float)(index % 3u) : 1.0f;
        float place[3];
        for (int step = 0; step < 2; ++step) {
            const float at = time - (step == 0 ? 0.0f : 1.0f / 60.0f);
            const float angle = phase + speed * at;
            const float x = radius * cosf(angle);
            const float y = 0.5f + 3.0f * (0.5f + 0.5f * sinf(1.3f * at + phase));
            const float z = 9.0f + 0.6f * radius * sinf(angle);
            if (step == 0) {
                place[0] = x;
                place[1] = y;
                place[2] = z;
                instance[0] = size;
                instance[5] = size;
                instance[10] = size;
                instance[12] = x;
                instance[13] = y;
                instance[14] = z;
                instance[15] = 1.0f;
            } else if (bench->motions != NULL) {
                float *motion = &bench->motions[(size_t)(bench->kaiju_first + index) * 4u];
                motion[0] = frame == 0u ? 0.0f : place[0] - x;
                motion[1] = frame == 0u ? 0.0f : place[1] - y;
                motion[2] = frame == 0u ? 0.0f : place[2] - z;
                motion[3] = 0.0f;
            }
        }
    }
}

/* Whether a '+'-separated mode has `option`. */
static bool mode_has(const char *mode, const char *option) {
    const size_t length = strlen(option);
    for (const char *at = strchr(mode, '+'); at != NULL; at = strchr(at + 1, '+')) {
        if (strncmp(at + 1, option, length) == 0 && (at[1 + length] == '+' || at[1 + length] == 0)) {
            return true;
        }
    }
    return false;
}

static BTBHGPUCustomMesh *bench_mesh(BTBHGPUWindow *window, const float *vertices, uint32_t vertex_count,
    const uint32_t *indices, uint32_t index_count, bool arena) {
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = NULL;
#if defined(BTBH_GPU_HAS_SHARED_MESH_BUFFERS)
    mesh = btbh_gpu_window_custom_mesh_create_ex(window, vertices, vertex_count * BENCH_FLOATS * (uint32_t)sizeof(float),
        vertex_count, indices, index_count, arena ? BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS : 0u, &report);
#else
    (void)arena;
    mesh = btbh_gpu_window_custom_mesh_create(window, vertices, vertex_count * BENCH_FLOATS * (uint32_t)sizeof(float),
        vertex_count, indices, index_count, &report);
#endif
    if (mesh == NULL) {
        fprintf(stderr, "mesh: %s\n", report.message);
        exit(1);
    }
    return mesh;
}

/* Ring mesh m: a wall (m < RING_PIECES: a slab and 0..5 ledges, entries 0..7), a glass piece (panes, on 255), or the
   ground (a thin slab). Each one distinct. */
static BTBHGPUCustomMesh *make_ring_mesh(BTBHGPUWindow *window, uint32_t m, bool arena) {
    float vertices[6u * 24u * BENCH_FLOATS];
    uint32_t indices[6u * 36u];
    uint32_t vertex_count = 0u;
    uint32_t index_count = 0u;
    uint32_t state = 4242u + m * 17u;
    if (m < RING_PIECES) {
        const float height = 1.5f + 0.25f * (float)(m % 7u);
        const float slab_centre[3] = { 0.0f, 0.5f * height, 0.0f };
        const float slab_half[3] = { 0.8f + 0.05f * (float)(m % 5u), 0.5f * height, 0.12f };
        add_box(vertices, &vertex_count, indices, &index_count, slab_centre, slab_half, (float)(m % 8u));
        const uint32_t ledges = m % 6u;
        for (uint32_t ledge = 0u; ledge < ledges; ++ledge) {
            const float y = height * ((float)ledge + 0.7f) / (float)(ledges + 1u);
            const float centre[3] = { 0.0f, y, 0.15f };
            const float half[3] = { slab_half[0], 0.03f + 0.01f * (float)(bench_random(&state) % 3u), 0.04f };
            add_box(vertices, &vertex_count, indices, &index_count, centre, half, (float)((m + ledge) % 8u));
        }
    } else if (m < 2u * RING_PIECES) {
        const uint32_t piece = m - RING_PIECES;
        const uint32_t panes = 1u + piece % 4u;
        for (uint32_t pane = 0u; pane < panes; ++pane) {
            const float x = -0.6f + 1.2f * ((float)pane + 0.5f) / (float)panes;
            const float centre[3] = { x, 0.9f + 0.1f * (float)(piece % 3u), 0.13f };
            const float half[3] = { 0.45f / (float)panes, 0.3f + 0.02f * (float)(piece % 5u), 0.01f };
            add_box(vertices, &vertex_count, indices, &index_count, centre, half, 255.0f);
        }
    } else {
        const float centre[3] = { 0.0f, -0.05f, 0.0f };
        const float half[3] = { 40.0f, 0.05f, 6.0f };
        add_box(vertices, &vertex_count, indices, &index_count, centre, half, 0.0f);
    }
    return bench_mesh(window, vertices, vertex_count, indices, index_count, arena);
}

static void ring_instance(float *instance, float x, float z, float yaw, float fade, float seed) {
    memset(instance, 0, BENCH_FLOATS * sizeof(float));
    instance[0] = cosf(yaw);
    instance[2] = -sinf(yaw);
    instance[5] = 1.0f;
    instance[8] = sinf(yaw);
    instance[10] = cosf(yaw);
    instance[12] = x;
    instance[14] = z;
    instance[15] = 1.0f;
    instance[16] = fade;
    instance[17] = fade;
    instance[18] = 0.95f * fade;
    instance[19] = 1.0f;
    instance[23] = seed;   /* the lot's seed in custom.w */
}

/* The ring: its meshes, its chunks' instance buffers (a ninth for the ground) and its batches, appended to the
   frame's. A band behind the city, 8 chunks of 16 pieces. */
static void build_ring(BenchWindow *bench) {
    BenchRing *ring = &bench->ring;
    for (uint32_t m = 0u; m < RING_MESHES; ++m) {
        ring->meshes[m] = make_ring_mesh(bench->window, m, ring->arena);
    }
    uint32_t state = 999u;
    uint32_t firsts[RING_PIECES];
    uint32_t counts[RING_PIECES];
    for (uint32_t chunk = 0u; chunk <= RING_CHUNKS; ++chunk) {
        float instances[RING_CHUNK_INSTANCES][BENCH_FLOATS];
        uint32_t count = 0u;
        if (chunk == RING_CHUNKS) {
            ring_instance(instances[count++], 0.0f, -84.0f, 0.0f, 0.8f, 0.0f);
        } else {
            for (uint32_t local = 0u; local < RING_CHUNK_PIECES; ++local) {
                const uint32_t piece = chunk * RING_CHUNK_PIECES + local;
                firsts[piece] = count;
                counts[piece] = 1u + bench_random(&state) % 3u;
                for (uint32_t copy = 0u; copy < counts[piece]; ++copy) {
                    const float x = -96.0f + 1.5f * (float)piece + 0.4f * (float)copy;
                    const float z = -80.0f - 3.0f * (float)copy - 0.5f * bench_unit(&state);
                    ring_instance(instances[count++], x, z, 0.0f, 0.55f + 0.3f * bench_unit(&state),
                        (float)(piece % 97u));
                }
            }
        }
        BTBHGPUInstanceBufferReport report;
        memset(&report, 0, sizeof(report));
        ring->chunks[chunk] = btbh_gpu_window_instance_buffer_create(bench->window, RING_CHUNK_INSTANCES,
            BENCH_FLOATS * (uint32_t)sizeof(float), &report);
        if (ring->chunks[chunk] == NULL ||
            btbh_gpu_instance_buffer_upload(ring->chunks[chunk], 0u, instances,
                count * BENCH_FLOATS * (uint32_t)sizeof(float), &report) != BTBH_GPU_OK) {
            fprintf(stderr, "ring instances: %s\n", report.message);
            exit(1);
        }
    }
    /* The walls' material (the city's textures, pattern 7, the table with +table) and the glass's. */
    BTBHGPUSceneGeometryBatch wall;
    fill_batch(&wall, NULL, 0u, 1u);
    wall.albedo_texture = bench->albedo;
    wall.normal_texture = bench->normal;
    wall.orm_texture = bench->orm;
    wall.detail_parameters[3] = 7.0f;
    wall.flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
    wall.spot_shadow_visible = 0u;
#if defined(BTBH_GPU_SCENE_HAS_WORLD_DETAIL_TABLE)
    if (ring->table) {
        wall.world_detail_table = &bench->table;
    }
#endif
    BTBHGPUSceneGeometryBatch glass = wall;
    glass.albedo_texture = NULL;
    glass.normal_texture = NULL;
    glass.orm_texture = NULL;
#if defined(BTBH_GPU_SCENE_HAS_WORLD_DETAIL_TABLE)
    glass.world_detail_table = NULL;
#endif
    glass.albedo_red = 140u;
    glass.albedo_green = 170u;
    glass.albedo_blue = 200u;
    glass.roughness = 0.1f;
    glass.detail_parameters[2] = 3.0f;
    glass.detail_parameters[3] = 5.0f;
    BTBHGPUSceneGeometryBatch *out = &bench->batches[bench->batch_count];
    uint32_t added = 0u;
    BTBHGPUSceneGeometryBatch ground = glass;
    ground.custom_mesh = ring->meshes[RING_MESHES - 1u];
    ground.instance_buffer = ring->chunks[RING_CHUNKS];
    ground.first_instance = 0u;
    ground.instance_count = 1u;
    ground.albedo_red = 110u;
    ground.albedo_green = 110u;
    ground.albedo_blue = 100u;
    ground.detail_parameters[2] = 0.0f;
    ground.detail_parameters[3] = 7.0f;
    out[added++] = ground;
    for (uint32_t chunk = 0u; chunk < RING_CHUNKS; ++chunk) {
        for (uint32_t pass = 0u; pass < (ring->sorted ? 2u : 1u); ++pass) {
            for (uint32_t local = 0u; local < RING_CHUNK_PIECES; ++local) {
                const uint32_t piece = chunk * RING_CHUNK_PIECES + local;
                for (uint32_t part = 0u; part < 2u; ++part) {
                    if (ring->sorted && part != pass) {
                        continue;
                    }
                    BTBHGPUSceneGeometryBatch batch = part == 0u ? wall : glass;
                    batch.custom_mesh = ring->one
                        ? ring->meshes[0]
                        : ring->meshes[part == 0u ? piece : RING_PIECES + piece];
                    batch.instance_buffer = ring->chunks[chunk];
                    batch.first_instance = firsts[piece];
                    batch.instance_count = counts[piece];
                    out[added++] = batch;
                }
            }
        }
    }
    ring->batch_count = added;
    bench->batch_count += added;
}

/* v2's occlusion field over the bench's lots: a 2 x 2 unit block on each 3 unit lot (lots from -96, -72), most of them,
   0.385 to 3.535 high; 0 inside, outside the distance to the nearest inside texel's centre and that block's top. */
static uint32_t bench_lot_hash(int32_t lot_x, int32_t lot_z) {
    uint32_t h = (uint32_t)(lot_x * 73856093) ^ (uint32_t)(lot_z * 19349663);
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

static void build_occlusion(BenchWindow *bench) {
    const uint32_t size = bench->rc_low ? BENCH_RC_FIELD / 2u : BENCH_RC_FIELD;
    const float cell = bench->rc_low ? 1.0f : 0.5f;
    const float origin = -64.0f;
    bench->occlusion = calloc((size_t)size * size * 2u, sizeof(float));
    if (bench->occlusion == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    for (uint32_t row = 0u; row < size; ++row) {
        for (uint32_t column = 0u; column < size; ++column) {
            const float x = origin + ((float)column + 0.5f) * cell;
            const float z = origin + ((float)row + 0.5f) * cell;
            const int32_t lot_x = (int32_t)floorf((x + 96.0f) / 3.0f);
            const int32_t lot_z = (int32_t)floorf((z + 72.0f) / 3.0f);
            float nearest = 1.0e6f;
            float top = 0.0f;
            for (int32_t dz = -1; dz <= 1; ++dz) {
                for (int32_t dx = -1; dx <= 1; ++dx) {
                    const uint32_t hash = bench_lot_hash(lot_x + dx, lot_z + dz);
                    if (hash % 4u == 0u) {
                        continue;
                    }
                    /* The block's inside texel centres. */
                    const float bx = -96.0f + 3.0f * (float)(lot_x + dx) + 0.5f;
                    const float bz = -72.0f + 3.0f * (float)(lot_z + dz) + 0.5f;
                    const float first_x = origin + (ceilf((bx - origin) / cell - 0.5f) + 0.5f) * cell;
                    const float last_x = origin + (floorf((bx + 2.0f - origin) / cell - 0.5f) + 0.5f) * cell;
                    const float first_z = origin + (ceilf((bz - origin) / cell - 0.5f) + 0.5f) * cell;
                    const float last_z = origin + (floorf((bz + 2.0f - origin) / cell - 0.5f) + 0.5f) * cell;
                    const float ex = fmaxf(fmaxf(first_x - x, x - last_x), 0.0f);
                    const float ez = fmaxf(fmaxf(first_z - z, z - last_z), 0.0f);
                    const float distance = sqrtf(ex * ex + ez * ez);
                    if (distance < nearest) {
                        nearest = distance;
                        top = 0.385f + 0.35f * (float)((hash >> 8) % 10u);
                    }
                }
            }
            bench->occlusion[((size_t)row * size + column) * 2u] = nearest;
            bench->occlusion[((size_t)row * size + column) * 2u + 1u] = top;
        }
    }
    uint32_t state = 4242u;
    for (uint32_t index = 0u; index < BENCH_RC_EMITTERS; ++index) {
        BTBHGPUSceneRadianceEmitter *emitter = &bench->emitters[index];
        memset(emitter, 0, sizeof(*emitter));
        emitter->stable_id = 1u + index;
        emitter->position_x = -48.0f + 96.0f * bench_unit(&state);
        emitter->position_y = 0.55f;
        emitter->position_z = -48.0f + 96.0f * bench_unit(&state);
        emitter->radius = 0.6f;
        emitter->height = 0.5f;
        emitter->red = 1.0f;
        emitter->green = 0.6f;
        emitter->blue = 0.3f;
        emitter->energy = 3.0f;
        emitter->direction_z = 1.0f;
        emitter->inner_cutoff = -1.0f;
        emitter->outer_cutoff = -2.0f;
        emitter->shape = BTBH_GPU_SCENE_RADIANCE_EMITTER_DISK;
        emitter->light_class = BTBH_GPU_SCENE_RADIANCE_EMITTER_CLASS_TRANSIENT;
    }
}

/* The smoke's fires: the columns' feet, where the point lights burn (and one more in the middle). */
static const float smoke_fires[SMOKE_LIGHTS][2] = {
    { -20.0f, -5.0f }, { -8.0f, 6.0f }, { 4.0f, -3.0f }, { 14.0f, 8.0f }, { 24.0f, -8.0f }, { 0.0f, 2.0f },
};

/* A 256 x 256 atlas of 2 x 2 cells of 128 pixels: a soft blob each (`normals`: its sphere's normal in rg, OpenGL +Y,
   and its thickness in b, linear; else grey, alpha the coverage). */
static BTBHGPUTexture *smoke_texture(BTBHGPUWindow *window, bool normals) {
    uint8_t *pixels = malloc(256u * 256u * 4u);
    if (pixels == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    uint32_t state = 99u;
    for (uint32_t y = 0u; y < 256u; ++y) {
        for (uint32_t x = 0u; x < 256u; ++x) {
            const float u = ((float)(x % 128u) + 0.5f) / 64.0f - 1.0f;
            const float v = ((float)(y % 128u) + 0.5f) / 64.0f - 1.0f;
            const float r = sqrtf(u * u + v * v) / 0.8f;
            const float wobble = 0.08f * bench_unit(&state);
            float coverage = 1.0f - r * r + wobble;
            coverage = coverage < 0.0f ? 0.0f : (coverage > 1.0f ? 1.0f : coverage);
            const float rise = r < 1.0f ? sqrtf(1.0f - r * r) : 0.0f;
            uint8_t *texel = &pixels[(y * 256u + x) * 4u];
            if (normals) {
                const float nx = r < 1.0f ? u / 0.8f : 0.0f;
                const float ny = r < 1.0f ? -v / 0.8f : 0.0f;
                texel[0] = (uint8_t)(127.5f + 127.0f * nx);
                texel[1] = (uint8_t)(127.5f + 127.0f * ny);
                texel[2] = (uint8_t)(255.0f * rise);
                texel[3] = 255u;
            } else {
                texel[0] = (uint8_t)(200u + bench_random(&state) % 40u);
                texel[1] = texel[0];
                texel[2] = texel[0];
                texel[3] = (uint8_t)(255.0f * coverage);
            }
        }
    }
    BTBHGPUTextureReport report;
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, 256u, 256u, 1u,
        BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP,
        normals ? BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR : BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB, &report);
    free(pixels);
    if (texture == NULL) {
        fprintf(stderr, "smoke texture: %s\n", report.message);
        exit(1);
    }
    return texture;
}

typedef struct SmokePuff {
    float position[3];
    float scale;
    uint32_t cell;
    float depth;
} SmokePuff;

static int smoke_far_first(const void *left, const void *right) {
    const float a = ((const SmokePuff *)left)->depth;
    const float b = ((const SmokePuff *)right)->depth;
    return a < b ? 1 : (a > b ? -1 : 0);
}

/* The burning fight's puffs after the frame's draws: smoke-soft as soft particles, a batch per cell and tilt (10),
   each sorted far to near; smoke-lit as one lit particle batch with the UV rect, sorted far to near; smoke-off none.
   Prints what they cover at the render size and the lights in reach of a puff. */
static void build_smoke(BenchWindow *bench, const BenchCamera *camera, const BTBHGPUSceneLighting *lighting) {
    if (bench->smoke == 0) {
        return;
    }
    static SmokePuff puffs[SMOKE_PUFFS];
    uint32_t state = 4242u;
    uint32_t count = 0u;
    for (uint32_t column = 0u; column < SMOKE_COLUMNS; ++column) {
        for (uint32_t k = 0u; k < SMOKE_COLUMN_PUFFS; ++k) {
            SmokePuff *puff = &puffs[count++];
            puff->position[0] = smoke_fires[column][0] + 1.2f * (bench_unit(&state) - 0.5f) + 0.15f * (float)k;
            puff->position[1] = 1.5f + 0.9f * (float)k;
            puff->position[2] = smoke_fires[column][1] + 1.2f * (bench_unit(&state) - 0.5f);
            puff->scale = 3.6f * (0.8f + 0.5f * bench_unit(&state)) * (1.0f + 0.04f * (float)k);
            puff->cell = bench_random(&state) % 4u;
        }
    }
    while (count < SMOKE_PUFFS) {
        SmokePuff *puff = &puffs[count++];
        puff->position[0] = -46.0f + 92.0f * bench_unit(&state);
        puff->position[1] = 0.5f + 3.0f * bench_unit(&state);
        puff->position[2] = -28.0f + 56.0f * bench_unit(&state);
        puff->scale = 4.6f * (0.7f + 0.6f * bench_unit(&state));
        puff->cell = bench_random(&state) % 4u;
    }
    float forward[3];
    cross3(camera->up, camera->right, forward);
    for (uint32_t index = 0u; index < count; ++index) {
        const float offset[3] = {
            puffs[index].position[0] - camera->position[0], puffs[index].position[1] - camera->position[1],
            puffs[index].position[2] - camera->position[2],
        };
        puffs[index].depth = dot3(offset, forward);
    }
    qsort(puffs, count, sizeof(puffs[0]), smoke_far_first);
    /* What they cover, the coverage discs (0.8 of a quad's half size) at the render size, and the lights in reach. */
    static uint8_t layers[BENCH_MAX_RENDER_PIXELS];
    memset(layers, 0, sizeof(layers));
    double disc_sum = 0.0;
    float lights_in_reach = 0.0f;
    const float *m = camera->view_projection;
    for (uint32_t index = 0u; index < count; ++index) {
        const float *p = puffs[index].position;
        const float clip_x = m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12];
        const float clip_y = m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13];
        const float clip_w = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15];
        const float cx = (clip_x / clip_w * 0.5f + 0.5f) * (float)BENCH_RENDER_WIDTH;
        const float cy = (0.5f - clip_y / clip_w * 0.5f) * (float)BENCH_RENDER_HEIGHT;
        /* (The projection's y scale, 1 / tan(0.45), the camera's fov 0.9.) */
        const float radius = 0.8f * puffs[index].scale * (1.0f / tanf(0.45f)) / clip_w * 0.5f *
            (float)BENCH_RENDER_HEIGHT;
        disc_sum += 2.0 * (double)radius / (double)BENCH_RENDER_HEIGHT;
        for (int y = (int)(cy - radius); y <= (int)(cy + radius); ++y) {
            for (int x = (int)(cx - radius); x <= (int)(cx + radius); ++x) {
                if (x < 0 || y < 0 || x >= (int)BENCH_RENDER_WIDTH || y >= (int)BENCH_RENDER_HEIGHT) {
                    continue;
                }
                const float dx = (float)x + 0.5f - cx;
                const float dy = (float)y + 0.5f - cy;
                if (dx * dx + dy * dy <= radius * radius && layers[y * (int)BENCH_RENDER_WIDTH + x] < 255u) {
                    layers[y * (int)BENCH_RENDER_WIDTH + x] += 1u;
                }
            }
        }
        for (uint32_t lamp = 0u; lamp < lighting->lamp_count; ++lamp) {
            const float *l = lighting->lamp_position_reach[lamp];
            const float d[3] = { l[0] - p[0], l[1] - p[1], l[2] - p[2] };
            lights_in_reach += dot3(d, d) < l[3] * l[3] ? 1.0f : 0.0f;
        }
        for (uint32_t light = 0u; light < lighting->point_light_count; ++light) {
            const float *l = lighting->point_lights[light];
            const float d[3] = { l[0] - p[0], l[1] - p[1], l[2] - p[2] };
            lights_in_reach += dot3(d, d) < l[3] * l[3] ? 1.0f : 0.0f;
        }
    }
    uint32_t covered[3] = { 0u, 0u, 0u };
    uint32_t deepest = 0u;
    for (uint32_t index = 0u; index < BENCH_RENDER_WIDTH * BENCH_RENDER_HEIGHT; ++index) {
        covered[0] += layers[index] >= 1u ? 1u : 0u;
        covered[1] += layers[index] >= 3u ? 1u : 0u;
        covered[2] += layers[index] >= 6u ? 1u : 0u;
        deepest = layers[index] > deepest ? layers[index] : deepest;
    }
    const double pixels = (double)BENCH_RENDER_WIDTH * BENCH_RENDER_HEIGHT;
    printf("BENCH smoke %s: %u puffs, mean disc %.1f %% of the height; covered >=1 %.1f %%, >=3 %.1f %%, >=6 %.1f %%, "
        "deepest %u; %.2f lights in reach of a puff\n", bench->mode, count, 100.0 * disc_sum / (double)count,
        100.0 * covered[0] / pixels, 100.0 * covered[1] / pixels, 100.0 * covered[2] / pixels, deepest,
        lights_in_reach / (float)count);
    if (bench->smoke == 1) {
        return;
    }
    /* The puffs' instances: billboards, straight alpha capped at 0.5, the cell in custom (the UV rect). */
    const uint32_t first = bench->instance_count;
    for (uint32_t index = 0u; index < count; ++index) {
        float *instance = &bench->instances[(size_t)bench->instance_count++ * BENCH_FLOATS];
        memset(instance, 0, BENCH_FLOATS * sizeof(float));
        instance[0] = puffs[index].scale;
        instance[5] = puffs[index].scale;
        instance[10] = puffs[index].scale;
        instance[12] = puffs[index].position[0];
        instance[13] = puffs[index].position[1];
        instance[14] = puffs[index].position[2];
        instance[15] = 1.0f;
        instance[16] = 1.0f;
        instance[17] = 1.0f;
        instance[18] = 1.0f;
        instance[19] = 0.5f;
        instance[20] = 0.5f;
        instance[21] = 0.5f;
        instance[22] = 0.5f * (float)(puffs[index].cell % 2u);
        instance[23] = 0.5f * (float)(puffs[index].cell / 2u);
    }
    BTBHGPUSceneGeometryBatch puff;
    fill_batch(&puff, bench->puff, first, count);
    puff.albedo_texture = bench->smoke_atlas;
    puff.albedo_red = 110u;
    puff.albedo_green = 105u;
    puff.albedo_blue = 100u;
    puff.transparency_enabled = 1u;
    puff.blend_mode = BTBH_GPU_SCENE_BLEND_ALPHA;
    puff.billboard_mode = BTBH_GPU_SCENE_BILLBOARD_FRONT;
    puff.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
    puff.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
    puff.spot_shadow_visible = 0u;
    puff.surface_parameters0[0] = 0.4f;
    if (bench->smoke >= 3) {
#if defined(BTBH_GPU_SCENE_HAS_LIT_PARTICLE)
        puff.surface_variant = BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE;
        puff.normal_texture = bench->smoke_normals;
        puff.normal_scale = 1.0f;
        puff.surface_parameters0[3] = 0.5f;
        puff.surface_parameters1[0] = 0.8f;
        puff.surface_parameters1[1] = 0.6f;
        puff.surface_parameters1[2] = 9.0f;
        puff.flags = BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT;
#if defined(BTBH_GPU_SCENE_HAS_PARTICLE_SHADOW)
        if (bench->smoke >= 4) {
            puff.flags |= BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW;
        }
#endif
        bench->batches[bench->batch_count++] = puff;
#endif
        return;
    }
    /* v2's soft particles: unlit, a batch per cell and tilt (2 tilts of 4 cells, and 2 more for the columns' tops),
       each batch's puffs contiguous and far to near. */
    puff.surface_variant = BTBH_GPU_SCENE_SURFACE_SOFT_PARTICLE;
    puff.unlit_enabled = 1u;
    puff.uv_scale_x = 0.5f;
    puff.uv_scale_y = 0.5f;
    static SmokePuff grouped[SMOKE_PUFFS];
    uint32_t cursor = 0u;
    for (uint32_t group = 0u; group < 10u; ++group) {
        const uint32_t start = cursor;
        for (uint32_t index = 0u; index < count; ++index) {
            if ((index * 7u + puffs[index].cell) % 10u == group) {
                grouped[cursor++] = puffs[index];
            }
        }
        if (cursor == start) {
            continue;
        }
        BTBHGPUSceneGeometryBatch batch = puff;
        batch.first_instance = first + start;
        batch.instance_count = cursor - start;
        batch.uv_offset_x = 0.5f * (float)(group % 2u);
        batch.uv_offset_y = 0.5f * (float)((group / 2u) % 2u);
        bench->batches[bench->batch_count++] = batch;
    }
    for (uint32_t index = 0u; index < count; ++index) {
        float *instance = &bench->instances[((size_t)first + index) * BENCH_FLOATS];
        instance[0] = grouped[index].scale;
        instance[5] = grouped[index].scale;
        instance[10] = grouped[index].scale;
        instance[12] = grouped[index].position[0];
        instance[13] = grouped[index].position[1];
        instance[14] = grouped[index].position[2];
    }
}

/* 0.27.1's fire: a 256 x 64 atlas of 4 cells of 64 pixels, each a flame (a rounded foot, a tip that thins upward, a
   ragged edge), premultiplied (colour times alpha, linear), white-hot at the core to orange at the edge. */
static BTBHGPUTexture *fire_texture(BTBHGPUWindow *window) {
    uint8_t *pixels = malloc(256u * 64u * 4u);
    if (pixels == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    uint32_t state = 77u;
    for (uint32_t y = 0u; y < 64u; ++y) {
        for (uint32_t x = 0u; x < 256u; ++x) {
            const uint32_t cell = x / 64u;
            const float u = ((float)(x % 64u) + 0.5f) / 32.0f - 1.0f;
            const float v = ((float)y + 0.5f) / 32.0f - 1.0f;
            /* (Narrower toward the top, v -1; each cell a little wider.) */
            const float width = (0.45f + 0.08f * (float)cell) * (1.2f + 0.6f * v);
            const float r = sqrtf((u / (width > 0.05f ? width : 0.05f)) * (u / (width > 0.05f ? width : 0.05f)) +
                (v * 0.9f) * (v * 0.9f));
            float coverage = 1.0f - r + 0.12f * (bench_unit(&state) - 0.5f);
            coverage = coverage < 0.0f ? 0.0f : (coverage > 1.0f ? 1.0f : coverage);
            const float heat = coverage * coverage;
            uint8_t *texel = &pixels[(y * 256u + x) * 4u];
            texel[0] = (uint8_t)(255.0f * coverage);
            texel[1] = (uint8_t)(255.0f * coverage * (0.35f + 0.6f * heat));
            texel[2] = (uint8_t)(255.0f * coverage * 0.15f * heat);
            texel[3] = (uint8_t)(255.0f * coverage);
        }
    }
    BTBHGPUTextureReport report;
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, 256u, 64u, 1u,
        BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    free(pixels);
    if (texture == NULL) {
        fprintf(stderr, "fire texture: %s\n", report.message);
        exit(1);
    }
    return texture;
}

/* 0.27.1's fire after the frame's draws (and the smoke's): FIRE_SPOTS fires on a ring of 5 units round the camera's
   target (+close's at v2's scale, else the frame's), FIRE_SPOT_CARDS cards each, a batch per atlas cell (the cards
   dealt to the cells in turn), each batch far to near; fire-soft with the bit. +dist: one small soft particle at the
   ring's middle in every window. Prints what the cards cover at the render size. */
static void build_fire(BenchWindow *bench, const BenchCamera *frame_camera) {
    if (bench->fire == 0) {
        return;
    }
    BenchCamera close_camera;
    const BenchCamera *camera = frame_camera;
    float target[3] = { 0.0f, 0.0f, 0.0f };
    if (bench->close) {
        const float eye[3] = { 0.0f, 14.0f, 23.0f };
        target[2] = 9.0f;
        close_camera = look_at(eye, target, 0.9f, (float)BENCH_WIDTH / (float)BENCH_HEIGHT);
        camera = &close_camera;
    }
    if (bench->fire_distance) {
        /* (Unlit straight alpha, the smoke's atlas, fade 0.3: the distance pass's cost in every window.) */
        const uint32_t first = bench->instance_count;
        float *instance = &bench->instances[(size_t)bench->instance_count++ * BENCH_FLOATS];
        memset(instance, 0, BENCH_FLOATS * sizeof(float));
        instance[0] = instance[5] = instance[10] = 0.3f;
        instance[12] = target[0];
        instance[13] = 0.2f;
        instance[14] = target[2];
        instance[15] = 1.0f;
        instance[16] = instance[17] = instance[18] = 1.0f;
        instance[19] = 0.5f;
        BTBHGPUSceneGeometryBatch dot;
        fill_batch(&dot, bench->puff, first, 1u);
        dot.albedo_texture = bench->smoke_atlas;
        dot.uv_scale_x = 0.5f;
        dot.uv_scale_y = 0.5f;
        dot.unlit_enabled = 1u;
        dot.transparency_enabled = 1u;
        dot.blend_mode = BTBH_GPU_SCENE_BLEND_ALPHA;
        dot.billboard_mode = BTBH_GPU_SCENE_BILLBOARD_FRONT;
        dot.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
        dot.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
        dot.spot_shadow_visible = 0u;
        dot.surface_variant = BTBH_GPU_SCENE_SURFACE_SOFT_PARTICLE;
        dot.surface_parameters0[0] = 0.3f;
        bench->batches[bench->batch_count++] = dot;
    }
    if (bench->fire == 1) {
        printf("BENCH fire %s: no cards%s\n", bench->mode, bench->fire_distance ? ", the distance pass's card" : "");
        return;
    }
    typedef struct FireCard {
        float position[3];
        float scale;
        float depth;
    } FireCard;
    static FireCard cards[4u][FIRE_CARDS / 4u];
    uint32_t counts[4u] = { 0u, 0u, 0u, 0u };
    uint32_t state = 9001u;
    float forward[3];
    cross3(camera->up, camera->right, forward);
    for (uint32_t spot = 0u; spot < FIRE_SPOTS; ++spot) {
        const float angle = 6.2831853f * (float)spot / (float)FIRE_SPOTS;
        const float spot_x = target[0] + 5.0f * cosf(angle);
        const float spot_z = target[2] + 5.0f * sinf(angle);
        for (uint32_t k = 0u; k < FIRE_SPOT_CARDS; ++k) {
            const uint32_t cell = (spot * FIRE_SPOT_CARDS + k) % 4u;
            FireCard *card = &cards[cell][counts[cell]++];
            card->scale = 0.4f + 0.8f * bench_unit(&state);
            card->position[0] = spot_x + 1.6f * (bench_unit(&state) - 0.5f);
            card->position[2] = spot_z + 1.6f * (bench_unit(&state) - 0.5f);
            /* (A tongue's foot in the street: its centre up to its half height above it, a quarter of them rising.) */
            card->position[1] = card->scale * (0.3f + 0.6f * bench_unit(&state)) + (k % 4u == 0u ? 1.0f : 0.0f);
            const float offset[3] = {
                card->position[0] - camera->position[0], card->position[1] - camera->position[1],
                card->position[2] - camera->position[2],
            };
            card->depth = dot3(offset, forward);
        }
    }
    /* What they cover: each card's quad at the render size. */
    static uint8_t layers[BENCH_MAX_RENDER_PIXELS];
    memset(layers, 0, sizeof(layers));
    const float *m = camera->view_projection;
    for (uint32_t cell = 0u; cell < 4u; ++cell) {
        for (uint32_t index = 0u; index < counts[cell]; ++index) {
            const FireCard *card = &cards[cell][index];
            const float *p = card->position;
            const float clip_x = m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12];
            const float clip_y = m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13];
            const float clip_w = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15];
            const float cx = (clip_x / clip_w * 0.5f + 0.5f) * (float)BENCH_RENDER_WIDTH;
            const float cy = (0.5f - clip_y / clip_w * 0.5f) * (float)BENCH_RENDER_HEIGHT;
            const float half = card->scale * (1.0f / tanf(0.45f)) / clip_w * 0.5f * (float)BENCH_RENDER_HEIGHT;
            for (int y = (int)(cy - half); y <= (int)(cy + half); ++y) {
                for (int x = (int)(cx - half); x <= (int)(cx + half); ++x) {
                    if (x >= 0 && y >= 0 && x < (int)BENCH_RENDER_WIDTH && y < (int)BENCH_RENDER_HEIGHT &&
                        layers[y * (int)BENCH_RENDER_WIDTH + x] < 255u) {
                        layers[y * (int)BENCH_RENDER_WIDTH + x] += 1u;
                    }
                }
            }
        }
    }
    uint32_t covered[3] = { 0u, 0u, 0u };
    uint32_t deepest = 0u;
    uint64_t fragments = 0u;
    for (uint32_t index = 0u; index < BENCH_RENDER_WIDTH * BENCH_RENDER_HEIGHT; ++index) {
        covered[0] += layers[index] >= 1u ? 1u : 0u;
        covered[1] += layers[index] >= 3u ? 1u : 0u;
        covered[2] += layers[index] >= 10u ? 1u : 0u;
        deepest = layers[index] > deepest ? layers[index] : deepest;
        fragments += layers[index];
    }
    const double pixels = (double)BENCH_RENDER_WIDTH * BENCH_RENDER_HEIGHT;
    printf("BENCH fire %s: %u cards, covered >=1 %.1f %%, >=3 %.1f %%, >=10 %.1f %%, deepest %u, %.2f M card "
        "fragments (%.2f a render pixel)%s\n", bench->mode, (unsigned)FIRE_CARDS, 100.0 * covered[0] / pixels,
        100.0 * covered[1] / pixels, 100.0 * covered[2] / pixels, deepest, (double)fragments / 1.0e6,
        (double)fragments / pixels, bench->fire_distance ? ", the distance pass's card" : "");
    for (uint32_t cell = 0u; cell < 4u; ++cell) {
        /* Far to near. */
        for (uint32_t i = 1u; i < counts[cell]; ++i) {
            const FireCard moving = cards[cell][i];
            uint32_t j = i;
            while (j > 0u && cards[cell][j - 1u].depth < moving.depth) {
                cards[cell][j] = cards[cell][j - 1u];
                j -= 1u;
            }
            cards[cell][j] = moving;
        }
        const uint32_t first = bench->instance_count;
        for (uint32_t index = 0u; index < counts[cell]; ++index) {
            const FireCard *card = &cards[cell][index];
            float *instance = &bench->instances[(size_t)bench->instance_count++ * BENCH_FLOATS];
            memset(instance, 0, BENCH_FLOATS * sizeof(float));
            instance[0] = card->scale;
            instance[5] = card->scale;
            instance[10] = card->scale;
            instance[12] = card->position[0];
            instance[13] = card->position[1];
            instance[14] = card->position[2];
            instance[15] = 1.0f;
            /* (v2's ramp: a ramp colour times its cover, the hot core brighter.) */
            instance[16] = 0.9f;
            instance[17] = 0.55f;
            instance[18] = 0.35f;
            instance[19] = 0.85f;
        }
        BTBHGPUSceneGeometryBatch batch;
        fill_batch(&batch, bench->puff, first, counts[cell]);
        batch.albedo_texture = bench->fire_atlas;
        batch.uv_scale_x = 0.25f;
        batch.uv_offset_x = 0.25f * (float)cell;
        batch.unlit_enabled = 1u;
        batch.transparency_enabled = 1u;
        batch.blend_mode = BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA;
        batch.billboard_mode = BTBH_GPU_SCENE_BILLBOARD_FRONT;
        batch.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
        batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
        batch.spot_shadow_visible = 0u;
        batch.ssao_mode = (uint8_t)BTBH_GPU_SCENE_SSAO_NONE;
        batch.flags = (uint8_t)BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
        batch.alpha_cutoff = 0.0f;
        batch.surface_parameters0[0] = 0.6f;
#if defined(BTBH_GPU_SCENE_HAS_SOFT_FADE)
        if (bench->fire == 3) {
            batch.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE;
        }
#endif
        bench->batches[bench->batch_count++] = batch;
    }
}

/* 0.28.0's FX cards: a 256 x 256 atlas of 2 x 2 cells of 128 pixels, each a comet (a round head, a tail thinning along
   +u); `fx`: r the shape's intensity (hot at the head), g a noise tiling over the whole texture, a the coverage, linear;
   else the plain cards' premultiplied colour (orange to white by the shape). With mips, repeated (v2's way). */
static BTBHGPUTexture *fx_texture(BTBHGPUWindow *window, bool fx) {
    uint8_t *pixels = malloc(256u * 256u * 4u);
    if (pixels == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    for (uint32_t y = 0u; y < 256u; ++y) {
        for (uint32_t x = 0u; x < 256u; ++x) {
            const uint32_t cell = (y / 128u) * 2u + x / 128u;
            const float u = ((float)(x % 128u) + 0.5f) / 64.0f - 1.0f;
            const float v = ((float)(y % 128u) + 0.5f) / 64.0f - 1.0f;
            /* (The head at u 0.4, the tail toward -u, thinner the farther; each cell a little longer.) */
            const float along = (0.4f - u) / (1.2f + 0.1f * (float)cell);
            const float width = 0.45f * (1.0f - 0.6f * (along > 0.0f ? along : 0.0f));
            const float across = v / (width > 0.05f ? width : 0.05f);
            const float head = (u - 0.4f) / 0.45f;
            float shape = 1.0f - sqrtf(across * across + (along < 0.0f ? head * head : along * along));
            shape = shape < 0.0f ? 0.0f : (shape > 1.0f ? 1.0f : shape);
            const float coverage = shape > 0.0f ? (shape * 3.0f < 1.0f ? shape * 3.0f : 1.0f) : 0.0f;
            /* (A noise of whole periods over the 256 texels: it tiles.) */
            const float px = 6.2831853f * (float)x / 256.0f;
            const float py = 6.2831853f * (float)y / 256.0f;
            const float noise = 0.5f + 0.25f * sinf(3.0f * px + 2.0f * cosf(2.0f * py)) +
                0.15f * sinf(7.0f * py + 1.5f * sinf(5.0f * px)) + 0.1f * sinf(11.0f * (px + py));
            uint8_t *texel = &pixels[(y * 256u + x) * 4u];
            if (fx) {
                texel[0] = (uint8_t)(255.0f * shape);
                texel[1] = (uint8_t)(255.0f * (noise < 0.0f ? 0.0f : (noise > 1.0f ? 1.0f : noise)));
                texel[2] = 0u;
                texel[3] = (uint8_t)(255.0f * coverage);
            } else {
                texel[0] = (uint8_t)(255.0f * coverage);
                texel[1] = (uint8_t)(255.0f * coverage * (0.45f + 0.55f * shape));
                texel[2] = (uint8_t)(255.0f * coverage * 0.25f * shape);
                texel[3] = (uint8_t)(255.0f * coverage);
            }
        }
    }
    BTBHGPUTextureReport report;
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, 256u, 256u, 1u,
        BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    free(pixels);
    if (texture == NULL) {
        fprintf(stderr, "FX texture: %s\n", report.message);
        exit(1);
    }
    return texture;
}

/* 0.28.0's FX cards: v2's palette ramp, 64 x 16 linear RGBA8 without mips, a row an element (cold dark red to a
   white-hot end, each row its own hue). */
static BTBHGPUTexture *fx_ramp_texture(BTBHGPUWindow *window) {
    uint8_t pixels[64u * 16u * 4u];
    for (uint32_t row = 0u; row < 16u; ++row) {
        for (uint32_t t = 0u; t < 64u; ++t) {
            const float r = (float)t / 63.0f;
            const float hue = (float)row / 16.0f;
            uint8_t *texel = &pixels[(row * 64u + t) * 4u];
            texel[0] = (uint8_t)(255.0f * (0.3f + 0.7f * r));
            texel[1] = (uint8_t)(255.0f * (r * r * (0.6f + 0.4f * hue)));
            texel[2] = (uint8_t)(255.0f * (r * r * r * (0.3f + 0.7f * (1.0f - hue))));
            texel[3] = (uint8_t)(255.0f * (0.6f + 0.4f * r));
        }
    }
    BTBHGPUTextureReport report;
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, 64u, 16u, 0u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    if (texture == NULL) {
        fprintf(stderr, "FX ramp: %s\n", report.message);
        exit(1);
    }
    return texture;
}

/* 0.28.0's FX cards after the frame's draws (and the fire's): FX_CROWD_CARDS (+near: FX_NEAR_CARDS) billboards in a
   disc 7 units round the camera's target (+close's at v2's scale, else the frame's), 0.3 to 2 units up, each sized by
   its distance to cover FX_CROWD_PIXELS (FX_NEAR_PIXELS) at 1440 render lines; far to near. Prints what they cover at
   the render size. */
static void build_fx(BenchWindow *bench, const BenchCamera *frame_camera) {
    if (bench->fx == 0) {
        return;
    }
    if (bench->fx == 1) {
        printf("BENCH fx %s: no cards\n", bench->mode);
        return;
    }
    BenchCamera close_camera;
    const BenchCamera *camera = frame_camera;
    float target[3] = { 0.0f, 0.0f, 0.0f };
    if (bench->close) {
        const float eye[3] = { 0.0f, 14.0f, 23.0f };
        target[2] = 9.0f;
        close_camera = look_at(eye, target, 0.9f, (float)BENCH_WIDTH / (float)BENCH_HEIGHT);
        camera = &close_camera;
    }
    typedef struct FxCard {
        float position[3];
        float half;
        float depth;
        float custom[4];
    } FxCard;
    static FxCard cards[FX_CROWD_CARDS];
    const uint32_t count = bench->fx_near ? FX_NEAR_CARDS : FX_CROWD_CARDS;
    const float pixels_each = bench->fx_near ? FX_NEAR_PIXELS : FX_CROWD_PIXELS;
    const float focal = 1.0f / tanf(0.45f);
    float forward[3];
    cross3(camera->up, camera->right, forward);
    uint32_t state = 4242u;
    const float *m = camera->view_projection;
    for (uint32_t index = 0u; index < count; ++index) {
        FxCard *card = &cards[index];
        const float angle = 6.2831853f * bench_unit(&state);
        const float radius = 7.0f * sqrtf(bench_unit(&state));
        card->position[0] = target[0] + radius * cosf(angle);
        card->position[1] = 0.3f + 1.7f * bench_unit(&state);
        card->position[2] = target[2] + radius * sinf(angle);
        const float *p = card->position;
        const float clip_w = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15];
        /* (A square of side sqrt(P) pixels at 1440 lines: half of it in world units at this distance.) */
        card->half = 0.5f * sqrtf(pixels_each) * clip_w / (focal * 0.5f * 1440.0f);
        const float offset[3] = {
            p[0] - camera->position[0], p[1] - camera->position[1], p[2] - camera->position[2],
        };
        card->depth = dot3(offset, forward);
        /* (The threshold 0.1 to 0.4, a palette row, a frame with a blend, a noise offset in (0, 1].) */
        card->custom[0] = 0.1f + 0.3f * bench_unit(&state);
        card->custom[1] = floorf(16.0f * bench_unit(&state) * 0.999f);
        card->custom[2] = 4.0f * bench_unit(&state) * 0.999f;
        card->custom[3] = 0.001f + 0.999f * bench_unit(&state);
    }
    /* Far to near. */
    for (uint32_t i = 1u; i < count; ++i) {
        const FxCard moving = cards[i];
        uint32_t j = i;
        while (j > 0u && cards[j - 1u].depth < moving.depth) {
            cards[j] = cards[j - 1u];
            j -= 1u;
        }
        cards[j] = moving;
    }
    /* What they cover: each card's quad (and with fx-layers its core's) at the render size. */
    static uint8_t layers[BENCH_MAX_RENDER_PIXELS];
    memset(layers, 0, sizeof(layers));
    const uint32_t passes = bench->fx == 3 ? 2u : 1u;
    for (uint32_t pass = 0u; pass < passes; ++pass) {
        const float scale = pass == 0u ? 1.0f : 0.5291503f;
        for (uint32_t index = 0u; index < count; ++index) {
            const FxCard *card = &cards[index];
            const float *p = card->position;
            const float clip_x = m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12];
            const float clip_y = m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13];
            const float clip_w = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15];
            const float cx = (clip_x / clip_w * 0.5f + 0.5f) * (float)BENCH_RENDER_WIDTH;
            const float cy = (0.5f - clip_y / clip_w * 0.5f) * (float)BENCH_RENDER_HEIGHT;
            const float half = card->half * scale * focal / clip_w * 0.5f * (float)BENCH_RENDER_HEIGHT;
            for (int y = (int)floorf(cy - half + 0.5f); y < (int)floorf(cy + half + 0.5f); ++y) {
                for (int x = (int)floorf(cx - half + 0.5f); x < (int)floorf(cx + half + 0.5f); ++x) {
                    if (x >= 0 && y >= 0 && x < (int)BENCH_RENDER_WIDTH && y < (int)BENCH_RENDER_HEIGHT &&
                        layers[y * (int)BENCH_RENDER_WIDTH + x] < 255u) {
                        layers[y * (int)BENCH_RENDER_WIDTH + x] += 1u;
                    }
                }
            }
        }
    }
    uint64_t fragments = 0u;
    uint32_t deepest = 0u;
    for (uint32_t index = 0u; index < BENCH_RENDER_WIDTH * BENCH_RENDER_HEIGHT; ++index) {
        fragments += layers[index];
        deepest = layers[index] > deepest ? layers[index] : deepest;
    }
    printf("BENCH fx %s: %u cards of %.0f render pixels at 1440 lines, %.3f M card fragments (%.0f a card%s), deepest "
        "%u\n", bench->mode, count, (double)pixels_each, (double)fragments / 1.0e6,
        (double)fragments / (double)count, bench->fx == 3 ? " with its core" : "", deepest);
    for (uint32_t pass = 0u; pass < passes; ++pass) {
        const uint32_t first = bench->instance_count;
        const float scale = pass == 0u ? 1.0f : 0.5291503f;
        for (uint32_t index = 0u; index < count; ++index) {
            const FxCard *card = &cards[index];
            float *instance = &bench->instances[(size_t)bench->instance_count++ * BENCH_FLOATS];
            memset(instance, 0, BENCH_FLOATS * sizeof(float));
            instance[0] = card->half * scale;
            instance[5] = card->half * scale;
            instance[10] = card->half * scale;
            instance[12] = card->position[0];
            instance[13] = card->position[1];
            instance[14] = card->position[2];
            instance[15] = 1.0f;
            instance[16] = instance[17] = instance[18] = instance[19] = 1.0f;
            if (bench->fx >= 4) {
                memcpy(&instance[20], card->custom, sizeof(card->custom));
            }
        }
        BTBHGPUSceneGeometryBatch batch;
        fill_batch(&batch, bench->puff, first, count);
        batch.unlit_enabled = 1u;
        batch.transparency_enabled = 1u;
        batch.blend_mode = BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA;
        batch.billboard_mode = BTBH_GPU_SCENE_BILLBOARD_FRONT;
        batch.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
        batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
        batch.spot_shadow_visible = 0u;
        batch.ssao_mode = (uint8_t)BTBH_GPU_SCENE_SSAO_NONE;
        batch.flags = (uint8_t)BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
        batch.uv_scale_x = 0.5f;
        batch.uv_scale_y = 0.5f;
        if (bench->fx <= 3) {
            /* (The plain cards: the body a comet, the core another cell.) */
            batch.albedo_texture = bench->fx_plain_atlas;
            batch.uv_offset_x = pass == 0u ? 0.0f : 0.5f;
        } else {
#if defined(BTBH_GPU_SCENE_HAS_SURFACE_FX_CARD)
            batch.surface_variant = BTBH_GPU_SCENE_SURFACE_FX_CARD;
            batch.albedo_texture = bench->fx_atlas;
            batch.orm_texture = bench->fx_ramp;
            batch.surface_time = 1.0f;
            batch.surface_parameters0[1] = 0.08f;
            batch.surface_parameters0[2] = 2.5f;
            batch.surface_parameters1[1] = -1.2f;
            batch.surface_parameters1[2] = bench->fx == 5 ? 1.0f : 0.0f;
#else
            continue;
#endif
        }
        bench->batches[bench->batch_count++] = batch;
    }
}

static void open_bench_window(BenchWindow *bench, BTBHGPUDevice *device, const char *directory, uint32_t number,
    uint32_t draws) {
    memset(bench, 0, sizeof(*bench));
    bench_list_item(SDL_getenv("BTBH_FRAME_BENCH_MODES"), number, "none", bench->mode, sizeof(bench->mode));
    if (strncmp(bench->mode, "ring", 4) == 0) {
        bench->ring.enabled = true;
        bench->ring.table = mode_has(bench->mode, "table");
        bench->ring.sorted = mode_has(bench->mode, "sorted");
        bench->ring.arena = mode_has(bench->mode, "arena");
        bench->ring.runs_off = mode_has(bench->mode, "noruns");
        bench->ring.one = mode_has(bench->mode, "one");
    } else {
        /* (table+noruns, table+arena: runs off, the kit pieces in the shared buffers.) */
        bench->ring.runs_off = mode_has(bench->mode, "noruns");
    }
    if (strncmp(bench->mode, "kit", 3) == 0) {
        BenchKit *kit = &bench->kit;
        kit->enabled = true;
        const int per_draw = atoi(bench->mode + 3);
        kit->per_draw = per_draw > 0 ? (uint32_t)per_draw : 1u;
        kit->instances = (uint32_t)bench_env_int("BTBH_FRAME_BENCH_INSTANCES", 6000, 32, 200000);
        kit->table = mode_has(bench->mode, "table");
        kit->mat2 = mode_has(bench->mode, "mat2");
        kit->no_shadow = mode_has(bench->mode, "noshadow");
        kit->ground_first = mode_has(bench->mode, "groundfirst");
        kit->f2b = mode_has(bench->mode, "f2b");
        kit->pre = mode_has(bench->mode, "pre");
        kit->pre_only = mode_has(bench->mode, "preonly");
        kit->prepass = mode_has(bench->mode, "prepass");
    }
    bench->rc = mode_has(bench->mode, "rc");
    bench->rc_low = mode_has(bench->mode, "low");
    bench->rc_tops = mode_has(bench->mode, "tops");
    bench->light = strncmp(bench->mode, "light-off", 9) == 0 ? 1 :
        (strncmp(bench->mode, "light-mixed", 11) == 0 ? 3 : (strncmp(bench->mode, "light", 5) == 0 ? 2 : 0));
    bench->smoke = strncmp(bench->mode, "smoke-off", 9) == 0 ? 1 :
        (strncmp(bench->mode, "smoke-soft", 10) == 0 ? 2 : (strncmp(bench->mode, "smoke-lit", 9) == 0 ? 3 :
        (strncmp(bench->mode, "smoke-shadow", 12) == 0 ? 4 : (strncmp(bench->mode, "smoke-ground", 12) == 0 ? 5 : 0))));
    bench->smoke_quarter = mode_has(bench->mode, "quarter");
    bench->fire = strncmp(bench->mode, "fire-off", 8) == 0 ? 1 :
        (strncmp(bench->mode, "fire-soft", 9) == 0 ? 3 : (strncmp(bench->mode, "fire", 4) == 0 ? 2 : 0));
    bench->fire_distance = mode_has(bench->mode, "dist");
    bench->plaza = mode_has(bench->mode, "plaza");
    bench->fx = strncmp(bench->mode, "fx-off", 6) == 0 ? 1 :
        (strncmp(bench->mode, "fx-plain", 8) == 0 ? 2 : (strncmp(bench->mode, "fx-layers", 9) == 0 ? 3 :
        (strncmp(bench->mode, "fx-polar", 8) == 0 ? 5 : (strncmp(bench->mode, "fx-lean", 7) == 0 ? 6 :
        (strncmp(bench->mode, "fx", 2) == 0 && (bench->mode[2] == '+' || bench->mode[2] == 0) ? 4 : 0)))));
    bench->fx_near = mode_has(bench->mode, "near");
    bench->distortion = strncmp(bench->mode, "dist-none", 9) == 0 ? 1 :
        (strncmp(bench->mode, "dist-off", 8) == 0 ? 2 : (strncmp(bench->mode, "dist-typical", 12) == 0 ? 3 :
        (strncmp(bench->mode, "dist-worst", 10) == 0 ? 4 : 0)));
    bench->cover = strncmp(bench->mode, "cover-off", 9) == 0 ? 1 :
        (strncmp(bench->mode, "cover-full", 10) == 0 ? 2 : (strncmp(bench->mode, "cover-coarse", 12) == 0 ? 3 :
        (strncmp(bench->mode, "cover-ice", 9) == 0 ? 4 : (strncmp(bench->mode, "cover-bits", 10) == 0 ? 5 : 0))));
    bench->ssr = mode_has(bench->mode, "ssr");
    bench->ssr_glass = mode_has(bench->mode, "glass");
    bench->ssr_wet = mode_has(bench->mode, "wet");
    bench->ssr_half = mode_has(bench->mode, "half");
    bench->split = mode_has(bench->mode, "split");
    bench->kaiju = mode_has(bench->mode, "kaiju");
    bench->pan = mode_has(bench->mode, "pan");
    bench->close = mode_has(bench->mode, "close");
#if !defined(BTBH_GPU_SCENE_HAS_VIEWS)
    if (bench->split) {
        fprintf(stderr, "+split needs 0.16.0's views\n");
        exit(1);
    }
#endif
    char title[64];
    (void)snprintf(title, sizeof(title), "BTBH frame bench %u", number);
    const BTBHGPUWindowDescriptor descriptor = {
        .title = title,
        .width = BENCH_WIDTH,
        .height = BENCH_HEIGHT,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    bench->window = btbh_gpu_window_create(&descriptor, &report);
    if (bench->window == NULL || btbh_gpu_window_claim(device, bench->window, &report) != BTBH_GPU_OK) {
        fprintf(stderr, "window: %s\n", report.message);
        exit(1);
    }
    if (bench_cpu_mode && bench_submit_mode) {
        btbh_gpu_window_set_frame_telemetry_enabled(bench->window, 1u);
    }
    {
        const int sun_map = bench_env_int("BTBH_FRAME_BENCH_SUN_MAP", 0, 0, 8192);
        if (sun_map >= 256 &&
            btbh_gpu_window_scene_set_directional_shadow_size(bench->window, (uint32_t)sun_map, (uint32_t)sun_map) ==
                0u) {
            fprintf(stderr, "the sun map's size %d isn't taken\n", sun_map);
            exit(1);
        }
    }
    for (uint32_t index = 0u; index < 11u; ++index) {
        (void)snprintf(bench->scene_shaders[index], sizeof(bench->scene_shaders[index]), "%s/%s%s", directory,
            scene_shader_names[index], BENCH_SHADER_EXTENSION);
    }
    for (uint32_t index = 0u; index < 3u; ++index) {
        (void)snprintf(bench->canvas_shaders[index], sizeof(bench->canvas_shaders[index]), "%s/%s%s", directory,
            canvas_shader_names[index], BENCH_SHADER_EXTENSION);
    }
    const char *mode = bench->mode;
    const float frame_index = strcmp(mode, "table-all") == 0 ? 3.0f : 255.0f;
    for (uint32_t piece = 0u; piece < BENCH_PIECES; ++piece) {
        bench->pieces[piece] = make_piece(bench->window, piece, frame_index, strcmp(mode, "table-none") == 0,
            !bench->ring.enabled && mode_has(mode, "arena"), &bench->piece_copies[piece]);
    }
    {
        float vertices[24u * BENCH_FLOATS];
        uint32_t indices[36];
        uint32_t vertex_count = 0u;
        uint32_t index_count = 0u;
        const float centre[3] = { 0.0f, -0.5f, 0.0f };
        const float half[3] = { 200.0f, 0.5f, 200.0f };
        add_box(vertices, &vertex_count, indices, &index_count, centre, half, 0.0f);
        BTBHGPUCustomMeshReport mesh_report;
        memset(&mesh_report, 0, sizeof(mesh_report));
        bench->ground = btbh_gpu_window_custom_mesh_create(bench->window, vertices, (uint32_t)sizeof(vertices),
            vertex_count, indices, index_count, &mesh_report);
        if (bench->ground == NULL) {
            fprintf(stderr, "ground: %s\n", mesh_report.message);
            exit(1);
        }
        keep_copy(&bench->ground_copy, vertices, vertex_count, indices, index_count);
    }
    if (bench->kaiju) {
        /* RFC 0021 phase 2: a unit cube for the kaiju's effects. */
        float vertices[24u * BENCH_FLOATS];
        uint32_t indices[36];
        uint32_t vertex_count = 0u;
        uint32_t index_count = 0u;
        const float centre[3] = { 0.0f, 0.0f, 0.0f };
        const float half[3] = { 0.5f, 0.5f, 0.5f };
        add_box(vertices, &vertex_count, indices, &index_count, centre, half, 255.0f);
        bench->cube = bench_mesh(bench->window, vertices, vertex_count, indices, index_count, false);
    }
    if (bench->cover != 0) {
        /* RFC 0020: the river, a thin strip on the ground across the city. */
        float vertices[24u * BENCH_FLOATS];
        uint32_t indices[36];
        uint32_t vertex_count = 0u;
        uint32_t index_count = 0u;
        const float centre[3] = { 0.0f, 0.02f, 14.0f };
        const float half[3] = { 100.0f, 0.02f, 6.0f };
        add_box(vertices, &vertex_count, indices, &index_count, centre, half, 255.0f);
        BTBHGPUCustomMeshReport mesh_report;
        memset(&mesh_report, 0, sizeof(mesh_report));
        bench->river = btbh_gpu_window_custom_mesh_create(bench->window, vertices, (uint32_t)sizeof(vertices),
            vertex_count, indices, index_count, &mesh_report);
        if (bench->river == NULL) {
            fprintf(stderr, "river: %s\n", mesh_report.message);
            exit(1);
        }
#if defined(BTBH_GPU_SCENE_HAS_COVER)
        BTBHGPUSceneCover cover;
        memset(&cover, 0, sizeof(cover));
        if (bench->cover == 2 || bench->cover == 3) {
            BTBHGPUSceneCoverLayer *snow = &cover.layers[0];
            snow->color[0] = 0.034f;
            snow->color[1] = 0.036f;
            snow->color[2] = 0.041f;
            snow->amount = 0.8f;
            snow->slope_degrees = 55.0f;
            snow->edge_degrees = 6.0f;
            snow->edge_noise_degrees = 14.0f;
            snow->noise_scale = 1.6f;
            snow->bump = 0.4f;
            snow->pattern = BTBH_GPU_SCENE_COVER_SNOW;
            snow->flags = bench->cover == 3 ? (uint8_t)BTBH_GPU_SCENE_COVER_LAYER_COARSE : 0u;
            /* (0.19.1: the options that take COARSE's saving apart.) */
            if (mode_has(bench->mode, "tiny")) {
                snow->amount = 0.001f;
                snow->edge_noise_degrees = 0.0f;
            }
            if (mode_has(bench->mode, "nobump")) {
                snow->bump = 0.0f;
            }
            if (mode_has(bench->mode, "nonoise")) {
                snow->edge_noise_degrees = 0.0f;
            }
            if (mode_has(bench->mode, "walls")) {
                snow->amount = 0.25f;
            }
        }
        BTBHGPUSceneReport cover_report;
        if (btbh_gpu_window_scene_set_cover(bench->window, &cover, &cover_report) != BTBH_GPU_OK) {
            fprintf(stderr, "set_cover: %s\n", cover_report.message);
            exit(1);
        }
#endif
    }
    if (bench->fire != 0) {
        bench->fire_atlas = fire_texture(bench->window);
        if (bench->smoke == 0) {
            bench->smoke_atlas = smoke_texture(bench->window, false);
        }
    }
    if (bench->fx >= 2) {
        bench->fx_plain_atlas = fx_texture(bench->window, false);
        bench->fx_atlas = fx_texture(bench->window, true);
        bench->fx_ramp = fx_ramp_texture(bench->window);
    }
    if (bench->smoke != 0 || bench->fire != 0 || bench->fx != 0) {
        if (bench->smoke != 0) {
            bench->smoke_atlas = smoke_texture(bench->window, false);
            bench->smoke_normals = smoke_texture(bench->window, true);
        }
        /* The puff: a quad over local x and y facing +z, tangent +x, uv 0..1. */
        float vertices[4u * BENCH_FLOATS];
        memset(vertices, 0, sizeof(vertices));
        static const float corners[4][2] = { { -1.0f, 1.0f }, { 1.0f, 1.0f }, { 1.0f, -1.0f }, { -1.0f, -1.0f } };
        for (uint32_t corner = 0u; corner < 4u; ++corner) {
            float *vertex = &vertices[corner * BENCH_FLOATS];
            vertex[0] = corners[corner][0];
            vertex[1] = corners[corner][1];
            vertex[5] = 1.0f;
            vertex[6] = 0.5f * corners[corner][0] + 0.5f;
            vertex[7] = 0.5f - 0.5f * corners[corner][1];
            vertex[8] = 1.0f;
            vertex[11] = 1.0f;
            vertex[12] = vertex[13] = vertex[14] = vertex[15] = 1.0f;
            vertex[20] = 1.0f;
        }
        const uint32_t indices[6] = { 0u, 1u, 2u, 0u, 2u, 3u };
        BTBHGPUCustomMeshReport mesh_report;
        memset(&mesh_report, 0, sizeof(mesh_report));
        bench->puff = btbh_gpu_window_custom_mesh_create(bench->window, vertices, (uint32_t)sizeof(vertices), 4u,
            indices, 6u, &mesh_report);
        if (bench->puff == NULL) {
            fprintf(stderr, "puff: %s\n", mesh_report.message);
            exit(1);
        }
    }
    bench->albedo = noise_texture(bench->window, 11u, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB);
    bench->normal = noise_texture(bench->window, 12u, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    bench->orm = noise_texture(bench->window, 13u, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
#if defined(BTBH_GPU_SCENE_HAS_WORLD_DETAIL_TABLE)
    if (strncmp(mode, "table", 5) == 0 || bench->ring.table || bench->kit.table) {
        /* v2's macro maps: class k's normal at layer 2k, its ORM at 2k + 1, 512^2 with mips. */
        uint8_t *layers[16];
        for (uint32_t layer = 0u; layer < 16u; ++layer) {
            layers[layer] = noise_pixels(512u, 100u + layer);
        }
        BTBHGPUTextureReport texture_report;
        bench->maps = btbh_gpu_window_texture_array_create_rgba8_ex(bench->window, (const uint8_t *const *)layers,
            512u, 512u, 16u, 1u, BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT,
            BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &texture_report);
        for (uint32_t layer = 0u; layer < 16u; ++layer) {
            free(layers[layer]);
        }
        if (bench->maps == NULL) {
            fprintf(stderr, "array: %s\n", texture_report.message);
            exit(1);
        }
        for (uint32_t entry = 0u; entry < 8u; ++entry) {
            BTBHGPUSceneWorldDetailTableEntry *e = &bench->entries[entry];
            memset(e, 0, sizeof(*e));
            e->level_tile[0] = 1.5f + 0.25f * (float)entry;
            e->level_tile[1] = e->level_tile[0];
            e->wall_tile[0] = 1.0f + 0.2f * (float)entry;
            e->wall_tile[1] = e->wall_tile[0];
            e->normal_layer = (uint8_t)(2u * entry);
            e->orm_layer = (uint8_t)(2u * entry + 1u);
        }
        bench->table.map_layers = strcmp(mode, "table-off") == 0 ? NULL : bench->maps;
        bench->table.entries = bench->entries;
        bench->table.entry_count = 8u;
        bench->table.seed_component = 4u;
    }
#endif
#if defined(BTBH_GPU_SCENE_HAS_HEIGHT_LIFT)
    if (strncmp(mode, "lift", 4) == 0 && strncmp(mode, "lift-flat", 9) != 0) {
        /* A field over the city's lots (x -96..96, z -72..72), one sample a unit. */
        enum { FIELD_W = 193, FIELD_H = 145 };
        float *heights = malloc(sizeof(float) * FIELD_W * FIELD_H);
        if (heights == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(1);
        }
        for (uint32_t j = 0u; j < FIELD_H; ++j) {
            for (uint32_t i = 0u; i < FIELD_W; ++i) {
                heights[j * FIELD_W + i] = 1.5f + 1.2f * sinf(0.07f * (float)i) * cosf(0.05f * (float)j) +
                    0.3f * sinf(0.31f * (float)(i + j));
            }
        }
        BTBHGPUTextureReport texture_report;
        bench->field = btbh_gpu_window_heightfield_create(bench->window, heights, FIELD_W, FIELD_H, &texture_report);
        free(heights);
        if (bench->field == NULL) {
            fprintf(stderr, "heightfield: %s\n", texture_report.message);
            exit(1);
        }
        memset(&bench->lift, 0, sizeof(bench->lift));
        bench->lift.heightfield = bench->field;
        bench->lift.world_to_uv[0] = 1.0f / (float)FIELD_W;
        bench->lift.world_to_uv[1] = 1.0f / (float)FIELD_H;
        bench->lift.world_to_uv[2] = 0.5f / (float)FIELD_W + 96.0f / (float)FIELD_W;
        bench->lift.world_to_uv[3] = 0.5f / (float)FIELD_H + 72.0f / (float)FIELD_H;
        bench->lift.flags = strncmp(mode, "lift-keep", 9) == 0 ? BTBH_GPU_SCENE_HEIGHT_LIFT_KEEP_NORMALS : 0u;
    }
#endif
    build_frame(bench, draws);
    if (bench->kaiju) {
        bench->motions = calloc((size_t)bench->instance_count * 4u, sizeof(float));
        kaiju_place(bench, 0u);
    }
    if (bench->ring.enabled) {
        build_ring(bench);
    }
    if (bench->rc) {
        build_occlusion(bench);
    }
}

/* The window's post: the cascades as its mode asks. */
static BTBHGPUScenePost window_post(const BenchWindow *bench, const BTBHGPUScenePost *post) {
    BTBHGPUScenePost result = *post;
    if (bench->ssr) {
        /* v2's reflections (visuals.rs: the day's mood 5, max roughness 0.35, distance 24, thickness 0.6; light.rs
           post_flags: surface reflectivity and facing hits). */
        result.ssr_intensity = 5.0f;
        result.ssr_max_roughness = 0.35f;
        result.ssr_max_distance = 24.0f;
        result.ssr_thickness = 0.6f;
        result.flags |= (uint8_t)(BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY | BTBH_GPU_SCENE_POST_SSR_FACING_HITS);
        if (mode_has(bench->mode, "floor")) {
            /* The pass with nothing reflecting: every pixel takes the early exit. */
            result.ssr_max_roughness = 0.0001f;
        }
#if defined(BTBH_GPU_SCENE_HAS_SSR_HALF_RESOLUTION)
        if (bench->ssr_half) {
            result.flags |= (uint8_t)BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION;
        }
#endif
    }
#if defined(BTBH_GPU_SCENE_HAS_LEAN_SCENE_SHADERS)
    if (mode_has(bench->mode, "lean")) {
        /* (0.24.0, RFC 0022: +lean, the lean scene shaders.) */
        result.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    }
#endif
#if defined(BTBH_GPU_SCENE_HAS_LEAN_LAMPS)
    if (mode_has(bench->mode, "lamps")) {
        /* (0.36.0, RFC 0032 phase 1a: +lamps, the lean files' lamps and point lights.) */
        result.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_LAMPS;
    }
#endif
    if (mode_has(bench->mode, "contact")) {
        /* (0.36.0, RFC 0032 phase 2: +contact, the HBAO's contact mode, v2's High.) */
        result.ssao_contact = 1u;
    }
    if (mode_has(bench->mode, "noao")) {
        /* (0.36.0, RFC 0032: +noao, no HBAO: the opaque pass into the colour target alone.) */
        result.ssao_enabled = 0u;
    }
#if defined(BTBH_GPU_SCENE_HAS_LEAN_FX_CARDS)
    if (bench->fx == 6) {
        /* (0.28.0, RFC 0026: fx-lean, the FX cards' lean cut.) */
        result.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_FX_CARDS;
    }
#endif
    if (bench->split) {
        /* v2's split (split_view.rs): two views never run FSR 3; FSR 1 (none at native 4K) and SMAA medium in its
           place. (RFC 0021's experiment set SMAA high here, 2: the reflections' times don't depend on it.) */
        if (result.upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3) {
            result.upscale_mode = BENCH_RENDER_WIDTH == BENCH_WIDTH ? BTBH_GPU_SCENE_UPSCALE_LINEAR
                                                                     : BTBH_GPU_SCENE_UPSCALE_FSR1;
        }
        result.anti_aliasing = 1u;
    }
    if (bench->kit.f2b) {
        result.opaque_sort = BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK;
    }
    /* (0.27.0's bench: +linear, or the phone TAAU in place of the preset's upscale, the anti-aliasing off.) */
    if (mode_has(bench->mode, "linear")) {
        result.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
        result.anti_aliasing = 0u;
    }
#if defined(BTBH_GPU_SCENE_HAS_TAAU_PHONE)
    if (mode_has(bench->mode, "taau") || mode_has(bench->mode, "taau_all") || mode_has(bench->mode, "taau_box") ||
        mode_has(bench->mode, "taau_box_all")) {
        result.upscale_mode = BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE;
        result.anti_aliasing = 0u;
        result.taau_flags = (uint8_t)(
            (mode_has(bench->mode, "taau_all") || mode_has(bench->mode, "taau_box_all")
                ? BTBH_GPU_SCENE_TAAU_MOVING_ALL : 0u) |
            (mode_has(bench->mode, "taau_box") || mode_has(bench->mode, "taau_box_all")
                ? BTBH_GPU_SCENE_TAAU_MOVING_BOXES : 0u));
    }
#endif
    if (bench->distortion != 0) {
        /* v2's bloom, so the frame runs the HDR composite with or without the distortion. */
        result.bloom_enabled = 1u;
        result.bloom_intensity = 0.6f;
        result.bloom_threshold = 1.0f;
        result.bloom_soft_knee = 0.5f;
        result.bloom_scatter = 0.7f;
#if defined(BTBH_GPU_SCENE_HAS_DISTORTION)
        if (bench->distortion >= 2) {
            result.flags |= (uint8_t)BTBH_GPU_SCENE_POST_DISTORTION;
        }
#endif
    }
    if (!bench->rc) {
        return result;
    }
    BTBHGPUSceneRadianceCascades *cascades = &result.radiance_cascades;
    cascades->tier = bench->rc_low ? BTBH_GPU_SCENE_RC_LOW : BTBH_GPU_SCENE_RC_HIGH;
    cascades->auto_frame_budget_milliseconds = 16.0f;
    cascades->indirect_intensity = 1.0f;
    cascades->hero_omni_emitter_index = -1;
    cascades->additive = 1u;
    cascades->emitter_count = BENCH_RC_EMITTERS;
    cascades->emitters = bench->emitters;
    cascades->occlusion_cascade_count = 1u;
    cascades->occlusion_cascades[0].origin_world_x = -64.0f;
    cascades->occlusion_cascades[0].origin_world_z = -64.0f;
    cascades->occlusion_cascades[0].cell_size = bench->rc_low ? 1.0f : 0.5f;
    cascades->occlusion_cascades[0].width = bench->rc_low ? BENCH_RC_FIELD / 2u : BENCH_RC_FIELD;
    cascades->occlusion_cascades[0].height = cascades->occlusion_cascades[0].width;
    cascades->occlusion_cascades[0].revision = 1u;
    cascades->occlusion_cascades[0].samples = bench->occlusion;
#if defined(BTBH_GPU_SCENE_HAS_RC_SOURCE_TOPS)
    cascades->source_tops = bench->rc_tops ? 1u : 0u;
#endif
    return result;
}

/* The window's lighting: the smoke modes add the fires' and four neon signs' point lights, and a second row of lamps. */
static BTBHGPUSceneLighting window_lighting(const BenchWindow *bench, const BTBHGPUSceneLighting *lighting) {
    BTBHGPUSceneLighting result = *lighting;
    if (bench->ssr_wet) {
        result.surface_wetness = 1.0f;
    }
    if (bench->light != 0) {
        result.window_glow = 1.5f;
    }
    if (mode_has(bench->mode, "lens") && !(result.window_glow >= 0.3f)) {
        /* (0.38.0, RFC 0033: +lens, v2's storm by day: its panes and signs at 0.3.) */
        result.window_glow = 0.3f;
    }
    if (mode_has(bench->mode, "rain")) {
        /* (RFC 0021 phase 2: +rain, v2's downpour: rings where drops land on the wet ground.) */
        result.rain = 1.0f;
    }
    if (mode_has(bench->mode, "night")) {
        /* (RFC 0021 phase 2: +night, v2's night: the sun and the sky low, the lamps and the kaiju's glow the light.) */
        result.directional_energy = 0.08f;
        result.ambient_energy = 0.05f;
    }
    if (mode_has(bench->mode, "tent") || mode_has(bench->mode, "pcf")) {
        /* (0.23.0: +tent, the sun's tent filter, v2's Low preset's, instead of the soft one; +pcf the tent through
           comparison taps, as +tent before 0.23.0.) */
        result.directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_TENT;
#if defined(BTBH_GPU_SCENE_HAS_SHADOW_FILTER_TENT_PCF)
        if (mode_has(bench->mode, "pcf")) {
            result.directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF;
        }
#endif
    }
    if (mode_has(bench->mode, "wide")) {
        /* (0.23.0: +wide, the sun's softness 2, v2's night: the tent's radius 3 texels, +pcf's 9 taps.) */
        result.directional_shadow_softness = 2.0f;
    }
#if defined(BTBH_GPU_SCENE_HAS_SPOT_OCCLUDER_FLAGS)
    if (mode_has(bench->mode, "spot")) {
        /* (0.36.0's bench, RFC 0032: +spot, the sun's shadow off and the kaiju's spot share over the city, through the
           sun map's view.) */
        memcpy(result.spot_shadow_view_projection, result.directional_shadow_view_projection,
            sizeof(result.spot_shadow_view_projection));
        result.spot_position_x = -result.directional_x;
        result.spot_position_y = -result.directional_y;
        result.spot_position_z = -result.directional_z;
        result.spot_direction_x = result.directional_x;
        result.spot_direction_y = result.directional_y;
        result.spot_direction_z = result.directional_z;
        result.spot_range = 300.0f;
        result.spot_energy = 0.0f;
        result.spot_shadow_enabled = 1u;
        result.spot_shadow_is_omni = 0u;
        result.spot_shadow_softness = 1.0f;
        result.spot_occluder_shadow_strength = 0.8f;
        result.spot_occluder_shadow_reach = 10000.0f;
        result.spot_occluder_flags =
            (uint8_t)(BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY | BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC);
        result.directional_shadow_enabled = 0u;
    }
#endif
    if (bench->kaiju && result.point_light_count < 8u) {
        /* RFC 0021 phase 2: the kaiju's glow lights the street round it, moving with its middle cube. */
        const float *middle = &bench->instances[(size_t)bench->kaiju_first * BENCH_FLOATS + 12u];
        float *point = result.point_lights[result.point_light_count++];
        point[0] = middle[0];
        point[1] = middle[1] + 1.0f;
        point[2] = middle[2];
        point[3] = 12.0f;
        point[4] = 1.0f;
        point[5] = 0.75f;
        point[6] = 0.3f;
        point[7] = 3.0f;
    }
    if (bench->smoke == 0) {
        return result;
    }
#if defined(BTBH_GPU_SCENE_HAS_PARTICLE_SHADOW)
    if (bench->smoke >= 4) {
        result.particle_shadow = (uint8_t)((bench->smoke == 5 ? BTBH_GPU_SCENE_PARTICLE_SHADOW_GROUND
                                                              : BTBH_GPU_SCENE_PARTICLE_SHADOW_PARTICLES) |
            (bench->smoke_quarter ? BTBH_GPU_SCENE_PARTICLE_SHADOW_QUARTER : 0u));
    }
#endif
    static const float neon[SMOKE_NEON][3] = {
        { -30.0f, 4.0f, 15.0f }, { 30.0f, 4.0f, -15.0f }, { -36.0f, 4.0f, -16.0f }, { 36.0f, 4.0f, 17.0f },
    };
    result.point_light_count = SMOKE_LIGHTS + SMOKE_NEON;
    for (uint32_t light = 0u; light < SMOKE_LIGHTS + SMOKE_NEON; ++light) {
        float *point = result.point_lights[light];
        const bool fire = light < SMOKE_LIGHTS;
        point[0] = fire ? smoke_fires[light][0] : neon[light - SMOKE_LIGHTS][0];
        point[1] = fire ? 1.0f : neon[light - SMOKE_LIGHTS][1];
        point[2] = fire ? smoke_fires[light][1] : neon[light - SMOKE_LIGHTS][2];
        point[3] = fire ? 11.0f : 12.0f;
        point[4] = fire ? 1.0f : 0.9f;
        point[5] = fire ? 0.5f : 0.3f;
        point[6] = fire ? 0.2f : 1.0f;
        point[7] = fire ? 2.0f : 1.2f;
    }
    const uint32_t first_lamp = result.lamp_count;
    for (uint32_t lamp = 0u; lamp < 8u && first_lamp + lamp < BTBH_GPU_SCENE_MAX_LAMPS; ++lamp) {
        float *position = result.lamp_position_reach[first_lamp + lamp];
        position[0] = -35.0f + 10.0f * (float)lamp;
        position[1] = 3.0f;
        position[2] = 16.0f;
        position[3] = 15.0f;
        memcpy(result.lamp_color_energy[first_lamp + lamp], result.lamp_color_energy[0], 4u * sizeof(float));
        result.lamp_count += 1u;
    }
    return result;
}

static BTBHGPUSceneLighting bench_lighting(void) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    lighting.ambient_red = 0.8f;
    lighting.ambient_green = 0.85f;
    lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = 0.35f;
    const float sun[3] = { 40.0f, 100.0f, 30.0f };
    lighting.directional_x = -sun[0];
    lighting.directional_y = -sun[1];
    lighting.directional_z = -sun[2];
    lighting.directional_energy = 2.5f;
    lighting.directional_red = 1.0f;
    lighting.directional_green = 0.95f;
    lighting.directional_blue = 0.9f;
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    lighting.spot_outer_cutoff = 0.0f;
    float forward[3] = { -sun[0], -sun[1], -sun[2] };
    normalize3(forward);
    const float world_up[3] = { 0.0f, 0.0f, 1.0f };
    float side[3];
    cross3(forward, world_up, side);
    normalize3(side);
    float up[3];
    cross3(side, forward, up);
    const float view[16] = {
        side[0], up[0], -forward[0], 0.0f,
        side[1], up[1], -forward[1], 0.0f,
        side[2], up[2], -forward[2], 0.0f,
        -dot3(sun, side), -dot3(sun, up), dot3(sun, forward), 1.0f,
    };
    const float scale = 1.0f / 70.0f;
    const float range = 1.0f / (1.0f - 300.0f);
    const float orthographic[16] = {
        scale, 0.0f, 0.0f, 0.0f,
        0.0f, scale, 0.0f, 0.0f,
        0.0f, 0.0f, range, 0.0f,
        0.0f, 0.0f, range, 1.0f,
    };
    multiply(orthographic, view, lighting.directional_shadow_view_projection);
    lighting.directional_shadow_enabled = 1u;
    lighting.directional_shadow_softness = 1.0f;
    lighting.directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_SOFT;
    lighting.lamp_count = 8u;
    lighting.lamp_core_radius = 0.5f;
    for (uint32_t lamp = 0u; lamp < 8u; ++lamp) {
        lighting.lamp_position_reach[lamp][0] = -40.0f + 10.0f * (float)lamp;
        lighting.lamp_position_reach[lamp][1] = 3.0f;
        lighting.lamp_position_reach[lamp][2] = -10.0f + 3.0f * (float)(lamp % 5u);
        lighting.lamp_position_reach[lamp][3] = 15.0f;
        lighting.lamp_color_energy[lamp][0] = 1.0f;
        lighting.lamp_color_energy[lamp][1] = 0.8f;
        lighting.lamp_color_energy[lamp][2] = 0.6f;
        lighting.lamp_color_energy[lamp][3] = 0.3f;
    }
    /* (0.36.0's bench: BTBH_FRAME_BENCH_LAMPS, fewer than the 8, or more in a second row.) */
    const uint32_t lamps = (uint32_t)bench_env_int("BTBH_FRAME_BENCH_LAMPS", 8, 0, 16);
    for (uint32_t lamp = 8u; lamp < lamps; ++lamp) {
        lighting.lamp_position_reach[lamp][0] = -35.0f + 10.0f * (float)(lamp - 8u);
        lighting.lamp_position_reach[lamp][1] = 3.0f;
        lighting.lamp_position_reach[lamp][2] = 4.0f + 3.0f * (float)(lamp % 3u);
        lighting.lamp_position_reach[lamp][3] = 15.0f;
        memcpy(lighting.lamp_color_energy[lamp], lighting.lamp_color_energy[0], 4u * sizeof(float));
    }
    lighting.lamp_count = lamps;
    return lighting;
}

/* The Deck preset's post: FSR 1 from 75 %, HBAO, FXAA. */
static BTBHGPUScenePost bench_post(void) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 4.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_REINHARD;
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR1;
    post.ssao_enabled = 2u;
    post.anti_aliasing = 1u;
    return post;
}

#if defined(BTBH_FRAME_BENCH_INTERNAL)
/* RFC 0021: BTBH_FRAME_BENCH_DUMP=<dir>, the PNG the next frame's finished scene goes to (empty: none). */
static char bench_dump_path[1200];
#endif

#if defined(BTBH_GPU_SCENE_HAS_DISTORTION)
/* RFC 0018's sources (see the modes above); time animates the haze. */
static uint32_t distortion_sources(int set, float time, BTBHGPUSceneDistortionSource *sources) {
    uint32_t count = 0u;
    if (set == 3) {
        const float rings[2][2] = {{-30.0f, 10.0f}, {25.0f, -15.0f}};
        for (uint32_t index = 0u; index < 2u; ++index) {
            BTBHGPUSceneDistortionSource *source = &sources[count++];
            memset(source, 0, sizeof(*source));
            source->shape = BTBH_GPU_SCENE_DISTORTION_RING;
            source->flags = BTBH_GPU_SCENE_DISTORTION_FLAT;
            source->position[0] = rings[index][0];
            source->position[2] = rings[index][1];
            source->radius = 18.0f;
            source->width = 6.0f;
            source->strength = 16.0f;
            source->chroma = 0.3f;
        }
        for (uint32_t index = 0u; index < 6u; ++index) {
            BTBHGPUSceneDistortionSource *source = &sources[count++];
            memset(source, 0, sizeof(*source));
            source->shape = BTBH_GPU_SCENE_DISTORTION_DISC;
            source->mode = BTBH_GPU_SCENE_DISTORTION_HAZE;
            source->position[0] = -60.0f + 25.0f * (float)index;
            source->position[1] = 3.0f;
            source->position[2] = index % 2u == 0u ? 20.0f : -20.0f;
            source->radius = 12.0f;
            source->strength = 2.5f;
            source->haze_scale = 0.5f;
            source->haze_speed = 0.8f;
        }
        for (uint32_t index = 0u; index < 4u; ++index) {
            BTBHGPUSceneDistortionSource *source = &sources[count++];
            memset(source, 0, sizeof(*source));
            source->shape = BTBH_GPU_SCENE_DISTORTION_DISC;
            source->position[0] = index % 2u == 0u ? -20.0f : 20.0f;
            source->position[1] = 6.0f;
            source->position[2] = index < 2u ? -30.0f : 30.0f;
            source->radius = 7.0f;
            source->strength = 8.0f;
            source->chroma = 0.5f;
        }
    } else if (set == 4) {
        BTBHGPUSceneDistortionSource *haze = &sources[count++];
        memset(haze, 0, sizeof(*haze));
        haze->shape = BTBH_GPU_SCENE_DISTORTION_DISC;
        haze->mode = BTBH_GPU_SCENE_DISTORTION_HAZE;
        haze->flags = BTBH_GPU_SCENE_DISTORTION_FLAT;
        haze->radius = 160.0f;
        haze->strength = 2.0f;
        haze->haze_scale = 0.4f;
        haze->haze_speed = 0.8f;
        for (uint32_t index = 0u; index < 20u; ++index) {
            BTBHGPUSceneDistortionSource *source = &sources[count++];
            memset(source, 0, sizeof(*source));
            source->shape = BTBH_GPU_SCENE_DISTORTION_RING;
            source->flags = BTBH_GPU_SCENE_DISTORTION_FLAT;
            source->position[0] = -60.0f + 30.0f * (float)(index % 5u);
            source->position[2] = -40.0f + (80.0f / 3.0f) * (float)(index / 5u);
            source->radius = 24.0f;
            source->width = 10.0f;
            source->strength = 18.0f;
            source->chroma = 0.3f;
        }
    }
    (void)time;
    return count;
}
#endif

static void run_frame(BenchWindow *bench, const BenchCamera *camera, const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post, uint32_t number, int round, bool with_ring) {
    BTBHGPUSceneReport report;
    const uint32_t batch_count = bench->batch_count - (with_ring ? 0u : bench->ring.batch_count);
    if (bench->ring.runs_off) {
        (void)SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_RUNS", "0", true);
    }
    const bool all_targets = mode_has(bench->mode, "alltargets");
    if (all_targets) {
        /* (0.36.0's bench, RFC 0032 phase 2: +alltargets, the opaque pass into every target, as 0.35.0.) */
        (void)SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_READ_TARGETS", "0", true);
    }
    if (bench->kaiju) {
        kaiju_place(bench, bench->anim_frame);
        /* (The water's waves and the rain's rings move with the frames, as in v2.) */
        for (uint32_t index = 0u; index < bench->batch_count; ++index) {
            bench->batches[index].surface_time = (float)bench->anim_frame / 60.0f;
        }
    }
    BTBHGPUScenePost frame_post = window_post(bench, post);
    /* (0.27.0's bench: the phone TAAU, upscale mode 4, takes the cubes' motions too.) */
    if (bench->kaiju && (frame_post.upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3 || frame_post.upscale_mode == 4u)) {
        frame_post.temporal_instance_motions = bench->motions;
        frame_post.temporal_instance_motion_count = bench->instance_count;
    }
    post = &frame_post;
    const BTBHGPUSceneLighting frame_lighting = window_lighting(bench, lighting);
    lighting = &frame_lighting;
    BenchCamera panned;
    if (bench->pan || bench->close) {
        /* (+close: v2's scale, about 76 render pixels a unit at a 1440-line render, looking at the effects' middle.) */
        const float shift = bench->pan ? (bench->close ? 2.0f : 8.0f) * sinf(6.2831853f * (float)bench->anim_frame / 240.0f)
                                       : 0.0f;
        const float eye[3] = { shift, bench->close ? 14.0f : 95.0f, bench->close ? 23.0f : 95.0f };
        const float centre[3] = { shift, 0.0f, bench->close ? 9.0f : 0.0f };
        panned = look_at(eye, centre, 0.9f, (float)BENCH_WIDTH / (float)BENCH_HEIGHT);
        camera = &panned;
    }
    bench->anim_frame += 1u;
#if defined(BTBH_GPU_SCENE_HAS_DISTORTION)
    if (bench->distortion >= 3) {
        BTBHGPUSceneDistortionSource sources[32];
        const float time = (float)(round < 0 ? 0 : round) * 0.25f;
        const uint32_t count = distortion_sources(bench->distortion, time, sources);
        BTBHGPUSceneReport set_report;
        if (btbh_gpu_window_scene_set_distortion(bench->window, sources, count, time, &set_report) != BTBH_GPU_OK) {
            fprintf(stderr, "set_distortion: %s\n", set_report.message);
            exit(1);
        }
    }
#endif
    if (bench_sampling && round >= 0) {
        bench_sampler_set_tag((int)number);
    }
    const uint64_t started = SDL_GetTicksNS();
    BTBHGPUResult presented = BTBH_GPU_OK;
#if defined(BTBH_GPU_SCENE_HAS_VIEWS)
    /* Two views: the window's +split (v2's split, cameras 40 units apart; window_post sets its upscaler and SMAA) or
       BTBH_FRAME_BENCH_VIEWS=2 (the co-op split, 16 units apart; the post as it is). */
    const BenchCamera *view_cameras = bench->split ? bench_split_cameras
                                                   : (bench_view_count == 2u ? bench_view_cameras : NULL);
    BenchCamera close_cameras[2];
    if (bench->split && bench->close) {
        /* (RFC 0021 phase 2: +close with +split, the views' cameras at v2's scale, 4 units apart, panning with +pan.) */
        for (uint32_t view = 0u; view < 2u; ++view) {
            const float shift = camera->position[0] + (view == 0u ? -2.0f : 2.0f);
            const float eye[3] = { shift, 14.0f, 23.0f };
            const float centre[3] = { shift, 0.0f, 9.0f };
            close_cameras[view] = look_at(eye, centre, 0.9f, (float)BENCH_WIDTH / (float)BENCH_HEIGHT);
        }
        view_cameras = close_cameras;
    }
    if (view_cameras != NULL) {
        BTBHGPUSceneView views[2];
        memset(views, 0, sizeof(views));
        for (uint32_t view = 0u; view < 2u; ++view) {
            const BenchCamera *eye = &view_cameras[view];
            memcpy(views[view].view_projection, eye->view_projection, sizeof(views[view].view_projection));
            memcpy(views[view].right, eye->right, sizeof(views[view].right));
            memcpy(views[view].up, eye->up, sizeof(views[view].up));
            memcpy(views[view].position, eye->position, sizeof(views[view].position));
            /* The left half for the first view, the right half for the second (split down the middle). */
            views[view].clip[0] = view == 0u ? -1.0f : 1.0f;
            views[view].clip[2] = (view == 0u ? 0.5f : -0.5f) * (float)BENCH_WIDTH;
        }
        presented = btbh_gpu_window_scene_present_views(bench->window,
            bench->scene_shaders[0], bench->scene_shaders[1], bench->scene_shaders[2], bench->scene_shaders[3],
            bench->scene_shaders[4], bench->scene_shaders[5], bench->scene_shaders[6], bench->scene_shaders[7],
            bench->scene_shaders[8], bench->scene_shaders[9], bench->scene_shaders[10],
            BENCH_SHADER_FORMAT, BENCH_RENDER_WIDTH, BENCH_RENDER_HEIGHT, views, 2u, lighting, post,
            bench->instances, bench->instance_count, bench->instance_count, bench->batches, NULL, NULL, batch_count,
            90u, 110u, 140u, 255u, NULL, &report);
    } else
#endif
    {
        presented = btbh_gpu_window_scene_present_instances(bench->window,
            bench->scene_shaders[0], bench->scene_shaders[1], bench->scene_shaders[2], bench->scene_shaders[3],
            bench->scene_shaders[4], bench->scene_shaders[5], bench->scene_shaders[6], bench->scene_shaders[7],
            bench->scene_shaders[8], bench->scene_shaders[9], bench->scene_shaders[10],
            BENCH_SHADER_FORMAT, BENCH_RENDER_WIDTH, BENCH_RENDER_HEIGHT,
            camera->view_projection, camera->right, camera->up, camera->position, lighting, post,
            bench->instances, bench->instance_count, bench->instance_count, bench->batches, batch_count,
            90u, 110u, 140u, 255u, &report);
    }
    const double present_milliseconds = (double)(SDL_GetTicksNS() - started) / 1.0e6;
    if (bench->ring.runs_off) {
        (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_RUNS");
    }
    if (all_targets) {
        (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_READ_TARGETS");
    }
    if (presented != BTBH_GPU_OK) {
        fprintf(stderr, "present: %s\n", report.message);
        exit(1);
    }
#if defined(BTBH_GPU_SCENE_HAS_DISTORTION)
    if (bench->distortion >= 3 && report.distortion_sources_drawn == 0u) {
        fprintf(stderr, "the distortion drew no source\n");
        exit(1);
    }
#endif
    if (bench->rc && report.radiance_cascades.active_tier == BTBH_GPU_SCENE_RC_OFF) {
        fprintf(stderr, "the cascades didn't run (fallback %d)\n", (int)report.radiance_cascades.fallback_reason);
        exit(1);
    }
#if defined(BTBH_FRAME_BENCH_INTERNAL)
    if (bench_dump_path[0] != 0) {
        /* The finished scene copied into a target and read back (a hidden window has no swapchain image). A dump frame
           (round -1, after the timed rounds) skips the canvas, so it prints no "BENCH cpu" line. */
        BTBHGPUTextureReport target_report;
        BTBHGPUTexture *target = btbh_gpu_window_render_target_create(bench->window, BENCH_WIDTH, BENCH_HEIGHT,
            BTBH_GPU_TEXTURE_FILTER_LINEAR, &target_report);
        BTBHGPUTextureReport copied;
        if (target == NULL || btbh_gpu_window_copy_pending_scene_texture(bench->window, target, &copied) != BTBH_GPU_OK) {
            fprintf(stderr, "dump: no copy\n");
            exit(1);
        }
        SDL_GPUDevice *device = bench->window->device->gpu;
        const uint32_t size = target->width * target->height * 4u;
        SDL_GPUTransferBufferCreateInfo info;
        SDL_zero(info);
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = size;
        SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &info);
        SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
        SDL_GPUTextureRegion region;
        SDL_zero(region);
        region.texture = target->texture;
        region.w = target->width;
        region.h = target->height;
        region.d = 1u;
        SDL_GPUTextureTransferInfo destination;
        SDL_zero(destination);
        destination.transfer_buffer = transfer;
        SDL_DownloadFromGPUTexture(copy, &region, &destination);
        SDL_EndGPUCopyPass(copy);
        SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
        (void)SDL_WaitForGPUFences(device, true, &fence, 1u);
        SDL_ReleaseGPUFence(device, fence);
        uint8_t *pixels = malloc(size);
        const uint8_t *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
        memcpy(pixels, mapped, size);
        SDL_UnmapGPUTransferBuffer(device, transfer);
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        uint32_t out_width = target->width;
        uint32_t out_height = target->height;
        {
            /* (RFC 0021 phase 2: BTBH_FRAME_BENCH_DUMP_CROP=x,y,w,h.) */
            const char *crop = SDL_getenv("BTBH_FRAME_BENCH_DUMP_CROP");
            unsigned cx = 0u, cy = 0u, cw = 0u, ch = 0u;
            if (crop != NULL && SDL_sscanf(crop, "%u,%u,%u,%u", &cx, &cy, &cw, &ch) == 4 && cw > 0u && ch > 0u &&
                cx + cw <= target->width && cy + ch <= target->height) {
                for (uint32_t row = 0u; row < ch; ++row) {
                    memmove(pixels + (size_t)row * cw * 4u, pixels + ((size_t)(cy + row) * target->width + cx) * 4u,
                        (size_t)cw * 4u);
                }
                out_width = cw;
                out_height = ch;
            }
        }
        if (target->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM ||
            target->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB) {
            for (size_t index = 0u; index < (size_t)out_width * out_height * 4u; index += 4u) {
                const uint8_t blue = pixels[index];
                pixels[index] = pixels[index + 2u];
                pixels[index + 2u] = blue;
            }
        }
        (void)btbh_gpu_write_png_rgba8(bench_dump_path, out_width, out_height, pixels);
        free(pixels);
        btbh_gpu_texture_destroy(target);
        return;
    }
#endif
    /* The canvas submits the frame (and the cost log times it). */
    BTBHGPUCanvasPass pass;
    memset(&pass, 0, sizeof(pass));
    BTBHGPUCanvasReport canvas_report;
    const uint64_t canvas_started = SDL_GetTicksNS();
    if (btbh_gpu_window_canvas_present(bench->window, bench->canvas_shaders[0], bench->canvas_shaders[1],
            bench->canvas_shaders[2], BENCH_SHADER_FORMAT, NULL, 0u, NULL, 0u, &pass, 1u, &canvas_report) !=
        BTBH_GPU_OK) {
        fprintf(stderr, "canvas: %s\n", canvas_report.message);
        exit(1);
    }
    const double canvas_milliseconds = (double)(SDL_GetTicksNS() - canvas_started) / 1.0e6;
    if (bench_sampling) {
        bench_sampler_set_tag(-1);
    }
    double submit_milliseconds = -1.0;
    double gpu_milliseconds = -1.0;
    if (bench_cpu_mode && bench_submit_mode) {
        /* Waits for the frame (outside every timed span): the next frame starts with the GPU idle. */
        BTBHGPUFrameTelemetrySample samples[8];
        const uint32_t count = btbh_gpu_window_finish_frame_telemetry(bench->window, samples, 8u);
        if (count > 0u) {
            submit_milliseconds = samples[count - 1u].cpu_submit_milliseconds;
            gpu_milliseconds = samples[count - 1u].fence_completion_milliseconds;
        }
    }
    if (bench_cpu_mode && round >= 0) {
        printf("BENCH cpu %u %d ring=%d prepare=%.4f shadow=%.4f geometry=%.4f present=%.4f draws=%u upload=%.4f "
            "acquire=%.4f post=%.4f canvas=%.4f", number, round, with_ring ? 1 : 0, report.cpu_prepare_milliseconds,
            report.cpu_shadow_encode_milliseconds, report.cpu_geometry_encode_milliseconds, present_milliseconds,
            report.primitive_draw_count, report.cpu_upload_milliseconds, report.cpu_swapchain_acquire_milliseconds,
            report.cpu_post_encode_milliseconds, canvas_milliseconds);
        if (submit_milliseconds >= 0.0) {
            printf(" submit=%.4f gpu=%.4f", submit_milliseconds, gpu_milliseconds);
        }
        printf("\n");
    }
}

/* RFC 0016's overdraw count: a CPU rasteriser of the opaque draws at the render size. */
typedef struct OverdrawItem {
    uint32_t batch;
    uint32_t instance;     /* absolute, in the frame's instances */
    float depth;           /* the instance's bounds centre's view depth */
    float batch_depth;     /* the batch's mean over its instances (the renderer's sort key) */
} OverdrawItem;

typedef struct OverdrawState {
    uint32_t width;
    uint32_t height;
    float *depth;          /* width x height, 1 = empty */
    uint32_t *quad_stamp;  /* (width / 2 + 1) x (height / 2 + 1): the last triangle that reached the quad */
    uint32_t triangle;     /* a running id */
    int front_sign;        /* the screen-space winding of a front face: +1 or -1 */
    bool equal_test;       /* the depth-equal pass after a prepass */
    uint64_t rasterized;
    uint64_t passed;
    uint64_t lanes;
} OverdrawState;

static int overdraw_by_depth(const void *left, const void *right) {
    const float a = ((const OverdrawItem *)left)->depth;
    const float b = ((const OverdrawItem *)right)->depth;
    return a < b ? -1 : (a > b ? 1 : 0);
}

static int overdraw_by_batch_depth(const void *left, const void *right) {
    const OverdrawItem *a = (const OverdrawItem *)left;
    const OverdrawItem *b = (const OverdrawItem *)right;
    if (a->batch_depth != b->batch_depth) {
        return a->batch_depth < b->batch_depth ? -1 : 1;
    }
    if (a->batch != b->batch) {
        return a->batch < b->batch ? -1 : 1;
    }
    return a->instance < b->instance ? -1 : (a->instance > b->instance ? 1 : 0);
}

/* One clipped triangle in clip space (x, y, z, w; depth z / w in 0..1, the near plane z = 0). */
static void overdraw_triangle(OverdrawState *state, const double clip[3][4]) {
    double sx[3];
    double sy[3];
    double sz[3];
    for (int corner = 0; corner < 3; ++corner) {
        const double w = clip[corner][3];
        sx[corner] = (clip[corner][0] / w * 0.5 + 0.5) * (double)state->width;
        sy[corner] = (0.5 - clip[corner][1] / w * 0.5) * (double)state->height;
        sz[corner] = clip[corner][2] / w;
    }
    double area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
    if (area == 0.0 || (area > 0.0 ? 1 : -1) != state->front_sign) {
        return;   /* degenerate, or a back face (culled) */
    }
    /* Orient so that the area is positive. */
    int order[3] = { 0, 1, 2 };
    if (area < 0.0) {
        order[1] = 2;
        order[2] = 1;
        area = -area;
    }
    const double ax = sx[order[0]], ay = sy[order[0]], az = sz[order[0]];
    const double bx = sx[order[1]], by = sy[order[1]], bz = sz[order[1]];
    const double cx = sx[order[2]], cy = sy[order[2]], cz = sz[order[2]];
    int x0 = (int)floor(fmin(ax, fmin(bx, cx)));
    int x1 = (int)ceil(fmax(ax, fmax(bx, cx)));
    int y0 = (int)floor(fmin(ay, fmin(by, cy)));
    int y1 = (int)ceil(fmax(ay, fmax(by, cy)));
    x0 = x0 < 0 ? 0 : x0;
    y0 = y0 < 0 ? 0 : y0;
    x1 = x1 > (int)state->width - 1 ? (int)state->width - 1 : x1;
    y1 = y1 > (int)state->height - 1 ? (int)state->height - 1 : y1;
    if (x0 > x1 || y0 > y1) {
        return;
    }
    /* A tie on an edge goes to one of the two triangles sharing it: the one that sees it as (b.y > a.y, or equal
       and b.x > a.x). */
    const double ex[3][4] = {
        { bx, by, cx, cy }, { cx, cy, ax, ay }, { ax, ay, bx, by },
    };
    bool tie[3];
    for (int edge = 0; edge < 3; ++edge) {
        tie[edge] = ex[edge][3] > ex[edge][1] || (ex[edge][3] == ex[edge][1] && ex[edge][2] > ex[edge][0]);
    }
    state->triangle += 1u;
    const uint32_t quad_width = state->width / 2u + 1u;
    for (int y = y0; y <= y1; ++y) {
        const double py = (double)y + 0.5;
        for (int x = x0; x <= x1; ++x) {
            const double px = (double)x + 0.5;
            double w[3];
            bool inside = true;
            for (int edge = 0; edge < 3 && inside; ++edge) {
                w[edge] = (ex[edge][2] - ex[edge][0]) * (py - ex[edge][1]) - (ex[edge][3] - ex[edge][1]) * (px - ex[edge][0]);
                inside = w[edge] > 0.0 || (w[edge] == 0.0 && tie[edge]);
            }
            if (!inside) {
                continue;
            }
            const float z = (float)((w[0] * az + w[1] * bz + w[2] * cz) / area);
            state->rasterized += 1u;
            float *stored = &state->depth[(size_t)y * state->width + (size_t)x];
            const bool pass = state->equal_test ? z == *stored : z < *stored;
            if (!pass) {
                continue;
            }
            if (!state->equal_test) {
                *stored = z;
            }
            state->passed += 1u;
            uint32_t *stamp = &state->quad_stamp[(size_t)(y / 2) * quad_width + (size_t)(x / 2)];
            if (*stamp != state->triangle) {
                *stamp = state->triangle;
                state->lanes += 4u;
            }
        }
    }
}

/* An instance's triangles: transformed, clipped by the near plane, rasterised. */
static void overdraw_instance(OverdrawState *state, const BenchMeshCopy *mesh, const float *instance,
    const float view_projection[16], double (*scratch)[4]) {
    float matrix[16];
    multiply(view_projection, instance, matrix);
    for (uint32_t vertex = 0u; vertex < mesh->vertex_count; ++vertex) {
        const float *p = &mesh->positions[(size_t)vertex * 3u];
        for (int row = 0; row < 4; ++row) {
            scratch[vertex][row] = (double)matrix[row] * p[0] + (double)matrix[4 + row] * p[1] +
                (double)matrix[8 + row] * p[2] + (double)matrix[12 + row];
        }
    }
    for (uint32_t index = 0u; index + 2u < mesh->index_count; index += 3u) {
        const double *corners[3] = {
            scratch[mesh->indices[index]], scratch[mesh->indices[index + 1u]], scratch[mesh->indices[index + 2u]],
        };
        int inside = 0;
        for (int corner = 0; corner < 3; ++corner) {
            inside += corners[corner][2] >= 0.0 ? 1 : 0;
        }
        if (inside == 0) {
            continue;
        }
        if (inside == 3) {
            double triangle[3][4];
            for (int corner = 0; corner < 3; ++corner) {
                memcpy(triangle[corner], corners[corner], sizeof(triangle[corner]));
            }
            overdraw_triangle(state, triangle);
            continue;
        }
        /* Sutherland-Hodgman against z >= 0, then a fan. */
        double polygon[4][4];
        int count = 0;
        for (int corner = 0; corner < 3; ++corner) {
            const double *a = corners[corner];
            const double *b = corners[(corner + 1) % 3];
            if (a[2] >= 0.0) {
                memcpy(polygon[count++], a, sizeof(polygon[0]));
            }
            if ((a[2] >= 0.0) != (b[2] >= 0.0)) {
                const double t = a[2] / (a[2] - b[2]);
                for (int k = 0; k < 4; ++k) {
                    polygon[count][k] = a[k] + t * (b[k] - a[k]);
                }
                count += 1;
            }
        }
        for (int fan = 1; fan + 1 < count; ++fan) {
            double triangle[3][4];
            memcpy(triangle[0], polygon[0], sizeof(triangle[0]));
            memcpy(triangle[1], polygon[fan], sizeof(triangle[1]));
            memcpy(triangle[2], polygon[fan + 1], sizeof(triangle[2]));
            overdraw_triangle(state, triangle);
        }
    }
}

static const BenchMeshCopy *overdraw_mesh(const BenchWindow *bench, const BTBHGPUCustomMesh *mesh) {
    if (mesh == bench->ground) {
        return &bench->ground_copy;
    }
    for (uint32_t piece = 0u; piece < BENCH_PIECES; ++piece) {
        if (mesh == bench->pieces[piece]) {
            return &bench->piece_copies[piece];
        }
    }
    return NULL;
}

static void overdraw_pass(OverdrawState *state, const BenchWindow *bench, const OverdrawItem *items, uint32_t count,
    const float view_projection[16], double (*scratch)[4], bool equal_test) {
    if (!equal_test) {
        for (size_t pixel = 0u; pixel < (size_t)state->width * state->height; ++pixel) {
            state->depth[pixel] = 1.0f;
        }
    }
    memset(state->quad_stamp, 0, (size_t)(state->width / 2u + 1u) * (state->height / 2u + 1u) * sizeof(uint32_t));
    state->triangle = 0u;
    state->equal_test = equal_test;
    state->rasterized = 0u;
    state->passed = 0u;
    state->lanes = 0u;
    for (uint32_t index = 0u; index < count; ++index) {
        const BenchMeshCopy *mesh = overdraw_mesh(bench, bench->batches[items[index].batch].custom_mesh);
        overdraw_instance(state, mesh, &bench->instances[(size_t)items[index].instance * BENCH_FLOATS],
            view_projection, scratch);
    }
}

/* Prints the window's overdraw (see BTBH_FRAME_BENCH_OVERDRAW above). */
static void bench_overdraw(const BenchWindow *bench, const BenchCamera *camera) {
    const uint32_t first = bench->kit.enabled ? bench->kit.pre_count : 0u;
    const uint32_t last = bench->kit.enabled ? first + bench->kit.original_count : bench->batch_count;
    uint32_t item_count = 0u;
    for (uint32_t batch = first; batch < last; ++batch) {
        item_count += bench->batches[batch].instance_count;
    }
    OverdrawItem *items = calloc(item_count + 1u, sizeof(OverdrawItem));
    OverdrawState state;
    memset(&state, 0, sizeof(state));
    state.width = BENCH_RENDER_WIDTH;
    state.height = BENCH_RENDER_HEIGHT;
    state.depth = malloc((size_t)state.width * state.height * sizeof(float));
    state.quad_stamp = malloc((size_t)(state.width / 2u + 1u) * (state.height / 2u + 1u) * sizeof(uint32_t));
    uint32_t max_vertices = bench->ground_copy.vertex_count;
    for (uint32_t piece = 0u; piece < BENCH_PIECES; ++piece) {
        max_vertices = bench->piece_copies[piece].vertex_count > max_vertices ? bench->piece_copies[piece].vertex_count
                                                                             : max_vertices;
    }
    double (*scratch)[4] = malloc((size_t)max_vertices * sizeof(*scratch));
    if (items == NULL || state.depth == NULL || state.quad_stamp == NULL || scratch == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    float forward[3];
    cross3(camera->up, camera->right, forward);
    uint32_t count = 0u;
    for (uint32_t batch = first; batch < last; ++batch) {
        const BTBHGPUSceneGeometryBatch *b = &bench->batches[batch];
        const BenchMeshCopy *mesh = overdraw_mesh(bench, b->custom_mesh);
        if (mesh == NULL || b->transparency_enabled != 0u) {
            continue;
        }
        const uint32_t start = count;
        float sum = 0.0f;
        for (uint32_t local = 0u; local < b->instance_count; ++local) {
            const uint32_t instance = b->first_instance + local;
            const float *m = &bench->instances[(size_t)instance * BENCH_FLOATS];
            const float *c = mesh->centre;
            const float world[3] = {
                m[0] * c[0] + m[4] * c[1] + m[8] * c[2] + m[12] - camera->position[0],
                m[1] * c[0] + m[5] * c[1] + m[9] * c[2] + m[13] - camera->position[1],
                m[2] * c[0] + m[6] * c[1] + m[10] * c[2] + m[14] - camera->position[2],
            };
            items[count].batch = batch;
            items[count].instance = instance;
            items[count].depth = dot3(world, forward);
            sum += items[count].depth;
            count += 1u;
        }
        for (uint32_t item = start; item < count; ++item) {
            items[item].batch_depth = sum / (float)(count - start);
        }
    }
    /* The winding of a front face: the ground's top (+y, add_box's third face) seen from above. */
    {
        const float *matrix = camera->view_projection;
        /* A small triangle near the ground's centre, wound as the top face's first triangle (8, 10, 9). */
        const uint32_t *top = &bench->ground_copy.indices[12];
        double sx[3];
        double sy[3];
        for (int corner = 0; corner < 3; ++corner) {
            /* Shrink towards the origin so the corners are in front of the camera. */
            const float *p = &bench->ground_copy.positions[top[corner] * 3u];
            const float q[3] = { 0.01f * p[0], p[1], 0.01f * p[2] };
            double clip[4];
            for (int row = 0; row < 4; ++row) {
                clip[row] = (double)matrix[row] * q[0] + (double)matrix[4 + row] * q[1] + (double)matrix[8 + row] * q[2] +
                    (double)matrix[12 + row];
            }
            sx[corner] = clip[0] / clip[3];
            sy[corner] = -clip[1] / clip[3];
        }
        const double area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
        state.front_sign = area > 0.0 ? 1 : -1;
    }
    const double pixels = (double)state.width * state.height;
    const char *names[4] = { "submitted", "instances-front-to-back", "instances-back-to-front", "renderer-sort" };
    uint64_t covered = 0u;
    for (int order = 0; order < 4; ++order) {
        if (order == 1) {
            qsort(items, count, sizeof(OverdrawItem), overdraw_by_depth);
        } else if (order == 2) {
            for (uint32_t index = 0u; index < count / 2u; ++index) {
                const OverdrawItem swap = items[index];
                items[index] = items[count - 1u - index];
                items[count - 1u - index] = swap;
            }
        } else if (order == 3) {
            qsort(items, count, sizeof(OverdrawItem), overdraw_by_batch_depth);
        }
        overdraw_pass(&state, bench, items, count, camera->view_projection, scratch, false);
        if (order == 0) {
            covered = 0u;
            for (size_t pixel = 0u; pixel < (size_t)state.width * state.height; ++pixel) {
                covered += state.depth[pixel] < 1.0f ? 1u : 0u;
            }
        }
        printf("BENCH overdraw %s order=%s pixels=%.0f covered=%llu rasterized=%llu (%.2f a covered pixel) "
            "passed=%llu (%.2f) lanes=%llu (%.2f)\n", bench->mode, names[order], pixels, (unsigned long long)covered,
            (unsigned long long)state.rasterized, (double)state.rasterized / (double)covered,
            (unsigned long long)state.passed, (double)state.passed / (double)covered,
            (unsigned long long)state.lanes, (double)state.lanes / (double)covered);
    }
    /* After a prepass: the last pass's depth is the final depth (the same for every order); a depth-equal pass shades
       what is in front, whatever its order. */
    overdraw_pass(&state, bench, items, count, camera->view_projection, scratch, true);
    printf("BENCH overdraw %s order=after-prepass pixels=%.0f covered=%llu passed=%llu (%.2f) lanes=%llu (%.2f)\n",
        bench->mode, pixels, (unsigned long long)covered, (unsigned long long)state.passed,
        (double)state.passed / (double)covered, (unsigned long long)state.lanes, (double)state.lanes / (double)covered);
    free(items);
    free(state.depth);
    free(state.quad_stamp);
    free(scratch);
}

int main(void) {
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    const char *cpu = SDL_getenv("BTBH_FRAME_BENCH_CPU");
    bench_cpu_mode = cpu != NULL && cpu[0] == '1';
    const char *submit = SDL_getenv("BTBH_FRAME_BENCH_SUBMIT");
    bench_submit_mode = submit != NULL && submit[0] == '1';
    bench_view_count = bench_env_int("BTBH_FRAME_BENCH_VIEWS", 1, 1, 2) == 2 ? 2u : 1u;
#if !defined(BTBH_GPU_SCENE_HAS_VIEWS)
    if (bench_view_count == 2u) {
        fprintf(stderr, "BTBH_FRAME_BENCH_VIEWS=2 needs 0.16.0's views\n");
        return 1;
    }
#endif
    const char *overdraw = SDL_getenv("BTBH_FRAME_BENCH_OVERDRAW");
    const bool overdraw_mode = overdraw != NULL && overdraw[0] == '1';
    const int sample_hz = bench_env_int("BTBH_FRAME_BENCH_SAMPLE", 0, 0, 20000);
    const char *preset = SDL_getenv("BTBH_FRAME_BENCH_PRESET");
    if (preset != NULL && strcmp(preset, "high") == 0) {
        BENCH_WIDTH = 1920u;
        BENCH_HEIGHT = 1080u;
        BENCH_RENDER_WIDTH = 1920u;
        BENCH_RENDER_HEIGHT = 1080u;
    }
    /* 4k at render scale 1 through FSR 3: 4k-native (the depth prepass's name) and native4k (RFC 0021's) alike. */
    const bool preset_4k_native =
        preset != NULL && (strcmp(preset, "4k-native") == 0 || strcmp(preset, "native4k") == 0);
    const bool preset_4k_plain = preset != NULL && strcmp(preset, "4k-plain") == 0;
    const bool preset_4k = (preset != NULL && strcmp(preset, "4k") == 0) || preset_4k_native;
    if (preset_4k_plain) {
        BENCH_WIDTH = 3840u;
        BENCH_HEIGHT = 2160u;
        BENCH_RENDER_WIDTH = 3840u;
        BENCH_RENDER_HEIGHT = 2160u;
    }
    if (preset_4k) {
        BENCH_WIDTH = 3840u;
        BENCH_HEIGHT = 2160u;
        BENCH_RENDER_WIDTH = preset_4k_native ? 3840u : 2560u;
        BENCH_RENDER_HEIGHT = preset_4k_native ? 2160u : 1440u;
    }
    /* (0.27.0's bench: render scale 50 % through FSR 3, the HBAO off, Be The Bullet Hell v2's phone Low post: 4k-half,
       3840 x 2160 from 1920 x 1080, and deck-half, 1280 x 800 from 640 x 400.) */
    const bool preset_4k_half = preset != NULL && strcmp(preset, "4k-half") == 0;
    const bool preset_deck_half = preset != NULL && strcmp(preset, "deck-half") == 0;
    if (preset_4k_half || preset_deck_half) {
        BENCH_WIDTH = preset_4k_half ? 3840u : 1280u;
        BENCH_HEIGHT = preset_4k_half ? 2160u : 800u;
        BENCH_RENDER_WIDTH = BENCH_WIDTH / 2u;
        BENCH_RENDER_HEIGHT = BENCH_HEIGHT / 2u;
    }
    const bool preset_1440p = preset != NULL && strcmp(preset, "1440p") == 0;
    if (preset_1440p) {
        /* v2's High at 1440 lines: native, SMAA. */
        BENCH_WIDTH = 2560u;
        BENCH_HEIGHT = 1440u;
        BENCH_RENDER_WIDTH = 2560u;
        BENCH_RENDER_HEIGHT = 1440u;
    }
    printf("BENCH preset %s: %ux%u rendered at %ux%u, sun map %d\n", preset != NULL ? preset : "deck", BENCH_WIDTH,
        BENCH_HEIGHT, BENCH_RENDER_WIDTH, BENCH_RENDER_HEIGHT,
        bench_env_int("BTBH_FRAME_BENCH_SUN_MAP", 2048, 0, 8192));
    if (!bench_cpu_mode) {
        (void)SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_COST_LOG", "1", true);
    }
    const BTBHGPUDeviceDescriptor device_descriptor = {
        .backend = BENCH_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = 0,
    };
    BTBHGPUDeviceReport device_report;
    memset(&device_report, 0, sizeof(device_report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&device_descriptor, &device_report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", device_report.message);
        return BENCH_SKIP;
    }
    const char *list = SDL_getenv("BTBH_FRAME_BENCH_DIRS");
    if (list == NULL || list[0] == 0) {
        list = BTBH_GPU_SMOKE_SHADER_DIR;
    }
    const int rounds = bench_env_int("BTBH_FRAME_BENCH_ROUNDS", 30, 1, 1000);
    const int frames = bench_env_int("BTBH_FRAME_BENCH_FRAMES", 8, 1, 1000);
    const uint32_t draws = (uint32_t)bench_env_int("BTBH_FRAME_BENCH_DRAWS", 2000, 1, 20000);
    const float eye[3] = { 0.0f, 95.0f, 95.0f };
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    const BenchCamera camera = look_at(eye, centre, 0.9f, (float)BENCH_WIDTH / (float)BENCH_HEIGHT);
    for (uint32_t view = 0u; view < 2u; ++view) {
        /* The two-view cameras, the frame's moved along x (the left view's to -x): the co-op split's 16 units apart
           (BTBH_FRAME_BENCH_VIEWS=2), +split's 40 (v2's split_view.rs). */
        bench_view_cameras[view] = shifted_camera(eye, centre, view == 0u ? -8.0f : 8.0f);
        bench_split_cameras[view] = shifted_camera(eye, centre, view == 0u ? -20.0f : 20.0f);
    }
    printf("BENCH views %u\n", bench_view_count);
    const BTBHGPUSceneLighting lighting = bench_lighting();
    BTBHGPUScenePost post = bench_post();
    if (preset_4k_half || preset_deck_half) {
        /* (0.27.0's bench: as 4k below, without the HBAO.) */
        post.ssao_enabled = 0u;
    }
    if (preset_4k || preset_4k_half || preset_deck_half) {
        /* v2's 4K High: FSR 3 Quality, which replaces the anti-aliasing (4k-native: FSR 3 at render scale 1). */
        post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR3;
        post.anti_aliasing = 0u;
        post.temporal_camera_near = 1.0f;
        post.temporal_camera_far = 400.0f;
        post.temporal_vertical_fov = 0.9f;
        post.temporal_frame_seconds = 1.0f / 60.0f;
        post.temporal_meters_per_unit = 1.0f;
        post.temporal_reactive_scale = 1.0f;
    }
    if (preset_1440p || preset_4k_plain) {
        /* No upscaler, the Deck preset's anti-aliasing: 1440p (v2's High at 1440 lines) and native 4K. */
        post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    }
    static BenchWindow windows[BENCH_MAX_WINDOWS];
    uint32_t window_count = 0u;
    for (const char *at = list; *at != 0 && window_count < BENCH_MAX_WINDOWS;) {
        const char *end = strchr(at, '|');
        const size_t length = end != NULL ? (size_t)(end - at) : strlen(at);
        char directory[1024];
        (void)snprintf(directory, sizeof(directory), "%.*s", (int)length, at);
        open_bench_window(&windows[window_count], device, directory, window_count, draws);
        {
            const BTBHGPUSceneLighting smoke_lighting = window_lighting(&windows[window_count], &lighting);
            build_smoke(&windows[window_count], &camera, &smoke_lighting);
            build_fire(&windows[window_count], &camera);
            build_fx(&windows[window_count], &camera);
        }
        printf("BENCH window %u %s mode=%s draws=%u instances=%u triangles=%llu ring=%u%s\n", window_count,
            directory, windows[window_count].mode, windows[window_count].batch_count,
            windows[window_count].instance_count, (unsigned long long)windows[window_count].triangles,
            windows[window_count].ring.batch_count,
#if defined(BTBH_GPU_HAS_SHARED_MESH_BUFFERS)
            ""
#else
            windows[window_count].ring.arena ? " (no shared buffers before 0.10.0)" : ""
#endif
        );
        window_count += 1u;
        at = end != NULL ? end + 1 : at + length;
    }
    if (overdraw_mode) {
        for (uint32_t w = 0u; w < window_count; ++w) {
            bench_overdraw(&windows[w], &camera);
        }
        printf("BENCH done\n");
        (void)fflush(stdout);
        for (uint32_t w = 0u; w < window_count; ++w) {
            btbh_gpu_window_destroy(windows[w].window);
        }
        btbh_gpu_device_shutdown(device);
        btbh_gpu_device_destroy(device);
        return 0;
    }
    if (sample_hz > 0) {
        bench_sampling = bench_sampler_start((uint32_t)sample_hz);
        printf("BENCH sampler %s at %d Hz\n", bench_sampling ? "on" : "unavailable", sample_hz);
    }
    /* Pipelines, caches and clocks first. */
    for (uint32_t w = 0u; w < window_count; ++w) {
        for (int frame = 0; frame < 10; ++frame) {
            run_frame(&windows[w], &camera, &lighting, &post, w, -1, frame % 2 == 0);
        }
    }
    uint32_t order_state = 777u;
    for (int round = 0; round < rounds; ++round) {
        uint32_t order[BENCH_MAX_WINDOWS];
        for (uint32_t w = 0u; w < window_count; ++w) {
            order[w] = w;
        }
        for (uint32_t w = window_count; w > 1u; --w) {
            const uint32_t pick = bench_random(&order_state) % w;
            const uint32_t swap = order[w - 1u];
            order[w - 1u] = order[pick];
            order[pick] = swap;
        }
        for (uint32_t position = 0u; position < window_count; ++position) {
            printf("BENCH turn %u %d\n", order[position], round);
            for (int frame = 0; frame < frames; ++frame) {
                /* A ring window alternates: with the ring, then without. */
                BenchWindow *bench = &windows[order[position]];
                run_frame(bench, &camera, &lighting, &post, order[position], round,
                    !bench->ring.enabled || frame % 2 == 0);
            }
        }
    }
    printf("BENCH done\n");
    if (bench_sampling) {
        const char *labels[BENCH_SAMPLER_TAGS] = { NULL };
        for (uint32_t w = 0u; w < window_count && w < BENCH_SAMPLER_TAGS; ++w) {
            labels[w] = windows[w].mode;
        }
        bench_sampler_report(labels, window_count < BENCH_SAMPLER_TAGS ? window_count : BENCH_SAMPLER_TAGS);
    }
    (void)fflush(stdout);
#if defined(BTBH_FRAME_BENCH_INTERNAL)
    const char *dump = SDL_getenv("BTBH_FRAME_BENCH_DUMP");
    if (dump != NULL && dump[0] != 0) {
        const int sequence = bench_env_int("BTBH_FRAME_BENCH_DUMP_SEQ", 0, 0, 40);
        for (uint32_t w = 0u; w < window_count; ++w) {
            for (int frame = 0; frame < 40; ++frame) {
                if (sequence > 0 && frame >= 40 - sequence) {
                    /* (RFC 0021 phase 2: the last `sequence` frames, w<n>_f<k>_<mode>.png.) */
                    (void)snprintf(bench_dump_path, sizeof(bench_dump_path), "%s/w%u_f%02d_%s.png", dump, w,
                        frame - (40 - sequence), windows[w].mode);
                    for (char *c = bench_dump_path + strlen(dump); *c != 0; ++c) {
                        if (*c == '+') {
                            *c = '_';
                        }
                    }
                } else if (sequence == 0 && frame >= 38) {
                    /* (The last two frames: the second is w<n>_<mode>.png, the one before it w<n>p_<mode>.png.) */
                    (void)snprintf(bench_dump_path, sizeof(bench_dump_path), "%s/w%u%s_%s.png", dump, w,
                        frame == 38 ? "p" : "", windows[w].mode);
                    for (char *c = bench_dump_path + strlen(dump); *c != 0; ++c) {
                        if (*c == '+') {
                            *c = '_';
                        }
                    }
                }
                run_frame(&windows[w], &camera, &lighting, &post, w, -1, true);
                bench_dump_path[0] = 0;
            }
        }
    }
#endif
    for (uint32_t w = 0u; w < window_count; ++w) {
        free(windows[w].instances);
        free(windows[w].batches);
        free(windows[w].occlusion);
        btbh_gpu_window_destroy(windows[w].window);
    }
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    return 0;
}
