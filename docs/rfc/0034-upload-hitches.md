# RFC 0034: Upload hitches in v2's kaiju picker: the geometry arena's holes reused and its room reserved, textures updated in the batch, then a texture pool and a stepped create

- **Status:** Phase 1 settled (2026-12-08) on `feature/rfc-0034-upload-hitches`, branched from `master` at
  `374b9aeac` (0.38.0). The draft gave the mechanism, the options and the phases. v2 answered questions 1-8 the same
  day, and the Mac relayed n164's phone runs and its half of question 11: see "v2's answers and phase 1 as settled",
  which holds where it differs from the draft. Phase 1 is built for 0.40.0 on `feature/0.40.0-upload-hitches` (from
  `release/0.39.0`). Phases 2 and 3 wait for P3 on the phone.
- **Requested by:** Be The Bullet Hell v2 (n164), through the coordinator (2026-12-08). On its phone (Xiaomi 12X,
  Adreno 650, Vulkan through SDL3 GPU), each 16-41 ms frame of the kaiju picker is one renderer call in which SDL's
  Vulkan backend makes a new 64 MiB `vkAllocateMemory`. It asks, in this order:
  1. the geometry arena's room reserved ahead, or its freed ranges reused;
  2. RFC 0025's stepped create (lower priority: the copies alone take 0.2-0.9 ms);
  3. mipped 1024² RGBA8 textures reused: a pool, or a texture update inside the upload batch.
- **Affects:**
  - **Be The Bullet Hell v2.** Phase 1 asks of it one reserve call at the picker's opening, and its maps recycled with
    the batched update. Its pictures don't change.
  - **CHIMERA, Tyrian3D and Be The Bullet Hell (v1, Swift).** They need no call, but phase 1a changes their arenas:
    freed ranges are reused, and each window keeps at most one emptied block of each arena (64 MiB and 32 MiB)
    instead of releasing it. Their pictures don't change.
  - **No shader changes.** No allocator patch: the carried SDL patch gains a read-only memory counter for the load log
    (settled 2026-12-08).
- **Depends on:**
  - RFC 0011: the shared geometry buffers, which are the arena.
  - 0.11.0 and 0.13.0: the upload staging pool.
  - 0.26.1: the upload batch.
  - RFC 0025 phase 1 (`btbh_gpu_model_prepare`, `btbh_gpu_window_model_create_prepared`) and its decision 7 (a
    stepped create may come later without changing those calls).
- **Sources:** this repository at `374b9aeac`, with SDL 3.4.22 (`external/SDL` at `4efb4a0d9`). Every line number
  below is from those commits. Short names:
  - `model.c`, `texture.c`, `device.c`, `window.c` and `internal.h` are the files of `src/gpu/btbh_gpu_*`;
  - `btbh_gpu.h` is `include/btbh_gpu/btbh_gpu.h`;
  - `vulkan.c` is `external/SDL/src/gpu/vulkan/SDL_gpu_vulkan.c`.
- **Measurements:**
  1. **v2's numbers,** relayed by the coordinator on 2026-12-08: the phone's frames and the PC's create costs ("Need").
  2. **This PC:** an RTX 3070 Ti on Windows 10 with Vulkan, 0.38.0 at `374b9aeac`, Release.
     - **SDL:** built with diag/defrag-0340's log patch (`627da4345`) in place of the pipeline-cache patch. Its
       `[btbh-defrag]` lines log every mark pass, every defrag, every submit over 16 ms, and every `vkAllocateMemory`
       and `vkFreeMemory` of 16 MiB or more, or of 1 ms or more.
     - **The bench:** a scratch program on the renderer's sources (not committed).
     - **The window:** 320×200, presenting a clear between steps, with the default staging budget (32 MiB).
     - **Three runs,** under the machine's perf lock. The process runs at below-normal priority on 25 of 32 logical
       CPUs (the machine's cap).
- **Number:** 0034 follows 0033.

## Summary

- **Why the phone stalls.** On Vulkan, SDL backs resources with 64 MiB memory blocks of its own, and every new block is
  one `vkAllocateMemory`. On the phone v2 measured a 16-41 ms frame for each. The picker's walk makes new blocks in
  two places:
  - **The geometry arena** (`model.c:1734`) only ever appends to its last block. A freed range is a hole that is
    never reused (as `btbh_gpu.h` says for `BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS`). A block is released when its
    last range goes, and SDL then frees its memory within a frame or two. So every picker session appends 42-45 MiB
    of vertices and 9 MiB of indices, and opens one or two new blocks for them.
  - **The textures.** A 1024² RGBA8 map with mips needs 5.33 MiB, so 11 fit in one SDL block. SDL reuses a destroyed
    map's memory, but only after a presented frame has processed the destroy. It frees a block as soon as the block
    is empty, and has no hint to keep it. So each session allocates its maps' blocks again: about 4 of them for 36
    live maps.
- **Two more SDL behaviours that matter:**
  - **`btbh_gpu_texture_update_rgba8` can't be used to recycle maps.** It submits its own command buffer (about 5.6
    ms on the Adreno, by 0.26.1's measurement). A full overwrite of a texture still in flight also makes SDL cycle it
    into a second image, which is new memory.
  - **Defragmentation.** Every allocation is preceded by a mark pass. It takes every block with more than one hole out
    of use and moves it, one per presented frame. The pass found nothing in our runs (one map size), but it can in a
    game.
- **This PC's costs, so the phone's can be compared:**

  | What | Cost |
  | --- | --- |
  | `vkAllocateMemory`, 64 MiB | 0.37 ms median (0.18-3.68, n = 106) |
  | `vkFreeMemory`, 64 MiB, inside a presenting submit | 2.26 ms median (0.28-12.88), so a frame that frees two blocks took up to 11.8 ms |
  | A map create | 0.23-0.33 ms. Of that, 0.17 ms is the 4 MiB copy into staging. One that opens a block: 0.9-1.0 ms |
  | A batched, never-cycled update of a map, with its mips | 0.24 ms |

- **v2's 18-20 ms map on the PC** isn't explained by anything the renderer does in a create. We list four candidates
  and one experiment that tells them apart, with no renderer change: the walk on High with the diag SDL,
  `BTBH_GPU_LOG_LOADS=2`, `BTBH_GPU_LOG_UPLOADS=1` and VRAM logged. Our own runs saw driver stalls of this size with
  no allocation behind them:
  - one 20.1 ms `vkQueueSubmit`;
  - one 58.7 ms `vkAllocateMemory` (16 MiB, host-visible);
  - two 8 ms creates with nothing logged.
- **Recommendation:**
  - **0.39.0:** nothing.
  - **0.40.0, phase 1, for ask 1 and the cheap half of ask 3:**
    - **1a.** The arena reuses its freed ranges. They go back on a best-fit free list once the window has submitted
      a frame since the free. Each arena keeps emptied blocks down to a floor, one block by default.
    - **1b.** `btbh_gpu_window_geometry_reserve` opens the room now and raises the floor, so the next session finds it
      again. Also `btbh_gpu_window_geometry_stats`, and `btbh_gpu_model_prepared_geometry_bytes` (whose sums are what
      v2 passes to the reserve).
    - **1c.** `btbh_gpu_texture_update_rgba8_ex` with `BTBH_GPU_TEXTURE_UPDATE_BATCHED`: the copy and the mips go into
      the upload batch and the texture is never cycled, so v2 can recycle its maps with no new memory.
    - **Swift** wrappers for all of it.
  - **Phase 2 (0.41.0, if the phone asks):** a window texture pool (`btbh_gpu_window_texture_pool`) that parks
    destroyed textures and makes them ahead.
  - **Phase 3 (later, only if the copies are over budget after phase 1):** the stepped create in v2's names (`begin`,
    `step`, `finish`, `cancel`).
  - **No SDL patch.**

## Need

### What v2 measured

**On the phone (Xiaomi 12X, Adreno 650):**
- Each 16-41 ms frame of the kaiju picker is one renderer call in which SDL's Vulkan backend makes a new 64 MiB
  `vkAllocateMemory`.
- `btbh_gpu_texture_update_rgba8` takes about 5.6 ms there: a command buffer of its own (0.26.1's cost of a command
  buffer on the Adreno).

**The picker:**

| What | Size |
| --- | --- |
| Entering it | 12 models, about 43 MiB of vertices and 9 MiB of indices |
| The old walk | 99-118 MiB pushed into the arena |
| v2's new code (keeps the geometry while the picker is open) | 42-45 MiB pushed |
| The maps | 109 over the 12 models, all 1024² RGBA8 with 11 mips, made through `btbh_gpu_window_texture_create_rgba8_format` (`texture.c:1056`) |
| Models alive at once | at most 4 |

**On the PC:**
- **Model creates.** A create costs 0.3-0.45 ms more when it crosses a block boundary.
- **Map creates.**
  - One map is 5.59 MB, so 11 fit in 64 MiB. The 12th opens another allocation, at +0.25-0.3 ms.
  - At a fixed point of the walk, one map takes 18-20 ms: the bear's third map, mostly on High.
  - The upload log shows no pool fallback and no extra flush around it.

**v2's preferences:**
- It prefers a bounded texture pool to a carried SDL patch.
- The coordinator's sketch of such a pool:
  - it is opt-in;
  - a texture is parked when it is released, keyed by width, height, format, mips and usage;
  - the host sets a byte cap;
  - the pool grows to the high-water mark.

### What v2 asks

1. **Arena reserve or reuse** (the phone's priority). Either
   `btbh_gpu_window_geometry_reserve(window, vertex_bytes, index_bytes)` with
   `btbh_gpu_model_prepared_geometry_bytes(prepared, &v, &i)`, or a free list per block.
2. **A stepped create** (RFC 0025's later phase).
   - `..._create_prepared_begin(window, prepared, path, &report)` reserves every part's ranges. It is the only call
     that can open a block, and its report says whether it did.
   - Then `btbh_gpu_model_create_step(create, max_bytes)`, `_finish` and `_cancel`.
3. **Texture reuse for mipped 1024² RGBA8.** Either a pool, such as
   `btbh_gpu_window_texture_pool(window, w, h, format, mips, count)`, or a `btbh_gpu_texture_update_rgba8` variant
   that makes the mips again inside the upload batch.

## How it works today (from the source)

### The geometry arena

**What it is:**
- Each window has two arenas, `window->vertex_arena` and `window->index_arena` (`internal.h:38-80`).
- **Who uses them:**
  - every primitive of a loaded or created model (`model.c`, `btbh_gpu_model_upload_vertices` and its index twin);
  - every `BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS` mesh (`btbh_gpu_custom_mesh.c:315`, `:338`).
- **The blocks.** An arena is an array of blocks `{SDL_GPUBuffer *buffer; capacity; used; live}`. A block is 64 MiB
  for vertices and 32 MiB for indices (`BTBH_GPU_GEOMETRY_VERTEX_BLOCK_BYTES`, `_INDEX_BLOCK_BYTES`). A range larger
  than that gets a block of its own size.

**Placing a range** (`btbh_gpu_geometry_arena_upload`, `model.c:1734`):
- The range goes only into the last block, at `used` rounded up to the alignment: 96 bytes for vertices, which is
  `sizeof(BTBHGPUModelVertex)` and the custom mesh stride; 4 for indices.
- If it doesn't fit, or the last block's buffer has been released, a new block is appended:
  `SDL_CreateGPUBuffer` of the block size, then `realloc` of the pointer array as it grows.
- The bytes go in through `btbh_gpu_geometry_copy`, never cycled, into the device thread's upload batch.
- The primitive keeps the block pointer and its offset. Vertex offsets are counted in vertices, so the alignment is
  the stride.

**Releasing a range** (`btbh_gpu_geometry_block_release`, `model.c:1803`):
- Only the block's live count goes down. When it reaches 0, the buffer is released and the block stays in the array
  with `buffer == NULL`.
- **Holes are never reused.** A hole in a block that still holds a live range stays until the block empties.
- **An emptied last block is never refilled.** The next range opens a new block, because the old one's buffer is
  gone.
- **The array only grows.** The bench saw the vertex arena's array reach 6 entries after two fill-and-empty laps that
  never held more than 3 blocks.

### The upload batch, and when a freed range could be overwritten too early

**How the batch works (0.26.1, `internal.h` "Upload batching"):**
- The device thread records its uploads into one command buffer:
  - model primitives;
  - shared meshes;
  - textures made from pixels or files;
  - custom meshes made with buffers of their own.
- It submits that command buffer:
  - at 512 copies, or at the staging caps;
  - before any other command buffer of the thread is acquired or submitted;
  - before a read-back or a wait;
  - at a frame's start (`btbh_gpu_window_hdr_frame_start`, `window.c:1612`);
  - at shutdown.
- On the GPU, SDL orders a copy after the earlier draws of the same buffer: its barrier covers everything submitted
  before it on the queue.

**The hazard that reusing a range brings.** A scene presented into a canvas is recorded into the window's pending
command buffer, and only the canvas present submits it. Suppose that between the two:
- a model is destroyed;
- its bytes are reused by a new copy in the batch.

Then the batch, submitted first, overwrites what the pending frame draws. That frame would show the new bytes in the
old model's place.
- **Today that can't happen**, because nothing is reused.
- **Precedent.** The shared mesh update has the same exposure and documents it: "An update shows in every frame
  submitted after it, a scene already presented but not yet submitted by the canvas included."
- **The rule this RFC uses:** a freed range becomes free only once the window has submitted a frame since the free.
  Every command buffer that could read the old bytes has then been submitted, and SDL's barrier orders the new copy
  after them. The same holds for copies made off the device thread, which submit their own command buffer at once.
  It also holds with batching off (`BTBH_GPU_UPLOAD_BATCH=0`).

### A texture's create and update

**`btbh_gpu_window_texture_create_rgba8_format`** (`texture.c:1056`) is the path behind:
- `btbh_gpu_window_texture_create_rgba8_ex`;
- the texture loads from files and from memory;
- a model's material textures.

A map's create runs these steps. The cost of each is the mean of 972 creates on this PC that opened no block (the
split walk):

| Step | What it does | Cost |
| --- | --- | --- |
| 1. The texture | `SDL_CreateGPUTexture`: usage SAMPLER, plus COLOR_TARGET when mipped (11 levels at 1024²) | 0.038 ms; 0.6 ms when SDL opens a block |
| 2. The sampler | `SDL_CreateGPUSampler` | 0.001 ms |
| 3. The staging range | a range of the pooled transfer buffers (`btbh_gpu_staging_acquire`) | 0.002 ms; 0.17-0.22 ms when the pool makes a 4 MiB buffer |
| 4. The copy into staging | `memcpy` of the 4 MiB | 0.173 ms |
| 5. The batch | `btbh_gpu_texture_upload_begin` opens the batch | 0.002 ms |
| 6. The upload | `SDL_UploadToGPUTexture`, never cycled | 0.003 ms |
| 7. The mips | blits on the batch's blit command (`btbh_gpu_texture_generate_mipmaps`, `texture.c:722`) | 0.018 ms |

The copy into staging is three quarters of a create that opens no block.

**`btbh_gpu_texture_update_rgba8`** (`texture.c:1292`):
- It takes a staging range.
- It acquires a command buffer of its own. It is not batched, and is counted as `BTBH_GPU_UPLOAD_KIND_OTHER`.
- It uploads with `cycle = full_overwrite`, then makes the whole mip chain again when the texture has mips.
- It submits.
- **Cycling a texture in flight means new memory.** A full overwrite of a texture that a command buffer in flight
  still references makes SDL cycle it: `VULKAN_INTERNAL_PrepareTextureSubresourceForWrite` (`vulkan.c:6080`) calls
  `CycleActiveTexture` (`:6008`). That takes an idle earlier image or makes a new `VkImage`, which needs its own 5.33
  MiB of memory.
- So for recycling a map, the update costs:
  - a command buffer (about 5.6 ms on the Adreno);
  - possibly a second image's memory.

**`btbh_gpu_texture_destroy`** releases the SDL texture and its sampler. SDL destroys the image later (next
section).

### SDL's Vulkan allocator: blocks, frees and defragmentation

**Sizes** (`vulkan.c:68-70`):
- Resources of 2 MiB or less share 16 MiB blocks.
- Larger ones get blocks rounded up to 64 MiB. A 32 MiB index block's buffer therefore takes a 64 MiB block, with
  32 MiB of it free for other large resources, images included.

**Finding room** (`VULKAN_INTERNAL_BindResourceMemory`, `:1946`):
- A resource first searches the free regions of its memory type, best fit (smallest first), small and large kept
  apart.
- If none fits, SDL runs the mark pass described below, then allocates a new block: `vkAllocateMemory` of
  `NextHighestAlignment(size, 64 MiB)`, or of 16 MiB for a small resource.

**Dedicated memory and memory types:**
- Images are never dedicated (`BindMemoryForImage` has no such parameter), and neither are GPU buffers.
- Transfer buffers are: one `vkAllocateMemory` each, "Dedicated allocations preserve the data even if a defrag is
  triggered" (`:7031`).
- Images and GPU buffers prefer `DEVICE_LOCAL`. On this PC both use memory type 1, and host-visible memory is type 5.

**Releasing:**
- A released texture or buffer is destroyed in `VULKAN_INTERNAL_PerformPendingDestroys` (`:10473`), once no command
  buffer in flight references it. That function runs:
  - in a submit that presents (`performCleanups`);
  - in `SDL_WaitForGPUIdle`;
  - in `SDL_WaitForGPUFences`;
  - in the swapchain acquire's fence wait.
- Removing a resource's region flags `checkEmptyAllocations` (`:1600`).
- The next presenting submit then calls `vkFreeMemory` on every block of every type with no region left (`:10928`).
- SDL has no hint to keep empty blocks.
- **Consequence 1: a block is freed one or two presented frames after its last resource goes.** The bench's
  `SDL_CreateGPUBuffer` of 64 MiB, released and made again one frame later, allocated each time.
- **Consequence 2: a resource destroyed in a frame can't give its memory to one made in the same frame.**

**Defragmentation:**
- **The mark pass.** Whenever a resource finds no free region and no defrag is pending,
  `VULKAN_INTERNAL_MarkAllocationsForDefrag` (`:1369`) marks every block of every type with more than one free
  region and makes it unavailable, so its holes take nothing new.
- **The moves.** From the next presenting submit, one block per submit, `VULKAN_INTERNAL_DefragmentMemory`
  (`:10983`, called at `:10822`):
  - makes a new resource for each live region (which may itself allocate);
  - records a GPU copy;
  - releases the old resource.
- **In our runs** every mark pass found nothing, because all images were one size and all buffers were one size.
- **In a game** with mixed sizes and lifetimes, a pass can mark several blocks. Each then costs a presented frame a
  move, and their holes force new blocks meanwhile.
- The Mac's earlier diag ruled defrag out for the phone's ~120 ms stalls (those were SurfaceFlinger's, fixed by
  0.34.1's pre-rotation). It hasn't been looked at for the picker.

**Metal** has no sub-allocator: each buffer is `newBufferWithLength` and each texture `newTextureWithDescriptor`
(`SDL_gpu_metal.m:1474`, `:1594`). What a 64 MiB buffer or a mipped 1024² texture costs on the Mac or the iPhone
isn't measured.

### A picker session, read against the code

**Geometry:**
- The walk appends its 42-45 MiB of vertices to the vertex arena's last block. That opens a new 64 MiB block
  whenever the tail is shorter, which is nearly always, and sometimes two.
- Its 9 MiB of indices opens a 32 MiB index block (a 64 MiB SDL block) when the index tail is shorter than 9 MiB.
- When the picker closes and its models are destroyed:
  - a block that held only picker ranges empties and is released;
  - a block shared with the game's models keeps the holes for good.
- The next session does the same again.

**Maps:**
- The first lap brings the live maps up to 36 (4 models), which takes 4 SDL blocks.
- After that, SDL places a new map in a destroyed one's memory, but only if a frame was presented between the
  destroy and the create. If v2 destroys and creates in the same frame, the walk opens more blocks than it keeps.
- When the picker closes, the 4 blocks empty and are freed. The next session allocates them again.

**So a session on the phone costs:**
- about 5 or 6 new 64 MiB `vkAllocateMemory` calls (1 or 2 for geometry, about 4 for maps), each a 16-41 ms frame;
- their `vkFreeMemory` calls at close.

The renderer can remove all of these except the first session's, and it can move those to a moment the host picks.

## Measurements on this PC

RTX 3070 Ti, Vulkan, three runs. A mesh in A is 39,000 vertices (3.57 MiB) and 195,000 indices (0.74 MiB), so 17
fit in a vertex block. A map in B and in the walks is 1024² RGBA8 sRGB with 11 mips (5.33 MiB of image, 4 MiB of
staging).

**SDL's memory calls:**

| What | n | Median | Range |
| --- | ---: | ---: | --- |
| `vkAllocateMemory`, 64 MiB, device-local (type 1) | 106 | 0.37 ms | 0.18-3.68 ms |
| `vkFreeMemory`, 64 MiB, inside a presenting submit | 106 | 2.26 ms | 0.28-12.88 ms |
| `vkAllocateMemory`, 16 MiB, host-visible (type 5, small buffers) | 11 | 0.16 ms | 0.08-0.33 ms, and once 58.72 ms (a window's first create) |
| `vkFreeMemory`, 16 MiB, host-visible | 11 | 6.08 ms | 3.41-6.67 ms |

**The geometry arena (A):**

| What | Result |
| --- | --- |
| Shared mesh create | about 0.42 ms |
| One that opens a vertex block | 1.0-1.3 ms (+0.6 ms; v2: +0.3-0.45) |
| The first after every block was released | 1.7-3.7 ms. It opens both arenas' blocks again: two 64 MiB allocations |
| Every mesh destroyed, the frames that follow | the next two frames free the blocks: 5.4 and 2.8 ms, 1.6 and 11.8 ms (run 1); 4.5 and 2.1 ms, 3.7 and 2.1 ms (run 2) |
| Mark passes (one before each allocation, 117 over the three runs) | 0 blocks marked, every time |

**Texture creates and updates (B):**

| What | n | Median | Notes |
| --- | ---: | ---: | --- |
| Map create (`create_rgba8_ex`, mips, sRGB) | 72 | 0.33 ms | 0.90-0.97 ms when it opens a block. A window's first: 1.6-4.9 ms |
| `SDL_CreateGPUTexture` alone, same texture | 72 | | 0.04-0.13 ms; 0.61-0.68 ms when it opens a block |
| `update_rgba8`, full map, mips (its own command buffer) | 40 | 0.25 ms | no allocation logged |
| Batched, never-cycled update with mips (a prototype of 1c) | 40 | 0.24 ms | no allocation |

**The walk:** 12 models × 9 maps, at most 4 models alive, 3 laps, a frame presented before each map.

| Walk | n | Median | p99 | Max | Blocks |
| --- | ---: | ---: | ---: | ---: | --- |
| Destroy and create (WT) | 648 | 0.31 ms | 0.99 ms | 8.59 ms | 4 at the first lap's peak, none after; freed at the end |
| Recycle with the batched update (WP) | 648 | 0.245 ms | 0.94 ms | 1.62 ms (the first) | the same 4 |
| Destroy and create, each step timed (WS) | 972 | 0.232 ms | 0.49 ms | 1.43 ms (the first) | the same 4 |

**Findings:**
- **The two walks place their maps alike.** Both peak at four 64 MiB image blocks, because a frame is presented
  between each destroy and the next create. On the PC they differ only in the call's cost.
- **WT's two worst creates** (7.9 ms and 8.6 ms) had nothing logged around them: no allocation, free, mark or slow
  submit.
- **One frame of WS** had a 20.1 ms `vkQueueSubmit`, with no allocation, defrag or mark around it.

## The 18-20 ms map on the PC

**Nothing in a create reaches 18 ms unless something stalls inside it.** The steps' table above shows the creates
that opened no block: none of them took longer than 1.43 ms. **The candidates:**

1. **A driver allocation stall.** `vkAllocateMemory` waits while Windows' memory manager makes room in VRAM, and High
   holds the most. A fixed point of the walk is exactly where SDL needs a new block, so the hitch would repeat at the
   same map. This PC's 64 MiB allocations took 0.18-3.68 ms, but one 16 MiB host-visible allocation took 58.7 ms.
   **Most likely.**
2. **An SDL defrag.** A mark pass at the create, then a move in the next presented frame. It would show in the frame,
   not in the call, unless v2's 18-20 ms is measured around the frame.
3. **A driver submit stall.** It also shows in the frame (our 20.1 ms `vkQueueSubmit`).
4. **CPU outside the renderer's steps:**
   - the decode, if the maps come through a load from memory;
   - v2's own work;
   - its thread descheduled.

   Our 7.9 ms and 8.6 ms creates had nothing logged around them.
5. **Ruled out by v2's upload log:**
   - the staging pool's fallback, which would be a dedicated `vkAllocateMemory` for a transfer buffer of its own;
   - a batch flush inside the call.

**The experiment** (this PC, about 20 minutes, no renderer change): v2's walk on High, then on Medium, with:
- **The diag SDL:** `patches/sdl-vk-pipeline-cache.patch` from `627da4345`, built with
  `BTBH_SDL_PATCH_PIPELINE_CACHE=ON`.
- **`BTBH_GPU_LOG_LOADS=2` and `BTBH_GPU_LOG_UPLOADS=1`.** The load log times a create's steps only inside a load
  call: the loads from files and from memory, and models. A `btbh_gpu_window_texture_create_rgba8_ex` from pixels
  isn't timed.
- **v2's own timer** around the slow call and around its frame, on the same stdout so the lines interleave.
- **VRAM use through the walk,** with `nvidia-smi --query-gpu=memory.used --format=csv -lms 100` or Task Manager's
  dedicated GPU memory.

**How to read it:**

| Line at the slow map | Cause | What fixes it |
| --- | --- | --- |
| `[btbh-defrag] vkAllocateMemory 64.0 MiB ... N ms`, N about 18, VRAM near the card's 8 GB | 1 | Phase 1 (fewer and earlier allocations); a smaller High |
| `mark: K blocks`, K > 0, then `submit ... defrag ... (1 moved)` in the next frames | 2 | Fewer allocations (phase 1); a question for SDL's defrag, not for this RFC |
| `submit ... vkQueueSubmit N ms` | 3 | The driver's, not the renderer's |
| `BTBH_GPU_LOAD_TIMES` puts it in the decode or the read | 4 | v2's decode, or the renderer's decode workers |
| Nothing logged | 4 | The host thread: a profiler on v2's frame |

## Options weighed

### Ask 1: the arena

| Option | What it buys | Cost | Risk |
| --- | --- | --- | --- |
| A. **A free list per arena:** a freed range retired until the window's next submitted frame, then free; best fit over every block; neighbours merged | Later sessions refill the earlier sessions' holes, so the arena stops growing | About 250 lines in `model.c` and `custom_mesh.c`; the release gains the range's offset and size (6 call sites) | The early-reuse hazard, closed by the retire rule. Fragmentation, bounded by best fit and merging. Offsets change, pictures don't |
| B. **Keep emptied blocks down to a floor** (default one block per arena) | Closing and reopening the picker reallocates nothing | About 40 lines | Up to 96 MiB of VRAM held per window after an unload (one vertex block, one index block) |
| C. **Drop dead block slots** from the array | The array stays as long as the blocks are | About 20 lines | None: a dead block has no range |
| D. **`btbh_gpu_window_geometry_reserve` and `btbh_gpu_window_geometry_stats`** | The first session's blocks open at a moment v2 picks, and v2 can see whether a create opened one | About 150 lines and the docs | Best effort: ranges must fit the free runs. Stats show the margin |
| E. **`btbh_gpu_model_prepared_geometry_bytes`** | v2 sums its 12 models for D | About 30 lines | None |
| F. **Hard per-model reservations** (ranges held for a future model) | Exactness | This is the stepped create's begin (ask 2); phase 3 | A held range per prepared model across frames |
| G. **A smaller arena block** (16 MiB) | Smaller, more frequent allocations, if the phone's cost scales with size | One constant | Four times the buffers a frame binds: the arena exists to keep that count low (RFC 0011). Not taken |

A, B and C fix the repeat sessions for every host. D and E move the first session's allocations off the walk.

### Ask 3: textures

| Option | What it buys | Cost | Risk |
| --- | --- | --- | --- |
| H. **`btbh_gpu_texture_update_rgba8_ex` with `BATCHED`:** never cycled, mips in the batch | v2 recycles its maps: no new image, no command buffer of its own. PC: 0.24 ms against 0.33 for a create | About 80 lines; the create's batch path reused | A host that updates a texture a pending frame samples sees the new pixels a frame early. Documented, as for shared meshes |
| I. **A window texture pool:** park on destroy, make ahead, keyed by class | v2 needs no recycling code: creates and destroys stay as they are | About 400 lines: classes, parking, samplers, the share cache, release paths | More code in the texture life cycle, and the same pending-frame rule (a parked texture waits for a submitted frame) |
| J. **An SDL patch keeping empty blocks** up to a cap | Every resource type, without renderer changes | About 20 lines in `vulkan.c`'s cleanup | An allocator patch carried across SDL updates, which v2 doesn't want. It never goes upstream, because SDL takes no AI-written contributions |
| K. **An SDL patch for a smaller `LARGE_ALLOCATION_INCREMENT`** | Smaller spikes, if the Adreno's cost scales with size | One constant | The same carrying cost, and more allocations in total. Only if the phone's numbers show the cost scales |

### Ask 2: the stepped create

- **What it can and can't do.** It can't make an allocation cheaper; it can only move one, or spread the copies.
- **Where the allocations go.** With D, H and I, no allocation is left in the walk.
- **What's left.** The copies are what remains: 0.2-0.9 ms on v2's PC. On the phone, roughly 4 MiB of `memcpy` per
  map, plus the recording.
- **Its price.** A create half made across frames, with rules for:
  - the window's release;
  - the device's shutdown;
  - the share cache;
  - the pool.

RFC 0025's decision 7 set those concerns aside for exactly this reason. **Worth it only if the phone shows the copies
over its frame budget after phase 1.**

## v2's answers and phase 1 as settled (2026-12-08)

v2 answered questions 1-8 on 2026-12-08. Its n164 agent measured Q7 and Q8 on a scratch 0.38.0 with timers; nothing was
committed, and the evidence is in `D:\btbh-checks\n164b-rfc34`. The Mac then relayed n164's phone runs and its half of
question 11. The coordinator settled phase 1 from them for 0.40.0 (`feature/0.40.0-upload-hitches`, from
`release/0.39.0`). Where this section and the ones above differ, this section holds.

### The answers

| Question | v2's answer | What it settles |
| --- | --- | --- |
| 1. Picker sessions | The kaiju set keeps up to 4 whole models (`KAIJU_MODELS_KEPT`, least recently used out) across the picker, the run and the next session. While the picker is open, a released model keeps its geometry (at most 8 such) and its maps are destroyed at once. At the close only those bare geometries go: at most about 30 MiB of vertices. No map is freed at the close. The picker opens at least once per run. | The floor must hold for the game's life. v2's reserve sets it and v2 never lowers it. |
| 2. The reserve's moment | At game load, after `BodyLibrary::load`: the 12 models' sums plus the largest range, which opens 1 vertex block and 0 index blocks. A top-up at each picker opening (normally opening nothing). Never `reserve(0, 0)`. The sums come from the manifest or the GLB, tested against `btbh_gpu_model_prepared_geometry_bytes`. | 1b as drafted. |
| 3. Hard or best effort | Best effort plus the stats. The kaiju are the arena's only churn: 4,904 other ranges are made once and never freed. v2 logs `blocks_opened` per geometry part. | Phase 3 only if P3 shows blocks opened in the walk, or copies over budget. |
| 4. Recycling or a pool | v2 recycles with 1c in 0.40.0, its free list filled at game load up to the peak. Two classes, all 1024² with 11 levels, trilinear, repeat: sRGB `R8G8B8A8_UNORM_SRGB` (base, emission) and linear `R8G8B8A8_UNORM` (normal, ORM). Peak 24 + 30 = 54 maps (about 288 MiB). | 1c as drafted. Phase 2 only if P3 still shows image allocations. |
| 5. Destroys and creates in one frame | Never. Destroys run in `free_retired` at the top of `present_scene`, after that frame's creates. 0 of 230-254 destroys per walk shared a frame with a create; the gap to the next create was at least 9-16 frames (median 23-28). | 1c's host rule (below) holds for v2 with room to spare. |
| 6. Staging | 128 MiB on every platform (`UPLOAD_BUDGET_MB`). 1-3 maps a frame; a blocking load makes at most 15 maps (60 MiB). `pool_fallbacks=0` on every walk. | No dedicated transfer buffer in the walk. |
| 7. The arena at the opening | Vertices: 4,904 ranges, 111.2 MiB in two 64 MiB blocks, 16.4 MiB free at the tail. Indices: one 32 MiB block holding 5.8 MiB. One walk: 146 ranges, 43.4 MiB of vertices and 8.5 MiB of indices, the largest range 1.54 and 0.30 MiB; it opened 1 vertex block. | A reserve of about 45 MiB of vertices (1 block opened) and 8.8 MiB of indices (none). |
| 8. The PC's 18-20 ms | A CPU-busy 13-20 ms stall inside the NVIDIA Vulkan driver or below it, in whatever call runs: `SDL_CreateGPUTexture` 13.4-19.1 ms, the sampler 16.4 ms, the upload's recording 18.8 ms, and presents in other walks. The thread's cycle time equals the wall time. VRAM, lazy pipelines, staging, allocation and defragmentation are ruled out. It was there before n164. | Not phase 1's, and phase 1 isn't gated on it. |

### The phone and the Mac (relayed 2026-12-08)

**n164 on the Xiaomi 12X** (B = `aca17a3e6` against A = `a732d9452`, ABBA, an 80-press walk, Low and High, a warm
pipeline cache):
- The worst main-thread frame of a load halves at the median (Low 5.2-5.4 to 2.85-3.45 ms, High 5.0-5.65 to 3.1-3.8 ms).
  The spikes stay: 26-45 ms, 5-7 loads a walk over 10 ms.
- The same five spikes in every walk, each one call:
  - one map each of dino_shooter (dinosaur6 on High), lobster, beast06_bull and beast01: 21-45 ms;
  - bison's geometry create: 20.8-25.6 ms;
  - on High, beast01 chosen again (geometry kept, maps uploaded again): map frames of 10-18 ms.

  They match phase 1's targets: four map creates that look like new image blocks, and a geometry create that looks
  like a new arena block.
- Ordinary costs: a map 2.24-2.38 ms; `call=model_create` 0.84-5.61 ms (bison 24-27 ms), `geometry_upload` about
  1.4-1.6 ms of it.
- **A gap in the load log.** The staged maps (`btbh_gpu_window_texture_create_rgba8_ex` from v2's
  `Gpu::texture_rgba_tiled`) print no `call=texture` line, so nothing ties a spike to an allocation. Phase 1 adds the
  line (below).

**Question 11, the Mac's half** (M4 Pro, macOS 27.2.1, 30 runs each, median / max):

| What | 16 MiB | 32 MiB | 64 MiB |
| --- | --- | --- | --- |
| `MTLBuffer` create, shared | 0.007 / 0.015 ms | 0.008 / 0.014 ms | 0.023 / 0.22 ms |
| `MTLBuffer` create, private | 0.002 ms | 0.002 ms | 0.008 / 0.10 ms |
| First full write of a shared buffer | 0.82 ms | 1.53-1.69 ms | 3.95 / 8.2 ms |

A mipped 1024² RGBA8 sRGB private texture: create 0.007 / 0.036 ms, free 0.002 ms; a level-0 blit plus mips, waited,
0.83 ms (11.1 ms the first, warm-up run). Freeing a private 64 MiB buffer: 0.020 / 0.22 ms.

**So on Metal, creating a buffer or a texture is nearly free, and the cost comes at the first touch** (the first write,
the first blit). Phase 1 changes little there: a reused range or a recycled map skips a first touch of new memory, not a
costly create. The arena's reuse and 1c are for Vulkan, where the create is the allocation. The iPhone's half follows.

**Question 11, the iPhone's half** (an iPhone Air, A19 Pro, iOS 27.2.1, thermal state 0; medians of 3 runs of 30, ms):

| What | Median | Max |
| --- | --- | --- |
| Shared buffer create, 16 / 32 / 64 MiB | 0.006-0.007 / 0.003-0.004 / 0.007-0.008 | 0.042 (64 MiB) |
| Shared buffer free | 0.000 | 0.002 |
| First write of a fresh shared buffer (page faults), 16 / 32 / 64 MiB | 1.8-1.9 / 3.0-3.1 / 4.6-5.6 | 6.3 (64 MiB) |
| Private buffer create / free | 0.001-0.006 / 0.001-0.003 | 0.012 / 0.017 |
| A mipped 1024² RGBA8 sRGB private texture: create / free | 0.005-0.021 / 0.001-0.005 | |
| The same: level-0 upload and mips, waited | 1.06-1.56 | 8.4 once (the first run), 3.1-3.7 in the others |

- **Creating and freeing are nearly free on the calling thread;** the driver releases memory off it. The cost is the
  first CPU write into fresh shared memory, about 87 µs a MiB.
- **An autorelease pool is needed around Metal work on a thread without one.** The Mac's first test app looped on a GCD
  thread without a pool: nothing it freed was released, about 3.4 GB of touched shared memory built up, and jetsam
  killed it (signal 9) about 180 times. The numbers above come from runs with a pool around every create and upload,
  as v2 has. SDL's Metal backend wraps its creates, uploads and mip generation in `@autoreleasepool` itself.
- **Against the Xiaomi (question 10):** there an allocation costs about 70 µs a MiB at the create and a host-visible
  free as much again; on the iPhone only the first write costs. So on Metal the arena's reuse and the recycled maps save
  first touches, not creates, as on the Mac.

**Question 10, the Adreno's memory** (the Xiaomi 12X, driver 512.502.0, Vulkan 1.1.128; an NDK binary from `adb
shell` with no game running, 34 °C, 30 rounds a size, the size order alternating; `maxMemoryAllocationCount` 4096,
`bufferImageGranularity` 1):

- **Heaps:** 0 is 7,607 MiB device-local, 1 is 256 MiB device-local.
- **Types:** 0 (heap 0, DL), 1 (heap 0, DL, HV, cached), 2 (heap 0, DL, HV, coherent, cached), 3 (heap 0, DL), 4 (heap
  0, DL, HV, coherent), 5 (heap 1, DL).
- **Which types each resource may take** (`memoryTypeBits`):
  - vertex, index, storage and copy-destination buffers: 0, 1, 2;
  - uniform and staging (copy-source) buffers: 0, 2;
  - every image tried, type 0 only (a 1024² RGBA8 sRGB with 11 mips, 5.41 MiB at alignment 4096; a 2048² with 12; a
    1080p RGBA16F; D32; a transient attachment).

  So buffers and images can share type 0: one allocation could hold both.

| Type 0 alloc (ms) | 4 MiB | 16 MiB | 32 MiB | 64 MiB | 128 MiB |
| --- | --- | --- | --- | --- | --- |
| median / p90 / max | 0.25 / 0.34 / 0.41 | 1.31 / 1.55 / 2.13 | 2.28 / 3.10 / 3.87 | 4.51 / 6.51 / 16.9 | 8.67 / 13.0 / 18.1 |

- **About 70 µs a MiB,** twelve times the PC's 0.37 ms for 64 MiB. Type 3 is the same (64 MiB: 4.44 / 6.12 / 12.2
  ms). Twelve live 64 MiB blocks in a row take 4.05 ms falling to 2.42, then 9.08 for the twelfth.
- **Freeing device-local memory is nearly free:** 0.02-0.03 ms at any size (one 64 MiB free took 9.7 ms).
- **Freeing host-visible memory costs as much as allocating it** (64 MiB, ms):

  | Type | Alloc | Free (median / p90 / max) | First write |
  | --- | --- | --- | --- |
  | 2 | 2.66 / 2.79 / 2.99 | 4.46 / 7.05 / 7.81 | 10.7 |
  | 1 | 5.08 | 5.27 / 8.01 / 8.44 | 2.83 |
  | 4 | 2.55 | 4.75 / 6.85 / 7.95 | 10.7 |

  Type 2 at 128 MiB frees in 10.7 / 13.2 / 15.1 ms.
- **Type 5 (heap 1) is pathological:** 4 MiB in 10.7 ms, 64 MiB in 159 / 204 / 220 ms. Question 9 shows which types
  SDL picks.

**What it means here.** Phase 1's reuse and floor avoid exactly the type-0 cost of a new arena block (4.5 ms median,
17 ms worst for 64 MiB). The upload pool's staging is host-visible memory (type 2 at best), so dropping a chunk costs
about 70 µs a MiB when SDL frees it after the GPU is done. The pool keeps its chunks in a steady state. It drops one
only to make room in its budget for a larger chunk, or for a range past the budget that gets a transfer buffer of its
own (allocated and freed, each at that cost). v2's 128 MiB budget and 4 MiB chunks keep the walk inside the pool
(correction 3). So nothing changes for phase 1; the load log's `allocs=` on the phone (question 9) says whether any
staging is made or freed during the walk. If it is, the pool should drop chunks only at a moment the host picks.

**Question 9, the walk's allocations on the Xiaomi** (a diagnostic APK: v2's `02875366a` with 0.40.0's SDL patch,
every `vkAllocateMemory` and `vkFreeMemory` logged with the resource that asked):

- **With phase 1 adopted, the walk makes none:** in the walk (Low and High) and at all 5 picker closes, 0
  `vkAllocateMemory` and 0 `vkFreeMemory`. Every allocation is on the load screen or at the picker's setup; every free
  at exit.
- **`alloc_ms` is the driver's call alone:** it equals the logged `vkAllocateMemory` times since the previous call,
  0.00 ± 0.01 ms left over. The marks, SDL and v2 add nothing.
- **The call slows down as fresh pages run out.** kgsl commits every page at the allocation; MIUI keeps the page
  cache full (MemFree about 90 MB against 3.7 GB available), so the kernel compacts and reclaims in the call. Type 0,
  64 MiB: 1.7-2.5 ms early on the load screen, 15-21 ms from about the 18th-23rd block; 17-23 ms at the picker's
  setup every run. 16 MiB type 0 from 0.5 to 4-8 ms; 32 MiB type 2 from 0.8 to 7-19 ms. Without the map pool the
  walk's five 64 MiB image blocks took 24.4, 21.5, 29.2, 10.6 and 3.1 ms.
- **A standalone NDK test** on the phone: 32 live 64 MiB blocks cost 6-20 ms each for the first 20 and 43-130 ms each
  after; right after freeing those 2 GiB the same 32 cost 2-5 ms each. A busy GPU changes nothing (2.3-6 ms). One
  run's kernel counters: `compact_stall` +130, `allocstall_normal` +47, `pgsteal_direct` +3,761, `pgscan_kswapd`
  +29,441. So question 10's 4.5 ms median was the warm case (freed pages straight back), its 16.9 ms maximum a cold
  one.
- **Frees:** type 0 0.01-0.04 ms (about 80 calls); type 2 (host-visible, mapped) 0.4-24 ms (16 MiB 1.2-8.6 ms; one 4
  MiB free 24.3 ms), all at exit.

**What it means here.** A cold allocation outside a load screen costs about 0.25-0.45 ms a MiB (64 MiB: 15-30 ms),
up to 2 ms a MiB in a burst past about 1.3 GB of fresh pages. Keeping blocks (the floor, the pool) is the right shape;
freeing and soon allocating again is warm, allocating a while after a free is cold again. What is left is the
picker's setup: two 64 MiB type-0 allocations, a 16 MiB type-0 one and a 32 MiB type-2 one, 45-70 ms in all, two of
them in the opening frame. Whose each is (v2's top-up, or something the renderer makes at first use) decides whether
v2 moves it to the load screen or the renderer gives v2 a way to make it there.

### Corrections to the sections above

1. **105 maps,** not 109: 49 sRGB and 56 linear.
2. **v2 frees no maps at the picker's close.** "The 4 blocks empty and are freed" doesn't apply to v2: only at most 30
   MiB of bare geometry goes.
3. **v2's staging budget is 128 MiB,** not the default 32 MiB the PC's bench used; its walk takes no dedicated transfer
   buffer.
4. **The PC's 18-20 ms** is a driver CPU stall, not an allocation (Q8). "The 18-20 ms map on the PC" stays as the record
   of the question.
5. **Decision 7 ("No SDL patch") is narrowed.** Still no allocator patch. The carried patch
   (`patches/sdl-vk-pipeline-cache.patch`) gains a read-only counter of SDL's device memory allocations, for the load log
   (below). Nothing goes upstream.

### Phase 1 as settled

**1a. The retire rule, refined.** A freed range is free at once when its window holds no frame recorded and not yet
submitted. Otherwise it is retired, and becomes free at the first check after that frame is submitted or dropped. The
checks are the window's frame start, a placement, a release, the reserve and the stats. This is the draft's "once the
window has submitted a frame since", without a wait the proof below doesn't need: a level reload with no frame between
its frees and its creates reuses its own ranges.

**Why the reuse can't overwrite what a frame still reads:**
1. **Who reads a range.** Only frames recorded before its free: its model or mesh is gone after it. The renderer holds
   one command buffer across API calls, `window->pending_command`: a scene presented, waiting for its canvas (set at
   `scene.c:24265` and `canvas.c:2570`, cleared at `canvas.c:765` and `scene.c:26579`, `26858`, `27139`; the 0.40.0
   branch's lines). Every other command buffer is recorded and submitted inside one call. So at a free, every reader
   is either submitted or that pending frame.
2. **Submitted readers.** The reuse writes the range with `SDL_UploadToGPUBuffer(cycle=false)`
   (`btbh_gpu_geometry_copy`), in the device thread's upload batch or a command buffer of its own, submitted after the
   readers. SDL's Vulkan backend has one queue (`unifiedQueue`). `VULKAN_UploadToBuffer` (`vulkan.c:8916`) first calls
   `PrepareBufferForWrite` (`:6056`), whose `BufferTransitionFromDefaultUsage` (`:2917`) records `BufferMemoryBarrier`
   (`:2636`) over the whole buffer:
   - source: the buffer's default usage (`DefaultBufferUsageMode`, `:2857`), which is `VERTEX_INPUT` with
     `VERTEX_ATTRIBUTE_READ` for a vertex block and `INDEX_READ` for an index block (the arena's buffers have no other
     usage);
   - destination: `TRANSFER` with `TRANSFER_WRITE`.

   A pipeline barrier's first scope holds every command submitted before it to the same queue, so the write waits for
   every earlier draw's reads. On Metal, SDL's buffers are hazard-tracked (the default), which orders the blit after
   the earlier encoders' reads.
3. **The pending reader.** The batch, and a command buffer of the upload's own, are submitted before the pending frame
   (`btbh_gpu_submit_counted` flushes the batch first). A write into a range the pending frame reads would land before
   its draws. So a range freed while a frame is pending is retired until that frame is submitted or dropped; from then
   on, point 2 holds.
4. **A range written twice before a submit** (a model made and destroyed before the batch went, its range placed
   again): the two copies are in one command buffer in program order, or in two in submit order, with SDL's barriers
   between them, and nothing reads in between.

`btbh_gpu_geometry_reuse_smoke` tests point 3: a frame pending while its model's range is freed and placed again reads
back the old model.

**1b. The stats name each arena's used bytes and counts.** The coordinator asked for "blocks, bytes used and free, blocks
opened so far":

```c
typedef struct BTBHGPUGeometryStats {
    uint32_t vertex_blocks;              /* blocks holding a buffer, the emptied ones kept included */
    uint32_t index_blocks;
    uint64_t vertex_capacity_bytes;      /* the blocks' sizes, summed: used + free + retired */
    uint64_t index_capacity_bytes;
    uint64_t vertex_used_bytes;          /* held by ranges */
    uint64_t index_used_bytes;
    uint64_t vertex_free_bytes;          /* free now: holes, the blocks' unused ends, emptied blocks kept */
    uint64_t index_free_bytes;
    uint64_t vertex_largest_free_bytes;  /* the largest free run: the largest range that fits without a new block */
    uint64_t index_largest_free_bytes;
    uint64_t vertex_retired_bytes;       /* freed while a frame was pending: free once it is submitted */
    uint64_t index_retired_bytes;
    uint64_t vertex_floor_bytes;         /* the free room the arena keeps emptied blocks for */
    uint64_t index_floor_bytes;
    uint64_t vertex_blocks_opened;       /* since the window was made */
    uint64_t index_blocks_opened;
    uint64_t vertex_blocks_released;
    uint64_t index_blocks_released;
    uint32_t reserved[8];                /* 0 */
} BTBHGPUGeometryStats;
```

The reserve, the floor and `btbh_gpu_model_prepared_geometry_bytes` are as drafted. v2's use is Q2's: the reserve at
game load, a top-up at each opening, never `reserve(0, 0)`.

**1c. What a host guarantees** for `btbh_gpu_texture_update_rgba8_ex` with `BTBH_GPU_TEXTURE_UPDATE_BATCHED`:
1. **No frame recorded and not yet submitted samples the texture,** unless that frame should show the new pixels: a
   scene presented and waiting for its canvas is submitted after the batch. Frames already submitted see the old
   pixels, through SDL's barriers on the one queue: `VULKAN_UploadToTexture` (`vulkan.c:8860`) and the mips' blits
   (`VULKAN_GenerateMipmaps`, `:9194`) take each level they write from the sampler state (`DefaultTextureUsageMode`,
   `:2891`; vertex and fragment shader reads, `:2724`) to the transfer write. v2 meets it by Q5: a map leaves its model
   in `free_retired` at the top of a present, and is filled again 9 or more frames later.
2. **The texture isn't bound to a compute pass** that still runs: SDL's barrier covers the vertex and fragment shaders'
   reads, which is how the renderer samples a map.
3. **One call at a time on the texture,** on the thread that made the device for the batch (another thread gets a
   command buffer of its own, also not cycled).
4. **The same size and format as at its create:** the call writes texels; it never remakes the image.

The mips are blitted inside the same batch (never a second image). On Metal, SDL's hazard tracking orders the update
after earlier reads.

**The load log** (the Mac's gap). At `BTBH_GPU_LOG_LOADS=2`:
- **Every texture create and update prints a `call=texture` line:** the creates from pixels
  (`btbh_gpu_window_texture_create_rgba8`, `_r8`, `_rgba8_ex`, `_rgba8_mipmapped`, `btbh_gpu_window_texture_array_
  create_rgba8_ex`) and `btbh_gpu_texture_update_rgba8` and `_ex`, as the file and memory loads do already. Their path
  is `-`; an update's line says `update=1`.
- **New fields at the line's end,** so v2's readers keep working: `texture=` (`SDL_CreateGPUTexture`), `sampler=`
  (`SDL_CreateGPUSampler`), `staging=` (the staging bought and the pixels copied into it) and `record=` (the upload's
  recording, a batch submit included). `create=` stays texture plus sampler, and `upload=` stays staging plus record;
  `mips=` is there already.
- **`blocks_opened=`** on every line: the arena blocks the call opened (a `model_create`'s, a load's; 0 for a texture).
- **`allocs=`, `alloc_mib=`, `alloc_ms=`, `frees=`:** SDL's device memory allocations during the call
  (`vkAllocateMemory`: count, size, time), and its frees. They read `n/a` where SDL exposes no counter.

**The allocation signal.** Unpatched SDL exposes nothing: `vkAllocateMemory` is called inside
`VULKAN_INTERNAL_AllocateMemory` (`vulkan.c:1811`), with no property, callback or log. Of the options weighed:
- printing `n/a` alone leaves the Mac's ABBA blind;
- a separate diagnostic patch (as `627da4345`'s `[btbh-defrag]` lines) logs, but ties a line to a call only by time;
- **chosen:** the carried patch gains a counter struct that SDL updates in `VULKAN_INTERNAL_AllocateMemory` and
  `VULKAN_INTERNAL_DeallocateMemory` under its allocator lock, published as the device property
  `SDL.gpu.device.vulkan.btbh_memory_counters`. The renderer finds it at the device's create, as it finds the pipeline
  cache's hooks, and diffs it around each timed call.

It costs two clock reads per allocation or free, which are rare, and nothing else. Being in the same patch file, it
reaches Android through `tools/build-android.sh`'s stamp (the patch's hash), and a desktop build with
`-DBTBH_SDL_PATCH_PIPELINE_CACHE=ON`. Metal, D3D12 and an unpatched SDL print `n/a`.

### Phase 1 as built (0.40.0, `feature/0.40.0-upload-hitches`)

As settled above, with these differences and findings (the CHANGELOG's 0.40.0 section has the rest):
- **A plain update isn't a load call.** `btbh_gpu_texture_update_rgba8` (and `_ex` without the flag) prints a
  `call=texture_stream` line at `BTBH_GPU_LOG_LOADS=2` only and isn't summed. v2 streams its fog every 0.1 s, its
  minimap every 0.5 s and its grading LUT; as load calls they would print the sums at nearly every frame start, and
  their lines would look like the picker's refills. A batched update is a load call (`call=texture`, `update=1`).
- **The array creates are logged too** (`btbh_gpu_window_texture_array_create_rgba8_ex`), with the same steps.
- **The emptied blocks stay.** With the default floor a window keeps one emptied block per arena after its last
  range goes, where 0.39.0 released a block's buffer with its last range; `reserve(0, 0)` releases them. The runs
  smoke's shared-mesh check now holds this.
- **Point 3 is tested both ways:** `btbh_gpu_geometry_reuse_smoke`'s retire check passes, and with the rule removed
  by hand (a range freed at once though a frame is pending) it fails at its first retire check, "a mesh destroyed
  while a frame is pending is retired, not free" (0 bytes retired), which stops the smoke (`expect` asserts) before
  the capture comparison. A run with that check left out, to see the picture differ, wasn't made.
- **`blocks_opened=` and `allocs=` are separate signals.** With the patched SDL on this PC, the smoke's 4096 × 4160
  texture (65 MiB) logs `allocs=2 alloc_mib=193.0` (its image and its staging), and a `model_create` that opened two
  arena blocks logs `allocs=0`: SDL placed them in device memory it already held. A spike's line on the phone needs
  both fields read. (SDL allocates only when none of its memory has room: a resource of 2 MiB or less in a new 16 MiB
  block, a larger one in its size rounded up to a multiple of 64 MiB, a transfer buffer in its exact size; the 193.0
  MiB is the 65 MiB image's 128 MiB and its 65 MiB staging.)
- **After the review** (an independent review of `18d1cf12a`, its findings in the CHANGELOG's "Review 1"):
  - **A block opened may cost a `vkAllocateMemory`, not always one,** and a batched update's staging is the upload
    pool's, which allocates for a new chunk, for pixels larger than the pool or a busy pool, and on Metal always; only
    "no second image" holds.
  - **The trim passes over an emptied block the floor needs** and releases a smaller one that can go; until then it
    stopped at the largest.
  - **The reserve takes at most `BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES`, 2 GiB an arena** (about 45 times v2's reserve,
    Q7), refused before a block opens; a reserve whose block can't be made puts the floors back.
  - **Every level-2 line ends with `origin=`** (`renderer` for the renderer's own textures: font atlases, the scene's
    fallbacks and grey ramp, the SMAA lookup; `host` for the rest), and a call on a second live device's window says
    `n/a` for the allocation fields (the counters are the first device's).
  - **The RGBA8 update refuses a texture that isn't RGBA8 or RGBA8 sRGB** (from before 0.40.0: a render target in the
    swapchain's BGRA8 or an RGBA16F one took it).
  - **Memory a host keeps:** with the default floors a window holds a 64 MiB vertex block and a 32 MiB index block
    after its last range goes, until it is destroyed or `reserve(0, 0)`.

## Recommendation: phases

### Phase 1 (0.40.0)

#### 1a. The arena reuses what it frees (no call)

**Retiring a range:**
- `btbh_gpu_geometry_block_release` gains the range's offset and size.
- A freed range goes on its window's retired list, stamped with the window's count of submitted frames.

**When it becomes free:**
- A retired range becomes free once the window has submitted a frame since. The check runs at the window's frame
  start (`btbh_gpu_window_hdr_frame_start`) and at a placement.
- On becoming free, it merges with its free neighbours in the same block.

**Placing a range:**
- A range goes into the smallest free run of any block that holds it, alignment included. A block's unused tail is a
  run like any other.
- Ties go to the lowest block, then the lowest offset.
- A new block opens only when no run fits.

**The floor (what an arena keeps):**
- A block whose last range goes keeps its buffer while the arena's free room without it would fall below the arena's
  floor; otherwise it is released.
- Each arena starts with a floor of one block: 64 MiB for vertices, 32 MiB for indices. A host that empties an arena
  keeps one block of each, and its next load reuses them.
- Released blocks leave the array, so the array never holds a block without a buffer.

**Docs:**
- The header's `BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS` note "leaves a hole that is never reused" becomes "the hole is
  reused once the window has submitted a frame".
- `internal.h`'s arena comment changes to match.

#### 1b. The reserve, the stats and a prepared model's bytes

```c
/* A window's geometry arenas (since 0.40.0, RFC 0034): the vertex and index buffers that models' primitives and
   BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS meshes take ranges of. A block is one GPU buffer of 64 MiB (vertices) or 32 MiB
   (indices), or of a range's size when a range is larger; on Vulkan SDL places each in device memory it holds, and
   allocates (one vkAllocateMemory) only when none has room. A freed range is free again once the window has submitted a
   frame since; a range goes in the smallest free run that holds it. */
typedef struct BTBHGPUGeometryStats {
    uint32_t vertex_blocks;              /* blocks holding a buffer, the emptied ones kept included */
    uint32_t index_blocks;
    uint64_t vertex_capacity_bytes;      /* the blocks' sizes, summed */
    uint64_t index_capacity_bytes;
    uint64_t vertex_free_bytes;          /* free now: holes, the blocks' unused ends, emptied blocks kept */
    uint64_t index_free_bytes;
    uint64_t vertex_largest_free_bytes;  /* the largest free run: the largest range that fits without a new block */
    uint64_t index_largest_free_bytes;
    uint64_t vertex_retired_bytes;       /* freed since the window's last submitted frame: free after its next */
    uint64_t index_retired_bytes;
    uint64_t vertex_floor_bytes;         /* the free room the arena keeps emptied blocks for */
    uint64_t index_floor_bytes;
    uint64_t blocks_opened;              /* since the window was made, both arenas */
    uint64_t blocks_released;
    uint32_t reserved[8];                /* 0 */
} BTBHGPUGeometryStats;

/* The window's geometry arenas now (since 0.40.0, RFC 0034). The bytes held by ranges are capacity - free - retired.
   Read it before and after a create to see whether the create opened a block (blocks_opened).
   BTBH_GPU_OK; BTBH_GPU_INVALID_ARGUMENT for a NULL window or stats. Threads: where btbh_gpu_window_model_load_ex is
   called. */
BTBHGPUResult btbh_gpu_window_geometry_stats(
    BTBHGPUWindow *window,
    BTBHGPUGeometryStats *stats
);

/* Makes room in the window's geometry arenas before loads, at a moment the host picks (v2: its picker's opening), so
   the creates after it open no block (since 0.40.0, RFC 0034).
   It opens blocks now until the vertex arena's free room is at least vertex_bytes and the index arena's at least
   index_bytes. Bytes freed since the window's last submitted frame count: they are free from its next frame on. Each
   block opened is one buffer, and on Vulkan may be one vkAllocateMemory (when SDL has no room for it), the cost the
   call moves here (on the Adreno 650, about one 16-41 ms frame each).
   It also sets those sizes as the arenas' floors. From then on an emptied block is released only when the free room
   left without it is still at least the floor, so a session's blocks stay for the next. A window starts with floors of
   one block (64 MiB of vertices, 32 MiB of indices) and no block. 0 and 0 lowers both floors to nothing and releases
   every emptied block now (SDL frees their memory at the next presented frame).
   The room is best effort: ranges summing to vertex_bytes fit unless the free room is cut into runs too small for
   them. btbh_gpu_model_prepared_geometry_bytes gives the sums and the largest range: reserve the sum plus the largest
   range for a margin, and read stats' blocks_opened after the creates to check.
   BTBH_GPU_OK; BTBH_GPU_INVALID_ARGUMENT, with nothing done, for a NULL window, a window not claimed, or a device NULL
   or shut down; BTBH_GPU_DEVICE_FAILURE when a block can't be made (the blocks opened before it stay and count).
   stats (NULL: not written): the arenas afterwards.
   Threads: where btbh_gpu_window_model_load_ex is called. */
BTBHGPUResult btbh_gpu_window_geometry_reserve(
    BTBHGPUWindow *window,
    uint64_t vertex_bytes,
    uint64_t index_bytes,
    BTBHGPUGeometryStats *stats
);

/* The bytes btbh_gpu_window_model_create_prepared will place in the window's geometry arenas for this model (since
   0.40.0, RFC 0034): its primitives' vertices (96 bytes each) and indices (4 bytes each), summed, to the byte (the
   arenas' alignments add nothing to ranges of these strides), and its largest single range. The sums are what to give
   btbh_gpu_window_geometry_reserve (v2: its picker's 12 models, summed). The same before and after the create: a spent
   model keeps them. A NULL out pointer is skipped. BTBH_GPU_INVALID_ARGUMENT for a NULL prepared.
   Threads: any; one call at a time on a prepared model, as its other calls. */
BTBHGPUResult btbh_gpu_model_prepared_geometry_bytes(
    const BTBHGPUModelPrepared *prepared,
    uint64_t *vertex_bytes,
    uint64_t *index_bytes,
    uint64_t *largest_range_bytes
);

/* Defined when btbh_gpu_window_geometry_reserve, btbh_gpu_window_geometry_stats,
   btbh_gpu_model_prepared_geometry_bytes and BTBHGPUGeometryStats exist, and the arenas reuse freed ranges (since
   0.40.0). */
#define BTBH_GPU_HAS_GEOMETRY_RESERVE 1
```

**`largest_range_bytes`** is an addition to v2's two outputs. It is what makes the reserve's margin computable.

**v2's use:**
1. At the picker's opening, it reserves its 12 models' sums, plus the largest range, after a frame that hides the
   cost.
2. It makes its models as today.
3. While the picker stays open, the walk opens no block.
4. When the picker closes, the floor keeps the blocks, so the next opening allocates nothing.
5. If v2 wants the memory back, it calls `btbh_gpu_window_geometry_reserve(window, 0, 0, NULL)` after leaving the
   picker.

#### 1c. A texture update in the batch

```c
/* btbh_gpu_texture_update_rgba8_ex's flags (since 0.40.0, RFC 0034). */
enum {
    /* Into the device thread's upload batch (0.26.1), with the mips, instead of a command buffer of its own (on the
       Adreno 650 about 5.6 ms each), and never cycled: SDL makes no second image (the staging is still the upload
       pool's, as a create's). */
    BTBH_GPU_TEXTURE_UPDATE_BATCHED = 1u << 0
};
/* btbh_gpu_texture_update_rgba8 with flags (since 0.40.0, RFC 0034); flags 0 is that call. With
   BTBH_GPU_TEXTURE_UPDATE_BATCHED, for a host that recycles textures instead of destroying and making them (v2's picker
   maps):
   - On the thread that made the device, the copy and the mip chain go into the upload batch: all the levels, when the
     texture has mips, as btbh_gpu_texture_update_rgba8 makes them. On another thread they go into a command buffer of
     their own, also not cycled.
   - Not cycled: the update is ordered after every frame already submitted that samples the texture (those frames draw
     the old pixels) and before every later one. A frame recorded but not yet submitted (a scene presented, its canvas
     not yet) is submitted after the batch, so it samples the new pixels, as a shared mesh's update shows in it. Update
     a texture before the present that samples it, or one that no pending frame samples (a recycled map whose model is
     gone).
   The texels and mips are btbh_gpu_texture_update_rgba8's, to the byte. Refusals as that call's (an R8 font atlas, an
   array texture, a heightfield), and BTBH_GPU_INVALID_ARGUMENT for an unknown flag bit. */
BTBHGPUResult btbh_gpu_texture_update_rgba8_ex(
    BTBHGPUTexture *texture,
    const uint8_t *pixels,
    uint32_t x,
    uint32_t y,
    uint32_t width,
    uint32_t height,
    uint32_t flags
);
/* Defined when btbh_gpu_texture_update_rgba8_ex and BTBH_GPU_TEXTURE_UPDATE_BATCHED exist (since 0.40.0). */
#define BTBH_GPU_HAS_TEXTURE_UPDATE_BATCHED 1
```

**Implementation:**
- It is `btbh_gpu_texture_update_rgba8` with two changes:
  - the command buffer comes from `btbh_gpu_upload_batch_begin` and `btbh_gpu_upload_batch_blit_command`, as a
    create's does;
  - `cycle` is false.
- It is counted as `BTBH_GPU_UPLOAD_KIND_TEXTURE`. The bench's prototype is these lines.

**v2's recycling:**
- It keeps its maps by class: sRGB albedo, linear normal and ORM.
- Instead of destroying a leaving model's maps, it hands them to the next model's and fills them with this call.
- A map stays bound to no model during the frame it changes hands.

#### Swift

In `Sources/BTBHRendererGPU`, wrappers in `BTBHRendererGPU.swift`, passed through `GPUPlatform.swift`:

```swift
/// The window's geometry arenas (since 0.40.0, RFC 0034: `btbh_gpu_window_geometry_stats`).
struct GPUGeometryStats: Sendable, Equatable {
    var vertexBlocks: Int
    var indexBlocks: Int
    var vertexCapacityBytes: UInt64
    var indexCapacityBytes: UInt64
    var vertexFreeBytes: UInt64
    var indexFreeBytes: UInt64
    var vertexLargestFreeBytes: UInt64
    var indexLargestFreeBytes: UInt64
    var vertexRetiredBytes: UInt64
    var indexRetiredBytes: UInt64
    var vertexFloorBytes: UInt64
    var indexFloorBytes: UInt64
    var blocksOpened: UInt64
    var blocksReleased: UInt64
}

extension GPUWindowProbe {
    /// `btbh_gpu_window_geometry_reserve`: opens the room now and sets the arenas' floors (0, 0 releases the kept
    /// empty blocks).
    @discardableResult
    func reserveGeometry(vertexBytes: UInt64, indexBytes: UInt64) throws -> GPUGeometryStats
    /// `btbh_gpu_window_geometry_stats`.
    func geometryStats() throws -> GPUGeometryStats
    /// `btbh_gpu_texture_update_rgba8_ex`: the whole texture when width and height are nil; `batched` adds
    /// `BTBH_GPU_TEXTURE_UPDATE_BATCHED`.
    func updateTexture(_ texture: GPUTextureProbeResource, rgba8 pixels: [UInt8], x: Int = 0, y: Int = 0,
                       width: Int? = nil, height: Int? = nil, batched: Bool = false) throws
}

final class GPUModelPrepared {
    /// (since 0.40.0) What the create places in the window's arenas (`btbh_gpu_model_prepared_geometry_bytes`, read at
    /// init).
    let vertexBytes: UInt64
    let indexBytes: UInt64
    let largestRangeBytes: UInt64
}
```

#### Phase 1's gate

**On this PC:** the tests (see Testing), plus the bench's walk with a reserve:
- no `[btbh-defrag] vkAllocateMemory` line after the reserve;
- none at a second session.

**On the phone** (the Mac and v2, "Phone runs" below), the picker walk with the diag SDL:
- no 64 MiB `vkAllocateMemory` in any walk frame after the opening's reserve and maps;
- none at a second opening.

### Phase 2 (0.41.0, if the phone asks): the window texture pool

**Take it if either holds:**
- v2's phone run after phase 1 still shows image allocations in the walk;
- v2 would rather not write the recycling itself.

It serves any host whose textures come and go in a few sizes.

```c
typedef struct BTBHGPUTexturePoolReport {
    BTBHGPUResult result;
    uint32_t made;        /* textures this call made and parked (each may allocate GPU memory) */
    uint32_t released;    /* parked textures this call released */
    uint32_t parked;      /* the class's parked textures afterwards */
    uint32_t live;        /* the class's textures in use */
    uint32_t reserved[4]; /* 0 */
    char message[256];
} BTBHGPUTexturePoolReport;

/* Keeps a class of the window's textures made (since 0.41.0, RFC 0034 phase 2): width x height RGBA8 in color_space,
   with mip_count levels (1, or the full chain). Up to count of them, in use or parked, are kept.
   - A btbh_gpu_texture_destroy of one parks it instead of releasing it while the class has room.
   - A texture of the class made from pixels or a file (btbh_gpu_window_texture_create_rgba8_ex and the other creates
     and loads, a model's material textures) takes a parked one instead of making one, if it was parked before the
     window's last submitted frame. It writes every level into it in the upload batch, never cycled: the texels and
     mips a new texture would have.
   - The call itself makes parked textures now until count are kept (their GPU memory is allocated here, at a moment
     the host picks) and releases parked ones beyond count. 0 removes the class.
   Filter and wrap aren't part of a class: each texture keeps a sampler of its own. A texture the window's share cache
   holds is parked when its last model lets go of it. The window's release and the device's shutdown release the parked
   ones. Up to 8 classes a window; a ninth fails with BTBH_GPU_INVALID_ARGUMENT.
   Threads: where btbh_gpu_window_texture_create_rgba8_ex is called. */
BTBHGPUResult btbh_gpu_window_texture_pool(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureColorSpace color_space,
    uint32_t mip_count,
    uint32_t count,
    BTBHGPUTexturePoolReport *report
);
#define BTBH_GPU_HAS_TEXTURE_POOL 1
```

**Changes from v2's sketch:**
- v2's `format` becomes `color_space`, as in the public creates, which take no SDL format.
- The host's cap is a count per class rather than bytes. A class's bytes are fixed (5.33 MiB a map), so a count is
  the same cap, and it is exact.

**Swift:** `GPUWindowProbe.setTexturePool(width:height:colorSpace:mipCount:count:) throws -> GPUTexturePoolReport`.

### Phase 3 (later): the stepped create

**Gate:** v2's phone run after phase 1 shows a create's copies over its frame budget.

**The names are v2's.** v2's sketch passed a `path` to begin; it isn't needed, because a prepared model already
carries the name its logs use.

```c
typedef struct BTBHGPUModelCreate BTBHGPUModelCreate;

typedef struct BTBHGPUModelCreateReport {
    BTBHGPUResult result;
    uint32_t vertex_blocks_opened;   /* begin: geometry blocks it opened (the only call that can) */
    uint32_t index_blocks_opened;
    uint32_t textures_made;          /* begin: textures it made (each may allocate GPU memory) */
    uint32_t textures_pooled;        /* begin: textures it took from the window's pool (phase 2) */
    uint32_t textures_shared;        /* begin: textures the window's share cache gave */
    uint32_t reserved[3];            /* 0 */
    uint64_t bytes_total;            /* to copy: the geometry and the textures' base levels */
    uint64_t bytes_done;
    char message[256];
} BTBHGPUModelCreateReport;

/* Starts making a prepared model the window's (since 0.4x.0, RFC 0034 phase 3; RFC 0025's decision 7). It places every
   primitive's ranges in the arenas, opening blocks if it must (no later step opens one), and makes or takes every
   material texture and sampler. It copies nothing. NULL when it fails, with report saying why, as
   btbh_gpu_window_model_create_prepared's; nothing kept. The prepared model is held until finish or cancel: destroy it
   only after. Threads: where btbh_gpu_window_model_create_prepared is called. */
BTBHGPUModelCreate *btbh_gpu_window_model_create_prepared_begin(
    BTBHGPUWindow *window,
    BTBHGPUModelPrepared *prepared,
    BTBHGPUModelCreateReport *report
);
/* Copies the next items into the upload batch: a primitive's vertices, its indices, a texture's pixels with its mips,
   in create_prepared's order, until the next one would pass max_bytes. At least one item a call. BTBH_GPU_OK while it
   runs; it is done when bytes_done == bytes_total. */
BTBHGPUResult btbh_gpu_model_create_step(
    BTBHGPUModelCreate *create,
    uint64_t max_bytes,
    BTBHGPUModelCreateReport *report
);
/* The model, once every step is done: create_prepared's model, to the byte. The prepared model is spent and the create
   freed. Steps left: NULL, BTBH_GPU_INVALID_ARGUMENT ("steps left"), the create kept. */
BTBHGPUModel *btbh_gpu_model_create_finish(
    BTBHGPUModelCreate *create,
    BTBHGPUModelReport *report
);
/* Releases what begin made (its ranges retired, its textures destroyed or parked) and frees the create; the prepared
   model is left as it was. NULL: nothing. After the window's release or the device's shutdown, cancel is the only
   call a create takes. */
void btbh_gpu_model_create_cancel(BTBHGPUModelCreate *create);
#define BTBH_GPU_HAS_MODEL_CREATE_STEPS 1
```

### What v2 can do meanwhile (0.38.0, 0.39.0)

- **Destroy a leaving model's maps at least one presented frame before** the next model's maps are made. SDL then
  puts the new maps in their memory: on this PC, our walk opened no block after the first lap's peak.
- **Keep the picker's models and maps alive across sessions,** if memory allows (about 52 MiB of geometry and 192 MiB
  of maps). Later sessions then allocate nothing.
- **Don't recycle maps with today's `btbh_gpu_texture_update_rgba8`.** It costs a command buffer (5.6 ms) and may
  cycle the texture into new memory.

## Interaction with RFC 0025

- **Phase 1 (0.37.0) is unchanged.**
  - `btbh_gpu_model_prepared_geometry_bytes` reads what prepare already holds: the unpacked primitives' counts. It is
    stored at prepare, so it survives the create.
  - `btbh_gpu_window_model_create_prepared` and `btbh_gpu_window_model_load_ex` place their ranges by 1a's best fit,
    and open no block where a reserve made room.
- **Decision 7** ("no budgeted step now; a later `btbh_gpu_window_model_create_prepared_step` can come without changing
  these calls") holds. Phase 3 is that step, in v2's names. The prepared model's slot records are what `begin` walks.
- **Phase 2, the batch load (`btbh_gpu_window_load_batch`, not built).** When it's built:
  - it reserves, before its first create, the bytes of the models its workers have prepared by then. This reserve
    doesn't change the window's floor;
  - its textures take parked ones when phase 2 here has a class for them.

  A host that wants no block opened during a batch calls the reserve itself first, with its manifest's sums.
- **Identity.** RFC 0025's rule holds: a model is "what `load_ex` would have made at this point of the window's
  life". Both paths share the same arena, so they get the same placements. Offsets were never part of the contract.

## Decisions

1. **The names are v2's where it gave them:**
   - `btbh_gpu_window_geometry_reserve`;
   - `btbh_gpu_model_prepared_geometry_bytes`;
   - `btbh_gpu_window_texture_pool`;
   - the stepped quartet.

   New, following the header's habits: `btbh_gpu_window_geometry_stats`, and `btbh_gpu_texture_update_rgba8_ex` with
   a flag, as `btbh_gpu_window_custom_mesh_create_ex`.
2. **The free list is for every host, not opt-in.** The retire rule makes reuse safe, and a host can only gain from
   fewer blocks.
3. **The reserve is best effort, with stats.** A hard reservation needs each future model's ranges, which is phase
   3's `begin`.
4. **Floor:**
   - one block per arena by default;
   - the reserve sets it;
   - `reserve(0, 0)` trims to nothing.

   The default keeps what a repeat load needs, with at most 96 MiB idle per window.
5. **The batched update never cycles.** Its rule for a pending frame is the shared mesh update's, already in the
   header.
6. **The texture pool is phase 2,** keyed by class (size, colour space, mips) with a count. With 1c, v2 can recycle
   by itself in 0.40.0.
7. **No SDL patch.** The renderer can keep its own blocks, and v2 prefers a pool. An allocator patch costs us at
   every SDL update. Nothing here goes upstream: SDL takes no AI-written contributions.
   Narrowed on 2026-12-08: the carried patch gains a read-only counter of SDL's memory allocations for the load log
   ("Corrections to the sections above", 5).
8. **The stepped create comes last,** and its `begin` is the only call that opens a block or makes a texture.
9. **0.39.0 takes nothing:** it is a frozen candidate.

## Identity

- **No shader changes.**
- **Bytes.** Every model, mesh and texture holds the same bytes as before.
- **Draws.** Draw calls read the same vertices at possibly different offsets.
- **Textures.** A batched update's texels and mips equal `update_rgba8`'s; a pooled texture's equal a new one's.
- **Pictures** are the same to the pixel. The one designed difference: a frame recorded before a batched update and
  submitted after it shows the new pixels. That is documented, and v2 avoids it.

## Compatibility

- **Additive.** New functions, a struct with reserved fields, one enum and `BTBH_GPU_HAS_*` macros. No existing
  signature or struct changes.
- **Behaviour changes in 1a, for every host:**
  - **Freed ranges are reused.** The header's "never reused" note changes.
  - **Emptied blocks are kept, down to a floor of one block per arena.** A host that unloads everything keeps 64 MiB
    and 32 MiB of buffers (two 64 MiB SDL blocks) until its next load, a `reserve(0, 0)`, or the window's release.

    | Host | Effect |
    | --- | --- |
    | CHIMERA, Tyrian3D | They reload levels, so they gain: no reallocation on reload |
    | Be The Bullet Hell (v1) | Exits through the device's destroy, as before |
- **Swift:**
  - new members on `GPUWindowProbe`;
  - `GPUModelPrepared` gains three `let`s;
  - `GPUPlatform` passes them through.

## Cost

| Part | Size | Time |
| --- | --- | --- |
| 1a: the free list, the retire rule, the floor, dead slots | About 300 lines in `model.c`, `custom_mesh.c` and `internal.h` | About a day with its tests |
| 1b: the reserve, the stats, the prepared bytes, docs | About 200 lines | Half a day |
| 1c: the batched update | About 80 lines | A few hours |
| Swift | About 120 lines | A few hours |
| Phase 2: the pool | About 400 lines, plus tests across the texture life cycle and the share cache | Two days |
| Phase 3: the stepped create | About 600 lines, plus tests for the release, shutdown and pool paths | Three days |

Running cost:
- **A range release:** a list insert.
- **A placement:** a scan of the free runs, a handful per block. Placements are per primitive, not per frame.
- **Frames:** no per-frame cost unless something was retired.

## Testing

**Native tests**, in the contract test or a new native test:
- **Reuse.** Make meshes, destroy some, present, make others.
  - The stats show no new block and the freed bytes reused.
  - Holes merge: two freed neighbours take a range of their combined size.
- **The retire rule.**
  - Present a scene with model A; destroy A before the canvas present; make model B, whose range would fit A's
    hole; present the canvas.
  - The read-back is A's picture, not B's.
  - B goes into A's old bytes only after the next submitted frame.
- **The floor.**
  - Empty an arena: one block stays (`blocks_released` counts the rest).
  - `reserve(0, 0)` releases it.
  - A reserve of 100 MiB opens two vertex blocks, and an emptied block is kept while it is needed for the floor.
- **The prepared bytes.**
  - The sums equal the stats' held-bytes delta after `create_prepared`, for every model in the test assets.
  - A spent model returns the same sums.
- **The batched update.**
  - Its texels and every mip level read back equal `update_rgba8`'s and a create's, for sRGB and linear, square and
    not square.
  - An update after the canvas present doesn't change the presented frame (read-back).
  - No new texture is made: a counted `SDL_CreateGPUTexture` hook.
- **Identity.** The existing golden and pixel tests, unchanged. Models' pictures are the same with reuse.

**The bench.** The scratch bench's walk becomes a native check under `BTBH_BUILD_GPU_NATIVE_TESTS`. With
`BTBH_GPU_LOG_UPLOADS`, it prints the arena's opened and released counts through a walk with a reserve. It doesn't
time anything, so it needs no lock.

**`check.ps1` on Windows.** v2's guards on the release, as for 0.38.0.

## Phone runs (for the Mac, on the Xiaomi 12X)

All of these use the diag SDL (`627da4345`'s patch), which logs `[btbh-defrag]` lines through logcat.

**P1. Today (0.38.0 or 0.39.0):** v2's picker walk, opened twice. Per walk frame over 16 ms, record:
- the `vkAllocateMemory` and `vkFreeMemory` lines, with their size, memory type and ms;
- any mark pass or defrag.

This gives the phone's allocation and free costs, and whether buffers and images share a memory type.

**P2. The cost against size:** one probe making 16, 32 and 64 MiB buffers (`SDL_CreateGPUBuffer`, one a frame). It
shows whether the Adreno's cost scales with size; options G and K need that.

**P3. Phase 1 (0.40.0):** the same walk with the reserve at the opening and the maps recycled with the batched update.
- Gate: no 64 MiB allocation in the walk, and none at the second opening.
- Its frames against P1's.

**P4. Geometry only:** the reserve with maps made as today, to split phase 1's two halves.

## Not in this RFC

- **RFC 0015's frame thread.** Not built; it would move the calls, not the allocations.
- **Compressed maps** (ASTC on the phone). They would cut a map's image from 5.33 MiB to about 1.3 MiB and its upload
  by four. That is a bigger lever than any here, but it is its own RFC: formats, tooling, and the PC's BC7.
- **Metal heaps.** SDL's Metal backend makes each resource on its own. The Mac's numbers (question 11) say whether
  that matters.
- **SDL changes of any kind upstream.**
- **The defrag's behaviour.** If P1 shows mark passes and moves in the walk, that is a finding for its own note.

## Questions

Questions 1-8 were answered on 2026-12-08, and question 11 in part (the Mac's half): see "v2's answers and phase 1 as
settled". Question 12 is moot: v2 ran the experiment (Q8). Questions 9 and 10 remain for P1 on the phone, and the
iPhone's half of 11.

### For v2

1. **Picker sessions.** (Answered: the floor holds for the game's life (Q1).) Are the 12 models and their maps destroyed when the picker closes? How often does a player
   reopen it? That decides between the default floor and a reserve kept for the game's length.
2. **The reserve's moment.** (Answered: at game load, topped up at each opening (Q2).) Can the picker's opening take one hitch of 1-2 blocks (about 16-80 ms on the phone),
   behind its open animation? Or should the reserve go at the level's load?
3. **Hard or best effort.** (Answered: best effort plus the stats (Q3).) Is a reserve of the sums plus the largest range, checked by the stats' `blocks_opened`,
   enough? Or does v2 need a hard reservation, which is phase 3's `begin`?
4. **Recycling or a pool.** (Answered: v2 recycles with 1c; 2 classes, a peak of 54 maps (Q4).)
   - Will v2 recycle its maps itself with 1c in 0.40.0, or wait for phase 2's pool?
   - Which classes does it need? sRGB albedo, linear normal and ORM, all 1024² with 11 levels?
   - What count per class? About 36 for 4 models alive.
5. **The destroys.** (Answered: never in the same frame; 9 or more frames apart (Q5).) In the walk, are a leaving model's maps destroyed in the same frame as the next model's are
   made? (That makes SDL open more blocks; see "What v2 can do meanwhile".)
6. **Staging.** (Answered: 128 MiB (Q6).) Which upload staging budget does v2 set on the phone? A frame that makes 9 maps needs 36 MiB of
   staging; past the default 32 MiB, the rest gets dedicated transfer buffers, one allocation each.
7. **The arena at the opening.** (Answered: 16.4 MiB free in the vertex arena's last block (Q7).) How full is the vertex arena's last block when the picker opens? `stats` will say
   from 0.40.0. Until then: what does the level hold?
8. **The 18-20 ms map.** (Answered: a CPU stall in the NVIDIA driver, not phase 1's (Q8).)
   - What does the 18-20 ms bracket: the create call, the frame, or a load from memory with its decode?
   - Can v2 run the experiment above (the diag SDL, the two logs and VRAM, on High and Medium) on the PC?

### For the Mac and the phone

9. **P1's lines on the walk:**
   - which calls allocate;
   - the memory type of each;
   - `vkAllocateMemory` and `vkFreeMemory` in ms on the Adreno;
   - any mark pass or defrag;
   - whether the walk's frees at the close are as costly as the allocations.
10. **Memory types.** Do buffers and images share a memory type on the Adreno 650 (its
    `VkPhysicalDeviceMemoryProperties`)? And does the cost of an allocation scale with its size (P2)?
11. **Metal:** the cost of a 64 MiB `newBufferWithLength`, and of a mipped 1024² RGBA8 `newTextureWithDescriptor`
    with its blits, on the Mac and the iPhone. Does the arena's reuse matter there too?
12. **The PC's 18-20 ms,** if v2 can't run the experiment: the coordinator or this renderer session can run it with
    v2's build, if v2 gives the walk's command line.
