# RFC 0025: A model prepared on any thread (phase 1); a batch load: many models, their animation libraries and texture files in one call, decoded ahead on workers (phase 2)

- **Status:** Draft (2026-12-02). **Phase 1**, one model on two threads (`btbh_gpu_model_prepare`,
  `btbh_gpu_window_model_create_prepared`), designed 2026-12-07 for 0.37.0 after v2's n131 request and built the same
  day on `feature/0.37.0-model-prepare` (phase 1's "As built").
  **Phase 2**, the batch, comes after v2's start run (the phone's `BTBH_GPU_LOAD_TIMES` lines after 0.27.0: "Phone"
  under phase 2's Implementation) and builds on phase 1. Nothing of phase 2 is built: Round 11 measured the idea with a
  test-only entry point (`btbh_gpu_window_models_load_batch_test` on `diag/start-bodies-round11`, `fcf50220`); 0.27.0
  ships the per-call form (a model load's images decoded on the renderer's worker pool) that both phases build on.
- **Requested by:** Be The Bullet Hell v2. Phase 1: its kaiju picker (n131-kaiju-load, 2026-12-07, "a model's geometry
  loaded off the device thread"). Phase 2: its Android start ("bodies", `BodyLibrary::load`: 169 renderer calls).
- **Affects:**
  - Phase 1: v2 adopts it (opt-in: its kaiju staging's one geometry call). The Swift layer gets a wrapper. Be The Bullet
    Hell (v1), CHIMERA and Tyrian3D change nothing; any host may use it.
  - Phase 2: v2 adopts it (opt-in: one call in place of its loop). The others change nothing.
  - Additive: no struct, call or enum changes; every model, library and texture either phase makes is the one the
    single calls would have made, to the byte. `btbh_gpu_window_model_load_ex` keeps its results to the byte: phase 1
    shares its steps with it and changes none of its calls or their order.
  - No shader changes.
- **Issue:** none yet.
- **Number:** 0023 is held for the lean post (RFC 0022's "small RFC 0023") and 0024 for culling (0.28.0), so this is
  0025.
- **Sources:**
  - Round 11's report (`renderer-start-bodies-round11.md`): the bodies' breakdown, the per-call decode, the batch's
    measurement and its sketch.
  - 0.27.0's decode pool and load log (`btbh_gpu_texture.c`, `btbh_gpu_model.c`; `btbh_gpu_internal.h`, "A model load's
    images decoded on worker threads" and "The load log"); 0.26.1's upload batch (`btbh_gpu_internal.h`, the public
    header's "Uploads batched").
  - The model load: `btbh_gpu_model.c`'s `btbh_gpu_window_model_load_ex` and what it calls (as of `a12d287d7`).
  - v2, read only: `v2-game/src/bodies.rs` (`BodyLibrary::load`), `cocoon.rs` (`load_cocoon`); for phase 1 its request
    (`n131-kaiju-load/renderer-request.txt`), `v2-render/src/kaiju_stream.rs` (`prepare`, `Staging`, `Worker`) and
    `bodies.rs` (`KaijuSet`).

## Phases

1. **One model on two threads (0.37.0).** The model load cut in two: what needs no window (the file read, the glTF
   parse, the geometry unpacked into the renderer's layout, the material factors, the images decoded) on any thread,
   into a prepared model of CPU memory only; then, on the device thread, the textures made and the geometry uploaded,
   with `btbh_gpu_window_model_load_ex`'s calls in its order. This is phase 2's step 3 ("the unpacking split from the
   upload") for one model, asked for on its own.
2. **The batch (later).** The rest of this RFC as drafted on 2026-12-02, gated on v2's start run. Its step 3 becomes
   phase 1's prepare run on the decode workers, ahead of the calling thread's creates.

## Phase 1: one model on two threads (0.37.0)

### Need

v2's kaiju picker loads a place's model the first time it is focused. Until v2's n131 that was one
`btbh_gpu_window_model_load_ex` and one `btbh_gpu_animation_library_load` on the main thread: on the Xiaomi 12X
(Adreno 650) every press stalled one frame for 112-216 ms (the Mac's measurement: hitch median 27.6 ms, p99 121 ms);
on v2's desktop 22-82 ms.

n131 moved everything but the geometry off the frame, with 0.34.0's calls and results identical to the byte (v2's
`kaiju_load --check`: 0 pixels differ over all twelve models): a worker reads the GLB, decodes its maps with the
renderer's own stb_image, composes the ORM as `btbh_gpu_model_compose_orm_rgba8` does and reads the clips; the main
thread makes one texture a frame. What stays on the main thread is `btbh_gpu_window_model_load_ex(...,
IGNORE_MATERIAL_TEXTURES)`, one call v2 can't split. Desktop (RTX 3070 Ti, release, `BTBH_GPU_LOAD_TIMES` and v2's
timers), 5.1-17.8 ms a model:

| model | call | read | parse | unpack | upload | other |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| beast01 (81k vertices, 18.5 MB file) | 18.7 ms | 4.5 | 3.3 | 8.8 | 0.8 (8.9 MB) | 1.3 |
| bear (21k vertices, 5.4 MB file) | 7.7 ms | 1.8 | 1.0 | 3.6 | 0.8 | 0.5 |

About 90 % of it touches no GPU object. v2's picker walk (33 presses through the twelve places, frame median 2.9 ms):
every press's worst frame 28-82 ms before n131, 4.0-20 ms after (p99 38 -> 6.7 ms); the frames still over twice the
median are this call. On the Adreno 650 (about 3x the desktop's CPU times on these loads) it is an estimated 15-55 ms
against the phone's 27.6 ms median frame; split, the main thread keeps about the upload.

**Not the alternative rejected below.** "The host loads on its own thread" (phase 2's Alternatives) is rejected for
GPU work off the device thread: uploads made there aren't batched (0.26.1), SDL submits a command buffer only on the
thread that acquired it, and the window's lists aren't locked. Phase 1 keeps every GPU object, every upload and every
window list on the device thread; the other thread makes CPU memory only.

### Proposal

```c
/* A model read, parsed and unpacked on any thread, to be made a window's on the device thread by
   btbh_gpu_window_model_create_prepared (since 0.37.0, RFC 0025 phase 1). Opaque. It holds CPU memory only: no window,
   device, texture or GPU buffer, and no reference to one. */
typedef struct BTBHGPUModelPrepared BTBHGPUModelPrepared;

/* What btbh_gpu_window_model_load_ex(window, path, import_flags, report) does that needs no window, with its code: the
   file read; the glTF parsed, its buffers loaded and validated; each triangle primitive a node instantiates unpacked
   into the renderer's vertex layout (an unskinned node's transform baked, the triangles reversed, flat normals where
   it has no NORMAL, joints and weights packed, its joint bounds), the model's bounds; the materials' factors; and,
   unless import_flags has BTBH_GPU_MODEL_IMPORT_IGNORE_MATERIAL_TEXTURES, every material image read and decoded to
   RGBA8 (on the renderer's decode workers and this thread, as a load's: BTBH_GPU_DECODE_THREADS) and each ORM
   composed, kept for the textures create will make. The file and cgltf's data are freed before it returns.
   NULL when it fails, with report saying why: BTBH_GPU_INVALID_ARGUMENT for a NULL path; BTBH_GPU_DEVICE_FAILURE with
   load_ex's message for a file it can't read or parse, a model without instantiated triangle meshes, a primitive it
   can't unpack, no memory. On success report holds what load_ex's would (BTBH_GPU_OK, the bounds, the mesh and
   material counts). glTF and GLB only: where cgltf can't parse a file, load_ex in a build with Assimp tries Assimp;
   this refuses it ("Could not parse glTF model"). A material texture that would fail isn't reported here: create
   reports it at its slot's turn, as load_ex does, unless the window's share cache gives that slot. NULL report: NULL,
   nothing done.
   Threads: any thread, several at once. It touches no window, device, texture, upload or window list, and needs no
   window or device to exist. */
BTBHGPUModelPrepared *btbh_gpu_model_prepare(
    const char *path,
    uint32_t import_flags,
    BTBHGPUModelReport *report
);
/* The same from the file's bytes, already in memory: read during the call only, never kept or written. `path` names
   the model and isn't read: its folder resolves external buffers and images, and it names the model in the cost and
   load logs. BTBH_GPU_INVALID_ARGUMENT also for NULL bytes or a byte_count of 0. */
BTBHGPUModelPrepared *btbh_gpu_model_prepare_memory(
    const void *bytes,
    size_t byte_count,
    const char *path,
    uint32_t import_flags,
    BTBHGPUModelReport *report
);
/* Makes the prepared model the window's: its material textures made (the window's share cache asked first, with
   BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES), its primitives uploaded into the window's geometry arenas, with
   load_ex's calls in load_ex's order (into 0.26.1's upload batch on the device's thread). The model, its fields, its
   buffers' bytes, its materials and textures, the report and the window's share cache are what
   btbh_gpu_window_model_load_ex(window, path, import_flags, report) would have made at this point of the window's life.
   On success the prepared model's contents move into the model and it is spent: destroy still frees it, and a second
   create refuses it. On failure it is left as it was: create it again, on this window or another, or destroy it.
   NULL when it fails, with report saying why: BTBH_GPU_INVALID_ARGUMENT, with nothing made, for a NULL window or
   prepared, a window not claimed, a device NULL or shut down, a spent prepared model ("already created");
   BTBH_GPU_DEVICE_FAILURE with load_ex's message for a texture slot or an upload that fails (what it made is released,
   as a failed load_ex releases it). NULL report: NULL, nothing done.
   Threads: where btbh_gpu_window_model_load_ex is called, the thread that made the device for batched uploads
   (elsewhere every upload submits a command buffer of its own, as load_ex's). One call at a time on a prepared model:
   the host hands it from the preparing thread over (its own queue or channel orders the two). */
BTBHGPUModel *btbh_gpu_window_model_create_prepared(
    BTBHGPUWindow *window,
    BTBHGPUModelPrepared *prepared,
    BTBHGPUModelReport *report
);
/* Frees a prepared model, spent or not, and what it holds (NULL: nothing). Any thread, once no call is using it. */
void btbh_gpu_model_prepared_destroy(BTBHGPUModelPrepared *prepared);
/* Defined when btbh_gpu_model_prepare, btbh_gpu_model_prepare_memory, btbh_gpu_window_model_create_prepared and
   btbh_gpu_model_prepared_destroy exist (since 0.37.0). */
#define BTBH_GPU_HAS_MODEL_PREPARE 1
```

### Minimal example (v2's kaiju staging)

```c
/* The kaiju's worker (kaiju_stream.rs Worker), beside its maps and clips: */
BTBHGPUModelReport report;
BTBHGPUModelPrepared *prepared = btbh_gpu_model_prepare_memory(glb_bytes, glb_size, path,
    BTBH_GPU_MODEL_IMPORT_IGNORE_MATERIAL_TEXTURES, &report);    /* or btbh_gpu_model_prepare(path, ...) */
/* NULL: report.message, as the load's error today; else sent to the main thread in its Prepared. */

/* The main thread, Staging::step's first step, in place of Gpu::load_model_without_textures: */
BTBHGPUModel *model = btbh_gpu_window_model_create_prepared(window, prepared, &report);
btbh_gpu_model_prepared_destroy(prepared);                      /* spent or not */
/* Then its maps a frame at a time and attach_model_maps, as now. A job given up: destroy, on either thread. */
```

### What a prepared model holds

- The model as `load_ex` would fill it, without its GPU half: the debug name (from `path`), the import flags, the
  material count and the materials' factors (texture pointers NULL), the primitive count, the bounds; each primitive's
  material slot, skin index, vertex and index counts, its positions, indices and joint bounds (the arrays the model
  will keep), and its drawn vertices in the renderer's layout (96 bytes each), which create uploads and frees.
- Unless textures are ignored, each material texture slot in load order (per material: the albedo when it has PBR
  metallic-roughness, the ORM, the normal, the emission) with its outcome: no texture; a refusal to report at its turn
  (load_ex's message, and SDL's error to set again); or its RGBA8 pixels with their share key or keys and the slot's
  format. Each distinct image source is decoded once and its pixels held once for every slot that reads it (as a
  load's decode set serves several slots); an ORM is held composed (the composition, `CONVERT` in the load log, runs on
  the preparing thread), once for every slot with the same pair.
- Not the file, not cgltf's data (freed before prepare returns), not the encoded images.

### Ownership

- The host always destroys a prepared model (`btbh_gpu_model_prepared_destroy`, any thread), created or not. Create
  never frees it.
- A successful create moves the positions, indices and joint bounds into the model (no copy on the device thread),
  frees the drawn vertices and the pixels once uploaded, and leaves the prepared model spent: a second create of it is
  refused (`BTBH_GPU_INVALID_ARGUMENT`, "already created"), and destroy frees what is left.
- A failed create (a refusal, a texture slot, an upload) moves nothing: while it works it borrows the prepared model's
  arrays, and what it made on the window is released as a failed `load_ex` releases it. The prepared model can be
  created again (after a window is claimed, on another window) or destroyed.
- One prepared model makes at most one model. A host that wants the file on two windows prepares it twice (the work is
  off the device thread).

### Windows and devices

- A prepared model is tied to no window and no device. It can be created on any claimed window of any live device,
  where `load_ex` could load the file, and it may outlive every window and device (its memory is the host's until
  destroy).
- With `BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES` the creating window's share cache is asked, at the create.
- Created on a window whose device is shut down: refused, as `load_ex`.

### Threads (the header's rules)

- `btbh_gpu_model_prepare` and `_prepare_memory`: any thread, several at once (each makes its own prepared model). They
  touch no window, device, texture, upload or window list. They read files through SDL (`SDL_IOFromFile`, as every
  load) and, with textures, use the renderer's decode workers, which are shared and locked.
- The decode workers: a prepare with images starts them as a load does (unless `BTBH_GPU_DECODE_THREADS` is 0) and
  they stop at the last device's shutdown, as now; a prepare running through that shutdown decodes its remaining
  images on its own thread, and one made when no device exists starts them until a device shuts down. (As built after
  review 1: one with no live device when it starts decodes its images on its own thread and starts none, and a device
  made while it runs isn't used by it; so no worker outlives the devices or a host's `SDL_Quit`.)
- SDL's per-thread state (as built after the reviews): a failed prepare sets an SDL error (a read that fails, a
  flat-normal refusal), which makes SDL's thread-local block on that thread; a thread SDL didn't make calls
  `SDL_CleanupTLS()` before it exits. With no `SDL_Init` in effect (before the first device, or after `SDL_Quit`,
  which takes that storage down), the host calls `SDL_Init(0)` on the main thread before prepares on several threads:
  SDL sets up its thread-local storage at its first use without a lock, and two failing at once before that can lose
  one thread's error.
- `btbh_gpu_window_model_create_prepared`: where `load_ex` is called. One call at a time on a prepared model; the host
  orders prepare, create and destroy by its own hand-over.
- `btbh_gpu_model_prepared_destroy`: any thread, once no call is using the prepared model.
- On Android a relative path goes through SDL's internal-storage path and asset manager, which SDL makes at its first
  use without a lock (`SDL_iostream.c`, `SDL_android.c`): give prepare an absolute path (`fopen`, as v2's `std::fs`
  paths are), or let the process's first relative read happen on one thread first. (0.27.0's decode workers already
  open image files off the device thread the same way.)
- The load log (`BTBH_GPU_LOG_LOADS`): a prepare is a timed call of its own on its thread (the scope is thread-local),
  its sums kept apart from the device thread's (Implementation).

### Identity with `btbh_gpu_window_model_load_ex`

A create at some point of a window's life gives what `load_ex` of the same file with the same flags would have given
there:

- **The model, to the byte:** every field (primitive and material counts, bounds, debug name); each primitive's
  material slot, skin index, vertex and index counts, positions, indices and joint bounds; the vertex and index bytes
  in the window's arenas, at the offsets the arenas give at that point; the materials' factors and textures (the same
  pixels, formats, mips, filter and wrap, and the same sharing); the report's fields.
- **The upload batch:** the same uploads in the same order (each slot's texture with its mips in slot order, then each
  primitive's vertex range and index range), so the same copies, counts and flushes from the same batch state.
- **The share cache** afterwards, with its counts.

What differs, by design:

1. The device thread's time (the point of it). The CPU work is `load_ex`'s, plus, with textures and
   `SHARE_EXTERNAL_TEXTURES`, the decodes of images the window's cache would have given (prepare can't see the
   window): the same textures, more work off the device thread.
2. A failure that needs no window (the read, the parse, the counts, the geometry, no memory) is prepare's, with
   `load_ex`'s message; create never meets it.
3. A model whose geometry fails and one of whose texture slots would fail too reports the geometry's message: prepare
   meets it first, where `load_ex` makes the textures first and reports the first failing slot. Never with
   `IGNORE_MATERIAL_TEXTURES`.
4. A geometry failure that sets no SDL error (an index out of range, a short accessor) reports `SDL_GetError()` of the
   calling thread, as `load_ex` does, so the preparing thread's last error, not the device thread's. (As built after
   the delta review: not a difference. `load_ex`, prepare and create clear SDL's error when they start, so such a
   failure reports none in all three.)
5. When `load_ex` fails on a CPU step after some primitives were uploaded, their ranges stay as holes in the window's
   arenas (released, never reused); prepare uploads nothing, so a later model's offsets can differ after such a
   failure (its bytes and its draws don't).
6. No Assimp fallback (Decisions).
7. Create's refusals before any work write `BTBH_GPU_INVALID_ARGUMENT` and a message where `load_ex` returns NULL and
   leaves the report untouched.
8. With textures a prepared model holds every decoded image of the model at once (Cost); `load_ex` holds at most
   0.26.1's peak plus the decode bound.

**Floating point.** The unpack's float maths runs on the preparing thread with the same code and build, so the same
bytes, given that thread's floating-point environment is the device thread's (MXCSR on x86 and FPCR on arm64 are per
thread). A new thread starts with its creator's on macOS, iOS, Linux and Android (C11 7.6 and pthreads), and with the
default, round to nearest without flush to zero, on Windows. A host that sets flush-to-zero or another rounding mode on
one of the two may see a value in the denormal range differ in its last bits. The smoke prepares on a new thread and
compares.

### Implementation

1. **Shared steps.** `load_ex` keeps its calls in its order; the steps it shares with phase 1 become functions both
   paths call:
   - The geometry: `btbh_gpu_model_decode_vertices` and `btbh_gpu_model_decode_indices` split at their upload into an
     unpack (the drawn vertices, positions, joint bounds and bounds; the reversed indices) and an upload (the arena
     range). `load_ex` calls the unpack and the upload of each primitive in turn, as now; prepare runs every unpack into
     the prepared model; create runs the uploads in the same order.
   - The materials: the factors' half of `btbh_gpu_model_load_gltf_materials` a function of its own; the textures'
     half one walk of the slots in load order, finding each slot's source with the same code (the resolved path, the
     share keys, the refusals before the cache is asked), its pixels from the decode set (`load_ex`) or from the
     prepared slot (create), its texture made with the same call (`btbh_gpu_window_texture_load_decoded`'s and
     `_create_rgba8_mipmapped`'s), its share made or taken the same way. (As built: the source and the texture calls
     are shared, but the walk and the share logic around each slot are written twice, As built below.)
   - The parse: `btbh_gpu_model_parse` from a file; from memory `cgltf_parse` with the same options, then the same
     buffers' load (resolved against `path`) and validation. cgltf points a GLB's binary chunk into the caller's bytes
     without copying them, and everything that reads them (the unpack, the embedded images' decodes) is done before
     prepare returns.
2. **Prepare.** The parse, then the counts (`load_ex`'s checks and messages). With textures: every image source queued
   on a decode set made on the preparing thread (`btbh_gpu_model_decode_queue`'s walk without a window: nothing
   skipped for the share cache, one job a distinct source), then every primitive unpacked while the workers decode,
   then each slot in load order: its sources taken once, their pixels kept (a new decode-set call that hands a done
   job's pixels to its caller and takes them off the set's held bytes), the ORMs composed, the outcome recorded, SDL's
   error copied where a read failed on this thread. The set is destroyed (its embedded jobs point into cgltf's
   buffers), then `cgltf_free`. So every decode is done when prepare returns: create never waits for a worker.
3. **Create.** The checks; the model allocated with arrays of its own and linked at the head of the window's models,
   as `load_ex` links it; each slot in load order: the share cache asked (a hit takes the shared texture and counts),
   else the recorded refusal (its message; a captured SDL error set again) or the texture made from the held pixels
   and handed to the cache where `load_ex` would; then each primitive's vertex range and index range uploaded from the
   borrowed arrays. On success the positions, indices and joint bounds move into the model, the drawn vertices and
   pixels are freed, the prepared model is spent, and the report is filled as `load_ex` fills it. On failure the model
   is destroyed as `load_ex` destroys it (its borrowed pointers not yet set), and the prepared model is untouched.
4. **The load log.** A prepare is a timed call of a new kind (`model_prepare`) on its thread: its reads, parse, decodes,
   compositions and unpack. Its sums go into a line of their own in the frame's report ("prepared off the device
   thread"), not into the device thread's totals, whose lines keep their words (v2's scripts read them). A create is a
   timed call (`model_create`, counted with the models): texture creation, uploads, mips, the geometry's upload and the
   share cache's hits and misses. (As built: the decoded sources' list is one for every call, so the device thread's
   "decoded sources so far" counts the prepares' decodes too; at level 2 a create's line says `call=model_create` and a
   prepare's `call=model_prepare`.)
5. **Swift.** `GPUModelPrepared`, a final class (`@unchecked Sendable`: one thread at a time), made by
   `init(path:flags:)` or `init(bytes:path:flags:)` (throwing with the report's message) and destroyed in `deinit`;
   `GPUWindowProbe.createModel(_:)` returning `loadModel`'s `GPUModelProbeResource` (its code after the C call shared),
   with `GPUPlatform`'s pass-through.

### What the preparing thread touches (the audit, at `a12d287d7`)

| What | Where | From any thread |
| --- | --- | --- |
| cgltf's parse, buffers, validation, accessors, `cgltf_free` | `btbh_gpu_model.c` (cgltf 1.14) | Yes: no mutable statics (only `static const` GLB magic numbers); options per call; its file reads are `btbh_gpu_model_file_read` |
| File reads | `btbh_gpu_model_file_read_inline`, `btbh_gpu_read_file_inline`, the workers' head and rest | Yes: an `SDL_IOStream` a read. Android: relative paths, above |
| Statics of `btbh_gpu_model.c` | `btbh_gpu_model_image_read_marker` (its address only), `identity_transform` (const), the animation serial (not on this path) | Yes |
| Environment | `BTBH_GPU_LOG_LOADS`, `BTBH_GPU_DECODE_THREADS`: each read once through an atomic compare-and-swap; `SDL_getenv` reads SDL's cached environment ("safe to call from any thread"); a bad `BTBH_GPU_DECODE_THREADS` logs its one line once (`SDL_Log`) | Yes |
| Errors | `SDL_SetError` / `SDL_GetError`: per thread in SDL 3 (the flat normals' refusals, the read errors) | Yes, per thread: prepare copies a read error for create to set again; a geometry message is the preparing thread's (Identity 4) |
| The report | the caller's struct; `snprintf` into its message | Yes |
| The load log | the scope thread-local; the sums and the decoded sources' list under a spinlock; a level-2 line one `fprintf` | Yes; prepare's sums kept apart (Implementation 4) |
| The decode pool (images not ignored) | a set is its caller's own; the queue, the jobs' states, the held bytes and the stats under the pool's mutex; the threads started and stopped under its life mutex; a caller runs its own jobs no worker has started, so it never waits for another load's work | Yes, several at once: 0.27.0's design ("loads on several threads or devices share it"). The kept pixels leave the set's bound |
| stb_image 2.30 | the failure reason thread-local (`STBI_THREAD_LOCAL`); the flip, unpremultiply and iPhone flags read only (never set); the zlib tables const | Yes, with one caveat from before: `invalid_chunk`, a static written with a PNG's unknown critical chunk's name (a decode that fails anyway), so two such failing decodes at once race on four bytes of a message. 0.27.0's workers and concurrent loads have it too; left as is |
| Flat normals (0.30.0) | `btbh_gpu_model_set_flat_normals` and its helpers: pure CPU over the unpacked arrays, `SDL_SetError` for its refusals | Yes |
| Skins | the skin index (a pointer's offset), `btbh_gpu_model_pack_gltf_bone_weights` (pure), `btbh_gpu_model_store_joint_bounds` (`malloc`) | Yes |
| Animations | not on this path (v2 reads its clips itself; `btbh_gpu_animation_library_load` is any-thread already, its serial under a spinlock) | Not touched |
| The arenas, the staging pool, the upload batch, the share cache, texture creation, the window's lists | create only | Not touched by prepare |
| Assimp's fallback | `aiImportFile` keeps its error in a process-wide string without a lock (`gLastErrorString`, `Assimp.cpp`) | No: prepare doesn't fall back |
| Floating point | the thread's environment | The same bytes when the two threads' environments match (Identity) |

### Decisions

1. **The names are v2's:** `BTBHGPUModelPrepared`, `btbh_gpu_model_prepare`, `btbh_gpu_window_model_create_prepared`,
   `btbh_gpu_model_prepared_destroy`; they follow the header's (`btbh_gpu_window_*` makes a window's object,
   `btbh_gpu_model_*` needs no window, `_destroy` frees). Plus `btbh_gpu_model_prepare_memory` (decision 6) and
   `BTBH_GPU_HAS_MODEL_PREPARE` (the generic family, as `BTBH_GPU_HAS_BATCH_LOAD`).
2. **A prepared model holds the decoded images** when textures aren't ignored, so the call serves CHIMERA, the Swift
   layer and any host, not only v2's `IGNORE_MATERIAL_TEXTURES`. They are decoded on the decode pool from the preparing
   thread (safe from several threads at once, the audit), overlapping the unpack, and the ORMs are composed there.
3. **The host always destroys; a create spends it on success and leaves it on failure;** a second create is refused.
   One rule for every outcome, no copy on the device thread, and a misuse is refused instead of freeing twice.
4. **Any claimed window of any live device;** nothing ties a prepared model to either.
5. **Texture failures wait for create:** whether a slot reads its file at all is the window's share cache's to say, at
   the create, so prepare records each slot's outcome and create reports it at its turn, as `load_ex`.
6. **A load from memory: yes,** since it is nearly free: one parse entry (`cgltf_parse` for `cgltf_parse_file`), the
   rest the same code, and the same tests run every model through both. v2's worker already holds the GLB's bytes
   (it reads them for its maps), so it skips a second read of the file (beast01: 18.5 MB, 4.5 ms on the desktop's
   worker).
7. **No budgeted step now:** v2 asked for it as "welcome, not needed". With `IGNORE_MATERIAL_TEXTURES` create is about
   the upload (0.8 ms on the desktop, about 2.5 ms on the Adreno by v2's 3x) against a 27.6 ms median frame, and v2
   already makes its textures one a frame itself. A step would leave a half-made model across frames (textures made,
   primitives not), with new rules for the window's destroy, a device's shutdown and shares made by it meanwhile. The
   prepared model's slot records let a later `btbh_gpu_window_model_create_prepared_step` come without changing these
   calls: when a host's create measures over its frame (textured models on a phone: bear's textures about 5.6 ms of
   create on the desktop).
8. **glTF and GLB only:** Assimp's C API keeps its last error in a global without a lock, and its fallback was never
   made for threads. A file cgltf can't parse is refused, with the message of a build without Assimp.
9. **`load_ex` stays its own sequence,** not prepare plus create: it overlaps its decodes with its texture creation,
   skips the images its window's cache will give, and holds at most its bound of decoded pixels. The two share the
   steps instead (Implementation 1).
10. **Refusals say why:** prepare's and create's argument refusals write `BTBH_GPU_INVALID_ARGUMENT` and a message.
11. **No animation library from the same parse in phase 1:** v2 reads its clips on its worker already (off the main
    thread); phase 2's `with_animations` keeps that for the batch.
12. **The load log keeps prepares apart** from the device thread's totals (Implementation 4).

### Cost

- **The device thread** (v2's desktop numbers): beast01's create about the upload, 0.8 ms plus the model's allocation
  and links, against 18.7 ms; bear's about 0.9 ms against 7.7 ms. On the phone (v2's 3x) about 2.5-3 ms where the call
  was 15-55 ms. The preparing thread takes the rest (read, parse, unpack, cgltf's free: beast01 about 18 ms). Measured
  in the build (Platforms and testing).
- **With textures** (CHIMERA, the Swift layer): create makes the textures (creation, upload recording, mips) and
  uploads the geometry; of bear's full load (33 ms on the desktop) that leaves about 6-7 ms (textures 1.1 + 4.3 + 0.2,
  geometry 0.6), the reads, parse, decodes (38 ms on the workers, 4.1 on the calling thread), conversions and unpack
  going to the preparing thread.
- **Memory:** until create, a prepared model holds its drawn vertices (96 bytes each), positions (12), indices (4) and
  joint bounds (beast01: about 10 MB); with textures also every decoded image of the model at once (w x h x 4: 16 MiB
  for a 2048 x 2048 map) and its ORMs composed. The file and cgltf's data are freed in prepare.

### Platforms and testing

- **A smoke** (`btbh_gpu_model_prepare_smoke`): the test fixtures through both paths, each prepared on a new SDL thread
  (from the file and from memory) and created on the device thread, against `load_ex` of the same file on a fresh
  window in the same order: static (`material-factor-triangle`, `instanced-transformed-default-material`), skinned
  (`skinned-quad`, `skinned-two-part`, `root-after-children-skin`), flat normals (`flat-cube`, `-unindexed`,
  `-mirrored`, `-skinned`, `-uv`, `-uv-nodes`, `flat-transformed`), sparse (`sparse-attributes-and-indices`), mirrored
  winding, an external and an embedded texture, the shared-texture material with and without sharing, an ORM of one
  image; with and without `IGNORE_MATERIAL_TEXTURES`. Compared: every model field, each primitive's fields and arrays,
  the arena ranges' bytes read back, the materials (factors; each texture's size, format and texels read back, which
  slots share), the reports, the share cache after, and the upload counts.
- **Refusals:** NULL arguments; a spent prepared model; a window not claimed and a device shut down (the prepared model
  left, then created on a good window); a file that won't parse, one without meshes, broken indices, the flat normals'
  corner limit (prepare); a corrupt embedded texture (create, at its slot); a slot's image gone that the share cache
  still holds (`load_ex` and create both succeed through the cache).
- **Threads:** two threads preparing textured models at once (`BTBH_GPU_DECODE_THREADS` 0 and 2); a prepare across a
  device's shutdown (the pool stopping); a prepare with no device; the device thread's decode wait 0 (the load log).
- **Identity:** no shader changes, so the 465 shader outputs are unchanged and the scene captures 0 px against the base
  (`load_ex` refactored, not changed); `load_ex`'s own smokes as before.
- **Timing:** prepare against create on the desktop (the fixtures, and v2's kaiju models if v2's files are read for
  it).
- Windows/Vulkan here; `check.sh` on the Mac (Metal, arm64); the phone through v2.

### Open questions

1. v2: `btbh_gpu_model_prepare_memory` from its worker's bytes (one read fewer) or `btbh_gpu_model_prepare` from the
   path?
2. v2: keep `IGNORE_MATERIAL_TEXTURES` and its own texture staging (a texture a frame), or let create make them in one
   call (Cost: bear about 6-7 ms on the desktop)?
3. The load log's new line for prepares: do v2's scripts accept a line they don't know?
4. Should a host be able to tell prepare which images its window's cache holds, so it doesn't decode them? Not now.

### As built (0.37.0, `feature/0.37.0-model-prepare`)

Built as proposed: the four calls, the opaque type, `BTBH_GPU_HAS_MODEL_PREPARE` and the Swift layer's
`GPUModelPrepared` with `createModel(_:)`. The header lists the six differences from `load_ex` (Identity's 2, 3 and
5-8; 4 is gone since the delta review, below; the device thread's time aside); the coordinator accepted the two
failure cases (3 and 5 above) as stated. Where the build differs from the text above, or settles what it left open:

- **The decode set:** `btbh_gpu_decode_set_keep` hands a done job's pixels to the preparing thread and takes them off
  the set's held bytes; a source not queued (no set, or no memory for its job) is decoded on the preparing thread
  (`btbh_gpu_decode_here`, a job of its own without the pool). Their sums are the load log's as a load's.
- **Refusals:** the prepare's messages are "Model path is NULL", "Model bytes are NULL" and "Model byte count is 0";
  the create's "Window is NULL", "Prepared model is NULL", "Prepared model was already created", "Window is not
  claimed" and "Window's device is shut down", each with `BTBH_GPU_INVALID_ARGUMENT` and nothing made.
- **The load log:** a frame with only prepares prints only the prepares' line; one with only device calls only the
  device thread's lines, as before.
- **The smoke** runs every fixture and smoke model listed above but `root-after-children-skin`, which has no
  instantiated mesh: both paths refuse it with the same message (a prepare failure). It adds the corrupt embedded image
  first of several, ORMs of two images, a 16-image model through the last device's shutdown, and a model whose slot the
  share cache gives on one window and not on another.
- **`load_ex`'s identity** was checked against the base build itself, not only through its own smokes: a dump of
  `load_ex`'s every result over 62 calls, linked against this build's library and against it with `a12d287d7`'s
  `btbh_gpu_model.c` and `btbh_gpu_texture.c`, is the same line for line (2,142 lines; the CHANGELOG's Identity).
- **Cost, measured** (v2's twelve kaiju GLBs on the desktop, the CHANGELOG's Cost): with
  `IGNORE_MATERIAL_TEXTURES` the create took 0.31-2.30 ms against `load_ex`'s 10.4-34.5 ms (2.6-6.7 %), with textures
  4.1-16.9 ms against 29.8-105.0 ms (13.6-21.6 %). This PC ran the calls at about twice v2's times, so beast01's create
  is about 1.3 ms of v2's 18.7 ms: the design's estimate (the 0.8 ms upload and the model's allocation). The prepare
  from bytes took 7.2-25.3 ms on its thread. A create, like `load_ex`, that needs new device memory (a new 64 MiB
  geometry block, textures when the GPU hasn't freed the last ones yet) pays the driver's allocation.
- **Open questions:** 1 is settled (v2 welcomed `_prepare_memory`; the CHANGELOG's ADOPT prepares from its worker's
  bytes); 3 rests on v2's confirmation that the design fits (the device thread's lines keep their words); 2 and 4 stay
  open, v2's and later's.
- **The texture and share logic is written twice:** `load_ex` keeps its walk in `btbh_gpu_model_load_gltf_materials`
  and the create has its own in `btbh_gpu_model_create_slot`; each slot's source (`btbh_gpu_model_texture_source`) and
  texture calls are shared, but the share find and hit, the share kind the load log counts, the fallback messages and
  the share add are in both. They match today; the smoke compares every slot's texture, share and message. Small
  helpers both call would make them one; not needed for v2.
- **Review 1** (an independent review of `0f1ad6eca`: no blockers, no important findings, ten nits, all taken; the
  CHANGELOG's "Review 1"): the prepare clears SDL's error before each image, so a read that fails without setting one
  (an empty file) keeps no stale error of the host's thread; the decode workers start only while a device is live, so
  a prepare with no device decodes on its own thread and no worker outlives `SDL_Quit`; the floating-point wording,
  SDL's per-thread state on a host's threads (`SDL_CleanupTLS()`; `SDL_Init` before prepares with no device), the load
  log's `call=model_create` and shared decoded-sources list, the two copies of the share logic, the workers' queue
  order against a device thread's `load_ex`, and the Swift layer's scope are in the header and the CHANGELOG.
- **The delta review** (of `e04ec7259`: clean, four nits, all taken; the CHANGELOG's "Delta review"): `load_ex`, the
  prepare and the create clear SDL's error when they start, so a geometry failure that sets none (a POSITION of VEC2)
  reports none in all three (Identity's 4 above is no longer a difference); SDL's per-thread rules cover a host's
  `SDL_Quit` and name the main thread for `SDL_Init(0)`; "no live device" is decided when the prepare starts; a
  test-only hook holds the decode workers back so the smoke covers the preparing thread's takes.

## Phase 2: the batch load (after v2's start run)

### Need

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

### Proposal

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

### Minimal example (v2's bodies)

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

### Implementation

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
   waits for the calling thread. Since phase 1 this is its prepare run on the workers and its create on the calling
   thread, item by item, with the share cache simulated across the items as in step 1 (a worker running a prepare
   takes its own images' jobs, so it never waits for a job no worker would start).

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
Android's RenderThread and SurfaceFlinger); the geometry step needs the unpacking split from the upload (phase 1 builds
it).

### Compatibility

- Minor, additive, opt-in: hosts that don't call it see nothing. `BTBH_GPU_HAS_BATCH_LOAD` for hosts built against
  several renderers.
- v2: `BodyLibrary::load` collects the enemies' paths (base, lod1, lod2), the kaiju's and the cocoon's (it knows them
  from the manifests before the loop), makes one call, then builds its records from the results in the same order.
  Its errors stay per item.
- Be The Bullet Hell (Swift), CHIMERA, Tyrian3D: nothing.

### Platforms and testing

- A smoke like 0.27.0's `btbh_gpu_decode_pool_smoke`: a batch of its fixtures' models (shared images across items,
  ORMs of one image, embedded images, failures between successes) against the same single calls: every slot's texture
  read back, every report and message, the share cache afterwards, the animation libraries' samples; the look-ahead
  bound at 1 byte; two batches at once on two devices.
- v2's bodies (`bodies_calls.txt`): the texels compared with the single calls', and the bench (desktop), then the
  phone's start through v2.
- Windows/Vulkan here; `check.sh` on the Mac (Metal, arm64: the NEON path); the phone through v2.

### Alternatives

- **A call at a time (0.27.0):** shipped; it stops at ~0.7x of the decodes on the desktop and 0.77x of the bodies on
  the phone, for the reasons above.
- **The host loads on its own thread:** uploads made off the device's thread aren't batched (0.26.1: a command buffer
  each, 5.6 ms on the Adreno), and SDL submits a command buffer only on the thread that acquired it; the renderer's
  window lists aren't locked either. A host thread would bring back what 0.26.1 removed. (Phase 1 is not this: its
  other thread makes CPU memory only, and every GPU object, upload and window list stays on the device thread.)
- **An asynchronous API** (start the batch, poll or get a callback per item, present frames meanwhile): more for a host
  to get right (lifetimes, frames drawing half a library), and v2's start shows a loading screen that doesn't need it;
  a later phase if a host wants progress during the batch (a progress callback on the calling thread would do for a
  bar). Phase 1's prepared models give a host that wants frames meanwhile a way to build that itself.

### Open questions

1. Textures in the same call (as above) or a call of their own? v2 has 2 texture files in its bodies, and more in its
   UI library (3 direct texture calls, ~86 ms of decodes on the phone).
2. `with_animations` per model, or a separate list of libraries matched by path?
3. The default look-ahead: 64 MiB (0.27.0's decoded-ahead bound) or a share of the device's memory?
4. Should a failed item stop the batch (a host's choice, a flag) or never (as proposed)?
5. A progress callback (on the calling thread, after each item) for a loading bar?
