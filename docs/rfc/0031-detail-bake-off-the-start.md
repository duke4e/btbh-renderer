# RFC 0031: The detail bake off the start: a bake the host times, lean frames refused before it, a disk cache on top

- **Status:** Phase 1 (B) built for 0.34.0 (2026-12-06) on `feature/0.34.0-detail-bake` (from `release/0.33.0` at
  `1a8a2098a`), not yet released. v2 answered on 2026-12-06: every default but question 3, whose refusal its release
  builds catch, bake and retry once ("Decisions (v2, 2026-12-06)"). What differs from the design: "As built, phase 1
  (0.34.0)", review 1's fixes and the delta review's two in it ("After review 1"). Phase 2 (A, the disk cache) is not
  built: gated by M1, as designed.
- **Requested by:** Be The Bullet Hell v2. Its note on 0.25.0 (CHANGELOG, 0.25.0) asked for the bake's 0.25-0.34 s at
  every launch to come off the start, by a disk cache or by a bake in the title's first quiet frame.
- **Affects:**
  - Be The Bullet Hell v2 adopts it: `v2-platform/src/gpu.rs` (the device flag at `Gpu::open`, the call and its
    status in the FFI), `v2-game/src/game/present.rs` (the call before the first prewarm or scene frame) and
    `v2-game/src/screens.rs` (the title's fade held at black for that frame).
  - CHIMERA, Tyrian3D and Be The Bullet Hell (v1, Swift) change nothing. They draw no lean frame and bake nothing,
    before and after.
  - Additive. Phase 1: one device flag (in `BTBHGPUDeviceOptions`'s first reserved word), two functions, two structs,
    two enums, one `HAS_` macro. Phase 2: the status's cache fields come into use, with their two enums and one
    environment variable. No shader changes: the 154 shaders keep their bytes.
- **Depends on:** RFC 0022 phase 2 (0.25.0: the bake and the lean files that sample it) and 0.27.0's pipeline cache
  (the bake's pipeline is in it; phase 2 reuses its file conventions and hash).
- **Sources:** this repository at `1a8a2098a` (every line number below is its); v2 at BTBH `fcbaf5520`, paths under
  `v2/`, read only. Short names: `btbh_gpu.h` is `include/btbh_gpu/btbh_gpu.h`, `scene.c` `src/gpu/btbh_gpu_scene.c`,
  `internal.h` `src/gpu/btbh_gpu_internal.h`, `device.c` `src/gpu/btbh_gpu_device.c`, `pipeline_cache.c`
  `src/gpu/btbh_gpu_pipeline_cache.c`, `bake.frag` `shaders/gpu/production_detail_bake.frag.hlsl`.
- **Measurements:** a throwaway probe, not committed. Each process makes one device and runs one lean prewarm into a
  target, which bakes. The probe then reads the array back, hashes it, writes it, reads the file and uploads it into a
  new array. Five interleaved rounds ran under the machine's perf lock on an RTX 3070 Ti (driver 621.14, Vulkan,
  Release). This build's lean look smoke ran too.
- **Number:** 0023 is held for the lean post; 0031 follows 0030.

## Summary

- **What the bake makes.** 30 draws of `bake.frag`, one full-screen triangle each, fill a 2D array: 3 layers of
  512 x 512 RGBA8 with 10 mips each, 4,194,300 bytes. It reads no texture. Every byte follows from two shaders'
  compiled bytes, a fixed recipe in `scene.c` and the GPU's arithmetic.
- **When it runs today.** Inside the first lean pipeline that any runtime of the device makes: a lean frame, a render
  into a target, a target view or a lean prewarm. It runs on the calling thread, before that call goes on, and waits
  for the GPU with a fence. The last runtime to go releases the array; the next lean pipeline after that bakes again.
- **What it costs.**
  - Desktop: 4.0 ms with the driver's cache warm, 48-49 ms cold, 14.6 ms from the Vulkan pipeline cache alone.
  - The pipeline's compile is 94-97 % of a cold bake. The 30 draws are 0.56 ms of GPU time.
  - The phone's 243-340 ms (0.25.0) were measured before 0.27.0's pipeline cache, which now holds the bake's pipeline.
    A warm start pays at most 0.13 s for the bake: v2's whole warm title prewarm, bake included, took 0.12-0.13 s in
    Round 10. A first start pays the compile.
- **Deterministic on one GPU and driver.** 27 bakes in 27 processes gave the same 4,194,300 bytes. They covered the
  pipeline compiled cold, from the driver's cache and from the Vulkan pipeline cache, and the draws submitted one by
  one. Across GPUs it is not measurable on this machine ("Determinism"); the phone's run (M5) answers it.
- **Recommended: B, with A optional on top.**
  - **B, phase 1 (0.34.0):** `btbh_gpu_device_bake_lean_detail`.
    - It bakes now, byte for byte today's bake.
    - It makes the device hold the array until its shutdown, so no later lean pipeline bakes.
    - With the device flag `BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT`, any lean frame, render or prewarm before the call
      is refused. It returns `BTBH_GPU_INVALID_ARGUMENT` with a message naming the call, logs one line, adds to a
      count, and makes nothing.
    - Without the flag nothing changes.
    - v2 calls it once, before its first prewarm or scene frame: the title's first frame, with the fade held at black.
  - **A, phase 2 (gated by the phone's M1):** a cache file the host names in the same call.
    - A hit uploads the bytes this device baked on an earlier start: 6.9 ms on the desktop, mostly the 4 MB read.
    - A miss bakes, reads back and writes: 3.9 ms more on the desktop.
    - The key is every input: the two shaders' bytes, the recipe, SDL's and the renderer's versions, and the GPU and
      driver. Any difference, or a corrupt or cut file, rebakes and rewrites.
    - On the phone A saves little on a warm start (est. 0-30 ms). It saves the compile (est. 0.1-0.25 s) on a start
      after a renderer update, but only if the renderer's version is left out of the key (question 8).
- **Why not the others:**
  - C (a worker thread, or the bake spread over frames) adds threading to a single-threaded renderer, to hide a cost
    v2's black frame already hides. The compile can't be split over frames.
  - D (a shipped array) gives every GPU but one another GPU's rounding.
  - E (no wait) saves only the wait, which the black frame hides.
  - All three are kept as options ("Options weighed").

## Need

### What the bake makes

`btbh_gpu_scene_lean_detail_bake` (`scene.c` 4954-5117) gives the lean files' surface detail an array:

- **The array:** `SDL_GPU_TEXTURETYPE_2D_ARRAY`, `R8G8B8A8_UNORM`, 512 x 512, 3 layers, 10 levels (512 down to 1),
  usage `COLOR_TARGET | SAMPLER`. That is 4,194,300 bytes of video memory (`scene.c` 4912-4914, 5017-5025).
- **Its layers** (`bake.frag` 17-28):
  - 0 holds the cells and panes: the grain fbm, the glass frames and the pane shade.
  - 1 holds the paving's tint coefficients. The per-batch `detail_parameters.x` is applied when the lean files sample
    it, not baked.
  - 2 holds the broad stains and the grass's drift.
- **Its sampler:** linear min, mag and mip, repeat on all three axes, LOD 0-9.
- **The draws:** one render pass for each layer and level (`DONT_CARE` load, store), each with the bake pipeline,
  a viewport of the level's size, and 32 bytes of fragment uniforms. The uniforms are `{layer, size, points, 0, 0, 0,
  1, 0}`: points is 1 at level 0 and 4 (a 4 x 4 average a texel) above it, and the 1 is `detail_parameters.z`, a pane
  a unit. Each draw is one triangle of the call's post vertex shader (`production_post.vert`). All 30 go into one
  command buffer, which is submitted and then waited on with a fence (5046-5083).
- **The work:** level 0 is 786,432 texels at 1 point each. Levels 1-9 are 262,143 texels at 16 points each, which is
  84 % of the 4.98 million pattern evaluations.
- **The pipeline** is made through `btbh_gpu_create_graphics_pipeline` (5008). Since 0.27.0 it goes through the Vulkan
  pipeline cache when the host names a file. Round 10 counted it among v2's 138 title prewarm pipelines.

### When it runs, on which thread, and how long the array lives

- **Trigger:** `btbh_gpu_scene_ensure_model_pipeline` (5181) calls the bake at its first lean pipeline (5276), before
  the lean sets are made. That happens in whatever call makes the device's first lean pipeline: a present, a present
  of views, a render into a target, a target view, or any of the four prewarms. In v2 the trigger is the title
  prewarm (`present.rs` 123). It can also be the graphics measure's prewarm part (111), a split view's prewarm
  (`split_view.rs` 223), or a v1 card's preview (`vpreview.rs` 2243). With `BTBH_PREWARM=0` it is the first lean frame.
- **Thread:** the caller's, which in v2 is SDL's main thread. The device's `lean_detail_*` fields (`internal.h`
  233-242) are unlocked, because a device's windows are presented from one thread.
- **Blocking:** yes. The call waits for the 30 draws, and for everything queued before them, before it goes on.
- **Once a device, not once a process.** Each runtime that draws lean counts itself in `lean_detail_users`. The last
  runtime released (`btbh_gpu_window_release_scene`, `scene.c` 26565-26579: a window destroyed, an aside scene
  released, a target view released) releases the array. The next lean pipeline then bakes again. The device's
  shutdown releases it too (`device.c` 324-332).
- **The log:** one stdout line a process (an atomic, `scene.c` 5096-5115), "baked the lean surface detail: ... in t ms
  (shaders, pipeline, array and sampler a ms; the GPU's 30 draws, waited for, b ms)". On Android, v2 routes stdout to
  logcat, tag `btbh` (`mobile.rs` 247-302).
- **The frames' check** (`btbh_gpu_scene_check_lean_shader`, 10407) runs before anything is made. Frames, views and
  renders call it at 19206 and the prewarms at 23518. Until the device has baked, it also checks that the bake's two
  shader files exist. It is the natural place for a refusal.

### What it costs

Measured on the desktop ("Cost" has the table):

- **The driver's cache warm** (a desktop's normal start): 4.0 ms, of which the pipeline is 1.1 ms and the wait 2.1 ms.
- **Cold** (the driver's cache empty): 47.8-48.9 ms, of which the pipeline is 44.7-45.8 ms.
- **From the Vulkan pipeline cache alone** (the driver's own cache empty; the phone's warm start, on this GPU):
  14.6 ms, of which the pipeline is 11.7 ms.
- **The GPU's work:** the 30 draws take 0.56 ms when the GPU is busy. In a fresh process the first draw alone waits
  about 2 ms, even after the queue is drained: an idle GPU's first work.
- **v2's PC** (`twentieth-playtest-2026-11-30.md` 153): 72 ms, of which the draws were 24 ms. With nothing queued they
  are 2.1 ms here. So about 22 ms of v2's figure is the load's queued uploads, which the fence makes the CPU wait for.

The phone (Xiaomi 12X, Adreno 650):

- **0.25.0:** 243-340 ms a start, and 254-289 ms in Round 7. Both predate the pipeline cache, so every start then
  compiled the bake.
- **Round 10, 0.27.0:** v2's title prewarm (138 pipelines, the bake inside it) took 4.9 s with no cache, 1.45-1.53 s
  with an empty file and 0.12-0.13 s with a warm one. So a warm start's bake today is at most about 0.13 s, and
  probably well under: its pipeline comes from the cache. M1 measures it.
- **The 0.25-0.34 s split (estimated; M1 and M2 replace it):**
  - the compile, about 85-250 ms: `_lean_spot` compiles in 125-132 ms cool and 233 ms hot, and `bake.frag` is smaller
    but loops;
  - the draws, about 10-40 ms: the desktop's 0.56 ms scaled by the two GPUs' throughput (about 18x), plus the first
    work's latency;
  - the rest is the queue ahead of the bake (the load's uploads), which the wait drains.

### What v2 needs

v2's coordinator relayed v2's decisions (next section). In short:

- the bake happens at a moment v2 picks: the title's first frame, held at black;
- a lean frame that comes before it is an error, not a silent bake;
- it never happens again in the session;
- a disk cache may take the cost off later starts, if nothing stale is ever drawn.

## What decides the bytes

### The inputs (A's key)

Every input that can change a byte of the array:

1. **The bake fragment shader's compiled bytes** (`production_detail_bake.frag.spv`, 25,140 bytes in this build, or
   `.metallib`). They include `production_surface.hlsli` (`btbh_detail_hash`) and `production_surface_detail.hlsli`
   (`btbh_paving_slab`, `btbh_glass_pane`). A change to the HLSL that changes the output changes these bytes.
2. **The post vertex shader's compiled bytes** (`production_post.vert.spv`, 1,032 bytes). Only its coverage matters,
   because the pixel centres come from the rasterizer, but its bytes are the cheap proxy.
3. **The recipe in `scene.c`:** the size, layers, levels and format, the points (1, then 4), the uniform block (the
   layer, the size, `detail_parameters.z` = 1), the viewport, the load op and the triangle count.
4. **The GPU, the driver and its compiler:** FMA contraction, an approximate divide (`bake.frag` 53 guards against
   one), the `sin`, `cos` and `atan2` in `btbh_glass_pane` (`production_surface_detail.hlsli` 61-63), the fbm's
   floor and fract, and the UNORM conversion's rounding. On Metal, the OS ships the compiler.
5. **SDL's translation:** SDL passes SPIR-V and metallib through, but it sets the pipeline's and the pass's state.
   Its version is a cheap guard.

Not inputs:

- textures (there are none);
- the batches' `detail_parameters` x, y and w, the paving's block variation and the wetness, which the lean files apply
  when they sample;
- the window, the frame, the time and the scene;
- the device's format support (RGBA8 color target and sampler is a format every device has; there is no branch).

### Determinism, measured

- **One GPU and driver (RTX 3070 Ti, 621.14):** 27 bakes, each in its own process, were all equal: MD5
  `8c49db31...`, 64-bit hash `8b171966e9841c3f`. They covered five configurations:
  - the pipeline compiled cold (a fresh driver cache);
  - from the driver's disk cache;
  - compiled cold with a Vulkan pipeline cache file named;
  - from the Vulkan pipeline cache with the driver's cache empty;
  - the 30 draws submitted and waited one by one (each its own command buffer).
- **The upload is the bake:** in 25 of 25 runs, the bytes uploaded into a new array (as A's hit does) read back equal
  to the bake's.
- **Across GPUs: not measurable here.**
  - The Ryzen's Radeon iGPU's Vulkan driver fails `vkCreateInstance` (-3), so only the NVIDIA GPU is visible.
  - SDL's Vulkan backend refuses Chrome's SwiftShader (Vulkan 1.0.5).
  - The Metal build was not run for this draft.
  - M5 reads the Xiaomi's bake back. It matters only for D: A keys on the device, so it never mixes GPUs.
- **Against the full shader** (the lean look smoke at this build, the bake up close, levels of 255): near the origin
  the largest difference is 1 level (mean 0.15-0.29, over 6,481-9,188 texels that differ). 200 units off it is up to 8
  on ground and 17 on grass (mean 1.3-4.7). The smoke bounds only the origin, at 12 levels.

### How well it compresses

- zlib 6: 1,459,212 bytes (34.8 %); zlib 9: 1,368,762 (32.6 %).
- lzma: 699,432 (16.7 %).
- A stores it raw (question 7): inflating on the phone would cost about what it saves in the read.

## Decisions (v2, 2026-12-06)

v2 decided these, from its main at `fcbaf5520` (`screens.rs`), relayed by its coordinator, before the questions:

1. **The quiet slot is the title's first frame.**
   - The title fades up from black over `TITLE_OPENING_S` = 1.6 s (`screens.rs` 173; the black overlay, 286-290).
   - v2 holds the fade at black for the one frame that bakes, before the diorama's first lean frame. A 0.3 s stall
     there reads as part of the fade.
   - The next run's start is quiet too, but the title diorama draws lean first, so the bake must come before it.
2. **A host-timed bake.** The host makes an explicit call on the title's first frame, and the renderer fails loudly if
   a lean frame comes before it. "Loudly" is defined below ("The explicit mode").
3. **Today's bake stays the default.** A host that never calls the bake gets today's bake at the first lean pipeline.
   That covers CHIMERA, Tyrian3D and v1, which draw no lean frame and so bake nothing.
4. **A disk cache on top is welcome,** if its key is cheap and a stale entry rebakes rather than drawing wrong.
5. **The bake never lands in the first frames of play.**
6. **B with optional A, unless the measurements show a real problem.** They don't:
   - B is today's bake at another moment, and the bytes don't depend on the moment or the path (27 of 27);
   - A's hit uploads that device's own bytes (25 of 25 equal).

Then v2 answered "Questions for v2" (below), relayed by its coordinator on 2026-12-06:

7. **Every default but question 3:** questions 1, 2 and 4 to 10 as their defaults say. The call goes once a process
   at the top of the present path, ahead of every path to a lean pipeline, on every platform and whatever the preset
   (questions 1, 2 and 4: 4,194,300 bytes of video memory on a desktop that may never draw lean is fine). The bake
   waits for its draws (question 5). The disk cache is phase 2, gated by M1 (questions 6 to 9), and nothing is shipped
   (question 10).
8. **Question 3, the refusal: fatal while developing, a late bake in release.**
   - In debug, dev and scripted runs, tours, captures and v2's gate, a refusal ends the run (the `?` path), as the
     default says.
   - A release build instead logs one warning, calls `btbh_gpu_device_bake_lean_detail`, and retries the refused call
     once.
   - So the renderer must leave nothing behind a refusal that breaks the bake or the retry: no swapchain texture
     acquired, no command buffer open, no frame half begun, no pipeline set partly made, and no counter that holds back
     the next frame. Refused, then the call, then the same call again, on each refused path: the retry draws, a
     frame's picture is an implicit device's to the byte, `refused_calls` stays at the refusals, and the refused call
     made nothing. The header says the sequence is supported. Built so ("As built, phase 1 (0.34.0)").
9. **The title's fade holds the bake's frame:** the 1.6 s fade from black (`TITLE_OPENING_S`) covers it.

## Design

### Phasing

- **Phase 1 (0.34.0): B.** The call, the device flag, the refusal, and the device's hold. It saves no time; it moves
  the bake to a moment the host picks and keeps it from ever recurring.
- **Phase 2 (0.34.x or later, gated by M1): A.** The cache file in the same call. Phase 1 already defines its fields,
  so no struct grows. It is built if the phone's warm-start bake is worth caching (question 6).

### Phase 1: the host-timed bake (B)

#### API

```c
/* ---- The lean surface detail, baked when the host says (since 0.34.0, RFC 0031, for Be The Bullet Hell v2) ----
   The lean files' baked surface detail (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS) is baked by the first lean pipeline
   any of the device's runtimes makes, unless the host bakes it first with btbh_gpu_device_bake_lean_detail: at a
   moment it picks (Be The Bullet Hell v2: the title's first frame, held at black), the same bake to the byte. After
   that call the device holds the array until its shutdown, and no lean frame or prewarm bakes again. A device made
   with BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT bakes only there: until the call, its lean calls are refused. */
#define BTBH_GPU_HAS_LEAN_DETAIL_BAKE 1

/* BTBHGPUDeviceOptions.flags (since 0.34.0). */
typedef enum BTBHGPUDeviceFlags {
    /* The lean surface detail is baked only by btbh_gpu_device_bake_lean_detail. Until a call succeeds, each lean call
       of the device's windows fails with BTBH_GPU_INVALID_ARGUMENT and makes, draws and presents nothing: a present,
       a present of views, a render into a target or a target view, and the four prewarms, with the post bit or with
       BTBH_GPU_SCENE_LEAN=1. The report names the call; the device logs one line (SDL_Log) at its first refusal and
       counts them all (BTBHGPULeanDetailStatus.refused_calls). Full frames are unaffected. */
    BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT = 1u << 0
} BTBHGPUDeviceFlags;

/* btbh_gpu_device_create_ex's options (since 0.27.0). Zero it, then set what you need. */
typedef struct BTBHGPUDeviceOptions {
    const char *pipeline_cache_path;
    /* BTBHGPUDeviceFlags (since 0.34.0, the old reserved[0]): 0 as before. An unknown bit is refused
       (BTBH_GPU_INVALID_ARGUMENT, BTBH_GPU_ERROR_STAGE_DEVICE_PROPERTIES). */
    uint64_t flags;
    /* Zero (a non-zero word is refused), for options to come. */
    uint64_t reserved[6];
} BTBHGPUDeviceOptions;

/* btbh_gpu_device_bake_lean_detail's input. Zero it, then set what you need. */
typedef struct BTBHGPULeanDetailBake {
    /* production_detail_bake.frag (.spv or .metallib), built and shipped with the lean files. */
    const char *bake_fragment_shader_path;
    /* The post vertex shader the frames take (production_post.vert): the bake draws its full-screen triangle. */
    const char *post_vertex_shader_path;
    BTBHGPUShaderFormat shader_format;
    uint32_t reserved0;
    /* Phase 2 (RFC 0031's option A): the cache file (UTF-8), NULL or "" for none. Until phase 2 a non-empty path is
       refused (BTBH_GPU_INVALID_ARGUMENT). */
    const char *cache_path;
    /* Zero (a non-zero word is refused). */
    uint64_t reserved[4];
} BTBHGPULeanDetailBake;

typedef enum BTBHGPULeanDetailSource {
    /* The device holds no array (nothing baked yet, or released with its last lean runtime). */
    BTBH_GPU_LEAN_DETAIL_NONE = 0,
    /* Baked: by the call, or (without it) by the first lean pipeline. */
    BTBH_GPU_LEAN_DETAIL_BAKED = 1,
    /* The call found the device holding the array already: nothing done (the device holds it from then on). */
    BTBH_GPU_LEAN_DETAIL_HELD = 2,
    /* Phase 2: uploaded from the cache file. */
    BTBH_GPU_LEAN_DETAIL_LOADED = 3
} BTBHGPULeanDetailSource;

/* The device's lean surface detail (btbh_gpu_device_bake_lean_detail, btbh_gpu_device_lean_detail_status). */
typedef struct BTBHGPULeanDetailStatus {
    BTBHGPULeanDetailSource source;
    /* 1 while the device holds the array; 1 once a call has made the device hold it until its shutdown. */
    uint32_t held;
    uint32_t held_by_device;
    /* 1 with BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT; the lean calls refused before the bake. */
    uint32_t explicit_mode;
    uint32_t refused_calls;
    /* 4,194,300 while held. */
    uint64_t bytes;
    /* The last bake's or load's wall time, and its parts: the shaders, pipeline, array and sampler made; the 30 draws
       recorded, submitted and waited for (with what was queued before them). Whoever baked: the call or a lean
       pipeline. */
    double milliseconds;
    double made_milliseconds;
    double draw_milliseconds;
    /* Phase 2 (0 until then): BTBHGPULeanDetailCacheState and BTBHGPULeanDetailCacheReason; the file's read and
       checks, the hit's upload (waited for), the miss's readback, hash and write. */
    uint32_t cache_state;
    uint32_t cache_reason;
    double cache_read_milliseconds;
    double cache_upload_milliseconds;
    double cache_save_milliseconds;
    /* The last outcome as its log line gives it ("baked in 4.0 ms (...)", "refused: ..."); "" before any. */
    char message[256];
    uint64_t reserved[4];
} BTBHGPULeanDetailStatus;

/* Bakes the lean surface detail now, on the thread that presents the device's windows (not during one of its calls),
   and makes the device hold it until btbh_gpu_device_shutdown. BTBH_GPU_OK when the device holds the array after the
   call (BAKED, or HELD: nothing done, at no cost; phase 2: LOADED). BTBH_GPU_INVALID_ARGUMENT for a NULL or shut-down
   device or bake, a path NULL, empty or too long, a shader file missing (named, as the frames' check names it), an
   unknown format or a non-zero reserved word. BTBH_GPU_DEVICE_FAILURE when a shader, the pipeline, the array or the
   draws fail (SDL's error). On a failure the device holds nothing, the explicit mode keeps refusing, and the call
   may be made again. `status` may be NULL. */
BTBHGPUResult btbh_gpu_device_bake_lean_detail(
    BTBHGPUDevice *device,
    const BTBHGPULeanDetailBake *bake,
    BTBHGPULeanDetailStatus *status
);
/* The device's lean surface detail now: BTBH_GPU_OK and `*status` filled (NONE before any bake);
   BTBH_GPU_INVALID_ARGUMENT for a NULL device or status, or a device shut down. The thread that presents. */
BTBHGPUResult btbh_gpu_device_lean_detail_status(
    const BTBHGPUDevice *device,
    BTBHGPULeanDetailStatus *status
);
```

#### The call

- **One bake, two ways in.** The bake's body (`scene.c` 4954-5117) moves into a device-level function that takes the
  two paths, the format and a status. The runtime path (a lean pipeline in implicit mode) and the call both use it.
  The shaders, pipeline, array, sampler, uniforms, viewport, passes, command buffer and wait stay as they are. So
  the call's array is today's to the byte.
- **The device holds it.** A successful call sets `lean_detail_device_held` and counts the device as one user.
  `btbh_gpu_window_release_scene`'s last runtime never reaches 0, so it never releases the array, and the device's
  shutdown does as today. The array lives from the call to the shutdown: no lean pipeline in the session can bake.
  This holds with or without the flag.
- **Idempotent.** A device that holds the array returns `BTBH_GPU_OK` at once, with source `HELD` and 0 ms. The device
  holds it from then on, even if a runtime's implicit bake made it.
- **It needs no window.** It records on its own command buffer, as the bake does today. v2 has claimed its window
  by then anyway.
- **The status carries the numbers** whoever baked, including an implicit bake. v2 can log them through its own
  logger, and M1 and M3 can read them without the stdout line, which still prints once a process as today.

#### The explicit mode: refused, loudly

With `BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT`, until a call succeeds:

- **Where:** in `btbh_gpu_scene_check_lean_shader`'s `!baked` branch (`scene.c` 10462), before the bake
  shaders' check. Every lean call passes through that branch before anything is made: frames, views and renders at
  19206, and the four prewarms at 23518. As a guard, the runtime path (`btbh_gpu_scene_lean_detail_bake`) also
  refuses rather than bakes on an explicit device that holds no array, so a future caller can't bake by accident.
- **What the caller gets:** `BTBH_GPU_INVALID_ARGUMENT`, and nothing made, drawn or presented. This is what a missing
  lean file gets today.
- **The report's message:** "BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: the lean surface detail isn't baked: the device
  is BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT, so call btbh_gpu_device_bake_lean_detail before its first lean call
  (refused: btbh_gpu_window_scene_prewarm)", naming the refused function.
- **The log:** one `SDL_Log` line a device, at its first refusal, with the same text (logcat on Android). Every
  refusal counts in `refused_calls`.
- **In v2:**
  - The title prewarm's `?` (`present.rs` 123) returns the error, and `main.rs` 6487 (`game.frame()?`) ends the
    loop with the message.
  - The graphics measure's prewarm part (111-116) and the split's prewarm (151-158) only warn, so the frame's own
    present is the one refused, and that ends the loop the same way.
  - So a missed path is found the first time it runs.
- **Full frames are unaffected,** because the full shaders draw the pattern themselves. With
  `BTBH_GPU_SCENE_LEAN=1` (the debug switch), a full frame becomes lean and is refused the same way.

#### Without the flag

Nothing changes:

- The first lean pipeline bakes, the last lean runtime releases the array, and the stdout line prints once. The
  frames, the logs and the shaders are 0.33.0's to the byte.
- CHIMERA, Tyrian3D and v1 never set the lean bit, so they bake nothing, as today.
- A host may call the bake without the flag. It then bakes at that moment and the device holds the array; there is
  just no refusal if a lean frame comes first (that frame bakes, as today).

#### What a lean frame draws before the bake

- **In explicit mode, nothing:** the frame is refused. A lean frame with no array or a stand-in array would draw a
  different look (no grain, no slabs, no panes), and v2 asked for loud, not wrong.
- **Without the flag:** the frame bakes, then draws, as today.

#### Threads

The call runs on the thread that presents the device's windows, as frames and prewarms do. The `lean_detail_*`
fields stay unlocked. The status function runs on the same thread.

### Phase 2: the disk cache (A)

#### The file

The format follows the pipeline cache (`btbh_gpu.h` 2766-2820, `pipeline_cache.c`):

- **A 128-byte header**, little-endian:
  - `"BTBHLDTL"`, the format's version (1) and the header's size;
  - the key: the renderer's version (if kept, question 8), SDL's version (`SDL_GetVersion`), the backend, the recipe
    (size, layers, levels, format, the two point counts, and a recipe version the bake's C code bumps), the 64-bit
    hashes of the two shaders' bytes and of the device's identity;
  - the payload's size (4,194,300) and its 64-bit hash (`btbh_gpu_pipeline_cache_hash`).
- **Then the payload:** the 30 subresources, layer by layer and level by level, rows packed at 4 bytes a texel, raw.

#### The key

- **The shaders:** the call reads both files, about 26 KB, and hashes them, which takes microseconds. On a hit it makes
  no shader module and no pipeline.
- **The device and driver:**
  - On Vulkan: SDL's device properties: the name, the driver's name, its version and its info. Here they are "NVIDIA
    GeForce RTX 3070 Ti", "NVIDIA", "621.14.0.0" and "621.14".
  - Where SDL gives no driver version (a driver without `VK_KHR_driver_properties`), the renderer uses the
    pipelineCacheUUID that 0.27.0's pipeline cache reads, when it has one. With neither, A is unavailable on that
    device, which then bakes as in phase 1. M4 logs what the Adreno gives.
  - On Metal, SDL gives the name only. The renderer adds the OS's build (`sysctlbyname("kern.osversion")`): an OS
    update ships a new Metal compiler, so it rebakes.
- **Each key part is compared on its own,** so the log says what changed ("another driver's", "another bake shader").

#### A hit, a miss, and what fails

- **A hit:**
  1. Read the file. Its size must be exactly the header plus the payload.
  2. Check the magic, the format and the header's size, then each key part, then the payload's hash.
  3. Make the array (the same usage as a bake) and the sampler.
  4. Upload in one copy pass from one transfer buffer, and wait.

  The source is `LOADED`.
- **A miss:**
  1. Bake, as in phase 1.
  2. Read the array back in one download copy pass, and wait.
  3. Hash it.
  4. Write `<file>.<process id>.tmp`, close it, and rename it over the file (`pipeline_cache.c`'s rename:
     `MoveFileExW` on Windows, `rename` elsewhere).

  The source is `BAKED`.
- **Failures:**
  - **Corrupt** (a payload byte), **cut short**, **appended to**, **bad magic**, or an **empty file:** rejected with
    the reason, baked and rewritten, never uploaded.
  - **Stale** (a new renderer if kept in the key, a new SDL, a recipe change, either shader changed): rejected,
    naming the part, baked and rewritten. A stale entry can't draw wrong unless an input is missing from the key.
    The list above is complete, and the renderer's version, by default, covers any recipe change that forgot to bump
    the recipe version.
  - **Another GPU or driver:** rejected and rebaked. This covers Android's backup restoring the app's files onto
    another phone, a driver update through the Play Store, and a laptop's other GPU.
  - **A full disk, or a missing or read-only folder:** the write fails but the call still returns `BTBH_GPU_OK`
    (`BAKED`). The status and one log line say why, and the old file stays as it was. The next start bakes again,
    no worse than phase 1.
  - **A temporary left by a killed process:** never read. The same process id overwrites it.
  - **Two processes or devices on one file:** each reads, each writes atomically, and the last rename wins. Both
    files are valid for their writer. There is no lock: the file is written only inside the call, unlike the
    pipeline cache's repeated saves.
  - **The pipeline cache's own file named by mistake:** the call refuses a cache path equal to the device's
    `pipeline_cache_path`, so a miss can't overwrite `pipelines.bin`.

  `cache_state` is one of `OFF`, `UNAVAILABLE`, `EMPTY` (no file), `LOADED` and `REJECTED`, with a reason, and the
  save's outcome is kept beside it.
- **The log:** one `SDL_Log` line a call with a path, starting `BTBH_GPU_LEAN_DETAIL_CACHE`: the state, why, and the
  times.

#### The environment variable

`BTBH_GPU_LEAN_DETAIL_CACHE`, read at each call, follows the rules of `BTBH_GPU_PIPELINE_CACHE`:

- a path wins over the host's;
- "0" turns the cache off;
- a switch's value ("1", "on", ...) is refused with one error line.

It is for tests and for M4.

### Metal and Vulkan

- **Phase 1 needs no backend code.** It uses the SDL GPU calls the bake already makes. Metal takes the metallib
  (entry `main0`); Vulkan takes SPIR-V. Both run the same smoke (`check.ps1`, `check.sh`).
- **Phase 2:**
  - SDL's upload and download copy passes and SDL's file calls, on both backends.
  - The device key: SDL's four strings on Vulkan; the name and `kern.osversion` on Apple.
  - Metal has no VkPipelineCache, but the OS caches Metal pipelines. So a warm iOS start compiles nothing either, and
    A would save iOS only the draws.

## Minimal example

```c
BTBHGPUDeviceOptions options;
memset(&options, 0, sizeof(options));
options.pipeline_cache_path = pipelines_bin;            /* as since 0.27.0, or NULL */
options.flags = BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT;    /* a lean call before the bake is an error */
BTBHGPUDevice *device = btbh_gpu_device_create_ex(&descriptor, &options, &device_report);
/* ... the window claimed, the load ... */

/* The first frame that may draw lean (v2: the title's first frame, its fade held at black), before any prewarm: */
BTBHGPULeanDetailBake bake;
memset(&bake, 0, sizeof(bake));
bake.bake_fragment_shader_path = "shaders/production_detail_bake.frag.spv";
bake.post_vertex_shader_path = "shaders/production_post.vert.spv";
bake.shader_format = BTBH_GPU_SHADER_FORMAT_SPIRV;
BTBHGPULeanDetailStatus status;
if (btbh_gpu_device_bake_lean_detail(device, &bake, &status) != BTBH_GPU_OK) {
    fail(status.message);
}
log("lean detail: %.1f ms (made %.1f, draws %.1f)", status.milliseconds, status.made_milliseconds,
    status.draw_milliseconds);
/* ... then the prewarm and the frames, as today: none of them bakes. */
```

In v2: `Gpu::open` sets the flag. A once-flag in the present path makes the call before the first prewarm or scene
frame of the process; on a normal start, that is the title's first frame, with `screens::title`'s `m.intro` held at 0
for it.

## Identity

- **B:** the call runs today's bake (the same shaders, recipe, command buffer and wait), only at another moment. The
  array is today's to the byte, and so is every frame after it. The bytes don't depend on the moment or the path: 27
  of 27 bakes were equal, cold, from either cache, and drawn one draw at a time.
- **The explicit mode before the call:** a refused call, never another look.
- **A:** a hit uploads bytes the same device and driver baked from the same inputs. It is a bake of that device to
  the byte wherever the bake is deterministic: measured on NVIDIA, and on the Adreno by M5. The upload itself is
  exact (25 of 25 read back equal), and the array is made with the bake's usage.
- **C, E:** the same draws: identical.
- **D:** identical only on the GPU that baked it.

## Cost

### Desktop (measured)

RTX 3070 Ti, driver 621.14, Vulkan, Release, a lean prewarm of one cube into a 128 x 128 target in a fresh process.
Five processes a row, interleaved, under the perf lock. Times in ms: the median, with the range for the pipeline.

| Start | Shaders | Pipeline | Array, sampler | Record, submit | Wait | Bake |
| --- | --- | --- | --- | --- | --- | --- |
| The driver's cache warm (a desktop's every start) | 0.24 | 1.08 (0.98-1.12) | 0.31 | 0.25 | 2.12 | 4.0 |
| Cold: the driver's cache empty, no pipeline cache | 0.23 | 45.8 (40.2-70.0) | 0.47 | 0.28 | 2.13 | 48.9 |
| Cold, a pipeline cache file named (a phone's first start, here) | 0.24 | 44.7 (40.2-47.3) | 0.44 | 0.25 | 2.18 | 47.8 |
| From that file, the driver's cache empty (a phone's later starts, here) | 0.24 | 11.7 (11.2-11.9) | 0.32 | 0.26 | 2.11 | 14.6 |

- **Bake** is the sum of the parts. The bake's own stdout line read about 0.8 ms more in these runs: the probe's
  print sat inside its window. The lean look smoke, uninstrumented, warm: 2.82 ms (made 1.07, draws 1.75).
- **The GPU:**
  - The 30 draws again, in one command buffer, after the bake: 0.56 ms (0.55-0.67, 25 runs).
  - Each draw alone, waited for: the first (layer 0, level 0) 1.9-2.1 ms, even with the queue drained first; the
    others 0.07-0.11 ms; level 1 0.11-0.30 ms.
  - So the 2.1 ms wait in a fresh process is about 1.5 ms of an idle GPU's first work and 0.6 ms of shading.
- **The compile** is 94 % of a cold bake here, and 97 % in Round 10's logs (29-34 of 30-35 ms).
- **A's parts** (25 processes):

  | Step | ms |
  | --- | --- |
  | Readback: one copy pass of 30 regions (record and submit, wait, map and copy out) | 1.4 |
  | Hash of 4,194,300 bytes | 0.72 (0.62-0.83) |
  | Write (temporary, close, rename) | 1.8 (1.6-2.8) |
  | Read (`SDL_LoadFile`) | 5.2 (4.0-7.4) |
  | Upload (array 0.14, stage 0.53, record and submit 0.09, wait 0.24) | 1.0 |

  - A hit is about 6.9 ms (read, hash, upload), against a warm bake of 4.0 ms (the driver's cache) or 14.6 ms (the
    pipeline cache alone).
  - A miss adds about 3.9 ms (readback, hash, write) to a bake.
  - So on the desktop A pays off only on a cold driver cache, where it saves about 42 ms.

### The phone (known, and estimated)

- **Known:**
  - 243-340 ms a start in 0.25.0, and 254-289 ms in Round 7, all compiled. The pipeline cache didn't exist yet.
  - Round 10's title prewarm, bake inside: 1.45-1.53 s with an empty pipeline cache file and 0.12-0.13 s warm.
- **Estimated** ("What it costs" above):
  - a warm start's bake today, about 15-50 ms (the pipeline from the cache, the draws, the first work's latency);
  - a cold one, 0.25-0.34 s (the compile, about 85-250 ms, nearly doubling hot);
  - plus whatever the load left queued.
- **A's hit on the phone (estimated):** the read of 4.2 MB, 5-15 ms; the hash, 2-3 ms; the upload, 2-5 ms. That is
  about 10-20 ms.

### What each option saves on the phone

| Option | A warm start | A first start (install, renderer update, driver update) | Builds |
| --- | --- | --- | --- |
| B, the host-timed bake | 0 (moved to the black frame; never again in the session) | 0 (moved) | 0.34.0 |
| A on B, the renderer's version in the key | est. 0-30 ms | 0 (a miss; plus est. 10-30 ms to read back and write) | phase 2 |
| A on B, the renderer's version out of the key | est. 0-30 ms | the compile at a renderer update (est. 0.1-0.25 s); 0 at an install or a driver update | phase 2 |
| C, a worker during the load | up to the whole bake off the critical path | the same | not proposed |
| D, a shipped array | as A's hit | the whole bake, everywhere | not proposed |
| E, no wait | the wait (2 ms here; 22 ms of queued uploads on v2's PC) | the same | not proposed |

## Options weighed

### A: a disk cache keyed by every input

- **API:** a `cache_path` in the call's struct (as phase 2 has it), or a device option.
- **Identity:** byte for byte that device's bake, by the key, the payload's hash and the 25 of 25 uploads.
- **Invalidation:** any key part. That covers the shaders' bytes, the recipe, SDL, optionally the renderer, and the
  device and driver.
- **Failures:** as "A hit, a miss, and what fails": each rebakes and rewrites, or leaves the old file.
- **Metal and Vulkan:** none beyond SDL's copy passes; `kern.osversion` on Apple.
- **Saves on the phone:** little on a warm start, and the compile at a renderer update only without the renderer's
  version in the key.
- **Alone, without B,** a miss still lands wherever the first lean pipeline is, and an implicit host would read and
  write a 4 MB file it never asked for. So A sits on B.

### B: an explicit, host-timed bake

- **API:** one device flag, one call, one status call (phase 1).
- **Identity:** today's bake.
- **Invalidation:** none; nothing is kept across processes.
- **Failures:** a missing shader or a device failure fails the call, which may be retried; a refused lean call ends
  v2's loop with a message.
- **Metal and Vulkan:** none.
- **What it gives:** the bake moves into v2's quiet slot, never recurs in a session (the device holds it), and a
  missed path is found the first time it runs. It saves no time.

### C: spread over frames, or on a worker

- **Over frames:** the compile, 94-97 % of a cold bake, is one call that can't be split. The draws (0.6 ms) aren't
  worth splitting. Lean frames would wait for the last layer anyway. Rejected.
- **On a worker thread during the load:** SDL allows making a pipeline, and acquiring and submitting a command buffer,
  on another thread. The rendering thread would wait on the worker's fence before its first lean call.
  - It could hide the whole bake behind v2's load (seconds on the phone).
  - It brings threads into the renderer's device state (the `lean_detail_*` fields and the status), which today has
    one rendering thread.
  - The compile competes with the load's own threads: Round 10's threaded prewarm with a cold cache took 42-60 ms
    against 30 ms on one thread.
  - The black frame already hides the bake.
  - Not proposed. It can come later on top of B's call (a `_begin` and `_end` pair) if the held frame ever shows.
- **Identity:** the same draws.

### D: the host ships a pre-baked array

- **API:** A's file, shipped in the APK, with the device part of the key a wildcard.
- **Identity:** every GPU gets the baking GPU's rounding. Near the origin that is probably within a level or two of
  its own bake (M5 says), but it is not today's bake on that device.
- **Invalidation:** the host rebakes and reships at each change to the bake.
- **Failures:** a stale shipped file must still be caught (the shaders' hashes and the recipe), and then it bakes.
- **Size:** 4.2 MB in the APK, or 0.7 MB with lzma plus an inflate at start.
- **Saves on the phone:** the whole bake at a first start.
- Not proposed: it trades identity for a first start that the black frame already hides.

### E: submit without waiting

- **Identity:** the same. SDL orders a device's submissions, and a later frame's sampling waits for the bake's
  passes.
- **Saves on the phone:** the wait, which here is 2.1 ms and on v2's PC was about 22 ms of queued uploads.
- **Costs:** the bake's failure is no longer seen in the call, and in the quiet slot the wait is free.
- Not proposed: question 5 keeps the door open.

### Combinations, and others

- **B + A** is the recommendation. **B + E** and **B + C** are B's later options. **A + D** would be A's file
  shipped, which is D.
- **A cheaper bake** (fewer points above level 0, fewer levels, a smaller array, or one shader for each layer, each
  smaller to compile): it changes the bytes or may change the compiler's arithmetic. Not in this RFC.
- **Calling B earlier** (at `Gpu::open`, behind a splash or the load's own screen) is B with another slot, and v2's
  choice.

## Tests

Phase 1 adds a smoke, `btbh_gpu_lean_detail_bake_smoke`, with the lean look smoke's scene helpers. It runs on Vulkan
and on Metal (`check.ps1`, `check.sh`):

1. **No flag, no call:** the lean look smoke passes unchanged (the first lean pipeline bakes, the last runtime
   releases, the stdout line prints once).
2. **The flag, before the call:**
   - a lean present, present of views, render into a target, target view, and each of the four prewarms fail with
     `BTBH_GPU_INVALID_ARGUMENT`, each message naming its call;
   - nothing is made: the lazy creation log is empty, there is no bake pipeline, `btbh_gpu_scene_lean_detail_runtimes`
     is 0 and there is no array;
   - `refused_calls` counts each;
   - exactly one `SDL_Log` line appears (captured with an SDL log output function);
   - a full present draws as without the flag, and `BTBH_GPU_SCENE_LEAN=1` on a full present is refused.
3. **The call:**
   - it returns `BTBH_GPU_OK`, `BAKED`, 4,194,300 bytes, milliseconds above 0, and the stdout line once;
   - again: `BTBH_GPU_OK`, `HELD`, 0 ms, nothing made.
4. **After it:**
   - every lean call draws;
   - the array read back (an internal hook) equals an implicit bake's on a second device;
   - a lean picture equals the implicit device's to the byte.
5. **Held by the device:** after every window and target view is released, a new window's lean frame bakes nothing
   (no stdout line, no bake pipeline in the lazy log) and uses the same array.
6. **Errors:**
   - a NULL device or bake, or a shut-down device;
   - a missing bake shader: named, nothing held, still refusing; then the shader put back, the call retried, `BAKED`;
   - a missing post vertex shader, a wrong format, a non-zero reserved word, a cache path in phase 1;
   - an unknown device flag bit refuses the device's creation;
   - the status before anything: `NONE`, and `explicit_mode` as set.
7. **No flag, the call first:** `BAKED` and held; the first lean frame bakes nothing.

Phase 2 adds to the same smoke, in a temporary folder:

1. **No file:** `BAKED`, and the file written (its header and size). The next device: `LOADED`, the array equal to
   the bake, lean pictures equal, and nothing made on the hit (no bake shader module, no pipeline).
2. **Each key part patched in the header** (renderer, SDL, backend, recipe, device, either shader): `REJECTED`, naming
   the part, then `BAKED`, rewritten, and the next device `LOADED`.
3. **A real shader change:** a copy of `bake.frag`'s module with one debug name's byte changed is still a valid
   module with another hash: `REJECTED` for "another bake shader".
4. **Corrupt:** one payload byte flipped, cut by a byte, a byte appended, a bad magic, an empty file: rejected,
   rebaked, rewritten, never uploaded.
5. **Save failures:** a path in a missing folder, or a read-only file: `BTBH_GPU_OK`, `BAKED`, the save failed with
   why, the file unchanged.
6. **The pipeline cache's own path** as the cache path: refused.
7. **`BTBH_GPU_LEAN_DETAIL_CACHE`:** a path wins, "0" is off, "1" and "on" are refused with one error line.
8. **A stale temporary** beside the file is never read.
9. **Determinism guard:** two devices in one process bake equal arrays. This is the cache's premise, and it fails
   loudly on a driver where it ever isn't true.

## Compatibility

- **Minor (0.34.0), additive, opt-in.**
  - `BTBHGPUDeviceOptions` keeps its 64 bytes and every field's place; `reserved[0]` becomes `flags`, so a host that
    zeroed it is unchanged.
  - Bindings that name the reserved array rename it (v2's FFI in `gpu.rs`; its `..Default::default()` keeps it 0).
- **Without the flag and the call:** 0.33.0's behaviour, frames and logs to the byte. No shader changes: the 154
  shaders keep their bytes.
- **CHIMERA, Tyrian3D, v1 (Swift):** nothing. v1's Swift layer needs no wrapper.
- **v2:** the flag at `Gpu::open`, the FFI for the call and the status, the call in the present path, and the
  title's hold.

## Not in this RFC

- A cheaper or smaller bake: it changes the bytes.
- The lean files' own compile on a first start, and the title prewarm's other 137 pipelines: the pipeline cache's job.
- A worker-thread bake (C) and a shipped array (D): weighed above, not proposed.

## Phone measurements (the Mac session, on the Xiaomi 12X)

Common to all: a cool phone (under 35 °C at the start), interleaved starts, logcat tag `btbh`, v2 main at
`fcbaf5520` or later.

- **M1, now, no build:**
  - Read the bake's line on 5 warm starts (`pipelines.bin` kept), 3 cold ones (`pipelines.bin` removed), and 2 warm
    starts hot (after 10 minutes of play). Note total, made and draws, and the title prewarm's line (ms, made).
  - It gives the warm-start bake today, the compile (cold made minus warm made), and the draws with what is queued
    ahead of them.
- **M2, optional, no build:** `BTBH_PREWARM=0 BTBH_GPU_LOG_LAZY_CREATION=1`, one cold start and one warm. The
  `BTBH_GPU_LAZY` lines time the bake's two shaders (the file read and the module) and its pipeline, without the
  prewarm's other pipelines around them.
- **M3, B built and adopted:**
  - Read the call's status (ms, made, draws) on 5 warm and 3 cold starts.
  - Measure tap-to-menu against M1's.
  - Check that `refused_calls` is 0 at exit after a UI tour, the graphics measure (its progress cleared) and
    Measure again.
- **M4, A built:**
  - 5 starts with both files (`LOADED`: the read and upload ms).
  - 3 with `lean_detail.bin` removed (`BAKED`, and the save's ms).
  - 2 with `pipelines.bin` removed and `lean_detail.bin` kept: a renderer update's start, if the renderer's version
    is out of the key.
  - 1 with the file cut short (`REJECTED`, rebaked).
  - Log the Vulkan identity strings SDL gives on the Adreno (is the driver version there?).
- **M5, once, with A built:** compare the Xiaomi's `lean_detail.bin` payload with the desktop's and the Mac's, layer
  by layer and level by level. It informs D only.

## As built, phase 1 (0.34.0)

Built on `feature/0.34.0-detail-bake` with v2's decisions (every default, question 3 as v2 answered it). Where the
build differs from the design above:

- **The refusal is each lean call's first step, not `btbh_gpu_scene_check_lean_shader`'s.** By the time that check
  runs, the call has already started a frame: the wrappers open the lazy creation scope and the HDR frame start, the
  prewarms their count scope, and the internal paths fill the report and telemetry, create the window's runtime
  (`prepare_frame`), take the frame's `distortion_pending` and the height fade's frame. A refusal there would leave
  some of that behind, which question 3's retry can't have. As built, each of the nine public calls
  (`btbh_gpu_window_scene_present_instances`, `_present_instances_with_visibility`, `_present_views`,
  `_render_to_target`, `_render_to_target_view`, `_prewarm`, `_prewarm_views`, `_prewarm_render_to_target`,
  `_prewarm_render_to_target_view`) asks `btbh_gpu_scene_lean_detail_refused` first. It decides lean as the frame
  will (the post bit and `BTBH_GPU_SCENE_LEAN`, `btbh_gpu_scene_lean_tier`) and, on an explicit device that holds no
  array, fills the report, counts and logs, and returns `BTBH_GPU_INVALID_ARGUMENT` before anything else. No other
  path makes a lean pipeline: the internal paths are reached only through these nine. The runtime's guard stays
  (`btbh_gpu_scene_lean_detail_take`: an explicit device without the array refuses rather than bakes).
- **Every path is clean.** The smoke snapshots the window struct (with its swapchain, command buffer, frame and
  counters), its target and copy textures' structs, and the device struct around each refusal: unchanged but the
  refusal's count, flag and message; no runtime; an empty lazy creation log. The HDR frame start and the pipeline
  cache's save aren't exercised (the smoke's window isn't HDR, and the cache's file is the device's): they hold by
  construction, the refusal being the call's first statement. Then the call, then the same call
  again, against a twin device without the flag that makes the same calls but the refused one: the retry's lazy log
  equals the twin's entry for entry (kind, call, prewarm coverage, frame index, name), its picture is the implicit
  device's and the twin's to the byte, a prewarm makes the twin's count and the frame it warms draws as the twin's.
- **The message is shorter:** "...: the device is BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT; call
  btbh_gpu_device_bake_lean_detail before any lean call (refused: <the call>)", 254 bytes with the longest call's
  name. The design's (", so call ... before its first lean call") made 263, more than the report's 256-byte message
  holds with its terminator.
- **A cascades frame isn't refused by the flag.** Lean with the radiance cascades on is still RFC 0022's error (the
  lean files have no cascades variant), and `btbh_gpu_scene_lean_tier` reads it as full; it isn't counted.
- **`HELD` is the call's outcome only.** The status keeps how the array was made (`BAKED`) and that bake's times;
  its message is the device's last word (a bake, a call's outcome or error, a refusal).
- **The call checks both files before it makes anything** (`SDL_GetPathInfo`: a file, not empty), naming the file
  first and then its path, as the frames' check names a missing lean file. So a missing file fails with
  `BTBH_GPU_INVALID_ARGUMENT` and holds nothing, as the design says, without a shader made.
- **Not tested: `BTBH_GPU_DEVICE_FAILURE`.** A shader of the other backend's format would fail SDL's own
  `SDL_assert_release` in a debug device (it asserts on an incompatible format) instead of returning, and nothing
  else fails on demand. The path returns the report's result and leaves the device as a missing file does.
- **The Swift layer mirrors it** (the design said v1 needs none; asked for with the device options):
  `GPUDeviceProbe(..., leanDetailExplicit:)`, `leanDetailStatus` and `bakeLeanDetail(bakeFragmentShaderPath:
  postVertexShaderPath:)` (the device's format), the same on `GPUWindowProbe`, and `GPUPlatform.leanDetailExplicit`,
  `.leanDetailStatus` and `.bakeLeanDetail()` from its shader folder. `GPULeanDetailSource`'s first case is
  `.notHeld` (Swift's `.none` reads as an optional's).
- **Identity, as "Identity" says:** the 465 shader outputs are the `1a8a2098a` build's byte for byte, and the lean
  look smoke (no flag, no call) built at `1a8a2098a` and here writes 124 of 124 pictures equal to the byte.
- **The smoke** is `btbh_gpu_lean_detail_bake_smoke`, with the lean look smoke's scene. Beyond "Tests": each refused
  path refused, baked and retried on a device of its own (question 3); the device's hold against a control without the
  call (whose last window's release does release the array, and whose prewarm then bakes); and the unknown flag bits.
  It inits SDL's video itself, so its devices, made and shut down overlapping, don't take it from each other.

### After review 1 (of `d1e0c81fd`)

No blockers; one important finding and eight nits, each taken:

1. **A missing file's path on the Mac** (important): the smoke found it with `strstr` in a report message cut at 255
   characters, which a long build folder (`check.sh`'s `${TMPDIR}/btbh-renderer-check`, about 96 characters, with
   Metal's 185 characters of text) cuts. It uses 0.27.1's `smoke_message_names` now; no other full-path `strstr` on a
   capped message was left.
2. **The format against the backend:** the call refuses a format the device's backend doesn't take
   (`SDL_GetGPUShaderFormats`: a metallib on Vulkan, SPIR-V on Metal), which SDL would assert on in a debug device and
   read wrong in a release one; `BTBH_GPU_DEVICE_FAILURE` is SDL's errors only. A smoke case.
3. **The live window's tier switch can't show the hold:** lean, full, lean on a live window makes nothing of the
   bake's without the call too (the control's lean after full is 0). It is labelled as that; the hold is shown by the
   window closed and a new window's lean frame, against the control that bakes again there.
4. **No "no stdout line" checks:** the bake's line is said once a process (a static atomic), so only the process's
   first bake (the call's, in the smoke) can show it. The later checks use the lazy log, the array and the bake's
   record (its message and time) instead. The design's "Tests" item 5 ("no stdout line") is dropped.
5. **Full calls unaffected is checked:** each of the five full frame kinds an explicit device draws before its bake
   is the implicit device's full frame, 0 px. The HDR frame start and the pipeline cache's save after a refusal hold
   by construction (above).
6. **A refused present of views zeroes its view reports,** as the views' checks do; the smoke fills them with garbage
   before each call and checks a refusal's are zero, a drawn one's written. (The delta review: only as the views'
   checks do. The two refusals before them, a NULL report and a frame Canvas2D hasn't finalized, leave the reports as
   they were, on any device; the zeroing isn't moved, which would change those errors for implicit devices too.)
7. **Hygiene:** `BTBHGPULeanDetailStatus.reserved0` takes the 4 bytes of padding after `refused_calls` (0; the smoke
   asserts the offsets, the size unchanged). The call refuses a bake shader whose file isn't
   `production_detail_bake.frag` in the format given (`.spv` or `.metallib`), the folder free: loud, not wrong. A smoke
   case, with a file that is there. (The delta review: the post vertex shader's name is the host's, as the frames take
   it, so the call doesn't check it; the format and backend checks hold for both shaders. Its smoke case is a control
   now: `production_post.vert` copied under another name bakes, the array the implicit device's.)
8. **ADOPT:** bindgen's spelling of the flag (`ffi::BTBHGPUDeviceFlags_BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT as u64`),
   a refusal told by `refused_calls` rising rather than the message's words, and v2's two sites that swallow a
   prewarm's error and mark the work done (`present.rs` 111-117, the graphics measure's `b.warm_report(1, 1)`; 169-178,
   the split's `split_warmed`).

## Questions for v2

Answered on 2026-12-06: "Decisions (v2, 2026-12-06)", items 7 to 9. Each had a default.

1. **Where the call goes.**
   - **Default:** once a process, in the present path before any prewarm or scene frame (a once-flag in `Gpu`). On a
     normal start that is the title's first frame, with its fade held at black (`m.intro` at 0 for that frame). It
     runs on every platform, whatever the preset.
   - **Phone:** M3. The held frame should be at most 0.13 s warm and about 0.3 s cold. Tap-to-menu should not grow.
   - **Test:** the renderer smoke's items 2-4. In v2, a desktop start with `BTBH_PHONE_LOW=1` logs the status's line
     once and `refused_calls` 0 at exit.
2. **Every path to a lean pipeline comes after it:** the title diorama, the graphics measure's prewarm parts at a
   phone's first plain start and at Measure again, tours, captures with `BTBH_PHONE_LOW`, the v1 cards' previews
   (`prewarm_target_kinds` on an aside runtime), split views (`prewarm_views`) and `BTBH_PREWARM=0`.
   - **Default:** the once-flag sits at the top of the present path, ahead of all of them. Anything that calls the
     renderer outside that path calls the same `Gpu` method first.
   - **Phone:** M3's tour and measure, `refused_calls` 0.
   - **Test:** in v2, each path run first in a fresh process (a tour, a capture, the measure with its progress
     cleared, `BTBH_PREWARM=0`) on the desktop with `BTBH_PHONE_LOW=1`, with no refusal; and one run with the call
     removed ends with the renderer's message.
3. **"Loudly", and where the flag is set.**
   - **Default:** the refusal ends the game (your `?` path) in every build, and v2 sets the flag on every platform. A
     desktop lean run then finds a missed path during development, where it costs least. The alternative is for a
     release build to catch the refusal, make the call, log "late bake", and retry the frame once. It is your call:
     the renderer refuses the same way in both.
   - **Phone:** none beyond M3.
   - **Test:** the renderer smoke's item 2 (the message, the one log line, the count, nothing made).
4. **A tier switch mid-session.** Once the call has run, the device holds the array until its shutdown. So switching
   to a lean preset in Options, Measure again, or any preset change never bakes.
   - **Default:** call it at the start whatever the preset. That costs 4,194,300 bytes of video memory on a desktop
     that may never draw lean, and 4 ms (warm) to 49 ms (cold) at its start, in the black frame. The alternative:
     call it only with a lean preset in force and at a switch to one; the switch's frame (in Options) then pays it.
   - **Phone:** none (phones start lean).
   - **Test:** the renderer smoke's item 5. In v2: Low, then Medium, then Low in Options with the lazy creation log
     on, and no bake pipeline made after the start.
5. **Wait for the draws, or not.**
   - **Default:** wait, as today. In the black frame the wait is free, and a failure is seen in the call. The
     alternative (E) submits without waiting: the same bytes, and the wait saved (2 ms here, about 22 ms of queued
     uploads on your PC).
   - **Phone:** M1's draws part on warm starts. Revisit if it is 30 ms or more and the held frame shows.
   - **Test, if taken:** a bake without the wait, drawn from at once, equals the waited bake's picture to the byte.
6. **Build the disk cache (A) at all.**
   - **Default:** phase 2, built only if M1 shows a warm start's bake of 30 ms or more on the cool Xiaomi, or if you
     want a renderer update's first start to skip the bake's compile (question 8).
   - **Phone:** M1, then M4.
   - **Test:** phase 2's tests.
7. **A's path API.**
   - **Default:** `cache_path` in the call's struct; the renderer never picks a folder. You name
     `data_dir/lean_detail.bin` beside `pipelines.bin` where `PIPELINE_CACHE_ON` (Android) and the run keeps its
     progress (`progress.rs` 254-262). `BTBH_GPU_LEAN_DETAIL_CACHE` overrides it (a path, or "0"). The payload is
     stored raw, 4.2 MB. The alternatives:
     - a device option beside `pipeline_cache_path`, which would give the cache to implicit hosts too, and which none
       has asked for;
     - zlib, 1.4 MB, at the price of an inflate on every start.
   - **Phone:** M4.
   - **Test:** phase 2's items 1, 6 and 7.
8. **A's key: the device, and the renderer's version.**
   - **Default:**
     - The key includes the GPU and driver (Vulkan: SDL's name, driver, version and info; Apple: the name and the
       OS's build). Any device or driver change rebakes, including a backup restored onto another phone.
     - It also includes the renderer's version, so every renderer update rebakes once, at a start whose pipeline
       cache is cold anyway.
   - **The alternative:** leave the renderer's version out and rely on the shaders' hashes, SDL's version and a
     recipe version. That saves the bake's compile on the first start after each update (est. 0.1-0.25 s), but a
     missed recipe bump would draw an old bake until the shaders change.
   - **Phone:** M4's starts with `pipelines.bin` removed and `lean_detail.bin` kept.
   - **Test:** phase 2's item 2. If the renderer's version is left out, add a test that pins a hash of the recipe's
     constants to the recipe version, so a recipe change without a bump fails the build's tests.
9. **A on iOS.**
   - **Default:** the renderer supports A on Metal (the OS's build in the key), but you name no file on iOS, as with
     the pipeline cache. The OS's Metal pipeline cache already saves the compile, so A would save only the draws.
   - **Phone:** none on the Xiaomi; an iPhone run of M1 if you want the number.
   - **Test:** phase 2's tests on the Mac (`check.sh`).
10. **No shipped array (D).**
    - **Default:** not built. Each device bakes its own and, with A, keeps it.
    - **Phone:** M5 shows how far the Adreno's bake is from the desktop's, should D ever come back.
    - **Test:** none unless taken.
