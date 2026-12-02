# RFC 0025: A batch load: many models, their animation libraries and texture files in one call, read, parsed and decoded ahead on workers

- **Status:** Draft (2026-12-02), for after 0.27.0. Nothing built: Round 11 measured the idea with a test-only entry point
  (`btbh_gpu_window_models_load_batch_test` on `diag/start-bodies-round11`, `fcf50220`); 0.27.0 ships the per-call
  form (a model load's images decoded on the renderer's worker pool) that this builds on.
- **Requested by:** Be The Bullet Hell v2's Android start ("bodies", `BodyLibrary::load`: 169 renderer calls).
- **Affects:**
  - Be The Bullet Hell v2 adopts it (opt-in: one call in place of its loop).
  - Be The Bullet Hell (v1, Swift), CHIMERA and Tyrian3D change nothing.
  - Additive: no struct, call or enum changes; every model, library and texture it makes is the one the single calls
    would have made, to the byte.
  - No shader changes.
- **Issue:** none yet.
- **Number:** 0023 is held for the lean post (RFC 0022's "small RFC 0023") and 0024 for culling (0.28.0), so this is
  0025.
- **Sources:**
  - Round 11's report (`renderer-start-bodies-round11.md`): the bodies' breakdown, the per-call decode, the batch's
    measurement and its sketch.
  - 0.27.0's decode pool (`btbh_gpu_texture.c`, `btbh_gpu_model.c`; `btbh_gpu_internal.h`, "A model load's images
    decoded on worker threads").
  - v2: `v2-game/src/bodies.rs` (`BodyLibrary::load`), `cocoon.rs` (`load_cocoon`), read only.

## Need

v2's "bodies" step loads, one call after the other on its main thread: 122 models (the enemies' bases and LODs, the
kaiju's mecha, the cocoon), 45 animation libraries (each a model it has just loaded, parsed again) and 2 texture files
(the kaiju's skin, the cocoon's ORM). On its Xiaomi 12X (Snapdragon 870, Adreno 650):

| | bodies | |
| --- | ---: | --- |
| 0.26.1 | 790 ms | |
| Round 11's per-call decode, 2 threads | ~606 ms | 0.77x; 4 threads the same |
| the ORM pair's single decode | no measurable change | |

What is left after the per-call decode, on the phone: about 320 ms of decodes still on the calling thread (PNG ~220,
JPEG ~110, across the start's libraries), glTF parse ~84 ms, geometry unpacking ~118 ms, file reads ~45 ms, texture
work (creation, uploads, mips) ~45 ms.

**Why a call at a time stops there** (Round 11, desktop):
- The decodes cluster: 11 model calls and the 2 texture calls hold all 41. Each such call has 3-4 images and waits for
  its largest, so it gains at best 2-2.5x on its decodes, and 2 workers plus the calling thread already get that.
- A call has nothing to overlap its decodes with: its own parse is done before its images are known.
- The two texture calls are one image each.
- The 45 animation libraries read and parse 37 MiB of the same files again (27 ms on the desktop).

0.27.0 takes what a call at a time can: a persistent pool (no thread made and joined per call, which cost Round 11's
phone runs), a source read for several slots decoded once, NEON for the JPEGs on arm64. The rest needs the renderer to
see more than one model at a time.

## Proposal

```c
/* A model in a batch: as btbh_gpu_window_model_load_ex(window, path, import_flags, &report), and, with
   with_animations, btbh_gpu_animation_library_load(path, &animations_report) from the same parse. */
typedef struct BTBHGPUBatchModel {
    const char *path;
    uint32_t import_flags;                            /* as btbh_gpu_window_model_load_ex */
    uint8_t with_animations;                          /* also the file's animation library */
    uint8_t reserved[3];                              /* 0 */
    BTBHGPUModel *model;                              /* out: NULL when it failed (report says why) */
    BTBHGPUModelReport report;                        /* out */
    BTBHGPUAnimationLibrary *animations;              /* out: NULL without with_animations, or when it failed */
    BTBHGPUAnimationLibraryReport animations_report;  /* out */
} BTBHGPUBatchModel;

/* A texture file in a batch: as btbh_gpu_window_texture_load_ex with these arguments. */
typedef struct BTBHGPUBatchTexture {
    const char *path;
    uint8_t generate_mipmaps;
    uint8_t reserved[3];                              /* 0 */
    BTBHGPUTextureFilter filter;
    BTBHGPUTextureWrap wrap;
    BTBHGPUTextureColorSpace color_space;
    BTBHGPUTexture *texture;                          /* out: NULL when it failed */
    BTBHGPUTextureReport report;                      /* out */
} BTBHGPUBatchTexture;

typedef struct BTBHGPUBatchLoad {
    BTBHGPUBatchModel *models;
    uint32_t model_count;
    BTBHGPUBatchTexture *textures;                    /* made after the models, in order */
    uint32_t texture_count;
    /* What the workers may hold ahead of the calling thread: files read, glTF data parsed, images decoded, geometry
       unpacked, not yet made into the window's objects. 0: the renderer's default (64 MiB). */
    uint64_t lookahead_bytes;
    uint32_t reserved[4];                             /* 0 */
} BTBHGPUBatchLoad;

/* Loads every item of `load` with the results of the single calls made one after the other, models first, then
   textures, each in its order: the same objects, the same reports and messages, the same share cache afterwards.
   The renderer's decode workers (BTBH_GPU_DECODE_THREADS) read the files, parse the glTF, decode the images and unpack
   the geometry ahead of the calling thread, up to lookahead_bytes; the calling thread makes every texture, buffer,
   upload, mip chain and ORM composition, in the items' order (0.26.1's upload batch is untouched). An item that fails
   leaves the others alone. BTBH_GPU_OK when every item loaded; BTBH_GPU_DEVICE_FAILURE when one or more failed (each
   item's report says which); BTBH_GPU_INVALID_ARGUMENT, with nothing loaded, for a NULL window or load, a count
   without its array, a NULL path, or a reserved field not 0. Call it where the single calls would be called: on the
   thread that made the device for batched uploads. */
BTBHGPUResult btbh_gpu_window_load_batch(
    BTBHGPUWindow *window,
    BTBHGPUBatchLoad *load
);
/* Defined when btbh_gpu_window_load_batch and its structs exist. */
#define BTBH_GPU_HAS_BATCH_LOAD 1
```

## Minimal example (v2's bodies)

```c
BTBHGPUBatchModel models[MAX_BODIES];
uint32_t count = 0;
for (each enemy in manifest order) {
    models[count++] = (BTBHGPUBatchModel){ .path = enemy.glb, .import_flags = SHARE, .with_animations = 1 };
    if (enemy.has_lod1) models[count++] = (BTBHGPUBatchModel){ .path = enemy.lod1, .import_flags = SHARE };
    if (enemy.has_lod2) models[count++] = (BTBHGPUBatchModel){ .path = enemy.lod2, .import_flags = SHARE };
}
/* the kaiju's two, the cocoon with its animations */
BTBHGPUBatchTexture textures[2] = {
    { .path = skin_jpg, .generate_mipmaps = 1, .filter = TRILINEAR, .wrap = CLAMP, .color_space = SRGB },
    { .path = cocoon_orm_png, .generate_mipmaps = 1, .filter = TRILINEAR, .wrap = CLAMP, .color_space = LINEAR },
};
BTBHGPUBatchLoad load = { models, count, textures, 2, 0 };
btbh_gpu_window_load_batch(window, &load);
/* then v2 builds its Body, KaijuBody and cocoon records from models[i].model / .animations in the same order; a missing
   LOD is still a warning: models[i].model == NULL with its report. */
```

## Implementation

Built on 0.27.0's pool, in three steps, each measurable on its own:

1. **Decode across items** (Round 11's measurement): the calling thread parses each model (cgltf's parse, buffers,
   validation) and queues its images in one set for the whole batch as soon as it is parsed, simulating the share
   cache across the items (the pending list carries over); the workers decode across models while the calling thread
   parses the next ones; then each model is made in order, taking its images from the set. The texture items' files
   are queued at the start. A model's embedded jobs are let go (cancelled or waited for) before its cgltf data is
   freed. Desktop: **0.51-0.53x** of the single calls (351 -> 180-188 ms), the calling thread waiting 0 ms.
2. **Animation libraries from the model's parse:** `with_animations` decodes the library from the same `cgltf_data`
   before it is freed, instead of reading and parsing the file again (v2: 37 MiB and 27 ms on the desktop). Its
   result must be the single call's: the same clips, the same samples (btbh_gpu_animation_sampler_test's comparison).
3. **Reads, parses and geometry on the workers:** the workers read and parse the glTF files ahead too, and unpack each
   primitive's vertices and indices into CPU buffers; the calling thread keeps the arena uploads, the textures'
   creation, uploads and mips (the device thread's work, ~35 ms of v2's ~345 on the desktop). The look-ahead bound
   counts the files and parsed data held, the decoded pixels and the unpacked geometry; a worker that would pass it
   waits for the calling thread.

**Desktop (Round 11, the bodies' 169 calls, ~345 ms; step 1 measured, the rest estimated):**

| what | ms | vs now |
| --- | ---: | ---: |
| decode across models, the parse ahead (step 1) | 180-188 (measured) | 0.51-0.53x |
| + the animation libraries from the same parse (step 2) | ~160 | ~0.46x |
| + the 2 texture files' decodes in the batch | ~145 | ~0.42x |
| + reads, parses and geometry unpacking on the workers (step 3) | ~60-90 | ~0.2-0.25x |

**Phone (an estimate):** with 0.27.0 the bodies should be at or under Round 11's ~606 ms (the pool makes no threads per
call; NEON about halves the JPEGs' ~110 ms). Step 1 hides the remaining decodes behind the calling thread's own work
(~0.7-1.0 s of the phone's start's CPU at the anchor's ratio): bodies ~400-500 ms; with steps 2 and 3, ~250-350 ms. The
phone's `BTBH_GPU_LOAD_TIMES` lines (0.27.0's `BTBH_GPU_LOG_LOADS=1`) after 0.27.0 are the base to measure it against.

**Costs:** up to `lookahead_bytes` held (all of v2's bodies' glbs are 61.5 MB; the default bound holds about a
quarter); the workers busy during the load (2 by default: on the phone the big cores are shared with v2's main thread,
Android's RenderThread and SurfaceFlinger); the geometry step needs the unpacking split from the upload.

## Compatibility

- Minor, additive, opt-in: hosts that don't call it see nothing. `BTBH_GPU_HAS_BATCH_LOAD` for hosts built against
  several renderers.
- v2: `BodyLibrary::load` collects the enemies' paths (base, lod1, lod2), the kaiju's and the cocoon's (it knows them
  from the manifests before the loop), makes one call, then builds its records from the results in the same order.
  Its errors stay per item.
- Be The Bullet Hell (Swift), CHIMERA, Tyrian3D: nothing.

## Platforms and testing

- A smoke like 0.27.0's `btbh_gpu_decode_pool_smoke`: a batch of its fixtures' models (shared images across items,
  ORMs of one image, embedded images, failures between successes) against the same single calls: every slot's texture
  read back, every report and message, the share cache afterwards, the animation libraries' samples; the look-ahead
  bound at 1 byte; two batches at once on two devices.
- v2's bodies (`bodies_calls.txt`): the texels compared with the single calls', and the bench (desktop), then the
  phone's start through v2.
- Windows/Vulkan here; `check.sh` on the Mac (Metal, arm64: the NEON path); the phone through v2.

## Alternatives

- **A call at a time (0.27.0):** shipped; it stops at ~0.7x of the decodes on the desktop and 0.77x of the bodies on
  the phone, for the reasons above.
- **The host loads on its own thread:** uploads made off the device's thread aren't batched (0.26.1: a command buffer
  each, 5.6 ms on the Adreno), and SDL submits a command buffer only on the thread that acquired it; the renderer's
  window lists aren't locked either. A host thread would bring back what 0.26.1 removed.
- **An asynchronous API** (start the batch, poll or get a callback per item, present frames meanwhile): more for a host
  to get right (lifetimes, frames drawing half a library), and v2's start shows a loading screen that doesn't need it;
  a later phase if a host wants progress during the batch (a progress callback on the calling thread would do for a
  bar).

## Open questions

1. Textures in the same call (as above) or a call of their own? v2 has 2 texture files in its bodies, and more in its
   UI library (3 direct texture calls, ~86 ms of decodes on the phone).
2. `with_animations` per model, or a separate list of libraries matched by path?
3. The default look-ahead: 64 MiB (0.27.0's decoded-ahead bound) or a share of the device's memory?
4. Should a failed item stop the batch (a host's choice, a flag) or never (as proposed)?
5. A progress callback (on the calling thread, after each item) for a loading bar?
